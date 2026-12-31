# SYM against HCTP: what is the same, what is not

For the code chat: how much of `port/src/hctp/*` can serve SYM's rooms.  Marks as in
[re_sym_world.md](re_sym_world.md): **[c]** read in code, **[d]** read in data, **[l]** likely.  Nothing was seen in a
played game, so all of it is "potential" until a test shows it.  Notes named R, P, G, D, C are
`port/tools/hctp/re/` `re_hctp_rules`, `re_play_rules`, `re_gimmicks`, `re_doors`, `re_camera`.
Tools: `tools/gimmicks.py` (`table [ids]`, `room <stages>`), `tools/walls.py`, `tools/acts.py`, `tools/dec.py`.

## 0. In short

| part | SYM against HCTP |
|---|---|
| units, axes, tick, motion framing, end of an act, paired acts | same (R 5) |
| pushing a man out of walls, gravity, drop off an edge | same rule, other places (section 4) |
| wall climbing | same rule, fewer codes, some act numbers differ (section 3) |
| **objects** | **different design**: no classes per object.  One table of 290 records and one routine per record type (sections 1, 2) |
| attack mask, "one press of the button" objects | **none**.  One hit test for everything; nothing is worked by a button except vehicles, gates and two pick-up spots |
| a man who strikes an object | **gets the object's reaction himself** (HCTP spares him) |
| climbing down, `GapIn`, ladders | only one ladder, Boiler Room (section 3.3) |
| gates | same idea, own rules (re_sym_world 2) |
| cameras | same follow camera family; fixed cameras by text 50005 (section 6) |
| backstage acts 12xxx | none in SYM; the acts are in the 3xx, 6xx and 16xx range (section 5) |

About 1140 routines of the two programs are the same to 99 % [c, compared by `tools/cmpgames.py`].

### 0.1 Fields of a man that moved

| what | SYM | HCTP |
|---|---|---|
| flag bytes (bit 2 = immune to objects) | +0x178.. | +0x188.. |
| live attack parts (& 0x3f) | +0x17c | +0x18C |
| whipped | +0x23b == 1 | +0x24B == 1 |
| pad: held / pressed this update | +0x1c8 / +0x1ca | - / +0x1DA |
| stick, 8 directions, -1 none | +0x388 | |
| own index | +0x370 | +0x390 |
| size | +0x3d4 | |
| area he stands on (0 ring, 1 floor, 10 cell roof) | +0x166 | +0x172 |
| touched wall code / its normal | +0x16f / +0x150 | +0x17B |
| index of the weapon held | +0x274 | |
| act, part, side, tick | +0xa4, +0xa8, +0xac, +0xb0 | same |
| turn, place, wanted place | +0xd0, +0xe0, +0xf0 | same |

## 1. The object table

* A room's `50100/10000.bin`: 16-byte head with the count, then 32 bytes each: x y z floats, s16
  id (15 bits), s16, three turns in radians, one int [d].  Same shape as HCTP's `GmObjLocate` (G 1.1).
* The room's `50103.bin`: 16-byte head (count 290), then 124 bytes each; **record number = id - 200** [c][d].
  Three versions exist: 22, 24, 34, 36 share one, 33 has its own, all others share the third.  Read each room's own.
  This takes the place of HCTP's `GMMC_GOBJ` (G 1.2).
* Ids below 200 are made by code (`CreateGimmickObj` 0x257540) [c]: 1, 2 lens flare (story scenes only),
  100-103 parked cars, 110 the train, 150 falling snow.  Id 200 is the titantron film.
* Record: +0 type, +2 model (file 50101/0nnnn), +4.. five u16 (h0-h4), +0x10.. floats, +0x5c.. eight
  parameters p0-p7.  For moving objects a collision id 2nnn means `50101/02nnn.hmd`; a motion number m
  means act 50 part m of the room's 50102 [c][d].
* `GM.PAC` `STG0` / `ST00` hold models and placements shared between rooms [d].

### 1.1 The one hit test (`CheckCharaAttack` 0x29a3b0) [c]

Only in a match, never in the free walk.  For each man, against the object's `hmd` p0:

1. his box (9.5 x size) and ball must touch the object's;
2. he counts when he is **running, running with a weapon or in the air** (a COM man's own run does not
   count, only when he was whipped), or **striking with a live part**;
   a record of kind "whipped only" (h0 = 2) drops his own run, but not his strike;
3. when running: his wanted place must not already touch the object (unless he is immune);
4. a man in a paired act does not count, except running with a weapon;
5. then each hit ball of his with radius 2 (6 in a weapon run) against the triangles.  Striking tests live parts only.

There is no mask, so HCTP's table of masks (R 1.1) has no use here.

**Ours differs on purpose (24 Dec):** the user, after playing, wants own runs to trigger nothing, "only really for whipping".  SYM's code as read
does count a player's own run (point 2).  So types 4, 8, 9, 42-46 and 49 count only a whipped man, one in the air or a strike.

**What happens (`CheckAttack` 0x2952d0) [c]:**
* rest time 60 updates, as in HCTP;
* on the first hit (the mark is cleared again in types 42, 43, 49, or when a link switches the object off): switch on the gimmicks p3-p6, change to the replacement model, play motion p2;
* **every time, the man found plays act p7**, or (660, 1) when he is in the air.  No test for strikers:
  a man who punches a glass wall gets its reaction too.  No random choice of variants (HCTP picks 1-5);
* he becomes immune to objects until his act clears it, he is noted as the one who hurt himself, his pad shakes.

### 1.2 Record types

