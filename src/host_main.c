/* PC preview: runs the game with scripted input and writes frames as PPM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "game.h"

static u16 fb[SCR_W * SCR_H], pal[256];
static Sprite objs[MAX_SPRITES];
unsigned char tex_pixels[1 << 24];
unsigned char terrain_m[TMAP_W * TMAP_W], terrain_r[TMAP_W * TMAP_W], radar_map[RADAR_MAP_W * RADAR_MAP_W];

static u32 beam_tab[SCR_H]; static u16 beam_lv[SCR_H]; static int beam_lvl;
static void dump(const char *name)
{
    FILE *f = fopen(name, "wb");
    fprintf(f, "P6\n240 160\n255\n");
    for (int i = 0; i < SCR_W * SCR_H; i++)
    for (int h = 0; h < 2; h++) {
        u16 c = pal[(fb[i] >> (8 * h)) & 255];
        int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31, x = (i % SCR_W) * 2 + h;
        u32 w = beam_tab[i / SCR_W];
        int lit = beam_lvl && ((x >= (int)((w >> 8) & 255) && x < (int)(w & 255)) || (x >= (int)((w >> 24) & 255) && x < (int)((w >> 16) & 255)));
        int Y = beam_lv[i / SCR_W]; if (lit) { r += (31 - r) * Y / 16; g += (31 - g) * Y / 16; b += (31 - b) * Y / 16; }
        unsigned char px[3] = { r << 3, g << 3, b << 3 };
        fwrite(px, 3, 1, f);
    }
    fclose(f);
}

void game_debug_knock(int ahead_m, int age);
void game_debug_set(int w, int guns);
int main(int argc, char **argv)
{
    { extern unsigned char door_data[]; FILE *mf = fopen("../build/doors.bin", "rb");
      if (mf) { fread(door_data, 1, 1 << 18, mf); fclose(mf); } }
    { extern unsigned char mod_data[]; FILE *mf = fopen("../build/mods.bin", "rb");
      if (mf) { fread(mod_data, 1, 4 << 20, mf); fclose(mf); } }
    { extern unsigned char dent_data[]; FILE *mf = fopen("../build/dents.bin", "rb");
      if (mf) { fread(dent_data, 1, 1 << 20, mf); fclose(mf); } }
    { extern unsigned char hull_data[]; FILE *hf = fopen("../build/hulls.bin", "rb"); if (hf) { fread(hull_data, 1, 1 << 20, hf); fclose(hf); } }
    { extern unsigned char spr_pack[]; FILE *sf = fopen("../build/sprpack.bin", "rb"); fread(spr_pack, 1, 1 << 25, sf); fclose(sf); }
    { FILE *xf = fopen("../build/textures.bin", "rb"); fread(tex_pixels, 1, sizeof tex_pixels, xf); fclose(xf); }
    FILE *tf = fopen("../build/terrain.bin", "rb"); fread(terrain_m, 1, sizeof terrain_m, tf); fread(terrain_r, 1, sizeof terrain_r, tf); fread(radar_map, 1, sizeof radar_map, tf); fclose(tf);
    palette_build(pal);
    static u16 day_pal[256]; for (int i = 0; i < 256; i++) day_pal[i] = pal[i]; palette_grade(day_pal);
    render_init();
    g_hud.dlg_all = !getenv("TYPE");   /* key scripts count on one press per dialogue page; TYPE=1 types the text out */
    game_init();
    /* script: "frames:keys,frames:keys,...@dumpframe,..." keys hex */
    const char *script = argc > 1 ? argv[1] : "1:0";
    const char *dumps = argc > 2 ? argv[2] : "0";
    int frame = 0;
    static char buf[16384]; strncpy(buf, script, 16383);
    int dumpat[64], nd = 0;
    char db[512]; strncpy(db, dumps, 511);
    for (char *t = strtok(db, ","); t; t = strtok(NULL, ",")) dumpat[nd++] = atoi(t);
    char *save;
    for (char *t = strtok_r(buf, ",", &save); t; t = strtok_r(NULL, ",", &save)) {
        int n = atoi(t); int keys = (int)strtol(strchr(t, ':') + 1, NULL, 16);
        for (int i = 0; i < n; i++, frame++) {
            if (keys == 0xFFF) { game_debug_knock(9, 1200); keys = 0; }
            if (keys >= 0xB00 && keys < 0xC00) { void game_debug_street(int); game_debug_street(keys - 0xB00); keys = 0; }
            if (keys >= 0xC00 && keys < 0xD00) { void game_debug_coast(int); game_debug_coast(keys - 0xC00); keys = 0; }
            if (keys >= 0x10000) { void game_debug_block(int, int, int); game_debug_block((keys >> 8) & 255, keys & 255, (keys >> 16) - 1); keys = 0; }
            if (keys >= 0xF10 && keys < 0xF60) { void game_debug_shop(int); game_debug_shop(keys - 0xF10); keys = 0; }
            if (keys >= 0xE00 && keys < 0xE60) { void game_debug_mission(int); game_debug_mission(keys - 0xE00); keys = 0; }
            if (keys >= 0xD00 && keys < 0xD18) { void game_debug_time(int); game_debug_time(keys - 0xD00); keys = 0; }
            if (keys == 0xFFE) { game_debug_set(3, 1); keys = 0; }
            if (keys == 0xF00) { void game_debug_burn_self(void); game_debug_burn_self(); keys = 0; }
            if (keys == 0xF01) { void game_debug_near_cat(void); game_debug_near_cat(); keys = 0; }
            if (keys == 0xF02) { void game_debug_ragdoll(void); game_debug_ragdoll(); keys = 0; }
            if (keys >= 0xFC0 && keys < 0xFD0) { void game_debug_burn(int); game_debug_burn((keys - 0xFC0) * 100); keys = 0; }
            if (keys == 0xFD1) { void game_debug_getin(void); game_debug_getin(); keys = 0; }
            if (keys == 0xFD0) { void game_debug_play(void); game_debug_play(); keys = 0; }
            if (keys >= 0xFE0 && keys <= 0xFE8) { void game_debug_tp_mission(int); game_debug_tp_mission(keys - 0xFE0); keys = 0; }
            if (keys >= 0xFF0 && keys <= 0xFF3) { void game_debug_tp_mission(int); game_debug_tp_mission(keys - 0xFF0); keys = 0; }
            game_update((u16)keys, 16384 / 20);
            { int game_tod(void), game_daylight_screen(void); palette_tod(pal, day_pal, game_daylight_screen() ? 720 : game_tod()); if (game_rain() || g_hud.credits) palette_mood(pal, game_rain(), g_hud.credits); if (g_hud.map) for (int i = 0; i < 7; i++) pal[1 + i] = map_marker_rgb[i];
              { extern u16 mini_pal[]; extern int mini_pal_n; for (int i = 0; i < mini_pal_n; i++) pal[8 + i] = mini_pal[i]; } }
            Camera cam; int no;
            if (getenv("LAMPCAR")) { void game_debug_lampcar(int, int, int, int); int m, d, an, la; sscanf(getenv("LAMPCAR"), "%d,%d,%d,%d", &m, &d, &an, &la); game_debug_lampcar(m, d, an, la); }
            game_build_scene(&cam, objs, &no);   /* every frame, as on the GBA (camera smoothing) */
            for (int k = 0; k < nd; k++) if (dumpat[k] == frame) {
                memset(fb, 0xEE, sizeof fb);   /* garbage colour to catch unfilled pixels */
                render_prep(&cam, objs, no); render_frame(fb, &cam, objs, no);
                memset(beam_tab, 0, sizeof beam_tab); memset(beam_lv, 0, sizeof beam_lv);
#if GROUND_LIGHTS
                beam_lvl = game_beam(beam_tab, beam_lv, &cam);
                if (!getenv("NOLIGHTS") && game_lights(beam_tab, beam_lv, beam_lvl, &cam)) beam_lvl = 1;
#else
                beam_lvl = 0;
#endif
                if (getenv("BDBG")) { for (int y = 0; y < 160; y++) if (beam_tab[y]) printf("y%d %08x ", y, beam_tab[y]); for (int k = 0; k < no; k++) if ((objs[k].frame & 0x7fff) >= SPR_LIGHT) printf("L%d %d,%d h%d ", objs[k].frame & 15, objs[k].x, objs[k].y, objs[k].h); printf("\n"); }
                hud_draw(fb);
                char name[64]; sprintf(name, "../build/f%04d.ppm", frame); dump(name);
                printf("frame %d cam %d,%d objs %d beam %d\n", frame, cam.x, cam.y, no, beam_lvl);
                { void game_debug(void); game_debug(); }
            }
        }
    }
    return 0;
}
