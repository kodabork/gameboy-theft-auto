# Roadmap

Where the game stands at **v3.17**, what is still open and what could come next. What each version changed is in
`README.md`; how things work inside is in `CLAUDE.md`. The older plans are in this file's git history.

## Where it stands

The game is complete: it can be played from the title screen to the credits, and an automatic test player has finished every chapter and
every side job.

| | Now | Limit |
|---|---|---|
| Frame rate | 30 fps; the latest full measurements (v3.17, emulated) had 0.2% late frames in normal driving, 3.6% in five-star chases | 30 fps, with an even rhythm |
| ROM | 28.45 million bytes | 32 million bytes |
| Fast memory (IWRAM) | nearly full | 1,056 bytes between the data and the deepest stack seen |
| Main memory (EWRAM) | 237 KB | 256 KB |
| Picture numbers | 16,382 (Roman's, Dee's and Marta's distant ones were reused in v3.16.1 and v3.17) | 16,384 |

About 3.5 MB of ROM is free. What could still be packed without any loss: the height and collision maps (0.2 MB) and the street
shading tables (0.3 MB).

## Waiting for players

- **v3.16, v3.16.1 and v3.17 on a real Game Boy.** They have only been tried in emulators so far.
- **The new controls on foot, the crosshair and free aim:** do they feel right?
- **Which songs stay.** There were two candidates for every station; the first of each is in the game.
- **Feedback on v3.13:** is the steering calm enough now, and are the garages easy to find?

## Still open

- **Everybody else's run.** Only Niko has the new one, made from motion capture in v3.16.1. The others still turn their shoulders the same way as their hips.
  Fixing it means drawing all their pictures again.
- **v3.16 costs about 1% more work a frame** than v3.15.1 (late frames in 18 test drives: normal 16 -> 27, five-star 265 -> 436 of 12,060; v3.16.1 and v3.17 are level with v3.16). To be won back.
- **The last late frames in five-star chases:** a big tree right in front of the camera, or a long fight with many police cars.

## Ideas, not decided

None of these is being built. They wait for the owner to pick one.

- **On the list (owner, after v3.16): getting into cars.** Doors that open, drivers pulled out, and the player climbing in. New pictures for people and doors,
  so it needs some of the free ROM.
- **On the list (owner): the club dancers.** Motion-captured dancing in which the whole body carries its weight, hair and costume following a beat late,
  a closer camera, and the clubs in the title screen's list of minigames. Stage costumes, nothing more explicit.
- **On the list (owner, after v3.16): voices.** People on the street say things when something happens (gunfire, crashes, being pushed, robbed or carjacked), and
  police have lines of their own. Enough different lines that they don't sound repetitive. About 3.5 MB of ROM is free.
- A 3D model for the car you drive: looked at and put aside
- Two players passing one Game Boy back and forth at bowling, pool and golf
- Taxi fares
- Playing finished missions again
- A police helicopter
- Boats: the yacht model exists, driving on water doesn't
- Car jumps over the tops of hills

## Decided: leave these alone

- Speed never comes from less: no shorter view, fewer people or cars, lower detail or lower resolution.
- No fast memory modes. They caused the crash after 15 to 20 minutes on real consoles.
- No outlines on people, cars, trees or props. No crosswalks, no paving lines, no sparkling water.
- People don't dive away from cars.
- The minigames are open from the start.
- Niko leans into a sprint only as seen from behind. From the side he runs as in the jog.
- All cars keep one look: the same light, glass and highlights.
