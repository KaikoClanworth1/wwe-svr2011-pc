# Controlled tests

Tests with no CPU wrestler and no menus: the game starts straight in a match, everyone is put where the test says,
and each person does only what the test file tells him. One line of output a test: PASS or FAIL.

**Status: first version, not yet run in a game.** What is proven is listed at the end.

## Run

```
powershell -File port\tools\dev\ctest.ps1 weapons\chair_light      one test
powershell -File port\tools\dev\ctest.ps1 weapons                  a pack (a folder of tools\dev\ctests)
powershell -File port\tools\dev\ctest.ps1 all                      everything
   --repeat 10     each test 10 times (the same result each time = the test is controlled)
   --batch         tests with the same match + seed share one game start
   --speed 4       fast-forward; the result must be the same as without
```

Output:

```
PASS chair_light (212 frames)
FAIL chair_heavy: step 14 'wait p2 reacts within 120': not within 120 frames [p1 motion 20 at 0.0,0.0 holds 12; p2 ...]
  picture: ...\shot_999000.png
  log: ...\game.log
    <the log's last 6 lines>
ctest: 1 passed, 1 failed
```

A third result is `NOTRUN <name>: ...`: the test's set-up never came (a `need` line that didn't come true, or the
people weren't standing), so what it tests was never reached. It is neither a pass nor a fail: fix the set-up.

With `--repeat` a last line a test says whether its runs were the same: `chair_light: 10 runs, the same trace`. The
trace is every motion and health change of every person, with its frame and place (`<n>_<name>.trace.txt` in the run
folder). Runs that differ are a FAIL, with two files to compare.

Needs `svr2011_dbg.exe` (`tools\dev\build_dbg.cmd`). The game is hidden and muted, as every `svrtest` run. Nothing of
this is in a release build: the code is in `src/debug_suite` (release_guard.ps1).

## A test file

`tools\dev\ctests\<pack>\<name>.test`, one command a line, `#` starts a comment. `pN` is person 1-6. Time is counted
in match frames (60 a second), never in seconds of the clock on the wall.

```
match  people=JOHN CENA,RANDY ORTON arena=1 rule=4D     # who, where, which match (rule in hex)
seed   1                                                # the match's random seed
limit  900                                              # the whole test may take this many frames

place  p1 centre yaw 0             # where, then: yaw <radians> or face pM
place  p2 by p1 7 front face p1    # 7 in front of p1, looking at him
weapon 4 by p1 2 front             # a chair lying there (model id; or mod:<folder> for a weapon mod)
frames 20

p1 press A                     # buttons joined with +, then how many frames (default 9)
need   p1 holds within 240     # set-up: NOT RUN if it doesn't come (the swing can't be tested without it)
wait   p1 standing within 240
p1 press X
wait   p2 hurt within 120      # the thing tested: FAIL if it doesn't come in time
expect p1 holds                # FAIL if it isn't so right now
```

Places: `<x>,<z>` (inside the ropes = on the mat, else the floor), `centre`, `corner1`-`corner4`, `apron1`-`apron4`,
`floor1`-`floor4`, `by pM <distance> [front|behind]`. Up to 6 people; the game has 4 pads, so persons 5 and 6 are
CPUs. A weapon mod also needs `mods <its folder>` and, for Extreme Rules, `args --extreme_weapons=mod:<folder>:3`
(see `ctests\mods\mic_light.test`).

A word the runner doesn't know is a FAIL, never skipped. `state`, `give`, `damage` and `momentum` are known words
that FAIL with "not supported yet".

Pad commands: `pN press <buttons> [frames]`, `pN hold <buttons>`, `pN release`, `pN stick L|R <x> <y> [frames]`
(-1..1), `pN trigger L|R <0-1> [frames]`. Buttons: A B X Y LB RB LS RS START BACK UP DOWN LEFT RIGHT.
The buttons are the game's own default layout (the Xbox pad's). A layout changed in OPTIONS > CONTROLS does not
apply: the tests' presses go to the game past the port's remapping, so a test means the same on every PC.

