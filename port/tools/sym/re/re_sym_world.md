# SYM backstage: stages, gates, start places, coordinates

Game: SmackDown! Shut Your Mouth, PAL, SLES_512.83.  Addresses are of that program.
Marks: **[c]** read in code, **[d]** read in data, **[l]** likely.  Nothing here was seen in a
played game, so every behaviour is "potential" until a test shows it.
Text files, models and motions meant here: `E:/SvR2011 Work/sym/unpacked/bg/stg_01NN` (NN = stage).
HCTP notes meant here: `port/tools/hctp/re/*.md`.  Tools: `tools/` next to this file.

**Corrections to the first survey**
* `tblGateStg` (0x3860b0) is where a gate LEADS (stage, arrival gate), not where it stands [c].
  Where a gate stands comes only from the 50000 text of the room.
* Leaving Station is not done by a gate but by the train.  Gate 140 leads INTO Station.
* `MOT/STG` in M.PAC is not backstage man acts; it holds light / title motions.  The exit acts are in
  `MOT/TAG`.  There are no 12xxx backstage acts in SYM.

## 1. Stages 20-38

| stage | what | on the match menu | gates in its 50000 text |
|---|---|---|---|
| 20 | Corridor | yes, open from the start | 118 119(x2) 135 137 138 142 143 (157 story only) |
| 21 | the Shop Zone screen (shop walls, floor, ring part) | no | none, no 50000 text [d]; used by the shop menu [l] |
| 22 | Plaza | yes, open | 120 124 136 |
| 23 | Station (subway) | yes, open | 121 (and the train) |
| 24 | Times Square | yes, open | 125 140 |
| 25 | The World (the restaurant with ring) | yes, open | 141 |
| 26 | Parking | yes, open | 123 128 |
| 27 | Stock Room | yes, open | 130 |
| 28 | Outside Corridor | yes, open | 126 127 131 139 |
| 29 | Boiler Room | yes, open | 129 |
| 30 | small one-door room; story scene set (story part 51) | no | none |
| 31 | open-air stage and ramp with sky; story scene set (story parts 1000-1006) | no | none |
| 32 | VIP Room | yes, open | 132 |
| 33 | Locker Room | yes, open | 133 |
| 34 | Winter Plaza | yes, unlock item 73 | 120 124 136 |
| 35 | The World dressed for story scenes; the same nine hit objects as 25, but no gates and no 50000 text | no | none |
| 36 | Winter Times Square | yes, unlock item 77 | 125 140 |
| 37 | Interview room; story scene set (story part 202).  Its textures are named "interview" | no | none |
| 38 | Plaza B (parked vehicles, no way out) | yes, unlock item 75; refused with 3 or more men | none |

* Menu list and unlock table: 0x399120 and 0x399270 [c][d].  Story use of 30, 31, 35 and 37: the
  `Arena` calls in the season scripts (`SMDT/VMR0-A`); 35 is called 22 times, 31 33 times, 30 three
  times, 37 once [d].  No script calls 21.
* "SmackDown Preview" is only a text next to the venue names; nothing in the menu's stage table
  leads to 35 [d].  Whether the text itself is ever shown was not found.
* **For the port: 14 playable rooms (20, 22-29, 32-34, 36, 38).  30, 31, 35 and 37 are optional scene sets.**
* `IsArena` = stage below 20 (or 0x50) [c].

## 2. Gates

### 2.1 The map

Position and turn (degrees) are from the 50000 line; exit act from `tblGateAct` 0x386070 [c][d].

| gate | stands in | x, y, z | turn | leads to stage, arrives at gate | exit act |
|---|---|---|---|---|---|
| 115 | arenas, top of the entrance | 0, -12, 290..320 | 0 | 20, 118 | 15904 |
| 116 | same place in arenas 3 4 9 10 12 13 17 | | 0 | 20, 118 | 15903 |
| 122 | same place in arena 8 | 0, -12, 290 | 0 | 20, 118 | 15919 |
| 117 | arenas, crowd side | -120, 0, 250 (one: -155) | -69..-80 (-62) | 20, 142 | 15905 |
| 134 | arenas, other crowd side | 120, 0, 250 (155) | 71..80 (62) | 20, 143 | 15918 |
| 118 | 20 | 0, 0, -130 | 0 | arena, 115 | 15906 |
| 119 | 20, door 1 | -132, 0, 45.8 | 197 | 28, 139 | 15907 |
| 119 | 20, door 2 | 139, 0, 17.5 | -9 | 28, 139 | 15907 |
| 135 | 20 | 0, 0, -195 | 180 | 22, 136 | 15917 |
| 137 | 20 | 78.7, 0, 112 | -146 | 32, 132 | 15906 |
| 138 | 20 | -112, 0, 78 | 123 | 33, 133 | 15906 |
| 142 | 20 | 112, 0, -76 | -55 | arena, 117 | 15906 |
| 143 | 20 | -112, 0, -76 | 55 | arena, 134 | 15906 |
| 120 | 22, 34 | -136, -1.5, 130 | 0 | 23, 121 | 15908 |
| 124 | 22, 34 | 134, -1.5, 85 | 90 | 26, 123 | 15909 |
| 136 | 22, 34 | 29.5, -10.4, 301 | -15 | 20, 135 | 15913 |
| 121 | 23 | -108.8, -9.5, 114.7 | 0 | 22, 120 | 15910 |
| train | 23 | see 2.6 | | 24, 140 (36 in snow) | man does nothing |
| 125 | 24, 36 | -78.6, 0, 99.1 | 0 | 25, 141 | 15900 |
| 140 | 24, 36 | 24.4, 0, -106.6 | 180 | 23, by train (no arrival gate) | 15915 |
| 141 | 25 | -35, -12, 64 | -45 | 24, 125 | 15911 |
| 123 | 26 | 0, 0, -65.6 | 180 | 22, 124 | 15912 |
| 128 | 26 | -36.1, -0.1, 138.6 | -45 | 28, 126 | 15902 |
| 130 | 27 | 90, 0, -13.5 | 90 | 28, 127 | 15901 |
| 126 | 28 | 89.7, 0, -9.8 | 90 | 26, 128 | 15902 |
| 127 | 28 | -62.4, 0, -31.3 | -90 | 27, 130 | 15900 |
| 131 | 28 | 20, 0, 39 | 0 | 29, 129 | 15906 |
| 139 | 28 | 66, 0, 44.7 | 0 | 20, 119 | 15901 |
| 129 | 29 | -120, -32, -49 | -90 | 28, 131 | 15901 |
| 132 | 32 | 38, 0, -23.8 | 90 | 20, 137 | 15900 |
| 133 | 33 | -42.3, 0, -3 | -90 | 20, 138 | 15900 |

* So: arena <-> Corridor (3 ways) <-> Locker, VIP, Outside Corridor, Plaza; Outside Corridor <-> Stock,
  Boiler, Parking; Plaza <-> Station, Parking; Station <-> Times Square (train) <-> The World.
* "arena" is `StartStage`: the arena the match began in, or 0 (SmackDown) if it began backstage [c].
* Snow: leading to 22 or 24 becomes 34 or 36.  `england` shows: gates to 22 are dead [c].
* Gate 119 stands twice in the Corridor; arriving at 119 uses the FIRST line, x -132 (the search
  takes the first object with that id) [c].
* Arriving at 115 also accepts 116 or 122, whichever that arena has [c].
* 157 / 158 are gates of the story's free walking mode only (they open its menu) [c].
* Model of a gate: file `1000 + id*10` of the stage (118 = 2180).  Rooms with a door model of their own:
  23 (121), 24/36 (125), 26 (128), 27 (130), 28 (126, 127, 139), 29 (129), 32 (132), 33 (133).  A gate
  with no such file is only an invisible place with an arrow (all of the Corridor's and Plaza's) [d].

### 2.2 Who may use a gate, and how (`CGate4::Action` 0x14c440) [c]

All of these must hold:
1. The match type allows backstage (section 3.3).
2. The gate has existed for 300 updates (6 s PAL) since the room came up.  Not asked in free walking.
3. No room is being loaded.
4. The man is active and is at the gate's kind of area.
5. He is within 10 units (1 m) of the gate on x, on y and on z, each by itself (a box, not a circle).
6. He is walking or standing in stance (`WalkFight`).  Not running, lying, held, whipped or attacking.
   A man in the armed stance or walk (15020, 15030-15060) is not in `WalkFight` either, so he can't take a gate [l].
7. He presses the button that has pad bit 8 this update: **R1**.  (HCTP uses bit 0x80 for the same: square.)
   The word comes straight from the pad (`pad_button_read` 0x1d9570), no button setting in between [c]; bit names are the PS2 library's.
   In free walking: bit 0x40 (cross), and he must face the gate within 45 degrees.

* COM men use gates too: the same test is made on the COM's own pad word [c].
* Nobody can be whipped or thrown through a gate [c].
* If two men press at once, the lower slot wins [c].
* A turning arrow (`CYajirushi`) marks each usable gate; it is started again every 64 updates [c].
* Slobber Knocker: only when all opponents are beaten, and only the steps 26 -> 28 -> 20 -> 33 -> 32 [c].

### 2.3 What goes through [c]

**Everybody goes.**  One man leaving moves the whole match: the old room is thrown away, all men are
put down in the new room.  A room is never kept running while men are elsewhere.
Weapons do not travel: every weapon object is deleted at the change, also one in a man's hands.  The new
place makes its own weapons, and the microphone in rule 40.  `MakeWeaponHard` 0x13c9c0 adds its three only in an ARENA (corrected 26 Dec, see 2.8).

### 2.4 The leaving sequence (`CMoveStage` 0x14bd50 / 0x14c040) [c]

1. Loading of the new stage starts at once.  Pads are off, the match clock stops, the camera freezes
   where it is (no special door camera).
2. The leaver is put exactly on the gate's place and turn and plays the exit act.  The gate object plays
   the same act number, part 1 (the door leaf).
3. All other men go to stance, are hidden and stand still.
3b. "Hidden" is bit 0 of +0x178: `CChar::Draw` 0x152ee0 and `DrawShadow` 0x153340 leave him out, body and shadow.
4. Weapons within 30 units of the gate are hidden (the same bit, and bit 0 of +0x180). Once, as the scene starts; the distance
   is from the gate's own place (+0xE0) to the weapon's, x, y and z together. All 72 slots are asked, but not kinds 115 to 143, 157 and
   158: those are the gates. Nothing sets the bit again for the scene: `SetAny` 0x13F0B0 deletes slots 0 to 63 at the change.
5. At update 120 the music starts to fade out (60 updates).
6. When the load is done, the exit act is over and the fade is finished, the stage changes.

### 2.5 The exit acts (`MOT/TAG`) [d]

Frames are 30 a second.  Path is the hip in the gate's own space: +z goes out through the gate,
x is sideways, y down.  "fade" = event 18 with 1/64 a step: the picture is black 64 updates later.

