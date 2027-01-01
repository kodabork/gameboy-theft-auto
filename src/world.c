/* City generation, collision and small math helpers. */
#include "engine.h"
#include "world.h"
#include "ground.h"

EWRAM_BSS World g_world;  /* EWRAM: frees 3.6 KB of IWRAM for stack; costs well under 1% of frame time */
EWRAM_BSS u16 blk_start[NBLK + 1], tree_start[NBLK + 1];
EWRAM_BSS Tree g_trees[MAX_TREES]; int g_ntrees;

static u32 rng_state = 0x1234567;
u32 rnd(void) { rng_state = rng_state * 1103515245u + 12345u; return rng_state >> 8; }
int rndr(int lo, int hi) { return lo + (int)(rnd() % (u32)(hi - lo + 1)); }

static void add_building(int x0, int y0, int x1, int y1, int h, int mat, int wmat)
{
    World *w = &g_world;
    if (w->nb >= MAX_BUILDINGS || x1 - x0 < M(6) || y1 - y0 < M(6)) return;
    Building *b = &w->b[w->nb++];
    b->x0 = x0; b->y0 = y0; b->x1 = x1; b->y1 = y1;
    b->h = h; b->mat = mat; b->wmat = wmat;
    /* sit on the lowest point of the footprint so the walls always reach the ground */
    int g = ground_h((x0 + x1) >> 1, (y0 + y1) >> 1), t;
    if ((t = ground_h(x0, y0)) < g) g = t;
    if ((t = ground_h(x1, y0)) < g) g = t;
    if ((t = ground_h(x0, y1)) < g) g = t;
    if ((t = ground_h(x1, y1)) < g) g = t;
    b->base = (s16)(g - 4);
}

/* building height in metres by district (see city_district in terrain.c) */
static int pick_height(int bx, int by)
{
    int d = city_district[by * NB + bx], h;
    switch (d) {
    case DI_DOWNTOWN: {                      /* towers, tallest around blocks 14,4 */
        int dx = bx - 14, dy = by - 4, r = dx * dx + dy * dy;
        h = rndr(22, r < 6 ? 64 : r < 20 ? 52 : 40);
        break; }
    case DI_INDUSTRIAL: h = rndr(8, 16); if (rnd() % 7 == 0) h = rndr(18, 26); break;   /* warehouses, the odd silo block */
    case DI_HEIGHTS:    h = rndr(9, 15); if (rnd() % 8 == 0) h = rndr(18, 24); break;   /* rowhouses and walk-ups */
    case DI_ISLAND:     h = rndr(14, 30); if (rnd() % 3 == 0) h = rndr(44, 62); break;  /* the half-built casino strip */
    default: {                               /* the Docks and Old Town: brick, taller toward block 4,4 */
        int dx = bx * 2 - 7, dy = by * 2 - 7, r = dx * dx + dy * dy;
        h = rndr(12, r < 10 ? 46 : r < 30 ? 36 : 28);
        if (rnd() % 6 == 0) h = rndr(12, 18);
        break; }
    }
    return M(h);
}

static void pick_mats(int h, int d, u8 *mat, u8 *wmat)
{
    static const u8 low[] = { MAT_BRICK, MAT_BROWN, MAT_BRICK, MAT_SAND, MAT_CONCRETE, MAT_BROWN };
    static const u8 ind[] = { MAT_CONCRETE, MAT_BRICK, MAT_CONCRETE, MAT_BROWN, MAT_TRIM, MAT_CONCRETE };
    static const u8 res[] = { MAT_BRICK, MAT_BROWN, MAT_SAND, MAT_BROWN, MAT_BRICK, MAT_SIDEWALK };
    if (d == DI_INDUSTRIAL) { *mat = ind[rnd() % 6]; *wmat = (rnd() & 1) ? MAT_TRIM : MAT_GLASS; return; }
    if (d == DI_HEIGHTS) { *mat = res[rnd() % 6]; *wmat = MAT_GLASS; return; }
    if (h > M(40) && rnd() % 2) { *mat = MAT_GLASS; *wmat = MAT_SILVER; return; }
    if (h > M(30) && rnd() % 2) { *mat = MAT_CONCRETE; *wmat = MAT_GLASS; return; }
    *mat = low[rnd() % 6]; *wmat = MAT_GLASS;
}

