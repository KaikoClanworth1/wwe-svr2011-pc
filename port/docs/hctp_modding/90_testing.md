# 90. Testing a room mod of this kind

How to find out whether a backstage room mod works: what to run, what to measure, and how a test can fool you.

Words used here:

- **Room mod**: a backstage mod with a row of its own (`docs/BACKSTAGE_MODS.md`), plus the extra files the other sections describe.
- **World**: a room mod that holds several rooms joined by doors.
- **Update**: one step of the game's match clock. There are 60 a second at full speed. On a slow frame the game does two updates and draws one picture.
- **Act**: a numbered action a wrestler is in (standing, falling, riding a bike). The rooms add acts of their own, 12000 and up.
- **COM**: the opponent the game plays itself.
- **Test aid**: a switch that changes the match so that something is easier to test.
- **Hidden run**: a test game with no visible window and no sound, played by a script.
- **[G]**: a guess.

## 1. What it adds

SvR 2011 has no way to test a room. This work added:

- a debug build of the game that can start a room mod from the menus by itself, hidden and muted, with a scripted controller;
- a log with one line per wrestler per update: place, act, facing, what he touches, height above the floor. It settles most questions without a picture;
- pictures taken by the game itself: single shots, unbroken series of frames, and shots from a fixed or free camera;
- test aids that stop the COM, hold him in a place, send him into an object or take every door in turn;
- a driver that plays a match with the controller only, the way a player does;
- checkers that read the logs and flag falls with no cause, men in walls, stuck acts and wrong door arrivals.

### What the words "works" and "played" mean

This is the most important lesson of the whole job. Many things were called working after scripted tests with aids, and then failed when the user played. Each result now carries one of these marks:

| mark | meaning |
|---|---|
| **played** | The match was started from the menu rows. Player 1 used the controller, the opponent was the COM, and no aid was on. Only this may be called "works in play". |
| **aid only** | It happened while a test aid was on. It shows that the act, the model or the sound exists. It says nothing about play. |
| **not run** | The test never reached its check: the game was closed, the man never got to the object, the COM held him. Never count it as a pass. |
| **potential fix** | The change is written, perhaps built, but nobody has played it. |

What the user sees outranks all of them. A played pass is withdrawn when the user reports the fault again.

## 2. How it was done

### 2.1 The test game and its folder

- The debug build is `svr2011_dbg.exe`. It needs `rexruntime.dll`, `rexgpu-xenos.dll`, `rexffmpeg.dll` and `rexmspack.dll` beside it. **Trap:** without them the game stops at a "DLL not found" box. In a hidden run nobody sees the box, and the test just waits.
- All runs use one separate game folder (`svrtest --slot 2`) with its own settings and saves, never the player's.
- Backstage mods are switched off in the released game (`BackstageModsOff` in `src/no_mods.h`). Tests switch them on with `SVR2011_TEST_BACKSTAGE_MODS=1`.
- The settings file gets a dead address as its `online_server`, at the top of the file. A test must never reach the live server. **Trap:** the same line under an `[Online]` heading is ignored.
- `tools/test_guard.ps1` keeps the window hidden (`SVR2011_WINDOW_HIDDEN=1`) and the game on processor cores 8 to 15 (`SVR2011_AFFINITY=FF00`). `tools/dev/svrtest.ps1` mutes the sound and turns the mouse and keyboard off.

### 2.2 The kit: `port/tools/hctp/test/`

Start a run:

| tool | what it does | example |
|---|---|---|
| `build_mods.sh` | Builds the rooms and worlds from the player's own disc. | `sh build_mods.sh hctp31` |
| `room.ps1` | One room in one hidden game, started directly. Modes: `walk` (a fixed walk along the walls), `ai` (both men played by the game), `idle`, `door` (takes every door), `script` (your own controller steps). | `room.ps1 -Room hctp31 -Mode walk -Secs 60` |
| `played_start.ps1` | Starts a match through the menus, as a player does, and leaves it running. | `played_start.ps1 -Name p1 -Row "PARKING LOT (HCTP)"` |
| `played.py` | Plays that match with the controller only. It finds its way over the room's collision. | `py played.py goto 150 -410` |
| `objtest.py` | Runs a list of object tests (`tests/room30.txt` and so on). Each test has a start place, controller steps, log lines that must appear (`expect`) and lines that must not (`never`). | `py objtest.py tests/room31.txt --only 310_car_strike_A` |
| `baseline.ps1` | Walk, AI and door runs of every room, for a before / after comparison. | `baseline.ps1 -Items hctp30 -Prefix r2_` |

