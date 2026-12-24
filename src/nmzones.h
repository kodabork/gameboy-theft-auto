/* New map road zone tables: a colour or a code per lateral position on each road class. tools/make_zones.c builds them
   all, with the shaded copies for streets in a building's shadow, into zones.bin; the game itself only builds the few
   palette bases (nm_pal_build). Far and mid rows: a 512-entry table by signed lat >> 17 (1/8 m) biased by 256; near rows
   (road_detail) by lat >> 15 (1/32 m) biased by 1024. */
#ifndef NMZONES_H
#define NMZONES_H
#ifndef NM_SHARP
#define NM_SHARP 1      /* v2.32: gutters, kerb faces and shadow edges sample every pixel too (0: only paint and kerb lines) */
#endif
#ifndef NM_DW
#define NM_DW 2         /* near rows: this many 1/32 m subcells either side of an edge sample every pixel (v2.36: 2, was 3) */
#endif
#ifndef NM_DWS
#define NM_DWS 1        /* ... and of a faint edge: gutter, kerb face, a shadow's edge */
#endif
enum { NZ_SIDE = 0xF0, NZ_DASHY = 0xF2, NZ_DASHW = 0xF3, NZ_DASHY_SH = 0xF4, NZ_DASHW_SH = 0xF5,
       NZ_FRW = 0xF6 };   /* beside a lane divider, near rows only (v2.29): paint when the line passes
                                               through this row pair's height on the screen, else asphalt. + 2 * k for
                                               k = 0..3 (1/8 m bins away from the line), + 1 in a building's shadow */
#define NB_ASPH (8 + MAT_ASPHALT * 8 + 1)
#define NB_YEL (8 + MAT_YELLOW * 8 + 1)
#define NB_WHITE (8 + MAT_SILVER * 8 + 1)
/* a zone code in a building's shadow */
static inline int nm_zone_shade(int e, const u8 *nm_shadow)
{
    if (e == NZ_DASHY || e == NZ_DASHW) return e + 2;
    if (e >= NZ_FRW) return e | 1;
    if (e >= 0xF0) return e;
    return nm_shadow[e & 127] | (e & 128);
}
/* nm_pal8: palette bases by background code & 7 (0..6), [7] asphalt, [8..11] lane lines (yellow, white, both shaded),
   [12..15] the asphalt in their gaps. nm_shadow: the colour a ground palette index takes in a building's shadow. */
static void nm_pal_build(u8 nm_pal8[16], u8 nm_shadow[256])
{
    static const u8 bg8[7] = { 8 + MAT_CONCRETE * 8 + 1, 8 + MAT_WATER * 8, 8 + MAT_GRASS * 8, 8 + MAT_SAND * 8 + 1, 8 + MAT_GRASS * 8, 8 + MAT_SIDEWALK * 8 + 1,
                               8 + MAT_GRASS * 8 + 1 };   /* 4 fairway, 6 green (lit grass) */
    for (int i = 0; i < 7; i++) nm_pal8[i] = bg8[i];
    nm_pal8[7] = NB_ASPH;
    for (int i = 0; i < 256; i++) nm_shadow[i] = (u8)i;
    static const u8 sh_map[][4] = {     /* material, light -> material, light */
        { MAT_ASPHALT, 1, MAT_TRIM, 1 }, { MAT_ASPHALT, 0, MAT_TRIM, 0 },
        { MAT_GLASS, 0, MAT_TRIM, 1 }, { MAT_GLASS, 1, MAT_ASPHALT, 0 },
        { MAT_SIDEWALK, 1, MAT_CONCRETE, 1 }, { MAT_SIDEWALK, 0, MAT_CONCRETE, 0 },
        { MAT_SILVER, 1, MAT_SIDEWALK, 0 }, { MAT_SILVER, 0, MAT_CONCRETE, 1 },
        { MAT_YELLOW, 1, MAT_YELLOW, 0 },
    };
    for (unsigned k = 0; k < sizeof sh_map / sizeof sh_map[0]; k++)
        for (int f = 0; f < 4; f++)
            nm_shadow[WPAL(sh_map[k][0], f, sh_map[k][1])] = (u8)WPAL(sh_map[k][2], f, sh_map[k][3]);
    /* dashed lines (zone codes 0xF2..0xF5): on colours at [8 + k], off colours at [12 + k]; 0xF4/0xF5 are the
       dashes in a building's shadow */
    nm_pal8[8] = NB_YEL; nm_pal8[9] = NB_WHITE; nm_pal8[10] = nm_shadow[NB_YEL]; nm_pal8[11] = nm_shadow[NB_WHITE];
    nm_pal8[12] = nm_pal8[13] = NB_ASPH; nm_pal8[14] = nm_pal8[15] = nm_shadow[NB_ASPH];
}
#ifdef MAKE_ZONES
static void nm_zone_build(u8 nm_zs[2][5][512], u8 road_detail[5][2048], int fringe)   /* fringe: near table with NZ_FRW */
{
    static const u8 w8s[5] = NM_CLS_W8;
    /* Road markings, kept bold and simple so the half-width ground columns draw them cleanly (v2.3): plain
       asphalt, one solid yellow centre line on avenues and highways, dashed lines between lanes, no thin
       lines. Every band is at least two 1/8 m bins wide; the mid rows (28-40 m, up to 0.45 m a column)
       get them wider still, so a line never breaks up into dots. Far rows have no lines. Level 2 is the
       near-row table (road_detail), built from its own copy. */
    static u8 nearz[512];
    /* low-contrast neighbours (asphalt and its gutter strip, kerb and sidewalk) keep one sample per column */
#if NM_SHARP
    #define NM_SOFT1(a, b) 0
#else
    #define NM_SOFT1(a, b) (((a) == NB_ASPH && (b) == NB_ASPH-1) || ((a) == NB_ASPH-1 && (b) == NB_ASPH) || \
                            ((a) >= 8+MAT_SIDEWALK*8 && (a) <= 8+MAT_SIDEWALK*8+1 && (b) >= 8+MAT_SIDEWALK*8 && (b) <= 8+MAT_SIDEWALK*8+1))
