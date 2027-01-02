/* stands the player on a street corner for ten minutes of game time and counts street crimes */
#include <assert.h>
#include <string.h>
#include "game.c"
const unsigned char spr_pixels[1 << 25];
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
static void load_packs(void)
{
        { extern unsigned char dent_data[]; FILE *f = fopen("../build/dents.bin", "rb"); assert(f && fread(dent_data, 1, 1 << 20, f) > 100000); fclose(f); }
        { extern unsigned char hull_data[]; FILE *hf = fopen("../build/hulls.bin", "rb"); assert(hf && fread(hull_data, 1, 1 << 20, hf) > 100000); fclose(hf); }
        { extern unsigned char parts_data[]; FILE *f = fopen("../build/parts.bin", "rb"); assert(f && fread(parts_data, 1, 1 << 20, f) > 50000); fclose(f); }
        { extern unsigned char mod_data[], spr_pack[]; FILE *f = fopen("../build/mods.bin", "rb"); assert(f && fread(mod_data, 1, 4 << 20, f) > 1000); fclose(f);
          f = fopen("../build/sprpack.bin", "rb"); assert(f && fread(spr_pack, 1, 1 << 25, f) > 1000); fclose(f); f = fopen("../build/textures.bin", "rb"); assert(f && fread(tex_pixels, 1, sizeof tex_pixels, f) > 1000); fclose(f); }
}
int main(int argc, char **argv)
{
    FILE *tf = fopen("../build/terrain.bin", "rb"); fread(terrain_m, 1, sizeof terrain_m, tf); fread(terrain_r, 1, sizeof terrain_r, tf); fread(radar_map, 1, sizeof radar_map, tf); fclose(tf);
#ifdef NEWMAP
    { void nm_init(void); nm_init(); }         /* new map: load build/newmap/newmap.bin */
    if (argc > 1 && argv[1][0] == 's') {
        u16 day[256], live[256];
        for (int i = 0; i < 256; i++) day[i] = 0xffff;
        palette_build(day);
        for (int i = 0; i < 256; i++) assert(day[i] <= 0x7fff);
        for (int i = 0; i < 16; i++) {
            int slot = sky_slots[i];
            assert(slot < 8 || (slot >= 40 && slot <= 43) ||
                   (slot >= 88 && slot <= 94 && !(slot & 1)));
            for (int j = 0; j < i; j++) assert(slot != sky_slots[j]);
        }
        /* Every paired column must join its neighbour, including the
           wrap from bearing zero to 1023. Check both rows of each word. */
        /* Each cached pair of rows must agree across all eligible
           bearings, including the seam and columns with no common sky. */
        for (int y = 0; y < 40; y++) {
            int found = 0;
            u32 word = 0;
            for (int x = 0; x < 1024; x++) {
                assert(sky_common[x] <= 80 && !(sky_common[x] & 1));
                if (sky_common[x] <= y*2) continue;
                if (found) assert(word == sky_panorama[x*41+y]);
                word = sky_panorama[x*41+y];
                found = 1;
            }
        }
        /* Every short turn must preserve exactly the matching prefix,
           including turns crossing north. The same prefix applies in reverse. */
        FILE *turns = fopen("test_skyturn.bin", "rb");
        assert(turns);
        for (int d = 1; d <= 32; d++) {
            for (int x = 0; x < 1024; x++) {
                int y = (x+d) & 1023;
                int rows = fgetc(turns);
                assert(rows >= 0 && rows <= 80 && !(rows & 1));
                for (int k = 0; k < rows/2; k++)
                    assert(sky_panorama[x*41+k] == sky_panorama[y*41+k]);
                if (rows < 80)
                    assert(sky_panorama[x*41+rows/2] != sky_panorama[y*41+rows/2]);
            }
        }
        assert(fgetc(turns) == EOF);
        fclose(turns);
        int distinct = 0;
        for (int x = 0; x < 1024; x++) {
            for (int y = 0; y <= HORIZON; y++) {
                int shift = (y & 1) * 16;
                u16 pair = sky_panorama[x*41 + y/2] >> shift;
                u16 prev = sky_panorama[((x+1023)&1023)*41 + y/2] >> shift;
                assert((pair >> 8) == (prev & 255));
                distinct += (pair >> 8) != (pair & 255);
            }
        }
        assert(distinct > 0);
        for (int m = 0; m < 1440; m++) {
            for (int i = 0; i < 256; i++) live[i] = 0xffff;
            palette_tod(live, day, m);
            for (int i = 0; i < 252; i++) {
                assert(live[i] <= 0x7fff);
                if (m >= 450 && m <= 1050) assert(live[i] == day[i]);
            }
            for (int i = 252; i < 256; i++) assert(live[i] == 0xffff);
            for (int i = 0; i < 2; i++) {
                if (m == 0) assert(live[250+i] != live[i]);
                if (m == 720) assert(live[250+i] == live[i]);
            }
        }
        puts("All 1440 sky and city palettes restore cleanly and preserve HUD colours");
        return 0;
    }
    if (argc > 1 && argv[1][0] == 'g') {
        /* Verify the broad phase against the exact tables, including bridge
           segments with water on just one side and inclusive rail bounds. */
        const u8 *grid = NM_T(u8, COLLISION);
        int stride = NM_UNITS >> 8;
        assert(NM_LEN_COLLISION == stride*(NM_UNITS >> 6));
        for (int y = 0; y < NM_UNITS; y += 32)
            for (int x = 0; x < NM_UNITS; x += 32) {
                int tile = nm_index[(y >> 7) * (NM_UNITS >> 7) + (x >> 7)];
                int word;
                if (tile & 0x8000) {
                    word = tile & 0x7fff;
                    assert(word < NM_N_SEGS);
                } else {
                    assert(tile < NM_LEN_GROUND_DATA / 8);
                    int q = nm_tiles[tile * 4 + ((y >> 6) & 1) * 2 + ((x >> 6) & 1)];
                    assert(q & 0x8000 ? (q & 0x7fff) < NM_N_SEGS : q < NM_LEN_GROUND_QUADS / 8);
                    word = nm_word(tile, x, y);
                }
                int c = nm_cell(x, y), wet = c == NM_WATER;
                if (c < NM_JUNCTION) {
                    assert(~c == word && word < NM_N_SEGS);
                } else if (c == NM_JUNCTION) {
                    if (word != 0xff00 + 9 + MAT_ASPHALT * 8 && word != 0xff00 + 9 + MAT_TRIM * 8) {   /* plain, or in a building's shadow */ printf("junction word %x at %d,%d expect %x\n", word, x, y, 0xff00 + 9 + MAT_ASPHALT * 8); exit(1); }
                } else {
                    /* ARM samples the cell origin for mowing stripes and noise. */
                    static const int mat[] = { MAT_CONCRETE, MAT_WATER, MAT_GRASS, MAT_SAND,
                                               MAT_GRASS, MAT_SIDEWALK, MAT_GRASS };
                    int k = c - NM_LOT;
                    assert(k >= 0 && k < 7);
                    int shade = k == 4 ? ((x + y) >> 6) & 1 : k >= 5 || k == 0 || k == 3;   /* even colours since v2.33 but for the fairway's stripes */
                    assert(word == (c << 8) + 8 + mat[k] * 8 + shade);
                }
                if (c < NM_JUNCTION) {
                    const NmSeg *s = nm_seg_of(c);
                    wet = s->side0 == NM_WATER || s->side1 == NM_WATER;
                }
                if (wet && !(grid[(y >> 6)*stride + (x >> 8)] & (1 << ((x >> 6 & 3)*2)))) return 1;
            }
        for (int i = 0; i < NM_N_BLDS; i++) {
            const NmBld *b = &nm_blds[i];
            for (int y = b->y0 >> 6; y <= (b->y1 >> 6); y++)
                for (int x = b->x0 >> 6; x <= (b->x1 >> 6); x++)
                    if (!(grid[y*stride + (x >> 2)] & (2 << ((x & 3)*2)))) return 1;
        }
        /* Compare the camera's endpoint rejection and lazy sampling
           with individual collision queries around the whole map. */
        for (int a = 0; a < 4096; a++) {
            int tx = M(20) + (a * 7919) % (NM_UNITS - M(40));
            int ty = M(20) + (a * 12347) % (NM_UNITS - M(40));
            int c = icos(a), s = isin(a), n = 6 + a % 31;
            int q = 0;
            for (; q < n; q++) {
                int t = M(1) + q * M(0.5);
                if (world_point_blocked(tx - ((c * t) >> 14), ty - ((s * t) >> 14), M(0.6))) break;
            }
            assert(world_first_blocked(tx, ty, c, s, n, M(0.6)) == q);
        }
        /* The packed pair filter reserves a signed byte per axis.
           Check every model, including the longest pair in the fleet. */
        for (int i = 0; i < CAR_NSETS; i++)
            assert(2 * car_dims[i][0] + M(0.5) <= 127);
        /* Cover every offset within a grid cell, including wraparound
           at the 256 m boundary. All four inclusive corners must pass. */
        near_cars[0] = 0;
        n_near = 1;
        for (int x = 3968; x < 4224; x++)
        for (int y = 3968; y < 4224; y++) {
            cars[0].x = Q8(x);
            cars[0].y = Q8(y);
            pack_car_positions();
            for (int dx = -M(4.5); dx <= M(4.5); dx += M(9))
            for (int dy = -M(4.5); dy <= M(4.5); dy += M(9))
                assert(car_cells[((y + dy) >> 8) & 15] & (1u << (((x + dx) >> 8) & 15)));
        }
        puts("All vehicle bounds and pedestrian grid offsets passed");
        puts("Collision grid covers every water cell, building and rail");
        return 0;
    }
#endif
    game_init(); new_game_state(); gstate = GS_PLAY; for (int c = 0; c < NCHAINS; c++) prog[c] = chains[c].n;      /* free roam: every story told */
    if (argc > 1 && !strcmp(argv[1], "fleet")) {
        unsigned char road[CAR_NSETS] = {0}, parked[CAR_NSETS] = {0};
        for (int i = 0; i < 8192; i++) {
            int a = car_set_of(traffic_model());
            int b = car_set_of(random_model(park_models, sizeof park_models / sizeof park_models[0]));
            assert(a >= 0 && b >= 0);
            road[a] = parked[b] = 1;
        }
        for (int i = 39; i < CAR_NSETS; i++) {
            assert(road[i] && parked[i] && handling[i].top && car_dims[i][0] && car_lamps[i][4]);
            for (int j = 0; j < 100; j++) assert(spr_frames[i*100+j].w > 0);
        }
        for (int i = 0; i < GARAGE_BAYS; i++) garage.bay[i] = ((64+i)<<10) | (11*i);
        save_write(); memset(&garage, 0, sizeof garage);
        assert(save_read()); load_game();
        for (int i = 0; i < GARAGE_BAYS; i++) assert(garage.bay[i] == ((64+i)<<10) + 11*i);
        puts("All new vehicles spawn on roads and at curbs. Garage models 64 through 69 passed.");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "kits")) {
        static u16 buf[SCR_W * SCR_H + 2], views[4][SCR_W * SCR_H];
        static Sprite scene[MAX_SPRITES];
        Camera camera;
        int count;
        for (int set = 0; set < CAR_NSETS; set++) {
            Car *car = &cars[pl.in_car];
            car->model = set * CAR_SET_FRAMES;
            car->mods = 0; pl.money = 100000;
            for (int kit = 0; kit < 2; kit++) {
                garage_menu(0, KEY_SELECT, 0);
                assert(g_hud.tuning);
                garage_menu(0, KEY_DOWN, 0);
                garage_menu(0, KEY_DOWN, 0);
                if (kit) garage_menu(0, KEY_RIGHT, 0);
                garage_menu(0, KEY_A, 0);
                assert(car->mods == kit * 64);
                game_build_scene(&camera, scene, &count);
                assert(camera.focus >= 0 && camera.focus < count);
                Sprite *driver = &scene[camera.focus];
                assert(driver->mods == car->mods && car_set_of(driver->frame & 0x7fff) == set);
            }
            for (int road = 0; road <= 1; road++) {
                int frame = road ? scene[camera.focus].frame : garage_frame(set, 384);
                for (int kit = 0; kit < 2; kit++) {
                    memset(views[kit], 0, sizeof views[kit]);
                    draw_body(views[kit], frame, kit << 6, 120, road ? 132 : 70, road ? 128 : 0);
                    for (int prev = 0; prev < kit; prev++)
                        assert(memcmp(views[kit], views[prev], sizeof views[kit]));
                }
            }
            memset(buf, 0, sizeof buf);
            for (int angle = 0; angle < 4096; angle += 64) {
                int frame = garage_frame(set, angle);
                draw_body(buf+1, frame, 192, angle & 64 ? 239 : 0, 70, 0);
                assert(!buf[0] && !buf[SCR_W*SCR_H+1]);
            }
        }
        puts("Body parts and garage clipping passed for all vehicle sets");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "boost")) {
        Car *c = &cars[pl.in_car];
        c->model = garage_frame(5, 0) & 0x7fff;
        c->mods = 3 << 8;
        const int x = c->x, y = c->y, top = engine_top(motors[5].kind);
        for (int i = 0; i < 60; i++) {                      /* the revs climb and never pass the top */
            c->x = x; c->y = y; c->head = 0; c->vx = Q8(M(63)); c->vy = 0; c->spin = 0;
            nitro = 1000;
            game_update(KEY_A | KEY_L, TICKS / 30);
            assert(g_snd.engine_rpm <= top);
        }
        printf("Nitro: %d of %d revs\n", g_snd.engine_rpm, top);
        assert(g_snd.engine_rpm > top * 3 / 4 && g_snd.engine_rpm < top);      /* v3.21 (owner): high, but not sitting at the limiter */
        nitro = 0;                                          /* flat out without nitro: settled well below it, and steady */
        const int cruise = (handling_of(c->model)->top + 9) * 94 / 100; int lo = 99999, hi = 0;
        for (int i = 0; i < 150; i++) {
            c->x = x; c->y = y; c->head = 0; c->vx = Q8(M(cruise)); c->vy = 0; c->spin = 0;
            game_update(KEY_A, TICKS / 30);
            if (i >= 90) { if (g_snd.engine_rpm < lo) lo = g_snd.engine_rpm; if (g_snd.engine_rpm > hi) hi = g_snd.engine_rpm; }
        }
        printf("Flat out: %d to %d of %d revs\n", lo, hi, top);
        assert(lo > top / 2 && hi < top * 8 / 10 && hi - lo < top / 20);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "extras")) {
        /* v3.11: Roman's letters, 100 per cent, three saved games, the credits, the weather */
        for (int i = 0; i < NLETTERS; i++) assert(strlen(letter_text[i]) <= 40);
        for (int i = 0; i < NCREDITS; i++) assert(strlen(credit_lines[i]) <= 41);
        while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
        cars[pl.in_car].ai = AI_NONE; pl.in_car = -1;
        int cash = pl.money;
        for (int i = 0; i < NLETTERS; i++) {
            const NmLetter *l = &nm_letters[i];
            assert(!world_point_blocked(l->x, l->y, 4));
            pl.x = Q8(l->x); pl.y = Q8(l->y); pl.hp = 100; wanted = 0;
            for (int f = 0; f < 60 && letters_found() == i; f++) game_update(0, TICKS / 30);
            assert(letters_found() == i + 1);
        }
        assert(pl.money - cash == 45 * 200 + 1000 + 2000 + 4000 + 6000 + 20000);
        u8 all[NCHAINS] = {0}, biz[12] = {0}; assert(complete(all, 0, 0, biz, 0) == 0); memset(biz, 255, sizeof biz); all[0] = NMAIN;
        for (int c = 1; c < NCHAINS; c++) all[c] = chains[c].n;
        assert(complete(all, NLETTERS, 255, biz, 2) == 100 && complete(all, NLETTERS - 1, 255, biz, 2) < 100);
        /* the slots do not touch each other, and a letter belongs to its game */
        for (int k = 0; k < NSLOTS; k++) { opt.slot = (u8)k; pl.money = 100 + k; memset(extra.letters, 0, 8); extra.letters[0] = (u8)((1 << k) - 1); save_write(); save_write(); }
        opt.music = 1; opt.sfx = 0; opt.rain = 0; opt.slot = 2; opt_write();
        opt.music = 4; opt.slot = 0; opt_read(); assert(opt.music == 1 && opt.sfx == 0 && !opt.rain && opt.slot == 2);
        slots_look(); assert(slot_used == 7 && opt.slot == 2);
        for (int k = 0; k < NSLOTS; k++) { opt.slot = (u8)k; assert(save_read()); load_game(); assert(pl.money == 100 + k && letters_found() == k); }
        sram_sim[6144 + 1] ^= 7; opt_read(); assert(opt.music == 4 && opt.sfx == 2);
        /* the credits run to the end by themselves and put you back in your car, which must not have moved */
        for (int skip = 0; skip < 2; skip++) {
            game_new(); while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
            mstate = 0; g_hud.msg_t = g_hud.big_t = 0; credits_due = 1;
            Car was = cars[pl.in_car]; int px = pl.x, py = pl.y, car = pl.in_car, f = 0, shown = 0; Camera cam; int n; static Sprite sp[MAX_SPRITES];
            do {
                game_update(skip && f > 60 && (f & 1) ? KEY_START : 0, TICKS / 30); game_build_scene(&cam, sp, &n); assert(pl.hp > 0);
                shown |= credits_t; assert(!credits_t || game_rain() == 0);
            } while (++f < 6000 && (credits_t || credits_due));
            assert(shown && f < (skip ? 80 : ((NCREDITS * 11 + 170) / ROLL + 3) * 30) && gstate == GS_PAUSE && stats_page);
            assert(pl.in_car == car && pl.x == px && pl.y == py && cars[car].x == was.x && cars[car].model == was.model);
            for (int i = 0; i < 6 && gstate != GS_PLAY; i++) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
            assert(gstate == GS_PLAY);
        }
        /* it never rains at the start; showers begin and end softly and take a tenth to a quarter of the time */
        opt.rain = 1; st.slept = 0; int wet = 0, last = 0;
        for (int t = 0; t < 36000; t++) { st.play_s = t; int r = rain_look(); assert(r >= 0 && r <= 16 && r - last <= 1 && last - r <= 1 && (t > 300 || !r)); wet += r > 0; last = r; }
        assert(wet > 3600 && wet < 9000); opt.rain = 0; assert(!rain_look());
        printf("Letters, 100 per cent, saved games, options, credits and weather passed (rain %d%% of the time)\n", wet / 360);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "voices")) {
        /* v3.19: people say something, each line of a kind once before any comes back, never two at a time, and everything that should make them speak does */
        while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
        g_snd.sfx_vol = 2; say_t = say_pause = 0;
        for (int k = 0; k < VOICE_KINDS; k++) for (int w = 0; w < 2; w++) {
            const int n = voice_lines[k][w].n, a = voice_lines[k][w].first; if (!n) continue;
            u8 seen[32]; int last = -1;
            for (int r = 0; r < 40; r++) {
                memset(seen, 0, sizeof seen); said[k][w] = r ? said[k][w] : 0;
                for (int i = 0; i < n; i++) { say_t = say_pause = 0; assert(speak(k, w, plx(), ply(), SAY_NORMAL)); const int l = g_snd.say - 1 - a; assert(l >= 0 && l < n && (n < 3 || l != last)); if (!r) assert(!seen[l]); seen[l] = 1; last = l; assert(!speak(k, w, plx(), ply(), SAY_NORMAL)); }
            }
        }
        static Sprite sprites[MAX_SPRITES]; Camera cam; int n;
        #define TURN(keys) (g_snd.say = 0, pl.hp = 100, game_update(keys, TICKS / 30), game_build_scene(&cam, sprites, &n))
        #define QUIET() (say_t = say_pause = cop_say_t = 0, memset(dbg_said, 0, sizeof dbg_said))
        int all[VOICE_KINDS] = { 0 };
        #define HEARD(k, what) do { if (!dbg_said[k]) { printf("nobody spoke: %s\n", what); return 1; } for (int q = 0; q < VOICE_KINDS; q++) all[q] += dbg_said[q]; } while (0)
        mstate = 0; Car *me = &cars[pl.in_car]; const int mine = pl.in_car, px = M(2680), py = M(1425); me->ai = AI_NONE;
        #define CLEAR() do { for (int i = 0; i < MAX_CARS; i++) if (i != mine) cars[i].active = 0; for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0; ped_holes = 1; } while (0)
        #define AT(car, f) (Car *)(*(car) = (Car){ 0 }, (car)->model = CAR_SET_FRAMES, (car)->active = 1, (car)->x = Q8(px + (f)), (car)->y = Q8(py), (car))
        /* into the back of somebody's car */
        CLEAR(); QUIET(); me->x = Q8(px); me->y = Q8(py); me->head = 0; me->vx = me->vy = 0; { Car *c = AT(&cars[SLOT_MISSION], M(12)); c->ai = AI_TRAFFIC; }
        for (int f = 0; f < 120; f++) { Car *c = AT(&cars[SLOT_MISSION], M(12)); c->ai = AI_TRAFFIC; TURN(KEY_A); }
        HEARD(VOICE_RAGE, "a car you drive into");
        /* on foot in front of a car that cannot go on */
        pl.in_car = -1; me->active = 0; CLEAR(); pl.x = Q8(px + M(5)); pl.y = Q8(py); held_t = 0; QUIET();
        for (int f = 0; f < 300; f++) { Car *c = AT(&cars[SLOT_MISSION], 0); c->ai = AI_TRAFFIC; pl.x = Q8(px + M(5)); pl.y = Q8(py); TURN(0); }
        HEARD(VOICE_BLOCK, "a car you stand in front of"); assert(!dbg_said[VOICE_RAGE]);
        /* somebody you walk past; then you punch them, then a shot */
        CLEAR(); hello_t = 0; QUIET();
        #define SOMEBODY() do { Ped *p = &peds[0]; *p = (Ped){ 0 }; p->active = 1; p->type = P_CIV; p->model = civ_models[2]; p->hp = 100; p->state = S_WALK; p->x = pl.x + Q8(M(1.5)); p->y = pl.y; } while (0)
        for (int f = 0; f < 60; f++) { SOMEBODY(); TURN(0); }
        HEARD(VOICE_HELLO, "somebody you walk past");
        QUIET(); pl.weapon = 0; SOMEBODY(); hit_ped(&peds[0], 5, 0); HEARD(VOICE_HURT, "somebody you hit");
        QUIET(); pl.weapon = 1; SOMEBODY(); hit_ped(&peds[0], 5, 0); HEARD(VOICE_CRY, "somebody you shoot"); assert(!dbg_said[VOICE_HURT]); pl.weapon = 0;
        QUIET(); SOMEBODY(); panic(plx(), ply(), M(40)); HEARD(VOICE_SCARE, "somebody near a shot");
        /* a car taken with the driver in it */
        CLEAR(); QUIET(); { Car *c = AT(&cars[SLOT_MISSION], 0); c->ai = AI_TRAFFIC; pl.x = Q8(px); pl.y = Q8(py - M(2.5)); door_use(); }
        for (int f = 0; f < 200; f++) { cars[SLOT_MISSION].active = 1; TURN(0); }
        HEARD(VOICE_JACK, "a driver you pull out");
        /* chased in the car, caught on foot */
        if (pl.in_car < 0) { AT(&cars[SLOT_MISSION], 0); pl.x = Q8(px); pl.y = Q8(py - M(2.5)); toggle_car(); for (int f = 0; f < 200 && pl.in_car < 0; f++) TURN(0); }
        assert(pl.in_car >= 0);
#define COPCAR_BESIDE() do { Car *q = &cars[pl.in_car]; q->dmg = 0; q->x = Q8(px); q->y = Q8(py); CLEAR(); Car *c = AT(&cars[SLOT_POLICE0], 0); c->x = Q8(px + M(6)); c->police = 1; c->crew = 2; wanted = 2; wanted_cool = lost_t = 0; pl.arrest_t = 0; } while (0)
        QUIET(); for (int f = 0; f < 30 * 40; f++) { COPCAR_BESIDE(); cars[pl.in_car].vx = cars[pl.in_car].vy = cars[pl.in_car].speed = 0; frame_no++; speak_update(546); }
        assert(!dbg_said[VOICE_COPCAR] && !dbg_said[VOICE_SLOW]);            /* a car that stands: nothing to call */
        for (int f = 0; f < 30 * 60; f++) { COPCAR_BESIDE(); cars[pl.in_car].speed = Q8(M(6)); frame_no++; speak_update(546); }
        assert(!dbg_said[VOICE_SLOW]); HEARD(VOICE_COPCAR, "the police car beside a moving car");
        for (int f = 0; f < 30 * 200; f++) { COPCAR_BESIDE(); cars[pl.in_car].speed = Q8(M(20)); frame_no++; speak_update(546); }
        HEARD(VOICE_SLOW, "the police car beside a fast one");
        if (pl.in_car >= 0) { cars[pl.in_car].vx = cars[pl.in_car].vy = cars[pl.in_car].speed = 0; toggle_car(); }
        CLEAR(); pl.x = Q8(px); pl.y = Q8(py);
        for (int armed = 1; armed >= 0; armed--) {          /* nobody tells a man on foot to stop his car, or one without a gun to drop it */
            QUIET(); pl.owned = 31; pl.ammo[1] = 50;
            for (int f = 0; f < 30 * 60; f++) { wanted = 1; wanted_cool = lost_t = 0; pl.arrest_t = 0; pl.weapon = (u8)armed; if (f % 200 == 0) { CLEAR(); SOMEBODY(); peds[0].type = P_COP; peds[0].state = S_CHASE; } TURN(0); }
            assert(!dbg_said[VOICE_COPCAR]); HEARD(armed ? VOICE_GUN : VOICE_COP, armed ? "an officer to an armed man" : "an officer to an unarmed man"); if (!armed) assert(!dbg_said[VOICE_GUN]);
        }
        QUIET(); for (int f = 0; f < 30 * 120 && pl.dead_t <= 0; f++) { wanted = 1; wanted_cool = lost_t = 0; if (!dbg_said[VOICE_COP]) pl.arrest_t = 0; if (f == 300) { SOMEBODY(); peds[0].type = P_COP; peds[0].state = S_CHASE; } TURN(0); }
        HEARD(VOICE_COP, "an officer on foot"); HEARD(VOICE_BUST, "the one who arrests you");
        /* a hard crash with somebody watching: the driver is you, so it is the watcher who speaks */
        for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0;
        wanted = 0; heat = 0; pl.dead_t = 0; pl.arrest_t = 0; pl.in_car = mine; me->active = 1; me->ai = AI_NONE; me->dmg = 0; me->burn = 0; CLEAR(); QUIET();
        me->x = Q8(px); me->y = Q8(py); me->head = 0; me->vx = Q8(M(25)); me->vy = 0; me->speed = Q8(M(25)); pl.x = me->x; pl.y = me->y;
        for (int f = 0; f < 60 && !dbg_said[VOICE_WOW]; f++) { Car *c = AT(&cars[SLOT_MISSION], M(9)); c->ai = AI_NONE; SOMEBODY(); peds[0].y = pl.y + Q8(M(6)); TURN(KEY_A); }
        HEARD(VOICE_WOW, "somebody who sees you crash");
        /* a till held up */
        for (shop_cur = 0; shop_cur < nshops && shops[shop_cur].type != 1; shop_cur++) ;
        QUIET(); gstate = GS_SHOP; shop_rob = 0; shop_away = 1; pl.owned = 31; pl.weapon = 1; pl.ammo[1] = 50; mstate = 0;
        for (menu_sel = 0; menu_sel < 12 && !shop_rob; ) { const int was = menu_sel; shop_update(0, 0, TICKS / 30); if (menu_sel >= g_hud.menu_n) break; if (!strncmp(g_hud.menu_item[menu_sel], "ROB", 3)) shop_update(KEY_A, KEY_A, TICKS / 30); menu_sel = was + 1; }
        HEARD(VOICE_ROB, "the one behind the till"); shop_leave();
        memcpy(dbg_said, all, sizeof all);
        for (int k = 0; k < VOICE_KINDS; k++) printf("%d%s", dbg_said[k], k + 1 < VOICE_KINDS ? " " : " times said\n");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "club")) {
        /* v3.20: the club from the title and from the street: only free things from the title, every picture of every dancer, and back where you came from */
        static u16 fb[SCR_W * SCR_H + 2];
        #define STEP(keys) (game_update(keys, TICKS / 30), hud_draw(fb))
        #define PRESS(keys) (STEP(keys), STEP(0))
        while (gstate == GS_DIALOG) PRESS(KEY_A);
        for (int title = 1; title >= 0; title--) {
            const int money = pl.money, station = g_snd.station, radio = g_snd.radio_on;
            if (title) { gstate = GS_TITLE; title_sub = 1; menu_sel = 3; STEP(0); PRESS(KEY_A); }
            else { for (shop_cur = 0; shops[shop_cur].type != SHOP_CLUB; shop_cur++) ; gstate = GS_SHOP; menu_sel = 0; club_enter(); STEP(0); }
            assert(gstate == GS_SHOP && shops[shop_cur].type == SHOP_CLUB && g_hud.menu_n == (title ? 2 : g_hud.menu_n) && g_hud.menu_n >= 2);
            for (int d = 0; d < 3; d++) {                                /* with the music off the clock has to run by itself */
                static u8 seen[96]; memset(seen, 0, sizeof seen); g_snd.music_vol = 0;
                if (!d) PRESS(KEY_A); else PRESS(KEY_RIGHT);
                assert(g_hud.club_booth == 2);
                int was = g_hud.club_fr, n = 0;
                for (int f = 0; f < 30 * 13; f++) { STEP(0); assert((unsigned)g_hud.club_fr < 96); seen[g_hud.club_fr] = 1; const int go = (g_hud.club_fr - was + 96) % 96; assert(go <= 2); was = g_hud.club_fr; }
                for (int k = 0; k < 96; k++) n += seen[k];
                assert(n > 70);
            }
            g_snd.music_vol = 4; PRESS(KEY_B); assert(!g_hud.club_booth && gstate == GS_SHOP);
            for (int f = 0; f < 60; f++) { music_phase = (music_phase + 20000) & 0x7ffff; STEP(0); }        /* the room, on the beat */
            PRESS(KEY_DOWN); PRESS(KEY_A); assert(g_hud.floor_mode == 1); PRESS(KEY_B); assert(!g_hud.floor_mode && gstate == GS_SHOP);
            PRESS(KEY_B); assert(gstate == (title ? GS_TITLE : GS_PLAY) && !title_mini && !g_hud.shop && pl.money == money && g_snd.station == station && g_snd.radio_on == radio && g_snd.music_vol == opt.music);
            if (title) { assert(title_sub == 1 && menu_sel == 3); gstate = GS_PLAY; g_hud.title = 0; title_sub = 0; }
        }
        puts("The club passed: from the title and from the street, all dances, show camera, dance floor");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "cardoors")) {
        /* v3.18: in and out of every car, at both doors, with somebody in it and without (the driver always on the left), from in front, behind and beside */
        FILE *f = fopen("../build/doors.bin", "rb"); assert(f && fread(door_data, 1, 1 << 18, f) > 100000); fclose(f);
        static Sprite sprites[MAX_SPRITES]; Camera cam; int n, shown = 0, longest = 0, rode = 0, atonce = 0;
        while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
        cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; mstate = 0;
        const int px = M(2680), py = M(1425);
        for (int set = 0; set < CAR_NSETS; set++) for (int how = 0; how < 6; how++) {
            for (int i = 0; i < MAX_CARS; i++) cars[i].active = 0;
            for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0;
            ped_holes = 1;
            Car *c = &cars[SLOT_MISSION]; *c = (Car){ 0 }; c->model = (u16)(set * CAR_SET_FRAMES); c->active = 1; c->x = Q8(px); c->y = Q8(py); c->head = Q8((set * 37 + how * 500) & 4095); c->ai = how & 1 ? AI_TRAFFIC : AI_NONE;
            int hl, hw, x, y; dims_of(c->model, &hl, &hw);
            car_point(c, how < 2 ? 0 : how < 4 ? -hl - 4 : hl + 4, how < 2 ? (how ? -1 : 1) * (hw + M(0.8)) : how & 1 ? 5 : -5, &x, &y);
            pl.x = Q8(x); pl.y = Q8(y); pl.hp = 100; wanted = 0; heat = 0; g_hud.msg_t = 0; opt.rain = 0; cam_ang = pl.head = Q8(rnd() & 4095);
            if (near_car() != SLOT_MISSION) { car_point(c, 0, hw + M(0.8), &x, &y); pl.x = Q8(x); pl.y = Q8(y); }      /* a truck's ends are too far from its middle */
            for (int k = 0; k < 5; k++) { game_update(0, TICKS / 30); c->active = 1; for (int i = 0; i < MAX_CARS; i++) if (i != SLOT_MISSION) cars[i].active = 0; c->x = Q8(px); c->y = Q8(py); c->speed = 0; }
            door_use();
            if (getin.on != GET_WALK) { assert(pl.in_car == SLOT_MISSION || near_car() < 0); pl.in_car = -1; atonce++; continue; }      /* a house is in the camera's way on that side: at once, as ever */
            int t = 0, out = 0, two = 0;
            while (getin.on && t < 200) { game_update(0, TICKS / 30); game_build_scene(&cam, sprites, &n); assert(pl.in_car < 0 || !getin.on); if (door_on > 0) shown++; t++;
                if (getin.on) { const int a = c->head >> 8, dx = plx() - (c->x >> 8), dy = ply() - (c->y >> 8), f0 = (dx * icos(a) + dy * isin(a)) >> 14, l0 = (dy * icos(a) - dx * isin(a)) >> 14; assert(getin.on == GET_IN ? (getin.side ? -l0 : l0) >= hw && (!(how & 1) || (getin.side ? getin.far : getin.who) >= 0) : iabs(f0) > hl - 5 || iabs(l0) > hw - 5); two |= getin.who >= 0 && getin.far >= 0; } }      /* round the car, not through it */
            assert(pl.in_car == SLOT_MISSION && !door_on && t > 15 && t < 190); if (t > longest) longest = t;
            for (int i = 0; i < MAX_PEDS; i++) out += peds[i].active && peds[i].state == S_FLEE;
            assert(out == (how & 1) * (1 + two));
            for (int k = 0; k < 20; k++) { game_update(0, TICKS / 30); game_build_scene(&cam, sprites, &n); }
            door_use(); if (getin.on != GET_OUT) { assert(pl.in_car < 0); continue; }
            for (t = 0; getin.on && t < 200; t++) { game_update(0, TICKS / 30); game_build_scene(&cam, sprites, &n); }
            assert(pl.in_car < 0 && !door_on && t > 15 && t < 70 && !world_point_blocked(plx(), ply(), 2)); rode++;
        }
        assert(shown > rode * 20 && atonce * 6 < rode);
        printf("Car doors passed: in and out %d times, %d more at once, at most %d turns\n", rode, atonce, longest);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "dents")) {
        /* v3.22: every car is knocked about and drawn from all round, near and far, braking, at night, in paint; repaired, it is straight again */
        load_packs();
        static Sprite sprites[MAX_SPRITES]; static u16 fb[SCR_W * SCR_H + 64]; Camera cam; int n, bent = 0, straight = 0, drawn = 0, lost = 0, hung = 0;
        static u16 pal2[256]; palette_build(pal2); render_init();
        while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
        mstate = 0; if (pl.in_car < 0) pl.in_car = 0;
        const int px = M(2680), py = M(1425);
        for (int set = 0; set < CAR_NSETS; set++) {
            for (int i = 0; i < MAX_CARS; i++) cars[i].active = i == pl.in_car;
            for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0;
            Car *c = &cars[pl.in_car]; c->model = (u16)(set * CAR_SET_FRAMES); c->x = Q8(px); c->y = Q8(py); c->vx = c->vy = c->speed = 0; c->mods = set % 3 ? 0 : 1 + set % 7; c->dmg = 500; c->burn = 0;
            int hl, hw; dims_of(c->model, &hl, &hw); wanted = 0; heat = 0; opt.rain = 0; pl.hp = 100;
            for (int k = 0; k < 8; k++) { int x, y; car_point(c, k & 1 ? hl : -hl, (k & 2 ? 1 : -1) * hw, &x, &y); car_dent(c, x, y, k & 4 ? 1024 : -1024, k & 1 ? 300 : -300, 5 + k * 4, 240); }
            dent_bend(99); const int can = !!dent_look; if (can) bent++; else straight++;
            for (int k = 0; k < 90; k++) {
                c->head = Q8((k * 190) & 4095); cam_ang = Q8((k * 190 + (k < 60 ? k * 20 : k * 60)) & 4095); c->brk = (c->brk & ~1) | (k >> 3 & 1); st.slept = k / 30 * 9 * 60;
                c->x = Q8(px); c->y = Q8(py); pl.x = c->x; pl.y = c->y; c->dmg = 500; c->active = 1;
                game_build_scene(&cam, sprites, &n); memset(fb, 0, sizeof fb); render_prep(&cam, sprites, n); render_frame(fb, &cam, sprites, n);
                for (int i = SCR_W * SCR_H; i < SCR_W * SCR_H + 64; i++) assert(!fb[i]);
                int got = 0; for (int i = 0; i < n; i++) got += !!(sprites[i].mods & SPR_DENT); assert(got <= 1 && (can || !got)); drawn += got; lost += can && k > 20 && !got;
            }
            c->dmg = 0; game_build_scene(&cam, sprites, &n); assert(!dent_look && !dent_at);
            /* hit at one end, nothing shows at the other (owner); saved and loaded, or out of the garage, it is dented in the same places */
            for (int k = 0; can && k < 24; k++) {
                const int end = k & 1 ? 1 : -1, v = 6 + k; int x, y, x1, y1; c->dmg = 300; c->head = Q8(k * 170); dent_clear(); dent_car = 0;
                const int a = c->head >> 8; car_point(c, end * hl, (k % 3 - 1) * hw * 2 / 3, &x, &y); x1 = -end * icos(a) >> 4; y1 = -end * isin(a) >> 4;
                car_dent(c, x, y, x1, y1, v, 240); dent_bend(99);
                assert(dent_only_at(end));
                const int was = car_hurt(c); assert(was && !(was & (end > 0 ? 0x3bf3 : 0x5cfc)));
                car_dents_again(c, was); assert(car_hurt(c) == was);
            }
            /* and with everything hanging from it: from all round, at all speeds, in the nets of the address checker; nothing keeps it after a repair */
            for (int k = 0; can && k < 60; k++) {
                c->dmg = 300; c->active = 1; if (k % 20 == 0) { c->mods = k / 20 * 2; car_dents_again(c, k == 20 ? 0x55aa : 0x79ff); assert(car_hurt(c) == (k == 20 ? 0x55aa : 0x79ff)); hung += !!(loose_on & 63); }
                for (int i = 0; i < 6; i++) loose_move(k * 2, k % 7 * 40 - 120, k % 5 * 60 - 120);
                c->head = Q8((k * 190) & 4095); cam_ang = Q8((k * 190 + k * 67) & 4095); c->x = Q8(px); c->y = Q8(py); pl.x = c->x; pl.y = c->y;
                game_build_scene(&cam, sprites, &n); memset(fb, 0, sizeof fb); render_prep(&cam, sprites, n); render_frame(fb, &cam, sprites, n);
                for (int i = SCR_W * SCR_H; i < SCR_W * SCR_H + 64; i++) assert(!fb[i]);
            }
            c->dmg = 0; game_build_scene(&cam, sprites, &n); assert(!dent_look && !loose_on);
            for (int i = 0; i < n; i++) assert(!(sprites[i].mods & SPR_DENT));
        }
        if (!(straight == 3 && bent == CAR_NSETS - 3 && drawn > bent * 40)) fprintf(stderr, "bent %d straight %d drawn %d lost %d\n", bent, straight, drawn, lost);
        assert(straight == 3 && bent == CAR_NSETS - 3 && drawn > bent * 40 && hung == bent * 3);
        printf("Dents passed: %d cars bend, %d big trucks do not, %d bent pictures drawn, %d times not at hand\n", bent, straight, drawn, lost);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "flips")) {
        /* v3.22: every car is struck from the side, falls, comes to rest and is drawn on the way from near and far, burnt ones too; you steer yours back onto its wheels */
        load_packs();
        static Sprite sprites[MAX_SPRITES]; static u16 fb[SCR_W * SCR_H + 64]; Camera cam; int n, tipped = 0, feet = 0, side = 0, roof = 0, drawn = 0, back = 0, longest = 0, never = 0;
        static u16 pal2[256]; palette_build(pal2); render_init();
        while (gstate == GS_DIALOG) { game_update(KEY_A, TICKS / 30); game_update(0, TICKS / 30); }
        mstate = 0; if (pl.in_car < 0) pl.in_car = 0;
        const int me = pl.in_car, px = M(2680), py = M(1425);
        for (int run = 0; run < CAR_NSETS * 2; run++) {
            const int set = run % CAR_NSETS, mine = run >= CAR_NSETS;
            for (int k = 0; k < NTIP; k++) if (tip[k].car) tip_end(k);
            for (int i = 0; i < MAX_CARS; i++) cars[i].active = i == me;
            Car *c = &cars[me]; c->model = (u16)(set * CAR_SET_FRAMES); c->x = Q8(px); c->y = Q8(py); c->vx = c->vy = c->speed = 0; c->mods = 0; c->dmg = 0; c->burn = 0; c->lean = 0; pl.in_car = me; gstate = GS_PLAY;
            wanted = 0; heat = 0; pl.hp = 100; if (!mine) c->x = Q8(px - M(9) - M(run % 5));
            if (!mine) { c = &cars[me + 1 + run % 3]; *c = (Car){ 0 }; c->active = 1; c->model = (u16)(set * CAR_SET_FRAMES); c->x = Q8(px); c->y = Q8(py); c->ai = run & 1 ? AI_TRAFFIC : AI_NONE; }
            c->head = Q8(run * 777 & 4095); const int a = c->head >> 8, sd = run & 2 ? 1 : -1;
            if (run % 7 == 3 && !mine) { burning = 1; car_explode(c); pl.hp = 100; } else { const int dv = Q8(M(13 + run % 9)); car_add_vel(c, (dv >> 10) * (-isin(a) * sd >> 4), (dv >> 10) * (icos(a) * sd >> 4)); tip_hit(c, -isin(a) * sd >> 4, icos(a) * sd >> 4, dv); }
            if (!IS_TIPPED(c)) { assert(!hull_can(set) || run % 7 != 3 || mine); never++; continue; }
            tipped++; int t = 0;
            for (; t < 30 * 12; t++) {
                const int k = tip_of(c); if (k < 0 || tip[k].still >= 24) break;
                for (int i = 0; i < MAX_CARS; i++) if (&cars[i] != c && i != me) cars[i].active = 0;
                pl.hp = 100; gstate = GS_PLAY; if (!IS_WRECK(c) && c->dmg > 500) c->dmg = 500;
                game_update(0, TICKS / 30); assert(tip[k].y > -2000 && tip[k].y < 8000 && iabs(tip[k].w) < 20000);
                game_build_scene(&cam, sprites, &n); render_prep(&cam, sprites, n); render_frame(fb, &cam, sprites, n); for (int i = 0; i < n; i++) drawn += (sprites[i].mods & SPR_LEANS) == 0x8000;
            }
            assert(t < 30 * 12); if (t > longest) longest = t;
            const int k = tip_of(c), r = k < 0 ? 0 : tip[k].roll >> 8 & 4095;
            if (r < 300 || r > 3796) feet++; else if (r > 1500 && r < 2596) roof++; else side++;
            if (k >= 0 && mine && !IS_WRECK(c)) {                                 /* rock it */
                for (t = 0; t < 30 * 25 && IS_TIPPED(c); t++) { c->dmg = 0; c->burn = 0; pl.hp = 100; gstate = GS_PLAY; pl.in_car = me; for (int i = 0; i < MAX_CARS; i++) if (i != me) cars[i].active = 0; game_update(r > 2048 ? KEY_RIGHT : KEY_LEFT, TICKS / 30); }
                back += !IS_TIPPED(c); if (getenv("V")) printf("set %d r %d -> %d\n", set, r, IS_TIPPED(c) ? tip[k].roll >> 8 & 4095 : 0);
                if (IS_TIPPED(c)) { const int was = pl.in_car; door_use(); assert(pl.in_car < 0); pl.in_car = was; c->lean = 0; }
            }
            if (c->lean == TIPPED) { c->active = 0; game_update(0, TICKS / 30); c->lean = 0; }
        }
        printf("Flips passed: %d knocked over, %d never; %d on their wheels again, %d on a side, %d on the roof, %d rolled back; at most %d turns, drawn %d times\n", tipped, never, feet, side, roof, back, longest, drawn); fflush(stdout);
        assert(tipped > 100 && side > 10 && roof > 10 && back > 40 && drawn > tipped * 20);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "longrun")) {
        load_packs();
        static Sprite sprites[MAX_SPRITES];
        static u32 radar[64 * 8], beam[SCR_H];
        static u16 levels[SCR_H];
        Camera cam;
        int n;
        for (int f = 0; f < 30 * 1800; ++f) {
            int keys = (f / 90) % 3 ? KEY_A : KEY_B;
            if (f % 180 < 42) keys |= (f / 180) % 2 ? KEY_LEFT : KEY_RIGHT;
            game_update(keys, (f + 1) * TICKS / 30 - f * TICKS / 30);
            game_build_scene(&cam, sprites, &n);
            assert(n >= 0 && n <= MAX_SPRITES);
            radar_build(radar, f & 7);
            game_beam(beam, levels, &cam);
            assert(game_tod() == (540 + (f + 1) / 30) % 1440);
        }
        puts("30 minutes of simulated free roam passed");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "distances")) {
        /* People can be moved between game_update and game_crowd (missions, respawns, arrests, police getting
           out). update_peds must judge them by where they are now, not by who had the slot before (v2.36). */
        Car car = { .x = pl.x, .y = pl.y };
        peds[0].active = 0;
        for (int i = PED_CREW0; i < MAX_PEDS; i++) peds[i].active = 0;
        { u32 live[LIVE_WORDS]; cars_look(live); }
        eject_driver(&car, 0, 0, 0);
        crew_exit(&car);
        assert(peds[0].active && peds[PED_CREW0].active);
        /* a mission target put down 30 m away, in a slot that was last seen next to the player */
        Ped *p = &peds[PED_MISSION0];
        p->x = pl.x + Q8(M(2)); p->y = pl.y; p->model = PED_COP; p->type = P_TARGET; p->state = S_IDLE;
        p->active = 1; p->hp = 100; p->down = 0; p->rag = 0; p->crim = 0; p->tgt = -1;
        { u32 live[LIVE_WORDS]; cars_look(live); }
        p->x = pl.x + Q8(M(30));
        /* and a street person who was far away, now 5 m from the player: stays there */
        Ped *q = &peds[1];
        q->active = 1; q->state = S_IDLE; q->type = P_CIV; q->down = 0; q->rag = 0; q->stun = 0;
        q->x = pl.x + Q8(M(200)); q->y = pl.y;
        { u32 live[LIVE_WORDS]; cars_look(live); }
        q->x = pl.x + Q8(M(5));
        const int qx = q->x;
        update_peds(TICKS / 30);
        assert(p->active && p->state == S_IDLE);
        assert(q->active && q->x == qx);
        p->x = pl.x + Q8(M(6));                 /* near for real: runs */
        update_peds(TICKS / 30);
        assert(p->state == S_FLEE);
        Ped *cop = &peds[PED_CREW0];
        cop->x = peds[0].x; cop->y = peds[0].y; cop->tgt = 0;
        peds[0].crim = 1;
        street_copchase(cop, TICKS / 20);
        assert(cop->tgt == -1);
        puts("People moved between the passes are judged by where they are now");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "doors")) {
        /* Alternate camera and radar queries right at the cache limits.
           Compare the ordered matches with a full shop scan. */
        assert(nshops > 0);
        for (int i = 0; i < nshops; i++)
        for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2) {
            local_shops.count = -1;
            int x0 = shops[i].x + sx * M(104), y0 = shops[i].y + sy * M(104);
            nearby_shops(x0, y0);
            for (int step = -1; step <= 1; step++) {
                int x = x0 - sx * (M(32) + step), y = y0 - sy * (M(32) + step);
                int n = nearby_shops(x, y);
                for (int k = 1; k < n; k++) assert(local_shops.ids[k-1] < local_shops.ids[k]);
                for (int j = 0; j < nshops; j++) {
                    if (iabs(shops[j].x-x) > M(72) || iabs(shops[j].y-y) > M(72)) continue;
                    int k = 0;
                    while (k < n && local_shops.ids[k] != j) k++;
                    assert(k < n);
                }
            }
        }
        puts("Shop cache includes every radar and door candidate across its 32 m boundary");
        return 0;
    }
    if (argc > 1 && argv[1][0] == 'p') {
        /* Every mirrored direction must stay in its own motion block. */
        for (int d = 0; d < 16; d++) {
            int base = PED_PLAYER + (d > 8 ? 16-d : d)*PED_DIR_FRAMES;
            for (int k = 0; k < PED_CYCLE; k++) {
                int phase = k*512/PED_CYCLE;
                int walk_id = ped_frame(PED_PLAYER, d*256, 1, 0, 0, phase, 0);
                int run_id = ped_frame(PED_PLAYER, d*256, 1, 1, 0, phase, 0);
                assert((walk_id & 0x7fff) == base + PED_IDLE + k);
                assert((run_id & 0x7fff) == base + PED_IDLE + PED_CYCLE + k);
                assert(!!(walk_id & 0x8000) == (d > 8));
            }
        }
        for (int base = PED_GREY; base < BLOOD_POOL; base += PED_BLOCK) {
            for (int d = 0; d < 4; d++)
                for (int angle = 0; angle < 4096; angle += 64) {
                    int id = ped_tumble_frame(base,d*1024,angle);
                    assert((id & 0x7fff) >= base + PED_TUMBLE);
                    assert((id & 0x7fff) < base + PED_BLOCK);
                    assert(!!(id & 0x8000) == (d == 3));
                }
        }
        for (int k = 0; k < 2; k++) {
            Ped landing = {0};
            landing.x = pl.x; landing.y = pl.y;
            landing.rag = landing.down = 1;
            landing.rang = k ? 3072 : 1024;
            update_ragdoll(&landing,TICKS/20);
            assert(!landing.rag && landing.down && landing.head == Q8(k*2048));
        }
        Camera camera;
        Sprite scene[MAX_SPRITES];
        int count;
        pl.in_car = -1;
        cam_ang = pl.head = 0;
        n_near = 0;
        const int px0 = pl.x, py0 = pl.y;
        for (int k = 0; k < 2; k++) {       /* v3.16: LEFT faces left as seen from the camera, RIGHT right, without going past it */
            const int goal = k ? 3072 : 1024; int old = 4096;
            pl.head = 0;
            for (int i = 0; i < 20; i++) {
                walk(k ? KEY_RIGHT : KEY_LEFT, TICKS/20);
                int d = iabs(angdiff(pl.head >> 8, goal)); assert(d <= old); old = d;
            }
            assert(old <= 2);
        }
        follow_on_foot(0, TICKS/20); assert(cam_ang == 0);      /* the view stays while you stand */
        pl.head = Q8(2048);
        for (int i = 0; i < 200; i++) {
            int old = cam_ang >> 8;
            follow_on_foot(Q8(2), TICKS/20);
            assert(iabs(angdiff(cam_ang >> 8, old)) <= 80);
        }
        assert(iabs(angdiff(cam_ang >> 8, 2048)) <= 12);
        cam_ang = pl.head = 0; foot_stop(); follow_on_foot(0, TICKS/20);
        for (int i = 0; i < 60; i++) { walk(KEY_DOWN, TICKS/20); follow_on_foot(Q8(2), TICKS/20); }     /* DOWN: about turn, and straight on */
        assert(iabs(angdiff(pl.head >> 8, 2048)) < 80 && iabs(angdiff(cam_ang >> 8, 2048)) < 80);
        foot_stop(); follow_on_foot(0, TICKS/20); pl.x = px0; pl.y = py0;
        cam_ang = Q8(4080); pl.head = Q8(16);
        follow_on_foot(Q8(2), TICKS/20);
        assert(cam_ang > Q8(4080));
        follow_on_foot(0, TICKS/20);
        assert(foot_travel == 0);
        cam_ang = pl.head = cars[0].head;  /* Face along the road, clear of the wall. */
        for (foot_view = VIEW_CLOSE; foot_view < VIEW_COUNT; foot_view++) {
            /* Let the boom settle after changing zoom. */
            for (int i = 0; i < 30; i++) game_build_scene(&camera, scene, &count);
            assert(camera.focus_z == M(5) + foot_view * M(0.625));   /* v2.3 distances: 5, 5.625, 6.25 m */
            assert((camera.h - ground_h(plx(), ply())) * 5 == camera.focus_z * 2);
            for (int down = 0; down < 2; down++) {
                pl.dead_t = down*TICKS; pl.dead_kind = 0;
                game_build_scene(&camera, scene, &count);
                assert(count > 0);
                assert(camera.focus == 0 && camera.focus_z == cam_dist);
                assert(camera.c == icos(cam_ang >> 8) && camera.s == isin(cam_ang >> 8));
                int dx = plx() - camera.x, dy = ply() - camera.y;
                assert(iabs(dx*camera.s - dy*camera.c) < 2*16384);  /* Q14 rounding */
                int id = scene[0].frame & 0x7fff;
                assert(id >= PED_PLAYER && id < PED_PLAYER + PED_TUMBLE);
                assert((id >= PED_PLAYER + PED_DOWN) == down);
            }
        }
        pl.dead_t = 0; foot_view = VIEW_FAR;
        for (int i = 0; i < 40; i++) { frame_time += TICKS/30; game_build_scene(&camera, scene, &count); }
        for (int in = 1; in >= 0; in--) {   /* into free aim and out: no jump, and over in under a third of a second */
            free_aim = in;
            for (int i = 0; i < 10; i++) {
                int d = cam_dist, sh = aim_sh; frame_time += TICKS/30; game_build_scene(&camera, scene, &count);
                assert(iabs(cam_dist - d) <= M(0.75) && iabs(aim_sh - sh) <= 3);
            }
            assert(iabs(cam_dist - (in ? M(3.4) : M(6.25))) <= 2 && iabs(aim_sh - (in ? M(0.8) : 0)) <= 1);
        }
        puts("NPC tumbles, landing directions and all three player camera modes passed");
        return 0;
    }
    if (argc > 1 && argv[1][0] == 'b') {
        /* Start with no other traffic so every model has the same test street. */
        for (int i = 1; i < ncars; i++) cars[i].active = 0;
        for (int i = 0; i < MAX_PEDS; i++) peds[i].active = 0;
        pl.money = 3141; st.play_s = 19; cst.tips = 80;
        assert(!save_read());
        save_write(); assert(save_read()); load_game();
        assert(pl.money == 3141 && st.play_s == 19 && cst.tips == 80);
        assert(pl.in_car == 0 && !garage.bay[0]);
        assert(drive_view == VIEW_CLOSE && foot_view == VIEW_MEDIUM);
        gstate = GS_PAUSE; pause_sub = 2; menu_sel = 3;
        meta_update(0, KEY_LEFT, 0); assert(drive_view == VIEW_FAR);
        meta_update(0, KEY_A, 0); assert(drive_view == VIEW_CLOSE && gstate == GS_PAUSE);
        meta_update(0, KEY_RIGHT, 0); assert(drive_view == VIEW_MEDIUM);
        meta_update(0, KEY_RIGHT, 0); assert(drive_view == VIEW_FAR);
        menu_sel = 4;
        meta_update(0, KEY_LEFT, 0);
        assert(foot_view == VIEW_CLOSE && drive_view == VIEW_FAR);
        pause_sub = 0;
        gstate = GS_PLAY;
        /* from the pause menu the garage is for looking only */
        gstate = GS_PAUSE; menu_sel = 3;
        meta_update(0, KEY_A, 0); assert(g_hud.garage_open && g_hud.garage_locked);
        meta_update(0, KEY_SELECT, 0); assert(!g_hud.tuning);
        meta_update(0, KEY_A, 0); assert(pl.in_car == 0 && !garage.bay[0] && gstate == GS_PAUSE);
        meta_update(0, KEY_B, 0); assert(!g_hud.garage_open && gstate == GS_PAUSE);
        /* at a door it works, and parts cost money */
        garage_visit(); assert(g_hud.garage_open && !g_hud.garage_locked);
        pl.money = parts[0].price[1] - 1;
        garage_menu(0, KEY_SELECT, 0); garage_menu(0, KEY_RIGHT, 0);
        assert(g_hud.tuning && g_hud.tune == 1 && !cars[0].mods);
        garage_menu(0, KEY_A, 0); assert(g_hud.tuning && !cars[0].mods);       /* cannot pay */
        garage_menu(0, KEY_B, 0);
        assert(!g_hud.tuning && !cars[0].mods && pl.money == parts[0].price[1] - 1);
        pl.money = 5000;
        garage_menu(0, KEY_SELECT, 0);
        garage_menu(0, KEY_LEFT, 0);
        garage_menu(0, KEY_A, 0);
        assert(cars[0].mods == 8 && !g_hud.tuning && pl.money == 5000 - parts[0].price[8]);
        garage_menu(0, KEY_SELECT, 0); garage_menu(0, KEY_A, 0);                /* nothing changed: nothing to pay */
        assert(pl.money == 5000 - parts[0].price[8]);
        garage_menu(0, KEY_B, 0); assert(gstate == GS_PLAY && !g_hud.garage_open);

        Car stock = cars[0], tuned = stock;
        stock.head = tuned.head = 0;
        stock.mods = 0; tuned.mods = 3 << 8;
        drive(&stock, KEY_A, TICKS/20); drive(&tuned, KEY_A, TICKS/20);
        assert(tuned.vx > stock.vx);
        stock.vx = tuned.vx = Q8(M(20)); tuned.mods = 2 << 12;
        drive(&stock, KEY_B, TICKS/20); drive(&tuned, KEY_B, TICKS/20);
        assert(tuned.vx < stock.vx);
        stock.vy = Q8(M(4)); tuned = stock;
        Car slide = stock;
        tuned.mods = 1 << 10; slide.mods = 2 << 10;
        drive(&stock, 0, TICKS/20); drive(&tuned, 0, TICKS/20); drive(&slide, 0, TICKS/20);
        assert(tuned.vy < stock.vy && stock.vy < slide.vy);
        {   /* v3.13: on a job your own car can be put away and fetched again, the job's car cannot; one kept after its job can */
            Car own = cars[0]; int px = pl.x, py = pl.y;
            mstate = 1; assert(!garage_exchange(0) && pl.in_car < 0 && !cars[0].active && garage.bay[0]);
            assert(!garage_exchange(0) && pl.in_car >= 0 && !garage.bay[0] && cars[pl.in_car].mods == own.mods);
            cars[pl.in_car].active = 0;
            cars[SLOT_MISSION] = own; pl.x = px; pl.y = py; pl.in_car = SLOT_MISSION; assert(garage_exchange(0) && cars[SLOT_MISSION].active);
            mstate = 0; assert(!garage_exchange(0) && garage.bay[0] && !cars[SLOT_MISSION].active);
            cars[SLOT_MISSION] = own; pl.x = px; pl.y = py; pl.in_car = SLOT_MISSION;                      /* swapped: the new one leaves the job's slot */
            assert(!garage_exchange(0) && pl.in_car >= SLOT_PARKED0 && pl.in_car < SLOT_PARKED_END && !cars[SLOT_MISSION].active && garage.bay[0]);
            cars[pl.in_car].active = 0; cars[SLOT_MISSION] = own; cars[SLOT_MISSION].police = 1; pl.in_car = SLOT_MISSION; assert(garage_exchange(1)); cars[SLOT_MISSION].active = 0;
            garage.bay[0] = 0; setups.bay[0] = 0; cars[0] = own; pl.in_car = 0; pl.x = px; pl.y = py;
        }
        wanted = 1; assert(garage_exchange(0)); wanted = 0;
        cars[0].speed = Q8(M(4)); assert(garage_exchange(0)); cars[0].speed = 0;
        cars[0].dmg = CAR_FIRE; assert(garage_exchange(0));
        assert(pl.in_car == 0 && !garage.bay[0]);
        for (int i = 0; i < GARAGE_BAYS; i++) {
            pl.in_car = 0; cars[0].active = 1;
            cars[0].model = CAR_COUPE_BLUE + i*CAR_SET_FRAMES;
            cars[0].dmg = 101 + 100*i; cars[0].mods = i+1;
            assert(!garage_exchange(i));
            assert(pl.in_car < 0 && !cars[0].active);
        }
        save_write(); assert(save_read()); load_game();
        assert(pl.in_car < 0 && foot_view == VIEW_CLOSE && drive_view == VIEW_FAR);
        for (int i = 0; i < GARAGE_BAYS; i++)
            assert(setups.bay[i] == i+1 && garage.bay[i] == ((i+1)<<10) + 101 + 100*i);
        assert(!garage_exchange(0));
        int driver = pl.in_car;
        assert(driver >= 0 && cars[driver].mods == 1 && !garage.bay[0] && cars[driver].dmg == 101);
        int x = pl.x, y = pl.y;
        pl.x = pl.y = Q8(M(1));
        u16 held = garage.bay[1];
        assert(garage_exchange(1) && garage.bay[1] == held && pl.in_car == driver);
        assert(setups.bay[1] == 2 && cars[driver].mods == 1);
        pl.x = x; pl.y = y;
        assert(!garage_exchange(1));
        assert(setups.bay[1] == 1 && cars[driver].mods == 2);
        assert(garage.bay[1] == 1024+101 && cars[driver].dmg == 201);
        for (int i = 0; i < CAR_NSETS; i++) {
            for (int a = 0; a < 4096; a += 64) {
                int f = garage_frame(i, a) & 0x7fff;
                assert(car_set_of(f) == i && spr_frames[f].h <= 79 && spr_frames[f].w <= 240);
            }
            garage.bay[0] = (i+1)<<10;
            assert(!garage_exchange(0));
            assert(car_set_of(cars[pl.in_car].model) == i);
        }
        cars[pl.in_car].mods = 0x2b73;
        save_write(); assert(save_read()); load_game();
        assert(pl.in_car == 0 && cars[0].mods == 0x2b73 && setups.bay[1] == 1);
        assert(car_set_of(cars[0].model) == CAR_NSETS - 1);
        /* two copies take turns: a save cut short leaves the one before it */
        pl.money = 1000; save_write(); pl.money = 2000; save_write();
        int newest = save_read() - 1; load_game(); assert(pl.money == 2000);
        sram_sim[newest * SAVE_SLOT + 40] ^= 1;
        assert(save_read()); load_game(); assert(pl.money == 1000);
        sram_sim[(newest ^ 1) * SAVE_SLOT + 40] ^= 1;
        assert(!save_read());
        for (int i = 0; i < 9; i++) { pl.money = i; save_write(); assert(save_read()); load_game(); assert(pl.money == i); }
        puts("Camera, tuning, six bays, locked garage, paid parts, saves, corruption, blocked swaps and all car sets passed");
        return 0;
    }
    if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; }
