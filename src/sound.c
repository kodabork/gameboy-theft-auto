/* New York sound (v3.15): recordings all through. Two 8-bit channels at 15768 Hz, 264 samples a screen refresh:
   FIFO A the effects and engines (art/sound/effects.bin, tools/make_fx.py), mixed here;
   FIFO B the music: real songs, unpacked as they play (tools/mus_pack.c), phrase by phrase in the song's own order (tools/songform.py).
   The loops are ARM code in mix.s; the same in C below is the reference, for the PC (-DSOUND_PC, tools/sound_render.c). */
#include "engine.h"
#include "sound.h"

EWRAM_BSS SoundState g_snd;
volatile unsigned music_phase;

typedef struct { u32 at; u16 mark, idle, top; } Eng;
#include "eng_data.h"
__attribute__((section(".romcode"))) int engine_idle(int set) { return engs[set].idle; }
__attribute__((section(".romcode"))) int engine_top(int set) { return engs[set].top; }

#if !defined HOST || defined SOUND_PC
#ifdef __arm__
#define ROM_FN __attribute__((noinline, section(".romcode"), target("thumb")))      /* the planning: once a refresh, from ROM */
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
#else
#define ROM_FN
#endif

#define FR 264
typedef struct { u32 at; u16 frames; u8 vol, wait; } Fx;
typedef struct { u32 at; u16 frames; } Loop;
typedef struct { u32 at; s16 s1, s2; u16 frames, step; } Phrase;   /* step: 16.16 sixteenths a refresh */
typedef struct { u32 at; u16 phrase, order, n; } Song;
#include "fx_data.h"
#include "music_data.h"
typedef struct { u32 at; s16 s1, s2; u16 frames; } Say;
#include "voice_data.h"
#ifdef SOUND_PC
extern const u8 *fx_p, *mus_p, *eng_p;
#define eng_data eng_p
#define fx_data fx_p
#define mus_data mus_p
#define say_data say_p
extern const u8 *say_p;
#else
extern const u8 fx_data[], mus_data[], eng_data[], say_data[];
#endif

/* two buffers in a row: the sound DMA takes 16 samples at a time and 264 is 16 1/2 of those, so it runs through both and starts over every second refresh */
static s8 buf[2 * FR] __attribute__((aligned(4)));                 /* effects */
/* Music is unpacked ahead while the game waits for the screen (music_ahead, from idle_work in gba_main.c), so that a busy frame need
   not do it: up to MUS_N - 1 refreshes, half a second. sound_vblank itself makes sure only of the next one. When the player turns
   the dial or the volume, what lies ahead is thrown away. */
#ifndef MUS_N
#define MUS_N 32                                                   /* even, a power of two; 2 = nothing ahead (tests) */
#endif
EWRAM_BSS static s8 mbuf[MUS_N][FR] __attribute__((aligned(4))); EWRAM_BSS static u32 mphase[MUS_N];
static volatile u32 mus_made, mus_play; static volatile u8 mus_busy;
static u32 acc[FR / 2];
static u8 cur, quiet_fx, quiet_mus;

/* ------------------------------------------------------------ the loops */
typedef struct { int s1, s2, err; const s16 *co; } MusState;  /* mix.s reads it in this order */
#ifdef __arm__
void snd_fill(u32 *o, u32 w), snd_layer(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol), snd_voice(u32 *o, const u32 *src, u32 vol), snd_pack(u32 *out, const u32 *acc, const s8 *limit),
    snd_first(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol, u32 w);
