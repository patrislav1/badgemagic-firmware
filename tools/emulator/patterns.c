#include <stddef.h>
#include "patterns.h"

/* A bitmap pixel (buffer column x, row y) set: buf[x] bit y, 0 = top.
 * Every pattern uses the badge's fb layout so bm->buf is directly usable by
 * render.c. */

static void set(bm_t *bm, int x, int y)
{
	if (x < 0 || x >= (int)bm->width || y < 0 || y >= 11)
		return;
	bm->buf[x] |= (uint16_t)(1u << y);
}

static void pattern_gradient(bm_t *bm)
{
	/* Moving diagonal: (x + y) % 2. Good for seeing scroll direction and
	 * offset bugs. */
	for (int x = 0; x < (int)bm->width; x++)
		for (int y = 0; y < 11; y++)
			if ((x + y) % 2)
				set(bm, x, y);
}

static void pattern_checker(bm_t *bm)
{
	/* 4x4 blocks: shows alignment and clipping at the edges. */
	for (int x = 0; x < (int)bm->width; x++)
		for (int y = 0; y < 11; y++)
			if (((x / 4) + (y / 4)) % 2 == 0)
				set(bm, x, y);
}

static void pattern_block(bm_t *bm)
{
	/* One 8x6 rectangle at a known column (col 4): shows centring. */
	for (int x = 4; x < 4 + 8; x++)
		for (int y = 2; y < 2 + 6; y++)
			set(bm, x, y);
}

bm_t *emu_pattern_new(enum emu_pattern which, uint16_t width)
{
	if (width == 0)
		width = 88;

	bm_t *bm = bm_new(width);
	if (!bm)
		return NULL;

	switch (which) {
	case EMU_PAT_GRADIENT:
		pattern_gradient(bm);
		break;
	case EMU_PAT_CHECKER:
		pattern_checker(bm);
		break;
	case EMU_PAT_BLOCK:
		pattern_block(bm);
		break;
	default:
		break;
	}
	return bm;
}

const char *emu_pattern_name(enum emu_pattern which)
{
	switch (which) {
	case EMU_PAT_GRADIENT: return "gradient";
	case EMU_PAT_CHECKER:  return "checker";
	case EMU_PAT_BLOCK:    return "block";
	default:               return "?";
	}
}
