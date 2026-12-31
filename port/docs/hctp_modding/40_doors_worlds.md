# Doors, door scenes and joined rooms

Checked against branch `hctp-full-fix` at 3b85bd58 and the mod set `mods_b43` (23 Dec 2026).
Marks: **[L]** likely, **[G]** guess. Everything else was read in the code, the converter or the built files.

Words used here:

- **HCTP**: SmackDown! Here Comes the Pain (PS2), the game the rooms come from.
- **World**: one backstage mod that holds several rooms you walk between. A **row** is its line in the BACKSTAGE menu.
- **Gate**: a place where a wrestler can leave a room. It may have a door, or be an open way (a road, an alley).
- **Leaf**: the part of a door that swings. A double door has two.
- **Leaver**: the wrestler who used the gate.
- **Exit act**: the animation the leaver plays at the gate.
- **Bank / key**: the bank is the file inside `gimmick.pac` that holds the room's animations. A key is an animation's
  number in it. **Track 0** is the wrestler, **track 1** the object that moves with him.
- **Update**: one step of the game, 60 a second. **Act frame**: one frame of an animation, 30 a second. One act frame is
  two updates. The `door`, `doorcam` and `doorpath` lines count in act frames.
- **Unit**: 10 cm. **y points down**: y -30 is 3 m up.
- **Yaw**: a turn in radians. A wrestler at yaw `a` faces `(-sin a, -cos a)` in x and z, so yaw 0 faces -z.

---

## 1. What it adds

SvR 2011 plays a backstage brawl in one room. With this:

- One menu row can hold several rooms, joined by gates. The match goes on through all of them.
- A player who stands at a gate sees a prompt, for example `Y  GO TO PARKING LOT`. The button is named as on the player's
  own controller.
- The leaver plays a real door animation. The door is shut, opens as the wrestler pushes or pulls it, and falls shut again.
- Each gate has its own camera shot. The screen fades to black, and everybody is in the next room when it fades in.
- Everybody travels, up to eight places. Nobody is left behind.
- Each room remembers its state while you are away: broken things stay broken, weapons lie where they were left.
- A weapon in the hand goes along. It is not drawn during the door animation.

Two worlds exist:

| Mod | Rooms, the starting room first | Gates |
|---|---|---|
| `hctpworld` | 30 Back Entrance, 31 Parking Lot, 32 Training Room, 33 Times Square, 34 Outside the Arena | 8 |
| `hctpfountain` | 35 Fountain Square, 31, 30, 32 | 6 |

### The gates

| Gate | Room | Leads to | Leaf | Exit act: HCTP's / our key |
|---|---|---|---|---|
| 202 | 30, upper walkway | 203 | single | 15900 / 12900: pulls the door |
| 203 | 32 | 202 | single | 15907 / 12907: the same motion |
| 204 | 30, upper walkway | 205 | double | 15902 / 12902: pushes both leaves |
| 205 | 31 | 204 | double | 15902 / 12902 |
| 206 | 31 | 207; in the fountain world 208 | none | 15919 / 12919: looks back, walks out |
| 207 | 34 | 206 | none | 15919 / 12919 |
| 208 | 35 | 206 | none | 15919 / 12919 |
| 209 | 34 | 210 | none | 15909 / 12909: runs out |
| 210 | 33 | 209 | none | 15909 / 12909 |

HCTP's gate 201 leads back to the arena. Being built (29 Dec): the arena is loaded there as the next match, with the rooms in its file for the way back; see the last section of `docs/BACKSTAGE_ACCESS.md`. Not played yet.

### The travel rules

