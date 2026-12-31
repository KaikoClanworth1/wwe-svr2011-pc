# SYM's cameras

Written 24 Dec 2026 by sym-camera. State of the code: in exe_s5, played once by the user (24 Dec).
They named one fault: at the Parking's gates the camera looks through the map (section 13). Nothing else of the cameras counts as passed.
Marks: [c] read in SYM's program, [d] disc data, [s] worked out by running the same rule on its own (`re/tools/sym_camera_sim.cpp`).
Distances are SYM's units (a man is about 20 high). "Down" is the angle of the middle of the picture.

## 1. Short answer

- SYM's match cameras have **no limit** on their distance, no walls and no camera areas [c].
- They go by the size the men have **in the picture**. Our first rule went by how far apart they stand on the floor.
- One man behind the other takes little room in the picture, so SYM stays near. Our first rule backed off as if they stood side by side.
- Two men side by side: SYM goes as far as our first rule did [s]. There it can show what lies outside the room too.
- Our first rule also looked down 11.25 degrees in every room. SYM's angle differs per room and changes on stairs.

## 2. Which camera a room has

| camera | rooms | point it turns round (room places x, y, z) [d] | looks down [s] |
|---|---|---|---|
| `CCamGame20` 0x171b30, turns | 120 Corridor | 0, 0, 0 (no 50004) | 11 |
| | 122, 134 Plaza | -150, -30, 500 | 6, on the upper level 10 |
| | 123 Station | 400, 0, 400 | 10 |
| | 124, 136 Times Square | -60, 0, 600 | 9 to 10 |
| | 125 The World | 0, 15, 500 | 11 to 12 |
| | 126 Parking | -350, 120, 500 | 19 to 20 |
| | 132 VIP Room | -7, 80, 600 | 16 to 17 |
| | 138 Plaza B | -80, 0, 631 | 9 to 10 |
| `CCamGame3` 0x170540, keeps its heading | 127 Stock Room, 128 Outside Corridor, 129 Boiler Room, 133 Locker Room | none | 20.3, always |

- y counts down. Points with a high y lie deep under the floor, which makes the camera there look down more.
- Except in the Corridor the point is far outside the room. The camera stands on the other side of the men and turns only a little.
- `IsRotCamera` 0x1727c0 chooses: stages 20, 22, 23, 24, 26, 34, 36, 38, and any stage with a 50004 point [c].

## 3. The turning camera, each update [c]

- **Place:** the eye is `distance` from the axis' point, straight back along the way it looks. That point is the 50004 point, lowered by
  0.2 x the distance of the farthest man from it.
- **Size:** each man's hips are a circle of radius 10 in the picture. Heights count double. One circle is laid round them all.
  It is at least 1.7 x the biggest man's own circle; 2.5 x with one man.
- **Distance:** size over 240 (of a picture 512 wide): farther by 0.1 % + 0.06 % for each unit over. Under 235: nearer by 0.1 % + 0.05 %
  for each unit under. Between them it holds still.
- **Tilt:** men more than 30 off the middle up or down: it tilts, eased by 0.12. This is what moves on stairs.
- **Turn:** men more than 20 off to the side: it turns by 0.012 for each 20, scaled by 250 / distance.
- **The swing:** with men far apart round the point, the near man counts more. The camera swings behind him, and both fit from close by.
- **Start of a room:** outside the men, 120 beyond them, 5 passes in each of the first 2 updates. In 126: 10 passes in the first 3.

## 4. The camera that keeps its heading, each update [c]

- **Way it looks:** 22.5 degrees down. All hardcore rules (16 to 22) have byte 0x11 set, which picks this over 16.9 degrees.
  It turns by the men's mean x from the room's zero point, at most +-9.2 degrees, eased by 0.03.
- **Framing:** a box round every man's head and toes. It moves until the box is 300 to 440 wide (of 512), at most 180 lines high (of 256).
  8 passes an update, 20 in the first two.
- **Easing:** 0.1 sideways, 0.125 up and back.
- **Heights:** it rises and sinks with the men, the angle stays. So the Boiler Room's stairs and gallery are seen at the same 20 degrees.

## 5. The picture

