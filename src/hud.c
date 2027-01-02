/* New York HUD: text in an original 5x7 pixel font drawn into the frame buffer
   at full 240-pixel resolution, health bar, wanted stars, and a rotating radar. */
#include "engine.h"
#include "game.h"
#include "assets.h"
#include "logo.h"
#include "headfont.h"
#include "portraits.h"
#include "interiors.h"
#include "club_art.h"
#include "minigames.h"
#include "hudart.h"
#define SHOW_PORTRAITS 0
#include "ground.h"

#define COL_RED 252
#define COL_YELLOW 253
#define COL_WHITE 254
#define COL_BLACK 255

#include "textfont.h"                           /* font, font_step, font_soft: tools/textfont.py */

static inline int glyph_index(char ch) { return font_of[(ch - 32) & 63]; }

static u16 *FBH;

static inline void put_px(int x, int y, int c)
{
    if ((unsigned)x >= 240 || (unsigned)y >= 160) return;
    u16 *p = FBH + y * SCR_W + (x >> 1);
    volatile u16 *q = p;                        /* halfword stores only: a byte store to VRAM writes both pixels */
    if (x & 1) *q = (u16)((*q & 0x00FF) | (c << 8));
    else *q = (u16)((*q & 0xFF00) | c);
}

/* rows of whole pixel pairs, two pairs a store (v3.3: runs from VRAM; the bars took 5k cycles a frame from ROM) */
FAST_CODE(0) static __attribute__((noinline)) void fill_pairs(u16 *p, int n, int rows, u32 c4)
{
    do {
        u16 *e = p + n, *next = p + SCR_W;
        if ((unsigned long)p & 2) *p++ = (u16)c4;
        u32 *q = (u32 *)p;
        for (int k = (int)(e - p) >> 3; k > 0; k--) { q[0] = c4; q[1] = c4; q[2] = c4; q[3] = c4; q += 4; }
        while ((u16 *)(q + 1) <= e) *q++ = c4;
        if ((u16 *)q < e) *(u16 *)q = (u16)c4;
        p = next;
    } while (--rows);
}
static void rect(int x, int y, int w, int h, int c)
{
    /* clip, then fill whole 2-pixel words; only the odd edge pixels need read-modify-write */
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > 240) x1 = 240;
    if (y1 > 160) y1 = 160;
    if (x >= x1 || y >= y1) return;
    if (x & 1) { for (int j = y; j < y1; j++) put_px(x, j, c); x++; }
    if (x1 & 1) { x1--; for (int j = y; j < y1; j++) put_px(x1, j, c); }
    if (x < x1) fill_pairs(FBH + y * SCR_W + (x >> 1), (x1 - x) >> 1, y1 - y, (u32)c * 0x01010101u);
}

/* Letters have their own widths. Two or more spaces make a column: the text after them starts where it would with 6 pixels a letter. */
static int text_width(const char *s, int scale)
{
    int x = 0;
    for (const char *p = s; *p; ) {
        if (p[0] == ' ' && p[1] == ' ') {
            while (*p == ' ') { p++; x += font_step[0]; }
            if (x < (int)(p - s) * 6) x = (int)(p - s) * 6;
        } else x += font_step[glyph_index(*p++)];
    }
    return x * scale;
}

#ifndef HOST
/* On hardware, small text goes out as 8x8 OBJ glyphs: free for the CPU. */
EWRAM_BSS TxtObj g_txt[MAX_TXT]; int g_ntxt; EWRAM_BSS int g_icon;
static void text_draw(int x, int y, const char *s, const char *from, int col, int scale);
FAST_CODE(2) static __attribute__((noinline)) void text(int x, int y, const char *s, int col, int scale)
{
    if (scale > 1) { text_draw(x, y, s, s, col, scale); return; }
    const u32 at = (u32)(y & 255), tile = 592u | (col == COL_WHITE ? 2u << 12 : col == COL_YELLOW ? 3u << 12 : 4u << 12);
    const char *word = s; int word_n = g_ntxt; const int x0 = x;
    for (const char *p = s; *p; ) {
        if (*p == ' ') {
            const char *q = p; while (*p == ' ') { p++; x += font_step[0]; }
            if (p - q > 1 && x < x0 + (int)(p - s) * 6) x = x0 + (int)(p - s) * 6;
            word = p; word_n = g_ntxt;
            continue;
        }
        if (g_ntxt >= MAX_TXT) {                 /* out of hardware glyphs: draw the rest, from the start of the word (a glyph's edge would cover the next letter) */
            g_ntxt = word_n; text_draw(x0, y, s, word, col, 1); return;
        }
        const int g = glyph_index(*p++);
        TxtObj *o = &g_txt[g_ntxt++];
        o->a01 = at | (u32)((x - 1) & 511) << 16; o->a2 = tile + (u32)g;      /* a tile's first column is the outline's */
        x += font_step[g];
    }
}
void hud_glyph_tile(int g, u32 *tile) { for (int y = 0; y < 8; y++) tile[y] = font[g][y]; }
_Static_assert(80 + sizeof font / sizeof font[0] <= 136, "font overlaps gauge tiles");
int hud_nglyphs(void) { return (int)(sizeof font / sizeof font[0]); }
#endif
/* text drawn into the picture, the part of it before `from` left out */
static void text_draw(int x, int y, const char *s, const char *from, int col, int scale)
{
    const u8 *soft = font_soft[col == COL_WHITE ? 0 : col == COL_YELLOW ? 1 : 2];
    const u8 ink[5] = { 0, (u8)col, COL_BLACK, soft[0], soft[1] };
    const int x0 = x;
    for (const char *p = s; *p; ) {
        if (p[0] == ' ' && p[1] == ' ') {
            while (*p == ' ') { p++; x += font_step[0] * scale; }
            if (x < x0 + (int)(p - s) * 6 * scale) x = x0 + (int)(p - s) * 6 * scale;
            continue;
        }
        const int g = glyph_index(*p++);
        if (p > from) for (int r = 0; r < 8; r++) {
            u32 row = font[g][r];
            for (int b = -1; row; b++, row >>= 4) if (row & 15)
                for (int sy = 0; sy < scale; sy++) for (int sx = 0; sx < scale; sx++)
                    put_px(x + b * scale + sx, y + r * scale + sy, ink[row & 15]);
        }
        x += font_step[g] * scale;
    }
}

#ifdef HOST
static void text(int x, int y, const char *s, int col, int scale) { text_draw(x, y, s, s, col, scale); }
#endif
/* HUD art sprite: tile index into hud_art_tiles, shape 0 8x8, 1 8x16, 2 32x16 */
static void spr(int x, int y, int tile, int shape)
{
#ifndef HOST
    if (g_ntxt >= MAX_TXT) return;
    TxtObj *o = &g_txt[g_ntxt++];
    static const u32 sh[3] = { 0, 0x8000, 0x80004000u };    /* 8x8, 8x16, 32x16 */
    o->a01 = ((u32)(y & 255) | (u32)(x & 511) << 16) | sh[shape]; o->a2 = (u32)(672 + tile) + (6u << 12);
#else
    static const u8 map16[16] = { 0, 254, 255, 254, 254, 255, 253, 255, 253, 255, 252, 252, 252, 254, 255, 255 };   /* PC preview: nearest HUD colours */
    int tw = shape == 2 ? 4 : 1, th = shape == 0 ? 1 : 2;
    for (int ty = 0; ty < th; ty++) for (int tx = 0; tx < tw; tx++) {
        const unsigned int *t = hud_art_tiles[tile + ty * tw + tx];
        for (int py = 0; py < 8; py++) for (int px = 0; px < 8; px++) {
            int c = (t[py] >> (px * 4)) & 15;
            if (c) put_px(x + tx * 8 + px, y + ty * 8 + py, map16[c]);
        }
    }
#endif
}
FAST_CODE(1) static int big_num(int xr, int y, const char *s, int green)       /* big outlined digits, right-aligned at xr */
{
    int n = 0; while (s[n]) n++;
    int x = xr - n * 7;
    for (int i = 0; i < n; i++) {
        char ch = s[i]; int g = ch == '$' ? 10 : ch == ':' ? 11 : ch - '0';
        if (g < 0 || g > 11) continue;
#ifdef HOST
        spr(x + i * 7, y, (green ? HA_BIGG : HA_BIGW) + g * 2, 1);
#else
        spr(x + i * 7, y, (green ? 1 << 12 : 0) + HA_BIGW + g * 2, 1);      /* green: the next palette bank */
#endif
    }
    return x;
}
static void text_center(int y, const char *s, int col, int scale) { text(120 - text_width(s, scale) / 2, y, s, col, scale); }
/* text drawn into the frame buffer even on hardware (static screens with lots of text, like shops) */
#define text_f text                       /* hardware glyphs while they last, then the frame buffer */