| Rule | HCTP | This port |
|---|---|---|
| Who can start a gate | anyone; the COM only by its virtual button | **players only** (the user's choice, 22 Dec) |
| Button | Square | Y, the button for every backstage object |
| Reach | 10 on each axis | 16 in x and z, 10 in height (2011's walls hold a man further off) |
| State needed | walking or standing | on his feet: standing, walking or running |
| Who travels | everyone | everyone |
| The others during the scene | hidden and frozen | stand still where they were; from build 43 not drawn |
| Camera | a moving shot of its own per exit act | from build 43 HCTP's own; before that one fixed shot per gate, made for the port |
| Facing on arrival | toward the opponent | all face into the room |
| Held weapon | hidden, and deleted with the old room | hidden, then **goes along** (the user's wish) |
| Motorbike | hidden and frozen: anywhere once it has been ridden, before that only less than 30 from the gate. Its painted shadow stays, and so does the tail lamp's short afterglow | written the same, not built; the one the leaver rides stays seen (ours) |
| Forklift and crate | not drawn during the whole scene, wherever they are; a driver's stops at once, with no act for getting off | written the same, not built; the one the leaver rides stays seen (ours) |
| Sounds in the scene | silent | the door's own sounds for a gate with a leaf; open ways silent |
| When fighting starts again | 30 updates after loading | after the fade-in, plus 30 updates |
| Gate 209 | must be unlocked (hide item 11, bought in the shop) | open from the start: 2011 has no shop to buy it in (decided 24 Dec) |

**Bike and forklift: decided, not written.** The user allows them between rooms 31, 34 and 33 only. No code exists yet.

---

## 2. How it was done

### 2.1 Where the source game keeps it

| What | Where in HCTP |
|---|---|
| Gate places | the room's `50000.txt`, entries of type `m`: id, position, rotation |
| Where a gate leads, and its exit act | tables in the program: `0x419FB0` and `0x419F90` |
| Arrival places | eight offsets in the program: `0x41A180` (x) and `0x41A1A0` (z), then 33 further into the room |
| Rules | the program's classes `CGate4` and `CMoveStage` |
| Exit acts | motion bank `MOT_GAME/00004.bin`, 15900-15919 |
| Door models | the room folder, 03020 / 03030 / 03040 / 03050 |
| Fade | event 18 inside the exit act |

`port/tools/hctp/re/gate/gate_tables.py` prints the tables. The full research is `port/tools/hctp/re/re_doors.md`.
Its text on arrival facing is corrected by `re_play_rules.md` 12.3.

### 2.2 The tools

For a player, or the Mod Maker:

```
py port/tools/backstage_port.py convert --game hctp --src <ISO or extract folder> --item hctpworld
   --pac11 <2011 game folder> --out <Mods\Backstage\hctpworld>
```

Under it, for work on the converter:

```
py port/tools/hctp/build_world.py <HCTP unpacked> <2011 pac folder> <work folder> <mod folder> [30,31,32]
```

The first room of the list is where the match starts. A gate to a room that is not in the list is left out.

| File in `port/tools/hctp/` | Its part |
|---|---|
| `build_world.py` | runs everything; writes the `room`, `behind`, `door`, `doorcam`, `doorpath` and `spawn` lines and the manifest |
| `door_shots.py` | reads HCTP's own door cameras from the disc and writes them as `doorpath` lines |
| `world_stage.py` | puts all rooms into one `arena.pac` |
| `build_room.py` | room offsets, the motion bank, the door keys (`DOOR_LEAF`, `DOOR_KEYS`, `door_keys`) |
| `build_props.py` | converts the leaves and writes their `prop` lines |
| `hctp2jboy.py` | model conversion: bones and palettes |
| `mot/hctp2ymks.py` | animation conversion |
| `bank_check.py` | stops the build when a named animation, effect or sound is missing |
| `part_check.py` | checks each moving part's bone, and each leaf shut and wide open |

### 2.3 Joining the rooms

All rooms lie in the **same place**, one over the other, where 2011's own parking lot is. Only the current room is shown
and solid. Rooms side by side were tried first: 2011's match camera does not look outside the stock backstage.

What each room gets:

| Thing | How rooms are kept apart |
|---|---|
| Stage models | room k has model numbers 20k to 20k+19 |
| Textures | names get the room's number in front |
| Collision | one shared list; each room knows its first and last triangle |
| Objects | numbers from 1000 on, room after room |
| Object animations | each room has its own first key: 12700, 13000, 13200 ... (never use 13100 to 13139: 2011 has motions of its own there, and the game plays those instead) |

Unused stock models become empty ones, and textures that only they used are removed.

What the game does at a room change (`SwitchRoom` in `port/src/hctp/world.cpp`):

1. Stops the old room's effects and machine sounds.
2. Lifts the old room's collision far away (`RoomCollision`) and turns off its climb spots (`RoomSpots`).
3. Stores the old room's running state and hides its objects.
4. Brings the new room's state, objects, collision and climb spots back.
5. Puts back the new room's weapons, or on the first visit puts them down (`Visit`).
6. Moves the fight box to the new room (`SetFightBox`).

`HctpWorldVisibility` in `port/src/hctp_room.cpp` shows and hides models after each stock update. It calls the game's
`sub_8252FF40` for stage models and `sub_824B4198` for objects.

On a restart of the match, `PutBackRooms` first restores all collision, because 2011 keeps the stage loaded.

### 2.4 The door leaf

A leaf is an ordinary moving object with a bone at each hinge.

- It stands at the gate's place. Its resting pose is a one-frame animation, "shut".
- Objects play track 0, but the source has the leaf on track 1 of the exit act. So the converter copies that track to a key
  of its own. The first frame alone becomes the resting key.

| Key | Copied from | Use |
|---|---|---|
| 12920 | 12900 track 1 | gate 202 opens |
| 12927 | 12907 track 1 | gate 203 opens |
| 12922 | 12902 track 1 | gates 204 and 205 open |
| 12937 | 12900 track 1, first frame | single leaf at rest |
| 12936 | 12902 track 1, first frame | double leaves at rest |

The code plays the leaf's key and the leaver's act in the same update, so hand and door stay together.
Leaves have no collision. The exit act ignores walls, so it can pass through the opening.

### 2.5 The door scene, step by step

`UpdateWorld` in `world.cpp` starts and ends it. `port/src/hctp/doorscene.cpp` runs it.

1. **Trigger.** A player on his feet at a gate presses Y. An object in reach, or a ride he sits on, gets the button first.
2. **Start.** The leaver is put on the gate's point and plays the exit act. The leaf starts. The others stand and are held
   in place.
3. **Camera.** The shot takes over the view. The game's HUD and our overlays are hidden.
4. **Everything stops.** Every wrestler's input is cleared before each update. No hit or grab counts.
5. **Weapon.** What the leaver carries is not drawn.
6. **Fade.** It starts at the frame in the `door` line, or 18 updates after the body is 20 units past the gate,
   whichever comes first. The room's ambience fades with it.
7. **Black.** The leaver is stood up, and the code waits up to 12 updates for the body to be back at the wrestler's own
   place. Then everybody is moved and the rooms are switched. The leaf goes back to its resting key.
8. **Arrival.** Each wrestler `i` stands at place `i` of the other gate. The code checks until all hold: within 5 units and
   standing for 5 updates in a row. It gives up after 60 and logs an error.
9. **Fade in.** 15 more black updates, 20 updates of fade, then 30 updates before anyone can act.
10. **Pause.** No gate works for 90 updates after the switch.

A scene can never last more than 600 updates.

Where it hooks the game:

| Address | Use | File |
|---|---|---|
| `sub_82227150` | writes the shot's eye and direction into the scene view; also scales it for a wide shot | `match_types.cpp` |
| `sub_82238F28`, `sub_8222F678` | drop every hit and grab during a scene | `hctp/room30.cpp` |
| `sub_824B91C0` | called to play an object's key (the leaf) | `hctp/objects.cpp` |
| wrestler input +48, +52, +56 | cleared before the game's update | `doorscene.cpp` |
| weapon +1248, its model +224 | the drawn strength of the carried weapon | `doorscene.cpp` |

### 2.6 The camera shots

**HCTP's own.** Each exit act has a moving camera on the disc. `door_shots.py` reads it at build time, puts it at the gate and
writes `doorpath` lines. The game goes straight from one line to the next. Nothing of it is kept in the repository.

HCTP draws a piece behind each gate only while such a camera runs: a corridor, a street, a skyline. The `behind` line names it.
See the rooms section (2.3c) for the model and `re_behind_gates.md` for the research. Both lines need build 43; older builds
ignore them.

**The fallback.** The `doorcam` lines were made for the port, before HCTP's own cameras were found (23 Dec 2026). They play in
older builds, and at a gate without `doorpath` lines. Each gate has one fixed shot, worked out offline:

- the opening and the whole body are in the picture from the trigger until the leaver is through;
- no wall, prop or parked car stands between the camera and either of them.

The search and check scripts are **not in the repository**. The results are the table `DOORCAM_GATE` in `build_world.py`.

About the last number, the field of view:

- It is a number, **not** the true angle. More is wider. 56 is HCTP's own door shot, 27.6 degrees high; 50 is 24.3.
- 2011's own lens backstage is 17 degrees high [C, sub_822F2A38], about the number 35. (Up to build 48 the code took it for 23
  degrees and the number 50, so every shot stood 1.44 times too near.)
- **Wider than the game's lens:** the view is widened.
- **Narrower:** the camera moves closer along its own line instead, so the target keeps the size the number asks for.

A gate without a `doorcam` line gets a simple standard shot. It is pulled in front of the first wall in the way.

### 2.6a The motorbike and the forklift (written for build 46, **never built or run**)

HCTP leaves both in the parking lot. Taking them along is the user's addition: rooms 31, 34 and 33, through the ways 206/207 and 209/210.

- Facing out within 24 of the way the rider reads `Y  GO TO ..`; anywhere else Y gets him off. Not with the forks up or a man dragged along.
- No exit act. He rolls out for 72 updates, black from the 40th on. The gate's `doorcam` shot is used, as the moving one follows a man on foot.
- He arrives on foot like the others, and is put back in the seat while the picture is black. The others stand 18 to its sides.
- A vehicle left in another room is back in the parking lot when that is entered again, as everything in a room is new at each visit.
- `rideway.cpp`. The vehicle's effects and engine sound are looked up in room 31's lines, so nothing in `hctp.txt` changes.

### 2.6b The room's own cameras (written for build 47, **never built or run**)

HCTP has two cameras in its rooms, and no camera of a move's own.

- **The match camera** keeps its heading, looks 22.5 degrees down and moves until the men's heads and feet take the right part of the picture. It goes by
  their size in the picture, not by the distance on the floor. `fitcam.cpp`, on with `fit=1`. The `cam` line's `k` still makes it nearer or farther: 2.5 is HCTP's.
- **Fixed cameras** in four rooms (30, 31, 32, 35: 15 places in all). A move with a camera of its own, begun there, is shown from a fixed point that turns
  with the men and closes in slowly. `areacam.cpp`; `area_cams.py` reads the places from the player's disc.

Those cameras stand where the player never looks from: inside the front walls. So the `behind` model of these rooms also has the front walls,
the ceilings and the far cars. Checked offline from all 32 eyes: nothing in the way, no holes but doorways seen past the pieces and the sky.

### 2.7 Traps, with their cause

| What we saw | Cause | What to do |
|---|---|---|
| Leaf stood 90 degrees out of its frame | the object's turn had the wrong sign | leaf turn = the gate's way out + half a turn |
| Leaf ajar, or swinging round the wrong hinge | 2011 counts a mesh's bones from 1; we counted from 0 | run `palette_from_1`, then `part_check.py` |
| A wrong "fix" seemed to work: turns were negated | it was judged on a leaf hanging on the wrong bone | check bones by name before changing angles; the change was taken back |
| Left leaf of the double door ajar | its model is built 25 degrees open; the first frame shuts it | always give a leaf a resting key |
| Leaver walked in from outside | an exit act is measured from the gate, not from the wrestler's feet | place him with `PropFrameYaw(way out)` |
| Wrestler jumped back after arriving | the game still held his old place and put it back | place, stand, place again, then check until it holds |
| Follow shot stared at the floor | the wrestler's own position stays on the gate; only the body moves | read the body's place |
| Shot blocked by drums or a car | only the room was checked, not its objects | check object boxes too |
| Men burnt out to white | a view zoomed in also brightens the wrestlers' light [L] | move the camera closer instead |
| Door sound at an open road | our footsteps, too loud [L] | sounds only for gates with a leaf |
| COM left the room alone | the source game allows it | the COM's gate rule is switched off |
| Walls that did not stop anyone | 2011 finds no walls past z 600 | keep every wall within z -590 to 590 |

**The way out: use the gate's own rotation.** Until 23 Dec 2026 `gate_line` took it from the average of the eight arrival
places. These are not even: they lean 1.75 to one side. So every gate was 2.9 degrees off HCTP's, about 2.3 units at the end
of the longest door walk. c55d7d39 takes the gate's rotation from `50000.txt`. Sets built before that (`mods_b41`,
`mods_b43`) still have the old angle. The camera shots were checked again offline with the new angle.

---

## 3. What is in the mod

### 3.1 Files

| File | What doors and worlds need in it |
|---|---|
| `manifest.txt` | the row, `hctp=`, start places, fight box |
| `arena.pac` | all rooms' models, textures and collision |
| `gimmick.pac` | the leaves, the exit acts, the leaf keys |
| `hctp.txt` | the lines below |
| `sounds/` | the door sounds, as WAV files |

### 3.2 `hctp.txt` lines

Fields are split by spaces. The lines belong to the last `room` line above them.

**`room`** starts a room. Two or more make a world. A mod with fewer than two has no working gates.

```
room 31 20 39 1032 1053 13000 23.3 226.6 -496.2 -325.5 323 579 212 211
```

| # | Field | Type | Range and meaning |
|---|---|---|---|
| 1 | number | whole | the room's number. 25, 26 and 30-36 switch on HCTP's or SvR's special code (section 4) |
| 2-3 | first and last model | whole | 0-199, a block of 20 per room |
| 4-5 | first and last object | whole | 1000-1139 |
| 6 | first object animation key | whole | 12700 when the field is missing |
| 7-10 | x from, x to, z from, z to | number | the fight box; z within -590 to 590 |
| 11-12 | first and last collision triangle | whole | see the note |
| 13-14 | first and last climb spot | whole | last smaller than first: none |

Note: triangle numbers are counted after filler triangles are added. The final number of triangle k is `k + k / 255`,
rounded down. The filler is needed because packed files break on numbers ending in hex FF.

**`door`** is a gate. The match uses it both to leave and to arrive.

```
door 205 204 216.06 0.00 -423.76 12902 -0.7854 204.75,-399.72;192.02,-412.45;193.43,-388.40;180.70,-401.13;201.21,-391.94;184.24,-408.91;192.73,-400.43;175.75,-403.25 2.3562 door205 12922 68 30 98
```

| # | Field | Type | Default | Meaning |
|---|---|---|---|---|
| 1 | id | whole | - | unique in the whole mod |
| 2 | leads to | whole | - | another gate's id. **It must exist**: otherwise the scene never ends, and the match stays black with all input stopped (read in `GoThrough`, not tried) |
| 3-5 | x y z | number | - | the gate's point, on the floor |
| 6 | exit act | whole | - | a key in the bank. 0 or missing in the bank: no scene and no fade, straight to the other room |
| 7 | way out | radians | - | the way the leaver walks |
| 8 | places | 8 `x,z` pairs, `;` between | - | where wrestlers 0-7 arrive. **Exactly 8**, no spaces |
| 9 | way in | radians | - | the way they face on arrival; normally way out + pi |
| 10 | leaf | name or `-` | none | name of the leaf's `prop` line in the same room |
| 11 | leaf key | whole | 0 | the leaf's opening animation |
| 12 | fade at | act frame | last 20 updates of the act | start of the fade |
| 13 | fade frames | act frames | 20 updates | its length |
| 14 | black at | act frame | end of the fade | the switch may happen from here on |

Fields 10-14 count only when all five are there.

An older, shorter form still works: `door <id> <to> <x> <y> <z> <arrival x> <arrival z> <arrival yaw>`. It has no scene.
Its reach is a circle of 22, 4 up or down.

**`doorcam`** is a camera shot. It may stand in any room.

```
doorcam 205 0 108.45 -14.00 -367.02 215.68 -11.82 -418.19 32
```

| # | Field | Type | Meaning |
|---|---|---|---|
| 1 | gate | whole | the gate's id |
| 2 | from | act frame | this shot is used from here on; several lines make cuts |
| 3-5 | camera x y z | number | world place |
| 6-8 | target x y z | number | world place. Or one field, `@0`: follow the leaver's body |
| 9 | field of view | 10-120 | 50 is the game's lens (2.6). 0 also means 50 |

Default without a line: the standard shot.

**`doorpath`** is one place of a moving shot. A gate that has such lines uses them instead of its `doorcam` lines. From build 43.
(The numbers here only show the form.)

```
doorpath 7 0 100.00 -14.00 -400.00 60.00 -12.00 -400.00 56
doorpath 7 90 90.00 -14.00 -400.00 50.00 -12.00 -400.00 56
```

| # | Field | Type | Meaning |
|---|---|---|---|
| 1 | gate | whole | the gate's id |
| 2 | at | act frame | when the camera is at this place |
| 3-5 | camera x y z | number | world place |
| 6-8 | target x y z | number | world place. `@0` is not allowed here |
| 9 | field of view | 10-120 | as in `doorcam`; HCTP's lens is 56 |

- Camera, target and field of view go straight from line to line. The first line holds before its frame, the last one after.
- There is no limit on the number of lines. One line is a fixed shot.
- The early fade is off: only the fade fields of the `door` line count. So fill in all three (12-14).

**`areacam`** is a place in the room whose moves are shown by a fixed camera: its middle, its radius, then one or more eyes (one is picked by
chance). After the room's line. Written for build 47, not in any build yet.

```
areacam <x y z> <radius> <eye x y z> [<eye x y z> ...]
areacam 100.00 0.00 -400.00 25.00 60.00 -30.00 -380.00 130.00 -20.00 -440.00
```

New keys of the `cam` line, build 47 too: `zero=<x>,<z>` is where the source game's own 0, 0 lies (its camera turns up to 9 degrees by how far the men are
from there); `fit=1` turns HCTP's own framing on. Without it the line means what it always did: distance by `dist`, `k`, `pad` and `solo`. With it only `k`,
`yaw` and `pitch` count. Our converter writes `fit=1`; a room of your own can do without.

