# Engineering history

Everything CLAUDE.md used to hold, word for word, moved here in v3.17. **Newest wins:** the order is not strictly by
date, and later versions replace much of what older sections say. CLAUDE.md has the rules and the present state; search
here (`grep -n "^## " docs/notes/history.md`) for how a part works, what was tried and dropped, and measurements.

## Your car bends (v3.22)
- **Idea:** for each of the 33 stored headings a net of points (every 8 pixels) holds the depth of the real model (`tools/car_depth.py`, `art/depth`), so each net point is a place on the car. A crash
  moves an 11 x 5 x 4 grid (`dent_hit`, `dent_slice`: one slice of the 11 at a time, 14k cycles); the net points move with it and today's picture is redrawn between the moved points, lighter or darker by tilt.
  Without dents the result is pixel-identical (all 69 cars, 22 headings). Level 1 pictures (11 degrees) use the same nets, scaled. Farther ones are not bent.
- **One view costs** about 350k cycles (1,240k in C at first), so it is made in pieces: `dent_work`, a share of every frame (400 units, `DENT_MOST` 2500 once it lags 3 headings or more) and waiting time. The old
  view stays until then; one that is ready is shown even if the car has turned on meanwhile (`dent_take`; without it views were made and thrown away in bends). At once only after a camera cut or more than 10 headings.
- **Large pictures:** net lines 16 pixels apart (`tall`), slanted rows in steps of 8: smoother and a fifth cheaper than 8 and 4. `warp.s` and the C in `dent.inc` must match.
- **Memory (the trap):** picture, bent picture and the one on the screen share `car_arena` (46 KB) with the traffic. `car_alloc` never gives away `dent_shown`; before, five-star traffic pushed it out and a
  whole view was made every frame (1,100k cycles). Three trucks (23, 25, 35: up to 27 KB a picture) never fit twice: `car_dent` leaves them straight.
- **Tail lamps:** marked with colours 1 to 3 in the picture it is made from, found again in the bent one (`dent_lamps`) and listed behind it, so braking only changes those pixels. The search box grows with
  `dent_far`, how far the rear really moved; a fixed 8 pixels left blue lamps after hard crashes. The PC build aborts if one is missed.
