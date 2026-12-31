# What this branch changes outside `port/src/sym/`

For merges of `hctp-full-fix`: every edit in HCTP's files made for SYM. Base: `8dd7236e` (merged as `939192ec`). **Written, not built.**
To see them as code: `git diff 8dd7236e HEAD -- port/src/hctp port/src/hctp_room.cpp port/CMakeLists.txt`.

**Rule:** each one does something only where `Cur().game` is set, that is in a room whose `hctp.txt` has a line `game sym`. No HCTP room has it.

| file | where | what, why | in an HCTP room |
|---|---|---|---|
| `hctp/hctp.h` | `Room` | `game`, `name`: whose room it is, its shown name | null, empty |
| `hctp/hctp.h` | `enum Use`, `RoomGame`, `RegisterRoomGame`, `ForgetRoomGames` | the hook (svr-fighter's `core-43-roomgame.patch`) | `Use::Game` stands first, so the others' numbers move by one; they are only compared by name |
| `hctp/interact.cpp` | `RideLabel`, `NearObject`, `Interact` | the room's own objects under the button | skipped |
| `hctp/room_data.cpp` | `RegisterRoomGame`, `ForgetRoomGames`, `LoadRoom` | lines `game`, `name`, and those the core doesn't know | an unknown line is passed over as before; `forget` clears empty lists |
| `hctp/state.cpp` | `RoomBankAct` | 13900-13999 are room acts too | the same numbers as before |
| `hctp/world.cpp`, `hctp/hctp.h` | `LetGoWeapons`, `NoteHomes`, `RemakeWeapons` in `ParkWeapons` / `UnparkWeapons` / the update; `Room::homes` (24 Dec) | a held weapon stays behind, every entry puts the room's weapons at their first places (any model, so HCTP's and 2011's too) | each asks for `game` first; the lists stay empty |
| `hctp/objects.cpp`, `hctp/hctp.h` | `SpawnWeapon`, `WeaponsInUse` (24 Dec) | no weapon is made when the 72 objects, the action list (48) or the collision list (64) are full; the game would write past the lists | the check asks for `game` first: made as before |
| `match_types.cpp` | the menu rows, `sub_8243FCC8`, the start places (24 Dec) | rooms of a mod in TWO ON TWO's BACKSTAGE too, partners on one side: 5 behind and 10 beside the first man (HCTP's f3911a37, the same places as SYM's; file as on `hctp-full-fix`) | **not tied to `game`: HCTP's rows get it as well** (the user asked for both). A mod without `hctp=` or 15 start places: as before |
| `match_types.cpp` | 6-MAN's BACKSTAGE row, the heading before a match | HCTP's own 98bdc2db (cherry-picked) and ceb4dd88 (this file only), unchanged | the same text as on `hctp-full-fix` |
| `hctp/room_data.cpp`, `hctp/hctp.h`, `hctp/world.cpp` | `spawn` line, `Visit` (24 Dec) | a last word `h` after the turn: that weapon is left out with six men or more (SYM's letter) | no line has it |
| `hctp/doorscene.cpp`, `hctp_room.cpp`, `hctp/world.cpp`, `hctp/hctp.h` | `MatchPaused` (24 Dec) | the pause menu open: our whole update stands still, the passage waits, no black and no hidden HUD over the menu | `Cur().game` in `MatchPaused`. HCTP's rooms have the same fault: there, leave that condition out |
| `frame_rate.cpp`, `match_types.h` | `HctpTestPad` | test aid `SVR2011_TEST_SYM_PAUSE` presses START / B | nothing without the variable |
| `hctp/world.cpp` | door prompt | the room's own name | `RoomName` as before |
| `hctp/world.cpp` | `Elsewhere`, `KeepParked`, `NoteHomes`, `UnparkWeapons` (24 Dec) | another room's weapons that come back are put away again and never noted as this room's; the shopping cart goes back to its place at each entry | called only with `game` |
| `hctp/world.cpp` | `UpdateWorld`, the door in reach (24 Dec) | door 900 is the Station's train: no prompt and no press, only the train goes through it | asked only with `game` |
| `hctp_room.cpp` | `Fighters`, `HctpRoomUpdate` | the calls `fighter`, `update`, `ForgetRoomGames` on unload | skipped; empty lists cleared |
| `hctp/wallclimb.cpp` | `RuleOf`, `kSymRules` | 0xF7 whipped -> 13902 (679, over the rail); 0xFC -> 13900 / 13901 | `kRules` as before |
| `hctp/wallclimb.cpp` | `KeepHurt` (26 Dec: the timed form) | test aid `SVR2011_TEST_SYM_HURT=<slot>[,<seconds>]`: no health for that man, with seconds only until then; log line "let go at update .." | returns at once, as without the variable |
| `hctp/wallclimb.cpp` | two `AnyoneIn` for 0xF4 | nobody climbs up while someone climbs down (13903) | asks for 12503 twice: the same answer |
| `hctp/wallclimb.cpp` | `CollOf`, `NoteClimb`, `EndsOnTop` (24 Dec) | a climb plays with the room's walls left out, and its end is put on the top he climbed, hips at hip height, 5.5 in or in the middle of a narrow one ([60_anims.md](../../../docs/sym_modding/60_anims.md) 2) | `Rule::coll` as before; no climb is noted, so `EndsOnTop` is never called |
| `hctp/wallclimb.cpp` | `SlowRunClimb`, `ClimbAhead` (reach, side; no climb with a weapon), `ClimbFaces` inset, `.onto` (24 Dec) | run button held at a climb wall climbs at any speed (a steered CPU too); up to 5 past the strip's end; the climb's end is `EndsOnTop` alone (60_anims.md 2b) | inset 3, side 3, `OntoTop` as before |
| `hctp/fall.cpp` | `OutOfCar`, `Faller::back` (24 Dec) | a man under the top of a Parking car is put on it or beside it; a falling man whose act keeps putting him back up goes into 660 (60_anims.md 2b); no falls for men on Station's moving train (`sym::OnTrain`) | does nothing |
| `hctp/fall.cpp` | `HardLand`, `LandHard`, `KnockedOff` | a landing after more than 25 is SYM's 13911, which hurts by its own key; the core's fixed loss is left out | 676 and `TakeHard` as before |
| `hctp/hctp.h`, `hctp/room_data.cpp` | `CamParams`, the `cam` line | keys `pivot=x,y,z`: the point the camera turns about; `zero=x,z`: the room's zero point | no line has it; `turns` stays false |
| `hctp/camera.cpp` | `HctpCamera`, `SymCamera` (24 Dec, takes the place of `TurningHeading`) | a room with `game sym` gets SYM's own two match cameras (`sym/sym_camera.cpp`); view, sound ear and stick set, then return | `IsSym` false: goes on as before; the limit is 450 again for all |
| `hctp/camera.cpp`, `hctp.h` | `UpdateSymCamera`, `SumSymCamera`, `SymPicture` (sym-camera, 25 Dec; take the place of `SymCamera` and `StickYaw`) | the match camera steps in the match's update (called last in SYM's `Update`) and sets core's `g_stick_way`: the picture's way in a turning room, pi in the others; a picture works on a copy | called by SYM only; a room's load puts pi into `g_stick_way` |
| `hctp/doorscene.cpp` | `DoorSceneStart`, `DoorSceneUpdate`, `HideNear`, `ShowNear`, `TripShot`, `TripOver` (a camera trip of no gate, sym/train.cpp) | a gate has no shot: the match's view stands still, weapons within 30 of the gate aren't drawn, the fade is the door line's alone. A `doorcam` line still wins | the recipe's shot as before; `held_view` stays false, the list empty |
| `hctp/world.cpp` | a gate's exit act, its collision | `NoStage` (+556): 2011's own floor at 0 doesn't lift him while his legs go down the stairs (12907); `../../../docs/sym_modding/60_anims.md` 1 | `Pass` as before |
| `hctp/world.cpp` | the start of a gate's exit act | the others wait 60 behind that view, where SYM hides them | returns at once, they wait where they stood |
| `hctp/camera.cpp` | `LastView` | gives that view | only asked in a room with `game` |
| `hctp/doorscene.cpp`, `hctp/hctp.h`, `hctp/room_data.cpp`, `hctp_room.cpp` | `PathAt`, `PickCamera`, `BehindDoors`, `HeldBack` (merged 24 Dec: `HeldBack` is HCTP's, in every room; ours are `PickCamera` and the list in `BehindDoors`) | a gate's own moving cameras (`doorpath`, `behind`); only the one going is drawn | no such line: as before; the others are held back only in a room with `game` |
| `hctp/world.cpp`, `hctp/camera.cpp` | `RestartSymCamera` at "arrival: held" | SYM's match camera starts anew once everyone stands | only SYM's own camera state: HCTP's is not touched |
| `hctp/world.cpp` | `PutAt`: an arriving man's root and body at hip height | his feet and hands aren't drawn 9 too high; `../../../docs/sym_modding/60_anims.md` 0b | `Cur().game` |
| `hctp/light.cpp` | HCTP's file taken whole at c02daad3 (`hctp-full-fix`; the code is c93befbe's) | the men are lit from above, not from below; an unused light is black and points straight down | **none: HCTP's rooms change too**, as on their own branch |
| `hctp/world.cpp` | `WatchParked` and its call in `UpdateWorld`, unchanged from b5e3b066 (`hctp-full-fix`) | `parked: ..` notes in the update log: a left room's weapons | **none, but it only writes to the update log** |
| `CMakeLists.txt` | `SVR2011_SOURCES` | all .cpp files of `src/sym/` | one static registration, no effect |
| none (`sym/sym_weapons.cpp`, listed in `CMakeLists.txt`) | hook of `sub_821855B0` | the game's table motions load in a room mod that has weapon 5 (`../../../docs/sym_modding/70_weapons.md` 2.3). Not tied to `game sym` | no HCTP row has weapon 5: the game's own answer |

## On `sym-merge-hctp`, from 24 Dec: this comes on top of the table and goes before it

| file | what | in an HCTP room |
|---|---|---|
| `hctp/world.cpp` | HCTP's weapon rule for both games (`ParkWeapons`, `KeepParked`, `FirstRoomWeapons`, `FreshRoom`). **Gone:** SYM's `NoteHomes`, `RemakeWeapons`, `UnparkWeapons`, `Elsewhere`. Left for SYM: `LetGoWeapons` before a gate, `spawns_few` with six men or more | `Cur().game` asked first |
| `hctp/hctp.h`, `room_data.cpp`, `hctp_room.cpp` | `RoomGame::fresh`, `RoomGamesFresh`: a room new at every visit is SYM's state too | no function: nothing |
| `hctp/hctp.h`, `light.cpp` | `RoomGame::light`: a man's light where he stands | nothing |
| `hctp/hctp.h`, `follow.cpp` | `RoomGame::way`, `WayTo`: the CPU's next place | nothing: its plan as before |
| `hctp/hctp.h`, `rides.cpp` `RiderReach` | `RoomGame::rider`: how far a blow reaches a man on SYM's bike or in its cars; the core's CPU then attacks him and its `RiderHits` strikes him off (core said yes, 26 Dec) | `Cur().game` asked first |
| `hctp/hctp.h`, `doorscene.cpp`, `follow.cpp` | `g_pad_held`, `PadHeld`: single men whose pads are stopped (inside the train, doors not open) | always 0: as before |
| `hctp/hctp.h`, `world.cpp`, `hctp_room.cpp` | `g_came_by`: the door everyone came in by | set, read by nobody |
| `hctp/camera.cpp`, `hctp.h` | `FixedShot`, `FixedShotOver` (sym-camera) | never called |
| `hctp/camera.cpp` | after the bell the match camera goes on (0x82E3DF20); the heading kept for the stick is forgotten with the match (sym-camera) | the first: SYM's camera only; the second: never set |
| `hctp/doorscene.cpp` | SYM's `HideNear` / `ShowNear` gone, HCTP's `ParkWeapons` near the gate | HCTP's own |
| `hctp/audio.cpp` `FloorSounds` | `RoomGame::step`: SYM's step sound (armed walk SE 2, small steps SE 1) | `Cur().game` with a `step` |
| `hctp/hctp.h`, `match_sums.cpp`, new `match_sum.h` | `RoomGame::sums`: what SYM keeps, added to the core's five sums online; `Sum` and `Who` moved out of match_sums.cpp unchanged | no function: the core's sums as they were |
| `backstage_normal.h`, `cpu_smart.cpp` (`sub_827FF630`), `hctp/hctp.h`, `lying.cpp` | `RoomGame::special`, `GameSpecialChoice`: may the computer do a special now, by SYM's gate, waits and chances (0x1f14d0; `ComSpecials`, sym_rooms.cpp, decides once an update). In place of the FINISHERS lever's waiting time, which is for a meter that is full at the bell | -1 without a rule or with 2011's meter: as before |
| `sym/sym_rooms.cpp`, hook on 2011's `sub_822D04B8` (is his meter full?) | the same rule at the door of every special: 2011's AI also asks this one alone (`sub_82801D60`), past the row above (NB11, 25 Dec). A computer man gets no, but for the time after SYM's yes: 30 updates, 45 more to get there (OURS) | `MayStart` answers yes without `Cur().game`, for a person, with NORMAL MOVES AND PINS and with infinite finishers |
| `sym/sym_rooms.cpp`, hook on 2011's `sub_822DA470` (the last look at the things round a man before a move at the other man is looked for) | after SYM's yes a computer man has "pressed" (word +12 of the record), as SYM's computer presses itself (0x23e350): 2011's AI let most of the yeses go by (NB19, 26 Dec) | `Presses` returns at once without `Cur().game`, for a person, without a running yes, with NORMAL MOVES AND PINS and with infinite finishers |
| `hctp/hctp.h`, `weaponuse.cpp` (`sub_82283988`, core agreed to the line) | `RoomGame::hits`: SYM's snowball hits by its own code (`ThrownWeaponHits`), so 2011's own touch of it is left out, else it hits twice | null: only HCTP's rooms leave it out, as before |
| `hctp/hctp.h`, `weaponuse.cpp` | `LastAttackOf` (26 Dec, core agreed to the line): what a man's last attack of all took, read out of the core's `g_attack`; for the spin of SYM's bike | nothing in HCTP's rooms calls it |
| `backstage_normal.h` / `.cpp`, `hctp/hctp.h`, `lying.cpp` | `RoomGame::down`, `DownChoice`, `GameDownChoice`; `HctpDownPicks` asks it (25 Dec): SYM's chances for the computer beside a man who is down, and the sure cover after a finisher | no function: HCTP's chances |
| `hctp/hold.cpp` `Run`, `RunPlain` | SYM has no struggle: one draw for the tap at update 218, let go after 318 (its middle hold), power 6, 16 for a hold that is a special move (6: mean of its 133 holds, 5.8: `tblDefAtk` bits 7 to 12 of the u16 at byte 2, re_sym_world.md 3.5 B); the lying time after it is left alone | `Cur().game` |
| `hctp/lying.cpp` `RankAllows`, asked in `lying.cpp`, `cover.cpp` `Begin`, `hold.cpp` `RunPlain` | SYM's `ChkRank` (0x2306f0): a man of a higher rating class is only beaten after as many special moves as he stands classes above. OURS: the classes at 92 and 84 of 2011's overall rating, which part its roster as SYM's 80 and 70 part SYM's (25 Dec) | `RankAllows` answers yes without `Cur().game` |
| `hctp/hold.cpp` `HctpOwnMoves` | own grapple moves in SYM's rooms too (25 Dec; core's d89526ce had left SYM out) | the same as before |
| `hctp/lying.cpp` `SymWeaponPower`, `Rises`, his own fall | a weapon blow's finishing value by SYM's table: 6, special weapon blows 30, no 10 more for the weapon; the other two are the core's of d621fe90, SYM has them too | `WeaponPower` as before |
| `hctp/hctp.h`, `lying.cpp` | `LastHit::act`: the hitter's act | only noted, read by SYM |
| `hctp/cover.cpp` `Run` | out at the two by 2 in 256 (HCTP 3) | `Cur().game` |
| `hctp/audio.cpp` `FloorSounds` | a note in the update log: whose step or fall sounded, in which act | `Cur().game`, and the update log on |
| `hctp/light.cpp` | HCTP's hook of the light sets' making (`sub_8257F460`) calls `sym::LightSetsMade` for the alarm's red (sym-effects) | `Cur().game` |
| `hctp/hctp.h` | `MoveWalk` declared (it is in fighter.cpp, unchanged): the train's hold moves the walk's own height with it | a declaration |
| `hctp/fighter.cpp` | `PlacedByAct`: false for 12943 and 12946, getting on the bike (core's 54a3492b, 7cc84d2f): SYM lets him go over from where he stood (SetCharaPos 0x29aa70), and `Both` in vehicles.cpp sets that offset. Belongs in one build with dcf756f1. HCTP puts him at the bike's middle and eases from 0, so it needs this line alone | both games (core's own rule since 7cc84d2f) |
| `hctp/hctp.h`, `rides.cpp` `SeatedBody` (core agreed to the line, 27 Dec) | `RoomGame::seated`: where the body of the man on SYM's cars or bike is drawn, getting on and off too, so a blow's reaction (`HitReact`, `ThrownHits`) starts there; SYM puts his place under his drawn body before every blow's act (0x1655f0 to 0x165618, 0x15b900). It reads his two thigh bones: to be played in the LAN row of the core's three that read bones (forklift's lying man, bike's hand, sandbag), one side at 60 fps, the other above | no function: HCTP's bike as before |
| `hctp_room.cpp` | test aid IDLE1: lets go of wrestler 1 while he is aboard SYM's moving train (`sym::OnTrain`) | the aid only; never on a train |
| `log.cpp` | hook of the collision manager (`sub_821E70C0`): `sym::HoldAboard` after it, the moving train's floor under who is aboard | `Cur().game` and a room with a train |
| `hctp/lying.cpp`, `cover.cpp`, `hctp.h` (`HoldsPad`) | SYM's own lying and cover numbers: its 420 for a marked cover, time that runs without a press, held buttons count, 1 in 256 a press, the CPU's presses | `Cur().game` asked: HCTP's lines as they were |
| `hctp/room_data.cpp` | the start room's `spawns_few` emptied with its `spawns` | empty anyway: only SYM's `spawn` lines have the `h` |

## When a later HCTP build is merged

* **Build 43** brings `WhipInto` after `WhipStick`: put the `fighter` call after it. It acts only on kinds `hammer`, `crate` and `fountainthrow`, which SYM's
  rooms don't have, so the bin throw is not touched. Its button patch moves use from Y to A.
* **Build 43's own hook**, if it ever comes with one: take the core's and drop ours.
* **Build 46** keeps a held weapon through a door; SYM's rule is that none travels.
  It also replaces `ParkWeapons` / `UnparkWeapons` by a room made new at each visit, near to our `NoteHomes` / `RemakeWeapons`; svr-fighter may take `KeepParked`
  over without the `game` test: then keep one of each.
* **Build 44** (draft, from svr-fighter 24 Dec) lets a man climb at a run only. SYM's climb codes are in its run handler too
  (`CaseDash`): merged 24 Dec, the walk-in climb is gone (merge_hctp.md). Keep `CollOf`, `NoteClimb` and `EndsOnTop`.

## A vehicle's box (27 Dec, asked by Main)

* `hctp/room_data.cpp`, the `prop` line: a prop of kind `sym` named `veh_..` gets `has_box` off. Its box is where it was parked, and stayed there when it was driven away: the whip's note found it (`NoteWhips`, log only)
  and a climb's end could have (`OntoTop`). `sym/vehicles.cpp` still measures the vehicle by it. No HCTP line has such a prop. SYM keeps no old place: it has no list of boxes; a climb asks for a wall's code (`CaseDash` 0x22b2e0),
  the push for the balls of the vehicle where it is (`Han` 0x2cc2c0), and a driven vehicle has neither walls nor a code. So it is left out always, not only once driven.

## Ours, not SYM's, in `port/src/sym/`

* **The riders stop short of the ring** (Main, 27 Dec, found by hctp-core): `RideWay` in `train.cpp`, in a ring match only. In SYM they ride unseen to the train's end; there the track
  leads along our ringside to the stage. Men and weapons aboard stop with the car's front end 20 (`kShort`) before the line between room and ring, 164 along the track, and the train goes on
  without them. A loose weapon isn't drawn from there on. The next train brings them back as before; to Times Square the gate places them anyway.

* **The stop at the vehicles** (Main, 27 Dec): `NobodyThrough` in `vehicles.cpp`. SYM's soft push alone lets a runner through a bike that a wall holds (re_sym_vs_hctp.md, "No hard limit").
  Off: `kOurStop` = false. Depth: `kDeep`, 2.5, from the drawn body's box. Always back to the side he came from, never into a wall.

* **The cars' reach** (Main, 28 Dec): a man gets on a car from 24 away from its middle, in SYM from 15 (`GetWeapon` 0x2234b0, one search for weapons and vehicles). It stays:
  of 27 times somebody stood beside a car in the played games (sym-rooms' count), 21 would have done nothing at 15, and the user said on 24 Dec that people struggle to get on the cars.
  The bike has SYM's 15. `kReachCar`, `kReachBike` in `vehicles.cpp`. Measured from his body, as in SYM (his +0xF0).
