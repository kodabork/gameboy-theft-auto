/* New York - GBA hardware layer: video setup, input, timing, HUD sprites. */
#include "engine.h"
#include "game.h"
#include "hudart.h"
#include "sound.h"
#include "portraits.h"
#include "minigames.h"
extern int g_face, g_face_x, g_face_y;
extern void irq_handler(void);

#define REG16(a) (*(volatile u16 *)(a))
#define REG_DISPCNT  REG16(0x04000000)
#define REG_VCOUNT   REG16(0x04000006)
#define REG_BG2PA    REG16(0x04000020)
#define REG_BG2PD    REG16(0x04000026)
#define REG_TM2D     REG16(0x04000108)
#define REG_TM2CNT   REG16(0x0400010A)
#define REG_KEYINPUT REG16(0x04000130)
#define REG_WAITCNT  REG16(0x04000204)
#define PAL_BG   ((volatile u16 *)0x05000000)
#define PAL_OBJ  ((volatile u16 *)0x05000200)
#define OBJ_TILES ((volatile u32 *)0x06014000)
#define OAM      ((volatile u16 *)0x07000000)
#define PAGE0    ((u16 *)0x06000000)
#define PAGE1    ((u16 *)0x0600A000)

EWRAM_BSS Sprite sprs[MAX_SPRITES];                 /* scene.s, sprites.s */
/* Four tiles per iteration, leaving both HBlank DMA channels available. */
static __attribute__((noinline)) void copy_radar(const u32 *src)
{
    volatile u32 *dst = OBJ_TILES + 16*8;
    for (int i = 0; i < 512; i += 32) {
        __asm__ volatile(
            ".rept 8\n"
            "ldmia %0!, {r2-r5}\n"
            "stmia %1!, {r2-r5}\n"
            ".endr\n"
            : "+l"(src), "+l"(dst) : : "r2","r3","r4","r5","memory");
    }
}

volatile u8 flip_req;
/* Frame pacing (v2.14, owner: "super choppy even though we hit 30fps"): frames used to show after 1, 2 or
   3 VBlanks (60/30/20 fps mixed). The VBlank IRQ now shows a queued frame only when at least flip_min
   VBlanks have passed since the last one (2 in 3D play, 1 on the 2D screens). */
volatile u32 vbl_n, flip_vbl;
volatile u8 flip_min = 2, flip_now;
int vbl_decide(void)
{
    vbl_n++;
    if (flip_req && vbl_n - flip_vbl >= flip_min) { flip_vbl = vbl_n; return 1; }
    return 0;
}
/* v2.14 pacing, part 2: each frame picks how many VBlanks it will be shown after the last one (n) before
   its game step runs, and the game moves by exactly n VBlanks of time. Before, the step was the time since
   the last loop, which lagged the screen by a frame, so a 30-30-20 rhythm moved the world unevenly.
   n is predicted from the last two frames' measured work (in scanlines, from vbl_n and VCOUNT). */
static u32 now_lines(void)
{
    u32 v, l;
    do { v = vbl_n; l = REG_VCOUNT; } while (v != vbl_n);
    return v * 228 + (l >= 160 ? l - 160 : l + 68);
}
volatile u32 pace_work;
#ifdef PACE_LOG                 /* tests: what the planner thought of each frame, and when it was ready */
volatile s32 pace_dbg[16];
#define PLOG(i, v) (pace_dbg[i] = (s32)(v))
#else
#define PLOG(i, v) ((void)0)
#endif
extern u32 one_off; int car_step(void); extern int car_room;      /* render.c */
#ifndef ROOM_LEFT
#define ROOM_LEFT 6      /* scanlines */
#endif
#ifndef UNPACK_LINES
#define UNPACK_LINES(px) ((u32)(px) * 5 >> 8)   /* scanlines: 18-20 cycles a pixel and what comes with each piece (v3.17) */
#endif
/* Head start (v2.31). The back page is on screen until the queued frame flips, so drawing used to wait for
   the flip. In the last refresh before it, the rows the beam has passed are never shown again, though:
   draw_buildings starts then and waits, wall by wall, until the beam is below the wall's lowest row. The
   picture is the same (gbaprof CHECK_BEAM=1 rejects any write to a row still to be shown). It banks about
   50 scanlines more of the time a light frame leaves over, so fewer heavy ones need a third VBlank. */
#ifndef HEAD_START
#define HEAD_START 1
#endif
#define ROM_CODE __attribute__((noinline, section(".romcode")))
u8 fb_early;
EWRAM_BSS static int fb_city;                 /* the radar is in use (3D view) */
EWRAM_BSS static u32 fb_idle;                 /* scanlines spent waiting this frame */
/* The radar is built in eighths (part 0..7 on frame 0..7) and shown on the eighth frame. Waiting time goes into
   the next eighths up to part 6 (part 7 reads that frame's icon lists): the same picture on the same frame. */
