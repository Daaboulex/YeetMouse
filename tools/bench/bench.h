#ifndef BENCH_H
#define BENCH_H

/* bench_table()'s return type stays a forward declaration so this header
 * compiles in the upstream build too, which has no driver headers on its
 * include path; the files that use the table include it themselves. */
struct profile_table;

enum { BenchLutPoints = 64 };

struct bench_setting {
    const char *name;
    int mode;
    int smoothing;
    const char *acceleration, *exponent, *midpoint, *motivity, *sensitivity, *pre_scale;
    const char *ratio_yx, *output_cap, *input_cap, *offset, *rotation, *snap_angle, *snap_threshold;
    int lut_points;
    char lut[BenchLutPoints * 2][24];
    int fork_only;
    struct {
        const char *input_offset, *legacy_cap, *lp_norm, *domain_x, *domain_y, *range_x, *range_y, *input_half_life,
            *scale_half_life, *output_half_life, *axis_snap, *speed_clamp, *ratio_lr, *ratio_ud, *min_time, *max_time;
        int lut_velocity, by_component, y_mode, truncate_carry, fixed_time;
    } extras;
};

extern long long bench_now;

long long ktime_get(void);

const char *bench_configure(const struct bench_setting *setting, int exact_math);

int bench_packet(int *x, int *y);

long long bench_curve(long long speed);

/* The table bench_configure() built, for benchmarks that drive the engine
 * themselves (the userspace pipeline). */
const struct profile_table *bench_table(void);

/* The generated movement pattern: every 61st packet moves up to 2000 counts,
 * the gaps vary by a quarter of the interval, every 997th waits 150 ms. */
#define BenchPattern 4096
#define BenchBigEvery 61
#define BenchPauseEvery 997
#define BenchPauseNs 150000000ll

extern int bench_pattern_x[BenchPattern], bench_pattern_y[BenchPattern];
extern long long bench_pattern_gap[BenchPattern];

void bench_make_pattern(long long step);

/* The pattern's own deterministic random source, shared by the generated
 * sweep settings. */
unsigned bench_next_random(unsigned *state);

/* The eight named curves the timed comparisons run, shared by the kernel
 * math benchmark and the userspace pipeline benchmark. */
struct bench_named {
    const char *name;
    int mode, smoothing;
    const char *acceleration, *exponent, *midpoint, *motivity, *sensitivity, *pre_scale;
};

extern const struct bench_named bench_named_settings[];
extern const int bench_named_count;

/* Fills a neutral setting with the named curve's values; 0 when no such
 * curve exists. */
void bench_neutral_setting(struct bench_setting *s);

int bench_named_setting(const char *name, struct bench_setting *s);

#endif