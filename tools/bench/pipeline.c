/* The userspace pipeline benchmark: synthetic evdev packets through the
 * daemon's real packet processor (daemon/packet.c over the shared engine)
 * and out through a real transport — /dev/uinput when it accepts a device,
 * a socketpair otherwise — measuring the latency each packet sees from
 * first event to written output.
 *
 * This is the userspace counterpart of the kernel math timing run.sh
 * already reports: the same named curves, the same movement pattern, the
 * same engine objects, with the daemon's event handling and output write
 * around them. Packets arrive paced at the rate, the way a mouse's USB
 * reports do, after a free-run warmup.
 *
 * usage: pipeline time <ns between packets> <packets> <plain|exact> <curve> <rounds>
 * prints: <curve> <transport> <min> <p50> <p95> <p99> <p99.9> <max>  (ns per packet)
 */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <linux/input.h>
#include <linux/uinput.h>

#include "bench.h"
#include "daemon/packet.h"

#define WarmupPackets 20000

static void bench_error(const char *format, ...) {
    va_list arguments;

    fputs("pipeline: ", stderr);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static long long now_ll(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long) t.tv_sec * 1000000000ll + t.tv_nsec;
}

struct transport {
    const char *name;
    int fd;
    int read_fd;
    pthread_t drainer;
};

static void *drain_socketpair(void *argument) {
    struct transport *transport = argument;
    char buffer[65536];

    while (read(transport->read_fd, buffer, sizeof(buffer)) > 0)
        ;
    return NULL;
}

/* /dev/uinput when it accepts a mirror, a socketpair with a drainer when it
 * does not — the CI containers and locked-down kernels are the reason for
 * the fallback, and the socketpair still measures the kernel's copy path. */
static bool open_transport(struct transport *transport) {
    static const struct uinput_setup setup = {.id = {.bustype = BUS_VIRTUAL,
                                                     .vendor = 0x0001, /* the kernel module skips it */
                                                     .product = 0x0001,
                                                     .version = 1}};
    char name[] = "YeetMouse Bench";
    struct uinput_setup mirror = setup;

    memcpy(mirror.name, name, sizeof(name));
    transport->fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (transport->fd < 0)
        return false;
    ioctl(transport->fd, UI_SET_EVBIT, EV_REL);
    ioctl(transport->fd, UI_SET_RELBIT, REL_X);
    ioctl(transport->fd, UI_SET_RELBIT, REL_Y);
    if (ioctl(transport->fd, UI_DEV_SETUP, &mirror) < 0 || ioctl(transport->fd, UI_DEV_CREATE) < 0) {
        close(transport->fd);
        transport->fd = -1;
        return false;
    }
    transport->name = "uinput";
    transport->read_fd = -1;
    return true;
}

static bool open_socketpair_transport(struct transport *transport) {
    int pair[2];

    transport->fd = -1;
    transport->read_fd = -1;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) < 0) {
        bench_error("socketpair: %s", strerror(errno));
        return false;
    }
    transport->fd = pair[1];
    transport->read_fd = pair[0];
    transport->name = "socketpair";
    if (pthread_create(&transport->drainer, NULL, drain_socketpair, transport) != 0) {
        bench_error("the drainer thread: %s", strerror(errno));
        return false;
    }
    return true;
}

static void close_transport(struct transport *transport) {
    if (transport->read_fd >= 0) {
        /* Shutdown wakes the blocked drainer; close alone may not. */
        shutdown(transport->read_fd, SHUT_RDWR);
        pthread_join(transport->drainer, NULL);
        close(transport->read_fd);
    }
    if (transport->fd >= 0)
        close(transport->fd);
}

static void write_out(struct transport *transport, struct yeetmouse_out *out) {
    const char *bytes = (const char *) out->events;
    size_t remaining = out->count * sizeof(struct input_event);

    out->count = 0;
    while (remaining) {
        ssize_t written = write(transport->fd, bytes, remaining);

        if (written < 0) {
            if (errno == EINTR)
                continue;
            bench_error("writing the transport: %s", strerror(errno));
            return;
        }
        bytes += written;
        remaining -= (size_t) written;
    }
}

/* One packet through the processor and out the transport; the nanoseconds
 * from the first event to the written output are what this measures. */
