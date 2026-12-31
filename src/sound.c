/* New York sound.
   DirectSound A (8-bit PCM, 10512 Hz, DMA double-buffered per frame): engine,
   horn, tyre squeal, crashes, doors, footsteps - all synthesised.
   PSG channels 1-4: an original 4-bar radio loop (lead, chords, bass, drums). */
#include "engine.h"
#ifdef __arm__
#define THUMB_FN target("thumb")          /* compact Thumb code for rarely run functions */
#else
#define THUMB_FN unused                   /* PC builds */
#endif
#include "sound.h"

EWRAM_BSS SoundState g_snd;
volatile unsigned music_phase;

#ifndef HOST
#ifndef REG16
#define REG16(a) (*(volatile u16 *)(a))
#endif
#ifndef REG32
#define REG32(a) (*(volatile u32 *)(a))
#endif

#define SAMPLES 176
EWRAM_BSS static s8 mixbuf[2][SAMPLES] __attribute__((aligned(4)));
static int cur;
extern const u8 engine_raw[65*256];                    /* bytes + 128 */
extern const s8 engine_limited[65*256], mix_limited[65536];
extern const u32 skid_loop[2048 + SAMPLES / 4];
extern const u32 engine_seed;
static u32 eng_phase, horn_phase1, horn_phase2, skid_pos;
u32 rng = 0x9E3779B9;                                  /* mix.s uses it too */
static int crash_env, crash_lp, step_env, step_lp, door_env, hit_env, nitro_lp, hit_ph, siren_vol, hit_lp, hit_vol;
static u32 siren_ph, siren_lfo;
static int eng_vol_s;

#define noise() ({ rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; (int)(rng & 255) - 128; })     /* a macro: Thumb and ARM code both use it in place */



/* ------------------------------------------------------------ radio stations */
/* Ten original songs on the PSG: lead (ch1), chord stabs (ch2), bass (ch3 wave), drums (ch4 noise).
   Each song has a verse (A) and a chorus (B) of 4 bars each, played A A B A. A pattern is 64
   sixteenth steps of MIDI note numbers, 0 = rest / sustain; chords are one triad per bar.
   Drums: 1 kick, 2 snare, 3 closed hat, 4 open hat (32 steps, shared by both sections). */
typedef struct {
    u16 step;                 /* sixteenths per VBlank, 16.16 (BPM * 73.15) */
    u8 stab_mask;             /* chord stab when bit (s & 7) is set */
    u8 wave;                  /* bass wavetable */
    const u8 *bass, *lead, *chords, *drums;
    u16 lead_nr, stab_nr;     /* PSG envelope + duty for lead and stabs */
    const u8 *bass_b, *lead_b, *chords_b;   /* the chorus */
} Station;

/* HARBOR FM: synth-pop, 92 BPM, Am - F - C - G */
static const u8 hb_bass[64] = {
    45,0,0,45, 0,0,52,0, 45,0,0,45, 0,0,55,57,  41,0,0,41, 0,0,48,0, 41,0,0,41, 0,0,48,50,
    48,0,0,48, 0,0,55,0, 48,0,0,48, 0,0,52,55,  43,0,0,43, 0,0,50,0, 43,0,47,0, 50,0,52,0 };
static const u8 hb_lead[64] = {
    69,0,72,0, 76,0,0,74, 0,72,0,69, 0,0,0,0,  69,0,72,0, 77,0,0,76, 0,72,0,74, 0,0,0,0,
    76,0,0,79, 0,0,76,0, 74,0,72,0, 0,0,74,0,  71,0,0,74, 0,0,79,0, 78,0,74,0, 71,0,0,0 };
static const u8 hb_chords[12] = { 57,60,64, 53,57,60, 55,60,64, 55,59,62 };
static const u8 hb_drums[32] = { 1,0,3,0, 2,0,3,1, 0,1,3,0, 2,0,3,3,  1,0,3,0, 2,0,3,1, 0,1,3,0, 2,0,3,3 };

/* KICK 104.5: club house, 124 BPM, Fm - Db - Ab - Eb */
static const u8 kk_bass[64] = {
    41,0,53,0, 0,0,53,0, 41,0,53,0, 0,41,53,0,  37,0,49,0, 0,0,49,0, 37,0,49,0, 0,37,49,0,
    44,0,56,0, 0,0,56,0, 44,0,56,0, 0,44,56,0,  39,0,51,0, 0,0,51,0, 39,0,51,0, 0,39,51,53 };
static const u8 kk_lead[64] = {
    72,0,68,0, 65,0,68,0, 72,0,75,0, 72,0,68,0,  73,0,68,0, 65,0,68,0, 73,0,77,0, 73,0,68,0,
    72,0,68,0, 63,0,68,0, 72,0,75,0, 80,0,75,0,  70,0,67,0, 63,0,67,0, 70,0,75,0, 74,0,70,0 };
static const u8 kk_chords[12] = { 53,56,60, 49,53,56, 56,60,63, 51,55,58 };
static const u8 kk_drums[32] = { 1,0,4,0, 2,0,4,0, 1,0,4,0, 2,0,4,3,  1,0,4,0, 2,0,4,0, 1,0,4,1, 2,0,2,4 };

/* IRON 97: guitar rock, 140 BPM, Em - C - G - D */
static const u8 ir_bass[64] = {
    40,0,40,0, 40,0,40,0, 40,0,40,0, 52,0,47,0,  36,0,36,0, 36,0,36,0, 36,0,36,0, 48,0,43,0,
    43,0,43,0, 43,0,43,0, 43,0,43,0, 55,0,50,0,  38,0,38,0, 38,0,38,0, 38,0,38,0, 45,0,47,0 };
static const u8 ir_lead[64] = {
    64,0,0,67, 0,0,69,0, 71,0,69,0, 67,0,64,0,  64,0,0,67, 0,0,72,0, 71,0,69,0, 67,0,0,0,
    67,0,0,71, 0,0,74,0, 72,0,71,0, 67,0,71,0,  69,0,0,66, 0,0,62,0, 66,0,69,0, 71,0,0,0 };
static const u8 ir_chords[12] = { 52,59,64, 48,55,60, 55,62,67, 50,57,62 };
static const u8 ir_drums[32] = { 1,0,3,0, 2,0,3,0, 1,0,1,0, 2,0,3,3,  1,0,3,0, 2,0,3,0, 1,0,1,0, 2,2,2,2 };

/* LOW END 88: laid-back hip-hop, 88 BPM, Dm - Bb - Gm - A */
static const u8 le_bass[64] = {
    38,0,0,0, 0,0,0,38, 0,0,50,0, 0,0,45,0,  46,0,0,0, 0,0,0,46, 0,0,41,0, 0,0,46,0,
    43,0,0,0, 0,0,0,43, 0,0,50,0, 0,0,46,0,  45,0,0,0, 0,0,0,45, 0,0,49,0, 52,0,45,0 };
static const u8 le_lead[64] = {
    74,0,0,0, 0,0,77,0, 0,0,76,0, 74,0,0,0,  72,0,0,0, 0,0,74,0, 0,0,70,0, 0,0,0,0,
    70,0,0,0, 0,0,74,0, 0,0,72,0, 70,0,67,0,  69,0,0,0, 73,0,0,0, 76,0,0,0, 0,0,0,0 };
static const u8 le_chords[12] = { 50,53,57, 46,50,53, 43,46,50, 45,49,52 };
static const u8 le_drums[32] = { 1,0,3,0, 2,0,3,1, 0,1,3,0, 2,0,3,0,  1,0,3,0, 2,0,3,0, 1,0,3,1, 2,0,3,3 };

/* SMOOTH 101: late-night jazz, 100 BPM, Dm7 - G7 - Cmaj7 - Am7, walking bass */
static const u8 sm_bass[64] = {
    38,0,0,0, 41,0,0,0, 45,0,0,0, 44,0,0,0,  43,0,0,0, 47,0,0,0, 50,0,0,0, 49,0,0,0,
    48,0,0,0, 47,0,0,0, 45,0,0,0, 43,0,0,0,  45,0,0,0, 43,0,0,0, 41,0,0,0, 40,0,0,0 };
static const u8 sm_lead[64] = {
    74,0,0,72, 0,0,69,0, 0,0,72,0, 74,0,0,0,  77,0,0,76, 0,0,74,0, 71,0,0,0, 67,0,0,0,
    76,0,0,0, 0,0,74,0, 72,0,71,0, 72,0,0,0,  69,0,0,72, 0,0,76,0, 0,0,79,0, 77,0,76,0 };
static const u8 sm_chords[12] = { 53,57,60, 53,55,59, 52,55,59, 55,57,60 };
static const u8 sm_drums[32] = { 1,0,0,0, 3,0,0,3, 3,0,0,0, 3,0,2,3,  1,0,0,0, 3,0,0,3, 3,0,1,0, 3,0,2,3 };

