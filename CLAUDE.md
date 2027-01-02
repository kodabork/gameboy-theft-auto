# GTA (Gameboy Theft Auto): New York

Original open-city game for the Game Boy Advance in the style of GTA: a pseudo-3D city, cars, peds, police, missions,
cutscenes. The owner (GitHub: kodabork) is **not a coder**. Do all git, build and testing work for them, explain results
in plain language, and hand them a ROM they can play. The game is free, for fun, and goes on carts for friends.

**This file holds only rules and the present state; keep it under about 20 KB.** How each part works, what was tried and
dropped, and all measurements are in `docs/notes/history.md` (by version; the newest wins). **Before changing a part,
grep its name there.** New findings go there; only what every session must know goes here.

## Hard rules
- **Crash guard: stock memory timing.** Real GBAs crashed after 15-20 minutes with fast EWRAM. 0x04000800 is never
  written, `WAITCNT` stays 0x4317. gba_main.c and build.sh check it: never loosen them. If data happens to spell
  0x04000800, shift the data. (`-DALLOW_FAST_MEMORY` is for hardware tests only, never a ROM for the owner.)
- **Never commit ROMs** (`*.gba`), ours or commercial. **Keep the repo private** (trademarks).
- **ROM below 32,000,000 bytes, with room free for additions** (tools/fixrom.py enforces it).
- **30 fps with steady timing, without losing any visual fidelity.** Never by shorter draw distance, lower detail or
  resolution, fewer people, cars or props. Measure normal driving AND a five-star chase, late frames AND rhythm breaks.
- **Owner's wishes below are final.** Don't undo them, and don't redesign what wasn't asked about.
- Work and push only in kodabork/gameboy-theft-auto (not the codex repo).
- Commit messages end with a `Co-Authored-By` trailer for the model in use. Each release: version bump and "What's new"
  on top of `README.md`, `ROADMAP.md`, notes in `docs/notes/history.md`.
- **Licences:** art, music and sound are CC0, CC BY or CC BY-NC only. Every `CREDITS.md`, the font licence in
  `art/fonts`, and the artists', musicians', recordists' and motion capture names in the end credits must stay.
- No sexual content: the clubs are normal dancing in sporty two-piece swimsuits (owner, v3.20); nothing more explicit, leave them out of
  videos and screenshots.

## What the owner decided
**Look**
- Title logo is the owner's own art (`art/title_logo.png`): don't redesign. Portraits stay off (`SHOW_PORTRAITS 0`);
  never generate faces.
- All cars look like one set: same windows, light, highlights, little noise. No separate finishing for a group. Toy-like
  low-poly cars were rejected. Don't add more real-car shapes on your own; garage names are made up, never show `name`.
- Cars are seen at angle B (`tools/car_camera.py`): not "on their rear wheels", not lower.
- No black outlines, no water shimmer, no sidewalk paving lines, no crosswalks, no street clutter, no narrower view, no
  adaptive detail, no wet-road shimmer. Keep edge smoothing, colour grade, walls softened (`WALL_SOFT` .8).
- Shop signs are one drawing: they must never shift or switch. At most 6 letters, and a `signs.BOARDS` entry.
- No pixel text anywhere: headings by `headfont.py`, small text by `textfont.py`.
- Blood as in v3.6.1, not more. Muzzle flash small, dull, not orange. Nights as light as in v3.16.
- GROUND_LIGHTS (beams, light pools) stay off.

**Niko and people**
- Standing body and legs stay as they were (no crouch, no wide stance); the rocket launcher hold stays. Long guns in the
  right shoulder; from behind he aims nearly straight ahead, rifle and shotgun a little lower.
- Run: no bulging knees or elbows, hardly any side sway from behind. Lean grows with speed only in views from behind;
  side views stay as before ("too Naruto").
