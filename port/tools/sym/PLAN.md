# SYM backstage in SvR 2011: the plan

SYM = WWE SmackDown! Shut Your Mouth (PlayStation 2, PAL disc SLES_512.83). This job ports its backstage areas into the
SvR 2011 PC port as backstage room mods, the way HCTP's were done. Branch `sym-backstage`, cut from `hctp-full-fix`.
Work folder (disc data, never in git): `E:\SvR2011 Work\sym`.

The user, 23 Dec 2026, their words:

> Ok i want you to make a new chat, this Chat will be for Smackdown shut your mouth and porting ITS backstage areas to
> svr11. So tell it it is the main chat and IT can decide how to spawn each new chat under it self to control each part of
> the porting, since they share a engine with SYM and SYM is basicly HCTP it should be alot easier now we have a base.

## 1. Rules of the job

- Match SYM's own behaviour wherever it is known. No question to the user about differing from it. Additions only when the
  user asks in their own words.
- Nothing from a game disc in the git repository. Converted data lives in `E:\SvR2011 Work\sym` and in mod folders, and is
  delivered as a `.svrmod`. No pushing, no merging into `main`.
- No builds and no test games without a turn or slot from Main; one at a time, hidden, muted, scripted input, stopped by
  PID only. The user's own play comes first. Port Control may freeze things: wait.
- "Potential" for anything not shown in a played test. A test with an aid is not "played".
- The user's feedback lists are written down word for word (`port/tools/sym/re/user_feedback_<date>.md`) before acting.
- HCTP is still being matched to its original (its builds 42 to 51). Its fixes come to this branch by merging
  `hctp-full-fix` into `sym-backstage`, never the other way.

## 2. What the disc has (read from the disc image and the program, 23 Dec)

The disc image is on the PC and is read directly; no extract is needed. SYM's program still has its function and table
names, which HCTP's notes had to work out by hand.

**Areas.** The program's own name table gives 14 areas that can be picked, plus variants:

| stage | name | notes |
|---|---|---|
| 20 | Corridor | the hub: 9 of the 29 doors are here |
| 22 | Plaza | outside the arena |
| 38 | Plaza B | a second Plaza, same models |
| 34 | Winter Plaza | Plaza with snow |
| 23 | Station | has the train (own code) |
| 24 | Times Square | |
| 36 | Winter Times Square | snow |
| 25 | The World | the restaurant with a stage (own code) |
| 35 | "SmackDown Preview" | The World's models again; what it is for is not read yet |
| 26 | Parking | cars that can be driven (own code) |
| 27 | Stock Room | own code |
| 28 | Outside Corridor | 4 doors |
| 29 | Boiler Room | two floors (own code) |
| 32 | VIP Room | small |
| 33 | Locker Room | small |
| 21, 30, 31, 37 | no name | not offered in the menu; to be identified, probably story scenes |

**How they are joined.** One table of 29 doors (stage and door object for each), and a second with the animation each door
plays. Three of the doors are on the arena side: in SYM a man can walk from the ring area into the Corridor. Which door
leads where is in the door code and is the first thing to read. The full tables are in the work folder and in the shared
notes (`sym-survey.md`), not here.