void world_generate(void)
{
    World *w = &g_world;
    w->nb = 0; g_ntrees = 0;
#ifdef NEWMAP
    for (int i = 0; i <= NBLK; i++) blk_start[i] = tree_start[i] = 0;   /* the new map's buildings and trees live in ROM (newmap.h) */
    for (int i = 0; i < (NB + 1) * (NB + 1); i++) w->lotmat[i] = MAT_CONCRETE;
    return;
#endif
    for (int i = 0; i < (NB + 1) * (NB + 1); i++) w->lotmat[i] = MAT_WATER;
    for (int by = 0; by < NB; by++)
    for (int bx = 0; bx < NB; bx++) {
        int bi = by * NB + bx, kind = BLK_KIND(bx, by), d = city_district[bi];
        blk_start[bi] = (u16)w->nb; tree_start[bi] = (u16)g_ntrees;
        int ox = bx * 1024, oy = by * 1024;
        int lx0 = ox + M(15), ly0 = oy + M(15), lx1 = ox + M(61), ly1 = oy + M(61);
        if (kind == BK_WATER) continue;
        if (kind == BK_PARK) {
            w->lotmat[by * (NB + 1) + bx] = MAT_GRASS;
            for (int t = 0; t < 6 && g_ntrees < MAX_TREES; t++) {
                g_trees[g_ntrees].x = (s16)rndr(lx0 + M(4), lx1 - M(4));
                g_trees[g_ntrees].y = (s16)rndr(ly0 + M(4), ly1 - M(4));
                g_ntrees++;
            }
        } else {
            w->lotmat[by * (NB + 1) + bx] = MAT_CONCRETE;
            int split = rnd() % 10;
            if (d == DI_INDUSTRIAL) split = split < 5 ? 0 : 3;     /* big sheds */
            else if (d == DI_HEIGHTS) split = 9;                  /* four buildings per block */
            int mx = (lx0 + lx1) / 2 + rndr(-M(6), M(6));
            int my = (ly0 + ly1) / 2 + rndr(-M(6), M(6));
            int g = M(1);          /* half-alley between buildings */
            int x0s[4], y0s[4], x1s[4], y1s[4], n = 0;
            if (split < 2) {
                x0s[0] = lx0; y0s[0] = ly0; x1s[0] = lx1; y1s[0] = ly1; n = 1;
            } else if (split < 5) {
                if (rnd() & 1) {
                    x0s[0] = lx0; x1s[0] = mx - g; y0s[0] = ly0; y1s[0] = ly1;
                    x0s[1] = mx + g; x1s[1] = lx1; y0s[1] = ly0; y1s[1] = ly1;
                } else {
                    x0s[0] = lx0; x1s[0] = lx1; y0s[0] = ly0; y1s[0] = my - g;
                    x0s[1] = lx0; x1s[1] = lx1; y0s[1] = my + g; y1s[1] = ly1;
                }
                n = 2;
            } else {
                x0s[0] = lx0;    x1s[0] = mx - g; y0s[0] = ly0;    y1s[0] = my - g;
                x0s[1] = mx + g; x1s[1] = lx1;    y0s[1] = ly0;    y1s[1] = my - g;
                x0s[2] = lx0;    x1s[2] = mx - g; y0s[2] = my + g; y1s[2] = ly1;
                x0s[3] = mx + g; x1s[3] = lx1;    y0s[3] = my + g; y1s[3] = ly1;
                n = 4;
            }
            for (int k = 0; k < n; k++) {
                int h = pick_height(bx, by);
                u8 mat, wmat; pick_mats(h, d, &mat, &wmat);
                /* small random setbacks so blocks are not perfectly flat */
                int sx0 = 0, sy1 = 0;
                if (rnd() % 3 == 0) sx0 = M(rndr(0, 3));
                if (rnd() % 3 == 0) sy1 = M(rndr(0, 3));
                add_building(x0s[k] + sx0, y0s[k], x1s[k], y1s[k] - sy1, h, mat, wmat);
            }
        }
    }
    blk_start[NBLK] = (u16)w->nb; tree_start[NBLK] = (u16)g_ntrees;
}

