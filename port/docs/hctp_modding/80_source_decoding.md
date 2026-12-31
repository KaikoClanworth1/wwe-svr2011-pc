# Reading another game's rules, and turning them into a mod

This section is about the step before any converting: finding out **how a place behaves** in the game it comes from. What
sets an object off, what the man does then, how long it takes, what it costs him, where he can climb, how he falls, how a
vehicle drives. Models and motions can be converted without knowing any of this. A room that also *plays* right cannot.

HCTP (WWE SmackDown! Here Comes the Pain, PS2) is the worked example all through. Its full rules are in
`port/tools/hctp/re/re_play_rules.md` ("PR" below) and `re_hctp_rules.md` ("HR"). This file gives the method and a summary.

**Words used here**

| word | meaning |
|---|---|
| room / stage | one backstage place. HCTP numbers them: 30 Back Entrance, 31 Parking Lot, 32 Training Room, 33 Times Square, 34 Outside the Arena, 35 / 36 Fountain Square |
| object | anything placed in the room that can do something: a crate, a car, a switch |
| class | the program code an object runs. Many objects share one class |
| act | one numbered animation of a man or an object. "He plays 12014" = he goes into act 12014 |
| sub | a variant of an act (12014 has six) |
| pair act | one act with a part for each of two men (often a third for the object), started together |
| key (event) | an instruction stored inside an animation at a frame: a sound, damage, "go on with act N" |
| attribute | a number stored on each collision triangle. Walls you can climb have their own |
| whipped | running after an Irish whip, as opposed to running by himself |
| tick, frame, update | three different clocks, see "Clocks" in part 2 |

---

## 1. What it adds

SvR 2011's own backstage rooms hold a few parked cars, crates and grapple spots, and those behaviours are fixed in its code. A
room ported with its **rules** adds things 2011 did not have:

* objects that answer in their own way: whipped into it, hit, touched, or used with a button;
* pair acts at an object: shutting a man in a crate, slamming him into a truck, throwing him into a fountain;
* climbing from any wall that is marked for it, and high places to fight on;
* falls that hurt from a certain height, and being knocked off an edge;
* vehicles and moving things with real speeds: a motorbike, a forklift, a cart, taxis, a helicopter;
* chains: a switch opens a shutter, a cart rolls out, it hits someone, the shutter closes, the switch works again.

The rules are not a file you can copy from the source disc. Part is data (tables, animations, collision), part is only in the
program. A modder needs both. The output of this step is a **rule sheet** per object (template in part 2.4), and the numbers
from it go into the mod's `hctp.txt`.

---

## 2. How it was done

### 2.1 The order that worked

1. **Unpack the data.** `hctp_unpack.py` writes the room, object, and motion files to a folder.
2. **List what is placed in the room** (the placement table): id, position, turn.
3. **Look up each id in the object table:** its class and its parameters.
4. **Read the class's code** for what the parameters mean and what sets it off.
5. **Dump the acts the code names:** length, sounds, damage keys, what act follows.
6. **Read the collision attributes** and the code that acts on them (climbing, floors, edges).
7. **Read the general rules once:** strikes, whips, gravity, landing, pairing. They hold for every room.
8. **Write the rule sheet,** marking what was read and what was guessed.
9. **Play it,** compare, and go back to the code for whatever feels wrong.

Do steps 2 and 3 for the whole room before reading any code. Ten objects often come down to four classes.

### 2.2 Tools

