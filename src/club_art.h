#ifndef CLUB_ART_H
#define CLUB_ART_H
#include "logo.h"
#define NCLUB_FR 48       /* pictures of the longest dance, 6 a beat */
static const unsigned char club_n[3] = { 48, 36, 36 };
extern const Img *const stage_img[3][NCLUB_FR], *const near_img[3][NCLUB_FR], booth_img, show_img, bouncer_img;
extern const s16 stage_pos[3][NCLUB_FR][2], near_pos[3][NCLUB_FR][2], bouncer_pos[2];
#endif