- With a gun up his legs step the way he goes and the upper body moves with the steps, not stiff (v3.17).
- Auto-aim takes only targets on the screen and never snaps him round (v3.17).
- People never dive or jump away from cars.
- Crosshair: a + with a gap, nothing else; flies to an auto-aim target, fixed in the middle in free aim. The glide into
  free aim is smooth but quick. Tap R = car, hold R = free aim.

**Sound:** everything is a recording. No synthesised tones, beeps or test tones, nothing repetitive. Engines: no wind
noise, whoosh or warble (the present ones are approved). Voices: no effects, radio or
  loudspeaker voices ("robot voices, get rid of those"), and every line must fit the moment it is said in.

**Play**
- Every car is left-hand drive. Niko uses the nearer door (on the right sometimes a passenger sits there too), but always gets out at the driver's.
- A crash alone never kills; a burning car can always be left in time.
- Steering changes gradually (testers: "twitchy"). Streets end only at other streets.
- Minigames are never locked. Money neither hard nor pointless; shops can be robbed. Car parts cost money; the garage
  can be seen anywhere, used only at safehouses and workshops. Saves need not stay compatible.

## Build
Toolchain: **clang 20** (older ones overflow the VRAM gaps), ld.lld, llvm-objcopy, python3 with numpy, scipy, Pillow.
```
LOGO_ROM=/path/to/a/gba/rom/you/own.gba ./build.sh     # writes build/steelharbor.gba
```
- `LOGO_ROM` supplies the Nintendo boot logo: real hardware needs it. Ask the owner for the file.
- `EXTRA_CF="-D..."` for test builds. Useful: `DEBUG_SHOP=n` (start on foot at shop n), `DEBUG_GUNS=1`, `DEBUG_FIGHT=1`,
  `DEBUG_WANTED=5`, `DEBUG_HOUR=23`, `DEBUG_RAIN`, `DEBUG_CREDITS`, `DEBUG_MINI=1`, `CAR_LAG=-1` (for comparing pictures).
- build.sh runs each generator when its inputs are newer. **Touching `tools/fleet.py`, `mh_street.py` or
  `make_assets.py` renders every person and prop again (up to an hour).** A fresh clone renders everything and needs the
  MakeHuman files (`tools/fetch_cc0.py`). `src/assets.c/.h` are committed and must match `build/assets.bin`.
- Run `make_interiors.py` only through build.sh (it needs its exports).
- Deliver `build/steelharbor.gba` as `gameboy-theft-auto.gba`.

## Layout
| File | What it holds |
|---|---|
| `src/game.c` | All game logic: player, cars, traffic, police, people, weapons, jobs, shops, save, menus, what the camera sees. |
| `src/dent.inc`, `warp.s` | Your car bends in crashes: a hidden 3D grid, the picture redrawn over it (v3.22). `tools/car_depth.py` -> `art/depth` -> `pack_dents.py` -> `build/dents.bin`. |
| `src/loose.inc` | Bumpers, doors and lids that hang after crashes: flat pieces cut from each car's own model, drawn over the bent picture (v3.22). `tools/car_parts.py` -> `art/parts` -> `pack_parts.py` -> `build/parts.bin`. |
| `src/getin.inc` | Car doors: walking there, the camera, the order of pictures (v3.18). |
| `src/speak.inc` | Who says something and when (v3.19). The lines: `art/sound/voices.txt` -> `tools/make_voices.py` (needs the recordings; its output is committed). |
| `src/render.c` | Renderer, mode 4, 120x160 logical (sprites and wall textures at 240). Its C routines are the **reference for the assembly** and draw the PC build. |
| `src/wallcol.s`, `nmrun.s`, `sprites.s`, `actors.s`, `scene.s`, `hills.s`, `mix.s` | ARM: buildings and picture unpacking, ground, sprites, moving cars and people, what is in view, hills, sound. Change C and assembly together; `_Static_assert`s pin offsets. |
| `src/collide.c`, `sound.c`, `hud.c`, `gba_main.c` | Collision; mixer control; HUD, menus, maps; main loop, page flips and frame pacing. |
| `src/minigames.c`, `golf.c` | Bowling, pool, golf. |
| `story/*.txt` -> `tools/make_story.py` | The whole story as text -> `src/story_gen.h`. |
| `tools/gen_map.py` | The map -> `build/newmap/newmap.bin`, `src/newmap_gen.h`. The old grid map (`NEWMAP=0`) no longer compiles. |
| `tools/bake_fleet.py`, `borough.py` | 69 cars: models -> `art/*/NN.npz` -> pack, garage masks, lamps. |
| `tools/car_doors.py`, `mh_getin.py`, `pack_doors.py` | Open doors and people getting in: `art/doors` -> `build/doors.bin`. |
| `tools/mh_*.py`, `near_sprites.py` | People (MakeHuman); Niko's run (`mh_run.py`), aim (`mh_aim.py`), stepping legs (`mh_legs.py`). |
| `tools/make_pack.py` .. `split_rows.py`, `pixel_pairs.py`, `zip_pack.py` | The sprite pack, in that order; the heads of the files describe the formats. |
| `tools/dance_steps.py`, `mh_dance.py`, `make_club.py` | The club's dancers: choreography, bodies, pictures -> `src/club_art.c`. |
| `tools/make_photo_textures.py`, `make_facades.py`, `signs.py` | Wall textures. |
| `tools/make_music.py`, `make_fx.py`, `make_engines.py` | Sound. |