**`behind`** names the stage model that is drawn only during a door scene (from build 47 during a fixed camera too). One per room, after its `room` line. From build 43.

```
behind 35
```

Range 0-199, default none. The model must carry the letter `w` in the stage's flag list, or it shows in play too.

**`prop` with kind `door`** is a leaf.

```
prop door205 3050 door 0 216.06 0.00 -423.76 2.3562 recs=152 tris=
```

| # | Field | Meaning |
|---|---|---|
| 1 | name | the name used in the `door` line |
| 2 | source number | the model's number in the source game, for information |
| 3 | kind | `door` |
| 4 | attribute | 0 |
| 5-7 | x y z | the hinge model's origin, normally the gate's point |
| 8 | turn | radians: way out + pi |
| 9 | `recs=` | the leaf's record number in `gimmick.pac` |
| 10 | `tris=` | empty: no collision |

**`key`** gives the length of an animation in act frames. Every exit act needs one; without it 60 is used.
Only the first 200 act frames of an exit act are used.

```
key 12902 130
```

**`spawn`** is a weapon put down on the first visit to a room. The starting room uses `weapons=` in the manifest instead.

```
spawn hctp_hammer 150.0 0.0 -422.7 3.1416
```

Fields: a weapon mod's folder name or a 2011 weapon number, x, y, z, turn in radians (default 0).

