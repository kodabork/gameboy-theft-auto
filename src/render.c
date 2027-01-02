/* New York renderer. ARM code, copied to IWRAM on GBA.
   - Building walls: column by column, near to far, per-column clip (no overdraw).
     Facades get floors, window bays with varied glass, storefronts, cornices.
   - Ground: flat, floor-cast row by row into every pixel no wall covers. Inside the grid it
     uses the street tile texture; outside, the island material map (coast road, beach, sea).
   - Fog: 4 palette levels blended with a 2x2 ordered dither (looks like 16).
   - Cars, people, trees, lamps: pre-rendered sprites, scaled, occluded by walls. */
#ifndef HOST      /* newmap.h comes in through ground.h: this has to stand before the includes */
#define NM_CODE __attribute__((section(".romcode"), target("thumb")))
#endif
#include <stddef.h>
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
#endif
#include "engine.h"
#ifdef __arm__
#define THUMB_FN target("thumb")          /* compact Thumb code for rarely run functions */
#else
#define THUMB_FN unused                   /* PC builds */
#endif
#include "assets.h"
#include "outfits.h"
#include "textures.h"
#include "terrain.h"
#include "world.h"
#include "ground.h"

typedef long long s64;

/* Exclusive visible limit. Zero also represents all negative roof edges. */
#ifdef NEWMAP
struct WallCols { u8 ymax[SCR_W], gfl[SCR_W];      /* together: wall_span (wallcol.s) reaches both from one register */
#ifndef HOST
    u8 pad[8], link[SCR_W];                          /* nm_ground (nmrun.s): lists of columns, together with gfl */
#endif
} cols_ __attribute__((aligned(4)));
#define col_ymax cols_.ymax
#define col_gfl cols_.gfl                       /* first row of ground below the nearest wall, 255 = none recorded yet */
#else
static u8 col_ymax[SCR_W] __attribute__((aligned(4)));
#endif
/* Inverse depth (bits 9..31), guard rail present (8), first
   visible wall row (0..7). An ordinary sprite column needs just one
   load. The nearest projected depth is below 2^21 at NEARZ = 8. */
u32 col_wiz[SCR_W];
#define WALL_Z(c) ((int)(col_wiz[c] >> 9))
#define WALL_TOP(c) ((int)(col_wiz[c] & 255))
#define HAS_RAIL(c) (col_wiz[c] & 256)
#ifndef NEWMAP
static int cols_left;
#endif
#ifdef NEWMAP
#ifndef HILLS
#error "NEWMAP needs HILLS (row depths come from row_z)"
#endif
EWRAM_BSS s16 col_ltop[SCR_W];   /* EWRAM: only guard rails and sprite columns read them */
EWRAM_BSS s32 col_liz[SCR_W];   /* the nearest low wall (guard rail) in front of the nearest tall wall: things behind it show above it */
#ifdef HOST
static int wall_low;         /* draw_buildings: the wall being drawn is a guard rail */
#endif
EWRAM_BSS static u32 gtog[SCR_H + 1][4];   /* per row, the columns where ground starts or stops. On the GBA only for ground between two walls of a
                                              column (wall_gap); nm_ground makes lists of the others from cols_ (v3.6) */
#ifndef HOST
EWRAM_BSS static u8 gap_on;                /* gtog has bits set in this frame */
#endif
#define GTOG(y, x) (gtog[y][(x) >> 5] ^= 1u << ((x) & 31))
#endif

static const Camera *C;
static u16 *FB;

#define PIX2(i) ((u16)((i) | ((i) << 8)))
#define ROR16(x) (((x) >> 16) | ((x) << 16))

static const u8 bayer[4] = { 2, 10, 14, 6 };   /* index (x&1) | (y&1)<<1 */

static inline void to_cam(int wx, int wy, int *ox, int *oz)
{
    int dx = wx - C->x, dy = wy - C->y;
    *oz = (dx * C->c + dy * C->s) >> 14;
    *ox = (dx * C->s - dy * C->c) >> 14;
}

/* fog in 1/16 steps: 0..48 */
static inline int fog16(int z)
{
    int f = z < 480 ? 0 : ((z - 480) * 3) / 170;   /* clean up to 30 m, 48 at FARZ */
    return f > 47 ? 47 : f;
}
/* v2.28: clean haze. The four haze levels used to be mixed in a checkerboard of 2-pixel blocks, which made everything past the
   first block look coarse and kept those walls off the full-width paired texels (wallcol.s takes them only for one level a column) */
#ifndef FOG_CHECKER
#define FOG_CHECKER 0
#endif
#ifndef WALL_FLAT
#define WALL_FLAT 24          /* flat hazy walls from this haze level: 16 = 77 m, 24 = 115 m, 32 = 143 m, 40 = 171 m */
#endif
#define FOG_DITHER(i) (FOG_CHECKER ? bayer[i] : 8)
static inline int fog_pick(int f16, int dither)
{
    int l = f16 >> 4;
    if ((f16 & 15) > dither && l < 3) l++;
    return l;
}

/* ---------------------------------------------------------------- walls */
/* Inverse depth (iz = FY*65536/z) is linear across a wall in screen space, so heights come
   from an add per column; texture u and depth z are divided out once every 4 columns. */
/* Per inverse-depth bucket and column parity, pack both fog variants
   exactly where wallcol.s expects them. Bit 0 marks distant solid walls. */
/* First visible fog at level 3 (480 + 3*170/3), above Bayer minimum 2. */
#define ZK (FY * 65536)
#define WALL_FOG_COUNT (((ZK / 650) >> 8) + 1)
EWRAM_BSS u16 wall_fog[WALL_FOG_COUNT][2];
EWRAM_BSS static u16 col_ang[SCR_W];          /* view angle of each column, 1024 per turn */


void vfill(u16 *dst, int rows, u16 c0, u16 c1);
/* fill rows [r0, r1] of one column with a 2-colour vertical dither */
static inline void vspan(u16 *col, int r0, int r1, u16 c0, u16 c1)
{
    if (r0 > r1) return;
    u16 *p = col + r0 * SCR_W;
    if (r0 & 1) { u16 t = c0; c0 = c1; c1 = t; }
#ifdef HOST
    int n = r1 - r0 + 1;
    while (n >= 2) { p[0] = c0; p[SCR_W] = c1; p += 2 * SCR_W; n -= 2; }
    if (n) *p = c0;
#else
    vfill(p, r1 - r0 + 1, c0, c1);         /* hand-written ARM: 8 rows a pass, one instruction per pixel */
#endif
}
#ifdef HOST
static u16 *vfill2(u16 *p, int n, u32 c)
{
    for (int i = 0; i < n; i++, p += SCR_W) *p = (u16)((i & 1) ? c >> 16 : c);
    return p;
}
#else
u16 *vfill2(u16 *p, int n, u32 c);     /* vfill.s: n rows from p, colours alternating low/high half of c */
#endif
/* the facade's bands, top to bottom: fill the rows from cr down to (not including) 'until', clipped to
   the last row re1 - 1; p points at row cr. Even rows take c0, odd rows c1 (a vertical dither). */
#define BAND(until, c0, c1) do { int u_ = (until); if (u_ > re1) u_ = re1; \
    if (u_ > cr) { u32 e_ = (u32)(c0) | ((u32)(c1) << 16); p = vfill2(p, u_ - cr, (cr & 1) ? ROR16(e_) : e_); cr = u_; } } while (0)
#define BANDP(until, cc) do { int u_ = (until); if (u_ > re1) u_ = re1; \
    if (u_ > cr) { u32 e_ = (cc); p = vfill2(p, u_ - cr, (cr & 1) ? ROR16(e_) : e_); cr = u_; } } while (0)
/* fill from row cr down to (but not including) row 'until' (clipped to re); returns next row */
static inline int band(u16 *col, int cr, int re, int until, u16 c0, u16 c1)
{
    int last = until - 1;
    if (last > re) last = re;
    if (last >= cr) { vspan(col, cr, last, c0, c1); return last + 1; }
    return cr;
}



/* First row of ground below the nearest wall. On the city map
   255 means no visible ground boundary has been recorded yet. */
#ifndef NEWMAP
static s16 col_gfl[SCR_W] __attribute__((aligned(4)));
#endif
#ifdef HILLS
/* Hills, the way racing games draw them: the height profile straight ahead of the camera (hp_tab) is
   taken to hold across the whole width of the view, so every screen row is still one depth (row_z) and
   the ground floor-casts exactly as on flat ground. Walls stand on the profile and are cut where nearer
   ground rises in front of them; sprites stand on it and are cut the same way. A view with no hills in
   it (hills_frame = 0) draws as flat ground at its height (href). */
#define HILL_FN __attribute__((noinline, section(".romcode"), THUMB_FN))   /* once a frame: compact Thumb in ROM */
#define HILL_FAST HILL_FN                          /* ROM since v3.4: once a frame, or once a wall on a hill */
#ifdef __arm__
#define TH_INL static inline __attribute__((always_inline, target("thumb")))
#else
#define TH_INL static inline __attribute__((always_inline))
#endif
static int hills_frame, href, ytop = HORIZON + 1, last_camh = -0x7fffffff;   /* ytop: first row with ground (rows above are sky) */
EWRAM_BSS static s16 row_z[SCR_H];                   /* depth of the ground in each row >= ytop */
/* The march out along the profile visits a fixed list of depths (hz_z: z += 16 + z / 8 from NEARZ). hz_y[k] is the
   first row of ground nearer than step k's depth (SCR_H: none on screen), and hz_of[z >> 4] the first step at or
   beyond depth z (rounded to 16), so "first row of ground nearer than z" is hz_y[hz_of[z >> 4]]. */
#define NHZ 30                                       /* steps from NEARZ to 4095 (checked in render_init) */
typedef struct {                                     /* one block, so the assembly (vfill.s hill_march) reaches it from one base */
    s16 hp[18];                                      /* ground height straight ahead at depth 256 * i (two height-map cells) */
    u16 z[NHZ];
    s32 r[NHZ];                                      /* recip_z[z[k]] */
    u8 y[NHZ + 1];
} HillT;
_Static_assert(offsetof(HillT, z) == 36 && offsetof(HillT, r) == 96 && offsetof(HillT, y) == 216 && NHZ == 30 && HORIZON == 80 && NEARZ == 8 && SCR_H == 160, "hills.s hill_march");
#ifdef NEWMAP
_Static_assert(HM_W == 384 && HM_ORG == 0, "hills.s hill_sample (NEWMAP)");
#else
_Static_assert(HM_W == 180 && HM_ORG == -1024, "hills.s hill_sample");
#endif
#ifndef HOST
const unsigned char *const hill_map = HM_DATA;       /* hills.s hill_sample reads the height map through this */
#endif
EWRAM_BSS HillT hill_t;
#define hp_tab hill_t.hp
#define hz_z hill_t.z
#define hz_r hill_t.r
#define hz_y hill_t.y
#define nhz NHZ
EWRAM_BSS u8 hz_of[256];
#define OCCL(z) hz_y[hz_of[(z) >> 4]]
EWRAM_BSS u32 rcp24[512];                            /* 2^24 / d */
#define CFW ((HM_W + 7) / 8)                         /* 64 m cells over the height map: flat height or 0xFFFF */
EWRAM_BSS static u16 cflat[CFW * CFW];
#define NGAP 96                                      /* ground seen between two walls of a column */
EWRAM_BSS static u8 gap_x[NGAP], gap_a[NGAP], gap_b[NGAP];
static int ngap, ngap_lim;                           /* ngap_lim: NGAP on hilly frames, else 0 */
static inline int hp_at(int z)                       /* profile height at depth z (0..4095) */
{
    int i = z >> 8, f = z & 255;
    return hp_tab[i] + (((hp_tab[i + 1] - hp_tab[i]) * f) >> 8);
}
TH_INL int th_ground_h(int x, int y)                 /* ground_h (ground.h), compiled as Thumb */
{
#ifdef HILL_FLATT
    return 0;
#endif
#ifdef HOST
    return ground_h(x, y);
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
    return ((((a << 7) + (b - a) * fy) >> 12) - 16) * HILL_SCALE;
#else
    return (((a << 7) + (b - a) * fy) >> 12) - 16;
#endif
}
TH_INL int th_hp_at(int z)
{
    int i = z >> 8, f = z & 255;
    return hp_tab[i] + (((hp_tab[i + 1] - hp_tab[i]) * f) >> 8);
}
void hill_sample(s16 *out, int x16, int y16, int dx, int dy);   /* vfill.s: 18 x ground_h(x16 >> 4, y16 >> 4), stepping */
u32 hill_march(int camh, s32 yp16, s16 *row_z);                 /* vfill.s: the march in hill_prep; ycur | k << 16 */
TH_INL u32 th_recip24(u32 d) { int sh = 0; while (d > 511) { d >>= 1; sh++; } return rcp24[d] >> sh; }
/* is anything but flat ground in view? Then build the profile and the depth of every ground row. */
static HILL_FAST void hill_prep(void)
{
    const int c = C->c, s = C->s, far = 4000, side = 2800;
    int xs[3] = { C->x, C->x + ((c * far + s * side) >> 14), C->x + ((c * far - s * side) >> 14) };
    int ys[3] = { C->y, C->y + ((s * far - c * side) >> 14), C->y + ((s * far + c * side) >> 14) };
    int x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
    for (int i = 1; i < 3; i++) { if (xs[i] < x0) x0 = xs[i]; if (xs[i] > x1) x1 = xs[i]; if (ys[i] < y0) y0 = ys[i]; if (ys[i] > y1) y1 = ys[i]; }
    int cx0 = (x0 - HM_ORG) >> 10, cx1 = (x1 - HM_ORG) >> 10, cy0 = (y0 - HM_ORG) >> 10, cy1 = (y1 - HM_ORG) >> 10;
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0; if (cx1 > CFW - 1) cx1 = CFW - 1; if (cy1 > CFW - 1) cy1 = CFW - 1;
    if (cx0 > CFW - 1) cx0 = CFW - 1; if (cy0 > CFW - 1) cy0 = CFW - 1; if (cx1 < 0) cx1 = 0; if (cy1 < 0) cy1 = 0;
    int v = cflat[cy0 * CFW + cx0];
    for (int y = cy0; y <= cy1 && v != 0xFFFF; y++) for (int x = cx0; x <= cx1; x++) if (cflat[y * CFW + x] != v) { v = 0xFFFF; break; }
    ngap = 0; ngap_lim = 0;
#ifdef HILL_FORCE
    v = 0xFFFF;
#endif
#ifdef HOST
    { static int fh = -1; if (fh < 0) fh = getenv("FORCEH") != 0; if (fh) v = 0xFFFF; }
#endif
    if (v != 0xFFFF) {                               /* flat view: rows as on flat ground at height href */
        hills_frame = 0; href = v * 4 - 16; ytop = HORIZON + 1;
#ifdef HILL_SCALE
        href *= HILL_SCALE;
#endif
        const int camh = C->h - href;
        if (camh != last_camh) {                     /* row depths of the last flat view (a hilly view clears it) */
            last_camh = camh;
            for (int r = HORIZON + 1; r < SCR_H; r++) { int z = (camh * row_k[r]) >> 16; row_z[r] = (s16)(z > 4095 ? 4095 : z); }
        }
        return;
    }
    last_camh = -0x7fffffff;
    hills_frame = 1; href = 0; ngap_lim = NGAP;
    {   const int dx = c >> 2, dy = s >> 2;          /* 256 units ahead, in 1/16 units */
        int x = C->x << 4, y = C->y << 4;
#if defined(HOST) || defined(HILL_FLATT) || defined(HILL_SCALE)
        for (int i = 0; i < 18; i++, x += dx, y += dy) hp_tab[i] = (s16)th_ground_h(x >> 4, y >> 4);
#else
        hill_sample(hp_tab, x, y, dx, dy);
#endif
    }
    /* march out along the profile; a sample that shows above every row so far owns the rows it passes */
    const int camh = C->h;
    int dh = camh - th_hp_at(NEARZ); if (dh > 1400) dh = 1400; if (dh < -1400) dh = -1400;
    s32 yp16 = (HORIZON << 16) + dh * recip_z[NEARZ];
#ifdef HOST
    int ycur = SCR_H - 1, zp = NEARZ, k = 0;
    do {
        hz_y[k] = (u8)(ycur + 1);                    /* depths up to this step: hidden below the rows so far */
        const int z = hz_z[k];
        dh = camh - th_hp_at(z); if (dh > 1400) dh = 1400; if (dh < -1400) dh = -1400;
        const s32 y16 = (HORIZON << 16) + dh * hz_r[k];
        k++;
        int ynew = (y16 + 32767) >> 16;              /* first row whose centre lies below the sample */
        if (ynew < 0) ynew = 0;
        if (ynew <= ycur && yp16 > y16) {
            u32 dyr = (u32)(yp16 - y16) >> 8; if (dyr < 1) dyr = 1;
            const u32 inv = th_recip24(dyr);         /* 2^24 / (rows * 256) */
            const int ez = zp - z;                   /* back towards the last sample */
            u32 t = (u32)((((ycur << 16) + 32768) - y16) >> 8) * inv >> 8;   /* 16.16 from this sample */
            if (t > 65536) t = 65536;
            s32 zz = (z << 16) + ez * (int)t, dz = ez * (int)inv;           /* depth 16.16, per row up */
            for (s16 *rz = row_z + ycur, *e = row_z + ynew; rz >= e; rz--, zz -= dz) *rz = (s16)(zz >> 16);
            ycur = ynew - 1;
        }
        yp16 = y16; zp = z;
    } while (k < nhz && ycur >= 0);
#else
    const u32 km = hill_march(camh, yp16, row_z);    /* vfill.s: the loop above */
    int ycur = (s16)km, k = (int)(km >> 16);
#endif
    for (; ycur > HORIZON; ycur--) row_z[ycur] = 4095;   /* past the far plane: haze, as on flat ground */
    ytop = ycur + 1;
    for (; k <= nhz; k++) hz_y[k] = (u8)ytop;
}
#ifdef HILL_RENDERONLY
static HILL_FN int cam_ground(int x, int y) { return th_ground_h(x, y); }
#endif
/* first row of ground nearer than the wall, exact at its two ends and linear between (16.16 at column c0) */
TH_INL int th_wall_oc(int z, int iz)                /* first row of nearer ground; below the screen: where the ground at z would be */
{
    int o = OCCL(z);
    if (o >= SCR_H) { int y = HORIZON + (((C->h - th_hp_at(z)) * iz) >> 16); if (y > 16000) y = 16000; if (y > o) o = y; }
    return o;
}
static HILL_FAST s32 wall_occl(int sx0, int sx1, int z0, int z1, int iz0, int iz1, int c0, s32 *doc)   /* once per wall */
{
    int o0 = th_wall_oc(z0, iz0), o1 = th_wall_oc(z1, iz1);
    int den = sx1 - sx0, num = (c0 << 8) + 128 - sx0;           /* screen x, 8.8 */
    if (den < 256) { *doc = 0; return (o0 < o1 ? o0 : o1) << 16; }
    if (num < 0) num = 0; if (num > den) num = den;
    int sh = 0; while ((den >> sh) > 32767) sh++;
    const u32 R = th_recip24((u32)(den >> sh));                 /* 2^24 / den (shifted): no division */
    *doc = ((o1 - o0) * (s32)R) >> sh;                          /* per column */
    return (o0 << 16) + 32768 + (o1 - o0) * (s32)(((u32)(num >> sh) * R) >> 8);
}
#endif

#ifdef HOST
/* rows cr..r1-1 of one facade section whose top edge is at screen y16 (16.16), as wallcol.s .Lpaired */
static inline u16 *tex_run(u16 *p, int cr, int r1, const TexTile *T, int x, int v, int row, s32 y16, u32 step)
{
    if (x < 0) x = 0;
    const u8 *c = tex_pixels + T->off[v] + 2 * tex_cols[T->w / 20 - 1][row][x];
    s32 d = (cr << 16) + 32768 - y16; if (d < 0) d = 0;
    unsigned long long t = (unsigned long long)(unsigned)d * step;
    for (int n = r1 - cr; n > 0; n--, p += SCR_W, t += (unsigned long long)step << 16) { const u8 *q = c + 2 * (t >> 32); *p = q[0] | (q[1] << 8); }
    return p;
}
#endif
/* the textured part of one wall column: parapet, storeys and ground floor (rows rs..re) */
#ifdef HOST
typedef TexStyle WallStyle;
typedef TexTile WallTile;
#define wall_styles tex_styles
#else
/* Resolve style and mip lookups once. Tiles of the same dimensions share
   the column table (tex_cols). make_photo_textures.py checks the shapes. */
typedef struct {
    u32 shu;
    const u16 (*columns)[128];
    const u8 *pixels[32];
} WallTile;
typedef struct { const WallTile *st[4], *gr[8], *co; } WallStyle;
static EWRAM_BSS WallTile wall_tiles[sizeof tex_tiles / sizeof tex_tiles[0]];
EWRAM_BSS WallStyle wall_styles[sizeof tex_styles / sizeof tex_styles[0]];
_Static_assert(offsetof(WallTile, columns) == 4 && offsetof(WallTile, shu) == 0 && offsetof(WallTile, pixels) == 8, "wallcol.s tile layout");
_Static_assert(offsetof(WallStyle, gr) == 16 && offsetof(WallStyle, co) == 48, "wallcol.s style layout");
#endif
#ifndef HOST
/* what city_draw (wallcol.s) keeps in its frame, in this order */
struct CityArgs { int x, y, c, s, x2, y2, c1, s1, ac, as; const u8 *boxes; int level; const u8 *top; int eye; const s16 *hp;
                  u32 dst, wiz; s32 camh, rows; const u32 *keys; };
_Static_assert(sizeof(struct CityArgs) == 80 && HORIZON == 80 && SCR_W == 120 && SCR_H == 160 && NEARZ == 8 && FX == 86 && !FOG_CHECKER, "wallcol.s city_draw");
_Static_assert(sizeof(NmBld) == 56 && offsetof(NmBld, x0) == 16 && offsetof(NmBld, len) == 40 && offsetof(NmBld, h) == 48 && offsetof(NmBld, mat) == 52 &&
               offsetof(NmBld, light) == 53 && offsetof(NmBld, style) == 54 && offsetof(NmBld, flags) == 55, "wallcol.s city_draw");
_Static_assert(sizeof(WallStyle) == 52 && offsetof(HillT, hp) == 0 && offsetof(HillT, y) == 216 && WALL_FOG_COUNT == 68, "wallcol.s");
void city_draw(const struct CityArgs *);
#else
typedef struct { const WallStyle *TS; int H, camh, seed; int bay, shu, kmax; const WallTile *Tst; int gb; const WallTile *Tgr; } WallK;   /* bay..Tst: storey tile of the last bay */
static __attribute__((noinline)) void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt, int v, int row, int tu)
{
    const TexStyle *TS = K->TS;
    const int H = K->H, camh = K->camh, seed = K->seed;
    int cr = rs;
        const s32 hz16 = HORIZON << 16;
        #define MODW(x, T) ((x) - (int)(((u32)(x) * (T)->rw) >> 20) * (T)->w)
        {   /* parapet: top metre */
            const TexTile *T = &tex_tiles[TS->co];
            int r1 = HORIZON - ((((H - 16) - camh) * izc) >> 16); if (r1 > re + 1) r1 = re + 1;
            if (r1 > cr) {
                const int tx = MODW(tu, T);
                p = tex_run(p, cr, r1, T, tx, v, row, hz16 - (H - camh) * izc, dvt);
                cr = r1;
            }
        }
        if (cr <= re) {
            int bay = (tu * 26215) >> 20;                             /* tu / 40 */
            if (bay != K->bay) {
                K->bay = bay;
                const TexTile *T_ = &tex_tiles[TS->st[((u32)(bay + seed) * 2654435761u) >> 30]];
                K->Tst = T_; K->shu = (T_->h * 8) / 5;                /* storey height in units */
                /* storeys from 4 m up; the topmost one is cut by the parapet: (H - 16 - 64) / shu */
                K->kmax = K->shu == 56 ? ((H - 80) * 1171) >> 16 : (((H - 80) >> 1) * 1171) >> 16;
            }
            const TexTile *T = K->Tst;
            int shu = K->shu, k = K->kmax;
            if (k >= 0) {
                const int tx = MODW(tu, T);
                const s32 step = shu * izc;
                s32 pb = (64 + k * shu - camh) * izc;                 /* (bottom of storey k - camh) * izc */
                for (; k >= 0 && cr <= re; k--, pb -= step) {
                    int r1 = HORIZON - (pb >> 16);
                    if (r1 <= cr) continue;
                    if (r1 > re + 1) r1 = re + 1;
                    p = tex_run(p, cr, r1, T, tx, v, row, hz16 - (pb + step), dvt);
                    cr = r1;
                }
            }
            if (cr <= re) {
                int gb = (tu * 17477) >> 20;                          /* tu / 60 */
                if (gb != K->gb) { K->gb = gb; K->Tgr = &tex_tiles[TS->gr[(((u32)gb * 2654435761u + (u32)seed * 40503u) >> 29)]]; }
                const TexTile *G = K->Tgr;
                int r1 = HORIZON - (((0 - camh) * izc) >> 16); if (r1 > re + 1) r1 = re + 1;
                if (r1 > cr) {
                    p = tex_run(p, cr, r1, G, tu - gb * 60, v, row, hz16 - (64 - camh) * izc, dvt);
                    cr = r1;
                }
            }
        }
        #undef MODW
}
#endif
#if defined(NEWMAP) && !defined(HOST)
/* Head start (gba_main.c, v2.31): the buildings may be drawn while the page still waits for its flip */
extern u8 fb_early;
void fb_row_wait(int row), fb_flip_wait(void);
#endif
#if defined(NEWMAP) && !defined(HOST)
/* Ground between a low foreground wall and the next one: hardly ever, so ROM (v3.4). */
HILL_FN void wall_gap(int c, int start, int end)
{
    if (start < ytop) start = ytop;
    if (start < end) {
        GTOG(start, c);
        GTOG(end, c);
        gap_on = 1;
    }
}
#endif
#if defined(HOST) || !defined(NEWMAP)
/* One face of a building, from its left end (x0, z0) to its right one in camera space. The new map's ROM has this in
   city_draw (wallcol.s); there and here a face whose right end is not to the right of its left one is seen from behind. */