## Traps
- Voices use their own dice (`say_rnd`): `rnd()` there changes every test drive.
- **Directions:** +x right, +y north (up) on maps; the right of heading (c, s) is (s, -c).
- **IWRAM:** stack top 0x7E00; `__bss_end` 0x75C4 and the lowest stack seen 0x7858: **free some before adding more.**
  Big arrays go to `EWRAM_BSS` (nearly full too), rare code to `.romcode`. Const tables in render, collide or sound land
  in IWRAM.
- Code also runs from gaps in VRAM (`FAST_CODE`, `.fast0`-`.fast3`): no direct calls between the two VRAM banks.
- Assembly called from Thumb returns with `bx lr`, never `pop {.., pc}`. Single bytes written to VRAM set both pixels.
- No division in hot paths, no 64-bit division at all.
- Picture numbers (below 0x4000) are all used. Extra pictures hang behind `SPR_NFRAMES`. The far pictures of Roman
  (`PED_BOHDAN`), Dee and Marta are not theirs: they hold Niko's fast runs, punches, stepping legs, moving upper bodies
  and the muzzle flash (`tools/mh_legs_numbers.py`), so those three are always drawn from their near set.
- `Sprite.mods` bits 8-10 are an outfit only for the player; for cars 11 and 12 are lamps. Mask them.
- Emulators boot and run things a GBA does not: after engine changes tell the owner what has not run on hardware.

## Testing (before every release)
- PC tests: `sh tools/test_gameplay.sh` (missions, street, driving, walls, chases and more); `tools/mission_test.c`
  (all 84 jobs, by choices), `street_test.c` (`player`, `extras`, `bays`, `venues`, `club`), ASan/UBSan fuzz with random keys.
- Playthrough bot with real buttons: `tools/playthrough.sh`, `playthrough_story.sh <seed> <choices>`. Compare builds over
  at least 5 seeds.
- `tools/gbaprof.c` is the emulator and profiler (head of the file and history.md list its switches). Soak 4 x 20 minutes
  with `STACK=1 CHECK_GAPS=1 CHECK_BEAM=1 CHECK_CODE=06017000-06018000 CHECK_SLOTS=<car_slot of that very elf>`.
- Speed: `tools/random_drives.py`, 18 seeds of normal and five-star driving. 30 fps = at most 561k cycles a frame.
- Comparing pictures of two builds: both with `-DCAR_LAG=-1`, `FRAME_HASH=1 FIXDT=819`. Prove that the test can fail.
