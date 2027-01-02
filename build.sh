#!/bin/sh
# Builds steelharbor.gba with clang + lld (no devkitPro needed).
#   LOGO_ROM=/path/to/a_gba_rom_you_own.gba ./build.sh        (logo needed for real hardware)
#   REGEN_ASSETS=1 ./build.sh                                  (re-render all sprites, ~40 min; cached per frame in build/cache)
set -e
cd "$(dirname "$0")"
# older compilers make bigger code: it overflows the VRAM gaps and leaves the stack too little room
v=$(clang -dumpversion | cut -d. -f1); [ "$v" -ge 20 ] || { echo "clang 20 or newer is needed (this is $v)"; exit 1; }
mkdir -p build/base
python3 tools/gen_tables.py src/tables.c build/skyturn.bin
[ -f build/terrain.bin ] && [ build/terrain.bin -nt tools/gen_terrain.py ] || python3 tools/gen_terrain.py build/terrain.bin src/terrain.c src/terrain.h
# The new map is the default since v1.4; NEWMAP=0 ./build.sh builds the old grid map. gen_map.py writes the data and src/newmap_gen.h.
NEWMAP=${NEWMAP:-1}; [ "$NEWMAP" = 0 ] && NEWMAP=
# Only the grid map reads the coast ring, lane tables and old radar.
GRID_O=
if [ -z "$NEWMAP" ]; then
    [ -f build/tring.bin ] && [ build/tring.bin -nt build/terrain.bin ] && [ build/tring.bin -nt tools/pack_terrain.py ] || python3 tools/pack_terrain.py build/terrain.bin build/tring.bin
    [ -f build/laneside.bin ] && [ build/laneside.bin -nt build/terrain.bin ] && [ build/laneside.bin -nt tools/gen_lanez.py ] || python3 tools/gen_lanez.py build/terrain.bin build/lanering.bin build/laneside.bin
    GRID_O="build/terrain_bin.o build/lanez_bin.o build/tring_bin.o"
fi
# next version: photoreal mesh cars and people, lit by a free CC0 street HDRI (art/hdri)
export NEXT_ASSETS=1 CAR_PR=1 PEOPLE_PR=1 CAR_HDRI="${CAR_HDRI:-$PWD/art/hdri/wide_street_01_1k.hdr}"
[ -x tools/raster ] && [ tools/raster -nt tools/raster.c ] || cc -O2 -o tools/raster tools/raster.c -lm
[ -f build/textures.bin ] && [ build/textures.bin -nt tools/make_photo_textures.py ] && [ build/textures.bin -nt tools/signs.py ] && [ build/textures.bin -nt tools/sky_palette.py ] || \
    python3 tools/make_photo_textures.py art/cc0 src/textures.c src/textures.h build/textures_prev.png > /dev/null
if [ ! -f build/base/assets.c ] || [ ! -f build/base/assets.h ] || [ -n "$REGEN_ASSETS" ] || [ ! -f build/assets.bin ] || [ tools/fleet.py -nt build/assets.bin ] || [ tools/mh_street.py -nt build/assets.bin ] || [ tools/make_assets.py -nt build/assets.bin ] || [ tools/tree_light.py -nt build/assets.bin ]; then
    python3 tools/make_assets.py build/base/assets.c build/assets.bin
    python3 tools/append_props.py build/base/assets.c build/base/assets.h build/assets.bin
    python3 tools/append_fx.py build/base/assets.c build/base/assets.h build/assets.bin
    python3 tools/tree_light.py build/base/assets.c build/base/assets.h build/assets.bin
    [ -d build/dl/ph/modular_street_seating ] || python3 tools/fetch_cc0.py
    python3 tools/street_props.py build/base/assets.c build/base/assets.h build/assets.bin
    rm -f build/blood.stamp build/run.stamp
fi
# Blood: replaces only its own pictures, so it can run again on a finished set (v3.6).
if [ ! -f build/blood.stamp ] || [ tools/blood.py -nt build/blood.stamp ]; then
    python3 tools/blood.py build/base/assets.c build/base/assets.h build/assets.bin
    touch build/blood.stamp