EWRAM_BSS static u32 radar_buf[64 * 8];
EWRAM_BSS static int rad_next;                /* first part of this round still to build */
EWRAM_BSS static u32 rad_ln[2];               /* scanlines a part took: parts 0..6, part 7 */
static int idle_work(void)
{
    if (!fb_city) return 0;                   /* the 2D screens have time enough */
    if (vbl_n - flip_vbl + 1 >= flip_min) { int v = REG_VCOUNT; if (v < 160 && v > 148) return 0; }   /* the flip is near */
    if (g_snd.saying && voice_ahead()) return 1;
    if (music_low()) return music_ahead();
    if (rad_next >= 7) return car_unpack(400) || dent_work(400) || loose_work() || hull_work(400) || fine_ahead() || music_ahead();     /* a close car's next view, a walker's next step */
    radar_build(radar_buf, rad_next++);
    return 1;
}
ROM_CODE void fb_flip_wait(void)
{
    u32 t = now_lines();
    while (flip_req) idle_work();
    fb_early = 0;
    fb_idle += now_lines() - t;
}
ROM_CODE void fb_row_wait(int row)
{
    u32 t = 0;
    for (;;) {
        if (!flip_req) { fb_early = 0; break; }
        if (vbl_n - flip_vbl + 1 >= flip_min) {   /* the next VBlank flips for certain */
            int v = REG_VCOUNT;
            if (v < 160 && v > row + 3) break;
        }
        if (!t) t = now_lines();
        idle_work();
    }
    if (t) fb_idle += now_lines() - t;
}
#ifndef PACE_LATE
#define PACE_LATE 60     /* scanlines a frame may be planned past the start of its VBlank: main still flips it while nothing is drawn, up to line 224 (v3.8) */
#endif
#ifndef PACE_WIN
#define PACE_WIN 20      /* frames looked back over */
#endif
#ifndef CROWD_ROOM
#define CROWD_ROOM 0
#endif
#ifndef NEAR_ROOM
#define NEAR_ROOM 20     /* scanlines to go to the flip for render_near_ahead */
#endif
#ifndef PROPS_ROOM
#define PROPS_ROOM 8     /* and for scene_near_ahead */
#endif
#ifndef PACE_R
#define PACE_R r_ln[0]   /* scanlines the drawing will take: as the last frame (v2.36: was the larger of the last two) */
#endif
#ifndef PACE_E
#define PACE_E (e_ln[0] < e_ln[1] ? e_ln[0] : e_ln[1])
#endif
#ifndef PACE_MARGIN
#define PACE_MARGIN -4   /* the prediction runs a little high: plan 30 fps when it misses by this little (v2.36) */
#endif
#ifndef PACE_LOCK
#define PACE_LOCK 8      /* this many 20 fps frames among them: switch to the 2-3 rhythm (v2.17: 6; v3.8: 8) */
#endif
#ifndef PACE_CALM
#define PACE_CALM 8     /* frames that fit 30 fps with room to spare before going back (v3.3: 20; v3.8: 8) */
#endif
#ifndef PACE_EASY
#define PACE_EASY 140    /* scanlines of room that count as an easy frame (five calm ones) (v3.3: 90) */
#endif
#ifndef PACE_ROOM
#define PACE_ROOM 12     /* scanlines of room */
#endif
static u32 slow_hist; static int lock3, calm, alt;   /* last frame's measured work in scanlines (read by gbaprof WORKADDR) */
static volatile u8 flipped_this_blank;
/* buttons are latched at every VBlank, so a quick tap is never lost between game frames */
volatile u16 key_seen;
void key_latch(void) { key_seen |= (u16)(~REG_KEYINPUT & 0x03FF); }
/* tells emulators and flash carts that this cartridge has 32 KB of battery SRAM */
__attribute__((used, aligned(4))) const char sram_tag[] = "SRAM_V113";

static void make_tiles(void)
{
    PAL_OBJ[1] = 0x7FFF; PAL_OBJ[2] = 0x1461;
    /* The speedometer, the frame counter and the "get in" sign: 0-9, B and F of the small text. */
    for (int g = 0; g < 12; g++) {
        u32 t[8]; hud_glyph_tile(g < 10 ? 8 + g : g == 10 ? 21 : 25, t);
        for (int y = 0; y < 8; y++) OBJ_TILES[g * 8 + y] = t[y];
    }
    /* Eight individually shaded boost cells. The dark inset stays visible
       over pale road surfaces even with an empty tank. */
    for (int y = 0; y < 8; y++) {
        u32 fill = y == 2 ? 0x24444422 : y == 5 ? 0x22555552 : y == 3 ? 0x23333322 : 0x22333332;
        OBJ_TILES[12 * 8 + y] = y >= 2 && y <= 5 ? fill : 0x22222222;
        OBJ_TILES[13 * 8 + y] = y >= 2 && y <= 5 ? 0x26666662 : 0x22222222;
    }
    PAL_OBJ[3] = (31 << 10) | (28 << 5) | 6;
    PAL_OBJ[4] = (31 << 10) | (31 << 5) | 20;
    PAL_OBJ[5] = (22 << 10) | (15 << 5) | 2;
    PAL_OBJ[6] = (10 << 10) | (6 << 5) | 4;
    /* The final nine colours of bank zero are reserved for the gauges. */
    static const u16 gauge_pal[] = {
        0x39ff, 0x14fe, 0x0c74, 0x6ef2, 0x1bff, 0x08fb, 0x4dc9, 0x4e18, 0x34c4
    };
    for (int i = 0; i < 9; i++) PAL_OBJ[7+i] = gauge_pal[i];
    static const u32 rear_view[] = {
        0x00222200, 0x02111120, 0x21dddd12, 0x21111112,
        0x288ee882, 0x22222222, 0x02000020, 0
    };
    for (int y = 0; y < 8; y++) OBJ_TILES[152*8+y] = rear_view[y];
    static const u32 cross[] = {                 /* the crosshair's upright and level strokes (v3.16) */
        0, 0x00022200, 0x00021200, 0x00021200, 0x00021200, 0x00021200, 0x00022200, 0,
        0, 0, 0x02222220, 0x02111120, 0x02222220, 0, 0, 0
    };
    for (int y = 0; y < 16; y++) OBJ_TILES[157*8+y] = cross[y];
    /* HUD text glyphs (tiles 592..), palette banks 2 white, 3 yellow, 4 red, 5 black */
    for (int g = 0; g < hud_nglyphs(); g++) { u32 t[8]; hud_glyph_tile(g, t); for (int y = 0; y < 8; y++) OBJ_TILES[(80 + g) * 8 + y] = t[y]; }
    static const u16 tcol[4] = { 0x7FFF, 0x03FF, 0x10DF, 0x0000 };
    for (int b = 0; b < 4; b++) { PAL_OBJ[(2 + b) * 16 + 1] = tcol[b]; PAL_OBJ[(2 + b) * 16 + 2] = 0x0421;
        PAL_OBJ[(2 + b) * 16 + 3] = (u16)((tcol[b] >> 1 & 0x3DEF) + (tcol[b] >> 2 & 0x1CE7)); PAL_OBJ[(2 + b) * 16 + 4] = (u16)((tcol[b] >> 2 & 0x1CE7) + (tcol[b] >> 3 & 0x0C63)); }   /* softer steps: 3/4, 3/8 */
    OAM[16 * 4] = 0x0200;                        /* not used since v3.12 */
    OAM[3] = 128; OAM[7] = 0; OAM[11] = 0; OAM[15] = 128;      /* affine 0: 2x */
    /* HUD art (big digits, stars, heart; weapon icons in text_objs): tiles 160.. (OBJ tile 672..), palette bank 6 */
    for (int t = 0; t < HA_ICON; t++) for (int y = 0; y < 8; y++) OBJ_TILES[(160 + t) * 8 + y] = hud_art_tiles[t][y];
    for (int i = 0; i < 16; i++) PAL_OBJ[6 * 16 + i] = hud_art_pal[i];
    PAL_OBJ[7 * 16 + 1] = hud_art_pal[6]; PAL_OBJ[7 * 16 + 2] = hud_art_pal[2]; PAL_OBJ[7 * 16 + 3] = hud_art_pal[7];   /* the big digits in green */
}

