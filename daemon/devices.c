#include "devices.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libevdev/libevdev.h>
#include <limits.h>
#include <linux/uinput.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "log.h"

#define READ_BATCH 256
#define UDEV_RULES_PATH "/run/udev/rules.d/99-yeetmouse-userspace.rules"
#define UDEV_RULES_TMP "/run/udev/rules.d/.99-yeetmouse-userspace.rules.tmp"
#define UDEV_CONTENT_MAX 8192

static struct yeetmouse_device *g_devices;
static bool g_udev_written;
static bool g_udev_warned;

/* Nodes already reported: udev restamps a new event node's mode a moment
 * after it appears, another client may hold a grab, and /dev/uinput may be
 * unreachable — every one of those is retried on each rescan, and each is
 * worth exactly one line of log per node, not one line per second. */
static char g_noted[YEETMOUSE_MAX_DEVICES][64];
static int g_noted_count;

static bool already_noted(const char *node) {
    for (int i = 0; i < g_noted_count; i++)
        if (strcmp(g_noted[i], node) == 0)
            return true;
    if (g_noted_count < YEETMOUSE_MAX_DEVICES) {
        snprintf(g_noted[g_noted_count], 64, "%s", node);
        g_noted_count++;
    }
    return false;
}

/* Resolves an event timestamp to nanoseconds: the hardware time the kernel
 * stamped the event with, or a CLOCK_MONOTONIC reading when the event
 * carries none (synthetic streams and very old kernels). */
static long long event_time_ns(const struct input_event *event) {
    if (event->time.tv_sec == 0 && event->time.tv_usec == 0) {
        struct timespec now;

        clock_gettime(CLOCK_MONOTONIC, &now);
        return (long long) now.tv_sec * 1000000000ll + now.tv_nsec;
    }
    return (long long) event->time.tv_sec * 1000000000ll + (long long) event->time.tv_usec * 1000;
}

static void destroy_device(struct yeetmouse_device *device) {
    if (device->uinput_fd >= 0) {
        ioctl(device->uinput_fd, UI_DEV_DESTROY);
        close(device->uinput_fd);
    }
    if (device->fd >= 0)
        close(device->fd); /* closing releases the grab */
    libevdev_free(device->dev);
    free(device);
}

/* The capability test of driver_match(): a mouse has left-button keys and
 * relative X and Y motion. */
static bool mouse_capable(const struct libevdev *dev) {
    return libevdev_has_event_type(dev, EV_KEY) && libevdev_has_event_code(dev, EV_KEY, BTN_LEFT) &&
           libevdev_has_event_code(dev, EV_KEY, BTN_MOUSE) && libevdev_has_event_type(dev, EV_REL) &&
           libevdev_has_event_code(dev, EV_REL, REL_X) && libevdev_has_event_code(dev, EV_REL, REL_Y);
}

static bool read_id_file(const char *path, unsigned *value) {
    char buffer[32];
    char *end;
    unsigned long parsed;
    ssize_t got;
    int fd = open(path, O_RDONLY | O_CLOEXEC);

    if (fd < 0)
        return false;
    got = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    if (got <= 0)
        return false;
    buffer[got] = '\0';
    parsed = strtoul(buffer, &end, 16);
    if (end == buffer)
        return false;
    *value = (unsigned) parsed;
    return true;
}

/* Walks the sysfs parents of the input device. Reports whether a parent is
 * on the HID bus - the kernel handler's test for accepting a device, read
 * here from the subsystem symlink that names a device's bus - and records
 * the receiver id when a parent reports a different vendor:product than the
 * device itself, the way driver.c's trace_device_path does for wireless
 * mice paired through a receiver. */
static void trace_parents(const char *node, const struct input_id *id, bool *hid, struct yeetmouse_device *device) {
    char link[PATH_MAX + 32], path[PATH_MAX], parent[PATH_MAX], subsystem[PATH_MAX];
    const char *base = strrchr(node, '/');

    base = base ? base + 1 : node;
    snprintf(link, sizeof(link), "/sys/class/input/%.255s/device", base);
    if (realpath(link, path) == NULL)
        return;
    for (int depth = 0; depth < 8; depth++) {
        unsigned vendor = 0, product = 0;
        char vfile[PATH_MAX + 32], pfile[PATH_MAX + 32];

        snprintf(link, sizeof(link), "%s/subsystem", path);
        if (realpath(link, subsystem) != NULL && strcmp(subsystem, "/sys/bus/hid") == 0)
            *hid = true;
        snprintf(vfile, sizeof(vfile), "%s/id/vendor", path);
        snprintf(pfile, sizeof(pfile), "%s/id/product", path);
        if (read_id_file(vfile, &vendor) && read_id_file(pfile, &product) && !device->through_receiver &&
            (vendor != id->vendor || product != id->product)) {
            device->through_receiver = true;
            device->receiver_vendor = (__u16) vendor;
            device->receiver_product = (__u16) product;
        }
        snprintf(link, sizeof(link), "%s/device", path);
        if (realpath(link, parent) == NULL)
            break;
        strcpy(path, parent);
    }
}

