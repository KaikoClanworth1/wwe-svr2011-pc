# SYM's room code

`port/src/sym/`: what SmackDown! Shut Your Mouth's rooms do that the HCTP core has no function for. The lines it reads are in
`20_rooms.md`, the rules in `port/tools/sym/re/`, the design in `sym_code_design.md` there.

**State of everything here: written, not built, never run.** It passes the compiler's syntax check against the core with the drafted
room hook; that shows it compiles, not that it works.

## 1. What it adds

* **One interpreter for a table of objects.** Lockers, car, boiler doors, windows, shelves, sprinklers and alarm are rows of data: a shape, a
  motion, a model that takes its place, the act of the man who hits it, what it switches on.
* **Parked cars** dented by men hurt on them, and **traffic** that brakes for a man or a weapon and pushes.
* **Vehicles to drive:** a bike and two cars, steered by a wheel; the bike can spin and hit.
* **A train** with a timetable, doors, panes that break, and a trip to the next room.
* **Snow:** snowballs that hit, foot prints. **Heights:** a ladder down, drops by place, a whipped man against a plain wall.

## 2. How it was done

1. Each routine was read in the program first (its rule sheet names the address), then written anew on the core's functions.
2. The core offers one hook, `RoomGame`: a room with `game sym` calls this code each update, for each man, and for its button. A room without
   the line never meets it.
3. What the core does already is not done again: acts, falls and landings, climbs, doors, effects, sounds, weapons.
4. The code was checked against the 14 rooms' files with a script: every area, motion, model and link a row names. Missing: the shadow models
   of the driving cars and the glass effects 201 204 226 227 228 304 340 381 (SYM places them in none of the rooms that switch them on: nothing to build).

| file | has |
|---|---|
| `sym_rooms.cpp` | registration, reading the lines, shared helpers, the table of acts |
| `gimmicks.cpp` | the interpreter |
| `cars.cpp` | parked cars, traffic |
| `vehicles.cpp` | bike and cars to drive; two of them, and a man and one of them, part by their balls (`symballs`; his six), a tenth of the overlap each, as in SYM: a man shoves a parked one along; nobody is pushed through a wall of the room for them (the walls have the last word, as in SYM `0x2ca950`); two men in a hold are pushed as one; a standing grapple takes a man off the bike into a hold, but at a car's driver it is a blow without damage, and only from where SYM's ball reaches him |
| `train.cpp`, `snow.cpp`, `boiler.cpp`, `furniture.cpp` | as they say |

## 3. What is in the mod

Everything a room maker would change is in `hctp.txt`: the rows (`gim`), motions (`gkey`, `gcar`, `tkey`), models, places (`symspot`, `sympost`,
`symfall`), the train's pieces, doorways and panes. The men's acts are in the room bank. No list of rooms or objects is in the code, except
that snow is looked for in rooms 134 and 136 only.

## 4. Data, and what is still hard-coded

| | where | to make it data |
|---|---|---|
| shapes, motions, models, links, delays, fades, acts of a hit | data | - |
| what a **type** means (what is hit once, what swaps its model) | `gimmicks.cpp` | keep: it is the language, not content |
| SYM act number -> key and how the act ends | table `kActs` in `sym_rooms.cpp` | a line `act <number> <part> <key> <end>` |
| 60 updates of rest, shutter speeds, 301 updates shut, sounds 99 194 195 | `gimmicks.cpp` | more numbers in the row |
| train's timetable and speeds, sounds | `train.cpp` | a `train` line |
| a vehicle's top speed, wheel, acts, sounds | `vehicles.cpp` | a `vehicle` line; the best next step for modders |
| which rooms have snow; print and ball distances | `snow.cpp` | a `snow` line |

## 5. How it fits a `.svrmod`

The rooms, bank, sounds and weapons are the mod; this code is part of the game. A mod using only these lines needs no code of its own, so any
other room, not just SYM's, can say `game sym` and place its own rows. On a game without this code the room still opens: the unknown lines are
passed over and the objects stand still.

Online both games must decide alike: chance comes only from the core's shared numbers, and no man counts as a COM man there.

### 5a. Written 24 Dec, not built

