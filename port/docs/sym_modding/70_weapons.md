# 70. SYM weapons: which weapon each room gets

Only what differs from `../hctp_modding/60_weapons.md` and `71_weapon_tracks.md`; the words are explained there.
**Potential:** the lists are checked as files, the game code passes a syntax check. Not built, not seen in a game.

## 1. What it adds

SYM and HCTP become one mod (the user, 24 Dec). A weapon that SvR 2011 or the HCTP mod already has is not made a second
time from SYM's disc. SYM's own weapon mods go from 21 to 11.

| SYM no. | what | SYM class | rooms (1xx) | taken from | named in the room | grip type |
|---|---|---|---|---|---|---|
| 4 | steel chair | 3 | 25 27 29 32; 33 from locker 386 | HCTP | `hctp_chair` | 3 |
| 5 | table | 11 | 28 33 | **2011** | `5` | 11 |
| 7 | baseball bat | 2 | 25 29 34 | HCTP | `hctp_bat` | 2 |
| 8 | trash can lid | 3 | 22-26 34 36 38 | HCTP | `hctp_lid` | 3 |
| 9 | trash can | 0 | 22 24 25 26 36 38 | HCTP | `hctp_can` | 33 |
| 10 | shopping cart | 4 | 24 (sym124, symcity) | HCTP | **no weapon: prop `pushcart`** (2.6) | none |
| 13 | fire extinguisher | 1 | 22 23 25 26 33 38; 27 28 29 from a box or cart | HCTP | `hctp_extinguisher` | 37 |
| 66 | foam hand | 1 | 20 from the stall | SYM only | `sym_hand66` | 63 |
| 67 68 97 98 99 159 160 161 | foam hands | 1 | 20 | SYM only | `sym_hand<no.>` | 63 |
| 95 | snowball | 1 | 34 36 from the heaps | SYM only | `sym_snowball` | 63 |
| 102 | sledgehammer | 2 | 34 | HCTP | `hctp_hammer` | 2 |
| 148 | lead pipe | 2 | 22 26 38; 28 from shelf 252 | HCTP | `hctp_pipe` | 2 |
| 149 | steel sheet | 3 | 23 27 29 | SYM only | `sym_sheet` | 3 |
| 150 | bamboo sword = kendo stick | 2 | 32 33 | **2011** | `88` | 44 |

Not weapons a man carries: 44, 101, 103 (Plaza B's vehicles, `src/sym/vehicles.cpp`); 163, 164, 165 (the VIP Room's table
and sofas, class 99: never picked up, solid by their balls; sym-code's and sym-rooms' `solid` line).

SYM and HCTP number these weapons alike. For 8, 9, 10, 13 and 102 the converted models have the same size to a tenth of a unit.

## 2. How it was done

### 2.1 The kendo stick (point 5): the cause

SYM's stick is class 2, as its bat, pipe and hammer are. The converter went by that class and gave it `like=102`, 2011's
sledgehammer. In SYM one class serves all four; 2011 has split them since:

| | what the sets had | 2011's own kendo stick |
|---|---|---|
| weapon | `sym_shinai`, `like=102` | 88 |
| grip type | 2, the hammer's | 44 |
| model lies along | x, from -8.0 to 6.1 (moved into the hammer's place) | z, from -10.1 to 1.9 |
| strike 15120 / 15110 / 15150, frames | 59 / 56 / 55 | 34 / 60 / 82 |

So every hold, pick-up and swing was the hammer's. There was no missing motion and no log line: the game did what it was told.
A backstage match loads all of type 44's motions (`MOT/WEPB`), so weapon 88 needs nothing but its number.
`like=88` with SYM's model would be wrong too, unless the model is turned to lie along z.

### 2.2 Why chair, extinguisher and pipe are HCTP's and not 2011's

A weapon that an object leaves behind must name a mod's folder. The core never makes a stock number from an object
(`objects.cpp`, `DropWeapon`, field `own`). Weapons 4, 13 and 148 are left by objects in SYM.

### 2.3 The table (point 10): it needs a few lines of code

The set had SYM's table as `like=4`: a table carried and swung as a chair, that could never be set up. 2011's table is type 11.
Its motions are not with the other weapons' but in the rule's group:

| | |
|---|---|
| where | `m.pac` MOT/RUBS child 7, 117 acts of type 11, 2.9 MB (the same child is in RUWM, Extreme Rules) |
| who asks for it | `sub_82325E78`, bit 7. In a backstage match only if `sub_821855B0` or `sub_82185620` says yes |
| which matches | rules 0x20, 0x6E, 0x75 (area 5) and 0x21, 0x6F, 0x76 (area 6): 2011's two backstage areas with tables |
| our rooms | always area 0: the motions are not there, a man who picks the table up would have none |

`src/sym/sym_weapons.cpp` hooks `sub_821855B0` and answers yes to that one caller (return address 0x82325FCC) when the
room mod's `weapons=` or `load_weapons=` has 5. The game's own loader does the rest. Every other caller, and every room
without a table, gets the game's own answer. **A set with weapon 5 needs that build**; an older one must not place it.

### 2.4 Tools

| tool | what it does |
|---|---|
| `sym_weapons.py <unpacked> <pac11> <mods> [<HCTP's _hctp_weapons>]` | the mapping (`STOCK`, `HCTP`, `OWN`). Copies HCTP's mods, converts SYM's own. The last argument may be `SYM_HCTP_WEAPONS` in the environment. Stops if it has neither |
| `sym_weapon_sets.py <mods> [--write]` | changes the names in sets built before; no new conversion. Lists what is missing or no longer named |
| `sym_weapon_table.py <disc> <game>` | prints both games' weapon tables and which motions a backstage match has |

### 2.5 Traps met

| trap | cause |
|---|---|
| A weapon of the right class with the wrong hold | one SYM class is several 2011 types: go by the weapon, not by the class |
| "No motions for type 11" in every weapon bank | tables (11) and ladders (6) are in the rule groups RUBS, RUWM, RU00 |
| SYM's weapon motions not found under MOT/GAME | SYM has no such entry; they are in `M.PAC` MOT/TAG, key = act, class, track, as HCTP's |

### 2.6 The shopping cart (the user, 24 Dec, fifth build: "Shopping Kart dont work (Use HCTP?)")

**Cause.** The sets had it as the weapon mod `hctp_cart`, `like=66`: 2011's own cart, type 34, which nobody can take hold of. A
backstage match has no motions for that type either (user's log, 07:48:17: `no motion 15000 for grip 34`). HCTP's rooms never
use that mod for a cart in the open: there it is a prop the core drives (`pushcart`, `src/hctp/rides.cpp`).

**Is SYM's cart HCTP's?** Compared as files, not by playing SYM:

| | |
|---|---|
| model 1100 | the same file, byte for byte |
| kind | a weapon of class 4 in both, hit ball (0, -4, 0) r 4, sounds 85 / 85 |
| acts | SYM has every act HCTP's cart uses, also the man put in it (15251, 15252, 15472) |
| lengths and key frames | the same, but for three acts: running 15070 (one key less), take hold 15080 (12 frames, HCTP 15), let go 15090 (37, HCTP 41; the cart's own track 23, HCTP 40) |
| shove, ram | the cart's own track has the same keys but one |

So the cart is HCTP's, with HCTP's motions: the core's times are made for them. A let-go cart rolls as HCTP's does. How far SYM's
rolls is not known: its track ends at frame 22, 17 before the man, and SYM's code carries it on (it goes over to act 15160).

**From the player's SYM disc alone** (no `SYM_HCTP_WEAPONS`; `sym_weapon_cart.py`, `_from_sym`). SYM's own motions, compared in 2011's format with those
converted from HCTP: the man's poses are the same to 1.4 degrees (HCTP stores feet and hands coarser) but for running, taking hold and one key of the
let-go. Two are fitted to the core's times, none is stretched:

| act | SYM's, as it is | what one would see | done |
|---|---|---|---|
| take hold 15080 | 12 frames, the core waits 13; he stands 2.7 further forward and the cart 11.8 before him, the core puts it at 10 | he stands with his body too near the cart, then slips back 2.7 | his place shifted: 1.8 behind at the start, 0 at the end. The missing frame is the holding pose, 1/30 s |
| let go 15090, the man | 37 frames, HCTP 41 | he is on his feet 4 frames earlier, as in SYM; the core rolls the cart by its own clock | nothing |
| let go 15090, the cart | ends at frame 22 | **the cart stands still at 17 and jumps to 33.8 at the end** | its track goes on by the core's own places to 33.8 |

**What he can do with it:** A takes hold (Y in SYM's own builds up to exe_s7); the stick pushes, LB runs; A or X shoves; the same at a run rams; A with the stick up or down heaves a man
who stands before it and faces him into it; B sends it off; Y lets go. A hit takes 4 / 4 / 4 / 4.

**Data** (`sym_weapon_cart.py`, called by `build_room.py`): the `prop pushcart10_<n>` line, its model in the men's light, HCTP's keys 12950 to
12969 and 12971 from `<SYM_HCTP_WEAPONS>/../hctp34/gimmick.pac` (27 KB), rows in `actsrc.txt` for SYM's sounds. One object more; symcity has 125 of 140.
No new game code is needed for it to work; exe_s5 has `rides.cpp`.

**Who moves when he takes it (27 Dec; read in HCTP's code and data, not seen in HCTP).** In HCTP the cart goes to the man; ours puts the man at the cart.
- HCTP: `CaseFight` 0x1f27bc starts 15080 and turns him to the cart at once (+0xD4). His place (+0xE0) is not written. The cart is tied to him (`SetSync`), its track of 15080
  (class 4) starts with command 189 = "hang on his root bone" (0x1b4ea0), and `CSD3MotionWeapon::ActionLink` 0x1c3498 gives it his place and turn, with its track's own 9.9 before him.
  So the cart jumps, by what it is nearer or farther than about 10: at once or within about 3 updates [L]. No glide as for the bike and the cars (`WazaStartPos` is not in this act).
- SYM: its track has the same command and 11.8 before him; the code behind it was not read.
- Ours: `rides.cpp` `RideTake` leaves the cart and puts him 10 behind it in one update (1.3 to 6.8 in `m19_cartown`, sym-rooms).
- **What would make it HCTP's** (core's file, nothing changed): his place stays (`r.x = x, r.z = z`), and the cart is put 10 before him. To look at: a cart that would go into a wall,
  when he stands close to it with the wall behind it.

**After a gate** (branch `sym-merge-hctp`, sym-code, not built): a room is new at every visit. The cart is one of its props, so it stands at its first
place again (`world.cpp`, `FreshRoom`). The weapons too (`Visit`): an untouched one is laid out again, for a broken or set-up one a new one is made.
A held weapon stays behind. This replaces the cart's own line in `UnparkWeapons`.

**Not SYM's:** a COM man never takes it (nor in HCTP's rooms here). It makes no rolling sound (85) while pushed: the core plays none.

The three carts of the Outside Corridor (295, 296, 299) are something else: SYM's room objects. They stand still and drop their load when a man is
thrown at them; nobody pushes them in SYM either.

### 2.7 How a weapon lies, and the foam hands (24 Dec)

A room's weapon is put down with act 15000, lying; 15010 stands it up. SYM's trash can has no 15010: it lies on its side there too.
Worked out from each model and 2011's 15000 (0 = touches the floor, + = under it):

| weapon | units |
|---|---|
| `hctp_can` | 0.00: V14's can lies on the floor, right as it is |
| `hctp_lid`, `_bat`, `_hammer`, `_chair`, `_pipe`, `sym_sheet` | 0.09 under to 0.68 over; 2011's own 0.15 to 0.44 over |
| `hctp_extinguisher` | 0.51 under (2011's 0.05): HCTP's model, left as it is |
| the nine foam hands, in the sets up to `mods_8` | **1.86 to 3.48 under, standing on edge** |

**By their own hit balls (25 Dec, worked out from files, nothing played).** On hctp-full-fix (ec59e51d, not built) a loose weapon rests by its `weapon_spheres`, turned with act 15000.
How far the model's lowest point is then over the floor, in units:

| weapon | units over | its balls |
|---|---|---|
| the nine foam hands | 0.21 to 0.30 | one, radius 2, at the grip; the hand lies flat, so that is enough for the floor. The fingers (up to 7.3 long) have none: they can go into a wall or an edge |
| `sym_snowball` | 0.69 | one, radius 2 (the ball itself is about 1 in radius); it melts as soon as it lies |
| `sym_sheet` | 0.84 | one, radius 3.4, in the middle: flat and level, the highest of all |
| HCTP's bat, hammer, pipe, extinguisher (own motions), can, chair, lid | bat 0.44, hammer 0.51, pipe 0.68 (0.04, 0.11, 0.28 by the balls alone; the second stop below); 0.32, 0.36, 0.40, 0.66 | HCTP's lines |

The hands and the snowball need the room's own set (255): with 2011's microphone motion the ball is on the other side and they would rest 1.9 to 2.1 over. The extinguisher's line and its model
must be of ONE set: its place in the model changed when type 37 was switched on.
**The lines for the seven come from the `hctp*` rooms beside `SYM_HCTP_WEAPONS`.** `sym/hctp_parts` has none (25 Dec): SYM's own would be written, with one line in the converter's log. For the remaking
HCTP's new world (`hctpworld` with its `hctp.txt`) must stand beside the new weapon folder. **SYM does the same** (sym-rules, read in the code, a7b2d31b, `re_sym_world.md` 3.6): `CWeaponReflect::ActionLink` 0x177620 takes the PROP row's balls, turned with the weapon, none smaller than 3 in 15160
only. Hands and sheet have no rule of their own, so the sheet's 0.84 is SYM's own height. The snowball never lies: it goes to 15000 and is taken away.
SYM has a second stop (0x165d40): the weapon's own place never goes below the floor. By 2011's act 15000 the place of bat, hammer and pipe would be 0.40 under it, so with such a stop they
rest 0.40 higher than by the balls alone. Core has the stop since 187322c0 (`WeaponStage`). The other weapons' places stay over the floor.
(Corrected 27 Dec: here stood that everything lies 0.2 higher still on the bare ground at y 0, and that 2011 has no such stop. Both wrong, see below.)

**In SYM itself, and the 0.2 on the bare ground (27 Dec; read in both programs, SYM worked out from its own models, act 15000 and balls, never seen in SYM).** Lowest point of the model over the ground:

| on ground y 0 | SYM | ours, update log of `m18_bikewalk` (exe_m18, `mods_12_138`) and four games before it |
|---|---|---|
| can | 0.04 | its balls touch the ground, as SYM |
| extinguisher | 0.32 | as SYM |
| lid | 0.66 | as SYM |
| lead pipe | 0.68 | **0.88: 0.2 too high** |
| bat, hammer | 0.64, 0.51 | not logged; the same rule as the pipe, so 0.2 too high [L] |
| chair, steel sheet, foam hand 66 | 0.39, 0.84, 0.28 | the hands lie as SYM's (`m18_four9`); chair and sheet not logged, their places are 0.2 or more up: no difference [L] |

- **So pipe and lid lie that high in SYM too:** they rest on their balls (lid) or on the weapon's own place (pipe), not on the model. SYM's bare ground is exactly y 0 for both (`PlaceStandard` 0x2c9c10, `CCharGravity::ActionLink` 0x165d40).
- The log's heights are up to 0.08 lower than the table for a thing on its balls: it is written one step of falling after the balls were put on the ground. Whether the picture shows that step isn't known.
- **The 0.2 is SvR 2011's own**, not core's and not SYM's: its falling (`sub_822758A0`, 2011's `CCharGravity`) stops a thing's own place at y -0.2 (constant at 0x82002908, its value read from the logs: -0.2000
  each time), SYM's and HCTP's at 0. Core's second stop is right, but 2011's comes first. It only shows on a weapon that rests by its place: bat, hammer, pipe. On a raised floor 2011's stop does nothing [L].
- **What would make it SYM's** (core's code, `weaponuse.cpp`; nothing changed): for a loose weapon of the rooms' own in such a room, let `sub_822758A0` take the place to 0, not -0.2; `WeaponStage` then holds it at the floor.
  HCTP's rooms have the same difference (its 0x1cc7e0 stops at 0 too). It moves weapons in the match, so both PCs online need the same build.
- **No shadow under a lying weapon is SYM's own look:** no weapon a man can carry has one there, lying, held or thrown; only Plaza B's bike and two cars do ([80_effects.md](80_effects.md), "A weapon has none in any SYM room").

**Cause.** They have 2011's microphone pose (type 63), made for a round thing: it turns the model 90 degrees otherwise than SYM's class 1.
In the hand (act 15020) the thin side pointed about 117 degrees away from SYM's.
**Potential fix:** the model a quarter turn round its handle (`sym_weapons.py`, `MIC_TURN`), and SYM's own motions for it (2.9).
Not checked: the hit balls are the microphone's, near the grip; a foam hand reaches further.

**The extinguisher on its head, its hose loose (exe_m9, room 126, 26 Dec): the test set, not the model.** `mods_TRIAL_light_can` / `_light_c` are `mods_10`'s rooms (no motions for types 2, 3, 33, 37)
with `mods_b52c`'s weapons; the log says "no motion 15000 under x 229 (type 37): the game's own". 2011's motion stands HCTP's model base up: base 7.2 over the floor, valve and the hose's joint up to 1.8 under it, so
only the hose's free end shows. The model is whole (body, valve with handle, hose, joined). With HCTP's own 15000 it lies on its side, lowest point 0.32 over (worked out from files, not seen). In these two
sets don't judge how any of the seven lies, is held or thrown: light only.

### 2.8 The seven weapons from SYM's disc alone

**The rule (the user, 24 and 25 Dec; `port/tools/sym/re/user_feedback_1223.md`), and the default:** SYM's rooms use HCTP's seven (chair, bat, pipe, hammer, trash can, lid, extinguisher) and HCTP's cart motions (15
and 41 frames). SYM's own only where HCTP has none: steel sheet, foam hands, snowball, the cart's model. The discs are for the mod maker; players install the finished `.svrmod`, so online everybody has the same file.
- The default needs `SYM_HCTP_WEAPONS=<HCTP's _hctp_weapons folder>`, with HCTP's room `hctp34` or its world `hctpworld` beside it for the cart. `OWN_SEVEN` and `OWN_MOTIONS` follow that variable: off with it.
- **A maker with SYM's disc alone** (the variable not set) gets the seven and the cart's motions from SYM's disc, and one line in the log says so. That is another mod. Online it counts as another one: the chair's
  sizes, the models of the others and the cart's `key` lines are in the value. The seven are called
  `sym_chair` .. there: the game takes the first folder of a name it finds in all packages (`match_files.cpp`), so under HCTP's names this mod and HCTP's would spoil each other's rooms online. A maker with both discs must
  give the converter HCTP's folder: `convert.py --hctp` (456f38e7).
