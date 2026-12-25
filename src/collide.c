/* Collision queries. ARM code in IWRAM (called many times per frame). */
#ifndef HOST      /* newmap.h comes in through ground.h: this has to stand before the includes */
#define NM_CODE __attribute__((section(".romcode"), target("thumb")))
#define THUMB_COLL __attribute__((target("thumb")))
#endif
#include "engine.h"
#include "world.h"
#include "ground.h"
#ifdef NEWMAP
#include "newmap.h"
#endif
#ifdef HOST
#include <assert.h>
#define THUMB_COLL
#define PC_ASSERT(x) assert(x)            /* the PC build checks the short cuts against the full test */
#define CHECK_ALL 1
#else
#define PC_ASSERT(x) ((void)0)
#define CHECK_ALL 0
#endif

#if !defined(HOST) && !defined(NEWMAP)
int tm_cell(int u, int v)               /* packed terrain_m (ground.h) */
{
    unsigned b = (unsigned)(u - TRING_A), r = (unsigned)(v - TRING_A);
    if (b < TRING_B - TRING_A && r < TRING_B - TRING_A)  /* inside the grid (the usual case): the water bit */
        return (tring_water[r * 162 + (b >> 3)] >> (b & 7)) & 1 ? TM_WATER : TM_GRID;
    return tring_m[tring_index(u, v)];
}
int tr_cell(int u, int v) { int i = tring_index(u, v); return i >= 0 ? tring_r[i] : 0; }
#endif


#ifndef SCENE_ASM                                   /* scene.s */
/* atan2 without division: normalise to 9 bits, then multiply by a reciprocal table */
int iatan2(int y, int x)
{
    if (x == 0 && y == 0) return 0;
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    int a, hi, lo;
    if (ax >= ay) { hi = ax; lo = ay; } else { hi = ay; lo = ax; }
    while (hi >= 512) { hi >>= 1; lo >>= 1; }
    if (hi == 0) hi = 1;
    int r = (lo * recip_atan[hi]) >> 16;          /* lo/hi in Q8 */
    if (r > 256) r = 256;
    a = atan_tab[r];
    if (ax < ay) a = 1024 - a;
    if (x < 0) a = 2048 - a;
    if (y < 0) a = -a;
    return a & 4095;
}
#endif

#ifndef HOST
__attribute__((section(".romcode"), target("thumb")))   /* rare: ROM (v2.31) */
#endif
int isqrt(u32 v)
{
    u32 r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return (int)r;
}

/* Sea: water cells are solid. Returns a shallow penetration depth with a push-out normal
   (q10) pointing uphill, toward the shore. */
#define MAP_LO (TMAP_ORIGIN + M(6))
#define MAP_HI (TMAP_ORIGIN + TMAP_W * 16 - M(6))
#ifdef HOST
#define ROM_THUMB
#define FAST3_THUMB
#define FAST0_THUMB
#elif defined(NEWMAP)
#define ROM_THUMB __attribute__((section(".romcode"), target("thumb")))   /* compact Thumb code in ROM: frees IWRAM */
#define FAST3_THUMB __attribute__((section(".fast3"), target("thumb"), noinline))   /* Thumb in VRAM (gba.ld GAP3) */
#define FAST0_THUMB __attribute__((section(".fast0"), target("thumb"), noinline))
#else
#define ROM_THUMB __attribute__((section(".romcode"), target("thumb")))
#define FAST3_THUMB ROM_THUMB
#endif
int water_out(int x, int y, int *nx, int *ny);   /* world.c (Thumb, ROM): rare, in the water or off the map */
static int water_push(int x, int y, int *nx, int *ny)
{
    if (x < MAP_LO || x > MAP_HI || y < MAP_LO || y > MAP_HI || ground_mat(x, y) == TM_WATER) return water_out(x, y, nx, ny);
    return 0;
}