- `sceVu0ViewScreenMatrix(1536, 512 / 640, 0.54, 2048, 2080)`: 23.5 degrees across, 17.5 high. The picture of a match is 512 x 256 [c]:
  `GameMain` 0x182A90 gives `SetDisplayMode` 512 and 256 (HCTP's is 512 x 512). Across and high are as 4 to 3 only with these.
- The axis lies 32 lines under the picture's middle, so the middle looks 2.2 degrees higher than the axis. Our code adds that.
- 2011 shows 17.0 degrees high, so the men have the same size (3 % bigger). The 17 is read [C]: `sub_822F2A38` writes it to `*0x82E3CD4C` +80 after every backstage view.
  HCTP's notes had 23; no camera of ours was worked out from that. On a wide screen 2011 shows more at both sides than SYM did.

## 6. How far away it stands [s]

Distance from the eye to the men's middle, after they have stood still for 30 seconds.

| men apart | first rule, any way they stand | SYM, side by side | SYM, one behind the other (turning rooms; Station: aslant) | SYM, one behind the other (rooms that keep the heading) |
|---|---|---|---|---|
| 60 | 180 | 159 to 201 | 113 to 146 | 166 |
| 100 | 280 | 229 to 302 | 135 to 210 | 228 |
| 200 | 530 | 401 to 554 | 186 to 365 | 384 |
| 300 | 780 | 567 to 806 | 235 to 515 | 540 |

The high end of the fourth column is the Parking, whose point lies well to one side; without it the numbers are 116, 142, 232 and 320 at most.
Corridor, one man walking to the opposite side: the camera first backs off to about 800 from the middle of the ring, then swings behind the
other and comes in to 350. It swings only past about 160 degrees and only when they walked there; see section 15.

## 7. What keeps the outside out of the picture

- Not the camera. Models marked `w` (outer walls, ceilings) are hidden in play and come on only for move and fixed cameras [c].
- Walls are drawn from their front only, so a camera behind one sees in. What is seen from both sides, the disc says for each part (section 13).
- Small rooms do not let men stand far apart.
- `IsReflected` 0x170360 leaves out the referee (type 1), men who are out of the match, and men waiting on the apron. Two wrestlers in a
  hardcore match are both framed at any distance; there is no "too far away" in it [c]. This answers the open point in `re_sym_rooms.md`.
- **Who isn't shown isn't framed [c]:** the first thing `IsReflected` asks is bit 4 of the man's +0x178. A man aboard the train loses it: section 20.

## 8. Other cameras

| camera | when | in the port |
|---|---|---|
| move camera `CCamMot` | an act with camera channels 50 to 56, **in the ring only**: with `IsArena` 0x14ACE0 false `MakeCam(man, 1)` sets the mark and starts no camera [c] | backstage none seen in any log: the match camera goes on, as in SYM |
| fixed camera `CFixCamera` (50005) | a man reaches tick 4 of such an act inside the area (backstage every such act counts, in the ring 3 of 4) [c]; one of 1 to 3 places at random, zooms, `w` models on | written 24 Dec, not built: section 18 |
| `CCamOne` | the free walk outside a match | not in the port |
| gate | the exit act's own moving camera, one at random (section 12). "The picture stands still" was wrong | in exe_s5 |

## 9. In the port

- `src/sym/sym_camera.{h,cpp}`: the two cameras, no game code. `src/hctp/camera.cpp`, `UpdateSymCamera` (section 19): takes the men, steps once for each
  match update, sets the view. Only with `game sym`.
- `hctp.txt`, line `cam <room>`:

| key | meaning |
|---|---|
| `pivot=x,y,z` | the point it turns round. No `pivot`: the camera that keeps its heading |
| `zero=x,z` | the room's zero point, for the +-9.2 degrees. Missing: a world uses the room's middle; a single room stands turned |
| `dist=`, `k=` | not used in SYM rooms any more |

- **For the Mod Maker:** a new room needs one choice (turn or hold) and, for turning, one point. The point's height sets the angle; about
  500 behind the room and 0 to 120 under the floor covers all of SYM's own.

## 10. Not sure

- Whether SYM on a PS2 shows black with men far apart side by side. By its code it does; no picture of SYM was compared.
- During a 2011 move camera ours catches up at the end with the men's last places, SYM's runs along.
- 2011's far plane is not known. The Corridor can need about 870.

## 11. Test aid: two men on given places

Existing aids, no new code: `SVR2011_TEST_PLACE="0:<x>,<z>;1:<x>,<z>"`, `SVR2011_TEST_PLACE_ANY=0` (any match, once),
`SVR2011_TEST_PLACE_AT=<match frame>` (300 if not given), `SVR2011_TEST_HCTP_IDLE1=1` (keeps man 1 there). Man 0: no pad input.
Read in the code, not yet run in a SYM room. The height is always 0, so not for upper floors. Places are `hctp.txt`'s.

| test | room | `SVR2011_TEST_PLACE` | expected, settled [s] |
|---|---|---|---|
| C3, one behind the other, 200 | 138 | `0:95,-170;1:95,-370` | D 186, P 9.7 |
| C3, one behind the other, 140 | 124 (only about 150 deep) | `0:180,-335;1:180,-475` | D 157, P 9.7 |
| C4b, 200 along the ring | 120 | `0:25,-260;1:225,-260` | D 551, P 11.2 |
| C4, then the pad runs man 0 to the opposite side | 120 | `0:150,-228;1:100,-228` | D up first, then about 340 |

Do not put the men exactly opposite each other in the Corridor: the port starts its camera anew after such a jump, with their middle on
the turning point, and it looks 47 to 87 degrees down for over 20 seconds [s]. Walking there does not do this.

In play it should not come up: run from all 39 start and arrival places of the turning rooms (`mods_2`, 2 to 6 men), the camera starts right
every time; steepest 22.5 degrees (Parking, gate 128), Corridor at most 12.7 [s]. The men always come up in one close group.

## 12. Going through a gate, and arriving

**Leaving [c].** `MakeRopeAct` (0x17EA50) calls `MakeCam(man, 0)` (0x17E7E0) for every act 15900 to 15919. It starts **one of the
act's camera tracks at random** (`M/TAG.bin`, channels 50 to 56) as a `CCamMot` (0x16F450): two for most acts, six for 15906,
none for 15916.

- The tracks lie in the axes of the man at the gate. A key at act frame f with count n is reached over 2 (n + 1) updates: the eye
  straight, the turn by the shortest way.
- Zoom 2 from the first frame: 26.1 degrees high. 2011's match lens is 17.0, so `field` 53.2 for programs from HCTP's 4204321b on (50 = 0.2156 to each side); 71.7 for older ones.
- While it runs, the stage models with the letter `w` are drawn; the other men stand still and are not.
- **The Corridor's stairs** (15907) have two: beside the man, and from above, 47 to 52 degrees down.

**Arriving [c].** `SetAny` (0x13F0B0) makes a new match camera under black: a cut, no opening shot, in every room, 127 to 129 too.
A match starts the same way. The one exception: into the Station by train (act 15920), and out of it (15921). Not in the port.

**In the port.** `tools/sym/sym_shots.py` reads the tracks from the player's disc and gives the lines:

    doorpath <gate> <act frame> <eye x y z> <target x y z> <fov> <camera>
    behind <stage model> [<stage model> ..]

At most 0.15 units and 0.3 degrees off the track. The roll is left out (under 4 degrees, except one camera of 15906: 41).
`SVR2011_TEST_DOOR_CAMERA=<n>` always takes camera n. The match camera starts anew at "arrival: held" (`RestartSymCamera`), as SYM's does.

**What they see [s]** (`tools/sym/test/shots_void.py`; share of the picture with no model behind it):

- With the `w` models: 0 to 2 % at every gate of 120, 123, 126 to 129, 132 and 133; 4 % at 140.
- Without them: up to 100 % black (120, 122, 126, 128).
- Still empty with them, so on the disc too: 122 (gates 124: 34 % / 10 %, 136: 9 % / 32 %) and 125 (gate 141: 13 % / 8 %).

**The metal frame in 128** is part of stage model 1, letter `n`. SYM draws it in play, and its match camera has it low in the picture
in 6 of 7 places tried [s]. Not a fault.

## 13. Seen from the front only, or from both sides

**On the disc [c].** `CSkinModel::Draw` (0x120D90) reads a word at +0x24 of each material layer. Bit 2 set: the backs are not drawn.
Not set: drawn from both sides. The converter up to mods_6 guessed it from the texture instead (holes or soft edges: both sides).
That was wrong both ways, in nearly every room. The two faults the user saw in the Parking (126):

| what | disc | converter up to mods_6 | seen |
|---|---|---|---|
| lettering, grilles (models 31, 32: painted on the side walls) | front | both | match camera outside a side wall: they hang in the air, mirrored |
| walls round the gate (model 3, `n`: drawn in play too) | both | front | gate 128 (out of the Parking), camera 1, which stands behind that wall: the wall is gone, the camera looks through the map |

The fix is in the converter (each part's sides from that bit); the camera code and the `behind` / `doorpath` lines are right.
**Potential fix** (91ba2292): converted offline for all 14 rooms, in no set yet, not played.

**Every gate camera looked through [s]** (`test/shots_look.py`, `test/room_view.py`: 62 cameras of symworld and symcity at start, middle and
fade, with the disc's sides). Not checked: symwinter's own copies, door leaves, cars, objects.

- No camera is inside a wall (within 6 units of one, that is). One comes near: from the Outside Corridor to the Parking (gate 126), camera 0, a wall in 10 % of the picture.
- The man going is hidden for part of the way behind a door frame or a wall at 119, 125, 127, 129, 130, 132, 133, 139, 140. So on the disc.
- Empty (black sky or nothing), so on the disc too: 124 out of the Plaza up to 64 %, 136 up to 39 %, 141 up to 28 %, 135 12 %, 140 11 %.
  These replace the smaller numbers in section 12, which counted backs of walls as seen.

**The match camera [s]** (`test/sight_lines.py`: men on a grid, the camera 120 to 450 away, straight on and 20 degrees to each side; 134 and
136 not run, they are 122 and 124 again). About 16,600 lines from camera to man: 50 more are clear (126), 8 are newly blocked (128: 5, a
cart; 122: 3, `eki01`). The four rooms that keep their heading are taken as seen from +z.
Large parts drawn in play that now show from both sides: 122 / 134 / 138 `eki01`, 123 `kanban_2`, 124 / 136 sky, street, `yoko01`, `ent07`, `kan01`,
126 `wall05` / `wall06`, 129 two pipes. Only `eki01` ever stands before a man.

**Size.** symworld 555 to 577 meshes, 84,800 to 55,700 vertices, arena.pac 13.3 to 12.8 MB; symcity 14.9 to 14.2; symwinter 14.9 to 14.2. The
see-through layers keep their order in all of them.

**Picture 3 of that game** (nearly black) fits the one pause inside a gate (128, camera 1, the fade at 0.16: brightened six times it is a
stone-coloured surface). Likely, not shown: the test below settles it.

**Tests, with the converter's change in the set**

| test | right |
|---|---|
| 126, men at one side wall, then at the other | no lettering or grille seen from behind; both there from inside |
| gate 128, `SVR2011_TEST_DOOR_CAMERA=1`, picture at act frame 34 | stone wall round the white door frame, no ceiling or pipes beside it |
| the same with a pause at update 146 (`SVR2011_TEST_SYM_PAUSE=146`) | the pause screen shows that picture, dark |
| gates 126, 127, 139 of 128 and 123 of 126, both cameras | walls whole |
| 120, 122, 124, 127, 129: a fight in the room | nothing missing that was there before; nothing new before the match camera |

## 14. The map board in the Station (123)

**Decided 24 Dec: stays as SYM's rule gives it** (Main, after the user's answer on the Corridor). Not open.

Test s6_trainside (exe_s6, mods_7): with the men at (95, -348) and (84, -378), on the platform's edge, the "Manhattan Bus" board covers the whole picture.
**By SYM's own rule it does so there too:** the same rule run on its own puts the eye at (161, -29, -293) [s], 4 units behind the
board (x 157 to 158, z -302 to -282, 31 high) [d]. It is part of stage model 0 (`annai`, `huti`), letter `n` alone, so always drawn; its sides
are the same as before section 13's change. SYM's camera avoids no walls, and its near plane in a match is 1 (`GameMain` 0x1829C0) [c].
It is a rare spot: 1 of 500 random placings of two men has more than half the picture covered from close by [s]. Left as it is. No picture of SYM on a PS2 was compared.

## 15. The Corridor (120) from far outside

**Decided 24 Dec by the user: "Keep it SYM"** (asked by Main, passed on by SYM Main). No limit on the distance, nothing added. Not open; a merge with HCTP must
not bring HCTP's 450 (`kFarthest`) or a `dist=` limit into rooms with `game sym`.

Test s7_weapons (exe_s7, mods_7): the player still at (246, -466), the other man near (145, -245); for 55 seconds the whole ring is seen as a drum in
the black. **SYM's own rule gives the same** [s]: eye 725 from the ring's middle, and it stays there for good (run for 180 seconds). Whether the
men started there or walked there makes no difference to this pair (738).

| angle between the two men, seen from the ring's middle | 30 | 60 | 90 | 120 | 140 | 160 | 170 | 179 |
|---|---|---|---|---|---|---|---|---|
| eye from the middle, a minute after one walked there | 412 | 587 | 724 | 805 | 772 | 674 | 441 | 350 |
| the same, the match (or the room) starts with them there | 412 | 588 | 729 | 825 | 862 | 877 | 881 | 886 |

- (men 155 from the middle; the floor's outer edge is about 200.) The camera stands between them, outside; both are equally far, so nothing pulls it round.
- `CCamGame20::Action` (0x171B30) was read again for this, line by line: no greatest distance, no test for stage 20. It collects the men's smallest and
  largest x and z and never uses them [c].
- Seen again on exe_m4 (m4_tour1i, aid: opponent held), men 177 apart: eye 505 from the men; 152 apart: 428. The same rule run on its own with the men still at
  those places settles at 513 and 433 [s], the men's circle at 235 to 240 in both. So 152 apart is already enough for the black.
- The near walls are not drawn from behind, so what is left is the ring in the black. Left as it is; no picture of SYM on a PS2 was compared.

## 16. The train's two cameras, and no pause at a gate

**The train [c].** `CTrainCamMot` 0x16FC60, one camera each, in the stage's axes, 654 updates, 49.8 degrees high.

| act | when | what it shows [s] |
|---|---|---|
| 15921 | out: from update 60 after it leaves with a player aboard; black over 54 updates from 658; pads off | from the platform along the track, turning after the train |
| 15920 | in, by gate 140: from the arrival, the men inside the incoming train, drawn from update 360 | from one place on the platform, turning from the tunnel to the stop |

`sym_shots.train_lines` reads both as `doorpath 15921 ..` and `doorpath 15920 ..`. Offline neither looks through a hole (2 % empty at most). Way out:
code written, not built, in no set. Way in: only the lines.

**No pause [c].** `CMoveStage` sets `padstop` 1000, an arrival 30, and the pause menu is asked for only at 0. So a gate can't be paused in SYM, as in HCTP.

## 17. What is open (24 Dec, evening)

| what | state | needs |
|---|---|---|
| match camera, numbers from a game | seen: 120 (9 to 12 down), 123 (9 to 11), 126 (21 to 22), 128 (20.3); expected 11, 10, 20, 20.3 | 122, 124, 125, 127, 129, 132, 133, 134, 136, 138: 30 s of fight each with the update log |
| angle from the point's height | 126 fits; 125 (11 to 12), 132 (16 to 17) not seen | the same games |
| stairs and upper floors | not shown anywhere | C5: 122 upper gate, 129 gallery to floor, 125 stage, 126 upper level |
| far apart; the stick; a move's end | not shown | C3, C4, C7, C8 |
| gate cameras, symworld | 14 of 38 came up in a game, no picture of each; gates 129 and 131 never | each with `SVR2011_TEST_DOOR_CAMERA` |
| gate cameras, symcity | 5 of 18; gates 125, 135, 136, 141 never | the same |
| gate cameras, symwinter | 0 of 18; only 134's and 136's own can differ from symcity's | gates 120, 124, 136 of 134; 125, 140 of 136 |
| Parking, looking through the map | potential fix, in mods_7 and mods_8, not shown | section 13's tests |
| 126 settles longer: `slow=1` | in the trial merge (sym-merge-hctp) and in the converter, not built | a set and a build |
| the train's cameras | section 16 | code, converter, a test |
| fixed cameras (50005): 12 of 14 rooms (not 123, 138) | written, not built (section 18) | sym-code's connecting lines, `fixcam` lines in a set, a big move in an area of each room |
| a waiting man's shadow at a gate | may still be drawn | a picture |
| SYM on a PS2 beside ours | never compared | pictures of the real game |

## 18. The fixed cameras (`fixcam`)

**The sign [c].** An act with camera tracks 50 to 56. Not finishers alone: SYM marks 672 acts of its big move bank (1004 to 6417: nearly all of
4500 to 6200) and 84 of the bank for two and more (double teams). An earlier note here named only the second bank.
2011's moves kept those tracks: 988 of its 5016 motions have them. Of 280 acts SYM marks and 2011 has too, 245 are marked in 2011. So the port asks
2011's own bank (`HasKey(act, x, 50..56)`); a move only 2011 has counts by the same rule, a ported one if its tracks came with it.
**Not the holds:** 2011's standing holds 100 to 103 have a track too (x 30 to 32). SYM has none of these acts, and its lowest marked one is 1004. On exe_m4 three
of the six shots in a logged match were such holds (`m4_tour2a`). Left out since; written, not played.

**A car before the men is SYM's [c].** `Camera` 0x172FC0 and `Init` 0x172C40 look at nothing but the men and the area's eyes: no test for what stands between, no other eye
tried. In the Plaza (122) area 5's eyes look along the street, and a car of SYM's traffic brakes for men on the strip before it, so it can stand in the line for as
long as they do. Seen in `m4_tour2a`, two shots 3 seconds apart. Left as it is.

**When [c]** (`MakeRopeAct` 0x17EA50, `IsInChar` 0x172E10). At tick 4 of the act, of the one who does it, nearer than the radius to an area's middle
(heights count). Not with six men or more; not while another PLAYER is there who has no part in it; not for a paired act without its partner.
The two rule flags it asks for (+4, +0xD) are 0 in all match types that go backstage. A menu setting (`g_common+0x254F1`) can switch them off in SYM; it is
not in the port.

**The picture [c]** (`Camera` 0x172FC0). The eye stands still, one of the area's places at random (the last one is drawn again once). It looks straight at the
middle of everyone in the move. The lens starts at 665.6 (38.9 degrees high, the match cameras have 17.5) and goes in by 0.9 % an update while the
men's circle is under 230, out by 1.5 % over 245; no limit. Close together the circle counts 1.3 to 1.7 of one man's. It ends when his act changes.

**In the port:** `src/sym/fix_camera.cpp` (when), `FixCam` in `src/sym/sym_camera.cpp` (the picture), `FixedShot` in `src/hctp/doorscene.cpp` (the view and
the `w` models). Where the lens would be closer than 2011's, the eye goes nearer instead, as for gates: a closer lens burns the men white.
Log: `sym: fixed camera: act ..`, `.. over: ..`.

| `fixcam` | |
|---|---|
| x y z radius | the area, our places |
| x y z, one to three times | the eyes |

`sym_shots.fixed_lines` reads them from the disc: 72 areas in 12 rooms. **Offline [s]** (`test/fixed_look.py`): no eye stands in or against anything.

**Look at in a game:** a move near a wall; the match camera's return; a replay after such a move (the shot must not stay on); three men with two players
(no shot); a gate taken while a shot is on.

## 19. Online: what play reads of the camera (24 Dec; by reading, nothing run online)

**Play reads it in two places.**
1. The stick. 2011's camera manager (`*0x82E3CD4C`) sets its +696 to the heading of the view just built (`sub_82398678`, called by its update
   `sub_82398AB8`; not while its +704 is set, which I did not see happen in a match). `sub_8221CDF0` turns the stick by it, cut to eight ways; some 20 more functions
   read it, the CPU's among them. So EVERY view we build reaches the stick, a fixed camera's and the keeping camera's too, with or without `StickYaw`. (An
   earlier remark, that 2011 never writes +696, holds only for the follow camera's own function.)
2. The referee stands by the view (report b25b2c). Whether a room's match has one was not looked at.

**SYM keeps the two apart [c].** `GetTransDir` 0x22CDC0 adds `g_cam20_y`, and only the turning camera writes that (`MakeCamMat` 0x1719A0), only in rooms with a
turning camera (`IsRotCamera` 0x1727C0). A fixed camera, a gate's or the keeping camera's 9 degrees never touch the stick.
Its order in one update (`CObjControl::Action` 0x12C100, lists 0 to 9): pads read, men (3), weapons (4), match camera (5), fixed camera (6). So the camera goes by where
the men have just come to, and the next update's stick by that. Under a fixed camera the match camera goes on stepping; for a gate and the train's trips it is deleted
(`StopCamGame` 0x171290) and made anew at the arrival, the heading standing meanwhile. Ours has to do the same: a step at the end of the room's update.

**What our cameras are made of**

| Camera | From | Local things that get in |
|---|---|---|
| turning | the men's hips, the match's frames, the room's line, its own last state | runs when a VIEW is built, not in the match's step; the men's points keep a memory counted in views (`g_cam.men`, `after`) |
| keeping | the same, and heads and toes | the same; heads and toes are bones: whether they are always this step's was not traced. It need not turn the stick |
| gates, trips | the gate's lines and its update count | held frames (`online-doors-cameras.md`), the gate camera's draw from `RoomRand` |
| fixed | hips, act, tick, the room's lines | it asked each man's port, which is each PC's own: one PC could show a shot and the other not. And it drew from `RoomRand`, so that all later draws would differ. Both put right (`ComputerMan`, a row of its own), not built |

No clock, frame time, pad or option was found in any of them. A held frame steps the match cameras by 0, as the match's frames stand.

**Numbers.** sin, cos, atan2, hypot, atan, remainder come from each system's library, and a processor may join a multiplication and an addition. Tried on this PC [s], two men
walking 10 minutes, the turning camera built with and without that joining: 479 of 36000 headings unequal, by at most 0.00002 degrees, the stick's way never.
One step too many on one side: 0.04 degrees, gone after 49 updates. So differences don't grow, but they are there, and a step check on exact values or
a heading right at a limit would show them. They need the shared functions and no joining.

**What makes it safe**
1. `MatchCam::Step` runs in the match's step, once a step, from the men's hips and the room alone; the view only shows what it left.
   The men's points for it without the memory counted in views.
2. The stick's heading is a value of its own, as `g_cam20_y`: the turning camera's `heading`, in the other rooms straight ahead (-z). It goes into +696 right after
   `sub_82398678` has run, for all shots alike. That also gives SYM's stick under a fixed camera.
3. The whole view stays equal on both sides too as long as the referee, or anything else, reads it. Shots go by match steps.
4. The shared functions and `-ffp-contract=off` for `src/sym` and `src/hctp`.
5. Heading, distance and the shot that is on go into the step check.

**Written (25 Dec), not built, not played.** `UpdateSymCamera` (`src/hctp/camera.cpp`), called last in SYM's `Update` of a room, before the fixed cameras:
- One `MatchCam` step for each update of the match, under a fixed camera too, none during a gate's scene; anew at an arrival, at the bell and at a room's load.
  In the train's trips it steps on where SYM has none: the pads are stopped, the trip has the picture, and it starts anew at the trip's end.
- It sets `g_stick_way`: the heading and half a turn where the camera turns, straight ahead in every other SYM room. `StraightStick` (core) puts that into +696.
- The men's points: the body; for a man just placed, the place and what his hips were off it (`HeldAtPlace`, `SymHips`). Nothing in it is counted in views.
- A picture (`SymPicture`) changes nothing. It is built after the men have moved and before the room's update, so it takes a copy one step on, with the men as drawn.
  Before the bell and under an arrival's black, when there is no camera yet, it shows one settled on the spot.
- Step check: heading, pitch and distance of the turning camera (`SumSymCamera`). The keeping camera is left out: play reads nothing of it, and heads and toes are
  bones, not traced to be equal.
- Tried outside the game [s]: 6000 updates, once with one picture an update and once with 0, 1 or 2 updates a picture: the kept camera and every picture equal.

A room's match has no referee (`BackstageNormalRules` sets the rule's +33 to 0; story mode, offline, keeps one). `-ffp-contract=off` comes with main (4120e019).
In a slow picture with two updates the bodies are one picture old (core): offline only.

**Found on the way, offline too:** the match cameras count by the match's frames, and those stand once the match is decided while the men move on: the camera would
have stopped following. `sym-camera-after-bell.patch` (notes folder), not built.

## 20. A man who rides the train away alone (Station, 123)

**SYM leaves him out of the picture [c].** `CTrainGimmick::MyAction` (0x2935b0), state 5, calls `CTrainMove::SetDispFlag(false)` (0x29a070) once 60 updates have gone by
since the train left; it clears bit 4 of +0x178 of every man inside. `IsReflected` (0x170360) counts nobody without that bit, and both match cameras ask it for each man.
At update 360 of the next train's way in (state 0) `SetDispFlag(true)` sets it again. In between the camera frames whoever is left in the room, one man as 2.5 circles.
It isn't started anew for either: it goes on from where it stands. The first 60 updates it still follows him.
Besides the train only the constructors and `DispOff` (`ActionLink` 0x13D2F0) write that bit. That one is no event of an act: `CGameSetup` hangs it on Plaza B's bike as the match is set up,
and it hides the bike for the first 3 updates.

**Ours did not (NB18, exe_m7, `m7_station2`):** it kept the middle of both, 1157 to 1674 away on six rides of six, and began anew as his place jumped from one end of the track to the other.
Now (`camera.cpp`: `RodeOff`, `AnyLeft`, `SymHips`): who is on the train and not drawn is left out, by the train's own times. The camera begins anew only if ALL men counted before and
now were put more than 30 away, not when one goes or comes back. HCTP's rooms: untouched (`OnTrain` is false there, the rest is SYM's own path).
**Ours, SYM's case not wanted:** if everybody rides off (computer against computer) SYM's rule has no man to go by and would run up to its turning point; ours stays where it is.

