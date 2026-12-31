# SYM and HCTP merged: the trial of 24 Dec (branch `sym-merge-hctp`)

HCTP's version is the base of every shared file; what only SYM does hangs on `Cur().game`. Syntax-checked, never built, never played.

## Conflicts

| file | what met | settled |
|---|---|---|
| `hctp.h`, `room_data.cpp` | both read `name`, `doorpath`, `behind` | one reader. `doorpath` keeps SYM's optional camera number, `behind` takes one or several models; HCTP's lines mean what they did |
| `doorscene.cpp` | the same moving shot, hidden men and hidden weapons on both sides | HCTP's (all men but the one going are not drawn, their weapons too). Kept for SYM: several cameras a gate, the match's view held when a gate has none, weapons lying at the gate not drawn, the pause aid. **Gone: SYM's "the others wait behind the view"** (`DoorSceneBehind`): HCTP's hiding does it |
| `interact.cpp` | HCTP's stick test and A; SYM's own objects | HCTP's first, then SYM's nearer object, on A |
| `light.cpp` | the fold of the second light | HCTP's: no fold any more |
| `wallclimb.cpp` | HCTP climbs at a run only; SYM had a walk-in too | HCTP's. sym-rules: in a SYM match a man climbs from a run only as well. **Gone: the walk-in climb.** Kept for SYM: the run button held at the wall (a man with no health never gets fast), now for a steered CPU too; walls left out during the climb; the end on the top; 5 to a side |
| `fall.cpp` | HCTP's dive, SYM's "out of the car" | both |
| `hctp_room.cpp` | HCTP's `WhipInto`, SYM's own fighter step | both, SYM's first |
| `match_types.h` | one declaration | HCTP's |

