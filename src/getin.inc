/* Getting in and out of cars through the door (v3.18, owner's wish). Niko goes to the nearest front door, the camera swings beside the
   car's tail to the one direction the pictures were taken from (tools/car_doors.py: 33.75 degrees off it), and the seat, the door and the
   people are put together over the car's ordinary picture (render.c door_compose): the door opens, a driver is pulled out, he gets
   in, it shuts. pl.in_car changes at the end, as it always did at once. In a hurry (a burning car, no room at the door or for
   the camera) it is still toggle_car(). */
#include "doors.h"
extern int door_on;
#ifndef HOST
extern const u8 door_data[];
#else
extern u8 door_data[];
#endif
void door_compose(int step, int car, unsigned mods, int door, int in, int out1, int out2);
#define DOOR_STEPS 3
enum { GET_NONE, GET_WALK, GET_IN, GET_OUT };
EWRAM_BSS static struct {
    u8 on, n, made, side, ai; s8 car, who, far; /* side: 1 the right door; n: what shows; made: how much of the next is ready; ai: the car's, until the door is open; who: sits at this door, -1 nobody; far: in the other front seat */
    int t, cam;                                 /* time at it; cam: how far the camera is there, 0..256 */
} getin;
enum { EV_NONE, EV_OPEN, EV_BAIL, EV_PULL, EV_FREE, EV_SHUT };
typedef struct { u8 cs, door; s8 in, out1, out2; u8 ev; } GetPic;       /* hundredths of a second, door, who sits (100 + n: the driver), who stands in front, what happens */
#define DRV(p) (100 + DRIVER_##p)
static const GetPic get_in[] = {
    { 12, 0, -1, NIKO_HANDLE, -1, 0 }, { 9, 1, DRV(DRIVE), NIKO_OPEN, -1, EV_OPEN }, { 10, 2, DRV(DRIVE), NIKO_OPEN, -1, EV_BAIL },
    { 18, 3, DRV(DRIVE), NIKO_GRAB, -1, 0 }, { 20, 3, -1, DRV(DRAGGED), NIKO_PULL, EV_PULL }, { 26, 3, -1, DRV(FALL), NIKO_PULL, 0 },
    { 17, 3, -1, NIKO_STEP, -1, EV_FREE }, { 17, 3, -1, NIKO_LOWER, -1, 0 }, { 10, 3, NIKO_SIT, -1, -1, 0 }, { 9, 2, NIKO_SIT, -1, -1, 0 }, { 9, 1, NIKO_SIT, -1, -1, 0 } };
static const GetPic get_out[] = {
    { 9, 1, NIKO_SIT, -1, -1, EV_OPEN }, { 9, 2, NIKO_SIT, -1, -1, 0 }, { 12, 3, NIKO_SIT, -1, -1, 0 }, { 16, 3, -1, NIKO_LOWER, -1, 0 }, { 16, 3, -1, NIKO_STEP, -1, 0 },
    { 12, 3, -1, NIKO_OPEN, -1, 0 }, { 9, 2, -1, NIKO_OPEN, -1, 0 }, { 9, 1, -1, NIKO_OPEN, -1, 0 }, { 8, 0, -1, NIKO_HANDLE, -1, EV_SHUT } };
#define GET_LEN (getin.on == GET_OUT ? (int)(sizeof get_out / sizeof *get_out) : (int)(sizeof get_in / sizeof *get_in))

