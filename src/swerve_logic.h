/*
 * swerve_logic.h - pure game logic for Swerve (no hardware access).
 *
 * Included by src/swerve.c (ZX81) and test/swerve_test.c (host cc and zcc +test).
 * Fixed-width types only: int is 16 bits on the Z80 and 32 bits on the host.
 */
#ifndef SWERVE_LOGIC_H
#define SWERVE_LOGIC_H

#include <stdint.h>
#include <string.h>

/* ZX81 character codes */
#define ZX_SPACE    0x00
#define ZX_0        0x1C
#define ZX_9        0x25
#define ZX_A        0x26

/* ---- HUD text ----------------------------------------------------------- */
static uint8_t zx_code(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(ZX_0 + (c - '0'));
    if (c >= 'A' && c <= 'Z') return (uint8_t)(ZX_A + (c - 'A'));
    return ZX_SPACE;
}

/* Write ASCII text as ZX81 codes; returns the number of bytes written. */
static uint8_t zx_text(uint8_t *dst, const char *src) {
    uint8_t n = 0;
    while (src[n]) { dst[n] = zx_code(src[n]); n++; }
    return n;
}

/* 5-digit score in ZX81 digit codes, saturating at 99999. */
#define SCORE_DIGITS 5

static void score_reset(uint8_t *d) {
    uint8_t i;
    for (i = 0; i < SCORE_DIGITS; i++) d[i] = ZX_0;
}

static void score_inc(uint8_t *d) {
    int8_t i;
    for (i = 0; i < SCORE_DIGITS; i++) if (d[i] != ZX_9) break;
    if (i == SCORE_DIGITS) return;          /* 99999: saturate */
    for (i = SCORE_DIGITS - 1; i >= 0; i--) {
        if (d[i] != ZX_9) { d[i]++; return; }
        d[i] = ZX_0;
    }
}

/* ---- geometry ---------------------------------------------------------- */
#define DEPTH      16   /* depth entries, 0 = at the car, 15 = horizon      */
#define ROWS        9   /* scenery rows on screen                            */
#define FP          6   /* fixed-point fraction bits of bend                 */
#define LINE_SLACK  1   /* hardware: a row may be at most 32 chars           */
#define S_MAX      30   /* max newline position within a 32-byte row slot    */

/* ---- track generation (tuning) ------------------------------------------ */
#define SEED        0xACE1u
#define SEG_MIN     8
#define SEG_MAX     40
#define CMAX_START  2
#define CURV_MAX    7   /* keeps |d| <= 16 * 7 = 112: fits int8 in the asm */
#define LEVEL_STEPS 256
#define RUNWAY      32  /* straight steps at the start of every run          */

/* ---- RNG: 16-bit xorshift (7,9,8), period 65535 ------------------------- */
/* State is passed in, so independent tracks never share a sequence. */
static uint16_t rng_seed(uint16_t s) { return s ? s : 1; }

static uint16_t rng_next(uint16_t *state) {
    uint16_t x = *state;
    x ^= x << 7;
    x ^= x >> 9;
    x ^= x << 8;
    *state = x;
    return x;
}

/* ---- track -------------------------------------------------------------- */
typedef struct {
    int8_t   curv[DEPTH];  /* curvature by depth, [0] = at the car           */
    int8_t   seg_curv;     /* curvature of the segment being fed in          */
    uint8_t  seg_left;     /* steps left in that segment                     */
    uint8_t  cmax;         /* current max |curvature|                        */
    uint16_t level_steps;  /* steps since cmax last went up                  */
    uint16_t rng;          /* generator state                                */
} track_t;

static uint8_t track_seg_max(uint8_t cmax) {
    int16_t m = SEG_MAX - 4 * (int16_t)(cmax - CMAX_START);
    return (uint8_t)(m < SEG_MIN ? SEG_MIN : m);
}

static void track_new_segment(track_t *t) {
    uint16_t r = rng_next(&t->rng);
    uint8_t span = (uint8_t)(track_seg_max(t->cmax) - SEG_MIN + 1);
    t->seg_left = (uint8_t)(SEG_MIN + (uint8_t)(r >> 8) % span);
    if ((uint8_t)r < 85) {                 /* ~1 in 3 straight */
        t->seg_curv = 0;
    } else {
        int8_t c = (int8_t)(1 + ((r >> 4) & 0x0F) % t->cmax);
        t->seg_curv = (r & 0x08) ? c : (int8_t)-c;
    }
}

static void track_init(track_t *t, uint16_t seed) {
    uint8_t k;
    t->rng = rng_seed(seed);
    for (k = 0; k < DEPTH; k++) t->curv[k] = 0;
    t->seg_curv = 0;
    t->seg_left = RUNWAY;
    t->cmax = CMAX_START;
    t->level_steps = 0;
}

/* Advance one depth unit: shift the queue toward the car, feed the horizon. */
static void track_step(track_t *t) {
    memmove(t->curv, t->curv + 1, DEPTH - 1);
    if (t->seg_left == 0) track_new_segment(t);
    t->curv[DEPTH - 1] = t->seg_curv;
    t->seg_left--;
    if (++t->level_steps >= LEVEL_STEPS) {
        t->level_steps = 0;
        if (t->cmax < CURV_MAX) t->cmax++;
    }
}

#endif