static void mirror_bits(const struct libevdev *dev, int fd) {
    static const struct {
        int type;
        unsigned max;
        int set_bit;
    } types[] = {{EV_KEY, KEY_MAX, UI_SET_KEYBIT},
                 {EV_REL, REL_MAX, UI_SET_RELBIT},
                 {EV_ABS, ABS_MAX, UI_SET_ABSBIT},
                 {EV_MSC, MSC_MAX, UI_SET_MSCBIT},
                 {EV_SW, SW_MAX, UI_SET_SWBIT},
                 {EV_LED, LED_MAX, UI_SET_LEDBIT},
                 {EV_SND, SND_MAX, UI_SET_SNDBIT}};

    /* Force feedback is not mirrored: uinput needs extra setup for it and no
     * mouse the engine accelerates uses it. */
    for (unsigned t = 0; t < sizeof(types) / sizeof(types[0]); t++) {
        if (!libevdev_has_event_type(dev, types[t].type))
            continue;
        ioctl(fd, UI_SET_EVBIT, types[t].type);
        for (unsigned code = 0; code <= types[t].max; code++) {
            if (!libevdev_has_event_code(dev, types[t].type, code))
                continue;
            ioctl(fd, types[t].set_bit, (int) code);
            if (types[t].type == EV_ABS) {
                struct uinput_abs_setup abs = {.code = (short) code};
                const struct input_absinfo *info = libevdev_get_abs_info(dev, code);

                if (info)
                    abs.absinfo = *info;
                ioctl(fd, UI_ABS_SETUP, &abs);
            }
        }
    }
}

static void find_mirror_node(struct yeetmouse_device *device, const char *sysname) {
    static const char *const bases[] = {"/sys/devices/virtual/input/", "/sys/class/input/"};

    for (unsigned b = 0; b < sizeof(bases) / sizeof(bases[0]); b++) {
        char directory[PATH_MAX];
        struct dirent *entry;
        DIR *dir;

        snprintf(directory, sizeof(directory), "%s%s", bases[b], sysname);
        dir = opendir(directory);
        if (!dir)
            continue;
        while ((entry = readdir(dir)) != NULL) {
            if (strncmp(entry->d_name, "event", 5) == 0) {
                snprintf(device->virtual_node, sizeof(device->virtual_node), "/dev/input/%s", entry->d_name);
                closedir(dir);
                return;
            }
        }
        closedir(dir);
    }
    if (!already_noted(device->node))
        yeetmouse_log("cannot find the event node of the mirror of %s", device->node);
}

/* Creates the virtual device that re-emits the mouse: an exact capability
 * copy under the name of the physical device, so per-device configuration in
 * KWin and libinput keeps applying, with the generic uinput identity that
 * makes a loaded yeetmouse kernel module skip it. A failure fills `problem`
 * with the reason for the caller to report once. */
static bool create_mirror(struct yeetmouse_device *device, char *problem, size_t problem_size) {
    struct uinput_setup setup = {.id = {.bustype = BUS_VIRTUAL,
                                        .vendor = device->id.vendor,
                                        .product = device->id.product,
                                        .version = device->id.version}};
    char sysname[64] = {0};
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);

    if (fd < 0) {
        snprintf(problem, problem_size, "cannot open /dev/uinput: %s", strerror(errno));
        return false;
    }
    snprintf(setup.name, sizeof(setup.name), "%.*s", (int) sizeof(setup.name) - 1, device->name);
    mirror_bits(device->dev, fd);
    (void) ioctl(fd, UI_SET_PHYS, YEETMOUSE_VIRTUAL_PHYS);
    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        snprintf(problem, problem_size, "cannot create the mirror: %s", strerror(errno));
        close(fd);
        return false;
    }
    if (ioctl(fd, UI_GET_SYSNAME(sizeof(sysname)), sysname) < 0 || sysname[0] == '\0') {
        if (!already_noted(device->node))
            yeetmouse_log("the mirror of %s reports no sysfs name; it will not be told apart from a real device",
                          device->node);
    } else {
        find_mirror_node(device, sysname);
    }
    device->uinput_fd = fd;
    return true;
}

