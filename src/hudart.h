#ifndef HUDART_H
#define HUDART_H
extern const unsigned int hud_art_tiles[][8];
extern const unsigned short hud_art_pal[16];
#define HUD_ART_NTILES 99
#define HA_BIGW 0   /* 12 glyphs x 2 tiles (8x16): 0-9 $ : */
#define HA_BIGG 24
#define HA_ICON 48   /* 6 icons x 8 tiles (32x16): fists pistol smg shotgun rifle rockets */
#define HA_STAR_ON 96
#define HA_STAR_OFF 97
#define HA_HEART 98
#endif
