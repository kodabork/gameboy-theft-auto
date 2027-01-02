/* Who says something, and when (v3.19). Included by game.c. The lines are recordings of real people (tools/make_voices.py, art/sound/CREDITS.md);
   src/sound.c plays one at a time. speak() is asked from where things happen; speak_update() looks round for the rest: the police, traffic you
   hold up, somebody you walk past. Nobody repeats a line before all of the same kind have been heard. */
#include "voice_kinds.h"
enum { SAY_IDLE, SAY_NORMAL, SAY_URGENT };                       /* who may cut whom short; the urgent ones don't wait for a pause either */
EWRAM_BSS static u32 said[VOICE_KINDS][2];                       /* lines already heard, a bit each */
EWRAM_BSS static u8 said_last[VOICE_KINDS][2];
EWRAM_BSS static int say_t, say_pause, hello_t, cop_say_t, held_t; EWRAM_BSS static u8 say_prio;
#ifdef HOST
int dbg_said[VOICE_KINDS];
#endif
/* their own dice: whoever talks changes nothing else in the city (and two builds can be compared on the same drive) */
EWRAM_BSS static u32 say_seed;
static u32 say_rnd(void) { say_seed = say_seed * 1664525u + 1013904223u + (u32)frame_no; return say_seed >> 16; }
static int is_woman(int model) { return model == PED_WOMAN_A || model == PED_WOMAN_B || model == PED_DEE || model == PED_MARTA; }

