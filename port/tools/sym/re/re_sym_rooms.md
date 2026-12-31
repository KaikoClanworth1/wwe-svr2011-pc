# SYM, room by room: every placed object and what it does

Marks: **[c]** read in code, **[d]** read in data, **[l]** likely.  Unmarked lines of the object tables are [c][d]: the rule
of the type is read in code, the numbers in the room's data.  Nothing was seen in a played game: "potential" until tested.
How each type works: [re_sym_vs_hctp.md](re_sym_vs_hctp.md) section 1.  Gates, start places, the train's timetable:
[re_sym_world.md](re_sym_world.md).  Full numbers of any object: `tools/gimmicks.py room <stage>` and `table <id>`.
What an object **looks like** is taken from names inside its model; those names are [l].

"act" = what the man plays.  "whipped only" = his own run does not count, a strike does.
Weapon numbers seen with a sure meaning: 5 table, 11 ladder, 13 fire extinguisher, 44 bike, 95 snowball, 101 and 103 cars.

## 0. In every room

* 230-235: sweat, one per man (6).  449-451, 476-481: coloured mist from a wrestler's own spit moves.
  452: the spray of the fire extinguisher.  Their places in the room do not matter.
* Whipped into a wall with code 0xED: act 664.  All rooms except 38, which has no wall codes.
* `h` in a weapon's letters (50000): left out when many men play.
* No room object works in the free walk; only the pick-up spots, gates and three climbs do.
* Fixed cameras (50005): number per room below; one to three viewpoints each.
* Posts (50006): invisible round bodies.

## 33 Locker Room

| id | what | trigger | does |
|---|---|---|---|
| 280, 281 | two lockers at (22, 39) and (47, 39) | man runs or is whipped straight in (type 43) | act 1661 with damage at frame 26, held (1662) up to 180 updates, thrown out 1663.  A strike on it meanwhile shakes it.  Refused when someone stands in the area beside it.  No hammer throw |
| 282 | TV set at (-7, 38), 4.9 above the floor | any hit, once; solid until then | act 340; it falls (47 frames); 283 its glass bursts, 391 and 383 (the set's parts and screen) play |
| 385 | locker at (-27, 31) | any hit, again and again | act 341; door flies open; 384 falls out, fades between 80 and 110 |
| 389 | locker at (62, -4) | same | act 380; 388 falls out, fades 100-138 |
| 390 | locker at (62, -31) | same | act 319; 387 falls out; after 68 updates 386 leaves **weapon 4** at (54, -18) |

Climb: a bench, x -35..-16, z -39..-18, 10.3 high, code 0xFD: (256, 2), whipped 262.
Weapons 5, 13, 150.  Gate 133.  1 fixed camera.  Sound bed 175.  COM: no way function.

## 20 Corridor

| id | what | trigger | does |
|---|---|---|---|
| 253 | shop stall at (124, -52) | **whipped only**, again and again | act 340, stall shakes; via 306: 307, goods fall (90-120 fade) |
| 395 | stall at (120, 74) | **whipped only** | act 340; via 396: 397, a cloud for 50 updates, sound 94 |
| 219 | display on the first stall | pick-up button, stance, empty hands | weapon 66, act (15475, 1); one in the room at a time |

* Both stalls carry climb code 0xFB on one side, and so does the counter at z 143 (x -11..11, 20 high): (256, 1), whipped 664.
* On the counter (19.5..19.9 up) a man in a match who loses his footing is dropped outward: act 660.
* 7 onlookers (108-114, acts 10700-10760); five are left out with many men.
* Weapons 67, 68, 97, 98, 99, 159, 160, 161: the title-like items 97-99 need unlock 74, 159-161 unlock 80.
* Seven light areas (in front of each shop), 8 fixed cameras.  Bed 173.

**The black over the wall and in front of the floor is SYM's own** (asked 23 Dec from our game pictures; potential: worked
out, no SYM picture to compare with).

* Over the wall: model 9 is a flat lid on the block, 45 up, radius 0..131, one colour, (11, 11, 11) of 255 [d].  Nothing is above
  it.  Behind it is the picture's clear colour, 0 0 0 [c, `CRender`'s constructor; no other writer found].
* In front: the drawn floor (model 5) ends at radius 205, the men's outer wall in the collision stands at 198 [d].  The outer wall
  and the floor beyond exist: model 10, radius 95..372, 45 high (3, 4, 11, 12, 13, 21 go with it).  All carry `w`, and
  `DrawOneModel` 0x148f00 leaves `w` out while a match is seen by the match camera [c].  Only move and fixed cameras
  (50005) show them.  Without that rule the wall would stand between the camera and the men.
