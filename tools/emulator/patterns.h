#ifndef EMU_PATTERNS_H
#define EMU_PATTERNS_H

#include <stdint.h>
#include "bmlist.h"

/* Pattern ids, in cycle order for the 'p' key. */
enum emu_pattern {
	EMU_PAT_GRADIENT = 0,
	EMU_PAT_CHECKER,
	EMU_PAT_BLOCK,
	EMU_PAT_COUNT
};

/* Generate a test bitmap of the given width in code. Never fails for a sane
 * width; returns a bm_t built by bm_new() (88 columns: 2 frames of the badge
 * across a scrolling window). */
bm_t *emu_pattern_new(enum emu_pattern which, uint16_t width);

const char *emu_pattern_name(enum emu_pattern which);

#endif /* EMU_PATTERNS_H */