Read a run:

| tool | what it does |
|---|---|
| `ulog.py` | Reads the per-update log. |
| `watch.py`, `uwatch.py` | Flag faults: a fall with no cause, a man through a wall, an act held for 10 seconds, standing in mid-air, ending inside an object. |
| `compare.py` | Two runs side by side: which flags are new, which are gone. |
| `doorcheck.py` | Checks every door scene of a world: he walks out through the door, and everyone arrives on his place. |
| `sheet.py`, `scenesheet.py` | Put a run's shots on one picture; the second takes the shots around one log line. |
| `view.py` | Draws a built room without starting the game: from above, its collision, from the corners. |
| `overlay.py` | Draws the collision over a real shot, to see whether an object and its collision fit. |
| `objects.py` | Lists what the source game places in a room and what the mod has. |
| `propsdown.py` | Makes a test copy with some objects moved far below the floor, to find the one that causes a picture fault. |

Smaller scripts for picture steps, frame rate, memory and single acts were written during the job. They are **not in the repo** yet. Section 2.6 to 2.8 says what they measure, so they can be written again.

### 2.3 The game-side code

| part | where |
|---|---|
| Per-update log | `src/hctp/log.cpp`; its header lists every field |
| Quiet opponent, parked opponent, scripted whip, reload | `src/hctp_room.cpp`; the quiet opponent's hits are refused in `src/hctp/room30.cpp` (`Vetoed`) |
| Door tour and other staged events | the `ROOF` switch, `src/hctp/hctp.h` and `src/hctp/world.cpp` |
| Fixed camera | `HctpDoorView` in `src/hctp/doorscene.cpp` |
| Scripted controller | `src/script_input.h`; the header lists every step |
| Frame pictures and the held scene | `src/native/native_renderer.cpp` |
| Match rule and row by name | `src/match_types.cpp` |
| Memory logs | `src/ring_rules.cpp` (heaps), `src/superstar_mods.cpp` (motion banks), `src/model_mem.cpp` (models) |

### 2.4 The per-update log

`SVR2011_TEST_HCTP_LOG=<file>` writes one line per wrestler per update while a match runs in one of these rooms. It is plain text, `name=value`. The fields used most:

- `act`, `t`, `prev`: the act, its time, the act before.
- `pos`, `body`: his place on the floor, and his hips. Height is `y`, and **up is negative**.
- `yaw`: his facing.
- `sup`: 01 when he stands on the floor, 00 when nothing holds him.
- `pose`: a word for the state (idle, walk, fall, hit, roomact and so on).
- `note` lines: what the room code decided, in words. The same text is in the game's log.

Traps:

- `body` equals `pos` while a room act places the man. In the first 75 updates or so of the bike throw the log cannot show where his hips really are.
- A missing update number means a slow frame with two updates. Count frames by the lines that are there, not by adding up.
- A new match overwrites the file.

### 2.5 The aids and their traps

An aid is good for one question: does the act, model or sound exist, and does it run to its end? It is bad for every question about how the match feels.

| aid | what it does | trap |
|---|---|---|
| Quiet opponent, `IDLE1` | The COM's input is cleared and his hits are refused. While he is on his feet he is put back on a remembered spot at the start of every frame, until something moves him more than 10 away. | **It moves the camera.** The view is built while he stands on the remembered spot, then the update moves him. This gave one-frame jumps that looked like a camera fault and are not. It also puts him back at a slightly wrong floor height, which lifts and drops the camera's target; a run without the aid showed none of that. Judge the camera, distances from the COM and the COM himself only without it. |
| Parked opponent, `PARK1` | Holds the COM at one place at floor height 0. | The same camera trap. He still swings and climbs, so his own flags mean nothing. Let him go at doors. |
| Easy difficulty, `played_start.ps1 -Easy` | Uses a save with DIFFICULTY EASY and turns down his reversals, damage, pins and use of weapons. | **Easy to forget.** A match started this way is not "the normal opponent". Leave it out for any question about the COM, damage or how long a match lasts. |
| Scripted whip, `WHIP` | Puts the COM 25 in front of an object and runs him into it. | Shows the object's answer. It does not show that a player can get him there. |
| Door tour, `ROOF=tour` | Takes a door every 6 seconds. | Nobody walks to the door, so it says nothing about finding or opening it. |
| Both men by the game, `room.ps1 -Mode ai` | No controller at all. | Good for crashes and long runs. Two COMs avoid many objects. |
| Muted sound | Always on. | Sound faults cannot be heard. Log the sound calls instead (`SVR2011_TEST_SOUND_LOG=1`), and let a person listen before you call a level right. |

