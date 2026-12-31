# Backstage access from ring matches

The user's wish (26 Dec): from any match whose ring can be left, walk up the ramp, press Y at the stage and be backstage; come back the
same way. The ring must stay as it was left (a TLC's ladders, tables and prize).

**The way:** the room is loaded as a hidden part of the ring arena's own stage. Nothing is unloaded for a trip.

## The plan for all of backstage (settled with Main 27 Dec; 2.3.0 waits for all of it)

A trip leads to one room so far, and the room's own code sleeps. Wanted: all five HCTP rooms or all nine of SYM's, with everything in them. The way: **our own
room code is told "yes" while the men are away** (`HctpRoomActive`, `HctpArenaLive`), not rebuilt piece by piece. At the ring it sleeps, it is not unloaded.
The game's own three questions stay no, with a narrow yes per place (the table in "Step 3"). One set per match.

| step | what | test | state |
|---|---|---|---|
| A | the full set in the merged file, hidden at the ring by a list of numbers. No memory for it: room 30 / 120 alone, logged, no crash. The kept files: say what they add up to, or keep three | HCTP's and SYM's set; two arenas, one of them with the most meshes; one on one and six men; to the end and a rematch; peak memory, load time, frame rate | written 27 Dec, syntax check and sizes offline only, **not built or played**: "Step A" below |
| B | the rooms' code awake, room 30 only: weapons lying there, what moves and breaks, sounds, music, effects | room 30's own rows in a trip; back at the ring nothing of it is left | first the sorted list of the places that ask (yes / no / only for the man in the room; what online has to agree on; where SYM's code answers differently), to Main, core and sym-code, **before any code**. The list is written (27 Dec: `backstage-access-B-list.md` in the HCTP chats' shared notes), no answer yet |
| C | the narrow yeses: the wall run and the room for a pair move; nothing else needs one | C1, C2 | - |
| D | the doors, all five HCTP rooms, bike and forklift too; the way back stays in room 30 | the world's rows in a trip | - |
| E | the same for SYM: Corridor first, then its other eight | SYM's rows | - |
| F | TLC, six men, a rematch from every room | rows F1 to F4, BC11 | - |

If A shows that something can't hold: tell Main, who goes to the user. No cut is settled here.

Settled with Main for B on (27 Dec):

- **The ring match's numbers go on in the room**: meter, damage, how long a man lies, reversals, the computer's specials. One match, one set of rules. Main tells
  the user, who may want it otherwise: so it is **one switch at one place**, never spread over the places that ask.
- Online, for later: the one number the host sends says the set and whether it is all rooms or one; the smaller of the two PCs' counts for both. The trip's
  start is an agreed step, not "my objects are loaded".
- Online, for later: the step check's sums for a room (`BackstageSums`, `src/hctp/match_sums.cpp`) are left out in a ring match: they ask for arena 78. With the
  access online they have to count while the room is awake, or two PCs could drift apart in the room and only be noticed at the ring.
- SYM's room 123: the line between room and arena goes by the room, not by z -157 alone (men on its train go out to z 323). Done on my side (27 Dec):
  `BackstageAccessRoomAt(base, x, z)`, the line and, past it, whoever is shut in on the train and what is within 20 of him. One more passes it (sym-rooms, from the logs of
  many hours of room matches): in the Parking (126) a man's body, not his place, walks out to z -111 in gate act 12912: he counts as well. Nobody and nothing else came past -169.
  Thrown weapons weren't looked at.
- SYM's wall bytes and objects (sym-rooms, 27 Dec): walls FF and ED, climb bytes FE, FD, FB, F7, F4 as in HCTP's rooms, 00; the ring's own F5 and F9 are plain walls there.
  All objects are of type 23, three of 2011's own of type 0. So SYM's rooms need no other yes than the two of step C. ("13000 and up" were motions of objects, not surfaces.)
- **Step E, my half (27 Dec, by reading, not built or played):** SYM's rooms run their own code under the same `SVR2011_TEST_BACKSTAGE_ROOM=1`, but only once SYM's code
  has its `sleep` (RoomGame): without it the log says so and the room stays a place to fight in. Awake, SYM's camera is stepped by the room's own code only, with each room's
  `cam` line; the grid takes all rooms; the alarm's red is no longer kept as the ring's own light; nobody goes back to the ring while a man is shut in on the train.
  What SYM's own files need is in the shared notes, `backstage-access-E-sym.md`.
- Order: first the four names (MATCH, LOADED, AWAKE, HIS) with no change in play. **Written 27 Dec** (syntax check only): `HctpRoomMatch`, `HctpRoomLoaded`,
  `HctpRoomActive`, `RoomMan`, with `RoomNumbers` (the one switch for the numbers) and `RoomRow`, all in hctp/hctp.h and room_data.cpp. In a ring match all say no
  unless `SVR2011_TEST_BACKSTAGE_ROOM=1` is set (`BackstageRoomCode()`; **since 28 Dec it is on in every match with access, `=0` turns it off**), and then only for HCTP's way: sym/ is untouched (step E).
- **Room 30's own code in a ring match** (B3 by hctp-core, B4; written 27 Dec, syntax check only). `RoomLoad` reads the room mod as the match is placed; `RoomWake` in the
  black of the arrival, which stays until the room's 30 set-up updates are done (180 at most); `RoomSleep` in the black of the way back, and first of all when a scene or
  a new start ends the trip.
  - **Who counts:** `RoomChar(base, i)` in place of the people's table in the room's loops: a man who waits at the ring, the referee, the announcers and one not in the match
    yet are not there for the room's code.
  - **Objects:** `FindRecord` takes only one of package slot 2. `ShowRoom` asks `RoomRecord` what the room's code shows (a broken piece hidden, the shadows under weapons
    there). A stage model's number through `StageModel`. `HctpWorldVisibility` (models 0 to 199 off) never in a ring match.
  - **Light:** a change by one of the room's objects goes by the flat 2, not by the arena's own fill, and is never kept as the ring's own.
  - **The camera** of the match is the room's own (rides, shakes); the three rarer views as before.
  - **At the ring:** loose weapons there are left alone, the fight box is put back.
  - **Shut:** the ways to the other rooms, on foot and on wheels (step D). The gate back comes before an object in reach.
  - **Going back:** a man up on something in the room doesn't hold the others up any more: he is stood up. A hold or a cover does, as before.
  - Numbers (meter, damage, lying, reversals, HCTP's stances by health) stay the ring match's.

| row | what | pass |
|---|---|---|
| B1 | one match in HCTP's room 30 and one in SYM's 120 on the build with these names, as before: weapons picked up and thrown, a climb, a whip, a finisher, a win; then a ring match with access, one trip | as on the build before: meter, damage and lying times in the log of the same size, the victory scene plays; the trip as in A1. Nothing new is to be seen |
| B3 | `SVR2011_TEST_BACKSTAGE_ROOM=1`, HCTP, arena 1, one on one, one trip of a minute or more, then the match to its end at the ring | log: `the rooms are loaded with a ring match`, `room 30 awake at match frame .. (first arrival, .. weapons)`, `room 30 asleep`; the picture comes only when the room stands whole (no broken pieces over whole ones, no shutter doubled); its weapons lie there; back at the ring weapons, light, camera and models as before; no `isn't set up after 180 updates` |
| B4 | B3 by hand in the room: pick up and throw its weapons, climb the cage and the crates, break the roof, the button and the cart, the forklift, a man into the fence; walk to the other gates (no prompt there); then the gate back while one stands on the roof | all as in the room's own match; "BACK TO THE RING" shows at the gate and stays; the man from the roof stands on the stage with the others |
| B5 | B3 with two trips, the second after something was broken; then RESTART MATCH from the room, and a rematch with a trip | the room is new each time, its weapons lie there again, no more of them at the ring; `first arrival` after the restart and in the rematch, `a later arrival` on the second trip |
| B6 | B3 as a tag match, partners on the apron, and with an ally who comes in | who waits stays where he is and isn't moved, dropped or hit by anything of the room's; the ally comes when they are back |
| B7 | without the variable: BC1 and BA21 again; and a room's own match (30, 31 with the bike, 120) | nothing new |
| B2 | a log only, in any ring match with access (A1 to A4 have it): two lines `finds - ` a few seconds after the bell. HCTP and SYM, and one arena with objects of its own (a line `slot 1:` in `at the ring`) | read, not passed or failed: how many of the room's records the game's search would take from the arena, and in which place of the banks the room's motions are. `no motion .. in any bank` would stop step B: tell doors |

### Step C: the game's own narrow yeses (27 Dec: read and written, syntax check only)

The table in "Step 3" was made before the rooms' own code ran in a ring match. With it awake (B4), little of the table is left for HCTP's rooms, by reading:

| asked in | now |
|---|---|
| running into a wall, `sub_82305A48` | **yes**, for the man in the room. It is the case for walls of the kind 237 only: six in room 34, left to 2011 by our wall climbs |
| room for a pair's move, `sub_8229F8F8` | **yes**, for the man in the room: when no place round him is free it also tries round his opponent |
| whip, `sub_822E1268`, `sub_8231C398` | no need: act 8030 is taken for everybody outside the ring (+444), which the men in the room are; the aim is our own (`AimWhip`) |
| objects, `sub_822E35E8`, `sub_824B2C90`, `sub_824B3480`, `sub_821916C8`, `sub_82306110`; the computer's search for them, `sub_82801810` | no need: they look for elements of the types 21, 31 and 33, or for 2011's own set-up weapons; all of HCTP's are type 23 and played by our own code. In `sub_822E35E8` a yes would also turn a grapple from behind into 7400 |
| the zone (+1808), `sub_8220D7F0`, `sub_82210D58`, `sub_82217288` | stay no: the ring match's holds go by it, and pins and submissions count in the room |
| the computer's box, `sub_8281FAE0`, `sub_8281FA58` | stay no: walls round arena 78's middle; the room's grid has its own |
| `sub_82805DA8` | **yes** since 28 Dec, for the special referee in the room: one thing his AI can set out to do, which 2011 keeps from him backstage |
| `sub_82801AA0` | stays no; what the computer does with the answer isn't read |

One place in the code for both: `BackstageAccessYes` (backstage_access.cpp). SYM's rooms: to be read again in step E.

| row | what | pass |
|---|---|---|
| C1 | with D open: run, and be whipped, into the walls of room 34 | he stops at the wall as in the room's own match, no act 664 |
| C2 | in room 30: whips in all directions, grapples close to walls and in corners, a grapple from behind | whipped where the stick points, not towards ropes; a move near a wall starts beside it, not in it; the back grapple is the man's own |

### Step D: the doors to HCTP's other rooms (27 Dec: written, syntax check only)

Behind the same variable, `SVR2011_TEST_BACKSTAGE_ROOM=1`, and only with all rooms in the arena's file. The room's code changes the room itself (`SwitchRoom`: its triangles,
records, weapons, props). What the ring match has to do with it, in backstage_access.cpp and way_grid.cpp:

- **Shown and hidden:** all rooms of the mod are read at the stage's load (`g_world`); `FollowRoom` takes the one the room's code is in. With it go its models, its objects, the
  number the camera is asked with, and the triangles the grid is marked from.
- **Near walls** (`behind`): shown while `BackstageRoomBehind(true)` stands, for a door scene or a fixed camera.
- **The computer's grid** gets memory for the largest room at the match's load and is laid over the new room at the grids' own step (`BackstageAccessGridStep`). Too little
  memory: only the way's room has one, and the log says so.
- **The way back** is in room 30 only, and shut while a door scene, a ride through a way or an arrival behind a door is under way. (`SVR2011_TEST_BACKSTAGE_BACK` leaves from any room.)
- **The camera** takes the `cam` line of the room they are in (`SymParams`); without one, room 30's numbers.
- **Open:** `BackstageRoomWays()` says when the doors and the rides may be used (`UpdateWorld`, by hctp-core, 5cc0ac77).
- **Leaving from another room** (a scene, a restart, the end): `RoomSleep` sends a bike or forklift home first and ends a door scene that was cut short.
- **Left as it is:** while a door scene runs, a man who waits at the ring has a dead pad and START opens no menu.

| row | what | pass |
|---|---|---|
| D1 | a trip, then 30 to 32 and back, 30 to 31, 31 to 34, 34 to 33 and all the way back to room 30, then the ring | `room .. is shown now` each time; only that room is seen, nobody stands on or walks into anything of another; the door scene has its near wall; no prompt for the ring but in room 30 |
| D2 | D1 against the computer | he follows through the doors; `the computer's grid has the room's walls` after each change; he walks up to a man who stands far off in every room |
| D3 | the bike, then the forklift, from 31 to 34 and 33 and back | as in the rooms' own match. Then: ride the bike to 33, `SVR2011_TEST_BACKSTAGE_BACK` there, a second trip, into 31: one bike, in its own place; the same with the forklift |
| D4 | the match won in room 33; RESTART MATCH from room 33; `SVR2011_TEST_BACKSTAGE_BACK` in room 33, then a second trip | the ring as before each time; the second trip starts in room 30, all of it new. RESTART MATCH, and the end, while a door scene runs with a weapon in hand: the weapon is seen afterwards |
| D5 | the light on the men: 30, 31, 34, 33 in a ring match, one picture in each, beside one of the same room's own match with the same two men; then back at the ring, one picture beside one from before the trip | in each room as in its own match, not room 30's everywhere (d5659603). At the ring as before; log `the arena's own again on .. men and .. weapons` |
| D6 | Extreme Rules in an arena with the crowd area open (log `the crowd area is open`): taunts in the room, then by the barricade after the way back | in the room no `a fan hands person`; by the barricade as before |
| E1 | room 123 in a tag match, the partner left at the ring: a player and a computer man aboard the train as it leaves, away and back to the Station (Times Square isn't in the nine-room world the way leads to: sym-rooms, m22) (SYM's `sleep`: 4b5d75a0) | past z -157 their steps and falls have SYM's sounds (`hctp: se ..`), the partner at the ring keeps 2011's and isn't seated aboard; the train doesn't brake for the ring's ladder and table, and both are still there after the trip. |
| E3 | room 123 again, two weapons picked up at the Station: one left lying aboard, more than 20 from everybody, for the whole ride; one carried aboard, then put down. Once with nobody aboard but the first weapon | past z -157 both lie on the train's floor and sound as in the room; back at the Station they can be picked up; no log line that one was left behind or hung in the air |
| E4 | room 123: back to the ring by `SVR2011_TEST_BACKSTAGE_BACK` while the train is under way with a man and a weapon aboard, then a second trip | they go only once the train has let him out (a man shut in keeps the way back shut); at the ring all are drawn and the pads work, no train sound, no weapon of the Station's; the second trip: the train starts anew, the weapons at their places |
| E5 | (left out: Plaza B isn't in the nine-room world the way leads to, sym-rooms, m22) drive a car in Plaza B, get out, back to the ring, a second trip; then the same still at the wheel | at the ring no engine sound, nobody sits; the second trip: the car at its first place |
| E7 | SYM, arena 0: by hand Y at the left end of the stage, then at the right; back by the same gate, then by another. Once by `SVR2011_TEST_BACKSTAGE_GATE=1` and `=2` with `_GO` and `_BACK`. Then six men by a side gate | the prompt at each of the three places and not between them; in the Corridor at that gate's places, looking into the room, all in the picture; back at the side of the gate they took, nobody in a wall or off the stage; log `side gate 1` / `2` |
| B8 | HCTP, arena 1 and arena 0, two or more minutes in room 30 with holds near the crates and the railing (x 97 to 142, z -457 to -422), a picture every few seconds; then back | no RAW or SMACKDOWN band in any picture of the room; at the ring, before and after, the bands run as always. From the fixed cameras (`area camera: room 30 area 1 eye 2` in the log) the near wall with its crates stands at the left, no black there, from the first picture of the cut; in play from above that wall is not seen. (The wall needs the build after m22: see below, "B3 on m21") |
| E8 | the Corridor in a ring match: a door scene to another room, and a big move on a fixed camera's place | the near walls are there during the shot and gone after it, none of them seen in the match camera |
| E6 | the alarm going, or a fixed camera on, as the way back begins | the ring's own light, no red, the match camera as before |
| E2 | one on one (00), SYM, to the Locker Room (133): pick the table up, set it up, put him through it; the computer picks it up too. Then the same with `SVR2011_TEST_BACKSTAGE_TABLE=off` (SYM's `sleep`: 4b5d75a0) | as in the room's own match, nobody stands without a motion. With `off` no table lies there and the log says why; the rest of the room as before |

### Step F: TLC, six men, a rematch from every room (27 Dec: read, four gaps cured, syntax check only)

**Leaving in the middle of a visit.** Three ways out besides the gate: the match is decided (a scene follows on the same stage: `BackToRing`), it starts anew on the same stage, or the
stage goes (QUIT, a rematch that builds a new one). The first was in order. In the others:
* the stage goes: the room's code still counted as awake, and a new stage in the same place in memory would have passed for the old one. The room's code now loses its stage with it;
* the stage goes while a man stands at a gate: the prompt stayed up, also in the next match in another arena. It is taken down;
* started anew on the same stage with the room's objects loaded again: the room's code went to sleep before the trip knew, so the room's fight box and its near walls stayed for the ring.
  Now the trip ends first, as the match is placed (`the match is placed anew`). The arena's objects are put back only where the same one is still there (its record is compared).

**TLC.** What lies at the ring isn't touched, and a ladder or a table is put down at the gate. The computer asks for usable weapons, and only gets those of its side (step C). Two questions
went past that: "does something lean in ring corner 0 to 3?" (`sub_8218D888`; a script then sends him to that corner, `sub_82822598`) and "is there a damaged one in the ring?"
(`sub_82802CD0`). For a man who thinks in the room the answer is no now. The others found look at what he holds himself, or only ask yes or no ("is there a table in the ring?"); left alone.

**Six men.** Nothing new found: see "Six men, handicaps, battle royal".

| | what | expected |
|---|---|---|
| F1 | TLC, computer against computer, HCTP, a table leaning in a corner and a ladder set up before the trip; `SVR2011_TEST_BACKSTAGE_WAYS=1`, two minutes in the room, back, to the end | no `way -` line in the room wants a place at the ring; back: table and ladder as they were, the prize hangs, the match can be won |
| F2 | RESTART MATCH from the pause menu in room 30, then in 33 | either `the match is placed anew` or `they were backstage or on the way as it went`; the match starts at the ring, everybody can reach all four corners and the floor outside; a new trip shows room 30, all of it new |
| F3 | QUIT in the room; then an HCTP room's own match; then a ring match in arena 3. And QUIT with the prompt up at the gate, then arena 3 | `hctp: room unloaded`; no prompt, no black, no room sound in the later matches |
| F4 | won in each room, 30 to 34, then a REMATCH with a trip | the victory scene in the arena; the rematch as the first match |

### Step A: every room in the arena's file (27 Dec: written, not built or played)

- `AccessMerge` takes a list of model runs. Each model gets any free number: first those that none of the 21 stock arenas has (168 of them), then whatever
  this arena has left. The note beside the made file lists `own:new` for each. `backstage_access.cpp` asks that list, no longer "from first to last".
- All models stay hidden at the ring; in the room only those of the room the way leads to are shown (still 30 / 120: other rooms are step D).
- The collision of all rooms goes in whole. The other rooms' triangles are lifted out as the stage loads, as `RoomCollision` does it, and the computer's
  grid gets the one room's only.
- One room alone (`..._hctp1.pac`, `..._sym1.pac`) when the full file can't be made (numbers, lines, more than 20 MiB), or when less than 60 MB (HCTP) /
  80 MB (SYM) of the console's memory is free as the match starts to load. **Those two limits are guesses**, to be set by A1 to A6. It is asked before the load:
  a full set that runs out of memory later, in the load itself, isn't caught.
- Sizes, worked out offline with arenas 1 and 3 (the largest file): HCTP about 15.6 MB, SYM about 17.9 MB (9.7 without). The old limit of 17 MiB would have
  refused SYM's, so it is 20 MiB now; arena files up to 21.5 MB have held in play. The model table 50001 has room for 400 lines, and an empty one takes no
  place (`sub_82183390`, read in the game): at most 336 with SYM's nine rooms, 374 with eleven. (369 was counted with the empty ones.)
- Three files are kept instead of six: up to 54 MB. With the crowd switched off or halved, `ArenaCrowdless` has a copy of each on top.
- Test aid: `SVR2011_TEST_BACKSTAGE_ROOMS=all|one`, whatever the memory says. With the arena file made by hand (`SVR2011_TEST_BACKSTAGE_ACCESS`) all is as before.

Log: `made - <n> models of all rooms`; `<HCTP|SYM>, all rooms, <n> MB of memory free, for this match`; `the stage is loaded, <n> models of all rooms in it, hidden;
<n> MB`; `the collision of all rooms is there, <n> triangles; <n> of the other rooms' taken out`; `the room's objects are there, .. <n> MB`; at the end `the least
memory free since its load was <n> MB`. One room only: `one room only - <n> MB of memory free, all rooms want <n>`.
On the way out of a match (EXIT) the choice is made once more with the old stage still loaded; it then goes by the memory of that match's own load:
`the last match's stage is still loaded, <n> MB of memory free - the <n> MB of its own load count` (tm23_a4w took one room there).

| row | what | pass |
|---|---|---|
| A1 | HCTP, arena 1 (most meshes), one on one: a trip there and back, to the end, then a rematch with a trip | 89 models hidden at the ring; the room looks as with one room (BC20's pictures), nobody walks into or stands on something unseen; the match ends, no crash; the rematch says `all rooms` again and isn't left with one by memory not given back yet |
| A2 | SYM, arena 1, the same | 156 models; the same |
| A3 | A1 and A2 in one more arena | the same |
| A4 | A1 and A2 with six men; **the worst case: SYM, arena 1, six big superstars** | no crash; the log's `least memory free` written down for each. The 60 / 80 MB limits are set from the worst one, with room to spare |
| A5 | A1 with `SVR2011_TEST_BACKSTAGE_ROOMS=one` | plays as before step A; compare load time, memory and frame rate at the ring and in the room with A1 |
| A6 | A1 to A4 beside the same match with access OFF | load time from the match card to the bell, least memory free, frame rate at the ring: no worse frame rate at the ring |
| A7 | the worst case with the table: SYM, all rooms, arena 1, six big superstars, once with `SVR2011_TEST_BACKSTAGE_TABLE=on`, once with `off`; then an ordinary one on one without the variable | the least free memory of both runs (`.. MB of memory free`) and their difference; with `on` the line `the table's motions (MOT/RUWM bits 80) asked for`. In the one on one the same line without the variable |

## The proof, step by step

| step | what | state |
|---|---|---|
| 1 | arena 0 and room 30 load together, the room stays hidden, the match plays as always | written, in local main for build m13, **not played yet** |
| 2 | Y at the top of the stage: everybody to room 30 | written, syntax checked, **not built or played** |
| 3 | fight there | - |
| 4 | back to the stage, damage kept | written, syntax checked, **not built or played** |
| 5 | the same in a TLC | - |

## How it loads (`src/backstage_access.cpp`)

* **Models:** the stage loader `sub_82187FB8` takes every model numbered 0-398 the file has. 168 numbers are free in all of arenas
  0-19 and 22; the room gets 370-389. Bit 7 of stage + 1156 + 12 x number + 8 shows a model.
* **Collision:** `sub_82187258` loads 996 / 995 into the first of eight places for a ring arena. It runs a second time for the room's
  1004 / 1003, and the result goes into the fifth place, the rooms' own. `sub_821874C8` never asks for it in a ring arena.
* **Objects:** `sub_824B0090` names an object package per slot (12). A ring arena's own (`GMST`) is slot 1, a room's (`GMGB`) slot 2, empty
  in a ring match. The mod's package goes there as it is: nothing has to be merged.
  A package named `/GMGB` also empties effect slot 3; a ring match doesn't fill it. The rooms' effects will need it in step 3.
* **Where the room is:** x 87 to 276, z -545 to -410. The arena's collision ends at x 100 and z -119. So the ring's ladders, tables,
  weapons and prize are never in the room's way and can stay where they are. Only what is seen of the arena has to be hidden.

The merged arena file comes from the player's own files (`tools/hctp/access_stage.py`; in the end the game makes it, one set, made
again when its sources change). Arena 0 with room 30: 10.62 MB (9.40 before), 17.6 MB unpacked (15.7), 565 meshes (438).

**Given back at the stage's end** (read in the game's code; BA2 has to show it): `sub_82189858` frees all eight places' cells in one loop,
used or not. The triangles are children of the stage (its list at +1120, where the loader puts each one it makes), and the list deletes
every child. So the fifth place goes the same way as the first, with no code of ours. The loader runs once for each stage built, never by
itself: a restart that keeps the stage loads nothing, one that builds a new stage has given the old one back. Which of the two a REMATCH
does was not settled by reading: the log says it (`the stage with the room is unloaded`, then a second `the arena's collision ...`).

## Sizes

| arena file | meshes | file MB | unpacked MB |
|---|---|---|---|
| 0 alone / with room 30 | 438 / 565 | 9.40 / 10.62 | 15.7 / 17.6 |
| 1 (the most meshes) alone / with room 30 | 443 / 570 | 9.64 / 10.86 | 16.0 / 17.8 |
| 16 alone / with room 30 | 351 / 478 | 9.35 / 10.57 | 15.4 / 17.3 |
| 0 with rooms 30-34 | 1072 | about 15.2 | 25.4 |
| 1 with rooms 30-34 | 1077 | about 15.4 | 25.6 |
| 16 with rooms 30-34 | 985 | about 15.1 | 25.1 |

The five-room lines are computed, no such file was made. Numbers are no problem (89 models, at least 214 free). Rooms 30 to 34 have 127,
129, 93, 109 and 176 meshes.

**There is no limit at 625 meshes** (an earlier version of this page read it so). That was the size of one stage that crashed, before a
stage over the game's own memory window was placed elsewhere. What is known (the arena memory work of 27 October and the draw queue work of
24 December; other builds than this one):

| wall | kind | known to hold | known to crash |
|---|---|---|---|
| draw queue: a frame's commands, in nine parts | fixed size, split by the game's table; parts sized anew by us on 24 December | arena 16 three times over, 1062 meshes **all drawn**, six men, five minutes (before the new parts) | 1770 meshes all drawn, after 40 s (before the new parts) |
| the stage's heap (heap 10) | memory; when full, the port takes other memory | arena files up to 21.5 MB, one on one | 27 MB, at the 512 MB of the whole console |

All five rooms make 1072 meshes and a 15.4 MB file, both inside what has held. And only what is shown costs draw commands: at the ring the
rooms are off, in a room the arena is off, so no more than an arena's own 443 are drawn. **So all five at once looks possible; not tried.**
Unknown: phones (less memory), and six big superstar mods on top.

**SYM's nine rooms** (counted in symworld of mods_11, 27 Dec): 156 models, 920 meshes, 1163 triangles, 4.9 MB of models and 8.7 MB of pictures unpacked (HCTP's five: 89, 634,
951, 5.1 and 4.8). With arena 1 about 1325 meshes by the same count (405 + 920), and a file of roughly 17 to 18 MB (estimated from HCTP's packing). More meshes than
any stage that has been tried, fewer MB than the 21.5 that held one on one. The converters' own limit is 17.8 MB.

**Free model numbers are enough in every stock arena**, counted in all 21 (0-19 and 22): 209 to 326. After HCTP's 89 at least 120 are left, after SYM's 156 at least
53. Only both sets at once don't fit (16 to 36 short in most). What is missing is that the code hides and shows a list of numbers instead of one unbroken run.

Loading a neighbour behind a door's black: the loader's work for one model stands alone and the stage's end frees each model alone, so it
could be written, but the game never does it during a match, and the room's pictures and collision would have to be swapped too. Only if five
at once fail.

## Step 2: how it goes there

* **"Are we backstage?" stays no**, for all 168 callers of the game's three questions. The match stays a ring match whose men are outside
  the ring (area byte +444 = 1). Only what has to differ is changed, each at its own place.
* **Collision:** by where the asker stands, not by a switch. `sub_821E5910` tests one sphere of a man or a weapon; if it is beyond x 80 and
  z -400, the three getters (`sub_821874C8`, `sub_82187610`, `sub_82187758`) answer with the fifth place, else as always. So a weapon still
  falling at the ring lands there while everybody is backstage.
* **Seen:** the arena's models, its package's objects and the crowd off, the room's on; what was on is noted for the way back.
* **Rules:** no count-out and no disqualification while away, answered where the game asks: `sub_82244DF8` (anybody to count?) says nobody,
  and the game ends a running count itself; `sub_822473B0` (the count of five) ends; `sub_82212410` (a foul, all 14 callers) does nothing.
  The match's own options (+5, +27) are never written, so coming back, the match's end and a rematch have them as they were chosen.
* **Referee and announcers:** not shown (+476), and who isn't shown isn't updated. So nobody counts a cover there yet, in any match type.
* **Not now:** while two are in a move, one is in a pin, or someone is higher than y -20 (ladder, turnbuckle).
* **Camera:** HCTP's own framing (`FitCamera`) for the match camera's views; a move's own camera is left alone and named in the log.

Known to be missing, for step 3: the room's own code doesn't run, so its objects stand as the package has them (broken pieces over whole ones
are possible), nothing in it can be used, and its sounds and effects are not there. The computer's way finding: cured, see "The computer stood still in the room".
The pads are not stopped during the change. A weapon in
hand goes along, as through HCTP's doors; a ladder or a table is put down where he leaves from, both ways.

**Won in the room** (BA21; the cure read and written, not played): the victory scene does NOT load a stage of its own. One stage load serves the
entrances, the match and the scene (BA1's log on m15), and our update runs on in the scene, so the arena would have stayed hidden there. The hook
of `sub_82771750` (a scene loads its objects) calls `BackToRing` first: arena, objects, referee and announcers are shown again, the black is taken
away, and no gate is open in a scene. That the scene places its own people is expected, not read. Between the win and the scene the end and the highlights show the room;
a highlight from before the trip would show men at a ring that isn't drawn: to be looked at. Without a scene the results come over the room, and
a rematch goes through "a new start", the menus through the stage's end (`sub_82189858`), which frees the stage.

## Step 3: what of the game's has to know (read, nothing written)

Two different switches, not to be mixed up:

1. **Our own room code** (28 files) asks `HctpRoomActive()`, 11 places also "is the arena 78?" (`HctpArenaLive`). That is ours: both say yes
   while the men are in the room. Needs besides: the models' numbers moved by 370, and the rooms' lines read for the loaded rooms only.
2. **The game's three questions** (`sub_828B4BD8`, `sub_821852E0`, `sub_821871B0`) stay no. Of the 106 functions that ask one of the first two
   or compare the arena with 78 themselves, these are the ones a fight in a room needs a yes from, each for the man it is about:

| what | asked in | without the yes |
|---|---|---|
| grapples and room moves with objects | `sub_822E35E8` (4 times) | no act with a crate, a car, a wall |
| which zone he is in (+1808) | `sub_8220D7F0`, `sub_82210D58`, `sub_82217288` | the ring's zones, so the ring's moves |
| whip: act 8030 and its aim | `sub_822E1268`, `sub_8231C398` | he is whipped at ropes that aren't there |
| running into a wall | `sub_82305A48` (and `sub_82306B10`, no question of its own) | always act 664, no climb |
| running into a set-up weapon | `sub_82306110` | runs through it |
| objects within reach, picking up from one | `sub_824B2C90`, `sub_824B3480`, `sub_821916C8` | nothing can be used |
| the computer: objects, whom to go for, the box it stays in | `sub_82801810`, `sub_82801AA0`, `sub_82805DA8`, `sub_8281FAE0`, `sub_8281FA58` | he ignores the room |
| room for a pair move | `sub_8229F8F8` | moves may begin in a wall |

   Not on the list, on purpose: the fight box (`sub_821E5408`; the room's walls hold them), covers and submissions (`sub_821F4A50`,
   `sub_821F49B0`), the meter (`sub_821F6158`), the end of a match (`sub_82245618`, `sub_82245B60`, `sub_82333E10`), the crowd and the cameras:
   they go on as in the ring match.
   How: a yes only when the asking place is one of these (by its return address) **and** the man it handles stands in the room, as for collision.
3. **Asked once, as the match loads** (read, and measured in the player's own files):

| what | size unpacked | where it lands | needed? |
|---|---|---|---|
| the rule's motions of backstage, `MOT/RUBS` | 2.9 + 3.0 + 0.9 MB | heap 42 | **no.** Its three sets are byte for byte those of Extreme Rules (`RUWM` 6, 7, 9): ladders, tables and one more. Nothing of it is backstage's own |
| backstage's weapon motions, `MOT/WEPB` | 5.4 MB | heap 42 | **not for HCTP's weapons**: their sets are in the room's package. A match loads one of `WEAT`, `WEAP`, `WEPB`; only types 5, 37, 61 and 62 are in `WEPB` alone (with 14, 30, 33, 44, 45, 46 and 63 also not in a plain match's `WEAT`) |
| the men's own motions (`MOT/BM..`, `RR00`...) | - | - | **the same in both.** The smaller `MOT/RRBS` is the Royal Rumble's (rules 20-24 and 86, `sub_828B3EC8`), not backstage's |
| the room's own bank, in its object package | 2.5 MB for all five rooms | heap 10, the stage's (in a backstage match heap 11); when full, other memory is taken | **yes, and it is there since step 1**: it comes with the package. It takes the one place the bank list has for an area's bank (number 22), if nothing is in it |
| HCTP's 14 weapons' models | 1.1 MB as files | heap 38; when full, other memory is taken | **yes**: to be added to the match's weapon list. A plain match has about 11 models, the list takes 47 |

   So the cost beyond the room itself is about 1.1 MB: the weapons. **Written, not played:**
   - *The match's list* (`match_types.cpp`, `sub_82301148`): the room's weapons come last, in the places left of the 47; none of the player's
     is pushed out. A plain match lists about 11. A full Extreme Rules choice lists 40: then only 7 of the 14 fit. Order: those that lie in
     the first room, those that lie in the other rooms (`spawn` lines), then what comes out of broken things. HCTP's rooms lay out 5 kinds
     (can, lid, hammer, hubcap, extinguisher). The log names those without a place. Such a weapon never appears: the game's own maker
     (`sub_821CF178`) makes none whose model isn't in the match's loaded list, so there is no body and no prompt.
   - *Numbers*: the rooms' weapons have 201 downwards, 188-201 for HCTP's 14, and mods of the player's can have these too, once 29 or more are
     installed. Such a mod is left out of a match with the access on, and the start-up list names it when the access is switched on. It never
     turns into a room's weapon. The player's other mods stay, and B still throws those it threw (`ThrownAs`).
   - *Motions* (`superstar_mods.cpp`, `RingWeaponX`): HCTP's chair has the type of the ring's own chair, so the type can't decide at the ring.
     A search doesn't say who asks, but every one made for a motion that plays takes its id and type from the man or weapon it plays on. So
     the port looks who plays just that motion: a weapon by what it is, a man by the weapon the motion was set with (his own, or his
     partner's when he is the victim). The private number stays inside the searches. The game's own fields keep the plain type, because 32
     functions with weapon motions in them test it (`== 3`, `== 33`, `< 90` in the let-go, found by a search over the whole generated code): a
     first version that put the private number there (4de53d60) would have changed all of those.
   - *Off means off*: everything asks `BackstageAccessRow` first, which has no row without the test variable, in another arena or in a room.
   - *Not sure*: two men in the very same motion at the same moment, one with a room's weapon and one with the ring's of the same type: for the
     two functions that play a motion on, the port knows whose it is; for a question about its length from elsewhere it answers with the ring's
     and says so in the log (at most five times). What a room's weapon does when let go or thrown at the ring is 2011's way so far; HCTP's rules
     for it (`hctp/weaponuse.cpp`) are for the rooms.
   The CPU's grid (`sub_8281E540`) is the last thing made at the match's load for one area only; not looked at closer.

Effects: the area's own effect pack has a slot of its own (3), empty in a ring match; it can be filled at loading.

## Step 4: the way back

Y at gate 201 inside room 30, black, everybody on the stage (six places, 9 to 22 beside the middle; at z 269 to 285 up to m18, z 256 to 272 since 27 Dec), facing each other. The
arena's models and objects are shown as they were noted when leaving. **Ladders, tables, a hung prize and the ring are never touched, moved
or loaded again**, so they stay as they were left. The floor was checked in the arena files: flat at y -18.1 from z 256 to 300, 60 wide to
each side, in arenas 0-8 and 10-19. After each arrival a gate waits 300 updates, as HCTP's do.

| row | what | good when |
|---|---|---|
| BA9 | as BA5, with `SVR2011_TEST_BACKSTAGE_BACK=600` too | log: `2 men back on the stage`, `arrival: held`; picture: the whole arena with crowd and referee, both men on the stage, nothing of the room |
| BA10 | BA9 in a TLC match, a table broken and a ladder set up before it goes | the table is still broken, the ladder stands where it stood, the prize hangs; the match can be won |
| BA11 | BA9, then five minutes outside the ring | the count-out runs again and counts to its end; a chair shot is a disqualification again |
| BA12 | a plain one on one, access on, `SVR2011_TEST_GIVE_WEAPON=191` (HCTP's lid), then `196` (its chair): pick up, hit, let go, struck out of the hand, B standing and running; in the ring and on the stage | log: `14 weapon models of the rooms load with the match`, `type 33 plays the rooms' own motions at the ring` (for the chair type 3). It lies right in the hand; the hit takes health. Sound, without `SVR2011_TEST_BACKSTAGE_ROOM`: 2011's own for that type of weapon, no `hctp: se` lines (the rooms' sounds aren't loaded): not a fault |
| BA12b | BA12 with `SVR2011_TEST_BACKSTAGE_ROOM=1` | the lid and the chair have HCTP's sounds at the ring too: `hctp: se 84.0 .. d 0` at a hit, `79` when it lands. Before a trip, and after one |
| BA13 | Extreme Rules, access on: a steel chair of the ring's and HCTP's chair (196), one in each man's hands | each moves its own way, also when one man hits the other who holds the other chair |
| BA14 | BA13 without the variables | no `backstage access` line; as in today's build |
| BA15 | access on, a weapon mod of the player's that B throws: throw it and go through the gate while it flies; then carry one into the room, let it go there, take it back and throw it at the ring (asked for by core: what B does with it changes in the room) | it lies somewhere, can be picked up and is thrown again |

## Step 2: how to test (a build with this commit)

As step 1, and `SVR2011_TEST_BACKSTAGE_GO=<match frame>` goes there by itself at that frame. Only after BA1 is good.

| row | what | good when |
|---|---|---|
| BA5 | one on one, arena 0, `SVR2011_TEST_BACKSTAGE_GO=900`, two minutes | log: `2 men to room 30`, `arrival: held`, then once a second both men within x 87 to 276, z -545 to -410, y never far over 0. Picture: the room, both men on its floor, nothing of the arena or its crowd; the fade in comes |
| BA6 | the same without that variable: a player walks up the ramp | the prompt `Y GO BACKSTAGE` at the top of the stage, Y goes there |
| BA7 | as BA5, restart from the pause menu while backstage | the arena whole again, referee there, `at the ring again (a new start)` or a newly loaded stage; no black screen |
| BA8 | as BA5 with both men outside the ring and the count at 5 or more when it goes | no count-out; the log says `the judge's mode 0` |
| BA3, BA4 | again | as before: without the variable nothing changes |

If BA5's men fall or are pushed off their places, the log's lines each second say where to. That is the part to watch: collision by place.

## Step 1: how to test

1. `py port/tools/hctp/access_stage.py <pac/bg/bg00.pac> <Mods/Backstage/hctpworld> 30 <game folder>/<file>`; all five rooms:
   `... <pac/bg/bg15.pac> <Mods/Backstage/hctpworld> all <file> 306`. Arena 15, because the test hides one unbroken run of numbers: the rooms have
   89 models, arena 0's longest free run is 69. (The game itself takes any free numbers; a list of them comes with the next steps.) It is
   also the fullest arena with such a run: 392 meshes of its own, 1026 with the rooms, 14.7 MB, 24.3 MB unpacked.
2. hctpworld installed in Mods/Backstage (its object package is used).
3. `SVR2011_TEST_ARENA_REDIRECT=0=<file, from the game folder>` and `SVR2011_TEST_BACKSTAGE_ACCESS=0,78WB,370,389`

| row | what | good when |
|---|---|---|
| BA1 | one on one, arena 0, entrances on, 3 minutes | log: `the arena's collision 130 triangles, the room's 323`, `20 models of the room (370-389) in it, hidden`, `the room's objects 78WB in slot 2` with an address that is not 0, `at the ring ... slot 2: <n>`. Picture: nothing of the room, the arena as always |
| BA1b | the five-room file: one on one in **arena 15**, entrances on, 3 minutes, directly after BA1; then the same with six men. `SVR2011_TEST_ARENA_REDIRECT=15=<file>`, `SVR2011_TEST_BACKSTAGE_ACCESS=15,78WB,306,394` | log: `the room's 951` triangles, `89 models of the room (306-394) in it, hidden`, no `queue full`, no failed allocation. Picture: the arena as always. Wanted: the model memory and heap lines, `render queue peak`, and the frame rate beside the same match in arena 15 without the variables |
| BA2 | the same match to its end, a rematch, then a match in arena 3 | no hang or crash; in arena 3 no `backstage access` line but none is wrong either |
| BA3 | arena 0, no variable, no redirect (Off) | no `backstage access` line; the match as in today's build |
| BA4 | a room match (hctpworld) with the variable set | plays as today: the variable is for arena 0 only |

Lines `were switched on, off again` are no fault: they say what else shows the room's things, for step 2. Wanted with BA1: the
log's model memory lines, and the frame rate against BA3.

## SYM's rules (from sym-rules, 26 Dec; read in its code, not seen in play)

Full text: `port/tools/sym/re/re_sym_world.md` 2.8 on branch claude/sym-backstage-2d5903 (08c333a7). What matters for the steps here:

* Only its types 16-22, 40 (I QUIT) and 60 have gates; there is no example of an ordinary match, a ladder match or a TLC going backstage.
  Count-out, DQ and rope break are off in all nine, so "stopped while away" is our own rule.
* **The referee goes along** and counts backstage (16-22). Ours is to be hidden while away at first; where falls count anywhere he is
  needed there, or the count has to come from somewhere else: to settle in step 3.
* Everybody goes, men already out too. A cover or hold is broken off by it; ours lets nobody press during one.
* Way back: to the gate that matches the one used (stage, or a crowd side), side by side at the top of the ramp, z about 250-295,
  y -12; no scene, a fade in, pads off for 30 updates, the clock stands during the change.
* Weapons never travel there, and three new ones lie round the ring on the return. Ours stay where they were (the user's TLC).

Gates (from sym-camera, 26 Dec; by reading, `port/docs/sym_modding/50_camera.md` 24 on claude/sym-backstage-2d5903, 09811deb):

* Three in the arena, all to and from the Corridor (room 120): the top of the stage (0, -12, z 290 to 320), and beside the stage at x -120 and
  x 120, z 250. Their other sides are gates 118, 142 and 143; in our room 120: (125, 0, -261.1), (13, 0, -315.1), (237, 0, -315.1).
* Coming out on the stage: men 1 and 2 at (-9, 270) and (9, 270), each facing his opponent. Ours stand at x 9 / -9, z 285: nearly the same.
* SYM's stage is part of the arena, as 2011's is. The match camera keeps its heading, looking up the ramp; arriving is a cut under black.
* Settled 27 Dec, the same as for HCTP: the game adds the way to the arena itself, from the access. The sets stay without these gates (HCTP's
  gate 201 isn't in its set either; `hctp/room_data.cpp` would drop a gate that leads to no room, and other modes must not offer it). Needed
  from SYM as numbers for the code, in our room 120's units: per gate its place, the way out, eight places inside and the way in, as a
  `door` line of `hctp.txt` has them. The stage side is ours, measured in 2011's arenas. SYM's button is R1, ours is Y.
* The numbers came 27 Dec from sym-rooms (computed, not played), in room 120's units; 118 comes first:
  `door 118 115 125.00 0.00 -261.10 12906 0.0000 134.00,-236.10;116.00,-236.10;134.00,-220.10;116.00,-220.10;137.00,-228.10;113.00,-228.10;125.00,-228.10;111.00,-218.10 -3.1416 - 0 89 32 121`
  The floor is y 0 at all eight places, the nearest wall 23 away. No door or curtain moves there. Hidden but for door scenes: the room's models
  1, 3, 9 and 10 in sym120 and symworld, 101, 103, 109 and 110 in symcity and symwinter: take them from the set's own `behind` line. 142 and 143: in the shared notes of SYM main's group, `arena_gates_room120.md`.
  sym-camera has the same numbers for 118, by the same rule, so no second proof (`50_camera.md` 25, be68be31 on claude/sym-backstage-2d5903). From there: SYM's men look at their
  opponents, not along the way in; the four hidden models have to show while a gate's moving camera runs; 118 has no `doorpath` lines, only
  a formula to carry gate 137/138's cameras over (not tried), so a cut under black comes first, as for HCTP. In the arena's stage the models
  have other numbers, so the access has to hide those four itself. Gate 135 (to the Plaza) is at 125, 0, -196.1, out of reach of the eight places.

## The computer stood still in the room (27 Dec: cause read, cure written, not played)

* **Seen:** m18 BA26, an ally walked towards the ring for 3 seconds and stood at the railing; m19 BC17, two computer men fought for 40 seconds, came apart and stood still for the
  rest of the run, 9.5 minutes.
* **Why** [C asm]: the computer finds its way on a grid of squares. The manager (`sub_827F1A48`) makes at a match's load only the grids the arena has: ring, round the ring, chamber or
  backstage. `sub_82820330` first pulls start and goal into the grid's rectangle (`sub_8281B970`), and the arena's ends near z -100. From the room both became a point at its edge.
  Within reach of each other they need no way, so they fought as long as they stayed close. That this is all of it is not proven: only a run can show it.
* **The distance** (svr-tests, m19 BC17 and BA26 again): each time the two stood 23 to 24 apart, in the middle of the room and nothing between them, not at the railing. It fits, by
  thought only: beyond some 23 he asks the grid, both points fall into the same square at its edge, so he is "there" and stands; one whose two points fall into different squares walks
  off instead, as the ally did. In `way - ` lines the first would be `sent to` next to where the grid puts his own place, the second `sent to` near z -100. If they still stand at
  23 to 24 on m20, with `the room's grid` in those lines, the grid was not (all of) it.
* **Cure:** the game's own backstage grid (vtable 0x82069A9C) is made beside the arena's, in the manager's empty fourth slot, over the room's area, in squares as large as
  backstage's own (`way_grid.h`). Its walls come from the room's collision, without the ring's own boxes (`sub_8281EBF8`). `sub_827F1C18` answers with it for a man in the room while they are away.
  And no goal at the ring (Main's thought): while the computer thinks for a man in the room (`sub_827EB728`, his step only), "is there a ring?"
  (`sub_821871B0`, and what he knows of it, +2364) answers no, as in the rooms' own matches; and he doesn't set out for a weapon, for he picks the
  nearest of the whole arena (`sub_8280DFB0`) and those lie at the ring. A weapon he has in his hand he keeps.
  **Not enough (m20 BC22, seen):** they fought all over the room for 611 seconds, but one of them set out again and again for the weapon at -51 -74 beside the ring and stood 5 to
  7 seconds at the room's wall. Only the chances under 50 in the known weapon machines were at 0; other scripts ask just "is there a usable one?". Now that question
  (`sub_8220C7F0`, asked by nearly all his searches, and at the end of the act) is no for a weapon at the ring while he thinks in the room, and for every one in HCTP's rooms with
  their own code, where `comchoice.cpp` picks them. The three searches with an answer of their own (`sub_827FDDB0`, `sub_827FDF38`, `sub_827FDFE0`) and "one under the ring?" (condition 158) follow.
  By reading only; BC22 again on the next build shows it.
  The manager steps it and frees it. Its step (`sub_8281ABB0`) now waits for a rebuild as the other grids' does (`cpu_difficulty.cpp`), in ordinary room matches too.

## Places in an arena mod (agreed with the Mod Maker chat, 26 Dec; the game reads them since 27 Dec)

In the arena mod's `manifest.txt`:

    backstage_gate=x,y,z,facing[,reach]
    backstage_arrive=x,y,z,facing

Units of 10 cm, y down, facing in degrees (0 looks at the ring, 180 away from it), reach 10 unless given (a box, on each axis). One
arrival point; the game spreads the people round it. Without the lines: the game's own places. Stock arenas 0-8 and 10-19 share one raised
floor at the ramp's end (x -79 to 79, z 239 to 314, y -18); 9 and 22 have none there. First places to try: gate 0,-18,287,180, arrival
0,-18,264,0 (corrected 27 Dec, see "The gate at the ring").

## Open

* The room's models are hidden as one unbroken run of numbers. It has to be a list, so that every arena can have all five rooms (arena 0's
  longest free run is 69, the rooms have 89 models).

## BA1, first run (26 Dec, exe_m13): crash as the match loads

Heap 10, the stage's (6 MB), was full: that alone is allowed for (the fallback memory takes over). But it was full to its last 16 bytes, and there the
game's allocator from the heap's far end gives out memory in use (`sub_8269B868`, told at its hook in `model_mem.cpp`). Cure: adb79c4f, not played yet.
Whether a heap ends just so depends on the arena file, so another file can load without the cure and prove nothing about it. The log's line with the
cure: "heap 10 is full to its last block".

## BA1 on exe_m14 (26 Dec): the match plays, the victory scene crashes

The heap cure acted (five times), no broken header, 73 seconds of match. Then a read of 0xC68 in `sub_821531B8` as the victory scene loaded; BA1b's
last crash on m13 is the same. Cause: ours. The room's object package was loaded with every scene's own. It brings effects, and only a match start
(`sub_822F9220`) makes the slot they are read into. In the match itself none of the room's objects were there ("0 of the room's held"): a package that
goes takes all objects along (`sub_824B7630` -> `sub_824B0E68`), and the scenes after the first load do that. Arena 0 hid part of it: the game asks for
the room slot in every ring match with arena 0 for "none", and our answer took it for the arena 0.

Now: loaded once, as the match is placed (`sub_822AD738`: after the entrances, behind the loading screen), with the effects slot made as
`sub_822F9220` makes it; never in a scene. Right in the log: "the match is placed - the room's objects 78WB asked for: ..., their effects slot made",
then at frame 60 "objects by package slot 2: <more than 0>", and no such line at the victory scene. Not played yet.

**A rematch** (read, not played): the room's objects are loaded once more, never kept. The end of the entrances (`sub_823215A8`) and the match's
own teardown (`sub_822FA930` -> `sub_82328F70`) free all twelve packages (`sub_824B0380`). Whether every rematch passes that teardown isn't settled by
reading, so our hook of `sub_824B03F0` covers the other case: the old package is freed before the arena's slot is filled; if the match's loader
empties the room's slot after that, the arena's objects are loaded again, since they went with it. Log: "the last match's objects of the room are
freed" (only in that other case), then a new "the match is placed" line.

**In the middle of a match** (read, calls and tables followed): packages are only loaded by the match's loaders and the scene loader
(`sub_82771750`), and only freed by loads and by the teardowns, the scene's own too (`sub_827715F0`, `sub_82771A98`). An ally's run-in
(`sub_82242A00` -> `sub_822422A0` -> `sub_822F6018`) and the two script run-ins (`sub_822BBD28`, `sub_8262D7D0`) reach none of these. The scene
loader belongs to the flow between matches (`sub_82752B38` ...). Log all the same: "the room's objects are gone at frame N".

**Run-ins** (written, syntax check only; read in the game's code). All of them, an ally's and a script's, are one task (`sub_822F6018`, update
`sub_822F6E10`): a man is loaded, waits unseen for his cue, comes in, and is then in the match for good. From the first step on he has a place
among the people. Nothing takes him out again before the match ends or starts anew.
- While everybody is away (from Y to back on the stage) the task stands still: he comes when they are back. That covers the script run-ins too, so
  `sub_8262D410` needs no rule of its own.
- No new ally is asked for meanwhile (`sub_82242A00` says no). The game's own backstage matches say no too; the game asks again by itself.
- No Y at the gate while one is coming in (his steps 4 to 9), twenty seconds at most; then it works again and he is taken along.
- An ally who is in goes along like everybody else, to the third or fourth place. One who still waits unseen stays at the ring.
- `sub_822BBD28` is made in game mode 7 only (`sub_82574120`), which the story's own set-up selects (`sub_8243CC98`): Road to WrestleMania. No access
  there: no objects, no prompt. The set-up isn't reached from Universe as far as read; BA20 has to show it.

| Row | What to play | Right |
|---|---|---|
| BA16 | as BA9 with `SVR2011_TEST_ALLIES=1`, `SVR2011_TEST_BACKSTAGE_GO=500`, `..._BACK=1800` | no `match types: ... run(s) in` between `men to room 30` and `men back on the stage`; one may come after it |
| BA17 | the same with `..._GO=900`, an ally's `run(s) in` in the log before it goes | `waits unseen for his run-in - he stays at the ring` and `2 men to room 30`; nobody invisible in the room; after the way back he can still come in and fights |
| BA18 | the same with `..._GO=2400`, repeated until an ally comes in at the ring | `a run-in at frame N - no way backstage until he is in`; no prompt meanwhile, then again; later `3 men to room 30`, all three on the floor and fighting, and back |
| BA19 | BA18's match, ally in, to its end, then a rematch | the match can be won backstage and at the ring; the rematch starts with two |
| BA22 | one on one, arena 0, entrances on, to its end, a rematch; then through the menus a match in arena 3 | a wide picture of the stage from the same place in both matches: the same scenery. Log: `at the ring, frame ... - <n> models of the arena shown` with the same n in both, `the room's objects are there, 160` in both. The arena 3 match: normal, no `backstage access` line but `the stage with the room is unloaded` |
| BA21 | one on one, arena 0, `SVR2011_TEST_BACKSTAGE_GO=1800`, `SVR2011_TEST_LOSE=1,60`, no way back; then a rematch from the results | log: `at the ring again (a scene after the match)` before `the last match's objects of the room are freed`. Picture: the highlights (what do they show?), the victory scene in the arena, complete, nothing of the room; the rematch at the ring with the referee and all objects |
| BA20 | a Universe match in arena 0 with the access on; a Road to WrestleMania match there | Universe: prompt and trip as in BA6; Road to WrestleMania: no prompt, `the match is placed` line missing |

**BA1 on exe_m15 (26 Dec) passed with a forced end**: victory scene, results menu, no critical line; the objects freed as the scene loads. It also
showed a fault of step 1: the game places a match three times (1 s and 2 s apart), and each placing threw the package away and read it again, because
"no objects there yet" was taken for "not asked". Each read waited 3 s (the loader's cache, heap 16, was full) with the game standing still: about 9 s
of loading for nothing. Now the package stays once it is asked for ("the match is placed again, the room's objects are on their way"), and its file
comes from the fallback memory at once. Not yet played. Making the 160 objects takes about 2 s after the file is read, at 60 fps; the way backstage
stays shut until they are there.

**BA1b on exe_m15 (26 Dec) loads and plays** (five rooms, arena 15; no match end in it). What the small blocks cost, from both logs: the five rooms'
stage took about 3400 blocks as it loaded, the package 78WB 7200 more after the bell, with room 30 alone just the same (the heap line at
the placing is written before them, so it shows one block for room 30). 52 of 54 sizes in the log are 1 KB or less, about 136 bytes on average,
and each takes a page of 4 KB: some 40 MB for 1.4 MB of data if all of them stay. They cost memory, not much time: the 3400 took 0.2 s. The same
package also makes 1147 pictures of 2.9 MB together whose window (15140000-16230000) is full; each goes elsewhere, with its lines in the log.

**If the objects come late**: `sub_82329320` is the start's own "am I done?"; it can say no until `sub_824B6F10` (package) says yes. Not in the code;
only if BA1's frame number asks for it.

## BA9 on exe_m16 (27 Dec): there and back works, the room has no walls

Both men went to room 30 and came back at 60 fps, 0 critical, held on their places; the arena was whole again. In the room only its objects
and the men were drawn, everything else was exactly black, and the camera stood in the arena. Causes by reading, cures written, **not played**:

| fault | cause | cure |
|---|---|---|
| no walls, no floor | `sub_82186500` (a stage model's draw): in a ring arena a model whose picture names aren't on a list of 25 (`sub_82182AD8`, answer in stage + 14008) is only drawn for some directions the match camera looks in. Arena 78 skips the test | the room's models get the answer "on the list" as the stage is loaded |
| the camera stood at (116, -40, -116) | the camera for two men outside the ring (`sub_822F1E60`, view built from 822F1C9C) took over from the match camera, and it keeps to the arena | it answers no while away, and is switched off with the game's own `sub_822EFED8` |
| would have shown next: brown walls | the rooms want light set 100 flat at 2 (`hctp_light.py`). The arena's 30000 has 0.71 0.78 0.86 there, and from the bell on `sub_82250C58` puts 31010 in its place: 0.78 0.59 0.39 | set 100 is written over while away and put back at the ring |
| the blue SMACKDOWN band over the room | model 801: the film screens (800-808) have seven records of their own at stage + 5944 | switched off and on with the rest |

To watch in the next run: the ring itself (models 951-974) isn't switched off; it should be behind the room's walls.

### BA23 on exe_m17 (27 Dec): still no walls, two more causes

Camera, men, light and band were right; the way back too. Floor, walls and ceiling were still black. Causes by reading, cures written, **not played**:

| fault | cause | cure |
|---|---|---|
| no walls, no floor | the stage's maker `sub_82189470` makes five draw lists right after the load (`sub_821E0610` and the next four; count at +32, numbers from +34; drawn by `sub_821DFC00` / `sub_821DFE10`). A list takes the models **shown at that moment** and is never made again. We hid the room's models before it, so they were in no list | they are hidden after `sub_82189470` |
| `render command queue full in part 3` at the arrival, a state lost | the package has all five rooms' objects, 160, and all were switched on. In the HCTP rooms `HctpWorldVisibility` shows only the room's own | only room 30's: records 100-132 (its `room` line's 1000-1032 less 900), without the shutter's second record |
| the same warning at the ring, about 2 s after the match is placed (four of the runs) | most likely the package's objects, all made ready at once (`sub_824B12A8`) and drawn until our next update | each goes off as it is made ready |

The answer in stage + 14008 (the table above) stays: a model in a list still has to pass that test.

### BA23 on exe_m18 (27 Dec): the room is whole, two black rectangles

Floor, walls, fences, objects, light and camera right, no `queue full`. Two upright, wholly black shapes are left, lower right and upper left
(`arrive_black_quad.png`). The camera of that picture, fitted to the cage and the railing (8 pixels off at most, in 1600): it stands at 131, -62, -306, outside the
room. Drawn from there out of the room's own models neither shape exists, so they aren't the room's. The arena's models are all off
while away. Not off was the rest of its crowd: only the seats' sections were (`sub_821809F8`), not the signs and the 52 people drawn before
them in the same pass (`sub_82181320`). The lower stands reach from z -267 to -697, right through the room. Now the whole pass is left out while
away. That the shapes are signs was a guess, and **wrong**: see the next section. The pass stays off, since the stands do reach through the room.

### B3 on m21 (27 Dec): the dark hall at the room's open side is a wall of the room's that is missing

It is not the arena, and it is not how HCTP looks. Drawn offline from room 30's own models, from the same camera (area 1, eye 2 at 94, -15, -453), without the near
wall: the long wall going dark at its end, pale spots of light, and past it nothing, as in baseline's picture. With the near wall: a lit wall and black crates in that corner, no hole. A room's own match shows the near wall for
such a camera (`BehindDoors`, hctp/doorscene.cpp); no picture of one from that camera was found among the kept runs, so that side rests on the models and the code.

The near wall is model 15 of room 30 (35, 55, 75, 95 in the other rooms; SYM's rooms have several): `behind` in hctp.txt, letter `w` in the stage list. Two causes:

- m21 has no step D, and before it `BehindDoors` never ran in a ring match (no line about it in the log).
- With step D (m22) it runs and its log line comes, but it only switched the model's shown bit on. The letter `w` stayed, and play's pictures leave out a model with that letter.
  Since the merged file's letters count (BA25, below) that hides the wall. **So m22 most likely still has the hole**, from fixed cameras and in door scenes.

Cure (`ShowBehind`, backstage_access.cpp): the letter goes off and on with the shown bit, at once, so the first picture of a cut has the wall. By reading, syntax checked, **not built or played**.

### BA25 on exe_m18 (27 Dec): what the black sheets are - none of the room's model letters counted

Over 24 pictures the sheets stand still, two side by side with a small gap and a faint glow in the middle, before a white rack. The rack is room 30's own (model 9,
`0saku` / `0tana`, x 67 to 98, z -403 to -391). The sheets are the room's light glows, model 14, `0light1_add`: two upright sheets, x 60 to 90 and 90 to 120, y -19 to -41,
z -352, letters `a z`: to be added to the picture. They were drawn solid, and so was their nearly black picture.

Why: the merged file had the room's lines of entry 50001 at its end. The game (`sub_82183390`) reads that table up to the first `/`, and every arena's ends with a
comment that begins with one. So no letter of the room counted: not `a`, `s`, `z`, not `w` (the near walls and what stands before them: shown in the move cameras only), and
not `p` (shadows fall on this model). The last may be all there is to the missing shadows of the men; BC7 tells. Cure: the room's lines go first; files made before are made
again (their stamp begins with 2). The files of `access_stage.py` had it too (cured; `bg00_room30_b.pac` in `doorcam\access` is the new one, the two older files there keep the fault). By reading and by the pictures; **not played**.

### The men's light and the other cameras (read after BA9, written, **not played**)

**The men's light.** Each man and each weapon keeps his own copy of a light set of the arena's bank (`hctp/light.cpp`). While away the copies get
HCTP's light of room 30, the same code as in a match that starts there. Its line is read from the player's own room mod (`hctp.txt` of the row
`BackstageAccessRow` finds) as the match is placed: a ring match doesn't load the room's data. Weapons: those of the rooms whose light is left to the code; a stock weapon
keeps the arena's, as in the HCTP rooms. Back at the ring everybody takes the arena's set again, the way the game does it (`sub_8257E6B8`,
`sub_82224720`). No such mod or line: the men keep the arena's light, and the log says so.

**Cameras that can take over** (`sub_822285F0` asks both before it frames the men itself):

| camera | when | while away |
|---|---|---|
| `sub_822AC450` | exactly one man played by a player, the others by the computer; he is outside the ring (or in motion 722) and somebody is in one of a list of motions. BA9 had no player, so it could not show there | answers no; starts afresh at the ring |
| `sub_822F1E60` | exactly two men, both outside | answers no (68ee756b) |

With three men or more neither the second one nor any other I found takes over; the match camera stays, and it frames up to six in the room. Two more builds of
the match camera are framed as well now: the one frame it makes as a big move's cut begins and ends (`sub_822280B0`), and the rumble's camera
(`sub_82331980`, `sub_82331638`), which stands in the match camera's place in that match. Any other view is left as the game makes it and named
in the log (`a view built from ... left as the game made it`).

| BA23 | as BA9, on a build with these cures | pictures 1.5 s and 6 s after the arrival, and one on the stage after the return: floor, walls and ceiling there, in the colours of room 30 in a normal HCTP match; both men in the picture, the camera follows; no band, no ring; the arena's light on the stage as before. Log: `the camera for two men outside the ring is switched off` (only if it was on), `the room's light - set 100's fill ... made flat 2.00`. Also `room 30 has the records 100-132, 1 of them off at its start`, `32 of the room's shown` at the arrival, and no `queue full` in the whole run. No black rectangle, lower right or upper left; after the return the crowd and its signs are there again |
|---|---|---|
| BA24 | as BA23, on a build with the men's light | the men in the room lit as in a normal HCTP match in room 30 (a picture of each, same place); back on the stage as before the trip. Log: `light: room 30: HCTP's light on the wrestlers` or no warning about a missing `light` line, then `light: the arena's own again on N men` |
| BA26 | BA21's match again (`SVR2011_TEST_BACKSTAGE_GO=1800`, no way back) or any whose log has a third man | log: `fighter 2 (person ..) isn't taken along - shown 0, act 0`, `2 men to room 30`; if he comes in while they are away, he is at the ring when they are back, and the camera in the room never swings towards the ring; if he is a scene's, `a scene of the match, step 1 .., its cast: ..` names his superstar number and `.. waits until everybody is back` follows, never `is in the match at the ring`. The men fall and get up in the room without being left out |
| BA25 | one player and one computer man, then a player and three computer men (triple threat or fatal four way); to room 30, a big move there | everybody in the picture, the view never leaves the room, not for one frame at the big move's start and end. Log: any `a view built from` line goes into the report |

### BA21 on exe_m16 (27 Dec): a third man came along who wasn't in the match yet

Person 2 was in the middle of the ring from frame 125 on, motion 0, never seen; the trip put him in the room, where he stood 27 s. No line "run(s) in": another
task than the run-ins' had loaded him (which one isn't known; five more functions load people into a match, callers of `sub_8217CB48`). Cure, **not played**: who isn't
shown (+476 is 0) and has no motion stays at the ring; from the room only those come back, and only those are in the picture, who stand in it.

**Who loaded him** (read in the game's code, 27 Dec; that it was this one in that run is likely, not proven): a scene of the match itself. For some matches the
game picks a scene (phase 2 of its scenario object, `*0x82EC4B54`); as the match starts, `sub_825BDFD8` loads its cast hidden, without a motion, in the
middle of the ring, where he stood. `sub_825B4730` then waits until the match is quiet, fades out, shows the cast and sets the scene up at the ring. Now, **not
played**:
- While everybody is away it stands still, as the run-ins do, and comes when they are back. Log: "a scene of the match (step ..) waits until everybody is back".
- No Y at the gate from its fade until it is set up, twenty seconds at most. Whoever it brought in is taken along afterwards.
- Its steps are in the log with the cast's superstar numbers: 1 waiting, 3 the fade, 11 set up.
- Should anybody else come into the match at the ring meanwhile, one warning says when and where: "is in the match at the ring at frame ..".

At the match's end 7259 small blocks (5647 KB) of the stage are still in the fallback memory with one room, 10688 (9533 KB) with five: they stay for the whole match.

## The way for SYM (27 Dec: written, checked offline only, not played)

**The place.** SYM's Corridor (room 120) lies at x -73 to 323, z -588 to -195, nearer to the ring than room 30. The test "beyond x 80 and z -400" is
wrong for it. Measured in the files: the collision of all the game's arenas (0-19, 22; sets 996 and 999) is the same box, x -100 to 100, z -119 to 322. No
room of either set comes nearer than z -195 (HCTP's five: -315 at most). So one test does for all: **z below -157**, whatever x. A ported arena can have a
longer collision; it gets the access only if its own ends before that line.

**What differs per way** goes into one record in the code, picked when the match is set up, in place of today's constants for room 30:

| | HCTP | SYM |
|---|---|---|
| room | 30 | 120 |
| gate at the ring | top of the stage | the same, and two at the stage's sides (142, 143): "SYM's side gates" |
| gate in the room | 201 (92, 0, -435.5) | 118 (125, 0, -261.1), its eight places from the `door 118` line above |
| models | 0-19 | the set's own `room 120` line, or 0-19 where a set has none (sym120) |
| hidden models | the `behind` line: 15 | the `behind` line: 1, 3, 9, 10 |
| package | `78WB` | the manifest's `gimmick=` (`SYWB`, `SY20`), read and not written into the code |
| records shown | the `room` line, less its `still=` ones | the same rule, 1000-1009 for room 120 |
| light | the room's own `light` line, by its number | the same |
| camera | HCTP's framing by the room's point | SYM's own that turns, round the Corridor's zero point (125, 0, -391.1): `src/sym/sym_camera.cpp`, written by sym-camera |

Written: the record is `kWays` in `backstage_access.cpp`; hidden models and records are read from the set's `hctp.txt`. The tool made arena 0 with room
120 of `symworld`: numbers 370-389 free, no name clash, 10.5 MB, compresses in place.

**SYM's camera** (27 Dec, not played). `AccessSymStep` takes one step with each update of the match, as in SYM's rooms, and starts anew at each arrival; a picture only
shows it. Its first picture for two men just come in: eye about (125, -32, -139), 97 from them, looking back at the gate (worked out with its formulas, the same as sym-camera's
number for gate 118). The way the stick turns men goes by the room's rule while they are there: HCTP's rooms always "up is into the room", SYM's Corridor by its camera.
Before, it went by 2011's view, as at the ring.

**SYM's side gates** (27 Dec: written, syntax check only). 142 and 143 in the Corridor lead to the two sides of SYM's stage, x -120 and 120, z 250. Our rooms are SYM's turned by half a
turn, not mirrored, so 142 (our x 13) belongs to the stage's x below 0. 2011's stage ends at x 66 and the arena's collision at 100, so the gates are at x -48 and 48 on the stage, z 287, reach 10
(the one in the middle: 0). Who goes by a side gate arrives at that gate's eight places in the Corridor, and comes back at that side; he can leave the Corridor by any of the three.
Measured in arenas 0 to 8 and 10 to 19: flat floor at the gates and all places, the nearest wall 5 to 18 away. For each arena's file this is measured again, an arena mod's too (`FindPlaces`,
`AccessPlaces::sides`): no room for them, or a gate or place of its own (`backstage_gate=`, `backstage_arrive=`), and the ring has the one gate; the Corridor's three then all lead back to it.
Log: `the two gates at the sides of the stage are open / shut`, `.. side gate 1`. HCTP has one gate only (201). Test: `SVR2011_TEST_BACKSTAGE_GATE=1|2`, with `_GO` and `_BACK`.

**Settled by reading (27 Dec):** no object moves at 118, 142 or 143, SYM has no model for any of them (sym-rooms, sym-camera); what moves at the Corridor's other gates is a door scene of the
room's own code. The hidden models 1, 3, 9 and 10 (101, 103, 109, 110) stay hidden by the set's `behind` line and are shown while a door scene, a trip camera or a fixed camera has the picture
(`BehindDoors` -> `BackstageRoomBehind`); the ways to and from the ring are a cut under black and need none of them. E8 is the look at it.
* **A table in SYM's rooms** (Locker Room 133 in `symworld`; written 27 Dec by reading, not built or played). The game loads the table's motions (child 7, 3 MB, `sub_82325E78`)
  in a ring match only when the rule bytes +18 (table match), +24, +51 or +56 are set. Main's decision (27 Dec): with SYM access they load with the match when the memory allows it,
  else the table is left out of the room for that match, with a line in the log. Nothing is left out without that.
  * Mine: `BackstageAccessWantsTable()`: a table is in the row, all rooms are in the arena's file, the rooms' code is on, and `kFullNeeds` + `kTableNeeds` (3 MB since 30 Dec, before that 12:
    3 MB stay, the group's file is 9.5 MB while it is read) are free. Then the second loader of HELL IN A CELL's weapons (match_types.cpp) reads `MOT/RUWM` child 7, the same
    file as `RUBS`'s. `SVR2011_TEST_BACKSTAGE_TABLE=on|off` decides instead.
  * Core's: `BackstageAccessTableMotions(ctx, base)` asks the loaded banks themselves (2110, type 11) before a room's weapon 5 is made. It covers a read that failed, too.
* A weapon left alone aboard the Station's train goes past the line: `BackstageAccessRoomAt` asks sym-code's note of what is aboard (`WeaponAboard`).

## The row on the match card (27 Dec: written, syntax check only, not played)

On the VS screen, LB / RB or a click: `BACKSTAGE ACCESS  < OFF / HCTP / SYM >`. OFF at first, kept as the setting `backstage_access`. Only installed room
mods are offered. Hidden online, in Road to WrestleMania and while another screen lies over the VS screen; otherwise greyed, with one line why:
"Needs a backstage mod: HCTP or SYM rooms.", "The ring can't be left in this match.", "Not in this type of match yet.", "This match is backstage
already.", and with a choice made "Not in this arena." The choice counts from the match's load, for a rematch too (`backstage_choice.cpp`).

**The arena's file** is made by the game from the arena's file as it is served at that moment (a custom arena's, one with its own screens, the game's) and
the room mod's. It lies in the game's own folder, `Mods/ArenaAccess/<arena>_<hctp|sym>.pac`, about 10 to 11 MB each for the game's arenas; never on
another drive. Beside it a `.stamp` with both files' sizes and times: if one differs, it is made again. The six used last are kept (about 65 MB), older ones
are deleted by exact name. It is started on the match card, in the background; a load that comes first waits for it. Before each match's load the
arena gets its own file back. With the crowd reduced, `crowd_off.cpp` makes its copy of it as of any arena; that copy goes with it.

**Arenas.** Floor is looked for in the arena's own collision, at the gate and at the places to come back to. 9 (Royal Rumble) and 22 have none there (their collision is the
same, with the walkway and the stage's walls where arena 0 has them, but no raised floor). They need none: the game keeps everybody at y 0 or above (`sub_821E5910`), and their
walkway and its end are drawn at y 0. So they have the same gate and the same places, at y 0 (27 Dec, read and measured in the files, not built or played: BC4). A custom arena needs: the stage last in its file, 20
free model numbers in 330-398, floor at the gate, no floor beyond z -152. `backstage_gate=` and `backstage_arrive=` are read now (facing 90 looks to -x).

**Which matches.** The ring can't be left: by the option bytes +9 cage, +20 cell, +41 chamber, +59 inferno, +6 over the top rope, a ring or over the top
rope picked in the MATCH CREATOR included, and the Royal Rumbles. RING OUT (+27) is the count-out: allowed, it is held while they are away.
Allowed now: one on one, triple threat, fatal 4-way and tornado tag, as normal, Falls Count Anywhere, Extreme Rules, table, ladder, TLC, First Blood,
Last Man Standing, Iron Man, submission.

**Not yet, all wanted before 2.3.0** (greyed; `SVR2011_TEST_BACKSTAGE_KINDS=1` opens them for a test):

| Kind | Rules | What is missing |
|---|---|---|
| Handicap without apron | 0F, 11 | a run: BC12 |
| Battle royal, OVER THE TOP ROPE off and a RING OUT picked in the MATCH CREATOR | 22, 23 (24, 25: over the top rope on, never) | a run: BC12. Who is eliminated stays at the ring. Without a RING OUT nobody can leave the ring (+4 of its record is locked on): no way backstage |
| Tag with men on the apron | 03, 08, 09, 0B, 10, 12, 13 (05 and 06 have managers too) | a run: BC8. Written 27 Dec, see "Tag matches" |
| Managers | 01, 02, 05, 06, 07, 2C, 2D | a run: BC9. Written 27 Dec, see "Managers" |
| Special referee | 53 | a run: BC10. Written 27 Dec, see "Special referee" |
| Gauntlet, Slobber Knocker, Gauntlet Eliminator | 52, 58 | a run: BC14. Written 27 Dec, see "Gauntlets" |
| Lumberjack | 55 | a run: BC15. Read 27 Dec, see "Lumberjack" |
| Six men and more | 4C; 26 has five places (08 is a tag match: two go) | a run: BC11, see "Six men" |

Not looked at: the port's own three stages, elimination and mystery opponent, which use the allowed rules' numbers.

**Tag matches** (written by reading, not built or played; greyed until BC8 has passed). A man's tag state is his +446: 0 in the match, 1 the partner
outside, 8 a partner who came in without a tag, 4 and 5 out.

* **Who goes:** the two in the match, whoever of them presses Y. A partner stays where he is, on his apron: nothing to give up or take again. With three
  a side or more it is still two in the room.
* **The partners meanwhile:** not shown (+476). The game then leaves out the middle of his update (`sub_82214790`: place, area, rules), but not all
  of it: the 116 things a man can begin (`sub_822EE2E0`) and his part of the tag match (`sub_822416B0`, a task of its own: climbing down, clapping, which
  fills the meter) would run on. So `BackstageAccessHolds` stops both his control (`sub_82216C58`) and that part. 5eb1ee32 held the second one only.
* **His pad:** its own update (`sub_8221D320`) runs on, so a button held down meanwhile is no new press when they are back. Climbing in and down ask for a
  new press (`sub_8221BEE0`, kind 0); a direction held starts the clap, as it always does.
* **The match ends while away:** the scene after it calls `BackToRing` before it loads (see "Won in the room"), and that shows partners and managers again
  with the referee. In the scene's load only the weapons' "shown" is read [C asm]. Between the end and that load they stay unseen, as the ring does.
* **One exception:** a second player's partner who has climbed down to the floor goes along. On the apron he waits, unseen, until they are back.
* **No tag while away:** the game's own rule. `sub_822A9C88` wants both men with +444 = 0, and everybody backstage has 1. With one player to a team the
  pad follows the tag, so the player is always one of the two.
* **To watch:** a tired computer man wants to tag; whether he walks at the wall towards the ring instead of fighting can only be seen in a run.

**Managers** (written by reading, not built or played; greyed until BC9). A manager is one of the men 2 to 5 with role 2 (+2624). He is left at the ring as a
partner is, hidden and held where he stands; one a second player controls goes along when he is on the floor. No scene or task of a
manager's own was found that would have to wait (a search, not a proof). The gate is opened by one of those in the match; by a partner, a manager or a referee only
where no player wrestles.

**Special referee** (53; written by reading, not built or played; greyed until BC10). He is one of the men 0 to 5 with role 1; there is no ordinary referee then.
The computer's stayed at the ring until 28 Dec; he goes along now (the user's wish, see the end of this file). A player's goes along from wherever he stands, and where he is the only player (YOU
REFEREE) his Y opens the gate. He counts nothing in the room: a cover is good only when the man covering is inside the ring (`sub_82243E38`: +444 = 0),
except where falls count anywhere (option +1 = 2). Count-out and disqualification are off as in any trip. Where he stays at the ring, see "What counts in the room".


**Six men, handicaps, battle royal** (read; not played; greyed until BC11 and BC12). Nothing had to be made for them: the camera (`FitCamera`) and the arrival take
any number, both gates and the way back have six places each. Drawing: at the ring six men and 1062 meshes were all drawn, and in a trip the arena is hidden;
so it should be less, not more. New for all kinds: **a man who is eliminated** (+446 = 4 or 5) and may still be walking away stays at the ring, hidden and held; he walks on when they are back.

**Gauntlets** (52, 58, Slobber Knocker, Gauntlet Eliminator; written by reading, not built or played; greyed until BC14). A man who waits is not shown, role 3; only the entry task
`sub_82328AA0` shows him and sends him in. It stands still while everybody is away. The way backstage is shut while a man is on his way to the ring (20 s at most, as for a run-in).
Nobody loses in the room, so the next man isn't needed there. Gauntlet Eliminator's men come by the clock: that clock stands still too while they are away. A beaten man still
walking off stays at the ring; Slobber Knocker takes "not shown" for "he has left", so it puts nobody back in line until they are back.

**A man at his side who walks out** (BC22 in room 120 on m20, 27 Dec; seen). Triple H stood in the room for 8 of 10 minutes, mostly at the wall on the ring's side. He was no run-in: he
is in the match from its load, on John Cena's team, though the rule was a plain 2B. The same start without a trip (tm19_bc19): he makes a gesture at ringside, walks up the ramp and is taken
out of the match at its top, about 16 s in (unseen, at 200 0 0). The trip at 11.9 s caught him on the ramp. tm20_bc22g is the same case; tm19_bc17h took along one who sat at ringside.
Likely, not proven (the log doesn't have his role): he is a manager, and passed for a player's man because the game gives computer men a player's number too. Written now, not played: only
a man without the computer's AI counts as a player's; every role but a wrestler's and a gauntlet's next man waits at the ring, and so does whoever is leaving (+1520). Each
departure logs `fighter N at the departure - team, role, tag state, port, ..`. If such a man still comes along, that line says as what.

**Seen on exe_m21** (57b4b50f, hctp-baseline, 27 Dec; no critical line): B7 passed, a trip there and back, and a match won backstage with a rematch and a trip in it. Memory free 139 MB at the
choice, 111 with the stage loaded, 92 to 98 with the rooms' objects there (HCTP, one on one). B2's log for HCTP, arena 1: 160 records of the room's package, none of them the arena's by the game's
search, room 30's 33 all there; motions 12500 to 13999 in two banks. BC23 and BA26 didn't come about and are repeated.

**The second comes along all the same** (BC23 on exe_m22, failed; `m22_bc23_second_goes_along`). The departure's line says what he is: role 3, tag state 1, played by the computer,
not marked as leaving, shown, on the ramp. He stood in the room for 65 s beside the fight. The rule above let every role 3 along, because a gauntlet's next man has it.
So the man of BC22 on m20 was most likely a second as well, not a manager.

Who is who, by role (+2624) and tag state (+446), read in the game's code:

| who | role, tag state | goes along? |
|---|---|---|
| a wrestler | 0, 0 | yes |
| a partner on the apron | 0, 1 (only with option +58) | a player's, when he stands on the floor |
| a manager | 2, 1 from the start (`sub_822A5048` gives it to every role but 0) | a player's, on the floor only |
| a special referee | 1, 1 from the start | yes, a player's and (since 28 Dec) the computer's |
| the usual referee and the announcers | not among the six | no, unseen meanwhile |
| a second: loaded with the match, shown from the start, leaves by himself | 3, 1 | **no** (went along on m22) |
| a run-in who hasn't come in (`sub_822F5CC0`) | 3, 1, unseen | no |
| a run-in who came in (`sub_82249588`) | 3, 3 or 0, 0 | yes |
| a gauntlet's men (52, 58) | 3 | those shown |

So role 3 waits at the ring while his tag state is 1, outside a gauntlet. Two more faults in the same rule, found by reading, cured with it: a player's own manager or special referee was
looked for with tag state 0 and so never came along; and in a tag match a run-in ally who had come in (state 3) passed for a partner and stayed behind. Syntax checked, **not built or played**.
In that run the second walked on up the ramp after the way back and was gone; he should do the same from where he was left. BC23 again, BA26 for the ally, BC9 with a player as manager.

**The second stays at the ring** (Fold, 29 Dec, 202990, plain 1v1 in arena 1 with HCTP's rooms, p4_pic2.log). TED DIBIASE, person 2, role 3, tag state 1, at ringside (73 0 -77):
`waits at the ring`, two men to room 30, two back after 1200 updates, he where he was left; the stage whole in the picture, 89 MB free at the least. The game picks him itself, now and then,
as the match is set up (another one in each start: EVAN BOURNE, TED DIBIASE), so a `match:` line with a person 2 in a one on one is no fault of a test's route.

**The room's weapons after a RESTART** (F2 on exe_m22, tm22_f2h_2: 23 weapon objects became 27). The game deletes none: a restart puts every weapon it doesn't place itself out of use
(`sub_8227D130` -> `sub_821CECB0`: whole again, unseen, at 0 0 0, +2596 = 1), and the room made four new ones. Not a write past the lists: `Visit` makes none from 40 of 48 on the action list,
so after some four restarts the room would have been without weapons. Cure (`a014c0ac`, hctp-core; syntax checked, **not built or
played**): the ones made before are put back in play by the game's own call (`sub_8227CEB8`), log `in use again, slot N`. A scene in the middle of the match no longer makes
the room forget what lies there either. F2 again: six times RESTART from room 30, the numbers at every first arrival the same.
The other ways out: QUIT gives the stage back and all its weapons with it (tm22_f3h: only the arena's own, 0 to 18, in the next match); a win in the room does the same with the match's end, and
a REMATCH either way, but neither has been played with the numbers read. A ring weapon taken into the room is put back or out of use by the restart like any other, a room's weapon carried out
to the ring is one of ours and is used again. **A guard** for the lists is in the port already (`weapons_page.cpp`, `sub_821E6918` and `sub_823ACC90`): a full list takes no more, once a match
in the log as `the match's action list is full`.

**Who came along and has no place of his own at the start** (an ally who had come in): a restart sets a man's state and height anew, not his x and z, so he would stand in the room. Now each
one's place at the ring is kept as they leave, and whoever is still behind the room's line at the new match's first update is put back there; log `a new start, fighter N was still in the
room's place`. Whether he is then shown or not is the game's doing, as after a restart at the ring. Syntax checked, **not built or played**.

**The black on both ways** (tm22_b5y_3, a picture 3 updates after the way back: the arena, men and camera still the room's). It was fully black then: the black holds until both have stood for
five updates (`arrival: held`), then the camera is made anew, then it fades in over 20. Now four updates more of full black after the camera, both ways. Not built or played.

**The pads on the way** (tm22_e2c on exe_m22, seen once). Three updates after the men were placed on the stage the computer's man set off, at update 15 he took hold of the other (act 102), and
the arrival's check put him back on his spot, out of the hold: the other stayed in act 102 for good. HCTP's doors stop every pad until the arrival holds (`DoorPadsStopped`), and so does the way
in, but on the way back the room sleeps and nothing asked. Now `BackstageAccessPadsStopped`: from the placing until it has faded in, both ways, the players' pads, the computer's word and the
word online. Not while
the match's clock stands (pause menu, match end): neither arrival nor fade goes on then, and a menu needs its pad. Row E9: ten ways back with a computer man close by, SYM and HCTP: `arrival: held after 5 updates` each time, no `NOT held`, no `placed again`, nobody left in a hold alone;
and nobody hits or walks before the picture is there, either way. Syntax checked, **not built or played**.

**A new start while somebody rides on SYM's train** (found by hctp-core by reading). The train leaves past the room's line, z -157, to about z -36 with a computer man alone. `BringBackLeft` looked
at that line only, so a man there was taken for one at the ring. Now his last place aboard is kept (`NoteRide`), and if he is still within 6 of it after the new start he is put back where he stood
before the trip. Row E10: SYM, room 123, RESTART MATCH as a computer man rides out alone, 100 to 200 updates after `the train leaves`: everybody at his place at the ring, drawn, the pads work.

**The referee aboard SYM's train (27 Dec, tm23_e7city).** `sym::OnTrain` said yes for everybody while somebody came in by the train, so the unseen referee was a man of the room, was seated
aboard, and after the way back walked behind the stage. Cured there (sym-code, 83268981: it answers by name); `RefereeBack` in `Return` is a second safety. Row E11: SYM, New York world: aboard the train back from Times Square, the way back to the ring, then a cover in the ring: the referee stands where he was at
the departure and counts; no line `the referee was moved while they were away`. Not played.
Syntax checked, **not built or played**.

**One picture at the arrival lacks some draws** (m22_b3b and tm21_b3h, both with `SVR2011_TEST_BACKSTAGE_ROOM=1`: `render command queue full in part 3`, at 10753 of 12288). Open. 10753 is
where the port begins to leave draws out, not what the picture needed. Only draws were left out, no state, once, in the black: nothing to see. With the room's own code awake 50 of the room's
objects count as shown instead of 32: the 17 weapon shadows and the shutter's second one, small things that hardly explain it alone. The next such run with `SVR2011_TEST_QUEUE_PARTS=1`
shows how the parts fill up to then.

**The RAW band in the room** (B3 on exe_m21, picture `m21_b3_no_weapons\shot_900005.png`; cause read, cure written, not played). The bands along the stands are lists of models shown
one after the other (entries 60011 to 60013; ten models, 320-329, in arena 12 280-289). The load takes them out of the usual draw, and `sub_823AB708` draws the one whose turn it is without
asking whether it is shown, so our switching off never reached them. Arenas 0, 1, 2, 6, 9, 12, 17, 18 and 22 have such lists; it shows where the camera looks out of the room's open side.
With the access on that function now asks. The camera is right, and the black there is most likely the room's own; the three soft grey spots are most likely its lamps' glows (not checked).

**Who gives player 1 a second** (read, 27 Dec; `sub_825AAE08`, `sub_825BC348`, `sub_825BAA90`). Not the champion, the rule or the superstar by itself: at each match's set-up the game lists
the scenes that fit (rule, brands, who is in) and draws one or none, each with its own chance; some of them bring a person into the match. So it is luck: 13 of the 59 test matches of 27 Dec
had a person 2. `SVR2011_TEST_FORCE_SCENE=1` (in m21) draws until there is a scene, with or without a person; `=second` (after m21) until one brings a man at player 1's side, 60 draws at most:
log `asked n time(s) for a second at player 1's side: superstar n`. The person and the scene stay the game's own pick.

**Lumberjack** (55; read, not played; greyed until BC15). It can be done, and next to nothing had to be made. The four are managers to the game (role 2), so they wait at the ring, hidden and
held. That they throw a man back is the port's own (`LumberjackController`): they keep to their posts, reach 26 units, and take one man every three seconds at most. So he can get past them to the
ramp, and on the stage (y -18) nobody is taken. Leaving is harder than in other matches, as it should be; only a run shows how hard.

**The port's own kinds on allowed numbers** (read 27 Dec, not played; no code needed). They have access already, because they use the numbers of allowed kinds. *Three Stages of Hell* changes only the
live rules and takes a fall back; people and room are untouched. *Elimination* (0D, 0E with option +37): the beaten man gets state 4, so he stays at the ring; the readers of his state
that were looked at only skip a man who isn't shown, none takes him for gone. *Mystery opponent* is a one on one, its secret is over before the bell.

**What counts in the room, and who counts** (27 Dec; read and written, not built or played; must be in 2.3.0). The game itself decides what counts outside the ring, and that is left as it is:

* a cover only where falls count anywhere (`sub_82243E38`, option +1 = 2), a submission too (`sub_821F24A8`; +7 has to be on);
* a table (+18), first blood, a man down for ten in Last Man Standing (+26): anywhere, in the arena as in the room;
* everything else (pins and submissions in the ordinary kinds, count-out, disqualification): not in the room.

The referee stays at the ring, though, and the game leaves the calling to him. The judge's update `sub_822478F0` looks for a man with role 1, shown or not, and puts him down at judge
+116; then only his slaps move the count (`sub_822EB8D8`). A submission, a table or first blood is only noted for him (`sub_82212278`, 0x82E3CCA8) and wiped if he doesn't call it. So
until now nothing could be won in the room. While everybody is away and no referee is shown, the game now gets the answers of a match without a referee:

* `BackstageAccessCounts` sets +116 to 0 just before the pin (`sub_822446E0`) and the count of ten (`sub_82245DF8`): the judge counts by the clock, as in the game's own backstage matches
  and as with the normal-moves option there. The computer's kick-out below 60 fps has the same care as with the referee (frame_rate.cpp);
* `sub_82212278` answers no: the result counts at once, by the same function and with the same code the referee would give (first blood: the code of a match without one).

A referee played by a player who went along counts himself. At the ring all of it is the game's own again: +116 is worked out anew each update.

**The gate at the ring** (27 Dec; read and measured in the arena files, not played). Every stock arena has a wall across the stage at z 292. A man's body balls are 2.0 to 3.5 wide,
so he stops at z 288.5 to 290. The gate was at z 300 with a reach of 10: Y worked from z 290 on, so by reading never. No run could show it, they all went by the test variable. Now it is
at z 287 (277 to 297), and the places to come back to are at z 256 to 272, out of its reach. An arena mod's own gate behind a wall is refused, with the reason in the log. The gates in
the rooms have 5 units and more of floor in front of their wall.

**Recordings.** `match.json` has `backstage_access`. A replay with another choice than the recording's plays nothing back and says so in the log;
`replay_match.ps1` sets the choice.

**Online:** "Online", at the end.

| Row | What to play | Right |
|---|---|---|
| BC1 | HCTP rooms installed, one on one, arena 0; on the VS screen RB until HCTP, then play; no access variables | the row readable and nothing under it; log `... bg00_hctp.pac made`, `HCTP for this match`; the way there and back as in BA9 |
| BC2 | a rematch, then a new match with the row on OFF | the rematch has it; the new match none: no prompt, no line `for this match` |
| BC3 | no room mod; steel cage; tag; Royal Rumble; a cage picked in the MATCH CREATOR | greyed, the right line each time; the match plays as always |
| BC4 | arena 9, then 22 (from the build with this on; "Not in this arena." before); a custom arena | the row can be chosen; Y at the end of the walkway, on the flat floor; back: everybody stands on it, nobody sunk in or in the air. The custom arena works, or the log says why not |
| BC5 | BC1 with SYM (`SVR2011_TEST_BACKSTAGE_CHOICE=sym` does it without the row) | they stand in the Corridor, floor, walls, light; Y at its gate and back |
| BC6 | BA23's run once more with the access variables | as on m18: the room's numbers now come from its `hctp.txt` |

## What runs with the access off, per file

Steps 2 to 4 against main d7016012, which has step 1, the heap cure and the heap's log lines. "Off" is: no `SVR2011_TEST_BACKSTAGE_ACCESS`.

| file | new in an ordinary match | what it does when off |
|---|---|---|
| `backstage_access.cpp` | hooks of `sub_82181320`, `sub_82189470`, `sub_824B12A8`, `sub_82189858`, `sub_82242A00`, `sub_822F6E10`, `sub_825B4730`, `sub_82244DF8`, `sub_822473B0`, `sub_82212410`, `sub_821874C8`, `sub_82187610`, `sub_82187758`, `sub_82771750`, `sub_822F1E60`, `sub_822AC450`, `sub_822416B0`, `sub_82328AA0`, `sub_82212278`; `BackstageAccessUpdate` and `BackstageAccessCamera` | a test, then the game's function as it is; the update and the camera return at once |
| `frame_rate.cpp` | `sub_822446E0`, `sub_82245DF8` (`BackstageAccessCounts`) | a test, then as before |
| `superstar_mods.cpp` | hooks of `sub_82395E10` (each motion set), `sub_823C1B10` (each motion played on), `sub_82309798`; one more test in `HctpWeaponX`, which both motion searches call | the setter goes straight to the game's; the two others keep a 0 aside and call the game's; `HctpWeaponX` gives the type back as before. In an HCTP or SYM room it goes on as before |
| `weapon_mods.cpp` | `sub_8227ED88`'s hook asks for a row; `ThrownAs` reads one more switch; the start-up list | no row: the places stay the player's. `ThrownAs` answers as before (outside a room no weapon is a room's). Nothing is listed |
| `weapons_page.cpp` | `NineOf` asks for each weapon mod whether it is here | always yes |
| `match_types.cpp` | the weapon list's hook asks for a row; the camera's hook calls `BackstageAccessCamera`; the control's hook (`sub_82216C58`) asks `BackstageAccessHolds` | no row: goes on as before; the camera returns at once; nobody is held |
| `hctp/climb.cpp` | `AccessPlace` in `sub_821E5910`'s hook | keeps -1: the game's own place |
| `hctp/world.cpp` | `PublishAccessPrompt` | never called |
| `hctp/light.cpp` | the light bank's hook calls `BackstageAccessLight`; the three hooks that take a light set again (men, weapons) ask `BackstageAccessAway` first | returns at once; no, then the HCTP rooms' own test as before |
| `sym/sym_effects.cpp` | `StageLightSet`, a question to the bank | never called |

## The shadow missing in a trip (27 Dec: open, cause not found)

Seen in pictures: an ordinary match in room 30 (build m16) has a soft shadow under each man, the trip on m18 none. Different builds, places and picture
sizes, so likely, not proven.

How it works [C]: the shadow is one object, `0x82EC1A88` (a map of 1120 x 1120). At a match's start `sub_82587D20` gives it heading, pitch and strength
from a table by arena in `misc.pac`; the match camera gives it its range each time (`sub_82227E38`: the nearest and the farthest person or weapon before
the camera, less 5, plus 105, in arena 78 plus 135). A model takes it by its letter `p` (`sub_82187FB8`, `sub_82186500`) while the object's +12 is set.

Ruled out by reading: the table (arena 0 and 78 have the same values: 20 %), the letters of the merged file (370, 373, 378, 379, 380 have `p`), the people
left at the ring (HCTP's camera looks away from it: they are behind it and not counted), the light (both have the same flat set).

| Row | What to play | Right |
|---|---|---|
| BC7 | on one build, with `SVR2011_TEST_SHADOW_LOG=1`: a match in room 30, then BA23's trip with the two men near (117, -440), pictures of both | the lines `shadow:` of both; from them it can be worked out whether the men are in the map and whether anything takes it |
| BC8 | normal tag (03), HCTP, arena 0, `SVR2011_TEST_BACKSTAGE_KINDS=1`, `SVR2011_TEST_BACKSTAGE_GO` / `_BACK`, about 60 s away; then once by hand with a tag before and after. Then 08 (six men) | log: two men to room 30, two lines "isn't taken along - tag state 1"; they face each other and fight, and don't walk at the wall; nobody at the ring moves. Back: both partners on their aprons as before, the meters as before, a tag works, a pin counts |
| BC9 | one on one with managers (01, then 02), then tag with managers (05), set up as BC8 | log: "isn't taken along" for each manager, two men to the room; back: the managers where they stood, moving again, their interference as before |
| BC10 | special referee (53), set up as BC8: once with the computer's referee, once with player 1's controller on the REFEREE panel | the computer's: three men to the room (since 28 Dec). Player 1 the referee: his Y at the gate works, three go; a cover in the room gets no count and no prompt; back: a pin in the ring is counted as before |
| BC11 | six men (23, then 4C), set up as BC8, both ways (HCTP, SYM) | six in the room, nobody inside another or a wall, all in the picture; no `queue full`; the frame rate no lower than at the ring; back: six on the stage |
| BC12 | handicap 0F; battle royal 22, going as soon as somebody is eliminated | 0F: all three go. 22: the eliminated man has the line "isn't taken along - tag state 4" (or 5), the others go; back: he walks off, the match goes on and ends |
| BC13 | normal tag (03) won in the room, set up as BC8 without a way back. A pin can't do it: a cover is good inside the ring only, and so it doesn't count there. So `SVR2011_TEST_LOSE=<n>,60`, n = the other team's man who is in the room at that time (BC8's lines name him; it does nothing for a man who waits) | `at the ring again (a scene after the match)`; the winner's scene in the arena with both partners shown; a rematch with all four and the referee |
| BC14 | gauntlet (52), Slobber Knocker (`SVR2011_TEST_SK_BEAT` for a beaten man), Gauntlet Eliminator with a trip over 1:00; set up as BC8 | the prompt is gone while a man walks in; two in the room; Gauntlet Eliminator: "NEXT ENTRANT" stands still away, he comes after they are back; Slobber Knocker: the beaten man walks off, nobody stands still on the ramp, the next one comes |
| BC15 | Lumberjack (55), set up as BC8; once by hand: walk from the ring to the stage and press Y | four lines "isn't taken along"; two in the room, nobody grabs them there; back: the four at their posts, grabbing as before. By hand: the ramp can be reached, and how often one is grabbed on the way |
| BC16 | triple threat with ELIMINATION: one man beaten, Y while he still walks off, back again; then Three Stages of Hell (`SVR2011_TEST_3S_FALL=30`) with a trip in its second stage | "isn't taken along" for the beaten man, two in the room; after the return he walks on and leaves; the match ends with the last fall. Three stages: score and stage the same before and after the trip |
| BC17 | **must pass before 2.3.0.** Falls count anywhere one on one (2B), no way back, a cover in the room: by hand or two computer men left long enough. Then a submission there; then a kick-out | log: `the judge counts by itself in the room (mode 1, ..)`, `pin count: 0 -> 1`, `1 -> 2`, `2 -> 3`; the numbers are heard; a kick-out stops the count; then `at the ring again (a scene after the match)`, the winner's scene in the arena. Submission: `a result in the room counts without the referee`, the match ends. Back at the ring in a second match: the referee slaps and counts. **m19, 27 Dec (tm19_bc17h): the pin passes** (0 to 3 in the room, the voices, back at the ring, the winner's scene, results). Still to be seen: the kick-out, the submission, the second match |
| BC18 | ordinary one on one (00): a cover in the room. Then Last Man Standing (3B) and a table match with a man down, or put through a table, in the room | 00: no count, no `counts by itself`. Last Man Standing: `(mode 5, ..)`, ten, the match ends; up before ten: goes on. Table: `counts without the referee`, the match ends |
| BC19 | **the first thing by hand.** Any allowed match, arena 0, no `SVR2011_TEST_BACKSTAGE_GO`: leave the ring, walk up the ramp to the wall at the back of the stage (or let `SVR2011_TEST_PLACE` put him at 0,86 after the bell, on the floor before the ramp, and walk up from there; not on the stage itself: that aid sets y 0, the stage lies at -18) | "GO BACKSTAGE" shows from about z 277 on, in the middle (10 to each side), with the button; Y works; back: six places in front of the gate, no prompt until he walks to it |
| BC20 | BA25's row of pictures once more, with the choice (`SVR2011_TEST_BACKSTAGE_CHOICE=hctp`, not the file made by hand), and one trip to SYM's room | no black sheets; the white rack stays (it is the room's); floor, back walls and cage whole; dark shadows under the men; compare with a normal match in room 30 from the same side |
| BC21 | after BC1: a trip to SYM's room (`SVR2011_TEST_BACKSTAGE_CHOICE=sym`), pictures at the arrival, with the men far apart, and after walking round the Corridor's ring; the stick held up for a while in both rooms | on m20 or later (m19 has our simple framing in SYM's room: with four men far apart black shows below the floor's near edge, BC20 there). It looks as in a SYM match in room 120: the camera swings round with the men, no black, no arena; up on the stick walks away from the camera in SYM's room, and into the room in HCTP's. Log: `SYM's camera in room 120 ... started`, then a line every 300 updates |
| BC22 | **must pass before 2.3.0.** (Before, on m19: with a player there an ally and an opponent walked to the wall on the ring's side, z -416 of the room's -410, and stood up to 40 s, then fought again; two computer men alone stayed there.) Two computer men, no way back, to HCTP's room for ten minutes, then the same in SYM's; then BA26 with the ally (`SVR2011_TEST_BACKSTAGE_GO=2400`) and four men | they fight to the end, also after they were far apart; the ally joins in. Log: `the computer's grid for room 30 made, 26 x 19 squares` (120: `49 x 49`) as the match loads, `the computer's grid has the room's walls, .. of .. squares` (not 0, not all). At the ring before and after the trip they fight as ever. Run it with `SVR2011_TEST_BACKSTAGE_WAYS=1`: a line `way - ..` a second for each computer man says where he wants to go, where he is sent and by which grid. No `wants` nearer the ring than z -157 but a goal or two begun before the trip (m20: 115 of 198 lines, a weapon at the ring; cure on the build after it). Once more with `SVR2011_TEST_BACKSTAGE_GRID_OFF=1` for two minutes: they should stand still as on m19, "wants" near the opponent and "sent to" near z -100. If "wants" is at the ring instead, his choice of a goal was wrong as well. In the runs with the cure no "wants" may lie nearer the ring than z -157 |
| BC23 | BC22's SYM half again, until a third man on Cena's side is in the match at the load (`match: rule 2B .. (person 2, team 0)`), the trip while he is on the ramp (`SVR2011_TEST_BACKSTAGE_GO=690`); then once with one who sits at ringside | `fighter 2 at the departure - .. waits at the ring` and 2 men in the room, who fight on. After a way back he goes on up the ramp and is gone; the one who sat sits again |

## SYM WINTER and SYM PLAZA (CARS): two more choices (28 Dec 2026; the user's yes the same day)

The match card's row is OFF / HCTP / SYM / SYM WINTER / SYM PLAZA (CARS). In the settings and a recording: `off`, `hctp`, `sym`, `symwinter`, `symplaza`. The number a host would send is 0 to 4, new ones at
the end. Online the host sends it ("Online", at the end); no manifest key is new and no mod's value for the comparison of mods changes by the code.

| choice | the mod it takes | way in and out | rooms | the train |
|---|---|---|---|---|
| SYM | hctp=120 | the Corridor's three gates | the nine of `symworld` | no Times Square there: it takes no player along |
| SYM WINTER | hctp=134, and it must have room 120 (`sym134` alone doesn't count) | the same three gates of the Corridor | Corridor 120, Winter Plaza 134, Station 123, Winter Times Square 136, The World 125, Outside 126 | from the Station to Winter Times Square and back, as in its own matches |
| SYM PLAZA (CARS) | hctp=138, standing past x 380 | ours: a spot at the kerb (412, 0, -468), the men at (434, -459) and (434, -477) | Plaza B alone, with its bike and two cars | none |

- **The Corridor is the last room of `symwinter`'s file.** The rooms' code starts in the first one it reads, so it is told which (`BackstageRoomFirst`, hctp_room.cpp `StartRooms`: hctp-core's line). With too little memory
  the Corridor alone is taken: the triangles before its own come along in the file and are lifted out at the load (`OnlyThisRoom`), so that every number stays as it is.
- **Plaza B doesn't fit behind the ring.** Its road is 660 long (z -588 to 72 in `mods_12`), the rooms' place ends at z -157, and the game finds walls only up to z 600 either way. Cut or turned it would not be SYM's room.
  So it stands **at the side**: the set is made 400 further to the right (x 405 to 645, z as it was), and a second line, x 380 (`kAccessRoomSide`), divides it from the ring. All arenas' walls stand at x -100 and 100
  (measured, 0 to 19 and 22); who was sent away stands at x 200, a desk that an arena mod leaves out lies at x 350. `AccessRoomPlace(x, z)` is the one question for both lines.
  A set from before (its box begins left of x 380) is not taken: the row leaves the choice out.
- **A mod of one room** (`sym138`, and `sym120` alone) has no `room` and no `spawn` line in hctp.txt. On a trip all its objects are the room's, its weapons are the manifest's `weapons=` and its fight box
  is `box=`: set at each arrival by the trip (`Arrive`). Nothing has to be written into the set for it; `spawn` lines there would lay each weapon twice in its own match (sym-rooms, by reading).
- The way back is Y, on foot; a vehicle is A. One press can't do both.
- **Two fighters only**, as in SYM. With more in the match the row says `SYM PLAZA (CARS) is for two fighters only.` and the match plays without access. An ally who runs in during the match comes along like everywhere.
- The first arrival and every later one find the vehicles at their places, as behind every gate. Whoever parks a car on the kerb's spot has to drive it away to get back.
- A choice whose rooms aren't installed is left out; at OFF the row names what is missing.

State of the parts, 28 Dec: hctp-core's two lines are in (1fb9d857). Still to come: sym-code's `RoomWeapon` by `AccessRoomPlace`; sym-rooms' new set of room 138 at +400 (converter fb4d03df, not converted yet; camera zero (445, -317), as in `kWays`); an arena mod's announce table no further out than x 370, in the game and in the Arena Editor (written, Mod Maker's 967c12e3 on room-maker).

**A weapon in the hand** (the user's yes, 28 Dec; m26): on SYM's three choices it is **left behind, going in and coming back**, as SYM does it; on HCTP's way it goes along as before. The one place is `stays` in `PlaceAll` (backstage_access.cpp). He lets go of it in the black before he is moved. A ring's weapon lies at the gate on the stage and is there when he comes back: SYM deletes it, here the ring has to keep its count. A room's weapon lies by the gate in the room; the next arrival puts it away and lays it out at its first place, the same object again, so nothing new is made for it. By reading; not played.

| row | what | expected |
|---|---|---|
| W1 | SYM WINTER, one on one: there, through the doors to 134, 123, by train to 136, 125, back, to the ring | `made - 106 models of all rooms`, `room 120 awake`; snow and snowballs only in 134 and 136; the referee in the ring after it |
| W2 | W1 with RESTART in 134, then REMATCH | everybody at his place at the ring; the next trip starts in 120 again |
| W3 | SYM WINTER, six men; `SVR2011_TEST_BACKSTAGE_KINDS=1` | all go or wait as in SYM's rows; the least free memory |
| W4 | SYM WINTER, `SVR2011_TEST_BACKSTAGE_ROOMS=one` | the Corridor alone, walls where they are seen, its props solid, no prompt at its doors |
| W5 | both choices: a pin after the way back; a table broken in the room (TABLES, `_KINDS=1`) and one at the ring after it | counted; broken, nothing left lying on the wrong side |
| P0 | Plaza B's own match with the new set, before any trip | as before: walls, camera, shadows, bike and cars; nothing depends on where the road stands |
| P0b | the same match: at the bike and at a car, on and off again, with the pause menu too; then a weapon lying beside one of them, the stick at rest, A pressed: once with the weapon nearer, once with the vehicle nearer | `RIDE THE BIKE` / `DRIVE THE CAR` there, gone after it. With the weapon: **m25** picks up the weapon if it is in reach, though the vehicle's text shows (known); **from m26** (hctp-core's 40fe4321 and a line of sym-code's) the nearer one wins, as in SYM: weapon nearer - no text, he picks it up; vehicle nearer - the text, he gets on, the weapon stays. HCTP's rooms are as before |
| P1 | SYM PLAZA (CARS), one on one: there, up and down the whole road (z -588 to 72) on foot and in each vehicle, back at the kerb | nobody is taken for a man at the ring near z 0 (no ropes, no apron, no count); sound of the room everywhere; weapons stay |
| P1b | P1's log and picture at the first, second and third arrival; before leaving, one of the four carried off and dropped elsewhere, and a weapon brought from the ring left lying there | `weapons: room 138 has its 4`, each of the four once, the ring's not beside them again; nobody is stopped short of the walls; who falls is up again by the room's box |
| P2 | the same with RESTART while driving, REMATCH, and the match's end in a car | everybody at the ring, pads work, no engine is heard |
| P3 | SYM PLAZA with three and with six men | the reason on the row; the match plays without access, the choice stays for the next one |
| P4 | a car on the kerb's spot, then away again | no way back while it stands in the way; then Y works |
| P5 | the old set of room 138 | the choice isn't on the row; at OFF `The SYM rooms mod installed here has no SYM PLAZA (CARS).` |
| H1 | SYM, SYM WINTER (and SYM PLAZA with its new set): a ring chair in the hand, Y at the gate; back, and picked up again | `fighter 0's weapon N (type ..) is put down here`; empty hands in the room, no pose of an armed man; the chair lies at the gate on the stage, falls to its floor, can be picked up and used |
| H2 | a bat of the room's in the hand, back to the ring; then in again | empty hands at the ring, no bat there; at the next arrival it lies at its first place, once |
| H3 | ten trips, H1 and H2 in turn; the weapons of ring and room counted from the log at the first and the tenth (`WeaponsInUse`, the arrivals' `laid out again / made / left out`) | the ring's count the same; `made` 0 from the second arrival on (but for broken ones); objects, actions and collision places don't climb |
| H4 | the computer's man with a weapon as the player leaves; both armed; an ally armed | all with empty hands on the other side, the weapons where they stood |
| H5 | HCTP's way: H1 and H2 | as before: the weapon goes along both ways |
| C1 | the row: all five in turn with LB and RB, the choice kept over a new start of the game; a recording replayed with each new choice | saved; `backstage_access` in match.json; the replay takes it with `SVR2011_TEST_BACKSTAGE_CHOICE` |

Syntax checked, **not built or played**.

## The user played m25 (28 Dec 2026): six faults and a crash

Everything here is found by reading and by the two logs, written and syntax checked, **not built or played**.

**The crash after a match (18).** Special referee tag team (03), SYM WINTER, arena 3. Nothing drew an object that was gone. The victory scene (6702) brings a package of objects of its own and
asks for it first (slot 0), then for the arena's (slot 1). The room's package was freed only at the second, and one package's end takes the element list of all of them
(`sub_824B7630` -> `sub_824B0E68`). Arena 3 has no package, so nothing made a new list; the scene's came back from the disc and was read into none (`sub_824B8398`). Now the room's goes before
the first slot that is filled, whichever it is.

| row | what | expected |
|---|---|---|
| U18 | 03 with a special referee, SYM WINTER, arena 3, access on, the match won at the ring (no trip needed), a winner whose scene has its own objects (the log's 6702) | log: `the last match's objects of the room are freed (slot 0 is filled)`, the scene plays, the results come; then a rematch with a trip |
| U18a | played 28 Dec, one on one, scene 6702 forced, SYM WINTER, arena 3 | m25 crashed as the user's did (slot 1); exe_m28 didn't (slot 0 is filled). The scene was over after 2.3 s and the log has no second match with the room's objects: the whole scene and the trip in a rematch are open |

**Nothing reacts in the room, no way on, weapons fall through the floor (5, 2, 4).** One cause. The room's own code - its objects, doors, prompts, weapons, the fall of a weapon that has a body of
2011's physics - ran only with `SVR2011_TEST_BACKSTAGE_ROOM=1`. Every hidden run had it, the build the user played didn't: their log has no `the rooms are loaded with a ring match`, ours all have.
Without it a room is a picture with walls. It is on now in every match with access; `=0` turns it off, to compare. So every row here that names the variable needs it no longer.
A weapon that falls: `LooseByStage` and `FallWithoutBody` (hctp/weaponuse.cpp), which work only while the room is awake; they haven't been seen in a run yet.

| row | what | expected |
|---|---|---|
| U5 | **without** `SVR2011_TEST_BACKSTAGE_ROOM`, the choice made on the match card, HCTP and SYM: in, one prompt used, through a door to the next room (HCTP: 204 to the Parking Lot, 31; SYM: from the Corridor to the VIP Room, 132), back, to the ring | `the rooms are loaded with a ring match`, `room 30 awake`, the prompts are there, the doors lead on, no way back but in the first room |
| U5a | played 28 Dec on exe_m28, HCTP, in by the test switch, a quiet opponent | passed: the prompts, 30 - 31 - 34 - 31 - 30 by doors with the opponent along, Y at the gate, back on the stage; 90 MB the least memory free. SYM is open |
| U4 | HCTP: a ring chair and a ring's folding table taken along (the table stays behind), let go with B, thrown, struck out of the hand; in 30 and in 31 | it lies on the room's floor and can be picked up; update log: `weapon: loose .. leaves 2011's physics` |

**The ring in the void (3).** The arena's models, screens, objects and crowd went off, but not what is drawn by code of its own: the ropes (`sub_8219A508`), the turnbuckles and corner pads
(`sub_82199550`), a draw that belongs to the ropes (`sub_82199DD8`), and the weapons at the ring, among them the steps and the announcers' tables. None of them is drawn now while everybody is away. Only the
draws are left out; nothing at the ring is changed.

| row | what | expected |
|---|---|---|
| U3 | HCTP room 30 and SYM room 120 with the camera towards the ring (SYM: the man at the wall on the ring's side); one picture each, one after the way back | black behind the room, no ropes, pads, steps or tables; all there again at the ring |

**The special referee comes along (6).** The user's wish. Until now only a player's did; the computer's waited at the ring. Now he goes there and back with the others and through the
rooms' doors too. The rooms' code for computer men leaves him out: he fetches no weapon, climbs and rides nothing, hits nobody, and doesn't count as a third fighter. What he does in there is 2011's own referee AI. **To watch:** that AI
is made for a ring; whether he keeps to the men or walks at the wall towards the ring can only be seen in a run (U6 on m26). For that case, written after m26: when he has been more than 6 m from the nearest of the men for a second and a half, he is walked
after them for the rest of their time in that room (`RefereeFollows`, hctp/follow.cpp): up to 3 m, there he stands, on again at 4.5 m, a step back at 1.4 m; no climbs and no rides. While the judge counts his own AI has him. The ordinary referee stays at the ring, as before.

| row | what | expected |
|---|---|---|
| U6b | U6 again on the first build with `RefereeFollows` | nothing in the log if his own AI keeps to the men; else once a room `the referee: his AI leaves him behind`, and he is near them after it, never in their way, not stuck at a wall for long |
| U6 | 53, the computer's referee, HCTP: in, half a minute, through a door, back; then a pin in the ring. And 03 with player 1 as the referee | `3 men to room 30`; he stands near the two, hits nobody, takes no weapon; at the ring he counts the pin |

**Cena's arm after the way back (1).** Most likely this: the backstage walk takes over the pose a man had, as places in the world. Put somewhere else he has them still at the old place, and for about 10 updates arms and
legs point there. At the rooms' doors that was cured (`sub_823A70F8`, hctp/fighter.cpp), but only while the room is awake; at the way back it sleeps already. It is asked by the man now. Live most of those updates
lie in the black, the highlight reel shows them all, and the user's log has the reel open two seconds after the way back. The picture alone doesn't prove it: the superstar was a 2K24 one, so the other
candidate is their model.

| row | what | expected |
|---|---|---|
| U1 | SYM, one on one, there and back, then the highlight reel over the way back, frame by frame; once with K24 Cena, once with 2011's | no arm or leg points away in the updates after the placing; update log: `walk pose: fighter 0 arrives, the pose taken over .. let go` |

## Work list for 2.3.0 (29 Dec 2026): written after m33, not built or played

- **A scene in the middle of a match took the room's objects**, and the way stayed shut for the rest of it. They are now asked for again a second after the scene, with the room's own code. Online the way stays shut.
- **The places to come back to are looked at for walls.** The stage's floor goes on behind its back wall (z 292), so floor alone was not enough: with an arena mod's own arrival the fifth
  man could stand out of the arena. A wall before one of the first four refuses the arena; the fifth and sixth go to the middle then.

| Row | What to play | Right |
|---|---|---|
| S1 | a match with a scene in its middle (`SVR2011_TEST_UNIVERSE_SCENES=1`, a one on one in Universe), access on; after the scene a trip there and back | `a scene of the match took the room's objects - asked for again`, `the room's objects are there`, then the prompt; no prompt before. If the first line never comes, the scene took nothing: right too, if the trip works. `read again in the middle of the match in N ms; the longest time between two updates N ms; memory free N MB before, N MB at the least`: no long stand still as they are read |
| S2 | the Mod Maker chat's WAY SIDE arena (`--mods` its folder, `SVR2011_TEST_ARENA_MOD=way_side`, arena 1), two men; then six | taken: `gate at (-60 -18 280)`; the prompt there and none at (0, 287); back at (-30, 280), nobody behind the back wall |
| S3 | `SVR2011_TEST_BACKSTAGE_KINDS=1`, a trip in each kind still greyed: BC8 to BC16 | what those rows say; each kind that passes is opened in `KindOf` |

## Online

**Offered to everybody** (`kProven`, `online_access.cpp`) in ONE ON ONE - NORMAL (rule 00, two players), nowhere else: only there is the choice in the PORT RULES list (`RowOptions`, `online_rules.cpp`), and
`Arm` (`backstage_choice.cpp`) looks at rule and number of men again as the match loads: with others the way stays shut in every game, with a line in the log. Three and more players have never been tried.

**For the player.** On CREATE SESSION, ONE ON ONE - NORMAL, the host picks `BACKSTAGE ACCESS: HCTP / SYM / SYM WINTER / SYM PLAZA (CARS)` in PORT RULES (only what is installed
and whole). The lobby says for both whether everybody has the same file of these rooms (`online_rooms.h`, as for a room's own match; nothing is ever sent). If not,
the line says who lacks what, and the match is played without the way backstage. A player's own setting on the match card never counts online.

**How the two games stay alike.**
- What is sent: PORT RULES mode 11 with the choice's number (1 to 4), and the number of the room mod's row in 0x1000F00A.
- The room mod's files are compared in the lobby. What only shows as the match loads is compared once the room is there: the arena's file and its places (somebody may have
  another arena mod), all rooms or one (each PC's free memory), the table, the rooms' own code. If any of it differs, the way stays shut in both, and the CHAT says so.
- **The way opens at an agreed step.** The room's objects are ready at another moment in each game. A game that has heard the same from the other puts a mark into the pad word it
  sends: the right stick's byte is 0 or 8 and up, never 1 to 7 (`sub_8221B378` [C asm]); 5 is the mark, taken out before the game sees the word. Both games take the same words at the same
  step, so the step with the last mark in it is the same. Marks count from the match clock's first step on: what is left of the match before doesn't (`online_access_core.h`; `tools/dev/test_online_access.cpp`: lost and late messages, unlike answers, rematches).
- **It shuts at an agreed step too.** Should the room's objects go in one game (a scene in the middle of a match fills another package slot: `sub_824B03F0`), that game sends the mark 6; at the step
  it comes in, the way is shut in every game for the rest of the match, and a trip that has only begun to go black is called off.
- Y at a gate is read from those words, once a step. Frames that wait for the other PC count for nothing: the gate isn't asked in them, and the pads' stop at an
  arrival no longer looks at how long the clock has stood (it did, in drawn frames: that alone would have parted the two games).
- The step check has the trip in it, at the ring too, every 60 updates; in the room all of the rooms' own sums.

**By reading, not proved:** who has a word in the lockstep is the player in the same place among the people (as `net_stats.cpp` reads it). More than two people: not offered yet.

**What came with m27 (hctp-doors, hctp-effects), read for this:** the weapon left at SYM's gate, the special referee, the walk's pose and the wall climbs go by match steps and by what both
games have; the ring that isn't drawn, the steam and the replays' objects are only drawn. `SetUpLate` (a room's own match online too) comes at another moment on each PC, when its objects are built: it put the
cart back and could start a fallen object's motion again, which the match reads. It only sets the picture right now; the match's part stays in the 30 counted updates.

**OA1 on m33 (29 Dec): FAIL, no drift.** Both games agreed on the access, but the rooms went into the arena's file only after the match: `sub_823EEB98`, where a match gets its access, comes at an online match's
end, not at its load. A session's match now gets it in `sub_823282C8` (the weapons' models asked for - menu_hooks.cpp `MatchLoads`), once a match; the way out does nothing. Written, not played: OA1 again.

**OA1 on m35 (29 Dec): FAIL, no drift.** The access was armed as the match loaded, at `sub_823282C8`, and still nobody could go backstage: a lobby has arena 0 in memory (`sub_8288BF80`), the match asks for its stage in
`sub_821DF558`, and arena 0 out of the same file is kept. The rooms' file went in after that ask and was never read. Now a session's match gets it before the ask (`SessionMatchLoads`), and the next lobby takes the last
match's rooms out of the file again. The same place gives a custom arena on another arena's tile its number (ML2). Written, syntax checked, not built, not played: OA1 again.

Every row on two games on one PC, private server, `SVR2011_TEST_ACCESS_ONLINE=1` on both. `SVR2011_TEST_ACCESS_PICK=<1 to 4>` picks the access on CREATE SESSION.

| Row | What to play | Right |
|---|---|---|
| OA1 | HCTP on both, arena 0: Y at the gate by the host, a minute in the room, back by the joiner | both logs: `online access: every game is ready`, the trip's lines at the same match frames; `match state the same`, never a difference, to the match's end |
| OA2 | OA1 with SYM, a door to another room, then back | as OA1 |
| OA3 | OA1 with delay and loss (`svrtest lan`) | as OA1; the way may open later |
| OA4 | the joiner without the room mod; then with one file changed | the lobby's line in both; no prompt at the gate in either; the match in step |
| OA5 | `SVR2011_TEST_ACCESS_SKEW=1` on the joiner | the CHAT's line, no prompt in either, in step |
| OA6 | `SVR2011_TEST_BACKSTAGE_ROOMS=one` on the joiner only | as OA5 |
| OA7 | a rematch, then a new session without access | the rematch has it, opened anew; the next match has none |
| OA8 | an online match without access, then an offline one with it from the match card | the first as ever; the second as before this change |
| OA10 | two games **without** `SVR2011_TEST_ACCESS_ONLINE`: an ordinary one on one | no BACKSTAGE ACCESS in PORT RULES, no `online access:` line in either log, in step |
| OA9 | a win in the room (falls count anywhere isn't offered online yet: `SVR2011_TEST_LOSE`) | both back at the ring for the scene, in step |

## From a room's own match to the arena: HCTP's gate 201 (29 Dec 2026: this side written, syntax check only, not built or played)

In HCTP the ramp out of room 30 leads to the arena (`re_doors.md` section 3). Here the arena is loaded at that gate as the next match, the way Slobber Knocker ANYWHERE goes from room to room.
It is loaded with HCTP's rooms in its file, so the way back to room 30, and every trip after it, is this access; there is no second load.

- `BackstageArenaGate(base, arena)`: asks for the arena's file in the background; the gate opens at 1. Shut online, in a story, and for an arena without a place for the gate.
- `BackstageArenaLoads(base)`: to be called after the arena's match is set up and before it loads. The ordinary call (`MatchLoads`) comes too early there: as the room's scene is taken down,
  0.55 s before the set-up (log of 29 Dec, m35).
- Black until the match's clock runs; then everybody is placed at the top of the stage. `BackstageArenaArrived()` is true once, still in the black: health, meter and weapons are put back then.
- Limits: four men at most, as in any trip. From Fountain Square's world the way back leads into the other world, whose gate 206 goes to Outside the Arena (HCTP: to Fountain Square).
- The gate itself, the set-up and what each man takes along are in `hctp/` (core's). Not handled here: more than four men, online.

## SYM with eleven rooms: Times Square and The World from the ring (on for the PC since 30 Dec 2026)

The SYM choice takes the set with all eleven rooms if it is installed, else the nine of `symworld`, else the Corridor alone. On for the PC, off for the phones and the Switch until it has been walked there: `kElevenRooms` in `backstage_choice.cpp`;
`SVR2011_TEST_BACKSTAGE_ELEVEN=1` turns it on for a test, `=0` off.

- The set is a folder of its own (`Mods/Backstage/symall`). Its manifest: as `symworld`'s (`area=0` too: a set without it is left out), with an `id=`, a `row=` and a `gimmick=` name no
  other set has, and the line **`access_only=1`**: then no menu shows it and no other search for room 120 takes it (`arena_mods.cpp`, `LoadBackstage`). The code knows it by the rooms 120, 124 and 125 in its `hctp.txt`.
- Nine instead of eleven: under 110 MB of memory free at the load (a match used up to 72), a made file over 20 MiB, online, the practice ring. Log: `all eleven rooms`, or `nine rooms, not eleven`, or the reason the file can't be.
- The made file is `<arena>_sym11.pac`.
- On in the release only with at least 40 MB free at the lowest point and nothing missing in the pictures (Main, 29 Dec).

| Row | What | Passed when |
|---|---|---|
| EL1 | one on one, arena 1: Corridor, Plaza, Station, the train, Times Square, The World, every door once, all the way back, the ring | every room whole in its picture; `all eleven rooms`; `least memory free` |
| EL2 | six men, arena 1 (`SVR2011_TEST_BACKSTAGE_KINDS=1`), the same way there | 40 MB or more at the lowest point, no crash |
| EL3 | EL1 on the Fold | as EL1 |
| EL4 | the switch off, the set installed | `all rooms` and nine rooms as before; no new row in any menu |

**The made file's size (29 Dec, worked out from the files, no game).** The set's `arena.pac` is 18.77 MB (184 models, 177 objects). Joined with each of the game's ring arenas
(bg00 to bg24, 26, 29, 67) the file is 12.6 to 20.41 MB of the 20.97 allowed: arena 3 is the tightest, 0.56 MB below; arena 1 makes 20.36. No texture had to be renamed, none is
missing, the model table holds 362 lines at most (399 allowed), and the models have at least 209 free numbers. The three arenas that ship as mods and the practice arena are no
larger than those. A modded arena of more than about 10 MB gets the nine rooms. The same sum for the nine rooms and arena 1 gives what the game's log says (156 models, 631 textures, 17.8 MB).