| type | what it does [c] |
|---|---|
| 0, 1 | a standing particle emitter (normal / adding) |
| 2, 3 | jet that hurts (1.3) |
| 4, 59 | plain hit object as in 1.1 (59 is only drawn differently) |
| 5, 70 | emitter that waits for a switch: starts p0 updates after it (-1 = burns from the start), ends after p1 (-1 never), sound p7 |
| 8, 9, 46 | as 4 but **one use**: p4 replacement model, fades out between frames p5 and p6 |
| 40 | driving car (1.4) |
| 41 | only a marker: where a driving car goes to |
| 42 | parked car that burns: the first h1 hits give act 340 and a dent; then broken model, fire, act 678.  May be hit again |
| 43 | locker / wall you are thrown at (1.5) |
| 44 | boiler door: opens once, then **keeps hurting**: any man in area h1 who walks, runs or stands gets p7 turned away from the wall |
| 45 | as 4, one use, **solid until it is hit** |
| 47 | leaves weapon p0 on the floor p1 updates after it is switched on |
| 48 | emitter with a spread angle p2 |
| 49 | as 4, may be used again and again; solid unless h1 = 255 |
| 50 | red alarm light and alarm sound while on |
| 52 | fire shutter (1.6) |
| 53, 54, 55 | hidden until switched on; 54 fades out later |
| 56 / 57 / 58 | after p0 updates: switch on p1-p7 / **one of them at random** / switch off |
| 60 | pick-up spot (1.7) |
| 61, 63 | snow on a man hit by a snowball; foot prints |
| 64, 65 | coloured mist; fire extinguisher (1.7) |
| 66 | newspaper blown by cars that pass within 400 |
| 6 | sweat drops from a man who takes damage (15 updates, then 40 pause; up to 6 men) |
| 7, 10-19, 21-26, 28-34 | not placed in rooms 20-38 (arena and film use [l]) |

### 1.3 Jets that hurt (type 2, `HitParam` 0x2e8640) [c]
As HCTP's steam (R 1.4) in idea.  On and off for the two times at +0x50 (120 / 120 updates).  Test: ball of radius 2 at his
**root bone**, any man who is not immune.  He gets one of the three acts p2-p4 at random (340, 341, 342), in the air (660, 1).
In a paired act only the walking / standing kinds are hit; two men in throw act 1004 or 1104 part 1 are both hit.

### 1.4 Driving cars (type 40, 0x298160) [c]
Starts at its place, drives to the place of gimmick p2 with a random speed p4..p5, then begins again with one of up to
three models at random.  Brakes for a man or weapon on the strip in front.  Its body is solid and pushes men.
**Nothing in its code hurts a man or gives him an act**: SYM's traffic only shoves.  Only in matches.

### 1.5 Lockers and hard walls (type 43, 0x2963f0) [c]
Area p1 in front of it.  Two ways in:
* **a man who runs or was whipped** and faces it within 0.1 rad: put at the object's place, act p5 (1661 locker,
  1657 wall), motion 1.  Refused while anybody stands in the second area (lockers only);
* **a hammer throw**: the thrower is in act 800 at tick 48, facing along the object within 0.1 rad: both play
  act p6 (1658), motion 3.  Refused when another man is in the way area.
Then the man stays there up to 180 updates (locker: act 1662, held inside; others may hit the locker, motion 4), then act
p7 (1659 / 1663), motion 2, and the object is ready again.  Compare HCTP's lockers P 1: there it is a button.

### 1.6 Fire shutter (type 52) [c]
Switched on by the alarm box.  Closes; **stops when a man is under it**; stays shut 301 updates; opens again and then switches its
four linked gimmicks off (sprinklers, spray, red light, alarm).  Sound 99.

### 1.7 Things a man takes or uses [c]
* Pick-up spot (60): a man standing in stance with empty hands inside area p1 presses the pick-up button (pad bit 8).  Gives weapon p0,
  man's act p2 (part p3), weapon's act p5.  When h0 of them exist already: refuse or remove the oldest.
* Fire extinguisher (weapon 13, act 15250): the spray hits others in its area between updates 21 and 69 with act 341.
* Snowball (weapon 95): gives act 330 from the front, 380 from behind; the ball vanishes.
* Coloured mist (449-451, 476-481) comes from a wrestler's own spit moves (acts 4788, 4752 ...), not from the room.

### 1.8 Parked cars 100-103 (`CCarGimmick` 0x292570) [c]
Not hit by the test above.  They react when a man **takes damage lying on the car** (higher than 3.9 above the ground, or
thrown down on it): first time a dent, glass and smoke, and the broken model; later times shake and glass.  No
extra act for the man.  Their bodies carry climb code 254, so a man climbs onto them by running (section 3).
HCTP: P 11.4, same idea, but the taxis and cars there are classes.

## 2. What this means for `port/src/hctp/`  [l]

| file | for SYM |
|---|---|
| `act`, `fighter`, `state`, `whip`, `log`, `stuck`, `sweep` | usable; act numbers from section 5; whip act 800 the same |
| `wallclimb`, `climb` | usable with the code table of section 3.2 |
| `fall` | usable; the drop places are those of section 4 |
| `moving` | usable: cars, train doors, shutter carry their collision |
| `objects`, `fx` | the player of models, motions and emitters is usable; **the logic must be new: one interpreter of the records** (1.1, 1.2) |
| `interact` | needed only for the pick-up spots, the vehicles and the gates |
| `rides` | the bike's idea is usable; SYM adds two cars (section 7) |
| `doorscene`, `world` | usable with SYM's gate table; the train is new |
| `camera`, `light` | usable; area lights and fixed cameras come from the text parts |
| `audio` | usable; the sounds per room are in [re_sym_rooms.md](re_sym_rooms.md) |
| `follow` | usable; SYM's COM also thinks in numbered areas, with a small function per room (`StageNNMoves`: 23, 25, 26, 27, 29) that gives the way point |
| `room30`-`room35` | not needed, except as patterns |

**Advice: write the interpreter once and drive all 14 rooms from the converted records.**  Only train, parked cars, driving
cars, shutter, snow and vehicles need code of their own.

## 3. Walls and climbing

### 3.1 Where it is decided [c]
`CaseDash` 0x22b2e0, as R 3.1: only a running man who meets the wall head-on.  `ClimbOK`: yaw within 45 degrees into the wall, a foot
lower than 2.9 above the ground.  The code is the low byte of the triangle's word.  Byte 1 = floor sound (2, 3 and
9 = metal stairs), byte 2 not settled.

### 3.2 Codes [c]

| code | own run | whipped | HCTP |
|---|---|---|---|
| 0xFE 254 | 256 | 262 | same |
| 0xFB 251 | (256, 1) | 664 | same |
| 0xFD 253 | (256, 2) | 262 | same; HCTP (262, 2) and a weapon case |
| 0xFC 252 | (256, 3) | (262, 3) | - |
| 0xF7 247 | (256, 2) | **679, over the rail** | same code there, unused by its rooms |
| 0xF4 244 | 263, climbs the ladder; refused while someone is in 282 | - | R 3.2 |
| 0xF6 246 | 1671, not in the cell | - | - |
| 0xF5 245 | ring apron: 294 | 291 or 262 | arena |
| 0xEE-0xF3 | cage walls 265-271 | | arena |
| **0xED 237** | stops, act (50, 2) | **664: hits the wall** | HCTP: 677 in one room |
| other | stops, act (50, 2) | same | same |

