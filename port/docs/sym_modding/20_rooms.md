# SYM's rooms in SvR 2011: the converter

Only what differs from HCTP's rooms (`../hctp_modding/10_rooms.md`, `40_doors_worlds.md`, `20_effects.md`): read those first. "Room" is
SYM's stage number + 100, so 133 is SYM's Locker Room. Formats: `port/tools/sym/re/re_sym_formats.md`. What each object does:
`port/tools/sym/re/re_sym_rooms.md`.

---

## 1. What it adds

* **14 areas** as rows of the backstage menu: Locker Room, Corridor, VIP Room, Outside Corridor, Plaza, Times Square, Stock Room, Boiler Room,
  Parking, The World, Station, Plaza B, Winter Plaza, Winter Times Square.
* **3 joined worlds** with SYM's own gates: `symworld` (7 rooms), `symcity` (6), `symwinter` (6).
* **Objects read from one table**, not one converter rule per object (section 3.2).
* **Bystanders** who move, door leaves that open, and 19 weapons SYM leaves lying in its rooms.
* **Effects made from the source's own numbers** (steam, smoke, fire, dust), not from hand-made copies.

## 2. How it was done

```
py build_all.py   <disc image> <2011 pac folder> <work> <mods> [--svrmod <folder>]      everything below, one part at a time
py build_room.py  <disc image> <2011 pac folder> <work> <mods> [room ...]
py build_world.py <disc image> <2011 pac folder> <work> <mods> [symworld|symcity|symwinter ...]
py shots.py       <work>/unpacked <mods> <pictures> [room ...]
```

`<2011 pac folder>` needs `gm.pac`, `bg/bg78.pac` and `menu/MatchHD.pac`. The other steps are HCTP's tools used as a library: model, light,
see-through layer, collision, picture.

### 2.1 What a tool must do otherwise than for HCTP

| part | difference |
|---|---|
| texture names | matched whatever their case |
| floor | rooms 126, 128, 133, 138 have no floor triangles; 2011's own floor at height 0 serves |
| motions | another stream layout (formats, 3); after that HCTP's converter does it |
| gates | the map and the exit acts are two tables in the program, not text |
| start places | two tables in the program; 6 men take the row of 8 |
| objects | placed by `50100/10000.bin`, described by table 50103 |
| tilted objects | the newspapers lie flat by a turn about x. 2011's object record gets a turn about y only, so the rest is laid into the model |
| turned joints | the bystanders, the double door 130 and the walk-in lockers have joints with a turn of their own (below) |

**Turned joints.** In a 2011 model (JBOY) a joint is 0x50 bytes, laid out as in the PS2 file: place at +16, turn at **+32, +36, +40**.
The shared converter writes the turn at +28. HCTP's objects have no turned joints, so it never showed; SYM's people came out with their
limbs apart. `build_room.moving_model` puts it right.

**Height in the pose.** A pose key 0x7A of an object carries a root place. SYM's people are lifted by it from their middle to their feet
(about 8.8 units). A tool that shows such a pose must use it.

### 2.2 Effects

`sym_fx.py` turns each emitter record (formats, 5) into one 2011 effect script:

| 2011 command | from |
|---|---|
| births (0) | tries / chance, but no more than the source's particle limit allows over one life |
| speed (20) | the emitter's direction x f1, plus drift; its spread from f2 |
| size (13) | the square's size x f3 or f4, and what it grows in one life |
| fades (2) | f12, f13 |
| gravity (1), place (3), spin (5) | f14, f0, f11 |

* 2011 turns an effect about y only, so the tilt goes into the speed. Two emitters with another tilt need two scripts.
* An effect number runs once at a time. Every placed emitter gets its own number (100 to 254); equal ones share the texture.

### 2.3 Acts

`sym_acts.py`. An act that does a job the core knows goes on **the core's key** with SYM's motion: climbs 12501-12504 and 12541-12544, thrown
down 12516, motorbike 12940-12949, gate exits 12900 + n. An act only SYM has goes on 13900-13949. Where a motion goes on to another act at
its end, that number must become a 2011 one, or the man freezes: on his feet 20500, face up 443, face down 476.

The climb bytes of the collision mean the same as in HCTP, so `climbattr 1` serves.

## 3. What is in the mod

Files as for HCTP: `manifest.txt`, `arena.pac`, `gimmick.pac`, `hctp.txt`, `vs/`. The settings file keeps the name `hctp.txt` and the manifest
the line `hctp=`, because they switch on the same core.

### 3.1 Lines every core reads

`prop`, `door`, `room`, `cam`, `light`, `key`, `spawn`, `fx`, `climbattr`, `comrides`: as in HCTP's sections.

**The camera's turning point** (`cam <room> ... pivot=x,y,z`, room places, y down). SYM has two match cameras, HCTP only the first:

| SYM's camera | rooms | what it does |
|---|---|---|
| `CCamGame3` | 127, 128, 129, 133 | fixed heading, as in HCTP: no `pivot` |
| `CCamGame20` | 120, 122, 123, 124, 126, 134, 136, 138 (`IsRotCamera` 0x1727c0), and any room with a 50004 point: 125, 132 | the eye stands outside the men and looks in at the point (50004; the Corridor has none, so its zero point) |

Without it the Corridor, a ring round a block, is seen from inside the block or outward into black (first played test, 23 Dec).
The key is in the sets; the game uses it from commit e45b4f5b on (exe_s1 passes it over);
**not built and not played yet**. The point's height (125, 126, 132) does not change the pitch yet.