fi
# The player's run (tools/mh_run.py), the same way (v3.14). Needs the MakeHuman files.
if [ -f build/dl/mh/base.obj ] && { [ ! -f build/run.stamp ] || [ tools/mh_run.py -nt build/run.stamp ] || [ tools/mh_aim.py -nt build/run.stamp ] || [ tools/mh_legs.py -nt build/run.stamp ] || [ tools/mh_legs_numbers.py -nt build/run.stamp ] || [ tools/run_mocap.json -nt build/run.stamp ]; }; then
    python3 tools/near_sprites.py build/base run build/assets.bin
    touch build/run.stamp
fi
# Finer pictures of what gets stretched close to the camera (tools/sprite_lods.py links them).
if [ ! -f build/base/near_people.npz ] || [ build/assets.bin -nt build/base/near_people.npz ] || [ tools/near_sprites.py -nt build/base/near_people.npz ] || [ tools/mh_run.py -nt build/base/near_people.npz ] || [ tools/mh_aim.py -nt build/base/near_people.npz ] || [ tools/mh_legs.py -nt build/base/near_people.npz ] || [ ! -f build/base/near_legs.npz ]; then
    python3 tools/near_sprites.py build/base
fi
# Everything but the cars: packed and shared first.
if [ ! -f build/base/sprpack.bin ] || [ ! -f build/packed.stamp ] || [ build/assets.bin -nt build/packed.stamp ] || [ build/blood.stamp -nt build/packed.stamp ] || [ build/run.stamp -nt build/packed.stamp ] ||
   [ tools/make_pack.py -nt build/packed.stamp ] || [ tools/share_columns.py -nt build/packed.stamp ]; then
    python3 tools/make_pack.py build/base/assets.c build/assets.bin build/columns.raw
    python3 tools/share_columns.py build/base/assets.h build/columns.raw build/base/sprpack.bin
    touch build/packed.stamp
fi
# Then all 69 cars (rendered by tools/bake_fleet.py), their garage masks and the starter car's ready-made views.
if [ ! -f build/sprpack.bin ] || [ ! -f build/mods.bin ] || [ ! -f build/chase.bin ] || [ ! -f src/borough.inc ] || [ ! -f src/car_dots.h ] ||
   [ ! -f build/borough.stamp ] || [ build/packed.stamp -nt build/borough.stamp ] || [ tools/borough.py -nt build/borough.stamp ] ||
   [ tools/car_pack.py -nt build/borough.stamp ] || [ tools/car_pack.c -nt build/borough.stamp ] ||
   [ tools/sprite_lods.py -nt build/borough.stamp ] || [ tools/split_rows.py -nt build/borough.stamp ] || [ -n "$(find build/base -name "near_*.npz" -newer build/borough.stamp -print -quit)" ] ||
   [ tools/chase_views.py -nt build/borough.stamp ] || [ tools/pack_masks.py -nt build/borough.stamp ] ||
   [ -n "$(find art/borough art/fleet/views -newer build/borough.stamp -print -quit)" ]; then
    python3 tools/borough.py
    python3 tools/split_rows.py src/assets.c src/assets.h build/sprpack.bin build/sprpack_rows.bin
    touch build/borough.stamp
fi
# trees, lamps and the marker light also get their pixels in ready-made pairs (half a second)
if [ ! -f build/pairs.stamp ] || [ ! -f build/sprpack_pairs.bin ] || [ build/borough.stamp -nt build/pairs.stamp ] || [ tools/pixel_pairs.py -nt build/pairs.stamp ]; then
    python3 tools/pixel_pairs.py src/assets.c src/assets.h build/sprpack_rows.bin build/sprpack_pairs.bin
    touch build/pairs.stamp
fi
# open car doors, and who gets in and is pulled out (a second)
if [ ! -f build/doors.bin ] || [ build/borough.stamp -nt build/doors.bin ] || [ tools/pack_doors.py -nt build/doors.bin ] || [ -n "$(find art/doors -newer build/doors.bin -print -quit)" ]; then
    python3 tools/pack_doors.py src/assets.c build/doors.bin src/doors.h
fi
# what a crash tears loose from a car (seconds)
if [ ! -f build/parts.bin ] || [ src/assets.c -nt build/parts.bin ] || [ tools/pack_parts.py -nt build/parts.bin ] || [ -n "$(find art/parts -newer build/parts.bin -print -quit)" ]; then
    python3 tools/pack_parts.py src/assets.c build/parts.bin
