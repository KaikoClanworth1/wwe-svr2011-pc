# "SYM Winter" and "SYM Plaza (cars)" as Backstage access choices: the converter's side (sym-rooms, 28 Dec 2026)

The user said yes to both on 28 Dec (in Main's chat). Read from `mods_12`'s finished files and main's code at 864f0088. Nothing converted, made or played for this note.
Neither choice exists in SYM: no way leads to Plaza B, and an exhibition match from the ring never has snow (`re_sym_full_backstage.md`). Both are additions the user asked for.

**Settled later on 28 Dec** (hctp-doors' branch backstage-access 58130f40, its page's section "SYM WINTER and SYM PLAZA (CARS)"; written, not built or played). Where the text below differs, this counts:
- **Plaza B stands 400 further in x: x 405 to 645, z -588 to 72 as before.** At its old place it reached over the line between ring and rooms (z -157), and a man past it would have counted as at the ring. Behind the ring it doesn't fit: 660 long,
  and 2011 finds walls only within |z| < 600; x has no such limit (10_rooms.md 2.5). doors divides ring and room by a second line, x 380. An older set isn't offered on the match card.
- **So Plaza B does need a new sym138**, a converter run for this one room; mods_12 stays as it is. The change is one line (`sym_tables.py` `ASIDE`): every place comes from the room's one offset, so all moves together: start places, weapons (manifest), vehicles and their
  shadows, lamps, collision, light, effects, the camera's zero point (45 -> 445) and pivot, the fight box. By calculation: the room's zero is (445, -317), the other 13 rooms' are unchanged. In the code: the way-finding grid and the way back, both at doors.
  Not the converter's: our own test scripts for Plaza B with places written into them.
- **The way back moves along:** the spot (412, 0, -468), the men at (434, -459) and (434, -477).
- **Main's word (28 Dec):** Plaza B +400 in x and the line at x 380 are fixed; the new sym138 is made after core has built m25, on baseline's converter go, and checked with `test/shift_check.py` before any game; then its own match and doors' P0, the vehicle round, trips last. Winter stays as in mods_12.
- doors' code at 36cf02f4 (not built): the rule for a set without `room` and `spawn` lines is in, so sym138 gets none. All three vehicles are at their first places at each arrival; a vehicle parked on the spot blocks the way back until it is driven off (doors' row P4).
- **Winter needs no reordered set.** The Corridor is the last of symwinter's six rooms, as it is of symcity's, and three trips from the ring into symcity's Corridor worked on m23 and m24 with all rooms loaded. doors names the room to start in and looks for the row that has a
  room 120. Only with too little memory, when one room alone is loaded, does the order matter: the walls of the rooms before it come along; doors has a rule for that too.
  Reordering would be a new set of symwinter (all six rooms get other model, object, motion and triangle numbers), not a text line, and the row's own match would then no longer start in the Plaza by itself. Not worth it.

## 1. Sizes against the limits

| | symworld | symcity (has travelled) | **symwinter** | **sym138** | limit |
|---|---|---|---|---|---|
| arena.pac | 15.50 MiB | 14.46 | **14.50** | **9.28** | 17, ours |
| its stage, unpacked | 13.36 MiB | 12.11 | **12.13** | **3.18** | 17, ours |
| models / pictures in it, unpacked | 4.63 / 8.31 MiB | 4.65 / 7.07 | **4.67 / 7.08** | **1.19 / 1.74** | |
| gimmick.pac | 3.81 MiB | 3.31 | **3.27** | **1.60** | |
| `prop` lines (objects) | 115 | 128 | **137** | **14** | 140, ours |
| rooms | 9 | 6 | **6** | **1** | 10 |
| model numbers a trip takes (the rooms' ranges, the bank's empty stubs with them) | 156 | 106 | **106** | **20 at most** (0 to 19; 8 hold something) | see below |
| lines of the model table for them | 156 | 106 | **106** | **20 at most** | the same |
| effects (`fx` lines) | 88 | 49 | **53** | **5** | |

- The model and table limits belong to the arena the rooms are laid into, so they are doors' to check for each arena. symwinter asks for the same number of both as symcity, sym138 far fewer.
- **symwinter is symcity with snow:** the same six places in the same 20 number ranges, the same `behind`, `door`, `doorpath`, train and camera lines; only the room numbers 134 and 136, five more objects in 134, four more in 136.
  symcity went from the ring through all its rooms and back on m23 (two and six men) and m24 (two men). So for symwinter I expect no new kind of trouble; that is a judgement, no winter trip has been played.
- symwinter is 3 objects under our 140. Nothing more can go into it without raising that number.
- Memory in a match is not in this table: nothing of either was measured. symcity's highest is 445 of 512 MB with six men (m23, at the ring before the trip).

## 2. What each has for a trip, and what is missing