#ifdef NEWMAP
/* ---------------------------------------------------------------------------
   New map: buildings are convex quads (any angle), bucketed by the 64 m chunk of their centre; a
   building reaches less than 64 m from its centre, so the 3 x 3 chunks round a point hold every
   building that can touch it. The sea comes from the ground cells. */
/* is (x, y) water? (nm_surface == NM_WATER, without the segment maths unless a side of the road is water) */
ROM_THUMB __attribute__((noinline)) static int nm_is_water(int x, int y)   /* ROM: only near water */
{
    int c = nm_cell(x, y);
    if (c >= NM_JUNCTION) return c == NM_WATER;
    const NmSeg *s = nm_seg_of(c);
    if (s->side0 != NM_WATER && s->side1 != NM_WATER) return 0;
    return nm_surface(x, y) == NM_WATER;
}
ROM_THUMB __attribute__((noinline)) static int nm_water_push(int x, int y, int *nx, int *ny)
{
    if (x < M(6) || y < M(6) || x > NM_UNITS - M(6) || y > NM_UNITS - M(6) || nm_is_water(x, y)) return water_out(x, y, nx, ny);
    return 0;
}
/* signed distance from (x, y) to quad b (units; negative inside) and the outward normal (Q14) of the
   nearest face; outside, the distance is to the nearest point of the nearest face's edge */
FAST_CODE(3) THUMB_COLL static int quad_dist(const NmBld *b, int x, int y, int *nx, int *ny)   /* only on contact; .fast3 (v3.8) */
{
    int best = -0x7fffffff, k = 0;
    for (int e = 0; e < 4; e++) {
        int d = ((x - b->x[e]) * b->nx[e] + (y - b->y[e]) * b->ny[e]) >> 14;
        if (d > best) { best = d; k = e; }
    }
    if (best <= 0) { *nx = b->nx[k]; *ny = b->ny[k]; return best; }
    /* outside: clamp to the face's ends (corner regions) */
    int k1 = (k + 1) & 3, ex = b->x[k1] - b->x[k], ey = b->y[k1] - b->y[k], L = b->len[k];
    int t = ((x - b->x[k]) * ex + (y - b->y[k]) * ey) / (L ? L : 1);    /* along the face, units */
    if (t >= 0 && t <= L) { *nx = b->nx[k]; *ny = b->ny[k]; return best; }
    int cx = t < 0 ? b->x[k] : b->x[k1], cy = t < 0 ? b->y[k] : b->y[k1];
    int dx = x - cx, dy = y - cy, d = isqrt((u32)(dx * dx + dy * dy));
    if (d == 0) d = 1;
    *nx = (dx << 14) / d; *ny = (dy << 14) / d;
    return d;
}
/* quad_dist for a point that only matters when it is inside (0 = not): no corner distance, no division (v3.3) */
FAST0_THUMB static int quad_inside(const NmBld *b, int x, int y, int *nx, int *ny)
{
    int best = -0x7fffffff, k = 0;
    for (int e = 0; e < 4; e++) {
        int d = ((x - b->x[e]) * b->nx[e] + (y - b->y[e]) * b->ny[e]) >> 14;
        if (d >= 0) return 0;
        if (d > best) { best = d; k = e; }
    }
    *nx = b->nx[k]; *ny = b->ny[k];
    return best;
}
/* the buildings of the chunks round (px, py) that can come within r of it: a building's box sticks out
   of its own chunk by less than nm_bout (render_init), so chunks further away hold none of them. The
   same buildings, in the same order, as a scan of all 3 x 3 chunks that skips the ones out of reach. */