* Our converter leaves nothing out of sym120 (its log: "left out: none"; `w` is passed on and 2011 hides it).  The world
  mods drop the `w` models (`drop_w=True`), so a fixed or move camera there sees black where SYM has the outer wall.
* The match camera `CCamGame20` 0x171b30 against ours, two men at radius 175 (`tools/corridor_view.py` [l]: the rule read in code,
  the block taken as a cylinder; "black" = lid, clear colour, and all past the floor's edge, both 4:3):

  | men apart | SYM: distance, pitch, eye's height | black | ours: distance, pitch, height | black |
  |---|---|---|---|---|
  | 25 | 115, 13.7, 35 | 0 % | 100, 11.25, 33 | 0 % |
  | 60 | 205, 13.3, 53 | 14 % | 180, 11.25, 48 | 8 % |
  | 100 | 308, 12.9, 73 | 40 % | 280, 11.25, 68 | 32 % |
  | 142 | 415, 12.8, 93 | 54 % | 385, 11.25, 88 | 49 % |
  | 200 | 564, 13.0, 126 | 65 % | 530, 11.25, 116 | 62 % |

  Its axis goes through a point under the block's middle (0.2 x the farthest man's radius down); no bound on the distance [c].
* **Correction, 24 Dec** (read by sym-camera, `port/docs/sym_modding/50_camera.md` sections 3, 6, 7): the table holds only for men
  **side by side**.  SYM's distance goes by the men's size in the picture, so with one behind the other it stays near, and with
  men opposite each other in the Corridor it swings behind one of them.  `IsReflected` 0x170360 leaves out the referee, men out
  of the match and men on the apron; two wrestlers in a hardcore match are both framed however far apart they are [c].
* Field of view: SYM 23.5 degrees across, 17.5 high, the men kept a little over the axis, the axis 32 of 256 lines under the
  picture's middle [c].  2011's, measured on game_sym120_food_court.jpg (16:10) with the logged camera: about 17 high, 27 across [l].
  `camera.cpp`'s "~40 deg" is too wide by that; it only sets how far off the middle the men may be before the camera turns.
* So the room needs no change: the black areas are SYM's own.  The camera did: our first rule went by the distance on the
  floor and backed off too far when the men were not side by side.  The new rule is in `50_camera.md`.

## 32 VIP Room

No hit objects at all.  Furniture are weapons / solid things 163, 164, 165, 165 (letters w t).  Weapons 4, 150.  Gate 132.
Walls 0xED.  4 fixed cameras (high corners).  Bed 175.  Light fog (60..800).  50004 point.

## 28 Outside Corridor

| id | what | trigger | does |
|---|---|---|---|
| 243 | thing at (-9, 16) with solid sides | any hit, once | act 340; falls apart (72 frames, gone by 70); 305 dust three times |
| 244 | locked double door at (-30, 50) | any hit, once; solid until then | act 319; it gives way (60 frames) |
| 245 + 246 | shelf at (44, 38) and its load | any hit, once; solid until then | act 340; 246 falls (30-60 fade); 252 leaves **weapon 148** after 40 updates; 304 dust twice |
| 247, 248, 249 | three windows, 9.6 up, at (29, -31), (-31, -45), (5, -29) | any hit, once each | act 340; the broken model takes the pane's place, its splinters fly and fade 40-80, then nothing stands there |
| 295 | cart with boxes at (-48, 8) | any hit, repeats | act 340; 297 extinguisher box falls, 298 leaves **weapon 13** after 100 |
| 296 | cart at (-47, 27) | any hit, repeats | act 380; 294 boxes fall (60-96) |
| 299 | cart at (-11, 44) | any hit, repeats | act 319; 308 lets **one of three** things fall, by chance: block 398 (4 in 7), exit sign 400 (2 in 7), rubbish bin 399 (1 in 7) |

* The dropped things of 294, 297, 398-400 hurt nobody.
* Weapon 5.  Gates 126, 127, 131, 139.  3 fixed cameras.  **No sound bed.**

## 22 Plaza (34 Winter Plaza)

| id | what | does |
|---|---|---|
| 217, 218 | steam from the ground, two places each | only looks |
| 417, 419, 427, 429 | four lanes of traffic, z 23, -20, -100, -178, from x 458 to -919 | driving cars, 1.5..2.8 per update, up to 3 models by chance; solid, they push; no damage |
| 418, 420, 428, 430 | where each lane ends | marker |
| 473 (22 only) | five newspapers | blown about by passing cars |

