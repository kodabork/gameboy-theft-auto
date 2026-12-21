/* make_zones: the shaded zone tables for streets in a building's shadow (new map), written to zones.bin.
   gen_map.py lists each shadow variant (class, shaded lat lo..hi) in the blob's zvar section; every
   variant gets a copy of its class's four zone tables (far rows, mid rows, near rows, near rows past 10 m with the lane line fringe) with the zones
   inside lo..hi turned to their shade colours (nmzones.h, the same builder the game runs at start-up).
   Each copy only covers NM_ZR (1/8 m) either side of the centre line, as far as a segment's cells reach.
     cc -DHOST -DNEWMAP -Isrc -o build/make_zones tools/make_zones.c
     build/make_zones build/newmap/newmap.bin build/newmap/zones.bin
   zones.bin: u32 [4] per variant = byte offsets of the middle of the far, mid, near and near + fringe tables
   (variant 0 holds the unshaded avenue and highway near + fringe tables), then the tables. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "newmap.h"
#include "nmzones.h"

static u8 zs[2][5][512], det[5][2048], detf[5][2048], pal8[16], shadow[256];

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: make_zones newmap.bin zones.bin\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    static u8 blob[NM_BLOB_SIZE];
    if (fread(blob, 1, NM_BLOB_SIZE, f) != NM_BLOB_SIZE) { fprintf(stderr, "%s: wrong size\n", argv[1]); return 1; }
    fclose(f);
    nm_zone_build(zs, detf, pal8, shadow, 1);
    nm_zone_build(zs, det, pal8, shadow, 0);
    static const int zr[5] = NM_ZR;
    int nv = NM_N_ZVAR;
    const u8 *zv = blob + NM_OFF_ZVAR;
    int hdr = (nv + 1) * 16;
    u8 *out = calloc(hdr + 4 * 4096 + nv * 10 * 32 * 64, 1);
    u32 *idx = (u32 *)out;
    int pos = hdr;
    for (int c = 3; c < 5; c++) {                  /* unshaded avenue and highway, near rows with the lane line fringe */
        idx[c - 3] = pos + 1024;
        memcpy(out + pos, detf[c], 2048);
        pos += 2048;
    }
    for (int v = 1; v <= nv; v++) {
        int c = zv[(v - 1) * 4], lo = (s8)zv[(v - 1) * 4 + 1], hi = (s8)zv[(v - 1) * 4 + 2];
        int r8 = zr[c];                            /* half size in 1/8 m bins */
        for (int ln = 0; ln < 4; ln++) {
            int scale = ln >= 2 ? 4 : 1, half = r8 * scale;
            const u8 *src = ln == 3 ? detf[c] + 1024 : ln == 2 ? det[c] + 1024 : zs[ln][c] + 256;
            idx[v * 4 + ln] = pos + half;
            /* bin i covers lat [i, i + 1) / (8 * scale) m; shaded when it lies inside lo..hi (1/4 m) */
            for (int i = -half; i < half; i++) {
                int e = src[i];
                if (i >= 2 * lo * scale && i < 2 * hi * scale) e = nm_zone_shade(e, shadow);
                out[pos + half + i] = (u8)e;
            }
            pos += 2 * half;
        }
        pos = (pos + 3) & ~3;
    }
    FILE *o = fopen(argv[2], "wb");
    if (!o || fwrite(out, 1, pos, o) != (size_t)pos) { perror(argv[2]); return 1; }
    fclose(o);
    printf("zones: %d shadow variants, %d bytes\n", nv, pos);
    return 0;
}
