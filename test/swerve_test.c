/*
 * swerve_test.c - unit tests for src/swerve_logic.h.
 * Built twice by test/run_tests.sh: host cc, and zcc +test under z88dk-ticks.
 * Prints "ALL PASS" and returns 0 on success; returns 1 on any failure.
 */
#include <stdio.h>
#include "swerve_logic.h"

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)


/* ---- HUD ---- */
static void test_zx_text(void) {
    uint8_t buf[8];
    CHECK(zx_text(buf, "A9 Z") == 4);
    CHECK(buf[0] == ZX_A && buf[1] == ZX_9 && buf[2] == ZX_SPACE && buf[3] == ZX_A + 25);
}

static void test_score(void) {
    uint8_t d[SCORE_DIGITS];
    uint16_t n;
    score_reset(d);
    for (n = 0; n < 9; n++) score_inc(d);
    CHECK(d[4] == ZX_9 && d[3] == ZX_0);
    score_inc(d);
    CHECK(d[4] == ZX_0 && d[3] == ZX_0 + 1);
    for (n = 0; n < 90; n++) score_inc(d);
    CHECK(d[2] == ZX_0 + 1 && d[3] == ZX_0 && d[4] == ZX_0);  /* 100 */
    for (n = 0; n < SCORE_DIGITS; n++) d[n] = ZX_9;
    score_inc(d);
    for (n = 0; n < SCORE_DIGITS; n++) CHECK(d[n] == ZX_9);  /* saturates */
}

/* ---- RNG and track ---- */
static void test_rng_repeatable(void) {
    uint16_t a[8], st;
    uint8_t i;
    st = rng_seed(SEED);
    for (i = 0; i < 8; i++) a[i] = rng_next(&st);
    st = rng_seed(SEED);
    for (i = 0; i < 8; i++) CHECK(rng_next(&st) == a[i]);
    st = rng_seed(SEED + 1);
    CHECK(rng_next(&st) != a[0]);
    st = rng_seed(0);                  /* 0 would lock xorshift at 0 */
    CHECK(rng_next(&st) != 0);
}

static void test_track_repeatable(void) {
    static track_t t1, t2;
    uint16_t n;
    uint8_t k, same = 1;
    track_init(&t1, SEED);
    track_init(&t2, SEED);
    for (n = 0; n < 2000; n++) { track_step(&t1); track_step(&t2); }
    for (k = 0; k < DEPTH; k++) if (t1.curv[k] != t2.curv[k]) same = 0;
    CHECK(same);
    track_init(&t2, SEED + 1);
    for (n = 0; n < 2000; n++) track_step(&t2);
    same = 1;
    for (k = 0; k < DEPTH; k++) if (t1.curv[k] != t2.curv[k]) same = 0;
    CHECK(!same);
}

static void test_track_runway_and_bounds(void) {
    static track_t t;
    uint16_t n;
    uint8_t ok = 1, saw_curve = 0, saw_left = 0, saw_right = 0;
    track_init(&t, SEED);
    for (n = 0; n < RUNWAY - DEPTH; n++) track_step(&t);
    for (n = 0; n < DEPTH; n++) if (t.curv[n] != 0) ok = 0;
    CHECK(ok);                          /* runway is straight */
    ok = 1;
    for (n = 0; n < 20000; n++) {
        int8_t c;
        track_step(&t);
        c = t.curv[DEPTH - 1];
        if (c > (int8_t)t.cmax || c < -(int8_t)t.cmax) ok = 0;
        if (t.cmax > CURV_MAX) ok = 0;
        if (c) saw_curve = 1;
        if (c < 0) saw_left = 1;
        if (c > 0) saw_right = 1;
    }
    CHECK(ok);
    CHECK(saw_curve && saw_left && saw_right);
    CHECK(t.cmax == CURV_MAX);          /* 20000 steps reaches max level */
}

static void test_seg_max_shrinks(void) {
    CHECK(track_seg_max(CMAX_START) == SEG_MAX);
    CHECK(track_seg_max(CURV_MAX) < SEG_MAX);
    CHECK(track_seg_max(CURV_MAX) >= SEG_MIN);
}


int main(void) {
    test_zx_text();
    test_score();
    test_rng_repeatable();
    test_track_repeatable();
    test_track_runway_and_bounds();
    test_seg_max_shrinks();
    if (failures) { printf("%d FAILED\n", failures); return 1; }
    printf("ALL PASS\n");
    return 0;
}
