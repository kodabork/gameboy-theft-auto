/* Your car is a body that bends (v3.22). Its picture is stretched over the shape it was photographed from: tools/car_depth.py knows how far
   away every 8th pixel of it is, so each of those points is a place on the car. A knock moves a grid of points inside the car (dent_hit), the
   places on the car move with them, and the picture is drawn again between where they are now (dent_warp). Undamaged, nothing of this runs.
   Lengths in 1/256 m; the car's own directions: x forward, y left, z up. */
#define DENT_X 11
#define DENT_Y 5
#define DENT_Z 4
#define DENT_COLS 30                                /* points across a picture, at most (226 pixels) */
#define DENT_ROWS 18
#ifdef HOST
#define DENT_ARM
#else
#define DENT_ARM __attribute__((noinline, section(".romcode"), target("arm")))      /* (sums: quicker so, even from ROM) */
#endif
#define DENT_CODE __attribute__((noinline, section(".romcode")))
static inline __attribute__((always_inline)) int dent_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#define iabs(v) ((v) < 0 ? -(v) : (v))
typedef struct { u8 x, y, z, pad; } DentPoint;      /* 1/128 m, + 128 */
EWRAM_BSS DentPoint dent_grid[DENT_X][DENT_Y][DENT_Z];
EWRAM_BSS int dent_look;                            /* 0: no dents; else another number for every shape */
/* where the net's points are now: x and y in 1/16 pixel, 12 bits each, and the top byte how far it was pushed away from the camera, 1/64 m (one more: the last is read with the one below it) */
EWRAM_BSS static u32 dent_net[DENT_COLS * DENT_ROWS + 1];
/* The picture being made, some columns at a time (dent_more). row: the net's lines, followed from left to right: height << 16 | the picture's column there, in
   1/256 pixel, and its step to the next column; the light << 16 | its step; columns left in this field of the net << 16 | which field. warp.s has the offsets. */
typedef struct { u32 yu, dyu, light; int left; } DentRow;
/* the view, for dent_points: the camera's distance and 2^20 / that; the picture's first row below the camera and the step to the net's next line, in 1/4096 m;
   the same step in lines of the net of level 0; from there (away from the camera, right, up) to the grid, 1/1024; cs, sn and my, the turned car's axes;
   ku: 1/4096 m to 1/16 pixel */
typedef struct { int far, kf, v0, dv, line, ax, bx, cx, ay, by, cy, kz, cz, cs, sn, sny, csy, ku, most, tall; } DentView;
typedef struct { int x, w, h, nx, ny; const u32 *cent; const u8 *pix; u32 *col; u8 *out; const u32 *net; const u8 *shades; const u16 *recip; int tall; DentRow row[DENT_ROWS]; DentView view; const s8 *nets; int across, most, ox; const u8 *from; u32 key; int id, slot; } DentJob;
EWRAM_BSS static DentJob dent_job;
#ifndef HOST
_Static_assert(__builtin_offsetof(DentJob, row) == 52 && __builtin_offsetof(DentJob, recip) == 44 && __builtin_offsetof(DentJob, cent) == 20 && sizeof(DentRow) == 16 && DENT_ROWS == 18, "warp.s DentJob");
#endif
#define DENT_KINDS (69 * 4 + 6 * 256 + 2048)            /* in dent_data (tools/pack_dents.py): what each colour is; 256 on: the metal under it; then the rear windows */
#define DENT_WINDOWS (DENT_KINDS + 512)
#ifdef HOST
u8 dent_data[1 << 20] __attribute__((aligned(4)));
#else
extern const u8 dent_data[];
#endif

/* how big the car is: half length, half width, height */
static inline __attribute__((always_inline)) void dent_size(int set, int *hl, int *hw, int *h) { *hl = car_dims[set][0] * 16; *hw = car_dims[set][1] * 16; *h = car_lamps[set][4] * 16; }
static inline __attribute__((always_inline)) int dent_add(int a, int d, int most) { const int b = a + d; return b > most ? a > most ? a : most : b < -most ? a < -most ? a : -most : b; }      /* (never back because the limit is lower here) */
/* A knock at (x, y, z) on car set `set`, pushing toward (nx, ny) (1/1024), `deep` into the body, `wide` round the place; seed: how it crumples.
   The grid takes it a slice at a time (dent_bend, from the car's tail to its nose), in the frames after the crash. */
EWRAM_BSS static struct { int deep, set, x, y, z, nx, ny, per; u32 seed; int i; } knock;      /* deep: 0 none; per: 2^16 / wide; i: the next slice */
EWRAM_BSS static int dent_far;                      /* the farthest anything in the rear half has moved */
/* What a crash leaves besides the bent metal: paint scraped off where it hit, a cracked rear window, broken tail lamps. Painted into the bent picture
   when it is made (dent_mark), on places of the car, so they stay where they are when it turns. x, y, z: 1/16 m; side: 0 rear, 1 front, 2 left, 3 right */
