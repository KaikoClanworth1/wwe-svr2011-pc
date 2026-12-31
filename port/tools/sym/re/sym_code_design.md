# SYM's own room code: design

For `port/src/sym/` (plan of 23 Dec 2026).  Rules: [re_sym_vs_hctp.md](re_sym_vs_hctp.md) (H), [re_sym_world.md](re_sym_world.md) (W),
[re_sym_rooms.md](re_sym_rooms.md) (M).  Everything here is **written, not built** until the test list says otherwise.

The code registers one `RoomGame` named `sym` (hook: `core-43-roomgame.patch`).  It changes nothing in a room without `game sym`.

## 1. Files

| file | does |
|---|---|
| `sym.h` | the `gim` record, helpers shared by the files |
| `sym_rooms.cpp` | registration, reading the lines, handing each callback to the parts |
| `gimmicks.cpp` | the interpreter of the records (H 1.1-1.7): one for all rooms |
| `cars.cpp` | parked cars (H 1.8), traffic (H 1.4) |
| `vehicles.cpp` | Plaza B's bike and two cars (H 7) |
| `train.cpp` | the train (W 2.6, M 23) |
| `snow.cpp` | snowballs, foot prints |
| `boiler.cpp` | ladder, the drops, whipped into plain walls |

## 2. Which callback does what

| callback | SYM features | core functions |
|---|---|---|
| `line` | `gim gkey gcar` and the lines of section 3 | - |
| `update` | motions, links, delays, fades, traffic, train, shutter, jets, vehicles under way | `PlayRec MoveRec ShowRec FadeRec DropCollision RestoreCollision FxRow FxRowStop PlaySe SpawnWeapon DropWeapon PlaceBody` |
| `fighter` | hit test, lockers, bins, hammer throw, ladder, drops, plain walls | `StartAct StartPair PlaceFighter HipsOf Whipped OurAct TestJumpAct` |
| `find` / `use` | pick-up spots, vehicles | `StartAct SpawnWeapon` |
| `on` | "get off" on a vehicle, "" in a locker | - |
| `forget` | all of its state | - |

Decisions:

* **No attack masks, no button objects.**  The test of H 1.1 for every record; the man who strikes gets the reaction himself (`StartAct`, not
  `HitReact`, which spares a striker).
* A COM's own run never counts, only when he was whipped.  Online no one is a COM (`P2POnlineMode`), so both games decide alike.
* The object's shape is its `b<2nnn>` box turned on the floor, not its triangles.  All of SYM's hit objects are boxes or near it [l].
* A model shown later stands 1000 below the floor (`symoff`): it is moved into place, not switched on.
* The keys of SYM's acts are not in the core's table of ends: every `StartAct` here gives its own `.end`.
* Damage: only 664, 676, 1661 and 1658 and part 112 of 678 hurt the man himself; values: H 4.2.  1661 and 1658 have no row in
  SYM: they take what his (the thrower's) last attack does, kept in `Blows` (`sym_rooms.cpp`).
* Act traps (H 5.1): 676 is `13911` and (330, 0) is `13930`, never the core's acts of those numbers.
* Chance only from `RoomRand`.  Timers as they are; motion frames x 2 (`Ticks`).

* Read again while writing: the train is **not** hidden 60 updates after it leaves (W 2.6, point 7).  `SetDispFlag` 0x29a070 hides the men and
  weapons aboard.  They ride along with it (`IsAreaIn2` 0x299c20).  Its doors are solid from the first update of shutting.
* The bike and the cars steer by different curves: sin(90 deg x sin(90 deg x speed)) for a car, half the speed in it for the bike.

## 3. Lines asked of the converter

Already there: `game name climbattr comrides prop gim gkey gcar fx spawn`.  Still needed (places in room space, as in `gim`):

```
weapon <gimmick id> <folder> x y z yaw         for every gim of type 47 and 60 (the core's own line)
symspot <name> x y z yaw                       ladder_up ladder_down train car_101 car_103 bike (more: free names)
sympost x z r                                  50006
symfall x0 x1 z0 z1 y0 y1 cx cz                who is between y0 and y1 there is dropped, toward (cx, cz)
prop veh_<44|101|103> <model> sym ...          the three vehicles, at rest, recs= box=
prop train_<model> <model> sym ...             200-209 as they stand at the stop, recs= box=
tkey <act 20 part> <key>                       train and doors
trainbox <n> cx cz hx hz y0 y1                 its 14 body pieces, in SYM's order, at the stop
trainarea <door|inside|watch> cx cz hx hz y0 y1        doorways, inside, watched track
trainwin <n> <1000|1001> <prop name> cx cz hx hz y0 y1   its panes
fx 444 / 445 / 452 3 <effect> 0 0 0 0 0        snow puffs, extinguisher spray: placed by the code
prop print_<0-9> <model> symoff ...            foot prints: flat models, laid by the code at each step
```

A room without a line simply lacks that feature.

## 4. Asked of the core (svr-fighter)

**Answered 23 Dec:** 1, 2 and 3 are made on this branch ([core_edits.md](core_edits.md)); 5 and 6 are read in `snow.cpp`; 4 and 7 come later.

None of these blocks the rest.  1 is needed for anything to run.

1. **`core-43-roomgame.patch` in the build SYM is tested on.**  All rooms.
2. **`wallclimb.cpp` `kRules`:** 0xF7 whipped -> 13902 (679, over the rail; Boiler Room).  0xFC own -> 13900, whipped -> 13901.
   A key missing from the bank does nothing, so HCTP is not touched.
3. **A room change without a door scene:** `ChangeRoom(ctx, base, door id, who)`, callable from `update`; the caller did its own scene.
   Station's train.  Until then the train uses `GoThrough` with door 900, which has no fade of its own.
4. **The push-out of `moving.cpp` in general form:** `PushOutBox(base, cx, cz, hx, hz, turn, top, bottom, skip)`.  Traffic, train, vehicles.
   Until then `sym.h` has a small one of its own.
5. **An event for a hit by a thrown weapon:** (man, weapon, from the front).  Snowballs, both winter rooms.
6. **An event for a step sound:** (man, foot place).  Foot prints, both winter rooms.
7. **`follow.cpp`: a goal given by the room,** or none.  Station's doors while they are open, Boiler Room's two floors.

Not asked any more, done in SYM's own files: ladder places, drops by place, whipped into plain walls, hammer throw into the bins (caught
in `fighter`, which runs before the core's `WhipInto`), damage seen on parked cars (read from the man's health), snowball in his hand.

## 5. Not known

* The exact window of the hammer throw: SYM catches act 800 at tick 48; 2011's 8030 is taken here from 48 to 56, as the core does.
* What 2011 does when a mod weapon lands in a man's hand by code; the pick-up spots put it at his feet if that fails.
* If the end of 13902 (679) puts him on the lower floor by itself.
