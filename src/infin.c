// clang-format off
#include <stdint.h>
#include "leddrv.h"

/* ============================================================================
 * YOUR ALGORITHM LIVES HERE.
 *
 * Contract:
 *   fb   uint16_t fb[LED_COLS], same layout as the badge's fb: fb[col],
 *        bit row, 0 = top, rows 0..10 (11 bits used).
 *   step increments each frame. emu_render must be a pure function of step:
 *        no hidden state, no floats (no FPU on the badge), no malloc.
 *
 * You may copy the two helpers below into a firmware file when porting.
 *
 *   int mod(int a, int b)            -- positive modulo
 *   SIGNED_SHIFT(reg, n)             -- shift left for n>=0, right for n<0
 *
 * (The badge's animation.c has these; they are copied here rather than linked
 *  on purpose -- see README.md.)
 * ============================================================================
 */
static inline void set_pixel(uint16_t *fb, int col, int row)
{
	assert(col >= 0 && col < LED_COLS && "column out of range");
	assert(row >= 0 && row < LED_ROWS && "row out of range");
	fb[col] |= (uint16_t)EMU_BIT(col, row);
}

static inline void clr_pixel(uint16_t *fb, int col, int row)
{
	assert(col >= 0 && col < LED_COLS && "column out of range");
	assert(row >= 0 && row < LED_ROWS && "row out of range");
	fb[col] &= (uint16_t)~EMU_BIT(col, row);
}

static int x = 0, y = 0;
static int xs = 1, ys = 1;

void infin_render(uint16_t *fb, uint32_t step) {
  /* Clear the framebuffer every frame. The badge's fb persists between
   * frames -- draw over it deliberately if you want that instead. */
  for (int c = 0; c < LED_COLS; c++)
    fb[c] = 0;

  set_pixel(fb, x, y);

  if (x + xs < 0)
    xs = -xs;
  if (x + xs >= LED_COLS)
    xs = -xs;
  if (y + ys < 0)
    ys = -ys;
  if (y + ys >= LED_ROWS)
    ys = -ys;

  x += xs;
  y += ys;
  return;
}
