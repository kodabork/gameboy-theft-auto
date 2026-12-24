/* make_zones: the shaded zone tables for streets in a building's shadow (new map), written to zones.bin.
   gen_map.py lists each shadow variant (class, shaded lat lo..hi) in the blob's zvar section; every
   variant gets a copy of its class's four zone tables (far rows, mid rows, near rows, near rows past 10 m with the lane line fringe) with the zones
   inside lo..hi turned to their shade colours (nmzones.h, the same builder the game runs at start-up).
   Each copy only covers NM_ZR (1/8 m) either side of the centre line, as far as a segment's cells reach.
     cc -DHOST -DNEWMAP -Isrc -o build/make_zones tools/make_zones.c
     build/make_zones build/newmap/newmap.bin build/newmap/zones.bin
   zones.bin: u32 [4] per variant = the middle of the far, mid, near and near + fringe tables, in bytes from this row of
   offsets (row NM_N_ZVAR + 1 + class: the class without shadow), then the tables. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "newmap.h"
#define MAKE_ZONES
#include "nmzones.h"

static u8 zs[2][5][512], det[5][2048], detf[5][2048], pal8[16], shadow[256];

/* v2.37: a table that is already there is used again (the classes without lane lines have the same near table
   with and without the fringe), and a table may lie over bytes that happen to be the same, or in another
   table's gap between its codes and its zone numbers. */
enum { OUT_MAX = 1 << 20 };
static u8 *out, used[OUT_MAX], tab[2048];
static int pos;
static int fits(int at, int n, const u8 *t)
{
    for (int i = 0; i < n; i++) if (used[at + i] && out[at + i] != t[i]) return 0;
    return 1;
}
static int place(int n, int ids)
{
    int at = 0;
    while (!(fits(at, n, tab) && (!ids || fits(at + 1024, n, tab + 1024)))) at++;
    for (int i = 0; i < n; i++) {
        out[at + i] = tab[i]; used[at + i] = 1;
        if (ids) { out[at + 1024 + i] = tab[1024 + i]; used[at + 1024 + i] = 1; }
    }
    int end = at + n + (ids ? 1024 : 0);
    if (end > pos) pos = end;
    return at;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: make_zones newmap.bin zones.bin\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    static u8 blob[NM_BLOB_SIZE];
    if (fread(blob, 1, NM_BLOB_SIZE, f) != NM_BLOB_SIZE) { fprintf(stderr, "%s: wrong size\n", argv[1]); return 1; }
    fclose(f);
    nm_pal_build(pal8, shadow);
    nm_zone_build(zs, detf, 1);
    nm_zone_build(zs, det, 0);
    static const int zr[5] = NM_ZR;
    int nv = NM_N_ZVAR;
    const u8 *zv = blob + NM_OFF_ZVAR;
    int hdr = (nv + 6) * 16;
    out = calloc(OUT_MAX, 1);
    u32 *idx = (u32 *)out;
    pos = hdr;
    memset(used, 1, hdr);
    /* rows nv + 1 + class: the unshaded tables */
    for (int v = 1; v <= nv + 5; v++) {
        int un = v > nv, c = un ? v - nv - 1 : zv[(v - 1) * 4], lo = un ? 0 : (s8)zv[(v - 1) * 4 + 1], hi = un ? 0 : (s8)zv[(v - 1) * 4 + 2];
        int r8 = zr[c];                            /* half size in 1/8 m bins */
        for (int ln = 0; ln < 4; ln++) {
            int scale = ln >= 2 ? 4 : 1, half = r8 * scale;
            const u8 *src = ln == 3 ? detf[c] + 1024 : ln == 2 ? det[c] + 1024 : zs[ln][c] + 256;
            memset(tab, 0, sizeof tab);
            /* bin i covers lat [i, i + 1) / (8 * scale) m; shaded when it lies inside lo..hi (1/4 m) */
            for (int i = -half; i < half; i++) {
                int e = src[i];
                if (i >= 2 * lo * scale && i < 2 * hi * scale) e = nm_zone_shade(e, shadow);
                tab[half + i] = (u8)e;
            }
#if NM_SHARP
            /* the shadow's own edges sample every pixel, like the edges nmzones.h flags (bit 7) */
            if (!un && ln) {
                u8 *t = tab + half;
                int w = ln >= 2 ? NM_DWS : 1;
                for (int e = 0; e < 2; e++) {
                    int b = (e ? hi : lo) * 2 * scale;
                    if (b - w < -half || b + w > half) continue;
                    if (t[b - 1] >= 0xF0 || t[b] >= 0xF0 || (t[b - 1] & 127) == (t[b] & 127)) continue;
                    for (int i = b - w; i < b + w; i++) if (t[i] < 0xF0) t[i] |= 128;
                }
            }
#endif
            if (ln >= 2) {
                /* v2.30: 1024 bytes on, the number of the zone each entry lies in (it changes wherever the code
                   does), so two entries with the same number have only that code between them: nmrun.s .Lrun */
                u8 *id = tab + 1024;
                for (int i = 1; i < 2 * half; i++) id[i] = id[i - 1] + (tab[i] != tab[i - 1]);
            }
            idx[v * 4 + ln] = place(2 * half, ln >= 2) + half - v * 16;
        }
    }
    FILE *o = fopen(argv[2], "wb");
    if (!o || fwrite(out, 1, pos, o) != (size_t)pos) { perror(argv[2]); return 1; }
    fclose(o);
    printf("zones: %d shadow variants, %d bytes\n", nv, pos);
    return 0;
}
