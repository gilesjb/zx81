# Swerve Endless Driving Game Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use beads-superpowers:subagent-driven-development (recommended) or beads-superpowers:executing-plans to implement this plan task-by-task. Each Task becomes a bead (`bd create -t task --parent <epic-id>`). Steps within tasks use checkbox (`- [ ]`) syntax for human readability.

**Goal:** Build Swerve, an endless ZX81 driving game where curves come at you from the horizon and you steer against the drift to stay on the road, starting from the `driver.c` newline-shift road demo.

**Architecture:** Pure, hardware-free logic (RNG, track generator, slope builder, row positions, car physics, HUD text, score) lives in `src/swerve_logic.h`. Unit tests run it on the Mac (`cc`) and on an emulated Z80 (`zcc +test` + `z88dk-ticks`). `src/swerve.c` holds everything that touches the ZX81: three display files cycled through `D_FILE`, each updated in place while another one is on screen; frame timing; keyboard; game states. One hot routine, `build_slopes`, is Z80 assembly, checked against its C reference.

**Tech Stack:** C (z88dk, default sccz80 compiler), Z80 assembly (`#asm` in sccz80), `zcc +zx81 -create-app`, `zcc +test` + `z88dk-ticks`, Mac `cc`, the Jam build (`./make.main.kts`), a ZX81 emulator (driven by a person) for Task 7.

**Spec:** `.internal/specs/2026-12-22-swerve-driving-game-design.md` (brainstorming bead `zx81-2vq`, stress-test `zx81-2fv`).

## Global Constraints

- Target: ZX81 with **16K RAM**. Build with `zcc +zx81 -create-app` (sccz80, the compiler `make.main.kts` uses).
- **Line-length limit is strict:** a display row may be at most 32 characters. `LINE_SLACK = 1` is fixed by the hardware.
- Z80 assembly may use **A, BC, DE, HL only**: IX, IY and AF′ belong to the ZX81 display routine in SLOW mode.
- `src/swerve_logic.h` uses **fixed-width types** (`int8_t`, `uint8_t`, `int16_t`, `uint16_t`) only: `int` is 16 bits on the Z80 and 32 bits on the Mac.
- **Both test builds must pass:** the Mac build and the Z80 build under `z88dk-ticks`. Success is the line `ALL PASS`, because `z88dk-ticks` exits 0 when it hits its cycle limit.
- **Top speed: one step per 2 frames** (`STEP_FRAMES_MIN = 2`). This is the user's decision after measurement (see Planning findings).
- `src/driver.c` is **not changed**.
- Controls: **O / P** steer, **Q / A** faster/slower, and they can be held together. 3 lives. Score is distance (5 digits, saturating at 99999). The road comes from a fixed `SEED`.
- Commit messages include the task's bead ID and end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Planning findings (changes from the spec)

These turned up while prototyping the code in this plan. Every code block below was compiled and tested on both the Mac and the Z80 before the plan was written.

1. **`build_slopes` in C is far too slow on the Z80.** Measured under `z88dk-ticks`: about 24,900 T-states per call with sccz80, and about 12,600 with sdcc. A SLOW-mode frame leaves about 13–16k. The plan uses hand-written Z80 for it (about 4,200 T-states), tested against the C reference. The per-step logic totals about 9,050 T-states, and the user chose **top speed = one step per 2 frames** with only this one routine in assembly.
2. **The generator state lives in `track_t`**, not a global. A shared global made two tracks interleave, and the repeatability test caught it.
3. **Drift truncates toward zero.** An arithmetic `>>` rounds toward −∞, so left curves pushed the car out three times sooner than right curves.
4. **`z88dk-ticks` timeouts pass silently.** Its default limit is 100M cycles, the full suite needs about 1.4G, and it exits 0 either way. `run_tests.sh` passes `-counter 4000000000` and checks for `ALL PASS`.
5. **Scenery bytes are restored when a newline moves away.** `driver.c` wrote a space there, which permanently erased any scenery the newline had passed over. `swerve.c` keeps the art as `const` templates and copies the byte back.
6. **Curvature units:** `FP = 6`, `CURV_MAX = 7` (so `|d| ≤ 112` fits a byte in the assembly), `CMAX_START = 2`, `base_slope[k] = k`, `ROAD_L = 6`, `ROAD_R = 29`, `ROAD_MID = 16`. `ROAD_L = 6` is checked by a test: the highest row position at the car's rows is `base[3] + (10 × 7 >> 6) = 4`.

## File Structure

| File | Responsibility | Task |
|---|---|---|
| `src/swerve_logic.h` | Pure logic, in sections: ZX81 text + score (T1), track (T2), slopes + row positions (T3), Z80 `build_slopes` (T4), car (T5) | 1–5 |
| `test/swerve_test.c` | Unit tests for `swerve_logic.h` | 1–5 |
| `test/run_tests.sh` | Builds and runs the tests on the Mac and the Z80; fails unless both print `ALL PASS` | 1 |
| `test/bench.c`, `test/bench.sh` | T-state cost of one step's logic under `z88dk-ticks` | 4 |
| `src/swerve.c` | ZX81 program: display files, drawing, timing, keys, game states, HUD, `-DMEASURE` mode | 6 |
| `.internal/specs/2026-12-22-swerve-driving-game-design.md` | Measured results and tuned constants recorded | 7 |

