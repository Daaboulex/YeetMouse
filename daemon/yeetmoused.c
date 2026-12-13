/* yeetmoused: the userspace counterpart of the YeetMouse kernel module.
 *
 * It grabs the mice the kernel driver's handler would have matched, runs the
 * shared fixed-point engine over their packets and re-emits the result
 * through uinput mirrors, so the acceleration works on kernels that refuse
 * out-of-tree modules (locked-down or anti-cheat ones) without touching the
 * input core. Configuration arrives over a Unix socket from yeetmousectl and
 * the GUI, mirroring the kernel module's sysfs parameters, /dev/yeetmouse
 * ioctls and status format one for one (see ipc.h).
 *
 * The event loop is single-threaded: input devices, the control socket and
 * hotplug all share one poll(). Configuration mutates the profile table
 * behind an atomically swapped pointer (core/yeetcore), so the packet path
 * never waits for an update and an update never waits for a packet. */

#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "../core/params.h"
#include "devices.h"
#include "ipc.h"
#include "log.h"

#ifndef YEETMOUSE_VERSION
#define YEETMOUSE_VERSION "dev"
#endif

#define MAX_CONNECTIONS 64
#define MAX_POLLS (3 + YEETMOUSE_MAX_DEVICES + MAX_CONNECTIONS)
#define STATUS_BUFFER 16384

struct connection {
    struct connection *next;
    int fd;
    char buffer[YEETMOUSE_IPC_HEADER_SIZE + YEETMOUSE_IPC_MAX_PAYLOAD];
    size_t filled;
    __u64 claim_id;
};

static struct yeetcore *g_core;
static struct yeetcore_params *g_params;
static struct connection *g_connections;
static __u64 g_claim_serial;
static int g_server_fd = -1;
static int g_inotify_fd = -1;
static int g_wake_fd[2] = {-1, -1};
static volatile sig_atomic_t g_stopping;
static volatile sig_atomic_t g_rescan;

static void wake(void) {
    char byte = 1;
    ssize_t ignored = write(g_wake_fd[1], &byte, 1);

    (void) ignored;
}

static void stop_handler(int signal) {
    g_stopping = 1;
    wake();
    (void) signal;
}

static void rescan_handler(int signal) {
    g_rescan = 1;
    wake();
    (void) signal;
}

/* The socket a client looks for: YEETMOUSE_SOCKET, then the per-user runtime
 * directory, then the system one when running as root. */
static const char *default_socket_path(void) {
    static char path[PATH_MAX];
    const char *env = getenv("YEETMOUSE_SOCKET");
    const char *runtime = getenv("XDG_RUNTIME_DIR");

    if (env && env[0])
        return env;
    if (geteuid() == 0)
        return "/run/yeetmouse.sock";
    if (runtime && runtime[0]) {
        snprintf(path, sizeof(path), "%s/yeetmouse.sock", runtime);
        return path;
    }
    return NULL;
}

static void raise_priority(void) {
    struct sched_param param = {.sched_priority = 5};

    if (sched_setscheduler(0, SCHED_FIFO, &param) == 0) {
        yeetmouse_log("running at SCHED_FIFO priority 5");
        return;
    }
    if (sched_setscheduler(0, SCHED_RR, &param) == 0) {
        yeetmouse_log("running at SCHED_RR priority 5");
        return;
    }
    if (setpriority(PRIO_PROCESS, 0, -5) == 0) {
        yeetmouse_log("no real-time priority available; running at nice -5");
        return;
    }
    yeetmouse_log("no real-time priority available (%s); running at the default priority", strerror(errno));
}

static int listen_socket(const char *path) {
    struct sockaddr_un address;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);

    if (fd < 0)
        return fd;
    if (strlen(path) >= sizeof(address.sun_path)) {
        yeetmouse_log("%s is too long a socket path", path);
        close(fd);
        return -1;
    }
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", path);
    if (unlink(path) < 0 && errno != ENOENT) {
        yeetmouse_log("cannot clear %s: %s", path, strerror(errno));
        close(fd);
        return -1;
    }
    if (bind(fd, (struct sockaddr *) &address, sizeof(address)) < 0) {
        yeetmouse_log("cannot bind %s: %s", path, strerror(errno));
        close(fd);
        return -1;
    }
    if (listen(fd, 8) < 0) {
        yeetmouse_log("cannot listen on %s: %s", path, strerror(errno));
        close(fd);
        return -1;
    }
    if (chmod(path, 0660) < 0)
        yeetmouse_log("cannot make %s group-readable: %s", path, strerror(errno));
    struct group *group = getgrnam("yeetmouse");

    if (group && chown(path, (gid_t) -1, group->gr_gid) < 0)
        yeetmouse_log("cannot give %s to the yeetmouse group: %s", path, strerror(errno));
    return fd;
}