/* Rain (v3.11): 24 hardware sprites of 8 x 32 with two drops each, behind the letters and gauges. No drawing, no blending
   work: the display does it. y0..y1: the rows of the picture they may use. */
EWRAM_BSS static int still; EWRAM_BSS static const char *still_title;
#define RAIN_N 24
extern u8 rain_now;                             /* game.c */
EWRAM_BSS static u8 rain_up;                    /* the level the sprites show */
static ROM_CODE void rain_objs(int lv, int y0, int y1)
{
    if (!rain_up) for (int t = 0; t < 4; t++) for (int y = 0; y < 8; y++) {
        const int k = t * 8 + y; u32 row = 0;
        if (k < 13) row = 4u << (4 * (7 - k / 5));
        else if (k >= 17 && k < 28) row = 4u << (4 * (3 - (k - 17) / 5));
        OBJ_TILES[(153 + t) * 8 + y] = row;
    }
    rain_up = (u8)lv;
    for (int i = 0; i < RAIN_N; i++) {
        const int at = 126 - i; volatile u16 *o = OAM + at * 4;
        if (at < 24 + g_ntxt) break;
        const u32 t = vbl_n * 9 + (u32)i * 83, fall = t >> 8, h = (fall * 7 + (u32)i) * 2654435761u;
        const int y = (int)(t & 255) - 32, x = (int)(h >> 24) - (y * 3 >> 3) + 24;
        if (i * 16 >= lv * RAIN_N || y < y0 || y + 32 > y1) { o[0] = 0x0200; continue; }
        o[1] = (u16)((x & 511) | 0x4000); o[2] = (u16)((512 + 153) | 7 << 12); o[0] = (u16)((y & 255) | 0x0400 | 0x8000);
    }
}
static void text_objs(void)
{
    /* The weapon icon: the 8 tiles after the other HUD art hold the one in use, the rest of that room is code (v3.5) */
    EWRAM_BSS static int icon;                       /* shown + 1 */
    if (icon != g_icon + 1) {
        icon = g_icon + 1;
        for (int i = 0; i < 64; i++) OBJ_TILES[(160 + HA_ICON) * 8 + i] = hud_art_tiles[HA_ICON + g_icon * 8][i];
    }
    /* All unused objects start hidden. Retire only last frame's surplus. */
    static int last_count;
    int n = g_ntxt, limit = n > last_count ? n : last_count;
    last_count = n;
    for (int i = 0; i < limit; i++) {
        volatile u16 *o = OAM + (24 + i) * 4;
        if (i >= n) { o[0] = 0x0200; continue; }
        *(volatile u32 *)o = g_txt[i].a01;
        o[2] = (u16)g_txt[i].a2;                          /* the fourth halfword belongs to the affine matrices */
    }
}

static void set_sprite(int i, int x, int y, int glyph_id)
{
    volatile u16 *o = OAM + i * 4;
    if (glyph_id < 0) { o[0] = 0x0200; return; }      /* hidden */
    o[0] = (u16)(y & 255);
    o[1] = (u16)(x & 511);
    o[2] = (u16)(512 + glyph_id + (glyph_id < 12 ? 2 << 12 : 0));      /* the small text: white */
}

/* Two 32x8 objects per gauge. Local tiles 136..151 sit between
   the font and HUD art. Only rewrite their pixels when the value changes. */
static void gauge(int car, int value, int flash)
{
    static int previous[2];
    int state = value < 0 ? 0 : 1 + value + (flash << 8);
    if (state == previous[car]) return;
    previous[car] = state;
    int tile = 136 + car*8;
    int first = car ? 21 : 17;
    if (car) set_sprite(19, 164, 38, state ? 152 : -1);
    for (int half = 0; half < 2; half++) {
        volatile u16 *o = OAM + (first + half)*4;
        o[0] = state ? 0x4000 | (car ? 39 : 32) : 0x0200;
        o[1] = 0x4000 | (173 + half*32);
        o[2] = 512 + tile + half*4;
    }
    if (!state) return;
    int end = 1 + (value*62 + 50)/100;
    int red = car ? value < 12 : !flash;
    int amber = car && !red && value < 35;
    u32 top = red ? 7 : amber ? 11 : 1;
    u32 body = red ? 8 : amber ? 11 : 10;
    u32 bottom = red ? 9 : amber ? 12 : 13;
    for (int i = 0; i < 8; i++) {
        volatile u32 *p = OBJ_TILES + (tile+i)*8;
        int n = end - 8*i;
        u32 mask = n >= 8 ? ~0u : n <= 0 ? 0 : (1u << (4*n))-1;
        u32 edge = i == 0 ? 15 : i == 7 ? 0xf0000000 : 0;
        u32 fill = mask & ~edge & 0x11111111;
        u32 back = (0x66666666 & ~(mask | edge)) | (0x22222222 & edge);
        p[0] = p[4] = 0x22222222;
        p[1] = back | fill*top;
        p[2] = back | fill*body;
        p[3] = back | fill*bottom;
        p[5] = p[6] = p[7] = 0;
    }
}

static void draw_number(int first, int x, int y, int v, int digits)
{
    for (int i = digits - 1; i >= 0; i--) {
        set_sprite(first + i, x + i * 7, y, (v > 0 || i == digits - 1) ? v % 10 : -1);
        v /= 10;
    }
}

/* headlight beam: per page, a table of window spans (fed to WIN0H/WIN1H by HBlank DMA 0) and a table of
   brightness levels (fed to BLDY by HBlank DMA 3, which is free during 3D play) */
EWRAM_BSS static u32 beam_tab[2][SCR_H];
EWRAM_BSS static u16 beam_lv[2][SCR_H];
static u8 beam_on[2], foot_view[2];
/* A single 8.8 affine step on both axes keeps straight lines straight.
   Centre horizontally and anchor the crop to the bottom edge. The
   horizon stays at screen row 70, as in the original walking view. */
enum {
    FOOT_STEP = 228                      /* foot_view: 256 - it, less on the way to a car's door (game.c foot_zoom) */
};
/* The IRQ calls this at the start of every VBlank. A late page
   change also needs the new page's effects before scanout. */