/* choruses for the first five */
static const u8 hb_bass_b[64] = {
    41,0,0,41, 0,0,48,0, 41,0,0,41, 0,0,48,50,  43,0,0,43, 0,0,50,0, 43,0,0,43, 0,0,50,52,
    40,0,0,40, 0,0,47,0, 40,0,0,40, 0,0,47,48,  45,0,0,45, 0,0,52,0, 45,0,0,45, 0,0,43,40 };
static const u8 hb_lead_b[64] = {
    72,0,0,0, 72,0,74,0, 76,0,0,0, 77,0,76,0,  74,0,0,0, 74,0,76,0, 79,0,0,0, 77,0,76,0,
    76,0,0,0, 74,0,72,0, 71,0,0,0, 67,0,0,0,  69,0,0,0, 72,0,0,0, 76,0,0,0, 0,0,0,0 };
static const u8 hb_chords_b[12] = { 53,57,60, 55,59,62, 52,55,59, 57,60,64 };
static const u8 kk_bass_b[64] = {
    46,0,58,0, 0,0,58,0, 46,0,58,0, 0,46,58,0,  42,0,54,0, 0,0,54,0, 42,0,54,0, 0,42,54,0,
    37,0,49,0, 0,0,49,0, 37,0,49,0, 0,37,49,0,  39,0,51,0, 0,0,51,0, 39,0,51,0, 39,51,39,51 };
static const u8 kk_lead_b[64] = {
    77,0,0,0, 73,0,0,0, 70,0,73,0, 77,0,0,0,  78,0,0,0, 73,0,0,0, 70,0,73,0, 78,0,0,0,
    80,0,0,0, 77,0,0,0, 73,0,77,0, 80,0,0,0,  82,0,0,0, 79,0,0,0, 75,0,79,0, 82,0,80,0 };
static const u8 kk_chords_b[12] = { 58,61,65, 54,58,61, 49,53,56, 51,55,58 };
static const u8 ir_bass_b[64] = {
    45,0,45,0, 45,0,45,0, 45,0,45,0, 57,0,52,0,  41,0,41,0, 41,0,41,0, 41,0,41,0, 53,0,48,0,
    36,0,36,0, 36,0,36,0, 36,0,36,0, 48,0,43,0,  47,0,47,0, 47,0,47,0, 47,0,47,0, 47,0,51,0 };
static const u8 ir_lead_b[64] = {
    76,0,0,0, 76,0,74,0, 76,0,0,0, 79,0,0,0,  77,0,0,0, 77,0,76,0, 74,0,0,0, 72,0,0,0,
    72,0,0,0, 74,0,76,0, 79,0,0,0, 76,0,72,0,  71,0,0,0, 75,0,0,0, 78,0,0,0, 83,0,0,0 };
static const u8 ir_chords_b[12] = { 57,64,69, 53,60,65, 48,55,60, 47,54,59 };
static const u8 le_bass_b[64] = {
    41,0,0,0, 0,0,0,41, 0,0,53,0, 0,0,48,0,  43,0,0,0, 0,0,0,43, 0,0,50,0, 0,0,43,0,
    46,0,0,0, 0,0,0,46, 0,0,53,0, 0,0,46,0,  45,0,0,0, 0,0,0,45, 0,0,49,0, 52,0,45,0 };
static const u8 le_lead_b[64] = {
    77,0,0,0, 0,0,76,0, 0,0,72,0, 0,0,0,0,  79,0,0,0, 0,0,77,0, 0,0,74,0, 0,0,0,0,
    77,0,0,0, 0,0,74,0, 0,0,70,0, 74,0,77,0,  76,0,0,0, 0,0,73,0, 0,0,69,0, 0,0,0,0 };
static const u8 le_chords_b[12] = { 53,57,60, 55,58,62, 46,50,53, 45,49,52 };
static const u8 sm_bass_b[64] = {
    41,0,0,0, 45,0,0,0, 48,0,0,0, 47,0,0,0,  40,0,0,0, 44,0,0,0, 47,0,0,0, 45,0,0,0,
    38,0,0,0, 41,0,0,0, 45,0,0,0, 43,0,0,0,  43,0,0,0, 47,0,0,0, 50,0,0,0, 49,0,0,0 };
static const u8 sm_lead_b[64] = {
    81,0,0,79, 0,0,76,0, 0,0,72,0, 76,0,0,0,  80,0,0,0, 76,0,0,0, 74,0,71,0, 0,0,0,0,
    77,0,0,76, 0,0,74,0, 72,0,0,0, 69,0,0,0,  71,0,0,74, 0,0,77,0, 0,0,79,0, 0,0,0,0 };
static const u8 sm_chords_b[12] = { 53,57,64, 52,56,62, 50,53,60, 53,55,59 };

/* GULL 99.9: reggae, 76 BPM, Am - Dm - Em - Am (one drop, skank on the offbeat) */
static const u8 gl_bass[64] = {
    45,0,0,0, 0,0,45,0, 0,0,48,0, 52,0,0,0,  38,0,0,0, 0,0,38,0, 0,0,41,0, 45,0,0,0,
    40,0,0,0, 0,0,40,0, 0,0,43,0, 47,0,0,0,  45,0,0,0, 0,0,45,0, 0,0,43,0, 40,0,0,0 };
static const u8 gl_lead[64] = {
    76,0,0,0, 0,0,74,0, 72,0,0,0, 69,0,0,0,  74,0,0,0, 0,0,72,0, 69,0,0,0, 65,0,0,0,
    71,0,0,0, 0,0,72,0, 74,0,0,0, 76,0,0,0,  72,0,0,0, 71,0,0,0, 69,0,0,0, 0,0,0,0 };
static const u8 gl_chords[12] = { 57,60,64, 50,53,57, 52,55,59, 57,60,64 };
static const u8 gl_drums[32] = { 3,0,3,0, 3,0,3,1, 2,0,3,0, 3,0,3,0,  3,0,3,0, 3,0,3,1, 2,0,3,0, 3,0,4,0 };
static const u8 gl_bass_b[64] = {
    41,0,0,0, 0,0,41,0, 0,0,45,0, 48,0,0,0,  43,0,0,0, 0,0,43,0, 0,0,47,0, 50,0,0,0,
    40,0,0,0, 0,0,40,0, 0,0,43,0, 47,0,0,0,  45,0,0,0, 0,0,45,0, 0,0,52,0, 45,0,0,0 };
static const u8 gl_lead_b[64] = {
    77,0,0,76, 0,0,72,0, 0,0,69,0, 72,0,0,0,  79,0,0,77, 0,0,74,0, 0,0,71,0, 74,0,0,0,
    76,0,0,0, 74,0,72,0, 71,0,0,0, 67,0,0,0,  69,0,0,0, 0,0,0,0, 72,0,71,0, 69,0,0,0 };
static const u8 gl_chords_b[12] = { 53,57,60, 55,59,62, 52,55,59, 57,60,64 };

/* NEON 106: synthwave, 112 BPM, Cm - Ab - Eb - Bb, driving octave bass */
static const u8 ne_bass[64] = {
    36,0,48,0, 36,0,48,0, 36,0,48,0, 36,0,48,0,  44,0,56,0, 44,0,56,0, 44,0,56,0, 44,0,56,0,
    39,0,51,0, 39,0,51,0, 39,0,51,0, 39,0,51,0,  46,0,58,0, 46,0,58,0, 46,0,58,0, 46,0,58,0 };
static const u8 ne_lead[64] = {
    72,0,75,0, 79,0,0,0, 77,0,75,0, 72,0,0,0,  72,0,75,0, 80,0,0,0, 79,0,77,0, 75,0,0,0,
    70,0,75,0, 79,0,0,0, 82,0,79,0, 75,0,0,0,  74,0,77,0, 82,0,0,0, 81,0,79,0, 77,0,74,0 };
static const u8 ne_chords[12] = { 48,51,55, 44,48,51, 51,55,58, 46,50,53 };
static const u8 ne_drums[32] = { 1,0,3,0, 2,0,3,0, 1,0,3,0, 2,0,3,3,  1,0,3,0, 2,0,3,0, 1,0,3,1, 2,0,4,0 };
static const u8 ne_bass_b[64] = {
    41,0,53,0, 41,0,53,0, 41,0,53,0, 41,0,53,0,  44,0,56,0, 44,0,56,0, 44,0,56,0, 44,0,56,0,
    46,0,58,0, 46,0,58,0, 46,0,58,0, 46,0,58,0,  43,0,55,0, 43,0,55,0, 43,0,55,0, 47,0,50,0 };
static const u8 ne_lead_b[64] = {
    77,0,0,0, 80,0,0,0, 84,0,0,0, 82,0,80,0,  80,0,0,0, 79,0,0,0, 75,0,0,0, 72,0,0,0,
    74,0,0,0, 77,0,0,0, 82,0,0,0, 81,0,79,0,  79,0,0,0, 0,0,0,0, 74,0,77,0, 79,0,0,0 };
static const u8 ne_chords_b[12] = { 53,56,60, 44,48,51, 46,50,53, 43,47,50 };