int nm_bout = 1 << 10;
#define NM_NEAR_BLDS(px, py, r, ...) do { int cx_ = (px) >> 10, cy_ = (py) >> 10, rr_ = (r) + nm_bout; \
    int j0_ = ((py) - rr_) >> 10, j1_ = ((py) + rr_) >> 10, i0_ = ((px) - rr_) >> 10, i1_ = ((px) + rr_) >> 10; \
    if (j0_ < cy_ - 1) j0_ = cy_ - 1; if (j1_ > cy_ + 1) j1_ = cy_ + 1; if (j0_ < 0) j0_ = 0; if (j1_ > NM_NC - 1) j1_ = NM_NC - 1; \
    if (i0_ < cx_ - 1) i0_ = cx_ - 1; if (i1_ > cx_ + 1) i1_ = cx_ + 1; if (i0_ < 0) i0_ = 0; if (i1_ > NM_NC - 1) i1_ = NM_NC - 1; \
    if (i0_ <= i1_) for (int j_ = j0_; j_ <= j1_; j_++) { \
        for (int k_ = nm_bstart[j_ * NM_NC + i0_], e_ = nm_bstart[j_ * NM_NC + i1_ + 1]; k_ < e_; k_++) { const NmBld *b = &nm_blds[k_]; __VA_ARGS__ } } } while (0)

/* Bits 0 and 1 mark possible water and buildings respectively. Test every
   4 m cell touched by the query, including the far edge. At the map border
   always use the exact path, which also supplies the push-out normal. */
static __attribute__((noinline)) int collision_flags(int x0, int y0, int x1, int y1)
{
    if (x0 < M(6) || y0 < M(6) || x1 > NM_UNITS - M(6) || y1 > NM_UNITS - M(6)) return 3;
    /* Eight cells per halfword. The longest query (36 half-metre
       camera samples with margins) spans at most two halfwords. */
    _Static_assert(!(NM_OFF_COLLISION & 1), "collision grid alignment");
    const int first = x0 >> 9, last = x1 >> 9;
    unsigned bits = 0;
    for (int y = y0 >> 6; y <= (y1 >> 6); y++) {
        const u16 *row = NM_T(u16, COLLISION) + y * (NM_UNITS >> 9);
        bits |= row[first];
        if (first != last) bits |= (unsigned)row[last] << 16;
    }
    bits >>= ((x0 >> 6) & 7) * 2;
    bits &= (1u << (2 * ((x1 >> 6) - (x0 >> 6) + 1))) - 1;
    bits |= bits >> 8;
    bits |= bits >> 4;
    return (bits | (bits >> 2)) & 3;
}

/* push_x, push_y: the push of the last hit in Q8. Someone who leans on a wall must use these: whole units bend the
   direction of a small push, and he slides along the wall (v3.2) */
EWRAM_BSS int push_x, push_y;
/* The buildings within r of the last few places a car needed them (v3.4): a car keeps its set until it has moved
   4 m, and every car in the same spot shares it. In the order of the table, so the results stay the same. */
typedef struct { int x, y, r, n; const NmBld *b[24]; } NearSet;
#define NEAR_SETS 16                                          /* (8 until v3.8: a chase has more cars than that) */
EWRAM_BSS static NearSet near_sets[NEAR_SETS];                /* r = 0: empty */
FAST_CODE(3) THUMB_COLL static const NearSet *near_scan(int x, int y, int r)
{
    EWRAM_BSS static u8 turn;
    if (++turn >= NEAR_SETS) turn = 0;
    NearSet *e = &near_sets[turn];
    int n = 0;
    NM_NEAR_BLDS(x, y, r, {
        if (b->x1 < x - r || b->x0 > x + r || b->y1 < y - r || b->y0 > y + r) continue;
#ifdef HOST
        if (n >= 24) { extern void abort(void); abort(); }       /* the tests would show a place with too many */
#endif
        if (n < 24) e->b[n++] = b;
    });
    e->x = x; e->y = y; e->r = r; e->n = n;
    return e;
}

static __attribute__((noinline)) const NearSet *near_set(int x, int y, int reach)
{
    const NearSet *e = near_sets;
    #pragma clang loop unroll(disable)
    do {
        if (__builtin_abs(x - e->x) + reach <= e->r && __builtin_abs(y - e->y) + reach <= e->r) return e;
    } while (++e < near_sets + NEAR_SETS);
    return near_scan(x, y, reach + M(4));
}

