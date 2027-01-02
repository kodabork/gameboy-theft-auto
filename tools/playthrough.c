/* playthrough: plays the whole game the way a person does, with the ten buttons only: walks to the marker, talks, drives by
   the road network, parks, shoots, runs from the police, dies and tries again. It watches for glitches on the way
   (stuck in walls, jumps, steps that cannot be finished) and prints a line a job and what went wrong.
   Build and run from src/ (it draws pictures with the real art):
     sh ../tools/playthrough.sh ; ../build/play <seed> <choices 0..31> <main|all> [first job] [jobs] [picture prefix]
   'main' plays the main story alone, 'all' the side stories too. first job > 0 starts with that many chapters done.
   Nothing is changed in the game while it plays, except that a job lost GIVE_UP times is marked HARD and passed over. */
#include <math.h>
#define CRIME_LOG 1
#include "game.c"
static u16 fb[SCR_W * SCR_H], pal[256], day_pal[256];
static Sprite objs[MAX_SPRITES]; static Camera cam; static int no;
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
#define FPS 30
#define GIVE_UP 8
static u32 rs = 1; static int R(int n) { rs = rs * 1664525u + 1013904223u; return (int)((rs >> 12) % (u32)n); }   /* the bot's own dice */
static const char *pic; static int npic, frame_n;
static void shot(const char *why)
{
    if (!pic || npic > 400) return;
    char n[200]; snprintf(n, sizeof n, "%s_%03d_%s.ppm", pic, npic++, why);
    for (char *q = n; *q; q++) if (*q == ' ' || *q == '\'') *q = '-';
    palette_tod(pal, day_pal, game_daylight_screen() ? 720 : game_tod());
    memset(fb, 0xEE, sizeof fb); render_prep(&cam, objs, no); render_frame(fb, &cam, objs, no); hud_draw(fb);
    FILE *f = fopen(n, "wb"); if (!f) return; fprintf(f, "P6\n240 160\n255\n");
    for (int i = 0; i < SCR_W * SCR_H; i++) for (int h = 0; h < 2; h++) { u16 c = pal[(fb[i] >> (8 * h)) & 255]; unsigned char p[3] = { (c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3 }; fwrite(p, 3, 1, f); }
    fclose(f);
}
static const char *const opn[] = { "GO", "CAR", "DROP", "KILL", "WRECK", "CHASE", "TAIL", "DEFEND", "HUNT", "HEAT", "SURVIVE", "SPOT", "SAY", "GIVE", "BOSS", "CHOICE", "PICKUP", "ROUNDS", "TALK", "IF", "FORK", "NOP", "CASH", "FLAG" };
static int glitches;
static void where(void) { const Step *s = mstate ? cur_step() : 0; printf("[%s step %d %s] at %d,%d %s hp %d w%d", mstate || prog[0] < NMAIN ? mission_name(mission) : "-", phase, s ? opn[s->op] : "-", plx() / 16, ply() / 16, pl.in_car >= 0 ? "car" : "foot", pl.hp, wanted); }
static void glitch(const char *what) { static int gx, gy; static const char *gw; if (gw == what && dist_approx(plx() - gx, ply() - gy) < M(5)) return; gw = what; gx = plx(); gy = ply(); glitches++; printf("  !! %-22s f%d ", what, frame_n); where(); printf("\n"); char b[60]; snprintf(b, sizeof b, "G-%s", what); shot(b); }

static void around(void)
{
    int x = plx(), y = ply(); printf("     at %d,%d head %d; blocked round:", x, y, pl.head >> 8);
    for (int a = 0; a < 4096; a += 512) printf(" %d", world_point_blocked(x + (icos(a) * 12 >> 14), y + (isin(a) * 12 >> 14), 0));
    for (int i = 0; i < ncars; i++) if (cars[i].active && dist_approx((cars[i].x >> 8) - x, (cars[i].y >> 8) - y) < M(5)) printf("  car%d %d,%d head %d model %d v %d", i, cars[i].x >> 8, cars[i].y >> 8, cars[i].head >> 8, cars[i].model, cars[i].speed / 4096);
    for (int i = 0; i < MAX_PEDS; i++) if (peds[i].active && !peds[i].down && dist_approx((peds[i].x >> 8) - x, (peds[i].y >> 8) - y) < M(1.5)) printf("  ped%d", i);
    printf("\n");
}
static void asciimap(int cx, int cy)
{
    for (int y = 14; y >= -14; y--) { printf("      "); for (int x = -20; x <= 20; x++) { int px = cx + x * 16, py = cy + y * 16, ox, oy, b = world_point_blocked(px, py, M(0.45)); char c = b ? '#' : '.'; for (int i = 0; i < ncars; i++) if (cars[i].active && point_vs_car(&cars[i], px, py, M(0.4), &ox, &oy)) c = 'c'; if (!x && !y) c = '@'; if (iabs(plx() - px) <= 8 && iabs(ply() - py) <= 8) c = 'P'; putchar(c); } printf("\n"); }
}
/* ---- what the player sees and feels, checked every frame */
static struct { double shots, hits, kills, taken, carkills, dmg, impacts, carm, wall; int deaths, busts, fires; } S;
static int inwall_n, last_x, last_y, last_car = -1, last_scene, still_n, wantmove;
static u16 lastk; static int trace, dbx, dby, fgx, fgy, freach;
static void step(u16 k)
{
    if (trace > 1 && frame_n % 30 == 0) { printf("     f%d k%03x v%.1f dmg %d ", frame_n, k, pl.in_car >= 0 ? cars[pl.in_car].speed / 4096. : 0, pl.in_car >= 0 ? cars[pl.in_car].dmg : 0); if (mstate && cur_step()) printf("goal %d m ", dist_approx(step_x - plx(), step_y - ply()) / 16); where(); if (cur_step() && mstate == 1) for (int q = 0; q < 3; q++) { const Car *g = &cars[gang_slot[q]]; if (g->active) printf(" |%d ai%d %d m dmg %d v %d%s", gang_slot[q], g->ai, dist_approx((g->x >> 8) - plx(), (g->y >> 8) - ply()) >> 4, g->dmg, g->speed >> 12, pl.in_car == gang_slot[q] ? " YOU" : ""); }; printf("\n"); }
    {   /* FORCE=frame,keys,frames: hold these keys and show every frame, to look at a tight spot */
        static int f0 = -1, fk, fn; if (f0 < 0) { f0 = 1 << 30; if (getenv("FORCE")) sscanf(getenv("FORCE"), "%d,%x,%d", &f0, &fk, &fn); }
        if (frame_n >= f0 && frame_n < f0 + fn) { k = fk; if (pl.in_car >= 0) { Car *c = &cars[pl.in_car]; printf("F%d k%03x at %d,%d head %d v %.2f vx %d vy %d impact %d dmg %d", frame_n, k, c->x >> 8, c->y >> 8, c->head >> 8, c->speed / 4096., c->vx, c->vy, impact, c->dmg); for (int i = 0; i < ncars; i++) if (i != pl.in_car && cars[i].active && dist_approx((cars[i].x >> 8) - plx(), (cars[i].y >> 8) - ply()) < M(8)) printf(" | car%d ai%d %d,%d head %d v %.2f", i, cars[i].ai, cars[i].x >> 8, cars[i].y >> 8, cars[i].head >> 8, cars[i].speed / 4096.); printf("\n"); } }
        if (frame_n == f0 + fn) exit(0);
    }
    int hp0 = pl.hp, d0 = pl.in_car >= 0 ? cars[pl.in_car].dmg : 0, c0 = pl.in_car, dead0 = pl.dead_t > 0, w0 = wanted, st0 = gstate;
    int sc = g_hud.scene;
    game_update(k, R(5) ? 546 : 819); frame_n++; lastk = k;
    game_build_scene(&cam, objs, &no);
    if (pl.hp < hp0) S.taken += hp0 - pl.hp;
    if (pl.in_car >= 0 && pl.in_car == c0 && cars[c0].dmg > d0) { S.dmg += cars[c0].dmg - d0; if (d0 < CAR_FIRE && cars[c0].dmg >= CAR_FIRE) S.fires++; }
    if (impact > 5) S.impacts++;
    if (!dead0 && pl.dead_t > 0) { if (pl.dead_kind) S.busts++; else S.deaths++; printf("  -- %s %s by line %d f%d ", pl.dead_kind ? "busted" : "died", mstate ? "on" : "between", hurt_line, frame_n); where(); printf("\n"); }
    if (trace && wanted > w0) { printf("   stars %d by line %d f%d impact %d ", wanted, crime_line, frame_n, impact); where(); around(); }
    int x = plx(), y = ply(), j = dist_approx(x - last_x, y - last_y);
    if (gstate == GS_PLAY && st0 == GS_PLAY && sc == last_scene && sc == g_hud.scene && frame_n > 2) {
        if (j > M(pl.in_car >= 0 ? 5 : c0 >= 0 || last_car >= 0 ? 5 : 1.6)) { char b[60]; sprintf(b, "jumped %.1f m", j / 16.); glitch(b); }
        if (pl.in_car >= 0) S.carm += j / 16.;
        for (int q = 0; q < ncars; q++) if (cars[q].active && ((unsigned)(cars[q].x >> 8) >= NM_UNITS || (unsigned)(cars[q].y >> 8) >= NM_UNITS)) { char b[60]; sprintf(b, "car %d is off the map", q); glitch(b); }
        int in = world_point_blocked(x, y, -M(0.1));
        inwall_n = in ? inwall_n + 1 : 0; if (inwall_n == 15) glitch(ground_mat(x, y) == TM_WATER ? "in the water" : "inside a wall");
        /* pushing the pad on foot and going nowhere */
        if (pl.in_car < 0 && !pl.dead_t && (k & KEY_UP) && !fighting()) { still_n = j < 1 ? still_n + 1 : 0; if (still_n == 90) glitch("walks but does not move"); } else still_n = 0;
        for (int i = PED_MISSION0; i < PED_ACTOR; i++) { static u8 seen[MAX_PEDS]; Ped *p = &peds[i];
            if (p->active && !p->down && !p->rag && world_point_blocked(p->x >> 8, p->y >> 8, -M(0.1))) { if (++seen[i] == 60) { char b[60]; sprintf(b, "mission ped %d in a wall", i - PED_MISSION0); glitch(b); } if (seen[i] > 200) seen[i] = 200; } else if (!p->active) seen[i] = 0; }
        if (pl.hp > 100 || pl.money < 0 || wanted < 0 || wanted > 5) glitch("a number out of range");
        int zx = objs - objs; (void)zx;
    }
    { static int kx[90], ky[90]; static u8 kk[90]; int q = frame_n % 90; if (gstate == GS_PLAY && pl.in_car < 0 && !pl.dead_t && !fighting() && frame_n > 90) { kk[q] = (k & KEY_UP) != 0; int n = 0; for (int i = 0; i < 90; i++) n += kk[i]; static int lg; if (n > 80 && dist_approx(x - kx[q], y - ky[q]) < M(0.5) && frame_n - lg > 900) { lg = frame_n; glitch("runs on the spot"); around(); } } else kk[q] = 0; kx[q] = x; ky[q] = y; }
    {   /* a ring of the last seconds, printed when nothing has moved for a minute */
        static char ring[24][200]; static int rn, sx, sy, sf; if (frame_n % 20 == 0) { const Step *s = mstate ? cur_step() : 0; if (0) {} else snprintf(ring[rn++ % 24], 200, "f%d k%03x at %d.%d,%d.%d %s v%.1f head %d %s%d goal %d m tgt %d,%d flood %d,%d reach %d", frame_n, k, x / 16, x % 16, y / 16, y % 16, pl.in_car >= 0 ? "car" : "foot", pl.in_car >= 0 ? cars[pl.in_car].speed / 4096. : 0, (pl.in_car >= 0 ? cars[pl.in_car].head : pl.head) >> 8, s ? opn[s->op] : "-", phase, s ? dist_approx(step_x - x, step_y - y) / 16 : 0, dbx / 16, dby / 16, fgx / 16, fgy / 16, freach); }
        if (dist_approx(x - sx, y - sy) > M(20) || gstate != GS_PLAY || pl.dead_t > 0) { sx = x; sy = y; sf = frame_n; }
        static int rx, ry, rs; int far = 0;                     /* lost in some corner for two minutes: lift the bot back to the nearest street, and say where it was */
        if (mstate && cur_step() && (cur_step()->op == OP_DEFEND || cur_step()->op == OP_KILL || cur_step()->op == OP_SURVIVE)) rs = frame_n;
        if (dist_approx(plx() - rx, ply() - ry) > M(45) || gstate != GS_PLAY) { rx = plx(); ry = ply(); rs = frame_n; }
        if (frame_n - rs > FPS * 110) { far = 1; }
        if (far) { rs = frame_n; printf("  ## RESCUE at %d,%d %s reach %d  f%d [%s step %d]\n", plx() >> 4, ply() >> 4, pl.in_car >= 0 ? "car" : "foot", freach, frame_n, mission_name(mission), phase); if (getenv("MAP")) asciimap(plx(), ply());
            if (pl.in_car < 0) { int b = 0; for (int q = 1; q < 21; q++) if (q != crim_car) b = q; cars[b].active = 1; cars[b].ai = AI_NONE; cars[b].police = 0; cars[b].model = CAR_COUPE_BLUE; cars[b].dmg = 0; cars[b].burn = 0; cars[b].mods = 0; pl.in_car = b; }
            { Car *q = &cars[pl.in_car]; int bx = plx(), by = ply(); for (int t = 0; t < 40; t++) { car_on_road(q, bx + R(M(120)) - M(60), by + R(M(120)) - M(60)); if (!world_point_blocked(q->x >> 8, q->y >> 8, M(1))) break; } } cars[pl.in_car].ai = AI_NONE; cars[pl.in_car].speed = 0; pl.x = cars[pl.in_car].x; pl.y = cars[pl.in_car].y; rx = plx(); ry = ply(); }
        if (frame_n - sf == FPS * 70 && (!mstate || !cur_step() || cur_step()->op != OP_DEFEND)) { glitch("a minute in one place"); around(); if (trace) { for (int i = 18; i < 24; i++) printf("        %s\n", ring[(rn + i) % 24]); if (getenv("MAP")) asciimap(plx(), ply()); } sf = frame_n; }
    }
    last_x = x; last_y = y; last_car = pl.in_car; last_scene = g_hud.scene;
    if (pic && frame_n % (FPS * 75) == 0) shot("t");
}

/* ---- finding the way by car: the quickest way over the road network, kept as points in the right-hand lane */
typedef struct { int x, y; u8 w; } Pt;
static Pt path[6000]; static int npath, ppos, pgx, pgy, page;
static void add_edge_pts(int e, int nd, int k0, int k1)      /* points k0..k1 of edge e going nd */
{
    const NmEdge *E = &nm_nedges[e]; const NmPt *P = nm_npts + E->p0; int lane = nav_lane(E, 0);
    for (int k = k0;; k += nd ? -1 : 1) {
        int kp = nd ? k + 1 : k - 1, a = k, b = kp; double dx, dy;
        if (kp < 0 || kp >= E->n) { b = k; a = nd ? k - 1 : k + 1; }
        if (a < 0 || a >= E->n) return;
        dx = P[a].x - P[b].x; dy = P[a].y - P[b].y; double L = hypot(dx, dy) + .001;
        if (npath < 5990) path[npath++] = (Pt){ P[k].x + dy * lane / L, P[k].y - dx * lane / L, 0 };
        if (k == k1) break;
    }
}
static int edge_of(int x, int y, int *k)                     /* the road at (x, y); k: the point before it along the edge */
{
    int si = nav_nearest_seg(x, y, 0); if (si < 0) return -1;
    int e = nm_segref[si].e; const NmEdge *E = &nm_nedges[e]; const NmPt *P = nm_npts + E->p0; double bd = 1e18; *k = 0;
    for (int i = 0; i + 1 < E->n; i++) {
        double ax = P[i].x, ay = P[i].y, dx = P[i + 1].x - ax, dy = P[i + 1].y - ay, t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + .001);
        t = t < 0 ? 0 : t > 1 ? 1 : t; double d = hypot(ax + dx * t - x, ay + dy * t - y); if (d < bd) { bd = d; *k = i; }
    }
    return e;
}
static double ways(int n, int goal, int *out, int *cnt)      /* links from junction n to goal */
{
    double len = 0; *cnt = 0;
    while (n != goal && *cnt < 300) { int v = nav_link(n, goal); if (v < 0) return 1e9; out[(*cnt)++] = v; const NmEdge *E = &nm_nedges[v >> 1]; len += E->len / (E->cls == NM_C_HIGHWAY ? 1.6 : 1); n = (v & 1) ? E->a : E->b; }
    return n == goal ? len : 1e9;
}
static void route(int gx, int gy)
{
    int ks, kg, es = edge_of(plx(), ply(), &ks), eg = edge_of(gx, gy, &kg); npath = ppos = 0; pgx = gx; pgy = gy; page = 0;
    if (es < 0 || eg < 0) return;
    const NmEdge *S0 = &nm_nedges[es], *G = &nm_nedges[eg];
    if (es == eg) { if (ks < kg) add_edge_pts(es, 0, ks + 1, kg); else if (ks > kg) add_edge_pts(es, 1, ks, kg + 1); }
    else {
        static int l[300], best[300]; int nb = 0, bs = 0, bg = 0; double bl = 1e9;
        for (int s = 0; s < 2; s++) for (int g = 0; g < 2; g++) {
            int c; double L = ways(s ? S0->a : S0->b, g ? G->b : G->a, l, &c);
            const NmPt *P = nm_npts + S0->p0; int k = s ? ks : ks + 1; double dx = P[k].x - plx(), dy = P[k].y - ply();
            int away = pl.in_car >= 0 && iabs(angdiff(iatan2((int)dy, (int)dx), cars[pl.in_car].head >> 8)) > 1100;
            L += hypot(dx, dy) / 16 + (away ? 50 : 0) + hypot((g ? G->b : G->a) * 0., 0); const NmNode *gn = &nm_nnodes[g ? G->b : G->a]; L += hypot(gn->x - gx, gn->y - gy) / 16;
            if (L < bl) { bl = L; bs = s; bg = g; nb = c; memcpy(best, l, c * sizeof *l); }
        }
        if (bl > 9e8) { static int once; if (!once++) glitch("no way by road"); return; }
        add_edge_pts(es, bs, bs ? ks : ks + 1, bs ? 0 : S0->n - 1);
        for (int i = 0; i < nb; i++) { int e = best[i] >> 1, nd = best[i] & 1; add_edge_pts(e, nd, nd ? nm_nedges[e].n - 1 : 0, nd ? 0 : nm_nedges[e].n - 1); }
        if (bg) { if (G->n - 1 >= kg + 1) add_edge_pts(eg, 1, G->n - 1, kg + 1); } else add_edge_pts(eg, 0, 0, kg);
    }
}
/* ---- finding the way on foot: a flood fill over 1 m squares round the player, cars and doors in the way included */
#define GN 200
static u16 gdist[GN * GN]; static u8 gblk[GN * GN]; static int gq[GN * GN], fox, foy, fage, avoid_doors;
static int frad = 0;
static void flood(int gx, int gy)
{
    fox = ((plx() + gx) / 2 - M(GN / 2)) & ~15; foy = ((ply() + gy) / 2 - M(GN / 2)) & ~15; fgx = gx; fgy = gy; fage = 0;
    for (int i = 0; i < GN * GN; i++) { int x = fox + (i % GN) * 16 + 8, y = foy + (i / GN) * 16 + 8; gdist[i] = 65535; gblk[i] = world_point_blocked(x, y, frad ? M(1.5) : M(0.45)); }
    for (int c = 0; c < ncars; c++) if (cars[c].active && c != pl.in_car && iabs(cars[c].speed) < Q8(M(1))) { int cx = ((cars[c].x >> 8) - fox) >> 4, cy = ((cars[c].y >> 8) - foy) >> 4;
        for (int b = -4; b <= 4; b++) for (int a = -4; a <= 4; a++) { int u = cx + a, w = cy + b, ox, oy; if (u < 0 || w < 0 || u >= GN || w >= GN) continue; if (point_vs_car(&cars[c], fox + u * 16 + 8, foy + w * 16 + 8, frad ? M(1.4) : M(0.75), &ox, &oy)) gblk[w * GN + u] = 1; } }
    if (avoid_doors) for (int s = 0; s < nshops; s++) { int u = (shops[s].x - fox) >> 4, w = (shops[s].y - foy) >> 4; if (s == avoid_doors - 2) continue;
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) if (u + a >= 0 && w + b >= 0 && u + a < GN && w + b < GN && dist_approx(shops[s].x - gx, shops[s].y - gy) > M(2)) gblk[(w + b) * GN + u + a] = 1; }
    int g = ((gy - foy) >> 4) * GN + ((gx - fox) >> 4), h = 0, t = 0;
    int px = (plx() - fox) >> 4, py = (ply() - foy) >> 4;
    if (gx < fox || gy < foy || (gx - fox) >> 4 >= GN || (gy - foy) >> 4 >= GN) { freach = 0; return; }
    /* the goal itself may be beside a car: open its square and the ones round it that are only blocked by cars */
    gdist[g] = 0; gq[t++] = g;
    while (h < t) { int i = gq[h++], u = i % GN, w = i / GN; for (int k = 0; k < 4; k++) { int a = u + (k == 0) - (k == 1), b = w + (k == 2) - (k == 3); if (a < 0 || b < 0 || a >= GN || b >= GN) continue; int j = b * GN + a; if (gdist[j] != 65535 || (gblk[j] && gdist[i] > 3)) continue; gdist[j] = gdist[i] + 1; gq[t++] = j; } }
    freach = 0; for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) if (px + a >= 0 && py + b >= 0 && px + a < GN && py + b < GN && gdist[(py + b) * GN + px + a] != 65535) freach = 1;
}
static int cruise = 24, back_n, back_dir, stuck_n, detour;
static int car_i = -1, car_age, badcar = -1; static int jam_f, jam_n; static double mx_;                                           /* m/s now */
/* drive toward (gx, gy). stop: come to a halt there. direct: ignore the road (ramming, chasing close by) */
static u16 drive_to(int gx, int gy, int stop, int direct, int vwant)
{
    Car *c = &cars[pl.in_car]; int x = plx(), y = ply(), h = c->head >> 8; double v = c->speed / 4096.; mx_ = v;
    if (jam_n > 4 && mstate * SLOT_MISSION != pl.in_car && !wanted) { if (iabs(c->speed) < Q8(M(2.5))) { jam_n = 0; badcar = pl.in_car; car_i = -1; back_n = 0; return (lastk & KEY_R) ? 0 : KEY_R; } }
    if (back_n > 0) { back_n--; return KEY_B | (back_dir > 0 ? KEY_LEFT : KEY_RIGHT); }
    int dg = dist_approx(gx - x, gy - y), tx = gx, ty = gy; double vt = vwant ? vwant : cruise;
    if (!direct) {
        if (!npath || dist_approx(gx - pgx, gy - pgy) > M(10) || ++page > FPS * 12) route(gx, gy);
        /* the nearest place on the path from here on, then along it */
        double bd = 1e18, bt = 0; int bi = ppos;
        for (int i = ppos; i + 1 < npath && i < ppos + 25; i++) { double ax = path[i].x, ay = path[i].y, dx = path[i + 1].x - ax, dy = path[i + 1].y - ay, t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + .001); t = t < 0 ? 0 : t > 1 ? 1 : t; double q = hypot(ax + dx * t - x, ay + dy * t - y); if (q < bd - 1) { bd = q; bi = i; bt = t; } }
        if (npath < 2) bd = 0;
        ppos = bi;
        if (bd > M(60) && page > 30) route(gx, gy);
        double left = M(6) + fabs(v) * 16 * 0.4 + (bd > M(4) ? bd * .5 : 0), arc = 0, hd = -1; int lx = gx, ly = gy, got = 0, i = bi, end = 0, px = x, py = y;
        if (npath >= 2) { px = path[bi].x + (path[bi + 1].x - path[bi].x) * bt; py = path[bi].y + (path[bi + 1].y - path[bi].y) * bt; }
        for (i = bi + 1; arc < M(75); i++) {
            if (i >= npath) { end = 1; if (!got) { lx = gx; ly = gy; got = 1; } break; }
            int qx = path[i].x, qy = path[i].y; double L = hypot(qx - px, qy - py);
            if (!got && L >= left) { lx = px + (qx - px) * left / L; ly = py + (qy - py) * left / L; got = 1; } left -= L;
            if (L > 12) { int a = iatan2(qy - py, qx - px);
                if (hd >= 0) { int t = iabs(angdiff(a, (int)hd)); if (t > 180) { double vc = t > 900 ? 6.5 : t > 500 ? 9 : t > 300 ? 13 : 20, room = arc / 16 - 5; if (room < 0) room = 0; double vb = sqrt(vc * vc + 2 * 12 * room); if (vb < vt) vt = vb; } }
                hd = a; }
            arc += L; px = qx; py = qy;
        }
        tx = lx; ty = ly;
        if (end && dg < M(45) && (dg < M(14) || !wall_between(x, y, gx, gy))) { direct = 1; tx = gx; ty = gy; }
    }
    if (dg > M(9) && wall_between(x, y, tx, ty)) {               /* off the road, a building in between: feel the way out */
        static int fc; if (!frad || frame_n - fc > 45 || dist_approx(tx - fgx, ty - fgy) > M(25)) { frad = 1; fc = frame_n; flood(tx, ty); }
        int u = (x - fox) >> 4, w = (y - foy) >> 4;
        for (int s_ = 0; s_ < 7; s_++) { int bi = -1, bv = 65534; if (u >= 0 && w >= 0 && u < GN && w < GN && gdist[w * GN + u] != 65535) bv = gdist[w * GN + u];
            for (int b = -1 - !s_; b <= 1 + !s_; b++) for (int a = -1 - !s_; a <= 1 + !s_; a++) { int p = u + a, q = w + b; if (p < 0 || q < 0 || p >= GN || q >= GN) continue; int g_ = gdist[q * GN + p]; if (g_ < bv) { bv = g_; bi = q * GN + p; } }
            if (bi < 0) break; u = bi % GN; w = bi / GN; tx = fox + u * 16 + 8; ty = foy + w * 16 + 8; }
        if (vt > 7) vt = 7;
    } else if (frad) { frad = 0; fgx = -1; }
    if (stop) { double room = dg / 16. - 3; if (room < 0) room = 0; double vb = sqrt(2 * 10 * room) + (room > .5 ? 1.5 : 0); if (vb < vt) vt = vb; }
    dbx = tx; dby = ty;
    int d = angdiff(iatan2(ty - y, tx - x), h);
    if (iabs(d) > 700 && vt > 6) vt = 6; else if (iabs(d) > 350 && vt > 11) vt = 11;
    /* somebody in the way: try the lanes beside this one too, and take the one that lets us go fastest */
    if (stop < 2) {
        static const double offs[] = { 0, 1.6, -1.6, 3.2, -3.2, 4.8, -4.8, 6.4 }; double best = -1e9, bvb = vt; int bd_ = d;
        double L = hypot(tx - x, ty - y); if (L < M(9)) L = M(9);
        for (int o = 0; o < 8; o++) {
            double ux = (tx - x), uy = (ty - y), ul = hypot(ux, uy) + .01; ux /= ul; uy /= ul;
            int ax = x + ux * L - uy * offs[o] * 16, ay = y + uy * L + ux * offs[o] * 16;                       /* left of the way is (-uy, ux) */
            if (o && world_point_blocked(ax, ay, M(1.2))) continue;
            double wx = ax - x, wy = ay - y, wl = hypot(wx, wy); wx /= wl; wy /= wl; double vb = vt;
            for (int i = 0; i < ncars + MAX_PEDS; i++) {
                double ox, oy, ovx, ovy, wid;
                if (i < ncars) { const Car *q = &cars[i]; if (!q->active || i == pl.in_car) continue; ox = (q->x >> 8) - x; oy = (q->y >> 8) - y; int ca = icos(q->head >> 8), sa = isin(q->head >> 8); double sp = q->ai == AI_NONE ? 0 : q->speed / 4096.; ovx = sp * ca / 16384; ovy = sp * sa / 16384;
                    wid = 1.15 + fabs(ca * wx + sa * wy) / 16384. * .95 + fabs(-ca * wy + sa * wx) / 16384. * 2.2; }
                else { const Ped *q = &peds[i - ncars]; if (!q->active || q->down || q->crim) continue; ox = (q->x >> 8) - x; oy = (q->y >> 8) - y; ovx = ovy = 0; if (q->state != S_IDLE) { ovx = q->speed / 4096. * icos(q->head >> 8) / 16384; ovy = q->speed / 4096. * isin(q->head >> 8) / 16384; } wid = 1.5; }
                if (fabs(ox) > M(50) || fabs(oy) > M(50)) continue; ox /= 16; oy /= 16;
                double f = ox * wx + oy * wy; if (f < 1.5) continue;
                double along = ovx * wx + ovy * wy, t = v - along > 1 ? (f - 4) / (v - along) : 3; if (t < 0) t = 0; if (t > 3) t = 3;
                double sd = -(ox + ovx * t) * wy + (oy + ovy * t) * wx, sn = -ox * wy + oy * wx;
                if (fabs(sd) > wid && !(f < 9 && fabs(sn) < wid)) continue;
                double room = f - (i < ncars ? 4.6 : 3); if (room < 0) room = 0; double lim = (along > 0 ? along : along * .7) + sqrt(2 * 11 * room); if (lim < 0) lim = 0; if (lim < vb) vb = lim;
            }
            double sc = vb - fabs(offs[o]) * .5 - (offs[o] < 0 ? .5 : 0); if (sc > best) { best = sc; bvb = vb; bd_ = angdiff(iatan2(ay - y, ax - x), h); }
        }
        if (bvb < vt) vt = bvb; d = bd_;
    }
    u16 k = 0;
    int dead = 28; if (d > dead) k |= KEY_LEFT; else if (d < -dead) k |= KEY_RIGHT;
    static int px_, py_, pf_;                                /* hardly moved for a while: back out, whatever the reason */
    if (dist_approx(x - px_, y - py_) > M(1.5) || frame_n - pf_ > 200 || (stop && dg < M(5))) { px_ = x; py_ = y; pf_ = frame_n; stuck_n = 0; }
    else if ((stuck_n = frame_n - pf_) > (vt > 2 ? 45 : 90)) { stuck_n = 0; pf_ = frame_n + 50; back_n = 28 + R(25); back_dir = d > 0 ? -1 : 1; if (R(3) == 0) back_dir = -back_dir; detour++; if (frame_n - jam_f > FPS * 40) { jam_f = frame_n; jam_n = 0; } jam_n++; }
    if (v < vt - .5) k |= KEY_A; else if (v > vt + 2.5 || (stop && dg < M(5) && v > .6)) { k |= KEY_B; if (v > 9 && !(iabs(d) > 200)) k &= ~(KEY_LEFT | KEY_RIGHT); }
    return k;
}
static int wig_d;
/* v3.16: on foot you run where the d-pad points, seen from the camera: the keys for a heading */
static u16 head_for(int to)
{
    const int d = angdiff(to, cam_ang >> 8), e = iabs(d); const u16 lr = d > 0 ? KEY_LEFT : KEY_RIGHT;
    if (foot_about >= 0 && iabs(angdiff(to, foot_about)) < 500) return KEY_DOWN;
    return e < 256 ? KEY_UP : e < 768 ? KEY_UP | lr : e < 1500 ? lr : KEY_DOWN;
}
static u16 walk_to(int gx, int gy, int run)
{
    if (frad) { frad = 0; fgx = -1; }
    if (fgx < 0 || dist_approx(gx - fgx, gy - fgy) > M(1.5) || ++fage > FPS * 2) flood(gx, gy);
    int x = plx(), y = ply(), u = (x - fox) >> 4, w = (y - foy) >> 4, tx = gx, ty = gy, d = dist_approx(gx - x, gy - y);
    if (d > M(1.5) && freach) for (int s = 0; s < 5; s++) {             /* down the slope, a few squares ahead if the line is open */
        int bi = -1, bv = u >= 0 && w >= 0 && u < GN && w < GN ? gdist[w * GN + u] : 65535; if (bv == 65535) bv = 65534;
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int p = u + a, q = w + b; if (p < 0 || q < 0 || p >= GN || q >= GN) continue; if (a && b && (gblk[w * GN + p] || gblk[q * GN + u])) continue; int g = gdist[q * GN + p]; if (g < bv) { bv = g; bi = q * GN + p; } }
        if (bi < 0) break; u = bi % GN; w = bi / GN; tx = fox + u * 16 + 8; ty = foy + w * 16 + 8; if (bv <= 1) { tx = gx; ty = gy; break; }
        if (s == 1 && still_n > 5) break;
    }
    u16 k = head_for(iatan2(ty - y, tx - x)) | (fighting() || (run && d > M(3)) ? KEY_B : 0);
    { static int ax, ay, at, wig; if (wig > 0) { wig--; return KEY_UP | (wig > 25 ? (wig_d ? KEY_LEFT : KEY_RIGHT) : 0); } if (frame_n - at > 40) { if (frame_n - at < 60 && dist_approx(x - ax, y - ay) < M(0.4)) { wig = 32 + R(20); wig_d = R(2); fgx = -1; } at = frame_n; ax = x; ay = y; } }
    if (still_n > 25) { k = KEY_UP | (still_n & 32 ? KEY_LEFT : KEY_RIGHT) | (still_n > 60 ? KEY_DOWN * 0 : 0); }
    return k;
}
/* ---- small jobs: get out, get a car, fight, get away */
static int tapped;
static u16 tap(u16 b) { return (lastk & b) ? 0 : b; }
static u16 get_out(void) { Car *c = &cars[pl.in_car]; if (c->speed > Q8(M(2.5))) return KEY_B; if (c->speed < -Q8(M(2.5))) return KEY_A; if (lastk & KEY_A) return 0; return tap(KEY_R); }