/* RIOT 94.1: punk, 172 BPM, E - C - D - B, power chords and eighth-note bass */
static const u8 ri_bass[64] = {
    40,0,40,0, 40,0,40,0, 40,0,40,0, 40,0,40,0,  36,0,36,0, 36,0,36,0, 36,0,36,0, 36,0,36,0,
    38,0,38,0, 38,0,38,0, 38,0,38,0, 38,0,38,0,  47,0,47,0, 47,0,47,0, 47,0,47,0, 47,0,47,0 };
static const u8 ri_lead[64] = {
    76,0,76,0, 74,0,76,0, 79,0,0,0, 76,0,0,0,  72,0,72,0, 71,0,72,0, 76,0,0,0, 72,0,0,0,
    74,0,74,0, 72,0,74,0, 78,0,0,0, 74,0,0,0,  71,0,71,0, 69,0,71,0, 75,0,0,0, 71,0,0,0 };
static const u8 ri_chords[12] = { 52,59,64, 48,55,60, 50,57,62, 47,54,59 };
static const u8 ri_drums[32] = { 1,0,3,0, 2,0,3,0, 1,0,1,0, 2,0,3,0,  1,0,3,0, 2,0,3,0, 1,1,1,0, 2,2,2,2 };
static const u8 ri_bass_b[64] = {
    45,0,45,0, 45,0,45,0, 45,0,45,0, 45,0,45,0,  45,0,45,0, 45,0,45,0, 45,0,45,0, 45,0,45,0,
    48,0,48,0, 48,0,48,0, 48,0,48,0, 48,0,48,0,  47,0,47,0, 47,0,47,0, 47,0,47,0, 47,47,47,47 };
static const u8 ri_lead_b[64] = {
    81,0,0,0, 79,0,76,0, 81,0,0,0, 79,0,76,0,  81,0,81,0, 83,0,81,0, 79,0,0,0, 76,0,0,0,
    72,0,0,0, 76,0,79,0, 84,0,0,0, 79,0,0,0,  78,0,0,0, 75,0,78,0, 83,0,0,0, 0,0,0,0 };
static const u8 ri_chords_b[12] = { 45,52,57, 45,52,57, 48,55,60, 47,54,59 };

/* FUNK 102.7: disco-funk, 116 BPM, Em7 - A7 vamp, octave bass and offbeat open hats */
static const u8 fu_bass[64] = {
    40,0,52,0, 0,40,52,0, 40,0,52,50, 0,52,40,0,  45,0,57,0, 0,45,57,0, 45,0,57,55, 0,57,45,0,
    40,0,52,0, 0,40,52,0, 40,0,52,50, 0,52,40,0,  45,0,57,0, 0,45,57,0, 45,0,55,57, 0,52,50,0 };
static const u8 fu_lead[64] = {
    0,0,76,0, 74,0,0,71, 0,0,74,0, 0,0,0,0,  0,0,76,0, 79,0,0,76, 0,0,73,0, 0,0,0,0,
    0,0,76,0, 74,0,0,71, 0,0,74,0, 76,0,79,0,  81,0,0,79, 0,0,76,0, 73,0,0,0, 0,0,0,0 };
static const u8 fu_chords[12] = { 52,55,62, 55,57,61, 52,55,62, 55,57,61 };
static const u8 fu_drums[32] = { 1,0,4,0, 2,0,4,0, 1,0,4,0, 2,0,4,3,  1,0,4,0, 2,0,4,0, 1,0,4,0, 2,0,2,4 };
static const u8 fu_bass_b[64] = {
    48,0,0,48, 0,0,55,0, 48,0,0,48, 0,0,55,0,  47,0,0,47, 0,0,54,0, 47,0,0,47, 0,0,54,0,
    45,0,0,45, 0,0,52,0, 45,0,0,45, 0,0,52,0,  47,0,51,0, 54,0,51,0, 47,0,0,0, 54,0,51,0 };
static const u8 fu_lead_b[64] = {
    79,0,0,0, 76,0,72,0, 0,0,76,0, 79,0,0,0,  78,0,0,0, 74,0,71,0, 0,0,74,0, 78,0,0,0,
    76,0,0,0, 72,0,69,0, 0,0,72,0, 76,0,0,0,  75,0,0,0, 78,0,0,0, 81,0,0,0, 78,0,75,0 };
static const u8 fu_chords_b[12] = { 55,60,64, 54,59,62, 52,57,60, 51,54,59 };

/* HERITAGE 90.5: classical, 84 BPM, C - Am - F - G, flowing arpeggios, no drums */
static const u8 he_bass[64] = {
    36,0,0,0, 0,0,0,0, 43,0,0,0, 0,0,0,0,  45,0,0,0, 0,0,0,0, 40,0,0,0, 0,0,0,0,
    41,0,0,0, 0,0,0,0, 36,0,0,0, 0,0,0,0,  43,0,0,0, 0,0,0,0, 38,0,0,0, 43,0,0,0 };
static const u8 he_lead[64] = {
    60,64,67,72, 67,64,60,64, 67,72,76,72, 67,64,67,72,  57,60,64,69, 64,60,57,60, 64,69,72,69, 64,60,64,69,
    53,57,60,65, 60,57,53,57, 60,65,69,65, 60,57,60,65,  55,59,62,67, 62,59,55,59, 62,67,71,67, 62,59,62,67 };
static const u8 he_chords[12] = { 60,64,67, 57,60,64, 53,57,60, 55,59,62 };
static const u8 he_drums[32] = { 0 };
static const u8 he_bass_b[64] = {
    38,0,0,0, 0,0,0,0, 45,0,0,0, 0,0,0,0,  43,0,0,0, 0,0,0,0, 38,0,0,0, 0,0,0,0,
    40,0,0,0, 0,0,0,0, 47,0,0,0, 0,0,0,0,  45,0,0,0, 0,0,0,0, 40,0,0,0, 45,0,0,0 };
static const u8 he_lead_b[64] = {
    62,65,69,74, 69,65,62,65, 69,74,77,74, 69,65,69,74,  59,62,67,71, 67,62,59,62, 67,71,74,71, 67,62,67,71,
    64,67,71,76, 71,67,64,67, 71,76,79,76, 71,67,71,76,  69,72,76,81, 76,72,69,72, 76,72,69,64, 69,0,0,0 };
static const u8 he_chords_b[12] = { 50,53,57, 55,59,62, 52,55,59, 57,60,64 };

/* Music that is not the radio's (v3.11): the title theme (noir, 96 BPM), quiet scenes (66 BPM), dark ones (76 BPM),
   the credits (104 BPM) and the two bars after a job. Same format; the two scene songs play with a softer bass. */