What the buttons do in a match (seen with the tests' pad, 23 Dec): **A** picks a weapon up from up to 4 units away
(he walks to it), **X** strikes, or swings the weapon in hand, **B** with a chair in hand throws it; a hand weapon (dumbbell, microphone) is let go with
**A** again, and B does nothing there. Y and LB do not pick up. From about 8.5 units a light swing is a plain strike
(the victim's hit reaction, 10 health); with the two men about 20 apart the same press starts the weapon's
two-person move (both are moved, 21 health).

Facing: `yaw 0` faces -z, `yaw 3.1416` faces +z; the facing is (-sin yaw, -cos yaw). Units are 10 cm. The ring's
mat is y -12; inside the ropes is within 28.8 of the middle.

Conditions (put `not` before one for the opposite):

| condition | true when |
|---|---|
| `pN motion 20400,20500` | his motion id is one of these |
| `pN standing` | he stands idle |
| `pN reacts` | he left his idle motions since the last press or `mark` (a hit, a grapple) |
| `pN holds` | he has something in hand |
| `pN hurt` / `hurt 5` / `hurt =5` | since the last press or `mark` he lost health (any / 5 or more / exactly 5) |
| `pN near pM 8` | they are that close |
| `pN at 0,7 2` | he is within 2 of that place |
| `pN area 1` | 0 in the ring, 1 outside |

Other commands: `frames <n>`, `mark`, `shot`, `name <text>`, `hotkey <key> [ms]` (a free-camera key - F6, F5, F7,
W A S D Q E, arrows, [ ] - for pictures only: it is timed by the wall clock, so no check may depend on it).

## Which weapons a test can lay in front of someone

`weapon <model> <where>` makes the weapon lying at that place, and `pN press A` from up to 4 units picks it up. That
works for the weapons a wrestler takes with one hand from the mat. Seen on 23 Dec (rule 4D, the weapon 4 units in
front, one press):

| works | weapon (model) |
|---|---|
| picked up, held, swung, hits | chair (4), kendo stick (88), sledgehammer (102), dumbbell (27), baseball bat (21), tire (84), trash can (63), title belt (15), drink cup (87), weapon mods like these |
| picked up, but the swing missed | guitar (89): the pick-up turns him; place the victim after it, or nearer |
| A does something else | mop (90): motion 15085, he carries it away and it ends outside the ring |
| not picked up | fire extinguisher (65), crutch (60): they stand, their place is 2.7 / 4.9 units above the mat, and the pick-up is refused; a second try 300 frames later is refused too |

What the same press does also depends on the weapon: the drink cup's light press is its two-person move at once (6
health), not a strike. And a weapon whose grip type the match has no motions for is drawn off the hand (it plays the
steel chair's): in Extreme Rules that was the dumbbell and the baseball bat; the kendo stick and weapons based on it
sit in the fist. Damage of one light strike, victim standing: chair 10, kendo stick / sledgehammer / dumbbell /
trash can 12, title belt 13; bat and tire 0 before 2.3.0's fix.

### From under the ring, as a player takes a weapon

Standing weapons and anything the lying way doesn't reach come from the wheel under the ring (seen 23 Dec with the
crutch, guitar and mop: all three end in the hand):

```
place  p1 0,33 yaw 0        # on the floor by the apron, facing the ring
frames 40
p1 press A                  # the search opens (motion 15480) and the wheel comes up
frames 130
p1 stick L 1 0              # HELD toward the weapon's place on the wheel ...
frames 30
p1 press A                  # ... and A takes it (the stick alone only moves the highlight)
need   p1 holds within 300
wait   p1 standing within 600
p1 release
```

The wheel's places run clockwise from the top (up, up-right, right, ...), in the order of the log's line
"item: under the ring (8): ...". Which weapons are there is the match's choice: `args --extreme_weapons=60:1,90:1,89:1`.
By the apron LB climbs back into the ring.

## The passive opponent

Nobody in a controlled test is a CPU. Each person is a player whose controller is the test file, so a person with no
commands stands still, and is hit, grappled and pinned as any player is. To make him do one thing at one moment, give
him one line (`p2 press X`). A real CPU is still possible: `match ... pads=0,-1`.

## In a match the menus start (written 28 Dec, not built, not run)

A match the direct boot can't set up (a special referee, a fifth man) is started by a svrtest script from the menus, with `--arg --dbg_test=<file>` and `--pads` for who plays whom. Three lines in the test file are for that:

```
start rule 03 people 5     # the test waits, taking no pad, until a match with this live rule and 5 people runs
pads 0,2,0,2,1             # the pad (0-3) that plays person 1, 2, ...: "p3 press X" goes to pad 0 here
health p2 0 keep           # each of his four body parts to 0, written again every update until the test ends
ready 1,2,5                # who must stand before the test begins (default everyone; a partner on the apron counts anyway)
```

- The practice ring and the menus are no match for the tests. From the entrances on it is one; the steps begin 30 frames after the bell with everyone standing.
- Before a test runs and between tests the script's own presses arrive on every pad. While a test runs all four pads are the test's.
- The game closes itself 90 frames after the last test's result, so the script's steps after the match don't run.

## Several tests in one game start

The game's start is nearly all of a test's two minutes, so the runner puts the tests that can share a start (the
same `match`, `seed`, `mods` and `args` lines) into one, and between them the match is begun anew: the helper file
`ctests\_restart.test` opens the pause menu, RESTART MATCH, LEFT to YES, A. That costs about 14 s. Proven 23 Dec:
five repeats of `chair_light` in one start gave the same motions, frames and health, places within 0.05 units.

Why a restart and not a reset of fields: a hit leaves more behind than health. A copy of both men's data before
and after one chair hit (`snap` / `diff`) showed the attacker keeping his last attack (+1916 / +1920, the motion id)
and the victim his last hit (stats +84: motion and weapon type), with about a dozen flags besides. With only health
put back, the second identical swing of a start became the weapon's two-person move (21 health) where the first was
a plain strike (10). A new match has none of it.

`--speed n` (fast-forward) is off by default: the game does the same, but the steps are not run on every world
update when there are several a frame, so a motion of two or three frames can be missing from the trace. Use it
only where PASS / FAIL and health are all that count.

## Timing

The test's steps run once a world update, and the game keeps its normal update rule (one update a frame at 60 fps, two
when a frame was late). Nothing is forced, so a test sees what a player's game does. The frame numbers in a trace are
match frames, the same whatever the PC's speed.

