# SYM rooms: test list

One row for each thing a played test must show. Ids: [sym_audit.md](sym_audit.md). Nothing is ticked: **no row has been played.**

* Until HCTP's build 43 is merged the button for doors, pick-ups and getting on is **Y**, not A. R1 gets off a vehicle.
* **Exe:** `core` = testable on the present HCTP exe, without SYM's code. `sym` = needs `src/sym/`, the room hook and `sym-build-list.patch`.
  `core+` = also needs the edits of [core_edits.md](core_edits.md); SYM's own build has them.
* Every line of SYM's code starts with `sym: `. `N` = a number. `-` = no line of ours: look, or read the core's own log.
* A row passes when the line is there **and** the picture is right.

## First of all, in any room

| id | do | exe | log line |
|---|---|---|---|
| - | enter the room | sym | `room N: N objects of SYM's table (N drawn), N motions, N drops, N train pieces` |
| ALL-02 | start a match there: places and turns | core | - |
| ALL-03, 04 | strike, run into and be whipped into an object | sym | `fighter N (Strike / Run / WhipRun) hits gN_N (type N, blow N): act N` |
| ALL-03 | a COM man runs by himself into one | sym | no line may come |
| ALL-05 | hit a lasting object twice in under a second | sym | one line only |
| ALL-07 | fall onto an object | sym | the same line with `act 660` |
| ALL-11 | climb by running at a climbable side | core | `climb: fighter N attr ..` |
| ALL-12 | whip a man into a plain wall | sym | `fighter N whipped into a plain wall: act 664` |
| ALL-13 | run into a plain wall | core | - |
| ALL-16 | throw a man into the bins, back to them | sym | `fighter N throws fighter N at gN_N: act 1658` |
| ALL-21, 22, 23 | go through each door, both ways | core | `door N (room N) -> door N (room N)` |
| ALL-29 | walk against a post | sym | - |
| ALL-32 | sounds of steps, bed and room | core | - |
| - | leave a room with broken things and come back | sym | still broken; no second hit line |

## Open: answers wanted from the first tests

