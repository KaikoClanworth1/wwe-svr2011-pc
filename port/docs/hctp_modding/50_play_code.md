# The play code: rooms that react

HCTP = SmackDown! Here Comes the Pain (PS2). Its backstage rooms were rebuilt in SvR 2011. This section covers what the
**game's code** does with them. Rooms and models: `10_rooms.md`. Doors: `40_doors_worlds.md`. Weapons: `60_weapons.md`.
Motions: `70_animations.md`.

Words used here:

| word | meaning |
|---|---|
| act | one motion of a wrestler or an object, called by its number (`12034`). A wrestler's act is also his state: 2011 has no other |
| pair act | one act played by two men together: track 0 the one who does it, track 1 the one it is done to |
| room bank | the motion file in the mod's `gimmick.pac`, holding the room's acts |
| prop | an object of the room: a car, a crate, a locker |
| kind | the word in a `prop` line that says which behaviour the code gives it |
| update | one step of the match, 60 a second |
| COM | a wrestler the computer plays |
| whip | an Irish whip: a man thrown so that he runs |
| hook | our code run in place of, or around, one of the game's own functions (`sub_82xxxxxx`) |

Axes: x across, z into the room, **y goes down** (a roof is at y -30). A wrestler is about 17 units tall.

## 1. What it adds

SvR 2011's own backstage has fixed fights: one act per object, a few hot spots, nothing to climb far or to drive. These
rooms add:

- **Objects that take a man in**: thrown into a crate, a locker, a toilet, a shower, a shelf, a shop window or the side of a
  trailer, he plays that object's own act, and the object plays its half.
- **Objects that fall or break**: box stacks, railings, pipes, drums, a wall in two steps, a cage roof, car parts. Some leave a weapon.
- **Machines**: a switch with a shutter and a rolling cart, valves with steam that burns, treadmills, a swinging sandbag, an
  electric box that hurts and dims the lights.
- **Heights**: climbing by walking or running into a wall, ladders, poles, jumping down, falling off edges with damage.
- **Vehicles**: a forklift that lifts and tips a box, a motorbike that drags and throws a man, a shopping cart, and a helicopter ladder.
- **Traffic**: taxis that run a man over and can blow up.
- **One button (Y)** for all of it, with a prompt on screen.
- **COMs that follow** a player up and round things.
- **A camera** that keeps its heading and fits everyone in; objects between it and a man fade.
- **Match rows** for 2, 3, 4 and 6 men.

## 2. How it was done

### Files

Everything is in `port/src/hctp_room.cpp` (the update of a match) and `port/src/hctp/` (shared header `hctp.h`).

| file | does |
|---|---|
| `room_data.cpp` | reads `hctp.txt` |
| `state.cpp` | turns act numbers into "standing", "lying", "whipped", "striking". No other file does this |
| `act.cpp` | the act player: the only code that starts and ends a room act on a wrestler |
| `fighter.cpp` | puts a wrestler somewhere (place, body and motion root together) |
| `objects.cpp`, `moving.cpp` | props: motions, showing, fading, their collision |
| `interact.cpp` | the Y button and its prompt |
| `climb.cpp`, `wallclimb.cpp`, `fall.cpp`, `sweep.cpp` | climbing, falling, not passing through walls |
| `stuck.cpp`, `whip.cpp` | a man whipped into an object; the way a whip goes |
| `rides.cpp` | motorbike and cart |
| `spray.cpp` | the fire extinguisher: low and high spray, its shots, 300 units |
| `weaponuse.cpp` | what the buttons do with a carried weapon: blows, throw, catch, letting go |
| `armwalk.cpp` | standing and walking with a carried weapon; a man's own stance with empty hands |
| `meter.cpp` | the special meter |
| `cover.cpp`, `hold.cpp`, `lying.cpp` | pins, submissions, how long a man lies |
| `room30.cpp` .. `room35.cpp`, `room_svr.cpp` | what belongs to one room |
| `follow.cpp` | the COM's way to its opponent |
| `comchoice.cpp` | what the COM picks to do: weapon, throw, whip, other opponent, helicopter, cover to break up |
| `camera.cpp`, `light.cpp`, `fx.cpp`, `audio.cpp` | camera, light on the men, effects, sound |
| `world.cpp`, `doorscene.cpp` | several rooms as one stage, doors; weapons that hang in the air come down |
| `match_value.h`, `match_files.cpp`, `match_sums.cpp` | the room's online value and the online step check |
| `log.cpp` | the test log, one line per man per update |