**The first ride of that log run again outside the game [s]:** at most 200 from our man instead of 806; about 128 while he is alone. As the rider drops out it comes in quickly (first update 33),
as SYM's rule does with one man; back at 360 it goes out smoothly. Syntax checked, not built, not played.

**At an ordinary gate this can't happen [c]:** in SYM everybody goes when one goes, and its match camera is taken away for the scene (`StopCamGame`). Ours is the same: no step
during a gate's scene, anew at the arrival. The computer's man can't be in another room alone.

## 21. The black strip at the VIP Room's side wall (132)

**SYM's own, nothing to change.** Test NB17 (exe_m8, mods_10f): men at (135.8, -391.3) and (162.9, -407.6), a black strip 160 to 228 of 1920 points wide at the left.

- **The camera's place:** the game's eye was (154.1, -48.0, -279.3). SYM's rule run on its own for these two men gives (153.5, -48.9, -279.3); when they
  walk there from four other places x is 148 to 150, z -279 to -281 [s]. All look 16.4 to 16.8 down, 118 to 120 away.
- **The black is a part of the room [d]:** stage model 1 (letter `n`, always drawn) has faces with the texture `kuro` ("black", every point 0, 0, 0, solid)
  from the side wall's end at x 170.5 to 187, z -381.7, floor to top, front towards the camera; more lie on top of the walls. They cover what is behind the wall.
