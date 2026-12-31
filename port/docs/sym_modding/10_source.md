# SYM's rules and where a tool finds them

What a tool must read from SmackDown! Shut Your Mouth (PAL disc, SLES_512.83) to rebuild a backstage room, and where that differs from
HCTP. The method, the words and the rule sheet are in `../hctp_modding/80_source_decoding.md`; read that first. The rules
themselves are in `port/tools/sym/re/`: `re_sym_world.md` (stages, gates, train, start places), `re_sym_vs_hctp.md` (same or not),
`re_sym_rooms.md` (every object), `sym_audit.md` (one row per thing).

Everything here was read in the program or the data. Nothing was seen in a played game, so it is "potential" until a test shows it.

---

## 1. What it adds

* **14 match rooms** joined by gates, plus a train that changes the room by itself.
* **Objects without code of their own.** In HCTP a crate, a locker and a car are each a piece of program. In SYM nearly every object is a
  row of one table: what shape, which motion when hit, what the man plays, what else is switched on. A tool can read that table and
  needs no list of special cases. This is the best model so far for objects a modder could make without code.
* **Chains as data:** a hit switches on other rows, at once, after a delay, or one of several by chance. The alarm, sprinklers and shutter
  of Stock Room are nothing else.

## 2. How it was done

1. Read the program with its symbols and compare it routine by routine with HCTP's (`re/tools/cmpgames.py`). About 1140 routines are the same
   to 99 %, so HCTP's notes hold there. Only the rest was read anew.
2. Read the object table and the placement list, then one routine per **type** of row, not per object.
3. Compare the men's motions with HCTP's by pose, not by number (`re/tools/matchacts.py`). The number alone can mislead: act 676 and the first
   part of 330 are different motions in the two games.

**Tools** (in `port/tools/sym/re/tools/`; bulk output goes to the work folder, never into the repository)

| tool | gives |
|---|---|
| `getdata.py <disc> <out>` | motion banks and shared packs from the disc |
| `gimmicks.py room <stage>` / `table <id>` | what is placed in a room / the full row of an object |
| `walls.py <unpacked room>` | the codes on walls and floors, with their boxes |
| `acts.py show <act>` | length, keys and root way of a man's act |
| `matchacts.py <HCTP banks> <act>` | the HCTP act with the same motion |
| `damage.py <HCTP banks> <act>` | damage and its frame in both games |
| `symdis.py`, `dec.py`, `cmpgames.py` | reading the program |

**What to read from a room** (`BG.PAC`, stage + 100)

| file | what | against HCTP |
|---|---|---|
| `50000` text | weapons, gates, onlookers, furniture: id, place, turn, act, letters | same shape, more letters |
| `50001` text | how each room model is drawn | same idea |
| `50003` text | light areas on the floor | new |
| `50005` text | fixed cameras for marked acts | same |
| `50006` text | invisible round posts | new |
| `60100` text | fog and clear colour | |
| `50100/10000.bin` | placed objects: 16-byte head, 32 bytes each | same shape |
| **`50103.bin`** | **object table: 16-byte head, 290 rows of 124 bytes; row = id - 200** | **replaces HCTP's `GMMC_GOBJ` and its classes** |
| `50101/0nnnn` | models; `02nnn.hmd` collision and areas, `00999.hmd` the room | same HMD format |
| `50102.bin` | motions of objects: act 50, part = number in the row; act 20 the train; acts 0-7 parked cars | HCTP: own act numbers |
| `MOT/APP`, `MOT/TAG` (M.PAC) | the men's acts | HCTP: `MOT/GAME` |

**Traps**

| trap | cause |
|---|---|
| motions read as rubbish with HCTP's reader | the frame stream differs: a byte below 0x80 skips frames, else (byte & 0x7f) x 2 bytes follow, padded; all bones use the wide layout |
| every room seems to have its own object table | there are three versions: Plaza and Times Square (all four), Locker Room, all others |
| a room "has" 40 objects | 3 to 16 of them belong to the men (sweat, mist); many others are only emitters or markers |
| a gate table that seems to say where gates stand | it says where they **lead**; where they stand is in the 50000 text |
| an act has a damage key but no damage row | the man's previous attack values are used; HCTP later added rows |
| `MOT/STG` looks like stage acts | it holds light and title motions |

## 3. What is in the mod

The converter and the code chats decide the lines; see `20_rooms.md` and `30_code.md`. What the rules need, whatever the lines look like:

| per object | from |
|---|---|
| type, model, broken model | row |
| shape for hits, area | row, `02nnn.hmd` |
| motion idle / hit | row, `50102` |
| the man's act | row (last parameter) |
| again or once, solid or not, whipped only | type and small numbers of the row |
| up to five things it switches on | row |
| fade from / to frame, delay, chance | row |
| place and turn | placement list |

Per room: climb codes, light areas, fixed cameras, posts, fog, sounds, gates with target and arrival gate, start place, places where a
man is dropped (these last, and the ladder's place, are only in the program).

## 4. What is data and what is still hard-coded

**In SYM itself, data:** everything in the table above, all texts, all motions.

**In SYM itself, only in the program** (a converter must carry these as its own numbers, listed in the notes): gate targets, exit acts and start
places (tables in the program file), drop places, the ladder, train timetable, speeds of vehicles, shutter and traffic, vehicles of Plaza B,
the sound of each room, damage by motion key.

**In the port, still tied to HCTP** (as read on 23 Dec):

| what | should become |
|---|---|
| ladder place for code 0xF4 | a line per room |
| drop places by room number | a line per room, box and push |
| code 0xF7 has no whipped act | an act per code, own run and whipped |
| objects by kind with code each | **one general "row" kind with SYM's fields**, usable by any room |
| no event for "took damage", "step", "hit by a thrown weapon" | one small event call for the room's code |

## 5. How it fits a `.svrmod`

As HCTP's rooms: one mod folder, `hctp.txt` beside the packs, nothing from the disc in a shared package. For the Mod Maker:

* **A "breakable object" form** follows from SYM's rows and needs few fields: model, broken model, shape, motion, what the man plays (thrown
  down, flung away, held inside), once or again, solid until broken, fades from / to, then "also start" with a list of other objects, a delay
  and "one of these by chance".
* **A chain view:** boxes and arrows from an object to what it switches on. All links of a room come from the rows.
* **A source inspector for SYM** can show the full row in plain words, because the meaning of each field is known per type.
* **Limits when joining rooms:** the eleven joined rooms have 81 hit objects and 26 gates, 107 of the 140 allowed; the limit that bites is ten
  rooms per world. Emitters must not count as objects (79 more).
* **Checks:** a link to an object that the room does not have (SYM has some: harmless there, a warning here); a "held inside" act without its
  way out; a climb code whose act is not in the mod's bank.

## 6. State

| part | state |
|---|---|
| stages, gates, train, start places | read; written, never run |
| object table, all types used in the rooms | read; written, never run |
| climbs, falls, ladder | read; written, never run |
| vehicles | read; written, never run |
| acts compared with HCTP by pose, damage by table | done, with tools; read, never run |
| not decoded | byte 2 of the wall codes; letters h and g of 50001; the exact use of 50004; the names of most weapon numbers |
