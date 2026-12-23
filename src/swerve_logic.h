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
#define CMAX_START  4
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

/* ---- car / road (tuning) ------------------------------------------------ */
#define CAR_W       3
#define ROAD_L      6   /* must exceed the highest pos[] at the car rows     */
#define ROAD_R      29  /* must be <= 31                                     */
#define ROAD_MID    16

/* "Straight road" newline position per depth: rises with depth, so row
 * positions fall going down the screen (the line limit is one-sided). */
static const uint8_t base_slope[DEPTH] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

/* Depth entry used by each screen row (top to bottom), one row per buffer.
 * Staggered by one depth unit so that cycling the buffers shows motion. */
#define BUFFERS 3
#define CAR_ROW 7       /* car occupies rows CAR_ROW and CAR_ROW + 1       */
static const uint8_t row_offsets[BUFFERS][ROWS] = {
    {13, 13, 13, 10, 7, 7, 4, 1, 1},
    {15, 15, 12,  9, 9, 6, 3, 3, 0},
    {14, 14, 11, 11, 8, 5, 5, 2, 0}
};

/* Reference implementation: the definition of the slope table. Used on
 * the host, and on the Z80 by the tests to check build_slopes(). */
static void build_slopes_ref(const int8_t *curv, uint8_t *s) {
    int16_t d = 0, bend = 0, v;
    uint8_t k;
    for (k = 0; k < DEPTH; k++) {
        d += curv[k];
        bend += d;
        v = (int16_t)base_slope[k] + (bend >> FP);
        if (v < 0) v = 0;
        if (v > S_MAX) v = S_MAX;
        s[k] = (uint8_t)v;
    }
}

#if defined(__SCCZ80)
/* Hot path, once per step: hand-written Z80 (sccz80 C costs ~15k T-states,
 * more than a SLOW-mode frame). Same result as build_slopes_ref().
 * Uses A, BC, DE, HL only: IX, IY and AF' belong to the ZX81 display.
 * Assumes FP == 6, S_MAX == 30, DEPTH == 16, |d| <= 127 (CURV_MAX <= 7). */
static const int8_t *bs_c;
static const uint8_t *bs_b;
static uint8_t *bs_s;

static void build_slopes(const int8_t *curv, uint8_t *s) {
    bs_c = curv; bs_b = base_slope; bs_s = s;
#asm
    ld   de,(_bs_c)     ; DE = curv pointer
    ld   hl,0           ; HL = bend
    ld   c,l            ; C  = d
    ld   b,16           ; DEPTH
.bs_loop
    ld   a,(de)
    inc  de
    add  a,c            ; d += curv[k]
    ld   c,a
    push de
    ld   e,a            ; DE = (int16) d
    rla
    sbc  a,a
    ld   d,a
    add  hl,de          ; bend += d
    push hl
    add  hl,hl
    add  hl,hl          ; H = bend >> 6
    ld   a,h
    ld   hl,(_bs_b)
    add  a,(hl)         ; v = base[k] + (bend >> 6)
    inc  hl
    ld   (_bs_b),hl
    jp   p,bs_pos
    xor  a              ; v < 0 -> 0
.bs_pos
    cp   31
    jr   c,bs_ok
    ld   a,30           ; v > S_MAX -> S_MAX
.bs_ok
    ld   hl,(_bs_s)
    ld   (hl),a
    inc  hl
    ld   (_bs_s),hl
    pop  hl
    pop  de
    djnz bs_loop
#endasm
}
#else
#define build_slopes build_slopes_ref
#endif

/* Working variables are file-static: sccz80 reaches statics directly but
 * stack locals through library calls (several times slower). */
static const uint8_t *rp_s, *rp_o;
static uint8_t *rp_pos;
static uint8_t rp_l, rp_p, rp_lim;

static void row_pos(const uint8_t *s, const uint8_t *offs, uint8_t *pos) {
    rp_s = s; rp_o = offs; rp_pos = pos;
    rp_p = rp_s[*rp_o++];
    *rp_pos++ = rp_p;
    for (rp_l = ROWS - 1; rp_l; rp_l--) {
        rp_lim = (uint8_t)(rp_p + LINE_SLACK);
        rp_p = rp_s[*rp_o++];
        if (rp_p > rp_lim) rp_p = rp_lim;
        *rp_pos++ = rp_p;
    }
}

#define DRIFT_FP    8   /* drift fraction bits: 256 = one column           */

/* ---- car ---------------------------------------------------------------- */
/* New road position after one step of steering and drift. *drift keeps the
 * fractional part between steps. Drift pushes the car outward: positive
 * curvature bends the road left on screen, so it moves the car right. */
static int16_t car_update(int16_t rx, int8_t steer, int8_t curv0,
                          uint8_t speed, int16_t *drift) {
    int16_t whole;
    *drift += (int16_t)curv0 * speed;
    /* truncate toward zero so left and right curves drift alike */
    whole = (*drift < 0) ? -((-*drift) >> DRIFT_FP) : (*drift >> DRIFT_FP);
    *drift -= whole << DRIFT_FP;
    return rx + steer + whole;
}

static uint8_t car_offroad(int16_t rx) {
    return rx < ROAD_L || rx > ROAD_R - CAR_W;
}

/* Offset of the car's bottom half from directly below its top half. Rows
 * CAR_ROW and CAR_ROW + 1 can have different newline positions; shifting
 * by their difference puts the bottom half under the top half on screen. */
static int8_t car_shear(const uint8_t *pos) {
    return (int8_t)(pos[CAR_ROW + 1] - pos[CAR_ROW]);
}

/* rx is a steady screen position: the byte the car's top half is drawn at
 * in a buffer is rx moved by that buffer's newline position in CAR_ROW,
 * relative to CAR_REF. Without this the car shifts by a column or two
 * every frame as the three buffers (with different newlines) take turns. */
#define CAR_REF 2
static uint8_t car_byte(int16_t rx, const uint8_t *pos) {
    return (uint8_t)(rx - CAR_REF + pos[CAR_ROW]);
}

/* 1 if a car at road position rx lies wholly after the newline of both its
 * rows and inside their 32-byte slots, for the newline positions pos. */
static uint8_t car_fits(int16_t rx, const uint8_t *pos) {
    int16_t top = rx - CAR_REF + pos[CAR_ROW];
    int16_t bot = top + car_shear(pos);
    return top > pos[CAR_ROW] && top + CAR_W - 1 <= 31 &&
           bot > pos[CAR_ROW + 1] && bot + CAR_W - 1 <= 31;
}

/* XOR a 3-byte pattern into the car's place in one row slot. */
static void xor3(uint8_t *p, uint8_t a, uint8_t b, uint8_t c) {
    p[0] ^= a; p[1] ^= b; p[2] ^= c;
}

#endif