static __attribute__((noinline)) void draw_wall(int x0, int z0, int u0, int x1, int z1, int u1,
                      int L, int H, int B, int mat, int wmat, int light, int seed, int style)
{
    if (z0 < NEARZ && z1 < NEARZ) return;
    if (z0 < NEARZ) {
        int t = ((NEARZ - z0) << 12) / (z1 - z0);
        x0 += ((x1 - x0) * t) >> 12; u0 += ((u1 - u0) * t) >> 12; z0 = NEARZ;
    } else if (z1 < NEARZ) {
        int t = ((NEARZ - z1) << 12) / (z0 - z1);
        x1 += ((x0 - x1) * t) >> 12; u1 += ((u0 - u1) * t) >> 12; z1 = NEARZ;
    }
    if (z0 > 4095) z0 = 4095;
    if (z1 > 4095) z1 = 4095;
    /* x*FX*256/z == x*recip_z[z]/512 (FY = 2*FX): a multiply instead of two divisions */
    int sx0 = (60 << 8) + (int)(((s64)x0 * recip_z[z0]) >> 9);
    int sx1 = (60 << 8) + (int)(((s64)x1 * recip_z[z1]) >> 9);
#ifndef NEWMAP
    if (sx0 > sx1) {
        int t;
        t = sx0; sx0 = sx1; sx1 = t; t = x0; x0 = x1; x1 = t;
        t = z0; z0 = z1; z1 = t;     t = u0; u0 = u1; u1 = t;
    }
#endif
    int c0 = (sx0 + 127) >> 8, c1 = (sx1 + 127) >> 8;
    if (c0 < 0) c0 = 0;
    if (c1 > SCR_W) c1 = SCR_W;
    if (c0 >= c1) return;

#ifdef HILLS
    int camh = C->h - B;                 /* heights below are relative to the wall's base */
#else
    int camh = C->h; (void)B;            /* flat ground: every building stands at height 0 */
#endif
    int hc = H - camh;
    int iz0 = recip_z[z0], iz1 = recip_z[z1];
    /* fully hidden behind nearer walls? */
    int yt0 = HORIZON - ((hc * iz0) >> 16), yt1 = HORIZON - ((hc * iz1) >> 16);
    int ytmin = yt0 < yt1 ? yt0 : yt1;
    if (ytmin < 0) ytmin = 0;  /* negative limits already hide the entire column */
    int vis = 0;
    for (int c = c0; c < c1; c++) if (col_ymax[c] > ytmin) { vis = 1; break; }
    if (!vis) return;

    int dx16 = (sx1 - sx0) >> 4; if (dx16 < 1) dx16 = 1;
    int izstep = ((iz1 - iz0) << 4) / dx16;                    /* per column */
    int uz0 = u0 * (iz0 >> 4), uz1 = u1 * (iz1 >> 4);           /* u/z, scaled */
    int uzstep = ((uz1 - uz0) / dx16) << 4;
    int frac = (c0 << 8) + 128 - sx0;
    int iz = iz0 + (int)(((s64)izstep * frac) >> 8);
    int uz = uz0 + (int)(((s64)uzstep * frac) >> 8);
#ifdef HILLS
    s32 oc16 = SCR_H << 16, doc = 0;     /* hills: first row of nearer ground, per column (16.16, linear across the wall) */
    if (hills_frame) oc16 = wall_occl(sx0, sx1, z0, z1, iz0, iz1, c0, &doc);
#define OC_STEP , oc16 += doc
#else
#define OC_STEP
#endif
    int ua = 0, ub = 0, blk = -1, cstart = 0;
    u32 dva = 0, dvb = 0; int izb_last = -1;             /* dvb = K / izb_last: reused when the next block starts there */

    WallK K = { &wall_styles[style], H, camh, seed, -1, 0, 0, 0, -1, 0 };
    for (int c = c0; c < c1; c++, iz += izstep, uz += uzstep OC_STEP) {
        int ym = col_ymax[c]-1;
        if (ym < 0) continue;
        int izc = iz < 64 ? 64 : iz;
        int yt = HORIZON - ((hc * izc) >> 16);
        if (yt > ym) continue;                                  /* hidden in this column */
        int yb = HORIZON + ((camh * izc) >> 16);
#ifdef NEWMAP
        { int o = oc16 >> 16; if (yb > o) yb = o; }             /* nearer ground hides the rest */
        int rs = yt < 0 ? 0 : yt;
        int re = yb - 1 < ym ? yb - 1 : ym;
        if (col_gfl[c] > SCR_H) {                               /* the nearest wall: also when it runs off the bottom (v3.6: a rail
                                                                   beside the camera vanished where a building stood behind it) */
            col_gfl[c] = (u8)(yb < 0 ? 0 : yb > SCR_H ? SCR_H : yb);
        }
        else if (re < ym) {                                     /* ground between this wall and the nearer one (rows g0..ym) */
            int g0 = re + 1 > rs ? re + 1 : rs; if (g0 < ytop) g0 = ytop;
            if (g0 <= ym) { GTOG(g0, c); GTOG(ym + 1, c); }
        }
        if (WALL_Z(c) == 0) {
            if (!wall_low) { col_wiz[c] |= ((u32)izc << 9) | (u32)rs; }
            else if (!HAS_RAIL(c)) { col_wiz[c] = 256; col_liz[c] = izc; col_ltop[c] = yt; }
        }
#elif defined(HILLS)
        { int o = oc16 >> 16; if (yb > o) yb = o; }             /* nearer ground hides the rest */
        int rs = yt < 0 ? 0 : yt;
        int re = yb - 1 < ym ? yb - 1 : ym;
        if (WALL_Z(c) == 0) { col_wiz[c] |= ((u32)izc << 9) | (u32)rs; col_gfl[c] = (s16)(yb < 0 ? 0 : yb); }
        else if (re < ym && ngap < ngap_lim) {                  /* hills: ground between this wall and the nearer one */
            int g0 = re + 1 > rs ? re + 1 : rs;
            gap_x[ngap] = (u8)c; gap_a[ngap] = (u8)g0; gap_b[ngap] = (u8)ym; ngap++;
        }
#else
        int rs = yt < 0 ? 0 : yt;
        int re = yb - 1 < ym ? yb - 1 : ym;
        if (WALL_Z(c) == 0) { col_wiz[c] |= ((u32)izc << 9) | (u32)rs; col_gfl[c] = (s16)(yb < 0 ? 0 : yb); }
#endif
        col_ymax[c] = rs;
#ifndef NEWMAP
        if (!rs) cols_left--;
#endif
        if (rs > re) continue;

        unsigned fog = izc >= (WALL_FOG_COUNT << 8) ? 0 : wall_fog[izc >> 8][c & 1];
        u16 *col = FB + c;
        if (fog & 1) {
            int fe = (fog >> 6) & 3, fo = fog >> 14;
            vspan(col, rs, re, PIX2(WPAL(mat, fe, light)), PIX2(WPAL(mat, fo, light)));
            continue;
        }
        /* texture u: exact every 4 columns, linear in between */
        int b = c >> 2;
        if (b != blk) {
            int izb = iz + izstep * 4; if (izb < 64) izb = 64;
            if (b == blk + 1 && c == cstart + 4) ua = ub;
            else ua = uz / (izc >> 4 > 0 ? izc >> 4 : 1);
            ub = (uz + uzstep * 4) / (izb >> 4 > 0 ? izb >> 4 : 1);
            /* Vertical step uses the same four-column endpoints. Limit
               extrapolation past the wall only for the vertical samples. */
            if (izb < (izc >> 1)) izb = izc >> 1;
            dva = izc == izb_last ? dvb : 2684354560u / (u32)izc;
            dvb = izb == izc ? dva : 2684354560u / (u32)izb;
            izb_last = izb;
            blk = b; cstart = c;
        }
        int u = ua + (((ub - ua) * (c - cstart)) >> 2);
        if (u < 0) u = 0;
        if (u > L) u = L;                 /* past the wall's end (edge of screen, near plane): stay on the wall */
        u32 dvt = dva + (u32)(((s32)(dvb - dva) * (c - cstart)) >> 2);
        /* wallcol.s .Llevel: the vertical mip from texels a row, the horizontal level from texels a column */
        const int fl = fog >> 6 & 3; int du4 = ub - ua; if (du4 < 0) du4 = -du4;
        if (fl && dvt < 65537u) dvt = 2684354560u / (u32)izc;      /* a grazing wall's clamped end: its actual depth */
        int mip = 0;
        if (dvt <= 0x10000 && !fl) { if (dvt == 0x10000) dvt--; dvt <<= 1; }
        else { mip = 1 + ((dvt >> 1) > 0x10000) + ((dvt >> 2) > 0x10000); dvt >>= mip; }
        const int du = du4 >> mip, row = mip * 4 + (du >= 10) + (du >= 22) + (du >= 44);
        tex_column(&K, col + rs * SCR_W, rs, re, izc, dvt, (light * 4 + fl) * 4 + mip, row, (u * 5) >> 3);
    }
}
#endif

#ifndef NEWMAP
typedef struct { s16 idx; s16 key; } SortEnt;
EWRAM_BSS static SortEnt vis[MAX_BUILDINGS];
#endif

#ifdef NEWMAP
static int bld_reach = 1 << 14;            /* the largest chunk_reach (kept for reference) */
EWRAM_BSS static u16 chunk_reach[NM_NC * NM_NC];   /* per chunk: its buildings all lie within this of its centre */
EWRAM_BSS static u32 visk[MAX_BUILDINGS+2];   /* the buildings in view: distance << 20 | index, ascending */
_Static_assert(FARZ < 4096, "visk keys");   /* how far any building reaches from its chunk's centre (+ margin), set in render_init */
/* new map: convex quads from ROM, near to far; a face is drawn when the camera is on its outer side */
/* the buildings in view, near to far, into vis */
static int visible_count;
/* Two steps (v2.36). near_list walks the map for every building that could come into view while the camera stays
   within LIST_MOVE of here on each axis and turns less than about 5.4 degrees: that takes a few frames at speed,
   and longer on foot. bld_list then makes the exact list from those every frame: the same buildings in the same
   order as a full search. */
#ifdef HOST
#define NEAR_CODE __attribute__((noinline))
#else
#define NEAR_CODE __attribute__((noinline, section(".romcode"), THUMB_FN))   /* (mostly in waiting time: gave its fast memory to street_cover, v3.9) */
#endif
enum { LIST_MOVE = 128, LIST_FAR = LIST_MOVE * 3 / 2, LIST_OFF = 182, LIST_W = 76 };   /* 182 = 128 * sqrt 2, rounded up */
EWRAM_BSS static struct { int x, y, c, s, n; u16 id[MAX_BUILDINGS+1]; } nearby;
extern u32 one_off;
#ifndef HOST
/* near_pick (wallcol.s): the entries of id (up to one of 0xFFFF) whose box reaches into the view, sorted into q */
struct PickArgs { int cx, cy; u32 lx, ly, rx, ry, signs; const u8 *boxes; const u16 *id; u32 *q; };      /* signs: how far to look << 16 | bits 3..0 */
_Static_assert(sizeof(struct PickArgs) == 40, "wallcol.s near_pick");
int near_pick(const struct PickArgs *);
#define PICK_SIGNS(lx, ly, rx, ry) ((u32)(lx) >> 31 << 3 | (u32)(ly) >> 31 << 2 | (u32)(rx) >> 31 << 1 | (u32)(ry) >> 31)
/* Every building of the chunks that reach into the wider view, then near_pick as seen from LIST_BACK behind the camera:
   from there the side planes lie as far out as the list needs them (v3.7: half the time). The C version below is the reference. */
enum { LIST_BACK = 280, LIST_SEES = FARZ + LIST_FAR + LIST_BACK * 9 / 8 + 4 };
_Static_assert(LIST_BACK * (LIST_W * 1024) + 163840 - 2 * 86000 >= 160000 + 118000 * LIST_OFF && LIST_SEES < 4096, "near_list");
NEAR_CODE static void near_list(void)
{
    const int cx = C->x, cy = C->y, far = FARZ + LIST_FAR + 2;
    int bx0 = (cx - far) >> 10, bx1 = (cx + far) >> 10, by0 = (cy - far) >> 10, by1 = (cy + far) >> 10;
    if (bx0 < 0) bx0 = 0; if (by0 < 0) by0 = 0; if (bx1 > NM_NC - 1) bx1 = NM_NC - 1; if (by1 > NM_NC - 1) by1 = NM_NC - 1;
    /* chunks near to far (rows and columns from the camera's side), so most entries go in at the end */
    const int dj = C->s >= 0 ? 1 : -1, di = C->c >= 0 ? 1 : -1;
    const int bjs = dj > 0 ? by0 : by1, bje = dj > 0 ? by1 + 1 : by0 - 1;
    const int bis = di > 0 ? bx0 : bx1, bie = di > 0 ? bx1 + 1 : bx0 - 1;
    /* Inward normals of a view LIST_W/FX = tan 41.4 degrees to each side (62/86: 35.8) */
    const int lx = (LIST_W*C->c + FX*C->s) >> 4, ly = (LIST_W*C->s - FX*C->c) >> 4;
    const int rx = (LIST_W*C->c - FX*C->s) >> 4, ry = (LIST_W*C->s + FX*C->c) >> 4;
    u16 *q = nearby.id;
    for (int bj = bjs; bj != bje; bj += dj) {
        const int x0 = (bis << 10) + 512 - cx, y0 = (bj << 10) + 512 - cy;
        int l = lx * x0 + ly * y0, r = rx * x0 + ry * y0;
        const int dl = lx * 1024 * di, dr = rx * 1024 * di;
        for (int k = bj * NM_NC + bis, ke = bj * NM_NC + bie; k != ke; k += di, l += dl, r += dr) {
            const int out = -(chunk_reach[k] + LIST_OFF) * 118;     /* its buildings all lie within chunk_reach of its centre (render_init) */
            if (l >> 10 < out || r >> 10 < out) continue;
            for (int i = nm_bstart[k], ie = nm_bstart[k + 1]; i < ie; i++) *q++ = (u16)i;
        }
    }
    *q = 0xFFFF;
    const struct PickArgs a = { cx - ((LIST_BACK * C->c) >> 14), cy - ((LIST_BACK * C->s) >> 14), __builtin_abs(lx), __builtin_abs(ly), __builtin_abs(rx),
        __builtin_abs(ry), LIST_SEES << 16 | PICK_SIGNS(lx, ly, rx, ry), (const u8 *)nm_blds + 16, nearby.id, visk + 1 };
    visk[0] = 0;
    const int nv = near_pick(&a);
    for (int k = 0; k < nv; k++) nearby.id[k] = (u16)visk[k + 1];
    nearby.id[nv] = 0xFFFF;
    nearby.n = nv; nearby.x = cx; nearby.y = cy; nearby.c = C->c; nearby.s = C->s;
}
#else
NEAR_CODE static void near_list(void)
{
    int nv = 0;
    visk[0] = 0;
    const int cx = C->x, cy = C->y, far = FARZ + LIST_FAR + 2;
    int bx0 = (cx - far) >> 10, bx1 = (cx + far) >> 10, by0 = (cy - far) >> 10, by1 = (cy + far) >> 10;
    if (bx0 < 0) bx0 = 0; if (by0 < 0) by0 = 0; if (bx1 > NM_NC - 1) bx1 = NM_NC - 1; if (by1 > NM_NC - 1) by1 = NM_NC - 1;
    /* chunks near to far (rows and columns from the camera's side), so most entries go in at the end */
    const int dj = C->s >= 0 ? 1 : -1, di = C->c >= 0 ? 1 : -1;
    const int bjs = dj > 0 ? by0 : by1, bje = dj > 0 ? by1 + 1 : by0 - 1;
    const int bis = di > 0 ? bx0 : bx1, bie = di > 0 ? bx1 + 1 : bx0 - 1;
    /* Inward normals of a view LIST_W/FX = tan 41.4 degrees to each side (62/86: 35.8), scaled down so the
       full chunk range fits in signed 32-bit products. */
    const int lx = (LIST_W*C->c + FX*C->s) >> 4, ly = (LIST_W*C->s - FX*C->c) >> 4;
    const int rx = (LIST_W*C->c - FX*C->s) >> 4, ry = (LIST_W*C->s + FX*C->c) >> 4;
    for (int bj = bjs; bj != bje; bj += dj)
    for (int bi_ = bis; bi_ != bie; bi_ += di) {
    int i = nm_bstart[bj * NM_NC + bi_], ie = nm_bstart[bj * NM_NC + bi_ + 1];
    if (i == ie) continue;
    {   /* the whole chunk out of view? Its buildings all lie within cr of its centre (chunk_reach, render_init) */
        int xm, zm; const int cr = chunk_reach[bj * NM_NC + bi_] + LIST_OFF;
        to_cam((bi_ << 10) + 512, (bj << 10) + 512, &xm, &zm);
        if (zm + cr < 0) continue;
        _Static_assert(FX == 86, "chunk plane bound");           /* |(86,76)| < 115 */
        if (__builtin_abs(xm)*FX > zm*LIST_W + cr*116) continue;
    }
    for (; i < ie; i++) {
        const NmBld *b = &nm_blds[i];
        /* Two aligned ROM reads cover the entire bounding box. */
        u32 lo, hi;
        __builtin_memcpy(&lo, __builtin_assume_aligned(&b->x0,4),4);
        __builtin_memcpy(&hi, __builtin_assume_aligned(&b->x1,4),4);
        int x0 = lo & 65535, y0 = lo >> 16, x1 = hi & 65535, y1 = hi >> 16;
        x0 -= cx; x1 -= cx; y0 -= cy; y1 -= cy;
        /* Maximum dot product of the whole AABB with each normal (length under 118000), less the camera's move */
        enum { SLACK = 160000 + 118000 * LIST_OFF };
        if (lx*(lx < 0 ? x0 : x1) + ly*(ly < 0 ? y0 : y1) < -SLACK ||
            rx*(rx < 0 ? x0 : x1) + ry*(ry < 0 ? y0 : y1) < -SLACK) continue;
        int ax = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0;
        int ay = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
        int d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
        if (d > far) continue;
        if (nv >= MAX_BUILDINGS) goto listed;
        u32 *q = visk + ++nv, k1;                        /* visk[0] is the zero sentinel */
        const u32 key = ((u32)d << 20) | (u32)i;
        while ((k1 = q[-1]) > key) { *q = k1; q--; }
        *q = key;
    }
    }
listed:
    for (int k = 0; k < nv; k++) nearby.id[k] = (u16)(visk[k + 1] & 0xFFFFF);
    nearby.id[nv] = 0xFFFF;
    _Static_assert(NM_N_BLDS < 0xFF00, "nearby.id");
    nearby.n = nv; nearby.x = cx; nearby.y = cy; nearby.c = C->c; nearby.s = C->s;
}
#endif
#ifndef HOST
#define PICK_CODE __attribute__((section(".romcode"), target("thumb"), noinline))
#else
#define PICK_CODE __attribute__((noinline))
#endif
PICK_CODE static int bld_list(void)
{
    const int cx = C->x, cy = C->y;
    if ((unsigned)(cx - nearby.x + LIST_MOVE) > 2u * LIST_MOVE || (unsigned)(cy - nearby.y + LIST_MOVE) > 2u * LIST_MOVE ||
        nearby.c * C->c + nearby.s * C->s < 16312 * 16384) { near_list(); one_off += 1500; }     /* cos 5.4 degrees */
    int nv = 0;
    visk[0] = 0;
    /* Inward normals for the two side planes */
    const int lx = (62*C->c + FX*C->s) >> 4, ly = (62*C->s - FX*C->c) >> 4;
    const int rx = (62*C->c - FX*C->s) >> 4, ry = (62*C->s + FX*C->c) >> 4;
    /* Maximum dot product of the whole AABB with each normal, against a margin which covers the two truncated
       coefficients plus the final camera-space rounding. */
    enum { PICK_SLACK = 163840 };
#ifndef HOST
    const struct PickArgs a = { cx, cy, __builtin_abs(lx), __builtin_abs(ly), __builtin_abs(rx), __builtin_abs(ry),
        FARZ << 16 | PICK_SIGNS(lx, ly, rx, ry), (const u8 *)nm_blds + 16, nearby.id, visk + 1 };
    nv = near_pick(&a);
#else
    const u16 *id = nearby.id, *end = id + nearby.n;
    while (id < end) {
        const int i = *id++;
        const NmBld *b = &nm_blds[i];
        const int x0 = b->x0 - cx, x1 = b->x1 - cx, y0 = b->y0 - cy, y1 = b->y1 - cy;
        if (lx*(lx < 0 ? x0 : x1) + ly*(ly < 0 ? y0 : y1) < -PICK_SLACK ||
            rx*(rx < 0 ? x0 : x1) + ry*(ry < 0 ? y0 : y1) < -PICK_SLACK) continue;
        int ax = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0;
        int ay = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
        int d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
        if (d > FARZ) continue;
        u32 *q = visk + ++nv, k1;                        /* visk[0] is the zero sentinel */
        const u32 key = ((u32)d << 20) | (u32)i;
        while ((k1 = q[-1]) > key) { *q = k1; q--; }
        *q = key;
    }
#endif
#ifdef CHECK_NEAR                                    /* PC tests: the same count as a search of the whole map */
    {   int all = 0;
        for (int i = 0; i < NM_N_BLDS; i++) {
            const NmBld *b = &nm_blds[i];
            const int x0 = b->x0 - cx, x1 = b->x1 - cx, y0 = b->y0 - cy, y1 = b->y1 - cy;
            int ax = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0, ay = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
            if ((ax > ay ? ax + (ay >> 1) : ay + (ax >> 1)) > FARZ) continue;
            if (lx*(lx < 0 ? x0 : x1) + ly*(ly < 0 ? y0 : y1) < -PICK_SLACK || rx*(rx < 0 ? x0 : x1) + ry*(ry < 0 ? y0 : y1) < -PICK_SLACK) continue;
            all++;
        }
        static int bad; extern int printf(const char *, ...);
        if (all != nv && bad++ < 20) printf("NEAR MISS %d of %d, move %d %d\n", nv, all, cx - nearby.x, cy - nearby.y);
    }
#endif
    return nv;
}
/* Called while main waits for the beam, between render_prep and render_frame: when nearby is more than half used up,
   make it now rather than inside a busy frame. It shares visk with the exact list, so that is made again. */
