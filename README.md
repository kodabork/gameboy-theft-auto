<img width="240" height="160" alt="IMG_7399" src="https://github.com/user-attachments/assets/99b6684b-e9f3-46a3-b333-150bedc2cbbc" />
<img width="240" height="160" alt="IMG_7398" src="https://github.com/user-attachments/assets/d54a8f73-d073-4608-81c4-30664a551b68" />
<img width="240" height="160" alt="IMG_7397" src="https://github.com/user-attachments/assets/c5eea0b6-6f7f-46c9-b671-974d6081348c" />
<img width="240" height="160" alt="IMG_7396" src="https://github.com/user-attachments/assets/522af3f7-3da1-4c8c-b0d2-0022f46e5adf" />
<img width="240" height="160" alt="IMG_7395" src="https://github.com/user-attachments/assets/2e3719f8-3898-4a8a-91b8-9e0ddb83314d" />
<img width="240" height="160" alt="IMG_7394" src="https://github.com/user-attachments/assets/bc65ed4c-6a30-4582-81ff-fa36d3df2a27" />
<img width="240" height="160" alt="IMG_7393" src="https://github.com/user-attachments/assets/a0d86785-c137-4bb6-b0c8-bd60ff28fa4a" />

# Gameboy Theft Auto New York

An original open-city game for the Game Boy Advance, written from scratch in C and ARM assembly. Drive, walk, shoot
and talk your way through a pseudo-3D New York. The story and the look are a nod to GTA IV, but there is no
Rockstar code and there are no Rockstar assets in it.