ROM_THUMB int world_collide(int *px, int *py, int rad)
{
    int x = *px, y = *py, hit = 0;
    const int r = rad < 0 ? 0 : rad;
    int flags = collision_flags(x - r - 1, y - r - 1, x + r + 1, y + r + 1);   /* open ground: nothing to look for (v2.31) */
    if (!flags) return 0;
    int fx = 0, fy = 0;
    const NearSet *e = flags & 2 ? near_set(x, y, r) : 0;
    for (int k = 0, n = e ? e->n : 0; k < n; k++) {
        const NmBld *b = e->b[k];
        if (x < b->x0 - rad || x > b->x1 + rad || y < b->y0 - rad || y > b->y1 + rad) continue;
        int nx, ny, d = quad_dist(b, x, y, &nx, &ny);
        if (d < rad) { x += ((rad - d) * nx + 8192) >> 14; y += ((rad - d) * ny + 8192) >> 14; fx += ((rad - d) * nx) >> 6; fy += ((rad - d) * ny) >> 6; hit = 1; }
    }
    for (int it = 0; it < 4; it++) {
        int nx, ny;
        if (!nm_water_push(x, y, &nx, &ny)) break;
        x += (nx * M(0.5)) >> 10; y += (ny * M(0.5)) >> 10; fx += (nx * M(0.5)) >> 2; fy += (ny * M(0.5)) >> 2; hit = 1;
    }
    *px = x; *py = y; push_x = fx; push_y = fy;
    return hit;
}

ROM_THUMB int world_point_blocked(int x, int y, int margin)
{
    const int m = margin < 0 ? 0 : margin, flags = collision_flags(x - m - 1, y - m - 1, x + m + 1, y + m + 1);   /* open ground: nothing to look for (v3.6) */
    PC_ASSERT((flags & 1) || !nm_is_water(x, y));
    if ((flags & 1) && nm_is_water(x, y)) return 1;
    if (!CHECK_ALL && !(flags & 2)) return 0;
    NM_NEAR_BLDS(x, y, m, {
        if (x <= b->x0 - margin || x >= b->x1 + margin || y <= b->y0 - margin || y >= b->y1 + margin) continue;
        int e = 0;
        for (; e < 4; e++) if ((((x - b->x[e]) * b->nx[e] + (y - b->y[e]) * b->ny[e]) >> 14) >= margin) break;
        if (e == 4) { PC_ASSERT(flags & 2); return 1; }
    });
    return 0;
}

/* its own way out of the lower VRAM bank: the linker shares one jump between callers of the same function */
ROM_THUMB __attribute__((noinline)) static int point_water(int x, int y) { return nm_is_water(x, y); }
/* the first of n points that world_point_blocked would call blocked (n if none): the buildings near the
   points are gathered once (camera boom: up to 36 points a frame along one line) */
