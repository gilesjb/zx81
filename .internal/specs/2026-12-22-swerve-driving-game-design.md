# Swerve: endless driving game, design

- **Date:** 2026-12-22
- **Status:** Approved in brainstorming (session bead `zx81-2vq`)
- **Based on:** `src/driver.c`, the newline-shift road demo

## Goal

Turn the `driver.c` road demo into a game you can play. The road is endless and has curves that
come toward you from the horizon. You steer against the drift in each curve and try to stay on
the road as long as you can. The demo stays as it is. The game is a new program.

## Files

| File | Purpose |
|---|---|
| `src/swerve.c` | The ZX81 program: display buffers, renderer, input, game states, main loop. The Jam build (`make.main.kts`, `src/*.c`) picks it up automatically. |
| `src/swerve_logic.h` | Pure logic with no hardware dependencies: RNG, track generator, slope builder, clamp, score digits. Included by `swerve.c` and by the host tests. |
| `test/swerve_test.c` | Host unit tests, built with the Mac's `cc` (not part of the Jam build). |
| `src/driver.c` | Not changed. |

## Rules

- The road is endless and generated from a **fixed seed**, so every run is the same road and players can learn it.
- Controls: **O / P** steer left and right one column per step. **Q / A** raise and lower the speed.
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
  `31 − pos[l] + pos[l+1]` characters long. Rows can be as much as 3 depth entries apart, so the
  limit is applied to the row positions rather than to the depth table: going down the screen,
  `pos[l+1] = min(pos[l+1], pos[l] + LINE_SLACK)`. `LINE_SLACK` starts at 1, which keeps lines to
  32 characters. Measure the real limit in the emulator: `driver.c`'s `straight_left` table already
  goes over 32 characters.

### Renderer (`swerve.c`)
- Three display files, set up like `driver.c` (`TOP` + 9 scenery rows of 32 bytes + `TAIL`). The
  difference is that display row 1 is a 31-character **HUD row**, so the scenery starts at
  `buf + 15 + HUD_LEN`.
- Per step, the next buffer (which is not on screen) is updated in this order:
  1. **Erase the old car** by XORing it at the buffer's previous `carxs[i]` and slope.
  2. **Move each row's newline:** write a space at the old position and `0x76` at the new one.
  3. **Draw the new car** with XOR.
  4. Write the HUD digits and lives into that buffer's HUD row.

  This order fixes the `driver.c` bug where an old car's XOR could land on a newly moved newline.
- Each buffer records the 9 row positions `pos[]` it was last drawn with, and its `carx`.
- `carx` is clamped so that all 3 car cells sit inside their row for any slope.
- Flip: set `D_FILE` (`0x400C`) to the buffer just drawn.

### Timing (`swerve.c`)
- Every frame: `HALT`, then `acc += speed`. When `acc ≥ STEP`: `acc −= STEP` and run one step.
- One step reads the keys, runs physics, moves the track queue on, rebuilds the slopes, draws the
  next buffer and flips to it.
- `speed` is in `[SPEED_MIN, STEP]`. Top speed is one step per frame. `driver.c` already manages
  that at `delay = 1`. The slope builder adds about 16 additions per step.
- Keys are read once per step, as in `driver.c`.

### Physics (`swerve.c`, using `swerve_logic.h` helpers)
- **Throttle:** Q adds 1 to `speed` and A takes 1 away, kept within `[SPEED_MIN, STEP]`.
- **Steering:** O subtracts 1 from `carx` and P adds 1.
- **Drift:** `drift += curv[0] * speed`. Then the whole-column part (`drift >> DRIFT_FP`) is taken
  out of `carx` and only the fraction is kept. Which direction is "outward" is set during tuning.
- **Off-road:** the car's road position is `rx = carx + pos[7]`, using the limited positions of the buffer being drawn. If `rx < ROAD_L` or
  `rx > ROAD_R − 3`, the car crashes.
- **Road edges:** the current scenery has roadside blocks but no continuous edge. The three
  screens may need redrawing with edge markers that line up with `ROAD_L` and `ROAD_R`. This is art
  work, done during implementation.

### Game states (`swerve.c`)
`OVER → PLAY → CRASH → PLAY … → OVER`

- **OVER:** show `GAME OVER` and the score. Wait until no key is pressed, then for a key press.
  Then reset the RNG, track queue, score, lives, speed and car, and go to PLAY.
- **PLAY:** normal steps.
- **CRASH:** the track stops moving. For `CRASH_FRAMES` frames, the car glyph switches each frame
  between the normal car and a crash glyph. Then lives go down by 1, and the game goes to OVER if
  there are none left. Otherwise the car goes back to the middle of the road (`carx` set so that
  `rx` is halfway between `ROAD_L` and `ROAD_R`), `speed = SPEED_MIN`, `drift = 0`, and the game
  goes to PLAY.

### Score (`swerve_logic.h`)
- 5 digits stored as ZX81 character codes (`'0'` = `0x1C`). They count up one at a time with a
  carry, so there is no division or multiplication. When the score reaches 99999 it stays there.

## Tuning constants
`SEED`, `SEG_MIN`, `SEG_MAX`, `CMAX_START`, `CURV_MAX`, `LEVEL_STEPS`, `S_MAX`, `LINE_SLACK`, `STEP`,
`SPEED_MIN`, `DRIFT_FP`, `ROAD_L`, `ROAD_R`, `CRASH_FRAMES`, `base[]`. Each is a named `#define` or
table near the top of its file. Their starting values are chosen during implementation and
adjusted by playing.

## Testing

1. **Host unit tests** (`test/swerve_test.c`, built with `cc`):
   - the same seed gives the same sequence of segments, and two different seeds give different ones
   - curvature stays within `[-cmax, +cmax]` and `cmax` never goes past `CURV_MAX`
   - every slope stays within `[0, S_MAX]`. For all 3 `offsets` rows, `row_pos` keeps
     `pos[l+1] − pos[l] ≤ LINE_SLACK`, even with `±CURV_MAX` at every depth
   - a straight road (all curvature 0) gives exactly `base[]`
   - the score counts up correctly (9 → 10, 99 → 100) and stays at 99999
2. **Build:** `./make.main.kts` builds every program with no errors.
3. **Emulator checklist (done by hand):** curves come in from the horizon and sweep toward the
   car; drift pushes the car outward and gets stronger with speed; going off the road crashes and
   respawns, and the third crash leads to game over; restarting plays the same road; top speed
   runs one step per frame with no flicker; there are no display glitches at the sharpest curve
   (check `LINE_SLACK`); the HUD updates.