static void unlink_device(struct yeetmouse_device *device) {
    for (struct yeetmouse_device **link = &g_devices; *link; link = &(*link)->next)
        if (*link == device) {
            *link = device->next;
            return;
        }
}

static bool node_owned(const char *node) {
    for (const struct yeetmouse_device *device = g_devices; device; device = device->next)
        if (strcmp(device->node, node) == 0 ||
            (device->virtual_node[0] && strcmp(device->virtual_node, node) == 0))
            return true;
    return false;
}

/* Tries to adopt one /dev/input node as a mouse. Returns the new list entry
 * or NULL when the node is not a mouse this daemon should own. */
static struct yeetmouse_device *adopt(const char *node) {
    struct yeetmouse_device *device = calloc(1, sizeof(*device));
    struct input_id id;
    bool hid = false;
    const char *name;

    if (!device)
        return NULL;
    device->uinput_fd = -1; /* 0 is stdin; destroy_device must not touch it */
    device->fd = open(node, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (device->fd < 0) {
        if (!already_noted(node))
            yeetmouse_log("cannot open %s: %s; the periodic rescan will retry", node, strerror(errno));
        free(device);
        return NULL;
    }
    if (libevdev_new_from_fd(device->fd, &device->dev) < 0) {
        if (!already_noted(node))
            yeetmouse_log("cannot read the capabilities of %s; the periodic rescan will retry", node);
        close(device->fd);
        free(device);
        return NULL;
    }
    snprintf(device->node, sizeof(device->node), "%s", node);
    name = libevdev_get_name(device->dev);
    snprintf(device->name, sizeof(device->name), "%s", name ? name : "unknown");

    if (!mouse_capable(device->dev)) {
        if (libevdev_has_event_type(device->dev, EV_REL) &&
            libevdev_has_event_code(device->dev, EV_REL, REL_X) &&
            libevdev_has_event_code(device->dev, EV_REL, REL_Y) && !already_noted(node))
            yeetmouse_log("skipping %s \"%s\": it has no left mouse button", node, device->name);
        destroy_device(device);
        return NULL;
    }
    if (ioctl(device->fd, EVIOCGID, &id) < 0) {
        if (!already_noted(node))
            yeetmouse_log("cannot read the id of %s; the periodic rescan will retry", node);
        destroy_device(device);
        return NULL;
    }
    device->id = id;
    const char *phys = libevdev_get_phys(device->dev);

    /* Skip our own mirrors and generic synthetic uinput pointers (such as
     * 0001:0001 software mice) so we never re-accelerate mirrors or emit
     * libinput ignore rules matching generic uinput ids. */
    if ((id.bustype == BUS_VIRTUAL && (id.vendor == YEETMOUSE_VIRTUAL_VENDOR ||
                                       (phys && strcmp(phys, YEETMOUSE_VIRTUAL_PHYS) == 0))) ||
        (id.vendor == YEETMOUSE_VIRTUAL_VENDOR && id.product == YEETMOUSE_VIRTUAL_PRODUCT)) {
        destroy_device(device);
        return NULL;
    }
    trace_parents(node, &id, &hid, device);
    if (id.bustype != BUS_USB && !(id.bustype == BUS_VIRTUAL && id.vendor != YEETMOUSE_VIRTUAL_VENDOR) && !hid) {
        destroy_device(device);
        return NULL;
    }

    if (libevdev_grab(device->dev, LIBEVDEV_GRAB) < 0) {
        if (!already_noted(node))
            yeetmouse_log("cannot grab %s \"%s\": %s; the periodic rescan will retry", node, device->name,
                          strerror(errno));
        destroy_device(device);
        return NULL;
    }
    char problem[160];

    if (!create_mirror(device, problem, sizeof(problem))) {
        /* Without a mirror the grabbed mouse would emit nothing at all, so
         * leave it to libinput instead. */
        if (!already_noted(node))
            yeetmouse_log("%s \"%s\" stays with libinput: %s; the periodic rescan will retry", node, device->name,
                          problem);
        destroy_device(device);
        return NULL;
    }

    yeetmouse_stream_init(&device->stream);
    device->stream.mouse.path.vendor = id.vendor;
    device->stream.mouse.path.product = id.product;
    device->stream.mouse.path.through_receiver = device->through_receiver;
    device->stream.mouse.path.receiver_vendor = device->receiver_vendor;
    device->stream.mouse.path.receiver_product = device->receiver_product;
    yeetmouse_copy_uniq(device->uniq, libevdev_get_uniq(device->dev));
    yeetmouse_copy_phys_group(device->phys, libevdev_get_phys(device->dev));
    memcpy(device->stream.mouse.path.uniq, device->uniq, YEETMOUSE_UNIQ_LEN);
    device->next = g_devices;
    g_devices = device;
    yeetmouse_log("grabbed %s \"%s\" (%04x:%04x) as %s%s", node, device->name, id.vendor, id.product,
                  device->virtual_node[0] ? device->virtual_node : "a mirror",
                  device->through_receiver ? " through a receiver" : "");
    return device;
}

void yeetmouse_devices_init(void) {
    g_devices = NULL;
}

void yeetmouse_devices_exit(void) {
    struct yeetmouse_device *device = g_devices;

    while (device) {
        struct yeetmouse_device *next = device->next;

        destroy_device(device);
        device = next;
    }
    g_devices = NULL;
}

struct yeetmouse_device *yeetmouse_devices_head(void) {
    return g_devices;
}

void yeetmouse_devices_rescan(void) {
    struct yeetmouse_device **link = &g_devices;

    while (*link) {
        struct yeetmouse_device *device = *link;
        struct stat info;

        if (stat(device->node, &info) == 0) {
            link = &device->next;
            continue;
        }
        yeetmouse_log("%s went away", device->node);
        *link = device->next;
        destroy_device(device);
    }

    DIR *dir = opendir("/dev/input");

    if (!dir) {
        /* The periodic rescan runs every second; a machine without any
         * input devices hears about it once, not forever. */
        static bool warned;

        if (!warned) {
            warned = true;
            yeetmouse_log("cannot open /dev/input: %s", strerror(errno));
        }
        return;
    }
    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        char node[sizeof("/dev/input/") + NAME_MAX];
        size_t length;

        if (strncmp(name, "event", 5) != 0)
            continue;
        for (length = 5; name[length] >= '0' && name[length] <= '9'; length++)
            ;
        if (length == 5 || name[length] != '\0')
            continue;
        snprintf(node, sizeof(node), "/dev/input/%s", name);
        if (node_owned(node))
            continue;
        adopt(node);
    }
    closedir(dir);
}