ROM_THUMB __attribute__((noinline)) static int point_blocked(int x, int y, int margin) { return world_point_blocked(x, y, margin); }   /* a step in ROM between the two VRAM banks */
FAST0_THUMB int world_first_blocked(int tx, int ty, int c, int s, int n, int margin)
{
    /* Camera samples form a monotone line, including after rounding. */
    const int last = M(1) + (n - 1) * M(0.5);
    int x0 = tx - ((c * M(1)) >> 14), x1 = tx - ((c * last) >> 14);
    int y0 = ty - ((s * M(1)) >> 14), y1 = ty - ((s * last) >> 14);
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    x0 -= margin; x1 += margin; y0 -= margin; y1 += margin;
    int flags = collision_flags(x0, y0, x1, y1);
    if (!flags) return n;
    const NmBld *cand[24]; int nc = 0;
    int cx0 = (x0 >> 10) - 1, cx1 = (x1 >> 10) + 1, cy0 = (y0 >> 10) - 1, cy1 = (y1 >> 10) + 1;
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0; if (cx1 >= NM_NC) cx1 = NM_NC - 1; if (cy1 >= NM_NC) cy1 = NM_NC - 1;
    if (flags & 2) for (int j = cy0; j <= cy1; j++)
        for (int k = nm_bstart[j * NM_NC + cx0], e = nm_bstart[j * NM_NC + cx1 + 1]; k < e; k++) {
            const NmBld *b = &nm_blds[k];
            if (b->x1 <= x0 || b->x0 >= x1 || b->y1 <= y0 || b->y0 >= y1) continue;
            if (nc == 24) {                            /* too many: test point by point */
                for (int q = 0; q < n; q++) {
                    int t = M(1) + q * M(0.5);
                    if (point_blocked(tx - ((c * t) >> 14), ty - ((s * t) >> 14), margin)) return q;
                }
                return n;
            }
            cand[nc++] = b;
        }
    if (!nc && !(flags & 1)) return n;
    for (int q = 0; q < n; q++) {
        int t = M(1) + q * M(0.5);
        int x = tx - ((c * t) >> 14), y = ty - ((s * t) >> 14);
        if ((flags & 1) && point_water(x, y)) return q;
        for (int i = 0; i < nc; i++) {
            const NmBld *b = cand[i];
            if (x <= b->x0 - margin || x >= b->x1 + margin || y <= b->y0 - margin || y >= b->y1 + margin) continue;
            int e = 0;
            for (; e < 4; e++) if ((((x - b->x[e]) * b->nx[e] + (y - b->y[e]) * b->ny[e]) >> 14) >= margin) break;
            if (e == 4) return q;
        }
    }
    return n;
}

int car_vs_world(int cx, int cy, int c, int s, int hl, int hw,
                 int *nx, int *ny, int *qx, int *qy)
{
    /* the buildings the car can touch: one scan of the chunks round it (every test point and every corner
       inside the car lies within hl + hw of its centre) */
    const int reach = hl + hw;
    /* The eight sample points and interior building corners lie in
       the rotated box. One extra unit covers the Q14 table rounding
       and the floor on negative coordinates. Keep the original
       candidate order and limit for the detailed contact tests. */
    int ac = __builtin_abs(c), as = __builtin_abs(s);
    int rx = ((hl * ac + hw * as) >> 14) + 1;
    int ry = ((hl * as + hw * ac) >> 14) + 1;
    int flags = collision_flags(cx-rx, cy-ry, cx+rx, cy+ry);
    if (!flags) return 0;
    const NmBld *cand[8]; int nc = 0;
    if (flags & 2) {
        const NearSet *e = near_set(cx, cy, reach);
        for (int k = 0; k < e->n; k++) {
            const NmBld *b = e->b[k];
            if (b->x1 < cx - rx || b->x0 > cx + rx || b->y1 < cy - ry || b->y0 > cy + ry) continue;      /* (the car's own box, v3.8; it was a square of reach) */
            if (nc < 8) cand[nc++] = b;
        }
    }
    if (!nc && !(flags & 1)) return 0;
    int best = 0;
    static const s8 pts[8][2] = { {1,1},{1,-1},{-1,1},{-1,-1},{0,1},{0,-1},{1,0},{-1,0} };
    for (int i = 0; i < 8; i++) {
        int f = pts[i][0] * hl, r = pts[i][1] * hw;
        int px = cx + ((f * c + r * s) >> 14);
        int py = cy + ((f * s - r * c) >> 14);
        int tnx, tny;
        int d = (flags & 1) ? nm_water_push(px, py, &tnx, &tny) : 0;       /* point_in_buildings over the candidates */
        for (int k = 0; k < nc; k++) {
            const NmBld *b = cand[k];
            if (px <= b->x0 || px >= b->x1 || py <= b->y0 || py >= b->y1) continue;
            int ux, uy, dd = quad_inside(b, px, py, &ux, &uy);
            if (dd < 0 && -dd > d) { d = -dd; tnx = ux >> 4; tny = uy >> 4; }
        }
        if (d > best) { best = d; *nx = tnx; *ny = tny; *qx = px; *qy = py; }
    }
    /* building corners inside the car */
    for (int k = 0; k < nc; k++) {
        const NmBld *b = cand[k];
        for (int q = 0; q < 4; q++) {
            int wx = b->x[q], wy = b->y[q];
            int dx = wx - cx, dy = wy - cy;
            int lf = (dx * c + dy * s) >> 14, lr = (dx * s - dy * c) >> 14;
            int pf = hl - (lf < 0 ? -lf : lf), pr = hw - (lr < 0 ? -lr : lr);
            if (pf <= 0 || pr <= 0) continue;
            int d, fx, fy;
            if (pf < pr) { d = pf; int sg = lf > 0 ? -1 : 1; fx = sg * c >> 4; fy = sg * s >> 4; }
            else { d = pr; int sg = lr > 0 ? -1 : 1; fx = sg * s >> 4; fy = -sg * c >> 4; }
            if (d > best) { best = d; *nx = fx; *ny = fy; *qx = wx; *qy = wy; }
        }
    }
    return best;
}
#else
/* Push a circle (x,y,radius; units) out of buildings and the sea.
   Returns 1 if a collision happened. */
