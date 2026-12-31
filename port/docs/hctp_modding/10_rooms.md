# Rooms: models, collision, light, objects, start places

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

## 1. What it adds

- Backstage areas with their own floors, walls, upper levels and light, not limited to the shape of a 2011 room.
- Collision that holds from both sides of thin walls (fences, a cage, partitions), and walls that can start a climb.
- Objects standing in the room that the game code can move, break, hide and make see-through.
- One light per room on the wrestlers, and the source game's own light on the walls.
- Start places for 2, 3, 4 and 6 people.
- Several rooms in one mod, joined by doors (a **world**; the doors are in section 40).
- A picture of the room behind the match set-up screen.

## 2. How it was done

### 2.1 The converter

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

### 2.2 Room models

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

### 2.3 Light on the room

HCTP lights every wall point with three lights and an ambient colour that never move. The converter does that sum itself and
stores the result in the vertex colours (`hctp_light.bake`). 2011 then only has to multiply:

- 2011 draws a stage model as texture x vertex colour x (fill + lights) + shine, with light set 100 of stage entry 30000.
- `hctp_light.flat_bank` makes set 100 a flat fill of 2.0 with black lights, and the converted models have no shine.

The light values are read from the player's disc, never kept in the converter. `HCTP_LIGHT=0` builds without this.

### 2.3b Moving looks: scrolling, light pools, flashes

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

### 2.3d Joints with a turn of their own

A joint (node) can stand turned in the model itself, before any motion. In a 2011 model file that turn is three numbers at **+32, +36
and +40** of the node; +28 is 0 in every stock model checked (1103 nodes). The converter wrote them 4 bytes early until 23 Dec.

- Of HCTP's moving room objects only one has such a joint: the drum cans, model 1339 in room 31, turned 90 degrees about x. At rest nothing
  showed. When the cans were hit they turned about wrong points, and some sank through the floor. Fixed in `hctp2jboy.turn`; not
  seen in the game yet. The other turned nodes are single model nodes the converter leaves out, or models that never move.
- Motion key 0x7A carries a root place too. Acts with one: 27 (room 30), 34, 36, 37, 86 and 96 (room 31), 21 (room 35). The motion
  converter has always kept it. Only the checking tool `mot/objpose.py` left it out; nothing in a mod was made from that. Fixed.

### 2.3c What stands behind the doors

HCTP has a small piece behind every way out (a corridor, a street, a skyline). Those models carry the letter `w`: shown by moving
cameras only. In a world they become **one model of their own, number 15** of the room, letters `n w`.

- 2011 leaves it out in play. The game code shows it while a door scene runs, by the line `behind <model>` (`20 x room + 15`).
  An older game ignores the line, so nothing changes there.
- Nothing of it goes into the see-through layer 19, which is always drawn. Soft textures get a copy `<name>_bh`: solid, or cut out.
- The converter's table is `BEHIND` in `hctp_fake56.py`. Written, checked offline, not yet seen in the game.

### 2.4 Light on the wrestlers

`src/hctp/light.cpp`. Each wrestler has his own copy of a light set. After the game fills it (hook `sub_82194BF0`) and once
an update (`LightMen`), the core writes the room's `light` line over it. Colours are multiplied by 2.0 (`kMenLight`; a guess
set by eye). The strongest light goes into slot 3, because 2011 draws a bright edge for lights 0-2 that stand behind a man.

### 2.5 Collision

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

### 2.6 Objects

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

### 2.6b HCTP's reactions to a hit in the motion bank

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

### 2.7 The core's side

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

### 2.8 The set-up screen picture

`vs_picture.py` draws the start room itself, from the finished `arena.pac` and `gimmick.pac`: a small software renderer, no
game needed. Objects stand in their rest pose; what the core hides at the start is left out; no wrestlers. The picture is made
dark enough to read text on. 2011's seven backstage pictures have the same pillars at both edges; the tool finds them as the
part all seven share, in the player's own `MatchHD.pac`, and keeps them.

```
py vs_picture.py <mod folder> <2011 pac folder> <room> [out.png]
```

If it fails, the build goes on with a warning and without the picture.

## 3. What is in the mod

### 3.1 Files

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

### 3.2 `manifest.txt`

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

### 3.3 `hctp.txt`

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

## 4. What is data and what is still hard-coded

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

## 5. How it fits a `.svrmod`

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

## 6. State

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