static void reply(struct connection *conn, __s32 status, const void *payload, __u32 length) {
    struct yeetmouse_ipc_reply header = {.version = YEETMOUSE_IPC_VERSION, .status = status, .length = length};
    char buffer[YEETMOUSE_IPC_HEADER_SIZE + YEETMOUSE_IPC_MAX_PAYLOAD];
    size_t total = sizeof(header) + length;
    size_t sent = 0;

    memcpy(buffer, &header, sizeof(header));
    if (length)
        memcpy(buffer + sizeof(header), payload, length);
    while (sent < total) {
        ssize_t written = write(conn->fd, buffer + sent, total - sent);

        if (written < 0) {
            if (errno == EINTR)
                continue;
            yeetmouse_log("cannot reply to a client: %s", strerror(errno));
            return;
        }
        sent += (size_t) written;
    }
}

/* The errno texts the kernel's ioctl path surfaces through Profiles.cpp, so
 * a daemon refusal reads like a kernel one. */
static const char *errno_reason(int error) {
    switch (error) {
    case -EINVAL:
        return "yeetmoused refused the values";
    case -ENOENT:
        return "a profile it names is not loaded in the daemon";
    case -EBUSY:
        return "a device line or a running game still uses that profile";
    case -ENOSPC:
        return "the daemon already holds 16 profiles or 16 games";
    default:
        return strerror(-error);
    }
}

static void reply_errno(struct connection *conn, int error, const char *problem) {
    if (!problem)
        problem = errno_reason(error);
    reply(conn, error, problem, (__u32) (strlen(problem) + 1));
}

static void handle_status(struct connection *conn) {
    static char status[STATUS_BUFFER];
    struct yeetcore_mouse mice[YEETMOUSE_MAX_DEVICES];
    int count = yeetmouse_devices_mice(mice, YEETMOUSE_MAX_DEVICES);
    int length = yeetcore_status(g_core, mice, count, status, sizeof(status));

    if (length < (int) sizeof(status)) {
        reply(conn, 0, status, (__u32) length + 1);
        return;
    }
    char *grown = malloc((size_t) length + 1);

    if (!grown) {
        reply_errno(conn, -ENOMEM, NULL);
        return;
    }
    length = yeetcore_status(g_core, mice, count, grown, (size_t) length + 1);
    reply(conn, 0, grown, (__u32) length + 1);
    free(grown);
}

static void handle_load(struct connection *conn, const char *payload, __u32 length) {
    struct yeetmouse_profile_args args;
    const char *problem = NULL;
    int error;

    if (length < sizeof(args)) {
        reply_errno(conn, -EINVAL, "a short profile payload");
        return;
    }
    memcpy(&args, payload, sizeof(args));
    error = yeetcore_load(g_core, &args, &problem);
    if (error) {
        yeetmouse_log("refused the profile %.32s: %s", args.name, problem ? problem : errno_reason(error));
        reply_errno(conn, error, problem);
    } else {
        yeetmouse_log("loaded the profile %.32s", args.name);
        reply(conn, 0, NULL, 0);
    }
}

static void handle_drop(struct connection *conn, const char *payload, __u32 length) {
    struct yeetmouse_name_args args;
    int error;

    if (length < sizeof(args)) {
        reply_errno(conn, -EINVAL, "a short name payload");
        return;
    }
    memcpy(&args, payload, sizeof(args));
    error = yeetcore_drop(g_core, args.name);
    if (error)
        reply_errno(conn, error, NULL);
    else {
        yeetmouse_log("dropped the profile %.32s", args.name);
        reply(conn, 0, NULL, 0);
    }
}