const u8 *mus_frame(const u8 *src, s8 *out, MusState *m);
#else
static void snd_fill(u32 *o, u32 w) { for (int i = 0; i < FR / 2; i++) o[i] = w; }
static void snd_layer(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol)
{
#define AT(p) (((u32)(src[(p) >> 16] << 8) + (src[((p) >> 16) + 1] - src[(p) >> 16]) * (int)((p) >> 8 & 255)) * vol >> 16)
    u32 a = AT(ph);                                                /* every second sample from the recording (between two of its own), the others half way between */
    for (int i = 0; i < FR / 2; i++) { ph += step; const u32 b = AT(ph); *o++ += a + ((a + b) >> 1 << 16); a = b; }
}
static void snd_voice(u32 *o, const u32 *src, u32 vol)
{
    for (int i = 0; i < FR / 4; i++) { const u32 w = *src++; *o++ += ((w & 0x00FF00FF) * vol) >> 8 & 0x00FF00FF; *o++ += ((w >> 8 & 0x00FF00FF) * vol) >> 8 & 0x00FF00FF; }
}
static void snd_pack(u32 *out, const u32 *a, const s8 *limit)
{
    s8 *o = (s8 *)out; for (int i = 0; i < FR / 2; i++) { *o++ = limit[a[i] & 0xffff]; *o++ = limit[a[i] >> 16]; }
}
static void snd_first(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol, u32 w) { snd_fill(o, w); snd_layer(o, src, ph, step, vol); }
static const u8 *mus_frame(const u8 *src, s8 *out, MusState *m)
{
    const u8 *head = src + 3; int map = src[0] | src[1] << 8 | src[2] << 16, s1 = m->s1, s2 = m->s2; src += 14;
    for (int b = 0; b < 11; b++, map >>= 2) {
        const int bits = (map & 3) + 1, sh = *head & 15, c1 = m->co[(*head >> 4) * 2], c2 = m->co[(*head >> 4) * 2 + 1]; head++;
        for (int g = 0; g < 3; g++) {
            u32 w = 0; for (int i = 0; i < bits; i++) w |= (u32)*src++ << (24 - i * 8);
            for (int i = 0; i < 8; i++) {
                const int q = (int)w >> (32 - bits); w <<= bits;
                const int s = ((s1 * c1 + s2 * c2) >> 6) + (bits == 4 ? q << sh : (2 * q + 1) << sh); s2 = s1; s1 = s;
                const int t = s + m->err; *out++ = (s8)(t >> 8); m->err = t & 255;
            }
        }
    }
    m->s1 = s1; m->s2 = s2; return src;
}
#endif

/* ------------------------------------------------------------ music */
#define NSONGS (NSTATIONS + NTRACKS)
_Static_assert(sizeof songs / sizeof songs[0] == NSONGS, "ten stations, four tracks and the jingle");
EWRAM_BSS static MusState mus; EWRAM_BSS static const u8 *mus_src;
EWRAM_BSS static s8 mus_song, mus_vol;                             /* song + 1, 0 = none; loudness 0..16 on its way in or out */
EWRAM_BSS static u16 mus_left, mus_step; EWRAM_BSS static u32 mus_ph; EWRAM_BSS static u8 mus_at[NSONGS];     /* the radio goes on where it was */
EWRAM_BSS static s8 mus_old[FR] __attribute__((aligned(4)));

