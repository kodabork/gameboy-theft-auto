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
typedef struct { int x, y, u, v; } LoosePt;         /* 1/16 pixel from the pivot; 1/16 of a texel */
typedef struct { LoosePt p[4]; const u8 *tex, *other; int wide, behind, away; } LooseQuad;
typedef struct { int x, y, z; } P3;                  /* on the car, 1/256 m: forward, left, up */
typedef struct { int cs, sn, flip, kf, set; P3 by; LooseQuad q[16]; int n; } LooseView;      /* how the car stands in the picture, and the panels in it */
#define LOOSE_PIX 13188
typedef struct { u32 key; u8 have, set, paint, pad; u32 col[LOOSE_W]; u8 top[LOOSE_W], end[LOOSE_W], roof[LOOSE_W], tex[LOOSE_TEX]; LooseView view; u8 pix[LOOSE_PIX]; } Loose;
#define LOOSE ((Loose *)((u8 *)ol_buf + 2 * 8272 + 256))
_Static_assert(sizeof(Kit) == 8272 && 2 * 8272 + 256 + (sizeof(void *) == 4 ? sizeof(Loose) : 0) <= 38400, "loose.inc: ol_buf");
static const u16 loose_tex[5] __attribute__((section(".romconst"))) = { 0, 1024, 2048, 4096, 4736 };
EWRAM_BSS int loose_on;                             /* which hang: bits LP_..; bits 8, 9: the rear, front bumper by its right end (the left one is down) */
EWRAM_BSS static struct { s16 a[8], v[8]; u32 dice; int age; } swing;      /* how far open and how fast, 1/16 of 1/4096 turn; 6, 7: the bumpers, out from the car */
CAR_ROM static const s16 *loose_at(int set) { return (const s16 *)(parts_data + ((const u32 *)parts_data)[set]); }
EWRAM_BSS static int loose_kept;                    /* its half of ol_buf is as loose_make left it */
CAR_ROM void loose_lost(void) { loose_kept = 0; }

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
    if (!side) { if (deep >= 45) loose_tear(set, LP_REAR, y > 0); if (deep >= 70) loose_tear(set, LP_BOOT, 0); }
    else if (side == 1) { if (deep >= 45) loose_tear(set, LP_FRONT, y > 0); if (deep >= 70) loose_tear(set, LP_BONNET, 0); }
    else if (deep >= 45 && x < at[10] + 128 && x > at[11] - 128) loose_tear(set, side == 2 ? LP_LEFT : LP_RIGHT, 0);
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
        if (i == LP_BONNET) { to = DEG(16) + DEG(v) * 5 / 2; if (to > DEG(64)) to = DEG(64); to -= ahead * 40; lo = DEG(7); hi = DEG(80); k = 26; damp = 22; shake = v * 3; }      /* the wind gets under it */
        else if (i == LP_BOOT) { to = DEG(38) - DEG(v) / 3 + ahead * 40; lo = DEG(5); hi = DEG(68); k = 24; damp = 20; shake = v * 2; }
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
    u8 *d = LOOSE->tex + loose_tex[k], *const end = d + (k == 2 ? 2048 : k > 2 ? 640 : 1024);
    #define LOOSE_COLOUR(b) ((b) ? paint && (b) & 128 ? ramp[((b) & 127) + 103] : ((b) & 127) + 103 : 0)
    while (d < end) {
        int n = *p++;
        if (n < 128) do { const int b = *p++; *d++ = (u8)LOOSE_COLOUR(b); } while (n--);
        else { const u8 *s = d - *p++ - 1; n -= 125; do *d++ = *s++; while (--n); }
    }
}
DENT_ARM static LoosePt loose_pt(const LooseView *k, int x, int y, int z, int u, int v, int *away)
{
    y *= k->flip;
    const int t = (x * k->cs + y * k->sn) >> 10, r = (x * k->sn - y * k->cs) >> 10, near = (1 << 20) / (1024 + (t * k->kf >> 10));
    *away += t;
    return (LoosePt){ ((r * near >> 10) * 256) / 139, ((((576 - z) * near >> 10) - 576) * 256) / 139, u, v };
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
DENT_ARM static void loose_quad(LooseView *k, const P3 *p, int u0, int u1, int v0, int v1, const u8 *tex, const u8 *other, int wide, int behind)
{
    LooseQuad *q = &k->q[k->n++];
    const int us[4] = { u0, u1, u1, u0 }, vs[4] = { v0, v0, v1, v1 };
    q->away = 0; q->tex = tex; q->other = other; q->wide = wide; q->behind = behind;
    for (int i = 0; i < 4; i++) {
        const P3 b = tex ? k->by : loose_bent(k->set, p[i]);                     /* (a hole: every corner for itself) */
        q->p[i] = loose_pt(k, p[i].x + b.x, p[i].y + b.y, p[i].z + b.z, us[i] * 16, vs[i] * 16, &q->away);
    }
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
        const int fold = shut ? 0 : part == LP_BONNET ? 190 : 0, twist = shut ? 0 : (a - 300) >> 5;
        for (int i = 1; i >= 0; i--) {                                           /* in two pieces: a bonnet folds in the middle */
            const int b = a + (i ? fold : -fold), c = icos(b), s = isin(b);
            x += (dx * c - sg * dz * s) >> 15; z += (dz * c + sg * dx * s) >> 15;
            p[2] = p[1]; p[3] = p[0];
            p[0] = (P3){ x, half, z + twist * (2 - i) }; p[1] = (P3){ x, -half, z - twist * (2 - i) };
            loose_quad(k, p, 0, 32, i * 8, i * 8 + 8, tex + (part == LP_BONNET ? 0 : 512), tex + (part == LP_BONNET ? 512 : 0), 5, sg * cs > 150);
        }
    } else if (part <= LP_RIGHT) {
        const u8 *tex = LOOSE->tex + loose_tex[2]; const int m = part == LP_LEFT ? 1 : -1, len = at[0] - at[1], c = icos(a), s = isin(a);
        k->by = loose_bent(k->set, (P3){ at[0], m * at[4], (at[2] + at[3]) / 2 });
        const int x = at[0] - (len * c >> 14), y = at[4] + (len * s >> 14), sag = shut ? 0 : 14;
        const P3 p[4] = { { at[0], m * at[4], at[2] }, { x, m * y, at[2] - sag }, { x, m * y, at[3] - sag }, { at[0], m * at[4], at[3] } };
        const int left = m * k->flip > 0;                                        /* as it is in the picture */
        loose_quad(k, p, 0, 32, 0, 32, tex + (left ? 0 : 1024), tex + (left ? 1024 : 0), 5, (left ? sn : -sn) > 150);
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
            loose_quad(k, p, 32 + sg * f * 32 * (i - 1), 32 + sg * f * 32 * i, 0, 8, tex, tex, 6, behind);
        }
        for (int i = 0; i < 3; i += 2) {                                         /* round the corners */
            P3 p[4] = { e[i][0], e[i][0], e[i][1], e[i][1] };
            p[1].x -= sg * wide; p[2].x -= sg * wide; if (i) { p[1].y += f * (wide * o >> 14); p[2].y = p[1].y; }
            loose_quad(k, p, 0, 16, 0, 8, tex + 512, tex + 512, 4, behind);
        }
    }
}
/* where the edge a-b of a panel is in the middle of column x (1/16 pixel) */
#define LOOSE_ROWS(q) for (int i = 0, j = 3; i < 4; j = i++) { \
        const LoosePt *a = &(q)->p[i], *b = &(q)->p[j]; if (a->x > b->x) { const LoosePt *t = a; a = b; b = t; } \
        int x0 = (a->x + 7) >> 4, x1 = (b->x + 7) >> 4; if (x0 >= x1) continue; \
        const int step = ((b->y - a->y) * 4096) / (b->x - a->x); int y = a->y * 256 + ((x0 * 16 + 8 - a->x) * step >> 4); \
        if (x0 < -LOOSE_X) { y += (-LOOSE_X - x0) * step; x0 = -LOOSE_X; } \
        if (x1 > LOOSE_W - LOOSE_X) x1 = LOOSE_W - LOOSE_X; \
        for (int x = x0; x < x1; x++, y += step) {
#ifdef HOST
static void loose_run(u8 *d, int n, const u8 *tex, u32 u, u32 v, int du, int dv, int wide) { do { const int c = tex[(v >> 16) << wide | u >> 16]; if (c) *d = (u8)c; d++; u += du; v += dv; } while (--n); }
#else
void loose_run(u8 *d, int n, const u8 *tex, u32 u, u32 v, int du, int dv, int wide);      /* warp.s */
#endif
static inline __attribute__((always_inline)) int loose_per(int num, int den)      /* num * 65536 / den */
{
    int k = 10; while (iabs(num) >> (30 - k)) k--;
    return ((num << k) / den) << (16 - k);
}
/* one triangle of a panel. to: where the columns of the picture are (col: place | top << 16 | end << 24), or with h a whole picture of that height:
   then only over what is there, and dark */
DENT_ARM static void loose_tri(const LoosePt *a, const LoosePt *b, const LoosePt *c, const u8 *tex, int wide, int tall, const u32 *col, u8 *to, int cut, const u8 *roof)
{
    const LoosePt *t;
    if (b->x < a->x) { t = a; a = b; b = t; }
    if (c->x < a->x) { t = a; a = c; c = t; }
    if (c->x < b->x) { t = b; b = c; c = t; }
    const int bx = b->x - a->x, by = b->y - a->y, cx = c->x - a->x, cy = c->y - a->y, d = bx * cy - cx * by;
    if (iabs(d) < 768) return;
    const int bu = b->u - a->u, bv = b->v - a->v, cu = c->u - a->u, cv = c->v - a->v;
    const int uy = loose_per(bx * cu - cx * bu, d), vy = loose_per(bx * cv - cx * bv, d), ux = loose_per(bu * cy - cu * by, d), vx = loose_per(bv * cy - cv * by, d);
    const int s2 = (cy * 4096) / (cx ? cx : 1), s0 = bx ? (by * 4096) / bx : 0, s1 = c->x > b->x ? ((c->y - b->y) * 4096) / (c->x - b->x) : 0, over = d > 0;      /* over: the long edge is the lower one */
    int x0 = (a->x + 7) >> 4, x1 = (c->x + 7) >> 4; const int xm = (b->x + 7) >> 4;
    if (x0 < -LOOSE_X) x0 = -LOOSE_X;
    if (x1 > LOOSE_W - LOOSE_X) x1 = LOOSE_W - LOOSE_X;
    const int umax = (1 << wide << 16) - 1, vmax = (tall << 16) - 1;
    for (int x = x0; x < x1; x++) {
        const int in = x * 16 + 8, l = a->y * 256 + ((in - a->x) * s2 >> 4), m = x < xm ? a->y * 256 + ((in - a->x) * s0 >> 4) : b->y * 256 + ((in - b->x) * s1 >> 4);
        int y0 = ((over ? m : l) + 2047) >> 12, y1 = ((over ? l : m) + 2047) >> 12;
        const u32 k = col[x + LOOSE_X]; const int top = (int)(k >> 16 & 255) - LOOSE_Y; int end = (int)(k >> 24) - LOOSE_Y;
        if (cut && roof[x + LOOSE_X] - LOOSE_Y < end) end = roof[x + LOOSE_X] - LOOSE_Y;
        if (y0 < top) y0 = top;
        if (y1 > end) y1 = end;
        if (y0 >= y1) continue;
        /* the colour at the first row, and no row outside the picture of the part */
        const int dx = in - a->x, dy = y0 * 16 + 8 - a->y;
        int u = a->u * 4096 + (ux >> 4) * dx + (uy >> 4) * dy, v = a->v * 4096 + (vx >> 4) * dx + (vy >> 4) * dy, n = y1 - y0;
        const int ue = u + uy * (n - 1), ve = v + vy * (n - 1);
        int du = uy, dv = vy;
        if (u < 0) u = 0; if (u > umax) u = umax; if (v < 0) v = 0; if (v > vmax) v = vmax;
        if (ue < 0 || ue > umax || u + du * (n - 1) < 0 || u + du * (n - 1) > umax) du = n > 1 ? (dent_clamp(ue, 0, umax) - u) / (n - 1) : 0;
        if (ve < 0 || ve > vmax || v + dv * (n - 1) < 0 || v + dv * (n - 1) > vmax) dv = n > 1 ? (dent_clamp(ve, 0, vmax) - v) / (n - 1) : 0;
        loose_run(to + (k & 0xffff) + (y0 - top), n, tex, (u32)u, (u32)v, du, dv, wide);
    }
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
    const DentJob *j = &dent_job; const int id = j->id, set = id / CAR_SET_FRAMES; LooseView k;
    if (!((const u32 *)parts_data)[set]) return 0;
    while (part < LP_N && !(loose_on >> part & 1)) part++;
    if (part >= LP_N) return 0;
    dent_end.q = 64 + part + 1;
    const SprFrame *f = &spr_frames[id], *f0 = id % CAR_SET_FRAMES >= 33 ? f - 33 : f;
    k.cs = j->view.cs; k.sn = j->view.sn; k.flip = j->view.sny != j->view.sn ? -1 : 1; k.kf = j->view.kf; k.set = set; k.n = 0;
    const s16 *at = loose_at(set) + (part > LP_RIGHT ? part - 1 : part == LP_RIGHT ? LP_LEFT : part) * 5;
    P3 p[4];
    #define HOLE() loose_quad(&k, p, 0, 0, 0, 0, 0, 0, 0, 0)
    if (part <= LP_BOOT) {
        if ((part == LP_BONNET ? -k.cs : k.cs) < 200) return 1;
        p[0] = (P3){ at[2], at[4], at[3] }; p[1] = (P3){ at[2], -at[4], at[3] }; p[2] = (P3){ at[0], -at[4], at[1] }; p[3] = (P3){ at[0], at[4], at[1] }; HOLE();
    } else if (part <= LP_RIGHT) {
        const int m = part == LP_LEFT ? 1 : -1, y = m * at[4], waist = at[2] - 110, len = at[0] - at[1];
        if ((m * k.flip > 0 ? -k.sn : k.sn) < 150) return 1;
        p[0] = (P3){ at[0], y, waist }; p[1] = (P3){ at[1], y, waist }; p[2] = (P3){ at[1], y, at[3] }; p[3] = (P3){ at[0], y, at[3] }; HOLE();
        p[3] = p[0]; p[2] = p[1]; p[0] = (P3){ at[0] - len * 7 / 16, y - m * 30, at[2] }; p[1] = (P3){ at[1], y - m * 30, at[2] }; HOLE();      /* its window */
    } else {
        if ((part == LP_FRONT ? -k.cs : k.cs) < 150) return 1;
        p[0] = (P3){ at[0], at[4] - 16, at[2] + 14 }; p[1] = (P3){ at[0], 16 - at[4], at[2] + 14 }; p[2] = (P3){ at[0], 16 - at[4], at[3] }; p[3] = (P3){ at[0], at[4] - 16, at[3] }; HOLE();
    }
    const int ax = f == f0 ? 256 : (f0->w << 8) / f->w, ay = f == f0 ? 256 : (f->h << 8) / f0->h;
    for (int n = 0; n < k.n; n++) {
        struct { int x0, x1, y, step; } e[4]; int most = -999, least = 999;
        for (int i = 0, o = 3; i < 4; o = i++) {
            const LoosePt *a = &k.q[n].p[i], *b = &k.q[n].p[o]; if (a->x > b->x) { const LoosePt *t = a; a = b; b = t; }
            e[i].x0 = (a->x + 7) >> 4; e[i].x1 = (b->x + 7) >> 4; e[i].step = b->x > a->x ? ((b->y - a->y) * 4096) / (b->x - a->x) : 0; e[i].y = a->y * 256 + ((8 - a->x) * e[i].step >> 4);
            if (e[i].x0 < least) least = e[i].x0;
            if (e[i].x1 > most) most = e[i].x1;
        }
        for (int x = 0; x < j->w; x++) {
            const int u = (x * ax >> 8) + f0->ox; int a = 999, b = -999;
            if (u < least || u >= most) continue;
            for (int i = 0; i < 4; i++) if (u >= e[i].x0 && u < e[i].x1) { const int y = (e[i].y + u * e[i].step + 2047) >> 12; if (y < a) a = y; if (y > b) b = y; }
            a = (a - f0->oy) * ay >> 8; b = (b - f0->oy) * ay >> 8;
            if (a < 0) a = 0;
            if (b > j->h) b = j->h;
            u8 *o = j->out + x * j->h + a; const int tall = b - a;
            for (int y = 0; y < tall; y++, o++) {
                static const u8 bay[16] __attribute__((section(".romconst"))) = { 119, 139, 128, 190, 119, 148, 139, 119, 190, 128, 119, 139, 114, 119, 128, 190 };      /* an engine, more or less */
                if (!*o || *o == 223) continue;
                *o = part >= LP_REAR ? y == tall >> 1 ? 132 : 119
                   : part == LP_BONNET ? bay[((x * 3 >> 4) * 7 + (y * 3 >> 3) * 5) & 15]
                   : part > LP_BOOT && !n && y > tall >> 2 && y < tall - (tall >> 2) && (y > tall >> 1 || (x >> 3 & 1)) ? 139 : 119;      /* seats */
            }
        }
    }
    return 1;
}
/* the picture of all that hangs, for picture id of the car. Its columns, if it had to be made anew */
CAR_ROM static void loose_make(int id, int mirror, int paint)
{
    Loose *o = LOOSE; LooseView *k = &LOOSE->view; const int set = id / CAR_SET_FRAMES;
    if (!loose_kept || o->set != set || o->paint != paint) { loose_kept = 1; o->set = (u8)set; o->paint = (u8)paint; o->have = 0; o->key = 0; }
    const int on = loose_on & 63 & ~(loose_hide ? 1 << loose_hide : 0);
    int turned = (o->key ^ (u32)(id | mirror << 14)) & 0x7fff; u32 key = 0;
    for (int i = 0; i < 8; i++) if (on >> (i > 5 ? i - 2 : i) & 1) key = key * 61 + (u32)(swing.a[i] >> (i >= LP_REAR ? 8 : 9)) + 1;
    key = (key ^ (u32)on << 9) << 15 | (u32)(id | mirror << 14);
    if (o->key == key) return;
    if (!turned && o->key && (car_tick & 1)) return;                             /* every other frame will do */
    for (int i = 0; i < 5; i++) if ((i < 2 ? on >> i & 1 : i == 2 ? on >> 2 & 3 : on >> (i + 1) & 1) && !(o->have >> i & 1)) { loose_unpack(set, i, paint); o->have |= (u8)(1 << i); one_off += 1500; }
    o->key = key;
    loose_view(k, id, mirror);
    for (int i = 0; i < LP_N; i++) if (on >> i & 1) loose_part(k, i, swing.a[i], i >= LP_REAR ? swing.a[i + 2] : 0);
    /* how high each column is */
    u32 *col = o->col; u8 *const top = o->top, *const end = o->end, *const roof = o->roof;
    for (int x = 0; x < LOOSE_W; x++) { top[x] = 255; end[x] = 0; }
    int cut = 0;
    for (int i = 0; i < k->n; i++) { const LooseQuad *q = &k->q[i]; cut |= q->behind;
        LOOSE_ROWS(q) int r = ((y + 2047) >> 12) + LOOSE_Y; if (r < 0) r = 0; if (r > LOOSE_H) r = LOOSE_H; if (r < top[x + LOOSE_X]) top[x + LOOSE_X] = (u8)r; if (r > end[x + LOOSE_X]) end[x + LOOSE_X] = (u8)r; } } }
    if (cut) {                                                                   /* the car's outline from above: what is behind it shows over that */
        const u8 *pix; const u32 *c = dent_pixels(id, SPR_DENT, &pix); const SprFrame *f = &spr_frames[id], *f0 = id % CAR_SET_FRAMES >= 33 ? f - 33 : f;
        for (int x = 0; x < LOOSE_W; x++) {
            roof[x] = 255;
            if (!c || top[x] >= end[x]) continue;
            const int u = x - LOOSE_X - f0->ox, w = f == f0 ? u : u * f->w / f0->w;
            if (u < 0 || w >= f->w) continue;
            const u32 m = c[w]; int y = m >> 16 & 255; const int e = m >> 24; const u8 *p = pix + (m & 0xffff);
            while (y < e && (!*p || *p == 223)) y++, p++;
            if (y < e) { y = (f == f0 ? y : y * f0->h / f->h) + f0->oy + LOOSE_Y; roof[x] = (u8)dent_clamp(y, 0, 255); }
        }
    }
    u32 at = 0;
    for (int x = 0; x < LOOSE_W; x++) {                                          /* a column's rows cover both neighbours' (tools/make_pack.py) */
        int a = top[x] < end[x] ? top[x] : 255, b = top[x] < end[x] ? end[x] : 0;
        if (x && top[x - 1] < end[x - 1]) { if (top[x - 1] < a) a = top[x - 1]; if (end[x - 1] > b) b = end[x - 1]; }
        if (x < LOOSE_W - 1 && top[x + 1] < end[x + 1]) { if (top[x + 1] < a) a = top[x + 1]; if (end[x + 1] > b) b = end[x + 1]; }
        if (a >= b || at + (u32)(b - a) + 4 > sizeof o->pix) { col[x] = 255 << 16; continue; }
        col[x] = at | (u32)a << 16 | (u32)b << 24; at += (u32)(b - a);
    }
    for (u32 *p = (u32 *)(void *)o->pix, *e = (u32 *)(void *)(o->pix + ((at + 3) & ~3u)); p < e; p += 4) p[0] = p[1] = p[2] = p[3] = 0;
    for (int n = k->n; n--;) {                                                   /* the furthest first */
        int far = -1; for (int i = 0; i < k->n; i++) if (k->q[i].tex && (far < 0 || k->q[i].away > k->q[far].away)) far = i;
        LooseQuad *q = &k->q[far]; const LoosePt *p = q->p;
        const int face = (p[1].x - p[0].x) * (p[3].y - p[0].y) - (p[3].x - p[0].x) * (p[1].y - p[0].y); const u8 *tex = face > 0 ? q->tex : q->other;
        const int tall = q->wide == 5 ? q->tex >= o->tex + 2048 ? 32 : 16 : 8;
        loose_tri(&p[0], &p[1], &p[2], tex, q->wide, tall, col, o->pix, q->behind, roof); loose_tri(&p[0], &p[2], &p[3], tex, q->wide, tall, col, o->pix, q->behind, roof);
        q->tex = 0;
    }
}
/* over your car, just drawn (sprites.s .Lpainted, draw_sprites) */
#ifndef HOST
void spr_blit(int picture, int sx8, int sb8, int z, int mirrored, unsigned mods);
#endif
#ifdef HOST
static void blit(const SprFrame *f, int sx8, int sb8, int z, int flip, unsigned mods);
#endif
CAR_ROM void loose_draw(int frame, unsigned mods, int sx8, int sb8, int z)
{
    if (!(loose_on & 63) || !dent_shown || !((const u32 *)parts_data)[(frame & 0x3fff) / CAR_SET_FRAMES]) return;
    loose_make(frame & 0x3fff, frame >> 15 & 1, mods & 15);
#ifdef HOST
    blit(&spr_frames[SPR_PARTS], sx8, sb8, z, frame >> 15 & 1, 1);
#else
    spr_blit(SPR_PARTS, sx8, sb8, z, frame >> 15 & 1, 1);
#endif
}
