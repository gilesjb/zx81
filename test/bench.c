/*
 * bench.c - T-state cost of the per-step logic, run under z88dk-ticks.
 * Build twice: -DWORK=0 (loop overhead) and -DWORK=1; the difference / N
 * is the cost of one step's logic. See test/bench.sh.
 */
#include "swerve_logic.h"

#define N 100

static track_t t;
static uint8_t s[DEPTH], pos[ROWS];

int main(void) {
    uint8_t n;
    track_init(&t, SEED);
    for (n = 0; n < N; n++) {
#if WORK
        track_step(&t);
        build_slopes(t.curv, s);
        row_pos(s, row_offsets[n % BUFFERS], pos);
#else
        pos[n % BUFFERS] = n;
#endif
    }
    return pos[0] & 1;
}
