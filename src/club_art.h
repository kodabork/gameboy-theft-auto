#ifndef CLUB_ART_H
#define CLUB_ART_H
#include "logo.h"
#define NCLUB_FR 96       /* pictures of a dance: 8 beats, 12 a beat; on the stage every second one */
extern const Img *const stage_img[3][NCLUB_FR / 2], *const near_img[3][NCLUB_FR], booth_img, show_img, bouncer_img;
extern const s16 stage_pos[3][NCLUB_FR / 2][2], near_pos[3][NCLUB_FR][2], bouncer_pos[2];
#endif
