/* Cars on their side, on their roof and on the way there (v3.22, owner: "cars should also be able to be flipped over and onto their sides"). There is no
   picture of a car from below or on its side: its body is put together here from 8 slices and a wrapping for each side (tools/car_hull.py), turned, and
   drawn into a picture like the others, a share of it every frame. The game (flip.inc) says how a car lies (hull_show); spr_kit draws the picture. */
#define HULLS 4                                     /* as many cars at a time */
#define HULL_ST 8
#define HULL_TEX 12288                              /* 128 columns: 32 rows of the side, 32 of the top, 32 of rear and front side by side */
#define HULL_PX ((u8 *)ol_buf)                      /* where the open doors' pictures are kept otherwise (KITS): one of the two at a time */
#define HULL_AT(set) ((const s16 *)(hull_data + ((const u32 *)hull_data)[set]))
#define HULL_UNDER (HULL_BURNT + 256)
enum { HULL_SILL = 40, HULL_TAIL, HULL_NOSE, HULL_HIGH, HULL_WIDE, HULL_REAR, HULL_FRONT };
typedef struct { u8 v[4], uv[8]; u8 tex, shade; } HullFace;
typedef struct { const u8 *tex, *shade; u32 uv, ux, uy; int top, dtop, end, dend, n; u8 *to; int tall; u8 *lo; } HullTri;      /* hull_columns in warp.s */
EWRAM_BSS static struct { HullView is; SprFrame f; u8 good, flip, serial; } hull_pic[HULLS];
EWRAM_BSS static struct { HullView want; SprFrame f; s8 k; u8 stage; s16 slot; int n, next; const u8 *from; u8 *to; u8 lo[2][256]; struct { s16 x, y; } p[100]; HullFace face[92]; } hull_job;
EWRAM_BSS static int hull_look;                 /* whose wrapping is there, 0: none */
EWRAM_BSS static u8 hull_asked, hull_last;
#define HULL_KEY(k, serial) ((u32)(1 + (k) * 2 + ((serial) & 1)))
enum { HT_SIDE, HT_TOP, HT_REAR, HT_FRONT, HT_UNDER, HT_DARK, HT_SHADOW };

