#ifndef GAME_H
#define GAME_H
#include "engine.h"

/* a world coordinate in 16 bits: the new map runs 0..49152, the old one has negative coast coordinates */
#ifdef NEWMAP
typedef u16 wpos16;
#else
typedef s16 wpos16;
#endif

#define KEY_A      0x0001
#define KEY_B      0x0002
#define KEY_SELECT 0x0004
#define KEY_START  0x0008
#define KEY_RIGHT  0x0010
#define KEY_LEFT   0x0020
#define KEY_UP     0x0040
#define KEY_DOWN   0x0080
#define KEY_R      0x0100
#define KEY_L      0x0200

typedef struct {
    int speed_mph, in_car, near_car, nitro;
    int hp, money, wanted, wanted_flash, weapon, ammo, hurt_t;
    const char *weapon_name;
    const char *msg1, *msg2; int msg_t; u8 msg_low;          /* mission / info text */
    const char *big; int big_color, big_t;       /* centre-screen banner */
    int countdown, race_cp, race_total;
    int px, py, pang;                            /* radar centre + heading */
    int bx[12], by[12], bc[12], nblips;          /* radar blips: 1 job, 2 goal, 3 target, 4 police */
    int timer_s, pressure, car_hp;              /* car_hp: 0..100, -1 on foot */                       /* mission clock (s, -1 none), chase pressure % (-1 none) */
    int title;                                   /* title screen: 1 main menu, 2 the minigames list */
    u8 title_id[8];                              /* which label each title item shows (TITLE_*) */
    const char *menu_title, *menu_item[12], *menu_note; int menu_n, menu_sel;
    int shop, shop_pose, shop_cash, mini;
    int floor_mode, cue, timing, hits, verdict, streak;
    const char *dj;
    int club_fr, club_booth, club_dancer;        /* the club: dance frame (twelve a beat, 96), close view (1 private booth, 2 show camera), which dancer */        /* mini: a minigame is on screen */
                 /* shop interior: 1 + type (0 = outside), clerk pose, hold-up cash */
    const char *shop_name, *shop_note, *shop_line, *shop_big;
    const char *stats_line[16]; int stats_n;
    int clock_min;                               /* time of day for the HUD clock */     /* pause menu > STATS page */
    const char *dlg_who, *dlg_l1, *dlg_l2;       /* story dialogue page */
    s16 dlg_show;                                /* letters typed out so far */
    u8 dlg_all;                                  /* 1: whole pages at once (emulator benchmark runs: the key scripts count on it) */
    int cutscene;                                /* letterbox the dialogue */
    int big_img;                                 /* banner art for the big text: 1 WASTED, 2 BUSTED, 3 MISSION PASSED, 4 FAILED */
    int scene;                                   /* bumped when the view jumps (respawn): the screen fades */
    const char *radio_name; int radio_t;         /* station name, shown briefly after a change */
#define MAX_PK_BLIPS 16
    wpos16 pk_x[MAX_PK_BLIPS], pk_y[MAX_PK_BLIPS]; u8 pk_t[MAX_PK_BLIPS]; int npk;   /* pickups on the radar (type: 2 = health) */
#define MAX_MAP_ICONS 96
    int map;                                     /* pause menu > MAP: the whole city on screen */
    wpos16 map_x[MAX_MAP_ICONS], map_y[MAX_MAP_ICONS]; u8 map_t[MAX_MAP_ICONS]; int map_n;   /* 10 + shop type (+ 32: yours), 1 job, 2 goal, 3 target, 5 side job */
    int map_cx, map_cy, map_upp;                 /* the map view: centre (units) and units per screen pixel */
#define GARAGE_BAYS 6
    int garage_open, bay, angle, preview, current_set, condition;
    u32 bays[GARAGE_BAYS];
    u16 tune;
    int tuning, category;
    const char *part, *option, *effect, *bill;   /* bill: what the chosen parts cost */
    int garage_locked;                           /* only looking: not at a safehouse or workshop */
    int shop_fit;                                /* Niko stands in the room: 1 + his outfit (safehouse, clothes shop) */
    const char *stats_title;                     /* STATS or CONTROLS */
    int cross, cross_x, cross_y, cross_gap;      /* the crosshair: 0 none, 1 white, 2 red; its middle on the screen, how wide it is open */
    int credits;                                 /* rolling credits: how far they have come (pixels + 1), 0 = none */
    const char *const *credit_l; int credit_n;
} GameHud;
void hud_draw(u16 *fb);
int hud_map_span(void);                          /* the map's width (units) and its first unit */
int hud_map_origin(void);
typedef struct { u32 a01, a2; } TxtObj;          /* the three OBJ attribute halfwords, ready to copy (v3.4) */
#define MAX_TXT 96
extern TxtObj g_txt[MAX_TXT]; extern int g_ntxt; extern int g_icon;   /* g_icon: the weapon icon to show */
void hud_glyph_tile(int g, u32 *tile); int hud_nglyphs(void); void radar_init(void);
void radar_build(u32 *tiles4bpp, int part);      /* 64x64, 4bpp, 1D tile order; part 0..3 per frame */
extern GameHud g_hud;
extern const u16 map_marker_rgb[7];            /* palette entries 1..6 while the city map is up */

void game_init(void);
void game_update(u16 keys, int dt);           /* keys: 1 = pressed; dt in 1/16384 s */
int game_crowd_due(void);                       /* people and cats still to move for the last update */
void game_crowd(void);
int game_title_active(void);
int game_tod(void);                           /* time of day, minutes 0..1439 */
int game_rain(void);                          /* how hard it rains, 0..16 */
int game_daylight_screen(void);               /* title, shop and minigame screens keep daylight colours */
void game_build_scene(Camera *cam, Sprite *out, int *nout);
void scene_near_ahead(void);                          /* spare time after it: renew the list of nearby props (v3.7) */
int game_lights(u32 *tab, u16 *lv, int beam, const Camera *cam);   /* night light pools: WIN1 spans and levels; 1 = on */
int game_beam(u32 *tab, u16 *lv, const Camera *cam);   /* headlight window span and brightness per scanline; 1 = on */

extern int foot_zoom;                 /* how much larger the picture is shown on foot: 256 - the step (28; 0 in a car) */
#endif
