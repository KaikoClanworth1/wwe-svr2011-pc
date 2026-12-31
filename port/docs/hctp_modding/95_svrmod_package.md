# Delivering the HCTP backstage as a `.svrmod`

Decision of the user, 23 Dec 2026: "It is fine to turn this into a .svrmod as it IS a MOD not part of a our git. so add that
to the plan." The converted data stays out of the git repository. The package is built from a converted mod set on disk.

This is a plan. What exists already is marked so. Words are explained in `10_rooms.md`; the package format itself is in
`docs/SVRMOD_FORMAT.md`.

## 1. How mods are packed and installed today

- A `.svrmod` is a plain zip of **one** mod folder with `manifest.txt` at its root. Packers store the files without
  compression; the readers also take deflated ones. At most 4 GB, no zip64.
- The launcher (`install_file`, `launcher/mods_tab.c`) unpacks it to `Mods\.incoming`, looks at `type=`, and swaps it in as
  `Mods\<type's folder>\<id>\`. For `type=backstage` that is `Mods\Backstage\<id>\`, and the package must hold `arena.pac`.
  Subfolders are kept. A package with the same `id` replaces the old one and keeps its on/off state.
- Android (`ModsPage.install`) does the same. It skips files whose name begins with a dot.
- Nothing can be written outside `Mods\<type>\<id>\`: a path with `..` or `:` fails the package on the PC and is skipped on
  Android.
- Weapons have a package type of their own on `main` (`type=weapon`, one weapon each), not yet on this branch.

## 2. What the converter makes, and why it does not fit as it is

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

## 3. The layout proposed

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

## 4. What the game must do for it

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

## 5. The build script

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

## 6. Order of work

1. The script (now).
2. C1, then a set after `mods_b43` with the corrected gates.
3. Install test into an empty test folder: pack, unpack by the launcher's own command line (`--mods-add <game> <file>`), compare
   with the package. No game needed.
4. One game run from the **installed package** instead of the set: weapons there, music playing, both rows, start places.
5. M1-M6, with the release that carries the HCTP code.
6. The final packages from the final set.

## 7. What is in the package that is not ours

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

## 8. State

| part | state |
|---|---|
| package format, installing | in use for other mods; never tried with an HCTP row |
| `music` inside a mod | read by the code, never run |
| weapons inside a mod (C1), several rows in one mod (C4, C5) | written 24 Dec (`src/backstage_rows.h`), for build 45; never run |
| the script | written. Both packages build from `mods_b43` (108.1 and 103.1 MB) and read back the same; not yet installed with the launcher, not yet in the game |
| backstage mods in a released game | off |

## 9. HCTP and SYM as one mod

Decision of the user, 24 Dec 2026: "Some weapons you already ported into HCTP mod are here and broken so lets just use the HCTP
ones since these are going to be combined into 1 mod". SYM is WWE SmackDown! Shut Your Mouth; its rooms are in `../sym_modding/`.
This section takes the place of section 3's two packages for the delivery. They stay useful for tests.
It goes into release 2.3.0 (the user, 24 Dec: "Well i want it all to go in").
**State, 24 Dec: the script is written and has built a package; the game's side is written, not built; the launcher's side (M7) is not. Nothing has been
installed or run.**

### 9.1 The layout: one folder, several rows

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

### 9.2 What must not clash

| what | HCTP | SYM | together |
|---|---|---|---|
| room numbers | 30-36 | stage + 100: 120-138 | no clash |
| row folders | `hctp...` | `sym...` | no clash |
| `gimmick=` (4 characters, one row each; rows with the same `world=` share it) | `78R0`-`78R6`, `78WB`, `78WF` | `SY20`-`SY38`, `SYWB`, `SYWC`, `SYWW` | no clash |
| weapon folders | 14 `hctp_` | 7 of HCTP's (bat, can, chair, extinguisher, hammer, lid, pipe) and 11 `sym_` of its own | 25 folders. Of a folder both sets have, HCTP's is taken, whole (the user's decision). Made from SYM's disc alone the seven have the same settings and joints, but another model, so for now a SYM room's value depends on the discs a player has: open (25 Dec) |
| song files | `bgm00`-`bgm15` | `bgm00`-`bgm05` | clash, so two folders |

### 9.3 Limits, counted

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

### 9.4 What it needs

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

### 9.5 Layout 1: the rules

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

## 10. The package is made from the discs

**Changed on 25 Dec 2026 (the user's decision): only mod makers need the discs.** They turn the rooms and weapons into a `.svrmod`, and players install that. So a
package must hold everything it needs: section 11. The release's package is one joined mod with both games' rooms, made from both discs (the user, the same day). "The player" in this section is now the person who makes the package.


Decided 24 Dec 2026: in 2.3.0 there is no ready-made package anywhere. The Mod Maker makes the mod from the player's own disc images and their own SvR 2011
files. Its page runs `tools/backstage_discs.py` (`docs/BACKSTAGE_DISCS.md`): it calls each game's converter, joins the sets with `tools/hctp/pack_combined.py` and
puts the mod in the place of the installed one. 
### 10.1 One game's converter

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

### 10.2 Which discs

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

### 10.3 What it needs

Python 3 with numpy and Pillow, and ffmpeg: the launcher's Setup page gets them. `svrmod.exe` and vgmstream come with the Mod Maker. Everything that is missing is
named in one message. Other versions of these programs can give sounds and textures with other bytes, but of the same size and format; models, collision,
motions and `hctp.txt` are the same. Seen on 24 Dec with Python 3.12, numpy 2.5.2 and Pillow 12.3.0 against 3.11, 1.26.4 and 13.0.0: 487 of 493 files the same, in the other six
only pictures, a few hundred bytes each. All 60 parts of `match.txt` were equal.

Measured there for Here Comes the Pain alone, on four cores with other programs running: 11 and 14 minutes, up to 500 MB on the disk while it works, 219 MB finished, 1.5 GB of memory.

### 10.4 The player's own SvR 2011 files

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

### 10.5 What two players must have in common (`match.txt`)

`match.txt` lies beside the package's `manifest.txt`. `pack_combined.py` writes it, `hctp/match_file.py` has its form. It has one value for each row, over all that decides a
match starting there: collision, objects, motions, `armed_walk.ymb`, `stances.ymb`, weapons, manifests and the lines of `hctp.txt` that steer play, the cameras' too. Pictures, lights, effects, sounds and
music are left out. With the value stand the converter's content step, a stamp of the PS2 disc and one of the 2011 files, to say why two players' rooms differ.

**The content step** (`CONTENT` in `match_file.py`) goes up by one when a converter change alters a deciding part of a released room. Players with the older and the newer
rooms can't meet in them until both have made them again.

**Same on every PC?** numpy's matrix maths and Windows' sine and cosine give another last digit on another processor. On 24 Dec a whole run was made as on an older one

**Pictures are not the same on every PC, and need not be.** The far-away (small) copies of some textures come out a few bytes different with another Pillow version (`hctp_fake56.py`, the `Image.BOX` step: seen 29 Dec between Pillow 12.3.0 and 13.0.0; the full-size pictures were equal, the VS pictures differed in up to 14 points by at most 3 of 255). Pictures are left out of the room values, so two players who each made the rooms from the same discs with the same Mod Maker version have the same values and meet online, whatever their Python: on 29 Dec all 24 values of a set made with Python 3.12 / Pillow 12.3.0 equalled those of the sets made with Python 3.11 / Pillow 13.0.0. Our own sets, and every comparison with them byte for byte, are made with Python 3.11, Pillow 13.0.0, numpy 1.26.4. To compare a maker's set with ours, compare the room values and the unpacked parts, not the files' bytes.
(`OPENBLAS_CORETYPE=Nehalem`, numpy's newer instructions switched off, `_set_FMA3_enable(0)`), in another folder: all 493 files came out the same, byte for byte. That is one pretended
processor, not a proof for all of them. A real second PC was not tried.

`py hctp/match_file.py <package> <another package>` names the parts two packages differ in.

- The game works the value out itself (`src/hctp/match_value.h`, not in a build yet) and compares it with `match.txt`. If they differ, the room counts as changed and is not offered
  online. So nothing under `rows/` or `weapons/` may be changed after `match.txt` was made.
- The recipe and its lists (`LOOKS`, `NAMES`, the `..._part` functions) stand twice, in `match_file.py` and in `match_value.h`: a change in one is a change in the other.
- When two installed mods have a weapon folder of the same name, each room plays with its own mod's (`SetOfRow`, `src/weapon_places.h`), and
  its value is made from those too. (Put right on 25 Dec, f2063c49: before, the value took the first folder of that name of all mods. Tried outside the game.)

### 10.6 Joining the sets

`pack_combined.py` takes one game's set or both. A weapon folder both games have (the chair, the bat) is HCTP's, as a whole. A sound that several
rooms of a game use (`amb`, `se` and `sound` lines, the backgrounds above all) lies once in `sounds/<game>/`, and those lines name it as
`../../sounds/<game>/<file>`. The value online stays the same: sounds and these lines are not in it. They stay `.wav`: the game loops only that without a gap.
Without `--rows` the package has every room of the sets: the release's 21 rows, HCTP's 7 and SYM's 14, and any other room folder after them. It stops when a
row has no folder, and when a folder has no row, as nobody could choose that room; the same check runs for the Mod Maker's page. SYM's three world folders need
none: another row stands for the room each begins in. With `--rows` a part is enough, and what is left out is said.
Measured on the first joined set (7 + 4 rows): 889 files and 361 MB packed before, 477 and 296 after, all values equal; not in a game yet.

## 11. What a set needs outside its room folders

A `.svrmod` in layout 1 holds all of it. Nothing is read from another mod, from a folder beside the game's program or from a disc [read in the code, 25 Dec].

### 11.1 The list

| what | in the converter's set | in the package | who names it, where the game looks |
|---|---|---|---|
| songs, `music.txt` | `_hctp_music/bgm00.mp3` to `bgm15.mp3` (SYM: `_sym_music`, 6) | `music/hctp/`, `music/sym/` | the `music` line of `hctp.txt`, a path from the row's folder. The packer rewrites it |
| songs with the rooms' echo | `_hctp_music/echo_studio/` (rooms 30-35), `echo_hall/` (room 36 only) | `music/hctp/echo_studio/`, `echo_hall/` | `musicecho` lines: a folder inside the music folder, the same song names. SYM has none |
| weapons | `_hctp_weapons/<folder>/weapon.pac`, `manifest.txt` (HCTP 14) | `weapons/<folder>/` | `weapons=`, `load_weapons=`, `weapon` and `spawn` lines, by folder name. The game takes the nearest `weapons/` up from the row's data: the package's own |
| the world of `hctpworld31` to `34` | `hctpworld/` | `rows/hctpworld/` | `world=hctpworld`: a folder beside the row's. The four can't be delivered without it |
| the value for online | `made_from.txt` | `match.txt`, `manifest.txt` | at the package's root, made by the packer |

A weapon's folder name must stay as it is: the rooms name it, and the game's code asks for `hctp_hubcap`.

### 11.2 What lies inside the room folders already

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

### 11.3 A set for SYM alone, and both games installed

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

### 11.4 What a package has in it

Models, pictures, sounds and songs from the PS2 discs, and parts of 2011's own files (`bg78.pac`, `gm.pac`, `m.pac`, `bgEtc.pac`). That is why it is never in the
repository or in a release's zip.
