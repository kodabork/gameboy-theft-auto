/* Golf: nine holes at Gull Island Golf Links against BUCK, the club's resident hustler.
   Included at the end of minigames.c (same helpers). Course data: golf_course.h, written by
   tools/make_golf.py (raster of 0.5 m cells, holes, green slopes, trees). Art: the golfer's swing
   and the trees come from make_interiors.py (interiors.c).
   Views: overhead to aim (and to watch the ball land and roll), behind the golfer for the swing.
   Units: 1/256 m for positions, 1/256 m/s for speeds, the ball is stepped 64 times a second. */
#include "golf_course.h"
#include "interiors.h"

extern u16 ol_buf[];                            /* render.c: a whole-screen buffer, free while a minigame runs */
extern u8 car_arena[240 * 160];                 /* render.c: the city's unpacked cars, free while golf runs */
void car_cache_clear(void);
#define govh car_arena                          /* the overhead view, drawn once per shot */
static const Img govh_img = { 240, 160, govh };
static const Img g3d_img = { 240, 160, (const u8 *)ol_buf };

EWRAM_BSS static int ghole;
enum { C_OB, C_ROUGH, C_FAIR, C_GREEN, C_TEE, C_SAND, C_WATER };
static inline int gc_code(s32 x, s32 y)          /* surface at (x, y), 1/256 m */
{
    u32 cx = (u32)(x >> 7), cy = (u32)(y >> 7);
    if (cx >= GC_W || cy >= GC_H) return C_OB;
    const u32 tile = gc_quad[gc_map[(cy >> 5) * GC_BW + (cx >> 5)] * 16 + (cy >> 3 & 3) * 4 + (cx >> 3 & 3)];
    u8 b = gc_bits[gc_tiles[tile * 8 + (cy >> 2 & 1) * 4 + (cx >> 1 & 3)] * 8 + (cy & 3) * 2 + (cx & 1)];
    /* The same lie is used for the map, shot camera, bounce and roll. */
    if ((b >> 4) && (b >> 4) != ghole + 1) return C_ROUGH;
    return b & 15;
}

/* ------------------------------------------------------------ clubs */
typedef struct { const char *name; s16 carry, v0; u16 loft; u8 curve; } Club;   /* carry m at full power; v0 launch 1/256 m/s; loft 1/4096 turn */
#ifndef GCONST
#define GCONST const                              /* golf_test.c clears it to fit v0 */
#endif
static GCONST Club clubs[] = {        /* v0 fitted by tools/golf_test.c f: full power, still air, carry = the listed m */
    { "DRIVER", 210, 22551, 205, 12 }, { "3 WOOD", 188, 19507, 228, 11 }, { "5 IRON", 158, 15627, 273, 9 },
    { "7 IRON", 138, 13075, 341, 8 }, { "9 IRON", 116, 10918, 432, 7 }, { "P WEDGE", 95, 9408, 512, 6 },
    { "S WEDGE", 66, 7661, 614, 5 }, { "PUTTER", 0, 0, 0, 0 } };
#define NCLUBS 8
#define PUTTER 7

/* ------------------------------------------------------------ state */
enum { G_AIM, G_SWING, G_FLY3, G_FLY, G_PUTT, G_ROLL, G_HOLE, G_CARD };
enum { SW_READY, SW_UP, SW_DOWN, SW_COMMIT, SW_HIT };
EWRAM_BSS static int gst, gstroke, gtot, ctot;
EWRAM_BSS static u8 gscore[GC_NHOLES], cscore[GC_NHOLES];
EWRAM_BSS static s32 gbx, gby, last_x, last_y;            /* the ball at rest; where the last shot was played from */
EWRAM_BSS static s32 bx_, by_, bz_, vx_, vy_, vz_;          /* the ball in play */
EWRAM_BSS static int gaim, gclub, aim_spd, wind_a, wind_s; /* aim (1/4096 turn), wind toward wind_a at wind_s 1/10 m/s */
EWRAM_BSS static int sw_st, sw_m, sw_pow, sw_acc, sw_fr, sw_t, g_t, roll_t, in_air, curve, spin_x, spin_y;
EWRAM_BSS static int putt_max, lie, putt_m, putt_dir, holed, penalty, gwon;
static const char *const g_cpu = "BUCK";
EWRAM_BSS static s32 cam_x, cam_y; EWRAM_BSS static int cam_c, cam_s;  /* the shot camera: behind the ball, looking along the aim */
EWRAM_BSS static u16 tree_row[GC_H / 64 + 2];               /* first tree of each 32 m row */

/* ------------------------------------------------------------ colours */
/* The game palette has hardly any light greens, so while golf runs it loads its own colours into the
   palette entries of the city's ground and walls (8..), which no golf screen uses; gba_main copies
   mini_pal in while mini_pal_n is set and puts the city palette back afterwards. */
#define GP0 8
EWRAM_BSS u16 mini_pal[80]; EWRAM_BSS int mini_pal_n;
EWRAM_BSS static u8 gcol[7][4][2];                         /* surface, distance, stripe -> palette index */
EWRAM_BSS static u8 gsky[8], ghaze, gdark, gpin, gflag, gshadow;
static u16 rgb15_(int r, int g, int b) { return (u16)((r >> 3) | (g >> 3) << 5 | (b >> 3) << 10); }
static void golf_palette(void)
{
    static const u8 base[7][2][3] = {
        { { 40, 78, 38 }, { 36, 72, 34 } },        /* out of bounds: dark woods */
        { { 70, 128, 52 }, { 64, 120, 48 } },      /* rough */
        { { 112, 178, 72 }, { 98, 162, 62 } },     /* fairway, mowing stripes */
        { { 136, 206, 98 }, { 128, 198, 92 } },    /* green */
        { { 120, 188, 82 }, { 112, 180, 76 } },    /* tee */
        { { 228, 212, 156 }, { 220, 204, 148 } },  /* sand */
        { { 62, 118, 186 }, { 56, 108, 174 } } };  /* water */
    static const u8 haze[3] = { 188, 204, 214 };
    int n = 0;
    for (int k = 0; k < 7; k++)
    for (int f = 0; f < 4; f++)
    for (int s = 0; s < 2; s++) {
        int c[3];
        for (int j = 0; j < 3; j++) c[j] = base[k][s][j] + (haze[j] - base[k][s][j]) * f * 17 / 100;
        gcol[k][f][s] = (u8)(GP0 + n); mini_pal[n++] = rgb15_(c[0], c[1], c[2]);
    }
    for (int i = 0; i < 8; i++) { gsky[i] = (u8)(GP0 + n); mini_pal[n++] = rgb15_(92 + (188 - 92) * i / 7, 124 + (204 - 124) * i / 7, 168 + (214 - 168) * i / 7); }
    ghaze = (u8)(GP0 + n); mini_pal[n++] = rgb15_(132, 156, 140);
    gdark = (u8)(GP0 + n); mini_pal[n++] = rgb15_(30, 62, 32);
    gshadow = (u8)(GP0 + n); mini_pal[n++] = rgb15_(44, 84, 40);
    gpin = COL_WHITE; gflag = COL_RED;
    mini_pal_n = n;
}