fi
# the cars as solid bodies, for when they tip over (seconds)
if [ ! -f build/hulls.bin ] || [ src/assets.c -nt build/hulls.bin ] || [ tools/pack_hulls.py -nt build/hulls.bin ] || [ -n "$(find art/hull -newer build/hulls.bin -print -quit)" ]; then
    python3 tools/pack_hulls.py src/assets.c build/hulls.bin
fi
# the shape under the cars' close pictures, for dents (seconds)
if [ ! -f build/dents.bin ] || [ src/assets.c -nt build/dents.bin ] || [ tools/pack_dents.py -nt build/dents.bin ] || [ -n "$(find art/depth -newer build/dents.bin -print -quit)" ]; then
    python3 tools/pack_dents.py src/assets.c build/sprpack_pairs.bin build/dents.bin
fi
# the last squeeze for all that is unpacked before it is drawn (20 seconds)
if [ ! -f build/zip.stamp ] || [ build/pairs.stamp -nt build/zip.stamp ] || [ tools/zip_pack.py -nt build/zip.stamp ] || [ tools/zip_pack.c -nt build/zip.stamp ]; then
    python3 tools/zip_pack.py build/sprpack_pairs.bin build/sprpack.bin
    touch build/zip.stamp
fi
# the solid blocks in the near car pictures (10 seconds): no street is drawn under them
if [ ! -f build/cover.bin ] || [ build/borough.stamp -nt build/cover.bin ] || [ tools/cover_blocks.py -nt build/cover.bin ]; then
    python3 tools/cover_blocks.py src/assets.c build/sprpack_pairs.bin build/cover.bin
fi
NM_O=
if [ -n "$NEWMAP" ]; then
    EXTRA_CF="$EXTRA_CF -DNEWMAP"
    HILLS_AS="-Wa,-defsym,NEWMAP=1"
    mkdir -p build/newmap
    [ -f build/newmap/newmap.bin ] && [ build/newmap/newmap.bin -nt tools/gen_map.py ] && [ build/newmap/newmap.bin -nt tools/make_golf.py ] || python3 tools/gen_map.py build/newmap src/newmap_gen.h > build/newmap/gen.log
    # shaded zone tables for streets in a building's shadow (read by nmrun.s from ROM)
    if [ ! -f build/newmap/zones.bin ] || [ build/newmap/newmap.bin -nt build/newmap/zones.bin ] || [ tools/make_zones.c -nt build/newmap/zones.bin ] || [ src/nmzones.h -nt build/newmap/zones.bin ] || [ src/engine.h -nt build/newmap/zones.bin ]; then
        cc -DHOST -DNEWMAP -Isrc -O1 -w -o build/make_zones tools/make_zones.c && build/make_zones build/newmap/newmap.bin build/newmap/zones.bin
    fi
    # the golf minigame's course (Gull Island; gen_map paints the same course into the map)
    [ src/golf_course.h -nt tools/make_golf.py ] || python3 tools/make_golf.py build/golf src/golf_course.h > /dev/null
    NM_O="build/newmap.o build/newmap_bin.o build/nmrun.o"