* **Answer for the core (`climbattr 1`): the bytes mean the same.**  Every code SYM handles is in HCTP's own table with the same act
  (R 3.2).  Compared motion by motion, acts 256 (all four parts), 262, 263, 664 and 679 are the same too (section 5.1), so HCTP's converted
  climb acts serve.  Used in SYM's playable rooms:

| byte | used in | SYM: own run / whipped | same as HCTP |
|---|---|---|---|
| 0xFE | The World's stage front; Parking's cars 100, 102, 103 | 256 / 262 | yes |
| 0xFB | Corridor counter and stalls | (256, 1) / 664 | yes |
| 0xFD | Station track, Locker Room bench, one Boiler Room rail | (256, 2) / 262 | yes; HCTP whipped plays part 2 of 262, the same poses but less high (2.9 against 5) |
| 0xF7 | Boiler Room rails | (256, 2) / 679 | yes; HCTP has the code but no room uses it, so it is untested in the port |
| 0xF4 | Boiler Room ladder | 263 | **act yes, place no**: SYM puts him at (54, 0, -60), -90 degrees; HCTP's place is fixed for its room 30 |
| 0xED | walls of nearly every room | stops / 664 | same rule (HCTP: 677 in stage 25) |

* What the core's table (`wallclimb.cpp` `kRules`, read 23 Dec) still lacks for SYM: **0xF7 has no whipped act** (SYM: 679), and 0xF4's
  place must come from the room's data.  0xED is left to 2011's own wall hit there; SYM plays 664 with damage.
