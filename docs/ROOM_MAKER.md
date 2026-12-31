# Room Maker: your own backstage, room by room

Mod Maker -> Arena -> **Room Maker**. No 3D program, no other game's disc and no text files needed.

1. Pick a start: *One room*, *Two rooms with a door* or *Backstage tour (four rooms)*. The match starts in the first room.
2. The room is shown in 3D, live, with its effects moving. Drag the empty room to look round it, wheel to go closer.
   *Floor plan* shows it from above; everything below works on both.
3. **Drag things in** from the strip underneath (or click them): the game's own backstage objects, ready-made ones, weapons,
   effects, doors, *My models*. Drag to move; the yellow handles turn, lift and size. Steps of 25 cm and 15 degrees; hold Alt
   for any. Del deletes, Ctrl+D copies, Ctrl+Z / Ctrl+Y undo and redo.
4. **Click a wall** for a door and say where it leads: both sides are made at once. Double-click a door to go through it.
5. Set the room: size, floor and walls (ten built-in looks, or your own picture), light, a sound that plays on, songs.
6. *Save as mod* (one .svrmod) or *Install*.

## Your own objects
FBX and OBJ straight from Explorer. `.blend .glb .gltf .stl .ply .usd .abc` go through the Blender on the PC, unseen, its scripts off
(`room_import.cpp`; the FBX is kept in `Mods\.convert\rooms`). A file saved in centimetres or millimetres is brought to a sensible
size, stands on its lowest point and keeps its pictures (up to 512 x 512). *Tip it over* for a model that lies on its side.

What people bump into (`hit=`): `auto` the outline of what it has between shin and head height, up to 12 corners; `box`;
`exact` its own upright faces, 600 at most; `none`. Nobody gets on top of anything. `builtin:block` is an invisible wall.

## Objects that react
*When someone hits it* (`does=`): `break`, `tip` (over one of its sides, away from the one who hit it, or along a wall that is behind it) or `drop` (to the floor).
Such an object is not part of the stage: it is a model of its own in gimmick.pac (object 1000 up, record 100 up, the room's light
baked in where it stands), with a `prop` and a `thing` line in hctp.txt and collision pieces of its own (attribute 0xA0 up). Strikes,
running strikes, weapons and thrown men count as hits, a man's own run does not. At most 40 in a room, 140 models in all with the
broken ones. **Not seen in the game yet.** The game side is `src/hctp/things.cpp`; a core without it leaves the object standing.

## A room modelled by you
*Own 3D room* takes one FBX or OBJ of the whole room. Metres (FBX units are read), the middle of the floor at 0,0,0, the
floor flat at height 0, the side toward the camera open. Materials' pictures lie beside the file. *Use the model's own
walls* makes its upright faces solid; the four outer walls (Width x Depth) always are.

## Limits
Up to 10 rooms (more than 5 has not been played), 8 x 8 to 60 x 32 metres, doors 2 metres apart, 32 weapons lying about, 100 effects,
16 songs (MP3), seven backstage rows for each match type (converted rooms count too), arena.pac 17 MB (pictures are made smaller to fit). Floors are flat; raised floors and stairs are not
made yet.

## Playing them
The game needs the room core (src/hctp) and backstage mods switched on (`BackstageModsOff`, src/no_mods.h).

## What is in the .svrmod
| File | |
| --- | --- |
| manifest.txt | type=backstage with `row=`, `gimmick=`, `hctp=200` (first room), `box=`, 15 `start=` places, weapons |
| arena.pac | the player's bg78 as a shell: rooms are models 20k (solid) and 20k+19 (see-through) |
| gimmick.pac | gm.pac's 78PK without its cars and hot spots; its effect pack with yours added (ids from 100); the wrestlers' common motions kept |
| hctp.txt | `fx` (effects, always on), `prop` / `thing` / `se` (objects that react) and `room` / `name` / `cam` / `light` / `amb` / `spawn` / `door` lines, rooms 200 up |
| audio/, music/ | loops and songs |
| rooms.txt | the Room Maker's own text, so the mod opens again |
| rooms/ | your own pictures as new PNGs, your own 3D models as plain OBJs (shape, colours, pictures; nothing else of the file) |

A door is written with act 0 (no walk-out motion): whoever walks into it goes straight through.

## Without the window
    svrmod room-template <0-2> rooms.txt
    svrmod room-build rooms.txt "<game>\pac" out.svrmod
    py port/tools/dev/room_check.py <unpacked mod> "<game>\pac"      (reads it back with other code)

rooms.txt has the sections [world], [room] ([object], [weapon], [sound], [effect] belong to the room above them) and [door]
(`from=<room>,<back|right|front|left>,<metres along the wall>`, `to=` the same). `svrmod room-template 2` writes a full example.

An [object] has `file=` (a path, `builtin:crate` or `game:78GL:1028`: package and model number in the player's gm.pac; the list is
in `svrfmt/room_model.cpp`), `x y z turn scale wide high deep tip hit picture`. One that reacts has `does=break|tip|drop hits= vanish=0|1 broken=<as file> leaves=<weapon> sound=<wav, mp3>`. The older `solid=1/0` still reads as `hit=box/none`.
