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


int main(void) {
    test_zx_text();
    test_score();
    if (failures) { printf("%d FAILED\n", failures); return 1; }
    printf("ALL PASS\n");
    return 0;
}