**Door sounds.** `se` and `actse` belong to the audio section. The two rules for doors:

```
doorse=on
actse 12902 14 101 0
```

- `doorse=on` (default): a gate's sounds play, but only if its exit act has sound number **101**. `doorse=off`: silent.
- `actse <key> <act frame> <sound> <variant>`: sound **102**, the door shutting, is played at frame 92 at the latest, so it
  is heard before the switch.

### 3.3 `manifest.txt` keys

| Key | Type | Example | Meaning for a world |
|---|---|---|---|
| `type=` | text | `type=backstage` | |
| `row=` | text | `row=HCTP Backstage` | needed: makes a row of its own |
| `hctp=` | whole, above 0 | `hctp=30` | switches the room code on; the starting room's number |
| `area=` | 0-6 | `area=0` | must be 0: the code works on the parking lot's collision |
| `gimmick=` | 4 characters | `gimmick=78WB` | the package's name; no two installed mods may share one |
| `box=` | x, z, half x, half z | `box=181.5,-477.3,94.1,67.6` | the starting room's fight box |
| `start=` | `x,z,degrees` with `;` between | `start=192,-440,90;168,-440,270` | places in the starting room: 2, or 15 for 2 + 3 + 4 + 6 men |
| `weapons=` | `weapon,x,y,z,degrees` with `;` | `weapons=hctp_can,223.0,0.0,-453.0,180` | the starting room's weapons, or `none` |
| `load_weapons=` | list | `load_weapons=hctp_lid,hctp_hammer` | every weapon any `spawn` line names; others are not loaded |
| `needs=` | version | `needs=2.1.6` | the oldest game version |