| tool | what for | command |
|---|---|---|
| `tools/hctp/hctp_unpack.py` | disc to folders: `bg/` rooms, `gm/` object tables, `m/` motions | `py hctp_unpack.py <disc image or folder> <out folder> [room ...]` |
| `tools/hctp/hpac.py` | reads HCTP's two archive formats (DPAC, PAC) | used by the others |
| `tools/hctp/eedis.py` | the game program: find names, read functions, find who calls what. Needs the Python package `capstone` and `HCTP_ELF` set to the disc's `SLES_520.36` | `py eedis.py sym <text>`, `dis <name or address>`, `xref <name or address>` |
| `tools/hctp/hctp_props.py` | reads placements and object parameters; `KINDS` says which parameter is a model and which a collision | used by `build_props.py` |
| `tools/hctp/mot/hbank.py`, `hmot.py` | read motion banks and poses | used by `hctp2ymks.py` |
| `tools/hctp/hctp_weapon_acts.py` | lists weapon classes and their acts, with `--events` their keys | `py hctp_weapon_acts.py <disc image> --events` |
| `tools/hctp/room_view.py` | a room as a 3D page with objects, zones and collision marked | `py room_view.py <stage folder> <out>` |
| `tools/hctp/bank_check.py` | after building: every act, effect and sound the game code can ask for against what the mod holds | `py bank_check.py <mod folder>` |

Not in the tools yet: a printer for **all keys of an act**, and one for its **damage record** and **root motion**. Those were small
throw-away scripts. The formats are in 2.3, and a Mod Maker needs both (part 5).

**HCTP was unusually easy to read:** its program still carries the names of its functions (`CheckHammerObjNear`,
`MakeDrop`). Look for names first in any other game. Without them, start from the data: search the program for the address of the
object table or for an act number used as a constant, and work outward.

### 2.3 Where the rules are kept (HCTP's formats)

All values little-endian. Sibling games from the same maker use close relatives of these. The first SmackDown vs. Raw's rooms
were read with the same tools plus `svr1_room.py`, although its class numbers are its own.

| what | where in HCTP | layout |
|---|---|---|
| **placements** | room package, entry 50100, sub-entry 10000 | u32 count, 12 bytes, then 32 bytes each: position x y z (float), type (s16, low 15 bits), s16, turn x y z (radians), u32. Types 100-999 are objects, below 100 are particle emitters |
| **object table** | `GM.PAC`, GMMC / GOBJ, entries 10+s, 20+s, 30+s (s = room - 29) | three parts: a head with two counts; rows of {id, class, number of parameters, first parameter} (4 x s16); all parameters as floats, whole numbers too |
| **object models, collision, motions** | room package, entries 50101 (1000+ models, 2000+ collisions), 50102 (motions) | the parameters name them by number |
| **men's acts for objects** | `M.PAC`, MOT / GAME, bank 4 (general acts in banks 0-3) | motion bank, below |
| **wall attributes** | collision files (`HMD `): u32 count, 96 bytes per triangle | the last word of a triangle. Its low byte is the climb attribute, the next byte the floor material |
| **weapons on the floor, doors** | room package, 50000.txt | text: id, position, turn, act, letter (`w` weapon, `m` model or gate) |
| **damage records** | the program, `tblDefAtk` | 12 bytes per act, found by act number |

**Motion bank:** 256 bytes with the length of every key id; u32 count; 16 bytes per motion {number, data offset, data frames, 0};
then the data. The number is `act << 16 | sub << 8 | part`. **Part 0 is the man, 1 his partner or the object, 2 the next one.** So the list
alone shows which acts are pair acts: an act with parts 0, 1 and 2 at an object is two men and that object.