fi
CF="$EXTRA_CF -g --target=arm-none-eabi -mcpu=arm7tdmi -mfloat-abi=soft -O2 -fomit-frame-pointer -ffreestanding -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-stack-protector -Wall -Wno-unused-function"
python3 tools/headfont.py src/headfont.h
python3 tools/textfont.py src/assets.c src/textfont.h
python3 tools/make_logo.py src/assets.c src/logo.c build/logo_preview.png > /dev/null
python3 tools/make_portraits.py src/assets.c src/portraits.c > /dev/null
[ src/interiors.c -nt tools/golf_sprite.py ] && [ src/interiors.c -nt tools/make_interiors.py ] && [ src/interiors.c -nt build/base/assets.c ] || python3 tools/make_interiors.py src/assets.c src/interiors.c build/interiors_preview.png > /dev/null
[ src/club_art.c -nt tools/make_club.py ] && [ src/club_art.c -nt tools/mh_dance.py ] && [ src/club_art.c -nt tools/dance_loops.json ] || python3 tools/make_club.py src/assets.c src/club_art.c build/club_preview.png > /dev/null
[ src/outfits.c -nt tools/make_outfits.py ] && [ src/outfits.c -nt build/base/assets.c ] || python3 tools/make_outfits.py src/assets.c src/outfits.c
python3 tools/make_story.py src/story_gen.h
python3 tools/make_credits.py src/credits.h > /dev/null
[ src/hudart.c -nt tools/make_hudart.py ] || python3 tools/make_hudart.py src/hudart.c src/hudart.h build/hudart_prev.png > /dev/null
python3 tools/make_music.py table                       # build/music.bin and src/music_data.h from art/sound/music
python3 tools/pack_art.py src/interiors.c src/club_art.c src/minigame_art.c src/logo.c
for f in game world tables gba_main libc assets hud terrain logo portraits interiors outfits minigames minigame_art club_art textures hudart; do clang $CF $ROMOPT -mthumb -c src/$f.c -o build/$f.o; done
[ -n "$NEWMAP" ] && clang $CF $ROMOPT -mthumb -c src/newmap.c -o build/newmap.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/newmap.s -o build/newmap_bin.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi -x assembler-with-cpp -include src/newmap_gen.h -c src/nmrun.s -o build/nmrun.o
for f in render collide sound; do clang $CF -marm -c src/$f.c -o build/$f.o; done
for f in crt0 divmod assets_bin; do :; done
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/crt0.s -o build/crt0.o
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/divmod.s -o build/divmod.o
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/mix.s -o build/mix.o
clang --target=arm-none-eabi -mcpu=arm7tdmi -c src/sounddata.s -o build/sounddata.o
clang -g --target=arm-none-eabi -mcpu=arm7tdmi $HILLS_AS -c src/vfill.s -o build/vfill.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi $HILLS_AS -c src/wallcol.s -o build/wallcol.o
grep -E '^#define [A-Z0-9_]+ [0-9]+' src/assets.h > build/pictures.h      # the picture numbers, without the C
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -x assembler-with-cpp -include build/pictures.h -c src/sprites.s -o build/sprites.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi -x assembler-with-cpp -include build/pictures.h -include src/newmap_gen.h -c src/actors.s -o build/actors.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi -x assembler-with-cpp -include build/pictures.h -include src/newmap_gen.h -c src/scene.s -o build/scene.o && clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/warp.s -o build/warp.o
HILLS_O=build/hills.o                                   # hills are on unless EXTRA_CF has -DNO_HILLS
case "$EXTRA_CF" in *NO_HILLS*) HILLS_O= ;; *) clang -g --target=arm-none-eabi -mcpu=arm7tdmi $HILLS_AS -c src/hills.s -o build/hills.o ;; esac
if [ -n "$GRID_O" ]; then
    for f in terrain lanez tring; do
        clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c "src/$f.s" -o "build/${f}_bin.o"
    done
fi
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/textures.s -o build/textures_bin.o
clang -g --target=arm-none-eabi -mcpu=arm7tdmi -c src/sprpack.s -o build/sprpack_bin.o
ld.lld -T src/gba.ld -o build/steelharbor.elf build/crt0.o build/vfill.o build/wallcol.o build/sprites.o build/actors.o build/scene.o build/warp.o $HILLS_O build/gba_main.o build/game.o build/world.o \
    build/render.o build/tables.o build/divmod.o build/libc.o build/assets.o build/sound.o build/mix.o build/sounddata.o build/hud.o build/collide.o build/terrain.o $GRID_O build/logo.o build/portraits.o build/interiors.o build/outfits.o build/minigames.o build/minigame_art.o build/club_art.o build/textures.o build/textures_bin.o build/hudart.o build/sprpack_bin.o $NM_O
if command -v llvm-objdump >/dev/null 2>&1; then python3 tools/check_vram.py build/steelharbor.elf; fi
llvm-objcopy -O binary build/steelharbor.elf build/steelharbor.gba
python3 tools/fixrom.py build/steelharbor.gba "$LOGO_ROM"
# crash guard: no write to the EWRAM timing register (0x04000800) unless a test build asked for it. Code can only load
# the address from a word-aligned literal, so only aligned words count (picture bytes can spell it by chance)
case "$EXTRA_CF" in *ALLOW_FAST_MEMORY*) ;; *)
    python3 -c "import struct,sys; d=open('build/steelharbor.gba','rb').read(); sys.exit('crash guard: ROM references the EWRAM timing register' if 0x04000800 in struct.unpack('<%dI' % (len(d)//4), d[:len(d)//4*4]) else 0)" || exit 1 ;; esac
echo "built build/steelharbor.gba"
