# HCTP backstage: baseline of every room and world (17 Dec 2026)

What each HCTP room does in the game today, measured with the test kit in `port/tools/hctp/test/`. Nothing in the game or
the converter was changed. [C] = seen in a shot, a log line or logged positions; [L] = likely; [G] = guess.

## How it was measured

- Mods: `sh port/tools/hctp/test/build_mods.sh` (all nine from `WWE SmackDown! Here Comes the Pain.iso`, 15-50 s each,
  all exit 0) -> `E:\SvR2011 Work\hctp\mods\<item>`.
- Game: `svr2011_dbg.exe` of `hctp-full-fix` built 17 Dec 09:41 (HEAD then 97d26886), copied with its DLLs to
  `E:\SvR2011 Work\hctp\exe_base`. The build folder has no `rexffmpeg.dll`: `rexruntime.dll` needs it, and without it the
  game hangs before its log starts (hidden "DLL not found" box). The copy has the one from the main checkout's
  `out\build\SourceRelease` (12 Nov) from 09:59; the coordinator replaced both LGPL DLLs with the SDK's 17 Dec copies at
  10:02, before every baseline run (10:21 on). room.ps1 now refuses to start without them.
- Runs: `port/tools/hctp/test/baseline.ps1` = for each room `room.ps1 -Mode walk` (160 s; person 1 on the
  scripted pad walks 8 ways into the walls and along them; person 2, a CPU, pinned by `-Park auto`; a state dump
  every 6 match frames, a shot every 10 s) and `-Mode ai` (a 3-minute CPU-vs-CPU match, a dump every 60 frames, a shot
  every 15 s); the worlds: CPU-vs-CPU with `SVR2011_TEST_HCTP_ROOF=tour` (the game takes a door every 6 s), 150 s.
  Then `watch.py` and `sheet.py` on each. Runs, sheets and logs: `E:\SvR2011 Work\hctp\runs\b_<item>_<walk|ai|door>`.
  Offline pictures: `view.py` -> `E:\SvR2011 Work\hctp\view` (not committed).
- Folder: these baseline runs used a third game folder (`runs\svrtest\gamehctp`, now deleted) because
  `game2\svr2011_dbg.exe` was locked at 09:45 ("being used by another process"). The kit now runs in game2 only
  (`--slot 2`), cores 8-15, with game2's toml given a top-level `online_server` on the dead local address.
- Limits of the measuring, read before trusting a number:
  - Frame rate: the state dumps cost frames. Room 30 idle with a dump every 300 frames: 58-60 fps; with one every 6:
    ~47. The walk runs' fps below are therefore low by ~10; the AI runs (a dump every 60) are the better figure, and
    even those may be 1-3 low [L].
  - In walk runs person 2 is pinned with `SVR2011_TEST_HCTP_PARK1` at y 0: he still runs his AI between frames, so
    his own positions jump about (teleports, "falls", climbs to y -30). Only person 1 (EDGE) is judged in walk runs.
    An idle second wrestler isn't possible yet: test_match's `ports=0,1` left him a CPU (the select screen's CPU pick
    keeps its AI flag, slot +4).
  - `watch.py` judges positions against the room HMD (1004). It has no yaw, motion frame or touched attribute (the
    dumps don't have them), so turned animations can only be seen in shots. Shots are every 10-15 s: short events
    (a fall, a door) are seen in the positions, rarely in a picture.
  - In the worlds the current room comes from the log's "now in room" lines matched to the dump files' times; the
    no-floor flags there are not trusted (see the worlds).
  - --boot (straight into the match) stopped at "fast start: gave up skipping" with this save; runs go through the
    menus (`route match`) instead, ~70 s per run.

## The kit (port/tools/hctp/test)

```
sh  port/tools/hctp/test/build_mods.sh [hctp30 ... hctpworld hctpfountain]     # mods from the disc -> E:\SvR2011 Work\hctp\mods
powershell -File port/tools/hctp/test/room.ps1 -Room hctp32 -Mode walk -Park auto -Secs 160   # one room, hidden, muted
py  port/tools/hctp/test/watch.py "E:\SvR2011 Work\hctp\runs\<run>" [--only 0]          # faults from the positions
py  port/tools/hctp/test/sheet.py "E:\SvR2011 Work\hctp\runs\<run>"                     # contact sheet of the shots
py  port/tools/hctp/test/view.py hctp32 [--views top,collision,c0..c3] [--eye x,y,z,tx,ty,tz]  # offline pictures
py  port/tools/hctp/test/objects.py 32 [--md | --compact]                                 # HCTP's lists vs the mod
py  port/tools/hctp/test/compare.py --base b_hctp30_ai <new run> [--only 0]          # a build against this baseline
py  port/tools/hctp/test/objtest.py port/tools/hctp/test/tests/room30.txt [--only <test>] [--dry]   # one test per object
powershell -File port/tools/hctp/test/baseline.ps1                                        # this whole baseline (~70 min)
```

`room.ps1` modes: walk (scripted 8-way wall walk), ai (CPU vs CPU), idle, door (walk + ROOF=tour), script (-Script
<steps file>, script_input.h steps). Options: -Start "x,z,deg[,y];..." (the manifest's start=), -Park x,z | auto,
-Env "NAME=v;...", -StateEvery n (frames between dumps), -ShotEvery s, -P1/-P2, -Exe, -Name. It takes
`E:\SvR2011 Work\hctp\GAME.lock`, runs the main checkout's svrtest.ps1 with the exe copy in `exe_base`, stops its
game by PID, moves the run to `E:\SvR2011 Work\hctp\runs\<name>` and prints: match started, fps, crash, the hctp:
lines, the shots; `summary.json` in the run.

watch.py reads the core's per-update fighter log (core step 2, ulog.py / uwatch.py: falls with no cause, walls,
frozen acts, climb facing, mid-air, ending in a prop) when the run has it; these baseline numbers come from the state
dumps. Raw shots of the baseline runs are deleted; their sheets, logs, summaries and dumps stay.
What a better per-frame log needs (written before the core's log; watch.py's dump checks): each wrestler's yaw (+276 isn't kept
by the backstage walk - the body's), the motion frame, the touched attribute (+455) and triangle index, on-ground /
airborne / lying, who knocked him down, the current room of a world; written every frame to one file without the
frame cost of a JSON dump (the dumps take 60 fps to ~47 at one per 6 frames).

## Results at a glance

| item | loads | match runs, no crash | fps AI (median / min of 5 s) | worst frame | walk faults (EDGE) | AI-match faults |
|---|---|---|---|---|---|---|
| hctp30 Back Entrance | yes | yes / yes | 54.3 / 41.9 | 1277 ms | 5 drops off ledges into 285 | 1 of 3 runs: both stuck in the knocked-over boxes for 160 s |
| hctp31 Parking Lot | yes | yes / yes | 55.3 / 50.2 | 539 ms | none flagged | none flagged |
| hctp32 Training Room | yes | yes / yes | 51.6 / 48.5 | 971 ms | walked through the breakable wall (intact) twice | 2 x through the TV stand in a move; 6 s held in 6150 |
| hctp33 Times Square | yes | yes / yes | 53.8 / 49.2 | 487 ms | through a shop window / wall; left 60 up after the pole | 5 s held in 5038 |
| hctp34 Outside the Arena | yes | yes / yes | 53.8 / 48.4 | 645 ms | none flagged | none |
| hctp35 Fountain Square | yes | yes / yes | 53.7 / 51.0 | 237 ms | walks into the fountain basin (43 samples) | none of note |
| hctp36 Fountain Square (dry) | yes | yes / yes | 56.8 / 56.0 | 188 ms | walks into the fountain basin (63 samples) | none of note |
| hctpworld (30-34) | yes | yes | 53.6 / 49.4 | 688 ms | - | every door works (forced); camera in the floor after one |
| hctpfountain (35,31,30,32) | yes | yes | 48.8 / 41.8 | 871 ms | - | every door works (forced) |

No run crashed, every match reached its 150-180 s quit. Every room shows the right room in the right row (log
"match types: backstage area '<row>'").

## What fails most

1. **Particles and effects: none of HCTP's emitters is ported** - 139 emitter placements over the seven rooms (room 30:
   5, 31: 19, 32: 15, 33: 45, 34: 11, 35: 21, 36: 23; types 0-63), only room 30's two steam valves have a stand-in
   (moved models). [C objects.py]