## What this can't replace

A person nobody presses is not a CPU. He never kicks out of a pin, never gets up faster, never reverses, never goes
for a weapon and never picks a move. So these still need a match with the real CPU (`svrtest match`, or
`match ... pads=0,-1` here): pins and kick-outs by the CPU, CPU weapon pick-up and use, CPU reversals, CPU targets and
run-ins, match endings decided by the CPU, anything about difficulty. Entrances, menus and online are not covered
either.

## Rules for a good test

- Every check needs its must-fail twin: a test where the same check has to come out the other way (the opponent out
  of reach: `chair_light_miss`; no weapon: `no_chair`). A check that can't fail proves nothing.
- Prefer `hurt` to `reacts`: health is the game's own word for "the hit landed".

- Wait on the game (`wait p1 holds`), not on time (`frames 120`).
- Keep `within` short: a FAIL should come quickly.
- One thing a test. The name says what is tested.
- A test that passes must pass 10 times of 10 (`--repeat 10`) before others rely on it.

## What a test can do today, and three files to copy

| can | how | state |
|---|---|---|
| start straight in a match, any rule, up to 6 people, nobody a CPU | `match people=... rule=..` | proven |
| put people anywhere, facing any way | `place` | proven (the far twin misses) |
| lay a hand weapon or a weapon mod in front, pick it up, swing, drop | `weapon`, A, X, A / B | proven |
| take a weapon from under the ring | the wheel recipe above | proven |
| check a hit: health lost, the victim's motion, the frame | `wait p2 hurt`, `p2 motion`, the trace | proven |
| check a miss, an empty hand, "nothing happened" | `expect not ...` | proven |
| pictures at a step, from the hand's side, close camera | `shot`, places turned by 180 degrees, `--match_camera=2` | proven in the ring; outside it the camera stays wide |
| work the pause menu, restart the match | `wall on`, presses | proven |
| many tests in one game start, each from a new match | the runner does it (RESTART MATCH between them) | proven for repeats of one test |
| the same result again | `--repeat n`, `--in-start n` | proven: same motions, frames, health; places within 0.1 |
| a second person doing one thing at a set moment | `p2 press ...` | the steps exist; not yet used in a test |
| a bare strike on a standing opponent | X | starts (motion 3128); reach and damage not measured |
| grapples, Irish whips, pins, finishers, climbing, dives | pad steps | NOT yet tried: the presses and distances have to be found per move |
| tables, ladders set up, backstage objects | - | NOT yet |
| a CPU's own behaviour (kick-outs, reversals, weapon use) | - | not this tool: see "What this can't replace" |

Templates, in `tools\dev\templates\` (copy one, change the lines marked `<<`):
`weapon_hit.test` (proven), `weapon_from_under_the_ring.test` (proven), `strike_on_standing.test` (the frame is
right; its distance is a first guess and it has not been run as a whole).

## Not possible yet

Setting health, limb damage and momentum per person (reading health works); a weapon straight into the hand; starting someone groggy, on the mat, in
the corner, on the apron or on a ladder; tables and ladders put up at a place; a check on which weapon is held. These
need the game's own data first - ask the Testing chat.

## Proven so far (23 Dec)

- Direct boot into the match with every person a player: the passive opponent stands still, no AI runs.
- The booted match has the same rules as the one reached through the menus (the live rule block's 64 bytes are
  equal), so a weapon hit no longer ends an Extreme Rules match.
- A placed person really is there: `place` uses the game's own placer, and the must-fail twin of the first weapon test
  (`chair_light_miss`, the victim 50 units away) misses.
- `chair_light`: pick up with A, swing with X, the victim hit where he stands 33 frames later, 10 health.
- **Three separate game starts of one test gave the identical trace** - every motion, frame, health value and place
  (the three sword runs, one hash). A controlled test repeats.
- One test costs about 2 minutes, nearly all of it the game's start.

Not yet shown:

- Several weapon tests in ONE start: the second and later tests of a start came out differently (a strike became
  the weapon's two-person move), so something a hit leaves behind is not reset yet. Until it is, give each weapon
  test a start of its own (the runner does that by itself).
- The same result with `--speed`.