/* the place beside the door, from the car's middle: ahead, and to the side (both in units) */
static void door_place(const Car *c, int *f, int *l)
{
    int hl, hw; dims_of(c->model, &hl, &hw);
    *f = ((const s8 *)door_data + ((const u32 *)door_data)[car_set_of(c->model)])[12]; *l = hw + M(0.42);
}
static void car_point(const Car *c, int f, int l, int *x, int *y)
{
    const int a = c->head >> 8, ca = icos(a), sa = isin(a);
    *x = (c->x >> 8) + ((ca * f - sa * l) >> 14); *y = (c->y >> 8) + ((sa * f + ca * l) >> 14);
}
/* how the camera looks at the door, how far from and how high over the car (tools/car_camera.py) */
static int door_view(const Car *c) { return ((c->head >> 8) + (getin.side ? 384 : -384)) & 4095; }
static void door_lens(const Car *c, int *far, int *high)
{
    const int set = car_set_of(c->model), tall = car_lamps[set < 0 ? 0 : set][4]; int hl, hw; dims_of(c->model, &hl, &hw); (void)hw;
    const int longer = 2 * hl + M(0.1) - M(4.8), taller = tall - M(1.5);
    *far = M(5.75) + (longer > 0 ? longer / 2 : 0) + (taller > 0 ? taller * 3 / 2 : 0);
    *high = *far / 4 + M(0.57); if (*high < M(2.25)) *high = M(2.25);       /* high enough for elev_level() to take the near pictures */
}
static int cam_can_back(int tx, int ty, int c, int s, int dist);
static int door_free(const Car *c, int side)
{
    int f, l, x, y, far, high; door_place(c, &f, &l); car_point(c, f, side ? -l : l, &x, &y);
    if (world_point_blocked(x, y, M(0.35))) return 0;
    getin.side = side; door_lens(c, &far, &high);
    const int a = door_view(c);
    return cam_can_back(c->x >> 8, c->y >> 8, icos(a), isin(a), far);
}
static int near_car(void)                            /* the car you would get into, or -1 */
{
    int best = -1, bd = M(3.5) * M(3.5);
    for (int i = 0; i < ncars; i++) {
        if (!cars[i].active || IS_WRECK(&cars[i]) || cars[i].lean == 0x80) continue;
        int dx = (cars[i].x - pl.x) >> 8, dy = (cars[i].y - pl.y) >> 8;
        if (iabs(dx) >= M(3.5) || iabs(dy) >= M(3.5)) continue;   /* box first: a car 2.9 km away overflowed the square */
        int d2 = dx * dx + dy * dy;
        if (d2 < bd) { bd = d2; best = i; }
    }
    return best;
}
static void getin_begin(int on, int i)
{
    Car *c = &cars[i];
    static const u8 drivers[NCIV_MODELS] = { 0, 7, 1, 2, 8, 3, 4, 5 };   /* of civ_models[], in the order of tools/mh_getin_names.py */
    getin.on = (u8)on; getin.car = (s8)i; getin.n = 255; getin.made = 0; getin.t = 0; getin.ai = c->ai;
    getin.who = getin.far = -1;
    if (on == GET_WALK) {
        if (c->crew) getin.who = getin.far = 6;
        else if (c->ai == AI_TRAFFIC || c->ai == AI_RIVAL) {             /* the driver, always on the left (owner), and now and then somebody beside them */
            const int a = (int)(rnd() % NCIV_MODELS), b = rnd() % 5 < 2 ? (a + 1 + (int)(rnd() % (NCIV_MODELS - 1))) % NCIV_MODELS : -1, rider = b < 0 ? -1 : drivers[b];
            getin.who = (s8)(getin.side ? rider : drivers[a]); getin.far = (s8)(getin.side ? drivers[a] : rider);
        }
    }
    c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = c->kx = c->ky = 0; c->spin = 0;
    door_on = -1; free_aim = 0; pl.aim_t = 0; foot_stop();
}
/* R: the nearer door of the next car; out of yours by the driver's door only (owner) */
static void door_use(void)
{
    if (getin.on) return;
    if (pl.in_car >= 0) {
        const Car *c = &cars[pl.in_car];
        if (IS_TIPPED(c) || iabs(c->speed) > Q8(M(3)) || c->dmg >= CAR_FIRE || car_set_of(c->model) < 0 || !door_free(c, 0)) { toggle_car(); return; }
        getin_begin(GET_OUT, pl.in_car);
        return;
    }
    const int i = near_car();
    if (i < 0) return;
    const Car *c = &cars[i];
    const int a = c->head >> 8, dx = plx() - (c->x >> 8), dy = ply() - (c->y >> 8), l = (dy * icos(a) - dx * isin(a)) >> 14;
    int hl, hw; dims_of(c->model, &hl, &hw); (void)hl;
    if (c->dmg >= CAR_FIRE || foot_lift || car_set_of(c->model) < 0 || !(door_free(c, l < 0) || (iabs(l) < hw && door_free(c, l >= 0)))) { toggle_car(); return; }
    getin_begin(GET_WALK, i);
}
/* stopped half way: he stands beside the door */
static void getin_cancel(void)
{
    if (!getin.on) return;
    Car *c = &cars[getin.car];
    if (getin.on == GET_IN && getin.n != 255 && c->active) { int f, l, x, y; door_place(c, &f, &l); car_point(c, f, getin.side ? -l : l, &x, &y); pl.x = Q8(x); pl.y = Q8(y); }
    if (getin.on == GET_WALK || (getin.on == GET_IN && (getin.n == 255 || !getin.n))) c->ai = getin.ai;       /* nothing happened yet: it drives on */
    getin.on = GET_NONE; door_on = 0;
}
static void getin_event(int ev)
{
    Car *c = &cars[getin.car];
    static const u8 models[9] = { 0, 2, 3, 5, 6, 7, 0, 1, 4 };             /* drivers[] the other way round */
    int f, l, x, y; door_place(c, &f, &l); if (getin.side) l = -l;
    if (ev == EV_OPEN) {
        g_snd.door = 1;
        if (getin.on == GET_IN) {
            if (getin.ai == AI_TRAFFIC && cop_nearby(M(30))) crime(1);     /* carjacking in front of cops */
            if (c->police) crime(2);
        }
    } else if (ev == EV_BAIL && getin.on == GET_IN && getin.far >= 0 && !c->crew) {     /* the other one doesn't wait to be pulled: out at their own door */
        int hl, hw; dims_of(c->model, &hl, &hw); (void)hl;
        car_point(c, f - M(0.3), (getin.side ? 1 : -1) * (hw + M(0.5)), &x, &y);
        eject_driver(c, x, y, civ_models[models[getin.far]]); g_snd.door = 1;
    } else if (ev == EV_FREE && getin.who >= 0) {
        if (c->crew) { crew_exit(c); return; }                             /* both of them, and they are after you */
        car_point(c, f - M(0.95), l + (getin.side ? -M(0.4) : M(0.4)), &x, &y);
        eject_driver(c, x, y, civ_models[models[getin.who]]);
    } else if (ev == EV_SHUT) g_snd.door = 1;
}
static void getin_end(void)
{
    Car *c = &cars[getin.car];
    const int out = getin.on == GET_OUT;
    getin.on = GET_NONE; door_on = 0;
    if (out) {
        int f, l, x, y; door_place(c, &f, &l); car_point(c, f, getin.side ? -l : l, &x, &y);
        c->speed = 0; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->vx = c->vy = 0;
        pl.x = Q8(x); pl.y = Q8(y); pl.head = (c->head + Q8(getin.side ? 1024 : 3072)) & (Q8(4096) - 1);      /* as in the last picture: facing the car */
        pl.in_car = -1; foot_stop();
    } else {
        pl.in_car = getin.car; c->ai = AI_NONE; c->brk |= CAR_AWAKE; c->speed = 0; c->vx = c->vy = c->kx = c->ky = 0; c->crew = 0;
        g_snd.door = 1; g_snd.sfx |= SFX_START;
        radio_show();
    }
}
/* every turn while it lasts. Returns 1 if the camera and the player are taken care of */
static __attribute__((noinline)) int getin_update(u16 keys, int dt)
{
    if (!getin.on) return 0;
    Car *c = &cars[getin.car];
    if (!c->active || IS_WRECK(c) || c->dmg >= CAR_FIRE || pl.dead_t > 0) {
        if (getin.on == GET_OUT) { getin.on = GET_NONE; door_on = 0; if (pl.in_car >= 0 && pl.dead_t <= 0) toggle_car(); return 0; }
        getin_cancel(); return 0;
    }
    c->speed = 0; c->vx = c->vy = 0; c->stuck = 0; c->brk |= CAR_AWAKE;
    {   /* the camera: quickly, easing in */
        const int d = angdiff(door_view(c), cam_ang >> 8), most = (iabs(d) * 7 + 500) * dt / TICKS + 1;
        cam_ang = iabs(d) <= most ? Q8(door_view(c)) : (cam_ang + Q8(d < 0 ? -most : most)) & (Q8(4096) - 1);
    }
    const int there = cam_ang >> 8 == door_view(c) && getin.cam == 256;
    getin.t += dt;
    if (getin.on == GET_WALK) {
        int f, l; door_place(c, &f, &l); if (getin.side) l = -l;
        const int a = c->head >> 8, ca = icos(a), sa = isin(a), dx = plx() - (c->x >> 8), dy = ply() - (c->y >> 8);
        int f0 = (dx * ca + dy * sa) >> 14, l0 = (dy * ca - dx * sa) >> 14, hl, hw; dims_of(c->model, &hl, &hw);
        if (iabs(f0 - f) > M(0.5) && iabs(l0) < iabs(l) - 4) f = f0 > hl ? hl + M(0.4) : f0 < -hl ? -hl - M(0.4) : f0;      /* round the corner of the car first */
        int x, y; car_point(c, f, l, &x, &y);
        const int ex = Q8(x) - pl.x, ey = Q8(y) - pl.y, left = dist_approx(ex >> 8, ey >> 8), step = Q8(M(4.2)) / 64 * dt / (TICKS / 64);
        if ((keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) && getin.t > TICKS / 5) { getin_cancel(); return 0; }       /* changed your mind */
        if (getin.t > 2 * TICKS) { getin_cancel(); return 0; }
        if (left <= (step >> 8) + 1) { pl.x = Q8(x); pl.y = Q8(y); int f1; door_place(c, &f1, &l); if (f == f1) { getin.on = GET_IN; getin.t = 0; pl.head = (c->head + Q8(getin.side ? 1024 : 3072)) & (Q8(4096) - 1); } }
        else {
            const int to = iatan2(ey >> 4, ex >> 4);
            pl.x += (step / 16 * icos(to)) >> 10; pl.y += (step / 16 * isin(to)) >> 10; pl.phase += step * 512 / Q8(M(2.85)); turn_to(to, dt);
        }
        pl.moving = pl.running = getin.on == GET_WALK;
        if (getin.on == GET_WALK && getin.made >= DOOR_STEPS) return 1;
    } else if (getin.on == GET_IN) pl.moving = 0;
    /* the next picture: a step of it a turn; then it waits for its time */
    const GetPic *list = getin.on == GET_OUT ? get_out : get_in;
    int next = getin.n == 255 ? 0 : getin.n + 1;
    if (getin.on != GET_OUT && getin.who < 0) { if (next == 3) next = 6; }               /* nobody to pull out */
    if (next < GET_LEN && getin.made < DOOR_STEPS) {
        const GetPic *p = &list[next]; const int drv = DOOR_DRIVER - DOOR_NIKO + getin.who * DRIVER_POSES;
        /* in the right seat nobody has a wheel in their hands */
        #define WHOM(v) ((v) < 100 ? getin.side && (v) == NIKO_SIT ? NIKO_RIDE : (v) : getin.who < 0 ? -1 : drv + (getin.side && (v) == DRV(DRIVE) ? DRIVER_RIDE : (v) - 100))
        door_compose(getin.made++, car_set_of(c->model), (c->mods & 255) | life.outfit << 8, p->door, WHOM(p->in), WHOM(p->out1), WHOM(p->out2));
    }
    if (getin.on == GET_WALK) return 1;
    if (getin.n == 255) { if (!there || getin.made < DOOR_STEPS) return 1; }
    else if (getin.t < list[getin.n].cs * (TICKS / 100) || (next < GET_LEN && getin.made < DOOR_STEPS)) return 1;
    if (next >= GET_LEN) { getin_end(); return 1; }
    door_on = door_on == 1 ? 2 : 1;
    getin.n = (u8)next; getin.made = 0; getin.t = 0;
    getin_event(list[next].ev);
    return 1;
}
