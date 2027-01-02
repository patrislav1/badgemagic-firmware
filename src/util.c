#include <errno.h>
#include <stddef.h>
#include <string.h>

#include "font.h"
#include "leddrv.h"

void fb_clear(fb_t *fb)
{
	memset((void *)fb, 0, LED_COLS * sizeof(fb_t));
}

void fb_load(fb_t *fb, const void *src, size_t len)
{
	memcpy((void *)fb, src, len);
}

void clear_screen(fb_t *fb) {
    for (int i = 0; i < LED_COLS; i++) {
        fb[i] = 0;
    }
}

void fb_displaychar(char c, int col, int row, fb_t *fb)
{
	for (int i=0; i < 6; i++) {
		if (col + i >= LED_COLS) break;
		fb[col + i] = (fb[col + i] & ~(0x7f << row)) 
				| (font5x7[c - ' '][i] << row);
	}
}

void fb_displays(char *s, int len, int col, int row, fb_t *fb)
{
	while (*s && len--) {
		fb_displaychar(*s, col, row, fb);
		col += 6;
		s++;
	}
}
/*
 * Heap growth for malloc(). The default implementation never refuses a
 * request, so a too-large allocation runs into the stack and crashes the
 * badge. This one keeps HEAP_STACK_RESERVE bytes for the stack and makes
 * malloc() return NULL beyond that.
 */
#define HEAP_STACK_RESERVE (2048)

void *_sbrk(ptrdiff_t incr)
{
	extern char _ebss[];
	extern char _eusrstack[];
	static char *heap_end = _ebss;
	char *limit = _eusrstack - HEAP_STACK_RESERVE;

	if (incr > 0 && (heap_end > limit || incr > limit - heap_end)) {
		errno = ENOMEM;
		return (void *)-1;
	}

	char *prev = heap_end;
	heap_end += incr;
	return prev;
}
