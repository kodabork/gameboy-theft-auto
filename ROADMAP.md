# Roadmap

## Gameplay priorities

Test 13 revises the street cast, airborne and resting poses, and on-foot camera.
Test 14 centers the player. Check the higher view near walls, foot contact on slopes, and clothing contrast
at night on hardware. The golfer has a separate model.

Test 10 added vehicle customization and three camera distances. Verify tuning,
six-bay transfers and camera settings on hardware. Check wheel and wing placement
across the fleet and look for camera clipping on hills with tall vehicles.

## Driving performance and release

Target 30 FPS with a 23 FPS minimum during driving, including hills and turns.
The owner requested a retail build for hardware playtesting after this visual
pass. Verify startup, game saves, timing, sound and the gauges on a physical
GBA before publishing a release.

The waterfront build uses the complete sprite set. A fixed-clock emulator
replayed the same inputs as 72a7548. The city run uses the unmodified retail
ROM. Other routes change only the starting location. Long frames took at
least four display refreshes.

| Driving section | Frames | Previous FPS | Current FPS | Long frames before → after |
|---|---:|---:|---:|---:|
| City | 96 | 20.70 | 21.00 | 2 → 1 |
| Heights | 76 | 21.62 | 21.93 | 0 → 0 |
| Cliffside | 76 | 23.89 | 24.15 | 0 → 0 |
| Gull Island | 186 | 21.57 | 21.83 | 10 → 9 |
| Heights bend | 166 | 20.87 | 21.14 | 1 → 1 |
| Combined | 600 | 21.50 | 21.77 | 13 → 11 |

Position, heading and speed matched for all 600 driving frames. Repeating
the visual pass with the previous sprite set gave the same route averages.
The three code regions in video memory stayed unchanged. The retail ROM
is 29,299,972 bytes. An emulator smoke test saved a game, restarted with
the resulting SRAM and loaded it through Continue.

The 14 sky steps share palette slots with unused near brick and shaded
silver variants. Keep these slots out of the facade quantizer and road
markings. Local OBJ tiles 136–152 hold the health and condition gauges
and the car icon. They update only when their values or visibility change.

The profiler models a single cycle for Thumb fetches in video memory. Verify
the gain on hardware, especially under heavy sprite load. Compare against
a build with `-DNO_VRAM_CODE` in EXTRA_CF to isolate video bus contention.
Keep the two page gaps and OBJ tiles 260–383 reserved when changing HUD art.

Gull Island accounts for nine of the eleven long frames. Profile wall texture
sampling and sprite drawing there, then retest the Heights bend. With a matching Gull Island benchmark build,
check the code regions and profile only the long frames using these commands.

```sh
ROUTE=gull CHECK_GAPS=1 FRAME_HASH=1 PROF=build/gull.prof PROF_MIN_VBLANKS=4 tools/bench.sh > build/gull.trace
python3 tools/profsym.py build/steelharbor.elf build/gull.prof
```

## Later gameplay work

The next gameplay priority is repeatable side jobs, starting with fares
or deliveries that give players a reason to visit the outer islands.

Follow with combat feedback, map waypoints, a dedicated
golf pass, more street activity, weather, boats and collectibles.

## Codex preview

- Target 30 fps with a minimum of 23 while preserving image quality. The matched
  preview-art drive improved from 18.23 fps in Test 03 to 19.23 fps in Test 06. Recheck with the full sprite
  build and verify boot, saves, play and timing on a physical GBA before tagging v2.2.
- Check all viewing angles in motion for the 39 cars. Test 05 includes a first pass on the R8 and Raptor lamps, paint and wheels.
- Playtest the new golf swing, course views, ball flight and putting across all nine holes.
  Next golf pass should check how well slopes and putting distances read on a GBA screen.
  Playtest the bowling guide and dance timing on hardware. Improve combat feedback and city visuals.
- Investigate pedestrian respawn away from the start. The isolated timeout and retry
  test restored all 52 slots. Check Gull Island's shallow junction. Test 08 added six outer
  venues. Industrial and Brookside still need street activity between destinations.
- Keep hill jumps on the ideas list only.