int yeetmouse_devices_read(struct yeetmouse_device *device, const struct profile_table *table) {
    struct input_event events[READ_BATCH];
    struct yeetmouse_out out = {.count = 0};

    for (;;) {
        ssize_t got = read(device->fd, events, sizeof(events));
        size_t count, i;

        if (got < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN)
                return 0;
            yeetmouse_log("cannot read %s: %s; dropping it", device->node, strerror(errno));
            unlink_device(device);
            destroy_device(device);
            return -1;
        }
        if (got == 0) {
            yeetmouse_log("%s went away", device->node);
            unlink_device(device);
            destroy_device(device);
            return -1;
        }
        count = (size_t) got / sizeof(events[0]);
        for (i = 0; i < count; i++) {
            long long now = event_time_ns(&events[i]);

            yeetmouse_stream_event(&device->stream, table, &events[i], now, &out);
            /* One write per completed packet: the mirror's buffer is far
             * larger than a packet, so this never blocks at mouse rates. */
            if (out.count) {
                const char *data = (const char *) out.events;
                size_t remaining = out.count * sizeof(events[0]);

                out.count = 0;
                while (remaining) {
                    ssize_t written = write(device->uinput_fd, data, remaining);

                    if (written < 0) {
                        if (errno == EINTR)
                            continue;
                        yeetmouse_log("cannot write to the mirror of %s: %s", device->node, strerror(errno));
                        break;
                    }
                    data += written;
                    remaining -= (size_t) written;
                }
            }
        }
        if ((size_t) got < sizeof(events))
            break;
    }
    return 0;
}

