# SYM's own build: where and how (agreed 23 Dec night)

Main: SYM builds after HCTP's build 42, on the core's word, once Main has read SYM's commit. Not in HCTP's tree.
Place: the Extras chat's worktree `D:\Xbox Games Ports\SvR2011 Media`, build folder `port\out\build\DebugSuite`.
Extras agreed (no uncommitted work there, does not need it tonight; a second build needs no new asking, just tell it).

Steps:
1. `git status` there is clean except the untracked folder `port/tools/work/` (normal: leave it; no `git clean`, no stash).
   It stands on branch `backstage-cover-log` (6062783f).
2. `git checkout --detach <SYM commit>`. First build: `abda16cc` (= approved 18cb4fc0 + HCTP's link fix cec412ba, approved by Main).
3. `ninja -n` first, to see how much recompiles (the folder holds Testing's b8 objects).
4. Build target `svr2011` (program `svr2011_dbg.exe`): Ninja, clang from `C:\Program Files\LLVM\bin`, Release,
   `SVR2011_DEBUG_SUITE=ON`, LTO off, Vulkan on. Keep the CMake cache; no option changes. Ninja re-running CMake
   because the build list changed is fine. `tools\dev\build_dbg.cmd` has the PATH but no affinity: start ninja with
   affinity F000 (cores 12-15). Memory: -j 2 from 8 GB free commit held a minute, -j 4 from 12, stop under 4.
5. The SDK (`REXSDK_DIR` = the main folder's `recomp\rexglue-sdk`) is shared: never edit it. If ninja wants more SDK
   sources than the four version-stamped ones (debug_overlay, rexglue main, codegen_command, init_command), stop and
   tell Main.
6. Read the log for `error:`, `FAILED`, `CMake Error` even when the exit code is 0.
7. Copy `svr2011_dbg.exe`, `rexruntime.dll`, `rexgpu-xenos.dll`, `rexffmpeg.dll`, `rexmspack.dll`, `nvngx_dlss.dll`
   (about 180 MB) to `E:\SvR2011 Work\sym\exe_s1`. No game data.
8. `git checkout backstage-cover-log` there, check `git status`, tell Extras and Main.

## First build (abda16cc, exe_s1) against HCTP build 42: comparison runs, 23 Dec

Run by the HCTP test lead, each right after the same script on build 42. Single runs, COM acts differently each time: they show nothing broken, not that every act is the same.

| Run | Result | Notes |
|---|---|---|
| HCTP Parking Lot, mods_b43, normal opponent, no aid (t42_symh_b42 / t42_symh_s1) | PASS | 0 critical in both, no slow updates. Lines only on s1: "free place: fighter 1 ... free", "wall switch: ... attr A9 / FE" (COM rode the bike, player 1 touched a wall; neither happened on 42) |
| The game's own LOCKER ROOM A (t42_syms_b42 / t42_syms_s1) | PASS | 0 critical in both, rule 1D, room and men drawn right. Only s1: "the replay recorder's callbacks queued once a frame (1 skipped)" |

924 "BaseHeap::Alloc" errors in all four logs (known). No SYM room played yet.

## Second build (3fccaf74, exe_s2), 23 Dec 22:51

Adds e45b4f5b (SYM's turning camera: `camera.cpp`, `hctp.h`, `room_data.cpp`; only with `game sym` and a `pivot`). Same folder and way as the first build (script `E:\SvR2011 Work\sym\build_s2.ps1`). Linked, exit 0, 92 steps, no error or FAILED line. Result in `E:\SvR2011 Work\sym\exe_s2` (exe SHA-256 starts 208857472a036af6); exe_s1 kept. Extras' folder put back on backstage-cover-log 6062783f. Not played yet.

First SYM games on exe_s1 (22:13-22:19): sym133 and symworld both started from their menu row, reached the script's end, no crash. Fault seen in symworld: the Corridor's camera inside the block / facing black (HCTP's fixed heading in a ring room) - the reason for this build.

## Third build (65eb461b, exe_s3), 23 Dec 23:32

Adds 29d81fa9 (turning camera may back off to 1500 in rooms with a pivot) and 2e32667c (SYM's own gate scene: camera held, the others wait behind the view, fade at the gate's time; `game sym`, no own `doorcam`). Script `E:\SvR2011 Work\sym\build_s3.ps1` (waits for 12 GB, a game was open). Linked, exit 0, 92 steps, no error or FAILED line. Result in `E:\SvR2011 Work\sym\exe_s3` (exe SHA-256 starts 16b70ca91e5a305d). Extras' folder put back. Not played yet.

Played on exe_s2 before it: Corridor lap - camera goes round with the men, never inside the block, no jump, stick 'up' stays up the picture; fault: men more than about 170 apart, camera stops at 450 and loses both. Gate trip - no crash, camera right after the gate; fault: HCTP's door shot at the exit (half black at the Locker Room's gate, other man in the shot at the Corridor's).

Main, for later: HCTP build 43 (da036264) changes the same doorscene.cpp (waiting men not drawn, HeldBack; carried weapons hidden). After 43 is judged and merged, that can replace placing SYM's waiting men behind the camera. Main's rule for the night after this build: no new code unless a room crashes.

## Fourth build (9e02d504, exe_s4), 24 Dec 04:04

For the user's 13 points of 24 Dec (`user_feedback_1223.md`): SYM's own match camera (`camera.cpp`, `sym_camera.*`), stairs and climb placement (`world.cpp`, `wallclimb.cpp`), solid furniture, objects set off only by a whip / throw / strike, glass panes, 2011's table motions (`port/src/sym/*`), weapons back at their places at a gate return with Main's ceiling (nothing remade over 40 of 72 weapon objects), and main's d251d1a8 (windowed mode never bigger than the screen; the "Press Y off screen" cause). Joint syntax check of 39 files before it. Script `build_s4.ps1`, Extras' folder on Main's word. Linked, exit 0, 97 steps, no error or FAILED line. Result `E:\SvR2011 Work\sym\exe_s4` (exe SHA-256 starts 38fb784ea9094a3b). Folder put back. Not played yet; needs the sets in `mods_4`. HCTP's light change de6a0dd8 is not in it (withdrawn on HCTP's side: take light.cpp as at e7d68195 at the merge).

## Fifth build (6a309611, exe_s5), 24 Dec 07:02

After the user played the fourth (05:51; words and pictures in `user_feedback_1223.md`): pause during a gate passage, SYM's moving gate cameras and the match camera's restart at an arrival, arriving and climbing men at hip height, HCTP's `light.cpp` taken whole at c02daad3 (the user's choice on HCTP's side), `match_types.cpp` as on hctp-full-fix (TWO ON TWO rows, 6-MAN repair, room name), guards on the game's two weapon lists, the table-break test switch `SVR2011_TEST_SYM_BREAK`. Joint syntax check of 41 room files + match_types + free_cam. Script `build_s5.ps1` (waits for Port Control's frozen.txt to be empty, then 12 GB). Linked, exit 0, 99 steps, no error or FAILED line; `frame_rate.cpp` compiled clean. Result `E:\SvR2011 Work\sym\exe_s5`, exe SHA-256 045e014b9668b5bb7a99f41632739264856ee367dc690bff53d3da026de19f6c. Folder put back. Not played. Needs newly converted sets for the gate cameras (`doorpath`, `behind`), the right-leg fix and the `h` marks. Not in: HCTP's 7f74b3a5 (A closing the pause menu also opens a door).

Fourth build, played by the user 05:51-05:57 from `play4`: poses, the camera on entering a room and the panes in 128 still wrong; new: pause during a passage. A hidden menu check before it ran without a crash. The `glass` lines were taken out of `play4`'s three worlds at 06:06 (3da760f6).

## Sixth build (8231d32c, exe_s6), 24 Dec 09:35

After the user played the fifth (07:33-07:51; nine faults, `user_feedback_1223.md`): cars (a thrown man flies on and lands where his body is, the chain, the broken state held, broken cars' own collision), lockers' doors, the train's doors / sides / prompt, papers blown by cars, the cart back at its place, a room's weapons no longer staying in the next room. Times Square cars not solid: no cause found, a log line only. Outside `port/src/sym`: `hctp/fall.cpp`, `wallclimb.cpp`, `world.cpp` (diffs sent to the HCTP coordinator: `sym-build6-core-diffs.patch` in the shared notes folder). Script `build_s6.ps1` (frozen.txt empty a minute, cmake refresh, a dry run, 12 GB). Linked, exit 0, 220 steps, no error or FAILED line. Result `E:\SvR2011 Work\sym\exe_s6`, exe SHA-256 479fd06f55ab9588090c19e56d0402989800fa29659b8303a911621826d36b6c. Folder put back. Not played.

The dry run did not do its job: `ninja -n` only showed CMake re-running, so the SDK count was 0 and the build went on unchecked. Read from the log afterwards: only the four stamped SDK sources compiled in the shared folders; four more SDK sources compiled into the game's own object folder (left by another chat's build there). Next time: run the dry run twice and read the second (its output is UTF-16 when redirected with `*>`).

Fifth build, hidden: the whip into the cart in 128 (the move of the user's pictures) with the legs right in 18 pictures, aid only. The stairs and pause tests did not run (slow disk, memory beside a compile).

## Seventh build (d3803657, exe_s7), 24 Dec 11:16

After the hidden blocks 1 and 2 on the sixth build (rows in `port/docs/sym_modding/90_testing.md`): FAIL - a man thrown by an exploding car lies in the air behind the next car for about 10 s and that car takes no dent; the CPU man shut in the train is pushed out through its closed side. Right with aids: train doors and prompt, the train's side, a car from the front in Times Square, papers on the ground, first throw into a car, weapons of the room just left at the first entry, the stairs into 128. In this build: `hctp/fall.cpp` (a lying man put back up five updates running switches to the game's fall; men aboard the moving train left out), `hctp/wallclimb.cpp` (test aid `SVR2011_TEST_SYM_HURT` only), `sym/gimmicks.cpp` (the car under a thrown man takes damage), `sym/train.cpp` (a man inside rides along), `sym/boiler.cpp` (helper for falling off an edge). Core diffs: `sym-build7-core-diffs.patch` in the shared notes folder. Script `build_s7.ps1`. Linked, exit 0, 93 steps, no error or FAILED line. Result `E:\SvR2011 Work\sym\exe_s7`, exe SHA-256 695e6e529cf69fe63d5d5e81eaaf40795ad237ecde1fe75cab7c0cfbfc58e837. Folder put back. Not played.

Dry run: `ninja -n` in that folder never shows the plan, also run twice - a dry run does not regenerate, so it only lists "Re-running CMake". Next time: `ninja build.ninja` first (regenerates, compiles nothing), then `ninja -n`. SDK compiles were read from the real log each time (the four stamped sources, plus rex_app.cpp in the game's own folder).

## Eighth build (76c6af73, exe_s8), 24 Dec 14:58

After the hidden runs on the seventh (rows in `port/docs/sym_modding/90_testing.md`): right with aids - the chain (the thrown man lands on the next car, dents it, no floating), a healthy and a badly hurt man climbing a car by the front, the Corridor's weapons back after a trip to 128; a whole Parking fight and an 88 s Subway fight without aids, nothing wrong seen; hctp-baseline's plain HCTP room match PASS against exe_b42. FAIL - the opponent walked through the standing train's closed wall three times; in the Parking a man thrown by an explosion came down where he had started. Cause of the first: in SYM's own code a push moved the man's recorded position but not his walk, so a man who keeps walking at something creeps through it (traffic cars, train wall and ride, shutter, posts, furniture). In this build: `sym/sym_rooms.cpp`, `sym.h`, `train.cpp` (8ac62ed5, the push), `sym/gimmicks.cpp` (e0708341, the landing), `hctp/world.cpp` (887108ca, `parked:` log notes, identical to hctp-full-fix's b5e3b066; log only). Script `build_s8.ps1` (start at 8 GB with -j 2, Main's word). Linked, exit 0, 220 steps, no error or FAILED line; SDK: the eight known sources. Result `E:\SvR2011 Work\sym\exe_s8`, exe SHA-256 a9cb3ad8321a2b51a79737778998b1a0be4ee47bfc9f93cdfc101e9ed97a5752. Folder put back. Not played.

Dry run, final word: in that folder `ninja -n` never shows the plan, also after `ninja build.ninja`; the build files count as stale on every run. Only the real log can be read.

Also learnt: the shopping cart is taken with Y (not A); exe_s7 and later stand on HCTP's build-42 controls (doors on Y, walls climbed by walking into them; HCTP 44 changes both).

## Ninth build: the merged branch (sym-merge-hctp a47d0763, exe_s9), 24 Dec 18:19

The first exe with HCTP's and SYM's code together, a test build at Main's word (the user wants all of SYM in 2.3.0; SYM rides behind HCTP). sym-code's merge in its own worktree `.claude/worktrees/sym-merge-hctp`: HCTP's tip bf915a8b (with b7dec513 and the heap 40 fix cf0e7904) with SYM on top; `src/sym/replay_table.cpp` dropped (HCTP's `hctp/replay_table.cpp` is the one); sym-effects' a6765afd in. Joint syntax check of 54 files. Controls are HCTP's: doors on A, climbing at a run (SYM's program climbs at a run only too). Since exe_s8 also: the Station's train floor (e0f881a2), men inside the train with their pad stopped unless the doors are open, the Stock Room's alarm only with the shutter open, brake lights as added light, fixed camera areas, small steps. Not in: HCTP's f3db3b5d (heap peak aid), 71c06df0 (16 backstage rows; this exe has 8 and drops the rest silently).

Not identical to HCTP's files: `hctp/light.cpp` (3 lines: SYM's light on the men, the alarm light). Shared code that also runs for HCTP rooms: `room_data.cpp` (reading), `doorscene.cpp` (a gate's camera choice, the `behind` list), `world.cpp` (`h` spawns). `match_types.cpp`, `ring_rules.cpp`, `free_cam.cpp` identical.

Script `build_s9.ps1` (start at 10 GB free, stop under 8). Linked, exit 0, 230 steps, no error or FAILED line; `frame_rate.cpp` clean; SDK: the eight known sources. Result `E:\SvR2011 Work\sym\exe_s9`, exe SHA-256 e3bafb356447d57d75e79f55a81ae597262beb20c8482938e41cb90605a5c451. Folder put back. Not played. Test set `mods_9t` (Station's platform wall fixed, the row marks type=backstage / row= / hctp= / needs=2.3.0, cameras, brake lights, old weapons): 0 differences from the disc in floors, steps and walls (`geometry_check.py`).

On exe_s8 before it (17:07-17:27): two real matches without an aid right to the menu (Times Square 2 min 25 s, Subway 1 min 25 s, both K.O. losses); the train's wall holds from outside; an opponent held at a car's side. FAIL: men sink into the Station's platform (our converter had turned its edge wall; every set up to mods_8), a COM man falls through the leaving train's floor, the block heap broken by the replay recorder in a long match.

## Build 10 (exe_s10), 25 Dec 2026

- Commit 6eda4c5b: SYM + HCTP (hctp-full-fix 3c9703bd) + main (hctp-merge-main d593b278). Same port/src as main 529d82a9, which holds SYM since 25 Dec.
- SHA-256 fb188d5ab79fd402d8f2001fcdf412a27e208f1f92cdcb4053a500d9ada6dc5b, `E:\SvR2011 Work\sym\exe_s10`. 462 steps, exit 0, no error line.
- `-ffp-contract=off` seen in build.ninja for src/sym. SDK files compiled: debug_overlay, rexglue main, codegen_command, init_command.
- Frozen by Port Control at step 139 for about 20 minutes: SYM's own converter had taken the one working turn. No converter while a build has the turn.
- New against exe_s9, all unplayed at the time of writing: four-hit weapon fix, SYM's cover and hold rules, lens fix and fixed cameras on GameLens,
  the cart's hit sound, the train's push as SYM's (V19), weapon sounds. Not in: SYM's own meter amounts, the armed walk.
- Last build in Extras' Media folder. Later builds: the shared exe from main, built by HCTP core.
- Needs newly made sets (gate lines mean another lens than in mods_9t). Test games: SVR2011_TEST_BACKSTAGE_MODS=1, SYM_USE=A.