/* ------------------------------------------------------------ palette */
#include "assets.h"
#include "textures.h"
static const u8 base_rgb[NUM_MATS][3] = {
    {64,72,88},    /* asphalt  */ {184,176,161}, /* sidewalk */ {255,194,51},  /* yellow */
    {90,156,72},    /* grass    */ {124,62,48},   /* brick    */ {98,72,58},    /* brownstone */
    {136,135,132}, /* concrete */ {204,180,134}, /* sandstone*/ {80,103,126},  /* glass */
    {26,113,145},    /* water    */ {239,236,218}, /* white paint / frames */ {50,52,60}, /* trim (also the asphalt shade in building shadows: keep it cool) */
};
static const u8 dark_pct[NUM_MATS] = { 85, 81, 80, 86, 74, 74, 78, 76, 70, 83, 82, 74 };
static const u8 fog_pct[4] = { 0, 20, 46, 80 };
static const u8 haze[3] = { 209, 225, 232 };
/* Hand-picked 5-bit steps, from cool zenith to sunlit marine haze. */
static const u8 sky_day[16][3] = {
    {32,96,184}, {32,112,200}, {40,128,208}, {48,144,216},
    {64,160,224}, {80,168,224}, {96,176,232}, {112,184,232},
    {136,192,232}, {152,200,232}, {168,208,232}, {184,216,232},
    {200,224,232}, {216,232,232}, {255,250,233}, {191,215,239}
};
static const u8 sky_dusk[16][3] = {
    {56,56,136}, {80,64,144}, {104,72,152}, {132,80,152},
    {160,80,144}, {184,88,136}, {208,96,128}, {224,104,112},
    {240,116,96}, {248,132,88}, {255,148,80}, {255,164,88},
    {255,180,104}, {255,196,128}, {255,220,168}, {172,104,144}
};
_Static_assert(TEX_PAL_BASE + TEX_NCOL == 250, "sky star palette");

static u16 rgb15(int r, int g, int b)
{
    r >>= 3; g >>= 3; b >>= 3;
    if (r > 31) r = 31; if (g > 31) g = 31; if (b > 31) b = 31;
    return (u16)(r | (g << 5) | (b << 10));
}

void palette_build(u16 *pal)
{
    for (int m = 0; m < NUM_MATS; m++)
    for (int f = 0; f < 4; f++)
    for (int l = 0; l < 2; l++) {
        int c[3];
        for (int k = 0; k < 3; k++) {
            int v = base_rgb[m][k] * (l ? 100 : dark_pct[m]) / 100;
            c[k] = v + (haze[k] - v) * fog_pct[f] / 100;
        }
        pal[WPAL(m, f, l)] = rgb15(c[0], c[1], c[2]);
    }
    for (int i = 0; i < SPR_NCOL; i++) pal[SPR_PAL_BASE + 1 + i] = spr_palette[i];
    for (int i = 0; i < TEX_NCOL; i++) pal[TEX_PAL_BASE + i] = tex_palette[i];
    for (int i = 0; i < 16; i++)
        pal[sky_slots[i]] = rgb15(sky_day[i][0], sky_day[i][1], sky_day[i][2]);
    pal[250] = pal[0];
    pal[251] = pal[1];
    pal[252] = 0x0C3F;          /* HUD red   */
    pal[253] = 0x1BDF;          /* HUD yellow */
    pal[254] = 0x7FFF;          /* HUD white */
    pal[255] = 0x0000;          /* HUD black */
}

/* ------------------------------------------------------------ day and night */
/* The whole screen is one 256-colour palette, so time of day is a palette re-tint: darker and bluer
   at night, warm at dusk and dawn, a navy night sky, and building windows lit up warm. minute: 0..1439.
   Entries 252..255 (HUD colours) are left alone. Runs in ROM: a few hundred entries every few frames. */
static int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static int smooth(int a, int b, int x)                  /* 0..256 ramp from a to b (minutes) */
{
    if (x <= a) return 0; if (x >= b) return 256;
    return (x - a) * 256 / (b - a);
}
int tod_daylight(int m)                                  /* 256 = full day, 0 = night */
{
    if (m < 4 * 60 + 30 || m >= 21 * 60) return 0;
    if (m < 7 * 60 + 30) return smooth(4 * 60 + 30, 7 * 60 + 30, m);
    if (m < 17 * 60 + 30) return 256;
    return 256 - smooth(17 * 60 + 30, 21 * 60, m);
}
static int warmth(int m)                                 /* 0..256, peaks at sunset (19:00) and sunrise (6:00) */
{
    int a = m - 19 * 60, b = m - 6 * 60;
    if (a < 0) a = -a; if (b < 0) b = -b;
    int d = a < b ? a : b;
    return d >= 90 ? 0 : (90 - d) * 256 / 90;
}
/* v2.13 colour grade of the base palette (owner: "make it prettier"), applied once at boot: saturation x1.15,
   contrast x1.06 round mid grey, warm highlights and cool shadows. Entries 252..255 (HUD) are left alone.
   PAL_GRADE=0 at build time turns it off. */