static void handle_set_devices(struct connection *conn, const char *payload, __u32 length) {
    struct yeetmouse_devices_args args;
    int error;

    if (length < sizeof(args)) {
        reply_errno(conn, -EINVAL, "a short device payload");
        return;
    }
    memcpy(&args, payload, sizeof(args));
    error = yeetcore_set_devices(g_core, &args);
    if (error)
        reply_errno(conn, error, NULL);
    else {
        yeetmouse_log("set %u device line(s)", args.count);
        reply(conn, 0, NULL, 0);
    }
}

static void handle_claim(struct connection *conn, const char *payload, __u32 length) {
    struct yeetmouse_name_args args;
    int error;

    if (length < sizeof(args)) {
        reply_errno(conn, -EINVAL, "a short name payload");
        return;
    }
    memcpy(&args, payload, sizeof(args));
    if (conn->claim_id) {
        yeetcore_release(g_core, conn->claim_id);
        conn->claim_id = 0;
    }
    conn->claim_id = ++g_claim_serial;
    error = yeetcore_claim(g_core, conn->claim_id, args.name);
    if (error) {
        conn->claim_id = 0;
        reply_errno(conn, error, NULL);
    } else {
        yeetmouse_log("a game claimed the profile %.32s", args.name);
        reply(conn, 0, NULL, 0);
    }
}

static void handle_get_param(struct connection *conn, const char *payload, __u32 length) {
    char problem[128];
    int index;

    if (length == 0 || payload[length - 1] != '\0') {
        reply_errno(conn, -EINVAL, "the parameter name is not terminated");
        return;
    }
    index = yeetcore_params_find(g_params, payload);
    if (index < 0) {
        snprintf(problem, sizeof(problem), "the daemon has no parameter named %.64s", payload);
        reply_errno(conn, -EINVAL, problem);
        return;
    }
    const char *value = yeetcore_param_get(g_params, index);

    reply(conn, 0, value, (__u32) (strlen(value) + 1));
}

static void handle_set_param(struct connection *conn, const char *payload, __u32 length) {
    const char *end = memchr(payload, '\0', length);
    const char *value;
    char problem[128];
    int index, error;

    if (!end || payload[length - 1] != '\0') {
        reply_errno(conn, -EINVAL, "the parameter is not a name and a value");
        return;
    }
    value = end + 1;
    index = yeetcore_params_find(g_params, payload);
    if (index < 0) {
        snprintf(problem, sizeof(problem), "the daemon has no parameter named %.64s", payload);
        reply_errno(conn, -EINVAL, problem);
        return;
    }
    error = yeetcore_param_set(g_params, index, value);
    if (error) {
        snprintf(problem, sizeof(problem), "the value of %.64s is too long", payload);
        reply_errno(conn, -EINVAL, problem);
    } else {
        reply(conn, 0, NULL, 0);
    }
}

static void handle_get_params(struct connection *conn) {
    int count = yeetcore_params_count(g_params);
    size_t used = 0, i;
    char *payload;

    for (i = 0; i < (size_t) count; i++) {
        const char *name = yeetcore_param_name(g_params, (int) i);
        const char *value = yeetcore_param_get(g_params, (int) i);

        used += sizeof(__u32) * 2 + strlen(name) + 1 + strlen(value) + 1;
    }
    payload = malloc(used);
    if (!payload) {
        reply_errno(conn, -ENOMEM, NULL);
        return;
    }
    used = 0;
    for (i = 0; i < (size_t) count; i++) {
        const char *name = yeetcore_param_name(g_params, (int) i);
        const char *value = yeetcore_param_get(g_params, (int) i);
        __u32 name_length = (__u32) (strlen(name) + 1);
        __u32 value_length = (__u32) (strlen(value) + 1);

        memcpy(payload + used, &name_length, sizeof(name_length));
        memcpy(payload + used + sizeof(name_length), &value_length, sizeof(value_length));
        used += sizeof(__u32) * 2;
        memcpy(payload + used, name, name_length);
        used += name_length;
        memcpy(payload + used, value, value_length);
        used += value_length;
    }
    reply(conn, 0, payload, (__u32) used);
    free(payload);
}

