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
static struct { u8 ymax[SCR_W], gfl[SCR_W]; } cols_ __attribute__((aligned(4)));   /* together: vfill.s wall_span reaches both from one register */
#define col_ymax cols_.ymax
#define col_gfl cols_.gfl                       /* first row of ground below the nearest wall, 255 = none recorded yet */
#else
static u8 col_ymax[SCR_W] __attribute__((aligned(4)));
#endif
/* Inverse depth (bits 9..31), guard rail present (8), first
   visible wall row (0..7). An ordinary sprite column needs just one
   load. The nearest projected depth is below 2^21 at NEARZ = 8. */
static u32 col_wiz[SCR_W];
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
EWRAM_BSS static s16 col_ltop[SCR_W];   /* EWRAM: only guard rails and sprite columns read them */
EWRAM_BSS static s32 col_liz[SCR_W];   /* the nearest low wall (guard rail) in front of the nearest tall wall: things behind it show above it */
static int wall_low;         /* draw_buildings: the wall being drawn is a guard rail */
EWRAM_BSS static u32 gtog[SCR_H + 1][4];   /* ground rows: per row, the columns where ground starts or stops (even/odd column, pair word) */
static int last_toggle;
#define GTOG(y, x) (gtog[y][((x) & 1) * 2 + ((x) >> 6)] ^= 1u << (((x) >> 1) & 31))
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
EWRAM_BSS static u16 wall_fog[WALL_FOG_COUNT][2];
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
EWRAM_BSS static u8 hz_of[256];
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
static EWRAM_BSS WallStyle wall_styles[sizeof tex_styles / sizeof tex_styles[0]];
_Static_assert(offsetof(WallTile, columns) == 4 && offsetof(WallTile, shu) == 0 && offsetof(WallTile, pixels) == 8, "wallcol.s tile layout");
_Static_assert(offsetof(WallStyle, gr) == 16 && offsetof(WallStyle, co) == 48, "wallcol.s style layout");
#endif
typedef struct { const WallStyle *TS; int H, camh, seed; int bay, shu, kmax; const WallTile *Tst; int gb; const WallTile *Tgr; int hint; } WallK;   /* bay..Tst: storey tile of the last bay */
#ifndef HOST
_Static_assert(offsetof(WallK, H) == 4 && offsetof(WallK, bay) == 16 && offsetof(WallK, Tst) == 28 && offsetof(WallK, Tgr) == 36 && offsetof(WallK, hint) == 40
               && HORIZON == 80, "wallcol.s");
void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt0, int mv, int tu);   /* wallcol.s */
#else
static __attribute__((noinline)) void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt, u32 dvt0, int v, int row, int tu)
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
            {   /* skip storeys wholly above row cr: height at row cr from units per row (= dvt0 * 1.6) */
                int hcr = camh + (int)(((s64)(HORIZON - cr) * (s64)dvt0 * 26215) >> 30);
                int k1 = shu == 56 ? ((hcr - 64) * 1171) >> 16 : (((hcr - 64) >> 1) * 1171) >> 16;
                if (hcr >= 64 && k1 + 1 < k) k = k1 + 1;
            }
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
        if (end > last_toggle) last_toggle = end;
    }
}
#endif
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
    if (sx0 > sx1) {
        int t;
        t = sx0; sx0 = sx1; sx1 = t; t = x0; x0 = x1; x1 = t;
        t = z0; z0 = z1; z1 = t;     t = u0; u0 = u1; u1 = t;
    }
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
#if defined(NEWMAP) && !defined(HOST)
    WallK K = { &wall_styles[style], H, camh, seed, -1, 0, 0, 0, -1, 0, -1 };
    _Static_assert(WALL_FOG_COUNT == 68, "wall_span fog limit");
    extern void wall_span(int,int,int,int,int,int,int,WallK *,int,int,int,int,int,
                          u8 *,u8 *,u32 *,const u16 *,u16 *,int,s32 *,s16 *);
    if (fb_early) {                                  /* the last frame's page is still on screen: only rows the beam has passed */
        /* the largest iz of any column: the ends, and the first and last column as wall_span steps them (a wall seen
           edge-on has a rounded step that overshoots its own end by up to 2x; found by a soak test, v2.33) */
        int m = iz0 > iz1 ? iz0 : iz1, e = iz + (c1 - 1 - c0) * izstep; if (m < 64) m = 64;
        if (m < iz) m = iz; if (m < e) m = e;
        fb_row_wait(HORIZON + ((camh * m) >> 16));
    }
    wall_span(c0,iz,uz,oc16,izstep,uzstep,doc,&K,c1,L,light*0x10100,WPAL(mat,0,light),
              wall_low,col_ymax,col_gfl,col_wiz,&wall_fog[0][0],FB,hc,col_liz,col_ltop);
#else
    int ua = 0, ub = 0, blk = -1, cstart = 0;
    u32 dva = 0, dvb = 0; int izb_last = -1;             /* dvb = K / izb_last: reused when the next block starts there */

    WallK K = { &wall_styles[style], H, camh, seed, -1, 0, 0, 0, -1, 0, -1 };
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
            if (g0 <= ym) { GTOG(g0, c); GTOG(ym + 1, c); if (ym+1 > last_toggle) last_toggle = ym+1; }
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
#ifndef HOST
        tex_column(&K, col + rs * SCR_W, rs, re, izc, dvt, fog | (light * 0x10100), (u * 5) >> 3);
#else
        /* wallcol.s .Lchoose: the vertical mip from texels a row, the horizontal level from texels a column */
        const int fl = fog >> 6 & 3; int du4 = ub - ua; if (du4 < 0) du4 = -du4;
        if (fl && dvt < 65537u) dvt = 2684354560u / (u32)izc;      /* a grazing wall's clamped end: its actual depth */
        const u32 dvt0 = dvt; int mip = 0;
        if (dvt <= 0x10000 && !fl) { if (dvt == 0x10000) dvt--; dvt <<= 1; }
        else { mip = 1 + ((dvt >> 1) > 0x10000) + ((dvt >> 2) > 0x10000); dvt >>= mip; }
        const int du = du4 >> mip, row = mip * 4 + (du >= 10) + (du >= 22) + (du >= 44);
        tex_column(&K, col + rs * SCR_W, rs, re, izc, dvt, dvt0, (light * 4 + fl) * 4 + mip, row, (u * 5) >> 3);
#endif
    }