Three general rules came out of this:

1. **Use the same aid on both sides of a comparison.** Then its fault cancels out. The walking camera could be compared between two builds that way, although the aid made both jump.
2. **Never explain a player's report with something seen under an aid.** Repeat it without the aid first.
3. **Clear all switches before a run.** One left over from an earlier run changed a door test.

### 2.6 Measuring pictures

A single shot every second misses a flicker. For steadiness take an unbroken series:

```
SVR2011_TEST_FRAME_SHOT=<file.ppm>  SVR2011_TEST_FRAME_SHOTS=640  SVR2011_TEST_FRAME_SHOT_AT=1500
```

This writes 640 frames in a row, from match frame 1500 on. At 640 x 400 they take about 490 MB, so make the sheet and delete the series.

For each pair of frames, find the shift (left / right, up / down) that makes them match best. A steady camera gives small, even steps. A fault is one step that differs from its neighbours by 3 or more dots.

- Compare the frames by direct difference. Another method (phase correlation) was fooled by repeated patterns such as fences and tiles.
- Compare with an older build on the same script. "95 % of steps at 2 dots or less on both" is a result. "It looks calm" is not.
- Look at the frames around each jump. A number alone does not say what moved.
- If the COM holds the player, the camera follows the move. Count only frames in which the player is on foot, and call the test not judged when there are too few (we use 200).

For a look at a place, use a fixed camera (`SVR2011_TEST_HCTP_VIEW`). To compare two mod sets or two settings, hold the match and use `SVR2011_TEST_SCENE`: the same moment is drawn from the same place each time.

### 2.7 Memory

A big room can load alone and still fail in a real match, because wrestlers, weapons and move sets share the same memory.

- `SVR2011_TEST_BANK_COPY=1` logs each motion bank (a file of animations) that the match copies. All of a match's banks go into one buffer of 36 MB. Going past its end damages other data, and the fault shows somewhere else.
- `SVR2011_TEST_HEAP_LOG=1` lists the game's heaps (its fixed memory areas). The stage's own heap is 6 MB.
- Search the log for `model memory`. Lines saying that a window is full and a model was placed elsewhere came at the load of a world and not of a single room. They are a warning, not a fault.
- **Always run a control.** Use the same build, the same wrestlers and the older mod, then the new one. Change nothing else.
- Test the worst case: the largest wrestlers, then four and six men, then every weapon in the room. A one on one with small wrestlers proves nothing about the limit.

Watch the PC too. A test game needs about 1.5 GB of memory, and the kit starts one only with 10.5 GB free, so that 8 GB stay free while it runs. A game that is closed because memory ran short is "not run".

### 2.8 Speed

- The game logs `fps:` lines and a drawing time per frame. Compare the median (the middle value), the share of frames slower than 18 ms and the drawing time.
- Use the same view in both runs, preferably a fixed camera. Walking runs differ too much.
- Do not judge a run while something is being compiled on the same PC, or while the drive the game loads from is busy.
- A slow frame is a test in itself: the game then does two updates. Anything that counts frames instead of updates goes wrong there. A bike throw ended early for this reason, and only on slow frames. A run with no missing update cannot prove such a fix.

### 2.9 An order that works

1. **Offline.** Build the mod and look at `view.py`: floor, walls, holes, objects in the right place.
2. **Load.** Start the room hidden for a minute. No critical error, no memory failure, speed as before.
3. **Walk.** `room.ps1 -Mode walk`, then `watch.py`.
4. **Objects, with aids.** Each object once with `objtest.py`: the act starts, runs to its end, gives the man back.
5. **Doors.** `room.ps1 -Mode door`, then `doorcheck.py`.
6. **Played.** Start from the menu row and do every object again with the controller, without aids. Most faults showed only here.
7. **Compare.** The same runs on the last good build.
8. **The user.** A person plays it, with sound.

Write down for each result: build, mod set, played or aid only, how often it was tried, how often it worked, the run's name. One success is not a rate.

### 2.10 More traps

- **A line in the log is not a picture.** An act can start in the log while nothing can be seen. Check at least one picture per object.
- **A picture is not the sound, and neither is the other man.** Look at both wrestlers.
- **Objects hide the action.** Drums, crates and cars near the camera are drawn faded or cover the men. Choose the place before the test.
- **A throw next to a crate measures the crate.** Test distance on open ground, with the vehicle moving.
- **An old mod in the test folder.** The kit compares every file's size and time before it skips copying. Do the same, or check the pack's SHA-256 (a fingerprint of a file).
- **A new mod with an old build.** If the mod needs new game code, the old build shows it wrongly, for example all four cars of a lane inside each other. Refuse such pairs in the script.
- **The end of the match.** Test a pin, a restart, leaving from the pause menu and a second match. Music and object states broke there.