* HCTP's codes 0xD9-0xE8 do not exist in SYM.
* **Walk or run? In a match only from a run** (asked 24 Dec for the merge) [c].  The climb acts 256 and 263 are started in `CaseDash`
  only, reached in acts 50 / 51 (`Dash` 0x16a550).  `CaseFight` 0x22d3e0 (standing, walking) looks at the wall code once, at 0x22dd58:
  code 254, walking act 70, stage 25 and `OneMode` (the story's free walk) -> 256.  So only there does walking into the stage front climb it.
  * The run is started by triangle (bit 0x10) from standing or walking, act 50.  `CaseDash` asks for no run-up: started against the
    wall, facing it, it should climb at once [l].  A whipped man runs too: his acts are in the table above.
  * A man running with a weapon goes through `CaseWeaponDash` 0x229da0 [c]: only code 254 (and `ClimbOK`), act 15180. **15180 IS the climb** (corrected 27 Dec, sym-rooms; this said "no climb act"): his root rises from 12.8 to 20.6 and goes 19 forward,
    the weapon stays in his hands. The same act rolls him into the ring over the apron. His place and facing are put back as they were before the act (0x22a444 on). No other wall code takes an armed man up.
    2011 has this routine: `sub_82215500` starts 15180 for the ring in the same way (from 0x82215994: `sub_8286E4D0(man + 780, 1)`, `sub_82397228(man, 15180)`, `sub_8286E4D0(man + 780, 0)`), but no branch for 254 [read]. So the act is in the game; ours only has to start it at 254. The core writes it, once for both games (Main, 27 Dec).
    The whole rule [c]:
    * **When:** act 15070 (the run with a weapon) only, asked on every update (0x226704). Not from standing, walking, or a swing.
    * **Facing:** the wall's normal lies within 34 degrees of straight ahead; within 45 if +0x239 is set (his run was given him). Then he stops at any wall in 15020 (the hold), with his weapon's class. Without that he runs on.
    * **Up:** in the same update, if he is not at the ring's apron (+0x16b is 0), the code is 254, and `ClimbOK` 0x16c080: the normal within 45 degrees and not both feet above 2.9 -> 15180. No button, no chance, no test of health, of who he is (COM too)
      or of what he holds. +0x180 bit 3 is set around the act only: it keeps `SetStartPos` 0x1542c0 from putting him at the ring's edge and `MakeRopeAct` 0x17ea50 from shaking the ropes.
    * **The weapon** decides nothing but the variant: `ActionLink` 0x17fc10 (0x18128c) makes the act's class the weapon's own (+0x1d0), and the weapon plays the same act on track 1, tied to him. Classes 0 to 3, 5 to 8, 11, 13, 14 and 15 have
      the motion, so one- and two-handed ones and the table alike, always the same way of the root. Only class 4, the shopping cart, has none.
    * **How it ends:** 27 frames. In the last one command 79 sets his place 19.1 on and 12.06 up (the stage's height is 12), command 49 goes to 15020: he stands up there with the weapon in his hands. No damage, no fall.
    * **A badly hurt man** [c, read 27 Dec for Main]: runs and climbs as a fresh one, empty-handed and armed, at cars and the stage front. A press of the run button starts act 50 (`CaseFight` 0x22d3e0, 0x22dfb4) or 15070 (`CaseWeaponFight` 0x22f910);
      neither asks for his health. The step is fixed: 0.75 an update (`CaseDash` 0x22b2e0), 0.8 armed (`CaseWeaponDash`). The climb asks for the act, the wall's code, the facing and `ClimbOK`; never his speed, his health or the button. The one mark of a hurt
      leg, act 511 (`CLegPain` 0x17f6a0), comes once as he stands again after lying. Ours: 2011 keeps a man with no health at a walk, so `SlowRunClimb` lets him up with the run button held and the stick into the wall.
    * **Cars:** the same code and the same act; nothing asks which. A whipped or running man without a weapon is `CaseDash`, not this.
* **0xED is on the walls of nearly every room: a man whipped into any normal wall plays 664, with damage** (key 86 at frame 2).
  HCTP does this only for a few walls.
* In the free walk only three climbs work: 254 in The World, 253 in Station, 244 in Boiler Room.
* Codes come from the room's own collision and also from objects (codes 246, 251, 253, 254 only).

### 3.3 The ladder, the only way down (`BoilDown` 0x22d210) [c]
Boiler Room only.  At x 60..70, z -65..-55 on the upper floor, stick direction 2 in a match (in the free walk: into the ladder).
Act 282 from (65, -32.6, -60), yaw -90 degrees; refused while someone climbs up (263).  Up: 263 from (54, 0, -60).
No other climbing down: a man on a car, a counter or a stage walks off or falls.

## 4. Falling and damage

* `MakeDrop` 0x225060 is HCTP's: act 660 until he lands.  Falling speed grows 0.09 per update; stops at the ground [c]. (P 8.7)
* `HicDrop` 0x225180 decides who is dropped: by **place**, not by an edge code, only in matches, not in 660 or a dive [c]:
  * Boiler Room, higher than 32, over the pit: x 1..59.5, z -120..28, or x -59.5..-10, z -120..-30;
  * Corridor, on the counter (height 19.5..19.9);
  * all others are arenas.  Everywhere else he simply sinks with gravity.
* Landing and lying: as HCTP (P 8.5-8.6).  Act 285 (hard landing) was not found used from a fall in SYM [l].
* **A fall of more than 25 ends in act 676** instead of 667 (`TransactionCase`, both places: end of 660, end of a jump), as in HCTP.  In SYM's
  rooms that is the Boiler Room gallery (32).  The Corridor counter (20) is too low: 667, no damage.

### 4.1 Damage: how it works [c]

Same as HCTP (P 8.5): a table `tblDefAtk` gives each act head / body / arms / legs; a key in the motion says when.  Key 86: to the partner, or to
himself without one.  Key 32: himself.  Key 87 = live hit frame, the damage comes from touching and only on the struck part.
**Nothing else takes health: no object, car, train, steam or fire does it itself.  The man's act does.**

* 1274 acts are in both games' tables, 1017 with the same four values [d].  Compare any act with `tools/damage.py`.
* **An act without a row keeps the man's previous attack record** (`GetDefAtk` 0x17eef0; HCTP the same).  A grapple try (220, 53, 234) clears it
  to 0.  HCTP later gave rows to the acts that needed one; SYM has none for them, so there the damage depends on what the man did last.
* **Scale.**  SYM: percent by ability level 1-5 of attacker (down) and defender (across), for one of four ability kinds:
  100 90 80 70 50 / 120 100 90 80 70 / 140 120 100 90 80 / 160 140 120 100 90 / 200 160 140 120 100.  Against himself: his own two levels.
  HCTP: by the difference of the two values, up to 85 more or less, COM defenders count 4 higher.  Least 1 when the record is not 0; health
  stops at -100 in both.

### 4.2 Damage per object and per fall

Head / body / arms / legs before the scale.  "Own last" = his previous attack record, 0 / 0 / 0 / 0 after a grapple try or with none yet.

| what | act | SYM | when (data frame) | HCTP, same job | same |
|---|---|---|---|---|---|
| whipped into a wall 0xED, or 0xFB | 664 | **7 / 7 / 2 / 2** | 2 | 664: 7 / 7 / 2 / 2 | yes |
| fire and steam: boiler doors, 4th hit on a burning car | 678 | **12 / 9 / 3 / 1** | part 112, frame 0: when he lands | 678: the same | yes |
| - the flying man touches others | 678 | 12 / 9 / 3 / 1 on the struck part | live from frame 1 | the same | yes |
| lockers | 1661 | **own last** | 26 | 12071: 0 / 12 / 0 / 0 | **no** |
| hammer throw into bin or wall | 1658 | **thrower's last**; 0 after a normal grapple [l] | 110, to the thrown man | 12034: 0 / 12 / 0 / 0 | **no** |
| runs or is whipped into a bin | 1657, 1659 | none | - | 12032: a row, but no key: none | yes |
| fall over 25 | 676 | **own last** | 2 | 676: 31 / 31 / 31 / 31 | **no** |
| - stun on top | 676 | event 95, value 32 | 73 | event 95 at 42 | the converted 13911 keeps SYM's; 95 is the event's number, not a value |
| fall up to 25 | 660, 667 | none | - | none | yes |
| over the Boiler Room rail | 679 | none, stun 200 (event 95) | 101 | the same | yes |
| into a climb face when whipped | 262 | none | - | none | yes |
| climbs, ladder up and down | 256, 263, 282 | none | - | none | yes |
| grabbed off a climb or out of the air (`NageKuuYarare`) | 660 | 0 / 8 / 0 / 0 | at once | 0 / 8 / 0 / 0 | yes |
| glass, TV, shelves, stalls, crates, car dents, traffic, newspapers | 340, 341, 342, 319 | none | - | none | yes |
| The World's set pieces | 330, 380 | none | - | (HCTP's 360: none) | yes |
| extinguisher spray | 341 | none | - | - | |
| extinguisher blow, cart shove | 15250, 15120 | 4 / 4 / 4 / 4 on the struck part | from 7 | the same | yes |
| **thrown snowball**, any thrown weapon | 15160 | 4 / 4 / 4 / 4 on the struck part [c rule, l for the ball] | in flight | the same | yes |
| the blow at the alarm box, if it touches a man | 3381 | 0 / 10 / 0 / 0 | 5 | 0 / 7 / 0 / 0 | **no** |
| bike spin | 1904, 1905 | no row: rider's own last [l] | 12, 11 | no row, never started | - |
| riding, train, pushing bodies | - | none | - | none | yes |

**For the port:** "own last" is what SYM's code does.  It needs each man's last attack values (cleared by a grapple try); if
2011's cannot be read, say so on the test list instead of taking HCTP's 12 or 31 for SYM's.  For a test: punch, then fall from the gallery = small
damage; try a grapple, then fall = none.

**Corrected 23 Dec:** this section said that 678 and snowballs deal no damage.  They do.

## 5. Acts used backstage [d]

| act | what | frames |
|---|---|---|
| 256, parts 0-3 | climbs up by running | 19 |
| 262 | whipped version | |
| 263 / 282 | ladder up / down | 54 / - |
| 319 | thrown back [l] | 98 |
| 330, 380 | hit from the front, from behind | 21, 33 |
| 340, 341, 342 | thrown down by an object | 32, 39, 46 |
| 660 | falling | 9, loops |
| 664 | whipped into a wall | 32 |
| 678 | thrown away by fire | 21 |
| 679 | over the rail and down | 103 |
| 1657, 1658, 1659 | hard wall: runs into it, both in the hammer throw, comes off | 90, 134/171, 114 |
| 1661, 1662, 1663 | locker: into it, held, out | 49, 2, 186 |
| 3381 | strikes the alarm box | 27 |
| 1900-1917 | bike and cars (section 7) | |
| 15475 | takes the thing from the Corridor stall | 148 |
| 15903-15919 | gate exits (re_sym_world 2.5) | |

All are in `MOT/APP` or `MOT/TAG`, wrestler bone layout as HCTP.  **`MOT/STG` holds light and title motions, no men.**
In a room's 50102: act 50 = the objects' motions (part = the number in the record), act 20 = train and doors (Station),
acts 0-7 = parked cars (Parking).

### 5.1 SYM act = same job as HCTP act

Compared pose by pose at nine points of the motion (`tools/matchacts.py`); "same" = under 0.2 degrees mean difference of all joints, the same
length and the same way of the root [d].  5872 HCTP tracks (its MOT/GAME banks 0-4) were searched.

**Same motion under the same number:** 225, 256 (0-3), 262 (0-3), 319, 340, 341, 342, 380, 660 (0-3), 664, 678 (0, 110, 112), 679, 800 (both men),
1661, 1662, 1663, 1900, 1903-1908, 3381 (0, 10), 15250 (parts 0-6, 13, 14), 15475, 15904, 15909, 15919.
**Nearly:** 1901 and 1902 (1.3 degrees); 263 (same poses, but SYM climbs 31.6 and HCTP 29.2: take SYM's root).

**Same motion, other number:**

| SYM | HCTP |
|---|---|
| (330, 1) (330, 2) (330, 4) (330, 6) | (360, 0) (360, 1) (360, 2) (360, 3); (330, 1) is also (12014, 3) |
| (330, 3) (330, 5) (330, 7) (330, 8) (330, 9) | (330, 0) (330, 1) (330, 2) (330, 3) (330, 4) |
| 676 | (12524, 112), man 2 (**HCTP's own 676 is another motion**) |
| 1657 run into a hard wall | 12032 run into the crate (1.5 degrees) |
| 1658 hammer throw, both men | 12034 crate throw, both men (0.5 and 0.2 degrees) |
| 1660 | 12031 |
| gate exits 15905, 15912, 15918 | 15909 |
| gate exit 15914, with its door | 15907 |

**A trap: (330, 0), the front hit of a snowball and of The World's set piece, has no match in HCTP**, though HCTP also has a 330.

**Only in SYM:** (330, 0), 282 (ladder down), 1659 (coming off the wall), 1910-1913 and 1917 (cars), 15903 (near 15919: 0.9 degrees, other way),
15906, 15907, 15908, 15910, 15911, 15913, 15915, 15917.
Damage of these acts: section 4.2.

## 6. The text parts, field by field [c]

| part | fields | HCTP |
|---|---|---|
| 50000 | re_sym_world section 4 | same shape (G 1.5) |
| 50001 | `<model> letters`: s blend, a add, k before the shadows, z no depth write, n near clip, r mirrored, y turned 180, e story only, w only for move cameras, h, g (not settled), l(n) light motion, m(n) object motion | same idea (G 1.6) |
| 50003 | `x0 z0 x1 z1 lightA lightB lightC ambient`: lights inside a rectangle on the floor; numbers are motions in the light banks.  In matches the lights on a man blend from the game's to these, full in the middle | - |
| 50004 | `x y z`: the point the camera looks from / to when it is turned freely (`CCamGame20`, `IsRotCamera` 0x1727c0) [l for the exact use] | |
| 50005 | `x y z radius`, then one to three camera places x y z.  When a man inside the radius plays an act marked for it, the match is seen from one of these places until the act ends | same (C 3.2) |
| 50006 | `x y z radius`: invisible round post that pushes men (three numbers: radius 100) | |
| 60010-60021 | pairs (model, frames): shown in turn, a flip book | |
| 60100 | fog r g b, clear colour r g b, near, far | |

Rooms with a number of 1000000 as near distance have no fog in practice [l].

## 7. Vehicles against HCTP's bike and forklift [c]

HCTP's side is P 10.2, 10.4, 10.9.  Four SYM parts: `CCarGimmick` = the parked cars of Parking (1.8), not drivable; `CCarOperate`
0x37e310 = driving; `CCarPos` = a small speed-and-place model (its result is computed, but the man is moved by the sum below, so it changes
nothing seen [l]); `CCarTire`, `CBikeTire` = wheels and shadow only.

**Verdict: not HCTP's routines.**  HCTP rewrote the bike.  Only the bike's acts and getting on and off are shared.

| | SYM bike (weapon 44) and cars (101, 103) | HCTP bike | HCTP forklift |
|---|---|---|---|
| where | Plaza B only | room 31 | room 31 |
| who | any man with empty hands, stick neutral, picks it up like a weapon, less than 3 higher than it | same | body touch |
| get on | bike 1903 / 1906 by side; car 1913 | 1903 / 1906 | 12080 / 12081 |
| ride | bike 1900, 1901 / 1902 turning, 1908 reverse faster than 0.2; car 1910, 1911 / 1912 | same bike acts | 12085, 12082 / 12083 |
| faster (pad 0x40) | +0.01 per update; **bike to 2, car to 1** | +0.02 to 1.3 | +0.015 to 1.0 |
| reverse (0x10) | at once -0.4 | -0.02 steps | -0.03 to -1.2 |
| brake (0x80) | x 0.9 per update | R1, -0.02 | R1, 0.05 |
| nothing | x 0.99 per update | -0.01 | -0.0125 |
| way per update | **0.5 x speed** (bike at most 1, car 0.5) | 1 x speed | 0.75 x speed |
| steering | **a wheel**: stick left / right winds it by 0.04 (car: 0.04 x speed) up to 1, let go x 0.97; yaw per update = 0.013 x wheel x a curve of the speed; turns about a point 14 from the middle | stick = wanted direction in the world | same as its bike |
| least turn | under 0.01 rad per update it does not turn at all, so **slow vehicles go straight** | - | - |
| hitting a man | **no**: no attack key in 1900-1902, 1910-1912; bodies push | no | no |
| **spin** | bike almost standing (under 0.1), stick left / right and pad 0x20: 1904 / 1905, rider immune, **live hit frames 12-48 (11-48)** in the bike's part | data there, nothing starts it | - |
| dragging a man | no | 12087-12090 | - |
| get off | pad bit 8: bike 1907, free at tick 80; car 1917, free at tick 50 | Square, 1907 | 12084 |

* **Two vehicles** [c] (26 Dec, asked by sym-rooms after m11_bike138free, update 847): SYM keeps them apart, softly. They are made by `CGameSetup` 0x13e204 (not by the room's
  object list), each with a `CWeaponReflect`, so their balls (`WPON/PROP`) are in the one controller, and no bit that holds a thing still is set: act 0 and 1900-1949 give only +0x17B bit 3
  (`GetDefStsBit` 0x1538f0). A driven one's balls belong to its driver, and a push at him takes the vehicle along (`SetLocTrn` 0x2cc0b8). `Han__8CReflect` 0x2cc2c0: each pair of
  balls that overlap in space moves both by a tenth of the overlap, from place to place, and the next pair sees them moved. So a parked one is shoved on and stays there; no damage.
  Worked out with the disc's balls: 4.5 deep at most car against car, 5 the bike against a car, 8 the bike at full speed against a car that can't give way.
  Ours: the same (`PartVehicles`), but one being got on or off, or spinning, stays and the other goes the whole way.
* **Whom the spin hits, and where** [c]: `CAtariControl::Action` 0x1692c0 tests the weapon's balls (row 440 of `WPON/PROP`, through its first bone: `ActionLink__8CWpAtari` 0x177ed0) against the man's 15
  (`__ct__10CCharAtari` 0x15f480: bones, places and sizes at 0x3880f0 to 0x388140); the first pair that touches counts, the bike's ball first, then his by number (0x12e6a0). His: 0 head, 1 chest, 2 hips, 3 to 5 left arm,
  6 to 8 right arm, 9 left thigh, 10 left knee, 11 left shin, 12 right thigh, 13 right knee, 14 right shin. 10 to 12 give 410 and 13 gives 411 (not a runner), 2 and 3 give 400 from the front.
* **What the spin takes** [l]: 1904 / 1905 have no record of their own, so the rider's last one stands: its amount for the one part that is touched (`SetDamage` 0x1632e0). **A runner** hit from the front: 350, by balls 10 to 14 420;
  2011 has 1370 (head, or armed), 1372 / 1374 by chance (body) and 1373 (limbs) for him (`sub_82232A10` from 82233550) [c].
* **The harder stagger** [c]: a record's byte 2 bit 3 (`tblDefAtk` 0x388d70, 1308 records, 254 have it): 330 for 300 from the front, 380 for 370 from behind. All weapon swings and throws (15110 to 15281) have it, dives get it
  (`ActionLink` 0x17f080), and some strikes of 3003 to 3772. Ours: the swings only; whether 2011's strikes of those numbers are the same moves isn't known. A man already in 300 gets 330 only from a combo's second blow (+0x222), never from the spin.
* **The push during the spin** [c, not seen]: `CReflectControl::Action` 0x2ca950 leaves out a pair only for +0x178 b0 clear, +0x17B b0, or two who play in step; the spin sets none of them for a man on foot. So SYM pushes on, softly (a tenth of the overlap
  an update for each, section 3.7 of re_sym_world.md). Ours the same since 27 Dec.
* **Grapples on a rider** [c] (corrected 27 Dec; before, this said that SYM asks nothing). There is no test for riding, but one for height.
  * **Standing try, 220.** Its only ball: 7 ahead of the place, 15 up, r 3 then 5, live in ticks 2 and 3 (`ActionLink__10CCharAtari` 0x15f950). `Nage` 0x15fdf0 refuses a man whose lower foot (parts 16, 20) is more than 4 off
    the other's place (0x1610dc) and returns 1; `Ateta` (0x163b60) then goes on as with a **blow**, by a record that is all 0 (`GetDefAtk` 0x17ef54). So on the **bike** (feet 3.4 up) he is taken into a hold; in the **car** (5.5 up)
    there is **no hold from any side**: he plays the usual stagger (300 / 370 / 390 / 391, 400, 410, 411), no damage, the car is free, the other plays his try to its end. HCTP's forklift the same way (re_play_rules.md 10.9).
  * **Is the driver "in the air"?** No. `Kuutyuu` 0x16bb40 says no while +0x170 bit 0 is set. `CCharGravity` 0x165d40 sets it in each update of an act with +0x17B bit 3 (1900 to 1949 have it, `GetDefStsBit` 0x153b7c), and
    `CAtariControl`, made first (0x131284), tests the hits before `CReflectControl` clears it.
  * **Running try, 53.** Balls at his elbows and hands (r 1.5), ticks 4 to 18. `DashNage` 0x161650: not in the air, 45 degrees, the two men's **hips** (+0xF4) at most 3 apart in height; no foot test. The driver's are about as high as a
    runner's, so this one takes him. If it refuses, nothing happens: it is never a blow.
  * **From where** [computed from the balls]: the seat is 5.7 beside the car's middle. From the driver's side always; from the other side never while he stands; walking against the car he gets 1 to 2 further in (computed below; the 6 of the first version was [L], from HCTP's forklift);
    over the bonnet and from behind never.
  * 2011's `sub_822E35E8` has the same foot test, limit 4 (822E684C); its running one, `sub_822E1B48`, has it too, where SYM asks for the hips. Ours (`Grappled`, vehicles.cpp) does what SYM does.
* **A man on foot and a vehicle** [c, not seen] (27 Dec, asked by SYM Main after m18_bikeonoff, update 9020):
  * **Not his middle, not an outline.** His six balls (3.7 of re_sym_world.md: head 2.5, chest 2.3, hips 2.5, toes 2 and 2, under his hips on the floor 3, walking 4 and no toes) against the vehicle's: car (z -18 and 18, r 14; middle, r 12;
    the row names the first twice, so it counts twice), bike (z -6.5, 0, 8, 12.5, r 5). None of a vehicle's balls has the flag 0x40 that spares men (`ActionLink` 0x177620 gives 8, 0x10, 0x20, 0x80; 1 for the cars), and a parked one has no bit that
    holds it still. So **he shoves a parked car or bike along**, half of the way each.
  * **Where he stands** [worked out]: car 3.4 off its side at the middle, 6.4 at its ends' balls, 6.6 off front and back; bike 3.9 and 7.2. Walking (0.5 an update) 1 to 2 nearer; running (1 to 1.5) up to its outline.
  * **How far in one update** [worked out]: at a corner about 0.5, up to 1.4 for one who appears 1 off it, 3.5 only from its very middle. Always along the line from its place to his: there is no "nearest side", so nobody goes from the front to the side at once.
  * **No hard limit** [c]: `Han` only adds the pushes up, `SetLocTrn` 0x2cbfe0 adds the sum to his place and his partner's, and `Action` 0x2ca950 then puts each side out of the walls once. A vehicle at a wall is put
    back by it, the man still gets his own half and no more. **So SYM lets a runner through a bike that a wall holds.** How deep his middle gets into the drawn box at most, with SYM's push alone [worked out over 36 ways
    and 15 lines aside; the box as it is drawn: a bike's middle lies 2.35 behind its place and 0.65 aside, a car's 0.65 ahead; half widths 4.65 and 11]:

    | | walks 0.39 (SYM) | walks 0.47 (2011's most) | runs 0.75 (SYM) | runs 0.96 (2011's most) |
    |---|---|---|---|---|
    | car that gives way | outside | outside | outside | 0.2 |
    | car at a wall | outside | 0.0 | 1.5 | 2.5 |
    | bike that gives way | outside | 0.0 | 2.0 | 2.9 |
    | bike at a wall | 1.2 | 1.6 | **through** | **through** |

    (Two numbers of an hour before, 1.7 and 2.4, were a runner's too, from a box centred on the place.) 2011's speeds: m11_bike138worn.
  * **OUR DEVIATION, on top of it** (Main: nobody may get through): `NobodyThrough` in vehicles.cpp, nobody comes further past the drawn outline than `kDeep`, 2.5 (Main's number), on the side he came from; `kOurStop` = false turns it off.
    No shaking by it, at 1, 1.5 or 2.5 [worked out]: who keeps running at a vehicle comes to rest at the limit or slides along it, at most 4 changes of direction in 600 updates (without the stop 2), none of them again and again.
  * Ours until 27 Dec: his place alone, 3 off the outline, at once, through the nearest side. The jump of 8.5 (update 9023): the test aid IDLE1=1 sets him back on his spot before every frame, so his place and the body one sees were 8 apart; no such
    step in the three Plaza B games without the aid (m11_bike138free, m11_bike138worn, m15_bikeworn: 90,000 lines). Since then `ManAndVehicle` in vehicles.cpp: SYM's.
* **A man whipped or thrown into a car or the bike of Plaza B** [c, 27 Dec]: nothing but the push above. No act, no damage to him or to the vehicle, no count, no explosion. The room's table has emitters only (217, 218), a vehicle has no
  walls (no 0xED, so no 664), and a parked one's hit body has size 0 (`CAtariControl::Action` 0x1692c0 skips it as striker, and nobody's blow finds it). So he runs along it and on, as ours on exe_m22 (`m22_thruwhip2`).
* **Cars that explode stand in Parking only** (264 to 266, type 42, `FrameActive` 0x295c20): a counter of 3; each blow (whipped, running, in the air or striking; 60 updates of rest) gives act 340, the fourth 678, the burnt model and the fire.
  One blow is one count, whoever it is. A man blown away does not set off a whole car: a burning one can only get one count from him, so it explodes only if it has had three; 100 to 103 get a dent, glass and smoke when he lands on them and takes damage there
  (`MyAction` 0x292570). **The flying man** counts only while `Kuutyuu` 0x16bb40 says "in the air", that is with his ground bit (+0x170 b0) clear. 678 is a gravity act: `CCharGravity`
  0x165d40 sets the bit in his own update, `CReflectControl` (level 5) clears it. The gimmicks run in his level (3), in the order both were made: a match that starts in Parking makes the stage first (`CGameSetup` 0x13d3e0), so he counts [c];
  after a gate the stage is the newer one (`SetAny` 0x13f0b0), so most likely not [l]. When he counts, he drops at once (660, 1) and the car has one blow more (`CheckAttack` 0x2952d0). Ours counts him always; the drop is written, not built.
* **"In a chain": what a player can see in SYM** [c, distances from the disc's data]: one exploding car can NOT set off another. 678 carries his body 57 back from where he stands (the root track of parts 0 and 110), and from one of the three to
  the next there are at least 119 free (264 to 266), 132 across the room. What he can reach is the parked car between them. To see it: hit 264 four times, a second or more apart (whipped, running or striking), the fourth from the side toward 102:
  he is thrown back onto 102, which loses its glass and wheels and smokes (`MyAction` 0x292570) but never burns. The same from 266 onto 102, and from 265 onto 100. 102 and 100 have no explosion, so the chain ends there. For the second exploding car
  somebody has to hit it four times himself. Cars setting each other off would be an addition of ours, for the user to decide.
* **Thrown by a move or a hammer throw at one of the three** [c]: nothing while the two are in the pair (`IsSync` in `CheckCharaAttack` 0x29a3b0); the hammer throw has its own object, the bins (type 43). On 100 to 103 it is enough that he takes damage
  there while down, or while his partner is in 5000 to 5199 or 5300 to 5399. The blast itself hurts nobody else: 269 to 271, 277 to 279, 285 to 287 are flames and smoke (types 5, 70). The flying man does (678's own record, 12 / 9 / 3 / 1).
* **No car ever mends in the room** [c]: nothing puts the whole model back, the third flame burns on. A room entered again is a new stage (`SetAny`, `__ct__11CCarGimmick` 0x291ef0: not broken, state 0): all cars whole, the count at 3. Ours the same (`Fresh`).
* Sounds: car start 106, pull away 107, hard braking 203 (faster than 0.9).  Bike pull away 167, engine 162, spin 107 and 167.
* **COM:** every 50 updates of play the program makes a COM man in acts 1900-1913 press "get off" (`ExpecAction` 0x1f7ea0).  So a COM never drives for
  more than a second.  It doesn't choose one either: `ComWeaponPickUpOK` 0x220840 answers no for 44, 101 and 103, parked (yes only for a thing lying loose, acts 15000, 15010, 15300).  For the port: COM does not ride; only the test aid `SVR2011_TEST_HCTP_RIDER` seats it.
* **Getting off** [c]: R1 pressed (+0x1ca & 8) while he drives, at any speed, no time on it: act 1907 from the bike (0x37d3f0, free after frame 80), 1917 from a car (0x37e94c, 50).
* **A rider can be hit like anybody** [c]: `Ateta` 0x163550 and `GetYarareAction` 0x162040 ask for no riding act, only for the immunity bit (+0x178 b2), which `Operate__5CBike` sets for the spin alone and takes away after it
  (0x37cdd8, 0x37cf00, 0x37d5f8); the cars never set it. So blows, runs and thrown weapons all count, he plays the blow's ordinary act and is off; the pair with the vehicle breaks (`ChkDouki` 0x176a40). No fall of its own.
* **A computer man against a rider** [c for the tables, l for the names of the commands]: no rule of its own, no keeping away. `GetKindBitSub` 0x16d530 gives a rider no kind (`GetMotionToCate` 0x1ecdc0: none), so only the rows for "any" opponent
  (0x1e00, `TarMotChk` 0x1f0270) fit. Near, empty-handed (row 24 of 168): grapple 20, single blows 5 + 10, blows in a row 15, the rest steps and waiting; farther off he goes to him (rows 41, 52); armed: row 138. HCTP: the same in effect (its re_play_rules.md 10.9).
* For the port: `rides.cpp` can keep getting on and off and the bike's acts; speed and steering need SYM's numbers and the wheel.

## 8. What needs more than the per-room hook

The hook meant is `RoomGame` in `core-43-roomgame.patch`: line, update, fighter, find, use, on, forget.  `update` with `set_up_frames` serves as
load and set-up, `forget` as unload.  Enough for: every record of section 1, driving cars, shutter, alarm, jets, boiler doors, falling snow,
pick-up buttons.  **Not enough for:**

| what | why |
|---|---|
| **Train: the room changes by itself** | no gate and no button: `update` must be able to start a change to a room and arrival place for all men, with its own camera motion (15921 out, 15920 in), pads off from update 60, music fading at 360 |
| **Train: a floor that moves with men on it** | men stand inside while it rolls in; SYM's rule is simple (`CTrainMove::Move` 0x299e30): **every man and every loose weapon inside the train's box gets the train's step added to his place**.  `update` can do that if it may set places; the floor under him must move too |
| Train: collision pieces on and off | open and closed doors use different pieces |
| Train: men arrive inside it | the arrival place is on the moving train, not on the room's floor |
| Train and COM | the follow code needs a goal that exists only while the doors are open |
| **Boiler Room: ladder places** | 0xF4 must take its place and turn from the room's data, and there is a way down (282) by place, stick direction 2, one man on the ladder at a time.  Only (263) up exists in the core, for its room |
| **Boiler Room: falling into the pit** | `fall.cpp` knows room numbers; needs boxes from the data (section 4), also for the Corridor counter |
| Boiler Room: over the rail | 0xF7 whipped: 679 goes down some 40 with the push-out off; the landing is on the lower floor |
| Boiler Room: two floors | COM way between them by stairs or ladder; weapons, "nearest object" and fixed cameras must look at the height too |
| **Hammer throw into a wall or bin (1658)** | must catch the thrower at tick 48 of act 800, before 2011's own whip lets go (update 57) |
| **Parked cars (Parking)** | need "this man took damage in this update", with whether he lies and where; and whether his partner is in a throw act |
| Snowballs | make a weapon during play, and "a thrown weapon hit this man, from the front or behind", with the reaction set by the room |
| Foot prints | "a step sound was played", with the foot's place |
| Immune until the act ends; act (660, 1) in the air | the core's act player must offer both to the room's code |
| Chance | everything random must come from the room's own random numbers, or two online players differ |

**So `fighter` alone cannot see damage, steps and thrown weapons: a small event call (man, kind, act, place) would serve cars, snow and extinguisher.**

## 9. Not settled

Byte 2 of the wall word; letters h and g of 50001; how 50004 is used exactly;
whether act 285 is ever used.

## Pause during a gate passage (24 Dec) [c]

* SYM: no pause. `CMoveStage` sets `padstop` 1000 and `PlayTimeStop` 1; `ChkPauseMenu` is only called while `padstop` is 0; the word goes to 1 when the new stage is loaded. HCTP the same (re_doors.md).
* 2011: its pause manager is `*0x82E3D8E4`, +308 not 0 while a menu is open. It reads START from the raw pad, not from the words our scene clears. Its own stop word is 0x82E3CD04 (`padstop`: 30 at a match's start, counted down): while it is not 0 START opens nothing. Holding it at 2 or more in a passage would give SYM's rule.
* Ours (the user, 24 Dec; SYM Main): the menu opens at once and the passage waits. This differs from SYM on purpose.
* **At a merge with `hctp-full-fix`:** HCTP's rooms get HCTP's own rule there (build 45: START does nothing in a door scene; a hook of `sub_823F0E10` in `doorscene.cpp`). Its first condition needs `|| Cur().game`, else our menu can't open in a passage. `MatchPaused` keeps its own `Cur().game`.

## The end of a match, with a winner on a vehicle (26 Dec, asked by core) [c]

* **Nobody is waited for.** The update after the result falls `MainLoop` 0x134d90 sets `padstop` to 1 (0x13504c) and runs `LoopResult` 0x138ab0: the result's words come on, stand, then `Fade(6)` and `DispWinPose`
  0x13b680. None of them asks for the winner's act or whether he rides; he stays on the vehicle. After the black `DispWinPose` deletes the weapons (the vehicles are such) and puts the winner into his pose (109).
* **How long**, in updates: a wait before the words, the words coming on, then 180. Pin (`LoopResult` 1) 70 + 75 + 180 = about 325; given up (3) 0 + 75 + 180 = about 255; knocked out (0) and disqualified (2) 0 + 65 + 180 =
  about 245. While the 180 run, START, triangle or R1 (0x818) on the first pad ends them at once (not under the rule at +0x13). Then 22 more pictures to black, in which nothing moves. (HCTP: 240 for everything.)
* **The pads are dead** from the same update until after the winner's scene, everybody's, the computer's too: `TransactionPre` 0x224470 zeroes held and pressed (0x224844) and leaves the stick at none (0x224d50).
  `LoopResult` never counts `padstop` down. The world runs on (`CObjControl::Action` every update): the vehicles take their row "nothing", x 0.99 per update, the wheel x 0.97. A bike at 2 rolls some 90 in 245 updates
  (100 in all) and still has 0.17 then; a car at 1 half of that. In a match by falls (rule +0x17) a single fall doesn't stop the pads.