* Every lane drives the same way; a new car starts when the last arrives.  Brakes for a man in front.
* Beyond x -83 a car uses its second collision (stage edge).
* Three heights: road, pavement -1.5, stairs up to -10.4 by the upper gate.  **No climb codes.**
* 6 fixed cameras.  Weapons 8, 9, 13, 148 (34: 7, 8, 102; 102 is an ordinary object here).  Gates 120, 124, 136.
* Bed 173; 185 every 3600 updates, 186 every 1200, 192 every 4500.
* Snow (34 only): section "Snow" below.

## 24 Times Square (36 in winter)

As Plaza, with six lanes (421, 423, 425, 431, 433, 435; markers one number higher), z 17, -20, -56, -194, -231, -268, from x 515 to -498, 1..2.6 per update.  Steam in five places.
Newspapers 5 (24 only).  One light area at the entrance, 8 fixed cameras.  Weapons 8, 9, 10 (36: 8, 9).  Gates 125, 140.
Climb: none.  Same sounds as Plaza.

## 27 Stock Room

| id | what | trigger | does |
|---|---|---|---|
| 257 | alarm box at (2, 47) | any hit | man: act 3381 (a blow at the box).  Switches on 258 sprinklers, 259 alarm, 254 spray, **255 shutter**.  Works again only when the shutter has opened; hits before that only give the act |
| 255 | fire shutter at (31, -15) | by 257 or 393 | closes from the ceiling, stops above a man underneath, shut 301 updates, opens, then switches 257-259 and 254 off |
| 256, 274 | invisible marks | | the two heights the shutter goes by |
| 392 | electric box at (-50, -15) | any hit, once | act 341, falls (200-240 fade); after 35 updates 393 switches on 394 flash twice, the alarm, the sprinklers and the shutter |
| 229 | extinguisher box at (-21, 45) | any hit, once | act 340; gone at 25; 236 leaves **weapon 13** after 25 |
| 213, 214 | steam | | only looks; off while the shutter runs, on again after |

* Shutter speed: up to 0.4 per update, reached after 100.  Sound 99; sprinklers 194, alarm 195.
* The alarm starts only when the shutter is fully open.
* Weapons 4, 149.  Gate 130.  4 fixed cameras.  No bed.

## 29 Boiler Room

| id | what | trigger | does |
|---|---|---|---|
| 220, 222, 224 | three boiler doors at (-91, 84), (115, -30), (115, -90), upper floor | first a hit (the man turned to it) opens it | act 678; steam 221 / 223 / 225; **from then on anyone who walks, runs or stands in its area gets 678**, thrown away from it.  Never closes |
| 215, 216 | jets by the pit, (37, -16) and (24, -63) | body | on 120, off 120, the second half a turn later; act 340, 341 or 342 by chance; sound 115 |
| 211 | steam at (15, 44) | | only looks |
| 229 + 236 | extinguisher box at (99, 90) | any hit, once | act 340; **weapon 13** after 25 |

* Two floors: 0 (pit) and -32 (gallery).  Metal stairs x -56..-14, z -68..28.
* Rails, code 0xF7: own run (256, 2); **whipped: 679, over the rail and down**.  Rail part x 56..66, z -69..36: 0xFD.
* Ladder up x 59, z -60 (0xF4, act 263); down from the gallery act 282; one man at a time.
* Falls: over the pit higher than 32 he is dropped (660), moved a little toward the middle.
* 2 posts beside the pit's end; two light areas; 12 fixed cameras.  Weapons 4, 4, 7, 149.  Gate 129.
* Bed 178, 115 every 900.  COM: way function for stairs and gallery (0x235fe0): the ladder only from the pit up to the right gallery; from there to a man in the pit
  it walks straight at him (0x236064), never by choice to the ladder's head.

## 26 Parking

| id | what | trigger | does |
|---|---|---|---|
| 100, 102, 103 | three parked cars at (95, 0), (-94, 0), (95, -70) | a man **hurt while lying on it**, or thrown down on it | first: dent, glass, smoke (260, 262, 263), broken model; later: shakes, smoke again |
| 264, 265, 266 | three cars at (-98, -71), (92, 69), (-96, 69) | any hit, repeats | the first three hits: act 340 and a dent; the fourth: **explosion**, act 678, burnt model, fire (269 to 271, 277 to 279, 285 to 287), last one burns on |
| 267, 272, 273 | three big bins against the wall at z 164 | man runs or is whipped straight in; or hammer throw | 1657, stays, 1659; hammer throw 1658, damage at frame 110 |
| 288, 289 | two tall things (68 high) at (-40, 104), (-41, 86) | any hit, once each | act 340, fall (34 frames), fade 70-90 |