/* ------------------------------------------------------------ holes */
static const GolfHole *H_(void) { return &gc_holes[ghole]; }
#define P8(v) ((s32)(v) << 5)                     /* 1/8 m -> 1/256 m */
static int dist_m(s32 ax, s32 ay, s32 bx, s32 by) { return isqrt((u32)(((ax - bx) >> 8) * ((ax - bx) >> 8) + ((ay - by) >> 8) * ((ay - by) >> 8))); }
static int to_yd(int m) { return m * 1094 / 1000; }
static int pick_club(int m)
{
    for (int k = PUTTER - 1; k >= 0; k--) if (clubs[k].carry >= m) return k;
    return 0;
}
static int cpu_hole(int par)                     /* BUCK's score: mostly par, now and then a birdie or a bogey */
{
    int r = (int)(rnd() % 100);
    return par + (r < 14 ? -1 : r < 64 ? 0 : r < 92 ? 1 : 2);
}

/* ------------------------------------------------------------ the overhead view */
EWRAM_BSS static s32 ov_x, ov_y; EWRAM_BSS static int ov_c, ov_s, ov_mpp, ov_inv;   /* centre, up = (c, s); mpp: 1/256 m per pixel; inv = 2^20 / mpp */
static void ov_w2s(s32 x, s32 y, int *sx, int *sy)
{
    s32 dx = (x - ov_x) >> 4, dy = (y - ov_y) >> 4;          /* 1/16 m */
    s32 f = (dx * ov_c + dy * ov_s) >> 14, r = (-dx * ov_s + dy * ov_c) >> 14;
    /* f and r are sixteenths of a metre, mpp is in 256ths.
       16 * 2^16 / mpp converts to pixels with a final 16-bit shift.
       Even the course diagonal times the largest reciprocal fits in s32. */
    *sx = 120 + (int)((r * ov_inv) >> 16);
    *sy = 80 - (int)((f * ov_inv) >> 16);
}
static void ov_setup(s32 ax, s32 ay, s32 bx, s32 by, int min_mpp)   /* show a and b, a at the bottom */
{
    int a = iatan2(by - ay, bx - ax);
    ov_c = icos(a); ov_s = isin(a);
    int d = dist_m(ax, ay, bx, by) * 256;
    ov_mpp = d * 10 / (128 * 8); if (ov_mpp < min_mpp) ov_mpp = min_mpp;
    ov_inv = (1 << 20) / ov_mpp;
    ov_x = (ax + bx) / 2; ov_y = (ay + by) / 2;
}
static void ov_render(void)
{
    s32 fx = ov_c * ov_mpp >> 10, fy = ov_s * ov_mpp >> 10;             /* one pixel up, in 1/4096 m */
    s32 rx = -ov_s * ov_mpp >> 10, ry = ov_c * ov_mpp >> 10;            /* one pixel right */
    s32 x0 = (ov_x << 4) - 120 * rx + 80 * fx, y0 = (ov_y << 4) - 120 * ry + 80 * fy;
    u8 *p = govh;
    for (int y = 0; y < 160; y++, x0 -= fx, y0 -= fy) {
        s32 x = x0, yy = y0;
        for (int i = 0; i < 240; i++, x += rx, yy += ry) {
            int c = gc_code(x >> 4, yy >> 4);
            int st = (((x >> 15) + (yy >> 15)) & 1);              /* 8 m mowing stripes */
            *p++ = gcol[c][0][c == C_FAIR ? st : (i ^ y) & 1 & (c == C_ROUGH || c == C_OB)];
        }
    }
    int r = (2 << 8) * 1 + 160; r = (int)((r * ov_inv) >> 20); if (r < 1) r = 1;
    for (int t = 0; t < GC_NTREES; t++) {
        int sx, sy; ov_w2s(P8(gc_trees[t][0]), P8(gc_trees[t][1]), &sx, &sy);
        if (sx < -r || sx >= 240 + r || sy < -r || sy >= 160 + r) continue;
        for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            int X = sx + dx, Y = sy + dy;
            if ((unsigned)X >= 240 || (unsigned)Y >= 160 || dx * dx + dy * dy > r * r + r) continue;
            govh[Y * 240 + X] = (dx + dy < -r / 2) ? gcol[C_ROUGH][0][0] : gdark;
        }
    }
}
static void ov_ball(s32 x, s32 y, int z)          /* the ball and its shadow (z: height, 1/256 m) */
{
    int sx, sy; ov_w2s(x, y, &sx, &sy);
    if (sx < 2) sx = 2; if (sx > 237) sx = 237; if (sy < 16) sy = 16; if (sy > 136) sy = 136;
    int up = z / 512; if (up > 30) up = 30;
    hud_px(sx, sy, gshadow); hud_px(sx + 1, sy, gshadow);
    hud_rect(sx - 1, sy - 1 - up, 3, 3, COL_BLACK); hud_px(sx, sy - up, COL_WHITE);
}
/* Project the wind onto screen right. The pole stays fixed while the
   free end ripples, with a shorter pennant in a headwind. */
static void golf_flag(int x, int y, int w, int h, int c, int s, int color)
{
    int across = (isin(wind_a) * c - icos(wind_a) * s) >> 14;
    int dir = across < 0 ? -1 : 1;
    int phase = (g_t >> 8) * (40 + wind_s);
    w = (w + 1) / 2 + ((w / 2) * iabs_(across) >> 14);
    for (int i = 1; i <= w; i++) {
        int wave = wind_s ? (isin((phase - i * 400) & 4095) * i / w) >> 14 : 0;
        hud_rect(x + dir * i, y + wave, 1, h - (i > w / 2 && h > 2), color);
    }
}
static void ov_pin(void)
{
    int sx, sy; ov_w2s(P8(H_()->px), P8(H_()->py), &sx, &sy);
    if (sx < 0 || sx >= 240 || sy < 12 || sy >= 140) return;
    int h = sy < 35 ? sy - 22 : 13;
    hud_rect(sx - 2, sy, 5, 2, COL_BLACK);
    hud_rect(sx, sy - h, 1, h, COL_WHITE);
    golf_flag(sx, sy - h, 8, 5, ov_c, ov_s, gflag);
}

