/* New York - original 3D open-city engine for Game Boy Advance.
   World units: 1 unit = 1/16 metre. Angles: 4096 per full turn. */
#ifndef ENGINE_H
#define ENGINE_H
#include "tables.h"
#include "terrain.h"

#ifndef NO_HILLS
#define HILLS            /* rolling hills (render.c hill_prep, ground.h); -DNO_HILLS builds the flat city */
#endif
/* light on the ground after dark (headlight beam, street lamp and fire pools: game_beam, game_lights).
   Off since v2.2: they are screen-space brightening (window + BLDY), which also lit the cars and people
   standing in them with hard edges. -DGROUND_LIGHTS=1 brings them back. */
#ifndef GROUND_LIGHTS
#define GROUND_LIGHTS 0
#endif

#ifdef HOST
#define EWRAM_BSS
#else
#define EWRAM_BSS __attribute__((section(".ewram")))
#endif

/* Thumb instruction fetches fit the 16-bit video bus. See gba.ld. */
#if defined(NEWMAP) && !defined(HOST) && !defined(NO_VRAM_CODE)
#define FAST_CODE(n) __attribute__((section(".fast" #n), noinline))
#else
#define FAST_CODE(n)
#endif

typedef unsigned char  u8;  typedef signed char  s8;
typedef unsigned short u16; typedef signed short s16;
typedef unsigned int   u32; typedef signed int   s32;

#define SCR_W   120      /* logical columns (each is 2 physical pixels) */
#define SCR_H   160
#define HORIZON 80
#define FX      86
#define FY      172
#define NEARZ   8
#define FARZ    3200
#define M(x)    ((int)((x)*16))   /* metres -> units */

static inline int isin(int a) { return sin_tab[a & 4095]; }
static inline int icos(int a) { return sin_tab[(a + 1024) & 4095]; }
int iatan2(int y, int x);
int isqrt(u32 v);

/* Palette layout:
     0..7    sky gradient
     8..103  world materials: 8 + mat*8 + fog*2 + light   (fog 0..3, light 0..1)
     104..254 pre-rendered sprite colours (sprite index i -> 103 + i) */
enum { MAT_ASPHALT, MAT_SIDEWALK, MAT_YELLOW, MAT_GRASS, MAT_BRICK, MAT_BROWN,
       MAT_CONCRETE, MAT_SAND, MAT_GLASS, MAT_WATER, MAT_SILVER, MAT_TRIM, NUM_MATS };
#define WPAL(m, fog, light) (8 + (m) * 8 + (fog) * 2 + (light))

typedef struct { s16 x0, y0, x1, y1; u16 h; s16 base; u8 mat, wmat; } Building;   /* base: ground level of the pad */

typedef struct {
    int x, y, h, c, s, gh;
    int focus, focus_z;  /* subject index and exact boom length, zero depth for a free camera */
    int focus_n;         /* how many sprites up to focus are the subject (PC build) */
} Camera;   /* h: eye height (absolute), gh: ground under it; c,s Q14 */

/* A sprite to draw. frame: index into spr_frames, bit 15 mirrored; h: height over the ground it stands on (units);
   mods: garage paint, wheels and body (cars), outfit << 8 (the player); across: how far to the right of the view.
   On the GBA scene.s works out where it is in the picture (its depth is in the sorted list, skey_), so the place is not kept (v3.7). */