#ifdef NEWMAP
    if (argc > 1 && argv[1][0] == 'v') {
        assert(nshops == NM_N_SHOPS && nshops == 75 && shops[36].type == SHOP_GOLF);
        const int types[] = {SHOP_BOWL, SHOP_POOL, SHOP_CARS, SHOP_POOL, SHOP_CARS, SHOP_BOWL};
        for (int i = 37; i < 43; i++) {
            Shop *h = &shops[i];
            assert(h->type == types[i-37]);
            pl.x = Q8(h->x); pl.y = Q8(h->y); shop_away = 1;
            game_update(0, TICKS/20);
            assert(shop_cur == i && gstate == GS_SHOP);
            const ShopItem *items[MAX_ITEMS];
            shop_menu(items);
            if (i == 39 || i == 41) {
                assert(items[0] == (i == 39 ? cliff_cars : brook_cars));
                assert(nav_nearest_seg(h->x+h->ex*3, h->y+h->ey*3, 1) >= 0);
            }
            shop_update(0, KEY_B, 0);
            assert(gstate == GS_PLAY);
        }
        /* a safehouse in each district, a workshop in each, clothes: buy, sleep, dress, income */
        for (int d = 0; d < 8; d++) {
            const Shop *h = &shops[SAFE0 + d];
            int dd = nm_dist_chunk[(h->y >> 10) * NM_NC + (h->x >> 10)];
            assert(h->type == SHOP_SAFE && (dd == d || d == NM_D_SEASIDE));      /* the seafront shares its chunks with Brookside */
            assert(shops[SAFE0 + 8 + d].type == SHOP_MOD);
            int x, y, a; assert(shop_kerb(h, &x, &y, &a) && shop_kerb(h + 8, &x, &y, &a));
            assert(home_owned(SAFE0 + d) == (d == ROMANS_ROOM));
            if (d == ROMANS_ROOM) continue;
            pl.x = Q8(h->x); pl.y = Q8(h->y); shop_away = 1; pl.money = home_price[d] - 1;
            game_update(0, TICKS/20); assert(gstate == GS_SHOP && shop_cur == SAFE0 + d);
            shop_update(0, KEY_A, 0); assert(!home_owned(SAFE0 + d));
            pl.money = home_price[d]; shop_update(0, KEY_A, 0);
            assert(home_owned(SAFE0 + d) && !pl.money && life.last_home == d);
            shop_update(0, KEY_B, 0); assert(gstate == GS_PLAY);
        }
        /* pull up at the kerb in a car: the door opens once, and again only after driving off */
        for (int i = SAFE0; i < SAFE0 + 16; i++) {
            int x, y, a; shop_kerb(&shops[i], &x, &y, &a);
            for (int k = 0; k < ncars; k++) if (k) cars[k].active = 0;
            pl.in_car = 0; cars[0].active = 1; cars[0].x = pl.x = Q8(x); cars[0].y = pl.y = Q8(y); cars[0].head = Q8(a);
            cars[0].vx = cars[0].vy = cars[0].speed = 0; cars[0].dmg = 300; wanted = 0; kerb_away = 1; shop_away = 0; pl.dead_t = 0;
            for (int f = 0; f < 20 && gstate == GS_PLAY; f++) { for (int k = 1; k < ncars; k++) cars[k].active = 0; game_update(0, TICKS/20); }
            if (gstate != GS_SHOP || shop_cur != i) { printf("kerb of door %d does not open (state %d, %d)\n", i, gstate, shop_cur); return 1; }
            shop_update(0, KEY_B, 0); assert(gstate == GS_PLAY && pl.in_car == 0);
            for (int f = 0; f < 20; f++) { game_update(0, TICKS/20); assert(gstate == GS_PLAY); }
        }
        cars[0].ai = AI_NONE; pl.in_car = -1; cars[0].active = 0;
        /* a business: bought once, pays every BIZ_EVERY seconds */
        {
            int i = 0; while (shops[i].type != SHOP_STORE) i++;
            life.biz[i >> 3] |= 1 << (i & 7); assert(biz_income() > 0);
            pl.x = Q8(shops[i].x + shops[i].ex * 2); pl.y = Q8(shops[i].y + shops[i].ey * 2); shop_away = 0; pl.money = 0;
            st.play_s = BIZ_EVERY - 1; st.play_frac = TICKS - 1; game_update(0, TICKS/20);
            assert(pl.money == biz_income());
        }
        pl.dead_t = 0; pl.hp = 100;
        g_snd.station = 6; g_snd.radio_on = 0;
        pl.x = Q8(shops[33].x); pl.y = Q8(shops[33].y); shop_away = 1;
        game_update(0, TICKS/20);
        assert(shop_cur == 33 && g_snd.station == 8);
        menu_sel = 1;                                 /* below the show camera */
        shop_update(0, KEY_A, 0);
        assert(g_hud.floor_mode == 1);
        shop_update(0, KEY_RIGHT, 0);
        assert(g_snd.station == 9);
        pl.hp = 50; music_phase = 0;
        shop_update(0, KEY_A, 0);
        const u16 pad[] = {KEY_LEFT, KEY_UP, KEY_RIGHT, KEY_DOWN};
        for (int i = 0; i < 12; i++) {
            music_phase = 0x40000; shop_update(0, 0, 0);
            assert(g_hud.cue >= 0 && g_hud.cue < 4);
            music_phase = 0;
            shop_update(0, pad[g_hud.cue], 0);
            shop_update(0, pad[g_hud.cue], 0);
            assert(g_hud.hits == i+1);
        }
        music_phase = 0x40000; shop_update(0, 0, 0);
        assert(g_hud.floor_mode == 3 && pl.hp == 75 && g_hud.streak == 12);
        shop_update(0, KEY_B, 0); assert(gstate == GS_SHOP && !g_hud.floor_mode);
        shop_update(0, KEY_B, 0); assert(gstate == GS_PLAY && !g_snd.radio_on && g_snd.station == 6);
        /* v3.13: from the kerb light a little off, on the sidewalk right at the door, and with a job's marker close by (Roman's Auto) */
        for (int i = SAFE0; i < SAFE0 + 16; i++) for (int way = 0; way < 3; way++) {
            int x, y; assert(kerb_light(i, &x, &y));
            if (way == 1) { x = shops[i].x + shops[i].ex; y = shops[i].y + shops[i].ey; }
            if (way == 2) { x += M(3); y += M(2); }
            gstate = GS_PLAY; shop_cur = -1; pl.in_car = 0; cars[0].active = 1; cars[0].ai = AI_NONE; cars[0].x = pl.x = Q8(x); cars[0].y = pl.y = Q8(y);
            cars[0].vx = cars[0].vy = cars[0].speed = 0; cars[0].dmg = 300; wanted = 0; kerb_away = 1; pl.dead_t = 0; cars[0].brk |= CAR_AWAKE;
            for (int k = 0; k < 20 && gstate == GS_PLAY; k++) game_update(0, TICKS / 30);
            if (gstate != GS_SHOP || (shops[shop_cur].type != SHOP_MOD && shops[shop_cur].type != SHOP_SAFE)) { printf("light of door %d, way %d: nothing happens (state %d)\n", i, way, gstate); return 1; }
        }
        /* on foot with the car left outside: the workshop deals with that car, and the garage opens with you in it */
        for (int i = SAFE0; i < SAFE0 + 16; i++) {
            int x, y; assert(kerb_light(i, &x, &y));
            life.homes = 255; mstate = 0; wanted = 0; pl.dead_t = 0; gstate = GS_PLAY; pl.in_car = 0; cars[0].x = pl.x = Q8(x); cars[0].y = pl.y = Q8(y); cars[0].speed = cars[0].vx = cars[0].vy = 0; cars[0].dmg = 0; cars[0].ai = AI_NONE; cars[0].crew = 0;
            last_in = 1; pl.in_car = -1; pl.x = Q8(shops[i].x + shops[i].ex); pl.y = Q8(shops[i].y + shops[i].ey);
            shop_cur = i; gstate = GS_SHOP; menu_sel = 0;
            const ShopItem *it[MAX_ITEMS + 1]; int n = shop_menu(it), g = -1, sell = 0;
            for (int k = 0; k < n; k++) { if (it[k]->kind == K_GARAGE) g = k; sell |= it[k]->kind == K_SELLCAR; }
            assert(g >= 0 && sell == (shops[i].type == SHOP_MOD));
            menu_sel = g; shop_update(0, KEY_A, 1);
            if (pl.in_car != 0 || !g_hud.garage_open || g_hud.garage_locked || g_hud.current_set < 0) { printf("door %d on foot: the garage opens without your car (%d %d %d %d state %d)\n", i, pl.in_car, g_hud.garage_open, g_hud.garage_locked, g_hud.current_set, gstate); return 1; }
            g_hud.garage_open = 0; gstate = GS_PLAY;
            cars[0].x += Q8(M(60)); pl.in_car = -1; shop_cur = i; assert(shop_ride() < 0);      /* left too far away */
        }
        puts("Venues, dealers, eight homes, kerb doors, business income and dance challenge passed");
        return 0;
    }