| act | frames | fade at | part 1 (door leaf, bone 1) | path of the man, from -> to (x, z) and what it is |
|---|---|---|---|---|
| 15900 | 130 | 68 | 79 fr: opens from fr 22, 55-60 deg about y at fr 30-49, 10 deg at 62, shut 76 | (4.5,-13) -> (0.6,37), walks through a door, pulls it |
| 15901 | 130 | 68 | 89 fr: from fr 22, -31 deg at 26, -68 at 40-65, shut 86 | (1.3,-10) -> (0.6,38), pushes it |
| 15902 | 130 | 68 | 130 fr: leaf 1 -64 deg and leaf 2 +91 deg by fr 49, back by 105-128 | (0,-12) -> (0.2,46), double door |
| 15903 | 155 | 93 | none | (13.7,-55) -> (-44,-2), curved walk |
| 15904 | 168 | 106 | none | (12,-26) -> (-37,20), curved walk |
| 15905 15909 15912 15918 | 165 | 103 | none | (-0.2,-15) -> (-0.2,228), a straight run at 45 units a second |
| 15906 15917 | 151 | 89 | none | (0,-20) -> (0,38), plain walk |
| 15907 | 227 | 165 | none | (-2.5,-43) -> (-2.6,34), walks and goes 30 units down stairs from fr 111 |
| 15908 | 227 | 165 | none | (3.5,8) -> (3.4,95), the same, 19 units down |
| 15910 | 158 | 96 | 95 fr: bone 1 turns about x, slow to -12 deg at fr 69, then -122 at 93 (a turnstile bar) | (0,-20) -> (0,38) |
| 15911 | 151 | 88 | none | (4.4,0) -> (-25,51), slanted walk |
| 15913 | 151 | 89 | none | (2.7,8.5) -> (-2.5,67) |
| 15914 | 130 | 68 | as 15900 | as 15900; no gate uses it |
| 15915 | 227 | 165 | none | (25,32) -> (-62,32), sideways, 19 units down stairs |
| 15916 | 1 | | the door's rest pose; the act on the 50000 line of 126 and 128 | |
| 15919 | 155 | 93 | none | (-0.7,-49) -> (-3.3,30) |

The walking acts have foot step events (192 / 111).  Part 1 has no events, so no door sound comes from
the motion [d].

### 2.6 Station and the train (the way to Times Square) [c][d]

Units and turns: the train runs along z on x 3.04, y -18.268.