## 3. What is in the mod

Nothing. Testing adds no file and no key to a mod, and a mod must not depend on a test switch.

The kit reads these keys of `manifest.txt`:

| key | type | used for | example |
|---|---|---|---|
| `row` | text | finding the menu row to start | `row=Parking Lot (HCTP)` |
| `area` | 0 to 6 | the match rule: 0x1B plus the area for one on one | `area=0` |
| `start` | places `x,z,degrees[,y]`, separated by `;` | start places; the kit changes them in a copy, never in the mod | `start=150,-453,0;150,-490,180` |

From `hctp.txt` the kit reads objects, doors, climb spots and weapons. Sections 10 to 60 describe those lines.

The test switches are environment variables: settings given to the game when it starts. All are off by default, and none belongs in a mod.

| switch | value | what it does | example |
|---|---|---|---|
| `SVR2011_TEST_BACKSTAGE_MODS` | any | loads backstage mods | `=1` |
| `SVR2011_TEST_RULE` | hex number | the match rule to start | `=1B` |
| `SVR2011_TEST_BACKSTAGE_ROW` | row name | which mod's row plays, together with the rule | `=Parking Lot (HCTP)` |
| `SVR2011_TEST_HCTP_LOG` | 1 or a path | the per-update log | `=E:\t\run.log` |
| `SVR2011_TEST_HCTP_IDLE1` | any | quiet opponent; aid, see 2.5 | `=1` |
| `SVR2011_TEST_HCTP_PARK1` | `x,z` | holds the opponent there; aid | `=150,-490` |
| `SVR2011_TEST_HCTP_WHIP` | object name | sends the opponent into it at frame 300; aid | `=310_0` |
| `SVR2011_TEST_HCTP_PICKUP` | 1 | puts player 1 by the nearest weapon at frame 300; aid | `=1` |
| `SVR2011_TEST_HCTP_ROOF` | `1`, `now`, `crate`, `steam`, `puff`, `props`, `tour` | staged events; `tour` takes the doors in turn; aid | `=tour` |
| `SVR2011_TEST_HCTP_ROOFDOWN` | any | room 30 only: puts the opponent down on the cage roof; aid | `=1` |
| `SVR2011_TEST_HCTP_RELOAD` | seconds | reloads the room once, as a restart does | `=20` |
| `SVR2011_TEST_HCTP_VIEW` | `ex,ey,ez,tx,ty,tz[,fov]` | fixed camera from e to t; `fov` is the door shots' number (56 = HCTP's door shot, about 35 = the game's lens); left out: the game's lens | `=150,-55,-485,122,-45,-535` |
| `SVR2011_TEST_HCTP_LIGHT` | number | strength of the room's light on the wrestlers; 0 is 2011's own | `=0` |
| `SVR2011_TEST_HCTP_MUSIC_SECS` | seconds | cuts each music track after that time, to hear or log the next | `=20` |
| `SVR2011_TEST_HCTP_NOFALL`, `NOSWEEP`, `NOFOLLOW`, `NOFREE`, `NOYAWHOLD`, `NOVIS` | any | turn one part of the room code off, to see whether it causes a fault | `=1` |
| `SVR2011_TEST_FRAME_SHOT` | `.ppm` path | a picture of the frame | `=E:\t\a.ppm` |
| `SVR2011_TEST_FRAME_SHOTS` | count, default 1 | that many frames, in files `_0`, `_1` and so on | `=640` |
| `SVR2011_TEST_FRAME_SHOT_AT` | match frame, default 600 | when the pictures start | `=1500` |
| `SVR2011_TEST_FRAME_SHOT_EVERY` | match frames | the distance between them | `=30` |
| `SVR2011_TEST_SCENE` | file | a held scene: `shot`, `wait`, `set`, `gpu` lines | `=E:\t\scene.txt` |
| `SVR2011_TEST_SOUND_LOG`, `SVR2011_TEST_MUSIC_LOG` | 1 | log sound and music events | `=1` |
| `SVR2011_TEST_BANK_COPY` | 1 | logs each motion bank the match copies | `=1` |
| `SVR2011_TEST_HEAP_LOG` | 1, or a heap number 2 to 53 | lists the heaps; a number also logs that heap's allocations | `=1` |
| `SVR2011_INPUT_FILE` | file | the scripted controller | `=E:\t\input.txt` |
| `SVR2011_AFFINITY` | hex mask | which processor cores the game uses | `=FF00` |