## Historical notes

The budgets and priorities below describe earlier builds.

## Where we stand (v0.30)
| Budget | Used | Limit | Notes |
|---|---|---|---|
| ROM | about 20.3 MB | 32 MB (GBA maximum) | Sprites are about 15 MB of it. |
| Terrain map | 4.6 MB | | 1424 x 1424 cells at 1 m: material and road bytes, plus the radar map. |
| IWRAM | `__bss_end` 0x73AC | about 0x7400 | Almost full. New per-frame state goes in EWRAM. |
| EWRAM | about 150 KB | 256 KB | `g_world` (up to 1600 buildings), props, lamps, roof props. |
| Frame rate | 19.2 fps on `tools/bench.sh` | | Walls, ground and sprite blits are about half the frame. |

## Done
- **Bigger map (v0.30):** 20 x 20 blocks of 64 m (1.3 km), six districts, river and island channel.
  Everything per-frame is bucketed by block (buildings, props, lamps, park trees, roof props), so
  the cost depends only on what is near the camera.

- **Shops and robberies (v0.31):** 23 walk-in shops (gun shop, corner store, pawn shop, car showroom) with
  pre-rendered interiors and clerks (`tools/make_interiors.py`), buy menus, and free-roam hold-ups.
  Later: clothes shop, respray, food stands, and shop-based story missions.

- **Bowling and pool (v0.32):** `src/minigames.c` (bowling with pin physics and a pin cam, 8-ball with a
  CPU hustler), art from `tools/make_interiors.py` into `src/minigame_art.c`. Venues use the shop doors.

- **The full story (v0.33):** 40 missions in four acts on a scripted mission engine (`src/story_acts.h`).
  District locks were not added: every district is open from the start.

- **Street crime (v0.34):** muggings, fights and carjackings near the player; cops chase, arrest or shoot,
  patrol cars run down carjackers; killing a criminal pays a vigilante reward.

## Next up (owner's requests)
Nothing queued. Pick from the extras below, or ask for something new.

## Recommended extras (small ROM cost, little or no frame-rate cost)
- **Side jobs with vehicles we already have:** taxi fares, ambulance runs, police vigilante, and car-thief export lists. No new art; mostly mission logic.
- **Safehouses and garages:** save points across the bigger map, and keep a stolen car in a garage. Logic only.
- **Day/night cycle:** done with palette fades (the whole screen is one 256-colour palette), so it costs almost nothing per frame. Street lamps already exist. Light-up windows at night can come from the same palette trick.
- **Wanted levels 1-5:** roadblocks (parked police cars), and more aggressive police at high levels. Uses the existing police car, van and box truck art.
- **Hidden packages / collectibles** (100 across the city, rewards at milestones), **unique stunt jumps**, a **stats screen** and **in-game achievements**. All tiny.
- **More radio:** done in v0.35 (ten stations with verse/chorus songs). Still open: scrolling DJ/advert text when you tune in, a second song per station.
- **Phone calls / pager messages** that start missions and keep the story going between cutscenes. Text only.
- **Money sinks and progress:** buy properties that pay a little income and unlock safehouses.
- **More car variety by recolouring:** a new paint scheme for an existing model is cheap if done as palette variants. A brand-new car model costs ROM for every angle, so only add a few of those.
- **Boats on the coast:** the yacht model already exists. Needs water driving physics and docks.
- **Armour pickups and a melee punch for fists:** fists can't hit anything today. That needs a punch animation, about 9 directions x 3 frames for the player only.

## Things to avoid (they would hurt the frame rate)
- More people or cars on screen at once than today. Each extra sprite costs blit time.
- Transparency or blending effects over the 3D view (Mode 4 has no cheap per-pixel blending).
- Full-screen weather that draws over every pixel. Light rain as a handful of HUD sprites (OBJ layer) would be fine.
- Building interiors as real 3D spaces. Shops use a separate 2D interior screen instead.
- Taller or much denser buildings everywhere. Wall drawing is already the biggest per-frame cost.
- Female ped models are fine for ROM (a new ped set is about 1 MB with near and far frames), but keep the total number of sets in check.
