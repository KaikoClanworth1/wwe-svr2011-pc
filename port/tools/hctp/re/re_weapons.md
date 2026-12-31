# HCTP's backstage weapons with their own animations (plan, 23 Dec)

For the user's point 4 of 23 Dec ("TV acts like a trash can ... correct animations for the TV and other HCTP weapons
fully working and added as proper mods"), point 8 of 22 Dec ("weapons need fully porting over", "Blue chair needs
porting", nothing spawning at random) and point 3 of 23 Dec (a carried weapon hidden in the door scene).

Tags: [C] read in data or code, [L] likely, [G] guess. "Proven" below means shown in a played test; nothing here is yet.
Lists are made by `port/tools/hctp/hctp_weapon_acts.py <disc> [--pac11 <game>] [--class n] [--events]` (from the disc;
it writes nothing of it).

## 1. What a weapon class is, in both games [C data]

HCTP and 2011 are one engine line and keep weapons the same way.

| | HCTP | 2011 |
|---|---|---|
| settings | M.PAC WPON/PROP, text: `{model, class, sound, sound, 5 x (x, y, z, r)}` | bgEtc STG/WPON 0x9C41, 0x68-byte records: model, type, hits to break, weight, damage, 5 spheres, sounds |
| model number | weapon id x 10 + variant (TV 530 = weapon 53) | pack id x 10 + variant |
| motions | M.PAC MOT/GAME bank 4, key = act << 16 \| class << 8 \| track | m.pac MOT/WEAP, WEAT, WEPB, WE00: one bank per type, key = act << 16 \| type << 8 \| track |
| tracks | 0 the man, 1 the weapon; with a victim 1 the victim, 2 the weapon | the same (2K24 chat's trace: 15121 sets y 0 attacker, 1 victim, 2 weapon) |
| the hold | (15020, class, 1): one key, bone 0's turn + the root's place, events `06 0c bc` | (15020, type, 1): the same form, events `06 00 bc` or `06 00 b8 02` |

2011's table descends from HCTP's: 2011 model 330 "steps top", type 15, has spheres (2, -0.4, 1.9, 3.1) ... - HCTP's
row 330 to the digit. So a class number means the same family of code in both. What changed is which numbers exist
(2011 moved the trash can to 33, the extinguisher to 37) and which a match loads:

| bank | when | types with motions |
|---|---|---|
| WEAT | plain match | 2 3 4 12 15 57 |
| WEAP | Extreme Rules | 2 3 4 12 14 15 30 33 35 42 43 44 45 46 57 63 |
| WEPB | backstage | 2 3 4 5 14 30 33 37 44 45 46 61 62 63 |
| WE00 | never loaded by a match | all of them, 58 too |

**Why the TV is a trash can today:** HCTP's TV is class 15. 2011's type 15 (the steel steps' top) has no motions in a
backstage match, so `hctp_weapons.py` gave it like=63 (trash can, type 33). Same for the cardboard box. The locker
door (class 11, HCTP's table family) went to the chair for the same reason (2011's table, type 11, has no carried
motions at all).

## 2. HCTP's weapons in rooms 30-36 [C data unless tagged]

Placement and triggers are re_play_rules.md 8.2 (hctp-rules); class, sounds and spheres are WPON/PROP.

| weapon | HCTP name | class | sounds | spheres (x, y, z, r) | rooms: how it appears |
|---|---|---|---|---|---|
| 3 | aluminium trash can (model 30; our "lion head" name is wrong [L]) | 0 | 84, 79 | (1.5, 0, 0, 3.5) | 36 placed |
| 4 | pipe chair (the blue chair) | 3 | 84, 79 | (-2, -3.5, 0, 3.5) (1.5, -3.5, 0, 3.5) | 32: shelf item 466, whip / fall 660 |
| 7 | bat | 2 | 83, 72 | (-2.4, -1.5, 0, 2) (2.1, -1.5, 0, 2) | 32: shelf item 465 |
| 8 | aluminium lid | 3 | 84, 79 | (0, -3, 0, 3.4) | 30, 34, 35 placed |
| 9 | aluminium trash can | 0 | 84, 79 | (1.5, 0, 0, 3.5) | 30 x3, 34, 35 placed |
| 10 | shopping cart | 4 | 32, 0 | (0, -4, 0, 4) | 34, 35 placed (a pushed prop in the port: done) |
| 12 | display (Times Square) | 2 | 83, 76 | 4 spheres r 3.1 | 33: shop windows 550, whip |
| 13 | fire extinguisher | 13 | 74, 158 | 4 spheres r 1.9 | 34: object 610 |
| 35 | motorbike | 9 | 29, 29 | 4 spheres r 5 | 31 placed (a ridden prop in the port: done) |
| 52 | tire wheel (hubcap) | 16 | 84, 79 | (0, -3, 0, 3.4) | 34 placed x2 (33's package has the model) |
| 53 | **TV** | 15 | 86, 77 | (0, -3, 0, 3.0) | 32: TV stand 435, whip or the wall breaking |
| 55 | locker door | 11 | 127, 128 | 3 spheres r 3.5 | 32: lockers 400, whip / 660 |
| 56 | cardboard box | 15 | 117, 117 | (0, -0.5, 0, 3.5) | 30: cardboard 202, whip / running strike |
| 57 | drum (barrel) | 0 | 116, 116 | (1.5, 0, 0, 3.5) | 30: drums 218 |
| 102 | HHH hammer | 2 | 80, 74 | (-1, -1.5, 0, 2) (-5, -1.5, 0, 2) | 31, 34, 35 placed |
| 148 | iron pipe | 2 | 80, 78 | (-3, -3, 0, 3.5) | 30: pipes 209; 32: pipe stands 468 x2 |

Damage, hits to break, the throw and what each button does: asked of hctp-rules (message of 23 Dec); the answer
goes into re_play_rules.md and a line here.

### 2.1 Acts per class (man track 0 / weapon track 1 / third track 2; frames) [C data; meanings L or G until hctp-rules answers]

Every class has: 15000 (the weapon standing), 15020 (hold: the man's idle with it, track 1 the grip key), 15030-15060
(walk with it, four ways [G]), 15070 (run with it, `WeaponDash` [C]), 15080 (pick-up), 15090 / 15100 (put down / let
go [G]), 15110 and 15120 (two strikes, `DagekiWeapon` 15110..15150 [C]), 15150 (running strike), 15160 (loose in the
air [C]), 15170 (landing), 15180 / 15190 (thrown, with a track 10 [G]), 15250 (the class's special: the cart's push,
the extinguisher's spray [C]), 15251 / 15252 (a three-track pair act: man, victim, weapon), 15490 (pair act), 15500-15502.

| class | weapons | its own acts beside those |
|---|---|---|
| 0 | cans 3 / 9, drum 57 | 15122, 15330, 15430, 15460, 15470, 15476, 15601, 15602, 159xx (the can put over a man's head [G]) |
| 2 | bat 7, display 12, hammer 102, pipe 148 | 15130, 15140 (two more strikes), 15330, 15430, 15470, 15471, 15476 |
| 3 | chair 4, lid 8 | 15010, 15111 / 15121 / 15131 / 15141 (the strikes' connects), 15115 / 15116, 15130, 15140, 15260-15281 (three pair specials), 15330, 15430, 15470, 15471, 15476 |
| 11 | locker door 55 (and tables) | 69 acts: the table's set-up and breaks 153xx, 155xx, 156xx, 157xx; 15740 / 15750 |
| 13 | extinguisher 13 | no 15120; 15330, 15430, 15470, 15476 |
| 15 | **TV 53, box 56** | 15331, 15430, 15470, 15476; no connect acts (15111 / 15121): a class-15 strike is a plain strike |
| 16 | tire wheel 52 | as 3 without the chair's 15010, 15115 / 15116, 15260-15281, 15471 |

Class 15 against 2011's own type 15 (WE00), man track frames:

| act | HCTP | 2011 | | act | HCTP | 2011 |
|---|---|---|---|---|---|---|
| 15020 hold (weapon key) | 1 | 1 | | 15180 | 27 | 72 |
| 15080 pick-up | 8 | 44 | | 15190 | 26 | 82 |
| 15110 strike | 46 | 59 | | 15250 | 25 | 75 |
| 15120 strike | 25 | 45 | | 15251 | 75 | 28 |
| 15150 running strike | 38 | 92 | | 15490 | 55 | 136 |
| 15160 / 15170 | 8 / 19 | 8 / 14 | | 15500-15502 | 15 | 14 |

2011-only for type 15: 15081, 15082, 15086-15088, 15111, 15121, 15256, 159xx (throws). HCTP-only: 15030-15070,
15090, 15100, 15252, 15430, 15470, 15476. So HCTP's TV is quicker and simpler than 2011's steps: its animations are
different data, not the same clips. The chair is closer: 15115 / 15116 have the same lengths in both games
(46 / 45 and 48 / 39 / 48 frames) [C], the rest differ.

The hold keys differ too, because the models' own frames differ: HCTP's class-15 hold puts the root at
(2.68, -5.27, -1.69), 2011's steps at (-1.45, 7.84, -5.08). **So an HCTP weapon played with HCTP's tracks must keep
HCTP's model frame**; today `hctp_weapons._fit` moves each model into its like= weapon's frame, which is right only
for the like's tracks.

## 3. 2011's mechanism: what the 2K24 chat has (read on its branch; its answer to my questions is awaited)

Source: `port/docs/K24_WEAPON_MOTION_DESIGN.md` and `port/tools/k24_weapon_motions.py` on branch `wwe2k24`
(worktree `.claude/worktrees/peaceful-payne-0e2cce`), test aids on `k24-weapon-x` / `k24-motion-trace`.
Status there on 23 Dec: design agreed with Main, Python side written, **no game code yet**, nothing merged.

- The setter `sub_82396E80(object, id, x, y)` gives a man or a weapon a motion key; x is the held weapon's type.
  The lookup `sub_823941F8(banks, id, x, y)` (hooked in superstar_mods.cpp) searches the match's bank list; the
  port's own search then finds keys added after the stock ones (`FindInUnsortedBanks`), which is how move packs
  add motions.
- A type with no bank in the match plays the steel chair's (grip fallback, superstar_mods.cpp, merged): the
  dumbbell floated 27 cm from the hand for that reason.
- Its design for a mod's own motions: the mod's folder has `motions.txt` (`base like` + `motion <id> <y> <frames>
  <file>`); the keys are merged into the bank files at install under a private x (128 + n); at match time the setter
  hook turns x = the like's type into the weapon's private x, so the object's +216 carries it and every later lookup
  (length, events, follow-up) asks with it. Base = 2011's own keys of the like's type from the **player's** WE00,
  copied at install (game data is never in a shared mod); own keys replace base keys of the same id and track.
- Its limits: a mod can only replace ids its like's type has (the "is there such a motion" checks run with the like's
  type); x is one byte; about 170 functions compare +216 with fixed numbers (none in 128-199 found, range checks not
  read); hold keys come in two forms, the tool writes one; a bank's event-size table must agree at a copy; the weapon
  track of a one-person act is y 1, of a pair act y 2.
- Measured there in game: X at 10 units = plain strike 15120 (victim 381, -10); at 7 units the pair 15121 (-21);
  A again = drop (no motion, man to 20500).

## 4. Plan

### 4.1 How HCTP's sets get into the game (one mechanism, the 2K24 chat's keys)

The HCTP rooms build their own motion bank already (the room's GMGB bank: 2011's 78PK + HCTP's 12xxx acts, the
cart's class-4 acts as 12950+, `build_room.ride_keys`). The weapon sets go the same road:

1. **Data** (mine): for each 2011 type T that an HCTP class goes with, the room bank gets a full set under the
   private x **0xC0 | T** (207 for type 15): base = 2011's own keys of type T from the player's WE00 (read at the
   build on the player's PC, as `stock_packs` reads bgEtc - never committed, never in a release), and on top HCTP's
   converted keys for every act and track HCTP has. HCTP's acts 2011 never asks for (15030-15070 ...) go in too,
   unused until something asks. Tracks convert with `hctp2ymks.conv_track` as the cart's did; the weapon track keeps
   HCTP's keys, the hold key takes 2011's events of the same type's hold (`06 00 ..`) with HCTP's place and turn.
   The models keep HCTP's own frame (no `_fit`), the settings record comes from like= (the stock weapon of type T)
   with HCTP's spheres and, where hctp-rules gives them, HCTP's damage and hits to break (new manifest keys
   `spheres=`, `damage=` - or `break_hits=` which exists).
2. **Code** (spec for svr-fighter / Main, the lookup hook is in the shared superstar_mods.cpp): while the arena is an
   HCTP room, the two searches (`sub_823941F8`, `sub_82394740`) asked for an id 14000-15999 with x 2-63 first try
   (id, 0xC0 | x, y) and, if it is there, answer with it; else the stock road as today. A pure function of the key:
   the man, the victim and the weapon decide alike; the object's +216 keeps the stock type, so no reader of +216
   sees a new number, and the game's "is there such a motion" probes see what will play. Without an HCTP room, or
   with no 0xC0 keys in the bank, nothing changes.
3. **Why not the 2K24 per-weapon private x now:** it is not written, and it needs the setter hook and an install
   step. The room rule above needs neither, uses the same key scheme (private x in the bank, base from WE00, own
   keys on top) and can be folded into it later. (Corrected by Main, 23 Dec: 0xC0 | type gives 194, 195, 197, inside
   the 2K24 design's 128-199. Settled: the 2K24 chat keeps 128-191, the HCTP sets 192-255.) The cost: in an HCTP room every
   weapon of type T plays HCTP's set, also a stock 2011 weapon of that type - there is none in those rooms once the
   stand-ins are gone (see 4.3), and two HCTP classes cannot share one 2011 type (the tire wheel, below).

Open before any of this is built [G until answered]: whether a weapon object's and its holder's lookups search the
room's bank (asked of svr-fighter); what events 6 / 184 / 188 of the hold key do in 2011, i.e. which hand the weapon
hangs on with HCTP's place (asked of svr-fighter and the 2K24 chat); the heap room of the bigger room bank.

### 4.1b The 2K24 chat's answer (23 Dec, after the plan was written)

It confirms section 3 as read from its branch: nothing plays in the game yet, nothing is on main, the reader waits for
its step 0 and Main's go (after 2.3.0). New from it:
- The trace `SVR2011_TEST_WEAPON_MOTION_TRACE=1` and the forced x `SVR2011_TEST_WEAPON_X=<type>:<x>` are compiled in
  Testing's exe (`F:\SvR2011 Testing\b6`), not in an HCTP build: the first test here needs commits 9b747de2 + ac27a323
  in the HCTP exe (Main's call).
- The motion probes (`sub_82394308`, `82394440`, `823944B0`, `82394520`, `82394608`, `82394818`, about 150 sites) are
  wrappers of the lookup and never get the object. Whether each one goes through the two hooked searches is not read:
  if one does not, the room rule of 4.1 would play HCTP's act but probe the stock one - right for ids both have, wrong
  only for an HCTP-only id, which nothing asks for anyway.
- Its "replace only" limit holds for us too: 2011's code decides which act a button gives. HCTP's acts 2011 never asks
  for (15030-15070 walk and run, 15090 / 15100, 15430, 15470, 15476) stay unused unless the core starts them itself.
  So "HCTP's own animations" means HCTP's clips on the acts 2011 asks for; the walk with a weapon is 2011's 20400.
- A weapon's place in the hand is only the weapon track of each motion; one hand or two is in the man's track.
- Its cheap road (a like whose type is loaded backstage, changing only the hold key) does not fit the TV: no loaded
  type carries a thing as class 15 does.

### 4.1c svr-fighter's answer (23 Dec)

- **The room's bank is searched for weapons** [C read, not run]: one global list, 0x82E3CC40 (68 slots), which holds
  the room's GMGB bank; the motion player `sub_823C1310` takes it for every object made with n = 0, as `SpawnWeapon`'s
  maker `sub_821D2070` does. The game's own weapons at match start were not checked; a man holding a weapon [L].
- For the rule's spec (it goes to Main too: superstar_mods.cpp is Main's file):
  - one shared helper for both searches, before the grip fallback;
  - decided per (id, x), never per track: the private set is used for an id only if the private key of that id exists,
    and then for all its tracks. The tool now lists acts whose tracks 0-2 come from both games: none in five sets, one
    in the locker door's (15160: to settle when the door is built);
  - some callers ask with id | 0x8000 (`sub_8239F7D8`, `sub_8239F860`, `sub_82206488`, `sub_823B8960`), some in another
    list (0x82E3CC4C). The six types' WE00 banks have no such key [C, the tool prints it], so the test stays on the id
    as asked and those pass through untouched.
- Events 6 / 184 / 188 of the hold track: not read by anyone. The trace run and the first picture decide.
- Door scene: a carried weapon is hidden, svr-fighter's fe597739 (not built, not run). No spec needed.
- Nothing from a throw: the core's own spawns already need `WeaponSpot::own`. A random weapon the user saw on build
  40 is then 2011's own or an unfound call: every weapon the core makes logs "hctp: weapon N at (...)", so the test is
  a played match's log - a weapon appearing without that line is 2011's, and the spec follows from which rule made it.
- Mod set: mods_b41 is free on svr-fighter's side; hctp-effects asked (it may be making a set for the cage wire).

### 4.1d hctp-rules' answer (23 Dec): re_play_rules.md section 13 (3b2e85ca) [C code and data there, nothing seen running]

What it settles for this plan:
- **The hand:** the weapon track carries the place, relative to one bone chosen by an event: 188 (`bc`) = the right
  hand, 186 (`ba`) = the man's root. No per-model table. The TV hangs on the right hand in everything but 15090,
  15100, 15251, 15252, 15490 (root). The chair's swings 15110 / 15120 / 15250 hang on the root. 2011's own weapon
  tracks use the same two bytes [C data], so HCTP's tracks should place the weapon as HCTP does [L until pictured].
- **TV / box, what each button plays in HCTP:** Cross = 15120 (25 frames, hit 7-12, never a pair act); Cross + up =
  15250, on a hit 15251; + down = 15250, on a hit 15252 (man 75, victim 120, weapon 67 frames, damage at 51, then the
  TV flies off, 15160); Cross over a lying man = 15150 (hit 15-19); running Cross = 15110 (hit 9-31); Triangle = run
  15070; Circle = throw 15090, running 15100; Square = let go.
  2011 decides its own buttons: its X gives 15120, 15121 or 15150 by the victim's state (2K24 chat's trace). Type 15's
  base has 15121 and no 15252, HCTP's class 15 the reverse: where 2011 asks for 15121 with a TV the steps' pair act
  plays; 15252 is reached only if the core starts it. To list for svr-fighter once the trace shows what is asked.
- **Blue chair:** the strikes 15120 / 15110 / 15140 become 15121 / 15111 / 15141 when the victim faces the man - 2011's
  chair has 15111 and 15121 too, so those map.
- **Damage goes by weapon, not class:** TV, chair, drum 12 per body part; box, lid, locker door 6; usual reaction from
  the front act 330. 2011's record has one damage float per weapon (steps 2.4, chair 1.4): a manifest key `damage=`
  for the weapon mods (weapon_mods.cpp is Main's) with the ratio kept - TV : box = 2 : 1 - is the spec; the scale
  between HCTP's 12 and 2011's float is to be set from a played hit's health loss [G].
- **Breaking:** TV, box, drum, lid, chair, locker door never break in HCTP: `break_hits=0` for all of them (the TV and
  box have it; the chair, lid, door and drum get it).
- **Thrown weapons:** the damage code reads the victim's own last attack record - odd; 2011's own throw stays.
- Not found there: what starts 15260, 15330, 15331, 15430, 15470, 15472, 15475.

### 4.1e Go (coordinator, 23 Dec) and what was sent

- Plan approved: TV first in **mods_b42** (a copy of hctp-effects' mods_b41 once that is finished; b42 also takes
  hctp-effects' new `start=` line in hctpworld's manifest and so needs the build after 41), then the blue chair, then
  the rest. Thrown weapons keep 2011's own throw damage.
- To Main (its files, its decision): the search rule of 4.1 with svr-fighter's points (one helper for both searches,
  before the grip fallback, decided per (id, x), ids unmasked, one log line per type), and a weapon-mod manifest key
  `damage=<float>` over the record's f32 at +8.
- Damage proposal, to be measured by hctp-baseline with one played hit: HCTP's 12 per part -> 2.0 (2011's trash can,
  kendo stick, sledgehammer), 6 -> 1.0.
- To svr-fighter: the 2K24 chat's trace commits for the next HCTP build; the TV's act cases (HCTP never pairs a
  class-15 strike; 15252 only if the core starts it).
- **Unknown, not waited for:** what starts 15260, 15330, 15331, 15430, 15470, 15472, 15475 in HCTP (hctp-rules did not
  find it). They are converted into the sets and play only if something asks for them.

### 4.1f Main's decision (23 Dec) and the two points it wanted closed

Both specs approved; svr-fighter writes them on hctp-full-fix, Main reviews before a build; no build or test game until
Main's word. Main's corrections: private x ranges as above; the "is the key there" test writes nothing to the caller's
out pointer, uses the hooks' bad-bank guard and looks past a bank's sorted part as the port's search does; the rule is
decided on the list the caller passes, with a log line if a list without the set is asked for such a weapon in an HCTP
row; `damage=` takes a finite number, clamped 0 to 10, a warning otherwise; local main 8c641016 goes into hctp-full-fix
first (the online key hashes the finished record there). 2.0 / 1.0 stay guesses until measured. TV first, alone; the
room bank measured with it before the others. "Fully working" only after a played test.

- **Do the length / "is there" probes go through the hooked searches? Yes** [C, read in the recompiled code:
  port/generated/default]: `sub_82394308`, `82394440`, `823944B0`, `82394520`, `82394608`, `82394818` and `82394550`
  each call `sub_823941F8` (82394818 twice) and no other search; a direct call in the generated code goes to the
  hooked symbol. So a 25-frame HCTP strike is probed as 25 frames. Not covered: code that walks a bank's directory
  itself, if any exists for weapons.
- **Where the hit window comes from: the weapon's own track, in both games** [C data]. Events 87 (`57 <mask>`, on) and
  94 (`5e`, off), the ops of port/docs/HIT_VOLUMES.md:
  HCTP (15120, 15, 1): `57 bf` at frame 7, `5e` at 12 - hctp-rules' window 7-12; (15110, 15, 1): 9 and 31.
  2011 (15120, 15, 1): `57 3f` at 16, `5e` at 23; (15110, 15, 1): 17 and 27.
  The window is converted with the track, so HCTP's timing comes along. One difference: HCTP's mask is 0xBF, 2011's
  0x3F (all six groups); what bit 7 does in 2011 is not read - if the measured hit misses, the converter clears it.
  The swing sound (`6d`, op 109) sits on both tracks one frame before the window in both games.

### 4.1g mods_b42 (23 Dec, converter a26810a1) [C offline, not in the game]

`E:\SvR2011 Work\hctp\mods_b42` = hctp-effects' mods_b41 copied, with hctpworld's 15-place `start=` line, the TV's set
in every item's bank, and `hctp_tv` / `hctp_box` rebuilt (like=33, HCTP's own frame, `break_hits=0`, `damage=2.0` / `1.0`).
Only for the build after 41; README_SET.txt there has the sha1 of each gimmick.pac.
- The set: 144 keys under x 207, 56 HCTP's, 88 2011's. Each bank grows 329 KB (lone rooms to 1173-1243 KB, the world
  925 -> 1254 KB). Everything else in each gimmick.pac is byte-identical to mods_b41; the old keys are all kept and
  the directory is sorted.
- Made in place by `hctp_weapon_motions.py patch`; a rebuild gives the same through `build_room.weapon_keys`.
- Waiting: svr-fighter's search rule and `damage=` (reviewed by Main), the trace commits, Main's word for a build, then
  hctp-baseline's test list (sent). Whether the bank's heap has room for the chair's set too: asked of Main.

- Main (23 Dec): the TV alone is right; **no chair set until the bank's memory is measured**. A match's motion banks
  are copied into one 36 MB buffer and going past its end lands on other blocks (report d10f64); whether the room's
  GMGB bank goes through that copy is not read. Measured in the first TV run (sent to hctp-baseline): 
  `SVR2011_TEST_BANK_COPY=1` on the world with long move sets, then 4 and 6 men, against the same run on mods_b41
  ("model memory" / "fallback memory" lines). The chair's base is cut to the ids a backstage match asks for only from
  traces of several kinds of play plus the code's own id lists: a cut id is answered by 2011's chair (safe, but mixed).
  mods_b42 is never tested on build 41.

- Later the same day mods_b42 also took, for hctp-effects: hctp-audio's room 36 sound lines (hctp36/hctp.txt) and the
  line `weapon 540 hctp_hubcap 0 0 0 0` in rooms 33 (the tyre a blown-up taxi leaves). Then hctp-effects made
  **mods_b43** from it (hctp33 and hctpworld converted again for Times Square's cars; needs svr-fighter's 0153b849).
  Checked: b43's rebuilt items carry the same 144 keys under x 207, byte for byte, the TV pack is the same - so the
  converter's `weapon_keys` and the in-place patch agree on the world too [C offline]. **The TV's first test runs on
  the newest set that has it (b43 now); my next set is mods_b46 (reserved by hctp-effects; b44 and b45 are its own sets and are never patched in place).**
  Rules agreed with hctp-effects (23 Dec): copy only when the chair is ready to build (a set is about 315 MB), ask it
  then which set to start from (b45 if its new blend, lamp and bike numbers hold in a game, else b44); README names the
  source set, the converter commit and the build it needs. Its converter rebuilds gimmick.pac from scratch and runs
  `weapon_keys`, which adds the types in `BUILT`: adding a type to `BUILT` puts its keys into every set built after,
  so add it only when that is wanted, tell hctp-effects the commit, and do not change `hctp_weapon_motions.py` while
  one of its builds runs (b45 was still building on 23 Dec).

### 4.1h The rule for what a weapon does (coordinator, 23 Dec, after the user's "no keep hctp the same here")

Where HCTP's own behaviour is known, that is the answer. For weapons: the target is HCTP's act per button
(re_play_rules.md 13), not 2011's - a TV strike never becomes a pair act, stick up / down gives 15250 -> 15251 / 15252,
Circle throws. Where 2011's code picks another act, that is a case for svr-fighter's list after the trace, not a
question for the user. The one agreed exception: a thrown weapon's damage stays 2011's (HCTP's code there reads oddly).

### 4.1h Bank memory, first numbers (24 Dec, read from two runs of 23 Dec; build 42, mods_b43) [C logs, L reading]

Runs `20261223-211850_t42_six2` (six men start in hctpworld) and `20261223-222923_t42_sess` (seven matches), both with
`SVR2011_TEST_BANK_COPY=1` and `SVR2011_TEST_HEAP_LOG=1` (the main checkout's `port/runs/svrtest`).
- The match load copies 33 banks into the 36 MB buffer (37748800 bytes in heap 42) and trims each to the keys asked
  for: 73.2 MB of banks come to 28.98 MB kept with six men, 23.2-28.2 MB in the session. About 7 MB are free at worst.
- No copied bank has a room bank's size (the world's is 1254 KB), so the room's GMGB bank does not seem to go through
  that buffer [L]. A held TV asks for x 207 keys: the TV run (t44_tvc) settles it.
- All six sets add 1.65 MB to a room bank (4.5). Even if every byte of it were kept in the buffer it would fit [L].
  Main's condition stands until the TV run and Main's word.

Sizes per type (25 Dec, `hctp_weapon_motions.py list <type>` on 2011's own 78PK bank of 450 KB, not in a game): type 15 +329 KB,
3 +840, 33 +215, 2 +146, 37 +108, 5 +58, 16 +815; all seven 450 -> 2963 KB. Every switched-on type is in every room's bank; one
bank is loaded per match. Not heap 40 (effects), not the 36 MB buffer.
Where [C, core 25 Dec, read in the program, not measured]: HEAP 11, 4096 KB in all, one block of the bank's unpacked size per match
(`sub_824B8398` -> `sub_824B8020`, part 5 -> `sub_824B6D28`, heap from `sub_825743C0`). Four of the game's own motion banks share it
(`sub_822B23D8`, `2510`, `2648`, `2780`), sizes unknown. All seven types: 2963 KB, at most 1133 KB left for those four. Full = a crash at
the load until now; from the next build fallback memory in HCTP rooms (ring_rules.cpp; potential, not run). Measurement asked of
hctp-baseline: `SVR2011_TEST_HEAP_LOG=11`, line "heap 11 most in use so far"; peak + 2184 KB against 4096 is the all-seven case.
Main: a fifth to spare = switch on; else trim the tyre's and chair's sets first (motions the rooms never ask for).

### 4.1i Build 48 carries the weapon code (24 Dec)

svr-fighter: the weapon rows go into build 48, with the COM; 46 and 47 come first. Build 45 has C1: a backstage mod can
carry its own weapons in `weapons/<folder>/`. The specification it codes from is the shared notes file
`weapons-spec-48.md` (extinguisher, strike that grabs, 15250 by the stick, throw, catch and 15490, breaking: none in
HCTP's rooms, the five classes' data state). Open there: the spray's reach (asked of hctp-rules), a manifest key for
the grip type (door class 11 -> type 5, tyre class 16), what 2011 does today wherever no run has shown it.
The audit answers (`E:\SvR2011 Work\hctp\rules\audit_hctp-weapons.txt`) are brought up to 24 Dec.

### 4.1j grip= and the door's and the tyre's sets (24 Dec) [C offline]

svr-fighter wrote a manifest key for build 46, not built or run: `grip=<2 to 63>` for a room's own weapon replaces the
type of like='s record (+2) alone; sounds, weight and spheres stay like='s. Locker door `grip=5` (set 197), tyre
`grip=16` (set 208). 2011's own motions of the type are the fallback for what a set lacks.
- 2011's WE00 has types 2, 3, 4, 5, 12, 14, 15, 30, 33, 35, 37, 42-46, 57, 58, 61-63. **Type 5 exists** (21 acts, among
  them 15000, 15020, 15080, 15110, 15120, 15150, 15160, 15170, 15250, 15251, 15490, 15500-15502): the door has a
  fallback. **Type 16 does not**: the tyre's set must answer everything itself.
- So set 208 = HCTP's class 16 over the CHAIR's 2011 keys as its base (`BASE = {16: 3}` in hctp_weapon_motions.py):
  275 keys, 72 HCTP's, 203 the chair's, 0 read-back faults, no act with tracks of both games.
- HCTP's classes 3, 11 and 16 all have 15000, 15020, 15030-15070, 15080, 15090, 15100, 15110, 15120, 15150, 15160, 15170.
- 2011's types 3 and 5 have NO 15030-15070, 15090 or 15100: 2011 walks, runs and throws with a weapon under other ids.
  HCTP's walk, run and throw clips are in the sets but play only if the game asks for those ids: the TV's trace shows
  what it asks instead.
- Set 197's 15160 still has tracks of both games (the door flying: HCTP's man track, 2011's weapon track); to settle.

### 4.1k Before a type is added to BUILT (24 Dec)

One switch now changes the room banks and that type's weapon folders together (hctp_weapons.own, a3585f22). Before it:
1. Tell hctp-effects, sym-rooms (local_81a441aa-04fa-48f3-b3aa-640039910579) and sym-weapons, with the commit.
   - SYM's maker writes its own manifests for the seven shared weapons (bat, can, chair, extinguisher, hammer, lid,
     pipe) and must take the new keys (break_hits, damage, grip), or players with different discs can't meet online.
   - hctp-effects' check of the player's own m.pac covers only the types in BUILT: its expected value changes
     (TRIED in own_2011.py, theirs).
   - After 2.3.0 is out it changes released rooms: the content step in match_file.py goes up by one.
2. The set it goes into: no copy of mine any more (mods_b46 is dropped). hctp-effects builds the sets; a further
   type goes into its next numbered set once BUILT has it. The set for build 47 is `E:\SvR2011 Work\hctp\mods_b47d`
   (converter 3f5fba7a): type 15 for the TV and the box in the room banks, manifests with like=33, break_hits=0 and
   damage, my commits up to 1b4317ac. The TV's run is read on that set.
3. grip= (door 5, tyre 16) needs build 46.

Settings of the seven weapons both games share (chair, bat, lid, can, extinguisher, hammer, pipe): every setting goes into
`hctp_weapons.manifest()` and nowhere else, because SYM's converter takes that function's text when it makes them from SYM's disc alone.
Each change: tell hctp-effects and sym-rooms with the commit (25 Dec: `break_hits=0` for all carried weapons, aead6c22).
First set with it: `E:\SvR2011 Work\hctp\mods_b49` (hctp-effects, converter a3b3eb1d), checked 25 Dec: 13 carried weapons have the
line, the cart none; weapon.pac files and the TV's and box's manifests as in mods_b47d. Not run in a game.

### 4.1l What 2011's play code reads of a weapon's model (25 Dec, reading only, not complete)

Asked by hctp-effects for the online room value. Read in the recompiled code, nothing run.

- A weapon is an object like a wrestler: `sub_821D2070` -> `sub_821CF178` builds it from parts [C].
- Its settings in memory: 40 bytes per weapon (`*0x82E3BEA0`, index byte at +8 + id): +2 type, +22 + 5 * set + i = index of
  sphere i of a set in the 16-byte list at +212 (x, y, z, radius), +37 + set = how many spheres the set has [C: `sub_8227F090`,
  `sub_8227F048`]. Only four functions ask for spheres: `sub_82280608`, `sub_82283348`, `sub_82283660`, `sub_82281408`.
- Collision part `sub_82280608` (160 bytes): its body spheres, count, centres and radii are set 0 of the settings [C]. These are
  what the stage pass and the push between objects use (re_fighter_2011.md 4.3). It also writes owner +1244 = the radius
  round set 0's spheres + 6.5, at least 15.0 [C, hctp-effects 25 Dec, constants from the image].
- Pick-up reach [C, hctp-effects]: `sub_821916C8` (through `sub_82191A98` with 15.0): the nearest weapon in the stick's direction
  that `sub_8218E990` allows, flat distance man +304 to weapon +288, within +1244 AND within 15.0. So 15.0 for every ordinary
  weapon, whatever its model or spheres; types 5 and 9: 16, type 11: 20. `sub_8218E4E0` (act 15081, weapon type 140) asks
  +1244 alone. `sub_821BB268`, `sub_823840A0` read +1244 too: not read what for.
  HCTP (hctp-rules 25 Dec, re_play_rules 13.1, from code and data): the same formula, radius + 6.5, at least 15.0, no cap;
  15.0 for every carried weapon of ours, 15.5 for the locker door (2011 with grip=5: 16), 21 for the motorbike (getting on).
  Flat, from the man's root bone; at most 2 below him, less than 3 above (6 in room 35). So the reach matches.
- The stick at a pick-up. HCTP: only with the stick let go, the nearest weapon all round, he turns to it. 2011 [L, read 25 Dec in
  `sub_821916C8`]: when man +2208 is -1 no direction is asked: the nearest all round; otherwise the weapon must lie within an
  angle of the stick's direction (`sub_8221C758`, with the camera's +696). What +2208 is was not read; if it is the stick's
  direction with -1 for let go, 2011 does as HCTP with the stick let go and only its pick-up with the stick held is extra.
  To see in the TV run: one pick-up with the stick let go, the weapon behind the man.
- Hit part `sub_82283348` (456 bytes) and `sub_82283660`: sphere groups from the settings' sets again [C].
- The model enters these parts only through the model object at owner +84 (a look-up by a fixed name at 0x820023D8 in
  `sub_82280608`, result at +140; the name not read): so a node's place can count [L], which is not one of the three things asked.
- NOT found in the weapon's own parts: any read of mesh vertices, of a mesh's sphere (+0xA4) or of node 0's sphere (+0x40).
- NOT read: the model library itself (what the object at owner +84 does with the file, where +0x40 and +0xA4 are used), the
  parts `sub_82275B30`, `sub_82281BB0`, `sub_82283188`, `sub_822781C0`, `sub_82282B90`, `sub_823961C8`, and the wrestler's side
  (pick-up, leaning, breaking). So "not read by play" is not shown; the offline test with a changed chair (core's
  weapon_model_test) stays the proof.

### 4.1m `break_hits=0` does not keep a weapon in the hand: 2011's four-hit rule (25 Dec)

**Seen [C log]:** run `20261225-040725_tm1_tvc` (exe_m1, mods_b47d, the TV with `break_hits=0`): hits at updates 1173,
1626, 2107 and 3525; as the fourth ended the TV left the hand (weapon motion 15000 at 3663). The pipe did the same on
build 45 after its fourth hit. All swings asked x 15 (15120, 15121, 15150, stand 15020, pick-up 15080).

**Why [C code read, `sub_82281EA8`; the counters' writers not found]:** the game's weapon table in memory is 40 bytes
a weapon (`sub_8227F790` makes it from the file's 0x68 records): +2 type, +3 hits to break (file +4, one byte),
+4 weight (file +6), +8 damage. `sub_8227F160` returns +3. In `sub_82281EA8` (a part of the weapon: +16 the weapon,
+24 and +28 two counters):
- count 0: when a counter reaches 4 the man does act 15925 if he can, or the weapon is taken out of his hand
  (`sub_8220E8B8`, man +1828 = -1, weapon +44 = -1, +96 = 0), and both counters go to 0. So 0 means "never breaks,
  but falls from the hand after four hits". That is the stock game's rule for its chair and the like.
- count N above 0: nothing happens while counter +24 is below N; at N it breaks (`sub_823AFB30`, object of 44 bytes).
  The four-hit fall is not asked for these.

**So:** HCTP's rule (no backstage weapon breaks or leaves the hand by hits, re_play_rules 13.7) needs code: in an HCTP
room the two counters must not count. Code: core's 171e79b9 (potential: compiled, not run; with the next build): in
an HCTP room both counters go back to 0 at 4 for a weapon with count 0, then the game's own code runs. So
`break_hits=0` is needed for it to act. Final form the same day: core's 0de2a454 (merged d593b278; potential, not run), no manifest key (8d62b89d's
`drop_hits=0` was withdrawn, the game does not read it): a weapon out of `_hctp_weapons` or a package's own
`weapons/`, in a match in those rooms, with break count 0, is not let go after four hits. 2011's own weapons and
the player's mods keep 2011's rule in the rooms too. So `break_hits=0` is the only data needed; mods_b49 has it. Until then a count of 99 (the key's
highest) would hold the weapon for 98 hits and break it on the 99th [L, not run; what a break does to a model with no
broken form is unknown] - not put in the converter.

### 4.1n The TV's first pictures (25 Dec, run `20261225-040725_tm1_tvc`, exe_m1, mods_b47d) [C log and pictures]

- No "has no motion" line. Four hits landed. Swings and the pick-up are asked with the TV's type: person 15080 x15,
  15120 x15, 15150 x15, 15121 x15 (weapon on track 2 in 15121). In them the TV sits between both hands (shot_900015).
- Standing, the man is asked **15020 x 0** (caller 8238BB08), the weapon 15020 x15. In the pictures he stands and walks
  in a plain stance and the TV hangs beside him or through his legs (shot_900002, 900006, 900016, 900020): the hold
  track is hand-relative and expects HCTP's two-hand pose [L]. No walk or run id with a weapon is asked (no
  15030-15070). What x 0 plays, and where the set's hold and walks go in: asked of core.
- Heap 11: 2691 KB most in use, in the menus (a 2607 KB block, gone before the match); the room's bank is one block
  of 1216 KB in the match (room 32, two men). With all seven types that is about 3400 KB of 4096 (17% free).
- Not run: throw, pick-up from behind, more than four hits (4.1m).

### 4.1o Standing and walking with a weapon is 2011's armed walk, 20400-20408 (25 Dec)

- [C asm, core's reading] Act 20400 drives a man who holds a weapon. `sub_82295FC0` picks the motion id by the held
  weapon's type: 15 and 41 -> 20401, 11 -> 20402, 43 -> 20403, 61 -> 20406, 6 -> 20407, 33 -> 20408, all others
  20400. The id is written straight into the motion layers, so the motion trace shows nothing, and the man is never
  asked for 15020 or 15030-15070. So with type 15 the TV and the box stand and walk on 2011's steps hold.
- [C data, mine] 20400-20408 are in m.pac MOT/BM03 item 7 (and MOT/RRBS item 4). x 10, 11, 13-17, 40, 41, 100
  (20406 / 20407 also 12 and 18; 20404 / 20405 without 100); 31 frames and 1357 bytes each. The data is not a YMKs
  record stream, plain or packed: a format our tools do not write.
- [C asm, mine, `sub_82298740`, the direction part only] angle 4096 a turn; x = 11 + eighth, blended with the next
  one; in one mode quarters only (11, 13, 15, 17); +10 when walk object +40 is 0; 100 when +48 is not 0; standing
  +144; 40 / 41 turning on the spot.
- Plan (core's, weapons build): the rooms' own weapons get a motion id of their own per type with HCTP's 15020 and
  15030-15070 under these x's. Asked ids: 20410 (type 15), 20411 (3), 20412 (33), 20413 (2), 20414 (5), 20415 (37),
  20416 (16); 20409-20499 are unused in m.pac's readable banks. Open: whether the layers can play ordinary streams.

### 4.1p `armed_walk.ymb`: HCTP's hold, walks and run in the form 2011's walk plays (25 Dec) [C offline, nothing in the game]

- [C asm, core's reading] The walk's layers play YMBs banks only (`sub_8239F860` tests the bank's first word), so the
  room's YMKs bank cannot carry them. MOT/BM03 item 7 is a YMBs bank (`port/tools/ymbs.py` decodes and encodes it).
- [C data, mine] 2011's 20400-20408: channel type 0, one segment, 31 frames, 1357 bytes a key. The root stays on the
  spot (x and z within about 0.4 units, back at 0 at the end): the stick moves the man, not the motion. x 13 is x 11
  with the whole body turned a quarter turn, x 17 the other way; 14 and 16 an eighth; 15 is not turned (walking
  backwards). x 100 lifts the feet 4.5 units and strides 5.4: the run. 40 / 41 step round on the spot.
- `hctp_armed_walk.py build <disc> <2011 game> <file> [type ...]` makes the file: ids 20410 (type 15), 20411 (3),
  20412 (33), 20413 (2), 20414 (5), 20415 (37), 20416 (16), y 0, under 20401's own x's (10, 11, 13-17, 40, 41, 100).
  10, 40, 41 = HCTP's 15020; 100 = 15070; 14, 15, 16 = 15040; 11, 13, 17 = 15030; each turned as 2011's key of that
  x is (to the eighth). HCTP's travel is taken out, its root height kept; each loop is stretched to 31 frames.
  Header, channel table and each key's 20-byte header are the stock bank's. HCTP's 15050 / 15060 (sideways) are not
  used: 2011 has no sideways step here, it turns the body.
- Read back with the decoder and posed as the game poses YMBs: type 15's keys lie 0.04-0.2 units from HCTP's pose
  (hands, feet, elbows, knees, head), the run 1.8 (a fast clip in 4-bit steps). `check` lists every key beside 2011's.
- All seven types: 70 keys, 97,826 bytes; every key decodes to exactly its length. A copy for the core's loader:
  `E:\SvR2011 Work\hctp\armed_walk_test\armed_walk.ymb` (with `check.txt`). No key read back more than 3 units off.
- Core's half (weapons build): load the file with the room, add it to the motion list, write the id into the walk
  for the rooms' own weapons, count the file in the online value. No file or no id: 2011's family as today.
- Core's half is written (core-armwalk.patch in the shared notes; not built, not run). Its rule for the set: a type
  in the file stands and walks HCTP's way even without its other motions, so the file holds only the types of
  `BUILT` (the build's default). Test copy with type 15 alone: `armed_walk_test\armed_walk.ymb` (13 KB); all seven:
  `armed_walk_all7.ymb`. HCTP's root height stays (core agrees).
- Online: the file COUNTS in the rooms' value (core: the pose reaches the weapon's place, the pick-up's distance, the
  start of the next act). So the build must give the same bytes on every PC. Tested here, type 15: equal bytes with
  another BLAS kernel and numpy's CPU paths off, with Python 3.11 / numpy 1.26 against 3.12 / 2.5, and with the C
  library's FMA path off - though 43 of 5998 library sin / atan2 / acos values do differ in the last bit with that
  path on and off. So the risk was real but did not show. Made exact all the same: `armed_pose.py` is the solver
  in + - * / and square roots only (own sin, cos, atan, atan2, asin, acos; 3x3 products on lists), and the build
  uses nothing else in floating point before the values are rounded; the coder works on whole numbers. Its file
  is byte for byte the one the numpy solver gave (type 15), which also checks the port.
- The rooms' motions in gimmick.pac: `hctp2ymks.py` and `hctp_motion.py` use no library maths and no numpy [C by
  reading]: a set's motions are whole numbers copied. Models, lights and collision (numpy in `build_props.py`,
  `hctp_weapons.py`, `hctp_light.py`) were not tested across CPU paths: asked of hctp-effects.
- **15030 is HCTP's walk forwards, 15040 backwards** [C data, measured; sym-weapons found it, 25 Dec]: the toes point
  to -z in all clips; the planted foot goes +z (back against the toes) in 15030 by 2.2-5.3 units a loop, in the run
  15070 and in 2011's 20401 x 11 and x 100; it goes -z in 15040 (6.5-7.8) and in 2011's x 15. My first file had the
  two swapped (corrected, the test copy rebuilt). HCTP's clips have no travel of their own either. This contradicts
  "stick 15040 forward, 15030 back" in weapons-spec-48.md section 8 and re_play_rules.md lines 1593 / 1617 (line 949
  fits): told to hctp-rules.
- `build(..., h_acts=, classes=)` takes another game's acts (SYM: sym_weapon_motions.walk_acts()); id 20417 is type 63
  (SYM's foam hands and snowball).
- **The file's form since 25 Dec, later (core): HCTP's four steps, the body not turned.** HCTP steps forwards, back,
  left and right with a weapon and keeps facing (re_play_rules 13.1), and 2011's x is a direction against his facing
  too. So 11 = 15030, 15 and the slanting 14 / 16 = 15040, 13 = the step to his right, 17 = to his left; 10, 40, 41,
  100 as before. Left and right by measurement, all seven classes agree: the left hip is at +x; in 15050 the planted
  foot slides 3.1-5.2 units to -x a loop, so he steps to +x, his LEFT; in 15060 to his right. 2011's key 13 is turned
  to his right (-x), so 13 = 15060 and 17 = 15050. HCTP's code says the same (hctp-rules, re_play_rules 13.1,
  8da8d97c: its first table had left and right as on the screen). `--turned` builds 2011's form (the earlier one); its
  type 15 copy is kept as `armed_walk_test\armed_walk_turned.ymb` in case 2011 turns the man itself.
- Not known: whether x 12, 18, 21-28 are ever asked (2011's 20401 has none); what 40 / 41 should be for HCTP (it has
  no turning step: the hold is used); how it looks - nothing of this has run.

### 4.2 Each weapon

| weapon | class | plan | 2011 type (like=) | tag |
|---|---|---|---|---|
| TV 53 | 15 | own set: HCTP's class-15 acts on type 15, base = the steps' keys; record from the steps top (weight 2, never breaks, damage 2.4) with HCTP's sphere and sounds | 15 (like=33) | plan G, data C |
| cardboard box 56 | 15 | the TV's set (HCTP uses one for both) | 15 (like=33) | G |
| blue chair 4 | 3 | own set: HCTP's class-3 acts over 2011's chair keys (2011's chair has 79 acts, HCTP's 44: the base keeps the rest) | 3 (like=4) | G |
| lid 8 | 3 | the chair's set, as in HCTP | 3 (like=4) | G |
| tire wheel 52 | 16 | class 16 is class 3 without the chair's specials: the chair's set, unless the two classes' poses differ much (to compare) | 3 | G |
| cans 3 / 9, drum 57 | 0 | own set: HCTP's class-0 acts over the trash can's keys | 33 (like=63) | G |
| bat 7, hammer 102, pipe 148, display 12 | 2 | own set: HCTP's class-2 acts over type 2's keys | 2 (like=102) | G |
| locker door 55 | 11 | HCTP's class-11 carried acts (15020, 15080, 15110, 15120, 15150 ...) over type 5's keys; the table's set-up acts are not wanted for a door | 5 (which stock weapon is type 5: to find) | G |
| extinguisher 13 | 13 | own set: HCTP's class-13 acts over the extinguisher's keys; the spray today is 2011's own extinguisher's (like=65): no spray code exists in src/hctp (corrected 23 Dec) | 37 (like=65) | G |
| cart 10, motorbike 35 | 4, 9 | done as props with HCTP's acts (`ride_keys`); not weapons in the port | - | played by the user |

Order: TV, blue chair, then cans / drum, the class-2 four, lid and tire wheel, locker door, extinguisher.

### 4.3 The two rules for svr-fighter (specs follow when the plan is approved)

- **Nothing from a throw:** a weapon is made only where an HCTP object makes one, once per object (re_play_rules 8.2:
  202 -> 56, 218 -> 57, 209 -> 148, 465 -> 7, 466 -> 4, 468 -> 148 x2, 435 -> 53, 400 -> 55, 550 -> 12, 610 -> 13) and
  where 50000 / GmWeaponPosRot place one. No 2011 stand-in (a number in a `weapon` line, `WeaponSpot.own == false`)
  may appear from a hit on an object, and 2011's own "weapon from the scenery" in a backstage rule must be off in
  HCTP rooms. No trash can or kendo stick comes from any object in HCTP [C, hctp-rules].
- **Door scene:** a weapon a man carries through a door is hidden from the scene's first frame to its last and
  shown in his hand in the new room (the user likes that it travels).

### 4.4 Tests (for hctp-baseline, after each weapon)

1. First, before any data: the 2K24 chat's trace (`SVR2011_TEST_WEAPON_MOTION_TRACE=1`, branch k24-motion-trace, if
   Main lets it into the HCTP build) in room 32 with the TV given to a man: which keys are asked with x 15 and which
   are found - this proves or kills 4.1's two open points.
   What svr-fighter needs from that log (23 Dec): for X standing, X running and X over a lying man - the id asked
   for, the caller address, and whether a second person gets a key in the same frame (where 2011 decides on the pair
   act 15121 / 15111). One X hit each at close range (about 7 units: the 2K24 chat measured the pair act there) and at
   arm's length (about 10: the plain strike). Builds and test games are on hold until Main writes: no date.
   Owed to svr-fighter with the trace list: for 15252 (stick-down hit) what HCTP does to the man hit and to the TV,
   with times (re_play_rules 13: man 75 frames, victim 120, weapon 67, damage at 51, then 15160) - the core starts all three.
2. Per weapon: lying in its room, picked up (pictures from the weapon's side: is it in the hand), carried walking and
   running, each strike on a standing man (victim's act and health taken, in the log), running strike, throw, put
   down, taken through a door. Side by side with a PCSX2 picture of the same act where one exists.

### 4.5 Work list after the TV's first test (coordinator, 23 Dec: the audit's open rows; HCTP's behaviour is the answer)

Audit = hctp_audit.md; my answers were E:\SvR2011 Work\hctp\rules\audit_hctp-weapons.txt. Nothing below is built.

| row | to do | needs |
|---|---|---|
| ALL-61, ALL-62 | every weapon type with HCTP's own pick-up, swing, run strike, strike over a lying man, throw, put-down | the sets of 4.2 in order, each after the bank's memory allows it |
| ALL-63 | the strike that grabs: chair and lid types only (15120 / 15110 / 15140 -> 15121 / 15111 / 15141 when the victim faces the man); never for the TV | act cases for svr-fighter, from the trace |
| ALL-64 | stick up / down + strike: 15250, on a hit 15251 / 15252 | the core starts them (spec with times, 4.4) |
| ALL-65 | damage by weapon: `damage=` for every weapon, scale from one measured hit | the first test |
| ALL-66 | HCTP's flight of a thrown weapon: speed, drop, bounce, stop at the man's feet. Thrown damage: HCTP's own rule, below | spec for svr-fighter |
| ALL-67 | catching a thrown weapon, 15476 (in the sets already) | the core starts it |
| ALL-68 | `break_hits=0` for chair, lid, locker door, drum; HCTP's breaking (two pieces, one fades) for the weapons that do break | with each set |
| ALL-71 | hit and drop sound per weapon: hctp-audio's a25722dd (audio.cpp at sub_825E69C0, by folder name, WEAPON_SE in hctp_se.py; first number = hit, second = drop). By the code mod weapons are silent in 2011 otherwise. Tell hctp-audio of any new or renamed folder; send it a run where a hit has no "hctp: se <n>.0" line | not built or heard |
| 34-01 | the extinguisher made again from object 610 when its slot is free | spec |
| 34-02..05 | first find out what ours does (2011's type 37 on the button, in a played test); then HCTP's low spray (held, 1 unit a tick), high spray in 15250 (a shot every 5 ticks, 2 units), the hit reactions 300 / 370 / 390 / 391 by side, 300 units then thrown away (15090) | a test, then a spec |
| 33-07 | spot 544: a thrown tyre stopped in the air with sparks (audit N5) | spec |
| 36-12 | room 36's weapon 3 (the lion's head): unreachable in HCTP, see below; left out | the coordinator's word if it is to be added |
| world | rooms are made fresh after a door as in HCTP: weapons left behind are gone, only a weapon in a man's hand travels (replaces the parking of weapons, world.cpp) | svr-fighter |

hctp-rules' answers (23 Dec, re_play_rules.md 13.10 and 8.2, commit 3056740e; read in code, nothing seen in play):
- **Thrown damage is decided, and it is a slip in HCTP:** a loose weapon makes the victim his own attacker, so he loses
  by his own last attack record (never attacked: 0; last a weapon swing: 12, or 6 for lid, can 9, box; a plain strike:
  1), on one body part picked by the weapon's slot number (0 head, 1-2 body, 3-8 arms, 9-14 legs, 15-23 none). The
  reaction goes by a fixed room direction (HCTP yaw -45): 330 / 300 facing it, 390 / 391 at the sides, 380 / 370 away,
  360 at level 2; some slots override (10-12 -> 410, 13 -> 411, 2-3 -> 400). By the rule of 4.1h the exact copy is the
  target: the spec for svr-fighter needs the victim's last attack record and the weapon's slot. 12 per part for every
  throw would not be HCTP's either.
- **Room 36, weapon 3 is the stone lion's head (hctp_lionhead), not a can, and no HCTP player can reach it:** the
  tower's standing collision is a closed ring, it falls only at a flood state nothing starts, and the lion's break flag
  is never set. Leaving it out is what HCTP shows; moving it out of the tower would be an addition (reported to the
  coordinator; left out until told otherwise, and then with the lion's head model).
- "@w" skips a weapon only in GamePart 6 (likely a story scene): in a match every `w` place is used.

## 5. Offline result (23 Dec) [C offline, nothing in the game]

`py port/tools/hctp/hctp_weapon_motions.py check <disc> <2011 pac folder> <a 2011 bank> <out>` builds all six sets into a
copy of 2011's 78PK bank and reads HCTP's keys back with 2011's record reader:

| 2011 type | HCTP class | private x | keys | HCTP's | 2011's (base) | read-back faults |
|---|---|---|---|---|---|---|
| 15 TV, box | 15 | 207 | 144 | 56 | 88 | 0 |
| 3 chair, lid | 3 | 195 | 290 | 96 | 194 | 0 |
| 33 cans, drum | 0 | 225 | 121 | 71 | 50 | 0 |
| 2 bat, hammer, pipe, display | 2 | 194 | 121 | 63 | 58 | 0 |
| 5 locker door | 11 | 197 | 70 | 58 | 12 | 0 |
| 37 extinguisher | 13 | 229 | 81 | 48 | 33 | 0 |

- The bank grows from 450 KB to 2.1 MB with all six (the chair's base alone is 0.9 MB). Whether the room's bank may be
  that big is not known: build the TV's set first (about 0.4 MB), measure, then decide what of the chair's base to keep.
- HCTP's weapon tracks keep their attach events as they are: `06 0c`, `06 12`, `ba`, `bc` occur byte for byte in 2011's
  own weapon tracks (types 3, 5, 33, 37) [C data; L that they mean the same]. 2011's two-hand `b8 02` (types 15, 33)
  is not in HCTP: whether the TV sits in both hands with HCTP's `06 0c bc` is for the first picture.
- Jumps: an act's jump names (id, class); the class byte becomes the set's 2011 type (a drum's jump to class 15's hold
  stays in the drum's set). Op 51 is five bytes in both games' weapon acts (id, class, track) though both size tables
  say four: kept whole. Victims' jumps to HCTP's standing and lying states (0, 1, 274, 446, 476) are dropped in the
  check; the room build must give them `build_room.JUMPMAP`'s 2011 acts.
- Track 10 of the throws 15180 / 15190 (5-byte keys) is left as the base's.
- Dropped: the screen fade (op 18) in six of the can's keys, op 185 twice in the chair's (one byte in HCTP, two in 2011).

## 6. What is proven

Nothing in play yet. [C]: the tables and act lists above; that both games share the key layout, the track
order and the hold key's form; that 2011's type 15 is HCTP's class 15.

### 4.1q The sets without the copies a backstage match has anyway (25 Dec)

Measured on the player's game: 2011's keys of types 2, 3, 5, 33 and 37 in m.pac MOT/WE00 (the sets' base) are byte for
byte the keys of MOT/WEPB, which a backstage match loads. The core's search answers a whole act from the set only when
the set has one of its tracks 0-2; else it goes on to the game's own (id, T, y). So a base key whose act HCTP has no
track of is never read from the set. `add_set(..., loaded=mot11(pac11, LOADED))` leaves those out; base keys of acts
HCTP has a track of stay (the act is answered whole from the set).

| type | set before | now |
|---|---|---|
| 15 TV / box | 328 KB | 328 KB (type 15 is not in WEPB) |
| 3 chair | 840 | 100 |
| 33 can | 215 | 98 |
| 2 hammer | 146 | 45 |
| 37 extinguisher | 108 | 28 |
| 5 locker door | 58 | 44 |
| 16 tyre | 815 | 815 (its base is the chair's keys under type 16: nothing else answers type 16) |
| all seven | 2513 | 1460 |

The room bank with type 15 alone is the same file as before (797738 bytes on the 78PK template, same hash).
Heap 11 (run 20261225-075716_tm1_six47b, six men, room 30): in the match 1255 KB of 4096 (the bank 1284949 bytes + 340);
the menus' 2691 KB is gone before the bank comes. With all seven sets: 1255 - 328 + 1460 = about 2390 KB, 58 %.
Rests on the core's reading of its own rule and on WEPB being loaded in a room match (the can's pick-up, act 15080
type 33, played in that run with no set) [not run with the trimmed sets]. The tyre could lose 755 KB more if the core
let type 16 fall back to type 3.

### 4.1r The TV's second run on exe_m1 (20261225-082508_tm1_tvc, mods_b47d, Kane v Cena) [played]

- Pick-up 15080 x 15 twice, by 2011's code (callers 8218FE00, 821FCFF8, 8218FE2C). Then act 20400 (the armed walk, 4.1o).
- X four times: 15120 x 15 each time (caller 822986C0). The first turned into **15121** on a hit: 2011's pair act of the
  steps, from the base. HCTP's Cross with a TV is never a pair act. No `hctp: se 86.0` on that hit; the two plain hits
  (victim acts 381 / 380) have it. One swing missed. The lying counter took 192, 156, 192 (2011's own: 444, 360, 360).
- A while holding: 2011 asks **15900** of type 15. Neither set nor base has it ("no motion 15900 for grip 15 - the steel
  chair's instead"): the chair's put-down plays with the TV, and the TV stands on the floor after it (pictures). HCTP's
  Square lets go at once; the weapon drops through 15160.
- B while holding: nothing is asked and he keeps it. 2011 does not throw the steps' type. HCTP's Circle throws the TV
  (15090, running 15100): the core's part, weapons-spec-48.md section 4.
- Three hits landed, so the four-hit fall (4.1m) was not reached. Strike over a lying man: not run.
- The box (20261225-082917_tm1_boxc, room 30) [played]: made from stack 202 by one whip, picked up twice (15080 x 15),
  15120 x 15 three times, two of them on to 15121, one 15150 x 15 on a man getting up; put down by 15900 (the chair's).
  In 15121 neither hand is on the box (shot_900033, 900023): the steps' pair act with HCTP's box. One HCTP hit sound in
  the run, on the 15150 hit; none on the two 15121 hits. The lying counter took 156 each time.

### 4.1s `damage=` does nothing in 2011 (sym-weapons, 25 Dec; checked here)

Measured in the two played runs on mods_b47d: act 15121 takes 9 a body part with the TV (damage=2.0, tm1_tvc update
2101) and 9 with the box (1.0, tm1_boxc 3550 and 4093). `sub_8227F790` copies the file's float into the 40-byte record
at +8, but of the 12 places that take the table pointer (0x82E3BEA0, "-16736") and the 5 callers of `sub_8227F028`
(the record's address) none reads a float at +8 [text search of the recompiled code, mine and sym-weapons']. The
accessors are +2 (`sub_8227F0E8`), +3 (`sub_8227F160`), +4 (`sub_8227F128`), +37 (`sub_8227F048`) and the spheres
(`sub_8227F090`). sym-weapons: the blow's strength (`sub_821F32C8`) asks the weapon's number only for 14, 33, 36, 11
and 3. So HCTP's 6 / 12 / 24 a part needs a step in code that sets the blow's own record as the act starts, where
src/hctp/lying.cpp already sets a weapon blow's finishing value. Asked of svr-fighter. The key stays as that step's input.

### 4.1t Two hctp.txt lines for the thrown weapon (25 Dec, for the core's ALL-66; written, no build reads them yet)

- `weapon_slots w w p w ...` (build_props.py, after weapons.txt): HCTP's slot of each start weapon, see the comment
  there. Rooms 34 (`w w p w w w w`), 35 (`w w p w`), 31 (the motorbike's slot), 36 (the lion head left out) and 33
  (the helicopter's tyres, slots 6 and 7) get one; the others don't. [The room build was not run with it: syntax only.]
  Other makers with a fixed slot, for the core: the taxi's tyre takes slot 1 or 2, whichever is free (re_play_rules).
- `weapon_spheres <folder> x y z r ...` (hctp_weapons.build, appended to the mod's hctp.txt): WPON/PROP's spheres,
  moved as the model was (`v @ R + t`). Run on a copy of mods_b49's hctpworld: 14 lines, the weapon folders byte-equal
  to mods_b49's. Most are one ball of radius 3 to 3.5 whose centre is 3 above the root (TV: 0 -3 0, r 3): that reads
  like a ball standing on the floor at the weapon's place, so whether HCTP turns them with the weapon is open [G].

### 4.1u The weapons' light: prepared, off (25 Dec)

`hctp_weapons.LIT_BY_CODE` (False). True = no light painted into the vertex colours (they stay white, 0xFFFFFFFF) and
`g_fSpecularLev` 0 on every mesh: the converter half of the joint fix for the black weapons on the floor
(docs/sym_modding/80_effects.md). It goes on only together with the core's half (hctp/light.cpp writes the room's men
light into each weapon's copy of light set 100), in the weapons build, with the one new making of all sets.
Checked: False gives the 14 packs of mods_b49 byte for byte; True changes all 14 (models count in the online value).
The texture's alpha still holds the shine value 48; with level 0 nothing reads it [L].

**Corrected the same day (hctp-rules a3290ff4, re_play_rules 13.4 / 13.10):** every row of 50000.txt takes a slot, the
doors and fixed things (`m` rows) too, then the placed weapons. build_props.py now writes a `p` for each. The 50000
part run alone on the unpacked disc gives what hctp-rules read: 30 `w w p p p` + the two placed cans, 31 `p w p p`,
32 `p`, 33 `p - - - - - w w`, 34 `w w p w w w w p p`, 35 `w w p w p`, 36 `p`. So every room has a line now. [The room
build itself still not run.] The spheres ARE turned: each PROP point goes through the weapon's part 0 matrix, the one
it is drawn with, so the line's "space of the model as built" is right and the core has to turn them. A swing in the
hand hurts only the struck part (the man's own hit sphere touched); all four only by a pair motion's damage key.

**4.1u, added on sym-effects' word:** with LIT_BY_CODE the meshes also carry the source material's two colours, the
lights' weight in `g_f4MatDifCol` and the ambient's in `g_f4MatAmbCol` (what `hctp_light.bake` weighed its sum by;
both were 1.0), and meshes of different materials are not joined (`hctp2jboy.convert(keep_mat=True)`; the trash can
has two). Values seen: lights 1.0 / 0.75 / 0.7 / 0.5, ambient 0.75 / 0.65 / 0.5 / 0.42 / 0.27 (the chair). The TV, the
locker door and the motorbike (ROOM_LIT) keep their painted room light and lose only the gloss; the code leaves them
alone by folder name. Off: the 14 packs still equal mods_b49's.


### 4.1v The men's lights are given in the camera's space; the olive can (25 Dec) [C code, not seen running]

Asked by the coordinator: is our can (painted light 0.20-0.26 of full) darker than HCTP's?

* The doubling is carried. HCTP: pixel = texture x colour x 2 (GS modulate). Ours: the colour is baked into the vertex
  colours (`hctp_light.bake`) and light set 100 is a flat 2.0. The same for weapons as for rooms.
* `CWeapon::Draw` 0x20BE10: weapons 0x23, 0x35, 0x37 (and 0xAB, 0x7F3) call `SetBGLight`; every other one is drawn under
  `CLight::Update` 0x1C4A80, as every man is (`CChar::Draw` calls the same). `Update` copies `world_view`, transposes it
  (`sceVu0TransposeMatrix`) and applies it to each of its three directions before `SetLightVector`. `SetBGLight` sends
  the room's directions as they are, into the same slots. So the men's directions are camera-space vectors turned into
  the world each time: **the men's lights turn with the camera**. Room 30's fit that: two lights from the left and right
  of the camera, into the picture and a little down, (+-0.67, 0.33, 0.67), and one straight down.
* `GetGameLight` 0x1C4810 also makes light 1 stronger with distance: beyond 500 from the camera its colour's fourth
  value grows from 1 (the rate and the cap are two constants, not read out).
* That `DrawObj` weighs light and ambient by the two material values as `DrawStageModel` does is still [L].
* So HCTP shows the light of the faces turned to the camera; our bake took the mean all round (1/4 a light). The mean
  of max(0, N.L) over the faces seen, by the area they show (`hctp_light.seen`): 2/3 for a light from the camera, 0 for
  one at it. Room 30-32: 0.49, 0.48, 0.21. Room 33 / 35 / 36: 0.50, 0.50, 0.66. Room 34: 0.01, 0.54, 0.66.
* The can's side (material: lights x 0.5, ambient x 0.75), colour before the texture and the x 2:

  | read from room | ours now | HCTP, faces seen | factor |
  |---|---|---|---|
  | 30, 31, 32 | 0.239 / 0.239 / 0.219 | 0.291 / 0.291 / 0.266 | 1.22 |
  | 33, 35, 36 | 0.162 | 0.259 | 1.59 |
  | 34 | 0.239 | 0.241 | 1.01 |

  The can is read from room 30: ours is 1.22 times too dark. The olive (blue 0.92 of red) is HCTP's own: the colours of
  room 30's men's lights and ambient are 0.25 / 0.25 / 0.23 and 0.22 / 0.22 / 0.20. Against the room: its ambient alone
  is 0.52, the men's 0.22, so HCTP's can is duller than the walls beside it by design.
* Converter: `hctp_weapons.SEEN_LIGHT` (off; `HCTP_WEAPON_SEEN=1` for one making) bakes `seen(L) + N.L / 4` for
  `1/4 + N.L / 4`. The painted light is kept. Off gives mods_b50's 14 weapon files byte for byte (with one texture
  level). It changes the models, so the rooms' online value.
* Not settled here: a weapon keeps the light of the room it was read from in every room, and the light does not turn
  with the camera in ours. Whether 2011's light on the men is in the camera's space too (hctp/light.cpp found its
  directions "turned half round" against the room's) is the core's to read.

### 4.1w The can and the lid at rest (25 Dec, after hctp-baseline's m6 picture) [C data and logs; the cause of the lift open]

Asked: on exe_m6 with mods_b50 the can by door 204 of room 30 looks tilted and the lid hangs 2.17 over the floor.

- Types 33 and 3 are not in the rooms' sets yet (`BUILT = (15, 37)`), so both weapons rest in **2011's own** act 15000:
  the can's (type 33) puts the root 2.90 up and turns it 4 degrees about z; the chair's (type 3) puts the root 0.35 up,
  yaw -90. The log's `body` minus `pos` is exactly that (2.90, 0.35).
- A loose can **lies on its side in both games**. HCTP's class-0 act 15000: root 2.76 up, a plain yaw, and the model's
  long axis is x. 2011's can the same with its 4 degrees. So the can on its side is HCTP's look, not a fault.
- HCTP's lid (class 3, act 15000): root 0.20 *down*, a plain yaw; its model is y -1.58 to -0.26, so it lies flat with
  its underside 0.06 over the ground.
- The lift is the game's, not the act's: `pos` itself goes up in the weapon's first update. The lid 2.171 in room 30
  and in room 34 alike (tm6_door6_3, tm6_sidehit) - a constant of the weapon. The cans 0.3265 (slots 2 and 4 of
  room 30), 0.046 for the one by door 204; the hammer 0.2.
- By the numbers the lid's underside is 2.08 over the floor (seen), the can is not over it: its side lies 0.2 to 0.5
  *in* the floor at the root's end, and from 1.1 in to 0.05 over it at the other.
- What differs between hctp_lid's pack and 2011's chair's beside the meshes: the root's sphere. The chair's is zero
  (0, 0, 0, 0); ours is the lid's own (-0.07, -0.22, 2.95, r 3.38), set in `model()`. 2011's can and hammer have a root
  sphere of their own. Whether the game takes the resting height from it [G]: asked of the core.
- The lid's slide in room 30 begins in the update the men arrive through door 204 (the man with the hammer 7 from it)
  and there is none in room 34 [L: pushed by the men, not read in code].
- Later the same day (hctp-baseline, tm6_sidehit room 34, tm5_tvc): **the lift goes by type, not by the root's sphere.**
  Lid 2.171 and hubcap 2.170 / 2.171 (root spheres r 3.38 and 3.31); can, hammer, TV 0.200; the extinguisher (type 37)
  about 5.7 to 5.8, which leaves it about 5.3 over the floor lying on its side [numbers; no picture yet]. So the
  root-sphere guess above is out. The rule is in the game's code (a table by type, or the like= weapon's nodes read by
  type): asked of the core.
- **The cause (svr-fighter, 25 Dec, read in code; its fix written, not built):** the height comes from the like=
  weapon's settings record, not from the model. `sub_82280608` fills the stage check's balls from set 0 of the
  settings (4.1l); `sub_821E5910` pushes the weapon up until every ball is clear of the floor, and that push sets
  "sup". Lift = the ball's lowest point - the rest act's root height - 0.08. like=4 (ball r 2.6): 2.6 - 0.35 - 0.08 =
  2.17. like=65 (ball y 5.2, r 1.5): 6.7 - 0.8 - 0.08 = 5.82. The can (r 3.2, 4 degrees): 0.3265 on y = 0. As logged.
  The fix: while a rooms' own weapon plays act 15000 the ball's lowest point counts as pos, in HCTP's and SYM's rooms.
  So act 15000 alone decides the resting height (the "by the act alone" numbers), and every set's 15000 must keep the
  weapon on the floor. Act 15010 (standing; HCTP's classes 3 and 11 have one) came later: core 315f3b1a, below. The packs stay as they are.

### 4.1x HCTP's own rule for a lying weapon's height (25 Dec) [C code read in the ELF for the balls; the push itself L]

`CWeaponReflect::ActionLink` 0x20E690 (the weapon's "REFL" part) builds the weapon's stage-collision balls every update
from **the PROP hit spheres** (`CWeaponProp::GetPontNum` / `GetPontVert`, the same rows that hit a man): each point is
turned by the weapon's bone-0 matrix, the radius is the row's fourth value, and they go into an
`objCubeSphereCollision` (`AddSphere` 0x141E20, `Update` 0x141D80). Exceptions in that function: in act 15160 (loose in
the air) a radius is at least 3.0; the chair (4) in act 15010 uses the point (-1.5, 1.5); table 5, ladder 11, weapon
170 have their own; the bike (35) gets a flag. Nothing else for our weapons.

So HCTP has no height per weapon in a table: the act gives the root's height (one per class) and the balls keep the
weapon out of the floor: a push straight up until the lowest ball is clear (read 26 Dec, last point below); it is
how 2011 does it with its own balls (4.1w). `objCubeSphereCollision::Update` only makes the balls' box.

With that rule, HCTP's own model and act 15000 (+ = in the floor, - = air under it; push = lowest ball point - root height, if positive):

| weapon | root up | lowest ball | push | underside by the act | with the push |
|---|---|---|---|---|---|
| display dummy | 0.90 | 2.70 | 1.80 | +1.54 | -0.26 |
| lion head | 2.76 | 3.50 | 0.74 | +1.07 | +0.33 |
| can | 2.76 | 3.50 | 0.74 | +0.70 | -0.04 |
| barrel | 2.76 | 3.50 | 0.74 | +0.32 | -0.42 |
| extinguisher | 0.80 | 1.60 | 0.80 | +0.48 | -0.32 |
| hubcap | -0.20 | 0.40 | 0.60 | +0.31 | -0.29 |
| lid | -0.20 | 0.40 | 0.60 | -0.06 | -0.66 |
| blue chair | -0.20 | 0.00 | 0.20 | -0.21 | -0.41 |
| box | 2.76 | 3.00 | 0.24 | -0.06 | -0.30 |
| TV | 2.76 | 0.00 | 0 | -0.08 | -0.08 |
| bat / hammer / pipe | 0.90 | 0.50 | 0 | -0.44 / -0.51 / -0.68 | the same |
| locker door | 0.00 | 1.50 | 1.50 | -0.32 | -1.82 (HCTP's own by its code, see the last point; not seen on a PS2) |

The balls are in every room's hctp.txt already (`weapon_spheres`, in the built model's frame), so the game can do this
without a manifest key.
- The core has this rule in code (25 Dec, committed, not built): a loose room weapon meets floor and walls with its
  own `weapon_spheres`, turned with it, in 15160 (radius at least 3), 15170 and 15000. Since core 315f3b1a (26 Dec; not built, not played) in 15010 too, if the room's set has HCTP's 15010 for the weapon's type (so not with mods_b50b and older): the locker door by its spheres as they are, `hctp_chair` with x -1.5, y +1.5 for both rows.
- The chair's point in act 15010 (0x20E7DC on): for weapon number 4 the row's x becomes -1.5 and its y +1.5 (y is
  down: 1.5 under the root); z and the radius stay the row's. Both of the chair's rows get it. The checks in that
  function go by weapon number (+0x30; `GetPontNum` takes number x 3 + variant), so 5 is the table, 11 the ladder,
  35 the bike; the locker door (55) has no case of its own.
- The locker door's 1.82 stands by this reading: class 11's act 15000 is the root at 0 with no turn, the door's model
  lies flat (y -0.70 to -0.32), its three balls reach 1.5 under the root.
- **The push, read (26 Dec, svr-fighter's question after m9's picture of the door 1.7 up) [C code in the ELF; not seen
  on a PS2]:**
  - `CReflectControl::Action` 0x1DE9A0 goes over every awake object (+0x188 bit 0) not in acts 1682-1684, and over each
    of its balls with a radius and without flag 2: `PlaceStandard` 0x1DD8A0 moves the ball, the largest move per axis
    of all balls wins, and `CReflect::SetLocTrn` 0x1E02F0 adds that to the object's place (+0xE0) and to every ball.
    A ball with flag 1 gives no y (a held weapon's balls, lent to the man).
  - `PlaceStandard` begins with the floor: if the ball's y + radius is over 0 (y is down, the floor is the plane
    y = 0), y becomes -radius. Straight up, nothing sideways. It is left out only when the owner's +0x195 bits 2 and 3
    are both set; a weapon's bit 3 is cleared when it is made. No act is asked. Stage objects and the ring come after.
  - The flag word: 0x10 = the floor's kind is noted in the owner, 0x20 = objects with id -2 are not met, 4 = no stage
    objects, 2 = ball left out, 1 = no y. Flag 8 (variant 0) is not asked in `PlaceStandard`, `RepulsionSquare` or the
    control. A loose weapon has 0x30 or 0x38: every ball meets the floor.
  - Gravity is on in 15000: `CWeapon::ExAction` 0x20DE40 sets +0x18B bit 3 and clears the fall speed at the act's
    start; `CCharGravity::ActionLink` 0x1CC7E0 lets the place's y fall no further than 0 and clears the speed while
    the floor is touched. So the weapon settles with its lowest ball on the floor.
  - After 64 updates in 15000 `CWeapon::Action` 0x20B890 clears +0x188 bit 0: the weapon sleeps, no update and no
    balls, where it lies, until an act is started on it.
  - Nothing else gives the door a height: the cases in `CWeaponReflect::ActionLink` go by weapon number (4, 5, 11, 32,
    35, 101, 103, 170), none for 55. The door's PROP row (550) is the first three balls of the table's (50):
    (0, -2, 0, r 3.5), (-5.5, -2, 0, r 3.5), (5.5, -2, 0, r 3.5), and its class is the table's, 11. So HCTP's door lies
    as high as its folded table's root: 1.5 up, 1.82 of air under the thin door. A leftover of the table's settings
    [my reading of why], and HCTP's own look. The core's rule is the same rule; no change asked.
- **Our change (Main, 26 Dec, for the build after m9): the locker door alone lies on the floor**; every other weapon
  keeps HCTP's height (the table above). Floating weapons are on the user's 2.3.0 list; the user can turn it back.
  `hctp_weapons.rest_line` writes `weapon_rest hctp_lockerdoor -0.32` into hctp.txt beside the weapon_spheres lines
  (`REST = (55,)`): the model's underside as built, y down, measured on the model (-0.3197). The core lays the resting
  weapon (act 15000) so that this height meets the floor; weapon_spheres stays for hits, pick-up, throws and the other
  acts. In the online value (not in match_file.LOOKS); a set without the line plays by the balls. SYM's rooms with the
  door need the same line (sym/build_room.py copies only the weapon_spheres lines of HCTP's set today: told).
  [C the line, by a build of the door in memory; the game's side not built, nothing played]
- **Taken back the same day (Main):** the user's rule is to keep HCTP the same, and the 18 cm are HCTP's. `REST = ()`:
  no weapon_rest line is written, nothing for SYM's door. Main asks the user; only the user's yes puts 55 back.
  The line came in with 942edbaf and went out with b2926d6f; no room set was made in between. No SYM room has the door.
- **The user's yes (26 Dec, asked in the core's chat): the locker door shall lie flat on the floor.** OURS, the
  user's wish, against HCTP; only the door, every other weapon keeps HCTP's height. `REST = (55,)` again: the line
  `weapon_rest hctp_lockerdoor -0.32` is written as described two points up. The game's side is 8321a8fa: it takes
  the number as defined here (the model's underside as built, y down, from the weapon's first part), in act 15000
  only; builds up to m11 ignore the line and play as before. The line goes into the single remaking of all rooms,
  no set of its own. [C the line; the game's side syntax-checked, not built, nothing played]

### 4.1x2 Bending: a trial lid with a second bone (27 Dec) [C the model by reading it back; not built into a set, nothing played]

HCTP bends the lid, the pipe and the can by their model's bone01 (re_play_rules.md 13.7); our weapon models have had
every vertex on the root. For the core's proof that it can turn a weapon's bone by code, `hctp_weapons.model(...,
bend=<node name>)` makes a weapon with that part on a second node, a child of the root at HCTP's bone01's place.
No set is made with it (`build` never passes it); without it the output is as before.
- HCTP's lid (n08, room 30): nodes root, dummy01, n08, bone01 at (0, -0.6, 0), dummy02. 61 vertices in model space,
  21 on bone01: the part from x -2.30 to -0.26 (the root's part: x 0.74 to 4.30). Pipe k0148: bone01 at
  (-4.18, 0, 0), half the vertices, x -10.08 to -6.54. Can n09: bone01 at (0.98, -2.73, 0), 7 vertices in the plane
  x = 0.98. The blue chair k0003 has no bone.
- The lid is like=4: its nodes are the 2011 chair's (root, bone03, bone02, bone01), which the game looks up by name.
  So two trial forms, in `E:\SvR2011 Work\hctp\lid_bend_trial`: `a_bone04` (a fifth node bone04 for the part, the
  chair's three untouched; palette [1, 5]) and `b_bone01` (the chair's bone01 node moved to HCTP's place; palette
  [1, 4]). Vertices, strips and uvs are those of today's model in both, so at rest they look the same as long as
  the node's pose is its rest pose.
- The trap that made two forms: the lid's set (type 3) is completed with 2011's chair keys, and if a weapon track
  there moves the chair's bone01, form b's part moves with it [L, not looked at]. No motion can name bone04.
- Axis: the lid keeps HCTP's own frame (R = 1, t = 0, its set is on), so HCTP's "about z" is our z, about the
  node's place (0, -0.6, 0). Sign, if HCTP's count goes into the node's z turn as the file's own turns do (the
  same convention our props' nodes use, hctp2jboy.turn): +5 degrees takes a point at -x towards -y, the part's far
  rim goes UP (y is down). [L the sign: by the convention, not seen]

**In the converter from 29 Dec (the core's choice: form a, `bone04`, for all three; chosen from these notes, no
picture yet).** `hctp_weapons.BEND = {8, 9, 148: 'bone04'}`, given by `build()`. Read back from packs built in
memory, vertices equal to the packs without it [C]:

| weapon | nodes | bone04 | at | vertices on it | pack bytes |
|---|---|---|---|---|---|
| lid 8 | root, bone03, bone02, bone01, bone04 | node 4, palette entry 5 | (0, -0.6, 0) | 25 of 69 | 104,284 -> 104,364 |
| pipe 148 | root, bone01, bone04 | node 2, palette entry 3 | (-4.183, 0, 0) | 24 of 57 | 10,020 -> 10,100 |
| can 9 | root, bone01, bone03, bone02, bone04 | node 4, palette entry 5 | (0.98, -2.727, 0) | 8 of 105 | 62,192 -> 62,272 |

The lid's pack is byte-equal to trial form a. Not in a room set before the final remake; nothing played.

The manifest line (core 52ee1403, for m34, not built): `bend=turn <axis> <degrees a hit>` or `bend=move <axis> <distance
a hit>` moves the model's LAST node; limits 20 degrees or 1.0 a hit; no line, no bending. `hctp_weapons.BEND_BY`: lid
`turn z 5`, pipe `turn y 5`, can `move y 0.1`. The sign, read in the game's code (main 6f6abbb6, hctp/doorscene.cpp `Bent`): it turns the bone's axis ROWS
(row x' = c x + s y, row y' = c y - s x), so a point of the part goes (x c - y s, x s + y c): the same sense as
HCTP's files (`yobj.euler`, v @ Z), and the y turn likewise (x c + z s, -x s + z c). So HCTP's +5 is our +5: the
lid's far rim (at -x) goes UP, 45 degrees after 9 hits; the can's end goes 0.9 down. [C by the code; L that
HCTP's count goes into the bone's turn with the file's sense; not seen in a game]) said up. Which way HCTP
bends is not seen; a picture on m34 decides, and the cure for a wrong way is the number's sign. [L]

### 4.1y Jumps by op 49 ended in weapon type 0 (26 Dec) [seen by core in tm8_giv201; the fix C by data, not played]

- Seen with room set mods_b51 (all seven sets on): a thrown barrel (201, type 33) went 15090.33, then 15160.0, then
  15170.0 for good. Nobody can take a weapon in 15170. The locker door was right (its jumps are op 50 with 5).
- Why: op 49 is HCTP's JumpAct(act) with variant 0, which in HCTP is class 0, the can's and the barrel's. 2011 takes
  it as weapon type 0, none of ours. `_retype` changed only ops 50 and 51.
- Fix in `hctp_weapon_motions._retype`: in HCTP's own keys an op 49 to a weapon act (14000-15999) becomes op 50 with a
  type, by the rule a named class 0 already had: the set's own type where the set is class 0 or has that act, else
  type 33 (class 0's set). Op 49 to the men's acts (443, 476) stays. Both games give op 49 three bytes and op 50 four.
- The maker's check (`read_back`, which stops a build): no key of HCTP's in a set jumps to a weapon act by op 49.
- Checked by building all seven sets in memory: no fault, no op 49 to a weapon act left in HCTP's keys, and every jump
  of theirs to a weapon act names the set's own type. Left as they are: 2011's own keys 15935-15938 y0 under type 15
  (op 49 to 15020).
- **All seven types, checked in the finished set (Main's order, 26 Dec):** `py hctp_weapon_motions.py jumps <2011 game
  folder> <mod folder> ...` reads finished mods' banks without the disc (`check_jumps`; exit 1 on a fault). A key of
  HCTP's is one the player's game does not have byte for byte under that type. Faults: a jump to a weapon act by op 49;
  a jump naming a type that nothing answers; a throw (15090 / 15100) whose jump to 15160 / 15170 / 15000 leaves the
  type, or a type lacking one of the three. A build runs it too (`add_sets` stops).
- On mods_b51 it finds 34 faults a room: op 49 in types 33 (15 keys), 15 (7), and 15180 / 15190 y0 of 2, 33 and 37;
  the throws 15090 / 15100 of 33 and 15 leave the type. Types 2, 3, 5, 16 and 37 name their type in the throws.
- It also found type 5's 15251 / 15252 (y1, y2) jumping to 15700.5, which nothing answers: they are HCTP's table
  breaking under a man, and 15700 (the broken table) was left out of the door's set. Both are left out now (`SKIP`);
  2011's own 15251 answers as it did before the set was on. Whether 2011 ever breaks a locker door is core's to say.
- With both fixes, all seven sets built into 2011's backstage bank in memory: no fault; every throw goes 15090 /
  15100 -> 15160 by a jump naming its type; 15170 and 15000 are in every set (the game's code goes on to them).
  Not played.
- **The tyre (type 16), found by core in mods_b51's banks:** its base keys are the chair's (`BASE`), and their jumps
  still named type 3, so a man with a tyre would go on in the chair's acts (most likely by 15936, the pick-up).
  `_rebase` names them 16 where the set has the act (all of them: 75 jumps in the base keys, 58 left in the finished
  set of b51 after HCTP's keys replace some). `check_jumps` reports such a jump. After the fix every jump in the
  tyre's set to a weapon act names 16 (83 by op 50, 3 by op 51), no fault. Not played.
- It needs a room set after mods_b51: mods_b52 (hctp-effects).

### 4.1z The men's own stances as YMBs clips: `hctp_stances.py` (26 Dec, core's request) [C by data; not in a game]

- Why: backstage a man stands in 2011's 20500, a YMBs clip; his own stance and the worn-out 1705 are YMKs motions
  the stand's layers cannot play (re_play_rules.md 17.30, rows ALL-82 / ALL-83). `hctp_stances.py` makes them into
  a small bank, `stances.ymb`, as `hctp_armed_walk.py` makes the armed stand: id = the act, x 10, y 0, the form of
  2011's 20500 x 10, the same closing key. Source: the player's 2011 game (m.pac MOT/BM03 item 1), no disc.
- **2011 has three stances, not forty.** Slot 0 of the 329 records in the player's chEtc.pac CHAR/PRO: 1700 for 240,
  1775 for 31, 1788 for 1, 0 for 50 (and 7 records of another kind). Item 1 has no 1788. Beside them it has 1705,
  1777 and 1794, which no record names; 1794 does not go round.
- **A stance is a way in and a loop.** Its last update has op 1 with the update it goes back to: 1700 to 7, 1705 to
  12, 1775 to 21, 1777 to 0. 1705 and 1775 start from one and the same key (root 8.54 up, hands 13.16 and 11.09 up:
  arms out at shoulder height) and reach their first own key at 13 and 21. The clip is the loop alone.
- Time: YMKs counts updates, a YMBs clip frames of two updates (rotations once a frame, root and limb ends twice;
  read from `ymbs_retarget.build_motion`, not measured in a game). 1700: 47 updates, 24 frames; 1705: 44, 22;
  1775: 358, 179; 1777: 30, 15.
- Test file `E:\SvR2011 Work\hctp\stances_test\stances.ymb` (1700, 1705, 1775, 1777): 10 KB, the same bytes from
  two builds, each key read back within 0.40 units of its own pose. All of 2011's (1700, 1705, 1775) would be
  about 9 KB.
- Floor, posed as the game poses YMBs (ankle / toe height above the floor): 20500 x 10: 0.98, 1.02 / 0.13, 0.19.
  1700: 0.91 / 0.08. 1705: 0.79-0.86 / 0 to 0.04 under. 1775: 0.85-1.04 / 0.04-0.20. So the same floor within
  0.2 units. Root: 20500 9.41 up, 1700 8.84-8.88, 1705 8.31-8.59, 1775 9.33-9.35. 1777 stands 0.2 higher on its
  feet (1.2 / 0.37) and does not move.
- Who has which (26 Dec, later): 1775 is the women's stance (Natalya, Maryse, Mickie James ..). 1788 is record 255,
  the REFEREE; its motion is in the referee's banks only (m.pac MOT/RUNR and MOT/RUTN item 0, YMKs x 0-4), in no
  YMBs bank. Slot 0 = 0 are the records without a superstar (0-11 ..). Scanned: every YMKs / YMBs bank of m.pac's
  MOT, MVMT and CAF entries that reads as a PACH (11 MOT entries do not and were not read).
- Created men: the move list the menus use (misc.pac MOVS/WAZE, 2778 moves) has no move from 1700 to 1859, so the
  create-a-moveset menu offers no stance; a created man keeps the slot 0 of the record he is made from.
- Travelling in the package: asked of Main by core; in no package until Main answers. Core: the file would count
  in the rooms' online value as "stance", the whole file, as armed_walk.ymb does as "walk".