static const u8 tt_bass[64] = { 45,0,0,0,0,0,45,0,52,0,0,0,45,0,43,0,41,0,0,0,0,0,41,0,48,0,0,0,41,0,40,0,38,0,0,0,0,0,38,0,45,0,0,0,50,0,48,0,40,0,0,0,0,0,40,0,47,0,0,0,44,0,47,0 };
static const u8 tt_lead[64] = { 69,0,0,0,72,0,0,0,76,0,0,0,74,0,72,0,77,0,0,0,0,0,76,0,72,0,0,0,69,0,0,0,74,0,0,0,77,0,0,0,81,0,0,0,79,0,77,0,76,0,0,0,0,0,0,0,80,0,0,0,76,0,0,0 };
static const u8 tt_chords[12] = { 57,60,64,53,57,60,50,53,57,52,56,59 };
static const u8 tt_drums[32] = { 1,0,3,0,2,0,3,0,0,0,1,0,2,0,3,3,1,0,3,0,2,0,3,0,0,1,1,0,2,0,4,0 };
static const u8 tt_bass_b[64] = { 48,0,0,0,0,0,48,0,55,0,0,0,48,0,47,0,43,0,0,0,0,0,43,0,50,0,0,0,43,0,42,0,41,0,0,0,0,0,41,0,48,0,0,0,41,0,0,0,40,0,0,0,0,0,40,0,47,0,0,0,40,0,44,0 };
static const u8 tt_lead_b[64] = { 79,0,0,0,0,0,76,0,72,0,0,0,76,0,0,0,74,0,0,0,0,0,71,0,67,0,0,0,71,0,74,0,72,0,0,0,0,0,69,0,65,0,0,0,69,0,72,0,71,0,0,0,68,0,0,0,71,0,0,0,76,0,0,0 };
static const u8 tt_chords_b[12] = { 60,64,67,55,59,62,53,57,60,52,56,59 };
static const u8 wm_bass[64] = { 48,0,0,0,0,0,0,0,43,0,0,0,0,0,0,0,45,0,0,0,0,0,0,0,40,0,0,0,0,0,0,0,41,0,0,0,0,0,0,0,48,0,0,0,0,0,0,0,43,0,0,0,0,0,0,0,47,0,0,0,0,0,0,0 };
static const u8 wm_lead[64] = { 67,0,0,0,72,0,0,0,76,0,0,0,0,0,0,0,74,0,0,0,72,0,0,0,69,0,0,0,0,0,0,0,69,0,0,0,72,0,0,0,77,0,0,0,76,0,0,0,74,0,0,0,0,0,0,0,71,0,0,0,0,0,0,0 };
static const u8 wm_chords[12] = { 60,64,67,57,60,64,53,57,60,55,59,62 };
static const u8 wm_bass_b[64] = { 45,0,0,0,0,0,0,0,52,0,0,0,0,0,0,0,41,0,0,0,0,0,0,0,48,0,0,0,0,0,0,0,38,0,0,0,0,0,0,0,45,0,0,0,0,0,0,0,43,0,0,0,0,0,0,0,50,0,0,0,47,0,0,0 };
static const u8 wm_lead_b[64] = { 76,0,0,0,0,0,74,0,72,0,0,0,0,0,0,0,72,0,0,0,0,0,69,0,65,0,0,0,0,0,0,0,69,0,0,0,0,0,74,0,77,0,0,0,0,0,0,0,74,0,0,0,0,0,71,0,67,0,0,0,0,0,0,0 };
static const u8 wm_chords_b[12] = { 57,60,64,53,57,60,50,53,57,55,59,62 };
static const u8 dk_bass[64] = { 38,0,0,38,0,0,0,0,38,0,0,38,0,0,41,0,38,0,0,38,0,0,0,0,38,0,0,38,0,0,36,0,46,0,0,46,0,0,0,0,46,0,0,46,0,0,41,0,45,0,0,45,0,0,0,0,45,0,0,45,0,0,40,0 };
static const u8 dk_lead[64] = { 62,0,0,0,0,0,0,0,65,0,0,0,64,0,0,0,62,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,65,0,0,0,0,0,0,0,70,0,0,0,69,0,0,0,69,0,0,0,0,0,0,0,61,0,0,0,64,0,0,0 };
static const u8 dk_chords[12] = { 50,53,57,50,53,57,46,50,53,45,49,52 };
static const u8 dk_drums[32] = { 1,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0 };
static const u8 dk_bass_b[64] = { 43,0,0,43,0,0,0,0,43,0,0,43,0,0,38,0,38,0,0,38,0,0,0,0,38,0,0,38,0,0,41,0,46,0,0,46,0,0,0,0,46,0,0,46,0,0,41,0,45,0,0,45,0,0,0,0,45,0,0,45,0,0,45,0 };
static const u8 dk_lead_b[64] = { 70,0,0,0,0,0,0,0,67,0,0,0,65,0,0,0,65,0,0,0,0,0,0,0,62,0,0,0,0,0,0,0,62,0,0,0,0,0,0,0,65,0,0,0,70,0,0,0,69,0,0,0,0,0,0,0,0,0,0,0,61,0,0,0 };
static const u8 dk_chords_b[12] = { 43,46,50,50,53,57,46,50,53,45,49,52 };
static const u8 en_bass[64] = { 48,0,0,48,0,0,55,0,48,0,0,48,0,0,52,0,43,0,0,43,0,0,50,0,43,0,0,43,0,0,47,0,45,0,0,45,0,0,52,0,45,0,0,45,0,0,48,0,41,0,0,41,0,0,48,0,41,0,0,41,0,0,43,0 };
static const u8 en_lead[64] = { 76,0,0,0,79,0,0,0,84,0,0,0,83,0,79,0,79,0,0,0,0,0,74,0,71,0,0,0,74,0,0,0,72,0,0,0,76,0,0,0,81,0,0,0,79,0,76,0,77,0,0,0,0,0,76,0,72,0,0,0,69,0,72,0 };
static const u8 en_chords[12] = { 60,64,67,55,59,62,57,60,64,53,57,60 };
static const u8 en_bass_b[64] = { 45,0,0,45,0,0,52,0,45,0,0,45,0,0,48,0,41,0,0,41,0,0,48,0,41,0,0,41,0,0,45,0,48,0,0,48,0,0,55,0,48,0,0,48,0,0,47,0,43,0,0,43,0,0,50,0,43,0,0,47,0,0,50,0 };
static const u8 en_lead_b[64] = { 81,0,0,0,0,0,79,0,76,0,0,0,72,0,0,0,77,0,0,0,0,0,76,0,72,0,0,0,69,0,0,0,79,0,0,0,0,0,76,0,72,0,0,0,76,0,0,0,74,0,0,0,79,0,0,0,83,0,0,0,79,0,0,0 };
static const u8 en_chords_b[12] = { 57,60,64,53,57,60,60,64,67,55,59,62 };
static const u8 ps_bass[32] = { 48,0,0,0,48,0,0,52,0,0,55,0,0,0,0,0,43,0,43,0,45,0,47,0,48,0,0,0,0,0,0,0 };
static const u8 ps_lead[32] = { 67,0,67,0,72,0,0,76,0,0,79,0,0,0,0,0,79,0,79,0,81,0,83,0,84,0,0,0,0,0,0,0 };
static const u8 ps_chords[12] = { 60,64,67,60,64,67,60,64,67,60,64,67 };
static const u8 ps_drums[32] = { 1,0,0,0,2,0,0,1,0,0,2,0,0,0,0,0,2,0,2,0,2,0,2,0,1,0,4,0,0,0,0,0 };
/* v3.13: every lead and chord is a plain 50% square, the roundest the chip has (they were 25 and 75%, which buzz), and quieter */
static const Station stations[NSTATIONS + NTRACKS] = {
    { 6730, 0x44, 0, hb_bass, hb_lead, hb_chords, hb_drums, 0x7700 | 0x0080, 0x4100 | 0x0080, hb_bass_b, hb_lead_b, hb_chords_b },
    { 9071, 0x88, 1, kk_bass, kk_lead, kk_chords, kk_drums, 0x5100 | 0x0080, 0x3100 | 0x0080, kk_bass_b, kk_lead_b, kk_chords_b },
    { 10241, 0x11, 1, ir_bass, ir_lead, ir_chords, ir_drums, 0x8700 | 0x0080, 0x5300 | 0x0080, ir_bass_b, ir_lead_b, ir_chords_b },
    { 6437, 0x10, 0, le_bass, le_lead, le_chords, le_drums, 0x6600 | 0x0080, 0x3200 | 0x0080, le_bass_b, le_lead_b, le_chords_b },
    { 7315, 0x48, 2, sm_bass, sm_lead, sm_chords, sm_drums, 0x5500 | 0x0080, 0x3300 | 0x0080, sm_bass_b, sm_lead_b, sm_chords_b },
    { 5559, 0x10, 2, gl_bass, gl_lead, gl_chords, gl_drums, 0x6500 | 0x0080, 0x4100 | 0x0080, gl_bass_b, gl_lead_b, gl_chords_b },
    { 8193, 0x55, 0, ne_bass, ne_lead, ne_chords, ne_drums, 0x7600 | 0x0080, 0x3100 | 0x0080, ne_bass_b, ne_lead_b, ne_chords_b },
    { 12582, 0x55, 1, ri_bass, ri_lead, ri_chords, ri_drums, 0x8600 | 0x0080, 0x5200 | 0x0080, ri_bass_b, ri_lead_b, ri_chords_b },
    { 8485, 0x22, 1, fu_bass, fu_lead, fu_chords, fu_drums, 0x6200 | 0x0080, 0x3100 | 0x0080, fu_bass_b, fu_lead_b, fu_chords_b },
    { 6145, 0x01, 2, he_bass, he_lead, he_chords, he_drums, 0x4300 | 0x0080, 0x3500 | 0x0080, he_bass_b, he_lead_b, he_chords_b },
    { 7022, 0x44, 0, tt_bass, tt_lead, tt_chords, tt_drums, 0x6700 | 0x0080, 0x3200 | 0x0080, tt_bass_b, tt_lead_b, tt_chords_b },
    { 4828, 0x55, 2, wm_bass, wm_lead, wm_chords, he_drums, 0x4700 | 0x0080, 0x2300 | 0x0080, wm_bass_b, wm_lead_b, wm_chords_b },
    { 5559, 0x01, 2, dk_bass, dk_lead, dk_chords, dk_drums, 0x3700 | 0x0080, 0x2500 | 0x0080, dk_bass_b, dk_lead_b, dk_chords_b },
    { 7608, 0x44, 0, en_bass, en_lead, en_chords, tt_drums, 0x6600 | 0x0080, 0x3200 | 0x0080, en_bass_b, en_lead_b, en_chords_b },
    { 10095, 0x11, 0, ps_bass, ps_lead, ps_chords, ps_drums, 0x8700 | 0x0080, 0x5300 | 0x0080, ps_bass, ps_lead, ps_chords },
};
/* bass wavetables: triangle, full and round (v3.13; it was a growling square), sine-like */
static const u32 bass_waves[3][4] = {
    { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 },
    { 0xFFEFDE9B, 0xB9EDFEFF, 0x00102164, 0x46120100 },
    { 0xCBA98877, 0xFFFEEDDC, 0x34567788, 0x00011223 },
};
static u32 mus_acc; static int mus_step = -1, chord_tog, cur_station = -1, mus_loop;

static __attribute__((noinline, section(".romcode"), THUMB_FN)) void load_wave(int w)
{
    REG16(0x04000070) = 0x0040;          /* write the bank that is not playing */
    for (int i = 0; i < 4; i++) REG32(0x04000090 + i * 4) = bass_waves[w][i];
    REG16(0x04000070) = 0x0000;
}

