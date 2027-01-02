/* What a hard crash tears loose from your car (v3.22): bonnet, boot lid, doors and bumpers, hanging on by a hinge or a bolt, swinging as you drive.
   Each is a flat panel (a bumper: four) with pictures cut out of the car's own model (tools/car_parts.py, build/parts.bin). loose_move swings them,
   loose_draw puts them together as one picture (SPR_PARTS) for the heading your car is shown at and draws it over the car; what is behind the car
   only shows above it. Where a part came off, the bent picture is dark (loose_hole, painted once with the picture). Everything lives in the second
   half of ol_buf, behind the open doors' pictures: the standing picture of the city keeps out of there meanwhile (check_city). */
#ifdef HOST
u8 parts_data[1 << 20] __attribute__((aligned(4)));
#else
extern const u8 parts_data[];
#endif
#define SPR_PARTS (SPR_RECORDS - 2)                 /* tools/sprite_lods.py PARTS: */
#define LOOSE_X 100
#define LOOSE_Y 100
#define LOOSE_W 200
#define LOOSE_H 150
enum { LP_BONNET, LP_BOOT, LP_LEFT, LP_RIGHT, LP_REAR, LP_FRONT, LP_N };
#define LOOSE_TEX 5376                              /* both lids 2 x 32 x 16, door 2 x 32 x 32, bumpers 64 x 8 + 16 x 8 */
typedef struct { s16 x, y, u, v; } LoosePt;         /* 1/16 pixel from the pivot; 1/16 of a texel */
typedef struct { LoosePt p[4]; const u8 *tex, *other; int away; u8 tall, behind, flat, done; } LooseQuad;      /* tall: the picture's columns, 2^; flat: its sides stand upright */
typedef struct { int x, y, z; } P3;                  /* on the car, 1/256 m: forward, left, up */
typedef struct { int cs, sn, flip, kf, set; P3 by; int n; LooseQuad q[16]; } LooseView;      /* how the car stands in the picture, and the panels in it */
#define LOOSE_PIX 6500
typedef struct { u32 key, angles; s16 x0, x1; u32 col[LOOSE_W]; u8 pix[LOOSE_PIX]; } LooseBuf;      /* a finished picture: of which view of the car (DENT_KEY), and how far all was open */
typedef struct { LooseBuf buf[2]; u8 top[LOOSE_W], end[LOOSE_W], roof[LOOSE_W], tex[LOOSE_TEX]; LooseView view; } Loose;
#define LOOSE ((Loose *)((u8 *)ol_buf + 2 * 8272 + 256))
_Static_assert(sizeof(Kit) == 8272 && 2 * 8272 + 256 + sizeof(Loose) <= 38400 + (sizeof(void *) == 4 ? 0 : 4096), "loose.inc: ol_buf");
static const u16 loose_tex[5] __attribute__((section(".romconst"))) = { 0, 1024, 2048, 4096, 4736 };
EWRAM_BSS int loose_on;                             /* which hang: bits LP_..; bits 8, 9: the rear, front bumper by its right end (the left one is down) */
EWRAM_BSS static struct { s16 a[8], v[8]; u32 dice; int age; } swing;      /* how far open and how fast, 1/16 of 1/4096 turn; 6, 7: the bumpers, out from the car */
CAR_ROM static const s16 *loose_at(int set) { return (const s16 *)(parts_data + ((const u32 *)parts_data)[set]); }
/* the picture under way. kept: this half of ol_buf is ours; now: the finished one (0, 1); set, paint, have: whose parts are unpacked, which; aim: the view wanted */
EWRAM_BSS static struct { u8 kept, now, set, paint, have, step, n, age; s16 x, x0, x1, pad; u32 aim, key, angles; int on, far; } loose_job;
CAR_ROM void loose_lost(void) { loose_job.kept = 0; }