int yeetmouse_devices_mice(struct yeetcore_mouse *mice, int max) {
    int count = 0;

    for (const struct yeetmouse_device *device = g_devices; device && count < max;
         device = device->next, count++) {
        mice[count].vendor = device->id.vendor;
        mice[count].product = device->id.product;
        mice[count].through_receiver = device->through_receiver;
        mice[count].receiver_vendor = device->receiver_vendor;
        mice[count].receiver_product = device->receiver_product;
        mice[count].uniq = device->uniq;
        mice[count].phys = device->phys;
        mice[count].name = device->name;
    }
    return count;
}

static bool udev_writable(void) {
    if (access("/run/udev/rules.d", W_OK | X_OK) == 0)
        return true;
    if (errno == ENOENT && access("/run/udev", W_OK | X_OK) == 0) {
        if (mkdir("/run/udev/rules.d", 0755) == 0 || errno == EEXIST)
            return access("/run/udev/rules.d", W_OK | X_OK) == 0;
    }
    return false;
}

static void udev_trigger(const char *node) {
    pid_t child = fork();
    int status;

    if (child < 0)
        return;
    if (child == 0) {
        execlp("udevadm", "udevadm", "trigger", "--action=add", "--quiet", node, (char *) NULL);
        _exit(127);
    }
    while (waitpid(child, &status, 0) < 0 && errno == EINTR)
        ;
}

void yeetmouse_devices_udev_rules(void) {
    static char content[UDEV_CONTENT_MAX];
    size_t length = 0;
    char existing[UDEV_CONTENT_MAX];
    ssize_t existing_length;
    int fd;

    if (!udev_writable()) {
        if (!g_udev_warned) {
            g_udev_warned = true;
            yeetmouse_log("cannot write the libinput ignore rules under /run/udev/rules.d (%s); the grabs keep "
                          "libinput from acting on the raw mice anyway",
                          strerror(errno));
        }
        return;
    }

    length += (size_t) snprintf(content, sizeof(content),
                                "# Written by yeetmoused: libinput must not act on the raw mice the daemon owns;\n"
                                "# their accelerated output reaches the desktop through the virtual devices.\n");
    for (const struct yeetmouse_device *device = g_devices; device; device = device->next) {
        int written = snprintf(content + length, sizeof(content) - length,
                               "SUBSYSTEM==\"input\", KERNEL==\"event*\", ATTRS{id/bustype}!=\"0006\", "
                               "ATTRS{id/vendor}==\"%04x\", ATTRS{id/product}==\"%04x\", "
                               "ENV{LIBINPUT_IGNORE_DEVICE}=\"1\"\n",
                               device->id.vendor, device->id.product);

        if (written < 0 || (size_t) written >= sizeof(content) - length) {
            yeetmouse_log("the libinput ignore rules do not fit; more mice than the daemon can list are owned");
            return;
        }
        length += (size_t) written;
    }

    fd = open(UDEV_RULES_PATH, O_RDONLY | O_CLOEXEC);
    existing_length = fd >= 0 ? read(fd, existing, sizeof(existing) - 1) : -1;
    if (fd >= 0)
        close(fd);
    if (existing_length >= 0) {
        existing[existing_length] = '\0';
        if (strcmp(existing, content) == 0) {
            /* The rules already say what we own; take ownership of them so
             * a stop removes them, and do not make udev churn. */
            g_udev_written = true;
            return;
        }
    }

    fd = open(UDEV_RULES_TMP, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0 || write(fd, content, length) != (ssize_t) length) {
        yeetmouse_log("cannot write %s: %s", UDEV_RULES_PATH, strerror(errno));
        if (fd >= 0)
            close(fd);
        return;
    }
    close(fd);
    if (rename(UDEV_RULES_TMP, UDEV_RULES_PATH) < 0) {
        yeetmouse_log("cannot replace %s: %s", UDEV_RULES_PATH, strerror(errno));
        return;
    }
    g_udev_written = true;
    for (const struct yeetmouse_device *device = g_devices; device; device = device->next)
        udev_trigger(device->node);
}

void yeetmouse_devices_udev_clear(void) {
    if (!g_udev_written)
        return;
    g_udev_written = false;
    if (!udev_writable())
        return;
    if (unlink(UDEV_RULES_PATH) < 0 && errno != ENOENT)
        yeetmouse_log("cannot remove %s: %s", UDEV_RULES_PATH, strerror(errno));
    for (const struct yeetmouse_device *device = g_devices; device; device = device->next)
        udev_trigger(device->node);
}