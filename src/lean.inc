/* Cars lean in a bend (v3.22, owner: "realistic body roll"). Nothing of the picture is drawn anew: a picture is a list of columns, each with its rows and where
   its pixels are, and a leaning car gets another list. The body turns about the middle of its track as one piece: every column goes up or down by its distance
   from the middle, and the higher the rows, the further to the side they are taken from, in bands a pixel apart (S_BANDS in sprites.s). Below the sills the
   columns move less, down to nothing at the ground: the wheels stay where they are and the springs give. */
#define LEAN_COLS 560                               /* entries: columns times bands */
#define LEAN_MAX 7                                  /* bands */
typedef struct { SprFrame f; s16 up, side, ground; s16 c0, lean, pad; int id; unsigned mods; } LeanPic;      /* the record of the leaning picture; rows and columns it is larger by */
EWRAM_BSS static int body_lean;                     /* how far the car leans that is being drawn, to the right as you see it */
EWRAM_BSS static LeanPic lean_pic; static int lean_on;      /* drawing it at the moment */
EWRAM_BSS static u32 lean_cols[LEAN_COLS];
/* n entries of a band: each of the picture's columns moved down by down (1/1024 rows, step more a column) and cut to the rows from top to end */
#ifdef HOST
static void lean_band(u32 *to, const u32 *from, int n, int down, int step, int top, int end)
{
    for (; n; n--, down += step) {
        const u32 w = *from++; const int d = down >> 10, t0 = (int)(w >> 16 & 255), e0 = (int)(w >> 24); int t = t0 + d, e = e0 + d;
        if (t < top) t = top;
        if (e > end) e = end;
        *to++ = t < e && t0 < e0 ? ((w & 0xffff) + (u32)(t - d - t0)) | (u32)t << 16 | (u32)e << 24 : 255u << 16;
    }
}
#else
void lean_band(u32 *to, const u32 *from, int n, int down, int step, int top, int end);      /* warp.s */
#endif
/* picture id, its columns from c0 to c1, leaning by lean (1/1024, to its own right): how large it gets. ground: the row it stands on. 0: too large */
CAR_ROM static int lean_open(int id, unsigned mods, int c0, int c1, int lean, int ground)
{
    LeanPic *p = &lean_pic; const SprFrame *f = &spr_frames[id];
    const int mid = -f->ox, size = iabs(lean), far = mid - c0 > c1 - mid ? mid - c0 : c1 - mid, up = (size * far >> 10) + 1, side = (size * ground >> 10) + 1, wide = c1 - c0 + 2 * side;
    if (f->h + 2 * up > 254 || wide > 254 || 2 * wide > LEAN_COLS) return 0;
    p->f = *f; p->f.w = (u8)wide; p->f.h = (u8)(f->h + 2 * up); p->f.ox = (s8)(f->ox + c0 - side); p->f.oy = (s16)(f->oy - up); p->f.off = 0;
    p->id = id; p->mods = mods; p->c0 = (s16)c0; p->lean = (s16)lean; p->up = (s16)up; p->side = (s16)side; p->ground = (s16)ground;
    return 1;
}
/* its columns, when it turns out to be in sight (car_pixels). Comes back with the number of bands after the first */
CAR_ROM static int lean_fill(const u32 *cent)
{
    const LeanPic *p = &lean_pic; const SprFrame *f = &spr_frames[p->id];
    const int ppm = 4096 / f->upx, lean = p->lean, size = iabs(lean), side = p->side, up = p->up, wide = p->f.w, w = wide - 2 * side, c0 = p->c0, mid = -f->ox, pivot = ppm * 3 / 8, h = f->h, g = p->ground;
    int room = LEAN_COLS / wide, y = h, n = 0, s = 0; u32 *to = lean_cols;       /* y: rows of the undamaged height, from the top; going up from the ground */
    if (room > LEAN_MAX) room = LEAN_MAX;
    const int shifts = g > pivot ? (size * (g - pivot) + 512) >> 10 : 0, soft = room > shifts + 2 && size * w > 3000 ? 2 : 1;      /* the springs, in one or two steps */
    for (int i = 0; y > 0 && n < room; i++) {
        int next, part = 1024, over = 0;
        if (i < soft) { next = g - (ppm / 2) * (i + 1) / soft; part = soft == 2 ? i ? 660 : 260 : 420; }
        else { over = s; s++; next = g - pivot - (s * 1024 - 512) / size; }
        if (next < 0 || n == room - 1) next = 0;
        if (next >= y) continue;
        const int k = lean * part >> 10, from = side + (lean < 0 ? -over : over);      /* the higher, the further to the side */
        for (int u = 0; u < from; u++) to[u] = 255u << 16;
        lean_band(to + from, cent + c0, w, (c0 - mid) * k + 512 + (up << 10), k, next ? next + up : 0, y == h ? h + 2 * up : y + up);
        for (int u = from + w; u < wide; u++) to[u] = 255u << 16;
        to += wide; y = next; n++;
    }
    return n - 1;
}
