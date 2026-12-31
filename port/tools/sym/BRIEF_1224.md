# SYM backstage: brief for the chats started 24 Dec 2026

Read this first, then `port/tools/sym/PLAN.md` (sections 1, 9, 12, 13), `port/tools/sym/re/user_feedback_1223.md` (the
user's words, last entry = the 13 points) and the part of `port/docs/HCTP_MODDING.md` / `port/docs/hctp_modding/` that
covers your subject. The user: "We already DID most of the work for these games in HCTP so look at its .md file OR ASK
its chats about what you dont understand 90% it will know and you wont have to do SO MUCH WORK". So: before you
reverse-engineer anything, look how HCTP solved it and ask the HCTP chat that owns it one short question.

## What exists
- SYM = WWE SmackDown! Shut Your Mouth (PS2). Its 14 backstage rooms and 3 worlds are converted and run in the SvR 2011
  PC port as backstage room mods on top of the HCTP core (`port/src/hctp/*`); SYM's own code is in `port/src/sym/*`.
- Worktree (shared by all SYM chats, commit your own files by explicit path, never `git add -A`):
  `D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\.claude\worktrees\sym-backstage-2d5903`, branch
  `claude/sym-backstage-2d5903`. Work data: `E:\SvR2011 Work\sym` (sets `mods_2`, test exe `exe_s3`, the user's play
  folder `play` - never touch `play` while a game runs from it).
- Disc image, read directly with `port/tools/discfs.py`: `D:\Roms\Playstation 2\WWE Games\WWE SmackDown! Shut Your
  Mouth.iso`; ELF with symbols, `E:\SvR2011 Work\sym\syms.txt`.
- Findings so far: `port/tools/sym/re/*.md`, `port/docs/SYM_MODDING.md`, `port/docs/sym_modding/*.md`
  (`90_testing.md` = what was played, open faults). Small core edits by SYM are listed in `re/core_edits.md`: every one
  is inactive without a `game sym` line in the room's `hctp.txt`. Keep it so and add yours to that list.

## Rules (the user's, Main's)
- Match the original game (SYM) wherever it is known; never ask the user whether to differ; additions only when the
  user asks in their own words. Say "potential" for anything not shown in a played test; a test with an aid is not
  "played".
- Nothing from a game disc into the git repo. No push, no merge into main. Never edit the shared SDK,
  `port/generated` or `main`. HCTP recomp on GitHub is GPL-3.0: ideas only.
- No downloads or installs without the user's OK. Nothing is launched on the user's screen.
- You start NO build and NO test game. Builds: SYM Main asks Main for a turn and makes one build for all chats.
  Test games: sym-rooms runs them in hctp-baseline's slot; give sym-rooms what to test and which log line or picture
  proves it. Write code so that it passes a compiler syntax check, and say "written, not built".
- Converters and other heavy tools: one at a time, at least 6 GB free commit, no game running. D: is a slow disk.
- Two chats never edit the same source file. Files are assigned below; if you need a change in somebody else's file,
  ask its owner in one message with the exact lines.
- Reports: short, plain English: what works, what does not, what is next. Report to SYM Main at each milestone; one
  short question when blocked, going on with what does not depend on it. Each chat adds its findings to its section
  file for the Mod Maker document (`port/docs/sym_modding/`).

## Who has what (numbers = the user's 13 points)
| chat | points | files it may edit |
|---|---|---|
| sym-camera | 1 (far view shows the void: mirror SYM's cameras), camera half of 2 (stairs) | `port/src/hctp/camera.cpp`, new `port/src/sym/sym_camera.*`, `sym_modding/50_camera.md` |
| sym-anims | leg half of 2 (legs break on stairs), 9 (climbing ends in a fall: placement) | `port/src/hctp/wallclimb.cpp`, `fall.cpp`, new `port/src/sym/sym_anims.*`, `sym_modding/60_anims.md` |
| sym-weapons | 5 (kendo stick: grip and animations), 10 (weapons 2011 already has stay 2011's, e.g. tables), 11 (weapons HCTP already ported: use HCTP's, one combined mod) | weapon tables and tools under `port/tools/sym/` named `sym_weapon*`, new `port/src/sym/sym_weapons.*`, `sym_modding/70_weapons.md` |
| sym-effects | 3 and 8 (very shiny shading in Outside Corridor, Boiler Room, Stock Room), 7 (Boiler Room floor cage missing, looks like transparency), 12 (glass effect broken in Outside Corridor), effects 3/100-3/103 missing | new `port/src/sym/sym_effects.*`, `port/src/sym/snow.cpp`, effect and light parts of the converter (agree each converter edit with sym-rooms), `sym_modding/80_effects.md` |
| sym-code (exists) | 4 (VIP Room furniture solid), 6 (running into an object must not trigger its hurt reaction, only a whip does), 13 ("Press Y" text off screen), weapon by a gate lost, pose after a gate | the rest of `port/src/sym/*`, `doorscene.cpp`, `interact.cpp`, `world.cpp`, `hctp.h`, `room_data.cpp` (others ask it for lines there) |
| sym-rooms (exists) | converter, sets, packages, all test games, the table | `port/tools/sym/*.py`, `*.ps1`, `sym_modding/20_rooms.md`, `90_testing.md` |
| sym-rules (exists) | questions about SYM's program and disc data | `port/tools/sym/re/*` |
| sym-audio (exists) | music and sound | its tools, `sym_modding/40_audio.md` |

HCTP chats to ask (short questions only; they do not work for SYM): svr-fighter local_c0fa86e3-26e7-4352-afd4-852966101f90
(core, moves, camera, stairs, climbing), hctp-weapons local_1dd1e7d9-bd90-4fb4-9b87-e487caa0d162, hctp-effects
local_1c521fe3-fda0-444e-8bca-86e1f3fe2444, hctp-doors local_a5bd1415-8487-492c-9918-5a1f9ec323e6, hctp-rules
local_d82e94bd-5701-4008-b66e-d3af66767e62, hctp-audio local_4c16f5f1-96cc-4a70-8418-ca7f6a6ffaee, hctp-baseline
local_815a7b2e-8b51-4c4f-ae8b-4c043375d0e5 (test kit). SYM chats: SYM Main local_148bde4e-3d3b-491f-b88d-ae00ea88cc89,
sym-rooms local_81a441aa-04fa-48f3-b3aa-640039910579, sym-code local_9320d5c8-7866-4df5-b7b5-3be60500880b, sym-rules
local_4a368b3d-3da8-4c44-8552-bb37ae40a4be, sym-audio local_101a7851-c395-4c7c-8fc5-d523b39f6056.

## The goal since 24 Dec 16:20: all of SYM goes into release 2.3.0

The user: "Well i want it all to go in, so you best get working." So every chat works towards a release, not a test folder:
1. Every fault the user listed (three lists in `re/user_feedback_1223.md`) fixed and shown in a played game.
2. SYM's branch merged with HCTP's (`hctp-full-fix`, its newest builds: doors on A, climbing at a run, HeldBack door scene, its weapon fix) and played after the merge. SYM reaches main only through that merge; Main decides when.
3. SYM delivered the way HCTP is delivered in 2.3.0 (packages that carry their weapons; the Backstage menu's eight rows shared with HCTP; nothing from a disc in the repo or the release zip unless Main says how HCTP does it).
4. The Mod Maker document and key table true to the code.
Report what blocks a release first, polish second. Rules above still hold (no builds or games of your own, match SYM, say "potential" until played).

**The user, 24 Dec evening, to Main: "Keep going getting it all in, im in no rush".** So the whole list goes into 2.3.0, the
hardly noticeable part too; nothing is dropped. Get things right rather than fast: check a test's path before it costs a
game, collect fixes into fuller builds, and do not press the user or other chats for memory while the user plays - a
row that cannot start simply waits.