#ifndef HOST
__attribute__((section(".romcode"), target("thumb"), noinline)) void render_near_ahead(void)
{
    if ((unsigned)(C->x - nearby.x + LIST_MOVE / 2) > LIST_MOVE || (unsigned)(C->y - nearby.y + LIST_MOVE / 2) > LIST_MOVE ||
        nearby.c * C->c + nearby.s * C->s < 16366 * 16384) {                  /* cos 2.7 degrees */
        near_list();
        visible_count = bld_list();
    }
}
#endif
#ifndef HOST
__attribute__((noinline, section(".romcode"), target("thumb"))) static void draw_buildings(void)
{
    int level = href;                                /* no building's foot stands higher */
    if (hills_frame) {
        level = hp_tab[0];
        for (int i = 1; i <= 16; i++) if (hp_tab[i] > level) level = hp_tab[i];
    }
    visk[visible_count + 1] = ~0u;
    const struct CityArgs a = { C->x, C->y, C->c, C->s, 2 * C->x, 2 * C->y, C->c, C->s, __builtin_abs(C->c), __builtin_abs(C->s),
        (const u8 *)nm_blds + 16, level - C->h, col_ymax, C->h, hills_frame ? hp_tab : 0,
        (u32)FB - SCR_W * 2 - 2 * (u32)col_ymax, (u32)col_wiz - 4 * (u32)col_ymax, C->h - href,
        fb_early ? 0 : 0x7fffffff, visk + 1 };
    city_draw(&a);
}
#else
/* The same picture as city_draw. Buildings behind nearer walls are not picked out first here: their walls draw nothing. */
static __attribute__((noinline)) void draw_buildings(void)
{
    for (const u32 *v = visk + 1; v <= visk + visible_count; v++) {
        int bi = (int)(*v & 0xFFFFF);
        const NmBld *b = &nm_blds[bi];
        int qx[4], qz[4], behind = 0;                    /* the corners in camera space (the faces' end points) */
        for (int q = 0; q < 4; q++) { to_cam(b->x[q], b->y[q], &qx[q], &qz[q]); behind |= qz[q] < NEARZ; }
        if (behind) {                                    /* all behind the camera, or right or left of the view? */
            unsigned outside = 7;
            for (int q = 0; q < 4; q++) {
                if (qz[q] >= NEARZ) outside &= ~1u;
                if (qx[q]*FX <= qz[q]*62) outside &= ~2u;
                if (-qx[q]*FX <= qz[q]*62) outside &= ~4u;
            }
            if (outside) continue;
        }
        int BB = href;                                   /* hills: the lowest profile height under its corners */
        if (hills_frame) {
            BB = 0x7fff;
            for (int q = 0; q < 4; q++) {
                int zz = qz[q];
                if (zz < 0) zz = 0; if (zz > 4095) zz = 4095;
                int h = hp_at(zz);
                if (h < BB) BB = h;
            }
        }
        for (int e = 0; e < 4; e++) {
            const int e1 = (e + 1) & 3, L = b->len[e];
            if (b->flags & (16 << e)) continue;                                        /* a guard rail's end where the next piece joins */
            if ((qz[e] < NEARZ) != (qz[e1] < NEARZ) && qx[e] * qz[e1] >= qx[e1] * qz[e]) continue;   /* cut by the near plane: seen from behind? */
            wall_low = b->flags & 2;
            draw_wall(qx[e], qz[e], 0, qx[e1], qz[e1], L, L, b->h, BB, b->mat, 0, b->light >> e & 1, bi * (3 + 2 * e), b->style);
        }
    }
    wall_low = 0;
}
#endif
#else
static void draw_buildings(void)
{
    const World *w = &g_world;
    int nv = 0;
    int cx = C->x, cy = C->y;
    /* only the blocks within FARZ of the camera */
    int bx0 = (cx - FARZ) >> 10, bx1 = (cx + FARZ) >> 10, by0 = (cy - FARZ) >> 10, by1 = (cy + FARZ) >> 10;
    if (bx0 < 0) bx0 = 0; if (by0 < 0) by0 = 0; if (bx1 > NB - 1) bx1 = NB - 1; if (by1 > NB - 1) by1 = NB - 1;
    for (int bj = by0; bj <= by1; bj++)
    for (int i = blk_start[bj * NB + bx0], ie = blk_start[bj * NB + bx1 + 1]; i < ie; i++) {
        const Building *b = &w->b[i];
        int qx = cx < b->x0 ? b->x0 : (cx > b->x1 ? b->x1 : cx);
        int qy = cy < b->y0 ? b->y0 : (cy > b->y1 ? b->y1 : cy);
        int ax = cx - qx, ay = cy - qy;
        if (ax < 0) ax = -ax;
        if (ay < 0) ay = -ay;
        int d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
        if (d > FARZ) continue;
        int xs[4], zs[4];
        to_cam(b->x0, b->y0, &xs[0], &zs[0]); to_cam(b->x1, b->y0, &xs[1], &zs[1]);
        to_cam(b->x1, b->y1, &xs[2], &zs[2]); to_cam(b->x0, b->y1, &xs[3], &zs[3]);
        int behind = 0, right = 0, left = 0;
        for (int k = 0; k < 4; k++) {
            if (zs[k] < NEARZ) behind++;
            if (xs[k] * FX > zs[k] * 62) right++;
            if (-xs[k] * FX > zs[k] * 62) left++;
        }
        if (behind == 4 || right == 4 || left == 4) continue;
        int j = nv++;
        while (j > 0 && vis[j - 1].key > d) { vis[j] = vis[j - 1]; j--; }
        vis[j].idx = i; vis[j].key = d;
    }
    for (int k = 0; k < nv && cols_left > 0; k++) {
        int bi = vis[k].idx;
        const Building *b = &w->b[bi];
        int H = b->h;
#ifdef HILLS
        int BB = href;                                   /* hills: the lowest profile height under its corners */
        if (hills_frame) {                               /* (bld_base, written out here in ARM: once per building) */
            const int c = C->c, sn = C->s;
            const int a0 = (b->x0 - C->x) * c, a1 = (b->x1 - C->x) * c, e0 = (b->y0 - C->y) * sn, e1 = (b->y1 - C->y) * sn;
            int zc[4] = { (a0 + e0) >> 14, (a1 + e0) >> 14, (a0 + e1) >> 14, (a1 + e1) >> 14 };
            BB = 0x7fff;
#pragma clang loop unroll(disable)
            for (int q = 0; q < 4; q++) {
                int zz = zc[q]; if (zz < 0) zz = 0; if (zz > 4095) zz = 4095;
                const s16 *hp = hp_tab + (zz >> 8);
                int h = hp[0] + (((hp[1] - hp[0]) * (zz & 255)) >> 8);
                if (h < BB) BB = h;
            }
        }
#define BASE_ BB
#else
#define BASE_ b->base
#endif
        int style = (b->mat == MAT_GLASS) ? 2 : (b->mat == MAT_BROWN) ? 1 : (b->mat == MAT_TRIM) ? 5 :
                    (b->mat == MAT_CONCRETE) ? ((bi & 1) ? 3 : 2) : (b->mat == MAT_SAND || b->mat == MAT_SIDEWALK) ? 4 : (bi % 3 == 0 ? 4 : 0);
        int xa, za, xb, zb;
        if (cx < b->x0) {
            to_cam(b->x0, b->y1, &xa, &za); to_cam(b->x0, b->y0, &xb, &zb);
            draw_wall(xa, za, 0, xb, zb, b->y1 - b->y0, b->y1 - b->y0, H, BASE_, b->mat, b->wmat, 0, bi * 3, style);
        } else if (cx > b->x1) {
            to_cam(b->x1, b->y0, &xa, &za); to_cam(b->x1, b->y1, &xb, &zb);
            draw_wall(xa, za, 0, xb, zb, b->y1 - b->y0, b->y1 - b->y0, H, BASE_, b->mat, b->wmat, 0, bi * 5, style);
        }
        if (cy < b->y0) {
            to_cam(b->x0, b->y0, &xa, &za); to_cam(b->x1, b->y0, &xb, &zb);
            draw_wall(xa, za, 0, xb, zb, b->x1 - b->x0, b->x1 - b->x0, H, BASE_, b->mat, b->wmat, 1, bi * 7, style);
        } else if (cy > b->y1) {
            to_cam(b->x1, b->y1, &xa, &za); to_cam(b->x0, b->y1, &xb, &zb);
            draw_wall(xa, za, 0, xb, zb, b->x1 - b->x0, b->x1 - b->x0, H, BASE_, b->mat, b->wmat, 1, bi * 11, style);
        }
    }
}

#endif
/* ------------------------------------------------------ streets and sky */
/* ---------------------------------------------------------------- ground */
EWRAM_BSS static s32 col_k[SCR_W];                     /* column slope (2x-119)/(2FX), 16.16 */
EWRAM_BSS u8 fogpair[128][2][2];                         /* palette fog offsets [z>>5][column parity][row parity] */
#ifndef NEWMAP
#define GRID_LIM GRID_U
#define LOTW (NB + 1)

/* palette base (8 + mat*8, no light) per terrain material code */
const u8 tm_b8[10] = { 8 + MAT_GRASS * 8, 8 + MAT_WATER * 8, 8 + MAT_SAND * 8, 8 + MAT_GRASS * 8, 8 + MAT_BROWN * 8,
                              8 + MAT_ASPHALT * 8, 8 + MAT_YELLOW * 8, 8 + MAT_SIDEWALK * 8, 8 + MAT_SIDEWALK * 8, 8 + MAT_CONCRETE * 8 };

/* palette base (8 + mat*8 + light) per street tile code; 0xFF/0xFE = the block's lot surface */
static const u8 tile_base[11] = {
    0xFF, 8 + MAT_ASPHALT * 8 + 1, 8 + MAT_SIDEWALK * 8 + 1, 8 + MAT_YELLOW * 8 + 1, 8 + MAT_SILVER * 8 + 1,
    8 + MAT_ASPHALT * 8, 8 + MAT_SIDEWALK * 8, 8 + MAT_CONCRETE * 8, 0xFE,
    8 + MAT_TRIM * 8 + 1, 8 + MAT_GRASS * 8
};
EWRAM_BSS u8 lot_base[LOTW * LOTW];      /* palette base (no light) of each block's lot (EWRAM: read only for lot texels) */
EWRAM_BSS u8 tile_pal[128 * 128 + 32 * LOTW];   /* tile_base[ground_tile[i]], resolved once at start-up; then lot_base in rows of 32 (vfill.s glot) */
_Static_assert(LOTW <= 32, "glot in vfill.s: lot rows of 32");
#define GRID_TX (GRID_LIM >> 3)

/* on-grid ground texel -> palette base (lots resolved per block) */
static inline __attribute__((always_inline)) int grid_px(int gu, int gv, const u8 *tp, const u8 *lb)
{
    int b = tp[((gv >> 9) & (127 << 7)) | ((gu >> 16) & 127)];
    if (b >= 0xFE) b = lb[(gv >> 23) * LOTW + (gu >> 23)] + (b & 1);
    return b;
}
/* Off-grid ground spans. Everything except the lane lines is constant inside one terrain cell
   (1 m; the street grid's edges and the map's edges fall on cell edges), so a run of pixels in
   the same cell reuses the last result: the per-pixel work is two adds and a compare. Lane
   lines are worked out per pixel, with the four road samples cached per sample block. The
   result is exactly gen_base's. u, v: terrain-map units (cell = 1 << 20). */
static struct { u32 cu, cv; } gc;
int gen_lanes;                                     /* lane lines on for the current row (read by vfill.s too) */
#define GRID_U0 ((u32)(-TMAP_ORIGIN) << 16)          /* u of street-grid texel 0 */
/* Lane lines: t, the road coordinate (1/64 m, 512 at the centre line) bilinearly interpolated from the
   four road samples around the pixel (terrain_r, every metre, offset by half a cell), picks the colour:
   zone 0 concrete, 1 asphalt, 2 edge line, 3 asphalt, 4 centre line (dashed cells only), 5 asphalt,
   6 edge line, 7 asphalt, 8 concrete. */
static inline int lane_zone(int t)
{
    return (t >= 218) + (t >= 230) + (t >= 262) + (t >= 499) + (t >= 526) + (t >= 763) + (t >= 795) + (t >= 807);
}
EWRAM_BSS u8 zone_of_t[128 * 8];          /* lane_zone(t) for every t the samples can give */
const u8 zone_base[9] = { 0, 8 + MAT_ASPHALT * 8 + 1, 8 + MAT_SIDEWALK * 8 + 1, 8 + MAT_ASPHALT * 8 + 1, 8 + MAT_ASPHALT * 8 + 1,
                                 8 + MAT_ASPHALT * 8 + 1, 8 + MAT_SIDEWALK * 8 + 1, 8 + MAT_ASPHALT * 8 + 1, 0 };
/* the sample block (2x2 road samples) of the last lane pixel, as interpolation coefficients:
   la = a0 + fx * da, lb = b0 + fx * db, t = (16 la + fy (lb - la)) >> 5. zone >= 0: the block has
   one zone throughout; ok = 0: not every sample is on a road (plain terrain colour). */
typedef struct { int rk, ok, zone, a0, da, b0, db; } LaneBlock;
LaneBlock lane_blk = { 0x7FFFFFFF, 0, 0, 0, 0, 0, 0 };
#define lk lane_blk
__attribute__((noinline, section(".romcode"))) void lane_block(int rk, int bx, int by)   /* ROM: a new block of road samples is rare */
{
    LaneBlock *L = &lk;
    int r0 = tr_cell(bx, by), r1 = tr_cell(bx + 1, by), r2 = tr_cell(bx, by + 1), r3 = tr_cell(bx + 1, by + 1);
    L->rk = rk; L->ok = r0 && r1 && r2 && r3;
    r0 &= 127; r1 &= 127; r2 &= 127; r3 &= 127;
    L->a0 = r0 << 4; L->da = r1 - r0; L->b0 = r2 << 4; L->db = r3 - r2;
    int lo = r0, hi = r0;
    if (r1 < lo) lo = r1; if (r1 > hi) hi = r1;
    if (r2 < lo) lo = r2; if (r2 > hi) hi = r2;
    if (r3 < lo) lo = r3; if (r3 > hi) hi = r3;
    int z = zone_of_t[lo * 8];                     /* the interpolated t always lies in [8 lo, 8 hi] */
    L->zone = z == zone_of_t[hi * 8] ? z : -1;
}
/* a road pixel close enough for lane lines: u, v map units, idx its cell, m the cell's terrain_m */
static inline __attribute__((always_inline)) int lane_px(u32 u, u32 v, int m)
{
    u32 su = u - (8u << 16), sv = v - (8u << 16);   /* sample-block coordinates */
    int bx = (int)su >> 20, by = (int)sv >> 20, rk = by * TMAP_W + bx;
    const LaneBlock *L = &lk;
    if (rk != L->rk) lane_block(rk, bx, by);
    if (!L->ok) return tm_b8[m & 127] + (m >> 7);
    int z = L->zone;
    if (z < 0) {                                   /* lines cross this block: per pixel */
        int fx = (su >> 16) & 15, fy = (sv >> 16) & 15;
        int la = L->a0 + fx * L->da, lb = L->b0 + fx * L->db;
        z = zone_of_t[((la << 4) + fy * (lb - la)) >> 5];
    }
    if (z == 0 || z == 8) return 8 + MAT_CONCRETE * 8 + (m >> 7);
    if (z == 4 && (tr_cell(u >> 20, v >> 20) >> 7)) return 8 + MAT_YELLOW * 8 + 1;
    return zone_base[z];
}
/* an off-grid texel (callers handle the street grid); sets the reuse cell gc.cu, gc.cv */
#ifdef HOST
#define ROM_THUMB
#else
#define ROM_THUMB __attribute__((section(".romcode"), THUMB_FN))   /* rare: ROM */
#endif
static __attribute__((noinline)) ROM_THUMB int gen_slow(u32 u, u32 v, int lanes)
{
    const u32 lim = (TMAP_W - 2) << 20;
    gc.cu = u; gc.cv = v;
    if (u >= lim || v >= lim) return 8 + MAT_WATER * 8 + (((u ^ v) >> 21) & 1);
    int m = tm_cell(u >> 20, v >> 20), mt = m & 127;
    if (!(lanes && mt >= TM_ROAD && mt != TM_PATH)) return tm_b8[mt] + (m >> 7);
    gc.cu = ~u;                                        /* lane lines: per pixel */
    return lane_px(u, v, m);
}
/* grid texel (the street grid's texels are smaller than a terrain cell, so no reuse) */
static inline __attribute__((always_inline)) int grid_uv(u32 g, u32 h)
{
    int b = tile_pal[((h >> 12) & (127 << 7)) | ((g >> 19) & 127)];
    if (b >= 0xFE) b = lot_base[(h >> 26) * LOTW + (g >> 26)] + (b & 1);
    return b;
}
/* one texel that is not in the current reuse cell: street grid, open sea, plain terrain, or a lane-line
   pixel (gen_slow). Updates the reuse cell (*cu, *cv) and returns the palette base. */
static inline __attribute__((always_inline)) u32 gen_miss(u32 u, u32 v, u32 *cu, u32 *cv)
{
    u32 g = u - GRID_U0, h = v - GRID_U0;
    if (g < ((u32)GRID_TX << 19) && h < ((u32)GRID_TX << 19)) { *cu = ~u; return (u32)grid_uv(g, h); }
    const u32 lim = (TMAP_W - 2) << 20;
    *cu = u; *cv = v;
    if (u >= lim || v >= lim) return 8 + MAT_WATER * 8 + (((u ^ v) >> 21) & 1);
    int m = tm_cell(u >> 20, v >> 20), mt = m & 127;
    if (mt < TM_ROAD || mt == TM_PATH || !gen_lanes) return (u32)(tm_b8[mt] + (m >> 7));
    *cu = ~u;                                          /* lane lines: no whole-cell reuse */
    return (u32)lane_px(u, v, m);
}
_Static_assert(8 + MAT_YELLOW * 8 + 1 == 25 && 8 + MAT_CONCRETE * 8 == 56 && sizeof(LaneBlock) == 28, "vfill.s lane constants");
_Static_assert(GRID_TX == 2590 && TMAP_W == 1424 && TMAP_ORIGIN == -1024 && 8 + MAT_WATER * 8 == 80 &&
               TM_ROAD == 5 && TM_PATH == 8 && TM_ROADE == 7, "vfill.s gen_run constants");
#ifdef HOST
/* off-grid ground: logical pixels p..e-1 of one row (pp: fog offsets of this pixel and the next) */
static __attribute__((noinline)) void gen_run(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp)
{
    u32 cu = ~u, cv = v, cb = 0;
    for (; p < e; p++, u += su8, v += sv8, pp = ROR16(pp)) {
        if (((u ^ cu) | (v ^ cv)) >= (1u << 20)) cb = gen_miss(u, v, &cu, &cv) * 0x0101;
        *p = (u16)(cb + pp);
    }
}
/* the same into two rows (pp0, pp1: fog offsets of the two rows) */
static __attribute__((noinline)) void gen_run2(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp0, u32 pp1)
{
    u32 cu = ~u, cv = v, cb = 0;
    for (; p < e; p++, u += su8, v += sv8, pp0 = ROR16(pp0), pp1 = ROR16(pp1)) {
        if (((u ^ cu) | (v ^ cv)) >= (1u << 20)) cb = gen_miss(u, v, &cu, &cv) * 0x0101;
        p[SCR_W] = (u16)(cb + pp1);
        p[0] = (u16)(cb + pp0);
    }
}
#else
void gen_run(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp);               /* vfill.s */
void gen_run2(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp0, u32 pp1);
#endif
#endif
#ifdef NEWMAP
/* ------------------------------------------------ new map ground (newmap.h)
   Per pixel: the 2 m cell under it (reused while the pixel stays in the same cell). Background cells
   are one colour. In a road segment's cells the lateral and along-road positions (lat, lon) of the
   pixel are kept incrementally (two adds per pixel; recomputed only when the segment changes), and
   |lat| in 1/8 m picks the colour from the class's zone table: asphalt, lane lines, kerb, sidewalk,
   or the surface beyond the sidewalk. */
#include "newmap.h"
/* The zone tables (zones.bin, tools/make_zones.c) are indexed by the signed lat. The two verges use 0xF0 (lat >= 0) and
   0xF1 (lat < 0). Road cells lie within about 15 m of their segment's centre line (gen_map.py build_vector), so no clamp is
   needed. A street in a building's shadow has its own tables: the palette has no spare entries, so each material borrows a
   darker existing one there (about 3/4 of the brightness). */
u8 nm_pal8[16] __attribute__((aligned(4)));   /* palette bases (nmzones.h) */
#ifndef HOST
/* The assembly forms 384-wide tile indices and uses one base address. */
_Static_assert(NM_NC == 48 && NM_OFF_GROUND_DATA - NM_OFF_GROUND_INDEX == 0x48000, "nmrun.s ground layout");
#endif
#include "nmzones.h"
__attribute__((section(".romcode"))) static void nm_zones_init(void) { EWRAM_BSS static u8 shadow[256]; nm_pal_build(nm_pal8, shadow); }
#ifdef HOST
#define NM_ROM_THUMB
#else
#define NM_ROM_THUMB __attribute__((section(".romcode"), THUMB_FN))
#endif
/* ---- the ground, row by row. On the GBA nm_ground (nmrun.s) draws all of it; the C below is its reference (the PC
   build). A pixel takes the colour of the 2 m cell under it; in a road piece's cells the colour comes from the piece's
   zone table at the pixel's lateral position. As the camera sees it, a road piece is linear in depth and column (v3.6):
       lat = latc + z * (lu + column * lx), lon = lonc + z * (mu + column * mx)      (latc, lonc: under the camera)
   so its numbers are worked out once a frame, and a row needs two products for lat and two for lon. The row below is the
   same line at another depth: its lat differs by (lat - latc) * (z1 - z) / z. */
