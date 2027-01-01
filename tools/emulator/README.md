# Host-side animation emulator

Run **your own** `render()` animation algorithm on a development PC against
the badge's real framebuffer representation, and watch it as a 44×11
black/white matrix in a terminal. No badge, no flashing, no BLE.

It compiles the firmware's own `leddrv.h` (`LED_COLS`/`LED_ROWS`) and
`bmlist.c` (`bm_new()`/`bm_t`) for the host, and hands your algorithm the same
`uint16_t fb[44]` the badge uses.

## What it is not

- Not a badge simulator: it does not run `main.c`, the menu, BLE, USB,
  buttons, or power.
- Not cycle-accurate: no TMR0 scan timing, no PWM brightness, no ~80/s
  refresh. **Fidelity is bit-exact `fb` only.**
- The firmware's `ani_*` effects and the games are not built here — the
  shim leaves a seam (`DelayMs`, a place for TMOS) but only your algorithm.

## Build

```sh
make -C tools/emulator
```

Produces `tools/emulator/build/emu`. Prerequisites: a C compiler and
`libncurses-dev` (`sudo apt install build-essential libncurses-dev`).
This is a separate Makefile from the firmware's; nothing in the firmware
build changes.

Requires a terminal at least 44 columns × 15 rows (grid plus status line).

## Run

```sh
tools/emulator/build/emu                  # curses, 20 fps
tools/emulator/build/emu --fps 30
tools/emulator/build/emu --pattern checker
tools/emulator/build/emu --headless --frames 3
tools/emulator/build/emu --headless --frames 10 --out frames.txt
```

Keys (curses): `q` quit · `space` pause/resume · `s` step one frame while
paused · `r` reset step to 0 · `-`/`+` fps · `p` cycle test pattern.

`--headless` never touches curses: it steps `--frames N` frames and prints
each `fb` as 11 lines of 44 `#`/`.` characters (row 0 top). That is the
format for diffing against the Python prototype from Option A.

## Put your algorithm in `render.c`

`render.c` is the only file that owns your algorithm. The signature:

```c
void emu_render(uint16_t *fb, uint32_t step);
```

- `fb` is `uint16_t fb[LED_COLS]` (same layout as the badge's `fb` in
  `src/main.c`): `fb[col]` bit `row`, **0 = top**, rows `0..10`, 11 bits.
- `step` increments each frame. `emu_render` must be **pure in `step`** — no
  hidden state the badge could not reproduce, no floats (no FPU), no `malloc`.
- Clear the framebuffer first, or draw over the previous contents
  deliberately — `fb` persists between frames on the badge.
- Every pixel write is bounds-checked (see below).
- If your algorithm is seeded by a bitmap, use `emu_bm` (built by
  `bm_new()` in `patterns.c`); it is regenerated when you press `p`.

The shipped `render.c` scrolls the test bitmap one column per frame and adds
a blinking marker pixel at (5,3) — replace it with your own.

### Helpers

`render.c` carries copies of the three firmware helpers you are likely to
need, rather than linking `animation.c`:

```c
int mod(int a, int b);            /* positive modulo */
#define SIGNED_SHIFT(reg, n)      /* shift left for n>=0, right for n<0 */
```

(`fb_fill` is the one-line `for (c=0; c<LED_COLS; c++) fb[c]=v;`.) Linking
`animation.c` would drag in `xbm.c`/`xbm.h` too; copying keeps the
emulator's dependency set to `bmlist.c` only.

### Bounds checking

`emu_set_pixel()`/`emu_clr_pixel()` (`shim.h`, compiled under `-DEMU`)
assert on a column outside `0..43` or a row outside `0..10`, so an
out-of-range pixel **aborts loudly on the host** instead of silently
corrupting RAM on the badge.

## Test patterns

`patterns.c` generates the bitmaps in code (no asset files), 88 columns wide:

- `gradient` — `(x + y) % 2`, a moving diagonal for scroll/offset bugs;
- `checker` — 4×4 blocks, for alignment and clipping;
- `block` — one 8×6 rectangle at column 4, for centring.

## Layout

| File | Purpose |
|---|---|
| `Makefile` | host build, `cc` + `-lncurses` |
| `shim.h` / `shim.c` | host stand-ins (`DelayMs`, pixel helpers, the `CH58x_common.h` seam) |
| `include/CH58x_common.h` | empty stub so `leddrv.h` compiles on the host without SFR headers |
| `patterns.c` / `patterns.h` | in-code test `bm_t` generator |
| `render.c` | **the file you own**: your algorithm |
| `main.c` | ncurses loop, keyboard, CLI, headless mode |

## Relation to the docs

The loop is one story across the two walkthroughs in `docs/`:
[`custom-animation-option-a-streaming.md`](../../docs/custom-animation-option-a-streaming.md)
(prototype over BLE streaming) → **this emulator** (check the framebuffer
output on the host) →
[`custom-animation-option-c-mode.md`](../../docs/custom-animation-option-c-mode.md)
(port to a firmware mode). If you implement Option C, `emu_render` stays the
reference implementation and `--headless` is your regression oracle.
