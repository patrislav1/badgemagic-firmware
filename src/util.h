#ifndef __UTIL_H__
#define __UTIL_H__

#include "leddrv.h"

void fb_displaychar(char c, int col, int row, fb_t *fb);
void fb_displays(char *s, int len, int col, int row, fb_t *fb);
void clear_screen(fb_t *fb);

#endif /* __UTIL_H__ */