- **Each set stands alone:** `pack_svrmod.py` copies every weapon a row names into the package's `weapons/` and stops if one is missing; the cart is in the room's own `gimmick.pac`.
- **With HCTP's set given, the shared weapons' motions and walk are HCTP's too (9fec5607, 26 Dec):** copied key for key from the room beside its weapons (`hctpworld`, else `hctp34`), so HCTP's bat and pipe are held as in HCTP. SYM's
  own acts, which place SYM's model (0.91 and 1.0 further along, below), are used from SYM's disc alone only. Weapons and room must come from ONE HCTP set. The steel sheet (149) is type 3 and plays HCTP's chair motions.
- **Checked as files against the real `hctp\mods_b51` (26 Dec; no conversion, no game):** all three worlds of `mods_10` take 296 keys (type 2: 68, 3: 105, 33: 74, 37: 49), equal to HCTP's, only under the private x, none of SYM's lost, no jump into a room's own acts.
  Bank 872 to 1144 KB (symworld), 894 to 1166 (symcity), 867 to 1139 (symwinter). `armed_walk.ymb` 69,966 bytes, numbers 20411, 20412, 20413, 20415 (HCTP's keys unchanged) and 20417, every way there, all of it decodes.
- **`mods_b51`'s type 33 has a fault (core, 26 Dec, seen with a barrel in an HCTP room):** its jumps to 15160 and 15000 (acts 15090, 15100, 15170, 15251, 15252) are op 49, which names no type, so a thrown weapon hangs in the air for good and
  can't be picked up. hctp-weapons fixes it; SYM's sets to play take its next set. The converter warns ("the throw's fault"). Fixed for HCTP's sets made from cc549b48 on (not played).
  SYM's own keys had it too: the throw in class 0 (six places), and 15180 / 15190 to the hold 15020 in the others, type 63 included (its throw was right). `_jumps` names the type in all of them now; all five sets pass
  cc549b48's `read_back`, which refuses the old ones. (HCTP's sets: from f7a38002 on.)