1. It starts at z 470.752 and rolls in to its stop at the origin (speed law in `re_sym_rooms.md`).
   A man in the watched area makes it brake.  **By x and z alone, at any height** (`CCheckAreaIn::IsAreaIn` 0x299870, his body's place +0x44) [c]: the area goes with
   the train, from 109 before its front to 26 behind it, and reaches 2.7 past its platform side (x 101.3 in the port, the side is 98.6).  So one who stands on the platform's edge holds the train
   as long as he stands there.  A weapon lying in it stops it for one update and is taken away (0x299798: to z 1000; kind 2 to (-79, -9.8, 60)).
   **It waits without end** [c]: while it rolls in (`MyAction` 0x2935b0, state 0, 0x2936d4 to 0x293844) nothing is counted that could end the wait; the counter +0x70 is only asked for 360, where
   the men inside are shown again. A braked train comes to a full stop (`Updata` 0x299450), so it doesn't push who holds it. Every man counts, standing, lying or knocked out: only the place is
   asked. Asked in state 0 only: the train at the platform and the leaving one don't look at it. For the computer's man the one question about the train that was found is
   `TrainEntOk` 0x26c710 (may he go in by an open door); none about its way.
   **The computer's man is not sent off the track or the edge** [c]. Station has three areas for him (`Get3DObj2Area` 0x1ec430): 20 above y -1, else 19 platform (x below -10), 21 track and train (x -10 and more).
   The platform's edge, x about -22, is plain platform to him. Only a target in **another** area starts the room's rule (`Stage23Moves` 0x235ad0, by the table 0x39a430; for a weapon `ToMoves23` 0x235920):
   * from 21: doors open and he level with a doorway = to x -30 at his own z, so out; otherwise **to z 43 at his own x**, the middle doorway's place, and there he stays until the doors open. While the train rolls in they are shut:
     on the track he walks along it, not off it. From 19 to a target in 21 the same: z 43 at his own x until a doorway is open to him, then to x 30.
   * target in his own area: straight to the target, track or not. So he leaves the edge or the track only by chance, going after somebody, or by being thrown or pushed.
   * The referee, where a match has one, is different: from 21 as above, else to x -60.
   No other COM routine that uses the area numbers has a value for Station's [the general walking and fleeing routines were searched for that, not read line by line].
   **A man who is out still counts** [c]: `SetDead` 0x139b50 only writes his mark (+0x168) and who did it; he stays in `g_pChar`, and the train's test (`GetAreaIn` 0x2997f0) goes through all eight places without asking for the mark.
   Marked he doesn't get up any more by himself (`TransactionCase` 0x225a40), so lying in the area he holds the train until something moves him or a new man takes his place (`MakeNewEnemy` 0x13fe20).
   Nothing was found that empties his place during a match. Not played.
2. Doors open (motions 20.3 and 20.7, 44 frames).
3. It waits 600 updates (12 s PAL).  Then it shuts the doors as soon as nobody stands in a doorway.
   The doorways are around z 42.5, -12.5 and 97.5 (x about -20).
4. Doors shut (20.1 and 20.5, 49 frames).  If someone is in a doorway they open again.
5. It rolls out to z -690.  **If a player's man is inside at that moment, backstage is allowed and nothing
   is loading, the stage changes to 24 (36 in snow), arrival gate 140.**  Everybody goes, also those left
   on the platform.  A COM man alone in the train does not cause it (he does in free walking).
6. The departure is shown by a camera motion (act 15921) from update 60, pads off; music fades at 360;
   the change comes when the load and the camera motion are done.
7. **60 updates after it starts to leave, the MEN inside its box are hidden** (at once in free walking), also their gravity off; the train
   itself is never hidden.  (`SetDispFlag` 0x29a070 goes through the eight men with `IsAreaIn` and touches only them.  Corrected
   23 Dec, found by sym-code.)  They are shown again at update 360 of the way in.  Without a change of room the train starts over
   once it is past z -300.

Coming INTO Station through gate 140 plays the train's arrival camera (act 15920) and puts the men on fixed
places (`m_TrainStartPoint` 0x3ad970): (3,-10,527.5) (9.5,-10,507.5) (3,-10,567.5) (9.5,-10,552.5)
(3,-10,496.5) (9.5,-10,486.5) (3,-10,570), first man turned 54 degrees.  These are inside the incoming
train, which carries the men with it.

**The train that leads nowhere: Station with backstage off** (25 Dec) [c].  SYM has this case itself: a season match whose stage is 23 gets
the byte +0x0C of its rule set to 0 (`GameStart` 0x371d00, at 0x372020; for no other stage).  Whether a season script really asks for 23 was not looked up.
Nothing in the match menu makes it, and no lock does: locks (`GetArenaHiddenFlag`, items 73, 75, 77) are asked by the menu, never by a gate or the train.
What `MyAction` 0x2935b0 then does:

* It comes, stops and **opens its doors as always** (states 0, 1, 3).  It can be boarded.
* State 3 (0x2938a0): with the byte 1 it shuts once the 600 updates are over and nobody is in a doorway.  With the byte 0 **also nobody may be inside**
  (`IsAreaIn2` 0x299c20: any of the eight men, the computer's too) and the car must be solid again: it turns see-through while a man is inside,
  50 updates each way (+0x5E4..0x5F0).  So it stands with open doors as long as anybody is in it; the 600 go on counting meanwhile.
* Then it shuts and leaves empty (state 5).  The change of room is asked for after the same byte, so none is made: no load, no camera, pads stay on.  Past z -300 it starts over.
* The gate to the Plaza (121) is dead too: `CGate4::Action` leaves at its first test, so no arrow and no answer to R1.

**Other gates SYM refuses** [c], all in `CGate4::Action` 0x14c440 before the arrow is made, so the player sees **no arrow** and the button does nothing; no sound or
message in that routine: match type without backstage; `england` and the gate leads to 22; Slobber Knocker off its path or not yet won.
Only the wait of the first 300 updates still draws an arrow, of the other kind (`CYajirushi`, third argument 1).
The train has no arrow and no prompt in any case: its class makes none, its doors are the only sign.

**A man touched by the rolling train is only pushed** (25 Dec; no act, no damage: its triangles carry no material that would start one)
[c][d].  Pushed by `PlaceStandard` 0x2c9c10, the same code as for the room's walls:

* The body is one-sided faces, no boxes (z from the train's place, x in the room = piece + 3.04; it leaves and comes towards -z):
  **piece 0 is the front** (z -162.8, x -22.3..54.3, faces -z).  **Piece 1 is no front but a wall that runs 64 units AHEAD of it** in line
  with its platform side (x -22.3, z -227..-162.8, faces the platform, its lower edge at y -18.2: head and hips touch it).  It clears the
  platform's edge before the front comes.  Only on the way in, above z 197.5, it is missing (`MyAction`).  Piece 2: the side behind.
* A man is balls: the root's 3, **4 while he walks** (not in free walking), just above his feet; chest and hips 2.5; feet 2 (0 while he
  walks or runs).  Of all their pushes the largest counts, for x and z apart.  Once per update; pieces in order 0 to 13.
* A ball is met from its radius before a face to HALF its radius behind it; deeper there is no push at all.  Centre over the face: straight
  out along the face's normal.  Otherwise by the nearest point or edge: straight away from it until the radius is reached.
* So at the front corner: centre outside the edge = he slides round it (1.7 outside: aside to 3, along about 0.4 to 0.8, calculated, not
  played); centre inside the edge = the front pushes him along the way.  Where piece 1 is there, a man up to 1.25 inside its line is
  still put out to the platform; one further in is not touched by it.

### 2.7 Arriving (`SetAny` 0x13f0b0) [c]

* A man stands at: gate + turn(gate) x (offx, 0, offz - 33).

  | slot | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
  |---|---|---|---|---|---|---|---|---|
  | offx | -9 | 9 | -9 | 9 | -12 | 12 | 0 | 14 |
  | offz | 8 | 8 | -8 | -8 | 0 | 0 | 0 | -10 |

  Same tables as HCTP.  -33 is on the room's side: a gate's -z side is always inside.
* If the result has y < -40 (a floor more than 4 m up), the man is put 10 units higher still.
* Free walking and Slobber Knocker use -20 instead of -33, and the man takes the gate's turn.
* Slots are paired (1-2, 3-4, ...) as targets; each man turns to his target (normal rules).
* Everybody is in stance, no falling.  Pads stay off for 30 updates while the picture fades in.
* Slobber Knocker makes the next opponents here.

### 2.8 A ring match that goes backstage: the rules (26 Dec, for backstage access from ring matches) [c][d]

Read in the program and `RuleDat`, nothing played.  A byte of `RuleDat` with 0x80 set is fixed; `OptionEnd` 0x20d700 cuts that bit off, so 0x80 = off, 0x81 = on, 0x82 = 2.

**1. Which matches.**  Only the nine types of 3.3 (byte +0x0C): 16 to 22, 40, 60.  They may start in a ring (60 can't).  In every other type the gates stand in the arena
but do nothing and show no arrow (`CGate4::Action`, its first test).  An ordinary SYM match never goes backstage: **SYM has no toggle and no rule for one.**
What starts it is 2.2: R1 in stance or walk at the gate; no throw, whip or area does.  An arena has three gates (2.1): stage, and one at each side of it.  He must be outside the ring (+0x166 = 1).
A gate sleeps for 300 updates after every change, so nobody goes straight back.

**2. Pins and submissions.**

| rule | pins (+0) | submissions (+5) | rope break (+2) | count-out (+3) | disqualification (+0x1D) | referee (+0x23) |
|---|---|---|---|---|---|---|
| 16 to 22 | 2 = anywhere | on | off | off | off | **yes** |
| 40 I Quit | none | off (the microphone) | off | off | off | no |
| 60 Slobber Knocker | 2 = anywhere | on | off | off | off | no |
| ordinary single (0), for comparison | 1 = in the ring only | on | on (option) | on (option) | on (option) | yes |

* `ChkFallOK` 0x13a380: 2 = always; 1 = only while the covering man's +0x166 is 0.  The ramp and the stage count as "anywhere" too.
* **The referee comes along.**  `SetRefree` 0x2d03f0 makes him (person 51, kind 1) for every type with byte +0x23, whatever the place.  He is one of the eight in `g_pChar`, so `SetAny`
  puts him down by the gate with the others.  Backstage he walks after his man (`WalkActionAny` 0x2fc0e0, stage 20 and up: order 14, `Gose2Target`; Station 13).
* He counts by his own act 190: a slap of the hand is one (`TransactionCase` 0x228b14).  While a man of kind 1 is there the clock counts nothing (`Fall` 0x13acd0, +0x3C);
  without one (40, 60) the clock counts.  How long a count takes him was not worked out.
* The match ends where it is won: nobody is taken back to the ring.  Outside an arena the winner plays his act of slot 109 on the spot (`DispWinPose` 0x13b680).

**3. Count-out, disqualification, ropes.**  All off in the nine types, in the ring as well; so nothing runs or has to stop, and every weapon is allowed.  For our ordinary matches
SYM gives no answer.  What its count-out would do there: `GetRingOutNum` 0x13af40 counts everybody whose +0x166 is not 0 and who is more than 28.8 from the middle in x or z; all of
a room is outside.  Ropes: `RopeBreak` 0x16bc20 says no at once outside the ring.  A decision that was waiting to be shown (disqualification, knock-out, submission) is dropped when a man takes a gate
(`sw_dq` = 0, 0x14bd50).

**4. Who comes along.**  All of `g_pChar`: opponents, partners, referee, men already out.  Nobody can stay, no choice is given.  Meanwhile the others are put in stance and hidden (2.4),
so a cover, a hold or a throw is broken off.  Men are the same objects before and after: health, marks and stored specials are kept [l: nothing in `SetAny` touches them].
These types have no managers and no tag partners on the apron (17 to 19 are tornado), and the menu makes no run-in for them (`SetRannyu` 0x2d0560 wants byte +0x22).
**The computer's man** has no action for a gate (none among the `CComAction_` classes); he goes through only if he happens to press R1 there, which he does to pick up
a weapon or to climb.  The computer's referee can't (0x14cab0).  After the change each man has his slot's pair as target again.

**5. Weapons.**  None travels, either way (2.3).  **Back in the arena there are three new ones** in rules 16 to 22 (byte +0x11): one each of kinds 102, 8 and 9, 50 from the ring's middle, 120
degrees apart, the kind at each place by luck (`MakeWeaponHard`); so also at the start.  40 has the microphone only.

**6. The way back.**  From the Corridor: gate 118 to the stage (115), 142 and 143 to its sides (117, 134), so through the gate one came by if one uses the same.  Always to the arena of the start
(`StartStage`; 0 if it began in a room).  Placed as in 2.7: stage gate at z 290 to 320, y -12, so side by side on the ramp's top, z about 250 to 295.  No scene: picture fades in, pads off for 30 updates,
the place's music starts again.  The arena is built anew.  Clock: stands still during the change, then goes on (`PlayTime` is not reset).

**7. What forbids it.**  Only the match type.  No test for a title was found, neither at the gate nor in the change; the time limit doesn't matter to a gate, and time runs backstage too (20, 21: no limit).
Royal Rumble (13), cage (28 to 34), ladder, table, tag, handicap, special referee, Iron Man: byte +0x0C is 0.  A season match that starts in Station has it switched off (0x372020).

**Not known:** anything about how it looks in play; the referee's pace; whether a season script gives a hardcore match other bytes than these.

## 3. Start of a match

### 3.1 Middle of the start layout per stage (`start_pos_tbl_stage`) [d]

| 20 | 22, 34 | 23 | 24, 36 | 25 | 26 | 27 |
|---|---|---|---|---|---|---|
| 0,0,-160 | -1,-1.7,70 | -77,-9.8,60.6 | -58,0,61 | 0,-12,16 | 0,0,0 | -3,0,-3 |

| 28 | 29 | 32 | 33 | 38 | 21, 30, 31, 35 | 37 |
|---|---|---|---|---|---|---|
| 16,0,1.2 | 0,-32,57 | 3,0,-20 | 16.2,0,-0.5 | 0,0,0 | 0,0,0 | 0,-12,0 |

### 3.2 Men round the middle (`start_pos_tbl_arena`, the same layout as in the ring) [c][d]

x, z, turn:
* 2 sides: man 1 (-15,0) and (15,0), turned to each other; man 2 of a side (-20,10) / (20,10); man 3
  (-20,-10) / (20,-10).
* 3 sides: (-18,19) -45, (18,19) 45, (-18,-19) -135.
* 4 sides: (-20,20) (20,20) (-20,-20) (20,-20), turned to the middle.
* More sides use a wider ring of places (18/20 and 22/9).
* Manager: x -20 or 16, z 22.  Referee: z +5.
* The y is set to the floor found under the place.

HCTP has the same scheme, `re_play_rules.md` section 12.

### 3.3 Match types with backstage (byte +0x0C of `RuleDat` 0x38cbb0) [d]

| rule no. | men | what |
|---|---|---|
| 16 | 2 | hardcore, single |
| 17 | 4 | hardcore, tornado tag |
| 18, 19 | 6 | hardcore, six men: tornado 6-man tag, triple threat tornado tag |
| 20 | 3 | hardcore, triple threat |
| 21 | 4 | hardcore, fatal four way |
| 22 | 6 | hardcore with a time limit (battle royal kind) |
| 40 | 2 | "I Quit" |
| 60 | 3 | Slobber Knocker, starts in Parking (26) |

* Only these may pick a backstage venue; the menu refuses it for the rest.  RANDOM for them is one of
  the 14 rooms [c].  Plaza B is refused with 3 or more men and gets three extra vehicles (a bike and two
  cars) [c].  A season match in Station has backstage switched off, so nobody leaves it [c].
* Six or more men set `heavy`: 50000 lines with letter `h` are then left out [c].

### 3.4 What the match menu offers (24 Dec, for the port's menu) [c][d]

**Match types.**  Menu tables 0x3b3360 (HARDCORE), 0x3b3b00 (SPECIAL), 0x3b38a0 (SLOBBER KNOCKER); names 0x38eb10.  Only these
have the backstage byte +0x0C, checked over all 81 rows of `RuleDat`:

| menu | rule | men |
|---|---|---|
| HARDCORE: SINGLE | 16 | 2 |
| HARDCORE: TORNADO TAG | 17 | 4 |
| HARDCORE: TORNADO 6-MAN TAG | 18 | 6 |
| HARDCORE: TRIPLE THREAT TORNADO TAG (three teams of two, 2-2-2) | 19 | 6 |
| HARDCORE: TRIPLE THREAT | 20 | 3 |
| HARDCORE: FATAL 4 WAY | 21 | 4 |
| HARDCORE: TIME LIMIT | 22 | 6 |
| SPECIAL: I QUIT | 40 | 2 |
| SPECIAL: SLOBBER KNOCKER: ANYWHERE | 60 | 3 |

STREET FIGHT (72) and the other two Slobber Knockers (58, 59) do not have it.  "FALLS COUNT ANYWHERE" has a name (id 15) but no menu row.

**TIME LIMIT (22)** is HCTP's 0x16 (`re_play_rules.md` 15.3) but for the time [c]:
* Six men, each for himself.  One is the holder (his count at g_common+0x4a754 is 1).  Only he can be made to give up (`ChkGiveup`
  0x230760) or knocked out (`ChkKo` 0x2308d0); the pin code (0x226b60) asks the same.  Whoever beats him gets the count, all
  others go to 0, and the match goes on (`MainLoop` 0x134fb4).  Holder when the time is up = winner.
* First holder: the first man whose byte g_common+0x4a572 + slot x 32 is 3 (the hardcore belt [l]), else slot 0 (`StartCharSetup` 0x13cb40).
* **Time: the player's option, 10 (default), 15, 20 or 30 minutes; "no limit" is refused** (`OptionEnd` 0x20d700,
  `IronManMatchCheck` 0x20dd90).  HCTP: 10, fixed.

**Time up** (`CRef::Action` 0x139ec0, result 9) [c]: rules 16 to 19 and 40 are a **draw**: the draw picture (`LoopResult` 4), then the menus;
no winner scene (`Action` 0x134bb4: `DispWinPose` only for results 1 to 7).  Rule 22: the holder wins, above.  Rule 60: `LoopResult` 5, below.

**I QUIT (40), the computer's man** [c, d: MOVES.PAC group COM4, 43 tables; they agree but for the row of an ordinary down].
Its "pin" command (1796) is the microphone command here (`ExecuteCommand` 0x1f2ef8): without the microphone it fetches it, with it
it walks to the man and presses circle when nearer than 12 and facing him (`CComAction_Fall` 0x23fa50, `IsThrowRange` 0x1eb8b0).
The last rule of a row that holds decides (`GetSituationToAction` 0x1f05c0); a chance is by the opponent's damage, light / middle / heavy.
Two long downs count apart from an ordinary one: 0x706 (`DaiDown` 0x16bf20) and 0x707 (put down by a SmackDown move, 3.5).

| he has | the opponent | what he does |
|---|---|---|
| nothing in hand | 0x707 nearer than 35, or 0x706 nearer than 14 | goes for the microphone, always, from any distance (`GathersFarWP` 0x23abe0, type 2) |
| nothing in hand | an ordinary down (0x700) | goes for it 5 to 10 % in most tables (up to 40 % in a few), else his usual moves |
| the microphone | 0x707, nearer than 14 | uses it, always |
| the microphone | 0x706, nearer than 14 | uses it 100 / 10 / 100 %, else turns to him |
| the microphone | an ordinary down, nearer than 14 | uses it 10 / 15 / 20 %, else mostly hits him with it |
| the microphone | 0x706 or 0x707, 14 to 35 | walks up to him |

No row sends him for the microphone while the opponent stands.

**SLOBBER KNOCKER ANYWHERE (60)** [c; names d: M.PAC CHAR/ALL, record +0xF8].
* 26 Parking: 23 Faarooq, 24 Bradshaw.  28 Outside Corridor: 12 Matt Hardy, 13 Jeff Hardy.  20 Corridor: 36 Billy, 35 Chuck.
  33 Locker Room: 48 X-Pac, 26 Big Show.  32 VIP Room: 30 Ric Flair or 21 Vince McMahon (the player is one: the other).
  In place of a pair the player belongs to: 15 Bubba Ray Dudley, 16 D-Von.  All in attire 0.
* **The man of the VIP Room beaten = the match is won, at once** (`Miteru` 0x13a7b0: from step 4 on a beaten opponent is a normal end).
  No victory scene (`DispWinPose` 0x13bdd0: this kind, fewer than 100 beaten).  The menu then takes a name if the time is among
  the ten best, and shows the list (`CMnSlloberKnocker` 0x2baa80).  The player beaten: lost, no name.
* Time up: the end picture, and the player is not marked as beaten, so the menu treats it like a win of 10:00 [c, l as to what is seen].

**Place.**  The match options have one list, "ARENAS/BACKSTAGES", on two pages (`WindowArenaDraw` 0x2134d0, `WindowKeyControll`
0x20fc20, names 0x399140): RANDOM and the 18 arenas, then the 14 rooms in this order: Locker Room, Boiler Room, Corridor, Outside Corridor,
Parking, Plaza, Plaza B, Station, Stock Room, Times Square, VIP Room, The World, Winter Plaza, Winter Times Square.

* The player's choice is where the match **starts**, ring or room (`SetGameStage` 0x20de00).  The rest is reached through the gates.
* It stands on RANDOM at first.  For these types RANDOM is always one of the 14 rooms, never a ring (`GetRandomArenaNo` 0x20e3a0).
* Any other type: the rooms are dark and refused.  A locked room shows as question marks and is refused.
* Slobber Knocker ANYWHERE ignores the choice: always Parking (`OptionEnd` 0x20d700).
* **Men:** only Plaza B is refused, with 3 or more men chosen (`GetCharaSelectNum`).  The other 13 rooms take every type above.
* **Winter** rooms are rows of their own, each with its unlock (73, 77; Plaza B 75).  Starting in one sets `snow`, so the gates then lead
  to the winter versions of both (`CGameSetup` 0x13d3e0).  Started anywhere else from the menu there is no snow.
* **Season:** the script gives the stage, and snow goes by the month: December and January of the first year, December to February of the
  second (month counter 9, 10, 21-23, counted from April; `GameStart` 0x371d00, `SetTaikai` 0x21c960).

### 3.5 Covers by the computer, submissions, SmackDown meter (25 Dec, for the switch per game)

Read in SYM's program and in MOVES.PAC COM4; nothing here is tested in play.  HCTP side: `re_play_rules.md` 17.5, 17.15, 17.18, 17.19 and its code.

**A. The computer's cover** (rows for "he stands with empty hands, the other lies nearer than 14"; `GetSituationToAction` 0x1f05c0) [c][d]

| the man lies | rules 16 to 21, 60 (falls anywhere, `ChkRule` 0xA03) | rule 22 (row 0x2A01) |
|---|---|---|
| big down, 0x706 (`DaiDown` 0x16bf20) | 100 | 100 |
| after a SmackDown move, 0x707 | 100 | 100 |
| any other way, 0x700 | **5 / 10 / 10** (tables 22 and 23 of 43: 5 / 5 / 10) | 5 |

* **The three columns are the health of the man who LIES**, all four parts together, not the computer's own (`MotionAnalysis` 0x1ed430,
  `Level` 0x2302e0): L = 5 - floor(6 x left / full), at least 0; column = L / 2, cut off.  So 5 % while he has two thirds or more, 10 % below that.
  An empty part = always the third column.  HCTP looks part by part, at both men, and its middle column is still 5.
* **More than two men: the same row.**  HCTP has a flat 5 there.  Rule 22: 5 %, and 35 % he goes for the holder instead (command 1/13);
  ours: `ForTheHolder` in `sym_rooms.cpp`, by 2011's own slot for whom a computer man is to go for (his mind's +2728, followed at each think, `sub_827F0F70`).