**Same as HCTP:** the archive format, the stage file with the same numbered parts (models, texture bank, collision,
object places, model flags, light areas, fixed cameras, effect places, the room's motion pack), the object and effect
classes, the model and motion formats.

**Different from HCTP:** the object data sits under other names in `GM.PAC`; backstage motions are in `M.PAC` group
`MOT`, entry `STG`; music is separate `.ADS` files and sounds are in `SE.PAC`; SYM has things HCTP does not (train, cars,
snow) and lacks things HCTP has. The detailed comparison is job 1 of the rules chat.

## 3. What is reused from the HCTP base, unchanged

- The room pipeline: unpack, room model, textures, collision, lights, placed objects, start places, effect packs,
  doors and worlds, the settings file inside each mod, the mod set layout, the packer for `.svrmod`.
- The game core in `port/src/hctp/*`: room and world loading, doors with scenes and fades, climbing and falls, object
  hits, driven objects, room camera, audio, weapons with their own animations, COM following.
- The test kit (`port/docs/hctp_modding/90_testing.md`) and the played-test rules.
- The method for reading the source game (`80_source_decoding.md`) and the audit table layout (`hctp_audit.md`).

## 4. What must be generalised (the hard-coded HCTP parts)

From part 4 of every section of `port/docs/HCTP_MODDING.md`:

1. **Room numbers.** The core picks special rules by HCTP's room number (30 to 36, also 25 and 26). SYM's stages are
   20 to 38, so they collide. SYM rooms get their own numbers: **stage + 100** (120 to 138) everywhere in the port (mod
   settings, folder names `sym120` ... and world folders `symworld...`). No HCTP test can match them.
2. **Behaviour per object kind is written per HCTP room.** SYM's objects that behave like an HCTP kind reuse that kind;
   the rest (train, cars, The World's stage, boiler room, snow) are new code.
3. **Act numbers.** HCTP's converted acts sit in fixed ranges. SYM needs its own range so both games' rooms can be
   installed together.
4. **Rows.** The game shows at most 8 backstage rows. SYM is delivered as worlds (joined rooms), not 14 single rooms.
5. **Converter tables.** Room offsets, door lists, object classes, effect rows, sound tables are HCTP's disc written
   into the tools. SYM's tools import the HCTP tools as a library and bring their own tables; the HCTP tools are not
   edited in place.
6. **The arena side of SYM's world** (three doors into the arena) has no counterpart in the base: 2011's backstage is
   not joined to an arena. First pass: the backstage world alone. Noted as a known difference from SYM, to come back to.

**Who edits what.** One writer per file:

- `port/src/hctp/*`, `port/src/hctp_room.cpp` and the HCTP converters stay with their HCTP owners.
- SYM's own behaviour goes into new files, `port/src/sym/*`, written by the SYM code chat only.
- A change SYM needs inside a shared file is asked of its owner as a short request (what, why, which rooms), and comes
  to this branch by merge.
- Agreed by the HCTP coordinator, 23 Dec, with these conditions: HCTP's builds 42 to 51 have first call on the HCTP
  chats' time, so questions to them stay short; where SYM needs an HCTP routine in a more general form, ask for the
  general form instead of copying the routine, so one fix serves both games; merge `hctp-full-fix` into this branch
  after an HCTP build has passed its tests, not in the middle of one. The core owner's own answer (act number range,
  world size, hook point) is still awaited.

## 5. The chats

Started in this order; each new one only when its work can begin. Opus unless a job clearly needs more.

| chat | owns | starts |
|---|---|---|
| **sym-rules** | SYM's rules read from its program and disc data: the door table and where each door leads, every area's objects and what they do, climbing, falls, the train, the cars, snow, cameras, start places, match types that go backstage; the comparison with HCTP; the audit table `port/tools/sym/re/sym_audit.md` | now |
| **sym-rooms** | the converters in `port/tools/sym/`: rooms, collision, textures, lights, objects, effects, doors and worlds, mod sets on E:, the `.svrmod` packer run | now |
| **sym-code** | `port/src/sym/*` and the requests to the core's owner | when the first rules and the sharing arrangement are in |
| **sym-audio** | music (`.ADS`), room sound beds, place and act sounds (`SE.PAC`) | when the first room walks |
| testing | test runs and the status table | the rooms and code chats run their own first checks; a test lead is added when there is something to play |

Weapons that SYM's rooms hold are found by sym-rules and built by sym-rooms with the HCTP weapon tools; a weapons chat
only if that turns out to be a large job.

## 6. Order of rooms

1. **Locker Room (33)**: small, one door. Proves the pipeline on SYM data end to end.
2. **Corridor (20)**: the hub. With it the first world: Corridor + Locker Room + VIP Room (32).
3. The rooms off the Corridor without own code: **Outside Corridor (28)**, then **Plaza (22)** and **Times Square (24)**.
4. The rooms with own code: **Stock Room (27)**, **Boiler Room (29)**, **Parking (26)**, **The World (25)**,
   **Station (23)**.
5. Variants: **Plaza B (38)**, **Winter Plaza (34)**, **Winter Times Square (36)** (snow), 35.
6. The unnamed stages, once identified: only those a player can reach in SYM.

The order of 3 to 5 follows the door table once it is read: a room is added when the room it hangs on is in.

## 7. Done means

- Every area can be played from a menu row, alone or as part of a world, joined as in SYM.
- Each behaves as SYM does, checked row by row against `sym_audit.md` (every object, wall, door, camera, sound, weapon
  and rule of SYM's backstage, with the port's state for each), in played tests.
- Delivered as `.svrmod` packages; SYM's and HCTP's rooms can be installed together.
- The converters can be run again from the user's disc image and give the same mod set.
- Nothing from the disc in the repository.
- A SYM section set for the modding document, in the same six parts, where SYM added something HCTP did not have.

## 8. State

| part | state, 23 Dec |
|---|---|
| disc image | found on the PC, read directly |
| area list, door table | read from the program; door targets not yet |
| format check | the HCTP unpacker reads SYM's stage files unchanged; nothing converted yet |
| game code | none |
| builds, test games | none yet; queue to be agreed with Main |

## 9. Answers from the core's owner and from Main (23 Dec)

**Core (read in the code, nothing run; details in `core-sym-sharing.md` in the shared notes):**

- The sharing arrangement of section 4 is agreed. Sound code (`port/src/hctp/audio.cpp`) belongs to the HCTP audio chat.
- Room numbers 120 to 138 are fine. The door prompt says "THE NEXT ROOM" until a name line per room exists.
- **Act keys.** No separate range is needed to install beside HCTP: each mod has its own room bank and a match loads
  only its row's. Acts that do the same job as an HCTP act use the core's keys (the core starts about 60 by number);
  compare the acts first, the same number in SYM does not prove the same act. SYM-only wrestler acts: 13900 to 13999
  (needs a small core change). Object acts: 100 keys per room, from 12700, 13000, 13100 ... up to 13800.
- The `gimmick=` name of every SYM mod must be unique; 78R0 to 78R6, 78WB and 78WF are taken.
- **Limits.** A world holds 10 rooms by its numbering (5 is the most ever run), 140 objects over all its rooms with
  door leaves, and 17 MB of `arena.pac`; the whole world stays loaded. A gate cannot lead into another mod. The 8
  backstage rows are shared with HCTP's mods.
- **So SYM's 14 areas are several worlds, not one.** The split follows the door table: each world a group of rooms
  that are joined, with the Corridor in more than one if needed. Where SYM joins two rooms that land in different
  worlds, that door is a known difference until the limits are raised. The split is decided when the door targets
  and the object counts per room are known.
- **Hook.** One per room: a `game sym` line in `hctp.txt` and a set of functions `port/src/sym` registers (load,
  set-up, update, per wrestler, object in reach, button press, unload). Kinds equal to an HCTP kind run as they are,
  but ask before relying on one: some carry an HCTP room's positions. Written by the core's owner after HCTP's
  build 43 has passed. It wants from us: the comparison of SYM's cars with HCTP's bike and forklift, and what the
  hook cannot do for the train and the two-floor Boiler Room.

**Main:**

- Every build turn and test slot is asked of Main, one at a time, behind 2.3.0, HCTP and the 2K24 runs. First test:
  a walk test on an existing HCTP exe. No game until Main gives a slot.
- No build folder of our own. When SYM code needs a build it borrows HCTP's tree by agreement with the core's owner,
  checked out detached and put back.
- Disk: 25 to 50 GB of test data for all chats together; keep `E:\SvR2011 Work\sym` small, no full game copies.
- Weapon motion numbers: 128 to 191 are weapon mods, 192 to 255 HCTP rooms. SYM takes no third range; it asks HCTP
  for numbers inside theirs.
- Usage low: as few helper chats as the job needs, and only ones the user has agreed to.
- Never edit the shared SDK, `port/generated` or `main`.

## 10. Tonight (23 to 24 Dec), after the user's words in `re/user_feedback_1223.md`

Main's answer: test slots may be asked for overnight. Order when several wait: 2K24's short kit runs, HCTP's build 41
tests, SYM, weapons. A short SYM walk test may go between two HCTP games, settled directly with the HCTP test lead and the
Testing chat, one game at a time. Use HCTP's baseline runner and `exe_b41`, with SYM's mods in their own mods folder and
save folder. A build turn is asked of Main with the commit to read, once the core's owner has agreed to the hook; one
build with HCTP's next and SYM's hook together is preferred, as long as HCTP's rooms are unchanged without a SYM mod.
8 GB of memory must be free after a game starts. Nothing is launched on the user's screen.

The morning report is a table per room and function: PASS (played) / aid only / FAIL / NOT RUN. One small room that
really works comes before many that half work.

## 11. The worlds (decided 23 Dec from `re/re_sym_world.md`)

SYM's door map: arena <-> Corridor <-> Locker Room, VIP Room, Outside Corridor, Plaza; Outside Corridor <-> Stock
Room, Boiler Room, Parking; Plaza <-> Station, Parking; Station -> Times Square by train, Times Square -> Station by a
door, Times Square <-> The World. That is 11 joined rooms, one more than a port world holds, so:

| row | folder | rooms (first = where the match starts) | cut doors |
|---|---|---|---|
| SYM Backstage | `symworld` | 20 Corridor, 33 Locker Room, 32 VIP Room, 28 Outside Corridor, 27 Stock Room, 29 Boiler Room, 26 Parking | Corridor -> Plaza, Parking -> Plaza, the three to the arena |
| SYM New York | `symcity` | 22 Plaza, 23 Station, 24 Times Square, 25 The World, 26 Parking, 20 Corridor | Corridor -> Locker / VIP / Outside Corridor / arena, Parking -> Outside Corridor |
| SYM Winter | `symwinter` | 34 Winter Plaza, 23 Station, 36 Winter Times Square, 25 The World, 26 Parking, 20 Corridor | as New York |
| SYM Plaza B | `sym138` | 38 Plaza B alone (SYM gives it no way out) | none |

- Every door of SYM exists in at least one world; a cut door stands there and does nothing. Known difference from SYM
  until a world can hold 11 rooms (asked of the core's owner as a later request).
- Four rows; with HCTP's two that is six of the eight.
- SYM lets a match start in any of the 14 rooms; a world row starts in its first room. Known difference: single-room
  rows would not fit the eight. The converter can still build any room alone for tests.
- SYM's rules that the worlds must follow: everybody travels when one man leaves; weapons do not travel; a gate is
  used by a button press while walking or standing, never by a whip or throw; the COM uses gates too; no door camera
  (the view freezes, the picture fades); the train carries the match from Station to Times Square.
- Stages 21, 30, 31, 35, 37 are story sets and not part of the job unless the user asks.

## 12. Change to the sharing arrangement (the core's owner, 23 Dec night)

HCTP's builds 42 and 43 are HCTP only; no HCTP build is planned with SYM's hook. So:

- The hook patch (`core-43-roomgame.patch` in the shared notes) is applied **on this branch** by the SYM code chat, with
  the owner's leave. It was cut before the merge of main into `hctp-full-fix` (now 8dd7236e) and is not re-checked
  there; a hunk that fails goes back to the owner.
- Small core changes SYM needs are made on this branch behind a SYM room test, so HCTP's rooms behave exactly as
  before: wall codes 0xF7 and 0xFC, a room change without a door scene (the train), the thrown-weapon and step events.
  Step sounds: ask the HCTP audio chat which hook it uses before adding one.
- Later, from the owner, no date: the general push-out, a COM goal given by the room.
- Warning from the owner: from HCTP's build 46 a room one comes back to is made new and only a held weapon travels.
  SYM's own rule (every room is new on arrival, no weapon travels) is close to that; check it when 46 is merged.
- SYM therefore needs **its own build**: asked of Main with the commit to read when the code is complete, borrowing
  HCTP's build tree by agreement (checked out detached and put back).
- Every edit this branch makes inside `port/src/hctp/*` is listed in `port/tools/sym/re/core_edits.md`, so merges
  of `hctp-full-fix` can be checked against it.

## 13. State, 24 Dec (night)

All four helper chats started. All 14 rooms and 3 worlds converted and started once in a hidden game on the third build
(`exe_s3`, 65eb461b): no crash; table, open faults and "How to play it" in `port/docs/sym_modding/90_testing.md`; build
notes in `re/build_notes.md`. Play folder for the user: `E:\SvR2011 Work\sym\play` (`Play SYM.cmd`; remove with
`make_play.ps1 -Remove`). For the next build: solid furniture (132), white men in 127/129 (cause unknown), weapon by a
gate lost on the second visit, pose after a gate arrival, camera pitch about 13 deg in turning rooms, the stick's yaw
given back also when a match does not start from the menu, effects 3/100-3/103, HCTP build 43's doorscene (HeldBack)
after it is judged, packages that carry their weapons.

## 14. Before SYM and HCTP share one build (24 Dec)

The user: SYM and HCTP "are going to be combined into 1 mod". Known clashes to settle at that merge, none taken tonight:
- `port/src/hctp/light.cpp`: HCTP's de6a0dd8 (hctp-full-fix) turns the direction of the lights on the men; sym-effects'
  light rule for 127 / 128 / 129 (the user's points 3 and 8) is written for light.cpp as it is on SYM's branch. Either a
  `game sym` branch there or a new rule from sym-effects for the changed code. The fourth build (9e02d504) is without it.
- `doorscene.cpp`: HCTP build 43's HeldBack (waiting men not drawn) can replace SYM's men placed behind the camera.
- HCTP build 44 (draft): climbing only at a run; check whether SYM also climbs from a walk before taking it.
- Weapons: SYM's rooms use 2011's and HCTP's weapons (`port/docs/sym_modding/70_weapons.md`); the remake ceiling of 40
  of 72 weapon objects at a gate return is a stopgap until a safe delete is known.

## 15. Into release 2.3.0 (the user, 24 Dec 16:20; Main's rulings the same hour)

The user: "Well i want it all to go in, so you best get working." Main's rulings:
- **Merge.** SYM rides behind HCTP. Path: the two weapon jobs into main, main into hctp-full-fix, hctp-full-fix into main with
  backstage mods still switched off, then SYM takes that main in and goes in the same way, switched off; the last commit
  switches the mods on. In shared files HCTP's version is the base, SYM's rules go in as branches on "is a SYM room"; no
  second copy of a hook. Judged first: HCTP's next build (45 regrouped), which has the control changes. Trial merge now:
  sym-code, own worktree, branch `sym-merge-hctp`.
- **Delivery.** Main asks the user. Until then nothing uploaded, nothing from a disc in the repo or a zip. The path that
  always works: the Mod Maker converts from the player's own disc - SYM's converter must be fit for that (one command,
  clear messages, runs without our folders). Weapons inside a package are not possible for HCTP either yet
  (C1/C4/C5 in `95_svrmod_package.md`, core's job, written once for both).
- **Menu rows.** No row is dropped. svr-fighter looks at scrolling or more than eight rows, else a second page or one row
  per game that opens a list; agreed with the HCTP coordinator, one solution for both.
- **Gate, the same for HCTP and SYM:** every room played by a CPU opponent without an aid, start to win, loss and quit;
  two matches in a row; an hour's soak across rooms; memory in the fullest room; stock matches, stock backstage and
  Road to WrestleMania unchanged; a LAN run in step with the package installed on one side. No cut-off point is set.
- **Order of what must be in (drop from the end):** no crash or hang; no way to get stuck or lost outside a room; walls,
  cars and train solid; doors and gates; win and loss; the user's reported faults; weapons and props; looks and rare events.
- **Slots.** The weapon jobs first; then HCTP and SYM alternate, one set each of 45 minutes at most, Release Testing between.

## 16. Decided by the user: SYM's cameras stay SYM's (24 Dec)

Asked by Main about the Corridor camera that goes far out when the men are far apart (the ring as a drum in the black;
SYM's own rule, `port/docs/sym_modding/50_camera.md` section 15), the user answered: "Keep it SYM". No limit, no addition.
Main applies the same to the Station's map board (`50_camera.md` section 14). Both are off the open list.

## 17. Where it stopped, 24 Dec 20:20 (the account's weekly limit; chats resume after it resets, 28 Dec 18:00)

Nothing was running when it stopped: no game, no compiler, no converter; both worktrees clean and committed.
- **Shared branch** `claude/sym-backstage-2d5903` at fa2a62a9: tools, tests, converter, documents, the release list
  (`port/docs/sym_modding/90_testing.md`).
- **Merged branch** `sym-merge-hctp` (worktree `.claude/worktrees/sym-merge-hctp`) at e22439de: HCTP's newest tip with SYM
  on top (24 rows in submenus, SYM under 2-2-2 and 10 MINUTES, six-man starts, heap peak aid, `world=` shared files,
  SYM's own lying and cover rules). Syntax-checked, NOT built.
- **Builds:** `E:\SvR2011 Work\sym\exe_s9` = sym-merge-hctp a47d0763, linked, NOT started or played. exe_s8 = old branch
  76c6af73, played (rows in the table). exe_s5 = the last the user played (`play5`).
- **Sets:** `mods_9t` (test set for exe_s9: Station's wall fixed, row marks, cameras; all rooms and worlds present -
  check it is complete and run `geometry_check.py` before use); `mods_8`, `mods_7` older.
- **Next, in order:** (1) sym-rooms' five games on exe_s9 + mods_9t: does the merged exe start and SYM's rows wake;
  Station platform edge, the man in the leaving train, the next train; a long match with the replay; the player at a car;
  Times Square to a win, rematch, quit. hctp-baseline's HCTP room match on exe_s9 beside HCTP's build 47.
  (2) Ask Main for a build of e22439de (or the tip then) -> exe_s10; Extras' folder, read the real log, no dry run.
  (3) The shared-files trial (two rows on symworld's files), then the 14 rows in six sets (mods_9 proper), with HCTP's
  new weapon set. (4) The gate for 2.3.0 (PLAN 15) room by room with a free CPU opponent. (5) Open match types: time
  choice, I Quit backstage (SYM's), Slobber Knocker "Anywhere" (after HCTP's). (6) The converter as one command for the
  Mod Maker. Delivery waits for the user's answer to Main.

## 18. Delivery decided by the user (24 Dec, to Main): "yes players make the rooms from their own discs"

No ready-made package anywhere. Needed for 2.3.0: SYM's converter as ONE command that runs from an installed Mod Maker,
with only the player's SYM disc image and their own SvR 2011 files: no paths of ours, no program a player does not have,
a clear message for a wrong disc, progress lines, package layout 1 with needs=2.3.0. With both discs one package holds
HCTP's and SYM's sets; one disc alone works too. The HCTP coordinator agrees the command and the shared part with SYM
and the Mod Maker chat. Proof before release: from a clean folder with only a Mod Maker install and the disc, the result
compared with our own set by checksum. Disc versions tried so far: only the PAL disc SLES_512.83.

## 19. Online in 2.3.0 (the user to the HCTP coordinator, 24 Dec: "Online get them too.")

SYM follows HCTP's switch and rules (Main). From the online chat (local_8a5babdd-939b-4ccb-a184-228fb1059059), for SYM's
room code: nothing moves in a held frame (a game waiting for the other player); no questions to the local pad; the
shared maths functions; the shared random (`RoomRand`) and counting by match frames; a camera equal on both sides or
never read by play; anything of SYM's that decides a match is in the step check. Details: hctp-core's list in
`core-builds-43-on.md` (shared notes folder). A room is offered only when both sides have it with equal deciding content
(collision, gates, room data, motions, weapons, props; not textures, sounds, music): the value is in `match.txt`, written
by the converter and checked by the game; otherwise the match goes to the game's own area with the reason shown and none
of the room code runs. Room numbers: HCTP 30-39, SYM 100-199. The converter must give byte-equal deciding files on every
PC, the 2011-sourced parts too. Order: after the rooms pass offline; nothing is tested online before HCTP's build 47 and
core's fixes. SYM's known risk: the stick direction follows SYM's turning camera, so play reads the camera.

## 20. The set for exe_s10 (SYM Main, 25 Dec 05:35; after the five games on exe_s9 + mods_9t)
One round of games on exe_s10 with this set; nothing more on exe_s9 or mods_9t (a set and its program must match, 20_rooms.md 8.6).
E: now holds exe_s9 and mods_9t (and exe_s5, the user's last play folder's program); mods_7, mods_7t, mods_8 and exe_s8 are deleted.
Made in this order, one conversion at a time, no test game running, only with the merged tools (sym-merge-hctp after the go of 25 Dec):
1. **Done 25 Dec 05:50:** HCTP's weapon folder `sym/hctp_parts/_hctp_weapons`: the seven's manifests taken from HCTP's mods_b49 (the models there are the
   same byte for byte). They have `break_hits=0`, no `drop_hits`, equal `hctp_weapons.manifest()` of dfde72e7, and SYM's converter no longer warns.
   Again if hctp_weapons.py changes one of the seven (the converter's log says so).
2. mods_9 proper, all rooms and worlds: sounds with the wepse lines (sym-audio), SYM's own 11 weapons with `break_hits=0` (36ddae5d), the camera
   lines with the new field number 50 (4204321b), shine 0 on glow layers, `made_from.txt`.
3. Row B's set, from SYM's disc alone (SYM_HCTP_WEAPONS not set), with SYM's cart, as a package: in the same run if it fits.
   **Waits for the next sets (25 Dec, sym-effects' finding, potential, no game yet):** men's shadows on SYM's floors, the letter `p` on every solid model
   (sym_stage.py; row E19). Read on all 14 rooms: every main floor is a solid model and gets it, no model is left without a letter. mods_10 and mods_10b don't
   have it. The letters count in the online value (match_file.py, `stage`), so every room's value changes. In the first game look at the draw queue too:
   a room's solid models are joined into one or two, and 2011 may draw those again for the shadows.
   **Order (Main by SYM Main, 25 Dec):** first a trial of one room (row E19, `shade122`, `test/shadow_trial.py`). All sets are made anew ONCE, with the weapons
   build: shadows, the weapons without painted light (with light.cpp), armed_walk.ymb. No full set before that.
   **Answered (25 Dec, user_feedback_1223.md):** the sets are made with both discs: HCTP's seven weapons and HCTP's cart motions; OWN_SEVEN and OWN_MOTIONS stay off.
   A set from SYM's disc alone is another mod. pkg_10b and `lan/backstage_classics` are such ones: the LAN package must be packed from a set of both discs.
   **Every set stands alone (looked through mods_10, 25 Dec):** every weapon named is in the set's `_hctp_weapons`, every sound in the row's own folder, the songs in the set's
   `_sym_music`, the cart's motions in the row's own gimmick.pac; the package form holds them too (weapons/, music/sym). Nothing names another set.
   **The thrown weapon's lines (25 Dec):** every set made from now on has `weapon_slots` (one a room, 138 none) and `weapon_spheres` (in EVERY room's section: the game keeps
   them by room) in hctp.txt, build_room.py `throw_lines`. Checked as text against mods_10's weapons, not converted, not played. The reader is 5df76c51, only on hctp-full-fix:
   neither exe_m2 nor exe6 has it. So no new set for those two. The thrown hit itself is for HCTP's rooms only there (`Cur().game`): SYM's rule is the same (70_weapons.md 5.2, read), so svr-fighter is asked to let SYM's rooms in and sym-code to drop the snowball's own hit then. No test of a thrown weapon's hit before a build has both.
4. `armed_walk.ymb` only when sym-weapons says that core's loader is in the build. SYM's own moves for the seven stay off until HCTP's BUILT grows.
   To do with it (hctp-effects, 25 Dec, 0a5fe264; not in this branch yet, it comes with the next merge of hctp-full-fix):
   - the file's name exactly `armed_walk.ymb`, only in a folder that has a `gimmick.pac` (SYM: the worlds and 138). match_file.py then counts it as the part
     `walk`: the online value of those folders changes; a folder without the file keeps its value.
   - `sym_2011.py`, `_motions`: add `hctp_armed_walk.stock_parts(pac)` (MOT/BM03) as own_2011.py does, and a new hash in SYM's own TRIED. MOT/WEPB only if
     `add_shared` ever leaves out what a backstage match loads anyway, as HCTP's `add_set` does; today it doesn't read it.
   - the stamp in `made_from.txt` changes by that; it only explains differences, no value depends on it.
   - core's loader (hctp-weapons, 25 Dec): 218dbd13 on hctp-full-fix, not built, not run. Its rules: only ids 20410 to 20417, in order, each type with x 10 and
     11; 20417 is type 63 (foam hands, snowball). A file that breaks one is refused whole and 2011's walk plays, so check the log for that in the first game.
     The builder: hctp_armed_walk.py (dd69380c), through `sym_weapon_motions.armed_walk`. Written into SYM's worlds when sym-weapons asks, after a built exe has the loader.
Checks before a game: setcheck.py, geometry_check.py, start_check, both sets' online values equal for the seven weapons.
Then to play first, their tests repaired on 25 Dec (f4e04b14), the repair itself not run yet: `gate124`, `side`, `shutin`, and `edge` again (V19, c94ef744); after them rows V12a, V12b.
**State, 25 Dec 06:55:** `mods_10` and `mods_10b` are finished, no error. Without a game: setcheck right for both; geometry_check 0 differences and
start_check right on `mods_10`, start_check right on `mods_10b`. `pkg_10b` is row B's package (4 rows, 18 weapons). HCTP's games ran beside parts of the
conversion: `out/mods_10_beside.txt`.
**25 Dec 09:05: from now on every SYM game is played on `exe_m2`** (E:/SvR2011 Work/hctp/exe_m2, main cd7cb577, sha256 01ecf659, its own DLLs), the first
shared build with SYM from main; exe_s10 (6eda4c5b) has started and loaded a SYM room (`s10_edge`). `mods_10` and `mods_10b` fit it, read before a game: between
6eda4c5b and cd7cb577 no SYM converter changed, no line or manifest key the game reads, the lens number 50 is 0.2156 in both, hctp_weapons.py is the same. Changed in
HCTP's tools: smaller weapon motion sets and the stamp of the 2011 files that goes with them (own_2011.py), for sets made from now on. `edge` is not played on
it (V19).

**Next, if Main says so: `exe6`** (E:/SvR2011 Work/w100/exe6, Limit Breaking's build 491b6ef9, main 37a4f034, sha256 768d55b7; never run up to 25 Dec 10:15).
`mods_10` fits it by reading: no line, key or converter output it needs has changed since cd7cb577. In it: V19's train watch (b4beefe0), NB5 to NB8 with the holder fix
79b9eec0. NOT in it: the `weapon light:` lines (89746d1f, E21), the armed walk's loader (218dbd13), core's number change. List `x6`: edge, ride, shutin, moves120 (the Corridor, with
SVR2011_TEST_QUEUE_PARTS=1; its `draw queue part` lines go to Limit Breaking), rank125, hold125. rank125 begins with a chair blow, so its row stays open until the number change.

**Which build plays what (Main by SYM Main, 25 Dec):** exe_m2: tours New York and Backstage, the cart (V12), then shutin, side, gate124; no other weapon rows.
exe6, after its first load and Limit Breaking's two runs: list `x6`. **m3**, core's next shared exe: tours Winter and Plaza B (with E21's lines), every row marked for
the number change (77831746), the shadow trial, NB1 to NB4's tests.

**Open, for SYM main: the seven weapons do NOT have one online value.** The manifests are equal, the models (`weapon.pac` /0) are not: HCTP's disc and SYM's
disc give other baked light (44 to 144 words each), bat and pipe also numbers up to 0.0003 apart, and the chair has fewer corners from SYM. The model counts
(`match_file.weapon_part`), so a player with SYM alone and one with both games get different values for every SYM row that has one of the seven, and that is
all four rows: they would not be offered these rooms against each other. Two players with the same discs are not touched. 70_weapons.md 2.8 now says so.

Asked by sym-code for the first games on exe_s10: the rooms with turned objects (120, 122 to 126, 132, 138) offline first, and a look at the hands on
weapon types 21, 37, 41 and 58.

## 20. Into main, one shared exe (Main, 25 Dec, from the user)

The user wants HCTP and SYM in the main build now, with one game folder, to save space.

- exe_s10 (6eda4c5b = SYM + HCTP + main via hctp-merge-main d593b278) is the last build made in Extras' Media folder.
- SYM then takes local main (f46dd04a) into its line; sym-code checks hooks, flags, source list, syntax, switch 0. SYM main sends Main the tip
  with the list of shared files SYM touches. Main reads and merges it into main, backstage switch still 0, without waiting for the rows.
- After that only HCTP core builds, in `E:\SvR2011 Work\hctp-merge`, from local main, on a turn from Main. SYM asks Main for a build and says
  which rows wait for it. Core copies the exe out with its SHA-256 and tells both.
- Test games: `SVR2011_TEST_BACKSTAGE_MODS=1`, `SYM_USE=A`.
- Port Control lets one port work at a time and counts a hard-working script as a build: no converter while a build has the turn
  (it froze exe_s10 at step 139 of 462 on 25 Dec), and none beside a test game.
- Folders: once exe_s10 has loaded a SYM room, exe_s9, mods_9t and svrmod_combined may go (list first, keep what rows quote as proof).
  play5, exe_s5 and user_kept stay; Main asks the user when there is a newer build to play.

## 21. Delivery, replaced (25 Dec, the user through Main). Section 18 is superseded.

The user: "you are confused, only mod makers need the discs since they make the weapons into a mod to be used in .svrmods format."

- The converter is the Mod Maker's tool. Whoever has the discs can use it and is a maker then, for themselves or for others. There is no separate
  way for players to convert. The disc-version check, the space check and "your files differ" stay, as the maker's.
- Players install a finished .svrmod and need no disc. Online everybody has the same file.
- Standing rule unchanged: nothing from a disc in the repo or in the port's release zip; none of our chats publishes a .svrmod; who makes and
  shares one is the user's matter. The texts must not promise players a download from us.
- SYM's rooms use HCTP's copies of the seven shared weapons (chair, bat, pipe, hammer, trash can, lid, extinguisher) and HCTP's cart motions.
  SYM's own only for what HCTP has not got. OWN_SEVEN / OWN_MOTIONS stay off, for a maker with SYM's disc alone: one line says so, and it is a
  different mod that the online comparison sees as different.
- One self-contained set per world, made with both discs, HCTP's weapons and cart inside: it works on a PC with no other set installed.
- THE SINGLE REMAKING of all sets waits for: the Mod Maker chat's plan for the .svrmod (folder layout, one file or several, install), the
  weapons build (light fix: converter LIT_BY_CODE with core's light.cpp part; the number change 77831746), and the shadow letter `p` trial.
  Not started before the layout is fixed, or it is done twice.
- Weapon numbers: core switches 2011's special cases by number off in code (all of 160-201 plain). No `place=` in the files.

## 22. One big mod (25 Dec, the user through Main). Replaces "one self-contained set per world" in section 21.

The user: "One big mod that we upload to discovery once 2.3.0 is out".

- The single remaking makes ONE joined package, HCTP and SYM together, from both discs. HCTP's seven weapons and its cart lie in it once and
  serve SYM's rooms too. No separate SYM file for players.
- The user uploads it by hand after the release; none of the chats uploads or publishes anything.
- Packaging is the Mod Maker chat's. The folder layout is agreed between it, hctp-effects (owner of `backstage_port.py package`) and SYM
  (sym-rooms: `player_set.py`, the 14 rows in shared file sets, `world=`) BEFORE the remaking starts.
- Limits to check in one package: 42 weapon places (HCTP 14 + SYM's own 11 = 25), menu rows (HCTP 9 + SYM 14 or 15), effect heap 40 per match,
  motion memory, the package's size.

### Wording and the converter for the maker (sym-rooms, 25 Dec)

- `convert.py --hctp <HCTP's converted set>` counts again: HCTP's seven weapons and cart motions from there. It had been ignored since 24 Dec, so the Mod Maker's
  command, which gives it, would have made SYM's own ones. The cart's motions now come from `hctp34` or, as in the Mod Maker's set, `hctpworld` (the same bytes).
  Tried: `--check` and the motions alone. **No whole conversion with it yet.**
- Reworded now: 20_rooms.md 5 and 8, 90_testing.md N7. 10_source.md has nothing of the kind.
- With the remaking: `convert.py` line 1 "from the player's own disc", "the player's conversion", "a player's set", "for the player" (comments); the head of
  `sym_2011.py`; `sym_music.py` line 81, which goes INTO every set as music.txt ("made from the player's disc"); comments in `sym_shape.py`, `sym_shots.py`, `sym_sound.py`,
  `sym_weapon_motions.py`, `build_all.py`. "make it again from your disc", "Your SvR 2011 files", "Only N MB are free" and the disc's warnings speak to whoever converts: they stay.
- WARN_2011: changed to the Mod Maker chat's text (25 Dec); hctp-effects has the same proposal for HCTP's converter.
- **Layout 1 agreed (25 Dec)** by Main, core, hctp-effects, the Mod Maker chat and SYM. The Mod Maker calls `convert.py <disc> <game> <set> --work <folder> --worlds-only --hctp <HCTP's set>`
  and takes the rows from `rows` in the answer, in that order. So `--worlds-only` stays the argument for the 14 rows (written 26 Dec, sym_rows.py; row P5 not played yet): `rows` names them, and
  `mod_mb`, `work_mb`, `minutes` are measured anew. The warning ALONE never comes with `--check`: keep it so.
- Other chats' notes: 40_audio.md 42, 69; 50_camera.md 151; 70_weapons.md 107, 189, 212, 347.

### When hctp-full-fix is merged here: the extinguisher's own motions (a9c64ded, BUILT = 15 and 37; 25 Dec)

- HCTP's set is made anew first, then SYM's, with the same tools. Two checks hold to it: `convert.py` says so before the start (f63ffd3b), `sym_weapons.py`
  stops (535410fb).
- `sym_2011.py` TRIED has the hash for 15 and 37 already (f63ffd3b). Another type switched on: a new hash.
- **To measure before the next SYM set:** the worlds and rooms with an extinguisher get SYM's motions as type 37 in their bank: size of the bank, of
  `gimmick.pac`, and with `armed_walk.ymb` (family 20415) the match's motion memory. The larger symworld was measured without them (gimmick 3.5 MB, 20_rooms.md 7.6).
- The weapon_spheres lines, now in every room's part (f87ead7a), need nothing.
  **They must be in every hctp.txt of the final set, for all 18 weapons** (SYM Main, 25 Dec): from ec59e51d on a loose weapon rests on the floor by them, and they decide where a thrown one hits; they change
  the online value. `build_room.throw_lines` writes them, the seven from HCTP's own set, SYM's 11 from sym-weapons; mods_10 to mods_10e were made before. Check after the making: in every room's part one line for each weapon the
  set loads, 18 names over all files, the seven letter for letter HCTP's, heights as in 70_weapons.md 2.7.
  **HCTP's new hctpworld must stand beside the new `_hctp_weapons`, both from the SAME HCTP set** (sym-weapons): the lines are read from hctp*/hctp.txt there. Without them the making stops now, and convert.py
  refuses the folder before it starts. `sym/hctp_parts` (only hctp34, no hctp.txt) is no longer enough for a room or world. Never mix sets: the extinguisher's line changed with type 37.
- **light=code** (core 79d81420, in main as e3d54b6e, for m5; m4 and older don't know it): the last line of a weapon's manifest exactly when its model has no painted
  light. The seven shared ones bring it from HCTP's set (1e16c47a), SYM's own get it in `sym_weapons.py`; both only with LIT_BY_CODE on, which hctp-weapons switches on
  for the first set made for m5 and says so. An unpainted model without the line is white, a painted one with it is lit twice: such a set is for m5 only, older sets stay
  as they are. In the first SYM set made so: every weapon's manifest has the line, and a picture of a weapon in a bright and in a dark room.
- **Tried against HCTP's first set of that kind** (`hctp\mods_b50`, 25 Dec 12:06; read only, no conversion): its seven weapons are taken with the types 15 and 37 on and refused
  with 15 alone, as wanted; the hit balls of all seven are read from it, one line a weapon. A SYM conversion with it waits for the merge of the shared branch (77a74bcf: has 1e16c47a and a9c64ded); not while a test game uses these tools.
  **Never `hctp\mods_b50m`:** hctp-effects' trial with other weapon textures; its manifests equal mods_b50's, so `same_weapons` can't tell them apart (sym-weapons, 25 Dec).
- **`blow` lines, before the one making** (package-contract.md 12.1, core, 25 Dec; **in the converter since 26 Dec**, build_room.blow_lines and sym_shape's 'blows'; no set made with it yet): what a punch, kick, stomp or dive takes. `blow <act> <head> <body> <arms> <legs>`,
  one line an act, sorted, above the first `room` line of every hctp.txt. **SYM's half is one call, `hctp_blows.lines(disc, 'sym')`** (tools/hctp, 6d2f789e with blow_kinds.py 5feebfbc, on
  hctp-full-fix): in build_world.py before `climbattr 1`'s text, in build_room.py at the top of `lines`; both have only the unpacked folder, so they need SYSTEM.CNF and the program from
  there or the disc handed on. Tried 25 Dec on SLES_512.83 alone with the complete list (3e84f3b5): 271 lines, 5 KB, no act without amounts, hardest part 5 to 18; the game will log `blow: 271 lines read, 0 refused`. Waits for: the merge
  of hctp-full-fix into this branch (SYM Main). Check: the same list in all files. **convert.py --check too** (Mod Maker chat; HCTP's `blows_of()`, 6c0322fb): no
  amounts = refused, other amounts than the original's = "changed", and they count in the disc stamp of match.txt.
  **The list is final in 35280022** (hctp-full-fix), older ones are too old for the final making: 39
  acts that both games share take their own record from SYM's disc. Checked with SYM's program (unpacked PAL file): 271 lines, 39 shared acts, each has its record. SYM's
  BLOWS (first 16 of the sha256 over the lines, as in HCTP's convert.py): `3d8d8239a8304de1`; count the 39 and reckon the hash once more after the merge. **From 6ad37bf8 on 272 lines:** act 660 (a man grabbed in the air) comes first; another hash, another online value; the game reads it since b0623c1a (m11), older builds refuse that one line with a warning.
  **0f2c471e must be in too**: HCTP's weapon textures with every smaller level (MIP_CHAIN; LIT_BY_CODE stays off, BUILT is (15, 37)). HCTP's weapons are made anew
  with it first; convert.py refuses an older `--hctp` folder before anything is written (sym_weapons.outdated: manifests and levels).
  **The weapons' light is open again** (Main, 25 Dec): decided by pictures on m5 before the one remaking. The same weapons in the same places in one dark and one bright SYM room:
  (A) today's with the texture levels, (B) SEEN_LIGHT as in HCTP's mods_b51, (C) light=code without painted light; only the weapon folders differ. sym-effects names rooms, weapons,
  places and what to build. No default changes and no final making until then.
  - sym-effects' list, 25 Dec (its numbers: 80_effects.md 4.7). Waits for: the merge of hctp-full-fix; HCTP's three `_hctp_weapons` folders A, B, C; hctp-effects' word that they exist
    (E:/SvR2011 Work/hctp: weapons_b51a, mods_b51, mods_b51c; hard links: copy, never edit). No switch is needed for C: a small starter outside the repo sets SYM_HCTP_WEAPONS to the folder of the
    letter, then `hctp_weapons.SEEN_LIGHT, .LIT_BY_CODE` = A False, False; B True, False; C False, True, then `sym_weapons.build(unpacked, pac11, mods)`; not through convert.py (it drops
    the HCTP_ and SYM_ settings). from_hctp refuses a folder of the wrong letter; if it refuses the right one, tell sym-effects. Same camera in A, B, C, the held lid above all.
  - Set: rooms 120, 122, 123, all but the weapon folders byte-equal. A = defaults after the merge, B = HCTP_WEAPON_SEEN=1, C = LIT_BY_CODE. SYM's sheet and foam hands with the same switch,
    lid and can from HCTP's folder of the same letter; C: all four manifests say light=code. TEST ONLY: hctp_can added to 123, sym_sheet to 122 (weapons= and load_weapons=), free spots near
    the lid. Lids: 122 (185, -357), 123 (117.4, -457.8).
  - Pictures, the same for A, B, C, match camera, unscaled PNG, floor or wall in view, no vehicle or train in 122 and 123: lid, can and sheet lying near in 122 and in 123; the lid held flat
    side to the camera in both; a foam hand lying and held in 120.
  - Set A only: the stock kendo stick and table with and without SVR2011_TEST_HCTP_STOCK_WEAPON_LIGHT=1, in 122 and 123 if they can be put there, else where they lie.
  **3624c553 (hctp_fake56.py) must be in too**: the smaller levels of see-through textures, no change on our side. Our files grow a little, so measure the size
  limits at the next set. Near and far pictures of the fence (128) and the cage (129): list m4mip before it, the same views again after it. The game's half comes after m5; test sets for m5 don't need the lines.

## The rest goes on exe_m6 instead of m5 (SYM Main, 25 Dec 17:40)

exe_m6: SHA-256 e1272d274e504f9d9ce82795b98fd035682301bcb6c8691390106c966a580920. Only once core's start check and hctp-baseline's first match pass; else m5 stays, without asking again. mods_10 fits it by reading: since m5 the game reads only the `blow` lines anew, and no converter changed.

- Order (Main by core and SYM Main, 25 Dec 17:50; core's start check passed): 1. `tour2` with mods_10e, no aid, normal difficulty, EDGE against KANE: `blow: 271 lines read, 0 refused` and a `rank:` line with classes not 0 against 0, both told SYM Main at once; 2. `trainback`; 3. `tour3idle`, `tour138idle`; 4. `furn`; 5. `tour2a` (mods_10e), `gate122soft` (mods_10: it needs sym122, which mods_10e has not), `rank125`, the menu match; last: `walk120` and `walk134` with mods_10w (list m6g; aid IDLE1; pictures and the loader's log lines go to sym-weapons; the fire extinguisher is not judged on that set).
- New on m6: in a gate scene only the man who goes is drawn; a man hit from the side by a thrown weapon plays 2011's side act and is not flung off.
- Balance and match length may be judged only in a game whose log shows the rank rule at work (classes not 0 against 0) and the blow lines read. Each row says which it was.
- Legs after a gate and the camera on the train: read in the log (`test/arrivals.py`, called after every run) AND in a picture (Main, 25 Dec). If m6 fails, SYM stays on m5 for picture and gate rows only.
- **Played on m6, 25 Dec 19:01 to 19:45:** tour2, trainback, tour3idle, tour138idle (90_testing.md). **m6_furn (19:48) is invalid:** an HCTP game started in the same second in the same folder (`svrtest/game2`), its room
  replaced ours, the game opened 2011's parking lot. Again as `m6_furn2`. A game of ours starts only after a `slot is yours` that answers our latest message.
- **Next slot, in this order:** m6d (furn), m6e (tour2a) with `SYM_STATE_EVERY=999999` (no state files after the start: the speed question, hctp-baseline wants it), m6f (gate122soft, rank125), m6g (walk tests), the menu match.
- With the next game that rides back in the train: one picture of the moment the men are drawn again as the scene ends (NB15). No game of its own.
- **To repair before the final making:** NB14, the driving cars' light cone (sym-effects is asked how SYM draws it).
- `rank125` and the menu match EDGE against KANE (below) are played on it. Lists: m6a to m6g beside s9.sh, one set of mods to a list. m5_trainback stays an m5 result.
- Runs m4_tour1, 1i, 2, 2a, 2i, 3i and m5_trainback: raw frames and state files deleted, update logs zipped (`out/deleted_1225.txt`).

## Order of the games on m5 (Main, 25 Dec 14:55, by SYM Main), once hctp-baseline has loaded it

**No judgement on balance or match length on m5** (Main by SYM Main, 25 Dec): the pin rule (rank) and the hold strength do not act there; their fixes (rank 60ec48e5 in main, core's three places) come in the build after it, where balance is judged once. Beside every match length and result noted on m5 write: "rank rule and hold strength off, no judgement". m5 IS judged on rooms, gates, the ride back, throws and the damage of a blow.

1. `trainback`: gate 140 there and back twice (aid only). First look that the exe holds a5aceb65: `grep -c "under the platform at" svr2011_dbg.exe` must not be 0, or a count of 0 such lines proves nothing.
2. The rest of Winter: `tour3idle` (136, 125, 120; gates 123, 125, 135, 136, 140, 141, 900).
3. Plaza B: `tour138idle`.
4. The VIP Room's furniture: `furn`.
5. Without the aid: a fight through a gate (`tour2a`; `tour2soft` if he loses again), a win and a quit (`gate122soft`; every setting named in the row).
6. The rest: V16, V19, the cart, NB11, NB12, the damage rows, the pictures m4mip, armed walk, the three weapon looks.

The menu rows for 2 v 2 and 3, 4 and 6 men (M1, M2, NB3): a play folder of its own with m5, `make_play.ps1 -Dest "E:\SvR2011 Work\sym\runs\svrtest\play_m5"`, made when the slot is ours and no game runs (SYM Main, 25 Dec); then `play_test.ps1 -Play` with it.

## The blow lines on the build after m5 (Main by core, 25 Dec)

`mods_10e` (test/blow_trial.py): symcity of mods_10 by links, with the 271 `blow` lines of SYM's disc at the top of its hctp.txt (hash 3d8d8239a8304de1). A build with a70d9d58 must log `blow: 271 lines read, 0 refused`; exe_m5 passes over them. No conversion for release: that puts the lines in by build_world.py and build_room.py. For the games of SYM New York there (`tour2a`, `gate122soft`) take mods_10e.

## On the build after m5: the rank rule (NB5)

Cause found by reading (sym-code, 25 Dec): 2011 divides every rating by 5 as it makes a match's people, from the menu and from a direct start alike, and our rule took them as 0 to 99. So m5 can only say class 0 against 0 again; no game for it there. Potential fix 96d9f490 and daafa124, not in m5.

1. `rank125`, started by the test.
2. One match started through the MENU (Main, 25 Dec), EDGE against KANE: `play_test.ps1 -Row "SYM BACKSTAGE" -Name menurank -Secs 240 -UpdateLog -People "110,107" -Play <folder>`; a play folder of its own with that build (`make_play.ps1 -Dest`), under `runs\svrtest\` (`E:\SvR2011 Work\sym\runs\svrtest\play_<build>`), or the pick switch does nothing; never the user's. game.log must say `character select: test picks 2 id(s)`, `test pick 110`, `test pick 107`.

Right in both: when KANE covers EDGE `rank: class 1 against a man of class 2 with 0 special moves taken: no (overall 87 against 93, ..)`, after one special move of his `yes`. Matches KANE wins without an aid then last longer.

## Into mods_12 (Main, 27 Dec; not the last set after all)

One later set carries the foam hands' own holds, bending weapons and the copies from HCTP's final set. **Collecting closed (SYM Main, 27 Dec).** Still missing: `cur < nframes` in `port/tools/sym_entrance.py`, sym-weapons' check of mods_b53 with the path, baseline's "converter: go". Order: the two nine-room games on mods_11, then sym138 alone (the spin,
getting off a car; the falls 13925 to 13928 are played by no code), then the rest. Names mods_12, mods_12_rows, mods_12p; logs `out/mods_12_logs`, 0 WARNING; `test/short_tracks.py` must say 0;
the nine-room world's heap line beside mods_11's 6111 KB + 151 KB. mods_11, _rows and _11p stay until mods_12 has passed. Should anything grow in heap 10: SYM Main first.

| what | from | state |
| --- | --- | --- |
| motions last as long as their frame count (`frame_hctp` in `port/tools/sym_entrance.py`) | sym-code | NOT committed yet; must be merged here: `cur < nframes` in the file before a converter starts |
| HCTP's set: mods_b53, as `--hctp` and as `SYM_HCTP_WEAPONS` (its `_hctp_weapons`); `env.sh` still names the old one | sym-weapons | its file check, then it tells the path |
| the weapons' motions | sym-weapons | nothing of its own, comes with `frame_hctp` |
| sound, music | sym-audio | nothing; se / actse / wepse lines and music.txt must equal mods_11's (diff) |
| camera | sym-camera | nothing; doorpath 649 / 391 / 391, fixcam 45 / 34 / 34 in symworld / symcity / symwinter |
| effects | sym-effects | nothing; same options as mods_11. E19 and E22 to be judged on kept runs |
| anims | sym-anims | nothing; the cure is right by its count (SYM's streams with the rest fit in 8,205 of 8,209 tracks, the other 4 have no frames) |
| what the nine-room pictures show; VIP furniture (row 4), can's height, NB14, NB25, V17 | sym-rooms | after the games on exe_m16; only if one is wrong |

SYM's and JBI's entrances use the same function but are filled up later by hctp_entrance.py: not affected (Main's reading).

After Plaza B: the Station and the Locker Room early (the user's own reports of 24 Dec: the train's doors, the locker doors); a picture of the train's doors open for the user.

## Into the later set, after mods_12 (SYM Main, 27 Dec)

- the foam hands' own standing holds, and bending weapons (sym-weapons)
- `build_room.py` for the foam hands, only after mods_12 is made AND sym-weapons' commit is in (its stands wait as `foam-hand-stands.patch` in the shared notes):
  1. `throw_lines`: the line `balls = ...` gets `+ sym_weapon_motions.stand_way_lines(unpacked, names)` at its end (up to three `stand_way` lines in every room's hctp.txt; none while SYM_HAND_STANDS is off)
  2. `act_sources`: the row `20424 m/TAG.bin 15020 1 212 8` in actsrc.txt, only if `sym_weapon_motions.HAND_STANDS` is on and the world has sym_hand161; needs sym-audio's change first
  3. one line to sym-weapons as soon as mods_12 is made: it then commits and tells sym-audio
- the copies from HCTP's final set, which baseline names
- NOT the Corridor's gates to the arena (118, 142, 143): the game adds them by itself (hctp-doors, 27 Dec); their numbers are in the shared notes, `arena_gates_room120.md`

## 18. 27 Dec, afternoon: exe_m21, mods_12

- Nine-room world on mods_12 / exe_m21: same memory as mods_11 (stage heap 6,111 of 6,112 KB, 151 KB fallback, 1,338 blocks). Way grid from room to room not yet shown.
- NB43 (nobody gets through a vehicle): only m21_thru is valid so far (parked, 14 of 18 ways, bike 1.5 / car 101 0.4 / car 103 never). Corner, whips and wall games were not valid (tests looked for vehicles where they were parked) and are repeated. 619 updates of the bike pushing car 103 cannot be judged until m22 logs a pushed vehicle's place each update (asked of sym-code, Main said yes, log only).
- Found by hctp-baseline on m21: an HCTP room entered from a ring match has no weapons. By the code SYM's rooms have the same fault (same shared lookup). Cure asked of Main by core for m22. A trip from the ring into a SYM room has NOT been played; it needs a game on m22.

## 19. Stopped 28 Dec on the user's word (weekly limit 4 % left); where it stands

Nothing runs. Wait for Main's word before any game, converter or reading job.
- Build: exe_m24 current for our rows; m25 being built by core (holds SYM Winter / SYM Plaza code 559a3ba2, the vehicle texts b5ccdea5, the prompt log line 47f3a0e6).
- Shown on m24: train ride from the ring and back gate by gate; referee and commentators stay; count-out, submission and pin after a ride end the match; RESTART after a ride begins right (the fight at the ring after it not shown). On m23: six men through the New York world, 439 of 512 MB in every room.
- m26, written, not built: one branch through core's weapon-keys: sym-code's 6ac2e30c (syntax clean; bike reach 15, cars stay 24 as ours, the nearer of weapon and vehicle) + core's run-only version of the hurt men's run (11ff4a34 as committed also unlimps the walk: NOT to be taken; the narrowed commit and sym-code's check are open) + doors' held weapons staying behind at the gate (the user's yes, 28 Dec).
- New set wanted: sym138 shifted +400 in x (second line x 380), converter turn after m25 is built, on baseline's go; shift_check.py before any game; its own match first. symwinter stays as in mods_12.
- Next set also carries: the Corridor's shadows (NB46), the foam hands; the dark rectangle under the Corridor's crowd has no known cause.
- Open rows: NB43's rest on m24 (wall, getting off at a wall, hits, spins, grapples), NB50 armed climb, NB52 to NB56, doors' W and P rows, W11 (action list 48), the throw / explosion rows in Parking, and the older list in 90_testing.md.
- With the user: nothing asked by us except exe_s5 (delete or keep). No play folder exists; one is due on the user's word.
