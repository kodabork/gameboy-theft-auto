#include "game.c"
const unsigned char spr_pixels[1 << 25];
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
static void tick(int n, u16 keys) { for (int i = 0; i < n; i++) game_update(keys, TICKS / 20); }
/* teleport the player (and car) to x, y; traffic standing right there is moved off first, since a
   teleport on top of a car (a thing no player can do) shoves the player's car into whoever is waiting */
static void go(int x, int y) {
    for (int i = SLOT_TRAFFIC0; i < SLOT_TRAFFIC0 + NTRAFFIC; i++) { Car *c = &cars[i]; if (c->active && c->ai == AI_TRAFFIC && i != pl.in_car && i != crim_car && dist_approx((c->x >> 8) - x, (c->y >> 8) - y) < M(10)) c->active = 0; }
    if (pl.in_car >= 0) { Car *c = &cars[pl.in_car]; c->x = Q8(x); c->y = Q8(y); c->vx = c->vy = 0; c->speed = 0; } pl.x = Q8(x); pl.y = Q8(y); }
static void skip_dialog(void) { for (int k = 0; k < 12 && gstate == GS_DIALOG; k++) { tick(1, KEY_A); tick(1, 0); } }
static void kill_all(int k0, int k1) { for (int k = k0; k < k1; k++) { Ped *p = &peds[PED_MISSION0 + k]; if (p->active) { p->down = 1; p->timer = 30 * 256; } } }
static int bad, rounds_m;
static void on_foot(void) { if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; } }
/* play the job that is running to its end, cheating through each step; 1 = passed */
static int solve(int m)
{
    int before_all = bad;
    if (m < NACT1) {
        Car *mc = &cars[SLOT_MISSION];
        switch (m) {
        case 0: pl.in_car = SLOT_MISSION; go(garage_x, garage_y); tick(3, 0); break;
        case 1: go(dock_x, dock_y); tick(2, 0); if (phase != 1 || wanted < 1) printf("m1: pickup failed\n"); wanted = 0; go(club_x, club_y); tick(2, 0); break;
        case 2: kill_all(0, 1); tick(2, 0); break;
        case 3: for (int k = 0; k < 3; k++) { car_damage(&cars[gang_slot[k]], 1000, 1); } tick(20 * 7, 0); break;
        case 4: kill_all(0, 2); tick(2, 0); if (phase != 1 || wanted != 3) printf("m4: heat not on\n"); wanted = 0; tick(2, 0); break;
        case 5: pl.in_car = SLOT_MISSION; go(drop_x, drop_y); tick(3, 0); break;
        case 6: kill_all(0, 3); tick(2, 0); if (phase != 1) printf("m6: phase stuck\n"); wanted = 0; go(safe_x, safe_y); tick(2, 0); break;
        case 7: car_damage(mc, 1000, 1); tick(20 * 7, 0); break;
        case 8: kill_all(0, 1); tick(2, 0); break;
        }
    } else for (int guard = 0; mstate == 1 && mission == m && guard < 200; guard++) {
            if (gstate == GS_DIALOG) { skip_dialog(); continue; }
            if (gstate == GS_SHOP) { gstate = GS_PLAY; shop_away = 0; continue; }   /* a teleport onto a doorstep */
            const Step *st = cur_step();
            int before = phase;
            if (ssub == 0) tick(1, 0);                        /* let the step set itself up */
            if (mstate != 1 || phase != before || gstate != GS_PLAY) continue;
            int X = step_x, Y = step_y;          /* where the step put itself (set up on its first frame) */
            Car *mc = &cars[SLOT_MISSION];
            wanted = 0; pl.hp = 100;
            switch (st->op) {
            case OP_GO: case OP_PICKUP:
                if (st->flags & F_FOOT) { if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; } }
                else if (st->flags & F_MCAR) pl.in_car = SLOT_MISSION;
                else if (st->op == OP_PICKUP || (st->flags & F_CAR)) {
                    if (pl.in_car < 0) { park_car(SLOT_PARKED0, CAR_SEDAN_BLUE, X, Y, 0, 0); pl.in_car = SLOT_PARKED0; }
                }
                go(X, Y); tick(3, 0); break;
            case OP_CAR: pl.in_car = SLOT_MISSION; tick(2, 0); break;
            case OP_DROP: pl.in_car = SLOT_MISSION; go(X, Y); tick(3, 0); break;
            case OP_KILL: case OP_BOSS: kill_all(0, 9); tick(2, 0); break;
            case OP_WRECK: for (int k = 0; k < 3; k++) car_damage(&cars[gang_slot[k]], 1000, 1); tick(20 * 7, 0); break;
            case OP_CHASE: if (st->flags & F_BAIL) { go((mc->x >> 8) - M(8), mc->y >> 8); spress = 5 * TICKS; tick(2, 0); } else { car_damage(mc, 1000, 1); tick(20 * 7, 0); } break;
            case OP_TAIL: stimer = st->t * TICKS; go((mc->x >> 8) - M(30), mc->y >> 8); tick(1, 0); break;
            case OP_DEFEND: kill_all(0, 3); tick(2, 0); break;
            case OP_HUNT: for (int k = 0; k < 2; k++) car_damage(&cars[gang_slot[k]], 1000, 1); tick(20 * 7, 0); break;
            case OP_HEAT: tick(2, 0); break;
            case OP_SURVIVE: for (int k = 0; k < st->t * 20 + 10 && phase == before; k++) { pl.hp = 100; tick(1, 0); } break;
            case OP_SPOT: if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; } go(X, Y); tick(50, 0); break;
            case OP_CHOICE: if (st->n == 4) { go(peds[PED_MISSION0].x >> 8, peds[PED_MISSION0].y >> 8); tick(3, 0); } else { peds[PED_MISSION0].down = 1; tick(2, 0); } break;
            case OP_ROUNDS:
                if (pl.in_car < 0) { park_car(SLOT_PARKED0, CAR_SEDAN_BLUE, plx(), ply(), 0, 0); pl.in_car = SLOT_PARKED0; tick(1, 0); }
                if (time_left <= 0 || dist_approx(X - plx(), Y - ply()) < M(90)) { printf("  bad stop %d: %d m, %d s\n", scount, dist_approx(X - plx(), Y - ply()) / 16, time_left / TICKS); bad++; }
                rounds_m += dist_approx(X - plx(), Y - ply()) / 16;
                go(step_x, step_y); tick(1, 0); break;
            default: tick(1, 0); break;
            }
            if (pl.dead_t > 0) { pl.dead_t = 0; pl.hp = 100; }
    }
    for (int k = 0; k < 3 && gstate == GS_DIALOG; k++) skip_dialog();
    if (pl.dead_t > 0) { pl.dead_t = 0; pl.hp = 100; }
    return mstate == 0 && g_hud.big_img != 4 && bad == before_all;
}
static int short_of, lent;
/* walk to story c's marker, pay, talk, and solve it */
static int play(int c)
{
    int id = chain_job(c), at = prog[c], cost = job_cost(id), x, y;
    wanted = 0; pl.hp = 100; pl.dead_t = 0; g_hud.msg_t = 0;
    on_foot(); story_marker(id, &x, &y);
    go(x, y); mstate = 0; shop_away = 0; job_hold = 0;
    int have = pl.money;
    if (cost) {                                          /* first without the money (or the home): it must refuse */
        if (cost > 0) pl.money = cost - 1; else life.homes = 1 << ROMANS_ROOM;
        tick(2, 0);
        if (gstate != GS_PLAY || mstate) { printf("job %d started unpaid\n", id); bad++; }
        if (cost > 0) { pl.money = have; if (have < cost) { printf("  -- $%d short of $%d for %s\n", cost - have, cost, mission_name(id)); lent += cost - have; pl.money = have = cost; } }
        else { life.homes |= 1 << 4; life.last_home = 4; pl.money = have -= home_price[4]; }
    }
    tick(2, 0);
    if (gstate != GS_DIALOG || !cut_on || mission != id) { printf("job %d %s: no cutscene (state %d, mission %d)\n", id, mission_name(id), gstate, mission); gstate = GS_PLAY; prog[c]++; return 0; }
    skip_dialog();
    if (mstate != 1) { printf("job %d %s did not start\n", id, mission_name(id)); prog[c]++; return 0; }
    if (cost > 0 && pl.money != have - cost) { printf("job %d: not paid for\n", id); bad++; }
    int ok = solve(id) && prog[c] == at + 1;
    printf("%-2s %-18s main %2d  +$%-6d cash $%-6d %s\n", c ? "s" : "m", mission_name(id), prog[0], pl.money - have, pl.money, ok ? "PASS" : "FAIL");
    if (!ok) { printf("   step %d, %s\n", phase, g_hud.big ? g_hud.big : "?"); mstate = 0; prog[c] = at + 1; }
    return ok;
}
static int text_ok(const char *t, const char *where) { int n = 0; for (; t && t[n]; n++) ; if (n > 35) { printf("too long (%d): %s [%s]\n", n, t, where); return 0; } return 1; }
int main(int argc, char **argv)
{
    { void nm_init(void); nm_init(); }         /* build/newmap/newmap.bin */
    int side = argc < 2;                        /* any argument: the main story alone, to see whether its money works out */
    game_init(); new_game_state(); gstate = GS_PLAY;
    int fails = 0, jobs = 0;
    for (int i = 0; i < NJOBS - NACT1; i++) {
        const MissionDef *d = &story_defs[i];
        for (int k = 0; k < d->nintro; k++) fails += !text_ok(d->intro[k].l1, d->title) + !text_ok(d->intro[k].l2, d->title);
        for (int k = 0; k < d->nafter; k++) fails += !text_ok(d->after[k].l1, d->title) + !text_ok(d->after[k].l2, d->title);
        for (int k = 0; k < d->nsteps; k++) {
            fails += !text_ok(d->steps[k].m1, d->title) + !text_ok(d->steps[k].m2, d->title);
            if (d->steps[k].op == OP_SAY && d->steps[k].n >= NPAGES(story_says)) { printf("no such talk\n"); fails++; }
        }
    }
    {   /* every job is told exactly once */
        u8 seen[NJOBS] = {0};
        for (int i = 0; i < NMAIN; i++) seen[main_order[i]]++;
        for (int c = 1; c < NCHAINS; c++) for (int k = 0; k < chains[c].n; k++) seen[chains[c].first + k]++;
        for (int i = 0; i < M_RACE; i++) if (seen[i] != 1) { printf("job %d told %d times\n", i, seen[i]); fails++; }
    }
    while (chain_job(0) >= 0) {
        fails += !play(0); jobs++;
        for (int c = 1; side && c < NCHAINS; c++) if (chain_job(c) >= 0) { fails += !play(c); jobs++; }
    }
    for (int c = 1; side && c < NCHAINS; c++) while (chain_job(c) >= 0) { fails += !play(c); jobs++; }
    if (side) {
        int biz = 0; for (int i = 0; i < nshops; i++) biz += biz_owned(i);
        if (biz != 4 || (life.fits & (1 << 3 | 1 << 6 | 1 << 7)) != (1 << 3 | 1 << 6 | 1 << 7)) { printf("gifts missing: %d businesses, clothes %x\n", biz, life.fits); fails++; }
        for (int k = 0; k < 2; k++) for (int t = 0; t < 12; t++) {   /* paid work, from doors all over town */
            on_foot(); int i = rnd() % nshops; go(shops[i].x + shops[i].ex, shops[i].y + shops[i].ey);
            int had = pl.money; job_start(k);
            if (!solve(mission) || pl.money <= had) { printf("paid job %d at shop %d failed: %s\n", k, i, g_hud.big ? g_hud.big : "?"); fails++; mstate = 0; }
        }
        printf("paid work: 24 jobs, mean stop %d m\n", rounds_m / (12 * 13 + 30));
        /* a new job after the end changes nothing, and a save brings everything back */
        u8 p0[NCHAINS]; for (int c = 0; c < NCHAINS; c++) p0[c] = prog[c];
        int m0 = pl.money, f0 = life.fits; save_write(); new_game_state();
        if (prog[0] || life.fits != 1 || !save_read()) { printf("new game or save broken\n"); fails++; }
        load_game();
        for (int c = 0; c < NCHAINS; c++) if (prog[c] != p0[c]) { printf("progress lost\n"); fails++; }
        if (pl.money != m0 || life.fits != f0) { printf("money or clothes lost\n"); fails++; }
    }
    fails += bad;
    printf("%d jobs, $%d had to be earned elsewhere, stats earned $%d\n", jobs, lent, st.earned);
    printf("%s\n", fails ? "SOME FAILED" : "ALL JOBS COMPLETE");
    return fails != 0;
}
