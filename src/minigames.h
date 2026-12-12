#ifndef MINIGAMES_H
#define MINIGAMES_H
#include "engine.h"
enum { MINI_NONE, MINI_BOWL, MINI_POOL, MINI_GOLF };
void mini_start(int kind);
int mini_update(u16 keys, u16 pressed, int dt);    /* 0 still playing, 1 the player won, 2 lost, 3 a tie (golf or bowling) */
void mini_draw(void);
void mini_resume(void);
void mini_end(void);                                /* back to the counter: the minigame's palette goes */
extern u16 mini_pal[]; extern int mini_pal_n;       /* colours a minigame loads at palette entry 8 while it runs */                             /* after a pause: ignore A/B until released */
#endif
