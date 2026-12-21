/* wall_test: drives the starter car into long building faces at different angles and speeds, holding the gas for 2 s,
   and prints the speed kept along the wall, the angle to the wall at the end (+ = pointing into it) and the
   distance covered along it. Build from src/ like mission_test; run from build/. */

#include "game.c"

unsigned char tex_pixels[1 << 24]; const unsigned char spr_pixels[1 << 25];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
static int clear_run(const NmBld *b, int e, int *sx, int *sy)
{   /* a strip 1..9 m in front of the face, with no other building or water in it */
    int f = (e + 1) & 3, ux = -b->ny[e], uy = b->nx[e];
    if ((b->x[f] - b->x[e]) * ux + (b->y[f] - b->y[e]) * uy < 0) { ux = -ux; uy = -uy; }
    for (int t = M(1); t < b->len[e] - M(1); t += M(1)) for (int o = M(1); o <= M(9); o += M(1)) {
        int x = b->x[e] + ((ux * t + b->nx[e] * o) >> 14), y = b->y[e] + ((uy * t + b->ny[e] * o) >> 14);
        if (world_point_blocked(x, y, 0)) return 0;
    }
    *sx = ux; *sy = uy; return 1;
}
int main(void)
{
    nm_init(); game_init();
    const int dt = 546, angs[] = { 10, 20, 30, 45, 60, 75, 90 }, sp[] = { 8, 18, 30 };
    printf("speed angle | kept m/s  end angle  along m  damage\n");
    for (int si = 0; si < 3; si++) for (int ai = 0; ai < 7; ai++) {
        double k = 0, ea = 0, al = 0, dm = 0; int n = 0;
        for (int i = 0; i < NM_N_BLDS && n < 24; i++) for (int e = 0; e < 4 && n < 24; e++) {
            const NmBld *b = &nm_blds[i]; int ux, uy;
            if (b->len[e] < M(36) || (b->flags & 2) || !clear_run(b, e, &ux, &uy)) continue;
            for (int dir = 0; dir < 2; dir++) {
                int vx = dir ? -ux : ux, vy = dir ? -uy : uy, f = dir ? (e + 1) & 3 : e;
                Car *c = &cars[0]; int m = c->model; memset(c, 0, sizeof *c); c->model = (u16)m; pl.in_car = 0; steer_q = 0; nitro = 0;
                int th = angs[ai] * 4096 / 360, cw = icos(th), sw = isin(th);
                int hx = (vx * cw - b->nx[e] * sw) >> 14, hy = (vy * cw - b->ny[e] * sw) >> 14;
                int sx = b->x[f] + ((vx * M(6) + b->nx[e] * M(3.2)) >> 14), sy = b->y[f] + ((vy * M(6) + b->ny[e] * M(3.2)) >> 14);
                c->x = Q8(sx); c->y = Q8(sy); c->head = Q8(iatan2(hy, hx)); c->vx = sp[si] * 16 * 256 / 16384. * hx; c->vy = sp[si] * 16 * 256 / 16384. * hy;
                for (int fr = 0; fr < 60; fr++) for (int q = 0; q < 2; q++) { drive(c, KEY_A, dt / 2); move_car(c, dt / 2);
                    int along = (((c->x >> 8) - sx) * vx + ((c->y >> 8) - sy) * vy) >> 14;
                    if (along > b->len[e] - M(9)) goto end; }
                end:;
                int a = c->head >> 8; double into = -(icos(a) * (double)b->nx[e] + isin(a) * (double)b->ny[e]), ln = icos(a) * (double)vx + isin(a) * (double)vy;
                k += (c->vx / 4096. * vx + c->vy / 4096. * vy) / 16384; ea += atan2(into, ln) * 57.3; dm += c->dmg;
                al += ((((c->x >> 8) - sx) * vx + ((c->y >> 8) - sy) * vy) >> 14) / 16.; n++;
            }
        }
        printf("%5d %5d | %7.1f %9.0f %9.1f %7.0f  (n=%d)\n", sp[si], angs[ai], k / n, ea / n, al / n, dm / n, n);
    }
    return 0;
}
