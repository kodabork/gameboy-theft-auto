#ifndef LOGO_H
#define LOGO_H
typedef struct { u16 w, h; const u8 *px; u8 kind; } Img;      /* kind: 0 plain, 1 and 2 packed (tools/pack_art.py) */
extern const Img img_logo;
extern const Img img_new;
extern const Img img_new_s;
extern const Img img_cont;
extern const Img img_cont_s;
extern const Img img_c1;
extern const Img img_c2;
extern const Img img_c3;
extern const Img img_mini;
extern const Img img_mini_s;
extern const Img img_bowl;
extern const Img img_bowl_s;
extern const Img img_pool;
extern const Img img_pool_s;
extern const Img img_golf;
extern const Img img_golf_s;
extern const Img img_club;
extern const Img img_club_s;
extern const Img img_back;
extern const Img img_back_s;
extern const Img img_mtitle;
extern const Img img_wasted;
extern const Img img_busted;
extern const Img img_passed;
extern const Img img_failed;
#endif