---

## 4. Data, and what is still hard-coded

**Already data:** the number of rooms, every gate's place and target, the exit act, the arrival places, the leaf, the fade,
the camera shots, the weapons per room. The door code itself has no list of HCTP's gates. A new world with its own gates
needs no new game code, within the limits below.

**Still in the code:**

| Where | What | What a modder would need |
|---|---|---|
| `world.cpp`, `RoomName` | room names for the prompt; any other number shows "THE NEXT ROOM" | a `name` line per room |
| `doorscene.cpp`, `RestKey` | resting key 12936 when the opening key is 12922, else always 12937 | a resting key in the `door` line |
| `doorscene.cpp`, `DefaultShot` | the standard shots for keys 12902, 12909 and 12919 | nothing: write `doorcam` or `doorpath` lines |
| `audio.cpp` | sound 101 means "this gate has a door"; 102 is held to frame 92 | sounds as fields of the `door` line |
| `world.cpp` | reach 16 / 10 / 16, pause of 90 updates | optional fields |
| `world.cpp` | only players start a gate | a setting per world |
| `world.cpp` | everybody travels | a setting, only if somebody asks |
| `hctp.h` | fade-in of 20 updates, 30 updates of waiting | optional |
| `hctp.h`, `kParkingTrip` | collision of the parking lot only, so `area=0` | fine as it is |
| many files, `HctpRoom() == 30` and the like | climbing, falls and rides of HCTP's own rooms | use room numbers that are not 25, 26 or 30-36 |
| `hctp_room.cpp`, `Fighters` | every room but 30 runs the object code of rooms 31, 32, 33 and 35 | harmless without those objects [L] |