void beam_vblank(int page)
{
    flipped_this_blank = flip_req;
    REG16(0x040000BA) = 0;                                   /* stop DMA 0 */
    int walking = foot_view[page];
    REG_BG2PA = REG_BG2PD = 256 - walking;
    *(volatile u32 *)0x04000028 = SCR_W * walking;
    *(volatile u32 *)0x0400002C = SCR_H * walking;
    if (!beam_on[page]) {
        if (REG_DISPCNT & 0x6000) { REG16(0x040000DE) = 0; REG_DISPCNT &= (u16)~0x6000; REG16(0x04000050) = 0x0400; }   /* back to the radar blend */
        return;
    }
    REG16(0x040000DE) = 0;                                   /* stop DMA 3 */
    const u32 *t = beam_tab[page];
    const u16 *l = beam_lv[page];
    *(volatile u32 *)0x04000040 = t[0];                      /* line 0; DMA delivers the rest after each line */
    *(volatile u32 *)0x04000044 = 0x00A000A0;                /* WIN0V, WIN1V: whole height */
    REG16(0x04000048) = 0x3434;                              /* inside: BG2, OBJ, effects */
    REG16(0x0400004A) = 0x0014;                              /* outside: BG2, OBJ */
    REG16(0x04000050) = 0x0084;                              /* brighten BG2 */
    REG16(0x04000054) = l[0];
    *(volatile u32 *)0x040000B0 = (u32)(t + 1);
    *(volatile u32 *)0x040000B4 = 0x04000040;
    REG16(0x040000B8) = 1;
    REG16(0x040000BA) = 0xA660;                              /* HBlank, repeat, 32-bit, dest reload */
    *(volatile u32 *)0x040000D4 = (u32)(l + 1);
    *(volatile u32 *)0x040000D8 = 0x04000054;
    REG16(0x040000DC) = 1;
    REG16(0x040000DE) = 0xA260;                              /* HBlank, repeat, 16-bit, dest reload */
    REG_DISPCNT |= 0x6000;
}

#ifdef DIV_TEST
/* test build: checks the division helpers against a slow reference; result in SRAM bytes 0..7 */
extern unsigned long long udm(unsigned, unsigned) __asm__("__aeabi_uidivmod");   /* r0 = q, r1 = r */
extern unsigned long long sdm(int, int) __asm__("__aeabi_idivmod");
typedef struct { unsigned q, r; } UQR;
static UQR ref_udiv(unsigned n, unsigned d)
{
    UQR o = { 0, 0 };
    for (int b = 31; b >= 0; b--) { o.r = (o.r << 1) | ((n >> b) & 1); if (o.r >= d) { o.r -= d; o.q |= 1u << b; } }
    return o;
}
static void div_test(void)
{
    volatile unsigned char *sr = (volatile unsigned char *)0x0E000000;
    unsigned fails = 0, x = 12345;
    /* Cover both reciprocal cutovers and the first truncated divisor
       bucket with large numerators and exact multiples +/- one. */
    static const unsigned edges[] = {32767, 32768, 32769, 32830, 32831, 32832,
                                     65535, 65536, 2097151, 2097152};
    for (unsigned i = 0; i < 60000 + 128 * (sizeof edges / sizeof edges[0]); i++) {
        x = x * 1664525u + 1013904223u; unsigned n = x;
        x = x * 1664525u + 1013904223u; unsigned d = x >> (x & 31);
        if (i % 7 == 0) d = (x >> 8) & 0xFF; else if (i % 7 == 1) n >>= (x & 31); else if (i % 7 == 2) d = n - (x & 3); else if (i % 7 == 3) d = 1u << (x & 31); else if (i % 7 == 4) d = 0xFFFFFFFFu >> ((x >> 5) & 31);
        if (i < 64) { n = 0xFFFFFFFFu - i; d = i + 1; }
        if (i >= 60000) {
            unsigned k = (i - 60000) & 127;
            d = edges[(i - 60000) >> 7];
            n = k < 64 ? 0xffffffffu - k : d * (1 + (k >> 2)) + (k & 3) - 1;
        }
        if (d == 0) d = 1;
        UQR rf = ref_udiv(n, d);
        unsigned long long qr = udm(n, d);
        if ((unsigned)qr != rf.q || (unsigned)(qr >> 32) != rf.r) fails++;
        int sn = (int)n, sd = (int)d | 1; if (sd == -1) sd = 3;
        unsigned long long sq = sdm(sn, sd);
        /* reference for signed: truncate toward zero, remainder has the dividend's sign */
        unsigned an = sn < 0 ? 0u - (unsigned)sn : (unsigned)sn, ad = sd < 0 ? 0u - (unsigned)sd : (unsigned)sd;
        UQR ra = ref_udiv(an, ad);
        int eq = ((sn < 0) != (sd < 0)) ? -(int)ra.q : (int)ra.q, er = sn < 0 ? -(int)ra.r : (int)ra.r;
        if ((int)sq != eq || (int)(sq >> 32) != er) fails++;
    }
    for (int k = 0; k < 4; k++) sr[k] = (unsigned char)(fails >> (8 * k));
    sr[4] = 'D'; sr[5] = 'O'; sr[6] = 'N'; sr[7] = 'E';
    for (;;) ;
}
#endif
/* Crash guard (owner's request): the long-play crash on real hardware came from fast (1 wait state)
   EWRAM. Release builds keep Nintendo's standard memory timing; only an explicit test build may opt in. */
#if defined(EWRAM_FAST) && !defined(ALLOW_FAST_MEMORY)
#error "EWRAM_FAST caused crashes on real GBAs; build with -DALLOW_FAST_MEMORY only for tests"
#endif
#if defined(EWRAM_FAST) && !defined(EWRAM_SLOW)
/* EWRAM with 1 wait state instead of 2 (about 2% faster). The original GBA and the GBA SP run it; a
   GBA Micro does not. Switch it on, then write and read back patterns in a test buffer; on any mismatch
   go back to the standard setting (0x0D000020). */
EWRAM_BSS static volatile u32 ewram_probe[512];
__attribute__((section(".romcode"), noinline)) static void ewram_fast(void)
{
    volatile u32 *mc = (volatile u32 *)0x04000800;
    *mc = 0x0E000020;
    int ok = 1;
    for (int pass = 0; pass < 4 && ok; pass++) {
        u32 seed = pass == 0 ? 0xAAAAAAAAu : pass == 1 ? 0x55555555u : 0x9E3779B9u * (u32)pass;
        for (int i = 0; i < 512; i++) ewram_probe[i] = seed ^ ((u32)i * 0x01000193u) ^ (pass & 1 ? ~0u : 0u);
        for (int i = 0; i < 512; i++) if (ewram_probe[i] != (seed ^ ((u32)i * 0x01000193u) ^ (pass & 1 ? ~0u : 0u))) { ok = 0; break; }
    }
    if (!ok) *mc = 0x0D000020;
}
#endif
/* Copy executable Thumb code only during forced blank. No byte writes to
   video memory. The linker bounds each section to its unused interval. */
