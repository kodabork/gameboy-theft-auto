#!/bin/sh
# builds build/play (see playthrough.c). Run from src/.
gcc -DHOST -DNEWMAP -O2 -w -I. -include stdlib.h -include stdio.h -include string.h $PLAYCF -o ${1:-../build/play} ../tools/playthrough.c world.c render.c collide.c tables.c assets.c hud.c terrain.c sound.c logo.c portraits.c newmap.c interiors.c outfits.c club_art.c minigame_art.c textures.c hudart.c minigames.c -lm
