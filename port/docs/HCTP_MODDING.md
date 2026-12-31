# HCTP backstage in SvR 2011: what was added and how to mod the same way

This document describes everything the HCTP backstage work added to the SvR 2011 PC port, how each part was done, and how
each part fits into a `.svrmod` package. It is written for the Mod Maker's developers and for modders who want to bring
their own places, objects, weapons, effects, sounds and animations into the game the same way.

HCTP is SmackDown! Here Comes the Pain (PlayStation 2). Seven of its backstage rooms (stages 30 to 36: the back entrance
with the cage, the parking lot, the training room, Times Square, the area outside the arena, and Fountain Square dry and
wet) were rebuilt as backstage room mods for SvR 2011, with two "worlds" that join the rooms through doors.

## How to read it

Every section has the same six parts:

1. **What it adds** to SvR 2011.
2. **How it was done**: formats, conversion steps, tools, and the game code that reads the result.
3. **What is in the mod**: every file and every setting, with type, range, default and an example.
4. **What is data and what is still hard-coded**: the things in the game code that are tied to HCTP's own rooms, object
   numbers or act numbers. These must become data before a modder can do the same for other content. This part is the
   work list for the Mod Maker and the game.
5. **How it fits a `.svrmod`**: what goes in the package, what the Mod Maker would ask the modder for, what it can check,
   and the limits.
6. **State**: proven in a played test, seen with a test aid only, or written but never run.

## Things to know before anything else

- **This is a mod, not part of the game's repository.** The converted rooms contain data from the HCTP disc. That data is
  never in the git repository; it is built from the player's or modder's own disc extract and delivered as a `.svrmod`
  (last section).
- **Backstage mods are switched off in the released game** at the time of writing. A shared room or world loads only in
  builds where that switch is on.
- **A large part of the behaviour is still game code written for HCTP's rooms.** Rooms, collision, objects, effects, sounds,
  doors, start places and weapons are data in the mod. Most reactions (throws into objects, vehicles, taxis, falls, cameras)
  are code that names HCTP's object and act numbers. Part 4 of each section lists them.
- **Not everything here has been played.** The port is still being matched to the original; the comparison table of all
  252 things HCTP's backstage has, with the port's state for each, is `port/tools/hctp/re/hctp_audit.md`. Read part 6 of a
  section before relying on it.
- Words used throughout: an **act** is one animation state of a man (HCTP and SvR 2011 both number them); a **pair act**
  is a two-man animation; a **gate** is a door or open way between rooms; a **world** is a set of rooms joined by gates;
  a **mod set** is one complete folder of converted room mods; **`hctp.txt`** is the settings file inside each room mod.

## Contents

