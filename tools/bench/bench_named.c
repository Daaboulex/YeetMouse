/* The eight named curves the timed comparisons run, shared by the kernel
 * math benchmark and the userspace pipeline benchmark, so both time the
 * same settings. */
#include <string.h>

#include "bench.h"

const struct bench_named bench_named_settings[] = {
    {"current", 0, 0, "1.25", "1.5", "1.6", "2", "0.4", "1.25"},
    {"linear", 1, 0, "0.05", "1.5", "1.6", "2", "0.4", "1.25"},
    {"power", 2, 0, "1.25", "1.5", "1.6", "2", "0.4", "1.25"},
    {"classic", 3, 0, "0.05", "1.5", "1.6", "2", "0.4", "1.25"},
    {"motivity", 4, 0, "1.25", "1.5", "1.6", "2", "0.4", "1.25"},
    {"synchronous", 5, 1, "1.6", "1.5", "0.5", "2", "0.4", "1.25"},
    {"natural", 6, 0, "0.05", "1.5", "1.6", "2", "0.4", "1.25"},
    {"jump", 7, 0, "1.25", "1.5", "1.6", "2", "0.4", "1.25"},
};

const int bench_named_count = (int) (sizeof(bench_named_settings) / sizeof(bench_named_settings[0]));

void bench_neutral_setting(struct bench_setting *s) {
    memset(s, 0, sizeof(*s));
    s->ratio_yx = "1";
    s->output_cap = s->input_cap = s->offset = s->rotation = s->snap_angle = s->snap_threshold = "0";
}

int bench_named_setting(const char *name, struct bench_setting *s) {
    for (int m = 0; m < bench_named_count; m++) {
        if (strcmp(bench_named_settings[m].name, name) != 0)
            continue;
        bench_neutral_setting(s);
        s->name = bench_named_settings[m].name;
        s->mode = bench_named_settings[m].mode;
        s->smoothing = bench_named_settings[m].smoothing;
        s->acceleration = bench_named_settings[m].acceleration;
        s->exponent = bench_named_settings[m].exponent;
        s->midpoint = bench_named_settings[m].midpoint;
        s->motivity = bench_named_settings[m].motivity;
        s->sensitivity = bench_named_settings[m].sensitivity;
        s->pre_scale = bench_named_settings[m].pre_scale;
        return 1;
    }
    return 0;
}