_Static_assert(SCR_W * SCR_H * sizeof(u16) == 0x9600, "Mode 4 page size");
_Static_assert(160 + HA_ICON + 8 == 195, "GAP2 (gba.ld) starts right after the weapon icon");
#define PORTRAIT_TILES 0
static void load_fast_code(void)
{
    extern u32 __fast0_start[], __fast0_end[], __fast0_lma[];
    for (unsigned i = 0; __fast0_start + i < __fast0_end; i++)
        ((volatile u32 *)__fast0_start)[i] = __fast0_lma[i];
    extern u32 __fast1_start[], __fast1_end[], __fast1_lma[];
    for (unsigned i = 0; __fast1_start + i < __fast1_end; i++)
        ((volatile u32 *)__fast1_start)[i] = __fast1_lma[i];
    extern u32 __fast2_start[], __fast2_end[], __fast2_lma[];
    for (unsigned i = 0; __fast2_start + i < __fast2_end; i++)
        ((volatile u32 *)__fast2_start)[i] = __fast2_lma[i];
    extern u32 __fast3_start[], __fast3_end[], __fast3_lma[];
    for (unsigned i = 0; __fast3_start + i < __fast3_end; i++)
        ((volatile u32 *)__fast3_start)[i] = __fast3_lma[i];
}