static ROM_FN void mus_phrase(void)
{
    const Song *s = &songs[mus_song - 1]; const Phrase *p = &phrases[s->phrase + song_order[s->order + mus_at[mus_song - 1]]];
    mus.s1 = p->s1; mus.s2 = p->s2; mus_src = mus_data + p->at; mus_left = p->frames; mus_step = p->step; mus_ph = 0;
}
static ROM_FN void quieter(s8 *out, int vol)                       /* on the way in or out, or turned down in the options: vol / 256 */
{
    u32 *o = (u32 *)out; const u32 M = 0x00FF00FFu, off = (u32)(128 - (vol >> 1)) * 0x10001u;
    for (int i = FR / 4; i; i--) { const u32 w = *o ^ 0x80808080u; *o++ = ((((w & M) * vol >> 8 & M) + off) | ((((w >> 8 & M) * vol >> 8 & M) + off) << 8)) ^ 0x80808080u; }
}
static ROM_FN int music_want(void)
{
    const int want = g_snd.jingle ? NSONGS : g_snd.track ? NSTATIONS + g_snd.track : g_snd.radio_on ? g_snd.station + 1 : 0;
    return !g_snd.music_vol || want > NSONGS ? 0 : want;
}
EWRAM_BSS static s16 mus_ask;                                      /* what the last piece was made for */
static ROM_FN void music_tick(s8 *out)
{
    static const u8 level[5] = { 0, 4, 7, 11, 16 };                /* of 16 */
    const int want = music_want(); mus_ask = (s16)(want | g_snd.music_vol << 8); if (!want) g_snd.jingle = 0;
    if (want != mus_song) {                                        /* the old song goes in a tenth of a second */
        if (mus_song && mus_vol > 0) mus_vol -= 3;
        else {
            mus_song = (s8)want; mus_vol = want == NSONGS ? 16 : 4;
            if (want) { mus.co = (const s16 *)(mus_data + songs[want - 1].at); if (want == NSONGS) mus_at[NSONGS - 1] = 0; mus_phrase(); }
        }
        if (mus_vol < 0) mus_vol = 0;
    } else if (mus_vol < 16) mus_vol++;
    if (!mus_song) {                                               /* silence: both halves cleared once */
        if (quiet_mus < MUS_N) { quiet_mus++; for (int i = 0; i < FR / 4; i++) ((u32 *)out)[i] = 0; }
        return;
    }
    quiet_mus = 0;
    const int vol = level[g_snd.music_vol > 4 ? 4 : g_snd.music_vol] * mus_vol;
    if (mus_left) { mus_src = mus_frame(mus_src, out, &mus); mus_left--; mus_ph = (mus_ph + mus_step) & 0x7ffff; if (vol < 256) quieter(out, vol); return; }
    /* the phrase is over: one more refresh of it, fading into the first one of the next */
    const Song *s = &songs[mus_song - 1];
    if (mus_song == NSONGS) { g_snd.jingle = 0; mus_song = 0; mus_ask = (s16)(music_want() | g_snd.music_vol << 8); for (int i = 0; i < FR / 4; i++) ((u32 *)out)[i] = 0; return; }
    mus_frame(mus_src, mus_old, &mus);
    if (++mus_at[mus_song - 1] >= s->n) mus_at[mus_song - 1] = 0;
    mus_phrase(); mus_src = mus_frame(mus_src, out, &mus); mus_left--; mus_ph = mus_step & 0x7ffff;
    for (int i = 0; i < FR; i += 2) {                              /* one refresh, fading over */
        const int a = mus_old[i] + ((out[i] - mus_old[i]) * i >> 8), b = mus_old[i + 1] + ((out[i + 1] - mus_old[i + 1]) * i >> 8);
        *(u16 *)(out + i) = (u16)((a & 255) | b << 8);
    }
    if (vol < 256) quieter(out, vol);
}

/* ------------------------------------------------------------ voices (v3.19) */
/* One person talks at a time. The lines are packed like the music (tools/make_voices.py) and unpacked a few refreshes ahead in waiting time
   (voice_ahead); if there was none, the interrupt does the one it needs. What lies ready is in the effects' form: + 128, in the order 0 2 1 3. */