* **Own runs trigger nothing** (the user's wish; SYM's code does count a player's own run): only whipped, thrown or striking men set objects off.
* **Furniture** (`solid <prop> x y z r ..`, `furniture.cpp`, 25 Dec): it is pushed and slides, as by SYM's code (`re_sym_world.md` 3.7; not seen in a played SYM).
  A piece goes at about half the speed of who pushes it and stops as he stops; walls hold it; one piece shoves the next; whipped, thrown and lying men and
  loose weapons push it too; back in place at every visit and rematch. Its balls, ours too, go with it. No new line in `hctp.txt`.
  **Ours, not SYM's:** the man is put wholly outside (SYM: a tenth of the overlap an update); a piece stops before a man who isn't pushing it, and before it is 0.8 in another
  piece, which it shoves by half of the overlap; one point for a man on his feet (SYM: six balls; since 26 Dec one who lies, gets up, falls, is hit or is in a move with somebody has SYM's five on his bones too, a tenth each), one ball of 2 for a weapon; a weapon in flight pushes but isn't turned aside.
  **Nobody is shut in:** the room's floor is searched once per visit (cells of 1.5), and a step that would cut a man or a gate off from the largest free floor isn't made.
  Who walks into a narrow place himself pushes the piece away from it. Tried outside the game with the VIP Room's measures (walls guessed, men walking at random, 1.2 million updates):
  984 times in a narrow place, always out by one straight walk, in 50 updates at most; never a gate cut off.
* **Several models in one object** (25 Dec): `gimstack <gim's name> <prop's name> <model>:<storey> ..`, after the gim's line; storey = how far that model
  lies below the prop's place (y down), 3000 apart. `PutCar` moves the object up by the storey of the model it wants (the car's body or its beam) and
  shows it only then. One line an object, any number a car; its prop is `symoff`, its name must not end in `_m<number>`. Models without such a line stay
  props `<gim>_m<model>`. Only drawn: it reads the car's place, nothing of the match reads it, and it adds nothing to the check of the updates online.
* **Weapons at a gate**: a room with `game` keeps its own. A held one is let go, every entry finds the room's at their first places. A piece that is
  gone is made anew by its model number, whichever game's model that is.
* **Who can be beaten by whom (25 Dec, `RankAllows` in `hctp/lying.cpp`).** SYM's `ChkRank` 0x2306f0 puts every man in one of three ranks by his
  overall rating: below 70, 70 to 79, 80 and more. A man of a higher rank is only beaten after as many special moves as he stands ranks above the
  other: one or two. It is asked at a cover, a finishing hit and a hold's tap. The rule and the count of special moves are SYM's and 2011's own.
  **The two limits in the port, 84 and 92, are ours, not SYM's.** SYM's scale can't be used as it is: its best man has 90 and 12 of its 70 people
  have 80 or more, 2011's best has 98 and 54 of its 84 have 80 or more, so most men would be of the highest rank. 92 and 84 were chosen so that
  about the same share of 2011's roster falls in each rank as in SYM (12, 16 and 42 of 70). To change them: the last line of `rank` in
  `RankAllows`. A mod superstar's rank comes from the seven ratings in his own record, without the match's bonuses.
* **The "Press Y" text off the screen: no code change.** The prompt is HCTP's, drawn at the **top** middle, 3 % down the 16:9 part of the
  window (`DrawHudPanel`), and tied to no room, camera or SYM data. In the 1920 x 1200 window it is about 92 to 146 units down, so inside the
  picture by the code. The test pictures can't show it: they leave out everything drawn over the game. At Windows' 225 % that window is
  4320 x 2700 real pixels on a 3840 x 2160 screen (the user's log); if it is centred, the top 270 are cut off, and the text lies at about
  230 to 306. Potential cause: the centring was not seen. New play folders get 1600 x 900 (3600 x 2025 real), no full screen (the user's wish).

### 5b. After the user's game of 24 Dec (exe_s5), not built

Potential fixes, none seen in a game.

* **Fire throws him on** (678): up (13912), down (13913), landing (13915). It landed him where he had stood; now it lands him under his body, 57 off,
  on whatever is there. Coming down on a parked car (100 to 103) breaks that one, as SYM does (`CCarGimmick` 0x292570); passing through a car that
  burns (42) counts as a blow to it (0x29a3b0). SYM needs three blows before the fourth blows a car up; that stays. His landing slides on 24, so he
  drops off a roof's edge. A man who hits a second burning car falls there (660), as in
  SYM (`CheckAttack` 0x2952d0); written 27 Dec, not built. Parking's own three stand too far apart for it (119 between, he flies 57): made for other rooms.
* **Cars whole again**: a motion of one frame was held in the update it was asked for, before its pose was ever copied, so the broken car showed its
  rest pose. The same when the room was entered again. `kLeastShown` = 4 updates first.
* **A dented car has no wheels: SYM's own.** `CCarGimmick` draws one model; after the dent `SetSkinModel` puts 1110 to 1113 in the whole one's place, and
  those have no wheel bones (03 to 06) nor wheels. The wheels go in the dent motion (50102, id 0, part 1): the four bones fly off and turn, 23 to 28 frames
  long. Part 2, one frame, then holds the broken body 2.1 to 2.7 lower (`7e`: 100 2.50, 101 2.06, 102 2.05, 103 2.67), so it lies on the floor; the model
  file alone ends 1.8 above it.
* **A broken car's collision**: SYM swaps it (2102 to 2112). The code does so when the `_m111x` prop has `tris=`; no mod has them yet.
* **Lockers and bins**: he comes out with the room's walls left out (`Coll::Pass`), as at HCTP's locker; with them his place was inside the locker's own
  walls. The motion p2 after he is out is gone: SYM (0x2963f0) plays none.
* **Train**: its props are placed only when it moves (`MoveRec` stops a prop's motion, so the doors never opened); its sides, which have no thickness
  in the data, are solid; no prompt for door 900. With a player aboard it leaves, black from update 60, and at 92 the room changes ([G]: SYM shows its
  camera trip 15921).
* **Traffic**: the push is there and was not found to be wrong; the user's log has no line that shows a touch. Now one line a touch, always:
  `g421_9 at 437 is touched: 1 pushed out of it`.
* **A man who floats at a car**: not found in act 340. HCTP's logs of the same act (12516) have the feet on the floor when he is placed at foot height;
  placed at his hips he would be 9 too high, so `Play` stays as it is. Two causes are fixed: the climb's end 5 over the bonnet (sym-anims, e2498cf5)
  and the fire's landing above.

* **Weapons of the room just left** (found by sym-weapons in the user's log): the first time a room was left they came back into the next one and were
  noted as its own. They are put away again on every update that finds them, and never noted. What moves them back is not known. A pick-up spot
  could also take one that was put away; no more.

* **Third round, after exe_s7 (s7_chain)**. Thrown off 1105 he came down where he had stood: the check for a floor knew only the room's own triangles,
  and most of the Parking's floor is the game's ground at 0, which has none. The ground counts now. A wall in his way stops him before it
  (log: `a wall in his way`). Written, not built.
* **A log trap: a man's place is not his body.** During a grapple `pos` (his root) can stay behind while the act carries his body away; `body` and the
  feet say where he is seen. In s7_hurtnear `pos` stood inside car 102 for two seconds while the body was over the car's far edge and then on the floor behind it.
* **Second round, after exe_s6 (K1 b: FAIL)**. He lay in the air beside 102 for 415 updates and dented nothing. Two causes. The landing's way goes 24 on, off
  the roof, and lowering him by hand does nothing: the game sets the height of a man in an act anew from the act's start. Now he goes into the fall
  660 there. And the change to the landing eased his body from the last act's way, 43 ahead of the new place, so for some updates he was past the car
  when the car looked for him (read from the paths and the core's blender, not measured). Now taken at once (`SnapRoot`), and the car looks for 20 updates.
  A right run says `hurt on g102_1`, `slides off after the fire`, and `g102_1 stands there broken`.
* **A man came through the closed wall of the standing train** (exe_s7, s7d_ride). 2011's walk does not start from the man's place (+288): it keeps
  its own, one for each of six tracks, in the data at `*(f+2600)` (+3680, 832 apart), and writes +288 from it every update. The game's correction out
  of a wall and its own placing move both; `PlaceBody` moves only +288 and the body. So our push held the number while he walked on into the wall,
  past its middle, and out on the other side. `MoveMan` (`sym_rooms.cpp`) moves both, and his physics body and root by the same step where they are off his place (a swing, a blow, a throw). Used by every push (train, cars, bike, shutter, posts,
  furniture), by the train's hold on who is inside and by its ride. Read from the recompiled code; written, not built. Rule: whoever moves a walking man uses `MoveMan`.
* **The rolling train carried a man along who stood close beside it** (exe_s9, V19). Its front reaches 3 past its edge, and `PushOut` pushed to the nearer side: forward, on every
  update. Now a body goes round a corner, as in SYM (`PlaceStandard` 0x2c9c10; `CTrainGimmick::MyAction` 0x2935b0, tools/sym/re/re_sym_world.md 2.6), and the pieces 0, 1 and 2 are
  one-sided (`FacePush`, train.cpp): 1 is a wall ahead of the front that puts men aside first. He is met from 3, from 4 while he walks. Written, not built. The game: `edge`; he is put aside within about 10 units, no row of pushes along z.
* **V19 again, exe_s10: the train rolled on while he stood in its way** (x 97.7 on the platform's edge). Our watched area asked for his height too (`InArea`, within 6 of the
  track's), SYM's never does: there the train stays braked for him. Weapons on the track stop ours until somebody takes them, SYM's takes them away. Fixed on top of
  main cd7cb577, not played. **What it brings:** a man knocked out there, or a computer's man who stays there, holds the train for as long as he does, without end. That is SYM's own rule
  (`CTrainGimmick::MyAction` 0x2935b0, state 0: no counter, re_sym_world.md 2.6). The risk: no train, so no way to Times Square, until he is gone from there; gate 121 stays open.
* **Everybody aboard sank through the moving train's floor** (exe_m4, m4_tour2i: the ride back by gate 140). `HoldAboard` put his height (+292) back on every update, but the
  walk's own height (above) sank by 0.08 on every update and wrote it anew: 9.8 under the floor as the train stood, and it put him out beside it, into the platform. The ride out has it
  too, unseen: he isn't drawn there after a second. Now `HoldAboard` moves both (`MoveWalk`). [C] read from the update log; potential, not built. Rule: whoever sets a walking man's
  height moves his walk too. And whoever is under the platform for 30 updates, by whatever way, is put on it (`OutFromUnder`, ours: SYM has no such rule): the platform's wall holds
  from the track's side only, so there was no way out.
* **The train left without the man in it** (exe_s6, K5). In the closed doorway a door leaf pushed him outward, over the edge of the area that rides along.
  Who is inside is now decided once, as it leaves (his side of the shut doors), and he is kept inside until the doors open again. A log line says
  `fighter N is shut in`. A man stepping into the doorway while the doors shut still opens them, as SYM does.
* **A Station without Times Square** (25 Dec, in place of 4d091368, which kept the doors shut): the train is SYM's own that leads nowhere (re_sym_world.md 2.6). It opens its
  doors and can be boarded; it shuts them only when nobody is in a doorway or inside, and leaves empty. A man who stays in it holds it for as long as he does. Written, not built.

| no. | test (exe with this) | right when |
|---|---|---|
| K1 | 126: whip a man four times into 1105 (x 223, z -291), a picture every 0.25 s | `blow 1` to `blow 4`; feet on the floor at 1 to 3; then `thrown by fire from .. lands at ..` about 57 away, `hurt on g102_1 (thrown by fire): a dent`, and the picture shows 102 broken |
| K2 | after K1: wait a minute in the room, then out by gate 123 and back in | in the room 102 and 1105 stay broken; after the gate both are whole again, as in SYM (a room entered is a new one; corrected 27 Dec) |
| K3 | 133 and 126: whip a man into locker 281, bin 272 | he walks out in one go, no `free place: .. in a wall`; the door opens once and shuts once |
| K4 | 123: wait for the train, no key pressed | no prompt at any time; pictures of the doors open, 44 frames after `stands, its doors open` |
| K5 | 123: walk into its side while it stands and while it rolls | he stops at it; game log `the train pushes fighter N by dx dz` |
| K6 | 123: board, wait; also with only the COM man in it | COM: `is shut in`, he rides away and comes back with the next train. Player: `is shut in`, `is aboard`, black, then `door 900 (room 123) -> door 140`, `arrival: held` |
| K7 | 124: walk, then run into a car that has braked, from the side and the front, `SVR2011_TEST_HCTP_LOG=1` | `is touched`, and his `pos` never inside the car's box |
| K8 | 120, gate to 128, back, 128 again | second entry of 128: its own number of weapons `back at their places`, not 8 more; none of 120's in the pictures. The line `had come back, put away again (update N here)` tells when they return |
| K9 | 123, the train in, doors open: hold a man walking at its closed wall for 10 s, from outside and from inside | `pos` x never goes 82.74 <-> 99.32; feet and head stay with `pos` (head within about 4); the pushes in the game log stay small, about one step (under 1.5), and do not grow |

## 6. State

| part | state |
|---|---|
| `src/sym/` | played with aids up to exe_s8 ([90_testing.md](90_testing.md)); what came after it, and the merge with HCTP, is written, not built |
| hit test | [G] a rectangle and the man's reach stand in for SYM's triangles and limbs |
| hammer throw | [G] caught in 2011's whip from frame 48 to 56 |
| damage in a locker or by the bin throw | as SYM: what the man's (the thrower's) last attack does; that is read from 2011's own record while he attacks |
| fire | 12 / 9 / 3 / 1 when he lands (678 part 112). The flying man hurts who he touches, once each, by the height he strikes at [G]. Log: `thrown by fire, strikes fighter` |
| a snowball | as every thrown weapon in SYM (0x17821C): he loses what his own last attack takes (nothing without one), on the part the ball's place in the room's list names, and reacts by the way he faces; the core's `ThrownWeaponHits`. 2011's own thrown weapon may hurt him as well: the test must show |
| landing hard, over 25 down | as SYM: 13911 and his last attack's damage. The stun comes with the act: its event 95 has the value 32 at frame 73 (13902, over the rail: 200 at 101), and 2011's own handler adds it to its stun timer (read, not played) |
| weapon from a pick-up spot | lies before him; 2011's pick-up takes it with the next press. SYM puts it in his hand |
| train floor | `train_200` brings its triangles, right at the stop only; while it rolls a man at its height is held there |
| train trip | out: camera 15921, the men aboard not drawn from update 60. In, by gate 140: everyone aboard the coming train, camera 15920, drawn from update 360. A set without the two camera lines: black after 92 updates, arrival at the gate. While a man is inside and its doors are open it is seen through (`Through`, train.cpp: 208 for its body, its roof 209 and both doors down to 48 of 128, in 50 updates each way), solid again as it leaves. With a player aboard the song fades 360 updates after it leaves and begins anew in Times Square (`AudioRestart`), as at update 120 of a gate A COM man who rides away alone is not drawn until the next train is 125 away (`RoundAgain`); before, his body stood at z -549 for 255 updates [C m6_trainback]. Potential, not run. |
| vehicles | wheels turn with the way (the cars' from the set after `mods_8`); the bike's brake light needs eight models `lamp_0` to `lamp_7` from the converter. SYM has no tyre marks; walls and the push of their body are [G]. **Getting off** is RB: 2011's pad word has it at 0x800, not at SYM's 8. **After the spin** (and after getting on) it stands 4 updates in act 1900 before the stick counts, so that 2011 reads its frame 0 (it takes a key only in the update that stands on it); before, the bike came back under him over 50 updates. **A rider is hit like anybody**, as in SYM: `VehicleReach` tells the core how far a blow reaches him (`RoomGame::rider`), so a computer man comes and strikes about every second, and a blow puts him off; a snowball too; not during the spin. **A man the spin hits** staggers by SYM's `GetYarareAction` 0x162040: 300 or 330 in front, 390 / 391 beside, 370 behind; with the room's `symballs` line the bike strikes by its own four balls, leaning as in the motion, against the 15 of the man (`Touched`): his knees, left shin or right thigh 410 / 411, his hips from the front 400; without the line by its outline, as before. Bike and cars are kept out of the walls by the same balls. It takes what the rider's last attack of all took, on the one part that is touched (`SpinTakes`; nothing if he hasn't struck yet); was that a weapon's swing, he staggers harder, 330 and 380 for 300 and 370 (`HeavyBlows`); and a runner hit from the front goes down by 2011's own acts for it, 1370 to 1374 (SYM's 350 / 420). **Ours, not SYM's:** while the spin strikes, the bike pushes nobody aside. SYM pushes on, but by a tenth of the overlap an update for each of the two, so the bike sweeps into him and its balls touch; our push sets a man clear of the outline at once, where the balls would miss him. **Test aid** `SVR2011_TEST_HCTP_RIDER=<44, 101 or 103>`: the first computer man is put on that vehicle a second after each arrival and sits still; off it, he is put on it again after ten seconds of standing about. The computer never gets on by itself, in SYM neither. **Shadows:** a flat dark picture under each, props `shade_44`, `shade_101`, `shade_103` with `blend=<weapon>:0`, moved with the body (`Shade`; a set without them: none). **The bike's spin** carries it 10 aside, 12 on and 39 degrees round; it stays there (SYM 0x37d524), before 26 Dec it jumped back |
| snowballs, foot prints | read from how the ball and the man move; the core reports neither yet. Ten prints for the room (props `print_0` to `print_9`), SYM has ten for each man |
| COM ways | `ways.cpp`: SYM's five way functions (123, 125, 126, 127, 129), areas and way points as read. The core's `follow.cpp` asks for one when the straight way is shut, and always at the train's side. Log: `follow: fighter N .. the room's own way to fighter M` |
| replay recorder | SYM's rooms have more moving models than 2011's table holds; the clearing of those not drawn now stops at the end of the frame's row, in the ring too (`hctp/replay_table.cpp`). The log line `replay recorder: ...` gives the parts and the room for them. A potential fix for the hang after a win |
| red alarm light, light in parts of a room, sweat | `sym_effects.cpp`, sym-effects' |

[G] = a value or method of ours, to be set by a played test.
