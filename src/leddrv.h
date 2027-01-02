#ifndef __LEDDRV_H__
#define __LEDDRV_H__

#include <stddef.h>

#include "CH58x_common.h"

#define LED_COLS 44
#define LED_ROWS 11

#define BRIGHTNESS_LEVELS   (4)

/*
 * The framebuffer is read by TMR0_IRQHandler (scan-out) while the TMOS task
 * writes it, so every access must stay volatile.
 */
typedef volatile uint16_t fb_t;

void led_init();
void leds_releaseall();
void led_write2dcol(int dcol, uint16_t col1_val, uint16_t col2_val);
void led_write2row_raw(int row, int which_half, uint32_t val);

/* Framebuffer helpers; defined in util.c, the only place a cast to non-volatile is allowed. */
void fb_clear(fb_t *fb);
void fb_load(fb_t *fb, const void *src, size_t len);

#endif /* __LEDDRV_H__ */