#if defined(NEWMAP) && !defined(HOST)
#define SCENE_ASM
typedef struct __attribute__((aligned(4))) { u16 frame; s16 h; u16 mods; s16 across; } Sprite;
extern u32 skey_[66];                                 /* the list, nearest first: depth << 8 | number, after two zeros */
struct Scene {                                        /* scene.s (game.c game_build_scene) */
    int x, y, c, s;                                   /* the camera */
    u32 *last; Sprite *next;                          /* the last of the list, the next free record */
    int mods, limit;                                  /* of the next sprite; how far view_dist sees */
    int boom, focus;                                  /* how far the camera is from what it follows (0: nothing), and the number of that */
};
extern struct Scene scn;
#else
typedef struct { int x, y; u16 frame; s16 h; u16 mods; s16 across; } Sprite;   /* x, y: its place on the ground */
#endif
const u32 *car_pixels(int id, unsigned mods, const u8 **pix, int last);
int car_view(int i, int frame, unsigned mods);        /* the view of car i to draw while the wanted one is unpacked (v2.36) */
int car_unpack(int n);
int fine_ahead(void);                                /* spare time: n more pixels of it */
void car_frame_begin(void);                           /* once a frame, before car_view */
#ifndef CAR_STEP
#define CAR_STEP 1200                                 /* pixels a frame at least (about 12 scanlines) */
#endif
void draw_body(u16 *fb, int frame, unsigned mods, int x, int y, int z);
#define SPR_OUTLINE 0x4000   /* frame flag: draw a red outline round the sprite (street criminals) */
#define SPR_LIT 0x800      /* Sprite.mods of a car: head and tail lamps on */
#define SPR_BRAKE 0x1000   /* and its brake lights */
#define SPR_DENT 0x2000    /* your car, and it has dents (dent.inc); */
#define SPR_MARK 0x4000    /* (car_pixels: its tail lamps in marked colours) */
#define SPR_LEANS 0xC700   /* how far the body leans (rock.inc, lean.inc): five bits, cars only */
#define LEAN_STEPS(mods) ((int)((u32)(((mods) >> 8 & 7) | ((mods) >> 11 & 24)) << 27) >> 27)      /* rock.inc LEAN_BITS */
extern int dent_look;
int dent_view_now(int frame, u16 *mods), dent_work(int n), dent_bend(int n);
void dent_clear(void);
int dent_where(void);                                /* where it was hit, for a save: dent_hurts in dent.inc */
void dent_lamps_out(int lamps);
extern int loose_on, loose_hide;                     /* what hangs from it (loose.inc) */
void loose_set(int set, int hurt), loose_move(int v, int ahead, int left), loose_draw(int frame, unsigned mods, int sx8, int sb8, int z), loose_lost(void);
int loose_work(void);
/* render.c tumble.inc: cars that have tipped over */
typedef struct { short set, look, rel, roll, mid, far, crush; } HullView;      /* look: paint, 15 burnt out; rel: heading as seen, roll to its right (4096 = once round); mid: how high the middle is, far: how far away, 1/64 m */
int hull_can(int set), hull_show(int k, const HullView *v, int share), hull_work(int n);
void hull_shape(int set, int *s), hull_drop(int k), hull_lost(void);
void dent_hit(int set, int x, int y, int z, int nx, int ny, int deep, int wide, u32 seed);
#define SPR_LIGHT 0x7FF0   /* frame codes for lamp dots: +0 headlight, +1 tail light (drawn, not blitted) */
#define SPR_DECAL (-32768)   /* game side: push_h(..., SPR_DECAL) = flat on the ground */

#define MAX_BUILDINGS 1600
#define MAX_SPRITES 160

typedef struct {
    Building b[MAX_BUILDINGS]; int nb;
    u8 lotmat[(CITY_NB + 1) * (CITY_NB + 1)];
} World;

extern World g_world;

void render_init(void);
#if defined(NEWMAP) && !defined(HOST)
extern int ground_bottom, backdrop_valid;
#endif
void render_prep(const Camera *cam, const Sprite *spr, int nspr);   /* call before render_frame, with the same camera */
void render_near_ahead(void);                     /* spare time between the two: refresh the list of nearby buildings (v2.36) */
void render_frame(u16 *fb, const Camera *cam, const Sprite *spr, int nspr);

/* People drawn as hardware sprites (full horizontal resolution) */
#define MAX_PEOPLE 13
typedef struct { int x, y; u16 frame; u8 player, pad; } PersonReq;
typedef struct { s16 x, y; u16 pa; u16 frame; u8 half, dbl, hidden, player; } ObjPlace;
int render_people(const PersonReq *req, int n, ObjPlace *out);
void palette_build(u16 *pal);
#ifndef PAL_GRADE
#define PAL_GRADE 1
#endif
void palette_grade(u16 *pal);                    /* v2.13 colour grade of the day palette, once at boot */
void palette_mood(volatile u16 *out, int rain, int dim);   /* after palette_tod: an overcast sky and duller light (0..16), or all of it darker (credits) */
void palette_tod(volatile u16 *out, const u16 *day, int minute);   /* time-of-day re-tint of the day palette */
int tod_daylight(int minute);

#endif
