# Custom animation, Option C: a first-class menu mode

You take the algorithm you prototyped over streaming
([`custom-animation-option-a-streaming.md`](custom-animation-option-a-streaming.md))
and give it a home in the firmware: its own TMOS task, its own fixed frame
period, its own submenu entry, its own exit path. No bitmap, no `bm_t`, no
effect table.

The precedent to copy is **the games** — `game.c`, `flappy.c`, `pong.c` — not
`animation.c`. They own their state, register a TMOS task, tick themselves,
draw into `fb`, and leave through `return_to_menu()`.

Work through this in order; each step compiles and is testable.

## Prerequisites

- A working build (see the README build table for your variant).
- The algorithm settled, from Option A: a pure function of a step count,
  integer-only, every pixel write bounds-checked. Keep the Python next to your
  desk as the reference.

## Step 1 — create `src/mymode.h` and `src/mymode.c`

Only these two files are new. Keep the public surface to what `main.c` needs,
as `game.h` does:

```c
/* src/mymode.h */
#ifndef __MYMODE_H__
#define __MYMODE_H__

#include <stdint.h>

void mymode_init(void);
void mymode_start(uint16_t *fb);

#endif
```

`mymode_init()` registers the TMOS task once at boot; `mymode_start(fb)` is
called every time the user enters the mode, and may be called repeatedly.

## Step 2 — write the task and the draw function

Copy the skeleton of `game_task` (`src/game.c:189`) and `game_start`
(`src/game.c:229`). The shape:

```c
/* src/mymode.c */
#include "mymode.h"
#include "leddrv.h"
#include "button.h"
#if HW_KEY_COUNT == 4
#include "auxbtn.h"
#endif
#include "CH58xBLE_LIB.h"   /* TMOS */
#include "CH58x_common.h"
#include <string.h>

extern void return_to_menu(void);
static void mymode_exit(void);

#define MS_TO_TMOS(ms)   ((uint32_t)(ms) * 1000 / 625)
#define MYMODE_TICK      (1 << 0)
#define FRAME_MS         40

static tmosTaskID mymode_taskid = INVALID_TASK_ID;
static uint16_t  *mymode_fb;
static uint32_t   step;

static void draw_pixel(int x, int y, int on)
{
    if (x < 0 || x >= LED_COLS || y < 0 || y >= LED_ROWS)
        return;
    if (on)
        mymode_fb[x] |= (1 << y);
    else
        mymode_fb[x] &= ~(1 << y);
}

/* Your algorithm, ported 1:1 from render(t) of Option A. */
static void render(uint32_t t)
{
    memset(mymode_fb, 0, LED_COLS * sizeof(uint16_t));
    /* ... draw_pixel(...) writes ... */
}

static uint16_t mymode_task(tmosTaskID id, uint16_t events)
{
    if (events & MYMODE_TICK) {
        render(step++);
        tmos_start_task(mymode_taskid, MYMODE_TICK, MS_TO_TMOS(FRAME_MS));
        return events ^ MYMODE_TICK;
    }
    return 0;
}

void mymode_init(void)
{
    mymode_taskid = TMOS_ProcessEventRegister(mymode_task);
}

void mymode_start(uint16_t *fb)
{
    mymode_fb = fb;
    step = 0;
    memset(fb, 0, LED_COLS * sizeof(uint16_t));

    /* buttons, see Step 4 */
#if HW_KEY_COUNT == 4
    auxbtn_onOnePress(KEY4, mymode_exit);
#else
    btn_onLongPress(KEY2, mymode_exit);
#endif

    tmos_start_task(mymode_taskid, MYMODE_TICK, MS_TO_TMOS(FRAME_MS));
}
```

Notes that matter:

- **`mymode_fb = fb`, do not copy.** `fb` is the single 44×`uint16_t`
  framebuffer (`src/main.c:158`), scanned by the TMR0 ISR continuously. You
  only ever write to it.
- **`render()` is a pure function of the step counter.** No floats, no trig,
  no `malloc`. `SIGNED_SHIFT`, `mod()` and `b16dialate` in
  `src/animation.c:16-22,322` are the kind of integer tricks available; there
  is no FPU and `-Os`.
- **Frame period is yours.** `MS_TO_TMOS(ms)` is the games' helper; the 625 µs
  TMOS unit is the same one used throughout `main.c`. Pick the rate Option A
  showed you is right — do not inherit the bitmap scheduler's speed.
- **Use `tmos_start_task` per tick** (as `game_task` does) rather than
  `tmos_start_reload_task`: you then stop it on exit with one
  `tmos_stop_task(mymode_taskid, MYMODE_TICK)` and there is no chance a
  reload outlives the mode.