static char *fmt_int(char *p, int v)
{
    char tmp[12]; int n = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

extern u16 ol_buf[];                            /* render.c: a whole-screen buffer, free on the 2D screens */
static const Img *big_held;                     /* the packed whole-screen picture that lies unpacked in ol_buf */
void hud_big_drop(void) { big_held = 0; }
static void unpack_big(const Img *im)           /* tools/pack_art.py, form 1: pairs of pixels */
{
    const u16 *s = (const u16 *)im->px; u16 *o = ol_buf, *const end = o + 120 * im->h;
    while (o < end) {
        int n = *s++;
        if (n < 0x8000) { do *o++ = *s++; while (--n); }
        else { const u16 *b = o - *s++; n &= 0x7fff; for (; n >= 4; n -= 4, b += 4, o += 4) { o[0] = b[0]; o[1] = b[1]; o[2] = b[2]; o[3] = b[3]; } for (; n; n--) *o++ = *b++; }
    }
}
static const u8 *unpack_row(const u8 *s, u8 *row, int w, int *from, int *to)      /* form 2: one row; the pixels from..to-1 hold all there is to see */
{
    int x = 0, a = w, b = 0;
    while (x < w) {
        int n = *s++;
        if (n >= 0x80 && n < 0xC0) { for (n -= 0x7f; n; n--) row[x++] = 0; continue; }
        if (x < a) a = x;
        if (n < 0x80) { for (n++; n; n--) row[x++] = *s++; } else { const int c = *s++; for (n -= 0xBD; n; n--) row[x++] = (u8)c; }
        b = x;
    }
    *from = a; *to = b; return s;
}
static void blit_img(const Img *im, int x0, int y0)     /* palette-index image, 0 = transparent */
{
    Img plain;
    if (im->kind == 1) {
        if (FBH == ol_buf) { big_held = 0; unpack_big(im); return; }       /* a room: the rest of the shop goes on top of it there */
        if (big_held != im) { unpack_big(im); big_held = im; }
        plain = *im; plain.px = (const u8 *)ol_buf; im = &plain;
    }
    if (x0 == 0 && y0 == 0 && im->w == 240 && im->h >= 98 && !((u32)im->px & 3)) {   /* opaque and the full width (a room above its menu, or a whole screen): one block copy */
#ifdef HOST
        for (int i = 0; i < 120 * im->h; i++) FBH[i] = (u16)(im->px[2 * i] | (im->px[2 * i + 1] << 8));
#else
        *(volatile u32 *)0x040000D4 = (u32)im->px; *(volatile u32 *)0x040000D8 = (u32)FBH;
        *(volatile u32 *)0x040000DC = (u32)(60 * im->h) | 0x84000000u;      /* DMA3, 32-bit words, start now */
#endif
        return;
    }
    int xs = x0 < 0 ? 0 : x0, xe = x0 + im->w > 240 ? 240 : x0 + im->w;
    if (xs >= xe) return;
    const u8 *pk = im->px;
    if (im->kind == 2 && x0 >= 0 && x0 + im->w <= 240) {           /* nothing cut off at the sides: from the packed rows right into the picture */
        for (int y = y0; y < y0 + im->h && y < 160; y++) {
            int x = x0; const int end = x0 + im->w;
            while (x < end) {
                int n = *pk++;
                if (n >= 0x80 && n < 0xC0) { x += n - 0x7f; continue; }
                const int same = n >= 0xC0; n = same ? n - 0xBD : n + 1;
                const u8 *p = pk; pk += same ? 1 : n;
                if (y >= 0) {
                    u16 *q = FBH + y * 120 + (x >> 1); int m = n;
                    if (x & 1) { volatile u16 *v = q++; *v = (u16)((*v & 0x00FF) | *p << 8); p += !same; m--; }
                    if (same) { const u16 c = (u16)(*p * 257); for (; m > 1; m -= 2) *q++ = c; }
                    else for (; m > 1; m -= 2, p += 2) *q++ = (u16)(p[0] | p[1] << 8);
                    if (m) { volatile u16 *v = q; *v = (u16)((*v & 0xFF00) | *p); }
                }
                x += n;
            }
        }
        return;
    }
    u8 line[240];
    const int xs0 = xs, xe0 = xe;
    for (int y = 0; y < im->h; y++) {
        int sy = y0 + y;
        if (im->kind) {
            int a, b; if (sy >= 160) return;
            pk = unpack_row(pk, line, im->w, &a, &b);
            xs = a + x0 > xs0 ? a + x0 : xs0; xe = b + x0 < xe0 ? b + x0 : xe0; if (xs >= xe) continue;
        }
        if (sy < 0 || sy >= 160) continue;
        const u8 *src = im->kind ? line - x0 : im->px + y * im->w - x0;     /* indexed by screen x */
        u16 *row = FBH + sy * 120;
        int sx = xs;
        if (sx & 1) { int v = src[sx]; if (v) { volatile u16 *q = row + (sx >> 1); *q = (u16)((*q & 0x00FF) | (v << 8)); } sx++; }
        for (; sx + 1 < xe; sx += 2) {               /* whole 2-pixel words */
            int a = src[sx], b = src[sx + 1];
            if (!(a | b)) continue;
            u16 *w = &row[sx >> 1];
            if (a && b) *w = (u16)(a | (b << 8));
            else if (a) { volatile u16 *q = w; *q = (u16)((*q & 0xFF00) | a); }
            else { volatile u16 *q = w; *q = (u16)((*q & 0x00FF) | (b << 8)); }
        }
        if (sx < xe) { int v = src[sx]; if (v) { volatile u16 *q = row + (sx >> 1); *q = (u16)((*q & 0xFF00) | v); } }
    }
}
/* The big headings (PAUSED, STATS, ...) in the "Price Is Right" face: tools/headfont.py. Drawn into the picture.
   A letter with a tail runs it under the next one; tails go where word() in headfont.py puts them. */
static const HeadGlyph *head_glyph(const char *s, int i, int *last)
{
    int k = s[i] - 32;
    if (k < 0 || k > 63 || head_index[k] == 255) return 0;
    if (head_tail[k] && s[i + 1] >= 'A' && s[i + 1] <= 'Z' && i - *last > 2) { *last = i; return &head_glyphs[head_tail[k]]; }
    return &head_glyphs[head_index[k]];
}
static int head_width(const char *s)
{
    int w = 1, last = -9;
    for (int i = 0; s[i]; i++) { const HeadGlyph *g = head_glyph(s, i, &last); w += g ? g->adv : HEAD_SPACE; }
    return w;
}
static void head(int x, int y, const char *s, int col)      /* x, y: the corner of the outline */
{
    int last = -9;
    for (int i = 0; s[i]; i++) {
        const HeadGlyph *g = head_glyph(s, i, &last);
        if (!g) { x += HEAD_SPACE; continue; }
        if (x >= 0 && x + g->w <= 240 && y >= 0 && y + HEAD_H <= 160) {
            const u8 *src = g->px;
            for (int r = 0; r < HEAD_H; r++) {
                volatile u16 *q = FBH + (y + r) * 120 + (x >> 1);
                int n = g->w;
                if (x & 1) { int v = *src++; n--; if (v) *q = (u16)((*q & 0x00FF) | (v == 1 ? col : v) << 8); q++; }
                for (; n > 1; n -= 2, src += 2, q++) {
                    int a = src[0], b = src[1];
                    if (!(a | b)) continue;
                    if (a == 1) a = col;
                    if (b == 1) b = col;
                    if (a && b) *q = (u16)(a | b << 8);
                    else if (a) *q = (u16)((*q & 0xFF00) | a);
                    else *q = (u16)((*q & 0x00FF) | b << 8);
                }
                if (n) { int v = *src++; if (v) *q = (u16)((*q & 0xFF00) | (v == 1 ? col : v)); }
            }
        }
        x += g->adv;
    }
}
static void head_center(int y, const char *s, int col) { head(120 - head_width(s) / 2, y, s, col); }
#define GARAGE_KEY 0x7f000000
static int shop_key = -1;                       /* what ol_buf holds for the shop screen (-1: nothing) */
static void copy_screen(const u16 *src, u16 *dst)
{
#ifdef HOST
    for (int i = 0; i < 120 * 160; i++) dst[i] = src[i];
#else
    *(volatile u32 *)0x040000D4 = (u32)src; *(volatile u32 *)0x040000D8 = (u32)dst;
    *(volatile u32 *)0x040000DC = (240 * 160 / 4) | 0x84000000u;      /* DMA3, 32-bit words, start now */
#endif
}
static void shade_band(int y0, int y1)          /* darken a strip of the frame (checker of black) */
{
    for (int y = y0; y < y1; y++) {
        u16 *r = FBH + y * 120;
        for (int x = (y & 1); x < 120; x += 2) r[x] = (u16)(COL_BLACK | (COL_BLACK << 8));
    }
}
static void draw_menu(int y)
{
    for (int i = 0; i < g_hud.menu_n; i++) {
        int sel = i == g_hud.menu_sel;
        int w = text_width(g_hud.menu_item[i], 1);
        int x = (240 - w) / 2;
        if (sel) text(x - 10, y + i * 11, ">", COL_YELLOW, 1);
        text(x, y + i * 11, g_hud.menu_item[i], sel ? COL_YELLOW : COL_WHITE, 1);
    }
}

int g_face = -1, g_face_x, g_face_y;            /* portrait to show as a hardware sprite (GBA) */
static int face_of(const char *who)
{
    if (!who) return -1;
    for (int k = 0; k < NFACES; k++) {
        const char *a = who, *b = face_names[k];
        while (*a && *a == *b) { a++; b++; }
        if (!*a && !*b) return k;
    }
    return -1;
}
/* join the page's two lines and word-wrap them to 'width' characters (up to 3 lines) */
static int wrap_lines(const char *l1, const char *l2, int width, char out[3][40])
{
    char buf[96]; int n = 0;
    for (const char *p = l1; p && *p && n < 94; p++) buf[n++] = *p;
    if (l2 && *l2 && n < 94) { buf[n++] = ' '; for (const char *p = l2; *p && n < 95; p++) buf[n++] = *p; }
    buf[n] = 0;
    int nl = 0, i = 0;
    while (buf[i] && nl < 3) {
        while (buf[i] == ' ') i++;
        int end = i, last = -1;
        while (buf[end] && end - i < width) { if (buf[end] == ' ') last = end; end++; }
        if (buf[end] && buf[end] != ' ' && last > i) end = last;     /* break at the last space */
        int k = 0; for (int j = i; j < end && k < 39; j++) out[nl][k++] = buf[j];
        while (k > 0 && out[nl][k - 1] == ' ') k--;
        out[nl][k] = 0; nl++; i = end;
    }
    return nl;
}

/* drawing helpers for the minigames */
void hud_blit(const Img *im, int x, int y) { blit_img(im, x, y); }
void hud_blit_to(u16 *dst, const Img *im, int x, int y) { u16 *o = FBH; FBH = dst; blit_img(im, x, y); FBH = o; }   /* into a 240x160 buffer */
void hud_rect(int x, int y, int w, int h, int c) { rect(x, y, w, h, c); }
void hud_text(int x, int y, const char *s, int col, int scale) { text_f(x, y, s, col, scale); }
int hud_head(int y, const char *s, int col) { if (head_width(s) > 240) return 0; head_center(y, s, col); return 1; }
void hud_px(int x, int y, int c) { put_px(x, y, c); }


/* ------------------------------------------------------------ city map (pause menu > MAP) */
/* The radar's 2 m map, shrunk to 160x160 pixels in the middle of the screen, north up (x right,
   y down, as on the radar texture). Built once into EWRAM in the day palette, then copied each frame. */
#define MAP_X0 40
#ifdef NEWMAP
#include "newmap.h"
#define MM_W NM_RADAR_W
#define MM_PX(mx, my) nm_radar(mx, my)
#define MM_ORIGIN 0
#else
#define MM_W RADAR_MAP_W
#define minimap radar_map
#define MM_PX(mx, my) minimap[(my) * MM_W + (mx)]
#define MM_ORIGIN TMAP_ORIGIN
#endif
#define MAP_PX 160
static const u16 radar_rgb[16] = { 0, 0x2082, 0x7399, 0x55C1, 0x7FFF, 0x7EBA, 0x13FF, 0x13E4, 0x033F, 0x7D08, 0x4569, 0x3644, 0x3ED8, 0x7FE4, 0x0C7F, 0x7C1F };
static int pal_near(const u16 *pal, int r, int g, int b)    /* closest day-palette entry, 5-bit channels */
{
    int best = 255, bd = 1 << 30;
    for (int i = 8; i < 256; i++) {
        int c = pal[i], dr = (c & 31) - r, dg = ((c >> 5) & 31) - g, db = ((c >> 10) & 31) - b;
        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
/* bowling orange, pool blue, guns red, store green, pawn gold, car lot lilac, club magenta (BGR555):
   the same colours as the shop icons on the radar (radar palette entries 8, 9, 14, 7, 6, 5, 15) */
const u16 map_marker_rgb[7] = { 0x033F, 0x7D08, 0x0C7F, 0x13E4, 0x13FF, 0x7EBA, 0x7C1F };
#define MAP_KINDS 14
EWRAM_BSS static u8 map_icol[MAP_KINDS];  /* you, job, side job, home, workshop, clothes, golf | bowling, pool, guns, store, pawn, cars, clubs */
EWRAM_BSS static u8 map_lut[16];          /* radar colour -> day palette entry */
#ifdef NEWMAP
EWRAM_BSS static u16 map_lutw[256];   /* a radar byte (two texels) -> both palette entries */
#endif
static int map_ready;
int hud_map_span(void) { return MM_W * 32; }
int hud_map_origin(void) { return MM_ORIGIN; }
static void map_build(void)
{
    u16 pal[256]; palette_build(pal);
    for (int i = 0; i < 16; i++) { int c = radar_rgb[i]; map_lut[i] = (u8)pal_near(pal, c & 31, (c >> 5) & 31, (c >> 10) & 31); }
    map_lut[0] = map_lut[3];                                /* outside the map: sea */
#ifdef NEWMAP
    for (int b = 0; b < 256; b++) map_lutw[b] = (u16)(map_lut[b & 15] | (map_lut[b >> 4] << 8));
#endif
    /* marker colours: you white, job yellow (HUD colours), the shops in sky entries 1..7, which the map
       screen does not use and gba_main loads with map_marker_rgb while the map is up */
    static const u8 icol[MAP_KINDS] = { COL_WHITE, COL_YELLOW, 4, COL_WHITE, 1, 2, COL_WHITE, 1, 2, 3, 4, 5, 6, 7 };
    for (int i = 0; i < MAP_KINDS; i++) map_icol[i] = icol[i];
    map_ready = 1;
}
static int map_px(int tx, int ty)                          /* radar colour at a map texel, sea outside */
{
    if ((unsigned)tx >= MM_W || (unsigned)ty >= MM_W) return 3;
    return MM_PX(tx, ty) & 15;
}
/* The view is drawn as the city is seen from the street: +y up the screen (the 3D view and the radar
   both have the right of heading (c, s) at (s, -c), so with +x to the right, +y must point up) */
static void map_to_screen(int wx, int wy, int *sx, int *sy)
{
    /* floor division (v2.22): rounding toward zero put icons left of or above the centre one pixel off,
       so they did not move in step with the picture when the view slides */
    int u = g_hud.map_upp, dx = wx - g_hud.map_cx, dy = wy - g_hud.map_cy;
    int fx = dx >= 0 ? dx / u : -((-dx + u - 1) / u), fy = dy >= 0 ? dy / u : -((-dy + u - 1) / u);
    *sx = MAP_X0 + MAP_PX / 2 + fx;
    *sy = MAP_PX / 2 - fy;
}
static void map_put(int x, int y, int col)
{
    if (x >= MAP_X0 && x < MAP_X0 + MAP_PX && y >= 0 && y < MAP_PX) put_px(x, y, col);
}
static void map_mark(int x, int y, int r, int col)        /* square of radius r with a black rim */
{
    for (int j = -r - 1; j <= r + 1; j++)
        for (int i = -r - 1; i <= r + 1; i++) {
            int rim = j < -r || j > r || i < -r || i > r;
            map_put(x + i, y + j, rim ? COL_BLACK : col);
        }
}
static void map_store(int x, int y, int kind, int col)    /* the radar's icons: a storefront, a house, a spanner, a shirt */
{
    static const char art[4][7][10] = {
        { "kkkkkkkkk", "koooooook", "ko#o#o#ok", "koooooook", "ko#ooo#ok", "ko#ooo#ok", "kkkkkkkkk" },
        { "...kkk...", "..kkokk..", ".kkoookk.", "kkoooookk", "koooooook", ".koo#ook.", ".kkkkkkk." },
        { ".kkk.kkk.", ".kok.kok.", ".kookook.", ".kkoookk.", "..kkokk..", "...kok...", "...kkk..." },
        { "kkkk.kkkk", "kookkkook", "koooooook", "kkoooookk", ".koooook.", ".koooook.", ".kkkkkkk." } };
    for (int j = 0; j < 7; j++) for (int i = 0; i < 9; i++) {
        char ch = art[kind][j][i];
        if (ch != '.') map_put(x - 4 + i, y - 3 + j, ch == 'o' ? col : COL_BLACK);
    }
}
/* shop types with their own icon: 1 a home, 2 a workshop, 3 a clothes shop */
static inline int shop_art(int type) { return type >= 8 ? type - 7 : 0; }
static int arrow_in(int f, int l)                           /* inside the arrow? f along the heading, l across (1/16 px) */
{
    /* tip (6, 0), back corners (-4, +-4.5), notch (-1.5, 0): two triangles either side of the spine */
    if (l < 0) l = -l;
    const int tf = 96, bf = -64, bl = 72, nf = -24;
    int e1 = (bf - tf) * (l - 0) - (bl - 0) * (f - tf);      /* the outer edge, tip to corner */
    int e2 = (nf - bf) * (l - bl) - (0 - bl) * (f - bf);     /* the back edge, corner to notch */
    return f <= tf && l <= bl && e1 >= 0 && e2 >= 0;
}
static void map_arrow(int x, int y, int ang)               /* you: an arrow pointing the way you face, black rim */
{
    int c = icos(ang), s = -isin(ang);                     /* on screen: +y is up, so the heading's y flips */
    EWRAM_BSS static u8 m[17][17];
    for (int j = -8; j <= 8; j++) for (int i = -8; i <= 8; i++) {
        int f = (i * c + j * s) >> 10, l = (i * s - j * c) >> 10;   /* 1/16 px */
        m[j + 8][i + 8] = (u8)arrow_in(f, l);
    }
    for (int j = 0; j < 17; j++) for (int i = 0; i < 17; i++) {
        int in = m[j][i], near = 0;
        for (int b = -1; b <= 1 && !near; b++) for (int a = -1; a <= 1; a++) {
            int u = i + a, v = j + b;
            if (u >= 0 && u < 17 && v >= 0 && v < 17 && m[v][u]) { near = 1; break; }
        }
        if (in) map_put(x + i - 8, y + j - 8, COL_WHITE);
        else if (near) map_put(x + i - 8, y + j - 8, COL_BLACK);
    }
}
/* v2.22: the map used to resample all 25,600 texels, the shop icons and the arrow every frame (6-7 fps,
   so panning and zooming felt sluggish). Each video page remembers the view it last drew; an unchanged
   view skips straight to the blinking job markers and the OBJ text. map_forget() runs while the map is shut
   (the 3D view overwrites both pages). The fill uses a per-column table of texel offsets. */
typedef struct { const u16 *fb; int cx, cy, upp, px, py, pang, ax, ay; } MapSig;
EWRAM_BSS static MapSig map_sig[2];
static void map_forget(void) { map_sig[0].fb = map_sig[1].fb = 0; }
/* fill screen rows ya..yb-1, pixel pairs qa..qb-1 of the map view (pair 0 = screen x MAP_X0) */
static void map_fill(int step, int tx0, int ya, int yb, int qa, int qb)
{
    if (ya < 0) ya = 0; if (yb > 160) yb = 160; if (qa < 0) qa = 0; if (qb > MAP_PX / 2) qb = MAP_PX / 2;
    if (ya >= yb || qa >= qb) return;
#ifdef NEWMAP
    /* per screen column: the texel's column and which nibble (0 or 8 = shift into
       map_lutw); the columns on the map form one run xa..xb-1, the rest are sea */
    EWRAM_BSS static u16 coff[MAP_PX]; EWRAM_BSS static u8 csh[MAP_PX];
    int xa = MAP_PX, xb = 0;
    for (int x = 2 * qa, tx = tx0 + 2 * qa * step; x < 2 * qb; x++, tx += step) {
        int u = tx >> 16;
        if ((unsigned)u < NM_RADAR_W) { coff[x] = (u16)u; csh[x] = (u8)((u & 1) << 3); if (x < xa) xa = x; xb = x + 1; }
    }
    const int sea = map_lut[3];
    const u16 seaw = (u16)(sea * 0x0101);
    int pa = (xa + 1) >> 1, pb = xb >> 1;                    /* pairs with both columns on the map */
    if (pa < qa) pa = qa; if (pb > qb) pb = qb;
#endif
    for (int y = ya; y < yb; y++) {
        u16 *d = FBH + y * 120 + MAP_X0 / 2;
        int ty = (((g_hud.map_cy - MM_ORIGIN) << 11) + (MAP_PX / 2 - y) * step) >> 16;
#ifdef NEWMAP
        if ((unsigned)ty >= NM_RADAR_W || xa >= xb) {
            for (int x = qa; x < qb; x++) d[x] = seaw;
            continue;
        }
        const u16 *row = nm_radar_index + (ty >> 3) * NM_RADAR_T;
        const u16 *tl = nm_radar_tiles + ((ty & 7) >> 1);           /* this pair of texel rows of every tile */
        const u8 *rw = (const u8 *)(nm_radar_rows + (ty & 1));
        const u16 *lw = map_lutw;
#define MAPB(u) rw[tl[row[(u) >> 3] * 4] * 8 + (((u) >> 1) & 3)]
#define MAPC(c) ((c) >= xa && (c) < xb ? (lw[MAPB(coff[c])] >> csh[c]) & 255 : sea)
        for (int x = qa; x < pa; x++) d[x] = (u16)(MAPC(2 * x) | (MAPC(2 * x + 1) << 8));   /* west edge */
        {   const u16 *co = coff + 2 * pa; const u8 *cs = csh + 2 * pa;
            u16 *dd = d + pa, *de = d + pb;
            while (dd < de) {
                unsigned c0 = (lw[MAPB(co[0])] >> cs[0]) & 255, c1 = (lw[MAPB(co[1])] >> cs[1]) & 255;
                *dd++ = (u16)(c0 | (c1 << 8));
                co += 2; cs += 2;
            }
        }
        for (int x = pb > pa ? pb : pa; x < qb; x++) d[x] = (u16)(MAPC(2 * x) | (MAPC(2 * x + 1) << 8));   /* east edge */
#undef MAPC
#else
        int tx = tx0 + 2 * qa * step;
        for (int x = qa; x < qb; x++, tx += 2 * step)
            d[x] = (u16)(map_lut[map_px(tx >> 16, ty)] | (map_lut[map_px((tx + step) >> 16, ty)] << 8));
#endif
    }
}
/* move the map view's pixels on this page: content moves left by k pixels (k even) and down by m rows */
static void map_shift(int k, int m)
{
    int q = k / 2;                                           /* pairs */
    int ya = m > 0 ? 159 : 0, yb = m > 0 ? -1 : 160, dy = m > 0 ? -1 : 1;
    for (int y = ya; y != yb; y += dy) {
        int sy = y - m;
        if (sy < 0 || sy >= 160) continue;
        u16 *d = FBH + y * 120 + MAP_X0 / 2;
        const u16 *s_ = FBH + sy * 120 + MAP_X0 / 2;
        if (q >= 0) for (int x = 0; x + q < MAP_PX / 2; x++) d[x] = s_[x + q];
        else for (int x = MAP_PX / 2 - 1; x + q >= 0; x--) d[x] = s_[x + q];
    }
}
static void map_draw(void)
{
    if (!map_ready) map_build();
    const int upp = g_hud.map_upp;
    /* texel steps in 16.16: one texel is 32 units */
    const int step = upp << 11;
    const int tx0 = ((g_hud.map_cx - MM_ORIGIN) << 11) - (MAP_PX / 2) * step;
    /* where the arrow goes (clamped to the view's edge when you are off it) */
    int ax, ay, aclamp = 0;
    map_to_screen(g_hud.px, g_hud.py, &ax, &ay);
    if (ax < MAP_X0 + 4) { ax = MAP_X0 + 4; aclamp = 1; } if (ax > MAP_X0 + MAP_PX - 5) { ax = MAP_X0 + MAP_PX - 5; aclamp = 1; }
    if (ay < 4) { ay = 4; aclamp = 1; } if (ay > MAP_PX - 5) { ay = MAP_PX - 5; aclamp = 1; }
    MapSig now = { FBH, g_hud.map_cx, g_hud.map_cy, upp, g_hud.px, g_hud.py, g_hud.pang, ax, ay };
    MapSig *slot = map_sig[0].fb == FBH ? &map_sig[0] : map_sig[1].fb == FBH ? &map_sig[1] : !map_sig[0].fb ? &map_sig[0] : &map_sig[1];
    MapSig old = *slot;
    *slot = now;
    int same = old.fb == FBH && old.cx == now.cx && old.cy == now.cy && old.upp == now.upp &&
               old.px == now.px && old.py == now.py && old.pang == now.pang;
    /* v2.22: panning moves the view by whole pixels; slide the picture already on this page and draw
       only the strips it uncovers (same sampling grid, so the result is identical to a full redraw) */
    int k = 0, m = 0, slid = 0;
    if (!same && old.fb == FBH && old.upp == upp && old.px == now.px && old.py == now.py && old.pang == now.pang &&
        (now.cx - old.cx) % upp == 0 && (now.cy - old.cy) % upp == 0) {
        k = (now.cx - old.cx) / upp; m = (now.cy - old.cy) / upp;
        slid = !(k & 1) && k > -MAP_PX / 2 && k < MAP_PX / 2 && m > -80 && m < 80;
    }
    if (slid) {
        map_shift(k, m);
        if (k > 0) map_fill(step, tx0, 0, 160, MAP_PX / 2 - k / 2, MAP_PX / 2);
        if (k < 0) map_fill(step, tx0, 0, 160, 0, -k / 2);
        if (m > 0) map_fill(step, tx0, 0, m, 0, MAP_PX / 2);
        if (m < 0) map_fill(step, tx0, 160 + m, 160, 0, MAP_PX / 2);
        /* the fixed overlays moved with the picture: repaint under them (north marker, an arrow held
           at the edge, the shop icons near the edges are redrawn below in any case) */
        int ak = k < 0 ? -k : k, am = m < 0 ? -m : m;
        map_fill(step, tx0, 0, 16 + am, (MAP_PX - 14 - ak) / 2, MAP_PX / 2);
        int ox = old.ax - k - MAP_X0, oy = old.ay + m;            /* where the old arrow now sits */
        map_fill(step, tx0, oy - 10, oy + 11, (ox - 10) / 2, (ox + 12) / 2);
        (void)aclamp;
    } else if (!same) {
        for (int y = 0; y < 160; y++) {
            u16 *r = FBH + y * 120;
            for (int x = 0; x < MAP_X0 / 2; x++) { r[x] = (u16)(COL_BLACK * 0x0101); r[x + (MAP_X0 + MAP_PX) / 2] = (u16)(COL_BLACK * 0x0101); }
        }
        map_fill(step, tx0, 0, 160, 0, MAP_PX / 2);
    }
    static const u8 shop_icon[11] = { 9, 10, 11, 12, 7, 8, 13, 6, 3, 4, 5 };   /* SHOP_GUN, STORE, PAWN, CARS, BOWL, POOL, CLUB, GOLF, SAFE, MOD, CLOTHES -> colour slot */
    static int tick; tick++;
    int blink = (tick >> 3) & 1;
    if (!same) for (int i = 0; i < g_hud.map_n; i++) {
        int x, y; map_to_screen(g_hud.map_x[i], g_hud.map_y[i], &x, &y);
        int t = g_hud.map_t[i];
        if (t >= 10) { int k = (t - 10) & 31; map_store(x, y, shop_art(k), map_icol[t >= 42 && k == 8 ? 10 : shop_icon[k]]); }   /* your own homes are green */
    }
    for (int i = 0; i < g_hud.map_n; i++) {                  /* jobs on top */
        int x, y; map_to_screen(g_hud.map_x[i], g_hud.map_y[i], &x, &y);
        int t = g_hud.map_t[i];
        if (t == 6) map_mark(x, y, 1, COL_WHITE);                 /* one of Roman's letters */
        else if (t < 10) map_mark(x, y, 2, blink ? (t == 5 ? map_icol[2] : COL_YELLOW) : t == 5 ? COL_WHITE : COL_RED);
    }
    if (!same) {
        map_arrow(ax, ay, g_hud.pang);
    }
    /* north marker in the view's top right corner */
    if (!same) {
        for (int j = 0; j < 13; j++) for (int i = 0; i < 9; i++) put_px(MAP_X0 + MAP_PX - 12 + i, 2 + j, COL_BLACK);
        for (int j = 0; j < 3; j++) for (int i = -j; i <= j; i++) put_px(MAP_X0 + MAP_PX - 8 + i, 3 + j, COL_RED);
    }
    text(MAP_X0 + MAP_PX - 10, 7, "N", COL_RED, 1);
    /* legend down the two side panels, controls at the bottom */
    static const char *names[MAP_KINDS] = { "YOU", "JOB", "SIDE", "HOME", "MODS", "WEAR", "GOLF", "BOWL", "POOL", "GUNS", "STORE", "PAWN", "CARS", "CLUBS" };
    if (!same) {
        rect(2, 15, 36, 1, COL_YELLOW);
        rect(202, 15, 36, 1, COL_YELLOW);
        rect(2, 114, 36, 1, WPAL(MAT_GLASS, 0, 0));
        rect(202, 114, 36, 1, WPAL(MAT_GLASS, 0, 0));
    }
    text(4, 4, "MAP", COL_YELLOW, 1);
    text(202, 4, "SHOPS", COL_YELLOW, 1);
    for (int i = 0; i < MAP_KINDS; i++) {
        int px = i < 7 ? 2 : MAP_X0 + MAP_PX + 1, py = 22 + (i < 7 ? i : i - 7) * 13;
        static const u8 mini[3][5] = { { 4, 14, 31, 27, 27 }, { 17, 27, 14, 4, 4 }, { 27, 31, 14, 14, 14 } };
        if (!same) for (int j = 0; j < 5; j++) for (int k = 0; k < 5; k++)
            if (i < 3 || i > 5 || mini[i - 3][j] >> k & 1) put_px(px + k, py + j, map_icol[i]);
        text(px + 7 - (i >= 7), py, names[i], COL_WHITE, 1);
    }
    text(2, 120, "PAD", COL_YELLOW, 1); text(2, 130, "MOVE", COL_WHITE, 1);
    text(MAP_X0 + MAP_PX + 2, 120, "L/R", COL_YELLOW, 1); text(MAP_X0 + MAP_PX + 2, 130, "ZOOM", COL_WHITE, 1);
    text(MAP_X0 + MAP_PX + 2, 142, "SEL", COL_YELLOW, 1); text(MAP_X0 + MAP_PX + 2, 151, "YOU", COL_WHITE, 1);
    text(2, 151, "B:BACK", COL_WHITE, 1);
}

static void floor_draw(void)
{
    static const char *const dirs[] = {"LEFT", "UP", "RIGHT", "DOWN"};
    static const char *const feedback[] = {"", "NICE", "WRONG", "EARLY", "LATE"};
    GameHud *h = &g_hud;
    char buf[12];
    rect(0, 98, 240, 62, COL_BLACK);
    rect(0, 98, 240, 1, COL_YELLOW);
    if (h->floor_mode == 1) {
        head_center(101, h->dj, COL_YELLOW);
        text_center(123, "LEFT/RIGHT CHANGE MUSIC", COL_WHITE, 1);
        text_center(135, "TAP THE D-PAD IN THE GOLD ZONE", COL_YELLOW, 1);
        text_center(148, "A DANCE    B BACK", COL_WHITE, 1);
        return;
    }
    text(6, 103, "HITS", COL_WHITE, 1);
    fmt_int(buf, h->hits); text(36, 103, buf, COL_YELLOW, 1);
    text(49, 103, "/12", COL_WHITE, 1);
    text(170, 103, h->floor_mode == 3 ? "BEST" : "STREAK", COL_WHITE, 1);
    fmt_int(buf, h->streak); text(215, 103, buf, COL_YELLOW, 1);
    if (h->floor_mode == 3) {
        head_center(113, h->hits >= 9 ? "CROWD LOVES IT!" : "KEEP PRACTICING", COL_YELLOW);
        text_center(134, h->hits >= 9 ? "ENERGY BOOST  +25 HP" : "9 HITS FOR +25 HP", COL_WHITE, 1);
        text_center(148, "LEFT/RIGHT MUSIC   A RETRY   B BACK", COL_WHITE, 1);
        text_center(103, h->dj, COL_YELLOW, 1);
        return;
    }
    head_center(100, h->cue < 0 ? "READY" : dirs[h->cue], COL_YELLOW);
    rect(24, 126, 192, 2, COL_WHITE);
    rect(90, 123, 61, 8, COL_YELLOW);
    int x = 24 + h->timing * 3 / 4;
    rect(x-2, 120, 5, 14, COL_BLACK);
    rect(x-1, 121, 3, 12, COL_WHITE);
    text_center(138, h->cue < 0 ? "WATCH FOR THE DIRECTION" : h->verdict ? feedback[h->verdict] : h->timing > 168 ? "MISS" : "TAP ON GOLD",
                h->verdict > 1 ? COL_RED : COL_WHITE, 1);
    text(193, 149, "B BACK", COL_WHITE, 1);
}

static const char *const garage_names[CAR_NSETS] = {
    "AE86", "MUSCLE COUPE", "LONGNOSE COUPE", "FASTBACK", "HOT HATCH", "CITY CAR",
    "AERO HYPERCAR", "ENDURANCE GT", "FAMILY SEDAN", "COMMUTER WAGON", "TAXI", "OFF-ROADER",
    "EXPEDITION SUV", "PATROL SEDAN", "MID-ENGINE GT", "SPORT COMPACT", "CREW PICKUP",
    "PONY COUPE", "MINIVAN", "TWO-TONE GT", "WIDEBODY COUPE", "CLASSIC COUPE", "DELIVERY VAN",
    "TACTICAL VAN", "CLASSIC MUSCLE", "AMBULANCE", "SPORT HARDTOP", "TOURING COUPE",
    "MID-ENGINE SPORT", "CLASSIC WEDGE", "PANEL VAN", "TRACK SUPERCAR", "ROADSTER",
    "HYBRID HATCH", "REAR-ENGINE GT", "BOX AMBULANCE", "TOURING GT", "RETRO PATROL", "HIGHWAY PATROL",
#define VEHICLE(id, name, ...) [id / CAR_SET_FRAMES] = name,
#include "borough.inc"
#undef VEHICLE
};

/* The garage uses the fleet's full-resolution column data, including the
   mirrored views. Centre the whole sprite and leave room for the shadow. */
#define NIKO_FRONT 8
static void garage_car(int frame)
{
    int id = frame & 0x7fff;
    const SprFrame *f = &spr_frames[id];
    const u8 *pix;
    const u32 *cols = car_pixels(id, g_hud.tune, &pix, 511);
    for (int x = 0; x < f->w; x++) {
        u32 span = cols[x];
        int top = (span >> 16) & 255, end = span >> 24;
        int sx = (240-f->w)/2 + (frame & 0x8000 ? f->w-1-x : x);
        int y = 99-f->h+top, n = end-top;
        const u8 *p = pix + (span & 65535);
        if ((unsigned)sx >= 240) continue;
        if (y < 20) { p += 20-y; n -= 20-y; y = 20; }
        for (u8 *d = (u8 *)FBH + y*240 + sx; n > 0; n--, d += 240) {     /* ol_buf is EWRAM: bytes are fine */
            int c = *p++;
            if (c) *d = c == SPR_PAL_BASE + SPR_NCOL ? COL_BLACK : c;
        }
    }
    int origin = frame & 0x8000 ? f->w + f->ox : -f->ox;
    draw_body(FBH, frame, g_hud.tune, (240-f->w)/2 + origin, 99-f->h-f->oy, 0);
}
static void garage_draw(void)
{
    const GameHud *h = &g_hud;
    int bay = h->bay, set = (h->bays[bay] >> 10) - 1;
    int preview = set < 0 ? h->current_set : set;
    char label[] = "BAY 01 / 06";
    label[5] += bay;
    /* The room and the car are put together in ol_buf when the view, the car or its parts change (v2.38). */
    static int held_car; static unsigned held_tune;
    int car = preview < 0 ? -1 : h->preview;
    if (shop_key != GARAGE_KEY || car != held_car || h->tune != held_tune) {
        u16 *keep = FBH; FBH = ol_buf;
        rect(0, 0, 240, 160, COL_BLACK);
        /* Roller shutter, strip lights, steel posts and painted parking lines. */
        rect(0, 20, 240, 60, 72);
        for (int y = 24; y < 80; y += 5) rect(0, y, 240, 1, 73);
        rect(0, 80, 240, 26, 8);
        for (int i = 0; i < 2; i++) {
            int x = i ? 213 : 14;
            rect(x, 20, 13, 63, COL_BLACK);
            rect(x+2, 20, 9, 62, 9);
            for (int k = 0; k < 21; k++) if ((k & 7) < 4) rect(x+2, 59+k, 9, 1, COL_YELLOW);
            rect(i ? 139 : 43, 22, 58, 5, 77);
            rect(i ? 141 : 45, 23, 54, 2, COL_WHITE);
            for (int y = 0; y < 23; y++) rect(i ? 191+y : 45-y, 83+y, 4, 1, 89);
        }
        if (car >= 0) garage_car(car);
        FBH = keep; shop_key = GARAGE_KEY; held_car = car; held_tune = h->tune;
    }
    copy_screen(ol_buf, FBH);
    head(6, 1, h->tuning ? "CUSTOMS" : "GARAGE", COL_WHITE);
    text(166, 7, label, COL_YELLOW, 1);
    if (h->tuning) {
        rect(0, 106, 240, 54, COL_BLACK);
        rect(0, 106, 240, 1, COL_YELLOW);
        for (int i = 0; i < 6; i++) rect(7+13*i,111,11,2,i == h->category ? COL_YELLOW : 73);
        text(7,118,h->part,COL_WHITE,1);
        text(99,114,"<",COL_YELLOW,2);
        text(124,118,h->option,COL_YELLOW,1);
        text(221,114,">",COL_YELLOW,2);
        text_center(132,h->effect,COL_WHITE,1);
        text(7,147,h->bill,COL_YELLOW,1); text(150,147,"A BUY  B CANCEL",COL_YELLOW,1);
        return;
    }
    if (preview >= 0) {
        text(8, 110, garage_names[preview], COL_WHITE, 1);
        text(125, 110, "BODY", COL_WHITE, 1);
        rect(154, 111, 77, 5, 9);
        rect(154, 111, 77*h->condition/100, 5, h->condition < 35 ? COL_RED : COL_YELLOW);
    } else head_center(51, "EMPTY BAY", COL_WHITE);
    for (int i = 0; i < GARAGE_BAYS; i++) {
        int x = 6+38*i;
        rect(x, 122, 35, 11, i == bay ? COL_YELLOW : 9);
        char digit[2] = { '1'+i, 0 };
        text(x+4, 124, digit, COL_WHITE, 1);
        if (h->bays[i]) {
            int ink = i == bay ? COL_BLACK : COL_WHITE;
            rect(x+18, 125, 7, 2, ink); rect(x+15, 127, 13, 3, ink);
            rect(x+16, 130, 2, 1, ink); rect(x+25, 130, 2, 1, ink);
        }
    }
    const char *action = set < 0 ? (h->current_set < 0 ? "NO CAR" : "STORE") :
                         (h->current_set < 0 ? "DRIVE" : "SWAP");
    text(6, 138, "< > BAY   L/R VIEW", COL_WHITE, 1);
    if (!h->garage_locked) { text(138, 138, "A", COL_YELLOW, 1); text(150, 138, action, COL_WHITE, 1); }
    text(198, 138, "B BACK", COL_WHITE, 1);
    text_center(150, h->garage_locked ? "TO USE IT: ANY SAFEHOUSE OR WORKSHOP" : h->menu_note ? h->menu_note : preview >= 0 ? "SELECT CUSTOMIZE    SAVE GAME TO KEEP" : "USE SAVE GAME TO KEEP CHANGES", COL_YELLOW, 1);
}

/* The player in an outfit, facing us, feet at (x, y): his finest standing picture */
static void niko(int x, int y, int outfit)
{
    int id = PED_PLAYER + 37 * NIKO_FRONT;
    if (spr_frames[id].off & 0xffff) id = SPR_NFRAMES - 1 + (spr_frames[id].off & 0xffff);
    const SprFrame *f = &spr_frames[id];
    const u8 *pix;
    const u32 *cols = car_pixels(id, outfit << 8, &pix, 511);
    for (int i = 0; i < f->w; i++) {
        int top = cols[i] >> 16 & 255, n = (int)(cols[i] >> 24) - top;
        const u8 *p = pix + (cols[i] & 0xffff);
        u8 *d = (u8 *)FBH + (y - f->h + top) * 240 + x - f->w / 2 + i;                       /* ol_buf is EWRAM: bytes are fine */
        for (; n > 0; n--, d += 240) { int c = *p++; if (c) *d = c == SPR_PAL_BASE + SPR_NCOL ? COL_BLACK : c; }
    }
}

/* The pause panel leaves the edges of the live view uncovered. Its
   header uses the same stepped skyline and amber accents as the city. */
static void city_pause(void)
{
    static const u8 towers[] = { 4, 7, 5, 11, 8, 15, 10, 7, 12, 5, 8, 4 };
    const int slate = WPAL(MAT_ASPHALT, 0, 0);
    const int ink = WPAL(MAT_GLASS, 0, 0);
    rect(30, 10, 180, 140, COL_BLACK);
    rect(32, 12, 176, 24, slate);
    const int end = 59 + head_width(g_hud.menu_title);
    for (int i = 0; i < 12; i++) {
        int x = 148 + 5*i, h = towers[i];
        if (x < end) continue;
        rect(x, 35-h, 5, h, COL_BLACK);
        rect(x, 35-h, 1, h, ink);
        if (h >= 10) rect(x+2, 32-h, 1, 3, COL_BLACK);
    }
    rect(32, 35, 176, 1, COL_YELLOW);
    rect(42, 17, 3, 13, COL_YELLOW);
    rect(48, 17, 3, 13, COL_YELLOW);
    head(58, 15, g_hud.menu_title, COL_WHITE);
    for (int i = 0; i < g_hud.menu_n; i++) {
        int selected = i == g_hud.menu_sel;
        int y = 40 + 11*i;
        if (selected) {
            rect(32, y-2, 176, 11, ink);
            rect(32, y-2, 4, 11, COL_YELLOW);
            text(43, y, ">", COL_YELLOW, 1);
        }
        text(56, y, g_hud.menu_item[i], selected ? COL_YELLOW : COL_WHITE, 1);
    }
    rect(32, 129, 176, 1, ink);
    const char *note = g_hud.menu_note;
    if (note && text_width(note, 1) > 174) rect(16, 132, 208, 15, COL_BLACK);
    text_center(136, note ? note : "A SELECT     B BACK", note ? COL_YELLOW : COL_WHITE, 1);
}

/* On foot the GBA shows the picture 256 / 228 larger, hardware letters not: the row to draw on so that it is seen at row y. */
static int foot_row(int y)
{
#ifndef HOST
    if (!g_hud.in_car) return y * 228 >> 8;
#endif
    return y;
}
/* each dance is a loop of its own length; club_fr runs through 24 beats, where all of them start again */
static int dance_fr(int d) { int f = g_hud.club_fr; while (f >= club_n[d]) f -= club_n[d]; return f; }

void hud_draw(u16 *fb)
{
    FBH = fb;
    if (!g_hud.map) map_forget();                /* other screens draw over both pages */
    if (g_hud.garage_open ? shop_key != GARAGE_KEY : (!g_hud.shop || g_hud.club_booth || g_hud.mini)) shop_key = -1;   /* golf and the city reuse ol_buf */
    if (!g_hud.mini && !(g_hud.shop && g_hud.club_booth)) big_held = 0;
    g_face = -1;
#ifndef HOST
    g_ntxt = 0;
#endif
    char buf[32], *p;
    if (g_hud.garage_open) { garage_draw(); return; }
    if (g_hud.title) {                           /* title screen: pre-drawn artwork */
        static const Img *const lab[8][2] = { { &img_new, &img_new_s }, { &img_cont, &img_cont_s }, { &img_mini, &img_mini_s },
            { &img_bowl, &img_bowl_s }, { &img_pool, &img_pool_s }, { &img_golf, &img_golf_s }, { &img_back, &img_back_s }, { &img_club, &img_club_s } };
        if (g_hud.title == 3) { city_pause(); return; }      /* the three saved games */
        if (g_hud.title == 2) {                  /* the minigames list: a heading instead of the logo */
            shade_band(14, 150);
            blit_img(&img_mtitle, (240 - img_mtitle.w) / 2, 22);
            for (int i = 0; i < g_hud.menu_n; i++) {
                const Img *im = lab[g_hud.title_id[i]][i == g_hud.menu_sel];
                blit_img(im, (240 - im->w) / 2, 53 + i * 19);
            }
            return;
        }
        blit_img(&img_logo, (240 - img_logo.w) / 2, 2);         /* the owner's logo, "New York" included */
        const int step = 20;                     /* a letter and its tail */
        for (int i = 0; i < g_hud.menu_n; i++) {
            const Img *im = lab[g_hud.title_id[i]][i == g_hud.menu_sel];
            int y = img_logo.h + 3 + i * step;
            int left = (240 - im->w) / 2;
            if (i == g_hud.menu_sel) {
                /* Mirrored chevrons stay clear of the logo and labels. */
                int cy = y + 8;
                for (int j = -4; j <= 4; j++) {
                    int dx = (j < 0 ? -j : j) + 5;
                    rect(left-dx-2, cy+j, 4, 2, COL_BLACK);
                    rect(238-left+dx, cy+j, 4, 2, COL_BLACK);
                    rect(left-dx-1, cy+j, 2, 1, COL_YELLOW);
                    rect(239-left+dx, cy+j, 2, 1, COL_YELLOW);
                }
            }
            blit_img(im, left, y);   /* just under the logo */
        }
        if (g_hud.menu_n > 2) return;            /* three items fill the space of the hint */
        text_center(145, "PRESS A", COL_WHITE, 1);
        return;
    }
    if (g_hud.dlg_l1) {                          /* story dialogue: RPG-style box with the speaker's portrait */
        /* portraits are switched off until there is art the owner likes (SHOW_PORTRAITS) */
        int face = SHOW_PORTRAITS ? face_of(g_hud.dlg_who) : -1;
        if (g_hud.cutscene) { rect(0, 0, 240, 12, COL_BLACK); rect(0, 12, 240, 1, WPAL(MAT_ASPHALT, 0, 0)); }
        rect(0, 107, 240, 53, COL_BLACK);
        rect(0, 107, 240, 1, WPAL(MAT_GLASS, 0, 0));
        rect(0, 158, 240, 1, WPAL(MAT_ASPHALT, 0, 0));
        int tx = 8, width = 37;
        if (face >= 0) {
            /* 64x64 portrait in a white frame, standing a little above the box like an RPG */
            rect(3, 92, 66, 1, COL_WHITE); rect(3, 157, 66, 1, COL_WHITE);
            rect(3, 92, 1, 66, COL_WHITE); rect(68, 92, 1, 66, COL_WHITE);
#ifdef HOST
            blit_img(&img_faces[face], 4, 93);
#else
            g_face = face; g_face_x = 4; g_face_y = 93;                           /* drawn as a hardware sprite */
#endif
            tx = 74; width = 27;
        }
        if (g_hud.dlg_who && g_hud.dlg_who[0]) {     /* the speaker, with the pause menu's yellow accents */
            int w = text_width(g_hud.dlg_who, 1) + 12;
            rect(tx - 8, 108, 3, 11, COL_YELLOW);
            rect(tx - 8, 107, w, 1, COL_YELLOW);
            rect(tx - 5, 119, w - 3, 1, WPAL(MAT_ASPHALT, 0, 0));
            text(tx, 110, g_hud.dlg_who, COL_YELLOW, 1);
        }
        EWRAM_BSS static char lines[3][40];
        int n = wrap_lines(g_hud.dlg_l1, g_hud.dlg_l2, width, lines);
        int left = g_hud.dlg_show;               /* v2.26: the line types itself out */
        for (int i = 0; i < n && left > 0; i++) {
            int k = 0; while (lines[i][k]) k++;
            if (k > left) lines[i][left] = 0;
            left -= k;
            text(tx, 123 + i * 10, lines[i], COL_WHITE, 1);
        }
        static u8 bob;                           /* the "next page" arrow bobs */
        bob++;
        if (left > 0) text(228, 148 + ((bob >> 4) & 1), ">", COL_YELLOW, 1);
        return;
    }
    if (g_hud.mini) {                            /* bowling / pool, and its pause menu on top */
        mini_draw();
        if (g_hud.menu_n) {
            shade_band(46, 122);
            head_center(48, g_hud.menu_title, COL_YELLOW);
            draw_menu(72);
            if (g_hud.menu_note) text_center(110, g_hud.menu_note, COL_WHITE, 1);
        }
        return;
    }
    if (g_hud.shop) {                            /* shop interior: room, clerk, counter, then the menu */
        int t = g_hud.shop - 1, pose = g_hud.shop_pose;
        if (g_hud.club_booth) {                  /* the show camera, or the club's private booth: the dancer up close */
            static const char *const act[3] = { "ROSA  -  SALSA", "STELLA  -  THE TWIST", "JADE  -  MAMBO" };
            const int d = g_hud.club_dancer, f = dance_fr(d);
            blit_img(g_hud.club_booth == 2 ? &show_img : &booth_img, 0, 0);
            blit_img(near_img[d][f], near_pos[d][f][0], near_pos[d][f][1]);
            text_f(120 - text_width(act[d], 1) / 2, 4, act[d], COL_YELLOW, 1);
            if (g_hud.shop_line) text_f(120 - text_width(g_hud.shop_line, 1) / 2, 151, g_hud.shop_line, COL_WHITE, 1);
            return;
        }
        /* v2.23: the room, dancers, bouncer, clerk and counter are put together once in render.c's
           whole-screen buffer (free on the 2D screens) whenever the shop, pose or dance frame changes, then
           copied in one DMA each frame. The clerk and counter layers used to be pasted pixel by pixel every
           frame, which held the shops at 20 fps. */
        int key = t | pose << 4 | (t == 6 ? g_hud.club_fr : 0) << 8 | g_hud.shop_fit << 16;
        if (key != shop_key) {
            u16 *keep = FBH; FBH = ol_buf;
            blit_img(room_img[t], 0, 0);
            if (t == 6) {                        /* the club: three dancers on the stage and the bouncer */
                for (int d = 0; d < 3; d++) { const int f = dance_fr(d); blit_img(stage_img[d][f], stage_pos[d][f][0], stage_pos[d][f][1]); }
                blit_img(&bouncer_img, bouncer_pos[0], bouncer_pos[1]);
            }
            blit_img(clerk_img[t][pose], clerk_pos[t][pose][0], clerk_pos[t][pose][1]);
            blit_img(front_img[t], 0, front_y[t]);
            if (g_hud.shop_fit) niko(t == 8 ? 104 : 72, 97, g_hud.shop_fit - 1);
            FBH = keep; shop_key = key;
        }
        copy_screen(ol_buf, FBH);
        if (t == 6 && g_hud.floor_mode) { floor_draw(); return; }
        /* five lines fit: a longer menu scrolls with the choice */
        const int first = g_hud.menu_n <= 5 || g_hud.menu_sel < 3 ? 0 : g_hud.menu_sel - 3 > g_hud.menu_n - 5 ? g_hud.menu_n - 5 : g_hud.menu_sel - 3;
        {   /* the counter menu: a solid panel with the pause menu's accents */
            const int ink = WPAL(MAT_GLASS, 0, 0);
            rect(0, 98, 240, 62, COL_BLACK);
            rect(0, 98, 240, 1, ink);
            rect(0, 98, text_width(g_hud.shop_name, 1) + 12, 1, COL_YELLOW);
            rect(0, 99, 3, 10, COL_YELLOW);
            rect(0, 150, 240, 1, WPAL(MAT_ASPHALT, 0, 0));
            if (g_hud.menu_n) rect(4, 110 + (g_hud.menu_sel - first) * 8, 232, 8, ink);
        }
        text_f(6, 101, g_hud.shop_name, COL_YELLOW, 1);
        buf[0] = '$'; fmt_int(buf + 1, g_hud.money);
        text_f(234 - text_width(buf, 1), 101, buf, COL_WHITE, 1);
        if (g_hud.menu_n) {
            for (int i = first; i < g_hud.menu_n && i < first + 5; i++) {
                int sel = i == g_hud.menu_sel, y = 111 + (i - first) * 8;
                if (sel) text_f(8, y, ">", COL_YELLOW, 1);
                text_f(16, y, g_hud.menu_item[i], sel ? COL_YELLOW : COL_WHITE, 1);
            }
            for (int j = 0; j < 3; j++) {        /* more above, more below */
                if (first > 0) rect(228 - j, 112 + j, 1 + 2 * j, 1, COL_YELLOW);
                if (first + 5 < g_hud.menu_n) rect(226 + j, 145 + j, 5 - 2 * j, 1, COL_YELLOW);
            }
        } else {                                 /* hold-up: the take so far */
            buf[0] = '$'; fmt_int(buf + 1, g_hud.shop_cash);
            head_center(117, buf, COL_YELLOW);
        }
        if (g_hud.shop_line) text_f(120 - text_width(g_hud.shop_line, 1) / 2, 152, g_hud.shop_line, COL_WHITE, 1);
        if (g_hud.shop_note) { rect(0, 2, 240, 11, COL_BLACK); text_f(120 - text_width(g_hud.shop_note, 1) / 2, 4, g_hud.shop_note, COL_WHITE, 1); }
        if (g_hud.shop_big) { rect(40, 40, 160, 30, COL_BLACK); head_center(47, g_hud.shop_big, COL_YELLOW); }
        return;
    }
    if (g_hud.credits) {                         /* the credits roll over the city */
        int y = 161 - g_hud.credits;
        for (int i = 0; i < g_hud.credit_n && y < 156; i++, y += 11) {
            const char *l = g_hud.credit_l[i];
            if (y >= 2 && *l) text_center(y, l + (*l == '*'), *l == '*' ? COL_YELLOW : COL_WHITE, 1);
        }
        return;
    }
    if (g_hud.map) { map_draw(); return; }
    if (g_hud.stats_n) {                         /* pause menu > STATS */
        rect(12, 0, 216, 160, COL_BLACK);
        rect(14, 18, 212, 1, COL_YELLOW);
        for (int i = 0; i < g_hud.stats_n; i++) {
            int y = 23 + i*9;
            if (!(i & 1)) rect(14, y-1, 212, 9, WPAL(MAT_ASPHALT, 0, 0));
            text(20, y, g_hud.stats_line[i], COL_WHITE, 1);
        }
        head_center(1, g_hud.stats_title, COL_YELLOW);              /* last: its tail hangs over the line */
        return;
    }
    if (g_hud.menu_n) {                          /* pause menu */
        city_pause();
        return;
    }
#ifndef HOST
    if (g_hud.cross) for (int i = 0; i < 4; i++) {   /* the crosshair: a + with an open middle, its strokes cross_gap from there */
        static const s8 at[4][4] = { { -3, 0, -5, -1 }, { -3, 0, -2, 1 }, { -5, -1, -3, 0 }, { -2, 1, -3, 0 } };
        TxtObj *o = &g_txt[g_ntxt++]; const s8 *k = at[i];
        o->a01 = (u32)((g_hud.cross_y + k[2] + k[3] * g_hud.cross_gap) & 255) | (u32)((g_hud.cross_x + k[0] + k[1] * g_hud.cross_gap) & 511) << 16;
        o->a2 = (u32)(512 + 157 + (i >> 1)) | (g_hud.cross == 1 ? 2u << 12 : 4u << 12);
    }
#endif
    if (g_hud.radio_t > 0 && g_hud.radio_name) {   /* radio station: centred, but clear of the clock and the weapon icon */
        int w = text_width(g_hud.radio_name, 1), x = 120 - w / 2;
        int lim = (g_hud.weapon >= 0 && g_hud.car_hp < 0) ? 237 - 7 * 5 - 4 - 32 - 4 : 196;
        if (x + w > lim) x = lim - w;
        if (x < 2) x = 2;
        text(x, 4, g_hud.radio_name, COL_YELLOW, 1);
    }
    /* GTA-style cluster, flush with the right edge: clock, money, health (and the car), stars stacked in
       one column the width of the money; the weapon icon and ammo sit to its left while on foot */
    {
        const int XR = 237, W = 63, XL = XR - W;         /* the column: right edge and the money's width */
        int m = g_hud.clock_min;
        buf[0] = (char)('0' + m / 600); buf[1] = (char)('0' + m / 60 % 10); buf[2] = ':'; buf[3] = (char)('0' + m % 60 / 10); buf[4] = (char)('0' + m % 10); buf[5] = 0;
        big_num(XR, 1, buf, 0);
        int v = g_hud.money < 0 ? 0 : g_hud.money; if (v > 99999999) v = 99999999;
        buf[0] = '$'; fmt_int(buf + 1, v);
        big_num(XR, 16, buf, 1);
        int y = 33;
        spr(XL - 9, y - 1, HA_HEART, 0);                 /* health bar, as wide as the money */
#ifdef HOST
        rect(XL, y, W, 5, COL_BLACK);
        rect(XL + 1, y + 1, g_hud.hp * (W - 2) / 100, 3, g_hud.hurt_t > 0 ? COL_WHITE : COL_RED);
        y += 7;
        if (g_hud.car_hp >= 0) {                         /* the car's condition while driving */
            int ch = g_hud.car_hp < 0 ? 0 : g_hud.car_hp;
            /* Tiny rear-view silhouette beside the condition bar. */
            rect(XL - 10, y, 9, 4, COL_BLACK);
            rect(XL - 9, y + 1, 7, 2, COL_WHITE);
            rect(XL - 8, y - 1, 5, 2, COL_WHITE);
            rect(XL - 7, y, 3, 1, COL_BLACK);
            rect(XL, y, W, 4, COL_BLACK);
            rect(XL + 1, y + 1, ch * (W - 2) / 100, 2, ch < 12 ? COL_RED : ch < 35 ? COL_YELLOW : COL_WHITE);
            y += 6;
        }
#else
        y += g_hud.car_hp >= 0 ? 13 : 7;
#endif
        if (g_hud.wanted > 0)                            /* stars spread across the column, right-aligned */
            for (int i = 0; i < 5; i++) spr(XR - 8 - (4 - i) * 11, y + 1, i < g_hud.wanted ? HA_STAR_ON : HA_STAR_OFF, 0);
        if (g_hud.weapon >= 0 && g_hud.car_hp < 0) {    /* on foot: the weapon, left of the clock; its ammo left of the money */
            int ix = XR - 7 * 5 - 4 - 32;                /* just left of the clock */
#ifdef HOST
            spr(ix, 1, HA_ICON + g_hud.weapon * 8, 2);
#else
            spr(ix, 1, HA_ICON, 2); g_icon = g_hud.weapon;   /* one icon is in VRAM at a time (gba_main.c text_objs) */
#endif
            if (g_hud.weapon > 0) { fmt_int(buf, g_hud.ammo); text(XL - 3 - text_width(buf, 1), 20, buf, COL_WHITE, 1); }   /* left of the money */
        }
    }
    if (g_hud.in_car && g_hud.car_hp >= 0) { text(65, 150, "NOS", COL_WHITE, 1); text(216, 150, "MPH", COL_WHITE, 1); }   /* label for the nitro bar (OBJs from x 88) */
    /* race progress / countdown */
    if (g_hud.countdown > 0) { static const Img *const n[3] = { &img_c1, &img_c2, &img_c3 }; const Img *im = n[(g_hud.countdown - 1) % 3]; blit_img(im, 120 - im->w / 2, foot_row(48)); }
    if (g_hud.race_total) {
        p = buf; const char *w = "CHECKPOINT "; while (*w) *p++ = *w++;
        p = fmt_int(p, g_hud.race_cp + 1 > g_hud.race_total ? g_hud.race_total : g_hud.race_cp + 1); *p++ = '/'; fmt_int(p, g_hud.race_total);
        text_center(84, buf, COL_WHITE, 1);
    }
    /* mission clock and chase pressure */
    if (g_hud.timer_s >= 0) {
        p = buf; const char *w = "TIME "; while (*w) *p++ = *w++;
        p = fmt_int(p, g_hud.timer_s / 60); *p++ = ':'; *p++ = (char)('0' + (g_hud.timer_s % 60) / 10); *p++ = (char)('0' + g_hud.timer_s % 10); *p = 0;
        text_center(4, buf, g_hud.timer_s <= 10 ? COL_RED : COL_WHITE, 1);
    }
    if (g_hud.pressure >= 0) {
        rect(90, 14, 62, 5, COL_BLACK);
        rect(91, 15, g_hud.pressure * 60 / 100, 3, COL_YELLOW);
        text_center(21, "PRESSURE", COL_WHITE, 1);
    }
    /* messages */
    if (g_hud.msg_t > 0) {
        if (g_hud.msg1) text_center(42 + g_hud.msg_low, g_hud.msg1, COL_WHITE, 1);       /* up in the sky, off the road */
        if (g_hud.msg2) text_center(51 + g_hud.msg_low, g_hud.msg2, COL_WHITE, 1);
    }
    if (g_hud.big_t > 0 && g_hud.big_img) {         /* pre-drawn banner (WASTED, BUSTED, MISSION PASSED) */
        static const Img *const ban[4] = { &img_wasted, &img_busted, &img_passed, &img_failed };
        const Img *im = ban[(g_hud.big_img - 1) & 3];
        blit_img(im, (240 - im->w) / 2, foot_row(56));
        if (g_hud.big_img >= 3 && g_hud.big) text_center(56 + im->h + 3 + (g_hud.in_car ? 0 : im->h >> 3), g_hud.big, COL_WHITE, 1);   /* the job and its pay, or why it failed */
    } else if (g_hud.big_t > 0 && g_hud.big) {
        const char *t = g_hud.big; char a[16]; int k = 0;           /* "ACT ONE: THE DREAM": two lines */
        while (t[k] && t[k] != ':' && k < 15) { a[k] = t[k]; k++; }
        if (t[k] == ':') { a[k] = 0; text_center(64, a, COL_WHITE, 1); t += k + 2; }
        head_center(foot_row(74 - (t == g_hud.big) * 12), t, g_hud.big_color ? COL_YELLOW : COL_RED);
    }
}

/* ------------------------------------------------------------- radar */
/* palette bank 1: 1 block, 2 road, 3 water, 4 rim, 5 player, 6 job, 7 goal, 8 target, 9 police, 10 sidewalk */
/* Up to seven pixels in OBJ tile order, one nibble per pixel. */
static inline void radar_strip(u32 *t, int x, int y, u32 mask, u32 bits)
{
    int shift = (x & 7)*4;
    u32 *word = t + (y >> 3)*64 + (x >> 3)*8 + (y & 7);
    *word = (*word & ~(mask << shift)) | (bits << shift);
    if (shift >= 8) {
        int right = 32-shift;
        word[8] = (word[8] & ~(mask >> right)) | (bits >> right);
    }
}

    /* disc spans per row: outer half-width and inner (non-rim) half-width; 8 pixels packed per word write */
    /* Dark outer bezel and bright inner keyline, radii in screen pixels. */
    static const u8 span_o[30] = { 29,29,29,29,29,29,28,28,28,28,27,27,26,26,25,25,24,24,23,22,21,20,19,18,17,15,13,11,9,5 };
    static const s8 span_r[30] = { 28,28,28,28,28,28,27,27,27,26,26,26,25,25,24,24,23,22,22,21,20,19,18,16,15,13,11,8,5,-1 };
    static const s8 span_i[30] = { 27,27,27,27,27,26,26,26,26,25,25,25,24,24,23,22,22,21,20,19,18,17,16,14,13,11,8,4,-1,-1 };

/* Each row starts with the bezel in tile order. The map fills the
   zero nibbles inside it. The outer words also clear stale icons. */
EWRAM_BSS static u32 radar_rim[30][8];
void radar_init(void)
{
    for (int y = 0; y < 30; y++)
        for (int x = -span_o[y]; x <= span_o[y]; x++) {
            int d = x < 0 ? -x : x;
            if (d > span_i[y])
                radar_rim[y][(32+x)>>3] |= (d > span_r[y] ? 1u : 4u) << (((32+x)&7)*4);
        }
}

#ifdef HOST
#define IWRAM_ARM
#else
#define IWRAM_ARM __attribute__((section(".iwram"), target("arm"), noinline))
#endif
/* pickups, shops and blips on the finished disc: runs once every 4 frames, so it lives in ROM */
static __attribute__((noinline)) void radar_icons(u32 *t, int c, int s, int px0, int py0)
{
    const int R = 28, SCALE = M(2.5);
    /* pickups: a pistol (cyan, white outline) for guns, a first-aid box (red cross on white) for
       health; only inside the disc, never clamped to the rim */
    {
        /* 7x5 icons: '#' body, 'o' outline/background */
        /* Multiply each plane by its palette index to colour a row. */
        typedef struct { u32 bg, fg; } IconRow;
        static const IconRow gun[] = {
            {0x1111111, 0x0000000}, /* ooooooo */
            {0x1000001, 0x0111110}, /* o#####o */
            {0x0000001, 0x1111110}, /* o###### */
            {0x0010111, 0x1101000}, /* ooo#o## */
            {0x0011100, 0x1100000}, /*   ooo## */
        };
        static const IconRow aid[] = {
            {0x0111110, 0x0000000}, /*  ooooo  */
            {0x0110110, 0x0001000}, /*  oo#oo  */
            {0x0100010, 0x0011100}, /*  o###o  */
            {0x0110110, 0x0001000}, /*  oo#oo  */
            {0x0111110, 0x0000000}, /*  ooooo  */
        };
        static const IconRow store[] = {
            {0x1111111, 0x0000000}, /* ooooooo */
            {0x1010101, 0x0101010}, /* o#o#o#o */
            {0x1111111, 0x0000000}, /* ooooooo */
            {0x1011101, 0x0100010}, /* o#ooo#o */
            {0x1011101, 0x0100010}, /* o#ooo#o */
        };
        static const IconRow mail[5] = { {0x1111111, 0}, {0x1011101, 0x0100010}, {0x1101011, 0x0010100}, {0x1110111, 0x0001000}, {0x1111111, 0} };
        static const IconRow own[3][5] = {       /* a house, a spanner, a shirt */
            { {0x0001000, 0}, {0x0011100, 0}, {0x0111110, 0}, {0x0110110, 0x0001000}, {0x0110110, 0x0001000} },
            { {0x0100010, 0}, {0x0110110, 0}, {0x0011100, 0}, {0x0001000, 0}, {0x0001000, 0} },
            { {0x1110111, 0}, {0x1111111, 0}, {0x0111110, 0}, {0x0111110, 0}, {0x0111110, 0} } };
        for (int i = 0; i < g_hud.npk; i++) {
            int dx = g_hud.pk_x[i] - px0, dy = g_hud.pk_y[i] - py0;
            int f = (dx * c + dy * s) >> 14, rr = (dx * s - dy * c) >> 14;
            int x = rr / SCALE, y = -f / SCALE;
            if (x * x + y * y > (R - 5) * (R - 5)) continue;
            int health = g_hud.pk_t[i] == 2, letter = g_hud.pk_t[i] == 6, shop = g_hud.pk_t[i] >= 10;
            /* shops: a storefront with an awning, coloured by type (gun red, store green, pawn yellow, cars white) */
            static const u8 shop_col[11] = { 14, 7, 6, 5, 8, 9, 15, 4, 4, 8, 9 };   /* = the pause map colours */
            const int type = (g_hud.pk_t[i] - 10) & 31;
            const IconRow *ic = !shop ? letter ? mail : health ? aid : gun : type >= 8 ? own[type - 8] : store;
            u32 bg = shop ? type == 8 && g_hud.pk_t[i] >= 42 ? 7 : shop_col[type] : letter ? 5 : 4;   /* your own homes are green */
            u32 fg = shop ? 1 : health || letter ? 14 : g_hud.pk_t[i] == 5 ? 8 : 13;
            for (int j = 0; j < 5; j++) {
                u32 mask = (ic[j].bg | ic[j].fg) * 15;
                radar_strip(t, 29+x, 30+y+j, mask, ic[j].bg*bg | ic[j].fg*fg);
            }
        }
    }
    /* blips (clamped to the rim) */
    for (int i = 0; i < g_hud.nblips; i++) {
        int dx = g_hud.bx[i] - px0, dy = g_hud.by[i] - py0;
        int f = (dx * c + dy * s) >> 14, rr = (dx * s - dy * c) >> 14;
        int x = rr / SCALE, y = -f / SCALE;
        int d2 = x * x + y * y, lim = R - 3;
        if (d2 > lim * lim) { int d = isqrt((u32)d2); x = x * lim / d; y = y * lim / d; }
        int col = g_hud.bc[i] == 5 ? 7 : 5 + g_hud.bc[i];          /* 5: a side job, green */
        for (int j = -1; j <= 1; j++) radar_strip(t, 31+x, 32+y+j, 0xfff, 0x111u*col);
    }
    /* Outlined player chevron stays legible over roads and blips. */
    /* Fixed x=28 crosses from tile 3 to tile 4. */
    static const struct { u32 ml, left, mr, right; } arrow[] = {
        {0x00000000, 0x00000000, 0x0000f, 0x00001}, /*     #     */
        {0xf0000000, 0x10000000, 0x000ff, 0x00014}, /*    #w#    */
        {0xf0000000, 0x10000000, 0x000ff, 0x00014}, /*    #w#    */
        {0xff000000, 0x41000000, 0x00fff, 0x0014d}, /*   #wcw#   */
        {0xff000000, 0x41000000, 0x00fff, 0x0014d}, /*   #wcw#   */
        {0xfff00000, 0xd4100000, 0x0ffff, 0x014dd}, /*  #wcccw#  */
        {0xfff00000, 0xd4100000, 0x0ffff, 0x014d1}, /*  #wc#cw#  */
        {0xffff0000, 0x11410000, 0xffff0, 0x14110}, /* #w## ##w# */
        {0x00ff0000, 0x00110000, 0xff000, 0x11000}, /* ##     ## */
    };
    for (int j = 0; j < 9; j++) {
        int y = 28+j;
        u32 *w = t + (y >> 3)*64 + 3*8 + (y & 7);
        w[0] = (w[0] & ~arrow[j].ml) | arrow[j].left;
        w[8] = (w[8] & ~arrow[j].mr) | arrow[j].right;
    }
}

/* Compass letters, including their outline. Each seven-pixel scanline
   touches at most two OBJ tile words. Zero mask nibbles preserve the map. */
static const struct { u32 mask, pixels; } compass[4][7] = {
    { /* N */
        {0xfff0fff,0x1110111},
        {0xfffffff,0x1e111e1},
        {0xfffffff,0x1e11ee1},
        {0xfffffff,0x1e1e1e1},
        {0xfffffff,0x1ee11e1},
        {0xfffffff,0x1e111e1},
        {0xfff0fff,0x1110111}
    },
    { /* E */
        {0x0ffffff,0x0111111},
        {0x0ffffff,0x0144441},
        {0x0ffffff,0x0111141},
        {0x00fffff,0x0014441},
        {0x0ffffff,0x0111141},
        {0x0ffffff,0x0144441},
        {0x0ffffff,0x0111111}
    },
    { /* S */
        {0x0fffff0,0x0111110},
        {0x0ffffff,0x0144411},
        {0x0ffffff,0x0111141},
        {0x0ffffff,0x0114411},
        {0x0ffffff,0x0141111},
        {0x0ffffff,0x0114441},
        {0x00fffff,0x0011111}
    },
    { /* W */
        {0xfff0fff,0x1110111},
        {0xfff0fff,0x1410141},
        {0xfffffff,0x1411141},
        {0xfffffff,0x1414141},
        {0xfffffff,0x1441441},
        {0xfffffff,0x1411141},
        {0xfff0fff,0x1110111}
    }
};
static __attribute__((noinline)) void radar_compass(u32 *t, int c, int s)
{
    const int RL = 23;
    for (int k = 0; k < 4; k++) {
        /* world direction k as radar x, y. North is +y: the 3D view and this radar put the right of
           heading (c, s) at (s, -c), so with east = +x to the right of the map, north = +y is up.
           A world offset (dx, dy) lands at radar (dx*s - dy*c, -(dx*c + dy*s)) */
        int ux = k == 0 ? -c : k == 1 ? s : k == 2 ? c : -s;
        int uy = k == 0 ? -s : k == 1 ? -c : k == 2 ? s : c;
        int x0 = 32 + ((ux * RL) >> 14), y0 = 32 + ((uy * RL) >> 14);
        for (int q = 0; q < 7; q++)
            radar_strip(t, x0-3, y0-3+q, compass[k][q].mask, compass[k][q].pixels);
    }
}

/* Built an eighth of the disc per frame (part 0..7; quarters before v2.16) from values latched at part 0, so the cost is
   spread evenly instead of landing on one frame; the finished picture is shown after part 3. */
#ifdef NEWMAP
_Static_assert(NM_RADAR_W == 1536 && NM_LEN_RADAR_INDEX == 192*192*2, "radar tiles");
#ifndef HOST
void radar_px_row(u32 *row, int radius, u32 u, u32 v, int sxx, int sxy, const u8 *window);   /* u, v: texels << 25 */
/* v2.37: the map tiles round you, unpacked: 128 x 128 texels that wrap round, so a move only brings in the
   tiles along one edge. The disc needs 36 texels each way. Off the map is sea. */
EWRAM_BSS static u32 radar_win[128][16];
EWRAM_BSS static u16 radar_tag[16][16];                       /* which tile a place holds, 0 = none yet */
static __attribute__((noinline, section(".romcode"))) void radar_window(int mx, int my)
{
    static int at = -1;
    int x0 = (mx - 36) >> 3, y0 = (my - 36) >> 3, key = ((y0 + 32) << 10) | (x0 + 32);
    if (key == at) return;
    at = key;
    for (int y = y0; y <= y0 + 10; y++) for (int x = x0; x <= x0 + 10; x++) {
        u16 *tag = &radar_tag[y & 15][x & 15];
        int id = ((y + 16) << 8) | (x + 16);
        if (*tag == id) continue;
        *tag = (u16)id;
        const u16 *s = (unsigned)x < NM_RADAR_T && (unsigned)y < NM_RADAR_T ? nm_radar_tiles + nm_radar_index[y * NM_RADAR_T + x] * 4 : 0;
        u32 *d = &radar_win[(y & 15) * 8][(x & 15)];
        for (int k = 0; k < 8; k++, d += 16) *d = s ? nm_radar_rows[s[k >> 1] * 2 + (k & 1)] : 0x33333333u;
    }
}
#endif
#endif
FAST_CODE(0) __attribute__((minsize)) void radar_build(u32 *t, int part)
{
    static int c, s, ox, oy, px0, py0;
    const int SCALE = M(2.5);                      /* 2.5 m per radar pixel (disc radius 28) */
    if (part == 0) {
        /* Every word on rows 3..61 is replaced, including transparent
           margins. Clear just the five unused tile rows. */
        for (int x = 0; x < 64; x+=8) {
            t[x] = t[x+1] = t[x+2] = 0;
            t[448+x+6] = t[448+x+7] = 0;
        }
        c = icos(g_hud.pang); s = isin(g_hud.pang);
        px0 = g_hud.px; py0 = g_hud.py;
        /* minimap texel coordinates in 16.16, stepped incrementally */
        ox = (px0 - MM_ORIGIN) << 11; oy = (py0 - MM_ORIGIN) << 11;   /* units/32 << 16 */
#if defined(NEWMAP) && !defined(HOST)
        radar_window(px0 >> 5, py0 >> 5);
#endif
    }
    const int sxx = (SCALE * s) >> 3, sxy = -(SCALE * c) >> 3;     /* per +x radar px (>>14, <<11) */
    const int syx = -(SCALE * c) >> 3, syy = -(SCALE * s) >> 3;    /* per +y radar px */
    static const s8 ystart[9] = { -29, -22, -14, -7, 0, 7, 14, 22, 30 };   /* eighths (v2.16) */
    for (int y = ystart[part]; y < ystart[part + 1]; y++) {
        int ay = y < 0 ? -y : y;
        int xi = span_i[ay], py = 32 + y;
        u32 *trow = t + (py >> 3) * 64 + (py & 7);
        for (int w = 0; w < 8; w++) trow[w*8] = radar_rim[ay][w];
        if (xi < 0) continue;
        u32 u = ox + y * syx - xi * sxx, v = oy + y * syy - xi * sxy;
#if defined(NEWMAP) && !defined(HOST)
        radar_px_row(trow, xi, u << 9, v << 9, sxx << 9, sxy << 9, (const u8 *)radar_win);
#else
        for (int x = 32-xi; x <= 32+xi; x++, u += sxx, v += sxy) {
            unsigned mx = u >> 16, my = v >> 16;
            u32 color = 3;
#ifdef NEWMAP
            if (mx < MM_W && my < MM_W) color = nm_radar(mx,my);
#else
            if (mx < MM_W && my < MM_W) color = MM_PX(mx,my);
#endif
            trow[(x>>3)*8] |= color << ((x&7)*4);
        }
#endif
    }
    if (part != 7) return;
    radar_compass(t, c, s);
    radar_icons(t, c, s, px0, py0);
}
