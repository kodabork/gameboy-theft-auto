/* golf checks: carry per club at full power, then whole 9-hole rounds played by a simple bot (perfect
   aim with a random swing error) and by random key presses, all of which must finish.
   Build from src/: gcc -DHOST -DNEWMAP -O1 -w -I. -o ../build/gt ../tools/golf_test.c world.c render.c
   collide.c tables.c assets.c hud.c terrain.c sound.c logo.c portraits.c newmap.c textures.c hudart.c
   interiors.c club_art.c minigame_art.c ; run from build/ */
#include "game.c"
#define GCONST
#include "minigames.c"
#include <math.h>
const unsigned char spr_pixels[1 << 25];
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];

/* one full-power shot with club k in still air, flown over a flat fairway: carry and roll in m */
static void carry_of(int k, int pow, int *carry, int *total, int *apex, int *secs)
{
    gclub = k; sw_pow = pow; sw_acc = 0; wind_s = 0; lie = C_FAIR; gbx = gby = 0; gaim = 0;
    launch();
    int t = 0, top = 0; *carry = -1;
    while (t < 64 * 30) {
        t++;
        if (in_air) {
            s32 rx = vx_, rz = vz_; (void)rx; (void)rz;
            /* same as ball_step's flight but with no surface lookups */
            s32 sp = isqrt((u32)(vx_ * vx_ + vy_ * vy_ + vz_ * vz_));
            vx_ -= ((sp >> 4) * (vx_ >> 4) * 77) >> 20; vy_ -= ((sp >> 4) * (vy_ >> 4) * 77) >> 20; vz_ -= ((sp >> 4) * (vz_ >> 4) * 77) >> 20;
            vz_ -= 39; bx_ += vx_ >> 6; by_ += vy_ >> 6; bz_ += vz_ >> 6;
            if (bz_ > top) top = bz_;
            if (bz_ <= 0) {
                if (*carry < 0) { *carry = bx_ >> 8; *secs = t; }
                bz_ = 0;
                if (-vz_ * 32 / 100 > 300) { vz_ = -vz_ * 32 / 100; vx_ = vx_ * 66 / 100; vy_ = vy_ * 66 / 100; }
                else { vz_ = 0; in_air = 0; vx_ = vx_ * 66 / 100; vy_ = vy_ * 66 / 100; }
            }
        } else {
            s32 sp = isqrt((u32)(vx_ * vx_ + vy_ * vy_)); int fr = 470 / 64 + 1;
            if (sp <= fr) break;
            vx_ -= vx_ * fr / sp; vy_ -= vy_ * fr / sp; bx_ += vx_ >> 6; by_ += vy_ >> 6;
        }
    }
    *total = bx_ >> 8; *apex = top >> 8;
}

/* run frames until the state leaves `st` (or a limit) */
static int run_until_not(int st, int limit)
{
    for (int f = 0; f < limit; f++) { if (gst != st) return 1; golf_update(0, 0, TICKS / 20); }
    return gst != st;
}

