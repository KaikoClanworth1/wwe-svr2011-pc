# Effects: water, steam, smoke, glass, explosions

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

## 1. What it adds

- Effects of its own in a backstage area: fountain jets, shower water and steam, steam jets from valves, exhaust, car smoke,
  breaking glass, dust, sand, wall debris, an explosion.
- Their own pictures and their own numbers: births, life, speed, spread, gravity, size, fading.
- Effects that always run, effects an object starts when something happens to it, and effects that follow a moving object.
- A short darkening of the picture (the generator's lights-out).

The game already had all the parts. New are a mod's own pack, the writer for scripts, and the lines that place effects.

## 2. How it was done

### 2.1 2011's effect system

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

### 2.2 The PRTC script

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

### 2.3 HCTP's side

A row of its table (96 bytes, `GM.PAC`, group `GMMC_GOBJ`, entry 101) says: type, blend, most alive, tries and chance per
update, life, speed, steady drift, size, growth, spin, fade, gravity, length. Its texture is in the room's own texture bank.
Placed effects are in the room's list of objects, with a row number under 100.

### 2.4 The conversion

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

### 2.5 The core's side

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

### 2.6 Traps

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

## 3. What is in the mod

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

## 4. What is data and what is still hard-coded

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

## 5. How it fits a `.svrmod`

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

## 6. State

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