`build/` is already git-ignored, so test binaries go in `build/test/`. The Jam build compiles `src/*.c` and so picks up `swerve.c` automatically. The header and `test/` are outside its scope.

**Adding a section to the header:** each of Tasks 2–5 adds its block **immediately before the final `#endif`** of `src/swerve_logic.h`. Each test task adds its functions **immediately before `int main(void)`** and its calls **at the end of the list of calls in `main`**, before `if (failures)`.

---

### Task 1: Test harness, ZX81 text and score

**Files:**
- Create: `src/swerve_logic.h`
- Create: `test/swerve_test.c`
- Create: `test/run_tests.sh`

**Interfaces:**
- Consumes: nothing.
- Produces: `ZX_SPACE`, `ZX_0`, `ZX_9`, `ZX_A`; `uint8_t zx_code(char c)`; `uint8_t zx_text(uint8_t *dst, const char *src)` (returns bytes written); `SCORE_DIGITS` (5); `void score_reset(uint8_t *d)`; `void score_inc(uint8_t *d)` (saturates at 99999); the `CHECK(cond)` test macro; `sh test/run_tests.sh`.

**Acceptance Criteria:**
- `sh test/run_tests.sh` builds the tests with `cc` and with `zcc +test`, runs both, and exits 0 only if both print `ALL PASS`.
- `zx_text` maps `A`–`Z`, `0`–`9` and space to ZX81 codes. The score counts 9 → 10 → 100 correctly and stays at 99999.

- [ ] **Step 1: Create the test runner**

`test/run_tests.sh`:
```sh
#!/bin/sh
# Run the Swerve logic tests on the host and on the Z80 (z88dk-ticks).
# Both must pass; the Z80 run is the authoritative one (16-bit int).
# z88dk-ticks exits 0 when it hits its cycle limit, so success is judged
# by the "ALL PASS" line, not only by the exit code.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test

echo "== host =="
cc -std=c99 -Wall -Wextra -Werror -Wno-unused-function -Isrc \
   -o build/test/swerve_test_host test/swerve_test.c
./build/test/swerve_test_host | tee build/test/host.out
grep -q '^ALL PASS$' build/test/host.out

echo "== z80 =="
zcc +test -Isrc -o build/test/swerve_test.bin test/swerve_test.c
z88dk-ticks -counter 4000000000 build/test/swerve_test.bin | tee build/test/z80.out
grep -q '^ALL PASS$' build/test/z80.out
echo "== tests OK =="
```
- [ ] **Step 2: Write the failing tests**

`test/swerve_test.c`:
```c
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
```
- [ ] **Step 3: Run the tests to check they fail**

Run: `sh test/run_tests.sh`
Expected: FAIL. The host compile stops with `swerve_logic.h: No such file or directory`.

- [ ] **Step 4: Write the header**

`src/swerve_logic.h`:
```c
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
```
- [ ] **Step 5: Run the tests to check they pass**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS` under `== host ==` and under `== z80 ==`, then `== tests OK ==`.

- [ ] **Step 6: Commit**

```bash
git add src/swerve_logic.h test/swerve_test.c test/run_tests.sh
git commit -m "swerve: test harness, ZX81 text and score (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 2: Seeded track generator

**Files:**
- Modify: `src/swerve_logic.h` (add a section before the final `#endif`)
- Modify: `test/swerve_test.c`

**Interfaces:**
- Consumes: nothing from Task 1 apart from the header and the test harness.
- Produces: `DEPTH` (16), `ROWS` (9), `FP` (6), `LINE_SLACK` (1), `S_MAX` (30); `SEED`, `SEG_MIN`, `SEG_MAX`, `CMAX_START`, `CURV_MAX` (7), `LEVEL_STEPS`, `RUNWAY`; `uint16_t rng_seed(uint16_t s)`; `uint16_t rng_next(uint16_t *state)`; `track_t { int8_t curv[DEPTH]; int8_t seg_curv; uint8_t seg_left; uint8_t cmax; uint16_t level_steps; uint16_t rng; }`; `uint8_t track_seg_max(uint8_t cmax)`; `void track_init(track_t *t, uint16_t seed)`; `void track_step(track_t *t)`.

**Acceptance Criteria:**
- The same seed gives the same track, and seed + 1 gives a different one. Two tracks stepped alternately don't affect each other.
- A seed of 0 doesn't lock the generator at 0.
- The first `RUNWAY` steps are straight. New curvature always stays within `±cmax`, and `cmax` reaches `CURV_MAX` within 20,000 steps and never goes past it. Both left and right curves appear.
- The longest segment gets shorter as `cmax` goes up, but never below `SEG_MIN`.

- [ ] **Step 1: Write the failing tests**

Add before `int main(void)` in `test/swerve_test.c`:
```c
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
```
Add to the calls in `main`:
```c
    test_rng_repeatable();
    test_track_repeatable();
    test_track_runway_and_bounds();
    test_seg_max_shrinks();
```
- [ ] **Step 2: Run the tests to check they fail**

Run: `sh test/run_tests.sh`
Expected: FAIL. The host compile reports `rng_seed`, `track_t` and the other new names as undeclared.

- [ ] **Step 3: Implement**

Add before the final `#endif` in `src/swerve_logic.h`:
```c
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
```
- [ ] **Step 4: Run the tests to check they pass**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS` on the host and on the Z80.

- [ ] **Step 5: Commit**

```bash
git add src/swerve_logic.h test/swerve_test.c
git commit -m "swerve: seeded track generator (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 3: Slope builder and row positions (C reference)