/* the bot: picks the club by distance, a power to match, aim at the pin; swing error +-err */
static int n_pen, n_tree, n_shot, n_putt, n_sand, n_rough;
static int bot_round(int err, int verbose)
{
    golf_start();
    int shots = 0;
    for (int guard = 0; guard < 2000; guard++) {
        if (gst == G_AIM && lie == C_FAIR && dist_m(gbx, gby, P8(H_()->px), P8(H_()->py)) < 25) { putt_setup(); continue; }
        if (gst == G_AIM) {
            const GolfHole *h = H_();
            s32 tx = P8(h->px), ty = P8(h->py);
            if (gstroke == 0 && h->par > 3) { tx = P8(h->ax); ty = P8(h->ay); }
            int d = dist_m(gbx, gby, tx, ty);
            gaim = iatan2(ty - gby, tx - gbx);
            gclub = pick_club(d); if (lie == C_SAND && d < 60) gclub = 6;
            int c = clubs[gclub].carry; int p = c ? d * 100 / c : 100; if (p > 100) p = 100; if (p < 4) p = 4;
            /* carry ~ power (sqrt in speed): the bot asks for a bit less than the full distance to let it roll */
            sw_pow = p * 92 / 100 + (err ? (int)(rnd() % (2 * err + 1)) - err : 0);
            sw_acc = err ? (int)(rnd() % (2 * err + 1)) - err : 0;
            launch(); gst = G_FLY3; g_t = 0; roll_t = 0; shots++; n_shot++; { int s0 = gstroke;
            run_until_not(G_FLY3, 2000); run_until_not(G_FLY, 4000); if (gstroke > s0) n_pen++; int c2 = gc_code(gbx, gby); n_sand += c2 == C_SAND; n_rough += c2 == C_ROUGH; }
            if (getenv("TRACE")) printf("   h%d s%d club %s pow %d d %d -> at (%d,%d) lie %d left %d m st %d\n", ghole+1, gstroke, clubs[gclub].name, sw_pow, d, bx_>>8, by_>>8, gc_code(bx_,by_), dist_m(bx_,by_,P8(h->px),P8(h->py)), gst);
        } else if (gst == G_PUTT) {
            const GolfHole *h = H_();
            s32 ddx = (gbx - P8(h->px)) >> 4, ddy = (gby - P8(h->py)) >> 4;
            int d = (isqrt((u32)(ddx * ddx + ddy * ddy)) + 8) >> 4;    /* m, rounded, plus about half a metre */
            gaim = iatan2(P8(h->py) - gby, P8(h->px) - gbx) + (err ? (int)(rnd() % 9) - 4 : 0);
            /* stopping distance on the green: v^2 / (2 * 170/256) */
            int pw = (d * 16 + 8) * 100 / putt_max; if (pw > 100) pw = 100;
            {   /* read the green: try aims and powers near the straight line, keep the best */
                int a0 = gaim, ba = a0, bp = pw, bd = 1 << 30;
                for (int da = -48; da <= 48; da += 4) for (int pp = pw - 30; pp <= pw + 30; pp += 2) {
                    if (pp < 1 || pp > 100) continue;
                    gaim = a0 + da; putt(pp); gstroke--;
                    for (int t = 0; t < 64 * 20 && ball_step() && !holed; t++) ;
                    s32 ex = (bx_ - P8(h->px)) >> 4, ey = (by_ - P8(h->py)) >> 4; int e = holed ? -1000 + abs(da) : (int)(ex * ex + ey * ey);
                    if (e < bd) { bd = e; ba = gaim; bp = pp; }
                }
                gaim = ba + (err ? (int)(rnd() % (err / 2 + 1)) - err / 4 : 0); pw = bp + (err ? (int)(rnd() % (err / 2 + 1)) - err / 4 : 0); holed = 0;
            }
            n_putt++; putt(pw); gst = G_ROLL; g_t = 0; roll_t = 0; shots++;
            run_until_not(G_ROLL, 4000);
            if (getenv("TRACE")) printf("   h%d putt %d from %d m (%d,%d)->(%d,%d) aim %d -> left %d m holed %d\n", ghole+1, pw, d-1, (int)last_x, (int)last_y, (int)bx_, (int)by_, gaim, dist_m(bx_,by_,P8(h->px),P8(h->py)), holed);
        } else if (gst == G_HOLE) {
            if (verbose) printf("  hole %d par %d: %d\n", ghole + 1, H_()->par, gscore[ghole]);
            golf_update(KEY_A, KEY_A, TICKS * 2);
        } else if (gst == G_CARD) {
            int r = golf_update(KEY_A, KEY_A, TICKS * 2);
            if (r) return r;
        } else golf_update(0, 0, TICKS / 20);
    }
    return 0;
}