- **Every SYM set made before b9addcdf (mods_9r, 10, 10w, the light's trials a to c) has a wider fault in type 63: 22 jumps to the hold 15020 name type 0, the one after the pick-up (15080) too.** In 2011 nothing answers 15020 of type 0.
  Cause: `hctp2ymks.OUTSIDE`, a list the converter keeps from one conversion to the next. SYM's back acts leave 15020 in it, and then a jump's class byte is written as 0. A test of `add` alone never showed it. `add` sets the list itself now.
  A foam hand or the snowball held wrongly in those sets proves nothing about the motions. Not played since.
- **`sym_weapon_motions.check`** runs at the end of `add_shared` in every build: HCTP's `check_jumps` (f7a38002; silent until that is merged) with type 63 added. A fault in SYM's own sets stops the build, one in the copied sets is a warning. Tried through the real
  `bank_of` for all three worlds (26 Dec, in memory): the old way stops; now no fault from SYM's disc alone (2268, 2290, 2263 KB), and with b51 only b51's own faults (1144, 1166, 1139 KB).
- **The throw with B (core ae777598, 75224c91; not built, not played):** the rooms' own weapons go by HCTP's 15090 / 15100. 2011's weapon banks have these two for no type, so a type needs its set: 2, 3, 33, 37 and 63 have them in the next sets; in the
  sets up to mods_10w only 63, so there B does nothing with the seven and the sheet. The kendo stick and the table are 2011's weapons and keep 2011's own throw.
- **`mods_b52c` passed the whole file check (26 Dec, 15961bc1; no conversion, no game):** seven folders accepted without a variable; `bank_of` for the three worlds without a fault (296 keys of HCTP's each, 1144 / 1166 / 1139 KB); walk files right. All 18 weapons made in
  scratch: corners white, `light=code`, all texture levels. Every room of the three worlds has its `light` line. The kendo stick and the table are 2011's and keep 2011's light. The snowball's own material is mostly ambient (0.875, lights 0.247).
- **`outdated()` and the light:** since b9eb51ba the game lights these weapons (`LIT_BY_CODE` on by default), so a set must say `lit_by_code=1`; then `seen_light` is not compared, nothing being painted. By that `mods_b51c` and `mods_b52c` are accepted without
  any variable, `mods_b51` and `mods_b52` (painted) refused (sym-code, in memory). The sheet, the foam hands and the snowball get `light=code` too. `convert.py` passes no `HCTP_` variable to its parts, so what a set needs must be the default.
- **The extinguisher (type 37) is safe to switch on:** its model is the same on both discs, all 122 corners (compared 25 Dec). hctp-weapons has it on since a9c64ded, merged into our branch on 25 Dec. For the next sets:
  HCTP's set must be made anew first (`sym_weapons.py` stops at an older one), then SYM's rooms with an extinguisher get SYM's class 1 as type 37 too, `armed_walk.ymb` grows, and `TRIED` in `sym_2011.py` has its new hash (f63ffd3b).
- **The walk's trial set** `E:/SvR2011 Work/sym/mods_10w` (made 25 Dec, `sym_weapon_walk_trial.py`, not played): 20 motions a world, 20415 (extinguisher) and 20417 (foam hands, snowball). Its extinguisher is mods_10's old one, without its own motions: don't judge the extinguisher on this set.

Without HCTP's folder `sym_weapons.py` makes them by HCTP's own recipe, from the SYM room in `HCTP_ROOM`; the manifests
are HCTP's own text to the letter. Rendered side by side (24 Dec): same shape, place, texture; the light differs a little, as the rooms do. The chair is blue in both games; SYM's
model has fewer corners (146, HCTP 198) and lies within 0.03 units of HCTP's, so its grip is the same. The bat is read from 125, not 134:
the winter room's blue light made it pink.

**The models do not have the same online value**, equal manifests or not. The table (25 Dec; files read, nothing made, no game):
SYM's disc alone = `mods_10b`, HCTP's alone = `E:\SvR2011 Work\hctp\seven_hctp` (hctp-weapons; its `off` is byte-equal to `mods_10`'s). `LIT_BY_CODE` off, sizes HCTP / SYM:

| | chair | bat | lid | can | extinguisher | hammer | pipe |
|---|---|---|---|---|---|---|---|
| meshes | 3 / 3 | 1 | 2 | 3 | 3 | 2 | 2 |
| corners | **198 / 146** | 142 | 69 | 105 | 137 | 44 | 57 |
| faces | **138 / 96** | 108 | 54 | 84 | 124 | 22 | 44 |
| shape | **another mesh**: SYM's corners lie within 0.13 of HCTP's; box 0.03 smaller each side | places differ by 0.000001, uv by 0.0002 (rounding) | equal | equal | equal | equal | as the bat |
| corner colours (the painted room light), mean / largest difference of 255 | other mesh | 15 / 41 | 5 / 16 | 11 / 32 | 21 / 46 | 13 / 34 | 16 / 55 |
| texture names in the model | differ | differ | equal | equal | equal | equal | differ |
| pictures (NOT in the online value) | equal | equal | equal | equal | equal | differ (mean 2 of 255) | equal |
| bones: count, place, turn, parent | equal | equal | equal | equal | equal | equal | equal |
| outer sphere of the model | **radius 6.481 / 6.449** | equal | equal | equal | equal | equal | 0.0000005 apart |
| model bytes | **11288 / 8824** | 7700 | 4724 | 6900 | 8340 | 3316 | 3988 |
| `weapon.pac` bytes | **160288 / 157824** | 12004 | 79516 | 48448 | 49828 | 15972 | 8452 |
| manifest (`like=`, so 2011's weight, grip, hold, hits; `break_hits=0`) | equal | equal | equal | equal | equal | equal | equal |
| hit balls on the disc (WPON/PROP) | equal | equal | equal | equal | equal | equal | **HCTP one (-3 -3 0, 3.5); SYM two (-1 -1.5 0, 2) (-5 -1.5 0, 2)** |
| sound lines (`wepse`; not in the value) | equal | equal | equal | equal | equal | equal | equal |

- **The models lie otherwise in their game's own space** (raw file, before the shift to the hand): SYM's bat 0.91 further along the handle and 0.2 aside, pipe 1.0, chair 0.08 at most; lid, can and hammer equal.
  Today's shift hides it. With a type's own motions on (`BUILT`) nothing is shifted: SYM's motions then want SYM's model, and HCTP's bat or pipe in a SYM room would sit about 1 unit off in the hand.
- **Hit balls** (`weapon_spheres`) stand in the ROOM's `hctp.txt`. Since 8b3c9a21 a set with HCTP's seven has HCTP's own lines for them, SYM's lines only for SYM's 11; from SYM's disc alone all 18 are SYM's.
- **Motions and sound lines** stand in the room's files too, and SYM's rooms take them from SYM's disc, whichever discs the maker has.
  No set of motions is on for these seven today (`BUILT` = type 15 only); `damage=` / `grip=` come with a set, from the same table for both.
- **With `LIT_BY_CODE` on** (worked out from the same files, SYM's side not made): corner colours all white, so lid, can, extinguisher and hammer become EQUAL, materials to the byte. Three stay different:

| lights' weight / ambient | HCTP | SYM | what else still differs |
|---|---|---|---|
| chair | 1.0 / 0.275 | 0.498 / 0.749 | the mesh, its sizes, the names |
| bat | 1.0 / 0.498 | 0.498 / 0.749 | rounding, the picture's name |
| pipe | 1.0 / 0.502 | 0.498 / 0.749 | rounding, the pictures' names |
| lid; can's third mesh | 1.0 / 0.502 | the same | |
| can's first two meshes, extinguisher, hammer | 0.498 / 0.749 | the same | |

- **Reading.** Not outcome 1: fixed material values alone leave chair, bat and pipe apart. Six weapons are outcome 2 (only the drawn model differs). The chair is not, taken strictly: its sizes differ, and the
  weapons' heap (38) gives a block by the model's size. Whether 2011 uses the model's outer sphere for anything but drawing is not known.
- **A fourth way, turned down by the user (25 Dec):** SYM's rooms always with SYM's own seven, whoever makes them.
- **Two more things differ between one disc and both, whichever way is taken** (found with this table):
  1. **The cart's two motions**: with both discs `sym_weapon_cart.py` copies HCTP's (`key 12957` 15 frames, `12958` 41), from SYM alone they are SYM's (12 and 37). They are in `symcity`'s `hctp.txt` and motion
     bank and decide play. The rule above: HCTP's. In `mods_10` and `mods_10d`; `mods_10b` and `mods_10c` have SYM's, so row V12 is not played with those two.
  2. **A weapon's number (160-201) is its place in the package's weapon folder, by name** (`weapon_places.h` `SetPlace`): with SYM's 18 folders the seven have bat 201 can 200 chair 199 extinguisher 198 hammer 197 lid 196 pipe 195; with both games' 25 in one package bat 200 can 198 chair 196 extinguisher 194 hammer 193 lid 191 pipe 189.
     The online value doesn't say so. Whether a match online ever compares or computes with the number is not known.

### 2.9 The foam hands' and the snowball's own motions

`sym_weapon_motions.py`, from the player's SYM disc and 2011, by the way of HCTP's sets (`60_weapons.md` there, 2.3). Under the private x 255
(0xC0 with type 63) in the bank of a room that has one of these weapons:

- **59 keys of SYM's class 1** (`M.PAC` MOT/TAG): lying, standing and walking with it, pick up, put down, throw, strikes, the pair acts
  15251 and 15252, the stall's 15475. 2011's microphone has no act for standing and walking of its own; SYM has.
- **10 keys of 2011's type 63** where SYM has none, or tracks 2011 reads otherwise: 15011, 15015, 15111, track 10 of 15180 and 15190, and 15471 whole.
- Track 200 and up (the nine hands' own stands) are not in this bank: they go into `armed_walk.ymb`, switched off (5.3).

The weapon's tracks get the model's quarter turn (90 degrees more round x, the innermost angle: exact in every frame, checked on all 73 keys). So hold
and place are SYM's own. A room's bank grows by 56 KB. The core needs nothing new: its rule asks 255 first for a weapon of type 63.
**Model and set belong together**: a room built without the set holds these models by 2011's microphone, without a fitted grip.

### 2.11 Standing, walking and running with a weapon (written, offline only, in no set)

- **2011 asks no weapon act for it** (hctp-weapons and core, `re_weapons.md` 4.1o): its act 20400 plays a motion of its own by the weapon's type, from another kind of bank (YMBs). So with a set of
  SYM's in the room, pick-up and hits are SYM's, but he stands and walks in 2011's hold, and the weapon may hang wrong. Today that is the **foam hands and the snowball** (type 63), the only set switched on.
- **`sym_weapon_motions.armed_walk(unpacked, pac11, rooms)`** gives the bytes of `armed_walk.ymb` for a world, from SYM's disc alone, made by HCTP's `hctp_armed_walk.build`; None when no set is in
  the world. Only the types whose set is on: with 2011's motions for the hits, 2011's walk belongs to them. It needs HCTP's tool from dd69380c on (branch `hctp-full-fix`).
- **15030 is forwards, 15040 backwards**, in SYM and in HCTP (measured): the planted foot goes +z in 15030, in the run 15070 and in 2011's forward walk (20401 x 11, x 100), -z in 15040 and in 2011's x 15; the toes
  point to -z in all of them. HCTP's tool had the two swapped up to 523c7e68; files made before b04ac8d1 are wrong.
- **15050 is the step to his left, 15060 to his right**, in all four classes (the planted foot goes -x and +x, his left is at +x), as hctp-weapons measured HCTP's.
- **Form since dd69380c (core):** he keeps his facing and steps four ways: x 11 = 15030, 15 and the slanting 14 / 16 = 15040, 13 = 15060, 17 = 15050, 10 / 40 / 41 = 15020, 100 = 15070; no body is turned. Up to b04ac8d1 the
  sideways walks were turned bodies.
- Tried in scratch with dd69380c: types 2, 3, 33, 37, 63, 50 keys, 70 KB (63 alone: 10 keys, 14 KB). Read back up to 0.4 model units off, the run up to 1.9; all four directions right in every type. Not seen in a picture or a game.
- **Checked as a file** (25 Dec) against the rules of core's loader (218dbd13): accepted with type 15's set on (14,246 bytes, type 63 alone) and with 3, 33, 2 and 37 on too (69,966), x 10 and 11 there for every type.
  Key 64 (the hand's size) is in none of SYM's 75 hold, walk, lying and pick-up motions of classes 0-3 and 13.
- **Core's conditions:** the name `armed_walk.ymb`, in the world's own folder; x 10 and 11 for each type; used for the rooms' own weapons only; only types whose other motions the bank has. Type 63 is number 20417,
  which core's loader takes from `core-armwalk.patch` on. It goes by the type, so all of the rooms' weapons of type 63 stand alike: in SYM only the foam hands and the snowball, all class 1.
- `sym_weapon_motions.write_walk(mod, unpacked, pac11, rooms)` writes the file. Not wired: `build_room.py` / `build_world.py` don't call it yet. The file counts in the online value.

### 2.12 A weapon's number in 2011 (25 Dec; core's find, `weapon-numbers.md` in the shared notes; read in the programs, nothing measured)

2011's own code acts by a weapon's number: 185-201 have their collision marked off, 194 gets one small hit ball instead of its own, 198 and 200 a flag on the balls, 200 and up lack a motion switch.
**Only 160-184 are plain.** Today's sets (`mods_10` and `mods_10b` alike): 201 bat, 200 can, 199 chair, 198 extinguisher, 197 hammer, 196 lid, 195 pipe, 194 hand159, 193 hand160, 192 hand161, 191 hand66,
190 hand67, 189 hand68, 188 hand97, 187 hand98, 186 hand99, 185 sheet, 184 snowball. **17 of 18 are over 184**; on the worst ones `sym_hand159` (194), extinguisher (198), can (200), bat (201, for the switch).
2011's own table (5) and kendo stick (88) are not concerned; the cart is a prop, no weapon.

**So every test of a mod weapon's hit, throw or lying must be played again on the build with core's change**, a pass as well as a fail: V12a, 11, K10 (its snowball alone is plain today), K8, S4 (chair), NB1, G3 with
a mod weapon in the hand, ALL-15. Not concerned: 5, 10, V12.

**SYM's own program** (searched: every read of a weapon's number, CWeapon +0x30, that is compared with one of ours; a number passed on in another way would be missed):

| SYM's number | what SYM does | here |
|---|---|---|
| 4; 7, 8, 9, 148, 149, 150 | the bending (5.2) | not made |
| 95, snowball | made without a part others get (0x174AE0), put down in 15000 by its own update and gone (0x175D34), bursts on a man (0x2FCD58) | by name in our code or not made; no number of 2011's needed |
| 66, 67, 68, 97, 98, 99, 161, 160, 159, hands | **each hand has a standing hold of its own**: act 15020 class 1, track 200, 202 .. 216 for the man, 201 .. 217 for the hand (0x181304) | **lost**: all nine stand in the common hold |
| 5, table | set up, broken, looked for by COM | 2011's own table |

Nothing goes by our 160-201, so SYM asks for no particular number: each of its weapons may have any plain one. The hands' own holds are on the disc and `sym_weapon_motions.py` leaves them out (2.9 said
nothing in 2011 asks for them: true, but SYM does). 2011 stands in 20400 by the weapon's type, one for all nine, so it needs the walk file and core to tell the hands apart: by name, not by number. Open, for 2.3.0.

**Settled by Main (25 Dec):** core switches these special cases off in the code for all of 160-201, the players' own weapon mods too. No fixed numbers, no `place=` in the files; all 42 places are plain then, so
32 folders fit. Not built yet; the rows above are played again on the build that has it.

## 3. What is in the mod

`_hctp_weapons/` holds HCTP's 7 folders, unchanged, and SYM's 11. In one combined mod the same folder names meet, so there is one
copy of each. Together with HCTP's other weapons that is at most 25 of the 42 ids weapon mods share.

## 4. SYM only: what each would need

The user, 24 Dec: all of SYM goes into 2.3.0, this too.

| weapon | today | for SYM's own animations |
|---|---|---|
| foam hands (9) | model converted; held and swung as 2011's microphone (142, type 63) | done as data (2.9). 2011 chooses the act for each button. Code starts 15475 (taken from the stall); 15252 is started by nothing. In SYM the act puts the thing into his hand; here it lies before him and the next press picks it up (`gimmicks.cpp`, `GimUse`) |
| snowball | the same | the same set; the hit and the snow are in `src/sym/snow.cpp` |
| steel sheet | model converted; held as the steel chair (type 3) | nothing for the hold: SYM treats it as the lid. Sounds 84 / 79, the lid's |

HCTP's weapons play `like=`'s motions, not HCTP's own, except the TV and the box. That is HCTP's work and comes along by itself
when its weapon folders and room sets change. A SYM room has no HCTP motion set in its bank.

**HCTP's seven will change before 2.3.0** (hctp-weapons, 24 Dec). The folder names stay. Each gets HCTP's own motions, and with them a model in
HCTP's own frame, `break_hits=`, `damage=` and a motion set in the room's bank: chair and lid 195; bat, hammer, pipe 194; can 225; extinguisher 229.
In a room without the set such a model sits wrong in the hand. So, before SYM takes changed folders:

- each SYM room or world with one of the seven needs its set in the bank: `hctp_weapon_motions.add_sets` in `bank_of` (`build_room.py`), and the
  set built again. It is not called there today;
- the core's rule needs nothing: it asks `HctpInRoom()`, which is true in SYM's rooms too (read in code);
- the bank grows: all six of HCTP's sets are 0.45 to 2.1 MB, and how much a room bank may hold is not measured. Give a room only the sets it needs.

How (hctp-weapons, 24 Dec): `add_sets(bank, game4, pac11, types=(...))` with only the room's types. It reads HCTP's disc.

| weapons | 2011 type, private x | adds to a bank |
|---|---|---|
| chair, lid | 3, 195 | about 0.9 MB |
| bat, hammer, pipe | 2, 194 | 0.1 to 0.3 MB |
| can | 33, 225 | 0.1 to 0.3 MB |
| extinguisher | 37, 229 | 0.1 to 0.3 MB |

Order: TV first (its run also confirms the memory), then chair with lid, cans, sticks, extinguisher. New folders: `mods_b46/_hctp_weapons`.

**Settled (25 Dec): a mod made from SYM's disc alone** keeps the `hctp_` folder names and makes the same sets from SYM's own acts (5.2). The problem was: it has no HCTP disc for these sets, and its seven weapons have HCTP's folder names. The game takes a
folder name once, the first mod's. With HCTP's changed weapons installed beside it, SYM's rooms would get those models without the
motions: held wrong. Why it can work: tracks of both games compared (same keys, lengths, places, turns within 2 degrees; the thrown acts' track 10 not read):

| class | same | differ |
|---|---|---|
| 1 foam hands, 2 sticks | 80 of 80, 63 of 63 | none |
| 3 chair, lid | 85 of 96 | 15130, 15131, 15140, 15141 (SYM has the two pairs' lengths the other way round), 15490 |
| 0 can | 52 of 68 | the weapon's hold (15020 to 15060), 15090, 15100, 15150, the pair acts 15251 / 15252 |

So the sets' models may stay shared where the hold is the same; the can's hold must be looked at first.

`pack_combined.py` stops when the two sets' folders differ, so old and new cannot be mixed by mistake.

**How sure HCTP's weapons are** (hctp-weapons, 24 Dec): the user has played with them in HCTP rooms up to build 40. Nobody reported one
sitting wrong in the hand, but there is no picture of each one either. The user did say "blue chair needs porting" (`hctp_chair`, which
has the steel chair's motions). HCTP's motion set for bat, hammer and pipe (194) is held back until the room bank's memory is
measured; only hctp-weapons switches it on (`BUILT`), as it goes into every set built afterwards.

## 5. Tests

| test | room | proof |
|---|---|---|
| kendo stick: pick up, stand, swing standing and running | 133 (148.8, -397.5) or 132 (143, -389.7) | pictures: one end in the hand, the blade away from him. With `SVR2011_TEST_WEAPON_MOTION_TRACE=1`: 15080, 15020, 15120 with x 44, never x 2 |
| table: pick up, carry, set up, put a man through it | 128 (158, -379) or 133 (117.8, -422.5) | log `has a table - the game's table motions load too`; trace with x 11; pictures standing and broken; no `the steel chair's instead` for grip 11; no `motion banks: this match keeps more` |
| HCTP's weapon (in full: 5.1) | 122: `hctp_lid`, `hctp_can` or `hctp_pipe` | picked up and swung; no `isn't in Mods/Backstage/_hctp_weapons` in the log |
| HCTP's weapon from an object | 133 locker 389 / 386, or 127 box 229 | log `hctp: weapon <id> at (...): made` |
| the shopping cart | sym124 or symcity 124, cart at (21, -475.8). Player from about (38, -458), A at the cart (Y up to exe_s7), 2 s stick up, LB, X, A with the stick up at a man before it, B, take it again, Y; `SVR2011_TEST_HCTP_IDLE1=1` for the first run | log `hctp: fighter 0 takes pushcart10_`; acts 12957, 12953, 12956, 12960, 12961, 12958; `the shopping cart is shoved into him` and a `damage:` note 4 / 4 / 4 / 4; `pushcart10_.. stands at`. Pictures standing and running: both hands on the bar, wheels on the floor, cart in front. No `grip 34`, no `hctp_cart` in the log |
| the cart after a gate (next build) | symcity: push it away, through gate 140, back | it stands at (21, -475.8) again |
| foam hand: lying, picked up, held, swung | 120, `sym_hand67` at (122, -551.1) | pictures: flat on the floor, all of it seen; in the hand by its lower end, the hand upright or away from him |
| snowball: taken from a heap, held, thrown | 134 or 136, a heap | in the hand, not beside it; `src/sym/snow.cpp`'s snow at the hit |
| after the table room: a ring match, then a room without a table | any | no table line in the log, no crash |
| the table after a gate | 133: set it up, leave, come back; again after breaking it | it lies folded at its first place, whole. (Object +212 act, +2584 shape, 0 = whole, +1156 / +1160 type now / real type; read in code, not run) |

### 5.1 The seven shared weapons: list for row V12a (90_testing.md)

Only row A is played. Row B below is for reading: rooms from SYM's disc alone are no release case and get no more tests (Main, 25 Dec).

**Play again on the build where core switches the number rules off (2.12): all seven sit on 195-201 in today's sets, so neither a pass nor a fail of a hit or throw counts for good.**

**What the two sets are**

| | row A | row B |
|---|---|---|
| set | the player has both discs: `SYM_HCTP_WEAPONS` set, or the combined package | SYM's disc alone: `SYM_HCTP_WEAPONS` unset at the conversion |
| models of the seven | HCTP's copies, made from HCTP's disc | SYM's own, by the same recipe, as `sym_chair` .. (2.8) |
| motions | **2011's**, of the weapon in `like=`: neither HCTP's nor SYM's | the same, 2011's |
| breaking, damage | with aead6c22: don't break, but **leave the hand after 4 hits** with an exe before 0de2a454 (5.1); sets before it, up to `mods_9t` and `mods_b47d`: break after 4 hits; damage of `like=` | the same manifests |
| hit and drop sounds | SYM's, by the room's `wepse` lines, once sym-audio's are in | the same |
| cart | motions from HCTP's rooms | SYM's own motions (2.6) |

So in both rows the hold, pick-up and swing should look like **2011's** weapon of that kind, not like SYM's. SYM's own motions come when HCTP's types are switched on (5.2).
Row A passes for the look of the weapon and for the steps working, not for "moves as in SYM".

**Where, how, what**

Buttons, 2011's own: **A** picks up, **X** swings, **B** drops. The cart in the merged build (exe_m2): **A** takes it, **B** sends it off (12958), **Y** just lets go, no motion of its own.
Three rooms cover all seven. Positions are x, z; the drop is the last step in each.

| weapon | lies in (first = to use) | grip | `wepse` hit / drop | expected when held (2011's hold, not seen yet) |
|---|---|---|---|---|
| `hctp_chair` | **125** (145, -380), not with six men; 127 (163.9, -374.3); 129; 132 (93, -426.7); 133 from locker 386 | 3 | 84 / 79 | folded, blue, as 2011's steel chair |
| `hctp_bat` | **125** (125, -392); 129 (160.3, -468.1); 134 (65, -532) | 2 | 9 / 72 | by the thin end, as 2011's sledgehammer is held |
| `hctp_can` | **125** (85, -376); 122 (215, -387); 126 (124.9, -330) | 33 | 84 / 79 | in both hands, upright |
| `hctp_extinguisher` | **125** (95, -368), not with six men; 122 (65, -532); 133 (93.8, -383.5); 127, 128, 129 from a box or cart | 37 | 74 / 74 | base down, hose up |
| `hctp_lid` | **122** (185, -357); 125 (105, -388); 126 (144.9, -342) | 3 | 84 / 79 | flat side to the man he hits, as the chair |
| `hctp_pipe` | **122** (35, -327); 126 (84.9, -337); 128 from shelf 252 | 2 | 80 / 78 | by one end |
| `hctp_hammer` | **134** (35, -327), nowhere else | 2 | 80 / 80 | the head away from him |

**The five steps**, with `SVR2011_TEST_WEAPON_MOTION_TRACE=1` and `SVR2011_TEST_SOUND_LOG=1`:

| step | in the picture | in the log |
|---|---|---|
| 1 pick up | he bends down, the weapon is in his hand and not beside it; nothing is left on the floor | act 15080, then 15020 or 15030, on the grip type of the table above. Never `the steel chair's instead`, never `isn't in Mods/Backstage/_hctp_weapons` |
| 2 swing at the air | the weapon stays in the hand through the whole swing, two pictures | 15110, 15120 or 15150. No sound of the weapon |
| 3 hit a man | he reacts and loses strength; the weapon stays whole | a strike act, and `hctp: se <hit>.0 room ...` with the number of the table |
| 4 hit him **six times in all** | still whole, still the same model, **still in his hand**. Without `break_hits=0` in its `manifest.txt` it breaks after 4. With it, it leaves the hand after 4 with an exe before 0de2a454: write that down as the known fault, pick it up again and go on | no drop without B being pressed (known fault: motion 15000 after the 4th hit) |
| 5 drop | it falls and lies on the floor, not in it (2.7: up to 0.7 off is right); it can be picked up again | 15160 / 15170; `hctp: se <drop>.0` **once**, not at every bounce |

A set without `wepse` lines plays 2011's sounds instead (`sound event: weapon_...`): the sound half is then **not run**, not failed.
A sound in the log is a call, nobody has heard it.

**What "broken" means**

- **In SYM no weapon a man carries ever breaks, but for the table** (read in the program): its breaking code (`CWeaponEvent`) is given to weapon 32 only, the arena's ring steps.
- **They bend instead** (`CWeaponChairBend` 0x17A980): the drawn model only, the hits stay the same. Backstage weapons get it too.

| weapon | in SYM | here |
|---|---|---|
| chair | in act 15121 10 degrees more **an update**, so 50 after five; straight again when it stands (15010) | never bends, as HCTP's own chair (5.3) |
| lid, pipe, steel sheet, kendo stick | 5 degrees a hit, up to 9 times (the hits that count: 5.3) | never bends |
| can | one part of it shifts, 0.1 more at each hit, up to 9 times | never bends |
| bat, sledgehammer, extinguisher | nothing | the same |

- **Here:** all seven copy a 2011 weapon with "4 hits to break". Breaking is a **fault against SYM and HCTP alike**. Potential fix: `break_hits=0`, which HCTP's
  converter writes since aead6c22 (hctp-weapons, branch `hctp-full-fix`; it must be in the line the set is made from).
- **`break_hits=0` is only half of it** (hctp-weapons, 25 Dec, `re_weapons.md` 4.1m, c7a35c5b): 2011 (`sub_82281EA8`) never breaks such a weapon but takes it out of the hand
  at the fourth hit; seen in their test with HCTP's TV. By the same code it hits all of SYM's: the seven, the sheet, the foam hands and the snowball (count 0 in 2011's record 142).
  **Potential fix, not run:** core's 0de2a454 (`weapon_mods.cpp`; it replaces 171e79b9's room rule and 8d62b89d's key `drop_hits=0`, which is no longer read). A weapon from
  `Mods/Backstage/_hctp_weapons` with break count 0 is not let go: the seven and all 11 of SYM's own. 2011's own weapons, so its table and kendo stick too, and the player's mods stay as in 2011.
  In the log: `weapon mods: <folder> stays in the hand after <n> hits`. **`break_hits=0` is still needed:** a weapon without it breaks after 4. Where HCTP's weapon folder is copied
  (`SYM_HCTP_WEAPONS`), an old folder has no such line; the converter says so if its text is old.
  Whether SYM itself ever takes a weapon away by its hits has not been read; only that it doesn't break.
- 2011's own table and kendo stick break as in 2011: the user's choice.

The cart is row V12, with HCTP's motions.

### 5.2 Made ready, written, not built into a set

- **Out of date since 26 Dec: `LIT_BY_CODE` is on in the converter (b9eb51ba, HCTP's 8ca009a6; 2.8).** Up to then: **At the single remaking only `MIP_CHAIN` is switched on, for both games; `LIT_BY_CODE` stays off** (Main, 25 Dec, by a played pair on m4: with all texture levels HCTP's lid, can and hammer are grey, without them black).
  Order: HCTP's weapon folder is made anew first, then SYM's sets.
- **`MIP_CHAIN`** (hctp_weapons.py, 5ec47dd1, `hctp-full-fix`, not merged here yet): every texture level down to 1 x 1. SYM's own 11 get it without a change here, they are written by `hctp_weapons.pack`; not run with the switch on.
  The cart doesn't: `build_room.py` writes its textures with the room's.
  The manifest doesn't tell whether a folder of HCTP's has the levels, so `sym_weapons.outdated` reads the textures too and stops at a folder that doesn't fit the switch (tried 25 Dec: today's folder passes with it off, is refused with it on).
- **`made_with.txt`** beside HCTP's weapons (4a17064f, `hctp-full-fix`, not merged here yet): the converter's switches at the making. `sym_weapons.outdated` compares it with `hctp_weapons.made_with()` as soon as that is there; no file = an old folder, refused.
- **SYM's lights on men and weapons are in the camera's space, as HCTP's** [C, 25 Dec, for `hctp_weapons.SEEN_LIGHT`, 457dab04, off]: `CLight::Update` 0x15BD00 copies `world_view` (0x4ED880), transposes it (0x15BD5C) and turns
  each of its three directions by it (w = 0) before `SetLightVector` (0x15BDB0). `CChar::Draw` (0x153170) and `CWeapon::Draw` (0x175E60) both call it. `SetBGLight` 0x144650 sends the room's three directions as they are.
  Exceptions: the light's +0xA4 = 1 takes the room's light; only `MakeStgObj` 0x14CBE0 sets it (objects of the room), the constructor clears it. A weapon of class 171 calls `SetBGLight` afterwards; SYM has none among ours. `GetGameLight` 0x15BB60 has no rule for distance (HCTP's makes light 1 stronger past 500).
  So the switch is right for SYM's own 11 too. Worked out for lights x 0.5, ambient x 0.75, colour before the texture and the x 2: rooms 120, 121, 132 x 1.22; 130, 131 x 1.13; all others between x 0.97 and x 1.07.
  Every other source of the men's directions goes through `Update` too, so nothing is in the room's space (asked by core for men-light-camera.patch, 25 Dec) [C]:
  * a room's records: `SetStageLight` 0x13EFD0 -> `CMotionLight::Action` 0x135A90 -> g_GameLight -> each man's own light (`GetGameLight`), the same code for every room;
  * the lamps: `CAreaLight::Action` 0x150240 mixes colour and direction in the man's own light (+0x20, +0x60), before `Update`. It goes through the 8 men only: a weapon never gets a lamp's light;
  * the alarm: `cbCRedFlash2::MainAction` 0x254FB0 writes the ROOM's three directions (copied from g_GameLight +0xC0 by its constructor) over the men's in g_GameLight +0x40, and `Update` then turns them as if they were the camera's.
    Open [L]: the room's records write the same place each update; which of the two comes last is not read.
- **`light=code`** in the manifest (54b87ee5): stays in the source for SYM's own 11, behind `LIT_BY_CODE`, so it is never written while that is off. It is what the core's own weapon light (79d81420) would ask for.
- **The seven in a SYM set are HCTP's own files**, copied unchanged (2.8, the default). From SYM's disc alone the models are SYM's; the manifests are still HCTP's text, written by its own function (`hctp_weapons.manifest`).
- **Steel sheet, foam hands** (only SYM's, one copy): all with `break_hits=0` and `damage=2.0` (the snowball: the first only). `damage=` seems to do nothing, next point.
- **Strength, a known difference (corrected 25 Dec; "12 a body part" was wrong):** backstage in SYM a weapon adds nothing. A swing takes the act's own 4 a body part
  (`tblDefAtk`: 15110 to 15160, 15250, 15251, 15550 to 15554, 15560 to 15564; 15555 and 15565 head and body only; 15261, 15271, 15281: head 20). `CCharExSetAtk` 0x17F080
  makes it three times as much only where rule byte 0x1D is set (0x17F1EC), and that is 0x80, off and fixed, in all nine backstage rules (`RuleDat` 0x38CBB0, rows of 0x3D
  bytes). HCTP has no such test: 12, lid and can 6, hammer 24.
- **`damage=` seems to do nothing in 2011.** No code found that reads the record's f32 at +8 (a search of the program's text, not a proof). Measured in hctp-weapons' logs of
  mods_b47d: act 15121 takes 9 a part with the TV (2.0) and 9 with the box (1.0). What 2011 takes now for 15110, 15120 and 15150 is 9 to 13 of 120 a part. So SYM's strength
  (and HCTP's) has to be put into the blow's own record as the act starts, by room: **not written**, the core's files.
  Read again 29 Dec: still so in build m35. `BlowParts` (`weaponuse.cpp`) gives HCTP's rooms their amounts; `HeldOwn` is 0 in SYM's, so a swing there keeps 2011's 9 to 13 instead of 4. The 'blow' lines cover
  acts 3000 to 3999 only. **The core puts SYM's in for m36** (Main's yes), from this table, read twice from the program:

  | acts | rows of `tblDefAtk` 0x388D70 | word at row + 4 | head / body / arms / legs |
  |---|---|---|---|
  | 15110, 15115, 15120, 15130, 15140, 15150, 15160 | 0x38C988, 38C994, 38C9A0, 38C9AC, 38C9B8, 38C9C4, 38C9D0 | 0410410E | 4 / 4 / 4 / 4 |
  | 15250, 15251 | 0x38C9DC, 38C9E8 | 0410410E | 4 / 4 / 4 / 4 |
  | 15261, 15271, 15281 | 0x38C9F4, 38CA00, 38CA0C | 00000514 | 20 / 0 / 0 / 0 |
  | 15550 to 15554 | 0x38CA18, 38CA24, 38CA30, 38CA3C, 38CA48 | 0410410E | 4 / 4 / 4 / 4 |
  | 15555 | 0x38CA54 | 0000410E | 4 / 4 / 0 / 0 |
  | 15560 to 15564 | 0x38CA60, 38CA6C, 38CA78, 38CA84, 38CA90 | 0410410E | 4 / 4 / 4 / 4 |
  | 15565 | 0x38CA9C | 0000410E | 4 / 4 / 0 / 0 |
  | 15730 | 0x38CAA8 | 0410410E | 4 / 4 / 4 / 4 |

  Rows of 12 bytes, the act in the first word's low half. The four amounts are 6 bits each from bit 6 up: `AddHp` 0x230C18 to 0x230C60 takes just these from the four parts, times the ability percent. The lowest 6 bits
  (14, 20) are never taken from health. No row, so the blow's before stays: 15111, 15116, 15121, 15131, 15141, 15252. The weapon itself changes nothing.
  In a log: `damage: fighter N's act 15120: H / B / A / L, M for the meter`. Right is 4 on the part struck and 0 on the rest, in a pair act 4 on each (two men with the same values; else 2 to 8).
- **SYM's units** (read 25 Dec, `SetDamage` 0x1632E0, `AddHp` 0x230B00, `CCharHp` 0x22FFD0): full health is 120 a part and a small number of the man's own on top (a table
  filled at run time, 0x456BFE, 4 signed bytes a man: values not read). 2011's logs show 120 a part too, so one point is one point.
  - Loss = value x percent / 100, down to a whole number, at least 1 if the value isn't 0; health stops at -100. Percent by ability 1 to 5, attacker down, defender across, table
    0x3A0000 - 0x5CD0: 100 90 80 70 50 / 120 100 90 80 70 / 140 120 100 90 80 / 160 140 120 100 90 / 200 160 140 120 100. The ability kind is record byte 2, bits 0-1: 3 for all
    weapon swings. Two equal men: 100. So a swing takes 4 of 120, 2 at the least and 8 at the most.
  - **In a free swing only the part that is struck loses it**, not all four (15110, 15115, 15120, 15130, 15140, 15150, 15250, 15260: key 87, live hit frames): the mask is `tbl_parts` 0x388230 [body ball hit] (1, 2 2, 4 4 4, 8 8 8, 16 16 16, 32 32 32, 64) against `bit_parts`
    1 / 2 / 12 / 48 for head / body / arms / legs. For a held weapon the collision picks the ball (`CWpAtari::Ateta` 0x1780C0). 2011 takes the same from all four.
  - **In a pair act all four parts lose theirs**, once, at the motion's key 86 (`Da` 0x15C2F0, mask 255): 15111, 15116, 15121, 15131, 15141, 15251, 15252 with the blow before's
    record (4 each), 15261, 15271, 15281 with their own (head 20, the rest 0), and 15490, 15530, 15540, 15550 to 15555, 15560 to 15565. Read from the bank (`TAG.bin`); two acts
    (15180, 15190) don't read. HCTP the same (`re_play_rules.md` 13.4, a3290ff4).
  - A thrown weapon has HCTP's slip: attacker = the man hit, value = his own last attack, part = the weapon's slot (+0x1C0), not where it lands.
  - **SYM's whole rule for a thrown weapon is HCTP's** (read 25 Dec in SYM's program, not seen in play): throw 15090 / 15100, start speed (0, -0.3, -1.5) turned by the throw,
    x 0.98 along per tick (0x1770a0, 0x175c84); the man hit is his own attacker (0x17821C -> 0x163550); a reversal catches it (15476); a man with a weapon keeps it (15500 on);
    parts 10-12 -> 410, 13 -> 411, 2-3 from the front -> 400, else 300 (1 in 16: 330), from behind 370 / 380, sides 390 / 391, running 350 / 420 (0x163110). The direction is a
    fixed one in the room, because attacker and victim stand on one spot. So `HitByThrown` in core's `weaponuse.cpp` can serve SYM as it is; only the swings differ (4 a part, not 12).
  - The snowball has no rule of its own for the hit: same path, so 330 / 380 by the side it comes from and a fixed 4 (`src/sym/snow.cpp`) is not SYM's. Its own is the landing: it goes
    to 15000 and melts (0x175d38).
  - **The slot is the weapon's row in the room's whole object list** (`MakeStgObj` 0x14CBE0 gives every row of 50000 the first free place in `g_pWeapon`, doors and fixed things
    too). So room 27's sheet is 2 (body), and room 32's chair and kendo stick are 5 and 6 (arms). For the core's thrown weapon (`weapon_slots`, `weapon_spheres` in `hctp.txt`,
    HCTP's 801218a5): `sym_weapons.slots_line(stage)`, listed for all rooms, and `sym_weapons.spheres_lines(unpacked, pac11)`: run 25 Dec, 18 lines, twice the same (it asks the converter for the place; the first form left out the extinguisher's turn). Lid, can, extinguisher and hammer come out as HCTP's own lines. Pipe: other balls on the disc. Bat (0.91 along, 0.2 aside) and chair (0.05) differ rightly: SYM's model lies otherwise in its own space (2.8). Neither is written into a set: that
    is `build_room.py` / `build_world.py`. Not covered: with six men or more the rows with `h` aren't made and later ones move up (weapons: room 25 only).
- **SYM's own motions for the seven and the sheet** (`sym_weapon_motions.add_shared`): from SYM's acts, so without HCTP's disc, under HCTP's private numbers
  (195, 225, 194, 229). They stay out until HCTP's converter names their types in `BUILT` (today only 15). Model and motions then change in the same
  conversion. SYM's rooms use them in the combined mod too.
  Checked by files (25 Dec; every key read back, no act mixes the two games' tracks 0 to 2), nothing played:

  | type | weapons | keys of SYM's / of 2011's | bank grows by |
  |---|---|---|---|
  | 2 | bat, hammer, pipe | 60 / 61 | 151 KB |
  | 37 | extinguisher | 59 / 27 | 93 KB |
  | 33 | can | 83 / 48 (one jump, to act 227, dropped) | 304 KB |
  | 3 | chair, lid, sheet | 93 / 197 | 846 KB |

  An act for which 2011 has a man's or weapon's track and SYM none (the can's 15905) stays 2011's whole. In acts only 2011 has, 2011's weapon track meets a
  model in SYM's frame: it will sit a little off there. `bank_of` (`build_room.py`) calls it.
  **When HCTP adds a type to `BUILT`** (hctp-weapons tells sym-weapons, who tells sym-rooms): 1. a new hash in `TRIED` of `sym_2011.py`, or every player gets a
  wrong "your files differ" warning; 2. the larger room bank measured in a game, up to 1.4 MB more; 3. SYM's sets made anew.
  With both discs models, motions and walk are HCTP's (2.8), so the grip is HCTP's.
- **Out of date since 26 Dec: `LIT_BY_CODE` is on in the converter (b9eb51ba, HCTP's 8ca009a6; 2.8).** Up to then: **Not taken (Main, 25 Dec; 5.2): `LIT_BY_CODE` stays off, the texture levels cure the black weapons.** What was read about it before: (`hctp_weapons.LIT_BY_CODE`, 669b938b and 3c2d3f93 on `hctp-full-fix`, off; 80_effects.md 4.7). By reading, 25 Dec: all 18 converted weapons (the shared
  seven; the sheet, nine foam hands and the snowball) are made by `hctp_weapons.model()`, so all follow it and no switch is needed here. The seven are **copied** when
  `SYM_HCTP_WEAPONS` is set, so HCTP's folder must be made anew after the flip and before SYM's sets, or they keep the painted light. Not covered, rightly: the shopping cart
  (`sym_weapon_cart.model()`, its own painted light) and room 32's furniture are props, not weapons, so the core's half gives them no light and theirs must stay. The table and the
  kendo stick are 2011's models.
  With 3c2d3f93 the models carry their own material too, and the two discs' differ (sym-effects: the chair's lights / ambient 0.5 / 0.75 in SYM, 1.0 / 0.27 in HCTP). After the flip chair, bat
  and pipe still differ (2.8's table); lid, can, extinguisher and hammer become equal.
- **Not done: bending.** Our models are one stiff piece. It needs models with a second part and code that turns it: 5.3.

### 5.3 The foam hands' own holds and the bending: how both games do it (27 Dec, read in both programs)

**The holds.** [C] SYM `CCharExActCase::ActionLink` 0x18128c to 0x1813d4, HCTP the same at 0x1db17c to 0x1db254 (HCTP's converted rooms have no foam hand). When the weapon follows its man
and his act is 15020, the weapon's number picks his track: 66, 67, 68, 97, 98, 99, 161, 160, 159 = 200, 202 .. 216, and the weapon's is that + 1. Only the stand: walks, run and every blow are the common ones.
**They are gestures, not quiet holds:** each goes round every 3.3 to 12.2 seconds while he stands, by itself, no button. Hands 98, 99 and 159 also move his place (159: 19 units on and 78 degrees to his left).

- On SYM's disc (`TAG.bin`, 15020 class 1): the man's tracks 200 .. 216 have 146, 141, 145, 151, 181, 150, 108, 234 and 371 frames, 38 KB in all; the common hold has 27.
- **The weapon's tracks 201 .. 217 are the common hold's track 1, value for value** (one key). So the grip doesn't change and only the man's motion is needed.
- 2011 stands in 20400 by the weapon's type. All nine are type 63 (number 20417), so the file needs a stand for each hand and the core has to tell them apart by the weapon's name.
- **Written, not seen in a game:** `sym_weapon_motions.py`, `hand_stands` (motions 20418 to 20426, each with its own length) and `stand_way_lines` (the way of 98, 99, 159 for `hctp.txt`). Checked by file:
  every frame of the nine clips within 2.11 units of SYM's pose (limit 3). SYM's end mark goes back to frame 4 to 13, not to 0, so what lies before is played once in SYM and left out here [ours].
- **On by default since 29 Dec** (sym-rooms; `SYM_HAND_STANDS=0` turns them off): the Mod Maker's run for a player passes no `SYM_` setting on. An older core refuses the whole walk file, so only for a set played with exe_m17 or later (core 7dbbea17, 1919e1bd). To come: the lines in `build_room.py` (sym-rooms), 161's sound (sym-audio; 66 is silent backstage in SYM too).
- Open for the game: does 2011 turn a standing man to his opponent by itself, against 159's own turn?

**The bending.** [C] `CWeaponChairBend`, SYM 0x17A980, HCTP 0x211A90: the same rules in both. Every weapon gets it (`MakeWeapon`), but it works only if the number is on its list **and** the model has the bone it looks for.
The fixed index 1 or 3 counts the bones by name (`tblSD3WEP` 0x387ED0: root, bone01, bone02, bone03 ..), so it is bone01 or bone03.

| weapon | what turns | SYM's model | HCTP's model |
|---|---|---|---|
| lid 8, sheet 149 | bone01 round z, 5 degrees a hit, 9 at most | has it (both) | lid: the same model; no sheet |
| pipe 148, kendo stick 150 | bone01 round y, the same | has it | pipe has it |
| can 9 | bone01 moves 0.1 along y a hit, 9 at most | has it: the lid's plate, 7 corners | the same model |
| bat 7 | counted, nothing turns | has a bone01 | has a bone01 |
| chair 4 | bone03 round z, only in 15121 (below); blows don't count for it | has it | **no bones: HCTP's chair never bends** |

- **Which hits count** (`CWpAtari::Ateta`, SYM 0x1780C0, HCTP 0x20F130 on): the weapon is in a hand, it plays the same act as the man, it touches something that is no weapon, and the man's act is the same
  after the hit is dealt with. So a swing that turns into a pair act doesn't bend it, and a thrown one doesn't either.
  "No weapon" means a man: only men (0x15F480) and weapons (0x177C70) are ever given hit balls (`CAtari`).
- It is drawn only; the hit balls stay.
- **15121 and 15010 are for every weapon that has the part, not for the chair alone** [C, read again 29 Dec: SYM `ActionLink` 0x17AB00, HCTP 0x211BF0; neither asks for the number]. In 15121 each update makes
  the count one more while it is under 5 and sets the turn to **10 degrees x the count, round z** (the pipe too). In 15010 the turn is the model's own again and the count 0. The core's rule (52ee1403) is the right one.
- The corners belong to one bone each (no blending), and the bone's place is the hinge.
- With HCTP's weapons in SYM's rooms (the user's choice) **four weapons are left: lid, can and pipe in both games, the sheet in SYM**. The chair is HCTP's, the kendo stick 2011's.
- **29 Dec:** HCTP's lid, can and pipe have the node `bone04` for it from 9d4fb46d on (`hctp-full-fix`; the core's choice, not played). `sym_weapons.outdated` refuses HCTP's packs without it as soon as that commit is merged here
  (written, not run). **SYM's own sheet has no such node yet:** `W.pack` in `sym_weapons.build` would have to be given `bend='bone04'` for 149, and the core has to turn it as the lid.

## 6. State

| item | state |
|---|---|
| mapping, HCTP's folders copied, SYM's 11 converted | run into a test folder; all 17 sets' names resolve and are loaded |
| kendo stick, HCTP's weapons | data only, works with a build that has the rooms; not seen in a game |
| table | written, syntax-checked, not built |
| shopping cart | in `build_room.py` (f691c70c). Room 124 built with it into a test folder (24 Dec): prop, 21 motions, five textures and sound rows there, the room's other objects the same as in `mods_6`. Comes with `mods_7`. Its return after a gate: the merged branch's room reset (2.6), not built. Not seen in a SYM room |
| the seven shared weapons in play, both kinds of set | never played: 5.1 |
| foam hands and snowball: quarter turn, SYM's own motions | converted into a test folder, checked by numbers; in no set yet, not seen in a game |