**symwinter: everything in the files.** The Corridor (120) is in it, models 100 to 119, so the way between ring and Corridor is the one the code has for SYM (gate 118, same eight places); motion 12906 is there.
- **The code finds the wrong world.** `RowOf` (`backstage_choice.cpp`) takes the first installed row whose room number is the way's. Both SYM choices would ask for 120 and get the same row. doors has to choose by the world's name, not by the room.
- **A row that starts in 120 and uses symwinter does not exist.** symwinter's own row starts in 134. The symcity trips used a folder with nothing but a manifest: `hctp=120`, `world=symcity`. Either the same for winter (no converter run, a text file; but it is one more row in the backstage menu, where the number of rows is limited), or the code takes the room from the choice and not from the row.

**sym138: the room, but no way.** To be settled:
- **No `room` line.** A mod of one room has none. The stage part copes (`ReadRoom` then takes models 0 to 19, which is right, and all the collision). The object part does not: without the line it knows no object numbers and would show every object (`no records of room .. every object of the package will be shown`). Needed: `room 138 0 19 1000 1013 ..`, or the same rule in the code. A line in a mod of one room has never been tried by us.
- **No weapons on a trip.** Its four (lid, can, extinguisher, pipe) stand only in its manifest's `weapons=`, which the game reads for the room's own match. A trip lays out the `spawn` lines of `hctp.txt`, and sym138 has none.
  Needed: four `spawn` lines, or the code takes the manifest's. The lines alone would do harm in Plaza B's own match: only a mod of several rooms drops its first room's lines there (`room_data.cpp` 441), so each weapon would lie there twice.
  So for both this and the `room` line a rule in the code is the simpler way, and it leaves mods_12's files alone.
- **No gate.** See 3.

## 3. Plaza B's way back

Proposal, computed, not seen in a game:

| | |
|---|---|
| the spot | (12, 0, -468), the kerb of the plaza |
| the men | (34, -459) and (34, -477), looking at the road: yaw -1.5708 |
| going out | towards the plaza: yaw 1.5708 |
| the room's area | x 5 to 245, z -588 to 72 (from the manifest's box) |
| the camera's zero point | (45, -317), from the set's `cam` line |

- **Two men only.** SYM refuses Plaza B with three or more, and there are two places. So the choice has to say no for more than two travellers. **"Six men" in Main's list of rows can't be asked of Plaza B; its row there is "refused, with a reason shown".**
- **No door:** a spot on the pavement, so an invisible place like the Corridor's gate 118. What the player sees there besides the prompt is open.
- **A vehicle on the spot.** Vehicles start 200 away but can be driven there, or stopped on the men's places. Then nobody may be put into one. Needed in the code: ask whether the spot and both places are free, and what happens if not (another pair of places, or no prompt until it is moved). On arrival all vehicles are at their first places if the room is set up anew; on a second trip in one match that is only so if the code puts them back (row E5).
  (Main, 28 Dec: getting on a vehicle stays allowed while the way back is offered, the buttons differ: A on, RB off, Y back.)
- **Does the set need it?** Not if the way stands in the code as the Corridor's does (`kWays`: gate, places, yaw, zero, area). The motion 12906 is in sym138. So **a new sym138 is needed only if the `room` line is to come from the set**, and then only `hctp.txt` changes: no converter run, but a new copy (the sets share files, nothing is edited in place).

## 4. Rows for the first build that has them (none played)

**The rows are hctp-doors', at the end of `port/docs/BACKSTAGE_ACCESS.md` (559a3ba2): W1 to W5, P0 to P5.** Mine from the first version of this note are taken up in them; what goes into a row besides:

| doors' row | what I add when I play it |
|---|---|
| W1 | room 126 once as well; snowballs thrown; no snow at the ring afterwards; referee and commentators at their places during the trip |
| W2 | RESTART also after a trip |
| W3 | memory (Main, before the final set): the core's 5-second line and the stage heap's line at the ring before, in each room, at the ring after; highest, least free, no request lost |
| W4 | the picture shows the Corridor, not the Winter Plaza (`room 120 awake`) |
| W5 | a picture of the count after the way back |
| P0 | first `test/shift_check.py` on the finished set; then all vehicle rows of Plaza B again on it (90_testing.md) |
| P0b | with today's sym138; NB52 says how it passes. With a weapon beside the vehicle NB54 counts, not this row |
| P1 | a man hit by a vehicle on the trip; memory as W3, two men; each choice on the card opens its own world |
| P1b | sym-code's lines, 28 Dec (update log on): `weapons: room 138 has its 4 (a laid out again, b made, c left out; ..)`, a + b = 4, c = 0; `weapons: n left behind came back, put away again` and `those left behind stay away now` are the cure at work, no FAIL if missing; `laid out again, 90 updates on: .. at (..)` is its place in the set. The picture after about 100 updates decides: each of the four once. FAIL: one of the earlier visit lying there then, or one at the place it was carried to |
| P4 | the car on the men's places too: nobody ends up inside it |