static void psg_init(void)
{
    REG16(0x04000084) = 0x0080;          /* master on */
    REG16(0x04000080) = 0xFF77;          /* PSG L/R vol 7, all channels both sides */
    REG16(0x04000060) = 0x0008;          /* ch1 no sweep */
    load_wave(0);
}

static __attribute__((noinline, section(".romcode"), THUMB_FN)) void psg_silence(void)
{
    REG16(0x04000062) = 0; REG16(0x04000068) = 0; REG16(0x04000070) = 0; REG16(0x04000078) = 0;
    REG16(0x04000064) = 0x8000; REG16(0x0400006C) = 0x8000; REG16(0x0400007C) = 0x8000;
}

/* Volumes (v3.11): the hardware mixes, so they cost nothing. Music 0..4 is the PSG's master level, effects 0..2 the
   sampled channel's off / half / full. */
EWRAM_BSS static int vol_look, vol_set, hiss, hiss_set, radio_step_at, radio_loop_at;
static const u8 psg_level[5] = { 7, 1, 3, 5, 7 };             /* music off: the level is the rain's */
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void set_volumes(void)
{
    const int mv = g_snd.music_vol > 4 ? 4 : g_snd.music_vol, sv_ = g_snd.sfx_vol > 2 ? 2 : g_snd.sfx_vol;
    if (vol_set == 1 + mv + sv_ * 8) return;
    vol_set = 1 + mv + sv_ * 8; hiss_set = 0;
    REG16(0x04000080) = 0xFF00 | psg_level[mv] * 0x11;
    REG16(0x04000082) = sv_ == 2 ? 0x0306 : sv_ == 1 ? 0x0302 : 0x0002;
}
/* Rain: a steady hiss on the noise channel. A drum hit borrows the channel; the hiss is back a moment later. */
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void rain_tick(void)
{
    static const u8 up[5] = { 1, 6, 3, 2, 1 };                 /* the same loudness at every music level */
    int v = g_snd.sfx_vol ? g_snd.rain * up[g_snd.music_vol > 4 ? 4 : g_snd.music_vol] : 0;
    if (hiss > 0) { if (--hiss == 0) hiss_set = 0; return; }
    if (v > 15) v = 15;
    if (hiss_set == v + 1) return;
    if (!v && !hiss_set) { hiss_set = 1; return; }
    hiss_set = v + 1;
    REG16(0x04000078) = (u16)(v << 12); REG16(0x0400007C) = 0x8000 | 0x0021;
}
/* high notes a step or two quieter: they carry further (v3.13) */
static __attribute__((noinline, section(".romcode"), THUMB_FN)) u16 psg_soft(int nr, int note)
{
    int less = note > 79 ? 2 : note > 74 ? 1 : 0;
    while (less && nr >= 0x3000) { nr -= 0x1000; less--; }
    return (u16)nr;
}
/* runs once per VBlank: tiny, so it lives in ROM to save IWRAM */
__attribute__((noinline, section(".romcode"), THUMB_FN)) static void music_tick(void)
{
    if ((++vol_look & 15) == 0) set_volumes();
    if (g_snd.rain || hiss || hiss_set != 1) rain_tick();
    int st = g_snd.jingle ? NSTATIONS + NTRACKS - 1 : g_snd.track ? NSTATIONS + g_snd.track - 1 : g_snd.radio_on ? g_snd.station : -1;
    if (!g_snd.music_vol) { st = -1; g_snd.jingle = 0; }
    if (cur_station >= 0 && cur_station < NSTATIONS && st != cur_station) { radio_step_at = cur_station << 8 | (mus_step + 1); radio_loop_at = mus_loop; }
    if (st < 0) {
        if (cur_station >= 0) { psg_silence(); hiss_set = 0; mus_step = -1; cur_station = -1; }
        return;
    }
    if (st >= NSTATIONS + NTRACKS) st = 0;
    if (st != cur_station) {             /* retune: new wavetable, start the loop over; the radio goes on where another tune cut in */
        psg_silence(); hiss_set = 0; load_wave(stations[st].wave);
        cur_station = st; mus_step = -1; mus_acc = 0; chord_tog = 0; mus_loop = 0;
        if (st == radio_step_at >> 8) { mus_step = (radio_step_at & 255) - 1; mus_loop = radio_loop_at; }
        radio_step_at = 0xffff;
    }
    const Station *S = &stations[st];
    mus_acc += S->step;
    /* Publish one atomic sample of the same clock that drives the drums. */
    music_phase = (((mus_step < 0 ? 0u : (unsigned)mus_step) << 16) + mus_acc) & 0x7ffff;
    if (mus_acc < 65536 && mus_step >= 0) return;
    mus_acc &= 0xFFFF;
    mus_step = (mus_step + 1) & 63;
    if (mus_step == 32 && st == NSTATIONS + NTRACKS - 1) { g_snd.jingle = 0; return; }        /* two bars, then whatever played before */
    if (mus_step == 0) mus_loop++;
    int s = mus_step, chorus = (mus_loop & 3) == 2;    /* verse, verse, chorus, verse */
    const u8 *lead = chorus ? S->lead_b : S->lead, *bass = chorus ? S->bass_b : S->bass, *chords = chorus ? S->chords_b : S->chords;
    if (lead[s]) {
        REG16(0x04000062) = psg_soft(S->lead_nr, lead[s]);
        REG16(0x04000064) = 0x8000 | psg_sq[lead[s]];
    }
    if ((S->stab_mask >> (s & 7)) & 1) {                /* chord stabs, arpeggiated */
        int n = chords[(s >> 4) * 3 + chord_tog] + 12;
        if (++chord_tog == 3) chord_tog = 0;
        REG16(0x04000068) = psg_soft(S->stab_nr, n);
        REG16(0x0400006C) = 0x8000 | psg_sq[n];
    }
    if (bass[s]) {
        REG16(0x04000070) = 0x0080;
        REG16(0x04000072) = st == NSTATIONS + TRACK_WARM - 1 || st == NSTATIONS + TRACK_DARK - 1 ? 0x4000 : 0x2000;      /* 50% under a talk, else 100% */
        REG16(0x04000074) = 0x8000 | psg_wave[bass[s] - 12];
    }
    int d = S->drums[s & 31];
    if (d) hiss = 7;
    if (d == 1)      { REG16(0x04000078) = 0x9200; REG16(0x0400007C) = 0x8000 | 0x0071; }  /* kick */
    else if (d == 2) { REG16(0x04000078) = 0x5200; REG16(0x0400007C) = 0x8000 | 0x0054; }  /* snare */
    else if (d == 3) { REG16(0x04000078) = 0x2100; REG16(0x0400007C) = 0x8000 | 0x0021; }  /* closed hat */
    else if (d == 4) { REG16(0x04000078) = 0x2300; REG16(0x0400007C) = 0x8000 | 0x0021; }  /* open hat */
}

__attribute__((section(".romcode"))) void sound_init(void)   /* runs once: ROM, not IWRAM */
{
    psg_init();
    rng = engine_seed;
    REG16(0x04000082) = 0x0B06;          /* PSG 100%, DSA 100% to L+R, timer 0, reset FIFO */
    REG16(0x04000088) = (u16)((REG16(0x04000088) & 0x3FFF) | 0x4000);    /* the chip mixes at 65 kHz (v3.13; at its usual 32 kHz high notes grate) */
    REG16(0x04000100) = (u16)(65536 - 1596);   /* timer 0: 10512 Hz */
    REG16(0x04000102) = 0x0080;
    REG32(0x040000C0) = 0x040000A0;      /* DMA1 dest = FIFO A */
    g_snd.radio_on = 1; g_snd.music_vol = 4; g_snd.sfx_vol = 2;
}

/* ------------------------------------------------------------ gunfire voices */
/* Each shot = sharp crack (bright noise) + body (filtered noise) + boom (sine with a falling
   pitch) + room tail (dark noise, slow decay). Per-weapon recipes; two voices so the player's
   and the cops' shots can overlap. Envelopes are 8.8 fixed point, decaying by e -= e >> k. */
typedef struct { u8 crack, kc, body, kb, lpb, boom, kbo, tail, kt, lpt; u16 f0, f1; } GunRecipe;
static const GunRecipe recipes[7] = {
    { 0 },
    {  56, 4,  84, 8, 2,  88,  9, 24, 11, 4, 170, 60 },    /* pistol: a short crack over a dry thump */
    {  40, 4,  62, 8, 2,  52,  8, 16, 10, 4, 200, 90 },    /* SMG: light and tight, so bursts stay crisp */
    {  58, 5, 104, 9, 3, 122, 10, 46, 12, 5,  80, 30 },    /* shotgun: deep blast, long rolling tail */
    {  70, 3,  88, 8, 2,  84,  9, 40, 12, 5, 230, 52 },    /* rifle: a harder snap, long echo */
    {  50, 6, 108, 10, 3, 127, 11, 60, 12, 5,  70, 24 },   /* explosion */
    {  30, 6, 100, 11, 3, 100, 10, 70, 12, 5,  55, 28 },   /* rocket launch: thump and a long breathy whoosh */
};
typedef struct { int ec, eb, ebo, et, lb, lt; u32 ph, f, f1; u8 kc, kb, kbo, kt, lpb, lpt; } GunVoice;
EWRAM_BSS static GunVoice gv[2]; static int gv_next;

