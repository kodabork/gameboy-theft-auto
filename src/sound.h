#ifndef SOUND_H
#define SOUND_H
#define NSTATIONS 10
#include "engine.h"
typedef struct {
    volatile int engine_rpm, engine_vol;   /* real revs a minute; vol 0..64 */
    volatile u8 engine_set, engine_note, engine_gas;      /* which recordings (ENG_*); the car's own pitch, 32 = as recorded; on the gas 1/0 */
    volatile int horn, skid;               /* horn 0/1, skid 0..48 */
    volatile int crash, step, door;        /* one-shot triggers; step: 1 a menu's click, 2 a foot */
    volatile int radio_on;
    volatile int station;                  /* radio station 0..NSTATIONS-1 */
    volatile int nitro, hit, siren;        /* nitro whoosh on/off, body-hit thud (volume 8..64; 1 = full), siren */
    volatile int sfx;                      /* one-shot effects: OR in SFX_* bits */
    volatile u8 track;                     /* music over the radio (v3.11): TRACK_*, 0 = the radio */
    volatile u8 jingle;                    /* set to 1: the mission-passed tune, once; sound.c clears it */
    volatile u8 music_vol, sfx_vol;        /* 0 (off) .. 4, 0 (off) .. 2 (full) */
    volatile u8 rain;                      /* the hiss of rain, 0 off .. 3 */
    volatile int shot, shot_vol;           /* shot: 1 pistol 2 SMG 3 shotgun 4 rifle 5 explosion 6 rocket launch; vol 0..64 (0 = full) */
    volatile u16 say; volatile u8 say_vol, saying;      /* v3.19: a spoken line (voice_data.h) + 1, how loud (..255); saying: somebody is talking */
} SoundState;
enum { TRACK_RADIO, TRACK_TITLE, TRACK_WARM, TRACK_DARK, TRACK_END, NTRACKS = 5 };     /* the fifth song is the jingle */
enum { ENG_FOUR, ENG_SPORT4, ENG_FLAT4, ENG_V8, ENG_BIG8, ENG_SIX, ENG_V10, ENG_DIESEL, ENG_TURBO6, NENG };      /* in the order of tools/make_engines.py */
int engine_idle(int set), engine_top(int set);      /* revs a minute */
extern SoundState g_snd;
/* Position within two beats, in 16.16 sixteenth notes. */
extern volatile unsigned music_phase;
enum { SFX_TUNE = 1, SFX_PICKUP = 2, SFX_GLASS = 4, SFX_START = 8, SFX_PASS = 16,
       SFX_FAIL = 32, SFX_YELP = 64, SFX_CASH = 128, SFX_RICOCHET = 256, SFX_MEOW = 512,
       SFX_PUMP = 1024, SFX_BOLT = 2048, SFX_SHELL = 4096, SFX_LAUNCH = 8192, SFX_DRY = 16384, SFX_SWAP = 32768, NSFX = 16 };
void sound_init(void);
int music_ahead(void), music_low(void);      /* unpack the next bit of music while there is time; is there little left? */
int voice_ahead(void);       /* the next bit of what somebody is saying: 1 = it did some work */
void sound_vblank(void);    /* called from the VBlank interrupt */
#endif