#define SAY_N 16                                                   /* a power of two */
EWRAM_BSS static s8 say_buf[SAY_N][FR] __attribute__((aligned(4)));
EWRAM_BSS static MusState say_m; EWRAM_BSS static const u8 *say_src;
EWRAM_BSS static u16 say_left; EWRAM_BSS static u8 say_vol, say_half, say_wait; EWRAM_BSS static u32 say_prev;
EWRAM_BSS static volatile u8 say_made, say_play, say_busy;
static ROM_FN void say_make(void)
{
    u32 *o = (u32 *)say_buf[say_made % SAY_N];
    const u32 sign = 0x80808080u;
    if (say_half) {                                                /* loudspeaker and radio: half the rate. Unpacked into the second of two places, drawn out from there over both */
        const u32 *i = o + FR / 4; u32 prev = say_prev; const u32 low = 0xFEFEFEFEu, *const end = i + FR / 4;
        say_src = mus_frame(say_src, (s8 *)i, &say_m); say_left -= 2;
        do { const u32 w = *i++ ^ sign, b = w << 8 | prev, m = (w & b) + (((w ^ b) & low) >> 1); prev = w >> 24; o[0] = (m & 0xFFFF) | w << 16; o[1] = m >> 16 | (w >> 16 << 16); o += 2; } while (i != end);
        say_prev = prev; say_made += 2;
        return;
    }
    say_src = mus_frame(say_src, (s8 *)o, &say_m); say_left--;
    const u32 mid = 0xFF00, *const end = o + FR / 4;
    #define TURN(k) { u32 w = o[k], t = (w ^ w >> 8) & mid; w ^= t; w ^= t << 8; o[k] = w ^ sign; }       /* bytes 1 and 2 change places */
    do { TURN(0) TURN(1) TURN(2) TURN(3) TURN(4) TURN(5) o += 6; } while (o != end);
    #undef TURN
    say_made++;
}
static ROM_FN void say_start(void)
{
    const Say *s = &says[g_snd.say - 1];
    say_m.s1 = s->s1; say_m.s2 = s->s2; say_m.err = 0; say_m.co = (const s16 *)say_data; say_src = say_data + s->at;
    say_left = s->frames & 0x7FFF; say_half = s->frames >> 15; say_prev = 128; say_wait = 8; say_vol = g_snd.say_vol & ~1; say_made = say_play = 0; g_snd.say = 0; g_snd.saying = 1;
}
ROM_FN int voice_ahead(void)                                       /* from the main loop */
{
    if (!say_left || (u8)(say_made - say_play) > SAY_N - 1 - (1 + say_half)) return 0;
    say_busy = 1; if (say_left) say_make(); say_busy = 0;
    return 1;
}

/* ------------------------------------------------------------ effects */
#define NV 5
typedef struct { const u8 *p; u16 left; u8 vol, wait, id; } Voice;
EWRAM_BSS static Voice vc[NV];
EWRAM_BSS static u16 loop_at[NLOOP]; EWRAM_BSS static u8 loop_vol[NLOOP], turn;

static ROM_FN void play(int id, int n, int vol)                    /* one of n takes, loudness vol / 64 */
{
    if (n > 1) { turn = (u8)(turn * 5 + 3); id += (turn >> 4) * n >> 4; }
    const Fx *f = &fx[id]; int k = 0, worst = 1 << 20, same = 0, first = -1;
    for (int i = 0; i < NV; i++) {                                 /* a free voice, or the one with the least still to say */
        const int w = vc[i].left * vc[i].vol;
        if (w < worst) { worst = w; k = i; }
        if (vc[i].left && vc[i].id == id) { same++; if (first < 0 || vc[i].left < vc[first].left) first = i; }
    }
    if (same >= 2) k = first;
    vc[k].p = fx_data + f->at; vc[k].left = f->frames; vc[k].wait = f->wait; vc[k].id = (u8)id; vc[k].vol = (u8)(f->vol * (vol > 64 ? 64 : vol) >> 6);
}
static ROM_FN void sfx_tick(void)                                  /* what the game asked for since the last refresh */
{
    static const u8 id[NSFX] = { SN_TUNE, SN_PICKUP, SN_GLASS, SN_START, SN_PASS, SN_FAIL, SN_YELP, SN_CASH, SN_RICOCHET, SN_MEOW, SN_PUMP, SN_BOLT, SN_SHELL, SN_LAUNCH, SN_DRY, SN_SWAP };
    int m = g_snd.sfx;
    if (m) { g_snd.sfx = 0; for (int k = 0; k < NSFX; k++) if (m >> k & 1) play(id[k], k == 6 ? NN_YELP : k == 8 ? NN_RICOCHET : 1, 64); }
    if (g_snd.crash) { play(SN_CRASH, NN_CRASH, g_snd.crash < 12 ? 12 : g_snd.crash); g_snd.crash = 0; }
    if (g_snd.step) { if (g_snd.step == 2) play(SN_STEP, NN_STEP, 64); else play(SN_CLICK, 1, 64); g_snd.step = 0; }
    if (g_snd.say && !say_busy) say_start();
    if (g_snd.door) { play(SN_DOOR, 1, 64); g_snd.door = 0; }
    if (g_snd.hit) { play(SN_HIT, NN_HIT, g_snd.hit < 8 ? 64 : g_snd.hit); g_snd.hit = 0; }
    if (g_snd.shot) { int s = g_snd.shot; play(SN_SHOT_PISTOL + (s > 6 ? 0 : s - 1), 1, g_snd.shot_vol ? g_snd.shot_vol : 64); g_snd.shot = 0; g_snd.shot_vol = 0; }
}
static ROM_FN int ease(int v, int to) { const int d = to - v; return v + (d > 24 ? 24 : d < -24 ? -24 : d); }
/* The engine (v3.16): loops of a few engine cycles, a step of revs apart, made from recordings of real pulls on the gas and lifts off it
   (tools/make_engines.py). One reader runs round a loop at the speed that gives the revs asked for. When the revs have moved on by half
   a step, or the foot goes on or off the gas, it fades over to the next loop at the same point of the cycle: they fit without a seam.
   Nothing may wander by itself here (revs, level, choice of loop): that is heard as a warble. */