/* ------------------------------------------------------------ the shot view: floor-cast ground, trees, the golfer */
#define G_F 171                                   /* focal length (px) */
#define G_HZ 52                                   /* horizon row */
#define CAM_H 512                                 /* eye height 2 m */
#define CAM_BACK 1280                             /* behind the ball, 5 m */
#define BALL_SY (G_HZ + CAM_H * G_F / CAM_BACK)
EWRAM_BSS static int g3d_ok;                      /* ol_buf holds the shot view's ground and trees for this camera */
static void cam_setup(void)
{
    g3d_ok = 0;
    cam_c = icos(gaim); cam_s = isin(gaim);
    cam_x = gbx - (cam_c * CAM_BACK >> 14); cam_y = gby - (cam_s * CAM_BACK >> 14);
}
static void draw3d_ground(void)
{
    u16 *fb = ol_buf;
    for (int y = 0; y < G_HZ - 6; y++) {
        u16 v = gsky[y * 8 / G_HZ]; v |= v << 8;
        for (int i = 0; i < 120; i++) fb[y * 120 + i] = v;
    }
    /* the far treeline: a ragged dark band on the horizon */
    for (int i = 0; i < 120; i++) {
        u32 h = (u32)(i + (gaim >> 4)) * 0x9E3779B1u;
        int top = G_HZ - 3 - (int)((h >> 28) & 3) - (int)(((u32)(i + (gaim >> 6)) * 0x85EBCA77u >> 29) & 1);
        for (int y = G_HZ - 6; y < G_HZ; y++) {
            u16 v = y >= top ? (y >= G_HZ - 1 ? ghaze : gdark) : gsky[7];
            fb[y * 120 + i] = v | v << 8;
        }
    }
    int rx = -cam_s, ry = cam_c;
    for (int y = G_HZ; y < 160; y++) {
        int z = CAM_H * G_F / (y - G_HZ + 1);                 /* depth of this row, 1/256 m */
        int fog = z < 40 * 256 ? 0 : z < 90 * 256 ? 1 : z < 170 * 256 ? 2 : 3;
        s32 cx = (cam_x << 4) + (cam_c * z >> 10), cy = (cam_y << 4) + (cam_s * z >> 10);
        s32 w = (z << 4) / G_F;                                /* metres per pixel at this depth, 1/4096 m */
        s32 dx = rx * w >> 13, dy = ry * w >> 13;              /* two pixels */
        s32 x = cx - 60 * dx, yy = cy - 60 * dy;
        u16 *q = fb + y * 120;
        for (int i = 0; i < 120; i++, x += dx, yy += dy) {
            int c = gc_code(x >> 4, yy >> 4);
            int st = c == C_FAIR ? (((x >> 15) + (yy >> 15)) & 1) :
                     c == C_GREEN ? 0 : ((x >> 11) ^ (yy >> 11)) & 1;
            u16 v = gcol[c][fog][st];
            *q++ = v | v << 8;
        }
    }
}
typedef struct { s16 x, y, k; s32 z; } GTree;
EWRAM_BSS static GTree gvis[48];
static void draw3d_trees(void)
{
    int n = 0, far = 0, rx = -cam_s, ry = cam_c;
    for (int t = 0; t < GC_NTREES; t++) {
        s32 dx = P8(gc_trees[t][0]) - cam_x, dy = P8(gc_trees[t][1]) - cam_y;
        if (dx > 300 * 256 || dx < -300 * 256 || dy > 300 * 256 || dy < -300 * 256) continue;
        s32 f = (dx * cam_c + dy * cam_s) >> 14;
        if (f < 3 * 256) continue;
        s32 l = (dx * rx + dy * ry) >> 14;
        if (l > f * 3 / 4 + 1024 || l < -f * 3 / 4 - 1024) continue;
        int k;                                                 /* which size: tree height on screen */
        int hp = GTREE_H_DM * 256 / 10 * G_F / f;
        for (k = 0; k < NGTREE - 1 && gtree_px[k + 1] >= hp; k++) ;
        if (hp < 4) continue;
        GTree g = { (s16)(120 + l * G_F / f), (s16)(G_HZ + CAM_H * G_F / f), (s16)k, f };
        if (n < 48) { gvis[n++] = g; if (n == 48) for (int j = 1; j < 48; j++) if (gvis[j].z > gvis[far].z) far = j; }
        else if (gvis[far].z > f) {                            /* full: replace the farthest if this one is nearer */
            gvis[far] = g;
            for (int j = 0; j < 48; j++) if (gvis[j].z > gvis[far].z) far = j;
        }
    }
    for (int i = 1; i < n; i++) { GTree g = gvis[i]; int j = i; while (j > 0 && gvis[j - 1].z < g.z) { gvis[j] = gvis[j - 1]; j--; } gvis[j] = g; }
    for (int i = 0; i < n; i++) {
        const GTree *g = &gvis[i];
        hud_blit_to(ol_buf, gtree_img[g->k], g->x + gtree_pos[g->k][0], g->y + gtree_pos[g->k][1]);
    }
}
/* A short trail sampled at the physics rate, independent of display fps. */
typedef struct { s32 x, y, z; } BallSample;
EWRAM_BSS static BallSample flight[16];
EWRAM_BSS static unsigned samples;
static void trace_ball(void)
{
    for (unsigned i = 1; i < 16 && i < samples; i += 2) {
        const BallSample *p = &flight[(samples - 1 - i) & 15];
        int x, y;
        if (gst == G_FLY3) {
            s32 dx = p->x - cam_x, dy = p->y - cam_y;
            int depth = (dx * cam_c + dy * cam_s) >> 14;
            if (depth < 256) continue;
            x = 120 + ((-dx * cam_s + dy * cam_c) >> 14) * G_F / depth;
            y = G_HZ + (CAM_H - p->z) * G_F / depth;
        } else {
            ov_w2s(p->x, p->y, &x, &y);
            y -= p->z / 512;
        }
        hud_px(x, y, i <= 5 ? COL_YELLOW : COL_WHITE);
    }
}
static void draw3d_ball(s32 x, s32 y, s32 z)
{
    s32 dx = x - cam_x, dy = y - cam_y;
    s32 f = (dx * cam_c + dy * cam_s) >> 14, l = (-dx * cam_s + dy * cam_c) >> 14;
    if (f < 256) return;
    int sx = 120 + l * G_F / f, gy = G_HZ + CAM_H * G_F / f, sy = G_HZ + (CAM_H - z) * G_F / f;
    int r = 600 / (f >> 6 | 1); if (r > 2) r = 2;
    if (gy < 160) hud_rect(sx, gy, r + 1, 1, gshadow);
    if (sy >= 0 && sy < 160) {
        if (z > 0 && r < 1) r = 1;
        hud_rect(sx - 1, sy - 1, r + 3, r + 3, COL_BLACK);
        hud_rect(sx, sy, r + 1, r + 1, COL_WHITE);
    }
}
static void draw3d_pin(void)
{
    s32 dx = P8(H_()->px) - cam_x, dy = P8(H_()->py) - cam_y;
    s32 f = (dx * cam_c + dy * cam_s) >> 14, l = (-dx * cam_s + dy * cam_c) >> 14;
    if (f < 1024) return;
    int sx = 120 + l * G_F / f, gy = G_HZ + CAM_H * G_F / f, h = 2 * 256 * G_F / f + 2;
    if (sx < 0 || sx > 236) return;
    if (h < 8) h = 8;
    hud_rect(sx, gy - h, 1, h, gpin);
    golf_flag(sx, gy - h, h / 3 + 4, h / 5 + 3, cam_c, cam_s, gflag);
}