**The zero point** (`zero=x,z`, on every room's `cam` line, asked for by sym-camera): where SYM's own 0, 0 lies in our places. The fixed
heading turns by the men's x from there. exe_s3 passes over the key. In the converter from 24 December; in no set yet, first in `mods_4`.

### 3.2 Lines of SYM's own

A core without SYM's code passes over them: the room is drawn, solid and playable, and the objects do nothing.

| line | values |
|---|---|
| `game sym` | after a room's `room` line, before its other lines; first line in a mod of one room |
| `name` | text shown as the room's name |
| `prop g<id>_<n> <model> sym 0 ...` | a placed object; the rest as any `prop` |
| `prop g<id>_<n>_m<model> <model> symoff 0 ...` | a model it shows later (broken, fallen part). Kept 1000 under the floor |
| `prop person<id>_<n> ... person 0 ... p=a,b,h` | a bystander: motion a again and again; b is on the disc but nothing in SYM starts it in a room (sym-anims, 29 Dec), no code reads it; h 1: not there with six men or more, nor in the Slobber Knocker (7c1212d1) |
| `gkey <m> <key>` | the room's object motion m is on this key |
| `gcar <variant> <part> <key>` | the parked cars' motions: variant = car, part 0 whole, 1 first hit, 2 broken, 3 hit when broken |
| `gim <prop> <id> <type> x y z a rx rz m= h= f= p= t= b<n>= ...` | the object's row of SYM's table |
| `weapon <id> <folder> x y z yaw` | the weapon that object `id` leaves or gives (types 47 and 60); the core's own line |
| `symspot <name> x y z yaw` | a place the code asks for by name: `ladder_up`, `ladder_down` (yaw = the man's), `train`, `bike`, `car_101`, `car_103` (yaw = the object's) |
| `sympost x z r` | a round post men cannot walk through |
| `symfall x0 x1 z0 z1 y0 y1 cx cz` | a man in this box, his feet between y0 and y1, falls, thrown toward (cx, cz) |
| `prop veh_<44, 101, 103>`, `prop train_<model>` | Plaza B's vehicles; the train as it stands at the platform. `train_200` holds the triangles of the floor inside (right only while the train stands there). `train_w<n>` is a pane, `train_w<n>_m<model>` the same pane broken |
| `tkey <part> <key>` | the train's motions: 1 / 5 doors shut, 3 / 7 open, 2 / 6 rest, 8 to 9 and 10 to 11 a pane breaks |
| `trainbox <n> cx cz hx hz y0 y1` | the train's 14 body pieces; middle, half sizes, heights |
| `trainarea <door, inside, watch> cx cz hx hz y0 y1` | its doorways, its inside, the track it watches while it comes in |
| `trainwin <n> <1000, 1001> <prop> cx cz hx hz y0 y1` | the face of a pane that can be hit |
| `prop print_<n> 0 symoff ...` | winter rooms: ten flat foot prints under the floor for the code to lay. 2011's particles always face the camera, so a flat mark is a model |
| `fx <444, 445, 452> 3 <effect> 0 0 0 0 0` | snow puffs and the extinguisher's spray: the code gives the place |

Two models that always move together can be one: the headlight glow of the driving cars is part of the car's body here. That saved 29
objects in the city worlds.

`gim` in full:

| part | meaning |
|---|---|
| prop, id, type | the prop's name; SYM's number, which other rows use to switch it on; what kind of row (its rules: `re_sym_vs_hctp.md` 1) |
| x y z a | place and turn in the mod's coordinates |
| rx rz | the source's other two turns, radians. Only the emitters and newspapers use them |
| `m=` | the model shown at rest |
| `h=`, `f=`, `p=` | the row's 5 whole numbers, 16 decimals and 8 parameters, unchanged |
| `t=` | two more whole numbers; 65535 = none |
| `b<n>=` | area n of the source as a box on the floor: middle x, z; direction x, z; half length along it, half width across; top and bottom height |

`box=` on a `prop` is the space its collision takes up.

An object that belongs to one line, whole: an electric box that falls once, with act 341, and switches on another row after 35 updates.
Nothing in it is code. That is the part worth taking over for a mod tool.

### 3.2a The light on the men

`light` holds, as in HCTP's rooms: ambient, then three times direction and colour, from the disc's own light bank, unchanged.

**Open:** in 127 and 129 the men are far too white, with bright edges. Both rooms have two lights of 0.43 from opposite sides.
Tried and played in 127 (sym127_s4): the second of the two put out, a quarter of it added to the ambient, the idea of HCTP's
room 34. The men stayed as white and kept the edges, so the rule was taken out again (it is in commit 46be63f0). Not known what
does it; not yet looked at: the doubling of all light on the men in the game code.

### 3.2b Solid furniture

Rule: an object of 50000 with the letters `w` and `t` (a weapon nobody picks up) is written as a still prop, and its balls from
`M.PAC` WPON/PROP (row = 10 x its number) as one more line after the prop:

```
solid <prop name> x y z r [x y z r ...]      offsets from the prop's place, already turned into the room's axes
```

SYM pushes a man out of these balls. Only the VIP Room has such objects (163, 164, 165 twice). Written, not yet in a set; the game code
that reads the line is sym-code's, for the build after exe_s3. exe_s3 with this line: not tried, so it stays out of `mods_2`.

**Before another room gets a `solid` line:** from the build after m7 the pieces slide (c8fb8c7f, `furniture.cpp`), and a step is refused if it would cut off a way. That check covers
**gates and men, NOT climbing places**: only room 132 has furniture, and it has none to climb. A later room with furniture and a climbing place needs the check widened first (Main, 25 Dec).

**Fault found and cured in the converter on 25 Dec (holds on exe_m6 in trial sets, 90_testing.md row 4):** the balls of `WPON_PROP` go through the model's **root bone** before the yaw
(`re_sym_world.md` 3.7), and 163, 164 and 165 have theirs turned 90 degrees about x. The converter left that out: the sofa's balls lay in front of its seat instead of
in its middle, its back was open (the user's "can walk through objects"; seen in `m6_furn2`). Now `root_turned()` in `build_room.py`, before `solid_line()`:

| | line in `mods_10` | line now | a man of 3 gets in, before | now |
|---|---|---|---|---|
| stool 163_1 | `0 0 -3 3` | `0 -3 0 3` | back 3.5, sides 1.6 to 2.0 | 0.2 |
| table 164_2 | `2.5 0 0 2.5 -2.5 0 0 2.5` | the same, letter for letter | 3.5 to 3.9 | the same: SYM's own two balls |
| sofa 165_3 | `-4.5 0 -8.5 4.5 -4.5 0 0 4.5 -4.5 0 8.5 4.5` | `0 -4.5 -8.5 4.5 0 -4.5 0 4.5 0 -4.5 8.5 4.5` | back 5.5, sides 4.5, front 0 | back and front 1.6, sides 0.8 to 1.0 |
| sofa 165_4 | `-8.5 0 4.5 4.5 0 0 4.5 4.5 8.5 0 4.5 4.5` | `-8.5 -4.5 0 4.5 0 -4.5 0 4.5 8.5 -4.5 0 4.5` | back 5.5, sides 3.5, front 0 | 0.8 on every side |

* **What else changes: nothing.** These four are the only solid furniture in the 14 rooms. Of the 100 models on the disc whose number has balls (weapons too), only 163, 164 and 165 have
  a turned root bone, so the weapons' hit balls (`weapon_spheres`) stay as they are.
* **The same mistake elsewhere:** not found. The other solid things take SYM's collision files (`*.hmd`, turned by the thing's yaw) or, for Plaza B's vehicles, a box round the drawn
  model; gates, climbing spots and cameras are room coordinates of SYM's tables. Seven models of placed things have a turned root bone (1000, 1131, 1132, 1141, 1142, 1145, 1350); none is solid by balls.
* **Online:** `solid` counts, so the VIP Room's value (and `symworld`'s, which holds the room) changes with it. It goes into the single remaking. Trial set: `mods_10v`, `sym132` alone.

**The coffee table differs from SYM ON PURPOSE (Main's ruling, 25 Dec 2026, on the user's words "VIP Room can walk though objects").** SYM has two balls of 2.5 under a top of 15 x 8 and
leaves its corners open: a man's foot goes in there in SYM too (read in the code by sym-rules, not a fault of the conversion). `OUR_BALLS` in `build_room.py` adds five of **ours, not SYM's
data**: `0 0 0 2.8` and `+-5.5 0 +-2.25 1.25`. Taking that one line out gives SYM's table back. Worked out for a man of 3:

| | SYM's two balls | with ours |
|---|---|---|
| gets in at a corner / a long side / an end | 3.6 / 2.75 / 3.1 | 1.5 at most |
| way for his middle to sofa 165_4 / to the side sofa 165_3 | 7.0 / 8.0 | 6.0 / 6.25 |

Nothing else of SYM's hangs on this table (sym-rules, code): no throw onto it, it cannot break, be hit or be climbed. `Solids()` (up to exe_m7; after it `UpdateFurniture`, furniture.cpp, c8fb8c7f: the pieces slide and our five balls go with the table) pushes every man who is not in an act of ours, lying and
thrown ones too; a man flying higher than r + 1 above a ball's middle is left alone (sym-code). If a pair in a move gets stuck or trembles between table and side sofa, the two balls at
x +5.5 go out again (Main). Trial set: `mods_10f`, `sym132`. Potential until played.

### 3.2e Where a man gets into what is drawn (list of all 14 rooms, 25 Dec)