Current version: **v3.22**. The newest changes are under [What's new](#whats-new-in-v322).

## See and hear it

Click a picture to open the video, with sound.

| The new sounds: engines, ten radio stations, guns and crashes | The new crosshair: auto-lock and free aim |
|---|---|
| [![The new sounds](docs/video/new-sounds.gif)](docs/video/new-sounds.mp4) | [![The new crosshair](docs/video/crosshair.gif)](docs/video/crosshair.mp4) |

| The voices of the street and the police, with subtitles |
|---|
| [![The voices](docs/video/voices.gif)](docs/video/voices.mp4) |

All of it is recorded from the game itself. The artists' names are at the end of the sound video and in `art/sound/CREDITS.md`.

## What's in it

- **69 cars**, from an old microbus and pickups to supercars, police cars, an ambulance and a SWAT van
- **A story of 57 chapters in six acts**, with choices that change it and more than one ending, plus **27 side jobs** in seven side stories
- **Eight districts** on islands and shores joined by bridges: Old Town, Downtown, the Heights, Industrial, Brookside, Seaside,
  the Cliffside and Gull Island
- **75 doors to walk through**: gun shops, corner stores, pawn shops, car dealers, clothes shops, workshops, clubs and
  eight safehouses. Shops can be robbed, and businesses can be bought
- **Bowling, pool, nine holes of golf and the club's dance floor**, open from the very start, also from the title screen
- Police with five wanted levels, street crime, day and night, rain, ten radio stations with real recorded songs, and 50 lost letters to find
- **People who talk:** 251 recorded lines from passers-by, drivers and police
- Three saved games

## The story

Niko Belnyk comes to New York because his cousin Roman writes of a penthouse and ten sports cars. The penthouse is a room
over a garage, the ten sports cars are a loan shark's debt, and the man who sold out Niko's unit may be in the same city.
The main story takes an estimated 8 to 10 hours, or 12 to 14 with every side story. `STORY.md` tells all of it, **with spoilers**.

## Controls
| | In a car | On foot |
|---|---|---|
| A | Gas | Punch or fire; hold to keep firing (locks on to whoever is after you, or the nearest person in front) |
| B | Brake / reverse; B + steer at speed = handbrake drift | Run (hold with a direction) |
| A + R | Handbrake (hold A, press R): the back end slides | |
| L | Nitro | Switch weapon (fists, pistol, SMG, shotgun, rifle, rockets) |
| Left / Right | Steer | Walk that way; in free aim, turn (with B: sidestep) |
| Up / Down | Change radio station | Walk that way; in free aim, forward / back |
| R | Get out (hold it while rolling to brake first; any speed if the car is burning); with A held it is the handbrake | Tap: get in the nearest car (any car). Hold: free aim |
| SELECT | Horn | |
| START | Pause menu (map, save, garage, stats, controls, options, quit) | Same |
| SELECT + START | Toggle FPS counter (off at startup) | |

Tips for new players: stop inside a big green gate to drive into a safehouse or workshop. Walk into a green light to enter
a shop. **START > MAP** shows jobs, shops and homes.

## Cars, garage and money

All 69 cars are drawn from 3D models with the same light, the same glass and the same shadows, so they look like one set. Each has
its own speed, acceleration, brakes, grip, weight and engine note. Your starter is the white 1980s liftback.

- **The garage** has six bays. You can look at it from the pause menu anywhere, but storing, fetching and changing cars only
  works at a safehouse or a workshop.
- **Parts cost money:** paint, wheels, body kits, engine stages, suspension and brakes.
- **Money** comes from jobs, races, reselling cars, letters, robberies and businesses you own. It goes on parts, homes, clothes, guns and
  a few chapters of the story that need cash.
- **Safehouses** are where you sleep, save, change clothes and use the garage.

## Options

**START > OPTIONS** has music and effects volume, a separate camera distance (Close, Medium, Far) for driving and walking,
tips and rain.

## Playing it

The ROM is 28.5 million bytes, fits a 256 Mbit (32 MB) cart and runs in emulators and on a real GBA from a flash cart. Set the save type to **32 KB SRAM**. Saves from
versions before v3.11 don't load.

The game runs at 30 frames a second. In the latest full measurements (v3.17, emulated) about 1 in 415 frames of normal driving
came late, and about 1 in 28 in five-star police chases. **SELECT + START** shows the frame rate.

## Building
Needs clang 20, ld.lld, llvm-objcopy and python3 (no devkitPro):

    LOGO_ROM=/path/to/any_gba_rom_you_own.gba ./build.sh

`LOGO_ROM` copies the boot logo into the header, which real hardware needs. mGBA boots without it.
The PC preview (writes frames as images): see `src/host_main.c`.

## Rebuilding the art
Run `python3 tools/fetch_cc0.py` to fetch the MakeHuman mesh and rig before
regenerating the street player. The build uses the simpler fallback mesh if
these files are absent. Keep `MH_PEOPLE` enabled. The player uses the poses in
`tools/sprites_people.py`, his run in `tools/mh_run.py`, clothing geometry in `tools/mh_pose.py` and fabric
shading in `tools/mh_street.py`. Run `REGEN_ASSETS=1 ./build.sh` after changes.
A cold render can take considerably longer than a cached build.

## Engine notes
- Mode 4 with page flipping. Cars, people, props and wall textures are drawn at the full 240x160
- Buildings are drawn column by column. A column stops at the nearest wall, so almost nothing is drawn twice
- The street is worked out for every row from the exact centre line of each road, so lane lines stay clean on curves
- Cars and people are pictures made from 3D models: 100 views of each car in four sizes, 9,200 pictures of people. They
  are packed and unpacked as they are needed
- The busiest jobs (walls, street, sprites, traffic, sound) are ARM assembly in fast memory. The game logic is Thumb
- The main loop plans every frame's time, so movement stays even

## License
This project is under the **PolyForm Noncommercial License 1.0.0** (see `LICENSE.md`). You may play it,
read and learn from the code, change it and share it for free. You may **not** sell it, sell
cartridges or ROMs of it, or use it in anything commercial without written permission from the
copyright holder (kodabork).
The vehicle sprites are made from CC BY 4.0 models; their creators are credited in `art/fleet/CREDITS.md` and `art/borough/CREDITS.md`.
The songs belong to their artists and are used under Creative Commons licences, some of them for non-commercial use only:
see `art/sound/CREDITS.md`.

## What's new in v3.22

- **Your car bends where you hit something.** Ram a wall and the nose folds up, get rammed from behind and the boot crumples; a side swipe dents the
  doors. Harder crashes bend deeper, and knocks add up. Behind every picture of a car there is now a hidden 3D shape of it, which the crash pushes in;
  the same detailed picture is then drawn over the bent shape, so the cars look as good as before.
- **It works on 66 of the 69 vehicles**, with paint, body kits, lit tail lamps and brake lights. The three biggest trucks are too large for
  the console's memory and stay straight.
- **A repair makes it straight again.** Saved and parked cars keep their damage.
- **Crashes leave marks:** scraped paint, a cracked rear window and broken tail lights, where the car was hit.
- **Parts tear loose:** after hard crashes bumpers hang and drag, doors are smashed open and dangle, the bonnet and the boot flap as you drive. Only
  where the car was hit, and until it is repaired. Get out and it stays a wreck.

## What's new in v3.21

- **New dances in the clubs:** three choreographed routines, a salsa, a disco number and a jazz routine with a full spin. Real steps, hips on the
  beat, arm lines that flow, and twice as smooth as before (25 pictures a second).
- **New club music:** a live funk band instead of the house track, and much quieter.
- **New look for the dancers:** toned builds with an hourglass shape, softer faces, longer hair and sports swimsuits in red, yellow and blue with black edging and crossed straps.
- **Car colours are right again.** The shaded side of the blue and white bus came out slate grey, that of the orange van brown, and the blue pickups
  were patchy. All 69 cars now keep their own colour in the shade. A garage respray on the bus leaves its white top white.
- **Engines no longer drone at top speed.** The last gear is longer, so flat out the engine settles instead of sitting at its limiter, and nitro still has
  revs to climb.
- **You can hear the radio while driving.** At full throttle the engine was twice as strong as the song; with the radio on it is now about as loud.

## What's new in v3.20

- **New dancers in the clubs, moving like real ones.** Three of them now: Rosa (salsa), Stella (the twist) and Jade (mambo). Their dances are
  motion capture recordings of real dancers, so the whole body carries the weight: hips, shoulders, knees and balance. The skirt and hair are
  simulated as cloth and swing after the movement. They dance on the beat of the music that is playing.
- **New outfits and faces:** sporty two-piece swimsuits in red (with a wrap skirt), silver, and green and gold, and faces with a smile.
- **Show camera:** pick it from the club's menu to see a dancer up close. Left and right go from one to the next.
- **The club is in MINIGAMES** on the title screen, with the show camera and the dance floor.

## What's new in v3.19

- **People talk.** Passers-by say hello as you walk past, cry out when they are hit, and shout at gunfire and crashes. Drivers
  curse when you run into them, stand in their way or take their car. There are 251 recorded lines by real people, men and women, and
  nobody repeats a line before all the others of its kind have been heard.
- **The police have lines of their own,** for the moment you are in: stop the car, hands on your head, drop the weapon (only if you hold one),
  and your rights when they arrest you.
- **Engine and siren step back a little** while somebody speaks, so you can make out the words.
- **Every car is left-hand drive.** Get in on the passenger's side and sometimes there is a passenger to pull out while the driver jumps out on
  the other side; sometimes only the driver is in it. Niko always gets out at the driver's door.

## What's new in v3.18

- **Car doors open.** Tap R at a car and Niko runs to the nearest front door, opens it, climbs in and pulls it shut. Getting out works the
  same way. All 69 cars have their own door, with its window, its trim inside and the seat behind it, in the car's own paint.
- **Drivers are pulled out.** Somebody in the car? You see them at the wheel; Niko grabs them, drags them out onto the street, and they scramble
  up and run. Police crews come out after you.
- **The camera swings beside the car** for it and glides back behind it when you drive off.
- **Changed your mind?** Push the d-pad before the door is open and Niko lets go.
- **When it has to be quick it still is:** out of a burning car, or with a wall right at the door, you are in or out at once.

## What's new in v3.17

- **Niko no longer skates while shooting.** With a gun up or fists ready his legs step the way he is going: forwards, sideways
  or backwards. His upper body moves with the steps too: shoulders and hips turn a little against each other, and he leans and
  dips with each step.
- **Auto-aim only takes what is on the screen**, and no longer spins Niko round to somebody behind him. He turns to a target
  quickly but smoothly.
- **Cars no longer turn into blue and white blobs.** A distant car that braked or had its lights on could be drawn in the colours
  of Niko's clothes.
- **The game is 2.8 MB smaller** (31.25 -> 28.45 million bytes) with every picture exactly the same, pixel for pixel. That leaves room for
  what comes next.

## What's new in v3.16.1
- **A new run for Niko, from motion capture of a real runner.** The faster he goes, the more he leans into it, which you see from behind.
  His knees and elbows stay in and he no longer sways or shakes his head.
- **Guns held properly:** pistol, SMG, shotgun and rifle. From behind he now aims straight ahead, and the two long guns point a little lower.
- **Muzzle flashes come out of the barrel,** whichever way he faces. They are small, pale and short.
- **Rocket launcher:** the rocket flies slower, the whoosh is louder and the explosion has a deeper thump.
- Two videos at the top of this page: the new sounds and the new crosshair.

## What's new in v3.16

- **Cars sit flat on the road.** All 69 were drawn again from an angle that matches the street. They no longer look as if they were doing a wheelie.
- **Lamps in the right shape.** Taillights, brake lights and headlights light up in each car's own lamp shape and no longer float beside it.
- **New engines.** Nine recorded engines, from a small four to a V10, a diesel and a turbo six, matched to the cars, with gear changes that take their time.
- **On foot, you run where you point.** The d-pad moves you in that direction as you see it, and the camera swings in behind you.
- **Crosshair.** With a gun, a red + flies to whoever or whatever is targeted, closes round it and kicks open with every shot.
- **Free aim.** Hold R on foot: the camera glides over your shoulder and the + stays in the middle. Left and Right turn, Up and Down walk, B with Left or Right
  sidesteps, A fires. It turns red on a person or a car. A tap on R still gets you into a car.
- **Softer buildings.** Walls are smoother and flicker less. There is no cost in speed.
- **Shop signs stay put.** A shop keeps its name, its board and its colours at every distance and angle.
- **Nights are a little lighter.**
- **Fixed:** some buildings turned blue.

## What's new in v3.15.1

- **The ROM is smaller: 31.1 million bytes instead of 32.6.** It now stays below 32 million, with about 0.9 million free for additions.
  The map, the radar and the pictures of people standing, running and aiming are packed tighter, and tables left over from the
  very first map are gone. The picture and the sound are exactly the same.

## What's new in v3.15

The sound was rebuilt from nothing. No part of the old beeps and synthesised noise is left.

- **Real music.** Every radio station plays a real recorded song by a real band: pop, house, rock, hip-hop, jazz, reggae, synthwave, punk, funk
  and Vivaldi. The title screen, the story scenes, the "job done" tune and the credits have real music too. Songs move through their
  parts in the order the band played them instead of looping one short tune (two to four minutes before a song
  starts over), and a station goes on where you left it.
- **Real effects.** Guns, explosions, crashes, glass, doors, footsteps, sirens, horns, tyres, rain and punches are recordings.
- **Real engines.** Each kind of car (small four-cylinder, V8, sports car, diesel) has its own engine, recorded at several speeds and blended
  as the revs climb.
- **Cleaner sound.** The mixer runs half as fast again as before (15.8 kHz), and loud moments are rounded off instead of crackling.
- **The musicians are in the end credits**, with the car artists.
- **The cart limit is now 32 MB (256 Mbit).** Shop rooms, minigame pictures and the golf course are packed much smaller and look exactly the same,
  which leaves about 0.9 MB free for later.

## What's new in v3.14

- **Niko runs like a person.** A new running animation, drawn from all sixteen directions: he pushes off, floats for a moment and drives his
  knee forward, his heels come up behind him, his shoulders turn against his hips, his elbows stay bent and his body rises and falls
  with every step. His feet hold the ground instead of sliding, at a longer and calmer stride. Walking and punching look as before.

## What's new in v3.13

From playing it on the real thing, and from what the first testers said.

- **Calmer steering.** At speed the wheel now turns the car a little over half as far, a tap is a small correction, and the car no longer
  snaps half as much again into a corner once its tail starts to slip. Grip fades with speed instead of changing at one point.
  Slow corners and the handbrake turn as sharply as before.
- **Softer sound.** Every effect was redone with rounder tones and less hiss. The engine purrs instead of buzzing, glides through its
  gear changes and sits lower under the music. Tyres sound like rubber, not a whistle, and guns are more thump than crack.
- **Softer music.** All ten stations and the story music have rounder notes, quieter high notes and gentler drums.
- **Garage entrances are big green gates**, as wide as a parking bay, that you can see from down the street.
- **The script was read through and about 85 lines rewritten:** who people are, what they want and how the gold, Lev and Zorya hang together
  is now said plainly.
- **The first jobs are spread over the city.** They used to start and end within a few streets of Roman's garage. Now the
  first act takes you to Downtown, the bay-side view, Brookside and Seaside, and the second act uses the whole port.
- **Garages are easy to get into.** In a car, the green gate of a safehouse or workshop now stands in the lane where you pull up.
  Stop in it and the door opens, with your car. A line of text says so when you come by.
- **On foot it works too:** walk in with your car left outside and the workshop repairs, tunes, sells or stores that car.
- **You can store and fetch your cars during a job.** Only a car that is part of the job, a police car, or having the police after
  you stops you, and the garage now says which.
- **Sixteen cars no longer look twisted from behind.** Their models stood up to 4.6 degrees askew.
- **Following somebody is fairer.** The car you follow slows down when you fall behind, so one bump or a missed turn doesn't lose it.
- The bowling pins are in full view when the ball arrives; they used to hide behind the score bar.
- Opening the map no longer shows it for a moment with the menu's words and the wrong colours.
- The game starts up from flash cart menus that hand over in an unusual state (it could stay on a blank screen).

## What's new in v3.12.1
- In the credits the car model artists now come under a heading that returns every few names, so it is clear who they are.

## What's new in v3.12
- **The big headings are in the "Price Is Right" lettering** (the real typeface, Pricedown by Ray Larabie), to match the logo: PAUSED, STATS, CONTROLS, OPTIONS, QUIT?, NEW GAME, CONTINUE, GARAGE, CUSTOMS, the title menu, the act titles, WASTED, BUSTED, MISSION PASSED and FAILED, the shops' big sums, the dance floor and the bowling and golf banners. At Game Boy size the real letters clog up, so each one was laid out by hand on the pixel grid.
- **The pixel text is gone everywhere.** Menus, conversations, messages, shops, stats, the map, the minigames and the credits now use a bold, smooth, road-sign style alphabet with proper letter widths. The clock, money, ammo and speed figures were redrawn to match, and the arrows in the menus are solid.
- A race counts down with big 3, 2, 1 figures in the heading lettering, and big titles sit in the right place when you are on foot.
- The bowling alley's own banner no longer shows through its pause menu.

## What's new in v3.11

The things a finished game has around the game itself.

- **Three saved games.** NEW GAME and CONTINUE show all three, each with its chapter, percentage, hours and money. Starting
  over an old game asks first, and so does QUIT TO TITLE. (Saves from older versions don't load.)
- **Options.** Music volume, effects volume, car camera, foot camera, tips and rain. The cameras are
  saved with your game, everything else at once for all games.
- **A CONTROLS page** in the pause menu, and ten short **tips** that appear once each, the first time you need them.
- **Music outside the radio.** A title theme, quiet music under story scenes (warm or dark, depending on who is talking), a
  short tune when you pass a job, and an end theme.
- **A real ending.** After the last chapter the credits roll over seven places in the city, from dawn to night, and end on your stats.
- **Roman's letters.** He lost 50 of them all over the city: in yards, parks, on beaches, on the golf course. Each one is $200 and
  a line from Roman. Every tenth pays much more, 10 make them show from farther away on the radar, 40 put the rest on the pause
  map, and all 50 bring $20,000 and every gun.
- **How much of the game is done,** in per cent, at the top of the stats page: story, side jobs, letters, homes, businesses and
  a win at pool and bowling.
- **Rain.** Now and then a shower of about three minutes, with a grey sky and the sound of it. Switch it off under OPTIONS.

## What's new in v3.10

Bug fixes, found by letting a test player play the whole story again and looking at every place it got stuck.

- **Traffic knots clear.** Cars that lock up across a road, above all on the Cliffside bridge, are taken away once you
  can't see them. The same goes for police cars left empty at a junction after a chase.
- **No more stray water in the streets.** By the creek there were strips of water 2 metres wide along the
  pavement and a few puddles. Stepping in one threw you 2 metres sideways. They are solid ground now, and stepping over a
  real shoreline puts you back gently.
- **Guard rails stop at the corner.** Eight rails by the creek stuck out across the pavement of the next bridge.

## What's new in v3.9

**Fewer slow frames in chases.** In 18 non-stop five-star chases (12,060 frames) 74 frames came late, down from 94, so 99.4% are on time. In normal driving it is 2 late frames, down from 4. The last slow ones come in crowded shoot-outs with several big cars right in front of the camera.

- The game no longer draws the street underneath the solid parts of cars close to you, where nobody can see it.
- Nothing you see has changed: about 76,000 frames were compared with and without the new trick.

## What's new in v3.8

**30 fps, finish line for everyday driving.** In 18 test drives (12,060 frames) only 4 frames came late. In non-stop five-star chases 99.2% of the frames are on time (v3.7: 98.4%), and the uneven moments are nearly halved again.

- A picture that is ready a hair too late is now shown at once while the screen is still blank, instead of waiting for the next refresh.
- **Important fix:** v3.7 could, very rarely, garble a car picture and crash after some minutes of play. Please replace v3.7 with this version.
- Sound effects are mixed about three times faster and sound exactly the same.
- Police cars scraping along walls cost much less work.
- The game no longer falls back to a slower steady rhythm when it does not need to.
- Nothing you see has changed: 8,636 frames were compared with v3.7.

## What's new in v3.7
Closer still to a steady 30, same picture.
- **Frames that arrive on time**, in emulator tests over 18 random drives: 99.5% in normal driving (v3.6: 98.4%) and 98.4% in five-star chases (v3.6: 94.9%). That is 29.8 and 29.6 fps; the most the screen can show is 29.9.
- **Fewer uneven steps:** 24 instead of 153 in normal driving and 314 instead of 777 in five-star chases, over about 12,000 frames each.
- **Close-up cars cost less.** Only the part of a car that is on the screen is unpacked, and unpacking is quicker.
- **Trees, street lamps, water towers and the marker light** are stored ready to draw.
- **Traffic, and the choice of which cars, people and props are in view,** now run in hand-written code too.
- **More than twice the free working memory**, which makes long sessions safer.
- **Fixed:** on crowded night streets the farthest car or rooftop was left out more often than needed.

## What's new in v3.6.1

- **A little less blood.** Bursts, splatter and pools are about a fifth smaller, stains on the ground are a shade darker, and fewer drops fly.

## What's new in v3.6
The biggest speed step so far, and more blood.
- **Close to a steady 30.** In emulator tests over 18 random drives: normal driving 28.3 -> 29.6 fps, five-star chases 24.9 -> 29.1 fps. The most the screen can show is 29.9.
- **Far fewer uneven steps:** 90% fewer in normal driving, 73% fewer in five-star chases.
- How: the code that draws buildings, streets, cars and people, and the code that moves cars and people, is now written by hand for the GBA's processor, one routine per job. The picture and the way everything behaves were checked against the old code, pixel by pixel and step by step.
- **More blood.** Running someone over or shooting them gives a burst of blood, drops that fly on the way the car or the bullet went, and splatter that stays on the ground. Someone thrown along the road leaves a trail.
- **Fixed:** a piece of guard rail right beside your car could disappear at the waterfront.
- Lane lines next to guard rails are as smooth as everywhere else.

## What's new in v3.5
More speed from places that had not been looked at before, same picture.
- **Buildings hidden behind nearer ones are skipped much earlier.** On a normal street about four out of five nearby buildings can't be seen at all, and each used to cost nearly as much preparation as a visible one.
- **Code runs from spare video memory.** All weapon icons and a second, green set of digits sat there all the time. Now only the icon you see is kept, and the digits are recoloured by the hardware. The code that places cars, people and props on the screen moved into that room, where it runs about 1.6 times as fast.
- **More free working memory** than v3.4, which makes long sessions safer.
- **Steadier rhythm** in normal driving: 11% fewer uneven steps. About the same in five-star chases.
- In emulator tests over 18 random drives: normal driving 28.0 -> 28.3 fps, five-star chases 24.5 -> 24.9 fps.

## What's new in v3.4
More speed, same picture.
- **Cars, people and street props are drawn with less preparation** per column of the screen.
- **Police chases do less checking against buildings.** Each car now remembers which buildings are close until it has moved a few metres, instead of searching the block several times a frame.
- **The console's small fast memory holds the busiest code again.** Code that hardly ever runs made room for it.
- Text on the screen costs less to show.
- **Steadier rhythm**: 22% fewer uneven steps in normal driving and 15% fewer in five-star chases.
- In emulator tests over 18 random drives: normal driving 27.8 -> 28.0 fps, five-star chases 24.4 -> 24.5 fps. Part of the time saved went into the steadier rhythm.

## What's new in v3.3
A speed release: the picture is the same, it just takes less work to draw.
- **Police chases run smoother**, above all beside trees, lamps and beams of light. The game spent over half its time on a tree close to the camera drawing the empty air around it. That is gone.
- **Sound costs half as much** in a chase. The mixer's inner loops are now written by hand. Sirens glide in slightly bigger steps, too small to hear.
- **Anything completely behind a building is skipped** before any work is done on it. That is about half of all cars, people and street props in a frame.
- **Big vehicles right beside you no longer cause short hitches.**
- The bars on screen (health, nitro, car) and the car-against-building checks are cheaper.
- **Steadier rhythm.** The game changes less often between 30 fps and its slower step: about 10% fewer uneven steps in five-star chases, 3% fewer in normal driving.
- In emulator tests over 18 random drives: normal driving 27.7 -> 27.8 fps, five-star chases 24.0 -> 24.4 fps.

## What's new in v3.2.2
- **People no longer jump out of your car's way.** They walk on as they did before v3.2.
- **People cross the street in turns.** They wait at the kerb and go together. By the big bridges a dozen of them used to cross in an endless line: traffic stood still for good, and you could not get through without running somebody over.
- **When you lose the police, they drive on.** Patrol cars used to stop dead where they were, in the middle of the road, and stay there.
- **Empty cars left in the road are cleared away** once you can't see them. They used to block streets and bridges for the rest of the game. The last car you drove stays where you left it.
- **Traffic untangles itself faster** when cars block each other at a junction.
- **One accident is not a rampage.** Running one person over only brings the police if they are close enough to see it. Do it again within 20 seconds and any witness may call them, as before.
- **Police shoot less often at one and two stars.** From four stars they are as dangerous as they were.
- Fixed: attackers in "defend" jobs could start inside a building and get stuck there, so the wave never ended. They now start on open ground with a clear way to you.
- THE TAPE gives you 40 seconds more to cross the city.
- Fixed: with a wall on both sides of your car you could not get out of it, not even when it was on fire. You now get out at the front or the back.
- Fixed: dying in your car could put your body inside a wall.

## What's new in v3.2.1
The last chapters and every side job were played through as well. Three things came out of it:
- **Races and delivery rounds give you time for the road, not the straight line.** On Gull Island the road runs all the way round the golf course, which made THE REAL BUCK close to impossible. The race clocks are a little kinder too.
- **Nobody parks right at a street corner any more.** Parked cars stood where everyone turns off, most of all by the Cliffside bridge.
- Fixed: a crowd of police could shunt a wreck into your car and hold it inside a wall.

## What's new in v3.2
**The whole game was played through, over and over, by a program that only presses the buttons, and what it ran into was fixed.**

Driving
- Steering builds up more gently at speed, reversing is quicker, and scraping a wall slowly no longer glues you to it.
- **Push cars out of the way:** lean on them slowly with the gas or reverse.
- **Hold R while rolling** and the car brakes, then you get out.
- Your car can no longer end up inside a wall between two buildings or a rail and a house.

On foot
- Niko picks up speed, slows down and turns smoothly. **DOWN + B turns him right round.**
- **Climb over a car** that boxes you in: keep walking into it.
- Walking straight into a wall or a car no longer slides you sideways along it.
- A car that hits you hurts by how fast it was going. Out of trouble, you slowly heal back to half health.

People, shooting and police
- Brushing past someone with your car only shoves them.
- Moving makes you harder to hit, running most of all, and a crowd takes turns shooting.
- Police cars slow down near you when you are on foot. You can shake off the people hunting you by getting far enough away, but those left behind somewhere find their way back to you.

Jobs
- **Checkpoints:** killed after a long drive, you try again from the fight, with your car. Killed near the start, you wake up next to the job's light.
- Cars you must chase or follow wait until you are in a car nearby, and a car you have boxed in gives up.
- More time where the clock was too tight, and Rudy's rally sedan is now parked Downtown.
- Fixed: starting a job in the job's own car could drag you across the map.

## What's new in v3.1
- **A new story, start to finish.** 57 main chapters in six acts and 27 side jobs. Niko comes to New York for his cousin's penthouse (a room over a garage) and for the man who sold out his unit. Four choices change scenes later on, and a fifth decides how it ends.
- **People talk while you drive**, and whoever you are driving walks with you and gets in the car.
- **Lower prices:** about a third of what they were, for homes, businesses, car parts, guns, clothes and cars. Businesses pay back faster. Robberies pay the same as before, so they are worth three times as much.
- **Minigames are open from the start**, in the city and on the title screen.
- You can no longer punch the person you were just talking to by tapping A through the conversation.
- Saves from older versions don't work with the new story: start a new game.

## What's new in v3.0

**The story now drives the game, money matters, and every island has something to do.** Saves from older versions do not load: start a new game.

- **72 story jobs, up from 40.** The main story has 45 chapters. Five new ones turn on money: Moran's Friday payment, a printing press for Dee, a lawyer against Pryce, a safe place for Dee, and Kane's war chest. You bring the cash or the story waits.
- **Seven side stories, one for each other district** (27 jobs): Halyna's bakery in Brookside, Marta's car list in the port, Gus and the boardwalk in Seaside, Buck's bets on Gull Island, Vivian Cross on the Cliffside, Sergeant Ruiz downtown and Luis in the Heights. They open as the main story moves on, show as green markers, and each ends with a business or clothes of your own.
- **Paid work any time:** street races from any workshop and delivery runs from any corner store.
- **Eight safehouses.** Roman's room is yours from the start; the other seven are for sale, from $4,000 to $120,000. Change clothes, use the garage, sleep (heals, moves the clock on and saves).
- **Workshops** in every district: garage, parts and repairs. Pull up at the kerb and stop, or walk in.
- **Car parts cost money.** Paint is $300, a full engine build $10,000. The screen shows the bill before you pay, and going back to factory parts is free.
- **The garage can be looked at from the pause menu anywhere**, but swapping cars and fitting parts only works at a safehouse or workshop.
- **Clothes shops** and eight outfits, worn everywhere: on the street, in cutscenes and at home.
- **Businesses.** Buy the shops you walk into. Each pays 4% of its price every four minutes you play.
- **75 places to walk into, up from 43**, spread over all the islands. The map shows homes, workshops, clothes shops and every open job.
- **Title logo:** the outline under "auto" is whole, and "New York" sits right below it as in the artwork.
- **Safer saves.** Two copies take turns, so switching off during a save cannot lose the one before.

## What's new in v2.42

- **Sharper cars at mid distance.** All 69 cars have finer pictures at the size you see across the street, up to about 30% more detail each way: grilles, wheels, lamps and roof racks read clearly instead of turning into blocks.
- **Still smaller.** Those pictures are packed now, so the game went down from 29.6 MB to 29.0 MB.

## What's new in v2.41

- **Smaller again.** The game is 29.6 MB, down from 30.9 MB, and looks exactly the same: every picture and every frame of the test drives is identical. The garage's paint masks take 40% less room, and the story characters are packed.

## What's new in v2.40

- **People beside you are sharper.** All twelve kinds of passers-by, police and story characters have finer pictures for when they stand, walk, run or aim close to the camera: clearer faces, hands and clothing edges. The game switches to them by itself, at the same size and colours.
- **More compression to make room.** People on the ground and wrecks are packed without losing a pixel. The game is 30.9 MB with all the new art in it.

## What's new in v2.39

**Every kind of sprite now has the right size of picture for its distance.** The game picks it by itself while drawing.

- **Close up:** street trees, lamps, traffic lights, fire, explosions and the player have a finer picture, with up to
  twice the detail in each direction. They used to be stretched into blocks.
- **Far away:** trees, lamps, traffic lights, water towers, benches, umbrellas, cats, other street furniture and cars
  have properly shrunk pictures. Distant trees and cars are calmer, and lamp posts, traffic light poles and tree trunks no
  longer blink out in the distance.
- The frame rate is unchanged. The ROM is 28.1 MB.

## What's new in v2.38

**Sharper cars up close.** The view used within a few metres of the camera is redrawn from the 3D models for all 69
cars, with about a third more detail in each direction from the sides. Wheel spokes, door lettering, light bars,
grilles and number plates are crisper. The frame rate is unchanged, and the ROM is 26.8 MB.

- The garage shows cars larger and sharper, and it runs at about 50 fps while the car stands still (it was 20).
- The next view, a little further away, is finer from the sides too.

## What's new in v2.37

**A smaller game: 29.0 MB is now 23.9 MB.** Nothing was taken out. Every car view, street, map and colour is
the same as before, checked pixel for pixel, and the frame rate is unchanged. The space is meant for sharper
close-up detail.

- Cars seen from close by are stored packed from every side (they were packed only from an angle), together
  with the tables that say where each column starts.
- The city map and radar are stored as small tiles, each kept once. The radar now reads the few tiles round you
  from memory.
- The tables for streets in the shade, the police cars' route finder and the garage's paint masks are smaller.

## What's new in v2.36
- **Steadier 30 fps.** On the two standard test drives, frames that miss 30 fps fell from 155 to 62 and from 80 to 28
  (of about 600 each): 26.4 -> 28.3 and 27.8 -> 29.0 fps, with about half as many breaks in the rhythm. Over six
  random drives with police and crashes: 26.4 -> 27.2 fps. Heavy chases between tall buildings still dip to about 25.
- **No more stutter when a car turns right next to you.** The game used to stop for up to a frame and a half to
  unpack each new view of a close car. It now does that a little at a time.
- **No hitch when you come to a stop.**
- **Smarter use of waiting time:** people, cats and the list of nearby buildings are worked out while the game waits for
  the screen.
- Nothing was removed: same draw distance, people, cars and detail. The one picture change is a few dozen pixels a
  frame of smoothing at the edges of street lines and kerbs.

## What's new in v2.35
- **The streets are furnished.** Traffic lights on the avenues, fire hydrants, trash cans, blue mailboxes, newspaper
  boxes, benches, flower planters, utility boxes and trash bags, about 8,200 pieces in all. They had been missing
  since the city was rebuilt in v1.4.
- **Drive into them and they fly.** Everything small gets knocked over, bounces and tumbles. Traffic lights and
  utility boxes stand firm.
- **A real beach at Seaside:** golden sand, striped umbrellas with loungers, lifeguard chairs.
- **Greener parks** with bushes, flowers, benches and picnic tables.
- **Shop signs you can read from down the street** (DINER, NAILS, PIZZA, CAFE). They used to be blank bars.
- **Made-up names for the 30 new cars** in the garage.
- Costs about a third of a frame per second on busy streets; the beach holds a steady 30.

## What's new in v2.34
- **30 more cars on the road: 69 in all.** From a Mini Cooper and a Fiat 500 to an F-150 pickup, a Jaguar
  E-Type and a Lancia Delta. They turn up in traffic and parked at the kerb, drive differently, and fit in
  your garage. Creators are credited in `art/borough/CREDITS.md`.
- **Every car redrawn, old and new, in the same light.** All 69 now come out of one renderer with one sun, one
  sky, the same shadows and the same limit on highlights. Before, two sets of cars had been finished in two
  different ways, and it showed.
- **The same windows on every car:** dark, slightly blue glass with the same soft reflection. Missing, white,
  black and see-through windows are fixed.
- **Much less speckle.** Paint shades smoothly from light to dark; windows, lamps, grilles and markings stay sharp.
- **The wide-body coupe has its details back:** windows, lamps, trim and wheels.
- **Real proportions for the new cars.** A tall aerial or a wide wing no longer squashes the car under it
  (the Mini Cooper looked like a hamburger).
- Head and tail lamps on every car, and the night lights sit on them.

## What's new in v2.33
- **Clean pavements.** Wide sidewalks and lots were drawn in random light and dark 2 m squares that
  showed up as stripes. Each surface is now one even colour. Grass and sand too.
- **Shop signs you can read.** Every shop has one big bold word (DINER, PIZZA, MARKET, CAFE, TOOLS ..)
  in place of thin script and small print that broke into specks.
- **Real-looking glass.** Shop and house windows have clean slanting glints instead of a dark blob.
- **Guard rails** are smooth concrete with a light cap. No more strip of water between the highway and
  the rail, and no gaps in the rail where two roads join.
- Fixed a rare one-frame flicker on a line of a building seen edge-on (since v2.31).
- No speed cost: it measures very slightly faster than v2.32.

## What's new in v2.32
- **Sharper streets.** The edges of building shadows, gutters and kerbs near you are now drawn pixel by pixel.
  They used to be 2x2 blocks, which showed as big stair-steps. Everything new in this version together
  costs 1 to 1.6% of the frame time.
- **No more black outlines** on people, cars, trees and street props. The line covered real detail. People and
  cars are also sharpened a little (collars, belts, badges, panel gaps), and the fine dot pattern on paint and
  clothes is nearly gone.
- **Calm water.** The sparkles are gone, and the sea no longer flickers in the distance as you drive.
- **Cleaner brick.** Brick walls have clear courses of bricks instead of photo speckle. No cost in speed or size.

## What's new in v2.31
- **Fewer slow frames, same picture.** The game now starts drawing the next frame a little before the
  current one has finished showing, in the part of the screen the display has already passed. In the test
  drives 16 to 18% fewer frames miss 30 fps, and none are shown late.
- Time that used to be spent waiting now goes into the radar's next slices. The radar looks and refreshes
  exactly as before.
- Small savings in the sound mixer, streets, building list, collisions and cats.

## What's new in v2.30.1

- Sun glints on the water are back to their full number (v2.30 had thinned them out slightly). This costs about 0.1 fps: 27.0 and 28.0 on the two test runs.

## What's new in v2.30

- **Smoother.** On two scripted test runs (one driving, one mixed driving and walking) the game now averages 27.0 and 28.1 frames a second
  (v2.29: 25.6 and 27.1), and frames that drop to 20 fps are about 40% rarer. The heaviest downtown streets
  still dip below 30.
- **Quicker recovery.** After a heavy street the game used to stay at an even 24 fps for a while, even when the
  view was easy again. It now goes back to 30 fps within a few frames.
- **Chases, gunfights and nights gain too:** five-star chase 22.0 -> 22.8, gunfight 24.9 -> 26.3, night drive 24.7 -> 25.9.
- **Same picture.** The city is drawn pixel for pixel as before. The speed comes from cheaper road, wall and
  distant-sprite drawing, a cheaper sound mixer and less game bookkeeping. Memory timing is still stock.

## What's new in v2.29
- Lane lines look like lane lines: the dashed lines across the road used to break into scattered dots. They are now joined-up dashes, twice as long, and no fatter up close.
- People down the street are people: faces, shirts, jeans and shoes show from further away. The dark outline now goes around a distant person instead of covering them.
- Speed: about 1% more work per frame than v2.28 (25.8 fps on the test drive, was 26.0).

## What's new in v2.28
- Sharper city: distant walls used to be mixed with haze in a checkerboard, and walls seen at an angle skipped parts of their texture. Both are fixed: windows, storeys and shop signs stay clean along the whole street, and buildings keep their windows out to 115 m (was 77 m).
- Solid shadows under people, trees and street props, and clean rings of light for the job and shop markers. Both were checkerboards. Smoke puffs are solid too.
- Lock-on: the person you are fighting gets a red outline, you keep facing them, and left and right circle round them. Hold B to break away. The camera moves over your shoulder so your own back doesn't hide them.
- Attackers first: A picks whoever is after you before a passer-by, and turns you round if they are behind you.
- Every gun keeps firing while you hold A. When a gun runs dry you switch to the best one you have left.
- Fists work: A steps in and punches, and every third punch in a row lands harder.
- Hits count: people reel back when they're hit and can't shoot while they do. Shotguns, rifles and rockets kick, and so does getting hit. Your aim is a little better too.
- Gunmen take a few steps sideways between shots instead of standing still.
- You no longer walk into a shop by accident in the middle of a fight.
- Speed: driving is the same as v2.27 (about 26 fps on the test drive). Walking runs at 29 to 30 fps. A long gunfight right in front of a wall is the slow case, at about 24.

## What's new in v2.27
- Police that can drive: patrol cars used to steer straight at you, through whatever was in between, and spent 57% of a chase stuck against buildings. They now know the streets: they take the quickest way through the city until they have a clear run at you, slow down for corners, then come straight for you. In test chases they are stuck about 1% of the time and there are about twice as many of them on you.
- Long chases don't run dry: cars left far behind, wrecked or empty are replaced by new ones coming from nearby streets. On foot, the first car arrives in about 5 seconds instead of 17.
- You can shake them off: the police have to see you now. Break the line of sight round a corner and they drive to where they last saw you and search from there, and no new cars join while they've lost you. One star is easy to lose; four stars is a real fight.
- Fewer stars, calmer police: patrol cars drive slower at one to three stars.
- Rival hunter cars in missions use the same street sense.
- Police lights: red and blue lamps flash in turn on the car's own light bar. It used to be a blob that looked like a red cross floating over the roof.
- Speed: normal driving is unchanged. The busiest case, a five-star chase downtown, runs at about 22 fps (v2.26: 23), because there is more going on around you.

## What's new in v2.26
- Walls no longer grab your car: clipping a building used to turn the car nose-in and stop it dead. The car now slides along the wall and swings straight, and loses speed by how hard you hit. A 45 degree hit at 40 mph with the gas held used to leave you crawling at about 6 mph after 2 seconds; now you are back at about 25. Near head-on crashes still stop you.
- The camera keeps you in view: with a building right behind you, the camera used to close in until your car dropped off the screen. It now stays back.
- Walls stop bullets, for you and for everyone shooting at you. Auto-aim ignores people behind buildings, and gunmen without a clear shot run for a better angle.
- Bullets leave a spark and a puff of dust where they hit a wall.
- Story scenes: text types itself out (A or B finishes the line, then turns the page; START skips the scene), the camera pans slowly, and the opening shot of each scene now shows the two people talking (it used to face down the street).

## What's new in v2.25
- Smarter traffic: city drivers used to plough into each other several times a minute. Now they:
  - steer round cars parked at the kerb instead of stopping and then ramming through them;
  - follow the car in front at a safe distance instead of stopping dead behind it;
  - see turning and crossing cars by their real size and angle, and brake hard when the car ahead stops.
- In 32 test drives, crashes between computer-driven cars fell from 1,445 to 335.
- Frame rate unchanged.

## What's new in v2.24
- People stay on the sidewalk: on streets that bend sharply, pedestrians used to cut the corner straight through the middle of the road, where ordinary traffic ran them over. They now walk round the corner on the sidewalk.
- Careful drivers: traffic looks a little farther ahead, notices people who are about to step into the road (it now watches two seconds of their walk, not one) and brakes harder when someone is in the way. In test drives, calm traffic (not counting panicking drivers or police) ran over 7 people where it used to run over 18, and the traffic flows just as before.
- Checked: all 40 missions, the gameplay tests, 200 memory-checked PC sessions and a 40-minute emulator soak ran clean; frame rate unchanged.

## What's new in v2.23
- Snappy shops: every shop, club and venue counter screen now runs at 60 fps (it was 20 fps). The room picture is put together once and copied to the screen in one go, instead of re-pasting the clerk and counter pixel by pixel every frame. The picture is unchanged.
- Fix: the water sparkles from v2.19 could appear on shop windows and signs, which share the water's colours. They now only appear on water you can actually see on the ground.
- Checked: saving from the pause menu and choosing CONTINUE after a reboot restores the game; two more 40-minute emulator soaks and 150 memory-checked PC sessions ran clean.

## What's new in v2.22
- Smooth city map: the pause-menu map used to redraw the whole city every frame and ran at 6-7 fps, so scrolling and zooming felt sluggish. It now redraws only when the view changes, slides the picture you already see when you scroll and draws only the newly revealed strip. It scrolls at 30 fps and looks exactly the same.
- Shop icons just left of or above the middle of the map were drawn one pixel out of place; they now line up.
- Release checks: six 40-minute random play sessions in the emulator (with checks for screen-flip timing, code memory and stack depth) and about 1,000 random sessions on the PC build with memory checking, all clean.

## What's new in v2.21
- Green trees: the street trees were almost black, so they read as dark blobs. They're now relit with sunlight on their tops and sunny side, a leafy texture and brown bark trunks.
- City glow at night: the haze over the skyline now glows a warm sodium orange fading up into the navy sky, and the city lights catch the undersides of the clouds, the way a big city's night sky looks.
- Both cost nothing: the trees are the same size, and the glow is only a colour change.

## What's new in v2.20
- Sharper player: your character's sprite was stored at two and a half times the size it's drawn, and the game skipped pixels to shrink it, so the jacket, arms and face broke up into noise and the outline had gaps. It's now shrunk properly ahead of time: smooth shading, a clean outline all round, same size on screen. It also frees 1.1 MB of ROM (28.8 MB now).
- Puffier clouds: the sky's clouds are now round, layered cumulus, lit from above with a shaded flat underside, instead of the old spiky shapes. Same places and sizes, so the sky costs the same to draw.
- Bug fix: getting into a car measured the distance to every car on the map; for a car about 3 km away the sum overflowed, which could make a far-off car count as the nearest one. Found by an automated crash hunt (800 random play sessions with memory checks, all clean now).

## What's new in v2.19
- Sun glints: by day, small sparkles twinkle on the harbour and rivers as you drive along the water. They use spare hardware sprites, so they cost no frame rate.

## What's new in v2.18
- Smoother steering: the d-pad now eases into a turn (full lock in about a tenth of a second) and back out, instead of snapping straight to full turn and back. Flicking from one side to the other is quicker.
- Tyre smoke: light puffs roll off the rear wheels while you drift, handbrake or skid, and hang in the air behind you.
- Crash jolt: a hard hit shakes the camera for a moment (bigger hits shake more).

## What's new in v2.17
- Stays at 30 fps more: the steady 2-3 rhythm now kicks in only when a scene really keeps missing 30 fps, and hands back to 30 fps sooner. Standard drive: 26.7 fps (v2.16: 25.4) with 66 rhythm breaks (v2.16: 37; without the rule: 90); downtown 27.7 fps (v2.16: 26.1).

## What's new in v2.16
- Steadier frame timing. When a busy scene keeps needing the odd slower frame, the game switches to an even 2-3-2-3 rhythm (24 fps, like film on a TV) instead of breaking the 30 fps rhythm at random several times a second. It goes back to 30 fps once the scene is lighter. On the standard drive the rhythm breaks 60% less often (90 -> 37).
- The radar picture is redrawn in eighths instead of quarters (your choice for speed): it updates about 4 times a second.

## What's new in v2.15
- More downtown frames at 30 fps: on the standard downtown drive 81% of frames now run at 30 fps (v2.14: 77%), and the rest are evenly timed 20 fps frames.
- Traffic behind or well beside the camera is updated half as often, like distant traffic (you can't see the difference).
- Far walls switch to their flat hazy look from about 77 m instead of 115 m (barely visible: the haze is already heavy there).

## What's new in v2.14
- Smoother frame timing. Each frame now picks its screen time ahead (2 refreshes = 30 fps, 3 = 20 fps when the view is very busy) and moves the world by exactly that much. Before, the game mixed 60, 30 and 20 fps frames and moved things by the *previous* frame's time, which made motion stutter even at a high frame rate.
- 3D play never runs faster than 30 fps, so the pace stays even; menus and shops still run at up to 60.
- Frames shown later than planned on the standard drive: 3 of 460 (before: about 1 in 6 frames).

## What's new in v2.13

- **Richer colours.** A colour grade over the whole picture: a little more saturation and contrast,
  warmer sunlit surfaces and cooler shade, like a film grade. It is applied to the palette once at
  start-up, so it costs nothing per frame. Night and the shop and minigame screens get it too.
- **Buildings sit on the street.** The bottom 0.6 m of every ground floor is softly darker where the
  wall meets the sidewalk, which gives the streets more depth.

## What's new in v2.12

- **See-through radar.** The radar is drawn with the Game Boy's hardware blending (about 80% radar,
  20% street), so people and cars behind it stay faintly visible. Its roads stay easy to read.

## What's new in v2.11

- **Bright fire.** Burning cars and wrecks have big red, orange and yellow flames with a white-hot
  core, about 1.8 m tall (they were small, about 1 m, and their hot base came out a dull beige), and a
  second flame toward the engine. The explosion fireball uses the same bright colours and turns to
  smoke without the muddy brown in between.

## What's new in v2.10

- **No junk on screen when the street comes back.** The first frame after a story scene (and after
  menus) showed a stray "TIME 0:00", an empty PRESSURE bar and a 00:00 clock. The HUD now always
  has its real values, and the radar is complete as the picture fades in (it used to fill in over
  three frames).
- **NOS label** beside the nitro bar, so it is clear what the cyan bar is.
- The gameplay test suite passes again (two checks were out of date: shaded junctions and the
  v2.3 camera distances).

## What's new in v2.9

- **Screen fades.** The screen fades to black and back when the scene changes: title to story, story
  scenes in and out, walking into a shop or a minigame, the garage, and coming round at the hospital or
  police station. Done with the Game Boy's brightness hardware, so it costs no frame rate.
- **Big banners.** WASTED, BUSTED, MISSION PASSED (with the job and its pay underneath) and MISSION
  FAILED (with the reason) appear as bold outlined lettering, like the title menu. Dying during a job
  now shows MISSION FAILED after the respawn instead of nothing.
- **Tidier dialogue box and shop menus.** The speaker's name has yellow accents, the "next" arrow
  bobs, and the shop counter menu is a solid panel with a highlighted row instead of a dotted band.
- **Radio name no longer runs into the weapon icon** next to the clock on foot.
- **Cleaner distant shop signs.** Far signs show a clean board with a soft line of lettering instead of
  broken letter fragments (the walls are drawn in 2-pixel columns, which cut the tiny letters apart).
- **New job and door markers.** A glowing column with a ring on the ground replaces the speckled beam.
- The unused cutscene portraits are left out of the ROM (26 KB).

## What's new in v2.8

- **Easier-to-read text.** Mission messages and other HUD text have a full dark outline instead of a
  thin shadow, so they stay readable over bright streets and sky.
- **Cleaner shop signs from a distance.** Small words on signs (Lucky Deli, Cafe Luna, Hardware, Market,
  No Parking, 24H, the OPEN and BAR neon) use a crisp pixel font at mid distance instead of a blurry
  shrunken typeface, and Rosa's DINER no longer smears into a red blob.

## What's new in v2.7

- **A bit faster (about 1.6% in the busiest part of the drive).** Far-away buildings deep in the haze
  (beyond about 115 m, was 171 m) are drawn in their simple hazy colours instead of with full window
  textures. The windows there were mostly washed out by the haze already.
- **Crash guard.** The build now refuses to make a ROM that uses the fast memory timing behind the old
  crash on real Game Boys.

## What's new in v2.6

- **Smoother streets further away.** The middle distance (about 28-40 m ahead) now draws painted
  lines and kerb edges one pixel at a time sideways, so the yellow line no longer turns into chunky
  steps where the close-up smoothing stops. Costs about 0.3%.
- Smoothing the dashed lane lines close to the camera was tried and left out: it cost 1.3% and was
  hard to see.

## What's new in v2.5

- **Smoother streets.** Close to the camera the road is drawn in 2x2-pixel blocks for speed. Now the
  edges of painted lines and of the sidewalk get their own pixel in both directions, so the yellow
  centre line and the kerbs run in fine steps instead of chunky stairs. Costs about 2.8% of frame time
  in the busiest part of the test drive.

## What's new in v2.4

- **Sharper buildings.** Walls at normal street distance now use the double-detail textures that used
  to switch on only when you were right next to a wall: window frames, doors, stoops and shop windows
  are crisper. Costs about 1% of frame time in the busiest part of the test drive.
- **Readable shop signs.** Signs are drawn at double detail in that texture set too, so "Cafe Luna",
  "Rosa's" and the rest can be read instead of turning into blocks.
- **Crosswalks removed for good** (your pick from v2.3), and their code left out, which frees fast
  memory for later speed work.

## What's new in v2.3
- **Cleaner streets.** The road surface is now plain asphalt with bold, simple markings: one solid
  yellow centre line on avenues and highways and wider lane lines. The thin worn-lane edges, sidewalk
  joint lines and kerb lines that broke up into scattered dots are gone, and lines in the middle
  distance are drawn wider so they stay solid.
- **No more crosswalks.** You picked the clean look: junctions are plain road now. That also makes the
  busy downtown driving about 4% faster (about 29 fps in the test drive, up from 27.7).
- **Closer cameras.** Medium and Far sit closer to you, both in a car and on foot.
- **A little faster.** Hot traffic and car code now runs from fast video memory.

## What's new in v2.2
- **Dark outlines.** Cars, people, trees, lamps and street props get a thin dark rim around their edges,
  so they stand out from the street and buildings. The models themselves are unchanged.
- **Building shadows on the street.** Tall buildings now cast shadows across the road and sidewalk
  (the sun is fixed in the south-east sky). Shadows are worked out from the real building heights when
  the map is built, so they cost almost nothing in the game.
- **Crosswalks and stop lines.** Streets that meet another street at a junction get zebra crosswalks
  and a white stop line on the incoming side (not on highways).
- **A little faster again.** The crosswalks are now skipped on every screen row that can't reach one,
  and the paint is worked out with fewer steps. Some rarely used collision code moved out of the GBA's
  small fast memory, which leaves more safety room for the stack.

## What's new in v2.1
- **Minigames from the title screen.** The main menu has a new **MINIGAMES** entry: pick bowling, pool
  or golf and play a friendly game straight away, without starting or loading a story game. When the
  game ends (or you quit it from its pause menu) you're back at the minigames list; B or BACK returns
  to the main menu.
- **A little faster.** The standard test drive went from 16.0 to 16.35 fps with exactly the same picture:
  the renderer now skips whole blocks of the city that are behind or beside the camera before testing
  their buildings, and the people's logic does less work per frame.

## What's new in v2.0
- **Realistic people on the street.** Everyone you meet now has the new MakeHuman body that the golfer
  got in v1.9: pedestrians, cops, the story characters and you. Each has their own build, skin tone and
  hairstyle, with real clothes hems, short or long sleeves, skirts and closed hands. Walking, running,
  aiming every gun, lying on the ground and tumbling after a hit all use the new bodies; cops keep their
  cap, and the older man is heavier, with a bald crown and grey sides.

## What's new in v1.9
- **Golf: Gull Island Golf Links.** A 9-hole course (par 33) laid out in the park on Gull Island, with
  a clubhouse by the road (a flag on the radar and the pause map). Walk in and pick a round:
  - **Practice round:** free.
  - **9 holes vs Buck, $200** or the **high-stakes round, $1000:** beat Buck's score to double your
    money; a tie gives your stake back.
- **How a shot works:**
  - **Aim** from above: Left/Right turns the aim line, Up/Down picks the club (driver to sand wedge),
    and the line shows how far that club carries. A starts the shot.
  - **Swing** in a 3D view from behind your golfer: A starts the meter, A again sets the power, and a
    third A in the yellow zone hits it straight. Early hooks left, late slices right. Past full power
    you hit further but less straight.
  - **Watch** the ball fly and roll from above. Wind, rough, bunkers, trees, water (one-stroke drop)
    and out of bounds (play again, plus one) all count.
  - **Putt** on sloped greens: arrows show which way the green falls. The putt meter fits the
    distance, so short putts are as easy to judge as long ones. From the fringe you can putt (Down
    past the sand wedge) or chip (Up).
  - **Scorecard** after every hole.
- **Your golfer has the new realistic body** (the MakeHuman people you picked as the direction),
  bent and turned through the swing by a real skeleton, with a jacket, trousers and closed hands.
- **Car fixes:** the pony coupe has its rear glass back, the police cars are bright again (black
  and white show clearly), and tail lights stay on the cars' lamps.

## What's new in v1.8
- **Cars that look like part of the same world.** Each car's 3D model is now lined up with its
  Codex picture, so every pixel knows whether it is paint, glass, tyre, wheel, chrome, lamp or trim.
  - **Glass:** every car's windows get the same dark tint, including cars whose windows were open
    or missing in the model.
  - **Paint:** keeps Codex's own shading, evened out so every car has the deep, natural shading
    of the SWAT van, taxi and Jeep (those three are left as they were). No shine layer, so no
    white roofs or clay look.
  - **Colours:** thirteen white, grey or dull cars were repainted in green, yellow, blue, red or
    orange, toned down to suit the game. Cars share the same few shades, so the game's colour set
    has more steps for each and they shade smoothly. The AE86-style tuner you start in stays white.
  - **Highlights:** much softer, never blown out; grey glare on the green 911 is gone.
  - **Fixes:** tyres are black on every car, the compact van's bonnet is body colour, the
    ambulance's stripes are clean, and the stray speck beside the white van is gone.

## What's new in v1.7
- **Cleaner junctions.** The map's roads were rebuilt so a junction never joins more than four
  roads, no two roads meet at a sliver angle, there are no short stubs between junctions, no road
  runs right beside another one, and every street still ends at another street. Each district is
  ringed by an edge street, and the shore highways run on those rings.
- **The whole fleet on the road.** Traffic used to keep the same 20 vehicles forever. Now each
  traffic car picks a new one of the 36 civilian vehicles whenever it respawns out of sight, and
  parked cars draw from 35 (police cars come with the police).
- **Calmer car shading.** Highlights roll off smoothly (cars no longer wash out to white), white
  glare on coloured cars takes the paint colour, flat-looking cars get the same shading contrast
  as the rest, and the two clay-grey cars got paint (the round classic is pale blue, the widebody
  coupe deep blue).
- **Tall vehicles:** vans, trucks and ambulances get a higher, further camera, so you can see the
  road over the roof.

## What's new in v1.6
- **A whole new fleet of 39 vehicles** (the owner's set, made from 3D models with Codex): patrol cars,
  a tactical van, two ambulances, panel and delivery vans, classic muscle cars, exotics, sports cars,
  everyday hatchbacks, sedans and wagons, a city taxi, off-roaders and a crew pickup. Each is drawn from
  64 directions at 4 camera heights, with a ground shadow, and colour-graded to match the streets.
- Every vehicle **drives like itself**: new top speed, acceleration, grip, turning circle, weight and
  engine note for each one. Everyday traffic is mostly sedans, taxis, vans and hatchbacks; the exotics
  and muscle cars turn up parked. Police use two patrol sedans and, now and then, a retro patrol coupe.
- **Brake lights**: cars light up red at the back when they brake or wait in traffic, by day as well;
  your own car too. Headlights and tail lights still come on after dark, placed for each new vehicle.
- Burnt-out wrecks are made from the new family sedan. The car lot sells the new pickup and the red
  mid-engine coupe.
- Vehicle model credits (CC BY 4.0): see `art/fleet/CREDITS.md`.

## What's new in v1.5
- **Traffic drives on the right** and **stops for people** in or stepping into its lane (unless the
  driver is fleeing gunfire or an explosion). Cars no longer mow people down by themselves.
- **People come back.** Streets refill with people after you cross a bridge or drive along the sea.
- **Sound:** the constant pistol-like "zap" is gone. Hitting someone is now a short thud, quieter the
  further away it happens; far police gunfire and explosions are quieter too.
- **Pause map:** opens zoomed in on you, with L/R to zoom, the D-pad to move around and SELECT to come
  back to you. An arrow shows which way you face, and the colours match the radar. North is up, the
  same way the street view turns (so it looks flipped compared with before).
- **Radar compass:** N, E, S and W letters on the radar's rim.
- **Floating "trees" fixed:** those were the rooftop water towers. Their thin legs vanished at a
  distance, so the tank seemed to float. They now stand on a sturdy steel frame and sit on the roof.
- **Handbrake on R:** in a car, hold A and press R to pull the handbrake and slide the back end round.
  R on its own still gets you out.
- **Street criminals flash red** while they mug someone, pick a fight or steal a car, so you can tell
  them from everyone else. Street crime is also rarer now: about once every one to two minutes.
- **Night lights:**
  - Headlights are brighter, reach further (52 m) and spread wider.
  - Street lamps work: the lamp heads glow and each one throws a soft pool of light on the street.
  - Fires and explosions light up the street around them, and the flames glow.
  - The lamp dots on other cars stay on the car: seen side-on, the far lamp no longer floats in the air
    beside a long hood or tall body.

## What's new in v1.4
- **A brand-new, much bigger New York.** The city is now about three times bigger, laid out like a
  real coastal city instead of a perfect grid:
  - **The island:** the Heights on its hill, Downtown with long Manhattan-style blocks and a Broadway
    diagonal, Harbor Park with its lake, and the winding lanes of Old Town and the Docks.
  - **Cliffside** to the west, with winding roads over three hills.
  - **The east borough**, split by a creek: Industrial and Brookside, which has its own park.
  - **Seaside**, with a beach along the south shore.
  - **Gull Island**, with gentle rolling hills.
  - Shoreline highways, an expressway, five river bridges and a long bridge out to Gull Island.
  - Every street leads to another street: no dead ends at the water or the edge of the map.
- **Hills across the new map.** The Heights, Cliffside and Gull Island climb and dip.
- **Guard rails** along every road beside the water (bridges and quays), so you can't drive into
  the sea by accident.
- **Everything moved to the new city.**
  - Traffic follows real lanes and picks its own way at each junction.
  - Police chase you along the roads.
  - People walk the sidewalks, and street crime happens around you as before.
  - All 36 shops have new doors on the new streets: gun shops, stores, pawn shops, car lots,
    the bowling and pool halls, and the four Velvet Room clubs.
  - All 40 story missions take place in the matching districts of the new city.
  - The radar and the pause map show the new city.
- **Just as busy as before.** The bigger city has more people (52 on the streets around you instead
  of 42) and five times as many weapon pickups (about 880), so you meet as many of each as on the old map.
- **Saves:** a save from v1.3 keeps all your progress, but the game starts you back at the new-game
  spot, because the old streets no longer exist.
- **Fixed:** on foot, the "get in" prompt could sometimes show up with no car nearby.
- **Speed:** 20.1 fps in the city test drive (v1.3 on the old map: 22.0). The new city has more to
  draw, and frame-rate work continues.

## What's new in v1.3
- **Hills.** The Heights now climb a real hill, 24 m high, with steep San Francisco-style streets, and
  Old Town has a smaller one. Streets rise and dip, you lose sight of the road past a crest, and the
  car slows on the way up and speeds up on the way down. Downtown and the rest stay flat, like Manhattan.
- **Every car handles differently.** Each model has its own top speed, acceleration, braking, grip,
  turning circle, weight and engine note. A supercar does 0-60 mph in about 2.4 s; a box truck takes
  almost 10 s. Heavy vehicles push light ones around in crashes.
- **Speed.** The hills are drawn by new fast code, so the hilly districts run only about 2% slower than
  flat ones, and flat districts are as fast as before (22.0 fps in the test drive through Old Town,
  22.6 with hills switched off).

## What's new in v1.2
- **Faster than v1.0 again.** The photo textures made v1.1 about 11% slower. v1.2 draws exactly the
  same picture, but faster: 21.6 fps in the city test drive by day (v1.0: 21.1, v1.1: 18.7) and
  20.4 at night (v1.0: 20.3).
  - Walls, sprites, the radar and the sky all draw faster.
  - Work RAM runs in its faster mode on Game Boy Advance and SP models. A quick test at start-up
    falls back to normal speed on machines that can't do it, such as the GBA Micro.
- **Smaller ROM.** Sprites are stored packed: the ROM went from 30.3 MB to 24.6 MB, which leaves
  room for the new map. The picture and sounds are unchanged.
- **Ammo counter is back.** On foot, your ammo shows next to the money again (it was hidden behind
  the money in v1.1).
- **Better starter car.** You now start the game in the lime 2000s tuner with the rear wing,
  instead of the red hatchback.

## What's new in v1.1
- **New look.**
  - Buildings use free CC0 photo textures (brick, plaster, concrete) with our own windows, shop fronts, awnings and signs.
  - The texture stays steady at the screen edges.
- **39 realistic cars from several eras.**
  - Muscle cars, tuners, sedans, hatchbacks, wagons, vans, pickups, trucks, SUVs, taxis and police cars.
  - Built as 3D models, lit like a photo by a real street sky (HDRI) with soft shadows, then shrunk to Game Boy size.
  - Night headlights and tail lights sit on each model's real lamps.
- **Realistic people.**
  - Real 3D body shapes with natural shoulders and arms, instead of the old rounded figures.
  - Same photoreal lighting as the cars; ragdolls still work.
  - The strip club dancers, bouncer and shop clerks use the new people too.
- **New HUD.**
  - Right-aligned with big outlined digits for the clock and money, a health bar with a heart, and gold wanted stars.
  - New weapon icons drawn from real guns: pistol, SMG, pump shotgun, scoped sniper rifle, rocket launcher, fist.
- **Wanted level is harder to get.**
  - Crimes build up "heat"; a single bump or punch rarely brings the police.
  - Fewer witnesses call it in, and the heat cools down while you hide.

## What's new in v1.0
- **Version 1.0: the finished first game.** Same game as v0.49, marked as the final release of
  this build. Work on the next version (prettier graphics, better gun mechanics and a new map that
  isn't just a grid) continues from here.

## What's new in v0.49
- **Strip clubs.** Four "Velvet Room" clubs around the city (Docks, Downtown, Industrial and the
  Heights), shown in magenta on the pause map. Walk in from the street and:
  - **watch the show** for free: two dancers on the pole stage, a bartender and a bouncer;
  - **tip the dancer** ($20);
  - **buy a private dance** ($200): a velvet booth view for 15 seconds (B leaves early);
  - **buy a drink** ($15, +25 health);
  - **start trouble**: the bouncer throws you out, it hurts a little, and that club won't let you
    back in for 2 minutes. Clubs can't be robbed.
  - Inside, the radio switches to KICK 104.5; your own station comes back when you leave.
  - Tips and private dances are counted on the stats page and saved.
- **Coast traffic stays on the road.** Cars on the coast road no longer cut across the grass.
  Only the police drive on grass and sidewalks, or ordinary drivers who get knocked there.
- **Drivers flee danger.** Gunfire or an explosion nearby makes drivers swerve away, over sidewalks
  and grass if they have to, then rejoin the road when it's safe.
- **Smaller ROM** (29.1 MB down to about 24.7 MB with the clubs) with no change to the picture or
  frame rate: the coast terrain is stored packed, and identical lane-line tables are shared.

## What's new in v0.48
- **Faster, with exactly the same picture.** About 25% more frames per second in the city and about
  35% on the coast road compared with v0.47 (measured on the same drives). Every frame is drawn
  pixel-for-pixel the same as before; the speed comes from drawing it more efficiently:
  - the coast, beach and sea ground reuses work between neighbouring pixels, and the coast road's
    lane lines come from precomputed tables instead of being worked out pixel by pixel;
  - street ground and the coast ground are drawn by hand-written ARM assembly loops;
  - building walls skip storeys above the top of the screen and draw each storey with fewer steps;
  - the sky reads its clouds from a packed table in RAM;
  - the ground only visits screen columns that actually show ground;
  - the radar is built while the game waits for the screen flip;
  - pickups are looked up by city block, and engine-only sound is mixed in one pass;
  - a faster division routine, and faster cartridge access (tested on the EZ-Flash Omega).
- The ROM is about 2.8 MB larger (29.1 MB) because of the coast-road lane tables.

## What's new in v0.47
- **Free games:** every bowling alley and pool hall now has a FRIENDLY GAME option that costs nothing.
  Win or lose, no money changes hands (wins still count on the stats screen).
- **Pause inside pool and bowling:** START opens a menu to resume, change the radio station, or quit
  back to the counter. Quitting a game with money on it forfeits the bet (the menu warns you first).
  The game waits for you to let go of A after resuming, so the menu press never takes a shot.
- Fixed the cash shown in shops not updating after you bought something or placed a bet.
- Fixed a one-frame flash of the street when a game ended and you returned to the counter.

## What's new in v0.46
Built on v0.44, the last version that boots on real hardware (v0.45 was withdrawn).
- **City map in the pause menu:** pause > MAP shows the whole city with every shop marked by type
  (bowling, pool, guns, store, pawn, car lot), the next job marker, and a blinking marker for you
  with a line for the way you are facing.
- **Pool and bowling no longer start with a shot:** the A press that picks the game from the menu used
  to carry straight into the game and fire the break. The game now waits until you let go of the
  button.
- **The minimap is hidden on the stats screen.**
- **New title screen logo:** the stacked "gameboy theft auto" logo with a red "New York".
- Fixed stray single pixels on real hardware at the edges of some sprites, shop and title pictures.

## What's new in v0.44
- **Headlights after dark.**
  - Your car throws a beam of light down the road ahead. It is brightest just in front of the car and fades
    with distance.
  - Drive up to a wall and the beam stops there, leaving a round splash of light on the wall.
  - Other cars show two small white headlight dots when they face you and red tail lights when they drive
    away. Your own car's tail lights glow too.
  - The beam is drawn by the Game Boy's own window and brightness hardware, fed one screen line at a time,
    so it costs about 1.5% of the frame rate, and only at night in a car.
- Fixed a rare wrong window texture on very long walls.

## What's new in v0.43
- **Day and night.** A full day lasts 24 minutes (one game minute per real second), with a clock under
  your money.
  - Golden light at sunset and sunrise, a navy sky and dark blue streets at night.
  - Building windows light up warm after dark, with a mix of lit and dark windows.
  - Street crime happens more often at night.
  - Shops, pool, bowling and the title screen keep daylight colours.
- The clock follows your play time, so a loaded game picks up at the time of day you left it.
- It works by re-tinting the screen's colour palette once a game minute, so it costs almost nothing.

## What's new in v0.42
- **Smoother animation for everyone:** walking and running now use 16 frames per step instead of 12.
- **People breathe:** anyone standing still (Nick included) has a slow breathing and weight-shift loop
  instead of freezing like a statue. Each person is a little out of step with the others.
- **Bohdan has his own model:** an older man with a bald crown, grey hair at the sides, a moustache, a
  heavier middle, a slight stoop and a brown cardigan.
- The ROM is now 26.3 MB of the 32 MB maximum. The frame rate is unchanged.

## What's new in v0.41
- Smoother shading on every car and person: sprites are matched to the game's colour palette with a
  light dither, so paint, skin and clothing gradients band less. Same speed, same ROM size.

## What's new in v0.40
- **Women character models.** A new women's body (narrower shoulders, a defined waist and hips, slimmer
  limbs, longer hair, and skirts with bare legs) in four outfits:
  - **Dee Okafor** (navy blazer, white shirt, short bob) and **Marta** (red jacket, jeans, long auburn
    hair) now look like themselves in every cutscene and mission.
  - **Two pedestrian looks** (mustard top and dark skirt; teal top and grey skirt) walk the streets
    with everyone else.
- **Stats screen:** pause > STATS shows time played, story missions done, distance driven and walked,
  people and cops killed, vigilante takedowns, cars destroyed, shots fired, highest wanted level, times
  wasted and busted, stores robbed (and the take), pool and bowling wins, and your cash. Stats are saved
  with your game.

## What's new in v0.39
- **It's much harder to get a wanted level by accident:**
  - Killing or running someone over only gets you a star if a cop is close enough to see it (35 m).
    With no cop around, there's a 1-in-4 chance a passer-by calls it in (it used to be every time).
  - Gunfire and shooting cars only count with a cop within 25 m (was 40 m).
  - Police cars only react to a real ram, not a scrape in traffic.
  - Stars fade faster: one drops after 9 seconds out of police sight (was 12 s, and "sight" is now
    45 m instead of 55 m).
  - Shooting or killing a cop still brings the heat straight away, and missions that hand you stars
    are unchanged.

## What's new in v0.38
- **Pool and bowling run much smoother:** bowling at about 60 fps (it was about 7), pool at 60 fps while
  you aim and 30-45 while the balls roll. The background picture is now copied by hardware DMA and the
  text uses the GBA's hardware letter sprites instead of being drawn pixel by pixel.
- **Gutter balls:** you can stand right at the edge of the lane and the aim arrow swings wider, so a bad
  line or a late lock drops the ball in the gutter. A good throw still strikes.
- **More places to play:** 4 bowling alleys and 5 pool halls, at least one in every district (Downtown,
  the Industrial port, the Heights and Gull Island got new ones).
- The radar, FPS counter and the hidden radar drawing all stay off during both minigames.

## What's new in v0.37
- **Winning at pool or bowling now shows your payout clearly:** a big "+$200" (or "+$1000" for a
  high-stakes game) with the cash sound, and a line saying what you bet and what you were paid. A
  win pays your stake back plus the same again; the stake comes off when the game starts. Losing
  tells you what you lost.

## What's new in v0.36
- The radar and the FPS counter are hidden while you play pool or bowl, so they don't cover the table
  or the scoreboard.

## What's new in v0.35
- **Ten radio stations** (UP/DOWN in a car). Five new ones:
  - **GULL 99.9:** reggae, with a one-drop beat and an offbeat skank.
  - **NEON 106:** synthwave, with a driving octave bass.
  - **RIOT 94.1:** fast punk, with power chords.
  - **FUNK 102.7:** disco funk, with octave bass and open hi-hats.
  - **HERITAGE 90.5:** classical, flowing arpeggios and no drums.
- **Every station now plays a whole song,** verse, verse, chorus, verse, instead of one short loop
  on repeat. The original five got choruses too.
- Tuning in shows the station's name and genre ("NEON 106 - SYNTHWAVE").
- `tools/radio_preview.py` renders every station to a WAV so the music can be heard on a PC.

## What's new in v0.34
- **The streets have crime, and the police deal with it.** About once a minute, somewhere near you, a
  passer-by mugs someone, starts a fight or carjacks a car. You hear it ("HELP! MY BAG!",
  "CARJACKING!") and bystanders scatter.
  - A beat cop on foot chases the criminal down and arrests him, or shoots him if he's armed.
  - With no cop around, a patrol car comes. It chases carjackers until it boxes them in.
  - Take a criminal down yourself and it's **VIGILANTE +$100**, not a wanted level.
  - Nothing happens while you're on a job or wanted, so missions stay predictable.
- Only one crime runs at a time and only a couple of people are involved, so the frame rate is
  unchanged (18.9 fps).

## What's new in v0.33
- **The whole story is in the game: 40 missions in four acts.** Act One (the Docks) is the original
  nine jobs. The 31 new missions take Nick across the whole new map:
  - **Act Two, Paper (Downtown):** the reporter Dee Okafor, Danny Moran's crew, the Eastside Kings,
    and a paper trail that leads to Councilman Pryce.
  - **Act Three, Iron (the Industrial port and the Heights):** Halvorsen Shipping's private army,
    Blackline, a deal Nick refuses, and a betrayal.
  - **Act Four, Tide (Gull Island):** everyone Pryce stepped on takes the half-built casino apart.
  - **Two endings,** decided in the last missions, and a choice about Jinx.
- **New kinds of missions:** tailing a car without being spotted, chases where you ride the bumper
  until the driver gives up, defending a spot against waves, hunter cars that try to ram you, taking
  photos, picking up passengers, timed runs, surviving a wanted level, a boss fight, and choices.
- Every mission is played start to finish by `tools/mission_test.c`, which checks all 40.

## What's new in v0.32
- **Bowling at Harbor Lanes** (the Heights; orange icon on the radar). Ten frames against Artie, a
  club bowler who averages about 150. Bet $100 or $500 at the desk; win and you get double.
  - LEFT/RIGHT to pick your spot, UP/DOWN to set the hook, A to start the aim arrow sweeping, A to
    lock it, A again to stop the power meter and throw.
  - Real pin physics: the ball hooks on the dry back end, pins knock each other down and bounce off
    the side walls. A pin cam cuts in as the ball reaches the pins.
  - Full scoring with strikes, spares and the tenth frame, and a pin diagram of what's left.
- **8-ball pool at the Eight Ball Club** (the Docks; blue icon). You against Slim, a hustler, on a
  top-down table. LEFT/RIGHT to aim (an aim line shows where the cue ball goes, with a ghost ball),
  hold A to pull back and let go to shoot. Pot your group (solids or stripes), then the 8.
  Scratching hands Slim the shot, and sinking the 8 early loses the game.

## What's new in v0.31
- **Shops you can walk into.** 23 shops across the six districts, each with a green beam over the door
  and a storefront icon on the radar (red gun shop, green corner store, yellow pawn shop, white
  car showroom). Walk into the beam on foot to go inside.
  - **NY Guns:** pistol, SMG, shotgun, rifle and rockets, with ammo.
  - **Corner Mart:** snacks, hot meals and first aid kits for health.
  - **Pawn & Loan:** cheap used guns, or sell all your guns for cash.
  - **Motor Sales:** buy a car from a hatchback ($1,500) to a supercar ($25,000). It's parked out front
    when you leave.
- **Each shop is a pre-rendered room** with a clerk behind the counter: brick and pegboard at the gun
  shop, stocked shelves and fridges at the mart, guitars and TVs at the pawn shop, and a red sports
  car in the showroom.
- **Robberies (free roam only, never during a job):** with a loaded gun, choose ROB THE PLACE. The
  clerk puts his hands up. Hold A to keep him covered while the cash piles up; lower your gun and he
  hits the alarm. At a gun shop, he grabs the shotgun under the counter instead. Run out with B and
  you get 2 or 3 stars, depending on the take. A robbed shop has no cash for 4 minutes.
- You can't go into a shop while you're wanted ("lose the cops first").

## What's new in v0.30
- **The map is much bigger.** The city went from 8 x 8 blocks (527 m across) to 20 x 20 blocks
  (1.3 km across), about 6 times the area. The whole island, with its coast road, is about
  4.7 times bigger.
- **Six districts:**
  - **The Docks and Old Town** (north-west): the original city, where Act One plays.
  - **The river**: crossed by every east-west street on bridges, with quays along both banks.
  - **Harbor Park**: a belt of parks south of the Docks.
  - **The Heights** (south-west): low rowhouses, lots of parks and trees.
  - **Downtown** (north-east): glass towers, tallest in the middle.
  - **The Industrial port** (south-east): big warehouses and sheds.
  - **Gull Island** (far south-east): the half-built casino strip, across its own channel.
- The river and the island channel run out to the sea under the coast road. The radar shows
  water and parks.
- **More pickups:** about 100 new weapon and health pickups across the new districts, with
  weapons to suit each area (rifles and rockets on Gull Island, SMGs downtown, and so on).
- **Parked cars now follow you around the city** instead of all sitting in one corner.
- Mission 6, Special Delivery, now ends at the **west** coast road. The east coast is now much
  further away.
- Frame rate holds: 19.2 fps on the benchmark (19.0 before).

## What's new in v0.29
- **The hero is now called Nick Melnyk** (born Mykyta). Same Ukrainian army sergeant and the same
  story with Uncle Bohdan; the dialogue and `STORY.md` use the new name.

## What's new in v0.28
- **Uncle Bohdan replaces the sister.** Taras flies to New York when his uncle Bohdan stops
  answering. Bohdan runs a car shop on the waterfront, *Bohdan's Auto*; Moran's men have put him
  in hospital, and Moran says he owes $10,000 or the shop is his. Marta is now Bohdan's foreman
  (the repair garage is his shop), and Rudy's reveal ties the sunken *Lucky Marie* to Bohdan's
  best friend Sal. Act One's dialogue and the 40-mission plan in `STORY.md` are rewritten to match.

## What's new in v0.27
- **New hero: Taras Melnyk**, a Ukrainian army sergeant. When his sister Ana stops answering her
  phone, he flies to New York to find her on the city's old waterfront. Sal, the old
  tug captain Ana lived with, is dead (his boat, the *Lucky Marie*, sank) and left her his house.
  Loan shark Victor Moran says Sal owed him $10,000 and comes for the house, so Taras pays.
- The game is now set in **New York** (the Steel Harbor name is gone, title screen included). Act One's dialogue
  and the story plan in `STORY.md` are rewritten to match.

## What's new in v0.26
- **New hero and story** (the hero was replaced in v0.27).
- **Act One rewritten.** The nine jobs play the same, with new dialogue: the ledger proves Moran
  invents debts to take waterfront homes, Sal's deckhand Rudy reveals Moran's men sank the
  *Lucky Marie*, and the ending points at the real villain, Councilman Pryce.
- **The full story is planned** in `STORY.md`: 4 acts and 40 missions (about 6 hours) across
  Docks, Downtown, the Industrial port and Hills, and Gull Island. Acts Two to Four get built as
  the map grows.

## What's new in v0.25
- **Reworked people.** The player and every pedestrian were rebuilt:
  - The lumps on the arms are gone. Each shoulder had a ball on top that stuck up like a pad, and
    the hands were thin flat ovals that poked out sideways. Shoulders now slope down from the neck,
    and the hands are rounded fists.
  - Less lanky: fuller arms, legs and chest, broader shoulders, slightly shorter legs, a shorter
    neck and a slightly bigger head.
  - Less stiff: arms now swing opposite to the legs, as people really walk (before, each arm
    swung forward with the leg on the same side, like a robot march). The hips and shoulders turn
    against each other with every step.
  - Running uses bent elbows that pump forward and back, instead of one arm folding back to the hip.
- **Weapon stances.** Each gun now has its own pose when you fire:
  - Pistol: one hand out.
  - SMG: held compact at the chest with both hands.
  - Shotgun and rifle: butt against the shoulder, left foot forward. The rifle has a scope and the
    shotgun a pump.
  - Rocket launcher: an olive-green tube resting on your right shoulder.
- **New gun sounds.** Every gun was re-voiced:
  - Pistol: snappy, with a tinkle of brass hitting the pavement.
  - SMG: tight, so bursts stay crisp.
  - Shotgun: a deep blast and a pump rack after each shot.
  - Rifle: a hard crack, a long echo and a bolt cycle.
  - Rocket launcher: its own launch thump with a rising motor whistle (it used to borrow the
    shotgun sound).
  - Also new: a click when you run dry, and a clack when you switch weapons.

## What's new in v0.24
- **Faster.** About 4% more frames per second on the standard test drive (18.1 to 19.0 fps), with
  nothing removed: the same number of people, cars and props, and the picture is pixel-for-pixel
  the same apart from sprite edges that move by at most one pixel from rounding.
  - Sprites are placed on screen with multiplies instead of divides, drawn with fewer checks per
    pixel, and sorted by depth with smaller keys.
  - Street lamps are sorted into map blocks, so each frame only checks the lamps near you.
  - People only do the exact car-collision test when a car is within a few metres.
  - The minimap draws its round frame and its map in separate passes (the output is identical).
  - The sky gradient table moved to fast memory.

## What's new in v0.23
- **Smoother people.** The player and pedestrians now face 16 directions instead of 8, so they turn
  smoothly instead of snapping in 45-degree steps; walk and run cycles have 12 frames instead of 8;
  the run has natural pumping arms (no more stiff forward arms); pedestrians turn corners gently
- **Ragdolls.** Someone hit by a car is thrown with the car's speed, tumbles through the air,
  bounces off the road and off walls, and slides to a stop before lying still. Shot people stagger
  and fall instead of dropping instantly
- **Cars look like real cars.** Modern curved bodies (rounded roofs, raked windscreens, rounded
  noses), bigger wheels that fill the arches, a lower stance, fender bulges on the sports cars
- **New headlights, a different design for each vehicle:** wrap-around composite lamps on the
  cop/taxi sedan, pickup, wagon and van; teardrop projectors on the compact, luxury car and minivan;
  twin round lamps on the hatchback; pop-up headlights on the 90s coupe and the supercar; quad round
  lamps on the muscle car; stacked lamps on the SUV and box truck; slim projectors on the tuner. They
  sweep up toward the outside, so they never look droopy
- Cutscene portraits are switched off for now: the dialogue box shows the speaker's name and lines

## v0.22
- **New cutscene portraits:** the faces in the dialogue box are now bigger (64x64) anime-style pixel
  art with cel shading, big expressive eyes and proper hair, using up to 160 colours each instead
  of 15
- Faces are soft and rounded: full cheeks and a rounded chin

## v0.21
- **Rocket launcher.** Rockets fly where you aim (they lock onto the nearest car ahead), and a direct
  hit sets a car ablaze; the blast catches nearby cars and people. Four launchers around town, one a
  block from the Eastside Kings' corner (job 4). 5 rockets per pickup; rocket ammo is saved
- **More weapon pickups:** 52 now instead of 24, mostly guns. The minimap shows the ones within
  range: a cyan pistol badge for guns, an orange one for rocket launchers, a red-cross first-aid
  box for health
- **RPG-style cutscenes:** the person talking appears as a framed face portrait next to their lines
- **Cats!** Orange tabbies, black cats and grey cats roam the sidewalks. They wander, sit, bolt when
  you run at them or a car comes close, and meow when you walk up to them. Nothing hurts them
- **Loading a save** puts you back in the car you saved in, or on foot with no car (it used to give
  you the starter car every time)
- **Cars that explode with you inside now kill you.** When your car catches fire you always get at
  least 4 seconds, and you can bail out (R) at any speed. A crash on its own still never kills you
- No more sound when your wanted level goes up
- Pause menu shows "RADIO: OFF" instead of "RADIO: RADIO OFF"

## v0.20
- **More realistic cars.** Every car model was reworked:
  - Rounded roofs, hoods and trunks (they curve down to the sides instead of being flat slabs)
  - Side mirrors sit on the doors instead of floating next to them
  - Every car has a rear windshield now, including the sports coupes and muscle cars whose sloped
    rear glass used to be painted over, and the cargo van (windows in its rear doors)
  - Windows show a faint sky reflection instead of looking like black holes
  - A solid dark shadow right under each car, so cars sit on the road instead of floating
  - Fixed rendering glitches on the back of every boxy vehicle (vans, SUVs, wagons, minivans,
    hatchbacks): their rear windows and tail panels used to show swirly noise
  - Pickup: a clean open bed with a proper cab back wall and rear window (the old one had a raised
    slab in the bed and streaky noise behind the cab). Box truck: a real cargo box behind the cab
- **Faster.** About 27% higher frame rate on the same drive (14.4 -> 18.2 fps; most frames now run
  at 20 fps), cutscenes 10 -> 15 fps, title screen 10.5 -> 13 fps, and no more slowdown to 9-11
  fps on the coast road
- **Five radio stations.** Press Up / Down in a car to change station (or pick one in the pause
  menu); the station name shows when you change it or get in a car:
  HARBOR FM (synth-pop), KICK 104.5 (club house), IRON 97 (rock), LOW END 88 (hip-hop),
  SMOOTH 101 (late-night jazz)
- **New sound effects:** radio tuning static, engine cranking when you get in a car, breaking glass
  on hard crashes, a pickup chime, a cash register at Marta's garage, a two-tone alert when your
  wanted level goes up, a jingle for a finished job and a sad one for WASTED / BUSTED / failed jobs,
  a yelp when someone goes down, and bullets pinging off cars and walls
- Fixed a sound bug: after the first gunshot, two sound voices kept running forever (a faint hiss
  that also cost CPU time)

## v0.19
- **New story and missions.** The races are gone; all nine jobs are now crime jobs, tied together by
  one story (see the table below)
- **Cutscenes.** Every job starts with an in-engine cutscene at its marker: letterbox bars, the
  mission giver standing in the street facing Eddie, an establishing shot, then over-the-shoulder
  cuts to whoever is talking. The game opens and ends the same way
- **Objective text moved** up into the sky, off the road, and the checkpoint counter is gone
- Button taps are latched every screen refresh, so a quick press in a cutscene or menu is never lost

| # | Job | Giver | What you do | Pay |
|---|-----|-------|-------------|-----|
| 1 | Hot Wheels | Marta | Steal a yellow supercar and bring it to her garage | $500 |
| 2 | Candy Run | Jinx | Collect a package at the docks; the cops see the handoff; get it to the club in 100 s | $800 |
| 3 | The Bookkeeper | Moran | Kill the bookkeeper in the suit and get past his three bodyguards | $1,500 |
| 4 | Wrong Corner | Moran | Burn the Eastside Kings' three cars on Moran's corner while they shoot back | $1,800 |
| 5 | Dirty Blue | Shaw | Kill two honest cops at the old mill, then lose the 3-star heat | $2,200 |
| 6 | Special Delivery | Moran | Drive a van of product to the east coast road in 90 s | $2,500 |
| 7 | The Ledger | Jinx | Moran's men come for Jinx: kill all three, lose the cops, get to the safehouse | $3,000 |
| 8 | Cash Run | Marta | Ride Shaw's SUV until he bails, then finish him (or just wreck the SUV) | $3,500 |
| 9 | Last Call | Rudy | Take Moran and his guards down at the old pier, with cops on the way | $10,000 + ending |

## v0.18
- **Car crashes at high speed:** car movement is now split into small sub-steps whenever anything
  nearby is moving fast, with collisions checked after each one, so a fast car can no longer skip
  through another car between frames (tested: 0 pass-throughs in 120 high-speed crashes, versus 5
  before, and every crash now registers)
- **Smoother ground:** the road near the camera is drawn at full horizontal detail again, so lane
  lines and crosswalks no longer break into chunky blocks
- **Rear windows on every car:** hatchbacks, wagons, SUVs, minivans and pickups now have dark rear
  glass; upright glass no longer shows noisy sky reflections

## v0.17
- **Saving fixed.** Saves were being written, but a checksum mismatch made the game reject them on the
  next boot, so CONTINUE never appeared. Saves now load correctly. The game also autosaves after
  every completed job (manual saves still aren't allowed during a job or a police chase)
- **ROM is 42% smaller** (24.8 MB down to 14.3 MB): cars are left/right symmetric, so only half of
  the view angles are stored and the rest are drawn mirrored; unused terrain height data removed
- **Faster:** about 13-16% higher frame rate (often 16-19 fps instead of 13-15), from cheaper ground
  drawing near the camera, fewer divisions in wall and sprite drawing, and a faster minimap
- Cars now have real windscreens and rear windows (dark tinted glass) instead of body-coloured ones

## v0.16
- Smoother car rotation: cars now have 64 view angles up close (was 32), at the two nearest
  camera elevations, so they turn smoothly instead of snapping
- 7 new car types (26 car sets in all): long-roof station wagon, tuner coupe with a big rear wing,
  long luxury sedan, minivan with roof rails, cab + cargo box truck, 70s land yacht with a vinyl
  roof, and an ambulance. They all appear in traffic and parked around the city
- Car collision sizes now come straight from each model's real dimensions

## v0.15
- Title screen artwork: an original slanted "sunset chrome" GTA wordmark with a heavy outline and
  drop shadow, and stylized menu labels (NEW GAME / CONTINUE / PRESS A), in place of the pixel font
- All cars rebuilt from scratch (`tools/cars3.py`) in a pre-rendered handheld style: boxy shapes
  typical of each car type and era, made with real-world sizes, sharp edges, high-contrast
  lighting with shadowing in tight spots, glossy reflections and a dark outline. The lineup:
  90s compact sedan, long full-size sedan (also the taxi and police car), boxy hatchback,
  80s wedge coupe, mid-engine exotic, classic long-hood muscle car with a hood scoop,
  boxy SUV, square-body pickup and a box van. All of them are original designs that look like
  real cars without copying any real model

## v0.14
- The title screen just says GTA, in the game's own pixel font
- Vehicle damage: crashes, rams, gunfire and blasts wear cars down. The car's condition shows as
  a bar under your health. Damaged cars smoke, then catch fire, then explode about 5 seconds later,
  leaving a burnt-out wreck that smoulders
- Explosions: a fireball and smoke cloud with a big boom. They set nearby cars burning (chain
  reactions), kill people close by and hurt you if you're on foot nearby
- If your own car blows up with you inside, you're thrown clear and hurt, but never killed:
  crashes still can't kill you. Get out when it starts burning (R)
- With nobody in your sights, you shoot the car in front of you. Shooting police cars raises
  your wanted level
- Marta's garage repairs your car if you stop in front of it ($100, or $300 if it's burning)
- Burning traffic stops and the driver bails out. Wrecked traffic is replaced once you're far away
- Missions: wrecking the supercar or the delivery van fails the job. Blowing up Shaw's SUV
  also finishes him

## v0.13
- Renamed to **Gameboy Theft Auto**. The title screen has a city flyover, NEW GAME / CONTINUE
- Story: Eddie Vance comes to Steel Harbor to work for his cousin Rudy, finds him gone, and
  inherits a $10,000 "debt" to the loan shark Victor Moran. Marta (garage owner) and Jinx
  (street racer) help him, and Detective Shaw is Moran's man on the force. Each job opens with
  story dialogue (A to advance), and there's an ending
- 9 missions (was 4): Hot Wheels, Street Race, The Bookkeeper, Heat, Special Delivery (timed
  van run to the coast), The Ledger (lose the cops, reach the safehouse), Cash Run (ram Shaw's SUV
  until he bails, then stop him), Coast to Coast (timed checkpoint run round the island),
  Last Call (finale at the old pier)
- Pause menu (START): resume, save game, radio on/off, quit to title. SELECT+START still toggles
  the fps counter
- Save system: 32 KB battery SRAM (the ROM carries the SRAM_V113 tag, so emulators and flash carts
  give it a save). You can't save during a job or while wanted. CONTINUE puts you back on foot
  where you saved, with your money, guns and story progress
- Crashing no longer hurts you; only gunfire and being hit by cars on foot do
- Carjacking: stealing a car out of traffic pulls the driver out, and they run off shouting

## v0.12
- Much faster: about 13-16 fps in town in the cycle-counting profiler, vs 10-14 for the v0.6 build
  ("steelharbor4"). To get there: the ground is flat again (the hills in v0.11 were what made it
  crawl), the sound mixer moved to fast RAM, HUD text is drawn with hardware sprites, the radar uses a
  prebuilt island map, the sky only draws where it shows, and game logic runs while the previous frame
  waits for its screen flip. The curvy coastal road, beaches and coast traffic stay
- Car models rebuilt: rounded body sections (soft shoulders, tucked rockers, rounded corners), curved
  greenhouses, glass with depth and reflection streaks, larger wheels, bigger and clearer lights and grilles
- Two new guns: shotgun (spread that can drop a small group at close range) and rifle (long range,
  hits hard). 24 pickups around the city instead of 10. The pistol, shotgun and rifle are semi-auto
  (one shot per press of A), the SMG is fully automatic. L cycles through the guns you have ammo for
- New gunfire sound for each weapon (sharp crack, body, low boom and a room tail). Cops' shots get
  quieter with distance
- `tools/gbaprof.c`: a small headless GBA interpreter with rough cycle counts, used to measure fps
  and profile ROMs

## v0.11
- Terrain: the island now has real elevation. The city sits on gentle rolling hills (streets
  rise and dip, building lots are levelled pads), and around it there is a ring of wooded hills
- A winding coastal road loops the whole island. It climbs and falls along the shore with
  beaches and sea on one side and hillside on the other, and has dashed centre lines, edge
  lines, gravel shoulders and street lights. Connector roads link it to the city
  (roads 2 and 6 on every side)
- Traffic also drives the coastal loop when you're near the edge of town
- Cars feel the hills: gravity pulls along the slope (parked cars hold still). The camera
  follows the ground and pulls in when a bank is behind you
- The sea is solid, so you get pushed back to shore. The radar shows the coast road, beaches,
  grass and water

## v0.10
- Car bodies rebuilt to read as conventional cars: crisper panels and creases, separate front
  and rear bumpers (chrome on the full-size sedan and pickup, black on the SUV and van, body
  colour with a seam on the rest), front plates, side mouldings, black wheel-arch trim on trucks,
  mirrors on the doors
- Each type has its own lighting: rectangular lamps with amber markers, projector lamps,
  twin round lamps, stacked truck lamps, square SUV lamps, slanted sports-car lenses, ovals,
  quad lamps; chrome bar / slat / honeycomb grilles; bar, split, vertical, round and wide taillights

## v0.9
- Car lineup grounded in real-world vehicle types (all original designs): compact sedan,
  hot hatch, full-size crew-cab pickup, big full-size sedan (also the police car and taxi),
  mid-size two-row SUV, front-engine sports car, compact sports coupe, pony car, delivery van

## v0.8
- Four facade styles: brick tenements (sash windows, lintels, sills), brownstones (tall narrow
  windows, stone lintels and sills), office towers (ribbon glazing with mullions and spandrels),
  modern concrete (wide windows); striped shop awnings; dark plinth at street level
- Clouds that scroll with the camera; deeper blue sky
- Street props: traffic lights with mast arms over the intersection, fire hydrants, trash cans,
  benches, street trees in sidewalk tree pits, wooden water towers on older rooftops
- Manhole covers and tree pits in the street texture

## v0.7
- New collision: every car is a box sized to its model. Car-to-car hits use a separating-axis
  test, push both cars apart, exchange an impulse and spin them when hit off-centre; walls
  bounce you at the right angle and building corners can't be clipped; people are tested
  against the real car outline
- New original everyday vehicles: compact sedan (your starting car, bright metallic blue with
  silver multi-spoke wheels and red calipers), pony car, hot hatch, full-size crew-cab pickup,
  delivery van

## v0.6
- Big performance pass: walls drawn as vertical runs per facade band with inverse depth
  interpolated (no per-column division); near street rows rendered at half resolution;
  collision, HUD and the building list in fast IWRAM; a faster divide routine; distant
  pedestrians and traffic updated at reduced rate; collisions only near the player; cheaper
  atan2; at most 64 sprites per frame
- Knocked-down people now lie on the ground properly (the pose was being rendered standing)
- BUSTED / WASTED screens

## v0.5
- Cars no longer look tilted: each car is pre-rendered from 4 camera heights (16/11/7/4 degrees)
  and the game picks the one that matches its real viewing angle
- New walk cycle (heel strike, knee lift, arm swing, feet locked to the ground) and a separate
  run cycle (forward lean, long stride, bent arms, airborne phase). Backward walking plays in reverse
- About 3x the pedestrians (42 on the street at once, kept around you as you move), 7 outfits,
  people run from gunfire; traffic doubled to 20 cars
- Police: patrolling beat cops and black-and-white patrol cars with flashing light bars and a siren.
  Crimes earn wanted stars (up to 5); more stars bring more cars. Cops ram you, jump out and
  chase on foot, and shoot from 2 stars up. At 1 star they try to arrest you. Stars fade if no cop
  sees you for a while
- Weapons: pistol and SMG with auto-aim, muzzle flash and gunshot sound. Pickups around the city
  for pistol, SMG and health. Health bar; you respawn at the hospital (KNOCKED OUT) or the police
  station (ARRESTED)
- Four jobs, started at yellow markers: steal a supercar and deliver it, a street race against
  two rivals through 7 checkpoints, a hit on a man guarded by armed bodyguards, and lose a
  3-star police chase. Money rewards
- HUD: rotating radar with job / checkpoint / police blips, money, wanted stars, health,
  weapon and ammo, job text, race checkpoint counter and countdown

## What's new in v0.4
- All cars rebuilt as realistic original designs, lofted from real side, plan and
  cross-section profiles: GT coupé (your starting car), mid-engine supercar, muscle car,
  sport compact, plus everyday sedans, a taxi and SUVs
- Greenhouses with A/B/C pillars and window trim, clear-coat paint with horizon
  reflections, LED headlights and taillights, grilles, shut lines, door handles, mirrors,
  multi-spoke wheels with brake discs and calipers, wheel-arch shading, anti-aliased edges

## v0.3
- Natural-looking people: anatomically shaped bodies (tapered limbs, shaped torso,
  shoulders, calves), faces with jaw, nose, ears, eyes, brows and mouth, real hairstyles
  (short and long), clothing folds, and a smoother walk cycle with knee bend, hip sway and arm swing.
  Five outfits (the player plus four pedestrian types)
- People and cars are drawn at the GBA's full 240-pixel horizontal resolution (the city
  itself still uses double-wide pixels for speed)
- Pedestrians hit by a car above walking pace are knocked down: blood spray particles,
  a pool that spreads over a few seconds, a knocked-down pose and a thud sound. Bodies clear after about 30 s
- Original street-racing cars: sports coupé with a wing and side vinyl, muscle car with
  hood scoop and racing stripes, hot hatch with a body kit, wing and flame vinyl. Low-profile tyres and spoked rims
- Street-racing handling: the car keeps its own velocity and the tyres grip it back toward
  the heading, so it slides; handbrake drifts; nitro boost (top speed about 140 mph → 180 mph);
  the camera follows your slide and pulls back with speed

## v0.2
- Pre-rendered sprites of original 3D models, ray-marched with reflections, specular
  highlights and soft shadows: sedans, a taxi and SUVs in several paint colours (64 views each),
  the player and three pedestrian outfits with 8-direction walk cycles, trees and street lamps
- Buildings with floors, window bays with varied glass reflections, sills, storefronts,
  a band above the ground floor and cornices
- Textured streets (patched asphalt, worn tyre tracks, sidewalk slabs, curbs, crosswalks)
- Distance haze with dithered fog (4 palette levels blended so they look like 16)
- Traffic, about 25 parked cars (all enterable), pedestrians walking the sidewalks
- Sound: synthesised engine with a 4-speed RPM model, horn, tyre squeal, crashes,
  doors and footsteps (DirectSound), plus an original radio loop on the PSG channels

## Notes from the preview builds

These describe older versions and are kept as history. Car counts, frame rates, prices and controls in them are out of date.

### Camera settings and rendering

Driving starts in **Close**. On foot, a new game starts in **Medium**.
On foot, Close, Medium and Far zoom along the same sight line: 5, 5.6 and
6.25 metres back. Driving: 7.5, 8.4 and 9.5 metres back (since v2.3).
Use **Start → Options** to change either view, then save to keep
both settings. Older saves keep their previous distance for walking
and start in Close for driving.

Nearby facades now use separate left and right pixels for window frames,
brickwork and reflections. The texture generator prepares these pairs
from the source artwork so the GBA can draw them with a single halfword
store. Distant walls still use the smaller textures. The speed display
has new digits and the sky has a deeper blue gradient.

The skyline now samples a separate bearing for each pixel in a pair.
Look across the water for thinner bridge cables, deck lights and stepped
towers. Nearby solid lane lines and kerbs also get separate edge samples.
The ground renderer writes two rows together in the clear foreground.
Building visibility and wall projection skip redundant calculations.

#### Cars

All 39 cars use the original model shading, darker glass and solid contact
shadows. The sprite builder suppresses isolated paint speckles and trims
stray pixels from the compact minivan. The AE86 keeps its white body and
black trim. The widebody coupe uses the original blue-grey paint and has
its wing supports restored. Its full model replacement is still pending.

The Close camera uses 802 precomputed projections. All cars have straight
rear views, and the starter car has additional views for hills and turns.
When the angle, depth, relative height or visibility does not match, the
normal sprite renderer takes over. Cosmetic upgrades also use that path.
The build checks each encoded projection against its source on a solid
background.

#### Driving performance

The five daytime drives in Close averaged **30.14 FPS** over 600 frames,
up from 30.01 FPS. They used 1,189 refreshes, down from 1,194. Of those
frames, 45 took one refresh, 521 took two and 34 took three. The hill
bends remain the slowest daytime drive. The goal of 35 FPS requires
1,023 refreshes or fewer over the same 600 frames.

The GBA profiler uses a fixed simulation step. The table counts whole
display refreshes between flips because a page can change partway
through VBlank. Elapsed cycles across the five samples also give
30.14 FPS. Set `CHECK_FLIPS=1` to detect changes outside VBlank or
multiple flips within one VBlank. Hardware performance is unverified.

| Route | Frames | Previous FPS | Current FPS |
|---|---:|---:|---:|
| City | 96 | 29.40 | 29.40 |
| Hills | 76 | 30.47 | 30.67 |
| Cliffside | 76 | 33.88 | 33.88 |
| Gull Island | 186 | 30.03 | 30.19 |
| Hill bends | 166 | 28.66 | 28.82 |

Separate 186-frame checks used the same driving inputs. Each row is
excluded from the five-route average. Use the route name with
`ROUTE` in `tools/bench.sh` for both `--start-flags` and timing.

| Area | Route | FPS |
|---|---|---:|
| Industrial | `industrial` | 37.03 |
| Brookside | `brookside` | 30.77 |
| Seaside | `seaside` | 36.91 |
| Old Town | `oldtown` | 29.47 |
| Gull Island at dusk | `dusk` | 29.94 |
| City at night | `night` | 27.91 |

The retail ROM occupies **29,110,416 bytes**, down by 2,761,236 bytes.
The default build omits the old grid map’s radar, lane tables and
coastline data. The current map, sprites and textures are unchanged.
The build rejects padded images of 30,000,000 bytes or more.

The texture generator omits fine mip levels beyond their fog range. At
grazing edges the renderer checks the actual depth if interpolation
would select an omitted level. Paired wall samples use precomputed
pointers, and short camera turns reuse matching sky rows.

All 10,031 comparable framebuffer hashes and recorded car states
matched the preceding build across the eleven drives. A separate
city run matched 735 radar updates. A mixed driving, walking and
pause-menu run matched all 669 frames.

Street textures include fire escape ladders, recessed
door panels and garage windows, with less texture noise at a distance.

### Bay Two

Niko Belnyk arrives in New York with a brass key to his cousin Roman’s
garage. Roman is in hospital and someone wants the deed to the shop.
Start a new game to see their story from the beginning. Existing saves
continue at the same mission.

On foot, hold **Left** or **Right** while standing still to see Niko
from every side. Walk forward about 0.75 m and the camera begins to
swing behind him. Backing up keeps the viewing angle. Use **Start →
Options** to change the distance for the current mode.

### Waterfront visual update

The title camera glides along the waterfront. The city now has a 14-step
sky gradient, a suspension bridge on the horizon, stepped towers, stars
and warm windows after dark. Shop signs use hand-drawn lettering at half
resolution. A double yellow line separates traffic on wide roads.

The dashboard shows speed in MPH alongside shaded health and vehicle
condition gauges. Use **START** to see the new pause panel, map and stats.
Hold **SELECT** and tap **START** to show the frame rate.

For physical play, use the standard build with a 32 KiB SRAM save.
Keep a backup of any existing save before trying a new build. The cartridge
ID and save format are unchanged.

### Earlier development builds

#### Test 16 • Driving performance

The renderer prepares wall texture addresses and map chunk pointers at startup.
It draws nearby storeys and transparent sprite edges in batches, and skips
unneeded road calculations for single pixels beside buildings.

| Driving section | Test 15 FPS | Test 16 FPS | Frames taking four or more refreshes |
|---|---:|---:|---:|
| City | 18.99 | 19.50 | 14 → 9 |
| Heights | 19.82 | 20.26 | 6 → 2 |
| Cliffside | 21.51 | 22.04 | 2 → 1 |
| Gull Island | 18.99 | 19.39 | 37 → 30 |
| Heights bend | 19.07 | 19.56 | 23 → 12 |

These are the same fixed-clock emulator drives as Test 15. Car position,
heading and speed matched. All 209 sampled scenes matched outside the HUD
and radar, with differences in those areas in six captures. The standard
460-frame run including waiting and dialogue rose from 23.89 to 24.44 FPS.
Driving still falls short of 23 FPS. Physical GBA testing remains open.

#### Test 15 • Driving performance

The renderer draws four road samples together when they share a cell, skips
hidden ground samples, and looks up both wall fog variants at once. A 128 KiB
reciprocal table speeds up common divisions with an exact remainder correction.
When the camera stays still, the renderer can reuse the city background while
traffic, people and the HUD keep updating.

Measured with gbaprof and the same input script and game clock in both builds.
The standard run includes dialogue and waiting. The other runs measure the
driving sections only. A long frame takes at least four screen refreshes.

| Route | Test 14 FPS | Test 15 FPS | Long frames, before → after |
|---|---:|---:|---:|
| Standard, 460 frames | 19.05 | 23.89 | 115 → 67 |
| City, 96 frames | 18.26 | 18.99 | 26 → 14 |
| Heights, 76 frames | 18.91 | 19.82 | 14 → 6 |
| Cliffside, 76 frames | 20.63 | 21.51 | 4 → 2 |
| Gull Island, 186 frames | 17.92 | 18.99 | 61 → 37 |
| Heights bend, 166 frames | 18.16 | 19.07 | 48 → 23 |

The bend adds steering inputs to follow the curved street over a hill.
The moving sections still fall short of the 23 FPS minimum. Physical GBA
timings are unverified.

To repeat a drive, set ROUTE to standard, city, heights, cliffside, gull or bend.
Rebuild after changing the start location. Use a separate save for test ROMs.

```sh
export ROUTE=bend
EXTRA_CF="$(tools/bench.sh --start-flags)" ./build.sh
tools/bench.sh
# Optional trace of frame index, cycles and slot-zero car x, y, heading and speed in Q8
TRACE_CAR="$(llvm-nm build/steelharbor.elf | awk '$3=="cars" {print $1}')" tools/bench.sh
# Automated hardware test, upper-left result in tenths of an FPS
EXTRA_CF="$(tools/bench.sh --hardware-flags)" ./build.sh
```

#### Test 14 • Centered on-foot camera

Close, Medium and Far now follow directly behind the player. The camera
sits a little higher and farther back. The player is rendered from 26° above,
with the rear view facing straight ahead. Driving is unchanged.

#### Test 13 • Street cast, falls and shoulder camera

All 12 street NPC sets have new near and far sprites. Look for details like
the officer's cap and badge, the suit and tie, and contrasting sleeve bands.
During a tumble, the knees tuck and the arms move independently. A backward
landing now keeps its direction through the slide and into the resting pose.

On foot, **Start → Options** still offers Close, Medium and Far. The camera
sits higher and six degrees toward the right shoulder, with the player slightly
left of center. The player sprites are rendered from 22° above instead of 17°.
The driving camera and save format are unchanged.

The preview ROM is 28.10 MiB. The sprite packer shares repeated columns,
including the matching paint and trim tags for cars. Garage masks are decoded
on a cache miss. The collision grid stores four cells per byte. After an art
build, run `python3 tools/check_columns.py build` to compare every packed
sprite and vehicle material against the unshared data.

#### Test 12 • Street player redesign

The new street model has broader shoulders, a longer torso and a wider stance.
A folded red hood and contrasting sleeve bands make the upper body easier to
follow as the character turns. The new run cycle includes a bent supporting
knee, a heel lift and a brief airborne phase. Walking uses a wider arm swing.

Choose **Start → Options → Foot camera: Close** to inspect the model. Hold **Up** to walk
and **Up + B** to run. The new poses use the existing animation slots. Movement
speed, saves, the street cast and minigame models are unchanged.

#### Test 11 • Street player

The street player now wears a blue jacket with a contrasting collar, faded
jeans and leather boots. All 401 poses use higher-resolution sprites. The
revised stride gives the ankles more flex and the elbows more room to swing.
The player keeps the same outfit when knocked down. Try **START → OPTIONS**,
foot camera Close, and hold **Up + B** to see the run cycle.

This preview retains Test 10's pedestrians, props and cars. Golf and the other
minigames use their own artwork. Save data and controls are unchanged.

#### Test 10 • Camera options and garage customs

Open **START → OPTIONS** and press left, right or A to cycle through **Close**,
**Medium** and **Far**. Driving and walking remember separate choices. The chase camera pulls back
with speed and limits rotation during a slide. The camera can still move in near
walls and banks. Use **Save Game** to keep your choice.

Stop and open **START → GARAGE**. Select an occupied bay to work on the stored
car, or an empty bay to work on the car you're driving. Press **SELECT** to
open Customs. Up/down changes category, left/right changes the part and L/R
rotates the preview. **A** fits the entire setup and **B** cancels the preview.
Choose **Save Game** after fitting. Upgrades are free in this preview.

| Category | Choices beyond factory |
|---|---|
| Paint | Scarlet, cobalt, gold, forest, graphite, pearl, lagoon, tangerine |
| Wheels | Gunmetal, silver or bronze five-spoke rims |
| Body | Street (splitter, side skirts and diffuser), GT Wing, or Race Kit (both) |
| Engine | Stages 1–3, each adding 10% base acceleration and 3 m/s top speed |
| Suspension | Sport adds grip and tightens turns. Drift makes slides last longer. Ride height stays the same. |
| Brakes | Sport and race increase braking by 4 and 8 m/s² respectively |

Each bay and the active vehicle keep separate setups. The former roof, aero and combined options now select Street, GT Wing and Race Kit respectively. The AE86 still starts white.

#### Test 09 • Personal garage

Stop the car and open **START → GARAGE**. All six bays are available from the
start. Use left/right to select a bay, hold L or R to rotate the preview, and
press B to go back. In an empty bay the preview shows the car you can store.

| Press A | Empty bay | Occupied bay |
|---|---|---|
| Driving | Store your car and step out | Swap your car with the stored one |
| On foot | No change | Drive the stored car |

Stored cars keep their damage. For pickup or swaps, stand or park near a clear
street away from junctions. If no space is available, the car stays in its bay.
Jobs, chases, burning cars and vehicles in reserved police or mission slots
block transfers.

**Use START → SAVE GAME after changing your collection.** Saving is manual.
Older saves start with six empty bays. The garage has its own checksum, so a
damaged garage record leaves the main save readable.

#### Test 08

- **Harbor Lanes** shows all ten frames. X marks a strike, / a spare and - a miss.
  Move with left/right and choose hook with up/down. Press A to aim, lock and
  throw. B steps back before release. The pin deck shows estimated entry at
  the head pin using 70% power until you lock your aim, then live power.
  Red warns of a gutter. A tied game returns your stake.
- **The Velvet Room** has a free Dance Floor. Left/right picks a station.
  Press A, then tap the indicated direction as the white line crosses gold.
  Nine hits out of twelve restore up to 25 HP. B returns to the counter.
  In a private booth left/right switches performers during the same booking.
- **Cliffside** adds bowling, pool and Cliffside Classics. **Industrial**
  adds pool, **Brookside** adds Brookside Performance and **Seaside** adds
  bowling. Each new dealer has five models. The 37 original doors are unchanged.
- The 460-frame emulator drive averaged 19.19 fps using the preview assets.

#### Previous tests

Test 07 keeps the white AE86 and adds sky reflections to its windows.
Buildings have warmer sunlit walls, cooler shadows and illuminated shop signs.
The radar has an outlined arrow, the condition bar gets a car icon and the
cash display drops leading zeroes. The same preview drive measured 19.20 fps.

Test 06 moves the chase camera from 7.6 to 8.6 metres behind the car at rest
and up to 10.3 metres at speed. Walls can still pull it closer. The driving
view now has a distant skyline, layered clouds, worn lanes, cooler window
reflections and selective apartment lights. Dawn and dusk use a warmer sky.

Test 05 pulls the chase camera back, separates the boost gauge into eight cells,
and makes lane markings and kerbs easier to see. The vehicle art uses baked
window reflections. The starter liftback, Audi R8 and Ford Ranger Raptor also
get model-specific lamp positions.

The renderer prepares building visibility and sprite order while it waits for
the next video page. An extra 576 KiB in the map lets the game skip collision
checks across open ground. On the same 460-frame emulator drive, Test 03 ran
at 18.23 fps, Test 05 at 19.08 fps and Test 06 at 19.23 fps. These previews use remapped v2.1
people and props and car sprites generated from the current fleet sheets.
A full asset rebuild and a hardware check are still needed before release.

Choose **Minigames → Golf** at the title screen. Aim with left/right and select a club
with up/down. Press A to address the ball, then A to start, A to set power and A in
the yellow zone for accuracy. The whole yellow zone now gives a clean strike.
Wind and power above 100% can still bend the shot. The downswing is a little slower,
and slow putts can catch more of the cup's edge. Each hole shows only its own playing surface.

The preview also changes bowling aim and hook precision. Small lateral movements
accumulate during the roll, so a slightly off-centre throw can miss the pocket.

Run `tools/test_gameplay.sh` for the host gameplay tests. Use `tools/bench.sh path/to/game.gba`
for the standard 460-frame drive. For a dedicated automatic drive on hardware, build with
`EXTRA_CF="$(tools/bench.sh --hardware-flags)" ./build.sh`. Divide the F reading by ten
for fps. Rebuild without those flags for normal play.