__attribute__((noinline, section(".romcode"))) static void gun_trigger(int type, int vol)   /* once per shot: ROM */
{
    const GunRecipe *r = &recipes[type];
    GunVoice *v = &gv[gv_next]; gv_next ^= 1;
    v->ec = r->crack * vol << 2; v->eb = r->body * vol << 2; v->ebo = r->boom * vol << 2; v->et = r->tail * vol << 2;
    v->kc = r->kc; v->kb = r->kb; v->kbo = r->kbo; v->kt = r->kt; v->lpb = r->lpb; v->lpt = r->lpt;
    v->f = (u32)r->f0 * 408568u; v->f1 = (u32)r->f1 * 408568u; v->ph = 0;   /* Hz -> 32-bit phase step */
}

/* v3.3: every half of acc holds its sample + 0x8000 while mixing. Then no sum ever borrows from the other half, so the busy
   voices add two samples with one load and one store (the rare ones still add halfword by halfword). */
s16 acc[SAMPLES] __attribute__((aligned(4)));
typedef u32 __attribute__((may_alias)) au32;
#define ACC_BIAS 0x80008000u
/* ------------------------------------------------------------ effect synth */
/* Each effect is a few notes: waveform, start -> end pitch (exponential glide), volume and an
   exponential decay (time constant 2^decay samples). Notes can start a few frames apart. */
enum { W_SINE, W_SQUARE, W_NOISE_LO, W_NOISE_HI, W_TRI };
typedef struct { u8 delay, wave; u16 f0, f1; u8 vol, decay, glide; } SfxNote;   /* vol 0 = end */
/* v3.13, softer (players found them harsh): round waves instead of square ones, muffled noise instead of bare hiss, nothing
   above 3 kHz (it rang close to, or past, the 5.2 kHz the mixer can play) and less of everything that comes often. */
static const SfxNote sfx_tune[] = { {0, W_NOISE_LO, 0, 0, 26, 11, 0}, {0, W_SINE, 1500, 300, 16, 11, 9}, {0} };
static const SfxNote sfx_pickup[] = { {0, W_SINE, 988, 988, 52, 10, 0}, {4, W_SINE, 1319, 1319, 54, 11, 0}, {4, W_SINE, 659, 659, 20, 10, 0}, {0} };
static const SfxNote sfx_glass[] = { {0, W_NOISE_LO, 0, 0, 44, 10, 0}, {0, W_NOISE_HI, 0, 0, 20, 9, 0}, {2, W_SINE, 2650, 2600, 22, 8, 12}, {5, W_SINE, 2100, 2060, 20, 8, 12},
                                     {8, W_SINE, 2900, 2850, 14, 8, 12}, {0} };
static const SfxNote sfx_start[] = { {0, W_NOISE_LO, 0, 0, 42, 9, 0}, {5, W_NOISE_LO, 0, 0, 40, 9, 0}, {10, W_NOISE_LO, 0, 0, 38, 9, 0},
                                     {15, W_NOISE_LO, 0, 0, 36, 9, 0}, {20, W_TRI, 50, 95, 60, 12, 12}, {0} };
/* cat: a short rising-then-falling mew */
static const SfxNote sfx_meow[] = { {0, W_TRI, 620, 1100, 28, 11, 9}, {6, W_TRI, 1100, 560, 32, 11, 10}, {6, W_SINE, 1500, 900, 8, 11, 10}, {0} };
static const SfxNote sfx_pass[] = { {0, W_TRI, 523, 523, 56, 12, 0}, {6, W_TRI, 659, 659, 56, 12, 0}, {12, W_TRI, 784, 784, 56, 12, 0},
                                    {18, W_TRI, 1047, 1047, 58, 13, 0}, {18, W_SINE, 523, 523, 30, 13, 0}, {0} };
static const SfxNote sfx_fail[] = { {0, W_TRI, 392, 392, 58, 12, 0}, {9, W_TRI, 370, 370, 58, 12, 0}, {18, W_TRI, 349, 349, 58, 12, 0},
                                    {27, W_TRI, 330, 300, 62, 13, 13}, {0} };
static const SfxNote sfx_yelp[] = { {0, W_TRI, 760, 340, 40, 11, 10}, {0, W_SINE, 1000, 460, 16, 11, 10}, {0} };
static const SfxNote sfx_cash[] = { {0, W_TRI, 1319, 1319, 34, 9, 0}, {3, W_TRI, 1760, 1760, 30, 9, 0}, {6, W_SINE, 2093, 2093, 40, 11, 0}, {0} };
static const SfxNote sfx_ricochet[] = { {0, W_SINE, 2200, 700, 26, 11, 11}, {0, W_NOISE_LO, 0, 0, 24, 8, 0}, {0} };
/* weapon mechanics, played after the shot itself */
static const SfxNote sfx_pump[] = { {16, W_NOISE_LO, 0, 0, 52, 8, 0}, {16, W_TRI, 700, 500, 24, 8, 8},          /* shotgun: rack back... */
                                    {23, W_NOISE_LO, 0, 0, 60, 8, 0}, {23, W_TRI, 500, 850, 26, 8, 8}, {0} };  /* ...and forward */
static const SfxNote sfx_bolt[] = { {18, W_NOISE_LO, 0, 0, 44, 8, 0}, {18, W_TRI, 1000, 750, 18, 7, 8},
                                    {25, W_NOISE_LO, 0, 0, 52, 8, 0}, {25, W_TRI, 750, 1100, 20, 7, 8}, {0} };
static const SfxNote sfx_shell[] = { {12, W_SINE, 2900, 2850, 7, 9, 0}, {15, W_SINE, 2500, 2450, 5, 8, 0}, {0} };   /* brass on the pavement */
static const SfxNote sfx_launch[] = { {0, W_NOISE_LO, 0, 0, 52, 12, 0}, {0, W_SINE, 260, 900, 22, 12, 11}, {0} };
static const SfxNote sfx_dry[] = { {0, W_TRI, 1300, 1000, 30, 7, 8}, {0, W_NOISE_LO, 0, 0, 34, 6, 0}, {0} };     /* empty: click */
static const SfxNote sfx_swap[] = { {0, W_NOISE_LO, 0, 0, 34, 7, 0}, {3, W_TRI, 900, 650, 20, 7, 8}, {0} };     /* weapon switch */
static const SfxNote *const sfx_list[NSFX] = { sfx_tune, sfx_pickup, sfx_glass, sfx_start, sfx_pass,
                                               sfx_fail, sfx_yelp, sfx_cash, sfx_ricochet, sfx_meow,
                                               sfx_pump, sfx_bolt, sfx_shell, sfx_launch, sfx_dry, sfx_swap };
typedef struct { u32 ph, f, f1; int env, lp; u8 wave, decay, glide; } SfxVoice;
#define NSV 4
EWRAM_BSS static SfxVoice sv[NSV]; static int sv_next;
typedef struct { const SfxNote *n; u8 wait; } SfxPend;
EWRAM_BSS static SfxPend sfx_pend[8];
static int sfx_pending, active_voices;

/* once per VBlank: start effects that were asked for, and notes whose delay has come */
__attribute__((noinline, section(".romcode"), THUMB_FN)) static void sfx_tick(void)
{
    sfx_pending = 0;
    int m = g_snd.sfx;
    if (m) {
        g_snd.sfx = 0;
        for (int k = 0; k < NSFX; k++) if ((m >> k) & 1)
            for (int j = 0; j < 8; j++) if (!sfx_pend[j].n) { sfx_pend[j].n = sfx_list[k]; sfx_pend[j].wait = 0; break; }
    }
    for (int j = 0; j < 8; j++) {
        SfxPend *p = &sfx_pend[j];
        if (!p->n) continue;
        int t = p->wait++;
        while (p->n->vol && p->n->delay <= t) {
            const SfxNote *n = p->n++;
            active_voices = 1;
            SfxVoice *v = &sv[sv_next]; sv_next = (sv_next + 1) & (NSV - 1);
            v->ph = 0; v->f = (u32)n->f0 * 408568u; v->f1 = (u32)n->f1 * 408568u;   /* Hz -> phase step */
            v->env = n->vol << 8; v->lp = 0; v->wave = n->wave; v->decay = n->decay; v->glide = n->glide;
        }
        if (!p->n->vol) p->n = 0;
        else sfx_pending = 1;
    }
}


/* The generated tables reproduce both branches of the original mixer.
   An engine-only frame can look up the already limited waveform. */
