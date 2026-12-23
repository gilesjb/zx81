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

#endif