static void handle_apply(struct connection *conn) {
    struct yeetmouse_profile_args args;
    struct accel_device device;
    const char *problem = yeetcore_params_apply(g_params, &args, &device);

    if (!problem) {
        const char *refusal = NULL;
        int error = yeetcore_set_default(g_core, &args, &device, &refusal);

        if (error)
            problem = refusal ? refusal : errno_reason(error);
    }
    if (problem) {
        yeetmouse_log("refused the parameters: %s", problem);
        reply_errno(conn, -EINVAL, problem);
    } else {
        yeetmouse_log("applied the default profile");
        reply(conn, 0, NULL, 0);
    }
}

static void dispatch(struct connection *conn, const struct yeetmouse_ipc_header *header, const char *payload) {
    switch (header->command) {
    case YEETMOUSE_IPC_PING: {
        char text[64];
        int length = snprintf(text, sizeof(text), "yeetmoused %s\n", YEETMOUSE_VERSION);

        reply(conn, 0, text, (__u32) length + 1);
        break;
    }
    case YEETMOUSE_IPC_STATUS:
        handle_status(conn);
        break;
    case YEETMOUSE_IPC_LOAD_PROFILE:
        handle_load(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_DROP_PROFILE:
        handle_drop(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_SET_DEVICES:
        handle_set_devices(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_CLAIM:
        handle_claim(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_GET_PARAM:
        handle_get_param(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_SET_PARAM:
        handle_set_param(conn, payload, header->length);
        break;
    case YEETMOUSE_IPC_GET_PARAMS:
        handle_get_params(conn);
        break;
    case YEETMOUSE_IPC_APPLY:
        handle_apply(conn);
        break;
    default:
        reply_errno(conn, -ENOTTY, NULL);
        break;
    }
}

static void close_connection(struct connection *conn) {
    struct connection **link = &g_connections;

    if (conn->claim_id)
        yeetcore_release(g_core, conn->claim_id);
    while (*link && *link != conn)
        link = &(*link)->next;
    if (*link)
        *link = conn->next;
    close(conn->fd);
    free(conn);
}

static void feed_connection(struct connection *conn) {
    for (;;) {
        ssize_t got;

        if (conn->filled >= sizeof(conn->buffer)) {
            reply_errno(conn, -EMSGSIZE, NULL);
            close_connection(conn);
            return;
        }
        got = read(conn->fd, conn->buffer + conn->filled, sizeof(conn->buffer) - conn->filled);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN)
                return;
            close_connection(conn);
            return;
        }
        if (got == 0) {
            close_connection(conn);
            return;
        }
        conn->filled += (size_t) got;
        for (;;) {
            struct yeetmouse_ipc_header header;

            if (conn->filled < YEETMOUSE_IPC_HEADER_SIZE)
                break;
            memcpy(&header, conn->buffer, sizeof(header));
            /* A version or framing the daemon cannot recover from ends the
             * connection; an unknown command only ends that request, so the
             * client can carry on with the next one. */
            if (header.version != YEETMOUSE_IPC_VERSION) {
                reply_errno(conn, -EPROTO, "the client does not speak this daemon's protocol");
                close_connection(conn);
                return;
            }
            if (header.length > YEETMOUSE_IPC_MAX_PAYLOAD) {
                reply_errno(conn, -EMSGSIZE, NULL);
                close_connection(conn);
                return;
            }
            if (conn->filled < YEETMOUSE_IPC_HEADER_SIZE + header.length)
                break;
            dispatch(conn, &header, conn->buffer + YEETMOUSE_IPC_HEADER_SIZE);
            conn->filled -= YEETMOUSE_IPC_HEADER_SIZE + header.length;
            if (conn->filled)
                memmove(conn->buffer, conn->buffer + YEETMOUSE_IPC_HEADER_SIZE + header.length, conn->filled);
        }
    }
}

static void accept_connections(void) {
    for (;;) {
        struct connection *conn;
        int connections = 0, fd;

        fd = accept4(g_server_fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (fd < 0) {
            if (errno != EAGAIN && errno != EINTR)
                yeetmouse_log("cannot accept a client: %s", strerror(errno));
            return;
        }
        for (conn = g_connections; conn; conn = conn->next)
            connections++;
        if (connections >= MAX_CONNECTIONS) {
            yeetmouse_log("refusing a client: %d are already connected", connections);
            close(fd);
            continue;
        }
        conn = calloc(1, sizeof(*conn));
        if (!conn) {
            close(fd);
            yeetmouse_log("cannot accept a client: out of memory");
            continue;
        }
        conn->fd = fd;
        conn->next = g_connections;
        g_connections = conn;
    }
}

static void rescan_mice(void) {
    yeetmouse_devices_rescan();
    yeetmouse_devices_udev_rules();
}

static void notify_systemd_ready(void) {
    const char *path = getenv("NOTIFY_SOCKET");
    struct sockaddr_un addr;
    size_t len;
    int fd;

    if (!path || path[0] == '\0')
        return;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    len = strlen(path);
    if (path[0] == '@') {
        if (len >= sizeof(addr.sun_path))
            return;
        memcpy(addr.sun_path, path, len);
        addr.sun_path[0] = '\0';
        len = offsetof(struct sockaddr_un, sun_path) + len;
    } else {
        if (len >= sizeof(addr.sun_path))
            return;
        memcpy(addr.sun_path, path, len + 1);
        len = offsetof(struct sockaddr_un, sun_path) + len + 1;
    }
    fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return;
    (void) sendto(fd, "READY=1\n", 8, MSG_NOSIGNAL, (struct sockaddr *) &addr, (socklen_t) len);
    close(fd);
}

int main(int argc, char **argv) {
    const char *socket_path = NULL;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            socket_path = argv[++i];
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("yeetmoused %s\n", YEETMOUSE_VERSION);
            return 0;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            fprintf(stderr,
                    "usage: %s [--socket <path>] [--version] [--help]\n"
                    "\n"
                    "Grabs the mice, applies the YeetMouse acceleration engine to their packets and\n"
                    "re-emits them through virtual devices. Clients (yeetmousectl, the GUI) configure\n"
                    "it over the socket; it defaults to $YEETMOUSE_SOCKET, $XDG_RUNTIME_DIR/yeetmouse.sock\n"
                    "or /run/yeetmouse.sock when running as root.\n"
                    "\n"
                    "SIGUSR1 rescans the mice; SIGINT and SIGTERM stop the daemon.\n",
                    argv[0]);
            return 0;
        } else {
            fprintf(stderr, "yeetmoused: unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    if (!socket_path && !(socket_path = default_socket_path())) {
        fprintf(stderr,
                "yeetmoused: no socket path: run as root, or set XDG_RUNTIME_DIR or --socket\n"
                "Usage:\n"
                "  %s [--socket <path>] [--version] [--help]\n",
                argv[0]);
        return 2;
    }

    if (pipe2(g_wake_fd, O_CLOEXEC | O_NONBLOCK) < 0) {
        fprintf(stderr, "yeetmoused: cannot create the wake pipe: %s\n", strerror(errno));
        return 1;
    }
    struct sigaction action = {.sa_handler = stop_handler};
    struct sigaction usr1 = {.sa_handler = rescan_handler};

    sigemptyset(&action.sa_mask);
    sigemptyset(&usr1.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGUSR1, &usr1, NULL);
    signal(SIGPIPE, SIG_IGN);

    if (mlockall(MCL_CURRENT | MCL_FUTURE) < 0)
        yeetmouse_log("cannot lock memory (%s); the daemon will still run", strerror(errno));
    raise_priority();
    if (access("/sys/module/yeetmouse", F_OK) == 0)
        yeetmouse_log("the yeetmouse kernel module is loaded as well; mice may be accelerated twice "
                      "unless it is removed");

    g_core = yeetcore_new();
    g_params = yeetcore_params_new();
    if (!g_core || !g_params) {
        fprintf(stderr, "yeetmoused: out of memory\n");
        return 1;
    }

    yeetmouse_devices_init();
    rescan_mice();

    g_inotify_fd = inotify_init1(IN_NONBLOCK | O_CLOEXEC);
    /* IN_ATTRIB matters: udev loosens a new event node's mode a moment after
     * it appears, and a mouse seen while it was still root-only must be
     * reconsidered when that changes. */
    if (g_inotify_fd < 0 || inotify_add_watch(g_inotify_fd, "/dev/input",
                                              IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM | IN_ATTRIB) < 0) {
        yeetmouse_log("no hotplug watch (%s); mice plugged in later are missed until the daemon restarts",
                      strerror(errno));
        if (g_inotify_fd >= 0)
            close(g_inotify_fd);
        g_inotify_fd = -1;
    }

    g_server_fd = listen_socket(socket_path);
    if (g_server_fd < 0) {
        fprintf(stderr, "yeetmoused: cannot listen on %s\n", socket_path);
        return 1;
    }
    yeetmouse_log("listening on %s", socket_path);
    notify_systemd_ready();

    for (;;) {
        struct pollfd polls[MAX_POLLS];
        struct yeetmouse_device *device_slots[MAX_POLLS];
        int nfds = 0, ready;

        /* The server first, then the devices, then the clients; the hotplug
         * watch and the wake pipe last: a rescan frees devices, so both must
         * run after every device slot of this round has been used. */
        polls[nfds].fd = g_server_fd;
        polls[nfds].events = POLLIN;
        polls[nfds].revents = 0;
        device_slots[nfds++] = NULL;
        for (struct yeetmouse_device *device = yeetmouse_devices_head(); device; device = device->next) {
            polls[nfds].fd = device->fd;
            polls[nfds].events = POLLIN;
            polls[nfds].revents = 0;
            device_slots[nfds++] = device;
        }
        for (struct connection *conn = g_connections; conn; conn = conn->next) {
            polls[nfds].fd = conn->fd;
            polls[nfds].events = POLLIN;
            polls[nfds].revents = 0;
            device_slots[nfds++] = NULL;
        }
        if (g_inotify_fd >= 0) {
            polls[nfds].fd = g_inotify_fd;
            polls[nfds].events = POLLIN;
            polls[nfds].revents = 0;
            device_slots[nfds++] = NULL;
        }
        polls[nfds].fd = g_wake_fd[0];
        polls[nfds].events = POLLIN;
        polls[nfds].revents = 0;
        device_slots[nfds++] = NULL;

        ready = poll(polls, nfds, 1000);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            yeetmouse_log("poll failed: %s", strerror(errno));
            break;
        }
        if (ready == 0) {
            /* A slow safety net beside the hotplug watch: an inotify queue
             * can overflow and udev can restamp a node's mode after the
             * watch saw it, and a rescan of a handful of nodes is cheap. */
            rescan_mice();
            continue;
        }

        for (i = 0; i < nfds; i++) {
            if (!(polls[i].revents & (POLLIN | POLLERR | POLLHUP | POLLNVAL)))
                continue;
            if (polls[i].fd == g_wake_fd[0]) {
                static char wake[64];

                while (read(g_wake_fd[0], wake, sizeof(wake)) > 0)
                    ;
                if (g_rescan && !g_stopping) {
                    g_rescan = 0;
                    rescan_mice();
                }
                continue;
            }
            if (polls[i].fd == g_server_fd) {
                accept_connections();
                continue;
            }
            if (device_slots[i]) {
                /* The device may vanish while being read; the pointer is
                 * then freed and must not be touched again. */
                yeetmouse_devices_read(device_slots[i], yeetcore_table(g_core));
                continue;
            }
            if (g_inotify_fd >= 0 && polls[i].fd == g_inotify_fd) {
                static char inotify_buffer[4096];

                while (read(g_inotify_fd, inotify_buffer, sizeof(inotify_buffer)) > 0)
                    ;
                rescan_mice();
                continue;
            }
            for (struct connection *conn = g_connections; conn; conn = conn->next)
                if (conn->fd == polls[i].fd) {
                    if (polls[i].revents & (POLLERR | POLLHUP | POLLNVAL))
                        close_connection(conn);
                    else
                        feed_connection(conn);
                    break;
                }
        }
        if (g_stopping)
            break;
    }

    while (g_connections)
        close_connection(g_connections);
    close(g_server_fd);
    if (unlink(socket_path) < 0 && errno != ENOENT)
        yeetmouse_log("cannot remove %s: %s", socket_path, strerror(errno));
    yeetmouse_devices_udev_clear();
    if (g_inotify_fd >= 0)
        close(g_inotify_fd);
    yeetmouse_devices_exit();
    close(g_wake_fd[0]);
    close(g_wake_fd[1]);
    yeetcore_params_free(g_params);
    yeetcore_free(g_core);
    yeetmouse_log("stopped");
    return 0;
}