| id | question | how to see it | exe |
|---|---|---|---|
| ALL-15 | **Does a snowball hurt twice?** 2011's own thrown weapon may take health besides our 4 | throw one: the core's `damage: fighter N takes 4 / 0 / 0 / 0 .. a snowball`, and compare his health before and after. More than one loss: ours goes out | sym |
| 29-01, 26-03 | **A man thrown by fire hurts others he touches** in SYM (12 / 9 / 3 / 1 on the part struck, from frame 1). Not written | stand another man in his way: today nothing may happen | - |
| camera | Does the camera go round the Corridor with the men, never inside the block? **Yes: `symring_s2`, exe_s2, a full lap.** Still to do: back through gate 138 | walk a lap, back through gate 138. Update log: `camera (frame N): ... heading H deg` runs through all the way round | sym |
| gates | Leaving by a gate: does the picture stand still, with only the leaver in it and no black wall? **Yes: `symworld_s3`, exe_s3, gates 138, 133, 138.** The waiting man stays put behind the view, `arrival: held after 5 updates` each time | the other 31 gates | sym |
| gates | **Written 24 Dec, not built (potential fix): a weapon near the gate is gone on the second visit.** 178 at (149, -398) lies 3 from an arrival spot of gate 133. HCTP's `ParkWeapons` leaves one within 14 of a man alone, so it stayed lying in the next room and was parked with that one's (likely cause, read from the code). Now SYM's rule in a room with `game`: no weapon goes through a gate, every entry finds the room's own at their first places | go in, out and in again at 133; carry a weapon out through a gate; throw one across the room and come back; **set the table up in 133, leave, come back: it lies folded at its first place, and the same after breaking it** (`.. 1 made anew`). Log: `hctp: weapon N (model M) of fighter F stays behind`, `hctp: room 133: 3 weapons back at their places, 0 made anew, 0 left out (N of 72 weapon objects in use)`; **ten times in and out of one room with tables, breaking one each time: note N each time (and heap 38 if logged)**. By the aid `SVR2011_TEST_SYM_BREAK=180` (a build after exe_s4): it breaks the room's tables 180 updates after each arrival, line `sym: test: room 133: 1 of weapon 5 broken - before: N of 72 weapon objects in use, action list .., collision list ..; after: ..; heap 38: ..`. From the build after exe_s4 each line gives the two lists too: `(N of 72 weapon objects in use, action list N of 48, collision list N of 64)`. Nothing is remade over 40 objects, from 40 in the action list or from 56 in the collision list: `weapon 5 not made again, too many already - ..`, that weapon is then gone for the match; a picture on each visit | sym, next build |
| gates | **Open fault: both men drawn with legs bent, feet off the floor, just after arriving in the Corridor** (`symworld_s3`, the 20 s picture; the logged place and hips are normal). Likely cause (sym-anims, 24 Dec; `docs/sym_modding/60_anims.md` 0b): his body placed at foot height, then 1700 -> 20500; up to 12 updates; HCTP's doors do it too, under black. Potential fix: `PutAt` in `hctp/world.cpp`. In the update log after an arrival also `nostage=0` (test A16) | pictures every 0.25 s for 3 s after an arrival, once here and once at an HCTP gate, with the update log's act and tick | any build |
| after a SYM room | **Not a fault of SYM's: the hang in act 12225 in the match after (`symafter_s3`).** The test kit put rule 4D (Extreme Rules) into arena 78 (`test match: arena 78 (the match screen had 1)`). 2011 calls any match in arena 78 a backstage match (`sub_828B4BD8`) and throws with its own 12225 (`sub_822E35E8`), but picks the act bank by the rule (`sub_824B0090`); 4D is no room's rule, so it asks for 78FR instead of a room's bank, and no loaded bank has 12225 | test the match after with a menu's own pair: a BACKSTAGE room, or EXTREME RULES in a ring arena | any build |
| after a SYM room | Read in the code, not seen: the stick's yaw is given back only when the room's row is dropped (every menu match drops it, `BG78 -> original`). A match that starts without that choice could keep SYM's yaw until the game writes its own | fix: `StickYaw` also when `HctpArenaLive` is false (camera.cpp, one line); with it clear `g_falling`, `g_climbing` (boiler.cpp) and `g_was` (cars.cpp) in `Forget`, which only a SYM room reads | sym, next build |
| 132 furniture | **FAIL (`sym132_s3`): men walk through 163, 164, 165.** In SYM they are weapons of class 99 (not picked up), solid by the weapons' own push: a ball or more for each weapon number in `M.PAC` WPON/PROP (x, y, z, r, the model's axes): 1630 (0,0,3,3); 1640 (-2.5,0,0,2.5) (2.5,0,0,2.5); 1650 (-8.5,0,4.5,4.5) (0,0,4.5,4.5) (8.5,0,4.5,4.5). `CWeaponReflect` sets them, `Han__8CReflect` (0x2cc2c0) pushes: every ball against every ball of the man, level, a tenth of the overlap an update (half when `HicInTheGap`). His foot ball: 3 up, r 3; walking 4 up, r 4 | converter: a line `solid <prop> x y z r ...`, offsets from the prop's place in the room's axes. Code: push the men by it. Read in SYM's code, not seen: the furniture is pushed too (no flag found that holds it), so it would slide | sym, next build |
| camera | Two men far apart in the Corridor: are both in the picture, and is nothing cut off at a distance (2011's far plane is not known)? | stand 180 to 350 apart. Update log: `distance D from spacing S`, D = (S + 12) x 2.5, up to 900. No holes or black behind the men | sym, after exe_s2 |
| camera | Is up on the stick up the picture on **every** side? **Yes in the Corridor (`symring_s2`).** Still to do: the Locker Room | hold up at four places of the lap: he always walks away from the camera. Then the Locker Room: as before | sym |
| camera | Is the point's height wanted in the pitch? SYM's looks down by the distance and that height; ours is HCTP's 11.25 degrees | rooms 125, 126, 132, where the point is not on the floor | sym |
| 22-05 | Do the prints fall where the feet do? One every 8.5 walked is our guess | walk, run | sym |
| - | HCTP's own rooms are as before | one HCTP room: a climb, a fall over 25, a door, the log without a `sym:` line | sym |

## 33 Locker Room

| id | do | exe | log line |
|---|---|---|---|
| 33-01 | run or whip a man straight into lockers 280, 281 | sym | `fighter N runs into gN_N: act 1661`, `comes out of gN_N after 180 updates: act 1663` |
| 33-01 | run into them after a punch, and again after a grapple try | sym | health falls a little; not at all after the grapple |
| 33-01 | hit the lockers while a man is inside | sym | `fighter N hits gN_N with a man in it` |
| 33-02 | hit the TV 282 | sym | `hits g282_N (type 45, blow 1): act 340` |
| 33-03, 04, 05 | hit lockers 385, 389, 390 | sym | `act 341`, `act 380`, `act 319`; things fall out |
| 33-05 | wait after 390 | sym | `g386_N leaves weapon 4` |
| 33-06, 07 | bench; weapons 5 13 150 | core | - |

## 20 Corridor

| id | do | exe | log line |
|---|---|---|---|
| 20-01, 02 | whip a man into stalls 253, 395; then run into them yourself. **24 Dec: the same for every record of types 4, 8, 9, 42-46, 49** (VIP Room 243, Corridor 299 and 295 are what the user met) | sym, next build | whipped: `hits g253_N (type 49 ..): act 340`; own run: no `fighter N (run) hits` line and no `runs into` line anywhere |
| more men | SYM BACKSTAGE in TWO ON TWO first, then TRIPLE THREAT, FATAL-4-WAY, 6-MAN: start, 60 s, one gate and back | build after exe_s4 | `backstage row 'SYM Backstage' at TWO ON TWO BACKSTAGE row N`; `two on two - each wrestler's team:start place A:(x, z) B:(x, z) ..` (partners about 11 apart, the teams about 30 apart); `N start places` with N = 4, 3, 4, 6; `arrival: held`, every man on his spot; the weapons line's action and collision counts |
| pause in a passage | `SVR2011_TEST_SYM_PAUSE=20,150,203`, three gates with act 12900 or 12901 (START early, in the fade, in the black) | build after exe_s4 | each: `test: START pressed in the passage`, `paused: the passage waits (.. update N ..)`, no `door scene over` before `pause over after M updates: the passage goes on (.. update N ..)` with the same N, then `arrival: held` (never `not held`). Pictures 0.5 s and 2 s into the pause: the menu is there, no black over it |
| VIP Room | walk and run into each of the 4 pieces of furniture (163, 164, 165 twice), walk round them, fight beside them | sym, converted anew with `solid`, next build | `room 132: .. 4 solid things (0 without a prop)`; with the log on `sym: 164_2 pushes fighter 0 by ..`; nobody inside one in the pictures |
| 20-03 | take the thing 219 | sym | `fighter N takes weapon 66 from g219_N` |
| 20-04, 07 | climb the counter; weapons | core | - |
| 20-05 | step off the counter | sym | `fighter N over the edge at (..): act 660` |

## 32 VIP Room

| id | do | exe | log line |
|---|---|---|---|
| 32-01, 02, 03 | furniture, weapons, fog | core | - |

## 28 Outside Corridor

| id | do | exe | log line |
|---|---|---|---|
| 28-01, 02 | hit 243, door 244 | sym | `act 340`, `act 319`; the way is free after the door |
| 28-03 | hit shelf 245 | sym | `g252_N leaves weapon 148` |
| 28-04 | break windows 247-249 | sym | `act 340`; the whole pane is gone at once, splinters fly and fade, **nothing** stands there after (no broken pane) |
| 28-05 | hit cart 295 | sym | `act 340`, then `g298_N leaves weapon 13` |
| 28-06 | hit cart 296 | sym | `act 380`; boxes 294 fall |
| 28-07 | hit cart 299 again and again | sym | `act 319`; one of 398, 399, 400 falls each time |

## 22 / 34 Plaza, 24 / 36 Times Square

| id | do | exe | log line |
|---|---|---|---|
| 22-01, 24-01 | watch the lanes; stand beside a car | sym | (log on) `gN_N sets off: car N, N an update`; the car pushes, no damage |
| 22-02 | stand in front of a car; then leave a weapon there | sym | `gN_N brakes at N of N`, `gN_N drives on` |
| 22-04, 24-02 | steam | core | - |
| 22-05 | walk in the snow | sym | a flat print at each step, left and right by turns; ten in the room, then the oldest moves |
| 22-06, 24-03 | take a snowball, throw it from the front and from behind | sym | `takes weapon 95 ..`, `a snowball hits fighter N from the front: act 330`, `.. behind: act 380`; needs the weapon `sym_snowball` in the set |

## 27 Stock Room

| id | do | exe | log line |
|---|---|---|---|
| 27-01 | hit alarm box 257 | sym | `hits g257_N ..: act 3381`, `the alarm goes`, `the fire shutter closes` |
| 27-02 | let it shut; again with a man under it | sym | `the fire shutter is shut`, `opens`, `is open again`; `waits: a man is under it` |
| 27-03, 04 | alarm and sprinklers stop at the end | sym | no sound after `is open again`; the red light is not done |
| 27-05 | hit electric box 392 | sym | `act 341`; 35 updates later alarm and shutter |
| 27-06 | break box 229 | sym | `act 340`, `g236_N leaves weapon 13` |
| 27-07 | steam 213, 214 stops meanwhile | sym | - |

## 29 Boiler Room

| id | do | exe | log line |
|---|---|---|---|
| 29-01 | hit a boiler door; then stand before it | sym | `act 678`, then `fighter N before the open gN_N: act 678` |
| 29-01 | his health after the fire | sym | falls when he lands: 12 / 9 / 3 / 1 before the scale |
| 29-02 | stand in a jet for 4 seconds | sym | `fighter N in jet gN_N: act 340 / 341 / 342`; free for 2 of 4 seconds |
| 29-03 | break box 229 | sym | `g236_N leaves weapon 13` |
| 29-04 | climb a rail | core | `climb: ..` |
| 29-04 | whip a man at a rail | core+ | act 679, he ends on the lower floor |
| 29-05 | ladder up; down: at its head, stick toward it | sym | `climbs the ladder`, `climbs down the ladder`; only one man at a time |
| 29-06 | step over the pit's edge | sym | `over the edge at (..): act 660`; he lands below, not on the edge |
| 29-06 | the hard landing's damage, after a punch and after a grapple try | core+ | small, then none |

## 26 Parking

| id | do | exe | log line |
|---|---|---|---|
| 26-01 | throw a man onto each parked car, twice | sym | `fighter N hurt on gN_N (..): a dent`, `stands there broken`, then `it shakes` |
| 26-02, 06 | climb the cars; weapons | core | - |
| 26-03 | hit cars 264-266 five times | sym | blows 1-3 `act 340`, blow 4 and later `act 678`; the broken model burns |
| 26-04 | run into bins 267, 272, 273; throw a man in | sym | `runs into gN_N: act 1657`, `act 1658`, `comes out of ..: act 1659` |
| 26-05 | hit 288, 289 | sym | `act 340`; they fall and fade |

## 25 The World

| id | do | exe | log line |
|---|---|---|---|
| 25-01 | run at the barriers | sym | `act 341` |
| 25-02, 03, 04 | hit 275, 292, 293 | sym | `act 340`, `act 330`, `act 341` with falling glass |
| 25-05, 07 | climb the stage front; weapons | core | - |

## 23 Station

| id | do | exe | log line |
|---|---|---|---|
| 23-01, 02 | wait by the platform | sym | `the train comes`, `stands, its doors open`, `doors are open`, about 10 s, `shuts its doors`, `leaves`, `comes again` |
| 23-01 | stand in a doorway as they shut | sym | `a man in the doorway: the doors open again` |
| 23-03 | be aboard when it leaves | sym | `fighter N is aboard: on to Times Square`; room 124 (136 in winter) |
| 23-03 | only a COM man aboard | sym | no change of room; he comes back with the train |
| - | walk in: he stands on its floor, walls stop him | sym | - |
| 23-04 | come back from Times Square | core | lands at the gate; SYM's ride in is not done |
| 23-05 | stand on the track as it comes | sym | `the train brakes: its way is taken`, `the train rolls on` |
| 23-06 | strike a pane, twice | sym | `breaks the train's window train_wN: act 341`, once per run |
| 23-07 | hit the ticket barrier 268 | sym | `act 319`; the way is free, glass falls |
| 23-08 | climb out of the track | core | `climb: ..` |

## 38 Plaza B

| id | do | exe | log line |
|---|---|---|---|
| 38-01 | get on the bike from both sides, drive, turn, reverse, brake, get off (R1) | sym | `vehicle 44: fighter N gets on`, `drives`, `free at (..), he got off` |
| 38-01 | almost standing: stick aside and B, a man beside it | sym | `vehicle 44: spins left`, `the spin hits fighter N` |
| 38-02 | the same with cars 101 and 103 | sym | `vehicle 101: ..`; turns only when fast enough |
| 38-02 | drive at a wall, a man, another vehicle | sym | - |
| 38-02 | knock a rider off | sym | `free at (..), he was knocked off it` |

## Not in the code, so not to be tested yet

ALL-17 extinguisher spray, ALL-19 mist, ALL-20 sweat, ALL-24 and 25 COM men finding their way, 22-03 newspapers, 27-03 the red light,
23-04 arriving by train.