One row of its own:

| | row | result |
|---|---|---|
| W11 | **the lists full, refused cleanly** (Main, 28 Dec; 4b): six men, Extreme Rules, a few weapon mods chosen on the match card so that the list begins fuller, through all six rooms, one more than on m23 | written down: the action list at the start and in each room; from 40 on **which room got fewer weapons and how many**; both log lines (`.. left out; .. action list 40 of 48 ..` and `weapon M at (..): not made, no room`, the second only if something is broken open while the list is full). No crash, nobody stands still; **the weapons already made can still be picked up, used and thrown**; way back and end of the match as always. If the list doesn't reach 40: NOT RUN, with the number reached | two men: the numbers written down only |

P1, P1b, P2 and P4 come under the ruling for vehicles: nobody gets through a car or the bike.
Online: both follow what is settled for the two choices there are; no row here.

## 4b. What can be full on a trip

**The 140 objects can't.** They are the rooms' own furniture, doors, cars and lamps (`prop` lines), numbered when the set is made. Nothing gets a number in a match, so a weapon mod, a weapon from the ring and a table take none of the three that winter has left.
140 is our converter's number too, not the game's. Winter's 137 matter only to whoever puts more furniture into the set; the converter then stops at 141 and writes nothing.

**The weapons' lists can.** Every weapon takes a place in three: 72 weapon objects, an action list of 48 and a collision list of 64; the wrestlers are in the two lists as well. **The action list is the one that gets full first.** Measured:

| trip | after the first room | highest |
|---|---|---|
| one on one, New York and back (`tm24_e7citypinned4`) | 24 of 48 | 31 |
| six men, Extreme Rules, to The World (`tm23_e7citymem6c`) | 31 of 48 | **39** |

A room makes no new weapon from 40 on: eight places stay free for the match's own.

| what | does it take a place on a trip |
|---|---|
| a weapon carried in from the ring | no, it has had its place since the match began; it goes along in the hand |
| a table or a ladder from the ring | no, put down at the gate (`is put down here`) |
| a weapon mod chosen for the match | at the start of the match, as any weapon; so the lists begin fuller |
| the room's own weapons, its table too | **yes, on the first visit;** whole ones left behind in other rooms are used again first |
| a weapon that comes out of something broken or opened in a room | **yes** |

Log when it is full: `hctp: weapons: room N has its 4 (.. laid out again, .. made, 2 left out; 40 of 72 weapon objects in use, action list 40 of 48, collision list 46 of 64)`; for one out of an object `hctp: weapon M at (..): not made, no room - ..`.
So the rooms refuse cleanly, by reading; **no game has reached the limit.** The game's own code does not look before it adds a weapon of its own (note in `hctp.h`); the eight places are kept for that.
Row W11 plays it: six men, Extreme Rules, weapon mods from the match card and one room more than on m23 (126 has four weapons, the count stood at 39). New York (symcity) has the same lists, so it needn't wait for the Winter choice. Limit Breaking reads whether the list of 48 can be made bigger (Main, 28 Dec); if it can, the row's numbers change.

## 5. What a new set would hold, one list (for SYM main; nothing is made)

| | what | sets | kind | state |
|---|---|---|---|---|
| 1 | NB46: shadow under the men in the Corridor (`p` on its see-through floor) | sym120, symworld, symcity, symwinter | converter | written, not converted |
| 2 | NB51: the dark rectangle under the people at the ticket windows | the same four | converter or effects | **cause not found**, nothing to put in yet |
| 3 | the foam hands' motions 20418 to 20426 and their stand / way lines | all with the hands | converter | stay out until seen in sym-weapons' test set |
| 4 | ~~the `room` and `spawn` lines of Plaza B~~ | - | - | dropped: a rule in the code (Main, 28 Dec; hctp-doors has it), mods_12 stays as it is |
| 5 | ~~the row for winter that starts in 120~~ | - | - | dropped: the code finds it (doors) |
| 5b | **Plaza B at its new place beside the arena** | sym138 | converter, one room | the line is written, not converted; before the choice can be played. Its own match is looked at again first |
| 6 | the converter that stops instead of making pictures smaller (f19a02d9) | all | converter | merge first, then compare one stage byte for byte with `mods_12` |
| 7 | the online value under Mod Maker's Python and ours | all | check | the version is written down with the set |

**My advice:** 4 and 5 don't wait for a set. A new set is worth making once 3 has been seen; 1 goes in with it, and 2 if its cause is found by then. Winter can be tried with `mods_12` as it is once the code finds it; Plaza B needs 5b, which can be made alone and early, and the code for its objects, weapons and way.