static long long run_packet(struct yeetmouse_stream *stream, const struct profile_table *table,
                            struct transport *transport, int dx, int dy, long long now) {
    struct input_event events[3] = {};
    struct yeetmouse_out out = {.count = 0};
    long long start = now;

    events[0].type = EV_REL;
    events[0].code = REL_X;
    events[0].value = dx;
    events[1].type = EV_REL;
    events[1].code = REL_Y;
    events[1].value = dy;
    events[2].type = EV_SYN;
    events[2].code = SYN_REPORT;
    for (int i = 0; i < 3; i++) {
        events[i].time.tv_sec = (typeof(events[i].time.tv_sec)) (start / 1000000000ll);
        events[i].time.tv_usec = (typeof(events[i].time.tv_usec)) ((start % 1000000000ll) / 1000);
        yeetmouse_stream_event(stream, table, &events[i], start, &out);
    }
    write_out(transport, &out);
    return now_ll() - start;
}

static int cmp_ll(const void *a, const void *b) {
    long long left = *(const long long *) a, right = *(const long long *) b;

    return (left > right) - (left < right);
}

static void report(const char *curve, struct transport *transport, long long *samples, long long count) {
    qsort(samples, (size_t) count, sizeof(*samples), cmp_ll);
    long long percentile[] = {samples[0],
                              samples[count / 2],
                              samples[count * 95 / 100],
                              samples[count * 99 / 100],
                              samples[count * 999 / 1000],
                              samples[count - 1]};

    printf("%s %s", curve, transport->name);
    for (int i = 0; i < 6; i++)
        printf(" %lld", percentile[i]);
    printf("\n");
}

int main(int argc, char **argv) {
    struct transport transport = {.fd = -1, .read_fd = -1};
    struct bench_setting setting;
    struct yeetmouse_stream stream;
    long long step, packets, rounds;
    int exact;
    const char *curve;
    long long *samples;
    long long measured = 0;

    if (argc != 7 || strcmp(argv[1], "time") != 0) {
        fprintf(stderr, "usage: %s time <ns between packets> <packets> <plain|exact> <curve> <rounds>\n", argv[0]);
        return 2;
    }
    step = atoll(argv[2]);
    packets = atoll(argv[3]);
    exact = strcmp(argv[4], "exact") == 0;
    curve = argv[5];
    rounds = atoll(argv[6]);
    if (step <= 0 || packets <= 0 || rounds <= 0 || (strcmp(argv[4], "plain") != 0 && !exact)) {
        fprintf(stderr, "pipeline: nonsensical arguments\n");
        return 2;
    }
    if (!bench_named_setting(curve, &setting)) {
        fprintf(stderr, "no setting named %s\n", curve);
        return 2;
    }
    const char *problem = bench_configure(&setting, exact);
    if (problem) {
        fprintf(stderr, "%s refused: %s\n", curve, problem);
        return 1;
    }
    bench_make_pattern(step);
    samples = malloc((size_t) packets * rounds * sizeof(*samples));
    if (!samples) {
        fprintf(stderr, "pipeline: out of memory\n");
        return 1;
    }

    if (!open_transport(&transport) && !open_socketpair_transport(&transport))
        return 1;

    yeetmouse_stream_init(&stream);
    stream.mouse.path.vendor = 0x046d;
    stream.mouse.path.product = 0xc08b;

    /* Free-run warmup: caches and branches ready, the clock left alone. */
    for (long long i = 0; i < WarmupPackets; i++)
        run_packet(&stream, bench_table(), &transport, bench_pattern_x[i % BenchPattern],
                   bench_pattern_y[i % BenchPattern], now_ll());

    struct timespec next;

    clock_gettime(CLOCK_MONOTONIC, &next);
    for (long long round = 0; round < rounds; round++) {
        for (long long i = 0; i < packets; i++) {
            long long gap = bench_pattern_gap[i % BenchPattern];

            next.tv_nsec += gap;
            while (next.tv_nsec >= 1000000000ll) {
                next.tv_nsec -= 1000000000ll;
                next.tv_sec++;
            }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
            long long now = now_ll();

            samples[measured++] = run_packet(&stream, bench_table(), &transport,
                                             bench_pattern_x[i % BenchPattern],
                                             bench_pattern_y[i % BenchPattern], now);
        }
    }

    report(curve, &transport, samples, measured);
    close_transport(&transport);
    free(samples);
    return 0;
}