static __attribute__((noinline, THUMB_FN)) void mix_engine_only(s8 *out, u32 estep)
{
    u32 ph = eng_phase; const int ve = eng_vol_s;
    u32 *o4 = (u32 *)out;
    if (!ve) {
        #pragma clang loop unroll(disable)
        for (int i = 0; i < SAMPLES; i += 4) *o4++ = 0;
        return;
    }
    /* Keep the waveform index in the top byte so wrap is automatic. */
    eng_phase = ph + SAMPLES * estep;
    ph <<= 8;
    estep <<= 8;
    const u8 *t = (const u8 *)engine_limited + (ve<<8);
    #pragma clang loop unroll(disable)
    for (int i = 0; i < SAMPLES; i += 4) {
        u32 w;
        ph += estep; w = t[ph >> 24];
        ph += estep; w |= (u32)t[ph >> 24] << 8;
        ph += estep; w |= (u32)t[ph >> 24] << 16;
        ph += estep; w |= (u32)t[ph >> 24] << 24;
        *o4++ = w;
    }
}
/* separate effect loops: horn, nitro and door are rare and run from ROM (Thumb) to keep IWRAM free;
   crash and body hit (frequent while driving) stay in IWRAM */
static inline __attribute__((always_inline)) int clampv(int v, int m) { return v > m ? m : v < -m ? -m : v; }
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void mix_horn(void)
{
    int i;
    for (i = 0; i < SAMPLES; i++) {
        horn_phase1 += 167500000u; horn_phase2 += 212450000u;
        const int a = (int)(horn_phase1 >> 23), b = (int)(horn_phase2 >> 23);         /* two rounded reeds, 410 and 520 Hz (v3.13: were square) */
        acc[i] += ((clampv((a & 256 ? 511 - a : a) - 128, 72) * 3) + (clampv((b & 256 ? 511 - b : b) - 128, 72) * 5 >> 1)) >> 3;
    }
}
static __attribute__((noinline, THUMB_FN)) void mix_crash(void)
{
    int i;
    for (i = 0; i < SAMPLES && crash_env > 0; i++) {
        crash_lp += (noise() - crash_lp) >> 2;
        acc[i] += (crash_lp * (crash_env >> 8)) >> 6;
        crash_env -= 5;
    }
}
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void mix_nitro(void)
{
    int i;
    for (i = 0; i < SAMPLES; i++) { nitro_lp += (noise() - nitro_lp) >> 3; acc[i] += (nitro_lp * 34) >> 6; }
}
/* a body being hit: a dull low thump (sine falling from about 115 to 65 Hz) under a short muffled slap
   (low-passed noise for the first ~15 ms), decaying over about 150 ms; hit_vol scales it by distance */
static __attribute__((noinline, THUMB_FN)) void mix_hit(void)
{
    int i;
    for (i = 0; i < SAMPLES && hit_env > 0; i++) {
        int e = hit_env >> 8;                                   /* 64 .. 0 */
        hit_ph += 25 + (e >> 2);
        int v = (sin_tab[hit_ph & 4095] * e) >> 13;
        hit_lp += (noise() - hit_lp) >> 2;
        if (e > 52) v += (hit_lp * (e - 52)) >> 3;
        acc[i] += (v * hit_vol) >> 6;
        hit_env -= 8 + (hit_env >> 9);
    }
}
static __attribute__((noinline, section(".romcode"), THUMB_FN)) void mix_door(void)
{
    int i;
    for (i = 0; i < SAMPLES && door_env > 0; i++) {
        int t = 60 - (door_env >> 8);
        acc[i] += ((t < 6 ? noise() >> 1 : (noise() >> 4)) * (door_env >> 8)) >> 6;
        door_env -= 40;
    }
}
/* v3.3: the inner loops of the voices heard all through a chase are in mix.s; these are the same in C for the PC build */
#ifndef __arm__
static void snd_bed(u32 *o_, const u8 *wave, u32 step, u32 bias, u32 ph)
{
    au32 *o = (au32 *)o_;
    for (int i = SAMPLES / 2; i; i--) { ph += step; u32 w = bias + wave[ph >> 24]; ph += step; *o++ = w + ((u32)wave[ph >> 24] << 16); }
}
static void snd_skid(u32 *o_, const u32 *q, u32 vol)
{
    const u32 M = 0x00FF00FFu; au32 *o = (au32 *)o_;
    for (int i = SAMPLES / 4; i; i--) { const u32 w = *q++; *o++ += (((w & M) * vol) >> 8) & M; *o++ += (((w >> 8 & M) * vol) >> 8) & M; }
}
static u32 *snd_sine(u32 *o_, int n, int a, int b, int c)
{
    au32 *o = (au32 *)o_;
    for (n *= 4; n; n--) { *o = *o + (a >> 8) + ((u32)(b >> 8) << 16); o++; a = ((c * b) >> 13) - a; b = ((c * a) >> 13) - b; }
    return (u32 *)o;
}
static int snd_tail(u32 *o_, int n, int et, int *plt, int k)
{
    au32 *o = (au32 *)o_; int lt = *plt; const int kt = k & 255, lpt = k >> 8;
    for (; n; n--) {
        const int D = (et >> 8) << 9;
        for (int g = 0; g < 2; g++) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            for (int q = 0; q < 4; q++) {
                lt += (((int)(rng << (q * 8)) >> 24) - lt) >> lpt;
                o[q >> 1] += (u32)((lt * D) >> 14) << (q & 1 ? 16 : 0);
            }
            o += 2;
        }
        et -= ((et >> kt) << 3) + 8; if (et < 0) et = 0;
    }
    *plt = lt; return et;
}
static void snd_pack(u32 *o, const u32 *p_)
{
    const au32 *p = (const au32 *)p_;
    for (int i = SAMPLES / 4; i; i--) {
        const u32 a = *p++ ^ ACC_BIAS, b = *p++ ^ ACC_BIAS;
        *o++ = (u8)mix_limited[(u16)a] | (u32)(u8)mix_limited[a >> 16] << 8 | (u32)(u8)mix_limited[(u16)b] << 16 | (u32)(u8)mix_limited[b >> 16] << 24;
    }
}
#else
void snd_bed(u32 *o, const u8 *wave, u32 step, u32 bias, u32 ph), snd_skid(u32 *o, const u32 *loop, u32 vol), snd_pack(u32 *out, const u32 *acc);
u32 *snd_sine(u32 *o, int n, int a, int b, int c); int snd_tail(u32 *o, int n, int et, int *lt, int k);
#endif
/* n x 8 samples of a sine from phase ph on, loudness vol / 64 (at most 127): s[n+1] = 2 cos(w) s[n] - s[n-1], one
   multiplication instead of a look-up and a multiplication */