/* ------------------------------------------------------------ the ball */
static int surface_fric(int c)                   /* rolling resistance, 1/256 m/s^2 */
{
    static const s16 fr[7] = { 1500, 1300, 470, 170, 470, 2600, 9999 };
    return fr[c];
}
static void green_slope(s32 x, s32 y, int *ax, int *ay)   /* downhill pull on the green, 1/256 m/s^2 */
{
    const GolfHole *h = H_();
    int dx = (x - P8(h->gx)) >> 8, dy = (y - P8(h->gy)) >> 8;     /* m from the green's centre */
    int gx = h->sx - 2 * h->crown * dx / 4, gy = h->sy - 2 * h->crown * dy / 4;   /* mm per m */
    *ax = -gx * 25 / 10; *ay = -gy * 25 / 10;
}
static int tree_hit(s32 x, s32 y, s32 z)
{
    if (z > GTREE_H_DM * 256 / 10) return 0;
    int row = (int)(y >> 13);
    for (int r = row - 1; r <= row + 1; r++) {
        if (r < 0 || r >= (int)(sizeof tree_row / sizeof tree_row[0]) - 1) continue;
        for (int t = tree_row[r]; t < tree_row[r + 1]; t++) {
            s32 dx = P8(gc_trees[t][0]) - x, dy = P8(gc_trees[t][1]) - y;
            if (dx > 700 || dx < -700 || dy > 700 || dy < -700) continue;
            s32 d2 = (dx >> 2) * (dx >> 2) + (dy >> 2) * (dy >> 2);
            if (z > 640 ? d2 < (640 >> 2) * (640 >> 2) : d2 < (110 >> 2) * (110 >> 2)) return 1;
        }
    }
    return 0;
}
/* one 1/64 s step; returns 1 while the ball moves */
EWRAM_BSS static int roll_ax, roll_ay, roll_x, roll_y;
static int ball_step(void)
{
    if (in_air) {
        s32 rx = vx_ - (icos(wind_a) * wind_s * 256 / 10 >> 14), ry = vy_ - (isin(wind_a) * wind_s * 256 / 10 >> 14), rz = vz_;
        s32 sp = isqrt((u32)(rx * rx + ry * ry + rz * rz));
        vx_ -= ((sp >> 4) * (rx >> 4) * 77) >> 20;
        vy_ -= ((sp >> 4) * (ry >> 4) * 77) >> 20;
        vz_ -= ((sp >> 4) * (rz >> 4) * 77) >> 20;
        vz_ -= 39;
        vx_ += spin_x; vy_ += spin_y;                      /* hook or slice */
        bx_ += vx_ >> 6; by_ += vy_ >> 6; bz_ += vz_ >> 6;
        if (tree_hit(bx_, by_, bz_)) {                     /* into the branches: the ball drops */
            vx_ = -vx_ / 6 + (int)(rnd() % 400) - 200; vy_ = -vy_ / 6 + (int)(rnd() % 400) - 200; if (vz_ > 0) vz_ = 0;
            spin_x = spin_y = 0; g_snd.step = 1;
        }
        if (bz_ <= 0) {                                    /* landing */
            bz_ = 0;
            int c = gc_code(bx_, by_);
            if (c == C_WATER || c == C_OB) { vx_ = vy_ = vz_ = 0; in_air = 0; return 0; }
            if (c == C_GREEN && dist_m(bx_, by_, P8(H_()->px), P8(H_()->py)) == 0 &&
                ((bx_ - P8(H_()->px)) >> 4) * ((bx_ - P8(H_()->px)) >> 4) + ((by_ - P8(H_()->py)) >> 4) * ((by_ - P8(H_()->py)) >> 4) < 4 * 4) { holed = 1; return 0; }
            static const u8 e[7] = { 0, 14, 32, 22, 30, 0, 0 }, keep[7] = { 0, 42, 66, 58, 66, 10, 0 };
            spin_x = spin_y = 0;
            if (-vz_ * e[c] / 100 > 300) { vz_ = -vz_ * e[c] / 100; vx_ = vx_ * keep[c] / 100; vy_ = vy_ * keep[c] / 100; }
            else { vz_ = 0; in_air = 0; vx_ = vx_ * keep[c] / 100; vy_ = vy_ * keep[c] / 100; }
        }
        return 1;
    }
    int c = gc_code(bx_, by_);
    if (c == C_WATER || c == C_OB) { vx_ = vy_ = 0; return 0; }
    s32 sp = isqrt((u32)(vx_ * vx_ + vy_ * vy_));
    int ax = 0, ay = 0;
    if (c == C_GREEN) green_slope(bx_, by_, &ax, &ay);
    int fr = surface_fric(c) / 64 + 1;
    if (sp <= fr) {
        if (c != C_GREEN || ax * ax + ay * ay < 90 * 90) { vx_ = vy_ = 0; return 0; }
        vx_ = vy_ = 0;
    } else { vx_ -= vx_ * fr / sp; vy_ -= vy_ * fr / sp; }
    /* Retain fractional acceleration and motion on the green. Truncating
       each tick cancelled shallow breaks and biased slow rolls left. */
    roll_ax += ax; roll_ay += ay;
    vx_ += roll_ax / 64; vy_ += roll_ay / 64;
    roll_ax %= 64; roll_ay %= 64;
    roll_x += vx_; roll_y += vy_;
    bx_ += roll_x / 64; by_ += roll_y / 64;
    roll_x %= 64; roll_y %= 64;
    if (c == C_GREEN) {                                    /* Allow a slow putt to catch the lip, but keep fast putts rolling. */
        s32 dx = bx_ - P8(H_()->px), dy = by_ - P8(H_()->py);
        if (dx * dx + dy * dy < 23 * 23 && sp < 420) { holed = 1; vx_ = vy_ = 0; return 0; }
    }
    return 1;
}

