#ifndef YEETMOUSE_PACKET_H
#define YEETMOUSE_PACKET_H

/* The userspace packet processor: the counterpart of the kernel driver's
 * driver_events(). It turns a stream of evdev events from one physical mouse
 * into the events its virtual device emits, applying the shared fixed-point
 * engine on every motion packet.
 *
 * It is deliberately free of file descriptors, sockets and allocations so
 * the tests can feed it synthetic evdev streams packet by packet and compare
 * them against the kernel path and RawAccelOracle. */

#ifdef __cplusplus
extern "C" {
#endif

#include <linux/input.h>
#include <stdbool.h>

#include "../core/yeetcore.h"

/* Events one packet may hold before it is emitted as-is. A mouse report is a
 * handful of events; the bound keeps the processor allocation-free and its
 * worst-case work known. */
#define YEETMOUSE_PACKET_MAX_EVENTS 64

/* Output events for one packet: the packet's own events plus the transformed
 * motion pair and its SYN. */
#define YEETMOUSE_OUT_MAX_EVENTS (YEETMOUSE_PACKET_MAX_EVENTS + 3)

struct yeetmouse_out {
    struct input_event events[YEETMOUSE_OUT_MAX_EVENTS];
    unsigned count;
};

/* One physical mouse between packets: the math state plus the packet being
 * assembled. `mouse.path` must be filled in by the caller before the first
 * event; everything else is initialized here. */
struct yeetmouse_stream {
    struct accel_mouse mouse;
    struct input_event packet[YEETMOUSE_PACKET_MAX_EVENTS];
    unsigned count;
    int delta_x, delta_y;
    bool seen_x, seen_y;
};

void yeetmouse_stream_init(struct yeetmouse_stream *stream);

/* Feeds one event of the stream. Output events are appended to *out; one
 * call never appends more than YEETMOUSE_OUT_MAX_EVENTS events, so the
 * caller writes out->events[0 .. out->count) to the virtual device and
 * resets out->count after every call that produced output.
 *
 * `ev` is the event; `now_ns` its timestamp in nanoseconds, already resolved
 * by the caller (hardware time when the event carries one, a clock reading
 * otherwise). REL_X and REL_Y accumulate over the packet - unlike the kernel
 * driver, which keeps only the last value of each, so a report carrying two
 * REL_X events keeps both deltas, the way Raw Accel does.
 *
 * Returns 0, or -E2BIG when a packet overflows its event buffer: the packet
 * is then emitted unchanged and `ev` starts the next one. */
int yeetmouse_stream_event(struct yeetmouse_stream *stream, const struct profile_table *table,
                           const struct input_event *ev, long long now_ns, struct yeetmouse_out *out);

#ifdef __cplusplus
}
#endif

#endif /* YEETMOUSE_PACKET_H */