The steps of the scripted controller are listed in `src/script_input.h`. The ones a room test needs: `press Y 120`, `stick L <x> <y> <ms>`, `wait <ms>`, `route main`, `menu <LABEL>`, `until <log text>`, `pressuntil A <log text>`. In these rooms stick right is world -x and stick up is world -z.

## 4. What is data and what is still hard-coded

Data already:

- which mod, room, row and start places to test;
- the object tests: a text file per room, no code;
- the fixed cameras: `tests/views.txt`.

Still tied to HCTP, or to one PC:

| what | where | what it would take |
|---|---|---|
| The per-update log and most aids work only in rooms with the `hctp=` key | `src/hctp/` | switch them on for any room mod |
| `ROOFDOWN` and the values `now`, `crate`, `steam`, `props` of `ROOF` need room 30's objects | `src/hctp_room.cpp`, `src/hctp/hctp.h` | a general aid "play act N on object X" |
| `WHIP` takes one object name and always wrestler 1 | `src/hctp_room.cpp` | a list, and a choice of the man |
| `IDLE1` and `PARK1` place the man at the start of the frame, before the view is built | `src/hctp_room.cpp` | clear his input only, or place him after the update. Until then they spoil camera tests. |
| Folder paths and the work drive | `room.ps1`, `played_start.ps1`, `played.py`, `build_mods.sh` and others | settings in one file |
| The source disc's object lists | `objects.py`, `roomdata.py` | not needed for a room made from scratch |
| Rule numbers: 0x1B plus the area for one on one, 0x70 to 0x76 for more men | `room.ps1`, `played_start.ps1` | already follow from `area`; the others need a match type choice |
| Picture steps, frame rate, memory and distance scripts | not in the repo | move them into the kit |

## 5. How it fits a `.svrmod`

A `.svrmod` is a zip of the mod folder. Test files, logs and pictures do not go into it. All of this section is a proposal; none of it exists in the Mod Maker.

**A "Test this room" button.** The Mod Maker would ask for:

- the room or world, from the open project;
- the match type and the wrestlers, by pickers;
- what to test, as boxes to tick: load only, walk, doors, one object from the list, play it myself.

It would show the shots on one sheet, the flags in plain words with their place on the room's map, and the speed. "Play it myself" is the only one that may end in "works in play".

**An object test list.** One line per object the modder adds: from where, which button, what should happen. The converter knows the objects, so it can write a first list by itself.

**What can be checked before packing, without a game:**

- the start places, weapon places and door arrivals stand on a floor and inside the room;
- every object has a model, a collision, and an act that exists in the mod's animation file;
- each door leads to a room that is in the mod, and back;
- `row` is set and no installed mod uses the same one;
- the pack's size, model count and weapon count are inside the limits of sections 10 and 60.

**What needs a game:** memory with the largest wrestlers, speed, the camera, and whether a player can reach each object.

**Size.** The largest world used in the tests is a folder of about 55 MB, a single room 19 to 26 MB. No upper limit was measured. The limit that counts first is the match's memory (2.7), not the file size.

**With other mods.** Test the room alone first, then with the wrestlers, moves and arenas the modder has installed: a motion bank or model of theirs uses the same memory. A room in a row of its own does not replace the game's parking lot.

**Online.** In the released game backstage mods are off, and none is offered or checked online (`docs/BACKSTAGE_MODS.md`). No online match in one of these rooms was tested in this job, so nothing can be promised. Test aids must stay off online, because they change the match on one side only.

## 6. State

As of 23 December 2026, build 41 of this work.

| part | state |
|---|---|
| Hidden runs, per-update log, scripted controller, shots | in daily use |
| Starting a one on one from the menu row and playing it with the controller only | in daily use |
| Starting matches with three, four or six men from their menus | written, never run to a result |
| Aids: quiet opponent, parked opponent, whip, door tour | work, with the traps in 2.5 |
| Fault flags (`watch.py`, `uwatch.py`), door check, object tests | used on many builds. They miss what they do not look for, so a clean report is not proof. |
| Picture steps between builds | used; good for the camera on foot and on vehicles |
| Walking camera without the aid | being tested; no result yet |
| Speed comparison | used; not yet run for the newest mod sets |
| Memory comparison of a world with all weapons and with four or six men | prepared, not run |
| Test functions in the Mod Maker | do not exist |
| Online play in such a room | not tested |
