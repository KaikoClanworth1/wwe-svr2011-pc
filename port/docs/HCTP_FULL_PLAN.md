# HCTP backstage, full port: plan and shared rules (17 Dec 2026)

The user's job, in short: finish the port of SmackDown! Here Comes the Pain's backstage (PS2, 2003) into the SvR2011
PC port. Every room, interaction, animation, prop, weapon, effect and door, with physics that don't break.
The user's own list of what is wrong today:

1. players fall over at random
2. players walk through walls
3. climbing doesn't trigger, or plays wrongly
4. animations play turned the wrong way
5. objects don't show up, doors included
6. particles and effects don't appear, or crash the game
7. going to another area doesn't play its scene: the camera, the superstar pushing the door open and walking through,
   the fade to black, then the new area
8. players get stuck in objects

Coordinator: the chat that wrote this file. Helper chats run on Opus 5.5.

## Where things are

| What | Where |
|---|---|
| Worktree, branch | `D:\Xbox Games Ports\SvR2011 HCTP`, `hctp-full-fix` (main 21479ffd merged in) |
| Game side code | `port/src/hctp_room.cpp` (3300 lines: all of it), hooks in `match_types.cpp`, `frame_rate.cpp` |
| Converter | `port/tools/backstage_port.py` -> `port/tools/hctp/` (`build_room.py`, `build_world.py`, `world_stage.py`, `build_props.py`, `hctp_props.py`, `hctp2jboy.py`, `mot/hctp2ymks.py`) |
| What is known | `port/docs/HCTP_BACKSTAGE.md`, `port/tools/hctp/re/*.md`, `port/tools/hctp/mot/re_motion.md` |
| HCTP code | `D:\Xbox Games Ports\HCTP Extract\SLES_520.36`: the whole C++ symbol table is in it. `port/tools/hctp/eedis.py` disassembles by name |
| HCTP data | `D:\Xbox Games Ports\HCTP Extract\PAC`, unpacked in `_unpacked` (`bg\stg_00XX`, `gm`, `m`) |
| 2011 code | `port/generated/default/svr2011_recomp.*.cpp` (PowerPC as C++, the asm in comments) |
| 2011 game files | `D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\Game Files` (READ ONLY) |
| HCTP recomp, for ideas only | `F:\hctp_work\recomp_ref` - GPL-3.0: read it, never copy code from it. Host-side work (menus, entrances, media, pyro); no gimmick physics in it |
| Scratch, kits, shots, dumps | `E:\SvR2011 Work\hctp\<your name>` and nowhere else; delete raw shots as you go, stay under 5 GB each |

The notes on rooms 0x31-0x36 (`re_rooms31_36.md`) were lost with an old scratch folder.

## Rules

- Nothing from a disc goes into the repo: no models, textures, motions, tables copied whole. Names, ids, offsets and
  descriptions of behaviour are fine. No pushing, no live server, no downloads or installs.
- Stop a game or a build only by its own PID. Never stop another chat's.
- At most ONE test game runs for this job at a time, through the MAIN checkout's
  `D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port\tools\dev\svrtest.ps1` with `--slot 2`. Hidden, muted, scripted input.
  Take the lock first: `mkdir "/e/SvR2011 Work/hctp/GAME.lock"` (it fails if someone has it), `rmdir` it after each run.
- Builds: one at a time (`mkdir "/e/SvR2011 Work/hctp/BUILD.lock"`), normal priority, cores 12-15:
  `cmd //c start "" //affinity F000 //b //wait cmake --build "<worktree>/port/out/build/DebugSuite" -j 4 --target svr2011 svr2011_stage_lgpl_dlls > log`
  with `C:\Program Files\LLVM\bin` and `D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\recomp\bin` on PATH. The exit code can lie: grep the log for
  `error:` and `FAILED`. Don't touch the shared SDK (`recomp\rexglue-sdk`).