* **0x707** = he lies and the act that put him there is one of the hitter's two SmackDown moves (`SmackDownedDown` 0x16c6b0, move slots 8 and 9;
  sets flag 0x1000 in `GetKindBitSub` 0x16d530).  No time limit in it (HCTP: 250 updates).  This was the open point of 3.4.
* Big down (`ToDaiDown` 0x16be10): 1 in 2, lying time 121 or more, an empty part, last power 2 or more.  As HCTP.
* The rest of an ordinary down, the commonest tables (11 of 43): strike 30, ground hold 20, pull up 20 + 10, taunt 0 / 10 / 5, command 1/6 15 / 0 / 5.
* Big down or 0x707 at 14 to 35: he walks there, always.  With something in his hands there is no row with a cover.
* A SmackDown move in stock does not stop the cover: that row (0x701) asks for the ring.  In HCTP it does.
* Then `CComAction_Fall` 0x23fa50: same area, walks up, presses.  `IsEnableFall` 0x26ebe0 allows it anywhere backstage.

**How this fits "an ordinary cover never wins"** (`CRef::Fall` 0x13ac10) [c].  Right for a cover without a mark: at the three he always gets out, and at the two
by 2 in 256 an update (HCTP 3).  **Unlike HCTP, no button is asked for.**  The mark is not "a finisher": it is `ChkFinish` 0x230580 at the grab, by luck,
(last hit's power x (2 + 2 x empty parts) - weakest part) in 100, as in HCTP.  On top SYM has `ChkRank` 0x2306f0, which in HCTP always says yes:
overall rating below 70 / 70 to 79 / 80 and more = rank 0 / 1 / 2; the covered man's rank less the other's may not be above the number of hits with attack flag
0x10 (third byte) he has taken (+0x2c4) [those are the special moves: c: `CCharExSetAtk` 0x17f080 clears the flag on every attack, whatever `tblDefAtk` has there, and sets it, with 10 more
power, only when his +0x22c is 600, a special just started.  2011 does the same and has the same counter, man +1396, `sub_821F57E0`].  The rating is byte 0x144 of the 512-byte record in `PAC/M.PAC` CHAR (0x164 with its 32-byte head):
50 to 90; 12 people at 80 or more, 16 at 70 to 79, 42 below.
**In the port the limits are 84 and 92 of 2011's overall: OURS, not SYM's**, chosen so that about the same shares of 2011's roster (best 98, 54 of 84 at 80 or more) fall in the three ranks.  Asked at a cover (0x161f24), after a finishing hit (`Da` 0x15c5fc, the 100 more), at a hold's tap and a knock-out.  A marked cover adds 420 to the lying time (HCTP 210).
So 5 to 10 % covers are mostly near falls; the matches end by the sure covers, on a man with an empty part or after a SmackDown move.

**B. Submissions** [c][d]
* Rule byte +5, fixed on in 16 to 22 and 60, **off in I QUIT (40)**: there the microphone does it.
* `Da` 0x15c2f0, at the damage key of a move whose attack has the hold flag (bit 5 of its third byte): `ChkGiveup` 0x230760, by luck,
  (power x (1 + empty parts) - weakest part) in 100, and `ChkRank`.  The place: byte +0 = 2, so anywhere.  Rule 22: only the holder gives up.
* No rope break outside the ring (`RopeBreak` 0x16bc20).  Without a referee `SetGIV` 0x15c1f0 -> `SetDead` reason 2,
  the man is out at once; with one (rules 16 to 22, see 2.8; corrected 26 Dec) he first shows it: act 198, `TransactionCase` 0x228bf4, then the same `SetDead`.
* The computer uses them: "ground hold" (action 7) is up / left / right 35 / 35 / 30 (B tables, all 20 the same), so his own three ground moves for that
  end of the man; which of them is a hold is his move set's matter.  20 % in the commonest tables, 5 to 65 over all.  Never chosen in 0x706 / 0x707.
* **There is no struggle** [c][d] (HCTP's `OpereteSubmission` and its meter have no counterpart; HCTP side: `re_play_rules.md` 17.21).  A hold is an ordinary paired move of a
  fixed length.  Nothing reads either man's buttons while it runs: `TransactionCase` 0x225a40 leaves out state 1 (+0x179), only the cover's states 2 to 5 are handled.
  The only button that helps the held man is the reversal at the grab, as for any ground move (`Ateta` 0x163550 asks `Kaeshi`, then `DownNage` 0x1619b0).
* 133 moves have the hold flag (`tblDefAtk`), standing ones too.  **Each has exactly one damage key (op 86)**, so one draw for the tap, there and nowhere else.  Length of the
  first part 72 to 437 motion frames, the middle one 159; damage at frame 25 to 420, the middle one 109; a frame is two updates (`SetKey` 0x166280).  None loops.
  Not given up = the move plays to its end and he is free.  The two men's abilities count only through the damage and `ChkRank`.
* **The power in that draw** [c][d]: bits 7 to 12 of the little-endian u16 at byte 2 of the 12-byte `tblDefAtk` record (act number = bytes 0 and 1), so (byte 3 & 31) x 2 + (byte 2 >> 7);
  byte 3 alone is half of it.  `AddHp` 0x230b00 puts it in the health object's +0x30 after it has taken the damage off, `ChkFinish` 0x230580 reads it there.  Draw: yes if
  100 x r < 256 x (power x (1 + empty parts) - weakest part), r = 0 to 255, the weakest part counted as at least 0, both after the hold's damage.
  Over the 133 holds: 0 to 24, mean 5.8, middle 4; 26 have 0 and can't bring a tap, 25 have 1.  A hold used as a SmackDown move has 10 more (`CCharExSetAtk` 0x17f080).
  Before it `ChkKo` 0x2308d0 makes the same draw and, one time in four that it holds, doubles the power: a small extra.
* A third man's hit on the **holder** does nothing (`Ateta`: state 1 of the man struck, no damage, no act), as in HCTP.  On the **held man** there is no such test, he takes it;
  what the holder does then is not followed.

**C. The SmackDown meter** (`AddSmackdown` 0x2241d0) [c]
* **No test of the place or of the match type: backstage is the ring.**
* What fills it: damage done to another man, by hits (`SetDamage` 0x1632e0), each tick of moves and holds (`Da`) and a grab at a man in the air (`NageKuuYarare` 0x15c7a0; no weapon: one thrown pays nobody, its victim is his own attacker, 0x1633b8); a taunt,
  once as it starts, worth 6 (`CaseFight` 0x22d3e0).  (Waiting on the apron: 1 each 60 updates, ring only.)  Damage taken gives nothing; it never drains.
* The damage is the sum over the four parts of what the blow takes, also from a part already at 0 (`AddHp` 0x230b00 lets a part go down to -100); not when he hurts himself.
* a = floor(damage x 100 / 240); b = floor(a x speed / 2), at least 1; meter += floor(b x 100 / max).
  speed = **2, 3, 4, 5** by the match option (index 2, so 4, is the normal [l]); max = **100, 80, 60, 40** for 0, 1, 2, 3 or more earned so far this match.
  At 100: one SmackDown more, meter 0, the rest is lost.  With the stock full nothing is added.
* At speed 4: about 120, 96, 72, then 48 damage each.  Full health is 120 a part (see H), so the first is about a quarter of a man.
* **A special's own damage counts like any other** [c]. `Da` 0x15c2f0 and `SetDamage` 0x1632e0 hand it over without asking for a special (+0x22C), and `AddSmackdown` doesn't ask either.
  The price is paid as he starts, so there is room in the stock by the time it hurts; the meter keeps its points.
* **But a SYM special takes little** [d: `tblDefAtk`, and the damage keys (op 86, 32) of the motions]. The four parts of its record together, over the 252 of the 282 slots 8 and 9 that are paired moves: 8 to 30, **middle 18**.
  The other 30 are blows and dives (3370 to 3622): see the next point, 20 at most. At most one damage key in a motion. Kane's two (5057, 5167): 16 + 6 = **22**. +0x22C raises the finishing value (D), not the damage.
* **One hit is the whole move** [d]: of the 470 acts in the grapple slots 465 have one damage key, two have 2 (4812 and 5432: twice their record), three have none. So the middles here are both the hit's and the move's.
* **Nothing makes a special hurt more** [c, every use looked at]. `AddHp` 0x230b00 has four calls: `SetDamage`, two in `Da`, `NageKuuYarare`; none asks for a special, and the ability factor below is all that is multiplied in it.
  The record is changed in `ActionLink` 0x17f080 only: +0x22C = 600 gives marks and 10 finishing value; the damage times three there is the weapons' (rule byte 0x1D, not backstage).
  A paired move takes the record over as it is (`JumpActDouki` 0x2235f0). Nothing takes the pay away either, but a full stock or a man who hurts himself.
  **The port's 84 comes from 2011** [read by sym-code]: `sub_821F22C0` makes a finisher's damage 3 times as big, a signature's 1.5 times. SYM has neither, so the factor in its rooms is 1: 84 becomes 28, near SYM's 22.
* **In the port** (told by sym-code; for m5, not run yet): core's 55568634 leaves 2011's factor of 3 out in both games' rooms. a708ce4d brings the part rule above: a blow takes from the part it lands on, a paired move from
  every part its record names, each its own amount (2011 gave the mean of a hit's parts to all four); the meter gets what the health loses.
  **The amounts stay 2011's**, and so do its factors for ability and difficulty and its 1.5 to 3 times for a dive from a height. Head / body / arms / legs, equal ability, NORMAL: 2011's Kane, act 5006, 0 / 4 / 10 / 0 = 14
  (SYM's 5006 18, SYM's Kane 22); grapples 4991 0 / 3 / 10 / 0 = 13, 4992 0 / 0 / 14 / 0 = 14; a hold that hurts four times, 21450, 4 x 2 = 8.
  Means over acts with the same number, 2011 / SYM: 4500s 12.3 / 11.6, 5000s 13.0 / 15.8, 5500s 11.5 / 11.9, 6000s 8.0 / 13.4.
* **A blow takes from one part only**, the one it lands on (`tbl_parts` 0x388230: one bit each; `SetDamage`'s callers in `Ateta`), so one number of its record, never the sum; a paired move takes all four (`Da`: 255).
* For comparison [d], over all move sets, at 100 %: grapples (out of a hold, from behind, on the ground) 1 to 20, middle 12; standing blows (slots 0x18 to 0x1E) to the head 1 to 12, middle 7, the body 1 to 10, middle 7, the arms 1 to 4, middle 3, the legs 1 to 12, middle 1.
  By blow (832 in slots 0x18, 0x19, 0x1B to 0x1E; 0x1A is a mere touch of 1), the part it takes most from: 5 to 12, half of them 5 to 9, middle 7. The commonest records (head / body / arms / legs):
  5 / 5 / 3 / 1, 7 / 7 / 2 / 1, 7 / 7 / 3 / 1, 9 / 0 / 0 / 0, 9 / 9 / 3 / 1. So the same punch takes 7 on the head and 2 on an arm.
* On top, one factor for the whole blow (`tbl_hosei` 0x39a330, 0x230ba8): the hitter's ability 1 to 5 against the other's, 100 % when equal, 50 % at the least, 200 % at the most.
* So one special pays, at speed 4 and 100 %: middle 14 / 17 / 23 / 35 points at 100 / 80 / 60 / 40; Kane 18 / 22 / 30 / 45, at 200 % (44 damage) 36 / 45 / 60 / 90: his never fills it alone.
  At 100 % none of the 282 does (30 damage pays 60 at 40); at 200 % 18 of them, and only at 40. (exe_m4 counted 84 for Kane's: 70 / 87 / 116 / 175.)
* Start 0, stock at most **2** (`InitData` 0x198e00, `SetRuleAndCharaInfoFirst` 0x2cf7b0).
* HCTP: speed 4, 5, 6, 7; max 100, 95, 90, 85, 80; x 2.5 in its 10 minute match; a taunt pays (its frame / 16) at marks in the motion.  SYM's rule 22 has no bonus.
  So SYM starts slower and gets faster with each one.
* **Use** (`Chk_SmackDown` 0x221cf0): stock 1 or more, the button, same area, nearer than 20 and the state the move needs (dazed, lying ...).  It costs 1.  Moves that need corner,
  ropes or the ring's middle don't come in rooms.  Reversed by a man with stock (`Chk_SmackDownKAeshi` 0x221b10): he pays 1 too.
  **Reversed, in full** [c] (26 Dec): asked are the other man's reversal (`Kaeshi`, kind 2) and then HIS stock: with none the special goes through. If he has one he loses 1, and the man whose special it was loses 1 as well
  (`Chk_SmackDown` answers yes either way, `Draw` 0x152ff4 takes it). No +0x22C, so no 600 wait. No difference for a computer man.
  2011's counterpart is `sub_82213AE8` (man, act, the reversal's act, ..; `sub_8221DD88` with kind 2, the same special cases 1103, 1056, 1007, 1154): no stock asked, nobody pays (its yes sets +28 of the move record, `sub_822DA8B8` hands that to `sub_822DA5A8`, which then leaves the price out). But for 809, the weapon snatched (`sub_822010A8`, `sub_82201278`): there the man pays [c, core].
  In the port: core's b0623c1a (`meter.cpp`), SYM's rooms only. Written, not built.
* **A grab at a man in the air** [c][d]: `NageKuuYarare`: he plays 660 and loses 8 from the body, at once; the grabber is paid as for a hit of 8. 2011 has it as `sub_822E1500`, with a record (0x82D9F228) whose four parts read as 0.
  In the port: a line `blow 660 0 8 0 0`, made from SYM's disc, puts the amounts in (core's b0623c1a, `lying.cpp`). Written, not built; the converter's line is still to come.
* **The computer** (`ChkSmackUse` 0x1f14d0, `IsSmackDownGoKakuritu` 0x1f1260), whenever it could be done: with 1 in stock 10 / 25 / 50 %, with 2 80 / 100 / 100 %, by the columns of A
  for the other man's health (`Level` 0x2302e0: 4/6 and more of all four parts left, 2/6 to 4/6, less); the wait after his last one: see G.
  In the port (`ComSpecials`, sym_rooms.cpp): the gate, the waits and the draw of G once an update; `sub_827FF630` (cpu_smart.cpp), where 2011's AI asks whether he has a finisher for a situation, gets the answer.  2011 asks there beside a fresh man too: it tests only his move and its price (its lists in com.pac, JUDESTRATEGY, put his place, his hands and the full meter beside it).  Its own start of a finisher (0x822DBCD0, 0x822DC188) has SYM's conditions and distances, 20 and 25, but from behind it takes a fresh man.  Dazed in 2011: act 3 or man +604 (0x821B6768).  A second question of its AI, only "is the meter full" (`sub_82801D60` -> `sub_822D04B8`), passed the answer by (`m6_furn2`: two finishers 453 apart); since 25 Dec `sub_822D04B8` itself says no until SYM's rule says yes.  The stock from hctp/meter.cpp.  A taunt's 6 goes
  through a and b too, so 4 at speed 4, paid in the step that starts it (0x22e2bc).  The rest of the use:  It is drawn again on every update his logic runs [c] (`CComIf::Action` 0x1eda60 -> `ComAction` 0x1f8020 -> 0x1f14d0), so soon yes.

**D. The finishing value of a hit** (`CCharExSetAtk` 0x17f080, once as an act starts; HCTP: `re_play_rules.md` 17.24) [c][d]
* The act's own value from `tblDefAtk` (B). Weapon swings 15110 to 15160, 15250, 15251, 15550 to 15554, 15560 to 15564 and 15730: **6**; 15261, 15271, 15281: **30**; 15555, 15565: 3.
  15121, 15131, 15141, 15252 have no record: what he had before stays (HCTP gives 15121 a record of its own, 14).
* **A weapon adds nothing backstage.** The step for it (three times the damage, 10 more, 31 at most; acts of `DQWeaponAct` 0x16c250, HCTP's list) asks **rule byte 0x1D** first (0x17f1ec).
  It is 0x80, so 0 and fixed, in rules 16 to 22, 40 and 60, and 1 in the ring's ordinary matches (weapons not allowed). HCTP's code has no such test: 16 there, 6 here.
  So a cover after a chair with four empty parts: 6 x 10 = 60 in 100 at the grab (HCTP always), with one empty part 24, with none 12 less the weakest part's health; then `ChkRank` as well.
  Story mode writes that byte itself (`MatchMake` 0x3403ec, `GameInit` 0x3719c4) [not read].
* A special (+0x22C is 600): 10 more, no cap, so 40 with the weapon's. The three moves in slots 0x73 to 0x75: 5 more, 31 at most (0x180768):
  his three favourites (record +0xEE, 0xF0, 0xF2: one from the front, one from behind or on the ground, one by the corner). No such slots in 2011: left out.
* Back to 0 as act 20 or 21 starts (0x1807bc). His own fall writes his own value (`Da` 0x15c344), no mark. `SmackDownedDown` says no when his last hitter is himself (0x16c730).
* Rule 60 only (byte 0x18 = 2): the value of a hit counts one and a half times on everybody but person 0 (0x231010).

**E. Grapples backstage: his own moves** [c]
* `Nage` 0x15fdf0, `DashNage` 0x161650, `DownNage` 0x1619b0 take the act from the man's own table (`GetWazaTbl` 0x2234d0) with the ring's rows: 0x0A + d the hold, 0x0F + d and 0x13 + d
  out of it, 0x1F + d and 0x24 + d from behind, 0x29 + d and 0x2E + d on a lying man; d = 0 is the whip (800), or pulls him up. No test of the match type, no throw for everybody.
* One change by place: a move for a lying man of the kind 6250 to 6299 (needs the ring's middle) becomes the pull-up when he isn't in the ring (0x161d78). Standing: none seen (HCTP: 4819).

**F. Grapples from behind: his own moves too, back finishers included** [c][d; nothing played]
* **Behind** = the grabber stands in the back half of the other man (`Zengo` 0x15fd20). Then `Nage` 0x15fdf0 (0x16121c) takes row 0x1F + d, or 0x24 + d if that man is dazed (`Glo` 0x16a050).
  d = 0 is the whip (800). No hold in between: the move plays at once. Running (`DashNage` 0x161650): row 0x5D, dazed 0x5E, no direction.
* **No swap by place.** On this path nothing asks for the stage, the match type or being out of the ring; there is no fixed move for everybody. The 141 records of the disc: 1128 slots, all filled, acts 5300 to 5608,
  none of 6250 to 6299, so the ring's-middle rule never comes up here.
* **Back finishers** (`Chk_SmackDown` 0x221cf0, branch 0x222808): acts 5300 to 5499 in slot 8 or 9. Asked: stock 1 or more, he walks or stands ready, same area, nearer than 20, the other man **dazed** and seen from behind. No test of the ring.
  29 of the 282 slots, 27 men, acts 5302 to 5422. Reversed as in C (903). What is refused in rooms is by the move's kind (ring's middle, corner, ropes), never by the side.
* **Reversed**: the reversal belonging to that move if it has one, else 903. The same as in the ring.
* **Walls and objects**: no test of free space before the move; a push out of a wall goes to the partner as well, in x and z (`SetLocTrn` 0x2cbfe0). As HCTP.
* **A man stuck to an object**: there is no such state in SYM's rooms. The leaning states with moves of their own in `Nage` need the arena: ring post 230 and barrier corner 240 (`CaseDash` 0x22b2e0 asks `IsArena`),
  ring apron 290 (surface 0xF5, only in arenas). So SYM has no pair act to put in place of the own move there.
* What does come before the own move, from the front and from behind alike: more than 4 apart in height = no grapple; the other man holds a weapon at the ready or walks with it (15020, 15030 to 15060) = 15490, the grabber takes the weapon away.
* Differences from HCTP: no weight test in `Nage` (HCTP's `GetMochiagaranAct`, from behind too), and not its extra scene from behind, dazed, for two people in outfit 3 (`ChkBraPanChar`).

**G. How often the computer asks itself for a special** (25 Dec; read in code unless marked; nothing played)
* **A new number in every update in which the special is possible.** `Action__6CComIf` 0x1eda60 -> `ComAction` 0x1f8020 (once per man and update) -> `NormalFightAction` 0x1f8bb0 -> `ChkSmackUse` 0x1f14d0 as its
  first question, also while an action runs -> `IsSmackDownGoKakuritu` 0x1f1260, which calls `rand()` (0x1f1334) and keeps nothing. No thinking interval, no approach, no command in between; a "no" is
  forgotten and the next update asks again. (Only at `ComLevel` 0 are there pauses in his thinking, 30 updates and more, 0x1f80e0.) The same in all callers: 0x1f8400, 0x1f8550, 0x1f8e20.
* **What limits it is the gate before the draw**: his +0x226 (0x1f1570). `Chk_SmackDown` 0x221cf0 clears it every update and sets it again (`Disp_SmackDown` 0x1389f0) only if the button would start a special in
  this very update: stock 1 or more, the man walks or stands ready, same place, nearer than 20 (running 25), and the other man in the state THIS man's move needs:
  dazed (`Glo` 0x16a050) for the standing ones, from the front or behind as the move is, or lying for the ground ones. The flying ones differ (10 to 40 away).
  **Beside a fresh, standing man it is never set: he doesn't draw at all, however long he stands there.** The exception is a running special (acts 3300 to 3499, 4550 to 4699), which asks for no daze; then both must face each other (0x1f1588).
* Outside the ring nothing is drawn when rule byte 0 is 1 (0x1f1388); the backstage types have 2, I QUIT 0, so rooms are free [d].
* So the 10 % is per update, on purpose or not. With the gate open without a break (computed):

| chance | mean | half of all | 90 % | 99 % |
|---|---|---|---|---|
| 10 % (1 in stock, other 4/6 and more) | 10 updates | 7 | 22 | 44 |
| 25 % | 4 | 3 | 9 | 17 |
| 50 % | 2 | 1 | 4 | 7 |
| 80 % (2 in stock) | 1.25 | 1 | 2 | 3 |

  So by the numbers a man who stays dazed within reach for a second is nearly always hit; the chance matters for short openings (end of a daze, a run past).
* **The wait** is asked AFTER the draw (0x1f1638): the draws go on during it and a "yes" is thrown away. `PlayTime` must be more than 750 past his mark +0x54. The mark is
  * set to creation + 750 at the start (0x1f1030), so **no special in the first 1500 updates** (30 s PAL) after he was made;
  * set to now by a "yes" (0x1f16bc), used or not;
  * pushed to now in every update in which his +0x22C is above 0 (`MotionAnalysis` 0x1ed5d0 -> 0x1f1558). That one is set to 600 when a special starts, stands still while its act plays (+0x230) and then counts down by 1 (`TransactionPre` 0x2246b0); being hurt clears it
    (`AddHp` 0x230b00; not by every kind of attack). So **the next one comes 1350 updates after the last one's act is OVER** (600 + 750, 27 s PAL), or 750 after he is next hurt, if that is sooner;
  * set to now by a ready-made sequence (`ChkCommand` 0x1f93a0). Those can hold a special of their own without this chance (command 90), but every row that starts one is for two men IN THE RING (place 0x200) [d].
* After a "yes" his other plans are dropped and he presses the button every other update for about 30 updates (`CComAction_SmackDown` 0x23e350, `g_ComThreadTbl` row 1) while both are in the same area. If the other gets out of the daze first, it is lost and the 750 run all the same.
  **Ours** (26 Dec, NB19): `Presses` in `sym_rooms.cpp` presses for him on 2011's way to a move, while the yes runs and the gate is open; the 750 begin with the yes. The gate asks for 1.7 of height too, the limit in both games
  (2011: `sub_822DC188`). Written, not built.

**H. Health, and the damage beside it** (25 Dec; [c] / [d] read, [w] worked out from it; nothing played)
* **A fresh man has 120 in each of the four parts (head, body, arms, legs), 480 in all** (`CCharHp` 0x22ffd0) [c]. There is **no personal bonus**: the signed byte per part it adds (match entry +0x0E to +0x11) is 0
  in every match from the menus (`ResetGameSelect` 0x2d00b0). Only the story writes it: `SetHP` 0x3701c0 takes a share, given by the script, off all four parts of one man. Which scripts do was not read.
* By match type [c][d]: **rule 22 (TIME LIMIT) 60 %: 72 a part, 288 in all**. (In the port the same 72 from m5 on, core's dc390a7d, not run yet; Slobber Knocker waits until that match is written for the rooms.) Rule 60 (Slobber Knocker): person 0 has 120, everybody else 80 a part (320), in the VIP Room (32) 180 (720). The rest, I QUIT too: 120.
* **2011 has 120 a part too** (`sub_821F45E8` writes it at +64 to +70, then 80 % or 60 % of it when byte +48 of its match rules is 1 or 2; what is left, +56, starts at that plus a value kept per person) [c].
* **Empty** = 0 or less (`ChkBui0` 0x230ab0). A part goes down to -100, and below 0 it comes back by 1 in 2 of 256 updates, up to 0; **above 0 nothing heals** (`ActionLink` 0x231100). There is no "worn" step for a single part:
  the steps are for all four together (`Level` sixths, `Level4` 80 / 66 / 41 %, `Level5` 76 / 63 / 51 / 38 %; an empty part counts below 0 there).
* **No loss of health puts a man down for good by itself.** It takes a marked cover, a tap or a knock-out, each drawn with P x k - W in 100: P = the last hit's finishing value (D), W = his weakest part (0 at least),
  k = 2 + 2n for the mark of a cover, 1 + n for tap and knock-out, n = empty parts (rule 60: k is 2 more). `ChkRank` must agree, and a knock-out also needs its draw to miss the 1 in 4 that doubles P instead (`ChkKo`).
  * Kane's special, P 22 + 10 = 32 [w]: no mark while his weakest part has 64 or more; below that 64 - W in 100; **with one empty part always** (4 x 32 = 128). Any special with P 25 or more (own 15, the middle) the same.
  * Weapon, P 6: only below 12 left in a part; one empty part 24 in 100, four 60. Grapples have P 0 to 18, middle 1; standing blows 0 to 3, middle 0.
* Damage as a share, equal ability, 120 / 480 [w] (rule 22: all shares 1.67 times as large):

| | damage | of one part | of the whole man |
|---|---|---|---|
| standing blow to the head or body, middle | 7 | 5.8 % | 1.5 % |
| grapple out of a hold / from behind / on the ground, middles | 14 / 12 / 10 | 11.7 / 10 / 8.3 % if all in one part | 2.9 / 2.5 / 2.1 % |
| weapon swing (one part) | 4 | 3.3 % | 0.8 % |
| special, act 5006 (head) | 18 | 15 % | 3.8 % |
| Kane's special (head 16, body 6) | 22 | 13.3 % and 5 % | 4.6 % |
| largest special | 30 | - | 6.3 % |
| (the port's, before the fix) | 84 | - | 17.5 % |

  So it takes 8 of Kane's specials on a fresh head, at equal ability, to empty it, but the 4th can already mark a cover (120 - 4 x 16 = 56, 8 in 100). At 200 %: 4, and the 2nd.

**What a switch per game must do** (names are proposals)

| place on core's side | for `game sym` |
|---|---|
| `HctpDownPicks`, ordinary down | cover 5 / 10 / 10 by the lying man's total health as above, for any number of men (rule 22: 5); strike 30, ground 20, pull up 30, the rest taunt or a new thought |
| `HctpDownPicks`, `sure` | big down, as HCTP; and after a finisher, for as long as he lies |
| `HctpHoldChosen` | stays on; off in I QUIT |
| `hctp/hold.cpp` `Ruled` | no for SYM; in its place no presses, one draw at the damage, else let go at the move's end |
| `cover.cpp` `Run` | "at the three" without asking for a press; "at the two" 2 in 256; `Begin`: 420 for a marked cover; the mark needs `ChkRank` (`RankAllows`, 25 Dec) |
| the meter | open it backstage; fill by C in SYM's numbers, stock 2 |

### 3.6 What a loose weapon rests on the floor by (25 Dec) [c][d]

`CWeaponReflect::ActionLink` 0x177620 (size 0x644), nearly line for line HCTP's 0x20e690. **The hit balls of the weapon's `WPON/PROP` row**, by weapon and state (`GetPontNum`
0x1749d0, `GetPontVert` 0x174990), each put through the matrix of the weapon's bone 0, so they turn with it.  Table 5: balls 1 and 2 go with `bone02` and `bone04`.

- **Smallest radius 3, in act 15160 (in the air) only**, for every weapon.  In 15170 (landing), 15000 (lying) and all others the row's own radius.
- **What the balls meet**: `PlaceStandard` 0x2c9c10, called per ball by `CReflectControl::Action` 0x2ca950.  Ball below y = 0: lifted so that it touches 0.  Then the solid
  objects, then the room's triangles.  The largest push per axis over all balls moves the weapon.  y is down, so "up" is a push below -0.01; it marks "landed" (+0x170).
- **Second stop**: `CCharGravity::ActionLink` 0x165d40 never lets the weapon's own place go below 0, and marks "landed" too.
- **End of the flight**: `CWeapon::Action` 0x175830: in 15160, "landed", or own place less than 0.5 above 0 -> act 15170, which plays the drop sound (`CWeapon::ExAction` 0x176e80).
- **Held**: the weapon has no balls of its own; they are added to the holder's, without the push up or down.
- **By weapon number in 0x177620**: 170 (cell door), 5 (table), 4 (chair, act 15010), 11 (ladder, own radii in 15010 / 1647 / 1648), 44, 32, 101 and 103.  32 and 170 skip the room, 101 and
  103 have no push up or down on balls 0 and 1.  **Foam hands, steel sheet and snowball are not named there**: they follow the plain rule.
- **Their rows**: nine foam hands (66-68, 97-99, 159-161) and the snowball (95): one ball (0,-1,0) radius 2, so 3 in the air.  Steel sheet 149: one ball (0,-3,0) radius 3.4, the lid's; the 3 changes nothing.
- **Snowball, elsewhere**: on release sideways speed x 2 and up/down speed x 0.1 (0x176e80); on landing act 15000 instead of 15170, so no drop sound, and
  `CSnowBallKiearu` 0x174190 puts it at x = z = 1000 (0x175830).  It never lies on the floor.
- **HCTP differs** in: table in act 15010 (y 5, radius 4; SYM y 5.5 and the row's 3.5), a ladder table for act 1646 that SYM lacks, and 35 where SYM has 44.

### 3.7 How a man and a solid thing are parted: the VIP Room's sofas (25 Dec) [c][d]

**In short: SYM's men do NOT stand in the backrest.** The balls lie in the middle of the sofa, 4.5 above the floor, not on the seat side.  (Corrected the same day:
the first version, and our converter, read a ball's z as depth.)

- **The balls go through the root bone's matrix** (`ActionLink__14CWeaponReflect` 0x177620: matrix 0 of the model's +0xB0), and that matrix holds the bone's own turn
  (`__ct__16CSD3MotionWeapon` 0x15a5d0 reads it from the model, `RotZYX`).  The root bones of 163, 164 and 165 are turned **90 degrees about x**; no other weapon model
  in the stage folders has a turned root bone.  So a ball's (x, y, z) stands at **(x, -z, y)** from the thing's place (y down), before the thing's yaw:

| thing | in PROP | really, from its place | the drawn model |
|---|---|---|---|
| 163 stool / lamp table | (0,0,3) r 3 | (0,-3,0) r 3 | x, z +-2.3, 11.9 high |
| 164 coffee table (place y -4.7) | (-+2.5,0,0) r 2.5 | the same | x +-7.5, z -4.0 .. 3.8 |
| 165 sofa | (-8.5 / 0 / 8.5, 0, 4.5) r 4.5 | (-8.5 / 0 / 8.5, -4.5, 0) r 4.5 | x +-12.5, z -4.2 (back) .. 4.0, 9 high |

  It fits: each ball of 163 and 165 rests on the floor, and the sofa's (-4.5 .. 4.5) are as deep as the sofa.  At y 0 `PlaceStandard` would lift the sofa by 4.5.
- **Who tests whom:** `CReflectControl::Action` 0x2ca950 calls `Han__8CReflect` 0x2cc2c0 for every pair once an update: every ball of the one against every ball of the other,
  distance in 3D, both radii added.
- **A man has six balls** (`ActionLink__8CReflect` 0x2cb4b0): five on his bones, r 2.5, 2.3, 2.5, 2 and 2, and one under his hips that stands on the floor: r 3, middle 3 up;
  while he walks (acts 70-77 or the flag 0x80 of +0x17D) r 4, middle 4 up, and the two of r 2 have r 0.  Running (acts 50, 51): r 3, the two of r 2 also 0.
  (`OneMode`, the story's free walk: no walking ball, and ball 1 has r 8.)
- **Where they touch** (level distance from the ball's middle, worked out): sofa 8.5 walking, 7.35 standing or running; stool 6.9 / 6.0; table 6.5 / 5.2.  The same from
  the front and from behind: a walking man is met 4.3 before the drawn back.
- **The push is soft:** a tenth of the overlap an update for each of the two (0.5 only `HicInTheGap`, which needs the arena).  Its way is from the man's place to the
  THING's place, not to the ball's middle.
- **The sofa slides.**  Letters `w t` set act -1 and nothing else (`MakeStgObj` 0x14cbe0), so none of the bits that stop a push (+0x178 0x20, +0x17A 0x40, +0x17B 1) is set, and
  its place +0xE0 takes its half and keeps it.  Its balls stop at the room's walls.
- **A loose weapon at rest pushes a piece too** [c] (26 Dec, asked by sym-rooms after m8_slide). `Action` 0x2ca950 leaves out a pair only if one of the two is switched off (+0x178 bit 0 clear) or has +0x17B bit 0;
  no act and no "is it asleep" is asked. A weapon nobody holds gets +0x17B bit 0 from +0x183 every update (0x177c24), and that is set only for the ones `MakeStgObj` makes with flag 2 (0x14d550) and for the thing a
  door motion hands over (0x2976b0). Act 15000 (0x1772b4), 15010 and 15170 set none of the stop bits of `SetCharHan` 0x2cc1f0 either. So a weapon lying under a sofa's end and the sofa part by a tenth of the overlap
  each, update by update, until they no longer touch, with nobody near: the sofa slides by itself for a second or two. **Ours does the same.**
  Ours differs in how far: the sofa's share is half, but 2011's own kendo stick (88) lies in act 15305, moved by 2011's physics, and doesn't give way, so the piece goes the whole way
  (m8_slide, updates 2290 to 2376: 5.5, the man 10 away; the stick lay still at (147.07, -393.28) and the sofa stopped 6.5 from it, just out of its reach. The slide before it, 3.8, is no proof: he touched the sofa's end in it). Since 26 Dec a weapon that is landing (15170) gives way like a lying one; the stick still doesn't.
- **How far he gets by holding on** (worked out, middle ball only): walking is 0.39 an update (0x22cea0), so 6.5 from the middle, still 2.3 before the back, the sofa moving off
  at 0.2.  Sofa held by a wall: 4.6, still outside.  Running is 0.75 (0x22b2e0): 3.4, so 0.8 into the back while it slides at 0.37; against a wall the push (0.6 at most) is less
  than his speed, so a run may go through.
- **No walls, no attribute bytes:** stage 32's 00999 is 16 triangles, the walls and the floor; there is no 11630 / 11640 / 11650.  Attribute bytes sit on triangles only, so the
  furniture has none: not a wall, not climbable, nothing to lean on.
- **A man lying down** is pushed the same way by each of his balls (about 7 from the sofa's middle for the hips' ball, 6.5 for the bones', at 2 above the floor), unless his act has one of the stop bits;
  held or in a move, his partner is moved along (`SetLocTrn` 0x2cbfe0).
- **A move in a gap too narrow for it** [c] (26 Dec, asked by sym-rooms after m9_slidewin2): SYM neither forbids the move nor puts anybody aside first. The bodies may overlap a piece for a moment,
  and every update each of a man's balls and the piece part by a tenth of the overlap each, the partner moved along; the room's walls hold both. It goes on while he lies there, so nobody stays in one unless
  both are held. Which acts leave a man unmoved is in the act's status word (`GetDefStsBit` 0x1538f0, run for every number 0-16999; put at +0x178 by `ExAction` 0x1563f0): +0x178 bit 5 for 100-189, 230-233, 240-243, 290-293,
  580-639, 1250-1299, 2400-2599, 2700-2999, 5650-5849, and 3500-3649 / 3800-3849 with variant 0; +0x17A bit 6 for 256, 257, 262 and 15430. Lying (441-490), the hold 800 and 10000-15019 (the throws) have none: pushed.
  The five balls on his bones (`ActionLink` 0x2cb4b0): head r 2.5, chest 2.3, hips 2.5 (2 along the bone), toes 2 (-0.8 along).
  **Ours until exe_m9:** one point, his place. In m9_slidewin2 at update 2515 that lay outside the sofa and his head, 8.5 off, in it: nothing pushed for 5 seconds. Since 26 Dec `Limbs` in `furniture.cpp` has the five balls
  for a man who lies, gets up, falls, is hit or is in a move with somebody. Worked out with that log's places: apart after about 25 updates, up to 85 with one of the two held. Written, not built.
  **Not through the wall** (`AtWalls`, Main's condition): what of a push would bring any of his six balls, or his partner's, deeper into a wall of the room is taken out of it; he slides along it. With no room
  either way neither moves and he stays in the piece until one can (SYM: the same, its walls put each ball out, `PlaceStandard` 0x2c9c10). Lines: "165_3: fighter 0's body is .. in it", "out of it after .. updates",
  "STILL .. in it after 90 updates", each with "inside the room" or "THROUGH THE WALL".
- **What the balls leave open** (m10_slidegap, update 1560, asked by sym-rooms): SYM has no ball on hands, elbows and knees (`ActionLink` 0x2cb4b0 sets the count 6 at 0x2cbfc4 and reads the bones +0x40, +0x44, +0x4c, +0x7c, +0x8c only). He lay past the end of 165_3 with his right
  forearm in it (196 of 241 updates, 4.1 deep at most; trunk and legs never: sym-rooms' measure); his hips' ball met the sofa's by 0.2 at most, head and toes not at all. So next to nothing pushed, as by SYM's rule. The same run showed his physics body put at his place, up to 20 beside him, on each update he was pushed in
  a throw (1343-1360): it goes the same step now. Written, not built.
- **The sixth ball is under his hips, not at his place** [c] (26 Dec, NB26): `ActionLink` 0x2cb708 takes x and z from the bone +0x40, only the height from his place (+0xE4). Ours had it at the place. In a swing, a blow or a throw 2011's man is up to
  30 off his place, so a sofa pushed at an empty spot, and his physics body jumped to the place and back on each update of it (m10_gaterows: 15110 at 2258, 3372 at 8323, 380 at 7202 to 7279; m9_slidewin2 the same; only the body, neither his place nor the
  drawn man). 358ab8f3 took that away for men thrown, lying or in a move. Now `MoveMan` keeps the body where it is for everybody, and `FootOf` (`furniture.cpp`) puts the ball under his hips when they are more than 3 off his place. Written, not built.
- **Thrown onto a sofa:** nothing carries him: no triangles, and I found no act and no check for 163-165 (class 99).  He passes over above about 11.5, sinks in while he falls and is pushed out sideways.  So
  he can be inside one for a moment.
- **The coffee table 164 (and 163, 165) is only pushed against** [c]: nothing throws a man onto it, nothing breaks or damages it, and its balls serve no blow.
  Throws and falls onto a weapon look for numbers 5, 6 and 11 only (`GetNearWeaponTbl` 0x1782d0; the computer's and the rules' table look-ups: 5).  Class 99 cannot be picked up
  (`WeaponPickUpOK` 0x220910).  Break: act 1607 comes from class 6 in act 15010, or from `CWeapon::Yarareta` 0x177570, which `CAtariControl::Action` 0x1692c0 calls for a list
  (+0x104) that I found nothing to fill.  A weapon that is not swung has a hit body of size 0 (`ActionLink__8CWpAtari` 0x177ed0) and is no target for a blow.
  The same balls do push other weapons and lying men, level only: nothing comes to rest on it.

**For the port:** turn the balls by the root bone before the yaw (`solid_line` in `build_room.py`: (x, y, z) -> (x, -z, y)); foot ball 4 while walking, 3 otherwise.  Putting him wholly outside
is ours: SYM is softer. Since 25 Dec the pieces slide as SYM's (`furniture.cpp`, 30_code.md 5a).  Read in the program and the models, not seen in a played SYM; the cure is a potential fix until played.
**Decided by the user, 26 Dec: three differences from SYM stay:** nobody sinks into a piece; a piece never shuts in a man or cuts off a gate; the coffee table's corners are solid (our five extra balls).

### 3.8 A man with a weapon: his buttons, the fall, a blow on him, the computer's throw (26 Dec, for core's 75224c91) [c][d]
- **Standing or walking armed** (`CaseWeaponFight` 0x22f910, press word +0x1ca, in this order): 0x10 Triangle runs (15070); 0x08 R1 puts it down or turns (`JumpFight`, 1608);
  **0x80 Square throws (15090)**; 0x40 Cross swings; **0x20 Circle is 15250**. HCTP throws with Circle, so the button differs, the throw doesn't. Way: the stick, else +0x3cc.
- **Running armed** (`CaseWeaponDash` 0x229da0): 0x10 stops (15020), 0x80 throws (15100), 0x40 swings (15110 / 15115).
- **The fall is 0.09 an update** (`ActionLink__12CCharGravityFv` 0x165d40): `Init` writes 0.08, but the first update writes 0.09 over it while +0x30 is 0. 0.98 along in the air, 0.8 on the floor. As HCTP.
- **A blow on a man who stands still armed** (act 15020 and no other, `WeaponFight` 0x16abe0): the part struck is charged, he plays 15500 on (drawn) and keeps the weapon (0x16426c). As HCTP.
- **The computer throws** by command 34/3 (0x2203, `CComAction_WPThrow` 0x23b300: presses 0x80 while he stands or walks armed). MOVES.PAC group COM4, all 43 tables alike, situation 0x100:
  **10 %** at the nearest distance (0x300) when the other is dazed on his feet (target 0x3200; the lying have rows before it), **40 %** at a man on a ladder (0x1a00). No row at a far man. At a badly downed one HCTP's
  computer throws every time; SYM's keeps it: action 9/0 (the swing, by its place in HCTP's rows) 40 to 70 %, else a step.  Another situation, 0x2101, is all "put it down" (34/1). What the codes 0x100 and 0x300 stand for is taken from the cover rows (3.5), not read again.
  **Ours** (26 Dec): `ComThrows` in `sym_rooms.cpp`, with the core's throw 15090: 10 and 40 %, nearer than 14, one draw as it comes to that and again after 150 updates [G]. Written, not built.
  **SYM's own rate, a known difference** [c]: no interval at all. Each time his last command is over (list +0x3c empty) he draws the next one, in that very update: `ComAction` 0x1f8020 -> `NormalFightAction` 0x1f8bb0 -> `ChkCommand` 0x1f9290
  -> `GetSituationToAction` -> `ExecuteCommand`. The throw is one row of that draw, so the time to the next one is the length of whatever else he drew. 2011's computer has other plans and no such list, so its draw can't be taken over;
  ours comes as soon as he is free again after an act of his, and after 150 updates if he only stands or walks. The chance of a draw is SYM's, how often he draws is not.
  In plain words: SYM's moment is known (read above); it is ours only because 2011's computer has no such moment to hang the draw on.

### 3.9 A run at a man who lies: no slide into the pin (28 Dec, for core, the user's point 21) [c][d]
**SYM has no running cover, and nothing that slides a runner into one. As HCTP (`re_play_rules.md` 17.39).** Read in code and data, not seen in a played SYM.
- **Circle in an own run** (`CaseDash` 0x22b2e0, at 0x22bbdc): `MakeNageType` 0x220710 notes the direction, then **always act 53**. No look at the target, his distance or his angle. Not while whipped (+0x23b)
  and not in the stopping part (act 50, +0xa8 = 2). The attack on the ropes and the corners is asked first, that is the only place where the ring differs; the rooms run the same code.
- **53 on a lying man does nothing**: `Ateta` 0x163550 (0x163b70) -> `DashNage` 0x161650, which leaves at once if `Down` 0x16a430 says he lies; also if he sits in the corner. No blow comes of it either. `DownNage` 0x1619b0,
  the only way to a ground hold or a cover, is called for act 234 alone, and 234 is started in one place, `CaseFight` 0x22e30c (standing or walking).
- **What it looks like** [d]: 53 is a low lunge by its own root motion, 50 frames (100 updates). The hips are 12 ahead of the start at frame 4 and 31 at frame 18, sinking from 9 up to 4; about 42 ahead at the end. So he does dive
  at or over the lying man, and gets up again without a cover. The hands are live in ticks 4 to 18. Perhaps this is what is remembered as a slide [guess].
- **What a runner has for a lying man**: Square = the low run, act 51; Cross in it = `DashDageki` 0x223960 with rows 0x5A / 0x5B of the move set (3930 to 3936, one man 3887). A strike, no cover follows.
- **The quickest cover out of a run**: Triangle, `JumpStop` 0x223580 = act 50 part 2, 5 frames (10 updates) on the spot, no root motion and no run speed (0.75 an update until then). Then down and Circle while standing: `DownNageOK` 0x16aed0
  wants a lying man in the same area, hips nearer than 22, 8 at most in height; no angle is asked. Act 234, its one ball (r 7) live in ticks 2 and 3; `DownNage` wants the heights at most 3 apart.
  A press during the run or the stop is noted in +0x220, but `CaseFight` doesn't read that: it is lost, he must press again.
- **Here he does glide a little**: the cover is 1004 or 1104 (which end of the man), key op 92 at frame 0 = `WazaStartPos` 0x154e30 types 10 and 11 -> `CMyRotTrn` 0x156c90: to a point 15 from the lying man's place on his long axis, **12 % of what is left
  in each update**, turning 0.2 rad an update, set exactly at update 22. If he lies on his face, 1050 / 1150 turn him over first. That is from standing, over 22 at the very most.
- **The computer** never covers out of a run. `CComAction_DashThrow` 0x23e8c0 gives up if the other lies. Its row for "he runs, the other lies" (COM4 row 61, 0x700; table 0 read): the running ground strike 60 / 40 / 30 %, else he **stops** (23/3,
  `CComAction_DashStop`) 40 / 60 / 70 %; a badly downed man (row 60, 0x706): always stops, and the standing row then covers (3.5 A). `CComAction_Fall` 0x23fa50 walks up, never runs.
- So a slide into the pin would be **ours**, a wish of the user's, not SYM's or HCTP's. If it is built, SYM's own numbers to borrow are the glide above and the 22 of `DownNageOK`.

## 4. The 50000 text (what stands where) [c]

`{id, sub, (x,y,z), (rx,ry,rz), act, letters}`, one per line, `;` ends the file.  Turns are degrees; only the y turn
is used.  `act` is the pose act of the object.

| letter | meaning |
|---|---|
| w | weapon |
| t | weapon that stays put (static) |
| m | model or gate |
| @ | not made in story scenes |
| a | not made in the story's free walking |
| h | not made with many men (`heavy`) |
| r g d e | flag bits 8, 0x20, 0x40, 0x80 (see `re_sym_vs_hctp.md`) |

Ids 97-99 appear only with unlock item 74, 159-161 only with item 80.
Gates get their behaviour only in a match (or, 157/158, in free walking).

## 5. Coordinates

* 1 unit = 10 cm; hip height of a standing man is 9.3 units.  y points DOWN (floors above 0 have minus
  values: the Boiler Room's start floor is y -32) [d].  The same as HCTP and as the arenas.
* Turn 0 looks to -z; positive y turn as in HCTP (`re_play_rules.md`) [c].
* Each room has its own origin; there is no offset table and no joined world.  Rooms never exist side by
  side in SYM.  **If the port joins them into one space it must choose its own offsets** (as our HCTP port
  does); nothing on the disc fixes them, because two sides of a doorway need not line up.
* `50100/10000.bin` (gimmick placements): 16 bytes head with the count, then 32 bytes each: x, y, z float,
  s16 id at +12, turns after it [c][d].

### Story places [d]

`SMDT/ADPT` in MISC.PAC lists 30 places the season scenes use in rooms 20, 22-29 and 33: a count, then 15 bytes
each: u32 number, s8 stage, s16 x, y, z, turn in degrees, one more.  Handy as safe floor points for tests; read
them from the disc (a dump is in `rules/data/ADPT.bin` of the work folder).

## 6. Motion bank framing (for anyone reading `50102.bin` or `MOT/*`)

The directory is HCTP's, the frame stream is not: a byte below 0x80 skips that many frames, else a record of
`(byte & 0x7f) * 2` bytes follows, padded to an even size.  Bone types are HCTP's WIDE table, also in
the stock banks.  `port/tools/sym_entrance.py` (`records_hw`, `strip_pad`) already reads this; HCTP's
`hctp_motion.records` does not [c][d].  In the directory key the LOW byte is the part (0 man, 1 door / object).

## 7. Counts and the gate graph, for splitting into worlds [d]

"Hit objects" = things with a model that react or move.  "Per man" emitters (sweat, mist, extinguisher: 3 to 16 a room) are left out:
they belong to the men, not the room.  Gates = door leaves, one line of 50000 each.  Weapons and solid furniture apart.

| stage | hit objects | gates | sum | emitters, markers, switches | weapons, furniture | onlookers |
|---|---|---|---|---|---|---|
| 20 Corridor | 3 | 9 | **12** | 4 | 8 | 7 |
| 22 Plaza | 9 (4 cars, 5 newspapers) | 3 | **12** | 8 | 4 | 0 |
| 23 Station | 3 (the train is one, but about ten models) | 1 | **4** | 0 | 3 | 0 |
| 24 Times Square | 11 (6 cars, 5 newspapers) | 2 | **13** | 11 | 3 | 0 |
| 25 The World | 9 | 1 | **10** | 0 | 5 | 22 |
| 26 Parking | 11 | 2 | **13** | 21 | 4 | 0 |
| 27 Stock Room | 4 | 1 | **5** | 19 | 2 | 0 |
| 28 Outside Corridor | 15 | 4 | **19** | 8 | 1 | 0 |
| 29 Boiler Room | 4 | 1 | **5** | 7 | 4 | 0 |
| 32 VIP Room | 0 | 1 | **1** | 0 | 6 | 0 |
| 33 Locker Room | 12 | 1 | **13** | 1 | 3 | 0 |
| 34 Winter Plaza | 5 | 3 | **8** | 21 (with snow) | 3 | 0 |
| 36 Winter Times Square | 7 | 2 | **9** | 22 (with snow) | 2 | 0 |
| 38 Plaza B | 0, and 3 vehicles | 0 | **0** | 4 | 4 | 0 |

A driving car shows one of up to three models by chance, each with a shadow: give it that many models, one object.

**Graph** (`<->` both ways, `->` one way):

* 20 Corridor <-> 33 Locker Room, 32 VIP Room, 28 Outside Corridor, 22 Plaza, and the arena (three gates)
* 28 Outside Corridor <-> 27 Stock Room, 29 Boiler Room, 26 Parking
* 22 Plaza <-> 26 Parking, 23 Station
* 23 Station -> 24 Times Square by **train**; 24 -> 23 by gate 140
* 24 Times Square <-> 25 The World
* 34 stands in for 22 and 36 for 24 in snow, same neighbours.  38 has none.

**Against the port's limits (10 rooms, 140 objects per world):** the eleven joined rooms together have 81 hit objects and 26 gates, 107.
So the objects would fit into **one** world; only the count of rooms is one too many.  With the 79 emitters, markers and switches counted too it is 186, so those must not be objects of the port.
The worlds of `PLAN.md` section 11 come to (hit objects + gates): Backstage 49 + 19 = 68, New York 46 + 18 = 64, Winter 38 + 18 = 56.

## 8. Not settled

* Who uses stage 21 and the text "SmackDown Preview" (menu code not traced).