#endif
    for (int ln = 0; ln < 3; ln++)
    for (int c = 0; c < 5; c++) {
        int w = w8s[c];
        u8 *zt = ln < 2 ? nm_zs[ln][c] : nearz;
        const int k = ln == 1 ? 2 : 1;            /* line half-width step: mid rows twice as wide */
        for (int a = 0; a < 128; a++) {
            int z;
            if (a < w) {
                z = NB_ASPH;
                if (ln) {
                    if (c == NM_C_AVENUE || c == NM_C_HIGHWAY) {
                        if (a < 2 * k) z = NB_YEL;                                       /* solid centre line */
                        else if (a >= w / 2 - (ln == 1 ? 3 : 0) && a <= w / 2 + (ln == 1 ? 3 : 1)) z = NZ_DASHW;   /* lane divider */
                        else if (ln == 2 && fringe && a >= w / 2 - 4 && a <= w / 2 + 5) z = NZ_FRW + 2 * (a < w / 2 ? w / 2 - 1 - a : a - w / 2 - 2);
                        else if (c == NM_C_HIGHWAY && a >= w - 3 - 2 * k && a < w - 3) z = NB_WHITE;   /* edge line */
                    } else if (a < 2 * k) z = NZ_DASHY;                                  /* two-lane street: dashed centre */
                }
                /* a darker gutter where the asphalt meets the raised curb */
                if (c != NM_C_HIGHWAY && a >= w - 3) z = NB_ASPH - 1;
            } else if (c == NM_C_HIGHWAY) z = NZ_SIDE;
            else if (a <= w + 2) z = 8 + MAT_SIDEWALK * 8;                /* kerb face */
            else if (a < w + 24) z = 8 + MAT_SIDEWALK * 8 + 1;            /* 3 m sidewalk */
            else z = NZ_SIDE;
            /* A negative lat shifts down, so -1 mirrors 0. Write both
               halves directly and extend the outermost band to the ends. */
            zt[256 + a] = (u8)z;
            zt[255 - a] = (u8)(z == NZ_SIDE ? z + 1 : z);
        }
        for (int a = 128; a < 256; a++) {
            zt[256 + a] = zt[383];
            zt[255 - a] = zt[128];
        }
        /* Mid rows (v2.6): a 1/8 m bin next to an edge between two plain colours gets bit 7, so the loop
           samples both pixels of the column there (nmrun.s .Ldet1e/.Ldet1o), not one for the pair. */
        if (ln == 1) {
            u8 org[512];
            for (int i = 0; i < 512; i++) org[i] = zt[i];
            for (int i = 1; i < 511; i++) {
                int here = org[i], l = org[i - 1], r = org[i + 1];
                if (here >= 128 || l >= 128 || r >= 128) continue;
                if ((l != here && !NM_SOFT1(here, l)) || (r != here && !NM_SOFT1(here, r))) zt[i] = (u8)(here | 128);
            }
        }
        /* Four subcells per stripe texel. Subcells within NM_DW of an edge between two plain
           colours (paint, or asphalt against the sidewalk) get bit 7: the near-road loop samples both pixels of
           the pair, and the row below on its own (nmrun.s .Ldetail). */
        /* low-contrast neighbours (asphalt and its gutter strip, kerb and sidewalk) are left blocky */
#if NM_SHARP
        #define NM_SOFT_W NM_DWS
#else
        #define NM_SOFT_W 0
#endif
        #define NM_SOFT_EDGE(a, b) (((a) == NB_ASPH && (b) == NB_ASPH-1) || ((a) == NB_ASPH-1 && (b) == NB_ASPH) || \
                                    ((a) >= 8+MAT_SIDEWALK*8 && (a) <= 8+MAT_SIDEWALK*8+1 && (b) >= 8+MAT_SIDEWALK*8 && (b) <= 8+MAT_SIDEWALK*8+1))
        if (ln == 2) {
            const u8 *z = nearz;
            for (int i = 0; i < 2048; i++) {
                int here = z[i >> 2], ok = here < 128, edge = 0;
                for (int d = -NM_DW; d <= NM_DW; d++) {
                    int j = (i + d) >> 2; if (i + d < 0) j = 0; if (j > 511) j = 511;
                    int o = z[j];
                    if (o >= 128) ok = 0;
                    else if (o != here && (d < 0 ? -d : d) <= (NM_SOFT_EDGE(here, o) ? NM_SOFT_W : NM_DW)) edge = 1;
                }
                road_detail[c][i] = ok && edge ? here | 128 : here;
            }
        }
    }
}
#endif
#endif
