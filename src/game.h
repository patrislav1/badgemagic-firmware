#ifndef __GAME_H__
#define __GAME_H__

#include <stdint.h>
#include "leddrv.h"

void game_init(void);
void game_start(fb_t *fb);

#endif /* __GAME_H__ */