`py port/tools/sym/test/open_sides.py <mods folder> <mod>[:<room>] ..` (no game; reads HCTP's sets too). A man = a circle of 3; "in" = how deep it gets into the drawn thing at
2.5 to 12 above the floor; 3 = his middle on its edge. Read from `mods_10`; the whole output: `E:\SvR2011 Work\sym\out\open_sides_25dec.txt`. Largest first:

| room | what | in | solid by | |
|---|---|---|---|---|
| 134 Winter Plaza | five snow heaps | 3.5 | five round posts (`sympost`) | as SYM. **The first list said 16.4 and "nothing solid": wrong**, the tool did not know posts (sym-rules, 25 Dec). His middle gets to the edge at a few places |
| 136 Winter Times Square | three snow heaps | 3.5 | three round posts | the same |
| 138 Plaza B | the three vehicles, 101 103 44 | under 1 | the code's box (vehicles.cpp `Shape`, `PushOut`), parked and driven | corrected 25 Dec, the box is counted now |
| 124 Times Square | shopping cart at rest | 1.6 | two circles of the code (rides.cpp `PushFromCart`: his middle 7 off) | corrected 25 Dec |
| 132 VIP Room | the two sofas 165, **back** (left and right 3.5 to 4.5, front clean) | 5.5 | 3 balls, wrong place | with the cure 0.8 to 1.6 on every side (3.2b) |
| 132 VIP Room | the table 164, all sides | 3.9 | 2 balls | as SYM: two balls of 2.5 under a table of 15 x 8; with our five balls 1.5 (3.2b, Main's ruling) |
| 132 VIP Room | the stool 163, back | 3.5 | 1 ball, wrong place | with the cure 0.2 |
| 123 Station | the train's sides and windows | 3.5 | the train's code | a man's middle reaches the skin, not the inside |

120, 122, 125, 126, 127, 128, 129 and 133: nothing over 4 in the rooms' own models, nothing over 1 at a prop. (4 and less at a wall is its drawn skin before the solid face.) The bystanders
and counters of the Corridor stand behind glass, nobody gets there. With the cure every free place in 132 still hangs together, so nobody can be shut in between a sofa and a wall.
Not found by it: a wall that lets him through from behind (it counts walls from both sides), what moves, what is broken later, a man who lies (his whole length).

### 3.2c How many men

- `start=` has 15 places (2, 3, 4 and 6 men). Plaza B (138) gets the first two only, because SYM refuses it with three or more: the core then leaves
  its row out of every match but ONE ON ONE (log: `not offered for N people`, meant so).
- The places the core works out for the partners (TWO ON TWO, three teams) are the ones in SYM's `start_pos_tbl_arena` too. `test/start_check.py <mods>`
  checks all of them against the finished set: floor, walls, box, a way on foot to the first man.
- A `spawn` line may end in ` h`: the weapon is not made with six men or more (letter `h` in 50000). SYM has it on two weapons, both in 125: chair 4 and
  extinguisher 13. `weapons=` in a manifest can't say it, so the single room `sym125` keeps both.
- In the sets from `mods_5` on; the core reads both from exe_s5 on.

### 3.2d Gate cameras

- After each `door` line come its `doorpath` lines (`sym_shots.py`; 50_camera.md 12): 389 in `symworld`.
- The stage models with letter `w`, seen only by these cameras, are now in the worlds too. Play never draws them. `behind <n> ..` after a room's `room` line
  names them, by the world's numbers (20 x place + number); a room of its own has the line without gates.
- Their see-through parts go to a model of their own (`n s w`), because the shared one is always drawn. The single rooms had these parts in the
  shared model before, so in view during play.
- Room 125 is the fullest, 11 of 13 model numbers. `symworld`'s arena.pac grew from 12.3 to 13.3 MB; the limit is 17.
- In `mods_6`, for exe_s5. Not in `mods_5` or older.

### 3.3 Limits met

| what | room for | used |
|---|---|---|
| `arena.pac` | 17 MB | symworld 12.3, symcity 12.7, symwinter 12.8 MB |
| objects in one mod, hidden models counted | 140: numbers 1000 to 1139, our own range (2011's list: 400 [HCTP's notes]). Fixed when the set is made: nothing is added in a match, weapons and their pieces have a table of their own (72). The converter stops at 141 and writes nothing | mods_10: symworld 77, symcity 125, symwinter 134; with the beams 77, 128, 137 (by count) |
| effects in one mod | about 150 | symworld 54, symcity 37, symwinter 41 |
| rooms in one mod | 10 | 7, 6, 6 |
| object motions a room | 100 | 40 or fewer |
| backstage rows in the menu | 8 | 14 single rooms do not fit: the 3 worlds are the way to play them |

### 3.4 Every line and file, for the Mod Maker

Written 24 December 2026 from set `mods_6` (made for exe_s5) and the converter as it is now. Units: 2011's, y down, angles in radians unless it says degrees.
**State:** *played* = seen working in a game without an aid (the user's game on exe_s5 counts); *aid only* = seen with a test aid; *read* = the game took the
line, its result was not looked at; *written* = no game has shown it. **Form:** *settled*, or *may change* (then ask sym-rooms before a tool relies on it).
"HCTP" in the source column: the line is the core's own, its full text is in `../hctp_modding/`. Read at: `room_data.cpp` is `port/src/hctp/room_data.cpp`.

**Order in the file.** `climbattr`, `comrides`; then for each room `room`, `game`, `name`, `behind`, each gate's `door` with its `doorpath` lines, the
objects' lines, `spawn`, `cam`, `light`; then all `key` lines; at the end the sound lines. Everything after a `room` line belongs to that room. A mod of one
room has no `room` line. An exe that does not know a line passes over it.

**`hctp.txt`: the mod and its rooms**

| line | meaning and values | written by, from which SYM data | read at | state | form |
|---|---|---|---|---|---|
| `climbattr 1` | the collision carries SYM's / HCTP's attribute bytes: climbs from walls | build_room, build_world; fixed | room_data.cpp:248 | played | settled |
| `comrides 0` | the CPU does not use HCTP's rides | build_room, build_world; fixed | room_data.cpp:252 | read | settled |
| `room <n> <model lo> <hi> <object lo> <hi> <first act key> <x0> <x1> <z0> <z1> <triangle lo> <hi> 1 0` | one room of a world: its stage models (20 numbers a room), objects, keys, area, collision. The last two are the core's camera spot range, always `1 0` here | build_world; counted while building | room_data.cpp:89 | played | settled |
| `game sym` | this room uses SYM's code | build_world, build_room; fixed | room_data.cpp:264 | played | settled |
| `name <text>` | room name in the gate prompt: "GO TO <text>", exactly as written, so capitals must be in the file. The rest of the line, spaces allowed, no quotes. Empty or no line: the core's own name for that number, else "THE NEXT ROOM". Works with and without `game sym`. Plain letters only: nobody has looked at what else the prompt's font draws | build_world; `sym_tables.NAMES` | room_data.cpp:261 | read | settled (HCTP: svr-fighter, 24 Dec) |
| `behind <model> ..` | stage models only a gate's moving camera sees; by the world's numbers. Any number of models, 0 to 199; more lines add up. Works with and without `game sym` | build_world, build_room; letter `w` in 50001 | room_data.cpp:245, doorscene.cpp `BehindDoors` | played | line settled (HCTP: svr-fighter, 24 Dec); the numbers change when the converter splits models, so write them last |
| `cam <room> dist=<near>,<far> k=<k> [pivot=x,y,z] zero=x,z` | match camera. `<room>` is the room's number, no spaces inside a value. **In a room with `game sym`** only `pivot` and `zero` count, `dist` and `k` may be left out. `pivot`: the camera turns round this point; all three numbers, else it is ignored; put it about 500 or more outside the room, behind what the camera should look at, as the eye stands on the men's other side (120 has it in its middle). `zero`: only without a pivot, both numbers; the fixed heading turns by the men's mean x from it, at most 9.2 degrees each way, its z does nothing. Neither, or no line: fixed heading from the middle of the room's area. **Without `game sym`** `dist`, `k` and HCTP's other values count, `pivot` and `zero` are passed over. Room number 126 settles longer at the start, fixed in the code | `sym_tables.cam_line`; 50004, else the zero point | room_data.cpp:95 | played on exe_s5, the user said nothing about it; a modder's own values never tried | settled (sym-camera, 24 Dec) |
| `light <room> <ambient rgb> 3 x (<direction xyz> <rgb>)` | light on the men | `sym_stage.men_line`; the room's light bank, then the rule `no_edge_glow` in the converter | room_data.cpp:119, light.cpp | played | line settled, rule may change |
| `key <key> <frames>` | length of a converted motion, for all rooms | build_room `bank_of`; the motion banks | room_data.cpp:256 | played | settled |
| `spawn <weapon> <x> <y> <z> <yaw> [h]` | a weapon lying there, rooms 2 and on (the first room's are in the manifest); `h`: not made with six men or more | build_room `weapon_list`; 50000, letter `w` | room_data.cpp:121 | played; `h` written | settled |

HCTP builds without SYM's code (branch hctp-full-fix today) pass over `name`, take only the first model of the last `behind` line, and run the points of
several `doorpath` cameras together. A room that uses these forms needs a build with SYM's code.

**Gates**

| line | meaning and values | written by, from which SYM data | read at | state | form |
|---|---|---|---|---|---|
| `door <id> <to id> <x> <y> <z> <act> <yaw out> <8 places x,z;..> <yaw in> <leaf prop or -> <leaf key> <fade at> <fade frames> <black at>` | a gate, the gate it leads to, where the men stand after it, its door leaf and fade; frames of the act | sym_gates; 50000 objects 115 to 143, `sym_gates` table; 900 is ours | room_data.cpp:133 | played | settled |
| `doorpath <id> <act frame> <eye xyz> <target xyz> <fov degrees> <camera>` | one point of a gate's moving camera; most gates have two or six cameras, one is picked each time. `<camera>` may be left out (0). Works with and without `game sym`; without any `doorpath` the core makes its own view | sym_shots; the exit acts' cameras | room_data.cpp:238, doorscene.cpp | played; not each camera seen | settled (HCTP: svr-fighter, 24 Dec) |

**Objects**

| line | meaning and values | written by, from which SYM data | read at | state | form |
|---|---|---|---|---|---|
| `prop <name> <model> <kind> <attribute> <x> <y> <z> <yaw> recs= tris= [off=1] [box=] [still=] [mry=] [p=]` | any object. `recs` its record in gimmick.pac, `tris` its collision triangles, `off=1` they are out until the game brings them in (a broken car's; written, in no set), `box` the space they take (x0,x1,y0,y1,z0,z1), `still` placed once at the start, `mry` turn of the drawn model. Kinds used: `door`, `sym`, `symoff` (waits 1000 under the floor), `person`, `plain` | build_room `props`, `gimmicks`, `extras`; 50000, 50100 | room_data.cpp:158. `sym`: no code asks for the word, a `gim` line or a name finds the prop (`PropIndex`, `Bind` in sym_rooms.cpp). `symoff`: gimmicks.cpp `ShowModelOf` brings it up, train.cpp `PutTrain` the panes. `person`: no code asks for it, it is only drawn | played | settled |
| `prop pushcart10_<n> 10 pushcart 0 .. m=1100` | the shopping cart, HCTP's kind | sym_weapon_cart; object 10 | room_data.cpp:158, rides.cpp | written, in no set | may change |
| `gim <prop> <id> <type> <x> <y> <z> <yaw> <rx> <rz> m= h= f= p= t= b<n>=` | the object's row of SYM's table (3.2 has it in full) | sym_gimmicks `line`; 50100 and the room's gimmick table | sym_rooms.cpp:57; used in gimmicks.cpp, types 40 and 100 to 103 in cars.cpp | played: hits, chains, alarm; each type: `re_sym_vs_hctp.md` | settled; newspapers' height changed in the converter |
| `gkey <motion> <key>` | the room's object motion is on this key | build_room `gimmicks`; 50102 act 50 | sym_rooms.cpp:58; used in gimmicks.cpp `KeyOf` | played | settled |
| `gcar <variant> <part> <key>` | the parked cars' motions; part 0 whole, 1 first hit, 2 broken, 3 hit when broken | as above; 50102 act 0 | sym_rooms.cpp:64; used in cars.cpp `Parked` | played, with faults (90_testing.md V1 to V4) | may change |
| `weapon <object id> <weapon> <x> <y> <z> <yaw>` | the weapon this object leaves or gives | sym_lines; types 47 and 60 | room_data.cpp:192 | aid only | settled |
| `solid <prop> <x y z r> ..` | balls that push a man out: four numbers each, as many as wanted; offsets from the prop's place along x, y, z, they do **not** turn with its yaw; `r` the radius, the code adds 3 for his foot. Only in a room with `game sym`. The prop must be in the same room | build_room `solid_line`; M.PAC WPON/PROP | sym_rooms.cpp:81; used there in `Solids` | read (4 in 132), the push not looked at | settled |
| `gimstack <gim> <prop> <model>:<storey> ..` | several still models of a driving car in one object, one under the other: the prop is moved up by the storey of the model wanted (3000 apart, y goes down). After the gim's line; the prop is `symoff`, its name must not end in `_m<number>`. Worlds only: a lane's beams, in the Plaza (122, 134) a lane's bodies too | build_room `gimmicks`, `stacked()` | sym_rooms.cpp `gimstack`; `PutCar` in cars.cpp | written 25 Dec, in no set, not played |
| `symspot <name> <x> <y> <z> <yaw>` | a place the code asks for by name: `ladder_up`, `ladder_down`, `train`, `bike`, `car_101`, `car_103` | sym_lines; SYM's room code | sym_rooms.cpp:70 | `train` played, others written | may change: names are fixed in code |
| `symballs <weapon> <x y z r> ..` | the hit balls of Plaza B's vehicles (44 the bike, 101 and 103 the cars), M.PAC WPON/PROP as on the disc, in its order, the model's own axes, y down; the code turns them | build_room.py `vehicle_balls`; SYM's room code | not read yet (sym-code: the spin's hit, then the walls); exe_m11 and older pass over it in silence | written | form settled 26 Dec; counts in the online value |
| `sympost <x> <z> <r>` | a round post | sym_lines; SYM's room code | sym_rooms.cpp:76; used there in `Posts` | read | settled |
| `symfall <x0> <x1> <z0> <z1> <y0> <y1> <cx> <cz>` | who stands in this box falls, thrown toward (cx, cz) | sym_lines; SYM's room code | sym_rooms.cpp:90; used in boiler.cpp `WallsFighter` | written | settled |
| `fx <row> <slot> <effect> <x> <y> <z> <yaw> <always>` | a 2011 effect at a place; rows 444, 445, 452: the code gives the place | sym_fx; emitters of 50100, 50101 models | room_data.cpp:213 | aid only | settled |
| `glass` | **withdrawn** 24 December: it made the panes grey. Do not write it | in no converter; older sets may have it | sym_effects.cpp:82 | played: wrong | withdrawn |

**The train (123) and the foot prints (134, 136)**

| line | meaning and values | written by, from which SYM data | read at | state | form |
|---|---|---|---|---|---|
| `tkey <part> <key>` | the train's motions (3.2) | build_room `gimmicks`; 50102 act 20 | sym_rooms.cpp:58; used in train.cpp `DoorMotion`, `NewRun`, `TrainFighter` | aid only | may change |
| `trainbox <n> <cx> <cz> <hx> <hz> <y0> <y1>` | body piece n; middle, half sizes, heights | sym_lines; 50101 collision | sym_rooms.cpp:95; used in train.cpp `Body`, 7 also in `Stand` | read | may change |
| `trainarea <door / inside / watch> <cx> <cz> <hx> <hz> <y0> <y1>` | doorway, inside, the track it watches | sym_lines | sym_rooms.cpp:104; used in train.cpp `InArea`, `WatchedTaken` | `watch` aid only, others read | may change (the user: door shut, no collision, V9) |
| `trainwin <n> <1000 / 1001> <prop> <cx> <cz> <hx> <hz> <y0> <y1>` | a pane that can be hit | sym_lines | sym_rooms.cpp:109; used in train.cpp `TrainFighter` | written | may change |
| `prop print_<n> 0 symoff ..` | ten flat foot prints for the code to lay | sym_lines, sym_fx | snow.cpp `Prints` | written | may change |

**Sound lines** (sym_sound.py; [40_audio.md](40_audio.md))

| line | meaning and values | from which SYM data | read at | state | form |
|---|---|---|---|---|---|
| `music <folder> vol=` | match songs; `../_sym_music` beside the mod | BGM005 to 010 | audio.cpp:188 | read | settled; the packer writes `music music` |
| `amb <room> <file> vol=` | looped room sound, or a timed one as one long file | the room's sound bed | audio.cpp:191 | read | settled |
| `doorse=on` | the gates' acts keep their sounds | fixed | audio.cpp:53 | read | settled |
| `se <room> <sound> <variant> <file> ..` | a place sound. More than one file: SYM's picks by chance; the game takes only the first for now | sound banks | audio.cpp:203 | read; the picks written | settled |
| `actse <act key> <frame> <sound> <variant>` | a sound at a frame of an act | act banks' events | audio.cpp:207 | read | settled |

The sounds were in the user's games and drew no complaint; nobody has compared them with SYM one by one.

**Files and folders of a mod**

| file | what | written by | state | form |
|---|---|---|---|---|
| `manifest.txt` | 2011 backstage mod. SYM uses: `type`, `id`, `name`, `author`, `version`, `needs`, `area`, `row`, `gimmick` (its name inside gimmick.pac, one for each mod), `box` (middle x, z, half x, z), `camera_height`, `hctp` (first room's number; switches the core on), and `needs=2.3.0`: from 2.3.0 on a backstage row is awake only with `hctp=` above 0 **and** `needs=` 2.3.0 or later, in each row and in a `rows=` mod's own manifest (Main, 24 Dec; older games do not read `needs`, their launcher only marks the mod with "!"), `weapons` (first room: name,x,y,z,degrees;..), `start` (x,z,degrees[,y] for 2, 3, 4, 6 men; two places only = one on one only), `load_weapons` (every weapon name the mod needs) | build_room, build_world | played | settled |
| `hctp.txt` | the lines above | build_room, build_world, sym_sound | played | see above |
| `arena.pac` | stage: models, textures, collision, light. Limit 17 MB | sym_stage; a world: world_stage | played | settled |
| `gimmick.pac` | objects, their motions, effects. At most 140 objects | build_room, build_world with HCTP's hctp_gimmick | played | settled |
| `vs/` | the match-up screen's picture | HCTP's vs_picture | played | settled |
| `audio/`, `sounds/` | files of `amb`, `se` | sym_sound | read | settled |
| `actsrc.txt` | the converter's own note, act key to SYM motion, for sym_sound. The game does not read it | sym_acts | - | not part of a package's format |
| `../_sym_music/` | the songs and `music.txt` (`tracks`, `weights`, `mode`, `loop<n>` start and end in seconds, `gain`, `lufs`) | sym_music | read | settled; shared by all rows |
| `../_hctp_weapons/<name>/` | `weapon.pac` and `manifest.txt` (`type=weapon`, `name`, `like` = the 2011 weapon it is held as, `pool=backstage`). 2011's own weapons go by number (`5`, `88`) | sym_weapons; HCTP's `hctp_*` copied, SYM's own `sym_*` | played, not each weapon | may change: which weapon is `like` which |

In a `.svrmod` the weapons and songs lie inside the package (section 5).

## 4. What is data and what is still hard-coded

**Data, in `hctp.txt`:** every place, model, motion, area, chain, effect, gate and start place.

**In the converter's tables** (`sym_tables.py`, `sym_gates.py`, `sym_acts.py`): the area names, which rooms make a world, key ranges, which SYM act
goes on which core key.

**In code, to be written for the core** (`port/src/sym`): what each **type** of row does, the train's timetable, the road traffic, snow.

**Ours, not SYM's:** gate 900, a way back out of Station until the train runs. Gates to rooms outside a world stay shut.

## 5. How it fits a `.svrmod`

As HCTP's (`../hctp_modding/95_svrmod_package.md`), packed by the same tool:

```
py sym_pack.py <mods> <output outside git> --rows symworld,symcity,symwinter
```

Each package holds its row with the weapons it names. Two rows may not share a `gimmick=` name; SYM's are `SY20` to `SY38`, `SYWB`, `SYWC`, `SYWW`.

Packed again on 24 December 2026 from the final set `mods_2`, in `E:\SvR2011 Work\sym\svrmod`:

| package | bytes | files | SHA-256 starts |
|---|---|---|---|
| `symworld.svrmod` | 79 114 332 | 145 | 9bb0f481d5b4bafc |
| `symcity.svrmod` | 78 238 680 | 139 | f8c84ceeacae9a50 |
| `symwinter.svrmod` | 78 323 800 | 144 | 7e33f28509a72788 |
| `sym138.svrmod` | 52 767 972 | 57 | c478632a00179714 |

Every file in them is the same as in the set, but for two lines the packer writes: `music music` in `hctp.txt`, `made_with=` in
`manifest.txt`. Never installed. Not for exe_s3: it does not read the `weapons/` folder inside a package
(`../hctp_modding/95_svrmod_package.md`, C1).

**The way to the player: one package with HCTP's rows** (the user, 24 December: "combined into 1 mod"; layout: `../hctp_modding/95_svrmod_package.md`
section 9). Written and built once on 24 December, from HCTP's `mods_b45` and SYM's `mods_7`:

```
py ../hctp/pack_combined.py <HCTP mods> <SYM mods> <output outside git>
```

`backstage_classics.svrmod` (24 Dec, `mods_b47` and `mods_7`; deleted, `mods_b47` crashed at a match's load, the next comes from `mods_b47b`), 433.7 MB, 880 files, seven rows (HCTP's `hctp36` third), 25 weapons, 22 songs, 32 echo files (only the folders `musicecho` names); every file read back the same; HCTP's weapons in both sets are the same
byte for byte; no room number or `gimmick=` is used twice. A build from 00746b4a (hctp-full-fix) on reads it, by the code; **never run**. The launcher built from 7d47bfc4 installs it (the Mod Maker chat, 24 Dec:
all files equal by checksum); no released one does. When it is tested: no loose `_hctp_weapons` and no single rows beside it, or they win. `needs=2.3.0` is the rule above: `pack_combined.py` reads each row's own manifest as `backstage_rows.h` does and stops when a row would stay off; it says which rows come from a set with an older `needs=`; the package's name is a placeholder of ours.

**Rows in the menu: 6 of 8.** HCTP Backstage, HCTP Fountain Square, SYM Backstage, SYM New York, SYM Winter, Plaza B (SYM). Two stay free for other
backstage mods. So Plaza B need not go into a world. It could not be walked to there anyway: SYM has no gate out of it or into it, and refuses it
with 3 or more men.

**From the maker's discs, one command** (the way the Mod Maker can take; 24 December):

```
py convert.py <SYM disc image> <2011 game folder> <output folder> [--hctp <converted HCTP set>] [--no-sound] [--worlds-only] [--check]
```

It says before the start all that is missing, in plain words: Python's numpy and Pillow, the right disc (only the European one, SLES_512.83: the
tables are read from its program), 2011's four files, `svrmod.exe`, vgmstream, ffmpeg, 900 MB of room, no git folder. None of our settings
reaches it. The parts are told as `progress` lines; a failure names the part, the likely cause and the log; the same command goes on from there.

## 6. State, 23 December 2026

| part | state |
|---|---|
| formats, tables | read; every stage from 20 to 38 parses |
| 14 rooms, 3 worlds | built; each room looked at in pictures drawn from the finished mod. **Never run** |
| object rest poses, people, door leaves, set-up picture | seen in those pictures only |
| gates | places checked against the floor; one place of eight at gate 121 has none. Never walked |
| climbs, acts, effects | written into the mod, **never run**. Effect sizes and speeds are sums from the numbers, never looked at |
| object behaviour (`gim`) | data only here; the code that reads it is being written in `port/src/sym` |
| train, Plaza B's bike and cars | seen standing in the pictures; places, areas and motions written, driving is the code's |
| the one command, packages | ran through on 23 December: every part ok, 27 minutes with waits; four packages (3 worlds, Plaza B), 53 to 79 MB. Never installed |
| not converted | falling snow, the collision of weapons lying in a room |

## 7. Proposal for mods_9: 14 rows, one per starting room (24 Dec, not built)

SYM Main's go for the idea: SYM's own list has these 14 rooms, in this order and spelling (sym-rules, `re_sym_world.md` 3.4), and the match starts in the one
picked. The rows SYM Backstage, SYM New York and SYM Winter go: every room is a starting row then. Nothing here changes mods_9t.

### 7.1 What SYM's gates join

Nine rooms hang together by doors: Corridor (Locker Room, VIP Room, Outside Corridor, Plaza), Outside Corridor (Stock Room, Boiler Room, Parking, Corridor),
Parking (Plaza, Outside Corridor), Plaza (Station, Parking, Corridor). Times Square lies behind the Station's train, The World behind Times Square.
Plaza B has no way out. Starting in a winter room, Winter Plaza and Winter Times Square take the places of the other two.
All 11 in one world do not fit: 174 objects of 140, 11 rooms of 10. So each row loads the rooms round its own start (its own files), everybody travels
as now, and a gate to a room that is not loaded has no prompt and stays shut.

| set | rooms loaded | objects | arena.pac MB | effects KB | shut |
|---|---|---|---|---|---|
| A | 120 122 123 126 127 128 129 132 133 (nine) | 118 | about 15.5 (e) | about 566 (e) | the train, Station -> Times Square |
| B | 120 122 123 124 126 127 128 132 133 (nine) | 138 | 16.6 to 18.1 (e) | about 550 (e) | Times Square -> The World; Outside Corridor -> Boiler Room |
| C | 122 123 124 125 126 120 (symcity's six) | 125 | 14.2 | 476, with the lamps some 7 more | Corridor -> Locker Room, VIP Room, Outside Corridor; Parking -> Outside Corridor |
| D | 134 123 136 125 126 120 (symwinter's six) | 134 | 14.2 | 483, the same | as C |
| E | as A with 134 for 122 (nine) | 123 | about 15.5 (e) | about 572 (e) | the train, Station -> Winter Times Square |
| F | 138 | 4 | 9.2 | 356 | nothing |

(e) = estimated from mods_8's rooms and worlds, not built. Limit for arena.pac 17 MB. Sets A, B and E need a trial build first; if B is over the limit,
the VIP Room goes out of it. Effects: hctpworld (mods_b47b) has 567 KB and got through its load with at most 3.71 of heap 40's 4 MB, two men; no SYM row is
measured, the real peak needs a build with f3db3b5d.

### 7.2 The rows

| row (SYM's name) | hctp= | gimmick= | set | start places |
|---|---|---|---|---|
| Locker Room | 133 | SR33 | A | 15 |
| Boiler Room | 129 | SR29 | A | 15 |
| Corridor | 120 | SR20 | A | 15 |
| Outside Corridor | 128 | SR28 | A | 15 |
| Parking | 126 | SR26 | A | 15 |
| Plaza | 122 | SR22 | B | 15 |
| Plaza B | 138 | SR38 | F | 2 (SYM refuses it for 3 and more) |
| Station | 123 | SR23 | B | 15 |
| Stock Room | 127 | SR27 | A | 15 |
| Times Square | 124 | SR24 | C | 15 |
| VIP Room | 132 | SR32 | A | 15 |
| The World | 125 | SR25 | C | 15 |
| Winter Plaza | 134 | SR34 | E | 15 |
| Winter Times Square | 136 | SR36 | D | 15 |

Every gate that stands in the starting room itself is open in every row (the winter rows lead to the winter rooms, as in SYM). Different from SYM: the ways in
the column "shut", no RANDOM, and no locks on Winter Plaza, Winter Times Square and Plaza B. I QUIT is one on one; Slobber Knocker, which starts in Parking, is no row.

### 7.3 Files

- A row's own: arena.pac, gimmick.pac (a code of its own), hctp.txt, manifest.txt, a VS picture (0.7 MB). A row of the sets A and B about 19 to 20 MB, C and D 18, Plaza B 11.
- Shared: `_hctp_weapons` (1 MB), `_sym_music` (27 MB) and, new, one folder for ambience and sounds (45 MB in place of 31 MB in each world; `amb` and `se` lines take
  `../<folder>/`, as `music` does: `hctp/audio.cpp` AudioLoad).
- In total about 260 MB for the rows and 73 MB shared. In play one row is loaded, as now.

### 7.4 Limits and menu (HCTP's 239aada5, read, not run)

24 rows and 24 gimmick.pac files (`kMaxGimmickPacs = kMaxBackstageRows`); in the release HCTP has 7 rows (`hctpworld` 30, `hctpworld31` to `34`, `hctpfountain` 35, `hctp36`) + SYM's 14 = 21 of 24 (hctp-effects, 25 Dec; the 9 written here before counted HCTP's seven single rooms and its two worlds, and the worlds replace the single rooms). Rows that share a world's files (`world=`) share its `gimmick=` code and its gimmick.pac: six files for SYM's six sets. Up to and including build m4 the game takes 24 rows and four submenus; from HCTP core's 2b038a0e (the build after m4) 48 rows and six submenus, all backstage mods together.

- `gimmick=`: four letters, each row its own. The game leaves a second row with the same name out of the gimmicks without a word, so the packer and
  `test/rows_check.py` refuse one. Taken: 78R0 to 78R6, 78WB, 78WF (HCTP), SY20 to SY38, SYWB, SYWC, SYWW, SYKT (our single rooms, worlds and test rooms). New: SR20 to SR38 (7.2).
- `hctp=` 100 to 199, the starting room, and no `menu=` line: the row lands in the submenu SYM, which its 14 rows fill exactly.
- 15 `start=` places (2 + 3 + 4 + 6): the row is offered for Single, 2-2, 3-3, 2-2-2, Triple Threat, Fatal 4 Way and Time Limit (c0140f81 on HCTP's branch, not built).
  Plaza B keeps its 2: ONE ON ONE only, with a line in the log.

### 7.5 Order of work

1. Trial builds of A and B: size, objects, effects, `geometry_check`, `pathcheck`, `start_check`.
2. The converter: rows and sets in `sym_tables.py`, shared sounds, the packer's rows and its limit. hctp-effects is told before the package changes.
3. All rows, then the games: each starting room once, every shut gate walked against, heap 40 for A, B and C.

### 7.6 Decided: the rows share their files (`world=`, HCTP's e903cc6f; read, not built or run)

A row's manifest may name the folder beside it that has arena.pac, gimmick.pac, hctp.txt and the sounds: `world=<folder>`. The row's own folder then has
manifest.txt (`hctp=` its starting room, `gimmick=` the world's code, `box=`, `start=`, `weapons=`, `load_weapons=`) and vs\. The 14 rows would need six
sets of files (A to F) in place of 14, some 105 MB in place of 260.

SYM Main, 24 Dec: the six sets through `world=`, not only today's three worlds and Plaza B (there Corridor -> Plaza is shut in one world, Corridor -> Locker Room and VIP Room in the other). First
the trial, as soon as a SYM build knows `world=`: symworld's files with rows that start in the Corridor, the VIP Room and the Locker Room. Only when that has
worked in a game are the 14 built. 14 full rows (7.3) are the fallback on paper, not built.

- **Room order:** e903cc6f moved the starting room to the front after hctp.txt was read, but SYM's code keeps its data by position (`g_sym`, `g_lights`,
  `g_glass` by `g_cur`): other rooms' gimmicks and lights. Potential fix 82b2de16 (HCTP core, not built): the starting room's lines are moved before reading. **A SYM
  build needs 82b2de16 or later before a set uses `world=`.** First test: symworld as data, one row starting in 120 and one in 132.
- One `key` with two lengths in a file: the first room read wins, so it would depend on the start. SYM's worlds have none (all `key` lines at the end, mods_9t).
- For the converter then: `spawn` lines for the first room as well (`build_world.py` leaves them out: they are its `weapons=`), every weapon of the world in each row's
  `load_weapons=`, one manifest and set-up picture per starting room, drawn with that room's own 20 models. HCTP's `world_rows.py` and `vs_picture.py` (65ed838c) do this for its rows.
- `gimmick=`: with shared files six codes, one per set of files, in place of the 14 in 7.2 (rows of one world carry its code).
- Done (25 Dec: SYM's own copy of `pack_combined.py` is gone, the one packer is `tools/hctp/pack_combined.py`, 48 rows from the build after m4): it takes such rows (world's folder along as rows/<folder>, also without a row of its own; one code per world; up to 24 rows as soon as one row has
  `world=`, else 8) and `test/rows_check.py --shared` counts them. Tried with a small made-up set, not with a real one. Needs HCTP's `pack_svrmod.py` of 65ed838c.
- Shared sounds: the converter puts them into `_sym_sounds` beside the rows, hctp.txt names them `../_sym_sounds/x.wav` (`amb`, `se`); in the package they are `sounds/sym/`
  (HCTP's e61c8d10, our `pack_combined.py`; tried with a made-up set; rows with `world=` on real sets: `svrmod_combined/b47d`). `layout=1` in the package's own manifest (settled: HCTP's 95_svrmod_package.md 9.5, 335b1544).
- The trial (three rows on symworld's files) must be one package with `rows=`: by layout 1 a mod with one row can't have `world=`, so the loose folders of a mod set won't do.
- The package then: HCTP's seven rows (hctpworld, hctpworld31 to 34, hctpfountain, hctp36) and SYM's 14 = 21 of 24. hctp-effects names HCTP's set after build 47 is tested.

**A step between (25 Dec):** all 14 starting rooms already lie in today's four sets (symworld 133 129 120 128 126 127 132; symcity 122 123 124 125; symwinter 134 136;
sym138), so 14 rows with `world=` need only manifests, set-up pictures and spawn lines for each world's first room. More ways stay shut than with the six sets of 7.1.
The trial package is made so (`test/rows_trial.py`, with the release's packer, row P5). **In the converter since 26 Dec** (`sym_rows.py`, called by `convert.py --worlds-only`; which world a row starts in: `sym_tables.ROWS`), no set made with it and row P5 not played yet. Tried on mods_10's worlds: start places, weapons and names of the 13 rows are the single rooms' own, `box=` differs by 0.1 at most.

**The rows for the release (25 Dec), in the menu's order.** Six are full (arena.pac, gimmick.pac, hctp.txt, sounds; the world's first room is their start), eight are `world=` rows.
Each row carries its world's `gimmick=`; `name=` and `row=` as in the single rooms' manifests, "Locker Room (SYM)".

| # | folder | row | hctp= | files | gimmick= |
|---|---|---|---|---|---|
| 1 | sym133 | Locker Room | 133 | world=sym120 | SRWA |
| 2 | sym129 | Boiler Room | 129 | world=sym120 | SRWA |
| 3 | sym120 | Corridor | 120 | full, set A | SRWA |
| 4 | sym128 | Outside Corridor | 128 | world=sym120 | SRWA |
| 5 | sym126 | Parking | 126 | world=sym120 | SRWA |
| 6 | sym122 | Plaza | 122 | full, set B | SRWB |
| 7 | sym138 | Plaza B | 138 | full, set F | SY38 |
| 8 | sym123 | Station | 123 | world=sym122 | SRWB |
| 9 | sym127 | Stock Room | 127 | world=sym120 | SRWA |
| 10 | sym124 | Times Square | 124 | full, set C | SYWC |
| 11 | sym132 | VIP Room | 132 | world=sym120 | SRWA |
| 12 | sym125 | The World | 125 | world=sym124 | SYWC |
| 13 | sym134 | Winter Plaza | 134 | full, set E | SRWE |
| 14 | sym136 | Winter Times Square | 136 | full, set D | SYWW |

**With today's four sets** (hctp-effects asks for it, 25 Dec: the package is 361 MB, A and B hold rooms twice; SYM Main decides): symworld, symcity and symwinter lie beside the rows as
data folders, in no row of their own, and keep their `gimmick=`. `world=symworld`: 133 129 120 128 126 127 132; `world=symcity`: 122 123 124 125; `world=symwinter`: 134 136; sym138 is full.
The folder names sym<room> stay for good: they are half of a room's online id.

**The choice of 25 Dec: four sets with a larger symworld, or six** (SYM Main agreed to build the first as a TEST set, `mods_9r`, by `test/nine_rooms.py`; today's symworld stays the
fallback; the 14 rows and their folder names are the same either way). Packed arena.pac + gimmick.pac, shared sounds stored once:

| form | sets | packed | against today |
|---|---|---|---|
| today's four | symworld (120 126 127 128 129 132 133) 14 MB, symcity (120 122 123 124 125 126) 15, symwinter (120 123 125 126 134 136) 15, sym138 10 | 54 MB, measured | - |
| four, larger symworld | symworld with 122 and 123 too: **120 122 123 126 127 128 129 132 133** (set A of 7.1), the other three as they are | 57 MB, measured | 2.5 MB more |
| six | sets A to F of 7.1, 120 123 126 lie in five of them | about 92 (e) | about 38 MB more |

One room stored once for several sets: not by a packer. arena.pac is one joined file, a room's object numbers, keys and collision in it depend on the set; the game would have to join
rooms while loading. Not for 2.3.0. All eleven in one set: 174 objects of 140, eleven rooms of ten.

Measured on the finished test set (`mods_9r`, 25 Dec, not in a game yet), today's symworld in brackets: arena.pac 15.2 MB of 17 (12.8), gimmick.pac 3.5 (2.9), both packed 16.6 MB (14.1),
so 2.5 MB more; 118 objects of 140 (76); 81 effects, 580,336 bytes unpacked (75, 567,680), the packer refuses above 793,596; 18 weapons (the same); 19 gates; 15 start places right; every
sound named is there and has the name and length of today's (the bytes differ by rounding, another conversion's volume; within one conversion the worlds' files are equal and are stored
once). Gate 121's fourth place has no floor, as in today's symcity.

**Decided 26 Dec (SYM Main): the larger symworld, nine rooms** (`sym_tables.WORLDS`; no set made with it yet). Counted in the final form by `test/world_count.py` without a conversion, its count for
the seven of today is mods_10's room by room: **115 of 140 objects** (118 in mods_9r, whose beams lay in the cars and whose bodies stood singly), 25 left, and nothing is added in a match. Motions 1147 KB
(seven rooms 1144, symcity 1166). arena.pac 15.2 MB of 17 and gimmick.pac 3.5 as measured in mods_9r; the new form's are measured as it is made. The converter stops above 140 objects or 17 MB. symcity 128, symwinter 137.

**Can a player reach every room SYM lets them reach?** From the disc's gate table (`sym_gates.of_room`), every gate both ways. In SYM each start but Plaza B reaches all eleven (from the two
winter rooms the winter pair stands for 122 and 124). No form gives that. "Backstage" = 127 128 129 132 133, the Stock Room, Outside Corridor, Boiler Room, VIP Room and Locker Room.

| start | today's four: never reached | larger symworld | six |
|---|---|---|---|
| 133 Locker Room, 129 Boiler Room, 128 Outside Corridor, 127 Stock Room, 132 VIP Room | 122 123 124 125 | 124 125 | 124 125 |
| 120 Corridor, 126 Parking | 122 123 124 125, **and the gate to the Plaza is shut in the starting room itself** | 124 125 | 124 125 |
| 122 Plaza, 123 Station | backstage | backstage | 125 129 |
| 124 Times Square, 125 The World | backstage | backstage | backstage |
| 134 Winter Plaza | backstage | backstage | 125 136 |
| 136 Winter Times Square | backstage | backstage | backstage |
| 138 Plaza B | all reached (SYM has no way out of it) | the same | the same |

Rooms never reached, added over the 14 rows: 58, 44, 35. With today's four the ways 120-122 and 126-122 are missing from the rows of symworld; the larger one keeps them and loses
only 123-124, the train. In symcity and symwinter the ways 120-128, 120-132, 120-133 and 126-128 stay shut in all three forms, except from the Plaza, the Station and the Winter Plaza
with six. Start places and match types are the same in every form.

**The Station's train with no Times Square behind it** (sym-rules, 2bcdc6bd, `re_sym_world.md` 2.6, read, nothing played). SYM has the case itself: a match with its backstage switched off
(a season match with stage 23). The train comes, stops and OPENS its doors, can be boarded, has no prompt (it never has one), and after its 600 updates shuts only when no doorway is taken,
nobody is inside and the car is solid again; then it leaves empty and starts over, no room change. So the larger symworld has an original to follow. **Ours:** written after it in 805acab4 (968dfe6e,
for the build after m4; not built, row V17); 4d091368 in m3 and m4 keeps the doors shut, which has no original. That SYM's rule for "backstage off" is taken for "room not in the set" is our inference: SYM's
rooms are all on the disc. In SYM the Station's gate to the Plaza is dead in such a match too, by the same switch: no reason to shut ours, the Plaza is in the set. An ordinary gate SYM
refuses has no arrow and the button does nothing, no sound, no message: as ours to a missing room.

### 7.7 What stays shut, row by row (difference to SYM)

From the disc's gate table and the rooms of each set. "Rooms away" = how many gates lie between the start and the nearest shut one. Every other gate is open
both ways. In SYM all of these are open.

| row | set | shut in this row, open in SYM | rooms away | rooms this row never reaches |
|---|---|---|---|---|
| Locker Room | A | Station -> Times Square (the train) | 3 | Times Square, The World |
| Boiler Room | A | Station -> Times Square (the train) | 4 | Times Square, The World |
| Corridor | A | Station -> Times Square (the train) | 2 | Times Square, The World |
| Outside Corridor | A | Station -> Times Square (the train) | 3 | Times Square, The World |
| Parking | A | Station -> Times Square (the train) | 2 | Times Square, The World |
| Plaza | B | Times Square -> The World (gate 125); Outside Corridor -> Boiler Room (gate 131) | 2 | The World, Boiler Room |
| Plaza B | F | none: SYM has no way out of it | - | - |
| Station | B | Times Square -> The World (gate 125); Outside Corridor -> Boiler Room (gate 131) | 1 | The World, Boiler Room |
| Stock Room | A | Station -> Times Square (the train) | 4 | Times Square, The World |
| Times Square | C | Corridor -> Outside Corridor (gate 119); Corridor -> VIP Room (gate 137); Corridor -> Locker Room (gate 138); Parking -> Outside Corridor (gate 128) | 3 | Stock Room, Outside Corridor, Boiler Room, VIP Room, Locker Room |
| VIP Room | A | Station -> Times Square (the train) | 3 | Times Square, The World |
| The World | C | Corridor -> Outside Corridor (gate 119); Corridor -> VIP Room (gate 137); Corridor -> Locker Room (gate 138); Parking -> Outside Corridor (gate 128) | 4 | Stock Room, Outside Corridor, Boiler Room, VIP Room, Locker Room |
| Winter Plaza | E | Station -> Winter Times Square (the train) | 1 | Winter Times Square, The World |
| Winter Times Square | D | Corridor -> Outside Corridor (gate 119); Corridor -> VIP Room (gate 137); Corridor -> Locker Room (gate 138); Parking -> Outside Corridor (gate 128) | 3 | Stock Room, Outside Corridor, Boiler Room, VIP Room, Locker Room |

- Every way is open in at least one row: the train in Plaza, Station, Times Square, The World and Winter Times Square; Times Square -> The World in Times Square,
  The World and Winter Times Square; the Boiler Room and the Corridor's other gates in the rows of set A and in Winter Plaza.
- The Station of sets A and E has the train but no Times Square. By the code of a47d0763 a player could board and never get off again. Potential fix 4d091368 (sym-code, not
  built): the train stands 600 updates with its doors shut and leaves. **Sets A and E need a build with it**, and a game: a player waits at the doors, log "the train stands, its doors shut".
- The starting room has all its weapons with six men too (SYM leaves those marked `h` out; `weapons=` has no such mark), as today.
- Also different from SYM: no RANDOM in the menu, and no locks on Winter Plaza, Winter Times Square and Plaza B (7.2).

## 8. The mod maker makes the rooms from their discs

(The user, 25 December: "only mod makers need the discs since they make the weapons into a mod to be used in .svrmods format". Players install a finished .svrmod and need
no disc: PLAN.md 21 and 22. This replaces the answer of 24 December, players convert for themselves. We put no converted file into the repo or the release zip.)

The one command is the Mod Maker chat's `backstage_discs.py` (branch backstage-discs, `docs/BACKSTAGE_DISCS.md`): it
calls each game's converter and packs with the shared packer (hctp-effects'; one game alone or both). SYM's half is `sym/convert.py`: `--check` first, then the run. Nothing here has been run from an installed Mod Maker yet.

### 8.1 What SYM's side needs

| | |
|---|---|
| the disc | a plain .iso of the European release SLES_512.83, or a folder with its files. 11 files are read, 137 MB: the program, `PAC/BG`, `GM`, `M`, `SE.PAC`, `ADS/BGM0/BGM005` to `BGM010.ADS` |
| from the maker's SvR 2011 | five files, only read: `pac/bg/bg78.pac` (the parking lot the rooms are built into), `bg/bgEtc.pac` (weapons), `gm.pac` (objects, effects), `m.pac` (which 2011 motions step where, weapon motions), `menu/MatchHD.pac` (set-up picture) |
| from an HCTP set | the seven weapons both games have and the cart's motions (`--hctp`; the user, 25 December). Without one the converter takes SYM's own: another mod, which online doesn't go together with the first |
| programs | Python 3 with numpy and Pillow, `svrmod.exe` with `rexmspack.dll`, vgmstream, ffmpeg (music and sounds only). The Mod Maker ships svrmod and vgmstream; its "Install what's missing" gets Python, numpy, Pillow and ffmpeg |
| our scripts | 118 files, 2.1 MB, by following every import: `sym/` (22), `hctp/`, `hctp/mot/`, and the converters beside them. **`tools/package.ps1` does not ship `sym/` yet** |
| settings | none. The command removes every `SYM_` and `HCTP_` setting before it starts the parts |
| time | the maker's conversion (three worlds, Plaza B, weapons, music, sounds): 462 seconds of work on 24 December, another converter running beside it part of the time; 1,744 with the waits for test games. All 14 single rooms too: 36 minutes with waits |
| memory | 706 MB at the peak, for symworld alone (108 seconds) |
| disk | the finished set 196 MB (412 files), the work folder 65 MB at its end (not watched in between). With all single rooms 457 MB (955 files) and about 90. The command asks for 400 MB free, with the single rooms 900 |

### 8.2 Before anything is written

`convert.py --check`; a real run asks the same (`sym_shape.py`). Its JSON has `state` and `warnings`, or `error`, one plain sentence. Main's rule of 24 December: makers have modded discs under the original's id, so a wrong checksum
is no refusal by itself. States: `original` (11 files right by size and SHA-256, 0.2 seconds), `changed` (our id, other files), `untried` (another
id), `unreadable` (a part of the image cannot be read). The second and third are converted when all of `sym_shape.py`'s 35 checks pass: each of the 14 rooms
has our parts and our objects, the vehicles, object records, acts, lights, weapons, sounds and the tables of the program are as on our disc, the six songs
can be played. Of the wrestlers' own moves only those the rooms use count.

| tried on 24 December | answer |
|---|---|
| our disc | original |
| another arena, another song, other winners' motions (one byte changed in each) | changed, go on |
| 4 KB of the Stock Room overwritten | changed; stops: room 27, its objects, the gates |
| our disc under another id, names of the tables wiped, tables moved | untried, go on (15 seconds) |
| the same with one gate spoiled, without the tables, without a song, without SE.PAC | untried; stops at gates, gates, songs, sounds |
| BG.PAC or the whole image cut off | unreadable |
| HCTP, SvR 1, Just Bring It | not SYM |
| a 2011 folder without `m.pac` | names the five files. Until today `m.pac` was not looked for |

The maker's 2011 files (`sym_2011.py`, 25 December; needs `hctp/match_file.py` of the merged line): only what the rooms take from them is compared with our copy:
the backstage area (`bg78.pac`), the backstage objects (`gm.pac` 78PK), the moves of weapon type 63 (`m.pac`), the weapons ours are like (`bgEtc.pac`). Different:
a warning, it goes on. Not readable: it stops and names the part. Tried: `bg78.pac` with one byte changed in a part that counts (warning), in a picture (none),
cut in half, and an empty `bgEtc.pac` (both stop). `MatchHD.pac`, the head of an effect's texture and the step sounds' lengths decide nothing and aren't compared.

After a finished run the set folder holds `made_from.txt`: a stamp of the disc's files and one of these 2011 parts. The shared packer puts it into the rows' manifests,
so that the lobby can say why two players' rooms differ. Our disc and copy: `0935d3de1c73bd39 fc3c4d559941333f`. Neither decides whether a room is offered.

### 8.3 Other releases of the disc

Only SLES_512.83 has been tried. We have no other image and download none. Main's rule (24 December): a version we have not tried is converted when
every check passes, with the words "This version of the disc hasn't been tried by us yet"; else the converter stops before anything is made and names
the disc's id. The checks are those of 8.2.

The four tables that come from the **program**, 2.3 KB in all, are found by what they hold (`sym_find.py`), never by an address:

| table | what it gives | address in SLES_512.83 (no code uses it) | found by form | held against the disc's rooms |
|---|---|---|---|---|
| `start_pos_tbl_stage` | where the men start round, for each stage | 0x388af0, 640 bytes | 40 rows of three small floats and a zero | in all 14 rooms the place stands on that room's floor, to within 1; at least three on a raised one |
| `start_pos_tbl_arena` | the places of 2 to 8 teams | 0x3884f0, 1536 bytes | 8 x 8 x 3 places at height 0 | as many teams as the row is for, apart from each other, each looking at the middle; eight in the last row |
| `tblGateStg` | a gate's stage and door | 0x3860b0, 58 bytes | the only whole run of 29 pairs | each door is an object of its room |
| `tblGateAct` | a gate's exit act | 0x386070, 58 bytes | the only run of numbers 15900 to 15919 | 29 of them |

The known content (by checksum) is looked for first, then the form. No place or more than one: it stops, it never guesses.

**None of this has seen a real other disc**, only our own made up as one (8.2).

**Numbers in our source that were read out of the program by hand.** They are used for any version, and no check can tell whether another one differs:

| where | numbers |
|---|---|
| `sym_sound.py` PLACE, BANKS, ENV, CODE_SE, FLOORS, SNOW | which sound banks a stage loads, its kind of place, its bed and the intervals of its street sounds, the sounds its own code starts |
| `sym_music.py` SONGS, WEIGHTS | the six songs and how often each comes |
| `sym_tables.py` ROT_ROOMS, TWO_MEN | rooms with the turning camera; the room for two men only |
| `sym_lines.py` LAMP, VEHICLES, the train's pieces, the drops of the Corridor | brake lamps, ids of vehicles, the order of the train's 14 collision pieces, areas |
| `sym_acts.py`, `sym_weapon_cart.py`, `sym_weapons.py` | act and weapon numbers |
| `sym_gimmicks.py`, `sym_fx.py`, `sym_stage.py` | what each object type and flag means |

Timing: everything is counted in SYM's updates, 60 a second for objects and sounds and 30 for motions and lights. The PAL disc runs its video at 50
or 60 Hz; whether an NTSC disc holds other lengths can only be seen on one.

### 8.4 The proof before release

1. An install as a maker gets it: the packed Mod Maker in a new folder, its own Python and ffmpeg from "Install what's missing", `PATH` without ours,
   no `SYM_`, `HCTP_` or `SVR2011_` setting. The scripts must come from that folder: the log names each.
2. The disc image and a copy of the five 2011 files, nothing of `E:\SvR2011 Work\sym`. While it runs, no file of the worktree or that folder is opened.
3. Three runs: SYM's disc alone, HCTP's alone, both.
4. The result against our own set, made from the same commit with the same choice (with or without HCTP), by SHA-256. Pictures and mp3 depend on the
   versions of numpy, Pillow and ffmpeg: our set is made with the maker's Python and ffmpeg. A difference left is named file by file, never waved through.
5. The same run twice gives the same files; a run stopped halfway and started again gives them too.
6. The package installs in the launcher and in Android's installer, and one match is played in a room of each set.

### 8.5 The same files on every PC (a condition for the rooms online)

24 December, the maker's command run twice with the merged scripts (sym-merge-hctp f6bb1918 with SYM's tools): normally, and with numpy, its matrix
library and Windows' sine and cosine held to what an older processor has. All 412 files are byte for byte the same; nothing had to be rounded.

| kind (hctp/match_file.py) | decides a match | same |
|---|---|---|
| stage (collision, move points), props, motions, hctp.txt, manifests, the 18 weapons' bodies | yes | yes |
| models of the stage, effects, pictures, sounds, music | no | yes |

One PC, one disc, one edition of 2011. Not tried: a second real PC, another edition of 2011. The seven shared weapons made from SYM's disc alone have the
same nodes and hit spheres as HCTP's, but for node 0's sphere of the pipe and the chair; the drawn models differ. How that counts is hctp-effects' and core's.

Found by comparing with the set of the old scripts: HCTP's corrected `hctp2jboy.py` and `build_room.moving_model()` both put a joint's own turn right, and
twice loses it (parts up to 90 degrees off in 9 objects of symworld, 30 each of symcity and symwinter). Since b266af05 it is done once; then all deciding parts
are the old ones again (the cart: three zeros with another sign). Weapons: no change.

### 8.6 Memory for effects (heap 40, 4,096 KB)

Worked out by core's rule (E:/SvR2011 Work/hctp/effects/fxest.py) from mods_9t's files, not measured; a whole match, the game's own pack included.

| set | KB |
|---|---|
| symworld / symwinter / symcity | 2,379 / 2,301 / 2,280 |
| symktrain, the single rooms | 2,109, 1,984 to 2,124 |
| the planned sets A, B, E of chapter 7 | at most about 2,730: every room's effects added up, though rooms share many (C and D are symcity and symwinter, F is room 138) |

**Sets and programs that go together** (sym-code, 25 December; by calculation, not played): HCTP's 4204321b changed what the field number 50 of a `doorpath` line means.
Sets up to mods_9t and package b47d are for programs without it (up to exe_s9 and HCTP's build 48); on a later one the gate views are 1.44 times too wide.
Sets made with the merged scripts (`sym_shots.py` FIELD_50) are for programs with it; on an older one the views are 1.44 times too near. Comparing old `hctp.txt` with new: this number differs on purpose.
**Before the next set:** the folder `SYM_HCTP_WEAPONS` points to is copied as it is, and the present one has no `break_hits=0` for the seven (sym-weapons, 25 December): they would break after 4 hits, and online the set would
not match one from SYM's disc alone. Make it anew with the merged tools (HCTP's aead6c22 or later, without `drop_hits`). Still old: the converter logs `its manifest.txt isn't the one HCTP's converter writes now`.

### 8.7 Open

- The same run with three parts side by side.
- `sym/` in the Mod Maker's package: only its .py files, without `test/`, `re/`, `survey/`. The maker's Python (3.14.8, numpy 2.5.4, Pillow 12.3.0) not tried;
  all parts import without their folder on the path, as it demands.
- The 14 rows in six sets (chapter 7) with `_sym_sounds`; the command makes today's four rows.
- The cart with SYM's own motions in a game.