- Before EVERY game start, check that `rexffmpeg.dll` and `rexmspack.dll` are beside the exe, in the folder it is copied from and in the
  game folder; refuse to start otherwise. A missing one shows an error box on the user's screen (7 of them on 17 Dec), even
  for a hidden run. Right copies: `recomp\rexglue-sdk\out\win-amd64`. Only `--slot 2`: no game folder of our own.
- Agreed with Main (17 Dec): builds go one at a time across ALL SvR2011 chats. Nobody starts one before the coordinator of this
  job says so (the coordinator asks Main each time). Folder `game` is for other chats, ours is `game2` (`--slot 2`). Test games on
  cores 8-15; a private test server key at the top level of the toml, never the live server. If Main needs game2 for a
  release, stop between runs. The kit is deleted when the job is done.
- Only edit the files your brief gives you. Commit only those, by path, on `hctp-full-fix`
  (`git commit -- <paths>`); never stash, reset, switch branch or amend.
- Commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Don't start other chats or agents. Don't resume old jobs found in the memory notes.
- Say what you saw and what you only infer. "Compiles" or "the log line came" is not "works": a thing works when a
  picture or logged positions over time show it. Mark facts [C] confirmed from code or data, [L] likely, [G] guess.
- Write for someone who hasn't seen your work; keep the final message short, details in your file.

## Already known about the causes (check, don't trust)

- `Fighters()` / `Room31Fighter()` treat any motion except the walk (20500) as "thrown into it": standing (0), the stance
  (20), a punch or a grapple beside a prop knocks him over. HCTP triggers by attack masks and victim states.
- Motion 0 is read as "lying" for the cage roof, car roofs and taxis; it is also plain standing.
- Acts are started with `JumpAct` and left: converted acts have no jump at their end, `JumpAct(f, 0)` can leave a man lying,
  443 and 1000 have traps (1000 crashes in sub_8218F550 without a partner).
- Climbing goes through 2011's T22 spots made by the converter; yaw is then patched. HCTP climbs from the wall's attribute and
  normal.
- `PlaceFighter` in acts doesn't check what stands at the place the act ends.
- Moving props (forklift, cart, taxis, cars) have no moving collision; a prop's collision is baked at rest.
- HCTP's particles (stage entry 50103 and the gimmick classes) are not ported; steam is 5 moved models.
- Door scenes: the exit act plays with the match camera; no door leaf opens.

## Phases

1. Research (read only) and a baseline of every room in the game. One file each in `port/tools/hctp/re/`.
2. The shared core, by one writer: split `hctp_room.cpp` into `src/hctp/` files; a fighter-state reader; an act player that
   knows how each act begins and ends; trigger rules from HCTP's masks; climbing from walls; moving collision; effects; doors.
3. Room by room on that core: 30, 31, 32, 33, 34, 35, 36; weapons; then the two walkable worlds.
4. A full pass: every interaction triggered by real input or the AI, long matches for random falls / stuck / out of room,
   packaged converter from the ISO.

## Phase 1 result (17 Dec)

Read these first: `re/re_fighter_2011.md` (2011 states, acts, collision), `re/re_hctp_rules.md` (HCTP's own rules, every
object), `re/re_doors.md`, `re/re_effects.md`, `re/baseline.md` (what each room does today, ten worst faults, the kit).
All five are code reading plus one measured baseline. Anything there marked [L] or [G] is tested before code rests on it.

Main causes: act 0 is LYING FACE UP in 2011, not standing (our doors and act ends lay people down); any motion but 20500 counts
as "thrown"; two plain JumpActs lose the partner link; act ends are missing; climbs take their facing from a spot, not the
wall; nothing pulls a wrestler down off a ledge; walls only hold from their front side.

## Phase 2: who writes what

Two writers, no shared files. If one needs a change in the other's files, ask the other by message; don't edit.

| Writer | Owns |
|---|---|
| **core** (chat svr-fighter) | `port/src/hctp_room.cpp` and new `port/src/hctp/*`, its CMake lines, the HCTP hooks in `match_types.cpp` / `frame_rate.cpp` |
| **converter** (chat hctp-effects) | `port/tools/backstage_port.py`, `port/tools/hctp/*.py`, `port/tools/hctp/mot/*` |
| kit and checks (chat hctp-baseline) | `port/tools/hctp/test/*`, `re/baseline.md`; runs the games the writers ask for |