2. **Walking through solid things**: the breakable wall (32), a shop window and the wall beside it (33), the fountain
   basins (35, 36), the TV stand during a move (32). Rooms 30, 31, 34 held every wall in the walk.
3. **Room 35 is broken to look at**: long dark bars and cyan / green streaks across the square in every shot, and the
   single-room camera never finds the wrestlers.
4. **Objects shown wrong**: the breakable wall's pieces all shown at once and hanging in the air (32); Times
   Square's street light layer solid green in the world build (33); a bright mint fence (36); black skies and a black
   void past the ground's edge (34, 35, 36).
5. **Stuck**: room 30's AI match once locked both wrestlers into the fallen cardboard stack for the rest of the match.
6. **Frame rate** below 60 in every AI match (52-57) with 0.2-1.3 s hitches in every run [L: partly the dumps].
7. **Not converted**: HCTP class 49 switch lamps (30), 94 GmCharAction (every room), 3 weapon-hit events (32-34),
   7 the extinguisher control (34, 2011's own extinguisher stands in), 26 the flood observer (35, 36); weapon spots
   with nothing: 31 id 35 (130,0,-448), 34 ids 10 (155,-2,-454) and 52 (105,0,-364; 75,-2,-434), 35 id 10 (335,0,-608).

## Ten worst faults

| # | room | fault | how to see it again |
|---|---|---|---|
| 1 | 30 | Both wrestlers stuck at the knocked-over cardboard stack 202_1 (at ~(158,-450)): from 5 s to the end (160 s) EDGE held motion 800 and KANE walked (20500) in place, never moved (watch: frozen 160 s, both). It fell at 4 s ("202_1 knocked over", 14 triangles out). 1 of 3 AI runs (10:15 run; the shots were overwritten by the baseline run of the same name; b_hctp30_ai and b_hctp30_ai2 didn't lock). [C shots + positions; cause G: an AI / grapple stall at the fallen boxes, not collision - its triangles were out] | `room.ps1 -Room hctp30 -Mode ai -Secs 180 -ShotEvery 15 -StateEvery 60` (repeat; AI is random) |
| 2 | 35 | Long dark bars and cyan / green streaks cross the square in every shot (single room and the fountain world, shots 45-51 s, 111-114 s) [C]. Cause [L]: meshes with vertices far off (lamp posts and the light-motion layers - the offline view of the same meshes shows lamp posts and glows in place, so the stretch is in the game's drawing: skinned / node vertices or the >400-mesh stage path) | `room.ps1 -Room hctp35 -Mode walk -Park auto`, any shot; `view.py hctp35` for the same place offline |
| 3 | 35 | The match camera never shows the wrestlers in the single room: 15 of 16 walk shots show an empty part of the square while EDGE walks x 83..240 z -499..-389 [C]. Cause [L]: the camera target clamps to the stock backstage (~x 325 / the parking box), room 35's box is centred (235,-551) half 248 x 165 | same run, `sheet.png` |
| 4 | 32 | The breakable wall 430_9 shows all its stages at once: the whole wall missing / see-through and its broken pieces, the falling piece and the cracked copy hanging in the air round the sandbag (shots 70-120 s) [C]; EDGE walked through it while intact at (157.5,-411.5), HMD tri 79 (t 6.6 s and 114.8 s) [C positions]. Cause [L]: converter places models 1288, 1289, 1318, 1354 at rest; hctp_room hides only some | `room.ps1 -Room hctp32 -Mode walk -Park auto`, shots 070000-120000; `watch.py ... --only 0` |
| 5 | 35, 36 | Walking into the fountain basin 706_4 (box x 90..128 z -514..-469, rim top -11) - 43 samples in 35, 63 in 36, at walking pace (no act) [C positions; shots show him standing in the basin]. Cause [L]: the basin collision 2017 is an area box (h2017) not solid walls, or its triangles face inward | `room.ps1 -Room hctp36 -Mode walk -Park auto`, t 36-38 s at (125,-500) |
| 6 | 33 | Walked through the shop window 550_15 and the room wall beside it at (197,-621) (HMD tris 2 and 162, t 127.3-127.6 s) [C positions] | `room.ps1 -Room hctp33 -Mode walk -Park auto`; `watch.py ... --only 0` |
| 7 | 33 | After the pole climb (act 12669) EDGE is left 61 up beside the pole at (149,-588) with no floor, walks off and drops 60 to the street into 285 (t 91.9-93.3 s) [C positions]. HCTP has a jump-off act for the pole [L: the stick away doesn't trigger it, or the act ends without the jump] | same run, t 92 s |
| 8 | worlds | After a door the camera sits in the floor: hctpworld shots 33 s and 39 s are filled with floor texture [C]; the door's camera hold / SnapMatchCamera [L] | `room.ps1 -Room hctpworld -Mode ai -Secs 150 -ShotEvery 3 -StateEvery 30 -Env "SVR2011_TEST_HCTP_ROOF=tour"` |
| 9 | 33 (world) | Times Square's street covered in solid green light layer in the world build (hctpworld shots 66-69 s, 117-123 s); faint in the single room [C]. 2011 draws the HCTP 'a' layers (quarter alpha) too strong in the world's stage [L] | same as 8 |
| 10 | 30 | Five drops off the cage top / crate tops (20-30 down) end in motion 285 with nobody near (t 36.9, 55.7, 59.6, 76.6, 107.7 s) [C positions]. HCTP lets a lone wrestler fall in his own act (re_hctp_rules 3.4) - the fall is right, 285 on landing may be one of the "random falls" [L; what 285 is in 2011 is not read] | `room.ps1 -Room hctp30 -Mode walk -Park auto`, `watch.py ... --only 0` |

Also: room 34 black sky + black void past the ground's front edge in 12 of 16 walk shots; room 36 a bright mint fence
in the foreground in every shot; room 32's EXIT doorway opens onto black.

## Per room

Each fault: what, where, how to see it again (`<cmd>` = `port/tools/hctp/test/room.ps1 -Room <item>` with the mode
named; positions are 2011 units, y down; times from the match's start).

### Room 30 - Back Entrance (hctp30)

| fault | seen | how |
|---|---|---|
| Both stuck at the fallen cardboard stack 202_1, frozen 160 s (see top 10 #1) | 1 of 3 AI runs [C] | `-Mode ai`, shot 15 s |
| Drops off the cage top / crate tops into 285 (top 10 #10) | 5 x in 160 s [C] | `-Mode walk -Park auto`, t 36.9 s at (172.7,-476.3) |
| KANE pushed out through the room's front wall (HMD tri 39, z -412) during a move (3283 -> 840) at (95,-411), back in a second later (t 120-121 s) | [C positions, 1 s apart] | `-Mode ai` (b_hctp30_ai2) |
| EDGE fell 30 off the cage roof's front edge into motion 56 (t 18 s, (114,-448)) - HCTP nudges wrestlers off that edge too (re_hctp_rules 3.4) | [C positions; L right] | `-Mode ai` (b_hctp30_ai2) |
| Climbs work: cage side (161,-479.7) 12503 x 4, crate stack (246,-476) 12541 [C log] | - | walk run log "climbs (motion ...)" |
| A press into the cage at (235,-483) and (147.5,-438) found "no spot in range" [C log] - places HCTP climbs (0xDF walls) without a T22 spot | [C] | walk / ai log |
| Cage panel torn down by the CPU (12507 x 11 -> tear), stack knocked over, cart cycle, valves: work [C log] | - | ai / world logs |
| A black slab with white specks in the foreground right of every shot (a flight case right at the camera) [C]; the offline view has dark flight cases there, so [L] near-camera, not a fault | | any shot |
| Not converted: switch lamps 217 (class 49), roof climb-out collisions 221/222 (class 88, starts off: hctp_room's 12506 step-in covers part), GmCharAction 580 | [C objects.py] | |
| fps: 54.3 / 52.5 in two AI runs, 47.6 walk (dumps); idle check 58-60 | | |

### Room 31 - Parking Lot (hctp31)

| fault | seen | how |
|---|---|---|
| No wall or prop crossed, no fall, nobody stuck in 160 s walk + 3 min AI | [C positions] | `-Mode walk -Park auto`, `-Mode ai` |
| Cars, forklift, drums, trailer, cones shown and in place (shots match the offline top view) | [C] | `sheet.png`, `view.py hctp31` |
| 19 particle emitters not ported | [C objects.py] | |
| Weapon spot 35 at (130,0,-448) has no weapon | [C objects.py] | `objects.py 31 --md` |
| fps 55.3 AI | | |

### Room 32 - Training Room (hctp32)

| fault | seen | how |
|---|---|---|
| Breakable wall 430_9: all stages drawn at once, pieces in the air; walked through while intact (top 10 #4) | [C] | `-Mode walk -Park auto` |
| Through the TV stand 435_10 (tris 83, 90) during a move pair (11063 -> 3379), both wrestlers, t 74 s | [C positions; L the move's placement] | `-Mode ai`, `watch.py` t 74 |
| Both held motion 6150 for 6 s at (130-143,-425..-434), t 7-14 s | [C positions; G a long move] | `-Mode ai` |
| Locker shut-in 400_1 and climb-out, wall crack and break by the AI: work [C log] | - | ai log |
| The EXIT doorway (gate 203's door) opens onto black | [C shots 80-110 s] | walk run |
| 15 emitters not ported; 469 weapon-hit event and 580 not converted | [C objects.py] | |
| fps 51.6 AI (lowest single room) | | |

### Room 33 - Times Square (hctp33)

| fault | seen | how |
|---|---|---|
| Through shop window 550_15 and the wall at (197,-621) (top 10 #6) | [C positions] | `-Mode walk -Park auto` |
| Left 60 up after the pole climb, drops to the street (top 10 #7) | [C positions] | same |
| Faint green light layer patches on the street (single room) | [C shots] | walk sheet |
| Helicopter, ladder, taxis, barriers, signs present and moving | [C shots 30-160 s] | walk sheet |
| 45 emitters not ported (the most of any room); 544 weapon-hit, 580 not converted | [C objects.py] | |
| fps 53.8 AI | | |

### Room 34 - Outside the Arena (hctp34)

| fault | seen | how |
|---|---|---|
| Black sky, and a black band at the bottom of 12 of 16 walk shots: the ground ends in front of the camera | [C] | `-Mode walk -Park auto` sheet |
| No wall crossed, no fall | [C positions] | |
| HCTP places no props here (faithful); weapon spots 10 and 52 (x2) have nothing; the extinguisher control 610 (class 7) is not converted (2011's extinguisher stands in) | [C objects.py] | |
| fps 53.8 AI | | |

### Room 35 - Fountain Square (hctp35)

| fault | seen | how |
|---|---|---|
| Dark bars and colour streaks across the square (top 10 #2) | [C every shot] | `-Mode walk -Park auto` |
| Camera never on the wrestlers (top 10 #3) | [C 15/16 shots] | same |
| Walks into fountain basin 706_4 (top 10 #5) | [C positions] | same, t 69-72 s |
| Black sky, black void past the ground's front edge | [C] | |
| Ground of the plaza at y -3.5 has holes in its floor triangles (5 no-floor flags 3-4 up) | [C positions; L small gaps] | `-Mode ai` |
| Not converted: flood observer 702 (no flood in HCTP either - dead), 704 / 708 (dead data), 580 | [C objects.py + re_hctp_rules] | |
| 21 emitters not ported (the fountains' water types 0-7 among them) | [C objects.py] | |

### Room 36 - Fountain Square, dry (hctp36)

| fault | seen | how |
|---|---|---|
| Walks into fountain basin 706_4 (63 samples) | [C positions + shots 10, 50 s] | `-Mode walk -Park auto` |
| A bright mint / cyan fence in the foreground of every shot | [C] | walk sheet |
| Cyan light shafts across the square (fewer than 35) | [C] | walk sheet |
| Camera follows (unlike 35) but from very high and far | [C] | |
| 23 emitters not ported; flood observer 709 not converted | [C objects.py] | |
| fps 56.8 AI (the best) | | |

### hctpworld (30, 31, 32, 33, 34) - doors

Each door once or more, forced by `ROOF=tour` [C log "door A (room) -> door B (room)"]: 202->203, 203->202,
204->205, 205->204, 206->207, 207->206, 209->210, 210->209. The CPU walked into 206 by itself once ("fighter 1 goes
through door 206 (act 12919)", through after 157 of the act's 155 frames, faded). Gate 201 (to the arena) has no room
here (by design).

| fault | seen | how |
|---|---|---|
| Camera in the floor after a door (shots 33, 39 s) | [C] | `-Mode ai -Secs 150 -ShotEvery 3 -StateEvery 30 -Env "SVR2011_TEST_HCTP_ROOF=tour"` |
| Times Square solid green street (shots 66-69, 117-123 s) | [C] | same |
| No door leaf opens, no HCTP door scene - the exit act plays with the match camera (known) | [C shots] | same |
| watch.py: 6 "no floor 30 up" at room 30's upper walkway (238,-530) at t 30 / 84 s - not trusted: the room detection by file time may be off by a door | [G] | same |

### hctpfountain (35, 31, 30, 32) - doors

Doors forced: 208->206, 206->208, 205->204, 204->205, 202->203, 203->202 [C log]; two by the CPU itself (205 act 12902,
202 act 12900). The dark bars of room 35 are in the world too (shots 45-51 s, 111-114 s); here the camera does follow
the wrestlers in room 35 (shots 3-6 s). fps 48.8 median - the lowest run (room 35's 225 meshes in the stage) [L].

## The data side: every room's objects against HCTP's lists

From `objects.py <room> --compact` (full rows: `--md`). "converted to" names the hctp.txt prop line(s) carrying the
HCTP tag, a weapon, or why not. Whether a converted object shows right is in the room tables above (the shots see only
what the match camera sees: for objects outside it, `view.py <item>` shows the converted model in place offline).

#### Room 30: HCTP's lists against the mod (`py objects.py 30 --md` for every row)

- Stage models (stg_0030 *.yobj < 1000, 50001 flags): 14 of 14 converted; left out: none
- 50000 points: 2 weapon spots (8: weapon model 63; 9: weapon model 63); 3 gates (201, 202, 204: doors in the worlds only)
- 50101 prop models: 13 of 20 placed at rest; not placed: 1237, 1240, 1244, 1245, 1246, 1263, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 32 | emitter  | 1 | 120 -45 -538 | particle 32: stand-in steam32_0 (5 moved models) |
| 34 | emitter  | 1 | 234 -13 -495 | particle 34: stand-in steam34_0 (5 moved models) |
| 63 | emitter  | 3 | 170 -0 -440; 160 -0 -440; 150 -0 -440 | NOT PORTED (HCTP particle emitter) |
| 201 | 44 CGmShutter | 1 | 195 -14 -501 | 201_0 shutter |
| 202 | 89 gmAttackObjAndWeapon | 1 | 145 -0 -425 | 202_1 stack |
| 203 | 47 CGmWireNetting | 4 | 160 -0 -490; 160 -0 -470; 130 -0 -460 ... | 203_2 wall, 203_3 wall, 203_4 wall, 203_5 wall |
| 206 | 51 CGmThrowObject | 2 | 204 -30 -504; 174 -30 -504 | 206_6 throw, 206_7 throw |
| 207 | 36 CGmShutObject | 1 | 249 -0 -452 | 207_8 crate |
| 208 | 37 CGmSwitch | 2 | 168 -0 -500; 233 -31 -545 | 208_9 switch, 208_10 switch |
| 209 | 51 CGmThrowObject | 1 | 158 -30 -544 | 209_11 throw |
| 210 | 39 CGmSwitchOnOffParticle | 1 | 190 -31 -545 | 210_12 valve |
| 212 | 46 CGmComeOffObject | 1 | 140 -31 -480 | 212_13 roof |
| 213 | 46 CGmComeOffObject | 1 | 120 -31 -480 | 213_14 roof |
| 215 | 39 CGmSwitchOnOffParticle | 1 | 214 -31 -545 | 215_15 valve |
| 217 | 49 CGmSwitchLight | 2 | 168 -0 -500; 233 -31 -545 | NOT CONVERTED (class 49) |
| 218 | 89 gmAttackObjAndWeapon | 1 | 135 -30 -516 | 218_16 stack |
| 220 | 54 CGmCrateAndWinch | 1 | 195 -0 -530 | 220_17 cart |
| 221 | 88 CGmCollision (starts off) | 1 | 140 -31 -480 | NOT CONVERTED (class 88) |
| 222 | 88 CGmCollision (starts off) | 1 | 120 -31 -480 | NOT CONVERTED (class 88) |
| 230 | 95 GmWeaponPosRot | 1 | 273 -30 -538 | weapon model 63 (manifest weapons= / hctp.txt weapon) |
| 231 | 95 GmWeaponPosRot | 1 | 92 -0 -453 | weapon model 63 (manifest weapons= / hctp.txt weapon) |
| 580 | 94 GmCharAction | 1 | 180 -0 -440 | NOT CONVERTED (class 94) |

#### Room 31: HCTP's lists against the mod (`py objects.py 31 --md` for every row)

- Stage models (stg_0031 *.yobj < 1000, 50001 flags): 17 of 19 converted; left out: 00010 e (events only); 00011 e (events only)
- 50000 points: 2 weapon spots (35: nothing at this place; 102: weapon model 88); 2 gates (205, 206: doors in the worlds only)
- 50101 prop models: 19 of 32 placed at rest; not placed: 1230, 1250, 1251, 1283, 1284, 1333, 1334, 1335, 1336, 1337, 1338, 1341, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 42 | emitter  | 1 | 268 -0 -459 | NOT PORTED (HCTP particle emitter) |
| 43 | emitter  | 1 | 238 -0 -459 | NOT PORTED (HCTP particle emitter) |
| 45 | emitter  | 1 | 108 -7 -498 | NOT PORTED (HCTP particle emitter) |
| 46 | emitter  | 1 | 97 -10 -498 | NOT PORTED (HCTP particle emitter) |
| 47 | emitter  | 1 | 83 -17 -498 | NOT PORTED (HCTP particle emitter) |
| 48 | emitter  | 1 | 102 -15 -498 | NOT PORTED (HCTP particle emitter) |
| 49 | emitter  | 1 | 87 -14 -498 | NOT PORTED (HCTP particle emitter) |
| 50 | emitter  | 1 | 94 -15 -498 | NOT PORTED (HCTP particle emitter) |
| 51 | emitter  | 1 | 105 -15 -498 | NOT PORTED (HCTP particle emitter) |
| 52 | emitter  | 1 | 94 -15 -498 | NOT PORTED (HCTP particle emitter) |
| 53 | emitter  | 1 | 87 -14 -498 | NOT PORTED (HCTP particle emitter) |
| 55 | emitter  | 1 | 148 -0 -470 | NOT PORTED (HCTP particle emitter) |
| 56 | emitter  | 1 | 154 -0 -339 | NOT PORTED (HCTP particle emitter) |
| 57 | emitter  | 1 | 308 -0 -459 | NOT PORTED (HCTP particle emitter) |
| 58 | emitter  | 1 | 134 0 -470 | NOT PORTED (HCTP particle emitter) |
| 59 | emitter  | 1 | 139 -0 -339 | NOT PORTED (HCTP particle emitter) |
| 63 | emitter  | 3 | 110 -0 -438; 120 -0 -438; 130 -0 -438 | NOT PORTED (HCTP particle emitter) |
| 310 | 70 CGmBrokenCar | 1 | 148 -0 -470 | 310_0 car |
| 311 | 72 CGmPowerSupply | 1 | 96 -0 -492 | 311_1 power |
| 312 | 73 CGmMoveCar | 1 | 320 -10 -529 | 312_2 movecar |
| 313 | 74 CGmMoveCar path | 1 | 230 -10 -529 | 313_3 path |
| 314 | 74 CGmMoveCar path | 1 | -10 -20 -536 | 314_4 path |
| 315 | 74 CGmMoveCar path | 1 | -130 -20 -547 | 315_5 path |
| 317 | 98 gmHammerThrowAtk | 1 | 51 -0 -431 | 317_6 hammer |
| 318 | 70 CGmBrokenCar | 1 | 139 -0 -339 | 318_7 car |
| 319 | 51 CGmThrowObject | 1 | 95 -0 -486 | 319_8 throw |
| 320 | 81 CVehicleForkLift | 1 | 195 -0 -381 | 320_9 forklift |
| 321 | 86 CForkliftBoxSupply | 1 | 228 -0 -341 | 321_10 boxsupply |
| 340 | 97 CGmThrowObjectHIdden | 1 | 129 -0 -403 | 340_11 drums |
| 341 | 71 CGmThrowObjectRepeat | 1 | 59 -0 -482 | 341_12 repeat |
| 580 | 94 GmCharAction | 1 | 140 -0 -438 | NOT CONVERTED (class 94) |

#### Room 32: HCTP's lists against the mod (`py objects.py 32 --md` for every row)

- Stage models (stg_0032 *.yobj < 1000, 50001 flags): 9 of 9 converted; left out: none
- 50000 points: 0 weapon spots (-); 1 gates (203: doors in the worlds only)
- 50101 prop models: 20 of 29 placed at rest; not placed: 1231, 1282, 1283, 1310, 1311, 1312, 1325, 1332, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 35 | emitter  | 2 | 154 -26 -478; 134 -26 -478 | NOT PORTED (HCTP particle emitter) |
| 36 | emitter  | 2 | 193 -0 -458; 204 -0 -458 | NOT PORTED (HCTP particle emitter) |
| 37 | emitter  | 2 | 153 -0 -470; 133 -0 -470 | NOT PORTED (HCTP particle emitter) |
| 54 | emitter  | 2 | 103 -12 -413; 103 -12 -413 | NOT PORTED (HCTP particle emitter) |
| 60 | emitter  | 2 | 148 -50 -418; 115 -50 -418 | NOT PORTED (HCTP particle emitter) |
| 61 | emitter  | 1 | 133 -17 -419 | NOT PORTED (HCTP particle emitter) |
| 62 | emitter  | 1 | 215 -0 -458 | NOT PORTED (HCTP particle emitter) |
| 63 | emitter  | 3 | 94 -0 -388; 84 -0 -388; 74 -0 -388 | NOT PORTED (HCTP particle emitter) |
| 400 | 61 GmLocker | 2 | 100 -0 -447; 113 -0 -447 | 400_0 locker, 400_1 locker |
| 405 | 68 gmToilet | 1 | 184 -0 -418 | 405_2 toilet |
| 415 | 69 gmSandBag | 1 | 144 -50 -388 | 415_3 sandbag |
| 420 | 66 gmShower | 2 | 135 -0 -458; 155 -0 -458 | 420_4 shower, 420_5 shower |
| 425 | 65 gmTrngMch | 3 | 132 -0 -369; 100 -0 -369; 68 -0 -369 | 425_6 treadmill, 425_7 treadmill, 425_8 treadmill |
| 430 | 75 gmBrokenWall | 1 | 131 -0 -418 | 430_9 brokenwall |
| 435 | 76 gmTVClash | 1 | 103 -0 -414 | 435_10 tv |
| 440 | 77 gmRackWithObj | 4 | 166 -0 -446; 166 -0 -431; 56 -0 -405 ... | 440_11 rack, 440_12 rack, 440_13 rack, 440_14 rack |
| 445 | 77 gmRackWithObj | 1 | 197 -0 -370 | 445_15 rack |
| 460 | 84 gmAttackObjFade | 1 | 56 -0 -405 | 460_16 fade |
| 465 | 85 gmAttackObjWeapon | 1 | 197 -0 -370 | 465_17 rackweapon |
| 466 | 85 gmAttackObjWeapon | 1 | 166 -0 -431 | 466_18 rackweapon |
| 467 | 77 gmRackWithObj | 2 | 149 -0 -358; 176 -0 -358 | 467_19 rack, 467_20 rack |
| 468 | 85 gmAttackObjWeapon | 2 | 176 -0 -358; 149 -0 -358 | 468_21 rackweapon, 468_22 rackweapon |
| 469 | 3 gmWeaponHitEvent | 1 | 226 -0 -458 | NOT CONVERTED (class 3) |
| 580 | 94 GmCharAction | 1 | 104 -0 -388 | NOT CONVERTED (class 94) |

#### Room 33: HCTP's lists against the mod (`py objects.py 33 --md` for every row)

- Stage models (stg_0033 *.yobj < 1000, 50001 flags): 19 of 21 converted; left out: 00048 a + light motion; 00800 not a room model (id >= 100: kept by HCTP for events / props)
- 50000 points: 0 weapon spots (-); 1 gates (210: doors in the worlds only)
- 50101 prop models: 5 of 32 placed at rest; not placed: 1101, 1102, 1103, 1104, 1105, 1106, 1107, 1109, 1110, 1111, 1112, 1116, 1118, 1119, 1210, 1211, 1212, 1214, 1215, 1216, 1217, 1222, 1275, 1276, 1277, 1278, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 13 | emitter  | 6 | 335 3 -740; 200 3 -740; 140 3 -740 ... | NOT PORTED (HCTP particle emitter) |
| 17 | emitter  | 6 | 200 3 -672; 140 3 -672; 80 3 -672 ... | NOT PORTED (HCTP particle emitter) |
| 21 | emitter  | 6 | 140 3 -209; 200 3 -209; 335 3 -209 ... | NOT PORTED (HCTP particle emitter) |
| 22 | emitter  | 6 | 19 3 -166; 260 3 -166; 335 3 -166 ... | NOT PORTED (HCTP particle emitter) |
| 23 | emitter  | 2 | 335 3 -123; 260 3 -123 | NOT PORTED (HCTP particle emitter) |
| 24 | emitter  | 2 | 260 3 -81; 335 3 -81 | NOT PORTED (HCTP particle emitter) |
| 25 | emitter  | 2 | 260 3 -788; 335 3 -788 | NOT PORTED (HCTP particle emitter) |
| 26 | emitter  | 2 | 72 3 -788; 147 3 -788 | NOT PORTED (HCTP particle emitter) |
| 38 | emitter  | 5 | 265 -0 -573; 282 -0 -573; 299 -0 -573 ... | NOT PORTED (HCTP particle emitter) |
| 39 | emitter  | 5 | 333 -0 -540; 317 -0 -540; 300 -0 -540 ... | NOT PORTED (HCTP particle emitter) |
| 63 | emitter  | 3 | 76 -0 -408; 66 -0 -408; 56 -0 -408 | NOT PORTED (HCTP particle emitter) |
| 512 | 20 GmHeli | 1 | -878 -9 -703 | 512_0 heli |
| 515 | 12 GmCarMany | 1 | 684 -0 -566 | 515_1 traffic |
| 516 | 13 GmCarMany anchor | 1 | -460 -0 -566 | 516_2 anchor |
| 521 | 12 GmCarMany | 1 | 684 -0 -522 | 521_3 traffic |
| 522 | 13 GmCarMany anchor | 1 | -460 -0 -523 | 522_4 anchor |
| 523 | 12 GmCarMany | 1 | 684 -0 -478 | 523_5 traffic |
| 524 | 13 GmCarMany anchor | 1 | -460 -0 -478 | 524_6 anchor |
| 525 | 12 GmCarMany | 1 | 754 -0 -565 | 525_7 traffic |
| 526 | 13 GmCarMany anchor | 1 | -391 -0 -565 | 526_8 anchor |
| 527 | 12 GmCarMany | 1 | 754 -0 -522 | 527_9 traffic |
| 528 | 13 GmCarMany anchor | 1 | -391 -0 -523 | 528_10 anchor |
| 529 | 12 GmCarMany | 1 | 754 -0 -478 | 529_11 traffic |
| 530 | 13 GmCarMany anchor | 1 | -391 -0 -478 | 530_12 anchor |
| 531 | 60 neon sign | 1 | -882 -9 -472 | 531_13 neon |
| 544 | 3 gmWeaponHitEvent | 1 | 335 3 -765 | NOT CONVERTED (class 3) |
| 550 | 62 GmShowWindow | 4 | 238 -14 -629; 186 -14 -629; 82 -14 -629 ... | 550_14 window, 550_15 window, 550_16 window, 550_17 window |
| 580 | 94 GmCharAction | 1 | 86 -0 -408 | NOT CONVERTED (class 94) |

#### Room 34: HCTP's lists against the mod (`py objects.py 34 --md` for every row)

- Stage models (stg_0034 *.yobj < 1000, 50001 flags): 37 of 37 converted; left out: none
- 50000 points: 7 weapon spots (8: weapon model 63; 9: weapon model 63; 10: nothing at this place; 13: weapon model 65; 52: nothing at this place; 52: nothing at this place; 102: weapon model 88); 2 gates (207, 209: doors in the worlds only)
- 50101 prop models: 0 of 5 placed at rest; not placed: 1210, 1222, 1230, 1231, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 25 | emitter  | 2 | 379 3 -714; 454 3 -714 | NOT PORTED (HCTP particle emitter) |
| 26 | emitter  | 2 | 191 3 -714; 265 3 -714 | NOT PORTED (HCTP particle emitter) |
| 40 | emitter  | 2 | 223 51 -300; 223 51 -328 | NOT PORTED (HCTP particle emitter) |
| 41 | emitter  | 2 | 242 51 -300; 242 51 -328 | NOT PORTED (HCTP particle emitter) |
| 63 | emitter  | 3 | 195 -0 -334; 185 -0 -334; 175 -0 -334 | NOT PORTED (HCTP particle emitter) |
| 544 | 3 gmWeaponHitEvent | 1 | 454 3 -691 | NOT CONVERTED (class 3) |
| 580 | 94 GmCharAction | 1 | 205 -0 -334 | NOT CONVERTED (class 94) |
| 610 | 7 GmSyoukakiControl | 1 | 205 51 -300 | NOT CONVERTED (class 7) |

#### Room 35: HCTP's lists against the mod (`py objects.py 35 --md` for every row)

- Stage models (stg_0035 *.yobj < 1000, 50001 flags): 33 of 34 converted; left out: 00030 a + light motion
- 50000 points: 4 weapon spots (8: weapon model 63; 9: weapon model 63; 10: nothing at this place; 102: weapon model 88); 1 gates (208: doors in the worlds only)
- 50101 prop models: 4 of 17 placed at rest; not placed: 1200, 1206, 1207, 1208, 1213, 1218, 1219, 1220, 1221, 1223, 1224, 1227, 1353

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 0 | emitter  | 1 | 361 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 1 | emitter  | 1 | 109 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 3 | emitter  | 1 | 361 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 4 | emitter  | 1 | 361 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 5 | emitter  | 8 | 121 -8 -492; 349 -8 -492; 109 -8 -480 ... | NOT PORTED (HCTP particle emitter) |
| 6 | emitter  | 1 | 109 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 7 | emitter  | 1 | 109 -20 -492 | NOT PORTED (HCTP particle emitter) |
| 11 | emitter  | 1 | 235 40 -618 | NOT PORTED (HCTP particle emitter) |
| 12 | emitter  | 1 | 235 46 -618 | NOT PORTED (HCTP particle emitter) |
| 15 | emitter  | 1 | 280 -10 -572 | NOT PORTED (HCTP particle emitter) |
| 16 | emitter  | 1 | 190 -10 -572 | NOT PORTED (HCTP particle emitter) |
| 63 | emitter  | 3 | 225 -0 -618; 215 -0 -618; 205 -0 -618 | NOT PORTED (HCTP particle emitter) |
| 580 | 94 GmCharAction | 1 | 235 -0 -618 | NOT CONVERTED (class 94) |
| 700 | 25 CGmRion | 1 | 281 -0 -572 | 700_0 lion |
| 701 | 25 CGmRion | 1 | 191 -0 -572 | 701_1 lion |
| 702 | 26 CGmFloodObservation | 1 | 235 70 -618 | NOT CONVERTED (class 26) |
| 703 | 27 sand | 1 | 235 100 -618 | 703_2 sand |
| 704 | 28 GmObjectBase (dead data) | 1 | 235 -24 -690 | NOT CONVERTED (class 28) |
| 705 | 29 CGmFountain | 1 | 361 -0 -492 | 705_3 fountain |
| 706 | 29 CGmFountain | 1 | 109 -0 -492 | 706_4 fountain |
| 708 | 34 GmObjectBase (dead data) | 12 | 361 -0 -492; 361 -0 -492; 361 -0 -492 ... | NOT CONVERTED (class 34) |
| 710 | 96 GmFountainThrow | 1 | 109 -0 -744 | 710_5 fountainthrow |
| 711 | 96 GmFountainThrow | 1 | 109 -0 -744 | 711_6 fountainthrow |

#### Room 36: HCTP's lists against the mod (`py objects.py 36 --md` for every row)

- Stage models (stg_0036 *.yobj < 1000, 50001 flags): 32 of 35 converted; left out: 00950 not a room model (id >= 100: kept by HCTP for events / props); 00951 not a room model (id >= 100: kept by HCTP for events / props); 00952 not a room model (id >= 100: kept by HCTP for events / props)
- 50000 points: 1 weapon spots (3: weapon model 63); 0 gates (-: doors in the worlds only)
- 50101 prop models: 6 of 16 placed at rest; not placed: 1200, 1206, 1207, 1208, 1213, 1219, 1221, 1223, 1224, 1227

| 50100 type | class | n | 2011 place (first ones) | converted to |
|---|---|---|---|---|
| 0 | emitter  | 1 | 361 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 1 | emitter  | 1 | 109 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 3 | emitter  | 1 | 361 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 4 | emitter  | 1 | 361 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 5 | emitter  | 8 | 109 -8 -469; 109 -8 -493; 121 -8 -481 ... | NOT PORTED (HCTP particle emitter) |
| 6 | emitter  | 1 | 109 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 7 | emitter  | 1 | 109 -20 -481 | NOT PORTED (HCTP particle emitter) |
| 9 | emitter  | 2 | 109 -4 -481; 361 -4 -481 | NOT PORTED (HCTP particle emitter) |
| 11 | emitter  | 1 | 235 40 -607 | NOT PORTED (HCTP particle emitter) |
| 12 | emitter  | 1 | 235 46 -607 | NOT PORTED (HCTP particle emitter) |
| 15 | emitter  | 1 | 280 -10 -562 | NOT PORTED (HCTP particle emitter) |
| 16 | emitter  | 1 | 190 -10 -562 | NOT PORTED (HCTP particle emitter) |
| 19 | emitter  | 3 | 235 -0 -457; 235 -0 -505; 235 -0 -547 | NOT PORTED (HCTP particle emitter) |
| 700 | 25 CGmRion | 1 | 281 -0 -561 | 700_0 lion |
| 701 | 25 CGmRion | 1 | 191 -0 -561 | 701_1 lion |
| 703 | 27 sand | 1 | 235 100 -607 | 703_2 sand |
| 704 | 28 GmObjectBase (dead data) | 1 | 235 -24 -679 | NOT CONVERTED (class 28) |
| 705 | 29 CGmFountain | 1 | 361 -0 -481 | 705_3 fountain |
| 706 | 29 CGmFountain | 1 | 109 -0 -481 | 706_4 fountain |
| 707 | 24 CGmTower | 1 | 235 -0 -607 | 707_5 tower |
| 708 | 34 GmObjectBase (dead data) | 12 | 109 -0 -481; 109 -0 -481; 109 -0 -481 ... | NOT CONVERTED (class 34) |
| 709 | 26 CGmFloodObservation | 1 | 235 70 -607 | NOT CONVERTED (class 26) |