typedef struct { u32 pos; u16 k; } Reader;                         /* 16.16 in the engine's samples; the mark before it */
#define FADE 6
static const u8 fade_in[FADE] = { 10, 22, 35, 46, 55, 61 };        /* of 64 */
EWRAM_BSS static Reader er[2]; EWRAM_BSS static u8 eng_set, eng_gas, eng_on, eng_fade; EWRAM_BSS static int eng_vol, eng_rev;
static ROM_FN int engine_cycle(const Eng *e, int k) { const u16 *m = eng_mark + e->mark + k; return m[1] - m[0]; }      /* in samples */
static ROM_FN int engine_loop(const Eng *e, int rev, int gas)      /* the loop for these revs: its first mark */
{
    int b = (rev - ENG_BIN0) * 819 >> 16; b = b < 0 ? 0 : b >= ENG_BINS ? ENG_BINS - 1 : b;
    return eng_seek[e - engs][gas][b];
}
static ROM_FN void engine_jump(const Eng *e, Reader *to, const Reader *from, int k)
{
    const u16 *m = eng_mark + e->mark, *f = m + from->k; const int len = f[1] - f[0], in = (int)(from->pos >> 12) - (f[0] << 4);
    to->k = (u16)k; to->pos = ((u32)m[k] << 16) + ((u32)(in * ((m[k + 1] - m[k]) << 4) / len) << 8);
}
static ROM_FN u32 engine_read(const Eng *e, Reader *r, int rev, u32 *pos)
{
    const u16 *m = eng_mark + e->mark; const u32 step = ((u32)(engine_cycle(e, r->k) * 4 * rev) >> 8) * 1135 >> 8;      /* 4 cycles x revs / (4 x 120 x 7884) in 16.16 */
    *pos = r->pos; r->pos += step * (FR / 2);
    while (r->pos >> 16 >= m[r->k + 1]) {
        const int n = eng_left[e->mark + ++r->k] - 128;
        if (n > 0) { r->pos -= (u32)(m[r->k] - m[r->k - n]) << 16; r->k -= n; }      /* round again */
    }
    return step;
}
typedef struct { const u8 *p; u32 pos, step; int vol; } Layer;
EWRAM_BSS static Layer el[2];
static ROM_FN int engine_plan(void)
{
    int v = g_snd.engine_vol, n = 0; v = v < 0 ? 0 : v > 46 ? 46 : v; v = v * 11 >> 1;
    if (g_snd.saying) v = v * 5 >> 3;                             /* engine and siren step back a little while somebody speaks */
    eng_vol += (v - eng_vol) / 4 + (v > eng_vol) - (v < eng_vol);
    if (eng_vol < 4) { eng_on = 0; return 0; }
    int want = g_snd.engine_rpm * (g_snd.engine_note ? g_snd.engine_note : 32) >> 5; want = want < 500 ? 500 : want > 8400 ? 8400 : want;
    const int set = g_snd.engine_set < NENG ? g_snd.engine_set : 0, gas = g_snd.engine_gas & 1; const Eng *e = &engs[set];
    if (!eng_on || set != eng_set) { eng_set = (u8)set; eng_gas = (u8)gas; eng_on = 1; eng_rev = want; eng_fade = 0; er[1].k = 0; er[1].pos = (u32)eng_mark[e->mark] << 16; engine_jump(e, &er[0], &er[1], engine_loop(e, want, gas)); }
    eng_rev += (want - eng_rev) / 3;
    const int rev = eng_rev;
    if (!eng_fade) {
        const int r = ((u32)(rev * engine_cycle(e, er[0].k) * 4) >> 8) * 3695 >> 16, k = engine_loop(e, rev, gas);      /* revs wanted / the loop's own, 256 = the same */
        const int first = er[0].k - ((eng_left[e->mark + k] - eng_left[e->mark + er[0].k]) & 127);
        if (gas != eng_gas || ((r > 272 || r < 240) && k != first)) { eng_gas = (u8)gas; er[1] = er[0]; engine_jump(e, &er[0], &er[1], k); eng_fade = FADE; }
    }
    int in = 64; if (eng_fade) in = fade_in[FADE - eng_fade--];
    for (int i = 0; i < 2; i++) { const int w = i ? 64 - in : in; if (w) { Layer *l = &el[n++]; l->p = eng_data + e->at; l->step = engine_read(e, &er[i], rev, &l->pos); l->vol = eng_vol * w >> 6 & ~1; } }
    return n;
}
static ROM_FN void mix(s8 *out)
{
    static const u8 rain[4] = { 0, 16, 26, 38 };
    const int nl = engine_plan(); int lp = 0, on = nl, say_on = 0;
    const int want[NLOOP] = { g_snd.skid > 48 ? 100 : g_snd.skid * 2, g_snd.horn ? 110 : 0, g_snd.saying ? g_snd.siren * 5 >> 2 : g_snd.siren * 2, g_snd.nitro ? 90 : 0, rain[g_snd.rain & 3] };
    u32 bias = 1024;
    for (int k = 0; k < nl; k++) bias -= el[k].vol >> 1;
    for (int k = 0; k < NLOOP; k++) { loop_vol[k] = (u8)ease(loop_vol[k], want[k] < 0 ? 0 : want[k] & ~1); lp |= loop_vol[k]; bias -= loop_vol[k] >> 1; }
    for (int k = 0; k < NV; k++) if (vc[k].left) { on++; if (!vc[k].wait) bias -= vc[k].vol >> 1; }
    if (g_snd.saying) {
        /* nobody notices a tenth of a second before the first word: time for the main loop to get ahead, or the interrupt would start every line */
        const int wait = say_wait && say_left && (u8)(say_made - say_play) < 6; if (wait) say_wait--; else say_wait = 0;
        if (!wait && say_made == say_play && say_left && !say_busy) say_make();
        say_on = !wait && say_made != say_play;
        if (say_on) { on++; bias -= say_vol >> 1; }
        else if (!say_left && !wait) g_snd.saying = 0;
    }
    if (!(on | lp)) {
        if (quiet_fx < 2) { quiet_fx++; for (int i = 0; i < FR / 4; i++) ((u32 *)out)[i] = 0; }
        return;
    }
    quiet_fx = 0;
    if (!nl) snd_fill(acc, bias * 0x10001u);
    for (int k = 0; k < nl; k++) {
        const Layer *l = &el[k]; if (k) snd_layer(acc, l->p, l->pos, l->step, (u32)l->vol); else snd_first(acc, l->p, l->pos, l->step, (u32)l->vol, bias * 0x10001u);
    }
    for (int k = 0; k < NLOOP; k++) if (loop_vol[k]) {
        snd_voice(acc, (const u32 *)(fx_data + loops[k].at + loop_at[k] * FR), loop_vol[k]);
        if (++loop_at[k] >= loops[k].frames) loop_at[k] = 0;
    }
    for (int k = 0; k < NV; k++) {
        Voice *v = &vc[k]; if (!v->left) continue;
        if (v->wait) { v->wait--; continue; }
        snd_voice(acc, (const u32 *)v->p, v->vol); v->p += FR; v->left--;
    }
    if (say_on) { snd_voice(acc, (const u32 *)say_buf[say_play % SAY_N], say_vol); say_play++; }
    snd_pack((u32 *)out, acc, mix_limit);
}

