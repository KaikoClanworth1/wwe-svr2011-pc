# Own motions for a mod weapon: short design

For review by Main. No game code is written yet. "Measured" = seen in a test game's log or read in the
recompiled code. "Guess" is marked.

## 1. What the trace showed (measured, 23 Dec)

Two runs by the Testing chat, exe = main 88cc469f + trace 9b747de2 / ac27a323, rule 4D, nobody a CPU:
stock dumbbell (model 27) and the mod `k24_microphone` (model 160, like=27). Both weapons are type 58.
The 31 trace lines are the same for both, frame for frame.

| what happens | id | key (x, y) set on | caller |
|---|---|---|---|
| weapon made, lies free | 15010 | (58, 0) weapon | 821D2190 |
| pick up (A) | 15080 | (58, 0) person; (58, 1) weapon, twice | sub_8218FDD0; 821FCFF8 |
| in hand, 46 frames later | 15020 | (0, 0) person; (58, 1) weapon | sub_8238BAB8; in sub_821FD4B0 |
| swing (X) | 15120 | (58, 0) person; (58, 1) weapon | in sub_82297D40; in sub_821FD4B0 |
| it connects, 33 frames later | 15121 | (58, 0) attacker; (58, 1) victim; (58, 2) weapon | sub_8218F550 twice; sub_823042C8 |

- A two-person weapon motion goes through `sub_823042C8(attacker, victim, id, x)`: it calls the general pair
  setter `sub_8218F550` (attacker y 0, victim y 1, both with the x it was given) and then sets (id, x, 2) on
  the weapon the attacker holds. 38 call sites in 26 functions.
- `sub_8218F550` writes attacker +96 = victim and victim +96 = attacker at its entry, before both setter
  calls. The log agrees: on the victim's line +96 is the attacker. So at the setter the victim can be tied to
  the weapon through the game's own data: victim +96 -> attacker -> +1828 -> weapon.
- The victim held nothing and his motion x was 0 before; his key still gets x 58, the attacker's weapon type.
- The y of the weapon's track tells the form: 1 in a one-person motion, 2 in a two-person motion (y 1 is the
  victim there).
- The hold: the person gets (15020, 0, 0), so his own arm pose is shared by all weapons, and the weapon gets
  (15020, 58, 1). His standing motion is then 20400 with motion x (+216) 58. No trace line for 20400 came,
  so 20400 does not go through this setter with that id (or not in these runs).
- B does nothing with type 58 (it throws a chair, 15925). The drop press for this type is not known yet.
- The mod loads and behaves as the dumbbell: picked up, held, hit, 21 health taken. The texture shows (red
  and white logo), not black. The grip can not be judged yet: the weapon is in the hand away from the camera.
- At 15121 the game puts the pair 9.2 units apart (a chair: 12.4), facing each other. My converted 2K24 pair
  starts 9.97 apart.

Corrections to my earlier notes: the standing light hit is 15120 (swing) + 15121 (connect), not 15110/15111.

## 2. Design (choice (a), as approved, made exact)

Unchanged without such a mod: every step below starts with "is there a mod weapon with its own motions in
this match"; if not, the hooks do what they do today.

**Data.** A weapon mod may carry a motion file. At match load, each such weapon in the match gets a private
x, 128 + n (stock uses up to 112). The port keeps a small table: private x -> the like's type, and the set of
(id, y) the mod has.

**Completeness per id.** A mod's id is used only if it has every track the game asks for with x = type for
that id: 15080 needs y 0 and 1; 15120 y 0 and 1; 15121 y 0, 1 and 2; 15020 needs only y 1 (the body's key
has x 0 and stays stock). The packer in the Mod Maker refuses an incomplete id; the game checks again.

**One place: the existing hook of the setter `sub_82396E80(object, id, x, y)`.** Find the weapon W this call
is about, from the game's own data only, and by y first (Main's change 1: a victim who holds a weapon himself
must not take his own):
1. object is one of the 72 weapon objects -> W = object;
2. object is a person and y = 0 -> W = the weapon he holds (+1828), if any;
3. object is a person and y = 1 -> W = only the partner's weapon: his +96 is a person, that person's +96
   points back at him (sub_8218F550 writes both), and that person holds a weapon. Never his own.
   A person with y >= 2: no W.

Then:
- x = W's type, W is a mod weapon with id complete -> x becomes W's private x.
- x is a private x, and there is no W, W has another private x, or W lacks the id -> x becomes that private
  x's like type. This is the trap Main named: a private x comes back out of person +216.