/* ------------------------------------------------------------ flow */
static void putt_setup(void)                    /* the putter, from the ball's spot */
{
    const GolfHole *h = H_();
    s32 px = P8(h->px), py = P8(h->py);
    gst = G_PUTT; gclub = PUTTER; gaim = iatan2(py - gby, px - gbx);
    ov_setup(gbx, gby, px, py, 18); if (ov_mpp > 60) { ov_x = (gbx + px) / 2; ov_y = (gby + py) / 2; }
    ov_render();
    putt_m = 0; putt_dir = 0; sw_st = SW_READY;
    /* the meter's full scale: about twice the distance to the cup (flat roll, 1/16 m), so a tap-in is as easy to judge as a long putt */
    s32 ddx = (gbx - px) >> 4, ddy = (gby - py) >> 4;
    putt_max = 2 * isqrt((u32)(ddx * ddx + ddy * ddy)) + 32;
    if (putt_max < 64) putt_max = 64; if (putt_max > 960) putt_max = 960;
}
/* putt = 1: on the green, or from the fringe (fairway close to the pin); -1: the player asked for a club */
static void golf_shot_setup(int putt)
{
    const GolfHole *h = H_();
    bx_ = gbx; by_ = gby; bz_ = 0;
    lie = gc_code(gbx, gby);
    if (gstroke == 0) lie = C_TEE;
    s32 px = P8(h->px), py = P8(h->py);
    int dm = dist_m(gbx, gby, px, py);
    if (lie == C_GREEN || (putt > 0 && lie == C_FAIR && dm <= 12)) { putt_setup(); return; }
    gst = G_AIM;
    /* aim at the pin, or at the bend of a dogleg from the tee */
    s32 tx = px, ty = py;
    if (gstroke == 0 && h->par > 3) { tx = P8(h->ax); ty = P8(h->ay); }
    gaim = iatan2(ty - gby, tx - gbx);
    gclub = pick_club(dist_m(gbx, gby, tx, ty));
    if (lie == C_SAND && dm < 60) gclub = 6;
    if (putt < 0) gclub = 6;
    ov_setup(gbx, gby, px, py, 160);
    ov_render();
    sw_st = SW_READY; sw_m = 0; sw_fr = 0;
}
static void golf_new_shot(void) { golf_shot_setup(1); }
static int can_putt(void) { return lie != C_SAND && lie != C_ROUGH && dist_m(gbx, gby, P8(H_()->px), P8(H_()->py)) < 40; }
static void golf_hole_start(void)
{
    const GolfHole *h = H_();
    gbx = P8(h->tx); gby = P8(h->ty); last_x = gbx; last_y = gby;
    gstroke = 0; holed = 0; penalty = 0;
    wind_a = (int)(rnd() & 4095); wind_s = (int)(rnd() % 70);
    golf_new_shot();
    char b[32], *q = put_str(b, "HOLE "); q = put_int(q, ghole + 1); q = put_str(q, "   PAR "); put_int(q, h->par);
    EWRAM_BSS static char hb[32]; for (int i = 0; i < 32; i++) hb[i] = b[i];
    say(hb, 2);
}
static void golf_start(void)
{
    golf_palette();
    int r = 0;
    for (int t = 0; t <= GC_NTREES; t++) {                 /* row index for the tree tests */
        int row = t < GC_NTREES ? gc_trees[t][1] >> 8 : 9999;
        while (r <= row && r < (int)(sizeof tree_row / sizeof tree_row[0])) tree_row[r++] = (u16)t;
    }
    while (r < (int)(sizeof tree_row / sizeof tree_row[0])) tree_row[r++] = GC_NTREES;
    ghole = 0; gtot = ctot = 0; gwon = 0;
    golf_hole_start();
}
enum { GOLF_YELLOW = 4 };

static int swing_error(int timing)
{
    /* Forgive the entire yellow zone, then fade the assist out by 12. */
    int miss = timing < 0 ? -timing : timing;
    if (miss <= GOLF_YELLOW) return 0;
    if (miss >= 12) return timing;
    int error = (miss - GOLF_YELLOW) * 12 / (12 - GOLF_YELLOW);
    return timing < 0 ? -error : error;
}

static void launch(void)
{
    const Club *cl = &clubs[gclub];
    int p = sw_pow; if (p > 110) p = 110;
    int lf = 100;
    if (lie == C_ROUGH) lf = gclub >= 5 ? 92 : 82;
    else if (lie == C_SAND) lf = gclub == 6 ? 88 : 55;
    /* launch speed: carry grows a little faster than speed, so take the square root of the power */
    int v = cl->v0 * isqrt((u32)(p * lf * 100)) / 1000;
    int err = swing_error(sw_acc);                                       /* hook (+, early) or slice (-, late) */
    if (sw_pow > 100) err += (int)(rnd() % (u32)(2 * (sw_pow - 100) + 1)) - (sw_pow - 100);
    int a = (gaim - err * 6) & 4095;
    int lc = icos(cl->loft), ls = isin(cl->loft);
    vx_ = (icos(a) * (v * lc >> 14)) >> 14; vy_ = (isin(a) * (v * lc >> 14)) >> 14; vz_ = v * ls >> 14;
    int side = -err * cl->curve / 12;                       /* sideways pull while it flies: to the right of the aim when > 0 */
    spin_x = (-isin(gaim) * side) >> 14; spin_y = (icos(gaim) * side) >> 14;
    bx_ = gbx; by_ = gby; bz_ = 0; in_air = 1; holed = 0;
    samples = 0;
    roll_x = roll_y = roll_ax = roll_ay = 0;
    last_x = gbx; last_y = gby;
    gstroke++;
    g_snd.step = 1;
}
static void putt(int pw)                                   /* pw 0..100 of putt_max */
{
    int v = isqrt((u32)(2 * 192 * 16 * (putt_max * pw / 100)));   /* rolls putt_max * pw% on a flat green (192/256 m/s^2) */
    vx_ = icos(gaim) * v >> 14; vy_ = isin(gaim) * v >> 14; vz_ = 0;
    bx_ = gbx; by_ = gby; bz_ = 0; in_air = 0; holed = 0; spin_x = spin_y = 0;
    samples = 0;
    roll_x = roll_y = roll_ax = roll_ay = 0;
    last_x = gbx; last_y = gby;
    gstroke++;
    g_snd.step = 1;
}
static const char *score_name(int d)
{
    static const char *const nm[] = { "ALBATROSS!", "EAGLE!", "BIRDIE!", "PAR", "BOGEY", "DOUBLE BOGEY", "TRIPLE BOGEY" };
    return d < -3 ? "ALBATROSS!" : d > 3 ? "PICKED UP" : nm[d + 3];
}
static void ball_stopped(void)
{
    const GolfHole *h = H_();
    if (holed) {
        gscore[ghole] = (u8)gstroke; cscore[ghole] = (u8)cpu_hole(h->par);
        gtot += gstroke; ctot += cscore[ghole];
        gst = G_HOLE; g_t = 0;
        say(gstroke == 1 ? "HOLE IN ONE!" : score_name(gstroke - h->par), 3);
        g_snd.sfx |= gstroke <= h->par ? SFX_PASS : SFX_PICKUP;
        return;
    }
    int c = gc_code(bx_, by_);
    if (c == C_WATER) {                                    /* drop back along the line it came in on, one stroke penalty */
        s32 x = bx_, y = by_, dx = (last_x - bx_) / 64, dy = (last_y - by_) / 64;
        for (int k = 0; k < 64 && gc_code(x, y) == C_WATER; k++) { x += dx; y += dy; }
        x += dx * 2; y += dy * 2;
        gbx = x; gby = y; gstroke++;
        say("IN THE WATER: ONE STROKE PENALTY", 3); g_snd.sfx |= SFX_FAIL;
    } else if (c == C_OB) {                                /* stroke and distance */
        gbx = last_x; gby = last_y; gstroke++;
        say("OUT OF BOUNDS: PLAY AGAIN, +1", 3); g_snd.sfx |= SFX_FAIL;
    } else { gbx = bx_; gby = by_; }
    if (gstroke >= h->par + 5) {                           /* picked up */
        gscore[ghole] = (u8)(h->par + 5); cscore[ghole] = (u8)cpu_hole(h->par);
        gtot += gscore[ghole]; ctot += cscore[ghole];
        gst = G_HOLE; g_t = 0; say("PICKED UP", 3);
        return;
    }
    golf_new_shot();
}