* The cars 100, 102, 103 have climb code 0xFE: a man runs up on them (256; whipped 262).  The other cars have none.
* Weapons 8, 9, 13, 148.  Gates 123, 128.  7 fixed cameras.  Bed 173, 186 every 3600.  COM: way function.

## 25 The World

| id | what | trigger | does |
|---|---|---|---|
| 203, 205, 343, 382 | four crowd barriers at z -67 | any hit, repeats; **not solid** | act 341; barrier shakes (10 frames) |
| 275 | thing hanging 32 up at (48, 64), on the stage | any hit, once | act 340; falls (59 frames), fades 136-196 |
| 292 | big set piece at (-53, 47) on the stage | any hit, once; solid until then | act 330; breaks down (46 frames) |
| 293 | sheet at the back of the stage (0, 67) | any hit, repeats | act 341, moves; 309 and 312, glass behind it, burst (fade 70-130, 54-84) |

* Stage 12 high; its front (z -2, x -62..62) has code 0xFE: 256, whipped 262.  Off it he walks or falls with gravity.
* Crowd: 25 onlookers in rows from z -80 back.  Weapons 4, 7, 8, 9, 13 (4 and 13 not with many men).  Gate 141 on the stage.
* Five light areas (blue and red on the stage), 5 fixed cameras, blue fog.  Bed 175, 197 every 2400.  COM: way function.

## 23 Station

| id | what | trigger | does |
|---|---|---|---|
| 268 + 250 | ticket barrier at (-47, 122) and its glass | any hit, once; solid until then | act 319; breaks down (56 frames), glass bursts |
| 110 | the train | | below |

**The train [c].**
* Way: re_sym_world 2.6.  Rule of motion for everything that drives (`CObjMove`): each update it goes (target - place) x f, but never more
  than top speed x ramp; ramp grows from 0 to 1 in n updates and shrinks again while it brakes; within 0.01 it is there.

| | f | top | n |
|---|---|---|---|
| first arrival | 0.03 | 1 | 30 |
| later arrivals | 0.02 | 1 | 40 |
| leaving | 0.02 | 2 | 150 |
| traffic | 0.05 | by chance | 15 |
| shutter | 0.05 | 0.4 | 100 |

* While it rolls in, a man or weapon in its watched area makes it brake; it goes on when the way is free.
* It does not hurt: its body pushes.  Its **windows** break when a man hits them: act 341, each pane once per run
  (motions 20.9 and 20.11).
* Sounds: rolling 188, braking and near the stop 189 (188 ends), leaving 191.  Bed 180.
* Track to platform: climb code 0xFD at x -12, z -21..120, 8 high.  1 post.  Weapons 8, 13, 149.  Gate 121.  No fixed cameras.
* COM: way function; goes to the doors when the train takes men in.

## 38 Plaza B

* **Three vehicles [c][d]:** bike (weapon 44) at (-80, -50), cars 103 at (-20, -50) and 101 at (-140, -50), all turned 180 degrees.
  Driving: re_sym_vs_hctp 7.
* Steam 217, 218 in four places.  Nothing to hit, no gate, no wall codes, no fixed cameras.
* Weapons 8, 9, 13, 148.  Sounds as Plaza.  At most two men.

## Snow (34 and 36) [c]

* 150: four layers of falling flakes; the wind turns from time to time.
* 291: **snowball places** (34: five, 36: three; a round post stands in each heap).  Pick-up button, stance, empty hands: weapon 95, act (225, 1).
  Six balls at most; then nothing more is given.
* Hit by a ball: act 330 (from the front) or 380 (from behind), snow puff at the head for 20 updates (444, 445), ball gone.  A ball that
  lands is gone too.
* 453-458: foot prints, one ring per man, set with the step sound.
* Floor has its own step sound.

## The four scene sets (30, 31, 35, 37)

30 and 31: no objects.  35: The World's nine hit objects again.  37: two kinds of lens flare (story only).  Bed 175 in 30, 31 and 37; none in 35.  Not match rooms.

## Not settled

* What 243, 275, 288 / 289 and 292 really show (names in the models say little): look at the pictures.
* Weapon numbers without a name above.
* The way points of the COM functions are read only in outline.
* Records placed in no room of 20-38: 276 (an information board, act 341), 284, 226-228 (boiling water).
