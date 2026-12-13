#include "packet.h"

#include <errno.h>
#include <string.h>

void yeetmouse_stream_init(struct yeetmouse_stream *stream) {
    memset(stream, 0, sizeof(*stream));
}

static void emit(struct yeetmouse_out *out, const struct input_event *event) {
    out->events[out->count++] = *event;
}

static bool is_motion(const struct input_event *event) {
    return event->type == EV_REL && (event->code == REL_X || event->code == REL_Y);
}

/* Emits the assembled packet with its motion replaced by the transformed
 * pair, the way the kernel driver rewrites REL_X and REL_Y in place and
 * injects an axis the report did not carry. Consumers accumulate relative
 * motion per SYN, so the pair's position among the packet's other events
 * carries no meaning. */
static void emit_packet(struct yeetmouse_stream *stream, struct yeetmouse_out *out, const struct input_event *syn,
                        int x, int y) {
    unsigned i;

    for (i = 0; i < stream->count; i++)
        if (!is_motion(&stream->packet[i]))
            emit(out, &stream->packet[i]);
    if (stream->seen_x || x != 0) {
        struct input_event motion = *syn;

        motion.type = EV_REL;
        motion.code = REL_X;
        motion.value = x;
        emit(out, &motion);
    }
    if (stream->seen_y || y != 0) {
        struct input_event motion = *syn;

        motion.type = EV_REL;
        motion.code = REL_Y;
        motion.value = y;
        emit(out, &motion);
    }
    emit(out, syn);
}

/* Emits the assembled packet untouched: a report without motion, or a
 * disabled device's report, reaches the virtual device as it arrived. */
static void emit_unchanged(struct yeetmouse_stream *stream, struct yeetmouse_out *out) {
    unsigned i;

    for (i = 0; i < stream->count; i++)
        emit(out, &stream->packet[i]);
}

static void reset_packet(struct yeetmouse_stream *stream) {
    stream->count = 0;
    stream->delta_x = stream->delta_y = 0;
    stream->seen_x = stream->seen_y = false;
}

static void finish_packet(struct yeetmouse_stream *stream, const struct profile_table *table, long long now_ns,
                          struct yeetmouse_out *out) {
    const struct input_event *syn = &stream->packet[stream->count - 1];
    const struct table_choice *choice = accel_mouse_choice(&stream->mouse, table);
    int x, y;

    if (choice->disabled) {
        emit_unchanged(stream, out);
        reset_packet(stream);
        return;
    }
    if (stream->delta_x != 0 || stream->delta_y != 0) {
        x = stream->delta_x;
        y = stream->delta_y;
        accel_mouse_packet(&stream->mouse, table, now_ns, &x, &y);
        emit_packet(stream, out, syn, x, y);
        reset_packet(stream);
        return;
    }
    /* A report without motion still restarts the packet clock when the
     * profile wants it, exactly like the kernel driver's accelerate_idle. */
    if (accel_mouse_idle_clock(&stream->mouse, table))
        accel_report(&stream->mouse.state, now_ns);
    emit_unchanged(stream, out);
    reset_packet(stream);
}

int yeetmouse_stream_event(struct yeetmouse_stream *stream, const struct profile_table *table,
                           const struct input_event *ev, long long now_ns, struct yeetmouse_out *out) {
    bool overflowed = false;

    if (stream->count == YEETMOUSE_PACKET_MAX_EVENTS) {
        /* A packet this large is pathological; emit what was assembled and
         * let the current event start the next packet rather than drop it. */
        emit_unchanged(stream, out);
        reset_packet(stream);
        overflowed = true;
    }

    if (ev->type == EV_REL) {
        if (ev->code == REL_X) {
            stream->delta_x += ev->value;
            stream->seen_x = true;
        } else if (ev->code == REL_Y) {
            stream->delta_y += ev->value;
            stream->seen_y = true;
        }
    }
    stream->packet[stream->count++] = *ev;

    if (ev->type == EV_SYN && ev->code == SYN_REPORT)
        finish_packet(stream, table, now_ns, out);
    return overflowed ? -E2BIG : 0;
}