### Core, in this order (a commit for each step)

1. Split the file into `src/hctp/` with no change in behaviour.
2. A per-update log behind `SVR2011_TEST_HCTP_LOG` (one line per fighter: act, x, y, frame, position, body position, yaw, +455, +400,
   +457, +520, +556, +564, +1760, partner, room). It settles the list in re_fighter_2011.md section 7.
3. Fighter-state reader. No other code tests a motion number for standing / lying / thrown.
4. Act player: the only place that starts or ends a room act. Single and pair start (pairs through `sub_8218F550`), collision
   flags for the act, free-place test at the end, end states (on his feet / on the floor face up or down), cut short by a hit,
   time limit on every act so nobody can stay stuck, hands off a wrestler whose act was replaced by the game.
5. Triggers as in re_hctp_rules.md part 1: the attack mask (1 strike, 2 own run, 4 whipped or falling, 8 running strike,
   16 weapon strike), the action-button test, shut-in, body touch, knock-down on it; 60-update cool-down; immune during an act.
   Standing, walking, grappling or lying beside a prop never triggers a hit object.
6. Climbs from the touched wall: attribute table in re_hctp_rules.md 3.2, facing = wall normal + 180. Running head-on as in HCTP, and
   also walking head-on into it for 20 updates (our addition, easier on a pad). The T22 spots go once this works.
7. Falling: off a ledge a wrestler falls to the floor below him at HCTP's gravity and lands; lying men stay lying.
8. Moving props carry their collision with them.
9. Effects and sounds: `FxAt` / `Cue` / `Event`, and the lights-out overlay.
10. Door scene as in re_doors.md section 5: leaf, shot, fade, switch, input stop. "Stand" is never act 0.

Timers: HCTP's numbers are used as 60-a-second updates; act frames are 30 a second. Everything is decided from match state, so it
stays the same on two machines online. Every guest pointer is in guest memory, every key is checked in the bank first.

### Converter

1. Faults in the baseline that are in the data: room 35's dark bars, the breakable wall showing every stage at once (32), fountain
   basins and the shop window letting people through (33, 35, 36), mint fence (36), green light layer (33 in the world), black past the
   ground (34, 35, 36).
2. Collision: every wall holds from each side a wrestler can reach; HCTP's attribute byte stays on climb and trigger faces.
3. Door leaves 03020 / 03030 / 03040 / 03050 as props, with their keys and rest poses.
4. Effects: a merged effect pack in the room's GMGB entry 1, built on the player's machine from their own files; own sounds from
   their HCTP disc where 2011 has no match.
5. Ends of acts: a jump at the end of a converted act to 2011's own next act, where HCTP's data has one.
6. Objects and weapon spots the baseline lists as missing, unless HCTP itself never uses them.

### What the two share: new lines in `hctp.txt`

The game ignores words it doesn't know, so old mods and new games mix. Places are 2011 world units, angles radians.

| Line | Meaning |
|---|---|
| `door <old fields> <leaf prop or -> <leaf key or 0> <fade at> <fade frames> <black at>` | the last five are new, in act frames |
| `doorcam <door id> <from act frame> <ex> <ey> <ez> <tx> <ty> <tz or @0> <fov degrees>` | a shot; `@0` in place of the three target numbers = look at the leaver |
| `fx <HCTP row> <slot> <effect id> <x> <y> <z> <yaw> <always 0 or 1>` | a placed effect; always = runs from the start |
| `sound <HCTP sound id> <wav file in the mod>` | own sound |
| `climbattr 1` | the room's collision carries HCTP's attribute bytes: climb from walls, no T22 spots |

### Builds and games

The coordinator gets the build turn from Main each time. A writer says "ready to build" with its commit; nobody builds before
the coordinator's go. Games go through `test/room.ps1` only.
