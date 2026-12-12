/* stands the player on a street corner for ten minutes of game time and counts street crimes */
#include <assert.h>
#include "game.c"
const unsigned char spr_pixels[1 << 25];
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];
int main(int argc, char **argv)
{
    FILE *tf = fopen("../build/terrain.bin", "rb"); fread(terrain_m, 1, sizeof terrain_m, tf); fread(terrain_r, 1, sizeof terrain_r, tf); fread(radar_map, 1, sizeof radar_map, tf); fclose(tf);
#ifdef NEWMAP
    { void nm_init(void); nm_init(); }         /* new map: load build/newmap/newmap.bin */
    if (argc > 1 && argv[1][0] == 'g') {
        /* Verify the broad phase against the exact tables, including bridge
           segments with water on just one side and inclusive rail bounds. */
        const u8 *grid = NM_T(u8, COLLISION);
        int stride = NM_UNITS >> 6;
        for (int y = 0; y < NM_UNITS; y += 32)
            for (int x = 0; x < NM_UNITS; x += 32) {
                int c = nm_cell(x, y), wet = c == NM_WATER;
                if (c < NM_JUNCTION) {
                    const NmSeg *s = nm_seg_of(x, y, c);
                    wet = s->side0 == NM_WATER || s->side1 == NM_WATER;
                }
                if (wet && !(grid[(y >> 6)*stride + (x >> 6)] & 1)) return 1;
            }
        for (int i = 0; i < NM_N_BLDS; i++) {
            const NmBld *b = &nm_blds[i];
            for (int y = b->y0 >> 6; y <= (b->y1 >> 6); y++)
                for (int x = b->x0 >> 6; x <= (b->x1 >> 6); x++)
                    if (!(grid[y*stride + x] & 2)) return 1;
        }
        puts("Collision grid covers every water cell, building and rail");
        return 0;
    }
#endif
    game_init(); new_game_state(); gstate = GS_PLAY; mission = NMISSIONS;      /* free roam */
    if (pl.in_car >= 0) { cars[pl.in_car].ai = AI_NONE; pl.in_car = -1; }
#ifdef NEWMAP
    if (argc > 1 && argv[1][0] == 'v') {
        assert(nshops == NM_N_SHOPS && nshops == 43 && shops[36].type == SHOP_GOLF);
        const int types[] = {SHOP_BOWL, SHOP_POOL, SHOP_CARS, SHOP_POOL, SHOP_CARS, SHOP_BOWL};
        for (int i = 37; i < 43; i++) {
            Shop *h = &shops[i];
            assert(h->type == types[i-37]);
            pl.x = Q8(h->x); pl.y = Q8(h->y); shop_away = 1;
            game_update(0, TICKS/20);
            assert(shop_cur == i && gstate == GS_SHOP);
            const ShopItem *items[8];
            shop_menu(items);
            if (i == 39 || i == 41) {
                assert(items[0] == (i == 39 ? cliff_cars : brook_cars));
                assert(nav_nearest_seg(h->x+h->ex*3, h->y+h->ey*3, 1) >= 0);
            }
            shop_update(0, KEY_B, 0);
            assert(gstate == GS_PLAY);
        }
        g_snd.station = 6; g_snd.radio_on = 0;
        pl.x = Q8(shops[33].x); pl.y = Q8(shops[33].y); shop_away = 1;
        game_update(0, TICKS/20);
        assert(shop_cur == 33 && g_snd.station == 1);
        shop_update(0, KEY_A, 0);
        assert(g_hud.floor_mode == 1);
        shop_update(0, KEY_RIGHT, 0);
        assert(g_snd.station == 2);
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
        puts("Six new venues, both dealer inventories and dance challenge passed");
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
