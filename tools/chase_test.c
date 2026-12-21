/* chase_test: how hard do the police press? A bot drives the player's car round the streets at a set speed with the
   wanted level held at 4 (or left to cool down in the escape test), over several seeded runs. Prints patrol cars within 40 and 80 m
   (mean), the share of time none is within 80 m, how often they are stuck, and the time the first takes to arrive.
   Build from src/ like mission_test; run from build/. */
#include <stdlib.h>
#include "game.c"
const unsigned char spr_pixels[1 << 25]; unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
static Car guide;                                  /* the bot's place on the road network */
static u16 bot(int vmax)
{
    Car *c = &cars[pl.in_car]; guide.x = c->x; guide.y = c->y; guide.head = c->head;
    int dx = guide.tx - (c->x >> 8), dy = guide.ty - (c->y >> 8);
    static int stuck, back;
    if (dist_approx(dx, dy) > M(150)) nav_rejoin(&guide);
    if (dist_approx(dx, dy) < M(7)) { nav_advance(&guide); dx = guide.tx - (c->x >> 8); dy = guide.ty - (c->y >> 8); }
    int d = angdiff(iatan2(dy, dx), c->head >> 8); u16 k = 0;
    if (back > 0) { back--; return KEY_B | (d > 0 ? KEY_RIGHT : KEY_LEFT); }
    if (iabs(c->speed) < Q8(M(1)) && ++stuck > 40) { stuck = 0; back = 35; nav_rejoin(&guide); }
    if (d > 40) k |= KEY_LEFT; else if (d < -40) k |= KEY_RIGHT;
    int v = iabs(d) > 250 ? M(9) : vmax;
    if (dist_approx(dx, dy) < M(25) && v > M(14)) v = M(14);
    if (c->speed < Q8(v)) k |= KEY_A; else if (c->speed > Q8(v + M(4))) k |= KEY_B;
    return k;
}
int main(int ac, char **av)
{
    int runs = ac > 1 ? atoi(av[1]) : 12;
    int estar = ac > 2 ? atoi(av[2]) : 4; double n40 = 0, n80 = 0, none = 0, stuck = 0, npol = 0, arr = 0, foot = 0, esc = 0, hits = 0, fr = 0; int narr = 0, escn = 0, footn = 0;
    static Camera cam; static Sprite out[MAX_SPRITES]; int no;
    for (int r = 0; r < runs; r++) for (int mode = 0; mode < 3; mode++) {      /* 0 pressure, 1 on foot, 2 escape */
        nm_init(); game_init(); g_hud.dlg_all = 1;
        for (int i = 0; i < 200; i++) game_update(i % 10 == 0 ? (i == 0 ? KEY_START : KEY_A) : 0, 546);
        gstate = GS_PLAY; cut_on = 0;
        for (int i = 0; i < 500 + r * 97; i++) rnd();
        memset(&guide, 0, sizeof guide); 
        for (int t = 0; t < 50; t++) { spawn_traffic_near(&guide); if (guide.active) break; }
        Car *pc = &cars[pl.in_car]; pc->x = guide.x; pc->y = guide.y; pc->head = guide.head; cam_ang = pc->head;
        if (mode == 1) { pl.x = pc->x; pl.y = pc->y; pl.in_car = -1; }
        heat = 60; wanted = mode == 2 ? estar : 4; heat = heat_star[wanted]; lost_t = wanted_cool = 0; int first = -1, frames = mode == 2 ? 30 * 120 : 30 * 60, hp = 0;
        for (int f = 0; f < frames; f++) {
            u16 k = mode == 1 ? 0 : bot(mode == 2 ? M(32) : M(20));
            pl.hp = 100; pl.dead_t = 0; pl.arrest_t = 0; if (pl.in_car >= 0) cars[pl.in_car].dmg = 0;
            if (mode < 2) { wanted = 4; heat = 60; wanted_cool = lost_t = 0; }
            int w0 = wanted, wc = wanted_cool, lt = lost_t; game_update(k, 546);
            if (mode == 2 && wanted > w0) { wanted = w0; heat = heat_star[w0]; wanted_cool = wc; lost_t = lt; }   /* the bot's accidents don't count: this measures the chase itself */
            if (mode == 2) heat = heat_star[wanted];
            game_build_scene(&cam, out, &no);
            if (gstate != GS_PLAY) gstate = GS_PLAY;
            int a = 0, b = 0;
            for (int i = 0; i < NPOLICE; i++) {
                Car *c = &cars[SLOT_POLICE0 + i]; if (!c->active || !c->police || c->ai != AI_POLICE) continue;
                int d = dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply());
                a += d < M(40); b += d < M(80); if (mode == 0) { npol++; stuck += iabs(c->speed) < Q8(M(1.5)) || c->rev > 0; }
            }
            if (first < 0 && a) first = f;
            if (mode == 0) { fr++; n40 += a; n80 += b; none += !b; }
            if (mode == 1 && f == frames - 1 ) { foot += (first < 0 ? frames : first) / 30.; footn++; }
            if (mode == 2 && wanted == 0) { esc += f / 30.; escn++; break; }
        }
        if (mode == 0) { arr += (first < 0 ? frames : first) / 30.; narr++; }
    }
    printf("driving, 4 stars: patrol cars within 40 m %.2f, 80 m %.2f; nobody within 80 m %.0f%% of the time; chasing cars %.1f, stuck %.0f%%; first arrives after %.0f s\n",
           n40 / fr, n80 / fr, 100 * none / fr, npol / fr, 100 * stuck / (npol + 1), arr / narr);
    printf("on foot, 4 stars: first within 40 m after %.0f s\nescape at speed: %d of %d got away, %.0f s on average\n", foot / footn, escn, runs, escn ? esc / escn : 0);
    return 0;
}
