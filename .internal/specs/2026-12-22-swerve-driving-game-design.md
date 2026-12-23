# Swerve: endless driving game, design

- **Date:** 2026-12-22
- **Status:** Approved in brainstorming (session bead `zx81-2vq`), revised by stress-test (`zx81-2fv`)
- **Requires:** ZX81 with 16K RAM (the demo already needs it: `driver.P` is 3951 bytes)
- **Based on:** `src/driver.c`, the newline-shift road demo

## Goal

Turn the `driver.c` road demo into a game you can play. The road is endless and has curves that
come toward you from the horizon. You steer against the drift in each curve and try to stay on
the road as long as you can. The demo stays as it is. The game is a new program.

## Files

| File | Purpose |
|---|---|
| `src/swerve.c` | The ZX81 program: display buffers, renderer, input, game states, main loop. The Jam build (`make.main.kts`, `src/*.c`) picks it up automatically. |
| `src/swerve_logic.h` | Pure logic with no hardware dependencies: RNG, track generator, slope builder, row positions, score digits. Uses only fixed-width types (`int16_t`, `uint8_t`), because `int` is 16 bits on the Z80 and 32 bits on the Mac. Included by `swerve.c` and by the tests. |
| `test/swerve_test.c` | Unit tests, built twice: with the Mac's `cc`, and for the Z80 with `zcc +test`, run under `z88dk-ticks` (not part of the Jam build). |
| `src/driver.c` | Not changed. |

## Rules

- The road is endless and generated from a **fixed seed**, so every run is the same road and players can learn it.
- Controls: **O / P** steer left and right. **Q / A** raise and lower the speed. Steering and
  throttle can be held at the same time.
- **Drift:** curves push the car toward the outside, more strongly at higher speed.
- **Crash:** leaving the road makes the car flash for about 50 frames and costs one life. The car
  then reappears in the middle of the road at `SPEED_MIN`. Its position along the track is kept.
- **Lives:** 3. When they run out the game goes to the game-over state.
- **Score:** distance in steps, shown as 5 decimal digits. When it passes 99999 it stays at 99999.
- **Difficulty:** curves get sharper (`cmax` goes up) and segments get shorter as distance grows,
  up to `CURV_MAX`.
- **Game over:** the HUD shows `GAME OVER` and the score. Any key restarts with the same seed.
  The game waits for all keys to be released first. The program starts in this state, so there
  is no separate title screen.
- Not included: a best-score display (it would be easy to add later).
- **Known gap (deferred):** score is distance only, so driving slowly is the safest way to score.
  Rewarding speed is left until the game is playable (see Stress Test Results).

## Structure

### Track generator (`swerve_logic.h`)
- A 16-bit xorshift RNG. Its state is reset to `SEED` at the start of every run.
- A segment is a curvature in `[-cmax, +cmax]` and a length in `[SEG_MIN, SEG_MAX]` steps. About
  1 in 3 segments is straight (curvature 0).
- `cmax` starts at `CMAX_START` and goes up by 1 every `LEVEL_STEPS` steps, up to `CURV_MAX`.
  `SEG_MAX` goes down as the level goes up, but never below `SEG_MIN`.
- `curv[16]` is a queue of curvature by depth: index 0 is at the car, index 15 is at the horizon.
  Each step moves every entry down one place and puts the generator's next value at index 15.

### Slope builder (`swerve_logic.h`)
The car moves one depth unit per step. That matches what one buffer flip already shows, through
the staggered rows of `offsets[3][9]`. Once per step, the builder works out:

```
d = 0; bend = 0
for k = 0..15:
    d    += curv[k]
    bend += d
    s[k]  = clamp(base[k] + (bend >> FP), 0, S_MAX)
```

- `FP = 6` fractional bits.
- `base[]` is the table that makes the road look straight. It starts as `straight_center` and is
  adjusted by eye.
- **Row positions:** `row_pos(s, offsets[i], pos[9])` gives each screen row's newline position
  for buffer `i`: `pos[l] = s[offsets[i][l]]`. **Line-length limit:** screen row `l` is
  `31 − pos[l] + pos[l+1]` characters long. **The 32-character limit is strict** (confirmed by
  the user; this is why `driver.c` uses 31-character rows). A longer row makes the ROM's display
  interrupt start the next row in the middle of this one. Rows can be as much as 3 depth entries
  apart, so the limit is applied to the row positions rather than to the depth table: going down
  the screen, `pos[l+1] = min(pos[l+1], pos[l] + LINE_SLACK)`, with **`LINE_SLACK = 1` fixed**.
- **Limit is one-sided:** row positions can drop by any amount going down the screen, but can
  only rise by 1 per row. So `base[]` must have positions that **drop going down the screen**,
  with its steepness chosen so left and right curves get about the same room. `straight_center`
  (about −3 per row) is the starting point.

