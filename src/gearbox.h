/* The gearbox you hear (v3.16): four to six gears, each as long as a real one, changed near the top revs on the gas and early off it,
   with a quarter of a second off the gas for every change. Only the sound knows about it; game.c and tools/engine_preview.c use it. */
typedef struct { int rev, t, wait, ease; u8 gear; } Gearbox;       /* t: of the change under way; wait: before the next one; ease: time off the gas */
typedef struct { u8 kind, tune, gears; } Motor;                    /* ENG_*, pitch (32 = as recorded), gears */
static const u16 gear_reach[3][6] = { { 76, 122, 182, 350 }, { 66, 100, 144, 195, 350 }, { 56, 85, 119, 157, 203, 350 } };     /* how fast each goes, 255 = the top speed;
   the last one is long: flat out the engine pulls at two thirds of its revs instead of droning at the limiter (v3.21), and nitro has revs left */
#define SHIFT (TICKS * 24 / 100)

static __attribute__((noinline)) void gearbox(Gearbox *b, const Motor *m, int v, int top, int gas, int slip, int dt)      /* v: 1/16 m/s, top: m/s */
{
    const int idle = engine_idle(m->kind), red = engine_top(m->kind), last = m->gears - 1; const u16 *reach = gear_reach[m->gears - 4];
    int at = v * 255 / (top * 17);
    if (at > 400) at = 400;
    if (b->gear > last) b->gear = (u8)last;
    b->ease = gas ? 0 : b->ease < TICKS * 4 ? b->ease + dt : b->ease;
    if (b->wait > 0) b->wait -= dt;
    if (b->t > 0) b->t -= dt;
    int to = at * red / reach[b->gear];
    if (b->wait <= 0) {
        const int g = b->gear; int n = g;
        if (g < last && to > (gas ? red * 15 / 16 : b->ease > TICKS ? red * 9 / 16 : red)) n = g + 1;
        else if (g && at * red / reach[g - 1] < (gas ? red * 11 / 16 : red * 7 / 16)) n = g - 1;
        if (n != g) { b->gear = (u8)n; b->t = SHIFT; b->wait = TICKS * 6 / 10; to = at * red / reach[n]; }
    }
    if (to > red) to = red;
    const int bite = idle + (red - idle) * (gas ? 6 : 0) / 16;     /* pulling away the clutch slips */
    if (to < bite) to = bite;
    if (slip && gas) { to += red >> 4; if (to > red) to = red; }   /* wheels spinning */
    if (!b->rev) b->rev = to;
    int k = dt * (b->t > 0 ? 9 : 14) >> 6; if (k > TICKS >> 6) k = TICKS >> 6;
    b->rev += (to - b->rev) * k / (TICKS >> 6);
    g_snd.engine_rpm = b->rev; g_snd.engine_set = m->kind; g_snd.engine_note = m->tune; g_snd.engine_gas = (u8)(gas && b->t <= 0);
    g_snd.engine_vol = b->t > 0 ? 22 : gas ? 40 : v < 16 ? 20 : 25;
}