#define DENT_MARKS 6
typedef struct { s8 x, y; u8 z, side, deep, seed, pad[2]; } DentMark;
EWRAM_BSS static DentMark dent_marks[DENT_MARKS];
EWRAM_BSS static struct { u8 n, window, lamps, seed; } dent_broke;      /* marks; the rear window: 1 cracked, 2 worse; lamps: bit 0 left, bit 1 right */
EWRAM_BSS static int dent_hurts;                    /* where it was hit, to be saved: 2 bits how hard for the rear, front, left, right; 8, 9 the broken lamps; 10 the front hit was on the right; 11 to 14 what hangs: the doors, the bumpers (the lids: by how hard) */
EWRAM_BSS static int dent_count;                    /* the last number given out: never starts again, or a repaired car's next dents would find the pictures of the old ones (DENT_KEY) */
EWRAM_BSS static int dent_moved;                    /* and since the last new number */
DENT_CODE void dent_clear(void) { dent_far = 0; for (u32 *p = (u32 *)dent_grid, *e = (u32 *)(dent_grid + DENT_X); p < e; p++) *p = 0x808080; dent_look = 0; dent_moved = 0; knock.deep = 0; *(u32 *)&dent_broke = 0; dent_hurts = 0; loose_on = 0; }
CAR_ROM static void loose_knock(int set, int side, int x, int y, int deep);
DENT_CODE int dent_where(void) { return dent_hurts | dent_broke.lamps << 8 | (loose_on & 0x3c) << 9; }
DENT_CODE void dent_lamps_out(int lamps) { dent_broke.lamps = (u8)lamps; }
/* how far it bends at most, 1/128 m (near the knock; elsewhere), and how crooked: with more than this it looked melted beside the other cars, not hit */
#ifndef DENT_LIM
#define DENT_ROUGH 10
#define DENT_LIM 54
#define DENT_LIM_FAR 10
#endif
#ifndef DENT_SEEN
#define DENT_SEEN 6                                 /* moved less than this since the last picture (1/128 m): no new one. In a chase there is a bump every second */
#endif
DENT_ARM static void dent_slice(void)
{
    const int i = knock.i, per = knock.per, deep = knock.deep, nx = knock.nx, ny = knock.ny, ends = iabs(nx) > iabs(ny);
    int hl, hw, hh; dent_size(knock.set, &hl, &hw, &hh);
    u32 seed = knock.seed;
    const int dx = ((-hl + 2 * hl * i / (DENT_X - 1)) - knock.x) * per >> 12, far2 = 256 - dx * dx;      /* 16: `wide` away */
    int dy2[DENT_Y], dz2[DENT_Z], most = 0, moved = dent_moved;
    for (int j = 0; j < DENT_Y; j++) { const int d = ((-hw + (hw * j >> 1)) - knock.y) * per >> 12; dy2[j] = far2 - d * d; }
    for (int k = 0; k < DENT_Z; k++) { const int d = (hh * k / (DENT_Z - 1) - knock.z) * (per - (per >> 2)) >> 12; dz2[k] = d * d; }
    u32 *to = (u32 *)dent_grid[i];
    const int lx = deep * nx, ly = deep * ny;                     /* (at most 110 * 1024) */
    for (int j = 0; j < DENT_Y; j++) for (int k = 0; k < DENT_Z; k++, to++) {
        const u32 was = *to;
        const int x = (int)(was & 255) - 128, y = (int)(was >> 8 & 255) - 128, z = (int)(was >> 16 & 255) - 128;
        seed = seed * 1664525 + 1013904223;
        int g = dy2[j] - dz2[k];                                  /* 256 at the place, 0 from `wide` on */
        if (g < 0) g = 0;
        int shake = g;                                            /* only where it was hit (owner: a crash at the front must not show at the back) */
        if (!k) { g >>= 2; shake >>= 2; }                                          /* the floor and the wheels hardly move, the cabin is stiff */
        if (k == DENT_Z - 1) { g >>= 3; shake >>= 4; }                              /* (a crooked roof only shows as odd patches) */
        const int r1 = (int)seed >> 24, r2 = (int)(seed << 8) >> 24, r3 = (int)(seed << 16) >> 24, far = g < 64;      /* (away from the knock the limits are lower) */
        const int rough = shake * deep >> DENT_ROUGH, hard = g * (256 + r1) >> 8;
        int nx1 = rough * r2 >> 8, ny1 = rough * r3 >> 8, nz1 = k ? rough * r1 >> 8 : 0;
        if (g) { nx1 += hard * (lx >> 10) >> 9; ny1 += hard * (ly >> 10) >> 9; if (ends && k == DENT_Z - 2) nz1 += (hard * deep >> 9) * 85 >> 8; }      /* the bonnet folds up */
        nx1 = dent_add(x, nx1, far ? DENT_LIM_FAR * 3 / 2 : DENT_LIM); ny1 = dent_add(y, ny1, far ? DENT_LIM_FAR : DENT_LIM * 5 / 9); nz1 = dent_add(z, nz1, far ? DENT_LIM_FAR * 3 / 4 : DENT_LIM / 3);
        *to = (u32)((nx1 + 128) | (ny1 + 128) << 8 | (nz1 + 128) << 16);
        { const int m = iabs(nx1 - x) + iabs(ny1 - y) + iabs(nz1 - z); if (m > moved) moved = m; }
        const int ax = iabs(nx1), ay = iabs(ny1), az = iabs(nz1);
        if (ax > most) most = ax;
        if (ay > most) most = ay;
        if (az > most) most = az;
    }
    dent_moved = moved;
    if (i <= DENT_X / 2 && most > dent_far) dent_far = most;
    knock.seed = seed;
    if (++knock.i == DENT_X) { knock.deep = 0; if (dent_moved >= DENT_SEEN) { if (++dent_count > 255) dent_count = 1; dent_look = dent_count; dent_moved = 0; } }
}
/* how far the tail lamps may have moved, in pixels of the large pictures at most: where dent_lamps looks for them (the grid: 1/128 m, hl: 1/256 m) */
static inline __attribute__((always_inline)) int dent_reach(int set)
{
    int hl, hw, hh; dent_size(set, &hl, &hw, &hh);
    return 3 + dent_far * spr_frames[set * CAR_SET_FRAMES + 16].w * 3 / (hl * 2);      /* (half as much again: the near end is drawn larger, and up and across add up) */
}
DENT_CODE int dent_bend(int n) { if (!knock.deep) return 0; while (n-- && knock.deep) dent_slice(); return 1; }
/* which marks this knock leaves. Few and big ones: a car that has been hit all over keeps the hardest */
DENT_CODE static void dent_leave(int set, int x, int y, int nx, int ny, int deep, u32 seed)
{
    int hl, hw, hh; dent_size(set, &hl, &hw, &hh);
    int side = iabs(nx) > iabs(ny) ? nx < 0 : ny < 0 ? 2 : 3;
    if (side < 2 && (side ? x < 0 : x > 0)) side = y > 0 ? 2 : 3;            /* (pushed forward by something at the front half, a corner: not a knock from behind) */
    { const int hard = deep < 30 ? 1 : deep < 70 ? 2 : 3, was = dent_hurts >> side * 2 & 3;
      if (hard > was) { dent_hurts += (hard - was) << side * 2; if (side == 1) dent_hurts = (dent_hurts & ~1024) | (y < 0 ? 1024 : 0); } }
    { const int was = loose_on; loose_knock(set, side, x, y, deep); if (loose_on != was) dent_moved = DENT_SEEN; }
    if (side && deep < 25) return;                                          /* (behind, where you look, every knock counts) */
    if (!side && deep < 30) deep = 30;
    seed = (seed ^ seed >> 15) * 1664525 + 1013904223; seed ^= seed >> 13;
    x = dent_clamp(x, -hl, hl); y = dent_clamp(y, -hw, hw);
    const int mx = x >> 4, my = y >> 4;
    int at = -1, news = 0;
    for (int k = 0; k < dent_broke.n && at < 0; k++) if (dent_marks[k].side == side && iabs(dent_marks[k].x - mx) + iabs(dent_marks[k].y - my) < 10) at = k;      /* (0.6 m) */
    if (at < 0) {
        if (dent_broke.n < DENT_MARKS) at = dent_broke.n++;
        else { at = 0; for (int k = 1; k < DENT_MARKS; k++) if (dent_marks[k].deep < dent_marks[at].deep) at = k; }
        if (at == dent_broke.n - 1) dent_marks[at].deep = 0;
    }
    if (deep > dent_marks[at].deep + 8) {
        dent_marks[at] = (DentMark){ (s8)mx, (s8)my, (u8)((hh * (90 + (int)(seed >> 24 & 63)) >> 8) >> 4), (u8)side, (u8)deep, (u8)(seed >> 16), { 0, 0 } };
        news = 1;
    }
    if (!side && deep >= 45 && dent_broke.window < 2 && *(const u32 *)(dent_data + DENT_WINDOWS + set * 8)) { dent_broke.window++; dent_broke.seed = (u8)(seed >> 8); news = 1; }
    int lamp = 0;
    if (!side) lamp = y > hw / 5 ? 1 : y < -hw / 5 ? 2 : deep >= 50 ? 1 + (int)(seed >> 7 & 1) : 0;
    if (side > 1 && deep >= 35 && x < -hl * 5 / 8) lamp = side == 2 ? 1 : 2;
    if (lamp & ~dent_broke.lamps) { dent_broke.lamps |= (u8)lamp; news = 1; }
    if (news) dent_moved = DENT_SEEN;                                       /* a new picture, however little it bent */
}
DENT_CODE void dent_hit(int set, int x, int y, int z, int nx, int ny, int deep, int wide, u32 seed)
{
    if (knock.deep && deep <= knock.deep) return;                       /* (several in one crash: the hardest counts) */
    dent_bend(knock.i ? DENT_X : 0);
    dent_leave(set, x, y, nx, ny, deep, seed);
    knock.deep = deep; knock.set = set; knock.x = x; knock.y = y; knock.z = z; knock.nx = nx; knock.ny = ny; knock.per = 65536 / wide; knock.seed = seed; knock.i = 0;
}
#ifdef HOST
/* for tools/street_test.c: is the car hurt at this end (1 front, -1 rear) and nowhere near the other? */
int dent_only_at(int end)
{
    int moved[DENT_X] = { 0 };
    for (int i = 0; i < DENT_X; i++) for (int n = 0; n < DENT_Y * DENT_Z; n++) moved[i] |= (((const u32 *)dent_grid[i])[n] & 0xffffff) != 0x808080;
    for (int n = 0; n < dent_broke.n; n++) if (dent_marks[n].side != (end > 0)) return 0;
    if (end > 0 && (dent_broke.window || dent_broke.lamps)) return 0;
    return moved[end > 0 ? DENT_X - 1 : 0] && !moved[end > 0 ? 0 : DENT_X - 1] && !moved[end > 0 ? 1 : DENT_X - 2];
}
#endif