### Renderer (`swerve.c`)
- Three display files, set up like `driver.c` (`TOP` + 9 scenery rows of 32 bytes + `TAIL`). The
  difference is that display row 1 is a 31-character **HUD row**, so the scenery starts at
  `buf + 15 + HUD_LEN`.
- Per step, the next buffer (which is not on screen) is updated in this order:
  1. **Erase the old car** by XORing it at `op + rxs[i]` (the buffer's previous road position).
  2. **Move each row's newline:** write a space at the old position and `0x76` at the new one.
  3. **Draw the new car** by XORing it at `op + rx`.
  4. Write the HUD digits and lives into that buffer's HUD row.

  This order fixes the `driver.c` bug where an old car's XOR could land on a newly moved newline.
- Each buffer records the 9 row positions `pos[]` it was last drawn with, and its `rxs[i]`.
- **The car is stored in road coordinates (`rx`)**, not screen coordinates. Its bytes are at
  `op + rx` in rows 7 and 8, wherever the newlines are. All 3 car cells are inside rows 7 and 8 as
  long as `pos[7], pos[8] < rx` and `rx + 2 ≤ 31`. Any `rx` that fails that check has already
  counted as a crash (see Physics), so the car can never be written outside its row.
- Flip: set `D_FILE` (`0x400C`) to the buffer just drawn.

### Timing (`swerve.c`)
- Every frame: `HALT`, then count the **frames that have passed** using `FRAMES` (`0x4034`):
  `elapsed = last − *FRAMES; last = *FRAMES; acc += speed × elapsed`. Counting elapsed frames
  rather than `HALT`s means a step that takes longer than a frame can't throw the timing off.
  When `acc ≥ STEP`: `acc −= STEP` and run one step.
- **Keys are read every frame** with `in_KeyPressed()` on scancodes that `in_LookupKey('O'/'P'/'Q'/'A')`
  works out at startup. `in_Inkey()` only returns one key, so it can't be used for steering and
  throttle held together.
- One step runs physics, moves the track queue on, rebuilds the slopes, draws the next buffer
  and flips to it.
- **Top speed is measured, not assumed.** In SLOW mode our code only gets about a quarter of
  each frame (roughly 15–16k T-states at 50 Hz). Also, `driver.c` at `delay = 1` doesn't prove
  anything, because its `flip()` always waits a full frame after drawing. The first
  implementation task measures how much a step costs:
  `z88dk-ticks` gives T-states for the logic, and timing 100 steps against `FRAMES` in the
  emulator gives the full cost. `STEP_FRAMES_MIN` (1 or 2) is then set from that, and the
  maximum speed is `STEP / STEP_FRAMES_MIN`.
- `SPEED_MIN` is high enough that there's a step at least every 4 frames (12.5 per second), so
  low speed and respawning don't feel sluggish.

### Physics (`swerve.c`, using `swerve_logic.h` helpers)
- **Throttle** (checked every frame): Q adds 1 to `speed` and A takes 1 away, with a repeat
  delay, kept within `[SPEED_MIN, STEP / STEP_FRAMES_MIN]`.
- **Steering** (checked every frame, speed doesn't matter): holding O or P adds −1 or +1 to a
  pending `steer` value every `STEER_FRAMES` frames. Each step adds `steer` to `rx` and sets
  `steer` back to 0.
- **Drift:** `drift += curv[0] * speed`. Then the whole-column part (`drift >> DRIFT_FP`) is taken
  out of `rx` and only the fraction is kept. Which direction is "outward" is set during tuning.
- **Off-road:** if `rx < ROAD_L` or `rx > ROAD_R − 3` (3 is the car's width), the car crashes.
  `ROAD_L` is above the highest possible `pos` at the car's rows. Those rows use depth entries 0–3,
  so that highest value is `base[3] + ((10 × CURV_MAX) >> FP)`. `ROAD_R ≤ 31`. Together these
  guarantee the car's bytes stay inside rows 7 and 8, and a test checks it.
- **Road edges:** the current scenery has roadside blocks but no continuous edge. The three
  screens may need redrawing with edge markers that line up with `ROAD_L` and `ROAD_R`. This is art
  work, done during implementation.

### Game states (`swerve.c`)
`OVER → PLAY → CRASH → PLAY … → OVER`

- **OVER:** show `GAME OVER` and the score. Wait until no key is pressed, then for a key press.
  Then reset the RNG, track queue, score, lives, speed and car, and go to PLAY.
- **PLAY:** normal steps.
- **CRASH:** the track stops moving and there are no steps or flips. The flash is XORed **straight
  into the buffer on screen**, at the car's 6 bytes (`op + rx` in rows 7 and 8), once every
  `FLASH_FRAMES` frames, for `CRASH_FRAMES` frames. The toggle count is always **even**, so the
  buffer ends exactly as it was and its records (`pos[]`, `rxs[i]`) stay correct. Flipping between
  the three buffers instead would make the stopped road look as if it's moving. Then lives go
  down by 1, and the game goes to OVER if there are none left. Otherwise `rx = ROAD_MID`,
  `speed = SPEED_MIN`, `drift = 0`, `steer = 0`, and the game goes to PLAY. The next steps'
  normal erase-old/draw-new moves the car to the middle of the road in each buffer.

### Score (`swerve_logic.h`)
- 5 digits stored as ZX81 character codes (`'0'` = `0x1C`). They count up one at a time with a
  carry, so there is no division or multiplication. When the score reaches 99999 it stays there.

## Tuning constants
`SEED`, `SEG_MIN`, `SEG_MAX`, `CMAX_START`, `CURV_MAX`, `LEVEL_STEPS`, `S_MAX`, `STEP`,
`STEP_FRAMES_MIN`, `SPEED_MIN`, `STEER_FRAMES`, `DRIFT_FP`, `ROAD_L`, `ROAD_R`, `ROAD_MID`,
`CRASH_FRAMES`, `FLASH_FRAMES`, `base[]`. `LINE_SLACK = 1` is fixed by the hardware and is not a
tuning constant. Each is a named `#define` or
table near the top of its file. Their starting values are chosen during implementation and
adjusted by playing.

## Testing

1. **Unit tests** (`test/swerve_test.c`). Both builds must pass: `cc` on the Mac, and
   `zcc +test` run under `z88dk-ticks` on the Z80, which is the one that counts. The Z80 build
   catches 16-bit overflow that the Mac build misses.
   - the same seed gives the same sequence of segments, and two different seeds give different ones
   - curvature stays within `[-cmax, +cmax]` and `cmax` never goes past `CURV_MAX`
   - every slope stays within `[0, S_MAX]`. For all 3 `offsets` rows, `row_pos` keeps
     `pos[l+1] − pos[l] ≤ LINE_SLACK`, even with `±CURV_MAX` at every depth
   - a straight road (all curvature 0) gives exactly `base[]`
   - the score counts up correctly (9 → 10, 99 → 100) and stays at 99999
   - the highest `pos[7]`/`pos[8]` is `< ROAD_L` for all 3 `offsets` rows with `±CURV_MAX` at every
     depth, and `ROAD_R ≤ 31`, so the car can never be written outside its rows
   - XORing the crash glyph an even number of times leaves the car bytes unchanged
   - the slope builder and row positions are timed in T-states under `z88dk-ticks`
     (this feeds the budget measurement)
2. **Build:** `./make.main.kts` builds every program with no errors.
3. **Emulator checklist (done by hand):** curves come in from the horizon and sweep toward the
   car; drift pushes the car outward and gets stronger with speed; going off the road crashes and
   respawns, and the third crash leads to game over; restarting plays the same road; top speed
   holds `STEP_FRAMES_MIN` with no flicker; steering and throttle work together; low speed still
   steers smoothly; there are no display glitches at the sharpest curve in either direction; the
   HUD updates; the crash flash leaves no leftover glyphs.

## Stress Test Results: Swerve design

### Resolved Decisions
- **Reading the keys (agreed):** `in_Inkey()` returns only one key, so steering and throttle couldn't be
  held at the same time. Use `in_KeyPressed()` on scancodes worked out at startup, as `vshift.c` does.
- **Frame budget (agreed):** the claim of one step per frame wasn't backed up (`driver.c`'s `flip()`
  always waits a frame after drawing) and SLOW mode leaves about a quarter of each frame for our
  code. Measure first, count elapsed frames from `FRAMES`, and set `STEP_FRAMES_MIN` from the
  measurement.
- **Line-length limit (changed):** the user confirmed a strict 32-character limit, so `LINE_SLACK = 1`
  is fixed and no measurement is needed. The limit is one-sided, so `base[]` needs positions that
  drop going down the screen, to give left and right curves about the same room.
- **Responsiveness at low speed (agreed):** read keys every frame, apply throttle straight away, build
  up steering on its own frame rate, and keep the slowest step rate at least 1 step per 4 frames.
- **Host vs Z80 integers (agreed):** `int` is 16 bits on the Z80 (30000+30000 gave −5536 under
  `z88dk-ticks`). Use fixed-width types and build the tests for both the Mac and the Z80.
- **Car coordinates (agreed):** store the car as road coordinate `rx`, drawn at `op + rx`. Choose
  `ROAD_L`/`ROAD_R` so any `rx` that isn't a crash is a safe write, and check that with a test.
- **Memory (agreed):** a 16K RAM pack is a stated requirement. No memory optimisation.
- **Security (N/A):** offline program, no input beyond 5 keys. Writes outside a buffer are prevented
  by the car-coordinate design and by removing the curve-selecting number keys.
- **Crash flash (agreed, found in the self-review):** XOR into the buffer on screen an even number
  of times, so every buffer's records stay correct.

### Changes Made
- Timing section rewritten: elapsed-frame counting, keys read every frame, top speed measured.
- Car changed from `carx` (screen coordinates) to `rx` (road coordinates), with crash bounds that
  rule out unsafe writes.
- `LINE_SLACK` fixed at 1, and the requirement for a downward-dropping `base[]` added.
- Tests now built for the Z80 too (`zcc +test` + `z88dk-ticks`), with new safety, XOR and timing tests.
- 16K requirement stated, and new constants added: `STEP_FRAMES_MIN`, `STEER_FRAMES`, `ROAD_MID`, `FLASH_FRAMES`.

### Deferred / Parking Lot
- **Reward for speed:** with distance-only scoring, driving slowly is the safest way to score. The
  suggested fix is a minimum speed that rises with distance plus a bonus for speed above it. The
  user chose to deal with this later, once the game is playable.
- Possible art work: redraw the three screens with road-edge markers that line up with
  `ROAD_L`/`ROAD_R`.

### Confidence Assessment
- **Overall:** Medium-High.
- **Areas of concern:** (1) whether a full step fits in one frame in SLOW mode. If it doesn't, top
  speed drops to 1 step per 2 frames. (2) Whether `base[]` with the one-sided line limit leaves
  enough room for curves that look dramatic. (3) Whether the scenery art shows road edges clearly
  enough to judge crashes against.

## Planning updates (writing-plans, 2026-12-22)

Measured with `z88dk-ticks` while prototyping. Full details are in
`.internal/plans/2026-12-22-swerve-driving-game.md` under "Planning findings".

- **Top speed is one step per 2 frames** (`STEP_FRAMES_MIN = 2`), the user's decision. Per-step
  logic costs about 9,050 T-states, with `build_slopes` in Z80 assembly (about 4,200, compared with
  about 24,900 in sccz80 C). Everything else stays in C.
- The generator state is kept in `track_t`. Drift truncates toward zero, so left and right curves
  behave the same.
- When a newline moves away, the scenery byte under it is restored from a `const` art template.
  `driver.c` erased that scenery permanently.
- Curvature units are fixed: `FP = 6`, `CURV_MAX = 7`, `base_slope[k] = k`, `ROAD_L = 6`, `ROAD_R = 29`.

## Measured results (Task 7, 2026-12-22)

Measured on the eighty-three emulator (16K RAM, edition 3 ROM, SLOW mode), driven
through its `e83_mcp` server.

- **Frame budget:** the MEASURE build shows 157 frames per 100 steps before the
  fixes below and 169 after them. That is within the 200 allowed by
  STEP_FRAMES_MIN = 2, so top speed really is 2 frames per step.
- **Throttle:** 25 steps per 100 frames at SPEED_MIN and 50 at SPEED_MAX. Q and
  A switch between them.
- **Game states:** the game starts on GAME OVER. Crashes flash the car and take
  a life, and the third crash shows GAME OVER. A key restarts the same seeded
  road.
- **Sharpest bends:** a test build with CMAX_START = 7 and crashes turned off
  ran past the steepest bend in each direction (horizon slope 27 and 0). The
  display stayed intact: no wrapped or extra rows.

### Changes made after playtesting (user-approved, commit 92b2c75)

- **Car halves aligned.** The bottom half is shifted by
  `pos[CAR_ROW+1] - pos[CAR_ROW]` so it sits under the top half. Before this
  it could sit up to 3 columns off.
- **Drift direction.** Drift used to pull the car inward. It now pushes
  outward (`rx + steer + whole`).
- **Steady car column.** `rx` is now a steady screen position, drawn at
  `rx - CAR_REF + pos[CAR_ROW]` (CAR_REF = 2) in each buffer. In road
  coordinates the car used to jump 1–2 columns every frame as the three
  buffers took turns. The safety test checks `car_fits` at both road edges.
- **Sharper early curves.** CMAX_START went from 2 to 4.

### Known, accepted

- **Crash edges don't match the posts.** In some buffers the roadside posts in
  the car's rows sit inside the crash edges. The car can overlap a post before
  it crashes, and the XOR shows stray glyphs while they overlap. The user
  chose to keep ROAD_L, ROAD_MID and ROAD_R as they are for now.
- **Steering with the throttle held is untested.** The emulator tool holds
  only one non-SHIFT key at a time. Q/A and O/P are on different keyboard
  rows, and `in_KeyPressed` reads each key separately.
