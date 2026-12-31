# 60. SYM animations: stairs and climbs

The user's points 2 (legs on stairs) and 9 (climbing up ends in a fall), 24 Dec. How a room act starts and ends is in
`../hctp_modding/70_animations.md`; here is only what differs. What is shown in a game and what is not: 2c.

## 0. The right leg, in every motion of SYM's (24 Dec, after the user's pictures) - the main fault

**What the user saw** (play4, exe_s4, mods_4): Outside Corridor, a man in the air with a bent knee; on his back with a leg stuck up. Both are one
motion: act 13916 (SYM's 319, thrown back off cart 299). The log's pauses fall about 76, 136 and 165 updates into its 194.

**Cause** [C: the banks and the converter]. SYM's pose record keeps every turn in 16 bits: a full pose is **99 bytes**. HCTP's has 8 bits in
neck, hands, feet and toes (87 bytes), and `hctp/mot/hctp2ymks.py` reads only that. A record it can't read is copied **as it is**, with a line in
its report ("track of unknown layout copied raw") that `sym_motion.add` threw away. 2011 reads three turns for a foot, SYM wrote two: from the
left foot on every number comes from the wrong place - left foot, left toe and the **whole right leg**. Body, head, arms and left thigh and shin
were right, so it looked like a pose, not like rubbish.

**Where.** All men's acts of the SYM mods: the 60 of `sym_acts.py` (thrown back, climbs, falls, wall, locker, fire, motorbike, cars) and the 19
exit walks 12900-12919, so 12907, the walk down the stairs of the user's first point 2, too. Objects are right (their format is the same in both).
HCTP's own mods have no such record.

**Rule.** While SYM's tracks are converted the reader uses the wide sizes, and a track it can't read stops the build (`sym_motion.add`,
sym-rooms' file). Checked without a game: all 79 motions have SYM's own pose on every frame, difference 0; object tracks come out byte for
byte as before. Before and after: `E:\SvR2011 Work\sym\shots\act13916_before_after.png` (side view, right leg blue). **All SYM mods must be built anew.**

SYM's own motion throws him over backwards: legs up for a moment at about update 130-160 is right.

## 0b. Both men with folded legs after an arrival (`symworld_s3`, the 20 s picture)

**Cause** [C: 232 of HCTP's update logs]. A man placed with his root and body at his feet's height, not at his hips' (9.2 up), and then taken from
the stand (1700) to the walk (20500): the game eases feet and hands from there and draws them 9 too high for up to 12 updates; hips and head are right.

| his body at that change | legs up | legs right |
|---|---|---|
| at the floor | 70 | 1 |
| at hip height | 3 | 2038 |

HCTP's doors do it as well; the core stays black for 15 updates more (`kArriveSettle`) and hides it. That the picture shows it is likely, not
proven: that run's update log is gone.

**Rule.** After the last placing of an arrival his root and body go to hip height (`PutAt`, `hctp/world.cpp`, sym-code's file). `EndsOnTop`
(section 2) had the same fault and has the rule now.

**Picture 5** (Corridor, stair head) shows two men in 2011's own walk or stand. No fault could be read from it for sure: SYM's rooms draw no shadow under
a man, so a lifted heel looks like floating. The log's
two pauses there are 05:55:35, in the gate, and 05:55:47, 51 updates after play went on from an arrival that was "not held after 60 updates" (the
room changed while the game was paused). So 137c2d88 (the passage waits for the pause) is its likely fix; the picture carries no time.

## 1. The floor under the stairs (point 2)

(Written before section 0 was found. The legs' main fault is section 0; this one is about his body's height. In play4 already.)

**Where.** The Corridor's gate 119 (it stands there twice, 119 and 1119) is left by act 15907, our 12907: a walk down a staircase.
The user's log has it twice, 24 Dec 03:05:17 and 03:09:03. It is the only walk down stairs that the log can show; walking on
the Boiler Room's stairs leaves no line.

**Cause** [C: both programs' code, the motion's data].

* In the motion his hips go from 8 to 9 above the gate's floor to 20 below it. Nothing holds him up: there is no
  staircase in the room's collision, only in the picture.
* SYM's `CMoveStage` sets bit 3 of the man's +0x17D for this. `PlaceStandard` then returns at once: no wall and no floor of any
  kind touches him.
* Our exit act ran with `Coll::Pass` (+496). That leaves the room's mesh out, but 2011 also has a floor of its own at height 0
  under every room (`sub_821E5910`), and `Pass` keeps it. It lifts his body back to 0 while his legs step down.
* HCTP has no gate on a staircase, so it never showed there. HCTP's own leg fault was another one (2011's limb physics); that
  fix works in SYM's rooms too.
* Not proven: no log with his body's height on these stairs exists. The test below shows it.

**Rule.** With `game sym` the exit act runs with `Coll::NoStage` (+556: the whole stage pass left out, the floor at 0 with it).
One word in `hctp/world.cpp`, the start of the exit act (sym-code's file):

    .coll = Cur().game ? Coll::NoStage : Coll::Pass

It also serves the other two exit walks that go down, 15908 and 15915 (19 below).

**The Boiler Room's stairs** (one slope of about 19 degrees, 33 high): no fault found in the code. 2011 plays its landing act 285
only from a falling speed over 0.7 an update; on this slope it stays under about 0.5. To be looked at in a picture (test A3).

## 2. Climbing up ends in a fall (point 9)

**Cause** [L: the user's log, HCTP's per-update logs]. The act itself carries him in at its last frame:

| act | our key | up | in |
|---|---|---|---|
| 256,0 (car, stage) | 12501 | 12.0 | 13.0 |
| 256,1 (counter) | 12541 | 20 | 8.3 |
| 256,2 (rail, low wall, bench) | 12542 | 10 | 4.3 |
| 256,3 | 13900 | 23.4 | 10.7 |
| 263 (ladder) | 12503 | 32.6 | 15.4 |
| 262,0 / 262,2 (whipped) | 12502 / 12544 | 12 / 10 | 7.2 |

While it plays, 2011 pushes his body out of the wall he climbs and moves his place back with it: 6.5 in HCTP's 12501 (t39_grab,
u 5671-5707). SYM pushes with one sphere, 2011 with several. On the ladder he lost about 14 of the 15.4, ended inside the pit's
fall box and fell in the same update (03:11:18, 03:11:53); at the rail he ended 1.4 behind his start (03:10:47).

SYM's own end is close to the edge too on low walls: 4.3 in, from a start about 4 off the wall. HCTP's rooms put him 4 inside
afterwards (`act.cpp` `OntoTop`), but only on objects with a box; SYM's tops are plain room collision.

**Rule** (`hctp/wallclimb.cpp`, only with `game sym`):

1. A climb plays with `Coll::Pass`: nothing pushes him back. SYM does the same for the ladder (+0x17A bit 6).
   Not for 13902, the whipped man who goes over the rail.
2. When it is over, `EndsOnTop` looks along his way for the top he climbed. He is put on it 5.5 past the edge found (about 4 real:
   the probe finds an edge up to 1.5 early), or where the act left him if that is further in. On a top narrower than 11 he is
   put in the middle: the Boiler Room's rails are 6 to 8 deep.
3. Not when he was hit off it, is falling or is in a move.

**The tops behind the climb faces** (from the collision files; SYM's coordinates):

| room | face | top |
|---|---|---|
| 120 Corridor | counter FB, z 143, 20 high | about 10 deep |
| 123 Station | track FD, x -12, 8 high | the platform, wide (9.8 up) |
| 125 The World | stage front FE, z -2, 12 high | the stage, wide |
| 126 Parking | car sides FE | the roofs, 18 to 24 wide |
| 129 Boiler Room | rails F7 / FD, y -42.6 | 6 to 8 deep, then the pit |
| 129 Boiler Room | ladder F4, x 59 | the gallery, wide |
| 133 Locker Room | bench FD, 10.3 high | 18 to 24 wide |

122 Plaza and 127 Stock Room have no climbable face in their collision.

## 2b. Cars: hurt men, men over the bonnet, men in it (24 Dec, after play5)

The user: "injured superstars struggle to get on cars"; picture `user_1224c_2`: a man sunk to the chest in the bonnet. **Potential:** written, passes the
syntax check, not built, not seen in a game.

**SYM's rule** [C]. A car (100, 102, 103; code 0xFE) is climbed with act 256 part 0, whipped 262. `CaseDash` asks for a run, his facing within 45 degrees and a
foot near the ground. The run starts from the button alone. Nothing there reads his health, and there is no other climb for a hurt man. 2011 does not swap in a
climb of its own either: every climb in the log is our 12501.

**Four causes.**

| what | cause | rule now (`game sym` only) |
|---|---|---|
| a hurt player | with no health left 2011 keeps him at a walk: over 0.45 an update on 1 % of his moving updates, 26 % when fresh [L: 70 update logs, 7,900 against 200,000 updates]. Our climb wants a run into the wall, or a push with his opponent 18 away | run button held and the stick into the wall, and he is at it: he climbs (`SlowRunClimb`) |
| the CPU, hurt or not | the strip on the car's side ends at x 202.9; the way it had learned starts at 202.8, so it stood at 203-205, over 3 off the place: refused for 210 updates, twice [L: 07:39:50-57] | up to 5 off, and he starts at the strip's end (`ClimbFaceHere`) |
| put over the bonnet | two rules for a climb's end. The core's `OntoTop` takes the top of the car's box, its roof (17 up); he is over the bonnet (9 to 12). Then `EndsOnTop` found no top within 5: 11 of 14 climbs. Walking he comes down by himself, in a strike or a move he hangs there | only `EndsOnTop` (`.onto` off), which asks the collision |
| in the bonnet | 2011's move out of a run (53 -> 56) takes him down through it [L: 07:40:53, (208.1 -4.2 -360.7)]; under the surface no floor holds him | under a car's top for 3 updates: put on it, or beside the car when he is on the ground and close to a side (`OutOfCar`, `hctp/fall.cpp`) |

**Lying in the air beside a car** [C: s6_chain, 10:25:46.8 to 52.7, found by sym-code]. The core's fall takes a man with nothing under him down step by step. Act 476
(knocked down, face down) gives him its own height again on every update, so he lay 12.8 up for 5.9 s, until he got up. With `game sym`: put back up 5 updates
on end, and he goes into the falling act 660 (`Falls`, `hctp/fall.cpp`). 660 lands by the core's rule; over 25 down it hurts, as everywhere.
**Wrong in exe_s7** [C: s7d_climb, 13:17:41 to 46]: on car 102's bonnet the game has a man 1 to 1.7 above the metal in his landing (667) and as he gets up (21). The rule
took that for the air: 660, 667, 660 again, three times round (6 lines `holds him up` in one game). Now a floor within 3 under him counts as under him
(`has him over a floor - left to it`).

Not proven: that the user meant the first or the second; the game log has no health in it. That the picture is this very fall: the place fits (7 in from the
car's front), it carries no time.

**After the merge with HCTP** (branch `sym-merge-hctp`, 877c87a9 and 50c9d384; not built, not played): a wall is climbed at a run only, as in both PS2 games
(SYM: CaseDash 0x22bf4c); walking or pushing into it does nothing. A slow man climbs with the run button held (`SlowRunClimb`), a CPU only while it is steered. With a weapon
in his hands nobody climbs, but for a CPU following somebody up, and but for wall byte 0xFE, next point. So the climb tests hold LB from about 20 away.

**Up with a weapon in his hands** (27 Dec, row NB50). In SYM an armed man who runs at wall byte 0xFE (cars, The World's stage front) gets up there with the weapon in his hands: `CaseWeaponDash` 0x229da0, act 15180, players
and CPU [C, sym-rooms, sym-code]. HCTP has the same. The core's rule, once for both games:
`ClimbWithWeapon` (`hctp/weaponuse.cpp`), 1e951f36, a3222e34 and 3f5b93d8, all in main; not in our branch yet, not played. It plays the room set's motion, and for the kendo stick 2011's own; any other weapon is refused, with a log line.
A trial of ours is 0070d9f1, taken off again (1d608509).
- **Key: 15180 itself, variant = the weapon's type,** track 0 the man, 1 the weapon. No new motion and no new set [data]:
  - in `mods_12`, all three worlds: types 2, 3, 33, 37 (HCTP's sets) and 63 (SYM's class 1), asked first. The man's track 27 frames, whole; the weapon's one key, one grip all through;
  - 2011's own, for a weapon without a set (`m.pac` MOT/WEPB, loaded for a backstage match): types 2, 3, 4, 5, 14, 30, 33, 44 (kendo stick), 45, 46, 61, 62, 63, not 37;
  - the table, type 11 (rooms 128 and 133): MOT/RUBS child 7. **Another act:** the weapon's track ends at frame 25 with a jump to 15000, so the table lies up there and he climbs after it, 78 frames, empty hands. 2011's own 33 is of that kind too.
- **Height:** SYM's root rises from 12.8 to 20.6, and the last key moves his place 12.06 up and 19.1 forward. 2011's: 12.0 up, 18.5 to 20.7 forward (type 61: 24.6). It fits the stage (12).
- **Its end** is a jump to 15020 of the weapon's type, which puts a man into the armed stand, 20400 [L `tm23_e7citypin`, log line 49087, after a pick-up]; the table's man and 2011's own 33 end without it (key 88).
- 15180 counts as `Pose::Climb` in `hctp/state.cpp` (a3222e34), else the act player would take his move onto the stage for a way through a wall and put him back (`CrossBack`) [by reading].
- No bank of 2011's has 15070, SYM's run with a weapon, for any type: its armed walk and run are act 20400 with motions of their own. So a missing 15070 doesn't show that a weapon can't be run with.
- Track 10 is no pose of a man: 5-byte keys, purpose not known.

## 2c. What is shown and what is not (24 Dec, after exe_s7)

| point | state | what is missing |
|---|---|---|
| Right leg in SYM's motions | shown by picture for one motion (`s5_whip299`, whip aid) | the others of the 60 room acts, in play without an aid |
| Legs on the stairs, gate 119 (A1, A14) | by the numbers right in `s7d_weapons` (exe_s7, `IDLE1`), 395 updates: both shins 4.3 to 4.55, both thighs 4.4 to 4.8 long all the way, feet 1.2 to 7.3 apart and in turn, body and feet down together, no jump over 0.66 | a picture on the stairs that shows the legs: SYM's camera there shows chest and head, so by a still camera or the user's eye |
| Stairs walked inside a room (A3) | never played | `climb129`, `rail129` |
| Legs after an arrival (A16) | pictures right after gates 119 and 139 on exe_s7 | the other gates |
| Climb on car 102, front | shown: CPU and player, on the bonnet, legs right (`s7d_climb`) | - |
| Climb on car 102, side | shown with an aid (`s7_hurtnear`) | without the aid |
| Climbs in 120, 123, 125, 129, 133 (A4, A5, A7 to A10) | 123 by the log (`s6_trainside`, two men onto the platform); the rest never played | `climb120`, `climb125`, `climb129`, `rail129`, 133's bench |
| Hurt men on cars (A18 to A20) | shown with the aid (`s7_hurtnear`, `s7d_hurt`) | really hurt in a fight, and a hurt CPU |
| A man in a bonnet (A22) | the rule fired twice, only inside the loop above; the user's own case not met | a free fight on and by the car |
| Lying in the air (A24, A25) | wrong in exe_s7 on the bonnet, changed since | both tests on the next build |

## 2d. The rest after a motion's last key (27 Dec, read from the disc's banks and `mods_11`; the cure not tried on a set)

**The file** [data]. SYM writes the rest out as skip bytes. In 8,205 of 8,209 tracks of `APP.bin` and `TAG.bin` keys + skips are exactly the directory's
frame count; in all 97 of 2011's own tracks of a room bank too. The 4 others (6200, 6211, 6213 at x 90, 15601) have frame count 0 and need nothing. So the
rest to write is `frames - last key - 1`, for looping motions too: SYM's loop has it as well. The frame count itself never changes.

**The cure** (sym-code's `frame_hctp`: skips up to `nframes`) gives just that, also for tracks without any key (88 in `APP.bin`), which had come out empty.

| ours | short by | meaning |
|---|---|---|
| 12944, 12945 (bike, man and bike) | 5 of 55 | the man got the bike's key |
| 13947 track 1 (the car as a man gets off) | 4 of 24 | read a weapon motion; the man's own track is whole |
| exits 12900-12919 | 1 or 2; 12901: 10 of 130 | the next exit's first pose at the very end, after the fade has begun |
| door leaves 12920, 12921, 12922, 12930 | 1 or 2 | the next leaf's first pose at the end |
| 13925-13928 (SYM's falling) | 5 or 6 | **no code plays them**: our falls are 2011's 660 |
| weapon type 63, act 15160 | 6 of 8 | |
| things of the rooms | 1 to 42 | worst: Station's `tkey` 3 and 7 (42 of 44), 133 `gkey` 26 (29 of 103), 129 `gkey` 1 (9 of 11), 133 `gkey` 44 and 46 (9 of 47) |

**Whole already, so not explained by this:** every climb, both ladder acts, over the rail 13902, hard landing 13911, 13904-13910, 13912-13922, 13930-13939, the
rides 13940-13943, the bike's 12940-12943 and 12946-12949. The kendo stick has 2011's own motions.

My earlier check of the 79 motions held the last pose to the end, so it could not see this.

## 3. Tests

For sym-rooms, on the first build that has both changes. "Line" is what the game log must show.

| no. | room | do | line | picture |
|---|---|---|---|---|
| A1 | 120 | leave by gate 119 | `act 12907 ... collision nostage` | twice on the stairs, before the fade: legs whole, his body goes down with them. With `SVR2011_TEST_HCTP_LOG=1` the body's height passes 0 and goes to about +20 |
| A2 | 120 | the same by gate 1119 | the same | the same |
| A3 | 129 | walk, then run the metal stairs down and up | no `act 285` in the update log | middle of the stairs, each way |
| A4 | 129 | climb the ladder | `climb end: fighter 0 act 12503 ... -> on it`, about 15 in; no `over the edge` after it | standing on the gallery |
| A5 | 129 | climb a rail from the gallery | `climb end: ... act 12542`, a top about 6 to 9 long, he is in its middle | standing on the rail |
| A6 | 126 | climb a car from the side and from the end | `climb end: ... act 12501 ... -> on it` | standing on the roof |
| A7 | 123 | climb out of the track | `climb end: ... act 12542 ... -> on it` | on the platform |
| A8 | 125 | climb the stage | `climb end: ... act 12501 ... -> on it` | on the stage |
| A9 | 120 | climb the counter | `climb end: ... act 12541 ... -> on it` | on the counter |
| A10 | 133 | climb the bench | `climb end: ... act 12542 ... -> on it` | on the bench |
| A11 | 129 | whip a man into a rail | act 13902 as before, no `climb end` | he lies in the pit |
| A12 | HCTP 30 and 31 | climb a crate and a car | no `climb end: ... the top runs` | as before |

Each fails if `no top found` or `no top at the place` is in the line.

After the converter's edit and new mods (sections 0, 0b):

| test | do | right when |
|---|---|---|
| A13 | `whip299` (128, man 1 whipped into cart 299), a picture every 0.25 s | at 0 / 20 / 76 / 96 updates the right leg is as in the lower row of `act13916_before_after.png`; log `act 13916 .. g299_19` |
| A14 | Corridor, gate 119, a picture every 0.25 s from `act 12907` on | right and left leg step in turn down the stairs, neither stiff nor out to the side |
| A15 | `python tools/hctp/mot/s11mot.py`'s reader over every man's track of the new bank (`sym_motion.add` raises by itself) | no `not converted` in the build |
| A16 | any gate, `SVR2011_TEST_HCTP_LOG=1` | in the first 12 `u` lines after `arrival:` with `act=20500`: `nostage=0`, and `lfoot` and `rfoot` y within 2.5 of `pos` y (before: 6 to 10 above it) |
| A17 | climb a crate (A6 and on) | the same 12 lines after `climb end:` |

After the next build (section 2b), room 126, car 102 (its front at x 191.6, climbed at x 192 to 203 from either side or from the front):

| test | do | right when |
|---|---|---|
| A18 | `SVR2011_TEST_SYM_HURT=0` (keeps fighter 0's four health values at 0; an aid, so not "played"); from (198, -335) straight at the car, run button held for 3 s. Only x 192 to 203 of the side climbs, on SYM's disc too: at x 215 to 236 nothing happens | `ran slowly at the wall attr FE` within a second of his getting there; picture: standing on the bonnet |
| A19 | the same with his opponent 8 away | the same |
| A20 | fighter 0 on the car, the CPU on the ground by it | `(CPU) stood at the wall`, no `didn't come off` |
| A21 | climb from the front and from both sides, whole car and dented one | no `put on top of`, no `no top found`; `on it at (.. y ..)` with y -9 to -14; picture: feet on the metal |
| A22 | a running grapple that misses, toward the car, on it and beside it | nobody stays in it; if he got in, one line `in g102_1: fighter ..` and then he is on it or beside it, legs straight |
| A23 | HCTP room 31, climb a car | `put on top of` as before |
| A24 | a man knocked down (476) so that he lies past a car's edge | `has nothing under him`, then within half a second `act 476 holds him up - the falling act`, then a landing; no picture of him lying in the air |
| A25 | a man knocked down ON the bonnet of car 102 (`s7d_climb` again) | no `holds him up` while he is over the car but at most one as he drops onto it; no second landing 667 within 2 s; he gets up on the bonnet |