/* the view of picture id (level 0 or 1) as it is stored; mirror: it will be shown mirrored */
DENT_CODE static void dent_view(int id, int mirror)
{
    DentJob *j = &dent_job; DentView *k = &j->view;
    const int set = id / CAR_SET_FRAMES; int i = id - set * CAR_SET_FRAMES; const int level = i >= 33; if (level) i -= 33;
    const SprFrame *f = &spr_frames[id], *f0 = level ? f - 33 : f;
    const u8 *car = dent_data + ((const u32 *)dent_data)[set];
    const int w0 = (f0->w + 7) >> 3, h0 = (f0->h + 7) >> 3, cs = icos(i * 64) >> 4, sn = -isin(i * 64) >> 4, flip = mirror ? -1 : 1;
    int hl, hw, hh; dent_size(set, &hl, &hw, &hh);
    const int kx = ((DENT_X - 1) << 17) / hl, ky = flip * (((DENT_Y - 1) << 17) / hw), kz = ((DENT_Z - 1) << 18) / hh;
    k->far = *(const u16 *)car; k->kf = (1 << 20) / k->far; k->ku = 65536 / f->upx;
    k->tall = !level;                                                   /* the large pictures: lines 16 pixels apart, not 8 */
    k->line = level ? (f0->h << 8) / f->h : 512; k->most = h0;
    k->v0 = f0->oy * 139 + (576 << 4); k->dv = k->line * 139 >> 5;                /* the camera is 576 up (tools/car_camera.py) */
    k->ax = cs * kx >> 10; k->bx = sn * kx >> 10; k->cx = hl * kx;
    k->ay = sn * ky >> 10; k->by = -cs * ky >> 10; k->cy = hw * (ky * flip);
    k->kz = kz; k->cz = 576 * kz;
    k->cs = cs; k->sn = sn; k->sny = sn * flip; k->csy = -cs * flip;
    j->nets = (const s8 *)car + 2 + 33 * 2 + ((const u16 *)car)[1 + i];
    j->across = level ? (f0->w << 8) / f->w : 256; j->most = w0; j->ox = f0->ox;
}
#ifndef HOST
void dent_points(const DentView *k, u32 *to, const s8 *net, int u, int x, int right, int ny);
_Static_assert(sizeof(DentView) == 80 && __builtin_offsetof(DentView, ax) == 20 && __builtin_offsetof(DentView, cs) == 52 && __builtin_offsetof(DentView, most) == 72 && DENT_Z * 4 == 16 && DENT_Y == 5, "warp.s DentView");
#ifdef DENT_C
#define dent_points dent_points_c
#endif
#endif
#define DENT_MIX(a, b, f) (((a) << 8) + ((b) - (a)) * (f))
/* One column of the net: ny + 1 points. to: where they go, the column before lies in front of them (left: there is one); net: their depths;
   u: 1/256 m right of the camera; x: where the column is undamaged, 1/16 pixel; right: the farthest it may go. The game uses warp.s.
   x and z of a grid point are mixed together, in the halves of a word. */