__attribute__((section(".romcode"))) void palette_grade(u16 *pal)
{
#if PAL_GRADE
    for (int i = 0; i < 252; i++) {
        int c = pal[i], ch[3] = { (c & 31) << 5, ((c >> 5) & 31) << 5, ((c >> 10) & 31) << 5 };   /* 0..992 */
        int l = (ch[0] * 299 + ch[1] * 587 + ch[2] * 114) / 1000;
        for (int k = 0; k < 3; k++) {
            int v = l + (ch[k] - l) * 115 / 100;                /* saturation */
            ch[k] = 512 + (v - 512) * 106 / 100;                /* contrast */
        }
        int l2 = (ch[0] * 299 + ch[1] * 587 + ch[2] * 114) / 1000 - 512;
        ch[0] += l2 * 60 / 1000; ch[1] += l2 * 21 / 1000; ch[2] -= l2 * 48 / 1000;   /* warm light, cool shade */
        int o = 0;
        for (int k = 0; k < 3; k++) { int v = (ch[k] + 16) >> 5; if (v < 0) v = 0; if (v > 31) v = 31; o |= v << (5 * k); }
        pal[i] = (u16)o;
    }
#else
    (void)pal;
#endif
}

__attribute__((section(".romcode"))) void palette_tod(volatile u16 *out, const u16 *day, int minute)
{
    int dl = tod_daylight(minute), w = warmth(minute), n = 256 - dl;
    /* Daylight already matches the cartridge palette. This also restores
       entries borrowed by the map and minigames without another tint. */
    if (dl == 256 && !w) {
        for (int i = 0; i < 252; i++) out[i] = day[i];
        return;
    }
    /* world and sprites: scale each channel; night is moonlit blue, dusk adds orange */
    int mr = 256 - (n * 92 >> 8) + (w * 61 >> 8), mg = 256 - (n * 78 >> 8) + (w * 6 >> 8), mb = 256 - (n * 34 >> 8) - (w * 21 >> 8);     /* v3.16: a little lighter (was 130, 112, 62) */
    for (int i = 8; i < TEX_SIGN_BASE; i++) {
        u16 c = day[i];
        int r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
        out[i] = rgb15(clamp255(r * mr >> 8), clamp255(g * mg >> 8), clamp255(b * mb >> 8));
    }
    /* Lightboxes use the last texture colours, independent of daylight. */
    for (int i = TEX_SIGN_BASE; i < TEX_PAL_BASE + TEX_NCOL; i++) out[i] = day[i];
    /* Reflective road paint stays legible on an unlit LCD. Use just
       the close, bright variants so distant markings still fade. */
    out[WPAL(MAT_YELLOW, 0, 1)] = rgb15(248 - (n*62 >> 8), 192 - (n*53 >> 8), 48);
    out[WPAL(MAT_SILVER, 0, 1)] = rgb15(232 - (n*74 >> 8), 232 - (n*62 >> 8), 216 - (n*26 >> 8));
    /* lit windows: the glass in the light variant glows a warm yellow after dark */
    for (int f = 0; f < 4; f++) {
        int k = WPAL(MAT_GLASS, f, 1), u = n * (4 - f) * 6 / 32;    /* about 75% of the way to lamp-light, fading with distance */
        u16 c = out[k];
        int r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
        out[k] = rgb15(r + ((255 - r) * u >> 8), g + ((190 - g) * u >> 8), b + ((86 - b) * u >> 8));
    }
    /* Cloud tops and the horizon catch the glow from the city. */
    for (int i = 0; i < 16; i++) {
        int t = i == 14 ? 17 : i == 15 ? 11 : i;
        int r = 8 + 4*t, g = 16 + 4*t, b = 48 + 6*t;
        /* v2.21: the city lights the haze above the skyline (sodium orange fading up into the navy) and the
           undersides of the clouds. gl 0..6 over the lowest sky bands. */
        {   int gl = i == 15 ? 4 : i == 14 ? 2 : i > 7 && i < 14 ? i - 7 : 0;
            r += gl * gl * 3; g += gl * gl * 5 / 4; b -= gl * gl / 2; }
        r += (sky_day[i][0] - r) * dl >> 8;
        g += (sky_day[i][1] - g) * dl >> 8;
        b += (sky_day[i][2] - b) * dl >> 8;
        r += (sky_dusk[i][0] - r) * w >> 8;
        g += (sky_dusk[i][1] - g) * w >> 8;
        b += (sky_dusk[i][2] - b) * w >> 8;
        out[sky_slots[i]] = rgb15(r, g, b);
        if (i < 2) {
            /* Fade the two star fields in only after the warm twilight. */
            int glow = (n > 160 ? n - 160 : 0) * (i ? 1 : 2);
            out[250+i] = rgb15(r+glow, g+glow, b+glow);
        }
    }
}

