/* The game's sound on a PC (the C loops of src/sound.c).
   gcc -O2 -w -DHOST -DSOUND_PC -Isrc -o build/sound_render tools/sound_render.c src/tables.c    (from the repository's root)
   sound_render demo out.raw            every effect, then the engines: s8 stereo (effects, music) at 15768 Hz
   sound_render check dump g_snd_size   plays the states gbaprof dumped at each sound_vblank (MEMDUMP g_snd, buf, mbuf; a build with -DMUS_N=2) and compares every sample */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sound.c"
static u8 *load(const char *n) { FILE *f = fopen(n, "rb"); if (!f) { perror(n); exit(1); } fseek(f, 0, 2); long l = ftell(f); rewind(f); u8 *b = malloc(l + 64); fread(b, 1, l, f); fclose(f); return b; }
const u8 *fx_p, *mus_p, *eng_p, *say_p;
static s8 tune[2 * FR] __attribute__((aligned(4))); static long done = 2;
static void tick(int half, long k) { sfx_tick(); mix(buf + half * FR); if (done - k < 2) { music_tick(tune + (done & 1) * FR); done++; } }
int main(int n, char **v)
{
    fx_p = load("art/sound/effects.bin"); eng_p = load("art/sound/engines.bin"); mus_p = load("build/music.bin"); say_p = load("art/sound/voices.bin");
    for (int i = 0; i < NSTATIONS; i++) mus_at[i] = (u8)((i * 7 + 2) % songs[i].n);
    g_snd.music_vol = 4; g_snd.sfx_vol = 2;
    if (!strcmp(v[1], "check")) {
        FILE *f = fopen(v[2], "rb"); u32 h; long k = 0, bad = 0, heard = 0; int half = 1; 
        while (fread(&h, 4, 1, f) == 1) {
            SoundState s; static s8 b[2][2 * FR]; if (fread(&s, sizeof s, 1, f) != 1 || fread(b, sizeof b, 1, f) != 1) break;
            if (k) for (int c = 0; c < 2; c++) { int d = memcmp(b[c], c ? tune : buf, 2 * FR) != 0; if (d && !bad) printf("first difference: call %ld, %s\n", k, c ? "music" : "effects"); bad += d; for (int i = 0; i < FR; i++) heard += b[c][half * FR + i] != 0; }
            half = !(k & 1);
            g_snd = s; 
            tick(half, k); k++;
        }
        printf("%ld refreshes, %ld channels different, %ld samples not silent\n", k, bad, heard); return bad != 0;
    }
    FILE *o = fopen(v[2], "wb");
    if (!strcmp(v[1], "say")) {                                    /* sound_render say out.raw: every spoken line, half of each unpacked ahead as the main loop does */
        for (int i = 0; i < (int)(sizeof says / sizeof *says); i++) {
            g_snd.say = i + 1; g_snd.say_vol = 250; long loud = 0, q = 0;
            do { if (q & 16) while (voice_ahead()); sfx_tick(); mix(buf); for (int k = 0; k < FR; k++) { fputc(buf[k], o); loud += abs(buf[k]); } q++; } while (g_snd.saying && q < 400);
            if (q < (says[i].frames & 0x7FFF) || q > (says[i].frames & 0x7FFF) + 10 || loud / q / FR < 4) { printf("line %d: %ld refreshes instead of %d, loudness %ld\n", i, q, says[i].frames & 0x7FFF, loud / q / FR); return 1; }
        }
        printf("%d lines said\n", (int)(sizeof says / sizeof *says)); return 0;
    }
#define RUN(c) for (int q = 0; q < (c); q++) { tick(0, q); done = q + 2; for (int i = 0; i < FR; i++) { fputc(buf[i], o); fputc(tune[(done & 1) * FR + i], o); } }
    for (int i = 1; i <= 6; i++) { g_snd.shot = i; RUN(50) }
    for (int i = 0; i < 3; i++) { g_snd.hit = 64; RUN(30) g_snd.crash = 20 + 20 * i; RUN(50) }
    for (int i = 0; i < 4; i++) { g_snd.step = 2; RUN(18) } g_snd.step = 1; RUN(20) g_snd.door = 1; RUN(50)
    for (int i = 0; i < NSFX; i++) { g_snd.sfx = 1 << i; RUN(70) }
    g_snd.horn = 1; RUN(40) g_snd.horn = 0; RUN(20) g_snd.siren = 40; RUN(150) g_snd.siren = 0; RUN(20) g_snd.skid = 48; RUN(70) g_snd.skid = 0; RUN(20) g_snd.nitro = 1; RUN(70) g_snd.nitro = 0; RUN(20) g_snd.rain = 3; RUN(100) g_snd.rain = 0; RUN(20)
    g_snd.engine_gas = 1; for (int e = 0; e < NENG; e++) { g_snd.engine_set = e; g_snd.engine_note = 32; for (int r = engine_idle(e); r < engine_top(e); r += 15) { g_snd.engine_rpm = r; g_snd.engine_vol = 40; RUN(1) } g_snd.engine_vol = 0; RUN(40) }
    fclose(o); return 0;
}
