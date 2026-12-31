# GTA (Gameboy Theft Auto): New York — story bible (v3.1)

**The script itself is in `story/main.txt` (57 main chapters) and `story/side.txt` (7 side stories, 27 jobs).** Edit those; `tools/make_story.py` builds the game's data from them. Every character, name and line is original. The shape (an immigrant ex-soldier, a cousin with big stories, a hunt for a traitor, an ending with two prices) is a nod to the owner's favourite, GTA IV; the plot and dialogue are our own.

**Length:** an estimate, not timed: 8 to 10 hours for the main story, 12 to 14 with every side story.

## Premise
**Niko Belnyk** was a sergeant. In a town called Zorya his eleven men moved a museum's Scythian gold out of a war. Somebody sold the road they took. Three walked away: Niko, **Misha Drach** and **Taras Hnatiuk**, and one of the other two did it. Niko comes to New York because his cousin **Roman** writes of a penthouse and ten sports cars, and because the man he is looking for may be here too. The penthouse is a room over a garage. The ten sports cars are a loan shark's debt. And the gold is in the city.

Theme: **what a lie costs, who pays for it, and which lies are love.**

## Cast
| Who | What |
|---|---|
| Roman Belnyk | cousin; dreamer, gambler, owner of Roman's Auto and a roach named Steve |
| Marta | mechanic, Roman's girlfriend, later wife; runs everything |
| Jinx | small-time courier who never stops talking; the loyal one |
| Dee Okafor | reporter who dates Niko for a story, then becomes an ally |
| Victor Moran | loan shark |
| Zoya Gurova, "the Widow" | boss of the port; grandson Petya |
| Lev Sorokin | her right hand; the man who paid Taras for the road at Zorya and took the gold |
| Rico and Tomas Kane | the Heights: the son who kept the hill, the father who comes out of prison for it |
| Rudy, Danny and Ines Corvo | hothead, crooked police captain, tug captain |
| Cole Mercer | "the Office"; always has somebody in the room |
| Edgar Pryce | auctioneer who sells the gold for Lev |
| Carmine Bellosi, Ray Testa | the "sixth family" |

## The acts
1. **The Dream** (Old Town, with jobs in Downtown, Brookside and Seaside, 10 chapters): Roman's lies, Moran's debts, Marta taken as collateral, Moran's end.
2. **The Widow** (the port, 11): work for Zoya; Lev's forged tape; Niko is used to kill her; the garage burns; a first home in Brookside.
3. **The Hill** (the Heights, 9): Rico against Kane (**choice: RICO**); Dee's article; Mercer; Roman taken and freed.
4. **The Corvos** (Seaside and Downtown, 10): Rudy, Ines, Danny; First Harbor Bank; **choice: RUDY**; Misha is innocent; the gold turns up as lot forty.
5. **The Sixth Family** (the Cliffside, 8): Bellosi; the exchange on Gull Island; the gold hidden in Bay Two; Taras at the airfield (**choice: TARAS**). Lev was behind Zorya all along.
6. **The Price** (9): the ring; **Two Offers (SELL)**: sell the gold to Lev, or give it back to the museum. The wedding has a price either way: sell, and Lev has Roman shot; return it, and Bellosi's men kill Ines. The last enemy is Lev or Bellosi to match. An epilogue at the pier.

## Side stories
| District | Who | What it leaves you | Opens after chapter |
|---|---|---|---|
| Brookside | Father Ivo and his church | the corner store | 2 |
| Port | Marta collects ten real sports cars for Roman | a workshop | 3 |
| Seaside | Gus, an old boxer | the bowling alley | 5 |
| Gull Island | Buck, who shouts | the pool hall | 8 |
| Cliffside | Vivian, a movie star with four late husbands | the black tie | 11 |
| Heights | Luis, Kane's nephew | Kings green | 25 |
| Downtown | Ruiz of internal affairs (**choice: TRUTH**) | the grey suit | 35 |

What a story leaves you is the *ownership* (it pays you). **The minigames themselves are never locked:** bowling, pool, golf and the clubs are open in a new game and on the title screen. `mission_test` checks it.

## How jobs are written
See the top of `tools/make_story.py` for the format. A job is an intro, steps, scenes on the way (`~`), talk while you drive (`*`), and a scene after (`=`). `[SELL]`, `[!RICO]` and so on put a line or step under a choice.
- If the giver is named in the first drive or talks on it, they walk with you and get in your car.
- Side stories can be played at any time, also after the end: anybody who may be dead by then needs a flag on their lines (`[LOST]`: Roman has died).
- Text says what a car looks like, not what its `CAR_` name says (the names are from the first fleet): `CAR_MINIVAN_SILVER` is a delivery van, `CAR_BOXTRUCK_WHITE` the armored truck, `CAR_VAN80` an ambulance.
- **Cutscenes:** in-engine, letterboxed. Portraits stay off unless the owner supplies art.

## Systems
- **Title screen:** the owner's logo with NEW GAME, CONTINUE and MINIGAMES.
- **Pause menu (START):** resume, map, save, garage, stats, controls, options, quit to title.
- **Roman's letters (v3.11):** the 50 letters he wrote home and never sent, hidden in all eight districts; his lines are in `src/letters.h`.
- **The ending (v3.11):** after the last chapter the credits roll over the city, then your stats.
- **Saving:** three games on battery SRAM, plus an autosave after every job. Two copies take turns, so a save cut short never loses the one before. You can't save during a job or while wanted. Loading puts you back in the car you saved in, or on foot with no car.
- **A crash alone never kills the player**, but a car that blows up with you inside does (WASTED). A burning car gives you at least 4 s and you can bail out at any speed.
- **Car damage, from 0 to 1000:** smokes from 650, burns from 880 and then explodes. Gunfire, rams and blasts all count.
- **Repairs, parts and the garage:** at any workshop or safehouse; the pause menu's garage is for looking only.
- **Businesses** pay a twelfth of their price every four minutes of play.
