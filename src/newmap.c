/* The new map (NEWMAP builds): loading (PC build) and surface queries. */
#include "engine.h"
#include "newmap.h"
#ifdef NEWMAP
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
const u8 *nm_blob_p;
void nm_init(void)
{
    if (nm_blob_p) return;
    const char *path = getenv("NEWMAP_BIN");
    static const char *tries[] = { "../build/newmap/newmap.bin", "build/newmap/newmap.bin" };
    FILE *f = path ? fopen(path, "rb") : 0;
    for (int i = 0; !f && i < 2; i++) f = fopen(tries[i], "rb");
    if (!f) { fprintf(stderr, "newmap.bin not found (set NEWMAP_BIN)\n"); exit(1); }
    u8 *b = malloc(NM_BLOB_SIZE);
    if (fread(b, 1, NM_BLOB_SIZE, f) != NM_BLOB_SIZE || b[0] != 'N' || b[1] != 'M' || b[2] != 'A' || b[3] != 'P' || b[4] != 3) { fprintf(stderr, "newmap.bin: wrong size or format (re-run gen_map.py)\n"); exit(1); }
    fclose(f);
    nm_blob_p = b;
}
#else
void nm_init(void) {}
#endif

FAST_CODE(0) int nm_surface(int x, int y)
{
    int c = nm_cell(x, y);
    if (c >= NM_JUNCTION) return c;
    const NmSeg *s = nm_seg_of(c);
    int lat = ((x - s->mx) * -s->ty + (y - s->my) * s->tx) >> 14;
    int a = lat < 0 ? -lat : lat, w = s->w8 * 2;
    if (a <= w) return NM_JUNCTION;
    if (a <= w + M(3) && s->cls != NM_C_HIGHWAY) return NM_SIDEWALK;
    return lat < 0 ? s->side0 : s->side1;
}
#endif