enum { SW_TOP_FRAME = 12, SW_IMPACT_FRAME = SW_TOP_FRAME + 1 };

static void follow_through(void)
{
    sw_fr = SW_IMPACT_FRAME + sw_t * 30 / TICKS;
    if (sw_fr >= NGOLF_FR) sw_fr = NGOLF_FR - 1;
}

static int golf_update(u16 keys, u16 pressed, int dt)
{
    g_t += dt;
    switch (gst) {
    case G_AIM:
        if (keys & (KEY_LEFT | KEY_RIGHT)) {
            aim_spd += dt / 48; if (aim_spd > 1600) aim_spd = 1600;
            int step = (24 + aim_spd) * dt / TICKS + 1;
            gaim = (gaim + ((keys & KEY_LEFT) ? -step : step)) & 4095;
        } else aim_spd = 0;
        if ((pressed & KEY_UP) && gclub > 0) { gclub--; g_snd.step = 1; }
        if ((pressed & KEY_DOWN) && gclub < PUTTER - 1) { gclub++; g_snd.step = 1; }
        else if ((pressed & KEY_DOWN) && can_putt()) { putt_setup(); g_snd.step = 1; }   /* putt from off the green */
        if (pressed & KEY_A) { gst = G_SWING; cam_setup(); sw_st = SW_READY; sw_m = 0; sw_fr = 0; }
        break;
    case G_SWING: {
        if (sw_st == SW_READY) {
            if (pressed & KEY_B) { gst = G_AIM; break; }
            if (pressed & KEY_A) { sw_st = SW_UP; sw_m = sw_t = 0; }
        } else if (sw_st == SW_UP) {
            sw_t += dt;
            sw_m = 118 * sw_t / TICKS;
            sw_fr = (sw_m > 100 ? 100 : sw_m) * SW_TOP_FRAME / 100;
            if ((pressed & KEY_A) || sw_m >= 110) {
                sw_pow = sw_m > 110 ? 110 : sw_m;
                sw_st = SW_DOWN;
                sw_t = 0;
            }
        } else if (sw_st == SW_DOWN || sw_st == SW_COMMIT) {
            sw_t += dt;
            sw_m = sw_pow - 160 * sw_t / TICKS;
            sw_fr = sw_m <= 0 ? 0 : (sw_m > 100 ? 100 : sw_m) * SW_TOP_FRAME / 100;
            /* An early tap locks the error but the hands still travel to the ball. */
            if (sw_st == SW_DOWN && ((pressed & KEY_A) || sw_m <= -15)) {
                sw_acc = sw_m < -15 ? -15 : sw_m;
                sw_st = SW_COMMIT;
            }
            if (sw_st == SW_COMMIT && sw_m <= 0) {
                sw_st = SW_HIT; sw_t = 0; sw_fr = SW_IMPACT_FRAME;
                launch();
            }
        } else {
            sw_t += dt;
            follow_through();
            if (sw_t > TICKS / 10) { gst = G_FLY3; g_t = 0; roll_t = 0; }
        }
        break; }
    case G_FLY3: case G_FLY: case G_ROLL: {
        if (gst == G_FLY3) {
            sw_t += dt;
            follow_through();
        }
        roll_t += dt;
        int moving = 1;
        while (roll_t >= TICKS / 64 && moving) {
            roll_t -= TICKS / 64;
            moving = ball_step();
            if (in_air) flight[samples++ & 15] = (BallSample){bx_, by_, bz_};
            else samples = 0;
            if (holed) moving = 0;
        }
        if (gst == G_FLY3 && (!in_air || g_t > TICKS * 9 / 4 || (vz_ < -1500 && g_t > TICKS))) { gst = G_FLY; g_t = 0; }
        if (!moving) { roll_t = 0; ball_stopped(); }
        break; }
    case G_PUTT:
        if (sw_st == SW_READY) {
            if (keys & (KEY_LEFT | KEY_RIGHT)) {
                aim_spd += dt / 64; if (aim_spd > 600) aim_spd = 600;
                int step = (6 + aim_spd) * dt / TICKS + 1;
                gaim = (gaim + ((keys & KEY_LEFT) ? -step : step)) & 4095;
            } else aim_spd = 0;
            if (pressed & KEY_A) { sw_st = SW_UP; putt_m = 0; putt_dir = 1; }
            else if ((pressed & KEY_UP) && lie != C_GREEN) { golf_shot_setup(-1); g_snd.step = 1; }   /* chip instead */
        } else {
            putt_m += putt_dir * 90 * dt / TICKS;
            if (putt_m >= 100) { putt_m = 100; putt_dir = -1; }
            if (putt_m <= 0 && putt_dir < 0) { putt_m = 0; putt_dir = 1; }
            if (pressed & KEY_A) { putt(putt_m); gst = G_ROLL; g_t = 0; roll_t = 0; sw_st = SW_READY; }
            if (pressed & KEY_B) sw_st = SW_READY;
        }
        break;
    case G_HOLE:
        if (g_t > TICKS * 3 / 2 && (pressed & KEY_A)) { gst = G_CARD; g_t = 0; }
        break;
    case G_CARD:
        if (g_t > TICKS && (pressed & KEY_A)) {
            if (ghole + 1 < GC_NHOLES) { ghole++; golf_hole_start(); }
            else return gtot < ctot ? 1 : gtot == ctot ? 3 : 2;
        }
        break;
    }
    return 0;
}

