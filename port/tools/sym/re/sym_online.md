# SYM's rooms online: what the code needs (sym-code, 24 Dec 2026)

By reading, branch sym-merge-hctp. Nothing here was run online. The rules are HCTP's (core-online-rooms.md in its chat's notes); core's common
work is the "49 online base". Words used: STEP = one update of the match, the same on every PC. LOOKS = seen or heard only, decides nothing.

What it comes to: SYM's own code uses no clock, no rand(), no pad of this PC, and leaves a held frame alone (Update returns at steps 0).
One real danger: the CAMERA. The rest is made safe by core's match step, or is small.

## Files of src/sym

| File | What it does | Rule: keeps / breaks | Fix |
|---|---|---|---|
| sym_rooms.cpp | the update of all below, posts, solid furniture, pushing out, who is a COM man | Held frame: kept (steps 0). COM test: BROKEN, online nobody was a COM man, so a COM man could get on a bike or start the train's trip | DONE: Com = core's ComputerMan |
| sym_rooms.cpp | steps when a slow PC makes 2 updates in a picture | BROKEN until core's match step: one call for two updates | core 1 (core-49-match-step.patch) |
| gimmicks.cpp | the object records: waits, switches, blows, jets, lockers, shutter, alarm | All counted by calls. Two draws of RoomRand (one switch by chance; which of three acts in a steam jet), in play, men in slot order: right row | core 1 |
| gimmicks.cpp | explosions: flight, whom he strikes, the next car, where he lands | From positions, floor and walls of the game: kept. The flights' notes stayed for the next match: BROKEN (left-overs differ from PC to PC) | DONE: ForgetGims. hypot, remainder: core 4 |
| cars.cpp | passing cars, parked cars | Look and speed by RoomRand (solid, they hit): right row. Speed and brakes by calls | core 1, core 4 |
| train.cpp | arrival, doors, trip, floor, panes, pads stopped in it | By calls, no draws. The rider needs the COM test. Pads: written into each man's own input, decided in the step | DONE (COM). core 1. To see: that the words stay stopped after lockstep hands the buttons out |
| vehicles.cpp | bike and cars of Plaza B | Reads the raw stick (as on the screen), so no camera in it; buttons held. sin, cos, remainder decide where it goes | core 4; is that input the shared one (asked) |
| boiler.cpp | ladder, drops, whipped at a wall | Ladder down asks the stick's way in the world: goes by the camera | the camera below; core 4 |
| ways.cpp | the COM men's ways | From places only: kept. Not used online until follow.cpp takes ComputerMan | core 2 |
| furniture.cpp | the pieces that slide | PLAY: decides where men can walk. Moved in the match's step only, from the men's, weapons' and pieces' places and the room's walls; `same::hypot`; no draws. The places and the floor's search are in the objects' sum (`SumFurniture`) | none |
| snow.cpp | snowballs that hit; foot prints | Balls: play, by places; prints: looks | core 1, core 4 (balls) |
| sym_effects.cpp | papers, sweat, alarm light, light by place | LOOKS. The men's health is only read | none |
| sym_effects.cpp | the extinguisher's spray | PLAY: whoever stands in it plays act 341. By his act's updates and places, not by the picture: kept | core 1 |
| sym_weapons.cpp | table motions loaded | By the row's text, equal text = equal answer | none |
| fix_camera.cpp | a fixed camera in a big move | Runs in the step: kept. Drew two numbers from the PLAY row and asked "another player" by port: BROKEN | DONE (b050d34c): a row of its own, ComputerMan |
| sym_camera.cpp | SYM's two match cameras | Pure sums; see below | core 4 |

## SYM's branches in the shared files

