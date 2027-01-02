#ifndef FLIP_SCENE
/* Cars that tip over (v3.22, owner: "cars should also be able to be flipped over and onto their sides if struck hard enough"). A car that gets a hard enough
   knock from the side trips over its own wheels: from then on it is a body of six corners (wheels, waist, roof) that turns about its length, falls, hits
   the road with them, rubs and comes to rest on its wheels, on a side or on its roof. tumble.inc draws it. Lengths 1/1024 m, speeds 1/1024 m/s, to the left
   and up; turns 1/1024 rad/s, to its right. */
#define NTIP 4                                      /* tumble.inc HULLS */
EWRAM_BSS static struct { u8 car, was, crush, still, hint; s16 model; int set, half, zc, waist, roof, top, kk, roll, w, y, vy, along, side, x0, y0, t; } tip[NTIP];      /* car + 1; was: its driver; roll 1/256 of 1/4096 turn */
EWRAM_BSS static int tip_keys;
ROCK_ROM static int tip_of(const Car *c) { const int i = (int)(c - cars) + 1; for (int k = 0; k < NTIP; k++) if (tip[k].car == i) return k; return -1; }
ROCK_ROM static void tip_end(int k)
{
    Car *c = &cars[tip[k].car - 1];
    if (c->lean == TIPPED) c->lean = 0;
    tip[k].car = 0; hull_drop(k);
}
/* it starts to turn at w, and jumps up at vy. 0: this one never does */
ROCK_ROM static int tip_start(Car *c, int w, int vy)
{
    const int i = (int)(c - cars), set = car_set_of(c->model); int k = tip_of(c);
    if (k < 0) {
        if (set < 0 || !hull_can(set) || i == SLOT_MISSION || (mstate == 1 && i >= SLOT_RIVAL0 && i < SLOT_MISSION) || (getin.on && getin.car == i)) return 0;      /* (jobs count on theirs) */
        int far = M(30);
        for (int j = 0; j < NTIP; j++) {                                         /* a free place, or that of one far behind you */
            if (!tip[j].car) { k = j; break; }
            const Car *o = &cars[tip[j].car - 1]; const int d = dist_approx((o->x >> 8) - plx(), (o->y >> 8) - ply());
            if (d > far && out_of_view(o->x >> 8, o->y >> 8)) { far = d; k = j; }
        }
        if (k < 0) return 0;
        if (tip[k].car) { cars[tip[k].car - 1].active = 0; tip_end(k); }
        for (int j = 0; j < NROCK; j++) if (rock[j].car == i + 1) rock[j].car = 0;
        int s[4]; hull_shape(set, s); hull_drop(k);
        tip[k].set = set; tip[k].half = s[0] * 15; tip[k].waist = s[1] * 16; tip[k].roof = s[2] * 16; tip[k].top = s[3] * 16; tip[k].zc = s[3] * 27 >> 2;
        tip[k].kk = (1 << 20) * 12 / ((4 * s[0] * s[0] + s[3] * s[3]) >> 2); tip[k].roll = 0; tip[k].y = tip[k].zc; tip[k].vy = 0; tip[k].w = 0;
        tip[k].model = (s16)c->model; tip[k].crush = 0; tip[k].was = c->ai; tip[k].t = 0; tip[k].hint = 0;
        tip[k].x0 = c->x; tip[k].y0 = c->y;
        tip[k].car = (u8)(i + 1); c->lean = TIPPED;
        if (i != pl.in_car) c->ai = AI_NONE;
    }
    tip[k].w += w; tip[k].vy += vy; tip[k].still = 0; c->brk |= CAR_AWAKE;
    return 1;
}
/* a knock of dv (1/256 unit/s) toward (nx, ny) / 1024: enough to turn it over? */
ROCK_ROM static void tip_hit(Car *c, int nx, int ny, int dv)
{
    const int a = c->head >> 8, side = (dv >> 6) * ((ny * icos(a) - nx * isin(a)) >> 14) >> 6, set = car_set_of(c->model);      /* to its left, 1/1024 m/s: the part along the car only shakes it */
    if (set < 0 || !hull_can(set)) return;
    if (IS_TIPPED(c)) { const int k = tip_of(c); if (k >= 0 && iabs(side) > 1500) tip_start(c, -side / 3, iabs(side) >> 3); return; }
    int s[4]; hull_shape(set, s);
    const int half = s[0] * 15, zc = s[3] * 27 >> 2, steady = half * 64 / zc;    /* a wide low car needs more */
    int need = 110 * steady * (is_player_car(c) ? 5 : 4) / 4;                    /* sedan 1.4: 9.6 m/s, a van 7.5, a sports car 13 */
    if (iabs(side) < need) return;
    const int r2 = (half * half + zc * zc) >> 10, up = isqrt((u32)(r2 << 10)) - zc, kk = (4 * s[0] * s[0] + s[3] * s[3]) / 48;      /* 1/1024 m^2 */
    int w = isqrt((u32)(2 * 10045 * up / (r2 + kk) << 10));               /* just enough to get it past its edge */
    w = w * (256 + (iabs(side) - need) * 200 / need + (int)(rnd() & 31)) >> 8;
    if (w > 9 * 1024) w = 9 * 1024;
    tip_start(c, side > 0 ? -w : w, w * (half >> 5) >> 6);
}
/* an explosion at (x, y), d away. own: the car that blew up */
ROCK_ROM static void tip_blast(Car *c, int x, int y, int d, int own)
{
    if (own) { const int w = 2200 + (int)(rnd() & 2047); tip_start(c, rnd() & 1 ? w : -w, 4600 + (int)(rnd() & 1023)); return; }
    if (d > M(6)) return;
    const int a = c->head >> 8, left = ((c->y >> 8) - y) * icos(a) - ((c->x >> 8) - x) * isin(a), w = (M(7) - d) * 50;
    tip_start(c, left > 0 ? -w : w, (M(7) - d) * 42);
}
ROCK_ROM static void tip_step(int k)                 /* 1/64 s */
{
    const int H = 64; int mu = 400, hard = 0, touch = 0;
    tip[k].vy -= 10045 / H;
    tip[k].y += tip[k].vy / H;
    tip[k].roll += tip[k].w * 163 / 64;
    const int a = tip[k].roll >> 8, c = icos(a), s = isin(a), squash = 16 - tip[k].crush; int deepest = 0;
    for (int i = 0; i < 6; i++) {
        const int z0 = (i < 2 ? 0 : i < 4 ? tip[k].waist : tip[k].waist + ((tip[k].top - tip[k].waist) * squash >> 4)) - tip[k].zc, h0 = i < 4 ? tip[k].half : tip[k].roof, y0 = i & 1 ? -h0 : h0;
        const int y = (y0 * c - z0 * s) >> 14, z = (y0 * s + z0 * c) >> 14, pen = -(tip[k].y + z);
        if (pen < 0) continue;
        touch |= 1 << i;
        if (pen > deepest) deepest = pen;
        const int vz = tip[k].vy + (y * tip[k].w >> 10), vs = tip[k].side - (z * tip[k].w >> 10);
        if (vz >= 0) continue;
        const int kk = tip[k].kk;
        int jn = -vz * (vz < -700 ? 1180 : 1024) / (1024 + ((y * y >> 10) * kk >> 10)), jt = -vs * 1024 / (1024 + ((z * z >> 10) * kk >> 10)), most = jn * (i < 2 ? 900 : mu) >> 10;
        jt = clampi(jt, -most, most);
        tip[k].vy += jn; tip[k].side += jt; tip[k].w += ((y * jn - z * jt) >> 10) * kk >> 10;
        if (-vz > hard) hard = -vz;
        if (i >= 2 && vz < -900) { const int q = iabs(tip[k].w) >> 9; tip[k].w = tip[k].w * (i > 3 || q > 12 ? 13 : 1 + q) >> 4; }    /* sheet metal gives way: a good part of the swing goes into it */
        if (i >= 4 && vz < -1800 && tip[k].crush < 6) { const int q = tip[k].crush + (-vz >> 10); tip[k].crush = (u8)(q > 6 ? 6 : q); }
    }
    tip[k].y += deepest * 3 >> 2;
    if (touch) {
        tip[k].w -= tip[k].w >> 5;
        const int drag = touch & ~3 ? 6000 / H : 9000 / H;                       /* it slides to a stop: sheet metal, or wheels that stand still */
        tip[k].along = iabs(tip[k].along) <= drag ? 0 : tip[k].along - (tip[k].along < 0 ? -drag : drag);
    }
    Car *car = &cars[tip[k].car - 1];
    if (hard > 1500) {
        const int d = dist_approx((car->x >> 8) - plx(), (car->y >> 8) - ply()), v = clampi(hard >> 6, 0, 64) * (d < M(12) ? 4 : d < M(40) ? 2 : d < M(80) ? 1 : 0) >> 2;
        if (v > g_snd.crash) g_snd.crash = v;
        if (!IS_WRECK(car) && hard > 2500) car_damage(car, hard >> 7, is_player_car(car));
    }
    if (touch && iabs(tip[k].w) < 260 && iabs(tip[k].vy) < 260 && iabs(tip[k].side) < 200 && !tip[k].along) { if (tip[k].still < 24) tip[k].still++; } else tip[k].still = 0;
}
ROCK_ROM static void tip_turn(int dt)
{
    for (int k = 0; k < NTIP; k++) if (tip[k].car) {
        const int i = tip[k].car - 1, mine = i == pl.in_car; Car *c = &cars[i];
        if (!c->active || c->lean != TIPPED || c->model != tip[k].model || dist_approx((c->x - tip[k].x0) >> 8, (c->y - tip[k].y0) >> 8) > M(6)) { tip_end(k); continue; }      /* (gone, or another car by now) */
        tip[k].x0 = c->x; tip[k].y0 = c->y;
        /* how it moves over the ground, after the walls and the other cars had their say */
        const int a = c->head >> 8, ca = icos(a), sa = isin(a); int vx, vy; car_vel(c, &vx, &vy);
        const int was = tip[k].along | tip[k].side;
        int along = ((vx >> 4) * ca + (vy >> 4) * sa) >> 12, side = ((vy >> 4) * ca - (vx >> 4) * sa) >> 12;      /* q8 units/s: 4 to a 1/1024 m/s */
        if (!mine) side += side * (dt >> 3) * 6 / (TICKS >> 3) * 9 >> 3;         /* (the knock the others get dies off quickly) */
        if (tip[k].still < 24 || along | side) {
            tip[k].along = along; tip[k].side = side;
        } else if (!was) { tip[k].along = tip[k].side = 0; }
        /* once it lies still you can roll it back onto its wheels: hold the steering to that side */
        int push = 0; const int lies = (tip[k].roll >> 8) & 4095;
        if (mine && tip[k].hint && tip_keys & (KEY_LEFT | KEY_RIGHT) && c->dmg < CAR_FIRE && lies > 500 && lies < 3596) { push = tip_keys & KEY_LEFT ? -1 : 1; tip[k].still = 0; }
        if (tip[k].still < 24) {
            tip[k].t += dt;
            for (int n = 0; tip[k].t >= TICKS / 64 && n < 6; n++) { tip[k].t -= TICKS / 64; if (push && tip[k].w * push < 1900) tip[k].w += push * 360; tip_step(k); }
            if (tip[k].t > TICKS / 64) tip[k].t = 0;
            const int roll = (tip[k].roll >> 8) & 4095, flat = roll < 90 || roll > 4006;
            if (flat && tip[k].still > 3) {                                      /* back on its wheels: a car again */
                const int who = tip[k].was; tip_end(k);
                if (!mine && !IS_WRECK(c) && c->dmg < CAR_FIRE && c->ai == AI_NONE) {
                    if (who == AI_TRAFFIC) { c->ai = AI_TRAFFIC; c->wait = 1; c->flee = 0; c->rev = 0; traffic_rejoin(c); }
                    else if (who == AI_POLICE && c->crew) c->ai = AI_POLICE;
                    else if (who == AI_RIVAL) c->ai = AI_RIVAL;
                }
                continue;
            }
            if (tip[k].still == 24) {                                            /* there it lies: whoever is in it climbs out */
                tip[k].w = tip[k].vy = tip[k].side = tip[k].along = 0;
                if (!mine && !IS_WRECK(c) && c->dmg < CAR_FIRE) {
                    if (tip[k].was == AI_TRAFFIC) eject_driver(c, 0, 0, 0);
                    else if (c->police && c->crew) crew_exit(c);
                }
                tip[k].was = AI_NONE;
                if (mine && !tip[k].hint) { tip[k].hint = 1; msg("STEER TO ROLL IT BACK", "OR GET OUT (R)", 3); }
            }
        }
        /* and on with it */
        along = tip[k].along; side = tip[k].side;
        const int mx = (along * ca - side * sa) >> 12, my = (along * sa + side * ca) >> 12;
        if (mine) { c->vx = mx; c->vy = my; c->speed = along * 4; }
        else { c->speed = along * 4; c->kx = (-side * sa) >> 12; c->ky = (side * ca) >> 12; }
        if (along | side) c->brk |= CAR_AWAKE;
    }
}
#else                                               /* the second part, where the scene is built (game.c) */
EWRAM_BSS static int tip_chase;
/* car i is in view, d away in the direction view (scene.s) */
ROCK_ROM SHARED void tip_scene(int i, int d)
{
    Car *c = &cars[i]; const int k = tip_of(c); if (k < 0) { c->lean = 0; return; }
    const int subject = tip_chase && i == pl.in_car, set = tip[k].set;
    int away = subject ? cam_dist : d; if (away < M(5.75)) away = M(5.75);
    const int view = iatan2((c->y >> 8) - cm->y, (c->x >> 8) - cm->x);
    const HullView v = { .set = (s16)set, .look = (s16)(c->mods & 15), .rel = (s16)(((c->head >> 8) - (subject ? cam_ang >> 8 : view)) & 4095), .roll = (s16)((tip[k].roll >> 8) & 4095), .mid = (s16)(tip[k].y >> 4), .far = (s16)(away > M(26) ? 26 * 64 : away * 4), .crush = tip[k].crush };
    const int moving = tip[k].still < 24, ok = hull_show(k, &v, moving ? 2600 : 1400);
    const int frame = CAR_COUPE_BLUE + set * CAR_SET_FRAMES + (ok ? 66 + 8 : 33 + 16);
    int mods, f = frame;
    if (ok) mods = TIPPED << 8 | k;
    else {                                                                        /* no picture of it yet: as it was, leaning as far as it can */
        f = car_frame(CAR_COUPE_BLUE + set * CAR_SET_FRAMES, elev_level(subject ? cam_dist : d), v.rel);
        const int r = (((tip[k].roll >> 8) + 2048) & 4095) - 2048, t = (r * 10 >> 6) * icos(v.rel) >> 14;
        mods = (c->mods & 255) | LEAN_BITS(clampi(t, -15, 15)) << 8;
        f = car_view(i, f, mods & 255);
    }
    SCENE_MODS(mods);
    if (subject) push_subject(f, 0); else push(c->x >> 8, c->y >> 8, f);
    SCENE_MODS(0);
}
#endif