- **How wide:** drawn from the disc's models at the game's eye (`test/room_view.py`): the same strip, about 8 to 12 % of a 16 to 10 picture. In SYM's
  4 to 3 picture about 2 to 6 %: 2011 shows more at both sides (section 5). No picture of SYM on a PS2 was compared.

## 22. A passing car before the match camera (Plaza, 122)

**SYM's own, nothing to change.** Test m10_worn122 (exe_m10, mods_10), second count picture: a car of the lane nearest the pavement fills the picture during a cover.

- **Where SYM's camera stands:** on the street. The point it turns round lies behind the buildings, the eye on the other side of the men. For the cover's men
  at (161, -313) and (153, -306) the rule run on its own gives an eye at x 127 to 129, z -222 to -224, 13 to 15 above the pavement, 91 to 93 from them,
  6 down [s]. The match box of the run has x 131, z -226 for the match's end (its height there, 45, is not that of the picture and was not looked into).
  This match's `sym camera` lines were lost (the update log starts again with each match); the men's and the kerb's place in the clear picture fit 13 to 15 above.
- **No camera for a cover [c]:** SYM's match has the game, move and fixed cameras of sections 2 and 8, none for a cover. 2011's own is not used here.
- **The lanes [d]:** z -280, -237, -157 and -79. So the two nearest the pavement (417, 419) run between the eye and the men; 419's cars pass about 4 before the lens.
- **What SYM does about it: nothing [c].** `CCarParam::FrameActive` 0x2985d0 drives the car by its marker and the strip before it alone (it brakes for who stands
  on the road, not for men on the pavement). The camera is asked once, `FrustumTestSphere`: a car outside the picture is not drawn, one inside always is,
  however near. `FrameShowStage` 0x298b70 has no more tests. `CCamGame20::Action` 0x171B30 looks at the men only.