**A pair decides the same three times** (Main's change 2). The decision is a pure function of (W, id): no
state of ours. Attacker and victim: their two setter calls in sub_8218F550 are five instructions apart with
only `stw r27,96(r26)` between them (read), and both lead to the attacker's weapon. The weapon's own call
comes after the rest of sub_8218F550 (not read to the end), but there W is the object itself (rule 1), so it
decides as the other two did as long as it is the same weapon; if the game itself picked another object
there, stock would be just as wrong.

**Not proven:** that no one-person motion is ever set on a person with y = 1. The setter has 36 call sites
with a fixed y = 1 in 26 functions and 39 with a computed y; the ones seen in the runs are the weapon (y 1 in
a one-person motion) and the victim. Rule 3's mutual +96 check and "id complete with a victim track" make a
stray case fall through to no change. The debug trace gets a line for it.

**Limit** (Main's change 3): the checks "is there such a motion" (`sub_82394520` and its like, with the
like's type, before the setter) see the stock motion. So a mod can replace ids its like's type has, never add
one. The packer refuses an id the like's type lacks: "<like> has no motion <id>: a weapon mod can only
replace motions of the weapon it is like".

**Lookup `sub_823941F8` (already hooked).** A key with a private x is served from the mod's records. The
"is there such a motion" checks (`sub_82394520`, 133 sites, e.g. before the swing starts) run with the
like's type before the setter, so they see the stock motion and answer as today. Right for the first set,
where every own id replaces a stock one.

## 3. Everything touched (filled in after reading, 23 Dec)

| item | what I found | decision |
|---|---|---|
| key | read: the search key is id<<16 or x<<8 or y, x is one byte; 68 bank slots per list, each a sorted table of 16-byte entries at bank +272 | private x 128-191 fits (192-255 belongs to the HCTP rooms: 0xC0 or type, in the same two searches) |
| where the mod's records live | read (move_packs.cpp): move packs already add motions with any (id, x, y) to the bank files at install, and the port's search finds entries added after the stock ones | same road: the weapon mod's motions are merged at install with their private x already in the key. No new loader, nothing patched at match load |
| private x numbers | read (online_mods.h, net_stats.cpp): online only the match's mod weapons must be the same (the host's weapons that every player has; each PC has its own ids for mods), not the installed set. The step check hashes person, motion id and positions, not +216 | Main's change 4: two numbers. In the bank file the key has an install-time x (128 + n by sorted folder, this PC's own). In play the x is 128 + the weapon's place in the match's list of such weapons, sorted by mod key: the same on every PC. The lookup hook turns the match's x into this PC's install-time x. Adding a mod later changes nothing in play |
| setter object | read (sub_82395E10): the object holds id / x / y at +212 / +216 / +220, the key before at +228..+236; the setter also hands the key to sub_82155560 and the owner (+36) | the private x is in the game's own fields after the setter |
| readers of +216 | counted: 319 functions read +212 and +216 together; about 170 of them compare x with a fixed number (0-37, 43, 50, 56, 60, 82, 88, 89, 100, 103, 110, 111, 120, 205, 240, 250). None with 58. Not a handful | see below |
| who asks the lookup | read: the lookup and its wrappers (sub_82394308, 82394440, 823944B0, 82394520, 82394608, 82394818: about 150 call sites) get only (banks, id, x, y), never the object. The motion that plays is fetched through a virtual call from sub_82395D58, also by key only | see below |
| recordings / replay | read (match_record.cpp): they store each person's motion id (+212), not x | not touched |
| match black box, missing-motion guard | read: they go by id | not touched |
| grip fallback (steel chair's motion) | read: only for x 2-63 | a private x never falls back to the chair. Wanted: a mod's id is complete or not used |
| Switch | the setter hook reads r3-r6 only | no register entry |

**+216: private x in the field** (agreed by Main, 23 Dec, with step 0 as the guard). Why not beside it:
- Nothing at the lookup knows whose request it is. "Beside" would need the port to tell every one of about
  150 lookup sites which object asks. The ones that matter most are exactly the ones after the setter: a
  motion's length, its events (the hit window), its follow-up. They take x from +216. With the like's type
  there they would read the dumbbell's events while the microphone's motion plays.
- "In the field" needs no hook besides the two we have: the game carries the x to every later lookup itself.
- Its risk is a comparison of x with a fixed number while a weapon id is set. Counted above: none with 58,
  and the numbers used lie outside 128-191 (nearest: 120 and 205). Whether one of them is a range check that
  128-191 falls into is NOT read (170 functions). Guard for that: a debug-suite run of the stock dumbbell
  with its x forced to 128 by a test switch, and its stock motions copied under that x: it must play as
  the stock run did, line for line in Testing's trace. That is one test, and it tests the whole chain before
  any 2K24 motion is in.

## 4. First set (after this design is accepted)

15020 weapon track (the grip), 15120 (swing: body + weapon), 15121 (connect: attacker and weapon from
2K24, victim = 2011's own fall, as decided), 15080 if it fits. Drop: waits for the button.
Events (hit at key 4, landing, free to move) and the cut at Breakout go in with 15120 / 15121.
Order: 0. the forced-x run of the stock dumbbell (above). 1. only the 15020 weapon track, because it is one track, shows at once in the hold picture, and
proves the whole chain (private x, setter, lookup, records) with the least that can go wrong.

## 5. Step 0 (written, not compiled): branch k24-weapon-x

`SVR2011_TEST_WEAPON_X=58:128`, debug suite only: the stock dumbbell's weapon motions are set with x 128 by
the rule of section 2, and the two searches (sub_823941F8, sub_82394740) read 128 as 58. Log lines
"weapon x test: ...". To pass: a full match with the dumbbell goes as without the switch - hit, miss, block,
drop, thrown, pulled from under the ring, pinned while holding, the victim holding a weapon too - and no line
"y 1 on a person without a partner". One hit alone proves only the hit (Main).
Known gap: a motion set by another road than sub_82396E80 (the idle 20400 gave no trace line) keeps the type.

## 6. What 2011's hold track is (measured in the files, 23 Dec)

The weapon track (y 1) of the hold 15020 is one key for every weapon type: a place (three floats, 0.01 model
units) and a turn (bone 0, three angles), with two small events (06 0c or 06 00, then bc). Guess: place and
turn are the weapon's root in the hand's frame; the events say which hand or bone. Examples:

| type | place | turn x y z (degrees) |
|---|---|---|
| 58 dumbbell | 100, -30, 5 | 0, -90, 0 |
| 4 | 98.05, -25.79, -12.8 | 0, 0, 175 |
| 43 | 116.22, -44.31, 44.16 | 85.8, 3.8, -131.3 |
| 3 steel chair | 78.98, -67.39, -270.36 | 45.8, -85.9, 130.5 |

So the dumbbell sits 10 cm along the hand, 3 cm and 0.5 cm off, turned a quarter about y. Models: the
dumbbell's bar runs along x, centred on the origin (36 cm). My microphone also runs along x (22.7 cm): head
and cube towards -x, thin handle towards +x, origin inside the handle, its axis 0.7 cm off in z.
What follows: with the dumbbell's own track the microphone already lies along the grip, with the hand on
the handle. Not known: which way the head points (thumb side or little-finger side); the bar is the same
both ways, so stock gives no answer. Testing's picture from the weapon side decides. If it points down, the
microphone's own track is the same key with the turn 0, +90, 0 - a one-key record, the smallest own motion
there can be, and still the right first one after step 0.

**Seen in game later the same day (Testing, run 20261223-072110_ctest): the microphone is NOT in the hand.**
It floats level beside the thigh, 20 to 30 cm below the closed, empty fist, head to the front; in the swing
the raised hand is empty. So "already lies along the grip" above is wrong in the game, and I can't explain it
from the files (same pack structure, node, palette and keys as the dumbbell; origin inside the handle).
Controls built for Testing (F:\SvR2011 2K24\out): ctl_dumbbell (the stock pack byte for byte as a mod) and
ctl_dumbbell_rt (the same model written again by jboy.py), against the stock dumbbell from the weapon side.
Until they are back the grip is open, and no own motion is built on it.

Also from Testing: X is a plain strike from about 8.5 units (attacker 15120, victim's normal reaction 381,
10 health, nobody moved) and the two-person 15121 only from farther off (bell distance: 21 health, both
placed). The first own body motion is therefore 15120 alone.

## 7. Why the microphone is not in the hand (Extras, checked by me in the files, 23 Dec)

The match never had the dumbbell's motions. Grip types with their own bank, read from m.pac MOT:
WEAP (Extreme Rules) 2 3 4 12 14 15 30 33 35 42 43 44 45 46 57 63; WEAT (plain match) 2 3 4 12 15 57;
WEPB 2 3 4 5 14 30 33 37 44 45 46 61 62 63; WE00 all of them plus 58. Type 58, the dumbbell, is only in
WE00, which a match does not load. The port's grip fallback (superstar_mods.cpp, hook of sub_823941F8)
then plays the steel chair's motions (type 3) for every key asked with x 58. The chair's hold key is place
(79, -67, -270), turn (46, -86, 131): 27 cm from the hand along z. That is the gap in the pictures.
Strong explanation, not yet proof: Testing's picture of the stock dumbbell in rule 4D must show the same gap.

What it changes:
- Section 1's table lists REQUESTS. What played for 15020 / 15080 / 15120 / 15121 with x 58 was the chair's.
  So the swing and the hit seen so far are the chair's too, and the reach (9.2 units) is the chair fallback's.
- Section 6's dumbbell key (100, -30, 5), turn (0, -90, 0) is right as data but not used in a match. I read
  WE00 and took it for what plays: my mistake. w11_grip.py must name the bank it reads.
- The replace-only limit: "an id the like's type has" means has IN THE MATCH, own bank or through the chair
  fallback, because that is what the game's checks see. A private x never falls back (the fallback is for
  x 2-63), so an own id must be complete.
- The first own motion stays the 15020 weapon track, and it now has a job: with the dumbbell's WE00 key
  under the microphone's private x, the microphone goes into the hand. The wrestler's own motions stay the
  chair's until 15080 / 15120 / 15121 come from 2K24, or until matches load the missing types from WE00
  (Main's plan for after 2.3.0, memory measured first).
- Without game code, for now: like=88 (kendo stick, type 44, own motions in Extreme Rules; hold place
  (51, -33, 14), turn 0; its model runs along z, 12 units, the grip at the origin). The builder then has to
  turn the microphone's handle from x onto z. Swings and sounds would be the kendo stick's; a plain match
  has no type 44. Main decides whether that is wanted as a stopgap.
- Step 0 is not changed: 128 reads as 58 and then falls back to the chair as today.

**Proof (Testing, run 20261223-072852_ctest, shot_900001.png):** the stock dumbbell floats at the same place
as the microphone, and the log says "no motion 15010 for grip 58 in this match - the steel chair's instead".
The microphone's model and the weapon-mod path are cleared.

More from Testing, seen in game:
- Drop for type 58 (chair fallback): A again while holding; the hand is empty the next frame, the person goes
  to motion 20500, there is no drop motion. B does nothing.
- Light X with the chair, victim in front: at 10 units a plain strike (15120, victim 381, -10); at 7 units
  15121 on both 33 frames later (-21, attacker put 10.6 units from him); at 5 units with the victim in another
  standing state 15150 (victim 385, -10); at 4 units 15121 again. So which motion comes is not distance alone.
  Own motions to cover a light hit: 15120, 15121 and 15150.

## 8. The first set: the whole type, not three ids (Main, 23 Dec)

No stopgap; like=27 stays. A mod that brings its motions does not depend on what the match loads, so the
microphone's first set brings every id its type has, not only the ones 2K24 gives us.

Base: the dumbbell's own keys in MOT/WE00, type 58 (measured): 20 ids, x 58 (and x 0 for some), tracks:
15000 (0), 15015 (0), 15020 (1), 15080 (0 1), 15110 (0 1), 15111 (0 1 2), 15120 (0 1), 15121 (0 1 2),
15150 (0 1), 15160 (0), 15170 (0), 15180, 15190, 15250 (0 1), 15251, 15490 (0 1 2), 15500-15502 (0 1),
16000 (0). They are 2011's own and fit the grip.
- The Mod Maker copies these keys from the PLAYER'S m.pac at conversion, under the mod's private x. They are
  game data: never shipped in the tool or in a shared mod file. (To settle with Main: a .svrmod made this
  way then holds game data; either the keys are copied again at install on each PC, or such a mod is not
  shareable as a file.)
- On top, from 2K24 where we have a clip that fits: first 15120 (swing), then 15121 and 15150 (the three a
  light X can give, Testing's reach probe), 15080 (pick-up). Each replaces the copied key of the same id.
- What the type does not have and a match still asks with x 58 keeps the stock road, which today is the
  chair's: 15010 (lying free: the trace's first line; the dumbbell's own are 15000 / 15015) and whatever of
  the chair's 61 other ids (throws 159xx, 15481 under the ring ...) the game asks for a dumbbell. Per id:
  acceptable as the chair's until seen otherwise; step 0's full match shows which are asked at all.
- Drop: type 58 has 15500-15502 in WE00, but in the match A just empties the hand (motion 20500, Testing).
  Whether 15500 is ever asked is for the trace.

## 9. The Python side: port/tools/k24_weapon_motions.py (23 Dec)

Agreed with Main: the shared mod carries only its own parts and the line "base like"; the install step copies
2011's keys from the player's own m.pac. If that copy fails the mod still installs and keeps what the match
has, with a clear line. Sharing of 2K24's own parts follows what the Mod Maker does for the other games.

A mod's folder gets `motions.txt`:

    base like
    motion <id> <y> <frames> <file>

The tool is the reference for the install step: `types` (which bank has which weapon type), `base` (the
like's type from the settings table 0x9C41 and its keys in MOT/WE00), `hold` (writes the mod's own hold key,
by default the like's place and turn), `set` (the whole set on this PC: base keys with x = the type, own keys
on top, and the online key).
- Online key = hash of motions.txt's lines and the own files, with the base as its NAME only. A player whose
  m.pac differs gets the same key.
- Measured with it: type 58 has 40 keys in WE00 (20 ids). A hold key read and written back is the same bytes
  for the 8 types of the form "bone 0's turn, then a place" (4, 14, 15, 43, 58, 61, 62, 63); the other 10
  types use a second form (place first, then a bone mask), which the tool reads as "other form" and does not
  write. Weapon types: 27 -> 58, 88 -> 44, 87 -> 43.
- For the microphone (F:\SvR2011 2K24\out\k24_microphone): motions.txt = base like + its own hold key, for
  now equal to the dumbbell's. Not tested in game: nothing reads motions.txt yet.
- For the install step to mind: each bank has its own table of event sizes (256 bytes at 0x10). Keys copied
  from WE00's type-58 bank into another bank are only right if that bank's table gives the same sizes for the
  events they use; check at the copy, refuse with a line if not.

## 10. The first 2K24 body motion as a key file: the swing 15120 (23 Dec, not tested in game)

`k24_retarget.py write ... --id 15120 --hit 24 --end 100` on the clip wpn_atk_mic_vs_stand_f_miss (the
one-person swing; "miss" is 2K24's name for the swing without a victim, which is what 2011's plain strike is).
- Measured in the clip: the right hand is fastest at frame 24 (19 m/s against the hips), Breakout is at
  frame 100. So 51 keys (1.70 s) with the hit at key 12; the dumbbell's own 15120 has 50 keys, hit window
  from key 16. The two fit closely without stretching.
- Events are 2011's own, from the like's 15120 in the player's m.pac, moved in time: the hit window's start
  (event 57) onto our hit key, the last key onto ours. The weapon track (y 1) of the like's 15120 is moved the
  same way. Read back with the game's record reader: 51 keys, events on 13 of them.
- Hands' turn as 2K24's within 0.7 degrees; joints 7 cm (feet) to 17 cm (hands) from 2K24's scaled places,
  as before (no arm IK yet). Root starts at the base and ends 34 cm forward; the like's own starts 27 cm
  behind its base and ends 88 cm forward. What the game does with a root that does not come back (the
  like's last key has an event 52 that may be that) is a guess until seen.
- Picture: F:\SvR2011 2K24\proof\rt_swing_15120.png (2K24's skeleton above, 2011's below).
The microphone's motions.txt now: base like, own hold key, own 15120 body and weapon track.

## 11. First runs in the game (23 Dec, Testing's build b8) and the rule for "base like"

Step 0 (stock dumbbell under x 128) is equal to the plain run to the end, after two fixes found by it: a hit's
data (sub_82155240, EXH) and a motion's sound events (sub_82154B30) are looked up by motion and x, so a private x
reads its like's type there. MBD has no weapon record under any x. Hitting until it breaks: equal.

The microphone with "base like": installs (40 tracks, 81 KB into 3 banks), sits in the fist in the hold and the
swing (pictures), but the hit missed. Measured, body root z in 0.01 units:
- pick-up 15080: the chair's -176 -> -494 (23 keys); WE00's type 58 -347 -> 0 (6 keys), the other way. The holder
  ended 2.5 units behind his start, 13 from the victim. WE00's type 58 set is data no match has played.
- swing 15120: the chair's travels 10.2 units, WE00's type 58 6.2, the 2K24 clip 3.4. The hit window is whole in
  both of the kit's tracks (body 0x57 at key 12; weapon track 87(3f) at 12, 94 at 15).

RULE (agreed with Main): "base like" is written only for a type a match loads (WEAP / WEAT / WEPB), never for
58, 21, 41, 37 and the like. Such a mod brings only the motions it replaces; the rest stays the steel chair's, as
the game's own weapon of that type plays. The game-side reader is unchanged (it does what the line says);
k24_weapon_motions.py refuses the line for such a type (`set`, `hold`) and k24_retarget.py `write` does too, and
a new motions.txt starts without it.
The microphone's motions.txt now (F:\SvR2011 2K24\out\nb\k24_microphone): own hold key, own 15120 body and
weapon track, no base. Its hit from the stock distance, and the swing's reach, are with Testing (runs A and B).
