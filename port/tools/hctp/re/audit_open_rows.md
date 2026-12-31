# HCTP backstage: what is still missing or different

From hctp_audit.md (275 rows), brought up to today's code, test notes and build plan. This session ran no game: it is read from the code, the commits and the
testers' notes. **Which group a row is in ("a player notices" or "hardly noticeable") is my judgement, not a measurement.**

## Counts

| | A player notices | Hardly noticeable | Together |
|---|---|---|---|
| **1. Still open** | **7** | **5** | **12** |
| **2. Changed in the code, not yet shown to work in a normal match** | 72 | 43 | 115 |
| 3. The user's own additions, not differences | | | 4 |
| 4. Stays as it is, by our own choice | | | 5 |
| **All rows that are not "done" in the audit** | | | **136** |

* The other 139 of the 275 rows are "done". **34 of those say themselves that nobody has run or seen them yet** (7 of them do start in the logs of 43 and 44: status.md, build 45). So "done" is not "tested".
* The audit's own words for these 136 rows: 3 missing, 12 differs, 0 partly, 118 written, 3 by design. Group 2 is why its number looks worse than the code is.
* **Goal (the user, 24 Dec, relayed by the coordinator): everything goes in.** So every row ends as done, or with a written reason in section 5 why it can't be. 21 rows are not fully settled by a planned build:
  7 can be done and need a build, 4 need a look first, 10 have a reason to stay as they are.
* Faults that are not a difference from a rule of HCTP's (a jump of the picture, a man in the wrong place for a moment) are not here. They are in status.md.

## How to read the tables

* **Builds:** m33 is the newest, m28 the user's (29 Dec). Each holds what the ones before it have, and m8 all that is marked 42 to 48 or m1 to m7. The newest room set is mods_b55.
  "Data" = no new game code needed, only a new set of converted rooms or weapons.
* **State:** *not written* -> *specified* (described exactly, no code) -> *drafted* (code exists, not in the branch) -> *written* (in the branch) -> *built* (in a
  game that can be started) -> *test aid passed* (seen with a quiet opponent or men placed by a script) -> *played* (normal match, no aid).
* *No result noted* = I found no test result for it. It may have been seen in passing.

## 1. Still open

### 1a. A player notices (7: 2 missing, 2 differ, 3 written)

| Row | What a player sees | Build | State |
|---|---|---|---|
| ALL-91 | A man with an empty part walks in the rooms as briskly as a fresh one. Ours limps, slower (only the run was changed). | none yet | differs |
| ALL-75 | HCTP's Slobber Knocker "Anywhere": 24 men through six rooms, against the clock. | after 48 | read (P 12.1c), not written |
| ALL-50 | No victory scene after the match. In HCTP each wrestler has one. | main 1327480d, then m35 | written, not played; 2011's scene, not HCTP's own 39 |
| ALL-51 | No winner's theme and no cheer at the end. | main 1327480d and set b56 | written, not heard; the fade at the end differs |
| ALL-41 | The computer opponent finds its way by what it has learned from walks and climbs, so it can take another way than HCTP's or not come after the player. | 48 | not written; ours follows up a ladder and through a door (42, played) |
| ALL-72 | When a weapon strike is reversed, the other man takes the weapon away. The weapon grapple's reversal is not checked. | weapons build | 2011 does it itself; not seen with HCTP's moves |
| 30-30 | The ramp gate does not lead to the arena. | 48, only if it proves possible | not written; a way to try is noted (re_doors.md 3) |

### 1b. Hardly noticeable (5: 2 differ, 2 written, 1 by design)

| Row | What a player sees | Build | State |
|---|---|---|---|
| ALL-88 | The trash can lid, the trash can and the lead pipe bend a little with every hit. Ours keep their shape. | 52ee1403, weapons from 1956c4d1 | written, not played |
| ALL-23 | Damage of falls and room moves comes from a table of ours, with HCTP's amounts. | stays | played |
| ALL-58 | No mist in three HCTP moves. Our men do 2011's moves, which bring their own. | stays | left out on purpose |
| ALL-92 | In the replay of a ring match that went through a room, the room's objects stand as they are at the end. | 91b83b08 | written, not played |
| 35-14 | The fountain's sound is smoother than HCTP's, which has a short pulse. Ours after the user's complaint. | stays, waits for the user's ear | in the set, not heard |