/* v3.11: rain makes the light flat and grey and closes the sky; the credits dim the city behind the letters. */
__attribute__((section(".romcode"))) void palette_mood(volatile u16 *out, int rain, int dim)
{
    u8 sky[256 / 8]; for (int i = 0; i < 32; i++) sky[i] = 0;
    for (int i = 0; i < 16; i++) sky[sky_slots[i] >> 3] |= (u8)(1 << (sky_slots[i] & 7));
    for (int i = 0; i < 252; i++) {
        u32 c = out[i]; int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        if (rain) {
            int l = (r * 5 + g * 9 + b * 2) >> 4, grey = i >= 250 || (sky[i >> 3] >> (i & 7) & 1) ? rain * 14 : rain * 6, k = 256 - rain * 2;
            r = ((r * 256 + (l - r) * grey) * k + 0x8000) >> 16; g = ((g * 256 + (l - g) * grey) * k + 0x8000) >> 16; b = ((b * 256 + (l + 1 - b) * grey) * k + 0x8000) >> 16;
        }
        if (b > 31) b = 31;
        if (dim) { r = r * 9 >> 4; g = g * 9 >> 4; b = b * 10 >> 4; }
        out[i] = (u16)(r | g << 5 | b << 10);
    }
}

#ifdef NEWMAP
#include "newmap.h"
/* new map: in the water or off the map, push toward the nearest dry ground (searched on 16 rays) */
int water_out(int x, int y, int *nx, int *ny)
{
    for (int r = 4; r <= M(64); r = r < M(1) ? r * 2 : r < M(2) ? M(2) : r + M(2))   /* (v3.10: 1/4 m first: over the edge by a toe is no 2 m throw) */
        for (int a = 0; a < 4096; a += 256) {
            int c = icos(a), sn = isin(a);
            int qx = x + ((r * c) >> 14), qy = y + ((r * sn) >> 14);
            if ((unsigned)qx < NM_UNITS && (unsigned)qy < NM_UNITS && nm_surface(qx, qy) != NM_WATER) {
                *nx = c >> 4; *ny = sn >> 4; return r < M(0.5) ? r : M(0.5);
            }
        }
    int gx = NM_UNITS / 2 - x, gy = NM_UNITS / 2 - y;          /* far out: head for the middle of the map */
    int l = isqrt((u32)(gx * gx + gy * gy)); if (l == 0) l = 1;
    *nx = gx * 1024 / l; *ny = gy * 1024 / l;
    return M(0.5);
}
#else
/* collide.c water_push: the push out of the water or back onto the map (rare; Thumb in ROM, so ground_h inlines) */
#define MAP_LO (TMAP_ORIGIN + M(6))
#define MAP_HI (TMAP_ORIGIN + TMAP_W * 16 - M(6))
int water_out(int x, int y, int *nx, int *ny)   /* rare: in the water or off the map */
{
    int gx = ground_h(x + M(2), y) - ground_h(x - M(2), y);
    int gy = ground_h(x, y + M(2)) - ground_h(x, y - M(2));
    if (x < MAP_LO) gx += 64; else if (x > MAP_HI) gx -= 64;
    if (y < MAP_LO) gy += 64; else if (y > MAP_HI) gy -= 64;
    if (gx == 0 && gy == 0) {
        if ((unsigned)x < NB * 1024 && (unsigned)y < NB * 1024) {   /* river / channel block: nearest quay */
            int lx = x & 1023, ly = y & 1023;
            int dl = lx - M(15), dr = M(61) - lx, dd = ly - M(15), du = M(61) - ly, m = dl;
            gx = -1; gy = 0;
            if (dr < m) { m = dr; gx = 1; gy = 0; }
            if (dd < m) { m = dd; gx = 0; gy = -1; }
            if (du < m) { gx = 0; gy = 1; }
            *nx = gx * 1024; *ny = gy * 1024;
            return M(0.5);
        }
        gx = (GRID_U >> 1) - x; gy = (GRID_U >> 1) - y;     /* flat: head for the city */
    }
    int l = isqrt((u32)(gx * gx + gy * gy)); if (l == 0) l = 1;
    *nx = gx * 1024 / l; *ny = gy * 1024 / l;
    return M(0.5);
}
#endif