1. [Rooms: models, collision, light, objects, start places](#1-rooms-models-collision-light-objects-start-places)  (`hctp_modding/10_rooms.md`)
2. [Effects: water, steam, smoke, glass, explosions](#2-effects-water-steam-smoke-glass-explosions)  (`hctp_modding/20_effects.md`)
3. [Room audio: music, background sound, place sounds](#3-room-audio-music-background-sound-place-sounds)  (`hctp_modding/30_audio.md`)
4. [Doors, door scenes and joined rooms](#4-doors-door-scenes-and-joined-rooms)  (`hctp_modding/40_doors_worlds.md`)
5. [The play code: rooms that react](#5-the-play-code-rooms-that-react)  (`hctp_modding/50_play_code.md`)
6. [Weapons with their own animations](#6-weapons-with-their-own-animations)  (`hctp_modding/60_weapons.md`)
7. [Animations from another game](#7-animations-from-another-game)  (`hctp_modding/70_animations.md`)
8. [Weapon tracks (the weapon part of 70, animations)](#8-weapon-tracks-the-weapon-part-of-70-animations)  (`hctp_modding/71_weapon_tracks.md`)
9. [Reading another game's rules, and turning them into a mod](#9-reading-another-games-rules-and-turning-them-into-a-mod)  (`hctp_modding/80_source_decoding.md`)
10. [Testing a room mod of this kind](#10-testing-a-room-mod-of-this-kind)  (`hctp_modding/90_testing.md`)
11. [Delivering the HCTP backstage as a `.svrmod`](#11-delivering-the-hctp-backstage-as-a-svrmod)  (`hctp_modding/95_svrmod_package.md`)

---

# 1. Rooms: models, collision, light, objects, start places

How seven rooms of another game became backstage areas of SvR 2011, what is in such a mod, and what a modder would need to
make one of their own. The example is WWE SmackDown! Here Comes the Pain (PS2; "HCTP" below). Its backstage has seven rooms,
30 to 36.

Related sections: effects `20_effects.md`, sound `30_audio.md`, doors and joined rooms `40_doors_worlds.md`, what the objects
do `50_play_code.md`, weapons `60_weapons.md`, animations `70_animations.md`, testing `90_testing.md`.

Words used here:

- **pac**: an archive file of the game. An **EPAC** is the outer archive (groups of named entries), a **PACH** an inner one
  (entries by number). **BPE** is the game's packing of one entry.
- **JBOY**: SvR 2011's model format. **YOBJ**: HCTP's (PS2).
- **HMD**: the collision format, the same in both games: a list of triangles, 96 bytes each.
- **stage model**: a fixed piece of the room (floor, walls). **object**: a separate piece the game can move or hide.
- **units**: both games use the same scale. A standing wrestler is about 18 units tall in the converter's tests. The y axis
  points **down**: y -30 is 30 units above the ground.
- **the core**: the port's own room code, `src/hctp/` and `src/hctp_room.cpp`.
- **row mod**: a backstage mod with `row=` in its manifest: an area of its own in the BACKSTAGE menu
  (`BACKSTAGE_MODS.md`).

### 1. What it adds

- Backstage areas with their own floors, walls, upper levels and light, not limited to the shape of a 2011 room.
- Collision that holds from both sides of thin walls (fences, a cage, partitions), and walls that can start a climb.
- Objects standing in the room that the game code can move, break, hide and make see-through.
- One light per room on the wrestlers, and the source game's own light on the walls.
- Start places for 2, 3, 4 and 6 people.
- Several rooms in one mod, joined by doors (a **world**; the doors are in section 40).
- A picture of the room behind the match set-up screen.

### 2. How it was done

#### 2.1 The converter

`port/tools/backstage_port.py` makes a whole mod folder from the player's own disc:

```
py backstage_port.py games
py backstage_port.py list    --game <id> --src <disc or disc image>
py backstage_port.py convert --game <id> --src <disc or disc image> --item hctp30 --out <mod folder> --pac11 <2011 pac folder> [--name <row name>] [--id <mod id>]
```

`games` prints the known ids. Items are `hctp30` to `hctp36` (one room each), `hctpworld` (rooms 30-34 joined) and
`hctpfountain` (35, 31, 30 and 32 joined). The last line on standard output is one JSON report (`ok`, `out`, `name`, `files`,
`warnings`, `notes` or `error`); the log goes to standard error. Exit code 0 is good, 2 is bad input, 3 is a failure.
Nothing from either disc is in the repository or in the port itself.

The steps, in order:

| step | file in `tools/hctp/` | what it makes |
|---|---|---|
| read the disc | `hctp_unpack.py` | the room's stage folder, object tables, motions, sounds, in a temporary folder |
| room models | `hctp_fake56.py`, `hctp2jboy.py`, `hctp_light.py` | the room as JBOY stage models with the light in them |
| stage file | `../svr08_stage.py` through `stage_wrap.py`; for a world `world_stage.py` | `arena.pac` |
| motions | `mot/hctp2ymks.py` | the room's motion bank (section 70) |
| objects | `build_props.py`, `hctp_props.py`, `hctp_gimmick.py` | `gimmick.pac`, `hctp.txt`, the weapon list |
| check | `bank_check.py` | stops the build when the core can ask for a motion, effect or sound the mod lacks |
| set-up picture | `vs_picture.py` | `vs/bstage_BG07.dds` |
| light on the men | `hctp_light.py` | the `light` lines |
| weapons, sound | sections 60 and 30 | their files and lines |

`build_room.py` runs these for one room, `build_world.py` for a world.

#### 2.2 Room models

2011 keeps all its backstage rooms in one file, `pac/bg/bg78.pac`. A room is a block of 20 model numbers; the parking lot is
0-19. The converter replaces the parking lot's models and leaves the other rooms as they are.

- Each source model becomes JBOY meshes, one per texture, made from a 2011 template mesh with vertex colours. Triangle strips
  are welded and joined; positions keep their scale.
- The room is turned by 180 degrees and moved: `x' = -x + dx`, `z' = -z + dz`, y unchanged. `dx, dz` per room are in
  `build_room.ROOMS`.
- Models with the same draw letters are merged, because only 12 of the 20 numbers are used for them: 0, 1, 3, 4, 8, 9, 10,
  12, 13, 14, 15, 17. A merged model of more than 64 meshes is split over free numbers.
- Entry 50001 of the stage holds one text line per model: `<model> <letters>`. The converter writes only letters 2011 knows:
  `n s a k z w p`, and `l(number)` / `m(number)` for a moving light or a moving model (see 2.3b). HCTP's `r` (drawn a second time mirrored) and `y` (a second time turned by 180) are built into the model.
- `p` means "shadows fall on this model". The converter gives it to every plain solid model (letters `n` alone), walls too.
  HCTP's own data has it in room 30 only; without it the men have no shadow. Seen in the game on 25 Dec in room 34 on its own
  (test build m4): a soft shadow under each man's feet, about 60 frames a second with and without. Not seen yet: a man right by a wall,
  a man lying down, a whole world with it.
- Textures: every one is turned into DDS with mip levels, enlarged smoothly up to 4 times (512 at most, see-through ones 256);
  2 times in a world.
- **Every texture needs its smaller levels in the file, see-through ones too.** The game sets up 3 levels for a texture with both sides 32 or more,
  whatever the file says (read from a test log), so levels that are missing are read unfilled from afar. For a cut-out alpha stays 0 or 255 on each
  level with the same share solid, spread evenly; averaged alpha makes a fence vanish. In the converter since 25 Dec (`hctp_fake56.smaller`); older
  sets have one level there. Not seen in a game yet.
- A texture is sorted by its transparency: **opaque**, **cut-out** (each point drawn or not) or **blended**. Wire, grilles and
  slats are cut-outs even where their edges are soft, because blended panels in one mesh hide each other by their order.
- Every blended part goes into one extra model, number **19**, the **see-through layer**.

Traps:

| what went wrong | cause |
|---|---|
| cage wire, trees, plants never drawn | on entering a backstage room `sub_82531F30` gives models **2, 5 and 18** the letter `w` (shown to move cameras only), whatever the file says. Never use them |
| parts vanish at times | models 6, 7, 11 and 16 are hidden by the game in some scenes. Not used |
| a room crashed at load | one model of 99 meshes. 71 loaded; the converter's limit is 64 |
| big solid white squares where a glow should be (24 Dec, the Back Entrance's button lamps) | the material's shine: 2011 adds it whatever the texture shows, and the stock glow material has 0.5. Set `g_fSpecularLev` to 0. Seen fixed in the game (build 45, `mods_b47c`) |
| solid coloured squares on the floor | additive glow layers (`a`): their shape is only in the texture's alpha. The converter multiplies the texture by its alpha and stores it as `<name>_add` |
| edges of cut-outs black | transparent points store black and the filter pulls it in. They take their neighbours' colour first (`bleed`) |

#### 2.3 Light on the room

HCTP lights every wall point with three lights and an ambient colour that never move. The converter does that sum itself and
stores the result in the vertex colours (`hctp_light.bake`). 2011 then only has to multiply:

- 2011 draws a stage model as texture x vertex colour x (fill + lights) + shine, with light set 100 of stage entry 30000.
- `hctp_light.flat_bank` makes set 100 a flat fill of 2.0 with black lights, and the converted models have no shine.

The light values are read from the player's disc, never kept in the converter. `HCTP_LIGHT=0` builds without this.

#### 2.3b Moving looks: scrolling, light pools, flashes

Written, checked offline, not yet seen in the game. Code: `tools/hctp/hctp_layers.py`; facts: `re_effects.md` section 15.

- **Scrolling** (water, boards, crowds): the mesh gets 2011's shader `yUVScroll` with a speed for U and V.
- **More than one texture on a face**: HCTP draws the face again for each texture. Each further one becomes a mesh of its own.
- **Moving light pools** (Times Square): the model has the letter `m(number)`, and the motion is in stage entry **30001**. The stock
  backstage stage has no such entry; the converter adds it.
- **Flashing lights**: letter `l(number)`, and the light is a new set in stage entry **30000**.
- In a world, two rooms must not use the same number; the converter stops if they do.
- `HCTP_LAYERS=0` builds without all of this.
- **A second texture on a movable object** (what is mirrored in a car's windows): worked into the first one, so it stands still.
- **Light changes in play** (generator, television, exploding taxi): the `show` lines (`hctp_light.show_lines`). The room's light is baked into the
  vertex colours, so the room gets one factor. The converter writes them since 24 Dec; the core does not read them yet.

#### 2.3d Joints with a turn of their own

A joint (node) can stand turned in the model itself, before any motion. In a 2011 model file that turn is three numbers at **+32, +36
and +40** of the node; +28 is 0 in every stock model checked (1103 nodes). The converter wrote them 4 bytes early until 23 Dec.

- Of HCTP's moving room objects only one has such a joint: the drum cans, model 1339 in room 31, turned 90 degrees about x. At rest nothing
  showed. When the cans were hit they turned about wrong points, and some sank through the floor. Fixed in `hctp2jboy.turn`; not
  seen in the game yet. The other turned nodes are single model nodes the converter leaves out, or models that never move.
- Motion key 0x7A carries a root place too. Acts with one: 27 (room 30), 34, 36, 37, 86 and 96 (room 31), 21 (room 35). The motion
  converter has always kept it. Only the checking tool `mot/objpose.py` left it out; nothing in a mod was made from that. Fixed.

#### 2.3c What stands behind the doors

HCTP has a small piece behind every way out (a corridor, a street, a skyline). Those models carry the letter `w`: shown by moving
cameras only. In a world they become **one model of their own, number 15** of the room, letters `n w`.

- 2011 leaves it out in play. The game code shows it while a door scene runs, by the line `behind <model>` (`20 x room + 15`).
  An older game ignores the line, so nothing changes there.
- Nothing of it goes into the see-through layer 19, which is always drawn. Soft textures get a copy `<name>_bh`: solid, or cut out.
- The converter's table is `BEHIND` in `hctp_fake56.py`. Written, checked offline, not yet seen in the game.

#### 2.4 Light on the wrestlers

`src/hctp/light.cpp`. Each wrestler has his own copy of a light set. After the game fills it (hook `sub_82194BF0`) and once
an update (`LightMen`), the core writes the room's `light` line over it. Colours are multiplied by 2.0 (`kMenLight`; a guess
set by eye). The strongest light goes into slot 3, because 2011 draws a bright edge for lights 0-2 that stand behind a man.

#### 2.5 Collision

The collision is an HMD: each triangle has a 4 x 4 matrix, its shape and an attribute word. The room's triangles and those of
every solid object at rest are written as **one** list into bg78's entry 1004, with a cell index beside it
(`svr08_stage.index_build`). The core takes an object's triangles out by their number when it moves or breaks.

- 2011 finds walls only where **|z| is below 600**, and x is not limited (`sub_821E5910`). The converter's limit is 590.
- 2011 pushes a man out of a triangle only on its front side. Behind a face he is pulled through. `hctp_coll.py` works out
  which walls can be reached from both sides and gives those a second face, turned round and 3 units behind the first.
- The attribute's low byte says what a wall is. HCTP's climb bytes are kept (`climbattr 1`). An object's own walls get
  `0xA0 + n`, n the object's number in the room: the core knows by it which object a man touched.
- Room 36's two corner basins are plain walls (0xFF) in ours. HCTP has nothing solid there; they are solid by choice, and nobody climbs in.
  Room 35 keeps HCTP's rim byte 0xE3, by which a man thrown there climbs in.
- The index may not contain a 16-bit number ending in 0xFF: BPE needs one byte value that never occurs. `stage_wrap.py` puts
  in far-away dummy triangles to skip those numbers.

Trap: a wall at z -620 was walked through until the room was moved.

#### 2.6 Objects

An object is a record in the room's **gimmick package** (2011's name for moving things in an area). `gimmick.pac` holds one
such package under GMGB and a 4-letter name. It contains the records, their models, their places, their textures, the motion
bank and the effect pack.

- The converter starts from 2011's own parking package `78PK`. It keeps the common wrestler motions 12200-12231 (2011 asks for
  them itself) and takes out its cars and hot spots.
- Each object model is one record of type 23: `[object number, 0, 0, 0, 0, rest motion, 1.0]`. The rest motion is played at
  once and gives the object its resting pose.
- `hctp_props.KINDS` says, per HCTP object class, which of its numbers are models and which are its solid shapes.
- Place as in 2.2. The turn is `a = pi - ry`; the model is drawn at `-a` (`mry=` where that differs from `a`).

Traps:

| what went wrong | cause |
|---|---|
| object half round or 90 degrees off | the model's turn has the opposite sign to the men's facing |
| a lion drawn as a long streak | an object with no rest motion is not built until something moves it. Listed in `still=`; the core places it at the room's start (`PlaceStill`) |
| every moving object on its neighbour's bone | a mesh's bone list counts from 1; 0 means none |
| the wrong pieces of a wall fall | motions drive bones by their place in the list; the source lists them out of order. Sorted by bone number |

#### 2.6b HCTP's reactions to a hit in the motion bank

A standing man hit by a thrown weapon or the spray plays HCTP's own motion (`build_room.py`, `HIT_ACTS`, `hit_acts`). 28 motions of `MOT_GAME` 0, plus act 48 (he gets up from all fours).
They have 2011's act number for the same hit and kind 60 + HCTP's variant; 2011's own kinds are 0 to 5. So 2011's rules for a man being hit go on applying.

| HCTP act | variants | in the bank |
|---|---|---|
| 300 | 0-5 | 300, kind 60-65 |
| 330 | 0-4 | 330, kind 60-64 |
| 360 | 0-3 | 360, kind 60-63 |
| 370 | 0-2 | 303, kind 60-62 |
| 380 | 0 | 380, kind 60 |
| 48 | 0 | 380, kind 61 |
| 390, 391 | 0-1 | 306, 307, kind 60-61 |
| 400 | 0-2 | 302, kind 60-62 |
| 410, 411 | 0 | 308, 309, kind 60 |

- Jumps at the end: 360 to 2011's acts 0 and 1. 380 to kind 61, with op 50, as op 49 names no kind.
- Known difference: 360's third variant ends in act 1, flat on his face. HCTP's act 2, on knees and forearms, has no counterpart in 2011.
- Sounds: `actse` lines with act + 65536 x kind (330 kind 61 = 3998026), as the plain number would mean 2011's own reaction too.
- Size: 48 KB in each bank (measured), a world once. They count in the room's online value, the `actse` lines don't.
- A set without them plays 2011's reactions. Not seen in a game yet.

#### 2.7 The core's side

| what | where |
|---|---|
| reads `manifest.txt` | `LoadBackstage`, `src/arena_mods.cpp` |
| reads `hctp.txt` | `LoadRoom`, `src/hctp/room_data.cpp` |
| plays the mod's `arena.pac` for bg78 | `UseBackstageRow`, `src/arena_mods.cpp` |
| mounts `gimmick.pac` | `BackstageGimmickPacs`, `src/move_packs.cpp`; package chosen in the hook of `sub_824B0090` |
| start places | hook `sub_822AD738`, `src/match_types.cpp` |
| weapon models to load | hook `sub_82301148`, `src/match_types.cpp` |
| first frames of a room | `SetUp`, `src/hctp/room_data.cpp` |
| moving, hiding, fading objects | `src/hctp/objects.cpp` |

`SetUp` hides what the room does not show at first: a second shutter, crushed cars, broken wall pieces, broken windows.

#### 2.8 The set-up screen picture

`vs_picture.py` draws the start room itself, from the finished `arena.pac` and `gimmick.pac`: a small software renderer, no
game needed. Objects stand in their rest pose; what the core hides at the start is left out; no wrestlers. The picture is made
dark enough to read text on. 2011's seven backstage pictures have the same pillars at both edges; the tool finds them as the
part all seven share, in the player's own `MatchHD.pac`, and keeps them.

```
py vs_picture.py <mod folder> <2011 pac folder> <room> [out.png]
```

If it fails, the build goes on with a warning and without the picture.

### 3. What is in the mod

#### 3.1 Files

| file | needed | |
|---|---|---|
| `manifest.txt` | yes | 3.2 |
| `arena.pac` | yes | bg78 with the parking lot's models, collision, letters, light set and textures replaced |
| `gimmick.pac` | for objects | the gimmick package `gimmick=` names |
| `hctp.txt` | with `hctp=` | 3.3 |
| `slobber.txt` | only in HCTP's two worlds | Slobber Knocker "ANYWHERE": the rooms' order, the men, where they run in, the cameras, the first ten best times; read from the disc's program by `hctp_slobber.py`, which describes the lines. Not in the online value: the match is for one player offline |
| `vs/bstage_BG07.dds` | no | background of the match set-up screen: 1024 x 512, DXT5, no mip levels |
| `sounds/`, `audio/` | no | section 30 |
| `report.json` | no | the converter's report; the game does not read it |
| `disabled` | no | an empty file with this name turns the mod off |

Shared folders beside the mods: `_hctp_weapons` (section 60) and `_hctp_music` (section 30).

#### 3.2 `manifest.txt`

One `key=value` per line, no spaces round the `=`. Numbers are decimal.

| key | value | default | example |
|---|---|---|---|
| `type` | `backstage` | needed | `type=backstage` |
| `id` | folder name | needed | `id=hctp30` |
| `name`, `author`, `version` | text | empty | `name=Back Entrance (HCTP)` |
| `needs` | lowest game version. The converter writes 2.3.0 on every row: from 2.3.0 the game switches a row on only when `hctp=` is above 0 and `needs=` is 2.3.0 or later | none: the row stays off | `needs=2.3.0` |
| `area` | 0-6: the 2011 room whose rule it uses | -1 (refused) | `area=0` |
| `row` | the menu text. Without it the mod replaces the backstage for everybody | none | `row=Back Entrance (HCTP)` |
| `gimmick` | exactly 4 letters or digits, its own in every mod | the room's own objects | `gimmick=78R3` |
| `box` | centre x, centre z, half width x, half width z of the fight area | the 2011 room's | `box=125.0,-451.2,163.8,136.2` |
| `camera` | units: the camera's greatest distance | 0 = the game's | `camera=250` |
| `camera_height` | units: the camera's lowest height | 0 = the game's | `camera_height=45` |
| `hctp` | room number, above 0: turns the core on. A world gives its first room | 0 = off | `hctp=33` |
| `start` | places `x,z,facing[,y]` with `;` between them; facing in degrees | the 2011 room's | `start=192,-440,90;168,-440,270` |
| `weapons` | `weapon,x,y,z,turn` with `;` between them, or `none`; turn in degrees | the 2011 room's | `weapons=hctp_can,223.0,0.0,-453.0,180` |
| `load_weapons` | weapons that may appear later, with `,` between them | none | `load_weapons=hctp_cart,hctp_display` |

- A weapon is a 2011 model number or the folder name of a weapon mod (section 60).
- `area=0` is the parking lot. The converted rooms replace its models, so they always use 0.
- **15 start places** in an HCTP row: 2 for one on one, then 3, 4 and 6. Without exactly 15 the row is not offered for 3, 4 or
  6 people. The log says so. Other row mods use at most 7.
- Places are stored in tenths of a unit as 16-bit numbers, so x, y and z must stay within about +-3276.
- One line is read up to 4095 characters.

#### 3.3 `hctp.txt`

One statement per line: a word, then values with spaces between them. Lines with an unknown word are ignored. Angles are in
radians unless the table says degrees. Everything is in the mod's own (2011) coordinates.

In a world, a `room` line starts each room and the lines after it belong to that room. A mod of one room has no `room` line.

**Room and picture**

| line | values | example |
|---|---|---|
| `room` | number, first and last stage model, first and last object number, first object motion, floor x0 x1 z0 z1, first and last collision triangle, first and last climb spot (first above last: none) | `room 31 20 39 1032 1053 13000 23.3 226.6 -496.2 -325.5 323 579 212 211` |
| `cam` | room, then any of the `key=value` pairs below | `cam 32 dist=100,260 k=2.5` |
| `light` | room, ambient r g b, then three lights: direction x y z, colour r g b | `light 30 0.2 0.2 0.2 -0.7 0.3 -0.7 0.3 0.3 0.3 0.7 0.3 -0.7 0.2 0.2 0.2 0 1 0 0.1 0.1 0.1` |
| `show` | light change in play: room, object that starts it, updates since then, factor r g b on the room, then as in `light` without directions: ambient r g b and three lights r g b. Straight between lines; after the last one the normal light | `show 31 311 0 0.52 0.52 0.55 0.15 0.15 0.15 0.15 0.15 0.15 0.15 0.15 0.15 0.15 0.15 0.15` |
| `stagefade` | stage model counted from the room's first, x0 x1 z0 z1, alpha 0-1: see-through while a man is in that box | `stagefade 10 213.0 257.0 -630.0 -525.0 0.2188` |
| `climbattr` | 1: climbs start from the wall's attribute byte. 0 or no line: from climb spots in the package. Counts for the whole mod | `climbattr 1` |
| `blow` | what one of 2011's blows (act 3000 to 3999, or 660: a man grabbed in the air) takes from head, body, arms and legs, 0 to 31 each, not all 0. One line an act, above the first `room` line, for all rooms of the file. The converter reads the amounts from the disc's program (`hctp_blows.py`); which act of the disc gives which blow its amounts stands in `blow_kinds.py`, one list for HCTP and SYM. No line: the game's own measure. Read by the first build after m5; not seen in a game yet | `blow 3015 <head> <body> <arms> <legs>` |
| `comreverse` | HCTP's rooms: the base value of the computer man's chance to reverse: his state (0 on his feet, 1 in a grapple, 2 groggy or in a hit reaction, 3 down), difficulty (0 Easy to 3 SmackDown!), then for a blow, a grapple, an armed man's blow, a special: -100 to 100 each. 16 lines, above the first `room` line, for all rooms of the file; all of them or none. The converter reads the values from the disc (`hctp_comreverse.py`). No line: 2011's own chance. | `comreverse 0 0 <blow> <grapple> <armed> <special>` |
| `whipdir` | a floor triangle that says which way a computer man whips the other into a wall: way (247-254 up-left, left, down-left, down, down-right, right, up-right, up; 255 up or down), height, then x z of its three corners. No line: no direction is pressed. From `PAC/HALO.PAC`, `CHIT` (`hctp_whip.py`). Written, not built or run | `whipdir 250 0.00 10.00 -20.00 30.00 -20.00 10.00 -40.00` |
| `comarea` | an area of the map a computer man finds his way by (`hctp_comareas.py`, from HALO.PAC CHIT `W30`-`W35` and `HIT`; not played yet): index, cost, the two corners of its box (x y z each, y down, the floor is the larger y), then the indices of the areas it leads to. He takes the cheapest way: ground 1, machines 5, walkways 10, cars and crate 20, the cage 100. Room 36 has none; without the lines he goes by the learned ways | `comarea 4 10 10.00 -30.00 -40.00 30.00 0.00 -20.00 3 7` |
| `comrides` | 0: the computer never drives a vehicle. Default 1. Counts for the whole mod | `comrides 0` |
| `key` | motion number, its length in frames. All rooms share one list | `key 12615 60` |

`show` has 18 numbers: room, object, update, then 15 colour values. The updates of one room and object must rise from line to line. A line that can't be
read is left out, with a log line. The object is one of three the code starts a change for: 311 (the generator), 435 (the television), 540 (an exploding
taxi). Another number is read but nothing starts it.

The colours in the `light` example are made up. A `light` direction is the way the
light travels, 1.0 is full colour. All 21 values after the room number are needed; a bad line is logged and 2011's light stays.

`cam` pairs (`CamParams`, `src/hctp/hctp.h`):

| pair | meaning | default |
|---|---|---|
| `yaw=` | the most the view may turn to either side as the men move left or right, degrees | 9.2 |
| `pitch=` | tilt, degrees | 11.25 |
| `dist=near,far` | the distance's limits, units. A `far` below 450 has no effect today: the core uses at least 450 (`kFarthest`) | 100,450 |
| `k=` | distance = (space between the men + `pad`) x `k` | 2.5 |
| `pad=` | units added to that space | 12 |
| `solo=` | the space used when only one man is in view | 20 |
| `ease=` | part of the way covered in one update | 0.12 |

The converter writes `dist` and `k`. The code is `HctpCamera` in `src/hctp/camera.cpp`. It always looks toward -z, so a room's
open side must be on +z.

**Objects**

`prop <name> <object id> <kind> <attribute byte> <x> <y> <z> <turn> [pairs]`

Example (triangle numbers shortened): `prop 700_0 700 lion 160 280.78 0.00 -444.22 2.3562 recs=100 tris=626,627,628 still=100 mry=-2.3562`

| pair | meaning | default |
|---|---|---|
| `recs=` | its record numbers in the package, `,` between them | none |
| `tris=` | its collision triangles in entry 1004 | none: not solid |
| `still=` | those of its records with no rest motion | none |
| `off=1` | its collision is out at the start | in |
| `mry=` | the turn its model is drawn with | the turn |
| `box=x0,x1,y0,y1,z0,z1` | its solid shape's outer limits | none |
| `zone=x0,x1,y0,y1,z0,z1` | where a man must stand to use it | none |
| `p=` | the source object's own numbers, up to the kind | none |
| `m=` | its model numbers, in the order of `recs` | none |
| `h<id>=x0,x1,y0,y1,z0,z1` | another shape's limits, by its id in `p` | none |

**An object with a second solid shape.** Write a second `prop` line after the room's other objects: the same id, place, turn and attribute
number, kind `collision`, `off=1`, no `recs`, its own `tris` and `box`. HCTP's cars (310, 318) have one: once the roof is crushed, the lower
shape takes the place of the first. The code swaps them only for these cars [C: `CarCrush`].

**The toilet door (405)** has `tris` but no `box`: it is solid where the door rests, and the code moves it with the door while the toilet is in
use. With a `box` it would count as a place to hit and as a top to stand on.

The attribute byte is `0xA0 +` the object's number in the room, 0 for objects without a solid shape.

`kind` picks the behaviour in the core. The kinds the converter writes:

`stack throw wall roof switch valve shutter cart crate car power movecar path hammer forklift boxsupply drums repeat locker
toilet sandbag shower treadmill brokenwall tv rack fade rackweapon window neon lion sand fountain tower fountainthrow traffic
anchor heli collision weaponhit door bike pushcart puff`

What each does, and which `p` numbers it reads, is in section 50. Several only stand there (`neon`, `sand`, `tower`, `path`,
`anchor`) or mark a place for another object. An unknown kind is drawn and solid, and does nothing.

**Things that belong to objects**

| line | values | example |
|---|---|---|
| `weapon` | object id, weapon, x y z, turn: the weapon this object turns into | `weapon 202 hctp_box 140.00 0.00 -430.00 3.1416` |
| `spawn` | weapon, x y z, turn: lies there on the first visit (worlds; the first room uses `weapons=`) | `spawn hctp_hammer 150.0 0.0 -422.7 3.1416` |
| `steam` | effect row, valve id, x y z, direction x z, length, half width, half height of the jet that hurts | `steam 32 210 119.81 -45.00 -538.41 0.7071 0.7071 16.6 7.0 5.0` |
| `heli` | frame, x y z, turn: one point of the helicopter's flight | `heli 0 24.50 -60.00 -391.00 3.1416` |
| `areacam` | x y z, radius, then two or three eyes x y z: a fixed camera for moves begun there. After its room's line | `areacam 95.00 0.00 -476.10 25.00 131.20 -30.00 -434.90 60.00 -40.00 -357.70` |
| `titlemark` | record, model, size x0 x1 y0 y1 z0 z1: the mark over the title holder's head in the 10 minute match. First line of the file, one for the whole mod; parked at y 5000 until the core moves it. Its origin is under its lower tip | `titlemark 133 1002 -0.61 0.61 -3.51 -0.03 -0.62 0.62` |
| `weapon_shadow` (with a `prop` of kind `weaponshadow`) | The prop: flat dark squares the core lays under the weapons, one pool of 17 for the world, the same records in every room, parked at y 5000. The line: weapon, width, two points x y z in the weapon model's own space: the shadow lies in the middle between them, turned along them, width + their flat distance long. Behind every room line. Only in rooms whose source game has the model | `weapon_shadow hctp_can 7.00 -0.50 0.00 0.00 2.50 0.00 0.00` |
| `pole` | id, x y z of its top: a pole that can be climbed | `pole 517 309.50 -85.00 -348.00` |

**Lines of other sections**: `fx` (20), `sound`, `music`, `amb`, `doorse`, `actse`, `se` (30), `door`, `doorcam` (40).

### 4. What is data and what is still hard-coded

Data already: models, textures, light, collision, places, menu text, start places, camera limits, weapon places, object
places and the list of their parts.

Still tied to HCTP:

| in | what |
|---|---|
| `src/hctp/*.cpp` | the core only runs with `hctp=` above 0. That number is also the room number special rules ask for: 30 (cage, roof, edge jump), 31 (vehicles), 33 (ledges, taxis), 34 (light) |
| `src/hctp/objects.cpp`, `UpdateSeeThrough` | see-through boxes of objects 202, 218 and 340, and of the kinds `sandbag` and `lion` |
| `src/hctp/light.cpp` | strength 2.0; room 34's second light goes into the fill |
| `src/hctp/room_data.cpp`, `SetUp` | what is hidden at the start goes by kind and by the order of `recs` |
| `src/hctp/room30.cpp` ... `room35.cpp` | each kind's times, distances and motion numbers |
| `src/match_types.cpp` | 15 start places; the 3, 4 and 6-man menus take only `hctp=` rows |
| `src/arena_mods.cpp` | at most 8 rows; the weapon rule "only on arena 78" |
| `tools/hctp/build_room.py` | room offsets, names, start places, crops |
| `tools/hctp/hctp_props.py`, `build_props.py` | object classes and their numbers; weapons that rooms 32 and 33 make |
| `tools/hctp/hctp_fake56.py` | room 30's own model table; room 35's tower; the names of wire textures |
| `tools/hctp/vs_picture.py` | one camera per room |
| `tools/hctp/world_rows.py` | the rows that start in a world's other rooms (`world=`, build 47 on; section 9.3 of the package chapter) |

What would have to change for modders:

1. A neutral switch instead of `hctp=`, and `room.txt` as a name for `hctp.txt`. The old names must keep working.
2. Special rules asked for by a line, not by room number (for example a `hidden` pair on `prop`, a `seethrough` pair with a
   box).
3. A list of behaviours (kinds) with named values instead of `p=` and its order.
4. Start places with their number of people, for any row mod.

### 5. How it fits a `.svrmod`

A `.svrmod` is a zip of one mod folder. A room mod is a `type=backstage` package with the files of 3.1. It installs to
`Mods/Backstage/<id>/`. The Mod Maker can already open and save a backstage area as such a package; the parts below are new.

**What the Mod Maker would ask for**

| step | field | picker or preview |
|---|---|---|
| room | model file (FBX), its scale and turn | the Arena Editor's view |
| | which meshes are glass, wire or solid | proposed from the textures |
| collision | a mesh of its own, or made from the room | show faces, colour those that can be climbed |
| light | keep vertex colours, or bake from lamps | the same view |
| | three lights and ambient for the wrestlers | a wrestler standing in the room |
| people | places for 2, 3, 4 and 6 | drag on the floor |
| fight area | `box`, camera distance and height | a frame on the floor, a camera preview |
| objects | model, place, turn, solid shape, behaviour from a list | the outliner |
| weapons | which, where | as objects |
| menu | row name, set-up picture | drawn by the renderer of 2.8, or an own picture |

**What it can check before packing**

- every collision point has |z| of 590 or less; every start place stands on a floor, inside the walls, 6 or more from them;
- no model on numbers 2, 5 or 18; at most 64 meshes in one model;
- walls that can be reached from behind have a second face;
- every object number, record, triangle, motion, effect and sound named in the text file is in the package (`bank_check.py`
  does this for the motions, effects and sounds);
- `gimmick=` is 4 characters and not used by another installed mod;
- a set-up picture is 1024 x 512, DXT5.

**Limits**

| what | limit | from |
|---|---|---|
| stage models in a room | 12 used of 20, plus the see-through layer | 2.2 |
| rooms in a world | 5 converted; 10 blocks of 20 exist (guess: not tried above 5) | `world_stage.py` |
| meshes of the whole stage | about 625 load since 2.1.5; about 400 before | `build_world.py` |
| objects | 40 in one room (1040-1079), 160 in a world (1000-1159; 2011 has numbers up to 1255); 2011's own list holds 400 | the converter |
| memory for stage and objects | a window of about 17 MB; beyond it the port places buffers elsewhere | `src/model_mem.cpp` |
| `arena.pac` | 17 MB in the converter, 21 MB in the Mod Maker | `ARENA_FILE_MAX`, `kArenaFileMax` |
| textures of a world's stage | 3500 KB, only when the file may not grow | `world_stage.TEX_BUDGET` |
| rows, and packages mounted | 8 each | `LoadBackstage`, `BackstageGimmickPacs` |
| weapon models in a match | the core stops adding at 47 | `src/match_types.cpp` |

Sizes made so far: `arena.pac` 10.5 MB for one room and 13.4 MB for five; `gimmick.pac` 1.8 to 3.7 MB.

**With other mods**

- Row mods live side by side, up to 8. Each has its own `arena.pac`, used only in matches from its row.
- Two mods with the same `gimmick=` name: the first by folder name brings its objects, the other has none. The log says so.
- A backstage mod **without** `row=` replaces the area for everybody, and only the last by folder name counts.
- `arena.pac` is a whole bg78, so a mod of one room carries the other rooms too. A smaller package would hold only the room
  and be joined with the player's own bg78 at install time. That is not written.

**Online.** Both players need the same mod; nothing here has been checked for that by this section. Light, camera, effects
and the set-up picture are local. Collision, start places and objects are part of the match. A package check should compare
`arena.pac`, `gimmick.pac`, `hctp.txt` and the manifest's `start`, `weapons` and `load_weapons`.

**Switched off today.** `BackstageModsOff()` in `src/no_mods.h` returns true unless the test variable
`SVR2011_TEST_BACKSTAGE_MODS` is set. Until that changes no backstage mod is read in a normal game.

**What goes where.** Converted data never goes into the git repository. By the user's decision of 23 Dec 2026 the HCTP
backstage is delivered as a `.svrmod`, a mod of its own: `95_svrmod_package.md`. Its section 7 lists what such a package holds
that is not ours, 2011's own untouched rooms in `arena.pac` among it. A modder's own room has only the modder's own models; joining it
with the player's bg78 at install time would keep 2011's data out as well.

### 6. State

`tools/hctp/re/status.md` is the running test record; it wins where this list is older.

| part | state |
|---|---|
| rooms 30-34 load, are drawn, can be walked in and are joined by doors | played, by the user too |
| rooms 35 and 36 | seen with test aids only |
| row in the menu, box, start places for two | played |
| HCTP's light on the walls | seen in room 30 in a game picture; the user picked this look from an offline picture |
| light on the wrestlers | written and built; no comparison with HCTP's own picture |
| second faces on thin walls | played; the fault "a man in a wall" also had causes in the core, see section 50 |
| see-through layer on model 19 | converted since 23 Dec; potential fix, not confirmed in a game picture |
| objects placed and turned right | seen for doors, cars, crate and forklift; checked against the collision for others |
| objects see-through when a man is behind them | written; see section 50 |
| start places for 3, 4 and 6 | written, not run. Every room has its 15 places in the converter since 24 Dec. Rooms 30, 35, 36 and both worlds have them in the set `mods_b47b`; rooms 31 to 34 since `mods_b47c`. Rooms 32 to 34 use HCTP's six places, one for each slot whatever his team. In 31 the places beside the cars are 4 to 5 further from them than in HCTP |
| light changes in play (`show`) | in the sets since `mods_b47b`; read by the core from build 47 on, not run |
| taxi headlights, the helicopter's lamps and marks (`taxilights`, `helimark` props, parked at y 5000) | first in the set `mods_b47b`; the core does not place them yet |
| the title holder's mark (`titlemark`) | first in the set `mods_b47b`; the core does not place it yet |
| the round shadows under weapons (`weapon_shadow`) | written 26 Dec, checked in parts outside the game; in no set yet; the core's side is not built yet |
| object numbers 1000-1159 | HCTP Backstage uses 158 of the 160 from the next set on (five rooms, the mark, 17 shadows), 157 before |
| four taxi models (room 33) | written, not run; needs a newer build |
| set-up screen picture | made for all nine rows and checked by eye outside the game; the game side is not built yet |
| any of this in the Mod Maker | not written |

---

# 2. Effects: water, steam, smoke, glass, explosions

How particle effects of another game became SvR 2011 effects, how a room starts and places them, and what a modder would need
to add their own. The example is SmackDown! Here Comes the Pain ("HCTP"). Words such as pac, PACH, the core and `hctp.txt`
are explained in `10_rooms.md`.

More words used here:

- **effect**: smoke, sparks, spray and so on, made of **particles**: small flat pictures that always face the camera.
- **effect pack**: a group of effects loaded together, each with a number (its **id**).
- **slot**: a place in memory for one loaded pack. The game has 16.
- **PRTC**: 2011's particle script: the text of commands that says how one effect behaves.
- **update**: one step of the match, 60 a second.
- **row**: one entry in HCTP's table of particle effects. Each effect placed in a room names a row.

### 1. What it adds

- Effects of its own in a backstage area: fountain jets, shower water and steam, steam jets from valves, exhaust, car smoke,
  breaking glass, dust, sand, wall debris, an explosion.
- Their own pictures and their own numbers: births, life, speed, spread, gravity, size, fading.
- Effects that always run, effects an object starts when something happens to it, and effects that follow a moving object.
- A short darkening of the picture (the generator's lights-out).

The game already had all the parts. New are a mod's own pack, the writer for scripts, and the lines that place effects.

### 2. How it was done

#### 2.1 2011's effect system

The effect manager is at `*(0x82DDBBC8)`. Slot `s` holds its pack at manager + 52 + 8 x s + 4.

| slot | pack | used here for |
|---|---|---|
| 0 | the match pack, `/PCGE/GAME` in `prtcls.pac` | sparks (81-83), fire (210-213) |
| 3 | the effects inside the area's gimmick package | the room's own pack |
| 4-15 | free in a backstage match (guess) | nothing |

A pack is a PACH. Its entries:

- One entry per effect id, itself a PACH: part 0 the PRTC script, part 1 a block of textures (DXT5 DDS files with names). An
  effect without part 1 is a **copy**: it borrows the textures of another effect, its **master**.
- Entry **16000**, the share table: `u8 count, u8 0`, then 36 bytes per copy: `u16 0, u16 2, float id, float master`, zeros.
  Only copies listed here get their master's textures.

One id is one running effect. Starting it again clears it and begins anew. So five fountain rings need five ids: a master and
copies.

#### 2.2 The PRTC script

All numbers are little-endian. A script has a head of 92 bytes, one or more layers, then the commands, then the texture names.
`hctp_fx.write_prtc` writes a script with one layer. Rebuilding one of 2011's own effects with it gave the same bytes.

A layer: `rootchk`, type (2 = models turned in space), blend (0 normal, 1 additive: adds light), a name, the most particles
alive, the number of commands.

A command: `cmd_chk`, number, first update, last update (0xFFFFFFFF = for ever), count of values, the values, extra memory.

| command | does | values (P0, P1 ...) |
|---|---|---|
| 0 | births | P0 per update, P1 random part, P2 life, P3 its random part, P4 speed along +x, P5 random part, P6 cone, P7 axis |
| 1 | steady pull | P1 (positive = up), P3 1 = in the world's axes |
| 2 | fade | P0 updates in, P1 the age at which it starts to fade out |
| 3, 4 | shape births come from | P0 radius |
| 5 | turning | P0 angle, P1 random part, P2 turn per update, P3 random part (degrees) |
| 7 | moves the source | |
| 8 | drag | |
| 13 | size | from P0 to P1 between the ages P3 and P4 |
| 17 | texture scale, repeat | |
| 20 | start speed | P0-P2 x y z, P3-P5 random parts, P6 0 = turned with the effect (y down) |
| 21 | start angle | random part |
| 22 | texture | 16 bytes of name first |
| 25 | colour | |
| 27 | size by a list of ages | |

Read from the loader `sub_823DD148` / `sub_823DE718` and from 2011's own effects. Commands not in this table are not decoded.
The converter writes 0, 1, 2, 3, 5, 13, 20, 21 and 22.

The head holds the memory the effect needs. If it is too small the game writes past it. The sum is in `write_prtc`.

#### 2.3 HCTP's side

A row of its table (96 bytes, `GM.PAC`, group `GMMC_GOBJ`, entry 101) says: type, blend, most alive, tries and chance per
update, life, speed, steady drift, size, growth, spin, fade, gravity, length. Its texture is in the room's own texture bank.
Placed effects are in the room's list of objects, with a row number under 100.

#### 2.4 The conversion

`port/tools/hctp/hctp_fx.py`. It runs inside the room converter. Alone:

```
py hctp_fx.py <2011 pac folder> <HCTP stage folder> [out.bin]
```

prints the room's `fx` lines and writes the pack.

`build_pack` puts two sorts of effects into one pack, all from the player's own files:

1. everything from 2011's parking package `78PK`;
2. HCTP's rows written as scripts (`NATIVE`), each with its copies, ids 100 to 249. Only the ones the package's own `fx` lines name, and the master that has their
   picture. The converter stops when a line names an effect that is not made.

`native_script` turns a row into commands:

| HCTP | 2011 |
|---|---|
| tries x chance per update | command 0. 2011 only makes whole particles; for less than one an update, P0 is 0 and P1 is 4 x the rate |
| cone round the direction | mean speed and a random part per axis (command 20) |
| ring round the axis (types 17, 18) | command 0's own speed with a full turn round y |
| size: a square 5 x size across | 2011's square is 2 x size across: times 2.5 |
| fade in and out as parts of the life | command 2 in updates |
| gravity | command 1, negative, in the world's axes |
| the tilt of the placed effect | worked into the speed, because a placed effect here only gets a turn round y |

`share_table` lists the copies. `fx_lines` writes where each effect stands (2.2 and 2.6 of `10_rooms.md`: same move, drawn
turn).

`hctp_gimmick.build(effects=)` stores the pack as entry 1 of the gimmick package. The game loads it into slot 3 with the room
(`sub_824B8398`). A room without a pack of its own keeps `78PK`'s.

#### 2.5 The core's side

`src/hctp/fx.cpp`. Effects are only looks: nothing in the match depends on them.

| function | does |
|---|---|
| `FxAt` | starts an effect at a place with a turn |
| `FxStop` | no new particles, or everything gone at once |
| `FxPlaying` | asks if it still runs |
| `FxRow` | starts the `fx` line of this row nearest to a place, for a number of updates |
| `FxRowLater` | the same after a wait |
| `FxRowMove` | moves a running one (exhaust) |
| `FxRowStop` | stops it |
| `LightsOut` | darkens the picture for some updates |
| `UpdateFx` | once an update: stops, late starts, and the effects that always run |
| `RoomFxOff` | the room is left: all of its effects go |

The game functions used:

| address | does |
|---|---|
| `sub_82152258`, `sub_82152268`, `sub_82152288` | start, stop, remove. Request: `u8 slot, u8 id`, then four `u32` |
| `sub_82152300` | still playing? |
| `sub_82151950` | places it: slot, id, a 4 x 4 matrix |
| `sub_821505A0`, `sub_8269F3F0` | identity matrix, turned matrix |

The request and the matrix must lie in the game's own memory (its stack), not in the port's. None of these are hooked; the core
only calls them.

`UpdateFx` begins 30 updates after the room is set up. Effects that always run are looked at every 120 updates and started
again when they have ended.

Which event starts which row:

| row | effect | started by |
|---|---|---|
| 0, 1, 3-7 | fountain jets, splash, mist | always (rooms 35, 36) |
| 32, 34 | steam from a valve | the valve, until it is shut or after 250 updates (`room30.cpp`) |
| 55, 56 / 58, 59 | smoke of a crushed / hit car | the car, 10 / 300 updates (`room31.cpp`) |
| 45-47, 48-50 | generator smoke and sparks | the generator: three bursts of 40 updates at 0, 60, 100 |
| 148-150, 248-250 | the sparks' bounce off the floor, two places each | to be started with 48-50; ends by itself. Not started yet |
| 57 | forklift exhaust | driving; it follows the forklift |
| 35, 36, 37 | shower water, steam | the shower (`room32.cpp`) |
| 54 | sparks of the television | its break, 60 updates |
| 60, 61 | wall debris, dust | the wall's break, 90 updates |
| 13, 21 | fire and smoke of an exploding taxi | the taxi (`room33.cpp`) |
| 38, 39 | shop window glass, dust | the window's break, 60 updates |
| 15, 16 | sand | a man diving off a lion, 40 updates later, for 60 (`room35.cpp`) |

#### 2.6 Traps

| what went wrong | cause |
|---|---|
| nothing drawn, thousands of "object was gone" lines in the log | the copies were not in table 16000, so they had no texture |
| every effect drawn with splinters of wood | the table's entries began `2, 0` instead of `0, 2`; the loader skips those, and the last picture used by something else is drawn |
| steam drawn over things in front of it | the start request's value at +8 must be 1, as in the game's own call `sub_82534D40` |
| the fountain puffed | a borrowed effect ended after 65 updates and was only started again every 120. An effect that always runs needs births for ever |
| shower water and steam swapped, one of them 40 units away | the rows were mixed up; HCTP parks the steam elsewhere and moves it when it starts |
| a green glow behind the forklift | the borrowed effect was coloured |
| a crash as the match loads (24 Dec, `mods_b47`; the cause is likely, not proven) | every package carried all 167 effects, 867 KB unpacked. 2011 unpacks all packs of a match into one heap of 4 MB. Now only what the rooms use: 584 KB for HCTP Backstage, 360-454 for a single room |
| cyan pieces on the square | the spray 11 / 12 was converted where HCTP parks it, under the floor. HCTP moves it to a man in room 36's water |

An effect id the pack does not have is not an error: the game does nothing. With `SVR2011_TEST_HCTP_LOG` set the core writes
"effect slot/id not in its pack".

### 3. What is in the mod

| file | what |
|---|---|
| `gimmick.pac`, entry 1 of the package | the effect pack (2.1). Loaded into slot 3 |
| `hctp.txt`, `fx` lines | where each effect stands |
| `hctp.txt`, `steam` lines | the jet that hurts: `10_rooms.md` 3.3 |

There is no loose file for an effect or its picture.

**`fx <row> <slot> <id> <x> <y> <z> <turn> <always>`**

Example: `fx 32 3 101 119.81 -45.00 -538.41 0.7854 0`

| value | type | range | |
|---|---|---|---|
| row | whole number | any | the name objects ask for. Several lines may have the same row; the nearest one to the object is used |
| slot | whole number | 0-15 | 0 the match pack, 3 the mod's pack |
| id | whole number | 0-254 | the effect in that pack |
| x, y, z | units | inside the room | y down |
| turn | radians | | round the vertical axis |
| always | 0 or 1 | | 1: runs from the room's start |

All eight values are needed; there are no defaults. A line with fewer is dropped without a message. In a world the line belongs
to the `room` above it.

An effect is one running copy, so two lines that can run together need two ids.

The ids (a pack holds 2011's own from `78PK` and, of these, the ones its rooms use):

| ids | HCTP row |
|---|---|
| 100-102, 103-105 | valve steam 32, 34 |
| 110-114, 115-119, 120-124, 125-141 | fountain jet, splash, mist, ring |
| 142-144, 145-147, 148-150 | shower water, steam, steam |
| 151-153, 154-155, 156-158, 159-160 | car smoke, forklift exhaust, hit smoke, bike exhaust |
| 161-163 | sand |
| 230-231 | the bike's wheel marks: pictures lying on the ground |
| 232-234 | room 36: spray at the first and the second man in the water, 11 and 12 |
| 235-243 | room 36: rings on the basins' water (row 9) |
| 244-249 | the sparks' bounce |
| 164-166, 167-168 | wall debris, dust |
| 169-174, 175-180 | glass, its dust |
| 181-186, 187-192 | generator smoke, sparks |
| 193-195, 196-197 | television sparks, the struck spot in room 32 |
| 198-204, 205-211 | taxi explosion |
| 212-214, 215-217 | helicopter sparks, flash |
| 218-220, 221-223 | the struck spot in rooms 33 and 34 |
| 224-226, 227-229 | extinguisher, low and high |

250-254 are free.

The first id of each group is the master, the rest are copies. The `fx` lines use the copies.

### 4. What is data and what is still hard-coded

Data already: every effect's script and pictures, their places, which of them always run.

Still tied to HCTP:

| in | what |
|---|---|
| `room30.cpp` to `room35.cpp` | the row numbers, times and waits of 2.5's last table |
| `room31.cpp` | the generator's darkening: 160 updates at 0.15 of the whole picture; the `show` lines are to take its place |
| `fx.cpp` | the 30 updates before the first start, the check every 120 |
| `hctp_fx.py` | `FX` (row to effect, per room), `NATIVE` (rows, ids, copies, textures) |
| | the pack always starts from `78PK` |
| | a tilt is worked into the script, so all places of one row must have the same tilt |

What would have to change for modders:

1. An object's own line names its effects, for example `effect=<event>:<row>,<updates>,<wait>` on a `prop`: started at `break`,
   `hit`, `use`, or while it moves.
2. `fx` with a name instead of a row number.
3. A pack per mod for things that are not a room (an arena, a weapon, a move). `sub_82151D88` can load a pack into a free slot;
   this has not been tried.

### 5. How it fits a `.svrmod`

Today effects travel inside a room mod's `gimmick.pac`. For modders a readable source form is better, built into the pack when
the mod is saved. A proposal, nothing of it is written:

```
effects/steam.txt        one effect: the values below
effects/steam.png        its picture
```

**What the Mod Maker would ask for**

| field | control |
|---|---|
| picture | PNG with transparency |
| look | normal or additive |
| births per update, life, most alive | numbers |
| speed, direction, cone or ring | arrow and cone in the view |
| gravity, drift, drag | numbers |
| size at birth and at the end, spin | numbers |
| fade in, fade out | a small curve |
| runs | always, for some updates, or for ever until stopped |
| place, turn | drag in the room |
| started by | the room's start, or an object and an event |

A preview needs a small particle player in the Mod Maker. The table in 2.2 has what it needs for the nine commands the
converter writes. Starting points would be 2011's own effects from the user's own files, chosen from a list.

**What it can check before packing**

- ids under 255, each used once;
- every copy is in table 16000 and its master has a picture;
- every `fx` line names an effect that is in the pack (`bank_check.py` does this for slot 3);
- lines that can run at the same time have different ids;
- the head's memory sum fits the commands;
- an effect that always runs has no last update;
- the place is above the floor.

**Limits**

| what | limit |
|---|---|
| effects in a pack | ids 0-254 (255 means "all") |
| copies | 255 in the table |
| packs loaded | 16 slots; 0 and 3 are taken in a backstage match |
| texture names | 16 bytes with `.tga`, so 11 letters are safe; the converter uses 8 |
| pictures | DXT5; the converter makes them at least 64 pixels on the longer side. The largest that works is not known |
| particles alive | set per effect. The converter's largest is 120. What the game can draw in total is not measured |
| memory | the general memory. `78PK`'s pack is 105 KB, the converted one 237 KB, and each id takes 432 bytes more |

**With other mods.** The pack belongs to its area and is gone after the match, so two mods do not meet. Slot 0 is the game's
own pack: a mod must not replace it, because every match uses it.

**Online.** Effects are local. Both sides may even show different ones without harm, as long as no rule reads them. The steam
that hurts is a `steam` line, which is part of the match.

**What goes where.** Pictures and numbers taken from another game never go into the git repository. The HCTP effects are
delivered inside the HCTP backstage's `.svrmod`, by the user's decision of 23 Dec 2026: `95_svrmod_package.md`.

### 6. State

"Test aid" means a test helper started the event, not a player.

| effect | state |
|---|---|
| generator smoke and sparks | seen, test aid (borrowed 2011 effects). HCTP's own since `mods_b36`: not seen yet; glow and bounce in no set yet |
| shower water and steam | seen with the right pictures and timing, test aid, build 40 |
| fountain jets | shape and steadiness seen, but with a wrong picture; right pictures since set `mods_b40`: not seen yet |
| valve steam, forklift exhaust | the same |
| car smoke | started by the core; not seen |
| glass, wall debris and their dust | started in tests; not seen in a picture |
| sand, television sparks | started or written; not seen |
| taxi explosion | written, never run |
| bike exhaust 42, helicopter sparks 23 and 24, thrown-weapon hits 25, 26, 62 | in the mod, but the core does not start them |
| tyre marks 43 | in the converter since 23 Dec; the game code for it is not in a build yet |
| room 36's spray 11, 12 and rings 9 | in the converter since 24 Dec; the game code does not start them yet |
| effects hidden by things in front of them | written; potential fix |
| the lights-out | written; see section 50's record of the generator |
| anything of this in the Mod Maker | not written |

---

# 3. Room audio: music, background sound, place sounds

How a room mod gets its own music, a background sound for each room, and sounds that come from a place in the room.

Words used here:

- **Room mod**: a backstage mod with a row of its own (`docs/BACKSTAGE_MODS.md`) and a file `hctp.txt` beside its `manifest.txt`.
- **World**: a room mod that holds several rooms joined by doors.
- **HCTP**: *SmackDown! Here Comes the Pain* (PS2), the game the first rooms came from.
- **Bed**: a long loop that plays for as long as you are in a room (wind, traffic, a crowd far away).
- **Place sound**: a short sound made at a point in the room. It gets quieter with distance from the camera.
- **SE number**: the number of a place sound. The numbers are HCTP's own.
- **Variant**: a second number for a version of the same sound, for example another material. 0 is the normal one.
- **Act**: a numbered motion of a wrestler or an object. **Act frame**: its clock, 30 a second. The game does two updates per act frame.
- **Voice**: one sound that is playing. The port has 16 voices for all sounds it plays from files.
- **LUFS**: a measure of how loud something sounds. Closer to 0 is louder.
- **[G]**: a guess.

### 1. What it adds

In a normal backstage match SvR 2011 plays its menu songs and one garage sound. A room mod can now have:

- **Its own music**: up to 16 songs, shuffled. The song goes on through doors. The game's own music is muted meanwhile.
- **A bed for each room**, with more loops on top if wanted (the fountain's water is one). It changes when you go through a door.
- **Place sounds**, started by a frame of an act (a push, a footstep, a crash) or by the room's code (an engine, breaking glass).
- **Sounds that move**, such as an engine that follows its vehicle.
- **The player's own volume settings**: music follows the MUSIC setting, everything else the SFX setting. A change is heard within about a second.
- **The right behaviour at pauses, doors, restarts and the end of the match.**

### 2. How it was done

#### 2.1 Where the sounds came from

| Sound | On the HCTP disc | In the mod |
|---|---|---|
| Music | `BGM/BGM001.AFS`, entries 0-15: CRI ADX, 48 kHz stereo | `bgm00.mp3` to `bgm15.mp3`, 192 kbit/s |
| Beds | `BGM/BG_ENV.AFS`, entry 10 + (room - 30) for rooms 30-35, entry 1 for room 36: CRI ADX, 24 kHz, with loop points | `audio/amb<room>.wav`, 16-bit, only the part between the loop points |
| Fountain water (room 35) | a short note sequence in `PAC/SOUND.PAC`, bank `B8B5` | `audio/amb35_water.wav`, a 96 s loop |
| Place sounds | `PAC/SOUND.PAC`: a bank per room (`B330` to `B334`) and a general one (`BK2B`), Sony HD/BD | `sounds/r<room>_se<SE>_<variant>.wav`, mono, at the sample's own rate |

A modder with their own sound files needs none of this. The game only sees MP3 and WAV files and a few lines of text.

#### 2.2 The tools

The room converter `tools/backstage_port.py` does all of it as its last step (`hctp_audio`) and adds the lines to `hctp.txt`. The parts also run alone, from `port/tools/hctp`:

```
py hctp_music.py <disc> music <shared folder> [--vgmstream exe]
py hctp_music.py <disc> amb <room> <mod folder> [--music <shared folder>] [--vgmstream exe]
py hctp_music.py <disc> cheer <mod folder> --music <shared folder>      (the winner's scene's cheer alone)
py hctp_se.py <disc> <room> <out folder> <se>[.<variant>] ...
```

- `hctp_music.py` makes the music and the beds. Started alone, it does not make room 35's water; the room converter does.
- `hctp_se.py` makes place sounds.
- `act_se.py` has no command line. It reads the acts in the finished mod, looks up the sound keys in the original motions, writes the `actse` and `se` lines and asks `hctp_se.py` for each file.
- `bank_check.py` checks at the end that every sound file named in `hctp.txt` exists.
- `vgmstream-cli` decodes ADX and `ffmpeg` encodes. The Mod Maker has both. Without `vgmstream-cli` the room is still built, but gets no music, beds or place sounds.
- Settings: `SVR2011_VGMSTREAM` (path of the decoder), `HCTP_DOOR_SE=off` (writes `doorse=off`), `HCTP_ROOM36_BED=fountain` (room 36 gets room 35's bed and water).

#### 2.3 Levels

- The 16 songs measured -8.7 to -11.2 LUFS. All get **one** gain, which puts their average at -24 LUFS. One gain keeps the differences between songs.
- The beds get the same gain, so the balance between music and beds stays as it was.
- Place sounds keep their file level. The game code turns them down by a fixed amount (x 0.254, about -12 dB).
- With distance, a place sound is at full level up to 200 units from the camera and silent from 2000. In between it is `1 - sin(d / 2000 x 90 degrees)`. Height is ignored.

At exactly 200 units the level drops at once from 1 to about 0.84. That is how the curve is in HCTP.

#### 2.4 The game code

All of it is in `port/src/hctp/audio.cpp`, unless another file is named.

| Function | What it does |
|---|---|
| `AudioLoad` | reads the audio lines of `hctp.txt` when the room loads |
| `UpdateAudio` | runs every update: next song, bed of the current room, doors, pause, volume settings |
| `AudioDoor` | starts the bed's 0.8 s fade when a door scene goes dark (called from `doorscene.cpp`) |
| `AudioStop` | stops everything when the room unloads or the match restarts |
| `AudioEvent` | listens to the game's own sound events: pause, resume, music stop |
| `PlaySe`, `SeMove`, `StopSe` | start, move and stop a place sound |
| `ActSounds` | plays the sound keys an act has just passed (called from `act.cpp` for wrestlers and `objects.cpp` for objects) |
| `SoundEar` | gets the camera's place, which is where the listener stands (called from `camera.cpp`) |
| `HctpDropsSound` | keeps the game's `Play_Backstage_Ambient_*` sounds out of the room |

- `HctpDropsSound` is called by the hook on `sub_82BEC030`, through which the game posts every sound event by name (`superstar_mods.cpp`).
- The files play through `HostSoundStart` and its sister functions in `src/music.cpp`, the same player media mods use.
- `JukeboxHold` in `src/jukebox.cpp` mutes the game's own music and lets it go again.
- The match's frame counter is at `0x82E3CD0C`. The volume settings are floats at `*(0x82EC4C18) + 36`: +0 music, +8 SFX.

#### 2.5 What happens when

| Moment | Music | Bed |
|---|---|---|
| Room has loaded (30 updates) | a shuffled song starts, the game's music is muted | the room's loops start |
| Song ends | the next one starts | goes on |
| Door scene | goes on | fades in 0.8 s; the new room's bed starts when that room is there |
| Pause menu | pauses | pauses |
| Restart | stops; a new shuffle starts | starts again |
| Result of the match | goes on | goes on |
| Logo wipe after the match | fades in 0.5 s | fades in 0.5 s |
| Room unloads | stops, the game's music comes back | stops |

The shuffle keeps songs 0-3 and 4-15 apart: the first four songs you hear are always from 0-3. After the last song the same order starts again.

#### 2.6 Traps we hit

| What went wrong | Cause | What to do |
|---|---|---|
| The music cut out at the end of the match | The match's frame counter stops at the pin while the wrestlers still move. The code took that for a pause. | A pause now also needs the game's own pause event. Never read "the counter stands" as "paused". |
| Two songs at once | The game starts a menu song about 2 s after the room's music. The first test log left out frame 0, where it is posted. | Mute it with `JukeboxHold`. Swallowing the event broke the game's music state. |
| Beds stayed quieter than planned | A voice's level stops at 1.0. `vol=1.85` was accepted and played as 1.0. | What is above 1 is now added as gain when the file starts. A loud file can distort, so making the file louder with care is still better. |
| The fountain was far too loud and pulsed | Two note levels were swapped, and loops under a second long are heard as a beat. | Use long loops. The water is now 96 s, laid from crossfaded pieces. |
| A short silence at each loop end | The player lets the file run out and opens it again. | Potential fix: a looped `.wav` (16-bit) goes on from its top inside the running voice, on Windows, Android and Switch. So make the file seamless. |
| Hundreds of sounds in seconds, others lost | An act was held near its end and fired its keys at every update, or a caller fired every update. | The same key is played at most once per 0.4 s in one place, the same sound once per 0.25 s. |
| Place sounds 12 dB too loud | They were played at full level beside music that had been turned down. | The fixed x 0.254. |
| A door's shutting sound never came | Its key was one frame after the room switch. | In a door scene SE 102 is brought forward to frame 92. |

#### 2.7 Sounds by floor

- Each collision face has an attribute. Its second byte is the floor's material: 1 plain, 2 wood or grating, 6 wet, 9 metal. 0 or 255 counts as 1.
- The game keeps the byte of the face a wrestler touches in his own data (+462). `Material` in `audio.cpp` reads it there.
- An act's sound plays in that variant. If the room has no `se` line for it, variant 0 plays. Objects always use 1.
- SE 11 to 16 are falls on the ring mat. In a room they play as SE 33, the fall on a hard floor.
- `act_sounds` in `hctp_se.py` tells the converter which variants a room needs.
- SE 109, 110, 111, 138, 140, 154, 157 and 33 variant 5 play at full level from anywhere when the room's code starts them. That is a fixed list (`Everywhere`).

#### 2.8 Weapon sounds

- The game names a weapon's sounds from a fixed list of weapon ids. Weapon mods have ids from 160 up, which are not in it. So they made no hit or landing sound. Since 23 December (main, 4e07546c) the game asks for them as the weapon in the mod's `sounds=`, or else its `like=` [read in the code, not checked by ear].
- For the rooms' weapons, `WeaponSound` in `audio.cpp` steps in at `sub_825E69C0`, which every weapon sound passes, and plays the two sounds of the `wepse` line.
- The landing sound plays once per fall. Later bounces within a second are left out.
- `weapon_lines` in `hctp_se.py` writes the lines and the samples.
- This works only in a room mod. A weapon without a `wepse` line, and every weapon outside such a room, sounds as its `sounds=` or `like=` weapon.
- The game also has numbered sounds per weapon (a flying hit, landing from a throw, breaking) that may not pass this function. If so, a thrown weapon with a `wepse` line sounds twice. To be checked in a test log.

### 3. What is in the mod

#### 3.1 Files

| File | What |
|---|---|
| `hctp.txt` | all audio lines |
| `audio/*.wav` | the beds. About 5 to 8 MB each, the water 6 MB |
| `sounds/*.wav` | place sounds. About 0.5 to 2 MB for a room |
| `../_hctp_music/bgm00.mp3` to `bgm15.mp3` | the music, in one folder shared by all the rooms, beside the mod folders. 49 MB |
| `../_hctp_music/music.txt` | a note for the converter: `tracks`, `groups`, `gain`, `lufs`. **The game does not read it** |

The folder names `audio` and `sounds` are only our habit. The lines name the files, so any folder works.

File types:

- Music must be MP3, because the names are fixed.
- Beds should be WAV. The code reads the length from the WAV header, for its log lines only. On Windows MP3, M4A, AAC, WMA and FLAC should play too [G, not tried here].
- Place sounds: WAV was used. The other types should play too [G].

#### 3.2 Keys in `hctp.txt`

One line per entry, values separated by spaces. **Paths can't contain spaces.** Paths are relative to the mod folder. Unknown lines are ignored.

| Line | Values | Range and default |
|---|---|---|
| `music <folder> vol=<v>` | folder with `bgm00.mp3` to `bgm15.mp3`; level | `vol` 0 to 2, default 1. Above 1 the file itself is made louder. The last `music` line counts. No line: no room music, and the game's own music plays |
| `musicecho <room> <folder> vol=<v>` | a room; a folder inside the music folder with a second file per song, same names; level | The song's echo alone, at full strength. It is played along with the song. `vol` 0 to 1 is the room's strength (HCTP: 0.03 to 0.2). Use the song's sample rate. No line: no echo on the music |
| `amb <room> <file> vol=<v>` | room number; loop; level | `vol` 0 to 2, default 1. Above 1 the file itself is made louder. The first line of a room is its bed, further lines play on top. Room 0: the cheer of the winner's scene after a match |
| `se <room> <se> <variant> <file>` | room number; SE number; variant; file | whole numbers. If a variant has no line, variant 0 is played. No line at all: silent |
| `actse <act> <frame> <se> <variant>` | act number in the mod; act frame; SE number; variant | whole numbers. As many lines per act as wanted. They count in every room of a world. The variant is read but not used: the floor decides it (section 2.7) |
| `wepse <weapon> <hit se> <drop se> [<break se>] [steps]` | a weapon of `_hctp_weapons` by its folder, or one of the game's own by its number; the sound when it hits a man; the sound when it lands; the sound when it breaks; `steps`: a man walking with it is heard | whole numbers, the last two in any order. No break number: breaking is silent. The number of a game weapon, the break sound and `steps` need a build after 48. No line: it sounds as its `sounds=` or `like=` weapon, see section 2.8 |
| `doorse=on` or `doorse=off` | sounds of the exit act in a door scene | default on. Written without spaces |
| `floorse=on` or `floorse=off` | on: SvR 2011's own steps and falls sound as HCTP's in the room (walking silent, running and other steps SE 2, big steps 3, falls 33, by floor material) | default on. Needs `se` lines 2 and 33 for the room, else SvR 2011's own stay. Written without spaces |
| `sound <se> <file>` | an older kind of place sound | still read, but no code plays it any more. Don't use it |

Examples:

```
music ../_hctp_music vol=0.875
amb 35 audio/amb35.wav vol=1.00
amb 35 audio/amb35_water.wav vol=0.67
se 33 154 0 sounds/r33_se154_0.wav
actse 12632 65 115 0
doorse=on
```

`vol=` has to come straight after the file or folder. The room number is the one in the world's `room` line, or `hctp=` in `manifest.txt` for a single room.

The converter writes `music` with `vol=0.875`, and `vol=1.470` for room 36 alone, which is HCTP's level for its arenas. A world has one music level for all its rooms.

If a bed's file or the music folder is missing, the game writes a warning to its log and plays on without it. A missing place sound gives no warning at load.

### 4. What is data and what is still hard-coded

Already data: which files play, their levels, the bed per room, the place sounds per room, and which act frame plays which sound.

Still in the code:

| In the code | Where | What it should become |
|---|---|---|
| Song names `bgm00.mp3` to `bgm15.mp3`, and 16 songs | `NextTrack`, `Shuffle` | a list of files, any names and types |
| Shuffle groups 0-3 and 4-15 | `Shuffle` | a key, or the folder's `music.txt`, or simply one group |
| The bank check asks for all 16 songs and `music.txt` | `bank_check.py` | check only the songs named |
| Fades 0.8 s (door) and 0.5 s (match end) | `kFadeSeconds`, `kEndFade` | keys, with these as defaults |
| Place sound level 0.254, distances 200 and 2000 | `kSeLevel`, `Near` | `vol=`, `near=`, `far=` on the `se` line |
| Which sounds play at full level from anywhere | `Everywhere` | a word on the `se` line |
| HCTP's materials per room and weapon sounds | `hctp_se.py`: `FLOOR_MATERIALS`, `WEAPON_SE` | read from the mod's collision and the weapon's manifest |
| Which exit acts sound in a door scene: only those with an SE 101 key | `ActSounds` | a mark on the door or the act |
| SE 102 brought to frame 92 in a door scene | `kShutBefore` | the right frame in the `actse` line |
| Which acts and sounds the converter looks for | `act_se.py`: `CODE_SE`, `CAR_OBJ_ACTS`, `H3`, `OBJ_H3` | not needed for a modder's own sounds |
| Sounds started by room code | see below | a sound field on the object or event |

Sounds started by code, each with its SE number written in:

| SE | What | File |
|---|---|---|
| 162 | steam jet | `room30.cpp` |
| 33 variant 5, 111 | car hit, car crushed | `room31.cpp` |
| 150 | forklift engine, a moving loop | `room31.cpp` |
| 148 (`0x94`) | bike engine, a moving loop | `rides.cpp` |
| 32 | the shopping cart rams a man | `rides.cpp` |
| 138 | sandbag | `room32.cpp` |
| 109 | taxi explosion | `room33.cpp` |
| 154 | shop window | `room33.cpp` |
| 159 | helicopter, a moving loop | `room33.cpp` |

A modder can already change how these sound, by pointing the `se` line of that room and number at another file. They can't yet put such a sound on an object of their own.

Not possible yet: a loop that stands at a fixed place (a radio, a fire). `PlaySe` can do it, but no line in `hctp.txt` starts one. A line such as `loopse <room> <se> <x> <y> <z>` would be a small job.

### 5. How it fits a `.svrmod`

#### 5.1 The package

A `.svrmod` is a zip of one mod folder. The launcher unpacks it into `Mods/Backstage/<id>/` and nowhere else. `audio/` and `sounds/` travel in it as they are.

**The shared music folder does not fit.** `../_hctp_music` lies outside the mod folder, so the package can't carry it. There are two ways:

1. **For a modder's own music: put the songs inside the mod**, for example in `music/`, with the line `music music vol=1`. The game reads this today, because the folder is relative to the mod. Nobody has run it.
2. **For the converted HCTP rooms: the Mod Maker makes the shared folder on the player's machine**, once, from the player's own disc, and puts it in `Mods/Backstage/_hctp_music`. The game's list of rooms skips it, because it has no `arena.pac`.

**Never put sounds converted from a game disc in a package that is shared, in a release or online.** The rooms built from HCTP hold such sounds, so those mods are made at home and stay there.

#### 5.2 What the Mod Maker should ask

- **Music**: a list of songs with add, remove and play; one level for all. Until the names are free, it writes them as `bgm00.mp3` and up, as MP3.
- **For each room**: a bed, further loops on top, a level for each. A play button that repeats the loop, so a bad joint is heard.
- **Place sounds**: a table of SE number, variant, file. Names would help more than numbers ("push", "glass").
- **Act sounds**: pick an act, scrub through its motion, drop a sound on a frame.
- **Door sounds**: on or off.
- Numbers for new sounds: use some that HCTP doesn't use, for example from 200 up. HCTP's room sounds are 100-162, its general ones 1-87, and 319 is the water. Nothing in the code limits the number.

With fewer than 16 songs the game plays those it finds. Their numbers still matter: 0-3 are always played first.

#### 5.3 What it can do and check before packing

- Level the songs together to -24 LUFS with one gain, and give the beds a level under them. HCTP's room 35 bed measured -39 LUFS, its water -43, the music as played about -25. Those are good targets.
- Warn about `vol` above 1. It makes the file louder, so a loud song can distort.
- Warn about beds shorter than about 20 seconds. We use 50 to 96 s.
- Every file named exists, no spaces in paths, every `amb` and `se` room number is a room of the mod.
- Every `actse` act exists in the mod and its frame is inside the act.
- Every `actse` sound has an `se` line in at least one room. Without one it is silent, which may be meant.

#### 5.4 Limits

- **16 voices** in all for everything the port plays from files. Music takes 1, each bed or layer 1, each engine 1. If none is free, a new sound is not played. Media mods share them.
- A player for a voice is made the first time it is needed and then kept, so many sounds at once cost some memory for the rest of the session.
- No limit in the code on the number of `se`, `actse` or `amb` lines. The biggest world has 136, 238 and 5.
- Sizes of our sets: a single room 6 to 16 MB of sound, the biggest world 38 MB, the music 49 MB. The files are read from disk as they play. They do not use the game's own memory heaps.
- Sounds are not placed left or right, only louder or quieter.
- **Echo is part of the files.** The player has none of its own. Songs are the exception: their echo is a second file (`musicecho`), because a song goes on into rooms with another echo. Our converter writes each room's sounds and beds with that room's echo in them, as strong as HCTP has it. SvR 2011's own sounds (voices, crowd, hits) get theirs while they play: the game reads the echo's numbers from `chip.txt` in the folder a `musicecho` line names, and takes the strength from that line. Without `chip.txt` they stay dry. In your own mod, put the echo into your WAV files: a sound that plays once needs its tail in the file, a loop needs the tail folded back into its start.

#### 5.5 With other mods and online

- Only the room that is being played is heard, so two room mods don't disturb each other.
- **Media mods**: a pack that replaces the menu music plays it itself, outside the game's music player. Whether it is muted in a room is not tested.
- **MY MUSIC** songs of the jukebox are held back in the room and come back after the match.
- **Online**: sound changes nothing in the match. It has its own random numbers, so each player may hear another song. Sound files are left out of the check that compares two players' mods. `hctp.txt` is part of it, so a changed level counts as another version of the mod.
- **Sending mods to players who join**: today the game loads such copies of superstar mods only. If room mods are added, two things matter. MP3, WAV, M4A and OGG are allowed file types; FLAC, AAC and WMA are not (`modmaker/svrfmt/mod_travel.cpp`). And rooms made from a game disc must be kept out, because their sounds would be sent too.
- **Backstage mods are switched off in normal versions of the port** (`BackstageModsOff` in `src/no_mods.h`). Until that changes, a room mod can be installed but does not play.

### 6. State

"Seen in the log" means a hidden, muted test: the right thing was started at the right time, but nobody listened. "The user" is the port's owner, in normal matches.

| What | State |
|---|---|
| Music starts once, goes to the next song | seen in the log in all rooms; heard by the user in play. Level not judged yet |
| The game's own music muted in the room, back after the match | seen in the log and in the measured sound level |
| Beds, their loops, the change at a door | seen in the log; heard by the user in play |
| Pause and resume | seen in the log of the user's own match, in the version before the match-end change. To be run again |
| Fountain water, new version | potential fix. The old one was reported as strange and too loud; the new one has not been heard |
| Room 36 with HCTP's crowd bed | converted, not heard |
| Music and bed going on under the result, 0.5 s fade at the wipe | potential fix. Compiled only, never run |
| Place sounds of the acts (locker, TV, toilet, racks, wall, drums, crates, shutter, sandbag) | seen in the logs of the user's own matches, builds 37 and 40, no test aid. How they sound has not been judged one by one |
| Door sounds (101, 102) | seen in the logs of the user's own matches. The quieter level was chosen by the user |
| Forklift and bike engine | start and stop in the logs of the user's own match and of played tests |
| Taxi sounds (107, 109, 110) and the shop window (154) | written; not in any log of 22 and 23 December |
| Extinguisher (157) | converted, not started by any code |
| The game's garage sound kept out | seen in the log of a user's match |
| Step and fall sounds by floor material | potential. Code written; the samples come with the next converted set. The same for wet steps in room 36's water (standing or walking in it; falls there mostly stay dry, as in HCTP) |
| Full level from anywhere for car, glass, wall, sandbag and taxi sounds | potential. Compiled only |
| Room 36's music at HCTP's level | potential. Compiled only |
| Hit and landing sounds of the rooms' weapons | potential. Compiled only; the lines come with the next converted set |
| Echo per room, as HCTP has, in place sounds and beds | potential. In the converter, measured, not heard; comes with the next converted set |
| Echo on the music | potential. Written, files checked, never run in the game or heard; needs build 46 and the converted set after `mods_b45` |
| Echo on the game's own sounds | potential. Written and measured outside the game; needs a build with it and a converted set with `chip.txt` |
| Gap at the loop end (beds, engines) | potential fix, all systems. Tested with the player code alone, not on a phone or console |
| Songs inside the mod folder | should work from the code; a test package with songs and echoes was built and read back. Never run in the game |
| The winner's scene with the winner's music, which HCTP plays after a backstage match | the sound is written (his theme in this game, looped, and HCTP's cheer from the `amb 0` line; both fade as the scene ends), not played yet. It needs the scene itself, which SvR 2011 does not have here |

---

# 4. Doors, door scenes and joined rooms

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

### 1. What it adds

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

#### The gates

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

HCTP's gate 201 leads back to the arena. It is left out so far: nothing here can change the arena in a running match. What to try: `re_doors.md` section 3.

#### The travel rules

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

### 2. How it was done

#### 2.1 Where the source game keeps it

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

#### 2.2 The tools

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

#### 2.3 Joining the rooms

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

#### 2.4 The door leaf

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

#### 2.5 The door scene, step by step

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

#### 2.6 The camera shots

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

#### 2.6a The motorbike and the forklift (written for build 46, **never built or run**)

HCTP leaves both in the parking lot. Taking them along is the user's addition: rooms 31, 34 and 33, through the ways 206/207 and 209/210.

- Facing out within 24 of the way the rider reads `Y  GO TO ..`; anywhere else Y gets him off. Not with the forks up or a man dragged along.
- No exit act. He rolls out for 72 updates, black from the 40th on. The gate's `doorcam` shot is used, as the moving one follows a man on foot.
- He arrives on foot like the others, and is put back in the seat while the picture is black. The others stand 18 to its sides.
- A vehicle left in another room is back in the parking lot when that is entered again, as everything in a room is new at each visit.
- `rideway.cpp`. The vehicle's effects and engine sound are looked up in room 31's lines, so nothing in `hctp.txt` changes.

#### 2.6b The room's own cameras (written for build 47, **never built or run**)

HCTP has two cameras in its rooms, and no camera of a move's own.

- **The match camera** keeps its heading, looks 22.5 degrees down and moves until the men's heads and feet take the right part of the picture. It goes by
  their size in the picture, not by the distance on the floor. `fitcam.cpp`, on with `fit=1`. The `cam` line's `k` still makes it nearer or farther: 2.5 is HCTP's.
- **Fixed cameras** in four rooms (30, 31, 32, 35: 15 places in all). A move with a camera of its own, begun there, is shown from a fixed point that turns
  with the men and closes in slowly. `areacam.cpp`; `area_cams.py` reads the places from the player's disc.

Those cameras stand where the player never looks from: inside the front walls. So the `behind` model of these rooms also has the front walls,
the ceilings and the far cars. Checked offline from all 32 eyes: nothing in the way, no holes but doorways seen past the pieces and the sky.

#### 2.7 Traps, with their cause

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

### 3. What is in the mod

#### 3.1 Files

| File | What doors and worlds need in it |
|---|---|
| `manifest.txt` | the row, `hctp=`, start places, fight box |
| `arena.pac` | all rooms' models, textures and collision |
| `gimmick.pac` | the leaves, the exit acts, the leaf keys |
| `hctp.txt` | the lines below |
| `sounds/` | the door sounds, as WAV files |

#### 3.2 `hctp.txt` lines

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

#### 3.3 `manifest.txt` keys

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

### 4. Data, and what is still hard-coded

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

### 5. How it fits a `.svrmod`

#### 5.1 The package

A `.svrmod` is a zip of one mod folder. A world is one `type=backstage` mod:

```
manifest.txt   arena.pac   gimmick.pac   hctp.txt   sounds\   audio\   vs\
```

It installs to `Mods\Backstage\<id>\`. All rooms of a world must be in one package. A gate cannot lead into another mod.

HCTP's worlds also use two shared folders beside the mod, `_hctp_weapons` and `_hctp_music`. They are not in the package.
A modder's package should not depend on them.

**Converted HCTP rooms must not be shared.** They hold the disc's models, sounds and animations. Each player converts their
own disc. A package to share needs the modder's own models, animations and sounds.

#### 5.2 What the Mod Maker must ask for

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

#### 5.3 What it can check before packing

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

#### 5.4 Limits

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

#### 5.5 With other mods and online

- **Backstage mods are switched off in the released game** (`BackstageModsOff` in `port/src/no_mods.h`). They load only with
  the test setting `SVR2011_TEST_BACKSTAGE_MODS=1`. This has to change before any of it can be shared.
- **Other backstage mods:** worlds with a row of their own live side by side. If two use the same `gimmick=` name, only the
  first gets its objects and doors.
- **Other mods:** superstars, moves and weapons are not touched by the door code.
- **Online:** both players need the same backstage mod; the lobby compares them and refuses a backstage match otherwise.
  Everything a gate decides comes from shared match data, so both games decide alike. Every wrestler counts as a player.
- **Replays** play the match again from its inputs, so a door scene should play again too [L, not tested].

---

### 6. State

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
| The winner's scene after a match | 39 scenes convert; 2011 skips the scene after a backstage match, the reason is being looked for |
| A world made of a modder's own rooms | **never tried**; section 5 is a plan |
| Gate that leads to a missing gate | the game does not catch it; the converter never writes one |

Known fault: a weapon lying within 14 units of anyone at the switch also shows up in
the next room, at the same coordinates.

---

# 5. The play code: rooms that react

HCTP = SmackDown! Here Comes the Pain (PS2). Its backstage rooms were rebuilt in SvR 2011. This section covers what the
**game's code** does with them. Rooms and models: `10_rooms.md`. Doors: `40_doors_worlds.md`. Weapons: `60_weapons.md`.
Motions: `70_animations.md`.

Words used here:

| word | meaning |
|---|---|
| act | one motion of a wrestler or an object, called by its number (`12034`). A wrestler's act is also his state: 2011 has no other |
| pair act | one act played by two men together: track 0 the one who does it, track 1 the one it is done to |
| room bank | the motion file in the mod's `gimmick.pac`, holding the room's acts |
| prop | an object of the room: a car, a crate, a locker |
| kind | the word in a `prop` line that says which behaviour the code gives it |
| update | one step of the match, 60 a second |
| COM | a wrestler the computer plays |
| whip | an Irish whip: a man thrown so that he runs |
| hook | our code run in place of, or around, one of the game's own functions (`sub_82xxxxxx`) |

Axes: x across, z into the room, **y goes down** (a roof is at y -30). A wrestler is about 17 units tall.

### 1. What it adds

SvR 2011's own backstage has fixed fights: one act per object, a few hot spots, nothing to climb far or to drive. These
rooms add:

- **Objects that take a man in**: thrown into a crate, a locker, a toilet, a shower, a shelf, a shop window or the side of a
  trailer, he plays that object's own act, and the object plays its half.
- **Objects that fall or break**: box stacks, railings, pipes, drums, a wall in two steps, a cage roof, car parts. Some leave a weapon.
- **Machines**: a switch with a shutter and a rolling cart, valves with steam that burns, treadmills, a swinging sandbag, an
  electric box that hurts and dims the lights.
- **Heights**: climbing by walking or running into a wall, ladders, poles, jumping down, falling off edges with damage.
- **Vehicles**: a forklift that lifts and tips a box, a motorbike that drags and throws a man, a shopping cart, and a helicopter ladder.
- **Traffic**: taxis that run a man over and can blow up.
- **One button (Y)** for all of it, with a prompt on screen.
- **COMs that follow** a player up and round things.
- **A camera** that keeps its heading and fits everyone in; objects between it and a man fade.
- **Match rows** for 2, 3, 4 and 6 men.

### 2. How it was done

#### Files

Everything is in `port/src/hctp_room.cpp` (the update of a match) and `port/src/hctp/` (shared header `hctp.h`).

| file | does |
|---|---|
| `room_data.cpp` | reads `hctp.txt` |
| `state.cpp` | turns act numbers into "standing", "lying", "whipped", "striking". No other file does this |
| `act.cpp` | the act player: the only code that starts and ends a room act on a wrestler |
| `fighter.cpp` | puts a wrestler somewhere (place, body and motion root together) |
| `objects.cpp`, `moving.cpp` | props: motions, showing, fading, their collision |
| `interact.cpp` | the Y button and its prompt |
| `climb.cpp`, `wallclimb.cpp`, `fall.cpp`, `sweep.cpp` | climbing, falling, not passing through walls |
| `stuck.cpp`, `whip.cpp` | a man whipped into an object; the way a whip goes |
| `rides.cpp` | motorbike and cart |
| `spray.cpp` | the fire extinguisher: low and high spray, its shots, 300 units |
| `weaponuse.cpp` | what the buttons do with a carried weapon: blows, throw, catch, letting go |
| `armwalk.cpp` | standing and walking with a carried weapon; a man's own stance with empty hands |
| `meter.cpp` | the special meter |
| `cover.cpp`, `hold.cpp`, `lying.cpp` | pins, submissions, how long a man lies |
| `room30.cpp` .. `room35.cpp`, `room_svr.cpp` | what belongs to one room |
| `follow.cpp` | the COM's way to its opponent |
| `comchoice.cpp` | what the COM picks to do: weapon, throw, whip, other opponent, helicopter, cover to break up |
| `camera.cpp`, `light.cpp`, `fx.cpp`, `audio.cpp` | camera, light on the men, effects, sound |
| `world.cpp`, `doorscene.cpp` | several rooms as one stage, doors; weapons that hang in the air come down |
| `match_value.h`, `match_files.cpp`, `match_sums.cpp` | the room's online value and the online step check |
| `log.cpp` | the test log, one line per man per update |

Hooks outside those files: `match_types.cpp` (the menu row, start places, the fight box, the camera's view), `arena_mods.cpp`
(reads `manifest.txt`), `frame_rate.cpp` (calls the room update once per match update), `superstar_mods.cpp` (sound events).
Each acts only while an HCTP row is being played.

#### Order within one update

1. `HctpBeforeFrame`: men who must stay where they were put are put there again.
2. The game's own update.
3. The camera's view is built; `HctpCamera` changes it.
4. `HctpRoomUpdate`: states are read, room acts looked after, then objects, vehicles, climbs, falls, the COM, effects and sound.

#### Starting an act on one man

1. Check that the room bank has the act: `sub_82394520(bank, act, x, y)`. An act that isn't there freezes the man.
2. Write his place into the motion root ("CMMD", +176..+184). Without this the act starts where he was last *placed*, not
   where he stands.
3. Start it with `sub_82396E80(man, act, x, y, start frame)`.
4. Set collision flags **after** the start, because each start clears them: +496 passes walls and stage floors but keeps the
   ground, +556 no stage collision at all, +564 no push between men.
5. Place him after the start, not before.
6. Watch it every update until it ends.

An act ends in one of four ways: its data jumps to a next act; it stands on its last frame (we put him on his feet, or on
the floor); the game replaces it (a hit), and then we let go; or its time limit runs out. **Every act needs a time limit.**
Default: twice its length plus 120 updates.

#### Pair acts

Start pairs with the game's own `sub_8218F550`, never as two single acts. Two single starts leave both men without a partner,
and the game crashed in act 1000 because of that.

#### Throwing a man into an object

HCTP starts the pair act while the thrower still holds the man. 2011 lets go first, so there are two ways here:

- **Whipped into it, he goes in alone** (crate from its front, locker, toilet, shower).
- **He sticks to it, stunned**, and the pair act plays when someone grapples him there (trailer, fountain). This is how
  2011's own backstage objects work, and the user asked for it. It uses 2011's acts 12210 (tall object) and 12200 (low), and
  the hook on `sub_824B3A88`, where the game asks for an object's pair act.

A whip has 8 directions, picked by the stick (hook on `sub_8231C398`). Before that nearly every whip went along one axis.

#### Who gets knocked down

What a man is doing is a mask: 1 strike, 2 own run, 4 whipped or falling, 8 running strike, 16 weapon strike. An object names the
masks it answers to. **A man who strikes an object is never knocked over by it.** The drums are the one exception, as in HCTP.

#### Climbing

Each collision triangle of 2011 has one attribute byte. The converter puts HCTP's climb bytes into it (`climbattr 1`), and
`wallclimb.cpp` has a table from byte to act:

| byte | wall | act: own run or walk / whipped |
|---|---|---|
| FE | car roof | 12501 / 12502 |
| FB | crate side | 12541 / 12504 |
| FD | crate top to walkway | 12542 / 12544 |
| F4, DF | ladder, cage panel | 12503 |
| E0 | street ladder | 12669 |
| E6 | up to the top level | 12817 |
| E7, E8 | up a ledge | 12816 |
| DC | truck roof | 12823 |
| DD | other ledge | 12616 |
| E5 | other ledge | 12501 / 12502 |
| F7 | other ledge | 12542 / nothing |
| D9 | other ledge | 12542 / 12504 |
| E3, E2, DE | fountain rim, water, a way through a wall (run only) | 12621, 12628, 12638 |
| DB | out of the broken cage roof | the player, stick held to the wall |

A man climbs when he runs into the wall head-on (within 34 degrees), or keeps walking into it for 20 updates, or holds the
stick into it for 24. The last two are ours: HCTP only asks for the run.

#### Falling

A man high up with nothing under his feet falls: 0.08 per update added to his speed (HCTP: 0.09, not changed yet). Falls over 25 units end in act 676 and
take health off. The amount follows HCTP's rule: 31 per body part, changed by strength and stamina, 20 for a COM of
equal rating. A floor is found by pushing a small sphere against the room's triangles (`StageSphere`, `sub_826AB2E8`).
Slobber Knocker's 1.5 times fall damage is missing.

#### Damage

HCTP's acts carry a damage event (86), but 2011 clears the damage record of acts it doesn't know. So the amounts are in the
code: four numbers for head, body, arms, legs (0-31 each). Example: locker `0, 12, 0, 0`, electric box `6, 12, 4, 4`.

**What a hit takes** (`lying.cpp`, `meter.cpp`; written 25 Dec, not played). Every man has 120 of health in each of four parts, head, body, arms and
legs, in HCTP, SYM and 2011 alike; 72 in the ten-minute match. Backstage, 2011 itself makes much more of a hit than those games do. In HCTP's and SYM's
rooms these steps are left out:

| 2011 backstage | in these rooms |
|---|---|
| the mean of the parts a hit lands on goes to all four | each part takes its own |
| a finisher takes 3 times, a signature 1.5 times as much | no factor |
| finishers and dives take up to 3 times as much by the height | no factor |

**Blows** take the source game's own amounts, if the package has them: one `blow <act> <head> <body> <arms> <legs>` line per act
(3000 to 3999, 0 to 31 each, not all 0), read by the converter from the maker's disc. A line that is out of range is refused with a
warning, not used. Which of 2011's blows stands for which of HCTP's is our choice: one hit takes one amount, and a single amount goes to
its own part.

**A man grabbed in the air** (act 660) takes `blow 660 <head> <body> <arms> <legs>`, and the grabber's meter gets it like any hit. Without the line: 0, as 2011
has it. 2011's own record for it is a constant in the program, so the amounts are put there for this one call (lying.cpp, sub_822E1500).

**A reversed special** (meter.cpp, sub_82213AE8). HCTP's rooms: the man who tried it loses one of his stock, the other nothing. Rooms with SYM's
game code: both lose one, and a man with none can't reverse one. The button is 2011's.

**The time for a reversal** in HCTP's rooms (reversal.cpp, sub_8221DD88), for blows, grapples, specials and a thrown weapon alike: the press may be 18 updates old, less
2 for each reversal lately (6 at the least), and half his ability more; difficulty plays no part. Each hit on him takes one off that count, but the more he is
hurt, the higher it stays. A press too early blocks him for 30 updates. OURS: the ability is his own technical rating in 2011, a fifth of the menu's.

Nobody reverses or catches who rides a vehicle, has the cart, or stands, walks, runs or strikes with a weapon in his hands, as in HCTP.

**The computer man's reversal.** `comreverse <state> <difficulty> <blow> <grapple> <armed> <special>` in hctp.txt, above the first room: 16 lines, states 0 on his
feet, 1 in a grapple, 2 groggy, 3 down, difficulties 0 to 3, numbers -100 to 100, which the converter reads from the maker's disc. When his target strikes,
grapples or starts a special, he rolls once and not again for 31 updates: a number from 0 to 99 must be below the line's number + his health in the parts it takes
+ his ability (+ the hits he took in a row, when he is down). Then he presses, and the time above decides as for a player. Without all 16 lines, in SYM's rooms
and with the normal moves on, he reverses in 2011's way. Written 26 Dec, potential until it is played (reversal.cpp, sub_828162C8).

**The other man's special** in HCTP's rooms: a player with two in stock who holds RB has the other man's two specials in the place of his own,
in the first 30 updates (half a second) of the act he is in; it costs two. The computer man never does it (sub_828BE038, sub_822DA8B8). In 2011 it needs an ability and
costs one. All of this was written on 26 Dec, potential until it is played.

Without such a line the older numbers hold, and they are **ours, not the disc's**: blows (acts 3000 to 3499) take 3.5 times 2011's
amount off head and body, 12 at most. Stomps and drops on a lying man (3850 to 3999) take 3.5 times as much off every part, 9 at most.
2011's records are made for the spreading, and without it a punch would take 2 where both games take about 7.

The special meter gets exactly what the health loses.
With "normal moves" on, and outside these rooms, everything is 2011's. `SVR2011_TEST_HCTP_DAMAGE=0` gives 2011's damage back for a comparison.

#### Reactions to a hit

HCTP and 2011 choose a standing man's reaction by the same angles and hit balls, but the act numbers don't mean the same thing in both
games. Playing HCTP's number as it is once sent a man 118 units across the street. `HitActOf` (`hctp.h`) therefore turns HCTP's number into
2011's act. `React` (`act.cpp`) first looks for HCTP's own motion in the room's bank, stored under 2011's act number with
**kind 60 + HCTP's variant** (2011 itself uses kinds 0 to 5). So 2011's rules for a man being hit still apply to it. If HCTP has several variants, each
is equally likely. A sound for such a reaction is an `actse` line for act + 65536 x kind. Used by thrown weapons and the extinguisher's
spray. Written, not played; the motions come with set `mods_b51`.

#### Loose and lying weapons

2011 rests a weapon on the hit balls of the stock weapon it stands for (`like=`), so a lid hung 2.2 above the floor and an extinguisher 5.8.
A room's own weapon now meets floor and walls with the balls of its `weapon_spheres` line, turned with the weapon:

| act | what | balls |
|---|---|---|
| 15160 | in the air | as in the line, radius at least 3 |
| 15170, 15000 | landing, lying | as in the line |
| 15010 | standing (chair set up, locker door) | as in the line; the chair has a point of its own in HCTP. Only if the set has HCTP's motion 15010 |

- The weapon's own place never goes below the floor. That stop is **ours**: the TV's balls end above its place, and it would sink.
- Every loose weapon falls by act 15160. 2011's own fall (15305) needs a physics body that the rooms' weapons don't have.
- 2011 finds that body by the weapon's **number**, in a table of the game's own. A mod's number can meet another thing's entry there: the chair
  (196) and the pipe (189) did, and were lost when thrown with B: 185 to 200 there are pieces of the Hell in a Cell fence, and a body moves the
  bones of its own names. The rooms' weapons get no body any more (`sub_821B1038`).
- A **player's own weapon mod** outside these rooms is thrown with B when 2011 throws its `like=` weapon and the mod's model has the bones that
  weapon's body moves: 4 chair (`root`, `bone03`), 90 mop (`root`, `bone01`), 15 belt, 60 crutch, 63 trash can, 88 kendo stick, 89 guitar and
  102 sledgehammer (`root`). It then flies with the `like=` weapon's body, whatever its own shape is. Every other mod has no body and stays in
  the hand. The log says for each mod at the start if it can be thrown, and why not. Potential until played.
- One that stands still in the air for half a second is let go again.

Act 15010 is written and not played yet.

#### Throwing a weapon

B throws the weapon he holds, 15090 standing and 15100 running; A lays it down. The motions are the weapon set's: a set without a throw for its type
can't throw, and the log says so ("can't throw .. the room set has no motion"). In SYM's rooms the same code runs, with SYM's sets. A man hit while he stands still with
a weapon keeps it, in both games. The bodiless weapons, SYM's rooms and the last two points are written, not played.

#### How a man stands

In HCTP a man stands in his own stance backstage too, and in a tired one (1705) once a part of him is under a fifth; thirteen stances never change. 2011 plays one stand for
everybody there. The room's `stances.ymb` has 2011's own stances in the form that walk plays (YMBs, id = the stance's act, x 10). Without the
file it's 2011's stand. Written, not built; no package has the file yet.

#### Stamina

HCTP has none. With "normal moves" off, 2011's stays full in HCTP's rooms, so nobody tires from running or drops his weapon for it. Not in SYM's rooms. Written, not played.

#### Things that are solid

A prop's triangles (`tris=`) are taken out while it moves and put back when it rests. A second shape for later, such as a crushed car's, is a
`collision` prop with `off=1`: its triangles are out until the code changes over to it. The crushed roof is 13.4 high, the whole one 17.4.
The sandbag keeps men out of it, and the push of a solid thing moves both men of a hold or throw, so that a pair isn't pulled apart. Written,
not played; the crushed shape needs set `mods_b51`.

#### Vehicles

A vehicle is a prop that the code moves; the rider is placed on it every update. HCTP's numbers per update are used as they
are at 60 updates a second. A moving prop's triangles can't follow it, so they are taken out while it moves and a box
(`box=`) pushes men aside instead.

- **Ours, not HCTP's:** while a man rides the bike, his size is set to 1.0 for hands, feet and seat (event key 64 in acts 12940, 12941, 12942 and
  12948), so that tall and small men reach the grips. Written, not seen in a picture yet.
- **Motorbike:** top speed 1.3, gain 0.02, drag 0.01, brake 0.02, turn 4.5 degrees.
- **Throw off the bike:** he leaves with twice the bike's speed, gravity 0.09, and slides on at 0.8 of his speed per update
  once down.

#### COM

2011's COM walks straight at its opponent. `follow.cpp` learns ways from every man who walks, climbs or drops. When the COM is
far off or on another level it steers the COM's virtual stick along those ways (hook on `sub_8221D480`). Near the
opponent the game's own AI is back. A COM never starts a door by itself.

`comchoice.cpp` makes HCTP's choices where they differ from 2011's. Each time the COM is free to act, one number from 0 to 99 is drawn from
the room's shared random numbers, and HCTP's chances decide: fetch, throw or put down a weapon, change opponent, whip into a wall, go for
the helicopter, break up a cover. What the draw leaves over is 2011's AI. The way to whip comes from `whipdir` lines: floor triangles with one of HCTP's directions,
247 to 255. With the normal-moves option on, 2011's AI keeps these choices, except for the cardboard boxes and the helicopter.
Written, not played as a whole.

#### Camera

HCTP keeps one heading, turned at most 9.2 degrees, pitch 11.25 degrees, and fits the distance to the men's spacing. This is
laid over 2011's follow camera. Move, finisher and replay cameras are left alone.

**The farthest distance is always at least 450**, on purpose (`kFarthest` in `camera.cpp`). HCTP has no limit: it backs off
until both men fit. Our indoor rooms ask for 300 or 260 (`dist=100,300`). Those were guesses from the size of the rooms, and
they lost a man from view: one on the forklift, 141 units from the other. So a far limit under 450 does nothing today; a
larger one counts. The near limit works as written.

#### Match rows

A row plays the parking lot's rule: 0x1B + `area` for 1 on 1, 0x70 + `area` for more people. Triple threat, fatal 4-way
and 6-man take the people and teams of 2011's ring rules.

#### Limbs

2011 gives each man a physics doll that bends his limbs away from things. Along thin walls and railings the doll was caught and
dragged the man through the floor. HCTP has no such physics, so it is **off for the whole match** in these rooms (hook on
`sub_8216F378`; the test aid `SVR2011_TEST_HCTP_LIMBS=1` leaves it on). There is no switch for it in `hctp.txt` yet. The new pose is also taken at once instead of blended, where a blend would drag the body
from the old place (`SnapPose`, `SnapRoot`, hook on `sub_82390150`).

#### Traps, with their cause

| what you see | cause |
|---|---|
| a man stands at an old place when an act starts | the motion root wasn't written before the start |
| he is thrown 10-30 units at an act's end | the game re-bases his place onto his body at every act start |
| he walks into the room through a wall | walls hold from their front only. After an act that travels, walk the way back and test it (`CrossBack`) |
| he is pulled through a wall | the triangles are wound the wrong way |
| he hangs in the air | an act left him up there; 2011 only drops walking men |
| a prop shows in the wrong pose for one frame | its rest act wasn't set in the first frame |
| a prop stays solid after it fell | its triangles are part of the stage; list them in `tris=` |
| the camera jumps for one frame | his body place is his feet right after we place him, his hips after the game moves him |
| things stop as the match ends | the match frame counter stands still after a pin. It is not a pause sign |

### 3. What is in the mod

A mod is a folder in `Mods/Backstage/<name>/`:

| file | needed | what |
|---|---|---|
| `manifest.txt` | yes | the row and the match |
| `arena.pac` | yes | the stage |
| `gimmick.pac` | yes | props, climb spots, room bank, effects |
| `hctp.txt` | yes, with `hctp=` | everything below |
| `vs/bstage_BG07.dds` | no | picture before the match, 1024 x 512 DXT5 |
| `sounds/`, `audio/` | no | see `30_audio.md` |

#### `manifest.txt`

One `key=value` per line. Common keys (`type`, `id`, `name`, `author`, `version`) are in `BACKSTAGE_MODS.md`.

| key | type | default | example |
|---|---|---|---|
| `row` | text: the menu row. Without it the mod replaces 2011's backstage | none | `row=HCTP Backstage` |
| `menu` | text, up to 24 letters: the submenu of BACKSTAGE the row is in, 14 rows a page. Not run yet | `HCTP` for `hctp=30`-`39`, `SYM` for `100`-`199`, else `MORE ROOMS` | `menu=MY ROOMS` |
| `world` | the folder beside this one that has the rooms (arena.pac, gimmick.pac, hctp.txt, sounds), a name, not a path (a path or a folder without arena.pac: the row is left out, with a log line): several rows can each start in another room of one world. The row's own folder has its manifest and `vs/`. The row starts in the world's room `hctp=`; `gimmick=` is the world's, the same in each such row; that room's weapons come from `weapons=`, not from its `spawn` lines. Not run yet | the row's own folder | `world=hctpworld` with `hctp=33` |
| `layout` | a whole number, in the mod's own manifest (the one with `rows=`): the way its files lie. This version knows 1; a mod with a higher one is left out whole, with a log line. Lines and files the game doesn't know are ignored and don't raise it. Not run in the game yet | `1` | `layout=1` |
| `area` | 0-6: which of 2011's rooms it stands in for. These mods use 0 | none | `area=0` |
| `hctp` | room number; over 0 turns this whole section on | 0 | `hctp=30` |
| `gimmick` | 4 characters: the package name in `gimmick.pac`. No two mods may share one | none | `gimmick=78WB` |
| `box` | x, z, half x, half z: the fight box | the parking lot's | `box=181.5,-477.3,94.1,67.6` |
| `camera` | largest camera distance | the game's | `camera=300` |
| `camera_height` | lowest camera height | the game's | `camera_height=45` |
| `start` | places `x,z,facing[,y]` split by `;`. With **exactly 15**: 2, then 3, 4 and 6 men | the parking lot's | `start=192,-440,90;168,-440,270` |
| `weapons` | `model,x,y,z,yaw` split by `;`, or `none` | the parking lot's | `weapons=hctp_can,223,0,-453,180` |
| `load_weapons` | models that may appear later in the match | none | `load_weapons=hctp_bat,hctp_pipe` |

At most **8** rows can be installed at once.

#### `hctp.txt`

One line per thing, fields split by spaces. Lines below a `room` line belong to that room. Unknown lines are skipped without
a word, so a typing error shows only as something missing.

| line | fields | default | example |
|---|---|---|---|
| `room` | number, first and last stage model, first and last object id, first object act, floor x0 x1 z0 z1, first and last triangle, first and last climb spot | one room, no line | `room 31 46 80 1040 1080 13000 90 280 -540 -380 700 1400 40 60` |
| `prop` | see below | - | |
| `weapon` | object id, model or weapon mod, x y z, yaw: the weapon that object leaves | yaw 0 | `weapon 209 hctp_pipe 158 -30 -544 0` |
| `spawn` | model or weapon mod, x y z, yaw: lies there at the first visit | yaw 0 | `spawn hctp_can 150 0 -430 90` |
| `steam` | jet id, valve id, x y z, direction x z, length, half width, half height | - | `steam 32 210 119.8 -45 -538.4 0.7 0.7 16.6 7 5` |
| `pole` | id, x y z of its foot | - | `pole 512 200 -30 -460` |
| `heli` | one line per point of its flight: frame, x y z, turn in radians | - | `heli 0 24.5 -60 -391 3.1416` |
| `key` | act, length in data frames (30 a second) | taken as 300 | `key 12634 151` |
| `climbattr` | 1: climb from the walls' attribute bytes; 0: from climb spots | 0 | `climbattr 1` |
| `comrides` | 0: COMs never take the forklift or motorbike | 1 | `comrides 0` |
| `cam` | room, then `yaw= pitch= dist=min,max k= pad= solo= ease=` | 9.2, 11.25, 100-450, 2.5, 12, 20, 0.12. A `max` under 450 has no effect (part 2, Camera) | `cam 30 dist=100,300 k=2.5` |
| `stagefade` | stage model, x0 x1 z0 z1, opacity while a man is in there | - | `stagefade 12 150 190 -520 -470 0.22` |
| `light` | room, ambient r g b, then three times direction x y z and r g b | 2011's light | see `10_rooms.md` |
| `door`, `doorcam` | - | - | see `40_doors_worlds.md` |
| `fx` | - | - | see `20_effects.md` |
| `sound`, `music`, `amb`, `actse`, `se`, `doorse=` | - | - | see `30_audio.md` |

#### The `prop` line

    prop <name> <object id> <kind> <attribute> <x> <y> <z> <turn in radians> [options]
    prop 425_6 425 treadmill 166 131.78 0 -368.58 -3.14 recs=164 tris= p=1287,0,6,5,7,11,75,76,77 m=1287 still=164

| option | what |
|---|---|
| `recs=` | its records in the gimmick package, one per model |
| `m=` | its models, in the same order |
| `tris=` | its triangles in the stage collision (taken out when it falls or moves) |
| `box=` | x0, x1, y0, y1, z0, z1: its solid box |
| `h<id>=` | the same six numbers for a trigger shape |
| `zone=` | the same for the place where a man must stand to use it |
| `p=` | numbers for its kind, below. The first is number 0 |
| `still=` | records drawn without a motion |
| `mry=1` or `-1` | how its turn is written for the renderer |
| `off=1` | out of the collision until the code puts it in |

#### The kinds

"act n" is an object act: it is added to the room's first object act (12700 when there is no `room` line). "act 120xx" is HCTP's number for a wrestler
act, found at 12600 + xx. Every number here is written by the converter, from the disc.

| kind | behaviour | numbers read from `p=` |
|---|---|---|
| `stack`, `throw`, `drums` | falls when struck or run into, fades, may leave a weapon | 3 act; 4 fade starts, 5 fade lasts |
| `wall` | cage panel: grab with Y, mash to tear down (11 presses) | none |
| `roof` | shakes on the first knock-down, breaks on the second | none |
| `switch`, `shutter`, `cart` | the switch opens the shutter and sends the cart | none |
| `valve`, `puff` | a valve and the steam puffs it shows | none |
| `crate` | takes a man in and shuts | none |
| `car` | door and bonnet break; crushed by a fall onto it | 7 roof shape; 8 door shape; 9 bonnet shape; 10-13 acts |
| `repeat` | jolts at every hit | 3 act; 13 updates until it can again (60) |
| `power` | electrocutes, dims the lights | 1 shape; 2 act 120xx; 13 updates until it can again (300) |
| `hammer` | trailer side: stick, then the pair act | 7 act 120xx |
| `movecar`, `path` | background car and its path points | 3-5 path object ids; 6 longest wait |
| `forklift` | drive, lift, tip | 4 box act on the forks; 5 box act as it drops |
| `boxsupply` | gives the forklift a new box | 1 shape |
| `bike` | drive, drag, throw | 0 top speed; 1 gain; 2 drag; 3 brake; 4 turn in degrees |
| `pushcart` | push, shove, send off | none |
| `locker` | takes a man in, lets him out | 2 act 120xx in; 3, 4 door acts; 6 shape; 7 act 120xx out; 8, 9 door acts |
| `toilet` | the same | 1 shape; 5 act 120xx in; 7 act 120xx out |
| `shower` | the same | 1 act 120xx; 4 shape; 7 door act |
| `rack` | shelf shakes | 1 act; 3 shape |
| `rackweapon`, `fade` | the thing on the shelf falls; leaves a weapon, or fades | 3 act; 5 wait before the fade |
| `tv` | falls, sparks | 2, 3 acts |
| `brokenwall` | cracks, then breaks | 2 shape; 6 act |
| `sandbag` | swings, knocks men over | 3 push of a strike; 5 push of a whipped man |
| `treadmill` | run on it, three speeds | 2 radius; 6-8 acts |
| `window` | breaks | 5 shape |
| `traffic`, `anchor` | a taxi and the end of its lane | 1 anchor id; 2, 3 first and last taxi kind (540-543); 4 longest wait |
| `heli` | hang on its ladder | none |
| `lion` | climb a statue, dive off | 2, 4, 6 shapes; 3, 5, 7 acts 120xx |
| `fountainthrow` | stick, then the pair act; needs `zone=` (its middle is the fountain) | none |
| `svrcar`, `svrobj`, `svrpart`, `svrzone` | the first SmackDown vs. Raw's rooms 25 and 26 | see `room_svr.cpp` |

`neon`, `collision` and `weaponhit` are written by the converter; no behaviour is tied to those words alone.

#### Settings of the game that matter

`BACKSTAGE MATCHES` (`backstage_normal`), in these rooms: every man grapples with his own moves and a pin anywhere wins, no K.O., with the
option off or on and online too (HCTP's rule, `re_play_rules.md` 17.25; in the source since 25 Dec, not played yet). The option picks the
covers only: off, HCTP's (a cover is won or lost by the worn body and the last move, no meter); on, 2011's with their kick-out meter,
offline only, one on one and two on two. In 2011's own backstage rooms the option is what brings own moves and pins: off, one fixed throw and
a K.O. win.

### 4. What is data and what is still hard-coded

**Already data:** where props stand and their models, solid boxes, trigger shapes, many act numbers, weapons they leave, start places,
floor limits, steam jets, poles, the flight path, camera numbers, light, effects, sounds, doors, lengths of acts,
the bike's speeds.

**Still in the code.** This is the work to do before a modder can build their own room. The "should become" column is a proposal.

| what | where | should become |
|---|---|---|
| **One behaviour per kind, written by hand** (41 kinds) | all room files | a small set of general behaviours with steps in data: "falls", "takes a man in", "pair act", "breaks in n steps", "vehicle", "switch starts these" |
| Limb physics off for every room | `fighter.cpp` (`sub_8216F378`) | `limbs 0` or `1` in `hctp.txt` |
| Rooms picked by number (30-36, 25, 26) | about 29 tests in `fall`, `follow`, `interact`, `room30`, `room_svr`, `wallclimb`, `hctp_room` | a switch per feature in `hctp.txt` |
| Objects picked by HCTP id (202, 206, 209, 210, 218, 340, 540, 550, 604, 622) | `room30.cpp`, `objects.cpp`, `room33.cpp`, `room_data.cpp`, `hctp_room.cpp` | options on the prop line: fall act, fade times, mask, what it sets off, what it leaves |
| Acts named in code: grab, tear, switch, valve, burn, crate, shutter, hit reactions | `hctp.h` (12505-12559) | act names in data, e.g. `act grab_wall 12507` |
| Which act number belongs to whom (12500 room 30, 12600 wrestler acts, 12700 or 13000+ object acts, 12800 heights, 12900 door exits and vehicles) | `hctp.h`, `state.cpp`, `RoomKey`, `HighKey` | one free range per mod, given out by the tool |
| The climb table: byte to act | `wallclimb.cpp` `kRules` | `climb <byte> <act> <whipped act> <walk 0/1>` lines |
| Farthest camera distance, at least 450 | `camera.cpp` `kFarthest` | the `cam` line alone, with a warning in the tool when two men no longer fit |
| Fall numbers, landing acts and damage | `fall.cpp` | defaults with an override line |
| Drop zones of rooms 30 and 33 with fixed coordinates | `fall.cpp` `OverDrop30`, `OverDrop33` | `dropzone` boxes with a push |
| Ladder tops of room 33 | `interact.cpp` `kLadderTops` | `laddertop x y z` lines |
| Where objects fade while a man is behind | `objects.cpp` `UpdateSeeThrough` | a `see=` box on the prop |
| Damage per act | `act.cpp` `kSelfDamage`, `rides.cpp` | `damage <act> <head> <body> <arms> <legs>` |
| Which acts leave a man lying | `act.cpp` `DefaultEnd` | `end <act> feet/up/down` |
| The four taxi kinds: size, speeds, waits, bumper | `room33.cpp` `kTaxis` | `vehicle` lines |
| Pole and leap distances | `room33.cpp` `kLeap`, `kDownFrom` | read from the motion, or on the `pole` line |
| Forklift: part model ids (1319, 91317), lift height 18, box place | `room31.cpp` | named parts on the prop |
| Bike and cart: all acts (12940-12971, 12687-12690), seat, hand, wheel size | `rides.cpp` | a rider set: get on, sit, turn, grab, throw, get off |
| Locker rule: trigger 15 in front | `room32.cpp` | part of the shape |
| Prompt words (FORKLIFT, TREADMILL ...) and room names at doors | `interact.cpp`, `world.cpp` | `label=` on the prop, a name on the `room` line |
| Cage: four walls, inside and outside, the hole's middle | `room30.cpp` | a "cage" group with its box |
| Effect rows named by HCTP's row number | `fx.cpp` callers | `onfall= onhit=` effect names on the prop |
| At most 8 men per table, 8 backstage rows | many places | fine for now; say so in the tool |
| Every row plays the parking lot (`arena 78`, area 0) | `match_types.cpp`, `HctpArenaLive` | keep: it is how the game picks the rules |
| The names `hctp=` and `hctp.txt` | `arena_mods.cpp`, `room_data.cpp` | a neutral name, the old one still read |

**Suggested order for the tools:** (1) climb table, damage, act ends, labels and see-through boxes: small tables, easy to move. (2)
"Falls" and "takes a man in", which cover most props. (3) Named acts and act ranges. (4) Vehicles. (5) Cage, helicopter and traffic last; they
are special cases.

### 5. How it fits a `.svrmod`

A `.svrmod` is a zip of the mod folder, as for other backstage mods.

**Not ready to ship:** backstage mods are switched off for players in released versions (`BackstageModsOff()` in
`src/no_mods.h`; see `BACKSTAGE_MODS.md`). That has to change first.

**What the Mod Maker would ask for**

- the row's name, the number of people, and start places set in a top view;
- each prop: model, place, and a behaviour picked from a list;
- per behaviour: its shapes as boxes drawn in the view, its acts from a picker with preview, sound, effect, weapon left behind, damage;
- climbable walls: paint faces, pick a climb;
- the camera's nearest and farthest distance, with a preview at both.

**What it can check before packing**

- every act used is in the room bank, with both tracks if it is a pair (`bank_check.py` does this for HCTP's rooms);
- every `recs=`, `tris=` and `h<id>=` exists; every line has the right number of fields;
- every `door` leads to a door id that exists. The game doesn't check this yet: such a door would leave the screen black [read in
  the code, never run];
- each start place is clear of walls and has a floor;
- walls face into the room;
- a climb ends on a floor;
- `start=` has 2 places, or exactly 15;
- the `gimmick=` name isn't used by another mod.

**Limits**

| what | limit |
|---|---|
| backstage rows installed | 48; each one left out gets a warning in the log |
| men in our tables | 8 (a match has at most 6) |
| weapons in a match | 72 table places, shared with everything else |
| object ids in a world | 1000-1159 (160) |
| stage, props' package and their buffers | share a window of about 17 MB [likely] |
| damage per body part and hit | 31 |
| events in one motion frame | 127 bytes |

**With other mods.** The rows stand side by side; a row's code is off in every other match. Weapon mods used by a row must be
installed too. Custom superstars, arenas and move-sets are not touched. The room acts use numbers 12500-13899, so a mod that puts
its own motions there will clash [guess: only if they share a bank].

**Online.** The rows are not offered online. The rules were written so that both machines would stay alike (one shared random
number, `RoomRand`; sounds and effects local), but the COM's following is off there and no online match was tested.

### 6. State

As of build 41, 23 December 2026. "Played" = a normal match from the menu. "Aid" = seen only with a test aid. "Written" = never run.

| what | state |
|---|---|
| Rooms load, doors, several rooms as one stage | played by the user |
| Motorbike and forklift: ride, lift, tip the box | played (builds 32-34) |
| Lockers, toilet | played once each in tests (builds 36, 37) |
| Falls and their damage | aid, 6 of 6 on build 41 |
| Truck roof climb | aid; missed in the first played tests, changed since |
| Pole: up, down, jump, idle jump | aid. The foot of the pole was wrong on 41; the change for it is written |
| Man thrown off the bike | too short on 41 (0.37 speed lost before the release); the change is written |
| Camera on foot | the same as build 37 in an aid run; no-aid run not judged yet |
| Camera getting off a ride | a step on 41; the change is written |
| Taxi kinds and explosion | written |
| Triple threat, fatal 4-way, 6-man rows | written |
| Carried weapon hidden during a door act | written |
| Extinguisher: spray, reactions, running empty | written 25 Dec. |
| Throwing, catching, damage by weapon, special meter | written 25 Dec |
| Hit from the side by a thrown weapon, hammer through a door, blows with the disc's amounts, door scene with two men | seen right in tests on build m6 (25 Dec) |
| Door scene with three men | aid, build m6 |
| HCTP's own hit reactions, weapons resting by their own balls, crushed car, sandbag and toilet door as solid things | written, not played |
| Own moves in these rooms, option off or on | written, in main (25 Dec); not played yet |
| Falling speed | ours 0.08 per update, HCTP's 0.09 for every man (read in its code). Still to be changed |
| Electric box | differs from HCTP: it shocks only a whipped man. HCTP's also answers strikes, and only when his back is to it |
| Slobber Knocker fall damage, victory scene after the match, vehicles through doors | missing |
| Acts and vehicles going on after the pin | missing: they stand still under the result (read in the code, not seen) |

The full test record is in `port/tools/hctp/re/status.md`.

---

# 6. Weapons with their own animations

State on 23 Dec 2026: the data side is built and checked offline. **Nothing in this section has been seen in a played
match.** The game-side search rule and the `damage=` key are written as a patch and are not yet in a build. Every
"plays" below means "is meant to play" until section 6 says otherwise.

Terms used here:

- **Weapon**: an object a wrestler can pick up, carry, swing and throw.
- **Weapon mod**: a folder with `weapon.pac` and `manifest.txt` (`src/weapon_mods.h`). It gives the game one new weapon.
- **Type** (2011) or **class** (HCTP): a small number in a weapon's settings that says which family of motions it uses.
  A steel chair is type 3, the steel steps' top is type 15. Many weapons share one type.
- **Act**: a numbered motion. Weapon acts are 15000-15999 in both games (15020 hold, 15080 pick up, 15120 strike ...).
- **Track**: one performer's part of an act. Track 0 is the man. See `71_weapon_tracks.md`.
- **Motion key**: `act << 16 | type << 8 | track`. The game finds a motion by this number.
- **Bank**: a file of motions with a directory of keys.
- **Room bank**: the motion bank a room mod brings in its own `gimmick.pac` (see `70_animations.md`).
- **Set**: every motion of one type, stored in the room bank under a private type number.
- **like=**: the stock 2011 weapon a weapon mod copies its settings from.

### 1. What it adds

SvR 2011 lets a weapon mod bring a new model, but the weapon always moves like a stock weapon: the mod names a stock
weapon with `like=` and gets that weapon's grip, swings and damage. A television carried like a trash can is the
result (the user's report on build 40).

The HCTP work adds four things:

1. **A weapon can have its own animations.** A room mod carries a set of weapon motions. In that room, weapons of the
   set's type play the set's motions instead of the game's: hold, pick-up, strikes, the man's part, the victim's part
   and the weapon's own part.
2. **A weapon type that a backstage match does not load can be used there.** 2011 loads only some types' motions in a
   backstage match (2 3 4 5 14 30 33 37 44 45 46 61 62 63). The set brings a complete copy for its type, so type 15
   (steps top, the shape HCTP's TV and box use) works backstage.
3. **`damage=` in a weapon mod's manifest.** The damage of one hit, set per weapon instead of copied from `like=`.
4. **Weapons that appear from the room.** A room object can turn into a weapon (a TV stand hit hard enough leaves a
   TV), and a room in a joined world can put weapons down on the first visit. These are `weapon` and `spawn` lines in
   the room's `hctp.txt`.

Already in the game before this work and used here: weapon mods themselves, `break_hits=`, `sounds=`, `pool=`, and a
backstage row's `weapons=` and `load_weapons=`.

### 2. How it was done

#### 2.1 Both games keep weapons the same way

HCTP (PS2, 2003) and SvR 2011 are one engine line. This is why the port is a data job and not a new system.

| | HCTP | SvR 2011 |
|---|---|---|
| settings | `M.PAC`, group WPON, entry PROP: a text table, one row per model: model, class, two sound numbers, up to five hit spheres (x, y, z, radius) | `bgEtc.pac`, STG/WPON, table 0x9C41: 0x68-byte records: u16 model, u16 type, u16 hits to break (+4), u16 weight, f32 damage (+8), five spheres, sounds (+0x5C) |
| model number | weapon number x 10 + variant | pack number x 10 + variant |
| motions | `M.PAC`, MOT/GAME, bank 4 | `m.pac`, MOT/WEAP, WEAT, WEPB, WE00: one bank per type |
| motion key | act, class, track | act, type, track |

2011's table descends from HCTP's: the steps-top row has the same spheres in both. So class 15 in HCTP and type 15 in
2011 are the same family. What changed is which numbers exist and which a match loads:

| 2011 bank | loaded in | types with motions |
|---|---|---|
| WEAT | a plain match | 2 3 4 12 15 57 |
| WEAP | Extreme Rules | 2 3 4 12 14 15 30 33 35 42 43 44 45 46 57 63 |
| WEPB | a backstage match | 2 3 4 5 14 30 33 37 44 45 46 61 62 63 |
| WE00 | never by a match | every type |

A weapon whose type has no motions in the match freezes the man at the pick-up. Since the grip fallback
(`superstar_mods.cpp`, the hook of `sub_823941F8`) it plays the steel chair's motions instead.

#### 2.2 HCTP class to 2011 type

| HCTP class | HCTP weapons | 2011 type | `like=` (stock weapon with that type) | set's private number |
|---|---|---|---|---|
| 15 | TV, cardboard box | 15 | 33 (steel steps top) | 207 |
| 3 | folding chair, trash can lid | 3 | 4 (steel chair) | 195 |
| 0 | trash cans, drum | 33 | 63 (trash can) | 225 |
| 2 | bat, hammer, iron pipe, display dummy | 2 | 102 (sledgehammer) | 194 |
| 11 | locker door (HCTP's table class) | 5 | not settled | 197 |
| 13 | fire extinguisher | 37 | 65 (fire extinguisher) | 229 |
| 16 | tire wheel | 3 (guess: class 16 is class 3 without the chair's specials) | 4 | 195 |
| 4, 9 | shopping cart, motorbike | none: they are driven props, see `50_play_code.md` | | |

Only the first row (TV and box) is built into the mod sets today.

#### 2.3 The set

A set is every motion of one 2011 type T, stored in the room bank under the **private type number `0xC0 | T`**
(207 for type 15). It has two layers:

- **Base**: 2011's own keys of type T, copied from WE00 in the **player's own game** when the room is built. Game data
  is never in the repository or in a shared file.
- **Own**: the source game's keys for the matching class, converted. Each replaces the base key of the same act and
  track. Acts 2011 does not have are added beside them.

The base is needed because 2011's code decides which act a button starts. If it asks for an act the source game does
not have, the base answers with 2011's own motion of that type.

Private numbers are split by agreement: **128-191 belong to the WWE 2K24 weapon work, 192-255 to sets of this kind.**
A type is 2-63, so `0xC0 | T` is 194-255.

The first set (type 15) has 144 keys: 56 converted, 88 base. It adds 329 KB to a room bank.

#### 2.4 The tools

All are in `port/tools/hctp/`. They read the player's HCTP disc image and 2011 game folder and write only into mod
folders.

| tool | what it does |
|---|---|
| `hctp_weapon_acts.py <disc> [--pac11 <game>] [--class n,..] [--events]` | lists HCTP's weapon table and the acts of each class beside 2011's of the matching type |
| `hctp_weapon_motions.py list <disc> <game> [type ...]` | what each set comes to: per act and track, base or own, frames; acts whose tracks come from both games |
| `hctp_weapon_motions.py check <disc> <game> <bank in> <bank out> [type ...]` | builds the sets into a bank file and reads every converted key back with 2011's reader |
| `hctp_weapon_motions.py patch <disc> <game> <mod folder> ...` | adds the built sets to an existing room mod's `gimmick.pac` in place |
| `hctp_weapons.py` (called by the room build) | makes each weapon mod: model, textures, manifest |
| `build_room.weapon_keys(bank, unpacked, pac11)` | the same sets, added during a normal room or world build (`build_props.py`, `build_world.py`) |

`hctp_weapon_motions.BUILT` lists the types a build adds (now all seven: 15, 3, 33, 2, 5, 37, 16; `HCTP_WEAPON_SETS` picks fewer for one build). `SETS` maps type to class.

#### 2.5 The weapon mod itself

`hctp_weapons.py` makes one weapon mod per HCTP weapon:

1. Read the weapon's model from the room on the disc (model 1000 + 10 x weapon number).
2. Bake the room's light into the vertex colours (2011 draws weapons unlit in these rooms).
3. Convert it to 2011's model format with the `like=` weapon's node list, so the game finds its marks.
4. Textures become DXT5 with the shine in alpha, or with holes kept for cut-outs. Each gets a name no other weapon
   has (`w<number>_<name>`), because the game finds weapon textures by name.
5. Write `weapon.pac` (entries 0 model, 10 textures, 200 copied from `like=`) and `manifest.txt`.

**The bending part (lid, pipe, can).** HCTP bends these three as they hit: the part on the model's `bone01` turns or
shifts (`re_play_rules.md` 13.7). From 29 Dec the converter keeps that part on a node of its own, `bone04`, added
behind the `like=` weapon's nodes (`hctp_weapons.BEND`): node 4 in the lid and the can, node 2 in the pipe, a child
of the root at HCTP's place (lid 0, -0.6, 0; pipe -4.18, 0, 0; can 0.98, -2.73, 0). Vertices and look at rest are
the same as before. The manifest says how it bends (`bend=`, `hctp_weapons.BEND_BY`): lid `turn z 5`, pipe `turn y 5`, can
`move y 0.1`, HCTP's own numbers; the game moves the model's last node, which `bone04` is. Potential: the game's side
(written for build m34) is not built or played; older builds leave the line unread.

**The model's place.** A weapon's place in the hand comes only from the weapon track of each motion. So:

- A weapon that plays its `like=` weapon's motions must be moved into that weapon's frame (`_fit`).
- A weapon that plays its own set must **keep the source game's frame** (`OWN_MOTIONS`, no move). Moving it would put
  it in the wrong place in every converted motion.

#### 2.6 Game side

| what | where | state |
|---|---|---|
| weapon mods, ids, the settings record | `src/weapon_mods.cpp`, `weapon_mods.h` | in the game |
| HCTP's weapons read from `Mods/Backstage/_hctp_weapons/` | `weapon_mods.cpp` (folder scan) | in the branch |
| a backstage mod's own weapons read from `weapons/<folder>/` at its root (one row or `rows=`) | `weapon_mods.cpp` (00746b4a) | in build 45; stand-alone test only, not run in the game |
| a row's `weapons=` (placed at the bell) | `match_types.cpp` `ApplyRowWeapons` | in the game |
| a row's `load_weapons=` (models loaded for later) | `match_types.cpp`, hook of `sub_82301148`, appends with `sub_823010F0` | in the game |
| `weapon` and `spawn` lines | `src/hctp/room_data.cpp`; made by `SpawnWeapon` / `DropWeapon` in `src/hctp/objects.cpp`, which call the game's weapon maker `sub_821D2070` | in the branch, played |
| weapons stay in their room in a world | `src/hctp/world.cpp` `ParkWeapons` / `UnparkWeapons` | in the branch, played |
| a carried weapon is hidden during a door scene | `src/hctp/doorscene.cpp` | written, not run |
| 2011's table (weapon 5) in a room mod's row: its motions load too | `src/sym/sym_weapons.cpp`, hook of `sub_821855B0` | written, in local main; not seen in a match by its writer (see 3.2) |
| **the search rule** | `superstar_mods.cpp`: helper `HctpWeaponX`, used by the hooks of `sub_823941F8` and `sub_82394740` | patch, not built |
| **`damage=`** | `weapon_mods.cpp`: f32 at record +8 | patch, not built |

**The search rule.** While the match is in an HCTP room, a motion search for an act 14000-15999 with a type 2-63 first
looks for the same act under `0xC0 | type` in the bank list the caller passed. If any of tracks 0-2 is there, the
whole act is answered from the private number, for every track. If not, the search goes on as before. Points that
matter:

- It is decided per act and type, never per track. Man, victim and weapon always play the same set.
- It only changes the lookup. The weapon object's own type field (+216) keeps the stock type, so the roughly 170
  places in the game that compare it see nothing new.
- The game's "is there such a motion" and "how long is it" probes (`sub_82394308`, `82394440`, `823944B0`, `82394520`,
  `82394550`, `82394608`, `82394818`) all go through `sub_823941F8`, so they see what will play. Read in the
  recompiled code, not run.
- It writes nothing. Outside an HCTP room, or with no set in the bank, the game is unchanged.
- Once per type it logs when a room has no set for a weapon motion asked for:
  `weapons: HCTP room - list ... has no motion ... under x ... (type ...): the game's own`.

**Limit of the rule:** 2011's code still chooses the act for each button. The set can change what an act looks like
and how long it is, and add acts, but an added act plays only if something starts it. Cases where HCTP starts a
different act than 2011 (see 4) need code.

#### 2.7 Traps met

| trap | cause |
|---|---|
| The TV was carried as a trash can | type 15 has no motions in a backstage match, so the converter had used `like=63` |
| A weapon floats away from the hand | it plays another type's motions (the chair's, by the grip fallback) with its own model frame |
| A wrong private-number range | `0xC0 | type` gives 194, 195, 197, which another design had planned to use. Ranges are now split (2.3) |
| "Event bytes past the size table" in conversion | the jump event (op 51) is five bytes in weapon acts of both games, though both size tables say four |
| A read-back fault in a stock key | one stock 2011 key is itself cut short. The check now reads back only converted keys |
| Room bank size | every set makes the bank bigger; a match copies its motion banks into one 36 MB buffer, and overrunning it corrupts other data. Whether the room bank goes through that copy is not known. One set is built until it is measured |
| An HCTP weapon missing at start | weapon mods and HCTP's weapons share one id range (see 5.4) |
| A weapon mod may be silent when it hits or lands | read in code, not confirmed by a log: 2011 names weapon sounds from a fixed list of weapon ids, and mod ids (160 up) are not in it, so `sounds=` cannot bring strike and landing sounds. In HCTP rooms `src/hctp/audio.cpp` (hook of `sub_825E69C0`) plays HCTP's hit sound on a strike and its drop sound on the first landing, matched by the weapon's folder name (`WEAPON_SE` in `hctp_se.py`). See `30_audio.md`. Written, not built or heard |
| `damage=` ignored | a build without the key reads the manifest and skips the line silently; the weapon then has `like=`'s damage |

### 3. What is in the mod

#### 3.1 A weapon mod

`Mods/Weapons/<folder>/` for a player's weapon mod. HCTP's own are in `Mods/Backstage/_hctp_weapons/<folder>/` and are
offered only in HCTP rooms. From build 45 a backstage mod can also carry its own weapons in `weapons/<folder>/` at the
mod's root, which is what a packed room mod needs. The same folder name in two places is one weapon; the log says
`weapon mods: X is there twice - the one in ... is not used`.

| file | |
|---|---|
| `weapon.pac` | the weapon: model (entry 0), texture set (10; 40 and 41 for other looks), 200 |
| `manifest.txt` | keys below |
| `disabled` | optional: the mod is off |

| key | type | range | default | example |
|---|---|---|---|---|
| `type` | word | `weapon` | needed | `type=weapon` |
| `name` | text | shown name | needed | `name=TELEVISION` |
| `like` | number | a stock weapon's id | needed | `like=33` |
| `pool` | word | `extreme`, `backstage` | both | `pool=backstage` |
| `break_hits` | whole number | 0-99; 0 = never breaks | `like=`'s | `break_hits=0` |
| `damage` | number | 0-10, must be finite; outside: clamped with a warning; not a number: warning, `like=`'s | `like=`'s | `damage=2.0` |
| `sounds` | number | a stock weapon's id whose hit and break sounds are used | `like=`'s | `sounds=91` |
| `bend` | `turn <x\|y\|z> <degrees>` or `move <x\|y\|z> <distance>` | a hit's bend of the model's last node; at most 20 degrees or 1.0 a hit (the game's limits) | nothing bends | `bend=turn z 5` |
| `light` | word | `code`: the model has no light of its own; the game gives it the men's light of the room. Only for a room's own weapon. Written by the converter for every weapon but the TV, the locker door and the motorbike (`LIT_BY_CODE`, on since 26 Dec). Read from build `m5` on (seen in `m8`, rooms 30 and 34); an older build ignores the line and shows such a model too white. | no line: the model's painted light | `light=code` |

**`damage` changes nothing in play yet (measured 25 Dec).** The key is read and the number is written into the weapon's
record (f32 at +8). But in two played runs a hit of the same act took 9 from a body part with the TV (`damage=2.0`) and
9 with the box (`damage=1.0`). No code was found that reads that number of the record (a text search of the recompiled
game by the Shut Your Mouth weapons work, not a proof). So a weapon's strength has to be set in code, on the blow, as
the act starts. That step is not written. The key stays in the manifests as the number that step will read: the TV's
2.0, the box's 1.0 and the hammer's 4.0 stand for HCTP's 12, 6 and 24 a body part.

#### 3.2 In the room mod

| where | key or line | meaning | example |
|---|---|---|---|
| `manifest.txt` | `weapons=<weapon>,<x>,<y>,<z>,<yaw degrees>;...` | weapons lying in the room at the bell. `<weapon>` is a stock model number or a weapon mod's folder name. At most 32 are placed. | `weapons=hctp_lid,258.0,-30.3,-525.0,180;hctp_can,223.0,0.0,-453.0,180` |
| `manifest.txt` | `weapons=none` | no weapons at the bell (without it the game's own room weapons appear) | `weapons=none` |
| `manifest.txt` | `load_weapons=<weapon>,...` | models to load for weapons made later in the match. A weapon not listed here cannot be made. | `load_weapons=hctp_bat,hctp_chair,hctp_tv` |
| `hctp.txt` | `weapon <object id> <weapon> <x> <y> <z> [yaw radians]` | where the weapon appears that room object `<object id>` turns into. Several lines for one object: the nearest to the object is used; equal ones are picked at random. A folder name marks the weapon as the room's own. A stock number is a stand-in and is never made from a hit on an object. | `weapon 435 hctp_tv 88.43 0.00 -403.50 -1.5708` |
| `hctp.txt` | `spawn <weapon> <x> <y> <z> [yaw radians]` | in a joined world: a weapon put down on the first visit to this room (the first room's come from `weapons=`) | `spawn hctp_hammer 150.0 0.0 -422.7 3.1416` |
| `hctp.txt` | `weapon_slots <w, p or -> ...` | the source game's slot numbers of the room's start weapons, one word a slot from slot 0: `w` = the next weapon of the start list, `p` = taken for good by something that is no weapon here (a door or fixed thing of the source game's start list, the cart, the motorbike, a weapon left out), `-` = free. Written only where the slots are not simply 0, 1, 2 in list order. A weapon made later takes the first free slot. A thrown weapon hurts the body part its slot picks. | `weapon_slots w w p w w w w p p` |
| `hctp.txt` | `weapon_spheres <weapon> x y z r [x y z r ...]` | the source game's hit spheres of a weapon mod, in the space of the model as built (y down), for a thrown weapon's hit on a man, and for where a loose weapon meets the floor and the walls: it rests on them, as in the source game. The source game turns them with the weapon. Without the line a weapon keeps the balls of its `like=` weapon and may hang in the air or sink into the floor (potential: the game code for the resting part is written, not yet built or played). A chair set up or a locker door standing (act 15010) rests the same way when the room's set has the source game's 15010 for that type; the set-up chair uses the source game's own point (x -1.5, y +1.5) (not played). The game keeps the lines by room: a line counts for the room whose part of the file it stands in. So the converter writes one line a weapon right behind every `room` line of a world (a weapon can be carried through a door), and at the end of the file for a lone room. | `weapon_spheres hctp_tv 0.00 -3.00 0.00 3.00` |
| `hctp.txt` | `weapon_rest <weapon> y` | a change of ours, against the source game: the underside of the weapon's model in its own space as built (y down). A weapon with this line lies at rest (act 15000) with that height on the floor; its balls are not asked against the floor then. Written for the locker door alone (`hctp_weapons.REST = (55,)`): in the source game it has the folding table's balls and lies about 1.8 (18 cm) over the floor, and the user wanted it flat on the floor. Every other weapon keeps the source game's height. The converter measures the number on the model. The line counts in the online value. Without the line a weapon rests by its balls. Potential: the game's reading side is written but not built or played; builds up to m11 ignore the line. Placed like `weapon_spheres`. | `weapon_rest hctp_lockerdoor -0.32` |
| `gimmick.pac` | keys with type byte 192-255 in the room bank | the sets (2.3). No text key: the bank's directory is the list. | |

Coordinates are 2011 world units, y down. The build writes `weapons=`, `load_weapons=` and the lines; `weapons.txt`
in the build folder is only the build's input for `weapons=`.

**2011's own table.** A room may use 2011's table: weapon 5 in `weapons=` or `load_weapons=`. The table needs more
than its model:

- 2011 keeps the table's motions (type 11: carry, set up, lean, put a man through it) apart from the other weapons'
  motions (`MOT/WEPB`). They are in the rule's group, `MOT/RUBS` child 7.
- The game loads that child only in two of its own backstage areas (`sub_821855B0`: rules 0x20, 0x6E, 0x75; asked for
  by `sub_82325E78`). A room mod plays as area 0, so without help a man holding the table there has no motions for it.
- With weapon 5 in a room mod's row the port loads the child there too (`src/sym/sym_weapons.cpp`, hook of
  `sub_821855B0`). It costs about 3 MB of motions for the match, the same as in those two areas. A row without
  weapon 5 is unchanged.
- The log line is `sym: '<row>' has a table - the game's table motions load too (MOT/RUBS child 7)`.
- It came in with the Shut Your Mouth rooms, but holds for any backstage room mod. No HCTP room uses it.
- State: written and in local main. Its writer has not seen it in a match, so this guide does not say it works.

A weapon made by the room logs `hctp: weapon <id> at (x y z): made` or `not made (no free slot, or the model isn't
loaded)`. A weapon that appears in a match without this line was made by 2011's own code.

### 4. Data and hard-coded

**Data today:** the weapon's model, textures, name, `like=`, pool, hits to break, sounds, damage (patch); where weapons
lie and appear; which models load; every motion of a set, with its length, hold place, hit window and sounds.

**Still hard-coded, and what a modder would need instead:**

| hard-coded | where | would have to become |
|---|---|---|
| The rule is on only in an HCTP room (`HctpInRoom()`) | `superstar_mods.cpp` `HctpWeaponX` | on for any room or arena whose bank has keys with a private type number |
| A set belongs to a **type**, not a weapon. Every weapon of that type in the room plays it, a stock one too. Two different animation sets cannot share one type in one room. | the rule's key `0xC0 | type` | a private number per weapon (the 2K24 design: the weapon's object carries it), or a manifest key naming the set |
| The private number is `0xC0 | type` | converter `PRIVATE`, the rule | a number given at install, so two mods cannot collide |
| The class to type table (2.2) and which sets are built | `hctp_weapon_motions.SETS`, `BUILT` | a mod file, for example `motions.txt`: base type and one line per act and track |
| The weapon list: folder, name, `like=`, source room | `hctp_weapons.WEAPONS`, `MANIFEST`, `ROOM_LIT`, `OWN_MOTIONS` | manifest fields |
| Which act a button starts is 2011's. HCTP differs: a TV strike is never a pair act; stick up or down with the strike button starts 15250 and, on a hit, 15251 or 15252; the chair's strikes 15120 / 15110 / 15140 become 15121 / 15111 / 15141 when the victim faces the man. | 2011's own code; changes would go into `src/hctp/` | a per-set table "when 2011 asks for act A in state S, start act B" |
| Which room object turns into which weapon | `src/hctp/room30.cpp`, `room32.cpp`, `room33.cpp` call `DropWeapon` with fixed object ids (400 locker, 435 TV stand, 550 shop window) and object kinds (`rackweapon`, `stack`) | a field on the `prop` line: weapon and trigger |
| Weapons from a room are made with act 15000 (lying flat) | `SpawnWeapon`, `ApplyRowWeapons` for `hctp=` rows | a field per place (15010 stands a chair up) |
| The base comes from the player's WE00 at build time | the converter | the same step at install, if sets are shared as mods (2011's data may not be in a shared file) |
| Damage of a thrown weapon | 2011's own today. Planned: an exact copy of HCTP's rule (below), in `src/hctp/` | a per-room or per-weapon switch between 2011's throw damage and a source game's rule |

**HCTP's thrown-weapon damage is a quirk of that game, copied on purpose.** In HCTP a weapon flying loose has no
attacker, and the code makes the man it hits his own attacker. So he loses points by **his own last attack**: nothing
if he has not attacked yet, 12 if his last attack was a weapon swing (6 for the lid, can and box), 1 after a plain
strike. Only one body part is hurt, chosen by the weapon's slot number in the match (0 head, 1-2 body, 3-8 arms, 9-14
legs, 15-23 none). His reaction is chosen by which way he faces a fixed direction of the room, not by where the
thrower stands. The `damage=` key has no part in a throw under this rule. This is not written yet; a modder who wants
plain throw damage for their own weapons would need the switch named in the table.

### 5. How it fits a `.svrmod`

#### 5.1 Two packages

- **A weapon** is already a mod type: a zip of the folder in 3.1, installed to `Mods/Weapons/<folder>/`.
- **A set** has no package of its own today. It lives inside a room mod's `gimmick.pac`. A room `.svrmod` made by the
  HCTP build therefore already contains it, together with 2011's base keys. **That is why such a room mod is built on
  the player's PC and not shared as a file.**

For modders, a set would best travel with the weapon: the weapon's folder gains its converted motions (one file per
act and track, or one small bank) and a `motions.txt` naming the base type. The launcher merges base and own keys into
a bank at install, on the player's PC. This is the WWE 2K24 design (`docs/K24_WEAPON_MOTION_DESIGN.md` on branch
`wwe2k24`); it is not written. The room rule here uses the same key scheme and can be folded into it.

#### 5.2 What the Mod Maker would ask for

- Model and textures (it has this for weapon mods).
- `like=`: a picker of stock weapons, showing each one's type, weight, damage, hits to break and whether a backstage
  match loads its motions.
- Damage 0-10, hits to break (0 = never), sounds (picker), pool.
- For own animations: the base type; per act the man's, victim's and weapon's track from a source; a preview of the
  weapon in the hand for the hold (15020) and each strike; the hit window on a timeline (see `71_weapon_tracks.md`).
- For a room: places at the bell (drag on the floor plan), places per object, weapons put down on a first visit.

#### 5.3 What it can check before packing

- Every converted key reads back with 2011's record reader (`hctp_weapon_motions.py check` does this).
- The base bank and the target bank have the same event-size table (the converter refuses otherwise).
- No act has tracks from both layers (`list` prints them). A mixed act would play one game's man with the other's
  weapon.
- Every strike's weapon track has a hit-on and a hit-off event, in that order.
- Every weapon named in `weapons=`, `weapon` and `spawn` lines is in `load_weapons=` or placed at the bell, and exists
  as a weapon mod with `pool=backstage`.
- The model is in the right frame: the source's own for a set, the `like=` weapon's otherwise.
- `weapons=` has at most 32 places.

#### 5.4 Limits

| limit | number | source |
|---|---|---|
| weapon ids for mods | **42 (160-201), shared** by the player's weapon mods and the room's own weapons | `weapon_mods.cpp`, on main; this branch still has 160-255 until main is merged |
| who wins an id | the player's mods first: a free id, a removed mod's, a switched-off mod's, last a room weapon's. A room weapon left out is named in the start message and its lines are skipped. A room weapon never takes the id of a mod that is only switched off. | merge prepared, not built |
| same folder name in both places | the player's mod stays, the room's is left out | merge prepared |
| weapons placed at the bell | 32 per row | `ApplyRowWeapons` |
| weapon models loaded in a match | 48 slots; the row's are added while fewer than 47 are wanted | hook of `sub_82301148` |
| weapon objects alive in a match | 72 | the game's table at 0x82DE0220 |
| private type numbers | 62 sets (194-255), one per stock type, per room | 2.3 |
| room bank size | not known. One set: +329 KB. All six: 450 KB to 2.1 MB (the chair's base alone 0.9 MB) | to be measured |

#### 5.5 Other mods and online play

- A set is only searched in its own room, so other arenas and other mods' weapons are untouched.
- Inside the room, a player's weapon mod with `like=` of a type that has a set plays the set (4, second row).
- Online: a weapon mod is matched between two games by folder, pack hash and `like=`; on main the finished settings
  record is hashed too, so `damage=` and `break_hits=` must agree. A set changes act lengths and hit windows, so both
  games need the same room bank. Since the bank contains each player's own base, two players' banks are equal only if
  their game data is. Not checked by any code yet. HCTP rooms are not offered online today.

### 6. State

| item | state |
|---|---|
| HCTP's weapon models as weapon mods (14 folders), lying in rooms, picked up and swung with `like=`'s motions | played by the user (build 40: this is where the TV moved like a trash can) |
| `weapon` lines: objects leave weapons; `spawn` lines; weapons stay in their room | played |
| TV and box rebuilt as type 15 in HCTP's own frame, `break_hits=0`, `damage=` | built, in mod set `mods_b43`; never run |
| Type-15 set in every room's bank | built; offline: 144 keys, all 56 converted keys read back, the rest of each `gimmick.pac` byte-identical, old keys kept, directory sorted; never run |
| The other five sets | converter output checked offline (0 read-back faults); not in any mod set |
| Search rule, `damage=` | in builds 42 and later (5575dd76, 1c185cc0); the rule's log line seen in a build-42 run; no run has a man holding the TV or the box yet |
| Id sharing (42) | written and unit-tested without the game (`tools/dev/test_weapon_ids.cpp`); not built |
| Carried weapon hidden in a door scene | written; not run |
| Where the TV sits in the hand, whether its hits connect, bank memory with the set | **not known; the first TV test decides** |
| HCTP's act per button where 2011 chooses another (strike that grabs, 15250 by the stick, catch), the extinguisher's spray and count | not written; specified for build 48 |
| Rooms new at each visit with their own weapons again, only a held weapon travels | written for build 46; not run |
| Hit and drop sound per weapon in HCTP rooms | written (audio.cpp), not built or heard |
| HCTP's flight of a thrown weapon and its throw damage rule (4) | not written; specified for build 48 |
| 2011 making its own "weapon from the scenery" in these rooms | not confirmed either way; the log line in 3.2 is the test |

This file is updated after the TV's first played test.

---

# 7. Animations from another game

How motions of another game were converted and played in SvR 2011. The worked example is SmackDown! Here Comes the Pain (HCTP,
PS2). Motions of **weapons** and of men holding them are in `71_weapon_tracks.md`; how the game starts a motion is in
`50_play_code.md`.

Words used here:

| word | meaning |
|---|---|
| motion, act | one animation with a number |
| bank | a file with many motions and an index |
| track | one actor's part of a motion: the man, the partner, an object, the camera |
| key | the index entry: number, variant, track |
| pose record | the bone angles for one moment |
| event | an instruction inside a motion: a sound, a hit, "go on to motion n" |
| root | the bone everything hangs on (the pelvis); its movement is the man's movement |
| bind | the rest pose the angles are added to |

Marks: [C] proven on the data or in the code, [L] likely, [G] guess.

### 1. What it adds

SvR 2011 can only play the motions in its own files. This adds motions from another game to a backstage room: climbing, being
shut into a crate, riding, being thrown into a locker, a stack of boxes collapsing, a door opening. The motion goes in with
its movement, its timing and the events both games share. No stock motion is replaced.

### 2. How it was done

#### Why HCTP was easy

Both games use the same engine, a few years apart [C]: the same 21 body bones in the same order, the same angles, units and rest
pose, the same event numbers. **No retargeting is needed**; values are copied into wider fields. Converted poses match the
original exactly on every frame tested.

Another game of the same family (the SmackDown vs. Raw series) will be close to this. A game with another skeleton needs a
real retarget first (see `w13_retarget.py`, `finger_retarget.py` and `rig_maps.py` for the port's other tools).

The bones, in order: root, koshi (hips), mune (chest), kubi (neck), atama (head), then left and right sakotsu (collar), ninoude
(upper arm), kote (forearm), te (hand), then left and right momo (thigh), sune (shin), ashi (foot), tsumasaki (toes). Fingers and face are not in the body
motion.

#### The two bank formats

| | HCTP | SvR 2011 |
|---|---|---|
| byte order | little | little inside the bank |
| header | none | `YMKs`, 16 bytes (the copy inside a gimmick package can lack it) |
| start | 256 bytes: the size of each event | the same |
| index | count, then 16 bytes per entry | count, then 16 bytes per entry, sorted |
| an entry | number (16 bits), variant x, track y, offset, length in frames | the same fields |
| long records | size in 1 byte | size in 2 bytes |

Tracks (y): 0 the man, 1 the partner or an object, 2 and up more objects, 10-12 and 30-32 single values, 50 and up cameras.

#### Pose records

| part | HCTP | 2011 | what the converter does |
|---|---|---|---|
| full pose | 87 bytes, root in 16-bit steps of 0.01 | 110 bytes (`0x7d`), root as floats | copies, widens |
| neck, hands | y, z in 8 bits | y, z in 16 bits | the 8 bits become the high byte: same angle |
| feet | y, z in 8 bits | x, y, z in 16 bits | the same, x = 0 |
| toes | y in 8 bits | y in 16 bits | the same |
| some bones only | `0x50`-`0x5f`, `0x7a` | the same codes, root as floats | rewrites the root |
| object pose | `0x7a`, `0x7d` | `0x75`, `0x7e` | renames the code |
| camera | 13 bytes, no lens angle | 29 bytes | converts; the lens is set to 0.7217 rad, 2011's usual value [G] |

An angle is a 16-bit number: 65536 is a full turn. Rotations go x, then y, then z. Y points down.

**The rest pose trap.** 2011's motions are *not* built on the rest angles in the character model (arms and legs spread a little).
They are built on straight limbs, as HCTP's. With the model's angles the legs splay. `bind_test_2011.py` shows it: 39 of 41
stock motions stand on the floor with the right rest pose, 5 of 41 with the wrong one [C].

#### Timing

- A motion has **30 frames a second**; the match runs 60 updates a second. One motion frame = two updates.
- A man's motion clock (+24) counts updates. "At frame 40" in the data is 80 on that clock.
- A pose record says how many frames the way to it takes.
- HCTP also uses two updates per motion frame. The PAL version we read runs 50 updates a second, so 25 motion frames a second there.
  Both the motions and the numbers per update in its **code** (speeds, gravity, waits) are used unchanged at 60. They stay in step
  with each other, and everything runs a fifth faster than on a PAL console.
- The clock runs on past a motion's end.

#### Movement

The root carries the man. While a motion plays, his body moves away from his place; **when the next act starts, the game puts his place where his body
is**. That means:

- write his place into the motion root before starting an act, or it starts where he was last put;
- the next act's first frame may blend from the old root and drag him; take it at once where needed;
- a motion that travels can end past a wall, so test the way he went;
- a room act that belongs to an object (a crate, a door) is made for the object's place and turn: put the man there, not where he
  stands.

A wrestler at yaw 0 faces -z; his facing is (-sin yaw, -cos yaw) [C].

#### Events

Events have the same numbers and sizes in both games, except 185, which is dropped. What the converter does:

| event | done |
|---|---|
| 49, 50, 51: go on to motion n | renamed when n is converted too, or listed in `--jumpmap`; else **dropped** |
| 18: screen fade | dropped. HCTP's next stage fades back in; here nothing would, and the screen stayed black |
| 185 | dropped: 1 byte in HCTP, 2 in 2011 |
| 86: damage | copied, but 2011 has no damage record for new acts. The amounts are in the game code |
| 192: sound | copied; the sound itself is played through `actse` lines (`30_audio.md`) |
| the rest | copied. Their numbers can point into tables 2011 fills differently [G] |

A motion whose jump was dropped **holds its last frame for ever**. Something must end it: see "Starting an act" in
`50_play_code.md`.

#### Objects

An object's motion drives nodes named `root`, `bone01`, `bone02` ... The game finds them **by name** in the model [C]. So:

- a model that moves in parts must keep these nodes, and each mesh must hang on its node;
- a model without them can only move as a whole;
- parents should come before children in the model's node list.

An object in a pair act has its own track in that act (y 1 when there is one man, y 2 when there are two).

#### Tools

All in `port/tools/hctp/mot/`. They need Python and the modder's own unpacked game.

```
python hctp2ymks.py <HCTP bank> <number[=new number],...> [options]
```

| option | what |
|---|---|
| `--into <bank>` | add to this 2011 bank. Without it a new bank is made |
| `--out <file>` | the bank to write |
| `--objects` | every track is an object's |
| `--jumpmap 443=443,0=0` | where jumps to unconverted motions go |
| `--events keep`, `jumps`, `none` | which events stay. Default `keep` |
| `--attach <bank>:<act>:<y>` | adds an object's motion as track y of each act |
| `--fov <rad>`, `--camera-raw` | the lens for cameras, or copy them as they are |
| `--compact` | smaller records, rare in stock files |

Example: the room-32 acts of HCTP's bank 4 under new numbers.

```
python hctp2ymks.py MOT_GAME/00004.bin 12071=12671,12072=12672 --into room.bin --out room2.bin --jumpmap 0=0,1=1,443=443,476=476
```

| tool | checks |
|---|---|
| `verify_convert.py <bank> <ids> [--png out.png]` | poses equal, records readable, feet on the floor; stick-figure pictures |
| `verify_props.py` | object tracks |
| `test_roundtrip.py` | reading and writing a bank gives the same bytes |
| `../bank_rekey.py <in> <out> <id:x=new id:new x,...>` | copies motions under other numbers |
| `../bank_check.py <mod folder>` | every act the game code can start is in the mod |

`build_room.py` / `build_world.py` run all this for a whole room.

#### Traps

| what you see | cause |
|---|---|
| he freezes in the act | the number isn't in the bank, or the track is missing |
| he holds the last pose | its jump was dropped and nothing ends the act |
| legs splayed | wrong rest pose |
| the wrong part of an object moves | node names or order |
| black screen | event 18 was kept |
| he stands far from the object | started at his place instead of the object's |
| a variant is missing | HCTP plays some acts only as variants 110-112 (one per part). Convert every x and ask for that one |
| a wrestler track read as an object's | some records fit both forms. Partner tracks (y 1 and up) are taken as objects then |

### 3. What is in the mod

| file | what |
|---|---|
| `gimmick.pac` | the package `GMGB/<4 characters>`; entry 0, part 5 is the **room bank** |
| `hctp.txt` | the lengths of the motions, and their sounds |

| `hctp.txt` line | type, range, default | example |
|---|---|---|
| `key <act> <frames>` | act 12500-13899; frames in 30ths of a second. Without the line an act counts as 300 frames for its time limit | `key 12671 49` |
| `actse <act> <frame> <sound> <variant>` | see `30_audio.md` | |

The bank starts from 2011's own `78PK` bank. Its motions 12200-12231 **must stay**: the game's backstage code plays them itself, and
a man stood still without them.

Numbers used in the room bank:

| range | from HCTP | what |
|---|---|---|
| 12500-12559 | picked by hand | room 30, in every room's bank |
| 12600-12699 | 12000-12099 | wrestler acts of the rooms |
| 12700-12799 | the room's own bank, 0-99 | object acts of a single room |
| 12800-12899 | 12500-12599 | acts on heights |
| 12900-12919 | 15900-15919 | leaving through a door |
| 12920-12971 | picked by hand | doors, bike, cart, falling off a vehicle |
| 13000-13599 | each room's bank, 0-99 | object acts in a world, 100 per room |
| 13800-13899 | - | a few extra object acts in the world mods |
| 13000-13199 | - | in the first SmackDown vs. Raw's rooms: its own acts |

### 4. What is data and what is still hard-coded

**Data:** the motions, their lengths, their jumps, their sounds, many of the act numbers objects use.

**Still hard-coded:**

| what | where | should become |
|---|---|---|
| the number ranges above | `hctp.h`, `state.cpp` `RoomBankAct`, `build_room.py`, `build_world.py`, `act_se.py` | a range given out per mod |
| about 60 acts the code starts by number | `hctp.h`, `rides.cpp`, `wallclimb.cpp`, `room33.cpp` | named acts in `hctp.txt` |
| what an act is for (lying, standing, struck) | `state.cpp` `kActs`, `act.cpp` `DefaultEnd` | a line per act |
| collision during an act (passes walls or not) | each start in the code | a flag per act |
| damage | `act.cpp` `kSelfDamage` | a line per act |
| the hold frame (locker, toilet) | `room32.cpp` | a frame on the act's line |
| the source: HCTP's formats | `hctp_motion.py` | one reader per game in front of the same writer |

One `act` line could carry most of it. A proposal, not in the game yet:

    act <name> <number> frames=74 end=feet|up|down|hold walls=pass|keep limit=300 damage=0,12,0,0 hold=101

### 5. How it fits a `.svrmod`

Motions for a room go inside that room's backstage mod, in its `gimmick.pac`. Moves for the ring are another thing: move packs
(`MOVE_MODDING.md`). A room act is started by an object or a wall, never from a move-set.

**The Mod Maker would ask for**

- the source: another game's file, or an FBX animation (`FBX import` exists for models; motions from FBX need checking first [G]);
- which actors it has: one man, two men, objects;
- for each track, a preview on 2011's skeleton together with the object, with a frame slider;
- what comes after: stand, lie face up, lie face down, loop, or another motion;
- where it starts: at the man's place or at the object's.

**It can check before packing**

- every record reads back; every jump leads to a motion that exists;
- each motion has an end: a jump, or an `end`;
- both tracks of a pair are there and about equally long;
- feet are on the floor at the start and the end;
- object tracks only use nodes the model has;
- the number is free in this bank.

**Limits**

| what | limit |
|---|---|
| events in one frame | 127 bytes |
| motion number | 16 bits; ours stay in 12500-13899 |
| variants and tracks | 8 bits each |
| bones of an object | `root` and `bone01`-`bone19` in HCTP; up to `bone09` seen in 2011's own |
| memory | the bank is part of the gimmick package and shares its memory window (`10_rooms.md`) |

**With other mods:** a room bank is loaded only with its room, so two rooms can use the same numbers. **Online:** both players would need the same
bank. These rooms are not offered online.

### 6. State

| what | state |
|---|---|
| Body motions: same poses as the source | proven by the checks: 0 difference on 392 tracks |
| Climbs, crate, vehicles, room objects | seen in matches; per act see `50_play_code.md`, part 6 |
| Object motions with parts | seen in matches (boxes, doors, bike) |
| Two-man acts through `sub_8218F550` | seen in matches |
| Camera tracks | converted, not used: the room's own camera and the door shots are used instead |
| Face, hand and costume motions (HCTP banks 6, 7 and `MOT_BRAP`) | not converted |
| Events other than jumps, sound, damage and fade | copied, not checked one by one |
| Motions from FBX or another skeleton for room acts | not done |

#### A foam hand's own stand (SYM's rooms) - written 27 Dec, not played

`armed_walk.ymb` may also hold 20418 to 20426, one stand (x 10) for each of `sym_hand66, 67, 68, 97, 98, 99, 161, 160, 159`, in this order. The core
picks the number by the weapon's folder name. The file needs only x 10 of each: turning on the spot (x 40, 41) goes on with it, walking and running
are 20417's. A hand without one stands with 20417's. The clip goes round after `2 x frames - 2` updates, so its last frame must be its first again.
An `actse <number> <frame> <sound> <bank>` line under the stand's number plays with the clip, once a round. An older core refuses the whole file
because of the higher numbers.

A stand that carries the man along has its way in the room's `hctp.txt`, not in the clip, which stays on the spot:
`stand_way <folder> <frame> <x> <z> <degrees> <frame> <x> <z> <degrees> ...`, on one line, from `0 0 0 0` to the clip's last frame (its length - 1),
straight between the points. x and z are the clip's own (toes to -z, his left at +x), turned as he faces when the round begins; minus degrees turn him to his left. Walls
stop him. When he leaves early he keeps the way, and the turn is given back over 10 updates (ours; SYM turns his place at the round's end alone).
A line that doesn't fit the clip's length is left out with a log line.

---

# 8. Weapon tracks (the weapon part of 70, animations)

This file covers only what is special about weapon motions. The motion formats, bone maps, the track converter
(`hctp2ymks.conv_track`), 50 / 60 timing, root motion and the room bank are in `70_animations.md`. The weapon as a mod
(settings, sets, the search rule, placing) is in `60_weapons.md`.

State on 23 Dec 2026: read from both games' data and checked offline. **No converted weapon track has been seen in a
played match.** Meanings marked "likely" are not confirmed.

### 1. What it adds

A converted weapon act brings three things 2011 normally takes from its own data: how the man moves with the weapon,
where the weapon is in each frame, and when the weapon can hit. All three come from the source game, so a weapon is
carried and swung as it was there.

### 2. How it was done

#### 2.1 The key and the tracks

Both games find a weapon motion by `act << 16 | type << 8 | track` (HCTP calls the type "class"). Acts are 15000-15999.

| act has | track 0 | track 1 | track 2 |
|---|---|---|---|
| the weapon alone (lying 15000, in the air 15160, landing 15170) | the weapon | | |
| one man (hold, pick-up, strike) | the man | the weapon | |
| a man and a victim (pair act, for example 15121, 15251) | the man | the victim | the weapon |

The throws 15180 / 15190 also have a track 10 with 5-byte keys in both games. Its purpose is not known. The converter
leaves 2011's own there.

A man's or victim's track is body animation and converts like any other (`70`). A weapon track is an object track:
per frame the turn of the weapon's bone 0 and the place of its root, relative to an anchor bone of the man.

#### 2.2 The hold key

Act 15020, track 1, is one frame: where the weapon sits while the man just holds it. The man's track 0 of 15020 is his
idle with it. This single key decides whether a weapon looks right in the hand, so it is the first thing to check in a
picture. The two games' hold keys for the same type differ, because the models' own frames differ. That is why a
weapon played with converted tracks must keep the source model's frame (`60`, 2.5).

#### 2.3 Events on a weapon track

Events are bytes at a frame: one op byte, then arguments. The same ops exist in both games' weapon tracks.

| op | bytes | meaning | confidence |
|---|---|---|---|
| 188 | `bc` | the weapon hangs on the man's right hand from this frame | read in HCTP's code; likely the same in 2011 (the byte is in 2011's own tracks) |
| 186 | `ba` | the weapon hangs on the man's root (two-handed swings, throws, pair acts) | the same |
| 6 | `06 0c`, `06 12`, `06 00` | starts with every attach; argument's meaning not read | unknown |
| 184 | `b8 02` | 2011 only (types 15 and 33); likely a two-hand hold | guess |
| 87 | `57 <mask>` | hit window on: the weapon's spheres can hit from this frame | read in both |
| 94 | `5e` | hit window off | read in both |
| 109 | `6d ..` | swing sound; sits one frame before the window on the man's and the weapon's track | read in both |
| 49, 50, 51 | jump | go to another act when this one ends or a condition holds | read in both |

**The hit window is in the weapon's own track**, not the man's, in both games. It is converted with the track, so the
source game's timing comes along. Example for the standing strike 15120 of type 15: HCTP on at frame 7, off at 12;
2011's own on at 16, off at 23.

The mask byte differs: HCTP writes `bf`, 2011 `3f` (six sphere groups). What bit 7 does in 2011 is not read. If a
converted strike never connects, clearing bit 7 in the converter is the first thing to try.

#### 2.4 Jumps

A jump names an act, and in weapon acts also a class and a track. Two things need care:

- **The class byte must become the set's 2011 type.** A jump to (15020, class 15) becomes (15020, type 15). Where a
  class falls back to another class's act, the byte becomes that class's 2011 type if it has a set, else the set's own
  (`_retype` in `hctp_weapon_motions.py`).
- **Op 51 is five bytes in weapon acts of both games**, though both event-size tables say four. Parsed as four, one
  byte is left over and the converter reports event bytes past the table. The converter treats it as five (`_five`).

Jumps from a victim's track to the source game's standing and lying acts are mapped to 2011's acts by the room build's
jump map (`build_room.JUMPMAP`), like all other converted acts.

#### 2.5 Conversion steps

`hctp_weapon_motions.add_set`, for one type:

1. Copy every base key of the type from 2011's WE00 bank to the private type number (`60`, 2.3). The base bank and
   the target bank must have the same event-size table, or the tool stops.
2. For each source act and each track 0-2: find the track's kind (man or victim = body, last track = object; a lone
   track 0 is the weapon), fix the jumps' class bytes, convert with `conv_track`, insert under the private number. A
   converted key replaces the base key of the same act and track.
3. Read every converted key back with 2011's record reader. Any fault stops the build.

Dropped in conversion, because the op does not fit 2011: the screen fade (op 18, in six of the trash can's keys) and
op 185 (one byte in HCTP, two in 2011; twice in the chair's keys).

#### 2.6 Traps

| trap | cause |
|---|---|
| One act with tracks from both games | the source has the man's track of an act but not the weapon's (or the reverse), so the base's stays. The man and the weapon then move to different timings. `list` prints such acts. In the six HCTP sets there is one (15160 of the locker door's class). |
| Acts differ in length between games | expected: the TV's strike is 25 frames in HCTP, the steps' is 45 in 2011. The game's length probes read the converted key, so the act ends when the converted motion ends (read in code, not run). |
| An act exists in one game only | a source-only act is in the set but plays only if something starts it. A 2011-only act plays 2011's motion from the base, with 2011's hold place: the weapon may jump in the hand for that act. |
| Some callers ask for `act | 0x8000` | none of the six types' WE00 banks has such a key, so those requests pass through unchanged. |

### 3. What is in the mod

Only keys in the room bank inside `gimmick.pac` (`60`, 3.2): `act << 16 | (0xC0 | type) << 8 | track`, each with its
frame count. There is no text file for them. `hctp_weapon_motions.py list` prints the full table for a build.

### 4. Data and hard-coded

Data: every track, its length, hold place, attach bone, hit window, sounds and jumps.

Hard-coded:

- Which track number is whose (2.1) is the game's own rule.
- Which act a button or a state starts is the game's (`60`, 4).
- The converter knows HCTP's class numbers (`SETS`), the door's unwanted table acts (`SKIP`) and the op numbers above.
  Another source game needs its own table; games of this engine line up to 2011 are likely to share the ops (guess).
- Track 10 of the throws is never converted.

### 5. How it fits a `.svrmod`

See `60`, 5. For tracks, the Mod Maker would need to show per act: the three tracks with their source (base or own)
and length, the attach bone over time, the hit window, and a warning for mixed acts and for strikes without a window.
A preview of act 15020 with the weapon's model is the cheapest useful check.

### 6. State

| item | state |
|---|---|
| Key layout, track order, hold key form, ops 87 / 94 / 109 and the jumps | read in both games' data |
| Ops 186 / 188 as root and right hand | read in HCTP's code; in 2011 likely, not confirmed |
| Six sets converted, converted keys read back with 2011's reader, 0 faults | offline check |
| Type-15 set in the room banks | built, never run |
| The weapon's place in the hand, the hit connecting, act ends at the converted length | **not seen; the first TV test decides** |

---

# 9. Reading another game's rules, and turning them into a mod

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

### 1. What it adds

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

### 2. How it was done

#### 2.1 The order that worked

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

#### 2.2 Tools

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

#### 2.3 Where the rules are kept (HCTP's formats)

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

#### 2.4 What to find out: the rule sheet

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

#### 2.5 Clocks: the most common mistake

| clock | speed in HCTP | counts |
|---|---|---|
| data frame | 30 a second | animation data |
| motion tick | 60 a second | how far an act has got. Tick = data frame x 2 |
| game update | **50 a second on the European disc** | object timers, speeds, gravity, cool-downs |

* The European disc runs its animations at true speed by counting 6 ticks in 5 updates. Speeds and timers are not corrected.
* So for **every number**, write down which clock it is in. "45" means 0.75 s as a tick and 0.9 s as an update.
* SvR 2011 runs its world 60 times a second and plays animation data at 30 frames, like HCTP. The port uses **update numbers as they
  are, once per 60 Hz update**, and converts only animation lengths (data frames x 2). Distances come out the same.

#### 2.6 Coordinates

* 1 unit = 10 cm. **y points down**, so higher is more negative. Both games agree.
* A man at yaw 0 faces -z in both games.
* The port turns a room half round and moves it: `x' = dx - x`, `z' = dz - z`, one (dx, dz) per room (`build_room.py`, `ROOMS`). Everything
  taken from the source must go through this: zones, paths, start places and **every number typed into code**.
* An object's drawn turn and its rule turn can differ. `hctp.txt` therefore has `ry` (rules) and `mry=` (drawing).

#### 2.7 Traps, with their cause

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

#### 2.8 From the rule sheet to the port (game side)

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

### 2b. Worked example: HCTP's rules in short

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

### 3. What is in the mod

The rules themselves are in the game. The mod carries their **numbers**, as lines of `hctp.txt` (plain text, one item a line, parts
split by spaces, 2011 coordinates, radians). This is the full list of what the rules read. Models, effects, sound, doors, weapons
and motions have their own sections.

#### 3.1 Lines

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

#### 3.2 `prop`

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

#### 3.3 Kinds, and the parameters the game reads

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

### 4. What is data, and what is still hard-coded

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

### 5. How it fits a `.svrmod`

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

### 6. State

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

---

# 10. Testing a room mod of this kind

How to find out whether a backstage room mod works: what to run, what to measure, and how a test can fool you.

Words used here:

- **Room mod**: a backstage mod with a row of its own (`docs/BACKSTAGE_MODS.md`), plus the extra files the other sections describe.
- **World**: a room mod that holds several rooms joined by doors.
- **Update**: one step of the game's match clock. There are 60 a second at full speed. On a slow frame the game does two updates and draws one picture.
- **Act**: a numbered action a wrestler is in (standing, falling, riding a bike). The rooms add acts of their own, 12000 and up.
- **COM**: the opponent the game plays itself.
- **Test aid**: a switch that changes the match so that something is easier to test.
- **Hidden run**: a test game with no visible window and no sound, played by a script.
- **[G]**: a guess.

### 1. What it adds

SvR 2011 has no way to test a room. This work added:

- a debug build of the game that can start a room mod from the menus by itself, hidden and muted, with a scripted controller;
- a log with one line per wrestler per update: place, act, facing, what he touches, height above the floor. It settles most questions without a picture;
- pictures taken by the game itself: single shots, unbroken series of frames, and shots from a fixed or free camera;
- test aids that stop the COM, hold him in a place, send him into an object or take every door in turn;
- a driver that plays a match with the controller only, the way a player does;
- checkers that read the logs and flag falls with no cause, men in walls, stuck acts and wrong door arrivals.

#### What the words "works" and "played" mean

This is the most important lesson of the whole job. Many things were called working after scripted tests with aids, and then failed when the user played. Each result now carries one of these marks:

| mark | meaning |
|---|---|
| **played** | The match was started from the menu rows. Player 1 used the controller, the opponent was the COM, and no aid was on. Only this may be called "works in play". |
| **aid only** | It happened while a test aid was on. It shows that the act, the model or the sound exists. It says nothing about play. |
| **not run** | The test never reached its check: the game was closed, the man never got to the object, the COM held him. Never count it as a pass. |
| **potential fix** | The change is written, perhaps built, but nobody has played it. |

What the user sees outranks all of them. A played pass is withdrawn when the user reports the fault again.

### 2. How it was done

#### 2.1 The test game and its folder

- The debug build is `svr2011_dbg.exe`. It needs `rexruntime.dll`, `rexgpu-xenos.dll`, `rexffmpeg.dll` and `rexmspack.dll` beside it. **Trap:** without them the game stops at a "DLL not found" box. In a hidden run nobody sees the box, and the test just waits.
- All runs use one separate game folder (`svrtest --slot 2`) with its own settings and saves, never the player's.
- Backstage mods are switched off in the released game (`BackstageModsOff` in `src/no_mods.h`). Tests switch them on with `SVR2011_TEST_BACKSTAGE_MODS=1`.
- The settings file gets a dead address as its `online_server`, at the top of the file. A test must never reach the live server. **Trap:** the same line under an `[Online]` heading is ignored.
- `tools/test_guard.ps1` keeps the window hidden (`SVR2011_WINDOW_HIDDEN=1`) and the game on processor cores 8 to 15 (`SVR2011_AFFINITY=FF00`). `tools/dev/svrtest.ps1` mutes the sound and turns the mouse and keyboard off.

#### 2.2 The kit: `port/tools/hctp/test/`

Start a run:

| tool | what it does | example |
|---|---|---|
| `build_mods.sh` | Builds the rooms and worlds from the player's own disc. | `sh build_mods.sh hctp31` |
| `room.ps1` | One room in one hidden game, started directly. Modes: `walk` (a fixed walk along the walls), `ai` (both men played by the game), `idle`, `door` (takes every door), `script` (your own controller steps). | `room.ps1 -Room hctp31 -Mode walk -Secs 60` |
| `played_start.ps1` | Starts a match through the menus, as a player does, and leaves it running. | `played_start.ps1 -Name p1 -Row "PARKING LOT (HCTP)"` |
| `played.py` | Plays that match with the controller only. It finds its way over the room's collision. | `py played.py goto 150 -410` |
| `objtest.py` | Runs a list of object tests (`tests/room30.txt` and so on). Each test has a start place, controller steps, log lines that must appear (`expect`) and lines that must not (`never`). | `py objtest.py tests/room31.txt --only 310_car_strike_A` |
| `baseline.ps1` | Walk, AI and door runs of every room, for a before / after comparison. | `baseline.ps1 -Items hctp30 -Prefix r2_` |

Read a run:

| tool | what it does |
|---|---|
| `ulog.py` | Reads the per-update log. |
| `watch.py`, `uwatch.py` | Flag faults: a fall with no cause, a man through a wall, an act held for 10 seconds, standing in mid-air, ending inside an object. |
| `compare.py` | Two runs side by side: which flags are new, which are gone. |
| `doorcheck.py` | Checks every door scene of a world: he walks out through the door, and everyone arrives on his place. |
| `sheet.py`, `scenesheet.py` | Put a run's shots on one picture; the second takes the shots around one log line. |
| `view.py` | Draws a built room without starting the game: from above, its collision, from the corners. |
| `overlay.py` | Draws the collision over a real shot, to see whether an object and its collision fit. |
| `objects.py` | Lists what the source game places in a room and what the mod has. |
| `propsdown.py` | Makes a test copy with some objects moved far below the floor, to find the one that causes a picture fault. |

Smaller scripts for picture steps, frame rate, memory and single acts were written during the job. They are **not in the repo** yet. Section 2.6 to 2.8 says what they measure, so they can be written again.

#### 2.3 The game-side code

| part | where |
|---|---|
| Per-update log | `src/hctp/log.cpp`; its header lists every field |
| Quiet opponent, parked opponent, scripted whip, reload | `src/hctp_room.cpp`; the quiet opponent's hits are refused in `src/hctp/room30.cpp` (`Vetoed`) |
| Door tour and other staged events | the `ROOF` switch, `src/hctp/hctp.h` and `src/hctp/world.cpp` |
| Fixed camera | `HctpDoorView` in `src/hctp/doorscene.cpp` |
| Scripted controller | `src/script_input.h`; the header lists every step |
| Frame pictures and the held scene | `src/native/native_renderer.cpp` |
| Match rule and row by name | `src/match_types.cpp` |
| Memory logs | `src/ring_rules.cpp` (heaps), `src/superstar_mods.cpp` (motion banks), `src/model_mem.cpp` (models) |

#### 2.4 The per-update log

`SVR2011_TEST_HCTP_LOG=<file>` writes one line per wrestler per update while a match runs in one of these rooms. It is plain text, `name=value`. The fields used most:

- `act`, `t`, `prev`: the act, its time, the act before.
- `pos`, `body`: his place on the floor, and his hips. Height is `y`, and **up is negative**.
- `yaw`: his facing.
- `sup`: 01 when he stands on the floor, 00 when nothing holds him.
- `pose`: a word for the state (idle, walk, fall, hit, roomact and so on).
- `note` lines: what the room code decided, in words. The same text is in the game's log.

Traps:

- `body` equals `pos` while a room act places the man. In the first 75 updates or so of the bike throw the log cannot show where his hips really are.
- A missing update number means a slow frame with two updates. Count frames by the lines that are there, not by adding up.
- A new match overwrites the file.

#### 2.5 The aids and their traps

An aid is good for one question: does the act, model or sound exist, and does it run to its end? It is bad for every question about how the match feels.

| aid | what it does | trap |
|---|---|---|
| Quiet opponent, `IDLE1` | The COM's input is cleared and his hits are refused. While he is on his feet he is put back on a remembered spot at the start of every frame, until something moves him more than 10 away. | **It moves the camera.** The view is built while he stands on the remembered spot, then the update moves him. This gave one-frame jumps that looked like a camera fault and are not. It also puts him back at a slightly wrong floor height, which lifts and drops the camera's target; a run without the aid showed none of that. Judge the camera, distances from the COM and the COM himself only without it. |
| Parked opponent, `PARK1` | Holds the COM at one place at floor height 0. | The same camera trap. He still swings and climbs, so his own flags mean nothing. Let him go at doors. |
| Easy difficulty, `played_start.ps1 -Easy` | Uses a save with DIFFICULTY EASY and turns down his reversals, damage, pins and use of weapons. | **Easy to forget.** A match started this way is not "the normal opponent". Leave it out for any question about the COM, damage or how long a match lasts. |
| Scripted whip, `WHIP` | Puts the COM 25 in front of an object and runs him into it. | Shows the object's answer. It does not show that a player can get him there. |
| Door tour, `ROOF=tour` | Takes a door every 6 seconds. | Nobody walks to the door, so it says nothing about finding or opening it. |
| Both men by the game, `room.ps1 -Mode ai` | No controller at all. | Good for crashes and long runs. Two COMs avoid many objects. |
| Muted sound | Always on. | Sound faults cannot be heard. Log the sound calls instead (`SVR2011_TEST_SOUND_LOG=1`), and let a person listen before you call a level right. |

Three general rules came out of this:

1. **Use the same aid on both sides of a comparison.** Then its fault cancels out. The walking camera could be compared between two builds that way, although the aid made both jump.
2. **Never explain a player's report with something seen under an aid.** Repeat it without the aid first.
3. **Clear all switches before a run.** One left over from an earlier run changed a door test.

#### 2.6 Measuring pictures

A single shot every second misses a flicker. For steadiness take an unbroken series:

```
SVR2011_TEST_FRAME_SHOT=<file.ppm>  SVR2011_TEST_FRAME_SHOTS=640  SVR2011_TEST_FRAME_SHOT_AT=1500
```

This writes 640 frames in a row, from match frame 1500 on. At 640 x 400 they take about 490 MB, so make the sheet and delete the series.

For each pair of frames, find the shift (left / right, up / down) that makes them match best. A steady camera gives small, even steps. A fault is one step that differs from its neighbours by 3 or more dots.

- Compare the frames by direct difference. Another method (phase correlation) was fooled by repeated patterns such as fences and tiles.
- Compare with an older build on the same script. "95 % of steps at 2 dots or less on both" is a result. "It looks calm" is not.
- Look at the frames around each jump. A number alone does not say what moved.
- If the COM holds the player, the camera follows the move. Count only frames in which the player is on foot, and call the test not judged when there are too few (we use 200).

For a look at a place, use a fixed camera (`SVR2011_TEST_HCTP_VIEW`). To compare two mod sets or two settings, hold the match and use `SVR2011_TEST_SCENE`: the same moment is drawn from the same place each time.

#### 2.7 Memory

A big room can load alone and still fail in a real match, because wrestlers, weapons and move sets share the same memory.

- `SVR2011_TEST_BANK_COPY=1` logs each motion bank (a file of animations) that the match copies. All of a match's banks go into one buffer of 36 MB. Going past its end damages other data, and the fault shows somewhere else.
- `SVR2011_TEST_HEAP_LOG=1` lists the game's heaps (its fixed memory areas). The stage's own heap is 6 MB.
- Search the log for `model memory`. Lines saying that a window is full and a model was placed elsewhere came at the load of a world and not of a single room. They are a warning, not a fault.
- **Always run a control.** Use the same build, the same wrestlers and the older mod, then the new one. Change nothing else.
- Test the worst case: the largest wrestlers, then four and six men, then every weapon in the room. A one on one with small wrestlers proves nothing about the limit.

Watch the PC too. A test game needs about 1.5 GB of memory, and the kit starts one only with 10.5 GB free, so that 8 GB stay free while it runs. A game that is closed because memory ran short is "not run".

#### 2.8 Speed

- The game logs `fps:` lines and a drawing time per frame. Compare the median (the middle value), the share of frames slower than 18 ms and the drawing time.
- Use the same view in both runs, preferably a fixed camera. Walking runs differ too much.
- Do not judge a run while something is being compiled on the same PC, or while the drive the game loads from is busy.
- A slow frame is a test in itself: the game then does two updates. Anything that counts frames instead of updates goes wrong there. A bike throw ended early for this reason, and only on slow frames. A run with no missing update cannot prove such a fix.

#### 2.9 An order that works

1. **Offline.** Build the mod and look at `view.py`: floor, walls, holes, objects in the right place.
2. **Load.** Start the room hidden for a minute. No critical error, no memory failure, speed as before.
3. **Walk.** `room.ps1 -Mode walk`, then `watch.py`.
4. **Objects, with aids.** Each object once with `objtest.py`: the act starts, runs to its end, gives the man back.
5. **Doors.** `room.ps1 -Mode door`, then `doorcheck.py`.
6. **Played.** Start from the menu row and do every object again with the controller, without aids. Most faults showed only here.
7. **Compare.** The same runs on the last good build.
8. **The user.** A person plays it, with sound.

Write down for each result: build, mod set, played or aid only, how often it was tried, how often it worked, the run's name. One success is not a rate.

#### 2.10 More traps

- **A line in the log is not a picture.** An act can start in the log while nothing can be seen. Check at least one picture per object.
- **A picture is not the sound, and neither is the other man.** Look at both wrestlers.
- **Objects hide the action.** Drums, crates and cars near the camera are drawn faded or cover the men. Choose the place before the test.
- **A throw next to a crate measures the crate.** Test distance on open ground, with the vehicle moving.
- **An old mod in the test folder.** The kit compares every file's size and time before it skips copying. Do the same, or check the pack's SHA-256 (a fingerprint of a file).
- **A new mod with an old build.** If the mod needs new game code, the old build shows it wrongly, for example all four cars of a lane inside each other. Refuse such pairs in the script.
- **The end of the match.** Test a pin, a restart, leaving from the pause menu and a second match. Music and object states broke there.

### 3. What is in the mod

Nothing. Testing adds no file and no key to a mod, and a mod must not depend on a test switch.

The kit reads these keys of `manifest.txt`:

| key | type | used for | example |
|---|---|---|---|
| `row` | text | finding the menu row to start | `row=Parking Lot (HCTP)` |
| `area` | 0 to 6 | the match rule: 0x1B plus the area for one on one | `area=0` |
| `start` | places `x,z,degrees[,y]`, separated by `;` | start places; the kit changes them in a copy, never in the mod | `start=150,-453,0;150,-490,180` |

From `hctp.txt` the kit reads objects, doors, climb spots and weapons. Sections 10 to 60 describe those lines.

The test switches are environment variables: settings given to the game when it starts. All are off by default, and none belongs in a mod.

| switch | value | what it does | example |
|---|---|---|---|
| `SVR2011_TEST_BACKSTAGE_MODS` | any | loads backstage mods | `=1` |
| `SVR2011_TEST_RULE` | hex number | the match rule to start | `=1B` |
| `SVR2011_TEST_BACKSTAGE_ROW` | row name | which mod's row plays, together with the rule | `=Parking Lot (HCTP)` |
| `SVR2011_TEST_HCTP_LOG` | 1 or a path | the per-update log | `=E:\t\run.log` |
| `SVR2011_TEST_HCTP_IDLE1` | any | quiet opponent; aid, see 2.5 | `=1` |
| `SVR2011_TEST_HCTP_PARK1` | `x,z` | holds the opponent there; aid | `=150,-490` |
| `SVR2011_TEST_HCTP_WHIP` | object name | sends the opponent into it at frame 300; aid | `=310_0` |
| `SVR2011_TEST_HCTP_PICKUP` | 1 | puts player 1 by the nearest weapon at frame 300; aid | `=1` |
| `SVR2011_TEST_HCTP_ROOF` | `1`, `now`, `crate`, `steam`, `puff`, `props`, `tour` | staged events; `tour` takes the doors in turn; aid | `=tour` |
| `SVR2011_TEST_HCTP_ROOFDOWN` | any | room 30 only: puts the opponent down on the cage roof; aid | `=1` |
| `SVR2011_TEST_HCTP_RELOAD` | seconds | reloads the room once, as a restart does | `=20` |
| `SVR2011_TEST_HCTP_VIEW` | `ex,ey,ez,tx,ty,tz[,fov]` | fixed camera from e to t; `fov` is the door shots' number (56 = HCTP's door shot, about 35 = the game's lens); left out: the game's lens | `=150,-55,-485,122,-45,-535` |
| `SVR2011_TEST_HCTP_LIGHT` | number | strength of the room's light on the wrestlers; 0 is 2011's own | `=0` |
| `SVR2011_TEST_HCTP_MUSIC_SECS` | seconds | cuts each music track after that time, to hear or log the next | `=20` |
| `SVR2011_TEST_HCTP_NOFALL`, `NOSWEEP`, `NOFOLLOW`, `NOFREE`, `NOYAWHOLD`, `NOVIS` | any | turn one part of the room code off, to see whether it causes a fault | `=1` |
| `SVR2011_TEST_FRAME_SHOT` | `.ppm` path | a picture of the frame | `=E:\t\a.ppm` |
| `SVR2011_TEST_FRAME_SHOTS` | count, default 1 | that many frames, in files `_0`, `_1` and so on | `=640` |
| `SVR2011_TEST_FRAME_SHOT_AT` | match frame, default 600 | when the pictures start | `=1500` |
| `SVR2011_TEST_FRAME_SHOT_EVERY` | match frames | the distance between them | `=30` |
| `SVR2011_TEST_SCENE` | file | a held scene: `shot`, `wait`, `set`, `gpu` lines | `=E:\t\scene.txt` |
| `SVR2011_TEST_SOUND_LOG`, `SVR2011_TEST_MUSIC_LOG` | 1 | log sound and music events | `=1` |
| `SVR2011_TEST_BANK_COPY` | 1 | logs each motion bank the match copies | `=1` |
| `SVR2011_TEST_HEAP_LOG` | 1, or a heap number 2 to 53 | lists the heaps; a number also logs that heap's allocations | `=1` |
| `SVR2011_INPUT_FILE` | file | the scripted controller | `=E:\t\input.txt` |
| `SVR2011_AFFINITY` | hex mask | which processor cores the game uses | `=FF00` |

The steps of the scripted controller are listed in `src/script_input.h`. The ones a room test needs: `press Y 120`, `stick L <x> <y> <ms>`, `wait <ms>`, `route main`, `menu <LABEL>`, `until <log text>`, `pressuntil A <log text>`. In these rooms stick right is world -x and stick up is world -z.

### 4. What is data and what is still hard-coded

Data already:

- which mod, room, row and start places to test;
- the object tests: a text file per room, no code;
- the fixed cameras: `tests/views.txt`.

Still tied to HCTP, or to one PC:

| what | where | what it would take |
|---|---|---|
| The per-update log and most aids work only in rooms with the `hctp=` key | `src/hctp/` | switch them on for any room mod |
| `ROOFDOWN` and the values `now`, `crate`, `steam`, `props` of `ROOF` need room 30's objects | `src/hctp_room.cpp`, `src/hctp/hctp.h` | a general aid "play act N on object X" |
| `WHIP` takes one object name and always wrestler 1 | `src/hctp_room.cpp` | a list, and a choice of the man |
| `IDLE1` and `PARK1` place the man at the start of the frame, before the view is built | `src/hctp_room.cpp` | clear his input only, or place him after the update. Until then they spoil camera tests. |
| Folder paths and the work drive | `room.ps1`, `played_start.ps1`, `played.py`, `build_mods.sh` and others | settings in one file |
| The source disc's object lists | `objects.py`, `roomdata.py` | not needed for a room made from scratch |
| Rule numbers: 0x1B plus the area for one on one, 0x70 to 0x76 for more men | `room.ps1`, `played_start.ps1` | already follow from `area`; the others need a match type choice |
| Picture steps, frame rate, memory and distance scripts | not in the repo | move them into the kit |

### 5. How it fits a `.svrmod`

A `.svrmod` is a zip of the mod folder. Test files, logs and pictures do not go into it. All of this section is a proposal; none of it exists in the Mod Maker.

**A "Test this room" button.** The Mod Maker would ask for:

- the room or world, from the open project;
- the match type and the wrestlers, by pickers;
- what to test, as boxes to tick: load only, walk, doors, one object from the list, play it myself.

It would show the shots on one sheet, the flags in plain words with their place on the room's map, and the speed. "Play it myself" is the only one that may end in "works in play".

**An object test list.** One line per object the modder adds: from where, which button, what should happen. The converter knows the objects, so it can write a first list by itself.

**What can be checked before packing, without a game:**

- the start places, weapon places and door arrivals stand on a floor and inside the room;
- every object has a model, a collision, and an act that exists in the mod's animation file;
- each door leads to a room that is in the mod, and back;
- `row` is set and no installed mod uses the same one;
- the pack's size, model count and weapon count are inside the limits of sections 10 and 60.

**What needs a game:** memory with the largest wrestlers, speed, the camera, and whether a player can reach each object.

**Size.** The largest world used in the tests is a folder of about 55 MB, a single room 19 to 26 MB. No upper limit was measured. The limit that counts first is the match's memory (2.7), not the file size.

**With other mods.** Test the room alone first, then with the wrestlers, moves and arenas the modder has installed: a motion bank or model of theirs uses the same memory. A room in a row of its own does not replace the game's parking lot.

**Online.** In the released game backstage mods are off, and none is offered or checked online (`docs/BACKSTAGE_MODS.md`). No online match in one of these rooms was tested in this job, so nothing can be promised. Test aids must stay off online, because they change the match on one side only.

### 6. State

As of 23 December 2026, build 41 of this work.

| part | state |
|---|---|
| Hidden runs, per-update log, scripted controller, shots | in daily use |
| Starting a one on one from the menu row and playing it with the controller only | in daily use |
| Starting matches with three, four or six men from their menus | written, never run to a result |
| Aids: quiet opponent, parked opponent, whip, door tour | work, with the traps in 2.5 |
| Fault flags (`watch.py`, `uwatch.py`), door check, object tests | used on many builds. They miss what they do not look for, so a clean report is not proof. |
| Picture steps between builds | used; good for the camera on foot and on vehicles |
| Walking camera without the aid | being tested; no result yet |
| Speed comparison | used; not yet run for the newest mod sets |
| Memory comparison of a world with all weapons and with four or six men | prepared, not run |
| Test functions in the Mod Maker | do not exist |
| Online play in such a room | not tested |

---

# 11. Delivering the HCTP backstage as a `.svrmod`

Decision of the user, 23 Dec 2026: "It is fine to turn this into a .svrmod as it IS a MOD not part of a our git. so add that
to the plan." The converted data stays out of the git repository. The package is built from a converted mod set on disk.

This is a plan. What exists already is marked so. Words are explained in `10_rooms.md`; the package format itself is in
`docs/SVRMOD_FORMAT.md`.

### 1. How mods are packed and installed today

- A `.svrmod` is a plain zip of **one** mod folder with `manifest.txt` at its root. Packers store the files without
  compression; the readers also take deflated ones. At most 4 GB, no zip64.
- The launcher (`install_file`, `launcher/mods_tab.c`) unpacks it to `Mods\.incoming`, looks at `type=`, and swaps it in as
  `Mods\<type's folder>\<id>\`. For `type=backstage` that is `Mods\Backstage\<id>\`, and the package must hold `arena.pac`.
  Subfolders are kept. A package with the same `id` replaces the old one and keeps its on/off state.
- Android (`ModsPage.install`) does the same. It skips files whose name begins with a dot.
- Nothing can be written outside `Mods\<type>\<id>\`: a path with `..` or `:` fails the package on the PC and is skipped on
  Android.
- Weapons have a package type of their own on `main` (`type=weapon`, one weapon each), not yet on this branch.

### 2. What the converter makes, and why it does not fit as it is

Set `mods_b43`, sizes in MB:

| folder | size | |
|---|---|---|
| `hctpworld` | 56.6 | rooms 30-34 joined. Of this, room sounds and beds 38.8 |
| `hctpfountain` | 51.8 | rooms 35, 31, 30, 32 joined |
| `hctp30` ... `hctp36` | 20.7 - 28.7 each | one room each |
| `_hctp_music` | 50.7 | 16 songs, shared |
| `_hctp_weapons` | 0.9 | 14 weapons, shared |

Four problems:

1. **The two shared folders lie beside the mods.** `hctp.txt` says `music ../_hctp_music`, and the weapon loader reads
   `Mods/Backstage/_hctp_weapons`. No package can put them there.
2. **The launcher takes them for mods.** Any folder in `Mods\Backstage` is listed, so a player would see two odd entries. The
   game's list for online play (`ActiveMatchMods`, `BuildModSet` in `src/online_files.cpp`) counts them as well.
3. **Nine rows, eight places.** The game shows at most 8 backstage rows (`LoadBackstage`). With all nine installed the last by
   folder name, `hctpworld`, is the one left out.
4. **The manifests' `needs=`** says 2.3.0 on every row and package since 24 Dec (first in the set `mods_b47`). From 2.3.0 the game switches a backstage mod
   on only when `hctp=` is above 0 and `needs=` is 2.3.0 or later. Rooms from the converters of 2.1.0 - 2.1.5 stay off, and so do sets before `mods_b47`.
   The whole rule (`backstage_rows.h`): a row counts when its **own** manifest has `type=backstage`, `row=`, `hctp=` above 0 and `needs=` 2.3.0 or later,
   compared as numbers (2.10.0 is later). In a combined package that is each row's manifest; the package's own `needs=` wakes no row. A line given twice: the last one counts.
   In the combined package it stands in the package's manifest and in each row's.

### 3. The layout proposed

**Two packages, each complete in itself.**

| package | id | rooms | size, about |
|---|---|---|---|
| `HCTP Backstage.svrmod` | `hctpworld` | 30, 31, 32, 33, 34 | 108 MB |
| `HCTP Fountain Square.svrmod` | `hctpfountain` | 35, 31, 30, 32 | 103 MB |

```
manifest.txt     arena.pac     gimmick.pac     hctp.txt
vs/bstage_BG07.dds
audio/...        sounds/...
music/bgm00.mp3 ... bgm15.mp3        (the shared folder, copied in)
weapons/<folder>/weapon.pac, manifest.txt   (only the ones this mod names)
```

Why this way:

- One file, one install, one switch, one removal. No order of installing, nothing left behind.
- The launcher and Android need **no new way of installing**.
- The price is the music twice on disk when both are installed: 50 MB.

The lone rooms are not delivered. Rooms 30-35 are all inside the two worlds; together with them they would not fit the 8 rows.
Room 36 (the square without the flood) is in no world: HCTP itself offers it nowhere. In the combined package it is a row of its own (section 9). The script can pack any row.

Considered and not taken:

| other way | why not |
|---|---|
| one package for everything | a package installs one folder, and one row is one folder. The launcher would need a new type |
| music as a package of its own | it would work without a launcher change as a media pack, but the player must install two files and find out why the music is missing |
| 14 weapon packages | the same, 14 times; and those weapons would be offered in every other match |

**What the script changes on the way in** (in the package only, never in the set):

| file | change |
|---|---|
| `hctp.txt` | `music ../_hctp_music ...` becomes `music music ...` |
| `manifest.txt` | `needs=` 2.3.0 unless the command line says another; `version=` given on the command line; `made_with=` the port's tools |
| `report.json`, logs, `music.txt` | left out |

### 4. What the game must do for it

Requests. Nothing of this is changed by this plan.

**For the core (HCTP code)**

| # | request | why |
|---|---|---|
| C1 | The weapon loader also reads `weapons/<folder>/` inside every enabled `Mods/Backstage/<row>/`, with the same rules as `_hctp_weapons`. The same folder name in two rows is one weapon: the first row by name. The old place keeps working. (`LoadWeaponMods`, `src/weapon_mods.cpp`) | without it a packed row has none of its own weapons |
| C2 | The set-up screen picture from `vs/` | already in work |
| C3 | A look at `music music`: read by the code today, never run | one line of `hctp.txt` |

**For Main**

| # | request | where |
|---|---|---|
| M1 | The HCTP branch merged, and backstage mods switched on for players: `BackstageModsOff()` returns false | `src/no_mods.h` |
| M2 | The places that show them as off follow: the launcher's list, switch, tooltip and install message; the Mod Maker's Installed and Port pages; Android's Mods page | `launcher/mods_tab.c` (`removed_mod`, `install_file`), `modmaker/installed_page.cpp`, `port_page.cpp`, `ModsPage.java` |
| M3 | Decide what happens to **other** backstage mods players still have installed: M1 wakes them up too, also those without `row=`, which replace the stock backstage. A safe way: only mods with `row=`, or only with `hctp=` | `LoadBackstage`, `BackstageGimmickPacs` |
| M4 | Folders in `Mods\Backstage` without a manifest are not mods | launcher list, `ActiveMatchMods`, `BuildModSet` |
| M5 | The version for `needs=`. The launcher shows it; a game older than that ignores it | release |
| M6 | Online: with any mod switched on, online matches are off unless the server allows mods. An installed HCTP package does that too, although its rows are not offered online. Is that wanted, or should a mod whose rows are not offered be left out of the count? | `ActiveMatchMods` |

**Android.** The install works as it is. Memory, speed and the core have not been tried on a phone. The package's manifest can't
say "PC only" today.

### 5. The build script

`port/tools/hctp/pack_svrmod.py`:

```
py pack_svrmod.py <mod set folder> <output folder> [--rows hctpworld,hctpfountain] [--version 1.0] [--needs <game version>] [--no-music]
```

- Reads the set only. Can be run again; it writes to a temporary name and then replaces the package.
- Refuses an output folder inside a git working tree.
- Stops when: a file named in `hctp.txt` or the manifest is missing, a weapon has no folder, a path leads out of the mod, `row`,
  `gimmick` (4 characters) or `arena.pac` is missing, or two rows use one `gimmick`.
- Writes stored entries with fixed dates, so the same set gives the same bytes.
- Opens the finished package again and compares every file.
- Writes `PACKAGES.txt` beside the packages: names, sizes, SHA-256, the set they came from.

The output goes to `E:\SvR2011 Work\hctp\svrmod\`. Only the script is in the repository.

### 6. Order of work

1. The script (now).
2. C1, then a set after `mods_b43` with the corrected gates.
3. Install test into an empty test folder: pack, unpack by the launcher's own command line (`--mods-add <game> <file>`), compare
   with the package. No game needed.
4. One game run from the **installed package** instead of the set: weapons there, music playing, both rows, start places.
5. M1-M6, with the release that carries the HCTP code.
6. The final packages from the final set.

### 7. What is in the package that is not ours

So that whoever puts it anywhere knows:

- HCTP's models, textures, motions, room sounds and songs, converted from the disc.
- 2011's own data: `arena.pac` is the whole backstage file with one room replaced; `gimmick.pac` and the weapons are built on
  2011's files.

The user's decision covers making the package and calling it a mod instead of part of the repository. It does not say where it
is put. The script uploads nothing, and putting a package on Discovery, in a release or anywhere else is a step for the user to
decide by name. An earlier rule still stands until the user changes it: sound from the disc is **not in a release zip**. That
is why the script has `--no-music`; room sounds and beds would need the same if the rule is meant for this package too.

A way without any of that data stays open: the Mod Maker runs the converter on the player's own disc (its Port page has it
already) and installs the result.

### 8. State

| part | state |
|---|---|
| package format, installing | in use for other mods; never tried with an HCTP row |
| `music` inside a mod | read by the code, never run |
| weapons inside a mod (C1), several rows in one mod (C4, C5) | written 24 Dec (`src/backstage_rows.h`), for build 45; never run |
| the script | written. Both packages build from `mods_b43` (108.1 and 103.1 MB) and read back the same; not yet installed with the launcher, not yet in the game |
| backstage mods in a released game | off |

### 9. HCTP and SYM as one mod

Decision of the user, 24 Dec 2026: "Some weapons you already ported into HCTP mod are here and broken so lets just use the HCTP
ones since these are going to be combined into 1 mod". SYM is WWE SmackDown! Shut Your Mouth; its rooms are in `../sym_modding/`.
This section takes the place of section 3's two packages for the delivery. They stay useful for tests.
It goes into release 2.3.0 (the user, 24 Dec: "Well i want it all to go in").
**State, 24 Dec: the script is written and has built a package; the game's side is written, not built; the launcher's side (M7) is not. Nothing has been
installed or run.**

#### 9.1 The layout: one folder, several rows

```
manifest.txt                    type=backstage, id=, name=, version=, needs=, rows=hctpworld,hctpfountain,hctp36,symworld,...
rows/<row>/                     one converted row as it is today: manifest.txt, arena.pac, gimmick.pac, hctp.txt, armed_walk.ymb, stances.ymb (HCTP's rooms), vs/, audio/, sounds/
                                (hctpworld and hctpfountain also slobber.txt, from 29 Dec: Slobber Knocker's lists; not in the online value)
weapons/<folder>/               one copy of every weapon any row names
music/hctp/bgm00.mp3 ...        HCTP's 16 songs
music/sym/bgm00.mp3 ...         SYM's 6
sounds/<game>/...               sounds several rows share (SYM; HCTP's rows have none)
moves/<game>/...                optional: the victory scenes' motions and lists. The game does not read it yet
```

This is **layout 1**, settled on 24 Dec: section 9.5 has the rules in one place.

- Songs keep a folder for each game: both number theirs from `bgm00`. In a row's `hctp.txt` the line becomes
  `music ../../music/hctp ...` or `music ../../music/sym ...`.
  The rest of the line (`vol=`) stays. `music.txt` stays beside the songs: SYM's has the songs' weights (10 15 20 20 20 15), which
  the game does not use yet.
- Two paths lead out of a row's folder: `../../music/<game>` on the `music` line, and `../../sounds/<game>/<file>` on `amb`, `se` and `sound`
  lines. The script allows no other.
- `musicecho` lines name folders inside the music folder (the songs with the rooms' echo). Only the named folders are packed.
- `actsrc.txt` in a row is a converter's note and is left out.
- `rows=` gives the order in the menu. A folder in `rows/` that is not named is not used.
- There is no `arena.pac` at the root. So today's launcher and Android refuse the package with a message, and today's game
  does not see the folder. Nothing half works.
- One install, one switch, one removal. All rows are on or off together.

#### 9.2 What must not clash

| what | HCTP | SYM | together |
|---|---|---|---|
| room numbers | 30-36 | stage + 100: 120-138 | no clash |
| row folders | `hctp...` | `sym...` | no clash |
| `gimmick=` (4 characters, one row each; rows with the same `world=` share it) | `78R0`-`78R6`, `78WB`, `78WF` | `SY20`-`SY38`, `SYWB`, `SYWC`, `SYWW` | no clash |
| weapon folders | 14 `hctp_` | 7 of HCTP's (bat, can, chair, extinguisher, hammer, lid, pipe) and 11 `sym_` of its own | 25 folders. Of a folder both sets have, HCTP's is taken, whole (the user's decision). Made from SYM's disc alone the seven have the same settings and joints, but another model, so for now a SYM room's value depends on the discs a player has: open (25 Dec) |
| song files | `bgm00`-`bgm15` | `bgm00`-`bgm05` | clash, so two folders |

#### 9.3 Limits, counted

| limit | room for | used |
|---|---|---|
| weapon ids for mods (160-201) | 42, with the player's own weapon mods | 25. In a match in the package's rooms they have the places, in every other match the player's own mods have all 42 (`src/weapon_places.h`; written, not built or played yet). Builds before that share the 42: 17 are left for the player, whose own get theirs first; with more than 17 of them some room weapons get none |
| rows in the menu | 48 from the build after m4 on (2b038a0e), with other backstage mods; 24 in build 47 to m4 (written, not run) | the joined package: 7 of HCTP and 14 of SYM. It stays at 24 or fewer, so that every build with `world=` shows it whole |
| gimmick packs mounted | as many as rows | one for each row |
| one package | 4 GB | see below |

SYM's 11 are its nine foam hands, the snowball and the steel sheet. The script counts what is there; 25 is today's number, not a rule.
A plain number in `weapons=`, `load_weapons=` or `spawn` is one of 2011's own weapons (5 the table, 88 the kendo stick): it has no
folder and takes no id.

`hctp36`, "Outside Arena B (water) (HCTP)" ("Fountain Square (dry)" in the sets up to `mods_b47c`, which was wrong: this is the one with water to wade in), is in since 24 Dec. No gate leads to it, so it is a row of its own, and taking it out again changes nothing in the two worlds:
leave its name out of `rows=` and its folder out of `rows/`, and `music/hctp/echo_hall` with it.

**The release's HCTP rows (test rows made, not run).** HCTP's own menu offers six backstage places as a start, 30 to 35, for all seven hardcore
match types (`re_play_rules.md` 12.1b). So there will be one row for each, with the doors working, in place of `hctpworld` and `hctpfountain`:

| start | rooms its doors lead to |
|---|---|
| 30, 31, 32, 33 or 34 | 30, 31, 32, 33, 34 |
| 35 | 30, 31, 32, 35 |

HCTP hides Times Square until it is unlocked; here it is open, as its gate is. The five rows of the first world differ only in a few manifest
lines, the set-up picture and the weapons that lie there, so they share one world's files:

| row folder | name | starts in | files |
|---|---|---|---|
| `hctpworld` | Arena Back Entrance (HCTP) | 30 | the world: all files |
| `hctpworld31` ... `hctpworld34` | Parking Lot, Training Room, Times Square, Outside Arena A (HCTP) | 31 ... 34 | `manifest.txt` with `world=hctpworld`, and `vs/` |
| `hctpfountain` | Outside Arena B (HCTP) | 35 | a world of its own: all files |
| `hctp36` | Outside Arena B (water) (HCTP) | 36 | a room of its own: all files |

The names are HCTP's own (36's is ours). `port/tools/hctp/world_rows.py <mods folder> <2011 pac folder>` writes the four small folders from the
converted world. The game reads `world=` from build 47 on (`50_play_code.md`; written, not run): a folder's name, never a path, beside the row's
own. In a package it is `rows/<name>/`. Such a row has no `arena.pac`, `gimmick.pac` or `hctp.txt`. It has the world's `gimmick=`, and every weapon of
the world stands in its `load_weapons=`. An older build does not list it.

`sym138` (Plaza B) stays a row of its own: SYM has no gate out of it. SYM also refuses it with 3 or more men.

Ids are given for the whole game, not for a match. A match still loads only what its row names.

Size, from `mods_b45` and SYM's `mods_2`:

| part | MB |
|---|---|
| HCTP's two worlds | 118 |
| SYM's three worlds and Plaza B | 173 |
| songs, 16 and 6 | 79 |
| weapons | 1.4 |
| **together** | **about 370** |
| `hctp36` as well, with the songs' hall echo that only it uses | + 17 and + 20 |

The six packages of today are 508 MB: songs and weapons are in them several times.

#### 9.4 What it needs

| # | for | request |
|---|---|---|
| C4 | core | A mod folder with `rows=` stands for its `rows/<row>/` folders, in that order; each is read as a row is today. In both places that look for rows: `LoadBackstage` (`arena_mods.cpp`) and `BackstageGimmickPacs` (`move_packs.cpp`). They must agree on which rows count |
| C5 | core | C1 with one more place: weapons from `weapons/` at the root of such a mod |
| C6 | core | HCTP's and SYM's room code in one game. `needs=` is the first version that has both, and that loads the table's motions (rooms 128 and 133, `symworld`) |
| M7 | launcher, Android, Mod Maker | For `type=backstage` with `rows=`: ask for `rows/<row>/arena.pac` for each named row instead of `arena.pac` at the root. A row whose manifest has `world=<name>` has none: ask for `rows/<name>/arena.pac` instead. The lists show one mod |
| P1 | script | done: `port/tools/sym/pack_combined.py <HCTP set> <SYM set> <output folder>`. It uses `pack_svrmod.py`, writes this layout, checks the table in 9.2 and compares every file |

M4 (folders without a manifest) and M6 (online) of section 4 stay as they are.

The first package: 374 MB, 812 files, six rows, 25 weapons, 22 songs, from `mods_b45` and SYM's `mods_7`. SYM's newest set is `mods_8`; HCTP's next
is `mods_b47`. The release package is built from the last set of each. After a change to one of HCTP's
weapons SYM's sets need no new build: the combined package takes the folder from HCTP's set.

If C4 and M7 are not wanted, the fallback is one download with several `.svrmod` files in it. That is several installs and
several entries in the list, so not what the user asked for.

#### 9.5 Layout 1: the rules

Settled on 24 Dec 2026. A change to one of these rules means a change to the game, the launcher, Android and the Mod Maker, so it gets layout 2.

**The package's own manifest**

- `type=backstage`, `id=`, `name=`, `version=`, `needs=`, `rows=`, and `layout=1`.
- `layout=` counts in the mod's own manifest only: the one with `rows=`, or the only one of a mod with one row. In `rows/<row>/manifest.txt` it means nothing.
- No line, an empty one, a word, 0 or less: 1. Given twice: the last.
- Higher than the program knows (`kBackstageLayout`, `src/backstage_rows.h`): the launcher and Android refuse the package and say that it needs a
  newer version. The game leaves the whole mod out, with a log line.

**Rows and worlds**

- `rows=` names folders in `rows/`, in the menu's order. A name is a folder's name: with a slash, a backslash, a colon or a leading dot it is left out.
- A row has `manifest.txt`, `arena.pac`, `gimmick.pac`, `hctp.txt`, `vs/`, `audio/`, `sounds/`, and from 25 Dec `armed_walk.ymb`: how men stand and walk with
  the rooms' weapons (`hctp/hctp_armed_walk.py`). The game reads it from the weapons build on (written, not run); a room without it plays as before. Or its manifest has `world=<name>`, and it has only
  `manifest.txt` and `vs/`: all the rest comes from `rows/<name>/`.
- `world=` goes one step only, to a folder with an `arena.pac` of its own. The name follows the same rules. A row whose world isn't there is left out by the
  game, with a log line, and the package is refused at install, also when the row has an `arena.pac` of its own.
- A mod with one row can't have `world=`: its world would be another mod.
- A folder in `rows/` that `rows=` doesn't name is only data. It is neither refused nor removed.
- At most 48 rows count, all backstage mods together (`kMaxBackstageRows`, `src/backstage_rows.h`, the build after m4; 24 from build 47 to m4). More are left out, with a log line.

**What an installer looks for**

- The manifest with `rows=`, `layout=` not above what it knows, and for each named row its `manifest.txt` and an `arena.pac`: its own, or its world's.
- It copies everything else as it is. `weapons/`, `music/`, `sounds/` and `moves/` are optional: a package without one of them is not refused.

**What must be different**

- `gimmick=` is different for every `gimmick.pac`. Rows of one world share the world's. When two mods have the same code, the first by folder name
  counts and the other row is left out, with a log line. So is a row whose `gimmick=` isn't exactly 4 characters (a space at the end counts) or
  has no `gimmick.pac`. A row without the line stays.
  Codes that start with `78`, `SY` or `SR` are taken (2011, HCTP, SYM).
- Room numbers (`hctp=`, `room`): 30-39 HCTP, 100-199 SYM, 200 and up for rooms players make. Two mods may have the same number: the game
  goes by the folder and the number together [read in the code]. Rows from 200 up are in the submenu MORE ROOMS, unless the manifest has `menu=`. Inside one world each number is there once.

**What doesn't change the layout**

- Lines the game doesn't know, in `manifest.txt` and `hctp.txt`, are skipped, and so are files nobody names. A room made with a newer
  Mod Maker still loads, without what is new in it. A known line with bad values is left out too, in most cases with a log line.
- What a row needs from the game is said by its own `needs=`, not by the layout.

### 10. The package is made from the discs

**Changed on 25 Dec 2026 (the user's decision): only mod makers need the discs.** They turn the rooms and weapons into a `.svrmod`, and players install that. So a
package must hold everything it needs: section 11. The release's package is one joined mod with both games' rooms, made from both discs (the user, the same day). "The player" in this section is now the person who makes the package.


Decided 24 Dec 2026: in 2.3.0 there is no ready-made package anywhere. The Mod Maker makes the mod from the player's own disc images and their own SvR 2011
files. Its page runs `tools/backstage_discs.py` (`docs/BACKSTAGE_DISCS.md`): it calls each game's converter, joins the sets with `tools/hctp/pack_combined.py` and
puts the mod in the place of the installed one. 
#### 10.1 One game's converter

```
py tools/hctp/convert.py <disc image> <2011 game folder> <set folder> --work <folder> [--check]
```

`tools/sym/convert.py` has the same form.

- The set folder is what `Mods/Backstage` would hold: a folder for each row of the release and the folders they share. HCTP: `hctpworld`, `hctpworld31` to
  `hctpworld34`, `hctpfountain`, `hctp36`, `_hctp_music`, `_hctp_weapons`.
- `--check` looks whether everything is there that the conversion needs, on the disc, in the 2011 folder and of the tools. It writes nothing.
- stdout has one JSON object: `ok`, `game`, `serial`, `state`, `warnings`, `rows`, or `ok` false and `error`. `error` and `warnings` are sentences for the player.
- stderr has `progress <0-100> <text>`, never going back, and the log. Exit codes: 0 done, 2 something is missing or wrong and nothing was written, 3 failed.
- It can be ended at any time, together with the programs it started. The same command goes on behind the last world or room it finished. Whoever calls it
  empties both folders when the disc, the 2011 files or the tools have changed.
- No setting has to be made: without any `HCTP_...` variable it makes the rooms of the release. `convert.py` ignores those variables.

#### 10.2 Which discs

- **The original of a disc we have converted** (HCTP: PAL, SLES_520.36) is recognised by the size and SHA-256 of every file the conversion reads.
- **A modded disc, or another release:** all the conversion goes by is looked up on the disc: the numbers of rooms, models, objects, move points, acts,
  sounds and weapons, and whether the songs can be played (35 checks, `hctp/disc_shape.py`). When they are as on the original, the rooms are made, and the
  player reads one of:
  - "This disc differs from the original (a modded or untried version)."
  - "This version of the disc hasn't been tried by us yet."
- **When a check fails**, nothing is written: "This disc isn't an original copy, or it's damaged (disc id ...). Not as expected: ...", or for another release "This
  version of the disc is different from the one we have tried (disc id ...). Not as expected: ...".
- **A part that can't be read:** "The disc image is damaged: a part of it can't be read (disc id ...)."
- **Any other game** is refused, with the disc id.
- Changed wrestlers don't matter. Other songs in the game's list are taken as they are: the rooms play the songs of the player's disc.
- HCTP's converter reads nothing from the program on the disc. Times and speeds are the PAL game's, whatever disc is used.

#### 10.3 What it needs

Python 3 with numpy and Pillow, and ffmpeg: the launcher's Setup page gets them. `svrmod.exe` and vgmstream come with the Mod Maker. Everything that is missing is
named in one message. Other versions of these programs can give sounds and textures with other bytes, but of the same size and format; models, collision,
motions and `hctp.txt` are the same. Seen on 24 Dec with Python 3.12, numpy 2.5.2 and Pillow 12.3.0 against 3.11, 1.26.4 and 13.0.0: 487 of 493 files the same, in the other six
only pictures, a few hundred bytes each. All 60 parts of `match.txt` were equal.

Measured there for Here Comes the Pain alone, on four cores with other programs running: 11 and 14 minutes, up to 500 MB on the disk while it works, 219 MB finished, 1.5 GB of memory.

#### 10.4 The player's own SvR 2011 files

Parts of the rooms are made from the player's own game, so the rooms depend on that copy too. Read are, and only read:

| file | what of it | SHA-256 of the copy we use |
|---|---|---|
| `pac/bg/bg78.pac` | the backstage area the rooms are built into | `f298da11cd019a5648e72448d1e5f4991f7c38a934acae4f3dc6339223ef82af` |
| `pac/gm.pac` | the objects and effects of area 78 (`78PK`), the form of one effect's pictures (`78HW`) | `c379483af8cc077e57700060265a80bf83cf8bd7a1f7becc0447690ebb267424` |
| `pac/m.pac` | the moves with a weapon (`MOT/WE00` and `MOT/WEPB`), the types in `BUILT` (since 26 Dec all seven: 15, 3, 33, 2, 5, 37, 16); the form of 2011's own walk with a weapon (`MOT/BM03`, item 7) | `e643448d3cf9515fa562838e55ddfcd3c68a12219885833a9aa6313ab498ea84` |
| `pac/bg/bgEtc.pac` | the stock weapons ours are based on (`STG/WPON`) | `35bcf76b9dc2f4ecce0ebd193b1e7660b79514347efb427661865f252fd78395` |
| `pac/menu/MatchHD.pac` | the frame of the menu's pictures: decides nothing, not checked | `93f6173737cb9891b98d09356caf51dd4e075ca4e077c9beb09cc82a8c0a63f0` |

- `hctp/own_2011.py` compares only the entries that are read, without their pictures. A file with other changes in it is no difference.
- Entries that differ: the rooms are made, and the player reads "Your SvR 2011 files differ from the ones we have tried: ... Online the rooms only work with
  players whose files are the same." Entries that can't be read: refused, nothing is written.
- Tried: the copy the port was made with, and the European PS3 disc (BLES01045): the four parts are the same in both (compared before `MOT/WEPB` and `MOT/BM03` were added on 25 Dec; these two not yet). No American or Asian copy was here to try.
- The list is complete: a whole run was made to write down every file of the 2011 game it opened.
- Mods in the `Mods` folder don't change these files, so they don't matter.

#### 10.5 What two players must have in common (`match.txt`)

`match.txt` lies beside the package's `manifest.txt`. `pack_combined.py` writes it, `hctp/match_file.py` has its form. It has one value for each row, over all that decides a
match starting there: collision, objects, motions, `armed_walk.ymb`, `stances.ymb`, weapons, manifests and the lines of `hctp.txt` that steer play, the cameras' too. Pictures, lights, effects, sounds and
music are left out. With the value stand the converter's content step, a stamp of the PS2 disc and one of the 2011 files, to say why two players' rooms differ.

**The content step** (`CONTENT` in `match_file.py`) goes up by one when a converter change alters a deciding part of a released room. Players with the older and the newer
rooms can't meet in them until both have made them again.

**Same on every PC?** numpy's matrix maths and Windows' sine and cosine give another last digit on another processor. On 24 Dec a whole run was made as on an older one
(`OPENBLAS_CORETYPE=Nehalem`, numpy's newer instructions switched off, `_set_FMA3_enable(0)`), in another folder: all 493 files came out the same, byte for byte. That is one pretended
processor, not a proof for all of them. A real second PC was not tried.

`py hctp/match_file.py <package> <another package>` names the parts two packages differ in.

- The game works the value out itself (`src/hctp/match_value.h`, not in a build yet) and compares it with `match.txt`. If they differ, the room counts as changed and is not offered
  online. So nothing under `rows/` or `weapons/` may be changed after `match.txt` was made.
- The recipe and its lists (`LOOKS`, `NAMES`, the `..._part` functions) stand twice, in `match_file.py` and in `match_value.h`: a change in one is a change in the other.
- When two installed mods have a weapon folder of the same name, each room plays with its own mod's (`SetOfRow`, `src/weapon_places.h`), and
  its value is made from those too. (Put right on 25 Dec, f2063c49: before, the value took the first folder of that name of all mods. Tried outside the game.)

#### 10.6 Joining the sets

`pack_combined.py` takes one game's set or both. A weapon folder both games have (the chair, the bat) is HCTP's, as a whole. A sound that several
rooms of a game use (`amb`, `se` and `sound` lines, the backgrounds above all) lies once in `sounds/<game>/`, and those lines name it as
`../../sounds/<game>/<file>`. The value online stays the same: sounds and these lines are not in it. They stay `.wav`: the game loops only that without a gap.
Without `--rows` the package has every room of the sets: the release's 21 rows, HCTP's 7 and SYM's 14, and any other room folder after them. It stops when a
row has no folder, and when a folder has no row, as nobody could choose that room; the same check runs for the Mod Maker's page. SYM's three world folders need
none: another row stands for the room each begins in. With `--rows` a part is enough, and what is left out is said.
Measured on the first joined set (7 + 4 rows): 889 files and 361 MB packed before, 477 and 296 after, all values equal; not in a game yet.

### 11. What a set needs outside its room folders

A `.svrmod` in layout 1 holds all of it. Nothing is read from another mod, from a folder beside the game's program or from a disc [read in the code, 25 Dec].

#### 11.1 The list

| what | in the converter's set | in the package | who names it, where the game looks |
|---|---|---|---|
| songs, `music.txt` | `_hctp_music/bgm00.mp3` to `bgm15.mp3` (SYM: `_sym_music`, 6) | `music/hctp/`, `music/sym/` | the `music` line of `hctp.txt`, a path from the row's folder. The packer rewrites it |
| songs with the rooms' echo | `_hctp_music/echo_studio/` (rooms 30-35), `echo_hall/` (room 36 only) | `music/hctp/echo_studio/`, `echo_hall/` | `musicecho` lines: a folder inside the music folder, the same song names. SYM has none |
| weapons | `_hctp_weapons/<folder>/weapon.pac`, `manifest.txt` (HCTP 14) | `weapons/<folder>/` | `weapons=`, `load_weapons=`, `weapon` and `spawn` lines, by folder name. The game takes the nearest `weapons/` up from the row's data: the package's own |
| the world of `hctpworld31` to `34` | `hctpworld/` | `rows/hctpworld/` | `world=hctpworld`: a folder beside the row's. The four can't be delivered without it |
| the value for online | `made_from.txt` | `match.txt`, `manifest.txt` | at the package's root, made by the packer |

A weapon's folder name must stay as it is: the rooms name it, and the game's code asks for `hctp_hubcap`.

#### 11.2 What lies inside the room folders already

| what | where |
|---|---|
| the weapons' own motions, and every room, bike and cart motion | in the motion bank of the row's `gimmick.pac`. No file of their own |
| HCTP's standing and walking with a weapon (new, for the weapons build) | `armed_walk.ymb` beside `gimmick.pac`: `hctpworld`, `hctpfountain`, `hctp36`; one for each of SYM's file sets too (planned) |
| the men's own stances (new, with the one remaking; written, not run in a game) | `stances.ymb` beside `gimmick.pac`, HCTP's rooms only: `hctpworld`, `hctpfountain`, `hctp36`. Made by `hctp/hctp_stances.py` from the maker's own 2011 game, not from a disc. A room without it plays as before |
| data of thrown weapons (`weapon_slots`, `weapon_spheres`) and `whipdir` (new) | lines of `hctp.txt` |
| effects and their pictures | in `gimmick.pac` |
| sounds of the room, water, crowd | `sounds/`, `audio/` of the row. SYM may share some in `sounds/sym/` |
| the set-up picture | `vs/` |
| carts, bike, forklift | objects in `gimmick.pac`, named by `prop` lines: not weapon folders |

`mods_b49` does not have the lines marked new, nor `armed_walk.ymb`. They come with the one remaking of all sets. `moves/` stays optional and is not read yet.

#### 11.3 A set for SYM alone, and both games installed

- SYM's rooms name seven of HCTP's weapon folders: `hctp_bat`, `hctp_can`, `hctp_chair`, `hctp_extinguisher`, `hctp_hammer`, `hctp_lid`, `hctp_pipe`. A SYM package must
  hold all seven in its own `weapons/`, each folder whole (`weapon.pac` and `manifest.txt`), beside its 11 `sym_` ones. `hctp_cart` and the other six of HCTP's are not
  needed: no SYM row names them. SYM's cart is an object of its `gimmick.pac`.
- The seven are HCTP's (the user's decision), so SYM's rooms are made with both discs: the Mod Maker refuses SYM's disc without HCTP's. SYM's converter gets the HCTP set by
  `--hctp <set>` and takes its weapons and cart motions. Called by hand without it, it makes its own seven, named `sym_chair`, `sym_bat` and so on (bfc5e84e).
- A number in `weapons=` or `load_weapons=` (5, 88) is one of 2011's own weapons, not a folder.
- Two separate packages, both installed: each brings its own songs and weapons, under the same folder names, and may have other content in them. No clash in play: each
  room uses its own package's, in play and for its value online (10.5). The weapon places (160-201) are given out for the match, not for the game.
- The same rows in two packages (one with both games, one with HCTP alone): the same `gimmick=`, so the first by folder name counts and the other's rows are left out.
- Two people who make a package from the same discs and the same 2011 files get the same values. Players who install the same file have the same rooms anyway.

- **Hit areas go with the model, and by room.** `weapon_spheres <folder> ...` in `hctp.txt` is measured on the weapon's model as built, so SYM's rows need it for HCTP's
  models. The game keeps the lines by room: each room's section of a world needs them. **Open, 25 Dec:** HCTP's converter writes them once, at the end of the file, so
  only a world's last room has them. No set has the lines yet.

#### 11.4 What a package has in it

Models, pictures, sounds and songs from the PS2 discs, and parts of 2011's own files (`bg78.pac`, `gm.pac`, `m.pac`, `bgEtc.pac`). That is why it is never in the
repository or in a release's zip.
