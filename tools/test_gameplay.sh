#!/bin/sh
# Run the current city and minigame logic on the host, without a sprite render.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/newmap
if [ ! -f build/terrain.bin ] || [ tools/gen_terrain.py -nt build/terrain.bin ]; then
    python3 tools/gen_terrain.py build/terrain.bin src/terrain.c src/terrain.h
fi
if [ ! -f build/newmap/newmap.bin ] || [ tools/gen_map.py -nt build/newmap/newmap.bin ] || [ tools/make_golf.py -nt build/newmap/newmap.bin ]; then
    python3 tools/gen_map.py build/newmap src/newmap_gen.h > build/newmap/gen.log
fi
python3 tools/gen_tables.py build/test_tables.c build/test_skyturn.bin
python3 tools/make_story.py src/story_gen.h
cd src
for test in mini golf street; do
    extra=""
    if [ "$test" = street ]; then extra=minigames.c; fi
    "${CC:-gcc}" -include stdlib.h -include stdio.h -DHOST -DNEWMAP -O1 -I. \
        -ffunction-sections -fdata-sections -Wl,--gc-sections -o "../build/${test}_test" \
        "../tools/${test}_test.c" $extra newmap.c world.c render.c collide.c tables.c assets.c hud.c \
        terrain.c sound.c logo.c portraits.c textures.c hudart.c interiors.c outfits.c club_art.c minigame_art.c -lm
done
cd ../build
./mini_test
./mini_test g
./golf_test
./street_test grid
./street_test doors
./street_test voices
./street_test cardoors
./street_test sky
./street_test respawn
./street_test distances
./street_test venues
./street_test bays
./street_test player
./street_test kits
./street_test extras
./street_test boost
./street_test longrun
./street_test fleet
./street_test dents
./street_test flips
