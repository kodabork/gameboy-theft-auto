/* per-model handling check: drives each car model with drive() on flat open ground and prints
   0-60 mph time, top speed, braking distance from 60 mph and turning circle at 30 mph.
   Build from src/ like mission_test; run from build/. */
#include "game.c"
unsigned char tex_pixels[1 << 24];
const unsigned char spr_pixels[1 << 25];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
static const char *const names[] = {
    "tuner 00s (start)", "modern pony", "muscle coupe", "muscle fastback", "modern hatch", "90s hatch", "supercar",
    "90s tuner", "mid sedan", "90s sedan", "taxi", "large SUV", "crossover", "police cruiser", "compact sedan",
    "00s hatch", "crew pickup", "80s pickup", "cargo van", "90s wagon", "electric fastback", "luxury sedan",
    "minivan", "box truck", "land yacht", "ambulance", "00s sedan", "00s SUV", "00s pickup", "00s wagon",
    "90s taxi", "90s SUV", "90s minivan", "80s sedan", "80s wedge", "80s van", "classic pickup", "limousine",
    "police SUV" };
int main(void)
{
    nm_init(); render_init(); game_init();
    const int dt = TICKS / 20;
    printf("%-20s %7s %8s %8s %8s %6s\n", "model", "0-60 s", "top mph", "brake m", "circle m", "mass");
    for (int k = 0; k < CAR_NSETS; k++) {
        Car c; memset(&c, 0, sizeof c); c.model = (u16)(CAR_COUPE_BLUE + k * CAR_SET_FRAMES);
        nitro = 0;
        int t60 = -1, f;
        for (f = 0; f < 20 * 40; f++) {                     /* 40 s flat out */
            drive(&c, KEY_A, dt);
            if (t60 < 0 && c.speed >= Q8(M(26.8))) t60 = f;
        }
        int top = c.speed;
        /* braking from 60 mph */
        memset(&c, 0, sizeof c); c.model = (u16)(CAR_COUPE_BLUE + k * CAR_SET_FRAMES);
        c.vx = Q8(M(26.8)); c.speed = c.vx;
        long dist = 0;
        for (f = 0; f < 20 * 20 && c.speed > Q8(M(0.5)); f++) { drive(&c, KEY_B, dt); dist += c.vx / 20; }
        /* turning circle at 30 mph: steer, keep speed */
        memset(&c, 0, sizeof c); c.model = (u16)(CAR_COUPE_BLUE + k * CAR_SET_FRAMES);
        c.vx = Q8(M(13.4)); c.speed = c.vx;
        int h0 = c.head, turned = 0;
        for (f = 0; f < 20 * 20; f++) {
            int a = c.head >> 8, sp = Q8(M(13.4));
            c.vx = (sp >> 4) * icos(a) >> 10; c.vy = (sp >> 4) * isin(a) >> 10;
            int hp = c.head; drive(&c, KEY_LEFT, dt);
            int d = (c.head - hp) & (Q8(4096) - 1); if (d > Q8(2048)) d -= Q8(4096);
            turned += d; if (turned >= Q8(4096)) break;
        }
        (void)h0;
        double secs = (f + 1) / 20.0, circ = 13.4 * secs / 3.14159;   /* diameter */
        printf("%-20s %7.1f %8.0f %8.1f %8.1f %6d\n", (k < (int)(sizeof names / sizeof *names) ? names[k] : "borough car"), t60 < 0 ? 99.0 : (t60 + 1) / 20.0,
               top / 4096.0 * 2.237, dist / 4096.0, circ, handling[k].mass);
    }
    return 0;
}