int main(int argc, char **argv)
{
    { void nm_init(void); nm_init(); }
    game_init();
    golf_palette();
    for (int i = 0; i <= 15; i++) {
        int err = swing_error(i);
        if (err != -swing_error(-i) || err > i || (err == 0) != (i <= GOLF_YELLOW)
            || (i && err < swing_error(i-1)) || (i >= 12 && err != i)) {
            printf("Bad swing assist at %d: %d\n", i, err);
            return 1;
        }
    }
    /* An early accuracy press must not teleport the club from the top to impact. */
    golf_start();
    int dt = TICKS / 30;
    golf_update(KEY_A, KEY_A, dt);
    golf_update(KEY_A, KEY_A, dt);
    for (int i = 0; i < 24; i++) golf_update(0, 0, dt);
    golf_update(KEY_A, KEY_A, dt);
    golf_update(KEY_A, KEY_A, dt);
    if (sw_st != SW_COMMIT || sw_fr < 4) return 1;
    int locked = sw_acc;
    for (int i = 0; i < 30 && sw_st == SW_COMMIT; i++) {
        int prev = sw_fr;
        golf_update(0, 0, dt);
        if (sw_st == SW_COMMIT && (sw_fr > prev || prev - sw_fr > 1)) return 1;
    }
    if (sw_st != SW_HIT || sw_fr != SW_IMPACT_FRAME || sw_acc != locked) return 1;
    printf("club       carry  total  apex  air s   (full power, no wind, fairway)\n");
    for (int k = 0; k < PUTTER; k++) {
        int c, t, a, s; carry_of(k, 100, &c, &t, &a, &s);
        printf("%-8s  %4dm  %4dm  %3dm  %4.1f   target %d\n", clubs[k].name, c, t, a, s / 64.0, clubs[k].carry);
    }
    int c50, t50, a50, s50; carry_of(3, 50, &c50, &t50, &a50, &s50); printf("7 iron at half power: carry %d m\n", c50);
    
    if (argc > 1 && argv[1][0] == 'f') {      /* fit v0 for each club's loft to its target carry */
        static const int loft[7] = { 205, 228, 273, 341, 432, 512, 614 };
        for (int k = 0; k < PUTTER; k++) {
            int lo = 3000, hi = 40000;
            while (hi - lo > 4) { int mid = (lo + hi) / 2; ((Club *)&clubs[k])->v0 = mid; ((Club *)&clubs[k])->loft = loft[k];
                int c, t, a, s; carry_of(k, 100, &c, &t, &a, &s); if (c < clubs[k].carry) lo = mid; else hi = mid; }
            int c, t, a, s; carry_of(k, 100, &c, &t, &a, &s);
            printf("{ \"%s\", %d, %d, %d }  carry %d total %d apex %d air %.1f\n", clubs[k].name, clubs[k].carry, hi, loft[k], c, t, a, s / 64.0);
        }
        return 0;
    }
    if (argc > 1 && argv[1][0] == 'p') {      /* one putt: p hole dist_m dir power */
        golf_start(); ghole = atoi(argv[2]) - 1; golf_hole_start();
        const GolfHole *h = H_(); int dm = atoi(argv[3]), a = atoi(argv[4]);
        gbx = P8(h->px) - (icos(a) * dm >> 6); gby = P8(h->py) - (isin(a) * dm >> 6);
        printf("hole %d sx %d sy %d crown %d; ball on %d\n", ghole + 1, h->sx, h->sy, h->crown, gc_code(gbx, gby));
        gaim = iatan2(P8(h->py) - gby, P8(h->px) - gbx); putt(atoi(argv[5]));
        for (int t = 0; t < 64 * 20; t++) { int m = ball_step(); if (t % 8 == 0 || !m) printf("t%4d pos %6.2f %6.2f v %5d %5d to cup %5.2f m\n", t, (bx_ - P8(h->px)) / 256.0, (by_ - P8(h->py)) / 256.0, vx_, vy_, sqrt((double)(bx_ - P8(h->px)) * (bx_ - P8(h->px)) + (double)(by_ - P8(h->py)) * (by_ - P8(h->py))) / 256); if (!m || holed) break; }
        printf("holed %d\n", holed); return 0;
    }
    if (argc > 1 && argv[1][0] == 'a') {      /* surfaces around each hole's aim point */
        for (int k = 0; k < GC_NHOLES; k++) { const GolfHole *h = &gc_holes[k];
            printf("hole %d par %d yards %d tee->aim %d m aim->pin %d m\n", k + 1, h->par, h->yards, dist_m(P8(h->tx), P8(h->ty), P8(h->ax), P8(h->ay)), dist_m(P8(h->ax), P8(h->ay), P8(h->px), P8(h->py)));
            for (int dy = -24; dy <= 24; dy += 4) { printf("   "); for (int dx = -24; dx <= 24; dx += 4) printf("%c", (dx == 0 && dy == 0) ? '*' : ".rfgts~"[gc_code(P8(h->ax) + dx * 256, P8(h->ay) + dy * 256)]); printf("\n"); } }
        return 0;
    }
    if (argc > 1 && argv[1][0] == 'c') return 0;

    int fails = 0;
    for (int i = 0; i < GC_NHOLES; i++) {
        const GolfHole *h = &gc_holes[i];
        ghole = i;
        for (int j = 0; j < GC_NHOLES; j++) {
            const GolfHole *other = &gc_holes[j];
            int tee = gc_code(P8(other->tx), P8(other->ty));
            int cup = gc_code(P8(other->px), P8(other->py));
            if (tee != (j == i ? C_TEE : C_ROUGH) || cup != (j == i ? C_GREEN : C_ROUGH)) {
                printf("hole %d, course %d has tee %d cup %d\n", i + 1, j + 1, tee, cup);
                fails++;
            }
        }
        ov_setup(P8(h->tx), P8(h->ty), P8(h->px), P8(h->py), 160);
        int tx, ty, px, py;
        ov_w2s(P8(h->tx), P8(h->ty), &tx, &ty);
        ov_w2s(P8(h->px), P8(h->py), &px, &py);
        if (abs(tx - 120) > 3 || abs(px - 120) > 3 || ty < 125 || ty >= 140 || py < 24 || py > 35) {
            printf("hole %d misaligned tee %d,%d cup %d,%d\n", i + 1, tx, ty, px, py);
            fails++;
        }
    }
    for (int err = 0; err <= 12; err += 4) {
        int tot = 0, best = 999, worst = 0, won = 0;
        for (int g = 0; g < 10; g++) {
            int r = bot_round(err, g == 0 && err == 4);
            if (!r) { printf("err %d round %d never ended (hole %d state %d)\n", err, g, ghole, gst); fails++; continue; }
            tot += gtot; if (gtot < best) best = gtot; if (gtot > worst) worst = gtot; won += r == 1;
        }
        int par = 0; for (int h = 0; h < GC_NHOLES; h++) par += gc_holes[h].par;
        printf("   shots %d (to rough %d, sand %d, penalties %d), putts %d\n", n_shot, n_rough, n_sand, n_pen, n_putt); n_shot = n_rough = n_sand = n_pen = n_putt = 0;
        printf("bot swing error +-%2d: average %.1f (par %d), best %d worst %d, beat Buck %d of 10\n", err, tot / 10.0, par, best, worst, won);
    }
    /* random keys through the real input path */
    for (int g = 0; g < 10; g++) {
        mini_start(MINI_GOLF);
        int r = 0, f = 0; u16 prev = 0;
        for (; f < 20 * 60 * 60 && !r; f++) {
            u16 k = 0; int ph = f % 40;
            if (ph == 0 || ph == 12 + (f / 40) % 9 || ph == 25 + (f / 40) % 7) k = KEY_A;
            if (ph > 30 && (f / 40) % 4 == 1) k |= KEY_LEFT;
            if (ph == 35 && (f / 40) % 7 == 3) k |= KEY_DOWN;
            r = mini_update(k, (u16)(k & ~prev), TICKS / 20); prev = k;
        }
        if (!r) { printf("random round %d never ended (hole %d state %d)\n", g, ghole, gst); fails++; }
        else printf("random round %d: %d strokes in %d min\n", g, gtot, f / 20 / 60);
        mini_end();
    }
    printf("%s\n", fails ? "SOME FAILED" : "ALL ROUNDS FINISHED");
    return fails;
}
