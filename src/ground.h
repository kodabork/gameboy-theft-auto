/* Ground height and surface lookups on the 1 m terrain map. */
#ifndef GROUND_H
#define GROUND_H
#include "engine.h"
#include "terrain.h"
#ifdef NEWMAP
#include "newmap.h"
#define HM_DATA nm_hmap                   /* the height map: 8 m cells, (height + 1 m) * 4 */
#define HM_W NM_HMAP_W
#define HM_ORG 0
#else
#define HM_DATA terrain_hc
#define HM_W HMAP_W
#define HM_ORG TMAP_ORIGIN
#endif

#ifdef HILLS
/* terrain height (units) at world point x, y: bilinear on the 8 m height map (terrain_hc) */
static inline int ground_h(int x, int y)
{
#if defined(HILL_FLATT) || defined(HILL_RENDERONLY)
    return 0;
#endif
#ifdef HOST
    { static int ff = -1; if (ff < 0) ff = getenv("FLATT") != 0; if (ff) return 0; }
#endif
    int u = x - HM_ORG, v = y - HM_ORG;
    const int hi = (HM_W - 1) * 128 - 1;
    if (u < 0) u = 0; else if (u > hi) u = hi;
    if (v < 0) v = 0; else if (v > hi) v = hi;
    int fx = u & 127, fy = v & 127;
    const unsigned char *p = HM_DATA + (v >> 7) * HM_W + (u >> 7);
    int a = (p[0] << 7) + (p[1] - p[0]) * fx;
    int b = (p[HM_W] << 7) + (p[HM_W + 1] - p[HM_W]) * fx;
#ifdef HILL_SCALE
    return ((((a << 7) + (b - a) * fy) >> 12) - 16) * HILL_SCALE;   /* test builds: steeper hills */
#else
    return (((a << 7) + (b - a) * fy) >> 12) - 16;
#endif
}
/* rise of the ground (units) over 3 m along the unit heading (c, s) (Q14) at x, y: the bilinear
   map's slope from one cell lookup */
static inline int ground_rise3(int x, int y, int c, int s)
{
#if defined(HILL_FLATT) || defined(HILL_RENDERONLY)
    return 0;
#endif
    int u = x - HM_ORG, v = y - HM_ORG;
    const int hi = (HM_W - 1) * 128 - 1;
    if (u < 0) u = 0; else if (u > hi) u = hi;
    if (v < 0) v = 0; else if (v > hi) v = hi;
    int fx = u & 127, fy = v & 127;
    const unsigned char *p = HM_DATA + (v >> 7) * HM_W + (u >> 7);
    int p0 = p[0], p1 = p[1], p2 = p[HM_W], p3 = p[HM_W + 1];
    int gx = (p1 - p0) * (128 - fy) + (p3 - p2) * fy;          /* map steps per cell, x 128 */
    int gy = (p2 - p0) * (128 - fx) + (p3 - p1) * fx;
    int r = (((gx * c + gy * s) >> 14) * 3) >> 8;              /* units over 3 m: (gx / 128) map steps per cell * 4 units * 48 / 128 */
#ifdef HILL_SCALE
    r *= HILL_SCALE;
#endif
    return r;
}
#else
static inline int ground_h(int x, int y) { (void)x; (void)y; return 0; }   /* flat ground */
static inline int ground_rise3(int x, int y, int c, int s) { (void)x; (void)y; (void)c; (void)s; return 0; }
#endif

/* terrain_m / terrain_r of map cell (u, v), 0 <= u, v < TMAP_W. In the ROM they are packed
   (tools/pack_terrain.py): the coast ring in full, and inside the street grid (cells 64..1357) only a
   water bit, since only "is it water?" is ever asked there (tm_cell gives TM_WATER or TM_GRID) and no
   road samples lie there (tr_cell gives 0). */
#define TRING_A 64
#define TRING_B 1358
#ifdef HOST
static inline int tm_cell(int u, int v) { return terrain_m[v * TMAP_W + u]; }
static inline int tr_cell(int u, int v) { return terrain_r[v * TMAP_W + u]; }
#else
static inline int tring_index(int u, int v)      /* -1 inside the grid */
{
    if (v < TRING_A) return v * TMAP_W + u;
    if (v >= TRING_B) return TRING_A * TMAP_W + (TRING_B - TRING_A) * (TRING_A + TMAP_W - TRING_B) + (v - TRING_B) * TMAP_W + u;
    int row = TRING_A * TMAP_W + (v - TRING_A) * (TRING_A + TMAP_W - TRING_B);
    if (u < TRING_A) return row + u;
    if (u >= TRING_B) return row + TRING_A + (u - TRING_B);
    return -1;
}
int tm_cell(int u, int v);                        /* collide.c */
int tr_cell(int u, int v);
#endif
#ifdef NEWMAP
static inline int ground_mat(int x, int y)        /* new map: only water is told apart (TM_GRID otherwise) */
{
    return nm_surface(x, y) == NM_WATER ? TM_WATER : TM_GRID;
}
#else
static inline int ground_mat(int x, int y)        /* TM_* code (no shade bit); inside the grid only water is told apart */
{
    int u = (x - TMAP_ORIGIN) >> 4, v = (y - TMAP_ORIGIN) >> 4;
    if ((unsigned)u >= TMAP_W || (unsigned)v >= TMAP_W) return TM_WATER;
    return tm_cell(u, v) & 127;
}
#endif
#endif