static __attribute__((noinline)) u32 *sine_run(u32 *o, int n, u32 ph, u32 f, int vol)
{
    return snd_sine(o, n, (sin_tab[(ph + f) >> 20] * vol) >> 6, (sin_tab[(ph + 2 * f) >> 20] * vol) >> 6, sin_tab[((f + (1u << 19)) >> 20) + 1024]);
}
_Static_assert(SAMPLES == 176, "the siren's four runs of 40 and 48 samples");
static __attribute__((noinline)) void mix_siren(void)      /* two-tone wail; the pitch moves every 40 or 48 samples (4 ms: at most 9 Hz a step) */
{
    u32 *o = (u32 *)acc;
    #pragma clang loop unroll(disable)
    for (int i = 0, n = 5; i < 4; i++, n ^= 5 ^ 6) {
        siren_lfo += 7 * 8 * n;
        const u32 f = (u32)(650 + ((sin_tab[(siren_lfo >> 4) & 4095] + 16384) * 600 >> 15)) * 408568u;
        o = sine_run(o, n, siren_ph, f, siren_vol >> 1);
        siren_ph += f * 8 * n;
    }
}
static __attribute__((noinline)) void mix_gun(GunVoice *v) /* crack, body and tail are noise, the boom a falling sine */
{
    int b = SAMPLES / 4; au32 *o = (au32 *)acc;
    if ((v->ec | v->eb) >= 256) {
        int lb = v->lb, lt = v->lt;
        /* fades step every 4 samples (0.4 ms, v2.28); one step of the noise generator gives four samples */
        #pragma clang loop unroll(disable)
        do {
            const int A = (v->ec >> 8) << 7, B = (v->eb >> 8) << 8, D = (v->et >> 8) << 9;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            int r = (int)rng;
            #pragma clang loop unroll(disable)
            for (int i = 2; i; i--) {
                int n = r >> 24; r <<= 8;
                lb += (n - lb) >> v->lpb; lt += (n - lt) >> v->lpt;
                u32 w = *o + ((n * A + lb * B + lt * D) >> 14);
                n = r >> 24; r <<= 8;
                lb += (n - lb) >> v->lpb; lt += (n - lt) >> v->lpt;
                *o++ = w + ((u32)((n * A + lb * B + lt * D) >> 14) << 16);
            }
            int e;
            e = v->ec - (((v->ec >> v->kc) << 2) + 4); v->ec = e < 0 ? 0 : e;     /* + 4: fades really end */
            e = v->eb - (((v->eb >> v->kb) << 2) + 4); v->eb = e < 0 ? 0 : e;
            e = v->et - (((v->et >> v->kt) << 2) + 4); v->et = e < 0 ? 0 : e;
        } while (--b && ((b & 1) || (v->ec | v->eb) >= 256));
        v->lb = lb; v->lt = lt;
    }
    if (b && v->et >= 256) v->et = snd_tail((u32 *)o, b >> 1, v->et, &v->lt, v->kt | v->lpt << 8);
    if (v->ebo < 256) return;
    u32 *q = (u32 *)acc;
    #pragma clang loop unroll(disable)
    for (b = SAMPLES / 8; b; b--) {                         /* the boom: pitch and fade every 8 samples */
        q = sine_run(q, 1, v->ph, v->f, v->ebo >> 8);
        v->ph += v->f << 3;
        v->f -= (v->f - v->f1) >> 4;
        int e = v->ebo - (((v->ebo >> v->kbo) << 3) + 8); v->ebo = e < 0 ? 0 : e;
    }
}
static FAST_CODE(0) __attribute__((THUMB_FN)) void mix_step(void)
{
    au32 *o = (au32 *)acc;
    #pragma clang loop unroll(disable)
    for (int i = SAMPLES / 2; i && step_env > 0; i--) {
        step_lp += (noise() - step_lp) >> 2; u32 w = *o + ((step_lp * (step_env >> 8)) >> 6);
        step_lp += (noise() - step_lp) >> 2; *o++ = w + ((u32)((step_lp * (step_env >> 8)) >> 6) << 16);
        step_env -= 120;
    }
}
#ifdef __arm__
extern void snd_sfx(SfxVoice *v);                           /* mix.s; it reads the fields at these offsets */
_Static_assert(__builtin_offsetof(SfxVoice, env) == 12 && __builtin_offsetof(SfxVoice, lp) == 16 && __builtin_offsetof(SfxVoice, wave) == 20 && __builtin_offsetof(SfxVoice, glide) == 22 && SAMPLES == 176, "snd_sfx");
_Static_assert(W_SINE == 0 && W_SQUARE == 1 && W_NOISE_LO == 2 && W_NOISE_HI == 3 && W_TRI == 4, "snd_sfx");
#define mix_sfx snd_sfx
#else
static void mix_sfx(SfxVoice *v)                            /* the reference */
{
        u32 *const rp = &rng; u32 rng = *rp;                /* a local copy: smaller and quicker */
        int i;
        u32 ph = v->ph, f = v->f; const u32 f1 = v->f1; int env = v->env, lp = v->lp;
        const int w = v->wave, kd = v->decay, kg = v->glide;
        /* Dispatch once per voice. In particular, overlapping noise and
           sine effects used to run a jump table for every PCM sample. */
#define MIX_VOICE(sample, vol, un) do { \
            for (i = 0; i < SAMPLES && env >= 256; i += 4) { \
                const int e = (vol); \
                _Pragma(un) for (int q = 2; q; q--) {               /* two samples a word, as everywhere here */ \
                    u32 a = *o; ph += f; a += (u32)(sample); ph += f; a += (u32)(sample) << 16; *o++ = a; \
                } \
                if (kg) f += (u32)(((int)(f1 - f) >> kg) << 2); \
                env -= ((env >> kd) | 1) << 2; \
            } \
        } while (0)
        /* v2.30: the fade and the pitch slide step every 4 samples (0.4 ms), as the guns' do */
        au32 *o = (au32 *)acc;
        switch (w) {
        case W_SINE: MIX_VOICE((sin_tab[ph >> 20] * e) >> 14, env >> 8, "clang loop unroll(disable)"); break;
        case W_SQUARE: MIX_VOICE((int)ph < 0 ? e : -e, (100 * (env >> 8)) >> 7, "clang loop unroll(disable)"); break;
        case W_TRI: MIX_VOICE((((int)((ph >> 31) ? 511 - (ph >> 23) : ph >> 23) - 128) * e) >> 7, env >> 8, "clang loop unroll(disable)"); break;
        case W_NOISE_LO: MIX_VOICE(((lp += (noise() - lp) >> 2) * e) >> 6, env >> 8, "clang loop unroll(disable)"); break;
        default: MIX_VOICE((noise() * e) >> 7, env >> 8, "clang loop unroll(disable)"); break;
        }
#undef MIX_VOICE
        if (i < SAMPLES) env = 0;
        *rp = rng;
        v->ph = ph; v->f = f; v->env = env; v->lp = lp;
}
#endif
/* What starts, and which voices sound: run once a VBlank, so it is Thumb in ROM and leaves the IWRAM to the loops (v3.3) */
#define ROM_FN __attribute__((noinline, section(".romcode"), THUMB_FN))
static ROM_FN void mix_start(void)
{
    if (g_snd.crash) { crash_env = g_snd.crash * 256; g_snd.crash = 0; }
    if (g_snd.step) { step_env = 40 * 256; g_snd.step = 0; }
    if (g_snd.door) { door_env = 60 * 256; g_snd.door = 0; }
    if (g_snd.hit) { hit_env = 64 * 256; hit_vol = g_snd.hit > 64 ? 64 : g_snd.hit; if (hit_vol < 8) hit_vol = 64; g_snd.hit = 0; hit_ph = 0; }
    if (g_snd.shot) { int vol = g_snd.shot_vol ? g_snd.shot_vol : 64; gun_trigger(g_snd.shot > 6 ? 1 : g_snd.shot, vol); g_snd.shot = 0; g_snd.shot_vol = 0; }
}
static ROM_FN void mix_all(s8 *out, u32 estep)
{
    int skid = g_snd.skid;
    if (skid > 63) skid = 63;
    if (skid < 0) skid = 0;
    {   /* engine, or silence: the bed of the mix. The table's + 128 and the squeal's are taken off here. */
        const u32 bias = ACC_BIAS - (u32)(skid >> 1) * 0x00010001u;
        if (eng_vol_s) { snd_bed((u32 *)acc, engine_raw + (eng_vol_s << 8), estep << 8, bias - 0x00800080u, eng_phase << 8); eng_phase += SAMPLES * estep; }
        else { au32 *o = (au32 *)acc; for (int i = SAMPLES / 2; i; i--) *o++ = bias; }
    }

    if (g_snd.horn) mix_horn();
    if (skid) { snd_skid((u32 *)acc, skid_loop + skid_pos, (u32)skid); skid_pos = (skid_pos + SAMPLES / 4) & 2047; }
    if (crash_env > 0) mix_crash();
    if (step_env > 0) mix_step();
    for (int k = 0; k < 2; k++) if ((gv[k].ec | gv[k].eb | gv[k].ebo | gv[k].et) >= 256) mix_gun(&gv[k]);
    if (siren_vol > 0) mix_siren();
    if (g_snd.nitro) mix_nitro();
    if (hit_env > 0) mix_hit();
    if (door_env > 0) mix_door();
    active_voices = 0;
    for (int k = 0; k < NSV; k++) {                        /* effect voices */
        if (sv[k].env < 256) continue;
        mix_sfx(&sv[k]);
        if (sv[k].env >= 256) active_voices = 1;
    }
    snd_pack((u32 *)out, (const u32 *)acc);
}
static FAST_CODE(3) __attribute__((THUMB_FN)) void mix(s8 *out)
{
    int ev = g_snd.engine_vol;
    if ((unsigned)ev > 64) ev = ev < 0 ? 0 : 64;
    eng_vol_s += (ev - eng_vol_s) / 4;
    u32 estep = (u32)g_snd.engine_rpm * 27;               /* rpm/60 Hz over 256-sample wave */
    if (g_snd.crash | g_snd.step | g_snd.door | g_snd.hit | g_snd.shot) mix_start();
    siren_vol += (g_snd.siren - siren_vol) / 4;
    /* only the engine (or silence)? then mix and clip in one pass, four samples per word written */
    int others = g_snd.horn | g_snd.skid | (crash_env > 0) | (step_env > 0) | (siren_vol > 0) | g_snd.nitro | (hit_env > 0) | (door_env > 0);
    for (int k = 0; k < 2 && !others; k++) others = (gv[k].ec | gv[k].eb | gv[k].ebo | gv[k].et) >= 256;
    /* The effects pass already sees the final envelope of every voice. */
    others |= active_voices;
    if (others) mix_all(out, estep); else mix_engine_only(out, estep);
}

__attribute__((noinline, section(".romcode"), THUMB_FN)) void sound_vblank(void)     /* the plan; the loops it calls are ARM in IWRAM */
{
    /* restart DMA on the buffer mixed last frame, then mix the next one */
    REG16(0x040000C6) = 0;
    REG32(0x040000BC) = (u32)mixbuf[cur];
    REG16(0x040000C6) = 0xB640;
    cur ^= 1;
#ifdef NO_SOUND                                 /* test builds only: what does all the sound cost? */
    return;
#endif
    if (g_snd.sfx || sfx_pending) sfx_tick();
    mix(mixbuf[cur]);
    music_tick();
}
#else
void sound_init(void) {}
void sound_vblank(void) {}
#endif
