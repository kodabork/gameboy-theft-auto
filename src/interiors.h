#ifndef INTERIORS_H
#define INTERIORS_H
#include "logo.h"
/* per shop type (0 gun, 1 store, 2 pawn, 3 cars, 4 bowling, 5 pool, 6 club, 7 golf, 8 safehouse, 9 workshop, 10 clothes) */
#define NROOMS 11
extern const Img *const room_img[NROOMS], *const front_img[NROOMS], *const clerk_img[NROOMS][2];
extern const s16 clerk_pos[NROOMS][2][2];
#define NGOLF_FR 24
extern const Img *const golfer_img[NGOLF_FR];
extern const s16 golfer_pos[NGOLF_FR][2], golfer_head[2];
#define NGTREE 9
#define GTREE_H_DM 70   /* the tree is this tall (1/10 m) */
extern const Img *const gtree_img[NGTREE];
extern const s16 gtree_pos[NGTREE][2];
extern const u8 gtree_px[NGTREE];
extern const s16 front_y[NROOMS];
#endif
