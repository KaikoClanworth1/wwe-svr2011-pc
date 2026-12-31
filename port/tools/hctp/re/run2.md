# HCTP run 2: the core's first build against the baseline (17 Dec 2026)

Build: `svr2011_dbg.exe` 17 Dec 12:56 + `rexruntime.dll` 12:57 (hctp-full-fix, core steps 1-4: split, per-update log, state
reader, act player), copied to `E:\SvR2011 Work\hctp\exe_base`; the baseline's exe is kept as `svr2011_dbg_base.exe`
there (its own full set with the old rexruntime: `exe_base_0941`). Mods: `E:\SvR2011 Work\hctp\mods` as the converter
rebuilt them (rooms 33, 35, 36 moved +100 / +127.5 / +138 in z; door leaves as props; collision fixes). All games in
game2 through `test/room.ps1`, one at a time. Runs: `E:\SvR2011 Work\hctp\runs\r2_*`, `t_room30_*`.
[C] seen in the log / per-update log / a shot; [L] likely; [G] guess.

Two things change what the numbers mean:
- The baseline's faults come from the state dumps (1 a second or 10 a second); run 2's from the per-update log
  (60 a second, with poses). The rules differ: run 2 counts "frozen" only past 10 s (baseline: 5 s) and doesn't judge
  standing still, and its falls need a pose change to "down". So a fault kind gone is a hint, not proof; compare.py
  judges the baseline by its own watch.json (judged again with the rebuilt mods, room 33's moved walls made up 27
  crossings - fixed: compare keeps A's own verdict, `--rejudge-a` to override).
- AI matches differ run to run: judged by kind of fault, not by count.

## 1. Room 30, AI match: the core holds

`r2_hctp30_ai1/2/3`: three 3-minute AI matches - no crash, every match to its quit, fps median 56.1 / 56.8 / 57.0 (baseline
54.3 / 52.5), worst frame 220-580 ms. Act 0/1 was entered 19 times in run 1 and every time he got up (20 / 21) or was hit
[C]. Nobody stayed down without the 2011 down timer counting (one long knock-out in run 3: act 1 for 15.5 s while +1760
ran 2976 -> 1440 - the game's own, after five 7400 pair moves in a row).

watch.py on the per-update log, all three runs: no fall without a cause, no wall crossing outside a pair move, nothing
frozen. Notes: run 1 "free place: fighter 1 ... in a wall, nearest free 1.5 away" (the act player pushed him off the cage
panel after 12545); run 3: act 15490 (2011's weapon act) ended with a 14-unit jump that put KANE inside the intact
cardboard stack 202_1 at (135.3,-424.7), u 2299 [C] - an act end the act player doesn't own.

svr-fighter's open guesses, from the per-update log (lines sent to that chat):

| guess | what the log says |
|---|---|
| updates per motion frame = 2 | **wrong: 1.** t +1.0 per update in 16,177 same-act pairs, +2.0 in 342; the core's own notes: "after 76 updates (frame 78.0 of 98)" [C] |
| act 0 / 1 | lying face up / face down [C], pose lyingup / lyingdown; then 20 / 21 getting up, or a hit (430) |
| get-up waits while +1760 > 0 | **not always**: u 3545 act 0 with +1760 = 310 got up at u 3546; u 8175-8641 act 0 for 466 updates while it ran 996 -> 148 [C] |
| +1760 unit | about one per update (5109 x -1.00), faster at times (-2.0 / -2.25, 2294 updates); it also runs while he stands (u 5392, act 59, 194.75) [C] |
| he stands in 20500 after an act | yes: into 20500 from 1700 x12, 12225 x6, 7556 x4 ...; t stays 0, pose idle [C] |
| an act with no jump at its end | the act player ends it: "12545 ... is over (held its last frame) after 4 updates -> feet act 1700" [C] |
| pairs come out "linked" | not seen: no pair act ran in these matches |
| sphere sizes vs running speed | spheres r 2.0-3.5 (flags 10 / 11), the hit spheres 3.2 (23C); run 0.84 a update max 0.91 - no tunnelling at run speed; act-end jumps of 16-39 in one update [C] |
| sup (+457 bit 0) = supported | **no**: never set for a man standing still (3497 idle / stance updates all 00); it is "pushed up this frame" only [C] |
| yaw: (sin y, cos y) faces forward | **wrong: (-sin y, -cos y).** Walking +x yaw -1.75, +z yaw -3.10, -z yaw -0.03; a strike turned him to yaw 1.92 toward the opponent at (-52,+18): atan2(-dx,-dz) = 1.90 [C r2_calib]. Facing set with (sin, cos) from a prop's yaw or a wall is turned 180 [L: the user's "turned animations"] |

## 2. objtest room 30

Buttons settled first (`r2_calib`, `r2_calib2`, scripted pad): X = strike (3128, mask 1) and the action button; **run =
LB with the stick** (0.74 a update against 0.29 walking; RT, RB, LT, LS, A, B walk); the run stays act 20500, pose idle -
not 2011's Dash acts 50 / 51, so HCTP's "own run" (mask 2, CheckHammer) can't see it [C]. A ~1 s after the press -> act
220 [L grapple]. Start facing: `start=` takes the yaw in degrees (facing 0 -> yaw 0, facing -z). A strike turns the
striker toward his opponent wherever he is, so strike tests park person 2 beyond the object, in line.

17 tests (`py objtest.py tests/room30.txt`; table `runs\objtest_room30*.md`): **14 pass, 3 fail.**

| test | result | kind |
|---|---|---|
| 202 stack: running strike knocks it over, weapon 17 | PASS | |
| 202 stack: walking into it does nothing | PASS | |
| 203 cage front: grab, tear down | PASS | (the tear came with one 300 ms X hold: see below) |
| 203 cage: grab and let go | PASS (2nd try) | kit fault first: X held 300 ms counted as presses and tore the panel (12507 -> 12508 after 12 updates, "presses 1, 2, 3" on consecutive updates) - **core fault [L]: a held X counts every update as a press**; HCTP counts presses |
| 206 railing: strikes knock it off | **FAIL** | not done yet (triggers) - and he went **over the railing**: strike 3505 toward the opponent below carried him through the railing's collision (box z -512.7..-502.7) to the ground 30 down, u 88-179, railing never hit [C] |
| 207 crate: run into it, shut in | **FAIL** | not done yet: he ran into it (att A8 = the crate) and stopped; the port triggers only on a whipped run (59), and the player's run isn't a Dash act |
| 208 ground switch: shutter, cart, re-arm | PASS | |
| 208 upper switch | PASS | |
| 209 pipes: strikes, lead pipe weapon | PASS (2nd try) | kit fault first: strikes turned toward the opponent (parked behind) |
| 210 valve: steam 32, drums fall, closes | PASS | |
| 215 valve: steam 34, no drums | PASS | |
| 218 drums: strikes knock them over | PASS (2nd try) | kit fault first (as 209) |
| 212 roof: two knock-downs break it (AI on the roof) | PASS | |
| climb cage front (12503) | PASS | |
| climb ladder | PASS | |
| climb crate stack (12541) | PASS (2nd try) | kit fault first: started on the stack's footprint |
| jump down off the cage top (12505) | **FAIL** | not done yet (falling): walking off the front edge he fell 30 into 285 (u 150-175) - the same as the baseline |

Kit fault found and fixed on the way: a rerun of the same name went **inside** the old run folder (Move-Item), so
the first retries checked the old logs; room.ps1 now replaces the old folder.

## 3. Rooms 31-36: one walk and one AI run each, against the baseline

| room | walk fps (dumps every 6) | AI fps median / min, worst frame | faults new in run 2 | faults gone | look |
|---|---|---|---|---|---|
| 31 | 51.8 (41.8) | 55.8 / 45.5, 1022 ms | none | none | as before |
| 32 | 54.0 (48.2) | 57.0 / 55.2, 210 ms | none | **walk through the breakable wall gone** (3 crossings at (157,-412) in the baseline, none now); 6150 "frozen" (rule change) | wall shards still hang in the air round the sandbag in every shot [C]; the EXIT doorway now shows its glass door leaf instead of black [C] |
| 33 | 53.4 (47.3) | 56.8 / 55.0, 202 ms | none | **shop window / wall crossings gone**, the pole drop gone (the walker didn't climb a pole this time) | **no green patches** on the street [C] |
| 34 | 53.2 (47.4) | 59.6 / 54.6, 247 ms | AI: 2 crossings of room wall tri 8 at (205,-426) in a strike (3130) [C positions; L the strike's push] | | **no black band** at the bottom: ground and barriers in front of the camera [C]; sky still black |
| 35 | 53.7 (47.8) | 56.8 / 56.0, 249 ms | none | fountain-basin flags gone - but the walker's path didn't cross the moved basins (z -386..-341 now), so **not settled** | bars and streaks **still** in every shot; camera still never on the wrestlers [C] |
| 36 | 52.8 (51.6) | 56.6 / 55.6, 723 ms | AI: crossed tower 707_5 (tri 558) in a strike (3941) at (200,-449) [C] | basin flags gone (path as 35: not settled) | mint fence smaller, still at the bottom; cyan shafts still [C] |

fps went up everywhere (AI medians 55.8-59.6 against 51.6-56.8) [C]; the per-update log costs nothing visible.

## 4. Room 35's dark bars: hctp35 against the d35_* variants

Walk runs `r2_hctp35_walk`, `r2_d35_nos_walk` (tower + telephone 's' group left out), `r2_d35_nolight_walk` (light
cones out), `r2_d35_noprops_walk` (props 5000 below). Contact sheets `sheet8.png` in each.

- hctp35, d35_nos, d35_nolight: the long dark bars and the cyan / green streaks in every shot [C].
- **d35_noprops: no bars, no streaks** in any of the 8 shots [C].

So the bars and streaks are **props** (room 35's: lions 700 / 701, sand 703, fountains 705 / 706, fountain throws 710 /
711) drawn with vertices far off - not the stage's 's' layers or light cones [C by elimination; which prop: L - the
fountains' water (CGmFountain p2 / p3) or the sand, the only props spread over the square]. The camera misses the
wrestlers in all four variants: not a prop problem.

## 5. Rooms 32, 33, 34

- 32 breakable wall: collision holds now (walk run: no crossing) [C]; its pieces are still drawn all at once in the air
  [C shots 10-160 s] - not broken in the walk run, so this is the rest pose of the broken / falling models.
- 33: green patches gone [C].
- 34: black band past the ground gone [C].

## What the core should look at next

1. Yaw convention (-sin, -cos): every facing the room code sets from a prop's yaw or a wall.
2. A held action button counts as many presses (cage tear after 12 updates of one held X).
3. Act ends the act player doesn't own can drop a man into a prop (15490 -> 20400 into the intact stack).
4. Strikes carry a man through a prop's collision and off the walkway (206 railing) - push-out during strike moves.
5. Not done yet, as planned: triggers by HCTP masks (railing, crate), falling / jump down, climbs from walls.

# Run 3: build 2 (e4730a82, svr2011_dbg.exe 13:36) with mods_next (17 Dec, afternoon)

Exe and DLLs in `exe_base` (the 12:56 set kept in `exe_base_1256`); mods `E:\SvR2011 Work\hctp\mods_next` (door leaves,
doorcam, fx, own sounds, climbattr 1). Runs `r3_*`. One start-up crash (`r3_door206` first try: guest read 0x40040700 in
rexruntime's XThread::Create during xstart - the runtime's thread-name lookup, not HCTP; the coordinator told Main; the
rerun started fine).

## 1. objtest room 30: 12 of 17 (`runs\objtest_r3_room30.md`)

| test | result | why |
|---|---|---|
| 202 x2, 203 x2, 208 x2, 209, 210, 215, 218, climb ladder, climb crate stack | PASS | ladder and crate stack now climb from the wall ("climb: fighter 0 walked into it attr F4 / FB ... wall normal ... -> act 12503 / 12541, yaw 0.00 / -0.80": facing the wall) |
| 206 railing | FAIL | the opponent parked below turned X into dive 3505 (mask 1), which passed the railing from inside its box and landed him on the ground (u 88-170); the core fixed it after build 2 (72b95edd: a striker inside a railing's box knocks it over) |
| 207 crate run-in | FAIL | running is seen (start=run, mask 2 at u 124-126) but HCTP's act 12032 isn't in the bank; the core added 12632 (0f830c79) with a rebuilt hctp30 (`mods_next_r30`) - next build |
| 212 roof | FAIL | the AI fell off the roof before a knock-down on it - the test can't settle it |
| climb cage front | FAIL | he touched DF only while turning, then A5 (the panel's own attribute) head-on - no climb; fixed after build 2 (b17bcc55: an intact panel climbs as DF). In the AI walk the CPU did climb the front on DF |
| cage jump down | FAIL | test fault: HCTP's jump is X while walking toward the edge (GapIn); the test walked off with no X - the game's own drop (20500, lands in 285). Test changed: X near the front and the east edge, plus a walk-off control |

## 2. Door scenes (hctpworld), doors 202 and 204

Sheets (a shot every 0.2 s, labelled from the scene's start): `runs\r3_door202\scene_door_scene_door_202.png`,
`runs\r3_door204\scene_door_scene_door_204.png`. Both scenes run 197 updates and switch rooms; the HUD hides for the
scene and comes back; nobody lies down (doorcheck.py). Faults [C]: the superstar comes out from behind the leaf toward
the camera - his body moves 22.9 into the room along the door's way out (doorcheck) - the exit act is turned 180; the
camera spends 0.5-1 s inside a wall or the floor after the switch; both fighters land on their spots at the switch and
then sit outside the new room's box for 33-64 of the next 66 updates (204: at (238.3,-513.3) in room 31). Causes sent to
svr-fighter by the coordinator (exit act turned; the old act's body position leaks into the arrival). 206 / 209 left for
the next build. The fade isn't in the logs (dbg shots have no overlay): a fade= field was asked of the core.

## 3. Room 35's bars (props 5000 below by group, `test/propsdown.py`)

Long dark bars = the lions 700_0 / 701_1; cyan / green streaks = the fountains 705_3 / 706_4; sand nothing [C: they go
only with their group hidden; sheets `runs\v35_groups*.png`]. Sent to hctp-effects.

## 4. AI and walk 30-36 against run 2

No crash, no fall without a cause, nothing frozen; AI fps 55.2-56.8. New: room 32 "steps off a treadmill" (12659) ends
6 outside the front wall (142.7,-356.9) and both fighters walk back in through it; room 30 a game pair act (5006) ended a
wrestler past the front wall (128.1,-415.5). Gone: 34's and 36's strike pushes through walls. Basins walked through on
purpose (`tests/basins.txt`): the rim (attr E3) now starts a wall climb (12628) onto the fountain's middle at y -20.6 -
nobody walks through it; whether HCTP climbs the rim is open [G].

## 5. Effects (pictures, `runs\r3_fx_*\sheet.png`)

- Generator, room 31 (fighters put by it): sparks and a smoke puff on the electrocuted man at 6.5-8.5 s [C]; fence
  knocked over; car doors and bonnets off; the trailer pair act "linked" [C log].
- Broken wall, room 32: the wall breaks at 7-8 s, pieces fly and fall, the wall is gone after 11.5 s [C]; before the
  break pieces hang in the air as before; the camera sits in the wall for the first 2.5 s.
- Steam, room 30: "steam 32 on", "steam 34 on", the drums fall, sound 162 plays (handles 0 / 1) [C log]; the jets are
  off camera in both runs (the match camera follows the wrestlers at the valves; the jets come out 25-40 away) - not seen.
- Fountain, room 35: the fountain fx rows run from the start (always=1) [C log]; no water spray visible at the basin
  (20.5-24 s); the streaks of the fountain props are there; the camera frames the wrestlers for the first 5 s, then not.

# Run 4: builds 3, 4 and 5 (17 Dec, evening)

Build 3 = c60eda7a (mods_next), build 4 = 2d5be0a6 (mods_still), build 5 = 43e7ada5 (mods_pal, else mods_still).
Runs `b3_*`, `b4_*`, `b5_*` in `E:\SvR2011 Work\hctp\runs`. No crash and no hang in any of them.

## Fixed-view pictures (new aid SVR2011_TEST_HCTP_VIEW; `test/overlay.py`)

- The fixed view keeps the match camera's own zoom: the field of view changes per shot (18-45 deg). Calibrated on
  fighters at known places (b3t_calib): image right = -x, image up = -z for a camera looking toward -z [C].
- Black beyond a floor edge in a fixed view is the game's culling for its own camera, not a missing piece: a missing
  stage piece counts only if a normal camera shot misses it too (coordinator, b4_road35: road, bus, buildings drawn).

## Room 35 lions

- Build 3: no variant draws a lion; the long streak is the lion's own mesh, stretched; v35_lion_node2 hides the streak
  by removing the lion [C/L]. Build 4 (mods_still): unchanged. Build 5 + mods_pal (bone palette): the streak is gone in
  the wide view [C]; whether the lion stands is checked with a normal camera (b5_lion_normal).

## Prop turns (b3t_*, top-down)

Stack 202 is drawn along its own collision; car 310 and the forklift were drawn at our turn [L]. Build 4's mods_still
turned the car half round: it now sits inside its collision box [C, b4_car310]. Still records: every room "placed N of N",
no element place/turn mismatches (31: 17, 35: 5, 36: 7) [C].

## Water (v35_water, then mods_still)

The water as an additive stage layer shows as see-through falling water / a cyan jet [C]; before, only the bowls' flat
green surface.

## Doors (hctpworld)

| build | way out | arrival | fade | 206 / 209 |
|---|---|---|---|---|
| 3 | ok (turned exit act fixed) | FAULT: on the spot at the switch, then 1700 -> 20500 puts him back at the pre-switch place (237.7,-515.8) | ok | not run |
| 4 | ok | FAULT: re-placed every update for 60, "arrival: NOT held"; the place comes back through f+0x24->+0x100 | black held 60 updates | not run |
| 5 | ok | FAULT: still NOT held; coll before= at update 1 = the stand-up place in the old room; f+0x54 words lag f+0x24 by one update | clear 94-113 updates after | not run |

## Room 30 object tests, build 3 (`runs\objtest_b3_room30.out`): 17 of 19

All pass except 207 crate run-in (he touched the crate one update after his run ended - core 988197f4 / d2e4ec75,
build 5) and 212 roof (no knock-down on the roof: the two CPUs were boxed apart by 221/222's climb-out collision for
100 s - core 5c0c9ecb, build 5; the test is now scripted, plus 212_roof_ai). New check in uwatch: standoff (AI pair idle,
not closing in, over 20 s).

## Forklift, build 4

Drives forks first to the west (x 198 -> ~135 along z -381.25) through free floor [C]; FORKSEAT moves the driver toward
the lift's east end. The crate's hit was not run (the opponent wasn't in front of the forks).