int main(void)
{
#ifdef DIV_TEST
    div_test();
#endif
#ifndef WAITCNT_VAL
#define WAITCNT_VAL 0x4317  /* Standard 3/1 Game Pak timing with prefetch. */
#endif
#if WAITCNT_VAL != 0x4317 && !defined(ALLOW_FAST_MEMORY)
#error "Game Pak timing must stay at the stock 3/1 (0x4317): see the crash guard above"
#endif
    REG_WAITCNT = WAITCNT_VAL;
#if defined(EWRAM_FAST) && !defined(EWRAM_SLOW)
    ewram_fast();                             /* EWRAM 1 wait state where the hardware takes it */
#endif
    REG_DISPCNT = 0x0080;                     /* forced blank during setup */
    load_fast_code();
    EWRAM_BSS static u16 pal[256];   /* the working palette (static: off the stack) */
    palette_build(pal);
    render_init();
    for (int i = 0; i < 256; i++) PAL_BG[i] = pal[i];
    EWRAM_BSS static u16 day_pal[256];
    for (int i = 0; i < 256; i++) day_pal[i] = pal[i]; palette_grade(day_pal);
    int tod_shown = -1;
    for (int i = 0; i < 128; i++) set_sprite(i, 0, 0, -1);
    make_tiles();
    game_init();
    radar_init();
    sound_init();
    *(volatile u32 *)0x03007FFC = (u32)irq_handler;
    REG16(0x04000004) |= 0x0008;          /* VBlank IRQ */
    REG16(0x04000200) = 0x0001;           /* IE = VBlank */
    REG16(0x04000208) = 1;                /* IME */
    REG_TM2D = 0; REG_TM2CNT = 0x0083;          /* 16384 Hz free-running timer */
    u16 last = REG_TM2D;
    /* gbaprof's FIXDT advances the timer on every read; two reads in a row then differ. On a GBA they
       don't, so this only selects the old fixed clock inside the profiler (identical runs for benchmarks). */
    u16 tm_a = REG_TM2D, tm_b = REG_TM2D;
    int fixed_clock = (u16)(tm_b - tm_a) > 100;   /* a real timer moves at most 1 tick here */
    g_hud.dlg_all = (u8)fixed_clock;
    last = REG_TM2D;
    u32 u_ln = 0, crowd_ln = 0, g_ln[2] = { 0, 0 }, r_ln[2] = { 0, 0 }, e_ln[2] = { 0, 0 }, t_wait = 0;
    int pace_n = 2, city_prev = 0;
    int fps_acc = 0, fps_frames = 0, fps = 0, show_fps = 0;
    u16 prev = 0;
    u32 frame_n = 0;
    /* 13 gun pickup (cyan), 14 health cross (red), 15 gun outline (white) */
    static const u16 radar_pal[16] = { 0, 0x2082, 0x7399, 0x55C1, 0x7FFC, 0x7EBA, 0x13FF, 0x13E4, 0x033F, 0x7D08, 0x4569, 0x3644, 0x3ED8, 0x7FE4, 0x0C7F, 0x7C1F };
    for (int i = 0; i < 16; i++) PAL_OBJ[16 + i] = radar_pal[i];
    REG_DISPCNT = 0x0004 | 0x0400 | 0x1000 | 0x0040;   /* mode 4, BG2, OBJ, 1D */
    REG16(0x04000050) = 0x0400; REG16(0x04000052) = 13 | (4 << 8);   /* radar blend (BLD_BASE, BLD_ALPHA) */
#if defined(BENCH) || defined(DEBUG_SWEEP)
    /* benchmark build: drives a fixed route with a fixed game clock (the same game on any hardware),
       times displayed frames BENCH_F0..BENCH_F1 with the real timer, then shows fps x 10 top left */
    static const short bench_n[] = { BENCH_N };
    static const short bench_k[] = { BENCH_K };
    u32 bench_acc = 0; int bench_res = -1;
#endif
    for (;;) {
        u16 keys = (u16)((~REG_KEYINPUT & 0x03FF) | key_seen);
        key_seen = 0;
#if defined(BENCH) || defined(DEBUG_SWEEP)
        {   int f = (int)frame_n, acc = 0; keys = 0;
            for (unsigned i = 0; i < sizeof bench_n / sizeof bench_n[0]; i++) { acc += bench_n[i]; if (f < acc) { keys = (u16)bench_k[i]; break; } }
        }
#endif
        if (((keys & ~prev) & KEY_START) && (keys & KEY_SELECT)) show_fps ^= 1;
        prev = keys;
        u16 now = REG_TM2D;
        int dt = (u16)(now - last);
        last = now;
        u32 t_top = now_lines();
        {   /* game time in whole VBlanks (273 ticks of 1/16384 s; the real rate 59.73 Hz is 274.3) */
            /* when the pending frame shows: on schedule, at the next VBlank if late, or already shown */
            u32 tk = !flip_req ? flip_vbl * 228 :
                     vbl_n - flip_vbl >= flip_min ? (vbl_n + 1) * 228 : (flip_vbl + flip_min) * 228;
            u32 g = (g_ln[0] + g_ln[1]) >> 1;
            const int next = frame_n & 7;
            if (city_prev && (!next || rad_next <= next)) g += rad_ln[next == 7];   /* this frame builds a radar eighth */
            if (game_crowd_due()) {                    /* nobody waited last frame: people and cats move now */
                u32 c0 = now_lines();
                game_crowd();
                crowd_ln = now_lines() - c0;
                t_top += crowd_ln;
            }
            u32 rr = PACE_R;
            /* waiting for the flip, a frame still gets this much done before it (head start) */
            u32 e = !city_prev ? 0 : PACE_E;
            u32 start = t_top + g > tk - e ? t_top + g : tk - e;
            u32 fin = start + rr + (PACE_MARGIN);
            u32 fit = city_prev ? fin - (PACE_LATE) : fin;     /* a frame may be ready a little after its VBlank began (below) */
            int n = fit <= tk ? 1 : (int)((fit - tk + 227) / 228);
            PLOG(0, tk); PLOG(1, t_top); PLOG(2, g); PLOG(3, rr); PLOG(4, e); PLOG(5, fin); PLOG(6, n); PLOG(7, lock3);
            int lo = city_prev ? 2 : 1;
            if (n < lo) n = lo;
            if (n > 4) n = 4;
            /* Steady rhythm (v2.16, owner: consistent timing matters as much as 30 fps). Single 20 fps frames
               among 30 fps ones are fine, but a scene that keeps needing them breaks the rhythm several times a
               second. Then frames alternate 2 and 3 VBlanks (an even 24 fps, like film on a 60 Hz screen)
               until the work has fitted 30 fps with room to spare for PACE_CALM frames in a row. */
            if (city_prev) {
                slow_hist = (slow_hist << 1 | (n >= 3)) & ((1u << PACE_WIN) - 1);
                int k = 0; for (u32 h = slow_hist; h; h &= h - 1) k++;
                if (!lock3 && k >= PACE_LOCK) { lock3 = 1; calm = 0; alt = n >= 3; }
                if (lock3) {
                    /* plenty of room (v2.30): back to 30 fps after a few frames instead of a quarter of a second or more */
                    if (n == 2 && fin + PACE_ROOM <= tk + 2 * 228) calm += fin + PACE_EASY <= tk + 2 * 228 ? 5 : 1; else calm = 0;
                    if (calm >= PACE_CALM) { lock3 = 0; slow_hist = 0; }
                    else {
                        alt ^= 1;                      /* 2, 3, 2, 3 ... */
                        if (n < 2 + alt) n = 2 + alt;
                        else if (n > 2 + alt) alt = 1; /* a late one counts as the long slot */
                    }
                }
            } else { lock3 = 0; slow_hist = 0; }
            pace_n = n;
            /* a car's next view is unpacked in the room this frame has left (v3.7) */
            car_room = ((int)(tk + n * 228) - (int)fin - ROOM_LEFT) * 51;
            if (!fixed_clock) dt = n * 273;
            else { n = (dt + 136) / 273; if (n < 1) n = 1; dt = n * 273; }
        }
        fps_acc += dt; fps_frames++;
        if (fps_acc >= 16384) { fps = fps_frames * 16384 / fps_acc; fps_acc = 0; fps_frames = 0; }

#ifdef BENCH
        if ((int)frame_n > BENCH_F0 && (int)frame_n <= BENCH_F1) bench_acc += (u32)dt;
        if ((int)frame_n == BENCH_F1 + 1) bench_res = (int)((u32)(BENCH_F1 - BENCH_F0) * 163840u / bench_acc);
        dt = 819;                                   /* fixed game clock */
#endif
#ifdef DEBUG_SWEEP
        {   /* sweep build: 8 frames per sample, frames 4..7 timed; ticks / 4 per sample into SRAM (u16) */
            int game_sweep_place(int s);
            static int ss = -1, sf, sacc;
            volatile u8 *sr = (volatile u8 *)0x0E000000;
            int f = (int)frame_n;
            keys = f < 313 ? keys : 0;
            if (f >= 330) {
#ifdef SWEEP_ONLY
                if (ss < 0) { ss = SWEEP_ONLY; game_sweep_place(ss); sf = 0; }
                else if (0)
#endif
                if (ss < 0 || sf == 8) {
                    if (ss >= 0) { int v = sacc / 4; sr[2 * ss] = (u8)v; sr[2 * ss + 1] = (u8)(v >> 8); }
                    ss++; sf = 0; sacc = 0;
                    if (!game_sweep_place(ss)) { sr[0x7FF0] = 'D'; sr[0x7FF1] = 'O'; sr[0x7FF2] = 'N'; sr[0x7FF3] = 'E'; for (;;) ; }
                }
                if (sf >= 4) sacc += dt;
                sf++;
            }
            dt = 819;
        }
#endif
        one_off = 0;
        /* game logic runs while the previous frame waits for its VBlank flip */
        game_update(keys, dt);
        /* The map takes a few refreshes to draw and has its own colours and text: the screen is dark from the
           last frame before it (or before the menu, on leaving) until picture, colours and text are all in place (v3.13) */
        EWRAM_BSS static int map_was;
        const int map_cut = g_hud.map != map_was;
        if (map_cut) { map_was = g_hud.map; while (flip_req) ; REG16(0x04000050) = 0x00F4; REG16(0x04000054) = 16; }
        {   /* day and night: re-tint the palette whenever the minute changes (daylight on the 2D screens) */
            int m = game_daylight_screen() ? 12 * 60 : game_tod();
            /* Full daylight and deep night have constant palettes. */
            if (m >= 450 && m <= 1050) m = 720;
            else if (m < 270 || m >= 1260) m = 0;
            const int rain = rain_now, dim = g_hud.credits != 0;
            #define CITY_PAL() do { palette_tod(PAL_BG, day_pal, m); if (rain || dim) palette_mood(PAL_BG, rain, dim); } while (0)
            EWRAM_BSS static int pal_scene;                /* a cut to somewhere else: the colours change once the screen is dark */
            if (pal_scene != g_hud.scene) pal_scene = g_hud.scene;
            else if ((m | rain << 11 | dim << 16) != tod_shown) {
                tod_shown = m | rain << 11 | dim << 16; CITY_PAL();
                PAL_OBJ[7 * 16 + 4] = m == 0 ? 0x3DCD : 0x6318;          /* the drops */
            }
            static int map_pal;                  /* the city map borrows sky entries 1..6 for its markers */
            if (g_hud.map) { for (int i = 0; i < 7; i++) PAL_BG[1 + i] = map_marker_rgb[i]; map_pal = 1; }
            else if (map_pal) { map_pal = 0; CITY_PAL(); }
            static int mpal;                     /* golf loads its own greens over the city's entries 8.. */
            if (mini_pal_n) { for (int i = 0; i < mini_pal_n; i++) PAL_BG[8 + i] = mini_pal[i]; mpal = 1; }
            else if (mpal) { mpal = 0; CITY_PAL(); }
        }
        Camera cam; int nobj;
        int city = !g_hud.shop && !g_hud.mini && !g_hud.map && !g_hud.garage_open;
#ifdef NEWMAP
        if (!city) { backdrop_valid = 0; loose_lost(); hull_lost(); }   /* golf shares the backing store */
        ground_bottom = g_hud.dlg_l1 && g_hud.cutscene ? 107 : SCR_H;
#endif
        if (city) game_build_scene(&cam, sprs, &nobj); else nobj = 0;
        /* the radar picture goes to its own buffer, so it is built while the last frame may still be
           waiting for its flip (time that would otherwise be spent idle) */
        int part = frame_n++ & 7, radar_new = part == 7;   /* the radar in eighths (v2.16, owner's choice for speed) */
        u32 rad_t = 0;
        fb_city = city;
        if (!part) rad_next = 0;
        if (city) {
            if (rad_next <= part) {              /* not built ahead while waiting (idle_work) */
                u32 t0 = now_lines();
                radar_build(radar_buf, part); rad_next = part + 1;
                rad_ln[radar_new] = rad_t = now_lines() - t0;
            }
            render_prep(&cam, sprs, nobj);       /* hidden on the 2D screens */
        }
        /* semi-transparent OBJs (the radar) blend over BG2: BLDCNT 2nd target BG2, no other effect */
        enum { BLD_BASE = 0x0400, BLD_ALPHA = 13 | (4 << 8) };
        /* retail-style screen changes: the shown frame fades to black, the new one fades in
           (hardware brightness, no drawing cost; only when the headlight windows are off) */
        static int scene_last = -1, fade_lv;
        int sk = g_hud.title ? 1 : g_hud.shop ? 2 : g_hud.mini ? 3 : g_hud.garage_open ? 4 :
                 (g_hud.cutscene && g_hud.dlg_l1) ? 5 : 0;
        if ((g_hud.map || g_hud.stats_n || g_hud.menu_n) && scene_last >= 0) sk = scene_last >> 8;   /* menus cut, as before */
        sk = sk << 8 | (g_hud.scene & 0xFF);
        t_wait = now_lines();
        /* car views unpacked are left out: they rarely come in the next frame again, and then it is known (v3.7) */
        const u32 gu_ln = UNPACK_LINES(one_off);
        g_ln[1] = g_ln[0]; g_ln[0] = t_wait - t_top - rad_t; g_ln[0] = g_ln[0] > gu_ln ? g_ln[0] - gu_ln : 0;
        fb_idle = 0; one_off = 0;
        fb_early = HEAD_START && !GROUND_LIGHTS && city && city_prev && sk == scene_last && fade_lv <= 0 && !(REG_DISPCNT & 0x6000);
        /* The picture can't start yet (the page is on screen until the beam has passed the nearest wall's foot,
           usually about row 120 of its last refresh): move the people and cats of the next update meanwhile. */
        if (city && city_prev && flip_req && t_wait + CROWD_ROOM < (flip_vbl + flip_min) * 228) {
            game_crowd(); crowd_ln = now_lines() - t_wait;
            if (now_lines() + NEAR_ROOM < (flip_vbl + flip_min) * 228) render_near_ahead();
            if (now_lines() + PROPS_ROOM < (flip_vbl + flip_min) * 228) scene_near_ahead();
            fb_idle = now_lines() - t_wait;
        }
        if (!fb_early) fb_flip_wait();
        const int early = fb_early;
        {
            if (scene_last >= 0 && sk != scene_last && !(REG_DISPCNT & 0x6000)) {
                REG16(0x04000050) = 0x00F4;                  /* darken BG2, OBJ, backdrop */
                for (int y = 2; y <= 16; y += 2) {           /* 8 VBlanks */
                    while (REG_VCOUNT >= 160) ;
                    while (REG_VCOUNT < 160) ;
                    REG16(0x04000054) = (u16)y;
                }
                fb_idle = now_lines() - t_wait;              /* the fade is not drawing work */
                fade_lv = 16;
            } else if (fade_lv > 0 && !(REG_DISPCNT & 0x6000)) {
                if (fade_lv == 16 && city) {                 /* first frame of the new scene: the whole radar, not a quarter */
                    for (int q = 0; q < 8; q++) radar_build(radar_buf, q);
                    copy_radar(radar_buf);
                }
                fade_lv -= 3;
                if (fade_lv <= 0) { fade_lv = 0; REG16(0x04000050) = BLD_BASE; REG16(0x04000054) = 0; }
                else REG16(0x04000054) = (u16)fade_lv;
            }
            scene_last = sk;
        }
        int pend, dc;                                    /* the page to draw: the hidden one, or the shown one if a flip is due */
        do { pend = flip_req; dc = REG_DISPCNT; } while (pend != flip_req);
        u16 *back = ((dc >> 4 ^ pend) & 1) ? PAGE0 : PAGE1;
        int hide = g_hud.title || g_hud.dlg_l1 || g_hud.menu_n || g_hud.shop || g_hud.mini || g_hud.stats_n || g_hud.map || g_hud.garage_open || g_hud.credits;
        int pitch = hide ? 0 : foot_zoom;
        {   int pg = back == PAGE0 ? 0 : 1;              /* this page shows with frame-select = pg */
#if GROUND_LIGHTS
            beam_on[pg] = (city) ? (u8)game_beam(beam_tab[pg], beam_lv[pg], &cam) : 0;
#else
            beam_on[pg] = 0; (void)pg;
#endif
            /* Stats and controls do not change: once both video pages hold them, leave them (they ran at 10 fps, v3.11) */
            still = !g_hud.stats_n || still_title != g_hud.stats_title ? 0 : still < 2 ? still + 1 : 2;
            still_title = g_hud.stats_n ? g_hud.stats_title : 0;
            if (still == 2) { if (fb_early) fb_flip_wait(); }
            else if (city) {
                render_frame(back, &cam, sprs, nobj);   /* full-screen 2D screens skip the 3D view */
#if GROUND_LIGHTS
                if (game_lights(beam_tab[pg], beam_lv[pg], beam_on[pg], &cam)) beam_on[pg] = 1;   /* after the walls are known */
#endif
            }
            if (beam_on[pg]) pitch = 0;
            foot_view[pg] = (u8)pitch;
        }
        /* Only gameplay can use the offset. Menus and dialogue use every row. */
        /* Plain driving uses only hardware objects for the clock,
           money and heart. Gauges and the speedometer update below. */
        static int plain_last, last_minute, last_money;
        int plain = !hide && g_hud.in_car && g_hud.car_hp >= 0 &&
            !g_hud.wanted && g_hud.radio_t <= 0 && g_hud.countdown <= 0 &&
            !g_hud.race_total && g_hud.timer_s < 0 && g_hud.pressure < 0 &&
            g_hud.msg_t <= 0 && g_hud.big_t <= 0;
        int reuse_text = plain && plain_last && last_minute == g_hud.clock_min &&
            last_money == g_hud.money;
        if (still == 2) plain_last = 0;
        else if (!reuse_text) {
            hud_draw(back + (pitch * SCR_H >> 8) * SCR_W);
            plain_last = plain;
            last_minute = g_hud.clock_min;
            last_money = g_hud.money;
        }

        extern int sky_heading[2];
        if (hide || g_hud.countdown > 0 || g_hud.pressure >= 0 || g_ntxt >= MAX_TXT)
            sky_heading[back != PAGE0] = 0;
        if (radar_new) copy_radar(radar_buf);
        /* A frame finished during blanking can still make this scanout.
           Queue first so the line-160 IRQ cannot miss a pending page.
           If it ran already, re-arm the per-page effects here. Leave
           at least three full scanlines for the display to restart safely. */
        flip_min = (u8)(city && pace_n < 2 ? 2 : pace_n);   /* 3D play at most 30 fps; 2D screens up to 60 */
        city_prev = city;
        {   u32 end = now_lines();
            u_ln = UNPACK_LINES(one_off);
            r_ln[1] = r_ln[0]; r_ln[0] = end - t_wait - fb_idle;
            if (early && fb_idle > 2) {                  /* it did wait: how much was done before the flip? */
                int e = (int)(r_ln[0] - (end - flip_vbl * 228)) - 2;
                e_ln[1] = e_ln[0]; e_ln[0] = e < 0 ? 0 : e > 100 ? 100 : (u32)e;
            }
        }
        pace_work = g_ln[0] + gu_ln + r_ln[0] + crowd_ln;
        PLOG(8, pace_n); PLOG(9, now_lines()); PLOG(10, r_ln[0]); PLOG(11, g_ln[0]); PLOG(12, fb_idle); PLOG(13, u_ln); PLOG(14, gu_ln); PLOG(15, e_ln[0]);
        r_ln[0] = r_ln[0] > u_ln ? r_ln[0] - u_ln : 0;
        flip_req = 1;
        unsigned line = REG_VCOUNT;
        if (line >= 161 && line <= 224 && flip_req && !flipped_this_blank && vbl_n - flip_vbl >= flip_min) {
            flip_vbl = vbl_n;
            beam_vblank(back == PAGE1);
            REG_DISPCNT ^= 0x0010;
            flip_req = 0;
        }
        /* HUD */
#ifdef BENCH
        if (bench_res >= 0) { set_sprite(0, 4, 4, 11); draw_number(1, 12, 4, bench_res, 3); } else
#endif
        if (show_fps && !g_hud.title && !g_hud.mini && !g_hud.map && !g_hud.garage_open) { set_sprite(0, 4, 4, 11); draw_number(1, 12, 4, fps, 2); }
        else for (int i = 0; i < 3; i++) set_sprite(i, 0, 0, -1);
        gauge(0, hide ? -1 : g_hud.hp < 0 ? 0 : g_hud.hp, g_hud.hurt_t > 0);
        gauge(1, hide ? -1 : g_hud.car_hp, 0);
        if (g_hud.in_car && !hide) {
            draw_number(4, 193, 150, g_hud.speed_mph, 3);
        } else {
            for (int i = 4; i < 7; i++) set_sprite(i, 0, 0, -1);
        }
        set_sprite(7, 116, 150, g_hud.near_car && !hide ? 10 : -1);
        if (!reuse_text) text_objs();
        if (map_cut) { while (flip_req) ; REG16(0x04000050) = BLD_BASE; REG16(0x04000054) = 0; }
        {   const int talk = g_hud.dlg_l1 != 0;
            if (rain_now | rain_up) rain_objs(!city || (hide && !talk) ? 0 : rain_now, talk ? 0 : -31, talk ? 107 : 190); }
        {   /* cutscene portrait: a 64x64 8bpp sprite at tiles 896.., colours in OBJ palette 96..255 */
            static int face_loaded = -1;
            volatile u16 *o = OAM + 127 * 4;
            /* The portrait's tiles (384..511) hold code (gba.ld GAP3) while portraits are off. */
            if (PORTRAIT_TILES && g_face >= 0) {
#if PORTRAIT_TILES                               /* the face data is built only with -DPORTRAIT_HW */
                if (g_face != face_loaded) {
                    for (int i = 0; i < 64 * 16; i++) OBJ_TILES[384 * 8 + i] = face_tiles[g_face][i];
                    for (int i = 0; i < 160; i++) PAL_OBJ[96 + i] = face_pal[g_face][i];
                    face_loaded = g_face;
                }
#endif
                o[0] = (u16)((g_face_y & 255) | 0x2000); o[1] = (u16)((g_face_x & 511) | 0xC000); o[2] = (u16)896;
            } else o[0] = 0x0200;
        }
        { volatile u16 *o = OAM + 20 * 4; o[0] = hide ? 0x0200 : (u16)((94 & 255) | 0x0400);   /* radar: semi-transparent (v2.12), the street shows through */
          o[1] = (u16)(2 | 0xC000); o[2] = (u16)((512 + 16) | (1 << 12)); }
        /* OAM retains the nitro bar until the fill level changes. */
        static int last_nitro = -2;
        int level = g_hud.in_car && !hide ? (g_hud.nitro + 62) / 125 : -1;
        if (last_nitro != level) {
            for (int i = 0; i < 8; i++)
                set_sprite(8+i, 88+i*8, 150, level < 0 ? -1 : i < level ? 12 : 13);
            last_nitro = level;
        }
    }
}
