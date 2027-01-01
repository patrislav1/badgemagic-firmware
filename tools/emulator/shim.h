#ifndef EMU_SHIM_H
#define EMU_SHIM_H

#include <stdint.h>

/* Include paths for the shared firmware headers. The Makefile puts
 * tools/emulator/include before ../../src so leddrv.h pulls our stub
 * CH58x_common.h instead of the SFR header. */
#include "leddrv.h"
#include "bmlist.h"

/* The firmware's delay. A no-op on the host: the emulator paces frames
 * itself, it never reproduces TMR0 scan timing. Provided so that a future
 * game/animation file that calls DelayMs still links. */
void DelayMs(uint32_t ms);

/* Pixel access. FB has the badge layout: fb[col], bit row, 0 = top. */
#define EMU_BIT(col, row) (1u << (row))

#ifdef EMU
/* Bounds-checked pixel write: abort on an out-of-range pixel in the host
 * build so a bug is loud rather than silent corruption. */
#include <assert.h>
static inline void emu_set_pixel(uint16_t *fb, int col, int row)
{
	assert(col >= 0 && col < LED_COLS && "column out of range");
	assert(row >= 0 && row < LED_ROWS && "row out of range");
	fb[col] |= (uint16_t)EMU_BIT(col, row);
}

static inline void emu_clr_pixel(uint16_t *fb, int col, int row)
{
	assert(col >= 0 && col < LED_COLS && "column out of range");
	assert(row >= 0 && row < LED_ROWS && "row out of range");
	fb[col] &= (uint16_t)~EMU_BIT(col, row);
}
#endif

#endif /* EMU_SHIM_H */