#endif
}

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
#define NEAR_CODE __attribute__((section(".fast3"), target("thumb"), noinline))
#endif
enum { LIST_MOVE = 128, LIST_FAR = LIST_MOVE * 3 / 2, LIST_OFF = 182, LIST_W = 76 };   /* 182 = 128 * sqrt 2, rounded up */
EWRAM_BSS static struct { int x, y, c, s, n; u16 id[MAX_BUILDINGS]; } nearby;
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
    _Static_assert(NM_N_BLDS < 65536, "nearby.id");
    nearby.n = nv; nearby.x = cx; nearby.y = cy; nearby.c = C->c; nearby.s = C->s;
}
static __attribute__((noinline)) int bld_list(void)
{
    const int cx = C->x, cy = C->y;
    if ((unsigned)(cx - nearby.x + LIST_MOVE) > 2u * LIST_MOVE || (unsigned)(cy - nearby.y + LIST_MOVE) > 2u * LIST_MOVE ||
        nearby.c * C->c + nearby.s * C->s < 16312 * 16384) near_list();      /* cos 5.4 degrees */
    int nv = 0;
    visk[0] = 0;
    /* Inward normals for the two side planes */
    const int lx = (62*C->c + FX*C->s) >> 4, ly = (62*C->s - FX*C->c) >> 4;
    const int rx = (62*C->c - FX*C->s) >> 4, ry = (62*C->s + FX*C->c) >> 4;
    const u16 *id = nearby.id, *end = id + nearby.n;
    while (id < end) {
        const int i = *id++;
        const NmBld *b = &nm_blds[i];
        /* Two aligned ROM reads cover the entire bounding box. Keep
           each axis in registers for both distance and projection. */
        u32 lo, hi;
        __builtin_memcpy(&lo, __builtin_assume_aligned(&b->x0,4),4);
        __builtin_memcpy(&hi, __builtin_assume_aligned(&b->x1,4),4);
        int x0 = lo & 65535, y0 = lo >> 16, x1 = hi & 65535, y1 = hi >> 16;
        x0 -= cx; x1 -= cx; y0 -= cy; y1 -= cy;
        /* Maximum dot product of the whole AABB with each normal.
           The margin covers the two truncated coefficients plus
           the final camera-space rounding. */
        if (lx*(lx < 0 ? x0 : x1) + ly*(ly < 0 ? y0 : y1) < -160000 ||
            rx*(rx < 0 ? x0 : x1) + ry*(ry < 0 ? y0 : y1) < -160000) continue;
        int ax = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0;
        int ay = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
        int d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
        if (d > FARZ) continue;
        u32 *q = visk + ++nv, k1;                        /* visk[0] is the zero sentinel */
        const u32 key = ((u32)d << 20) | (u32)i;
        while ((k1 = q[-1]) > key) { *q = k1; q--; }
        *q = key;
    }
#ifdef CHECK_NEAR                                    /* PC tests: the same count as a search of the whole map */
    {   int all = 0;
        for (int i = 0; i < NM_N_BLDS; i++) {
            const NmBld *b = &nm_blds[i];
            const int x0 = b->x0 - cx, x1 = b->x1 - cx, y0 = b->y0 - cy, y1 = b->y1 - cy;
            int ax = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0, ay = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
            if ((ax > ay ? ax + (ay >> 1) : ay + (ax >> 1)) > FARZ) continue;
            if (lx*(lx < 0 ? x0 : x1) + ly*(ly < 0 ? y0 : y1) < -160000 || rx*(rx < 0 ? x0 : x1) + ry*(ry < 0 ? y0 : y1) < -160000) continue;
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
static int bld_list(void);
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
static __attribute__((noinline)) void draw_buildings(void)
{
    const int cx = C->x, cy = C->y;
    int nv = visible_count;
#ifndef HOST
    /* what next_open (vfill.s) needs, in this order */
    struct OpenArgs { int cx2, cy2, c, s, ac, as; const u8 *boxes; int dh; const u8 *top; } a = {
        2 * cx, 2 * cy, C->c, C->s, __builtin_abs(C->c), __builtin_abs(C->s), (const u8 *)nm_blds + 16, href - C->h, col_ymax };
    _Static_assert(sizeof(NmBld) == 56 && __builtin_offsetof(NmBld, x0) == 16 && __builtin_offsetof(NmBld, h) == 48, "next_open");
    extern const u32 *next_open(const u32 *, const struct OpenArgs *);
    visk[nv + 1] = ~0u;
#endif
    {
    for (const u32 *v = visk + 1; ; v++) {
#ifndef HOST
        if (!hills_frame) v = next_open(v, &a);
#endif
        if (v > visk + nv) break;
        int bi = (int)(*v & 0xFFFFF);
        const NmBld *b = &nm_blds[bi];
        int qx[4], qz[4];                                /* the corners in camera space (the faces' end points) */
#ifdef HOST
#pragma clang loop unroll(disable)
        for (int q = 0; q < 4; q++) to_cam(b->x[q], b->y[q], &qx[q], &qz[q]);
#else
        extern void project_quad(const NmBld *, const Camera *, int *, int *);
        project_quad(b, C, qx, qz);
#endif
#ifndef HOST
        extern int quad_base(const int *, const int *, const s16 *, int, int, const u8 *);
        int BB = quad_base(qx,qz,hills_frame ? hp_tab : 0,href,b->h-C->h,col_ymax);
        if (BB == 32768) continue;
#else
        /* Keep the exact near-plane decision before clipping an edge
           that crosses the eye. Fully forward faces clip in screen space. */
        if (qz[0] < NEARZ || qz[1] < NEARZ || qz[2] < NEARZ || qz[3] < NEARZ) {
            unsigned outside = 7;
#pragma clang loop unroll(disable)
            for (int q = 0; q < 4; q++) {
                if (qz[q] >= NEARZ) outside &= ~1u;
                if (qx[q]*FX <= qz[q]*62) outside &= ~2u;
                if (-qx[q]*FX <= qz[q]*62) outside &= ~4u;
            }
            if (outside) continue;
        }
#ifdef HILLS
        int BB = href;                                   /* hills: the lowest profile height under its corners */
        if (hills_frame) {
            BB = 0x7fff;
#pragma clang loop unroll(disable)
            for (int q = 0; q < 4; q++) {
                int zz = qz[q];
                if (zz < 0) zz = 0; if (zz > 4095) zz = 4095;
                const s16 *hp = hp_tab + (zz >> 8);
                int h = hp[0] + (((hp[1] - hp[0]) * (zz & 255)) >> 8);
                if (h < BB) BB = h;
            }
        }
#else
        const int BB = b->base;
#endif
        if (qz[0] >= NEARZ && qz[1] >= NEARZ && qz[2] >= NEARZ && qz[3] >= NEARZ) {
            /* every corner in front: hidden in every column it spans? Each face's own test in draw_wall
               looks at a part of these columns against a top no higher than the building's highest
               corner top, with the same sums, so it would fail too */
#ifdef HILLS
            const int hc = b->h - (C->h - BB);
#else
            const int hc = b->h - C->h;
#endif
            int sl = 0x7fffffff, sr = -0x7fffffff, ytmin = 0x7fffffff;
#pragma clang loop unroll(disable)
            for (int q = 0; q < 4; q++) {
                int z = qz[q] > 4095 ? 4095 : qz[q], iz = recip_z[z];
                int sx = (60 << 8) + (int)(((s64)qx[q] * iz) >> 9);
                if (sx < sl) sl = sx;
                if (sx > sr) sr = sx;
                int yt = HORIZON - ((hc * iz) >> 16);
                if (yt < ytmin) ytmin = yt;
            }
            int c0 = (sl + 127) >> 8, c1 = (sr + 127) >> 8;
            if (c0 < 0) c0 = 0;
            if (c1 > SCR_W) c1 = SCR_W;
            if (ytmin < 0) ytmin = 0;
            int c = c0;
            while (c < c1 && col_ymax[c] <= ytmin) c++;
            if (c >= c1) continue;
        }
#endif
        for (int e = 0; e < 4; e++) {
            if ((cx - b->x[e]) * b->nx[e] + (cy - b->y[e]) * b->ny[e] <= 0) continue;   /* camera behind this face */
            if (b->flags & (16 << e)) continue;                                        /* a guard rail's end where the next piece joins */
            int e1 = (e + 1) & 3, xa = qx[e], za = qz[e], xb = qx[e1], zb = qz[e1], L = b->len[e];
            int nx = b->nx[e] < 0 ? -b->nx[e] : b->nx[e], ny = b->ny[e] < 0 ? -b->ny[e] : b->ny[e];
            wall_low = b->flags & 2;
            draw_wall(xa, za, 0, xb, zb, L, L, b->h, BB, b->mat, b->wmat, ny > nx, bi * (3 + 2 * e), b->style);
        }
    }
    }
    wall_low = 0;
}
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
EWRAM_BSS static u8 fogpair[128][2][2];                  /* palette fog offsets [z>>5][column parity][row parity] */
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
/* Index by signed lat >> 17 within +/-32 m, biased by 256. The two
   verges use 0xF0 (lat >= 0) and 0xF1 (lat < 0). Road cells lie
   within about 15 m of their segment's centre line (gen_map.py build_vector), so no clamp is needed. */
EWRAM_BSS u8 nm_zs[2][5][512];
EWRAM_BSS u8 road_detail[5][2048];
/* nm_pal8: palette bases [background code & 7] (0..6), [7] asphalt, [8] yellow line, [9] white line */
u8 nm_pal8[16];
/* nm_shadow: the colour a ground palette index takes in a building's shadow (same fog step). The palette
   has no spare entries, so each material borrows a darker existing one (about 3/4 of the brightness). */
EWRAM_BSS u8 nm_shadow[256];
#ifndef HOST
/* The assembly forms 384-wide tile indices and uses one base address. */
_Static_assert(NM_NC == 48 && NM_OFF_GROUND_DATA - NM_OFF_GROUND_INDEX == 0x48000, "nmrun.s ground layout");
#endif
#include "nmzones.h"
__attribute__((section(".romcode"))) static void nm_zones_init(void) { nm_zone_build(nm_zs, road_detail, nm_pal8, nm_shadow, 0); }
/* the palette base of a background or junction cell code */
#ifdef HOST
#define NM_ROM_THUMB
#define NM_FAST3
#else
#define NM_ROM_THUMB __attribute__((section(".romcode"), THUMB_FN))
#define NM_FAST3 __attribute__((section(".fast3"), THUMB_FN))
#endif
static __attribute__((noinline)) NM_FAST3 u32 nm_bg(int c, u32 u, u32 v)   /* exposed single pixels only: Thumb in VRAM (GAP3) */
{
    if (c == NM_JUNCTION) return nm_cell_pal(u >> 16, v >> 16);    /* asphalt, or its shade colour in a building's shadow */
    c &= 7;
    if (c == 4) return nm_pal8[4] + (((u + v) >> 22) & 1);    /* golf fairway: diagonal mowing stripes, 4 m */
    return nm_pal8[c];                                        /* even: two shades in 2 m cells read as stripes and paving */
}
/* the zone table of a segment for a row's detail level: the class's table, or (a street in a building's
   shadow) its shaded copy from zones.bin (tools/make_zones.c) */
static inline const u8 *nm_ztab(const NmSeg *s, int lanes)
{
    int var = nm_segx[s - nm_segs].var;
    if (var) return NM_ZONES + ((const u32 *)NM_ZONES)[var * 4 + lanes];
    if (lanes >= 2) return NM_ZONES + ((const u32 *)NM_ZONES)[(NM_N_ZVAR + 1 + s->cls) * 4 + lanes];
    return nm_zs[lanes][s->cls] + 256;
}
typedef struct { const NmSeg *s; s32 lat, lon, dlat, dlon; const u8 *zt; u8 sb[2]; u8 xw, far; s32 shlo, shhi, la, lb, aw; s32 A, B; const u16 *p0; } NmSegRun;
/* near pair rows: the row below's map point minus this row's, as u32 sums: Du at the pixel at u16 address
   index i is nm_d1[0] + i * nm_d1[2] (likewise v with [1], [3]). Set by draw_ground (nm_row1). */
u32 nm_d1[4];
/* the row below's lat offset at pixel p (A) and per column (B): nmrun.s .Lsegnew does the same sums */
static inline __attribute__((always_inline)) void nm_seg_pair(NmSegRun *R, const u16 *p)
{
    u32 i = (u32)((unsigned long)p >> 1);
    s32 du = (s32)(nm_d1[0] + i * nm_d1[2]) >> 6, dv = (s32)(nm_d1[1] + i * nm_d1[3]) >> 6;
    int tx = R->s->tx, ty = R->s->ty;
    R->p0 = p;
    R->A = (s32)((u32)du * (u32)-ty + (u32)dv * (u32)tx) >> 8;
    R->B = (s32)((u32)((s32)nm_d1[2] >> 6) * (u32)-ty + (u32)((s32)nm_d1[3] >> 6) * (u32)tx) >> 8;
}
/* set up a segment at map point (u, v) for steps (su, sv) */
static inline __attribute__((always_inline)) void nm_seg_setup(NmSegRun *R, const NmSeg *s, u32 u, u32 v, u32 su, u32 sv, int lanes)
{
    s32 dx = (s32)(u - ((u32)s->mx << 16)), dy = (s32)(v - ((u32)s->my << 16));
    int tx = s->tx, ty = s->ty;
    R->s = s;
    R->lat = (s32)(((s64)dx * -ty + (s64)dy * tx) >> 14);
    R->lon = (s32)(((s64)dx * tx + (s64)dy * ty) >> 14) + ((s32)s->s0 << 16);
    R->dlat = (s32)(((s64)(s32)su * -ty + (s64)(s32)sv * tx) >> 14);
    R->dlon = (s32)(((s64)(s32)su * tx + (s64)(s32)sv * ty) >> 14);
    R->zt = nm_ztab(s, lanes);
    {   /* crosswalk pieces (gen_map.py street_details): the band starts LA (end a) and LB (end b) in lon */
        const NmSegX *x = &nm_segx[s - nm_segs];
        R->xw = (x->xwa != 0) | (x->xwb != 0) << 1;
        R->far = (R->dlat < 0 ? -R->dlat : R->dlat) >= (1 << 19);
        R->la = (s32)(((u32)(s->s0 - s->hl) << 16) + ((u32)x->xwa << 18));
        R->lb = (s32)(((u32)(s->s0 + s->hl) << 16) - ((u32)x->xwb << 18));
        R->aw = (s->w8 << 17) - (3 << 17);
        R->shlo = 0x7fffffff; R->shhi = -0x7fffffff;
        if (x->var) { const NmZVar *z = &nm_zvar[x->var - 1]; R->shlo = z->lo << 18; R->shhi = z->hi << 18; }
    }
    R->sb[0] = (u8)nm_bg(s->side1, u, v); R->sb[1] = (u8)nm_bg(s->side0, u, v);   /* [0]: lat >= 0, [1]: lat < 0 (side0) */
}
static inline __attribute__((always_inline)) u32 nm_seg_px(const NmSegRun *R, int z, const u16 *p)
{
    if (z < 0xF0) return z & 127;
    if (z < 0xF2) return R->sb[z - 0xF0];
    if (z >= 0xF6) {                                        /* beside a lane divider (near pair rows): .Lfringe */
        s32 d = R->A + (s32)(p - R->p0) * R->B;
        int k = z - 0xF6, sh = k & 1;
        if (d < 0) d = -d;
        if (d < ((k | 1) << 16)) return nm_pal8[13 + sh * 2];
        z = 0xF3 + sh * 2;
    }
    return nm_pal8[z - 0xF2 + 8 + ((R->lon >> 21) & 4)];   /* 8 m on, 8 m off */
}
/* crosswalks and stop lines (crosswalk pieces only): the paint colour of the pixel at column parity odd, or -1 */
#define XW_LEN (3 << 20)
#define XW_GAP (39 << 14)
#define XW_STOP (40 << 14)
static inline __attribute__((always_inline)) int nm_xwalk(const NmSegRun *R, int odd)
{
    s32 lat = R->lat, alat = lat < 0 ? -lat : lat;          /* the same steps as .Lpaint in nmxw.s; -1: no paint */
    if (alat >= R->aw) return -1;
    int white = -1;
    for (int e = 0; e < 2 && white < 0; e++) {
        if (!((R->xw >> e) & 1)) continue;
        s32 d = e ? (s32)((u32)R->lb - (u32)R->lon) : (s32)((u32)R->lon - (u32)R->la);
        if ((u32)d < (u32)XW_LEN) white = R->far ? 0 : !(lat & (1 << 20));       /* zebra stripes 1 m; none on far rows */
        else if ((u32)(d - XW_LEN - XW_GAP) < (u32)XW_STOP && (e ? lat < -(1 << 18) : lat > (1 << 18))) white = 1;
    }
    if (white <= 0) return -1;
    return lat >= R->shlo && lat <= R->shhi ? nm_pal8[11] : nm_pal8[9];
}
/* the cell code at map point (u, v) and, for a segment cell, its segment */
static inline __attribute__((always_inline)) int nm_cell_uv(u32 u, u32 v, const NmSeg **sp)
{
    int c = nm_cell(u >> 16, v >> 16);
    if (c < NM_JUNCTION) *sp = nm_seg_of(c);
    return c;
}
#if defined(HOST) || defined(NM_C)
/* pixels p..e-1 of one row (the PC build; nmrun.s on the GBA draws the same picture).
   A pixel takes the colour of the 2 m cell under it; in a road segment's cells the colour comes from
   the segment's zone table at the pixel's lateral position, kept by one add per pixel. */
#ifdef NM_C
__attribute__((section(".romcode")))      /* the reference build: no IWRAM room for it */
#endif
static void nm_run(u16 *p, u16 *e, u32 u, u32 v, u32 su, u32 sv, u32 pp, int lanes)
{
    u32 cu = ~u, cv = v, cb = 0, cb1 = 0;
    int mode = 0;                                       /* 0: background colour cb, 1: segment */
    const int pair = pp >> 31;                          /* near pair rows: also write the row below */
    if (pair) pp = 0;
    NmSegRun R; R.s = 0; R.lat = R.lon = R.dlat = R.dlon = 0;
    for (; p < e; p++, u += su, v += sv, R.lat += R.dlat, R.lon += R.dlon, pp = ROR16(pp)) {
        if (((u ^ cu) | (v ^ cv)) >= (1u << 21)) {
            cu = u; cv = v;
            const NmSeg *s = 0;
            int c = nm_cell_uv(u, v, &s);
            if (c >= NM_JUNCTION) { mode = 0; cb = nm_bg(c, u, v) * 0x0101; }
            else { mode = 1; if (s != R.s) { nm_seg_setup(&R, s, u, v, su, sv, lanes); if (lanes >= 2) nm_seg_pair(&R, p); } }
        }
        cb1 = 0x10000;                                  /* none: the row below copies this one */
        if (mode) {
            int zone = R.zt[R.lat >> (lanes >= 2 ? 15 : 17)];
            cb = nm_seg_px(&R, zone, p) * 0x0101;
            if (zone >= 128 && zone < 240) {            /* an edge: both pixels (.Ldet1e/o), and in pair rows the row below (.Ldetail) */
                const int sh = lanes >= 2 ? 15 : 17;
                int q = R.dlat >> 2, c0 = R.zt[(R.lat-q)>>sh], c1 = R.zt[(R.lat+q)>>sh];
                if (c0 >= 0xF0) c0 = zone;
                if (c1 >= 0xF0) c1 = zone;
                c0 &= 127; c1 &= 127;
                cb = c0 | c1 << 8;
                if (pair) {
                    s32 l1 = R.lat + R.A + (s32)(p - R.p0) * R.B;
                    int d0 = R.zt[(l1-q)>>15], d1 = R.zt[(l1+q)>>15];
                    if (d0 >= 0xF0) d0 = c0;
                    if (d1 >= 0xF0) d1 = c1;
                    cb1 = (d0 & 127) | (d1 & 127) << 8;
                }
            }
            if (R.xw) { int w = nm_xwalk(&R, ((unsigned long)p >> 1) & 1); if (w >= 0) cb = (u32)w * 0x0101; }
        }
        p[0] = (u16)(cb + pp);
        if (pair) p[SCR_W] = (u16)(cb1 < 0x10000 ? cb1 : cb);
    }
}
#endif
#ifndef HOST
/* nmrun.s keeps this state on its stack */
typedef struct {
    const NmSeg *seg;
    s32 lat0, dlat; u16 *p0; s32 lon0, dlon; const u8 *zt; u8 sb[2], ok, lanes;
} NmRS;
_Static_assert(offsetof(NmRS, p0) == 12 && offsetof(NmRS, zt) == 24 &&
               offsetof(NmRS, sb) == 28 && offsetof(NmRS, lanes) == 31 && sizeof(NmRS) == 32, "nmrun.s NmRS");
void nm_run_a(u16 *p, u16 *e, u32 u, u32 v, u32 su, u32 sv, u32 pp, u32 lanes);
#ifndef NM_C
#define nm_run(p, e, u, v, su, sv, pp, lanes) nm_run_a(p, e, u, v, su, sv, pp, lanes)
#endif
#endif
#ifdef HOST
#undef nm_run
#endif
static inline __attribute__((always_inline)) int nm_px(u32 u, u32 v, int lanes)
{
    const NmSeg *s = 0;
    int c = nm_cell_uv(u, v, &s);
    if (c >= NM_JUNCTION) return (int)nm_bg(c, u, v);
    /* A single exposed pixel needs no stepping. Only dashed lines need
       distance along the road, and only verges need a background shade. */
    s32 dx = (s32)(u - ((u32)s->mx << 16)), dy = (s32)(v - ((u32)s->my << 16));
    int tx = s->tx, ty = s->ty;
    /* 32-bit products (this runs as Thumb, which has no long multiply): dx, dy >> 11 keeps each under 2^29 */
    s32 ex = dx >> 11, ey = dy >> 11;
    s32 lat = (ex * -ty + ey * tx) >> 3;
    int z = lanes < 2 ? nm_ztab(s, lanes)[lat >> 17] : nm_zs[lanes][s->cls][256 + (lat >> 17)];
    if (z < 0xF0) return z & 127;
    if (z < 0xF2) return nm_bg(z == 0xF0 ? s->side1 : s->side0, u, v);
    u32 lon = (u32)((ex * tx + ey * ty) >> 3) + ((u32)s->s0 << 16);
    return nm_pal8[z - 0xF2 + 8 + ((lon >> 21) & 4)];
}
static void gen_span(u16 *row, int x, int x1, int gu, int gv, int su, int sv, int fe, int fo, int lanes)
{
    u32 pe = (u32)fe * 0x0101, po = (u32)fo * 0x0101;
    u32 pp = (x & 1) ? po | (pe << 16) : pe | (po << 16);
    nm_run(row + x, row + x1, (u32)gu << 3, (u32)gv << 3, (u32)su << 3, (u32)sv << 3, pp, lanes);
}
/* z: past FRINGE_Z the zone tables carry the lane line fringe (nmzones.h NZ_FRW): nearer, lines never break up */
#define FRINGE_Z 192
static void gen_span2(u32 *dst, int n, int gu, int gv, int su, int sv, int z)
{
    /* All paired spans have z < 448. Even the far edge of the last
       depth bin is inside the 480-unit fog start. The ARM loop writes
       both scanlines directly and uses bit 31 as a two-row flag. */
#if defined(HOST) || defined(NM_C)
    nm_run((u16 *)dst, (u16 *)dst + 2*n, (u32)gu << 3, (u32)gv << 3, (u32)su << 3, (u32)sv << 3, 0x80000000u, z < FRINGE_Z ? 2 : 3);
#else
    nm_run_a((u16 *)dst, (u16 *)dst + 2*n, (u32)gu << 3, (u32)gv << 3, (u32)su << 3, (u32)sv << 3, 0x80000000u, z < FRINGE_Z ? 2 : 3);
#endif
}
#ifdef HOST
static __attribute__((noinline)) int ground_base(int gu, int gv, int lanes) { return nm_px((u32)gu << 3, (u32)gv << 3, lanes); }
#else
/* single exposed pixels (a few dozen a frame): Thumb in a VRAM gap, out of IWRAM */
FAST_CODE(2) static __attribute__((THUMB_FN)) int ground_base(int gu, int gv, int lanes) { return nm_px((u32)gu << 3, (u32)gv << 3, lanes); }
#endif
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

/* index of the single set bit of x (de Bruijn) */
static inline int ctz32(u32 x)
{
    static const u8 tab[32] = { 0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
                                31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9 };
    return tab[(x * 0x077CB531u) >> 27];
}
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
    int same = seen && C->x == last.x && C->y == last.y && C->c == last.c &&
               C->s == last.s && C->h == last.h && C->gh == last.gh &&
               bottom == ground_bottom;
    reuse_city = same && backdrop_valid >= 4;
    save_city = same && backdrop_valid < 4;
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
/* new map: floor-cast row by row into every pixel not covered by a wall. A column can show ground in
   several row ranges (below its nearest wall, above a guard rail lower than the eye, between two walls),
   so the ground columns of each row are kept as bit masks of even and odd columns (L, R: pairs 0..31 in
   word 0, 32..59 in word 1), flipped where a range starts or stops (gtog, filled in draw_wall and here). */
/* near pair rows: the row below's map point minus row y's (nm_d1), in nm_run's units (texel 16.16 << 3) */
static inline __attribute__((always_inline)) void nm_row1(const u16 *row, int z, int z1, int du0, int dv0, int ddu, int ddv)
{
    u32 Du = (u32)(((z1 * du0) >> 3) - ((z * du0) >> 3)) << 3, Dv = (u32)(((z1 * dv0) >> 3) - ((z * dv0) >> 3)) << 3;
    u32 Dsu = (u32)(((z1 * ddu) >> 3) - ((z * ddu) >> 3)) << 3, Dsv = (u32)(((z1 * ddv) >> 3) - ((z * ddv) >> 3)) << 3;
    u32 i0 = (u32)((unsigned long)row >> 1);
    nm_d1[0] = Du - i0 * Dsu; nm_d1[1] = Dv - i0 * Dsv; nm_d1[2] = Dsu; nm_d1[3] = Dsv;
}
static void draw_ground(void)
{
    const int c = C->c, s = C->s, gy0 = ytop;                  /* gy0: first row with ground */
    const int gu0 = C->x << 13, gv0 = C->y << 13;            /* texel 16.16 */
    const int du0 = (c << 2) + ((s * col_k[0]) >> 14), dv0 = (s << 2) - ((c * col_k[0]) >> 14);   /* units 16.16 per z */
    const int kst = col_k[1] - col_k[0];
    const int ddu = (s * kst) >> 14, ddv = -((c * kst) >> 14);
#ifndef HOST
    extern int ground_limits(const u8 *, const u8 *, u32 *, int, int);
    int last = ground_limits(col_ymax, col_gfl, gtog[0], gy0, last_toggle);
#else
    int last = last_toggle;
    for (int x = 0; x < SCR_W; x++) {
        int ym = col_ymax[x]-1, gf = col_gfl[x];
        if (gf > SCR_H) gf = SCR_H;
        if (gf < gy0) gf = gy0;
        if (ym < gf-1 && gf > last) last = gf;
        if (ym < gy0) { if (gf < SCR_H) GTOG(gf, x); }        /* only below the nearest wall */
        else if (ym >= gf - 1) GTOG(gy0, x);                  /* every row from gy0 */
        else { GTOG(gy0, x); GTOG(ym + 1, x); if (gf < SCR_H) GTOG(gf, x); }   /* above a low wall, and below it */
    }
#endif
    u32 L0 = 0, L1 = 0, R0 = 0, R1 = 0;
    #define FULL0 0xFFFFFFFFu
    #define FULL1 ((1u << (SCR_W / 2 - 32)) - 1)
    for (int y = gy0; y < ground_bottom; y++) {
        L0 ^= gtog[y][0]; L1 ^= gtog[y][1]; R0 ^= gtog[y][2]; R1 ^= gtog[y][3];
        const int z = row_z[y];                       /* hill_prep */
        int gu = gu0 + ((z * du0) >> 3), gv = gv0 + ((z * dv0) >> 3);
        const int su = (z * ddu) >> 3, sv = (z * ddv) >> 3;
        const int lanes = z < 640;
        u16 *row = FB + y * SCR_W;
        if (z < 448 && y + 1 < SCR_H) {        /* near rows: one sample per column, shared by two rows */
            const int y1 = y + 1;
            nm_row1(row, z, row_z[y1], du0, dv0, ddu, ddv);
            u32 *r0 = (u32 *)row;
            const u32 nL0 = L0 ^ gtog[y1][0], nL1 = L1 ^ gtog[y1][1], nR0 = R0 ^ gtog[y1][2], nR1 = R1 ^ gtog[y1][3];
            const u32 f0 = L0 & R0 & nL0 & nR0, f1 = L1 & R1 & nL1 & nR1;   /* all four pixels of the pair are ground */
            if (f0 == FULL0 && f1 == FULL1) {
                gen_span2(r0, SCR_W / 2, gu, gv, su, sv, z);
                /* Once past the final wall edge, all remaining near
                   pairs share this full-width mask, even on hills. */
                if (y+1 >= last) {
                    while (y+2 < ground_bottom && y+3 < SCR_H && row_z[y+2] < 448) {
                        y += 2;
                        int d = row_z[y];
                        nm_row1(FB + y*SCR_W, d, row_z[y+1], du0, dv0, ddu, ddv);
                        gen_span2((u32 *)(FB + y*SCR_W), SCR_W/2,
                                  gu0 + ((d*du0)>>3), gv0 + ((d*dv0)>>3),
                                  (d*ddu)>>3, (d*ddv)>>3, d);
                    }
                }
            }
            else {
                u32 w1x = f1;                              /* word 1, less any run carried over from word 0 */
                for (int wd = 0; wd < 2; wd++) {
                    u32 w = wd ? w1x : f0;
                    while (w) {
                        u32 lb = w & -w, t = w | (lb - 1), nb = (t + 1) & ~t;
                        int i = (wd << 5) + ctz32(lb), j = nb ? (wd << 5) + ctz32(nb) : (wd << 5) + 32;
                        if (!wd && !nb && (w1x & 1)) {     /* the run goes on past pair 31: one span */
                            u32 t1 = w1x, nb1 = (t1 + 1) & ~t1;
                            j = nb1 ? 32 + ctz32(nb1) : 64;
                            w1x &= ~(nb1 - 1);
                        }
                        gen_span2(r0 + i, j - i, gu + su * 2 * i, gv + sv * 2 * i, su, sv, z);
                        w &= ~(nb - lb);
                    }
                }
                for (int wd = 0; wd < 2; wd++) {           /* pairs that are ground in only some of their four pixels */
                    const u32 la = wd ? L1 : L0, ra = wd ? R1 : R0, lb_ = wd ? nL1 : nL0, rb = wd ? nR1 : nR0;
                    u32 w = (la | ra | lb_ | rb) & ~(wd ? f1 : f0);
                    while (w) {
                        u32 bit = w & -w; w &= w - 1;
                        int i = (wd << 5) + ctz32(bit);
                        int gx = gu + su * 2 * i, gy = gv + sv * 2 * i;
                        int b0 = ((la | lb_) & bit) ? ground_base(gx, gy, lanes) : 0;
                        int b1 = ((ra | rb) & bit) ? ground_base(gx + su, gy + sv, lanes) : 0;
                        u32 bb = (u32)b0 * 0x0101u | ((u32)b1 * 0x0101u << 16);
                        u16 *q0 = row + i * 2, *q1 = q0 + SCR_W;
                        if (la & bit) q0[0] = (u16)bb;
                        if (ra & bit) q0[1] = (u16)(bb >> 16);
                        if (lb_ & bit) q1[0] = (u16)bb;
                        if (rb & bit) q1[1] = (u16)(bb >> 16);
                    }
                }
            }
            L0 = nL0; L1 = nL1; R0 = nR0; R1 = nR1;
            y++;
            continue;
        }
        const int fe = fogpair[z >> 5][0][y & 1], fo = fogpair[z >> 5][1][y & 1];
        /* A final unpaired row uses the ordinary span path too. This avoids
           setting up the road segment individually for every pair. */
        const u32 f0 = L0 & R0, f1 = L1 & R1;
        if (f0 == FULL0 && f1 == FULL1) { gen_span(row, 0, SCR_W, gu, gv, su, sv, fe, fo, lanes); continue; }
        u32 rest = f1;
        for (int wd = 0; wd < 2; wd++) {
            u32 w = wd ? rest : f0;
            while (w) {                        /* runs of pairs that are all ground */
                u32 lb = w & -w, t = w | (lb - 1), nb = (t + 1) & ~t;
                int i = (wd << 5) + ctz32(lb), j = nb ? (wd << 5) + ctz32(nb) : (wd << 5) + 32;
                /* Carry a continuous road across the 32-bit mask boundary. */
                if (!wd && !nb && (rest & 1)) {
                    u32 stop = (rest + 1) & ~rest;
                    j = 32 + ctz32(stop);
                    rest &= ~(stop-1);
                }
                gen_span(row, 2 * i, 2 * j, gu + su * 2 * i, gv + sv * 2 * i, su, sv, fe, fo, lanes);
                w &= ~(nb - lb);
            }
            const u32 la = wd ? L1 : L0;
            w = (la | (wd ? R1 : R0)) & ~(wd ? f1 : f0);
            while (w) {                        /* only one column of the pair shows ground */
                u32 bit = w & -w; w &= w - 1;
                int i = (wd << 5) + ctz32(bit);
                int x = (la & bit) ? 2 * i : 2 * i + 1;
                gen_span(row, x, x + 1, gu + su * x, gv + sv * x, su, sv, fe, fo, lanes);
            }
        }
    }
    #undef FULL0
    #undef FULL1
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
static u8 *sky_rows;
int sky_heading[2];
static inline int sky_page(void) { return (unsigned)FB != 0x06000000; }
static inline void sky_damage(int first, int end, int top)
{
    if (top <= HORIZON)
        for (int c = first; c < end; c++)
            if (sky_rows[c] > top) sky_rows[c] = top;
}
#endif
static void draw_sky(void)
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
static u32 skey[65]; EWRAM_BSS static s16 sprx[MAX_SPRITES];   /* depth sort keys (IWRAM: hot) */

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
/* A packed view's column table (v2.37), written out as draw code reads it: offset | top << 16 | end << 24. The
   stream has a byte a column: how far its top and end move from the last column's, or 0xF0 and both. The columns'
   pixels follow each other. Returns where the pixels' codes start. */
#ifdef HOST
static const u8 *car_columns(u32 *d, const u8 *src, int w)
{
    int t = 0, e = 0, rel = 0;
    for (; w; w--) {
        int c = *src++;
        if (c < 0xF0) { t += (c >> 4) - 8; e += (c & 15) - 8; }
        else { t = *src++; e = *src++; }
        *d++ = (u32)(rel | t << 16) | (u32)e << 24;
        if (e > t) rel += e - t;
    }
    return src;
}
#else
extern const u8 *car_columns(u32 *d, const u8 *src, int w);    /* wallcol.s */
#endif
/* Unpack a near car's pixels (tools/car_pack.py; byte-aligned streams, copies can overlap) from src until dst
   reaches stop. Returns where the stream goes on; wallcol.s has the ARM version for the GBA. */
typedef struct { u8 *dst; const u8 *src; } CarStream;
#ifdef HOST
static void car_unpack_to(CarStream *cs, const u8 *stop)
{
    u8 *dst = cs->dst; const u8 *src = cs->src;
    while (dst < stop) {
        unsigned code = *src++;
        if (code <= 120) {
            *dst++ = code == 120 ? 0 : 104 + code;
        } else if (code < 128) {
            unsigned n = code - 119;
            u8 color = dst[-1];
            do { *dst++ = color; } while (--n);
        } else {
            unsigned n = 3 + ((code - 128) >> 2);
            const u8 *ref = dst - (1 + ((code & 3) << 8) + *src++);
            do { *dst++ = *ref++; } while (--n);
        }
    }
    cs->dst = dst; cs->src = src;
}
#else
extern void car_unpack_to(CarStream *cs, const u8 *stop);      /* wallcol.s */
#endif

/* Unpacked near cars (v2.34). The arena is a ring: a new view goes after the last one, past views drawn in the
   last frames (v2.36), and drops whatever it lands on. Golf keeps its overhead picture in the same memory
   (golf.c) and calls car_cache_clear when it is done. */
#define CAR_ROM __attribute__((noinline, section(".romcode")))
#define CAR_SLOTS 24                                /* 32 or 40 only make the searches longer */
#define CAR_ARENA (240 * 192)
#define CAR_JOB 0x80000000u                         /* slot key flag: still being unpacked */
EWRAM_BSS u8 car_arena[CAR_ARENA] __attribute__((aligned(4)));
EWRAM_BSS static struct { u32 key; u16 at, end; u32 used; } car_slot[CAR_SLOTS];
EWRAM_BSS static u16 car_head;
EWRAM_BSS static u32 car_tick;                      /* frames, for car_slot.used */
/* One view at a time is unpacked ahead, a piece a frame and in spare time (car_view, car_unpack) */
EWRAM_BSS static struct { u32 key; int slot, id; unsigned mods; CarStream s; u8 *pixels, *end; } car_job;
CAR_ROM void car_cache_clear(void)
{
    for (int i = 0; i < CAR_SLOTS; i++) car_slot[i].key = 0;
    car_head = 0;
    car_job.key = 0;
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
    /* v3.3: no room beside the views of the last 3 frames? Then beside those of 2, of 1: a truck close by used to push
       out the very view it was showing, and unpacked it again every frame */
    for (unsigned recent = 3; recent; recent--) {
        int wrapped = 0;
        at = car_head;
        for (int i = 0; i < CAR_SLOTS; i++) {
            if (at + need > CAR_ARENA) { if (wrapped++) break; at = 0; i = 0; }
            if (car_slot[i].key && car_tick - car_slot[i].used < recent && car_slot[i].at < at + need && car_slot[i].end > at) { at = car_slot[i].end; i = -1; }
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
    return slot;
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
            CarStream s = { d, car_columns(col, src + 2, w) };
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
    if (i < 0 || i >= PED_DOWN) { i = id - (SPR_NFRAMES - 1 + (spr_frames[PED_PLAYER].off & 0xffff)); per = 41; }
    k = i % per;
    if (i >= 0 && i < 9 * per && k >= PED_IDLE && k < PED_IDLE + 2 * PED_CYCLE)
        wear_next = (u16)(id + (((k - PED_IDLE) & (PED_CYCLE - 1)) == PED_CYCLE - 1 ? 1 - PED_CYCLE : 1));
    const u8 *at = car_arena + car_slot[slot].at;
    *pix = at + 4 * w;
    return (const u32 *)at;
}
/* A sprite frame's columns, and its pixels in *pix. Packed and tuned cars come from the arena. */
CAR_ROM const u32 *car_pixels(int id, unsigned mods, const u8 **pix)
{
    if (id >= CAR_NSETS * CAR_SET_FRAMES && mods >> 8) return wear_pixels(id, mods >> 8, pix);
    const u32 *cent = (const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    const u32 offset = *cent++;
    const u8 *src = spr_pack + (offset & 0x7fffffff);
    const int cols = (offset >> 31) ? 4 * spr_frames[id].w : 0;
    *pix = src;
    mods &= 63;
#ifdef HOST
    if (!mod_data[1]) mods = 0;
#endif
    if (id >= CAR_NSETS * CAR_SET_FRAMES) mods = 0;               /* people and wrecks (v2.40): packed, never tuned */
    if (!mods && !(offset >> 31)) return cent;
    unsigned key = ((id+1) << 8) | mods;
    if (id >= SPR_FINE_PEOPLE || (id >= PED_BOHDAN && id < PED_WOMAN_A)) { fine_shown(id); while (car_job.key == key) car_unpack(32000); }
    int slot = car_find(key);
    if (slot >= 0) {
        const u8 *at = car_arena + car_slot[slot].at;
        *pix = at + cols;
        return cols ? (const u32 *)at : cent;
    }
    unsigned need = car_need(id, offset, src);
    u8 *at = car_arena + car_slot[car_alloc(key, need)].at, *pixels = at + cols;
    if (cols) {
        CarStream s = { pixels, car_columns((u32 *)at, src + 2, cols >> 2) };
        car_unpack_to(&s, pixels + (src[0] | (src[1] << 8)));
        src = pixels;
        cent = (const u32 *)at;
    }
    if (mods) car_tune(pixels, src, id, mods);
    *pix = pixels;
    return cent;
}
/* start unpacking a view a piece at a time (car_unpack) */
CAR_ROM static void car_start(int id, unsigned mods)
{
    u32 offset = *(const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
    const u8 *src = spr_pack + (offset & 0x7fffffff);
    unsigned need = car_need(id, offset, src);
    car_job.key = ((id+1) << 8) | mods; car_job.id = id; car_job.mods = mods;
    car_job.slot = car_alloc(car_job.key | CAR_JOB, need);
    u8 *at = car_arena + car_slot[car_job.slot].at;
    if (offset >> 31) {
        const int w = spr_frames[id].w;
        car_job.s.dst = car_job.pixels = at + 4 * w;
        car_job.end = car_job.pixels + (src[0] | (src[1] << 8));
        car_job.s.src = car_columns((u32 *)at, src + 2, w);
    } else {
        car_job.pixels = at; car_job.s.dst = car_job.end = at + need;
        car_job.s.src = src;
    }
}
_Static_assert(PED_WOMAN_A == PED_BOHDAN + 6 * PED_BLOCK, "story characters");
/* People beside the camera (v2.40): their finest pictures are packed. A walker shows a new one about every second
   frame, so the next step's is unpacked ahead, in time spent waiting for the screen. */
EWRAM_BSS static u16 fine_next[4];
EWRAM_BSS static u8 fine_n;                         /* people drawn from packed pictures in the last frame */
CAR_ROM static void fine_shown(int id)
{
    int i = id - SPR_FINE_PEOPLE;
    if (i < 0) i = (id - PED_BOHDAN) % (2 * PED_BLOCK);    /* a story character (tools/share_columns.py) */
    if ((i >= PED_DOWN && id < SPR_FINE_PEOPLE) || fine_n >= 4) return;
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
        if (car_find((fine_next[i] + 1u) << 8) < 0) { car_start(fine_next[i], 0); return 1; }
    return 0;
}
CAR_ROM static int car_ready(int id, unsigned mods)
{
    u32 offset = *(const u32 *)(spr_pack + ((const u32 *)spr_pack)[id]);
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
#ifndef CAR_LAG
#define CAR_LAG 2                                   /* -1: always at once (tests) */
#endif
EWRAM_BSS static u16 car_shown[64];
CAR_ROM int car_view(int i, int frame, unsigned mods)
{
    const int id = frame & 0x3fff, old = car_shown[i], oid = old & 0x3fff;
    mods &= 63;
    if (old != frame && id < CAR_NSETS * CAR_SET_FRAMES && !car_ready(id, mods) && oid / CAR_SET_FRAMES == id / CAR_SET_FRAMES) {
        int d = (car_heading64(old) - car_heading64(frame)) & 63;
        if (CAR_LAG >= 0 && (d <= CAR_LAG || d >= 64 - CAR_LAG) && car_ready(oid, mods)) {
            if (car_job.key && car_job.id >= CAR_NSETS * CAR_SET_FRAMES) {   /* a walker's next step can wait */
                if (car_slot[car_job.slot].key == (car_job.key | CAR_JOB)) car_slot[car_job.slot].key = 0;
                car_job.key = 0;
            }
            if (!car_job.key) car_start(id, mods);
            return old;
        }
    }
    car_shown[i] = (u16)frame;
    return frame;
}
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
        car_job.s.src = car_job.pixels;
        if (car_job.mods) return 1;
    }
    if (car_job.mods) car_tune(car_job.pixels, car_job.s.src, car_job.id, car_job.mods);
    car_slot[car_job.slot].key = car_job.key;
    car_job.key = 0;
    return 1;
}
CAR_ROM void car_frame_begin(void)
{
    car_tick++;
    if (!car_job.key || car_job.id >= CAR_NSETS * CAR_SET_FRAMES) return;   /* people: only in waiting time */
    int n = (int)(car_job.end - car_job.pixels) >> CAR_SHARE;      /* trucks are up to 14,000 pixels: ready within 2 or 3 frames too */
    car_unpack(n > CAR_STEP ? n : CAR_STEP);
}

/* n / d for the sprite scale divisors (15 distinct f->upx values): an exact multiply by a cached
   reciprocal (Granlund-Montgomery: for n < 2^31 and 2^(l-1) < d <= 2^l, m = ceil(2^(31+l) / d) gives
   floor(n * m / 2^(31+l)) == floor(n / d) for every n). Reciprocals are built with shifts and subtracts. */
typedef struct { u32 m; u32 sh; } UpxRecip;
EWRAM_BSS static UpxRecip upx_rc[512];                /* by divisor (every f->upx is below 512); m == 0: not built yet */
__attribute__((noinline, section(".romcode"))) u32 upx_recip(u32 d, int *sh)   /* ROM: runs once per divisor */
{
    int l = 0; while ((1u << l) < d) l++;
    int e = 31 + l;                                    /* m = ceil(2^e / d) by long division */
    unsigned long long q = 0; u32 r = 0;
    for (int b = e; b >= 0; b--) { r = (r << 1) | (b == e); if (r >= d) { r -= d; q |= 1ull << b; } }
    if (r) q++;
    *sh = e;
    return (u32)q;
}
static inline u32 upx_div(u32 n, u32 d)
{
    while (d >= 512) { n >>= 1; d >>= 1; }             /* only the half sizes: exact doubles, so the quotient is the same */
    UpxRecip *c = &upx_rc[d];
    if (!c->m) { int sh; c->m = upx_recip(d, &sh); c->sh = (u32)sh; }
    return (u32)(((unsigned long long)n * c->m) >> c->sh);
}
void sprcol1(u16 *p, int n, const u8 *s, u32 v, u32 inv);              /* vfill.s */
void sprcol2(u16 *p, int n, const u8 *sa, const u8 *sb, u32 v, u32 inv);
_Static_assert(SPR_PAL_BASE == 103, "tools/make_pack.py PAL_BASE");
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
FAST_CODE(0) static __attribute__((noinline, THUMB_FN)) void spr_one(u16 *p, int n, const u8 *s, int v, int inv, int sh)
{
    const u32 keep = 0xFF00u >> sh;
    for (; n > 0; n--, p += SCR_W, v += inv) { int a = s[v >> 16]; if (a) { volatile u16 *q = p; *q = (u16)((*q & keep) | (a << sh)); } }
}
#ifdef HOST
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
#else
#define spr_both1 sprcol1
#define spr_both2 sprcol2
void sprcol2c(u16 *p, int n, const u8 *sa, const u8 *sb, u32 v, u32 inv, u32 rng);   /* vfill.s */
#define spr_far2 sprcol2c
#endif
#ifdef HILLS
static int spr_ylim = SCR_H;                     /* rows from here down are nearer ground (hills) */
#ifdef NEWMAP
/* a roof water tower stands on its building's base as draw_buildings draws it: the lowest profile height
   under its corners (rare: compact Thumb in ROM) */
__attribute__((noinline, section(".romcode"), THUMB_FN)) static int tower_base(int bi, int gz)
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
static inline int spr_ground(int z)               /* hills: ground height at depth z; spr_ylim: where nearer ground starts */
{
    if (z > 4095) z = 4095;
    int zc = z - M(4) < NEARZ ? NEARZ : z - M(4);       /* the sprite reaches a few metres nearer than its centre */
    spr_ylim = OCCL(zc);
    return hp_at(z);
}
#endif
#include "body.h"

/* Other sizes of this picture (tools/sprite_lods.py, v2.39): the finer one when it is stretched by more than 1.15,
   the averaged half size when it is shrunk by more than 1.8. Source pixels a screen pixel = z / upx * 64 / 43. */
#define LOD_FINE 150                               /* z / upx, 24.8 */
#define LOD_COARSE 310
static __attribute__((noinline, section(".romcode"), THUMB_FN)) const SprFrame *sized(const SprFrame *f, int z)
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
#ifndef HOST
    sky_damage(cs, ce, rs);
#endif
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
    const u32 *cent = (const u32 *)(spr_pack + ((const u32 *)spr_pack)[f - spr_frames]);
    const u8 *pix;
    int more = 0;                                      /* further bands of rows (tools/split_rows.py: air left out) */
    if ((mods & ~192u) | (cent[0] >> 31)) cent = car_pixels(f - spr_frames, mods, &pix);
    else { more = cent[0] >> 28; pix = spr_pack + (cent[0] & 0x0FFFFFFF); cent++; }
    /* source columns of the pair: ((((px << 8) + 128 - xl) * i4) >> 4) >> 16, stepped by an exact add */
    u32 xhalf = 256u * i4;
    int pad = (f - spr_frames < CAR_NSETS * CAR_SET_FRAMES) ? 2 : SPR_PAD_R;
    u32 xa = ((cs << 9) + 128 - xl) * (u32)i4;
    if (flip) { xa = ((u32)w << 20) - 1 - xa; xhalf = -xhalf; }

#if defined(NEWMAP) && !defined(HOST)
    extern void sprite_pairs(int, u32, u32, const u32 *, int, int, u32,
                             int, const u32 *, int, int, int, int, int, const u8 *, u16 *, const s32 *, const s16 *, int);
    for (;; cent += w) {
        sprite_pairs(cs*2, xa, xhalf, cent, inv, v0, rinv,
                     ce*2, col_wiz, izs, rs, re, p0, p1, pix, FB, col_liz, col_ltop, pad);
        if (--more < 0) break;
    }
#else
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
#endif
}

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
static FAST_CODE(0) __attribute__((THUMB_FN)) void lamp_dot(int sx8, int sb8, int z, int tail)   /* a few dots a frame: ROM (IWRAM room for the street details) */
{
    int izs = recip_z[z];
    static const u8 sz[6] = { M(0.28), M(0.20), M(0.40), M(0.30), M(0.45), M(0.45) }, dmax[6] = { 5, 3, 6, 4, 6, 6 }, dmin[6] = { 1, 1, 1, 2, 2, 2 };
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
EWRAM_BSS u16 ol_buf[SCR_W * SCR_H] __attribute__((aligned(4)));   /* a whole-screen buffer: city backdrop, shops, golf */
__attribute__((noinline, section(".romcode"), THUMB_FN)) static void red_run(int px, int a, int b, int lim)
{
    if (a < 0) a = 0;
    if (b > lim) b = lim;
    volatile u16 *p = FB + a * SCR_W + (px >> 1);
    if (px & 1) for (; a < b; a++, p += SCR_W) *p = (u16)((*p & 0x00FF) | 252 << 8);
    else for (; a < b; a++, p += SCR_W) *p = (u16)((*p & 0xFF00) | 252);
}
__attribute__((noinline, section(".romcode"), THUMB_FN)) static void blit_outline(const SprFrame *f, int sx8, int sb8, int z, int flip, unsigned mods)
{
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
    const u32 *cent = car_pixels(f - spr_frames, mods, &pix);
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
    blit(mods & 63 ? f : sized(f, z), sx8, sb8, z, flip, 0);
}

/* game_lights: is the ground point at physical column px, row y, depth z hidden by a nearer wall? */
__attribute__((noinline, section(".romcode"), THUMB_FN)) int render_ground_hidden(int px, int y, int z)
{
    if ((unsigned)px >= SCR_W * 2 || (unsigned)y >= SCR_H) return 0;
    int c = px >> 1, izs = recip_z[z > 4095 ? 4095 : z];
    return WALL_Z(c) > izs && y >= WALL_TOP(c);
}
#define IS_DECAL(f) ((unsigned)(((f) & 0x7FFF) - BLOOD_POOL) < 12u)
static int sprite_count;
static __attribute__((noinline)) void prepare_sprites(const Sprite *spr, int n)
{
    int nv = 0;
    skey[0] = 0;   /* sentinel before the ascending keys */
    for (int i = 0; i < n; i++) {
        int x, z;
        if (i == C->focus && C->focus_z) { x = 0; z = C->focus_z; }
        else to_cam(spr[i].x, spr[i].y, &x, &z);
        if (z < M(2.0) || z > 4000) continue;
        if (__builtin_abs(x) * FX > z * 90) continue;
        int key = z + (IS_DECAL(spr[i].frame) ? M(3) : 0);   /* decals sort behind things standing on them */
        /* sort compact 32-bit keys (depth, then sprite index) instead of whole records */
        u32 kk = ((u32)key << 8) | (u32)i;
        sprx[i] = (s16)x;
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

#if defined(NEWMAP) && !defined(HOST) && !defined(NO_CHASE_CACHE)
extern const u8 chase_data[];
extern void chase_copy(u16 *dst, const u8 *runs);
#define CHASE_H 36     /* these three: tools/chase_views.py */
#define CHASE_Z0 118
#define CHASE_NZ 23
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
    p = chase_data + index[angle * CHASE_NZ + (z - CHASE_Z0)];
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

static void draw_sprites(const Sprite *spr)
{
    fine_n = 0; wear_next = 0;
    int nv = sprite_count;
    /* Draw the nearest 64 in reverse order, back to front. */
    for (int k = nv; k > 0; k--) {
        int i = skey[k] & 255;
        const Sprite *s = &spr[i];
        int x = sprx[i];
        int z = (int)(skey[k] >> 8) - (IS_DECAL(s->frame) ? M(3) : 0);
        /* Widest frame reaches 59.58 units from its origin. Allow 64
           plus two logical columns for rounding and outlines. Cull
           after sorting so the nearest-64 limit is unchanged. */
        if ((x < 0 ? -x : x) * FX > z * 62 + 64 * FX) continue;
        /* prepare_sprites bounds |x| by 90*z/FX. The product
           is at most 90*2*65536, well within a signed word. */
        int sx8 = (60 << 8) + ((x * recip_z[z]) >> 9);
#ifdef HILLS
        /* s->h is the height over the sprite's own ground (game.c push_h): stand it on the drawn ground */
        int gz = href, sh = s->h;
        if (hills_frame) gz = spr_ground(z);          /* also sets spr_ylim */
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
        if (s->frame & SPR_OUTLINE) { blit_outline(&spr_frames[s->frame & 0x3FFF], sx8, sb8, z, s->frame >> 15, s->mods); continue; }
#if defined(NEWMAP) && !defined(HOST) && !defined(NO_CHASE_CACHE)
        const u8 *pose = i == C->focus && !x && !(s->mods & 63)
                         ? chase_pose(s->frame, z, height) : 0;
        if (pose) chase_copy(FB, pose);
        else
#endif
        {
            const SprFrame *f = &spr_frames[s->frame & 0x7FFF];
            if (!(s->mods & 63)) {                     /* sized(), written out */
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
    }
}

__attribute__((section(".romcode"))) void render_init(void)   /* runs once: lives in ROM, not IWRAM */
{
    init_lights();

#ifndef HOST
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
static __attribute__((noinline)) void prepare_columns(void)
{
#if defined(NEWMAP) && !defined(HOST)
    extern void reset_columns(u8 *, u32 *, u8 *, u32 *, int);
    _Static_assert(SCR_W == 120 && SCR_H == 160, "reset_columns dimensions");
    reset_columns(col_ymax,col_wiz,col_gfl,gtog[ytop],SCR_H+1-ytop);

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
    last_toggle = ytop;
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
    if (reuse_city) { prepare_sprites(spr, nspr); return; }
#endif
    hill_prep();
#endif
    prepare_columns();
    prepare_sprites(spr, nspr);
}
#if defined(NEWMAP) && !defined(HOST)
#define FB_FLIP_WAIT() do { if (fb_early) fb_flip_wait(); } while (0)
#else
#define FB_FLIP_WAIT() do { } while (0)
#endif
void render_frame(u16 *fb, const Camera *cam, const Sprite *spr, int nspr)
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
