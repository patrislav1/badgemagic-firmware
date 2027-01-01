/* Host stub: the firmware's leddrv.h includes CH58x_common.h unconditionally.
 * On the host this resolves to this empty file (see the Makefile's include
 * order), so the SFR headers and ISR attributes never enter the emulator
 * build, while LED_COLS/LED_ROWS still come from the real leddrv.h. */