## Step 3 — exits: stop the timer, clear the buffer, restore the buttons

Every way out of a mode in this firmware goes through `return_to_menu()`
(`src/main.c:886`). It already:

- clears the auth code (`legacy_clear_auth_code`), resets an unused auth
  bypass, stops animations,
- stops `CLOCK_TICK`/`STOPWATCH_TICK`, sets `mode = MENU`,
- re-arms KEY1/KEY2 to `menu_up`/`menu_down` and KEY3/KEY4 (or the 2-key
  long-press equivalents) to `menu_select`/`return_to_menu`,
- calls `disp_menu()`.

So your exit is a two-liner plus calling it:

```c
static void mymode_exit(void)
{
    tmos_stop_task(mymode_taskid, MYMODE_TICK);
    memset(mymode_fb, 0, LED_COLS * sizeof(uint16_t));
    return_to_menu();
}
```

**Stop your own task before calling `return_to_menu()`** — compare `game_exit`
(`src/game.c:218`). `return_to_menu()` knows nothing about your event bit, and
a tick that fires after the menu is drawn would overwrite it.

## Step 4 — buttons, and the 4-key / 2-key split

If the mode needs no input (a pure demo), just wire the exit:

```c
#if HW_KEY_COUNT == 4
    auxbtn_onOnePress(KEY4, mymode_exit);
#else
    btn_onLongPress(KEY2, mymode_exit);
#endif
```

That is exactly how the games expose their "back" action (`game_start`,
`src/game.c:235-243`). The rule the README states and the code enforces:
**2-key hardware has no KEY3/KEY4, so KEY3/KEY4 actions are remapped onto
KEY1/KEY2 long-presses.** A mode wired only to `auxbtn_onOnePress(KEY3/KEY4)`
is dead on 2-key badges.

Mirror the games' pattern for anything else the user controls
(`on_turn_left`/`on_turn_right`, `src/game.c:51-52`) and include `auxbtn.h`
only under the `#if HW_KEY_COUNT == 4` guard, as `game.c:11` does.

Compile-check both variants (Step 8) — the button code is the part most
likely to fail only in the `KEY_COUNT=2` build.

## Step 5 — add the menu entry

A submenu, like Games/Clock/Security. In `src/main.c`:

1. Raise the item count and add a label + index:

   ```c
   #define MENU_ITEMS_COUNT 7
   static const char *menu_labels[] = {
       "ANIMATION", "BT-PAIRING", "CLOCK MODE",
       "GAMES", "SECURITY", "MY MODE", "OFF"
   };
   #define MENU_IDX_ANIMATION 0
   ...
   #define MENU_IDX_MYMODE    5
   #define MENU_IDX_OFF       6
   ```

   Order matters: `disp_menu()` (`src/main.c:557`) paginates two items per
   screen and walks `menu_labels[]` by index, and `menu_up`/`menu_down` clamp
   to `MENU_ITEMS_COUNT - 1`. Put your entry wherever it reads best; the OFF
   entry normally stays last. If you want no submenu at all, a single point
   entry is fine — just call your start function from `menu_select()` — but a
   submenu is the consistent shape and is what this walkthrough assumes.

2. Add a cursor and its navigation, modelled on `enter_games_submenu`
   (`src/main.c:868`) and `games_submenu_nav`/`games_submenu_select`
   (`src/main.c:846-865`):

   ```c
   #define MYMODE_COUNT 1        /* or however many variants you add later */
   static int mymode_submenu_sel = 0;
   ```

   `disp_my_mode_submenu()` draws into `fb` the same way
   `disp_games_submenu()` does; `mymode_submenu_nav()` wraps with `%`;
   `mymode_submenu_select()` sets `mode = GAME` (there is no dedicated
   `MODES` value, and the games do not add one — reuse `GAME` or add your own
   value to the `enum MODES` at `src/main.c:101` if you want it distinguishable;
   nothing else switches on it), calls `stop_all_animation()`, then
   `mymode_start((uint16_t *)fb)`.

   `enter_my_mode_submenu()` wires KEY1/KEY2 to nav and KEY3/KEY4 (or the
   2-key long-press pair) to select/back, identically to
   `enter_games_submenu`.

3. Dispatch from `menu_select()` (`src/main.c:592`):

   ```c
   case MENU_IDX_MYMODE:
       enter_my_mode_submenu();
       break;
   ```

4. Call `mymode_init()` in `main()`, next to `game_init()`/`flappy_init()`/
   `pong_init()` (`src/main.c:1049-1051`), and `#include "mymode.h"` with the
   other headers at the top.