## 2. Changed in the code, not yet shown to work in a normal match

These leave the list when a test passes, or go back to group 1 when it fails. "Build" is the first one that has the change.

### 2a. A player notices (72)

| Row | What a player sees | Build | State |
|---|---|---|---|
| ALL-90 | A man whose leg, arm, head or body is badly hurt stops once in a while and holds it, 1 to 3 seconds. | m26 | built, not run |
| ALL-89 | A badly hurt man runs at full speed in the rooms, no limp; at the ring he limps as before (the user, 28 Dec). | m26 | built, not run |
| ALL-84 | A reversed special costs the man who tried it one from his stock. | m11 | built, not seen |
| ALL-86 | Anybody with two specials in stock can do the other man's, for two. | m11 | built, not seen |
| ALL-87 | Reversing: the time for it no longer goes by difficulty, but gets shorter the more a man reverses and the worse he is hurt; pressing too early locks the button for half a second. (HCTP's separate buttons are not taken over.) | m11, his own rating m12 | the player's part passed without an aid (m11, m12); the computer man's never worked on m12, repaired for m13 |
| ALL-81 | Nobody gets tired from running and striking, or drops his weapon for it, as in HCTP. | m9 | merged, not run |
| ALL-82 | A badly hurt man has a worn-out stance, by HCTP's rule. | m10 | built; in the log he changes to it once a match, not seen |
| ALL-83 | Each man stands in his own stance. | m10 | built; a Diva's passed with a test aid (m11), a man's not seen |
| 32-06 | A man no longer walks through the hanging sandbag. | m8 | built, not seen |
| ALL-79 | A man's own grapple moves. Everybody did the same throw with normal moves off. | m8 | built, not seen |
| ALL-80 | A hit hurts only the body part it lands on, and special moves hurt far less than 2011's. | m5 | written after m4, not run |
| ALL-76 | The computer never covered with HCTP's own moves. Its chances are HCTP's now. | m8 | built; the computer won by a pin in all the whole matches on m9 and m10 [whether normal moves were off there is not noted] |
| ALL-77 | Submission holds could not be started in any room. They can now, with HCTP's struggle. | m8 | built, not seen |
| ALL-78 | The special meter fills by HCTP's amounts, and one special does not pay for the next. | m5 | corrected after m4, not run |
| ALL-26 | A room's doors open only 300 updates after one comes in, or after the match starts. | 47 | no result noted |
| ALL-74 | Being covered: HCTP has no kick-out meter. Any button gets him out, unless he was hurt enough when the cover began. | 47 | no result noted (HCTP rooms with normal moves off; with them on, 2011's meter stays) |
| ALL-01 | 2-2-2 tag match and 10-minute match with the mark over the holder. (3 and 4 men are played, 6 men only started.) | 47 | no result noted |
| ALL-35 | The match camera's distance follows HCTP's formula. | merge build | in 47, but too near to standing men (wrong picture size); corrected in the merge build, not compared yet |
| ALL-36 | The match opens with the camera close in from above. | 47 | no result noted; needs set b47 |
| ALL-39 | Fixed area cameras: a move at certain spots is shown from a fixed place. | 47 | no result noted; needs set b47 |
| 30-33 | The same, Back Entrance: five spots. | 47 | no result noted; needs set b47 |
| 31-35 | The same, Parking Lot: four spots. | 47 | no result noted; needs set b47 |
| 32-19 | The same, Training Room: two spots. | 47 | no result noted; needs set b47 |
| 35-12 | The same, Fountain Square: four spots. | 47 | no result noted; needs set b47 |
| 31-09 | Generator: the room's lights go down, white glare, bouncing sparks. | 47 | no result noted; needs set b47 |
| 31-13 | The throw off the trailer's roof. | 47 | no result noted |
| 32-08 | The swinging sandbag cracks the wall. | 47 | no result noted |
| 32-09 | The training machines raise the special-move meter. | 47 | no result noted |
| 32-12 | The room's lights flicker when the TV falls. | 47 | no result noted; needs set b47 |
| 32-13 | The same flicker, the effects' side. | 47 | no result noted; needs set b47 |
| 33-06 | Taxi explosion: flashing lights and camera shake. | 47 | no result noted; needs set b47 |
| 33-11 | Hanging from the helicopter one is knocked off at the pole tops. | 47 | no result noted |
| 36-03 | Fountain Square with water: the game knows who wades (for splash, rings and wet steps). | 47 | no result noted |
| 36-04 | Rings on the water around him. | 47 | no result noted; needs set b47 |
| 36-05 | Spray at his feet. | 47 | no result noted; needs set b47 |
| 36-09 | The two corner basins had no water, and the main basin lacked HCTP's moving, mirroring surface. | set b47, any build | written, checked offline |
| ALL-48 | The first pin or submission ends the match, with any number of men, option or not. No K.O. any more. | 47 | no result noted |
| ALL-32 | A room one comes back to is new: weapons, broken and moved objects, machines. | 47 | no result noted |
| ALL-14 | Walls are climbed only at a run (before: by walking into them too). | 44 | test aid passed in room 30 |
| ALL-15 | Everybody falls at HCTP's speed. | 44 | test aid passed in room 30 |
| ALL-27 | Door scene: only the man who leaves is seen; weapons by the door are hidden too. | 43; weapons: 47 | a carried weapon hidden passed (test aid); the hidden men: no result noted |
| ALL-49 | After the decision everything goes on and nobody can do anything more. A winner on a vehicle gets his results after HCTP's 4 seconds; one on foot waits longer, because 2011's cheer stands in for HCTP's scene. No fade to black at the end. | 45 and m13 | the room going on: built, not run; the rest written, not built |
| ALL-54 | Echo per room on HCTP's sounds. On the music: 46. | sounds: in the sets from b44; 2011's own voices and hits: 0b9408e8 | written, not heard |
| ALL-55 | Car, wall, glass and sandbag hits are loud from anywhere. | 42 | not heard |
| ALL-59 | Painted shadows under crate cart, forklift crate, passing car, bike and sandbag. Shadows under weapons: not known. | 43 with set b45 | not seen |
| ALL-71 | HCTP's own hit and drop sound for each weapon. | 42 with sets from b44 | not heard |
| 30-07 | The button lamps: green, red while the machine runs. | 43 with set b45 | green seen in 45; red not seen |
| 30-20 | Whip with his back to the crate: both go into the crate scene. | 43, repaired in 44 | not seen: test scripts failed |
| 31-08 | The generator shocks only a man who faces it, also by a strike. | 43 | no result noted |
| 31-11 | Whip with his back to the trailer: the throw against it. | 43, repaired in 44 | not seen |
| 31-29 | The motorbike's exhaust and tyre marks, and its engine getting higher with the speed (Windows). | 43 with set b45; the engine: 47 | exhaust and marks not seen, the engine not heard |
| 31-41 | The motorbike's brake light and shadow. | 43 with set b45 | not seen |
| 33-10 | Dive off the helicopter with the strike button. | 44 | not run; the pole's dive started 58 too high, repaired in 45, not run |
| 35-01 | Dive off a lion with the strike button. | 44 | not run |
| 35-04 | Whip with his back to the fountain: the throw into it. | 43, repaired in 44 | not seen |
| 35-15 | Wet falls and steps on the fountain, in HCTP's own moves. | 42 with sets from b44 | not heard |
| 36-06 | Wet steps in the water, in HCTP's own moves. | 43 | not heard |
| ALL-61 | Weapons are picked up with HCTP's own movements for each type. | set b51 on | built; a can picked up on m28, which movement was not judged; the other types not run |
| ALL-62 | Weapons are swung and thrown with HCTP's own movements and buttons. | m8, set b51 on | built; a can swung and thrown on m28; the other types not run |
| 32-20 | The training room's TV, door, bat, chair and pipe with HCTP's own movements. | set b51 on | places played; the movements not run |
| ALL-66 | A man hit by a thrown weapon plays HCTP's own reaction. | m8, set b51 on | built; the passes so far were with 2011's stand-in |
| ALL-68 | No weapon breaks backstage, as in HCTP. | in the sets (b53 to b55 checked) | set for all 13 weapons; not hit often enough in a run |
| 34-04 | A sprayed man reacts by the side he is hit from, with HCTP's own movement. | m8, set b51 on | built; the passes so far were with 2011's stand-in |
| ALL-63 | The chair and lid strikes turn into a hold by HCTP's rule. | m8 | built, not seen |
| ALL-64 | The weapon grapple (stick and strike button). | m8 | built, not seen |
| ALL-67 | A thrown weapon can be caught. | m8 | built, not seen |
| 33-27 | The computer opponent takes the helicopter as in HCTP. | m8 | built, not seen |
| 34-02 | Extinguisher: low spray while the button is held. | m8 | built, not seen |
| 34-03 | Extinguisher: high spray with the stick up or down. | m8 | built, not seen |
| 34-05 | The extinguisher runs empty and he throws it away. | m8 | built, not seen |
| 34-18 | The shopping cart can be pulled backwards and moved sideways (rooms 34 and 35). | m8 | built, not seen |
| 34-06 | HCTP's own spray and its sound. | m8 | built, not seen |

### 2b. Hardly noticeable (43)

| Row | What a player sees | Build | State |
|---|---|---|---|
| ALL-69 | A man running with a weapon goes up a car or the box in room 31 and keeps it. At other climb walls he stands. | m24 on | built, not run |
| 31-42 | The forklift pushes thrown and lying weapons aside. Up to m16 they go through it. | m17 | built, not run |
| ALL-85 | Grabbing a man out of the air hurts his body a little and fills the grabber's meter. | m11 | built, the line is in the set (b55); not run |
| 32-03 | The toilet's door can no longer be walked through. | m8 | built, not seen |
| ALL-73 | How long a beaten man lies on the floor goes by HCTP's numbers. | 47 | no result noted |
| ALL-25 | The pad rumbles when a man hits an object or a car. (The moves' own rumble works.) | 47 | no result noted |
| ALL-12 | A man running head-on into a plain wall stops as soon as in HCTP. Sliding along at an angle: not compared. | 47 | no result noted |
| ALL-13 | A whipped man runs 120 to 160 updates, by how hurt he is. | 47 | no result noted |
| ALL-24 | The camera shakes at a two-man move's impact. | 47 | no result noted |
| ALL-30 | The match clock stands during a door scene. | 47 | no result noted |
| ALL-37 | A man alone in view is framed as in HCTP. | 47 | no result noted; needs set b47 |
| ALL-56 | Ordinary walking is silent, a run sounds by the floor. Walking with a chair, lid, locker door or tyre is heard. | 47; with a weapon: merge build with set b49 | not run, not heard |
| ALL-57 | Ordinary falls sound hard-floor. | 47 | not run, not heard |
| 30-08 | The rolling crate cart only breaks a pin up. | 47 | no result noted |
| 30-27 | The jump down from the walkway and the cage top, by the stick. | 47 | no result noted |
| 31-20 | The forklift pushes men aside with rounded shapes. On m16 men could walk right through it when parked. | m17 | passed on m18 for the parked one; the driven one against a man not seen |
| 31-23 | The driver is grabbed off the forklift by HCTP's own test: from the sides and behind, not from the front. | m16 | built, not run; the version in m14 passed from the side |
| 31-24 | The camera looks a little ahead of the forklift. | 47 | no result noted; needs set b47 |
| 33-03 | Taxis brake for weapons lying on the road. | 47 | no result noted |
| 34-08 | Running with the shopping cart: one speed, no steering, slides along walls, stops only head-on. At a walk forwards it plays HCTP's own walk. | m17 | the run passed on m22; the walk, the man in the cart and the sounds not judged |
| 35-10 | The same, the cart in Fountain Square. | m17 | as 34-08 |
| 33-12 | A second man jumping from the pole takes over the place on the helicopter. | 47 | no result noted |
| 33-29 | The taxis' windows: their reflection was missing. Boards, crowd and the helicopter's rotor move. | set b47, any build; the moving parts 43 with set b45 | written, checked offline; the reflection stands still |
| 31-40 | A faint moving reflection on the passing cars' windows is missing. | set b47, any build | written, checked offline; the reflection stands still |
| ALL-29 | On arrival men face their opponent. (The wait until the picture is back is the user's wish.) | 47 | no result noted |
| 31-30 | After a door the motorbike is back in its place. | 47 | comes with the room's reset [L: the commit names machines, not the bike], no result noted |
| ALL-09 | Which of the hit reactions is drawn, as HCTP draws them. | 43 | no result noted |
| ALL-16 | The hard landing starts at HCTP's two speeds. | 44 | no result noted |
| 30-11 | The cage breaks at the 12th press, not the 11th. | 43 | no result noted |
| 30-38 | HCTP's room moves sound by the floor in the Back Entrance. | 42 with sets from b44 | not heard |
| 31-39 | A hit on a car is loud from anywhere. | 42 | not heard |
| 32-22 | HCTP's room moves sound by the plain floor in the Training Room. | 42 with sets from b44 | not heard |
| 36-14 | Fountain Square with water: crowd in the background, louder music. | 42 | right in the log, not heard |
| 31-03 | A crushed car is lower, so a man on it stands lower. | m8 and set b51 on | built, not run |
| 36-10 | Nobody climbs into the corner basins by the rim; they stay solid (the user, 26 Dec). | set b53 on | in the set, not run |
| ALL-44 | With 3 or more men the computer changes its opponent as often as in HCTP. | m8 | built, not seen |
| ALL-45 | The computer picks up, throws and puts down weapons as often as in HCTP. Which of two blows it uses stays 2011's choice. | m8 | built, not seen |
| ALL-46 | The computer whips the player into the wall HCTP names for each spot. | m8 | built, the floor directions are in the set; not run |
| ALL-47 | With 3 or more men the player's target is chosen with the stick as in HCTP. | m8 | built, not seen |
| ALL-65 | Weapon damage by HCTP's own amounts. A man struck while he stands with a weapon keeps it. | m8 | built, not seen |
| 30-36 | The computer runs at the cardboard boxes when they stand in its way. | m8 | built, not seen |
| 34-15 | The computer goes straight after its target as in HCTP (our steering); nobody has looked at it in this room yet. | in the builds | written, not seen in 34 |
| 35-13 | The computer no longer picks up weapons in Fountain Square, as in HCTP. | m8 | built, not seen |

## 3. The user's own additions

Asked for by the user, so not to be "repaired" to HCTP's way.

| Row | What a player sees | Build | State |
|---|---|---|---|
| ALL-04 | Doors and objects on A, with a prompt on the screen; Y gets off vehicles. HCTP: one button, no prompt. | in 43 | valve, pole and a door worked with a test aid |
| ALL-28 | Quiet door sounds. HCTP is silent there. | done | played |
| ALL-33 | A carried weapon goes through the door with him. HCTP removes it. | 44 | test aid passed 2 of 2; not yet shown in a normal match |
| 33-14 | Y climbs down the pole. HCTP has no way down. (HCTP's own turning and dive on the pole are in 44, the dive repaired in 45.) | 42, foot of the pole repaired in 44 | test aid passed |

Two more of the user's wishes have no row in the audit, because HCTP has nothing like them:

* **Normal moves as an option:** in since 42, played.
* **Motorbike and forklift through doors:** in builds from 47, no result noted.

## 4. Stays as it is, by our own choice

| Row | What a player sees | Build | Why |
|---|---|---|---|
| 30-23 | A whipped man thrown onto a table set up: it needs a table, and no backstage room of HCTP has one. | stays | cannot come up |
| 34-13 | The gate to Times Square is always open. In HCTP it is bought in the shop. | stays | coordinator's decision, 24 Dec; the user was told |
| 36-01 | Fountain Square with water can be chosen in the menu. HCTP has the room on the disc but offers it nowhere. | stays | coordinator's decision; no word of the user on it found |
| 36-07 | Fountain Square with water: the lions' plinths and the two corner basins stop a man. In HCTP he walks through them. | stays | the user's decision, 26 Dec |
| 36-12 | A stone lion's head inside the tower is left out. No player can get there in HCTP. | stays | nothing to see |

## 5. Can't be done, or no build yet: why

Every row that no planned build settles completely ("only the rest" = the main part has a build). A row leaves this list when it gets a build, or keeps its reason. So far **no row is proven impossible**.
The user's own additions (section 3) are not here.

| Row | Can it be done? | Why not, or what is missing | Who |
|---|---|---|---|
| ALL-91 | not known yet | It can be done: 11ff4a34 did it and was narrowed to the run, as the user was asked about the run only. Main or the user decides. | Main |
| 36-07 | stays as it is | Exact would mean walking through stone, in a room HCTP never finished or offered. The user decided on 26 Dec that lions and basins stay solid. | decided |
| ALL-76 | yes, needs a build | Written. Rest: dropping everything when an enemy covers somebody, the big down's own lying motions (to be converted), and no big down while a special done on him as he lay still plays (P 17.22). | svr-fighter |
| ALL-77 | yes, needs a build | Written with HCTP's struggle. Rest: the damage once at the end, the holder safe from a third man. | svr-fighter |
| ALL-79 | yes, needs a build | Written, front (d89526ce) and from behind (be16bb80). Open: a finisher on a lying man, a finisher as a dive from an edge (17.25 point 6). | svr-fighter |
| ALL-83 | yes, needs a build | Written with ALL-82. Rest: 2011's wrestlers have only two stances that can be shown, HCTP's 40, so in ours most men still stand alike; the rule is HCTP's, the stances are 2011's. | svr-fighter, hctp-weapons |
| ALL-87 | yes, needs a build | The player's window is played (m11, m12). The computer's own chance is written, but its lines (comreverse) are in no room set yet, so it reverses as in 2011. Rest: groggy at the end of a move (17.33). One button by design. | hctp-effects (set), svr-fighter |
| ALL-12 | not known yet | Only the rest: sliding along a wall at an angle has not been compared with HCTP. The test kit has a row for it. | svr-fighter, hctp-baseline |
| ALL-74 | yes, needs a build | Written. Only the rest: the other man cannot let go yet, by a button or when the two are more than 2 apart in height, and in the 10 minute match it is not checked whether a cover on a man who is not the holder starts at all. Online has to be run before it is called safe. | svr-fighter |
| ALL-58 | stays as it is | The mist belongs to three HCTP moves that are not in the game; 2011's moves bring their own. If those moves ever come in, it has to be converted with them. | hctp-effects |
| 31-42 | yes, needs a build | Written (91d11620). Rest: the tipped crate's ball a little further out, and a carried weapon's own balls. | svr-fighter |
| 31-40 | stays as it is | Only the rest: the mirrored picture is in, but it can't slide, because pictures on 2011's movable objects stand still in our converter. An object of its own would cost object numbers for 3 of 255 light levels. | hctp-effects |
| 33-29 | stays as it is | Only the rest: as 31-40, for three of the four taxi models. The fourth lies still in HCTP too. | hctp-effects |
| 30-30 | not known yet | Only a way to try: a second match load with another arena number. Not proven. | hctp-doors, svr-fighter |
| 30-23 | stays as it is | HCTP plays it only at a standing table. No backstage room of HCTP has one, so no player could ever see it there. |  |
| 36-09 | not known yet | Only the rest: the mirror picture is fixed as seen from the middle of the room; HCTP's follows the camera. A surface filled anew each update could do it: possible, not planned. | hctp-effects |
| ALL-23 | stays as it is | The amounts are HCTP's; only where they are stored is ours. Nothing a player could notice. |  |
| 35-14 | stays as it is | HCTP's short pulse is what the user complained about. Waits for the user's ear on the new sound. | the user |
| 34-13 | stays as it is | HCTP sells this gate in its shop. 2011 has no shop to buy it in, and a gate that never opens would not be HCTP's either. Decided by the coordinator, 24 Dec; the user was told and can still say otherwise. | decided |
| 36-01 | stays as it is | An extra: the room is on HCTP's disc but cannot be chosen there. The coordinator has decided to keep it. | decided |
| 36-12 | stays as it is | A stone head inside the tower where no player of HCTP can get. Decided by the coordinator. |  |
