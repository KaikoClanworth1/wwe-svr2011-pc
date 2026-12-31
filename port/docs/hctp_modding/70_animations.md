# Animations from another game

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

## 1. What it adds

SvR 2011 can only play the motions in its own files. This adds motions from another game to a backstage room: climbing, being
shut into a crate, riding, being thrown into a locker, a stack of boxes collapsing, a door opening. The motion goes in with
its movement, its timing and the events both games share. No stock motion is replaced.

## 2. How it was done

### Why HCTP was easy

Both games use the same engine, a few years apart [C]: the same 21 body bones in the same order, the same angles, units and rest
pose, the same event numbers. **No retargeting is needed**; values are copied into wider fields. Converted poses match the
original exactly on every frame tested.

Another game of the same family (the SmackDown vs. Raw series) will be close to this. A game with another skeleton needs a
real retarget first (see `w13_retarget.py`, `finger_retarget.py` and `rig_maps.py` for the port's other tools).

The bones, in order: root, koshi (hips), mune (chest), kubi (neck), atama (head), then left and right sakotsu (collar), ninoude
(upper arm), kote (forearm), te (hand), then left and right momo (thigh), sune (shin), ashi (foot), tsumasaki (toes). Fingers and face are not in the body
motion.

### The two bank formats

| | HCTP | SvR 2011 |
|---|---|---|
| byte order | little | little inside the bank |
| header | none | `YMKs`, 16 bytes (the copy inside a gimmick package can lack it) |
| start | 256 bytes: the size of each event | the same |
| index | count, then 16 bytes per entry | count, then 16 bytes per entry, sorted |
| an entry | number (16 bits), variant x, track y, offset, length in frames | the same fields |
| long records | size in 1 byte | size in 2 bytes |

Tracks (y): 0 the man, 1 the partner or an object, 2 and up more objects, 10-12 and 30-32 single values, 50 and up cameras.

### Pose records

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

### Timing

- A motion has **30 frames a second**; the match runs 60 updates a second. One motion frame = two updates.
- A man's motion clock (+24) counts updates. "At frame 40" in the data is 80 on that clock.
- A pose record says how many frames the way to it takes.
- HCTP also uses two updates per motion frame. The PAL version we read runs 50 updates a second, so 25 motion frames a second there.
  Both the motions and the numbers per update in its **code** (speeds, gravity, waits) are used unchanged at 60. They stay in step
  with each other, and everything runs a fifth faster than on a PAL console.
- The clock runs on past a motion's end.

### Movement

The root carries the man. While a motion plays, his body moves away from his place; **when the next act starts, the game puts his place where his body
is**. That means:

- write his place into the motion root before starting an act, or it starts where he was last put;
- the next act's first frame may blend from the old root and drag him; take it at once where needed;
- a motion that travels can end past a wall, so test the way he went;
- a room act that belongs to an object (a crate, a door) is made for the object's place and turn: put the man there, not where he
  stands.

A wrestler at yaw 0 faces -z; his facing is (-sin yaw, -cos yaw) [C].

### Events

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

### Objects

An object's motion drives nodes named `root`, `bone01`, `bone02` ... The game finds them **by name** in the model [C]. So:

- a model that moves in parts must keep these nodes, and each mesh must hang on its node;
- a model without them can only move as a whole;
- parents should come before children in the model's node list.

An object in a pair act has its own track in that act (y 1 when there is one man, y 2 when there are two).

### Tools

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

### Traps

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

## 3. What is in the mod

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

## 4. What is data and what is still hard-coded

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

## 5. How it fits a `.svrmod`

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

## 6. State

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

### A foam hand's own stand (SYM's rooms) - written 27 Dec, not played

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