CAR_ROM static void loose_tear(int set, int part, int left)
{
    if (!((const u32 *)parts_data)[set]) return;
    const int k = part > LP_RIGHT ? part - 1 : part == LP_RIGHT ? LP_LEFT : part;
    if (loose_on >> part & 1 || !loose_at(set)[k * 5 + 4]) return;
    loose_on |= 1 << part;
    if (part >= LP_REAR) loose_on = (loose_on & ~(256 << (part - LP_REAR))) | (left ? 256 << (part - LP_REAR) : 0);
    swing.a[part] = 0; swing.v[part] = part >= LP_REAR ? 150 : 1500;      /* flies open */
    if (part >= LP_REAR) { swing.a[part + 2] = 0; swing.v[part + 2] = 250; }
    if (!swing.dice) swing.dice = 77;
}
/* as it was saved (dent_where) */
CAR_ROM void loose_set(int set, int hurt)
{
    loose_on = 0;
    const int rear = (hurt >> 8 & 3) != 2, front = !(hurt & 1024);
    for (int i = 0; i < 4; i++) if (hurt >> (11 + i) & 1) loose_tear(set, LP_LEFT + i, i == 2 ? rear : front);
    if ((hurt & 3) == 3) loose_tear(set, LP_BOOT, 0);
    if ((hurt >> 2 & 3) == 3) loose_tear(set, LP_BONNET, 0);
    for (int i = 0; i < 8; i++) swing.v[i] = 0;
}
/* a knock on side (0 rear, 1 front, 2 left, 3 right) at (x, y), 1/256 m */
CAR_ROM static void loose_knock(int set, int side, int x, int y, int deep)
{
    if (!((const u32 *)parts_data)[set]) return;
    const s16 *at = loose_at(set);
    if (!side) { if (deep >= 32) loose_tear(set, LP_REAR, y > 0); if (deep >= 70) loose_tear(set, LP_BOOT, 0); }
    else if (side == 1) { if (deep >= 45) loose_tear(set, LP_FRONT, y > 0); if (deep >= 70) loose_tear(set, LP_BONNET, 0); }
    else if (deep >= 32 && x < at[10] + 200 && x > at[11] - 200) loose_tear(set, side == 2 ? LP_LEFT : LP_RIGHT, 0);
}
/* one turn of the game. v: m/s; ahead, left: how it speeds up that way, 1/16 m/s^2 */
#define DEG(d) ((d) * 182)
CAR_ROM void loose_move(int v, int ahead, int left)
{
    if (!(loose_on & 63)) return;
    v = iabs(v); ahead = dent_clamp(ahead, -160, 160); left = dent_clamp(left, -160, 160);
    swing.age++;
    for (int i = 0; i < 8; i++) {
        const int part = i > 5 ? i - 2 : i;
        if (!(loose_on >> part & 1)) continue;
        int to, lo, hi, k, damp, shake = v;
        if (i == LP_BONNET) { to = DEG(14) + DEG(v) * 5 / 4; if (to > DEG(33)) to = DEG(33); to -= ahead * 30; lo = DEG(7); hi = DEG(44); k = 26; damp = 22; shake = v * 3; }      /* the wind gets under it */
        else if (i == LP_BOOT) { to = DEG(58) - DEG(v) / 2 + ahead * 40; lo = DEG(24); hi = DEG(76); k = 24; damp = 20; shake = v * 2; }
        else if (i < LP_REAR) { to = DEG(36) - DEG(v) / 4 - ahead * 60 + (i == LP_LEFT ? -left : left) * 50; lo = DEG(6); hi = DEG(78); k = 22; damp = 16; shake = v * 2; }
        else if (i < 6) { to = DEG(9); lo = DEG(2); hi = DEG(12); k = 60; damp = 18; }      /* (to the ground: loose_bumper) */
        else { to = DEG(5) + (loose_on >> (i + 2) & 1 ? -left : left) * 9; lo = DEG(1); hi = DEG(15); k = 40; damp = 24; }
        swing.dice = swing.dice * 1664525 + 1013904223;
        int s = swing.v[i], a = swing.a[i];
        s += ((to - a) * k >> 8) - (s * damp >> 8);
        if (v > 2) s += ((int)(swing.dice >> 24) - 128) * (shake > 90 ? 90 : shake) >> 6;
        if (v > 4 && !(swing.dice >> 16 & 15)) s += (swing.dice >> 12 & 1 ? 1 : -1) * (i >= LP_REAR && i < 6 ? 300 : 420);      /* a bump in the road */
        a += s;
        if (a < lo) { a = lo; if (s < 0) s = -s * 3 >> 3; }
        if (a > hi) { a = hi; if (s > 0) s = -s * 3 >> 3; }
        if (v < 2 && iabs(s) < 24 && iabs(to - a) < 200) s = 0;
        swing.v[i] = (s16)s; swing.a[i] = (s16)a;
    }
}
/* the pictures of one part, in the colours of this paint */
CAR_ROM static void loose_unpack(int set, int k, int paint)
{
    const u8 *p = (const u8 *)loose_at(set) + ((const u16 *)loose_at(set))[25 + k], *ramp = mod_data + CAR_NSETS * CAR_SET_FRAMES * 4 + (paint - 1) * 256;
    const int soot = paint == 15; if (soot) paint = 0;
    u8 *d = LOOSE->tex + loose_tex[k], *const end = d + (k == 2 ? 2048 : k > 2 ? 640 : 1024);
    #define LOOSE_COLOUR(b) ((b) ? paint && (b) & 128 ? ramp[((b) & 127) + 103] : ((b) & 127) + 103 : 0)
    while (d < end) {
        int n = *p++;
        if (n < 128) do { const int b = *p++, c = LOOSE_COLOUR(b); *d++ = soot ? HULL_BURNT[c] : (u8)c; } while (n--);
        else { const u8 *s = d - *p++ - 1; n -= 125; do *d++ = *s++; while (--n); }
    }
}
DENT_ARM static LoosePt loose_pt(const LooseView *k, int x, int y, int z, int u, int v, int *away)
{
    y *= k->flip;
    const int t = (x * k->cs + y * k->sn) >> 10, r = (x * k->sn - y * k->cs) >> 10, near = (1 << 20) / (1024 + (t * k->kf >> 10));
    *away += t;
    return (LoosePt){ (s16)((r * near >> 10) * 1886 >> 10), (s16)((((576 - z) * near >> 10) - 576) * 1886 >> 10), (s16)u, (s16)v };
}
/* how far the crash has pushed the metal at this place, 1/256 m: what hangs there goes with it */
CAR_ROM static P3 loose_bent(int set, P3 p)
{
    int hl, hw, hh; dent_size(set, &hl, &hw, &hh);
    const int fx = dent_clamp((p.x + hl) * ((DENT_X - 1) * 32768 / hl) >> 8, 0, (DENT_X - 1) * 256 - 1), gx = fx >> 8, y = dent_clamp(((p.y + hw) * (DENT_Y - 1) + hw) / (2 * hw), 0, DENT_Y - 1), z = dent_clamp((p.z * 3 + hh / 2) / hh, 0, 2);
    const u32 a = ((const u32 *)dent_grid[gx])[y * DENT_Z + z], b = ((const u32 *)dent_grid[gx + 1])[y * DENT_Z + z]; const int f = fx & 255;
    #define LOOSE_MIX(s) ((((int)(a >> s & 255) - 128) * (256 - f) + ((int)(b >> s & 255) - 128) * f) >> 7)
    return (P3){ LOOSE_MIX(0), LOOSE_MIX(8), LOOSE_MIX(16) };
}
DENT_ARM static void loose_quad(LooseView *k, const P3 *p, int u0, int u1, int v0, int v1, const u8 *tex, const u8 *other, int tall, int behind)
{
    LooseQuad *q = &k->q[k->n++];
    const int us[4] = { u0, u1, u1, u0 }, vs[4] = { v0, v0, v1, v1 };
    q->away = 0; q->tex = tex; q->other = other; q->tall = (u8)tall; q->behind = (u8)behind; q->done = 0;
    for (int i = 0; i < 4; i++) {
        const P3 b = tex ? k->by : loose_bent(k->set, p[i]);                     /* (a hole: every corner for itself) */
        q->p[i] = loose_pt(k, p[i].x + b.x, p[i].y + b.y, p[i].z + b.z, us[i] * 16, vs[i] * 16, &q->away);
    }
    q->flat = q->p[0].x == q->p[3].x && q->p[1].x == q->p[2].x && u0 != u1;
}
/* part `part`, open by a (as in swing); a < 0: shut, where the hole is */
DENT_ARM static void loose_part(LooseView *k, int part, int a, int out)
{
    const s16 *at = loose_at(k->set) + (part > LP_RIGHT ? part - 1 : part == LP_RIGHT ? LP_LEFT : part) * 5;
    const int cs = k->cs, sn = k->sn, shut = a < 0;
    if (shut) a = 0;
    a >>= 4;
    if (part <= LP_BOOT) {                                                       /* hinged across the car */
        const u8 *tex = LOOSE->tex + loose_tex[part]; const int sg = part == LP_BONNET ? 1 : -1, dx = at[2] - at[0], dz = at[3] - at[1], half = at[4];
        k->by = loose_bent(k->set, (P3){ at[0], 0, at[1] });
        int x = at[0], z = at[1]; P3 p[4] = { { x, half, z }, { x, -half, z } };
        const int top = (part == LP_BONNET) == (k->flip > 0);                    /* (mirrored, it turns the other way round) */
        const int fold = shut ? 0 : part == LP_BONNET ? 190 : 0, twist = shut ? 0 : (a - 300) >> 5;
        for (int i = 1; i >= 0; i--) {                                           /* in two pieces: a bonnet folds in the middle */
            const int b = a + (i ? fold : -fold), c = icos(b), s = isin(b);
            x += (dx * c - sg * dz * s) >> 15; z += (dz * c + sg * dx * s) >> 15;
            p[2] = p[1]; p[3] = p[0];
            p[0] = (P3){ x, half, z + twist * (2 - i) }; p[1] = (P3){ x, -half, z - twist * (2 - i) };
            loose_quad(k, p, 0, 32, i * 8, i * 8 + 8, tex + (top ? 0 : 512), tex + (top ? 512 : 0), 4, sg * cs > 150);
        }
    } else if (part <= LP_RIGHT) {
        const u8 *tex = LOOSE->tex + loose_tex[2]; const int m = part == LP_LEFT ? 1 : -1, len = at[0] - at[1], c = icos(a), s = isin(a);
        k->by = loose_bent(k->set, (P3){ at[0], m * at[4], (at[2] + at[3]) / 2 });
        const int x = at[0] - (len * c >> 14), y = at[4] + (len * s >> 14), sag = shut ? 0 : 14;
        const int left = m * k->flip > 0;                                        /* as it is in the picture */
        /* an open door is outside the car's side: in front of the body if the camera looks at that side, else the body hides it (the camera is 2^20 / kf away) */
        const int behind = ((left ? -sn : sn) << 10) < at[4] * k->kf, in = behind ? 100 : 0;      /* and then it goes on behind the body: no gap between the two */
        const P3 p[4] = { { at[0], m * (at[4] - in), at[2] }, { x, m * y, at[2] - sag }, { x, m * y, at[3] - sag }, { at[0], m * (at[4] - in), at[3] } };
        loose_quad(k, p, 0, 32, 0, 32, tex + (left ? 0 : 1024), tex + (left ? 1024 : 0), 5, behind);
    } else {
        const int front = part == LP_FRONT, sg = front ? 1 : -1, f = loose_on >> (8 + front) & 1 ? 1 : -1, half = at[4], wide = at[1];      /* f: the end that is down */
        k->by = loose_bent(k->set, (P3){ at[0], -f * half * 3 / 4, at[2] });
        const u8 *tex = LOOSE->tex + loose_tex[3 + front]; const int behind = sg * cs > 100;
        int low = shut ? 0 : isin(a); const int most = (at[3] - 6) * 16384 / (2 * half); if (low > most) low = most < 0 ? 0 : most;      /* no deeper than the ground */
        const int o = shut ? 0 : isin(out >> 4); P3 e[3][2];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) {                 /* the end that holds, the middle, the other end */
            const int d = half * i;
            e[i][j] = (P3){ at[0] + sg * (d * o >> 14), f * (d - half), at[2 + j] - (d * low >> 14) - (i == 1 && !shut ? 5 : 0) };
        }
        for (int i = 0; i < 2; i++) {
            const P3 p[4] = { e[i][0], e[i + 1][0], e[i + 1][1], e[i][1] };
            loose_quad(k, p, 32 + sg * f * 32 * (i - 1), 32 + sg * f * 32 * i, 0, 8, tex, tex, 3, behind);
        }
        for (int i = 0; i < 3; i += 2) {                                         /* round the corners */
            P3 p[4] = { e[i][0], e[i][0], e[i][1], e[i][1] };
            p[1].x -= sg * wide; p[2].x -= sg * wide; if (i) { p[1].y += f * (wide * o >> 14); p[2].y = p[1].y; }
            loose_quad(k, p, 0, 16, 0, 8, tex + 512, tex + 512, 3, behind);
        }
    }
}
#ifdef HOST
static void loose_run(u8 *d, int n, const u8 *tex, u32 u, u32 v, int du, int dv, int tall)      /* two rows of a colour: the lids' pictures are drawn about twice as large */
{
    #define LOOSE_AT tex[(u >> 16) << tall | v >> 16]
    if ((unsigned long)d & 1) { const int c = LOOSE_AT; if (c) *d = (u8)c; d++; u += du; v += dv; n--; }
    for (; n > 1; n -= 2, d += 2, u += 2 * du, v += 2 * dv) { const int c = LOOSE_AT; if (c) d[0] = d[1] = (u8)c; }
    if (n) { const int c = LOOSE_AT; if (c) *d = (u8)c; }
}
static void loose_col(u8 *d, int n, const u8 *src, u32 v, int dv) { do { const int c = src[v >> 16]; if (c) *d = (u8)c; d++; v += dv; } while (--n); }
#else
void loose_run(u8 *d, int n, const u8 *tex, u32 u, u32 v, int du, int dv, int tall), loose_col(u8 *d, int n, const u8 *src, u32 v, int dv);      /* warp.s */
#endif
/* a panel whose sides stand upright (doors, bumpers), from column x0 to x1: each column is one of its picture's */
DENT_ARM static void loose_flat(const LooseQuad *q, const u8 *tex, const u32 *col, u8 *to, const u8 *roof, int x0, int x1)
{
    const LoosePt *a = &q->p[0], *b = &q->p[1], *a2 = &q->p[3], *b2 = &q->p[2];
    if (a->x > b->x) { const LoosePt *t = a; a = b; b = t; t = a2; a2 = b2; b2 = t; }
    const int w = b->x - a->x, per = (1 << 20) / (w < 1 ? 1 : w), tall = q->tall;      /* 2^24 / w: one pixel's share, 1/65536 */
    const int du = (b->u - a->u) * (per >> 4), d1 = (b->y - a->y) * (per >> 4) >> 4, d2 = (b2->y - a2->y) * (per >> 4) >> 4;      /* 1/4096 */
    const int in = x0 * 16 + 8 - a->x; int u = a->u * 4096 + (du >> 4) * in, y1 = a->y * 256 + (d1 * in >> 4), y2 = a2->y * 256 + (d2 * in >> 4);
    const int most = ((tex == LOOSE->tex + loose_tex[3] || tex == LOOSE->tex + loose_tex[4] ? 64 : tall == 3 ? 16 : 32) << 16) - 1;
    const u16 *recip = (const u16 *)(dent_data + CAR_NSETS * 4 + 6 * 256);          /* 2^19 / n */
    for (int x = x0 + LOOSE_X; x < x1 + LOOSE_X; x++, u += du, y1 += d1, y2 += d2) {
        int r0 = (y1 + 2047) >> 12, r1 = (y2 + 2047) >> 12, len = (y2 - y1) >> 8;
        const u32 k = col[x]; const int top = (int)(k >> 16 & 255) - LOOSE_Y; int end = (int)(k >> 24) - LOOSE_Y;
        if (q->behind && roof[x] - LOOSE_Y < end) end = roof[x] - LOOSE_Y;
        if (r0 < top) r0 = top;
        if (r1 > end) r1 = end;
        if (r0 >= r1 || len < 9) continue;
        int dv = (len > 1020 ? recip[len >> 1 > 1020 ? 1020 : len >> 1] >> 1 : recip[len]) << (tall + 1); dv -= dv >> 9;
        const int v = ((r0 * 4096 + 2048 - y1) >> 4) * (dv >> 8), uu = u < 0 ? 0 : u > most ? most : u;
        if (q->behind && tall == 5) {                                            /* its window slopes at the front: glass there too, else you see through between door and roof */
            u8 *o = to + (k & 0xffff) + (r0 - top), *const e = o + (r1 - r0); const int glass = tex[24 << 5 | 7];
            *o++ = tex[31 << 5 | 4]; while (o < e) *o++ = (u8)glass;
        }
        loose_col(to + (k & 0xffff) + (r0 - top), r1 - r0, tex + (uu >> 16 << tall), (u32)(v < 0 ? 0 : v), dv);
    }
}
static inline __attribute__((always_inline)) int loose_per(int num, int den)      /* num * 65536 / den */
{
    int k = 10; while (iabs(num) >> (30 - k)) k--;
    return ((num << k) / den) << (16 - k);
}
/* one triangle of a lid, set up; then some columns at a time */
EWRAM_BSS static struct { int x, xm, x1, l, m, sl, s0, s1, m1, u, v, ux, uy, vx, vy, over; } loose_t;
DENT_ARM static int loose_tri(const LoosePt *a, const LoosePt *b, const LoosePt *c)
{
    const LoosePt *t;
    if (b->x < a->x) { t = a; a = b; b = t; }
    if (c->x < a->x) { t = a; a = c; c = t; }
    if (c->x < b->x) { t = b; b = c; c = t; }
    const int bx = b->x - a->x, by = b->y - a->y, cx = c->x - a->x, cy = c->y - a->y, d = bx * cy - cx * by;
    if (iabs(d) < 768) return 0;
    const int bu = b->u - a->u, bv = b->v - a->v, cu = c->u - a->u, cv = c->v - a->v;
    const int uy = loose_per(bx * cu - cx * bu, d), vy = loose_per(bx * cv - cx * bv, d), ux = loose_per(bu * cy - cu * by, d), vx = loose_per(bv * cy - cv * by, d);
    loose_t.uy = uy; loose_t.vy = vy; loose_t.ux = ux; loose_t.vx = vx; loose_t.over = d > 0;      /* over: the long edge is the lower one */
    loose_t.sl = (cy * 4096) / (cx ? cx : 1); loose_t.s0 = bx ? (by * 4096) / bx : 0; loose_t.s1 = c->x > b->x ? ((c->y - b->y) * 4096) / (c->x - b->x) : 0;      /* 1/4096 pixel a pixel */
    int x = (a->x + 7) >> 4; loose_t.x1 = (c->x + 7) >> 4; loose_t.xm = (b->x + 7) >> 4;
    if (x < -LOOSE_X) x = -LOOSE_X;
    if (loose_t.x1 > LOOSE_W - LOOSE_X) loose_t.x1 = LOOSE_W - LOOSE_X;
    const int in = x * 16 + 8 - a->x;
    loose_t.x = x; loose_t.l = a->y * 256 + (in * loose_t.sl >> 4); loose_t.m = a->y * 256 + (in * loose_t.s0 >> 4);
    { const int xb = x > loose_t.xm ? x : loose_t.xm; loose_t.m1 = b->y * 256 + ((xb * 16 + 8 - b->x) * loose_t.s1 >> 4); if (x >= loose_t.xm) loose_t.m = loose_t.m1; }
    loose_t.u = a->u * 4096 + (ux >> 4) * in + (uy >> 4) * (8 - a->y); loose_t.v = a->v * 4096 + (vx >> 4) * in + (vy >> 4) * (8 - a->y);      /* at row 0 */
    return 1;
}
DENT_ARM static int loose_tri_go(const u8 *tex, int tall, const u32 *col, u8 *to, int cut, const u8 *roof, int n)
{
    const int umax = (32 << 16) - 1, vmax = (1 << tall << 16) - 1, over = loose_t.over, ux = loose_t.ux, vx = loose_t.vx, sl = loose_t.sl;
    int x = loose_t.x, l = loose_t.l, m = loose_t.m, u0 = loose_t.u, v0 = loose_t.v, du = loose_t.uy, dv = loose_t.vy;
    for (; x < loose_t.x1 && n; x++, n--, l += sl, u0 += ux, v0 += vx) {
        if (x == loose_t.xm) m = loose_t.m1;
        int y0 = ((over ? m : l) + 2047) >> 12, y1 = ((over ? l : m) + 2047) >> 12;
        m += x < loose_t.xm ? loose_t.s0 : loose_t.s1;
        const u32 k = col[x + LOOSE_X]; const int top = (int)(k >> 16 & 255) - LOOSE_Y; int end = (int)(k >> 24) - LOOSE_Y;
        if (cut && roof[x + LOOSE_X] - LOOSE_Y < end) end = roof[x + LOOSE_X] - LOOSE_Y;
        if (y0 < top) y0 = top;
        if (y1 > end) y1 = end;
        if (y0 >= y1) continue;
        n -= (y1 - y0) >> 4; if (n < 1) n = 1;
        const int rows = y1 - y0; int u = u0 + du * y0, v = v0 + dv * y0, ue = u + du * (rows - 1), ve = v + dv * (rows - 1), eu = du, ev = dv;      /* never a colour from outside the part's picture */
        if (ue < u) { if (ue < 0) u -= ue; } else if (ue > umax) u -= ue - umax;      /* (a little over at the edges: moved back in) */
        if (ve < v) { if (ve < 0) v -= ve; } else if (ve > vmax) v -= ve - vmax;
        if ((u32)u > (u32)umax) { u = u < 0 ? 0 : umax; if (ue < 0 || ue > umax || ue < u != eu < 0) eu = 0; }
        if ((u32)v > (u32)vmax) { v = v < 0 ? 0 : vmax; if (ve < 0 || ve > vmax || ve < v != ev < 0) ev = 0; }
        if ((u32)(u + eu * (rows - 1)) > (u32)umax) eu = 0;
        if ((u32)(v + ev * (rows - 1)) > (u32)vmax) ev = 0;
        loose_run(to + (k & 0xffff) + (y0 - top), rows, tex, (u32)u, (u32)v, eu, ev, tall);
    }
    loose_t.x = x; loose_t.l = l; loose_t.m = m; loose_t.u = u0; loose_t.v = v0;
    return x < loose_t.x1;
}
CAR_ROM static void loose_view(LooseView *k, int id, int mirror)
{
    const int i = id % CAR_SET_FRAMES % 33; k->set = id / CAR_SET_FRAMES; k->n = 0;
    k->cs = icos(i * 64) >> 4; k->sn = -isin(i * 64) >> 4; k->flip = mirror ? -1 : 1;
    k->kf = (1 << 20) / (*(const u16 *)(dent_data + ((const u32 *)dent_data)[k->set]) + (id % CAR_SET_FRAMES >= 33 ? 640 : 0));      /* (the medium pictures are taken from 2.5 m farther away: tools/car_camera.py) */
}
EWRAM_BSS int loose_hide;                                     /* the door somebody is getting in at: LP_LEFT or LP_RIGHT (getin.inc draws that one), 0 none */
/* where part `part` came off, the car is dark inside: into the bent picture just made (dent_work), if that side is seen. 0: no more parts */
DENT_ARM static int loose_hole(int part)
{
    EWRAM_BSS static union { LooseQuad align; u8 mem[__builtin_offsetof(LooseView, q) + 2 * sizeof(LooseQuad)]; } room;      /* (not on the stack: 300 bytes are left there) */
    LooseView *const v = (LooseView *)(void *)&room;
    const DentJob *j = &dent_job; const int id = j->id, set = id / CAR_SET_FRAMES;
    if (!((const u32 *)parts_data)[set]) return 0;
    while (part < LP_N && !(loose_on >> part & 1)) part++;
    if (part >= LP_N) return 0;
    dent_end.q = 64 + part + 1;
    const SprFrame *f = &spr_frames[id];
    v->cs = j->view.cs; v->sn = j->view.sn; v->flip = j->view.sny != j->view.sn ? -1 : 1; v->kf = j->view.kf; v->set = set; v->n = 0;
    const s16 *at = loose_at(set) + (part > LP_RIGHT ? part - 1 : part == LP_RIGHT ? LP_LEFT : part) * 5;
    P3 p[4];
    #define HOLE() loose_quad(v, p, 0, 0, 0, 0, 0, 0, 0, 0)
    if (part <= LP_BOOT) {
        if ((part == LP_BONNET ? -v->cs : v->cs) < 200) return 1;
        p[0] = (P3){ at[2], at[4], at[3] }; p[1] = (P3){ at[2], -at[4], at[3] }; p[2] = (P3){ at[0], -at[4], at[1] }; p[3] = (P3){ at[0], at[4], at[1] }; HOLE();
    } else if (part <= LP_RIGHT) {
        const int m = part == LP_LEFT ? 1 : -1, y = m * at[4], waist = at[2] - 110, len = at[0] - at[1];
        if ((m * v->flip > 0 ? -v->sn : v->sn) < 150) return 1;
        p[0] = (P3){ at[0], y, waist }; p[1] = (P3){ at[1], y, waist }; p[2] = (P3){ at[1], y, at[3] }; p[3] = (P3){ at[0], y, at[3] }; HOLE();
        p[3] = p[0]; p[2] = p[1]; p[0] = (P3){ at[0] - len * 7 / 16, y - m * 30, at[2] }; p[1] = (P3){ at[1], y - m * 30, at[2] }; HOLE();      /* its window */
    } else {
        if ((part == LP_FRONT ? -v->cs : v->cs) < 150) return 1;
        p[0] = (P3){ at[0], at[4] - 16, at[2] + 14 }; p[1] = (P3){ at[0], 16 - at[4], at[2] + 14 }; p[2] = (P3){ at[0], 16 - at[4], at[3] }; p[3] = (P3){ at[0], at[4] - 16, at[3] }; HOLE();
    }
    const int ax = (f->upx << 12) / 139, ay = (139 << 8) / f->upx;      /* their pixels are 139/4096 m */
    const u8 *const dark = j->shades;
    for (int n = 0; n < v->n; n++) {
        struct { int x0, x1, y, step; } e[4]; int most = -999, least = 999;
        for (int i = 0, o = 3; i < 4; o = i++) {
            const LoosePt *a = &v->q[n].p[i], *b = &v->q[n].p[o]; if (a->x > b->x) { const LoosePt *t = a; a = b; b = t; }
            e[i].x0 = (a->x + 7) >> 4; e[i].x1 = (b->x + 7) >> 4; e[i].step = b->x > a->x ? ((b->y - a->y) * 4096) / (b->x - a->x) : 0; e[i].y = a->y * 256 + ((8 - a->x) * e[i].step >> 4);
            if (e[i].x0 < least) least = e[i].x0;
            if (e[i].x1 > most) most = e[i].x1;
        }
        for (int x = 0; x < j->w; x++) {
            const int u = (2 * (x + f->ox) + 1) * ax >> 13; int a = 999, b = -999;
            if (u < least || u >= most) continue;
            for (int i = 0; i < 4; i++) if (u >= e[i].x0 && u < e[i].x1) { const int y = (e[i].y + u * e[i].step + 2047) >> 12; if (y < a) a = y; if (y > b) b = y; }
            a = (a * ay + 128 >> 8) - f->oy; b = (b * ay + 128 >> 8) - f->oy;
            if (a < 0) a = 0;
            if (b > j->h) b = j->h;
            u8 *o = j->out + x * j->h + a; const int tall = b - a, beam = u > least + 4 && u < most - 4 ? j->tall ? 4 : 3 : 0;
            for (int y = 0; y < tall; y++, o++) {
                static const u8 bay[16] __attribute__((section(".romconst"))) = { 119, 139, 128, 190, 119, 148, 139, 119, 190, 128, 119, 139, 114, 119, 128, 190 };      /* an engine, more or less */
                if (!*o || *o == 223) continue;
                *o = part >= LP_REAR ? beam && y >= tall * 3 >> 3 && y < (tall * 3 >> 3) + beam ? y == tall * 3 >> 3 ? 210 : 132 : dark[dark[*o]]      /* the body behind it, in its shade, and the steel beam */
                   : part == LP_BONNET ? bay[((x * 3 >> 4) * 7 + (y * 3 >> 3) * 5) & 15]
                   : part > LP_BOOT && !n && y > tall >> 2 && y < tall - (tall >> 2) && (y > tall >> 1 || (x >> 3 & 1)) ? 139 : 119;      /* seats */
            }
        }
    }
    return 1;
}
/* A new picture of all that hangs, in small steps: when the game waits for the screen (idle_work), or at once (all). 0: nothing to do */
enum { LS_NONE, LS_PARTS, LS_ROWS, LS_ROOF, LS_COLS, LS_CLEAR, LS_DRAW };
DENT_ARM static int loose_step(void)
{
    Loose *o = LOOSE; LooseView *k = &o->view; LooseBuf *b = &o->buf[loose_job.now ^ 1]; u8 *const top = o->top, *const end = o->end, *const roof = o->roof;
    switch (loose_job.step) {
    case LS_NONE: {
        if (!(loose_on & 63) || !loose_job.aim) return 0;
        const int id = DENT_ID(loose_job.aim), set = id / CAR_SET_FRAMES, paint = loose_job.aim & 15;
        if (!((const u32 *)parts_data)[set]) return 0;
        const int on = loose_on & 63 & ~(loose_hide ? 1 << loose_hide : 0);
        u32 angles = (u32)loose_on & 768;
        for (int i = 0; i < 8; i++) if (on >> (i > 5 ? i - 2 : i) & 1) angles = angles * 61 + (u32)(swing.a[i] >> 9) + 1;
        angles = angles << 6 | (u32)on;
        if (!loose_job.kept || loose_job.set != set || loose_job.paint != paint) { loose_job.kept = 1; loose_job.set = (u8)set; loose_job.paint = (u8)paint; loose_job.have = 0; o->buf[0].key = o->buf[1].key = 0; }
        if (o->buf[loose_job.now].key == loose_job.aim && o->buf[loose_job.now].angles == angles) { loose_job.age = 0; return 0; }
        for (int i = 0; i < 5; i++) if ((i < 2 ? on >> i & 1 : i == 2 ? on >> 2 & 3 : on >> (i + 1) & 1) && !(loose_job.have >> i & 1)) { loose_unpack(set, i, paint); loose_job.have |= (u8)(1 << i); return 1; }
        loose_job.key = loose_job.aim; loose_job.angles = angles; loose_job.on = on; loose_job.n = 0; loose_job.step = LS_PARTS; b->key = 0;
        loose_view(k, id, loose_job.aim >> 30 & 1);
        for (u32 *p = (u32 *)(void *)top, *e = p + LOOSE_W / 4; p < e; p++) { p[0] = 0xffffffff; p[LOOSE_W / 4] = 0; }
        loose_job.x0 = LOOSE_W; loose_job.x1 = 0;
        return 1; }
    case LS_PARTS: {
        int i = loose_job.n; while (i < LP_N && !(loose_job.on >> i & 1)) i++;
        if (i < LP_N) {                                                          /* (a bumper right behind the car is never seen) */
            if (!(i == LP_FRONT && k->cs > 800) && !(i == LP_REAR && k->cs < -800)) loose_part(k, i, swing.a[i], i >= LP_REAR ? swing.a[i + 2] : 0);
            loose_job.n = (u8)(i + 1); return 1; }
        loose_job.n = 0; loose_job.step = LS_ROWS; return 1; }
    case LS_ROWS: {                                                              /* how high each column is */
        if (loose_job.n >= k->n) { loose_job.n = 0; loose_job.step = LS_ROOF; loose_job.x = loose_job.x0; return 1; }
        const LooseQuad *q = &k->q[loose_job.n++];
        for (int i = 0, j = 3; i < 4; j = i++) {
            const LoosePt *a = &q->p[i], *c = &q->p[j]; if (a->x > c->x) { const LoosePt *t = a; a = c; c = t; }
            int x0 = (a->x + 7) >> 4, x1 = (c->x + 7) >> 4; if (x0 >= x1) continue;
            const int step = ((c->y - a->y) * 4096) / (c->x - a->x); int y = a->y * 256 + ((x0 * 16 + 8 - a->x) * step >> 4) + LOOSE_Y * 4096 + 2047;
            x0 += LOOSE_X; x1 += LOOSE_X;
            if (x0 < 0) { y -= x0 * step; x0 = 0; }
            if (x1 > LOOSE_W) x1 = LOOSE_W;
            if (x0 < loose_job.x0) loose_job.x0 = (s16)x0;
            if (x1 > loose_job.x1) loose_job.x1 = (s16)x1;
            for (int x = x0; x < x1; x++, y += step) { int r = y >> 12; if (r < 0) r = 0; if (r > LOOSE_H) r = LOOSE_H; if (r < top[x]) top[x] = (u8)r; if (r > end[x]) end[x] = (u8)r; }
        }
        return 1; }
    case LS_ROOF: {                                                              /* the car's outline from above: what is behind it shows over that */
        int cut = 0; for (int i = 0; i < k->n; i++) cut |= k->q[i].behind;
        const int id = DENT_ID(loose_job.key), slot = car_find(loose_job.key); int x = loose_job.x, to = x + 16; if (to > loose_job.x1) to = loose_job.x1;
        if (!cut || slot < 0) { if (cut) for (; x < loose_job.x1; x++) roof[x] = 0; to = loose_job.x1; }
        else {
            const SprFrame *f = &spr_frames[id]; const u32 *c = (const u32 *)(car_arena + car_slot[slot].at); const u8 *pix = (const u8 *)(c + f->w);
            const int ax = (139 << 12) / f->upx, ay = (f->upx << 8) / 139;                 /* their pixels are 139/4096 m */
            for (; x < to; x++) {
                roof[x] = 255;
                const int w = (((2 * (x - LOOSE_X) + 1) * ax) >> 13) - f->ox;
                if (w < 0 || w >= f->w || top[x] >= end[x]) continue;
                const u32 m = c[w]; int y = m >> 16 & 255; const int e = m >> 24; const u8 *p = pix + (m & 0xffff);
                for (int n, yy = y;;) {                                          /* (a mirror that sticks out is not the body: an open door goes in front of it) */
                    while (yy < e && (!*p || *p == 223)) yy++, p++;
                    y = yy; n = 0;
                    while (yy < e && *p && *p != 223) yy++, p++, n++;
                    if (yy >= e || n * 5 > f->h) { if (n * 5 <= f->h && y * 2 < f->h) y = e; break; }
                }
                if (y < e) roof[x] = (u8)dent_clamp(((y + f->oy) * ay + 128 >> 8) + LOOSE_Y, 0, 255);
            }
        }
        loose_job.x = (s16)to; if (to >= loose_job.x1) { loose_job.step = LS_COLS; loose_job.n = 0; }
        return 1; }
    case LS_COLS: {                                                              /* a column's rows cover both neighbours' (tools/make_pack.py) */
        u32 *col = b->col, at = (u32)loose_job.far; int x0 = loose_job.x0 - 1, x1 = loose_job.x1 + 1; if (x0 < 0) x0 = 0; if (x1 > LOOSE_W) x1 = LOOSE_W;
        int x = loose_job.n;
        b->x0 = (s16)x0; b->x1 = (s16)x1;
        if (!x) { for (; x < x0; x++) col[x] = 255 << 16; for (int i = x1; i < LOOSE_W; i++) col[i] = 255 << 16; at = 0; }
        const int to = x + 32 < x1 ? x + 32 : x1;
        int pa = x ? top[x - 1] : 255, pb = x ? end[x - 1] : 0, a = top[x], c = end[x];
        for (; x < to; x++) {
            const int na = x < LOOSE_W - 1 ? top[x + 1] : 255, nb = x < LOOSE_W - 1 ? end[x + 1] : 0; int t = a < na ? a : na, e = c > nb ? c : nb;
            if (pa < t) t = pa;
            if (pb > e) e = pb;
            pa = a; pb = c; a = na; c = nb;
            if (t >= e || at + (u32)(e - t) + 16 > LOOSE_PIX) { col[x] = 255 << 16; continue; }
            col[x] = at | (u32)t << 16 | (u32)e << 24; at += (u32)(e - t);
        }
        loose_job.far = (int)at; loose_job.n = (u8)x;
        if (x >= x1) { loose_job.step = LS_CLEAR; loose_job.x = 0; }
        return 1; }
    case LS_CLEAR: {
        u32 *p = (u32 *)(void *)(b->pix + loose_job.x), *e = p + 320, *const last = (u32 *)(void *)(b->pix + ((loose_job.far + 3) & ~3)); if (e > last) e = last;
        for (; p < e; p += 4) p[0] = p[1] = p[2] = p[3] = 0;
        loose_job.x += 1280;
        if (loose_job.x >= loose_job.far) { loose_job.far = -1; loose_job.step = LS_DRAW; }
        return 1; }
    default: {
        if (loose_job.far < 0) {                                                 /* the furthest first */
            int far = -1; for (int i = 0; i < k->n; i++) if (!k->q[i].done && (far < 0 || k->q[i].away > k->q[far].away)) far = i;
            if (far < 0) { b->key = loose_job.key; b->angles = loose_job.angles; loose_job.now ^= 1; loose_job.step = LS_NONE; loose_job.age = 0; return 1; }
            const LoosePt *p = k->q[far].p; loose_job.far = far; loose_job.x = (s16)(((p[0].x < p[1].x ? p[0].x : p[1].x) + 7) >> 4);
            if (loose_job.x < -LOOSE_X) loose_job.x = -LOOSE_X;
            loose_job.n = 0;
        }
        LooseQuad *q = &k->q[loose_job.far]; const LoosePt *p = q->p;
        const u8 *tex = (p[1].x - p[0].x) * (p[3].y - p[0].y) - (p[3].x - p[0].x) * (p[1].y - p[0].y) > 0 ? q->tex : q->other;
        if (q->flat) {
            int x1 = ((p[0].x > p[1].x ? p[0].x : p[1].x) + 7) >> 4, to = loose_job.x + 8; if (x1 > LOOSE_W - LOOSE_X) x1 = LOOSE_W - LOOSE_X; if (to > x1) to = x1;
            if (loose_job.x < to) loose_flat(q, tex, b->col, b->pix, roof, loose_job.x, to);
            loose_job.x = (s16)to; if (to >= x1) { q->done = 1; loose_job.far = -1; }
        } else {
            if (!(loose_job.n & 1)) { const int i = loose_job.n >> 1; if (loose_tri(&p[0], &p[1 + i], &p[2 + i])) loose_job.n++; else loose_job.n += 2; }
            else if (!loose_tri_go(tex, q->tall, b->col, b->pix, q->behind, roof, 14)) loose_job.n++;
            if (loose_job.n >= 4) { q->done = 1; loose_job.far = -1; }
        }
        return 1; }
    }
}
CAR_ROM int loose_work(void) { return (loose_on & 63) && dent_look ? loose_step() : 0; }
/* Is there a picture of them for this view of the car? If not, it is the next one to be made. now: one from nearly the same side will do; none: made at once */
CAR_ROM static int loose_ready(u32 key, int now)
{
    if (loose_job.step && loose_job.aim != key && (((loose_job.key ^ key) & (255u << 22 | 127)) || DENT_SIZE(loose_job.key) != DENT_SIZE(key) || dent_steps(loose_job.key, key) > 2)) loose_job.step = LS_NONE;
    loose_job.aim = key;
    const u32 have = loose_job.kept ? LOOSE->buf[loose_job.now].key : 0;
    if (have == key) return 1;
    if (!now) return 0;
    if (have && !((have ^ key) & 127) && DENT_SIZE(have) == DENT_SIZE(key) && dent_steps(have, key) <= 2) return 1;
    while (loose_job.step || !loose_job.kept || LOOSE->buf[loose_job.now].key != key) { one_off += 400; if (!loose_step()) return 0; }
    return 1;
}
/* over your car, just drawn (sprites.s .Lpainted, draw_sprites) */
#ifdef HOST
static void blit(const SprFrame *f, int sx8, int sb8, int z, int flip, unsigned mods);
#else
void spr_blit(int picture, int sx8, int sb8, int z, int mirrored, unsigned mods);
#endif
static void lean_show(int sx8, int sb8, int z, int flip);
#ifndef LOOSE_LATE
#define LOOSE_LATE 4                                /* frames without time to spare, then a little is made anyway */
#endif
CAR_ROM void loose_draw(int frame, unsigned mods, int sx8, int sb8, int z)
{
    (void)mods; (void)frame;
    if (!(loose_on & 63) || !dent_shown || !loose_ready(dent_shown, 1)) return;
    if (CAR_LAG < 0) while (loose_step()) { }
    else if (++loose_job.age > LOOSE_LATE) for (int i = 0; i < 2; i++) loose_step();     /* no time to spare lately */
    const LooseBuf *b = &LOOSE->buf[loose_job.now]; const int flip = b->key >> 30 & 1;
    if (body_lean && b->x0 < b->x1) {                                            /* it leans with the car, on the same ground */
        const SprFrame *f = &spr_frames[DENT_ID(b->key)];
        if (lean_open(SPR_PARTS, 1, b->x0, b->x1, flip ? -body_lean : body_lean, LOOSE_Y + (f->oy + f->h) * f->upx / 139)) { lean_show(sx8, sb8, z, flip); return; }
    }
#ifdef HOST
    blit(&spr_frames[SPR_PARTS], sx8, sb8, z, flip, 1);
#else
    spr_blit(SPR_PARTS, sx8, sb8, z, flip, 1);
#endif
}