ROM_THUMB int world_collide(int *px, int *py, int rad)
{
    int x = *px, y = *py, hit = 0;
    int bx = x >> 10, by = y >> 10;
    for (int j = by - 1; j <= by + 1; j++)
    for (int i = bx - 1; i <= bx + 1; i++) {
        if ((unsigned)i >= NB || (unsigned)j >= NB) continue;
        int bi = j * NB + i;
        for (int k = blk_start[bi], e = blk_start[bi + 1]; k < e; k++) {
            const Building *b = &g_world.b[k];
            int qx = x < b->x0 ? b->x0 : (x > b->x1 ? b->x1 : x);
            int qy = y < b->y0 ? b->y0 : (y > b->y1 ? b->y1 : y);
            int dx = x - qx, dy = y - qy;
            if (dx == 0 && dy == 0) {
                /* centre inside: push out along the smallest axis */
                int l = x - b->x0, r = b->x1 - x, d = y - b->y0, u = b->y1 - y;
                int m = l; int ax = 0;
                if (r < m) { m = r; ax = 1; }
                if (d < m) { m = d; ax = 2; }
                if (u < m) { m = u; ax = 3; }
                if (ax == 0) x = b->x0 - rad; else if (ax == 1) x = b->x1 + rad;
                else if (ax == 2) y = b->y0 - rad; else y = b->y1 + rad;
                hit = 1; continue;
            }
            int d2 = dx * dx + dy * dy;
            if (d2 < rad * rad) {
                int d = isqrt((u32)d2);
                if (d == 0) d = 1;
                x = qx + dx * rad / d; y = qy + dy * rad / d;
                hit = 1;
            }
        }
    }
    /* the sea: step back toward the shore */
    for (int it = 0; it < 4; it++) {
        int nx, ny;
        if (!water_push(x, y, &nx, &ny)) break;
        x += (nx * M(0.5)) >> 10; y += (ny * M(0.5)) >> 10; hit = 1;
    }
    *px = x; *py = y;
    return hit;
}

ROM_THUMB int world_point_blocked(int x, int y, int margin)   /* ROM: called a few times a frame */
{
    if (ground_mat(x, y) == TM_WATER) return 1;
    int bx = x >> 10, by = y >> 10;
    if ((unsigned)bx >= NB || (unsigned)by >= NB) return 0;
    int bi = by * NB + bx;
    for (int k = blk_start[bi], e = blk_start[bi + 1]; k < e; k++) {
        const Building *b = &g_world.b[k];
        if (x > b->x0 - margin && x < b->x1 + margin && y > b->y0 - margin && y < b->y1 + margin)
            return 1;
    }
    return 0;
}


