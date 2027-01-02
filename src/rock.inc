/* How cars lean (v3.22): out of a bend, forwards when braking. Each car near you is a weight on springs: it follows the forces a little late, swings past and
   settles. What shows of it from where the camera is goes into Car.lean, and from there into Sprite.mods (SPR_LEANS); lean.inc draws it. */
#define NROCK 8
#define LEAN_BITS(t) (u8)(((t) & 7) | ((t) & 24) << 3)      /* -15..15 steps of 10/1024 (0.56 degrees), to the right as you see it */
EWRAM_BSS static struct { s8 car; u8 soft; s16 speed; int head; int r, vr, p, vp; } rock[NROCK];      /* car + 1; speed 1/16 m/s; lean to its right and nose down, and how fast: 1/256 step (a second) */
#define ROCK_ROM __attribute__((noinline, section(".romcode")))
ROCK_ROM static void rock_spring(int *a, int *v, int to, int ms)      /* 1.6 times a second, and dampers as good as a real car's: past it once, a little, and still */
{
    *v += (((to - *a) * 100 - *v * 10) >> 5) * ms >> 5;
    const int x = *a + (*v * ms >> 10); *a = clampi(x, -24 * 256, 24 * 256);
}
ROCK_ROM static void rock_add(int i)
{
    const Car *c = &cars[i]; int k = 0, f = -1;
    if (!c->active || c->lean == 0x80 || (c->ai == AI_NONE && i != pl.in_car && !(c->speed | c->kx | c->ky)) || IS_WRECK(c)) return;
    while (k < NROCK && rock[k].car != i + 1) { if (!rock[k].car) f = k; k++; }
    if (k < NROCK || f < 0 || dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) > M(22)) return;
    const int set = car_set_of(c->model); if (set < 0) return;
    rock[f].car = (s8)(i + 1); rock[f].speed = (s16)(c->speed >> 8); rock[f].head = c->head; rock[f].r = rock[f].vr = rock[f].p = rock[f].vp = 0;
    int s = ((car_lamps[set][4] - 19) * 3 + (13 - handling[set].glo) * 4 + 33) >> 3;      /* as real ones at the limit of their grip (owner: "realistic, not exaggerated"): sports cars under 3 degrees, sedans 4, vans and old ones 5.5 */
    const int work = c->mods >> 10 & 3; if (work) s = s * (work == 1 ? 9 : 12) >> 4;
    rock[f].soft = (u8)clampi(s, 3, 10);
}
ROCK_ROM static void rock_turn(int dt)
{
    const int ms = clampi(dt * 1024 / TICKS, 1, 60), per = 65536 / ms;
    EWRAM_BSS static int look;
    if (pl.in_car >= 0) rock_add(pl.in_car);
    for (int n = 0; n < 2 && n_near; n++) { if (++look >= n_near) look = 0; rock_add(near_cars[look]); }      /* the others are found in turn */
    for (int k = 0; k < NROCK; k++) if (rock[k].car) {
        const int i = rock[k].car - 1; Car *c = &cars[i];
        if (!c->active || IS_WRECK(c) || (((frame_no + k) & 15) == 0 && dist_approx((c->x >> 8) - plx(), (c->y >> 8) - ply()) > M(26))) { rock[k].car = 0; c->lean = 0; continue; }
        const int v = c->speed >> 8, turn = ((c->head - rock[k].head + Q8(2048)) & (Q8(4096) - 1)) - Q8(2048), most = rock[k].soft * 256;
        const int side = ((turn >> 4) * v >> 6) * (per >> 4) * 26 >> 14, ahead = (v - rock[k].speed) * per >> 6;      /* to the left and forward, 1/16 m/s^2 */
        rock[k].head = c->head; rock[k].speed = (s16)v;
        if (!(side | ahead | rock[k].r | rock[k].vr | rock[k].p | rock[k].vp)) continue;
        const int r = most * clampi(side, -144, 144) * 7 >> 10, p = -700 * clampi(ahead, -144, 72) * 7 >> 10;      /* 144: 0.9 g */
        rock_spring(&rock[k].r, &rock[k].vr, r, ms); rock_spring(&rock[k].p, &rock[k].vp, p, ms);
        if (!side && !ahead && iabs(rock[k].r) + iabs(rock[k].p) < 40 && iabs(rock[k].vr) + iabs(rock[k].vp) < 200) rock[k].r = rock[k].vr = rock[k].p = rock[k].vp = 0;
    }
}
/* what the camera sees of it. a: the angle your own car is seen at, if the camera follows it */
#ifdef HOST
int rock_test = 99;                                 /* (pictures of leaning cars: every one this far) */
#endif
ROCK_ROM static void rock_scene(const Camera *cam, int chase, int a)
{
#ifdef HOST
    if (rock_test != 99) for (int i = 0; i < MAX_CARS; i++) cars[i].lean = LEAN_BITS(rock_test);
#endif
    for (int k = 0; k < NROCK; k++) if (rock[k].car) {
        const int i = rock[k].car - 1; const Car *c = &cars[i]; int t = 0;
        if (iabs(rock[k].r) + iabs(rock[k].p) > 200) {
            const int rel = ((c->head >> 8) - (chase && i == pl.in_car ? a : iatan2((c->y >> 8) - cam->y, (c->x >> 8) - cam->x))) & 4095;
            t = clampi((((rock[k].r * icos(rel) - rock[k].p * isin(rel)) >> 14) + 128) >> 8, -15, 15);
            if (iabs(t) * 4 < dist_approx((c->x >> 8) - cam->x, (c->y >> 8) - cam->y) / M(1)) t = 0;      /* not a pixel */
        }
        cars[i].lean = LEAN_BITS(t);
    }
}
