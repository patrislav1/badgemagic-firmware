#include "shim.h"

/* The firmware's DelayMs is a busy-wait on the hardware timer. The emulator
 * paces frames itself (see main.c); this keeps the symbol available for any
 * file that calls it. A real sleep would just add jitter to the loop. */
void DelayMs(uint32_t ms)
{
	(void)ms;
}