Hooks outside those files: `match_types.cpp` (the menu row, start places, the fight box, the camera's view), `arena_mods.cpp`
(reads `manifest.txt`), `frame_rate.cpp` (calls the room update once per match update), `superstar_mods.cpp` (sound events).
Each acts only while an HCTP row is being played.

### Order within one update

1. `HctpBeforeFrame`: men who must stay where they were put are put there again.
2. The game's own update.
3. The camera's view is built; `HctpCamera` changes it.
4. `HctpRoomUpdate`: states are read, room acts looked after, then objects, vehicles, climbs, falls, the COM, effects and sound.

### Starting an act on one man

1. Check that the room bank has the act: `sub_82394520(bank, act, x, y)`. An act that isn't there freezes the man.
2. Write his place into the motion root ("CMMD", +176..+184). Without this the act starts where he was last *placed*, not
   where he stands.
3. Start it with `sub_82396E80(man, act, x, y, start frame)`.
4. Set collision flags **after** the start, because each start clears them: +496 passes walls and stage floors but keeps the
   ground, +556 no stage collision at all, +564 no push between men.
5. Place him after the start, not before.
6. Watch it every update until it ends.

An act ends in one of four ways: its data jumps to a next act; it stands on its last frame (we put him on his feet, or on
the floor); the game replaces it (a hit), and then we let go; or its time limit runs out. **Every act needs a time limit.**
Default: twice its length plus 120 updates.

An act for him alone takes no weapon along, as in HCTP: what he holds falls (15160, it hurts nobody) before the act starts. Only the way through a door
keeps it (`Act::keeps`). Both men of a pair act let go too. Potential fix for a table that stayed in a man's hands as a window knocked him down.

### Pair acts

Start pairs with the game's own `sub_8218F550`, never as two single acts. Two single starts leave both men without a partner,
and the game crashed in act 1000 because of that.

### Throwing a man into an object

HCTP starts the pair act while the thrower still holds the man. 2011 lets go first, so there are two ways here:

- **Whipped into it, he goes in alone** (crate from its front, locker, toilet, shower).
- **He sticks to it, stunned**, and the pair act plays when someone grapples him there (trailer, fountain). This is how
  2011's own backstage objects work, and the user asked for it. It uses 2011's acts 12210 (tall object) and 12200 (low), and
  the hook on `sub_824B3A88`, where the game asks for an object's pair act.

A whip has 8 directions, picked by the stick (hook on `sub_8231C398`). Before that nearly every whip went along one axis.

### Who gets knocked down

What a man is doing is a mask: 1 strike, 2 own run, 4 whipped or falling, 8 running strike, 16 weapon strike. An object names the
masks it answers to. **A man who strikes an object is never knocked over by it.** The drums are the one exception, as in HCTP.

### Climbing

Each collision triangle of 2011 has one attribute byte. The converter puts HCTP's climb bytes into it (`climbattr 1`), and
`wallclimb.cpp` has a table from byte to act:

| byte | wall | act: own run or walk / whipped |
|---|---|---|
| FE | car roof | 12501 / 12502 |
| FB | crate side | 12541 / 12504 |
| FD | crate top to walkway | 12542 / 12544 |
| F4, DF | ladder, cage panel | 12503 |
| E0 | street ladder | 12669 |
| E6 | up to the top level | 12817 |
| E7, E8 | up a ledge | 12816 |
| DC | truck roof | 12823 |
| DD | other ledge | 12616 |
| E5 | other ledge | 12501 / 12502 |
| F7 | other ledge | 12542 / nothing |
| D9 | other ledge | 12542 / 12504 |
| E3, E2, DE | fountain rim, water, a way through a wall (run only) | 12621, 12628, 12638 |
| DB | out of the broken cage roof | the player, stick held to the wall |

A man climbs when he runs into the wall head-on (within 34 degrees), or keeps walking into it for 20 updates, or holds the
stick into it for 24. The last two are ours: HCTP only asks for the run.

With a weapon in his hands he climbs one front only, FE (a car's side, the box in the parking lot), and only at a run: act 15180, the
weapon stays in his hands (`ClimbWithWeapon`). HCTP and Shut Your Mouth both have this rule. It takes him 12 up and 19 forward in 27 frames.
The locker door is pushed up first and he follows with empty hands (58 frames). The motion comes from the room set's weapon motions
(id 15180, 0xC0 + weapon type). Where the weapon doesn't play that set (2011's own weapons and mods on a trip from the ring, or a type the set
lacks) 2011's own 15180 is used, for the types whose own ends the same way: 2, 3, 4, 5, 14, 30, 43 to 46, 57, 58, 62, 63 (`OwnArmedClimb`).
Refused, with a log line: 15 and 33 (the weapon is put down on top), 61 (goes past the far side of a car), the table (11), the shopping cart, and
on a trip from the ring a mod with a 15180 of its own.

A badly hurt man climbs without a real run: the run button held and the stick into the wall, right at it (`SlowRunClimb`), armed too. Keep this
rule. The user reported on 24 Dec: "injured superstars struggle to get on cars". In HCTP a badly hurt man runs at full speed, armed or not, and the
climb reads neither health nor speed (`re_play_rules.md` 16.1, read in its program); 2011 keeps a man with no health left at a walk, so
here he could hardly get up at all.

**A badly hurt man runs at full speed in the rooms** (the user, 28 Dec; HCTP's and SYM's rooms, their own matches and a trip from the ring, players
and computer men). Only the run: he walks and stands as before, with 2011's limp or HCTP's worn-out stance. 2011 picks one set of motions for all three, each
update; while he runs, and only then, it picks as for a fresh man. The first update of a run is still the limp's. A man slowed by the
match's STAMINA option stays slow. At the ring he limps and runs as before. One
switch for both games: `kHurtMenRun` in `fighter.cpp` (test: `SVR2011_TEST_ROOM_HURT_RUN=0`). Potential, not played.

**He holds the hurt part once** (`hurtpart.cpp`; HCTP's rooms, not with the normal moves on, not on a trip from the ring). With a part under a fifth of its
health, 1 time in 6 as he goes down for a blow on it, or 100 in 256 as he does a move on a dazed man: legs 511, arms 512, head 513, body 514. It plays when he
next stands or walks with empty hands, never out of a run, and again each time he has lain down within 900 updates. Potential, not played.

### Falling

A man high up with nothing under his feet falls: 0.08 per update added to his speed (HCTP: 0.09, not changed yet). Falls over 25 units end in act 676 and
take health off. The amount follows HCTP's rule: 31 per body part, changed by strength and stamina, 20 for a COM of
equal rating. A floor is found by pushing a small sphere against the room's triangles (`StageSphere`, `sub_826AB2E8`).
Slobber Knocker's 1.5 times fall damage is missing.

### Damage

HCTP's acts carry a damage event (86), but 2011 clears the damage record of acts it doesn't know. So the amounts are in the
code: four numbers for head, body, arms, legs (0-31 each). Example: locker `0, 12, 0, 0`, electric box `6, 12, 4, 4`.

**What a hit takes** (`lying.cpp`, `meter.cpp`; written 25 Dec, not played). Every man has 120 of health in each of four parts, head, body, arms and
legs, in HCTP, SYM and 2011 alike; 72 in the ten-minute match. Backstage, 2011 itself makes much more of a hit than those games do. In HCTP's and SYM's
rooms these steps are left out:

| 2011 backstage | in these rooms |
|---|---|
| the mean of the parts a hit lands on goes to all four | each part takes its own |
| a finisher takes 3 times, a signature 1.5 times as much | no factor |
| finishers and dives take up to 3 times as much by the height | no factor |

**Blows** take the source game's own amounts, if the package has them: one `blow <act> <head> <body> <arms> <legs>` line per act
(3000 to 3999, 0 to 31 each, not all 0), read by the converter from the maker's disc. A line that is out of range is refused with a
warning, not used. Which of 2011's blows stands for which of HCTP's is our choice: one hit takes one amount, and a single amount goes to
its own part.

**A man grabbed in the air** (act 660) takes `blow 660 <head> <body> <arms> <legs>`, and the grabber's meter gets it like any hit. Without the line: 0, as 2011
has it. 2011's own record for it is a constant in the program, so the amounts are put there for this one call (lying.cpp, sub_822E1500).

**A reversed special** (meter.cpp, sub_82213AE8). HCTP's rooms: the man who tried it loses one of his stock, the other nothing. Rooms with SYM's
game code: both lose one, and a man with none can't reverse one. The button is 2011's.

**The time for a reversal** in HCTP's rooms (reversal.cpp, sub_8221DD88), for blows, grapples, specials and a thrown weapon alike: the press may be 18 updates old, less
2 for each reversal lately (6 at the least), and half his ability more; difficulty plays no part. Each hit on him takes one off that count, but the more he is
hurt, the higher it stays. A press too early blocks him for 30 updates. OURS: the ability is his own technical rating in 2011, a fifth of the menu's.

Nobody reverses or catches who rides a vehicle, has the cart, or stands, walks, runs or strikes with a weapon in his hands, as in HCTP.

**The computer man's reversal.** `comreverse <state> <difficulty> <blow> <grapple> <armed> <special>` in hctp.txt, above the first room: 16 lines, states 0 on his
feet, 1 in a grapple, 2 groggy, 3 down, difficulties 0 to 3, numbers -100 to 100, which the converter reads from the maker's disc. When his target strikes,
grapples or starts a special, he rolls once and not again for 31 updates: a number from 0 to 99 must be below the line's number + his health in the parts it takes
+ his ability (+ the hits he took in a row, when he is down). Then he presses, and the time above decides as for a player. Without all 16 lines, in SYM's rooms
and with the normal moves on, he reverses in 2011's way. Written 26 Dec, potential until it is played (reversal.cpp, sub_828162C8).

**The other man's special** in HCTP's rooms: a player with two in stock who holds RB has the other man's two specials in the place of his own,
in the first 30 updates (half a second) of the act he is in; it costs two. The computer man never does it (sub_828BE038, sub_822DA8B8). In 2011 it needs an ability and
costs one. All of this was written on 26 Dec, potential until it is played.

Without such a line the older numbers hold, and they are **ours, not the disc's**: blows (acts 3000 to 3499) take 3.5 times 2011's
amount off head and body, 12 at most. Stomps and drops on a lying man (3850 to 3999) take 3.5 times as much off every part, 9 at most.
2011's records are made for the spreading, and without it a punch would take 2 where both games take about 7.

The special meter gets exactly what the health loses.
With "normal moves" on, and outside these rooms, everything is 2011's. `SVR2011_TEST_HCTP_DAMAGE=0` gives 2011's damage back for a comparison.

### Reactions to a hit

HCTP and 2011 choose a standing man's reaction by the same angles and hit balls, but the act numbers don't mean the same thing in both
games. Playing HCTP's number as it is once sent a man 118 units across the street. `HitActOf` (`hctp.h`) therefore turns HCTP's number into
2011's act. `React` (`act.cpp`) first looks for HCTP's own motion in the room's bank, stored under 2011's act number with
**kind 60 + HCTP's variant** (2011 itself uses kinds 0 to 5). So 2011's rules for a man being hit still apply to it. If HCTP has several variants, each
is equally likely. A sound for such a reaction is an `actse` line for act + 65536 x kind. Used by thrown weapons and the extinguisher's
spray. Written, not played; the motions come with set `mods_b51`.

### Loose and lying weapons

2011 rests a weapon on the hit balls of the stock weapon it stands for (`like=`), so a lid hung 2.2 above the floor and an extinguisher 5.8.
A room's own weapon now meets floor and walls with the balls of its `weapon_spheres` line, turned with the weapon:

| act | what | balls |
|---|---|---|
| 15160 | in the air | as in the line, radius at least 3 |
| 15170, 15000 | landing, lying | as in the line |
| 15010 | standing (chair set up, locker door) | as in the line; the chair has a point of its own in HCTP. Only if the set has HCTP's motion 15010 |

- The weapon's own place never goes below the floor. That stop is **ours**: the TV's balls end above its place, and it would sink.
- Every loose weapon falls by act 15160. 2011's own fall (15305) needs a physics body that the rooms' weapons don't have.
- In a room of a ring match that goes for 2011's own weapons too: its physics has no floor under the rooms, and a table let go with B fell through.
- 2011 finds that body by the weapon's **number**, in a table of the game's own. A mod's number can meet another thing's entry there: the chair
  (196) and the pipe (189) did, and were lost when thrown with B: 185 to 200 there are pieces of the Hell in a Cell fence, and a body moves the
  bones of its own names. The rooms' weapons get no body any more (`sub_821B1038`).
- A **player's own weapon mod** outside these rooms is thrown with B when 2011 throws its `like=` weapon and the mod's model has the bones that
  weapon's body moves: 4 chair (`root`, `bone03`), 90 mop (`root`, `bone01`), 15 belt, 60 crutch, 63 trash can, 88 kendo stick, 89 guitar and
  102 sledgehammer (`root`). It then flies with the `like=` weapon's body, whatever its own shape is. Every other mod has no body and stays in
  the hand. The log says for each mod at the start if it can be thrown, and why not. Potential until played.
- One that stands still in the air for half a second is let go again.

Act 15010 is written and not played yet.

### Throwing a weapon

B throws the weapon he holds, 15090 standing and 15100 running; A lays it down. The motions are the weapon set's: a set without a throw for its type
can't throw, and the log says so ("can't throw .. the room set has no motion"). In SYM's rooms the same code runs, with SYM's sets. A man hit while he stands still with
a weapon keeps it, in both games. The bodiless weapons, SYM's rooms and the last two points are written, not played.

### How a man stands

In HCTP a man stands in his own stance backstage too, and in a tired one (1705) once a part of him is under a fifth; thirteen stances never change. 2011 plays one stand for
everybody there. The room's `stances.ymb` has 2011's own stances in the form that walk plays (YMBs, id = the stance's act, x 10). Without the
file it's 2011's stand. Written, not built; no package has the file yet.

### Stamina

HCTP has none. With "normal moves" off, 2011's stays full in HCTP's rooms, so nobody tires from running or drops his weapon for it. Not in SYM's rooms. Written, not played.

### Things that are solid

A prop's triangles (`tris=`) are taken out while it moves and put back when it rests. A second shape for later, such as a crushed car's, is a
`collision` prop with `off=1`: its triangles are out until the code changes over to it. The crushed roof is 13.4 high, the whole one 17.4.
The sandbag keeps men out of it, and the push of a solid thing moves both men of a hold or throw, so that a pair isn't pulled apart. Written,
not played; the crushed shape needs set `mods_b51`.

### Vehicles

A vehicle is a prop that the code moves; the rider is placed on it every update. HCTP's numbers per update are used as they
are at 60 updates a second. A moving prop's triangles can't follow it, so they are taken out while it moves and a box
(`box=`) pushes men aside instead.

- **Ours, not HCTP's:** while a man rides the bike, his size is set to 1.0 for hands, feet and seat (event key 64 in acts 12940, 12941, 12942 and
  12948), so that tall and small men reach the grips. Written, not seen in a picture yet.
- **Motorbike:** top speed 1.3, gain 0.02, drag 0.01, brake 0.02, turn 4.5 degrees.
- **Throw off the bike:** he leaves with twice the bike's speed, gravity 0.09, and slides on at 0.8 of his speed per update
  once down.

### COM

2011's COM walks straight at its opponent. `follow.cpp` learns ways from every man who walks, climbs or drops. When the COM is
far off or on another level it steers the COM's virtual stick along those ways (hook on `sub_8221D480`). Near the
opponent the game's own AI is back. A COM never starts a door by itself.

`comchoice.cpp` makes HCTP's choices where they differ from 2011's. Each time the COM is free to act, one number from 0 to 99 is drawn from
the room's shared random numbers, and HCTP's chances decide: fetch, throw or put down a weapon, change opponent, whip into a wall, go for
the helicopter, break up a cover. What the draw leaves over is 2011's AI. The way to whip comes from `whipdir` lines: floor triangles with one of HCTP's directions,
247 to 255. With the normal-moves option on, 2011's AI keeps these choices, except for the cardboard boxes and the helicopter.
Written, not played as a whole.

### Camera

HCTP keeps one heading, turned at most 9.2 degrees, pitch 11.25 degrees, and fits the distance to the men's spacing. This is
laid over 2011's follow camera. Move, finisher and replay cameras are left alone.

**The farthest distance is always at least 450**, on purpose (`kFarthest` in `camera.cpp`). HCTP has no limit: it backs off
until both men fit. Our indoor rooms ask for 300 or 260 (`dist=100,300`). Those were guesses from the size of the rooms, and
they lost a man from view: one on the forklift, 141 units from the other. So a far limit under 450 does nothing today; a
larger one counts. The near limit works as written.

### Match rows

A row plays the parking lot's rule: 0x1B + `area` for 1 on 1, 0x70 + `area` for more people. Triple threat, fatal 4-way
and 6-man take the people and teams of 2011's ring rules.

### Limbs

2011 gives each man a physics doll that bends his limbs away from things. Along thin walls and railings the doll was caught and
dragged the man through the floor. HCTP has no such physics, so it is **off for the whole match** in these rooms (hook on
`sub_8216F378`; the test aid `SVR2011_TEST_HCTP_LIMBS=1` leaves it on). There is no switch for it in `hctp.txt` yet. The new pose is also taken at once instead of blended, where a blend would drag the body
from the old place (`SnapPose`, `SnapRoot`, hook on `sub_82390150`).

### Traps, with their cause

| what you see | cause |
|---|---|
| a man stands at an old place when an act starts | the motion root wasn't written before the start |
| he is thrown 10-30 units at an act's end | the game re-bases his place onto his body at every act start |
| he walks into the room through a wall | walls hold from their front only. After an act that travels, walk the way back and test it (`CrossBack`) |
| he is pulled through a wall | the triangles are wound the wrong way |
| he hangs in the air | an act left him up there; 2011 only drops walking men |
| a prop shows in the wrong pose for one frame | its rest act wasn't set in the first frame |
| a prop stays solid after it fell | its triangles are part of the stage; list them in `tris=` |
| the camera jumps for one frame | his body place is his feet right after we place him, his hips after the game moves him |
| things stop as the match ends | the match frame counter stands still after a pin. It is not a pause sign |

## 3. What is in the mod

A mod is a folder in `Mods/Backstage/<name>/`:

| file | needed | what |
|---|---|---|
| `manifest.txt` | yes | the row and the match |
| `arena.pac` | yes | the stage |
| `gimmick.pac` | yes | props, climb spots, room bank, effects |
| `hctp.txt` | yes, with `hctp=` | everything below |
| `vs/bstage_BG07.dds` | no | picture before the match, 1024 x 512 DXT5 |
| `sounds/`, `audio/` | no | see `30_audio.md` |

### `manifest.txt`

One `key=value` per line. Common keys (`type`, `id`, `name`, `author`, `version`) are in `BACKSTAGE_MODS.md`.

| key | type | default | example |
|---|---|---|---|
| `row` | text: the menu row. Without it the mod replaces 2011's backstage | none | `row=HCTP Backstage` |
| `menu` | text, up to 24 letters: the submenu of BACKSTAGE the row is in, 14 rows a page. Not run yet | `HCTP` for `hctp=30`-`39`, `SYM` for `100`-`199`, else `MORE ROOMS` | `menu=MY ROOMS` |
| `world` | the folder beside this one that has the rooms (arena.pac, gimmick.pac, hctp.txt, sounds), a name, not a path (a path or a folder without arena.pac: the row is left out, with a log line): several rows can each start in another room of one world. The row's own folder has its manifest and `vs/`. The row starts in the world's room `hctp=`; `gimmick=` is the world's, the same in each such row; that room's weapons come from `weapons=`, not from its `spawn` lines. Not run yet | the row's own folder | `world=hctpworld` with `hctp=33` |
| `layout` | a whole number, in the mod's own manifest (the one with `rows=`): the way its files lie. This version knows 1; a mod with a higher one is left out whole, with a log line. Lines and files the game doesn't know are ignored and don't raise it. Not run in the game yet | `1` | `layout=1` |
| `area` | 0-6: which of 2011's rooms it stands in for. These mods use 0 | none | `area=0` |
| `hctp` | room number; over 0 turns this whole section on | 0 | `hctp=30` |
| `gimmick` | 4 characters: the package name in `gimmick.pac`. No two mods may share one | none | `gimmick=78WB` |
| `box` | x, z, half x, half z: the fight box | the parking lot's | `box=181.5,-477.3,94.1,67.6` |
| `camera` | largest camera distance | the game's | `camera=300` |
| `camera_height` | lowest camera height | the game's | `camera_height=45` |
| `start` | places `x,z,facing[,y]` split by `;`. With **exactly 15**: 2, then 3, 4 and 6 men | the parking lot's | `start=192,-440,90;168,-440,270` |
| `weapons` | `model,x,y,z,yaw` split by `;`, or `none` | the parking lot's | `weapons=hctp_can,223,0,-453,180` |
| `load_weapons` | models that may appear later in the match | none | `load_weapons=hctp_bat,hctp_pipe` |

At most **8** rows can be installed at once.

### `hctp.txt`

One line per thing, fields split by spaces. Lines below a `room` line belong to that room. Unknown lines are skipped without
a word, so a typing error shows only as something missing.

| line | fields | default | example |
|---|---|---|---|
| `room` | number, first and last stage model, first and last object id, first object act, floor x0 x1 z0 z1, first and last triangle, first and last climb spot | one room, no line | `room 31 46 80 1040 1080 13000 90 280 -540 -380 700 1400 40 60` |
| `prop` | see below | - | |
| `weapon` | object id, model or weapon mod, x y z, yaw: the weapon that object leaves | yaw 0 | `weapon 209 hctp_pipe 158 -30 -544 0` |
| `spawn` | model or weapon mod, x y z, yaw: lies there at the first visit | yaw 0 | `spawn hctp_can 150 0 -430 90` |
| `steam` | jet id, valve id, x y z, direction x z, length, half width, half height | - | `steam 32 210 119.8 -45 -538.4 0.7 0.7 16.6 7 5` |
| `pole` | id, x y z of its foot | - | `pole 512 200 -30 -460` |
| `heli` | one line per point of its flight: frame, x y z, turn in radians | - | `heli 0 24.5 -60 -391 3.1416` |
| `key` | act, length in data frames (30 a second) | taken as 300 | `key 12634 151` |
| `climbattr` | 1: climb from the walls' attribute bytes; 0: from climb spots | 0 | `climbattr 1` |
| `comrides` | 0: COMs never take the forklift or motorbike | 1 | `comrides 0` |
| `cam` | room, then `yaw= pitch= dist=min,max k= pad= solo= ease=` | 9.2, 11.25, 100-450, 2.5, 12, 20, 0.12. A `max` under 450 has no effect (part 2, Camera) | `cam 30 dist=100,300 k=2.5` |
| `stagefade` | stage model, x0 x1 z0 z1, opacity while a man is in there | - | `stagefade 12 150 190 -520 -470 0.22` |
| `light` | room, ambient r g b, then three times direction x y z and r g b | 2011's light | see `10_rooms.md` |
| `door`, `doorcam` | - | - | see `40_doors_worlds.md` |
| `fx` | - | - | see `20_effects.md` |
| `sound`, `music`, `amb`, `actse`, `se`, `doorse=` | - | - | see `30_audio.md` |

### The `prop` line

    prop <name> <object id> <kind> <attribute> <x> <y> <z> <turn in radians> [options]
    prop 425_6 425 treadmill 166 131.78 0 -368.58 -3.14 recs=164 tris= p=1287,0,6,5,7,11,75,76,77 m=1287 still=164

| option | what |
|---|---|
| `recs=` | its records in the gimmick package, one per model |
| `m=` | its models, in the same order |
| `tris=` | its triangles in the stage collision (taken out when it falls or moves) |
| `box=` | x0, x1, y0, y1, z0, z1: its solid box |
| `h<id>=` | the same six numbers for a trigger shape |
| `zone=` | the same for the place where a man must stand to use it |
| `p=` | numbers for its kind, below. The first is number 0 |
| `still=` | records drawn without a motion |
| `mry=1` or `-1` | how its turn is written for the renderer |
| `off=1` | out of the collision until the code puts it in |

### The kinds

"act n" is an object act: it is added to the room's first object act (12700 when there is no `room` line). "act 120xx" is HCTP's number for a wrestler
act, found at 12600 + xx. Every number here is written by the converter, from the disc.

| kind | behaviour | numbers read from `p=` |
|---|---|---|
| `stack`, `throw`, `drums` | falls when struck or run into, fades, may leave a weapon | 3 act; 4 fade starts, 5 fade lasts |
| `wall` | cage panel: grab with Y, mash to tear down (11 presses) | none |
| `roof` | shakes on the first knock-down, breaks on the second | none |
| `switch`, `shutter`, `cart` | the switch opens the shutter and sends the cart | none |
| `valve`, `puff` | a valve and the steam puffs it shows | none |
| `crate` | takes a man in and shuts | none |
| `car` | door and bonnet break; crushed by a fall onto it | 7 roof shape; 8 door shape; 9 bonnet shape; 10-13 acts |
| `repeat` | jolts at every hit | 3 act; 13 updates until it can again (60) |
| `power` | electrocutes, dims the lights | 1 shape; 2 act 120xx; 13 updates until it can again (300) |
| `hammer` | trailer side: stick, then the pair act | 7 act 120xx |
| `movecar`, `path` | background car and its path points | 3-5 path object ids; 6 longest wait |
| `forklift` | drive, lift, tip | 4 box act on the forks; 5 box act as it drops |
| `boxsupply` | gives the forklift a new box | 1 shape |
| `bike` | drive, drag, throw | 0 top speed; 1 gain; 2 drag; 3 brake; 4 turn in degrees |
| `pushcart` | push, shove, send off | none |
| `locker` | takes a man in, lets him out | 2 act 120xx in; 3, 4 door acts; 6 shape; 7 act 120xx out; 8, 9 door acts |
| `toilet` | the same | 1 shape; 5 act 120xx in; 7 act 120xx out |
| `shower` | the same | 1 act 120xx; 4 shape; 7 door act |
| `rack` | shelf shakes | 1 act; 3 shape |
| `rackweapon`, `fade` | the thing on the shelf falls; leaves a weapon, or fades | 3 act; 5 wait before the fade |
| `tv` | falls, sparks | 2, 3 acts |
| `brokenwall` | cracks, then breaks | 2 shape; 6 act |
| `sandbag` | swings, knocks men over | 3 push of a strike; 5 push of a whipped man |
| `treadmill` | run on it, three speeds | 2 radius; 6-8 acts |
| `window` | breaks | 5 shape |
| `traffic`, `anchor` | a taxi and the end of its lane | 1 anchor id; 2, 3 first and last taxi kind (540-543); 4 longest wait |
| `heli` | hang on its ladder | none |
| `lion` | climb a statue, dive off | 2, 4, 6 shapes; 3, 5, 7 acts 120xx |
| `fountainthrow` | stick, then the pair act; needs `zone=` (its middle is the fountain) | none |
| `svrcar`, `svrobj`, `svrpart`, `svrzone` | the first SmackDown vs. Raw's rooms 25 and 26 | see `room_svr.cpp` |

`neon`, `collision` and `weaponhit` are written by the converter; no behaviour is tied to those words alone.

### Settings of the game that matter

`BACKSTAGE MATCHES` (`backstage_normal`), in these rooms: every man grapples with his own moves and a pin anywhere wins, no K.O., with the
option off or on and online too (HCTP's rule, `re_play_rules.md` 17.25; in the source since 25 Dec, not played yet). The option picks the
covers only: off, HCTP's (a cover is won or lost by the worn body and the last move, no meter); on, 2011's with their kick-out meter,
offline only, one on one and two on two. In 2011's own backstage rooms the option is what brings own moves and pins: off, one fixed throw and
a K.O. win.

## 4. What is data and what is still hard-coded

**Already data:** where props stand and their models, solid boxes, trigger shapes, many act numbers, weapons they leave, start places,
floor limits, steam jets, poles, the flight path, camera numbers, light, effects, sounds, doors, lengths of acts,
the bike's speeds.

**Still in the code.** This is the work to do before a modder can build their own room. The "should become" column is a proposal.

| what | where | should become |
|---|---|---|
| **One behaviour per kind, written by hand** (41 kinds) | all room files | a small set of general behaviours with steps in data: "falls", "takes a man in", "pair act", "breaks in n steps", "vehicle", "switch starts these" |
| Limb physics off for every room | `fighter.cpp` (`sub_8216F378`) | `limbs 0` or `1` in `hctp.txt` |
| Rooms picked by number (30-36, 25, 26) | about 29 tests in `fall`, `follow`, `interact`, `room30`, `room_svr`, `wallclimb`, `hctp_room` | a switch per feature in `hctp.txt` |
| Objects picked by HCTP id (202, 206, 209, 210, 218, 340, 540, 550, 604, 622) | `room30.cpp`, `objects.cpp`, `room33.cpp`, `room_data.cpp`, `hctp_room.cpp` | options on the prop line: fall act, fade times, mask, what it sets off, what it leaves |
| Acts named in code: grab, tear, switch, valve, burn, crate, shutter, hit reactions | `hctp.h` (12505-12559) | act names in data, e.g. `act grab_wall 12507` |
| Which act number belongs to whom (12500 room 30, 12600 wrestler acts, 12700 or 13000+ object acts, 12800 heights, 12900 door exits and vehicles) | `hctp.h`, `state.cpp`, `RoomKey`, `HighKey` | one free range per mod, given out by the tool |
| The climb table: byte to act | `wallclimb.cpp` `kRules` | `climb <byte> <act> <whipped act> <walk 0/1>` lines |
| Farthest camera distance, at least 450 | `camera.cpp` `kFarthest` | the `cam` line alone, with a warning in the tool when two men no longer fit |
| Fall numbers, landing acts and damage | `fall.cpp` | defaults with an override line |
| Drop zones of rooms 30 and 33 with fixed coordinates | `fall.cpp` `OverDrop30`, `OverDrop33` | `dropzone` boxes with a push |
| Ladder tops of room 33 | `interact.cpp` `kLadderTops` | `laddertop x y z` lines |
| Where objects fade while a man is behind | `objects.cpp` `UpdateSeeThrough` | a `see=` box on the prop |
| Damage per act | `act.cpp` `kSelfDamage`, `rides.cpp` | `damage <act> <head> <body> <arms> <legs>` |
| Which acts leave a man lying | `act.cpp` `DefaultEnd` | `end <act> feet/up/down` |
| The four taxi kinds: size, speeds, waits, bumper | `room33.cpp` `kTaxis` | `vehicle` lines |
| Pole and leap distances | `room33.cpp` `kLeap`, `kDownFrom` | read from the motion, or on the `pole` line |
| Forklift: part model ids (1319, 91317), lift height 18, box place | `room31.cpp` | named parts on the prop |
| Bike and cart: all acts (12940-12971, 12687-12690), seat, hand, wheel size | `rides.cpp` | a rider set: get on, sit, turn, grab, throw, get off |
| Locker rule: trigger 15 in front | `room32.cpp` | part of the shape |
| Prompt words (FORKLIFT, TREADMILL ...) and room names at doors | `interact.cpp`, `world.cpp` | `label=` on the prop, a name on the `room` line |
| Cage: four walls, inside and outside, the hole's middle | `room30.cpp` | a "cage" group with its box |
| Effect rows named by HCTP's row number | `fx.cpp` callers | `onfall= onhit=` effect names on the prop |
| At most 8 men per table, 8 backstage rows | many places | fine for now; say so in the tool |
| Every row plays the parking lot (`arena 78`, area 0) | `match_types.cpp`, `HctpArenaLive` | keep: it is how the game picks the rules |
| The names `hctp=` and `hctp.txt` | `arena_mods.cpp`, `room_data.cpp` | a neutral name, the old one still read |

**Suggested order for the tools:** (1) climb table, damage, act ends, labels and see-through boxes: small tables, easy to move. (2)
"Falls" and "takes a man in", which cover most props. (3) Named acts and act ranges. (4) Vehicles. (5) Cage, helicopter and traffic last; they
are special cases.

## 5. How it fits a `.svrmod`

A `.svrmod` is a zip of the mod folder, as for other backstage mods.

**Not ready to ship:** backstage mods are switched off for players in released versions (`BackstageModsOff()` in
`src/no_mods.h`; see `BACKSTAGE_MODS.md`). That has to change first.

**What the Mod Maker would ask for**

- the row's name, the number of people, and start places set in a top view;
- each prop: model, place, and a behaviour picked from a list;
- per behaviour: its shapes as boxes drawn in the view, its acts from a picker with preview, sound, effect, weapon left behind, damage;
- climbable walls: paint faces, pick a climb;
- the camera's nearest and farthest distance, with a preview at both.

**What it can check before packing**

- every act used is in the room bank, with both tracks if it is a pair (`bank_check.py` does this for HCTP's rooms);
- every `recs=`, `tris=` and `h<id>=` exists; every line has the right number of fields;
- every `door` leads to a door id that exists. The game doesn't check this yet: such a door would leave the screen black [read in
  the code, never run];
- each start place is clear of walls and has a floor;
- walls face into the room;
- a climb ends on a floor;
- `start=` has 2 places, or exactly 15;
- the `gimmick=` name isn't used by another mod.

**Limits**

| what | limit |
|---|---|
| backstage rows installed | 48; each one left out gets a warning in the log |
| men in our tables | 8 (a match has at most 6) |
| weapons in a match | 72 table places, shared with everything else |
| object ids in a world | 1000-1159 (160) |
| stage, props' package and their buffers | share a window of about 17 MB [likely] |
| damage per body part and hit | 31 |
| events in one motion frame | 127 bytes |

**With other mods.** The rows stand side by side; a row's code is off in every other match. Weapon mods used by a row must be
installed too. Custom superstars, arenas and move-sets are not touched. The room acts use numbers 12500-13899, so a mod that puts
its own motions there will clash [guess: only if they share a bank].

**Online.** The rows are not offered online. The rules were written so that both machines would stay alike (one shared random
number, `RoomRand`; sounds and effects local), but the COM's following is off there and no online match was tested.

## 6. State

As of build 41, 23 December 2026. "Played" = a normal match from the menu. "Aid" = seen only with a test aid. "Written" = never run.

| what | state |
|---|---|
| Rooms load, doors, several rooms as one stage | played by the user |
| Motorbike and forklift: ride, lift, tip the box | played (builds 32-34) |
| Lockers, toilet | played once each in tests (builds 36, 37) |
| Falls and their damage | aid, 6 of 6 on build 41 |
| Truck roof climb | aid; missed in the first played tests, changed since |
| Pole: up, down, jump, idle jump | aid. The foot of the pole was wrong on 41; the change for it is written |
| Man thrown off the bike | too short on 41 (0.37 speed lost before the release); the change is written |
| Camera on foot | the same as build 37 in an aid run; no-aid run not judged yet |
| Camera getting off a ride | a step on 41; the change is written |
| Taxi kinds and explosion | written |
| Triple threat, fatal 4-way, 6-man rows | written |
| Carried weapon hidden during a door act | written |
| Extinguisher: spray, reactions, running empty | written 25 Dec. |
| Throwing, catching, damage by weapon, special meter | written 25 Dec |
| Hit from the side by a thrown weapon, hammer through a door, blows with the disc's amounts, door scene with two men | seen right in tests on build m6 (25 Dec) |
| Door scene with three men | aid, build m6 |
| HCTP's own hit reactions, weapons resting by their own balls, crushed car, sandbag and toilet door as solid things | written, not played |
| Own moves in these rooms, option off or on | written, in main (25 Dec); not played yet |
| Falling speed | ours 0.08 per update, HCTP's 0.09 for every man (read in its code). Still to be changed |
| Electric box | differs from HCTP: it shocks only a whipped man. HCTP's also answers strikes, and only when his back is to it |
| Slobber Knocker fall damage, victory scene after the match, vehicles through doors | missing |
| Acts and vehicles going on after the pin | missing: they stand still under the result (read in the code, not seen) |

The full test record is in `port/tools/hctp/re/status.md`.