- No picture of SYM on a PS2 was compared.

## 23. A man on the bike or in a car, the other left behind (Plaza B, 138)

**SYM has no rule of its own for a rider [c].** It frames both men as if they stood there, with no limit on the distance:
- `CCamGame20::Action` (0x171B30) reads each man's hips and `IsReflected` (0x170360), no act number, no vehicle. Nor does `IsReflected`.
- `CBike::Operate` (0x37cc20) and `CBikeTire` (0x37db00) call no camera. Bit 4 of +0x178, which would leave him out of the picture (section 20), is not touched by them.
- The riding acts 1900 to 1917 of the disc have the man's part and the vehicle's, no camera track (50 to 56): neither a move camera nor a fixed one can start from them.

**The same ride [s]** (`m11_bike138`, exe_m11): both men's logged places through `sym_camera.cpp` alone, the rider's hips taken as 10 above his logged place.

| update | men apart | the rule alone: away | the game: away |
|---|---|---|---|
| 1100 | 34 | 134 | 135 |
| 1300 | 96 | 150 | 143 |
| 1500 | 213 | 409 | 394 |
| 1600 | 278 | 469 | 458 |
| 1900 | 258 | 457 | 450 |

(Men apart as reckoned here; the game's own line says 272 at 1600.) The rider is small because he is about 590 from the eye, the other man near it. In that run the other man was held in one place;
one who comes after him brings the camera in again. No picture of SYM was compared.

## 24. The arena's stage: gates, places and cameras (26 Dec, for backstage access from ring matches)

Read from the program [c] and the disc [d], sums with the rules [s]. Nothing seen in play. The match rules for it: `re_sym_world.md` 2.8; all gates: 2.1 to 2.7 there.

**The stage is a part of every arena, not a room [d].** It is in the same entry as the ring (`BG.PAC` STG 0000 to 0017). Their light text 50003 names its areas: ramp (x -19 to 19, z 110 to 240),
"on the stage", "beside the stage" (left and right). No gate and no loading lies between ring and stage. All 18 arenas of the menu have ramp, stage and three gates; entry 19 has a stage but no gate and is not
in the menu. Entry 31 is an open-air stage for story scenes, also without gates. A "STAGE" area to go to isn't in SYM: its gate from the Corridor puts the men on the arena's stage.
- **Floor:** ramp from y -1.5 (z 105) to -12 (z 245); the stage is -12 in all, to z 313 to 350. Beside it is the arena's floor.
- **'Tron:** the program makes up to three screens for an arena from its entries 800 (`CTitanGameDisp`), 803 and one more (`CTitanPMovieDisp`). By the names: the running picture and the entrance film [l].

**The gates in the arena [d]** (SYM's places, y down, ring's middle 0, 0; at turn 0 one leaves towards +z):

| gate | arenas (entry) | place | turn | leads to |
|---|---|---|---|---|
| 115 | 0 SmackDown, 5, 6: z 295; 1 Raw, 2 HeAT: 302; 7, 15, 16: 300; 14: 290; 11: 319.5 | 0, -12, z | 0 | Corridor 118 |
| 116 | 3, 4, 9, 12, 13: z 290; 17: 302; 10: 305 | 0, -12, z | 0 (10: -10) | Corridor 118 |
| 122 | 8 | 0, -12, 290 | 0 | Corridor 118 |
| 117 | all | -120, 0, 250 (11: -155) | -62 to -80 | Corridor 142 |
| 134 | all | 120, 0, 250 (11: 155) | 62 to 80 | Corridor 143 |

Entries: 3 Armageddon, 4 Summer Slam, 5 Unforgiven, 6 No Mercy, 7 Survivor Series, 8 Vengeance A, 9 Royal Rumble, 10 No Way Out, 11 WrestleMania X8, 12 Backlash, 13 Judgment Day, 14 King of the Ring,
15 Rebellion, 16 Insurrextion, 17 Vengeance B.

**Where they come out [s]** (`SetAny`: gate + turn x (offx, offz - 33)). First two men; all in stance, each turned to his opponent, not to the room:

| arriving at | man 1 | man 2 |
|---|---|---|
| Corridor 118 (0, 0, -130) | -9, -155 | 9, -155 |
| Corridor 142 (112, 0, -76), turn -55 | 127.3, -97.7 | 137.6, -83.0 |
| Corridor 143 (-112, 0, -76), turn 55 | -137.6, -83.0 | -127.3, -97.7 |
| stage 115 (z 295) | -9, 270 | 9, 270 |
| side 117 (turn -75) | -98.2, 234.8 | -93.5, 252.2 |
| side 134 (turn 78) | 93.7, 253.6 | 97.4, 236.0 |

**The cameras**
- **Match [c]:** an arena has `CCamGame3`, the camera that keeps its heading (section 4). No arena is in `IsRotCamera` and none has a 50004 point. No other match camera for ramp or stage: it looks from the ring's side
  up the ramp (+z), 22.5 degrees down in the hardcore types, and goes along with the men.
  Run alone [s]: two men just come out at 115: eye (-1, -49, 197), about 73 before them. On the ramp at z 175: eye (-1, -43, 102). Come out at 117: eye (-82, -47, 144), turned 8 degrees.
- **Arriving [c]:** a new match camera under black, no opening shot, at both ends (section 12). In the Corridor at 118: eye (0, -32, -252), looking towards the gate behind them [s].
- **Leaving [c][d]:** the exit act's own moving cameras, one of them at random, zoom 2, as at any gate; `w` models on.

| act | gate | cameras | |
|---|---|---|---|
| 15904 | 115 | 2 | from above at the left, 49 up; and from beside the gate, 20 up |
| 15903 | 116 | 2 | from above behind him, standing still but for its turn; and low from the right, coming nearer |
| 15919 | 122 | 2 | low from the right and from above, both only turn |
| 15905, 15918 | 117, 134 | 2 | he runs past a low camera outside the gate; the same two in both, in other order |
| 15906 | 118, 142, 143 | 6 | as at the other gates with this act |

- **Fixed cameras [d]:** each arena's 50005 has 8 areas or more. In the three texts read (0, 4, 8) two of them are here: ramp, middle (0, -20, 174) radius 35, two eyes; stage, middle (0, -20, 284) radius 40, one eye (-60, -15, 250).

**On our side**
- The converter writes only gates whose other side is in the set (`sym_gates.of_room`), and the arena counts as "no room" (0). So 118, 142 and 143 are **not in hctp.txt at all**, as with the gate to the Plaza (135) in `symrows`.
  A line written anyway would be dropped as the room is loaded, with a warning in the log (`room_data.cpp`, "leads to door .., which no room has"). So the game must first know the arena as a place a gate can lead to.
- The lines for them come out of `sym_gates.lines` as they stand. Our places in room 120: 118 at (125, 0, -261.1), 142 at (13, 0, -315.1), 143 at (237, 0, -315.1). Exit act and cameras (12906) are in the sets already, for 137 and 138.
- Only acts 15903, 15904, 15905, 15918 and 15919 and their cameras are for the arena's end; the converter's readers take them as they are.
- SYM's arena places can't be used as numbers in a 2011 arena: 2011's ramp and stage have another size. Not measured here.

**Not known:** how it looks in play; whether men or cameras stand in something in a 2011 arena; what `CTitan`'s screens show during a match.

## 25. The Corridor's gates to the arena, in our numbers (27 Dec, for hctp-doors)

The game adds these gates itself; the sets stay as they are. Units, axes and fields as in a `door` line of hctp.txt (10 cm, y down; way out 0 = towards -z). The same in every set: room 120 has one zero point, (125, -391.1).
Marks: **[S]** read in SYM's data or program and put through the converter's turn (x' = 125 - x, z' = -391.1 - z); **[o]** ours. Nothing here was played.

**Gate 118** (SYM's 0, 0, -130, turn 0)

| field | value | |
|---|---|---|
| place | 125.00, 0.00, -261.10 | [S] |
| exit act | 12906 (SYM's 15906) | [S], our key |
| way out | 0.0000 (towards -z) | [S] |
| way in | -3.1416 (towards +z, away from the gate) | [S] |
| leaf, its key | -, 0 | [S]: none |
| fade at, fade frames, black at | 89, 32, 121 | [S] the first; the other two as the converter writes every gate |
| leads to | SYM: 115, 116 or 122, by the arena | [S]; the number on our side is hctp-doors' choice |

| man | x, z | to the nearest wall |
|---|---|---|
| 1 | 134.00, -236.10 | 27.7 |
| 2 | 116.00, -236.10 | 27.7 |
| 3 | 134.00, -220.10 | 25.0 |
| 4 | 116.00, -220.10 | 25.0 |
| 5 | 137.00, -228.10 | 33.0 |
| 6 | 113.00, -228.10 | 33.0 |
| 7 | 125.00, -228.10 | 33.0 |
| 8 | 111.00, -218.10 | 23.0 |

    134.00,-236.10;116.00,-236.10;134.00,-220.10;116.00,-220.10;137.00,-228.10;113.00,-228.10;125.00,-228.10;111.00,-218.10

- **All eight are SYM's [S], none added:** `SetAny` has a table of eight places and one rule for every gate (`re_sym_world.md` 2.7).
- **Free floor:** each has floor under it in the room's collision and no wall nearer than 23. Nearest standing thing: a foam hand (159), 36 from man 8; nearest bystander (108), 44 from man 2. Six men: 8.5 between the closest two (1 and 5, 2 and 6, 3 and 5, 4 and 6).
- **The way each looks [S]:** at his opponent, in pairs 1-2, 3-4, 5-6. The way in is for free walking and the Slobber Knocker only, where SYM also puts them 20 before the gate instead of 33 (z then 13 nearer to the gate).
- **Gate 135 (to the Plaza) is on the other side of the same place:** (125, -196.1), way out towards +z, 65 from 118. Men 3 and 4 come in 25.6 from it, 1 and 2 26.6 from 118. SYM's gates answer within 10 on each axis, so nobody arrives in one.

**Gates 142 and 143** [S]; act, leaf and fade as at 118. Floor 0 under all; nearest wall 16 (142, man 8) and 19 (143, man 3).

| | 142 (leads to 117) | 143 (leads to 134) |
|---|---|---|
| place | 13.00, 0.00, -315.10 | 237.00, 0.00, -315.10 |
| way out, way in | -0.9599, 2.1817 | 0.9599, -2.1817 |

    142: -2.32,-293.39;-12.64,-308.13;-15.42,-284.21;-25.75,-298.96;-7.15,-286.34;-20.91,-306.00;-14.03,-296.17;-30.25,-301.90
    143: 262.64,-308.13;252.32,-293.39;275.75,-298.96;265.42,-284.21;270.91,-306.00;257.15,-286.34;264.03,-296.17;264.19,-278.97

**Door, curtain, hidden models [S]**
- Nothing moves at 118, 142 or 143: a gate's leaf is the stage's file 1000 + 10 x gate, and the Corridor has none for any of its gates. The way out is only a place with an arrow in SYM.
- Seven of the room's models are shown only by a move's or a gate's moving camera (letter `w` in 50001: 3, 4, 10, 11, 12, 13, 21), for every gate alike, none for 118 alone. In our sets they are the room's `behind` line (1 3 9 10 in sym120 and symworld, 101 103 109 110 in symcity and symwinter), so the game
  hides them already. A gate added by the game needs them shown while its moving camera runs, as at the other gates. No model has letter `e` (scenes only).

**Floor:** y 0 at all 24 places and the three gates [S] (the collision says -0.001).

**The cameras:** 118 has no `doorpath` lines in the sets. The same act's six cameras are there at gate 138 or 137 (symworld) and 900 (symcity, symwinter), and can be carried over. For a gate at G with way out o:
f = (-sin o, 0, -cos o), s = (f.z, 0, -f.x). A point P (eye or target) of gate A: a = (P - A).s, u = P.y - A.y, b = (P - A).f; at gate B it is B + a s' + (0, u, 0) + b f' with B's own f' and s'. For 118: f' = (0, 0, -1), s' = (-1, 0, 0).
Frame, field and camera number stay. This is the converter's own sum (`sym_shots.lines`) turned round [o]; not tried, and whether a wall stands in a carried shot at 118 is not checked.
