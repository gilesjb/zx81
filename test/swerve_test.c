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

/* ---- slopes ---- */
static void fill(int8_t *curv, int8_t v) {
    uint8_t k;
    for (k = 0; k < DEPTH; k++) curv[k] = v;
}

static void test_straight_is_base(void) {
    int8_t curv[DEPTH];
    uint8_t s[DEPTH], k, ok = 1;
    fill(curv, 0);
    build_slopes(curv, s);
    for (k = 0; k < DEPTH; k++) if (s[k] != base_slope[k]) ok = 0;
    CHECK(ok);
}

/* Check the two hardware/safety invariants for one curvature pattern. */
static uint8_t invariants_hold(const int8_t *curv) {
    uint8_t s[DEPTH], pos[ROWS], b, l, k;
    build_slopes(curv, s);
    for (k = 0; k < DEPTH; k++) if (s[k] > S_MAX) return 0;
    for (b = 0; b < BUFFERS; b++) {
        row_pos(s, row_offsets[b], pos);
        for (l = 0; l + 1 < ROWS; l++)
            if (pos[l + 1] > pos[l] + LINE_SLACK) return 0;  /* <= 32 chars */
        if (pos[CAR_ROW] >= ROAD_L || pos[CAR_ROW + 1] >= ROAD_L) return 0;
        /* both car halves, at either road edge, sit after their row's
         * newline and inside the 32-byte slot */
        if (!car_fits(ROAD_L, pos) || !car_fits(ROAD_R - CAR_W, pos)) return 0;
    }
    return 1;
}

static void test_invariants_extremes(void) {
    int8_t curv[DEPTH];
    uint8_t k;
    fill(curv, CURV_MAX);           CHECK(invariants_hold(curv));
    fill(curv, -CURV_MAX);          CHECK(invariants_hold(curv));
    for (k = 0; k < DEPTH; k++) curv[k] = (k & 1) ? CURV_MAX : -CURV_MAX;
    CHECK(invariants_hold(curv));
    for (k = 0; k < DEPTH; k++) curv[k] = (k < 4) ? CURV_MAX : -CURV_MAX;
    CHECK(invariants_hold(curv));
    for (k = 0; k < DEPTH; k++) curv[k] = (k < 4) ? -CURV_MAX : CURV_MAX;
    CHECK(invariants_hold(curv));
}

static void test_invariants_generated(void) {
    static track_t t;
    uint16_t n;
    uint8_t ok = 1;
    track_init(&t, SEED);
    for (n = 0; n < 20000; n++) {
        track_step(&t);
        if (!invariants_hold(t.curv)) ok = 0;
    }
    CHECK(ok);
}

static void test_curves_bend_both_ways(void) {
    int8_t curv[DEPTH];
    uint8_t s[DEPTH];
    fill(curv, CURV_MAX);  build_slopes(curv, s);
    CHECK(s[DEPTH - 1] > base_slope[DEPTH - 1]);
    fill(curv, -CURV_MAX); build_slopes(curv, s);
    CHECK(s[DEPTH - 1] < base_slope[DEPTH - 1]);
}

static void test_road_constants(void) {
    CHECK(ROAD_R <= 31);
    CHECK(ROAD_L <= ROAD_MID && ROAD_MID <= ROAD_R - CAR_W);
}


/* build_slopes (asm on the Z80) must equal the C reference exactly. */
static uint8_t same_as_ref(const int8_t *curv) {
    uint8_t s1[DEPTH], s2[DEPTH], k;
    build_slopes(curv, s1);
    build_slopes_ref(curv, s2);
    for (k = 0; k < DEPTH; k++) if (s1[k] != s2[k]) return 0;
    return 1;
}

static void test_build_slopes_matches_ref(void) {
    static track_t t;
    int8_t curv[DEPTH];
    uint16_t n;
    uint8_t k, ok = 1;
    fill(curv, CURV_MAX);  CHECK(same_as_ref(curv));
    fill(curv, -CURV_MAX); CHECK(same_as_ref(curv));
    for (k = 0; k < DEPTH; k++) curv[k] = (k & 1) ? CURV_MAX : -CURV_MAX;
    CHECK(same_as_ref(curv));
    track_init(&t, SEED);
    for (n = 0; n < 20000; n++) {
        track_step(&t);
        if (!same_as_ref(t.curv)) ok = 0;
    }
    CHECK(ok);
}

/* ---- car ---- */
static void test_car_update(void) {
    int16_t drift = 0, rx = ROAD_MID;
    rx = car_update(rx, 1, 0, 16, &drift);
    CHECK(rx == ROAD_MID + 1 && drift == 0);
    rx = car_update(rx, -1, 0, 16, &drift);
    CHECK(rx == ROAD_MID);
    /* 7*16 = 112 per step; 256 per column: column moves on 3rd step */
    rx = car_update(rx, 0, 7, 16, &drift); CHECK(rx == ROAD_MID && drift == 112);
    rx = car_update(rx, 0, 7, 16, &drift); CHECK(rx == ROAD_MID && drift == 224);
    rx = car_update(rx, 0, 7, 16, &drift); CHECK(rx == ROAD_MID + 1 && drift == 80);
    drift = 0;
    rx = car_update(ROAD_MID, 0, -7, 16, &drift);
    CHECK(rx == ROAD_MID && drift == -112);   /* symmetric with +7 */
    rx = car_update(rx, 0, -7, 16, &drift);
    rx = car_update(rx, 0, -7, 16, &drift);
    CHECK(rx == ROAD_MID - 1 && drift == -80);
}

static void test_offroad(void) {
    CHECK(car_offroad(ROAD_L - 1));
    CHECK(!car_offroad(ROAD_L));
    CHECK(!car_offroad(ROAD_R - CAR_W));
    CHECK(car_offroad(ROAD_R - CAR_W + 1));
    CHECK(car_offroad(-5));
}

static void test_xor_even_toggles_restore(void) {
    uint8_t b[3] = {0x09, 0x14, 0x80};
    uint8_t i;
    for (i = 0; i < 10; i++) xor3(b, 0x80, 0x80, 0x80);
    CHECK(b[0] == 0x09 && b[1] == 0x14 && b[2] == 0x80);
    xor3(b, 0x09, 0x14, 0x09);
    xor3(b, 0x09, 0x14, 0x09);
    CHECK(b[0] == 0x09 && b[1] == 0x14 && b[2] == 0x80);
}

int main(void) {
    test_zx_text();
    test_score();
    test_rng_repeatable();
    test_track_repeatable();
    test_track_runway_and_bounds();
    test_seg_max_shrinks();
    test_straight_is_base();
    test_invariants_extremes();
    test_invariants_generated();
    test_curves_bend_both_ways();
    test_road_constants();
    test_build_slopes_matches_ref();
    test_car_update();
    test_offroad();
    test_xor_even_toggles_restore();
    if (failures) { printf("%d FAILED\n", failures); return 1; }
    printf("ALL PASS\n");
    return 0;
}