typedef struct {
    u32 cu, cv; s32 du0, dv0, ddu, ddv;          /* map point under the camera (1 m = 1 << 20); its change per unit of depth: at column 0, per column */
    const u8 *ymax; int gy0, bottom;             /* the columns' limits (cols_); first row with ground, first row not to draw */
    u16 *fb; const s16 *rz;                      /* the page; row_z */
    u32 *gap;                                    /* gtog when it has bits set, else 0 (GBA only) */
} NmGround;
#ifdef HOST
typedef struct { const NmSeg *s; s32 latc, lat0, lon0, lat, lon, dlat, dlon; const u8 *zt; u8 sb[2]; } NmSegRun;
static struct { const NmGround *g; const u16 *row; int z, k; } nmr;          /* this row: depth, (z1 - z) / z in 1 / 2^20 */
static inline s32 nm_mul(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
/* set up a road piece for this row */
static void nm_seg_setup(NmSegRun *R, const NmSeg *s, int lanes)
{
    const NmGround *g = nmr.g;
    const int z = nmr.z, tx = s->tx, ty = s->ty, var = nm_segvar[s - nm_segs];
    const s32 dx = (s32)(g->cu - ((u32)s->mx << 16)), dy = (s32)(g->cv - ((u32)s->my << 16));
    const s32 lu = (nm_mul(g->du0, -ty) + nm_mul(g->dv0, tx)) >> 12, lx = (nm_mul(g->ddu, -ty) + nm_mul(g->ddv, tx)) >> 5;
    const s32 mu = (nm_mul(g->du0, tx) + nm_mul(g->dv0, ty)) >> 12, mx = (nm_mul(g->ddu, tx) + nm_mul(g->ddv, ty)) >> 5;
    const u8 *tabs = NM_ZONES + (var ? var : NM_N_ZVAR + 1 + s->cls) * 16;      /* a street in a building's shadow has its own */
    R->s = s;
    R->latc = (s32)(((s64)dx * -ty + (s64)dy * tx) >> 14);
    R->lat0 = R->latc + (nm_mul(z, lu) >> 2);
    R->dlat = nm_mul(z, lx) >> 9;
    R->lon0 = (s32)((u32)(((s64)dx * tx + (s64)dy * ty) >> 14) + ((u32)s->s0 << 16) + (u32)(nm_mul(z, mu) >> 2));
    R->dlon = nm_mul(z, mx) >> 10;                                              /* per pixel, half a column */
    R->zt = tabs + ((const u32 *)tabs)[lanes];
    R->sb[0] = nm_pal8[s->side1 & 7]; R->sb[1] = nm_pal8[s->side0 & 7];         /* [0]: lat >= 0, [1]: lat < 0 (side0) */
}
/* the row below's lat minus this row's */
static inline s32 nm_seg_below(const NmSegRun *R) { return nm_mul((R->lat - R->latc) >> 14, nmr.k) >> 6; }
static inline __attribute__((always_inline)) u32 nm_seg_px(const NmSegRun *R, int z, int x)
{
    if (z < 0xF0) return z & 127;
    if (z < 0xF2) return R->sb[z - 0xF0];
    if (z >= 0xF6) {                                        /* beside a lane divider (near pair rows): .Lfringe */
        s32 d = nm_seg_below(R);
        int k = z - 0xF6, sh = k & 1;
        if (d < 0) d = -d;
        if (d < ((k | 1) << 16)) return nm_pal8[13 + sh * 2];
        z = 0xF3 + sh * 2;
    }
    return nm_pal8[z - 0xF2 + 8 + (((R->lon0 + nm_mul(R->dlon, 2 * x)) >> 21) & 4)];   /* 8 m on, 8 m off */
}
/* the cell code at map point (u, v) and, for a segment cell, its segment */
static inline __attribute__((always_inline)) int nm_cell_uv(u32 u, u32 v, const NmSeg **sp)
{
    int c = nm_cell(u >> 16, v >> 16);
    if (c < NM_JUNCTION) *sp = nm_seg_of(c);
    return c;
}
/* the palette base stored with a background or junction cell (water off the map) */
static inline u32 nm_bg(u32 u, u32 v) { int p = nm_cell_pal(u >> 16, v >> 16); return p < 0 ? nm_pal8[1] : (u32)p; }
/* pixels p..e-1 of the row nmr describes; pair: near rows, one sample a column for this row and the one below */
static void nm_run(NmSegRun *R, u16 *p, u16 *e, u32 u, u32 v, u32 su, u32 sv, u32 pp, int pair, int lanes)
{
    u32 cu = ~u, cv = v, cb = 0, cb1 = 0;
    int mode = 0;                                       /* 0: background colour cb, 1: segment */
    const int sh = lanes >= 2 ? 15 : 17;
    for (; p < e; p++, u += su, v += sv, R->lat += R->dlat) {
        const int x = (int)(p - nmr.row);
        if (((u ^ cu) | (v ^ cv)) >= (1u << 21)) {
            cu = u; cv = v;
            const NmSeg *s = 0;
            int c = nm_cell_uv(u, v, &s);
            if (c >= NM_JUNCTION) { mode = 0; cb = nm_bg(u, v) * 0x0101; }
            else {
                mode = 1;
                if (s != R->s) nm_seg_setup(R, s, lanes);
                R->lat = R->lat0 + x * R->dlat;
            }
        }
        cb1 = 0x10000;                                  /* none: the row below copies this one */
        if (mode) {
            int zone = R->zt[R->lat >> sh];
            cb = nm_seg_px(R, zone, x) * 0x0101;
            if (zone >= 128 && zone < 240) {            /* an edge: both pixels (.Ldet1), and in pair rows the row below (.Ldetail) */
                int q = R->dlat >> 2, c0 = R->zt[(R->lat - q) >> sh], c1 = R->zt[(R->lat + q) >> sh];
                if (c0 >= 0xF0) c0 = zone;
                if (c1 >= 0xF0) c1 = zone;
                c0 &= 127; c1 &= 127;
                cb = c0 | c1 << 8;
                if (pair) {
                    s32 l1 = R->lat + nm_seg_below(R);
                    int d0 = R->zt[(l1 - q) >> 15], d1 = R->zt[(l1 + q) >> 15];
                    if (d0 >= 0xF0) d0 = c0;
                    if (d1 >= 0xF0) d1 = c1;
                    cb1 = (d0 & 127) | (d1 & 127) << 8;
                }
            }
        }
        p[0] = (u16)(cb + pp);
        if (pair) p[SCR_W] = (u16)(cb1 < 0x10000 ? cb1 : cb);
    }
}
#else
void nm_ground(const NmGround *g);                      /* nmrun.s */
_Static_assert(sizeof(NmGround) == 48 && offsetof(NmGround, ymax) == 24 && offsetof(NmGround, fb) == 36 && !FOG_CHECKER && sizeof(NmSeg) == 16 &&
               offsetof(NmSeg, cls) == 11 && offsetof(NmSeg, side0) == 12 && offsetof(NmSeg, s0) == 14 &&
               offsetof(struct WallCols, link) == 248 && sizeof gtog[0] == 16 && SCR_W == 120 && SCR_H == 160, "nmrun.s nm_ground");
#endif
/* z: past FRINGE_Z the zone tables carry the lane line fringe (nmzones.h NZ_FRW): nearer, lines never break up */
#define FRINGE_Z 192
#else
/* off-grid ground, columns x..x1-1 of one row */
static void gen_span(u16 *row, int x, int x1, int gu, int gv, int su, int sv, int fe, int fo, int lanes)
{
    gen_lanes = lanes;
    u32 pe = (u32)fe * 0x0101, po = (u32)fo * 0x0101;
    u32 pp = (x & 1) ? po | (pe << 16) : pe | (po << 16);
    gen_run(row + x, row + x1, (u32)(gu << 3) + GRID_U0, (u32)(gv << 3) + GRID_U0, (u32)su << 3, (u32)sv << 3, pp);
}
/* off-grid ground, n column pairs into rows y and y+1 (one sample per column, both rows) */
static void gen_span2(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp0, u32 pp1, int lanes)
{
    gen_lanes = lanes;
    gen_run2((u16 *)dst, (u16 *)dst + 2 * n, (u32)(gu << 3) + GRID_U0, (u32)(gv << 3) + GRID_U0, (u32)su << 3, (u32)sv << 3, pp0, pp1);
}
/* any ground texel (16.16 texels), for the odd single pixels */
static __attribute__((noinline)) ROM_THUMB int ground_base(int gu, int gv, int lanes)
{
    if ((unsigned)(gu >> 16) < GRID_TX && (unsigned)(gv >> 16) < GRID_TX) return grid_px(gu, gv, tile_pal, lot_base);
    return gen_slow((u32)(gu << 3) + GRID_U0, (u32)(gv << 3) + GRID_U0, lanes);
}
#endif
#ifndef NEWMAP
/* Tight span loops, kept out of draw_ground so every variable stays in a register:
   n column pairs of on-grid ground, one texture sample per column. */
#ifdef HOST
static __attribute__((noinline)) void grid_span(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp)
{
    const u8 *tp = tile_pal; const u8 *lb = lot_base;
    u32 *end = dst + n;
    do {
        int b0 = grid_px(gu, gv, tp, lb); gu += su; gv += sv;
        int b1 = grid_px(gu, gv, tp, lb); gu += su; gv += sv;
        *dst++ = ((u32)b0 | ((u32)b1 << 16)) * 0x0101u + pp;
    } while (dst < end);
}
/* the same into two rows at once (near ground: one sample shared by rows y and y+1) */
static __attribute__((noinline)) void grid_span2(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp0, u32 pp1)
{
    const u8 *tp = tile_pal; const u8 *lb = lot_base;
    u32 *end = dst + n;
    do {
        int b0 = grid_px(gu, gv, tp, lb); gu += su; gv += sv;
        int b1 = grid_px(gu, gv, tp, lb); gu += su; gv += sv;
        u32 bb = ((u32)b0 | ((u32)b1 << 16)) * 0x0101u;
        dst[SCR_W / 2] = bb + pp1;
        *dst++ = bb + pp0;
    } while (dst < end);
}
#else
void grid_span(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp);              /* vfill.s */
void grid_span2(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp0, u32 pp1);
#endif
#endif

#ifndef NEWMAP
/* index of the single set bit of x (de Bruijn) */
static inline int ctz32(u32 x)
{
    static const u8 tab[32] = { 0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
                                31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9 };
    return tab[(x * 0x077CB531u) >> 27];
}
#endif
#if defined(HILLS) && !defined(NEWMAP)
static HILL_FN void hill_gaps(int gu0, int gv0, int du0, int dv0, int ddu, int ddv)   /* ground seen between two walls of a column */
{
    for (int i = 0; i < ngap; i++) {
        int x = gap_x[i];
        for (int y = gap_a[i]; y <= gap_b[i]; y++) {
            int z = y >= ytop ? row_z[y] : 4095;
            int gu = gu0 + ((z * (du0 + ddu * x)) >> 3), gv = gv0 + ((z * (dv0 + ddv * x)) >> 3);
            int base = ground_base(gu, gv, z < 640);
            FB[y * SCR_W + x] = (u16)((base + fogpair[z >> 5][x & 1][y & 1]) * 0x0101);
        }
    }
}
#endif
#ifndef NEWMAP
__attribute__((noinline, section(".romcode"))) static void lots_init(void)
{
    for (int i = 0; i < LOTW * LOTW; i++) {
        lot_base[i] = (u8)(8 + g_world.lotmat[i] * 8);
        tile_pal[128 * 128 + (i / LOTW) * 32 + i % LOTW] = lot_base[i];
    }
}
#endif
#ifdef NEWMAP
int ground_bottom = SCR_H;
int backdrop_valid;                                  /* quarters of the standing picture kept in ol_buf: 4 = all of it */
#if !defined(HOST) && !defined(HILL_RENDERONLY) && !GROUND_LIGHTS
#define CACHE_CITY
/* A stationary camera can reuse the exact city pixels AND wall depth buffers.
   Wait for a repeat before spending a copy on it. Any camera or HUD coverage
   change makes the previous backdrop ineligible. */
static int reuse_city, save_city;
__attribute__((section(".romcode"))) static void check_city(void)
{
    EWRAM_BSS static Camera last;
    static int bottom, seen;
    extern int door_on;
    void hull_lost(void);
    int same = seen && !door_on && !(loose_on & 63) && C->x == last.x && C->y == last.y && C->c == last.c &&
               C->s == last.s && C->h == last.h && C->gh == last.gh &&
               bottom == ground_bottom;
    reuse_city = same && backdrop_valid >= 4;
    save_city = same && backdrop_valid < 4;
    if (save_city) { loose_lost(); hull_lost(); }                                                 /* (loose.inc: the same buffer) */
    if (!same) {
        backdrop_valid = 0;
        seen = 1; last = *C; bottom = ground_bottom;
    }
}
static __attribute__((noinline, section(".romcode"))) void copy_city(const void *src, void *dst, unsigned off, unsigned end)
{
    /* Short bursts let VBlank and the audio mixer run between transfers. */
#pragma clang loop unroll(disable)
    for (; off < end; off += 2400) {
        *(volatile u32 *)0x040000D4 = (u32)src + off;
        *(volatile u32 *)0x040000D8 = (u32)dst + off;
        *(volatile u32 *)0x040000DC = 0x84000000u | 600;
        __asm__ volatile("nop\n nop" ::: "memory");
    }
}
#endif
/* new map: floor-cast row by row into every pixel not covered by a wall. A column can show ground in several row ranges
   (below its nearest wall, above a guard rail lower than the eye, between two walls), so the ground columns of each row are
   a bit mask, flipped where a range starts or stops. */
#ifdef HOST
/* Rows from gy0 down. Near rows (z < 448) go in pairs that share their samples. A column that is ground in only one row of
   a pair is drawn in both, then the wall's pixel is put back (keep). */
static void nm_ground(const NmGround *g)
{
    u32 m[4] = { 0, 0, 0, 0 };                             /* this row's ground columns: bit x & 31 of word x >> 5 */
    u16 keep[SCR_W * 2];
    nmr.g = g;
    for (int y = g->gy0; y < g->bottom; ) {
        const int z = g->rz[y], pair = z < 448 && y + 1 < SCR_H, lanes = !pair ? z < 640 : z < FRINGE_Z ? 2 : 3;
        const u32 su = (u32)nm_mul(z, g->ddu), sv = (u32)nm_mul(z, g->ddv), u0 = g->cu + (u32)nm_mul(z, g->du0), v0 = g->cv + (u32)nm_mul(z, g->dv0);
        const u32 pp = pair ? 0 : (u32)fogpair[z >> 5][0][0] * 0x0101u;
        u16 *row = g->fb + y * SCR_W;
        NmSegRun R; R.s = 0;
        for (int k = 0; k < 4; k++) m[k] ^= gtog[y][k];
        u32 n[4] = { m[0], m[1], m[2], m[3] };             /* the row below's */
        nmr.row = row; nmr.z = z;
        if (pair) {
            nmr.k = (g->rz[y + 1] - z) * (int)(0xFFFFFFFFu / (u32)z >> 12);
            for (int k = 0; k < 4; k++) n[k] ^= gtog[y + 1][k];
        }
        #define ON(q, x) (((q)[(x) >> 5] >> ((x) & 31)) & 1)
        for (int x = 0; x < SCR_W; ) {
            if (!(ON(m, x) | ON(n, x))) { x++; continue; }
            int e = x;
            while (e < SCR_W && (ON(m, e) | ON(n, e))) e++;
            for (int c = x; c < e; c++) { keep[c] = row[c]; if (pair) keep[SCR_W + c] = row[SCR_W + c]; }
            nm_run(&R, row + x, row + e, u0 + su * (u32)x, v0 + sv * (u32)x, su, sv, pp, pair, lanes);
            for (int c = x; c < e; c++) { if (!ON(m, c)) row[c] = keep[c]; if (pair && !ON(n, c)) row[SCR_W + c] = keep[SCR_W + c]; }
            x = e;
        }
        #undef ON
        for (int k = 0; k < 4; k++) m[k] = n[k];
        y += pair ? 2 : 1;
    }
}
#endif
#if !defined(HOST) && defined(SCENE_ASM)
/* Cars close by hide a third of the street, in a crowded chase nearly half (v3.9). tools/cover_blocks.py has two solid
   blocks for each of their near pictures; where one will be drawn, nm_ground leaves the street out. The same sums as
   sprites.s .Lextent, with a little to spare. Only blocks no wall or rail stands in front of, over flat ground. */
#define COVERS 10
struct NmCover { u32 n; struct { u32 y0, y1, m[4]; } b[COVERS]; };      /* rows y0 to y1 - 1, columns as bits */
EWRAM_BSS struct NmCover nm_cover;
#ifndef HOST
EWRAM_BSS static const u8 *dent_cover;               /* the blocks of your battered car's picture (dent_solid) */
#endif
extern const u8 cover_data[];
extern u32 upx_m[512]; extern u32 div_recip[];
EWRAM_BSS static const Sprite *cover_spr;
#define COVER_SPR(s) (cover_spr = (s))
_Static_assert(CAR_SET_FRAMES == 100 && sizeof(nm_cover.b[0]) == 24, "tools/cover_blocks.py, nmrun.s nm_gr_event");
#ifndef COVER_MIN
#define COVER_MIN 160                                                   /* pairs of pixels that make up for the trouble */
#endif
extern const u32 *cols_clear(const u32 *col, const u32 *end, u32 front);      /* nmrun.s: the first column with something in front */
FAST_CODE(3) __attribute__((noinline, THUMB_FN)) static void street_cover(void)
{
    int n = 0;
    const int eye = C->h - href;
    for (const u32 *k = skey_ + 2; k <= scn.last && n < COVERS; k++) {
        const u32 key = *k;
        if (key >= 320 << 8) break;
        const Sprite *s = &cover_spr[key & 255];
        const unsigned id = s->frame & 0x7fff;
        if (id >= CAR_NSETS * CAR_SET_FRAMES) continue;
        const unsigned set = (id * 5243u) >> 19, pose = id - set * CAR_SET_FRAMES;
        if (pose >= 66) continue;
        const SprFrame *f = &spr_frames[id];
        const int iz = recip_z[key >> 8];
        const int size = (int)(f->upx * (u32)iz) >> 6;                  /* screen pixels a source pixel, 1 / 2^18 */
        const int mirror = s->frame >> 15;
        const int left = 2 * (0x3C00 + ((iz * s->across) >> 9)) + ((size * (mirror ? -(f->ox + f->w) : f->ox)) >> 10);
        const int top = 0x5000 + ((iz * (eye - s->h)) >> 8) + ((size * f->oy) >> 10);
        const u32 front = ((u32)(iz + 1) << 9) - 1;
        const u8 *b = s->mods & SPR_DENT ? dent_cover : cover_data + (set * 66 + pose) * 8;
        const int lean = s->mods & SPR_LEANS ? size * 8 : 0;       /* a leaning one: less at the edges, by as much as they may move */
        for (int q = 0; q < 2 && n < COVERS; q++, b += 4) {
            int y0 = (top + ((size * b[2] + lean) >> 10) + 170) >> 8, y1 = (top + ((size * b[3] - lean) >> 10) + 84) >> 8;
            if (y0 < ytop) y0 = ytop;
            if (y1 > SCR_H) y1 = SCR_H;
            if (y1 - y0 < 6) continue;
            const int x0 = mirror ? f->w - b[1] : b[0], x1 = mirror ? f->w - b[0] : b[1];
            int c = (left + ((size * x0 + lean) >> 10) + 170 + 256) >> 9, e = (left + ((size * x1 - lean) >> 10) + 84) >> 9;
            if (c < 0) c = 0;
            if (e > SCR_W) e = SCR_W;
            if ((e - c) * (y1 - y0) < COVER_MIN) continue;
            while (c < e && (col_wiz[c] > front || (col_wiz[c] & 256))) c++;
            if (c >= e) continue;
            e = cols_clear(col_wiz + c, col_wiz + e, front) - col_wiz;
            if ((e - c) * (y1 - y0) < COVER_MIN) continue;
            u32 *to = &nm_cover.b[n++].y0;
            *to++ = (u32)y0; *to++ = (u32)y1;
            for (int w = 4; w; w--, c -= 32, e -= 32) {
                u32 m = 0;
                if (c < 32 && e > 0) {
                    m = c > 0 ? ~0u << c : ~0u;
                    if (e < 32) m &= (1u << e) - 1;
                }
                *to++ = m;
            }
        }
    }
    nm_cover.n = (u32)n;
}
#else
#define COVER_SPR(s) ((void)0)
#endif
static __attribute__((noinline)) NM_ROM_THUMB void draw_ground(void)
{
    const int c = C->c, s = C->s, gy0 = ytop;                  /* gy0: first row with ground */
    const int kst = col_k[1] - col_k[0];
    u32 *gap = 0;
#ifndef HOST
    if (gap_on) { gap = gtog[0]; gap_on = 0; }                /* nm_ground clears it */
#else
    for (int x = 0; x < SCR_W; x++) {
        int ym = col_ymax[x]-1, gf = col_gfl[x];
        if (gf > SCR_H) gf = SCR_H;
        if (gf < gy0) gf = gy0;
        if (ym < gy0) { if (gf < SCR_H) GTOG(gf, x); }        /* only below the nearest wall */
        else if (ym >= gf - 1) GTOG(gy0, x);                  /* every row from gy0 */
        else { GTOG(gy0, x); GTOG(ym + 1, x); if (gf < SCR_H) GTOG(gf, x); }   /* above a low wall, and below it */
    }
#endif
    /* units 16.16 per unit of depth: at column 0, and per column */
    const NmGround g = { (u32)C->x << 16, (u32)C->y << 16, (c << 2) + ((s * col_k[0]) >> 14), (s << 2) - ((c * col_k[0]) >> 14), (s * kst) >> 14, -((c * kst) >> 14),
                         col_ymax, gy0, ground_bottom, FB, row_z, gap };
#if !defined(HOST) && defined(SCENE_ASM)
    nm_cover.n = 0;
#ifndef NO_COVER
    if (!hills_frame && !save_city) street_cover();            /* (save_city keeps the streets without the cars) */
#endif
#endif
    nm_ground(&g);
}
#else
/* flat ground, floor-cast row by row into every pixel that is not covered by a wall */
static void draw_ground(void)
{
#ifdef HILLS
    const int c = C->c, s = C->s, camh = C->h - href, gy0 = ytop;   /* gy0: first row with ground */
#else
    const int c = C->c, s = C->s, camh = C->h, gy0 = HORIZON + 1;
#endif
#ifndef NEWMAP
    if (!lot_base[0]) lots_init();                           /* the lots never change: build once */
#endif
    const int gu0 = C->x << 13, gv0 = C->y << 13;            /* texel 16.16 */
    const int du0 = (c << 2) + ((s * col_k[0]) >> 14), dv0 = (s << 2) - ((c * col_k[0]) >> 14);   /* units 16.16 per z */
    const int kst = col_k[1] - col_k[0];
    const int ddu = (s * kst) >> 14, ddv = -((c * kst) >> 14);
    /* first ground row per column; columns with ground above a short wall get patched below */
    static u8 gs[SCR_W];
    int npatch = 0; EWRAM_BSS static u8 patch[SCR_W];   /* rarely used: EWRAM */
    for (int x = 0; x < SCR_W; x++) {
        int ym = col_ymax[x]-1, gf = col_gfl[x];
        if (ym < gy0) gs[x] = (u8)(gf > SCR_H ? SCR_H : gf);
        else if (ym >= gf - 1) gs[x] = (u8)gy0;
        else { gs[x] = (u8)gf; patch[npatch++] = (u8)x; }
    }
    int gsmax = 0;
    static u8 gmx[SCR_W / 2], gmn[SCR_W / 2];      /* per column pair: rows where ground starts in both / either */
    /* Column pairs that show ground, as bit masks (pairs 0..31 in word 0, 32..59 in word 1) kept per row:
       mA: ground starts in either column (gmn <= y), mF: in both (gmx <= y). Bits are added as the rows
       pass each pair's first ground row, so a row only visits the pairs that show ground. */
    EWRAM_BSS static u32 addA[SCR_H + 1][2], addF[SCR_H + 1][2];
    for (int y = gy0; y <= SCR_H; y++) addA[y][0] = addA[y][1] = addF[y][0] = addF[y][1] = 0;
    for (int i = 0; i < SCR_W / 2; i++) {
        int a = gs[2 * i], b = gs[2 * i + 1];
        gmx[i] = (u8)(a > b ? a : b); gmn[i] = (u8)(a < b ? a : b);
        if (gmx[i] > gsmax) gsmax = gmx[i];
        addA[gmn[i]][i >> 5] |= 1u << (i & 31); addF[gmx[i]][i >> 5] |= 1u << (i & 31);
    }
    u32 mA0 = 0, mA1 = 0, mF0 = 0, mF1 = 0;
    #define MASK_ROW(yy) do { mA0 |= addA[yy][0]; mA1 |= addA[yy][1]; mF0 |= addF[yy][0]; mF1 |= addF[yy][1]; } while (0)
    for (int y = gy0; y < SCR_H; y++) {
        MASK_ROW(y);
#ifdef HILLS
        const int z = row_z[y];                       /* hill_prep */
#else
        int z = (camh * row_k[y]) >> 16;
        if (z > 4095) z = 4095;
#endif
        int gu = gu0 + ((z * du0) >> 3), gv = gv0 + ((z * dv0) >> 3);
        const int su = (z * ddu) >> 3, sv = (z * ddv) >> 3;
        const int fe = fogpair[z >> 5][0][y & 1], fo = fogpair[z >> 5][1][y & 1];
        const int lanes = z < 640;
        u16 *row = FB + y * SCR_W;
        /* is this whole row on the street grid? (it is a straight line in texel space) */
        const unsigned lim = GRID_TX;
        const int gue = gu + su * (SCR_W - 1), gve = gv + sv * (SCR_W - 1);
#ifdef NEWMAP
        const int ingrid = 0; (void)lim; (void)gue; (void)gve;
#else
        const int ingrid = (unsigned)(gu >> 16) < lim && (unsigned)(gv >> 16) < lim && (unsigned)(gue >> 16) < lim && (unsigned)(gve >> 16) < lim;
#endif
        #define PAIR_BASE(b) do { if (ingrid) { int tx_ = gu >> 16, ty_ = gv >> 16; b = tile_pal[((ty_ & 127) << 7) | (tx_ & 127)]; \
            if (b >= 0xFE) b = lot_base[(ty_ >> 7) * LOTW + (tx_ >> 7)] + (b & 1); } else b = ground_base(gu, gv, lanes); } while (0)
        if (z < 256 && y + 1 < SCR_H) {        /* near rows: one sample per column, shared by two rows */
            const int y1 = y + 1;
            const int fe1 = fogpair[z >> 5][0][y1 & 1], fo1 = fogpair[z >> 5][1][y1 & 1];
            const u32 pp0 = (u32)(fe * 0x0101) | ((u32)(fo * 0x0101) << 16), pp1 = (u32)(fe1 * 0x0101) | ((u32)(fo1 * 0x0101) << 16);
            u32 *r0 = (u32 *)row;
            const int gur = gu, gvr = gv;
            const u32 f0 = mF0, f1 = mF1;              /* ground in both rows of the pair (row y) */
            MASK_ROW(y1);                              /* either row (row y + 1) */
            if (y >= gsmax) {                          /* below every wall: the whole row pair is ground */
                if (ingrid) grid_span2(r0, SCR_W / 2, gur, gvr, su, sv, pp0, pp1);
                else gen_span2(r0, SCR_W / 2, gur, gvr, su, sv, pp0, pp1, lanes);
                y++;
                continue;
            }
            u32 w1x = f1;                              /* word 1, less any run carried over from word 0 */
            for (int wd = 0; wd < 2; wd++) {           /* runs of pairs that are ground in both rows */
                u32 w = wd ? w1x : f0;
                while (w) {
                    u32 lb = w & -w, t = w | (lb - 1), nb = (t + 1) & ~t;
                    int i = (wd << 5) + ctz32(lb), j = nb ? (wd << 5) + ctz32(nb) : (wd << 5) + 32;
                    if (!wd && !nb && (w1x & 1)) {     /* the run goes on past pair 31: one span */
                        u32 t1 = w1x, nb1 = (t1 + 1) & ~t1;
                        j = nb1 ? 32 + ctz32(nb1) : 64;
                        w1x &= ~(nb1 - 1);
                    }
                    if (ingrid) grid_span2(r0 + i, j - i, gur + su * 2 * i, gvr + sv * 2 * i, su, sv, pp0, pp1);
                    else gen_span2(r0 + i, j - i, gur + su * 2 * i, gvr + sv * 2 * i, su, sv, pp0, pp1, lanes);
                    w &= ~(nb - lb);
                }
            }
            for (int wd = 0; wd < 2; wd++) {           /* pairs that are ground in only some of their four pixels */
                u32 w = wd ? (mA1 & ~f1) : (mA0 & ~f0);
                while (w) {
                    u32 lb = w & -w; w &= w - 1;
                    int i = (wd << 5) + ctz32(lb);
                    gu = gur + su * 2 * i; gv = gvr + sv * 2 * i;
                    int b0, b1;
                    PAIR_BASE(b0); gu += su; gv += sv;
                    PAIR_BASE(b1);
                    u32 bb = (u32)b0 * 0x0101u | ((u32)b1 * 0x0101u << 16), p0 = bb + pp0, p1 = bb + pp1;
                    int x = i * 2, ga = gs[x], gb = gs[x + 1];
                    u16 *q0 = row + x, *q1 = q0 + SCR_W;
                    if (y >= ga) q0[0] = (u16)p0;
                    if (y >= gb) q0[1] = (u16)(p0 >> 16);
                    if (y1 >= ga) q1[0] = (u16)p1;
                    if (y1 >= gb) q1[1] = (u16)(p1 >> 16);
                }
            }
            y++;
            continue;
        }
        if (z < 256) {                         /* near rows: one sample per two columns */
            const int su2 = su * 2, sv2 = sv * 2;
            const u32 pp = (u32)(fe * 0x0101) | ((u32)(fo * 0x0101) << 16);
            u32 *rw = (u32 *)row;
            for (int i = 0; i < SCR_W / 2; i++, gu += su2, gv += sv2) {
                if (y < gmn[i]) continue;
                int base; PAIR_BASE(base);
                u32 p = (u32)base * 0x01010101u + pp;
                if (y >= gmx[i]) { rw[i] = p; continue; }
                if (y >= gs[2 * i]) row[2 * i] = (u16)p; else row[2 * i + 1] = (u16)(p >> 16);
            }
        } else {
            if (ingrid) {
                const u16 pe = (u16)(fe * 0x0101), po = (u16)(fo * 0x0101);
                const u32 pp = (u32)pe | ((u32)po << 16);
                u32 *rw = (u32 *)row;
                if (y >= gsmax) { grid_span(rw, SCR_W / 2, gu, gv, su, sv, pp); continue; }   /* below every wall */
                for (int wd = 0; wd < 2; wd++) {
                    u32 w = wd ? mF1 : mF0;
                    while (w) {                        /* runs of pairs that are all ground */
                        u32 lb = w & -w, t = w | (lb - 1), nb = (t + 1) & ~t;
                        int i = (wd << 5) + ctz32(lb), j = nb ? (wd << 5) + ctz32(nb) : (wd << 5) + 32;
                        grid_span(rw + i, j - i, gu + su * 2 * i, gv + sv * 2 * i, su, sv, pp);
                        w &= ~(nb - lb);
                    }
                    w = wd ? (mA1 & ~mF1) : (mA0 & ~mF0);
                    while (w) {                        /* only one column of the pair shows ground */
                        u32 lb = w & -w; w &= w - 1;
                        int i = (wd << 5) + ctz32(lb);
                        int x = y >= gs[2 * i] ? 2 * i : 2 * i + 1;
                        int b = grid_px(gu + su * x, gv + sv * x, tile_pal, lot_base);
                        row[x] = (u16)(b * 0x0101 + ((x & 1) ? po : pe));
                    }
                }
            } else {
                if (y >= gsmax) gen_span(row, 0, SCR_W, gu, gv, su, sv, fe, fo, lanes);   /* below every wall */
                else for (int wd = 0; wd < 2; wd++) {
                    u32 w = wd ? mF1 : mF0;
                    while (w) {                        /* runs of pairs that are all ground */
                        u32 lb = w & -w, t = w | (lb - 1), nb = (t + 1) & ~t;
                        int i = (wd << 5) + ctz32(lb), j = nb ? (wd << 5) + ctz32(nb) : (wd << 5) + 32;
                        gen_span(row, 2 * i, 2 * j, gu + su * 2 * i, gv + sv * 2 * i, su, sv, fe, fo, lanes);
                        w &= ~(nb - lb);
                    }
                    w = wd ? (mA1 & ~mF1) : (mA0 & ~mF0);
                    while (w) {                        /* only one column of the pair shows ground */
                        u32 lb = w & -w; w &= w - 1;
                        int i = (wd << 5) + ctz32(lb);
                        int x = y >= gs[2 * i] ? 2 * i : 2 * i + 1;
                        gen_span(row, x, x + 1, gu + su * x, gv + sv * x, su, sv, fe, fo, lanes);
                    }
                }
            }
        }
    }