| File | What it does | Rule: keeps / breaks | Fix |
|---|---|---|---|
| hctp/camera.cpp SymCamera | steps SYM's camera, writes the view | BROKEN: called once a drawn picture and catches up on the men's LAST places. 30 and 60 pictures a second give two headings | step it in the match step, the view only shows what is kept |
| hctp/camera.cpp StickYaw | writes the heading to +696 in turning rooms | BROKEN with it: that number turns the stick | with it |
| hctp/lying.cpp | SYM's lying times, 1 in 256 | RoomRand: right row. ComputerMan: kept. Held pads by the man's own controller, raw stick | is it the shared input (asked) |
| sym_rooms.cpp ForTheHolder | a COM man goes for the title holder, 35 in 100 | RoomRand, one draw a decision, men in order: **both sides draw alike, read in 2011's code 25 Dec.** Only people's pads are sent; every game runs every COM man's AI (control +64). Offline the AI thinks on a thread of its own (sub_827EB100), but with the online flag set (sub_82573F18's block +4, the one that also makes sub_8221D148 take pads from the session) that thread skips it and the same think (sub_827EB728) runs as a task inside the match update (sub_827EB918). So +2728, which the draw asks for, is written in the update's order on both sides. Not played on LAN: a row for it | none |
| hctp/cover.cpp | SYM's cover, count, kick-out | the same; counts by match frames: kept | none |
| hctp/doorscene.cpp | gate cameras, trip shot, pause | Which gate camera: from the PLAY row. MatchPaused reads this PC's pause menu: BROKEN online | camera row (core); no menu test online, as core did in state.cpp |
| hctp/fall.cpp OutOfCar | thrown out of a car | by calls; ComputerMan for the hard landing | core 1, 2, 4 |
| hctp/world.cpp | weapons laid by 'h', left behind, gate 900 | by the number of men and places: kept. Weapon ids are this PC's own | core 6; compare by folder name |
| hctp/wallclimb.cpp, interact.cpp, follow.cpp | ends of a climb, near objects, COM ways | port tests are core's | core 2, 7 |
| hctp/audio.cpp, light.cpp | step sounds, the light on the men | LOOKS | none |
| hctp/log.cpp HoldAboard | the moving train's floor | PLAY, after the game's collision pass, so once an update: kept | none |
| test aids (SVR2011_TEST_*) | tests | would part the PCs if one had them set | off online (core, for both games) |

## The camera
- Level heading only. Eye, height, distance, zoom, shake don't reach the stick.
- Both cameras take it from the men's HIPS (the turning one: round the circle; the holding one: up to 9 degrees by the men's x). Heads and toes
  move only the eye and the distance. So the drawn bones need not be equal, the hips must be.
- The holding one's 9 degrees are under half of a stick's eighth, but 21 places in the game read the number, so it must be equal too.
- Today door views and fixed shots turn the stick too, so which one is on, and from when, is match state as well. They start and end in the step.
- Not known: whether 2011 writes +696 from our view backstage (HCTP's note says three stages do; the comment in camera.cpp says the follow camera
  never does). To log on the first LAN run: +696 beside our heading.

### As SYM does it, and as sym-camera will write it (their answer, 24 Dec; [C asm], in 50_camera.md 19)
- SYM's order in an update (CObjControl::Action 0x12C100, lists 0 to 9): pads, men (3), weapons (4), match camera (5), fixed camera (6). So: the
  camera steps at the END of the room update, after all that places a man; UpdateFixCamera after it (today in sym_rooms.cpp Update, before the men's
  part: to be moved with it). The next step's stick uses that heading.
- The heading kept goes into +696 through core's g_stick_way (next section); StickYaw's write alone is lost.
- In SYM only the turning camera touches the stick (GetTransDir asks IsRotCamera). In the others the heading put in is always straight -z.
  By the cam line's 'turns' (today 120, 122-126, 132, 138), never by a list; 128 holds.
- A fixed shot: the match camera steps on under it. A gate or the train's trip: no steps, the heading stays, and it starts anew at the arrival.
- atan and StickYaw's atan2 belong to the shared maths too; no fused sums in hctp/camera.cpp.