**Files:**
- Modify: `src/swerve_logic.h` (add a section before the final `#endif`)
- Modify: `test/swerve_test.c`

**Interfaces:**
- Consumes: `DEPTH`, `ROWS`, `FP`, `LINE_SLACK`, `S_MAX`, `CURV_MAX`, `track_t`, `track_init`, `track_step`, `SEED` (Task 2).
- Produces: `CAR_W` (3), `ROAD_L` (6), `ROAD_R` (29), `ROAD_MID` (16); `base_slope[DEPTH]`; `BUFFERS` (3), `CAR_ROW` (7), `row_offsets[BUFFERS][ROWS]`; `void build_slopes_ref(const int8_t *curv, uint8_t *s)`; `build_slopes` (an alias of `build_slopes_ref` until Task 4); `void row_pos(const uint8_t *s, const uint8_t *offs, uint8_t *pos)`.

**Acceptance Criteria:**
- A straight road (all curvature 0) gives exactly `base_slope`.
- For ±`CURV_MAX` at every depth, alternating patterns, and 20,000 generated steps, in every buffer: all slopes are ≤ `S_MAX`; `pos[l+1] ≤ pos[l] + LINE_SLACK` (rows ≤ 32 characters); and `pos[CAR_ROW]`, `pos[CAR_ROW+1]` < `ROAD_L` (the car can't be drawn outside its rows).
- Positive curvature bends the far end up from the base and negative bends it down.
- `ROAD_R ≤ 31` and `ROAD_L ≤ ROAD_MID ≤ ROAD_R − CAR_W`.

- [ ] **Step 1: Write the failing tests**

Add before `int main(void)` in `test/swerve_test.c`:
```c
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
```
Add to the calls in `main`:
```c
    test_straight_is_base();
    test_invariants_extremes();
    test_invariants_generated();
    test_curves_bend_both_ways();
    test_road_constants();
```
- [ ] **Step 2: Run the tests to check they fail**

Run: `sh test/run_tests.sh`
Expected: FAIL. The host compile reports `build_slopes`, `row_pos`, `base_slope`, `ROAD_L` and the other new names as undeclared.

- [ ] **Step 3: Implement**

Add before the final `#endif` in `src/swerve_logic.h`:
```c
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

/* Replaced by a Z80 assembly version on sccz80 in the next task. */
#define build_slopes build_slopes_ref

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
```
- [ ] **Step 4: Run the tests to check they pass**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS` on the host and on the Z80. The Z80 run takes a few seconds.

- [ ] **Step 5: Commit**

```bash
git add src/swerve_logic.h test/swerve_test.c
git commit -m "swerve: slope builder and line-limited row positions (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 4: Z80 assembly `build_slopes` and step benchmark

**Files:**
- Modify: `src/swerve_logic.h` (replace the `#define build_slopes build_slopes_ref` from Task 3)
- Modify: `test/swerve_test.c`
- Create: `test/bench.c`, `test/bench.sh`

**Interfaces:**
- Consumes: `build_slopes_ref`, `base_slope`, `row_pos`, `row_offsets`, `track_*` (Tasks 2–3).
- Produces: `void build_slopes(const int8_t *curv, uint8_t *s)`, which is Z80 assembly under sccz80 and `build_slopes_ref` everywhere else, with exactly the same results; `sh test/bench.sh`, which prints `logic per step: N T-states`.

**Acceptance Criteria:**
- On the Z80, `build_slopes` matches `build_slopes_ref` byte for byte for ±`CURV_MAX`, alternating patterns, and 20,000 generated steps.
- A deliberately broken assembly routine makes the Z80 run fail (this shows the test really covers the assembly).
- `sh test/bench.sh` reports about 9,000 T-states per step (measured during planning: 9,050). If it's above 12,000, stop and report it, because the 2-frame budget assumes about 9k of logic.
- The assembly uses no IX, IY or AF′.

- [ ] **Step 1: Write the failing test**

Add before `int main(void)` in `test/swerve_test.c`:
```c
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
```
Add to the calls in `main`:
```c
    test_build_slopes_matches_ref();
```
- [ ] **Step 2: Run the tests**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS`. This test passes straight away, because `build_slopes` is still the C reference. Its job is to guard the assembly added in Step 3, and Step 5 shows that it catches a broken version.

- [ ] **Step 3: Replace the alias with the assembly version**

In `src/swerve_logic.h`, replace these exact lines:
```c
/* Replaced by a Z80 assembly version on sccz80 in the next task. */
#define build_slopes build_slopes_ref
```
with:
```c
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
```
- [ ] **Step 4: Run the tests to check they pass**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS` on the host and on the Z80.

- [ ] **Step 5: Show the test catches a broken assembly routine, then restore it**

```bash
sed -i.bak 's/    ld   a,h$/    ld   a,h\
    inc  a/' src/swerve_logic.h
sh test/run_tests.sh; echo "exit=$?"
mv src/swerve_logic.h.bak src/swerve_logic.h
sh test/run_tests.sh | tail -1
```
Expected: the first run prints `FAIL line ...` lines under `== z80 ==` and `exit=1`. The host build still passes, because it uses the C reference. The second run prints `== tests OK ==`.

- [ ] **Step 6: Add the benchmark**

`test/bench.c`:
```c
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
```
`test/bench.sh`:
```sh
#!/bin/sh
# Print the T-states one step of Swerve logic costs on the Z80.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test
ticks() {
    zcc +test -Isrc -DWORK=$1 -o build/test/bench$1.bin test/bench.c
    z88dk-ticks build/test/bench$1.bin | sed -n 's/^Ticks: //p'
}
t0=$(ticks 0)
t1=$(ticks 1)
echo "logic per step: $(( (t1 - t0) / 100 )) T-states"
```
- [ ] **Step 7: Run the benchmark**

Run: `sh test/bench.sh`
Expected: `logic per step: 9050 T-states`, give or take a few hundred. Above 12,000 means stop and report.

- [ ] **Step 8: Commit**

```bash
git add src/swerve_logic.h test/swerve_test.c test/bench.c test/bench.sh
git commit -m "swerve: Z80 build_slopes checked against C reference; step benchmark (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 5: Car physics helpers

**Files:**
- Modify: `src/swerve_logic.h` (add a section before the final `#endif`)
- Modify: `test/swerve_test.c`

**Interfaces:**
- Consumes: `ROAD_L`, `ROAD_R`, `ROAD_MID`, `CAR_W` (Task 3).
- Produces: `DRIFT_FP` (8); `int16_t car_update(int16_t rx, int8_t steer, int8_t curv0, uint8_t speed, int16_t *drift)`; `uint8_t car_offroad(int16_t rx)`; `void xor3(uint8_t *p, uint8_t a, uint8_t b, uint8_t c)`.

**Acceptance Criteria:**
- Steering moves `rx` by the steer amount. Drift builds up `curv0 × speed` and moves `rx` one column per 256, against the curve. Positive and negative curvature give mirror-image results (truncation toward zero).
- `car_offroad` is true exactly when `rx < ROAD_L` or `rx > ROAD_R − CAR_W`.
- An even number of `xor3` toggles leaves the bytes unchanged.

- [ ] **Step 1: Write the failing tests**

Add before `int main(void)` in `test/swerve_test.c`:
```c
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
    rx = car_update(rx, 0, 7, 16, &drift); CHECK(rx == ROAD_MID - 1 && drift == 80);
    drift = 0;
    rx = car_update(ROAD_MID, 0, -7, 16, &drift);
    CHECK(rx == ROAD_MID && drift == -112);   /* symmetric with +7 */
    rx = car_update(rx, 0, -7, 16, &drift);
    rx = car_update(rx, 0, -7, 16, &drift);
    CHECK(rx == ROAD_MID + 1 && drift == -80);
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
```
Add to the calls in `main`:
```c
    test_car_update();
    test_offroad();
    test_xor_even_toggles_restore();
```
- [ ] **Step 2: Run the tests to check they fail**

Run: `sh test/run_tests.sh`
Expected: FAIL. The host compile reports `car_update`, `car_offroad` and `xor3` as undeclared.

- [ ] **Step 3: Implement**

Add before the final `#endif` in `src/swerve_logic.h`:
```c
#define DRIFT_FP    8   /* drift fraction bits: 256 = one column           */

/* ---- car ---------------------------------------------------------------- */
/* New road position after one step of steering and drift. *drift keeps the
 * fractional part between steps. Outward direction: see swerve.c tuning. */
static int16_t car_update(int16_t rx, int8_t steer, int8_t curv0,
                          uint8_t speed, int16_t *drift) {
    int16_t whole;
    *drift += (int16_t)curv0 * speed;
    /* truncate toward zero so left and right curves drift alike */
    whole = (*drift < 0) ? -((-*drift) >> DRIFT_FP) : (*drift >> DRIFT_FP);
    *drift -= whole << DRIFT_FP;
    return rx + steer - whole;
}

static uint8_t car_offroad(int16_t rx) {
    return rx < ROAD_L || rx > ROAD_R - CAR_W;
}

/* XOR a 3-byte pattern into the car's place in one row slot. */
static void xor3(uint8_t *p, uint8_t a, uint8_t b, uint8_t c) {
    p[0] ^= a; p[1] ^= b; p[2] ^= c;
}
```
- [ ] **Step 4: Run the tests to check they pass**

Run: `sh test/run_tests.sh`
Expected: `ALL PASS` on the host and on the Z80.

- [ ] **Step 5: Commit**

```bash
git add src/swerve_logic.h test/swerve_test.c
git commit -m "swerve: car steering, drift and off-road helpers (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 6: The ZX81 game program

**Files:**
- Create: `src/swerve.c`

**Interfaces:**
- Consumes: everything in `src/swerve_logic.h` (Tasks 1–5): `track_t`, `track_init`, `track_step`, `build_slopes`, `row_pos`, `row_offsets`, `BUFFERS`, `CAR_ROW`, `ROWS`, `DEPTH`, `car_update`, `car_offroad`, `xor3`, `ROAD_MID`, `SEED`, `zx_text`, `score_reset`, `score_inc`, `SCORE_DIGITS`, `ZX_SPACE`, `ZX_0`.
- Produces: `build/swerve.P` (the game), `build/swerve_measure.P` (built with `-DMEASURE`: runs 100 steps back to back and shows the frames used in the score digits, with `FRAMES` in the message area).

**How it works** (for the reviewer):
- Each display file is laid out as start `NL`, a 31-character HUD row, 14 `NL`s, then 9 scenery slots of 32 bytes, then `NL`. `SCENE_OFS = 46`.
- Each step: advance the track and rebuild the slopes. Then `car_update`. If the car is off the road, crash (nothing is drawn). Otherwise update the next buffer in this order: erase old car → move newlines (restoring scenery bytes) → draw new car → copy the HUD. Then flip `D_FILE` to it.
- Timing counts elapsed `FRAMES` (they count down) and adds `speed × elapsed` to `acc`. A step runs when `acc ≥ STEP`, and the backlog is dropped. Speed runs from `STEP/4` to `STEP/2`, so a step happens every 4 down to every 2 frames.
- Keys are read every frame with `in_KeyPressed`. Throttle applies straight away, with auto-repeat every `THROTTLE_FRAMES`. Steering queues up to ±2 columns, auto-repeating every `STEER_FRAMES`, and is applied at the next step.
- Crash: XOR inverse video into the on-screen buffer's 6 car bytes `FLASH_TOGGLES` (an even number of) times, so the buffer ends unchanged. Then lose a life and respawn at `ROAD_MID` with `SPEED_MIN`.
- States: the program starts in game over (`GAME OVER` in the HUD), waits for all keys to be released, then any key starts a new game with the same seed. When lives reach 0 it goes back to game over.

**Acceptance Criteria:**
- `zcc +zx81 -create-app -o build/swerve.bin src/swerve.c` and the `-DMEASURE` build both compile with **no warnings**.
- `./make.main.kts` completes, compiling `src/swerve.c` along with the other programs.
- `sh test/run_tests.sh` still passes.
- No code path writes car bytes at an `rx` that failed `car_offroad`.

- [ ] **Step 1: Write the program**

`src/swerve.c`:
```c
#if 0
zcc +zx81 -create-app -o build/swerve.bin "$0"; exit
#endif

/*
 * Swerve: an endless ZX81 driving game (requires 16K RAM).
 *
 * The road is bent by moving each scenery row's newline within its 32-byte
 * slot (see driver.c). Three display files are cycled; each records the
 * newline positions and car position it was last drawn with, so it can be
 * updated in place while another one is on screen.
 *
 * Keys: O/P steer, Q/A faster/slower. Spec:
 * .internal/specs/2026-12-22-swerve-driving-game-design.md
 */

#include <zx81.h>
#include <input.h>
#include <intrinsic.h>
#include <string.h>
#include "swerve_logic.h"

#define uchar unsigned char

/* ---- timing and controls (tuning) ---- */
#define STEP            32  /* acc units per step                           */
#define STEP_FRAMES_MIN 2   /* top speed: one step per 2 frames (measured)  */
#define SPEED_MAX       (STEP / STEP_FRAMES_MIN)
#define SPEED_MIN       (STEP / 4)  /* slowest: one step per 4 frames       */
#define THROTTLE_FRAMES 4   /* frames per speed change while Q/A held       */
#define STEER_FRAMES    3   /* frames per column while O/P held             */
#define STEER_PENDING   2   /* max columns of steering queued for one step  */
#define LIVES           3
#define FLASH_FRAMES    5   /* frames per crash-flash toggle                */
#define FLASH_TOGGLES   10  /* must be even: buffer ends unchanged          */
#define CRASH_FRAMES    (FLASH_FRAMES * FLASH_TOGGLES)

/* ---- display file layout ---- */
#define NL        0x76
#define HUD_LEN   31
#define SLOT      32                      /* bytes per scenery row slot     */
#define SCENE_OFS (1 + HUD_LEN + 14)      /* start, HUD row, 14 newlines    */
#define ART_LEN   (ROWS * SLOT)
#define BUF_LEN   (SCENE_OFS + ART_LEN + 1)

/* car glyphs, XORed in: row 1 = half-grey '=' half-grey, row 2 = black, upper grey, black */
#define CAR_T0 0x09
#define CAR_T1 0x14
#define CAR_B0 0x80
#define CAR_B1 0x0a
#define FLASH  0x80                       /* XOR mask: inverse video        */

/* ---- scenery art (from driver.c, car removed) ---- */
#define _ X(0x00) // space
#define L X(0x76) // newline
#define B X(0x80) // black square
#define G X(0x08) // grey square
#define U X(0x0a) // upper half grey
#define D X(0x09) // bottom half grey

#define SCREEN0 \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D _ _ _ D \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U _ _ _ U \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G _ _ _ _ _ _ _ G G \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ D D _ _ _ _ _ _ _ _ _ _ _ _ _ D D \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ U U _ _ _ _ _ _ _ _ _ _ _ _ _ U U \
    L _ _ _ _ _ _ _ _ G G G _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G G \
    L _ _ D D D _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D D D \
    L _ _ U U U _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U U U

#define SCREEN1 \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G _ _ _ _ _ G \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D D _ _ _ _ _ _ _ _ _ D D \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U U _ _ _ _ _ _ _ _ _ U U \
    L _ _ _ _ _ _ _ _ _ _ _ _ G G _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G \
    L _ _ _ _ _ _ D D D _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D D D \
    L _ _ _ _ _ _ U U U _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U U U \
    L G G G _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G G

#define SCREEN2 \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G _ G \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D _ _ _ _ _ _ _ D \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U _ _ _ _ _ _ _ U \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G _ _ _ _ _ _ _ _ _ _ _ G G \
    L _ _ _ _ _ _ _ _ _ _ D D _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ D D \
    L _ _ _ _ _ _ _ _ _ _ U U _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ U U \
    L _ _ _ _ G G G _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ G G G \
    L _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _ _

#define X(c) c,
static const uchar art0[ART_LEN] = { SCREEN0 };
static const uchar art1[ART_LEN] = { SCREEN1 };
static const uchar art2[ART_LEN] = { SCREEN2 };
#undef X

static const uchar *arts[BUFFERS] = { art0, art1, art2 };

/* ---- state ---- */
static uchar buf0[BUF_LEN], buf1[BUF_LEN], buf2[BUF_LEN];
static uchar *buffers[BUFFERS] = { buf0, buf1, buf2 };
static uchar pos_rec[BUFFERS][ROWS];  /* newline positions last drawn     */
static uchar rx_rec[BUFFERS];         /* car position last drawn, 0: none */
static uchar cur;                     /* buffer on screen                 */

static track_t track;
static uchar slopes[DEPTH], newpos[ROWS];
static uchar hud[HUD_LEN];
static uchar score[SCORE_DIGITS];
static uchar lives;

static int16_t rx, drift;
static int8_t steer;
static uchar speed;
static uint16_t acc;

static unsigned int k_left, k_right, k_fast, k_slow;
static uchar steer_wait, throttle_wait;

static uchar **DFILE = (uchar **)0x400C;
static uchar *FRAMES = (uchar *)0x4034;
static uchar last_frame;

/* ---- display ---- */
static void init_buffer(uchar *buf, const uchar *art) {
    memset(buf, NL, SCENE_OFS);
    memset(buf + 1, ZX_SPACE, HUD_LEN);
    memcpy(buf + SCENE_OFS, art, ART_LEN);   /* each slot starts with NL   */
    buf[BUF_LEN - 1] = NL;
}

static void car_xor(uchar *op, uchar x) {
    xor3(op + SLOT * CAR_ROW + x, CAR_T0, CAR_T1, CAR_T0);
    xor3(op + SLOT * (CAR_ROW + 1) + x, CAR_B0, CAR_B1, CAR_B0);
}

static void car_flash(uchar *op, uchar x) {
    xor3(op + SLOT * CAR_ROW + x, FLASH, FLASH, FLASH);
    xor3(op + SLOT * (CAR_ROW + 1) + x, FLASH, FLASH, FLASH);
}

/* Bring buffer i up to date with slopes[], rx and hud[]. It is not on
 * screen. Order matters: erase old car, move newlines, draw new car. */
static void draw_buffer(uchar i) {
    uchar *op = buffers[i] + SCENE_OFS;
    uchar *row = op;
    const uchar *art = arts[i];
    uchar *old = pos_rec[i];
    uchar l, o, n, v;

    if (rx_rec[i]) car_xor(op, rx_rec[i]);

    row_pos(slopes, row_offsets[i], newpos);
    for (l = 0; l < ROWS; l++) {
        o = old[l];
        n = newpos[l];
        if (o != n) {
            v = art[SLOT * l + o];           /* restore the scenery byte   */
            row[o] = (v == NL) ? ZX_SPACE : v;
            row[n] = NL;
            old[l] = n;
        }
        row += SLOT;
    }

    car_xor(op, (uchar)rx);
    rx_rec[i] = (uchar)rx;

    memcpy(buffers[i] + 1, hud, HUD_LEN);
}

static void flip_to(uchar i) {
    *DFILE = buffers[i];
    cur = i;
}

/* ---- HUD: "DIST 00000  GAME OVER  LIVES 3" ---- */
#define HUD_DIST  5
#define HUD_MSG   12
#define HUD_LIVES 29

static void hud_update(void) {
    memcpy(hud + HUD_DIST, score, SCORE_DIGITS);
    hud[HUD_LIVES] = (uchar)(ZX_0 + lives);
}

static void hud_message(const char *msg) {
    memset(hud + HUD_MSG, ZX_SPACE, 9);
    zx_text(hud + HUD_MSG, msg);
}

/* Copy hud[] into every buffer: used when no steps are running. */
static void hud_show_all(void) {
    uchar i;
    for (i = 0; i < BUFFERS; i++) memcpy(buffers[i] + 1, hud, HUD_LEN);
}

/* ---- timing and input ---- */
/* Wait for the next frame; return the number of frames that passed. */
static uchar frame_wait(void) {
    uchar now, el;
    do {
        intrinsic_halt();
        now = *FRAMES;
    } while (now == last_frame);
    el = (uchar)(last_frame - now);      /* FRAMES counts down */
    last_frame = now;
    return el;
}

/* Per-frame controls: throttle applies at once, steering queues up. */
static void read_controls(uchar el) {
    uchar l = in_KeyPressed(k_left) != 0;
    uchar r = in_KeyPressed(k_right) != 0;
    uchar f = in_KeyPressed(k_fast) != 0;
    uchar s = in_KeyPressed(k_slow) != 0;

    if (l != r) {
        if (steer_wait <= el) {
            steer_wait = STEER_FRAMES;
            if (l && steer > -STEER_PENDING) steer--;
            if (r && steer < STEER_PENDING) steer++;
        } else {
            steer_wait -= el;
        }
    } else {
        steer_wait = 0;                  /* next press moves at once */
    }

    if (f != s) {
        if (throttle_wait <= el) {
            throttle_wait = THROTTLE_FRAMES;
            if (f && speed < SPEED_MAX) speed++;
            if (s && speed > SPEED_MIN) speed--;
        } else {
            throttle_wait -= el;
        }
    } else {
        throttle_wait = 0;
    }
}

/* ---- game ---- */
static void reset_car(void) {
    rx = ROAD_MID;
    drift = 0;
    steer = 0;
    speed = SPEED_MIN;
    acc = 0;
}

static void new_game(void) {
    track_init(&track, SEED);
    score_reset(score);
    lives = LIVES;
    reset_car();
    hud_message("");
    hud_update();
}

/* One step along the track. Returns 1 if the car left the road; in that
 * case nothing is drawn and rx keeps the last on-road position. */
static uchar step(void) {
    int16_t nrx;
    uchar nxt;

    track_step(&track);
    build_slopes(track.curv, slopes);
    nrx = car_update(rx, steer, track.curv[0], speed, &drift);
    steer = 0;
    if (car_offroad(nrx)) return 1;
    rx = nrx;

    score_inc(score);
    hud_update();
    nxt = (uchar)(cur == BUFFERS - 1 ? 0 : cur + 1);
    draw_buffer(nxt);
    flip_to(nxt);
    return 0;
}

/* Flash the car in the on-screen buffer; an even number of toggles leaves
 * it exactly as it was, so the buffer records stay true. */
static void crash(void) {
    uchar t, f;
    for (t = 0; t < FLASH_TOGGLES; t++) {
        car_flash(buffers[cur] + SCENE_OFS, rx_rec[cur]);
        for (f = 0; f < FLASH_FRAMES; ) f += frame_wait();
    }
}

static void wait_any_key(void) {
    while (in_Inkey()) frame_wait();     /* release first */
    while (!in_Inkey()) frame_wait();
}

#ifdef MEASURE
/* Run 100 steps back to back and show the frames they took in the HUD
 * score digits. Frames per step = shown / 100. */
static void measure(void) {
    uint16_t *frames16 = (uint16_t *)0x4034;  /* bit 15 is a ROM flag */
    uint16_t start, used, n;
    new_game();
    start = *frames16 & 0x7FFF;
    for (n = 0; n < 100; n++) {
        if (step()) reset_car();
    }
    used = (start - (*frames16 & 0x7FFF)) & 0x7FFF;
    score_reset(score);
    for (n = 0; n < used; n++) score_inc(score);
    hud_message("FRAMES");
    hud_update();
    hud_show_all();
    for (;;) frame_wait();
}
#endif

void main(void) {
    uchar i, el;

    for (i = 0; i < BUFFERS; i++) {
        init_buffer(buffers[i], arts[i]);
        rx_rec[i] = 0;
    }
    k_left = in_LookupKey('O');
    k_right = in_LookupKey('P');
    k_fast = in_LookupKey('Q');
    k_slow = in_LookupKey('A');
    last_frame = *FRAMES;

    new_game();
    build_slopes(track.curv, slopes);
    draw_buffer(0);
    flip_to(0);

#ifdef MEASURE
    measure();
#endif

    for (;;) {
        /* OVER */
        hud_message("GAME OVER");
        hud_show_all();
        wait_any_key();
        new_game();
        hud_show_all();

        /* PLAY / CRASH */
        while (lives) {
            el = frame_wait();
            read_controls(el);
            acc += (uint16_t)speed * el;
            if (acc >= STEP) {
                acc -= STEP;
                if (acc >= STEP) acc = 0;    /* never run two steps late */
                if (step()) {
                    crash();
                    lives--;
                    reset_car();
                    hud_update();
                    hud_show_all();
                    last_frame = *FRAMES;
                }
            }
        }
    }
}
```
- [ ] **Step 2: Build the game and the measurement build**

```bash
zcc +zx81 -create-app -o build/swerve.bin src/swerve.c
zcc +zx81 -create-app -DMEASURE -o build/swerve_measure.bin src/swerve.c
ls -l build/swerve.P build/swerve_measure.P
```
Expected: no warnings or errors, and both `.P` files exist (about 8 KB each).

- [ ] **Step 3: Run the Jam build and the tests**

Run: `./make.main.kts && sh test/run_tests.sh | tail -1`
Expected: the Jam output includes `exec 'zcc' ... 'src/swerve.c'` and ends with `COMPLETED`, then `== tests OK ==`.

- [ ] **Step 4: Commit**

```bash
git add src/swerve.c
git commit -m "swerve: ZX81 game program (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 7: Measure, tune and verify on the emulator (needs a person)

This task can't be automated: it needs a ZX81 emulator (or real hardware) and someone looking at the screen. The agent prepares the builds, the person runs the checks and reports back, and the agent changes constants and records the results.

**Files:**
- Modify: `src/swerve.c` and `src/swerve_logic.h` (tuning constants and art only)
- Modify: `.internal/specs/2026-12-22-swerve-driving-game-design.md` (record the results)

**Interfaces:**
- Consumes: `build/swerve.P`, `build/swerve_measure.P` (Task 6).
- Produces: tuned constants, and a "Measured results" section in the spec.

**Acceptance Criteria:**
- The measurement build shows **≤ 200 frames per 100 steps** (≤ 2 frames per step, matching `STEP_FRAMES_MIN = 2`). If it shows more, stop and report the number. Don't raise `STEP_FRAMES_MIN` without the user agreeing.
- Every item in the emulator checklist below passes, as confirmed by the person.
- After any tuning change, `sh test/run_tests.sh` and `./make.main.kts` still pass. If `CURV_MAX`, `ROAD_L`, `ROAD_R` or `base_slope` change, the invariant tests must still pass. Never change the asserts.

- [ ] **Step 1: Measure the real step cost**

Rebuild if needed (`zcc +zx81 -create-app -DMEASURE -o build/swerve_measure.bin src/swerve.c`). Ask the person to load `build/swerve_measure.P`, wait for the HUD to show `FRAMES`, and report the 5-digit number. Expected: ≤ 00200.

- [ ] **Step 2: Playtest checklist**

Ask the person to load `build/swerve.P` and confirm each item:
1. It starts with `GAME OVER` in the HUD, and any key starts a game.
2. The first stretch of road is straight. Curves then appear at the horizon and sweep toward the car.
3. In a curve, the car drifts toward the outside, and more strongly at higher speed.
4. O and P steer even while Q or A is held. Steering is still responsive at the slowest speed.
5. Q and A visibly change how fast the scenery moves.
6. Leaving the road flashes the car, costs a life (`LIVES` goes down), and respawns it in the middle of the road. The third crash shows `GAME OVER`.
7. After a restart, the road is the same as the first run.
8. At the sharpest curves in **both** directions there are no display glitches: no row wrapping or jumping, and no extra rows.
9. The distance counter goes up. No stray car or flash glyphs are left on the road.
10. The road edges the player can see match where crashes happen.

- [ ] **Step 3: Tune**

For each failed or poor item, change only the relevant constant and rebuild. Constants and what they control:
- How strongly curves push the car: `DRIFT_FP`. If the drift goes the wrong way (toward the inside), flip the sign of `whole` in `car_update` and the matching expectations in `test_car_update`.
- How sharp and how frequent curves are: `CMAX_START`, `LEVEL_STEPS`, `SEG_MIN`, `SEG_MAX`. Keep `CURV_MAX ≤ 7`, which the assembly relies on.
- How the straight road looks: `base_slope`.
- Steering and throttle feel: `STEER_FRAMES`, `THROTTLE_FRAMES`, `STEER_PENDING`.
- Item 10 (edges): adjust `ROAD_L`/`ROAD_R`/`ROAD_MID`, or redraw the `SCREEN0`–`2` art in `swerve.c` with edge markers at those columns. Keep each art row exactly 32 tokens (`L` + 31).

After each change run `sh test/run_tests.sh` (must print `== tests OK ==`) and rebuild, then repeat the relevant checklist items.

- [ ] **Step 4: Record the results in the spec**

Add to the end of `.internal/specs/2026-12-22-swerve-driving-game-design.md`:
```markdown
## Measured results (Task 7)

- Frames per 100 steps (measurement build): <number the person reported>
- Logic per step (`test/bench.sh`): <number> T-states
- Tuned constants: <every constant changed from the plan, as NAME old → new>
- Checklist: all 10 items confirmed on <emulator name/version or real hardware>
```
Fill in every field with real values. Leave nothing as `<...>`.

- [ ] **Step 5: Commit**

```bash
git add src/swerve.c src/swerve_logic.h .internal/specs/2026-12-22-swerve-driving-game-design.md
git commit -m "swerve: tuned on emulator; record measured results (<task-bead-id>)

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

## Spec coverage

| Spec requirement | Task |
|---|---|
| Endless road from a fixed seed; restarting gives the same road | 2 (generator, tests), 6 (`new_game` uses `SEED`), 7 (item 7) |
| O/P steer, Q/A throttle, held together; keys read every frame | 6 (`read_controls`, `in_KeyPressed`), 7 (item 4) |
| Drift toward the outside, stronger with speed | 5 (`car_update`), 7 (item 3) |
| Crash, flash, lose a life, respawn at `ROAD_MID`/`SPEED_MIN`; 3 lives; game over | 5 (`car_offroad`, `xor3`), 6 (`crash`, main loop), 7 (item 6) |
| 5-digit distance score that stops at 99999 | 1 (`score_inc`), 6 (HUD) |
| Difficulty rises (`cmax`, shorter segments) up to `CURV_MAX` | 2 |
| Game over waits for keys released, then any key; starts in game over | 6 (`wait_any_key`), 7 (item 1) |
| Curvature queue and double-sum slope table | 2, 3 |
| Strict 32-character line limit (`LINE_SLACK = 1`); `base[]` positions fall down the screen | 3 (`row_pos`, invariant tests), 7 (item 8) |
| Draw order: erase old car → move newlines → draw new car → HUD | 6 (`draw_buffer`) |
| Car in road coordinates; safe by construction (`ROAD_L` above the car rows' positions) | 3 (test), 5, 6 |
| HUD row (31 characters) in each buffer | 6 |
| Elapsed-frame timing; top speed measured | 4 (bench), 6 (`frame_wait`, `-DMEASURE`), 7 (step 1) |
| `SPEED_MIN` gives a step at least every 4 frames | 6 (`SPEED_MIN = STEP/4`) |
| Crash flash XORed into the on-screen buffer an even number of times | 5 (test), 6 (`crash`) |
| Fixed-width types; tests on the Mac and the Z80 | 1 (`run_tests.sh`), all logic tasks |
| 16K RAM requirement | Global Constraints, 6 (header comment) |
| Possible art redraw for road edges | 7 (item 10, step 3) |
| Deferred: reward for speed | Not in this plan. The user deferred it during the stress-test (spec Parking Lot) |
| Deferred: best score | Not in this plan. Not included, per the spec |