static u16 get_car(int slot)                                  /* slot >= 0: that one */
{
    if (slot < 0) {
        if (car_i < 0 || !cars[car_i].active || IS_WRECK(&cars[car_i]) || cars[car_i].dmg > 600 || ++car_age > FPS * 15) {
            int b = -1, bd = 1 << 30; car_age = 0;
            for (int i = 0; i < ncars; i++) { const Car *c = &cars[i]; if (!c->active || IS_WRECK(c) || c->dmg > 500 || (i == badcar && R(200)) || i == SLOT_MISSION) continue; int k = car_set_of(c->model); if (k < 0) continue; int d = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) + (iabs(c->speed) > Q8(M(1)) ? M(25) : 0) + (c->police && !wanted ? M(300) : 0) + (handling[k].top < 42 ? M(30) : 0);
                if (d < bd) { bd = d; b = i; } }
            car_i = b;
        }
        slot = car_i; if (slot < 0) return KEY_UP | KEY_B;
    }
    const Car *c = &cars[slot]; int x = c->x >> 8, y = c->y >> 8, d = dist_approx(x - plx(), y - ply());
    if (d < M(3)) { int b = -1, bd = 1 << 30; for (int i = 0; i < ncars; i++) if (cars[i].active && !IS_WRECK(&cars[i])) { int e = dist_approx((cars[i].x >> 8) - plx(), (cars[i].y >> 8) - ply()); if (e < bd) { bd = e; b = i; } }
        if (b == slot || d < M(2)) return tap(KEY_R); }
    return walk_to(x, y, 1);
}
static u16 fight(Ped *const *t, int n, int hold)               /* the nearest of n enemies; hold: stay about here */
{
    Ped *b = 0; int bd = 1 << 30;
    for (int i = 0; i < n; i++) { Ped *p = t[i]; if (!p->active || p->down) continue; int d = dist_approx((p->x >> 8) - plx(), (p->y >> 8) - ply()) + (wall_between(plx(), ply(), p->x >> 8, p->y >> 8) ? M(25) : 0); if (d < bd) { bd = d; b = p; } }
    if (!b) return 0;
    int tx = b->x >> 8, ty = b->y >> 8, d = dist_approx(tx - plx(), ty - ply()), wall = wall_between(plx(), ply(), tx, ty);
    /* the best gun with rounds for this distance */
    int want = 0; static const u8 nearw[] = { 3, 2, 4, 1 }, farw[] = { 4, 2, 1, 3 }; const u8 *o = d < M(10) ? nearw : farw;
    for (int i = 0; i < 4 && !want; i++) if ((pl.owned >> (o[i] - 1) & 1) && pl.ammo[o[i]] > 0) want = o[i];
    if (pl.weapon != want && !(want && pl.weapon && pl.ammo[pl.weapon] > 0 && pl.weapon != W_ROCKET && fighting()) ) return tap(KEY_L);
    if (pl.weapon == W_ROCKET) return tap(KEY_L);
    int range = pl.weapon ? w_range[pl.weapon] * 3 / 4 : M(1.6);
    if (pl.weapon && range > M(20)) range = M(20);
    if (wall || d > range) { if (hold && d > M(30)) return 0; u16 k = walk_to(tx, ty, d > M(6)); if (!pl.weapon && d < M(4) && !wall) k = (k & ~KEY_B) | tap(KEY_A); return k; }
    int a = angdiff(iatan2(ty - ply(), tx - plx()), pl.head >> 8);
    if (iabs(a) > 400 && !fighting()) return head_for((pl.head >> 8) + a & 4095);
    u16 k = KEY_A; if (fighting()) k |= (frame_n / 40) & 1 ? KEY_LEFT : KEY_RIGHT;     /* sidestep while firing */
    if (!pl.weapon) { k = tap(KEY_A); if (d > M(1.4)) k |= KEY_UP; }
    return k;
}
static int hx, hy, hn;
static u16 evade(void)                                        /* lose the police: fast, far, off their line */
{
    if (pl.in_car < 0) { if (wanted) for (int i = 0; i < MAX_PEDS; i++) if (peds[i].active && !peds[i].down && peds[i].type == P_COP && peds[i].state == S_CHASE && dist_approx((peds[i].x >> 8) - plx(), (peds[i].y >> 8) - ply()) < M(9) && pl.weapon && wanted > 1) { Ped *t = &peds[i]; return fight(&t, 1, 0); } return get_car(-1); }
    if (--hn <= 0 || dist_approx(hx - plx(), hy - ply()) < M(40)) { hn = FPS * 40; for (int t = 0; t < 60; t++) { int a = R(4096), r = M(400 + R(500)); hx = plx() + (icos(a) * r >> 14); hy = ply() + (isin(a) * r >> 14); if (hx < 0 || hy < 0 || hx >= 49152 || hy >= 49152) continue; int si = nav_nearest_seg(hx, hy, 0); if (si < 0) continue; hx = nm_segs[si].mx; hy = nm_segs[si].my; int k; if (edge_of(hx, hy, &k) >= 0) break; } npath = 0; }
    return drive_to(hx, hy, 0, 0, 33);
}
static u16 foot_or_car(int x, int y, int foot_m)              /* get to (x, y) on foot in the end */
{
    int d = dist_approx(x - plx(), y - ply());
    if (pl.in_car >= 0) { if (cars[pl.in_car].dmg >= CAR_FIRE) return tap(KEY_R); return d < M(14) && !wall_between(plx(), ply(), x, y) || d < M(9) || (d < M(30) && iabs(cars[pl.in_car].speed) < Q8(M(1)) && stuck_n > 20) ? get_out() : drive_to(x, y, 1, 0, 0); }
    if (d < M(foot_m)) { u16 k = walk_to(x, y, 1); if (freach || d < M(6) || frame_n % 2700 < 900) return k; }
    if (d < M(foot_m) && !freach && fage == 0) { static int lf; if (frame_n - lf > 900) { lf = frame_n; printf("  .. no way on foot over %d m to %d,%d f%d ", d / 16, x / 16, y / 16, frame_n); where(); printf("\n"); } }
    return get_car(-1);
}
static u16 by_car(int x, int y, int stop) { if (pl.in_car < 0) return get_car(-1); if (cars[pl.in_car].dmg >= CAR_FIRE) return tap(KEY_R); return drive_to(x, y, stop, 0, 0); }