__attribute__((noinline)) static int speak(int kind, int woman, int x, int y, int prio)
{
    const int far = kind >= VOICE_COPCAR ? M(70) : M(34), d = dist_approx(x - plx(), y - ply());
    if (d >= far || g_snd.sfx_vol == 0) return 0;
    if (say_t > 0 ? prio <= say_prio : say_pause > 0 && prio < SAY_URGENT) return 0;
    if (!voice_lines[kind][woman].n) woman ^= 1;
    const int n = voice_lines[kind][woman].n; u32 *const u = &said[kind][woman], all = n > 31 ? ~0u : (1u << n) - 1;
    int k = (int)(say_rnd() % (u32)n);
    if ((*u & all) == all) *u = n > 1 ? 1u << said_last[kind][woman] : 0;      /* all heard: from the start, but not the last one again */
    while (*u >> k & 1) k = k + 1 < n ? k + 1 : 0;
    *u |= 1u << k; said_last[kind][woman] = (u8)k;
    k += voice_lines[kind][woman].first;
    g_snd.say_vol = (u8)(250 - d * 190 / far); g_snd.say = (u16)(k + 1);
    say_t = voice_frames[k] * 274 + 1000; say_prio = (u8)prio;
    say_pause = ((prio == SAY_IDLE ? 6 : 1) * TICKS + (int)(say_rnd() % (2 * TICKS)));
#ifdef HOST
    dbg_said[kind]++;
#endif
    return 1;
}
/* somebody of the street near (x, y): the nearest who is on their feet */
static int speaker_near(int x, int y, int range)
{
    int best = -1;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *p = &peds[i];
        if (!p->active || p->down || p->type != P_CIV || p->crim || i == PED_ACTOR) continue;
        const int d = dist_approx((p->x >> 8) - x, (p->y >> 8) - y);
        if (d < range) { range = d; best = i; }
    }
    return best;
}
static __attribute__((noinline)) void speak_near(int kind, int x, int y, int range, int prio)
{
    if (say_t > 0 || (say_pause > 0 && prio < SAY_URGENT)) return;
    const int i = speaker_near(x, y, range);
    if (i >= 0) speak(kind, is_woman(peds[i].model), peds[i].x >> 8, peds[i].y >> 8, prio);
}
static __attribute__((noinline)) void speak_update(int dt)
{
    if (say_t > 0) say_t -= dt; else if (say_pause > 0) say_pause -= dt;
    if (cop_say_t > 0) cop_say_t -= dt;
    if (hello_t > 0) hello_t -= dt;
    if (frame_no & 15 || pl.dead_t > 0) return;                  /* twice a second */
    const int x = plx(), y = ply();
    if (wanted > 0) {
        held_t = 0; hello_t = 20 * TICKS;
        if (cop_say_t > 0 || say_t > 0 || lost_t > LOST_T) return;
        int foot = -1, car = -1, df = M(30), dc = M(60);
        for (int i = 0; i < MAX_PEDS; i++) {
            const Ped *p = &peds[i]; if (!p->active || p->down || p->type != P_COP) continue;
            const int d = dist_approx((p->x >> 8) - x, (p->y >> 8) - y); if (d < df) { df = d; foot = i; }
        }
        for (int i = 0; i < NPOLICE; i++) {
            const Car *c = &cars[SLOT_POLICE0 + i]; if (!c->active || !c->police || !c->crew || IS_WRECK(c)) continue;
            const int d = dist_approx((c->x >> 8) - x, (c->y >> 8) - y); if (d < dc) { dc = d; car = i; }
        }
        /* to somebody in a car they call to stop; to somebody on foot to give up, and to drop the gun only if there is one */
        int ok = 0;
        if (pl.in_car >= 0) {
            /* nobody tells a car that stands to stop, or one that crawls to slow down */
            const int v = iabs(cars[pl.in_car].speed), kind = v > Q8(M(11)) && !(say_rnd() & 3) ? VOICE_SLOW : VOICE_COPCAR;
            if (v < Q8(M(3))) return;
            if (car >= 0) ok = speak(kind, say_rnd() & 1, cars[SLOT_POLICE0 + car].x >> 8, cars[SLOT_POLICE0 + car].y >> 8, SAY_NORMAL);
            else if (foot >= 0) ok = speak(kind, 0, peds[foot].x >> 8, peds[foot].y >> 8, SAY_NORMAL);
        } else if (foot >= 0) ok = speak(pl.weapon > 0 && (say_rnd() & 3) ? VOICE_GUN : VOICE_COP, 0, peds[foot].x >> 8, peds[foot].y >> 8, SAY_NORMAL);
        if (ok) cop_say_t = (4 * TICKS + (int)(say_rnd() % (5 * TICKS)));
        return;
    }
    /* traffic that has to wait for you */
    const int still = pl.in_car < 0 || iabs(cars[pl.in_car].speed) < Q8(M(1.5));
    int held = 0;
    if (still) for (int i = 0; i < ncars && !held; i++) {
        const Car *c = &cars[i];
        if (!c->active || c->ai != AI_TRAFFIC || i == pl.in_car || c->police || IS_WRECK(c) || iabs(c->speed) > Q8(M(0.5))) continue;
        const int dx = x - (c->x >> 8), dy = y - (c->y >> 8);
        if (iabs(dx) + iabs(dy) > M(18)) continue;
        const int a = c->head >> 8, on = (dx * icos(a) + dy * isin(a)) >> 14, off = (dx * isin(a) - dy * icos(a)) >> 14;
        int hl, hw; dims_of(c->model, &hl, &hw);                  /* a van stops as far off as a small car, but its middle is further away */
        if (on > M(1) && on < hl + M(7) && iabs(off) < hw + M(0.7)) {
            held = 1;
            if (held_t > 2 * TICKS && speak(VOICE_BLOCK, i & 1, c->x >> 8, c->y >> 8, SAY_NORMAL)) held_t = -3 * TICKS;
        }
    }
    if (!held) held_t = 0; else if (held_t < 8 * TICKS) held_t += 16 * dt;
    /* somebody you walk past says hello, now and then; not to a man with a gun in his hand */
    if (pl.in_car < 0 && hello_t <= 0 && !pl.weapon) {
        const int i = speaker_near(x, y, M(3));
        if (i >= 0 && peds[i].state == S_WALK && speak(VOICE_HELLO, is_woman(peds[i].model), peds[i].x >> 8, peds[i].y >> 8, SAY_IDLE)) hello_t = (14 * TICKS + (int)(say_rnd() % (20 * TICKS)));
    }
}
