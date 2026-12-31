# Roadmap

Where the game stands at **v3.14**, what is still open and what could come next. What each version changed is in
`README.md`; how things work inside is in `CLAUDE.md`. The older plans are in this file's git history.

## Where it stands

The game is complete: it can be played from the title screen to the credits, and an automatic test player has finished every chapter and
every side job.

| | Now | Limit |
|---|---|---|
| Frame rate | 30 fps; the latest full measurements (v3.13, emulated) had under 0.1% late frames in normal driving, about 1.2% in five-star chases | 30 fps, with an even rhythm |
| ROM | 29.64 MB | 30 MB (our own limit; the console takes 32 MiB) |
| Fast memory (IWRAM) | nearly full | 448 bytes between the data and the deepest stack seen |
| Main memory (EWRAM) | 237 KB | 256 KB |
| Picture numbers | 16,382 | 16,384 |

About 350 KB of ROM is free. Anything that needs a lot of new art has to save room somewhere else first.

## Waiting for players

- **v3.14 on a real Game Boy.** The new running animation has only been tried in emulators so far.
- **Feedback on v3.13:** is the steering calm enough now, are the sound and music still harsh, and are the garages easy to find?

## Still open

- **Everybody else's run.** Only Niko has the new one. The others still turn their shoulders the same way as their hips.
  Fixing it means drawing all their pictures again.
- **The last late frames in five-star chases:** a big tree right in front of the camera, or a long fight with many police cars.

## Ideas, not decided

None of these is being built. They wait for the owner to pick one.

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
- All cars keep one look: the same light, glass and highlights.