## Core's answers (svr-fighter, 24 Dec, late; its patches lie in HCTP's shared notes, none built)
- STICK: core-49-straight-stick.patch hooks sub_82398678 and writes g_stick_way (hctp.h, radians; pi = looks to -z) over +696, also before every
  update. So no picture turns a man any more. No hook of ours: SYM's update sets g_stick_way from the match - the turning camera's heading, and pi in
  every other room (a room's LOAD puts pi back, a gate between two rooms of a world does not). StickYaw and g_stick_* go then.
- DONE in 11b6e907. AT THAT MERGE (sym-camera): the straight-stick patch alone breaks the stick in the turning rooms, offline too (pi written over StickYaw's number).
  In the SAME merge, HctpCamera's line
      StickYaw(base, is_sym && cp.turns, a[0] - e[0], a[2] - e[2]);
  becomes
      if (is_sym) g_stick_way = cp.turns ? std::atan2(a[0] - e[0], a[2] - e[2]) : kPi;
  and StickYaw, g_stick_ours / was / put, its other two calls and the g_stick_ours line in ForgetCamera go. No build between. For the merge only: it still
  comes from the view; the online one is sym-camera's, on the new tip.
- MATCH STEP: update, fighter, find, use come once per step; exceptions: the 30 set-up updates before the bell (the same number on every PC) and two
  steps in a slow picture. RoomGame::bell() is offered; SYM needs none: Update leaves at steps 0, so nothing of ours has counted by the bell.
- STEP CHECK: RoomGame::sums(const uint8_t* base, uint32_t sum[5]): men, room and doors, objects and vehicles, weapons, random.
- MATHS: src/hctp/same_math.h, svr2011::same::sin cos tan asin atan atan2 hypot (2, 3). std's sqrt, remainder, floor, lround are exact and stay. YawToward,
  FacingX, FacingZ use it. -ffp-contract=off comes with main for port/src: check at the merge that src/sym is under it.
- MATCH START (instead of bell()): `const AtMatchStart fresh([] { ... });` beside a file's own state (hctp.h): runs at the rooms' load and at the bell.
  forget() stays for pointers into the rooms (g_flights: both).
- SUMS: core's are in hctp/match_sums.cpp; ours is a new RoomGame member, added in OUR merge.
- WEAPON PLACES: a room match gives its set of weapons the places from 201 down by folder name; the set is the nearest weapons folder above the
  row. Ours fits: loose test sets have SYM's in Mods/Backstage/_hctp_weapons, a package in its own weapons/ (both games': 14 + 11 = 25, 201 to 177).
  Not to mix: a SYM package without weapons/ of its own would get HCTP's loose set.
- LOOKS ROW: one per file. fix_camera.cpp has its own; PickCamera's goes to hctp-doors.
- INPUT: +52 / +56 are the same words on both PCs. Never the port. KeepPresses takes our A press out first (HctpOnlineWord).
- Open there: held frames after the match is decided; the game's poses are made once a picture, so in a slow one the hips are the picture's before.

## What to compare in the step check (core 5; slots, never addresses)
- Objects: per record state, t, count, mark, cool, what is shown, the man it holds (slot); the waiting switches.
- Vehicles: passing cars' place, speed, look; bike and cars: rider, place, heading, speed; train: state, place, t, rider.
- Men: flight (whose, met, fell), climbing or falling (boiler), last blow, snowball thrown by whom.
- Camera: heading; which fixed shot is on.
- Not: papers, sweat, foot prints, lights, sounds.

## match.txt
SYM's first words count when unknown. Looks, may be left out: symlight, symflash, glass. 'fixcam' counts (heading).

## Order
1. DONE, written, not built: Com by ComputerMan, flights forgotten at a match's end.
2. DONE, written, not built: fix_camera's own row and COM test (sym-camera, b050d34c).
3. With core's match step merged: the camera's step moved into it, and only MatchCam's heading (straight ahead in the other rooms) put into
   +696 right after sub_82398678, whatever shot is on - SYM's own way. sym-camera writes it (50_camera.md 19); tell them when the step is in. The one that matters most.
   The step IS in since 11b6e907 (25 Dec), with g_stick_way in StickYaw's place. DONE too, written, not built:
   sym-camera's UpdateSymCamera sets it in the match's update; its heading, pitch and distance are in the step check; the fixed cameras come after it.
   The referee, who stands by the view: a room match has none. backstage_normal.cpp clears the rule's referee (+33) for every room rule; only 0x21 and 0x76
   had one, and the special referee mode is the ring's.  Not cleared in story mode, which is offline.
4. DONE, written, not built (25 Dec): shared maths (`same::`) in src/sym but for sym_camera.cpp and sym_effects.cpp; the step check (`Sums` in
   sym_rooms.cpp, one Sum.. function in each file that keeps something). Nothing of SYM's needs AtMatchStart: Update leaves at steps 0.
   Open: -ffp-contract=off is on main only, not on hctp-full-fix (25 Dec): it comes to src/sym with main.
Nothing is tested online before HCTP's build 47 and core's fixes. First run: +696 logged, a turning room, 30 against 60 pictures a second.

## What one PC to PC session must show (29 Dec, for 2.3.0; by reading, nothing played)

One session, three matches: no row of ours holds the train's trip, the bike and the sofa together. Picked in the lobby as players do
(`test/lan/README.md`), the same package and the same build on both PCs, no test aid that moves or holds a man, both men driven by pads.
`SVR2011_TEST_TICK_LOG=1` on both.

**A row is right when:**
1. both logs have the row's line, the same number of times, with the same fighter number, thing and act;
2. the step check works (`online: match state the same as player ..`) and no line of either log says the state differs;
3. the match ends the same on both: who won, how, in which room.

Compare the `sym:` lines without their times. A line on one PC only is a fault even if the step check is silent: then the check doesn't count that thing.

| Row | Match | What the pads do | Lines that prove it |
|---|---|---|---|
| L1 | 1, `SYM New York` | nothing: the room is offered and agreed on | both games in the same room, the same men in the same slots |
| L2 | 1 | Station: wait for the train | `the train comes`, `the train stands, its doors open`, `the train's doors are open` |
| L3 | 1 | the joiner stands at the edge as it comes, then steps away | `the train brakes: its way is taken`, `the train rolls on` |
| L4 | 1 | one goes in, comes out | `the train is seen through: somebody is inside`, `the train is solid again` |
| L5 | 1 | inside the train, by each of them, a throw that carries the other far | `a pair move ended` and the `free place` line after it: the same places on both; and he stays where he fell |
| L6 | 1 | strike a pane | `breaks the train's window` |
| L7 | 1 | ride out, both; then the joiner alone | `is shut in`, `is aboard: on to Times Square`, `everyone comes in aboard the train`; `his pad is stopped in the train`, `is his again` |
| L8 | 1 | Times Square: into the way of a rolling car, and beside it | `brakes at`, `drives on`, `is touched: .. pushed out of it` |
| L9 | 1 | on to the Parking by its gates, one by the host, one by the joiner | `door scene over after` the same number of updates |
| L10 | 1 | Parking: throw a man into a car until it burns | `hurt on`: a dent, it shakes; `thrown by fire`, where he lands, the next car |
| L11 | 2, `Plaza B (SYM)` | the joiner gets on the bike, drives, into a wall, off; then the host | `gets on`, `drives`, `free at` with the same place |
| L12 | 2 | drive at the other man; he grabs at the rider | `meets fighter`, `the spin hits fighter`, `grabs at the driver` |
| L13 | 2 | the same with a car | as L11 and L12 |
| L14 | 3, `SYM Backstage` | through the gates to the VIP Room; push the sofa along, then into a wall | `slides, pushed by fighters`, `is held:`, `stands at` with the same place |
| L15 | 3 | a move that ends on the sofa | `body is out of it after` the same number of updates; never `STILL` |
| L16 | 3 | START in the middle of a gate, by the joiner | no menu; the gate goes on; both men have their pads again after it |
| L17 | each | one PC held to 30 pictures a second for a minute | the step check stays the same (the turning camera turns the stick: here it would part first) |
| L18 | between | REMATCH after match 1, a new match after 2 | the train comes from its start on both; no sofa, car or window left as the last match had it |

If time is short: L5, L7, L10, L11, L14, L17: there our own code decides where a man is.
Not in it, rows of their own: computer men (N6), a player dropping out (N8), four and six men, PC to phone, access from a ring match.