CAR_ROM void hull_lost(void) { hull_look = 0; if (hull_job.stage == 2) hull_job.k = 0; }
CAR_ROM int hull_can(int set) { return ((const u32 *)hull_data)[set] != 0; }
/* for the physics: half its width, the height of its waist, and half the width and the height of its roof, 1/64 m */
CAR_ROM void hull_shape(int set, int *s)
{
    const s16 *h = HULL_AT(set); int w = 0, z = 0, r = 0;
    for (int i = 1; i < HULL_ST - 1; i++) { if (h[i * 5 + 3] > z) z = h[i * 5 + 3], r = h[i * 5 + 4]; if (h[i * 5 + 1] > w) w = h[i * 5 + 1]; }
    s[0] = h[HULL_WIDE]; s[1] = w < z * 3 / 4 ? w : z * 3 / 4; s[2] = r; s[3] = z;
}
/* columns of a triangle: p->n of them. The reference for warp.s, which runs on the stack (hull_run) */
#if defined(HOST) || defined(DENT_C)
static void hull_columns(HullTri *p)
{
    for (; p->n > 0; p->n--, p->top += p->dtop, p->end += p->dend, p->uv += p->ux, p->to += p->tall, p->lo++) {
        int y = (p->top + 0x8000) >> 16; const int e = (p->end + 0x8000) >> 16; u32 uv = p->uv + (u32)y * p->uy; u8 *d = p->to + y;
        if (y >= e) continue;
        if (y < p->lo[0]) p->lo[0] = (u8)y;
        if (e > p->lo[256]) p->lo[256] = (u8)e;
        for (; y < e; y++, d++, uv += p->uy) { const int c = p->tex[(uv >> 25) + (uv >> 4 & 0xf80)]; if (c) *d = p->shade[c]; }
    }
}
#else
extern const u32 hull_columns[], hull_columns_end[];
#define HULL_CODE u32 run[60]; { u32 *d = run; for (const u32 *s = hull_columns; s < hull_columns_end; ) *d++ = *s++; }      /* (fast memory is full: the loop is copied to the stack for as long as it is needed) */
#endif
/* its wrapping, in this paint. Comes back when n bytes are done; 1: more to do */
DENT_ARM static int hull_unpack(int n)
{
    const int soot = (hull_job.want.look & 15) == 15, paint = soot ? 0 : hull_job.want.look & 15;
    const u8 *p = hull_job.from, *ramp = mod_data + CAR_NSETS * CAR_SET_FRAMES * 4 + (paint - 1) * 256, *burnt = HULL_BURNT;
    u8 *d = hull_job.to, *const end = HULL_PX + HULL_TEX, *const stop = d + n < end ? d + n : end;
    while (d < stop) {
        int k = *p++;
        if (k < 128) do { int b = *p++; if (b) { b = paint && b & 128 ? ramp[(b & 127) + 103] : (b & 127) + 103; if (soot) b = burnt[b]; } *d++ = (u8)b; } while (k--);
        else { const u8 *s = d - *p++ - 1; k -= 125; do *d++ = *s++; while (--k); }
    }
    hull_job.from = p; hull_job.to = d;
    return d < end;
}
CAR_ROM static void hull_free(u32 key) { for (int i = 0; i < CAR_SLOTS; i++) if (car_slot[i].key == key) car_slot[i].key = 0; }
/* where its corners are on the picture, which sides of it show, and in what order. 0: no room */
DENT_ARM static int hull_open(void)
{
    const HullView *w = &hull_job.want; const s16 *h = HULL_AT(w->set);
    const int c = icos(w->roll), s = isin(w->roll), ch = icos(w->rel), sh = isin(w->rel), sill = h[HULL_SILL], tail = h[HULL_TAIL], len = h[HULL_NOSE] - tail, tall = h[HULL_HIGH], wide = h[HULL_WIDE];
    int shape[4]; hull_shape(w->set, shape); const int zc = shape[3] * 27 >> 6;
    const int far = w->far, high = 144, big = tall * len > 60000, upx = far < 620 && !big ? 139 : far < 1100 ? big ? 250 : 176 : 278,      /* (two pictures of an ambulance have to fit into car_arena) */
        K = far * 1024 / upx;
    EWRAM_BSS static struct { s16 x, y, z, away; } q[100];
    int n = 0, lo_y = 999, hi_y = -999;
    #define PT(X, Y, Z) (q[n].x = (s16)(X), q[n].y = (s16)(Y), q[n].z = (s16)(Z), n++)
    for (int i = 0; i < HULL_ST; i++) {
        const s16 *a = h + i * 5; int z = a[3], y = a[4], dent = 0;
        if (w->crush && z > tall / 2) { dent = (z - a[1]) * w->crush >> 4; z -= dent + (w->crush * (i * 5 % 3) >> 2); if (z < a[1]) z = a[1]; }      /* a roof that has been lain on */
        PT(a[0], y, z); PT(a[0], -y, z - (dent * (i & 1) >> 2)); PT(a[0], a[2], a[1]); PT(a[0], -a[2], a[1]); PT(a[0], a[2], sill); PT(a[0], -a[2], sill);
    }
    const int r = tall < 122 ? 20 : 26, oy = wide * 31 >> 5;
    for (int i = 0; i < 4; i++) {
        const int x = h[i & 2 ? HULL_FRONT : HULL_REAR];
        for (int in = 0; in < 2; in++) {
            const int y = (i & 1 ? -1 : 1) * (oy - in * 14);
            PT(x - r, y, sill); PT(x - (r * 3 >> 2), y, sill / 3); PT(x - (r >> 2), y, 0); PT(x + (r >> 2), y, 0); PT(x + (r * 3 >> 2), y, sill / 3); PT(x + r, y, sill);
        }
    }
    for (int i = 0; i < n; i++) {
        const int y = (q[i].y * c - (q[i].z - zc) * s) >> 14; if (y < lo_y) lo_y = y; if (y > hi_y) hi_y = y;
    }
    for (int i = 0; i < 4; i++) { q[n].x = (s16)(i == 1 || i == 2 ? h[HULL_NOSE] - 6 : tail + 6); q[n].y = (s16)(i < 2 ? hi_y : lo_y); q[n].z = 0; n++; }      /* its shadow */
    int x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999;
    for (int i = 0; i < n; i++) {
        int x = q[i].x, y = q[i].y, z = q[i].z;
        if (i < 96) { const int v = z - zc; z = w->mid + ((y * s + v * c) >> 14); y = (y * c - v * s) >> 14; }
        const int away = (x * ch + y * sh) >> 14, right = (x * sh - y * ch) >> 14, d = far + away < 64 ? 64 : far + away, k = (int)((1u << 20) / (u32)d) * K >> 10;
        const int px = right * k >> 10, py = ((high - z) * k >> 10) - (high * 1024 / upx);
        q[i].away = (s16)away; hull_job.p[i].x = (s16)px; hull_job.p[i].y = (s16)py;
        if (px < x0) x0 = px; if (px > x1) x1 = px; if (py < y0) y0 = py; if (py > y1) y1 = py;
    }
    x0 = (x0 >> 4) - 1; y0 = (y0 >> 4) - 1; x1 = (x1 >> 4) + 2; y1 = (y1 >> 4) + 2;
    const int W = x1 - x0, H = y1 - y0;
    if (W > 250 || H > 250 || x0 < -127) return 0;
    for (int i = 0; i < n; i++) { hull_job.p[i].x -= (s16)(x0 * 16); hull_job.p[i].y -= (s16)(y0 * 16); }
    hull_job.f = (SprFrame){ .w = (u8)W, .h = (u8)H, .ox = (s8)x0, .oy = (s16)y0, .upx = (u16)upx };
    const int k = hull_job.k - 1;
    hull_free(HULL_KEY(k, hull_pic[k].serial + 1));
    const int slot = car_alloc(HULL_KEY(k, hull_pic[k].serial + 1), (4 * W + W * H + 3) & ~3);
    hull_job.slot = (s16)slot;
    for (u32 *d = (u32 *)(car_arena + car_slot[slot].at), *e = d + W + (W * H + 3) / 4; d < e; d++) *d = 0;
    for (int i = 0; i < 64; i++) ((u32 *)hull_job.lo[0])[i] = ~0u, ((u32 *)hull_job.lo[1])[i] = 0;
    /* the sides that show, the far ones first */
    HullFace *f = hull_job.face;
    #define XY(i) hull_job.p[i]
    #define FRONT(a, b, c_, d) ((XY(c_).x - XY(a).x) * (XY(d).y - XY(b).y) - (XY(c_).y - XY(a).y) * (XY(d).x - XY(b).x))
    #define U(x) (u8)(((x) - tail) * 127 / len)
    #define V(z) (u8)((tall - (z)) * 124 / tall)
    #define FACE(t, sd, a, b, c_, d, ua, va, ub, vb, uc, vc, ud, vd) (*f++ = (HullFace){ { (u8)(a), (u8)(b), (u8)(c_), (u8)(d) }, { ua, va, ub, vb, uc, vc, ud, vd }, t, sd })
    #define LIGHT(up) (u8)((up) > 9000 ? 5 : (up) > -3600 ? 4 : (up) > -11500 ? 3 : 2)      /* of the six shades in dents.bin */
    const int up_top = c, up_left = s, up_right = -s;
    const int ey = (far * sh) >> 14, ez = high - w->mid, ex = -(far * ch >> 14), eye_z = ((ez * c - (-ey) * s) >> 14) + zc;      /* the camera, from the car */
    const int below = eye_z < sill;
    FACE(HT_SHADOW, 0, 96, 97, 98, 99, 0, 0, 0, 0, 0, 0, 0, 0);
    for (int part = 0; part < 2; part++) if (part == below) {
        int order[4] = { 0, 1, 2, 3 };
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3 - i; j++) if (q[48 + order[j] * 12].away < q[48 + order[j + 1] * 12].away) { const int t = order[j]; order[j] = order[j + 1]; order[j + 1] = t; }
        for (int i = 0; i < 4; i++) {
            const int a = 48 + order[i] * 12, left = !(order[i] & 1), x = h[order[i] & 2 ? HULL_FRONT : HULL_REAR];
            for (int j = 0; j < 5; j++) { const int o = FRONT(a + j, a + j + 1, a + j + 7, a + j + 6); if (left ? o < 0 : o > 0) FACE(HT_DARK, j == 2 ? 4 : 3, a + j, a + j + 1, a + j + 7, a + j + 6, 2, 0, 2, 0, 2, 0, 2, 0); }
            for (int in = 0; in < 2; in++) {
                const int b = a + in * 6, o = FRONT(b, b + 1, b + 4, b + 5);
                if ((left ^ in) ? o > 0 : o < 0) {
                    const int t = in ? HT_DARK : HT_SIDE, sd = in ? 2 : LIGHT(left ? up_left : up_right), u0 = in ? 2 : U(x - r), u1 = in ? 2 : U(x - (r * 3 >> 2)), u2 = in ? 2 : U(x - (r >> 2)), u3 = in ? 2 : U(x + (r >> 2)), u4 = in ? 2 : U(x + (r * 3 >> 2)), u5 = in ? 2 : U(x + r), v0 = in ? 0 : V(sill), v1 = in ? 0 : V(sill / 3), v2 = in ? 0 : 122;
                    FACE((u8)t, (u8)sd, b, b + 1, b + 4, b + 5, (u8)u0, (u8)v0, (u8)u1, (u8)v1, (u8)u4, (u8)v1, (u8)u5, (u8)v0);
                    FACE((u8)t, (u8)sd, b + 1, b + 2, b + 3, b + 4, (u8)u1, (u8)v1, (u8)u2, (u8)v2, (u8)u3, (u8)v2, (u8)u4, (u8)v1);
                }
            }
        }
    } else {
        int a = 0, b = HULL_ST - 2;
        while (a <= b) {
            const int i = h[(a + 1) * 5] < ex ? a++ : b--, v = i * 6, m = v + 6; const s16 *g = h + i * 5, *e = g + 5;
            const u8 ug = U(g[0]), ue = U(e[0]);
            #define ACROSS(y) (u8)((wide - (y)) * 124 / (2 * wide))
            if (FRONT(v + 4, v + 5, m + 5, m + 4) > 0) FACE(HT_UNDER, (w->look & 15) == 15 ? 2 : LIGHT(-up_top), v + 4, v + 5, m + 5, m + 4, ug, ACROSS(g[2]), ug, ACROSS(-g[2]), ue, ACROSS(-e[2]), ue, ACROSS(e[2]));
            if (FRONT(v, v + 1, m + 1, m) < 0) FACE(HT_TOP, LIGHT(up_top), v, v + 1, m + 1, m, ug, ACROSS(g[4]), ug, ACROSS(-g[4]), ue, ACROSS(-e[4]), ue, ACROSS(e[4]));
            for (int y = 0; y < 2; y++) {
                const int up = y ? up_right : up_left, high_up = (up * 13 >> 4) + (up_top * 9 >> 4);      /* the windows lean in */
                int o = FRONT(v + 2 + y, v + 4 + y, m + 4 + y, m + 2 + y);
                if (y ? o < 0 : o > 0) FACE(HT_SIDE, LIGHT(up), v + 2 + y, v + 4 + y, m + 4 + y, m + 2 + y, ug, V(g[1]), ug, V(sill), ue, V(sill), ue, V(e[1]));
                o = FRONT(v + y, v + 2 + y, m + 2 + y, m + y);
                if (y ? o < 0 : o > 0) FACE(HT_SIDE, LIGHT(high_up), v + y, v + 2 + y, m + 2 + y, m + y, ug, V(g[3]), ug, V(g[1]), ue, V(e[1]), ue, V(e[3]));
            }
        }
        for (int end = 0; end < 2; end++) {
            const int v = end ? (HULL_ST - 1) * 6 : 0; const s16 *g = h + (end ? HULL_ST - 1 : 0) * 5;
            #define ACROSS2(y) (u8)((wide - (end ? -(y) : (y))) * 63 / (2 * wide))
            int o = FRONT(v + 2, v + 3, v + 5, v + 4);
            if (end ? o < 0 : o > 0) FACE(end ? HT_FRONT : HT_REAR, 4, v + 2, v + 3, v + 5, v + 4, ACROSS2(g[2]), V(g[1]), ACROSS2(-g[2]), V(g[1]), ACROSS2(-g[2]), V(sill), ACROSS2(g[2]), V(sill));
            o = FRONT(v, v + 1, v + 3, v + 2);
            if (end ? o < 0 : o > 0) FACE(end ? HT_FRONT : HT_REAR, 4, v, v + 1, v + 3, v + 2, ACROSS2(g[4]), V(g[3]), ACROSS2(-g[4]), V(g[3]), ACROSS2(-g[2]), V(g[1]), ACROSS2(g[2]), V(g[1]));
        }
    }
    hull_job.n = f - hull_job.face; hull_job.next = 0;
    return 1;
}
/* one side of it, as two triangles. Comes back with about how many pixels that were */
DENT_ARM static int hull_face(const HullFace *f, void (*run)(HullTri *))
{
    static const u16 tex_at[4] __attribute__((section(".romconst"))) = { 0, 4096, 8192, 8256 };
    const int H = hull_job.f.h, W = hull_job.f.w; int done = 60; u8 *const pix = car_arena + car_slot[hull_job.slot].at + 4 * W;
    const u8 *const shades = dent_data + CAR_NSETS * 4; HullTri t;
    t.tex = f->tex < 4 ? HULL_PX + tex_at[f->tex] : HULL_UNDER; t.shade = f->shade ? shades + (f->shade - 1) * 256 : HULL_UNDER + 4096; t.tall = H;
    for (int half = 0; half < 2; half++) {
        int i0 = 0, i1 = half ? 2 : 1, i2 = half ? 3 : 2, k;
        #define HX(i) hull_job.p[f->v[i]].x
        #define HY(i) hull_job.p[f->v[i]].y
        if (HX(i1) < HX(i0)) k = i0, i0 = i1, i1 = k;
        if (HX(i2) < HX(i1)) { k = i1, i1 = i2, i2 = k; if (HX(i1) < HX(i0)) k = i0, i0 = i1, i1 = k; }
        const int x0 = HX(i0), y0 = HY(i0), dx1 = HX(i1) - x0, dy1 = HY(i1) - y0, dx2 = HX(i2) - x0, dy2 = HY(i2) - y0, den = dx2 * dy1 - dx1 * dy2;
        if (iabs(den) < 64) continue;
        const int c0 = (x0 + 7) >> 4, c1 = (x0 + dx1 + 7) >> 4, c2 = (x0 + dx2 + 7) >> 4;      /* columns whose middle it covers */
        if (c0 >= c2) continue;
        done += c2 * 2 - c0 * 2 + (iabs(den) >> 9);
        /* how the place in the wrapping changes per pixel across and down: u << 16 | v */
        const int us = 9, u0 = f->uv[i0 * 2] << us, v0 = f->uv[i0 * 2 + 1] << 9, du1 = (f->uv[i1 * 2] << us) - u0, dv1 = (f->uv[i1 * 2 + 1] << 9) - v0, du2 = (f->uv[i2 * 2] << us) - u0, dv2 = (f->uv[i2 * 2 + 1] << 9) - v0;
        const int ad = iabs(den), inv = (int)((1u << 26) / (u32)ad) * (den < 0 ? -1 : 1);
        #define HULL_PER(a, b, c, d) (int)(((long long)((a) * (b) - (c) * (d)) * inv) >> 22)
        const int ux = HULL_PER(du2, dy1, du1, dy2), vx = HULL_PER(dv2, dy1, dv1, dy2), uy = HULL_PER(dx2, du1, dx1, du2), vy = HULL_PER(dx2, dv1, dx1, dv2);
        t.ux = ((u32)ux << 16) + (u32)vx; t.uy = ((u32)uy << 16) + (u32)vy;
        const int fx = c0 * 16 + 8 - x0, fy = 8 - y0;                            /* from the corner to the middle of the first pixel */
        t.uv = ((u32)(u0 + 256 + ((ux * fx + uy * fy) >> 4)) << 16) + (u32)(v0 + 1024 + ((vx * fx + vy * fy) >> 4));
        const int s2 = (dy2 << 16) / dx2, s1 = dx1 ? (dy1 << 16) / dx1 : 0, s3 = dx2 > dx1 ? ((dy2 - dy1) << 16) / (dx2 - dx1) : 0;      /* rows per column, 1/65536 */
        const int low = den > 0;                                                 /* the corner in the middle lies below the long edge */
        int a = (y0 << 12) + ((s2 >> 4) * fx), b = (y0 << 12) + ((s1 >> 4) * fx);
        const int l2 = s2, l1 = s1;
        t.to = pix + c0 * H; t.lo = hull_job.lo[0] + c0;
        for (int p = 0; p < 2; p++) {
            const int from = p ? c1 > c0 ? c1 : c0 : c0, to = p ? c2 : c1; if (from >= to) continue;
            if (p) b = ((y0 + dy1) << 12) + (s3 >> 4) * (from * 16 + 8 - x0 - dx1);
            t.n = to - from;
            if (low) { t.top = a; t.dtop = l2; t.end = b; t.dend = p ? s3 : l1; } else { t.top = b; t.dtop = p ? s3 : l1; t.end = a; t.dend = l2; }
            run(&t);
            a += l2 * (to - from);
        }
    }
    return done;
}
/* a share of the work, about n pixels. 1: more to do */
CAR_ROM int hull_work(int n)
{
    const int k = hull_job.k - 1; if (k < 0 || door_on) { if (door_on) { hull_look = 0; if (hull_job.stage == 2) hull_job.k = 0; } return 0; }
    backdrop_valid = 0;
    if (hull_job.stage == 0) {                                                   /* the wrapping of this car in this paint */
        const int look = hull_job.want.set << 8 | hull_job.want.look | 1 << 16;
        if (hull_look != look) { hull_look = look; hull_job.to = HULL_PX; hull_job.from = (const u8 *)(HULL_AT(hull_job.want.set) + 48); }
        else if (hull_job.to >= HULL_PX + HULL_TEX) { hull_job.stage = 1; return 1; }
        if (!hull_unpack(n)) hull_job.stage = 1;
        return 1;
    }
    if (hull_job.stage == 1) { if (hull_open()) { hull_job.stage = 2; return 1; } hull_job.k = 0; return 0; }
    const int slot = hull_job.slot; const u32 key = HULL_KEY(k, hull_pic[k].serial + 1);
    if (car_slot[slot].key != key) { hull_job.k = 0; return 0; }                 /* its place was taken */
    car_slot[slot].used = car_tick;
    {
#if !defined(HOST) && !defined(DENT_C)
        HULL_CODE
        void (*const go)(HullTri *) = (void (*)(HullTri *))run;
#else
        void (*const go)(HullTri *) = hull_columns;
#endif
        while (n > 0 && hull_job.next < hull_job.n) n -= hull_face(&hull_job.face[hull_job.next++], go);
    }
    if (hull_job.next < hull_job.n) return 1;
    /* the list of its columns: each with the rows of its neighbours too (make_pack.py) */
    const int W = hull_job.f.w, H = hull_job.f.h; u32 *col = (u32 *)(car_arena + car_slot[slot].at);
    for (int x = 0; x < W; x++) {
        int t = 255, e = 0;
        for (int i = x < 2 ? -x : -2; i <= 2 && x + i < W; i++) { if (hull_job.lo[0][x + i] < t) t = hull_job.lo[0][x + i]; if (hull_job.lo[1][x + i] > e) e = hull_job.lo[1][x + i]; }
        col[x] = t < e ? (u32)(x * H + t) | (u32)t << 16 | (u32)e << 24 : 255u << 16;
    }
    hull_free(HULL_KEY(k, hull_pic[k].serial));
    hull_pic[k].is = hull_job.want; hull_pic[k].f = hull_job.f; hull_pic[k].serial++; hull_pic[k].good = 1;
    hull_last = (u8)k; hull_job.k = 0;
    return 0;
}
CAR_ROM void hull_drop(int k) { hull_pic[k].good = 0; if (hull_job.k == k + 1) hull_job.k = 0; }
/* car k lies like this. share: pixels this frame may take for it. 1: there is a picture of it, no older than the last one that was finished */
CAR_ROM int hull_show(int k, const HullView *v, int share)
{
    const HullView *is = &hull_pic[k].is; int turn = (v->rel - is->rel) & 4095, roll = (v->roll - is->roll) & 4095;
    if (turn > 2048) turn = 4096 - turn;
    if (roll > 2048) roll = 4096 - roll;
    if (hull_pic[k].good && car_find(HULL_KEY(k, hull_pic[k].serial)) < 0) hull_pic[k].good = 0;
    const int stale = !hull_pic[k].good || v->set != is->set || v->look != is->look || v->crush != is->crush || turn > 40 || roll > 12 || iabs(v->mid - is->mid) > 2 || v->far * 5 > is->far * 6 || v->far * 6 < is->far * 5;
    if (v->set != is->set || v->look != is->look) hull_pic[k].good = 0;
    if (!hull_job.k && stale && (hull_last != k || !(hull_asked & ~(1 << k)))) { hull_job.k = (s8)(k + 1); hull_job.want = *v; hull_job.stage = 0; }
    if (stale) hull_asked |= (u8)(1 << k); else hull_asked &= (u8)~(1 << k);
    if (!hull_pic[k].good && hull_job.k == k + 1) share = 7000;                  /* (the crash itself: nobody counts frames there) */
    if (hull_job.k) while (share > 0) { one_off += 300; if (!hull_work(share > 700 ? 700 : share)) break; share -= 700; }
    return hull_pic[k].good;
}
EWRAM_BSS static int hull_k;
CAR_ROM static const u32 *hull_pixels(const u8 **pix)
{
    const int slot = car_find(HULL_KEY(hull_k, hull_pic[hull_k].serial)); const u32 *col = (const u32 *)(car_arena + car_slot[slot < 0 ? 0 : slot].at);
    *pix = (const u8 *)(col + hull_pic[hull_k].f.w);
    return col;
}