#ifdef HILLS
    if (ngap) hill_gaps(gu0, gv0, du0, dv0, ddu, ddv);
#endif
    for (int i = 0; i < npatch; i++) {           /* ground seen above a wall lower than the eye */
        int x = patch[i];
        for (int y = gy0; y < col_ymax[x]; y++) {
#ifdef HILLS
            const int z = row_z[y];
#else
            int z = (camh * row_k[y]) >> 16; if (z > 4095) z = 4095;
#endif
            int gu = gu0 + ((z * (du0 + ddu * x)) >> 3), gv = gv0 + ((z * (dv0 + ddv * x)) >> 3);
            int base = ground_base(gu, gv, z < 640);
            FB[y * SCR_W + x] = (u16)((base + fogpair[z >> 5][x & 1][y & 1]) * 0x0101);
        }
    }
}

#endif
#ifdef HILLS
#define SKY_B (ytop - 1)                             /* the sky ends where the ground starts */
#else
#define SKY_B HORIZON
#endif
#ifndef HOST
/* Rows of untouched sky at the top of each column of each video page.
   Framebuffer HUD and cached backdrops invalidate the whole page. */
EWRAM_BSS static u8 clear_sky[2][SCR_W];
u8 *sky_rows;
int sky_heading[2];
static inline __attribute__((always_inline)) int sky_page(void) { return (unsigned)FB != 0x06000000; }
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void sky_damage(int first, int end, int top)   /* rare: ROM */
{
    if (top <= HORIZON)
        for (int c = first; c < end; c++)
            if (sky_rows[c] > top) sky_rows[c] = top;
}
#endif
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void draw_sky(void)
{
    int heading = iatan2(C->s, C->c) >> 2;
#ifndef HOST
    extern void sky_columns(u16 *, const u8 *, const u16 *, int, int, u8 *);
    int pg = sky_page();
    sky_rows = clear_sky[pg];
    /* Bit 10 invalidates this page. Otherwise the upper halfword
       maps the current bearing back to the previous panorama column. */
    int old = sky_heading[pg];
    int change = old ? ((old - 1 - heading) & 1023) << 16 : 1024;
    sky_heading[pg] = heading+1;
    sky_columns(FB, col_ymax, col_ang, heading | change, SKY_B, sky_rows);
#else
    for (int x = 0; x < SCR_W; x++) {
        int end = col_ymax[x]-1;
        if (end < 0) continue;
        if (end > SKY_B) end = SKY_B;
        const u32 *sky = sky_panorama + ((heading + col_ang[x]) & 1023) * 41;
        u16 *dst = FB + x;
        for (int y = 0; y <= end; y++, dst += SCR_W) {
            *dst = (u16)(sky[y >> 1] >> ((y & 1) * 16));
        }
    }
#endif
}

/* -------------------------------------------------------------- sprites */
typedef struct { s16 idx; s16 pad; s32 z; s32 x; } SprEnt;
u32 skey_[66];                                     /* depth sort keys (IWRAM: hot) after two zeros */
#define skey (skey_ + 1)

/* Sprites are stored at full horizontal resolution (240 px). Each logical column
   covers two physical pixels, which are merged into one halfword write. */
#ifdef HOST
unsigned char spr_pack[1 << 25] __attribute__((aligned(4)));   /* build/sprpack.bin, loaded by host_main */
#else
extern const unsigned char spr_pack[];                         /* src/sprpack.s */
#endif
/* One decoded sprite, shared between the street renderer and garage.
   Only cosmetic changes invalidate the cache. Run lengths and offsets are
   verified against the exact packed columns by tools/make_mods.py. */
#ifdef HOST
u8 mod_data[4 << 20] __attribute__((aligned(4)));
#else
extern const u8 mod_data[];
#endif
/* A packed picture (v3.17: nibbles; tools/zip_pack.py writes them, its head describes them): u16 pixels, u16 first row of
   its table, then the columns (offset | top << 16 | end << 24, as draw code reads them) and the pixels. car_open writes
   the columns out and notes where the pixels start; car_unpack_to unpacks from there until dst reaches stop, or a little
   further. src: the next nibbles, bits: those read already, above a 1. col: the column dst is in. */
typedef struct { u8 *dst; const u8 *src; u32 bits; const u8 *rows; const u32 *col; u8 *pixels; } CarStream;
#define ZIP_ROW 48                                  /* bytes a colour: 14 codes of one nibble, 2 unused, 31 of two; the last: the code follows in full */
#define ZIP_COPY 103                                /* codes 1..103 are copies, the others a pixel */
#ifdef HOST
static unsigned car_nibble(CarStream *s)
{
    if (s->bits == 1) { s->bits = 0x10000 | s->src[0] | s->src[1] << 8; s->src += 2; }
    unsigned n = s->bits & 15;
    s->bits >>= 4;
    return n;
}
static unsigned car_slot_of(CarStream *s) { unsigned n = car_nibble(s); return n < 14 ? n : 16 * (n - 13) + car_nibble(s); }
static unsigned car_byte(CarStream *s) { unsigned n = car_nibble(s); return n | car_nibble(s) << 4; }
/* columns: a token is 1 to 3 column bytes (their number in its top byte), its row goes by the last one */
static void car_columns(CarStream *s, u32 *d, const u32 *tokens, int w)
{
    unsigned last = 0x88, rel = 0; int t = 0, e = 0;
    while (w > 0) {
        u32 tok = tokens[last * 48 + car_slot_of(s)];
        if (!tok) tok = car_byte(s) | 1 << 24;
        for (int n = tok >> 24; n; n--, tok >>= 8, w--) {
            last = tok & 255;
            if (last < 0xF0) { t += (int)(last >> 4) - 8; e += (int)(last & 15) - 8; }
            else { t = car_byte(s); e = car_byte(s); }
            *d++ = (u32)(rel | t << 16) | (u32)e << 24;
            if (e > t) rel += e - t;
        }
    }
}
static void car_unpack_to(CarStream *cs, const u8 *stop)
{
    if (!cs->bits) { while (cs->dst < stop) *cs->dst++ = *cs->src++; return; }      /* (the assembly: whole words) */
    u8 *dst = cs->dst; const u32 *col = cs->col; const u8 *end = 0; int left = 0;
    while (dst < stop) {
        const u8 *row = cs->rows + ZIP_ROW * (dst > cs->pixels ? dst[-1] : 0);
        unsigned k = row[car_slot_of(cs)];
        if (k == 224) k = car_byte(cs);
        if (k - 1 >= ZIP_COPY) { *dst++ = k; continue; }
        while (dst >= end) {                        /* left: how far back the pixel beside this one is */
            const u32 c = *col++, b = col[-2]; const int top = c >> 16 & 255, n = (int)(c >> 24) - top;
            left = (int)(c & 0xffff) - (int)(b & 0xffff) - top + (int)(b >> 16 & 255);
            end = cs->pixels + (c & 0xffff) + (n > 0 ? n : 0);
        }
        int from = left, n = 2, last = 23;
        if (--k >= 80) { k -= 80; from = 1; last = 22; }
        else if (k >= 56) { k -= 56; n = 3; from = 1 + car_byte(cs); }
        else if (k >= 40) { k -= 40; from--; last = 15; }
        else if (k >= 24) { k -= 24; from++; last = 15; }
        if ((int)k == last) k += car_byte(cs);
        for (n += k; n; n--, dst++) *dst = dst[-from];
    }
    cs->dst = dst; cs->col = col > cs->col ? col - 1 : col;
}
#else
extern void car_columns(CarStream *s, u32 *d, const u32 *tokens, int w);      /* wallcol.s */
extern void car_unpack_to(CarStream *cs, const u8 *stop);
#endif
__attribute__((noinline, section(".romcode"))) static void car_open(CarStream *s, u32 *col, const u8 *src, int w)
{
    const u32 *tables = (const u32 *)spr_pack + SPR_RECORDS;
    s->src = src + 4; s->bits = 1;
    s->rows = spr_pack + tables[0] + (src[2] | src[3] << 8) * ZIP_ROW;
    s->col = col; s->dst = s->pixels = (u8 *)(col + w);
    car_columns(s, col, (const u32 *)(spr_pack + tables[1]), w);
    if (src[2] + src[3] == 510) {                   /* its pixels are not packed (police cars), and start at a whole word */
        s->src = spr_pack + ((s->src - spr_pack + 3) & ~3); s->bits = 0;
    }
}

/* Unpacked near cars (v2.34). The arena is a ring: a new view goes after the last one, past views drawn in the
   last frames (v2.36), and drops whatever it lands on. Golf keeps its overhead picture in the same memory
   (golf.c) and calls car_cache_clear when it is done. */
#define CAR_ROM __attribute__((noinline, section(".romcode")))
#define CAR_SLOTS 24                                /* 32 or 40 only make the searches longer */
#define CAR_ARENA (240 * 192)
#define CAR_JOB 0x80000000u                         /* slot key flag: still being unpacked */
EWRAM_BSS u8 car_arena[CAR_ARENA] __attribute__((aligned(4)));
/* s, full: a packed view without paint is only unpacked as far as its last column on the screen (v3.7); the rest
   follows if it ever shows. need: how far that was when it was last drawn, in pixels. */
EWRAM_BSS static struct { u32 key; u16 at, end; u32 used; CarStream s; u8 *full; int need, brake; } car_slot[CAR_SLOTS];
EWRAM_BSS static u16 car_head;
EWRAM_BSS static u32 car_tick;                      /* frames, for car_slot.used */
/* One view at a time is unpacked ahead, a piece a frame and in spare time (car_view, car_unpack) */
EWRAM_BSS static struct { u32 key; int slot, id; unsigned mods; CarStream s; u8 *pixels, *end, *full; } car_job;
#include "dent.inc"
CAR_ROM static int loose_ready(u32 key, int now);
DENT_ARM static int loose_hole(int part);
EWRAM_BSS static u32 dent_shown;                    /* the key of the bent picture on the screen (0: undamaged) */
CAR_ROM void car_cache_clear(void)
{
    for (int i = 0; i < CAR_SLOTS; i++) car_slot[i].key = 0;
    car_head = 0;
    car_job.key = 0;
    dent_job.key = 0; dent_shown = 0;                                           /* (dent_made: looked up before it is used) */
}
EWRAM_BSS static u8 car_hint[128];                  /* where each view was last found: saves most of the search (v2.42) */
CAR_ROM static int car_find(u32 key)
{
    u8 *hint = &car_hint[(key >> 8) & 127];
    int i = *hint;
    if (car_slot[i].key != key) {
        for (i = 0; car_slot[i].key != key; ) if (++i == CAR_SLOTS) return -1;
        *hint = i;
    }
    car_slot[i].used = car_tick;
    return i;
}
CAR_ROM static int car_alloc(u32 key, unsigned need)
{
    unsigned at;
    /* (your battered car's picture stays in any case: making it anew takes a whole frame) */
    /* v3.3: no room beside the views of the last 3 frames? Then beside those of 2, of 1: a truck close by used to push
       out the very view it was showing, and unpacked it again every frame */
    for (int recent = 3; recent >= 0; recent--) {                    /* (0: anything but your battered car's picture, and those of cars that are falling over) */
        int wrapped = 0;
        at = car_head;
        for (int i = 0; i < CAR_SLOTS; i++) {
            if (at + need > CAR_ARENA) { if (wrapped++) break; at = 0; i = 0; }
            const u32 ago = car_tick - car_slot[i].used;
            if (car_slot[i].key && (ago < (u32)recent || ((car_slot[i].key == dent_shown || car_slot[i].key <= 8) && ago < 8)) && car_slot[i].at < at + need && car_slot[i].end > at) { at = car_slot[i].end; i = -1; }
        }
        if (at + need <= CAR_ARENA) break;
    }
    if (at + need > CAR_ARENA) at = 0;
    /* what lay there is gone; then a free slot if there is any, else the one longest unused */
    int slot = 0; u32 best = ~0u;
    for (int i = 0; i < CAR_SLOTS; i++) {
        if (car_slot[i].at < at + need && car_slot[i].end > at) car_slot[i].key = 0;
        const u32 used = car_slot[i].key ? car_slot[i].used + 1 : 0;
        if (used < best) { best = used; slot = i; }
    }
    car_slot[slot].key = key; car_slot[slot].at = at; car_slot[slot].end = car_head = at + need; car_slot[slot].used = car_tick;
    car_slot[slot].s.dst = car_slot[slot].full = 0;
    car_slot[slot].brake = 0;
    return slot;
}
/* Lamps (v3.16): a lit lamp is the lamp of the picture itself in brighter colours, so it has the shape and the place it
   has on that car. tools/borough.py lists the lamps of each view, and draws tail lamps in three shades of their own.
   CAR_LIT (after dark: head and tail lamps) is part of a slot's key, as paint is; the brake lights are switched on and
   off in the unpacked view. */
#define CAR_LIT 64
#define CAR_DENT 128
#define CAR_LOOK(mods) (((mods) & 63) | ((mods) >> 5 & CAR_LIT))      /* Sprite.mods -> paint, wheels, lit */
_Static_assert(SPR_LIT >> 5 == CAR_LIT, "CAR_LOOK");
#ifdef HOST
u8 hull_data[1 << 20] __attribute__((aligned(4)));
#else
extern const u8 hull_data[];
#endif
#define HULL_BURNT (hull_data + 4 * CAR_NSETS)
extern const u8 lamp_off[3], lamp_run[3], lamp_brake[3];       /* game.c (a table here would take IWRAM) */
CAR_ROM static void car_lamps_set(const u32 *cols0, u8 *pixels, int id, const u8 *from, const u8 *to, int head)
{
    const u8 *tab = mod_data + *(const u32 *)(mod_data + CAR_NSETS * (CAR_SET_FRAMES * 4 + 120) + 11 * 256);
    const u8 *p = tab + ((const u32 *)tab)[id / CAR_SET_FRAMES] + ((const u16 *)(tab + CAR_NSETS * 4))[id];
    for (int kind; (kind = p[0]); ) {
        const int top = p[2];
        const u32 *cols = cols0 + p[1];
        int n = p[3];
        for (p += 4; n; n--, p++, cols++) {
            int m = *p & 15;
            u8 *d = pixels + (int)(*cols & 0xffff) + top + (*p >> 4) - (int)(*cols >> 16 & 255);
            if (kind == 1) do { const int c = *d; *d++ = c == from[0] ? to[0] : c == from[1] ? to[1] : c == from[2] ? to[2] : c; } while (--m);
            else if (head) do *d++ = 254; while (--m);
        }
    }
}
/* garage paint and wheels (mods != 0): src to pixels, may be the same place */
CAR_ROM static void car_tune(u8 *pixels, const u8 *src, int id, unsigned mods)
{
    const u8 *ramps = mod_data + CAR_NSETS*CAR_SET_FRAMES*4;
    /* tools/pack_masks.py: a pixel's material (bare, paint, hub, rim) is guessed from its colour and the material
       above it; the view's codes say where the guess is wrong */
    const u8 *guess = ramps + 11*256 + id / CAR_SET_FRAMES * 120 - 104;
    const u16 *view = (const u16 *)(mod_data + ((const u32 *)mod_data)[id]);
    const u8 *code = (const u8 *)(view + 1), *end = code + view[0];
    const int paint = mods & 15, wheels = (mods >> 4) & 3;
    const u8 *lut[4] = {0, paint ? ramps + (paint-1)*256 : 0, wheels ? ramps + 4*256 : 0, wheels ? ramps + (7+wheels)*256 : 0};
    if (paint == 15) for (int m = 0; m < 4; m++) lut[m] = HULL_BURNT;            /* a wreck: all of it */
    /* [material above << 8 | colour]: the pixel to write | its material << 8. Kept while the car and its paint stay. */
    EWRAM_BSS static u16 step[1024], step_key;
    const u16 key = (u16)((id / CAR_SET_FRAMES + 1) << 6 | (mods & 63));
    if (step_key != key) {
        step_key = key;
        for (unsigned m = 0; m < 4; m++) {
            step[m << 8] = (u16)(m << 8);
            for (unsigned c = 104; c < 224; c++) {
                unsigned now = (unsigned)guess[c] >> 2*m & 3;
                step[m << 8 | c] = (u16)(now << 8 | (lut[now] ? lut[now][c] : c));
            }
        }
    }
    u8 *dst = pixels;
    unsigned v = 0;
    while (code < end) {
        unsigned c = *code++, n = c & 63;
        for (; n; n--) { v = step[(v & 0x300) | *src++]; *dst++ = (u8)v; }
        if (c < 192) {
            unsigned px = *src++, now = ((unsigned)guess[px] >> (v >> 8) * 2 & 3) ^ (1 + (c >> 6));
            v = now << 8;
            *dst++ = lut[now] ? lut[now][px] : px;
        }
    }
}
static inline unsigned car_need(int id, u32 offset, const u8 *src)
{   /* bytes in the arena: a packed view's column table and pixels (their count comes first in the stream), of
       another view at most its whole box of pixels */
    unsigned n = (offset >> 31) ? (src[0] | (src[1] << 8)) + 4 * spr_frames[id].w : spr_frames[id].w * spr_frames[id].h;
    return (n + 3) & ~3;
}
CAR_ROM int car_unpack(int n);
/* the view under way can be drawn from now on; what is missing of it (car_start: like) is unpacked if it shows */
CAR_ROM static void car_job_done(void)
{
    car_slot[car_job.slot].key = car_job.key;
    if (!car_job.mods) { car_slot[car_job.slot].s = car_job.s; car_slot[car_job.slot].full = car_job.full; }
    car_job.key = 0;
}
CAR_ROM static void fine_shown(int id);
/* The player in another outfit (v3.0): Sprite.mods bits 8..10 are 1..7 for outfit_lut[0..6]. The view is copied into
   the arena once with its colours changed: the rows its columns store, one column after the other. */
