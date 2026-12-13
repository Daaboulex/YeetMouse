/* The shared movement pattern and the fake clock of the benchmark harness:
 * the kernel math timing and the userspace pipeline timing both run on it,
 * so neither duplicates the other's pattern code. */
#include "bench.h"

long long bench_now;

long long ktime_get(void) {
    return bench_now;
}

int bench_pattern_x[BenchPattern], bench_pattern_y[BenchPattern];
long long bench_pattern_gap[BenchPattern];

unsigned bench_next_random(unsigned *state) {
    *state = *state * 1103515245u + 12345u;
    return *state >> 16;
}

void bench_make_pattern(long long step) {
    unsigned state = 20261009u;

    for (int i = 0; i < BenchPattern; i++) {
        int big = i % BenchBigEvery == BenchBigEvery - 1;

        bench_pattern_x[i] = big ? (int) (bench_next_random(&state) % 4001) - 2000 : (int) (bench_next_random(&state) % 121) - 60;
        bench_pattern_y[i] = big ? (int) (bench_next_random(&state) % 4001) - 2000 : (int) (bench_next_random(&state) % 61) - 30;
        bench_pattern_gap[i] = step - step / 4 + (long long) (bench_next_random(&state) % (unsigned) (step / 2 + 1));
        if (i % BenchPauseEvery == BenchPauseEvery - 1)
            bench_pattern_gap[i] = BenchPauseNs;
    }
}