**Hard-coded in the converter:** `ROOMS` (offsets), `GATES`, `GATES_FOUNTAIN`, `DOOR_LEAF`, `DOORCAM_GATE`,
`OBJ_ACT`. They describe HCTP's disc. A tool for a modder's own rooms must write the lines of section 3 from the modder's
input instead.

---

## 5. How it fits a `.svrmod`

### 5.1 The package

A `.svrmod` is a zip of one mod folder. A world is one `type=backstage` mod:

```
manifest.txt   arena.pac   gimmick.pac   hctp.txt   sounds\   audio\   vs\
```

It installs to `Mods\Backstage\<id>\`. All rooms of a world must be in one package. A gate cannot lead into another mod.

HCTP's worlds also use two shared folders beside the mod, `_hctp_weapons` and `_hctp_music`. They are not in the package.
A modder's package should not depend on them.

**Converted HCTP rooms must not be shared.** They hold the disc's models, sounds and animations. Each player converts their
own disc. A package to share needs the modder's own models, animations and sounds.

### 5.2 What the Mod Maker must ask for

**Per world:** name, row name, the list of rooms, the starting room, start places.

**Per room:** its model and collision (the rooms section covers this), a name for the prompt, its weapons.

**Per gate:**

| Field | How to ask | Suggested default |
|---|---|---|
| place and way out | click on the floor in the 3D view, drag an arrow | - |
| leads to | pick another gate | make the pair in one step, both ways |
| type | single door, double door, open way, own animation | open way |
| exit act | from a list with a preview | by type |
| leaf model | an own model, or none | none |
| arrival places | eight markers that can be moved | HCTP's pattern, below |
| fade | a slider under the animation preview | starts at 68, 30 long, black at 98 |
| camera | "use the present 3D view" for a fixed shot; the same at several act frames for a moving one | the standard shot |
| what stands behind it | an own model, shown only in the scene | none; warn if the picture shows nothing drawn in the opening |
| sounds | open and shut, one WAV each | none |

**HCTP's arrival pattern.** For wrestlers 0-7, sideways and back from the gate into the room:
(-9, 25), (9, 25), (-9, 41), (9, 41), (-12, 33), (12, 33), (0, 33), (14, 43).

**An own leaf model.** Put the origin at the middle of the opening on the floor. Give each leaf one bone at its hinge.
Turn it about the upright axis only. Name the bones `root`, `bone01`, `bone02`: 2011 finds an object's bones by name.

**An own exit act.** The gate is the origin, +z is the way out, and 30 frames make a second. Start the man 12 to 15 units
inside the room. Put the leaf on the same timeline.

**Previews that matter:** the whole scene from the shot, with man and leaf together; the eight arrival places from above;
the leaf shut in its frame.

### 5.3 What it can check before packing

1. Every gate's target exists (a missing one locks up the match), and leads back.
2. The starting room can reach every other room.
3. Every gate has exactly eight places. Each is on the floor, inside the room and clear of walls and objects.
4. No two gates of a room are closer than 32 units on both x and z, or their reaches overlap.
5. The exit act, the leaf's opening key and its resting key are in the bank, and each act has a `key` line.
6. The leaf's name matches a `prop` line of the same room.
7. The leaf at its resting key is flush with the frame.
8. In the shot, the opening and the whole body stay in the picture until the fade, with nothing in between.
9. The leaver is past the opening before the screen is black.
10. Every weapon in a `spawn` line is in `load_weapons=`.
11. All collision lies within z -590 to 590.
12. All numbers fit the limits below.

Checks 7 to 9 exist only as our own scripts today: `part_check.py` for 7, scripts outside the repository for 8 and 9.

### 5.4 Limits

| Limit | Value | Where from |
|---|---|---|
| Rooms in a world | 10 by the numbering; **5 is the most we have run** | 200 model numbers, 20 a room |
| Stage models per room | 20 numbers, some with a special meaning in 2011 | see the rooms section |
| Moving objects in a world | 160, leaves included; `hctpworld` uses 158 from the next set on | numbers 1000-1159 |
| `arena.pac` | the converter stops at 17 MB; `hctpworld` is 13.4 MB | `ARENA_FILE_MAX` in `world_stage.py` |
| `gimmick.pac` | no known limit; `hctpworld` is 3.7 MB | not measured to the end |
| Weapons in a match | 72 | the game's table |
| Wrestlers through a gate | 8 places | the game's table |
| Rows of all backstage mods | 8 | `LoadBackstage` in `arena_mods.cpp` |
| Exit act | 200 act frames | `UpdateWorld` |

More rooms cost memory even when you are not in them: the whole world is loaded at the start of the match.

### 5.5 With other mods and online

- **Backstage mods are switched off in the released game** (`BackstageModsOff` in `port/src/no_mods.h`). They load only with
  the test setting `SVR2011_TEST_BACKSTAGE_MODS=1`. This has to change before any of it can be shared.
- **Other backstage mods:** worlds with a row of their own live side by side. If two use the same `gimmick=` name, only the
  first gets its objects and doors.
- **Other mods:** superstars, moves and weapons are not touched by the door code.
- **Online:** both players need the same backstage mod; the lobby compares them and refuses a backstage match otherwise.
  Everything a gate decides comes from shared match data, so both games decide alike. Every wrestler counts as a player.
- **Replays** play the match again from its inputs, so a door scene should play again too [L, not tested].

---

## 6. State

"Played" means a real played match. "Aid" means a run with a test setting, for example an opponent held still.
Build 41 is the last build tested.

| Part | State |
|---|---|
| Rooms joined, state kept, both worlds | aid: every gate used in both worlds, no crash |
| Gates 202, 203, 204, 206, 209 | played by the user without a crash |
| Gate 205 | used in a played match, but by the COM (before that was switched off); aid for the rest |
| Gates 207, 208, 210 | aid only |
| Leaves of 202-205 shut, opening and closing | aid: right on build 26, after three wrong versions |
| What stands behind the doors (corridors, streets) | builds up to 41: missing, he walks into black. Converter written (f9ee8910), game code drafted for build 43: **never run** |
| HCTP's own door cameras | converter written and checked offline, game code drafted for build 43: **never run** |
| The others not drawn in the scene | **fails on build m5** (25 Dec, 204 -> 205): the other man stood in full before the camera. The hooks held only his layers and his see-through draw, not his solid body (`sub_82196960`, r3 = him + 1104). Potential fix written, not built or run. To check: the picture, his shadow, and the counts of draws left out in the log's 'door scene over' line |
| Bike and forklift not drawn in the scene | **written, never built or run** (`HoldVehicles` in `doorscene.cpp`; the draw left out is `sub_824B4A50`, r3 = the room object). To check: the picture, any shadow left on the floor, the 'of vehicles' count in the 'door scene over' line, both drawn again afterwards |
| The fixed shots, nine gates | aid: right on builds 10 to 21. New numbers for 202, 209 and 210 since 23 Dec: checked offline only |
| Camera moved closer instead of zoomed (202, 205-210) | written 22 Dec; no check of its own found in the notes |
| Way out taken from the gate's rotation (c55d7d39) | checked offline only; in the next set, no game run yet |
| Arrival places hold | aid: all gates |
| Arrival picture clean, no folded leg | a fault was seen at 205 on build 26; more black time was added; not confirmed |
| Nobody acts before the fade-in is over | played on build 30 for 204 to 205; other gates not run |
| COM stands still under the fade | written, no run found in the notes |
| Only players start gates | written 22 Dec; no check of its own found in the notes |
| Door sounds | aid: right on build 26, silent at gate 206 |
| Carried weapon goes along | seen by the user in play |
| Carried weapon hidden in the scene | **written, never run**; waits for the build after 41 |
| Three, four and six men | **written, never run** |
| Online | aid: the two games stayed in step in October, with the older doors. The present door scene has not been tested online |
| Bike and forklift through the open ways 206/207 and 209/210 (ours, not HCTP's) | in the branch (addf291b), syntax checked, **never built or run** |
| HCTP's own framing and the fixed room cameras | written and compiled as a patch for build 47, **never built or run** |
| The winner's scene after a match | 39 scenes convert. 2011 picks no scene in an arena without a ring, so none comes after a backstage match. `WinnerShot` (doorscene.cpp) is written as the camera of a simple one: the first shot of HCTP's scene 6858 (the one for a man without his own), 72 to 50 away over the whole time; where a wall is in the way it looks from another side, or from nearer with a wider lens. **Compiles by the syntax check, called by nothing yet, never seen** |
| A world made of a modder's own rooms | **never tried**; section 5 is a plan |
| Gate that leads to a missing gate | the game does not catch it; the converter never writes one |

An old fault, a weapon lying near anyone at the switch that also showed up in the next room: by the code gone, every weapon nobody
holds is put away with the room now (`ParkWeapons`, world.cpp). No row of its own has shown it.

## The computer's way finding (way_grid.cpp, 27 Dec: by reading, not built or played)

* **2011's own:** a grid of 40 x 22 squares over x -10..340, z -535..-340, whatever the room; places outside are pulled to its edge. Its walls are marked once, at the match's load.
* **What was wrong for our rooms:** SYM's 120, 122, 126, 129 and HCTP's 33 reach well outside it (120 by up to 145). And in a world of several rooms the load marks the walls of
  all of them, one over the other, and nothing marked them again when the men changed rooms. The marking doesn't see that a room was taken out: `RoomCollision` lifts
  its triangles by two words (+12, +28) which the inverse used there (`sub_8216A5A0`) never reads. So now it gets the current room's triangles only
  (numbers 11 and 12 of the `room` line). The first version (eff97e89) still marked all rooms'.
* **Now:** the grid lies over the current room: its rectangle from the `room` line in `hctp.txt` (numbers 7 to 10: x from, to, z from, to) and 15 more on each side. **So those four
  numbers must hold all of the room a man can stand in.** The squares are never larger than 2011's 8.75. The memory is taken once, for the world's biggest room. After a room change the grid
  is moved and its walls marked again in the grid's next step, online in the same update on both sides. A room installed on its own
  has no `room` line: there the rectangle is the box round its collision as it is loaded (log: `way grid: 1 rooms`; or a warning, and 2011's grid stays).
  A backstage area without `hctp=` (another game's, or one somebody made) gets the same, but only if it goes past 2011's rectangle
  (log: `goes past 2011's rectangle`); if its collision gives no box, its `box=` line is used.
* **Log:** `way grid: 9 rooms, memory for 2401 squares (room 120) from heap ..` once a match, then `way grid: room 120, x .. z .., 49 x 49 squares, .. of .. are wall` at the load, once
  more when the match begins (the same number) and after every room change. With eff97e89 alone, the number of walls is that of all rooms together. `SVR2011_TEST_ROOM_GRID_OFF=1`: the fixed grid, to compare.
* **Look at in a run:** the frame rate with four computer men in 120: a search looks through up to 2.7 times as many squares.