static ROM_FN void music_make(void) { const u32 k = mus_made % MUS_N; music_tick(mbuf[k]); mphase[k] = mus_ph; mus_made++; }
#ifdef __arm__
ROM_FN int music_ahead(void)                                       /* from the main loop: 1 = it did some work */
{
    if (mus_made - mus_play >= MUS_N - 1) return 0;                /* - 1: the interrupt may come between the two reads */
    mus_busy = 1; music_make(); mus_busy = 0;
    return 1;
}
ROM_FN int music_low(void) { return mus_made - mus_play < MUS_N / 2; }
__attribute__((section(".romcode"))) void sound_init(void)
{
    REG16(0x04000084) = 0x0080;                                    /* sound on */
    REG16(0x04000080) = 0;                                         /* the old Game Boy channels are not used */
    REG16(0x04000082) = 0xB30C;                                    /* A and B at full loudness, both ears, timer 0, queues emptied */
    REG16(0x04000088) = (u16)((REG16(0x04000088) & 0x3FFF) | 0x4000);
    REG32(0x040000C0) = 0x040000A0; REG32(0x040000CC) = 0x040000A4;      /* DMA 1 -> FIFO A, DMA 2 -> FIFO B */
    g_snd.radio_on = 1; g_snd.music_vol = 4; g_snd.sfx_vol = 2; cur = 1; mus_play = (u32)-1; mus_made = 2;       /* two silent ones first */
    for (int i = 0; i < NSTATIONS; i++) mus_at[i] = (u8)((i * 7 + 2) % songs[i].n);      /* you never tune in at the very start */
    REG32(0x040000BC) = (u32)buf; REG16(0x040000C6) = 0xB640; REG32(0x040000C8) = (u32)mbuf; REG16(0x040000D2) = 0xB640;
    REG16(0x04000100) = (u16)(65536 - 1064);
    /* The queues ask for 16 samples every 17024 cycles, 16 1/2 times a refresh. Started here, they ask about 4000 cycles after every second
       VBlank and 4000 before the others: never while sound_vblank starts the DMA over, and always past the half it writes next. */
    while (*(volatile u8 *)0x04000006 != 161) { }
    while (*(volatile u8 *)0x04000006 != 162) { }
    REG16(0x04000102) = 0x0080;
}
ROM_FN void sound_vblank(void)                                     /* from the VBlank interrupt */
{
    cur ^= 1; mus_play++;
    if (!cur) {                                                    /* both halves played: start over */
        REG16(0x040000C6) = 0; REG32(0x040000BC) = (u32)buf; REG16(0x040000C6) = 0xB640;
        REG16(0x040000D2) = 0; REG32(0x040000C8) = (u32)mbuf[mus_play % MUS_N]; REG16(0x040000D2) = 0xB640;
    }
#ifdef NO_SOUND                                                    /* test builds only: what does all the sound cost? */
    return;
#endif
    REG16(0x04000082) = g_snd.sfx_vol == 0 ? 0x3008 : g_snd.sfx_vol == 1 ? 0x3308 : 0x330C;
    sfx_tick();
    mix(buf + (cur ^ 1) * FR);                                     /* the half that plays next */
    music_phase = mphase[mus_play % MUS_N];
    if (!mus_busy && mus_ask != (s16)(music_want() | g_snd.music_vol << 8) && mus_made - mus_play > 2) mus_made = mus_play + 2;
    if (mus_made - mus_play < 2 && !mus_busy) music_make();        /* busy: interrupted in the middle of that very one; it will be ready in time */
}
#endif
#else
void sound_init(void) {}
void sound_vblank(void) {}
#endif
