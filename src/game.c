/* New York game layer: player on foot / in cars, traffic, pedestrians, cops and
   wanted levels, weapons, pickups, missions and the chase camera. */
#include "engine.h"
#include "world.h"
#ifdef NEWMAP
#include "newmap.h"
#endif
#include "ground.h"
#include "game.h"
#include "assets.h"
#include "outfits.h"
#include "sound.h"
#include "minigames.h"
#ifdef HOST
#include <assert.h>
#endif
static u16 cop_model(void);

#define TICKS 16384                 /* dt units per second */
#define Q8(x) ((x) * 256)
#define MAX_CARS 60
#ifdef NEWMAP                       /* the new map is 3x the land: more street people and pickups keep the density */
#define MAX_PEDS 66
#define MAX_PICKUPS 900
typedef u16 pkix_t;
#else
#define MAX_PEDS 56
#define MAX_PICKUPS 180
typedef u8 pkix_t;
#endif
#define MAX_DROPS 32
#define MAX_FLASH 8
#define NFIXED_PICKUPS 52

/* fixed car slots */
#define SLOT_TRAFFIC0 1
#define NTRAFFIC 20
#define SLOT_PARKED0 21
#define SLOT_PARKED_END 50
#define SLOT_POLICE0 50
#define NPOLICE 5
#define SLOT_RIVAL0 55
#define SLOT_MISSION 57
/* fixed ped slots */
#ifdef NEWMAP
#define PED_CIV_END 52      /* 0..51 street population (incl. beat cops) */
#else
#define PED_CIV_END 42      /* 0..41 street population (incl. beat cops) */
#endif
#define PED_CREW0 PED_CIV_END           /* 3 cops that jump out of police cars */
#define PED_MISSION0 (PED_CREW0 + 3)    /* 10 job targets and gunmen */
#define PED_ACTOR (PED_MISSION0 + 10)   /* the person Niko talks to in a cutscene */
_Static_assert(PED_ACTOR == MAX_PEDS - 1, "ped slots");

/* names that actors.s and scene.s read or call; static in the PC build */
#ifdef HOST
#define SHARED static
#else
#define SHARED
#endif
enum { AI_NONE, AI_TRAFFIC, AI_POLICE, AI_RIVAL };
enum { P_CIV, P_COP, P_TARGET, P_GUARD };
enum { S_WALK, S_FLEE, S_CHASE, S_IDLE, S_MUG, S_COPCHASE, S_FOLLOW };

/* In the order cars_look and cars_go (actors.s) want it (v3.6): what they need most lies together */
typedef struct {
    int x, y;        /* q8 units */
    int speed;       /* q8 units/s (forward) */
    int kx, ky;      /* knock-back velocity from collisions (q8 units/s) */
    int spin;        /* yaw rate from collisions (q8 angle units/s) */
    int head;        /* q8 angle */
    u8 active, ai;
    u8 brk;          /* bits 0-6: brake lights on for this many turns; bit 7 (CAR_AWAKE): it may be moving */
    u8 lean;         /* how far it leans as the camera sees it, SPR_LEANS >> 8 (rock.inc). 0 once it is still: a parked car at rest is exactly the word 1 */
    int was;         /* its speed at its last turn (brake lights) */
    u16 model;
    u16 mods;        /* paint 0..3, wheels 4..5, body 6..7, engine 8..9, suspension 10..11, brakes 12..13 */
    int vx, vy;      /* player physics velocity */
    int tx, ty;      /* AI target (units) */
    s16 flee;        /* traffic scared by gunfire or an explosion: time left (1/256 s); tx, ty = the danger */
    u8 pstop;        /* a person in the lane, as of the last look (every 4th frame) */
    u8 police;
    s16 wait; u8 road, crew;
    union {
        struct { u16 ne, nk; u8 nd, nlo; };   /* new map traffic: road network edge, next point, direction (1 = against the points), outer lane */
        struct { u16 cp; u8 dir, cross; };    /* the old map's streets and coast road */
    };
    s16 dmg;         /* damage 0..1000: smokes from 650, burns from 880, then explodes */
    s16 stuck, rev;
    int burn;        /* burning: ticks to the explosion; wreck: ticks of smouldering left */
} Car;
#define CAR_AWAKE 0x80
#define CAR_SMOKE 650
#define CAR_FIRE 880
#define WRECK_PAINT 15                              /* burnt out (v3.22): the car keeps its own shape, in soot (render.c car_tune) */
#define IS_WRECK(c) (((c)->mods & 63) == WRECK_PAINT)
SHARED u8 burning = 1;                       /* a car may be on fire, or a wreck smouldering: update_damage has to look */

typedef struct {
    int x, y;
    u8 active, down, state, type;    /* actors.s reads these as one word: an ordinary walker is 1, 0, S_WALK, P_CIV */
    int head, phase, speed;
    u16 wtx, wty;    /* new map: the walking target worked out by ped_arm */
    s16 timer; u8 wok, reach;        /* wok: the target is valid (cleared whenever the ped is not walking; 2: waiting at the kerb); reach: how near counts as there */
    s16 stun; u8 run, aim;           /* stun: reeling from a hit (1/256 s) */
    u16 model; u8 bx, by, corner, cw, pool;
    s16 hp, cd;
    int fx, fy;      /* threat / goal point (units) */
    int rvx, rvy, rvz, rh;   /* ragdoll: velocity (q8 units/s) and height above the ground (q8 units) */
    u16 rang; s16 rspin; u8 rag, rbounce;   /* tumble pitch (4096/turn), spin (per s), flying?, bounces */
    s8 tgt; u8 crim;  /* street crime: target ped (or 100 + car), criminal flag (2 = armed) */
#ifdef NEWMAP
    u16 ne, nk; u8 nd, sr;   /* new map: road edge, next point, going against the edge's points, on the left of the way it walks */
#endif
} Ped;

typedef struct { int x, y, h, vx, vy, vh; s16 life; } Drop;
typedef struct { int x, y, h; s16 t; s8 who, gun; } Flash;      /* who: 0 a spark where a bullet lands, 1 at your gun, 2 + n at ped n's */
typedef struct { int x, y; u8 type, avail; s16 timer; } Pickup;

EWRAM_BSS SHARED Car cars[MAX_CARS];
static int ncars;
EWRAM_BSS SHARED Ped peds[MAX_PEDS];
/* career stats (pause menu > STATS), saved with the game in SRAM after the save slot */
typedef struct { s32 play_s, car_m, foot_m, kills, cops, vigil, cars, shots, max_wanted, wasted, busted,
                 robs, robbed, pool_wins, bowl_wins, play_frac, slept, earned; } Stats;   /* slept: seconds of clock skipped in bed */
EWRAM_BSS static Stats st;
EWRAM_BSS static Drop drops[MAX_DROPS];
static int drop_limit;   /* one past the highest live slot */
EWRAM_BSS static Flash flashes[MAX_FLASH];
EWRAM_BSS static Pickup pickups[MAX_PICKUPS];

SHARED struct {
    int in_car;
    int x, y, head, phase, moving, running;
    int hp, money;
    u8 weapon, owned;           /* owned bitmask: 1 pistol, 2 smg, 4 shotgun, 8 rifle, 16 rocket launcher */
    s16 ammo[6];
    int fire_cd, aim_t, hurt_cd, arrest_t;
    int dead_t; u8 dead_kind;
} pl;

SHARED int wanted; static int wanted_cool, lost_t;       /* lost_t: ticks since a cop last saw you (a dropped star does not restart it) */
static int heat; static u32 last_crime_frame;     /* next version: stars come from accumulated heat, one count per incident */
static int nitro = 1000;
static int drifting, boosting;
EWRAM_BSS static int shove;                  /* 1 / -1: the foot is down (forward / reverse) and the car is slow: it pushes cars aside (collide_pair) */
EWRAM_BSS static int foot_lift;              /* height of the player's feet while climbing over a car */
static int steer_q;                /* v2.18 player steering, -256..256 (ramped) */
static int shake_t, shake_amp;     /* v2.18 camera shake after a hard crash (ticks, units) */
static void jolt(int amp) { if (amp > shake_amp || shake_t <= 0) { shake_amp = amp; shake_t = TICKS * 3 / 10; } }
/* v2.28 on-foot fights: the person you are fighting (-1 none), kept while you keep attacking. You face them,
   the d-pad circles them, and they get the red outline. */
SHARED int lock_i = -1; static int punch_t, punch_n;
static inline int fighting(void) { return lock_i >= 0 && pl.aim_t > 0; }
EWRAM_BSS static int shot_to;                /* where the last shot went (a heading): the body turns there, quickly but without a jump (walk) */
/* v3.16, the owner's wish: holding R on foot aims freely, along a crosshair that stays in the middle of the screen; a tap gets in and out of cars.
   aim_sh: how far the camera has moved over the right shoulder (units), aim_z: how far it has come close (0..256) */
EWRAM_BSS int foot_zoom;
EWRAM_BSS static int free_aim, aim_sh, aim_z, aim_turn, aim_in, aim_side, aim_want;
static int free_ped = -1, free_car = -1, shot_car = -1;      /* under the free crosshair; the car the last shot went for */
enum { VIEW_CLOSE, VIEW_MEDIUM, VIEW_FAR, VIEW_COUNT };
static int drive_view = VIEW_CLOSE, foot_view = VIEW_MEDIUM;
static int cam_ang, cam_dist = M(7);
static int foot_travel, foot_about = -1;  /* how far since you set off (Q8 units, at most 1 m); the heading you are turning back to, or -1 */
static int impact;
static u16 keys_prev;
static int prev_step;
SHARED u32 frame_no, frame_time;          /* frame_time: game clock in TICKS, for idle breathing */
SHARED u8 near_cars[MAX_CARS+1]; SHARED int n_near;   /* active cars within ~70 m of the player */
EWRAM_BSS GameHud g_hud;

#define AINL static inline __attribute__((always_inline))
AINL int angdiff(int a, int b) { return ((a - b + 2048) & 4095) - 2048; }
AINL int iabs(int v) { return v < 0 ? -v : v; }
AINL int dist_approx(int dx, int dy) { dx = iabs(dx); dy = iabs(dy); return dx > dy ? dx + (dy >> 1) : dy + (dx >> 1); }
AINL int plx(void) { return pl.x >> 8; }
AINL int ply(void) { return pl.y >> 8; }

static void msg(const char *a, const char *b, int secs) { g_hud.msg1 = a; g_hud.msg2 = b; g_hud.msg_t = secs * TICKS; g_hud.msg_low = 0; }
static void big(const char *t, int color, int secs) { g_hud.big = t; g_hud.big_img = 0; g_hud.big_color = color; g_hud.big_t = secs * TICKS; }

/* ------------------------------------------------------------ traffic */
static void lane_point(int dir, int road, int cross, int *ox, int *oy)
{
    switch (dir) {
    case 0: *ox = ROAD_C(cross); *oy = ROAD_C(road) - LANE_OFS; break;
    case 2: *ox = ROAD_C(cross); *oy = ROAD_C(road) + LANE_OFS; break;
    case 1: *ox = ROAD_C(road) + LANE_OFS; *oy = ROAD_C(cross); break;
    default:*ox = ROAD_C(road) - LANE_OFS; *oy = ROAD_C(cross); break;
    }
}
static int dsign(int d) { return (d == 0 || d == 1) ? 1 : -1; }

static void ai_choose(Car *c)
{
    int d = c->dir, X = c->cross, R = c->road;
    int opts[4], n = 0;
    if (X + dsign(d) >= 0 && X + dsign(d) <= NB) { opts[n++] = d; opts[n++] = d; }
    for (int k = 1; k <= 3; k += 2) {
        int nd = (d + k) & 3;
        int nc = R + dsign(nd);
        if (nc >= 0 && nc <= NB) opts[n++] = nd;
    }
    if (n == 0) return;
    int nd = opts[rnd() % n];
    if (nd == d) c->cross = X + dsign(d);
    else { c->road = X; c->cross = R + dsign(nd); c->dir = nd; }
    lane_point(c->dir, c->road, c->cross, &c->tx, &c->ty);
}

static const int dang[4] = { 0, 1024, 2048, 3072 };

static void place_on_lane(Car *c, int dir, int road, int at, int past_m)
{
    int x, y; lane_point(dir, road, at, &x, &y);
    if (dir == 0 || dir == 2) x += dsign(dir) * M(past_m); else y += dsign(dir) * M(past_m);
    c->dir = dir; c->road = road;
    c->x = Q8(x); c->y = Q8(y);
    c->head = Q8(dang[dir]);
    c->cross = at + dsign(dir);
    if (c->cross < 0 || c->cross > NB) { c->dir = (dir + 2) & 3; c->head = Q8(dang[c->dir]); c->cross = at + dsign(c->dir); }
    lane_point(c->dir, c->road, c->cross, &c->tx, &c->ty);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- coastal road traffic: follows the loop's waypoints in the right-hand lane */
#define ROAD_COAST 99
static void coast_target(Car *c)
{
    int k = c->cp, n = c->dir ? (k + NCOAST_WP - 1) % NCOAST_WP : (k + 1) % NCOAST_WP;
    int a = iatan2(coast_wp[n][1] - coast_wp[k][1], coast_wp[n][0] - coast_wp[k][0]);
    c->tx = coast_wp[n][0] + ((isin(a) * M(2.2)) >> 14);
    c->ty = coast_wp[n][1] - ((icos(a) * M(2.2)) >> 14);
}
static int spawn_coast_near(Car *c)
{
    for (int tries = 0; tries < 24; tries++) {
        int k = (int)(rnd() % NCOAST_WP);
        int d = dist_approx(coast_wp[k][0] - plx(), coast_wp[k][1] - ply());
        if (d < M(60) || d > M(130)) continue;
        c->cp = k; c->dir = rnd() & 1; c->road = ROAD_COAST;
        coast_target(c);
        int a = iatan2(c->ty - coast_wp[k][1], c->tx - coast_wp[k][0]);
        c->x = Q8(coast_wp[k][0] + ((isin(a) * M(2.2)) >> 14));
        c->y = Q8(coast_wp[k][1] - ((icos(a) * M(2.2)) >> 14));
        c->head = Q8(a);
        c->cp = c->dir ? (k + NCOAST_WP - 1) % NCOAST_WP : (k + 1) % NCOAST_WP;
        coast_target(c);
        return 1;
    }
    return 0;
}

#ifdef NEWMAP
/* ---- new map traffic: cars follow the road network (newmap.h) in the right-hand lane: the target is the
   next edge point moved right of the travel direction by the lane offset; at a node a new edge is picked */
static int nav_lane(const NmEdge *e, int outer)          /* lane centre's distance from the road centre (units) */
{
    int w = e->w8 * 2;                                   /* half width in units */
    if (e->cls == NM_C_AVENUE || e->cls == NM_C_HIGHWAY) return outer ? w * 3 / 4 : w / 4;
    return w / 2;
}
static void nav_target(Car *c)
{
    const NmEdge *e = &nm_nedges[c->ne];
    const NmPt *P = nm_npts + e->p0;
    int k = c->nk, kp = c->nd ? k + 1 : k - 1;           /* the point before k along the way the car goes */
    int dx, dy;
    if (kp >= 0 && kp < e->n) { dx = P[k].x - P[kp].x; dy = P[k].y - P[kp].y; }
    else { int kn = c->nd ? k - 1 : k + 1; dx = P[kn].x - P[k].x; dy = P[kn].y - P[k].y; }
    int L = dist_approx(dx, dy); if (L < 1) L = 1;
    int lane = c->ai == AI_POLICE || c->ai == AI_RIVAL ? e->w8 / 3 : nav_lane(e, c->nlo);   /* a chasing car runs down the middle, between the lanes */
    c->tx = P[k].x + dy * lane / L; c->ty = P[k].y - dx * lane / L;   /* right of travel on screen is (dy, -dx) (render.c to_cam) */
}
/* the travel direction (angle) of edge ed leaving its end (from_b: leaving from end b) */
static int nav_leave_ang(int ed, int from_b)
{
    const NmEdge *e = &nm_nedges[ed]; const NmPt *P = nm_npts + e->p0;
    int i0 = from_b ? e->n - 1 : 0, i1 = from_b ? e->n - 2 : 1;
    return iatan2(P[i1].y - P[i0].y, P[i1].x - P[i0].x);
}
SHARED void nav_advance(Car *c)
{
    const NmEdge *e = &nm_nedges[c->ne];
    if (!c->nd && c->nk + 1 < e->n) { c->nk++; nav_target(c); return; }
    if (c->nd && c->nk > 0) { c->nk--; nav_target(c); return; }
    const NmNode *nd = &nm_nnodes[c->nd ? e->a : e->b];
    const int h = c->head >> 8, hw = e->cls == NM_C_HIGHWAY;
    int opt[12], n = 0, best = -1, bd = 99999;
    for (int i = 0; i < nd->n && n < 12; i++) {
        int v = nm_nlinks[nd->e0 + i], ed = v >> 1;
        if (ed == c->ne) continue;                       /* no U-turns while there is another way */
        const NmEdge *f = &nm_nedges[ed];
        if (f->a == f->b && f->len < 30) continue;       /* junction slivers */
        int dd = iabs(angdiff(nav_leave_ang(ed, v & 1), h));
        if (dd > 1700) continue;                         /* no sharp turns back */
        if (hw && f->cls == NM_C_HIGHWAY) dd -= 1024;    /* highways keep to highways */
        if (dd < bd) { bd = dd; best = v; }
        opt[n++] = v;
    }
    int v;
    if (n == 0) v = c->ne * 2 + (c->nd ? 0 : 1);         /* nowhere else: turn round */
    else v = (best >= 0 && (rnd() & 1)) ? best : opt[rnd() % n];
    c->ne = (u16)(v >> 1); c->nd = (u8)(v & 1);
    const NmEdge *f = &nm_nedges[c->ne];
    c->nk = (u16)(c->nd ? f->n - 2 : 1);
    if (f->cls != NM_C_AVENUE && f->cls != NM_C_HIGHWAY) c->nlo = 0;
    else if (rnd() % 4 == 0) c->nlo ^= 1;
    nav_target(c);
}
/* steering point 6 m ahead along the lane from the car, `shift` units left of where it is now (passing a parked car) */
SHARED void nav_aim(const Car *c, int shift, int *ax, int *ay)
{
    const NmEdge *e = &nm_nedges[c->ne];
    const NmPt *P = nm_npts + e->p0;
    int k = c->nk, kp = c->nd ? k + 1 : k - 1, dx, dy;
    if (kp >= 0 && kp < e->n) { dx = P[k].x - P[kp].x; dy = P[k].y - P[kp].y; }
    else { int kn = c->nd ? k - 1 : k + 1; dx = P[kn].x - P[k].x; dy = P[kn].y - P[k].y; }
    int L = dist_approx(dx, dy); if (L < 1) L = 1;
    int ux = dx * 16384 / L, uy = dy * 16384 / L;
    *ax = (c->x >> 8) + ((ux * M(6) - uy * shift) >> 14); *ay = (c->y >> 8) + ((uy * M(6) + ux * shift) >> 14);   /* left of travel: (-uy, ux) */
}
/* put a car on the network at ground segment si, going along it (nd 0) or against it (1), at the segment's
   midpoint plus `along` units in its travel direction; returns 0 if the segment has no edge */
static int nav_place_seg(Car *c, int si, int nd, int along)
{
    const NmSegRef *r = &nm_segref[si];
    if (r->e == 0xFFFF) return 0;
    const NmSeg *sg = &nm_segs[si];
    const NmEdge *e = &nm_nedges[r->e];
    c->ne = r->e; c->nd = (u8)nd;
    c->nlo = (e->cls == NM_C_AVENUE || e->cls == NM_C_HIGHWAY) ? (rnd() & 1) : 0;
    int tx = nd ? -sg->tx : sg->tx, ty = nd ? -sg->ty : sg->ty;
    int lane = nav_lane(e, c->nlo);
    int x = sg->mx + ((tx * along + ty * lane) >> 14), y = sg->my + ((ty * along - tx * lane) >> 14);   /* right of travel: (ty, -tx) */
    c->x = Q8(x); c->y = Q8(y); c->head = Q8(iatan2(ty, tx));
    int k = r->k;
    if (nd) { k--; if (k < 0) k = 0; }
    c->nk = (u16)k;
    nav_target(c);
    return 1;
}
/* the ground segment nearest a point (searching the chunks round it), or -1 */
FAST_CODE(0) static int nav_nearest_seg(int x, int y, int skip_hw)
{
    int best = -1, bd = 0x7FFFFFFF;
    for (int cy = (y >> 10) - 1; cy <= (y >> 10) + 1; cy++)
    for (int cx = (x >> 10) - 1; cx <= (x >> 10) + 1; cx++) {
        if ((unsigned)cx >= NM_NC || (unsigned)cy >= NM_NC) continue;
        const NmChunk *ch = &nm_crec[nm_ctab[cy * NM_NC + cx]];
        for (int i = 0; i < ch->n; i++) {
            int si = nm_refs[ch->list + i];
            const NmSeg *sg = &nm_segs[si];
            if (skip_hw && sg->cls == NM_C_HIGHWAY) continue;
            int dx = x - sg->mx, dy = y - sg->my;
            int t = (dx * sg->tx + dy * sg->ty) >> 14, l = (-dx * sg->ty + dy * sg->tx) >> 14;
            if (t > sg->hl) t -= sg->hl; else if (t < -sg->hl) t = -sg->hl - t; else t = 0;
            int d = dist_approx(t, l);
            if (d < bd && nm_segref[si].e != 0xFFFF) { bd = d; best = si; }
        }
    }
    return best;
}
/* back on the network at the road nearest the car, going the way the car faces */
static void nav_rejoin(Car *c)
{
    int x = c->x >> 8, y = c->y >> 8, si = nav_nearest_seg(x, y, 0);
    if (si < 0) return;
    const NmSeg *sg = &nm_segs[si];
    int nd = iabs(angdiff(iatan2(sg->ty, sg->tx), c->head >> 8)) > 1024;
    int dx = x - sg->mx, dy = y - sg->my, t = (dx * sg->tx + dy * sg->ty) >> 14;
    const NmSegRef *r = &nm_segref[si];
    c->ne = r->e; c->nd = (u8)nd;
    int k = r->k;
    if (nd) k--;
    if (!nd && t > 0 && k + 1 < nm_nedges[r->e].n) k++;  /* already past the midpoint: aim further on */
    if (nd && t < 0 && k > 0) k--;
    if (k < 0) k = 0;
    c->nk = (u16)k;
    nav_target(c);
}
#endif
/* put a traffic car on a road 60..130 m from the player */
static void spawn_traffic_near(Car *c)
{
#ifdef NEWMAP
    for (int tries = 0; tries < 16; tries++) {
        int a = rnd() & 4095, r = M(rndr(60, 130));
        int x = plx() + ((icos(a) * r) >> 14), y = ply() + ((isin(a) * r) >> 14);
        if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) continue;
        const NmChunk *ch = &nm_crec[nm_ctab[(y >> 10) * NM_NC + (x >> 10)]];
        if (!ch->n) continue;
        int si = nm_refs[ch->list + rnd() % ch->n];
        if (nm_segs[si].hl < M(4)) continue;
        if (!nav_place_seg(c, si, rnd() & 1, 0)) continue;
        int px = c->x >> 8, py = c->y >> 8, d = dist_approx(px - plx(), py - ply());
        if (d < M(55) || d > M(140) || world_point_blocked(px, py, M(1.5))) continue;
        int busy = 0;
        for (int k = 0; k < ncars && !busy; k++)
            if (&cars[k] != c && cars[k].active && dist_approx((cars[k].x >> 8) - px, (cars[k].y >> 8) - py) < M(9)) busy = 1;
        if (busy) continue;
        c->road = 0; c->speed = Q8(M(6)); c->ai = AI_TRAFFIC; c->active = 1; c->police = 0; c->wait = 1; c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0; c->flee = 0;
        return;
    }
    c->active = 0; return;
#endif
    int pbx = plx() >> 10, pby = ply() >> 10;
    /* near the edge of the grid or out of town: some of the traffic uses the coastal road */
    int out = plx() < M(90) || ply() < M(90) || plx() > GRID_U - M(90) || ply() > GRID_U - M(90);
    if (out && (rnd() & 1) && spawn_coast_near(c)) {
        c->speed = Q8(M(9)); c->ai = AI_TRAFFIC; c->active = 1; c->police = 0; c->wait = 1; c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0; c->flee = 0;
        return;
    }
    for (int tries = 0; tries < 12; tries++) {
        int dir = rnd() & 3;
        int road = clampi(((dir & 1) ? pbx : pby) + rndr(-1, 2), 0, NB);
        int at = clampi(((dir & 1) ? pby : pbx) + rndr(-2, 3), 1, NB - 1);
        place_on_lane(c, dir, road, at, 20);
        int d = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply());
        if (d > M(60) && d < M(130)) break;
    }
    c->speed = Q8(M(6)); c->ai = AI_TRAFFIC; c->active = 1; c->police = 0; c->wait = 1; c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0; c->flee = 0;
}

#ifndef NO_PEDSTOP
#define NO_PEDSTOP 0
#endif
/* a pedestrian in the car's path within its stopping distance (plus a margin): traffic brakes for people. Only about
   one car a frame looks, so it goes through everyone itself (v3.6: a list of those near the player took three times as long) */
static int ped_ahead(const Car *c)
{
    int hx = icos(c->head >> 8), hy = isin(c->head >> 8);
    int cx = c->x >> 8, cy = c->y >> 8;
    int sp = c->speed >> 8; if (sp < 0) sp = 0;
    int look = M(6) + (sp * 13 >> 4);                       /* 6 m + 0.8 s of travel (looks come every 4th frame) */
    const int lim = look + M(2);
    for (const Ped *p = peds; p < peds + MAX_PEDS; p++) {
        int x = p->x >> 8, dx = x - cx;
        if ((unsigned)(dx + lim) > 2u * lim) continue;
        int y = p->y >> 8, dy = y - cy;
        if (iabs(dy) > lim || !p->active || p->down) continue;
        int fwd = (dx * hx + dy * hy) >> 14;
        if (fwd <= 0 || fwd >= look) continue;
        if (dist_approx(x - plx(), y - ply()) >= M(80)) continue;
        int lat = (dx * hy - dy * hx) >> 14, lat2 = lat;
        if (p->state != S_IDLE) {                           /* moving: where it will be in about a second (walk 1.4 m/s, run 4) */
            int a = p->head >> 8, d = p->run || p->state == S_FLEE ? M(4) : M(2.8);   /* run 1 s, walk 2 s ahead */
            lat2 += (d * ((icos(a) * hy - isin(a) * hx) >> 14)) >> 14;
        }
        if (lat > lat2) { int t = lat; lat = lat2; lat2 = t; }
        if (lat2 > -M(1.6) && lat < M(1.6)) return 1;       /* in the lane now or stepping into it */
    }
    return 0;
}

static void car_vel(const Car *c, int *vx, int *vy);
static void furn_bump(Car *c), furn_update(int dt);
static void dims_of(int model, int *hl, int *hw);
/* one car within 16 m of c (dx, dy from c): does it block? */
FAST_CODE(3) SHARED int obs_one(const Car *c, int i, int dx, int dy, int *shift, int *lead)
{
    int hx = icos(c->head >> 8), hy = isin(c->head >> 8);
    int fwd = (dx * hx + dy * hy) >> 14;
    int lat = (dx * hy - dy * hx) >> 14, lat2 = lat;
    if (shift && i >= 0 && i != pl.in_car && cars[i].ai == AI_NONE && cars[i].speed == 0 && lat > 0 && fwd > -M(5) && fwd < M(18)) {
        /* parked at the kerb on our right, from 18 m ahead until we are past it: go round if 1.6 m left is enough */
        int ohl, ohw, mhl, mhw; dims_of(cars[i].model, &ohl, &ohw); dims_of(c->model, &mhl, &mhw);
        int need = mhw + ohw + M(0.3) - lat;          /* further left than we are now (1: hold this line) */
        if (need < 1) need = 1;
        if (need <= M(1.6)) { if (need > *shift) *shift = need; return 0; }
    }
    if (fwd <= 0 || fwd >= M(11)) return 0;
    int band = M(1.5);
    if (i >= 0) {
        int vx, vy; car_vel(&cars[i], &vx, &vy); vx >>= 8; vy >>= 8;   /* a crossing car: where it will be in 0.75 s */
        lat2 += ((vx * hy - vy * hx) >> 14) * 3 >> 2;
        if (lat > lat2) { int t = lat; lat = lat2; lat2 = t; }
        /* the band: our half width plus the other car's half extent across our lane at its angle */
        int ohl, ohw, mhl, mhw, r = angdiff(cars[i].head >> 8, c->head >> 8) & 4095;
        dims_of(cars[i].model, &ohl, &ohw); dims_of(c->model, &mhl, &mhw);
        int sn = iabs(isin(r)), ext = (ohw * iabs(icos(r)) + ohl * sn) >> 14;
        if (sn > 4240) band = mhw + ext + M(0.2);   /* angled across the lane (over 15 degrees): turning or crossing */
        if (band < M(1.5)) band = M(1.5);
        if (lat2 > -band && lat < band && lead && cars[i].speed > Q8(M(1)) && iabs(angdiff(cars[i].head >> 8, c->head >> 8)) < 340) {
            int gap = fwd - ohl - mhl, v;                  /* going our way: follow it, bumper to bumper */
            if (gap < M(2)) v = 0;
            else if (gap < M(5)) v = cars[i].speed / 3 * (gap - M(2)) / M(1);
            else v = cars[i].speed + Q8(gap - M(5));     /* close up at (gap - 5 m) per second */
            if (*lead < 0 || v < *lead) *lead = v;
            return 0;
        }
    }
    return lat2 > -band && lat < band;
}
/* a car ahead in our lane? (shift: when not 0, a parked car at the kerb that we can pass by moving left up to
   1.6 m is not a block; *shift is how far left to go. lead: when not 0, a car going our way at over 1 m/s is not
   a block either; *lead (start it at -1) is the speed to follow it at, slower the closer it is) */
static int obstacle_ahead(int self, const Car *c, int *shift, int *lead)
{
    int cx = c->x >> 8, cy = c->y >> 8;
    for (int k = -1; k < n_near; k++) {
        int i = k < 0 ? -1 : near_cars[k];
        if (i == self) continue;
        int ox, oy;
        if (i < 0) { if (pl.in_car >= 0) continue; ox = plx(); oy = ply(); }
        else { ox = cars[i].x >> 8; oy = cars[i].y >> 8; }
        int dx = ox - cx, dy = oy - cy;
        if (dx < -M(16) || dx >= M(16) || dy < -M(16) || dy >= M(16)) continue;
        if (obs_one(c, i, dx, dy, shift, lead)) return 1;
    }
    return 0;
}

FAST_CODE(1) static void steer_to(Car *c, int tx, int ty, int rate, int dt, int *diff_out)
{
    int x = c->x >> 8, y = c->y >> 8;
    int want = iatan2(ty - y, tx - x);
    int diff = angdiff(want, c->head >> 8);
    *diff_out = diff;
    int mt = rate * dt / TICKS + 1;
    if (diff > mt) diff = mt; else if (diff < -mt) diff = -mt;
    if (c->speed < 0) diff = -diff;
    c->head = (c->head + Q8(diff)) & (Q8(4096) - 1);
}

static void approach_speed(Car *c, int target, int acc, int dec, int dt)
{
    if (c->speed < target) { c->speed += acc / 64 * dt / (TICKS / 64); if (c->speed > target) c->speed = target; }
    else { c->speed -= dec / 64 * dt / (TICKS / 64); if (c->speed < target) c->speed = target; }
}

static int tail_mode;
SHARED int crim_ped = -1, crim_car = -1, crim_police = -1;   /* the current street crime */
/* Gunfire or an explosion at (x, y): ordinary traffic within range floors it away from the danger for
   a few seconds, over sidewalks and grass if that is the way out, then finds its road again. */
static void car_panic(int x, int y, int range)
{
    for (int i = 0; i < ncars; i++) {
        Car *c = &cars[i];
        if (!c->active || c->ai != AI_TRAFFIC || i == pl.in_car || i == SLOT_MISSION || i == crim_car || IS_WRECK(c)) continue;
        if (dist_approx((c->x >> 8) - x, (c->y >> 8) - y) > range) continue;
        c->flee = 4 * 256; c->tx = x; c->ty = y; c->wait = 1;
    }
}
/* after fleeing: back to the lane (or coast-road waypoint) ahead in the direction the car now faces */
static void traffic_rejoin(Car *c)
{
#ifdef NEWMAP
    nav_rejoin(c); return;
#endif
    int x = c->x >> 8, y = c->y >> 8, h = c->head >> 8;
    if (c->road == ROAD_COAST) {
        int best = 0, bd = 0x7FFFFFFF;
        for (int k = 0; k < NCOAST_WP; k++) {
            int d = dist_approx(coast_wp[k][0] - x, coast_wp[k][1] - y);
            if (d < bd) { bd = d; best = k; }
        }
        int n = (best + 1) % NCOAST_WP;
        int a = iatan2(coast_wp[n][1] - coast_wp[best][1], coast_wp[n][0] - coast_wp[best][0]);
        c->dir = iabs(angdiff(a, h)) < 1024 ? 0 : 1;
        c->cp = c->dir ? (best + NCOAST_WP - 1) % NCOAST_WP : n;
        coast_target(c);
        return;
    }
    for (int tries = 0; tries < 2; tries++) {
        int dir = ((h + 512) >> 10) & 3;               /* 0 +x, 1 +y, 2 -x, 3 -y */
        int along = (dir & 1) ? y : x, across = (dir & 1) ? x : y;
        int road = clampi((across - M(6) + 512) >> 10, 0, NB);
        int cross = ((along - M(6)) >> 10) + (dir == 0 || dir == 1);
        if (cross >= 0 && cross <= NB) { c->dir = dir; c->road = road; c->cross = cross; break; }
        h += 2048;                                     /* past the edge of the grid: turn back */
        c->dir = (dir + 2) & 3; c->road = road; c->cross = clampi(cross, 0, NB);
    }
    lane_point(c->dir, c->road, c->cross, &c->tx, &c->ty);
}
/* The turn of a traffic car. On the GBA ordinary ones have it in car_traffic (actors.s, v3.7), which does the same as this,
   obstacle_ahead and ped_ahead: change them together. This is for cars in panic, the job's car and the carjacked one. */
static __attribute__((noinline)) void update_traffic(int i, int dt, int nearp)
{
    Car *c = &cars[i];
    int x = c->x >> 8, y = c->y >> 8;
    if (c->flee > 0) {
        c->flee -= dt >> 6;
        int away = iatan2(y - c->ty, x - c->tx), h = c->head >> 8;
        int dh = angdiff(away, h);
        int go = iabs(dh) < 1024 ? h + dh / 4 : away;  /* already heading away: keep going, bending off */
        int diff; steer_to(c, x + ((icos(go & 4095) * M(20)) >> 14), y + ((isin(go & 4095) * M(20)) >> 14), 1800, dt, &diff);
        int target = Q8(M(15));
        if (nearp && obstacle_ahead(i, c, 0, 0)) target = Q8(M(3));
        approach_speed(c, target, Q8(M(8)), Q8(M(14)), dt);
        if (c->flee <= 0) { c->flee = 0; traffic_rejoin(c); }
        return;
    }
    int dx = c->tx - x, dy = c->ty - y;
#ifdef NEWMAP
    const int coast = 0;
#else
    int coast = c->road == ROAD_COAST;
#endif
    if (coast) {
        if (dx * dx + dy * dy < M(5) * M(5)) {
            c->cp = c->dir ? (c->cp + NCOAST_WP - 1) % NCOAST_WP : (c->cp + 1) % NCOAST_WP;
            coast_target(c);
        }
    } else if (dx * dx + dy * dy < M(3) * M(3)) {
#ifdef NEWMAP
        nav_advance(c);
#else
        ai_choose(c);
#endif
    }
    int shift = 0, lead = -1, blocked = nearp && obstacle_ahead(i, c, &shift, &lead);
    int ax = c->tx, ay = c->ty;
#ifdef NEWMAP
    if (shift && !coast) nav_aim(c, shift, &ax, &ay);       /* round a parked car */
#endif
    int diff; steer_to(c, ax, ay, 1100, dt, &diff);
    int target = coast ? Q8(M(12)) : Q8(M(9));
    if (i == SLOT_MISSION) target = tail_mode ? Q8(M(10)) >> (tail_mode - 1) : Q8(M(17));
    if (i == crim_car) target = Q8(M(16));                    /* a carjacker making off */   /* a fleeing (or unaware, tailed) mission car */
    if (diff > 6 || diff < -6) target = Q8(M(5));
    if (blocked) {                                     /* a car ahead: stop; after a long wait only creep (a jam breaks, nobody is rammed) */
        int cap = c->wait > 0 ? 0 : Q8(M(2.5));   /* v3.2.2: 1.5 m/s for 25 frames was too little to clear a knot of turning cars */
        if (target > cap) target = cap;
    }
    if (shift && target > Q8(M(5))) target = Q8(M(5));
    if (!blocked && lead >= 0 && target > lead) target = lead;   /* following a car going our way */
    /* people in the lane: stop (after a wait, creep at walking pace so a person standing in the road can't jam traffic) */
    if (!NO_PEDSTOP && i != SLOT_MISSION && i != crim_car) {
        if (((frame_no + i) & 3) == 0) c->pstop = (u8)(nearp && ped_ahead(c));   /* look every 4th frame (people are slow) */
        if (c->pstop) target = c->wait >= 0 ? 0 : Q8(M(1.5));
    }
    if (target == 0 && c->speed == 0) { if (++c->wait > 50) c->wait = -40; }
    else if (c->wait < 0) c->wait++;
    else if (c->wait == 0) c->wait = 1;
    approach_speed(c, target, Q8(M(4)), c->pstop || blocked ? Q8(M(18)) : Q8(M(12)), dt);   /* someone in the lane or a car stopped ahead: brake hard */
}

/* ------------------------------------------------------------ police */
static void crew_exit(Car *c);
#define TIPPED 0x80                                 /* Car.lean of such a car */
#define IS_TIPPED(c) ((c)->lean == TIPPED)
static void tip_hit(Car *c, int nx, int ny, int dv);
static void tip_blast(Car *c, int x, int y, int d, int own);

static void crim_target(int *tx, int *ty, int *spd);
#ifdef NEWMAP
/* ---- v2.27: patrol and hunter cars know the streets. In sight of the target with nothing in the way they drive
   straight at it; otherwise they follow the road network by the quickest way (nav_next, worked out by gen_map.py) */
#ifndef LOST_T
#define LOST_T (TICKS * 3 / 2)          /* out of sight this long: they search where they last saw you */
#endif
static int hunt_e = -1, hunt_x, hunt_y;                  /* the target's road edge and position, renewed every 8 frames */
static int nav_link(int from, int to)                    /* link to leave junction `from` by, or -1 */
{
    const u8 *run = nm_nnext + nm_nnstart[from];
    while ((to -= (*run & 15) + 1) >= 0) run++;
    int k = *run >> 4;
    return k == 15 ? -1 : nm_nlinks[nm_nnodes[from].e0 + k];
}
static int hunt_leave(int node)                          /* the link to take at a junction to get to the target */
{
    const NmEdge *h = &nm_nedges[hunt_e];
    if (node == h->a) return hunt_e * 2;
    if (node == h->b) return hunt_e * 2 + 1;
    const NmNode *n = &nm_nnodes[node], *a = &nm_nnodes[h->a], *b = &nm_nnodes[h->b];
    return nav_link(node, dist_approx(a->x - n->x, a->y - n->y) < dist_approx(b->x - n->x, b->y - n->y) ? h->a : h->b);
}
/* on to the road nearest the car, in the direction that leads to the target */
static void hunt_join(Car *c)
{
    nav_rejoin(c);
    if (hunt_e < 0) return;
    const NmEdge *e = &nm_nedges[c->ne]; int nd = c->nd;
    if (c->ne == hunt_e) {                               /* already in the right street: toward the nearer end to it */
        const NmPt *P = nm_npts + e->p0;
        int k = c->nk, best = k, bd = 0x7fffffff;
        for (int i = 0; i < e->n; i++) { int d = dist_approx(P[i].x - hunt_x, P[i].y - hunt_y); if (d < bd) { bd = d; best = i; } }
        if (best != k) nd = best < k;
    } else if (hunt_leave(e->a) >> 1 == c->ne) nd = 0;
    else if (hunt_leave(e->b) >> 1 == c->ne) nd = 1;
    if (nd != c->nd) {
        int k = c->nk + (nd ? -1 : 1);
        c->nd = (u8)nd; c->nk = (u16)clampi(k, 0, e->n - 1);
    }
    nav_target(c);
}
static void hunt_advance(Car *c, int search)
{
    const NmEdge *e = &nm_nedges[c->ne];
    if ((c->nd ? c->nk > 0 : c->nk + 1 < e->n) || search || hunt_e < 0) { nav_advance(c); return; }
    int v = hunt_leave(c->nd ? e->a : e->b);
    if (v < 0) { nav_advance(c); return; }
    c->ne = (u16)(v >> 1); c->nd = (u8)(v & 1); c->nk = (u16)(c->nd ? nm_nedges[c->ne].n - 2 : 1);
    nav_target(c);
}
/* can a car drive straight from a to b? (buildings, water and guard rails) */
static int drive_clear(int x, int y, int bx, int by)
{
    int a = iatan2(by - y, bx - x), c = icos(a), s = isin(a), d = dist_approx(bx - x, by - y) - M(3);
    while (d > M(1)) {
        int n = (d - M(1)) / M(0.5) + 1; if (n > 36) n = 36;
        if (world_first_blocked(x, y, -c, -s, n, M(0.9)) < n) return 0;
        int t = M(1) + (n - 1) * M(0.5);
        x += (c * t) >> 14; y += (s * t) >> 14; d -= t;
    }
    return 1;
}
#endif
EWRAM_BSS static int seen_x, seen_y;                               /* where the police last saw you */
static __attribute__((noinline)) void update_police(int i, int dt)
{
    Car *c = &cars[i];
    int tx = plx(), ty = ply(), chasing_crim = wanted == 0 && i == crim_police;
    int crim_spd = 0;
    if (chasing_crim) crim_target(&tx, &ty, &crim_spd);
    else if (pl.in_car >= 0) {     /* lead the target a little */
        tx += cars[pl.in_car].vx / 512; ty += cars[pl.in_car].vy / 512;
    }
    int search = 0;
    if (c->ai == AI_POLICE && !chasing_crim && lost_t > LOST_T) { tx = seen_x; ty = seen_y; search = 1; }   /* lost you: to where you were */
    int d = dist_approx(tx - (c->x >> 8), ty - (c->y >> 8));
    int turn = 1500;
    /* fewer stars, calmer police: 24, 27, 30, 33 m/s at 1 to 4 stars */
    int vcap = c->ai == AI_POLICE && wanted > 0 && wanted < 4 ? Q8(M(21)) + wanted * Q8(M(3)) : Q8(M(33)), vtop = vcap;
#ifdef NEWMAP
    static u32 hunt_t; static int hunt_kind;
    int kind = chasing_crim | search << 1;
    if (frame_no - hunt_t >= 8 || kind != hunt_kind || hunt_e < 0) {
        int si = nav_nearest_seg(tx, ty, 0);
        hunt_t = frame_no; hunt_kind = kind; hunt_x = tx; hunt_y = ty;
        if (si >= 0) hunt_e = nm_segref[si].e;
    }
    if (((frame_no + i * 3) & 7) == 0 || c->rev > 0) {      /* road: 1 by the streets, 0 straight at the target */
        int by_road = search || d > M(45) || !drive_clear(c->x >> 8, c->y >> 8, tx, ty);
        if (by_road && (!c->road || ((frame_no >> 3) & 7) == (i & 7))) hunt_join(c);
        c->road = (u8)by_road;
    }
    if (c->road && c->rev <= 0) {
        int px = c->tx - (c->x >> 8), py = c->ty - (c->y >> 8), pd = dist_approx(px, py), h = c->head >> 8;
        if (pd < M(5) || (pd < M(12) && px * icos(h) + py * isin(h) < 0)) {
            hunt_advance(c, search && d < M(30));
            px = c->tx - (c->x >> 8); py = c->ty - (c->y >> 8); pd = dist_approx(px, py);
        }
        const NmEdge *e = &nm_nedges[c->ne];
        if (pd < M(22) && c->nk == (c->nd ? 0 : e->n - 1)) vcap = Q8(M(15));      /* a junction coming up */
        int off = iabs(angdiff(iatan2(py, px), h));
        if (off > 200) vcap = Q8(M(13));
        if (search && vcap > Q8(M(18))) vcap = Q8(M(18));
        tx = c->tx; ty = c->ty; turn = 1900;
    }
#endif
    if (c->rev > 0) {              /* backing out after getting stuck */
        c->rev -= dt >> 6;
        approach_speed(c, -Q8(M(6)), Q8(M(14)), Q8(M(20)), dt);
        int diff; steer_to(c, tx, ty, 900, dt, &diff);
        return;
    }
    int diff; steer_to(c, tx, ty, turn, dt, &diff);
    int target = d > M(30) ? vtop : d > M(12) ? Q8(M(20)) : Q8(M(10));
    if (c->road) target = d > M(30) || vcap < Q8(M(24)) ? vcap : Q8(M(24));
    if (iabs(diff) > 700) target = Q8(M(7));
    if (pl.in_car < 0 && !chasing_crim && d < M(22)) { int most = c->ai == AI_POLICE ? Q8(M(5)) : Q8(M(9)); if (target > most) target = most; }    /* v3.2: on foot you get a chance to jump clear */
    approach_speed(c, target, Q8(M(13)), Q8(M(24)), dt);
    if (c->speed < Q8(M(1.5)) && d > M(8)) { if (++c->stuck > 45) { c->stuck = 0; c->rev = 256; } }
    else if (c->ai == AI_RIVAL && d <= M(8) && iabs(c->speed) < Q8(M(6)) && pl.in_car >= 0 && iabs(cars[pl.in_car].speed) < Q8(M(6))) {
        if (++c->stuck > 35) { c->stuck = 0; c->rev = 420; }                  /* v3.2: wedged against you: back off and come again */
    } else c->stuck = 0;
    int pspd = chasing_crim ? crim_spd : pl.in_car >= 0 ? iabs(cars[pl.in_car].speed) : 0;
    if (c->crew && d < M(14) && pspd < Q8(M(3))) {
        crew_exit(c);
        if (chasing_crim && crim_ped >= 0)            /* the crew goes after the criminal, not you */
            for (int k = PED_CREW0; k < PED_MISSION0; k++) if (peds[k].active && peds[k].state == S_CHASE) { peds[k].state = S_COPCHASE; peds[k].tgt = (s8)crim_ped; }
    }
}

static int out_of_view(int x, int y);
static int active_police(void)                    /* patrol cars in the chase (not those left far behind) */
{
    int n = 0;
    for (int i = 0; i < NPOLICE; i++) {
        const Car *c = &cars[SLOT_POLICE0 + i];
        if (c->active && c->ai == AI_POLICE && dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) < M(115)) n++;
    }
    return n;
}

/* Traffic vehicles: every civilian vehicle at least once, everyday ones more often. A traffic car
   picks a new one each time it respawns out of sight, so the whole fleet turns up on the road. */
static const u16 traffic_models[] = {
    CAR_COUPE_BLUE, CAR_COUPE_BLACK, CAR_MUSCLE_ORANGE, CAR_MUSCLE_SILVER, CAR_HATCH_LIME, CAR_HATCH_WHITE,
    CAR_SUPER_RED, CAR_SUPER_YELLOW, CAR_SEDAN_SILVER, CAR_SEDAN_BLUE, CAR_TAXI, CAR_SUV_BLACK,
    CAR_SUV_WHITE, CAR_HATCH5_RED, CAR_HATCH5_GREEN, CAR_PICKUP_WHITE, CAR_PICKUP_BLUE, CAR_VAN_WHITE,
    CAR_WAGON_BROWN, CAR_TUNER_GREEN, CAR_LUXURY_BLACK, CAR_MINIVAN_SILVER, CAR_BOXTRUCK_WHITE, CAR_YACHT_MAROON,
    CAR_AMBULANCE, CAR_SEDAN00, CAR_SUV00, CAR_PICKUP00, CAR_WAGON00, CAR_TAXI90,
    CAR_SUV90, CAR_MINIVAN90, CAR_SEDAN80, CAR_WEDGE80, CAR_VAN80, CAR_CLASSIC_PICKUP,
    CAR_TAXI, CAR_TAXI, CAR_TAXI, CAR_TAXI, CAR_TAXI, CAR_TAXI,
    CAR_SEDAN_SILVER, CAR_SEDAN_SILVER, CAR_SEDAN_SILVER, CAR_SEDAN80, CAR_SEDAN80, CAR_SEDAN80,
    CAR_SEDAN_BLUE, CAR_SEDAN_BLUE, CAR_MINIVAN_SILVER, CAR_MINIVAN_SILVER, CAR_PICKUP_WHITE, CAR_PICKUP_WHITE,
    CAR_VAN_WHITE, CAR_VAN_WHITE, CAR_SUV_BLACK, CAR_SUV_BLACK, CAR_HATCH_WHITE, CAR_TAXI90,
    CAR_SUV_WHITE, CAR_SEDAN00, CAR_SUV00, CAR_WAGON00,
#define VEHICLE(id, name, ...) id,
#include "borough.inc"
#undef VEHICLE
};
static u16 random_model(const u16 *models, unsigned count)
{
    return models[((rnd() & 65535u) * count) >> 16];
}
static u16 traffic_model(void)
{
    return random_model(traffic_models, sizeof traffic_models / sizeof traffic_models[0]);
}

static void spawn_police(void)
{
    for (int i = 0; i < NPOLICE; i++) {
        Car *c = &cars[SLOT_POLICE0 + i];
        if (c->active) {            /* v2.27: a car left empty, wrecked or far behind is replaced (a long chase used to run out of police) */
            int x = c->x >> 8, y = c->y >> 8, d = dist_approx(x - plx(), y - ply());
            if (SLOT_POLICE0 + i == pl.in_car || SLOT_POLICE0 + i == crim_police || c->ai == AI_RIVAL) continue;
            if (d < (c->ai == AI_POLICE ? M(115) : M(60)) || !out_of_view(x, y)) continue;
        }
        spawn_traffic_near(c);
        if (!c->active) return;
        c->mods = 0; c->model = cop_model(); c->police = 1; c->ai = AI_POLICE; c->crew = 1; c->speed = Q8(M(15)); c->dmg = 0; c->burn = 0;
        c->stuck = 0; c->rev = 0;
        return;
    }
}

/* ------------------------------------------------------------ radio */
static const char *const station_name[NSTATIONS] = { "HARBOR FM", "KICK 104.5", "IRON 97", "LOW END 88", "SMOOTH 101",
                                                     "GULL 99.9", "NEON 106", "RIOT 94.1", "FUNK 102.7", "HERITAGE 90.5" };
static const char *const station_label[NSTATIONS] = {   /* shown when you tune in */
    "HARBOR FM - POP", "KICK 104.5 - CLUB HOUSE", "IRON 97 - ROCK", "LOW END 88 - HIP-HOP", "SMOOTH 101 - LATE-NIGHT JAZZ",
    "GULL 99.9 - REGGAE", "NEON 106 - SYNTHWAVE", "RIOT 94.1 - PUNK", "FUNK 102.7 - FUNK", "HERITAGE 90.5 - CLASSICAL" };
static const char *radio_label(void) { return g_snd.radio_on ? station_label[g_snd.station] : "RADIO OFF"; }
static void radio_show(void) { g_hud.radio_name = radio_label(); g_hud.radio_t = TICKS * 5 / 2; }
/* step through the stations and "off" (UP/DOWN in a car, or A on the pause menu) */
static void radio_step(int d)
{
    int cur = g_snd.radio_on ? g_snd.station : NSTATIONS;
    cur = (cur + d + NSTATIONS + 1) % (NSTATIONS + 1);
    if (cur == NSTATIONS) g_snd.radio_on = 0; else { g_snd.radio_on = 1; g_snd.station = cur; }
    g_snd.sfx |= SFX_TUNE;
    radio_show();
}

/* ------------------------------------------------------------ handling */
/* Every model drives differently. top: top speed m/s; acc: 1/10 m/s^2; brk: m/s^2; glo/ghi: tyre grip
   below and above 70% of top speed (10/7 was the old all-car value; lower slides more); r0: turning circle at walking pace,
   1/10 m; rk: how much it widens with speed (16 = 0.5 m per m/s); mass: 16 = an average car (crashes).
   Indexed by sprite set (car_set_of). */
typedef struct { u8 top, acc, brk, glo, ghi, r0, rk, mass; } Handling;
static const Handling handling[CAR_NSETS] = {     /* the owner's fleet (tools/fleet.py SLOTS) */
    /*  0 retro liftback (starter) */ { 52,  90, 28, 11, 8, 42, 15, 15 },
    /*  1 modern muscle coupe  */ { 60, 115, 28,  9, 6, 48, 16, 19 },
    /*  2 vintage longnose     */ { 59, 112, 22,  8, 5, 52, 18, 21 },
    /*  3 classic fastback     */ { 59, 112, 22,  8, 5, 52, 18, 21 },
    /*  4 performance hatch    */ { 56, 105, 30, 11, 8, 42, 14, 15 },
    /*  5 vintage city car     */ { 38,  50, 22,  9, 7, 38, 13, 11 },
    /*  6 aero hypercar        */ { 69, 150, 36, 12, 9, 46, 15, 17 },
    /*  7 endurance coupe      */ { 68, 146, 36, 13,10, 46, 15, 17 },
    /*  8 family sedan         */ { 50,  83, 28, 10, 7, 48, 16, 17 },
    /*  9 commuter wagon       */ { 50,  82, 28, 10, 7, 50, 17, 18 },
    /* 10 city taxi            */ { 48,  77, 26,  9, 6, 50, 17, 19 },
    /* 11 short off-roader     */ { 44,  70, 24,  8, 5, 48, 17, 21 },
    /* 12 expedition utility   */ { 40,  60, 22,  7, 5, 56, 19, 25 },
    /* 13 patrol sedan         */ { 59,  99, 30, 10, 7, 48, 16, 21 },
    /* 14 classic mid-engine   */ { 62, 120, 32, 12, 9, 44, 15, 16 },
    /* 15 mid-engine compact   */ { 58, 108, 30, 12, 9, 42, 14, 14 },
    /* 16 crew pickup          */ { 46,  76, 22,  7, 5, 60, 20, 29 },
    /* 17 classic pony coupe   */ { 58, 108, 22,  8, 5, 50, 17, 20 },
    /* 18 compact minivan      */ { 38,  52, 22,  8, 6, 44, 15, 14 },
    /* 19 two-tone hypercar    */ { 70, 148, 36, 12, 9, 48, 16, 22 },
    /* 20 widebody sports      */ { 64, 132, 32, 12, 9, 46, 15, 19 },
    /* 21 classic full-size    */ { 50,  80, 22,  8, 5, 56, 19, 22 },
    /* 22 compact delivery van */ { 42,  62, 22,  8, 6, 52, 17, 20 },
    /* 23 tactical van         */ { 38,  54, 18,  6, 4, 70, 24, 50 },
    /* 24 classic muscle coupe */ { 59, 112, 22,  8, 5, 52, 18, 21 },
    /* 25 high-roof ambulance  */ { 44,  62, 22,  7, 5, 62, 21, 32 },
    /* 26 classic sport hardtop*/ { 58, 110, 22,  8, 5, 52, 18, 21 },
    /* 27 vintage touring      */ { 59, 110, 24,  9, 6, 50, 17, 19 },
    /* 28 mid-engine sports    */ { 67, 138, 34, 12, 9, 46, 15, 18 },
    /* 29 classic wedge        */ { 64, 120, 30, 11, 8, 48, 16, 18 },
    /* 30 classic panel van    */ { 36,  46, 18,  7, 5, 50, 17, 16 },
    /* 31 track supercar       */ { 69, 150, 36, 13,10, 48, 16, 19 },
    /* 32 widebody roadster    */ { 54, 100, 30, 12, 9, 40, 14, 13 },
    /* 33 hybrid hatch         */ { 48,  80, 28, 10, 7, 42, 14, 15 },
    /* 34 rear-engine sports   */ { 62, 120, 32, 11, 8, 44, 15, 16 },
    /* 35 box ambulance        */ { 42,  58, 20,  7, 5, 64, 22, 36 },
    /* 36 touring supercar     */ { 67, 140, 34, 12, 9, 46, 15, 18 },
    /* 37 retro patrol coupe   */ { 58, 100, 30, 10, 7, 46, 15, 17 },
    /* 38 highway patrol sedan */ { 60, 104, 30, 10, 7, 48, 16, 20 },
#define VEHICLE(id, name, ...) [id / CAR_SET_FRAMES] = { __VA_ARGS__ },
#include "borough.inc"
#undef VEHICLE
};
static int car_set_of(int model);
#include "gearbox.h"
/* whose recorded engine it has (sound.h ENG_*), at which pitch (32 = as recorded), and how many gears; in the order of handling[] */
static const Motor motors[CAR_NSETS] = {
    { ENG_SPORT4, 33, 5 }, { ENG_V8, 32, 6 }, { ENG_BIG8, 32, 4 }, { ENG_BIG8, 33, 4 }, { ENG_SPORT4, 34, 6 }, { ENG_FLAT4, 32, 4 },
    { ENG_V10, 32, 6 }, { ENG_V10, 33, 6 }, { ENG_FOUR, 32, 5 }, { ENG_FOUR, 31, 5 }, { ENG_V8, 30, 4 }, { ENG_SIX, 29, 5 },
    { ENG_DIESEL, 32, 5 }, { ENG_V8, 31, 5 }, { ENG_V10, 30, 5 }, { ENG_SPORT4, 32, 5 }, { ENG_V8, 30, 6 }, { ENG_BIG8, 34, 4 },
    { ENG_FOUR, 30, 5 }, { ENG_V10, 29, 6 }, { ENG_SIX, 33, 6 }, { ENG_BIG8, 30, 4 }, { ENG_DIESEL, 34, 5 }, { ENG_DIESEL, 30, 5 },
    { ENG_BIG8, 31, 4 }, { ENG_DIESEL, 32, 5 }, { ENG_BIG8, 32, 4 }, { ENG_SIX, 30, 5 }, { ENG_V10, 31, 6 }, { ENG_V10, 30, 5 },
    { ENG_FLAT4, 30, 4 }, { ENG_V10, 33, 6 }, { ENG_SPORT4, 32, 5 }, { ENG_FOUR, 33, 4 }, { ENG_SIX, 34, 5 }, { ENG_DIESEL, 29, 5 },
    { ENG_V10, 30, 6 }, { ENG_V8, 33, 5 }, { ENG_V8, 31, 6 }, { ENG_TURBO6, 32, 6 }, { ENG_SPORT4, 31, 5 }, { ENG_SIX, 33, 6 },
    { ENG_V8, 30, 6 }, { ENG_SPORT4, 30, 5 }, { ENG_V8, 31, 6 }, { ENG_SIX, 30, 4 }, { ENG_SIX, 31, 5 }, { ENG_SIX, 32, 5 },
    { ENG_FOUR, 34, 6 }, { ENG_SPORT4, 29, 6 }, { ENG_BIG8, 30, 4 }, { ENG_FLAT4, 34, 4 }, { ENG_SPORT4, 32, 6 }, { ENG_FOUR, 31, 6 },
    { ENG_V10, 32, 6 }, { ENG_SPORT4, 33, 5 }, { ENG_SPORT4, 34, 5 }, { ENG_TURBO6, 30, 5 }, { ENG_SPORT4, 30, 5 }, { ENG_SIX, 31, 4 },
    { ENG_SPORT4, 31, 5 }, { ENG_FOUR, 34, 5 }, { ENG_V8, 33, 6 }, { ENG_DIESEL, 33, 5 }, { ENG_FOUR, 32, 6 }, { ENG_BIG8, 32, 4 },
    { ENG_V8, 31, 5 }, { ENG_FOUR, 35, 5 }, { ENG_FLAT4, 33, 4 } };
static const Motor *motor_of(int model);
static Gearbox gears;
/* police cars: two patrol sedans and, now and then, the retro patrol coupe (in the CAR_LIMO slot) */
static u16 cop_model(void)
{
    static const u16 m[4] = { CAR_POLICE, CAR_POLICE_SUV, CAR_POLICE, CAR_LIMO };
    return m[rnd() & 3];
}
static const Handling *handling_of(int model)
{
    int k = car_set_of(model);
    return &handling[k < 0 ? 8 : k];
}
static const Motor *motor_of(int model) { const int k = car_set_of(model); return &motors[k < 0 ? 8 : k]; }
/* ------------------------------------------------------------ player car */
static __attribute__((noinline)) void drive(Car *c, u16 keys, int dt)
{
    int a = c->head >> 8;
    int ca = icos(a), sa = isin(a);
    int fwd = ((c->vx >> 4) * ca + (c->vy >> 4) * sa) >> 10;
    shove = iabs(fwd) > Q8(M(6)) || c->dmg >= CAR_FIRE ? 0 : (keys & (KEY_A | KEY_R)) == KEY_A ? 1 : (keys & (KEY_A | KEY_B)) == KEY_B ? -1 : 0;
    int lat = ((c->vx >> 4) * sa - (c->vy >> 4) * ca) >> 10;
    int steer = (keys & KEY_LEFT) ? 1 : (keys & KEY_RIGHT) ? -1 : 0;
    /* R while holding A pulls the handbrake (R alone still gets out); B + steer at speed too */
    int rbrake = (keys & (KEY_A | KEY_R)) == (KEY_A | KEY_R);
    int handbrake = ((keys & KEY_B) && steer && fwd > Q8(M(9))) || (rbrake && fwd > Q8(M(4)));
    const Handling *hd = handling_of(c->model);
    boosting = (keys & KEY_L) && nitro > 0 && fwd > 0;
    int engine = (c->mods >> 8) & 3, suspension = (c->mods >> 10) & 3;
    int brakes = (c->mods >> 12) & 3;
    int top = hd->top + engine * 3;
    int vmax = Q8(M(1)) * (top + (boosting ? 18 : 0));
    if (rbrake) {                                   /* rear wheels locked: slide and slow down */
        if (fwd > Q8(M(1))) fwd -= Q8(M(6)) / 64 * dt / (TICKS / 64);
        else if (fwd < -Q8(M(1))) fwd += Q8(M(6)) / 64 * dt / (TICKS / 64);
        else fwd = 0;
    } else if (keys & KEY_A) {
        int acc = Q8(M(1)) * hd->acc * (10 + engine) / 100;
        if (fwd > 0) { int ratio = ((vmax - fwd) >> 8) * 256 / (vmax >> 8); if (ratio < 0) ratio = 0; acc = acc * ratio >> 8; }
        if (boosting) acc += Q8(M(14));
        fwd += acc / 64 * dt / (TICKS / 64);
    } else if (keys & KEY_B) {
        if (fwd > Q8(M(1))) fwd -= (handbrake ? Q8(M(9)) : Q8(M(1)) * (hd->brk + 4*brakes)) / 64 * dt / (TICKS / 64);
        else { fwd -= Q8(M(9)) / 64 * dt / (TICKS / 64); if (fwd < -Q8(M(12))) fwd = -Q8(M(12)); }
    } else {
        int drag = Q8(M(2.5)) / 64 * dt / (TICKS / 64) + fwd / 256;
        if (fwd > drag) fwd -= drag; else if (fwd < -drag) fwd += drag; else fwd = 0;
    }
    if (boosting) { nitro -= 260 * dt / TICKS + 1; if (nitro < 0) nitro = 0; }
    {   /* hills: gravity along the slope */
        int dh = ground_rise3(c->x >> 8, c->y >> 8, ca, sa);              /* rise over 3 m */
        int ga = -Q8(M(9.8)) / M(3) * dh;
        if ((keys & (KEY_A | KEY_B)) || iabs(fwd) > Q8(M(1.5)))      /* parked: brake holds it */
            fwd += ga / 64 * dt / (TICKS / 64);
    }
    if (fwd > vmax) fwd -= (fwd - vmax) / 8;
    /* v3.13: grip fades from its low-speed to its high-speed value between 55% and 85% of the top speed (sixteenths): it used
       to change at one speed, which made the car twitch there */
    int grip = handbrake ? 32 : hd->glo * 16 - (hd->glo - hd->ghi) * clampi((fwd >> 12) * 100 / top - 55, 0, 30) * 16 / 30;
    if (!handbrake) {
        if (suspension == 1) grip += 32;
        if (suspension == 2) grip = grip > 80 ? grip - 48 : 32;
    }
    int g = grip * dt * 16 / TICKS; if (g > 256) g = 256;
    lat -= (lat * g) >> 8;
    const int slide = iabs(lat);
    drifting = slide > Q8(M(4.5));                  /* a real slide: fast corners alone reach 3 m/s */
    nitro += (drifting ? 170 : 25) * dt / TICKS;
    if (nitro > 1000) nitro = 1000;
    {   /* The d-pad turns the wheel over a short time instead of jumping to full lock. v3.13 (players found the car twitchy):
           0.11 s to full lock when slow, 0.2 s when fast, back to centre in 0.08 s, across twice as quick */
        int want = steer * 256, rate = want == 0 ? 3200 : handbrake ? 2600 : clampi(2400 - (iabs(fwd) >> 12) * 32, 1300, 2400);
        int step = rate * dt / TICKS + 1;
        if (want && steer_q && (want > 0) != (steer_q > 0)) step *= 2;          /* flicking across: quicker */
        if (steer_q < want) { steer_q += step; if (steer_q > want) steer_q = want; }
        else if (steer_q > want) { steer_q -= step; if (steer_q < want) steer_q = want; }
    }
    if (steer_q) {
        int v = fwd >> 8, av = iabs(v);
        int R = M(1) * hd->r0 / 10 + av * hd->rk / 32;
        if (suspension == 1) R -= R/10;
        int omega = v * 652 / R;
        /* v3.13: the faster, the less the wheel turns: all of it up to 10 m/s, a little over half at 40. The handbrake keeps the full turn and
           a slide adds up to half again, little by little. */
        if (handbrake) omega = omega * 3 / 2;
        else omega = (omega * (256 - (clampi(av - M(10), 0, M(30)) * 60 >> 8)) >> 8) * (256 + clampi((slide - Q8(M(3))) >> 7, 0, 128)) >> 8;
        if (av < M(1)) omega = 0;
        /* the first bit of lock turns less than its share: a tap is a small correction */
        c->head = (c->head + omega * (steer_q * (iabs(steer_q) + 256) / 512) / 256 * dt / 64) & (Q8(4096) - 1);
    }
    c->vx = ((fwd >> 4) * ca + (lat >> 4) * sa) >> 10;
    c->vy = ((fwd >> 4) * sa - (lat >> 4) * ca) >> 10;
    c->speed = fwd;
    if (c->spin) {                                   /* spin from a crash, tyres scrub it off */
        c->head = (c->head + c->spin / 64 * dt / (TICKS / 64)) & (Q8(4096) - 1);
        int sd = 3 * dt; if (sd > TICKS) sd = TICKS;
        c->spin -= (c->spin >> 7) * (sd >> 7);
        if (c->spin > -256 && c->spin < 256) c->spin = 0;
    }
}

/* ---------------------------------------------------------- collisions */
/* Every car is an oriented box sized to its model. Crashes push cars apart along the
   contact normal, bounce them with an impulse, and spin them when hit off-centre. */
static void dims_of(int model, int *hl, int *hw)
{
    /* set index = offset / CAR_SET_FRAMES, by reciprocal multiply (Thumb code has no fast divide) */
    enum { RCP = ((1 << 22) + CAR_SET_FRAMES - 1) / CAR_SET_FRAMES };
    int off = model == CAR_WRECK ? CAR_SEDAN_SILVER - CAR_COUPE_BLUE : model - CAR_COUPE_BLUE;
    int k = off < 0 ? -1 : (int)(((unsigned)off * RCP) >> 22);
    if (k < 0 || k >= CAR_NSETS) k = 0;
    *hl = car_dims[k][0]; *hw = car_dims[k][1];
}

/* v2.18 tyre smoke: puffs left behind the rear wheels while the player's car slides or skids */
#define NPUFF 6
EWRAM_BSS static struct { int x, y, t, h; } puff[NPUFF];   /* t: age in ticks + 1, 0 unused; h: start height */
#define PUFF_LIFE (TICKS * 7 / 10)
static int puff_next;
static void add_puff(int x, int y, int h)
{
    puff[puff_next].x = x; puff[puff_next].y = y; puff[puff_next].h = h; puff[puff_next].t = 1;
    puff_next = (puff_next + 1) % NPUFF;
}
static void tyre_smoke(const Car *c, int on, int dt)
{
    static int side, cd;
    for (int i = 0; i < NPUFF; i++) if (puff[i].t > 0 && (puff[i].t += dt) >= PUFF_LIFE) puff[i].t = 0;
    if (!on) { cd = 0; return; }
    if ((cd -= dt) > 0) return;
    cd = TICKS / 10;                                  /* ten puffs a second, wheels in turn */
    int hl, hw, a = c->head >> 8; dims_of(c->model, &hl, &hw);
    int ca = icos(a), sa = isin(a), back = hl * 3 / 4, lat = side ? hw * 3 / 4 : -hw * 3 / 4;
    side ^= 1;
    add_puff((c->x >> 8) - ((ca * back) >> 14) + ((sa * lat) >> 14), (c->y >> 8) - ((sa * back) >> 14) - ((ca * lat) >> 14), 0);
}
/* sprite frame for a car: 64 view angles at the two nearest elevation levels, 32 at the others.
   Cars are left/right symmetric, so only headings 0..n/2 are stored; the rest are drawn mirrored
   (bit 15 of the frame number = flip horizontally). */
static int car_frame(int model, int level, int rel)
{
    static const u8 off[4] = { 0, 33, 66, 83 };
    int n = level < 2 ? 64 : 32;
    int i = level < 2 ? (((rel + 32) >> 6) & 63) : (((rel + 64) >> 7) & 31);
    if (i <= n / 2) return model + off[level] + i;
    return (model + off[level] + (n - i)) | 0x8000;
}

static int is_player_car(const Car *c) { return pl.in_car >= 0 && c == &cars[pl.in_car]; }
static void car_damage(Car *c, int d, int by_player);
static void car_dent(const Car *c, int x, int y, int nx, int ny, int v, int wide);

static void car_vel(const Car *c, int *vx, int *vy)
{
    if (is_player_car(c)) { *vx = c->vx; *vy = c->vy; return; }
    int a = c->head >> 8;
    *vx = (((c->speed >> 4) * icos(a)) >> 10) + c->kx;
    *vy = (((c->speed >> 4) * isin(a)) >> 10) + c->ky;
}

static void car_add_vel(Car *c, int dvx, int dvy)
{
    c->brk |= CAR_AWAKE;
    if (is_player_car(c)) { c->vx += dvx; c->vy += dvy; return; }
    int a = c->head >> 8, ca = icos(a), sa = isin(a);
    int f = ((dvx >> 4) * ca + (dvy >> 4) * sa) >> 10;     /* along the car: speed */
    c->speed += f;
    c->kx += dvx - (((f >> 4) * ca) >> 10);                 /* the rest: sideways shove */
    c->ky += dvy - (((f >> 4) * sa) >> 10);
}

static void add_spin(Car *c, int rx, int ry, int nx10, int ny10, int j)
{
    /* torque = r x (j n); calibrated so a hard corner hit gives ~half a turn per second */
    int rxn = rx * ny10 - ry * nx10;               /* units * q10 */
    int ds = ((rxn >> 4) * (j >> 8)) >> 1;
    if (ds > 900000) ds = 900000; else if (ds < -900000) ds = -900000;
    c->spin += ds; c->brk |= CAR_AWAKE;
}

/* v2.26: how the player's car takes a wall. Scraping costs speed by how hard the car presses on the wall
   (it used to lose a sixth on every contact step, which glued it there), and a glancing hit swings the nose
   along the wall instead of leaving the car stuck nose-in. Near head-on hits still stop it dead. */
#ifndef WALL_TURN
#define WALL_MU 80                        /* scrape friction, 1/256 of the push into the wall */
#define WALL_TURN 9                       /* how fast the nose swings along the wall (1/s) */
#endif
__attribute__((noinline)) static void player_wall(Car *c, int nx, int ny, int vn, int dt)
{
    int j = -vn * 13 / 10;                                                   /* restitution 0.3 */
    int tvx = c->vx - ((vn >> 2) * nx >> 8), tvy = c->vy - ((vn >> 2) * ny >> 8);
    c->vx += (j >> 2) * nx >> 8; c->vy += (j >> 2) * ny >> 8;
    int lim = (j >> 8) * WALL_MU, tv = dist_approx(tvx, tvy);
    int f = tv ? clampi((lim >> 4) * 256 / ((tv >> 4) + 1), 0, tv < Q8(M(4)) ? 5 : 43) : 0;   /* share of the speed lost, at most 1/6;
                                                                                v3.2: hardly any when slow, or a car leaning on you pins you to the wall */
    c->vx -= (tvx >> 8) * f; c->vy -= (tvy >> 8) * f;
    int a = c->head >> 8, ca = icos(a), sa = isin(a);
    int into = -(ca * nx + sa * ny) >> 10;                                   /* sine of the angle into the wall, Q14 */
    if (into > 0 && into <= 14600 && c->speed > 0) {                  /* 63 degrees or more: head-on */
        int turn = (into * 652 >> 14) * WALL_TURN * dt / (TICKS / 256);      /* Q8 heading units */
        c->head = (c->head + (sa * nx - ca * ny > 0 ? -turn : turn)) & (Q8(4096) - 1);
        a = c->head >> 8;
    }
    c->speed = ((c->vx >> 4) * icos(a) + (c->vy >> 4) * isin(a)) >> 10;
    int v = -vn / 4096; if (v > impact) impact = v;
}

/* v3.2: between two walls (a rail that meets a house) each one can push the car into the other. The middle of your car is
   never left inside anything: it goes back to the last clear place, with a small bounce */
EWRAM_BSS SHARED struct { int x, y; const Car *car; } clear;
SHARED __attribute__((noinline)) void keep_out(Car *c)
{
    if (clear.car == c && c->x == clear.x && c->y == clear.y) return;        /* has not moved since the last look (v3.6) */
    if (world_point_blocked(c->x >> 8, c->y >> 8, -M(0.1))) {        /* never remember such a place: the car would be held in it */
        if (clear.car != c || dist_approx((c->x - clear.x) >> 8, (c->y - clear.y) >> 8) > M(4)) return;
        c->x = clear.x; c->y = clear.y; c->vx = -c->vx / 4; c->vy = -c->vy / 4; c->spin = 0;
        return;
    }
    clear.car = c; clear.x = c->x; clear.y = c->y;
}
/* out of the walls the car is in now, with the knock that gives. On the GBA cars_go (actors.s) calls this only for a car
   with a building or water in the map cells round it */
FAST_CODE(1) SHARED void car_walls(Car *c, int dt)
{
    int player = is_player_car(c);
    int hl, hw; dims_of(c->model, &hl, &hw);
    for (int it = 0; it < 2; it++) {
        int a = c->head >> 8, ca = icos(a), sa = isin(a);
        int x = c->x >> 8, y = c->y >> 8, nx, ny, qx, qy;
        int depth = car_vs_world(x, y, ca, sa, hl, hw, &nx, &ny, &qx, &qy);
        if (!depth) break;
        c->x += Q8((nx * (depth + 1)) >> 10); c->y += Q8((ny * (depth + 1)) >> 10);
        int vx, vy; car_vel(c, &vx, &vy);
        int vn = ((vx >> 2) * nx + (vy >> 2) * ny) >> 8;          /* q8 units/s, <0 = into the wall */
        if (vn >= 0) continue;
        if (player) player_wall(c, nx, ny, vn, dt);
        else {
            int j = -vn * 13 / 10;                                /* restitution 0.3 */
            int tvx = vx - ((vn >> 2) * nx >> 8), tvy = vy - ((vn >> 2) * ny >> 8);
            car_add_vel(c, ((j >> 2) * nx >> 8) - tvx / 6, ((j >> 2) * ny >> 8) - tvy / 6);
        }
        add_spin(c, qx - x, qy - y, nx, ny, -vn * 13 / 20);
        { int v = -vn / 4096; if (player) car_dent(c, qx, qy, nx, ny, v, 260); if (v > 5) car_damage(c, (v - 5) * 7, player); }
    }
}
/* the player's own car, one substep */
SHARED void move_player(Car *c, int dt)
{
    if (clear.car != c) keep_out(c);                          /* just got in: this is the first clear place */
    c->x += (c->vx / 64) * dt / (TICKS / 64);
    c->y += (c->vy / 64) * dt / (TICKS / 64);
    car_walls(c, dt);
    keep_out(c);
}
#if defined(HOST) || defined(CARS_C)                       /* CARS_C: a GBA build that uses the reference */
#define CARS_IN_C 1
#else
#define CARS_IN_C 0
#endif
#if CARS_IN_C
/* any car, one substep: the reference for cars_go in actors.s, which moves the others itself */
static void move_car(Car *c, int dt)
{
    if (is_player_car(c)) { move_player(c, dt); return; }
    if (!(c->speed | c->kx | c->ky | c->spin)) return;
    int dist = (c->speed / 64) * dt / (TICKS / 64);
    int a = c->head >> 8;
    c->x += (dist * icos(a)) >> 14;
    c->y += (dist * isin(a)) >> 14;
    c->x += (c->kx / 64) * dt / (TICKS / 64);
    c->y += (c->ky / 64) * dt / (TICKS / 64);
    int dec = 6 * dt; if (dec > TICKS) dec = TICKS;           /* knock-back dies off quickly */
    c->kx -= (c->kx >> 7) * (dec >> 7); c->ky -= (c->ky >> 7) * (dec >> 7);
    if (c->kx > -64 && c->kx < 64) c->kx = 0;
    if (c->ky > -64 && c->ky < 64) c->ky = 0;
    c->head = (c->head + c->spin / 64 * dt / (TICKS / 64)) & (Q8(4096) - 1);
    int sd = 4 * dt; if (sd > TICKS) sd = TICKS;
    c->spin -= (c->spin >> 7) * (sd >> 7);
    if (c->spin > -256 && c->spin < 256) c->spin = 0;
    /* traffic far from the player stays in its lane; skip the building test */
    if (c->ai == AI_TRAFFIC && dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) > M(80)) return;
    car_walls(c, dt);
}
#endif

/* ------------------------------------------------------------ damage and explosions */
typedef struct { int x, y; s16 t; } Boom;
#define MAX_BOOMS 6
#define BOOM_LEN (TICKS * 7 / 10)
EWRAM_BSS static Boom booms[MAX_BOOMS];
static int mission, mstate;
static int cut_on, cut_t;                     /* in-engine cutscene: letterbox + scripted camera */
static void eject_driver(Car *c, int ex, int ey, int model);
static void kill_ped(Ped *p, int vx, int vy, int by_player, int fling);
static int job_fight(void);
static void player_hurt(int dmg);
static void crime(int level);
#ifdef CRIME_LOG                                    /* tools/playthrough.c: which line called the police */
static int crime_line;
#define crime(l) (crime_line = __LINE__, crime(l))
static int hurt_line, hurt_by[8192];
#define player_hurt(d) (hurt_line = __LINE__, hurt_by[__LINE__] += (d), player_hurt(d))
#endif
static int car_set_of(int model)
{
    enum { RCP_ = ((1 << 22) + CAR_SET_FRAMES - 1) / CAR_SET_FRAMES };
    int off = model - CAR_COUPE_BLUE;
    if (off < 0) return -1;
    int k = (int)(((unsigned)off * RCP_) >> 22);
    return k < CAR_NSETS ? k : -1;
}
static int witnessed(int x, int y, int cop_range);
#include "speak.inc"
static void msg(const char *a, const char *b, int secs);

static void car_damage(Car *c, int d, int by_player)
{
    if (d <= 0 || IS_WRECK(c) || !c->active) return;
    if (c - cars == SLOT_MISSION && mstate == 1) d >>= 1;     /* a job's car is tougher */
    int before = c->dmg;
    c->dmg += d; if (c->dmg > 1000) c->dmg = 1000;
    if (before < CAR_FIRE && c->dmg >= CAR_FIRE && by_player && !is_player_car(c)) st.cars++;
    if (before < CAR_FIRE && c->dmg >= CAR_FIRE) {             /* catches fire */
        burning = 1;
        c->burn = c->dmg >= 1000 ? TICKS / 2 : 5 * TICKS;
        /* your own car always gives you time to bail out: a crash alone never kills you */
        if (is_player_car(c)) { if (c->burn < 4 * TICKS) c->burn = 4 * TICKS; msg("YOUR CAR IS ON FIRE!", "GET OUT! (R)", 3); }
        else if (c->ai == AI_TRAFFIC) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; eject_driver(c, 0, 0, 0); }
        else if (c->ai == AI_POLICE || c->ai == AI_RIVAL) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; }
        if (by_player && c->police) crime(2);
    }
}

#ifndef CAR_START
#define CAR_START CAR_COUPE_BLUE                     /* the car a new game starts with (test builds: another) */
#endif
/* The dents in your car (v3.22): where it was hit and how hard. One car at a time has them, the last one you crashed; a repair (dmg 0) takes them out. */
EWRAM_BSS static int dent_car, dent_set;                   /* 1 + the car, and its kind */
EWRAM_BSS SHARED const Car *dent_at;                       /* the car to draw with dents (scene.s) */
/* The others keep a note of where they were hit (dent_where), and get their dents back when you drive them again or are nearer to them (dents_turn) */
EWRAM_BSS static struct { u16 hurt, model; } hurts[MAX_CARS];
__attribute__((noinline, section(".romcode"))) static void hurt_keep(void)
{
    if (!dent_car) return;
    const Car *c = &cars[dent_car - 1];
    if (c->active && c->dmg && !IS_WRECK(c) && car_set_of(c->model) == dent_set) { hurts[dent_car - 1].hurt = (u16)dent_where(); hurts[dent_car - 1].model = c->model; }
}
__attribute__((noinline, section(".romcode"))) static void car_dent(const Car *c, int x, int y, int nx, int ny, int v, int wide)      /* hit at (x, y), pushed toward (nx, ny) / 1024 at v m/s */
{
    const int set = car_set_of(c->model);
    if (set < 0 || v < 5) return;
    { const SprFrame *f = &spr_frames[set * CAR_SET_FRAMES + 16]; if (f->w * f->h > 17000) return; }      /* the three biggest trucks: picture and bent picture do not fit into car_arena together */
    if (dent_car != c - cars + 1 || dent_set != set) { hurt_keep(); dent_clear(); dent_car = c - cars + 1; dent_set = set; }
    const int a = c->head >> 8, ca = icos(a), sa = isin(a), dx = x - (c->x >> 8), dy = y - (c->y >> 8), h = car_lamps[set][4];
    int deep = (v - 3) * 7; if (deep > 110) deep = 110;
    dent_hit(set, (dx * ca + dy * sa) >> 10, (dy * ca - dx * sa) >> 10, h * 7, (nx * ca + ny * sa) >> 14, (ny * ca - nx * sa) >> 14, deep, wide + v * 8, (u32)(x * 31 + y * 17 + v));
}
/* a car that was saved or parked in the garage with its damage: the dents it had, by side (owner: nothing at the back from a crash at the front) */
static int car_hurt(const Car *c) { const int i = (int)(c - cars); return !c->dmg ? 0 : dent_car == i + 1 && dent_set == car_set_of(c->model) ? dent_where() : hurts[i].model == c->model ? hurts[i].hurt : 0; }
__attribute__((noinline, section(".romcode"))) static void car_dents_again(Car *c, int hurt)
{
    hurt_keep(); dent_clear(); dent_car = 0;
    int hl, hw; dims_of(c->model, &hl, &hw);
    const int a = c->head >> 8, ca = icos(a), sa = isin(a);
    for (int k = 0; k < 4; k++) {                           /* rear, front, left, right */
        const int hard = hurt >> k * 2 & 3; if (!hard) continue;
        const int f = k == 0 ? -hl : k == 1 ? hl : 0, l = k == 0 ? (hurt >> 8 & 3) == 2 ? -hw / 2 : hw / 2 : k == 1 ? hurt & 1024 ? -hw / 2 : hw / 2 : k == 2 ? hw : -hw, nf = k == 0 ? 1024 : k == 1 ? -1024 : 0, nl = k < 2 ? 0 : k == 2 ? -1024 : 1024;
        car_dent(c, (c->x >> 8) + ((f * ca - l * sa) >> 14), (c->y >> 8) + ((f * sa + l * ca) >> 14), (nf * ca - nl * sa) >> 14, (nf * sa + nl * ca) >> 14, hard == 1 ? 6 : hard == 2 ? 10 : 15, 240);
        dent_bend(99);
    }
    if (dent_car) { dent_lamps_out(hurt >> 8 & 3); loose_set(dent_set, hurt); }
}
/* where you can stand beside a car: at the left door, the right one, behind it or in front of it (v3.2.2: with a wall
   at both doors you could not get out of a burning car, and dying in one put you inside the wall). 0: nowhere, so on the car's own spot */
static int step_out(const Car *c, int *ox, int *oy)
{
    int a = c->head >> 8, ca = icos(a), sa = isin(a), hl, hw; dims_of(c->model, &hl, &hw);
    /* by the driver's door (owner), close to the car if there is a wall; only when that side is shut off past an end, and last of all on the right */
    for (int k = 0; k < 5; k++) {
        int l = k == 0 ? M(2) : k == 1 ? hw + M(0.42) : k == 4 ? -M(2) : 0, f = k == 2 ? -hl - M(0.6) : k == 3 ? hl + M(0.6) : 0;
        int x = (c->x >> 8) + ((ca * f - sa * l) >> 14), y = (c->y >> 8) + ((sa * f + ca * l) >> 14);
        if (!world_point_blocked(x, y, M(0.4))) { *ox = x; *oy = y; return 1; }
    }
    *ox = c->x >> 8; *oy = c->y >> 8;
    return 0;
}

static void panic(int x, int y, int range);
static void explode_at(int x, int y, Car *src)
{
    for (int i = 0; i < MAX_BOOMS; i++) if (booms[i].t <= 0 || booms[i].t >= BOOM_LEN) { booms[i].x = x; booms[i].y = y; booms[i].t = 1; break; }
    int d = dist_approx(x - plx(), y - ply());
    { int v = d < M(40) ? 64 : d < M(90) ? 40 : d < M(160) ? 20 : 8;     /* far-off blasts are quieter */
      g_snd.shot = 5; g_snd.shot_vol = v; g_snd.crash = v; }
    panic(x, y, M(40));
    if (d < M(28)) { g_hud.hurt_t = TICKS / 4; if (pl.in_car < 0) jolt(d < M(14) ? M(0.3) : 2); }
    for (int i = 0; i < ncars; i++) {                          /* blast: nearby cars catch it too */
        Car *c = &cars[i];
        if (!c->active || c == src || IS_WRECK(c)) continue;
        int dd = dist_approx((c->x >> 8) - x, (c->y >> 8) - y);
        if (dd < M(9)) {
            car_damage(c, 700 - dd * 700 / M(9), 0);
            int dx = (c->x >> 8) - x, dy = (c->y >> 8) - y;
            car_add_vel(c, dx * 40, dy * 40);
            tip_blast(c, x, y, dd, 0);
        }
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *p = &peds[i];
        if (!p->active || p->down) continue;
        int dx = (p->x >> 8) - x, dy = (p->y >> 8) - y;
        if (dist_approx(dx, dy) < M(7)) kill_ped(p, dx * 48, dy * 48, 0, 4);
    }
    if (pl.in_car < 0 && d < M(7)) player_hurt(90 - d * 90 / M(7));
}

__attribute__((noinline)) static void car_explode(Car *c)
{
    int was_player = is_player_car(c);
    tip_blast(c, 0, 0, 0, 1);
    c->mods = WRECK_PAINT; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->police = 0; c->speed = 0; c->burn = 20 * TICKS;
    c->vx = c->vx / 3; c->vy = c->vy / 3; c->kx = c->ky = 0;
    explode_at(c->x >> 8, c->y >> 8, c);
    if (was_player) {                         /* still inside when it blows: that's fatal */
        int a = c->head >> 8;
        pl.in_car = -1;
        int ex, ey; step_out(c, &ex, &ey); pl.x = Q8(ex); pl.y = Q8(ey); pl.head = c->head;
        player_hurt(1000);
    }
}

/* fires and wrecks: `burning` is set wherever a car may have caught fire, so that the 60 slots need no look every frame (v3.6) */
__attribute__((always_inline)) static inline void update_damage(int dt)
{
    if (burning) {
        burning = 0;
        for (Car *c = cars, *e = cars + ncars; c < e; c++) {
            if (!c->active) continue;
            if (IS_WRECK(c)) { if (c->burn > 0) { c->burn -= dt; burning = 1; } continue; }
            if (c->dmg >= CAR_FIRE) { burning = 1; c->burn -= dt; if (c->burn <= 0) car_explode(c); }
        }
    }
#ifdef HOST
    else for (int i = 0; i < ncars; i++) assert(!cars[i].active || (IS_WRECK(&cars[i]) ? cars[i].burn <= 0 : cars[i].dmg < CAR_FIRE));
#endif
    for (int i = 0; i < MAX_BOOMS; i++) if (booms[i].t > 0 && booms[i].t < BOOM_LEN) booms[i].t += dt;
}

/* separating-axis test between two oriented boxes; resolves overlap and exchanges impulse */
__attribute__((noinline)) SHARED void collide_pair(Car *A, Car *B, u32 delta)
{
    int ahl, ahw, bhl, bhw;
    dims_of(A->model, &ahl, &ahw); dims_of(B->model, &bhl, &bhw);
    int ax = A->x >> 8, ay = A->y >> 8, bx = B->x >> 8, by = B->y >> 8;
    int dx = bx - ax, dy = by - ay;
    int reach = ahl + bhl + M(0.5);
    /* Test the original substep positions, then the live ones below.
       Earlier contacts may already have moved either car. */
    if ((unsigned)((int)(delta & 255) - 128 + reach) > 2u * reach ||
        (unsigned)((int)(delta >> 16) - 128 + reach) > 2u * reach) return;
    if (dx > reach || dx < -reach || dy > reach || dy < -reach) return;
    int aa = A->head >> 8, ba = B->head >> 8;
    int axes[4][2] = { { icos(aa), isin(aa) }, { isin(aa), -icos(aa) }, { icos(ba), isin(ba) }, { isin(ba), -icos(ba) } };
    int best = 0x7fffffff, bnx = 0, bny = 0;
    for (int k = 0; k < 4; k++) {
        int kx = axes[k][0], ky = axes[k][1];
        int ra = (ahl * iabs((axes[0][0] * kx + axes[0][1] * ky) >> 14) + ahw * iabs((axes[1][0] * kx + axes[1][1] * ky) >> 14)) >> 14;
        int rb = (bhl * iabs((axes[2][0] * kx + axes[2][1] * ky) >> 14) + bhw * iabs((axes[3][0] * kx + axes[3][1] * ky) >> 14)) >> 14;
        int d = (dx * kx + dy * ky) >> 14;
        int ov = ra + rb - iabs(d);
        if (ov <= 0) return;                                       /* separating axis found */
        if (ov < best) { best = ov; bnx = d < 0 ? -kx : kx; bny = d < 0 ? -ky : ky; }
    }
    /* contact point: A's corner furthest toward B and B's corner furthest toward A */
    int cax = ax, cay = ay, cbx = bx, cby = by, pa = -0x7fffffff, pb = 0x7fffffff;
    for (int q = 0; q < 4; q++) {
        int sf = (q & 1) ? 1 : -1, sr = (q & 2) ? 1 : -1;
        int px = ax + ((sf * ahl * axes[0][0] + sr * ahw * axes[1][0]) >> 14);
        int py = ay + ((sf * ahl * axes[0][1] + sr * ahw * axes[1][1]) >> 14);
        int pr = ((px - ax) * bnx + (py - ay) * bny) >> 14;
        if (pr > pa) { pa = pr; cax = px; cay = py; }
        px = bx + ((sf * bhl * axes[2][0] + sr * bhw * axes[3][0]) >> 14);
        py = by + ((sf * bhl * axes[2][1] + sr * bhw * axes[3][1]) >> 14);
        pr = ((px - ax) * bnx + (py - ay) * bny) >> 14;
        if (pr < pb) { pb = pr; cbx = px; cby = py; }
    }
    int cx = (cax + cbx) >> 1, cy = (cay + cby) >> 1;
    /* push apart (half each) */
    int half = (best >> 1) + 1;
    int nx10 = bnx >> 4, ny10 = bny >> 4;
    A->x -= Q8((nx10 * half) >> 10); A->y -= Q8((ny10 * half) >> 10);
    B->x += Q8((nx10 * half) >> 10); B->y += Q8((ny10 * half) >> 10);
    /* impulse along the normal (equal masses, restitution 0.25) */
    int avx, avy, bvx, bvy;
    car_vel(A, &avx, &avy); car_vel(B, &bvx, &bvy);
    int vn = (((bvx - avx) >> 4) * bnx + ((bvy - avy) >> 4) * bny) >> 10;
    const int ma = handling_of(A->model)->mass, mb = handling_of(B->model)->mass;
    if (shove) {                                                  /* v3.2: foot down against a car that stands in your way: you push it along */
        int pa = is_player_car(A), sg = pa ? 1 : -1;
        if (pa || is_player_car(B)) {
            Car *p = pa ? A : B, *o = pa ? B : A;
            int ph = p->head >> 8, along = ((icos(ph) >> 4) * bnx + (isin(ph) >> 4) * bny >> 10) * sg * shove;      /* Q14: is it in front of the bumper? */
            if (along > 8000) {
                int want = Q8(M(2.6)) * (pa ? ma : mb) / (pa ? mb : ma); if (want > Q8(M(3.5))) want = Q8(M(3.5));
                int ovn = (((pa ? bvx : avx) >> 4) * bnx + ((pa ? bvy : avy) >> 4) * bny >> 10) * sg;
                if (ovn < want) { int add = (want - ovn) * sg; o->kx += (add >> 2) * nx10 >> 8; o->ky += (add >> 2) * ny10 >> 8; o->brk |= CAR_AWAKE; }
            }
        }
    }
    if (vn >= 0) return;
    /* heavier cars take less of the knock: each side gets 2 * other / (sum) of the equal-mass share */
    const int wa = 512 * mb / (ma + mb), wb = 512 - wa;           /* 256 = equal masses */
    int j = (-vn * 5 / 4) >> 1, ja = (j >> 8) * wa, jb = (j >> 8) * wb;
    car_add_vel(A, -((ja >> 2) * nx10 >> 8), -((ja >> 2) * ny10 >> 8));
    car_add_vel(B, (jb >> 2) * nx10 >> 8, (jb >> 2) * ny10 >> 8);
    if (ja > Q8(M(4))) tip_hit(A, -nx10, -ny10, ja);
    if (jb > Q8(M(4))) tip_hit(B, nx10, ny10, jb);
    add_spin(A, cx - ax, cy - ay, -nx10, -ny10, ja);
    add_spin(B, cx - bx, cy - by, nx10, ny10, jb);
    int pa_ = is_player_car(A), pb_ = is_player_car(B);
    { int v = -vn / 4096; if (v > 4) { car_damage(A, (v - 4) * 6 * wa >> 8, pa_ || pb_); car_damage(B, (v - 4) * 6 * wb >> 8, pa_ || pb_); } }
    if (pa_ || pb_) {
        int v = -vn / 4096; if (v > impact) impact = v;
        if (pa_) car_dent(A, cx, cy, -nx10, -ny10, v * wa >> 8, 240); else car_dent(B, cx, cy, nx10, ny10, v * wb >> 8, 240);
        Car *o = pa_ ? B : A;
        if (v > 3 && o->ai == AI_TRAFFIC && !o->police) speak(VOICE_RAGE, (int)(o - cars) & 1, o->x >> 8, o->y >> 8, SAY_NORMAL);
        if (o->police && wanted == 0 && -vn / 4096 > 9) { wanted = 1; wanted_cool = 0; heat = 5; }   /* a real ram, not a scrape */
        Car *p = pa_ ? A : B;
        int a2 = p->head >> 8;
        p->speed = ((p->vx >> 4) * icos(a2) + (p->vy >> 4) * isin(a2)) >> 10;
    }
}

_Static_assert(__builtin_offsetof(Car, x) == 0 && __builtin_offsetof(Car, y) == 4 && __builtin_offsetof(Car, speed) == 8 &&
               __builtin_offsetof(Car, spin) == 20 && __builtin_offsetof(Car, head) == 24 && __builtin_offsetof(Car, active) == 28 &&
               __builtin_offsetof(Car, was) == 32 && __builtin_offsetof(Car, model) == 36 && __builtin_offsetof(Car, vx) == 40 &&
               __builtin_offsetof(Car, tx) == 48 && __builtin_offsetof(Car, flee) == 56 && __builtin_offsetof(Car, wait) == 60 &&
               sizeof(Car) == 80 && MAX_CARS == 60 && CAR_COUPE_BLUE == 0, "actors.s");
_Static_assert(__builtin_offsetof(Car, ty) == 52 && __builtin_offsetof(Car, pstop) == 58 && __builtin_offsetof(Ped, run) == 34 && MAX_PEDS == 66 &&
               S_FLEE == 1 && S_IDLE == 3 && SLOT_MISSION == 57 && M(1.5) == 24 && M(1.6) == 25 && M(2.5) == 40 && M(2.8) == 44, "car_traffic");
#if CARS_IN_C
/* All pairs of near cars, by where they stood when the substep began. On the GBA: car_contacts in actors.s, which calls
   collide_pair only for cars that really touch */
static void car_car_collisions(void)
{
    /* Even two of the longest vehicles fit within 127 units of
       combined reach. Bias both deltas so one mask tests both axes. */
    static u32 pos[MAX_CARS];
    for (int a = 0; a < n_near; a++) {
        const Car *c = &cars[near_cars[a]];
        pos[a] = (u32)(c->x >> 8) + ((u32)(c->y >> 8) << 16);
    }
    for (int a = 0; a < n_near; a++) {
        u32 origin = pos[a] - 0x00800080u;
        for (int b = a + 1; b < n_near; b++) {
            u32 delta = pos[b] - origin;
            if (delta & 0xff00ff00u) continue;
            collide_pair(&cars[near_cars[a]], &cars[near_cars[b]], delta);
        }
    }
}
#endif

/* is point (x,y) inside car c grown by 'pad'? returns push-out direction + car speed */
FAST_CODE(2) static int point_vs_car(const Car *c, int x, int y, int pad, int *ox, int *oy)
{
    int hl, hw; dims_of(c->model, &hl, &hw);
    hl += pad; hw += pad;
    int a = c->head >> 8, ca = icos(a), sa = isin(a);
    int dx = x - (c->x >> 8), dy = y - (c->y >> 8);
    if (iabs(dx) > hl + hw || iabs(dy) > hl + hw) return 0;
    int lf = (dx * ca + dy * sa) >> 14, lr = (dx * sa - dy * ca) >> 14;
    int pf = hl - iabs(lf), pr = hw - iabs(lr);
    if (pf <= 0 || pr <= 0) return 0;
    /* straight out of the nearest side; push_x/y in Q8 */
    if (pf < pr) { int d = lf < 0 ? -pf : pf; push_x = (d * ca) >> 6; push_y = (d * sa) >> 6; }
    else { int d = lr < 0 ? -pr : pr; push_x = (d * sa) >> 6; push_y = -(d * ca) >> 6; }
    *ox = x + ((push_x + 128) >> 8); *oy = y + ((push_y + 128) >> 8);
    return 1;
}

/* ------------------------------------------------------------ effects */
/* Blood (v3.6, tools/blood.py): a burst at the hit, drops that fly on the way the car or the bullet went, and stains
   that stay on the ground. The stains are a ring: a new one takes the oldest one's place. */
enum { BLOOD_CUT, BLOOD_SHOT, BLOOD_CRASH };
#define MAX_STAINS 14
#define BURST_LIFE 62                               /* 1/256 s */
#define BURST_SMALL 200                             /* Drop.life of a cut's burst: its first picture for 18/256 s */
EWRAM_BSS static struct { u16 x, y; u8 kind; } stains[MAX_STAINS];   /* 1 a spot, 2 a patch, 3 splatter, 0 none; bit 7: mirrored */
EWRAM_BSS static u8 stain_next;
static __attribute__((noinline)) void stain(int x, int y, int kind)
{
    if (world_point_blocked(x, y, 0) || ground_mat(x, y) == TM_WATER) return;
    if (++stain_next >= MAX_STAINS) stain_next = 0;
    stains[stain_next].x = (u16)x; stains[stain_next].y = (u16)y; stains[stain_next].kind = (u8)(kind | (rnd() & 128));
}
static Drop *new_drop(void)
{
    for (int i = 0; i < MAX_DROPS; i++) if (drops[i].life <= 0) {
        if (drop_limit <= i) drop_limit = i + 1;
        return &drops[i];
    }
    return 0;
}
static __attribute__((noinline)) void spray_blood(int x, int y, int vx, int vy, int how)
{
    static const struct { u8 drops, slow, fast, side, up; } kind[3] = { {4, 1, 4, 3, 2}, {8, 2, 6, 3, 3}, {12, 3, 11, 5, 4} };   /* m/s */
    const int a = vx | vy ? iatan2(vy, vx) : (int)(rnd() & 4095), c = icos(a), s = isin(a);
    const int look = cam_ang >> 8, step = M(kind[how].fast - kind[how].slow);
    Drop *d = new_drop();
    if (d) {                                        /* the burst: a little in front of the body, going along with the hit */
        const int v = how == BLOOD_CRASH ? M(5) : M(1.5);
        d->x = Q8(x - ((icos(look) * M(0.4)) >> 14)); d->y = Q8(y - ((isin(look) * M(0.4)) >> 14)); d->h = Q8(M(1.1));
        d->vx = (c * v) >> 6; d->vy = (s * v) >> 6; d->vh = Q8(M(0.8));
        d->life = how == BLOOD_CUT ? BURST_SMALL : 2;
    }
    for (int k = 0; k < kind[how].drops && (d = new_drop()); k++) {
        const int v = M(kind[how].slow) + (int)(rnd() % (u32)step), w = (int)(rnd() % (u32)M(2 * kind[how].side)) - M(kind[how].side);
        d->x = Q8(x); d->y = Q8(y); d->h = Q8(M(0.7)) + (int)(rnd() % (u32)Q8(M(0.6)));
        d->vx = (c * v - s * w) >> 6; d->vy = (s * v + c * w) >> 6;
        d->vh = Q8(M(1)) + (int)(rnd() % (u32)Q8(M(kind[how].up)));
        d->life = 1;
    }
    const int back = how == BLOOD_CUT ? M(0.4) : M(0.9);
    stain(x + ((c * back) >> 14), y + ((s * back) >> 14), how == BLOOD_CUT ? 1 : 3);
}

static void update_drops(int dt)
{
    for (int i = 0; i < drop_limit; i++) {
        Drop *d = &drops[i];
        if (d->life <= 0) continue;
        d->x += (d->vx / 64) * dt / (TICKS / 64);
        d->y += (d->vy / 64) * dt / (TICKS / 64);
        d->h += (d->vh / 64) * dt / (TICKS / 64);
        d->vh -= Q8(M(9.8)) / 64 * dt / (TICKS / 64);
        if (d->life >= 2) { const int end = d->life < BURST_SMALL ? 2 + BURST_LIFE : BURST_SMALL + 18; d->life += dt >> 6; if (d->life >= end) d->life = 0; }
        else if (d->h <= 0) d->life = 0;
    }
    while (drop_limit && !drops[drop_limit - 1].life) drop_limit--;
    {   /* stains left behind go, one looked at a frame */
        EWRAM_BSS static u8 k;
        if (++k >= MAX_STAINS) k = 0;
        if (stains[k].kind && dist_approx(stains[k].x - plx(), stains[k].y - ply()) > M(150)) stains[k].kind = 0;
    }
    for (int i = 0; i < MAX_FLASH; i++) if (flashes[i].t > 0) flashes[i].t -= dt >> 6;
}

/* v3.16.1: a muzzle flash belongs to whoever shot; flash_at_gun puts it at the barrel as drawn */
static void muzzle(int who, int gun)
{
    for (int i = 0; i < MAX_FLASH; i++) if (flashes[i].t <= 0) {
        flashes[i].who = (s8)who; flashes[i].gun = (s8)gun; flashes[i].t = 24;
        flashes[i].x = who == 1 ? plx() : peds[who - 2].x >> 8; flashes[i].y = who == 1 ? ply() : peds[who - 2].y >> 8;
        return;
    }
}

/* ------------------------------------------------------------ wanted */
static int cop_nearby(int range)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *p = &peds[i];
        if (!p->active || p->down || p->type != P_COP) continue;
        if (dist_approx((p->x >> 8) - plx(), (p->y >> 8) - ply()) < range) return 1;
    }
    for (int i = 0; i < NPOLICE; i++) {
        Car *c = &cars[SLOT_POLICE0 + i];
        if (c->active && c->police && c->crew && dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) < range) return 1;
    }
    return 0;
}

/* v2.27: is a cop on you? Close by, or within 45 m with no building in the way: turning a corner shakes them off */
static int wall_between(int ax, int ay, int bx, int by);
static __attribute__((noinline)) int cop_sees_you(void)
{
    int px = plx(), py = ply();
    for (int i = 0; i < MAX_PEDS + NPOLICE; i++) {
        int x, y;
        if (i < MAX_PEDS) {
            const Ped *p = &peds[i];
            if (!p->active || p->down || p->type != P_COP) continue;
            x = p->x >> 8; y = p->y >> 8;
        } else {
            const Car *c = &cars[SLOT_POLICE0 + i - MAX_PEDS];
            if (!c->active || !c->police || !c->crew) continue;
            x = c->x >> 8; y = c->y >> 8;
        }
        int d = dist_approx(x - px, y - py);
        if (d < M(12) || (d < M(wanted < 2 ? 35 : 45) && !wall_between(x, y, px, py))) return 1;
    }
    return 0;
}

/* did anyone who matters see it? a cop close by always does; otherwise a passer-by near the spot
   calls it in one time in four */
static int witnessed(int x, int y, int cop_range)
{
    if (cop_nearby(cop_range)) return 1;
    for (int i = 0; i < PED_CIV_END; i++) {
        Ped *p = &peds[i];
        if (!p->active || p->down || p->type != P_CIV) continue;
        if (dist_approx((p->x >> 8) - x, (p->y >> 8) - y) < M(18)) return (rnd() % 6) == 0;
    }
    return 0;
}
static const u8 heat_star[6] = { 0, 1, 14, 32, 55, 85 };    /* heat needed for each star */
static void (crime)(int level)
{
    /* one incident counts once: a crash or a burst of fire inside 1.5 s does not keep adding */
    if (frame_no - last_crime_frame < 30 && level <= wanted) return;
    last_crime_frame = frame_no;
    heat += level <= 1 ? 5 : level == 2 ? 10 : 16;
    if (heat > 120) heat = 120;
    int nw = 0;
    while (nw < 5 && heat >= heat_star[nw + 1]) nw++;
    int floor_ = level >= 2 ? 2 : 1;                         /* attacking police: two stars at once */
    if (nw < floor_) nw = floor_;
    if (nw > wanted) { wanted = nw; wanted_cool = lost_t = 0; }
}

/* ------------------------------------------------------------ pedestrians */
static void ped_corner(const Ped *p, int k, int *x, int *y)
{
    int ox = p->bx * 1024, oy = p->by * 1024;
    int a = M(13.5), b = M(62.5);
    switch (k & 3) {
    case 0: *x = ox + a; *y = oy + a; break;
    case 1: *x = ox + b; *y = oy + a; break;
    case 2: *x = ox + b; *y = oy + b; break;
    default:*x = ox + a; *y = oy + b; break;
    }
}

#define NCIV_MODELS 8
static const u16 civ_models[NCIV_MODELS] = { PED_GREY, PED_WOMAN_A, PED_RED, PED_NAVY, PED_WOMAN_B, PED_SUIT, PED_GREEN, PED_WHITE };

#ifdef NEWMAP
/* new map: people walk the middle of the sidewalk of a road edge, on the right (or left) of the way they go,
   and pick another street at each junction (never a highway: no sidewalks there) */
#define PED_SIDE(e) ((e)->w8 * 2 + M(1.5))                /* the sidewalk's middle, from the road centre */
static void ped_nav_target(const Ped *p, int *tx, int *ty)   /* once per walking target (ped_arm): ROM */
{
    const NmEdge *e = &nm_nedges[p->ne];
    const NmPt *P = nm_npts + e->p0;
    int k = p->nk, kp = p->nd ? k + 1 : k - 1;
    int dx, dy;
    if (kp >= 0 && kp < e->n) { dx = P[k].x - P[kp].x; dy = P[k].y - P[kp].y; }
    else { int kn = p->nd ? k - 1 : k + 1; dx = P[kn].x - P[k].x; dy = P[kn].y - P[k].y; }
    int L = dist_approx(dx, dy); if (L < 1) L = 1;
    int off = p->sr ? -PED_SIDE(e) : PED_SIDE(e), back = 0;
    int end = k == (p->nd ? 0 : e->n - 1), start = k == (p->nd ? e->n - 1 : 0);
    if (end || start) {                                   /* a junction: the sidewalk corner, clear of the crossing street */
        const NmNode *nd = &nm_nnodes[k == 0 ? e->a : e->b];
        for (int i = 0; i < nd->n; i++) { const NmEdge *f = &nm_nedges[nm_nlinks[nd->e0 + i] >> 1]; if (f != e && PED_SIDE(f) > back) back = PED_SIDE(f); }
        if (back > L - M(1)) back = L - M(1);
        if (back < 0) back = 0;
        if (start) back = -back;                          /* the corner past the junction, on the new street */
    }
    int nx = -dy * 16384 / L, ny = dx * 16384 / L;        /* unit normal (Q14) of the piece walked in on */
    if (!end && !start) {                                 /* a bend inside the street: the sidewalk corner lies on the bisector,
                                                             so on the inside of a sharp bend it stays off the next stretch of road */
        int kn = p->nd ? k - 1 : k + 1, ex = P[kn].x - P[k].x, ey = P[kn].y - P[k].y, L2 = dist_approx(ex, ey);
        if (L2 > 0) {
            int mx = nx - ey * 16384 / L2, my = ny + ex * 16384 / L2;              /* n1 + n2 */
            int c = 16384 + ((dx * 16384 / L) * ex + (dy * 16384 / L) * ey) / L2;  /* 1 + u1.u2 (Q14) */
            if (c < 8192) c = 8192;                       /* at most twice the offset on the outside of a hairpin */
            nx = mx * 16384 / c; ny = my * 16384 / c;
        }
    }
    *tx = P[k].x + (nx * off >> 14) - dx * back / L; *ty = P[k].y + (ny * off >> 14) - dy * back / L;
}
static void ped_arm(Ped *p)                       /* time allowed to reach the target: twice the walk, plus 3 s */
{
    int tx, ty; ped_nav_target(p, &tx, &ty);
    p->wtx = (u16)clampi(tx, 0, NM_UNITS - 1); p->wty = (u16)clampi(ty, 0, NM_UNITS - 1); p->wok = 1;
    int d = dist_approx(tx - (p->x >> 8), ty - (p->y >> 8)), v = p->speed >> 8; if (v < M(0.8)) v = M(0.8);
    int t = d * 512 / v + 3 * 256;
    p->timer = (s16)(t > 32000 ? 32000 : t);
    p->reach = (u8)(p->nk == 0 || p->nk == nm_nedges[p->ne].n - 1 ? M(2) + ((p - peds) & 3) * 12 : M(1));   /* corners: near enough (rails and building corners), and not all on one spot */
}
static void ped_nav_step(Ped *p);
/* v3.2.2: people cross a street in turns. Near a bridge a dozen of them walked across its mouth in an endless file, traffic
   stood for them for good and you could not get through without running somebody over. Each junction lets people start across
   for the first 5 s of every 32; the others wait at the kerb (S_IDLE with wok 2). They never run from cars. */
__attribute__((noinline)) static int may_cross(const Ped *p)
{
    const NmEdge *e = &nm_nedges[p->ne];
    return (((frame_time / TICKS) + (p->nk == 0 ? e->a : e->b) * 11) & 31) < 5;
}
__attribute__((noinline)) static void ped_nav_advance(Ped *p)      /* ROM: update_peds is in the other VRAM bank from nm_surface */
{
    ped_nav_step(p); ped_arm(p);
    if (p->nk != (p->nd ? nm_nedges[p->ne].n - 1 : 0)) return;         /* only to the far corner of a junction */
    int x = p->x >> 8, y = p->y >> 8;
    if (dist_approx(p->wtx - x, p->wty - y) < M(6) || nm_surface((x + p->wtx) >> 1, (y + p->wty) >> 1) >= NM_LOT) return;   /* no road between */
    if (!may_cross(p)) { p->state = S_IDLE; p->wok = 2; }
}
static void ped_nav_step(Ped *p)
{
    const NmEdge *e = &nm_nedges[p->ne];
    if (!p->nd && p->nk + 1 < e->n) { p->nk++; return; }
    if (p->nd && p->nk > 0) { p->nk--; return; }
    const NmNode *nd = &nm_nnodes[p->nd ? e->a : e->b];
    const NmPt *P = nm_npts + e->p0;
    int i1 = p->nd ? 0 : e->n - 1, i0 = p->nd ? 1 : e->n - 2;
    const int h = iatan2(P[i1].y - P[i0].y, P[i1].x - P[i0].x);   /* the way it arrives */
    int opt[12], n = 0, best = -1, bt = -99999;
    for (int i = 0; i < nd->n && n < 12; i++) {
        int v = nm_nlinks[nd->e0 + i], ed = v >> 1;
        if (ed == p->ne) continue;
        const NmEdge *f = &nm_nedges[ed];
        if (f->cls == NM_C_HIGHWAY || (f->a == f->b && f->len < 30)) continue;
        int t = angdiff(nav_leave_ang(ed, v & 1), h);    /* > 0: a right turn (y down) */
        if (p->sr) t = -t;                                /* walking on the left: left turns keep to the block */
        if (t < 1700 && t > bt) { bt = t; best = v; }
        opt[n++] = v;
    }
    int v;
    if (n == 0) { v = p->ne * 2 + (p->nd ? 0 : 1); p->sr ^= 1; }   /* a dead end: back the other way, same side of the street */
    else if (best >= 0 && bt > 300 && rnd() % 4) v = best;          /* mostly round the block, on the same sidewalk */
    else v = opt[rnd() % n];                                        /* now and then across the street */
    p->ne = (u16)(v >> 1); p->nd = (u8)(v & 1);
    const NmEdge *f = &nm_nedges[p->ne];
    p->nk = (u16)(p->nd ? f->n - 1 : 0);                  /* first the corner where the new street starts */
    /* a short link between two junctions that nearly touch is part of one junction: walk straight on to the next street */
    static u8 depth;
    if (f->n == 2 && f->len < 25 && n > 0 && depth < 2) { depth++; p->nk = (u16)(p->nd ? 0 : 1); ped_nav_step(p); depth--; }
}
/* on to the sidewalk of the nearest street (after fleeing, or a ped placed by other code) */
static int ped_nav_rejoin(Ped *p)
{
    int x = p->x >> 8, y = p->y >> 8, si = nav_nearest_seg(x, y, 1);
    if (si < 0) return 0;
    const NmSeg *sg = &nm_segs[si];
    const NmSegRef *r = &nm_segref[si];
    int nd = rnd() & 1;
    int dx = x - sg->mx, dy = y - sg->my, t = (dx * sg->tx + dy * sg->ty) >> 14, lat = (-dx * sg->ty + dy * sg->tx) >> 14;
    p->ne = r->e; p->nd = (u8)nd; p->sr = (u8)(nd ? lat > 0 : lat < 0);
    int k = r->k;
    if (nd) k--;
    if (!nd && t > 0 && k + 1 < nm_nedges[r->e].n) k++;
    if (nd && t < 0 && k > 0) k--;
    if (k < 0) k = 0;
    p->nk = (u16)k; ped_arm(p);
    return 1;
}
#endif
/* drop a pedestrian onto a sidewalk near the player but out of sight-range */

static u8 ped_holes;
static void place_ped_near(Ped *p, int min_d)
{
#ifdef NEWMAP
    p->active = 0;
    for (int tries = 0; tries < 12; tries++) {
        int a = rnd() & 4095, r = rndr(min_d, M(90));
        int x = plx() + ((icos(a) * r) >> 14), y = ply() + ((isin(a) * r) >> 14);
        if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) continue;
        const NmChunk *ch = &nm_crec[nm_ctab[(y >> 10) * NM_NC + (x >> 10)]];
        if (!ch->n) continue;
        int si = nm_refs[ch->list + rnd() % ch->n];
        const NmSeg *sg = &nm_segs[si];
        const NmSegRef *rf = &nm_segref[si];
        if (sg->cls == NM_C_HIGHWAY || rf->e == 0xFFFF) continue;
        /* on the sidewalk of the segment's street, between two of its points, worked out from the street itself
           (the way the ped will walk it) */
        const NmEdge *e = &nm_nedges[rf->e];
        if (e->len < 25) continue;
        const NmPt *P = nm_npts + e->p0;
        int j = rf->k - 1; if (j < 0) j = 0; if (j > e->n - 2) j = e->n - 2;
        int nd = rnd() & 1, sr = rnd() & 1, t = rndr(0, 255);
        int dx = P[j + 1].x - P[j].x, dy = P[j + 1].y - P[j].y;
        if (nd) { dx = -dx; dy = -dy; }
        int L = dist_approx(dx, dy); if (L < M(2)) continue;
        int off = sr ? -PED_SIDE(e) : PED_SIDE(e);
        x = P[j].x + (((P[j + 1].x - P[j].x) * t) >> 8) - dy * off / L; y = P[j].y + (((P[j + 1].y - P[j].y) * t) >> 8) + dx * off / L;
        if (dist_approx(x - plx(), y - ply()) <= min_d || world_point_blocked(x, y, M(0.5))) continue;
        {   /* not in a junction: 10 m clear of both ends of the street */
            const NmNode *na = &nm_nnodes[e->a], *nb = &nm_nnodes[e->b];
            if (dist_approx(x - na->x, y - na->y) < M(10) || dist_approx(x - nb->x, y - nb->y) < M(10)) continue;
        }
        p->x = Q8(x); p->y = Q8(y); p->head = Q8(iatan2(dy, dx));
        p->ne = rf->e; p->nd = (u8)nd; p->sr = (u8)sr;
        p->nk = (u16)(nd ? j : j + 1); ped_arm(p);
#ifdef HOST
        if (getenv("PEDDBG2")) printf("place %d,%d edge %d j %d t %d nd %d sr %d P %d,%d -> %d,%d off %d L %d\n", x / 16, y / 16, rf->e, j, t, nd, sr, P[j].x / 16, P[j].y / 16, P[j + 1].x / 16, P[j + 1].y / 16, off, L);
#endif
        p->down = 0; p->pool = 0; p->state = S_WALK; p->hp = 100; p->run = 0; p->aim = 0; p->active = 1; p->rag = 0; p->crim = 0; p->tgt = -1;
        return;
    }
    ped_holes = 1;
    return;
#endif
    int pbx = plx() >> 10, pby = ply() >> 10;
    for (int tries = 0; tries < 10; tries++) {
        p->bx = (u8)clampi(pbx + rndr(-2, 2), 0, NB - 1); p->by = (u8)clampi(pby + rndr(-2, 2), 0, NB - 1);
        p->corner = rnd() & 3; p->cw = rnd() & 1;
        int x0, y0, x1, y1;
        ped_corner(p, p->corner, &x0, &y0);
        ped_corner(p, p->corner + (p->cw ? 1 : 3), &x1, &y1);
        int t = rndr(0, 255);
        p->x = Q8(x0 + (x1 - x0) * t / 256); p->y = Q8(y0 + (y1 - y0) * t / 256);
        p->corner = (p->corner + (p->cw ? 1 : 3)) & 3;
        p->head = Q8(iatan2(y1 - y0, x1 - x0));
        if (dist_approx((p->x >> 8) - plx(), (p->y >> 8) - ply()) > min_d) break;
    }
    p->down = 0; p->pool = 0; p->state = S_WALK; p->hp = 100; p->run = 0; p->aim = 0; p->active = 1; p->rag = 0; p->crim = 0; p->tgt = -1;
}

/* the body-hit thud, by distance from the player: full up close, fading out by 45 m, silent beyond */
#ifdef HOST
int dbg_npc_kills;
#endif
static void hit_sound(int x, int y)
{
    int d = dist_approx(x - plx(), y - ply());
    if (d >= M(45)) return;
    int v = 64 - d * 56 / M(45);
    if (v > g_snd.hit) g_snd.hit = v;
}
/* somebody is struck: the thud, and what they say to it */
static __attribute__((noinline)) void ouch(const Ped *p)
{
    const int x = p->x >> 8, y = p->y >> 8;
    hit_sound(x, y);
    if (p->type == P_CIV) speak(pl.in_car < 0 && pl.weapon ? VOICE_CRY : VOICE_HURT, is_woman(p->model), x, y, SAY_NORMAL);     /* shot: a cry; punched or nudged: they say so */
}
static void kill_ped(Ped *p, int vx, int vy, int by_player, int fling_m)
{
    if (p == &peds[PED_ACTOR]) return;           /* the one you were just talking to: A turns the pages, so it must not hurt */
#ifdef HOST
    if (getenv("KILLDBG")) printf("KILLPED %d by_player %d v %d,%d frame %d incar %d\n", (int)(p - peds), by_player, vx >> 8, vy >> 8, frame_no, pl.in_car);
#endif
    spray_blood(p->x >> 8, p->y >> 8, vx, vy, fling_m > 0 ? BLOOD_CRASH : BLOOD_SHOT);
    g_snd.sfx |= SFX_YELP;
    {   /* ragdoll: launched with the car's speed (or knocked back by a shot), tumbling */
        int sp = dist_approx(vx, vy); if (sp < 1) sp = 1;
        int hs, up, spin;
        if (fling_m > 0) {
            hs = sp * 9 / 10; if (hs > Q8(M(17))) hs = Q8(M(17));
            up = Q8(M(1.6)) + sp / 5; if (up > Q8(M(7.0))) up = Q8(M(7.0));
            spin = sp / 9; if (spin < 2600) spin = 2600; if (spin > 11000) spin = 11000;
        } else { hs = Q8(M(1.4)); up = Q8(M(1.1)); spin = 1500; }                    /* shot: stagger and fall */
        int a = iatan2(vy, vx);
        p->rvx = (icos(a) >> 6) * (hs >> 8); p->rvy = (isin(a) >> 6) * (hs >> 8);   /* (q14 >> 6) * units = q8 */
        p->rvz = up; p->rh = Q8(M(0.05)); p->rang = 0; p->rspin = (s16)spin; p->rag = 1; p->rbounce = 0;
    }
    p->head = Q8(iatan2(vy, vx));
    p->stun = 0;
    p->down = 1; p->pool = 0; p->timer = 30 * 256; p->run = 0; p->aim = 0;
    hit_sound(p->x >> 8, p->y >> 8);
    if (by_player) { st.kills++; if (p->type == P_COP) st.cops++; if (p->crim) st.vigil++; }
    if (by_player && p->crim) {                  /* a street criminal: the city thanks you */
        p->crim = 0; pl.money += 100; g_snd.sfx |= SFX_CASH; msg("VIGILANTE  +$100", 0, 2);
        by_player = 0;
    }
    if (by_player) {
        EWRAM_BSS static u32 last_run_over;
        int car = fling_m > 0 && pl.in_car >= 0, again = frame_time - last_run_over < 20 * TICKS;   /* v3.2.2: one accident is not a rampage */
        if (car) last_run_over = frame_time;
        if (p->type == P_COP) { int l = wanted + (car && !again ? 1 : 2); crime(l > 2 ? l : 2); }
        else if (p->type == P_CIV && (car && !again ? cop_nearby(M(14)) : witnessed(p->x >> 8, p->y >> 8, M(28)))) crime(1);
    }
}

/* ragdoll step: gravity, bounces off the road with damping, rebounds off walls, slides to rest
   and settles flat, then hands over to the lying-down pose */
__attribute__((noinline)) static void update_ragdoll(Ped *p, int dt)
{
    const int G = Q8(M(9.8));
    int ox = p->x >> 8, oy = p->y >> 8;
    p->x += (p->rvx >> 6) * dt / (TICKS >> 6);
    p->y += (p->rvy >> 6) * dt / (TICKS >> 6);
    {   /* walls: push out and bounce back */
        int x = p->x >> 8, y = p->y >> 8;
        if (world_collide(&x, &y, M(0.35))) {
            if (x != (p->x >> 8)) p->rvx = -p->rvx * 4 / 10;
            if (y != (p->y >> 8)) p->rvy = -p->rvy * 4 / 10;
            p->x = Q8(x); p->y = Q8(y);
            p->rspin = (s16)(-p->rspin / 2);
            hit_sound(x, y);
        }
    }
    p->rvz -= (G >> 6) * dt / (TICKS >> 6);
    p->rh += (p->rvz >> 6) * dt / (TICKS >> 6);
    if (p->rh <= 0) {
        p->rh = 0;
        if (p->rvz < -Q8(M(1.8)) && p->rbounce < 4) {        /* bounce, losing energy */
            p->rvz = -p->rvz * 35 / 100;
            p->rvx = p->rvx * 6 / 10; p->rvy = p->rvy * 6 / 10;
            p->rspin = (s16)(p->rspin * 6 / 10);
            p->rbounce++;
            if (p->rbounce == 1) { hit_sound(p->x >> 8, p->y >> 8); stain(p->x >> 8, p->y >> 8, 2); }   /* the first bounce only */
        } else {                                               /* sliding along the road */
            p->rvz = 0;
            int sp = dist_approx(p->rvx >> 8, p->rvy >> 8);   /* units/s */
            int dec = M(10) * dt / TICKS + 1;
            if (((ox ^ (p->x >> 8)) | (oy ^ (p->y >> 8))) & ~31) stain(ox, oy, 1);   /* dragged along: a spot every 2 m */
            if (sp <= dec) p->rvx = p->rvy = 0;
            else { p->rvx = p->rvx / sp * (sp - dec); p->rvy = p->rvy / sp * (sp - dec); }
            /* roll over to lie flat */
            int a = p->rang & 4095, target = (a < 2048) ? 1024 : 3072;
            int step = 5000 * dt / TICKS + 1, d = target - a;
            if (d > step) d = step; else if (d < -step) d = -step;
            p->rang = (u16)((a + d) & 4095); p->rspin = 0;
            if (!p->rvx && !p->rvy && p->rang == target) {     /* at rest: lie down for good */
                /* The down sprite points head-first. A backward landing
                   has its head opposite the direction of travel. */
                if (target == 3072) p->head = (p->head + Q8(2048)) & (Q8(4096)-1);
                p->rag = 0; p->timer = 30 * 256; p->pool = 0;
                return;
            }
        }
    }
    p->rang = (u16)((p->rang + p->rspin * dt / TICKS) & 4095);
    if (p->rvx || p->rvy) p->head = Q8(iatan2(p->rvy, p->rvx));
}

static void panic(int x, int y, int range)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *p = &peds[i];
        if (!p->active || p->down || p->type != P_CIV) continue;
        if (dist_approx((p->x >> 8) - x, (p->y >> 8) - y) > range) continue;
        p->state = S_FLEE; p->timer = 8 * 256; p->fx = x; p->fy = y;
    }
    car_panic(x, y, range < M(40) ? range : M(40));
    speak_near(VOICE_SCARE, plx(), ply(), M(26), SAY_NORMAL);
}

FAST_CODE(2) static void ped_move(Ped *p, int head_target, int speed, int dt, int collide)
{
    int diff = angdiff(head_target, p->head >> 8);
    int mt = 1000 * dt / TICKS + 1;              /* turn rate: ~100 degrees per second, no snapping */
    if (diff > mt) diff = mt; else if (diff < -mt) diff = -mt;
    p->head = (p->head + Q8(diff)) & (Q8(4096) - 1);
    int dist = (speed / 64) * dt / (TICKS / 64);
    int a = p->head >> 8;
    p->x += (dist * icos(a)) >> 14;
    p->y += (dist * isin(a)) >> 14;
    p->run = speed > Q8(M(3));
    _Static_assert(Q8(M(2.6)) == 10496 && Q8(M(1.4)) == 5632, "ped_move reciprocals");
    if ((unsigned)dist < 32768)                  /* Thumb has no long multiply: a constant divisor still calls the
                                                    division routine, so exact reciprocals (checked for 0..32767) */
        p->phase += p->run ? (int)(((u32)dist * 102301u) >> 21) : (int)(((u32)dist * 2979u) >> 15);
    else p->phase += p->run ? dist * 512 / Q8(M(2.6)) : dist * 512 / Q8(M(1.4));
    if (collide) {
        int x = p->x >> 8, y = p->y >> 8;
        if (world_collide(&x, &y, M(0.35))) { p->x += push_x; p->y += push_y; }
    }
}


/* v2.26: is there a building between two points? (shots used to pass through walls, and auto-aim locked on to
   people behind them) A segment and a convex building miss each other only if an edge of the building or the
   line of the segment itself separates them, so this is exact. Guard rails don't stop a shot. */
static __attribute__((noinline)) int wall_between(int ax, int ay, int bx, int by)
{
#ifdef NEWMAP
    int x0 = ax < bx ? ax : bx, x1 = ax < bx ? bx : ax, y0 = ay < by ? ay : by, y1 = ay < by ? by : ay;
    int cx0 = clampi((x0 >> 10) - 1, 0, NM_NC - 1), cx1 = clampi((x1 >> 10) + 1, 0, NM_NC - 1);
    int cy0 = clampi((y0 >> 10) - 1, 0, NM_NC - 1), cy1 = clampi((y1 >> 10) + 1, 0, NM_NC - 1);
    for (int j = cy0; j <= cy1; j++)
        for (int k = nm_bstart[j * NM_NC + cx0], e = nm_bstart[j * NM_NC + cx1 + 1]; k < e; k++) {
            const NmBld *b = &nm_blds[k];
            if (b->x1 <= x0 || b->x0 >= x1 || b->y1 <= y0 || b->y0 >= y1 || (b->flags & 2)) continue;
            int q = 0, side = 0;
            for (; q < 4; q++) {
                if ((ax - b->x[q]) * b->nx[q] + (ay - b->y[q]) * b->ny[q] >= 0 &&
                    (bx - b->x[q]) * b->nx[q] + (by - b->y[q]) * b->ny[q] >= 0) break;
                int s = (b->x[q] - ax) * (by - ay) - (b->y[q] - ay) * (bx - ax);
                side |= s >= 0 ? 1 : 2;
            }
            if (q == 4 && side == 3) return 1;
        }
#else
    (void)ax; (void)ay; (void)bx; (void)by;
#endif
    return 0;
}

static void ped_shoot_at_player(Ped *p, int dt, int d)
{
    p->aim = 1;
    int want = iatan2(ply() - (p->y >> 8), plx() - (p->x >> 8));
    p->cd -= dt >> 6;
    if (p->cd > 130 && pl.in_car < 0) {                  /* v2.28: a few steps to the side after each shot */
        int go = want + (((p - peds) ^ (frame_time >> 15)) & 1 ? 1024 : -1024);
        p->aim = 0; p->head = Q8(go & 4095);
        ped_move(p, go & 4095, Q8(M(1.8)), dt, 1);
        return;
    }
    p->head = Q8(want);
    static const u16 cop_turn[6] = { TICKS, TICKS, TICKS, TICKS * 3 / 5, TICKS * 2 / 5, TICKS / 4 };   /* v3.2.2: the more stars, the more lead */
    EWRAM_BSS static u32 last_shot;                                  /* v3.2: they take turns: a crowd is dangerous, not instant */
    if (p->cd <= 0 && frame_time - last_shot < (u32)(p->type == P_COP ? cop_turn[wanted > 5 ? 5 : wanted] : TICKS * 2 / 5)) p->cd = 20 + (int)(rnd() & 31);
    if (p->cd <= 0) {
        last_shot = frame_time;
        p->cd = 230 + (int)(rnd() % 80);
        muzzle((int)(p - peds) + 2, 1);
        car_panic(p->x >> 8, p->y >> 8, M(30));                /* gunfire: nearby traffic gets out of there */
        g_snd.shot = 1; g_snd.shot_vol = d < M(8) ? 56 : d < M(20) ? 40 : 26;
        int chance = d < M(10) ? 55 : 35;
        if (pl.in_car >= 0) chance -= 15;
        else if (pl.moving) chance -= pl.running ? 22 : 15;          /* v3.2: keep moving and they miss more */
        if ((int)(rnd() % 100) < chance) { if (pl.in_car >= 0) { car_damage(&cars[pl.in_car], 28, 0); player_hurt(2); } else player_hurt(7); }
    }
}

static void street_mug(Ped *p, int i, int dt);
static void street_copchase(Ped *p, int dt);
#ifdef HOST
static
#endif
u32 car_xy[MAX_CARS], car_cells[16];      /* in IWRAM; actors.s reads them too */
/* Each row marks occupied 16 m squares. Wrap every 256 m, so
   distant aliases can add candidates but never hide a contact. */
#if CARS_IN_C                             /* on the GBA cars_go (actors.s) leaves both as they should be */
static void pack_car_positions(void)
{
    for (int row = 0; row < 16; row++) car_cells[row] = 0;
    /* Screen both axes in one subtraction. Packing by addition keeps
       differences exact across a 16-bit boundary. Both biased deltas
       fit in a byte whenever the 4.5 m test below can pass. */
    for (int k = 0; k < n_near; k++) {
        const Car *v = &cars[near_cars[k]];
        int x = v->x >> 8, y = v->y >> 8;
        car_xy[k] = (u32)x + ((u32)y << 16);
        /* The 9 m box crosses at most one boundary on either axis. */
        u32 mask = (1u << (((x - M(4.5)) >> 8) & 15)) |
                   (1u << (((x + M(4.5)) >> 8) & 15));
        car_cells[((y - M(4.5)) >> 8) & 15] |= mask;
        car_cells[((y + M(4.5)) >> 8) & 15] |= mask;
    }
}
#endif

/* the last camera, for game logic: actors well outside the view can be updated less often (v2.15) */
SHARED struct { int x, y, c, s, ok; } vw;
static inline int out_of_view(int x, int y)
{
    if (!vw.ok) return 0;
    int dx = x - vw.x, dy = y - vw.y;
    int z = (dx * vw.c + dy * vw.s) >> 14;
    if (z < -M(6)) return 1;                                   /* behind the camera */
    int xs = (dx * vw.s - dy * vw.c) >> 14;
    return __builtin_abs(xs) * FX > (z > 0 ? z : 0) * 95 + M(10) * FX;   /* well off either side */
}
/* v3.6: one person's turn in three parts. peds_walk (actors.s) goes through the street people and moves the ordinary
   walkers itself, the far ones in every fourth frame; everybody else, and every walker who has something to decide, comes
   here. The PC build does all of it here: the reference for the assembly. */
/* cars: slow ones shove pedestrians aside, fast ones knock them down (dpl: how far away the player was; k: the first
   of the near cars to look at) */
FAST_CODE(2) static void ped_cars(Ped *p, int dpl, int k)
{
    int x = p->x >> 8, y = p->y >> 8;
    u32 origin = (u32)x + ((u32)y << 16) - 0x00800080u;
    for (; k < n_near; k++) {
        if ((car_xy[k] - origin) & 0xff00ff00u) continue;
        int c = near_cars[k];
        int ox, oy;
        int qx = (cars[c].x >> 8) - x, qy = (cars[c].y >> 8) - y;
        if ((unsigned)(qx + M(4.5)) > 2u*M(4.5) ||
            (unsigned)(qy + M(4.5)) > 2u*M(4.5)) continue;
        if (!point_vs_car(&cars[c], x, y, M(0.3), &ox, &oy)) continue;
        int vx, vy; car_vel(&cars[c], &vx, &vy);
        int sp = dist_approx(vx, vy);
        if (pl.in_car != c && sp > Q8(M(4))) {         /* traffic: only what the car drives into counts, not a brush along its side */
            int d = dist_approx(qx, qy) + 1;
            sp = (vx * -qx + vy * -qy) / d;                  /* rare (contacts only): a plain division is fine */
        } else if (pl.in_car == c && sp > Q8(M(2))) {     /* v3.2: your car: the bumper knocks people down, its sides only push them away */
            int nx = ox - x, ny = oy - y, along = nx * (vx >> 8) + ny * (vy >> 8), across = nx * (vy >> 8) - ny * (vx >> 8);
            if (along < iabs(across)) sp = 0;
            else if (sp <= Q8(M(5))) { sp = 0; if (p->stun < 90) { p->stun = 90; p->rang = 512; ouch(p); } }     /* a nudge: they stagger */
        }
        if (sp > Q8(M(4))) {
            int fling = sp / 4096 / 3 + 1; if (fling > 6) fling = 6;
#ifdef HOST
            if (pl.in_car != c) { extern int dbg_npc_kills; dbg_npc_kills++; }
#endif
            kill_ped(p, vx, vy, pl.in_car == c, fling);
            if (pl.in_car == c || dpl < M(25)) g_snd.crash = pl.in_car == c ? 26 : 14;
            if (pl.in_car == c) { cars[c].vx = cars[c].vx * 7 / 8; cars[c].vy = cars[c].vy * 7 / 8; }
            break;
        }
        p->x = Q8(ox); p->y = Q8(oy);
    }
}
FAST_CODE(2) static void ped_update(Ped *p, int i, int dt0)
{
    const int pbx = plx(), pby = ply();
    int x = p->x >> 8, y = p->y >> 8;
    /* measured here, not with the lists: missions and respawns move people and the player in between (v2.36) */
    int dpl = dist_approx(x - pbx, y - pby);
    int dt = dt0;
    if (dpl > M(45) && p->state == S_WALK && !p->down) {      /* distant walkers: quarter rate */
        if (((frame_no + i) & 3) != 0) return;
        dt = dt0 * 4;
    }
    if (p->down && p->rag) {             /* ragdoll flight, bounces and slide */
        update_ragdoll(p, dt0);
        return;
    }
    if (p->down) {
        p->timer -= dt >> 6;
        int age = 30 * 256 - p->timer;
        p->pool = (u8)(age < 256 ? 0 : age < 2 * 256 ? 1 : age < 4 * 256 ? 2 : 3);
        if (p->timer <= 0 || (dpl > M(110) && age > 512)) {
            if (i < PED_CIV_END) place_ped_near(p, M(50)); else p->active = 0;
        }
        return;
    }
    p->aim = 0;
    if (p->stun > 0) { p->stun = (s16)(p->stun > dt >> 6 ? p->stun - (dt >> 6) : 0); if (p->cd < 70) p->cd = 70; return; }
    if (i == PED_ACTOR && !cut_on && dpl > M(60)) { p->active = 0; return; }
    /* keep the street population around the player */
    if (i < PED_CIV_END && p->state != S_CHASE && dpl > M(95)) { place_ped_near(p, M(50)); return; }
#ifdef NEWMAP
    if (p->state != S_WALK && !(p->state == S_IDLE && p->wok == 2)) p->wok = 0;
#endif
    switch (p->state) {
    case S_WALK: {
#ifdef NEWMAP
        if (!p->wok && !ped_nav_rejoin(p)) { p->state = S_IDLE; break; }   /* back to walking: on to the nearest sidewalk */
        int dx = p->wtx - x, dy = p->wty - y;
        p->timer -= dt >> 6;
        {   const NmEdge *e_ = &nm_nedges[p->ne]; int corner = p->nk == 0 || p->nk == e_->n - 1;
            int r_ = corner ? M(2) + (i & 3) * 12 : M(1);                  /* corners: near enough (rails and building corners), and not all on one spot */
            if (dx * dx + dy * dy < r_ * r_ || p->timer <= 0) { ped_nav_advance(p); break; }   /* there (or stuck): the next point */
        }
#else
        int tx, ty; ped_corner(p, p->corner, &tx, &ty);
        int dx = tx - x, dy = ty - y;
        if (dx * dx + dy * dy < M(1) * M(1)) { p->corner = (p->corner + (p->cw ? 1 : 3)) & 3; break; }
#endif
#ifdef HOST
        assert(i >= PED_CIV_END || p->type != P_CIV || p->speed <= Q8(M(3)));      /* actors.s: walkers never run */
#endif
        ped_move(p, iatan2(dy, dx), p->speed, dt, 0);
        if (p->type == P_COP && wanted > 0 && dpl < M(55)) p->state = S_CHASE;
        if (p->type == P_GUARD && dpl < M(24)) p->state = S_CHASE;
        if (p->type == P_TARGET && dpl < M(12)) { p->state = S_FLEE; p->timer = 20 * 256; p->fx = plx(); p->fy = ply(); }
        break; }
    case S_IDLE:
#ifdef NEWMAP
        if (p->wok == 2) {                            /* at the kerb, waiting to cross */
            p->head = Q8(iatan2(p->wty - y, p->wtx - x));
            if (p->type == P_COP && wanted > 0 && dpl < M(55)) p->state = S_CHASE;
            else if (may_cross(p)) { p->state = S_WALK; ped_arm(p); }
            break;
        }
#endif
        if (p->type == P_GUARD && dpl < M(24)) p->state = S_CHASE;
        if (p->type == P_TARGET && dpl < M(12)) { p->state = S_FLEE; p->timer = 20 * 256; p->fx = plx(); p->fy = ply(); }
        break;
    case S_FLEE: {
        p->timer -= dt >> 6;
        int away = iatan2(y - p->fy, x - p->fx);
        ped_move(p, away, p->crim ? Q8(M(4.4)) : Q8(M(5.2)), dt, 1);
        if (p->timer <= 0) {
            p->state = (p->type == P_TARGET) ? S_IDLE : S_WALK;
            /* re-route on the nearest block */
#ifdef NEWMAP
            ped_nav_rejoin(p);
#else
            p->bx = (u8)clampi((x - M(13)) >> 10, 0, NB - 1); p->by = (u8)clampi((y - M(13)) >> 10, 0, NB - 1);
#endif
        }
        break; }
    case S_MUG:                                   /* a street criminal goes for a victim (or a car) */
        street_mug(p, i, dt);
        break;
    case S_COPCHASE:                              /* a cop goes after a street criminal */
        street_copchase(p, dt);
        break;
    case S_CHASE: {
        int armed = (p->type == P_GUARD) || (p->type == P_COP && wanted >= 2);
        if (p->type == P_COP && wanted == 0) { p->state = S_WALK; break; }
        if (pl.dead_t > 0) { p->state = S_IDLE; break; }
        if (armed && dpl < M(18) && dpl > M(3) &&          /* no clear shot: keep coming */
            !(p->cd <= 0 && wall_between(x, y, plx(), ply()))) { ped_shoot_at_player(p, dt, dpl); break; }
        if (dpl > M(1.4)) ped_move(p, iatan2(ply() - y, plx() - x), Q8(M(5.0)), dt, 1);
        if (p->type == P_COP && wanted == 1 && dpl < M(1.8) && pl.in_car < 0) pl.arrest_t += dt;
        if (p->type == P_GUARD && dpl > M(40)) p->state = S_IDLE;
        if (i >= PED_CREW0 && i < PED_MISSION0 && dpl > M(120)) p->active = 0;
        break; }
    }
    if (dpl > M(70)) return;
    x = p->x >> 8; y = p->y >> 8;
    if (car_cells[(y >> 8) & 15] & (1u << ((x >> 8) & 15))) ped_cars(p, dpl, 0);
}
static u8 ped_holes = 1;                 /* a street person's slot may be empty (place_ped_near found no sidewalk) */
static __attribute__((noinline)) void update_peds(int dt0)
{
    {   /* a street person who could not be placed (no sidewalk within reach: a bridge, the sea, a highway)
           tries again, one slot a frame, so the streets fill back up once there are streets nearby */
        static u8 retry;
        if (ped_holes && (frame_no & 1)) {
            int k = 0;
            for (; k < PED_CIV_END; k++) {
                if (++retry >= PED_CIV_END) retry = 0;
                if (!peds[retry].active) { place_ped_near(&peds[retry], M(50)); break; }
            }
            if (k == PED_CIV_END) ped_holes = 0;
        }
#ifdef HOST
        if (!ped_holes) for (int k = 0; k < PED_CIV_END; k++) assert(peds[k].active);
#endif
    }
#if defined(NEWMAP) && !defined(HOST)
    struct PedArgs {
        int px, py; struct { u32 dt6, dt, turn; } step[2];      /* 1/256 s, ticks, the most they turn: every frame, every fourth */
        u32 frame; int end, ncars;
        void (*other)(Ped *, int, int), (*cars)(Ped *, int, int);
    } a = { plx(), ply(), { { dt0 >> 6, dt0, (1000 * dt0 >> 14) + 1 }, { dt0 * 4 >> 6, dt0 * 4, (4000 * dt0 >> 14) + 1 } },
            frame_no, PED_CIV_END, n_near, ped_update, ped_cars };
    void peds_walk(Ped *, const struct PedArgs *);
    _Static_assert(__builtin_offsetof(Ped, active) == 8 && __builtin_offsetof(Ped, down) == 9 && __builtin_offsetof(Ped, state) == 10 &&
                   __builtin_offsetof(Ped, type) == 11 && __builtin_offsetof(Ped, head) == 12 && __builtin_offsetof(Ped, speed) == 20 &&
                   __builtin_offsetof(Ped, wtx) == 24 && __builtin_offsetof(Ped, timer) == 28 && __builtin_offsetof(Ped, wok) == 30 &&
                   __builtin_offsetof(Ped, stun) == 32 && sizeof(Ped) == 88 && sizeof a == 52 && S_WALK == 0 && P_CIV == 0 && TICKS == 16384, "actors.s");
    peds_walk(peds, &a);
    int i = PED_CIV_END;
#else
    int i = 0;
#endif
    for (; i < MAX_PEDS; i++) if (peds[i].active) ped_update(&peds[i], i, dt0);
    update_drops(dt0);
#ifdef NEWMAP
    furn_update(dt0);
#endif
}

static void crew_exit(Car *c)
{
    c->crew = 0; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0;
    int a = c->head >> 8;
    for (int k = 0; k < 2; k++) {
        Ped *p = &peds[PED_CREW0 + k + (peds[PED_CREW0].active ? 1 : 0)];
        if (p->active) continue;
        int side = k ? 1 : -1;
        p->x = c->x + Q8(side * ((-isin(a) * M(1.7)) >> 14));
        p->y = c->y + Q8(side * ((icos(a) * M(1.7)) >> 14));
        p->model = PED_COP; p->type = P_COP; p->state = S_CHASE; p->active = 1; p->down = 0; p->rag = 0; p->crim = 0; p->tgt = -1;
        p->hp = 100; p->cd = 128; p->speed = Q8(M(5)); p->head = c->head;
    }
}


/* ------------------------------------------------------------ after the chase (v3.2.2) */
/* The police have lost you: a car with its crew in it drives on with the traffic (they all used to stop dead where they
   were, and a few of them jammed a bridge). */
static void patrol_on(Car *c)
{
    if (!c->crew || IS_WRECK(c)) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; return; }
    c->ai = AI_TRAFFIC; c->wait = 1; c->flee = 0; c->rev = 0;
    traffic_rejoin(c);
}
/* One car a frame: patrol cars join a new chase or are taken off the street far away, and cars left empty in the road
   (robbed, burnt out, their crews gone) go once you can't see them. Never the last car you drove. */
EWRAM_BSS static u8 last_in;      /* 1 + the last car you drove */
enum { JAM_LOOKS = 20 };          /* about 18 s: every car has a look every 27 frames */
__attribute__((noinline)) static void tidy_street(void)
{
    EWRAM_BSS static u8 rr;
    if (pl.in_car >= 0) last_in = (u8)(pl.in_car + 1);
    if (++rr >= SLOT_MISSION) rr = SLOT_TRAFFIC0;
    if (rr == SLOT_PARKED0) rr = SLOT_PARKED_END;         /* recycle_parked looks after those */
    Car *c = &cars[rr];
    int cop = rr >= SLOT_POLICE0 && rr < SLOT_POLICE0 + NPOLICE;
    if (!c->active || rr == pl.in_car || rr == crim_car || rr == crim_police) return;
    int d = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply());
    if (cop && c->ai == AI_TRAFFIC) {
        if (wanted > 0 && c->police && c->crew) { c->ai = AI_POLICE; c->stuck = 0; c->rev = 0; }
        else if (d > M(120)) c->active = 0;
        return;
    }
    if (c->ai == AI_TRAFFIC && rr < SLOT_PARKED0) {       /* v3.10: wedged for JAM_LOOKS looks: a knot clears behind your back */
        if (iabs(c->speed) > Q8(M(3))) c->stuck = 0;
        else if (++c->stuck > JAM_LOOKS && d > M(14) && out_of_view(c->x >> 8, c->y >> 8)) { c->stuck = 0; c->active = 0; }
        return;
    }
    if (c->ai != AI_NONE || c->speed != 0 || c->burn > 0 || rr + 1 == last_in) return;
    if (rr >= SLOT_RIVAL0 && mstate == 1) return;         /* a job may still count them */
    if (d > (wanted ? M(50) : M(14)) && out_of_view(c->x >> 8, c->y >> 8)) c->active = 0;   /* (v3.10: they blocked junctions after a chase) */
}

/* ------------------------------------------------------------ street crime */
/* Every so often a passer-by near you mugs someone, picks a fight or carjacks a car. Beat cops
   chase criminals on foot and arrest them (armed ones get shot); if no cop is near, a patrol car
   comes, and it runs carjackers down. Only one crime at a time and only a few people involved, so
   it costs next to nothing. Take a criminal down yourself and it's a reward, not a crime. */
static int crime_t = 60 * TICKS, crim_kind, crim_age;
static int st_crimes, st_arrests, st_shot, st_carjacks, st_carstops;   /* counters for tools/street_test.c */
enum { CR_MUG, CR_FIGHT, CR_CARJACK };
static void crim_target(int *tx, int *ty, int *spd)
{
    if (crim_car >= 0) { Car *c = &cars[crim_car]; *tx = (c->x >> 8) + c->vx / 512; *ty = (c->y >> 8) + c->vy / 512; *spd = iabs(c->speed); }
    else if (crim_ped >= 0) { *tx = peds[crim_ped].x >> 8; *ty = peds[crim_ped].y >> 8; *spd = 0; }
}
static void street_say(int x, int y, const char *a, const char *b)
{
    if (dist_approx(x - plx(), y - ply()) < M(45) && g_hud.msg_t <= 0) msg(a, b, 2);
}
static void street_end(void)
{
    if (crim_police >= 0) { Car *c = &cars[crim_police]; if (c->ai == AI_POLICE && wanted == 0) patrol_on(c); }
    if (crim_car >= 0 && cars[crim_car].active && cars[crim_car].ai == AI_TRAFFIC) cars[crim_car].ai = AI_TRAFFIC;
    crim_ped = -1; crim_car = -1; crim_police = -1;
    crime_t = (tod_daylight(game_tod()) < 128 ? 50 + (int)(rnd() % 50) : 70 + (int)(rnd() % 70)) * TICKS;   /* now and then; busier after dark */
}
static void dispatch_police(int x, int y)
{
    int best = -1, bd = M(70);                       /* a beat cop on foot nearby? */
    for (int i = 0; i < PED_CIV_END; i++) {
        Ped *c = &peds[i];
        if (!c->active || c->down || c->type != P_COP || c->state == S_CHASE) continue;
        int d = dist_approx((c->x >> 8) - x, (c->y >> 8) - y);
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0 && crim_ped >= 0) { peds[best].state = S_COPCHASE; peds[best].tgt = (s8)crim_ped; return; }
    if (wanted > 0) return;                          /* the patrol cars are busy with you */
    for (int i = 0; i < NPOLICE; i++) {              /* else a patrol car */
        Car *c = &cars[SLOT_POLICE0 + i];
        if (c->active) continue;
        spawn_traffic_near(c);
        c->mods = 0; c->model = cop_model(); c->police = 1; c->ai = AI_POLICE; c->crew = 1; c->speed = Q8(M(15)); c->dmg = 0; c->burn = 0;
        c->stuck = 0; c->rev = 0;
        crim_police = SLOT_POLICE0 + i;
        return;
    }
}
static void crime_happens(Ped *p, int x, int y)
{
    static const char *const mug[3] = { "HELP! MY BAG!", "THIEF! STOP HIM!", "HE TOOK MY WALLET!" };
    static const char *const fight[3] = { "A FIGHT'S BROKEN OUT!", "HEY! BREAK IT UP!", "SOMEBODY STOP THEM!" };
    street_say(x, y, crim_kind == CR_FIGHT ? fight[rnd() % 3] : mug[rnd() % 3], 0);
    panic(x, y, M(14));
    p->state = S_FLEE; p->timer = 40 * 256; p->fx = x; p->fy = y;
    g_snd.sfx |= SFX_YELP;
    dispatch_police(x, y);
}
__attribute__((noinline)) static void street_mug(Ped *p, int i, int dt)
{
    int x = p->x >> 8, y = p->y >> 8;
    if (p->tgt >= 100) {                             /* a carjacking: run to the driver's door */
        Car *c = &cars[p->tgt - 100];
        if (!c->active || IS_WRECK(c) || pl.in_car == p->tgt - 100) { p->state = S_WALK; p->crim = 0; return; }
        int cx = c->x >> 8, cy = c->y >> 8, d = dist_approx(cx - x, cy - y);
        if (d < M(10)) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; }              /* the driver brakes for him */
        if (d > M(2.4)) { ped_move(p, iatan2(cy - y, cx - x), Q8(M(4.8)), dt, 1); return; }
        street_say(cx, cy, "CARJACKING!", "SOMEBODY CALL THE COPS");
        int hit_msg = g_hud.msg_t; eject_driver(c, 0, 0, 0); g_hud.msg_t = hit_msg;   /* the driver runs; keep our line */
        c->ai = AI_TRAFFIC; c->wait = 1; c->speed = Q8(M(6));
#ifdef NEWMAP
        nav_target(c);
#else
        if (c->road == ROAD_COAST) coast_target(c);   /* a coast-road car carries on along the coast */
        else lane_point(c->dir, c->road, c->cross, &c->tx, &c->ty);
#endif
        crim_car = p->tgt - 100; crim_ped = -1; crim_age = 0; st_carjacks++;
        place_ped_near(p, M(50));                    /* he's in the car now */
        panic(cx, cy, M(14));
        dispatch_police(cx, cy);
        return;
    }
    Ped *v = &peds[p->tgt];
    if (!v->active || v->down) { p->state = S_WALK; p->crim = 0; return; }
    int vx = v->x >> 8, vy = v->y >> 8, d = dist_approx(vx - x, vy - y);
    if (d > M(1.2)) { ped_move(p, iatan2(vy - y, vx - x), Q8(M(4.6)), dt, 1); return; }
    v->state = S_FLEE; v->timer = 8 * 256; v->fx = x; v->fy = y;
    crim_age = 0; st_crimes++;
    crime_happens(p, x, y);
    (void)i;
}
__attribute__((noinline)) static void street_copchase(Ped *p, int dt)
{
    if (p->tgt < 0) { p->state = S_WALK; return; }
    Ped *t = &peds[p->tgt];
    if (!t->active || t->down || !t->crim) { p->state = S_WALK; p->tgt = -1; return; }
    int x = p->x >> 8, y = p->y >> 8, tx = t->x >> 8, ty = t->y >> 8, d = dist_approx(tx - x, ty - y);
    if (t->crim == 2 && d < M(16) && d > M(3) && !(p->cd <= 0 && wall_between(x, y, tx, ty))) {     /* armed: the cop opens fire */
        p->aim = 1; int a = iatan2(ty - y, tx - x); p->head = Q8(a);
        p->cd -= dt >> 6;
        if (p->cd <= 0) {
            p->cd = 200 + (int)(rnd() % 80);
            muzzle((int)(p - peds) + 2, 1);
            { int dp = dist_approx(x - plx(), y - ply());                  /* heard only nearby, fading with distance */
              int v = dp < M(20) ? 40 : dp < M(45) ? 22 : dp < M(80) ? 10 : 0;
              if (v && v >= g_snd.shot_vol) { g_snd.shot = 1; g_snd.shot_vol = v; } }
            if (rnd() % 100 < 45) { kill_ped(t, (tx - x) * 16, (ty - y) * 16, 0, 0); street_say(tx, ty, "SUSPECT DOWN", 0); st_shot++; }
        }
        return;
    }
    if (d > M(1.4)) { ped_move(p, iatan2(ty - y, tx - x), Q8(M(5.0)), dt, 1); return; }
    street_say(tx, ty, "ARRESTED", 0); st_arrests++;  /* caught: cuffed and taken away */
    place_ped_near(t, M(50));
    p->state = S_WALK; p->tgt = -1;
}

static void street_life(int dt)
{
    if (cut_on) return;
    if (crim_ped >= 0 || crim_car >= 0) {            /* a crime is under way */
        crim_age += dt;
        if (crim_ped >= 0) {
            Ped *p = &peds[crim_ped];
            if (!p->active || p->down || !p->crim || crim_age > 45 * TICKS) { p->crim = 0; street_end(); }
        } else {
            Car *c = &cars[crim_car];
            int far = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) > M(200);
            int caught = 0;
            if (crim_police >= 0 && cars[crim_police].active) {
                Car *pc = &cars[crim_police];
                if (dist_approx((pc->x >> 8) - (c->x >> 8), (pc->y >> 8) - (c->y >> 8)) < M(7) && iabs(c->speed) < Q8(M(4))) caught = 1;
            }
            if (caught) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; street_say(c->x >> 8, c->y >> 8, "CARJACKER ARRESTED", 0); st_carstops++; }
            if (!c->active || IS_WRECK(c) || caught || far || pl.in_car == crim_car || crim_age > 60 * TICKS) street_end();
        }
        return;
    }
    if ((crime_t -= dt) > 0) return;
    crime_t = 4 * TICKS;                             /* nobody suitable: look again soon */
    if (wanted > 0 || mstate == 1 || pl.dead_t > 0) return;
    int kind = (int)(rnd() % 10); kind = kind < 5 ? CR_MUG : kind < 7 ? CR_FIGHT : CR_CARJACK;
    for (int tries = 0; tries < 8; tries++) {
        int i = (int)(rnd() % PED_CIV_END);
        Ped *p = &peds[i];
        if (!p->active || p->down || p->type != P_CIV || p->state != S_WALK) continue;
        int x = p->x >> 8, y = p->y >> 8, d = dist_approx(x - plx(), y - ply());
        if (d < M(14) || d > M(45)) continue;
        int best = -1, bd = kind == CR_CARJACK ? M(26) : M(18);
        if (kind == CR_CARJACK) {
            for (int k = SLOT_TRAFFIC0; k < SLOT_TRAFFIC0 + NTRAFFIC; k++) {
                Car *c = &cars[k];
                if (!c->active || c->ai != AI_TRAFFIC || IS_WRECK(c) || c->police) continue;
                int dd = dist_approx((c->x >> 8) - x, (c->y >> 8) - y);
                if (dd < bd) { bd = dd; best = 100 + k; }
            }
        } else
            for (int k = 0; k < PED_CIV_END; k++) {
                Ped *v = &peds[k];
                if (k == i || !v->active || v->down || v->type != P_CIV || v->state != S_WALK) continue;
                int dd = dist_approx((v->x >> 8) - x, (v->y >> 8) - y);
                if (dd < bd) { bd = dd; best = k; }
            }
        if (best < 0) continue;
        p->state = S_MUG; p->tgt = (s8)best; p->crim = (rnd() % 5 == 0) ? 2 : 1;
        crim_kind = kind; crim_age = 0;
        crim_ped = i;
        return;
    }
}

/* ------------------------------------------------------------ player */
static void (player_hurt)(int dmg)
{
    if (pl.dead_t > 0) return;
    pl.hp -= dmg;
    g_hud.hurt_t = TICKS / 6;
    if (pl.in_car < 0) jolt(2);
    if (pl.hp <= 0) {
        pl.hp = 0; pl.dead_t = 3 * TICKS; pl.dead_kind = 0;
        big("WASTED", 0, 3); g_hud.big_img = 1; g_snd.sfx |= SFX_FAIL;
        if (pl.in_car < 0) {
            Ped fake; fake.x = pl.x; fake.y = pl.y;
            spray_blood(plx(), ply(), 0, 0, BLOOD_SHOT); (void)fake;
        }
    }
}

/* 0..256 along a line to 0..256 with a soft start and a soft stop */
static int soft_step(int t) { return t * t * (768 - 2 * t) >> 16; }
static int toward(int v, int want, int step) { return v < want ? (v + step > want ? want : v + step) : (v - step < want ? want : v - step); }
/* Turning on the spot leaves the view fixed. Give the first few steps
   room, then ease into a bounded orbit even on a full about-face. */
static void follow_on_foot(int step, int dt)
{
    if (free_aim) { foot_travel = 0; return; }           /* walk() turns the view itself */
    if (fighting()) {                                    /* over the shoulder, so your own back does not hide them */
        const Ped *q = &peds[lock_i];
        int d = dist_approx((q->x >> 8) - plx(), (q->y >> 8) - ply()); if (d < M(1)) d = M(1);
        int sw = angdiff((pl.head >> 8) + 110 + 400 * M(1) / d, cam_ang >> 8) * 5;   /* the closer, the more from the side */
        sw = clampi(sw, -1500, 1500);
        cam_ang = (cam_ang + sw * dt / (TICKS / 256)) & (Q8(4096) - 1);
        foot_travel = 0;
        return;
    }
    static int swing;
    if (step <= 0) { foot_travel = 0; swing = 0; return; }
    /* v3.16: it comes round behind you while you run: gently in a wide turn, quicker the more you run across the picture, and right
       round when you turn back. The first steps leave it alone, so a tap only turns you. */
    foot_travel += step; if (foot_travel > Q8(M(1))) foot_travel = Q8(M(1));
    const int diff = angdiff(pl.head >> 8, cam_ang >> 8), far = iabs(diff);
    int want = foot_about >= 0 ? clampi(far * 6, 300, 4300) : far < 512 ? far * 3 / 2 : 768 + (clampi(far, 512, 1100) - 512) * 5 / 4;      /* 4096 = once round, a second */
    if (foot_about < 0) want = want * (foot_travel >> 4) / (Q8(M(1)) >> 4);
    swing = toward(swing, diff < 0 ? -want : want, 11000 * dt / TICKS + 1);
    int delta = swing * dt / (TICKS / 256);
    if (iabs(delta) > Q8(far)) delta = Q8(diff);
    cam_ang = (cam_ang + delta) & (Q8(4096) - 1);
}

/* v3.2: legs have weight, and a car that hits you throws you aside. v3.16: you run where the d-pad points, seen from the camera (it used
   to be LEFT and RIGHT to turn on the spot and UP to go): left is left, DOWN turns you round and holding it runs on that way. */
EWRAM_BSS static int foot_v, foot_s, knock_x, knock_y;
/* v3.17: on the move with a gun up, or squaring up to somebody. Then he is two pictures: legs that go the way he does, and the upper
   body, which faces the target (mh_legs.py). */
static int stepping(void) { return pl.moving && (free_aim || fighting() || (pl.aim_t > 0 && pl.weapon) || punch_t > 0); }
/* 0 the legs run forwards (turned up to 67 degrees aside), 1 sideways, 2 backwards */
static int leg_way(void) { const int f = iabs(foot_v), l = iabs(foot_s); return l * 53 > f * 128 ? 1 : foot_v < 0 ? 2 : 0; }
static void foot_stop(void) { foot_v = foot_s = knock_x = knock_y = 0; foot_about = -1; }
static int foot_dir(u16 keys)                            /* the heading the d-pad asks for, or -1 */
{
    static u8 round;
    const int lr = (keys & KEY_LEFT) ? 1 : (keys & KEY_RIGHT) ? -1 : 0, cam = cam_ang >> 8;
    if (!(keys & KEY_DOWN)) { foot_about = -1; round = 0; }
    else {
        if (foot_about < 0 && !round) foot_about = (cam + 2048) & 4095;
        if (foot_about >= 0 && iabs(angdiff(foot_about, cam)) < 60) { foot_about = -1; round = 1; }      /* the camera is behind you again: straight on from here */
        return foot_about >= 0 ? foot_about : (cam + lr * 512) & 4095;
    }
    if (keys & KEY_UP) return (cam + lr * 512) & 4095;
    return lr ? (cam + lr * 1024) & 4095 : -1;
}
/* weapons: 0 fists, 1 pistol, 2 SMG, 3 shotgun, 4 rifle */
#define NWEAP 6
#define W_ROCKET 5
static const char *const weapon_names[NWEAP] = { "FISTS", "PISTOL", "SMG", "SHOTGUN", "RIFLE", "ROCKETS" };
static const s16 w_rate[NWEAP]  = { 0, TICKS * 3 / 10, TICKS / 11, TICKS * 9 / 10, TICKS * 2 / 5, TICKS * 6 / 5 };
static const s16 w_range[NWEAP] = { 0, M(32), M(26), M(15), M(55), M(80) };
static const u8 w_dmg[NWEAP]    = { 0, 50, 22, 70, 100, 0 };

/* What is under the free crosshair: the nearest person or car on the line from the camera, unless a building stands between. */
static __attribute__((noinline)) void free_find(int range)
{
    const int a = cam_ang >> 8, c = icos(a), s = isin(a);
    int bz = range + 1, tx = 0, ty = 0;
    free_ped = free_car = -1;
    for (int i = 0; i < PED_ACTOR; i++) {
        const Ped *p = &peds[i];
        if (!p->active || p->down) continue;
        const int dx = (p->x >> 8) - plx(), dy = (p->y >> 8) - ply();
        if (iabs(dx) > range || iabs(dy) > range) continue;
        const int z = (dx * c + dy * s) >> 14;
        if (z < M(0.8) || z >= bz || iabs(((dx * s - dy * c) >> 14) - aim_sh) > M(0.45) + (z >> 6)) continue;
        bz = z; free_ped = i; tx = p->x >> 8; ty = p->y >> 8;
    }
    for (int k = 0; k < n_near; k++) {
        const Car *q = &cars[near_cars[k]];
        if (!q->active || IS_WRECK(q)) continue;
        const int dx = (q->x >> 8) - plx(), dy = (q->y >> 8) - ply();
        if (iabs(dx) > range || iabs(dy) > range) continue;
        const int z = ((dx * c + dy * s) >> 14) - M(1);
        if (z < 0 || z >= bz) continue;
        int hl, hw; dims_of(q->model, &hl, &hw);
        const int r = (q->head >> 8) - a;
        if (iabs(((dx * s - dy * c) >> 14) - aim_sh) > (hw * iabs(icos(r)) + hl * iabs(isin(r))) >> 14) continue;
        bz = z; free_ped = -1; free_car = near_cars[k]; tx = q->x >> 8; ty = q->y >> 8;
    }
    if ((free_ped >= 0 || free_car >= 0) && wall_between(plx(), ply(), tx, ty)) free_ped = free_car = -1;
}
/* Is that place in the picture? The guns only find what you can see (v3.17, owner). On foot the screen shows 228 / 256 of the
   picture's width. more: that much further out still counts. */
static int on_screen(int x, int y, int more)
{
    const int dx = x - vw.x, dy = y - vw.y, z = (dx * vw.c + dy * vw.s) >> 14;
    return !vw.ok || (z > M(1) && iabs((dx * vw.s - dy * vw.c) >> 14) * FX < z * 53 + more * FX);
}
/* turn to that heading: a quarter of a turn takes a sixteenth of a second */
static void turn_to(int a, int dt)
{
    const int d = angdiff(a, pl.head >> 8), most = 4096 * 4 * dt / TICKS + 1;
    pl.head = (pl.head + Q8(clampi(d, -most, most))) & (Q8(4096) - 1);
}
/* LEFT and RIGHT turn the view (slowly at first, slower still on a target), with B they sidestep; UP and DOWN walk */
static __attribute__((noinline)) void free_walk(u16 keys, int dt, int *side, int *sp)
{
    const int lr = (keys & KEY_LEFT) ? 1 : (keys & KEY_RIGHT) ? -1 : 0, w = pl.weapon;
    int turn = 0;
    if (keys & KEY_B) *side = lr * Q8(M(2.6)); else turn = lr * (free_ped >= 0 || free_car >= 0 ? 750 : 1700);
    if (!turn || (turn ^ aim_turn) < 0) aim_turn = turn / 4;
    aim_turn = toward(aim_turn, turn, 2600 * dt / TICKS + 1);
    cam_ang = (cam_ang + aim_turn * dt / (TICKS / 256)) & (Q8(4096) - 1);
    *sp = (keys & KEY_UP) ? Q8(M(2.6)) : (keys & KEY_DOWN) ? -Q8(M(2.2)) : 0;
    foot_about = -1;
    free_find(w ? w_range[w] : M(4));
    const int c = icos(cam_ang >> 8), s = isin(cam_ang >> 8);
    int dx = ((c * M(25)) + s * aim_sh) >> 14, dy = ((s * M(25)) - c * aim_sh) >> 14;
    if (free_ped >= 0) { dx = (peds[free_ped].x >> 8) - plx(); dy = (peds[free_ped].y >> 8) - ply(); }
    turn_to(iatan2(dy, dx), dt);                         /* looking elsewhere when you take aim: you turn round quickly, you don't jump round */
    if (w && pl.aim_t < TICKS / 8) pl.aim_t = TICKS / 8;              /* the gun stays up */
}
static void walk(u16 keys, int dt)
{
    int side = 0, sp = 0;
    const int was = pl.head >> 8, duel = free_aim || ((fighting() || (shot_car >= 0 && pl.aim_t > 0)) && !(keys & KEY_B));
    if (free_aim) free_walk(keys, dt, &side, &sp);
    else if (duel) {                                          /* circle whoever or whatever you are shooting at (B: break away) */
        if (fighting()) { const Ped *q = &peds[lock_i]; shot_to = iatan2((q->y >> 8) - ply(), (q->x >> 8) - plx()); }
        turn_to(shot_to, dt); foot_about = -1;
        side = ((keys & KEY_LEFT) ? 1 : (keys & KEY_RIGHT) ? -1 : 0) * Q8(M(3.2));
        sp = (keys & KEY_UP) ? Q8(M(3.2)) : (keys & KEY_DOWN) ? -Q8(M(2.2)) : 0;
    } else {
        const int to = foot_dir(keys);
        if (to >= 0) {
            const int d = angdiff(to, pl.head >> 8), most = iabs(d) * 256, least = 4000 * dt / TICKS * 256;
            int da = most / 64 * clampi(dt * 15 * 64 / TICKS, 1, 64);      /* quick, and easing out */
            if (da < least) da = least;
            if (da > most) da = most;
            pl.head = (pl.head + (d < 0 ? -da : da)) & (Q8(4096) - 1);
            sp = (keys & KEY_B) && !(pl.aim_t > 0 && pl.weapon) ? Q8(M(6)) : Q8(M(3.8));       /* nobody sprints with a gun up */
            if (iabs(d) > 700) sp /= 4;                  /* turning on your heel comes first */
        }
    }
    /* v3.17: speed has a sideways part too (foot_s, to the left). When the body turns to or from a target he keeps going the way he
       went and his legs bring him round: it used to turn with the body, so he shot off backwards. */
    if (duel || foot_s || foot_v < 0) {
        const int d = ((pl.head >> 8) - was) & 4095, c = icos(d) >> 4, s = isin(d) >> 4, f = foot_v >> 4, l = foot_s >> 4;
        foot_v = (f * c + l * s) >> 6; foot_s = (l * c - f * s) >> 6;
    }
    if (side && sp) { side = side * 3 / 4; sp = sp * 3 / 4; }
    const int more = Q8(M(1)) / 64 * (dt >> 2) / (TICKS / 256) + 1;
    foot_v = toward(foot_v, sp, more * (iabs(sp) > iabs(foot_v) ? 24 : 34));
    foot_s = toward(foot_s, side, more * (iabs(side) > iabs(foot_s) ? 24 : 34));
    sp = foot_v; side = foot_s;
    pl.moving = sp != 0 || side != 0;
    pl.running = sp > Q8(M(2.8));
    int dist = (sp / 64) * dt / (TICKS / 64);
    int a = pl.head >> 8;
    pl.x += (dist * icos(a)) >> 14;
    pl.y += (dist * isin(a)) >> 14;
    int adist = iabs(dist);
    if (side) {                                          /* left of the heading is (-s, c) */
        int sd = (side / 64) * dt / (TICKS / 64);
        pl.x -= (sd * isin(a)) >> 14; pl.y += (sd * icos(a)) >> 14;
        adist = dist_approx(adist, sd);
    }
    if (stepping()) pl.phase += (leg_way() == 2 ? -adist : adist) * 512 / Q8(M(1.8));       /* mh_legs.py STRIDE */
    else if (sp >= 0) pl.phase += adist * 512 / (pl.running ? Q8(M(2.85)) : Q8(M(1.4)));
    else pl.phase -= adist * 512 / Q8(M(1.2));
    if (knock_x | knock_y) {
        pl.x += knock_x / 64 * dt / (TICKS / 64); pl.y += knock_y / 64 * dt / (TICKS / 64);
        int k = dist_approx(knock_x >> 8, knock_y >> 8), d = M(14) * dt / TICKS + 1;
        if (k <= d) knock_x = knock_y = 0; else { knock_x -= knock_x / k * d; knock_y -= knock_y / k * d; }
    }
    int pushed = 0;
    int x = plx(), y = ply();                            /* pushes are added in fine steps: whole ones slid you along the wall */
    if (world_collide(&x, &y, M(0.4))) { pl.x += push_x; pl.y += push_y; pushed = 1; }
    if (pl.hurt_cd > 0) pl.hurt_cd -= dt;
    /* v3.2: held in a corner by a car that stands there: climb over it */
    EWRAM_BSS static int held, climb, hx, hy;
    int touch = 0, over = 0;
    if (climb > 0) climb -= dt;
    for (int k = 0; k < n_near; k++) {
        Car *c = &cars[near_cars[k]];
        int ox, oy;
        if (!point_vs_car(c, plx(), ply(), M(0.4), &ox, &oy)) continue;
        touch = 1;
        if (climb > 0 && iabs(c->speed) < Q8(M(3))) { over = 1; continue; }
        pl.x += push_x; pl.y += push_y;
        int vx, vy; car_vel(c, &vx, &vy);
        int hit = dist_approx(vx, vy) >> 12;                 /* m/s */
        if (hit >= 6 && pl.hurt_cd <= 0) {
            if (c->ai == AI_RIVAL) c->rev = 420;             /* he backs off for another run: your moment to shoot */
            player_hurt(clampi(hit + 2, 8, 36));             /* v3.2: by how fast it was going (was 20 for any knock) */ pl.hurt_cd = TICKS * 3 / 2; g_snd.hit = 1;
            knock_x = clampi(vx * 3 / 4, -Q8(M(9)), Q8(M(9))); knock_y = clampi(vy * 3 / 4, -Q8(M(9)), Q8(M(9)));
            foot_v = 0; jolt(3);
        }
        x = plx(); y = ply();                            /* a car must not push you through a wall */
        if (world_collide(&x, &y, M(0.4))) { pl.x += push_x; pl.y += push_y; }
    }
    {   /* never left inside a wall by two pushes: back to the last clear place */
        EWRAM_BSS static int ok_x, ok_y;
        if ((touch || pushed) && world_point_blocked(plx(), ply(), 0)) { if (dist_approx((pl.x - ok_x) >> 8, (pl.y - ok_y) >> 8) < M(3)) { pl.x = ok_x; pl.y = ok_y; } }
        else { ok_x = pl.x; ok_y = pl.y; }
    }
    if (over) { if (climb < TICKS / 4) climb = TICKS / 4; if ((foot_lift += dt >> 8) > M(1.1)) foot_lift = M(1.1); }      /* stay up until you are across */
    else if ((foot_lift -= dt >> 8) < 0) foot_lift = 0;
    if (dist_approx(plx() - hx, ply() - hy) > M(1) || !(keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))) { hx = plx(); hy = ply(); held = 0; }
    else if (touch && !over && (held += dt) > TICKS * 7 / 10) { held = 0; climb = TICKS; }
}


/* rockets: real projectiles. A direct hit sets the car ablaze at once; the blast does the rest */
#define MAX_ROCKETS 3
typedef struct { int x, y, vx, vy; s16 life, h; u8 active; } Rocket;      /* x,y q8 units; v q8 units/s */
EWRAM_BSS static Rocket rockets[MAX_ROCKETS];
static int point_vs_car(const Car *c, int x, int y, int pad, int *ox, int *oy);
static void rocket_fire(int head)
{
    for (int i = 0; i < MAX_ROCKETS; i++) {
        Rocket *r = &rockets[i];
        if (r->active) continue;
        int c = icos(head), sn = isin(head);
        r->x = pl.x + Q8((c * M(1.2) + sn * M(0.17)) >> 14); r->y = pl.y + Q8((sn * M(1.2) - c * M(0.17)) >> 14);      /* out of the tube on the right shoulder */
        r->vx = (c * M(32)) >> 6; r->vy = (sn * M(32)) >> 6;              /* 32 m/s (42 before v3.16.1), q8 (no int overflow) */
        r->life = (s16)(TICKS * 21 / 8 >> 6); r->h = M(1.5); r->active = 1;
        return;
    }
}
static void car_damage(Car *c, int d, int by_player);
static void explode_at(int x, int y, Car *src);
static int cop_nearby(int range);
static __attribute__((noinline)) void update_rockets(int dt)
{
    for (int i = 0; i < MAX_ROCKETS; i++) {
        Rocket *r = &rockets[i];
        if (!r->active) continue;
        r->life -= dt >> 6;
        /* move in steps of about 0.6 m so it can't skip through a car */
        int dist = dist_approx(r->vx >> 8, r->vy >> 8) * dt / TICKS;          /* units this frame */
        int n = dist / M(0.6) + 1, hit = r->life <= 0;
        Car *hc = 0;
        for (int k = 0; k < n && !hit; k++) {
            r->x += (r->vx >> 6) * dt / (TICKS >> 6) / n; r->y += (r->vy >> 6) * dt / (TICKS >> 6) / n;
            int x = r->x >> 8, y = r->y >> 8;
            if (world_point_blocked(x, y, M(0.2))) { hit = 1; break; }
            for (int j = 0; j < ncars; j++) {
                Car *c = &cars[j];
                if (!c->active || j == pl.in_car) continue;
                int ox, oy;
                if (point_vs_car(c, x, y, M(0.2), &ox, &oy)) { hit = 1; hc = c; break; }
            }
            for (int j = 0; j < MAX_PEDS && !hit; j++) {
                const Ped *p = &peds[j];
                if (p->active && !p->down && dist_approx((p->x >> 8) - x, (p->y >> 8) - y) < M(0.7)) hit = 1;
            }
        }
        if (!hit) continue;
        r->active = 0;
        if (hc && !IS_WRECK(hc)) car_damage(hc, 1000, 1);          /* direct hit: burning, about to go up */
        explode_at(r->x >> 8, r->y >> 8, hc);
        if (cop_nearby(M(35))) crime(2);
    }
}

static void hit_ped(Ped *p, int dmg, int aimang)
{
    if (p == &peds[PED_ACTOR]) return;
    p->hp -= dmg;
    int vx = (icos(aimang) >> 4) * 256, vy = (isin(aimang) >> 4) * 256;
    if (dmg >= 70) { vx += vx >> 1; vy += vy >> 1; }
    if (p->hp <= 0) kill_ped(p, vx, vy, 1, 0);
    else {
        spray_blood(p->x >> 8, p->y >> 8, vx, vy, BLOOD_CUT);
        /* reel back from the hit: a short stagger, during which they neither run nor shoot */
        p->stun = dmg >= 45 ? 72 : 44;
        p->rang = iabs(angdiff(aimang, p->head >> 8)) > 1024 ? 3584 : 512;
        int kx = (p->x >> 8) + ((icos(aimang) * (dmg >= 45 ? 5 : 2)) >> 14), ky = (p->y >> 8) + ((isin(aimang) * (dmg >= 45 ? 5 : 2)) >> 14);
        world_collide(&kx, &ky, M(0.35));
        p->x = Q8(kx); p->y = Q8(ky);
        ouch(p);
        if (p->type == P_CIV) { p->state = S_FLEE; p->timer = 10 * 256; p->fx = plx(); p->fy = ply(); }
        else if (p->type == P_COP) { p->state = S_CHASE; crime(2); }
        else if (p->type == P_TARGET) { p->state = S_FLEE; p->timer = 20 * 256; p->fx = plx(); p->fy = ply(); }
        else p->state = S_CHASE;
    }
}

/* v2.26: where a shot that hits nobody lands: a spark and a puff of dust on the wall, a splash on water */
static __attribute__((noinline)) void bullet_impact(int ang, int range)
{
    int a = (ang + (int)(rnd() % 41) - 20) & 4095, c = icos(a), s = isin(a);
    int x = plx(), y = ply();
    for (int leg = 0; leg < 3 && range > M(1); leg++) {
        int n = (range - M(1)) / M(0.5) + 1; if (n > 36) n = 36;
        int k = world_first_blocked(x, y, -c, -s, n, 0);
        int t = M(1) + (k < n ? k : n - 1) * M(0.5);
        x += (c * t) >> 14; y += (s * t) >> 14; range -= t;
        if (k == n) continue;
        if (ground_mat(x, y) == TM_WATER) { add_puff(x, y, 0); return; }
        x -= (c * M(0.6)) >> 14; y -= (s * M(0.6)) >> 14;             /* in front of the wall */
        int h = M(0.55) + (int)(rnd() & 15);
        if (pl.weapon != 2 || !(pl.ammo[2] & 3)) add_puff(x, y, h);     /* the SMG would bury the wall in smoke */
        for (int i = 0; i < MAX_FLASH; i++) if (flashes[i].t <= 0) {
            flashes[i].x = x; flashes[i].y = y; flashes[i].h = h; flashes[i].t = 20; flashes[i].who = 0; break;
        }
        return;
    }
}

/* Who would a shot go to? Best first: near and close to where you face (cone), never through a building. */
static __attribute__((noinline)) void pick_targets(int range, int cone, int hostile, int cand[3])
{
    int cs[3] = { 0x7fffffff, 0x7fffffff, 0x7fffffff };
    int ph = pl.head >> 8;
    cand[0] = cand[1] = cand[2] = -1;
    for (int i = 0; i < PED_ACTOR; i++) {
        const Ped *p = &peds[i];
        if (!p->active || p->down) continue;
        int bad = p->crim || p->type == P_TARGET || (p->type != P_CIV && p->state == S_CHASE);
        if (hostile && !bad) continue;
        int dx = (p->x >> 8) - plx(), dy = (p->y >> 8) - ply();
        int d = dist_approx(dx, dy);
        if (d > range) continue;
        int ad = iabs(angdiff(iatan2(dy, dx), ph));
        if (ad > cone && !(bad && d < M(22))) continue;     /* attackers close by count whichever way you face: you turn to them */
        if (!on_screen(p->x >> 8, p->y >> 8, 0)) continue;  /* but never what you can't see */
        int score = d + ad * 4 - (bad ? M(8) : 0);          /* whoever is after you comes before a passer-by */
        if (score >= cs[2] || wall_between(plx(), ply(), p->x >> 8, p->y >> 8)) continue;
        for (int k = 0; k < 3; k++) if (score < cs[k]) {
            for (int m = 2; m > k; m--) { cs[m] = cs[m - 1]; cand[m] = cand[m - 1]; }
            cs[k] = score; cand[k] = i; break;
        }
    }
}

/* Keep the target while you keep attacking; otherwise show which attacker your gun would pick. */
static __attribute__((noinline)) void update_lock(int trig)
{
    int w = pl.weapon, range = w ? w_range[w] : M(4);
    if (w == W_ROCKET || (free_aim && w)) { lock_i = -1; return; }
    if (lock_i >= 0) {
        const Ped *p = &peds[lock_i];
        if (!p->active || p->down || dist_approx((p->x >> 8) - plx(), (p->y >> 8) - ply()) > range + M(3) ||
            !on_screen(p->x >> 8, p->y >> 8, M(1)) ||
            ((frame_no & 7) == 0 && wall_between(plx(), ply(), p->x >> 8, p->y >> 8))) lock_i = -1;
        else if (pl.aim_t > 0) return;
    }
    if (trig || !(frame_no & 7)) {
        int c[3]; pick_targets(range, w == 3 ? 380 : w ? 560 : 700, !trig, c);
        lock_i = c[0];
    }
}

/* Fists: step in and hit; every third punch in a row lands harder. */
static __attribute__((noinline)) void punch(void)
{
    if (pl.aim_t <= 0) punch_n = 0;
    pl.fire_cd = TICKS * 36 / 100; pl.aim_t = TICKS * 7 / 10; punch_t = TICKS * 16 / 100; punch_n++;
    if (lock_i < 0) return;
    Ped *p = &peds[lock_i];
    int dx = (p->x >> 8) - plx(), dy = (p->y >> 8) - ply(), d = dist_approx(dx, dy), a = iatan2(dy, dx);
    pl.head = Q8(a);
    int step = clampi(d - M(1), 0, M(0.8));
    int nx = plx() + ((icos(a) * step) >> 14), ny = ply() + ((isin(a) * step) >> 14);
    world_collide(&nx, &ny, M(0.4));
    pl.x = Q8(nx); pl.y = Q8(ny);
    if (d - step > M(1.5)) return;                              /* swung short */
    int hard = punch_n % 3 == 0;
    if (cop_nearby(M(25)) && p->type == P_CIV && !p->crim) crime(1);
    hit_ped(p, hard ? 50 : 25, a);
    if (hard) jolt(2);
}

static void player_fire(u16 keys, u16 pressed, int dt)
{
#ifdef DEBUG_FIGHT                             /* test builds: always two people to fight (1 guards, 2 passers-by) */
    for (int i = PED_CREW0; i < PED_CREW0 + 2; i++) if (!peds[i].active || (peds[i].down && !peds[i].rag && peds[i].timer < 28 * 256)) {
        Ped *p = &peds[i]; int k = (i & 1) ? 1 : -1, a_ = ((cam_ang >> 8) + k * 160) & 4095, r_ = DEBUG_FIGHT == 1 ? M(9) : M(3);
        *p = (Ped){ 0 }; p->x = pl.x + Q8((icos(a_) * r_) >> 14); p->y = pl.y + Q8((isin(a_) * r_) >> 14);
        p->active = 1; p->hp = 100; p->cd = 200; p->tgt = -1; p->model = civ_models[i % NCIV_MODELS]; p->head = Q8((a_ + 2048) & 4095);
        p->type = DEBUG_FIGHT == 1 ? P_GUARD : P_CIV; p->state = DEBUG_FIGHT == 1 ? S_CHASE : S_IDLE; p->speed = Q8(M(1.3));
    }
#endif
    if (pl.fire_cd > 0) pl.fire_cd -= dt;
    if (pl.aim_t > 0) pl.aim_t -= dt; else shot_car = -1;
    if (punch_t > 0) punch_t -= dt;
    /* the trigger counts from a press made here, not from a button still held after a menu or a talk */
    static int trig; static u32 last;
    if ((u32)frame_no - last > 1) { trig = 0; lock_i = -1; }
    last = (u32)frame_no;
    if (pressed & KEY_A) trig = 1; else if (!(keys & KEY_A)) trig = 0;
    if (pressed & KEY_L) {                      /* cycle owned weapons */
        for (int k = 1; k <= NWEAP; k++) {
            int w = (pl.weapon + k) % NWEAP;
            if (w == 0 || (((pl.owned >> (w - 1)) & 1) && pl.ammo[w] > 0)) { if (w != pl.weapon) g_snd.sfx |= SFX_SWAP; pl.weapon = (u8)w; break; }
        }
    }
    int w = pl.weapon;
    update_lock(trig);
    if (!trig || pl.fire_cd > 0) return;                   /* v2.28: every gun keeps firing while A is held */
    if (w == 0) { punch(); return; }
    if (pl.ammo[w] <= 0) {                                 /* empty: on to the best gun that still has rounds */
        static const u8 best[4] = { 4, 3, 2, 1 };
        pl.weapon = 0; g_snd.sfx |= SFX_DRY; pl.fire_cd = TICKS / 4;
        for (int k = 0; k < 4; k++) if (((pl.owned >> (best[k] - 1)) & 1) && pl.ammo[best[k]] > 0) { pl.weapon = best[k]; break; }
        return;
    }
    pl.fire_cd = w_rate[w];
    pl.ammo[w]--;
    pl.aim_t = TICKS / 2;
    if (w == W_ROCKET) {                                        /* aim at the nearest car ahead, else straight on */
        int ph = pl.head >> 8, aim = ph, bd = M(80);
        shot_car = -1;
        if (!free_aim) for (int i = 0; i < ncars; i++) {
            const Car *c = &cars[i];
            if (!c->active || IS_WRECK(c)) continue;
            int dx = (c->x >> 8) - plx(), dy = (c->y >> 8) - ply(), d = dist_approx(dx, dy);
            if (d >= bd || d < M(3)) continue;
            int a = iatan2(dy, dx);
            if (iabs(angdiff(a, ph)) > 400 || !on_screen(c->x >> 8, c->y >> 8, 0) || wall_between(plx(), ply(), c->x >> 8, c->y >> 8)) continue;
            bd = d; aim = a; shot_car = i;
        }
        shot_to = aim;
        rocket_fire(aim);
        muzzle(1, W_ROCKET);
        g_snd.shot = 6; g_snd.shot_vol = 64; g_snd.sfx |= SFX_LAUNCH;
        panic(plx(), ply(), M(50));
        return;
    }
    int range = w_range[w];
    int ph = pl.head >> 8;
    int cand[3] = { free_aim ? free_ped : lock_i, -1, -1 };
    if (w == 3) {                                          /* the shotgun also catches people beside the target */
        int c[3], n = 1; pick_targets(range, 380, 0, c);
        for (int k = 0; k < 3 && n < 3; k++) if (c[k] >= 0 && c[k] != cand[0]) cand[n++] = c[k];
        if (cand[0] < 0 && !free_aim) { cand[0] = cand[1]; cand[1] = cand[2]; cand[2] = -1; }
    }
    if (w >= 3) jolt(w == 3 ? 3 : 2);                      /* the big guns kick */
    int aimang = ph;
    if (cand[0] >= 0) {
        Ped *p = &peds[cand[0]];
        aimang = iatan2((p->y >> 8) - ply(), (p->x >> 8) - plx());
        shot_to = aimang;                              /* walk() turns him there */
        int nt = w == 3 ? 3 : 1;                       /* the shotgun's spread can drop a small group */
        for (int k = 0; k < nt && cand[k] >= 0; k++) {
            Ped *q = &peds[cand[k]];
            int d = dist_approx((q->x >> 8) - plx(), (q->y >> 8) - ply());
            int chance = w == 4 || free_aim ? 97 : d < M(12) ? 95 : 78;
            int dmg = w_dmg[w];
            if (w == 3) { dmg = d < M(6) ? 100 : d < M(10) ? 70 : 40; if (k) chance = 70; }
            if ((int)(rnd() % 100) < chance) hit_ped(q, dmg, aimang);
            else if (!k) bullet_impact(aimang, range);
        }
    }
    else {                                              /* nobody in the sights: shoot the nearest car ahead */
        static const s16 car_dmg[NWEAP] = { 0, 70, 30, 160, 130, 0 };
        int bc = free_aim ? free_car : -1, bd = 0x7fffffff;
        if (!free_aim) for (int i = 0; i < ncars; i++) {
            Car *c = &cars[i];
            if (!c->active || IS_WRECK(c)) continue;
            int dx = (c->x >> 8) - plx(), dy = (c->y >> 8) - ply();
            int d = dist_approx(dx, dy);
            if (d > range || d < M(1.5)) continue;
            if (iabs(angdiff(iatan2(dy, dx), ph)) > 300 || !on_screen(c->x >> 8, c->y >> 8, 0) || wall_between(plx(), ply(), c->x >> 8, c->y >> 8)) continue;
            if (d < bd) { bd = d; bc = i; }
        }
        shot_car = bc;
        if (bc >= 0) {
            Car *c = &cars[bc];
            aimang = iatan2((c->y >> 8) - ply(), (c->x >> 8) - plx());
            shot_to = aimang;
            car_damage(c, car_dmg[w], 1);
            if (c->police) crime(2); else if (c->ai == AI_TRAFFIC && cop_nearby(M(25))) crime(1);
            g_snd.hit = 1; g_snd.sfx |= SFX_RICOCHET;              /* bullet on sheet metal */
        } else {
            bullet_impact(ph, range);
            if ((rnd() & 3) == 0) g_snd.sfx |= SFX_RICOCHET;   /* a miss whines off a wall */
        }
    }
    muzzle(1, w);
    st.shots++;
    g_snd.shot = w; g_snd.shot_vol = 64;
    if (w == 3) g_snd.sfx |= SFX_PUMP; else if (w == 4) g_snd.sfx |= SFX_BOLT; else if (w == 1) g_snd.sfx |= SFX_SHELL;
    panic(plx(), ply(), w == 1 ? M(35) : M(50));
    if (wanted < 2 && !job_fight() && cop_nearby(M(25))) crime(1);     /* v3.2: gunfire alone makes two stars at most, and a job's own fight is heard when it is over (job_noise) */
}

/* a carjacked driver is pulled out on the driver's side and runs (or sometimes squares up) */
static void eject_driver(Car *c, int ex, int ey, int model)          /* where and who, or 0: beside the car, anybody */
{
    int slot = -1, far = -1;
    for (int i = 0; i < PED_CIV_END; i++) {
        if (!peds[i].active) { slot = i; break; }
        int d = dist_approx((peds[i].x >> 8) - plx(), (peds[i].y >> 8) - ply());
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return;
    Ped *p = &peds[slot];
    int a = c->head >> 8;
    if (!ex) { ex = (c->x >> 8) + ((isin(a) * M(1.9)) >> 14); ey = (c->y >> 8) - ((icos(a) * M(1.9)) >> 14); }
    if (world_point_blocked(ex, ey, M(0.4))) { ex = (c->x >> 8) - ((isin(a) * M(1.9)) >> 14); ey = (c->y >> 8) + ((icos(a) * M(1.9)) >> 14); }
    p->x = Q8(ex); p->y = Q8(ey); p->head = Q8(a + 1024);
    p->active = 1; p->down = 0; p->hp = 100; p->cd = 0; p->rag = 0; p->crim = 0; p->tgt = -1;
    p->type = P_CIV; p->model = (u16)(model ? model : civ_models[rnd() % NCIV_MODELS]);
    p->speed = Q8(M(1.3)); p->phase = rnd() & 511;
    p->bx = ex >> 10; p->by = ey >> 10;
    p->state = S_FLEE; p->timer = 8 * 256; p->fx = model ? c->x >> 8 : plx(); p->fy = model ? c->y >> 8 : ply();      /* pulled out at the door: off to the side, not into the camera */
    static const char *const shouts[4] = { "HEY! THAT'S MY CAR!", "NOT AGAIN!", "SOMEBODY CALL THE COPS!", "TAKE IT, JUST DON'T HURT ME!" };
    if (!speak(VOICE_JACK, is_woman(p->model), ex, ey, SAY_URGENT) && !g_snd.sfx_vol) msg(shouts[rnd() & 3], "", 2);      /* with the sound off, in writing */
}

static int near_car(void);
static void toggle_car(void)
{
    if (pl.in_car >= 0) {
        Car *c = &cars[pl.in_car];
        if ((c->speed > Q8(M(3)) || c->speed < -Q8(M(3))) && c->dmg < CAR_FIRE) return;   /* bail out of a burning car at any speed */
        int ex, ey;
        if (!step_out(c, &ex, &ey)) return;
        c->speed = 0; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->vx = c->vy = 0;
        pl.x = Q8(ex); pl.y = Q8(ey); pl.head = c->head;
        pl.in_car = -1; foot_stop();
        g_snd.door = 1;
    } else {
        const int best = near_car();
        if (best >= 0) {
            Car *c = &cars[best];
            if (c->ai == AI_TRAFFIC && cop_nearby(M(30))) crime(1);     /* carjacking in front of cops */
            if (c->police) crime(2);
            if (c->ai == AI_TRAFFIC || c->ai == AI_RIVAL) eject_driver(c, 0, 0, 0);
            pl.in_car = best; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->kx; c->vy = c->ky; c->kx = c->ky = 0; c->crew = 0;
            g_snd.door = 1; g_snd.sfx |= SFX_START;
            radio_show();
        }
    }
}

/* ------------------------------------------------------------ cats */
/* A few street cats near the player. They live on the sidewalk loop around a block (like the
   pedestrians, so they never walk into walls): wander, sit, bolt from runners and cars, and
   meow when you walk up to them. Nothing ever hurts them. */
#define MAX_CATS 5
#define CAT_A M(14.3)                    /* sidewalk loop: square from (A, A) to (B, B) in the block */
#define CAT_B M(61.7)
#define CAT_SIDE (CAT_B - CAT_A)
enum { CAT_WALK, CAT_SIT, CAT_RUN };
typedef struct { int s; int x, y, head, phase; s16 timer, meow_cd; u8 active, bx, by, state, coat; s8 dir;
#ifdef NEWMAP
    int ax, ay, len; s16 ux, uy;     /* new map: a straight stretch of sidewalk from (ax, ay) along (ux, uy) (Q14), len units */
#endif
} StreetCat;
EWRAM_BSS static StreetCat street_cats[MAX_CATS];

static void cat_place(StreetCat *c)
{
#ifdef NEWMAP
    {   int t = c->s >> 8;
        c->x = c->ax + ((c->ux * t) >> 14); c->y = c->ay + ((c->uy * t) >> 14);
        int h = iatan2(c->uy, c->ux);
        if (c->state != CAT_SIT) c->head = c->dir > 0 ? h : (h + 2048) & 4095;
        return;
    }
#endif
    int s = c->s >> 8, side = s / CAT_SIDE, t = s - side * CAT_SIDE;
    int ox = c->bx * 1024, oy = c->by * 1024, x, y, h;
    switch (side & 3) {
    case 0: x = CAT_A + t; y = CAT_A; h = 0; break;
    case 1: x = CAT_B; y = CAT_A + t; h = 1024; break;
    case 2: x = CAT_B - t; y = CAT_B; h = 2048; break;
    default: x = CAT_A; y = CAT_B - t; h = 3072; break;
    }
    c->x = ox + x; c->y = oy + y;
    if (c->state != CAT_SIT) c->head = c->dir > 0 ? h : (h + 2048) & 4095;
}

static void cat_spawn(StreetCat *c)
{
#ifdef NEWMAP
    c->active = 0;
    for (int tries = 0; tries < 8; tries++) {           /* the outer half of a sidewalk, 25-60 m away, clear of junctions */
        int a = rnd() & 4095, r = M(rndr(25, 60));
        int x = plx() + ((icos(a) * r) >> 14), y = ply() + ((isin(a) * r) >> 14);
        if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) continue;
        const NmChunk *ch = &nm_crec[nm_ctab[(y >> 10) * NM_NC + (x >> 10)]];
        if (!ch->n) continue;
        int si = nm_refs[ch->list + rnd() % ch->n];
        const NmSegRef *rf = &nm_segref[si];
        if (rf->e == 0xFFFF) continue;
        const NmEdge *e = &nm_nedges[rf->e];
        if (e->cls == NM_C_HIGHWAY) continue;
        const NmPt *P = nm_npts + e->p0;
        int j = rf->k - 1; if (j < 0) j = 0; if (j > e->n - 2) j = e->n - 2;
        int dx = P[j + 1].x - P[j].x, dy = P[j + 1].y - P[j].y, L = dist_approx(dx, dy);
        if (L < M(28)) continue;
        int ux = (dx << 14) / L, uy = (dy << 14) / L, off = e->w8 * 2 + M(2.4);
        if (rnd() & 1) off = -off;
        int ax = P[j].x + ((ux * M(9) - uy * off) >> 14), ay = P[j].y + ((uy * M(9) + ux * off) >> 14), len = L - M(18);
        if (world_point_blocked(ax, ay, M(0.4)) || world_point_blocked(ax + ((ux * len) >> 14), ay + ((uy * len) >> 14), M(0.4))) continue;
        c->ax = ax; c->ay = ay; c->ux = (s16)ux; c->uy = (s16)uy; c->len = len;
        c->s = rndr(0, len) << 8;
        c->dir = (rnd() & 1) ? 1 : -1; c->state = CAT_SIT; c->timer = (s16)(rnd() % 6 + 2) * 64;
        c->head = (int)(rnd() & 4095);
        cat_place(c);
        if (dist_approx(c->x - plx(), c->y - ply()) < M(22)) continue;
        c->coat = (u8)(rnd() % 3); c->phase = 0; c->meow_cd = 0; c->active = 1;
        return;
    }
    return;
#endif
    int pbx = plx() >> 10, pby = ply() >> 10;
    for (int tries = 0; tries < 8; tries++) {
        c->bx = (u8)clampi(pbx + (int)(rnd() % 3) - 1, 0, NB - 1); c->by = (u8)clampi(pby + (int)(rnd() % 3) - 1, 0, NB - 1);
        c->s = (int)(rnd() % (4 * CAT_SIDE)) << 8;
        c->dir = (rnd() & 1) ? 1 : -1; c->state = CAT_SIT; c->timer = (s16)(rnd() % 6 + 2) * 64;
        c->head = (int)(rnd() & 4095);
        cat_place(c);
        if (dist_approx(c->x - plx(), c->y - ply()) > M(22)) break;
    }
    c->coat = (u8)(rnd() % 3); c->phase = 0; c->meow_cd = 0; c->active = 1;
}

/* The proximity grid already covers 4.5 m on either side of each car.
   Expand the cat's query by the remaining 3.5 m on each axis. */
FAST_CODE(2) static int cat_car(int x, int y)
{
    unsigned mask = (1u << (((x-M(3.5))>>8)&15)) | (1u << (((x+M(3.5))>>8)&15));
    if (!((car_cells[((y-M(3.5))>>8)&15] | car_cells[((y+M(3.5))>>8)&15]) & mask)) return -1;
    u32 bias = (128u-(u32)x) + ((128u-(u32)y)<<16);
    for (int k = 0; k < n_near; k++) {
        if ((car_xy[k] + bias) & 0xff00ff00u) continue;
        const Car *v = &cars[near_cars[k]];
        if (dist_approx((v->x>>8)-x, (v->y>>8)-y) >= M(8)) continue;
        int vx, vy; car_vel(v, &vx, &vy);
        if (dist_approx(vx>>8, vy>>8) >= M(2)) return near_cars[k];
    }
    return -1;
}

static __attribute__((noinline)) void update_cats(int dt)
{
#ifdef NEWMAP
    const int in_town = 1;
#else
    const int in_town = plx() > 0 && ply() > 0 && plx() < NB * 1024 && ply() < NB * 1024;
#endif
    const int px = plx(), py = ply();
    for (int i = 0; i < MAX_CATS; i++) {
        StreetCat *c = &street_cats[i];
        const int pd = dist_approx(c->x - px, c->y - py);
        if (!c->active || pd > M(90)) {
            if (in_town) cat_spawn(c); else c->active = 0;
            continue;
        }
        int ticks = dt >> 8;                                    /* timers count 1/64 s */
        if (c->meow_cd > 0) c->meow_cd -= ticks;
        /* threats: a car moving nearby, or the player running at it */
        int threat = 0, tx = 0, ty = 0;
        if (pl.in_car < 0 && pd < M(4) && pl.running) { threat = 1; tx = px; ty = py; }
        if (!threat && c->state != CAT_RUN) {
            int car = cat_car(c->x, c->y);
            if (car >= 0) { threat = 1; tx = cars[car].x >> 8; ty = cars[car].y >> 8; }
        }
        if (threat && c->state != CAT_RUN) {
            /* bolt along the sidewalk, whichever way leads away */
            int s0 = c->s, best = 1, bd = -1;
            for (int d = -1; d <= 1; d += 2) {
                c->s = s0 + d * Q8(M(2)); c->dir = (s8)d; cat_place(c);
                int dd = dist_approx(c->x - tx, c->y - ty);
                if (dd > bd) { bd = dd; best = d; }
            }
            c->s = s0; c->dir = (s8)best; c->state = CAT_RUN; c->timer = 100 + (int)(rnd() % 60);
        } else if (!threat && pl.in_car < 0 && pd < M(2.5) && !pl.running && c->state != CAT_RUN) {
            if (c->meow_cd <= 0) { g_snd.sfx |= SFX_MEOW; c->meow_cd = 64 * 6; }   /* friendly mew, then sits and looks at you */
            c->state = CAT_SIT; c->timer = 64 * 3;
            c->head = iatan2(py - c->y, px - c->x);
        }
        c->timer -= ticks;
        if (c->timer <= 0) {
            if (c->state == CAT_SIT) { c->state = CAT_WALK; c->dir = (rnd() & 1) ? 1 : -1; c->timer = (s16)(64 * (3 + rnd() % 6)); }
            else { c->state = CAT_SIT; c->timer = (s16)(64 * (2 + rnd() % 7)); }
        }
        if (c->state != CAT_SIT) {
            int speed = c->state == CAT_RUN ? Q8(M(4.5)) : Q8(M(0.6));      /* q8 units per second */
            int step = (speed >> 6) * dt / (TICKS >> 6);
            c->s += c->dir * step;
#ifdef NEWMAP
            if (c->s < 0) { c->s = 0; c->dir = 1; }               /* the end of its stretch: turn round */
            else if (c->s > Q8(c->len)) { c->s = Q8(c->len); c->dir = -1; }
#else
            const int loop = Q8(4 * CAT_SIDE);
            if (c->s < 0) c->s += loop; else if (c->s >= loop) c->s -= loop;
#endif
            c->phase += step;
            cat_place(c);
        }
    }
}

/* ------------------------------------------------------------ pickups */
static void pk_index(void);
static int pk_taken;                       /* listed pickups waiting to come back */
static void setup_pickups(void)
{
    /* block x, block y, type (0 pistol 1 SMG 2 health 3 shotgun 4 rifle); 9,y = out of town */
    static const s16 pos[NFIXED_PICKUPS][3] = {
        {3,3,0}, {5,4,2}, {2,5,1}, {4,6,0}, {6,3,1}, {1,2,2}, {6,6,2}, {2,2,0}, {5,1,1}, {3,6,2},
        {0,0,3}, {7,7,3}, {4,1,3}, {1,6,4}, {6,0,4}, {7,4,0}, {0,4,1}, {3,7,1}, {7,1,2}, {4,4,4},
        {0,7,0}, {5,6,3}, {2,0,2}, {6,5,0},
        /* v0.20: a second set, mostly guns; these sit on the far side of their block */
        {1,5,5}, {6,2,5}, {3,0,5}, {5,7,5},      /* rocket launchers; the first is a block from the Kings' corner */
        {6,4,0}, {3,1,1}, {0,1,3}, {4,5,4}, {5,7,0}, {2,1,1}, {3,2,3}, {1,3,4}, {0,6,1}, {1,0,4}, {4,2,0}, {6,7,3}, {5,5,1}, {7,6,4}, {1,4,3}, {1,5,0}, {4,0,1}, {3,4,4}, {4,3,2}, {7,3,2}, {2,7,0}, {3,5,3}, {2,4,1}, {4,7,2} };
#ifdef NEWMAP
    {   /* new map: on the sidewalk half way along about five streets in seven (never highways), the same every game:
           the land is 3x the old map's, so this keeps about as many pickups within reach */
        static const u8 wtype[16] = { 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5 };   /* pistols, SMGs, health; fewer long guns, rare rockets */
        u32 h = 0x9E3779B9u; int n = 0;
        const int ne = NM_LEN_NAV_EDGES / (int)sizeof(NmEdge);
        (void)pos;
        for (int ei = 0; ei < ne && n < MAX_PICKUPS; ei++) {
            const NmEdge *e = &nm_nedges[ei];
            h = h * 1664525u + 1013904223u;
            if (e->cls == NM_C_HIGHWAY || e->len < 40 || (h >> 24) % 7 > 4) continue;
            const NmPt *P = nm_npts + e->p0;
            int j = (e->n - 1) >> 1, dx = P[j + 1].x - P[j].x, dy = P[j + 1].y - P[j].y, L = dist_approx(dx, dy);
            if (L < M(4)) continue;
            int off = e->w8 * 2 + M(2); if ((h >> 20) & 1) off = -off;
            int x = (P[j].x + P[j + 1].x) / 2 - dy * off / L, y = (P[j].y + P[j + 1].y) / 2 + dx * off / L;
            if (world_point_blocked(x, y, M(0.6))) continue;
            pickups[n].x = x; pickups[n].y = y;
            pickups[n].type = wtype[(h >> 8) & 15]; pickups[n].avail = 1; pickups[n].timer = 0;
            n++;
        }
        for (; n < MAX_PICKUPS; n++) pickups[n].avail = 0, pickups[n].timer = 0x7fff, pickups[n].x = pickups[n].y = -M(500);
        pk_index(); pk_taken = 0;
        return;
    }
#endif
    for (int i = 0; i < NFIXED_PICKUPS; i++) {
        int x = pos[i][0] * 1024 + M(13.5), y = pos[i][1] * 1024 + M(30 + (i * 7) % 25);
        if (i >= 24) { x = pos[i][0] * 1024 + M(28 + (i * 11) % 24); y = pos[i][1] * 1024 + M(13.5); }   /* the cross street's sidewalk */
        for (int k = 0; k < 8 && world_point_blocked(x, y, M(0.6)); k++) { x += M(2); y += M(2); }   /* never inside a wall */
        pickups[i].x = x; pickups[i].y = y;
        pickups[i].type = (u8)pos[i][2]; pickups[i].avail = 1; pickups[i].timer = 0;
    }
    /* the rest of the city: about one block in three outside the Docks, weapons to suit the district */
    static const u8 dist_types[5][8] = {
        { 0, 1, 2, 0, 3, 2, 4, 1 },     /* docks (unused) */
        { 1, 2, 1, 0, 2, 4, 1, 3 },     /* downtown: SMGs and health */
        { 3, 4, 3, 2, 4, 1, 5, 3 },     /* industrial: shotguns and rifles */
        { 0, 2, 0, 2, 1, 0, 3, 2 },     /* the Heights: pistols and health */
        { 4, 5, 4, 2, 3, 4, 5, 2 },     /* Gull Island: rifles and rockets */
    };
    u32 h = 0x9E3779B9u;
    int n = NFIXED_PICKUPS;
    for (int by = 0; by < NB && n < MAX_PICKUPS; by++)
    for (int bx = 0; bx < NB && n < MAX_PICKUPS; bx++) {
        int d = city_district[by * NB + bx];
        h = h * 1664525u + 1013904223u;
        if ((bx < 8 && by < 8) || d == DI_RIVER || BLK_KIND(bx, by) == BK_WATER || (h >> 28) % 3) continue;
        int x = bx * 1024 + M(13.5), y = by * 1024 + M(20 + (h >> 8) % 36);
        if ((h >> 20) & 1) { x = bx * 1024 + M(20 + (h >> 12) % 36); y = by * 1024 + M(13.5); }   /* the cross street */
        for (int k = 0; k < 8 && world_point_blocked(x, y, M(0.6)); k++) { x += M(2); y += M(2); }
        pickups[n].x = x; pickups[n].y = y;
        pickups[n].type = dist_types[d < 5 ? d : 0][(h >> 4) & 7]; pickups[n].avail = 1; pickups[n].timer = 0;
        n++;
    }
    for (; n < MAX_PICKUPS; n++) pickups[n].avail = 0, pickups[n].timer = 0x7fff, pickups[n].x = pickups[n].y = -M(500);
    pk_index(); pk_taken = 0;
}

/* Pickups never move, so they are listed by city block once (pk_index) and the per-frame loops visit
   only the blocks in range. pk_near gathers the indices in ascending order, so every loop sees the
   pickups in exactly the order a scan of the whole array would. Unused slots (parked far outside the
   map) are left out: nothing can ever come within range of them. */
#ifdef NEWMAP
#define PKG NM_NC                                   /* pickups listed by 64 m chunk */
#else
#define PKG NB                                      /* pickups listed by city block */
#endif
EWRAM_BSS static pkix_t pk_idx[MAX_PICKUPS], pk_out[MAX_PICKUPS];
EWRAM_BSS static u16 pk_start[(PKG * PKG) + 1];
static int npk_out;
static void pk_index(void)
{
    extern u8 car_arena[]; u16 *const cnt = (u16 *)(void *)(car_arena + 16384);      /* (no car's picture is in there yet) */
    for (int b = 0; b <= (PKG * PKG); b++) cnt[b] = 0;
    npk_out = 0;
    for (int i = 0; i < MAX_PICKUPS; i++) {
        if (pickups[i].x == -M(500) && pickups[i].y == -M(500)) continue;
        int bx = pickups[i].x >> 10, by = pickups[i].y >> 10;
        if ((unsigned)bx < PKG && (unsigned)by < PKG) cnt[by * PKG + bx]++; else pk_out[npk_out++] = (pkix_t)i;
    }
    int at = 0;
    for (int b = 0; b < (PKG * PKG); b++) { pk_start[b] = (u16)at; at += cnt[b]; cnt[b] = pk_start[b]; }
    pk_start[(PKG * PKG)] = (u16)at;
    for (int i = 0; i < MAX_PICKUPS; i++) {
        if (pickups[i].x == -M(500) && pickups[i].y == -M(500)) continue;
        int bx = pickups[i].x >> 10, by = pickups[i].y >> 10;
        if ((unsigned)bx < PKG && (unsigned)by < PKG) pk_idx[cnt[by * PKG + bx]++] = (pkix_t)i;
    }
}
/* indices (ascending) of the listed pickups in the blocks within r units of (x, y), plus those outside the grid */
/* Gameplay, radar and scene pickup queries run consecutively and
   consume their results before the next one begins. */
EWRAM_BSS static pkix_t nearby_pickups[MAX_PICKUPS];
FAST_CODE(3) static int pk_near(int x, int y, int r, pkix_t *out)
{
    int bx0 = (x - r) >> 10, bx1 = (x + r) >> 10, by0 = (y - r) >> 10, by1 = (y + r) >> 10;
    if (bx0 < 0) bx0 = 0; if (by0 < 0) by0 = 0; if (bx1 > PKG - 1) bx1 = PKG - 1; if (by1 > PKG - 1) by1 = PKG - 1;
    int n = 0;
    for (int j = by0; j <= by1; j++)
        for (int k = pk_start[j * PKG + bx0], e = pk_start[j * PKG + bx1 + 1]; k < e; k++) {
            int v = pk_idx[k], m = n++;
            while (m > 0 && out[m - 1] > v) { out[m] = out[m - 1]; m--; }
            out[m] = (pkix_t)v;
        }
    for (int k = 0; k < npk_out; k++) {
        int v = pk_out[k], m = n++;
        while (m > 0 && out[m - 1] > v) { out[m] = out[m - 1]; m--; }
        out[m] = (pkix_t)v;
    }
    return n;
}
static __attribute__((noinline)) void update_pickups(int dt)
{
    if (!pk_taken && (pl.in_car >= 0 || pl.dead_t > 0)) return;
    u32 fresh[(MAX_PICKUPS + 31) / 32] = { 0 };    /* back this frame: not collectable until the next */
    if (pk_taken)
        for (int i = 0; i < MAX_PICKUPS; i++) {
            Pickup *k = &pickups[i];
            if (k->avail || (k->x == -M(500) && k->y == -M(500))) continue;
            k->timer -= dt >> 6; if (k->timer <= 0) { k->avail = 1; pk_taken--; fresh[i >> 5] |= 1u << (i & 31); }
        }
    if (pl.in_car >= 0 || pl.dead_t > 0) return;
    pkix_t *nearl = nearby_pickups; int nn = pk_near(plx(), ply(), M(2), nearl);
    for (int q = 0; q < nn; q++) {
        Pickup *k = &pickups[nearl[q]];
        if (!k->avail || (fresh[nearl[q] >> 5] >> (nearl[q] & 31) & 1)) continue;
        if (dist_approx(k->x - plx(), k->y - ply()) > M(1.6)) continue;
        pk_taken++;
        k->avail = 0; k->timer = 60 * 256;
        if (k->type == 0) { pl.owned |= 1; pl.ammo[1] += 36; pl.weapon = 1; msg("PISTOL", "", 2); }
        else if (k->type == 1) { pl.owned |= 2; pl.ammo[2] += 120; pl.weapon = 2; msg("SMG", "", 2); }
        else if (k->type == 3) { pl.owned |= 4; pl.ammo[3] += 16; pl.weapon = 3; msg("SHOTGUN", "", 2); }
        else if (k->type == 4) { pl.owned |= 8; pl.ammo[4] += 30; pl.weapon = 4; msg("RIFLE", "", 2); }
        else if (k->type == 5) { pl.owned |= 16; pl.ammo[5] += 5; pl.weapon = 5; msg("ROCKET LAUNCHER", "5 ROCKETS", 2); }
        else { pl.hp = 100; msg("HEALTH", "", 2); }
        g_snd.sfx |= SFX_PICKUP;
    }
}

/* ------------------------------------------------------------ story */
/* The story itself is in story/main.txt and story/side.txt; tools/make_story.py turns it into story_gen.h.
   cond: 0, or a choice's bit in story_flags: the page is only shown if it was made (with 128: was not). */
typedef struct { const char *who, *l1, *l2; u8 cond; } Page;
EWRAM_BSS static const Page *dlg; EWRAM_BSS static int dlg_n, dlg_i, dlg_t, dlg_full, dlg_then;      /* dlg_then: 1 = start mission */
#define NPAGES(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int gstate = 0;                        /* GS_* */
/* What you own and wear, saved with the game (v3.0). Bit k of homes: the safehouse of district k (NM_D_ order);
   bit k of fits: outfit k (outfits.h); bit i of biz: shop i pays you. */
#ifdef NEWMAP
#define SAFE0 NM_SAFE0
#else
#define SAFE0 1000                               /* the old map has no safehouses: its garage opens anywhere */
#endif
EWRAM_BSS static struct { u8 homes, fits, outfit, last_home, biz[12]; } life;
EWRAM_BSS static u8 prog[8];               /* jobs done in the main story (0) and each side story */
/* Options (v3.11): for all games, kept beside them in save memory. */
EWRAM_BSS static struct { u32 magic; u8 music, sfx, tips, rain, slot, pad[3]; u32 sum; } opt;
#define NLETTERS NM_N_LETTERS
EWRAM_BSS static struct { u8 letters[8]; u32 tips; u32 sum; } extra;      /* saved behind the game: Roman's letters found, tips given */
static int letters_found(void) { int n = 0; for (int i = 0; i < NLETTERS; i++) n += extra.letters[i >> 3] >> (i & 7) & 1; return n; }
EWRAM_BSS static int credits_t, credits_due, credit_min;
EWRAM_BSS static u8 scene_track, slot_used;
static int save_read(void);
static void opt_read(void), slots_look(void);
static void save_write(void);
static void garage_visit(void);
static void job_start(int id);
static int kerb_away;                            /* 0: drive off before the kerb of a safehouse or workshop opens again */
EWRAM_BSS static int menu_sel, menu_note, title_t, has_save, title_sub, title_mini;   /* title_mini: a minigame started from the title */
static void title_back(void);
enum { GS_TITLE, GS_PLAY, GS_PAUSE, GS_DIALOG, GS_SHOP, GS_MINI };

/* ------------------------------------------------------------ shops */
/* Walk-in shops: a door marker on the east sidewalk of a block. Inside is a 2D room (interiors.c)
   with a buy menu. Any shop can be held up at gunpoint in free roam (never during a job). */
enum { SHOP_GUN, SHOP_STORE, SHOP_PAWN, SHOP_CARS, SHOP_BOWL, SHOP_POOL, SHOP_CLUB, SHOP_GOLF, SHOP_SAFE, SHOP_MOD, SHOP_CLOTHES };
#define NSHOP_TYPES 11
typedef struct { wpos16 x, y; u8 type, bx, by; int cd; s8 ex, ey; } Shop;   /* ex, ey: the step out of the door (1/16 m) */        /* cd: ticks until it can be robbed again */
#ifdef NEWMAP
#define MAX_SHOPS NM_N_SHOPS
#else
#define MAX_SHOPS 40
#endif
EWRAM_BSS static Shop shops[MAX_SHOPS];
/* Shared by the door, marker and radar queries. Rebuild after 32 m
   along either axis. Preserve shop order and the exact per-query tests. */
EWRAM_BSS static struct {
    int x, y, count;
    u8 ids[MAX_SHOPS];
} local_shops;
_Static_assert(MAX_SHOPS <= 256, "shop index");

static int shop_cooling;
static int nshops, shop_cur = -1, shop_away = 1; EWRAM_BSS static int shop_rob, shop_take, shop_goal, shop_loose;
EWRAM_BSS static const char *shop_note; EWRAM_BSS static int shop_note_t;
EWRAM_BSS static const char *shop_big; EWRAM_BSS static int shop_big_t;          /* a big "+$200" after a win */
static char *num_str(char *q, int v) { char t[10]; int n = 0; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *q++ = t[--n]; *q = 0; return q; }
static const char *const shop_names[NSHOP_TYPES] = { "NY GUNS", "CORNER MART", "PAWN & LOAN", "MOTOR SALES", "HARBOR LANES", "EIGHT BALL CLUB", "THE VELVET ROOM", "GULL ISLAND GOLF", "SAFEHOUSE", "WORKSHOP", "THREADS" };
EWRAM_BSS static int mini_bet, mini_paused, mini_sel;
enum { K_GUN, K_HEAL, K_SELL, K_CAR, K_ROB, K_PLAY, K_WATCH, K_SHOW, K_TIP, K_DANCE, K_TROUBLE,
       K_HOME, K_GARAGE, K_SLEEP, K_DRESS, K_WEAR, K_FIX, K_SELLCAR, K_JOB, K_OWN };
typedef struct { const char *label; s32 price; u8 kind, arg; u16 amt; } ShopItem;
static const ShopItem gun_items[] = {
    { "PISTOL + 36", 80, K_GUN, 1, 36 }, { "SMG + 120", 250, K_GUN, 2, 120 }, { "SHOTGUN + 16", 300, K_GUN, 3, 16 },
    { "RIFLE + 30", 450, K_GUN, 4, 30 }, { "ROCKETS X5", 1000, K_GUN, 5, 5 } };
static const ShopItem store_items[] = {
    { "SNACK  +20 HP", 5, K_HEAL, 20, 0 }, { "HOT MEAL  +50 HP", 15, K_HEAL, 50, 0 }, { "FIRST AID KIT", 30, K_HEAL, 100, 0 } };
static const ShopItem pawn_items[] = {
    { "USED PISTOL + 24", 50, K_GUN, 1, 24 }, { "USED SHOTGUN + 8", 150, K_GUN, 3, 8 }, { "SELL YOUR GUNS", 0, K_SELL, 0, 0 } };
static const ShopItem car_items[] = {
    { "HATCHBACK", 600, K_CAR, 0, CAR_HATCH_WHITE }, { "PICKUP", 1100, K_CAR, 0, CAR_PICKUP_WHITE },
    { "MUSCLE CAR", 2200, K_CAR, 0, CAR_MUSCLE_ORANGE }, { "SPORTS COUPE", 3500, K_CAR, 0, CAR_HATCH5_RED },
    { "SUPERCAR", 7500, K_CAR, 0, CAR_SUPER_RED } };
#ifdef NEWMAP
static const ShopItem cliff_cars[] = {
    { "RETRO LIFTBACK", 1000, K_CAR, 0, CAR_COUPE_BLUE }, { "CLASSIC FASTBACK", 1800, K_CAR, 0, CAR_MUSCLE_SILVER },
    { "PONY COUPE", 2000, K_CAR, 0, CAR_PICKUP_BLUE }, { "SPORT HARDTOP", 2600, K_CAR, 0, CAR_SEDAN00 },
    { "CLASSIC WEDGE", 5000, K_CAR, 0, CAR_WAGON00 } };
static const ShopItem brook_cars[] = {
    { "PERFORMANCE HATCH", 1300, K_CAR, 0, CAR_HATCH_LIME }, { "SPORT COMPACT", 2200, K_CAR, 0, CAR_HATCH5_GREEN },
    { "WIDEBODY COUPE", 3500, K_CAR, 0, CAR_TUNER_GREEN }, { "ROADSTER", 4000, K_CAR, 0, CAR_MINIVAN90 },
    { "TRACK SUPERCAR", 7000, K_CAR, 0, CAR_SUV90 } };
#endif
static const ShopItem bowl_items[] = { { "FRIENDLY GAME      FREE", 0, K_PLAY, MINI_BOWL, 0 },
                                       { "BOWL A GAME", 100, K_PLAY, MINI_BOWL, 0 }, { "HIGH STAKES GAME", 500, K_PLAY, MINI_BOWL, 0 } };
static const ShopItem pool_items[] = { { "FRIENDLY 8-BALL    FREE", 0, K_PLAY, MINI_POOL, 0 },
                                       { "PLAY 8-BALL", 100, K_PLAY, MINI_POOL, 0 }, { "HIGH STAKES 8-BALL", 500, K_PLAY, MINI_POOL, 0 } };
static const ShopItem club_items[] = { { "SHOW CAMERA       FREE", 0, K_SHOW, 0, 0 }, { "DANCE FLOOR       FREE", 0, K_WATCH, 0, 0 }, { "TIP THE DANCER", 20, K_TIP, 0, 0 },
                                       { "PRIVATE DANCE", 100, K_DANCE, 0, 0 }, { "BUY A DRINK  +25 HP", 15, K_HEAL, 25, 0 },
                                       { "START TROUBLE", 0, K_TROUBLE, 0, 0 } };
static const ShopItem golf_items[] = { { "PRACTICE ROUND     FREE", 0, K_PLAY, MINI_GOLF, 0 },
                                       { "9 HOLES VS BUCK", 200, K_PLAY, MINI_GOLF, 0 }, { "HIGH STAKES ROUND", 1000, K_PLAY, MINI_GOLF, 0 } };
static const ShopItem rob_item = { "ROB THE PLACE", 0, K_ROB, 0, 0 };
static const ShopItem *const shop_items[NSHOP_TYPES] = { gun_items, store_items, pawn_items, car_items, bowl_items, pool_items, club_items, golf_items, 0, 0, 0 };
static const u8 shop_nitems[NSHOP_TYPES] = { 5, 3, 3, 5, 3, 3, 5, 3, 0, 0, 0 };
/* what a business costs; every 4 minutes of play it pays you 1/12 of that */
#define BIZ_EVERY 240
#define BIZ_PART 12
static const s32 biz_price[NSHOP_TYPES] = { 6000, 2500, 3000, 9000, 4500, 4000, 10000, 25000, 0, 5500, 4000 };
/* safehouses, by district (NM_D_ order): Roman's room in Old Town is yours from the start */
static const s32 home_price[8] = { 4500, 12000, 0, 3000, 800, 2000, 16000, 20000 };
static const char *const home_name[8] = { "HILLSIDE FLAT", "DOWNTOWN PENTHOUSE", "ROMAN'S ROOM", "PORT LOFT", "BROOKSIDE WALK-UP", "BEACH APARTMENT", "CLIFFSIDE VILLA", "ISLAND HOUSE" };
#define ROMANS_ROOM 2                              /* NM_D_OLDTOWN */
static int biz_owned(int i) { return life.biz[i >> 3] >> (i & 7) & 1; }
static int home_owned(int i) { return i >= SAFE0 && i < SAFE0 + 8 && (life.homes >> (i - SAFE0) & 1); }
static int biz_income(void) { int sum = 0; for (int i = 0; i < nshops; i++) if (biz_owned(i)) sum += biz_price[shops[i].type] / BIZ_PART; return sum; }
EWRAM_BSS static int shop_dress;                             /* the wardrobe is open */
/* the club: a private dance in progress (time left), which dancer, the stage animation clock, and the
   radio as it was before you walked in (the club plays KICK 104.5) */
EWRAM_BSS static int club_show;
EWRAM_BSS static int club_booth, club_dancer, club_t, club_radio_on, club_station;
/* club tallies, kept in their own SRAM record (so older saved stats stay valid) */
EWRAM_BSS static struct { s32 tips, dances; } cst;
static const s16 resale[6] = { 0, 60, 180, 240, 360, 900 };

static void setup_shops(void)
{
    static const u8 tab[][3] = {      /* block x, block y, type */
        {6,4,SHOP_POOL}, {4,10,SHOP_BOWL},                                                                       /* games: the first two */
        {14,1,SHOP_POOL}, {17,8,SHOP_BOWL}, {16,13,SHOP_POOL}, {12,14,SHOP_BOWL}, {2,17,SHOP_POOL},           /* more games around town */
        {18,17,SHOP_POOL}, {16,16,SHOP_BOWL},
        {3,3,SHOP_GUN}, {1,4,SHOP_STORE}, {5,6,SHOP_STORE}, {2,6,SHOP_PAWN}, {7,3,SHOP_CARS},                       /* Docks */
        {10,2,SHOP_STORE}, {13,6,SHOP_STORE}, {16,3,SHOP_GUN}, {11,8,SHOP_PAWN}, {18,5,SHOP_CARS}, {15,9,SHOP_STORE}, /* Downtown */
        {12,12,SHOP_GUN}, {17,11,SHOP_STORE}, {10,16,SHOP_PAWN}, {13,17,SHOP_CARS}, {11,13,SHOP_STORE},          /* Industrial */
        {2,11,SHOP_STORE}, {5,15,SHOP_STORE}, {3,18,SHOP_PAWN}, {6,13,SHOP_GUN}, {1,16,SHOP_STORE},              /* the Heights */
        {17,17,SHOP_STORE}, {18,18,SHOP_GUN},                                                                    /* Gull Island */
        {5,2,SHOP_CLUB}, {12,4,SHOP_CLUB}, {15,12,SHOP_CLUB}, {6,11,SHOP_CLUB} };                                /* clubs: Docks, Downtown, Industrial, the Heights */
    local_shops.count = -1;
    shop_cooling = nshops = 0;
#ifdef NEWMAP
    (void)tab;                                 /* new map: doors placed by gen_map.py on front-row building faces */
    for (int i = 0; i < NM_N_SHOPS && nshops < MAX_SHOPS; i++) {
        const NmShop *d = &nm_shops[i];
        Shop *h = &shops[nshops++];
        h->x = d->x; h->y = d->y; h->ex = d->ex; h->ey = d->ey; h->type = d->type; h->cd = 0;
        h->bx = (u8)(d->x >> 10); h->by = (u8)(d->y >> 10);
    }
    return;
#endif
    for (unsigned i = 0; i < sizeof tab / sizeof tab[0] && nshops < MAX_SHOPS; i++) {
        int bx = tab[i][0], by = tab[i][1];
        if (BLK_KIND(bx, by) != BK_BUILT) continue;
        Shop *h = &shops[nshops++];
        h->bx = (u8)bx; h->by = (u8)by; h->type = tab[i][2]; h->cd = 0;
        h->x = (s16)(bx * 1024 + M(62.5)); h->y = (s16)(by * 1024 + M(30)); h->ex = (s8)M(1.8); h->ey = 0;
    }
}

static __attribute__((noinline)) int nearby_shops(int x, int y)
{
    if (local_shops.count < 0 || iabs(x - local_shops.x) > M(32) ||
        iabs(y - local_shops.y) > M(32)) {
        local_shops.x = x;
        local_shops.y = y;
        int n = 0;
        for (int i = 0; i < nshops; i++)
            if (iabs(shops[i].x - x) <= M(104) && iabs(shops[i].y - y) <= M(104))
                local_shops.ids[n++] = (u8)i;
        local_shops.count = n;
    }
    return local_shops.count;
}

static int shop_can_rob(void)
{
    int t = shop_cur >= 0 ? shops[shop_cur].type : SHOP_CLUB;
    return t != SHOP_CLUB && t != SHOP_SAFE && t != SHOP_MOD && !biz_owned(shop_cur) && shops[shop_cur].cd <= 0 && mstate != 1 && pl.weapon >= 1 && pl.ammo[pl.weapon] > 0;
}
#define MAX_ITEMS 12
static int car_worth(void)                       /* what a workshop pays for the car you drive */
{
    const Car *c = &cars[pl.in_car];
    int set = car_set_of(c->model);
    if (set < 0 || pl.in_car >= SLOT_POLICE0) return 0;
    int v = handling[set].top - 28; if (v < 3) v = 3;
    return (v * v + 60) * (1000 - c->dmg) / 1000 / 10 * 10;
}
/* The car a safehouse or workshop deals with: the one you sit in, or the one you left outside its door (v3.13) */
static int shop_ride(void)
{
    if (pl.in_car >= 0) return pl.in_car;
    const Car *c = &cars[last_in - 1];
    if (!last_in || !c->active || c->ai != AI_NONE || c->crew || IS_WRECK(c) || c->dmg >= CAR_FIRE || iabs(c->speed) > Q8(M(0.4))) return -1;
    return dist_approx((c->x >> 8) - shops[shop_cur].x, (c->y >> 8) - shops[shop_cur].y) < M(30) ? last_in - 1 : -1;
}
static void take_ride(void)
{
    int i = shop_ride();
    if (pl.in_car >= 0 || i < 0) return;
    pl.in_car = i; cars[i].brk |= CAR_AWAKE;
    pl.x = cars[i].x; pl.y = cars[i].y; pl.head = cars[i].head; pl.moving = 0;
}
static int shop_menu(const ShopItem **out)       /* this shop's menu, plus the hold-up when allowed */
{
    EWRAM_BSS static ShopItem dyn[MAX_ITEMS];
    int t = shops[shop_cur].type, n = shop_nitems[t];
    const ShopItem *stock = shop_items[t];
#define ITEM(l, p, k, a) (dyn[n] = (ShopItem){ l, p, k, (u8)(a), 0 }, out[n] = &dyn[n], n++)
#ifdef NEWMAP
    if (t == SHOP_CARS) {
        Shop *h = &shops[shop_cur];
        int district = NM_T(u8, DIST_CHUNK)[h->by * NM_NC + h->bx];
        if (district == NM_D_CLIFFSIDE) { stock = cliff_cars; g_hud.shop_name = "CLIFFSIDE CLASSICS"; }
        if (district == NM_D_BROOKSIDE) { stock = brook_cars; g_hud.shop_name = "BROOKSIDE PERFORMANCE"; }
    }
#endif
    for (int i = 0; i < n; i++) out[i] = &stock[i];
    if (title_mini) return 2;                                    /* the club from the title: the show and the dance floor */
    if (t == SHOP_SAFE) {
        int d = (shop_cur - SAFE0) & 7;
        g_hud.shop_name = home_name[d];
        if (!(life.homes >> d & 1)) ITEM("BUY THIS PLACE", home_price[d], K_HOME, d);
        else if (shop_dress) { for (int k = 0; k < NOUTFITS; k++) if (life.fits >> k & 1) ITEM(outfit_name[k], 0, K_WEAR, k); }
        else {
            ITEM("GARAGE", 0, K_GARAGE, 0);
            if (pl.in_car < 0) { ITEM("CHANGE CLOTHES", 0, K_DRESS, 0); ITEM("SLEEP AND SAVE", 0, K_SLEEP, 0); }
        }
        return n;
    }
    if (t == SHOP_MOD) {
        if (shops + shop_cur == shops + SAFE0 + 8) g_hud.shop_name = "ROMAN'S AUTO";
        int ride = shop_ride();
        if (ride >= 0) {
            const Car *c = &cars[ride];
            if (c->dmg > 0) ITEM("REPAIR THE CAR", (20 + c->dmg / 5) / 10 * 10, K_FIX, 0);
        }
        ITEM("GARAGE AND PARTS", 0, K_GARAGE, 0);
        if (ride >= 0) ITEM("SELL THIS CAR", 0, K_SELLCAR, 0);
        if (mstate != 1 && ride >= 0) ITEM("STREET RACE  ENTRY", 200, K_JOB, 0);
    }
    if (t == SHOP_CLOTHES) for (int k = 1; k < NOUTFITS; k++) ITEM(outfit_name[k], life.fits >> k & 1 ? 0 : outfit_price[k], K_WEAR, k);
    if (t == SHOP_STORE && mstate != 1) ITEM("DELIVERY RUN  PAYS $450", 0, K_JOB, 1);
    if (!biz_owned(shop_cur) && pl.in_car < 0) ITEM("BUY THE BUSINESS", biz_price[t], K_OWN, 0);
#undef ITEM
    if (shop_can_rob()) out[n++] = &rob_item;
    return n;
}
static void club_enter(void)
{
    club_radio_on = g_snd.radio_on; club_station = g_snd.station; g_snd.radio_on = 1; g_snd.station = 8;      /* the funk band, well below the radio's level (owner) */
    if (opt.music > 2) g_snd.music_vol = 2;
    club_booth = 0; club_t = 0; g_hud.floor_mode = 0;
}
static void shop_say(const char *t) { shop_note = t; shop_note_t = 2 * TICKS; }

static void title_back(void);
static void shop_leave(void)
{
    g_hud.menu_n = 0;                            /* else the menu stood in the street for one picture */
    Shop *h = &shops[shop_cur];
    if (shop_rob) {
        pl.money += shop_take; st.robs++; st.robbed += shop_take;
        shop_cooling = 1;
        h->cd = 240 * TICKS;                    /* four minutes before it has cash again */
        int w = shop_take < 700 ? 2 : 3;
        if (w > wanted) { wanted = w; wanted_cool = 0; }
        EWRAM_BSS static char buf[24]; buf[0] = '+'; buf[1] = '$';
        { char tmp[12]; int n = 0, v = shop_take; do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v); int k = 2; while (n) buf[k++] = tmp[--n]; buf[k] = 0; }
        big(buf, 1, 3);
        g_snd.sfx |= SFX_CASH;
    }
    if (h->type == SHOP_CLUB) { g_snd.radio_on = (u8)club_radio_on; g_snd.station = (u8)club_station; g_snd.music_vol = opt.music; club_booth = 0; g_hud.club_booth = 0; g_hud.floor_mode = 0; }
    if (title_mini) { g_hud.shop = 0; shop_cur = -1; title_back(); menu_sel = 3; return; }
    if (pl.in_car < 0) { pl.x = Q8(h->x + h->ex); pl.y = Q8(h->y + h->ey); pl.head = Q8(iatan2(h->ey, h->ex)); }
    pl.moving = 0; shop_dress = 0; g_hud.shop_fit = 0;
    gstate = GS_PLAY; shop_cur = -1; shop_rob = 0; g_hud.shop = 0;
}

/* The kerb lane of the street in front of shop h's door, and the way traffic goes in that lane */
static int shop_kerb(const Shop *h, int *px, int *py, int *head)
{
#ifdef NEWMAP
    int si = nav_nearest_seg(h->x + h->ex * 3, h->y + h->ey * 3, 1);
    if (si < 0) return 0;
    const NmSeg *sg = &nm_segs[si];
    int dx = h->x - sg->mx, dy = h->y - sg->my;
    int t = (dx * sg->tx + dy * sg->ty) >> 14, l = (-dx * sg->ty + dy * sg->tx) >> 14;
    t = clampi(t, -sg->hl, sg->hl);
    int lat = l > 0 ? sg->w8 : -sg->w8, a = iatan2(sg->ty, sg->tx);
    *px = sg->mx + ((t * sg->tx - lat * sg->ty) >> 14); *py = sg->my + ((t * sg->ty + lat * sg->tx) >> 14);
    *head = l > 0 ? (a + 2048) & 4095 : a;                   /* side (-ty, tx) is the right of travel against the segment */
#else
    *px = ROAD_C(h->bx + 1) - M(4.9); *py = h->y; *head = 3072;
#endif
    return 1;
}
/* The green light of a safehouse or workshop for somebody in a car stands in the kerb lane, where the door opens (v3.13).
   0: this door has none. The last few are remembered: finding the lane takes a search. */
static int kerb_light(int i, int *x, int *y)
{
    EWRAM_BSS static struct { u8 id; wpos16 x, y; } known[5];
    if (shops[i].type != SHOP_MOD && shops[i].type != SHOP_SAFE) return 0;
    int k = i % 5, a;                              /* a home and the workshop of its district are 8 apart */
    if (known[k].id != i + 1) {
        int kx, ky;
        if (!shop_kerb(&shops[i], &kx, &ky, &a)) return 0;
        known[k].id = (u8)(i + 1); known[k].x = (wpos16)kx; known[k].y = (wpos16)ky;
    }
    *x = known[k].x; *y = known[k].y;
    return 1;
}
static void buy_car(int model)
{
    int slot = SLOT_PARKED0, x, y, a;
    for (int k = SLOT_PARKED0; k < SLOT_PARKED_END; k++) if (!cars[k].active) { slot = k; break; }
    Car *c = &cars[slot];
    if (!shop_kerb(&shops[shop_cur], &x, &y, &a)) return;
    c->x = Q8(x); c->y = Q8(y); c->head = Q8(a);
    c->mods = 0; c->model = (u16)model; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = 0; c->active = 1; c->police = 0;
    c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0;
}

/* The floor follows the radio sequencer, including its tempo changes.
   Each cue lasts two beats. A single press counts per cue. */
EWRAM_BSS static unsigned floor_prev, floor_elapsed;
EWRAM_BSS static int floor_seed, floor_best;
static void floor_update(u16 pressed)
{
    GameHud *h = &g_hud;
    if (pressed & KEY_B) { h->floor_mode = 0; return; }
    if (h->floor_mode != 2) {
        if (pressed & (KEY_LEFT | KEY_RIGHT)) {
            int step = (pressed & KEY_LEFT) ? NSTATIONS-1 : 1;
            g_snd.station = (g_snd.station + step) % NSTATIONS;
            g_snd.sfx |= SFX_TUNE;
        }
        h->dj = station_name[g_snd.station];
        if (!(pressed & KEY_A)) return;
        floor_prev = music_phase;
        /* First target is a downbeat at least one beat away. */
        floor_elapsed = (floor_prev + 0x40000) & 0x7ffff;
        floor_seed = club_t >> 6;
        h->floor_mode = 2;
        h->hits = h->verdict = h->streak = floor_best = 0;
        pressed = 0;
    }
    unsigned now = music_phase;
    unsigned old = floor_elapsed >> 19;
    floor_elapsed += (now - floor_prev) & 0x7ffff;
    floor_prev = now;
    unsigned cue = floor_elapsed >> 19;
    if (cue != old) {
        if (old && h->verdict != 1) h->streak = 0;
        h->verdict = 0;
    }
    if (cue > 12) {
        h->floor_mode = 3;
        h->streak = floor_best;
        if (h->hits >= 9) {
            pl.hp = clampi(pl.hp + 25, 0, 100);
            g_snd.sfx |= SFX_PASS;
        } else g_snd.sfx |= SFX_FAIL;
        return;
    }
    static const u16 arrows[] = { KEY_LEFT, KEY_UP, KEY_RIGHT, KEY_DOWN };
    static const u8 pattern[] = {0,2,1,3,1,0,3,2,0,1,2,3,2,1,3,0};
    h->cue = cue ? pattern[(floor_seed + cue) & 15] : -1;
    h->timing = (floor_elapsed >> 11) & 255;
    int tap = pressed & (KEY_LEFT | KEY_UP | KEY_RIGHT | KEY_DOWN);
    if (!cue || h->verdict || !tap) return;
    if (tap == arrows[h->cue] && iabs(h->timing - 128) <= 40) {
        h->hits++; h->verdict = 1; h->streak++;
        if (h->streak > floor_best) floor_best = h->streak;
        g_snd.step = 1;
    } else {
        h->verdict = tap != arrows[h->cue] ? 2 : h->timing < 128 ? 3 : 4;
        h->streak = 0; g_snd.sfx |= SFX_DRY;
    }
}

static void shop_update(u16 keys, u16 pressed, int dt)
{
    Shop *h = &shops[shop_cur];
    if (shop_note_t > 0) shop_note_t -= dt;
    if (shop_big_t > 0) shop_big_t -= dt;
    g_hud.shop_big = shop_big_t > 0 ? shop_big : 0;
    g_hud.shop = 1 + h->type; g_hud.shop_name = shop_names[h->type];
    g_hud.money = pl.money;                                  /* keep the cash on screen current while buying or betting */
    g_hud.shop_note = shop_note_t > 0 ? shop_note : 0;
    g_snd.engine_vol = 0; g_snd.skid = 0; g_snd.horn = 0; g_snd.siren = 0; g_snd.nitro = 0;
    if (shop_rob) {                                          /* the hold-up */
        g_hud.shop_pose = 1; g_hud.menu_n = 0; g_hud.shop_cash = shop_take;
        if (shop_rob == 1) {
            if (keys & KEY_A) {
                shop_loose = 0;
                shop_take += shop_goal * dt / (6 * TICKS) + 1;
                if (shop_take >= shop_goal) { shop_take = shop_goal; shop_rob = 2; shop_say("THAT'S ALL OF IT. RUN!"); }
            } else if ((shop_loose += dt) > TICKS * 3 / 4) {
                shop_rob = 2;
                if (h->type == SHOP_GUN) {                   /* gun-shop clerks keep a shotgun under the counter */
                    pl.hp -= 35; if (pl.hp < 5) pl.hp = 5; g_hud.hurt_t = TICKS / 2;
                    g_snd.shot = 3; g_snd.shot_vol = 0; shop_say("HE HAD A SHOTGUN. GET OUT!");
                } else shop_say("HE HIT THE ALARM. RUN!");
            }
            g_hud.shop_line = shop_rob == 1 ? "HOLD A: KEEP HIM COVERED" : "B: RUN FOR IT";
        } else g_hud.shop_line = "B: RUN FOR IT";
        if (pressed & KEY_B) shop_leave();
        return;
    }
    if (h->type == SHOP_CLUB) {
        /* the dancers keep the beat of the music that plays (1 << 18 of music_phase); without music, 126 a minute */
        EWRAM_BSS static u32 beat_was;
        const u32 ph = music_phase, on = g_snd.music_vol ? (ph - beat_was) & 0x7ffff : (u32)dt * 168 / 5; beat_was = ph;
        club_t += (int)(on < 0x40000 ? on : 0); if (club_t >= 8 << 18) club_t -= 8 << 18;
        g_hud.club_fr = (int)(((u32)club_t * 12) >> 18);         /* 0..95: 8 beats, twelve pictures each */
        if (g_hud.floor_mode) {
#ifdef HOST
            /* The PC preview has no VBlank audio interrupt. */
            static const u8 bpm[NSTATIONS] = {125,126,97,130,89,89,88,140,109,108};
            music_phase = (music_phase + dt * bpm[g_snd.station] * 4 / 15) & 0x7ffff;
#endif
            floor_update(pressed);
            if (g_hud.floor_mode) return;
            pressed = 0;  /* B returns to the club menu */
        }
        if (club_booth > 0) {                                    /* a private dance */
            if (pressed & KEY_LEFT) club_dancer = (club_dancer + 2) % 3;
            if (pressed & KEY_RIGHT) club_dancer = (club_dancer + 1) % 3;
            if (club_show) {                                     /* the show camera: as long as you like */
                g_hud.club_booth = 2; g_hud.club_dancer = club_dancer; g_hud.menu_n = 0; g_hud.shop_line = "LEFT/RIGHT: NEXT DANCER   B: BACK";
                if (pressed & KEY_B) { club_booth = 0; g_hud.club_booth = 0; }
                return;
            }
            club_booth -= dt;
            g_hud.club_booth = 1; g_hud.club_dancer = club_dancer; g_hud.menu_n = 0;
            g_hud.shop_line = "LEFT/RIGHT: SWITCH   B: BACK";
            if (club_booth <= 0 || (pressed & KEY_B)) { club_booth = 0; g_hud.club_booth = 0; shop_say("THANKS FOR WATCHING"); }
            return;
        }
        g_hud.club_booth = 0;
    }
    g_hud.shop_pose = 0; g_hud.shop_line = h->type == SHOP_CLUB ? "A: CHOOSE   B: LEAVE" : "A: BUY   B: LEAVE";
    const ShopItem *items[MAX_ITEMS];
    int n = shop_menu(items);
    if (menu_sel >= n) menu_sel = n - 1;
    if ((pressed & KEY_UP) && menu_sel > 0) { menu_sel--; g_snd.step = 1; }
    if ((pressed & KEY_DOWN) && menu_sel < n - 1) { menu_sel++; g_snd.step = 1; }
    EWRAM_BSS static char lbl[MAX_ITEMS][30];
    for (int i = 0; i < n; i++) {
        const ShopItem *it = items[i];
        char *q = lbl[i]; const char *a = it->label;
        while (*a) *q++ = *a++;
        if (it->price) {
            int len = (int)(q - lbl[i]);
            while (len < 19) { *q++ = ' '; len++; }
            *q++ = '$';
            char tmp[8]; int m = 0, v = it->price; do { tmp[m++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (m) *q++ = tmp[--m];
        }
        *q = 0;
        g_hud.menu_item[i] = lbl[i];
    }
    g_hud.menu_n = n; g_hud.menu_sel = menu_sel;
    /* at home and in the clothes shop Niko stands in the room: 1 + the outfit to show */
    g_hud.shop_fit = h->type == SHOP_CLOTHES || (h->type == SHOP_SAFE && home_owned(shop_cur)) ? 1 + (items[menu_sel]->kind == K_WEAR ? items[menu_sel]->arg : life.outfit) : 0;
    if (h->type == SHOP_SAFE || h->type == SHOP_MOD) g_hud.shop_line = shop_dress ? "A: WEAR   B: BACK" : "A: CHOOSE   B: LEAVE";
    if (pressed & KEY_B) {
        if (shop_dress) { shop_dress = 0; menu_sel = 1; shop_update(0, 0, 0); return; }
        shop_leave(); return;
    }
    if (!(pressed & KEY_A)) return;
    const ShopItem *it = items[menu_sel];
    if (it->kind == K_ROB) {
        shop_rob = 1; shop_take = 0; shop_loose = 0;
        static const s16 goal[NSHOP_TYPES] = { 1200, 450, 900, 2000, 700, 600, 600, 1500, 0, 0, 800 };
        shop_goal = goal[h->type] + (int)(rnd() % (u32)(goal[h->type] / 2));
        shop_say("HANDS UP! EMPTY THE REGISTER!");
        speak(VOICE_ROB, (int)(h - shops) & 1, plx(), ply(), SAY_URGENT);
        g_snd.sfx |= SFX_PUMP;
        return;
    }
    if (it->kind == K_PLAY) {
        if (pl.money < it->price) { shop_say("YOU CAN'T COVER THE BET"); g_snd.sfx |= SFX_DRY; return; }
        pl.money -= it->price; mini_bet = it->price;              /* 0: a friendly game, nothing on it */
        gstate = GS_MINI; mini_start(it->arg); mini_paused = 0; if (it->price) g_snd.sfx |= SFX_CASH;
        return;
    }
    if (it->kind == K_SELLCAR || it->kind == K_FIX || (it->kind == K_JOB && !it->arg)) take_ride();
    if (it->kind == K_GARAGE) { take_ride(); shop_leave(); garage_visit(); return; }
    if (it->kind == K_DRESS) { shop_dress = 1; menu_sel = 0; shop_update(0, 0, 0); return; }
    if (it->kind == K_SLEEP) {
        if (mstate == 1) { shop_say("NOT NOW. YOU'RE ON A JOB"); return; }
        pl.hp = 100; st.slept += 6 * 60; shop_leave();        /* six hours of the city's clock, then the game is saved */
        save_write(); has_save = 1; g_hud.scene++;
        msg("GOOD AS NEW. GAME SAVED", 0, 3);
        return;
    }
    if (it->kind == K_SELLCAR) {
        int v = car_worth();
        if (!v || mstate == 1) { shop_say(mstate == 1 ? "FINISH YOUR JOB FIRST" : "CAN'T TOUCH THAT ONE"); g_snd.sfx |= SFX_DRY; return; }
        if (h->cd > 0) { shop_say("LOT'S FULL. COME BACK LATER"); g_snd.sfx |= SFX_DRY; return; }
        cars[pl.in_car].active = 0; pl.in_car = -1;
        pl.money += v; st.earned += v; shop_cooling = 1; h->cd = 120 * TICKS; g_snd.sfx |= SFX_CASH;
        EWRAM_BSS static char sold[24];
        { char *q = sold; for (const char *a = "SOLD FOR $"; *a; ) *q++ = *a++; num_str(q, v); }
        shop_say(sold); menu_sel = 0;
        return;
    }
    if (it->kind == K_SHOW) { club_show = 1; club_booth = TICKS; return; }
    if (it->kind == K_WATCH) {
        g_hud.floor_mode = 1;
        floor_update(0);
        return;
    }
    if (it->kind == K_TROUBLE) {                                 /* the bouncer throws you out */
        shop_cooling = 1;
        h->cd = 120 * TICKS;                                     /* and won't let you back in for two minutes */
        shop_leave();
        pl.hp -= 15; if (pl.hp < 5) pl.hp = 5; g_hud.hurt_t = TICKS / 2; g_snd.hit = 1;
        msg("THE BOUNCER THREW YOU OUT", "STAY AWAY FOR A WHILE", 4);
        return;
    }
    if (it->kind == K_TIP || it->kind == K_DANCE) {
        if (pl.money < it->price) { shop_say("NO CASH, NO SHOW"); g_snd.sfx |= SFX_DRY; return; }
        pl.money -= it->price; g_snd.sfx |= SFX_CASH;
        if (it->kind == K_TIP) {
            static const char *const thanks[4] = { "SHE BLOWS YOU A KISS", "SHE DANCES JUST FOR YOU", "THE DANCERS LOVE YOU", "SHE TAKES A BOW" };
            cst.tips += it->price; shop_say(thanks[rnd() & 3]);
        } else { cst.dances++; club_booth = 15 * TICKS; club_show = 0; club_dancer = (int)(rnd() % 3); }
        return;
    }
    if (it->kind == K_SELL) {
        int v = 0;
        for (int w = 1; w <= 5; w++) if ((pl.owned >> (w - 1)) & 1) v += resale[w];
        if (!v) { shop_say("YOU'VE GOT NOTHING TO SELL"); return; }
        pl.money += v; pl.owned = 0; pl.weapon = 0;
        for (int w = 1; w <= 5; w++) pl.ammo[w] = 0;
        g_snd.sfx |= SFX_CASH; shop_say("SOLD. NO QUESTIONS ASKED.");
        return;
    }
    if (pl.money < it->price) { shop_say("NOT ENOUGH CASH"); g_snd.sfx |= SFX_DRY; return; }
    if (it->kind == K_HEAL && pl.hp >= 100) { shop_say("YOU'RE ALREADY FINE"); return; }
    pl.money -= it->price;
    g_snd.sfx |= SFX_CASH;
    switch (it->kind) {
    case K_GUN:
        pl.owned |= (u8)(1 << (it->arg - 1)); pl.ammo[it->arg] += it->amt; pl.weapon = it->arg;
        g_snd.sfx |= SFX_SWAP; shop_say("THANKS. STAY SAFE OUT THERE.");
        break;
    case K_HEAL:
        pl.hp += it->arg; if (pl.hp > 100) pl.hp = 100;
        shop_say("ENJOY.");
        break;
    case K_HOME:
        life.homes |= (u8)(1 << it->arg); life.last_home = it->arg; menu_sel = 0;
        if (mstate != 1) { save_write(); has_save = 1; }
        shop_say("IT'S YOURS. GAME SAVED");
        break;
    case K_OWN:
        life.biz[shop_cur >> 3] |= (u8)(1 << (shop_cur & 7)); menu_sel = 0;
        shop_say("YOURS NOW. IT PAYS EVERY 4 MINUTES");
        break;
    case K_WEAR:
        life.fits |= (u8)(1 << it->arg); life.outfit = it->arg;
        if (!it->price) g_snd.sfx &= ~SFX_CASH;
        shop_say("LOOKING GOOD");
        break;
    case K_FIX:
        cars[pl.in_car].dmg = 0; cars[pl.in_car].burn = 0; menu_sel = 0;
        shop_say("GOOD AS NEW");
        break;
    case K_JOB:
        shop_leave(); job_start(it->arg);
        break;
    case K_CAR:
        buy_car(it->amt);
        msg("YOUR NEW CAR IS", "PARKED OUT FRONT", 4);
        shop_leave();
        break;
    }
}

static int story_flags;                      /* the choices made: FLAG_ bits (tools/make_story.py) */
static int told(int cond) { return !cond || !(cond & 128) == !!(story_flags & cond & 127); }
static void start_mission(void);
static void dialog(const Page *pg, int n, int then)
{
    while (n > 0 && !told(pg->cond)) { pg++; n--; }        /* pages about a choice you did not make are left out */
    if (n <= 0) { if (then) start_mission(); return; }
    dlg = pg; dlg_n = n; dlg_i = 0; dlg_t = 0; dlg_full = 0; dlg_then = then; gstate = GS_DIALOG; cut_on = 0;
}

/* a cutscene: the speaker stands facing Niko and the camera cuts between them */
static void cutscene(const Page *pg, int n, int then, int model)
{
    Ped *a = &peds[PED_ACTOR];
    int ex = plx(), ey = ply();
    int gap = pl.in_car >= 0 ? M(3.4) : M(2.2);
    int base = (pl.in_car >= 0 ? (cars[pl.in_car].head >> 8) + 1024 : (pl.head >> 8));   /* in a car: by the driver's door */
    int ax = ex, ay = ey;
    for (int k = 0; k < 4; k++) {
        int ang = (base + k * 1024) & 4095;
        ax = ex + ((icos(ang) * gap) >> 14); ay = ey + ((isin(ang) * gap) >> 14);
        if (!world_point_blocked(ax, ay, M(0.5))) break;
    }
    int face = iatan2(ey - ay, ex - ax);
    a->active = 1; a->down = 0; a->hp = 100; a->cd = 0; a->type = P_CIV; a->model = (u16)model; a->state = S_IDLE;
    scene_track = TRACK_WARM;                    /* what plays under it: darker when one of these is in the room */
    for (int i = 0; i < n; i++) {
        static const char *const dark[6] = { "MORAN", "TESTA", "BELLOSI", "LEV", "MERCER", "KANE" };
        for (int k = 0; k < 6; k++) { const char *p = pg[i].who, *q = dark[k]; while (p && *p && *p == *q) p++, q++; if (p && !*p && !*q) scene_track = TRACK_DARK; }
    }
    a->x = Q8(ax); a->y = Q8(ay); a->head = Q8(face); a->speed = Q8(M(1.4)); a->run = 0; a->aim = 0; a->phase = 0;
    a->bx = (u8)clampi(ax >> 10, 0, NB - 1); a->by = (u8)clampi(ay >> 10, 0, NB - 1);
    a->corner = (u8)(rnd() & 3); a->cw = (u8)(rnd() & 1);
    if (pl.in_car < 0) { pl.head = Q8((face + 2048) & 4095); pl.moving = 0; }
    dialog(pg, n, then);
    cut_on = gstate == GS_DIALOG; cut_t = 0;
}
static int is_hero(const char *w) { return w && w[0] == 'N' && w[1] == 'I'; }

/* ------------------------------------------------------------ missions */
/* mission: the job being run (an M_ id of story_gen.h: the main chapters in order, then the side jobs); mstate: 1 while one
   runs, 0 with the markers of every open job shown. run_chain: which story it belongs to (NCHAINS: paid work). */
static int mission, mstate, mtimer, run_chain;
static int phase;                            /* step within the current job */
EWRAM_BSS static int job_hold;                         /* a job has just ended here: step away before the next one starts */
EWRAM_BSS static int paid_job;                         /* 1 + the job whose price you have paid: trying it again is free */
EWRAM_BSS static int garage_x, garage_y;                 /* the kerb at Roman's Auto */
static int time_left;
static const int hosp_bx = 2, hosp_by = 3, station_bx = 6, station_by = 6;
EWRAM_BSS static int hosp_x, hosp_y, station_x, station_y;   /* respawn spots */
/* what the current job wants shown: one ground marker and up to 6 radar targets */
static int mk_x, mk_y, mk_col = -1;
static int nmb; EWRAM_BSS static int mb_x[6], mb_y[6], mb_c[6];   /* colours: 1 job, 2 goal, 3 target, 5 side job */
static void mblip(int x, int y, int c) { if (nmb < 6) { mb_x[nmb] = x; mb_y[nmb] = y; mb_c[nmb++] = c; } }
static const int gang_slot[3] = { SLOT_RIVAL0, SLOT_RIVAL0 + 1, SLOT_MISSION };

/* Where a job's spot goes on a map. The jobs were written for the old grid map (metres, 64 m blocks).
   On the new map each old district is stretched over its new district's outline box, and the point
   is snapped to the nearest street of that district: onto the sidewalk (people, markers on foot),
   the kerb (parked cars, facing the way that side's traffic goes) or the kerb lane (drive-to markers,
   cars that drive off). The old map keeps the point as it is. */
enum { MP_WALK, MP_KERB, MP_LANE };
EWRAM_BSS static int mp_head, mp_seg;                    /* the heading at the spot (kerb and lane) and its segment */
#ifdef NEWMAP
static const s32 nm_dbox[NM_NDIST][4] = NM_DBOX;
#define nm_dist_chunk NM_T(u8, DIST_CHUNK)
static void mpos(int ox, int oy, int kind, int *outx, int *outy)
{
    int bx, by, d, x0, y0, x1, y1;
    if (ox >= M(2000)) {                          /* DT() in story_steps.h: a district and per cent of its box */
        int m = (ox >> 4) - 2000;
        d = m / 200; ox = m % 200; oy >>= 4; x0 = y0 = 0; x1 = y1 = 100;
        goto boxed;
    }
    /* old district (blocks of 1024 units): Docks x < 8, y < 9; the Heights x < 8 below; Downtown x >= 8,
       y < 10; Gull Island x >= 15, y >= 15; Industrial the rest. The coast ring is clamped in. */
    ox = clampi(ox, 0, 20479); oy = clampi(oy, 0, 20479);
    bx = ox >> 10; by = oy >> 10;
    if (bx < 8 && by < 9) { d = NM_D_OLDTOWN; x0 = 0; y0 = 0; x1 = 8192; y1 = 9216; }
    else if (bx < 8) { d = NM_D_HEIGHTS; x0 = 0; y0 = 9216; x1 = 8192; y1 = 20480; }
    else if (by < 10) { d = NM_D_DOWNTOWN; x0 = 8192; y0 = 0; x1 = 20480; y1 = 10240; }
    else if (bx >= 15 && by >= 15) { d = NM_D_GULL; x0 = 15360; y0 = 15360; x1 = 20480; y1 = 20480; }
    else { d = NM_D_INDUSTRIAL; x0 = 8192; y0 = 10240; x1 = 20480; y1 = 20480; }
boxed:;
    const s32 *b = nm_dbox[d];
    int iw = (b[2] - b[0]) / 16, ih = (b[3] - b[1]) / 16;          /* a 1/16 margin inside the outline box */
    int x = b[0] + iw + (ox - x0) * (b[2] - b[0] - 2 * iw) / (x1 - x0);
    int y = b[1] + ih + (oy - y0) * (b[3] - b[1] - 2 * ih) / (y1 - y0);
    /* the nearest street pieces in that district (the 6 best), searched in growing rings of chunks */
    int cand[6], cd[6], nc = 0, cx0 = x >> 10, cy0 = y >> 10;
    for (int r = 0; r < 12; r++) {
        if (nc == 6 && cd[5] < (r - 1) * 1024) break;
        for (int cy = cy0 - r; cy <= cy0 + r; cy++) for (int cx = cx0 - r; cx <= cx0 + r; cx++) {
            if (iabs(cx - cx0) != r && iabs(cy - cy0) != r) continue;
            if ((unsigned)cx >= NM_NC || (unsigned)cy >= NM_NC || nm_dist_chunk[cy * NM_NC + cx] != d) continue;
            const NmChunk *ch = &nm_crec[nm_ctab[cy * NM_NC + cx]];
            for (int i = 0; i < ch->n; i++) {
                int si = nm_refs[ch->list + i];
                const NmSeg *sg = &nm_segs[si];
                if (sg->cls == NM_C_HIGHWAY || sg->hl < M(5) || nm_segref[si].e == 0xFFFF) continue;
                int dx = x - sg->mx, dy = y - sg->my;
                int t = (dx * sg->tx + dy * sg->ty) >> 14, l = (-dx * sg->ty + dy * sg->tx) >> 14;
                if (t > sg->hl) t -= sg->hl; else if (t < -sg->hl) t = -sg->hl - t; else t = 0;
                int dup = 0;
                for (int q = 0; q < nc; q++) dup |= cand[q] == si;                   /* a piece listed by two chunks */
                if (dup) continue;
                int dd = dist_approx(t, l), j = nc < 6 ? nc++ : 6;                   /* v3.1: counted only once it is a new one */
                while (j > 0 && cd[j - 1] > dd) { if (j < 6) { cand[j] = cand[j - 1]; cd[j] = cd[j - 1]; } j--; }
                if (j < 6) { cand[j] = si; cd[j] = dd; }
            }
        }
    }
    *outx = x; *outy = y; mp_head = 0; mp_seg = -1;
    /* the first of them with a clear spot: on the sidewalk (people) or in that piece's own lane, sliding
       toward the middle of the piece away from junctions, walls and trees */
    for (int q = 0; q < nc; q++) {
        const NmSeg *sg = &nm_segs[cand[q]];
        int dx = x - sg->mx, dy = y - sg->my;
        int t = (dx * sg->tx + dy * sg->ty) >> 14, l = (-dx * sg->ty + dy * sg->tx) >> 14;
        for (int pass = 0; pass < 2; pass++) {               /* the near side first, then the far side */
            int side = (l >= 0) ^ pass ? 1 : -1, lim = sg->hl - M(4), tt = clampi(t, -lim, lim);
            int lat = side * (kind == MP_WALK ? sg->w8 * 2 + M(1.6) : kind == MP_KERB ? sg->w8 * 2 - M(1.2) : sg->w8);
            for (int k = 0; k < 8; k++) {
                int px = sg->mx + ((tt * sg->tx - lat * sg->ty) >> 14), py = sg->my + ((tt * sg->ty + lat * sg->tx) >> 14);
                int cell = nm_cell(px, py), ok = !world_point_blocked(px, py, M(0.8));
                if (kind == MP_WALK) ok = ok && nm_surface(px, py) == NM_SIDEWALK;
                if (kind == MP_WALK && ok) for (int i = 0; i < nshops && ok; i++) ok = dist_approx(shops[i].x - px, shops[i].y - py) > M(6);   /* not on a doorstep */
                else ok = ok && cell < NM_JUNCTION && nm_seg_of(cell) == sg;
                if (ok) {
                    int a = iatan2(sg->ty, sg->tx);
                    *outx = px; *outy = py; mp_head = side > 0 ? (a + 2048) & 4095 : a; mp_seg = cand[q];   /* keep to the right */
                    return;
                }
                tt = tt > M(3) ? tt - M(3) : tt < -M(3) ? tt + M(3) : (k & 1 ? M(3) : -M(3));
            }
        }
    }
}
#else
static void mpos(int ox, int oy, int kind, int *outx, int *outy) { (void)kind; *outx = ox; *outy = oy; mp_seg = -1; }
#endif
static void car_on_road(Car *c, int x, int y);
/* a parked car for a job at an old-map spot (on the new map: at the kerb there, facing the traffic) */
static void park_car(int slot, int model, int x, int y, int head, int police);
static void park_at(int slot, int model, int ox, int oy, int head, int police)
{
#ifdef NEWMAP
    mpos(ox, oy, MP_KERB, &ox, &oy); head = mp_head;
#endif
    park_car(slot, model, ox, oy, head, police);
}
/* n cars parked nose to tail at the kerb from an old-map road spot (old map: the kerb lane east of a
   north-south road, 'gap' apart, facing north), and where gunmen stand beside them on the sidewalk:
   rx, ry per car (k - 1 gaps along), gx, gy beside the middle car out on the sidewalk */
static void kerb_row(int ox, int oy, int n, int gap, int *rx, int *ry, int *gx, int *gy)
{
#ifdef NEWMAP
    int x, y; mpos(ox, oy, MP_KERB, &x, &y);
    int h = mp_head, fx = icos(h), fy = isin(h);                 /* forward; the kerb is on the right (fy, -fx) */
    for (int k = 0; k < n; k++) { int a = (k - 1) * gap; rx[k] = x + ((fx * a) >> 14); ry[k] = y + ((fy * a) >> 14); }
    *gx = x + ((fy * M(3.6)) >> 14); *gy = y - ((fx * M(3.6)) >> 14);
    mp_head = h;
#else
    for (int k = 0; k < n; k++) { rx[k] = ox + M(4.9); ry[k] = oy + (k - 1) * gap; }
    *gx = ox + M(8.5); *gy = oy; mp_head = 1024;
#endif
}

/* Places that belong to a door (x = -31000 m in a job): 0 the kerb at Roman's Auto, 1 the sidewalk a few steps from
   its door, 2 the kerb at the safehouse you bought last */
#define DOOR_SPOT M(-31000)
static void door_spot(int which, int *x, int *y)
{
#ifdef NEWMAP
    const Shop *h = &shops[which == 2 ? SAFE0 + life.last_home : SAFE0 + 8];
    int kx, ky, a;
    if (!shop_kerb(h, &kx, &ky, &a)) return;
    *x = kx; *y = ky; mp_head = a;
    if (which != 1) return;
    /* along the sidewalk in front of the door, clear of every door */
    static const s8 off[] = { 8, -8, 10, -10, 12, -12, 14, -14, 17, -17, 20, -20, 6, -6 };
    for (unsigned i = 0; i < sizeof off; i++) {
        int px = h->x + h->ex + ((icos(a) * M(off[i])) >> 14), py = h->y + h->ey + ((isin(a) * M(off[i])) >> 14), ok = 1;
        for (int k = 0; k < nshops && ok; k++) ok = dist_approx(shops[k].x - px, shops[k].y - py) > M(5.5);
        if (ok && nm_surface(px, py) == NM_SIDEWALK && !world_point_blocked(px, py, M(0.8))) { *x = px; *y = py; return; }
    }
#else
    (void)which; *x = garage_x; *y = garage_y;
#endif
}
static void setup_missions(void)
{
    garage_x = ROAD_C(1) + M(4.5); garage_y = 6 * 1024 + M(40);
    mission = 0; mstate = 0; time_left = -1; phase = 0; story_flags = 0; paid_job = 0; job_hold = 0;
    for (unsigned i = 0; i < sizeof prog; i++) prog[i] = 0;
    { u8 *z = (u8 *)&life; for (unsigned i = 0; i < sizeof life; i++) z[i] = 0; }
    life.homes = 1 << ROMANS_ROOM; life.last_home = ROMANS_ROOM; life.fits = 1;   /* Roman's room, the clothes you came in */
    hosp_x = hosp_bx * 1024 + M(13.5); hosp_y = hosp_by * 1024 + M(36);
    station_x = station_bx * 1024 + M(13.5); station_y = station_by * 1024 + M(36);
#ifdef NEWMAP
    door_spot(0, &garage_x, &garage_y);                             /* Roman's Auto: the workshop next to where you start */
    mpos(hosp_x, hosp_y, MP_WALK, &hosp_x, &hosp_y);
    mpos(station_x, station_y, MP_WALK, &station_x, &station_y);
#endif
}

static void story_clear(void);
static void story_after(void);
static void job_done(int id);
static void reward(int money, const char *text)
{
    story_clear();
    pl.money += money; st.earned += money;
    if (g_snd.music_vol) g_snd.jingle = 1; else g_snd.sfx |= SFX_PASS;
    big(text, 1, 4); g_hud.big_img = 3;
    time_left = -1; g_hud.race_total = 0;
    mstate = 0; phase = 0; kerb_away = 0; job_hold = 1;
    job_done(mission);
    save_write(); has_save = 1;                   /* autosave after every job */
}

static void story_after(void);
static void mission_fail(const char *why)
{
    story_clear(); g_hud.msg_t = 0;              /* the step's line does not belong behind MISSION FAILED */
    big(why, 0, 3); g_hud.big_img = 4;
    g_snd.sfx |= SFX_FAIL; g_hud.race_total = 0;
    mstate = 0; time_left = -1; phase = 0; job_hold = 1;
    for (int i = 0; i < 3; i++) { int s = gang_slot[i]; if (cars[s].active && pl.in_car != s) cars[s].active = 0; }
    for (int i = PED_MISSION0; i < PED_ACTOR; i++) peds[i].active = 0;
}

static void free_spot(int *x, int *y, int r);
static void mission_ped(int k, int type, int model, int x, int y, int hp)
{
    Ped *p = &peds[PED_MISSION0 + k];
#ifdef NEWMAP
    if (world_point_blocked(x, y, M(0.5))) { free_spot(&x, &y, M(2)); if (world_point_blocked(x, y, M(0.5))) free_spot(&x, &y, M(4)); }
#endif
    p->active = 1; p->down = 0; p->hp = hp; p->cd = 160; p->rag = 0; p->crim = 0; p->tgt = -1;
    p->type = type; p->model = model; p->state = S_IDLE;
    p->x = Q8(x); p->y = Q8(y); p->head = Q8(rnd() & 4095); p->speed = Q8(M(1.4));
    p->bx = (u8)clampi(x >> 10, 0, NB - 1); p->by = (u8)clampi(y >> 10, 0, NB - 1);
}
static int mission_peds_down(int k0, int k1)          /* are mission peds k0..k1-1 all down? */
{
    for (int k = k0; k < k1; k++) { Ped *p = &peds[PED_MISSION0 + k]; if (p->active && !p->down) return 0; }
    return 1;
}
static int free_slot(void)                    /* a street car's slot: an empty one, or the car furthest away */
{
    int best = 1, bd = -1;
    for (int i = 0; i < SLOT_PARKED0; i++) {
        int d = !cars[i].active ? 1 << 20 : dist_approx((cars[i].x >> 8) - plx(), (cars[i].y >> 8) - ply());
        if (i != crim_car && i != pl.in_car && d > bd) { bd = d; best = i; }
    }
    return best;
}
static void park_car(int slot, int model, int x, int y, int head, int police)
{
    Car *c = &cars[slot];
    if (pl.in_car == slot) {                 /* v3.2: you still sit in the last job's car: it moves to a street slot (it used to be taken away, with you in it) */
        int best = free_slot();
        cars[best] = *c; pl.in_car = best;
        if (dent_car == slot + 1) dent_car = best + 1;
        hurts[best] = hurts[slot]; hurts[slot].hurt = 0;
    }
    c->active = 1; c->mods = 0; c->model = (u16)model; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = 0; c->kx = c->ky = c->spin = 0;
    c->police = (u8)police; c->dmg = 0; c->burn = 0; c->x = Q8(x); c->y = Q8(y); c->head = Q8(head);
}

EWRAM_BSS static const char *act_due;                   /* the title of a new act: shown when the scene before it is over */
static void story_start(void);
static int job_cost(int id);
static void start_mission(void)
{
    if (job_cost(mission) > 0 && paid_job != mission + 1) { pl.money -= job_cost(mission); paid_job = mission + 1; g_snd.sfx |= SFX_CASH; }
    mstate = 1; mtimer = 0; time_left = -1; phase = 0;
    story_start();
}

static void story_update(int dt);
static void job_markers(void);
static void update_mission(int dt)
{
    mk_col = -1; nmb = 0;
    if (pl.dead_t > 0) return;
    if (mstate == 0) { job_markers(); return; }
    story_update(dt);
}

/* ------------------------------------------------------------ the jobs */
/* Each mission is a list of steps (story_steps.h). One step runs at a time: phase = step index,
   ssub = 0 on the step's first frame (set-up), then 1. Coordinates are in metres. */
enum { OP_GO, OP_CAR, OP_DROP, OP_KILL, OP_WRECK, OP_CHASE, OP_TAIL, OP_DEFEND, OP_HUNT, OP_HEAT, OP_SURVIVE,
       OP_SPOT, OP_SAY, OP_GIVE, OP_BOSS, OP_CHOICE, OP_PICKUP, OP_ROUNDS,
       OP_TALK, OP_IF, OP_FORK, OP_NOP, OP_CASH, OP_FLAG };
enum { F_FOOT = 1, F_CAR = 2, F_MCAR = 4, F_BAIL = 8, F_LOSE = 16, F_HERE = 32, F_FLEE = 64, F_KEEP = 128 };
typedef struct { u8 op, n, flags, arg; u16 model; s16 x, y, t; const char *m1, *m2; } Step;
/* giver: who stands there before it starts (ride: and then gets in your car), after_who: after it, if the choice after_bit was not made or was (0: nobody, the scene is only words) */
typedef struct { const char *title; u16 giver; u8 ride; s16 sx, sy; const Page *intro; u8 nintro, nsteps; const Step *steps; u16 pay; const Page *after; u8 nafter, after_bit; u16 after_who[2]; s32 cost; } MissionDef;
typedef struct { const Page *pg; u8 n; } PageList;
/* the main story (chain 0) and the side stories: jobs first..first + n - 1 in turn, once 'unlock' main chapters are done.
   The last one leaves you something: a business of type gift in that district, or (gift >= 32) outfit gift - 32 */
typedef struct { u8 first, n, unlock, dist, gift; const char *who, *where; } Chain;
#define NOWHERE (-32000)
EWRAM_BSS static int ssub, stimer, scount, swave, sx_dyn, sy_dyn, spress;
EWRAM_BSS static int step_x, step_y, step_h;
static const Step *cur_step(void);

static u8 ride;                              /* the giver is coming along, but is not in the car yet */
EWRAM_BSS static const Page *talk_pg; EWRAM_BSS static int talk_n, talk_t;      /* lines still to be said while you drive */
static void story_clear(void)
{
    tail_mode = 0; spress = 0; talk_n = 0;
    for (int i = 0; i < 3; i++) { Car *c = &cars[gang_slot[i]]; if (c->ai == AI_RIVAL) { c->ai = AI_NONE; c->brk |= CAR_AWAKE; } }
}
static int story_pressure(void)
{
    const Step *st = cur_step();
    if (!st || mstate != 1) return -1;
    if (st->op == OP_TAIL) return stimer * 100 / (st->t * TICKS);
    if (st->op == OP_CHASE && (st->flags & F_BAIL)) return spress * 100 / (4 * TICKS);
    if (st->op == OP_SPOT) return stimer * 100 / (2 * TICKS);
    if (st->op == OP_SURVIVE) return stimer * 100 / (st->t * TICKS);
    return -1;
}
/* a free spot near (x, y): rings of points, wider and wider, until one is not inside a building or the water */
static void free_spot(int *x, int *y, int r)
{
    for (; r < M(40); r += r < M(8) ? M(4) : M(8))
        for (int k = 0; k < 12; k++) {
            int a = k * 341, px = *x + ((icos(a) * r) >> 14), py = *y + ((isin(a) * r) >> 14);
            if (!world_point_blocked(px, py, M(0.6))) { *x = px; *y = py; return; }
        }
}
/* where a wave of attackers starts: open ground about r from (x, y) with no building in between (v3.2.2: they could start
   in the middle of a block, be pushed from one house into the next for good, and the wave never ended) */
static void wave_spot(int *x, int *y, int r)
{
    int x0 = *x, y0 = *y, a = (int)(rnd() & 4095);
    for (int k = 0; k < 32; k++, a += 341) {
        int q = r - (k / 12) * M(6), px = x0 + ((icos(a & 4095) * q) >> 14), py = y0 + ((isin(a & 4095) * q) >> 14);
        if (world_point_blocked(px, py, M(1)) || wall_between(px, py, x0, y0)) continue;
        *x = px; *y = py; return;
    }
    free_spot(x, y, M(10));
}
static void spawn_gunmen(int k0, int n, int model, int x, int y, int hp, int chase, int type)
{
    for (int k = 0; k < n && k0 + k < 9; k++) {
        int px = x, py = y;
        free_spot(&px, &py, M(3 + 2 * k));
        mission_ped(k0 + k, type, model, px, py, hp ? hp : 100);
        if (chase) peds[PED_MISSION0 + k0 + k].state = S_CHASE;
    }
}
static void car_on_road(Car *c, int x, int y)       /* a moving car on the nearest east-west road */
{
#ifdef NEWMAP
    /* new map: on the street nearest (x, y), in the right-hand lane, whichever way along it */
    int si = nav_nearest_seg(x, y, 1);
    if (si < 0) { c->x = Q8(x); c->y = Q8(y); return; }
    const NmSeg *sg = &nm_segs[si];
    int t = ((x - sg->mx) * sg->tx + (y - sg->my) * sg->ty) >> 14;
    int nd = (x - plx()) * sg->tx + (y - ply()) * sg->ty < 0;         /* v3.2: leading away from you, not into your arms */
    nav_place_seg(c, si, nd, clampi(nd ? -t : t, -sg->hl, sg->hl));
#else
    int road = clampi((y + M(32)) >> 10, 0, NB), at = clampi(x >> 10, 0, NB - 1);
    place_on_lane(c, 0, road, at, 10);
#endif
}
static void blip_car(Car *c, int col) { if (c->active) mblip(c->x >> 8, c->y >> 8, col); }
static int near_pt(int x, int y, int r) { return dist_approx(x - plx(), y - ply()) < r; }

#include "story_gen.h"
_Static_assert(NCHAINS == sizeof prog, "one progress byte per story");

static const MissionDef *story_def(void) { return mission < NJOBS ? &story_defs[mission] : 0; }
static const Step *cur_step(void) { const MissionDef *d = story_def(); return d && phase < d->nsteps ? &d->steps[phase] : 0; }
/* a job's place, old-map or DT() metres or a door's */
static void find_spot(int mx, int my, int kind, int *x, int *y)
{
    if (mx == -31000) door_spot(my, x, y); else mpos(M(1) * mx, M(1) * my, kind, x, y);
}
/* the start marker of job m, on whichever map */
static void story_marker(int m, int *x, int *y)
{
    find_spot(story_defs[m].sx, story_defs[m].sy, MP_WALK, x, y);
}
static const char *mission_name(int m) { return story_defs[m].title; }
static int job_cost(int id) { return story_defs[id].cost; }
static int chain_len(int c) { return chains[c].n; }
/* the job story c offers now, or -1 */
static int chain_job(int c)
{
    if (prog[c] >= chains[c].n || prog[0] < chains[c].unlock) return -1;
    return chains[c].first + prog[c];
}
static int side_done(void) { int n = 0; for (int c = 1; c < NCHAINS; c++) n += prog[c]; return n; }
static int side_total(void) { int n = 0; for (int c = 1; c < NCHAINS; c++) n += chain_len(c); return n; }
/* where every open job starts: worked out once each (job[c] is 1 + the job it is for) */
EWRAM_BSS static struct { u8 job[NCHAINS]; wpos16 x[NCHAINS], y[NCHAINS]; } open_job;
static int open_marker(int c)                        /* story c's next job, its marker known; -1: none */
{
    int id = chain_job(c);
    if (id < 0) return -1;
    if (open_job.job[c] != id + 1) {
        int x, y; story_marker(id, &x, &y);
        open_job.x[c] = (wpos16)x; open_job.y[c] = (wpos16)y; open_job.job[c] = (u8)(id + 1);
    }
    return id;
}
/* between jobs: the main story's marker and the nearest side job on the radar, the nearer one's beam on the street;
   walking into one starts it (or tells you what it takes) */
static void job_markers(void)
{
    int best = -1, bd = 0x7fffffff, md = 0x7fffffff;
    for (int c = 0; c < NCHAINS; c++) {
        if (open_marker(c) < 0) continue;
        int d = dist_approx(open_job.x[c] - plx(), open_job.y[c] - ply());
        if (!c) { md = d; mblip(open_job.x[0], open_job.y[0], 1); }
        else if (d < bd) { bd = d; best = c; }
    }
    if (best > 0) mblip(open_job.x[best], open_job.y[best], 5);
    int c = md <= bd ? 0 : best;
    if (md == 0x7fffffff && best < 0) return;
    mk_x = open_job.x[c]; mk_y = open_job.y[c]; mk_col = c ? 1 : 0;
    const int near = c ? bd : md;
    if (near >= M(5)) job_hold = 0;
    if (near < M(3.5) && job_hold && g_hud.msg_t <= 0 && g_hud.big_t <= 0 && !wanted) msg("WALK AWAY AND COME BACK", "TO START THE NEXT JOB", 3);
    if (near >= M(3.5) || wanted || job_hold) return;
    int id = chain_job(c), cost = job_cost(id);
    if (cost < 0 && !(life.homes & ~(1 << ROMANS_ROOM))) {
        if (g_hud.msg_t <= 0) msg("YOU NEED A PLACE OF YOUR OWN", "BUY A SAFEHOUSE (SEE THE MAP)", 4);
        return;
    }
    if (cost > pl.money && paid_job != id + 1) {
        if (g_hud.msg_t <= 0) {
            EWRAM_BSS static char need[36]; char *q = need;
            for (const char *a = "COME BACK WITH $"; *a; ) *q++ = *a++;
            num_str(q, cost); msg(need, "JOBS, RACES AND BUSINESSES PAY", 4);
        }
        return;
    }
    mission = id; run_chain = c;
    const MissionDef *d = &story_defs[id]; cutscene(d->intro, d->nintro, 1, d->giver);
}
static void job_start(int k)                         /* paid work: 0 a street race, 1 a delivery run */
{
    mission = k ? M_RUN : M_RACE; run_chain = NCHAINS;
    start_mission();
}
static void job_done(int id)
{
    if (run_chain >= NCHAINS) return;
    prog[run_chain]++;
    if (run_chain) {                                 /* the end of a side story leaves you something */
        const Chain *ch = &chains[run_chain];
        if (prog[run_chain] < ch->n) return;
        if (ch->gift >= 32) { life.fits |= (u8)(1 << (ch->gift - 32)); life.outfit = ch->gift - 32; msg("NEW CLOTHES", outfit_name[life.outfit], 6); return; }
        int best = -1, bd = 0x7fffffff, x, y;        /* the one nearest to where this story's people are */
        story_marker(id, &x, &y);
        for (int i = 0; i < nshops; i++) {
            int d = dist_approx(shops[i].x - x, shops[i].y - y);
            if (shops[i].type == ch->gift && d < bd) { bd = d; best = i; }
        }
        if (best >= 0 && !biz_owned(best)) {
            life.biz[best >> 3] |= (u8)(1 << (best & 7));
            msg("A BUSINESS OF YOUR OWN:", shop_names[ch->gift], 6);
            return;
        }
        pl.money += biz_price[ch->gift];             /* you had bought it already: its price in cash */
        return;
    }
    for (int c = 1; c < NCHAINS; c++) if (chains[c].unlock == prog[0]) msg(chains[c].who, chains[c].where, 7);
    story_after();
}

static void cp_forget(void);
static void story_start(void)
{
    const MissionDef *d = story_def();
    phase = 0; ssub = 0; ride = d->ride; cp_forget();
    msg(d->title, 0, 3);
}
static void step_done(void)
{
    const MissionDef *d = story_def();
    phase++; ssub = 0; time_left = -1; tail_mode = 0; spress = 0;
    if (phase >= d->nsteps) {
        EWRAM_BSS static char buf[24]; char *q = buf; const char *a = "JOB DONE  $";
        while (*a) *q++ = *a++;
        { char t[8]; int n = 0, v = d->pay; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *q++ = t[--n]; *q = 0; }
        if (run_chain >= NCHAINS) { buf[0] = 'P'; for (int i = 1; i < 9; i++) buf[i] = "PAID     "[i]; }
        reward(d->pay, buf);
        int who = d->after_who[(story_flags & d->after_bit) != 0];
        if (who) cutscene(d->after, d->nafter, 0, who); else if (d->after) dialog(d->after, d->nafter, 0);
    }
}

#ifdef NEWMAP
/* metres to drive from one place to another along the quickest streets; -1 = no way. The straight line is no
   measure of it: on Gull Island the road runs all the way round the golf course (v3.2.1). */
static int edge_at(int si, int x, int y)                 /* metres along its street from end a to a place on segment si */
{
    const NmSegRef *r = &nm_segref[si];
    const NmPt *P = nm_npts + nm_nedges[r->e].p0;
    int m = 0, k = r->k;
    for (int i = 1; i < k; i++) m += dist_approx(P[i].x - P[i - 1].x, P[i].y - P[i - 1].y);
    if (k > 0) m += dist_approx(x - P[k - 1].x, y - P[k - 1].y);
    return m >> 4;
}
static int street_len(int x0, int y0, int x1, int y1)
{
    int s0 = nav_nearest_seg(x0, y0, 1), s1 = nav_nearest_seg(x1, y1, 1);
    if (s0 < 0 || s1 < 0) return -1;
    int e0 = nm_segref[s0].e, e1 = nm_segref[s1].e;
    if (e0 == 0xFFFF || e1 == 0xFFFF) return -1;
    const NmEdge *E0 = &nm_nedges[e0], *E1 = &nm_nedges[e1];
    int m0 = edge_at(s0, x0, y0), m1 = edge_at(s1, x1, y1), best = e0 == e1 ? iabs(m1 - m0) : -1;
    for (int k = 0; k < 4; k++) {
        int n = k & 1 ? E0->b : E0->a, to = k & 2 ? E1->b : E1->a, hops = 0;
        int len = (k & 1 ? clampi(E0->len - m0, 0, 65535) : m0) + (k & 2 ? clampi(E1->len - m1, 0, 65535) : m1);
        while (n != to && hops++ < 60) {
            int v = nav_link(n, to);
            if (v < 0) break;
            const NmEdge *e = &nm_nedges[v >> 1];
            len += e->len; n = v & 1 ? e->a : e->b;
        }
        if (n == to && (best < 0 || len < best)) best = len;
    }
    return best;
}
#endif
/* the next stop of a round: a lane 150 to 350 m on, in the district the round started in, and in stimer the time it is worth */
static void next_stop(int mps)
{
#ifdef NEWMAP
    const u8 *dist = nm_dist_chunk;
    const int home = dist[(sy_dyn >> 10) * NM_NC + (sx_dyn >> 10)];
    int x0 = plx(), y0 = ply();
    for (int tries = 0; tries < 48; tries++) {
        int a = rnd() & 4095, r = rndr(M(150), M(350) - (tries > 24 ? M(120) : 0));
        int x = x0 + ((icos(a) * r) >> 14), y = y0 + ((isin(a) * r) >> 14);
        int cx = x >> 10, cy = y >> 10;
        if ((unsigned)cx >= NM_NC || (unsigned)cy >= NM_NC || (tries < 40 && dist[cy * NM_NC + cx] != home)) continue;
        int si = nav_nearest_seg(x, y, 1);
        if (si < 0) continue;
        const NmSeg *sg = &nm_segs[si];
        int lat = (rnd() & 1) ? sg->w8 : -sg->w8;
        x = sg->mx - ((lat * sg->ty) >> 14); y = sg->my + ((lat * sg->tx) >> 14);
        int d = dist_approx(x - x0, y - y0);
        if (d < M(100) || world_point_blocked(x, y, M(1))) continue;
        int road = street_len(x0, y0, x, y);
        if (tries < 40 && (road < 0 || road > 600)) continue;    /* no stop on the far side of a park or a river */
        step_x = x; step_y = y;
        d = (d >> 4) * 3 / 2; road = road * 5 / 4;
        stimer = (road > d ? road : d) * (TICKS / 16) / mps * 16;
        return;
    }
    step_x = garage_x; step_y = garage_y; stimer = 60 * TICKS;
#else
    step_x = garage_x; step_y = garage_y; stimer = 60 * TICKS; (void)mps;
#endif
}
/* someone who is coming along walks with you, and gets in when you get into a car close by */
static void ride_along(int dt)
{
    Ped *a = &peds[PED_ACTOR];
    if (!a->active) { ride = 0; return; }
    int dx = plx() - (a->x >> 8), dy = ply() - (a->y >> 8), d = dist_approx(dx, dy);
    if (pl.in_car >= 0 && d < M(12)) { a->active = 0; ride = 0; g_snd.door = 1; return; }
    const int c = cam_ang >> 8;                    /* at your side, out of the camera's way */
    if (pl.in_car < 0) { dx += isin(c) * M(1.6) >> 14; dy -= icos(c) * M(1.6) >> 14; }
    int e = dist_approx(dx, dy), go = e > M(a->state == S_FOLLOW ? 0.4 : 1.2);
    a->state = go ? S_FOLLOW : S_IDLE; a->run = 0;
    if (go) ped_move(a, iatan2(dy, dx), e > M(5) ? Q8(M(4.4)) : Q8(M(2)), dt, 1);
}
/* the end of a fight on a job: stars only if police are close enough to have noticed (jobs that want a chase say so: OP_HEAT) */
/* v3.2: the car you are after stands and waits until you are in a car and close (or walk right up to it): it used to
   drive off, or into you, while you were still looking for one */
static void run_off(Car *mc, int range, int speed)
{
    int d = dist_approx((mc->x >> 8) - plx(), (mc->y >> 8) - ply());
    if (d > (pl.in_car >= 0 ? range : M(14)) || pl.in_car == SLOT_MISSION) return;
    swave = 1; mc->ai = AI_TRAFFIC; mc->speed = Q8(speed); mc->wait = 1; nav_target(mc);
}
static int job_fight(void)
{
    if (mstate != 1) return 0;
    int op = story_def()->steps[phase].op;
    return op == OP_KILL || op == OP_WRECK || op == OP_BOSS || op == OP_DEFEND || op == OP_HUNT || op == OP_CHASE;
}
static __attribute__((noinline)) void checkpoint(const Step *s);
static void job_noise(void) { if (cop_nearby(M(45))) crime(prog[0] < 8 ? 1 : 2); }   /* early on you have no gun: one star, they only arrest */
static void story_update(int dt)
{
    mtimer += dt;
    if (ride) ride_along(dt);
    if (time_left >= 0) { time_left -= dt; if (time_left <= 0) { time_left = -1; mission_fail("OUT OF TIME"); return; } }
    const Step *st = cur_step();
    if (!st) return;
    Car *mc = &cars[SLOT_MISSION];
    int first = ssub == 0;
    if (first) checkpoint(st);
    if (first) {                                   /* where this step happens, worked out once */
        static const u8 kind_of[] = { [OP_CAR] = MP_KERB, [OP_DROP] = MP_LANE, [OP_WRECK] = MP_KERB, [OP_CHASE] = MP_LANE, [OP_TAIL] = MP_LANE, [OP_PICKUP] = MP_WALK };
        int kind = st->op < (int)sizeof kind_of ? kind_of[st->op] : MP_WALK;
        if (st->op == OP_GO && (st->flags & (F_CAR | F_MCAR))) kind = MP_LANE;
        if (st->x == NOWHERE) { step_x = sx_dyn; step_y = sy_dyn; step_h = st->arg * 1024; }
        else {
            mp_head = st->arg * 1024;
            find_spot(st->x, st->y, kind, &step_x, &step_y); step_h = mp_head;
        }
    }
    int X = step_x, Y = step_y;
    if (talk_n > 0 && pl.in_car >= 0 && !ride) {            /* people talk while you drive: a line when the last message is gone */
        if (talk_t > 0) talk_t -= dt;
        else if (g_hud.msg_t <= 0) {
            if (told(talk_pg->cond)) { msg(talk_pg->l1, talk_pg->l2, 4); g_hud.msg_low = 7;   /* clear of the health and nitro bars */
                talk_t = 5 * TICKS; }
            talk_pg++; talk_n--;
        }
    }
    if (first) {
        ssub = 1; stimer = 0; scount = 0; swave = 0;
        if (st->m1) msg(st->m1, st->m2, 5);
        if (st->t > 0 && (st->op == OP_GO || st->op == OP_DROP || st->op == OP_PICKUP)) time_left = st->t * TICKS;
    }
    switch (st->op) {
    case OP_GO: {
        int r = (st->flags & F_FOOT) ? M(2.5) : M(7);
        mk_x = X; mk_y = Y; mk_col = 1; mblip(X, Y, 2);
        if ((st->flags & F_MCAR) && (!mc->active || IS_WRECK(mc))) { mission_fail("THE CAR IS WRECKED"); break; }
        int ok = near_pt(X, Y, r);
        if (st->flags & F_FOOT) ok = ok && pl.in_car < 0;
        if (st->flags & F_CAR) ok = ok && pl.in_car >= 0 && iabs(cars[pl.in_car].speed) < Q8(M(8));
        if (st->flags & F_MCAR) ok = ok && pl.in_car == SLOT_MISSION && iabs(mc->speed) < Q8(M(8));
        if ((st->flags & F_LOSE) && wanted > 0) { ok = 0; if (near_pt(X, Y, r)) msg("LOSE THE COPS FIRST", 0, 1); }
        if ((st->flags & (F_CAR | F_MCAR)) && pl.in_car < 0 && near_pt(X, Y, r) && g_hud.msg_t <= 0) msg("YOU NEED TO BE IN A CAR", 0, 2);
        if (ok) step_done();
        break; }
    case OP_CAR:                                   /* get in the job's car */
        if (first && !(st->flags & F_KEEP)) park_car(SLOT_MISSION, st->model, X, Y, step_h, 0);
        if (!mc->active || IS_WRECK(mc)) { mission_fail("THE CAR IS WRECKED"); break; }
        if (pl.in_car == SLOT_MISSION) { mc->ai = AI_NONE; mc->brk |= CAR_AWAKE; step_done(); break; }
        blip_car(mc, 2);
        break;
    case OP_DROP:
        if (!mc->active || IS_WRECK(mc)) { mission_fail("THE CAR IS WRECKED"); break; }
        if (pl.in_car == SLOT_MISSION) { mk_x = X; mk_y = Y; mk_col = 1; mblip(X, Y, 2); }
        else { blip_car(mc, 2); if (first) msg("GET BACK IN THE CAR", 0, 2); }
        if ((st->flags & F_LOSE) && wanted > 0) break;
        if (pl.in_car == SLOT_MISSION && near_pt(X, Y, M(8)) && iabs(mc->speed) < Q8(M(7))) step_done();
        break;
    case OP_KILL: case OP_BOSS: {
        if (first) {
            int type = (st->flags & F_FLEE) ? P_TARGET : P_GUARD;
            if (st->op == OP_BOSS) {
                mission_ped(0, P_GUARD, st->model, X, Y, st->t ? st->t : 600);
                spawn_gunmen(1, st->n, st->arg ? PED_COP : PED_GREY, X, Y, 110, 0, P_GUARD);
            } else spawn_gunmen(0, st->n, st->model, X, Y, st->t, st->flags & F_HERE, type);
        }
        int left = 0, cnt = st->op == OP_BOSS ? st->n + 1 : st->n;
        for (int k = 0; k < cnt && k < 9; k++) {
            Ped *g = &peds[PED_MISSION0 + k];
            if (g->active && !g->down) { left++; mblip(g->x >> 8, g->y >> 8, 3); }
        }
        if ((st->flags & F_FLEE) && left && dist_approx((peds[PED_MISSION0].x >> 8) - plx(), (peds[PED_MISSION0].y >> 8) - ply()) > M(170)) { mission_fail("HE GOT AWAY"); break; }
        if (!left) { job_noise(); if (cnt > 0) { sx_dyn = peds[PED_MISSION0].x >> 8; sy_dyn = peds[PED_MISSION0].y >> 8; } step_done(); }
        break; }
    case OP_WRECK: {
        if (first) {
            int rx[3], ry[3], gx, gy;
            kerb_row(M(1) * st->x, M(1) * st->y, 3, M(7), rx, ry, &gx, &gy);
            for (int k = 0; k < st->n && k < 3; k++) park_car(gang_slot[k], st->model, rx[k], ry[k], mp_head, 0);
            if (st->arg) spawn_gunmen(0, st->arg, st->t ? PED_COP : PED_GREEN, gx, gy, 100, 0, P_GUARD);
        }
        int left = 0;
        for (int k = 0; k < st->n && k < 3; k++) { Car *g = &cars[gang_slot[k]]; if (g->active && !IS_WRECK(g)) { left++; blip_car(g, 3); } }
        for (int k = 0; k < st->arg; k++) { Ped *g = &peds[PED_MISSION0 + k]; if (g->active && !g->down) mblip(g->x >> 8, g->y >> 8, 3); }
        if (!left) { job_noise(); step_done(); }
        break; }
    case OP_CHASE:                                 /* a car runs: wreck it, or (F_BAIL) ride its bumper until the driver gives up */
        if (first) {
            park_car(SLOT_MISSION, st->model, 0, 0, 0, 0);
            car_on_road(mc, X, Y);
            mc->ai = AI_NONE; mc->brk |= CAR_AWAKE; mc->speed = 0;
        }
        if (!swave && mc->active && !IS_WRECK(mc)) run_off(mc, M(120), M(10));
        blip_car(mc, 3);
        if (!mc->active || IS_WRECK(mc)) { job_noise(); sx_dyn = mc->x >> 8; sy_dyn = mc->y >> 8; step_done(); break; }
        {
            int dd = dist_approx((mc->x >> 8) - plx(), (mc->y >> 8) - ply());
            if (swave && dd > M(st->t ? st->t : 240)) { mission_fail("THEY GOT AWAY"); break; }
            EWRAM_BSS static int pinned;                             /* v3.2: boxed in and going nowhere: the engine gives up */
            if (first || dd > M(9) || iabs(mc->speed) > Q8(M(1.5))) pinned = 0;
            else if (swave && !(st->flags & F_BAIL) && (pinned += dt) > 5 * TICKS && mc->dmg < CAR_FIRE) { mc->dmg = CAR_FIRE; burning = 1; msg("IT'S ON FIRE!", "GET CLEAR", 3); }
            if (st->flags & F_BAIL) {
                if (pl.in_car >= 0 && dd < M(9)) spress += dt; else if (spress > 0) spress -= dt / 4;
                if (spress >= 4 * TICKS) {
                    mc->ai = AI_NONE; mc->brk |= CAR_AWAKE; mc->speed = 0; mc->vx = mc->vy = 0;
                    sx_dyn = mc->x >> 8; sy_dyn = mc->y >> 8;
                    msg("THE DRIVER BAILED!", 0, 3);
                    step_done();
                }
            }
        }
        break;
    case OP_TAIL:                                  /* follow without being seen: not closer than 15 m, not further than 110 m */
        if (first) {
            park_car(SLOT_MISSION, st->model, 0, 0, 0, 0);
            car_on_road(mc, X, Y);
            mc->ai = AI_NONE; mc->brk |= CAR_AWAKE; mc->speed = 0; tail_mode = 1;
        }
        if (!swave && mc->active && !IS_WRECK(mc)) run_off(mc, M(90), M(5));
        blip_car(mc, 3);
        if (!mc->active || IS_WRECK(mc)) { mission_fail("YOU WRECKED THE CAR YOU WERE TAILING"); break; }
        {
            int dd = dist_approx((mc->x >> 8) - plx(), (mc->y >> 8) - ply());
            if (!swave) break;
            EWRAM_BSS static int apart;
            tail_mode = dd > M(95) ? 3 : dd > M(65) ? 2 : 1;          /* v3.13: a slow stretch when you fall behind, so one bump doesn't cost the job */
            if (dd <= M(110)) apart = 0;
            else if ((apart += dt) < dt * 2) msg("YOU'RE LOSING THEM!", 0, 2);
            if (dd > M(190) || apart > 12 * TICKS) { mission_fail("YOU LOST THEM"); break; }
            if (dd < M(13) && pl.in_car >= 0 && iabs(cars[pl.in_car].speed) > Q8(M(2))) { scount += dt; if (scount > 3 * TICKS) { mission_fail("YOU WERE SPOTTED"); break; } if (scount < dt * 2) msg("TOO CLOSE! BACK OFF", 0, 2); }
            else scount = 0;
            stimer += dt;
            if (stimer >= st->t * TICKS) {
                tail_mode = 0; mc->ai = AI_NONE; mc->brk |= CAR_AWAKE; mc->speed = 0; mc->vx = mc->vy = 0;
                sx_dyn = mc->x >> 8; sy_dyn = mc->y >> 8;
                step_done();
            }
        }
        break;
    case OP_DEFEND:                                /* waves of gunmen come for a spot; stay and fight */
        mk_x = X; mk_y = Y; mk_col = 1;
        if (!near_pt(X, Y, M(70))) { mission_fail("YOU LEFT THEM UNPROTECTED"); break; }
        if (first || mission_peds_down(0, 3)) {
            if (!first) swave++;
            if (swave >= st->n) { job_noise(); step_done(); break; }
            int wx = X, wy = Y; wave_spot(&wx, &wy, M(26));
            spawn_gunmen(0, 3, st->model, wx, wy, 100, 1, P_GUARD);
            if (!first) msg(swave == st->n - 1 ? "LAST WAVE!" : "MORE ARE COMING", 0, 2);
        }
        for (int k = 0; k < 3; k++) { Ped *g = &peds[PED_MISSION0 + k]; if (g->active && !g->down) mblip(g->x >> 8, g->y >> 8, 3); }
        break;
    case OP_HUNT: {                                /* cars come after you: wreck them, or (F_LOSE) shake them */
        EWRAM_BSS static int unseen[2], away[2]; EWRAM_BSS static u8 gone;
        if (first) { away[0] = away[1] = 0; gone = 0; unseen[0] = unseen[1] = 0; }
        if (first)
            for (int k = 0; k < st->n && k < 2; k++) {
                Car *h = &cars[gang_slot[k]];
                park_car(gang_slot[k], st->model, 0, 0, 0, 0);
                spawn_traffic_near(h);
                h->mods = 0; h->model = st->model; h->ai = AI_RIVAL; h->police = 0; h->crew = 0; h->speed = Q8(M(15)); h->stuck = 0; h->rev = 0;
            }
        int left = 0;
        for (int k = 0; k < st->n && k < 2; k++) {
            Car *h = &cars[gang_slot[k]];
            if (!h->active || IS_WRECK(h)) continue;
            if (st->flags & F_LOSE) {                   /* v3.2: lost when far off, or out of his sight for a while */
                int hd = dist_approx((h->x >> 8) - plx(), (h->y >> 8) - ply());
                if (hd > M(55) && wall_between(h->x >> 8, h->y >> 8, plx(), ply())) unseen[k] += dt; else if (unseen[k] > 0) unseen[k] -= dt >> 1;
                if (hd > M(170) || unseen[k] > 5 * TICKS) { h->ai = AI_NONE; h->brk |= CAR_AWAKE; h->speed = 0; if (hd > M(120)) h->active = 0; unseen[k] = 0; gone |= 1 << k; }
                if (gone >> k & 1) continue;
            }
            else {                                      /* v3.2: left behind or stuck round some corner: he finds another way to you */
                int hd = dist_approx((h->x >> 8) - plx(), (h->y >> 8) - ply());
                if (hd < M(60)) away[k] = 0; else if ((away[k] += dt) > (hd > M(150) ? 4 : 12) * TICKS && pl.in_car != gang_slot[k]) {
                    Car old = *h; int dmg = h->dmg, was_burn = h->burn; away[k] = 0;
                    if (dmg < CAR_FIRE) { spawn_traffic_near(h); h->mods = 0; h->model = st->model; h->ai = AI_RIVAL; h->police = 0; h->crew = 0; h->speed = Q8(M(15)); h->stuck = 0; h->rev = 0; h->dmg = dmg; h->burn = was_burn; if (!h->active) *h = old; }
                }
            }
            left++; blip_car(h, 3);
        }
        if (!left) { sx_dyn = plx(); sy_dyn = ply(); step_done(); }
        break; }
    case OP_HEAT:
        if (first && wanted < st->n) { wanted = st->n; wanted_cool = 0; }
        if (wanted == 0) step_done();
        break;
    case OP_SURVIVE:
        if (wanted < st->n) { wanted = st->n; wanted_cool = 0; }
        if (first) time_left = -1;
        stimer += dt;
        if (stimer >= st->t * TICKS) step_done();
        break;
    case OP_SPOT:                                  /* stand on the spot (on foot) for two seconds */
        mk_x = X; mk_y = Y; mk_col = 1; mblip(X, Y, 2);
        if (pl.in_car < 0 && near_pt(X, Y, M(2.2))) { stimer += dt; if (stimer >= 2 * TICKS) { g_snd.sfx |= SFX_PICKUP; msg(st->m2 ? st->m2 : "GOT IT", 0, 2); step_done(); } }
        else stimer = 0;
        break;
    case OP_SAY:
        step_done();
        dialog(story_says[st->n].pg, story_says[st->n].n, 0);
        break;
    case OP_TALK: talk_pg = story_talks[st->n].pg; talk_n = story_talks[st->n].n; talk_t = 0; step_done(); break;
    case OP_IF: if (!told(st->n)) phase++; step_done(); break;
    case OP_NOP: step_done(); break;
    case OP_FLAG: story_flags |= st->n; step_done(); break;
    case OP_CASH: pl.money += st->t * 10; step_done(); break;
    case OP_FORK: {                                /* two places to choose from: this step's sets the flag, the next one's clears it */
        static int fx, fy;
        if (first) find_spot(st[1].x, st[1].y, MP_WALK, &fx, &fy);
        int d0 = dist_approx(X - plx(), Y - ply()), d1 = dist_approx(fx - plx(), fy - ply());
        mblip(X, Y, 2); mblip(fx, fy, 2);
        mk_x = d0 < d1 ? X : fx; mk_y = d0 < d1 ? Y : fy; mk_col = 1;
        int dn = d0 < d1 ? d0 : d1;                /* on the way in it says again what this place means */
        if (dn < M(45) && dn > M(pl.in_car >= 0 ? 6 : 2) && g_hud.msg_t <= 0) msg(d0 < d1 ? st->m1 : st->m2, 0, 2);
        if (pl.in_car >= 0) { if (dn < M(6) && g_hud.msg_t <= 0) msg("GET OUT AND WALK IN", 0, 2); break; }
        if (d0 < M(2.5)) { story_flags |= st->n; phase++; step_done(); }
        else if (d1 < M(2.5)) { story_flags &= ~st->n; phase++; step_done(); }
        break; }
    case OP_GIVE:
        pl.owned |= (u8)(1 << (st->n - 1)); if (pl.ammo[st->n] < st->t) pl.ammo[st->n] = st->t; pl.weapon = st->n;
        g_snd.sfx |= SFX_SWAP;
        step_done();
        break;
    case OP_CHOICE: {                              /* kill them, or walk up to them */
        Ped *t = &peds[PED_MISSION0];
        if (first) {
            if (near_pt(X, Y, M(9))) free_spot(&X, &Y, M(12));      /* not right where you stand */
            mission_ped(0, P_CIV, st->model, X, Y, 100); t->state = S_IDLE;
        }
        mblip(t->x >> 8, t->y >> 8, 3);
        if (t->down) { story_flags &= ~st->n; step_done(); break; }
        if (pl.in_car < 0 && dist_approx((t->x >> 8) - plx(), (t->y >> 8) - ply()) < M(1.8)) {
            story_flags |= st->n; t->active = 0; step_done();
        }
        t->state = S_IDLE;
        break; }
    case OP_ROUNDS: {                              /* n stops, one after the other, against the clock (t m/s along the streets) */
        if (first) { scount = 0; swave = 0; sx_dyn = plx(); sy_dyn = ply(); next_stop(st->t); time_left = -1; }
        mk_x = step_x; mk_y = step_y; mk_col = 1; mblip(step_x, step_y, 2);
        g_hud.race_total = st->n; g_hud.race_cp = scount;
        if (!swave) {                              /* the clock starts when you are in a car */
            if (pl.in_car < 0) { if (g_hud.msg_t <= 0) msg("GET IN A CAR", "THE CLOCK STARTS THEN", 2); break; }
            swave = 1; time_left = stimer + 6 * TICKS;
        }
        if (pl.in_car < 0 || !near_pt(step_x, step_y, M(9))) break;
        if ((st->flags & F_CAR) && iabs(cars[pl.in_car].speed) > Q8(M(6))) break;
        g_snd.sfx |= SFX_PICKUP;
        if (++scount >= st->n) { g_hud.race_total = 0; step_done(); break; }
        stimer = 0; next_stop(st->t);
        time_left += stimer + ((st->flags & F_CAR) ? 3 * TICKS : 0);
        break; }
    case OP_PICKUP: {                              /* a friend waits at the spot: pull up next to them */
        Ped *f = &peds[PED_MISSION0 + 9];
        if (first) { mission_ped(9, P_CIV, st->model, X, Y, 100); f->state = S_IDLE; }
        if (f->down) { mission_fail("THEY'RE DEAD"); break; }
        mk_x = X; mk_y = Y; mk_col = 1; mblip(X, Y, 2);
        f->state = S_IDLE;
        if (pl.in_car >= 0 && near_pt(X, Y, M(8)) && iabs(cars[pl.in_car].speed) < Q8(M(3))) {
            f->active = 0; g_snd.door = 1; step_done();
        } else if (pl.in_car < 0 && near_pt(X, Y, M(6)) && g_hud.msg_t <= 0) msg("COME BACK IN A CAR", 0, 2);
        break; }
    }
}

static void story_after(void)
{
    /* the title of an act when it begins */
    for (unsigned i = 0; i < sizeof acts / sizeof acts[0]; i++) if (prog[0] == acts[i].at) act_due = acts[i].title;
    if (prog[0] == NMAIN) { act_due = "THE END"; credits_due = 1; }
}

/* ------------------------------------------------------------ respawn */
/* put the player on a clear spot about r from (mx, my), on the pavement if there is one; 0: nowhere */
static int stand_near(int mx, int my, int r)
{
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < 16; k++) {
            int a = k * 256, x = mx + ((icos(a) * r) >> 14), y = my + ((isin(a) * r) >> 14);
            if (world_point_blocked(x, y, M(0.8)) || wall_between(mx, my, x, y) || (!pass && ground_mat(x, y) >= TM_ROAD && ground_mat(x, y) != TM_PATH)) continue;
            pl.x = Q8(x); pl.y = Q8(y); pl.head = Q8((a + 2048) & 4095); cam_ang = pl.head;
            return 1;
        }
    return 0;
}
/* killed on a job: back to the light where it starts */
static int back_to_job(void)
{
    if (run_chain >= NCHAINS || open_marker(run_chain) < 0 || !stand_near(open_job.x[run_chain], open_job.y[run_chain], M(8))) return 0;
    job_hold = 0; msg("TAKE A BREATH.", "WALK INTO THE LIGHT TO TRY AGAIN", 5);
    return 1;
}
/* v3.2 checkpoints: the start of a fight, a chase or a hunt well away from the job's own light. Killed after that, you try
   again from there (three times; then the job starts over), with a car at the kerb if you came in one. */
EWRAM_BSS static struct { int x, y, dx, dy; u16 model, mcar; u8 job, phase, tries, set; } cp;
static void cp_forget(void) { cp.set = 0; }
static int job_car(void)                             /* does the rest of the job need the job's car as it is now? */
{
    const MissionDef *d = story_def();
    for (int i = cp.phase; i < d->nsteps; i++) {
        const Step *s = &d->steps[i];
        if ((s->op == OP_CAR && !(s->flags & F_KEEP)) || s->op == OP_CHASE || s->op == OP_TAIL) return 0;
        if (s->op == OP_DROP || s->op == OP_CAR || (s->op == OP_GO && (s->flags & F_MCAR))) return 1;
    }
    return 0;
}
static __attribute__((noinline)) void checkpoint(const Step *s)
{
    if (s->op != OP_KILL && s->op != OP_WRECK && s->op != OP_CHASE && s->op != OP_DEFEND && s->op != OP_HUNT && s->op != OP_BOSS && s->op != OP_HEAT) return;
    if (cp.set && cp.job == mission && cp.phase == phase) return;       /* this is the second try */
    if (run_chain >= NCHAINS || dist_approx(open_job.x[run_chain] - plx(), open_job.y[run_chain] - ply()) < M(200)) return;
    cp.set = 1; cp.job = (u8)mission; cp.phase = (u8)phase; cp.tries = 0; cp.x = plx(); cp.y = ply(); cp.dx = sx_dyn; cp.dy = sy_dyn;
    cp.mcar = job_car() ? cars[SLOT_MISSION].model : 0;
    cp.model = !cp.mcar && pl.in_car >= 0 && pl.in_car != SLOT_MISSION && !cars[pl.in_car].police ? cars[pl.in_car].model : 0;
}
static int back_to_checkpoint(void)
{
    if (!cp.set || cp.job != mission || cp.tries >= 3 || !stand_near(cp.x, cp.y, M(3))) return 0;
    cp.tries++;
    story_clear();
    for (int i = 0; i < 3; i++) if (gang_slot[i] != SLOT_MISSION) cars[gang_slot[i]].active = 0;
    for (int i = PED_MISSION0; i < PED_ACTOR; i++) peds[i].active = 0;
    phase = cp.phase; ssub = 0; time_left = -1; ride = 0; sx_dyn = cp.dx; sy_dyn = cp.dy;
    if (cp.model || cp.mcar) {
        int s = cp.mcar ? SLOT_MISSION : free_slot();        /* (kerb_row takes places of the old map: not for this) */
        Car *c = &cars[s];
        park_car(s, cp.mcar ? cp.mcar : cp.model, 0, 0, 0, 0);
        car_on_road(c, cp.x, cp.y); c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0;
        stand_near(c->x >> 8, c->y >> 8, M(3.5));
    }
    return 1;
}
static void respawn_player(void)
{
    foot_stop();
    int arrested = pl.dead_kind == 1, again = !arrested && mstate == 1;       /* v3.2: killed on a job: back where it started */
    if (arrested) st.busted++; else st.wasted++;
    if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; cars[pl.in_car].brk |= CAR_AWAKE; pl.in_car = -1; }
    pl.x = Q8(arrested ? station_x : hosp_x); pl.y = Q8(arrested ? station_y : hosp_y); pl.head = Q8(0);
    cam_ang = pl.head; foot_travel = 0;
    pl.hp = 100;
    if (arrested) { pl.owned = 0; pl.weapon = 0; pl.ammo[1] = pl.ammo[2] = pl.ammo[3] = pl.ammo[4] = pl.ammo[5] = 0; pl.money -= pl.money / 10; }
    else { pl.money -= 100; if (pl.money < 0) pl.money = 0; }
    wanted = 0; wanted_cool = 0; heat = 0;
#ifdef DEBUG_WANTED                            /* test builds: start with the police after you */
    wanted = DEBUG_WANTED;
#endif
    for (int i = 0; i < NPOLICE; i++) cars[SLOT_POLICE0 + i].active = 0;
    for (int i = PED_CREW0; i < PED_MISSION0; i++) peds[i].active = 0;
    if (again && back_to_checkpoint()) { big("ONE MORE TIME", 0, 3); g_hud.scene++; return; }
    if (mstate == 1) mission_fail(arrested ? "BUSTED" : "WASTED");   /* MISSION FAILED shows as the screen fades in */
    if (again && back_to_job()) ;
    else big(0, 0, 0);
    g_hud.scene++;                               /* fade through black to the hospital or station */
}

/* ------------------------------------------------------------ init */
/* Parked cars: a fixed pool of slots that follows the player. A parked car that is left far
   behind (and nobody is using) is moved to a free kerb 80-140 m ahead of you, out of sight. */
static const u16 park_models[] = {
    CAR_COUPE_BLUE, CAR_COUPE_BLACK, CAR_MUSCLE_ORANGE, CAR_MUSCLE_SILVER, CAR_HATCH_LIME, CAR_HATCH_WHITE,
    CAR_SUPER_RED, CAR_SUPER_YELLOW, CAR_SEDAN_SILVER, CAR_SEDAN_BLUE, CAR_TAXI, CAR_SUV_BLACK,
    CAR_SUV_WHITE, CAR_HATCH5_RED, CAR_HATCH5_GREEN, CAR_PICKUP_WHITE, CAR_PICKUP_BLUE, CAR_VAN_WHITE,
    CAR_WAGON_BROWN, CAR_TUNER_GREEN, CAR_LUXURY_BLACK, CAR_MINIVAN_SILVER, CAR_BOXTRUCK_WHITE, CAR_YACHT_MAROON,
    CAR_SEDAN00, CAR_SUV00, CAR_PICKUP00, CAR_WAGON00, CAR_TAXI90, CAR_SUV90,
    CAR_MINIVAN90, CAR_SEDAN80, CAR_WEDGE80, CAR_VAN80, CAR_CLASSIC_PICKUP, CAR_SEDAN_SILVER,
    CAR_SEDAN_BLUE, CAR_SEDAN80, CAR_SEDAN00, CAR_SUV_BLACK, CAR_SUV_WHITE, CAR_SUV00,
    CAR_SUV90, CAR_MINIVAN_SILVER, CAR_MINIVAN90, CAR_PICKUP_WHITE, CAR_PICKUP00, CAR_HATCH_WHITE,
    CAR_HATCH5_RED, CAR_HATCH5_GREEN, CAR_WAGON00, CAR_WAGON_BROWN, CAR_TAXI, CAR_TAXI90,
    CAR_VAN_WHITE, CAR_COUPE_BLACK, CAR_MUSCLE_ORANGE, CAR_MUSCLE_SILVER, CAR_SUPER_RED, CAR_SUPER_YELLOW,
    CAR_TUNER_GREEN, CAR_LUXURY_BLACK, CAR_WEDGE80, CAR_CLASSIC_PICKUP,
#define VEHICLE(id, name, ...) id,
#include "borough.inc"
#undef VEHICLE
};
static int park_spot(Car *c, int dmin, int dmax)
{
#ifdef NEWMAP
    /* new map: at the kerb of a random street segment in the chunks round the player, facing the
       way that side's traffic goes, never in a junction */
    for (int tries = 0; tries < 28; tries++) {
        int cx = (plx() >> 10) + rndr(-2, 2), cy = (ply() >> 10) + rndr(-2, 2);
        if ((unsigned)cx >= NM_NC || (unsigned)cy >= NM_NC) continue;
        const NmChunk *ch = &nm_crec[nm_ctab[cy * NM_NC + cx]];
        if (!ch->n) continue;
        const NmSeg *sg = &nm_segs[nm_refs[ch->list + rnd() % ch->n]];
        if (sg->cls == NM_C_HIGHWAY || sg->hl < M(10)) continue;
        int t = rndr(-(sg->hl - M(6)), sg->hl - M(6)), side = (rnd() & 1) ? 1 : -1;
        int lat = side * (sg->w8 * 2 - M(1.2));
        int x = sg->mx + ((t * sg->tx - lat * sg->ty) >> 14), y = sg->my + ((t * sg->ty + lat * sg->tx) >> 14);
        int d = dist_approx(x - plx(), y - ply());
        if (d < dmin || d > dmax) continue;
        {   /* v3.2: not within 18 m of a crossing, where it stood in the way of every car that turned */
            const NmSegRef *r = &nm_segref[sg - nm_segs];
            if (r->e == 0xFFFF) continue;
            const NmNode *na = &nm_nnodes[nm_nedges[r->e].a], *nb = &nm_nnodes[nm_nedges[r->e].b];
            if (dist_approx(na->x - x, na->y - y) < M(18) || dist_approx(nb->x - x, nb->y - y) < M(18)) continue;
        }
        int cell = nm_cell(x, y);
        if (cell >= NM_JUNCTION || nm_seg_of(cell) != sg || world_point_blocked(x, y, M(1.5))) continue;
        int busy = 0;
        for (int k = 0; k < MAX_CARS && !busy; k++)
            if (cars[k].active && &cars[k] != c && dist_approx((cars[k].x >> 8) - x, (cars[k].y >> 8) - y) < M(7)) busy = 1;
        if (busy) continue;
        int a = iatan2(sg->ty, sg->tx);
        c->x = Q8(x); c->y = Q8(y); c->head = Q8(side > 0 ? (a + 2048) & 4095 : a);   /* parked facing that side's traffic */
        c->mods = 0; c->model = random_model(park_models, sizeof park_models / sizeof park_models[0]); c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = 0; c->active = 1; c->police = 0;
        c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0;
        return 1;
    }
    return 0;
#endif
    int pbx = plx() >> 10, pby = ply() >> 10;
    for (int tries = 0; tries < 10; tries++) {
        int axis = rnd() & 1;
        int road = clampi((axis ? pbx : pby) + rndr(-2, 3), 0, NB);
        int seg = clampi((axis ? pby : pbx) + rndr(-2, 2), 0, NB - 1);
        int side = (rnd() & 1) ? 1 : -1;
        if ((road == 0 && side < 0) || (road == NB && side > 0)) side = -side;
        int along = seg * 1024 + M(rndr(22, 52)), off = ROAD_C(road) + side * M(4.9);
        int x = axis ? off : along, y = axis ? along : off;
        int d = dist_approx(x - plx(), y - ply());
        if (d < dmin || d > dmax) continue;
        int busy = 0;
        for (int k = 0; k < MAX_CARS && !busy; k++)
            if (cars[k].active && &cars[k] != c && dist_approx((cars[k].x >> 8) - x, (cars[k].y >> 8) - y) < M(7)) busy = 1;
        if (busy) continue;
        c->x = Q8(x); c->y = Q8(y);
        if (axis == 0) c->head = Q8(side < 0 ? 0 : 2048); else c->head = Q8(side > 0 ? 1024 : 3072);
        c->mods = 0; c->model = random_model(park_models, sizeof park_models / sizeof park_models[0]); c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = 0; c->active = 1; c->police = 0;
        c->kx = c->ky = c->spin = 0; c->dmg = 0; c->burn = 0;
        return 1;
    }
    return 0;
}
#define PARKED_NEAR 12
static void spawn_parked(void)
{
    for (int n = SLOT_PARKED0; n < SLOT_PARKED_END; n++)
        if (n >= SLOT_PARKED0 + PARKED_NEAR || !park_spot(&cars[n], M(12), M(150))) cars[n].active = 0;
}
__attribute__((always_inline)) static inline void recycle_parked(void)
{
    static int rr;
    int i = SLOT_PARKED0 + rr;
    rr = (rr + 1) % (SLOT_PARKED_END - SLOT_PARKED0);
    Car *c = &cars[i];
    if (pl.in_car == i) return;
    if (c->active && (c->ai != AI_NONE || c->burn > 0 || dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) < M(160))) return;
    /* keep about as many parked cars around you as the old small map had (it spread 29 over the whole city) */
    int n = 0;
    for (int k = SLOT_PARKED0; k < SLOT_PARKED_END && n <= PARKED_NEAR; k++) n += cars[k].active && cars[k].ai == AI_NONE;
    if (c->active) { c->active = 0; n--; }
    if (n < PARKED_NEAR) park_spot(c, M(80), M(140));
}

typedef struct { s16 x, y; s16 head; } Lamp;
#define MAX_LAMPS ((NB + 1) * NB * 4)
EWRAM_BSS static Lamp lamps[MAX_LAMPS];
static int nlamps;

static void spawn_lamps(void)
{
    nlamps = 0;
    for (int road = 0; road <= NB; road++)
    for (int seg = 0; seg < NB; seg++)
    for (int axis = 0; axis < 2; axis++)
    for (int side = -1; side <= 1; side += 2) {
        if ((road == 0 && side < 0) || (road == NB && side > 0)) continue;
        if (nlamps >= MAX_LAMPS) return;
        Lamp *l = &lamps[nlamps++];
        int along = seg * 1024 + M(side > 0 ? 30 : 46);
        int off = ROAD_C(road) + side * M(6.7);
        if (axis == 0) { l->x = along; l->y = off; l->head = side > 0 ? 3072 : 1024; }
        else           { l->x = off; l->y = along; l->head = side > 0 ? 2048 : 0; }
    }
}
/* lamps sorted into city blocks, so a frame only looks at the blocks around the camera */
EWRAM_BSS static u16 lamp_start[NBLK], lamp_count[NBLK];
static int lamp_block(const Lamp *l) { return clampi(l->y >> 10, 0, NB - 1) * NB + clampi(l->x >> 10, 0, NB - 1); }
static void bucket_lamps(void)
{
    extern u8 car_arena[]; Lamp *const tmp = (Lamp *)(void *)car_arena;      /* (no car's picture is in there yet) */
    EWRAM_BSS static u16 fill[NBLK];
    for (int b = 0; b < NBLK; b++) lamp_count[b] = 0;
    for (int i = 0; i < nlamps; i++) lamp_count[lamp_block(&lamps[i])]++;
    int at = 0;
    for (int b = 0; b < NBLK; b++) { lamp_start[b] = (u16)at; at += lamp_count[b]; }
    for (int b = 0; b < NBLK; b++) fill[b] = lamp_start[b];
    for (int i = 0; i < nlamps; i++) tmp[fill[lamp_block(&lamps[i])]++] = lamps[i];
    for (int i = 0; i < nlamps; i++) lamps[i] = tmp[i];
}

/* ------------------------------------------------------------ street props */
typedef struct { s16 x, y; u16 frame; s16 head; s16 h; } Prop;     /* head < 0: no view angles */
#define MAX_PROPS (NBLK * 12)
EWRAM_BSS static Prop props[MAX_PROPS];
static int nprops;
EWRAM_BSS static u16 prop_start[NBLK], prop_count[NBLK];
#define MAX_ROOF 1100
EWRAM_BSS static u16 roof_start[NBLK + 1];
EWRAM_BSS static Prop roofs[MAX_ROOF];
static int nroofs;

static void add_prop(int x, int y, int frame, int head, int h)
{
    if (nprops >= MAX_PROPS) return;
    Prop *p = &props[nprops++];
    p->x = (s16)x; p->y = (s16)y; p->frame = (u16)frame; p->head = (s16)head; p->h = (s16)h;
}

static void spawn_props(void)
{
    nprops = 0;
    for (int by = 0; by < NB; by++)
    for (int bx = 0; bx < NB; bx++) {
        int bi = by * NB + bx;
        prop_start[bi] = (u16)nprops;
        int ox = bx * 1024, oy = by * 1024;
        int park = BLK_KIND(bx, by) == BK_PARK, water = BLK_KIND(bx, by) == BK_WATER;
        /* traffic lights on two diagonal corners of each intersection */
        add_prop(ox + M(12.5), oy + M(12.5), PROP_TLIGHT, 2048, 0);
        add_prop(ox + M(61.8), oy + M(61.8), PROP_TLIGHT, 0, 0);
        /* corner furniture */
        add_prop(ox + M(13.5), oy + M(17), PROP_HYDRANT, -1, 0);
        add_prop(ox + M(13.6), oy + M(13.6), PROP_TRASH, -1, 0);
        if (!park && !water) add_prop(ox + M(62.6), oy + M(40), PROP_TRASH, -1, 0);
        add_prop(ox + M(40), oy + M(13.5), PROP_BENCH, 1024, 0);       /* faces the road */
        /* street trees in the tree pits on alternating blocks */
        if ((((bx + by) & 1) == 0 || park) && !water)
            for (int k = 0; k < 3; k++) {
                int a = M(20 + k * 16);
                add_prop(ox + M(13), oy + a, PROP_STREETTREE, -1, 0);
                add_prop(ox + a, oy + M(13), PROP_STREETTREE, -1, 0);
            }
        prop_count[bi] = (u16)(nprops - prop_start[bi]);
    }
    /* wooden water towers on older, shorter buildings */
    nroofs = 0;
    for (int bk = 0; bk < NBLK; bk++) {
    roof_start[bk] = (u16)nroofs;
    for (int i = blk_start[bk]; i < blk_start[bk + 1] && nroofs < MAX_ROOF; i++) {
        const Building *b = &g_world.b[i];
        if (b->mat == MAT_GLASS || b->h > M(36) || (i * 2654435761u >> 30) == 0) continue;
        if (b->x1 - b->x0 < M(9) || b->y1 - b->y0 < M(9)) continue;
        Prop *p = &roofs[nroofs++];
        p->x = (s16)(b->x0 + (b->x1 - b->x0) * (3 + (i & 3)) / 10);
        p->y = (s16)(b->y0 + (b->y1 - b->y0) * (6 - (i & 1)) / 10);
        p->frame = PROP_WATERTOWER; p->head = -1; p->h = (s16)(b->h + b->base - ground_h(p->x, p->y));
    }
    }
    roof_start[NBLK] = (u16)nroofs;
}

void game_init(void)
{
    opt_read(); slots_look();
    gstate = GS_TITLE; menu_sel = has_save ? 1 : 0;
    world_generate();
    for (int i = 0; i < MAX_CARS; i++) cars[i].active = 0;
    ncars = MAX_CARS;
    pl.x = Q8(ROAD_C(3) + M(18)); pl.y = Q8(ROAD_C(4) - LANE_OFS);
#ifdef NEWMAP
    pl.x = Q8(NM_START_X); pl.y = Q8(NM_START_Y);
#endif
    Car *p = &cars[0];
    p->mods = 0; p->model = CAR_START; p->ai = AI_NONE; p->brk |= CAR_AWAKE; p->speed = 0; p->vx = p->vy = 0; p->active = 1;
    p->x = pl.x; p->y = pl.y; p->head = 0;
#ifdef NEWMAP
    p->head = Q8(NM_START_HEAD);
#endif
    for (int i = 0; i < NTRAFFIC; i++) {
        Car *c = &cars[SLOT_TRAFFIC0 + i];
        spawn_traffic_near(c);
        c->mods = 0; c->model = traffic_model();
    }
    /* a few cars on the starting street */
#ifndef NEWMAP
    for (int i = 0; i < 3; i++) {
        Car *c = &cars[SLOT_TRAFFIC0 + i];
        place_on_lane(c, i == 1 ? 2 : 0, 4, 3 + (i == 1), 40 + i * 30);
    }
#endif
    spawn_parked();
    for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0;
    for (int i = 0; i < PED_CIV_END; i++) {
        Ped *q = &peds[i];
        place_ped_near(q, M(4));
        q->type = (i % 10 == 9) ? P_COP : P_CIV;
        q->model = q->type == P_COP ? PED_COP : civ_models[i % NCIV_MODELS];
        q->speed = Q8(M(1.2)) + (int)(rnd() % (u32)Q8(M(0.5)));
        q->phase = rnd() & 511;
    }
    spawn_lamps(); bucket_lamps();
    spawn_props();
    setup_shops();
#ifdef DEBUG_MINI                              /* test builds: boot straight into a minigame */
    gstate = GS_MINI; mini_bet = 100; mini_start(DEBUG_MINI); return;
#endif
    setup_pickups();
    setup_missions();
    pl.in_car = 0; pl.head = 0; pl.hp = 100; pl.money = 0; pl.weapon = 0; pl.owned = 0;
    cam_ang = p->head; foot_travel = 0;
    msg("WALK TO THE YELLOW MARKER", "TO START A JOB.  R: EXIT CAR", 6);
}

/* ------------------------------------------------------------ update */
/* ------------------------------------------------------------ save game (SRAM) */
/* One record holds the whole game (v3.0). Two copies take turns (seq says which is newer), so switching the game off
   while it saves can only lose that save, never the one before. Saves of older versions are not read. */
#define SAVE_MAGIC 0x34415447u               /* "GTA4": the v3.1 story; an older save cannot continue in it */
#ifdef NEWMAP
#define SAVE_MAP 2                             /* which map the position belongs to */
#else
#define SAVE_MAP 1
#endif
#define SAVE_SLOT 1024                         /* SRAM bytes a copy */
#ifdef HOST
static u8 sram_sim[8 * SAVE_SLOT];
#define SRAM_B(i) sram_sim[i]
#else
#define SRAM_B(i) (((volatile u8 *)0x0E000000)[i])
#endif
/* Each bay stores 10 damage bits and the car's number + 1; setups has the parts fitted. */
typedef struct { u32 bay[GARAGE_BAYS]; } Garage;
typedef struct { u16 bay[GARAGE_BAYS], driven; } Setups;
_Static_assert(GARAGE_BAYS <= 6 && CAR_NSETS < 128 && CAR_FIRE < 1024, "garage encoding");
EWRAM_BSS static Garage garage;
EWRAM_BSS static Setups setups;
/* Four paint bits followed by two bits per category. The same bit positions are used by
   drive(), car_pixels() and the independent tuning save record. */
typedef struct {
    const char *name;
    int shift, count;
    const char *choices[9];
    const char *effects[4];
    u16 price[9];                              /* what each choice costs to fit */
} ModGroup;
static const ModGroup parts[] = {
    {"PAINT", 0, 9, {"FACTORY","SCARLET","COBALT","GOLD","FOREST","GRAPHITE","PEARL","LAGOON","TANGERINE"}, {0},
        {0,100,100,100,100,100,100,100,100}},
    {"WHEELS", 4, 4, {"FACTORY","GUNMETAL","SILVER","BRONZE"}, {0}, {0,150,200,250}},
    {"BODY", 6, 2, {"FACTORY","STREET"}, {"ORIGINAL PANELS","SPLITTER, SILLS, DIFFUSER"}, {0,400}},      /* (rear wings looked bad: gone in v3.22, owner) */
    {"ENGINE", 8, 4, {"FACTORY","STAGE 1","STAGE 2","STAGE 3"},
        {"STANDARD OUTPUT","+10% ACCEL   +3 M/S TOP SPEED","+20% ACCEL   +6 M/S TOP SPEED","+30% ACCEL   +9 M/S TOP SPEED"}, {0,600,1400,2800}},
    {"SUSPENSION", 10, 3, {"FACTORY","SPORT","DRIFT"},
        {"STANDARD HANDLING","MORE GRIP AND TIGHTER TURNS","LESS GRIP FOR LONGER SLIDES"}, {0,350,450}},
    {"BRAKES", 12, 3, {"FACTORY","SPORT","RACE"},
        {"STANDARD STOPPING POWER","+4 M/S PER SECOND","+8 M/S PER SECOND"}, {0,300,800}}
};
#define GROUPS (sizeof parts / sizeof parts[0])
static int option_index(unsigned tune, int group)
{
    return (tune >> parts[group].shift) & (group ? 3 : 15);
}
static int tune_cost(unsigned was, unsigned now)       /* only what changes is paid for; going back to factory is free */
{
    int sum = 0;
    for (unsigned i = 0; i < GROUPS; i++) { int k = option_index(now, i); if (k != option_index(was, i)) sum += parts[i].price[k]; }
    return sum;
}
static void tune_menu(GameHud *h, u16 *target, u16 pressed)
{
    EWRAM_BSS static int short_t;                        /* "not enough money" stays up until you change something */
    if (pressed) short_t = 0;
    if (pressed & KEY_B) { h->tuning = 0; h->tune = *target; return; }
    if (pressed & KEY_A) {
        int cost = tune_cost(*target, h->tune);
        if (cost > pl.money) { short_t = 1; g_snd.sfx |= SFX_DRY; }
        else {
            pl.money -= cost; h->money = pl.money;
            *target = h->tune; h->tuning = 0;
            h->menu_note = cost ? "PAID AND FITTED - SAVE TO KEEP" : "FITTED - SAVE GAME TO KEEP";
            g_snd.sfx |= cost ? SFX_CASH : SFX_SWAP;
            return;
        }
    }
    if (pressed & KEY_UP) h->category = (h->category + GROUPS-1) % GROUPS;
    if (pressed & KEY_DOWN) h->category = (h->category+1) % GROUPS;
    const ModGroup *p = &parts[h->category];
    int i = option_index(h->tune, h->category);
    if (pressed & (KEY_LEFT | KEY_RIGHT)) {
        int next = (i + (pressed & KEY_LEFT ? p->count-1 : 1)) % p->count;
        h->tune ^= (i ^ next) << p->shift;
        i = next;
    }
    if (pressed & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN)) g_snd.step = 1;
    h->part = p->name; h->option = p->choices[i];
    h->effect = short_t ? "NOT ENOUGH MONEY" : h->category < 2 ? "HOLD L/R TO ROTATE" : p->effects[i];
    EWRAM_BSS static char bill[32]; char *q = bill;
    for (const char *a = "COST $"; *a; ) *q++ = *a++;
    q = num_str(q, tune_cost(*target, h->tune)); *q++ = '/'; *q++ = '$'; num_str(q, pl.money);
    h->bill = bill;
}

#define NO_WING(bits) ((u16)((bits) & ~128))             /* saves from before v3.22 */
static int valid_setup(u16 bits)
{
    for (unsigned i = 0; i < GROUPS; i++)
        if (option_index(bits,i) >= parts[i].count) return 0;
    return bits < (1 << 14);
}
typedef struct {
    u32 magic, seq;
    s32 money, x, y;
    s16 hp; u16 car, mods, dmg;                  /* the car you were in: set + 1, 0 on foot; its parts and damage */
    u16 head, ammo[6];
    u8 owned, weapon, map, flags, paid, station, views, pad;
    u16 hurt, pad2;                              /* where it is dented (car_hurt) */
    u8 prog[NCHAINS];
    __typeof__(life) life;
    Garage garage; Setups setups;
    __typeof__(st) st; __typeof__(cst) cst;
    u32 sum;
} SaveData;
_Static_assert(sizeof(SaveData) <= SAVE_SLOT, "save size");
EWRAM_BSS static SaveData disk;                  /* the record being written or last read */
static u32 save_sum(const SaveData *d)
{
    const u8 *b = (const u8 *)d; u32 h = 2166136261u;
    for (unsigned i = 0; i < sizeof *d - 4; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
/* Three games of two copies each, then the options (v3.11). */
#define NSLOTS 3
#define OPT_AT (2 * NSLOTS * SAVE_SLOT)
#define OPT_MAGIC 0x31504f47u
static u32 bytes_sum(const void *p, int n) { const u8 *b = p; u32 h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
static void opt_write(void)
{
    opt.magic = OPT_MAGIC; opt.sum = bytes_sum(&opt, (int)sizeof opt - 4);
    const u8 *b = (const u8 *)&opt;
    for (unsigned i = 0; i < sizeof opt; i++) SRAM_B(OPT_AT + i) = b[i];
}
static void opt_apply(void) { g_snd.music_vol = opt.music; g_snd.sfx_vol = opt.sfx; }
static void opt_read(void)
{
    u8 *b = (u8 *)&opt;
    for (unsigned i = 0; i < sizeof opt; i++) b[i] = SRAM_B(OPT_AT + i);
    if (opt.magic != OPT_MAGIC || opt.sum != bytes_sum(&opt, (int)sizeof opt - 4) || opt.music > 4 || opt.sfx > 2 || opt.slot >= NSLOTS) {
        for (unsigned i = 0; i < sizeof opt; i++) b[i] = 0;
        opt.music = 4; opt.sfx = 2; opt.tips = opt.rain = 1;
    }
    opt_apply();
}
_Static_assert(sizeof(SaveData) + sizeof extra <= SAVE_SLOT, "save size");
static int save_slot(int k)                      /* read copy k into disk; 1 = it is whole */
{
    u8 *b = (u8 *)&disk;
    const int at = (opt.slot * 2 + k) * SAVE_SLOT;
    for (unsigned i = 0; i < sizeof disk; i++) b[i] = SRAM_B(at + i);
    return disk.magic == SAVE_MAGIC && disk.sum == save_sum(&disk);
}
static int save_read(void)                       /* the newest whole copy into disk: 1 + its slot, 0 = no save */
{
    u32 s0 = save_slot(0) ? disk.seq : 0;
    if (save_slot(1) && disk.seq > s0) return 2;
    return s0 ? save_slot(0) : 0;
}
static void extra_read(int k)                     /* what is saved behind copy k (nothing in a game from before v3.11) */
{
    const int at = (opt.slot * 2 + k) * SAVE_SLOT + (int)sizeof disk; u8 *b = (u8 *)&extra;
    for (unsigned i = 0; i < sizeof extra; i++) b[i] = SRAM_B(at + i);
    if (extra.sum != bytes_sum(&extra, (int)sizeof extra - 4)) for (unsigned i = 0; i < sizeof extra; i++) b[i] = 0;
}
static void save_write(void)
{
    int from = save_read(), to = from == 1 ? 1 : 0;
    u32 seq = from ? disk.seq + 1 : 1;
    SaveData *d = &disk;
    { u8 *z = (u8 *)d; for (unsigned i = 0; i < sizeof *d; i++) z[i] = 0; }
    d->magic = SAVE_MAGIC; d->seq = seq; d->map = SAVE_MAP;
    d->money = pl.money; d->hp = (s16)pl.hp; d->x = plx(); d->y = ply();
    d->owned = pl.owned; d->weapon = pl.weapon;
    for (int i = 0; i < 6; i++) d->ammo[i] = (u16)clampi(pl.ammo[i], 0, 65535);
    if (pl.in_car >= 0 && !IS_WRECK(&cars[pl.in_car])) {
        const Car *c = &cars[pl.in_car];
        d->car = (u16)(car_set_of(c->model) + 1); d->mods = c->mods; d->head = (u16)(c->head >> 8);
        d->dmg = c->dmg < CAR_FIRE ? c->dmg : CAR_FIRE - 1; d->hurt = (u16)car_hurt(c);
    }
    d->flags = (u8)story_flags; d->paid = (u8)paid_job;
    d->station = g_snd.station | (g_snd.radio_on ? 128 : 0);
    d->views = (u8)(drive_view + VIEW_COUNT * foot_view);
    for (int i = 0; i < NCHAINS; i++) d->prog[i] = prog[i];
    d->life = life; d->garage = garage; d->setups = setups; d->st = st; d->cst = cst;
    d->sum = save_sum(d);
    const u8 *b = (const u8 *)d;
    const int at = (opt.slot * 2 + to) * SAVE_SLOT;
    extra.sum = bytes_sum(&extra, (int)sizeof extra - 4);
    { const u8 *e = (const u8 *)&extra; for (unsigned i = 0; i < sizeof extra; i++) SRAM_B(at + (int)sizeof *d + i) = e[i]; }
    for (unsigned i = 0; i < sizeof *d; i++) SRAM_B(at + i) = b[i];
    slot_used |= (u8)(1 << opt.slot);
}

/* ------------------------------------------------------------ title / pause / dialog */
/* Per cent of the game done: the story 50, side jobs 20, letters 15, homes, ten businesses and a win at each of the
   two tables 5 each */
static int complete(const u8 *prg, int letters, int homes, const u8 *biz, int wins)
{
    int side = 0, all = 0, h = 0, b = 0;
    for (int c = 1; c < NCHAINS; c++) { side += prg[c]; all += chains[c].n; }
    for (int i = 0; i < 8; i++) h += homes >> i & 1;
    for (int i = 0; i < 96; i++) b += biz[i >> 3] >> (i & 7) & 1;
    if (b > 10) b = 10;
    return (500 * prg[0] / NMAIN + 200 * side / all + 150 * letters / NLETTERS + 50 * h / 8 + 5 * b + 25 * wins) / 10;
}
static int wins_of(const Stats *s) { return (s->pool_wins > 0) + (s->bowl_wins > 0); }
/* the menu of saved games: a line for each, and a note about the one you are on */
EWRAM_BSS static char slot_line[NSLOTS][28], slot_note[NSLOTS][36];
static char *str_to(char *q, const char *a) { while (*a) *q++ = *a++; *q = 0; return q; }
static void slots_look(void)
{
    const u8 now = opt.slot;
    slot_used = 0;
    for (int s = 0; s < NSLOTS; s++) {
        opt.slot = (u8)s;
        char *q = str_to(slot_line[s], "GAME "); *q++ = (char)('1' + s); q = str_to(q, "  ");
        int k = save_read();
        if (!k) { str_to(q, "EMPTY"); str_to(slot_note[s], "NOTHING SAVED HERE"); continue; }
        slot_used |= (u8)(1 << s); extra_read(k - 1);
        if (disk.prog[0] >= NMAIN) str_to(q, "STORY DONE");
        else { q = str_to(q, "CHAPTER "); q = num_str(q, disk.prog[0] + 1); *q = 0; }
        q = num_str(slot_note[s], complete(disk.prog, letters_found(), disk.life.homes, disk.life.biz, wins_of(&disk.st))); q = str_to(q, "%   ");
        q = num_str(q, disk.st.play_s / 3600); q = str_to(q, "H "); q = num_str(q, disk.st.play_s / 60 % 60); q = str_to(q, "M   $"); q = num_str(q, disk.money); *q = 0;
    }
    opt.slot = now; has_save = slot_used != 0;
}
static void new_game_state(void)
{
    { u8 *z = (u8 *)&extra; for (unsigned i = 0; i < sizeof extra; i++) z[i] = 0; }
    credits_t = credits_due = 0; g_hud.credits = 0;
#ifdef DEBUG_CREDITS
    credits_due = 1; mstate = 0;
#endif
    for (int i = 0; i < MAX_STAINS; i++) stains[i].kind = 0;
    for (int i = 0; i < GARAGE_BAYS; i++) garage.bay[i] = setups.bay[i] = 0;
    setups.driven = g_hud.tuning = 0;
    drive_view = VIEW_CLOSE; foot_view = VIEW_MEDIUM;
    g_hud.garage_open = g_hud.bay = 0;
    g_hud.garage_locked = 0; kerb_away = 0;
    cst.tips = 0; cst.dances = 0;
    { u8 *z = (u8 *)&st; for (unsigned i = 0; i < sizeof st; i++) z[i] = 0; }
#ifdef DEBUG_HOUR                              /* test builds: a new game starts at this hour */
    st.play_s = (DEBUG_HOUR + 15) % 24 * 60;
#endif
    /* A continued game restores the driven vehicle in slot zero. Retire
       the previous driver slot so a recalled car cannot appear twice. */
    if (pl.in_car > 0) cars[pl.in_car].active = 0;
    pl.in_car = 0; pl.hp = 100; pl.money = 0; pl.owned = 0; pl.weapon = 0; pl.dead_t = 0;
    for (int i = 0; i < 6; i++) pl.ammo[i] = 0;
    for (int i = 0; i < MAX_ROCKETS; i++) rockets[i].active = 0;
    Car *p = &cars[0];
    p->mods = 0; p->model = CAR_START; p->ai = AI_NONE; p->brk |= CAR_AWAKE; p->speed = 0; p->vx = p->vy = 0; p->active = 1; p->kx = p->ky = p->spin = 0; p->dmg = 0; p->burn = 0;   /* starter car: the retro liftback */
#ifdef DEBUG_RX                                /* test builds: start the car on road DEBUG_RY at cross street DEBUG_RX */
    p->x = Q8(ROAD_C(DEBUG_RX) + M(18)); p->y = Q8(ROAD_C(DEBUG_RY) - LANE_OFS); p->head = 0;
#else
    p->x = Q8(ROAD_C(3) + M(18)); p->y = Q8(ROAD_C(4) - LANE_OFS); p->head = 0;
#endif
#ifdef NEWMAP
    p->x = Q8(NM_START_X); p->y = Q8(NM_START_Y); p->head = Q8(NM_START_HEAD);
#endif
    pl.x = p->x; pl.y = p->y; pl.head = 0; cam_ang = p->head; foot_travel = 0;
    wanted = 0; wanted_cool = 0; heat = 0;
#ifdef DEBUG_WANTED                            /* test builds: start with the police after you */
    wanted = DEBUG_WANTED;
#endif
#ifdef DEBUG_SHOP                              /* test builds: start on foot at shop DEBUG_SHOP's door */
    { void game_debug_shop(int); game_debug_shop(DEBUG_SHOP); }
#endif
#if defined(NEWMAP) && defined(DEBUG_NMTP)     /* test builds: start at the debug teleport (dir+1) << 16 | x16m << 8 | y16m */
    { void game_debug_block(int, int, int); game_debug_block((DEBUG_NMTP >> 8) & 255, DEBUG_NMTP & 255, (DEBUG_NMTP >> 16) - 1); }
#endif
    for (int i = 0; i < NPOLICE; i++) cars[SLOT_POLICE0 + i].active = 0;
    for (int i = PED_CREW0; i < MAX_PEDS; i++) peds[i].active = 0;
    cars[SLOT_MISSION].active = 0; cars[SLOT_RIVAL0].active = cars[SLOT_RIVAL0 + 1].active = 0;
    setup_missions(); setup_pickups();
    for (int i = 0; i < MAX_CATS; i++) street_cats[i].active = 0;
    g_hud.msg_t = 0; g_hud.big_t = 0; g_hud.countdown = 0; cut_on = 0;
}
static void load_game(void)                        /* the record in disk (save_read) */
{
    const SaveData *d = &disk;
    int k = save_read() - 1;
    new_game_state();
    if (k >= 0) extra_read(k);
    pl.money = d->money; pl.hp = d->hp > 0 ? d->hp : 100;
    pl.owned = d->owned; pl.weapon = d->weapon;
    for (int i = 0; i < 6; i++) pl.ammo[i] = d->ammo[i];
    story_flags = d->flags; paid_job = d->paid;
    for (int i = 0; i < NCHAINS; i++) prog[i] = d->prog[i] <= chains[i].n ? d->prog[i] : chains[i].n;
    life = d->life; st = d->st; cst = d->cst;
    if (d->views < VIEW_COUNT * VIEW_COUNT) { drive_view = d->views % VIEW_COUNT; foot_view = d->views / VIEW_COUNT; }
    if ((d->station & 127) < NSTATIONS) { g_snd.station = d->station & 127; g_snd.radio_on = d->station >> 7; }
    for (int i = 0; i < GARAGE_BAYS; i++) {
        int set = d->garage.bay[i] >> 10 & 127;
        if (!set || set > CAR_NSETS || (d->garage.bay[i] & 1023) >= CAR_FIRE) continue;
        garage.bay[i] = d->garage.bay[i];
        setups.bay[i] = valid_setup(NO_WING(d->setups.bay[i])) ? NO_WING(d->setups.bay[i]) : 0;
    }
    /* back where the game was saved: in the car you saved in, or on foot with no free car. A save made
       on the other map keeps its progress, but you start where a new game does (in the car you had) */
    if (d->map == SAVE_MAP) { pl.x = Q8(d->x); pl.y = Q8(d->y); }
    else { pl.x = cars[0].x; pl.y = cars[0].y; }
    int set = d->car - 1;
    if (set >= 0 && set < CAR_NSETS) {
        Car *c = &cars[0];
        c->mods = valid_setup(NO_WING(d->mods)) ? NO_WING(d->mods) : 0; c->dmg = d->dmg;
        c->model = (u16)(CAR_COUPE_BLUE + set * CAR_SET_FRAMES); c->police = 0;
        c->x = pl.x; c->y = pl.y; if (d->map == SAVE_MAP) c->head = Q8(d->head);
        cam_ang = c->head;
        pl.in_car = 0; pl.head = c->head;
        car_dents_again(c, d->hurt);
    } else { pl.in_car = -1; cars[0].active = 0; }
}

EWRAM_BSS static int stats_page, map_page;
static void stats_show(void)                       /* fills g_hud.stats_line[] for the STATS page */
{
    EWRAM_BSS static char lines[16][40];
    int n = 0;
    #define LINE(label) do { char *q_ = lines[n]; const char *a_ = label; while (*a_) *q_++ = *a_++; while (q_ - lines[n] < 22) *q_++ = ' '; cur = q_; } while (0)
    char *cur;
    LINE("GAME COMPLETE"); cur = num_str(cur, complete(prog, letters_found(), life.homes, life.biz, wins_of(&st))); *cur++ = '%'; *cur = 0; n++;
    LINE("TIME PLAYED"); cur = num_str(cur, st.play_s / 3600); *cur++ = 'H'; *cur++ = ' '; cur = num_str(cur, st.play_s / 60 % 60); *cur++ = 'M'; *cur = 0; n++;
    LINE("STORY / SIDE JOBS"); cur = num_str(cur, prog[0]); *cur++ = '/'; cur = num_str(cur, NMAIN); *cur++ = ' '; cur = num_str(cur, side_done()); *cur++ = '/'; num_str(cur, side_total()); n++;
    { int homes = 0, biz = 0; for (int i = 0; i < 8; i++) homes += life.homes >> i & 1; for (int i = 0; i < nshops; i++) biz += biz_owned(i);
      LINE("HOMES / BUSINESSES"); cur = num_str(cur, homes); *cur++ = ' '; *cur++ = '/'; *cur++ = ' '; num_str(cur, biz); n++; }
    LINE("INCOME EVERY 4 MIN"); *cur++ = '$'; num_str(cur, biz_income()); n++;
    LINE("DRIVEN / WALKED KM"); cur = num_str(cur, st.car_m / 1000); *cur++ = '.'; cur = num_str(cur, st.car_m / 100 % 10); *cur++ = ' '; *cur++ = '/'; *cur++ = ' ';
    cur = num_str(cur, st.foot_m / 1000); *cur++ = '.'; cur = num_str(cur, st.foot_m / 100 % 10); *cur = 0; n++;
    LINE("PEOPLE / COPS KILLED"); cur = num_str(cur, st.kills); *cur++ = ' '; *cur++ = '/'; *cur++ = ' '; num_str(cur, st.cops); n++;
    LINE("VIGILANTE TAKEDOWNS"); num_str(cur, st.vigil); n++;
    LINE("CARS DESTROYED"); num_str(cur, st.cars); n++;
    LINE("HIGHEST WANTED"); num_str(cur, st.max_wanted); n++;
    LINE("WASTED / BUSTED"); cur = num_str(cur, st.wasted); *cur++ = ' '; *cur++ = '/'; *cur++ = ' '; num_str(cur, st.busted); n++;
    LINE("STORES ROBBED"); cur = num_str(cur, st.robs); *cur++ = ' '; *cur++ = '$'; num_str(cur, st.robbed); n++;
    LINE("POOL / BOWLING WINS"); cur = num_str(cur, st.pool_wins); *cur++ = ' '; *cur++ = '/'; *cur++ = ' '; num_str(cur, st.bowl_wins); n++;
    LINE("CLUB TIPS / DANCES"); *cur++ = '$'; cur = num_str(cur, cst.tips); *cur++ = ' '; *cur++ = '/'; *cur++ = ' '; num_str(cur, cst.dances); n++;
    LINE("LETTERS FOUND"); cur = num_str(cur, letters_found()); *cur++ = '/'; num_str(cur, NLETTERS); n++;
    #undef LINE
    for (int i = 0; i < n; i++) g_hud.stats_line[i] = lines[i];
    g_hud.stats_n = n; g_hud.stats_title = "STATS";
}
static void controls_show(void)
{
    static const char *const l[] = {
        "IN A CAR", "  A  GAS         B  BRAKE, BACK", "  A + R          HANDBRAKE", "  L              NITRO", "  R              GET OUT",
        "  UP, DOWN       RADIO", "  SELECT         HORN",
        "ON FOOT", "  D-PAD          WALK, TURN", "  B + D-PAD      RUN", "  A              PUNCH, FIRE", "  L              NEXT WEAPON", "  R              GET IN A CAR", "  HOLD R         FREE AIM",
        "START            MENU, MAP, SAVE" };
    int n = 0;
    for (; n < (int)(sizeof l / sizeof l[0]); n++) g_hud.stats_line[n] = l[n];
    g_hud.stats_n = n; g_hud.stats_title = "CONTROLS";
}
/* Look for an unobstructed space on the nearest street. Nothing changes
   until we have both a free vehicle slot and a safe position. */
static int garage_space(int model, int *px, int *py, int *head)
{
    int hl, hw;
    dims_of(model, &hl, &hw);
#ifdef NEWMAP
    int si = nav_nearest_seg(plx(), ply(), 1);
    if (si < 0) return 0;
    const NmSeg *s = &nm_segs[si];
    int dx = plx() - s->mx, dy = ply() - s->my;
    int t = (dx*s->tx + dy*s->ty) >> 14;
    int side = dy*s->tx > dx*s->ty ? 1 : -1;
    int angle = iatan2(s->ty, s->tx);
    static const int offsets[] = {0, 4, -4, 8, -8, 12, -12};
    for (int j = 0; j < 2; j++, side = -side)
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
        int u = t + M(offsets[i]), v = side * (s->w8*2 - hw - M(0.3));
        if (iabs(u) + hl > s->hl) continue;
        int x = s->mx + ((u*s->tx - v*s->ty) >> 14);
        int y = s->my + ((u*s->ty + v*s->tx) >> 14);
        if (dist_approx(x-plx(), y-ply()) > M(16)) continue;
        int cell = nm_cell(x,y);
        if (cell >= NM_JUNCTION || nm_seg_of(cell) != s) continue;
        int a = (angle + (side > 0 ? 2048 : 0)) & 4095;
#else
    {
        int x = plx(), y = ply(), a = pl.head >> 8;
#endif
        if (world_point_blocked(x, y, hl + hw/2)) continue;
        int busy = 0;
        for (int k = 0; k < ncars && !busy; k++)
            if (cars[k].active && k != pl.in_car &&
                dist_approx((cars[k].x>>8)-x, (cars[k].y>>8)-y) < M(7)) busy = 1;
        for (int k = 0; k < MAX_PEDS && !busy; k++)
            if (peds[k].active && dist_approx((peds[k].x>>8)-x, (peds[k].y>>8)-y) < hl+M(0.6)) busy = 1;
        if (!busy) { *px = x; *py = y; *head = a; return 1; }
    }
    return 0;
}

static const char *garage_block(void)
{
    if (g_hud.garage_locked) return "GO TO A SAFEHOUSE OR WORKSHOP";
    if (wanted || pl.dead_t) return "LOSE THE COPS FIRST";     /* v3.13: a job no longer locks it, only the job's own car */
    if (pl.in_car < 0) return 0;
    const Car *c = &cars[pl.in_car];
    if (IS_WRECK(c) || c->dmg >= CAR_FIRE || car_set_of(c->model) < 0) return "CAR TOO DAMAGED";
    if (c->police) return "NOT A POLICE CAR";
    if (pl.in_car >= SLOT_POLICE0 && mstate == 1) return "THIS CAR IS PART OF THE JOB";
    if (iabs(c->speed) > Q8(M(0.5)) || iabs(c->vx) + iabs(c->vy) > Q8(M(0.8))) return "STOP THE CAR FIRST";
    return 0;
}
static const char *garage_exchange(int bay)
{
    const char *reason = garage_block();
    if (reason) return reason;
    int slot = pl.in_car;
    u16 outgoing_mods = slot < 0 ? 0 : cars[slot].mods;
    u32 incoming = garage.bay[bay], outgoing = 0;
    if (slot >= 0) outgoing = (u32)car_hurt(&cars[slot]) << 17 | ((car_set_of(cars[slot].model)+1) << 10) | cars[slot].dmg;      /* where it is dented, which car, how damaged */
    if (!incoming) {
        if (!outgoing) return "DRIVE A CAR TO STORE IT";
        toggle_car();
        if (pl.in_car >= 0) return "NO ROOM TO EXIT";
        cars[slot].active = 0;
    } else {
        const int was = slot;                    /* a story car you kept sits in a slot the next job needs: the new one goes elsewhere */
        if (slot < 0 || slot >= SLOT_POLICE0) {
            for (slot = SLOT_PARKED0; slot < SLOT_PARKED_END && cars[slot].active; slot++) {}
            if (slot == SLOT_PARKED_END) return "NO PARKING SPACE AVAILABLE";
        }
        int x, y, a, model = CAR_COUPE_BLUE + ((incoming >> 10 & 127)-1)*CAR_SET_FRAMES;
        if (!garage_space(model, &x, &y, &a)) return "MOVE NEAR A CLEAR STREET";
        if (was >= 0) cars[was].active = 0;
        Car *c = &cars[slot];
        for (unsigned i = 0; i < sizeof *c; i++) ((u8 *)c)[i] = 0;
        c->mods = setups.bay[bay];
        c->model = model; c->active = 1; c->dmg = incoming & 1023; burning = 1;
        pl.x = c->x = Q8(x); pl.y = c->y = Q8(y);
        cam_ang = pl.head = c->head = Q8(a);
        pl.in_car = slot; pl.moving = 0; g_snd.sfx |= SFX_START;
        car_dents_again(c, incoming >> 17);
    }
    setups.bay[bay] = outgoing_mods;
    garage.bay[bay] = outgoing;
    g_snd.door = 1;
    return 0;
}

/* Pick a single scale for the entire rotation. The tallest vans would
   lose their roof in a close-up and must use a smaller fleet sheet. */
static int garage_frame(int set, int angle)
{
    int model = CAR_COUPE_BLUE + set*CAR_SET_FRAMES;
    for (int level = 0; level < 3; level++) {
        int first = car_frame(model, level, 0);
        int last = car_frame(model, level, 2048);
        int i = first;
        while (i <= last && spr_frames[i].h <= 79 && spr_frames[i].w <= 184) i++;   /* between the posts, under the lights */
        if (i > last) return car_frame(model, level, angle);
    }
    return car_frame(model, 3, angle);
}

static void garage_menu(u16 keys, u16 pressed, int dt)
{
    GameHud *h = &g_hud;
    if (keys & (KEY_L | KEY_R)) h->angle = (h->angle + (keys & KEY_L ? -1 : 1)*dt/8) & 4095;
    if (h->tuning) {
        u16 *target = garage.bay[h->bay] ? &setups.bay[h->bay] : &cars[pl.in_car].mods;
        tune_menu(h, target, pressed);
        pressed = 0;
    }
    if (pressed & KEY_B) {
        h->garage_open = 0; menu_sel = 3;
        if (!h->garage_locked) { h->menu_n = 0; gstate = GS_PLAY; kerb_away = 0; }   /* opened at a door: back to the street */
        h->garage_locked = 0;
        return;
    }
    if (pressed & (KEY_LEFT | KEY_RIGHT)) {
        h->bay = (h->bay + (pressed & KEY_LEFT ? GARAGE_BAYS-1 : 1)) % GARAGE_BAYS;
        h->menu_note = 0; g_snd.step = 1;
    }
    if (pressed & KEY_A) {
        h->menu_note = garage_exchange(h->bay);
        if (!h->menu_note) {
            h->garage_open = 0; gstate = GS_PLAY; kerb_away = 0;
            msg(pl.in_car < 0 ? "CAR STORED" : garage.bay[h->bay] ? "CARS SWAPPED" : "CAR RETRIEVED",
                mstate == 1 ? "THE GAME SAVES AFTER THE JOB" : "SAVE GAME TO KEEP CHANGES", 3);
            return;
        }
    }
    for (int i = 0; i < GARAGE_BAYS; i++) h->bays[i] = garage.bay[i];
    h->current_set = pl.in_car < 0 ? -1 : car_set_of(cars[pl.in_car].model);
    int set = garage.bay[h->bay] >> 10 & 127;
    int preview = set ? set-1 : h->current_set;
    h->condition = set ? 100 - (garage.bay[h->bay] & 1023)/10 : pl.in_car < 0 ? 0 : 100 - cars[pl.in_car].dmg/10;
    h->preview = preview < 0 ? -1 : garage_frame(preview, h->angle);
    if (!h->tuning && preview >= 0) {
        u16 *target = set ? &setups.bay[h->bay] : &cars[pl.in_car].mods;
        h->tune = *target;
        if (pressed & KEY_SELECT) {
            h->menu_note = garage_block();
            if (!h->menu_note) {
                h->tuning = 1; h->category = 0;
                tune_menu(h, target, 0);
            }
        }
    }
}

static void garage_visit(void)                   /* at a safehouse or workshop: the garage you can use */
{
    gstate = GS_PAUSE; menu_sel = 3; stats_page = map_page = 0;
    g_hud.garage_open = 1; g_hud.garage_locked = 0; g_hud.angle = 384;
    g_hud.menu_note = garage_block();
    garage_menu(0, 0, 0);
}

/* the HUD values every screen shares: filled in play and on the menus and story pages too, so the first
   frame back on the street never shows stale or zero values (TIME 0:00, PRESSURE, 00:00) */
static void hud_basics(void)
{
    g_hud.clock_min = game_tod();
    g_hud.hp = pl.hp; g_hud.money = pl.money; g_hud.wanted = wanted;
    g_hud.wanted_flash = wanted > 0 && wanted_cool > 4 * TICKS;
    g_hud.weapon = pl.in_car >= 0 ? 0 : pl.weapon;
    g_hud.weapon_name = weapon_names[g_hud.weapon];
    g_hud.ammo = pl.ammo[pl.weapon];
    g_hud.car_hp = pl.in_car >= 0 ? 100 - cars[pl.in_car].dmg / 10 : -1;
    g_hud.timer_s = time_left >= 0 ? (time_left + TICKS - 1) / TICKS : -1;
    g_hud.pressure = story_pressure();
}

static void game_new(void)
{
    opt_write();
    new_game_state(); cutscene(st_intro, NPAGES(st_intro), 0, PED_BOHDAN); act_due = acts[0].title;
}
static void game_continue(void)
{
    if (!save_read()) return;
    opt_write();
    load_game(); gstate = GS_PLAY; int id = chain_job(0); msg("GAME LOADED", id >= 0 ? mission_name(id) : "FREE ROAM", 3);
}
/* title_sub 2: which game to start over, 3: which to go on with, 4 + slot: sure? */
static void slots_menu(u16 pressed)
{
    int n = NSLOTS + 1, ok = pressed & (KEY_A | KEY_START), back = pressed & KEY_B;
    g_hud.title = 3;
    if (title_sub >= 4) {
        n = 2; g_hud.menu_title = "REPLACE?";
        g_hud.menu_item[0] = "NO, KEEP IT"; g_hud.menu_item[1] = "YES, START OVER";
        g_hud.menu_note = slot_note[title_sub - 4];
    } else {
        g_hud.menu_title = title_sub == 2 ? "NEW GAME" : "CONTINUE";
        for (int i = 0; i < NSLOTS; i++) g_hud.menu_item[i] = slot_line[i];
        g_hud.menu_item[NSLOTS] = "BACK";
    }
    g_hud.menu_n = n;
    if ((pressed & KEY_UP) && menu_sel > 0) { menu_sel--; g_snd.step = 1; }
    if ((pressed & KEY_DOWN) && menu_sel < n - 1) { menu_sel++; g_snd.step = 1; }
    if (title_sub < 4) g_hud.menu_note = menu_sel < NSLOTS ? slot_note[menu_sel] : 0;
    g_hud.menu_sel = menu_sel;
    if (!ok && !back) return;
    g_snd.door = 1;
    if (title_sub >= 4) {
        int s = title_sub - 4;
        if (back || menu_sel == 0) { title_sub = 2; menu_sel = s; } else { title_sub = 0; opt.slot = (u8)s; game_new(); }
    } else if (back || menu_sel == NSLOTS) { menu_sel = title_sub == 3; title_sub = 0; }
    else if (title_sub == 3) { if (slot_used >> menu_sel & 1) { title_sub = 0; opt.slot = (u8)menu_sel; game_continue(); } }
    else if (slot_used >> menu_sel & 1) { title_sub = 4 + menu_sel; menu_sel = 0; }
    else { title_sub = 0; opt.slot = (u8)menu_sel; game_new(); }
}
static char *bar5(char *q, int v, int most)           /* a level: < 3 > */
{
    if (!v) return str_to(q, "< OFF >");
    if (v == most) return str_to(q, "< FULL >");
    *q++ = '<'; *q++ = ' '; q = num_str(q, v); return str_to(q, " >");
}
EWRAM_BSS static int pause_sub;                                  /* 1 controls, 2 options, 3 quit? */
static void options_menu(u16 pressed)
{
    EWRAM_BSS static char b[4][28];
    static const char *const views[VIEW_COUNT] = { "< CLOSE >", "< MEDIUM >", "< FAR >" };
    const int change = pressed & (KEY_RIGHT | KEY_A) ? 1 : pressed & KEY_LEFT ? -1 : 0;
    if ((pressed & KEY_UP) && menu_sel > 0) { menu_sel--; g_snd.step = 1; }
    if ((pressed & KEY_DOWN) && menu_sel < 7) { menu_sel++; g_snd.step = 1; }
    if (change) {
        g_snd.step = 1;
        switch (menu_sel) {
        case 0: radio_step(change); g_hud.radio_t = 0; break;
        case 1: opt.music = (u8)((opt.music + 5 + change) % 5); break;
        case 2: opt.sfx = (u8)((opt.sfx + 3 + change) % 3); break;
        case 3: drive_view = (drive_view + VIEW_COUNT + change) % VIEW_COUNT; break;
        case 4: foot_view = (foot_view + VIEW_COUNT + change) % VIEW_COUNT; break;
        case 5: opt.tips ^= 1; break;
        case 6: opt.rain ^= 1; break;
        }
        opt_apply();
    }
    str_to(str_to(b[0], "RADIO: "), g_snd.radio_on ? station_name[g_snd.station] : "OFF");
    bar5(str_to(b[1], "MUSIC    "), opt.music, 4);
    str_to(str_to(b[2], "EFFECTS  "), opt.sfx == 2 ? "< FULL >" : opt.sfx ? "< HALF >" : "< OFF >");
    str_to(str_to(b[3], "CAR CAMERA   "), views[drive_view]);
    EWRAM_BSS static char c[3][28];
    str_to(str_to(c[0], "FOOT CAMERA  "), views[foot_view]);
    str_to(str_to(c[1], "TIPS         "), opt.tips ? "< ON >" : "< OFF >");
    str_to(str_to(c[2], "RAIN         "), opt.rain ? "< ON >" : "< OFF >");
    for (int i = 0; i < 4; i++) g_hud.menu_item[i] = b[i];
    g_hud.menu_item[4] = c[0]; g_hud.menu_item[5] = c[1]; g_hud.menu_item[6] = c[2]; g_hud.menu_item[7] = "BACK";
    g_hud.menu_n = 8; g_hud.menu_title = "OPTIONS"; g_hud.menu_sel = menu_sel;
    g_hud.menu_note = "LEFT, RIGHT: CHANGE  B: BACK";
    if ((pressed & (KEY_B | KEY_START)) || ((pressed & KEY_A) && menu_sel == 7)) { opt_write(); pause_sub = 0; menu_sel = 6; menu_note = 0; g_snd.door = 1; }
}

#include "getin.inc"
#include "rock.inc"
#include "flip.inc"
/* one car at a time is drawn with its dents: the one you drive, else the nearest that has any. And what hangs from it swings */
__attribute__((noinline, section(".romcode"))) static void dents_turn(void)
{
    EWRAM_BSS static int look, vx, vy;
    if (++look >= MAX_CARS) look = 0;
    if (hurts[look].hurt && (!cars[look].active || !cars[look].dmg || IS_WRECK(&cars[look]) || cars[look].model != hurts[look].model)) hurts[look].hurt = 0;
    const int in = pl.in_car, i = in >= 0 && dent_car != in + 1 && hurts[in].hurt ? in : look;
    if (dent_car != i + 1 && dent_car != in + 1 && hurts[i].hurt && cars[i].active && cars[i].dmg && cars[i].model == hurts[i].model) {
        const Car *c = &cars[i], *o = &cars[dent_car ? dent_car - 1 : 0];
        if (i == in || !dent_car || !dent_look || dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) + M(6) < dist_approx((o->x >> 8) - plx(), (o->y >> 8) - ply())) car_dents_again(&cars[i], hurts[i].hurt);
    }
    if (!dent_car) return;
    const Car *c = &cars[dent_car - 1]; const int a = c->head >> 8, ca = icos(a) >> 4, sa = isin(a) >> 4, mine = in == dent_car - 1;
    const int x = mine ? c->vx >> 2 : 0, y = mine ? c->vy >> 2 : 0, dx = clampi(x - vx, -30000, 30000), dy = clampi(y - vy, -30000, 30000);      /* 1/1024 m/s */
    vx = x; vy = y;
    loose_move(((x >> 4) * ca + (y >> 4) * sa) >> 16, ((dx * ca + dy * sa) >> 10) * 15 >> 5, ((dy * ca - dx * sa) >> 10) * 15 >> 5);
    loose_hide = getin.on && door_on > 0 && getin.car == dent_car - 1 ? 2 + getin.side : 0;
}


static __attribute__((noinline)) void meta_update(u16 keys, u16 pressed, int dt)
{
    hud_basics();
    g_snd.engine_vol = 0; g_snd.skid = 0; g_snd.horn = 0; g_snd.siren = 0; g_snd.nitro = 0;
    int up = pressed & KEY_UP, down = pressed & KEY_DOWN, ok = pressed & (KEY_A | KEY_START);
    g_hud.dlg_l1 = 0; g_hud.menu_n = 0; g_hud.title = 0; g_hud.shop = 0; g_hud.stats_n = 0;
    g_hud.cutscene = gstate == GS_DIALOG && cut_on;
    g_hud.mini = 0;
    if (gstate == GS_SHOP) { shop_update(keys, pressed, dt); return; }
    if (gstate == GS_MINI) {                            /* bowling or pool; back to the counter when it ends */
        g_hud.mini = 1;
        EWRAM_BSS static char note[40], bigt[12];
        char *q = note; const char *a;
        if (mini_paused) {                              /* START: resume, radio, or quit (a bet is forfeited) */
            EWRAM_BSS static char rbuf[24];
            { const char *x = "RADIO: ", *y = g_snd.radio_on ? station_name[g_snd.station] : "OFF"; int n = 0; while (*x) rbuf[n++] = *x++; while (*y && n < 23) rbuf[n++] = *y++; rbuf[n] = 0; }
            g_hud.menu_item[0] = "RESUME"; g_hud.menu_item[1] = rbuf; g_hud.menu_item[2] = "QUIT GAME";
            g_hud.menu_n = 3; g_hud.menu_title = "PAUSED";
            EWRAM_BSS static char warn[40];
            if (mini_bet) { q = warn; for (a = "QUITTING LOSES YOUR $"; *a; ) *q++ = *a++; q = num_str(q, mini_bet); for (a = " BET"; *a; ) *q++ = *a++; *q = 0; g_hud.menu_note = warn; }
            else g_hud.menu_note = "FRIENDLY GAME: NOTHING TO LOSE";
            if (up && mini_sel > 0) { mini_sel--; g_snd.step = 1; }
            if (down && mini_sel < 2) { mini_sel++; g_snd.step = 1; }
            g_hud.menu_sel = mini_sel;
            int resume = (pressed & (KEY_START | KEY_B)) || ((pressed & KEY_A) && mini_sel == 0);
            if ((pressed & KEY_A) && mini_sel == 1) { radio_step(1); g_hud.radio_t = 0; }
            if ((pressed & KEY_A) && mini_sel == 2) {        /* quit: back to the counter, the stake stays with the house */
                g_snd.door = 1; mini_paused = 0; g_hud.menu_n = 0; g_hud.menu_note = 0;
                if (title_mini) { title_back(); return; }
                gstate = GS_SHOP; g_hud.mini = 0; mini_end(); menu_sel = 0;
                q = note;
                if (mini_bet) { for (a = "YOU QUIT. THE $"; *a; ) *q++ = *a++; q = num_str(q, mini_bet); for (a = " BET IS GONE"; *a; ) *q++ = *a++; *q = 0; }
                else for (a = "YOU QUIT THE GAME"; (*q++ = *a++); ) ;
                shop_note = note; shop_note_t = 4 * TICKS;
                shop_update(0, 0, 0);                   /* the counter screen this frame: no flash of the street */
                return;
            }
            if (resume) { mini_paused = 0; g_hud.menu_n = 0; g_hud.menu_note = 0; g_snd.door = 1; mini_resume(); }
            return;
        }
        if (pressed & KEY_START) { mini_paused = 1; mini_sel = 0; g_snd.door = 1; return; }
        g_hud.menu_n = 0;
        int r = mini_update(keys, pressed, dt);
        if (r && title_mini) { title_back(); return; }
        if (r) {
            gstate = GS_SHOP; g_hud.mini = 0; mini_end();
            if (r == 1) {                                /* the stake back plus the same again */
                if (shop_cur >= 0 && shops[shop_cur].type == SHOP_POOL) st.pool_wins++; else if (shop_cur < 0 || shops[shop_cur].type != SHOP_GOLF) st.bowl_wins++;
                if (mini_bet) {
                    pl.money += mini_bet * 2; g_snd.sfx |= SFX_PASS | SFX_CASH;
                    for (a = "YOU WON! BET $"; *a; ) *q++ = *a++;
                    q = num_str(q, mini_bet); for (a = ", PAID $"; *a; ) *q++ = *a++; q = num_str(q, mini_bet * 2); *q = 0;
                    q = bigt; *q++ = '+'; *q++ = '$'; num_str(q, mini_bet * 2);
                    shop_big = bigt; shop_big_t = 3 * TICKS;
                } else { g_snd.sfx |= SFX_PASS; for (a = "YOU WON THE FRIENDLY GAME!"; (*q++ = *a++); ) ; }
            } else if (r == 3) {                         /* a tie: the stake comes back */
                pl.money += mini_bet;
                for (a = mini_bet ? "ALL SQUARE: YOUR STAKE IS BACK" : "ALL SQUARE!"; (*q++ = *a++); ) ;
            } else if (mini_bet) {
                for (a = "YOU LOST THE $"; *a; ) *q++ = *a++;
                q = num_str(q, mini_bet); for (a = " BET"; *a; ) *q++ = *a++; *q = 0;
            } else for (a = "YOU LOST. NO MONEY ON IT."; (*q++ = *a++); ) ;
            shop_note = note; shop_note_t = 4 * TICKS;
            shop_update(0, 0, 0);                       /* the counter screen this frame: no flash of the street */
        }
        return;
    }
    if (gstate == GS_TITLE) {
        title_t += dt;
        g_hud.title = 1;
        /* main menu: NEW GAME, CONTINUE (with a save), MINIGAMES; the minigames list: bowling, pool, golf, the club, back */
        u8 ids[5]; int n = 0;
        if (title_sub >= 2) { slots_menu(pressed); return; }
        if (title_sub) { ids[0] = 3; ids[1] = 4; ids[2] = 5; ids[3] = 7; ids[4] = 6; n = 5; }
        else { ids[n++] = 0; if (has_save) ids[n++] = 1; ids[n++] = 2; }
        for (int i = 0; i < n; i++) { g_hud.title_id[i] = ids[i]; g_hud.menu_item[i] = ""; }
        g_hud.title = title_sub ? 2 : 1;
        g_hud.menu_n = n; g_hud.menu_title = 0;
        if (menu_sel >= n) menu_sel = n - 1;
        if (up && menu_sel > 0) { menu_sel--; g_snd.step = 1; }
        if (down && menu_sel < n - 1) { menu_sel++; g_snd.step = 1; }
        g_hud.menu_sel = menu_sel;
        if (title_sub && (pressed & KEY_B)) { title_sub = 0; menu_sel = n == 5 ? (has_save ? 2 : 1) : 0; g_snd.door = 1; return; }
        if (ok) {
            g_snd.door = 1;
            int id = ids[menu_sel];
            if (id == 1) {
                int one = slot_used == 1 ? 0 : slot_used == 2 ? 1 : slot_used == 4 ? 2 : -1;
                if (one >= 0) { opt.slot = (u8)one; game_continue(); } else { title_sub = 3; menu_sel = opt.slot; }
            } else if (id == 0) {
                if (!slot_used) { opt.slot = 0; game_new(); }
                else { title_sub = 2; menu_sel = !(slot_used & 1) ? 0 : !(slot_used & 2) ? 1 : !(slot_used & 4) ? 2 : opt.slot; }
            }
            else if (id == 2) { title_sub = 1; menu_sel = 0; }
            else if (id == 6) { title_sub = 0; menu_sel = has_save ? 2 : 1; }
            else if (id == 7) {                          /* the first club's floor */
                for (shop_cur = 0; shops[shop_cur].type != SHOP_CLUB; shop_cur++) ;
                title_mini = 1; g_hud.title = 0; g_hud.menu_n = 0; gstate = GS_SHOP; menu_sel = 0; shop_rob = 0; shop_note_t = 0; club_enter();
            }
            else {                                       /* a friendly game straight from the title: no money on it */
                static const u8 kind[3] = { MINI_BOWL, MINI_POOL, MINI_GOLF };
                mini_bet = 0; title_mini = 1; mini_paused = 0; g_hud.title = 0; g_hud.menu_n = 0;
                gstate = GS_MINI; mini_start(kind[id - 3]);
            }
        }
        return;
    }
    if (gstate == GS_PAUSE) {
        if (g_hud.garage_open) {
            garage_menu(keys, pressed, dt);
            if (g_hud.garage_open || gstate != GS_PAUSE) return;
            pressed = 0; up = down = 0;
        }
        if (stats_page) { stats_show(); if (pressed & (KEY_A | KEY_B | KEY_START)) { if (stats_page == 2) gstate = GS_PLAY; stats_page = 0; g_snd.door = 1; } return; }   /* 2: after the credits */
        if (pause_sub == 1) { controls_show(); if (pressed & (KEY_A | KEY_B | KEY_START)) { pause_sub = 0; g_snd.door = 1; } return; }
        if (pause_sub == 2) { options_menu(pressed); return; }
        if (pause_sub == 3) {
            g_hud.menu_item[0] = "KEEP PLAYING"; g_hud.menu_item[1] = "QUIT TO TITLE";
            g_hud.menu_n = 2; g_hud.menu_title = "QUIT?"; g_hud.menu_note = "WHAT YOU DIDN'T SAVE IS LOST";
            if (up) menu_sel = 0;
            if (down) menu_sel = 1;
            if (up || down) g_snd.step = 1;
            g_hud.menu_sel = menu_sel;
            if (pressed & (KEY_A | KEY_B | KEY_START)) {
                g_snd.door = 1; pause_sub = 0;
                if (menu_sel == 1 && !(pressed & KEY_B)) { slots_look(); gstate = GS_TITLE; title_sub = 0; menu_sel = has_save ? 1 : 0; }
                else menu_sel = 7;
            }
            return;
        }
        if (map_page) {                           /* the whole city: every shop and the next job marker */
            int n = 0;
            for (int i = 0; i < nshops && n < MAX_MAP_ICONS; i++) { g_hud.map_x[n] = shops[i].x; g_hud.map_y[n] = shops[i].y; g_hud.map_t[n++] = (u8)(10 + shops[i].type + (home_owned(i) ? 32 : 0)); }
            if (mstate == 0) {                    /* every open job, near or far */
                for (int c = NCHAINS - 1; c >= 0 && n < MAX_MAP_ICONS; c--)
                    if (open_marker(c) >= 0) { g_hud.map_x[n] = open_job.x[c]; g_hud.map_y[n] = open_job.y[c]; g_hud.map_t[n++] = c ? 5 : 1; }
            } else for (int i = 0; i < nmb && n < MAX_MAP_ICONS; i++) { g_hud.map_x[n] = (wpos16)mb_x[i]; g_hud.map_y[n] = (wpos16)mb_y[i]; g_hud.map_t[n++] = (u8)mb_c[i]; }
            if (letters_found() >= 40) for (int i = 0; i < NLETTERS && n < MAX_MAP_ICONS; i++)
                if (!(extra.letters[i >> 3] >> (i & 7) & 1)) { g_hud.map_x[n] = nm_letters[i].x; g_hud.map_y[n] = nm_letters[i].y; g_hud.map_t[n++] = 6; }
            g_hud.map_n = n; g_hud.map = 1; g_hud.menu_n = 0;
            g_hud.px = plx(); g_hud.py = ply(); g_hud.pang = cam_ang >> 8;
            /* zoom (L out, R in: 4 steps from the whole city to the streets round you), pan with the pad,
               SELECT back to you; it opens zoomed in on you */
            EWRAM_BSS static int mz, mcx, mcy;
            int span = hud_map_span(), org = hud_map_origin();
            if (map_page == 1) { map_page = 2; mz = 2; mcx = plx(); mcy = ply(); }
            if ((pressed & KEY_R) && mz < 3) mz++;
            if ((pressed & KEY_L) && mz > 0) mz--;
            if (pressed & KEY_SELECT) { mcx = plx(); mcy = ply(); }
            int upp = (span / 160) >> mz, st = upp * 3;          /* 3 screen pixels a frame */
            if (keys & KEY_LEFT) mcx -= st;
            if (keys & KEY_RIGHT) mcx += st;
            if (keys & KEY_UP) mcy += st;                        /* the map is drawn as the city is seen: +y up */
            if (keys & KEY_DOWN) mcy -= st;
            int half = upp * 80;
            mcx = half * 2 >= span ? org + span / 2 : clampi(mcx, org + half, org + span - half);
            mcy = half * 2 >= span ? org + span / 2 : clampi(mcy, org + half, org + span - half);
            g_hud.map_cx = mcx; g_hud.map_cy = mcy; g_hud.map_upp = upp;
            if (pressed & (KEY_A | KEY_B | KEY_START)) { map_page = 0; g_hud.map = 0; g_snd.door = 1; }
            return;
        }
        static const char *const items[8] = { "RESUME", "MAP", "SAVE GAME", "GARAGE", "STATS", "CONTROLS", "OPTIONS", "QUIT TO TITLE" };
        for (int i = 0; i < 8; i++) g_hud.menu_item[i] = items[i];
        g_hud.menu_n = 8; g_hud.menu_title = "PAUSED";
        g_hud.menu_note = menu_note == 1 ? "GAME SAVED" : menu_note == 2 ? "CAN'T SAVE DURING A JOB OR CHASE" : 0;
        if (up && menu_sel > 0) { menu_sel--; g_snd.step = 1; }
        if (down && menu_sel < 7) { menu_sel++; g_snd.step = 1; }
        g_hud.menu_sel = menu_sel;
        if (pressed & KEY_START) { gstate = GS_PLAY; return; }
        if (pressed & KEY_B) { gstate = GS_PLAY; return; }
        if (pressed & KEY_A) {
            g_snd.door = 1;
            switch (menu_sel) {
            case 0: gstate = GS_PLAY; break;
            case 1: map_page = 1; break;
            case 2: if (mstate == 1 || wanted > 0 || pl.dead_t > 0) menu_note = 2; else { save_write(); has_save = 1; menu_note = 1; } break;
            case 4: stats_page = 1; break;
            case 5: pause_sub = 1; break;
            case 6: pause_sub = 2; menu_sel = 0; break;
            case 3:
                g_hud.garage_open = 1; g_hud.angle = 384;
                g_hud.garage_locked = SAFE0 < 1000;      /* from the pause menu you can only look */
                g_hud.menu_note = 0;
                garage_menu(0, 0, 0);
                break;
            case 7: pause_sub = 3; menu_sel = 0; break;
            }
        }
        return;
    }
    if (gstate == GS_DIALOG) {
        cut_t += dt; if (dlg_t < 10 * TICKS) dlg_t += dt;
        const Page *pg = &dlg[dlg_i];
        g_hud.dlg_who = pg->who; g_hud.dlg_l1 = pg->l1; g_hud.dlg_l2 = pg->l2;
        /* v2.26: the text types out at 55 letters a second. A or B finishes the line, then turns the page;
           START skips the rest of the scene */
        int len = 0;
        for (const char *p = pg->l1; p && *p; p++) len++;
        for (const char *p = pg->l2; p && *p; p++) len++;
        int typed = g_hud.dlg_all || dlg_full ? 999 : dlg_t * 55 / TICKS;
        g_hud.dlg_show = (s16)(typed > 999 ? 999 : typed);
        if ((pressed & (KEY_A | KEY_B)) && !(pressed & KEY_START) && typed < len) {
            dlg_full = 1; g_hud.dlg_show = 999;
        } else if (pressed & (KEY_A | KEY_START | KEY_B)) {
            if (pressed & KEY_START) dlg_i = dlg_n - 1;
            dlg_t = 0; dlg_full = 0;
            do dlg_i++; while (dlg_i < dlg_n && !told(dlg[dlg_i].cond));
            if (dlg_i < dlg_n) {
                pg = &dlg[dlg_i];
                g_hud.dlg_who = pg->who; g_hud.dlg_l1 = pg->l1; g_hud.dlg_l2 = pg->l2; g_hud.dlg_show = g_hud.dlg_all ? 999 : 0;
            } else {
                gstate = GS_PLAY; g_hud.dlg_l1 = 0;
                if (cut_on) { cut_on = 0; peds[PED_ACTOR].state = S_WALK; }
                if (act_due) { big(act_due, 1, 5); act_due = 0; }
                if (dlg_then == 1) start_mission();
                else if (prog[0] == 0 && mstate == 0) msg(mission_name(0), "GO TO THE YELLOW MARKER", 4);
            }
        }
    }
}

int game_title_active(void) { return gstate == GS_TITLE; }
/* time of day in minutes (0..1439): one game minute per real second of play, starting at 9:00 */
int game_tod(void)
{
    static u32 last = ~0u; static int tod;                      /* asked for several times a frame: divide once a second (v2.31) */
    const u32 now = (u32)(st.play_s + st.slept);
    if (credits_t) return credit_min;
    if (now != last) { last = now; tod = (int)((9 * 60 + now) % 1440); }
    return tod;
}
/* The weather (v3.11): each five minutes of play may bring a shower of about three. It follows from the clock alone. */
static int rain_look(void)
{
#ifdef DEBUG_RAIN
    return gstate == GS_TITLE || credits_t || game_daylight_screen() ? 0 : 16;
#endif
    if (!opt.rain || credits_t || gstate == GS_TITLE || game_daylight_screen()) return 0;
    const u32 s = (u32)(st.play_s + st.slept), slot = s / 300, t = s - slot * 300;
    if (!slot || ((slot * 2654435761u) >> 16) % 4) return 0;
    const int up = (int)t - 30, down = 230 - (int)t, v = up < down ? up : down;
    return v < 0 ? 0 : v > 16 ? 16 : v;
}
EWRAM_BSS u8 rain_now;
int game_rain(void) { return rain_now; }
int game_daylight_screen(void) { return gstate == GS_TITLE || gstate == GS_SHOP || gstate == GS_MINI || (gstate == GS_PAUSE && (g_hud.map || g_hud.garage_open)); }

/* back to the title's minigames list after a game played from the title */
static void title_back(void)
{
    g_hud.mini = 0; mini_end(); title_mini = 0; mini_paused = 0;
    gstate = GS_TITLE; title_sub = 1; menu_sel = 0; g_hud.title = 2; g_hud.menu_n = 0;
}

#if defined(NEWMAP) && !defined(HOST)
#define VIEW_ARM __attribute__((target("arm")))
#define VIEW_CODE VIEW_ARM __attribute__((section(".iwram"), noinline))
#else
#define VIEW_ARM
#define VIEW_CODE
#endif
/* ---- the cars' turn (v3.6): one list of the cars that have something to do, instead of five walks through all 60 slots.
   cars_look: which cars are near the player (near_cars, and their places in car_xy), and which have a turn now (live[]).
   cars_go: their driving (car_think), brake lights, the substeps with the contacts, and car_xy / car_cells for the people.
   On the GBA both are in actors.s; the C versions here are the reference and run in the PC build. */
enum { LIVE_TWICE = 1 << 8,                  /* half rate: every second frame, twice the time */
       LIVE_NEAR = 1 << 9,                   /* in near_cars */
       LIVE_CLOSE = 1 << 10,                 /* within 70 m: looks out for others */
       LIVE_REST = 1 << 11,                  /* parked, at rest: only moves if another car hits it in this frame */
       LIVE_LOST = 1 << 12 };                /* traffic more than 150 m away: comes back as another car near the player */
static u16 think_keys;
__attribute__((noinline, section(".romcode"))) SHARED void car_think(int i, int dt, u32 e)
{
    Car *c = &cars[i];
    if (c->lean == 0x80 && (i == pl.in_car || c->ai != AI_NONE || (c->speed | c->kx | c->ky))) return;      /* tipped over: flip.inc moves it */
    if (i == pl.in_car) drive(c, think_keys, dt);
    else if (c->ai == AI_TRAFFIC) {
        int close = (e & LIVE_CLOSE) != 0;
        if (e & LIVE_LOST) {
            spawn_traffic_near(c);
            c->mods = 0; c->model = traffic_model();
            close = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) < M(70);
        }
        update_traffic(i, dt, close);
    }
    else if (c->ai == AI_POLICE || c->ai == AI_RIVAL) update_police(i, dt);   /* rival: a hunter car rams you */
    else {
        int drag = Q8(M(8)) * dt / TICKS;
        if (c->speed > drag) c->speed -= drag; else if (c->speed < -drag) c->speed += drag; else c->speed = 0;
        if (i >= SLOT_POLICE0 && i < SLOT_POLICE0 + NPOLICE && (c->police || IS_WRECK(c)) && (wanted == 0 || IS_WRECK(c)) &&
            dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) > M(120)) c->active = 0;
    }
}
/* a traffic slot left empty (no free spot when it was recycled): try again, one slot a frame. The new car takes its turn
   in this frame already, in the order of the slots */
__attribute__((always_inline)) static inline int car_fresh(u32 *live, int n)
{
    static int rs;
    rs = (rs + 1) % NTRAFFIC;
    const int i = SLOT_TRAFFIC0 + rs;
    Car *c = &cars[i];
    if (c->active || i == pl.in_car) return n;
    spawn_traffic_near(c);
    c->mods = 0; c->model = traffic_model();
    if (!c->active) return n;
    int d = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply());
    u32 e = i | (d < M(70) ? LIVE_CLOSE : 0);
    if (d > M(80) || (d > M(25) && out_of_view(c->x >> 8, c->y >> 8))) {
        if ((frame_no + i) & 1) return n;
        e |= LIVE_TWICE;
    }
    int k = n;
    for (; k > 0 && (live[k - 1] & 255) > (u32)i; k--) live[k] = live[k - 1];
    live[k] = e;
    return n + 1;
}
#define LIVE_WORDS (MAX_CARS + 2)            /* actors.s keeps the cars at rest at the far end */
_Static_assert(AI_NONE == 0 && AI_TRAFFIC == 1 && AI_POLICE < 1000 && AI_RIVAL < 1000 && M(1) == 16 && TICKS == 16384 &&
               SLOT_TRAFFIC0 == 1 && NTRAFFIC == 20 && SLOT_POLICE0 == 50 && NPOLICE == 5 && FX == 86 && NM_UNITS == 49152 &&
               __builtin_offsetof(__typeof__(pl), in_car) == 0 && __builtin_offsetof(__typeof__(pl), x) == 4, "actors.s");
#if !CARS_IN_C
int cars_look(u32 *live);
void cars_go(u32 *live, int n, int dt);
#else
static __attribute__((noinline)) int cars_look(u32 *live)
{
    const int px = plx(), py = ply();
    int n = 0, nn = 0;
    for (int i = 0; i < ncars; i++) {
        const Car *c = &cars[i];
        if (!c->active) continue;
        int x = c->x >> 8, y = c->y >> 8, d = dist_approx(x - px, y - py);
        int rest = c->ai == AI_NONE && c->brk == 0;
#ifdef HOST
        assert(!rest || !(c->speed | c->kx | c->ky | c->spin | c->was));
#endif
        u32 e = i;
        if (d < M(70)) {
            car_xy[nn] = (u32)x + ((u32)y << 16); near_cars[nn++] = (u8)i;
            e |= LIVE_NEAR | LIVE_CLOSE;
            if (rest && i != pl.in_car) e |= LIVE_REST;
        } else if (rest && i != pl.in_car && !(d > M(120) && i >= SLOT_POLICE0 && i < SLOT_POLICE0 + NPOLICE)) continue;
        if (c->ai == AI_TRAFFIC && i != pl.in_car) {
            if (d > M(80) || (d > M(25) && out_of_view(x, y))) {                /* distant or unseen traffic: half rate */
                if ((frame_no + i) & 1) continue;
                e |= LIVE_TWICE;
            }
            if (d > M(150) && i >= SLOT_TRAFFIC0 && i < SLOT_TRAFFIC0 + NTRAFFIC) e |= LIVE_LOST;
        }
        live[n++] = e;
    }
    n_near = nn;
    return n;
}
static __attribute__((noinline)) void cars_go(u32 *live, int n, int dt)
{
    int steps = 1, used = 0;
    for (int k = 0; k < n; k++) {
        const u32 e = live[k];
        const int i = e & 255, ticks = e & LIVE_TWICE ? 2 * dt : dt;
        Car *c = &cars[i];
        int count = 1;
        if (!(e & LIVE_REST)) {
#ifdef HOST
            const int x0 = c->x, y0 = c->y;
#endif
            car_think(i, ticks, e);
#ifdef HOST
            assert(!(e & LIVE_NEAR) || (c->x == x0 && c->y == y0));     /* the assembly keeps car_xy from cars_look */
#endif
            int cur = c->speed, drop = c->was - cur, t = c->brk & ~CAR_AWAKE;
            c->was = cur;
            if (!c->active) continue;
            if (cur > 0 && drop > ((Q8(M(2.5)) >> 6) * (ticks >> 2) >> 6)) t = 6;
            else if (c->ai != AI_NONE && i != pl.in_car && cur >= 0 && cur < Q8(M(0.5))) t = 2;
            else if (t) t--;
            const int moving = cur | c->kx | c->ky | c->spin;
            c->brk = (u8)(t | (moving ? CAR_AWAKE : 0));
            if (e & LIVE_NEAR) {
                int vx, vy; car_vel(c, &vx, &vy);
                int len = dist_approx(vx >> 8, vy >> 8) * ticks >> 14;
                count = ((len * 7282) >> 16) + 1;   /* about 0.6 m per step */
                if (count > 8) count = 8;
                if (count > steps) steps = count;
            } else if (i != pl.in_car && !moving) continue;
        }
        live[used++] = (e & 0xffff) | (u32)count << 16;            /* top byte: phase */
    }
    for (int st = 1; st <= steps; st++) {
        for (u32 *p = live; p < live + used; p++) {
            const int ticks = *p & LIVE_TWICE ? 2 * dt : dt, count = (*p >> 16) & 255;
            int part = count == 1 ? ticks : ticks / count;
            if (st == steps) part = ticks - part * (count - 1);
            else {
                if (count == 1) continue;
                *p += (u32)count << 24;
                if ((int)(*p >> 24) < steps) continue;
                *p -= (u32)steps << 24;
            }
            Car *c = &cars[*p & 255];
            if (c->active) move_car(c, part);
        }
        car_car_collisions();
        if (pl.in_car >= 0) keep_out(&cars[pl.in_car]);               /* another car may have pushed it into a wall just now */
    }
    pack_car_positions();
}
#endif

/* People and cats move after the rest of the street (v2.36). gba_main runs this while a frame waits for the
   screen, time that was idle before; a frame that never waits does it at the start of the next game_update.
   Always between the same two updates, so the game plays the same either way. */
static int crowd_dt;
int game_crowd_due(void) { return crowd_dt; }
void game_crowd(void)
{
    int dt = crowd_dt;
    crowd_dt = 0;
    if (!dt || gstate != GS_PLAY) return;
    update_peds(dt);
    speak_update(dt);
    update_cats(dt);
}

/* ------------------------------------------------------------ letters, tips, credits (v3.11) */
#include "letters.h"
#include "credits.h"
EWRAM_BSS static int letter_near;                /* 1 + the letter within reach of the eye, 0 none */
static __attribute__((noinline)) void letters_update(void)
{
    if (frame_no & 1) return;
    const int x = plx(), y = ply();
    /* two of them every other frame: all fifty looked at in under two seconds */
    EWRAM_BSS static int look;
    for (int k = 0; k < 2; k++) {
        const int i = look; look = i + 1 < NLETTERS ? i + 1 : 0;
        const int dx = nm_letters[i].x - x, dy = nm_letters[i].y - y;
        const int out = iabs(dx) > M(60) || iabs(dy) > M(60) || (extra.letters[i >> 3] >> (i & 7) & 1);
        if (letter_near == i + 1) { if (out) letter_near = 0; }
        else if (!out && (!letter_near || dist_approx(dx, dy) < dist_approx(nm_letters[letter_near - 1].x - x, nm_letters[letter_near - 1].y - y))) letter_near = i + 1;
    }
    if (!letter_near || pl.dead_t > 0) return;
    int i = letter_near - 1;
    if (dist_approx(nm_letters[i].x - x, nm_letters[i].y - y) > (pl.in_car >= 0 ? M(2.6) : M(1.6))) return;
    extra.letters[i >> 3] |= (u8)(1 << (i & 7)); letter_near = 0;
    EWRAM_BSS static char head[40];
    int n = letters_found(), cash = n == 50 ? 20000 : n == 10 ? 1000 : n == 20 ? 2000 : n == 30 ? 4000 : n == 40 ? 6000 : 200;
    char *q = str_to(head, "ROMAN'S LETTER "); q = num_str(q, n); q = str_to(q, " OF 50   +$"); q = num_str(q, cash); *q = 0;
    pl.money += cash; st.earned += cash; g_snd.sfx |= SFX_PICKUP | SFX_CASH;
    msg(head, letter_text[n - 1], 7);
    if (n == 10) big("LETTERS ON YOUR RADAR", 1, 4);
    if (n == 40) big("REST ARE ON THE MAP", 1, 4);
    if (n == 50) { big("ALL FIFTY LETTERS", 1, 5); if (g_snd.music_vol) g_snd.jingle = 1; pl.owned |= 31; for (int k = 1; k < 6; k++) pl.ammo[k] += k == 5 ? 20 : 200; }
}
/* A line of advice the first time it is of use; each once a game. */
static __attribute__((noinline)) void tips_update(int dt)
{
    static const struct { const char *a, *b; } tip[] = {
        { "A: GAS    B: BRAKE AND REVERSE", "UP AND DOWN CHANGE THE RADIO" },
        { "HOLD B TO RUN    R: TAKE A CAR", "START: MAP, SAVE, CONTROLS" },
        { "HANDBRAKE: HOLD A AND PRESS R", "HOLD L FOR NITRO" },
        { "L: NEXT WEAPON    A: FIRE", "YOU AIM AT WHOEVER IS AFTER YOU" },
        { "STARS MEAN COPS. BREAK AWAY", "AND STAY OUT OF THEIR SIGHT" },
        { "YOUR CAR IS IN BAD SHAPE", "STOP AT A WORKSHOP TO FIX IT" },
        { "YOU'RE HURT. FOOD, A BED OR", "A RED CROSS PUTS YOU RIGHT" },
        { "THE GAME SAVES AFTER EVERY JOB", "OR SAVE YOURSELF: START, SAVE GAME" },
        { "ROMAN LOST SOME LETTERS IN TOWN", "LOOK IN YARDS, PARKS AND BEACHES" },
        { "SAVE FOR A HOME OR A BUSINESS", "BUSINESSES PAY YOU AS YOU PLAY" } };
    EWRAM_BSS static int gap;
    if (frame_no & 15) return;
    if (gap > 0) { gap -= 16 * dt; return; }
    if (!opt.tips || g_hud.dlg_all || g_hud.msg_t > 0 || g_hud.big_t > 0 || talk_n || pl.dead_t > 0) return;
    const Car *c = pl.in_car >= 0 ? &cars[pl.in_car] : 0;
    const int quiet = !wanted && mstate != 1;
    const u32 due = (c && st.play_s >= 6) | (!c) << 1 | (c && st.play_s >= 45 && c->speed > Q8(M(9))) << 2 | (!c && pl.weapon) << 3 | (wanted > 0) << 4 |
                    (c && c->dmg > 500 && c->dmg < CAR_FIRE && quiet) << 5 | (pl.hp < 40 && quiet) << 6 | (prog[0] >= 1 && quiet) << 7 |
                    (prog[0] >= 2 && quiet) << 8 | (pl.money >= 2500 && quiet) << 9;
    const u32 left = due & ~extra.tips;
    for (int i = 0; i < 10; i++) if (left >> i & 1) { extra.tips |= 1u << i; msg(tip[i].a, tip[i].b, 5); gap = 12 * TICKS; break; }
}
/* The end of the story: the credits over seven places in the city at seven times of day, with its own cars and people.
   You are stood out of sight beside each street so that the city lives round it, and put back afterwards. */
#define SHOTS 7
#define ROLL 30                                  /* pixels a second: one a frame */
EWRAM_BSS static struct { Car car; int x, y, head, cam, in_car, hp, sx, sy, cx, cy, ca, shot; } cr;
static void credits_start(void)
{
    credits_due = 0; credits_t = 1; cr.shot = -1;
    cr.x = pl.x; cr.y = pl.y; cr.head = pl.head; cr.cam = cam_ang; cr.in_car = pl.in_car; cr.hp = pl.hp;
    if (pl.in_car >= 0) cr.car = cars[pl.in_car];
    pl.in_car = -1; pl.moving = 0; pl.aim_t = 0; wanted = 0; heat = 0;
}
static __attribute__((noinline)) void credits_update(u16 pressed, int dt)
{
    static const struct { u8 d, u, v; u16 min; } at[SHOTS] = {
        { NM_D_OLDTOWN, 50, 50, 18 * 60 + 20 }, { NM_D_DOWNTOWN, 45, 50, 21 * 60 }, { NM_D_SEASIDE, 50, 40, 19 * 60 }, { NM_D_HEIGHTS, 50, 50, 5 * 60 + 50 },
        { NM_D_BROOKSIDE, 50, 50, 8 * 60 }, { NM_D_CLIFFSIDE, 50, 50, 12 * 60 }, { NM_D_DOWNTOWN, 60, 30, 18 * 60 + 50 } };
    const int len = ((NCREDITS * 11 + 170) / ROLL + 1) * TICKS, part = len / SHOTS;
    credits_t += dt;
    int shot = credits_t / part; if (shot >= SHOTS) shot = SHOTS - 1;
    if (credits_t >= len || (credits_t > TICKS && (pressed & (KEY_A | KEY_B | KEY_START)))) {
        credits_t = 0; g_hud.credits = 0;
        pl.x = cr.x; pl.y = cr.y; pl.head = cr.head; cam_ang = cr.cam; pl.in_car = cr.in_car; pl.hp = cr.hp;
        if (pl.in_car >= 0) cars[pl.in_car] = cr.car;
        g_hud.scene++; gstate = GS_PAUSE; stats_page = 2; pause_sub = 0; map_page = 0;
        return;
    }
    if (shot != cr.shot) {
        cr.shot = shot; g_hud.scene++;
        mpos(M(2000 + at[shot].d * 200 + at[shot].u), M(at[shot].v), MP_WALK, &cr.sx, &cr.sy);
        mpos(M(2000 + at[shot].d * 200 + at[shot].u), M(at[shot].v), MP_LANE, &cr.cx, &cr.cy); cr.ca = mp_head;
        credit_min = at[shot].min;
    }
    pl.x = Q8(cr.sx); pl.y = Q8(cr.sy); pl.hp = 100; pl.dead_t = 0; pl.arrest_t = 0; g_hud.hurt_t = 0; g_hud.msg_t = 0; wanted = 0;
    u32 live[LIVE_WORDS];
    think_keys = 0;
    cars_go(live, car_fresh(live, cars_look(live)), dt);
    crowd_dt = dt;
    update_damage(dt); recycle_parked(); tidy_street();
    pl.x = Q8(cr.sx); pl.y = Q8(cr.sy);
    g_snd.engine_vol = 0; g_snd.skid = 0; g_snd.horn = 0; g_snd.siren = 0; g_snd.nitro = 0;
    g_hud.credits = 1 + credits_t / 64 * ROLL / (TICKS / 64); g_hud.credit_l = credit_lines; g_hud.credit_n = NCREDITS;
    hud_basics(); g_hud.in_car = 0; g_hud.speed_mph = 0;
}

void game_update(u16 keys, int dt)
{
    g_snd.track = (u8)(credits_t ? TRACK_END : gstate == GS_TITLE ? TRACK_TITLE : gstate == GS_DIALOG && cut_on ? scene_track   : TRACK_RADIO);
    {   EWRAM_BSS static int at, in;                          /* looked at anew each second, or when the screen changes */
        const int now = st.play_s + st.slept, scr = gstate << 4 | (credits_t != 0) << 2 | opt.rain << 1 | game_daylight_screen();
        if (now != at || scr != in) { at = now; in = scr; rain_now = (u8)rain_look(); g_snd.rain = (u8)((rain_now + 5) / 7); }
    }
    game_crowd();
    if (dt > TICKS / 8) dt = TICKS / 8;
    frame_no++; frame_time += dt;
    u16 pressed = keys & ~keys_prev;
    keys_prev = keys;
    if (g_hud.msg_t > 0) g_hud.msg_t -= dt;
    if (g_hud.radio_t > 0) g_hud.radio_t -= dt;
    if (g_hud.big_t > 0) g_hud.big_t -= dt;
    if (g_hud.hurt_t > 0) g_hud.hurt_t -= dt;
    {   /* v3.2: left in peace for ten seconds, you get your breath back, up to half health; the rest takes food or a bed */
        EWRAM_BSS static int calm, was, part;
        if (pl.hp < was || wanted > 1 || gstate != GS_PLAY) calm = part = 0;
        was = pl.hp;
        if (pl.hp > 0 && pl.hp < 50 && gstate == GS_PLAY && pl.dead_t <= 0) {
            if (calm < 10 * TICKS) calm += dt;
            else if ((part += dt) > TICKS / 3) { part = 0; was = ++pl.hp; }
        }
    }
    if (pl.dead_t > 0) {
        pl.dead_t -= dt;
        keys = 0; pressed = 0;
        if (pl.dead_t <= 0) respawn_player();
    }
    if (gstate != GS_PLAY && gstate != GS_PAUSE) getin_cancel();
    if (gstate != GS_PLAY) { meta_update(keys, pressed, dt); return; }
    if (credits_t) { credits_update(pressed, dt); return; }
    if (credits_due && mstate == 0 && g_hud.big_t <= 0 && g_hud.msg_t <= 0 && pl.dead_t <= 0) { credits_start(); return; }
#ifdef DEBUG_TOUR                              /* test builds: every 40 frames the car stands somewhere else on the map (the keys choose where) */
    {
        void game_debug_block(int, int, int);
        static u32 r = DEBUG_TOUR; static int n;
        r += keys;
        if (++n % 40 == 0) { r = r * 1664525 + 1013904223; game_debug_block(6 + (r >> 6) % 180, 6 + (r >> 15) % 180, r >> 30); cars[pl.in_car >= 0 ? pl.in_car : 0].dmg = 0; pl.hp = 100; wanted = 0; }
    }
#endif
    if ((pressed & KEY_START) && !(keys & KEY_SELECT)) { gstate = GS_PAUSE; menu_sel = 0; menu_note = 0; pause_sub = 0; return; }
    g_hud.menu_n = 0; g_hud.dlg_l1 = 0; g_hud.title = 0; g_hud.shop = 0; g_hud.mini = 0; g_hud.stats_n = 0; stats_page = 0; map_page = 0; g_hud.map = 0;
    {   /* R gets in and out (A + R in a car = handbrake). v3.2: held while the car still rolls, it stops the car first */
        EWRAM_BSS static int leaving;
        if (pl.in_car < 0 || !(keys & KEY_R) || (keys & KEY_A)) leaving = 0;
        /* v3.16: on foot a tap does it, as the button comes up again; held, it aims */
        EWRAM_BSS static int held_t; EWRAM_BSS static u32 seen;
        if ((u32)frame_no - seen > 1) held_t = free_aim = 0;                   /* not across a menu or a talk */
        seen = (u32)frame_no;
        if (pl.in_car >= 0 || pl.dead_t > 0) held_t = free_aim = 0;
        else if (pressed & KEY_R) held_t = 1;
        else if (held_t && (keys & KEY_R)) { held_t += dt; if (held_t > TICKS / 5) free_aim = 1; if (keys & ~(KEY_R | KEY_UP)) held_t |= 1 << 20; }
        else if (held_t) { if (held_t < TICKS * 7 / 20) door_use(); held_t = free_aim = 0; }
        if (pl.in_car >= 0 && (pressed & KEY_R) && !(keys & KEY_A)) { int in = pl.in_car; door_use(); leaving = in >= 0 && pl.in_car >= 0 && !getin.on; }
        else if (leaving && !getin.on) {
            int v = cars[pl.in_car].speed;
            if (iabs(v) <= Q8(M(3))) door_use();
            else keys = (keys & ~(KEY_A | KEY_B | KEY_L)) | (v > 0 ? KEY_B : KEY_A);
        }
    }
    const int at_door = getin_update(keys, dt);                                    /* busy at a car's door (v3.18) */
    if (getin.on) keys = pressed = 0;
    {   /* stats: time played, distance driven / walked, highest wanted level */
        static int lx, ly;
        st.play_frac += dt; while (st.play_frac >= TICKS) {
            st.play_frac -= TICKS; st.play_s++;
            if (st.play_s % BIZ_EVERY == 0 && biz_income()) {     /* your businesses pay */
                EWRAM_BSS static char paid[36]; char *q = paid;
                int v = biz_income(); pl.money += v; st.earned += v; g_snd.sfx |= SFX_CASH;
                for (const char *a = "YOUR BUSINESSES PAID $"; *a; ) *q++ = *a++;
                num_str(q, v); if (g_hud.msg_t <= 0) msg(paid, 0, 3);
            }
        }
        int d = dist_approx(plx() - lx, ply() - ly);
        static int acc_car, acc_foot;
        if (d < M(30)) { if (pl.in_car >= 0) acc_car += d; else acc_foot += d; }   /* teleports (respawn, jobs) don't count */
        while (acc_car >= M(1)) { acc_car -= M(1); st.car_m++; }
        while (acc_foot >= M(1)) { acc_foot -= M(1); st.foot_m++; }
        lx = plx(); ly = ply();
        if (wanted > st.max_wanted) st.max_wanted = wanted;
    }
    if (shop_cooling) {
        shop_cooling = 0;
        for (int i = 0; i < nshops; i++) if (shops[i].cd > 0) {
            shops[i].cd -= dt;
            if (shops[i].cd > 0) shop_cooling = 1;
        }
    }
    if (pl.in_car < 0 && pl.dead_t <= 0 && pl.aim_t <= 0) {   /* walk into a shop door (not in the middle of a fight) */
        int near = -1, count = nearby_shops(plx(), ply());
        for (int k = 0; k < count; k++) {
            int i = local_shops.ids[k];
            if (iabs(shops[i].x - plx()) < M(2.5) && iabs(shops[i].y - ply()) < M(2.5)) { near = i; break; }
        }
        if (near < 0) shop_away = 1;
        else if (shop_away && dist_approx(shops[near].x - plx(), shops[near].y - ply()) < M(1.3)) {
            shop_away = 0;
            if (wanted > 0) msg("THE DOOR IS LOCKED.", "LOSE THE COPS FIRST", 3);
            else if (shops[near].type == SHOP_CLUB && shops[near].cd > 0) msg("THE BOUNCER WON'T", "LET YOU BACK IN YET", 3);
            else {
                shop_cur = near; gstate = GS_SHOP; menu_sel = 0; shop_rob = 0; shop_note_t = 0; g_snd.door = 1;
                if (shops[near].type == SHOP_CLUB) {               /* the club plays club house */
                    club_enter();
                }
                return;
            }
        }
    }
    if (pl.in_car >= 0 && pl.dead_t <= 0) {                   /* stop in the green light of a safehouse or workshop */
        EWRAM_BSS static int stopped;
        int count = nearby_shops(plx(), ply()), near = -1, nd = M(16);
        for (int k = 0; k < count; k++) {
            int i = local_shops.ids[k], x, y;
            if (!kerb_light(i, &x, &y)) continue;
            int d = dist_approx(x - plx(), y - ply()), e = dist_approx(shops[i].x - plx(), shops[i].y - ply());
            if (e < d) d = e;                                 /* right up at the door will do as well */
            if (d < nd) { nd = d; near = i; }
        }
        const Car *c = &cars[pl.in_car];
        const int v = iabs(c->speed);
        if (near < 0) kerb_away = 1;
        if (near < 0 || !kerb_away || IS_TIPPED(c) || nd > M(7) || v > Q8(M(1.5))) stopped = 0;
        else if (mk_col >= 0 && dist_approx(mk_x - plx(), mk_y - ply()) < M(5)) stopped = 0;   /* a job wants you here */
        else if ((stopped += dt) > TICKS / 4) {
            stopped = 0; kerb_away = 0;
            if (wanted > 0) msg("LOSE THE COPS FIRST", 0, 3);
            else {
                shop_cur = near; gstate = GS_SHOP; menu_sel = 0; shop_rob = 0; shop_note_t = 0; g_snd.door = 1;
                return;
            }
        }
        if (near >= 0 && kerb_away == 1 && v < Q8(M(9)) && !wanted && mstate != 1 && g_hud.msg_t <= 0) {   /* said once each time you come by */
            kerb_away = 2;
            msg("STOP IN THE GREEN BOX", shops[near].type == SHOP_MOD ? "FOR THE WORKSHOP" : "FOR THE SAFEHOUSE", 2);
        }
    }
    impact = 0;
    int pspeed_before = pl.in_car >= 0 ? cars[pl.in_car].speed : 0;
    int pbx = plx(), pby = ply();
    {
        u32 live[LIVE_WORDS];                         /* on the stack: fast memory */
        think_keys = keys;
        cars_go(live, car_fresh(live, cars_look(live)), dt);
    }
    tip_keys = keys; tip_turn(dt);
    rock_turn(dt);
    crowd_dt = dt;                                /* people and cats: game_crowd */
    update_damage(dt);
    int foot_step = 0;
    if (pl.in_car < 0) {
        if (pl.dead_t <= 0) {
            int x = pl.x, y = pl.y;
            if (!at_door) walk(keys, dt);
            if (keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) foot_step = dist_approx(pl.x - x, pl.y - y);
            if (!at_door) player_fire(keys, pressed, dt);
        }
        else pl.moving = 0;
    } else {
        pl.x = cars[pl.in_car].x; pl.y = cars[pl.in_car].y;       /* crashes never hurt the driver */
    }
    update_pickups(dt);
    letters_update(); tips_update(dt);
    update_rockets(dt);
    recycle_parked();
    tidy_street();
    /* wanted level: police respond, and it cools off when no cop is around */
    if (wanted > 0) {
        if (active_police() < (wanted < 4 ? wanted : 4) && (frame_no & 31) == 0 && lost_t < 3 * TICKS) spawn_police();   /* no new cars once you have broken away */
        if (lost_t <= LOST_T) { seen_x = plx(); seen_y = ply(); }
        static int seen;
        if ((frame_no & 3) == 0) seen = cop_sees_you();
        if (seen) wanted_cool = lost_t = 0;
        else {
            wanted_cool += dt; lost_t += dt;
            if (wanted_cool > 7 * TICKS) { wanted--; wanted_cool = 0; heat = heat_star[wanted]; }
        }
        if (pl.arrest_t > TICKS * 6 / 5 && pl.dead_t <= 0) { pl.dead_t = 3 * TICKS; pl.dead_kind = 1; speak(VOICE_BUST, 0, plx(), ply(), SAY_URGENT); big("BUSTED", 0, 3); g_hud.big_img = 2; g_snd.sfx |= SFX_FAIL; }
    } else {
        lost_t = 0;
        for (int i = 0; i < NPOLICE; i++) {
            Car *c = &cars[SLOT_POLICE0 + i];
            if (c->active && c->ai == AI_POLICE && SLOT_POLICE0 + i != crim_police) patrol_on(c);
        }
    }
    street_life(dt);
    pl.arrest_t = pl.arrest_t > 0 ? pl.arrest_t - dt / 2 : 0;
    update_mission(dt);

    /* chase camera */
    if (shake_t > 0) shake_t -= dt;
    if (at_door) foot_travel = 0;
    else if (pl.in_car >= 0) {
        foot_travel = 0;
        int target = cars[pl.in_car].head;
        Car *c = &cars[pl.in_car];
        if (c->speed > Q8(M(5))) {
            int vdir = Q8(iatan2(c->vy, c->vx));
            /* Limit camera swing when the rear breaks loose or a collision reverses velocity. */
            int slip = angdiff(vdir >> 8, target >> 8);
            if (slip > 384) slip = 384;
            if (slip < -384) slip = -384;
            target = (target + slip * 96) & (Q8(4096) - 1);
        }
        int diff = angdiff(target >> 8, cam_ang >> 8);
        /* Follow ordinary turns promptly, but bound the orbit during spins. */
        int k = 7 * dt;
        if (k > TICKS) k = TICKS;
        if (diff > 256) diff = 256;
        if (diff < -256) diff = -256;
        cam_ang = (cam_ang + (Q8(diff) * (k >> 4)) / (TICKS >> 4)) & (Q8(4096) - 1);
    } else follow_on_foot(foot_step, dt);

    /* ---- sound + HUD */
    int siren = 0;
    for (int i = 0; i < NPOLICE; i++) {
        Car *c = &cars[SLOT_POLICE0 + i];
        if (!c->active || !c->police || wanted == 0) continue;
        int d = dist_approx((c->x >> 8) - pbx, (c->y >> 8) - pby);
        int v = d < M(80) ? 40 - d * 40 / M(80) : 0;
        if (v > siren) siren = v;
    }
    g_snd.siren = siren;
    if (pl.in_car >= 0) {
        Car *c = &cars[pl.in_car];
        int v = c->speed / 4096;
        int av = iabs(v);
        g_hud.speed_mph = av * 9 / 4; g_hud.in_car = 1;
        {
            static u16 in; const Motor *m = motor_of(c->model);
            if (in != c->model) { in = c->model; gears.gear = 0; gears.rev = gears.t = gears.wait = 0; }
            gearbox(&gears, m, iabs(c->speed) >> 8, handling_of(c->model)->top + ((c->mods >> 8) & 3) * 3, keys & KEY_A, drifting, dt);
            if (g_snd.radio_on && g_snd.music_vol) g_snd.engine_vol = g_snd.engine_vol * 9 / 16;      /* v3.21: on the gas the engine was 6 dB over the song */
        }
        g_snd.horn = (keys & KEY_SELECT) ? 1 : 0;
        if (pressed & KEY_UP) radio_step(1);
        if (pressed & KEY_DOWN) radio_step(-1);
        g_snd.nitro = boosting;
        g_hud.nitro = nitro;
        int skid = 0;
        if (drifting) skid = 34 + av / 3;
        if ((keys & KEY_B) && v > 12) skid = 40;
        if ((keys & (KEY_A | KEY_R)) == (KEY_A | KEY_R) && v > 6) skid = 44;
        g_snd.skid = skid > 48 ? 48 : skid;
        tyre_smoke(c, skid && av > 4, dt);
        int dv = iabs(pspeed_before - c->speed) / 4096;
        if (impact > dv) dv = impact;
        if (dv > 5 && !(keys & KEY_B)) { g_snd.crash = dv > 20 ? 64 : dv * 3; g_snd.hit = g_snd.crash; }   /* crunch and thud */
        if (dv > 10) speak_near(VOICE_WOW, plx(), ply(), M(20), SAY_NORMAL);
        if (dv > 16) g_snd.sfx |= SFX_GLASS;                    /* hard hit: breaking glass */
        if (dv > 7) { int amp = dv * M(0.012); jolt(amp > M(0.3) ? M(0.3) : amp); }
#ifdef NEWMAP
        if (frame_no & 1) furn_bump(c);                         /* a car length is 4 m, a frame at most 2 */
#endif
    } else {
        g_hud.speed_mph = 0; g_hud.in_car = 0; g_snd.horn = 0; g_snd.skid = 0; g_snd.nitro = 0;
        tyre_smoke(0, 0, dt); steer_q = 0;
        int best = 0x7fffffff, bi = -1;
        for (int i = 0; i < ncars; i++) {
            if (!cars[i].active || !cars[i].speed) continue;
            int d = dist_approx((cars[i].x >> 8) - pbx, (cars[i].y >> 8) - pby);
            if (d < best) { best = d; bi = i; }
        }
        if (bi >= 0 && best < M(40)) {
            const Motor *m = motor_of(cars[bi].model); const int lo = engine_idle(m->kind), v = iabs(cars[bi].speed / 4096);      /* a car going by: third gear or so */
            g_snd.engine_rpm = lo + (engine_top(m->kind) - lo) * (v > 24 ? 24 : v) / 36; g_snd.engine_set = m->kind; g_snd.engine_note = m->tune; g_snd.engine_gas = !(cars[bi].brk & 127);
            g_snd.engine_vol = 24 - best * 24 / M(40);
        } else g_snd.engine_vol = 0;
        int st = pl.phase >> 8;
        if (pl.moving && st != prev_step) g_snd.step = 2;
        prev_step = st;
    }
    g_hud.near_car = 0;
    if (pl.in_car < 0 && !getin.on)
        for (int i = 0; i < ncars; i++) {
            if (!cars[i].active || IS_WRECK(&cars[i])) continue;
            int dx = (cars[i].x - pl.x) >> 8, dy = (cars[i].y - pl.y) >> 8;
            if (iabs(dx) < M(3.5) && iabs(dy) < M(3.5) && dx * dx + dy * dy < M(3.5) * M(3.5)) g_hud.near_car = 1;   /* box first: far cars would overflow the square */
        }
    hud_basics();
    /* radar */
    g_hud.px = plx(); g_hud.py = ply(); g_hud.pang = cam_ang >> 8;
    /* Only the last quarter of radar_build consumes the icon lists.
       game_update increments frame_no before gba_main takes part 0..3. */
    if (frame_no & 3) return;
    int nb = 0;
    for (int i = 0; i < nmb; i++) { g_hud.bx[nb] = mb_x[i]; g_hud.by[nb] = mb_y[i]; g_hud.bc[nb++] = mb_c[i]; }
    for (int i = 0; i < NPOLICE && nb < 12; i++) {
        Car *c = &cars[SLOT_POLICE0 + i];
        if (c->active && c->police && wanted) { g_hud.bx[nb] = c->x >> 8; g_hud.by[nb] = c->y >> 8; g_hud.bc[nb++] = 4; }
    }
    g_hud.nblips = nb;
    /* pickups within radar range (about 70 m): drawn as icons, guns and health */
    int np = 0;
    pkix_t *pkl = nearby_pickups; int npl = pk_near(g_hud.px, g_hud.py, M(72), pkl);
    for (int q = 0; q < npl && np < MAX_PK_BLIPS; q++) {
        int i = pkl[q];
        if (!pickups[i].avail) continue;
        int dx = pickups[i].x - g_hud.px, dy = pickups[i].y - g_hud.py;
        if (iabs(dx) > M(72) || iabs(dy) > M(72)) continue;
        g_hud.pk_x[np] = (wpos16)pickups[i].x; g_hud.pk_y[np] = (wpos16)pickups[i].y; g_hud.pk_t[np++] = pickups[i].type;
    }
    if (letter_near && np < MAX_PK_BLIPS) {                     /* a letter: close by, or anywhere on the radar once you have ten */
        const NmLetter *l = &nm_letters[letter_near - 1];
        if (dist_approx(l->x - g_hud.px, l->y - g_hud.py) < M(letters_found() >= 10 ? 60 : 30)) { g_hud.pk_x[np] = l->x; g_hud.pk_y[np] = l->y; g_hud.pk_t[np++] = 6; }
    }
    int nlocal = nearby_shops(g_hud.px, g_hud.py);
    for (int k = 0; k < nlocal && np < MAX_PK_BLIPS; k++) {
        int i = local_shops.ids[k];
        int dx = shops[i].x - g_hud.px, dy = shops[i].y - g_hud.py;
        if (iabs(dx) > M(72) || iabs(dy) > M(72)) continue;
        g_hud.pk_x[np] = shops[i].x; g_hud.pk_y[np] = shops[i].y; g_hud.pk_t[np++] = (u8)(10 + shops[i].type + (home_owned(i) ? 32 : 0));
    }
    g_hud.npk = np;
}

/* ---------------------------------------------------------------- scene */
static Camera *cm;
static int cam_gh, cam_gh_init;
SHARED int cam_rel_h = M(2.6);
/* What stands in view goes straight into the list that is drawn: place on the screen, picture and order by depth are worked out
   once (v3.7, scene.s). The C versions here are the reference and run in the PC build; there render.c sorts the list. */
#ifdef SCENE_ASM
#define AT(type, field) __builtin_offsetof(type, field)
struct Scene scn;
_Static_assert(AT(struct Scene, last) == 16 && AT(struct Scene, next) == 20 && AT(struct Scene, mods) == 24 && AT(struct Scene, limit) == 28 &&
               AT(struct Scene, boom) == 32 && AT(struct Scene, focus) == 36 && MAX_SPRITES == 160 && M(110) == 1760 && M(50) == 800, "scene.s Scene");
_Static_assert(sizeof(Car) == 80 && AT(Car, x) == 0 && AT(Car, y) == 4 && AT(Car, head) == 24 && AT(Car, active) == 28 && AT(Car, ai) == 29 && AT(Car, brk) == 30 &&
               AT(Car, model) == 36 && AT(Car, mods) == 38 && AT(Car, police) == 59 && AT(Car, dmg) == 70 && AT(Car, burn) == 76 &&
               MAX_CARS == 60 && AI_NONE == 0 && CAR_AWAKE == 0x80 && CAR_SMOKE == 650 && M(90) == 1440 && AT(__typeof__(pl), in_car) == 0, "scene.s Car");
_Static_assert(sizeof(Ped) == 88 && AT(Ped, x) == 0 && AT(Ped, y) == 4 && AT(Ped, active) == 8 && AT(Ped, down) == 9 && AT(Ped, state) == 10 && AT(Ped, head) == 12 &&
               AT(Ped, phase) == 16 && AT(Ped, stun) == 32 && AT(Ped, run) == 34 && AT(Ped, aim) == 35 && AT(Ped, model) == 36 && AT(Ped, rag) == 76 && AT(Ped, crim) == 79 &&
               MAX_PEDS == 66 && S_IDLE == 3 && PED_DIR_FRAMES == 37 && PED_IDLE == 4 && PED_CYCLE == 16 && M(13) == 208, "scene.s Ped");
#undef AT
int view_dist(int x, int y, int *rel_view);
void push_h(int x, int y, int frame, int h);
void push_decal(int x, int y, int frame);
void push_subject(int frame, int h);
#define SCENE_LIMIT(d) (scn.limit = (d))
#define SCENE_END scn.next
#define SCENE_MODS(m) (scn.mods = (m))
#else
static Sprite *sp; static int nsp, view_lim, next_mods;
#define SCENE_LIMIT(d) (view_lim = (d))
#define SCENE_MODS(m) (next_mods = (m))
#define SCENE_END (sp + nsp)
/* how far away (roughly) a place in view is, and in which direction; -1: further than view_lim, or well out of the picture */
static int view_dist(int x, int y, int *rel_view)
{
    int dx = x - cm->x, dy = y - cm->y;
    if ((unsigned)dx + (unsigned)view_lim > 2u * view_lim || (unsigned)dy + (unsigned)view_lim > 2u * view_lim) return -1;
    int z = (dx * cm->c + dy * cm->s) >> 14;
    if (z < M(1)) return -1;
    int ax = iabs(dx), ay = iabs(dy), d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
    if (d > view_lim) return -1;
    int xs = (dx * cm->s - dy * cm->c) >> 14;
    if (iabs(xs) * FX > z * 95 + M(3) * FX) return -1;
    if (rel_view) *rel_view = iatan2(dy, dx);
    return d;
}
/* a sprite: h is the height over its own ground, the renderer stands it on the drawn ground */
static void push_h(int x, int y, int frame, int h)
{
    if (nsp >= MAX_SPRITES) return;
    sp[nsp].x = x; sp[nsp].y = y; sp[nsp].frame = (u16)frame; sp[nsp].h = (s16)h; sp[nsp].mods = (u16)next_mods; nsp++;
}
static void push_decal(int x, int y, int frame) { push_h(x, y, frame, 0); }      /* flat on the ground: sorted behind what stands on it (IS_DECAL) */
static void push_subject(int frame, int h) { cm->focus_n = cm->focus == nsp - 1 ? cm->focus_n + 1 : 1; cm->focus = nsp; sp[nsp].across = 0; push_h(plx(), ply(), frame, h); }   /* you, as the camera follows you */
#endif
/* you stand that far to the left of the middle while you aim freely */
#ifdef SCENE_ASM
#define AIM_SIDE(list) do { if (aim_sh && scn.focus >= 0) (list)[scn.focus].across = (s16)-aim_sh; } while (0)
#else
#define AIM_SIDE(list) ((list)[cm->focus].across = (s16)-aim_sh)
#endif
static void push(int x, int y, int frame) { push_h(x, y, frame, 0); }

/* night lights on the ground (street lamps, fires, explosions): collected while the scene is built,
   turned into OBJ-window shapes by game_lights */
typedef struct { int x, y, r, lv; } Glow;          /* ground centre, radius (units), brightness 1..16 */
#define MAX_GLOW 24
EWRAM_BSS static Glow glow[MAX_GLOW];
static int nglow, glow_night;                      /* glow_night: 0 by day .. 200 darkest */
static void add_glow(int x, int y, int r, int lv)
{
    if (GROUND_LIGHTS && nglow < MAX_GLOW && lv > 0) { Glow *g = &glow[nglow++]; g->x = x; g->y = y; g->r = r; g->lv = lv; }
}
#ifdef NEWMAP
/* Furniture kinds in gen_map.py's order (F_SIGNAL..): first frame, stored views, how far it is drawn.
   Views: 8 all round; 5 half a turn (the rest mirrored); 4 = 0, 45 and 90 degrees of something that looks the
   same from behind; 3 = back, side, front; 1 the same picture from everywhere. */
SHARED const struct __attribute__((aligned(4))) { u16 frame; u8 views, range; } furn_kind[16] = {     /* scene.s reads it as words */
    { PROP_TLIGHT, 8, 80 }, { PROP_HYDRANT, 1, 36 }, { PROP_TRASH, 1, 42 }, { ST_UTIL, 1, 48 }, { ST_BAGS, 1, 38 },
    { ST_BENCH, 5, 44 }, { ST_MAIL, 5, 46 }, { ST_NEWS, 5, 42 }, { ST_PLANTER, 4, 46 }, { ST_BUSH, 1, 56 }, { ST_FLOWER, 1, 56 },
    { ST_PICNIC, 4, 56 }, { ST_GUARD, 3, 80 }, { ST_UMBRELLA, 1, 80 }, { ST_UMBRELLA1, 1, 80 }, { ST_UMBRELLA2, 1, 80 },
};
/* Furniture the player's car has knocked over: it flies off, bounces, lies for a moment and is gone until
   you have been away (the oldest of 8 comes back first). Signals, lamps and utility boxes stand firm. */
typedef struct { u16 id, t; int n, x, y, h, vx, vy, vh; } FurnHit;     /* t: ticks since the hit, 0 = free; x, y, h in 1/256 units */
enum { NFURNHIT = 8, FURN_LIFE = TICKS * 5 / 2 };
EWRAM_BSS static FurnHit furn_hit[NFURNHIT];
static int furn_no;
static u8 furn_hits;                                 /* anything knocked over at all? */
static u8 prop_ok;                                   /* 0: the list of props (props_gather) has to be made again */
static __attribute__((noinline)) int furn_gone(int id)
{
    for (int i = 0; i < NFURNHIT; i++) if (furn_hit[i].t && furn_hit[i].id == id) return 1;
    return 0;
}
/* does the player's car touch anything loose? Looks through the chunks (64 m) its nose and tail are in */
static __attribute__((noinline)) void furn_bump(Car *c)
{
    static const u8 rad[16] = { 0, M(0.3), M(0.4), 0, M(0.6), M(0.8), M(0.35), M(0.35), M(0.7), M(0.6), M(0.6), M(0.9), M(0.8), M(0.6), M(0.6), M(0.6) };
#ifdef NOBUMP
    return;
#endif
    if (iabs(c->speed) < Q8(M(2))) return;
    int hl, hw, a = c->head >> 8, ca = icos(a), sa = isin(a), px = c->x >> 8, py = c->y >> 8;
    dims_of(c->model, &hl, &hw);
    int x0 = clampi((px - M(4)) >> 10, 0, NM_NC-1), x1 = clampi((px + M(4)) >> 10, 0, NM_NC-1);
    for (int cy = clampi((py - M(4)) >> 10, 0, NM_NC-1); cy <= clampi((py + M(4)) >> 10, 0, NM_NC-1); cy++)
    for (int i = nm_fstart[cy*NM_NC+x0], e = nm_fstart[cy*NM_NC+x1+1]; i < e; i++) {
        const NmLamp *f = &nm_furn[i];
        int dx = f->x - px, dy = f->y - py;
        if ((unsigned)(dx + M(4)) > (unsigned)M(8) || (unsigned)(dy + M(4)) > (unsigned)M(8)) continue;
        int r = rad[f->pad], lx = (dx * ca + dy * sa) >> 14, ly = (dy * ca - dx * sa) >> 14;
        if (!r || iabs(lx) > hl + r || iabs(ly) > hw + r || furn_gone(i)) continue;
        int k = 0;
        for (int j = 1; j < NFURNHIT; j++) if (!furn_hit[j].t || (furn_hit[k].t && furn_hit[j].n < furn_hit[k].n)) k = j;
        FurnHit *h = &furn_hit[k];
        int vx, vy, v = iabs(c->speed) >> 12;                /* m/s */
        car_vel(c, &vx, &vy);
        h->id = i; h->t = 1; h->n = ++furn_no; h->x = Q8(f->x); h->y = Q8(f->y); h->h = 0;
        h->vx = vx + vx / 8 - Q8(ly) * 2 * sa / 16384 + (int)(rnd() % Q8(M(2))) - Q8(M(1));      /* on ahead and to its side */
        h->vy = vy + vy / 8 + Q8(ly) * 2 * ca / 16384 + (int)(rnd() % Q8(M(2))) - Q8(M(1));
        h->vh = Q8(M(2)) + Q8(M(1)) * (v > 24 ? 24 : v) / 5;
        if (f->pad >= 8) h->vh /= 3;                         /* the big ones (planters on) skid more than they fly */
        furn_hits = 1; prop_ok = 0;
        c->speed -= c->speed >> 5;
        if (g_snd.crash < 22) g_snd.crash = v > 10 ? 22 : 14;
        jolt(M(0.05));
    }
}
static __attribute__((noinline)) void furn_update(int dt)
{
    if (!furn_hits) return;
    furn_hits = 0;
    for (int i = 0; i < NFURNHIT; i++) {
        FurnHit *h = &furn_hit[i];
        if (!h->t) continue;
        furn_hits = 1;
        if (h->t >= FURN_LIFE) {                             /* gone; back on its spot once you are well away */
            const NmLamp *f = &nm_furn[h->id];
            if (dist_approx(f->x - plx(), f->y - ply()) > M(130)) { h->t = 0; prop_ok = 0; }
            continue;
        }
        h->t = (u16)(h->t + dt > FURN_LIFE ? FURN_LIFE : h->t + dt);
        int s = dt >> 6;                                     /* 1/256 s */
        h->x += (h->vx >> 8) * s; h->y += (h->vy >> 8) * s; h->h += (h->vh >> 8) * s;
        h->vh -= (Q8(M(9.8)) >> 8) * s;
        if (h->h <= 0) {
            h->h = 0; h->vh = h->vh < -Q8(M(2)) ? -h->vh / 3 : 0;
            h->vx -= h->vx >> 2; h->vy -= h->vy >> 2;
        }
    }
}
static __attribute__((noinline)) int furn_frame(int kind, int rel)
{
    int f = furn_kind[kind].frame, i = ((rel + 256) >> 9) & 7;
    switch (furn_kind[kind].views) {
    case 8: return f + i;
    case 5: return i > 4 ? (f + 8 - i) | 0x8000 : f + i;
    case 4: i &= 3; return i == 3 ? (f + 1) | 0x8000 : f + i;
    case 3: i = ((rel + 512) >> 10) & 3; return i == 3 ? (f + 1) | 0x8000 : f + i;
    }
    return f;
}
/* ---- trees, lamps, water towers and furniture (v3.7). props_gather goes through the chunks round the camera now and then
   and lists what can come into view before the next time: until then the camera moves at most PROP_MOVE along x and y and
   turns at most 15 degrees. scene_props draws from the list. */
enum { PROP_LIMIT = 320, PROP_MOVE = 192, PROP_TURN = 259288747, PROP_AHEAD = 96, PROP_TURNED = 266475130 };   /* cosines * 2^28: 15 degrees, 7 */
EWRAM_BSS SHARED struct { u32 at[PROP_LIMIT], what[PROP_LIMIT]; } prop_near;    /* x | y << 16; which one | how far it is drawn, in m << 16 | kind << 24 */
static int prop_n;
static struct { int x, y, c, s; } prop_eye;          /* where the camera was */
struct Pick { int x, y, c, s, reach, step, kind; };
#ifdef SCENE_ASM
_Static_assert(__builtin_offsetof(struct Pick, reach) == 16 && __builtin_offsetof(struct Pick, kind) == 24 && sizeof(NmTree) == 4 && sizeof(NmLamp) == 8 &&
               sizeof(NmTower) == 8 && __builtin_offsetof(NmLamp, head) == 4 && __builtin_offsetof(NmLamp, pad) == 6 && __builtin_offsetof(NmTower, bld) == 6 &&
               sizeof furn_kind == 64 && _Alignof(__typeof__(furn_kind[0])) == 4 && (NM_OFF_TREES | NM_OFF_LAMPS | NM_OFF_TOWERS | NM_OFF_FURN) % 4 == 0 && PROP_LIMIT == 320 && M(1.85) == 29 && M(6.72) == 107 && SPR_LIGHT == 0x7FF0, "scene.s props");
int props_pick(const u8 *first, const u8 *end, int n, const struct Pick *p);
void scene_props(int n, int lights);
#else
/* the props of one kind in a row of chunks: those that can come into view (51.3 degrees to a side, and some) go into the list */
static int props_pick(const u8 *first, const u8 *end, int n, const struct Pick *p)
{
    for (; first < end && n < PROP_LIMIT - 1; first += p->step) {
        const NmLamp *f = (const NmLamp *)first;             /* all begin with their place */
        int dx = f->x - p->x, dy = f->y - p->y, z = dx * p->c + dy * p->s, x = iabs(dx * p->s - dy * p->c);
        if (z < -(456 << 14) || x > z + (z >> 2) + (568 << 14)) continue;
        int ax = iabs(dx), ay = iabs(dy), d = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
        if (d > p->reach) continue;
        u32 w;
        if (p->kind == 0) {
            if (nm_tkind[(const NmTree *)first - nm_trees] != 1) w = TREE | 120 << 16;
            else if (d > M(55) + 288) continue;              /* street trees are left out sooner */
            else w = PROP_STREETTREE | 55 << 16;
        } else if (p->kind == 1) w = (u16)f->head | 70 << 16 | 1 << 24;
        else if (p->kind == 2) w = ((const NmTower *)first)->bld | 170 << 16 | 2 << 24;
        else {
            int k = f->pad;
            if (d > M(1) * furn_kind[k].range + 288) continue;
            w = (furn_kind[k].views == 1 ? (u32)furn_kind[k].frame : (f->head & 4095) | (u32)k << 12 | 4u << 24) | (u32)furn_kind[k].range << 16;
        }
        prop_near.at[n] = f->x | (u32)f->y << 16; prop_near.what[n++] = w;
    }
    return n;
}
static void lamp_glow(int x, int y, int head);
static void scene_props(int n, int lights)
{
    for (int i = 0; i < n; i++) {
        const u32 w = prop_near.what[i];
        const int x = prop_near.at[i] & 65535, y = prop_near.at[i] >> 16, kind = w >> 24;
        int view;
        view_lim = M(1) * (int)(w >> 16 & 255);
        if (view_dist(x, y, &view) < 0) continue;
        if (kind == 0) push(x, y, w & 65535);
        else if (kind == 1) {
            push(x, y, LAMP + (((((int)w - view) & 4095) + 256) >> 9 & 7));
            if (lights) lamp_glow(x, y, w & 4095);
        } else if (kind == 2) push_h(x, y, PROP_WATERTOWER, w & 65535);
        else push(x, y, furn_frame(w >> 12 & 15, ((int)w - view) & 4095));
    }
}
#endif
/* how far a wedge of 51.3 degrees to either side (z * 5/4) reaches along a direction, k and q its own along and across it; 14 bits */
static int wedge_reach(int k, int q)
{
    if (k >= 10235) return 16384;
    k = (k * 10235 + iabs(q) * 12794) >> 14;
    return k < 0 ? 0 : k;
}
static __attribute__((noinline)) void props_gather(void)
{
    static const struct { int at, start; u8 step, metres; } tab[4] = {
        { NM_OFF_TREES, NM_OFF_TREE_START, sizeof(NmTree), 120 }, { NM_OFF_LAMPS, NM_OFF_LAMP_START, sizeof(NmLamp), 70 },
        { NM_OFF_TOWERS, NM_OFF_TOWER_START, sizeof(NmTower), 170 }, { NM_OFF_FURN, NM_OFF_FURN_START, sizeof(NmLamp), 80 },
    };
    const int c = vw.c, s = vw.s;
    /* as from a little further on, the way the camera looks: that is where it mostly goes */
    struct Pick p = { vw.x + ((c * PROP_AHEAD) >> 14), vw.y + ((s * PROP_AHEAD) >> 14), c, s, 0, 0, 0 };
    const int e0 = wedge_reach(-c, s), e1 = wedge_reach(c, s), e2 = wedge_reach(-s, c), e3 = wedge_reach(s, c);
    int n = 0;
    prop_eye.x = p.x; prop_eye.y = p.y; prop_eye.c = c; prop_eye.s = s;
    for (int kind = 0; kind < 4; kind++) {
        const int step = tab[kind].step;
        p.reach = M(1) * tab[kind].metres + 288; p.step = step; p.kind = kind;
        const int q = p.reach + 456;                          /* the wedge begins 456 units behind the camera */
        int x0 = (p.x - ((e0 * q + 456 * c) >> 14) - 8) >> 10, x1 = (p.x + ((e1 * q - 456 * c) >> 14) + 8) >> 10;
        int y0 = (p.y - ((e2 * q + 456 * s) >> 14) - 8) >> 10, y1 = (p.y + ((e3 * q - 456 * s) >> 14) + 8) >> 10;
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > NM_NC - 1) x1 = NM_NC - 1; if (y1 > NM_NC - 1) y1 = NM_NC - 1;
        if (x0 > x1) continue;
        const u8 *at = (const u8 *)NM_BLOB + tab[kind].at;
        const u16 *start = (const u16 *)((const u8 *)NM_BLOB + tab[kind].start) + y0 * NM_NC + x0;
        for (int j = y0; j <= y1; j++, start += NM_NC) {
            int i = start[0], e = start[x1 + 1 - x0];
            if (i < e) n = props_pick(at + i * step, at + e * step, n, &p);
        }
    }
    if (furn_hits) for (int i = 0; i < NFURNHIT; i++) if (furn_hit[i].t) {      /* knocked over: not on its spot */
        const NmLamp *f = &nm_furn[furn_hit[i].id];
        for (int k = 0; k < n; k++) if (prop_near.at[k] == (f->x | (u32)f->y << 16)) prop_near.what[k] = 0;
    }
    if (n & 1) { prop_near.at[n] = (p.x & 65535) | (u32)p.y << 16; prop_near.what[n++] = 0; }     /* scene_props takes them in pairs; this one is never drawn */
    prop_n = n; prop_ok = 1;
}
static int prop_moved(int far, int cosine)
{
    return !prop_ok || iabs(vw.x - prop_eye.x) > far || iabs(vw.y - prop_eye.y) > far || vw.c * prop_eye.c + vw.s * prop_eye.s < cosine;
}
/* while waiting for a flip (gba_main.c): make the list again before it has to be done in the middle of a frame */
void scene_near_ahead(void) { if (prop_moved(PROP_AHEAD + 24, PROP_TURNED)) props_gather(); }
#endif

/* a street lamp after dark: the lamp head glows and its light lands on the ground under it */
static void lamp_glow(int x, int y, int head)
{
    int a = head & 4095, hx = x + ((icos(a) * M(1.85)) >> 14), hy = y + ((isin(a) * M(1.85)) >> 14);   /* sprites_sdf.Lamp */
    push_h(hx, hy, SPR_LIGHT + 2, M(6.72));
    add_glow(hx, hy, M(7), 1 + glow_night * 4 / 200);
}
/* frame within a person set: idle / walk / run / aim, 18 per view direction */
/* frame within a person set from the view-relative heading (4096 per turn): 16 directions, of which
   0..8 are stored and 9..15 drawn mirrored (bit 15); walk and run cycles have PED_CYCLE frames */
/* frames per view direction: PED_IDLE breathing frames, PED_CYCLE walk, PED_CYCLE run, then aim.
   breath: which breathing frame a standing person shows (from the game clock, offset per person) */
static int ped_frame(int base, int rel, int moving, int running, int aiming, int phase, int breath)
{
    int d = ((rel + 128) >> 8) & 15, flip = 0;
    if (d > 8) { d = 16 - d; flip = 0x8000; }
    int cyc = ((phase & 511) * PED_CYCLE) >> 9;
    int k = breath & (PED_IDLE - 1);
    if (aiming) k = PED_IDLE + 2 * PED_CYCLE;
    else if (running) k = PED_IDLE + PED_CYCLE + cyc;
    else if (moving) k = PED_IDLE + cyc;
    return (base + d * PED_DIR_FRAMES + k) | flip;
}
/* the numbers of the player's pictures on the move with a gun up: tools/mh_legs_numbers.py has the same */
static int leg_picture(int n)
{
    if (n >= 318) return PED_MARTA + PED_BLOCK + 37 * ((n - 318) / 36) + (n - 318) % 36;
    const int set = n >= 180 ? PED_DEE : PED_BOHDAN; if (n >= 180) n -= 180;
    return set + PED_BLOCK + 37 * (n / 20) + n % 20;
}
/* ragdoll in flight: 3 stored views (behind, side, front) x 8 pitch angles; the other side mirrored */
static int ped_tumble_frame(int base, int rel, int ang)
{
    int v = ((rel + 512) >> 10) & 3, flip = 0;
    if (v == 3) { v = 1; flip = 0x8000; }
    return (base + PED_TUMBLE + v * 8 + (((ang + 256) >> 9) & 7)) | flip;
}

/* camera elevation level for a car at this distance: 16, 11, 7 or 4 degrees */
static int elev_level(int d)
{
    int dh = cam_rel_h - M(0.55);
    if (dh * 100 > d * 24) return 0;
    if (dh * 1000 > d * 158) return 1;
    if (dh * 1000 > d * 96) return 2;
    return 3;
}

/* Headlight beams of Niko's car after dark. The lamps light a wedge of road ahead, starting as wide as the
   car; it is projected to the screen as one span per scanline (tab[y]: WIN0H low half, WIN1H high half) with
   a brightness per scanline (lv[y]: BLDY), bright near the car and fading with distance. The VBlank handler
   feeds both tables to the hardware by HBlank DMA and the hardware brightens the picture inside the window,
   so the beam costs no drawing time. Returns 1 when the beam is on. */
/* Night lights (street lamps, fires, explosions): ellipses of light on the ground, drawn with the second
   hardware window (WIN1, one span per scanline, fed by the same HBlank DMA as the headlight beam's WIN0)
   and the beam's per-scanline BLDY, raised to each light's level on its rows (brightest at its middle).
   Where two pools share rows the nearer one wins, or both when they nearly touch. Lights whose centre is
   behind a wall are left out. Returns 1 when anything is lit. */
int render_ground_hidden(int px, int y, int z);    /* render.c: is a ground point behind a nearer wall? */
__attribute__((section(".romcode"))) int game_lights(u32 *tab, u16 *lv, int beam, const Camera *cm)
{
    if (!nglow || gstate != GS_PLAY || g_hud.menu_n) return 0;
    if (!beam) for (int y = 0; y < SCR_H; y++) { tab[y] = 0; lv[y] = 0; }
    enum { NL = 10 };
    int pick[NL], pz[NL], np = 0;
    for (int i = 0; i < nglow; i++) {                  /* the nearest few in front of the camera */
        int dx = glow[i].x - cm->x, dy = glow[i].y - cm->y;
        int z = (dx * cm->c + dy * cm->s) >> 14;
        if (z < M(1) - glow[i].r || z > M(70)) continue;
        int x = (dx * cm->s - dy * cm->c) >> 14;
        if (iabs(x) > z + glow[i].r + M(4)) continue;  /* well outside the view */
        int k = np < NL ? np++ : NL;
        if (k == NL) { if (z >= pz[NL - 1]) continue; k = NL - 1; }
        while (k > 0 && pz[k - 1] > z) { pick[k] = pick[k - 1]; pz[k] = pz[k - 1]; k--; }
        pick[k] = i; pz[k] = z;
    }
    static const u8 oval[17] = { 255, 254, 251, 247, 241, 234, 225, 214, 201, 187, 170, 151, 128, 102, 72, 50, 30 };   /* sqrt(1-t^2) */
    u8 sl[SCR_H], sr[SCR_H], sv[SCR_H];               /* this frame's WIN1 span and its light level per row */
    for (int y = 0; y < SCR_H; y++) sv[y] = 0;
    int any = 0;
    for (int q = 0; q < np; q++) {                     /* nearest first */
        const Glow *g = &glow[pick[q]];
        int dx = g->x - cm->x, dy = g->y - cm->y;
        int z = pz[q], x = (dx * cm->s - dy * cm->c) >> 14;
        int e = cm->h - ground_h(g->x, g->y);           /* eye over the lit ground */
        if (e < M(0.5)) continue;
        int zc = z < M(1.5) ? M(1.5) : z;
        int xc = 120 + x * 2 * FX / zc, yc = HORIZON + e * FY / zc;
        if (z >= M(1.5) && render_ground_hidden(xc, yc, z)) continue;
        int zf = z + g->r, zn = z - g->r;
        int hw = g->r * 2 * FX / zc;
        int hT = yc - (HORIZON + e * FY / zf);
        int hB = zn < M(0.6) ? 400 : HORIZON + e * FY / zn - yc;
        if (hw < 2 || hT < 1) continue;
        int L = g->lv - (z > M(25) ? (z - M(25)) * g->lv / M(50) : 0);   /* fades with distance */
        if (L < 1) L = 1; if (L > 16) L = 16;
        int y0 = yc - hT, y1 = yc + hB;
        if (y0 < 0) y0 = 0; if (y1 > SCR_H) y1 = SCR_H;
        int rT = (16 << 12) / hT, rB = (16 << 12) / (hB < 1 ? 1 : hB);
        for (int y = y0; y < y1; y++) {
            int t = y < yc ? ((yc - y) * rT) >> 12 : ((y - yc) * rB) >> 12;
            if (t > 16) t = 16;
            int w = (hw * oval[t]) >> 8;
            int a = xc - w, b = xc + w;
            if (t >= 12 && (y & 1)) { a += 2; b -= 2; }  /* a ragged rim */
            if (a < 0) a = 0; if (b > 240) b = 240;
            if (a >= b) continue;
            int lr = 1 + (((L - 1) * oval[t]) >> 8);  /* brightest across the middle */
            if (!sv[y]) { sl[y] = (u8)a; sr[y] = (u8)b; sv[y] = (u8)lr; }
            else if (a <= sr[y] + 6 && b >= sl[y] - 6) {   /* touching a nearer pool: one span over both */
                if (a < sl[y]) sl[y] = (u8)a;
                if (b > sr[y]) sr[y] = (u8)b;
                if (lr > sv[y]) sv[y] = (u8)lr;
            }
            any = 1;
        }
    }
    if (!any) return 0;
    for (int y = 0; y < SCR_H; y++) if (sv[y]) {
        tab[y] = (tab[y] & 0xFFFF) | ((u32)sl[y] << 24) | ((u32)sr[y] << 16);
        if (lv[y] < sv[y]) lv[y] = sv[y];
    }
    return 1;
}
__attribute__((section(".romcode"))) int game_beam(u32 *tab, u16 *lv, const Camera *cm)
{
    if (pl.in_car < 0 || gstate != GS_PLAY || g_hud.menu_n) return 0;
    int dl = tod_daylight(game_tod());
    if (dl >= 200) return 0;
    Car *c = &cars[pl.in_car];
    if (IS_WRECK(c)) return 0;
    int hl, hw; dims_of(c->model, &hl, &hw);
    int a = c->head >> 8, fx = icos(a), fy = isin(a);
    int gx = c->x >> 8, gy = c->y >> 8, eye = cm->h - ground_h(gx, gy);
    int top = (200 - dl) * 9 / 200 + 2;                        /* brightness right in front of the car */
    for (int y = HORIZON - 40; y < SCR_H; y++) { tab[y] = 0; lv[y] = 0; }     /* rows above are never lit */
    /* outline of Niko's car on screen: roof line, then the body widening below it (the sprite is drawn
       at the depth of the car's centre) */
    int car_top, car_bot, car_x, roof_w, body_w, body_r;
    {
        int dx = gx - cm->x, dy = gy - cm->y;
        int cz = (dx * cm->c + dy * cm->s) >> 14, cx = (dx * cm->s - dy * cm->c) >> 14;
        if (cz < M(2)) cz = M(2);
        car_top = HORIZON + (eye - M(1.45)) * FY / cz;
        body_r = M(0.5) * FY / cz;                             /* rows from the roof line to the shoulders */
        car_bot = HORIZON + eye * FY / cz + M(1.2) * FY / cz;
        car_x = 120 + cx * 2 * FX / cz;
        roof_w = (hw * 3 >> 2) * 2 * FX / cz; body_w = (hw + M(0.15)) * 2 * FX / cz;
    }
    /* the beam stops at the first wall straight ahead and splashes on it */
    int reach = M(52), wall = 0, wx0 = 0, wy0 = 0;
    for (int d = M(1); d <= M(52); d += M(1)) {
        int qx = gx + ((fx * (hl + d)) >> 14), qy = gy + ((fy * (hl + d)) >> 14);
        if (world_point_blocked(qx, qy, 0)) { reach = d; wall = ground_mat(qx, qy) != TM_WATER; wx0 = qx; wy0 = qy; break; }
    }
    /* polygon on the ground: left lamp, a fan of far points, right lamp */
    static const s16 fan[5] = { -290, -145, 0, 145, 290 };       /* about +-25 degrees */
    enum { NP = 7 };
    int px[NP], pz[NP], pe[NP];                                 /* pe: eye height over the ground at the point */
    for (int k = 0; k < NP; k++) {
        int lat = k == 0 ? hw : k == NP - 1 ? -hw : 0;
        int wx = gx + ((fx * hl - fy * lat) >> 14), wy = gy + ((fy * hl + fx * lat) >> 14);
        if (k > 0 && k < NP - 1) {
            int b = a + fan[k - 1], L = (k == 1 || k == 5) ? reach * 4 / 5 : reach;
            int side = ((k - 3) * hw) >> 1;                       /* fan out from across the car's width */
            wx += ((icos(b) * L - fy * -side) >> 14); wy += ((isin(b) * L + fx * -side) >> 14);
        }
        int dx = wx - cm->x, dy = wy - cm->y;
        pe[k] = cm->h - ground_h(wx, wy);
        pz[k] = (dx * cm->c + dy * cm->s) >> 14;
        px[k] = (dx * cm->s - dy * cm->c) >> 14;
    }
    int qx[NP * 2], qy[NP * 2], n = 0;                          /* clip to z >= 1 m, then project (y in 1/16 rows) */
    const int ZN = M(1);
    for (int k = 0; k < NP; k++) {
        int k2 = k + 1 == NP ? 0 : k + 1;
        int x0 = px[k], z0 = pz[k], x1 = px[k2], z1 = pz[k2];
        if (z0 >= ZN) { qx[n] = 120 + x0 * 2 * FX / z0; qy[n] = HORIZON * 16 + pe[k] * FY * 16 / z0; n++; }
        if ((z0 >= ZN) != (z1 >= ZN)) {
            int xi = x0 + (x1 - x0) * (ZN - z0) / (z1 - z0);
            int ei = pe[k] + (pe[k2] - pe[k]) * (ZN - z0) / (z1 - z0);
            qx[n] = 120 + xi * 2 * FX / ZN; qy[n] = HORIZON * 16 + ei * FY * 16 / ZN; n++;
        }
    }
    if (n >= 3) {
        u8 xl[SCR_H], xr[SCR_H];
        int qa = qy[0], qb = qy[0];
        for (int k = 1; k < n; k++) { if (qy[k] < qa) qa = qy[k]; if (qy[k] > qb) qb = qy[k]; }
        int ylo = (qa + 15) >> 4, yhi = (qb >> 4) + 1;
        if (ylo < HORIZON - 40) ylo = HORIZON - 40;              /* uphill, the lit road can reach above the horizon */
        if (yhi > SCR_H) yhi = SCR_H;
        for (int y = ylo; y < yhi; y++) { xl[y] = 240; xr[y] = 0; }
        for (int k = 0; k < n; k++) {
            int k2 = k + 1 == n ? 0 : k + 1;
            int x0 = qx[k], y0 = qy[k], x1 = qx[k2], y1 = qy[k2];
            if (y0 == y1) continue;
            if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
            int ya = (y0 + 15) >> 4, yb = (y1 + 15) >> 4;
            if (ya < ylo) ya = ylo;
            if (yb > yhi) yb = yhi;
            if (ya >= yb) continue;
            int slope = ((x1 - x0) << 12) / (y1 - y0);
            int xx = (x0 << 12) + slope * ((ya << 4) - y0);
            for (int y = ya; y < yb; y++, xx += slope << 4) {
                int xv = xx >> 12;
                int l = xv < 0 ? 0 : xv > 240 ? 240 : xv;
                if (l < xl[y]) xl[y] = (u8)l;
                if (l > xr[y]) xr[y] = (u8)l;
            }
        }
        /* brightness falls off with distance: full at the car's roof line, 1 at the far end */
        int near_y = car_top < yhi ? car_top : yhi, span = near_y - ylo;
        int rs = span > 0 ? 4096 / span : 0;
        for (int y = ylo; y < yhi; y++) {
            int l = xl[y], r = xr[y];
            if (r <= l) continue;
            if (y >= car_top && y < car_bot) {                     /* the car hides the road behind it */
                int w = y - car_top >= body_r ? body_w : roof_w + (body_w - roof_w) * (y - car_top) / body_r;
                int cl = car_x - w, cr = car_x + w;
                if (r > cl && l < cr) { if (cl - l >= r - cr) r = cl; else l = cr; }
                if (r <= l) continue;
            }
            int f = y >= near_y ? 4096 : (y - ylo) * rs;            /* 0 far .. 4096 near */
            int b = 2 + (((top - 2) * f) >> 12);
            if (y >= car_top) b = top - ((top * (y - car_top)) >> 6);    /* beside the car: a little dimmer as it nears the camera */
            if (b < 1) b = 1;
            tab[y] = ((u32)l << 8) | (u32)r;
            lv[y] = (u16)b;
        }
    }
    if (wall) {                                                /* the lit patch on the wall, up to lamp-glare height */
        int dx = wx0 - cm->x, dy = wy0 - cm->y;
        int zw = (dx * cm->c + dy * cm->s) >> 14, xw = (dx * cm->s - dy * cm->c) >> 14;
        if (zw > M(2)) {
            const int ew = cm->h - ground_h(wx0, wy0);           /* eye over the ground at the wall */
            int yg = HORIZON + ew * FY / zw + 2, yt = HORIZON + (ew - M(1.9)) * FY / zw;
            int half = hw + M(0.5) + (reach * 5 >> 4);
            int l = 120 + (xw - half) * 2 * FX / zw, r = 120 + (xw + half) * 2 * FX / zw;
            if (yt < HORIZON - 40) yt = HORIZON - 40;
            if (yg > SCR_H) yg = SCR_H;
            static const u8 oval[17] = { 255, 254, 251, 247, 241, 234, 225, 214, 201, 187, 170, 151, 128, 102, 72, 50, 30 };   /* sqrt(1-t^2) */
            int mid = (yt + yg) >> 1, hh = (yg - yt) >> 1, cxs = (l + r) >> 1, hx = (r - l) >> 1;
            if (hh < 1) hh = 1;
            int rh = 4096 / hh;
            int wb = top - (reach >> 7); if (wb < 2) wb = 2;       /* nearer walls catch more light */
            for (int y = yt; y < yg; y++) {
                int t = ((y > mid ? y - mid : mid - y) * rh) >> 8; if (t > 16) t = 16;
                int w = hx * oval[t] >> 8;
                int a0 = cxs - w, b0 = cxs + w;
                if (a0 < 0) a0 = 0; if (b0 > 240) b0 = 240;
                if (y >= car_top && y < car_bot && b0 > car_x - body_w && a0 < car_x + body_w) {
                    if (car_x - body_w - a0 >= b0 - car_x - body_w) b0 = car_x - body_w; else a0 = car_x + body_w;
                }
                if (b0 <= a0) continue;
                tab[y] = ((u32)a0 << 8) | (u32)b0;
                lv[y] = (u16)(t > 11 ? wb - 1 : wb);               /* softer rim */
            }
        }
    }
    return 1;
}

/* can the ground anywhere between (x0, y0) and (x1, y1) rise above lim? Bilinear heights never exceed the
   highest height-map sample of their cell, so if no sample around the segment does, no point on it does. */
static int boom_bank(int x0, int y0, int x1, int y1, int lim)
{
#if defined(HILL_SCALE)
    (void)x0; (void)y0; (void)x1; (void)y1; (void)lim; return 1;
#elif defined(HILLS)
    const int hi = (HM_W - 1) * 128 - 1;
    int ua = (x0 < x1 ? x0 : x1) - HM_ORG, ub = (x0 < x1 ? x1 : x0) - HM_ORG;
    int va = (y0 < y1 ? y0 : y1) - HM_ORG, vb = (y0 < y1 ? y1 : y0) - HM_ORG;
    if (ua < 0) ua = 0; if (va < 0) va = 0; if (ub > hi) ub = hi; if (vb > hi) vb = hi;
    if (ua > hi) ua = hi; if (va > hi) va = hi; if (ub < 0) ub = 0; if (vb < 0) vb = 0;
    int m = 0;
    for (int v = va >> 7; v <= (vb >> 7) + 1; v++)
        for (int u = ua >> 7; u <= (ub >> 7) + 1; u++) { int h = HM_DATA[v * HM_W + u]; if (h > m) m = h; }
    return m * 4 - 16 > lim;
#else
    (void)x0; (void)y0; (void)x1; (void)y1; (void)lim; return 0;
#endif
}

static void scene_doors(void)
{
    const Camera *cam = cm;
    int count = nearby_shops(cam->x, cam->y);
    for (int k = 0; k < count; k++) {
        int i = local_shops.ids[k];
        int x = shops[i].x, y = shops[i].y;
        const int box = pl.in_car >= 0 && kerb_light(i, &x, &y);          /* in a car: the box to pull into */
        if ((unsigned)(x - cam->x + M(45)) > 2u*M(45) ||
            (unsigned)(y - cam->y + M(45)) > 2u*M(45)) continue;
        if (view_dist(x,y,0) >= 0) push(x,y,box ? FX_GARAGE : FX_BEAM+1);
    }
}

#ifdef NEWMAP
/* v2.26: backed up against a building, the boom used to fold until the car or the player filled the screen or
   dropped out of it. Building faces are never drawn from behind, so the camera may stand inside the building
   (or over the water and rails) as long as nothing else lies between it and the subject. */
static __attribute__((noinline)) int cam_can_back(int tx, int ty, int c, int s, int dist)
{
    int px = tx - ((c * dist) >> 14), py = ty - ((s * dist) >> 14);
    int x0 = px < tx ? px : tx, x1 = px < tx ? tx : px, y0 = py < ty ? py : ty, y1 = py < ty ? ty : py;
    int cx0 = clampi((x0 >> 10) - 1, 0, NM_NC - 1), cx1 = clampi((x1 >> 10) + 1, 0, NM_NC - 1);
    int cy0 = clampi((y0 >> 10) - 1, 0, NM_NC - 1), cy1 = clampi((y1 >> 10) + 1, 0, NM_NC - 1);
    const NmBld *in = 0, *cand[8]; int nc = 0;
    for (int j = cy0; j <= cy1; j++)
        for (int k = nm_bstart[j * NM_NC + cx0], e = nm_bstart[j * NM_NC + cx1 + 1]; k < e; k++) {
            const NmBld *b = &nm_blds[k];
            if (b->x1 <= x0 || b->x0 >= x1 || b->y1 <= y0 || b->y0 >= y1 || (b->flags & 2)) continue;
            if (nc == 8) return 0;
            cand[nc++] = b;
        }
    for (int t = dist; t > M(1); t -= M(0.75)) {               /* from the camera to the subject */
        int x = tx - ((c * t) >> 14), y = ty - ((s * t) >> 14);
        for (int i = 0; i < nc; i++) {
            const NmBld *b = cand[i];
            int q = 0;
            for (; q < 4; q++) if ((((x - b->x[q]) * b->nx[q] + (y - b->y[q]) * b->ny[q]) >> 14) >= 0) break;
            if (q < 4) continue;
            if (t == dist) in = b; else if (b != in) return 0;
        }
    }
    return 1;
}
#endif

/* A tail lamp's three shades: off, after dark, braking. The first three are only used for that (tools/borough.py). */
const u8 lamp_off[3] = { 203, 156, 213 }, lamp_run[3] = { 130, 159, 252 }, lamp_brake[3] = { 159, 252, 116 }, lamp_mark[3] = { 1, 2, 3 };
/* The lamps of near cars are lit in the pictures themselves (render.c car_lamps_set, v3.16). From far away a lamp is a
   dot: here, where the picture has it. Seen through the camera the car's picture was taken with (tools/car_camera.py: the
   picture is what shows on the upright plane through the car's middle), something dz nearer or farther than that moves
   towards eye height by dz / its distance. */
#define EYE M(2.25)
#include "car_dots.h"
extern u16 car_shown[];
static const u8 by_far[4] = { 178, 124, 79, 39 };    /* 2^14 / the camera's distance at each level, 1/16 m */
SHARED __attribute__((noinline)) void car_lights(int i, int dd, int view, int lights)
{
    /* by the picture that is shown: a car keeps its far one for a frame or two while the nearer one is unpacked (render.c car_view) */
    const int f = i != pl.in_car ? car_shown[i] : elev_level(dd) < 3 ? 0 : car_frame(cars[i].model, 3, ((cars[i].head >> 8) - view) & 4095);
    const int at = (f & 0x3FFF) - cars[i].model - 83, set = car_set_of(cars[i].model);
    if (at < 0 || at > 16 || set < 0) return;
    const s8 *d = car_dots[set][at];
    const int braking = (cars[i].brk & ~CAR_AWAKE) != 0;
    for (int k = lights || braking ? 0 : 4; k < (lights ? 4 : 2); k++) {
        if (d[2*k] == -128) continue;
        const int r = (f & 0x8000) ? -d[2*k] : d[2*k];           /* so far right of the car's middle, and just in front of its picture */
        push_h((cars[i].x >> 8) + ((r * cm->s - 4 * cm->c) >> 14), (cars[i].y >> 8) - ((r * cm->c + 4 * cm->s) >> 14),
               SPR_LIGHT + (k > 1 ? 0 : braking ? 3 : 1), d[2*k + 1]);
    }
}
SHARED __attribute__((noinline)) void car_beacon(int i, int dd)
{
    const int x = cars[i].x >> 8, y = cars[i].y >> 8;
    /* v2.27: a light bar: red on the left of the roof, then blue on the right (each at the car's own depth, as the lamps above) */
    int set = car_set_of(cars[i].model), blue = (frame_no >> 2) & 1, side = blue ? M(0.35) : -M(0.35);
    int ch = icos(cars[i].head >> 8), sh = isin(cars[i].head >> 8);
    int ox = (sh * side - ch * M(0.3)) >> 14, oy = (-ch * side - sh * M(0.3)) >> 14;     /* right of (c, s) is (s, -c); the painted bar is 0.3 m behind the middle */
    const int dz = (ox * cm->c + oy * cm->s) >> 14, out = dz + 8, h = car_lamps[set < 0 ? 0 : set][4] - 3;
    push_h(x + ox - ((out * cm->c) >> 14), y + oy - ((out * cm->s) >> 14), SPR_LIGHT + 4 + blue, h + ((dz * (EYE - h) * by_far[elev_level(dd)]) >> 14));
}
/* someone who is not on their feet: tumbling through the air, lying in their blood, or reeling from a hit */
SHARED __attribute__((noinline)) void scene_fallen(int i, int dd, int view)
{
    const Ped *p = &peds[i];
    const int x = p->x >> 8, y = p->y >> 8, rel = ((p->head >> 8) - view) & 4095, dir = ((rel + 256) >> 9) & 7;
    const int base = p->model + (dd > M(13) ? PED_BLOCK : 0);
    if (p->rag) {
        /* Once the roll has settled, keep the same pose through the slide. */
        if (!p->rh && !p->rvz && (p->rang == 1024 || p->rang == 3072)) {
            push(x, y, base + PED_DOWN + ((dir + (p->rang == 3072 ? 4 : 0)) & 7));
            return;
        }
        int c = icos((p->rang + 256) & 3584); if (c < 0) c = -c;
        int hc = (p->rh >> 8) + M(0.12) + ((c * M(0.83)) >> 14);              /* pelvis height */
        push_h(x, y, ped_tumble_frame(base, rel, p->rang), hc - M(1.0));
    } else if (p->down) {
        int el = dd < M(10) ? 0 : dd < M(25) ? 1 : 2;
        int hx = (icos(p->head >> 8) * M(0.55)) >> 14, hy = (isin(p->head >> 8) * M(0.55)) >> 14;
        push_decal(x + hx, y + hy, BLOOD_POOL + el * 4 + p->pool);
        push(x, y, base + PED_DOWN + dir);
    } else push_h(x, y, ped_tumble_frame(base, rel, p->rang) | (i == lock_i && !pl.weapon ? SPR_OUTLINE : 0), -M(0.29));
}
#define FLIP_SCENE
#include "flip.inc"
/* The cars and people in view, for game_build_scene. Cars that smoke are listed in smoking[]: they come later, over everything else. */
EWRAM_BSS SHARED u8 smoking[MAX_CARS];
#ifdef SCENE_ASM
int scene_cars(int chase, int a, int lights);
void scene_peds(void);
#else
static int scene_cars(int chase, int a, int lights)
{
    _Static_assert(MAX_CARS <= 64, "car_shown");
    int nsmoking = 0;
    view_lim = M(110);
    for (int i = 0; i < MAX_CARS; i++) {
        const Car *c = &cars[i];
        const int x = c->x >> 8, y = c->y >> 8;
        int view, dd;
        if (!c->active || (dd = view_dist(x, y, &view)) < 0) continue;
        if (dd <= M(50) && (c->dmg >= CAR_SMOKE || (IS_WRECK(c) && c->burn > 0))) smoking[nsmoking++] = i;
        if (c->lean == TIPPED) { tip_scene(i, dd); continue; }
        const int mine = i == pl.in_car, subject = chase && mine;
        if (subject) { view = a; dd = cam_dist; }                         /* the camera follows it */
        int cf = car_frame(c->model, elev_level(dd), ((c->head >> 8) - view) & 4095);
        const int on = c->ai != AI_NONE || mine ? (lights ? SPR_LIT : 0) | (c->brk & ~CAR_AWAKE ? SPR_BRAKE : 0) : 0;
        if (!(mine && ((unsigned)(cf & 0x7fff) - 33 < 3 || c == dent_at))) cf = car_view(i, cf, (c->mods & 255) | on);      /* yours: ready-made (render.c chase_pose), or bent (dent_view_now) */
        if (i == crim_car && (frame_no & 8)) cf |= SPR_OUTLINE;           /* carjacker */
        next_mods = (c->mods & 255) | on | (c == dent_at ? SPR_DENT : 0) | c->lean << 8;
        if (subject) push_subject(cf, 0); else push(x, y, cf);
        next_mods = 0;
        if (dd >= M(90)) continue;
        if (on) car_lights(i, dd, view, lights);
        if (c->police && (wanted > 0 || i == crim_police)) car_beacon(i, dd);
    }
    return nsmoking;
}
static void scene_peds(void)
{
    view_lim = M(50);
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *p = &peds[i];
        int view, dd;
        if (!p->active || (dd = view_dist(p->x >> 8, p->y >> 8, &view)) < 0) continue;
        if (p->rag || p->down || p->stun > 0) { scene_fallen(i, dd, view); continue; }
        int f = ped_frame(p->model + (dd > M(13) && (p->model < PED_BOHDAN || p->model > PED_MARTA) ? PED_BLOCK : 0),       /* those three: see scene.s */
                          ((p->head >> 8) - view) & 4095, p->state != S_IDLE && !p->aim,
                          p->run, p->aim, p->phase, (int)(frame_time >> 13) + i);
        if ((i == lock_i && !pl.weapon) || (p->crim && i == crim_ped && (frame_no & 8))) f |= SPR_OUTLINE;   /* the one you would punch (guns have the crosshair); a street criminal at work: flashing */
        push(p->x >> 8, p->y >> 8, f);
    }
}
#endif

/* The crosshair (hud.c draws it): still in the middle for free aim, red on somebody; on whoever or whatever your shots go for otherwise. */
static __attribute__((noinline)) void crosshair(const Camera *cam)
{
    /* it flies to a target from where it is (at first the middle of the screen), closes round it, and opens with every shot */
    EWRAM_BSS static int cx, cy, gap, shots, shown;
    const int was = shown;
    shown = g_hud.cross = 0;
    if (!was) { cx = 120 * 16; cy = 75 * 16; gap = 14; }
    if (shots != st.shots) { shots = st.shots; if (gap < 8) gap = 8; } else if (gap > 3) gap -= gap > 8 ? 2 : 1;
    if (gstate != GS_PLAY || pl.in_car >= 0 || pl.dead_t > 0) return;
    if (free_aim) { g_hud.cross = free_ped >= 0 || free_car >= 0 ? 2 : 1; g_hud.cross_x = 120; g_hud.cross_y = 75; g_hud.cross_gap = gap; cx = 120 * 16; cy = 75 * 16; shown = 1; return; }
    if (!pl.weapon) return;
    int x, y, h;
    if (lock_i >= 0) { x = peds[lock_i].x >> 8; y = peds[lock_i].y >> 8; h = M(1.1); }
    else if (shot_car >= 0 && pl.aim_t > 0 && cars[shot_car].active) { x = cars[shot_car].x >> 8; y = cars[shot_car].y >> 8; h = M(0.75); }
    else return;
    h += ground_h(x, y); x -= cam->x; y -= cam->y;
    const int z = (x * cam->c + y * cam->s) >> 14, r = (x * cam->s - y * cam->c) >> 14;
    if (z < M(1) || iabs(r) > z) return;
    /* on foot the picture is shown 256/228 larger, from 13.1 pixels in and 17.5 down (gba_main.c FOOT_STEP) */
    x = ((120 + r * (2 * FX) / z) * 256 - 3360) / 228; y = ((HORIZON + (cam->h - h) * FY / z) * 256 - 4480) / 228;
    if (x < 8 || x > 231 || y < 8 || y > 151) return;
    cx += (x * 16 - cx) * 3 / 8; cy += (y * 16 - cy) * 3 / 8;
    g_hud.cross = 2; g_hud.cross_x = (cx + 8) >> 4; g_hud.cross_y = (cy + 8) >> 4; g_hud.cross_gap = gap; shown = 1;
}
/* The flash at the end of the barrel (v3.16.1). People are pictures taken from 16 directions, from a fixed height, so the barrel is
   looked up in the picture shown: barrel[] has its end on the 3D figure (1/256 m: ahead, to the right, up), turned the way the picture is. */
static __attribute__((noinline)) void flash_at_gun(const Camera *cam, const Flash *f, int chase, int chase_view)
{
    static const s16 barrel[7][3] = { { 0 }, { 165, 44, 369 }, { 166, 51, 351 }, { 256, 54, 345 }, { 266, 52, 358 }, { 177, 45, 398 }, { 174, 21, 361 } };      /* 1..4 as mh_aim.py prints them, 6 = a cop's pistol */
    const int mine = f->who == 1; chase &= mine;
    const Ped *p = mine ? 0 : &peds[f->who - 2];
    const int x = mine ? plx() : p->x >> 8, y = mine ? ply() : p->y >> 8;
    int view, dd = view_dist(x, y, &view);
    if (dd < 0 || (mine ? pl.in_car >= 0 || pl.dead_t > 0 : !p->active || p->down || p->stun > 0)) return;
    if (chase) view = chase_view;
    const int d = ((((mine ? pl.head : p->head) >> 8) - view + 128) >> 8) & 15,
        turn = mine && !d && f->gun < 5 ? 4096 - 57 : d << 8, c = icos(turn), s = isin(turn);      /* 57: mh_aim.py YAW0 */
    const s16 *b = barrel[mine ? f->gun : 6];
    const int side = d > 8 ? -b[1] : b[1];                         /* the other side is the same picture mirrored */
    const int right = (side * c - b[0] * s) >> 14, away = (b[0] * c + side * s) >> 14;
    const int es = mine ? 5871 : dd > M(13) ? 1713 : 4240, ec = mine ? 15296 : dd > M(13) ? 16294 : 15826;      /* the height it was taken from: 21, 15 or 6 degrees */
    const int low = mine && (f->gun == 3 || f->gun == 4) ? d == 0 ? 49 : d == 1 || d == 15 ? 23 : 0 : 0;      /* from behind the long guns point lower (mh_aim.py LOW) */
    const int up = ((b[2] - low) * ec + away * es) >> 14, near = away > 0 ? 2 : -2;
    int k = PED_MARTA + PED_BLOCK + PED_IDLE + 2 * PED_CYCLE, n = f->t > 12 ? 0 : 1;      /* in the numbers of her distant aiming pictures (blood.py): she never holds a gun */
    if (mine && f->gun >= 3) n += 4;
    if (iabs(s) > 8192) n += 2 ;
    k += n * PED_DIR_FRAMES;
    if (n & 2 ? s > 0 : st.shots & 1) k |= 0x8000;
    const int z = chase ? cam->focus_z + near : near, across = ((right + 8) >> 4) - (chase ? aim_sh : 0);
    push_h((chase ? cam->x : x) + ((cam->c * z + cam->s * across) >> 14), (chase ? cam->y : y) + ((cam->s * z - cam->c * across) >> 14), k, ((up + 8) >> 4) + (mine ? foot_lift : 0));
}
void game_build_scene(Camera *cam, Sprite *out, int *nout)
{
    int tx, ty, camh, want;
    const int really_in = pl.in_car;
    if (getin.on && door_on > 0) pl.in_car = getin.car;       /* seen like your own car already; put right at the end */
    if (pl.in_car >= 0) {
        tx = cars[pl.in_car].x >> 8; ty = cars[pl.in_car].y >> 8;
        int v = cars[pl.in_car].speed / 4096; if (v < 0) v = 0; if (v > 70) v = 70;
        /* Low chase, elevated pursuit and wide overview. Keep Close in the cached grid. */
        static const int distance[VIEW_COUNT] = { M(7.5), M(8.375), M(9.5) };   /* v2.3: Medium and Far closer */
        static const int height[VIEW_COUNT] = { M(2.25), M(2.5), M(2.8125) };
        want = distance[drive_view] + v * M(2.25) / 70;
        camh = height[drive_view];
        {   /* tall or long vehicles (vans, trucks, ambulances): a higher, further camera sees over the roof */
            int set = car_set_of(cars[pl.in_car].model), hl, hw;
            int ex = car_lamps[set < 0 ? 0 : set][4] - M(1.5);
            dims_of(cars[pl.in_car].model, &hl, &hw); (void)hw;
            if (ex > 0) { camh += ex * 5 / 4; want += ex * 3 / 2; }
            if (2 * hl > M(4.8)) want += (2 * hl - M(4.8)) / 2;
        }
    } else {
        tx = plx(); ty = ply();
        /* Zoom along the same sight line (v2.3: Medium and Far closer). */
        static const int distance[VIEW_COUNT] = { M(5), M(5.625), M(6.25) };
        want = distance[foot_view];
        camh = want * 2 / 5;
        {   /* into free aim and out of it: one glide of a quarter of a second, the same at any frame rate, for the way in, the height
               and the step to the side together (v3.16, owner: smooth, but too quick to be in the way) */
            EWRAM_BSS static u32 last; u32 el = frame_time - last; last = frame_time; if (el > TICKS / 10) el = TICKS / 10;
            const int step = (int)el * 1024 / TICKS;
            aim_in = toward(aim_in, free_aim ? 256 : 0, step);
            aim_side = toward(aim_side, free_aim || (shot_car >= 0 && pl.aim_t > 0) ? 256 : 0, step);
            aim_z = soft_step(aim_in);
        }
        want -= (want - M(3.4)) * aim_z >> 8; camh -= (camh - M(1.5)) * aim_z >> 8;
    }
    {   /* to a car's door and back (getin.inc): one glide, for the way, the distance and the height together */
        EWRAM_BSS static u32 last; u32 el = frame_time - last; last = frame_time; if (el > TICKS / 10) el = TICKS / 10;
        getin.cam = toward(getin.cam, getin.on ? 256 : 0, (int)el * 768 / TICKS);
        if (getin.cam) {
            const Car *q = &cars[getin.car]; const int k = soft_step(getin.cam); int far, high;
            if (!q->active || dist_approx((q->x >> 8) - tx, (q->y >> 8) - ty) > M(9)) getin.cam = 0;
            else { door_lens(q, &far, &high); tx += ((q->x >> 8) - tx) * k >> 8; ty += ((q->y >> 8) - ty) * k >> 8; want += (far - want) * k >> 8; camh += (high - camh) * k >> 8; }
        }
        foot_zoom = pl.in_car >= 0 ? 0 : (256 - soft_step(getin.cam)) * 28 >> 8;
    }
    int a = cam_ang >> 8;
    int c = icos(a), s = isin(a);
    int d = want;
    const int gt = ground_h(tx, ty);
    int glim = gt + camh - M(0.7);       /* a bank behind pulls the camera in too */
    const int bank = boom_bank(tx, ty, tx - ((c * want) >> 14), ty - ((s * want) >> 14), glim);
#ifdef NEWMAP
    {
        /* Half-metre samples starting one metre behind the target. */
        int n = (want - M(1)) / M(0.5) + 1;
        if (n > 36) n = 36;
        int fb = world_first_blocked(tx, ty, c, s, n, M(0.6));
        if (bank) for (int k = 0; k < fb; k++) {
            int t = M(1) + k * M(0.5);
            if (ground_h(tx - ((c * t) >> 14), ty - ((s * t) >> 14)) > glim) { fb = k; break; }
        }
        if (fb < n) d = M(1) + fb * M(0.5) - M(0.5);
        int keep = pl.in_car >= 0 ? want - M(2) : want - M(1.5);
        if (d < keep && !bank && cam_can_back(tx, ty, c, s, keep)) d = keep;
    }
#else
    for (int t = M(1); t <= want; t += M(0.5)) {
        int px = tx - ((c * t) >> 14), py = ty - ((s * t) >> 14);
        if (world_point_blocked(px, py, M(0.6)) || (bank && ground_h(px, py) > glim)) { d = t - M(0.5); break; }
    }
#endif
    if (d < M(1.5)) d = M(1.5);
    /* out of free aim the camera goes back along with the glide, not after it */
    if (pl.in_car < 0) { if (want > aim_want && aim_want && aim_in) cam_dist += want - aim_want; aim_want = want; } else aim_want = 0;
    /* Retract immediately at walls, ease back out after passing the corner. */
    if (d < cam_dist) cam_dist = d;
    else cam_dist += (d - cam_dist + 5) / 6;
    /* A wall can collapse the boom before the camera has room to rise.
       Keep the feet inside the rendered page as the boom extends again. */
    if (pl.in_car < 0 && cam_dist < want) {
        int limit = cam_dist * 2 / 5;
        if (limit < M(1.25)) limit = M(1.25);
        limit += M(0.25) * aim_z >> 8;
        if (camh > limit) camh = limit;
    }
    cam->x = tx - ((c * cam_dist) >> 14);
    cam->y = ty - ((s * cam_dist) >> 14);
    {   /* free aim: over the right shoulder, so that you do not stand in front of the crosshair */
        int sh = pl.in_car >= 0 ? 0 : M(0.8) * soft_step(aim_side) >> 8;      /* (or the car you shoot at) */
        if (sh && (world_point_blocked(cam->x + ((s * sh) >> 14), cam->y - ((c * sh) >> 14), M(0.3)))) sh = 0;
        aim_sh = pl.in_car >= 0 ? 0 : toward(aim_sh, sh, 3);
        cam->x += (s * aim_sh) >> 14; cam->y -= (c * aim_sh) >> 14;
    }
    {   /* ride over the terrain: stay above the ground at both the target and the camera */
        int gc = ground_h(cam->x, cam->y);
        int g = gt;
        if (gc + M(1.2) > g + camh) g = gc + M(1.2) - camh;        /* never dip under a bank */
        if (!cam_gh_init || iabs(g - cam_gh) > M(8)) { cam_gh = g; cam_gh_init = 1; }
        cam_gh += (g - cam_gh) / 2;
        cam->h = cam_gh + camh; cam->gh = gc;
        cam_rel_h = cam->h - gt;
    }
    cam->c = c; cam->s = s;
    if (shake_t > 0 && gstate == GS_PLAY) {   /* v2.18: a hard crash jolts the camera for 0.3 s */
        static const s8 jx[8] = { 7, -8, 5, -6, 8, -4, 6, -7 }, jy[8] = { -5, 6, -7, 4, -6, 7, -3, 5 };
        int amp = shake_amp * shake_t / (TICKS * 3 / 10), k = frame_no & 7;
        int ox = amp * jx[k] / 8, oz = amp * jy[k] / 16;
        cam->x += (s * ox) >> 14; cam->y -= (c * ox) >> 14;   /* sideways (right of heading is (s, -c)) */
        cam->h += oz;
    }
    if (gstate == GS_DIALOG && cut_on && peds[PED_ACTOR].active) {
        /* cutscene: an establishing two-shot, then over-the-shoulder cuts to whoever is talking */
        const Ped *ap = &peds[PED_ACTOR];
        int ax = ap->x >> 8, ay = ap->y >> 8, ex = plx(), ey = ply();
        int a2 = iatan2(ay - ey, ax - ex);                       /* Niko -> speaker */
        const char *who = dlg[dlg_i].who;
        int shot = (dlg_i == 0 || !who || !who[0]) ? 0 : is_hero(who) ? 2 : 1;
        int cx = 0, cy = 0, ok = 0;
        /* v2.26: a slow pan while the line is spoken (3.5 degrees over 5 s) keeps the shot alive; the angle
           has much finer steps than the camera's position, so it glides */
        int pan = g_hud.dlg_all ? 0 : 20 - 40 * (dlg_t > 5 * TICKS ? 5 * TICKS : dlg_t) / (5 * TICKS);
        if (shot) {
            int fx = shot == 1 ? ex : ax, fy = shot == 1 ? ey : ay;     /* listener: the camera stands behind them */
            int tx2 = shot == 1 ? ax : ex, ty2 = shot == 1 ? ay : ey;   /* speaker */
            int dir = shot == 1 ? a2 : (a2 + 2048) & 4095;
            int back = M(2.8);
            int side = (dir + 1024) & 4095;
            cx = fx - ((icos(dir) * back) >> 14) + ((icos(side) * M(1.6)) >> 14);
            cy = fy - ((isin(dir) * back) >> 14) + ((isin(side) * M(1.6)) >> 14);
            if (shot == 1 && pl.in_car >= 0) {                       /* Niko's car would block the view: swing round it */
                for (int k = 0; k < 2; k++) {
                    int look = (a2 + (k ? -480 : 480)) & 4095;
                    cx = ax - ((icos(look) * M(5.0)) >> 14); cy = ay - ((isin(look) * M(5.0)) >> 14);
                    if (!world_point_blocked(cx, cy, M(0.4))) break;
                }
            }
            ok = !world_point_blocked(cx, cy, M(0.4));
            if (ok) { int la = iatan2(ty2 - cy, tx2 - cx) + pan; cam->c = icos(la); cam->s = isin(la); }
        }
        if (!ok) {                                               /* two-shot from the side, slowly pushing in */
            int mx = (ax + ex) >> 1, my = (ay + ey) >> 1;
            int push_in = cut_t / (TICKS / 12); if (push_in > M(1.0)) push_in = M(1.0);
            int d2 = M(5.8) - push_in;
            for (int k = 0; k < 2; k++) {
                int look = (a2 + (k ? -1024 : 1024)) & 4095;
                cx = mx - ((icos(look) * d2) >> 14); cy = my - ((isin(look) * d2) >> 14);
                cam->c = icos(look + pan); cam->s = isin(look + pan);     /* at the two of them (it looked along the street) */
                if (!world_point_blocked(cx, cy, M(0.4))) break;
            }
        }
        cam->x = cx; cam->y = cy;
        cam->gh = ground_h(cx, cy); cam->h = cam->gh + M(0.85); cam_rel_h = M(0.85);   /* low, so both stand above the subtitles */
    }
    if (gstate == GS_TITLE) {
        int a = (title_t >> 7) & 4095;
#ifdef NEWMAP
        /* Glide along the harbour without crossing buildings or the shore. */
        int angle = 170 + (isin(a) >> 6);
        cam->c = icos(angle); cam->s = isin(angle);
        cam->x = M(730) + ((icos(a) * M(18)) >> 14);
        cam->y = M(1460) + ((isin(a) * M(75)) >> 14);
        cam->gh = ground_h(cam->x, cam->y); cam->h = cam->gh + M(5); cam_rel_h = M(5);
#else
        int cx = 4 * 1024 + M(6), cy = 4 * 1024 + M(6);
        cam->c = icos(a + 2048 + 300); cam->s = isin(a + 2048 + 300);
        cam->x = cx + ((icos(a) * M(70)) >> 14); cam->y = cy + ((isin(a) * M(70)) >> 14);
        cam->gh = ground_h(cam->x, cam->y); cam->h = cam->gh + M(14); cam_rel_h = M(14);
#endif
    }

    if (credits_t) {                                             /* gliding along the street over the traffic */
        int t = (credits_t - cr.shot * (((NCREDITS * 11 + 170) / ROLL + 1) * TICKS / SHOTS)) / 256, ca = (cr.ca + 100 - t / 6) & 4095, go = t * M(1.5) / 64;
        cam->c = icos(ca); cam->s = isin(ca);
        cam->x = cr.cx + ((icos(cr.ca) * go) >> 14); cam->y = cr.cy + ((isin(cr.ca) * go) >> 14);
        cam->gh = ground_h(cam->x, cam->y); cam->h = cam->gh + M(4.5); cam_rel_h = M(4.5);
    }

    cm = cam;
    vw.x = cam->x; vw.y = cam->y; vw.c = cam->c; vw.s = cam->s; vw.ok = 1;
    /* Project the subject directly on the camera axis. Reconstructing it
       from integral world coordinates makes it wobble as the boom turns. */
    int chase = gstate != GS_TITLE && !credits_t && !(gstate == GS_DIALOG && cut_on);
    cam->focus = -1; cam->focus_n = 0;
    cam->focus_z = chase ? cam_dist : 0;
#ifdef SCENE_ASM
    skey_[0] = skey_[1] = 0;                                 /* two zeros end the list */
    scn = (struct Scene){ cam->x, cam->y, cam->c, cam->s, skey_ + 1, out, 0, 0, cam->focus_z, -1 };
#else
    sp = out; nsp = 0; next_mods = 0;
#endif
    int view;
    crosshair(cam);
    SCENE_LIMIT(0x7fffffff);
    if (pl.in_car < 0 && !credits_t && view_dist(plx(), ply(), &view) >= 0) {
        if (chase) view = a;
        const int rel = ((pl.head >> 8) - view) & 4095, dir = ((rel + 256) >> 9) & 7;
        int f, lift = 0, legs = -1;
        if (pl.dead_t > 0 && pl.dead_kind == 0) legs = -1;
        else if (stepping()) {                                /* legs and upper body (v3.17): mh_legs.py pictures() has the order */
            static const s8 down[6] = { -1, -1, -1, -1, 0, 0 };       /* his hips, mh_legs.py LIFT */
            int cyc = ((pl.phase & 511) * 12) >> 9, d = ((rel + 128) >> 8) & 15, flip = 0;
            const int way = leg_way(), sway = cyc >> 1, w = pl.aim_t > 0 || free_aim ? pl.weapon : 0;
            lift = foot_lift + down[cyc % 6];
            if (way == 1) {                                   /* to the left from all sides; to the right is that mirrored */
                int k = d; if (foot_s < 0) { k = -d & 15; flip = 0x8000; }
                legs = leg_picture(108 + k * 12 + cyc) | flip;
            } else {
                int k = ((rel + (way == 2 ? iatan2(-foot_s, -foot_v) : iatan2(foot_s, foot_v)) + 128) >> 8) & 15;
                if (k > 8) { k = 16 - k; flip = 0x8000; cyc = (cyc + 6) % 12; }
                legs = leg_picture(k * 12 + cyc) | flip;
            }
            flip = 0; if (d > 8) { d = 16 - d; flip = 0x8000; }
            f = leg_picture(punch_t > 0 ? 300 + (punch_n & 1 ? 0 : 9) + d : 318 + (w * 9 + d) * 6 + (flip ? (sway + 3) % 6 : sway)) | flip;
        }
        if (legs >= 0) ;
        else if (pl.dead_t > 0 && pl.dead_kind == 0) f = PED_PLAYER + PED_DOWN + dir;
        else if (punch_t > 0)                                 /* a jab, left and right in turn: in the numbers of distant aiming pictures nobody uses (near_sprites.py run) */
            f = ped_frame(((punch_n & 1) ? PED_BOHDAN : PED_DEE) + PED_BLOCK, rel, 0, 0, 1, 0, 0);
        else if (pl.aim_t > 0 && pl.weapon >= 2) {     /* two-handed stance for the SMG, shotgun, rifle, rocket launcher */
            int d = ((rel + 128) >> 8) & 15, flip = 0;
            if (d > 8) { d = 16 - d; flip = 0x8000; }
            f = (PED_PLAYER + PED_STANCE + d * PED_NSTANCE + pl.weapon - 2) | flip;
        }
        else {                                         /* the faster he runs the further he leans: two more sets, in the numbers of Roman's and Dee's distant running */
            const int armed = pl.aim_t > 0 && pl.weapon, fast = pl.running && !armed ? foot_v > Q8(M(5.3)) ? 2 : foot_v > Q8(M(4.4)) : 0;
            f = ped_frame(fast == 2 ? PED_DEE + PED_BLOCK : fast ? PED_BOHDAN + PED_BLOCK : PED_PLAYER, rel, pl.moving, pl.running, armed, pl.phase, (int)(frame_time >> 13)); lift = foot_lift;
        }
        SCENE_MODS(life.outfit << 8);                         /* what he wears (render.c wear_pixels) */
        const int mid = chase && !getin.cam;                  /* on the way to a car's door he is not in the middle */
        if (mid) { push_subject(f, lift); AIM_SIDE(out); } else push_h(plx(), ply(), f, lift);
        if (legs >= 0) { if (mid) { push_subject(legs, foot_lift); AIM_SIDE(out); } else push_h(plx(), ply(), legs, foot_lift); }      /* behind the upper body: of two at the same depth the later one is drawn first */
        SCENE_MODS(0);
    }
    const int lights = tod_daylight(game_tod()) < 200;
    nglow = 0; glow_night = lights ? 200 - tod_daylight(game_tod()) : 0;
    car_frame_begin();
    if (getin.on && door_on > 0 && chase) push_subject(SPR_OUTLINE | PED_PLAYER | (getin.side ? 0x8000 : 0), 0);      /* the open door and who is at it: render.c blit_outline */
#ifdef DEBUG_DENT                                          /* test builds: whatever you drive is battered, always */
    if (pl.in_car >= 0 && car_set_of(cars[pl.in_car].model) >= 0 && dent_car != pl.in_car + 1) { Car *c = &cars[pl.in_car]; if (c->dmg < 600) c->dmg = 600; car_dents_again(c, 0x79ff); c->dmg = 1; }
#endif
    dents_turn();
    if (dent_look) {                                           /* repaired, gone or another car by now? */
        const Car *c = &cars[dent_car - 1];
        if (!dent_car || !c->active || !c->dmg || car_set_of(c->model) != dent_set) { dent_clear(); dent_car = 0; }
    }
    dent_at = dent_look ? &cars[dent_car - 1] : 0;
    Sprite *const first = SCENE_END;
    rock_scene(cam, chase, a);
    tip_chase = chase;
    const int nsmoking = scene_cars(chase, a, lights);
    if (dent_at) for (Sprite *s = first; s < SCENE_END; s++) if (s->mods & SPR_DENT) { if (dist_approx((dent_at->x >> 8) - plx(), (dent_at->y >> 8) - ply()) > M(32)) s->mods &= (u16)~SPR_DENT; else s->frame = (u16)dent_view_now(s->frame, &s->mods); break; }
    scene_peds();
    SCENE_LIMIT(M(40));
    for (int i = 0; i < MAX_CATS; i++) {                        /* cats: 8 directions x (sit, walk 0..3) */
        const StreetCat *c = &street_cats[i];
        if (!c->active) continue;
        if (view_dist(c->x, c->y, &view) < 0) continue;
        int dir = ((((c->head - view) & 4095) + 256) >> 9) & 7;
        static const u16 coat_base[3] = { CAT_TABBY, CAT_BLACK, CAT_GREY };
        int f = c->state == CAT_SIT ? 0 : 1 + ((c->phase / Q8(M(0.09))) & 3);
        push(c->x, c->y, coat_base[c->coat] + dir * 5 + f);
    }
    SCENE_LIMIT(M(50));
    for (int i = 0; i < MAX_ROCKETS; i++) {
        const Rocket *r = &rockets[i];
        if (!r->active) continue;
        int x = r->x >> 8, y = r->y >> 8;
        push_h(x, y, FX_ROCKET, r->h);
        push_h(x - (r->vx >> 13), y - (r->vy >> 13), FX_SMOKE, r->h - M(0.3));   /* smoke trail, ~1.3 m behind */
    }
#ifdef NEWMAP
    if (furn_hits) for (int i = 0; i < NFURNHIT; i++) {      /* furniture knocked over, turning as it flies */
        const FurnHit *h = &furn_hit[i];
        if (!h->t || h->t >= FURN_LIFE || (h->t > FURN_LIFE - TICKS / 2 && (frame_no & 2))) continue;
        int x = h->x >> 8, y = h->y >> 8;
        if (view_dist(x, y, 0) >= 0) push_h(x, y, furn_frame(nm_furn[h->id].pad, h->n * 700 + (h->h ? h->t >> 2 : 0)), h->h >> 8);
    }
#endif
    for (int i = 0; i < drop_limit; i++)
        if (drops[i].life > 0) push_h(drops[i].x >> 8, drops[i].y >> 8, drops[i].life == 1 ? BLOOD_DROP : drops[i].life >= BURST_SMALL ? BLOOD_BURST : BLOOD_BURST + (drops[i].life - 2) * 3 / BURST_LIFE, drops[i].h >> 8);
    SCENE_LIMIT(M(45));
    for (int i = 0; i < MAX_STAINS; i++) if (stains[i].kind) {
        const int x = stains[i].x, y = stains[i].y, dd = view_dist(x, y, 0), k = stains[i].kind & 3;
        if (dd < 0) continue;
        const int el = dd < M(10) ? 0 : dd < M(25) ? 1 : 2;
        push_decal(x, y, (k == 3 ? BLOOD_SPLAT + el : BLOOD_POOL + el * 4 + k - 1) | (stains[i].kind & 128) << 8);
    }
    SCENE_LIMIT(M(50));
    for (int i = 0; i < MAX_FLASH; i++)
        if (flashes[i].t > 0) {
            if (flashes[i].who) flash_at_gun(cam, &flashes[i], chase, a);
            else push_h(flashes[i].x, flashes[i].y, FX_FLASH, flashes[i].h);
        }
    /* mission markers and checkpoints */
    if (mk_col >= 0 && pl.dead_t <= 0 && !cut_on && view_dist(mk_x, mk_y, 0) >= 0) push(mk_x, mk_y, FX_BEAM + mk_col);
    if (!cut_on) scene_doors();
    for (int slot = 0; slot < nsmoking; slot++) {
        int i = smoking[slot];
        Car *c = &cars[i];
        int cx = c->x >> 8, cy = c->y >> 8;
        int a = c->head >> 8, hl, hw; dims_of(c->model, &hl, &hw);
        int fx = cx + ((icos(a) * (hl * 2 / 3)) >> 14), fy = cy + ((isin(a) * (hl * 2 / 3)) >> 14);   /* engine bay */
        if (IS_WRECK(c)) fx = cx, fy = cy;
        int ph = (int)(frame_no + i * 3);
        if (c->dmg >= CAR_FIRE || IS_WRECK(c)) {
            /* flames sit on the camera side of the body so they draw in front of it */
            int tx = cm->x - cx, ty = cm->y - cy, l = dist_approx(tx, ty);
            int ex = cx, ey = cy;
            if (l > 0) { ex += tx * (hw + M(0.3)) / l; ey += ty * (hw + M(0.3)) / l; }
            if (!IS_WRECK(c) || c->burn > 12 * TICKS) {
                push_h(ex, ey, FX_FIRE + (ph & 3), M(0.6));
                /* a second flame toward the engine bay (v2.11: one small flame looked dim on a burning car) */
                int ox = (icos(a) * (hl / 2)) >> 14, oy = (isin(a) * (hl / 2)) >> 14;
                push_h(ex + ox, ey + oy, FX_FIRE + ((ph + 2) & 3), M(0.4));
                if (glow_night) add_glow(cx, cy, M(5.5) + ((ph & 3) << 3), 1 + glow_night * (4 + (ph & 1)) / 200);   /* flickers */
            }
            push_h(fx, fy, FX_SMOKE + 2 + ((ph >> 2) & 1), M(2.2) + ((ph & 7) << 2));
        } else push_h(fx, fy, FX_SMOKE + ((ph >> 1) & 3), M(1.0) + ((ph & 7) << 3));
    }
    for (int i = 0; i < NPUFF; i++) {                  /* tyre smoke: grows, rises a little, thins */
        if (puff[i].t <= 0 || view_dist(puff[i].x, puff[i].y, 0) < 0) continue;
        int k = puff[i].t * 4 / PUFF_LIFE;
        push_h(puff[i].x, puff[i].y, FX_TSMOKE + k, puff[i].h + puff[i].t * M(0.35) / PUFF_LIFE);
    }
    for (int i = 0; i < MAX_BOOMS; i++) {
        if (booms[i].t <= 0 || booms[i].t >= BOOM_LEN) continue;
        if (view_dist(booms[i].x, booms[i].y, 0) < 0) continue;
        push_h(booms[i].x, booms[i].y, FX_EXPL + booms[i].t * 6 / BOOM_LEN, M(0.5) + booms[i].t * M(2) / BOOM_LEN);
        if (glow_night) add_glow(booms[i].x, booms[i].y, M(14) - booms[i].t * M(6) / BOOM_LEN, 2 + glow_night * 9 / 200 * (BOOM_LEN - booms[i].t) / BOOM_LEN);
    }
    pkix_t *pkl = nearby_pickups; int npl = pk_near(cm->x, cm->y, M(51), pkl);
    for (int q = 0; q < npl; q++) {
        int i = pkl[q];
        if (!pickups[i].avail) continue;
        int dd = view_dist(pickups[i].x, pickups[i].y, 0);
        if (dd < 0 || dd > M(50)) continue;
        int bob = (isin((int)(frame_no * 40 + i * 300)) * 3) >> 14;
        push_h(pickups[i].x, pickups[i].y, FX_PICKUP + pickups[i].type, M(0.5) + bob);
    }
    if (letter_near) {
        const NmLetter *l = &nm_letters[letter_near - 1];
        int dd = view_dist(l->x, l->y, 0);
        if (dd >= 0 && dd < M(60)) push_h(l->x, l->y, FX_LETTER, M(0.45) + ((isin((int)(frame_no * 40)) * 3) >> 14));
    }
#ifdef NEWMAP
    if (prop_moved(PROP_MOVE, PROP_TURN)) props_gather();
    scene_props(prop_n, lights);
    if (GROUND_LIGHTS && lights) for (int i = 0; i < prop_n; i++) if (prop_near.what[i] >> 24 == 1) {     /* the light under each lamp */
        const int h = prop_near.what[i] & 4095, x = prop_near.at[i] & 65535, y = prop_near.at[i] >> 16;
        add_glow(x + ((icos(h) * M(1.85)) >> 14), y + ((isin(h) * M(1.85)) >> 14), M(7), 1 + glow_night * 4 / 200);
    }
#ifdef SCENE_ASM
    cam->focus = scn.focus; *nout = scn.next - out;
#else
    *nout = nsp;
#endif
#else
    {   /* street props from the blocks around the camera */
        int cbx = cm->x >> 10, cby = cm->y >> 10;
        view_lim = M(55);
        for (int j = cby - 1; j <= cby + 1; j++)
        for (int i = cbx - 1; i <= cbx + 1; i++) {
            if ((unsigned)i >= NB || (unsigned)j >= NB) continue;
            int bi = j * NB + i;
            for (int k = 0; k < prop_count[bi]; k++) {
                const Prop *p = &props[prop_start[bi] + k];
                int dd = view_dist(p->x, p->y, p->head >= 0 ? &view : 0);
                if (dd < 0) continue;
                int f = p->frame;
                if (p->head >= 0) {
                    int rel = (p->head - view) & 4095;
                    f += (f == PROP_BENCH) ? (((rel + 512) >> 10) & 3) : (((rel + 256) >> 9) & 7);
                }
                push_h(p->x, p->y, f, p->h);
            }
        }
        view_lim = M(170);
        int rb0 = clampi(cbx - 3, 0, NB - 1), rb1 = clampi(cbx + 3, 0, NB - 1);
        for (int j = clampi(cby - 3, 0, NB - 1); j <= clampi(cby + 3, 0, NB - 1); j++)
        for (int i = roof_start[j * NB + rb0], ie = roof_start[j * NB + rb1 + 1]; i < ie; i++) {
            int dx = roofs[i].x - cm->x, dy = roofs[i].y - cm->y;
            if (iabs(dx) > M(170) || iabs(dy) > M(170)) continue;
            if (view_dist(roofs[i].x, roofs[i].y, 0) < 0) continue;
            push_h(roofs[i].x, roofs[i].y, roofs[i].frame, roofs[i].h);
        }
    }
    view_lim = M(100);
    {   /* park trees: the blocks within 120 m */
        int cbx = cm->x >> 10, cby = cm->y >> 10;
        int tb0 = clampi(cbx - 2, 0, NB - 1), tb1 = clampi(cbx + 2, 0, NB - 1);
        for (int j = clampi(cby - 2, 0, NB - 1); j <= clampi(cby + 2, 0, NB - 1); j++)
        for (int i = tree_start[j * NB + tb0], ie = tree_start[j * NB + tb1 + 1]; i < ie; i++) {
            int dd = view_dist(g_trees[i].x, g_trees[i].y, 0);
            if (dd < 0 || dd > M(120)) continue;
            push(g_trees[i].x, g_trees[i].y, TREE);
        }
    }
    view_lim = M(70);
    {   /* lamps within 70 m: only the 3x3 blocks around the camera (a block is 64 m) */
        int cbx = cm->x >> 10, cby = cm->y >> 10;
        for (int bj = cby - 1; bj <= cby + 1; bj++)
        for (int bi = cbx - 1; bi <= cbx + 1; bi++) {
            if ((unsigned)bi >= NB || (unsigned)bj >= NB) continue;
            int b = bj * NB + bi;
            for (int i = lamp_start[b], e = lamp_start[b] + lamp_count[b]; i < e; i++) {
                int ldx = lamps[i].x - cm->x, ldy = lamps[i].y - cm->y;
                if (iabs(ldx) > M(70) || iabs(ldy) > M(70)) continue;
                int dd = view_dist(lamps[i].x, lamps[i].y, &view);
                if (dd < 0) continue;
                int rel = (lamps[i].head - view) & 4095;
                push(lamps[i].x, lamps[i].y, LAMP + (((rel + 256) >> 9) & 7));
                if (lights) lamp_glow(lamps[i].x, lamps[i].y, lamps[i].head);
            }
        }
    }
    /* out of town: coastal street lights and the wooded hills */
    if (cm->x < M(150) || cm->y < M(150) || cm->x > GRID_U - M(150) || cm->y > GRID_U - M(150)) {
        for (int i = 0; i < NCOAST_LAMPS; i++) {
            int lx = coast_lamps[i][0], ly = coast_lamps[i][1];
            if (iabs(lx - cm->x) > M(70) || iabs(ly - cm->y) > M(70)) continue;
            int dd = view_dist(lx, ly, &view);
            if (dd < 0) continue;
            int rel = (coast_lamps[i][2] - view) & 4095;
            push(lx, ly, LAMP + (((rel + 256) >> 9) & 7));
        }
        view_lim = M(120);
        for (int i = 0; i < NRING_TREES; i++) {
            int x = ring_trees[i][0], y = ring_trees[i][1];
            if (iabs(x - cm->x) > M(120) || iabs(y - cm->y) > M(120)) continue;
            if (view_dist(x, y, 0) < 0) continue;
            push(x, y, TREE);
        }
    }
    *nout = nsp;
#endif
    pl.in_car = really_in;
}

#if defined(HOST) || defined(DEBUG_SHOP)
void game_debug_shop(int i)            /* stand 3 m in front of shop i's door, facing it */
{
    if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; cars[pl.in_car].brk |= CAR_AWAKE; pl.in_car = -1; }
    i %= nshops;
    pl.x = Q8(shops[i].x + shops[i].ex * 5 / 3); pl.y = Q8(shops[i].y + shops[i].ey * 5 / 3); pl.head = Q8(iatan2(-shops[i].ey, -shops[i].ex));
    cam_ang = pl.head; wanted = 0; pl.money += 5000;
#ifdef DEBUG_GUNS
    pl.owned = 31; pl.ammo[1] = 50; pl.ammo[2] = 200; pl.ammo[3] = 20; pl.ammo[4] = 40; pl.ammo[5] = 10; pl.weapon = DEBUG_GUNS;
#endif
}
#endif
#ifdef HOST
#include <stdio.h>
void game_debug(void)
{
    for (int i = 0; i < 3; i++)
        printf("car%-2d pos %5d,%5d speed %d dmg %d burn %d model %d\n", i, cars[i].x >> 8, cars[i].y >> 8, cars[i].speed / 4096, cars[i].dmg, cars[i].burn, cars[i].model);
    int act = 0; for (int i = 0; i < MAX_PEDS; i++) act += peds[i].active;
    printf("peds active %d  wanted %d  hp %d  police %d\n", act, wanted, pl.hp, active_police());
    {   int pc = 0, p60 = 0, tc = 0, t80 = 0;
        for (int i = 0; i < PED_CIV_END; i++) if (peds[i].active) { pc++; p60 += dist_approx((peds[i].x >> 8) - plx(), (peds[i].y >> 8) - ply()) < M(60); }
        for (int i = SLOT_TRAFFIC0; i < SLOT_TRAFFIC0 + NTRAFFIC; i++) if (cars[i].active && i != pl.in_car) { tc++; t80 += dist_approx((cars[i].x >> 8) - plx(), (cars[i].y >> 8) - ply()) < M(80); }
        int pk = 0, pk150 = 0, gun = 0, tv = 0; int fx = icos(cam_ang >> 8), fy = isin(cam_ang >> 8);
        for (int i = 0; i < MAX_PICKUPS; i++) if (pickups[i].avail) { pk++; gun += pickups[i].type != 2; pk150 += dist_approx(pickups[i].x - plx(), pickups[i].y - ply()) < M(150); }
        for (int i = SLOT_TRAFFIC0; i < SLOT_TRAFFIC0 + NTRAFFIC; i++) if (cars[i].active && i != pl.in_car) { int dx = (cars[i].x >> 8) - plx(), dy = (cars[i].y >> 8) - ply(), d = dist_approx(dx, dy), f = (dx * fx + dy * fy) >> 14; tv += d < M(110) && f > d * 7 / 10; }
        { extern int dbg_npc_kills; printf("NPCKILLS %d\n", dbg_npc_kills); }
        printf("DENS civ %d/%d within60 %d traffic %d/%d within80 %d inview %d pickups %d guns %d within150 %d\n", pc, PED_CIV_END, p60, tc, NTRAFFIC, t80, tv, pk, gun, pk150); }
#ifdef NEWMAP
    {   int n30 = 0, n60 = 0, blk = 0, walk = 0, idle = 0;
        for (int i = 0; i < PED_CIV_END; i++) {
            const Ped *q = &peds[i]; if (!q->active) continue;
            int x = q->x >> 8, y = q->y >> 8, d = dist_approx(x - plx(), y - ply());
            n30 += d < M(30); n60 += d < M(60); blk += world_point_blocked(x, y, 0);
            walk += q->state == S_WALK; idle += q->state == S_IDLE;
            if (getenv("PEDDBG")) { int tx, ty; ped_nav_target(q, &tx, &ty); const NmEdge *e = &nm_nedges[q->ne];
                printf("  ped%d %d,%d d=%dm st=%d ne=%d nk=%d nd=%d sr=%d tgt %d,%d edge n=%d len=%d cls=%d a=%d,%d b=%d,%d timer=%d\n", i, x, y, d / 16, q->state, q->ne, q->nk, q->nd, q->sr,
                       tx / 16, ty / 16, e->n, e->len, e->cls, nm_nnodes[e->a].x / 16, nm_nnodes[e->a].y / 16, nm_nnodes[e->b].x / 16, nm_nnodes[e->b].y / 16, q->timer); }
        }
        { int np = 0, nd = 1 << 30, ni = -1; for (int i = 0; i < MAX_PICKUPS; i++) if (pickups[i].avail) { np++; int d = dist_approx(pickups[i].x - plx(), pickups[i].y - ply()); if (d < nd) { nd = d; ni = i; } }
          printf("pickups %d, nearest %d m (type %d at %d,%d)\n", np, nd / 16, ni >= 0 ? pickups[ni].type : -1, ni >= 0 ? pickups[ni].x : 0, ni >= 0 ? pickups[ni].y : 0); }
        printf("street peds: within30m %d within60m %d blocked %d walking %d idle %d\n", n30, n60, blk, walk, idle);
    }
    {   int n = 0, road = 0, stopped = 0, blocked = 0, near = 0;
        for (int i = 0; i < ncars; i++) {
            const Car *c = &cars[i];
            if (!c->active || c->ai != AI_TRAFFIC) continue;
            int x = c->x >> 8, y = c->y >> 8; n++;
            if (nm_surface(x, y) == NM_JUNCTION) road++;
            if (c->speed == 0) stopped++;
            if (world_point_blocked(x, y, M(0.5))) blocked++;
            if (dist_approx(x - plx(), y - ply()) < M(80)) near++;
            if (getenv("TRDBG") && nm_surface(x, y) != NM_JUNCTION) printf("  off-road car %d at %d,%d surf %x e%d k%d d%d t %d,%d\n", i, x, y, nm_surface(x, y), c->ne, c->nk, c->nd, c->tx, c->ty);
        }
        printf("traffic %d on-road %d stopped %d in-building %d within80m %d\n", n, road, stopped, blocked, near);
        {   /* which side of the road traffic keeps to, as seen on screen (right of heading (c, s) is (s, -c)) */
            int rs = 0, ls = 0;
            for (int i = 0; i < ncars; i++) {
                const Car *c = &cars[i];
                if (!c->active || c->ai != AI_TRAFFIC || c->flee) continue;
                int x = c->x >> 8, y = c->y >> 8, cell = nm_cell(x, y);
                if (cell >= NM_JUNCTION) continue;
                const NmSeg *sg = nm_seg_of(cell); if (!sg) continue;
                int hc = icos(c->head >> 8), hs = isin(c->head >> 8);
                int lat = ((x - sg->mx) * hs - (y - sg->my) * hc) >> 14;
                if (lat > M(0.5)) rs++; else if (lat < -M(0.5)) ls++;
            }
            printf("SIDE right %d left %d\n", rs, ls);
        }
    }
#endif
    printf("pl %d,%d g=%d in_car %d hp %d dead %d\n", plx(), ply(), ground_h(plx(), ply()), pl.in_car, pl.hp, pl.dead_t);
    for (int i = 0; i < MAX_CATS; i++) if (street_cats[i].active) printf("cat%d %5d,%5d state %d coat %d d=%d\n", i, street_cats[i].x, street_cats[i].y, street_cats[i].state, street_cats[i].coat, dist_approx(street_cats[i].x - plx(), street_cats[i].y - ply()) / 16);
    for (int i = 0; i < MAX_ROCKETS; i++) if (rockets[i].active) printf("rocket%d %d,%d\n", i, rockets[i].x >> 8, rockets[i].y >> 8);
    printf("weapon %d ammo %d owned %d\n", pl.weapon, pl.ammo[pl.weapon], pl.owned);
    for (int i = 0; i < MAX_PEDS; i++) if (peds[i].rag) printf("ragdoll%d h %.2fm speed %.1fm/s up %.1fm/s pitch %d bounces %d\n", i, peds[i].rh / 4096.0, dist_approx(peds[i].rvx >> 8, peds[i].rvy >> 8) / 16.0, peds[i].rvz / 4096.0, peds[i].rang, peds[i].rbounce);
    if (pl.in_car >= 0) { Car *c = &cars[pl.in_car]; printf("player car %d,%d g=%d camgh=%d head=%d camrel=%d dist=%d\n", c->x >> 8, c->y >> 8, ground_h(c->x >> 8, c->y >> 8), cam_gh, c->head >> 8, cam_rel_h, cam_dist); }
}
void game_debug_ragdoll(void)              /* test: the nearest standing ped is hit by a car doing ~55 km/h */
{
    int bi = -1, bd = 0x7fffffff;
    for (int i = 0; i < PED_CIV_END; i++) { Ped *p = &peds[i]; if (!p->active || p->down) continue;
        int d = dist_approx((p->x >> 8) - plx(), (p->y >> 8) - ply()); if (d < bd) { bd = d; bi = i; } }
    if (bi < 0) return;
    Ped *p = &peds[bi];
    pl.x = p->x - Q8((icos(cam_ang >> 8) * M(6)) >> 14); pl.y = p->y - Q8((isin(cam_ang >> 8) * M(6)) >> 14);
    if (pl.in_car >= 0) { cars[pl.in_car].x = pl.x; cars[pl.in_car].y = pl.y; cars[pl.in_car].head = cam_ang; }
    int a = cam_ang >> 8;
    kill_ped(p, (icos(a) >> 4) * Q8(M(15)) >> 10, (isin(a) >> 4) * Q8(M(15)) >> 10, 0, 5);
}
void game_debug_near_cat(void)              /* test: stand 4 m from the nearest cat, facing it */
{
    int bi = -1, bd = 0x7fffffff;
    for (int i = 0; i < MAX_CATS; i++) { int d = dist_approx(street_cats[i].x - plx(), street_cats[i].y - ply()); if (street_cats[i].active && d < bd) { bd = d; bi = i; } }
    if (bi < 0 || pl.in_car >= 0) return;
    StreetCat *c = &street_cats[bi];
    int a = (c->head + 1024) & 4095;                       /* beside it, on the sidewalk line */
    pl.x = Q8(c->x - ((icos(c->head) * M(3)) >> 14) + ((icos(a) * M(1.6)) >> 14)); pl.y = Q8(c->y - ((isin(c->head) * M(3)) >> 14) + ((isin(a) * M(1.6)) >> 14));
    pl.head = Q8(c->head); cam_ang = pl.head; foot_travel = 0;
}
void game_debug_knock(int ahead_m, int age)
{
    Car *c = &cars[pl.in_car >= 0 ? pl.in_car : 0];
    int a = c->head >> 8;
    Ped *p = &peds[0];
    p->x = c->x + ((icos(a) * Q8(M(ahead_m))) >> 14);
    p->y = c->y + ((isin(a) * Q8(M(ahead_m))) >> 14);
    p->down = 1; p->rag = 0; p->timer = 30 * 256 - age; p->pool = 3; p->head = Q8(700);
    Ped *q = &peds[1]; q->x = p->x + Q8(M(3)); q->y = p->y - Q8(M(3.5)); q->down = 0;
}
void game_debug_play(void) { new_game_state(); gstate = GS_PLAY; }
void game_debug_burn_self(void) { if (pl.in_car >= 0) car_damage(&cars[pl.in_car], 1000, 0); }   /* test: set your own car on fire */
void game_debug_burn(int d)              /* damage the car nearest the player (not the player's) */
{
    int bi = -1, bd = 0x7fffffff;
    for (int i = 0; i < ncars; i++) {
        if (!cars[i].active || i == pl.in_car || IS_WRECK(&cars[i])) continue;
        int dd = dist_approx((cars[i].x >> 8) - plx(), (cars[i].y >> 8) - ply());
        if (dd < bd) { bd = dd; bi = i; }
    }
    if (bi >= 0) car_damage(&cars[bi], d, 1);
}
void game_debug_mission(int m);
void game_debug_getin(void) { pl.in_car = 0; cars[0].ai = AI_NONE; cars[0].brk |= CAR_AWAKE; }
void game_debug_tp_mission(int m) { game_debug_mission(m); }
void game_debug_coast(int k)
{
    int i = pl.in_car >= 0 ? pl.in_car : 0;
    Car *c = &cars[i];
    k %= NCOAST_WP;
    int nx = coast_wp[(k + 1) % NCOAST_WP][0], ny = coast_wp[(k + 1) % NCOAST_WP][1];
    int a = iatan2(ny - coast_wp[k][1], nx - coast_wp[k][0]);
    int ox = (isin(a) * M(2)) >> 14, oy = -(icos(a) * M(2)) >> 14;     /* right-hand lane */
    c->x = Q8(coast_wp[k][0] + ox); c->y = Q8(coast_wp[k][1] + oy);
    c->head = Q8(a); c->vx = c->vy = 0; c->speed = 0; cam_ang = Q8(a);
}
void game_debug_street(int n)          /* n = road*4 + dir: start of a long street */
{
    int i = pl.in_car >= 0 ? pl.in_car : 0;
    Car *c = &cars[i];
    int road = n >> 2, dir = n & 3;
    place_on_lane(c, dir, road, dir == 0 || dir == 1 ? 0 : NB, 8);
    c->vx = c->vy = 0; c->speed = 0; cam_ang = c->head; c->ai = AI_NONE; c->brk |= CAR_AWAKE;
}
#endif
#if defined(HOST) || defined(DEBUG_NMTP) || defined(DEBUG_TOUR)
void game_debug_block(int bx, int by, int dir)   /* drop the player's car on road by at cross street bx */
{
    int i = pl.in_car >= 0 ? pl.in_car : 0;
    Car *c = &cars[i];
#ifdef NEWMAP
    {   /* new map: (bx, by) is a point in 16 m steps; the car goes in the right-hand lane of the nearest
           road there, facing whichever way along it is closest to dir (0 east, 1 south, 2 west, 3 north) */
        int px = bx * M(16), py = by * M(16), best = 0x7fffffff;
        const NmSeg *bs = 0;
        for (int j = (py >> 10) - 1; j <= (py >> 10) + 1; j++) for (int k = (px >> 10) - 1; k <= (px >> 10) + 1; k++) {
            if ((unsigned)j >= NM_NC || (unsigned)k >= NM_NC) continue;
            const NmChunk *ch = &nm_crec[nm_ctab[j * NM_NC + k]];
            for (int q = 0; q < ch->n; q++) {
                const NmSeg *sg = &nm_segs[nm_refs[ch->list + q]];
                int d = dist_approx(sg->mx - px, sg->my - py);
                if (d < best) { best = d; bs = sg; }
            }
        }
        if (bs) {
            int a = iatan2(bs->ty, bs->tx), want = dir * 1024;
            int flip = iabs(angdiff(want, a)) > 1024;
            int lat = (flip ? 1 : -1) * bs->w8;                   /* half the half width: the middle of the right lane */
            c->x = Q8(bs->mx - ((lat * bs->ty) >> 14)); c->y = Q8(bs->my + ((lat * bs->tx) >> 14));
            c->head = Q8(flip ? (a + 2048) & 4095 : a);
        }
        c->vx = c->vy = 0; c->speed = 0; cam_ang = c->head; c->ai = AI_NONE; c->brk |= CAR_AWAKE; cam_gh_init = 0;
        if (pl.in_car < 0) { pl.x = c->x; pl.y = c->y; }
        return;
    }
#endif
    place_on_lane(c, dir, by, bx, 20);
    c->vx = c->vy = 0; c->speed = 0; cam_ang = c->head; c->ai = AI_NONE; c->brk |= CAR_AWAKE; cam_gh_init = 0;
    if (pl.in_car < 0) { pl.x = c->x; pl.y = c->y; }
}
#endif
#ifdef HOST
void game_debug_mission(int m)         /* jump to mission m, standing next to its marker */
{
    if (m < 0 || m >= M_RACE) return;
    mstate = 0; phase = 0; wanted = 0; run_chain = 0; paid_job = m + 1;
    if (m < NMAIN) prog[0] = m;
    for (int c = 1; c < NCHAINS; c++) if (m >= chains[c].first && m < chains[c].first + chains[c].n) { prog[0] = NMAIN; prog[c] = m - chains[c].first; }
    if (job_cost(m) < 0) life.homes |= 1 << life.last_home | 1;
    if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; cars[pl.in_car].brk |= CAR_AWAKE; pl.in_car = -1; }
    int x, y; story_marker(m, &x, &y);
#ifdef NEWMAP
    pl.x = Q8(x); pl.y = Q8(y + M(4)); pl.head = Q8(3072); cam_ang = pl.head;   /* new map: 4 m south of the marker (it is on a sidewalk) */
    if (world_point_blocked(x, y + M(4), M(0.5))) { pl.y = Q8(y); }
#else
    pl.x = Q8(x - M(5)); pl.y = Q8(y); pl.head = 0; cam_ang = 0;
#endif
}
void game_debug_lampcar(int model, int dist, int ang, int lat)   /* lamp test: a parked traffic car ahead of you (m, degrees) */
{
    if (pl.in_car < 0) return;
    Car *p = &cars[pl.in_car], *c = &cars[SLOT_TRAFFIC0];
    int a = p->head >> 8, fx = icos(a), fy = isin(a);
    c->active = 1; c->mods = 0; c->model = model; c->ai = AI_TRAFFIC; c->speed = 0; c->vx = c->vy = 0; c->dmg = 0; c->burn = 0;
    c->x = p->x + Q8((fx * M(dist) + fy * M(lat)) >> 14); c->y = p->y + Q8((fy * M(dist) - fx * M(lat)) >> 14);
    c->head = Q8((a + ang * 4096 / 360) & 4095);
}
void game_debug_time(int hour)          /* set the clock to hour:00 */
{
    int now = game_tod(), want = hour * 60;
    st.slept += (want - now + 1440) % 1440;
}
void game_debug_set(int w, int give_guns)
{
    wanted = w;
    if (give_guns) { pl.owned = 31; pl.ammo[1] = 50; pl.ammo[2] = 200; pl.ammo[3] = 20; pl.ammo[4] = 40; pl.ammo[5] = 10; pl.weapon = 2; }
}
#endif

#ifdef DEBUG_SWEEP
/* test builds: put the player's car at sweep sample s (every crossing of the grid in 4 directions, then
   every 6th coast-road waypoint). Returns 0 past the last sample. */
int game_sweep_place(int s)
{
    int i = pl.in_car >= 0 ? pl.in_car : 0;
    Car *c = &cars[i];
    if (s < (NB + 1) * (NB + 1) * 4) {
        int cell = s >> 2, dir = s & 3;
        place_on_lane(c, dir, cell / (NB + 1), cell % (NB + 1), 20);
        c->vx = c->vy = 0; c->speed = 0; cam_ang = c->head; c->ai = AI_NONE; c->brk |= CAR_AWAKE;
        return 1;
    }
    int k = (s - (NB + 1) * (NB + 1) * 4) * 6;
    if (k >= NCOAST_WP) return 0;
    int nx = coast_wp[(k + 1) % NCOAST_WP][0], ny = coast_wp[(k + 1) % NCOAST_WP][1];
    int a = iatan2(ny - coast_wp[k][1], nx - coast_wp[k][0]);
    int ox = (isin(a) * M(2)) >> 14, oy = -(icos(a) * M(2)) >> 14;
    c->x = Q8(coast_wp[k][0] + ox); c->y = Q8(coast_wp[k][1] + oy);
    c->head = Q8(a); c->vx = c->vy = 0; c->speed = 0; cam_ang = Q8(a);
    return 1;
}
#endif