EWRAM_BSS static u16 wear_next;                     /* the player's next step, prepared while waiting (fine_ahead) */
EWRAM_BSS static u8 wear_lut[256], wear_set;
CAR_ROM static const u32 *wear_pixels(int id, unsigned outfit, const u8 **pix)
{
    const u32 *cent = (const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    const u32 offset = *cent++;
    const u8 *src = spr_pack + (offset & 0x7fffffff);
    const int w = spr_frames[id].w;
    const unsigned key = ((id + 1) << 8) | outfit;
    int slot = car_find(key);
    if (slot < 0) {
        if (wear_set != outfit) {
            wear_set = outfit;
            for (int c = 0; c < 256; c++) wear_lut[c] = c >= 104 && c < 224 ? outfit_lut[outfit - 1][c - 104] : c;
        }
        unsigned n = 0;
        if (offset >> 31) n = src[0] | src[1] << 8;
        else for (int x = 0; x < w; x++) { int top = cent[x] >> 16 & 255, end = cent[x] >> 24; if (end > top) n += end - top; }
        slot = car_alloc(key, (n + 4 * w + 3) & ~3);
        u32 *col = (u32 *)(car_arena + car_slot[slot].at);
        u8 *d = (u8 *)(col + w);
        if (offset >> 31) {
            CarStream s;
            car_open(&s, col, src, w);
            car_unpack_to(&s, d + n);
            for (u8 *e = d + n; d < e; d++) *d = wear_lut[*d];
        } else {
            unsigned rel = 0;
            for (int x = 0; x < w; x++) {
                const u32 c = cent[x];
                int m = (int)(c >> 24) - (int)(c >> 16 & 255);
                *col++ = (c & 0xffff0000u) | rel;
                if (m <= 0) continue;
                const u8 *p = src + (c & 0xffff);
                rel += m;
                do *d++ = wear_lut[*p++]; while (--m);
            }
        }
    }
    /* the next step of the walk: 37 pictures a view, 41 in the finer set (4 of them with a gun) */
    int i = id - PED_PLAYER, per = 37, k;
    if (id >= PED_BOHDAN && id < PED_MARTA) i = (id - PED_BOHDAN) % (2 * PED_BLOCK) - PED_BLOCK;      /* his faster runs (game.c) */
    else if (i < 0 || i >= PED_DOWN) { i = id - (SPR_NFRAMES - 1 + (spr_frames[PED_PLAYER].off & 0xffff)); per = 41; }
    k = i % per;
    if (per == 37 && id < PED_MARTA && id >= PED_BOHDAN && k < PED_IDLE + PED_CYCLE) i = -1;       /* (his legs with a gun up) */
    if (i >= 0 && i < 9 * per && k >= PED_IDLE && k < PED_IDLE + 2 * PED_CYCLE)
        wear_next = (u16)(id + (((k - PED_IDLE) & (PED_CYCLE - 1)) == PED_CYCLE - 1 ? 1 - PED_CYCLE : 1));
    const u8 *at = car_arena + car_slot[slot].at;
    *pix = at + 4 * w;
    return (const u32 *)at;
}
/* A car's open door and whoever gets in or out (v3.18, game.c getin_*), drawn over the car's ordinary picture as one more picture: SPR_KIT.
   tools/pack_doors.py has the parts. They are put together column by column in ol_buf, half of it in front of you and half for what comes
   next; the standing picture of the city (check_city) keeps out of there meanwhile. */
#include "doors.h"
#define SPR_KIT (SPR_RECORDS - 1)
#define KIT_W 88
#define KIT_H 90
#define KIT_X 80
#define KIT_Y 64
#ifdef HOST
u8 door_data[1 << 18] __attribute__((aligned(4)));
#else
extern const u8 door_data[];
#endif
extern u16 ol_buf[];
typedef struct { u32 col[KIT_W]; u8 pix[KIT_W][KIT_H]; } Kit;
#define KITS ((Kit *)ol_buf)
EWRAM_BSS static u8 kit_top[KIT_W], kit_end[KIT_W];
EWRAM_BSS int door_on;                                      /* 0 nothing, 1 or 2: that one shows */
/* one part: dx, dy from the car's pivot; in: only over what is there already; lut: the colour of a pixel (colour - 103, 128: paint) */
CAR_ROM static void door_part(Kit *k, const u8 *p, int dx, int dy, int in, const u8 *lut)
{
    const int w = *p++, h = *p++, x0 = *(const s8 *)p++ + dx + KIT_X, y0 = *(const s8 *)p++ + dy + KIT_Y;
    u8 *d = &k->pix[x0][y0], *const last = &k->pix[KIT_W][0];
    if (x0 < 0 || y0 < 0 || y0 + h > KIT_H || x0 + w > KIT_W) return;
    for (int left = h, x = x0;;) {
        int skip = p[0], n = p[1];
        p += 2;
        if (!n && !skip) return;
        while (skip >= left) { skip -= left; d += left + KIT_H - h; left = h; x++; }
        d += skip; left -= skip;
        while (n) {
            int m = n < left ? n : left;
            n -= m; left -= m;
            if (d + m > last) return;
            const int y = y0 + h - left - m;
            if (!in) { if (y < kit_top[x]) kit_top[x] = (u8)y; if (y + m > kit_end[x]) kit_end[x] = (u8)(y + m); }
            if (in) do { const u8 v = lut[*p++]; if (*d) *d = v; d++; } while (--m);
            else do *d++ = lut[*p++]; while (--m);
            if (!left) { d += KIT_H - h; left = h; x++; }
        }
    }
}
/* What is to be seen next. step 0..2, one a frame: 0 the place for it, the seat and who sits there; 1 the door; 2 the others, and the columns' ends */
CAR_ROM void door_compose(int step, int car, unsigned mods, int door, int in, int out1, int out2)
{
    Kit *k = &KITS[door_on == 1];
    u8 *const lut = (u8 *)&KITS[2];                  /* behind the two of them: the stack is short */
    const u32 *at = (const u32 *)door_data;
    const u8 *own = door_data + at[car];
    const u16 *part = (const u16 *)own;
    const s8 *place = (const s8 *)own + 8;           /* stand x, y, sit x, y */
    if (!step) for (int x = 0; x < KIT_W; x++) { kit_top[x] = 255; kit_end[x] = 0; }
    if (!step) for (u32 *q = (u32 *)k->pix, *end = (u32 *)k->pix[KIT_W]; q < end; q += 4) q[0] = q[1] = q[2] = q[3] = 0;
    const int paint = mods & 15;
    const u8 *ramp = mod_data + CAR_NSETS * CAR_SET_FRAMES * 4 + (paint - 1) * 256;
    for (int i = 0; i < 128; i++) { const int c = i + 103 < 224 ? i + 103 : 223; lut[i] = (u8)c; lut[i + 128] = paint ? ramp[c] : (u8)c; }
    if (!step && door) door_part(k, own + part[0], 0, 0, 0, lut);
    if (step == 1 && door) { door_part(k, own + part[door], 0, 0, 0, lut); return; }
    for (int j = 0; j < 2; j++) {
        const int who = step ? j ? out2 : out1 : j ? -1 : in;
        if (who < 0) continue;
        const int pose = who < DOOR_DRIVER - DOOR_NIKO ? who : 100 + (who - (DOOR_DRIVER - DOOR_NIKO)) % DRIVER_POSES;
        const int sits = pose == NIKO_LOWER || pose == NIKO_SIT || pose == 100 + DRIVER_DRIVE || pose == 100 + DRIVER_DRAGGED;
        const unsigned outfit = pose < 100 ? mods >> 8 & 7 : 0;
        for (int i = 1; i < 121; i++) lut[i] = outfit ? outfit_lut[outfit - 1][i - 1] : (u8)(i + 103);
        door_part(k, door_data + at[DOOR_NIKO + who], place[sits ? 2 : 0], place[sits ? 3 : 1], !step, lut);
    }
    if (step == 2) for (int x = 0; x < KIT_W; x++) {       /* a column's rows cover both neighbours', as tools/make_pack.py */
        int a = kit_top[x], b = kit_end[x];
        if (x) { if (kit_top[x - 1] < a) a = kit_top[x - 1]; if (kit_end[x - 1] > b) b = kit_end[x - 1]; }
        if (x < KIT_W - 1) { if (kit_top[x + 1] < a) a = kit_top[x + 1]; if (kit_end[x + 1] > b) b = kit_end[x + 1]; }
        k->col[x] = a < b ? (u32)(x * KIT_H + a) | (u32)a << 16 | (u32)b << 24 : 255 << 16;
    }
}
CAR_ROM const u32 *car_pixels(int id, unsigned mods, const u8 **pix, int last);
#ifndef CAR_LAG
#define CAR_LAG 2                                   /* -1: always at once (tests) */
#endif
extern int car_room;
/* Your car's picture, bent (v3.22). A view takes as long as half a frame, so it is made in pieces (dent_work: a share of every frame, and time spent
   waiting) while the one before it stays on the screen, as with the other cars' views (car_view). Its tail lamps are marked in the picture it is made
   from, and where they end up is listed behind it: braking only changes those pixels. */
#define DENT_LAMPS 240                              /* pixels listed at most: column << 8 | row, and the shade << 24 */
#define DENT_BIT(mirror) ((u32)(mirror) << 30)
extern const u8 lamp_mark[3];                       /* game.c, too */
#define DENT_KEY(id, look, mirror) ((u32)((id) + 1) << 8 | (look) | CAR_DENT | DENT_BIT(mirror) | (u32)(dent_look & 255) << 22)
#define DENT_ID(key) ((int)((key) >> 8 & 0x3fff) - 1)
#define DENT_SIZE(key) (DENT_ID(key) / CAR_SET_FRAMES * 2 + (DENT_ID(key) % CAR_SET_FRAMES >= 33))      /* the same car at the same distance */
_Static_assert(CAR_NSETS * CAR_SET_FRAMES < 0x3fff && CAR_SLOTS < 255, "DENT_KEY");
CAR_ROM static int dent_steps(u32 a, u32 b)          /* how many headings apart */
{
    int p = DENT_ID(a) % CAR_SET_FRAMES % 33, q = DENT_ID(b) % CAR_SET_FRAMES % 33;
    if (a >> 30 & 1) p = 64 - p;
    if (b >> 30 & 1) q = 64 - q;
    const int d = (p - q) & 63;
    return d > 32 ? 64 - d : d;
}
/* what is left to do when the picture itself is done, some columns at a time: the lamps, then (from q = 0 on) the solid blocks */
EWRAM_BSS static struct { int step, x, x1, t, e, q, x0, y0, y1; } dent_end;
enum { DENT_DRAW, DENT_MARK, DENT_LAMP, DENT_BLOCK };
/* the tail lamps of the view just made: marked in it, near where they were: the box they are all in */
DENT_ARM static void dent_lamp_box(int id)
{
    const u8 *tab = mod_data + *(const u32 *)(mod_data + CAR_NSETS * (CAR_SET_FRAMES * 4 + 120) + 11 * 256);
    const u8 *p = tab + ((const u32 *)tab)[id / CAR_SET_FRAMES] + ((const u16 *)(tab + CAR_NSETS * 4))[id];
    const int w = spr_frames[id].w, h = spr_frames[id].h, far = dent_reach(id / CAR_SET_FRAMES), more = id % CAR_SET_FRAMES < 33 ? far : far * 3 / 4 + 1;
    u32 n = 0; int x0 = 255, x1 = 0, t = 255, e = 0;
    for (; p[0]; p += 4 + p[3]) {                                                /* the box they are all in */
        if (p[0] != 1) continue;
        if (p[1] < x0) x0 = p[1];
        if (p[1] + p[3] > x1) x1 = p[1] + p[3];
        if (p[2] < t) t = p[2];
        for (const u8 *q = p + 4, *last = q + p[3]; q < last; q++) { const int b = p[2] + (*q >> 4) + (*q & 15); if (b > e) e = b; }
    }
    x0 -= more; x1 += more; t -= more; e += more;
    if (x0 < 0) x0 = 0;
    if (x1 > w) x1 = w;
    (void)h; dent_end.x = x0; dent_end.x1 = x1; dent_end.t = t; dent_end.e = e; dent_end.step = DENT_LAMP;
}
DENT_ARM static int dent_lamps(int id, int cols, const u32 *col, u8 *out, u32 *list, const u8 *to)
{
    const int h = spr_frames[id].h, t = dent_end.t, e = dent_end.e; int x = dent_end.x, x1 = dent_end.x1; u32 n = list[0];
    if (x1 - x > cols) x1 = x + cols;
    u8 *row = out + x * h;
    int gone = 0, mid = 0;                                                       /* broken lamps: bit 0 those left of the middle, bit 1 right */
    if (dent_broke.lamps) {
        int hl, hw, hh; dent_size(id / CAR_SET_FRAMES, &hl, &hw, &hh);
        mid = dent_spot(-hl, 0, hh / 2).px >> 4; gone = dent_broke.lamps;
        if (dent_spot(-hl, hw, hh / 2).px >> 4 > mid) gone = (gone >> 1 | gone << 1) & 3;
    }
    for (; x < x1; x++, row += h) {
        const int off = gone >> (x > mid) & 1;
        int a = col[x] >> 16 & 255, b = col[x] >> 24;
        if (a < t) a = t;
        if (b > e) b = e;
        if (a >= b) continue;
        const u8 *const d = row + a, *const last = row + b;
        const u32 *q = (const u32 *)((unsigned long)d & ~3ul);
        int teeth = off ? "\3\2\1\0\1\2\1\0"[x & 7] : 99;                      /* broken: glass is left along the top edge only */
        do {                                                                     /* a car's colours are from 103 on: nothing else in it? */
            while ((const u8 *)(q + 3) < last) { const u32 v0 = q[0], v1 = q[1], v2 = q[2]; if ((~(v0 | v0 << 1) | ~(v1 | v1 << 1) | ~(v2 | v2 << 1)) & 0x80808080) break; q += 3; }
            const u32 v = *q++;
            if (((v | v << 1) & 0x80808080) != 0x80808080)
                for (u8 *f = (u8 *)q, *c = f - 4; c < f; c++) { const unsigned m = *c; if (m - 1 < 3 && c >= d && c < last) { if (off) { *c = teeth > 0 ? lamp_off[m - 1] : 119; teeth--; continue; } *c = to[m - 1]; if (n < DENT_LAMPS) list[++n] = (u32)(c - out) | (m - 1) << 24; } }
        } while ((const u8 *)q < last);
    }
    list[0] = n; dent_end.x = x;
    if (x < dent_end.x1) return 1;
#ifdef HOST
    for (int x = 0; x < spr_frames[id].w; x++) for (int y = col[x] >> 16 & 255; y < (int)(col[x] >> 24); y++) if (out[x * h + y] - 1u < 3) { extern void abort(void); fprintf(stderr, "a lamp was missed: picture %d, %d %d\n", id, x, y); abort(); }
#endif
    dent_end.step = DENT_BLOCK; dent_end.q = 0; dent_end.x = -1;
    return 0;
}
/* The solid blocks of a bent view (street_cover): those of the straight picture (tools/cover_blocks.py), cut down to what is still solid. 8 bytes behind the list. */
#ifndef HOST
extern const u8 cover_data[];
DENT_ARM static int dent_solid(int id, int cols, const u8 *out, u8 *to)
{
    const int h = spr_frames[id].h, set = id / CAR_SET_FRAMES; const u8 *b = cover_data + (set * 66 + id - set * CAR_SET_FRAMES) * 8 + dent_end.q * 4;
    to += dent_end.q * 4;
    for (; dent_end.q < 2; dent_end.q++, b += 4, to += 4) {
        if (dent_end.x < 0) { dent_end.x = dent_end.x0 = b[0]; dent_end.x1 = b[1]; dent_end.y0 = b[2]; dent_end.y1 = b[3]; }
        int x = dent_end.x, x0 = dent_end.x0, x1 = dent_end.x1, y0 = dent_end.y0, y1 = dent_end.y1; const int mid = (b[2] + b[3]) >> 1, most = (b[3] - b[2]) >> 2;      /* a column that lost more than that at an end is cut off instead */
        for (; x < x1 && cols; x++, cols--) {
            const u8 *const col = out + x * h; int t = mid, e = mid;
            {   /* mostly all of it is */
                const u32 *p = (const u32 *)((unsigned long)(col + y0) & ~3ul), *const end = (const u32 *)((unsigned long)(col + y1 + 3) & ~3ul); u32 bad = 0;
                while (p + 3 <= end) { const u32 v0 = p[0], v1 = p[1], v2 = p[2]; bad |= ~(v0 | v0 << 1) | ~(v1 | v1 << 1) | ~(v2 | v2 << 1); p += 3; }
                while (p < end) { const u32 v = *p++; bad |= ~(v | v << 1); }
                if (!(bad & 0x80808080)) continue;
            }
            while (e < y1 && col[e]) e++;
            while (t > y0 && col[t - 1]) t--;
            if (t > b[2] + most || e < b[3] - most) { if (x - x0 > x1 - x - 1) x1 = x; else { x0 = x + 1; y0 = b[2]; y1 = b[3]; } continue; }
            y0 = t; y1 = e;
        }
        if (x < x1) { dent_end.x = x; dent_end.x0 = x0; dent_end.x1 = x1; dent_end.y0 = y0; dent_end.y1 = y1; return 1; }
        if (x1 <= x0) x0 = x1 = y0 = y1 = 0;
        to[0] = (u8)x0; to[1] = (u8)x1; to[2] = (u8)y0; to[3] = (u8)y1;
        dent_end.x = -1;
    }
    return 0;
}
#endif
CAR_ROM static u32 *dent_list(int id, int slot) { return (u32 *)(car_arena + car_slot[slot].at) + spr_frames[id].w + ((spr_frames[id].w * spr_frames[id].h + 31) >> 2); }
CAR_ROM static const u8 *lamp_cols(int state, int lit) { return state == 2 ? lamp_mark : state ? lamp_brake : lit ? lamp_run : lamp_off; }
CAR_ROM static void car_start(int id, unsigned mods, int like);
CAR_ROM static int car_ready(int id, unsigned mods);
#ifndef DENT_LATE
#define DENT_LATE 3
#endif
#ifndef DENT_MOST
#define DENT_MOST 2500
#endif
EWRAM_BSS static int car_used;                       /* what car_frame_begin took of this frame's room */
EWRAM_BSS static u32 dent_made;                       /* the key of the last one made, if it has not been shown yet */
#define DENT_COL 145                                /* a column, a column of the net, and the rest, in pixels unpacked (car_room, one_off) */
/* goes on with the view under way, about n pixels' worth of work (1 << 30: all of it). 0: nothing to do */
CAR_ROM int dent_work(int n)
{
    DentJob *j = &dent_job;
    if (dent_bend(1)) return 1;                                                  /* a knock first */
    if (!j->key) return 0;
    const u32 key = j->key; const int id = DENT_ID(key), look = key & 127, w = spr_frames[id].w, h = spr_frames[id].h, whole = n == 1 << 30;
    int from;
    if (j->slot >= 0 && (car_slot[j->slot].key != (key | CAR_JOB) || (from = car_find((u32)(id + 1) << 8 | look)) < 0 || car_arena + car_slot[from].at != j->from)) {
        if (car_slot[j->slot].key == (key | CAR_JOB)) car_slot[j->slot].key = 0;      /* its place was taken, or that of the picture it is made from: again */
        j->slot = -1;
    }
    if (j->slot < 0) {
        if (!whole && !car_ready(id, look)) {                                  /* the picture it is made from, in pieces too */
            if (!car_job.key) { car_start(id, look, -1); return 1; }
            car_unpack(n);
            return 1;
        }
        const u8 *pix; const u32 *cent = car_pixels(id, (unsigned)(look & 63) | (look & CAR_LIT ? SPR_LIT : 0) | SPR_MARK, &pix, 255);
        const int s = car_alloc(key | CAR_JOB, 4 * w + ((w * h + 31) & ~3) + 4 * (DENT_LAMPS + 3));
        from = car_find((u32)(id + 1) << 8 | look);                              /* (every car's pictures of these two sizes are packed) */
        if (from < 0) { car_slot[s].key = 0; j->key = 0; return 0; }            /* no room for both (never seen) */
        j->slot = s; j->from = car_arena + car_slot[from].at;
        u32 *col = (u32 *)(car_arena + car_slot[s].at);
        dent_begin(id, key >> 30 & 1, cent, pix, col, (u8 *)(col + w)); dent_end.step = DENT_DRAW;
        if (!whole) return 1;
    }
    car_slot[j->slot].used = car_tick;
    if (dent_end.step == DENT_DRAW) {
        if (dent_more(whole ? n : n / DENT_COL + 1)) return 1;
        dent_end.step = DENT_MARK; dent_end.q = 0;
        if (!whole) return 1;
    }
    if (dent_end.step == DENT_MARK) {
        while (dent_end.q < 64) { if (!dent_mark(dent_end.q++)) dent_end.q = 64; else if (!whole) return 1; }
        while (loose_hole(dent_end.q - 64)) if (!whole) return 1;
        dent_lamp_box(id); dent_list(id, j->slot)[0] = 0;
        if (!whole) return 1;
    }
    const int cols = whole ? n : n < 800 ? 40 : n >> 4;                              /* (quicker than drawing them) */
    if (dent_end.step == DENT_LAMP && dent_lamps(id, cols, j->col, j->out, dent_list(id, j->slot), lamp_cols(0, look & CAR_LIT))) return 1;
#ifndef HOST
    if (dent_solid(id, cols, j->out, (u8 *)(dent_list(id, j->slot) + DENT_LAMPS + 1))) return 1;
#endif
    car_slot[j->slot].key = key; car_slot[j->slot].brake = 0;
    j->key = 0; dent_made = key;
    return 1;
}
/* the picture just made is shown if it is nearer to what it should be than the one on the screen (the car may have turned on since) */
CAR_ROM static void dent_take(u32 want)
{
    const u32 k = dent_made;
    dent_made = 0;
    if (!k || ((k ^ want) & (255u << 22 | 127)) || DENT_SIZE(k) != DENT_SIZE(want) || car_find(k) < 0) return;
    if (!dent_shown || car_find(dent_shown) < 0 || DENT_SIZE(dent_shown) != DENT_SIZE(want) || ((dent_shown ^ want) & (255u << 22 | 127)) || dent_steps(k, want) <= dent_steps(dent_shown, want)) dent_shown = k;
}
/* which picture of your battered car to show: frame (a picture number | 0x8000 mirrored) is what it should be. Comes back with SPR_DENT in *mods if it is a bent one */
CAR_ROM int dent_view_now(int frame, u16 *mods)
{
    DentJob *j = &dent_job;
    if (dent_look && (frame & 0x3fff) < CAR_NSETS * CAR_SET_FRAMES) {             /* farther away the medium pictures are bent too: a wreck you walk away from stays one */
        const int far = (frame & 0x3fff) % CAR_SET_FRAMES - 66;
        if (far >= 0 && far < 34) frame += far % 17 * 2 + 33 - (far + 66);             /* (half as many headings there) */
    }
    const int id = frame & 0x3fff, look = CAR_LOOK(*mods);
    *mods &= (u16)~SPR_DENT;
    if (!dent_look || id >= CAR_NSETS * CAR_SET_FRAMES || id % CAR_SET_FRAMES >= 66) { dent_shown = 0; return frame; }      /* (too far away to see) */
    const u32 want = DENT_KEY(id, look, frame >> 15 & 1), was = dent_shown; EWRAM_BSS static int held;
    dent_take(want);
    const int same = dent_shown && DENT_ID(dent_shown) / CAR_SET_FRAMES == id / CAR_SET_FRAMES && car_find(dent_shown) >= 0;
    if (car_find(want) >= 0) dent_shown = want;
    else {
        if (j->key != want && !(j->key && !((j->key ^ want) & (255u << 22 | 127)) && DENT_SIZE(j->key) == DENT_SIZE(want) && dent_steps(j->key, want) <= (dent_shown ? 2 : 6))) {      /* one under way that will do is finished first */
            if (j->key && j->slot >= 0 && car_slot[j->slot].key == (j->key | CAR_JOB)) car_slot[j->slot].key = 0;
            j->key = want; j->slot = -1;
        }
        const int late = same ? dent_steps(dent_shown, want) : 0;
        if (CAR_LAG < 0 || (same && late > 10) || (!same && dent_shown)) {       /* another camera: at once */
            one_off += spr_frames[id].w * DENT_COL + 5000;
            if (j->key != want) { if (j->slot >= 0 && car_slot[j->slot].key == (j->key | CAR_JOB)) car_slot[j->slot].key = 0; j->key = want; j->slot = -1; }
            dent_shown = 0;                                                     /* (its place is free) */
            while (dent_work(1 << 30)) { }
            dent_shown = car_find(want) >= 0 ? want : 0;
        } else {
            int n = late < DENT_LATE ? 400 : DENT_MOST, room = car_room - car_used;      /* a share of every frame: the room it has, more if it lags behind */
            if (n < room / 2) n = room > 2 * DENT_MOST ? DENT_MOST : room / 2;      /* (the room is a guess) */
            one_off += n;
            dent_work(n); dent_take(want);
        }
    }
    /* what hangs from it turns with it: the next view waits for theirs, 3 frames at most */
    if ((loose_on & 63) && dent_shown && CAR_LAG >= 0 && !loose_ready(dent_shown, 0) && was && dent_shown != was && !((was ^ dent_shown) & (255u << 22 | 127)) && DENT_SIZE(was) == DENT_SIZE(dent_shown) && car_find(was) >= 0 && ++held < 4) dent_shown = was;
    else held = 0;
    if (!dent_shown) return frame;                                              /* the first knock: as it was, until the bent one is ready */
    { const int slot = car_find(dent_shown); if (slot < 0) return frame;
#ifndef HOST
        dent_cover = (const u8 *)(dent_list(DENT_ID(dent_shown), slot) + DENT_LAMPS + 1);
#endif
    }
    *mods |= SPR_DENT;
    return DENT_ID(dent_shown) | (int)(dent_shown >> 30 & 1) << 15 | (frame & 0x4000);
}
/* the picture dent_view_now chose */
CAR_ROM static const u32 *dent_pixels(int id, unsigned mods, const u8 **pix)
{
    const int slot = dent_shown && DENT_ID(dent_shown) == id ? car_find(dent_shown) : -1, brake = mods >> 12 & 1;
    if (slot < 0) return 0;
    const u32 *col = (const u32 *)(car_arena + car_slot[slot].at);
    u8 *out = (u8 *)(col + spr_frames[id].w);
    if (car_slot[slot].brake != brake) {
        const u8 *to = lamp_cols(brake, dent_shown & CAR_LIT); const u32 *list = dent_list(id, slot);
        for (u32 n = *list++; n; n--, list++) out[*list & 0xffffff] = to[*list >> 24];
        car_slot[slot].brake = brake;
    }
    *pix = out;
    return col;
}
#include "lean.inc"
#include "loose.inc"
#include "tumble.inc"
/* A sprite frame's columns, and its pixels in *pix, up to column last at least. Packed and tuned cars come from the arena. */
CAR_ROM const u32 *car_pixels(int id, unsigned mods, const u8 **pix, int last)
{
    /* (bits 8..10 only: a far car's half-size picture comes here with SPR_LIT or SPR_BRAKE, and was given the player's
       clothes for it: blue and white blobs, v3.16 to v3.16.1) */
    _Static_assert(!((SPR_LIT | SPR_BRAKE) & 7 << 8), "outfit bits");
    if (id == SPR_KIT) { const Kit *k = &KITS[door_on == 2]; *pix = k->pix[0]; return k->col; }
    if (id == SPR_PARTS) { const LooseBuf *b = &LOOSE->buf[loose_job.now]; *pix = b->pix; return b->col; }
    if (id >= CAR_NSETS * CAR_SET_FRAMES && (mods >> 8 & 7)) return wear_pixels(id, mods >> 8 & 7, pix);
    const u32 *cent = (const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    const u32 offset = *cent++;
    const u8 *src = spr_pack + (offset & 0x7fffffff);
    const int cols = (offset >> 31) ? 4 * spr_frames[id].w : 0;
    *pix = src;
    const int brake = mods & SPR_MARK ? 2 : mods >> 12 & 1;
    if (mods & SPR_DENT && id < CAR_NSETS * CAR_SET_FRAMES) { const u32 *bent = dent_pixels(id, mods, pix); if (bent) return bent; }
    _Static_assert(SPR_BRAKE == 1 << 12, "car_pixels");
    mods = CAR_LOOK(mods);
#ifdef HOST
    if (!mod_data[1]) mods = 0;
#endif
    if (id >= CAR_NSETS * CAR_SET_FRAMES) mods = 0;               /* people and wrecks (v2.40): packed, never tuned */
    if (!(offset >> 31)) mods &= 63;                              /* from far away the lamps are dots (car_lights) */
    if (!mods && !(offset >> 31)) return cent;
    unsigned key = ((id+1) << 8) | mods;
    if (id >= SPR_FINE_PEOPLE || (id >= PED_GREY && id < PED_WOMAN_B + PED_BLOCK)) fine_shown(id);
    if (car_job.key == key) {
        if (mods) {
            one_off += car_job.end - car_job.s.dst;
            while (car_job.key == key) car_unpack(32000);
        } else if (car_slot[car_job.slot].key == (key | CAR_JOB)) car_job_done();
        else car_job.key = 0;
    }
    int slot = car_find(key);
    if (slot < 0) {
        slot = car_alloc(key, car_need(id, offset, src));
        u8 *at = car_arena + car_slot[slot].at, *pixels = at + cols;
        if (cols) {
            car_open(&car_slot[slot].s, (u32 *)at, src, cols >> 2);
            car_slot[slot].full = pixels + (src[0] | (src[1] << 8));
            if (mods) {
                car_unpack_to(&car_slot[slot].s, car_slot[slot].full);
                one_off += src[0] | (src[1] << 8);
                src = pixels;
            }
        }
        if (mods & 63) car_tune(pixels, src, id, mods);
        if (mods & CAR_LIT) car_lamps_set((u32 *)at, pixels, id, lamp_off, lamp_run, 1);
    }
    const u8 *at = car_arena + car_slot[slot].at;
    *pix = at + cols;
    if (!cols) return cent;
    cent = (const u32 *)at;
    if (car_slot[slot].brake != brake && id < CAR_NSETS * CAR_SET_FRAMES) {
        CarStream *cs = &car_slot[slot].s;                         /* the rest of the packed view is worked out from its first part: all of it, then the lamps */
        if (car_slot[slot].full && cs->dst < car_slot[slot].full) { one_off += car_slot[slot].full - cs->dst; car_unpack_to(cs, car_slot[slot].full); }
        car_lamps_set(cent, (u8 *)at + cols, id, lamp_cols(car_slot[slot].brake, mods & CAR_LIT), lamp_cols(brake, mods & CAR_LIT), 0);
        car_slot[slot].brake = brake;
    }
    if (car_slot[slot].full) {
        int n = car_slot[slot].full - *pix;
        if (++last < (cols >> 2) - 1) {                            /* (one to spare) */
            const u32 c = cent[last]; const int rows = (int)(c >> 24) - (int)(c >> 16 & 255);
            n = (int)(c & 0xffff) + (rows > 0 ? rows : 0);
        }
        car_slot[slot].need = n;
        const u8 *stop = *pix + n;
        if (car_slot[slot].s.dst < stop) {
            one_off += stop - car_slot[slot].s.dst;
            car_unpack_to(&car_slot[slot].s, stop);
#ifdef HOST
            if (car_slot[slot].s.dst > car_slot[slot].full) { extern void abort(void); abort(); }   /* it lost its place */
#endif
        }
    }
    return cent;
}
#ifndef HOST
/* for sprites.s: the directory, and in the upper half the number of further bands. A leaning car comes as SPR_PARTS, which has a record of its own too */
CAR_ROM unsigned long long spr_columns(int id, unsigned mods, const u8 **pix, int last)
{
    if (!lean_on) return (u32)car_pixels(id, mods, pix, last);
    if (lean_on == 2) return (u32)hull_pixels(pix);
    const int more = lean_fill(car_pixels(lean_pic.id, lean_pic.mods, pix, 511));
    return (u32)lean_cols | (unsigned long long)(u32)more << 32;
}
#endif
/* start unpacking a view a piece at a time (car_unpack) */
CAR_ROM static void car_start(int id, unsigned mods, int like)      /* like: the slot of the view it follows, or -1: how much of it shows */
{
    u32 offset = *(const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    const u8 *src = spr_pack + (offset & 0x7fffffff);
    unsigned need = car_need(id, offset, src);
    car_job.key = ((id+1) << 8) | mods; car_job.id = id; car_job.mods = mods;
    car_job.slot = car_alloc(car_job.key | CAR_JOB, need);
    u8 *at = car_arena + car_slot[car_job.slot].at;
    if (offset >> 31) {
        const int w = spr_frames[id].w;
        car_open(&car_job.s, (u32 *)at, src, w);
        car_job.pixels = at + 4 * w;
        const int n = src[0] | (src[1] << 8);
        car_job.end = car_job.full = car_job.pixels + n;
        if (like >= 0 && !mods && car_slot[like].key && car_slot[like].full) {
            const int all = car_slot[like].full - (car_arena + car_slot[like].at) - 4 * spr_frames[(car_slot[like].key >> 8) - 1].w;
            if (car_slot[like].need < all - (all >> 3)) car_job.end = car_job.pixels + ((((u32)car_slot[like].need << 8) / (u32)all * n) >> 8);
        }
    } else {
        car_job.pixels = at; car_job.s.dst = car_job.end = car_job.full = at + need;
        car_job.s.src = src;
    }
}
_Static_assert(PED_WOMAN_B == PED_GREY + 22 * PED_BLOCK, "twelve people, near and far");
/* People beside the camera (v2.40): their finest pictures are packed. A walker shows a new one about every second
   frame, so the next step's is unpacked ahead, in time spent waiting for the screen. */
EWRAM_BSS static u16 fine_next[8];
EWRAM_BSS static u8 fine_n;                         /* people drawn from packed pictures in the last frame */
CAR_ROM static void fine_shown(int id)
{
    int i = id - SPR_FINE_PEOPLE;
    if (i < 0) i = (id - PED_GREY) % (2 * PED_BLOCK);      /* the normal size (tools/share_columns.py) */
    if ((i >= PED_DOWN && id < SPR_FINE_PEOPLE) || fine_n >= 8) return;
    int k = i % 37, step = k < PED_IDLE || k >= PED_IDLE + 2 * PED_CYCLE ? 0 : ((k - PED_IDLE) & (PED_CYCLE - 1)) == PED_CYCLE - 1 ? 1 - PED_CYCLE : 1;
    if (step) fine_next[fine_n++] = (u16)(id + step);
}
CAR_ROM int fine_ahead(void)
{
    if (wear_next) {
        const u8 *pix; const int id = wear_next;
        const int have = car_find((id + 1) << 8 | wear_set) >= 0;
        if (!have) wear_pixels(id, wear_set, &pix);
        wear_next = 0;
        if (!have) return 1;
    }
    for (int i = 0; i < fine_n; i++)
        if (car_find((fine_next[i] + 1u) << 8) < 0) { car_start(fine_next[i], 0, -1); return 1; }
    return 0;
}
CAR_ROM static int car_ready(int id, unsigned mods)
{
    u32 offset = *(const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    if (!(offset >> 31)) mods &= 63;
    return (!mods && !(offset >> 31)) || car_find(((id+1) << 8) | mods) >= 0;
}
/* a car frame's heading in 64ths of a turn (game.c car_frame) */
static inline int car_heading64(int frame)
{
    int i = (frame & 0x3fff) % CAR_SET_FRAMES;
    i = i < 33 ? i : i < 66 ? i - 33 : i < 83 ? (i - 66) * 2 : (i - 83) * 2;
    return frame & 0x8000 ? 64 - i : i;
}
/* The view of car i to draw now (v2.36). Unpacking a new one takes 30 to 130 scanlines, a missed refresh each time
   a car close by turned one step. So while the next view is unpacked over a few frames the car keeps the one it
   shows, if that is within CAR_LAG steps of 5.6 degrees; else (a camera cut, a spin) it is unpacked at once. */
#ifndef CAR_SHARE
#define CAR_SHARE 1
#endif
EWRAM_BSS u16 car_shown[64];                         /* scene.s asks car_view only when a car needs another one */
CAR_ROM int car_view(int i, int frame, unsigned mods)
{
    const int id = frame & 0x3fff, old = car_shown[i], oid = old & 0x3fff;
    mods = CAR_LOOK(mods);
    if (old != frame && id < CAR_NSETS * CAR_SET_FRAMES && !car_ready(id, mods) && oid / CAR_SET_FRAMES == id / CAR_SET_FRAMES) {
        int d = (car_heading64(old) - car_heading64(frame)) & 63;
        if (CAR_LAG >= 0 && (d <= CAR_LAG || d >= 64 - CAR_LAG) && car_ready(oid, mods)) {
            if (car_job.key && car_job.id >= CAR_NSETS * CAR_SET_FRAMES) {   /* a walker's next step can wait */
                if (car_slot[car_job.slot].key == (car_job.key | CAR_JOB)) car_slot[car_job.slot].key = 0;
                car_job.key = 0;
            }
            if (!car_job.key) car_start(id, mods, (old ^ frame) & 0x8000 ? -1 : car_find((oid + 1) << 8 | mods));
            return old;
        }
        /* It has turned too far to wait. The view under way, if that is near enough, takes only what is left of it. */
        if (CAR_LAG >= 0 && car_job.key && car_job.mods == mods && car_job.id / CAR_SET_FRAMES == id / CAR_SET_FRAMES)
            for (int m = 0; m <= 0x8000; m += 0x8000) {
                d = (car_heading64(car_job.id | m) - car_heading64(frame)) & 63;
                if (d <= CAR_LAG || d >= 64 - CAR_LAG) { frame = car_job.id | m; break; }
            }
    }
    car_shown[i] = (u16)frame;
    return frame;
}
u32 one_off;                                        /* work done for this picture that the next one will hardly need again, in pixels unpacked (gba_main.c plans without it) */
/* unpack about n more pixels of the view being prepared; 0: nothing to do */
CAR_ROM int car_unpack(int n)
{
    if (!car_job.key) return 0;
    if (car_slot[car_job.slot].key != (car_job.key | CAR_JOB)) { car_job.key = 0; return 0; }   /* its place was taken */
    car_slot[car_job.slot].used = car_tick;
    if (car_job.s.dst < car_job.end) {
        const u8 *stop = car_job.s.dst + n;
        if (stop > car_job.end) stop = car_job.end;
        car_unpack_to(&car_job.s, stop);
        if (car_job.s.dst < car_job.end) return 1;
        /* Only paint starts from the unpacked pixels. A view of which only a part was wanted must keep its place in the
           packed data: v3.7 lost it here, and unpacking the rest wrote rubbish past the view's end. */
        if (car_job.mods) { car_job.s.src = car_job.pixels; return 1; }
    }
    if (car_job.mods & 63) car_tune(car_job.pixels, car_job.s.src, car_job.id, car_job.mods);
    if (car_job.mods & CAR_LIT) car_lamps_set((u32 *)(car_arena + car_slot[car_job.slot].at), car_job.pixels, car_job.id, lamp_off, lamp_run, 1);
    car_job_done();
    return 1;
}
/* how many pixels car_frame_begin will unpack */
CAR_ROM int car_step(void)
{
    if (!car_job.key || car_job.id >= CAR_NSETS * CAR_SET_FRAMES) return 0;   /* people: only in waiting time */
    int n = (int)(car_job.end - car_job.pixels) >> (car_job.id == DENT_ID(dent_job.key) ? 3 : CAR_SHARE), left = (int)(car_job.end - car_job.s.dst);      /* trucks are up to 14,000 pixels: ready within 2 or 3 frames too */
    if (n < CAR_STEP) n = CAR_STEP;
    return n < left ? n : left;
}
int car_room = 1 << 20;                                 /* pixels this frame has time for (gba_main.c) */
CAR_ROM void car_frame_begin(void)
{
    car_tick++;
    car_used = 0;
    dent_bend(1);
    int n = car_step();
    if (n > car_room) n = car_room;
    if (n < 0) n = 0;
    if (!n && (!car_job.key || car_job.s.dst < car_job.end)) return;        /* (nothing left but the paint: do that) */
    one_off += n; car_used = n;
    car_unpack(n);
}

/* n / d for the sprite scale divisors (15 distinct f->upx values): an exact multiply by a cached
   reciprocal (Granlund-Montgomery: for n < 2^31 and 2^(l-1) < d <= 2^l, m = ceil(2^(31+l) / d) gives
   floor(n * m / 2^(31+l)) == floor(n / d) for every n). Reciprocals are built with shifts and subtracts. */
__attribute__((noinline, section(".romcode"))) static u32 upx_recip(u32 d, int *sh)   /* ROM: runs once per divisor */
{
    int l = 0; while ((1u << l) < d) l++;
    int e = 31 + l;                                    /* m = ceil(2^e / d) by long division */
    unsigned long long q = 0; u32 r = 0;
    for (int b = e; b >= 0; b--) { r = (r << 1) | (b == e); if (r >= d) { r -= d; q |= 1ull << b; } }
    if (r) q++;
    *sh = e;
    return (u32)q;
}
#ifndef HOST
EWRAM_BSS u32 upx_m[512];                             /* sprites.s: 2^37 / d rounded up, enough for n < 2^28 and 32 < d <= 512 */
#else
typedef struct { u32 m; u32 sh; } UpxRecip;
static UpxRecip upx_rc[512];                          /* by divisor (every f->upx is below 512); m == 0: not built yet */
static inline u32 upx_div(u32 n, u32 d)
{
    while (d >= 512) { n >>= 1; d >>= 1; }             /* only the half sizes: exact doubles, so the quotient is the same */
    UpxRecip *c = &upx_rc[d];
    if (!c->m) { int sh; c->m = upx_recip(d, &sh); c->sh = (u32)sh; }
    return (u32)(((unsigned long long)n * c->m) >> c->sh);
}
#define SPR_PAD_R 1                                /* tools/make_pack.py PAD_R */
/* first row k >= 0 (from the sprite's first row, source row v0) whose source row (v0 + k * inv) >> 16
   reaches t */
static inline int spr_row(int t, int v0, int inv, u32 rinv)
{
    s32 d = (t << 16) - v0;
    if (d <= 0) return 0;
    int k = (int)(((unsigned long long)(u32)d * rinv) >> 32);   /* >= ceil(d / inv) - 2 (d < 2^24) */
    if (k * inv < d) k++;                              /* two steps, written out: as a loop the compiler */
    if (k * inv < d) k++;                              /* turns it back into a division */
    return k;
}
/* one pixel of the pair (halfword read-modify-write: VRAM takes no single-byte writes); sh 0 = left, 8 = right */
static void spr_one(u16 *p, int n, const u8 *s, int v, int inv, int sh)
{
    const u32 keep = 0xFF00u >> sh;
    for (; n > 0; n--, p += SCR_W, v += inv) { int a = s[v >> 16]; if (a) { volatile u16 *q = p; *q = (u16)((*q & keep) | (a << sh)); } }
}
static void spr_both1(u16 *p, int n, const u8 *s, u32 v, u32 inv)
{
    for (; n > 0; n--, p += SCR_W, v += inv) { int a = s[v >> 16]; if (a) *p = (u16)(a * 0x0101); }
}
static void spr_both2(u16 *p, int n, const u8 *sa, const u8 *sb, u32 v, u32 inv)
{
    for (; n > 0; n--, p += SCR_W, v += inv) {
        int vi = v >> 16, a = sa[vi], b = sb[vi];
        if (a && b) *p = (u16)(a | (b << 8));
        else if (a) { volatile u16 *q = p; *q = (u16)((*q & 0xFF00) | a); }
        else if (b) { volatile u16 *q = p; *q = (u16)((*q & 0x00FF) | (b << 8)); }
    }
}
static void spr_far2(u16 *p, int n, const u8 *sa, const u8 *sb, u32 v, u32 inv, u32 rng)
{
    const u32 ta = rng & 255, la = ((rng >> 8) & 255) - ta, tb = (rng >> 16) & 255, lb = (rng >> 24) - tb;
    for (; n > 0; n--, p += SCR_W, v += inv) {
        u32 vi = v >> 16; int a = vi - ta < la ? sa[vi] : 0, b = vi - tb < lb ? sb[vi] : 0;
        if (a && b) *p = (u16)(a | (b << 8));
        else if (a) { volatile u16 *q = p; *q = (u16)((*q & 0xFF00) | a); }
        else if (b) { volatile u16 *q = p; *q = (u16)((*q & 0x00FF) | (b << 8)); }
    }
}
#endif
_Static_assert(SPR_PAL_BASE == 103, "tools/make_pack.py PAL_BASE");
#ifdef HILLS
int spr_ylim = SCR_H;                     /* rows from here down are nearer ground (hills) */
#ifdef NEWMAP
/* a roof water tower stands on its building's base as draw_buildings draws it: the lowest profile height
   under its corners (rare: compact Thumb in ROM) */
__attribute__((noinline, section(".romcode"), THUMB_FN)) int tower_base(int bi, int gz)
{
    if (!hills_frame) return gz;
    const NmBld *b = &nm_blds[bi];
    gz = 0x7fff;
    for (int q = 0; q < 4; q++) {
        int zz = ((b->x[q] - C->x) * C->c + (b->y[q] - C->y) * C->s) >> 14;
        if (zz < 0) zz = 0; if (zz > 4095) zz = 4095;
        const s16 *hp = hp_tab + (zz >> 8);
        int hh = hp[0] + (((hp[1] - hp[0]) * (zz & 255)) >> 8);
        if (hh < gz) gz = hh;
    }
    return gz;
}
#endif
#ifdef HOST
static inline int spr_ground(int z)               /* hills: ground height at depth z; spr_ylim: where nearer ground starts */
{
    if (z > 4095) z = 4095;
    int zc = z - M(4) < NEARZ ? NEARZ : z - M(4);       /* the sprite reaches a few metres nearer than its centre */
    spr_ylim = OCCL(zc);
    return hp_at(z);
}
#endif
#endif
#include "body.h"

/* Other sizes of this picture (tools/sprite_lods.py, v2.39): the finer one when it is stretched by more than 1.15,
   the averaged half size when it is shrunk by more than 1.8. Source pixels a screen pixel = z / upx * 64 / 43. */
#define LOD_FINE 150                               /* z / upx, 24.8 */
#define LOD_COARSE 310
#ifdef HOST
static const SprFrame *sized(const SprFrame *f, int z)
{
    unsigned to;
    while ((to = z * 256 < f->upx * LOD_FINE ? f->off & 0xFFFF : z * 256 > f->upx * LOD_COARSE ? f->off >> 16 : 0))
        f = spr_frames + SPR_NFRAMES - 1 + to;
    return f;
}
static void blit(const SprFrame *f, int sx8, int sb8, int z, int flip, unsigned mods)
{
    int izs = recip_z[z > 4095 ? 4095 : z];
    int inv = (z >= 0 ? (int)upx_div((u32)z << 16, f->upx) : (z << 16) / f->upx) * 64 / 43;   /* source px per screen px, 16.16 */
    if (inv < 4096) inv = 4096;
    int i4 = inv >> 4;
    int ox = flip ? -(f->ox + f->w) : f->ox;
    const int ri = (1 << 30) / i4;                     /* one division (i4 >= 256), then (a << 20) / i4 ~= a * ri >> 10 */
    #define DIV_I4(a) ((int)(((s64)(a) * ri) >> 10))
    int xl = (sx8 << 1) + DIV_I4(ox);                  /* physical px, 8.8 */
    int xr = xl + DIV_I4(f->w);
    int yt = sb8 + DIV_I4(f->oy);
    int yb = yt + DIV_I4(f->h);
    #undef DIV_I4
    int p0 = (xl + 127) >> 8, p1 = (xr + 127) >> 8;     /* physical columns [p0,p1) */
    int r0 = (yt + 127) >> 8, r1 = (yb + 127) >> 8;
    int cs = p0 >> 1, ce = (p1 + 1) >> 1;
    if (cs < 0) cs = 0;
    if (ce > SCR_W) ce = SCR_W;
    int rs = r0 < 0 ? 0 : r0, re = r1 > SCR_H ? SCR_H : r1;
    if (p0 >= p1 || cs >= ce || rs >= re) return;
    /* v3.3: more than half of the sprites a frame stand wholly behind a building: done here, before a car is unpacked */
    for (const u32 *k = &col_wiz[cs], *end = &col_wiz[ce]; izs < (int)(*k >> 9) && (int)(*k & 255) <= rs; )
        if (++k == end) return;
    int h = f->h, w = f->w;
    int v0 = (((rs << 8) + 128 - yt) * i4) >> 4;
    while (v0 < 0 && rs < re) { v0 += inv; rs++; }              /* rows above the image */
    /* ri/4 approximates 2^32 / (inv rounded down to 16). For inv >=
       32768 shave off 1/2048 to cover the missing low four bits.
       With d < 2^24 the estimate loses < 512/2048 + 2/256 rows,
       so the two existing corrections still give the exact ceiling. */
    u32 rinv = (u32)ri >> 2;
    if (inv >= 32768) rinv -= (rinv >> 11) + 1;
    else rinv = 0xffffffffu / (u32)inv;
    {   /* last row still inside the image, worked out once instead of testing every pixel */
        int left = (h << 16) - v0;
        if (left <= 0) return;
        int rows = (int)(((unsigned long long)(u32)left * rinv) >> 32);   /* <= left / inv, then up to ceil(left / inv) */
        if (rows * inv < left) rows++;                 /* at most two below (see spr_row) */
        if (rows * inv < left) rows++;
        if (rs + rows < re) re = rs + rows;
    }
#ifdef HILLS
    if (re > spr_ylim) { re = spr_ylim; if (rs >= re) return; }
#endif
    /* packed pixels (tools/make_pack.py): column x holds rows top..end-1 at pix + rel */
    const u32 *cent = (const u32 *)(spr_pack + ((const u32 *)spr_pack)[lean_on ? SPR_PARTS : f - spr_frames]);
    const u8 *pix;
    int more = 0;                                      /* further bands of rows (tools/split_rows.py: air left out) */
    if (lean_on == 2) cent = hull_pixels(&pix);
    else if (lean_on) { more = lean_fill(car_pixels(lean_pic.id, lean_pic.mods, &pix, 511)); cent = lean_cols; }
    else if ((mods & ~192u) | (cent[0] >> 31)) cent = car_pixels(f - spr_frames, mods, &pix, 511);
    else { more = cent[0] >> 28; pix = spr_pack + (cent[0] & 0x07FFFFFF); cent++; }   /* bit 27: also there in pairs (tools/pixel_pairs.py) */
    /* source columns of the pair: ((((px << 8) + 128 - xl) * i4) >> 4) >> 16, stepped by an exact add */
    u32 xhalf = 256u * i4;
    int pad = (lean_on || f - spr_frames < CAR_NSETS * CAR_SET_FRAMES) ? 2 : SPR_PAD_R;
    u32 xa = ((cs << 9) + 128 - xl) * (u32)i4;
    if (flip) { xa = ((u32)w << 20) - 1 - xa; xhalf = -xhalf; }

    const u32 xst = 2 * xhalf;
    int mt = -1, me = -1, mr0 = 0, mr1 = 0;            /* last row bounds worked out (pair path) */
    const u32 xa0 = xa;
    for (; more >= 0; more--, cent += w, xa = xa0)
    for (int c = cs; c < ce; c++, xa += xst) {
        int rend = re;
        if (izs < WALL_Z(c) && WALL_TOP(c) < rend) rend = WALL_TOP(c);
#ifdef NEWMAP
        if (HAS_RAIL(c) && izs < col_liz[c] && col_ltop[c] < rend) rend = col_ltop[c];
#endif
        if (rs >= rend) continue;
        /* Every pair intersects [p0,p1). Only its outer pixel can miss.
           Covered centres lie in [xl,xr), and (xr-xl)*i4 <= w<<20
           since ri rounds down. Mirroring the accumulator preserves this. */
        int va = (c << 1) >= p0, vb = (c << 1) + 1 < p1;
        int ua = xa >> 20, ub = (xa + xhalf) >> 20;
        /* stored rows top..end-1 of each source column (they cover the opaque rows of the column and its
           neighbours, tools/make_pack.py), drawn over rows worked out exactly from them */
        u32 ea = va ? cent[ua] : 0xFF0000u, eb = vb ? cent[ub] : 0xFF0000u;
        int ta = (ea >> 16) & 255, enda = ea >> 24, tb = (eb >> 16) & 255, endb = eb >> 24;
        const u8 *sa = pix + (ea & 0xFFFF) - ta, *sb = pix + (eb & 0xFFFF) - tb;
        int d = ub - ua;
        if (va && vb && d >= -pad && d <= pad) {   /* one column, or neighbours: one pass */
            int t = ta > tb ? ta : tb, e = enda < endb ? enda : endb;
            if (t >= e) continue;
            if (t != mt) { mt = t; mr0 = rs + spr_row(t, v0, inv, rinv); }   /* neighbouring columns often repeat them */
            if (e != me) { me = e; mr1 = rs + spr_row(e, v0, inv, rinv); }
            int r0 = mr0, r1 = mr1;
            if (r1 > rend) r1 = rend;
            if (r0 >= r1) continue;
            u16 *p = FB + r0 * SCR_W + c;
            const u32 v = (u32)(v0 + (r0 - rs) * inv);
            if (d == 0) spr_both1(p, r1 - r0, sa, v, (u32)inv);
            else spr_both2(p, r1 - r0, sa, sb, v, (u32)inv);
            continue;
        }
        if (va && vb) {                                /* far apart: one pass, each read checked against its rows */
            if (ta >= enda) ta = enda = 0;
            if (tb >= endb) tb = endb = 0;
            int t = ta < tb ? (ta < enda ? ta : tb) : (tb < endb ? tb : ta), e = enda > endb ? enda : endb;
            if (t >= e) continue;
            int r0 = rs + spr_row(t, v0, inv, rinv), r1 = rs + spr_row(e, v0, inv, rinv);
            if (r1 > rend) r1 = rend;
            if (r0 >= r1) continue;
            if (ta <= t && enda >= e && tb <= t && endb >= e)   /* both store every row of the stretch */
                spr_both2(FB + r0 * SCR_W + c, r1 - r0, sa, sb, (u32)(v0 + (r0 - rs) * inv), (u32)inv);
            else spr_far2(FB + r0 * SCR_W + c, r1 - r0, sa, sb, (u32)(v0 + (r0 - rs) * inv), (u32)inv,
                          (u32)ta | ((u32)enda << 8) | ((u32)tb << 16) | ((u32)endb << 24));
            continue;
        }
        {                                              /* one pixel of the pair (the sprite's edge) */
            int t = vb ? tb : ta, e = vb ? endb : enda;
            if (t >= e) continue;
            int r0 = rs + spr_row(t, v0, inv, rinv), r1 = rs + spr_row(e, v0, inv, rinv);
            if (r1 > rend) r1 = rend;
            if (r0 >= r1) continue;
            spr_one(FB + r0 * SCR_W + c, r1 - r0, vb ? sb : sa, v0 + (r0 - rs) * inv, inv, vb << 3);
        }
    }
}
#endif

/* Byte stores duplicate pixels in Mode 4. Prepare both alignments of each
   lamp once. A zero byte leaves the underlying scene unchanged. */
EWRAM_BSS static u16 light_pair[4][7][2][4][6];

static __attribute__((noinline,section(".romcode"),THUMB_FN)) void init_lights(void)
{
    for (int kind = 0; kind < 4; kind++)
    for (int d = 1; d <= 6; d++)
    for (int odd = 0; odd < 2; odd++)
    for (int c = 0; c < 4; c++)
    for (int y = 0; y < d; y++) {
        int pair = 0;
        for (int b = 0; b < 2; b++) {
            int x = 2*c+b-odd;
            if ((unsigned)x >= (unsigned)d) continue;
            int ex = x == 0 || x == d-1, ey = y == 0 || y == d-1;
            if (d >= 3 && ex && ey) continue;
            int color = (kind & 1) ? 252 : ((d >= 4 || kind == 2) && (ex || ey)) ? 253 : 254;
            pair |= color << (b*8);
        }
        light_pair[kind][d][odd][c][y] = pair;
    }
}

#define BEACON_BLUE (SPR_PAL_BASE + 1 + 31)               /* the sprite palette's strongest blue */
FAST_CODE(0) __attribute__((THUMB_FN)) void lamp_dot(int sx8, int sb8, int z, int tail)   /* a few dots a frame: ROM (IWRAM room for the street details) */
{
    int izs = recip_z[z];
    static const u8 sz[6] = { M(0.25), M(0.20), M(0.40), M(0.25), M(0.45), M(0.45) }, dmax[6] = { 2, 2, 6, 2, 6, 6 }, dmin[6] = { 1, 1, 1, 2, 2, 2 };   /* cars' lamps (0, 1, 3): only from far away since v3.16 */
    /* 4, 5: a police light bar's red and blue lamps: the street lamp's shape (rim 253, white core) with the rim recoloured */
    int beacon = tail < 4 ? 0 : tail == 4 ? 252 : BEACON_BLUE;
    int d = (sz[tail] * izs) >> 16;
    if (d < dmin[tail]) d = dmin[tail];
    if (d > dmax[tail]) d = dmax[tail];
    int x = (sx8 >> 7) - (d >> 1), y = (sb8 >> 8) - (d >> 1);
    int first = y < 0 ? 0 : y, end = y+d;
    if (end > SCR_H) end = SCR_H;
#ifdef HILLS
    if (end > spr_ylim) end = spr_ylim;
#endif
    if (first >= end) return;
    const u16 (*shape)[6] = light_pair[beacon ? 2 : tail][d][x&1];
    for (int c = x >> 1; c < (x+d+1)>>1; c++,shape++) {
        if ((unsigned)c >= SCR_W) continue;
#ifndef HOST
        if (first <= HORIZON && sky_rows[c] > first) sky_rows[c] = first;
#endif
        int stop = end;
        if (izs < WALL_Z(c) && stop > WALL_TOP(c)) stop = WALL_TOP(c);
#ifdef NEWMAP
        if (HAS_RAIL(c) && izs < col_liz[c] && stop > col_ltop[c]) stop = col_ltop[c];
#endif
        u16 *dst = FB + first*SCR_W + c;
        for (int row = first; row < stop; row++, dst+=SCR_W) {
            unsigned pair = (*shape)[row-y];
            if (!pair) continue;
            if (beacon) { if ((pair & 255) == 253) pair += beacon - 253; if (pair >> 8 == 253) pair = (pair & 255) | beacon << 8; }
            if (!(pair & 255)) pair |= *dst & 255;
            else if (pair < 256) pair |= *dst & 0xff00;
            *dst = (u16)pair;
        }
    }
}

/* The person you are fighting, or a street criminal: a ring of HUD red (never night-tinted) round the sprite.
   v2.28: drawn from the packed sprite's own column bounds, before the sprite itself, which then covers
   whatever falls inside it. Each column's bounds already include its neighbours' (tools/make_pack.py), so
   the ring in column x runs from just above its top down to the lower of the tops on either side. (It used
   to save, compare and rewrite the whole screen area round the person: 0.8 of a refresh, plus the sky cache.) */
_Static_assert(SPR_NFRAMES <= SPR_OUTLINE, "sprite frame numbers must stay below the outline flag");
#ifdef HOST
u16 ol_buf[SCR_W * SCR_H + 2048] __attribute__((aligned(8)));      /* (loose.inc: pointers are longer here) */
#else
EWRAM_BSS u16 ol_buf[SCR_W * SCR_H] __attribute__((aligned(4)));
#endif
   /* a whole-screen buffer: city backdrop, shops, golf */
__attribute__((noinline, section(".romcode"), THUMB_FN)) static void red_run(int px, int a, int b, int lim)
{
    if (a < 0) a = 0;
    if (b > lim) b = lim;
    volatile u16 *p = FB + a * SCR_W + (px >> 1);
    if (px & 1) for (; a < b; a++, p += SCR_W) *p = (u16)((*p & 0x00FF) | 252 << 8);
    else for (; a < b; a++, p += SCR_W) *p = (u16)((*p & 0xFF00) | 252);
}
#ifndef HOST
void spr_blit(int picture, int sx8, int sb8, int z, int mirrored, unsigned mods);      /* sprites.s */
#endif
__attribute__((noinline, section(".romcode"), THUMB_FN)) void blit_outline(const SprFrame *f, int sx8, int sb8, int z, int flip, unsigned mods)
{
    if (f == &spr_frames[PED_PLAYER]) {                 /* an open car door (door_compose); the player never gets a ring */
#ifdef HOST
        blit(&spr_frames[SPR_KIT], sx8, sb8, z, flip, 1);
#else
        spr_blit(SPR_KIT, sx8, sb8, z, flip, 1);
#endif
        return;
    }
    int izs = recip_z[z > 4095 ? 4095 : z];
    int inv = (int)(((u32)z << 16) / f->upx) * 64 / 43;
    if (inv < 4096) inv = 4096;
    int i4 = inv >> 4, ri = (1 << 28) / i4;                        /* (a * ri) >> 8: source to screen pixels, 8.8 (a up to 511) */
    int ox = flip ? -(f->ox + f->w) : f->ox;
    int xl = (sx8 << 1) + ((ox * ri) >> 8), xr = xl + ((f->w * ri) >> 8), yt = sb8 + ((f->oy * ri) >> 8);
    int p0 = (xl + 127) >> 8, p1 = (xr + 127) >> 8, lim = SCR_H;
#ifdef HILLS
    if (lim > spr_ylim) lim = spr_ylim;
#endif
    const u8 *pix;
    const u32 *cent = car_pixels(f - spr_frames, mods, &pix, 511);
    if (p0 < 1) p0 = 1;
    if (p1 > SCR_W * 2 - 1) p1 = SCR_W * 2 - 1;
    if (p0 < p1) {
#ifndef HOST
        int r = (yt >> 8) - 2;
        sky_damage((p0 - 1) >> 1, (p1 + 2) >> 1, r < 0 ? 0 : r);
#endif
        int ta = 999, ea = -999, tb = 999, eb = -999;              /* the column to the left, this column */
        for (int px = p0 - 1; px <= p1; px++) {                    /* works out px + 1, draws px */
            int tc = 999, ec = -999, q = px + 1;
            if (q < p1) {
                int u = (((q << 8) + 128 - xl) * (i4 >> 4)) >> 16;
                if (u < 0) u = 0;
                if (u >= f->w) u = f->w - 1;
                u32 c = cent[flip ? f->w - 1 - u : u];
                int t = (c >> 16) & 255, e = c >> 24;
                if (t < e) { tc = (yt + ((t * ri) >> 8) + 127) >> 8; ec = (yt + ((e * ri) >> 8) + 127) >> 8; }
            }
            if (tb < eb) {
                int c = px >> 1, l = lim;
                if (izs < WALL_Z(c) && WALL_TOP(c) < l) l = WALL_TOP(c);
#ifdef NEWMAP
                if (HAS_RAIL(c) && izs < col_liz[c] && col_ltop[c] < l) l = col_ltop[c];
#endif
                int a = ta > tc ? ta : tc, b = ea < ec ? ea : ec;  /* the lower top and the higher bottom beside it */
                if (a > eb) a = eb;
                if (b < tb) b = tb;
                if (a < tb) a = tb;
                if (b > eb) b = eb;
                red_run(px, tb - 1, a, l);
                red_run(px, b, eb + 1, l);
            }
            ta = tb; ea = eb; tb = tc; eb = ec;
        }
    }
#ifdef HOST
    blit(mods & (63 | SPR_DENT) ? f : sized(f, z), sx8, sb8, z, flip, mods);
#else
    spr_blit(f - spr_frames, sx8, sb8, z, flip, mods);
#endif
}

/* game_lights: is the ground point at physical column px, row y, depth z hidden by a nearer wall? */
__attribute__((noinline, section(".romcode"), THUMB_FN)) int render_ground_hidden(int px, int y, int z)
{
    if ((unsigned)px >= SCR_W * 2 || (unsigned)y >= SCR_H) return 0;
    int c = px >> 1, izs = recip_z[z > 4095 ? 4095 : z];
    return WALL_Z(c) > izs && y >= WALL_TOP(c);
}
#define IS_DECAL(f) ((unsigned)(((f) & 0x7FFF) - BLOOD_POOL) < 15u)   /* pools and splatter */
#ifdef SCENE_ASM
/* The list is ready when the scene is built (scene.s, v3.7): only what is in view, sorted. */
#define PREPARE_SPRITES(spr, n) ((void)(spr), (void)(n))
#else
static int sprite_count;
#define PREPARE_SPRITES(spr, n) prepare_sprites(spr, n)
static void prepare_sprites(const Sprite *spr, int n)
{
    int nv = 0;
    skey[0] = 0;   /* sentinel before the ascending keys */
    for (int i = 0; i < n; i++) {
        int x, z;
        if ((unsigned)(C->focus - i) < (unsigned)C->focus_n && C->focus_z) { x = spr[i].across; z = C->focus_z; }
        else to_cam(spr[i].x, spr[i].y, &x, &z);
        if (z < M(2.0) || z > 4000) continue;
        /* the widest picture is 60 units to a side; allow 64 */
        if (__builtin_abs(x) * FX > z * 90 || __builtin_abs(x) * FX > z * 62 + 64 * FX) continue;
        int key = z + (IS_DECAL(spr[i].frame) ? M(3) : 0);   /* decals sort behind things standing on them */
        /* sort compact 32-bit keys (depth, then sprite index) instead of whole records */
        u32 kk = ((u32)key << 8) | (u32)i;
        ((Sprite *)spr)[i].across = (s16)x;
        /* Only the nearest 64 are drawn. Replace the last entry
           when a closer sprite arrives, preserving the index tie break. */
        if (nv == 64 && kk >= skey[64]) continue;
        if (nv < 64) nv++;
        int j = nv;
        while (skey[j - 1] > kk) { skey[j] = skey[j - 1]; j--; }
        skey[j] = kk;
    }
    sprite_count = nv;
}
#endif

#if defined(NEWMAP) && !defined(HOST) && !defined(NO_CHASE_CACHE)
extern const u8 chase_data[];
extern void chase_copy(u16 *dst, const u8 *runs);
#define CHASE_H 36     /* these three: tools/chase_views.py */
#define CHASE_Z0 118
#define CHASE_NZ 23
EWRAM_BSS static int chase_at;                      /* which pose that was */
static FAST_CODE(2) __attribute__((THUMB_FN)) const u8 *chase_pose(int frame, int z, int height)
{
    const u32 *index = (const u32 *)chase_data;
    const u8 *p;
    /* The starter car in the Close camera: five near-rear headings (two are mirrored) at the distances the
       camera moves through with speed (tools/chase_views.py). The height is relative to the car's own ground. */
    unsigned angle = (frame & 0x7fff) - 33;
    if (angle >= 3 || height != CHASE_H || (unsigned)(z - CHASE_Z0) >= CHASE_NZ) return 0;
    if (frame & 0x8000) {
        if (!angle) return 0;
        angle += 2;
    }
    chase_at = angle * CHASE_NZ + (z - CHASE_Z0);
    p = chase_data + index[chase_at];
    int iz = recip_z[z];
#ifdef HILLS
    if (p[2] > spr_ylim) return 0;
#endif
    for (int c = p[0]; c < p[1]; c++) {
        if (WALL_Z(c) > iz || (HAS_RAIL(c) && col_liz[c] > iz)) return 0;
    }
    if (p[3] <= HORIZON) sky_damage(p[0],p[1],p[3]);
    return p+4;
}
#endif

#ifndef HOST
/* Assembly (src/sprites.s, v3.6) draws the list. What it calls back for, rarely: */
#define SPR_ROM __attribute__((noinline, section(".romcode"), THUMB_FN))
_Static_assert(sizeof(Sprite) == 8 && offsetof(Sprite, frame) == 0 && offsetof(Sprite, h) == 2 && offsetof(Sprite, mods) == 4 && offsetof(Sprite, across) == 6, "scene.s, sprites.s Sprite");
_Static_assert(sizeof(SprFrame) == 12 && offsetof(SprFrame, h) == 1 && offsetof(SprFrame, ox) == 2 && offsetof(SprFrame, oy) == 4 && offsetof(SprFrame, upx) == 6 && offsetof(SprFrame, off) == 8, "sprites.s SprFrame");
_Static_assert(sizeof(NmBld) == 56 && offsetof(NmBld, h) == 48, "sprites.s .Lroof");
_Static_assert(FX == 86 && FY == 172 && SCR_W == 120 && SCR_H == 160 && HORIZON == 80 && NEARZ == 8 && LOD_COARSE == 310 && LOD_FINE == 150, "sprites.s constants");
_Static_assert(CAR_NSETS * CAR_SET_FRAMES >= 0x1AC0 && BLOOD_POOL >= 0x3E80 && BLOOD_SPLAT == BLOOD_POOL + 12 && BLOOD_DROP >= BLOOD_POOL + 15 && SPR_LIGHT == 0x7FF0 && SPR_OUTLINE == 0x4000, "sprites.s picture numbers");
/* the starter car in the Close camera, straight from its ready-made views */
SPR_ROM int spr_focus(const Sprite *s, int sx8, int sb8, int z, int height)
{
#ifdef NO_CHASE_CACHE
    return 0;
#else
    if (s->mods & (SPR_DENT | SPR_LEANS)) return 0;    /* bent, or leaning: nothing ready-made */
    const u8 *pose = chase_pose(s->frame, z, height);
    if (!pose) return 0;
    chase_copy(FB, pose);
    if (s->mods & (SPR_LIT | SPR_BRAKE)) {             /* its lamps: place, and the shades of two pixels (tools/chase_views.py) */
        const u8 *on = s->mods & SPR_BRAKE ? lamp_brake : lamp_run;
        const u8 *p = chase_data + *(const u32 *)(chase_data + (chase_at + 5 * CHASE_NZ) * 4);
        for (int k; (k = p[0] | p[1] << 8); p += 4) {
            u16 *d = (u16 *)((u8 *)FB + k);
            unsigned pair = *d;
            if (p[2]) pair = (pair & 0xff00) | on[p[2] - 1];
            if (p[3]) pair = (pair & 255) | on[p[3] - 1] << 8;
            *d = (u16)pair;
        }
    }
    if (s->mods & 192) draw_body(FB, s->frame, s->mods, (sx8+64)>>7, (sb8+128)>>8, z);
    return 1;
#endif
}
#endif
#ifdef HOST
#define SPR_ROM
#define spr_lean(f, x, y, z, m, mods) blit(f, x, y, z, m, mods)
#else
void spr_lean(const SprFrame *f, int sx8, int sb8, int z, int mirrored, unsigned mods);      /* sprites.s */
#endif
SPR_ROM static void lean_show(int sx8, int sb8, int z, int flip) { lean_on = 1; spr_lean(&lean_pic.f, sx8, sb8, z, flip, 1); lean_on = 0; }
/* a car with extra body parts, with dents, or leaning */
SPR_ROM void spr_kit(const Sprite *s, int sx8, int sb8, int z)
{
    const int id = s->frame & 0x7FFF, car = id < CAR_NSETS * CAR_SET_FRAMES, flip = s->frame >> 15; unsigned mods = s->mods & ~192u;
    body_lean = 0;
    if (car && (s->mods & SPR_LEANS) == 0x8000) {
        hull_k = s->mods & 7;
        if (hull_pic[hull_k].good && car_find(HULL_KEY(hull_k, hull_pic[hull_k].serial)) >= 0) { lean_on = 2; spr_lean(&hull_pic[hull_k].f, sx8, sb8, z, 0, 1); lean_on = 0; return; }
        mods = 0;                                                                /* (its place went to another car this very frame) */
    }      /* tipped over (flip.inc): another picture altogether */
    if (car && mods) {
        const SprFrame *f = &spr_frames[id]; const int lean = LEAN_STEPS(mods) * 10; mods &= ~SPR_LEANS;
        if (lean && lean_open(id, mods, 0, f->w, flip ? -lean : lean, f->h)) { body_lean = lean; lean_show(sx8, sb8, z, flip); }
    }
#ifdef HOST
    if (!body_lean) blit(&spr_frames[id], sx8, sb8, z, flip, mods);
#else
    if (!body_lean) spr_blit(id, sx8, sb8, z, flip, mods);
#endif
    if (s->mods & 192) draw_body(FB, s->frame, s->mods, (sx8+64)>>7, (sb8+128)>>8, z);
    if (s->mods & SPR_DENT) loose_draw(s->frame, s->mods, sx8, sb8, z);
}
#ifndef HOST
u32 spr_page;                                      /* the page's address, less what sprites.s adds to it (S_PAGE) */
struct SprList { const u32 *key; const Sprite *spr; int eye, focus, camh; const NmBld *blds; u32 page; };
extern void spr_draw(const struct SprList *l);
SPR_ROM static void draw_sprites(const Sprite *spr)
{
    fine_n = 0; wear_next = 0;
    if (!hills_frame) spr_ylim = SCR_H;
    spr_page = (u32)FB - ((u32)col_wiz >> 1) - 2;
    const struct SprList l = { scn.last, spr, hills_frame ? (int)0x80000000 : C->h - href, C->focus, C->h, nm_blds, spr_page };
    spr_draw(&l);
}
#else
static void draw_sprites(const Sprite *spr)
{
    fine_n = 0; wear_next = 0;
    int nv = sprite_count;
    /* Draw the nearest 64 in reverse order, back to front. */
    for (int k = nv; k > 0; k--) {
        int i = skey[k] & 255;
        const Sprite *s = &spr[i];
        int x = s->across;
        int z = (int)(skey[k] >> 8) - (IS_DECAL(s->frame) ? M(3) : 0);
        /* prepare_sprites bounds |x| by 90*z/FX. The product
           is at most 90*2*65536, well within a signed word. */
        int sx8 = (60 << 8) + ((x * recip_z[z]) >> 9);
#ifdef HILLS
        /* s->h is the height over the sprite's own ground (game.c push_h): stand it on the drawn ground */
        int gz = href, sh = s->h;
        if (hills_frame) gz = spr_ground(z);          /* also sets spr_ylim */
        else spr_ylim = SCR_H;
#ifdef NEWMAP
        if ((s->frame & 0x7FFF) == PROP_WATERTOWER) {  /* a roof tower (h = its building's index): on the roof as drawn */
            gz = tower_base(sh, gz); sh = nm_blds[sh].h;
        }
#endif
        int height = C->h - sh - gz;
#else
        int height = C->h - s->h;
#endif
        int sb8 = (HORIZON << 8) + (int)(((s64)height * recip_z[z]) >> 8);
        if ((s->frame & 0x7FFF) >= SPR_LIGHT) { lamp_dot(sx8, sb8, z, (s->frame & 0x7FFF) - SPR_LIGHT); continue; }
        if ((s->frame & 0x7FFF) < CAR_NSETS * CAR_SET_FRAMES && s->mods & SPR_LEANS) { spr_kit(s, sx8, sb8, z); continue; }
        if (s->frame & SPR_OUTLINE) { blit_outline(&spr_frames[s->frame & 0x3FFF], sx8, sb8, z, s->frame >> 15, s->mods); continue; }
        {
            const SprFrame *f = &spr_frames[s->frame & 0x7FFF];
            if (!(s->mods & (63 | SPR_DENT))) {        /* sized(), written out */
                const u32 k = (u32)z * 256;
                for (u32 to; (to = f->off); f = spr_frames + SPR_NFRAMES - 1 + to) {
                    const u32 u = f->upx;
                    if (k > u * LOD_COARSE) to >>= 16;
                    else if (k < u * LOD_FINE) to &= 0xFFFF;
                    else break;
                    if (!to) break;
                }
            }
            blit(f, sx8, sb8, z, s->frame >> 15, s->mods);
        }
        if (s->mods & 192) draw_body(FB, s->frame, s->mods, (sx8+64)>>7, (sb8+128)>>8, z);
        if (s->mods & SPR_DENT) loose_draw(s->frame, s->mods, sx8, sb8, z);
    }
}
#endif

__attribute__((section(".romcode"))) void render_init(void)   /* runs once: lives in ROM, not IWRAM */
{
    init_lights();

#ifndef HOST
    for (int d = 33; d < 512; d++) { int sh; const u32 m = upx_recip(d, &sh); upx_m[d] = (m + (1u << (sh - 37)) - 1) >> (sh - 37); }
    for (unsigned i = 0; i < sizeof tex_tiles / sizeof tex_tiles[0]; i++) {
        const TexTile *t = tex_tiles + i;
        WallTile *w = wall_tiles + i;
        w->shu = t->h * 8 / 5;
        w->columns = tex_cols[t->w / 20 - 1];
        for (int v = 0; v < 32; v++) w->pixels[v] = tex_pixels + t->off[v];
    }
    for (unsigned i = 0; i < sizeof tex_styles / sizeof tex_styles[0]; i++) {
        const TexStyle *s = tex_styles + i;
        WallStyle *w = wall_styles + i;
        for (int j = 0; j < 4; j++) w->st[j] = wall_tiles + s->st[j];
        for (int j = 0; j < 8; j++) w->gr[j] = wall_tiles + s->gr[j];
        w->co = wall_tiles + s->co;
    }
#endif
#ifndef NEWMAP
    for (int t = 0; t < 128 * 8; t++) zone_of_t[t] = (u8)lane_zone(t);
#endif
#ifdef NEWMAP
    nm_init();
    nm_zones_init();
    {   int m2 = 0;                                  /* the farthest building corner from its own chunk's centre */
        for (int c = 0; c < NM_NC * NM_NC; c++) {
            int ccx = ((c % NM_NC) << 10) + 512, ccy = ((c / NM_NC) << 10) + 512, c2 = 0;
            for (int i = nm_bstart[c]; i < nm_bstart[c + 1]; i++) {
                const NmBld *b = &nm_blds[i];
                for (int k = 0; k < 4; k++) {
                    int dx = b->x[k] - ccx, dy = b->y[k] - ccy;
                    if (dx * dx + dy * dy > c2) c2 = dx * dx + dy * dy;
                }
            }
            int m = 0; while (m * m < c2) m++;
            chunk_reach[c] = (u16)(m + 16);          /* this chunk's own (+ the rounding of to_cam) */
            if (c2 > m2) m2 = c2;
        }
        int m = 0; while (m * m < m2) m++;
        bld_reach = m + 16;                          /* + the rounding of to_cam */
        extern int nm_bout;                          /* collide.c: how far any building's box sticks out of its chunk, + 1 */
        int out = 0;
        for (int c = 0; c < NM_NC * NM_NC; c++) {
            int x0 = (c % NM_NC) << 10, y0 = (c / NM_NC) << 10;
            for (int i = nm_bstart[c]; i < nm_bstart[c + 1]; i++) {
                const NmBld *b = &nm_blds[i];
                if (x0 - b->x0 > out) out = x0 - b->x0;
                if (y0 - b->y0 > out) out = y0 - b->y0;
                if (b->x1 - (x0 + 1024) > out) out = b->x1 - (x0 + 1024);
                if (b->y1 - (y0 + 1024) > out) out = b->y1 - (y0 + 1024);
            }
        }
        nm_bout = out + 1;
    }
#endif
#ifdef HILLS
    for (int d = 1; d < 512; d++) rcp24[d] = (1u << 24) / (u32)d;
    {   int n = 0;
        for (int z = NEARZ; z < 4095 && n < NHZ; ) { z += 16 + (z >> 3); if (z > 4095) z = 4095; hz_z[n] = (u16)z; hz_r[n] = recip_z[z]; n++; }
#ifdef HOST
        if (n != NHZ || hz_z[NHZ - 1] != 4095) { fprintf(stderr, "NHZ\n"); exit(1); }
#endif
    }
    for (int b = 0, k = 0; b < 256; b++) { while ((hz_z[k] >> 4) < b) k++; hz_of[b] = (u8)k; }
    for (int cy = 0; cy < CFW; cy++) for (int cx = 0; cx < CFW; cx++) {
        int v = -1;
        for (int j = cy * 8; j <= cy * 8 + 8; j++) for (int i = cx * 8; i <= cx * 8 + 8; i++) {
            int jj = j < HM_W ? j : HM_W - 1, ii = i < HM_W ? i : HM_W - 1;
            int h = HM_DATA[jj * HM_W + ii];
#ifdef HILL_FLATT
            h = 4;
#endif
#ifdef HOST
            if (getenv("FLATT")) h = 4;
#endif
            if (v == -1) v = h; else if (v != h) v = 0xFFFF;
        }
        cflat[cy * CFW + cx] = (u16)v;
    }
#endif
#ifndef NEWMAP
    for (int i = 0; i < 128 * 128; i++) tile_pal[i] = tile_base[ground_tile[i]];
#endif
    for (int x = 0; x < SCR_W; x++) {
        col_ang[x] = (u16)((2 - iatan2(4 * x + 1 - 2 * SCR_W, 4 * FX)) >> 2);
        col_k[x] = ((2 * x + 1 - SCR_W) * 65536) / (2 * FX);
    }
    for (int i = 0; i < 128; i++) {
        int iz = (i << 8) + 128;
        int z = ZK / iz;
        int level = fog16(z);
        for (int p = 0; p < 2; p++) {
            int even = fog_pick(level, FOG_DITHER(p)), odd = fog_pick(level, FOG_DITHER(p | 2));
            /* flat walls never take haze level 1: the sky uses brick's two entries there (tools/sky_palette.py) */
            if (level >= WALL_FLAT) { if (even < 2) even = 2; if (odd < 2) odd = 2; }
            if (i < WALL_FOG_COUNT) wall_fog[i][p] = (u16)((even << 6) | (odd << 14) | (level >= WALL_FLAT));
        }
        for (int p = 0; p < 2; p++) {
            int f = fog16(i * 32 + 16);
            fogpair[i][p][0] = (u8)(fog_pick(f, FOG_DITHER(p)) * 2);
            fogpair[i][p][1] = (u8)(fog_pick(f, FOG_DITHER(p | 2)) * 2);
        }
    }
}

/* The depth buffers and visibility list are private to the renderer. None
   of this work writes to either video page, so it can precede the flip. */
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void prepare_columns(void)
{
#if defined(NEWMAP) && !defined(HOST)
    extern void reset_columns(u8 *, u32 *, u8 *);
    _Static_assert(SCR_W == 120 && SCR_H == 160, "reset_columns dimensions");
    reset_columns(col_ymax,col_wiz,col_gfl);

#else
    /* Clear both columns of a pair with one aligned word store. */
    const u16 bottoms = SCR_H*0x101u;
    for (int i = 0; i < SCR_W; i+=2) {
        __builtin_memcpy(&col_ymax[i],&bottoms,2);
        col_wiz[i] = col_wiz[i+1] = 0;
    }
#ifndef NEWMAP
    cols_left = SCR_W;
#endif
#ifdef NEWMAP
    __builtin_memset(col_gfl, 255, sizeof col_gfl);
    for (int i = 0; i < SCR_W; i+=2) {
        col_liz[i] = col_liz[i+1] = 0;
    }
    for (int y = ytop; y <= SCR_H; y++) gtog[y][0] = gtog[y][1] = gtog[y][2] = gtog[y][3] = 0;
#else
    for (int i = 0; i < SCR_W; i++) col_gfl[i] = SCR_H;
#endif
#endif
#ifdef NEWMAP
    visible_count = bld_list();
#endif
}

/* per-frame set-up that needs only the camera: run while the last frame waits for its flip (gba_main.c) */
__attribute__((section(".romcode"))) void render_prep(const Camera *cam, const Sprite *spr, int nspr)
{
    C = cam;
#ifdef HILL_RENDERONLY
    static Camera cc; cc = *cam; cc.h += cam_ground(cc.x, cc.y); C = &cc;   /* test: flat physics, hilly picture */
#endif
#ifdef HILLS
#ifdef CACHE_CITY
    check_city();
    if (reuse_city) { PREPARE_SPRITES(spr, nspr); return; }
#endif
    hill_prep();
#endif
    prepare_columns();
    PREPARE_SPRITES(spr, nspr);
}
#if defined(NEWMAP) && !defined(HOST)
#define FB_FLIP_WAIT() do { if (fb_early) fb_flip_wait(); } while (0)
#else
#define FB_FLIP_WAIT() do { } while (0)
#endif
__attribute__((THUMB_FN, section(".romcode"))) void render_frame(u16 *fb, const Camera *cam, const Sprite *spr, int nspr)   /* what it calls returns with bx */
{
#ifndef HILL_RENDERONLY
    C = cam;
#endif
    FB = fb;
#ifdef CACHE_CITY
    if (reuse_city) {
        FB_FLIP_WAIT();
        sky_rows = clear_sky[sky_page()];
        sky_heading[sky_page()] = 0;
        copy_city(ol_buf, fb, 0, SCR_W * SCR_H * 2);
        draw_sprites(spr);
        return;
    }
#endif
    draw_buildings();
    FB_FLIP_WAIT();
    COVER_SPR(spr);
    draw_ground();
    draw_sky();
#ifdef CACHE_CITY
    if (save_city) {                          /* a quarter a frame (v2.36): all at once took 55 scanlines, a hitch at every stop */
        copy_city(fb, ol_buf, backdrop_valid * (SCR_W * SCR_H / 2), (backdrop_valid + 1) * (SCR_W * SCR_H / 2));
        backdrop_valid++;
    }
#endif
    draw_sprites(spr);
}