## Step 6 — build it into the Makefile

`C_SOURCES` is an explicit list (`Makefile:52-110`) — there is no glob.
`OBJECTS` is generated from it (`Makefile:238`), so adding one line is the
whole change:

```make
C_SOURCES = \
...
src/flappy.c \
src/pong.c \
src/mymode.c \
```

Nothing else: no linker script, no flag, no `-D`. (The `+` continuation marker
on the line before matters — the list ends with a trailing `\` before the
blank line, so append next to `pong.c`.)

## Step 7 — the whole state machine, reviewed

Trace your own path once: `menu_select` → `enter_my_mode_submenu` →
`mymode_submenu_select` → `stop_all_animation()` → `mymode_start(fb)` →
tick → `mymode_exit()` → stop tick, clear `fb`, `return_to_menu()` →
`disp_menu()`.

Three invariants to hold:

- **Any path out of the mode must stop the tick and clear the buffer.** If
  the user opens the mode and the connection drops, or BLE writes arrive
  (`legacy_ble_rx` → `handle_after_rx`, `src/main.c:975`), the mode is torn
  down by the existing code and re-entered through the menu; you cannot assume
  you are still running after a transfer.
- **Your tick must not fire after `return_to_menu()`** — see Step 3.
- **No state survives a re-entry unless you want it to.** `step = 0` in
  `mymode_start` (as `game_start` reinitialises everything) unless the effect
  should continue where it was; if so, move the reset into `mymode_init` and
  say so in a comment, because it is a deliberate deviation from the games.

## Step 8 — test

1. **Build every variant you care about.** At minimum the 4-key and 2-key
   builds, because of Step 4:

   ```sh
   make clean all
   make clean && KEY_COUNT=2 make
   ```

   Add `HARDWARE_REV1=1` / `HARDWARE_REV3=1` if that is your badge. `make
   clean` between variants is mandatory (the README says so twice — a stale
   blob otherwise ends up in the image).

2. **Flash and watch the boot log** (`DEBUG=1` + `picocom -b921600
   /dev/ttyUSB0 --imap lfcrlf`). Add `PRINT` lines to `mymode_start`,
   `mymode_exit` and the task's first tick; they are cheap and tell you which
   of the menu path, the task, or the drawing is wrong.

3. **Walk the menu on the badge** to the entry, select it, confirm the effect
   starts, confirm the back gesture (`KEY4` on 4-key, `KEY2` long-press on
   2-key) returns to the menu and the screen goes dark.

4. **Re-enter it twice.** The second entry must look like the first — catches
   forgotten state reset and a tick left running.

5. **Run it long.** Leave it for a few minutes; check for drift, wrap-around
   bugs in the step counter, and that nothing growing over time (no heap use,
   so it should be flat).

6. **Look at memory.** `mymode` should add only static scalars; confirm the
   `.bss`/`.data` delta is small (compare `riscv-none-embed-size` on the old
   and new ELF). The chip has 32 KiB of RAM shared with the BLE stack, and
   `fb` is only 88 bytes.

7. **Cross-check against the prototype.** Run Option A's scripted loop and
   the badge's version side by side; the rule for a clean port is "same
   step → same frame". If they diverge, the difference is float, overflow or
   an off-by-one in the step count.

## Step 9 — clean up

- Remove `PRINT` calls you do not want in the shipped build (or leave them
  behind `DEBUG`, as the rest of the code does).
- Make sure `MYMODE_*` symbols do not collide with anything in `main.c`.
- Run the 4-key and 2-key builds once more after the last edit.
- If the effect replaces something rather than adding a menu entry, decide
  whether the push-to-talk submenu shape is still what you want; a single
  fixed entry is less code.

## Checklist

- [ ] `src/mymode.c` / `src/mymode.h` added, algorithm ported 1:1 from Option A
- [ ] task registered in `mymode_init`, started per-entry in `mymode_start`
- [ ] exit stops the tick, clears `fb`, calls `return_to_menu()`
- [ ] back gesture present on **both** 4-key and 2-key paths
- [ ] `MENU_ITEMS_COUNT` raised, label + index added, `disp_menu` still fits 2/page
- [ ] `menu_select()` dispatches to the mode; `mymode_init()` called in `main()`
- [ ] `src/mymode.c` listed in the Makefile sources
- [ ] `make clean all` and `KEY_COUNT=2 make` both build clean
- [ ] menu → run → back → re-enter twice behaves identically
- [ ] `.bss`/`.data` delta small; no floating point in the algorithm