/* ------------------------------------------------------------ drawing */
static void g_info(void)
{
    const GolfHole *h = H_();
    char b[48], *q;
    hud_rect(0, 0, 240, 11, COL_BLACK);
    q = put_str(b, "HOLE "); q = put_int(q, ghole + 1); q = put_str(q, " PAR "); q = put_int(q, h->par);
    q = put_str(q, " "); q = put_int(q, h->yards); put_str(q, "YD");
    hud_text(3, 2, b, COL_WHITE, 1);
    int pending = gst == G_AIM || gst == G_PUTT || (gst == G_SWING && sw_st != SW_HIT);
    q = put_str(b, "STROKE "); put_int(q, gstroke + pending);
    hud_text(186, 2, b, COL_YELLOW, 1);
}
static void g_wind(int x, int y)
{
    char b[16], *q;
    hud_rect(x - 9, y - 9, 19, 19, COL_BLACK);
    /* the arrow points where the wind blows, on screen (relative to the view's up) */
    int a = (wind_a - iatan2(ov_s, ov_c) - 1024) & 4095;
    if (gst == G_SWING || gst == G_FLY3) a = (wind_a - gaim - 1024) & 4095;
    int c = icos(a), s = isin(a);
    for (int k = -7; k <= 7; k++) hud_px(x + (k * c >> 14), y + (k * s >> 14), COL_WHITE);
    hud_rect(x + (7 * c >> 14) - 1, y + (7 * s >> 14) - 1, 3, 3, COL_YELLOW);
    q = put_int(b, wind_s / 10); q = put_str(q, "."); q = put_int(q, wind_s % 10); put_str(q, "M/S");
    hud_text(x - 18, y + 11, b, COL_WHITE, 1);
}
static void draw_meter(void)
{
    #define MX(m) (30 + ((m) + 15) * 180 / 125)
    hud_rect(28, 140, 184, 9, COL_BLACK);
    hud_rect(MX(0), 141, MX(100) - MX(0), 7, gcol[C_FAIR][0][0]);
    hud_rect(MX(100), 141, MX(110) - MX(100), 7, COL_RED);
    for (int k = 25; k <= 100; k += 25)
        hud_rect(MX(k), 141, 1, 3, COL_BLACK);
    hud_rect(MX(-GOLF_YELLOW), 141, MX(GOLF_YELLOW) - MX(-GOLF_YELLOW) + 1, 7, COL_YELLOW);
    if (sw_st >= SW_DOWN) hud_rect(MX(sw_pow), 139, 1, 11, COL_WHITE);
    int m = sw_st == SW_READY ? 0 : sw_st >= SW_COMMIT ? sw_acc : sw_m;
    hud_rect(MX(m) - 1, 138, 3, 13, COL_WHITE);
    #undef MX
}
static void golf_draw(void)
{
    char b[48], *q;
    const GolfHole *h = H_();
    if (gst == G_SWING || gst == G_FLY3) {
        if (!g3d_ok) { draw3d_ground(); draw3d_trees(); g3d_ok = 1; }   /* the camera stays put for the whole shot */
        hud_blit(&g3d_img, 0, 0);
        draw3d_pin();
        int f = sw_fr;
        int feet = 120 - golfer_head[0];
        for (int i = -3; i <= 3; i++) {
            int half = 16 - i * i;
            hud_rect(feet - half + 3, BALL_SY - golfer_head[1] + i - 1, 2 * half, 1, gshadow);
        }
        hud_blit(golfer_img[f], 120 - golfer_head[0] + golfer_pos[f][0], BALL_SY - golfer_head[1] + golfer_pos[f][1]);
        if (gst == G_FLY3) trace_ball();
        if (gst == G_SWING && sw_st != SW_HIT) draw3d_ball(gbx, gby, 0);
        else draw3d_ball(bx_, by_, bz_);
        g_info();
        g_wind(222, 26);
        if (gst == G_SWING) {
            q = put_str(b, clubs[gclub].name);
            q = put_str(q, "  "); q = put_int(q, to_yd(clubs[gclub].carry)); put_str(q, "YD");
        } else {
            q = put_int(b, to_yd(dist_m(last_x, last_y, bx_, by_))); put_str(q, "YD");
        }
        hud_rect(0, 128, 90, 10, COL_BLACK); hud_text(3, 130, b, COL_WHITE, 1);
        if (gst == G_SWING) {
            draw_meter();
            if (sw_st != SW_READY) {
                q = put_str(b, "POWER ");
                q = put_int(q, sw_st == SW_UP ? sw_m : sw_pow);
                put_str(q, "%");
                hud_rect(170, 128, 70, 10, COL_BLACK);
                hud_text(174, 130, b, COL_YELLOW, 1);
            }
            hud_rect(0, 150, 240, 10, COL_BLACK);
            text_c(151, sw_st == SW_READY ? "A: SWING   B: BACK TO AIM" : sw_st == SW_UP ? "A: SET THE POWER" : sw_st == SW_DOWN ? "A: HIT IN THE YELLOW" : "", COL_WHITE, 1);
        }
    } else if (gst == G_CARD) {
        hud_rect(0, 0, 240, 160, COL_BLACK);
        text_c(6, "GULL ISLAND GOLF LINKS", COL_YELLOW, 1);
        hud_text(4, 26, "HOLE", COL_WHITE, 1); hud_text(4, 40, "PAR", COL_WHITE, 1);
        hud_text(4, 54, "YOU", COL_YELLOW, 1); hud_text(4, 68, g_cpu, COL_WHITE, 1);
        int ptot = 0;
        for (int i = 0; i < GC_NHOLES; i++) {
            int x = 40 + i * 18;
            put_int(b, i + 1); hud_text(x, 26, b, COL_WHITE, 1);
            put_int(b, gc_holes[i].par); hud_text(x, 40, b, COL_WHITE, 1); ptot += gc_holes[i].par;
            if (i <= ghole) {
                put_int(b, gscore[i]); hud_text(x, 54, b, gscore[i] < gc_holes[i].par ? COL_RED : COL_YELLOW, 1);
                put_int(b, cscore[i]); hud_text(x, 68, b, COL_WHITE, 1);
            }
        }
        put_int(b, ptot); hud_text(206, 40, b, COL_WHITE, 1);
        hud_text(206, 26, "TOT", COL_WHITE, 1);
        put_int(b, gtot); hud_text(206, 54, b, COL_YELLOW, 1);
        put_int(b, ctot); hud_text(206, 68, b, COL_WHITE, 1);
        if (ghole + 1 >= GC_NHOLES) text_c(96, gtot < ctot ? "YOU BEAT BUCK!" : gtot == ctot ? "ALL SQUARE WITH BUCK" : "BUCK WINS THE ROUND", COL_YELLOW, 2);
        else {
            int d = gtot - ctot;
            q = put_str(b, d < 0 ? "YOU LEAD BY " : d > 0 ? "BUCK LEADS BY " : "ALL SQUARE");
            if (d) put_int(q, d < 0 ? -d : d);
            text_c(96, b, COL_WHITE, 1);
        }
        if (g_t > TICKS) text_c(146, ghole + 1 >= GC_NHOLES ? "A: BACK TO THE CLUBHOUSE" : "A: NEXT HOLE", COL_WHITE, 1);
        return;
    } else {                                                   /* overhead: aim, putt, watch the ball */
        hud_blit(&govh_img, 0, 0);

        if (gst == G_AIM || gst == G_PUTT) {
            int carry = gst == G_PUTT ? 0 : clubs[gclub].carry;
            if (gst == G_AIM && lie == C_ROUGH) carry = carry * (gclub >= 5 ? 92 : 82) / 100;
            if (gst == G_AIM && lie == C_SAND) carry = carry * (gclub == 6 ? 88 : 55) / 100;
            int len = gst == G_PUTT ? dist_m(gbx, gby, P8(h->px), P8(h->py)) + 2 : carry;
            int steps = len * 256 / ov_mpp + 1; if (steps > 160) steps = 160;
            for (int k = 1; k <= steps; k++) {
                s32 x = gbx + (icos(gaim) * (len * 256 * k / steps) >> 14), y = gby + (isin(gaim) * (len * 256 * k / steps) >> 14);
                int sx, sy; ov_w2s(x, y, &sx, &sy);
                if (sx >= 0 && sx < 240 && sy >= 12 && sy < 140 && (k & 3) != 3) hud_px(sx, sy, COL_WHITE);
                if (k == steps && gst == G_AIM) {                 /* where a full swing lands */
                    for (int a = 0; a < 4096; a += 256) hud_px(sx + (4 * icos(a) >> 14), sy + (4 * isin(a) >> 14), COL_YELLOW);
                }
            }
        }
        if (gst == G_PUTT) {                                     /* the green's slope: arrows downhill */
            for (int y = 24; y < 140; y += 18)
            for (int x = 12; x < 240; x += 20) {
                s32 fx = ov_c * ov_mpp >> 14, fy = ov_s * ov_mpp >> 14;
                s32 wx = ov_x + (-ov_s * ov_mpp >> 14) * (x - 120) - fx * (y - 80), wy = ov_y + (ov_c * ov_mpp >> 14) * (x - 120) - fy * (y - 80);
                if (gc_code(wx, wy) != C_GREEN) continue;
                int ax, ay; green_slope(wx, wy, &ax, &ay);
                int sx = (-ax * ov_s + ay * ov_c) >> 14, sy = -((ax * ov_c + ay * ov_s) >> 14);
                int L = isqrt((u32)(sx * sx + sy * sy)); if (L < 4) continue;
                int n = L / 8 + 2; if (n > 6) n = 6;
                for (int k = 0; k < n; k++) hud_px(x + sx * k / L, y + sy * k / L, gcol[C_GREEN][0][0] == gcol[C_FAIR][0][1] ? COL_WHITE : gcol[C_FAIR][0][1]);
                hud_px(x + sx * n / L, y + sy * n / L, COL_WHITE);
            }
        }
        ov_pin();
        if (gst == G_FLY) trace_ball();
        if (gst == G_AIM || gst == G_PUTT) ov_ball(gbx, gby, 0); else ov_ball(bx_, by_, bz_);
        g_info();
        if (gst != G_PUTT && gst != G_ROLL) g_wind(222, 26);
        hud_rect(0, 140, 240, 20, COL_BLACK);
        static const char *const lies[7] = { "OUT", "ROUGH", "FAIRWAY", "GREEN", "TEE", "BUNKER", "WATER" };
        int dm = dist_m(gst == G_AIM || gst == G_PUTT ? gbx : bx_, gst == G_AIM || gst == G_PUTT ? gby : by_, P8(h->px), P8(h->py));
        if (gst == G_AIM) {
            q = put_str(b, clubs[gclub].name); q = put_str(q, " "); q = put_int(q, to_yd(clubs[gclub].carry)); q = put_str(q, "YD   ");
            q = put_str(q, lies[lie]); q = put_str(q, "   PIN "); q = put_int(q, to_yd(dm)); put_str(q, "YD");
            hud_text(4, 142, b, COL_YELLOW, 1);
            hud_text(4, 151, "LEFT/RIGHT AIM  UP/DOWN CLUB  A: READY", COL_WHITE, 1);
        } else if (gst == G_PUTT) {
            int ft = dist_m(gbx, gby, P8(h->px), P8(h->py)) * 328 / 100;
            s32 ddx = (gbx - P8(h->px)) >> 4, ddy = (gby - P8(h->py)) >> 4;
            ft = isqrt((u32)(ddx * ddx + ddy * ddy)) * 328 / 1600;
            q = put_str(b, "PUTT  "); q = put_int(q, ft); q = put_str(q, " FT TO THE CUP");
            hud_text(4, 142, b, COL_YELLOW, 1);
            if (sw_st == SW_READY) hud_text(4, 151, lie != C_GREEN ? "LEFT/RIGHT AIM  UP: CHIP  A: STROKE" : "LEFT/RIGHT: AIM   A: START THE STROKE", COL_WHITE, 1);
            else {
                hud_rect(60, 151, 120, 7, COL_WHITE); hud_rect(61, 152, putt_m * 118 / 100, 5, putt_m > 80 ? COL_RED : COL_YELLOW);
                q = put_int(b, putt_max * putt_m * 328 / 160000); put_str(q, " FT");   /* flat-green roll */
                hud_text(186, 151, b, COL_WHITE, 1);
                hud_text(4, 151, "A: HIT", COL_WHITE, 1);
            }
        } else {
            q = put_int(b, to_yd(dist_m(last_x, last_y, bx_, by_)));
            q = put_str(q, "YD   "); q = put_int(q, to_yd(dm)); put_str(q, "YD TO PIN");
            text_c(146, b, COL_WHITE, 1);
        }
        if (gst == G_HOLE) {
            hud_rect(40, 60, 160, 34, COL_BLACK);
            q = put_str(b, "YOU "); q = put_int(q, gscore[ghole]); q = put_str(q, "   "); q = put_str(q, g_cpu); q = put_str(q, " "); put_int(q, cscore[ghole]);
            text_c(66, banner_t > 0 && banner ? banner : score_name(gscore[ghole] - h->par), COL_YELLOW, 1);
            text_c(80, b, COL_WHITE, 1);
            if (g_t > TICKS * 3 / 2) { hud_rect(0, 150, 240, 10, COL_BLACK); text_c(151, "A: SCORECARD", COL_WHITE, 1); }
            return;
        }
    }
    if (banner_t > 0 && banner) { hud_rect(0, 11, 240, 10, COL_BLACK); text_c(12, banner, COL_YELLOW, 1); }
}