- `street_test dents`: all cars, eight knocks each, 90 views each, night, paint, braking, repair.
- Your own undamaged car goes through `car_view` now like the others (but for the starter car's ready-made pictures).
- **Crash detail** (`dent_leave` decides, `dent_mark` paints, once per view, before the lamps): up to six scuffed patches with a scratch or two (paint colours only), a cracked rear window
  (glass colours only; 60 cars have one the tool finds), a tail lamp that stays dark. Kept as places on the car, so they turn with it. `pack_dents.py` has what each colour is, the metal under the
  paint and the rear windows. About 15k cycles a view, no difference in the drives. The first try, parallel scratches alone, looked like claw marks. The roof hardly moves now: it only showed odd patches.
- **Damage only where it was hit** (owner: "why is the rear damaged from front end collisions?"). The first version shook the whole car in a hard crash and let any hard crash crack the rear
  window, to have something to see from behind: never again. Saves and the garage now keep where it was hit (`dent_where`: how hard per side, which lamps); before, `car_dents_again` made dents up
  from the amount of damage. `street_test dents` checks both for every car; 369 simulated crashes into walls, nose first: rear hit 0 times.
- `dent_count` never starts again: `dent_look` did after a repair, so the next dents could show the cached pictures of the old ones. The points near a picture's left and right edge move little
  (`dent_line`): the edge itself stays, and the strip beside it stretched into spikes (the starter car's nose).
- **Loose parts (`src/loose.inc`):** bonnet, boot, left and right front door, both bumpers, as flat textured pieces. `loose_knock` tears them (depth of the
  knock in grid units: rear bumper 32, boot 70, front bumper 45, bonnet 70, door 32 within 200/256 m of it), `loose_move` swings them, `loose_hole`
  paints the opening dark in the bent picture. The pieces are composed into one overlay picture (record `SPR_PARTS`) in small steps, mostly in the
  time the game waits for the screen (`loose_work`), and drawn right after the bent car. A new view of the car waits at most 3 frames for it.
- Every car on the map remembers where it was hit (`hurts`); **one** car at a time is drawn bent: yours, or the nearest damaged one (`dents_turn`), to
  32 m away. Far views use the bent medium picture. The shape after a save or a change of car is rebuilt from the places hit, so it is alike, not identical.
- Trap: `loose_hole` had 988 bytes on the stack (lowest stack 0x7588, **below** `__bss_end` 0x75C4). Now in EWRAM; soaks are back at 0x7850.
- Speed with loose parts, 18 drives: normal 29.58 fps, late 118, breaks 299; five stars 28.68, late 314, breaks 1629. **Not good enough for `main`.**
- Before the loose parts, 18 drives (v3.21 in brackets): normal 29.68 fps (29.73), late 76 (51), breaks 176 (114); five stars 29.11 (29.43), late 192 (126), breaks 1086 (634). Not yet good enough to release.
- **Calmer (limits `DENT_LIM` 54, was 90; `DENT_ROUGH` 10):** with more, wrecks looked melted beside the other cars. Moves under `DENT_SEEN` make no new picture. Lamps and solid blocks are
  found some columns at a time (`dent_end`): they were 100k cycles in one frame.
- **Speed, 18 drives, starter car, v3.21 -> now:** normal 29.73 -> 29.68 fps, late 51 -> 77, rhythm breaks 114 -> 173; five-star 29.43 -> 29.09 fps, late 126 -> 206, breaks 634 -> 1084. **Not yet
  as good as v3.21: not released.** About half of it is that the battered starter car loses its ready-made views (`chase_pose`).
- **Tried and dropped: your car kept at screen size in `ol_buf` and copied** (any car; lists of painted words, recorded in waiting time). Same pictures, but only 1-2k cycles a frame for most
  cars (8k for the biggest trucks) for 200 lines: changes of the camera's distance and heading leave it about half the frames, and recording costs four copies.
- **Tried:** `DENT_LATE` 4 and `DENT_MOST` 1800: no gain. Ready-made scaled pictures for every car: about 5k cycles a frame, not worth it.
- **Measured:** always battered, same drives: starter car 29.5 to 29.7 fps normal, 29.1 five-star; cars 12 and 42 (the largest that bend) 29.4 and 29.6 normal (undamaged v3.21 29.6 and 29.7). Large vehicles at five
  stars were at 27 to 28 fps in v3.21 already: `spr_draw` +30k and `car_unpack_to` +12k cycles a frame.

## Club dancers, second set of dances (v3.21)
- **Dances:** choreographed eight-counts, `tools/dance_steps.py` -> `tools/dance_loops.json` (salsa, disco, jazz with a spin). Keys on the beat for feet, weight, turn and arms; hips, knees, heels, ribs, shoulders and
  head follow from the weight, each a little later. Curves settle on the key without overshoot, so the beat is seen. The elbows come from where they should point (`ARM`).
- **Motion capture was dropped here** after five tries (salsa 60_08, Indian dance 94_*, lambada 55_02, twist 15_04): fast takes looked "like a seizure", calmed and smoothed ones like "zombies shuffling" or
  "mannequins": slumped, flat feet, no clear moves. What made the difference: upright posture, heels up on the free leg (`skeleton()` keeps the slope of the foot), steps that travel, one arm line at a time, open fingers
  (`mh_pose.CURL` x .35).
- **Music (owner):** station 8 (El Fuego, 109 a minute) instead of 1, `music_vol` at most 2 inside (7/16); `shop_leave` puts the option back. No names over the show camera.
- **Car colours** (owner: "car colors like the microbus"; the gap was there since v2.34): `borough.lookup(pal, more)`: for cars (`CAR_RICH` 0.8) losing saturation
  costs a strong colour more, so dim blue no longer turns grey or dim orange brown. Tried 1.3 and 2.5, and hue cost 2: speckles on the orange hatchback (68) and
  the van. The palette and people are unchanged. `two_tone`: the bus's white parts are not garage paint. ROM 30,676,060 bytes.
- **Engine** (owner: "drones bouncing off an artificial limiter", "can't hear the radio stations", both about a video): the bouncing was the film's autopilot tapping the gas; in the game the
  last gear sat at 94% of the top revs. `gear_reach` last entry 350 (u16 now: the pointer in `gearbox()` must match), top speed with the engine upgrade is passed in. With the radio on
  `engine_vol` is 9/16: engine -11.5 dB against -17 for the song before, about equal now.
- **Measured (S17):** ROM 30,676,172 bytes; club room 37 fps (47 before), show camera 60. 18 drives: normal late 55 of 12,060, breaks 114; five-star late 360, breaks 634 (v3.20: 57, 109, 372, 682). 4 x 20 minutes clean. Not run on hardware.
- Declined: twerking and lap dances (sexual).
- Twelve pictures a beat (96 a dance) in the show camera; the stage view uses every second one. `g_hud.club_fr` 0..95.
- **Look (owner):** no skirt, no sequins ("traditional attire"): two-pieces after a picture from the owner (scooped neck, black edging, double crossed straps), the bottoms with a regular sporty cut. Plus-size (`W8` 1.8) was "too much belly"; now toned, between athletic and soft (`W8` .55, `TONE` -1), with an hourglass shape (end of `figure()`: waist x .84, hips x 1.11). Faces stay those of grown women.
  Declined: exaggerated, sexualised bodies and girls who look young. `mh_pose` widens street people at head and shoulders; `figure()` takes a part of that off.

## Club dancers (v3.20)
- **Motion:** `tools/mocap_dance.py <bvh folder>` cuts loops of a whole number of beats (8, 6, 6) out of CMU takes 60_08, 15_04 and 60_01 -> `tools/dance_mocap.json`, six pictures a beat. Found by
  comparing pose and speed at start and end over all takes; what is left of the difference (also in heading) is spread over the loop. The poser sorts left and right by y, so bodies are posed
  with the hips to the front and turned when rendered.
- **Look (owner):** first set in full stage costumes, then swimsuits, then two-pieces, prettier and fuller-bodied. Done as sporty two-pieces, a solid build all over (maxweight target .12-.16; not exaggerated), painted
  brows, eyes, smile and hairline in `shade()` (the mesh alone gives a saw-tooth hairline). Street clothes' thickness is taken off per shared point; per triangle it tears seams open.
- **Cloth:** `tools/mh_dance.py`: the wrap skirt and the hair are grids of points (Verlet, 10 steps a picture) pushed out of capsules for thighs, shins, hips, neck and shoulders. Three rounds
  through the loop until it repeats. Legs under the skirt are 22% slimmer, else they poke through in a fast step. Hair is kept behind the face's plane. No separate effect for any part of the body.
- **Pictures:** `tools/make_club.py` (own step in build.sh, 40 s) -> `src/club_art.c`: 120 pictures small (stage, back enough that the counter menu leaves the feet free) and 120 large (show camera and booth).
  About 0.35 MB more ROM. The dither is fixed to the screen, not to the sprite, else the clothes crawl.
- **Game:** `club_t` counts beats from `music_phase` (`1 << 18` a beat), so the dancers follow the DJ's tempo; `g_hud.club_fr` 0..143 = 24 beats, after which all three loops start together. `club_booth` 2 = show camera.
  From the title (`title_mini`) the club offers only its two free entries.
- **Measured (S13):** ROM 30,224,280 bytes; club room 47 fps, show camera 60. 18 drives as v3.19: normal late 57 of 12,060, breaks 109; five-star late 372, breaks 682. 4 x 20 minutes clean. Not run on hardware.

## Voices, passengers (v3.19)
- **Lines:** `art/sound/voices.txt` (251: kind, man or woman, recording, from, to, words) -> `tools/make_voices.py <raw recordings> <folder for listening>` ->
  `voices.bin`, `voice_data.h`, `voice_kinds.h` (committed; the recordings are not). Sources and licences in `art/sound/CREDITS.md`, names in the end credits.
  Packed with the music's codec (1.19 MB).
- **The first set was rejected (owner): "robot voices", and lines that did not fit.** Out: a sci-fi trooper pack and a tactical pack (both with radio effects), dispatcher and police radio,
  the loudspeaker filter and the half rate. One kind for two situations does not work ("learn to drive" at a man on foot, "pull over" likewise), so: RAGE / BLOCK, HURT / CRY, COP / GUN / COPCAR / SLOW,
  and HELLO is only greetings. Read a recording's description before using it (one "officer" was a woman doing a request for something else). Check the finished lines with a speech
  recogniser (faster-whisper small.en): it found words cut off and the next sentence bleeding in.
- **Playing:** sound.c: one person at a time, 16 places unpacked ahead from idle_work (`voice_ahead`), by the interrupt only when there was no time. A line waits up
  to 8 refreshes until 6 places are ready. Engine and siren at 5/8 and so while `g_snd.saying`: in a chase they were 5 dB above the words.
- **When:** `speak.inc`. Police pause 4-9 s, and say nothing to a car that stands. `said` keeps every line of a kind from coming back before all were heard.
- 18 drives, v3.18 -> v3.19: normal late 54 -> 57 of 12,060, breaks 109 -> 109, busy 553.7k -> 554.3k; five-star late 330 -> 372, breaks 592 -> 683, busy 565.6k -> 567.0k. What is left
  is unpacking (`mus_frame`, 2.4k a frame), `say_make` and one more voice to mix.
- **First speed test looked awful (five-star late 873) because `speak()` used `rnd()` and so changed the drives.** Own dice: then it is the true cost.
- Tests: `street_test voices` (everything that should make somebody speak does; no repeats), `build/sound_render say out.raw` (every line through the real mixer).
- Nothing speaks in the pictures of a contact sheet that repeats the last frame: look at the length of the clip before hunting a bug.
- **Doors:** `getin.far` = who sits on the other front seat; passenger 2 in 5; `EV_BAIL` = the driver gets out on their own. `step_out`: left, left close to the car, behind, in front, right last.

## Car doors and getting in (v3.18)
- **One direction only.** Pictures of every door from every side would not fit, so the camera comes to the pictures: `getin.inc` (game.c) swings it to 33.75 degrees off
  the car's tail (view 6 of 64, `car_doors.py VIEW`) on the side of the door, at the distance and height the near car pictures were taken from
  (`door_lens`). There the car's ordinary picture (paint, wheels, lamps) fits pixel for pixel under the door's. Right door = the same mirrored.
- **Art:** `tools/car_doors.py <folder of NN.glb> [cars]` cuts the front left door out of each model (`DOORS`: hinge, rear edge, roof line, waist, top, sill, read from side
  views), renders it at 22, 46 and 68 degrees with a lining and armrest, and the seat behind the opening. `tools/mh_getin.py`: Niko's 7 poses and 3 of a driver for 9 people, posed by
  hand on the MakeHuman skeleton. Both are checked in (`art/doors`), so a build needs neither the models nor MakeHuman. `tools/pack_doors.py` -> `build/doors.bin` (191 KB, runs
  of pixels; zlib would halve it) and `src/doors.h`. **Its car order is the game's (`borough.slots`), not the file numbers.**
- **Drawing:** render.c `door_compose` puts seat, driver (only inside the opening), door and people in front together in `ol_buf`, one part a frame (3 frames a picture), while
  the last one still shows. The result is one picture, the last record of the pack (`SPR_KIT`, empty in the ROM; `car_pixels` hands out the columns), pushed as
  `SPR_OUTLINE | PED_PLAYER`. `check_city` keeps its standing picture out of `ol_buf` while `door_on`.
- **Play:** `door_use` (R) -> `GET_WALK`, `GET_IN` or `GET_OUT`; `pl.in_car` changes at the end only. `game_build_scene` sets it for the time of drawing. `toggle_car()` is the old way at
  once: burning car, standing on a car, no room at the door, a house where the camera has to stand, garages.
- The picture is 256/228 larger on foot; `foot_zoom` now takes that back gradually on the way to a car (it used to jump).
- Time: about 2 s with a driver, 1.5 s without, plus the walk. Late frames: none while the door moves, a few 3-refresh frames while the camera swings.
- Test: `street_test cardoors` (every car, both doors, with and without a driver, six starting places).

## Stepping legs, on-screen aim, blobs, nibble packing (v3.17)
- **Legs and upper body** (owner: "like he is on ice skates", then "his upper body seems so stiff"): `tools/mh_legs.py`. Niko on the move with a gun up or
  fists is two sprites at one depth: upper body first in the list, legs second (the later one is drawn behind). Legs: 9 views x 12 steps forwards,
  16 x 12 sideways; 18 punches; upper bodies 6 weapons x 9 views x 6 sways (`TWIST, ROLL, LEAN, DIP = 14, 6, 4.5, 3`; the stronger try was 17, 7.5, 5, 3.5).
  `tools/mh_legs_numbers.py` and `leg_picture` (game.c) say where: the far numbers of `PED_BOHDAN`, `PED_DEE` and `PED_MARTA`. scene.s and the PC's
  `scene_peds` therefore always draw those three from their near set.
- `walk()`: speed is kept as a direction in the world while the body turns (`foot_s` sideways), no sprint with a gun up, steps by distance (1.8 m a cycle).
- **Aim:** `on_screen` for people, cars and rockets; a target is dropped 1 m outside the picture; `turn_to` (a quarter turn in 1/16 s) instead of a jump.
- **Blobs:** `car_pixels` took the lamp bits of `Sprite.mods` (11, 12) for an outfit number. Mask with 7.
- **Packing** (`tools/zip_pack.py/.c`, after pixel_pairs.py: `build/sprpack_pairs.bin` -> `build/sprpack.bin`): everything that is unpacked before it is drawn
  is a stream of nibbles; a table a car or person (48 bytes a colour: 14 codes of 1 nibble, 31 of 2) says what they mean after each colour. The tables of all
  interlock. Column outlines are tokens of 1 to 3 column bytes. 31.7 -> 28.45 million bytes (27.4 with the police cars packed). `car_open`, `car_columns`, `car_unpack_to` (wallcol.s; C in render.c).
  cover_blocks.py and the checks read the pack before this step.
- Checked: all 14,189 pictures through the ROM's own ARM code in an emulator library (unicorn), whole and in random pieces, pixel by pixel.
- **Check the pictures that are NOT packed too.** The first version took the see-through pixels right behind a stream for padding and garbled Niko's normal pictures;
  the check of the packed ones, soaks and all tests passed. zip_pack.py now compares every picture of both kinds, and 3,344 frames of four drives are
  identical to the unpacked build. Always look at pictures from the final ROM, on foot and in a car.
- Unpacking: 18 cycles a pixel for cars, 19-20 for people (first version 20 and 23, before this packing 12). Runs of one colour are filled without reading back,
  copies of 2 and 3 pixels skip the set-up, and the packer weighs cycles against size (`NIB` and friends in zip_pack.c). **The three police cars
  (`PLAIN` in zip_pack.py) keep their pixels unpacked**: half of all unpacking in a chase, +0.9 MB. `car_columns` runs from `.fast3`, the rest from IWRAM.
- `UNPACK_LINES` and `car_room` (gba_main.c) must know the unpacking speed: with the old values late frames in normal driving doubled. 4 instead of 5 changes nothing.
- 18 drives, before packing -> now: normal 27 -> 42 late of 12,060, breaks 66 -> 88, busy 552.4k -> 553.0k; five-star late 408 -> 401, breaks 741 -> 716, busy 567.4k -> 567.3k.
- **Tried and dropped:** weighing cycles more than `NIB` 37 does (14: +0.3 MB for 1%).
- **Looked at and left:** wall textures (every column is different; the repetition is inside them, and rows must be read at once), garage masks (at most 0.1 MB
  without more work a pixel), map, music (packed already), far cars and walkers' pictures read straight from ROM (packing them costs frames).
- `car_slot` is 48 bytes a slot (gbaprof `CHECK_SLOTS` knows). IWRAM `__bss_end` 0x75C0, lowest stack in four soaks 0x7858.

## Hard rules
- **Crash guard: keep stock memory timing.** The crash after 15-20 minutes on real GBAs came from fast (1 wait state) EWRAM. Release builds keep EWRAM at Nintendo's 2 wait states (0x04000800 is never written) and the Game Pak at 3/1 (`WAITCNT` 0x4317). gba_main.c refuses to compile `EWRAM_FAST` or another `WAITCNT_VAL`, and build.sh fails if the ROM references 0x04000800, unless `EXTRA_CF` has `-DALLOW_FAST_MEMORY` (hardware tests only, never a ROM for the owner).
- **Never commit ROMs** (`*.gba`) or any commercial ROM. `.gitignore` already excludes `build/`, `*.gba`, `*.elf`, `*.o`.
- **ROM size: below 32,000,000 bytes, and keep room free for additions** (owner, v3.15.1: "below 32mb dude. Not 32.6 or whatever"). tools/fixrom.py enforces it. Older notes about 30, 31 or 33.5 million are out of date.
- **Keep the repo private.** It uses GTA and Game Boy trademarks.
- **Cars:** the owner's own fleet (`art/fleet`, 39 vehicles, v1.6) plus 30 more from the codex repo (`art/borough`, v2.34; the owner asked for the cars and **nothing else** from that build). Body shapes follow real models; the owner knows the risk. Don't add more real-car shapes on your own, and keep both `CREDITS.md` files (CC BY 4.0 attribution) with the project.
- **All cars must look like one set** (owner): same windows, same light, same highlights, little noise. Never give one group of cars its own finishing step.
- **Title logo:** since v0.46 the title screen shows the owner's own logo, `art/title_logo.png` (stacked "gameboy theft auto" with a red "New York"; the owner chose it knowing it resembles the GTA style). `tools/make_logo.py` shrinks the stacked words to 80 px high and, separately, the red "New York" (cut out around the red pixels) to 128 px wide so it stays readable, matched to the palette with the red snapped to HUD red 252 (`LOGO_NY=font` redraws "New York" in a font instead; the owner preferred the art). Don't redesign it unless asked. Since v3.0 every letter gets a full 2 px outline after the two parts are joined, and "New York" sits right under "auto" as in the art.
- **A crash alone must never kill the player.** Since v0.21 (the owner's request) staying inside a car until it explodes is fatal, so a burning player car always gets at least 4 s and can be bailed out of at any speed.
- **Frame rate goal: 30 fps without losing any visual fidelity** (the owner's standing request). Speed must come from drawing the same picture faster, never from shorter draw distance, lower detail, fewer people, cars or props, or lower resolution.
- Commit messages end with a `Co-Authored-By` trailer for the model in use.
- Bump the version and add a "What's new" section to `README.md` with each release.

## Build
Toolchain: clang (arm7tdmi target), ld.lld, llvm-objcopy, python3 with numpy and Pillow. No devkitPro.

```
LOGO_ROM=/path/to/a/gba/rom/you/own.gba ./build.sh     # writes build/steelharbor.gba
```

- **Boot logo:** `LOGO_ROM` supplies the Nintendo boot logo bytes. The owner used their own Grand Theft Auto Advance ROM. Emulators boot without it; real hardware needs it. Ask the owner for the file if real-hardware testing matters.
- **Fresh clone:** `build/` is empty, so the first build generates `build/terrain.bin` (quick) and renders every sprite into `build/assets.bin`. The sprite render runs on every CPU core (about 7 minutes on 4 cores) and caches each frame in `build/cache/`, so re-running after a model change only re-renders what changed. Run it in the background:
  ```
  nohup sh -c 'python3 tools/make_assets.py src/assets.c build/assets.bin && \
    python3 tools/append_props.py src/assets.c src/assets.h build/assets.bin && \
    python3 tools/append_fx.py src/assets.c src/assets.h build/assets.bin && echo DONE' \
    > build/regen.log 2>&1 &
  ```
  `src/assets.c` and `src/assets.h` are committed, but they must match `build/assets.bin`. Always run all three steps together.
- **Header:** title `GBTHEFTAUTO`, code `SHRB`, written by `tools/fixrom.py`. The save type tag `SRAM_V113` lives in `gba_main.c`.
- **Delivering:** copy `build/steelharbor.gba` to the owner as `gameboy-theft-auto.gba`. Their Mac folder is `/Users/parkermoore/GBA GTA`.

## Layout
| File | What it holds |
|---|---|
| `src/game.c` | All game logic: player, cars, traffic, police, peds, weapons, damage and explosions, missions and story, cutscenes, save, menus. Thumb code in ROM. |
| `src/render.c` | Mode 4 renderer (120x160 logical): floor-cast ground, per-column walls, sky, sprites with mirror flip (bit 15 of the frame number). On the GBA the drawing itself is assembly (next row); the C versions here are the reference and draw the PC build. |
| `src/wallcol.s`, `nmrun.s`, `sprites.s`, `actors.s`, `scene.s` | v3.6, ARM: buildings, ground, sprites, the moving of cars and people, and what is in view. See "One routine per job" below. |
| `src/collide.c`, `src/sound.c` | ARM code in IWRAM. `sound.c` is the mixer. |
| `src/hud.c` | HUD: OBJ 8x8 text glyphs, framebuffer rects, radar, title, pause menu, dialogue/letterbox. |
| `src/gba_main.c` | Main loop. The page flip happens in the VBlank IRQ (`flip_req`, `divmod.s`). Buttons are latched every VBlank (`key_latch`). |
| `tools/cars3.py` | Car models, rendered by `tools/sprites_sdf.py`. Only headings 0..n/2 are stored; the rest are drawn mirrored. |
| `tools/make_assets.py`, `append_props.py`, `append_fx.py` | The sprite pipeline. |
| `tools/sheet.py` | Car contact sheet. |
| `tools/gen_terrain.py` | The map: districts and block kinds (`city_kind`, `city_district`), coast ring, river mouths, radar map. Writes `build/terrain.bin`, `src/terrain.c/.h/.s`. Re-runs whenever it is newer than `build/terrain.bin`. |
| `src/host_main.c` | PC build for testing (see Testing). |

## Old grid map (v0.30; `NEWMAP=0` since v1.4)
- 20 x 20 blocks of 64 m (`NB` in `world.h`, from `CITY_NB` in `terrain.h`); roads 0..NB at `ROAD_C(i)`. Coast ring around it, 1424 x 1424 terrain cells of 1 m.
- Districts: Docks/Old Town (blocks x<8, y<8, Act One), river (x=8), Harbor Park (y=8), the Heights (x<8, y>8), Downtown (x>8, y<10), Industrial (x>8, y>=10), Gull Island (x>=15, y>=15, channel at row/column 14).
- Block kinds: built, park, water. Water blocks are solid (terrain_m is WATER there; `water_push` pushes to the nearest quay).
- Everything per-frame is bucketed per block: `blk_start`/`tree_start` (world.c), lamps, props, roof props (game.c). Never loop over every building or prop.
- Parked cars: a pool of slots that follows the player (`park_spot`, `recycle_parked`, `PARKED_NEAR`).
- Host debug key `((dir+1) << 16) + (bx << 8) + by`: drop the car on road `by` at cross street `bx` (dir 0..3).

## Shops (v0.31)
- `setup_shops` in game.c: a table of (block, type); the door is on the block's east sidewalk (`x = bx*1024 + M(62.5)`, `y = by*1024 + M(30)`), skipped if the block is not built. Types: NY Guns, Corner Mart, Pawn & Loan, Motor Sales.
- Walking into the door beam (`FX_MARKER + 1`) switches to `GS_SHOP`; `shop_update` runs the buy menu and the hold-up. Robbery only when `mstate != 1`, armed, and the shop's cool-down is over.
- Art: `tools/make_interiors.py` ray-casts each room (boxes with simple textures), adds the clerk (a `Human` with a hands-up variant) and maps everything to the sprite palette into `src/interiors.c` (room, counter layer drawn over the clerk, clerk poses). `build.sh` re-runs it when the script or `src/assets.c` changes. The HUD draws shop text into the frame buffer (`text_f`), not as OBJ glyphs, because the menu needs more than 96 characters.
- Host debug key `0xF10 + i`: stand in front of shop i (also clears the wanted level and adds $5000). Shop 0 is the pool hall, shop 1 the bowling alley.

## Minigames (v0.32)
- `src/minigames.c`: `mini_start(MINI_BOWL / MINI_POOL)`, `mini_update` (returns 1 won, 2 lost), `mini_draw` (called from `hud_draw` through the `hud_*` helpers). `GS_MINI` in game.c runs it; bets come from the venue's shop menu (`K_PLAY`).
- Bowling: lane coordinates in mm, two projections (down the lane, and the pin cam) whose constants come from `make_interiors.py` (`minigame_art.h`). Artie bowls whole frames by weighted random rolls.
- Pool: positions in 1/256 px on the 240x160 table; the CPU picks the best ghost-ball pot (cut angle, distance, blockers) with a small aim error.
- `tools/mini_test.c` plays 20 full games of each and checks they all end; `mini_test table` prints pins knocked per start spot and hook.
- When the full-screen 2D screens (shops, minigames) are up, `gba_main` skips the 3D render.
- Speed (v0.38): full-screen opaque pictures (`room_*`, `lane_img`, `pincam_img`, `pool_img`) go through a DMA fast path in `blit_img` (the generator aligns them to 4 bytes); HUD text uses hardware OBJ glyphs and falls back to frame-buffer text only past `MAX_TXT` glyphs; the radar and scene build are skipped on 2D screens; pool physics runs fixed 1/256 s steps and skips resting ball pairs.
- Test builds: `EXTRA_CF="-DDEBUG_MINI=1" ./build.sh` (2 = pool) boots straight into a minigame, for `gbaprof` frame-rate checks and screenshots. `mini_test g` reports how often throws find the gutter.

## Street crime (v0.34)
- `street_life` (game.c, "street crime" section) starts one crime at a time near the player, 70-140 s apart by day (v1.5), never during a job or while wanted: `S_MUG` (a civilian runs at a victim, or at a traffic car for a carjacking: `tgt` = ped, or 100 + car), then flees (criminals run 4.4 m/s, cops 5.0). `dispatch_police` sends the nearest beat cop (`S_COPCHASE`) or a patrol car (`crim_police`, which `update_police` aims at the criminal while `wanted == 0`). Armed criminals (`crim == 2`) get shot. `kill_ped` turns a player kill of a criminal into a $100 reward.
- `tools/street_test.c` stands the player in free roam for 10 game minutes and prints the counts (and fails if the player ever gets wanted).

## Stats (v0.40)
- `Stats st` in game.c: counters updated where things happen (`kill_ped`, `car_damage`, the muzzle flash in `player_fire`, `respawn_player`, `shop_leave`, the minigame payout, and once a frame for time, distance and wanted). Saved by `save_write` at SRAM offset 256 (`stats_write`, own magic and checksum), read back in `load_game` after `new_game_state`. Shown by `stats_show` (pause menu > STATS).

## Day and night (v0.43)
- `game_tod()` = 9:00 + `st.play_s` seconds as minutes (one game minute per real second, saved with the stats). `palette_tod` (world.c, ROM) re-tints the day palette into `PAL_BG` when the minute changes: channel scaling toward moonlit blue, a dusk/dawn warmth peak at 19:00 and 6:00, a navy sky gradient (entries 0-7), and warm lit windows on the light glass entries (`WPAL(MAT_GLASS, f, 1)`). HUD colours 252-255 are untouched; `game_daylight_screen()` keeps title, shop and minigame screens in daylight. Street crime runs more often at night. Host debug key `0xD00 + hour` sets the clock.

## Headlights (v0.44)
- NPC dots: `game_build_scene` pushes two sprites with frame `SPR_LIGHT` (+0 headlight, +1 tail) per car that faces toward or away from the camera after dark. `lamp_dot` in render.c draws them in HUD colours 252-254, which are never night-tinted. Each dot sits at the car centre's depth, with its depth offset turned into height (`sin_e`), so it lines up with the pre-rendered sprite.
- Player beam: `game_beam` (game.c) projects a ground wedge (plus a wall splash when `world_point_blocked` hits within 40 m) into a window span per scanline (`beam_tab`) and a brightness per scanline (`beam_lv`). `beam_vblank` (gba_main.c, called from the VBlank IRQ in divmod.s before the flip) feeds them to WIN0H/WIN1H by HBlank DMA 0 and to BLDY by HBlank DMA 3. DMA 3 is otherwise used only by `blit_img` on the 2D screens, where the beam is off. Brightening applies to BG2 only, so HUD OBJ glyphs are untouched.
- `gbaprof` emulates both tables in its frame dumps; the host build applies them in `dump`. Test builds: `EXTRA_CF="-DDEBUG_HOUR=23" ./build.sh` starts a new game at 23:00.

## v0.45 was rolled back (did not boot on the owner's real GBA)
- v0.45 (packed sprites `sprpack.bin` + `spans.s`, unrolled division in divmod.s, `-O3` for ROM code, `world_collide` in ROM, IWRAM up to 0x7420) booted in mGBA and gbaprof but not on the owner's Game Boy; v0.44 does. The owner chose to continue from v0.44 (v0.46 = v0.44 + new features). The v0.45 code is in git history (commit 0f19c22) if the speed work is ever retried; bisect it on hardware first.
- Kept from that work: `tools/gbaprof.c` (FIXDT key script indexed by game frame so runs are identical at any speed; `NOOBJ=1` dumps without the OBJ layer; `STACK=1` prints the lowest stack address) and the boot logo in `tools/fixrom.py`.
- Rules learned: never store single bytes to VRAM where only one pixel should change (a byte store writes both pixels; use a volatile halfword read-modify-write, and check `llvm-objdump -d build/render.o | grep strb`). Since v1.1 the wall and one-column sprite loops in vfill.s (`texcol`, `texcol1`, `sprcol1`) use STRB on purpose, because there both pixels of the halfword get the same colour (GBATEK: bitmap-mode BG VRAM up to 0x6013FFF duplicates the byte). The v0.44 sprite blitter has one such `strb` (the right-pixel-only case in `blit`), which leaves a stray pixel on some sprite edges on hardware; fixing it in isolation is safe.
- mGBA runs headless through libmgba (apt `libmgba-dev`); a small runner lives in the scratchpad (`mgrun.c`).

## Pause menu map (v0.46)
- Pause > MAP (`map_page` in game.c) fills `g_hud.map_*` with every shop (10 + type) and the job blips, and sets `g_hud.map`. `map_draw` in hud.c copies a 160x160 day-palette copy of `radar_map` (built once into EWRAM by `map_build`, nearest palette entries) into the middle of the screen, then draws the markers and the legend.
- Marker colours borrow sky palette entries 1..6 (`map_marker_rgb`), which gba_main loads while the map is up and restores with `palette_tod` afterwards; the map counts as a daylight screen. The 3D render, scene build, radar and beam are skipped while the map is up, and the OBJ radar is hidden (also on the stats page).
- Minigames ignore A and B after `mini_start` until both are released (`input_lock` in minigames.c), so the menu press does not shoot.
- v0.47: each venue's first menu item is a free game (`mini_bet == 0`: no payout, wins still counted). START in `GS_MINI` pauses (`mini_paused`, menu drawn over `mini_draw` in hud.c): RESUME (calls `mini_resume`, which re-arms `input_lock`), RADIO, QUIT GAME (back to the counter; the stake, already taken, is forfeited). Returning to the counter calls `shop_update(0, 0, 0)` at once so the street never flashes for a frame; `shop_update` keeps `g_hud.money` current.

## Speed (v0.48)
- Measuring: `gbaprof` and mGBA read 2-5% higher than the owner's GBA (calibrated with benchmark ROMs:
  city 17.9 hardware / 18.3 mGBA / 18.9 gbaprof). Frames are pipelined (game logic for the next frame
  runs while the last one waits for its flip), so fps ~ 16.78M / average cycles per frame.
- Test builds (all `EXTRA_CF`): `-DDEBUG_RX=bx -DDEBUG_RY=by` start the car on road `by` at cross street
  `bx` (downtown 9/4, north coast road 1/0); `-DDEBUG_WANTED=n`; `-DBENCH -DBENCH_N=.. -DBENCH_K=..
  -DBENCH_F0=a -DBENCH_F1=b` drive a key script with a fixed game clock and show fps x 10 top left
  after frame b; `-DDEBUG_SWEEP` (with BENCH_N/K for the intro) visits every grid crossing in 4
  directions and every 6th coast waypoint, 8 frames each, and stores ticks/4 per sample in SRAM (u16;
  read with `SRAM_FILE`); `-DSWEEP_ONLY=s` parks at sample s (for `PROF`); `-DDIV_TEST` checks the
  division helpers (result in SRAM). Default builds keep stock EWRAM timing and 3/1 ROM waits with prefetch.
  For hardware comparisons, test `-DWAITCNT_VAL=0x431B` (2/1 ROM) and `-DEWRAM_FAST` (1 wait state after a boot probe) separately, each with `-DALLOW_FAST_MEMORY` (see the crash guard). `ROMOPT=-O1 ./build.sh` changes the Thumb files' optimisation.
- gbaprof extras: `WAITPC=addr` (busy time per frame), `STACK=1` also prints where the stack was
  deepest and writes `stackdump.bin` (return addresses on the stack at that moment).
- Assembly in `src/vfill.s` (IWRAM): `vfill`/`vfill2` (wall bands; remainder by computed jump),
  `grid_span`/`grid_span2` (street-grid ground), `gen_run`/`gen_run2` + `gmiss` (off-grid ground: a
  pixel reuses the last colour while it stays in the same terrain cell, half-cell of lane-free road or
  1/16 m texel; r10 holds colour << 16 | reuse size >> 16). The C versions stay in render.c for the PC
  build (`#ifdef HOST`); `_Static_assert`s pin the constants the assembly hard-codes.
- Lane lines off the grid: `tools/gen_lanez.py` writes `build/lanering.bin` (u16 per block of road
  samples in the coast ring: one zone, plain terrain, per-pixel, or an index into `build/laneside.bin`,
  2-bit texel maps with a 4-zone palette), included by `src/lanez.s`. Regenerated by build.sh when
  terrain.bin changes. 337 blocks with more than 4 zones use the `lane_blk` path (lane_block, ROM).
- Walls: storeys above the rows still to fill are skipped, storey band rows come from a running value
  (`v`, `dv`), colours are packed pairs (`BANDP`). Ground: per-row bit masks of the column pairs that
  show ground (`addA`/`addF`), whole-row spans below the lowest wall. Sky: `cloud_bits` (EWRAM).
- Pickups are indexed by block (`pk_index`, `pk_near`; ascending order kept, so behaviour is unchanged).
- Worst views (sweep): the coast ring road (~16 fps typical in gbaprof) and parks with several big trees
  close up (sprite overdraw). Ideas not done: front-to-back sprites with per-column solid spans,
  trimming transparent sprite rows (as v0.45 did; test on hardware first), the strip club (owner's idea).

## Strip clubs (v0.49)
- `SHOP_CLUB` (type 6, "THE VELVET ROOM"), shops 32-35 at blocks (5,2), (12,4), (15,12), (6,11). Menu `club_items`: `K_WATCH`, `K_TIP` ($20), `K_DANCE` ($200, booth view for 15 s: `club_booth`, B leaves), `K_HEAL` drink, `K_TROUBLE` (thrown out, -15 hp, shop `cd` = 120 s barred). No robbery in clubs. Entering switches the radio to KICK 104.5 and `shop_leave` restores it. Tips and dances: `cst` saved at SRAM offset 448 (`club_write`/`club_read`, own magic), shown on the stats page.
- Art: `make_interiors.py` `club_room()` / `booth_room()` and `char_layer()` write `src/club_art.c/.h` (`stage_img[2][8]`, `priv_img[3][8]`, `booth_img`, `bouncer_img` plus positions) and `build/interiors_preview_club.png`. hud.c draws the stage dancers (frames f and f+3) and bouncer before the clerk, or the booth view when `g_hud.club_booth`. Re-run `make_interiors.py` by hand after changing `sprites_people.py`.
- Dancers: `Human` outfits `dancer_a/b/c` (`bikini=True`: tiny top and bottom, the rest skin; fuller glutes, bust and thighs) and `mode='dance'` (hip sway with planted feet, arms overhead). The owner asked for very skimpy but never nude: keep the cups and bottom covered.
- Test builds: `EXTRA_CF="-DDEBUG_SHOP=33"` starts on foot at shop 33's door (gbaprof/mGBA screenshots); host key `0xF10 + i` reaches every shop (0xF30-0xF33 are the clubs).
- v0.49 also: coast traffic stays on the road (`Car.cp` is u16; only cops leave it), drivers flee gunfire and explosions (`car_panic`, `traffic_rejoin`, `Car.flee`), and the ROM trim (29.1 -> 24.7 MB): `tools/pack_terrain.py` packs the coast ring into `build/tring.bin` (`src/tring.s`, lookups `tm_cell`/`tr_cell` in collide.c, full arrays on HOST), `gen_lanez.py` dedupes texel maps. ROM wait states 2/1 (`0x431B`). `__bss_end` is 0x74FC, lowest stack 0x7850: fine, but check with `STACK=1` after IWRAM changes.

## Next version (v1.1, from v1.0)
- **Build defaults.** `build.sh` exports `NEXT_ASSETS=1 CAR_PR=1 PEOPLE_PR=1 CAR_HDRI=art/hdri/wide_street_01_1k.hdr` and compiles `tools/raster` (C triangle rasteriser, git-ignored).
- **Sprite cache.** The cache key (`frame_render.job_key`) includes those variables (`CAR_HDRI` is an absolute path) and the hashes of `carmesh.py`, `sprites_people.py`, `car_models.py` and `raster.c`. Editing any of them re-renders about 13k frames (about 30 min). Per-car lamp positions live in `make_assets.py` (`lamp_info`) for that reason.
- **Cars.** `tools/carmesh.py` `MeshCar` builds lofted meshes from the specs in `tools/car_models.py` (39 models, mixed eras).
  - `render_pr` does image-based lighting from the HDRI (`cars3.env_hdri`, light directions mirror-symmetric because stored frames are mirrored), shadow maps through `raster`, sun at 4.5x sky and ACES tone mapping.
  - Material ids: 0-9 car, 10-14 cloth/trousers/leather/skin/hair.
  - `make_assets.py` writes `car_lamps[N][5]` (front height, rear height, front and rear lateral offsets, roof). game.c uses it for night lamp dots and the siren.
- **People.** `tools/humanmesh.py` `MeshHuman` (lofted body sections, posed by the `sprites_people` skeleton) is rendered with the same lighting. PED_SS 3, CAR_SS 4, no outline. `make_interiors.py` uses it for dancers, bouncer and clerks (`Clerk`).
- **Building textures.**
  - Inputs: `art/cc0` (ambientCG CC0 photos, 256 px) plus `make_facades.py` and `signs.py` (our own windows, shop fronts, signs).
  - `tools/make_photo_textures.py` writes `src/textures.c/.h` and `build/textures.bin` (`src/textures.s`). build.sh regenerates it when missing. The output is deterministic: a clean build gives a byte-identical ROM.
  - Palette: textures 224..251, sprites 104..223.
  - render.c `draw_wall` samples per pixel through `texcol` (vfill.s), with 8 variants (lit/shade x 4 fog) x 4 mips. The screen-edge fix clamps `u` and the near-plane `izb`.
  - Cost: about 11% (city bench 18.7 vs 21.1 fps in gbaprof).
- **HUD.** `tools/make_hudart.py` writes `src/hudart.c/.h`: big digits, weapon icons from `tools/real_icons.py` (pistol and SMG shrunk from real profiles; long guns and the fist laid out pixel by pixel), stars and a heart. These are 4bpp OBJ tiles at OBJ tile 672, palette bank 6.
  - hud.c `spr()` and `big_num()` draw the right-aligned cluster (`XR = 237`). `TxtObj` has `shape`.
  - Test build: `EXTRA_CF="-DDEBUG_SHOP=3 -DDEBUG_GUNS=1"` starts on foot with every gun (L cycles).
- **Wanted heat.** game.c `crime(level)` adds heat (5/10/16), stars at `heat_star[] = {0,1,14,32,55,85}`, floor of 2 stars for level-2 crimes. Witnesses are 1 in 6 within 28 m; police ram threshold `> 9`; cool-down 7 s per step.

## Speed (v1.1 work, after the textures)
- Bench (`tools/bench.sh`): v1.0 21.07 fps, v1.1 18.70, 20.61 before EWRAM 1 wait state. Picture check: `verify.sh` in the scratchpad dumps 34 frames of the FIXDT drive and compares them with a reference ROM, masking the radar, clock and speedometer (they depend on timing). Every change so far keeps the 3D view pixel-identical, except the deliberate texture padding (below), which was proved equal to "old algorithm with past-the-end rows given the edge colour" on the PC build.
- Sprites are packed (compression, v1.1): `tools/make_pack.py` writes `build/sprpack.bin` (`src/sprpack.s`, `spr_pack`; `build/assets.bin` is no longer linked). Per frame a u32 offset to a block: u32 pixel base, then per column `rel | top << 16 | end << 24`. A column stores rows top..end-1, which cover the opaque rows of itself and its `PAD_R` (1) neighbours, so a pair of adjacent source columns can be read over the rows of both. Stored values are palette indices (`SPR_PAL_BASE` 103 already added, 0 = transparent). 24.5 MB of sprites became 19.8 MB with tables; the ROM went from 30.3 to 24.6 MB.
- Compare columns, not pointers, for "same column": two packed columns can give equal row-0 pointers. `(z << 16) / upx` uses exact cached reciprocals (Granlund-Montgomery, table by divisor). (The column loops are in sprites.s since v3.6; `blit` in render.c is the reference.)
- v0.45 also packed sprites and did not boot on the owner's GBA (cause never found): this needs a real-hardware test before release.
- Walls: `tex_column` in render.c is the reference for wallcol.s (v3.6).
- Texture padding: each texel column of each mip is followed by `TEX_PAD` (6) copies of its last texel, so rows that sample a little past a section (storey-edge rounding, up to 5 texels seen) get the edge colour without a per-section fix-up.
- Radar: rows are built into a nibble buffer and packed 8 pixels per word, with the map bounds checked once per row (old and new compared on 20,000 random cases).
- Tried and dropped (slower or IWRAM-hungry): hand-written assembly for the storey loop and for the whole `tex_column` (the compiler's code was faster), carry reload in `sprcol2`, texel-pointer caches across columns, whole-block culling of buildings (+0.05 fps for 544 bytes of IWRAM) and of roof props, an engine-sound clip skip (the compiler duplicated the loop), a shared reciprocal for the two per-wall step divisions.
- EWRAM 1 wait state (`ewram_fast`, gba_main.c, ROM; **off since the crash fix**, see Hard rules): the owner plays on GBAs. It writes 0x0E000020 to 0x4000800, checks 512 words of `ewram_probe` with 4 patterns and restores 0x0D000020 on a mismatch (a GBA Micro does not run 1 wait state). Bench 20.61 -> 21.41 fps (v1.0: 21.07).
- IWRAM room: rarely heard sound loops (horn, nitro, door) run from ROM as Thumb (`THUMB_FN`, `.romcode`); crash, body hit and the effect voices stay in IWRAM (moving those to ROM cost frame rate in the bench). `lamp_dot` (night dots) is ROM Thumb.
- v1.2: the starter car (game_init and the new game in game.c) is `CAR_COUPE_BLUE`, the lime 2000s tuner (model names don't match colours). The muscle fastback was tried: its bigger sprite, always on screen, costs about 3% in the bench. The on-foot ammo count sits left of the money (hud.c); v1.1 drew it under the money digits.
- Bench v1.2 (lime tuner start): day 21.55 fps, night 20.37 (v1.0 21.07 / 20.34).
- Bench after compression: day 21.36 fps (v1.0 21.07), night drive (`-DDEBUG_HOUR=23`) 20.11 (v1.0 20.34, v1.1 before compression 20.22). IWRAM `__bss_end` 0x7548, lowest stack 0x7850.

## Car handling (after v1.2)
- `handling[CAR_NSETS]` in game.c (just above `drive`), indexed by sprite set (`handling_of(model)` via `car_set_of`): top speed (m/s), accel (1/10 m/s^2, tuned so 0-60 mph runs 2.4 s supercar to 9.7 s box truck, tops 79-153 mph), brake (m/s^2), grip below/above 70% of top speed (old all-car value 10/7), turning circle `r0` (1/10 m) and its widening with speed `rk`, `mass` (16 = average; `collide_pair` splits impulse, spin and damage by mass) and engine `note` (pitch x/16; gears are spread over each car's top speed). Nitro adds 18 m/s to the car's own top.
- `tools/handling_test.c` (build from `src/` like mission_test, run from `build/`) prints 0-60, top speed, braking distance and turning circle for every model.

## Hills (v1.3)
- On by default (`HILLS` in engine.h); `EXTRA_CF="-DNO_HILLS"` builds the flat city (build.sh then skips `src/hills.s`). Host builds and the test tools get hills too.
- Terrain: `tools/gen_terrain.py` "city hills": `HILL_DEF` bumps (the Heights, centre (3.3, 14.6) 24 m, plus two small ones; Old Town (3.6, 3.2) 13 m), flattened to `QUAY` (1.5 m) toward the sea and every water block. Downtown, Industrial, Gull Island and the park are exactly flat, and water inside the grid stays at quay level, so views there use the fast flat path. Inner streets reach about 20% grade. The coast ring keeps its own rolling heights. `terrain_hc` (8 m cells) is what physics and rendering read.
- Renderer (render.c, "Hills, the way racing games draw them"): the height profile straight ahead (`hill_t.hp`, 18 samples 16 m apart) is taken to hold across the view, so each screen row is still one depth (`row_z`). `hill_prep` (ROM Thumb, run in `render_prep`) checks the 64 m flat cells (`cflat`) in view; a flat view just fills `row_z` (cached while the eye height is unchanged). A hilly view samples the profile (`hill_sample`) and marches the fixed list of 30 depths (`hill_march`): both are ARM in IWRAM, in `src/hills.s`, and `hill_t`'s layout is pinned by a `_Static_assert`. `hz_y[k]` is the first row of ground nearer than step k, looked up as `OCCL(z)` = `hz_y[hz_of[z >> 4]]`. Buildings stand on the lowest profile height under their corners (written out in `draw_buildings`); walls are clipped where nearer ground rises (`wall_occl`, ROM Thumb, once per wall); sprites stand on the profile (`spr_ground`).
- Lot texels: `tile_pal` is followed by `lot_base` in rows of 32 (`lots_init`), so `glot` in vfill.s needs no stack.
- Speed (bench.sh, Old Town start, which has a hill): flat 22.56 fps, hills 22.01 by day; night 21.48 / 20.93. North edge road: 18.33 / 18.13. Every speed change kept the 3D view pixel-identical (`cmpdump.sh` in the scratchpad compares frame dumps of two ROMs).
- Game side: `ground_h` / `ground_rise3` (ground.h); the camera boom skips its ground checks when no height sample near it is high enough (`boom_bank`, exact); `water_out` (world.c, Thumb) is the rare push out of the water.
- IWRAM: `__bss_end` 0x7714 with hills (0x722C without); deepest stack seen 0x7A30 (bench drive, minigames, shops).

## Memory budget
- **IWRAM:** the stack sits at 0x7E00. v0.48: `__bss_end` 0x739C, deepest stack about 0x77F0 (check both with `STACK=1` after any IWRAM change). Keep `__bss_end` (`llvm-nm build/steelharbor.elf | grep __bss_end`) at or below about 0x7400 (v0.20: 0x6A5C, after `g_world` moved to EWRAM; v0.31: 0x6CDC, after the radar icons moved to ROM). render.o, collide.o and sound.o code lives in IWRAM; code that runs once or rarely goes in ROM with `__attribute__((section(".romcode")))`.
- Put big arrays in EWRAM with `EWRAM_BSS`.
- Thumb code has no fast divide. Avoid `/` in hot paths (reciprocal multiplies are used throughout) and avoid 64-bit division entirely.

## Testing
- **PC build:** run from `src/`:
  ```
  gcc -DHOST -O2 -w -o ../build/host host_main.c game.c world.c render.c collide.c tables.c assets.c hud.c terrain.c sound.c logo.c portraits.c
  ../build/host "frames:hexkeys,..." "dumpframes"
  ```
  Dumped frames go to `build/fNNNN.ppm`.
  - Keys: A=1, B=2, SELECT=4, START=8, RIGHT=0x10, LEFT=0x20, UP=0x40, DOWN=0x80, R=0x100, L=0x200.
  - Debug codes: 0xF00 set your own car on fire, 0xFD0 start play, 0xFE0+k teleport to job k's marker, 0xFFE give guns, 0xFC0+n damage the nearest car, 0xB00+n street, 0xC00+n coast.
- **Crash test:** build the PC build with `-fsanitize=address,undefined -fno-sanitize=shift-base` (fixed-point code shifts negative values on purpose) and fuzz with random key scripts.
- **Mission test:** `tools/mission_test.c` plays every job's win condition in order. Build it from `src/` with `gcc -DHOST -DNEWMAP -O1 -w -I. -o ../build/mt ../tools/mission_test.c world.c render.c collide.c tables.c assets.c hud.c terrain.c sound.c logo.c portraits.c newmap.c interiors.c club_art.c minigame_art.c textures.c hudart.c minigames.c` (run it from `build/`). `tools/crash_test.c` is the high-speed car collision test.
- **ROM profiler and emulator:** `tools/gbaprof.c`. Build it with `gcc -O2 -o tools/gbaprof tools/gbaprof.c`.
  - Usage: `gbaprof rom seconds "frames:keys,..." [dump_flips] [prefix]`. It prints fps.
  - `PROF=file PROF_FROM=sec` writes per-PC cycles; aggregate them with `tools/profsym.py` and `tools/byline.py`.
  - `SRAM_FILE=path` keeps save memory between runs (used for the save, reboot, CONTINUE test).
  - `FIXDT=819` fixes the game clock and indexes keys by displayed frame, so different builds play the identical game; `HIST=a-b` prints VBlanks per frame and fps over displayed frames a..b.
  - **Benchmark:** `tools/bench.sh [rom]` (needs `build/bench.txt`, the standard drive script in displayed frames). v0.19: 14.4 fps, v0.20: 18.2 fps, v0.24: 19.0 fps, v0.30 (big map): 19.2 fps, v0.31: 18.9 fps. The drive can take a different path after about frame 300 if traffic changes, so compare builds with `HIST=60-300` when the scenery differs.

## Sound (v3.15, rebuilt; owner: "Real sounds, real music")
- **Everything is a recording. No synthesised tones or songs** (owner rejected them twice, and short loops: "wayyyy less repetitive"). Older notes that name `SfxNote`, `recipes[]`, `psg_soft`, `MIX_VOICE`, `snd_bed`, `snd_sine`, `snd_siren`, `sfx_wav` or `radio_preview` describe what came before.
- 15,768 Hz, 264 samples a refresh. FIFO A / DMA1 = engine and effects (`buf`, IWRAM), FIFO B / DMA2 = music (`mbuf[MUS_N]`, EWRAM). The DMAs restart every second refresh: 528 is a multiple of 16, 264 is not (it clicks). The PSG is silent.
- **Music:** `tools/make_music.py songs <folder> <work>` cuts each song into its own phrases (songform.py), masters (master.py) and packs it (mus_pack.c) into `art/sound/music`; `table` (build.sh, before the C files are compiled) joins them into `build/music.bin`. `art/sound/songs.json` lists song, artist and licence per station: to swap a song, change it there, run `songs`, and update `art/sound/CREDITS.md`. The downloaded songs themselves are not in the repo.
- `music_ahead` (called from `idle_work`) unpacks up to `MUS_N` - 1 refreshes ahead in waiting time; never `MUS_N`, or it writes what is playing.
- **Effects and engines:** `tools/make_fx.py` -> `art/sound/effects.bin`, `src/fx_data.h`. Engine loops are filtered at 2900 Hz and stored at 15.8 kHz; the mixer reads every second sample and draws a line between. `engine_plan` blends two loops by revs, without a division. `engine_kind[]` in game.c picks the set; `g_snd.engine_rpm` must stay rpm x note >> 4 (street_test checks it).
- C reference and assembly (mix.s) must agree sample for sample: build the ROM with `-DMUS_N=2` and compare with `tools/sound_render.c` (also `demo`: every effect and engine in one file).
- **Licences:** CC0, CC BY and CC BY-NC only. `art/sound/CREDITS.md` and the names in the end credits must stay.

## People
- `tools/sprites_people.py` (skeleton + gait curves). Per set: 9 stored view directions of 16 (the rest mirrored), 37 frames each since v0.42 (`PED_IDLE` 4 breathing idle frames, walk 16, run 16, aim; `ped_frame` picks the breathing frame from `frame_time` plus the ped index), 8 down frames, 24 ragdoll tumble frames (3 views x 8 pitch angles). Offsets `PED_DIR_FRAMES`, `PED_DOWN`, `PED_TUMBLE`, `PED_BLOCK` (far set) come from `assets.h`.
- v0.25 body (owner said the old one was stiff and lanky, with odd bits on the arms): no shoulder balls (deltoid ellipsoids plus a trapezius cone from the neck), fists instead of flat hand ovals, fuller limbs. Arms swing *opposite* the same-side leg (`sh` in `GAIT` is used directly), hips and shoulders twist (`tw`), and running elbows stay bent at about 1.15-1.35 rad.
- Weapon stances: `Human(mode='aim', weapon=...)` with 'pistol' (the normal aim frame) or 'smg', 'shotgun', 'rifle', 'rocket' (hands placed on the weapon by 2-bone IK, `GUNS`, `_gun_sdf`). These are player-only frames stored after the player block: `PED_PLAYER + PED_STANCE + dir * PED_NSTANCE + (weapon - 2)`.
- Older man (v0.42): `older=True` adds a belly, a slight stoop, a bald crown with grey sides and a moustache (`PED_BOHDAN`).
- Women (v0.40): outfits with `female=True` get the women's body (narrower shoulders, waist and hips, bust, slimmer limbs, longer hair), `skirt=True` a flared skirt with bare legs (drawn as skin), `bob=True` a chin-length bob. Sets: `PED_DEE`, `PED_MARTA` (story characters), `PED_WOMAN_A`, `PED_WOMAN_B` (pedestrians, in `civ_models`).
- Ragdolls: `update_ragdoll` in `game.c` (velocity, gravity, bounces, wall rebounds, slide, settle); `kill_ped` launches them.

## Car models
- Headlights: one design per vehicle class (`lk` map in `Car3.shade`). The owner is very sensitive to "droopy" lamps: keep top and bottom edges sweeping UP toward the outside (currently 7 cm over the lamp width) and stay on the flat part of the nose, because the game's raised 3/4 camera makes level lamps look like they sag. Check with a straight-on and a 3/4 render before showing anything.
- `tools/cars3.py` builds each car from side profiles (height fields). Profile distances are scaled by `1/sqrt(1+slope^2)` (`kfac`) so steep faces (tailgates, upright rear glass) render cleanly. The box truck's cargo box is a separate rounded box (`box_x`, `box_z`); the pickup cab's back wall is a plane.
- Preview a model quickly with `tools/frame_render.render_frame` before running the full sprite render.
- Sprites (cars and people) are already drawn at full horizontal resolution by `blit` (both bytes of each framebuffer word); only walls and ground are half width. Moving sprites to OBJ would not sharpen them. Since v0.41 every sprite is matched to the shared 148-colour palette with a light 2x2 ordered dither (`DITHER_AMP` in make_assets.py) for smoother shading.

## Story and missions
See `STORY.md`, and the v3.1 section below for the engine. The whole story is text in `story/*.txt`. Hunter cars use `AI_RIVAL` (the police chase code without a crew). Host debug key `0xE00 + n` jumps to job n, `0xFD1` puts you in your car. Cutscenes run in-engine: the giver actor stands in ped slot `PED_ACTOR`, the camera logic is in `game_build_scene`. The dialogue box is in `hud.c`. **Portraits are switched off (`SHOW_PORTRAITS 0`) at the owner's request:** five code-drawn styles (flat pixel, 3D-rendered, painted, anime, SNES) were all rejected. Don't try to generate faces in code again; if the owner supplies art, convert it. The plumbing still works: an 8bpp 64x64 OBJ at tiles 896.., colours in OBJ palette entries 96..255, OAM 127, uploaded when the speaker changes (`src/portraits.c`).

## Asset sources (researched after v1.3)
- **Reachable from the cloud container and free to use (CC0):**
  - **Poly Haven** (`api.polyhaven.com`, files on `dl.polyhaven.org`): 500+ photo-scanned models. Street dressing in the "hidden alley" set: fire hydrant, trash cans, concrete barriers, utility boxes, AC units, fire escapes, power poles, chain-link fence, roller shutters, manhole covers, trash bags, tyres; plus trees, barrels, crates and containers.
    - `tools/ph_props.py` loads a glTF and colours each triangle from its texture, then renders it with `carmesh.render_pr`.
  - **MakeHuman** (`raw.githubusercontent.com/makehumancommunity/makehuman`, all assets CC0 since 2020): a realistic base body (`base.obj`, keep only group `body`), body-shape targets (`macrodetails/<race>-<gender>-young`, `universal-<gender>-young-<muscle>-<weight>`), the default skeleton (`default.mhskel`; joint positions are the means of the listed vertices) and skin weights (`default_weights.mhw`).
    - `tools/mh_body.py` renders it, with the clothing regions taken from the dominant bone.
    - Posing by skinning is done: `tools/mh_pose.py` (street), `tools/mh_golf.py` (golf, arm IK), `tools/mh_street.py` (the game's ped sprites, v2.0).
    - The clothes repo (makehuman-assets) was not found on raw GitHub.
  - **Kenney Car Kit** and **Quaternius / rgsdev low-poly cars** (OpenGameArt zips): toy-like. **The owner rejected them: never add or use them.**
  - The owner likes the MakeHuman people and the Poly Haven props as the direction.
  - **ambientCG** (already used for building textures).
- `tools/fetch_cc0.py` downloads the MakeHuman files and the five test props into `build/dl`.
- **Blocked or unusable:**
  - Wikimedia Commons answers, but rate-limits the shared proxy IP ("too many requests").
  - Openverse is slow (429/504).
  - The proxy blocks download.blender.org (Blender Studio's CC0 human base meshes), quaternius.com, itch.io, loc.gov, si.edu and nasa.gov.
  - Sketchfab needs an API token.
  - Realistic free car models are nearly all real licensed designs: use them for proportions only, never copy them.

## New map concept (after v1.3, waiting for the owner)
- The owner rejected the grid-with-curves sketch and wants the layout "in line with how the Driv3r map is set up, just bigger in scope".
- Driv3r's GBA cities (VD-dev) are real-city geography (Miami, Nice): coastlines, causeways and bridges, curving coastal roads, mixed street patterns, hillside districts.
- `tools/map_concept.py` draws a NYC version, 3 x 3 km with about 5.9 km^2 of land (about 3x today):
  - The island:
    - the Heights: hill streets;
    - Downtown: long Manhattan-style blocks with a Broadway diagonal;
    - Harbor Park: a lake and a loop drive;
    - Old Town & Docks: organic lanes, Act One.
  - Around it:
    - Cliffside on the west mainland: winding cliff-top roads;
    - an east borough, split by a creek: Industrial (rail yard, airfield) and Brookside (its own grid, Prospect Park);
    - Seaside: beach, boardwalk, pier;
    - Gull Island Golf Links: 18 holes, clubhouse, ferry.
  - Roads: shoreline highways, an expressway, five river bridges and a long bridge to Gull Island.
- **Owner's rule: streets only end at other streets: never at a border, never at the water.** In the concept:
  - all land lies inside the frame with water all round;
  - each district is closed off by an edge street (`erode` ring), which includes the shore roads;
  - old-town lanes that dead-end inside a district are pruned, and lanes near the edge run on to the edge street;
  - the beach has a beachfront street, and Broadway ends on the shore road;
  - hill spokes run to the district edge;
  - parks and the airfield have streets round them;
  - the highways form loops (round Cliffside and round the east borough) or end on bridges.
- **Building it needs engine work:**
  - angled grids and curved roads (buildings that are not axis-aligned);
  - terrain storage for a much bigger area;
  - all per-block systems (traffic, peds, shops, missions) moved to the new road graph.

## New map build plan (owner approved the concept, after v1.3)
The engine is built around the street grid. Build the new map behind a `NEWMAP` build flag so the current game keeps working until the new one is complete.
1. **Map compiler** (`tools/gen_map.py`), from the concept geometry. Its output is vector data, not raster:
   - road graph: nodes at junctions, edges as polylines with width and lane count;
   - district polygons, parks, water;
   - building lots filled along each street's frontage, as quads turned to face that street (convex, 4 corners);
   - trees, lamps and props;
   - the height field and the radar map.
   It also writes the 1 m terrain cells (`terrain_m` / `terrain_r` codes: road, edge and centre lines, sidewalk, grass, sand, water), packed by tile dedupe, so the existing off-grid ground path (`gen_run`, the coast-ring code) draws the whole city.
   - **Ground format (decided after measuring):** 1 m terrain cells for 3x the land came to about 9 MB, so the ground is vector based. Each 64 m chunk has 32 x 32 cells of 2 m.
     - A cell byte is a background material (bit 7: lot 0x80, water 0x81, park 0x82, sand 0x83, grass 0x84, sidewalk 0x85), or the index of a road segment in the chunk's list, or 127 = junction asphalt.
     - The renderer works out the kerb, sidewalk, lane lines and the surface beyond the sidewalk (per-segment side materials) from the segment's exact centre line. Lateral and longitudinal positions change linearly along a screen row, so this is incremental.
     - About 1.7 MB for the whole map (1505 unique chunks, 6343 segments, up to 54 segments per chunk).
     - `gen_map.py` writes `build/newmap/dec_*.png`, decoded exactly as the game will draw them.
     - Map frame: 3072 m with its origin at the north-west corner. World units are positive, up to 49152, so static tables use u16, not s16.
     - Cars, peds and junction rules come later from the same road list.
2. **Renderer:**
   - ground: the `gen_run` path everywhere (measure the frame rate first; a per-district rotated-grid fast path can come later);
   - buildings: quads instead of axis-aligned boxes. A face is visible when the camera is on its outer side; light comes from the face normal; `L` = face length. `draw_wall` is already general;
   - buildings, trees and props live in ROM tables bucketed by 64 m cell (no EWRAM copy).
3. **Collision:** quads (`world_collide`, `car_vs_world`); water from the terrain, as now.
4. **Game systems moved to the road graph:**
   - traffic lanes and junctions, police routing, parked cars along the curbs;
   - peds on sidewalks, street crime;
   - shops (doors on a frontage), missions (coordinates remapped by district), the radar and pause map, save positions.
5. Measure speed (bench + sweep), run all the tests (missions, street, crash, fuzz), and test on hardware before release.

## New map engine (NEWMAP, the default since v1.4)
- `./build.sh` builds the new map; `NEWMAP=0 ./build.sh` builds the old grid map exactly as before (pixel-identical, same bench). The PC build and the test tools still need `-DNEWMAP` for the new map. `tools/gen_map.py build/newmap src/newmap_gen.h` (about 21 s; build.sh re-runs it when the script is newer than `build/newmap/newmap.bin`) writes one blob (`src/newmap.s` includes it; the PC build loads it in `nm_init`). Layout and accessors: `src/newmap.h`.
- Frame: 1/16 m units, origin at the north-west corner, 0..49152 (3072 m), 48 x 48 chunks of 64 m.
- Ground: per chunk 32 x 32 cells of 2 m (a background code 0x80-0x85, a road segment index, or 127 = junction), worked out from each segment's exact centre line (signed zone table `nm_zs`, lat >> 17).
  - `nm_ground` in `src/nmrun.s` draws them all (v3.6); the C `nm_ground` / `nm_run` in render.c are the reference and draw the PC build.
  - Ground columns per row are a bit mask, changed where a ground range starts or stops. So ground shows below the nearest wall, above a guard rail lower than the eye, and between two walls. The old map keeps its own `draw_ground`.
- Buildings: convex quads (`NmBld`, 56 bytes) bucketed by chunk; `draw_buildings` (NEWMAP) draws the faces the camera sees. Collision in collide.c (NEWMAP block; `car_vs_world` scans nearby quads once into `cand[8]`; `nm_is_water`). Trees, lamps and roof water towers (flags bit 0) come from ROM tables in `game_build_scene`.
- Guard rails (owner's request): `place_rails` in gen_map.py puts concrete rails wherever a road runs beside water (bridges, quays).
  - Position: at the outer edge of the sidewalk; on highways, at the edge of the asphalt.
  - Pieces are straight, at most 48 m long, 1 m high and 1.2 m deep toward the water, so fast cars can't pass through.
  - They are `NmBld` quads with flags bit 1 and `RAIL_STYLE` 3. A 1 m wall is all parapet tile. Flag bits 4-7 skip end faces where the next piece joins.
  - The renderer keeps the nearest rail per column apart from the nearest tall wall (`col_liz` / `col_ltop`, EWRAM), so sprites behind a rail show above it.
  - About 1160 pieces, 23.7 km. Cost about 1% where rails are in view. Buildings and the radar don't change (rails take no random draws and are added after `build_radar`). `NO_RAILS=1` leaves them out.
- Road network (traffic): `build_nav` in gen_map.py.
  - Nodes are road crossings and ends, merged greedily within 5 m. Edges are the road pieces between nodes, simplified to 0.3 m. Every ground segment links to its edge (`nm_segref`).
  - `fix_road_ends` runs ends that stop short on to the nearest road and cuts back short overshoots, so no street dead-ends (dead ends 0).
  - game.c `nav_*`: cars follow an edge in the right-hand lane (avenues and highways: inner or outer lane) and pick a new edge at each node (no U-turns or sharp turns; highways prefer highways). `spawn_traffic_near` picks a random segment 60-130 m away. One empty traffic slot respawns per frame.
- Hills: `build_heights` in gen_map.py (the Heights, Cliffside, Gull Island; 18% grade limit). The renderer and physics read the height map through `HM_DATA` / `HM_W` / `HM_ORG` (ground.h); hills.s and vfill.s get `-Wa,-defsym,NEWMAP=1` (clang spells it with one dash; vfill.s then leaves out the old grid ground code).
- Everything is ported. Police spawn through `spawn_traffic_near`; parked cars use kerb spots on random segments.
- **Peds:** they walk the nav edges on the sidewalk.
  - Ped fields `ne, nk, nd, sr`, cached target `wtx, wty, wok`.
  - `ped_nav_target` sets corners back from the crossing street (`PED_SIDE`).
  - `ped_nav_step` prefers going round the block.
  - `place_ped_near` spawns 10 m or more from nodes.
  - Street crime runs as on the old map.
- **Density (owner's rule: the same density as the old map, more is fine):** the new map has 3x the land, so it has `MAX_PEDS` 66 (52 street people, `PED_CIV_END`; the crew, mission and actor slots follow it) and `MAX_PICKUPS` 900 (indices `pkix_t` u16). Traffic stays at 20, because the cars follow you and already match. The host `game_debug` prints a `DENS` line (people within 60 m, traffic within 80 m and in view, pickups within 150 m). The scratchpad `dens.sh` averages it over 6 drives. Old map: 18.5 / 7.8 / 12.2. New map: 21.6 / 7.6 / 12.4. Cost about 1% (bench 20.31 -> 20.11).
- **Pickups and cats:**
  - Pickups sit mid-edge on the sidewalk on about five streets in seven (guns about 80%), indexed per 64 m chunk (`PKG`).
  - Cats walk sidewalk stretches kept 9 m clear of the ends (`StreetCat` `ax, ay, len, ux, uy`).
- **Shops:** `place_shops` (gen_map.py) puts the 36 doors in the middle of front-row building faces.
  - Placement uses `SHOP_TAB`, in the same order as before (pool hall 0, bowling 1, clubs 32-35).
  - Doors are spread out and kept clear of trees and lamps.
  - Blob section `shops` (`NmShop`: door, step out `ex, ey`, type).
  - The game copies them in `setup_shops`. A bought car goes in the kerb lane out front.
  - `wpos16` (game.h) is u16 on the new map for shop and HUD marker coordinates.
- **Missions:** `mpos(old_x, old_y, kind)` (game.c, above `setup_missions`) moves an old-map spot to the new map.
  - The old district box is stretched over the new district's outline box (`NM_DBOX`, inset 1/16).
  - Mapping: Docks to Old Town, the Heights, Downtown, Industrial, Gull Island.
  - The spot is snapped to the first clear spot on the 6 nearest street pieces of that district (blob `dist_chunk`: district per chunk).
  - Kinds: `MP_WALK` (sidewalk), `MP_KERB` (parked, facing traffic, `mp_head`), `MP_LANE` (kerb lane).
  - Story steps translate once per step (`step_x/y/h`); markers go through `story_marker`.
  - `park_at` and `kerb_row` place job cars; `car_on_road` uses the nav.
  - On the old map `mpos` returns the point unchanged.
  - The scratchpad `spots.c` audits every spot (all on sidewalk or lane).
- **Saves:** `SaveData.ver` = `SAVE_MAP` (1 old, 2 new). A save from the other map keeps its progress and starts at the new-game spot.
- **Tests:** `mission_test`, `street_test`, the ASan fuzz and the debug keys all build with `-DNEWMAP` (call `nm_init()` and define `tex_pixels`).
- Test keys (PC build and `EXTRA_CF="-DDEBUG_NMTP=0x3421A"`): `(dir+1) << 16 | x << 8 | y` with x, y in 16 m steps puts the car in the nearest road's right lane. Examples: 0x3421A is the top of the Heights looking down to the harbour; 0x1519D is the Gull Island bridge; 0x15A7D is the Old Town east bridge; 0x16E46 is the creek street. The PC build calls `game_build_scene` every frame, as the GBA does (camera smoothing). The PC build's `game_debug` line `traffic N on-road .. in-building ..` checks that traffic stays on the roads.
- Speed (bench.sh):
  - 21.9 fps with traffic and no rails (old map 22.0).
  - With rails the late part of the drive differs: the car now stops at a rail instead of driving into the sea. Compare with `HIST=60-300`.
  - With peds, crime, shops and missions: 19.95. After the speed pass: 20.31.
    - Water towers moved to their own table (`towers`, `tower_start`).
    - The camera boom calls `world_first_blocked` once instead of `world_point_blocked` per point.
    - `ped_move` uses constant divisors.
  - IWRAM `__bss_end` 0x75F8.
  - Biggest costs: render_frame ~22% (sky ~6.6%, walls, ground setup), ground (`nm_run_a` + helpers) ~27%, walls (`tex_column`, `texcol*`) ~10%, game_update ~12% (update_peds ~3.3%), game_build_scene ~4.4%, radar 3.6%.
  - Tried and dropped: a row-by-row sky fill (STM-style runs plus a cloud pass). It was slower (cloud pixels dominate) and used about 800 bytes more IWRAM.
  - Division calls: draw_wall makes about 60 a frame (dx16 per wall), worth about 1%.

## Junctions (v1.7, owner: "roads need to only connect to other roads")
- gen_map.py: each district is ringed by an edge street (`EDGE_RINGS`, densified every 8 m); stretches within `HW_NEAR` 60 m of the old `HIGHWAYS` splines and on the shore become highway (runs under 160 m flip). Shared district borders (`SHARED_LINES`) get one street, clipped with `CLIP_RING`. Broadway and the Brookside diagonal were removed; Old Town lane diagonals are off (`DIAG` 0).
- `clean_roads()` (run once as `CLEAN`, before the nav build) on the planarized graph (`planarize`): merges pieces shorter than `JUNC_SEP` 22 m (the junction stays on the higher-class road, `CLS_RANK`), removes short loops and duplicates, removes roads running side by side (`side_by_side`), keeps at most 4 arms and no pair under `JUNC_ANG` 38 degrees (drops the lowest-rank arm that leaves no dead end and keeps the network connected), prunes dead ends, and re-joins same-class chains. Old file kept in git history (v1.6).
- Checked: no 5+ way junctions, no piece under 20 m, one shallow junction left (Gull Island), connected, 0 dead ends, 36 shops, missions 40/40. The bench drive now goes a different way (between tall buildings instead of along the sea): 16.5 fps vs 19.6 in v1.6, and 18.1 vs 19.1 over frames 60-200, where the views are most alike. That is scenery, not a slower engine, but it needs a fresh look under task "speed on hardware".

## Handedness, traffic side and the maps (after v1.4)
- The 3D view and the radar put the right of heading (c, s) at (s, -c) (`to_cam` in render.c). So with +x to the right of a map, **+y is north (up)**. Lane and kerb code must use (s, -c) for "right": `nav_target`, `nav_place_seg`, `park_spot`, `mpos` (MP_KERB/MP_LANE), `kerb_row`, the shop car and the debug teleport do. Until this fix, new-map traffic drove on the left. The host `game_debug` prints `SIDE right N left N`.
- Pause map (`map_draw`, hud.c): drawn +y up, like the 3D view. Opens zoomed in on you (4 zoom steps: L out, R in), the D-pad pans, SELECT re-centres. The view is `g_hud.map_cx/cy/upp`, set in game.c `meta_update`. It samples the radar map every frame (no EWRAM copy). Arrow for your heading, N marker, shop storefront icons in the radar's colours.
- Radar: N/E/S/W letters on the rim (`radar_compass`); shop colours per type `shop_col = {14, 7, 6, 5, 8, 9, 15}`. Radar palette entries 5 (car lot lilac) and 15 (club magenta) were spare whites; `map_marker_rgb` uses the same colours.

## Traffic and people (after v1.4)
- `ped_ahead` (game.c): traffic brakes for people in its lane or about to step into it (walkers are predicted 1 s ahead), within 5 m + 0.44 s of travel. After the deadlock wait it creeps at 1.5 m/s. Skipped for fleeing cars (gunfire or explosions), the mission car and a carjacker. Traffic kills a person only on closing speed > 4 m/s (not a brush along its side). Host counter `NPCKILLS`; `KILLDBG=1` logs each kill. Over 8 test drives: 55 kills before, 0 after; still 3-4 while the player is shooting.
- Sound: the body hit is a short low thud (`mix_hit`), with volume by distance (`hit_sound`, silent past 45 m); it used to play a zap for every person knocked down anywhere. Police gunfire fades with distance and is silent past 80 m; far explosions are quieter.
- `tools/mission_test.c` `go()` moves ordinary traffic off a teleport spot first (a teleport on top of a stopped car shoved the player's car into the person waiting there).

## Night lights, handbrake, criminals (v1.5)
- **Light pools** (`game_lights`, game.c, ROM): `game_build_scene` collects ground lights in `glow[]` (`add_glow`: street lamps via `lamp_glow` under the lamp head, burning cars, explosions; only after dark, `glow_night` 0..200). After `render_frame` (it needs `col_wiz` through `render_ground_hidden`), the nearest 10 in view become ellipses on the ground drawn with **WIN1** (the high half of `beam_tab`, fed by the beam's HBlank DMA 0) and the beam's per-row BLDY raised to each light's level (brightest across its middle, ragged rim on alternate rows). One span per row: pools that nearly touch merge, otherwise the nearer wins. gba_main turns the beam path on when only lights are lit (on foot too). The host build applies both windows in `dump`; `NOLIGHTS=1` leaves them out.
- **Off since v2.2 (`GROUND_LIGHTS` 0 in engine.h, owner: "the layers aren't right"):** the beam and the light pools brighten a screen area through the windows, so every car and person standing in them was lit with hard edges. The hardware can't exclude sprites and the palette has no spare brighter shades, so they were switched off; the lamp heads, car head/tail/brake dots, lit windows and night palette stay. Night bench 15.31 -> 17.44 fps. `-DGROUND_LIGHTS=1` brings them back.
- **Tried and dropped:** OBJ-window affine quarter discs. Real hardware (mGBA) cut them off with hard vertical edges: affine double-size OBJs cost 266 cycles per scanline each and the 1210-cycle line budget runs out with two pools on the same rows.
- Lamp heads: `SPR_LIGHT + 2` (`lamp_dot` kind 2: bigger, yellow rim, white core). Lamp head position is `sprites_sdf.Lamp` (arm 1.85 m along the lamp's heading, 6.72 m up).
- Headlight beam: top level `(200 - dl) * 9 / 200 + 2`, far end 2, fan +-25 degrees, reach 52 m.
- NPC lamp dots: placed `M(0.2)` behind the bumper tip; the far-side lamp is skipped when `|cos(rel)| < 12500/16384` (it floated beside long hoods and tall bodies). Host `LAMPCAR=model,dist_m,angle_deg,lat_m` parks a traffic car in front of you for lamp checks.
- **Handbrake:** `drive()` `rbrake` = A and R held: no throttle, 6 m/s^2 of braking, grip 2 (slides). The car exit on R is skipped while A is held in a car.
- **Criminal outline:** frame flag `SPR_OUTLINE` (0x4000; `_Static_assert` keeps `SPR_NFRAMES` below it). `blit_outline` (render.c, ROM Thumb) saves the frame buffer under the sprite's box to `ol_buf` (EWRAM), blits, turns the saved copy into a drawn-pixel mask and rings it in HUD red 252. Set every other 8 frames on the crime's ped (`crim_ped` with `p->crim`) and the carjacked car (`crim_car`). Street crime waits 70-140 s by day and 50-100 s at night (`street_end`; first one after 60 s).
- Water tower (`props.WaterTower`): legs 0.15 m with X braces and a deck, tank lowered to 1.75-4.75 m, so it reads as standing when small.
- Bench (v1.5): day 19.78 fps (unchanged), night 17.86 (17.91 before the lights). IWRAM `__bss_end` 0x76A8.

## Fleet cars (v1.6)
- Source: the owner's 39-vehicle fleet (made with Codex from CC BY 4.0 Sketchfab/Objaverse models, brand marks removed): render atlases, 64 headings x 4 elevations (16/11/7/4 degrees), 28 px/m, 256x160 cells with the ground pivot at (128, 113). The atlases and GLB models are not in the repo.
- `tools/fleet.py prep art/fleet <atlas dirs...>` (run with `python3 -I`: the atlases are downloaded data) keeps only the frames the game stores, resampled to each elevation's scale (LANCZOS on premultiplied alpha, pivot on an exact pixel), 255 colours per vehicle, one indexed PNG sheet per vehicle plus `art/fleet/fleet.json` (7 MB in all). Heading map: our stored index i of na angles -> atlas heading `(32 - i*64/na) % 64` (our yaw 0 shows the rear; atlas 0 is the front).
- `SLOTS` in fleet.py maps the game's 39 car slot names (kept for the code and the story) to fleet ids, chosen by role and colour (story "white van" = compact minivan, "red courier car" = red mid-engine coupe, "black car" = classic full-size, trucks = tactical van, `CAR_LIMO` = retro patrol coupe, used only as a police variant by `cop_model()`).
- make_assets.py uses the fleet when `NEXT_ASSETS` is set and `art/fleet/fleet.json` exists (`FLEET=0` brings back the mesh cars). `fleet.frames()` adds the colour grade (`grade`: saturation 1.45, contrast 1.15 around 0.42, +3% warm; owner said the cars looked bland; `FLEET_GRADE=0` turns it off) and a ground shadow from the listed size (no sun direction). `car_dims` and `car_lamps` come from the manifest sizes (`fleet.dims`, `fleet.lamps`: width x 0.92 for the mirrors, lamp height 0.33 H + 0.15 m, at most 1 m). append_fx.py burns the family sedan's frames for `CAR_WRECK`.
- game.c: `handling[]` rewritten per vehicle; traffic (`tm`, `fresh`) is everyday vehicles, `park_models` adds the exotics and muscle cars (no police, ambulances or tactical van).
- Brake lights: `brk_t[]` (game_update, after the car loop) is set while a car slows harder than 2.5 m/s^2 and kept 6 frames, and held while AI traffic waits below 0.5 m/s. `game_build_scene` then pushes the rear dots as `SPR_LIGHT + 3` (bigger red, at least 2 px) at any time of day.
- v1.7 shading (`fleet.frames`, unless `FLEET_GRADE=0`): `even()` paints the clay-grey renders (`PAINT` by slot: colour, max saturation repainted, gamma, light range) and lifts flat cars' brightness spread to `LSD_T` 0.25 (at most x1.4); `tame()` tints near-white glare toward a coloured car's paint and rolls brightness off above `KNEE` (1.0 -> 0.82; building textures top out at 0.74); then `grade()` (contrast now 1.06). The source atlases have no material ids, so glass cannot be told apart from paint there; the GLB models (owner's uploads, `build/fleetsrc` when extracted) can be re-rendered with the game's own lighting for that.
- Traffic models: `traffic_model()` (64-entry table: all 36 civilian vehicles plus extra everyday weight) at every traffic respawn; `park_models[64]` (35, no ambulance). Tall-vehicle camera in `game_build_scene`: roof over 1.5 m raises the camera by 1.25x and pulls it back 1.5x the excess; length over 4.8 m pulls it back by half the excess.
- Bench (v1.6): day 19.61 fps (v1.5 19.74 on the same build before brake lights). IWRAM `__bss_end` 0x76B4. ROM 27.2 MB.

## Car part maps (v1.8)
- `tools/fleet_mask.py art/fleet build/fleetsrc [ids]` (run with `python3 -I` and `CAR_HDRI` set): rasterises each vehicle's GLB model (`build/fleetsrc/models/NN-*`, the owner's uploads, not in the repo; loader `tools/gltf_load.py`, classifier `tools/fleet_mesh.py`) from exactly the views of its stored frames and writes `<sheet>-parts.png` (material id + 1: 1 paint, 2 glass, 3 tyre, 4 alloy, 5/9 lamps, 6 trim, 8 chrome, 10 small parts), `<sheet>-alb.png` (model albedo, unused by default) and `<sheet>-refl.png` (clear-coat reflection: panorama/2 in rgb, Fresnel in alpha). It prints the IoU with the atlas silhouette (all 0.93+).
- `fleet_mesh.classify`: per-material rules, then per triangle: see-through texels are glass; `TEXGLASS` (patch-mean dark grey for one-texture bodies: 24, 33); `CABIN` glass caps over open or missing windows (3, 15, 23); `OVERRIDE` per material (38 rack, 26 windscreen, 25 body kit = paint); wheels found geometrically (`find_wheels`: contact patches, round tyre components, same radius per axle), `core` = surely inside a wheel; tyre = dark (or grey printed sidewall at rel > 0.8). `snap` after `decimate` closes the holes; glass moved 4 mm outward per corner.
- `fleet.restyle` (in `frames`): paint keeps the Codex pixels (`FLEET_MODEL_PAINT=1` brings back model colours, which disagreed on most cars). Tone pass: brightness relative to the paint median (`sr`) is stretched so its spread reaches `TONE_SD` 0.42 (at most x`TONE_KMAX` 2.6), highlights rolled off by `TONE_H` 0.40; grey glare on coloured paint is tinted toward the body colour. `KEEP_PAINT` {4, 36, 37} (the owner's favourites: SWAT van, taxi, Jeep) skip it. Optional repaint `RECOLOR[id]` from `PALETTE` (x `PAL_SAT` 0.70, brightness `RECOL_L` 0.34; the AE86 tuner 32 stays white). Keep repaints to a few shared hues: the game's 120-colour sprite palette gives a hue only one car uses too few entries (dither, banding). No clear coat (it made white roofs and harsh highlights; the owner rejected it); glass = `GLASS` tint + softened reflections; highlight shoulder `KNEE, ROLL` 0.55, 0.22. `keep_attached` drops specks more than 2 px from the body.
- v2.2 pass (owner: compare every car with its real counterpart; the VW bus needs its white top): `KEEP_PAINT` also holds 5 (ambulance livery) and 7 (VW bus: the glare tint turned its white roof blue); repaint brightness per hue `RECOL_LH` (yellow 0.62, orange 0.46: at `RECOL_L` 0.34 they came out mustard and brown); Countach red, Civic Type R blue, Hellcat red. The scratchpad `carcmp.py` shows source | restyled | in game for chosen ids.
- Sprite palette (v2.2, `PAL_LAB` in make_assets.py, `PAL_LAB=0` for the old one): k-means in CIELAB instead of RGB, with the car samples balanced per vehicle (equal share each), and each colour set to the RGB mean of its cluster. Mean car colour error (Delta E) 4.04 -> 2.98, worst car 10.0 -> 4.8 (the Camaro); people and props unchanged (about 0.9). build.sh then regenerates the 2D art (interiors, club, logo, minigame art, portraits) for the new palette.
- Previews: `python3 tools/sheet.py out.png 8` (in-game palette). The owner rejected: model albedo paint (flat, patchy), strong blue sky reflections, neon colours, harsh highlights.

## Golf (v1.9, Gull Island Golf Links)
- Course: `tools/make_golf.py` lays out 9 holes (par 33) in its own frame, mapped onto the golf park with `MAP_SCALE` 0.6, `PARK_C`, `PARK_ROT`. `python3 tools/make_golf.py build/golf src/golf_course.h` (about 30 s; build.sh re-runs it when the script changes) writes the 0.5 m surface raster in 8x8 nibble tiles (`gc_tiles`/`gc_map`; 0 out of bounds = outside the park's ring road, 1 rough, 2 fairway, 3 green, 4 tee, 5 sand, 6 water), `gc_holes` (1/8 m: tee, aim point kept 18 m clear of out of bounds, green, pin, green slope `sx, sy` mm/m and `crown`) and `gc_trees`.
- Map: gen_map.py `paint_golf` paints the course over the park cells (new ground code 0x86 green; fairway stripes are code 0x84 drawn striped by nmrun.s/`nm_bg`), puts the course's trees in, and `place_clubhouse` builds the clubhouse (fixed look) by the ring road with a sidewalk path; its door is shop 36 (`SHOP_GOLF` = 7, "GULL ISLAND GOLF": practice free, $200 and $1000 rounds against Buck; a tie returns the stake). Host key `0xF34`, test build `EXTRA_CF="-DDEBUG_SHOP=36"`.
- Game: `src/golf.c`, `#include`d by minigames.c (`MINI_GOLF`; `mini_update` returns 3 for a tie; `mini_end` on leaving). Overhead view to aim (rendered once per shot into `govh`, EWRAM), the 3D shot view behind the golfer (floor-cast ground plus tree sprites drawn once per shot into render.c's `ol_buf`, then only golfer, ball and meter per frame: 60 fps in gbaprof), the overhead again for the flight and roll, putting on sloped greens (the putt meter's full scale is about twice the distance to the cup), the putter also from the fringe (DOWN past the wedge), scorecard.
- Physics: ball in 1/256 m at 64 steps/s; drag, gravity, wind, hook/slice from the swing meter's accuracy (`side = err * curve / 12`). Club launch speeds `v0` are fitted so full-power carry equals the listed metres (`tools/golf_test.c f`).
- Palette: golf borrows palette entries 8.. (`mini_pal`, `mini_pal_n`; the sprite palette has hardly any greens). gba_main copies them in while `mini_pal_n` is set and calls `palette_tod` afterwards; host_main does the same.
- Art (make_interiors.py): `golf_room` (clubhouse counter), `Golfer` (the swing pose on the sprites_people skeleton: 6 frames from behind, `golfer_img`, `golfer_head` = the ball's spot), tree sprites `gtree_img` (9 sizes).
- The golfer is drawn on the MakeHuman body (`GolferMH`, `MH_GOLF_BODY`) when `build/dl/mh` exists (`tools/fetch_cc0.py`), else on the older `GolferMesh`; `MH_GOLFER=0` forces the old one. The committed `src/interiors.c` has the MakeHuman golfer, so re-run make_interiors only with the files fetched.
- **MakeHuman posing for golf** (`tools/mh_golf.py`; the general street version with finger curl, skirts and hairstyles is `tools/mh_pose.py`, shown by `tools/mh_lineup.py`): `Rig` loads the body (targets), its skeleton joints (means of vertex groups) and skin weights; `pose_like(rig, human)` turns spine, neck, legs and feet to the directions of a `sprites_people` Human's joints, re-solves the arms by 2-bone IK with the MakeHuman arm lengths (hand targets scaled about the shoulders; `M` maps Human-frame props such as the club the same way), closes the hands (`FIST`: finger bones shrunk toward the knuckles) and skins with clothes pushed off the skin along the normals (`CLOTH`: jacket 2.2 cm, sleeves 1.6, trousers 1.4, shoes 1.0). Its `MHPosed` is an `MHBody` (mh_body.py, which now takes its points from `points()` and finds face and hair on the standing body). What golf adds over mh_pose.py is the arm IK, so hands land on a prop.
- Memory: all golf, bowling and pool state is `EWRAM_BSS` (IWRAM `__bss_end` 0x76F8; golf's deepest stack 0x7904).
- `tools/golf_test.c` (build line at its top): carry table, putt trace (`p hole dist dir power`), aim-point check (`a`), then 10 bot rounds at 4 skill levels and 10 random-key rounds that must all finish. Bot averages: perfect about 35, good 38, average 42, sloppy 50.

## MakeHuman street people (v2.0)
- `tools/mh_street.py` `StreetMH(outfit, phase, mode, **kw)` is `mh_pose.MHPosed` with the body per outfit from `CAST` (targets, sleeves, hairstyle incl. `bald`, height), plus: guns taken from `humanmesh.MeshHuman`'s gun triangles and moved by (MakeHuman hand - game hand) on the gun's side, the lying-down and tumble turns (same maps as MeshHuman; a mirror turn negates the normals), the cop's cap brim (anchored at the front of the hair cap, which `shade` colours as the cap), the bald crown.
- make_assets.py uses it for every ped set and the player stances when `build/dl/mh/base.obj` exists (`tools/fetch_cc0.py`); `MH_PEOPLE=0` keeps the lofted `MeshHuman`. Without the MakeHuman files a fresh clone falls back to the lofted people, so keep the committed `src/assets.c/.h` (their frame tables match the MakeHuman frames) in step with `build/assets.bin` only from a machine that has them.
- `frame_render.job_key` hashes `mh_pose.py`, `mh_body.py` and `humanmesh.py` for `mh_*` models (car keys unchanged). The people render is about 9,200 frames, about 40 min on 4 cores.
- Skirts follow each leg (the skinned leg region), so they read a little like culottes up close.

## Title minigames and speed (v2.1)
- Title menu (game.c, `GS_TITLE`): NEW GAME, CONTINUE (with a save), MINIGAMES. `title_sub` shows the list (BOWLING, POOL, GOLF, BACK; B goes back); `g_hud.title` is 1 or 2 and `g_hud.title_id[]` picks each label image (`make_logo.py`: `img_mini`, `img_bowl`, `img_pool`, `img_golf`, `img_back` and `_s` selected versions, `img_mtitle`). A game from the list is a friendly game (`mini_bet` 0, `title_mini` 1); when it ends or is quit, `title_back()` returns to the list (no shop, no stats). With three main items the PRESS A hint is left out (rows 17 px apart).
- Speed (bench 16.04 -> 16.35 fps, 3D view pixel-identical with `cmpdump.sh`): `bld_list` (render.c, NEWMAP) skips whole 64 m chunks out of view before testing their buildings (`bld_reach`: farthest building corner from its chunk's centre, worked out in `render_init`); `update_peds` reads the near cars' positions from `ncx/ncy` with a one-compare box test; `ped_move`'s phase uses exact reciprocals (Thumb-1 has no long multiply, so even a constant divisor calls `__aeabi_idiv`; checked for 0..32767).
- Tried and dropped: a radix sort for the building list (slower than the insertion sort in ROM, too big for IWRAM), the building list in ROM Thumb (-0.8 fps, frees 1.3 KB of IWRAM), `ROMOPT=-Os` (15.80) and `-O3` (16.10).
- Profile now (bench drive): ground `nm_run_a` 12%, wall texels `texcol1` 7.5%, `draw_wall` 6%, `tex_column` 5.6%, sprites (`blit`, `sprcol2`) 7%, division 2.7% (about 150 a frame from `draw_wall`'s per-4-column u and texel-step divisions, 50 from `blit`), radar 2.8%, people 2.5%, sound 3.5%. No single hotspot is left: 30 fps needs a structural change, not more trimming.
- IWRAM `__bss_end` 0x779C, deepest stack on the bench drive 0x79A0 (golf 0x7904).

## Road markings and cameras (v2.3)
- Owner: the old street detail (worn-lane bands with 1/8 m edge lines, double yellow line, sidewalk joints, thin kerb line) looked low-res and cluttered: thin bands alias into dots at the half-width ground columns. `nm_zone_build` (nmzones.h) now makes plain asphalt, a solid yellow centre line, dashed lane dividers and a gutter, every band at least 2 bins (1/4 m); mid rows (level 1, 28-40 m) get double-width lines; near rows use their own table (`nearz` -> `road_detail`); far rows have no lines. Don't add bands narrower than about one ground column at the distance they show.
- Cameras (game.c `game_build_scene`): driving Close/Medium/Far 7.5/8.375/9.5 m back, 2.25/2.5/2.81 m up; on foot 5/5.625/6.25 m (height 2/5 of the distance). The owner asked for Medium and Far closer.

## Polish (v2.8)
- HUD OBJ glyphs (`hud_glyph_tile`): letter at columns 1-5, a 1 px dark outline (colour 2) on the sides, below and at the corners, plus one more row of shadow below; the tile has no row above the glyph. Columns stay within 0..6 so neighbours 6 px apart never shadow each other's letters.
- Signs at 10 texels/m: `signs.put` draws words of size <= 7 (not script) in the 3x5 pixel font `SMALL_TYPE` (`put_px`, now with K M W Y digits etc.) when they fit `maxw + 4`; the 2x close bank (`S2`) still uses TrueType. Rosa's DINER lost its red glow (it smeared).

## Polish (v2.9, owner: "look like a retail game")
- Fades (gba_main.c, right after `while (flip_req)`): a scene key (title 1, shop 2, minigame 3, garage 4, letterboxed cutscene 5, else 0; menus/map/stats keep the last key) plus `g_hud.scene` (bumped by `respawn_player`). On a change the shown frame darkens over 8 VBlanks (BLDCNT 0x00F4, BLDY 2..16), then the new one brightens by 3 per frame. Skipped while the headlight windows are on (`GROUND_LIGHTS`). gbaprof dumps apply the darken effect. busy.sh counts the 8-VBlank pause as busy time (frames 60-520 read about 5k higher; 313-520 unchanged).
- Banners: `g_hud.big_img` (1 WASTED, 2 BUSTED, 3 MISSION PASSED, 4 MISSION FAILED; `big()` resets it) picks `img_wasted/busted/passed/failed` (make_logo.py) drawn at y 56, with `g_hud.big` under 3 and 4. `respawn_player` keeps the mission-fail banner.
- Dialogue: name with a yellow bar and top line (no grey fill: the glyph outlines make a dark block on it), bobbing arrow. Shop counter: solid black panel, yellow accents, highlighted row. Radio name: right edge kept left of the weapon icon (on foot) or the clock.
- Half-size sign lettering (`signs.small_sign`, mip 1) is a soft ink bar (`SMALL_SIGN_TEXT=1` brings the 3x5 letters back): 2-pixel wall columns skip every other texel and broke the letters. Oblique walls still alias signs at mip 0 and the close bank: the renderer picks the mip from the vertical step only; adding the horizontal step would blur every street-side wall (owner wants sharp walls).
- Markers: `FX_BEAM` (append_fx.py, 0 yellow, 1 green; checkerboard body, solid rims, ground ring) replaces `FX_MARKER` in game.c. It is appended after the palette is fixed, so no other sprite changes.
- ROM: portraits' hardware data (`face_pal`, `face_tiles`) is built only with `-DPORTRAIT_HW` (26 KB); the unused title words `img_sub`/`img_city` are gone. The ROM cap is 30,000,000 bytes.

## Polish (v2.10)
- `hud_basics()` (game.c, above `meta_update`) fills clock, hp, money, wanted, weapon, timer, pressure and car_hp; called from play and at the start of `meta_update`, so a hand-over frame (dialogue -> play) never draws zeros. The first fade-in frame builds all four radar quarters (gba_main.c).
- HUD: "NOS" (OBJ text at x 68, y 150) left of the nitro bar while driving.
- `tools/test_gameplay.sh` passes (street_test accepts shaded junction words `0xff00 + 9 + MAT_TRIM * 8` and the v2.3 on-foot distances).

## Fire (v2.11, owner: "the flame is dim")
- append_fx.py `RAMP`/`flame()`: FX_FIRE and FX_EXPL take exact palette colours (156,41,41 -> 206,33,41 -> 247,41,33 -> 255,107,58 -> 255,214,58 -> 247,247,247) with an ordered dither between steps. A plain nearest match had turned the white-hot base into skin-tone peach. Fire frames are 24x36 at 0.05 m/px (1.2 x 1.8 m); explosion pixels are fire or smoke, never a blend. game.c adds a second flame half a body length toward the front. The scratchpad `mk/fxprev.py` previews the effect frames with the palette without running the pipeline.

## Radar blend and the field of view (v2.12)
- The radar OBJ (OAM 20) is semi-transparent (attr0 bit 10). BLDCNT base 0x0400 (2nd target BG2) and BLDALPHA 13 | 4 << 8 are set at boot; the fade restores `BLD_BASE` (gba_main.c), as does the old headlight path. 12/6 was too see-through (the radar's roads mixed with bright shopfronts). gbaprof dumps emulate semi-transparent 4bpp OBJs.
- Tried: a narrower field of view (FX 100 / FY 200: 62 instead of 70 degrees; everything about 15% bigger, -2% busy cycles). The C path (PC build) worked after regenerating `gen_tables.py` tables and changing the chunk-cull norm (render.c 107 -> 118), `vfill.s` (`mov r8, #86`, `cmp r12, #0x4400` = WALL_FOG_COUNT << 8). On the GBA the walls zoomed but the ground and sprites did not: more assembly (nmrun.s/hills.s or tables they read) still has FY = 172 baked in. Reverted; finding those is the next step if the owner wants it.

## Frame pacing (v2.14, owner: "super choppy even though we hit 30fps")
- The VBlank IRQ (divmod.s) calls `vbl_decide` (gba_main.c): `vbl_n` counts VBlanks; a queued frame flips only when `vbl_n - flip_vbl >= flip_min` (`flip_now` tells the IRQ which page the beam settings are for). The late flip in main checks the same.
- Before each `game_update`, main predicts when the frame will be ready (`now_lines()` = vbl_n * 228 + lines since VBlank; `g_ln` = loop top to the flip wait, `r_ln` = wait end to `flip_req`, last two frames, max for r, mean for g, +1.5% + 2 lines) and picks `pace_n` VBlanks (2..4 in 3D, 1..4 on 2D screens). `dt = pace_n * 273` and `flip_min = pace_n`, so motion matches screen time exactly. The fade's 8 VBlank wait is not counted.
- `fixed_clock`: two back-to-back TM2 reads differ only under gbaprof `FIXDT` (it advances the timer per read); then the old fixed dt is used so benchmark runs stay identical. On a GBA they differ by at most 1.
- Before: VBlanks per frame 1:145 2:239 3:75 with the step lagging a frame. After: 2:362 3:97, 3 of 460 frames late (`FLIPMIN=<flip_min addr>` in gbaprof counts them). On foot 2:253 3:47, none late.
- gbaprof: `BUSYLIST=n` lists frames busy >= n/10 VBlanks (with `WAITPC`), `COUNTPC=addr` counts hits per frame, `PROF_MAX_VBLANKS`. Busy over 2 VBlanks on the downtown drive (frames 313-520 mean 611k cycles) is steady work, not spikes: more speed there means fewer 20 fps frames.

## Downtown speed (v2.15)
- Measured on the downtown part of the drive (frames 313-520, FIXDT 819): work per frame averages 2.16 VBlanks (2.13 at a realistic 546 dt); every frame at 30 fps needs under 2.0. Inclusive per frame: render_frame 426k (buildings 202k, sprites 68k, ground and sky ~156k), game_update 99k (85k at dt 546: fewer car substeps), game_build_scene 33k, render_prep 25k, radar_build 17k, sound 18k (the drive has gunfire).
- Wall texels: 9.6k wall rows a frame; the row loops are near their minimum (a ROM texel load on most rows). Setup is spread thin. Ground near rows: the zone table lookup is an EWRAM ldrb (5-6 cycles); IWRAM, VRAM and EWRAM are all full (golf's `govh` 38 KB could be shared with city-only tables if ever needed).
- Done: traffic out of view (`out_of_view`, game.c, from the last camera: behind by 6 m or 10 m beyond the side edges) and over 25 m runs at half rate like traffic over 80 m (-2.3k). Hazy flat walls from fog level 16 (77 m) instead of 24 (-8k, -1.4%). Result: VBlanks per frame 2:168 3:39 downtown (v2.14 2:159 3:48).
- Measured but not done (the owner asked for these looks): no near-street edge smoothing (`road_detail` bit 7 off) -10k (-1.7%); the close wall bank is about -1%. Walkers out of view at quarter rate saved nothing measurable.
- gbaprof: `WORKADDR=<pace_work addr>` histograms the game's own per-frame work, `INCL=a,b,..` with `INCLF=f0-f1` gives inclusive cycles per function, `COUNTPC` also lists callers (`caller` lines), `PROFN=1` records instruction counts instead of cycles. Scratchpad `pace.sh rom elf` runs the standard report.

## Steady rhythm and radar eighths (v2.16, owner: "consistent timing is as important as 30 fps")
- gba_main.c pacing: `slow_hist` remembers which of the last `PACE_WIN` (20) frames were planned at 3 VBlanks. At `PACE_LOCK` (4) or more, `lock3` alternates slots 2, 3, 2, 3 (`alt`; a frame that needs more takes it and counts as the long slot) until `PACE_CALM` (30) frames in a row were planned at 2 with `PACE_ROOM` (12) scanlines to spare. All four are `-D` overridable. Off on 2D screens.
- gbaprof with `FLIPMIN` prints `rhythm breaks` (an interval unlike the one two frames back; 2,2,2 and 2,3,2,3 count none) and `cadence changes` / runs of 2s. Standard drive 60-520: v2.15 + radar eighths 90 breaks at 27.26 fps; v2.16 37 breaks at 25.44 fps (downtown 43 -> 24, 27.78 -> 26.08 fps). Tried: a plain 20 fps hold (halves breaks but 23.5 fps), looser locks (LOCK 6 / CALM 15: 26.65 fps downtown, 36 breaks).
- Radar in eighths: `radar_build` parts 0..7 (`ystart[9]`), shown after part 7; the blip lists are still refreshed every 4th frame (`frame_no & 3`, 7 = 3 mod 4). Downtown 30 fps frames 81% -> 85% before the rhythm rule.

## Rhythm tuning (v2.17, owner: "keep working on speed so it stays at 30 more")
- `PACE_LOCK` 6 (was 4) and `PACE_CALM` 15 (was 30). Standard drive 60-520: 26.67 fps, 66 rhythm breaks; downtown 27.66 fps, 38 breaks.
- Tried and dropped: repeating patterns 2,2,2,3 / 2,2,3 / 2,3 / 3 chosen from an 8-frame work average (`w_avg`). Frames that overran a short slot reset the pattern, so it gave 25.3 fps overall with more breaks.
- Speed search after v2.15 (nothing invisible of useful size found): ROM Thumb is 15.6% of the downtown profile (game_build_scene 12k, game_update 7k self) but VRAM and IWRAM are full; sprites run at 1.1-1.25 source px per screen px (`REGHIST`), so no row reuse; car-car collisions, divisions, update_peds, wall setup and street sampling are all already tuned.

## Driving feel (v2.18, owner: "make driving feel better")
- `drive()` steering ramp: `steer_q` (-256..256) moves toward the d-pad at 2600/s (4300/s back to centre, twice as fast when reversing direction); the turn rate is `omega * steer_q / 256`. Handbrake detection still uses the raw d-pad. Reset on foot.
- Camera shake: crash `dv > 7` sets `shake_amp` (dv x 0.012 m, at most 0.3 m) and `shake_t` 0.3 s; `game_build_scene` offsets the camera sideways and up by a fixed 8-step pattern, fading out. In-car play only.
- Tyre smoke: `tyre_smoke()` (game.c, before `car_frame`) spawns a puff behind alternate rear wheels 10 times a second while the skid sound plays above 4 m/s; 6 puffs (`puff[]`, EWRAM), 0.7 s life, drawn as `FX_TSMOKE` + age (append_fx.py: 4 light, low, wide dithered puffs, 0.03 m/px).

## Niko's run, guns and muzzle flashes (v3.16.1)
- **Run** (owner: real motion capture, no bulging knees or elbows, no sway from behind): `tools/run_mocap.json` is one stride of the CMU database (78_12, cut by `tools/mocap_run.py`; free for any use, named in the
  credits and must stay). `tools/mh_run.py` puts it on the body, `STRIDE` 2.85 must equal the divisor in `walk()`. This replaces "Niko's run (v3.14)".
- **Three speeds** (jog, over 4.4 m/s, over 5.3 m/s): `LEAN`, `SWING`, `ELBOWS`, `DIP`, and `SHARE` = which views get them. **Only views from behind** (owner: the side with more lean was "too Naruto").
  A lean alone can't be seen from behind and above, so `DIP` lowers head and shoulders there. The faster two sets have the numbers of Roman's (`PED_BOHDAN`) and Dee's (`PED_DEE`) distant RUNNING pictures, so those
  two are always drawn with their near set (scene.s, `scene_peds`).
- share_columns.py stores pictures that are exactly alike once (his side views at three speeds: -274 KB).
- **Guns:** `tools/mh_aim.py` (arms only; the owner rejected a wide or crouched stance and wants the rocket launcher as it was). `LOW` = shotgun and rifle lower in the views from behind. It prints where the muzzles are: copy
  changes to `barrel[][]` in `flash_at_gun` (game.c).
- **Flash** pictures (blood.py `FLASH`) have the numbers of Marta's distant aiming pictures: she must never hold a gun. Owner: small, dull, not orange.
- Rocket 32 m/s (was 42). Whoosh and explosion louder in make_fx.py.
- README videos: `docs/video`, a GIF that links to the mp4 (GitHub only plays a video inside a page if it was uploaded in its web editor).

## Cars on the road, engines, free aim, signs (v3.16)
- **Car angle** (owner: "like they are all doing wheelies"; chose version B of five): `tools/car_camera.py` has the distance and height every level is baked from, now with perspective. `bake_fleet.py` also bakes which pixels are lamps.
- **Lamps:** near views light the baked lamp pixels (`CAR_LIT`, `car_lamps_set`, `car_slot[].brake`; gbaprof's `CHECK_SLOTS` knows the size of `car_slot`: 32 bytes). Far views use dots at the places in `src/car_dots.h`. This replaces the lamp positions of older notes.
- **Engines:** `python3 -I tools/make_engines.py <recordings>` -> `art/sound/engines.bin`, `src/eng_data.h`. Nine sets of steady averaged loops a step of revs apart, gas and lift-off; gearbox in `src/gearbox.h`. The owner rejected noise, whoosh and warble: keep loops steady. Four recordings are CC BY: their names must stay in `art/sound/CREDITS.md` and the credits. This replaces the engine half of "Sound (v3.15)".
- **On foot:** you run where the d-pad points, seen from the camera (`foot_dir`, `follow_on_foot`). Tap R (under 0.35 s) = car, hold (over 0.2 s) = `free_aim` (`free_walk`, `free_find`, `shot_car`).
- **Glide into free aim** (owner: smooth, but quick): distance, height and side share one soft curve of 1/4 s (`aim_in`, `aim_side`, `soft_step`), by time and not by frame. `street_test player` checks it.
- **Crosshair** (owner: a + with a gap, nothing else; on auto-lock it flies to the target): `crosshair()` in game.c sets `g_hud.cross*`, hud.c places four strokes (OBJ tiles 157, 158). White = nothing under it, red = a target. Fists use the red ring.
- **Softer walls:** `WALL_SOFT` 0.8 in make_photo_textures.py (0 = as before). Switching to coarser levels earlier was tried: streaks and broken letters.
- **Signs are one drawing** (owner: they must not shift or switch): all versions of a shop's ground floor come from the close-up; `signs.BOARDS` says where board and word are, `sign_of` paints them into the coarser versions. A new shop sign needs a `BOARDS` entry and at most 6 letters.
- Speed, 18 seeded drives, v3.15.1 -> v3.16: normal 16 -> 27 late frames of 12,060, five-star 265 -> 436; busy 550.2k -> 552.5k and 562.2k -> 568.2k. IWRAM `__bss_end` 0x74BC, lowest stack in four soaks 0x7858.
- **Night** a little lighter (`palette_tod`: 92, 78, 34; was 130, 112, 62).

## Below 32 million (v3.15.1)
- 32,644,064 -> 31.11 million bytes, lossless: every sprite column (`check_columns.py`), ground cell and radar texel equal, 4,317 frames and the pause map identical to v3.15 (both built with `-DCAR_LAG=-1`).
- **People** (share_columns.py): passers-by's idle, run and aim pictures at normal size are packed like the finer ones (unpacked into `car_arena`, next step ahead by `fine_ahead`, 8 people); their walk is still drawn straight from ROM. -0.9 MB.
- **Ground:** an 8 m tile is 4 entries in `GROUND_DATA`: bit 15 + the road piece that covers the 4 m square, or its number in `GROUND_QUADS` (4 cells). `nm_word` (newmap.h) and the `lookup` macro (nmrun.s). 875 -> 429 KB.
- **Radar:** a tile is 4 numbers of row pairs (`RADAR_ROWS`). 201 -> 73 KB.
- `terrain_hc` and `ground_tile` are only built for the old grid map (`#ifndef NEWMAP`).
- 18 seeded drives, v3.15 -> v3.15.1: normal 12 -> 16 late frames of 12,060, five-star 243 -> 265. IWRAM `__bss_end` 0x7470.
- **Tried and left:** dropping the starter car's ready-made views (`NO_CHASE_CACHE`, -196 KB): five-star late frames 252 -> 344, rhythm breaks 432 -> 589.
- Still possible: `HMAP` in 8 x 8 blocks (-110 KB, but `ground_h` is hot), `COLLISION` (-60 KB).

## Packed 2D art, golf map and speed (v3.15)
- `tools/pack_art.py` (build.sh, every time; packs in place, checks itself): `Img.kind` 1 = a whole picture as LZ over pixel pairs, unpacked into `ol_buf` once (`hud_big_drop` forgets it: call it whenever something else writes there); 2 = rows with runs and holes, drawn straight from ROM in `blit_img`. Going through a line buffer halved golf to 30 fps.
- Golf ground: `gc_map` -> `gc_quad` -> `gc_tiles` -> `gc_bits` (make_golf.py, `gc_code` in golf.c): 184 KB -> 60 KB, all 2.1 M cells equal.
- 18 seeded drives, v3.14 -> v3.15: normal 8 -> 12 late frames of 12,060, five-star 181 -> 243. Sound takes about 7% of a chase (v3.14 3.7%).
- IWRAM `__bss_end` 0x7430, lowest stack in four 20-minute soaks 0x7850.

## Niko's run (v3.14, owner: "make it look more natural")
- `tools/mh_run.py` `RunMH`: joint angles per 1/16 stride (`THIGH`, `KNEE`, `FOOT`), the standing foot by inverse kinematics (`PLANT`), body height by a curve, `SOLE` = how high the lower shoe is. Player only; its own file, so nobody else's cached renders are lost. The stride is 3.2 m (`STRIDE`), and `walk()` in game.c must divide by the same number or the feet slide.
- `near_sprites.py build/base run build/assets.bin` (build.sh, `build/run.stamp`) puts the 144 pictures into the finished set without touching the palette; `near_sprites.py` makes the finer ones.
- The punch shows two pictures of the OLD run. They have the numbers of Roman's (`PED_BOHDAN`) and Dee's (`PED_DEE`) far aiming pictures (`+ PED_BLOCK`): those two must never hold a gun.
- In sprites_people.py the shoulders turn WITH the hips (a sign slip) for everybody's walk and run. Fixing it for the others means rendering all people again (about an hour) and new packing.

## From the owner's own playing (v3.13)
- **First jobs spread out:** places in `story/main.txt` only (acts 1 and 2). Keep new early jobs apart: 300 m to 1.5 km between stops.
- **Safehouse and workshop doors:** in a car the green light (`scene_doors`) stands at `kerb_light` (the kerb lane, `shop_kerb` remembered for 5 doors), on foot at the door. Stopping within 7 m of the light or the door (`nd`) opens it, once until you are 16 m away (`kerb_away`). `street_test venues` tries all 16 doors from three places.
- The gate itself is `FX_GARAGE` (tools/blood.py `garage()`, picture number `PROP_BENCH` + 3: no spare number is left there now).
- **Steering (testers: "twitchy").** `drive()`: turn rate falls from 100% at 10 m/s to about 57% at 40; the lock comes in over 0.11 to 0.2 s and its first half counts for less; the extra turn of a slide is blended in from 3 to 6 m/s of slip (it was +50% at once at 3, which fast corners reached by themselves: 96 -> 150 degrees a second); `drifting` (squeal, smoke, nitro) from 4.5 m/s; grip blends between 55 and 85% of top speed. Keep changes gradual: any jump in the turn rate reads as twitchy.
- **Sound (testers: "harsh").** Keep effects free of square waves, of tones above 3 kHz and of long bare noise. Engine wave and skid loop come from gen_tables.py. All music pulses are 50%; `psg_soft` turns high notes down. SOUNDBIAS is set to 65 kHz mixing. To measure, record a ROM with libmgba and compare the A-weighted energy above 2.5 kHz.
- **Script:** every new person says who they are, and no joke may stand where the player needs a fact. Rico is Kane's son. Lev paid Taras, had the men killed and took the gold; Pryce sells it for him.
- **Tail jobs:** `tail_mode` 2 / 3 = the followed car at half / a quarter speed past 65 / 95 m. A QUIET MAN with the bot, first tries: 0-1 of 8 -> 4 of 8. Whole story, 4 seeds, v3.12.1 -> v3.13: 112 -> 127 of 204 first tries.
- Speed, v3.11 -> v3.13, 36 drives (24,120 frames) for five stars: late frames 194 -> 292, nearly all of the rise on two of the first 18 routes (79 -> 181); the other 18 are level (115 -> 111). Normal, 18 drives: 2 -> 8 of 12,060. The steering changes the routes, so compare many seeds. `__bss_end` 0x7690, lowest stack 0x7850.
- `shop_ride` / `take_ride`: on foot the car you left (`last_in`, within 30 m of the door) counts as the car you brought.
- `garage_block`: a job no longer locks the garage, only its own cars (`SLOT_POLICE0` and up while `mstate == 1`), police cars and stars do. A fetched car never lands in a job's slot.
- **Crooked cars:** `YAW` in bake_fleet.py turns models that stand askew; `tools/car_symmetry.py` measures them. Aligning by the narrowest outline fails on rounded corners.
- The map is changed to behind a dark screen (`map_cut`, gba_main.c). crt0.s switches interrupts off first.
- Run `make_interiors.py` only through build.sh (or with its exports): without `CAR_HDRI` and the rest all rooms and dancers come out differently lit.

## Heading lettering (v3.12, owner: "the price is right font")
- `tools/headfont.py`: the alphabet (`G`), 14 px capitals laid out by hand from Pricedown's shapes (4 px stems, 2 px gaps), tails on A H M N Q R (`tails()`: never on a word's last letter, at least three letters apart; hud.c `head_glyph` has the same rule). It writes `src/headfont.h` (only hud.c includes it). `word()` = a line as an image, `big()` = larger lettering straight from the font (Wasted, Busted, Minigames in make_logo.py).
- The font is `art/fonts/pricedow.ttf` (from Ubuntu's fonts-larabie-deco); its licence must stay beside it.
- hud.c `head`, `head_center`, `head_width` (x, y = the outline's corner, 20 rows, drawn into the picture, HUD colours only, so night never tints it); minigames use `text_c(.., 2)` -> `hud_head`. **Every big text goes through these**: don't use `text(.., 2)` for new headings. Letters it has: A-Z, 0-9, `! ? $ + - . : '`.
- On foot the GBA shows the picture 256/228 larger but hardware text not: place drawn headings with `foot_row(y)`, keep them under 213 px wide. gbaprof's pictures apply that zoom since v3.12.

## Small text (v3.12, owner: "get rid of the pixeley text everywhere ... just something readable")
- `tools/textfont.py`: FreeSans Bold fitted to 7 rows with two softer steps at the edges (`HAND` = letters drawn by hand), one 8x8 OBJ tile a letter -> `src/textfont.h` (`font` as 4bpp tiles, `font_step` widths, `font_of`, `font_soft` = palette entries of the softer steps for text drawn into the picture). build.sh runs it each time.
- Letters have their own widths: always measure with `text_width` / `measure()`. Two or more spaces make a column (the text after them starts where it would at 6 px a letter), so padded tables still line up. Lines of 35 letters come out at 222 px at most.
- `text()` (hud.c, `.fast2`) sends OBJ letters, `text_draw` draws the rest into the picture from a whole word on. Palette banks 2 white, 3 yellow, 4 red: entries 1 full, 3 = 3/4, 4 = 3/8, 2 outline.
- The big clock and money digits are laid out in `BIG` (make_hudart.py); the speedometer uses the small text's figures. Don't bring dot-matrix letters back anywhere. Still in small dots: the radar's N E S W and the shop signs on the buildings (part of the wall textures).

## Around the game: saves, options, credits, letters, rain (v3.11, owner: "Do all those recommendations")
- **Saves:** three slots x two copies (`opt.slot * 2 + k`, 1024 bytes each) and `opt` (volumes, tips, rain, last slot) at SRAM 6144. `extra` (letters found, tips given, own checksum) lies behind `SaveData` in each copy. Title: `title_sub` 2 new, 3 continue, 4 + slot "REPLACE?". `slots_look` reads the lines for the menu.
- **Pause menu:** RESUME, MAP, SAVE GAME, GARAGE (3), STATS, CONTROLS, OPTIONS, QUIT TO TITLE. `pause_sub` 1 controls, 2 options, 3 quit?. The stats page has all 16 lines it can hold.
- **Music:** `g_snd.track` (`TRACK_*`) plays the songs behind the ten stations in `stations[]`; `g_snd.jingle` the "job done" tune (32 steps). The radio goes on where it was. `tools/radio_preview.py` renders them all.
- **Credits:** `credits_due` after the last chapter, `credits_update` (7 streets, `credit_min` sets the clock, the player stands unseen beside each street and is put back). Lines: `tools/make_credits.py` -> `src/credits.h`, with the car artists' names from the CREDITS files (must stay: CC BY 4.0, and the owner gives carts to friends) under a heading that returns every 6 names; build.sh runs it and stops when more than 96 letters can be on screen: past `MAX_TXT` they are drawn into the picture, which took the roll to 7 fps. The city is dimmed behind them (`palette_mood`).
- **Letters:** `place_letters` (gen_map.py, own random numbers) -> blob `letters`; lines in `src/letters.h` (at most 40 letters). `FX_LETTER` = `FX_MARKER` + 1, drawn by blood.py: that frame number is taken now.
- **`complete()`**: story 50, side jobs 20, letters 15, homes 5, ten businesses 5, a win at pool and at bowling 5.
- **Rain:** `rain_look` works it out from the clock alone (showers of about 200 s, 16% of the time, never in the first five minutes), once a second into `rain_now`. 24 hardware sprites (OAM 103..126, tiles 153..156, behind the text's), `palette_mood` for the grey, `rain_tick` (sound.c) for the hiss on the noise channel between drums. No drawing work: constant rain costs 0.3%. Tests: `EXTRA_CF=-DDEBUG_RAIN`. No wet-road shimmer (owner).
- Tips are off while `g_hud.dlg_all` is set (gbaprof `FIXDT`, tests).
- Speed, 18 drives, v3.10 -> v3.11: normal 2 -> 3 late frames of 12,060; the eight heaviest five-star chases 72 -> 76.
- **Still pages:** stats and controls are drawn once into each video page and then left (`still`, gba_main.c): 10 -> 30 fps. `text()` moves a whole word to the picture when the glyphs run out (a glyph's edge chipped the next letter).
- Test build for the ending: `EXTRA_CF=-DDEBUG_CREDITS` (after the first scene of a new game). gbaprof key scripts need `FIXDT` to get through scenes.
- `street_test extras` covers all of this. **A soak must get `CHECK_SLOTS` from the elf of the very ROM it plays**, or it reports errors that are not there. `recycle_parked`, `car_fresh` and `update_damage` are `always_inline`: the credits use them too, and as calls they cost game_update 300 cycles.

## Knots, stray water, rail ends (v3.10, owner: "Keep testing the game, find issues and fix them")
- Found with the playthrough bot (`## RESCUE` places counted per 60 m cell). 10 seeds of the whole story: rescues 170 -> 121; chapters passed on the first try 303 -> 313 of 510 (noise).
- `tidy_street`: a traffic car under 3 m/s for `JAM_LOOKS` 20 looks in a row (about 18 s; `Car.stuck`, unused by traffic until now) goes when out of view and over 14 m away. Cars left empty go at 14 m too while you are not wanted (50 m in a chase).
- gen_map.py, all after the buildings are placed, so buildings, shops and trees stay where they were:
  - `fill_slivers`: water under 7 m wide and leftovers under 200 m2 become ground (not the golf ponds).
  - `split_at_shores`: a ground segment has ONE surface beyond each sidewalk, taken at its middle. It is now cut where water starts or stops beside it; the new pieces (58) go at the END of the segment list so numbers stay the same.
  - `place_rails` `paved`: a rail ends where another road's sidewalk starts. The 1 m map has water, not sidewalk, on bridges, so it can't be asked.
- `water_out` (world.c) looks 1/4 and 1/2 m around first and returns how far to push; `world_collide` pushes by that. It used to throw you 2 m whatever the depth.
- What is left of the bot's stuck places is its own driving, and parked cars in its way on foot.
- Keep in mind when reading a picture of the map made from `nm_bstart`: rails are filed under the chunk of their middle, so a search of one chunk shows gaps that are not there.

## Street cover (v3.9, owner: "fix the last chase dips")
- 18 seeded drives, v3.8 -> v3.9: normal 4 -> 2 late frames of 12,060 (22 -> 18 rhythm breaks); five-star chase 94 -> 74 (173 -> 135 breaks). Work in the six heaviest chase stretches 603.7k -> 595.8k cycles a frame; 561.8k fit, so another 6% would have to go there.
- **The street is not drawn under solid parts of close cars.** `tools/cover_blocks.py` writes `build/cover.bin` (two solid blocks, x0 x1 y0 y1, for each of the 66 near views of every car; build.sh makes it after borough.py). `street_cover` (render.c, `.fast3`) turns the blocks of cars nearer than 20 m into row ranges and column masks (`nm_cover`, at most 10), only for columns with no nearer wall or rail (`cols_clear`, nmrun.s). `nm_ground` leaves those columns out of its run lists; `F_BOTTOM` is the next row where a block starts or stops.
- Off in hilly views and when the city picture is being kept (`save_city`). GBA only: the PC build draws the whole street. `EXTRA_CF=-DNO_COVER` turns it off, to compare pictures (both builds with `-DCAR_LAG=-1`).
- **Prove that a comparison can fail.** The first version had blocks far too small and hid nothing, so "0 frames different" meant nothing. A build broken on purpose (blocks too big) must show differences.
- `near_list` runs in waiting time, so it is in ROM now and gave its fast memory to `street_cover`.
- IWRAM `__bss_end` 0x7694, lowest stack in four 20-minute soaks 0x7810 (380 bytes apart): **free some before adding more.**
- **Looked at and left:** hiding walls and farther cars behind the same blocks (saves about what the checks cost, except beside one big car), a loop without the see-through test for solid columns (under half of all pairs are solid end to end, and 10 of the 17 cycles a pixel pair are memory waits), a third block a car.

## Late flips and chases (v3.8, owner: "get us to the finish")
- 18 seeded drives, v3.7 -> v3.8: normal 4 late frames of 12,060 (22 rhythm breaks); five-star chase about 190 -> 93 (29.63 -> 29.75 fps, 314 -> 175 breaks). **When counting, leave out the 8-VBlank fades** (busted, wasted: intervals of 9 and 10): they are why normal drives read 29.80 and not 29.86 fps.
- `PACE_LATE` 60 (gba_main.c): a frame may be planned to be ready up to 60 lines after its VBlank began; main's late flip shows it up to line 224. Tried: flipping while the beam is in the top 16 to 40 rows (tearing): no gain worth it.
- `PACE_LOCK` 8, `PACE_CALM` 8 (were 6 and 20): the 2-3 rhythm held frames back that would have fitted. Normally it hardly triggers now.
- `snd_sfx` (mix.s): the effect voices in assembly (20k -> 7k cycles in gunfights); the C `mix_sfx` is the PC reference. The phase moves on *before* each sample.
- `car_vs_world` picks buildings by the car's own box, `NEAR_SETS` 16 (a chase has more than 8 cars), `near_scan` and `quad_dist` in `.fast3`.
- **Crash fixed (came with v3.7):** a car view prepared only in part (`car_job.end < full`) lost its place in the packed data when the job ended, because `car_unpack` set `s.src` to the pixels. Unpacking the rest read rubbish and could write past the view's end, over the next view's column table; drawing that wrote into code in VRAM. Only `CAR_LAG` 2 builds have such jobs, so picture comparisons with `CAR_LAG=-1` cannot see it.
- **Always soak with the new traps** in gbaprof: `CHECK_CODE=06017000-06018000` (no writes to the code in GAP3, which `CHECK_GAPS` leaves out) and `CHECK_SLOTS=<address of car_slot>` (a half-unpacked view must point into the packed data).
- **What is left** in chases: a big street tree right in front of the camera, and long fights where the work is just above the 456 lines a frame may take on average.
- **Tried and dropped:** your own car a step behind when time is short (no gain); starting `near_set` at the last hit; flips up to line 226; world_collide in `.fast3` (near_scan is worth more there).
- IWRAM `__bss_end` 0x75CC.

## Fewer slow frames (v3.7, owner: "Just tell me when it's 30fps with no dips")
- 18 seeded drives, v3.6 -> v3.7: normal 29.63 -> 29.79 fps, 153 -> 24 rhythm breaks; five-star chase 29.12 -> 29.63 fps, 777 -> 314. Frames that take a third refresh: 0.5% and 1.6% (max possible 29.86 fps). IWRAM `__bss_end` 0x72D8, lowest stack in four 20-minute soaks 0x7810 (1,336 bytes apart).
- **`src/scene.s`**: which cars, people and props are in view, with their places, straight into the sorted list (`skey_`). On the GBA a `Sprite` is 8 bytes without x, y (`SCENE_ASM`, engine.h); game.c has the C reference for the PC build. At most 64 sprites are drawn; those beside the view no longer count, so crowded night streets lose fewer far ones.
- **`car_traffic`** (actors.s): the whole turn of an ordinary traffic car; rare cases go to `car_think`. Change it together with `update_traffic`, `obstacle_ahead`, `ped_ahead` (reference).
- `near_list` comes from `near_pick`, from 280 units behind the camera.
- **Pixel pairs** (`tools/pixel_pairs.py`, after split_rows.py: `build/sprpack_rows.bin` -> `build/sprpack.bin`, `build/pairs.stamp`): trees, lamps, water towers and the marker beam also exist as ready-made pairs of pixels (+272 KB). Bit 27 of a picture's pixel offset says so: mask offsets with 0x07FFFFFF. The tool's head describes the format; sprites.s `.Lready` draws it (not mirrored, fewer than 2 rows a row).
- **Close cars:** `car_pixels(id, mods, &pix, last)` unpacks a view only up to column `last`; `car_slot[].s` remembers where its stream goes on. `car_start(.., like)` prepares as much of the next view as showed of this one. Painted cars are always unpacked whole. `car_unpack_to` writes halfwords also between ends of different alignment and may write one pixel past `stop`, inside the slot's padding.
- **Planning** (gba_main.c): `one_off` = pixels unpacked for this frame only, left out of the forecast; `car_room` = pixels this frame still has time for. `EXTRA_CF=-DPACE_LOG` fills `pace_dbg[16]` with each frame's plan.
- To compare pictures of two builds, build both with `-DCAR_LAG=-1`: otherwise close cars turn a step depending on waiting time.
- Once-a-frame code left IWRAM (`prepare_columns`, `draw_sky`, `mix_sfx`, `mix` and others). C functions called from two VRAM banks must not share a helper: the linker shares its jump (`noise` is a macro for that reason).
- Tables that assembly reads with `ldr` or `ldm` need `aligned(4)`.
- **What is left:** slow frames in chases are 10 to 150 scanlines over the 456 available: a big street tree close by, plus close cars, blood and gunfire. The planner is right about nearly all of them (1 of 58 would have fitted). Ideas: skip walls hidden behind a tree crown (about 20 lines), effect voices in assembly.
- **Tried and dropped:** leaving a radar eighth to the next frame when time is short (only 7 lines each, no gain); a new packing in pairs for cars (hardly smaller or quicker than the present stream).

## One routine per job, in assembly (v3.6, owner: "Keep optimizing!!!", "add more blood splatter")
- 18 seeded drives, v3.5 -> v3.6: normal 28.32 -> 29.63 fps, 1536 -> 153 rhythm breaks; five-star chase 24.86 -> 29.12 fps, 2827 -> 777. The screen can show 29.86 at most. Seeds 1-6: busy cycles 565.9k -> 504.1k and 657.6k -> 550.7k. IWRAM `__bss_end` 0x75C4, lowest stack in four 20-minute soaks 0x7818: **596 bytes apart, so free some IWRAM before adding more.**
- Each big job went from C with assembly loops to one routine from its list to its pixels, registers kept all the way:
  - `src/wallcol.s`: `near_pick` (which buildings are in view, sorted) and `city_draw` (from that list to the walls' columns, drawn from the ground up). Arguments `struct PickArgs`, `struct CityArgs` in render.c. `NmBld.light` says which faces are lit (gen_map.py `lit_faces`).
  - `src/nmrun.s`: `nm_ground`, the whole street picture. Road pieces are worked out once a frame (cache in the stack frame); rows whose ground columns did not change reuse the last list of runs. Near rows also draw pairs that are part wall and put the wall's pixel back (`nm_keep`).
  - `src/sprites.s`: `spr_sort` (up to 64 sprites; more go through render.c), `spr_draw`, `spr_blit`.
  - `src/actors.s`: `cars_look` (who is near, who has a turn: the list `live`), `cars_go` (their turns, contacts and substeps), `cars_move`, `car_contacts`, `peds_walk` (ordinary walkers; anything else goes to `ped_update`).
- **The C versions stay as the reference** (PC build) and must be changed together with the assembly. `_Static_assert`s pin every offset and constant the assembly uses. Older notes that name `draw_wall`, `wall_span`, `quad_base`, `nm_run_a`, `sprite_pairs`, `sprcol*`, `step_cars`, `move_car`, `update_cars` or `brk_t` describe what came before.
- **`Car`** is 80 bytes, its flags in one word: a parked car at rest is exactly the word 1. `brk` bit 7 (`CAR_AWAKE`) = it may be moving: whoever takes a driver out or gives a parked car a push must set it (the PC build asserts). `burning` counts burning cars. `EXTRA_CF=-DCARS_C` builds a GBA ROM with both versions.
- **Assembly called from Thumb returns with `bx lr`, never `pop {.., pc}`.** Things emulators allow and an ARM7TDMI does not: `mul` with Rd = Rm, `umull` with equal registers, write-back with the base in the list.
- ARM code also runs in the VRAM gap `.fast1` (`cars_go`): 2 cycles an instruction, better than Thumb there when it needs many registers.
- `world_point_blocked` looks at the collision grid first and is in ROM. `PC_ASSERT` is for asserts inside macro arguments.
- **Fixed:** a guard rail beside the camera vanished where a building stands behind it.
- **Blood:** `tools/blood.py` draws the pictures into the unused frame numbers (`BLOOD_POOL` + 0..11, `BLOOD_SPLAT`, `BLOOD_DROP`, `BLOOD_BURST`), in reds the palette has; build.sh runs it when it is newer than `build/blood.stamp`, then everything is packed again (3 min). `spray_blood` (burst, drops along the hit's direction, a stain behind), `stains[]` a ring of 14 on the ground, trails from `update_ragdoll`. Frames from `BLOOD_POOL` to + 14 are stains: they sort behind what stands on them (render.c `IS_DECAL`, sprites.s). **v3.6.1: the owner found it a little too much:** about 20% less area, one shade darker on the ground, 4/8/12 drops (was 5/10/15). Don't add more.
- gbaprof: `TRACEPC=a,b,..` with `TRACEMEM`, `MEMDUMP=file:addr-len,..` (memory at each `TRACEPC` hit, to compare two builds' game state), `WHATIF=lo-hi:pct,..` (what a routine at pct % of its cycles would give). `FIXDT` latches buttons once per frame now.
- **Tried and dropped:** another scheduler for unpacking car views; police cars' near views stored unpacked (+0.1 fps in chases for 820 KB). Studied, not built: storing them in pairs of pixels halves the unpacking time for 40 to 60% more bytes. What is left in slow frames: car views unpacked at once (2 of 3 slow chase frames), then work spread thin.

## Speed (v3.5, owner: "Could the underlying engine have optimizations we haven't investigated yet?")
- 18 seeded drives (seeds 1-18), v3.4 -> v3.5: normal 27.95 -> 28.32 fps, 1734 -> 1536 rhythm breaks; five-star chase 24.49 -> 24.86 fps, 2832 -> 2827. Lowest stack in four 20-minute soaks 0x7878, 832 bytes above `__bss_end`. Pictures: 3,183 normal frames identical; 19 of 1,818 chase frames differ, each by one car's turning step (`car_view`).
- Seeds 1-6, v3.4 -> v3.5: 27.78 -> 28.14 fps, busy cycles 574.8k -> 565.9k, 558 -> 534 rhythm breaks; five-star chase 24.62 -> 25.01 fps, 668.2k -> 657.6k, 955 -> 950 breaks.
- Buildings whose box is surely behind nearer walls are passed over before any work on them: 31 of about 38 a frame (v3.6: in `city_draw`, hills too).
- **GAP2 starts at 0x06015860** (was 0x06016080): OBJ tiles 160..186 hold digits, stars and heart, 187..194 the weapon icon in use (`g_icon`, uploaded in `text_objs`). `HA_ICON` must stay behind the other art in make_hudart.py. The green digits are the white ones in palette bank 7 (`HA_BIGG` is for the PC build only; make_hudart.py checks that the colours still map).
- In that room: `scene_cars` and `scene_peds` (split off `game_build_scene`), `push_furn`, `text`, `point_vs_car`; `big_num` in GAP1. `car_lights` and `car_beacon` are in ROM.
- `NM_CODE`: `nm_cell` and `nm_seg_of` had an ARM copy each in render.o and collide.o in IWRAM, though only ROM and VRAM code calls them: 496 bytes freed. `__bss_end` 0x7538 (v3.4 0x7694).
- **What a steady 30 still needs** (simulated from per-frame work lists): 2% less work is about +0.3 fps normal and +0.55 in a five-star chase; 10% less gives 29.6 / 28.3, 15% less 29.8 / 29.3. Even perfect triple buffering would add only 0.2 to 0.3 fps (up to 0.8 in chases), so better use of waiting time is not the way: only less work is.
- **Looked at and left:**
  - A radar turned by the hardware (affine OBJ): the north-up disc would have to be redrawn every 3rd frame or so while driving, which eats the saving, and turning it samples it twice (rougher roads).
  - The player's car as a hardware sprite: it is under 1% of a frame.
  - Two wall columns at once, IWRAM overlays (at most 1.4%, risky), small EWRAM tables into IWRAM (`car_xy`, `clear_sky`, `mixbuf`: about 0.1% together; the stack margin is worth more).
- Memory waits are about 121k of 566k cycles a frame: wall textures 32k, ground tables 15k, map 9k, sprites 7k, `cars` 7k, `peds` 5k.

## Speed (v3.4, owner: "Keep working at it")
- 18 seeded drives (seeds 1-18), v3.3 -> v3.4: normal 27.82 -> 27.95 fps, 2227 -> 1734 rhythm breaks; five-star chase 24.38 -> 24.49 fps, 3329 -> 2832. Busy cycles at the old rhythm constants, seeds 1-6: 579.1k -> 572.9k and 674.3k -> 663.7k.
- `PACE_EASY` 140 (was 90). With 90 the same code gave 28.1 / 24.7 fps but 10% more breaks in chases than v3.3; 115: 28.05 / 24.59 fps, 1810 / 3086 breaks. Also tried: `PACE_CALM` 30, `PACE_ROOM` 20 (less effect).
- `near_set` (collide.c): the buildings within reach + 4 m of the last 8 places (`near_sets`, EWRAM), in table order, for `car_vs_world` and `world_collide`. Same results as the chunk search. The PC build aborts if a place ever has more than 24.
- `TxtObj` is the finished OBJ attributes; `text_objs` only copies.
- Fast memory: `update_damage` (its `car_explode` stays in ROM), `world_first_blocked`, `lamp_dot` and `quad_inside` in GAP0; `hill_prep`, `wall_occl`, `nm_surface`, `radar_compass` and `wall_gap` in ROM. `check_vram.py` now looks at GAP3 too: the linker shares one jump between callers of the same function in both VRAM banks, hence the ROM steps `point_water` / `point_blocked`.
- IWRAM `__bss_end` 0x7694 (v3.3 0x7724).
- Comparing ROM pictures with `FRAME_HASH=1 FIXDT=819`: a few frames always differ between builds, because close cars and walkers change their view with waiting time (`car_view`). Check that the difference is one car.
- **Tried and dropped:** wall texels drawn in runs (neighbouring rows share a colour for only 2 rows; 3.3 are needed) or copied to IWRAM first (no gain); splitting a mixed group of 8 ground columns at its middle (the checks eat it); clipping sprites behind the player's car (5% of rows hidden, half of that goes into the clip); no ground under the player's car.
- A plain loop over a small const-size table in IWRAM code gets unrolled by clang (+200 bytes): `#pragma clang loop unroll(disable)`.

## Speed (v3.3, owner: "We want 30fps", "work on speed and frame timing")
- Six seeded drives (`tools/random_drives.py`), v3.2.2 -> v3.3: 27.53 -> 27.66 fps, busy 584k -> 579k cycles; the same drives with `EXTRA_CF=-DDEBUG_WANTED=5` (five-star chase): 24.03 -> 24.56 fps, 692k -> 674k. A steady 30 needs about 560k. **Always measure the chase too.**
- **Sound is not what is in the way.** `-DNO_SOUND` builds a silent game: 27.94 / 25.19 fps.
- Rhythm: `PACE_CALM` 20 (was 15) and `PACE_EASY` 90 (was 60). Rhythm breaks v3.2.2 / old constants / new: 737 / 780 / 730, chase 1307 / 1351 / 1199. On 12 other drives (seeds 7-18), v3.2.2 -> v3.3: 27.84 -> 27.90 fps, 1549 -> 1497 breaks; chase 23.95 -> 24.29, 2407 -> 2130. The speed gain alone made the rhythm slightly less even: always look at both. Also tried: CALM 30 (no better), `PACE_LOCK` 5 (less effect).
- Mixer: the inner loops are in `src/mix.s` (`snd_bed`, `snd_skid`, `snd_pack`, `snd_sine`, `snd_tail`); two samples per word with a 0x8000 bias (`ACC_BIAS`), C versions in sound.c for the PC. Siren pitch steps every 40/48 samples.
- **Bands of rows** (`tools/split_rows.py`, run by build.sh after borough.py): a prop's packed picture may have up to 8 column directories, one per band of rows, over the same pixels, so empty stretches (between a tree's crown and its kerb) are never drawn. Bits 28-30 of the directory's pixel offset = bands - 1. Not for people or cars. One close tree used to cost 210k cycles.
- Sprites stretched more than 1.4x (`SPR_MAG`) read each source row once and repeat it.
- A sprite is left before unpacking or set-up when every column has a nearer wall reaching below it: 14 of 26 sprites a frame.
- `car_alloc`: when the arena is full it still avoids the views of the last 2, then the last 1 frames (a truck close by used to evict its own view every frame).
- `quad_inside` (collide.c) in `car_vs_world`; `fill_pairs` (hud.c, GAP0) for the HUD bars.
- Every const table in render.o, collide.o or sound.o lands in IWRAM: put ROM data in another file. IWRAM `__bss_end` 0x7724.
- gbaprof: `TRACEPC=addr TRACEF=a-b` prints registers and stack at each hit.
- Tried and dropped: special drawing for the marker beam (+4.5k), a separating-axis filter in `car_vs_world` (0.2% for 236 bytes of IWRAM).
- Near the minimum: wall texel loop, ground loop, car unpacking, sound. What is left is spread thin (work per frame in lines: normal 440-560, chase 480-640; 456 fits).

## The playthrough and the feel of it (v3.2, owner: "Play through the whole game. Optimize driving, movement, and shooting physics")
- **`tools/playthrough.c`**: a bot that plays with the ten buttons only (no teleports, unlike `mission_test`). From src/: `sh ../tools/playthrough.sh; ../build/play <seed> <choices> <main|all> [first job] [jobs] [pictures]`; `sh ../tools/playthrough_story.sh <seed> <choices>` plays chapters 7-57 in 10 parts (about 20 s; every part starts fresh, so a late chapter can also be tried alone) into `build/pp/q<seed>_*.txt`. Lines with `!!` are glitches (inside a wall, in the water, a jump, a car off the map), `##` = the bot was lost and was lifted to a street, `HARD` = given up. A `!! jumped` straight after `##` is only the lift. It drives badly (crashes, traffic jams on the Cliffside bridge), so look for things that repeat at one place or on one step. About 65% of jobs pass on its first try; every chapter has been finished.
- **`tools/solid_test.c`** (build with playthrough.sh's line): 12,000 crash drives, 5,000 parked cars driven off, leaning on 600 walls.
- **Pushes:** `world_collide` and `point_vs_car` also give the push in Q8 (`push_x`, `push_y`). People on foot must add those: whole units bend a small push and slide you along the wall (it was 1.2 m/s on average).
- `keep_out` (cars) and `ok_x/ok_y` (`walk`): back to the last clear place when two pushes leave you inside something. Only a clear place may be remembered, or the car is held there for good.
- `shove` (pushing cars, `collide_pair`), `held/climb/foot_lift` (clambering), `foot_v/foot_w/spin_left/knock_x` (`walk`), `last_shot` (shooters take turns), `run_off` (chased and tailed cars wait), `pinned`.
- **Checkpoints** (`cp`, `checkpoint`, `back_to_checkpoint`): the first frame of a fight, chase, hunt or HEAT over 200 m from the job's light; 3 tries. `kerb_row` and `park_at` take OLD-map places: never pass them a real position (use `car_on_road`), it put the job's car 8 km off the map.
- `job_noise`, `job_fight`: stars from a job's own fight only with a cop near. Hunters left behind for 4 to 12 s are put on a road near you (`away`).
- New rarely used statics go to `EWRAM_BSS`; `update_damage` is in ROM. IWRAM `__bss_end` 0x7700.
- Speed: random drives 27.76 -> 27.84 fps.

## After the playthrough (v3.2.1)
- **People never dive or jump away from cars (owner, v3.2.2: "I don't want people to dive away from cars").** The v3.2 dodging was removed; don't bring it back.
- **v3.2.2, found by testing on:**
  - `may_cross` / `ped_nav_advance`: at a junction people start across only in the first 5 s of every 32 (per junction); otherwise they wait at the kerb (`S_IDLE` with `wok` 2). `ped_nav_advance` must stay in ROM (it calls `nm_surface`, the other VRAM bank).
  - `patrol_on`: after a chase, police cars with a crew become `AI_TRAFFIC` in their own slots. `tidy_street` (one car a frame) puts them back in a new chase, removes them past 120 m, and removes empty cars out of view past 50 m, except the last car driven and, during a job, the hunters' slots.
  - Traffic knots: after the wait a blocked car creeps at 2.5 m/s for 40 frames (was 1.5 for 25): time stopped 9.5% -> 5.9%, crashes no higher. 3.5 m/s crashed more. **Tried and dropped: highway traffic at 12 or 14 m/s** (mean speed hardly higher, more stops, up to twice the crashes).
  - `kill_ped`: a first run-over (none in the last 20 s) counts only with a cop within 14 m. `cop_turn`: police shots at most one a second at 1-2 stars, up to four a second at 5.
  - `step_out`: where you can stand beside a car (left, right, behind, in front), for getting out and for dying in one.
  - `wave_spot` / `free_spot`: where attackers start (`OP_DEFEND`): open ground with no building between them and the spot.
  - Bot, whole story from chapter 7: 57% of chapters on the first try over 13 seeds (45% without these changes, 5 seeds; 63% in v3.2.1, when people still dodged). It still loses races and gets caught in chases a person would win. A `!! jumped` or `in the water` right after `## RESCUE` is the bot's own lift.
- `street_len` (game.c): metres by road between two places (`edge_at` along the street's own curve + `nav_link` between junctions). `next_stop` uses it for the `OP_ROUNDS` clock (5/4 of the road at `t` m/s, never less than the old 3/2 of the straight line) and skips stops over 600 m away by road. Long curved streets are ONE edge: never take the straight line between two places on it.
- `park_spot` keeps 18 m away from junctions. `keep_out` runs for the player's car again after `car_car_collisions`: another car's push comes after the wall check.
- Playthrough bot: `SIDE=chain,job ../build/play <seed> 0 all 57 1` (from src/) plays one side job alone. All 57 chapters and 27 side jobs have been finished by it (about two thirds on the first try). To compare two builds use at least 5 seeds of the whole story: single seeds differ by 30%.

## The new story (v3.1, owner: "Make it similar (but slightly different) to GTA4, but expanded. Prices are also too expensive")
- **Owner's rules:** minigames are never unlocked by the story; making money should be neither hard nor pointless; shops can be robbed.
- `story/main.txt` + `story/side.txt` -> `tools/make_story.py` -> `src/story_gen.h` (job ids `M_*`, `FLAG_*`, `story_defs`, `story_says`, `story_talks`, `acts`, `chains`). build.sh runs it every time; it wraps the lines to 35 letters x 2 and stops on unknown names, letters the font lacks or long texts. Step macros: `src/story_steps.h`. This replaces `story_acts.h`, `story_side.h`, `main_order` and the nine hand-written jobs (`NACT1`).
- New ops: `OP_TALK` (subtitles while driving, `talk_pg`), `OP_IF` (next step only under a choice), `OP_FORK` (two places; sets or clears a flag), `OP_CASH`, `OP_FLAG`. `Page.cond` hides a page (`told`). `ride_along`: the giver follows and gets in. `act_due`: an act's title waits for the scene to end. `after_who`: who stands there after a job, by choice.
- `PED_ACTOR` cannot be hurt: tapping A through a conversation used to punch them.
- Prices: about a third of v3.0. `BIZ_PART` 12 (income = price / 12 every `BIZ_EVERY`), `car_worth` halved. `mission_test` checks that buying and reselling a car never pays.
- `mission_test [0..31]` plays all 84 jobs with those choices (SELL is 16); `mission_test main` the main story alone (it pays for itself).
- `SAVE_MAGIC` changed: older saves are refused.
- **Build with clang 20** (build.sh checks): clang 18 overflows a VRAM gap and takes 300 bytes more IWRAM.

## Story, money and safehouses (v3.0, owner: "story driven", "incentive to make money", "populate all the islands")
- **Owner's rules:** car parts cost money; the garage can be *viewed* anywhere but *used* only at safehouses and workshops; saves need not stay compatible with older versions.
- (v3.1 replaced the story files and prices named here.) **Jobs.** `src/story_side.h` (included after story_acts.h) has the five money chapters, seven side stories, `main_order[]` (45 main chapters by job id) and `chains[]` (first job, count, main chapter that unlocks it, district, gift). `prog[c]` counts what is done per chain (0 = main), `mission` is only the id of the running job, `run_chain` its chain (`NCHAINS` = paid work: `M_RACE`, `M_RUN`). `job_markers` runs while `mstate == 0`; `job_hold` keeps the next job from starting on the spot where one ended. `MDEF_COST` = cash to start (`paid_job`: a retry is free), `COST_HOME` = needs a bought safehouse. All jobs are in `story_defs`; `NMISSIONS` is still 40 (the old main jobs).
- Places: `DT(district, u, v)` in per cent of the district box; x = -31000 are door spots (`door_spot`: 0 kerb at Roman's Auto, 1 sidewalk beside it, 2 kerb at the last bought home). `OP_ROUNDS` = n stops against the clock in the starting district.
- **Doors** (gen_map.py `SHOP_TAB`, 75): safehouses 43-50 (`SAFE0`, in `NM_D_` order), workshops 51-58, clothes 59-64, fillers 65-74. In a car, stopping at the kerb of a home or workshop opens it once (`kerb_away`).
- **`life`** (EWRAM, saved): homes, outfits owned and worn, businesses (a bit per shop). Income: price / 25 every `BIZ_EVERY` 240 s of play. Sleeping adds to `st.slept`, which `game_tod` includes.
- **Outfits:** `tools/make_outfits.py` -> `src/outfits.c`: a colour table per outfit for the player's pixels, applied by `wear_pixels` (render.c) into `car_arena`; passed as `Sprite.mods = outfit << 8`. The jeans, jacket, hood and shirt colours are listed in `PARTS`; a missing shade shows as specks. Regenerated when the sprites change.
- **Garage:** `garage_visit()` opens it for use; `g_hud.garage_locked` = view only. Prices in `parts[].price`, `tune_cost` charges only what changes.
- **Saves:** one `SaveData` with a checksum, two alternating copies (`SAVE_SLOT` 1024 bytes each, `seq` tells the newer). The separate garage, club, stats and setup records of the sections below are gone.
- **Tests:** `mission_test` plays all 72 jobs, checks text widths, refusal without money, gifts, paid work and saves; `mission_test main` plays the main story alone and prints where its pay falls short (RETAINER $4,500, WAR CHEST $35,000: on purpose, that is what side work is for). `street_test bays / venues` cover the locked garage, paid parts, save copies, homes, kerb doors and income. Host debug keys: `0xE00 + job id` (0-74), `0xF10 + shop` (0-74).
- **The old grid map (`NEWMAP=0`) no longer compiles** (it already failed before v3.0, see `LOST_T`); the story now needs the new map's districts.

## Sharper mid-distance cars (v2.42)
- Car level 2 (poses 66-82) baked at 0.050 m/px instead of 0.065 (`STEP` in bake_fleet.py) and packed (`CAR_PACKED` 83 is the default). 29.57 -> 29.01 MB: packed, the finer pictures take less room than the old raw ones. About 0.98 MB is free under 30,000,000 bytes. Every other picture is unchanged (all 22,204 compared).
- Baking one level: `BAKE_POSES="[(2,i) for i in range(17)]" BAKE_OUT=dir`, 1 thread a process, 4 at once, 4 minutes for 69 cars; then merge the keys into the npz files.
- Speed: random drives 26.92 -> 26.89 fps, walks 29.86 -> 29.84. `car_hint` remembers which slot each view was in, and `car_alloc` picks its slot in one pass. 24 slots are enough: 32 and 40 were slightly slower.

## Under 30 MB (v2.41, owner: "we need to compress more. Let's try and be under 30mb")
- 30,941,120 -> about 29.57 MB, lossless (all 22,204 pictures compared, 1,280 frames identical). **The owner's limit is now 30,000,000 bytes** (fixrom.py).
- **Garage masks** (`pack_masks.py`, `car_tune`): 2.20 -> 1.33 MB. A pixel's material is guessed from its colour and the material above it (120 bytes a car); a view stores only the wrong guesses. `step` (EWRAM, 2 KB, the old unpacking buffer) joins guess and paint ramp in one lookup, rebuilt when the car or its paint changes. Old and new code compared on 324,300 view and paint combinations. A painted car drives as fast as before (26.39 -> 26.37 fps).
  Mask bytes can spell 0x04000800 by chance and trip build.sh's crash guard; borough.py then moves that view by 2 bytes. Never loosen the guard for it.
- **Story characters'** near pictures are packed (share_columns.py) and their next step is unpacked ahead (`fine_shown`). Their far pictures are not: little to gain, and Marta walks near the start of every new game.
- **Not packed: the player's normal-size set.** He is shown at it while running: -0.6 fps on foot for 0.14 MB.
- Speed v2.40 -> v2.41: random walks 29.91 -> 29.86, random drives 26.95 -> 26.92 fps.
- What is left: sprites 21.3 MB (close cars 8.8, people and props 5.2, finer people 3.0, far cars 2.8), map 2.5, wall textures 1.9, masks 1.3.

## Finer passers-by, packed (v2.40, owner: "compress and implement LOD scaling. Don't compromise on visuals or go over 31mb")
- `near_sprites.py` `people()` renders the 12 outfits' idle, walk, run and aim pictures (3,996) at 0.022 m/px into `build/base/near_people.npz` (4 minutes on 4 cores the first time, then cached; needs the MakeHuman files). Not finer: people lying or tumbling.
- They are packed with the close cars' codec (`car_pack.stream`, checked by unpacking) and unpacked into `car_arena` by `car_pixels`: 7.8 -> 3.1 MB. `fine_shown` notes who was drawn, `fine_ahead` (called from `idle_work`) unpacks the next step of the walk in waiting time. A close car's job has priority. `SPR_FINE_PEOPLE` / `SPR_RECORDS` in assets.h: 37 poses x 9 views x 12 people, contiguous.
- Also packed: `PED_DOWN`..`PED_BLOCK` of every set and the near wreck views (share_columns.py; `check_columns.py` compares all with the source). build/base/sprpack.bin 7.36 -> 5.73 MB.
- ROM 30.94 MB; the cap was 31,000,000 (30,000,000 since v2.41), so new art needs new savings first. Next candidate: finer level-2 cars (22% of their area on foot is stretched over 1.3x), about 1 MB; packing the far car levels would pay for it at a small fps cost.
- Speed v2.39 -> v2.40: six random walks 29.98 -> 29.91 fps, random drives 27.01 -> 26.95. Near people stretched over 1.3x on foot: 35% -> 13% (the rest is mostly poses without finer art).

## Sizes for every sprite (v2.39, owner: "Continue on LOD scaling across all assets")
- **How it works:** `spr_frames` has extra records behind the `SPR_NFRAMES` numbered ones, so they use no frame numbers. `SprFrame.off` links them: low half = finer version, high half = coarser, as record - `SPR_NFRAMES` + 1. `draw_sprites` (render.c; `sized()` is the same thing for the outlined criminal) follows the links by `z / upx`: finer when stretched over 1.15 (`LOD_FINE`), half size when shrunk over 1.8 (`LOD_COARSE`). Skipped for cars with garage paint (`mods & 63`), whose masks go by frame number. Kept inline: as a ROM call it cost 2,500 cycles a frame.
- **Finer art:** `tools/near_sprites.py` (build.sh, after the sprites; 15 s, the player comes from `build/cache`) writes `build/base/near_*.npz`: PROP_STREETTREE 0.0245 m/px, LAMP 0.0285, PROP_TLIGHT 0.0276, FX_FIRE and FX_EXPL 0.025 (same shapes as append_fx.py, same random numbers), standing, walking, running and aiming player 0.022. Limits: 255 rows, `ox >= -128`.
- **Shrunk art:** `tools/sprite_lods.py` (called by borough.py on the finished pack) halves pictures up to three times (`FAR` table), car level 3 once. `half` moves its grid one pixel when that keeps the area, so a 2-pixel pole becomes 1 block, not 2. The finer lamp pole is drawn thinner (`NearLamp`) to match the normal one's width: check widths across a switch, a jump shows as a pop.
- Extra `upx` values over 511 must halve exactly to under 512 (`upx_div`; asserted).
- Measured with PC-build statistics (share of its drawn area stretched over 2x, driving): street tree 31% -> 0%, lamp 12% -> 3%, traffic light 10% -> 0%, fire 19% -> 0%. Speed: drive 28.27 -> 28.21 fps, mixed 28.99 -> 28.94, random drives 27.08 -> 27.01.
- Still stretched: passers-by within about 3 m. A finer set at the player's scale would be roughly 9 MB; there is 1.85 MB left. Far people are drawn smaller than their art, not stretched (this corrects the v2.38 note).
- ROM 28,144,064 bytes. IWRAM `__bss_end` 0x76D4; deepest stack in four 40-minute soaks 0x7868 (404 bytes apart).

## Sharper cars up close (v2.38, owner: "LOD on close objects")
- `STEP` in bake_fleet.py: level 0 at 0.030 m/px (was 0.040, 0.035 for the views from behind and in front), level 1 at 0.040 (was 0.050 from the sides). Same frame numbers, heading steps and look. 23.94 -> 26.77 MB. 0.025 was previewed: little more to see at 240x160 for much more ROM. `BAKE_STEP0`/`BAKE_STEP1` override.
- Only level 0 and the side views of level 1 were rebaked and merged into the npz files. The full set of 69 models is needed (`<model dir>/NN.glb`); about 25 min on 4 cores.
- Speed: six random drives 27.14 -> 27.08 fps, drive 28.36 -> 28.27, mixed 28.99 -> 28.99. Sprites cost by screen pixel, so finer sources are nearly free once unpacked.
- Limits raised with it: one view may have 32,000 bytes (car_pack.c/.py, borough.py), `CAR_ARENA` 240 x 192 (largest view 34 KB by its box, the box ambulance from the side; less once stored). EWRAM 258,292 of 262,144 bytes used: under 4 KB left.
- Garage: `garage_frame` takes the nearest level that fits the room (79 rows, 184 pixels between the posts) for the whole turn. The room and car are put together in `ol_buf` when something changes (`GARAGE_KEY`) and copied each frame: 20 -> about 50 fps standing, 21 turning.
- **People and props** were left alone: at 0.032 and 0.024-0.040 m/px they are 1:1 at 4 to 7 m, about where the cameras show them.
- IWRAM `__bss_end` 0x7678; deepest stack in five 40-minute soaks 0x7868 (496 bytes apart). A sixth (soakscript seed 39) sat in a menu at 59 fps: use another seed.

## Compression (v2.37, owner: "Compress the game")
- 29,001,012 -> 23,939,140 bytes, lossless, same fps (random drives 27.16 -> 27.14). Freed for sharper close-up detail (the owner's next step).
- **Cars** (`car_pack.py`, `borough.py`; format at the top of car_pack.py): both near levels (poses 0-65) are packed from every side (was 52 of 66), with the column table inside the stream, a byte a column; `car_columns` (wallcol.s, ARM; C in render.c) writes it out in front of the pixels in `car_arena`. In packed views columns are not shared (the packing finds repeats), so offsets are implicit. `car_pixels` replaces `custom_pixels` and returns the columns too: never read a car's column table straight from `spr_pack`. `car_pack.view()` reads any view on the PC.
  - `CAR_PACKED=83` / `100` also pack the far levels: -1.0 / -1.45 MB, but 27.09 / 26.79 fps (with `CAR_SLOTS` 40). Not used.
- **Garage masks:** tags 1-3 are painted alike and stored as 1; transparent and shadow pixels carry on the tag before them.
- **Radar:** 8 x 8 texel tiles plus an index (`radar_index`, `radar_tiles`, 1.18 MB -> 275 KB). `radar_window` (hud.c) keeps 128 x 128 texels round the player in EWRAM (8 KB, wraps round); `radar_px_row` reads that. The pause map reads the tiles.
- **Police routes:** `nav_next` is runs per junction (`nav_nstart`), 212 -> 51 KB. **Zones:** `make_zones.c` `place` reuses equal tables and gaps, 663 -> 321 KB.
- What is left (bytes): sprites 15.3 M (people 4.8 M, cars 9.8 M), map 2.5 M, wall textures 1.9 M, garage masks 1.8 M. A general packer (lzma) gets only about 15% more out of the packed car pixels.
- IWRAM `__bss_end` 0x7670. Deepest stack in four 40-minute soaks 0x7880 (528 bytes apart).

## Steadier 30 (v2.36, owner: "Work on speed again, get it to a steady 30")
- Realistic pacing (FIXDT 546), 3-VBlank frames, v2.35 -> v2.36: drive 155 -> 62 of 640 (26.45 -> 28.32 fps), mixed 80 -> 28 of 580 (27.76 -> 28.96), rhythm breaks 185 -> 107 and 101 -> 45. Six random drives (`tools/random_drives.py`: seeded keys, frames 330-1000, police, crashes): 26.41 -> 27.15 fps, 4-VBlank frames 33 -> 2. **Always measure random drives too:** the two standard scripts hid the biggest stutter.
- **Close cars:** unpacking one near view took 100k to 390k cycles in one frame (ROM Thumb, since v2.34), each time a car close by turned one step. Now `car_unpack_to` (wallcol.s, ARM in IWRAM; C reference in render.c) and `car_view`: while the next view is unpacked over a few frames (`car_job`, `CAR_STEP` pixels or half the view a frame, plus waiting time) the car keeps the view it shows, if within `CAR_LAG` 2 steps of 5.6 degrees; otherwise, and always for the player's car, it is unpacked at once. `car_alloc` does not land on views drawn in the last 3 frames. With 1200 pixels a frame and a lag of 4 a SWAT truck visibly jumped as you passed it. `-DCAR_LAG=-1` = always at once (pixel-identical to before; checked on 3600 frames).
- **People and cats** (`game_crowd`): moved after `game_update`, while main waits for the beam, or at the start of the next update if no frame waited. Missions and respawns run in between, so `update_peds` measures distances itself (a cached distance made mission 18's target flee at once: run `mission_test` after any reordering).
- **Building list:** `near_list` keeps every building that can come into view within 8 m and 5.4 degrees of here; `bld_list` (v3.6: `near_pick`) makes the exact list from it. `render_near_ahead` renews it in waiting time. PC build with `-DCHECK_NEAR` compares with a search of the whole map.
- **Edge smoothing bands** (nmzones.h): `NM_DW` 2 (was 3), and `NM_DWS` 1 for faint edges (gutter, kerb face, shadow edges). 40 to 110 pixels a frame differ; busy cycles -2%. Picking the narrowest exact band per road piece saved nothing.
- **Standing still:** the kept city picture is copied a quarter a frame (it took 55 scanlines at once: a hitch at every stop).
- **Guns:** once a shot's crack, body and boom are over, only the tail is mixed (all 24 `sfx_wav` files identical).
- **Pacing:** `PACE_R` = the last frame's drawing time (was the larger of two), `PACE_MARGIN` -4 lines (was +1.5% + 2). Tried on top: other margins, `PACE_LOCK` 8/21, average head start: no difference. What is left is work per frame.
- Still slow: police chases and standing close to buildings downtown (2.2 to 2.5 VBlanks of work, about 25 fps).
- IWRAM `__bss_end` 0x7618; deepest stack in four 40-minute soaks 0x7884 (620 bytes apart).

## Street furniture and readable signs (v2.35, owner: "Work on making the game look better too")
- The new map had no street props at all (the old map's `PROP_*` were never placed). `place_furniture` (gen_map.py) places 16 kinds, `F_*`, with its own random numbers: kerb side, house side, avenue junctions (signals), parks, beach. Blob sections `furn_start` / `furn` (`NmLamp` records, `pad` = kind); game.c `furn_kind[]` has the frame, stored views and draw distance per kind, in the same order.
- Art: `tools/street_props.py` (after tree_light.py, once, on a fresh `build/assets.bin`): Poly Haven CC0 scans (`fetch_cc0.py`) and small triangle meshes, lit by `carmesh.render_pr`, matched with `borough.lookup`. Replaces the pictures of `PROP_TLIGHT/HYDRANT/TRASH/BENCH`, appends `ST_*`. A 4th argument writes a preview instead. **Frame numbers are nearly used up:** 16,382 of 16,384 (`SPR_OUTLINE` is bit 14); The blood (v3.6) took most of the unused ones; `PROP_BENCH` + 3 is still free (`FX_MARKER` + 1 is the letter, v3.11).
- Knock-over: `furn_bump` (player's car, every 2nd frame) and `furn_update`, 8 slots (`furn_hit`); a piece returns once you are 130 m away. Kinds from `F_PLANTER` on skid more than they fly.
- `make_pack.py` read the effect frame numbers from src/assets.h, which has the 30 extra cars in it; it now reads the header next to its input.
- Colours: sand is the lit shade (gen_map.py `ground_tiles`, `bg8`, street_test.c), `base_rgb` grass and sandstone brighter; make_photo_textures.py has a copy of `base_rgb` to keep in step. `rail_tile` uses the ground's own concrete and pavement colours (refitting the texture palette had turned it pink).
- `SMALL_SIGN_TEXT` is 1 by default (0 = the ink bars of v2.9): the letters hold since walls are drawn at full width (v2.28). This replaces the v2.9 note.
- Garage names: `garage` in `art/borough/catalog.json` (made up; the owner's choice). `name` only makes the `CAR_*` tokens. Never show `name` or `display` in the game.
- Cost (busy cycles, v2.34 -> v2.35): drive 501.5k -> 514.0k, downtown 592.5k -> 610.8k, foot 527.9k -> 538.3k; realistic pacing 26.88 -> 26.45 and 28.05 -> 27.76 fps. About 3.5 more sprites a frame at 3.5k cycles each. The beach drive stays at 30. IWRAM `__bss_end` 0x76AC.

## One look for all 69 cars (v2.34, owner: "needs to look like they are all part of the same world")
- `tools/bake_fleet.py <model dir> [ids]` renders every car from its GLB: 1-39 to `art/fleet/views/NN.npz`, 40-69 to `art/borough/NN.npz` (100 views each: colour, part tag, mask). About 80 s a car on one core. The models (`NN.glb`) are not in the repo; `catalog.json` has the names and hashes. `BAKE_POSES="[(0,4)]"` and `BAKE_OUT` for previews.
  - One light for all: `E = 0.46 sky + 0.68 sun + 0.19 bounce`, shoulder 0.52/0.34. One glass colour, whatever the file says.
  - Models have wrong or missing parts, so there are per-car tables: `REPAINT`, `FIX` (material -> kind, part, colour), `OPEN` / `PANES` (glass for empty window holes), `TAIL` (missing tail lamps), `REMOVE` (display floors, floating text), `FLIP`, `SKEWED`, `coupe_panes` (car 25, one grey material).
  - Sizes: `load` measures length over all, width at the doors and height of the roof by surface area. Bounding boxes squashed cars with aerials or wide mirrors.
- `tools/borough.py` packs all 69 the same way: light sharpening (0.30), CIELAB palette match with a wrong hue costing 3x a wrong brightness and greys kept grey (`lookup`), `calm` (lone paint pixels), rear plates (`PLATES`), shadow. It also writes the garage masks and ramps and the chase views. `make_mods.py` and `car_finish.py` are gone.
- `art/borough/lamps.json`: lamp positions measured on the models, for the night dots (`car_lamps`).
- **The sprite palette stays frozen:** make_assets.py still fits it to the old `art/fleet` sheets (and builds the burnt wreck from them). If those change, people, props and all 2D art shift.
- Speed: near, slanted car views are packed (bit 31 of the pixel offset) and unpacked into `car_arena` (EWRAM, 24 slots, shared with golf's overhead picture: `car_cache_clear` when a minigame ends). `decode_car` is ROM Thumb. `chase.bin` holds ready-made views of the starter car only. Rooms are cropped to the rows shown (98).
- **On hold (owner):** sharper car sprites up close. Compress the game first.

## Clean surfaces, signs and glass (v2.33, owner: "No paving lines on sidewalk. Make it look better, higher resolution")
- Background cells have one shade each (gen_map.py `ground_tiles`, `nm_bg` in render.c, `.Lsegnew` in nmrun.s; only the golf fairway keeps its stripes). The random two shades in 2 m cells read as paving lines. Lots, sidewalk and golf green use the lighter shade (+1; `bg8` in nmzones.h must agree with gen_map.py). Don't bring per-cell shades back on any surface.
- Signs (signs.py): one word per shop in 'black' at size 9-11, strokes at least 2 texels. Script faces and words under size 8 break up at 240x160.
- Glass (make_facades.py `render`): slanting glints replace the sine "skyline" reflection.
- Rails: own style 6 (`RAIL_STYLE`, `rail_tile` in make_photo_textures.py, left out of the palette fit), 0.3-0.4 m further in than before (the water test still uses the old offset `so`), and running to the very ends of each road piece.
- Head start fix: `draw_wall`'s `fb_row_wait` row now also uses the first and last column's stepped iz (the rounded step of an edge-on wall overshoots the wall's end by up to 2x; soak seed 28 with `CHECK_BEAM=1` caught a write to a row being shown).
- Busy cycles against v2.32: drive 505.7k -> 504.8k, downtown 601.1k -> 599.8k, foot 528.9k -> 527.3k. `-DNM_C` drive and golf-island frames identical.

## Sharper ground and brick (v2.32, owner: "the ground look nasty", "can we not increase the res")
- What is already at the full 240x160: sprites (cars, people, props), and wall textures since v2.28 (texel pairs). What is not: wall tops and sides step in 2-pixel columns, and ground away from flagged edges is 2x2 blocks (near) or 2-pixel columns (far), which only shows at edges, because the surfaces are flat colours.
- `NM_SHARP` (nmzones.h, make_zones.c; 0 = as before, byte-identical zones.bin): gutter and kerb-face edges and the shadow's own edges now carry the edge flag (bit 7) in near and mid rows, so `.Ldetail` / `.Ldet1` sample every pixel there. Busy cycles drive 500.8k -> 509.9k, downtown 591.6k -> 605.6k, foot 522.7k -> 533.6k. `NM_DW` 5 (wider band) costs twice that for little gain (v2.36: `NM_DW` 2, `NM_DWS` 1). This replaces the "soft edges are left blocky" notes in v2.5 and v2.6.
- `clean_brick` (make_photo_textures.py, `CLEAN_BRICK=0` for the old photos): real bricks are smaller than a texel, so the photo became speckle. Now 20 x 50 cm bricks in the photo's median colour, 5 cm joints. Same size, no cost.
- **Outlines are off (owner: "just get rid of the outline then")**: `SPR_OUTLINE` defaults to 0 in make_assets.py, append_props.py and tree_light.py. The criminal's red ring (`blit_outline`) is a gameplay marker and stays. This replaces the outline notes in v2.2 and v2.29.
- `sharpen` (make_assets.py, `SHARP_PED` 0.7, `SHARP_CAR` 0.45): brightness unsharp mask inside the silhouette. `DITHER_AMP` 0.05 -> 0.015. Both come after the render cache and the palette samples: no re-render, the palette is unchanged, so no other art changes.
- **No water shimmer (owner: "a no go")**: the sun glints of v2.19 are removed, and water cells have one shade (gen_map.py, `.Lwater` and the verge shades in nmrun.s, `nm_bg`): two shades in 2 m cells flickered with distance. Don't bring either back.
- Total cost against v2.31 (busy cycles): drive 500.8k -> 505.7k, downtown 591.6k -> 601.1k, foot 522.7k -> 528.9k. IWRAM `__bss_end` 0x7694.
- Mock-ups made on the PC build: asphalt specks looked like noise (rejected); paving joints across the sidewalk: **the owner said no. Keep sidewalks plain.**

## Head start (v2.31, owner: "Keep working at it")
- Why: with a queued frame waiting for its flip there is no free page, so only the game logic (about 130 scanlines) could run ahead. On streets a little over 30 fps every 3-VBlank frame then threw away about 90 of the 228 scanlines it gained.
- `fb_early` (gba_main.c, `HEAD_START` 0 turns it off): `render_frame` starts while the page is still on screen. In the last refresh before a certain flip, rows above VCOUNT are never shown again, so `draw_wall` calls `fb_row_wait(lowest row)` before `wall_span`; everything after `draw_buildings` waits for the flip (`fb_flip_wait`). Not used on 2D screens, scene fades, or for a cached city (`reuse_city` waits first).
- `idle_work`: waiting builds the radar's next eighths, up to part 6 (part 7 reads its own frame's icon lists). Same picture on the same frame.
- Prediction: `r_ln` is work without waiting, `e_ln` the work done before the flip in the last two frames that waited (35 to 60 lines on most streets, 0 beside a near wall), `rad_ln` the radar's part.
- Result (realistic step, v2.30.1 -> v2.31): 26.96 -> 27.42 and 27.98 -> 28.26 fps, 3-VBlank frames 130 -> 106 and 70 -> 58; five-star chase 24.39 -> 24.66 on the long drive. Rhythm breaks hardly change (152 -> 156, 85 -> 89).
- gbaprof: `CHECK_BEAM=1` fails on any write to a row still to be shown (checked: it catches a broken `fb_row_wait`). Use it in every soak. `WAITFN=lo-hi` counts the two wait functions as waiting; without it busy cycles read too high.
- Hand-written ARM routines end in `pop {.., pc}`, which cannot return to Thumb on this CPU: call them only from ARM code. Moving `prepare_columns` (calls `reset_columns`) to Thumb broke the picture.
- Other savings (busy cycles drive 502.9k -> 500.8k, downtown 594.6k -> 591.6k): mixer packs four samples at a time, `world_collide` tests the collision grid first, `game_tod` divides once a second.
- Looked at and left: the wall loops (texel loops are 83k of the 133k cycles and near the minimum per row; runs average 17 rows, so wider loads lose in set-up), `PACE_LOCK` 8/10 (+0.1 fps).
- IWRAM `__bss_end` 0x76C8 (`isqrt`, `load_wave`, `psg_silence` moved to ROM); deepest stack in three 40-minute soaks 0x7884.

## Full detail stays (owner, after v2.30)
- Asked whether the game should drop detail (hazy walls, road-edge smoothing) only while a street is too heavy for 30 fps, the owner chose **keep full detail**. Don't build adaptive detail.

## Speed and pacing (v2.30, owner: "the whole game to 30fps", "don't be afraid to make big changes")
- Busy cycles (FIXDT 819; drive 60-520 / downtown 313-520): v2.29 516k / 613k, v2.30 502k / 593k; both drives' frame hashes are identical (glints are OBJ and not in the hash). At a realistic step (FIXDT 546, longer drive): 25.64 -> 27.00 and 27.06 -> 28.12 fps, 3-VBlank frames 203 -> 128 and 110 -> 64 of about 600. Same step, 300 to 320 frames: five-star chase 22.0 -> 22.8 fps, gunfight 24.9 -> 26.3, night 24.7 -> 25.9. Downtown needs 455-540 scanlines a frame against 456 for 30 fps.
- Ground: `zones.bin` near tables have, 1024 bytes on, the number of the zone each entry lies in. Two samples 8 pairs apart with the same number have one colour between them: `.Lrun` (nmrun.s) fills 8 columns x 2 rows with words. Words need an even column pair (`5:` draws one pair first).
- `radar_build` is Thumb in GAP0 (freed 1 KB of IWRAM), `update_damage` and `push_h` in GAP2.
- Sound: effect voices step fade and slide every 4 samples (`MIX_VOICE`), the siren's pitch every 8 (in a five-star chase the mixer took 43k cycles a frame, now 36k); loudness of every effect within about 6% of the old mixer (`sfx_wav`).
- Pacing: `PACE_EASY` 60: in the 2-3 rhythm a frame with that many scanlines to spare counts as five calm ones. Tried: `PACE_LOCK` 8..21 (+0.4 to 0.8 fps, more rhythm breaks); `WALL_FLAT` 20 (+0.07 fps) and 16 (+0.2 fps): not worth the look.
- Tried and dropped: profile-guided compiling (no gain, breaks the fixed clock in gba_main.c). Ruled out from measurements, not built: overdraw (7%), copying texture columns to IWRAM, precomputed building visibility. Memory waits are only 124k of 600k cycles; the rest is computation spread thin, so nothing big is left without changing the picture.
- gbaprof: `OVERDRAW`, `DATAPROF=file DATAF=a-b` (memory-wait cycles by address and instruction), `WORKLIST=1` with `WORKADDR` and `FLIPMIN` (per-frame work, planned and actual VBlanks). Assembly is built with `-g`, so profiles map to source lines.
- IWRAM `__bss_end` 0x76D4, deepest stack in three 40-minute soaks 0x788C (440 bytes apart: free some before adding more).

## Lane dashes and faraway people (v2.29, owner: "fix the lane dashes and faraway people")
- Dashes are 8 m on, 8 m off (lon bit 23; was 4 m). They broke into dots because a line at lateral distance X moves X/2.5 px sideways per screen row (double that for near row pairs), more than its own width.
- Near rows past `FRINGE_Z` (12 m, render.c) are drawn with `lanes` 3: their zone tables have fringe codes 0xF6 + 2k + shade (`NZ_FRW`, nmzones.h; k = 1/8 m bins from the line) on both sides of a lane divider. `.Lfringe` (nmrun.s; C reference `nm_seg_px`) paints the pixel when the row's lat step (`RS_A` + column x `RS_B`) reaches the line. Closer rows (`lanes` 2) use the plain table: fringe there cost 5%. Mid rows (28-40 m) have a 7-bin divider instead.
- zones.bin now has 4 tables per shadow variant; variant 0's row holds the unshaded avenue and highway fringe tables. `EXTRA_CF=-DNM_C` drive dumps are identical.
- Far people (make_assets.py `far_frame`, `outline_out`, `PED_FAR=0` for the old ones): the block used past 13 m is resampled 0.060 -> 0.080 m/px with area weights, and its outline is drawn outside the silhouette (inside, it covered most of a 4-8 px body). Near people, cars and props keep the inside outline the owner chose. The palette is fitted before this step, so no other art changes.
- Bench: 25.77 fps, downtown 25.60 (v2.28 26.04 / 26.19); busy cycles downtown 606k -> 613k, nearly all of it the fringe. IWRAM `__bss_end` 0x7624, deepest stack in three 40-minute soaks 0x788C.

## Sharper walls, on-foot combat (v2.28, owner: "feels really low-res", "make on-foot combat feel better")
- Haze: one fog level per wall column (`FOG_CHECKER` 0, render.c; 1 brings the old checkerboard back).
- Wall textures: one bank of texel *pairs* (both pixels of a halfword) with horizontal levels 0..3 as well as the vertical mips. `make_photo_textures.py` writes `tex_cols[shape][mip * 4 + level][x]`; the close bank is mip 0. Level 1 has a pair starting at every pixel. The level comes from the u step over 4 columns (10/22/44); the C reference is `tex_column` / `tex_run`. This replaces what the v2.4 and v2.9 notes say about banks and mip choice.
- `WALL_FLAT` 24: flat hazy walls from 115 m. 16 (77 m) is +0.6 fps downtown, 32 (143 m) is -0.4.
- `make_pack.py` fills the checkerboard shadows of people, trees and props (effects are left alone). `FX_BEAM` is stacked hoops; `FX_TSMOKE` solid clumps.
- Combat (game.c): `lock_i` = the target, kept while `pl.aim_t > 0` (`fighting()`); `update_lock`, `pick_targets` (attackers score 8 m nearer and count all round within 22 m), `punch`, `Ped.stun` (reeling; drawn as a 45 degree tumble frame), `jolt` (camera kick), strafing in `walk`, shoulder camera in `follow_on_foot`, sidestep in `ped_shoot_at_player`. The trigger needs a press made in play (`trig`), so a held menu button never fires.
- `blit_outline` draws the ring from the packed column bounds before the sprite (23k cycles, was 218k plus the sky cache).
- Gun voices (sound.c): fades and pitch step every 4 samples; loudness checked against the old mixer with `sfx_wav`.
- The build.sh crash guard now looks at word-aligned literals only: a picture's bytes spelled 0x04000800 at an odd address. Checked that a real reference still fails the build.
- Test build: `EXTRA_CF="-DDEBUG_SHOP=3 -DDEBUG_FIGHT=1 -DDEBUG_GUNS=2"` always keeps two armed guards around you (2 = passers-by).
- When render.c changes, rebuild the PC tests and check they compiled: an old `build/mt` happily prints PASS.
- Bench: 26.04 fps, downtown 26.19 (v2.27 26.14 / 26.42). Scripted gunfight 21.8 -> 24.2. IWRAM `__bss_end` 0x75A8, deepest stack in three 40-minute soaks 0x788C.

## Police chases (v2.27)
- `nav_routes` (gen_map.py) writes blob section `nav_next`: 4 bits per (from, to) junction pair = which link of `from` starts the quickest way (212 KB; `nm_nnext`, `nav_link`). A junction may have at most 14 links.
- `update_police` (patrol cars and `AI_RIVAL` hunters): every 8 frames each car picks `c->road` = 1 (over 45 m away, searching, or `drive_clear` finds something in the way: follow the network with `hunt_join` / `hunt_advance`) or 0 (straight at the target). `hunt_e` is the target's road edge, shared by all chasing cars and renewed every 8 frames. Chasing cars drive down the middle (`nav_target`).
- Losing them: `cop_sees_you` (12 m, or 45 m with no building between, 35 m at one star) resets `wanted_cool` and `lost_t`. After `LOST_T` (1.5 s) cars head for `seen_x/seen_y` at up to 18 m/s and wander from there; after 3 s no new cars spawn. `lost_t` does not restart when a star drops (when it did, new cars were sent straight at you and nobody ever got away).
- `spawn_police` reuses slots of chasing cars over 115 m away and out of view, and of empty cars or wrecks over 60 m away and out of view. Top speed 24/27/30/33 m/s at 1/2/3/4+ stars.
- `tools/chase_test.c [runs] [stars]` (host): bot drives; prints cars within 40/80 m, stuck share, arrival time and escapes. v2.26 -> v2.27 at 4 stars, 16-24 runs: within 40 m 0.62 -> about 1.2, stuck 57% -> 1%, on-foot arrival 17 -> 5 s. Escapes with the bot's own crimes ignored: 21, 16, 10 and 10 of 24 at 1 to 4 stars.
- Light bar: `SPR_LIGHT` + 4 red / + 5 blue in `lamp_dot`, placed on the painted bar (0.3 m behind the middle, roof height - 3 units). `FX_SIREN` is no longer drawn (its frame numbers hold blood since v3.6). The blue is sprite palette entry 31 (`BEACON_BLUE`): check it if the sprite palette is ever refitted.
- Cost: standard drive unchanged. `-DDEBUG_WANTED=5` drive, frames 313-520: 23.42 -> 22.28 fps (`update_police` itself is about 8k cycles a frame). IWRAM `__bss_end` 0x76D4, deepest stack in three 40-minute soaks 0x788C. Soak scripts can get stuck in a 60 fps menu: check the average fps, near 60 means it tested nothing.

## Walls, boom, shots, scenes (v2.26)
- `player_wall` (game.c, called from `move_car` for the player's car only): scrape friction is at most `WALL_MU`/256 of the push into the wall (it was 1/6 of the speed per contact step); under 63 degrees the heading swings along the wall at `WALL_TURN`. `tools/wall_test.c` prints speed kept, end angle and distance for 7 angles x 3 speeds on long building faces. `-DWALL_TURN=0 -DWALL_MU=20000` is close to the old behaviour.
- `cam_can_back`: when the boom would fold below `want - 2 m` (car) or `want - 1.5 m` (foot), the camera may stand inside the building behind the player (faces are never drawn from behind) or over water and rails, unless another building lies between.
- `wall_between(ax, ay, bx, by)`: exact segment against building quads (separating axes; rails don't count). Used by auto-aim (people, cars, rockets), `S_CHASE` shooters and `street_copchase`; a shooter whose cool-down is over and has no line keeps running. Checked against point sampling on 19,892 random lines.
- `bullet_impact`: spark (`flashes`) and dust (`puff[]`, shared with tyre smoke; `add_puff`) where a miss lands.
- Dialogue: `dlg_t` types 55 letters/s into `g_hud.dlg_show`; `g_hud.dlg_all` (set under gbaprof `FIXDT`) shows whole pages at once and turns the pan off, so the benchmark key scripts still work. The two-shot now looks along `look`, not the chase camera's heading.
- The repo to work in and push to is kodabork/gameboy-theft-auto (not the codex one).

## Traffic driving (v2.25, owner: "play great")
- Measured with temporary host counters over 32 seeded random drives (seeds 500-531, 9000 frames). Traffic-vs-traffic and traffic-vs-parked contacts above 3 m/s: 1445 -> 335. Mean nearby traffic speed 5.19 -> 4.36 m/s, time stopped 23.6% -> 29.5%. v2.24 flowed faster partly because stopped cars drove through whatever blocked them after the 50-frame wait.
- Causes found:
  - after the wait (`wait < 0`) `obstacle_ahead` was skipped, so cars rammed queues and parked cars at full speed;
  - parked cars sit `w - 1.2 m` from the road centre, which overlaps narrow-street lanes and avenue outer lanes;
  - the obstacle test used centre points in a fixed ±1.5 m band, so angled (turning or crossing) cars were missed;
  - followers braked at 12 m/s^2 behind leaders braking at 18 for people.
- `obstacle_ahead(self, c, shift, lead)`: the fast loop (`.fast3`) box-filters cars within 16 m; `obs_one` (ROM) decides for each one:
  - a parked car (`AI_NONE`, speed 0) on our right, from 18 m ahead until 5 m behind: `*shift` = how far left to go (1 = hold the line) when it is 1.6 m or less;
  - otherwise only cars 0-11 m ahead count;
  - crossing cars are predicted 0.75 s ahead;
  - the band is our half width + the other car's half extent at its angle (+0.2 m), used only when angled over 15 degrees (parallel stays 1.5 m, or parked cars would block);
  - a car going our way at over 1 m/s sets `*lead` (follow: 0 under a 2 m gap, ramped to 5 m, then its speed + (gap - 5 m)/s) instead of blocking.
- `update_traffic`: `nav_aim` (steer 6 m ahead along the lane, `shift` left of the car's current line) at up to 5 m/s while passing; a block caps the target at 0, or at 1.5 m/s creep after the wait (never full speed); brakes at 18 m/s^2 while blocked or `pstop`.
- Tried and dropped:
  - a junction give-way rule (nearer car first): crashes 248 vs 255 without it, more stopping;
  - requiring the oncoming side clear before pulling out: more stopping, few fewer crashes;
  - see-through (checkerboard) scenery over the player: thin trunks looked glitchy, about 1% slower when parked by trees.
- `.fast3` (GAP3) was full: `radar_compass` moved to `.fast0`.

## Pedestrians and traffic (v2.24, owner: "play great")
- `ped_nav_target` (game.c): at a bend inside an edge (not its first or last point) the sidewalk point is on the bisector, offset `(n1 + n2) / (1 + u1.u2)` x `PED_SIDE` (at most 2x on the outside of a hairpin). It used the incoming piece's normal only, so on the inside of a sharp bend (edge 1082, 110 degrees) the target lay in the next stretch of road and walkers crossed it diagonally.
- `ped_ahead`: look `M(6)` + 0.8 s of travel (was 5 m + 0.62 s), walkers predicted 2 s ahead (`M(2.8)`, runners still 1 s); `update_traffic` brakes at 18 m/s^2 while `pstop` (12 otherwise).
- Measured with host counters (8-16 seeded random drives, 9000 frames; counters were temporary): calm-traffic kills (`ai == AI_TRAFFIC`, not fleeing, not police) 18 -> 7 over 16 drives (seeds 500-515; all kills 57 -> 52); the rest are mostly cars shoved by collisions or walkers turning to cross right in front of a car. Mean nearby traffic speed and the share of cars stopped for people were unchanged within noise. Walkers on mid-block asphalt (a census in `game_debug`, temporary) dropped to the odd one rejoining after fleeing.

## Shop screens and glint fix (v2.23)
- hud.c shop screen: room, dancers, bouncer, clerk and counter layer are composited into render.c's `ol_buf` (free on 2D screens) when `shop_key` (shop | pose << 4 | club frame << 8) changes, then `copy_screen` (DMA3) copies it each frame; the menu and text go on top. `shop_key` is reset at the top of `hud_draw` whenever the shop is shut, the booth is up or a minigame runs (golf and the city reuse `ol_buf`). Shops 20 -> 60 fps, picture identical.
- render.c `render_shows_ground(px, y)` (ROM Thumb): the pixel is at or below `ytop` and not covered by the column's nearest wall (`WALL_Z` vs `recip_z[row_z[y]]`, `WALL_TOP`). `water_glints` requires it: building glass and signs share the water palette entries. Note `col_ymax` is not the sky's bottom after rendering (160 in open columns).
- Other 2D screens measured: pause menu 30, garage 30-60, map 30 (v2.22). Busy streets at about 20 fps remain the slowest gameplay.

## Map speed and soak tests (v2.22, owner: "ready for public consumption")
- hud.c `map_draw`: `MapSig map_sig[2]` remembers the view each video page last drew (fb, cx, cy, upp, player x, y, heading, arrow position). Unchanged: skip the base map, shop icons, arrow, north marker and legend boxes (job markers blink and OBJ text are redone every frame). Panned by whole pixels at the same zoom (k even): `map_shift` slides the page's map area, `map_fill` (any rectangle of rows and pixel pairs) draws the uncovered strips plus the area under the north marker and an edge-clamped arrow; the overlays are drawn again on top. Same sampling grid, so the result equals a full redraw (checked over 157 frames of panning, zooming and re-centring with `-DMAP_NOSLIDE=1` as the reference, 0 differences). `map_forget` (top of `hud_draw` while the map is shut) invalidates both pages.
- `map_fill` (NEWMAP): per-column byte offset and nibble shift tables (`coff`, `csh`), `map_lutw[256]` (a radar byte to both palette entries), and the on-map column run found once, so the inner loop has no bounds checks. Map: 6.7 -> 30 fps static, 6.7 -> about 30 panning (full redraws, e.g. a zoom, take 4-5 VBlanks).
- `map_to_screen` uses floor division (icons left of or above the centre were one pixel off and broke the sliding).
- Soak test: scratchpad `soakscript.py seed frames` (random play with pause/unpause), run with `STACK=1 CHECK_FLIPS=1 CHECK_GAPS=1 gp rom 2400 script`; read the per-second fps for slow stretches (the map was found this way). Deepest stack seen 0x7888 (`__bss_end` 0x7698).

## Trees and night glow (v2.21)
- `tools/tree_light.py` (build.sh runs it after append_fx.py, on a fresh `build/assets.bin` only: running it twice would relight twice): relights `TREE` and `PROP_STREETTREE` in place. Canopy = rows wider than max(6, w/6); per pixel it keeps the leaf texture (brightness over a 5x5 mean, ^1.6) and sets a green from dark (0.06, 0.12, 0.05) to lit (0.27, 0.52, 0.22) by height and sun side (right); brighter green on sunlit clumps (yellow-greens matched to orange in this palette); trunks grey-brown, lit on one side; the outline ring kept (trunk rims at 0.6). Matched to the existing sprite palette (sqrt-RGB, 2x2 dither 0.04). `TREE_GAIN` scales the light.
- world.c `palette_tod`: at night the lowest sky bands (gl = i - 7 for slots 8..13, 4 for the cloud shade, 2 for the lit cloud) get r += 3 gl^2, g += 1.25 gl^2, b -= gl^2 / 2 before the day/dusk blend: a sodium city glow over the skyline and on the cloud bases. Preview: scratchpad `palt minute > pal.bin`, then `skyprev.py`.

## Player sprite, clouds, fuzz (v2.20; owner: "people up close and sky", "retail ready")
- make_assets.py `shrink` (`PLAYER_DS`, default 2): the player block (rendered at 0.016 m/px, from when the near camera showed the player at ~100 px; the foot cameras now show ~45 px) is averaged 2x2 by coverage into 0.032 m frames (upx doubled) after the render cache and before the outlines. `frames_pal` is taken before the shrink, so the sprite palette and all 2D art stay byte-identical. ROM 29.98 -> 28.85 MB. `PLAYER_DS=1` restores the old frames.
- Other people's near/far switch stays at 13 m: far frames at 8-13 m were tried and looked blockier than the point-sampled near frames.
- gen_tables.py `cumulus()`: puffy clouds (rows of overlapping ellipse puffs plus top tufts, lit 6 / shaded 7 by the puff normal, a blue-grey underside, a lighter-sky rim on sunlit tops), same placement RNG ranges as the old ones (`OLD_CLOUDS=1`). Sky cost proxy (scratchpad `skycost.py`: mean `sky_common` prefix and `skyturn` reuse) kept equal: 22.9 / 23.6 vs 23.0 / 23.3. Preview: scratchpad `skyprev.py tables.c pal.bin out.png x0 w`.
- Fuzz: scratchpad `fuzz.py seed n` runs the ASan/UBSan host build (`hfz`) on random key scripts with mission, shop, gun, fire and clock debug keys. Found: `enter_exit` nearest-car `dx*dx+dy*dy` overflow for cars over 2.9 km away (box test added); `game_debug_mission` accepted m = NMISSIONS (host only, now rejected). 800 runs clean after.

## Sun glints (v2.19)
- `water_glints` (gba_main.c, ROM): OAM 120..125 (free: text uses 24..119, the portrait 127), tiles 153 (small) and 154 (star), OBJ palette 0 (1 white, 4 pale). Each frame a free slot tries 4 random screen points (not under the radar) on the page just drawn; a water pixel (`8 + MAT_WATER * 8` + 0..7) starts a glint: a random 0-7 frame delay, then small, star, small (6 frames). Only by day (07:00-18:30), in the 3D view, driving or on foot without the foot pitch, and never on hidden-HUD screens. Cost within bench noise.

## Prettier (v2.13; the owner rejected a narrower field of view)
- `palette_grade` (world.c, ROM, once at boot on `day_pal`, GBA and PC builds): saturation x1.15, contrast x1.06, warm highlights / cool shadows (r +6%, g +2.1%, b -4.8% of luminance - mid); entries 252-255 untouched. `-DPAL_GRADE=0` turns it off. Previews: scratchpad `mk/grade.py` (looks A/B/C; B was chosen).
- make_photo_textures.py `WALL_AO`: ground-floor tiles get up to 38% darker over their bottom 6 texels (12 in the close bank).
- Looked at and left: mip sharpening (no visible gain), water palette cycling (two shades in 2 m cells would flash), checkerboard car shadows (true translucent shadows need a read-modify-write in the sprite column loops).

## Trades for speed (v2.7, owner allowed tiny trade-offs)
- Flat hazy walls (`wall_fog` bit 0, render.c) from fog level 24 (about 115 m) instead of 40 (171 m): 603289 -> 593743 busy cycles (frames 313-520, -1.6%). Level 32 (143 m) gave -0.65%.
- Measured and dropped: walkers behind the camera at half rate (-0.17%, and it changes the bench drive); the radar is already built in quarters over 4 frames; the mixer already runs at 10.5 kHz; drawing mid-distance walls in 4-pixel columns would save under 2% (per-column set-up only; copying a column costs about as much per row as texturing it).
- On foot (DEBUG_SHOP=3, leave the shop, walk) the game averages 473k busy cycles (about 35 fps); driving downtown (frames 313-520) is the slow case.

## Smoother mid streets (v2.6)
- Mid rows (lanes 1, z 448..640) are single rows of 2-pixel columns. nmzones.h flags (bit 7) a level-1 bin next to an edge between two plain colours (`NM_SOFT1` leaves asphalt/gutter and kerb/sidewalk out); the row loops test `cmp #0x80` instead of `#0xF0` (same cost) and go to `.Ldet1e` / `.Ldet1o` (even/odd column: which half of r6 is this column's fog), which sample lat -+ dlat/4 and store both pixels as one halfword. C reference: `nm_run` (shift 17 for lanes 1). Cost 601539 -> 603289 (+0.3%).
- Tried and dropped: near-row dash edges (codes 0xF6..0xF9 through `.Lspecial`, dash phase per sample): +1.3% at a 1-subcell band, +4.1% at 3, barely visible.

## Smoother near streets (v2.5)
- Near ground rows (z < 448) are pairs: one sample per 2x2 pixel block. road_detail flags (bit 7) every subcell within `NM_DW` (3/32 m) of an edge between two plain colours (nmzones.h; `NM_SOFT_EDGE` leaves asphalt/gutter and kerb/sidewalk out: low contrast, and they cost the most). For a flagged pair the ground routine samples both pixels of this row and both of the row below. Samples that land on a special code (>= 0xF0) take the pixel above / the centre colour. The C reference is `nm_run`.
- Cost (bench busy cycles, frames 313-520): 585399 -> 601539 (+2.8%). Band 1 subcell: +1.9%; 3 subcells with every edge: +4.3%.

## Sharper walls and signs (v2.4)
- Wall texels: the 20 texel/m close bank (make_photo_textures.py `close_bank`, after `TEX_BYTES`) is used whenever a fog-0 wall is magnified (`dvt < 1` texel a row; it was `< 1/2`). The C reference is `texcol1_c` (HOST). Cost about 1% (bench busy cycles 579541 -> 585399 over frames 313-520). Moving `ped_move`/`step_cars` to ARM in IWRAM to pay it back was slower: VRAM Thumb already runs at IWRAM speed.
- Signs: `signs.S2` lets the sign functions draw at 2x with their 10 texel/m coordinates (`put` renders the text itself at 2x); `signed()` draws each sign into the close tile too, and the close bank takes sign pixels straight from that drawing (`sign_masks2`, neon colours by the same rule). The 10 texel/m bank and the palette are unchanged, so only the close bank part of textures.bin changes.

## Outlines, street shadows and crosswalks (v2.2)
- Outlines: `make_assets.py` `outline_frame` (`SPR_OUTLINE`, darkness `OUTLINE_CAR` 0.15, `OUTLINE_PED` 0.18, `OUTLINE_SETS`; the palette is fitted to the un-outlined frames), `append_props.py` `K_OUT` (`OUTLINE_PROP`).
- Shadows: `gen_map.py` `street_details` ray-marches each segment against a building height raster (`SUN_DIR` (0.6,-0.8), `SUN_TAN` 1.5) and stores a shaded lateral range (1 m steps, up to the sidewalk's outer edge). Unique (class, lo, hi) are variants (`zvar` section, `NM_N_ZVAR`); `tools/make_zones.c` (shares `src/nmzones.h` with render.c) builds shaded copies of the zone tables, each only `NM_ZR` either side of the centre line, into `build/newmap/zones.bin` (`nm_zones`, ROM). The palette is full, so shade = a darker existing entry (`nm_shadow[]`); trim was made cooler for it. Junction cells in shadow use the junction word with trim (`JSHADE`).
- **No crosswalks (owner, v2.3).** Their code was removed in v3.6 (git history up to v3.5 has it). The 16 m end pieces of roads are still split off, so segment numbering and random placement stay as they were.
- Build needs clang 20 (clang 18 overflows the VRAM gaps).
- VRAM GAP3 (gba.ld, 0x06017000, 4 KB): the portrait's OBJ tiles 384..511 hold `.fast3` code while portraits are off (`PORTRAIT_TILES` 0 in gba_main.c skips the portrait upload). It holds `car_think`, `update_traffic`, `obstacle_ahead`, `ped_ahead`, `pk_near`. Turning portraits back on needs that code moved first. GAP3 is in the upper VRAM bank with GAP1/GAP2: no direct calls into GAP0 (build.sh checks).
- Measuring: frames are quantised to whole refreshes, so compare mean busy cycles (`WAITPC` = the `while (flip_req)` loop in main; `PROF_MIN_VBLANKS=3` profiles only slow frames). On the standard drive the driving part (frames 313-520) needs about 614k cycles a frame; 30 fps there needs 561k.

## Ideas not done yet
- Boats (the yacht model exists; needs water driving).
- Car jumps on hills (owner asked to list it, not build yet): vertical speed, leave the ground when a crest drops faster than gravity, no steering in the air, bounce and capped damage on landing, a ground shadow under the car (`Sprite.h` is already height over the sprite's own ground). Player car first; maybe a few steeper crests on purpose.
- More performance work: walls (`band`/`vspan`) and sprite blits are now the largest costs.
- A finer ground texture (0.5 m texels look stair-stepped close up).