No conflict, read all the same: `world.cpp` (`WatchParked` once; plain doors fade; A at a gate; SYM's remake and ceiling untouched), `camera.cpp`,
`follow.cpp` (the CPU takes a run-up), `state.cpp`, `objects.cpp`.

## What changes in a SYM room

* **Doors and objects on A** (Y before). SYM has R1 for gates, so neither is SYM's. Y gets off HCTP's rides (the shopping cart); SYM's bike and car keep SYM's bits.
* **No gate for a runner** (SYM: the same). A gate goes before an object within 10; an object first in the rest of its 16.
* An A that is ours is taken from the game: no weapon picked up or put down with it. With the stick let go a weapon lying there goes first.
* **No climb from a walk**; the CPU steps back up to 20 and runs. A man with a weapon in his hands does not climb a wall he touches.
* **START does nothing during a gate** (it paused the scene before). `SVR2011_TEST_SYM_PAUSE` now shows just that; during the rest of the match the pause is as before.
* A door with no act: black over the fade, not at once. The men behind the scene stay where they stood, unseen.
* Falls a little faster (0.09 an update, SYM's own number too), no top speed; the landing act on the ground from 0.6. Flights thrown by fire keep their own path.
* Men's light: HCTP's second light at full strength, so brighter fronts.

## Found after the first commit

* **The walk's six places were moved twice**: HCTP's `PlaceFighter` moves them since b51061e6 (`MoveWalk`), and SYM's `MoveMan` did it again. Now
  `MoveMan` leaves the walk to it, and only moves them itself in other acts. Not merged so, a man at the train's side would have jumped twice as far.
* A runner with a weapon does not climb in a SYM room. **Wrong at code 254** (stage front of The World, cars): SYM plays 15180 there, and that is the climb with the weapon (NB50, `re_sym_vs_hctp.md`, "Walk or run"). At every other wall it is right. In HCTP's rooms `ClimbAhead` is as it was.
* sym-camera's train trip is in: `TripShot` 15921, 654 updates, the train waits at its end; `slow=1` on a cam line. **Both need new lines from the
  converter**; without them the trip is black as before, and room 126's camera settles as any other's.
* To be played: the trip out. The men stand far outside the room for about 230 updates; no guard of ours was found that fetches them back, 2011's own is not known.

## Packages

HCTP's 00746b4a (in this merge) reads `rows=`, `rows/<row>/` and `weapons/<folder>/` in one mod: the layout `pack_combined.py` writes, read against the
code only. Songs are found from the row's folder: `music ../../music/sym`. Nothing more is asked of the core for SYM's six-row package. A row alone
needs `weapons/` and its songs in it; `_sym_music` beside it is for the loose test sets.

## To be played again

Every script that presses Y at a gate or an object must press A: `realmatch.py` 116, 216, 286 and `press Y` in `tests/*.txt`; walks up to a gate must not end in a run.

1. A gate standing and walking (goes), running (does not); beside a weapon; with a weapon in hand. The scene: only the one going to be seen, also his shadow.
2. All gates' cameras, several cameras a gate, the view held where a gate has none; START during the scene: no menu, before and after.
3. Car, ladder, rail, fence: run (climbs), walk (does not), hurt man with the run button (climbs), CPU fresh and hurt, whipped man; the end on the top.
4. SYM's bike, car, shopping cart, alarm, gears: A takes, the right button leaves.
5. K1 (thrown by fire, lands, dents), landing on plain floor, falls over 25, off a car, out of a bonnet.
6. K6 to K9: train ride, cars, second visit's weapons, the closed wall.
7. The men's light in one dark and one bright room; the follow camera with a ride.
8. HCTP: one gate, one climb, one crate throw in rooms 30, 31 and 33, to show nothing of SYM's reached them.

## Second merge, 24 Dec (6c622398: SYM 376cd110, HCTP 100cd602; then SYM 5c724d21)

* **Weapons and rooms follow HCTP's rule now**: a room is new at every visit, also in SYM. What SYM keeps is in `core_edits.md`.
* `wallclimb.cpp`: HCTP's `SlowRunClimb`; SYM's 5 to a side in `ClimbAhead`. `objects.cpp`: HCTP's check for room before a weapon is made.
* sym-camera's `sym-fixed-camera.patch` and sym-effects' `sym-light-core.patch` are in. Only in this branch: the two `TripShot` rides, the men
  hidden aboard, `ways.cpp`, the bike's brake light, `RoomGame::light` / `way` / `fresh`.
* Joint syntax check of the 52 shared and SYM files: clean but for five that use parts of the SDK the checker does not see
  (`frame_rate`, `graphics_page`, `move_packs`, `music`, `weapons_page`).

## Third merge, 24 Dec (HCTP 308a4774: build 47, its fixed cameras, own framing, steps and falls)

* **Camera:** a SYM room has SYM's camera, asked before HCTP's `fit=1`; one place writes the view for both, HCTP's shake too. `zero=` is one field now.
* **`behind`** stays a list (HCTP's single model reads the same); it is drawn in door scenes, SYM's shots and HCTP's fixed cameras.
* **`name`** came in twice, the same line: one kept. **Light:** SYM's callback first, then HCTP's changes in play (`show`, which no SYM set has).
* **Whip run (ALL-13) and the stop at a wall (ALL-12)** apply to SYM too, read in its own code: `MakeThrow` 0x15c650, act 800: 60 + {60, 70, 80, 90, 95, 100};
  `CaseDash` 0x22c824: stopped on the second update held up. (Its act 900 has 128 + the same: the ring's.)
* **Steps and falls in the disc's sounds:** SYM's sets have sounds 2 and 33 for every room, so they get them too. `floorse=off` in `hctp.txt` turns it off.
* **`sym/replay_table.cpp` is gone:** HCTP's `replay_table.cpp` does it for every such room; the log line begins with `hctp:` now.
* **Rows:** wake only with `needs=2.3.0` or later in their own manifest. `mods_8` and older say 2.1.6 and stay off; `build_room.py` writes 2.3.0.
* **One hook of the light sets' making (`sub_8257F460`):** both sides had one. HCTP's in `light.cpp` stays and calls SYM's `LightSetsMade` for the alarm's red. Check after every merge: no `REX_HOOK_RAW` twice that HCTP's branch has not twice itself (its 16 are the Direct3D trace's).

## Fourth merge, 24 Dec (67fac7b0: HCTP 82b2de16; then SYM defb03da)

Two conflicts, both one line beside the other (`hctp.h`, `hctp_room.cpp`: `g_came_by` and `kGateWait`). `sym-lying-covers.patch` is in.

* **Lying and covers** (`lying.cpp`, `cover.cpp`) are HCTP's, SYM's own numbers behind `Cur().game`: re_sym_lying_covers.md.
* **A gate works 300 updates after the room came up**, at the match's start too. SYM's number is the same (`CGate4::Action` 0x14c674): no line of its own.
  Test scripts that walk to a gate in the first 5 seconds, or right after an arrival, must wait.
* **`world=`**: the start room's lines are read first; what `src/sym` keeps by room goes by its number (`RoomNo`). The core empties the first room's `spawn`
  lines there; its `spawns_few` too now, else with six men the wrong weapons would be missing at a later visit.
* **A train with no Times Square in its set** keeps its doors shut (`train.cpp` `Leads`): it comes, stands 600 updates and leaves. Ours, not SYM's.
* **24 rows at most** in all mods together, a submenu each family, 14 rows a page.

## Watch at the next HCTP merges

- (DONE in 11b6e907) When HCTP's core-49-straight-stick (g_stick_way, `StraightStick`) comes in: change StickYaw's line in the same merge, see `sym_online.md`, "AT THAT MERGE". Else the stick is wrong in SYM's turning rooms.
- 25 Dec, HCTP 4204321b: a door shot's 'fov' 50 is now a fixed 0.2156 (half the picture's height at a distance of 1), no longer 2011's lens (0.1495). SYM's `sym_shots.py`
  (`FIELD_50`) goes with it. So `doorpath` lines and program belong together: older sets on the merged program show the gates 1.44 times too wide, new sets on exe_s9 and before
  1.44 times too near. Make the sets anew with the first merged build. SYM's match and fixed cameras are not touched (they reckoned with 17 degrees already).
- 25 Dec, HCTP 458ec4fa: three of HCTP's rules hold in SYM's rooms as written, until sym-rules has read SYM's own. Where a switch per game would go:
  the big down: `ComesToLie` (hctp/lying.cpp: 121 or more to lie, a part empty, 1 in 2, one draw of RoomRand); the COM's covers: `HctpDownPicks`
  (backstage_normal.cpp: 5, 10 or 100 %, and its other picks); submission holds: `HctpHoldChosen` (hctp/cover.cpp). SYM's difference would be numbers or a
  function in `RoomGame`; svr-fighter gets its name. DONE for the covers: `RoomGame::down` (SYM: `DownThere`, sym_rooms.cpp).
  A hold: no struggle, `RunPlain` in `hctp/hold.cpp`. The big down and the choice of a hold are as HCTP's (re_sym_world.md 3.5). Left out: holds off in I QUIT (no such match
  in the rooms yet), a tenth of the ground moves taken as holds [G]. The meter: HCTP 76fbe956 lets 2011's own fill
  in every room, SYM's too (match_types.cpp, 0x821F617C); 2011's signature and finisher stand for the stock. HCTP's amounts are not written; when core writes them,
  as one function each for a hit, a taunt and the most in stock, SYM's go beside them. `lying.cpp` clashed in two lines: both rules kept, so SYM's "nothing in the big down" now goes by HCTP's big down too.

**For the next merge (at sym-rooms' go, noted 25 Dec):** take HCTP's line up to `cd3a3564` at least and the shared branch up to `36ddae5d` at least. 171e79b9 (a weapon kept in the hand after four hits, by room) became a
manifest key `drop_hits=0` (8d62b89d, converter 3e1dd038), and 0de2a454 took the key out again: the program now keeps every weapon of the rooms' own that never breaks, HCTP's
and SYM's, by the folder it comes from. So SYM's weapons need no key and no new set; a key that is there does
nothing in play but changes the weapon's online value (sym-weapons), so none may be left: those two commits take it out of both converters.