**Keys that carry rules** (first byte of a frame's data with the top bit set: a key block follows)

| key | does | why you need it |
|---|---|---|
| 0x30-0x33 (48-51) | go on with another act, sub, part | how the act ends: on his feet, lying, a loop |
| 0x01, 0x0A | jump to a frame of the same act | loops |
| 0x56 (86) | damage: to the partner if there is a pair, else to himself | the moment it hurts |
| 0x20 (32) | damage to himself | |
| 0x5F (95) | longer stun | |
| 0xC0 (192) | sound | exact moment of a crash or splash |
| 0x6F (111) | pad rumble | also a hint where the impact is |

### 2.4 What to find out: the rule sheet

One sheet per object. An empty line is a question still open, not a "no".

| question | where the answer is |
|---|---|
| **Place:** position, turn, how many | placement table |
| **Shape:** which collision blocks, which is only a zone | parameters, and which one the code adds to the room |
| **Who sets it off:** whipped, running himself, strike, running strike, weapon, falling, standing, a button | the class's test |
| **From where and facing which way:** zone, distance, angle | the same test |
| **What the man does:** act number, picked at random or by side | the class's reaction |
| **What his partner and the object do** | same start call: pair acts take one act number for all |
| **Where he is placed** when it starts, and does he pass through walls meanwhile | writes to his position and flags |
| **When it ends and how he is left** | keys 48-51, or a timer in the class |
| **Damage:** how much, to which parts, at which tick | key 86 plus the act's damage record |
| **Again?** once, after a pause, always | cool-down and "done" fields |
| **What it sets off:** another object, a weapon, steam, light, sound | ids sent to other objects |
| **Does the CPU use it** | does the test ask for a human player |

Plus **once per game:** gravity, landing, height that hurts, whip direction, what stops when a pair is broken.
Plus **per vehicle:** top speed, gain, loss, brake, turn rate, getting on and off, what it does to a man it hits, what a wall does to it.

### 2.5 Clocks: the most common mistake

| clock | speed in HCTP | counts |
|---|---|---|
| data frame | 30 a second | animation data |
| motion tick | 60 a second | how far an act has got. Tick = data frame x 2 |
| game update | **50 a second on the European disc** | object timers, speeds, gravity, cool-downs |

* The European disc runs its animations at true speed by counting 6 ticks in 5 updates. Speeds and timers are not corrected.
* So for **every number**, write down which clock it is in. "45" means 0.75 s as a tick and 0.9 s as an update.
* SvR 2011 runs its world 60 times a second and plays animation data at 30 frames, like HCTP. The port uses **update numbers as they
  are, once per 60 Hz update**, and converts only animation lengths (data frames x 2). Distances come out the same.

### 2.6 Coordinates

* 1 unit = 10 cm. **y points down**, so higher is more negative. Both games agree.
* A man at yaw 0 faces -z in both games.
* The port turns a room half round and moves it: `x' = dx - x`, `z' = dz - z`, one (dx, dz) per room (`build_room.py`, `ROOMS`). Everything
  taken from the source must go through this: zones, paths, start places and **every number typed into code**.
* An object's drawn turn and its rule turn can differ. `hctp.txt` therefore has `ry` (rules) and `mry=` (drawing).

### 2.7 Traps, with their cause

| what went wrong | why | rule |
|---|---|---|
| "Falls never hurt" was reported, and was false | only the fall and the normal landing were checked. The damage is in the act that **follows** a fall of more than 25 | follow every act to its last link before saying "none" |
| Pair acts seemed to deal 0 damage | read as if the thrower's previous act's record stayed in force. Starting an act loads its own record first | check the order inside the start routine |
| A height was said to have walls at every edge | assumed from how it looked | list the collision faces above the floor at each edge |
| A thrown man lands too short | his flight speed was ported, but the larger part of the way is **inside the animation** (its root motion) | always add up both |
| "He counts as whipped, so he hits objects at once" | a different test refuses him while he is still paired | read the whole test, not the one line that fits |
| An unplaced object id looked dead | it had no instance, but its row was read as plain data (car types, poles) | also search for readers of the table row |
| Acts played too fast or slow | ticks taken as data frames, or the other way round | 2.5 |
| Whoever ran at a thin wall from inside climbed it from outside | 2011 snaps a body to a face's front. The attribute was on the outer face only | accept a climb only from the side the man was on |

**Say how sure you are.** The notes mark every statement [C] read in code or data, [L] likely, [G] guess. It saved us each time something
felt wrong in play: the guesses were checked first. A rule read in code is still not proven in play.

### 2.8 From the rule sheet to the port (game side)

The rules are played by `src/hctp/`. For a modder the split is what matters:

| file | rules in it |
|---|---|
| `room_data.cpp` | reads `hctp.txt` |
| `state.cpp` | turns 2011's act numbers into "standing", "whipped", "lying". `HitMask` is the who-sets-it-off test |
| `act.cpp` | the only place that starts and ends a room act; damage a man takes from his own act (`kSelfDamage`) |
| `wallclimb.cpp` | attribute to climb act (`kRules`) |
| `whip.cpp` | whip direction; hooks `sub_8231C398` |
| `fall.cpp` | drops, landings, the height that hurts, dives |
| `interact.cpp` | the action button: what is in reach, and the prompt |
| `stuck.cpp` | a man whipped into a pair-act object (2011-style, see part 4) |
| `room30.cpp` to `room35.cpp`, `rides.cpp`, `moving.cpp` | the object classes, vehicles, moving collision |
| `follow.cpp` | how the CPU reaches other levels |

---

## 2b. Worked example: HCTP's rules in short

Numbers are HCTP's. "PR" and "HR" sections hold the detail, the addresses and the doubts.

**What sets an object off** (HR 1.1). Each object has a *mask*, a sum of the states it accepts:

| 1 | 2 | 4 | 8 | 16 |
|---|---|---|---|---|
| strike | running himself | whipped, or falling (act 660) | running strike | weapon strike |

* Mask 4: only a whipped or falling man (lockers, shelves). 12: also a running strike (cardboard). 13: strikes too (cars, fence, drums).
* **Never:** a man standing, walking, lying, in a grapple or in a pair act. A punch never knocks someone *into* an object.
* After a hit most objects rest for 60 updates.

**Four ways to start something** (HR 1.1-1.4)

| kind | test | examples |
|---|---|---|
| hit | the mask, and his body touching the object's shape | crates, cars, shelves, windows |
| button | press the action button, within 5 of the zone, stick pushed towards it within 30 degrees, no weapon in hand | switch, valves, cage panel |
| whip-pair | the **thrower** is at tick 50-56 of his whip, facing the object within 30 degrees, in its zone | crate, truck side; fountain with its own numbers |
| touch | his body inside the shape, whatever he does | steam |

**Objects: what happens** (PR 2.2, all rooms)

| object | set off by | the man | then |
|---|---|---|---|
| fence, drums, cardboard, pipes | mask 13 or 12 | 12014 (one of its variants) or 340 | falls down, stops blocking, some leave a weapon |
| crate (30) | whip-pair | pair act 12034, shut in | climbs out at tick 420, works again at 901 |
| truck side (31), fountain (35) | whip-pair | pair acts 12078, 12027 | |
| generator (31) | mask 13, his back to it | 12079, electric shock | lights dim, again after 300 |
| locker, toilet, shower (32) | mask 4 | 12071 / 12076 / 12086, held inside, let out by 12072 / 12077 | locker leaves its door as a weapon |
| car (31) | two hit zones, then a man hurt on its roof | 12014 | dented in three steps. **Never explodes** |
| taxi (33) | someone dives, falls or is hurt on it | others near it: 12015, or 660 up high | explodes, can set off the next taxi, leaves a tyre, drives again (PR 11.4) |

**Damage** (PR 8.5, 11.1, 13.4). A record holds head / body / arms / legs. It is dealt at the act's damage key, not at the start.

| case | record |
|---|---|
| crate pair act; locker; shower | 0 / 12 / 0 / 0 |
| whipped or running into the crate's side (act 664) | 7 / 7 / 2 / 2 |
| thrown off the bike, at tick 48 | 6 / 14 / 0 / 0 |
| shove with the cart | 4 / 4 / 4 / 4 |
| landing after a fall of more than 25 | 31 / 31 / 31 / 31 |
| most object reactions (12014, 340), the taxi's blast itself | none |

These are scaled by strength against stamina before they come off.

**Climbing** (HR 3, PR 3). There are no climb spots. A man **runs** into a wall, the wall's attribute picks the act.

* Own run and whipped run can have different acts: a whipped man is thrown up the wall.
* He stays where the wall stopped him and turns to face it. The act's own root motion lifts him.
* Gravity, and for some acts wall contact, is off until his next act.
* About a dozen attributes matter in rooms 30-36, for example 0xFB crate side, 0xDF cage panel, 0xE0 ladder, 0xDC truck (HR 3.2 lists all).
* Ways down are few and per room: one jump-down zone, ladder tops, poles, or walking off an edge that has no wall.

**Falling** (PR 8.6, 11.1)

* Every man falls at 0.09 a step, added before the move (PR 8.7). The 0.08 set at creation is never used. In phase 111 of a jump his own last
  downward movement is added as well, so he drops much faster. The sideways speed stays whole in the air, and is multiplied by 0.8 each step on the ground.
* Rooms 30, 31 and 33 each have an own edge test: one push off the edge, then act 660. A partner is let go.
* Landing: more than 25 below the start of a 660, or of a jump or dive: act 676, which hurts. Otherwise no damage.
* Walking off where there is no edge test: a normal landing (285), no damage from any height.

**Pair acts** (HR 5.5)

* Both start in the same update with the same act number, parts 0 and 1, usually put on one spot. The animation keeps them apart.
* The pair ends when **either** one changes act. Only then can objects touch them again.

**Vehicles** (PR 10.2-10.4). All speeds per update.

| | motorbike (31) | cart (34, 35) | forklift (31) |
|---|---|---|---|
| on / off | action button | a weapon: pick up, let go | action button on, again off |
| speed | gain, roll loss, brake and top speed are parameters of its table row | walks and runs with the man | see PR 10.4 |
| against a man | hits him; or grab, drag, throw | shove; from in front he is put into it | pushes; drops its crate on him |
| special | dragging limits it to 0.65 | rolls on alone with him inside | a new crate at the supply zone |

**The throw off the bike** (PR 10.2b) shows why both halves count. Released at tick 45:

* speed part: 2 x the bike's step, 12 updates in the air, then sliding: 32 x the bike's speed in all (20.8 at 0.65);
* animation part: 23.4 forward and 11.0 aside, whatever the speed;
* together 44 forward at 0.65. The speed part alone would be less than half.

**Whips** (PR 7): one of 8 directions, from the thrower's stick at tick 20. Nothing aims at objects.

**CPU** (PR 4): it presses the same buttons and runs into the same walls as a player. HCTP ships a map per room, areas with links and
costs, that tells it the way.

---

## 3. What is in the mod

The rules themselves are in the game. The mod carries their **numbers**, as lines of `hctp.txt` (plain text, one item a line, parts
split by spaces, 2011 coordinates, radians). This is the full list of what the rules read. Models, effects, sound, doors, weapons
and motions have their own sections.

### 3.1 Lines

| line | fields | default if missing |
|---|---|---|
| `climbattr <0 or 1>` | 1: climbing comes from wall attributes | 0 |
| `comrides <0 or 1>` | 0: the CPU never gets on a vehicle | 1 |
| `key <act> <data frames>` | length of each motion in the mod's bank; the rules time themselves by it | a fixed guess per use; 300 frames for a man's act |
| `weapon <object id> <weapon> <x> <y> <z> [yaw]` | what an object leaves behind, and where. Weapon: a folder name of an own weapon. **A stock number is read but never dropped by an object** | nothing is left |
| `steam <id> <valve id> <x> <y> <z> <dx> <dz> <length> <half width> <half height>` | a jet that burns while its valve is open | |
| `pole <id> <x> <y> <z>` | top of a pole you can climb | |
| `heli <data frame> <x> <y> <z> <yaw>` | flight path, one line per point, at least 2 | no flight |
| `prop ...` | an object, 3.2 | |

Examples (numbers made up):

```
climbattr 1
key 12686 118
weapon 218 my_barrel 135.00 -30.00 -540.00 0
pole 517 40.00 -76.80 -470.00
```

### 3.2 `prop`

`prop <name> <id> <kind> <attribute> <x> <y> <z> <ry> recs=.. tris=.. [more]`

| field | type | meaning |
|---|---|---|
| name | word | for the log |
| id | whole number | the source game's object id. Some ids are known to the code (part 4) |
| kind | word | which behaviour, 3.3 |
| attribute | 0-255 | byte on its collision triangles; tells the game which object he touched. The converter counts up from 160 (0xA0) |
| x y z ry | numbers | place and rule turn |
| `recs=` | list | its records in the object package |
| `tris=` | list | its triangles in the room collision, taken out when it falls |
| `box=` | x0,x1,y0,y1,z0,z1 | outline of its solid shape. Without it only a touch counts |
| `zone=` | same | where a button press or a whip counts |
| `h<n>=` | same | a further shape that a parameter names by number |
| `p=` | numbers | the class parameters in the source's order, counted from 0, 3.3 |
| `m=` | list | its models, same order as `recs` |
| `still=` | list | records no motion places: put in place at the start |
| `mry=` | radians | drawing turn, if not `ry` |
| `off=1` | | starts without collision until something turns it on |

Example (made up): `prop shelf_1 440 rack 171 92.0 0 -402.0 1.5708 recs=12 tris=401,402 box=88,96,-18,0,-410,-394 p=1284,90,0,2071 m=1284 h2071=86,98,-18,0,-412,-392`

### 3.3 Kinds, and the parameters the game reads

Not every parameter in `p=` is used. These are. "Object act n" is a motion of the room's object bank. "Man's act" is the source
number, 12000-12099.

| kind | set off by | parameters read (index: meaning) |
|---|---|---|
| `stack`, `throw`, `drums` | mask 13 or 12 | 3: object act of the fall; 4, 5: fade starts at, lasts |
| `repeat` | mask 13, again and again | 3: object act; 13: pause (default 60) |
| `car` | mask 13, then a man down on the roof | 7: roof shape; 8, 9: the two hit shapes; 10-13: object acts |
| `power` | whipped | 1: shape; 2: man's act (12079); 13: pause (300) |
| `hammer` | whipped into `zone=` | 7: pair act (12078) |
| `crate` | whipped, or runs into it | none: fixed acts |
| `locker` | mask 4 | 2, 7: man's act in, out; 3, 4, 8, 9: object acts of the two doors; 6: shape |
| `toilet` | mask 4 | 1: shape; 5, 7: man's act in, out |
| `shower` | mask 4 | 1: man's act; 4: shape; 7: object act |
| `rack` | mask 4 | 1: object act; 3: shape. Takes `fade` / `rackweapon` items within 3 units along |
| `fade`, `rackweapon` | their rack | 3: object act; 5: fade delay (30, `fade` only) |
| `tv` | mask 4, or the wall beside it breaking | 2, 3: object acts |
| `brokenwall` | mask 12, third hit opens it | 2: shape; 6: object act |
| `sandbag` | strikes, whips | 3: push by a strike (2.0); 5: by a whip (1.5) |
| `treadmill` | button | 2: reach (6); 6 and up: object acts by level |
| `window` | mask 4 | 5: shape |
| `lion` | his own run | 2+3, 4+5, 6+7: shape and man's act for each side |
| `fountainthrow` | whipped, within 24.5 of the middle of `zone=` | none |
| `switch`, `valve`, `wall`, `roof`, `shutter`, `cart`, `collision` | button, touch, or each other | none: room 30's cycle, fixed |
| `movecar` | drives by itself | 3-5: ids of its path points (`path`); 6: longest wait (200) |
| `traffic` | drives by itself | 1: id of the lane's end (`anchor`); 2, 3: first and last car type, 540-543; 4: first wait (300) |
| `forklift`, `boxsupply` | button; a drive-in zone | forklift 4, 5: object acts of the crate; supply 1: shape |
| `bike` | button | 0: top speed (1.3); 1: gain (0.02); 2: roll loss (0.01); 3: brake (0.02); 4: turn, degrees (4.5) |
| `pushcart` | button | none |

---

## 4. What is data, and what is still hard-coded

**Already data:** place, shape and turn of every object; the parameters above; drop weapons; steam, poles, the helicopter's path; motion
lengths; the bike's driving numbers.

**Hard-coded.** Each of these must become data before a modder can do the same with their own room.

| what | where | should become |
|---|---|---|
| Which behaviours run at all depends on the **room number** (30-36) | `hctp_room.cpp`, `roomNN.cpp`, tests like `HctpRoom() == 33` | every kind works in every room |
| Attribute to climb act | `wallclimb.cpp` `kRules`, 17 rows | `climb <attribute> <own run act> <whipped act> <flags>` lines |
| Who sets an object off: fixed per kind, and by object id for the cardboard (202: 12, all others 13) | `hctp_room.cpp`, `roomNN.cpp` | a `mask=` field on `prop` |
| Fall acts and fade times by object id (202, 206, 209, 218) | `room30.cpp` `FallKey`, `UpdateFall` | parameters 3-5, as the other rooms have |
| Damage from object acts, 4 rows | `act.cpp` `kSelfDamage` | `damage <act> <head> <body> <arms> <legs>` lines |
| Damage of bike and cart | `rides.cpp` | the same lines |
| Edges that throw a man off (30, 31, 33) | `fall.cpp` `OverDrop30`, `31`, `33` | `edge <box> <push x> <push z> <speed>` lines |
| Height that hurts (25), landing acts 285 / 667 / 676, loss 31 | `fall.cpp` | one `fall` line, with these as defaults |
| Whole switch - shutter - cart cycle, with act numbers and the cart's end | `room30.cpp` | a small list of steps: "when A, play B, then set off C" |
| Jump-down zone and ladder tops, as 2011 coordinates | `interact.cpp`, `room30.cpp` | `jumpdown` and `laddertop` lines |
| Car types: size, speed, blast, wreck time | `room33.cpp` `kTaxis`, 4 rows | `cartype` lines |
| Where objects turn see-through (202, 218, 340) | `objects.cpp` | a `see=<box>` field on `prop` |
| Pole, helicopter, forklift and pushcart act numbers and speeds | `room33.cpp`, `room31.cpp`, `rides.cpp` | parameters |
| Timings of locker, toilet, shower, crate | `room32.cpp`, `room30.cpp` | parameters |
| A route and trigger for the CPU's ride (room 31) | `follow.cpp` | `route` lines |
| Which act number becomes which key (12000 + n to 12600 + n, 12500 + n to 12800 + n, 12700 up for objects) | `hctp.h`, the converter | own act names or a map in the mod |

The first five rows matter most. With them, a new room made of known kinds would need no code.

**Where the port differs from HCTP on purpose**

* Climbing also works by walking or holding the stick into the wall, not only by running. HCTP: running only.
* A man whipped into the truck's side or a fountain sticks to it, stunned. The pair act plays when he is grappled there, as with
  2011's own backstage objects. HCTP starts the pair act during the whip.
* A man whipped into room 30's crate plays HCTP's run-in act (12032). The pair act follows only if he is grappled while going in.
* Weapons can go through doors, and so can the bike and the forklift.

**Not matched yet** [read in the code]: the generator ignores which way he faces, and answers only a whipped man; `fall.cpp` adds 0.08 a step, while HCTP
uses 0.09 (PR 8.7).

---

## 5. How it fits a `.svrmod`

A `.svrmod` is a zip of one mod folder. A backstage room is `type=backstage` (`BACKSTAGE_MODS.md`). The rules add **one file**,
`hctp.txt`, beside `manifest.txt`, `arena.pac` and `gimmick.pac`. The line `hctp=<room number>` in the manifest turns the rule code on.

**Nothing from the source game belongs in a shared package.** The converter reads the player's own disc. A package made from a
modder's own models and motions can be shared as it is.

**What the Mod Maker would ask for**

| step | field or picker | preview |
|---|---|---|
| pick an object in the 3D room | kind, from a list with plain names ("Shut-in locker", "Breaks when hit") | its shape in colour |
| who sets it off | tick boxes: whipped, running, strike, running strike, weapon, button | |
| zone | drag a box; facing arrow and angle for button and whip-pair | drawn in the room |
| the man's act, partner's act, object's motion | motion pickers | both men and the object together, with a time bar |
| how he ends | on his feet, lying, held until | last frame shown |
| damage | four numbers and the tick; a marker on the time bar | |
| again after | seconds, shown also as updates | |
| leaves a weapon | weapon picker and place | |
| climb walls | paint the wall, pick a climb | man at start and end of the climb |
| edges and fall height | draw the edge; one number for the room | |
| vehicle | top speed in km/h with the unit value beside it, gain, brake, turn | test drive |

For someone **porting** a room, it should also have a source inspector: the list of placed objects with class and parameters,
all keys of an act on a time bar, its damage record, its root motion as a path on the floor, and wall attributes in colour. Those five
views answer most lines of the rule sheet without reading any code.

**Checks before packing**

* every act and object motion named exists in the mod's bank, and has a `key` line (`bank_check.py` does this for HCTP rooms);
* a pair act has a part for both men, and the object's part if it moves;
* every act ends: on his feet, lying, or released by a timer. A loop with no way out locks the match;
* a climb ends on a floor, and its height fits the wall;
* a zone can be reached: not inside a wall, not above the floor's height;
* `box`, `zone` and `h` have their smaller number first;
* a drop weapon is an own weapon of the package, not a stock number;
* `ry` against `mry`: show the front of the object so a half turn is seen.

**Limits**

| what | limit | why |
|---|---|---|
| object attributes | 160 upward, at most 255, so **96 objects with collision**; fewer with `climbattr 1` | one byte, and climb bytes 0xD9-0xFE share it |
| own acts | the ranges 12500-13199 | the state reader takes these as room acts |
| men | 8 slots in the rule code | |
| climb attributes | a byte not used by 2011's own walls in that room | |

Memory, model slots and weapon places: see the rooms and weapons sections.

**With other mods:** the rules work only while this room is played. They change no moves or superstars. A mod that replaces the acts
285, 443, 476, 660-667 or 676 changes how falls look and end here too.

**Online:** both players need the same `hctp.txt`, because it decides positions and damage. Random choices come from one shared number
series that starts afresh with each match, so both sides draw the same. A new rule must use it (`RoomRand`) and never the system's own.
Played online: not claimed here.

**Backstage mods are switched off in the public game** (`BackstageModsOff` in `src/no_mods.h`). Private test builds turn them on with
`SVR2011_TEST_BACKSTAGE_MODS=1`. Until that changes, a package like this installs but does not play.

---

## 6. State

| what | state |
|---|---|
| HCTP's rules in the notes | read from code and data. Not checked against the running original |
| Totals for the bike throw, some paths and heights | worked out by our own scripts from those numbers |
| Falls off the truck and the upper floor of room 30, with damage | seen in test runs with an aid (build 41) |
| Pole: climb down, jump, jump by itself | seen in test runs with an aid (build 41); a fault at the pole's foot is open |
| Bike throw | played once with an aid; the **distance** is a potential fix, not run yet |
| Taxi explosion with the numbers above | written, not run |
| Reading method on a second game | used for two rooms of the first SmackDown vs. Raw; other games not tried |
| `hctp.txt` as a format | used by all HCTP rooms. No editor writes it yet, only the converter |
| The lines proposed in part 4, the Mod Maker fields in part 5 | proposals, nothing written |

**Where to read on**

| topic | notes in `port/tools/hctp/re/` |
|---|---|
| object classes, file formats | `re_gimmicks.md` 0-2 |
| triggers, every placed object, climbing, how acts end | `re_hctp_rules.md` 1, 2, 3, 5 |
| buttons, objects at a glance, high ground, CPU | `re_play_rules.md` 0-4 |
| falls and damage | `re_play_rules.md` 8.5, 8.6, 11.1 |
| vehicles, thrown men, cars and taxis | `re_play_rules.md` 10.2-10.6, 11.2-11.4 |
| 3, 4 and 6 men, start places | `re_play_rules.md` 12 |
| weapons | `re_play_rules.md` 13, `re_weapons.md` |
| how 2011 itself stores a man's state | `re_fighter_2011.md` |