#if defined(HOST) || defined(DENT_C)
DENT_CODE void dent_points(const DentView *k, u32 *to, const s8 *net, int u, int x, int right, int ny)
{
    int above = 0, v16 = k->v0, line = 128;
    for (int b = 0; b <= ny; b++, v16 += k->dv, line += k->line) {
        const int nb = line >> 8, t = net[nb > k->most ? k->most : nb] * 16, v = v16 >> 4, grow = (k->far + t) * k->kf >> 10;      /* farther away is smaller: 1/1024 */
        const int r = u * grow >> 10;
        const int gx = dent_clamp((t * k->ax + r * k->bx + k->cx) >> 10, 0, (DENT_X - 1) * 256 - 1);      /* its place in the grid, 24.8 */
        const int gy = dent_clamp((t * k->ay + r * k->by + k->cy) >> 10, 0, (DENT_Y - 1) * 256 - 1);
        const int gz = dent_clamp((k->cz - (v * grow >> 10) * k->kz) >> 10, 0, (DENT_Z - 1) * 256 - 1);
        const u32 *p = (const u32 *)&dent_grid[gx >> 8][gy >> 8][gz >> 8], M = 0x00FF00FFu;
        const int fx = gx & 255, fy = gy & 255, fz = gz & 255;
        u32 e[2]; int g[2];                                                      /* x and z; y */
        for (int i = 0; i < 2; i++, p += DENT_Y * DENT_Z) {
            const u32 s0 = DENT_MIX(p[0] & M, p[1] & M, fz) >> 8 & M, s1 = DENT_MIX(p[DENT_Z] & M, p[DENT_Z + 1] & M, fz) >> 8 & M;
            const int q0 = p[0] & 0xff00, q1 = p[1] & 0xff00, q2 = p[DENT_Z] & 0xff00, q3 = p[DENT_Z + 1] & 0xff00;
            const int t0 = q0 + ((q1 - q0) * fz >> 8), t1 = q2 + ((q3 - q2) * fz >> 8);
            e[i] = DENT_MIX(s0, s1, fy) >> 8 & M; g[i] = t0 + ((t1 - t0) * fy >> 8);
        }
        const u32 xz = DENT_MIX(e[0], e[1], fx);
        const int dx = (int)(xz & 0xffff) - 32768, dz = (int)(xz >> 16) - 32768, dy = g[0] + ((g[1] - g[0]) * fx >> 8) - 32768;      /* 1/32768 m */
        const int dt = (dx * k->cs + dy * k->sny) >> 13, dr = (dx * k->sn + dy * k->csy) >> 13, back = dt * k->kf >> 10;      /* 1/4096 m; 1 / far */
        /* across and down the screen; 2048 - grow: very nearly 1 / grow */
        const int near = 2048 - grow, du = (dr * near - u * back) >> 10, dv = ((-dz >> 3) * near - v * back) >> 10;
        /* never folded over: every point stays right of the one before it and below the one above it */
        const int left = x ? (int)(to[-DENT_ROWS] & 0xfff) + 16 : 0;
        const int down = b * 128 << k->tall, bottom = ny * 128 << k->tall;
        int px = x + (du * k->ku >> 12), py = down + (dv * k->ku >> 12);
        if (px > right) px = right;
        if (px < left) px = left;
        const int low = bottom - (ny - b) * 16;
        if (py > low) py = low;
        if (py < above) py = above;
        if (b == ny) py = bottom;                                              /* (the top one: see below) */
        if (!b) py = 0;
        above = py + 16;
        *to++ = (u32)dent_clamp(dt >> 6, -127, 127) << 24 | (u32)py << 12 | (u32)px;
    }
}
#endif
DENT_CODE static void dent_line(int a)
{
    DentJob *j = &dent_job;
    const int u0 = a * 8 * j->across >> 8, nx = j->nx;                            /* in the picture of level 0 */
    int na = (u0 + 4) >> 3; if (na > j->most) na = j->most;
    dent_points(&j->view, dent_net + a * DENT_ROWS, j->nets + na * (j->view.most + 1), (u0 + j->ox) * 139 >> 4, a * 128, !a ? 0 : nx * 128 - (nx - a) * 16, j->ny);
    /* the outermost pixels stay where they are, so what lies beside them may only move a little: stretched, a bumper's end became a row of spikes */
    if (a && a < nx && (a < 5 || nx - a < 5)) {
        const int most = a * 168, least = nx * 128 - (nx - a) * 168; u32 *p = dent_net + a * DENT_ROWS;
        for (int b = 0; b <= j->ny; b++, p++) { const int px = (int)(*p & 0xfff); if (px > most) *p += (u32)(most - px); else if (px < least) *p += (u32)(least - px); }
    }
    if (a == nx) for (int b = 0; b <= j->ny; b++) { u32 *p = &dent_net[a * DENT_ROWS + b]; *p = (*p & ~0xfffu) | (u32)nx * 128; }      /* the edges stay */
}
#if defined(HOST) || defined(DENT_C)                 /* -DDENT_C: this one in the game too, to compare pictures */
#define NET_X(p) ((int)((p) & 0xfff))
#define NET_Y(p) ((int)((p) >> 12 & 0xfff))
#define NET_IN(p) ((int)(p) >> 24)
/* the next n columns of the bent picture, all on the picture's own pixels; col: first row | end << 8, for now. The game uses warp.s */
#ifdef DENT_C
#define dent_columns dent_columns_c
#endif
DENT_CODE void dent_columns(DentJob *j, int n)
{
    const int h = j->h, ny = j->ny;
    for (; n; n--, j->x++) {
        const int x = j->x, mid = x * 16 + 8;
        u8 *out = j->out + x * h;
        int top = 255, end = 0, r0 = 0; u32 yu0 = 0; int light = 0;
        for (int b = 0; b <= ny; b++) {
            DentRow *q = &j->row[b];
            q->left -= 1 << 16;
            if (q->left < 0) {                                                   /* the next field of the net */
                int a = q->left & 0xffff;
                const u32 *p = j->net + a * DENT_ROWS + b;
                while (a < j->nx - 1 && NET_X(p[DENT_ROWS]) <= mid) a++, p += DENT_ROWS;
                const int x0 = NET_X(p[0]), wide = NET_X(p[DENT_ROWS]) - x0, in = mid - x0, per = j->recip[wide > 1020 ? 1020 : wide];      /* 4096: as wide as it was */
                const int du = per >> 4, dy = (NET_Y(p[DENT_ROWS]) - NET_Y(p[0])) * per >> 11;
                q->yu = ((u32)(NET_Y(p[0]) * 16 + (dy * in >> 4)) << 16) + (u32)(a * 2048 + (du * in >> 4));
                q->dyu = ((u32)dy << 16) + (u32)du;
                /* dents tilt the sheet metal: what now looks up is lighter, what looks down darker */
                const int i0 = NET_IN(p[0]), i1 = NET_IN(p[DENT_ROWS]), j0 = NET_IN(p[1]), j1 = NET_IN(p[DENT_ROWS + 1]);
                const int im = a ? NET_IN(p[-DENT_ROWS]) : i0, ip = a < j->nx - 1 ? NET_IN(p[2 * DENT_ROWS]) : i1;      /* (from both neighbours, so it goes on evenly from field to field) */
                const int s0 = i0 + j0, s1 = i1 + j1;
                int l0 = (i0 - j0) * (16 >> j->tall) + (im - i1) * 4 + 1152 - (s0 > 0 ? s0 * 2 : 0), l1 = (i1 - j1) * (16 >> j->tall) + (i0 - ip) * 4 + 1152 - (s1 > 0 ? s1 * 2 : 0);
                if (!b) l0 = l1 = 1152;                                          /* (the roof keeps its colour) */
                l0 = dent_clamp(l0, 256, 1791); l1 = dent_clamp(l1, 256, 1791);          /* shades 1 to 6, in 1/256 */
                const int dl = (l1 - l0) * du >> 9;
                q->light = (u32)(l0 * 4 + (dl * in >> 4)) << 16 | (dl & 0xffff);
                q->left = (((wide - in + 15) >> 4) - 1) << 16 | a;
            } else { q->yu += q->dyu; q->light += q->light << 16; }
            int r1 = (int)((q->yu + (127u << 16)) >> 24); if (r1 > h) r1 = h;
            const u32 yu1 = q->yu;
            if (b && r1 > r0) {
                const int len = (int)((yu1 >> 16) - (yu0 >> 16)) >> 4, rv = j->recip[len < 9 ? 9 : len > 1020 ? 1020 : len], dv = rv << j->tall;      /* 20.12 */
                int v = ((b - 1) << (15 + j->tall)) + (dv * ((r0 << 8) + 128 - (int)(yu0 >> 16)) >> 8), at = r0, left = r1 - r0, du = (int)(yu1 & 0xffff) - (int)(yu0 & 0xffff), step = left;
                int u = (int)((yu0 & 0xffff) * 2 + du) << 7;
                const int li1 = (int)q->light; int li = (light >> 18) << 15, dli = 0;      /* shade in bits 23.. */
                if (du > 256 || du < -256 || (light ^ li1) >> 26) {               /* slanted, or the light changes on the way: its column and its shade every 4 rows, in the middle of them */
                    step = 4; du = du * rv >> 7; u = ((int)(yu0 & 0xffff) << 8) + du * 2;
                    dli = ((li1 >> 18) - (light >> 18)) * rv; li += dli * 2;
                } else du = 0;                                                   /* else the one in the middle, all the way */
                for (; left > 0; left -= step, at += step, v += dv * step, u += du * step, li += dli * 4) {
                    int shade = li >> 23; if (shade < 1) shade = 1; if (shade > 6) shade = 6;      /* (a field squeezed flat: too far) */
                    const u8 *lut = shade == 4 ? 0 : j->shades + (shade - 1) * 256;
                    int m = left < step ? left : step, w = v, y = at, su = u >> 16;
                    if (su > j->w - 1) su = j->w - 1;
                    if (su < 0) su = 0;
                    const u32 c = j->cent[su];
                    const int t = (int)(c >> 16 & 255), e = (int)(c >> 24) << 12;
                    if (w >= e) continue;
                    while (w < t << 12) { w += dv; y++; if (!--m) break; }
                    if (!m) continue;
                    const u8 *s = j->pix + (int)(c & 0xffff) - t;
                    if (w >= e) continue;
                    if (y < top) top = y;
                    do { const int px = s[w >> 12]; out[y++] = (u8)(lut ? lut[px] : px); w += dv; } while (--m && w < e);
                    end = y;
                }
            }
            r0 = r1; yu0 = yu1; light = (int)q->light;
        }
        j->col[x] = (u32)(top | end << 8);
    }
}
#undef dent_columns
#endif
#ifdef HOST
static void dent_zero(u32 *p, u32 *end) { for (; p < end; p += 8) for (int k = 0; k < 8; k++) p[k] = 0; }
#else
void dent_columns(DentJob *j, int n), dent_zero(u32 *p, u32 *end);      /* warp.s */
#ifdef DENT_C
#define dent_columns dent_columns_c
#endif
#endif
/* The bent picture: from cent and pix (whole, unpacked) to col and out, columns of h rows each. */
DENT_CODE static void dent_begin(int id, int mirror, const u32 *cent, const u8 *pix, u32 *col, u8 *out)
{
    DentJob *j = &dent_job;
    j->id = id; j->cent = cent; j->pix = pix; j->col = col; j->out = out;
    j->w = spr_frames[id].w; j->h = spr_frames[id].h; j->nx = (j->w + 7) >> 3; j->tall = id % CAR_SET_FRAMES < 33; j->ny = (j->h + (8 << j->tall) - 1) >> (3 + j->tall);
    j->x = -j->nx - 1; j->net = dent_net; j->shades = dent_data + CAR_NSETS * 4; j->recip = (const u16 *)(j->shades + 6 * 256);
    for (int b = 0; b < DENT_ROWS; b++) j->row[b].left = 0;
    dent_view(id, mirror);
}
/* goes on with it, about n columns (one of the net counts as DENT_POINT of them); 0: done */
#define DENT_POINT 3
DENT_CODE static int dent_more(int n)
{
    DentJob *j = &dent_job;
    while (j->x < 0) {
        if (n <= 0) return 1;
        dent_line(j->x + j->nx + 1); n -= DENT_POINT;
        if (!++j->x) dent_zero((u32 *)j->out, (u32 *)j->out + ((j->w * j->h + 3) >> 2));      /* (up to 28 bytes more) */
    }
    if (j->x < j->w) {
        if (n > j->w - j->x) n = j->w - j->x;
        if (n > 0) dent_columns(j, n);
        return 1;
    }
    /* a column's rows cover both neighbours', as tools/make_pack.py */
    u32 *col = j->col; int t0 = 255, e0 = 0;
    for (int x = 0; x < j->w; x++) {
        const int t1 = col[x] & 255, e1 = col[x] >> 8, t2 = x + 1 < j->w ? (int)(col[x + 1] & 255) : 255, e2 = x + 1 < j->w ? (int)(col[x + 1] >> 8) : 0;
        int t = t0 < t1 ? t0 : t1, e = e0 > e1 ? e0 : e1;
        if (t2 < t) t = t2;
        if (e2 > e) e = e2;
        col[x] = t < e ? (u32)(x * j->h + t) | (u32)t << 16 | (u32)e << 24 : 255 << 16;
        t0 = t1; e0 = e1;
    }
    return 0;
}
/* where a place on the car (1/256 m) is in the bent picture, 1/16 pixel: across | down << 16 */
typedef struct { int px, py; } DentSpot;
DENT_ARM static DentSpot dent_spot(int x, int y, int z)
{
    const DentJob *j = &dent_job; const DentView *k = &j->view;
    const int id = j->id, set = id / CAR_SET_FRAMES, level = id % CAR_SET_FRAMES >= 33; const SprFrame *f0 = &spr_frames[level ? id - 33 : id];
    if (k->sny != k->sn) y = -y;                                                 /* it will be shown mirrored */
    (void)set;
    const int t = (x * k->cs + y * k->sn) >> 10, r = (x * k->sn - y * k->cs) >> 10, near = (1 << 20) / (1024 + (t * k->kf >> 10));      /* 1/1024 */
    int px = ((r * near >> 10) * 256 / 139 - f0->ox * 16) * (level ? j->w : 1) / (level ? f0->w : 1);
    int py = (((576 - z) * near >> 10) - 576) * 256 / 139 - f0->oy * 16;
    if (level) py = py * j->h / f0->h;
    px = dent_clamp(px, 0, j->w * 16 - 1); py = dent_clamp(py, 0, j->h * 16 - 1);
    const int a = px >> 7, b = py >> (7 + j->tall), fx = px & 127, fy = (py & ((128 << j->tall) - 1)) >> j->tall;
    const u32 *n = j->net + a * DENT_ROWS + b; const u32 p = n[0], q = n[DENT_ROWS], p1 = n[1], q1 = n[DENT_ROWS + 1];
    #define DENT_IN(s, m) ((((int)(p >> s & 0xfff) * (128 - fx) + (int)(q >> s & 0xfff) * fx) * (128 - fy) + ((int)(p1 >> s & 0xfff) * (128 - fx) + (int)(q1 >> s & 0xfff) * fx) * fy) >> 14)
    return (DentSpot){ DENT_IN(0, 0), DENT_IN(12, 0) };
}
/* a line on it, over colours of one kind only: 1 paint, scraped down to the metal, with the shade of its edge under it; 2 glass, cracked; 3 paint, darker; 4 paint, lighter */
DENT_ARM static void dent_stroke(DentSpot p, DentSpot q, int kind)
{
    const DentJob *j = &dent_job; const u8 *kinds = dent_data + DENT_KINDS, *bare = kind == 1 ? kinds + 256 : j->shades + (kind == 3 ? 256 : 4 * 256), *dark = j->shades + 256; const int on = kind == 2 ? 2 : 1;
    const int w = j->w, h = j->h, dx = q.px - p.px, dy = q.py - p.py, flat = iabs(dx) >= iabs(dy), n = (flat ? iabs(dx) : iabs(dy)) / 16 + 1;
    const int sx = dx * 4096 / n, sy = dy * 4096 / n, wide = j->tall ? 2 : 1;
    int x = p.px << 12, y = p.py << 12;
    for (int i = 0; i <= n; i++, x += sx, y += sy) {
        const int cx = x >> 16, cy = y >> 16;
        for (int k = 0; k <= wide; k++) {
            if (kind > 1 && k && k == wide) break;
            const int u = cx + (flat ? 0 : k), v = cy + (flat ? k : 0);
            if ((unsigned)u >= (unsigned)w || (unsigned)v >= (unsigned)h) continue;
            u8 *o = j->out + u * h + v;
            if (kinds[*o] != on) continue;
            *o = kind == 2 ? k ? 132 : 210 : k < wide ? bare[*o] : dark[*o];
        }
    }
}
/* the next of them: n from 0 on; 0: that was all */
DENT_CODE static int dent_mark(int n)
{
    const DentJob *j = &dent_job; const DentView *k = &j->view;
    int hl, hw, hh; dent_size(j->id / CAR_SET_FRAMES, &hl, &hw, &hh);
    const int across = k->sny;                                                   /* of the car's left, away from the camera */
    if (n < dent_broke.n) {
        const DentMark *m = &dent_marks[n]; u32 r = m->seed * 1664525u + 1013904223u;
        const int see = m->side == 0 ? k->cs : m->side == 1 ? -k->cs : m->side == 2 ? -across : across;
        if (see < 220) return 1;                                                /* on the far side */
        /* a dent: its upper edge in the shade, the lower one catches the light; then some scratches side by side (owner: no pixely blobs) */
        #define MARK(along, up) (m->side < 2 ? dent_spot(m->side ? hl : -hl, dent_clamp(m->y * 16 + (along), -hw, hw), m->z * 16 + (up)) : dent_spot(dent_clamp(m->x * 16 + (along) * 3 / 2, -hl, hl), m->side == 2 ? hw : -hw, m->z * 16 + (up)))
        const int wide = 26 + m->deep / 3, tall = 14 + m->deep / 7;
        for (int half = 0; half < 2; half++) {
            const int up = half ? -tall : tall; DentSpot last = MARK(-wide, up >> 2);
            for (int i = 1; i < 5; i++) { static const s8 ax[5] __attribute__((section(".romconst"))) = { -4, -2, 0, 2, 4 }, ay[5] __attribute__((section(".romconst"))) = { 1, 3, 4, 3, 1 }; const DentSpot p = MARK(wide * ax[i] >> 2, up * ay[i] >> 2); dent_stroke(last, p, half ? 4 : 3); last = p; }
        }
        const int lines = 2 + (m->deep > 60), slant = (int)(r >> 20 & 15) - 7;
        for (int i = 0; i < lines; i++) {
            r = r * 1664525 + 1013904223;
            const int from = -wide - 8 + (int)(r >> 26), to = wide + 24 - (int)(r >> 18 & 63), up = (lines - 1 - 2 * i) * 9;
            dent_stroke(MARK(from, up - slant), MARK(to, up + slant), 1);
        }
        return 1;
    }
    if (n > dent_broke.n || !dent_broke.window || k->cs < 300) return 0;
    const u8 *g = dent_data + DENT_WINDOWS + j->id / CAR_SET_FRAMES * 8;
    const int x0 = (s8)g[0] * 16, x1 = (s8)g[1] * 16, z0 = g[2] * 8, z1 = g[3] * 8, half = g[4] * 8, mid = (s8)g[5] * 8, rays = dent_broke.window > 1 ? 7 : 4;
    u32 r = dent_broke.seed * 1664525u + 1013904223u;
    #define PANE(across, down) dent_spot(x0 + ((x1 - x0) * (down) >> 8), mid + (across), z0 + ((z1 - z0) * (down) >> 8))      /* 1/256 m from the middle; 0 to 256 from top to foot */
    const int cy = ((int)(r >> 24) - 128) * half >> 8, cz = 90 + (int)(r >> 16 & 63), tall = iabs(z0 - z1) + iabs(x0 - x1) + 1; DentSpot c = PANE(cy, cz), last = c, first = c;
    for (int i = 0; i < rays; i++) {
        r = r * 1664525 + 1013904223;
        const int a = (i * 4096 + (int)(r >> 21)) / rays, far = half * (int)(150 + (r >> 15 & 127)) >> 8, kink = ((int)(r >> 8 & 127) - 64) * far >> 9;
        const int ca = icos(a) >> 4, sa = isin(a) >> 4, near = far * 5 >> 4;
        #define RAY(d, off) PANE(cy + ((ca * (d) - sa * (off)) >> 10), dent_clamp(cz + (((sa * (d) + ca * (off)) >> 10) * 256) / tall, 0, 256))
        const DentSpot p = RAY(near, kink), q = RAY(far, 0);
        dent_stroke(c, p, 2); dent_stroke(p, q, 2);
        if (i && rays > 4) dent_stroke(last, p, 2);
        if (!i) first = p;
        last = p;
    }
    if (rays > 4) dent_stroke(last, first, 2);
    return 0;
}
#ifdef HOST
void dent_warp(int id, int mirror, const u32 *cent, const u8 *pix, u32 *col, u8 *out) { dent_begin(id, mirror, cent, pix, col, out); while (dent_more(1000)) { } }      /* (tests) */
#endif
