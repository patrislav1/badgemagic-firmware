#ifndef PONG_H
#define PONG_H

#include <stdint.h>
#include "leddrv.h"

void pong_init(void);
void pong_start(fb_t *fb);

#endif // PONG_H