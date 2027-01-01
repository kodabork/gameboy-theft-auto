/* The engines on a PC, driven through the game's own gearbox and mixer.
   gcc -O2 -w -DHOST -DSOUND_PC -Isrc -o build/engine_preview tools/engine_preview.c src/tables.c     (from the repository's root)
   engine_preview out.raw kind tune gears top acc seconds [log]       s8 mono at 15768 Hz; acc: m/s2 x 10, as in handling[] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sound.c"
#ifndef TICKS
#define TICKS 16384
#endif
#include "../src/gearbox.h"
const u8 *fx_p, *mus_p, *eng_p, *say_p;
static u8 *load(const char *n) { FILE *f = fopen(n, "rb"); if (!f) { perror(n); exit(1); } fseek(f, 0, 2); long l = ftell(f); rewind(f); u8 *b = malloc(l + 64); fread(b, 1, l, f); fclose(f); return b; }
int main(int n, char **a)
{
    fx_p = load("art/sound/effects.bin"); eng_p = load("art/sound/engines.bin"); mus_p = load("build/music.bin"); say_p = load("art/sound/voices.bin"); g_snd.sfx_vol = 2;
    FILE *o = fopen(a[1], "wb"); const Motor m = { atoi(a[2]), atoi(a[3]), atoi(a[4]) }; const double top = atof(a[5]), acc = atof(a[6]) / 10, T = atof(a[7]); double v = 0; Gearbox b = { 0 };
    for (int f = 0; f < T * 60; f++) {
        const double t = f / 60.; const int gas = t > .9 && t < T - 3.2 || t > T - 2.1 && t < T - .9;      /* idle, a long pull, off, on again, off */
        v += gas ? acc * (1 - v / top) / 60 : -(v > 0) * 2.5 / 60; if (v < 0) v = 0;
        if (!(f & 1)) gearbox(&b, &m, v * 16, top, gas, 0, TICKS / 30);
        mix(buf); fwrite(buf, 1, FR, o); if (n > 8) printf("%.2f v %.1f gear %d rpm %d own %d fade %d gas %d\n", t, v, b.gear + 1, eng_rev, 4540800 / (4 * engine_cycle(&engs[eng_set], er[0].k)), eng_fade, g_snd.engine_gas);
    }
    fclose(o); return 0;
}