#endif
    if (argc > 1 && argv[1][0] == 'r') {
        /* Exercise both normal expiry and retry after a failed placement. */
        int restored[PED_CIV_END] = {0}, count = 0;
        for (int i = 0; i < PED_CIV_END; i++) {
            Ped *p = &peds[i];
            p->active = i & 1; p->down = 1; p->rag = 0;
            p->timer = 30 * 256; p->hp = 0;
            p->x = pl.x; p->y = pl.y;
        }
        for (int f = 0; f < 20 * 45 && count < PED_CIV_END; f++) {
            frame_no++;
            { u32 live[LIVE_WORDS]; cars_look(live); }
            pack_car_positions();
            update_peds(TICKS / 20);
            for (int i = 0; i < PED_CIV_END; i++) {
                Ped *p = &peds[i];
                if (!restored[i] && p->active && !p->down && p->hp == 100) {
                    restored[i] = 1; count++;
                }
            }
        }
        printf("Street slots restored within 45 seconds: %d/%d\n", count, PED_CIV_END);
        return count != PED_CIV_END;
    }
    int wanted_seen = 0;
    for (int f = 0; f < 20 * 600; f++) {
        game_update(0, TICKS / 20);
        if (gstate == GS_DIALOG) game_update(KEY_A, TICKS / 20);
        if (wanted) wanted_seen = 1;
        if (f % (20 * 60) == 0) { int a = (int)(pl.x >> 8), b = (int)(pl.y >> 8); pl.x = Q8(a + M(64)); pl.y = Q8(b); }   /* stroll a block each minute */
    }
    printf("10 minutes: %d muggings/fights, %d carjackings, %d arrests on foot, %d armed suspects shot, %d carjackers stopped; player wanted: %s\n",
           st_crimes, st_carjacks, st_arrests, st_shot, st_carstops, wanted_seen ? "YES (bug)" : "no");
    return wanted_seen;
}