/* ---------------------------------------------------------------------------
   Oriented-box car vs. buildings and island edge.
   Car centre (cx,cy), heading cos/sin Q14 (c,s), half length hl, half width hw (units).
   Returns penetration depth (0 = no contact) and the push-out vector (px,py, q10 unit
   normal times depth via *nx,*ny,*depth) plus the contact point. */
static int point_in_buildings(int x, int y, int *nx, int *ny)
{
    int best = 0;
    best = water_push(x, y, nx, ny);
    int bx = x >> 10, by = y >> 10;
    if ((unsigned)bx >= NB || (unsigned)by >= NB) return best;
    int bi = by * NB + bx;
    for (int k = blk_start[bi], e = blk_start[bi + 1]; k < e; k++) {
        const Building *b = &g_world.b[k];
        if (x <= b->x0 || x >= b->x1 || y <= b->y0 || y >= b->y1) continue;
        int dl = x - b->x0, dr = b->x1 - x, dd = y - b->y0, du = b->y1 - y;
        int m = dl, ax = 0;
        if (dr < m) { m = dr; ax = 1; }
        if (dd < m) { m = dd; ax = 2; }
        if (du < m) { m = du; ax = 3; }
        if (m > best) {
            best = m;
            *nx = ax == 0 ? -1024 : ax == 1 ? 1024 : 0;
            *ny = ax == 2 ? -1024 : ax == 3 ? 1024 : 0;
        }
    }
    return best;
}

int car_vs_world(int cx, int cy, int c, int s, int hl, int hw,
                 int *nx, int *ny, int *qx, int *qy)
{
    int best = 0;
    /* 1. car corners / edge points inside buildings */
    static const s8 pts[8][2] = { {1,1},{1,-1},{-1,1},{-1,-1},{0,1},{0,-1},{1,0},{-1,0} };
    for (int i = 0; i < 8; i++) {
        int f = pts[i][0] * hl, r = pts[i][1] * hw;
        int px = cx + ((f * c + r * s) >> 14);
        int py = cy + ((f * s - r * c) >> 14);
        int tnx, tny;
        int d = point_in_buildings(px, py, &tnx, &tny);
        if (d > best) { best = d; *nx = tnx; *ny = tny; *qx = px; *qy = py; }
    }
    /* 2. building corners inside the car (side-swiping a corner) */
    int bx = cx >> 10, by = cy >> 10;
    for (int j = by - 1; j <= by + 1; j++)
    for (int i = bx - 1; i <= bx + 1; i++) {
        if ((unsigned)i >= NB || (unsigned)j >= NB) continue;
        int bi = j * NB + i;
        for (int k = blk_start[bi], e = blk_start[bi + 1]; k < e; k++) {
            const Building *b = &g_world.b[k];
            if (b->x1 < cx - hl - hw || b->x0 > cx + hl + hw || b->y1 < cy - hl - hw || b->y0 > cy + hl + hw) continue;
            for (int q = 0; q < 4; q++) {
                int wx = (q & 1) ? b->x1 : b->x0, wy = (q & 2) ? b->y1 : b->y0;
                int dx = wx - cx, dy = wy - cy;
                int lf = (dx * c + dy * s) >> 14, lr = (dx * s - dy * c) >> 14;
                int pf = hl - (lf < 0 ? -lf : lf), pr = hw - (lr < 0 ? -lr : lr);
                if (pf <= 0 || pr <= 0) continue;
                int d, fx, fy;
                if (pf < pr) { d = pf; int sg = lf > 0 ? -1 : 1; fx = sg * c >> 4; fy = sg * s >> 4; }
                else { d = pr; int sg = lr > 0 ? -1 : 1; fx = sg * s >> 4; fy = -sg * c >> 4; }
                if (d > best) { best = d; *nx = fx; *ny = fy; *qx = wx; *qy = wy; }
            }
        }
    }
    return best;
}
#endif /* NEWMAP */
