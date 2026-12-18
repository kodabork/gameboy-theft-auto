/* Car-local coordinates in sixteenths of a metre. Use the sprite's snapped
   yaw and elevation so parts follow the artwork even between headings. */
typedef struct { int x, y; } KitPoint;
typedef struct {
    u16 *fb;
    int x, y, scale, sn, cs, se, ce, depth;
} KitView;

#define KIT_CODE __attribute__((section(".romcode"), THUMB_FN))
static KIT_CODE KitPoint kit_point(const KitView *v, int side, int forward, int up)
{
    int x = side*v->cs - forward*v->sn;
    int z = (forward*v->cs + side*v->sn) >> 8;
    int y = up*v->ce + ((z*v->se) >> 6);
    return (KitPoint){v->x + (((x >> 6)*v->scale + 32768) >> 16),
                      v->y - (((y >> 6)*v->scale + 32768) >> 16)};
}

/* Draw a strip with a bright top edge. Keep the normal sprite occlusion
   tests, including when the strip extends past the source silhouette. */
static KIT_CODE void kit_strip(const KitView *v, KitPoint a, KitPoint b, int thick, int edge)
{
    int dx = b.x-a.x, dy = b.y-a.y;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int vertical = ay > ax, n = vertical ? ay : ax;
    int sx = n ? dx*256/n : 0, sy = n ? dy*256/n : 0;
    for (int i = 0; i <= n; i++) {
        int u = a.x + ((i*sx+128)>>8), w = a.y + ((i*sy+128)>>8);
        for (int j = 0; j < thick; j++) {
            int x = u + (vertical ? j : 0), y = w + (vertical ? 0 : j);
            if ((unsigned)x >= 240 || (unsigned)y >= SCR_H) continue;
            int c = x >> 1;
            if (!v->depth) {
                if (y < 20 || y >= 99) continue;
            } else {
                if (v->depth < WALL_Z(c) && y >= WALL_TOP(c)) continue;
#ifdef NEWMAP
                if (HAS_RAIL(c) && v->depth < col_liz[c] && y >= col_ltop[c]) continue;
#endif
#ifdef HILLS
                if (y >= spr_ylim) continue;
#endif
#ifndef HOST
                if (y <= HORIZON && sky_rows[c] > y) sky_rows[c] = y;
#endif
            }
            int color = !j ? edge : j == thick-1 ? 255 : 144;
            volatile u16 *p = v->fb + y*SCR_W + c;
            int shift = (x&1)*8;
            *p = (*p & ~(255 << shift)) | (color << shift);
        }
    }
}

KIT_CODE void draw_body(u16 *fb, int frame, unsigned mods, int x, int y, int z)
{
    int id = frame & 0x7fff, kit = (mods >> 6) & 3;
    if (!kit || id >= CAR_NSETS*CAR_SET_FRAMES) return;
    int set = id / CAR_SET_FRAMES, pose = id % CAR_SET_FRAMES;
    int level = pose < 33 ? 0 : pose < 66 ? 1 : pose < 83 ? 2 : 3;
    static const int first[] = {0,33,66,83}, elev[] = {182,125,80,46};
    int yaw = (pose-first[level]) << (level < 2 ? 6 : 7);
    if (frame & 0x8000) yaw = -yaw;
    int scale = z ? FY*256/z : 65536/spr_frames[id].upx;
    KitView v = {fb,x,y,scale,isin(yaw),icos(yaw),isin(elev[level]),icos(elev[level]),
                 z ? recip_z[z > 4095 ? 4095 : z] : 0};
    int l = car_dims[set][0], w = car_dims[set][1], h = car_lamps[set][4];
    int t = 1 + ((scale*2) >> 8);
    if (t > 6) t = 6;
#define P(s,f,u) kit_point(&v,s,f,u)
    if (kit & 1) {
        /* Splitter, sill between the wheel arches, rear diffuser with fins. */
        int end = v.cs > 0 ? -l : l;
        int lip = h > 32 ? 8 : 6;
        if (v.sn > 2200 || v.sn < -2200) {
            int side = v.sn > 0 ? -w : w;
            kit_strip(&v,P(side,-l/2,lip-1),P(side,l/2,lip-1),t+1,104);
        }
        if (v.cs > 2600 || v.cs < -2600) {
            kit_strip(&v,P(-w-1,end,lip),P(w+1,end,lip),t+1,104);
            if (end < 0) {
                for (int k = -1; k <= 1; k++)
                    kit_strip(&v,P(k*w/3,end,lip-1),P(k*w/3,end,lip-3),2,255);
                /* Polished outlets either side of the diffuser. */
                for (int s = -1; s <= 1; s += 2) {
                    int u = s*w*2/3;
                    kit_strip(&v,P(u-2,end,lip),P(u+2,end,lip),t+1,157);
                    kit_strip(&v,P(u-1,end,lip-1),P(u+1,end,lip-1),t,255);
                }
            }
        }
    }
    if ((kit & 2) && v.cs > -6500) {
        /* A cab roof, light bar or taxi sign is above the actual trunk.
           Mount these on the bed rails or deck instead of the roof. */
        int rear = -l*17/20, deck = h > 26 ? h-4 : h*2/3;
        if (set == 10 || set == 13 || set == 37 || set == 38) deck = 14;
        if (set == 16) deck = 16;
        int top = deck + (deck >= 23 ? 7 : 12);
        for (int s = -1; s <= 1; s += 2) {
            int post = s*w*3/5;
            kit_strip(&v,P(post,rear+2,deck-3),P(post,rear,top),1+t/2,189);
        }
        kit_strip(&v,P(-w-1,rear,top),P(w+1,rear,top),t+1,104);
        for (int s = -1; s <= 1; s += 2) {
            int tip = s*(w+1);
            kit_strip(&v,P(tip,rear-2,top+1),P(tip,rear+3,top+1),t+2,130);
        }
    }
#undef P
}
#undef KIT_CODE