/* ---- playing */
static int choose;
static u16 heal(void)                                         /* a health pickup nearby when it is getting tight */
{
    if (pl.hp >= 45 || pl.in_car >= 0) return 0xffff;
    int b = -1, bd = M(45); for (int i = 0; i < MAX_PICKUPS; i++) if (pickups[i].avail && pickups[i].type == 2) { int d = dist_approx(pickups[i].x - plx(), pickups[i].y - ply()); if (d < bd) { bd = d; b = i; } }
    return b < 0 ? 0xffff : walk_to(pickups[b].x, pickups[b].y, 1);
}
static u16 on_step(void)
{
    const Step *s = cur_step(); if (!s) return 0;
    Car *mc = &cars[SLOT_MISSION]; int X = step_x, Y = step_y; if (!ssub) return 0;
    int in = pl.in_car, d = dist_approx(X - plx(), Y - ply()); u16 h;
    Ped *t[12]; int n = 0; for (int i = 0; i < 9; i++) if (peds[PED_MISSION0 + i].active && !peds[PED_MISSION0 + i].down && peds[PED_MISSION0 + i].type != P_CIV) t[n++] = &peds[PED_MISSION0 + i];
    int shooters = 0; for (int i = 0; i < n; i++) if (t[i]->state == S_CHASE && dist_approx((t[i]->x >> 8) - plx(), (t[i]->y >> 8) - ply()) < M(30)) shooters++;
    if (in >= 0 && cars[in].dmg >= CAR_FIRE) return tap(KEY_R);
    switch (s->op) {
    case OP_GO:
        if ((s->flags & F_LOSE) && wanted) return evade();
        if (s->flags & F_FOOT) return foot_or_car(X, Y, 60);
        if (s->flags & F_MCAR) return in == SLOT_MISSION ? drive_to(X, Y, 1, 0, 0) : in >= 0 ? get_out() : get_car(SLOT_MISSION);
        if (!(s->flags & F_CAR) && in < 0 && d < M(50)) return walk_to(X, Y, 1);
        return by_car(X, Y, 1);
    case OP_CAR: { int x = mc->x >> 8, y = mc->y >> 8, e = dist_approx(x - plx(), y - ply()); if (in >= 0) return e < M(14) ? get_out() : drive_to(x, y, 1, 0, 0); if (n && shooters && (pl.weapon || pl.owned) ) return fight(t, n, 0); return e < M(60) ? get_car(SLOT_MISSION) : get_car(-1); }
    case OP_DROP: if (in != SLOT_MISSION) { if (in >= 0) { return dist_approx((mc->x >> 8) - plx(), (mc->y >> 8) - ply()) < M(14) ? get_out() : drive_to(mc->x >> 8, mc->y >> 8, 1, 0, 0); } return get_car(SLOT_MISSION); }
        if ((s->flags & F_LOSE) && wanted) return evade(); return drive_to(X, Y, 1, 0, 0);
    case OP_KILL: case OP_BOSS: case OP_DEFEND: {
        if (s->op == OP_DEFEND && !n) return d > M(8) && in < 0 ? walk_to(X, Y, 0) : in >= 0 ? get_out() : 0;
        if (!n) return 0; int bd = 1 << 30; Ped *b = 0; for (int i = 0; i < n; i++) { int e = dist_approx((t[i]->x >> 8) - plx(), (t[i]->y >> 8) - ply()); if (e < bd) { bd = e; b = t[i]; } }
        if (in >= 0) return bd < M(26) || (s->op == OP_DEFEND) || shooters ? get_out() : drive_to(b->x >> 8, b->y >> 8, 1, 0, 0);
        if (bd > M(75)) return get_car(-1);
        if (pl.hp < 45 && (h = heal()) != 0xffff) return h; return fight(t, n, 0); }
    case OP_WRECK: {
        int b = -1, bd = 1 << 30; for (int k = 0; k < s->n && k < 3; k++) { Car *g = &cars[gang_slot[k]]; if (!g->active || IS_WRECK(g) || g->dmg >= CAR_FIRE) continue; int e = dist_approx((g->x >> 8) - plx(), (g->y >> 8) - ply()); if (e < bd) { bd = e; b = gang_slot[k]; } }
        int bx = b < 0 ? X : cars[b].x >> 8, by = b < 0 ? Y : cars[b].y >> 8;
        int gun = 0; for (int w = 1; w < NWEAP; w++) gun |= (pl.owned >> (w - 1) & 1) && pl.ammo[w] > 0;
        if (in >= 0) { if (!gun && b >= 0) return bd < M(25) ? drive_to(bx, by, 0, 1, 16) : drive_to(bx, by, 0, 0, 0); return dist_approx(bx - plx(), by - ply()) < M(28) ? get_out() : drive_to(bx, by, 1, 0, 0); }
        if (shooters && gun) return fight(t, n, 0);
        if (b < 0) return dist_approx(X - plx(), Y - ply()) < M(14) ? (n && gun ? fight(t, n, 0) : KEY_UP | KEY_B) : 0;
        if (!gun) return get_car(-1);
        if (bd > M(70)) return get_car(-1);
        if (bd < M(9) && bd > 0) { int a = angdiff(iatan2(ply() - by, plx() - bx), pl.head >> 8); return KEY_B | head_for((pl.head >> 8) + a & 4095); }
        int wt = 0; static const u8 cw[] = { 5, 4, 1, 2, 3 }; for (int i = 0; i < 5 && !wt; i++) if ((pl.owned >> (cw[i] - 1) & 1) && pl.ammo[cw[i]] > 0) wt = cw[i];
        if (pl.weapon != wt) return tap(KEY_L);
        if (wall_between(plx(), ply(), bx, by) || bd > (wt == 3 ? M(12) : M(20))) return walk_to(bx, by, 1);
        int a = angdiff(iatan2(by - ply(), bx - plx()), pl.head >> 8); return iabs(a) > 300 ? head_for((pl.head >> 8) + a & 4095) : KEY_A; }
    case OP_CHASE: case OP_HUNT: case OP_TAIL: {
        Car *g = mc; if (s->op == OP_HUNT) { int bd = 1 << 30; g = 0; for (int k = 0; k < s->n && k < 2; k++) { Car *q = &cars[gang_slot[k]]; if (!q->active || IS_WRECK(q)) continue; int e = dist_approx((q->x >> 8) - plx(), (q->y >> 8) - ply()) + (q->dmg >= CAR_FIRE ? M(500) : 0); if (e < bd) { bd = e; g = q; } }
            if (!g) return 0; if (s->flags & F_LOSE) { if (in < 0) return get_car(-1); if (--hn <= 0 || dist_approx(hx - plx(), hy - ply()) < M(40)) hn = 0; return evade(); } }
        int x = g->x >> 8, y = g->y >> 8, e = dist_approx(x - plx(), y - ply()); double gv = g->speed / 4096.;
        if (s->op == OP_TAIL) { if (in < 0) return get_car(-1); int v = (int)(gv + (e / 16. - 45) * .35); if (v < 0) v = 0; if (e < M(24)) v = 0; if (!v) return cars[in].speed > Q8(M(1)) ? KEY_B : 0; return drive_to(x, y, 0, 0, v > 30 ? 30 : v); }
        int gun = 0; for (int w = 1; w < 5; w++) gun |= (pl.owned >> (w - 1) & 1) && pl.ammo[w] > 0;
        if (s->op == OP_HUNT && gun && (e < M(32) || in < 0) && e < M(70)) {            /* stand and shoot them as they come */
            if (in >= 0) return get_out();
            if (g->dmg >= CAR_FIRE) { if (e < M(12)) { int a = angdiff(iatan2(ply() - y, plx() - x), pl.head >> 8); return KEY_B | head_for((pl.head >> 8) + a & 4095); } return 0; }
            int wt = 0; static const u8 cw[] = { 4, 3, 2, 1 }; for (int i = 0; i < 4 && !wt; i++) if ((pl.owned >> (cw[i] - 1) & 1) && pl.ammo[cw[i]] > 0) wt = cw[i];
            if (pl.weapon != wt) return tap(KEY_L); int a = angdiff(iatan2(y - ply(), x - plx()), pl.head >> 8);
            if (wall_between(plx(), ply(), x, y) || e > w_range[wt]) return walk_to(x, y, 1); return iabs(a) > 300 ? head_for((pl.head >> 8) + a & 4095) : KEY_A; }
        if (in < 0) return get_car(-1);
        int bail = s->op == OP_CHASE && (s->flags & F_BAIL), clear = !wall_between(plx(), ply(), x, y) && e < M(30);
        if (bail) { int v = (int)(gv + (e / 16. - 6.5) * 1.1); if (v < 0) v = 0; if (clear) return !v ? (cars[in].speed > Q8(M(1)) ? KEY_B : 0) : drive_to(x, y, 2, e < M(20), v > 36 ? 36 : v); return drive_to(x, y, 2, 0, 33); }
        return drive_to(x + (int)(icos(g->head >> 8) * gv * 4 / 16384), y + (int)(isin(g->head >> 8) * gv * 4 / 16384), clear ? 2 : 0, clear, 34); }
    case OP_HEAT: case OP_SURVIVE: return evade();
    case OP_SPOT: return d < M(1.2) && in < 0 ? 0 : foot_or_car(X, Y, 60);
    case OP_CHOICE: { Ped *p = &peds[PED_MISSION0]; int x = p->x >> 8, y = p->y >> 8; if (choose & s->n) return foot_or_car(x, y, 60);
        if (in >= 0) return dist_approx(x - plx(), y - ply()) < M(22) ? get_out() : drive_to(x, y, 1, 0, 0); return fight(&p, 1, 0); }
    case OP_FORK: { int ax = X, ay = Y; if (!(choose & s->n)) find_spot(s[1].x, s[1].y, MP_WALK, &ax, &ay); return foot_or_car(ax, ay, 60); }
    case OP_ROUNDS: return by_car(X, Y, (s->flags & F_CAR) ? 1 : 0);
    case OP_PICKUP: return by_car(X, Y, 1);
    }
    return 0;
}
static int go_home_i = -1;
static int lent;
static u16 to_job(int c)                                      /* between jobs: to story c's marker; a home first if it takes one */
{
    int id = chain_job(c); if (id < 0) return 0;
    if (wanted) return evade();
    if (job_cost(id) > pl.money && paid_job != id + 1) { printf("  $$ short: %s takes $%d, has $%d (played on as if earned)\n", mission_name(id), job_cost(id), pl.money); lent += job_cost(id) - pl.money; pl.money = job_cost(id); }
    if (job_cost(id) < 0 && !(life.homes & ~(1 << ROMANS_ROOM))) { const Shop *h = &shops[SAFE0 + 4]; avoid_doors = SAFE0 + 4 + 2; return foot_or_car(h->x, h->y, 60); }
    avoid_doors = 1;
    if (pl.hp < 60 && pl.in_car < 0) { u16 h = heal(); if (h != 0xffff) return h; }
    if (job_hold && dist_approx(open_job.x[c] - plx(), open_job.y[c] - ply()) < M(8)) { if (pl.in_car >= 0) return get_out(); static int ax, ay, at; if (frame_n - at > 200) { at = frame_n; for (int t = 0; t < 40; t++) { int a = R(4096); ax = open_job.x[c] + (icos(a) * M(9) >> 14); ay = open_job.y[c] + (isin(a) * M(9) >> 14); if (!world_point_blocked(ax, ay, M(1))) break; } } return walk_to(ax, ay, 0); }
    return foot_or_car(open_job.x[c], open_job.y[c], 60);
}
static u16 think1(int c);
static u16 think(int c)                                        /* on foot and running into something: go where there is room for a moment */
{
    static int ux, uy, un, go, gh; u16 k = think1(c);
    if (gstate != GS_PLAY || pl.in_car >= 0 || pl.dead_t > 0) { un = go = 0; return k; }
    if (go > 0) { go--; int a = angdiff(gh, pl.head >> 8); (void)a; return head_for(gh); }
    if (!(k & (KEY_UP | KEY_LEFT | KEY_RIGHT)) || (k & KEY_A) || dist_approx(plx() - ux, ply() - uy) > M(1.2)) { ux = plx(); uy = ply(); un = 0; return k; }
    if (++un > 75) { un = 0; go = 45; int s = R(8), best = 0; for (int i = 0; i < 8; i++) { int a = (s + i) * 512 & 4095, n = 0; while (n < 8 && !world_point_blocked(plx() + (icos(a) * M(1) * (n + 1) >> 14), ply() + (isin(a) * M(1) * (n + 1) >> 14), M(0.4))) n++; for (int q = 0; q < ncars; q++) if (cars[q].active) { int ox, oy; for (int m = 1; m <= n; m++) if (point_vs_car(&cars[q], plx() + (icos(a) * M(1) * m >> 14), ply() + (isin(a) * M(1) * m >> 14), M(0.4), &ox, &oy)) n = m - 1; } if (n > best) { best = n; gh = a; } } if (!best) gh = R(4096); }
    return k;
}
static u16 think1(int c)
{
    if (pl.dead_t > 0) return 0;
    if (gstate == GS_PLAY && pl.in_car >= 0 && cars[pl.in_car].dmg >= CAR_FIRE) return tap(KEY_R);
    if (gstate == GS_PLAY && pl.in_car < 0) for (int i = 0; i < ncars; i++) { const Car *b = &cars[i]; if (!b->active || IS_WRECK(b) || b->dmg < CAR_FIRE || dist_approx((b->x >> 8) - plx(), (b->y >> 8) - ply()) > M(9)) continue; int a = angdiff(iatan2(ply() - (b->y >> 8), plx() - (b->x >> 8)), pl.head >> 8); (void)a; return KEY_B | head_for(iatan2(ply() - (b->y >> 8), plx() - (b->x >> 8))); }
    if (gstate == GS_DIALOG) return frame_n % 24 == 0 ? KEY_A : 0;
    if (gstate == GS_SHOP) { const ShopItem *it[MAX_ITEMS]; int n = shop_menu(it); if (frame_n % 6) return 0; if (shops[shop_cur].type == SHOP_SAFE && !home_owned(shop_cur) && it[0]->price <= pl.money) return menu_sel ? KEY_UP : KEY_A; (void)n; return KEY_B; }
    if (gstate == GS_TITLE) return frame_n % 30 == 0 ? KEY_A : 0;
    if (gstate == GS_PAUSE || gstate == GS_MINI) return frame_n % 10 ? 0 : KEY_B;
    if (mstate == 1) { avoid_doors = 1; return on_step(); }
    return to_job(c);
}
int main(int ac, char **av)
{
    int seed = ac > 1 ? atoi(av[1]) : 1, all = ac > 3 && av[3][0] == 'a', from = ac > 4 ? atoi(av[4]) : 0, njobs = ac > 5 ? atoi(av[5]) : 999;
    choose = ac > 2 ? atoi(av[2]) : 0; pic = ac > 6 ? av[6] : 0; rs = seed * 7919 + 1; trace = getenv("TRACE") ? atoi(getenv("TRACE")) : 0; setvbuf(stdout, 0, _IOLBF, 0);
    { FILE *f = fopen("../build/doors.bin", "rb"); if (f) { fread(door_data, 1, 1 << 18, f); fclose(f); } }
    { extern unsigned char hull_data[]; FILE *hf = fopen("../build/hulls.bin", "rb"); if (hf) { fread(hull_data, 1, 1 << 20, hf); fclose(hf); } }
    { extern unsigned char parts_data[]; FILE *f = fopen("../build/parts.bin", "rb"); if (f) { fread(parts_data, 1, 1 << 20, f); fclose(f); } }
    { extern unsigned char dent_data[]; FILE *f = fopen("../build/dents.bin", "rb"); if (f) { fread(dent_data, 1, 1 << 20, f); fclose(f); } }
    { extern unsigned char mod_data[], spr_pack[]; FILE *f = fopen("../build/mods.bin", "rb"); if (f) { fread(mod_data, 1, 4 << 20, f); fclose(f); }
      f = fopen("../build/sprpack.bin", "rb"); fread(spr_pack, 1, 1 << 25, f); fclose(f); f = fopen("../build/textures.bin", "rb"); fread(tex_pixels, 1, sizeof tex_pixels, f); fclose(f); }
    palette_build(pal); memcpy(day_pal, pal, sizeof pal); palette_grade(day_pal); render_init(); game_init();
    for (int i = 0; i < seed * 13; i++) rnd();
    for (int i = 0; i < 60 * FPS && (gstate != GS_PLAY); i++) step(think(0));
    if (gstate != GS_PLAY) { printf("the game does not start\n"); return 1; }
    if (from) { prog[0] = (u8)from; life.homes |= from > 20 ? 1 << 4 : 0; life.last_home = from > 20 ? 4 : 2; pl.money = 3000; pl.owned = 15; for (int w = 1; w < 5; w++) pl.ammo[w] = 60; open_job.job[0] = 0;
        int x, y; story_marker(chain_job(0), &x, &y); int si = nav_nearest_seg(x, y, 1); Car *c = &cars[pl.in_car >= 0 ? pl.in_car : 0]; pl.x = c->x = Q8(nm_segs[si].mx); pl.y = c->y = Q8(nm_segs[si].my); g_hud.scene++; }
    if (getenv("SIDE")) {                        /* SIDE=chain,job: that side job alone, from its light (first job must be 57) */
        int sc = 0, sj = 0; sscanf(getenv("SIDE"), "%d,%d", &sc, &sj);
        for (int i = 1; i < NCHAINS; i++) prog[i] = i == sc ? sj : chains[i].n;
        int x, y; story_marker(chain_job(sc), &x, &y); int si = nav_nearest_seg(x, y, 1); Car *c = &cars[pl.in_car >= 0 ? pl.in_car : 0]; pl.x = c->x = Q8(nm_segs[si].mx); pl.y = c->y = Q8(nm_segs[si].my); g_hud.scene++;
    }
    int done = 0, hard = 0, t0 = frame_n;
    while (done < njobs) {
        int c = 0; if (all) { int open[NCHAINS], n = 0; for (int i = 0; i < NCHAINS; i++) if (chain_job(i) >= 0) open[n++] = i; if (!n) break; c = R(3) && chain_job(0) >= 0 ? 0 : open[R(n)]; } else if (chain_job(0) < 0) break;
        int id = chain_job(c), at = prog[c], tries = 0, tj = frame_n, wasin = 0, lp = -1, lpt = frame_n, ds = S.deaths + S.busts, trav = 0; double km = S.carm; char why[300] = ""; int m0 = pl.money;
        npath = 0;
        while (prog[c] == at) {
            step(think(c));
            if (mstate == 1 && !wasin) { wasin = 1; tries++; lpt = frame_n; if (!trav) trav = frame_n - tj; if (pic) shot(mission_name(mission)); }
            if (mstate != 1 && wasin && prog[c] == at) { wasin = 0; lpt = frame_n; lp = -1; snprintf(why + strlen(why), sizeof why - strlen(why), " (%s)", g_hud.big ? g_hud.big : "?"); if (pic) shot("failed"); }
            if (phase != lp) { lp = phase; lpt = frame_n; hn = 0; npath = 0; fgx = -1; stuck_n = back_n = 0; if (trace) { printf("   f%d ", frame_n); where(); printf("\n"); } }
            if (gstate == GS_PLAY && frame_n - lpt == FPS * 60 * 5) { glitch("five minutes on one step"); const Step *s = cur_step(); if (mstate && s) printf("     goal %d,%d (%d m) car dmg %d reach %d\n", step_x / 16, step_y / 16, dist_approx(step_x - plx(), step_y - ply()) / 16, pl.in_car >= 0 ? cars[pl.in_car].dmg : -1, freach); }
            if (frame_n - lpt > FPS * 60 * 9 || tries > GIVE_UP) {     /* give this one up */
                printf("  ** HARD: %s step %d\n", mission_name(id), phase); hard++; if (mstate == 1) { mission_fail("GIVEN UP"); } gstate = GS_PLAY; prog[c]++; open_job.job[c] = 0; wanted = heat = 0; break; }
        }
        for (int i = 0; i < 40; i++) step(think(c));
        done++;
        printf("%s %2d %-20s %d tr%s %4.1f min (way %.1f)  %5.1f km  lost %d  $%d -> $%d%s\n", c ? "s" : "m", at + 1, mission_name(id), tries, tries == 1 ? "y  " : "ies", (frame_n - tj) / 30. / 60, trav / 1800., (S.carm - km) / 1000, (int)(S.deaths + S.busts) - ds, m0, pl.money, why);
    }
    printf("== seed %d: %d jobs, %d hard, %d glitches, %.1f hours, %.0f km, %d deaths, %d busts, %d cars burnt, %.1f crashes a km, %.0f damage a km, detours %d, $%d, shots %d\n", seed, done, hard, glitches, (frame_n - t0) / 108000., S.carm / 1000, S.deaths, S.busts, S.fires, S.impacts / (S.carm / 1000 + .01), S.dmg / (S.carm / 1000 + .01), detour, pl.money, (int)st.shots);
    return 0;
}
