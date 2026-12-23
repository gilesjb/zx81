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
static uchar rx_rec[BUFFERS];         /* car byte last drawn, 0: none     */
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

/* pos: the newline positions the buffer has (or had) when the car is
 * drawn (or erased); the bottom half is shifted to sit under the top. */
static void car_xor(uchar *op, uchar x, const uchar *pos) {
    uchar *top = op + SLOT * CAR_ROW + x;
    xor3(top, CAR_T0, CAR_T1, CAR_T0);
    xor3(top + SLOT + car_shear(pos), CAR_B0, CAR_B1, CAR_B0);
}

static void car_flash(uchar *op, uchar x, const uchar *pos) {
    uchar *top = op + SLOT * CAR_ROW + x;
    xor3(top, FLASH, FLASH, FLASH);
    xor3(top + SLOT + car_shear(pos), FLASH, FLASH, FLASH);
}

/* Bring buffer i up to date with slopes[], rx and hud[]. It is not on
 * screen. Order matters: erase old car, move newlines, draw new car. */
static void draw_buffer(uchar i) {
    uchar *op = buffers[i] + SCENE_OFS;
    uchar *row = op;
    const uchar *art = arts[i];
    uchar *old = pos_rec[i];
    uchar l, o, n, v;

    if (rx_rec[i]) car_xor(op, rx_rec[i], old);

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

    rx_rec[i] = car_byte(rx, old);         /* old[] now holds newpos */
    car_xor(op, rx_rec[i], old);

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
        car_flash(buffers[cur] + SCENE_OFS, rx_rec[cur], pos_rec[cur]);
        for (f = 0; f < FLASH_FRAMES; ) f += frame_wait();
    }
}

/* Nonzero while any key is down. in_Inkey() returns 0 when two or more
 * keys are held, so it cannot tell "all released" from "several held".
 * Reading port $FE with A = 0 selects every keyboard half-row at once
 * (as in_WaitForNoKey does); a 0 bit means a key is down. */
static uchar any_key(void) {
#asm
    xor  a
    in   a, ($fe)
    cpl
    and  $1f
    ld   l, a
    ld   h, 0
#endasm
}

static void wait_any_key(void) {
    while (any_key()) frame_wait();      /* release every key first */
    while (!any_key()) frame_wait();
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
    zx_text(hud, "DIST");                    /* HUD labels, written once */
    zx_text(hud + HUD_LIVES - 6, "LIVES");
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
