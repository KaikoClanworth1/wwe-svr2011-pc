# 60. Weapons with their own animations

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

## 1. What it adds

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

## 2. How it was done

### 2.1 Both games keep weapons the same way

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

### 2.2 HCTP class to 2011 type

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

### 2.3 The set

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

### 2.4 The tools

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

### 2.5 The weapon mod itself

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

### 2.6 Game side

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

### 2.7 Traps met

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

## 3. What is in the mod

### 3.1 A weapon mod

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

### 3.2 In the room mod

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

## 4. Data and hard-coded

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

## 5. How it fits a `.svrmod`

### 5.1 Two packages

- **A weapon** is already a mod type: a zip of the folder in 3.1, installed to `Mods/Weapons/<folder>/`.
- **A set** has no package of its own today. It lives inside a room mod's `gimmick.pac`. A room `.svrmod` made by the
  HCTP build therefore already contains it, together with 2011's base keys. **That is why such a room mod is built on
  the player's PC and not shared as a file.**

For modders, a set would best travel with the weapon: the weapon's folder gains its converted motions (one file per
act and track, or one small bank) and a `motions.txt` naming the base type. The launcher merges base and own keys into
a bank at install, on the player's PC. This is the WWE 2K24 design (`docs/K24_WEAPON_MOTION_DESIGN.md` on branch
`wwe2k24`); it is not written. The room rule here uses the same key scheme and can be folded into it.

### 5.2 What the Mod Maker would ask for

- Model and textures (it has this for weapon mods).
- `like=`: a picker of stock weapons, showing each one's type, weight, damage, hits to break and whether a backstage
  match loads its motions.
- Damage 0-10, hits to break (0 = never), sounds (picker), pool.
- For own animations: the base type; per act the man's, victim's and weapon's track from a source; a preview of the
  weapon in the hand for the hold (15020) and each strike; the hit window on a timeline (see `71_weapon_tracks.md`).
- For a room: places at the bell (drag on the floor plan), places per object, weapons put down on a first visit.

### 5.3 What it can check before packing

- Every converted key reads back with 2011's record reader (`hctp_weapon_motions.py check` does this).
- The base bank and the target bank have the same event-size table (the converter refuses otherwise).
- No act has tracks from both layers (`list` prints them). A mixed act would play one game's man with the other's
  weapon.
- Every strike's weapon track has a hit-on and a hit-off event, in that order.
- Every weapon named in `weapons=`, `weapon` and `spawn` lines is in `load_weapons=` or placed at the bell, and exists
  as a weapon mod with `pool=backstage`.
- The model is in the right frame: the source's own for a set, the `like=` weapon's otherwise.
- `weapons=` has at most 32 places.

### 5.4 Limits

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

### 5.5 Other mods and online play

- A set is only searched in its own room, so other arenas and other mods' weapons are untouched.
- Inside the room, a player's weapon mod with `like=` of a type that has a set plays the set (4, second row).
- Online: a weapon mod is matched between two games by folder, pack hash and `like=`; on main the finished settings
  record is hashed too, so `damage=` and `break_hits=` must agree. A set changes act lengths and hit windows, so both
  games need the same room bank. Since the bank contains each player's own base, two players' banks are equal only if
  their game data is. Not checked by any code yet. HCTP rooms are not offered online today.

## 6. State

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
