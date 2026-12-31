# HCTP's play rules for the user's play-test points (22 Dec): interact, objects, high ground, CPU

This note answers the four questions the user's play-test of 22 Dec raised (user_feedback_1222.md, points 3, 4, 10,
12-16), from SLES_520.36 and its disc data. It builds on re_hctp_rules.md (17 Dec): where that file already has the
full rule, this one gives the short form and its section number.

Marks:
* [C]: read in code or data.
* [L]: likely; a link in the chain was not read.
* [G]: guess.

Units are HCTP's: 1 = 10 cm, y down (negative y = up), positions room-local. No game was run and nothing was built.

Scratch work is in `E:\SvR2011 Work\hctp\play`, from the disc's HALO.PAC; nothing is in the repo:
* `chit/*.bin`: the CPU's area data;
* `hit6.py` / `graphs.txt`: the area graphs;
* `wj2.py`: the area cells.

---------------------------------------------------------------------------------------------------
## 0. The buttons

The pad word the game reads (+0x1D8 held, +0x1DA pressed this frame) is libpad's raw button word, inverted, with no
remapping [C]:
* `pad_button_read` packs data bytes 2 and 3 (`b2 << 8 | b3`, then xor 0xFFFF);
* `CPadData::UpdateButtonData` takes it as it is;
* `COperate::TransactionPre` copies `Game_GetOnPadNR` / `Game_GetPad` into +0x1DA / +0x1D8;
* no option screen remaps buttons in this game (no symbol for one).

| bit | PS2 button (libpad layout [C library]) | HCTP use in a match [C] |
|---|---|---|
| 0x80 | **Square** | **the one "action" button**: every interactive object, gates, weapon pick-up, climbing branch |
| 0x40 | Cross | strike (`CaseFight` → `Dageki`); forklift accelerate (held); lion: dive off (held); pole: strike |
| 0x20 | Circle | grapple (`MakeNageType`); forklift fork lift / drop |
| 0x10 | Triangle | menu back (`IsCancelPress`); forklift reverse (held); helicopter: let go (held) |
| 0x08 | R1 | forklift brake (held) |
| 0x1000 / 0x2000 / 0x4000 / 0x8000 | d-pad up / right / down / left | pole: 0x2000 / 0x8000 held pick the pole moves |

Menus agree with this layout: OK = 0x40 (Cross), cancel = 0x10 (Triangle) [C].

**HCTP's interact button is Square, not Triangle.** On the Xbox pad the button in Square's place is **X**; Y sits
where Triangle is. The coordinator chose Y on the user's word (they remembered Triangle). I'm flagging it in case the
user wants HCTP's own place instead. The rule that matters: one button, and the same press for the CPU (§4.4).

---------------------------------------------------------------------------------------------------
## 1. Interaction: what the action button does at each object

All tests read the **press edge** (+0x1DA & 0x80), not a hold [C]. None of them checks for a human: the CPU presses
the same bit on its virtual pad (`port | 8`) and can do all of them [C: no `GetComActive` in CheckSwitch,
StandVehicle, ChatchHeli, IsCanClimb, LadderDown, GapIn, CGate4::Action]. The one human-only exception is the room-30
roof climb-out (0xDB, re_hctp_rules §3.3).

| object (room) | reach and shape | facing | states allowed | result | effect on others |
|---|---|---|---|---|---|
| switch 208, valves 210 / 215, cage-wall grab 203 (30) | feet (root) within **5** of the object's zone collision | stick held, world angle within **±30°** of the object's yaw (push toward it) | Walk, Fight (stance) or Dash; no weapon | switch: 12035 (crates / shutter cycle). Valve: 12036 open / 12037 close, steam on/off, ≥121 frames between turns, auto-close at 250. Cage: 12045 grab, 12 presses break the panel | steam jets hurt anyone not lying who touches them (§2). Cage break opens the panel; the partner panel breaks too |
| gate / door (all rooms) | \|dx\|, \|dy\|, \|dz\| each < **10** from the gate point | none | **walking or standing in stance** (WalkFight 0x1d1600; corrected 23 Dec, was "walking"); no stick test; not running, not lying; gate alive ≥ 300 frames | `CMoveStage`: the room change (re_doors §1) | none |
| forklift 320 (31): get on | his part-1 sphere (r 5) touches a ride sphere (r 10) at the lift ±10 along its side | none | Walk / Fight / Dash; no weapon; not in 12084 | 12080 / 12081 by side; put at the lift; immune | while driven the lift pushes wrestlers out (reflect spheres) |
| forklift: drive / tip / off | (driver) | | | held Cross forward, held R1 brake, held Triangle reverse, stick steers. **Circle** lifts or drops the crate (`CObjMove`, +0x750 dropped flag). **Square** gets off (12091) | a dropped crate: anyone whose bones touch it and who is not lying gets **340** (with his sync partners) |
| helicopter ladder 512 (33): grab | heli low (world y > -65); near the ladder (120 band, re_hctp_rules §2.3) | none | Walk / Fight / Dash; no weapon | **12000**, attached | |
| helicopter: let go / drop | (rider, hanging, act 12001) | | | held **Triangle**: 12502 (sub 110), detached (drops). Held **Square**: 12503 (starts at sub 111). Held **Cross**: his own dive attack, sub 110 [C, corrected 23 Dec: bits 0x10 / 0x80 / 0x40]. Hitting a pole top during the ride: sparks, detached, 12503 | his fall can blow up a taxi below (§2) |
| poles 517-520 (33) | horizontal distance < **10** from the pole, on the ground (\|y\| < 0.1), pole free | none; he is turned to face it | Walk / Fight / Dash; no weapon | **12009** climb; on it Cross strikes, d-pad left / right pick moves, after 600 frames 12510 jump off | |
| lockers 400, shower 420, toilet 405 (32) | not a button object | | | whip-only (§2) | |
| training machine 425 (32) | root within **6** of the machine | none | Fight or Walk; no weapon | **12073** on (12073-12075 by level). **Cross mashed** = faster, **Square** = off (§15.2) | |
| lions 700 / 701 (35) | not a button: run at it (§2) | | | | |
| extinguisher (34, weapon 13) | holding the weapon | | Walk / Fight | spray (ShotLow): the act's reaction on men in the spray [L] | |
| weapons (all) | `GetWeapon` in the Square branch of `CaseFight` | | Fight / Walk, **stick neutral** (§15.1) | pick-up | |

---------------------------------------------------------------------------------------------------
## 2. Putting the other man into an object

### 2.1 What can trigger an object, and what cannot [C, re_hctp_rules §1.1-1.3]
A victim sets off a hit object only in these states:
* he is **Irish-whipped** (running with +0x24B = 1, set only by the whip `MakeThrow` (thrower act 800) and the
  backstage throw `Nage` (12089));
* he is in **act 660**: dropped or falling off a ledge or roof; a lone man falling just falls, see §3.4;
* the attacker himself is striking, running, running-striking or weapon-striking into it (masks 1 / 2 / 8 / 0x10).

Ruled out [C]:
* **A man hit by a strike is not in a trigger state**, so a punch never sends him into an object.
* A grapple throw (body slam, suplex) triggers nothing unless it ends in act 660.

The only "slam him on the object" moves are the three whip-pair acts below (crate 12034, trailer 12078, fountain
12027) and the throw off the trailer roof (12524, §10.5). There is no head-slam on any other object [C: no other `JumpActDouki` at an object in the gimmick code].

**Whip-pair test** (`CheckHammerObjNear`):
* the thrower is in act **800 frames 50..56** (fountain: 48..50);
* he faces within **±30°** of the object's yaw (fountain: ±22.5° of the line to the centre);
* his root is in the zone;
* the victim is his +0x3C partner.

### 2.2 Per object (rooms 30-36) [C unless marked; details in re_hctp_rules §2.x]

| object | room | how the other man goes in | his act | notes |
|---|---|---|---|---|
| crate 207 | 30 | **whip-pair** at the crate (thrower act 800 f50..56, facing ±30°, within 5) | **12034** pair: shut in. At 420: 12043 climbs out | running into it himself: 12032. Steam particle 31 can also shut a man in (12041). Re-arms at 901 |
| crate side / top (climb walls) | 30 | **whipped into the 0xFB wall** | **664** | 0xFD (crate top → walkway): whipped (262, 2). §3.2 |
| cage panels 203 | 30 | **whipped into a panel (0xDF)** | **263** (climbs the cage) | own run: 263 too. The grab / break is a button (§1) |
| cage door / fence cells | 30 | | | hits across different cage cells are dropped (re_hctp_rules §1.5) |
| ladder (0xF4) | 30 | whipped or own run | **263**, put at (-46, 0, 55), yaw 180 | refused if someone is in 282, or in 263 nearby |
| railings 206 x2 | 30 | whipped / running strike / strike (**mask 13**) | **340** | rail falls (28), edge opens for good |
| pipes 209 | 30 | **mask 13**: whipped, running strike, or a strike touching it | **340** | falls (24); 60 frames later **weapon 148** (lead pipe) |
| drums 218 | 30 | **mask 13**, or valve 210 opened | (12014, 0 or 4) | **weapon 57** (barrel) |
| cardboard 202 | 30 | **mask 12**: whipped or running strike only | 12014 (1..5) | **weapon 56** (box) |
| steam jets 30-34 (valves 210 / 215) | 30 | any body touching an open jet: walked, whipped or knocked in; not lying, not immune | 12047 / 12518 / 12041 / 678 by jet | jet 31 shuts him in crate 207; jet 34 breaks paired acts |
| roof halves 212 / 213 | 30 | knocked down on the panel twice (damage while falling or lying) | falls through (3.4) | |
| trash cans 230 / 231 (**"bins"**) | 30 | **weapons** (weapon 9), not objects: pick up with Square, hit with it | | trash can lid weapon 8 from 50000.txt |
| cars 310 / 318 (hit A / B) | 31 | **mask 13** on the side volumes | (12014, rand % 6) | crush: knock-down on the roof → 36; climb wall 0xFE: whipped **262** |
| fence 319 | 31 | **mask 13** | 12014 (1..5) | falls (93) |
| generator 311 | 31 | **mask 13 and \|his yaw\| ≥ 135°** | **12079** (electric; the user's item 7) | lights dim 160 frames, re-arms after 300 |
| trailer side 317 | 31 | **whip-pair** in box (85..100, z -100..30), thrower facing 90° ±30° | **12078** pair, both at x 84.02 | |
| drum 340 | 31 | **mask 13** | 12014 | |
| box 341 | 31 | **mask 13**, repeats every 60 | 12014 | always solid |
| dropped forklift crate | 31 | bones touching the dropped crate, not lying | **340** | |
| trailer side, low strip (0xDC) | 31 | whipped or own run | 12523: **climbs onto the trailer** (§10.5) | |
| lockers 400 | 32 | **mask 4**: whipped or act 660 | **12071** shut in, 120 frames, then **12072** out | door becomes **weapon 55** |
| toilet 405 | 32 | mask 4 | **12076**, out with **12077** | |
| shower 420 | 32 | mask 4 | **12086** | |
| TV 435 | 32 | mask 4 (or the wall breaking) | 12014 | becomes a weapon |
| shelves 440 / 445, pipe stands 467 | 32 | mask 4, every time | 12014 | items fall; 465 / 466 give weapons 7 / 4; **468 gives weapon 148** (pipes) |
| wall 430 | 32 | mask 12, or the swinging sandbag | 12014 at stage 3 | |
| sandbag 415 | 32 | strikes / whips push it; the swinging bag hits men standing, walking or running | **340 / 342** | |
| treadmill 425 | 32 | button only (§1) | | |
| taxis 515-530 | 33 | run over: a man **walking, running or taunting** on the ground when a taxi passes at speed | (12014, 0) | explosion: a man falling onto it (sub 111), or hurt on its roof → 660 or 12015 within 70 (140 for kind 542), §11.4 |
| shop windows 550 | 33 | **mask 4** | 12014 | **weapon 12** (glass) |
| poles, heli | 33 | | | button (§1) |
| 0xE6 / 0xE0 walls (ladders) | 33 | whipped or own run | 12517 / **12069** (ladder up) | |
| lions 700 / 701 | 35 | **his own run only** (a whipped runner is refused), yaw within ±5.7° of a zone line | 12005-12007 (climbs the lion) | on top: hold Cross or 601 frames → 3550 dive off |
| fountain basins (0xE3) | 35 | whipped or own run into the rim | **12021** | |
| fountain throw 710 / 711 | 35 | **whip-pair**: thrower act 800 f48..50, within 24.5 of a basin centre, facing it ±22.5° | **12027** pair | also via 0xE3 when the thrower's act 800 is at f48 |
| water (0xE2) | 36 | whipped or own run | 12028 | |

The user's two examples:
* **Pipes:**
  * Room 30's pipes (209) fall to a whip, a running strike or a strike touching them, and give a lead pipe.
  * Room 32's pipe stands (467 / 468) react only to a whip or a falling man.
* **Bins:**
  * Room 30's trash cans are weapons.
  * Its drums (218) and room 31's drum (340) fall to whip / run-strike / strike.
  * The cardboard stack (202) falls only to a whip or a running strike.

---------------------------------------------------------------------------------------------------
## 3. High ground

### 3.1 Ways up
**Climbs** (re_hctp_rules §3.1-3.2) [C]:
* A climb comes only from **running into a wall** whose collision attribute names a climb, never from walking.
* `ClimbOK` needs his yaw within 45° of facing into the wall and his feet on the ground.
* **A whipped man (`MadeDash`) takes the whipped column**: that is HCTP's "forced to climb" (user point 10).

| room | wall (attribute) | own run | whipped | where |
|---|---|---|---|---|
| 30 | crate side (0xFB) | (256, 1) | **664** | crate 207 at (-69, 0, 12) |
| 30 | crate top → walkway (0xFD) | (256, 2) | (262, 2) | |
| 30 | ladder (0xF4) | **263**, put at (-46, 0, 55) yaw 180 | 263 | one ladder |
| 30 | cage panels (0xDF) | **263** | 263 | cage x 20..70, z 20..50 |
| 31 | car sides (0xFE, x16) | 256 | **262** | cars 310 / 318 |
| 31 | trailer side (0xDC, x2) | **12523** | 12523 | up onto the trailer roof, §10.5 |
| 33 | 0xE6 (x7) | 12517 | 12517 | |
| 33 | ladders (0xE0, x2) | **12069** | 12069 | refused while someone is in 12069 / 12070 |
| 33 | taxi sides, bonnet and boot (0xD9), while it is there | (256, 2) | **664** | 10 up, onto the bonnet or boot, §11.4 |
| 35 | fountain rim (0xE3) | 12021 | 12021 | |
| 36 | water (0xE2) | 12028 | 12028 | |

**Button climbs** (§1):
* poles 517-520 (33), 12009;
* helicopter ladder (33), 12000;
* the forklift (31);
* the treadmill (32);
* the roof climb-out (30, 0xDB, **human only**, 12092).

**Lion climb** (35): own run, 12005-12007.

### 3.2 Ways down: the complete list [C]
* **`GapIn` (room 30 only)**, the jump-down. In stance (`CaseFight`) with Square and the stick:
  * conditions: y ≤ -28, x ≥ -50, and either x < 17 with stick 0 and z < 70, or x > 20 with z ≤ 55 (stick 0, or
    stick 2 with x < 30);
  * act **12572**, yaw = dir × 45° + 180°;
  * landing spot: z = 63 (x < 20) or z = 23, or x = 23 for other directions.
* **`LadderDown` (room 33 only)**: points (-50, -60, 175) and (130, -60, 208), stick 0, within 10 horizontally and 1
  vertically: act **12070**, yaw 180.
* **Pole** (33): **Square** or 600 frames: 12510 jump off; **Cross**: his own dive. No climb-down (§11.5).
* **Lion** (35): hold Cross or 601 frames: 3550 dive off.
* **Helicopter**: let go (Triangle, 12502) or dive (Cross, 12503).
* **Falls** (re_hctp_rules §3.4):
  * room 30 `CellCheck_BackOpenSpace` nudges a high man who is over the room off the walkway or crate edge;
  * room 33 `CellCheck_TimesSquare` drops a standing, walking, running or taunting man caught at y -109..-75 or
    -59..-30;
  * broken railings (206) and dropped roof halves (212 / 213) open edges.

**Apart from these, there is no act for leaving a height** [C]:
* there is no jump command;
* the high floors' edges hold only where the data has a wall; see §3.2a for the open edges.

So HCTP has **no "jump from any height"** (user point 15): a man leaves a height only by the list above, or by being
thrown or knocked off, or by walking off, where an edge has no wall (3.2a).

### 3.2a Correction (22 Dec, svr-fighter's questions): walking off is allowed where the data has no wall
My first version said every other high edge is a wall; **that was wrong**. HCTP adds no edge walls: a man can walk off any
height edge with no collision face above the floor. The rule from the data [C data, plus the code below]:

* **Testable rule:** an edge holds only where a room or prop collision face stands above the floor at that edge,
  spanning the body's height (floor y up to floor y − 18).
* **Walking off:** where no face stands there, he walks off and falls by gravity (0.09 an update, §8.7); landing at vy > 0.7
  (0.6 on the world floor) while walking, standing or running plays 285.
* **Corrected in §11.1: room 31's trailer edge has code too (660, and it hurts).** Rooms 30 / 33: `HicDrop_BackStage` handles rooms 30 and 33 only (§3.4) [C]. Apart from 30, 31 and 33, no other room has
  an edge test.

**Room 31** (dumped with `play/edges.py`):
* **Car roof (310 / 318):** the roof floor is at y −17.4, between slopes. The car's side walls reach only y −12 /
  −13, below the roof, and the room has no faces above it: **every roof edge is open**. He walks off the roof.
* **Box** (top y −12, x −58.3..−36.7, z 19.8..43.3):
  * walled above the top on the north (z 43.3) and west (x −58.3), by room walls up to −34.5;
  * **open on the east (x −36.7) and south (z 19.8)**: the south face is the 0xFE climb face, y 0..−12, below the
    top.
* **Trailer** (top y −34.5, x 91.1..116.7, z −64.5..30):
  * walled up to y −71.5 on the north (z 30), south (z −64.5) and east (x 116.7);
  * **the west edge, x 91.1 for z −61.6..26.1, has no face above the top**: he walks off there, a 34.5 drop.
* **So room 31's way down from cars, box and trailer is walking off.** No act is involved.

**Room 33:**
* **The y −110 roof** (x −188.5..−9.8, z 188..212):
  * walled behind (z 212, up to y −228);
  * **open on the street side (z 188)**, where the 0xE6 climb face (y −60..−99.7) and a face at y −99.7..−109.9 are
    all below the roof floor;
  * **open at the x −9.8 end** too.
  * Walking off it starts `CellCheck_TimesSquare` (y −109..−75, §3.4): z −= 5 a frame and 'GRAV' vz −0.5 while he
    falls through that band. A 35-unit fall at 0.09 takes about 28 updates. It is one push (§8.6), so he is carried about 19 (5 + 28 × 0.5) toward −z:
    past the −60 ledge (z 177.8..188), down to the street [C code; L frame count].
* **The y −60 ledge** (z 177.8..188):
  * its street-side face (z 177.8) spans y −60..−10, below the ledge floor, so **the ledge front is open**;
  * walking off starts the second band (y −59..−30): nudged −z again, down to the street;
  * other ways down: LadderDown at (−50, −60, 175).
  * The second LadderDown point (130, −60, 208) is on another −60 strip east of x −9.8 [L].

**Room 30 cage panels (0xDF): climbable from the outside only** [C data]. Each panel collision (2063, 2066) is a
closed slab 2.2 thick (2066: 12):
* **only one face carries 0xDF**: the local −z side, lower half (y 0..−15.3). Every other face, the inside included,
  is 0x00FFFFFF, and low byte 0xFF is "no attribute": the push-out does not record it (§3.1 of re_hctp_rules) [C];
* as placed (yaw 90 for x ≈ 20, yaw 0 for z ≈ 20), the 0xDF faces point **out of the cage** (−x at x 18.9, −z at
  z 18.7). Room 00999's own 0xDF face at z 19.1 also faces −z, outward;
* a man running into a panel from inside therefore touches only 0xFF faces: +0x17B stays 0 and `CaseDash` does
  nothing (he stops) [C];
* HCTP needs no extra test: the attribute is simply not on the inside.

**Likely cause in ours:**
* 2011 snaps a sphere that is within half its radius *behind* a face to that face's front (hctp_coll.py header).
* A body sphere (r ≈ 8) inside a 2.2-thick slab reaches behind the outside 0xDF face, is snapped to its front (the
  outside), and records 0xDF.
* HCTP's push-out puts a sphere in front of a face only when it is over the triangle and closer than the radius. The
  inside face is met first and pushes him back [L: one-sided test not proven].

**Rule for code:** take a climb attribute only from a face whose **front side the body centre was on before the
push** (signed distance > 0). Never take one from a face that snapped him through from behind.

**Also (room 30):** the 0xDB climb-out walls (2103, props 221 / 222) exist in HCTP only while their roof half is
broken: they start off (re_hctp_rules §2.0). Our prop list holds them at rest.

### 3.3 Hit or thrown off an edge [C, re_hctp_rules §3.4]
* **When the drop test fires (rooms 30 and 33), alone or paired:** one nudge, then `MakeDrop` plays **660** on him and lets his partners go (corrected 22 Dec, §8.6: a lone man gets 660 too).
* **Landing:** with vy > 0.7 while walking, standing or running he plays **285**.
* **Act 660 is a hit state:** a man falling in 660 onto an object sets it off (§2.1), e.g. the taxis' explosion and
  the car crush.

### 3.4 Dives onto a man below (`CPossible::DiveDageki` 0x1D60F0, from the strike button `Dageki`) [C]
A strike becomes a dive when all of these hold:
* he has a target (+0x3D8);
* he is not in acts 7000-7009;
* he is not rising fast (GRAV vy ≤ 0.4);
* the target is **at least 8 lower** (6 in act 1600; parts +0x7C / +0x8C averaged);
* the horizontal distance is < **35 + 0.6 × the drop**.

In the arena he must also be up high (y ≤ -20); **in the backstage any height that meets the drop qualifies**. There
is no list of dive spots. The car crush and taxi explosion react to such a dive (`AllDiveDageki`).

---------------------------------------------------------------------------------------------------
## 4. The CPU

### 4.1 Its map: area cells and a graph (HALO.PAC group CHIT) [C data, L reading]
`CComCommon::GameStart` loads, per stage, from `/CHIT/`:
* `W%02d`: **area cells** (`CComWallJudgDataReader`): YOBJ boxes, one per area, about 36 high;
* `S%02d`: **planes** (`CComPlaneJudgDataReader`): a per-position plane id, read as CCharInfo+0x20;
* `HIT`: the **area graph** (`CRoomChainInfo`): 32-byte records, a 16-byte name then {index, **cost**, up to 8
  linked indices, 0xFF};
* `HS%02d` / `HW%02d`: for Hell-in-a-Cell.

Each frame `CCharInfo::UpdateMySelf` finds each wrestler's area (`GetHitCheck`) and searches a route (`Seartch`: a
cheapest-path search over the graph with the costs). `GetRouteInfo` gives the walk macros (`CComMacro_Walk2Auto`) the
**list of areas from his area to the target's** [C].

Room 36 has no W / S file of its own (no W36) [C data]; which file it uses was not traced [L: 35's].

The cost per area: ground 1; machines 5; upper walkway / pavement / fountain basins 10; car roofs, crate, trailer
and roof holes 20 / 50; **cage 100**.
* When `open_cage_up` is set, area 16 of room 30 costs 500 (UpdateCost) [C].
* An area whose cost is ≤ 0 is left out of the graph [C].

**So the CPU follows by area, and climbs only where the graph links a low area to a high one** [C]:
* Room 30:
  * walkway Back08-12 (cost 10) links Back11 ↔ Back04 and Back12 ↔ Back03 (the ladder and crate side);
  * Dansa ↔ Back08 (the crate);
  * cage ami01 / 02 (100) ↔ Back04 / Back06;
  * roof holes Nuke01 / 02 (20 / 50).
* Room 31: cars Car01_A-C / Car02_A-C, Box, Trailer (cost 20), each linked to the lot cells beside them.
* Room 33: roofs Bill01-04 (cost 10) linked to the street only through Bill02 ↔ Syadou02.

The full graphs for 30-35 are in `play/graphs.txt`; the cell centres and radii are below [C data].

| room | areas (centre x, y, z; r) |
|---|---|
| 30 | ami01 (31,-15,39) r27; ami02 (61,-15,39) r32; Back01 (-32,-10,-2) r36; Back02 (-64,-10,43) r23; Back03 (-46,-15,43) r23; Back04 (-10,-15,43) r38; Back05 (4,-15,-2) r36; Back06 (61,-15,-6) r35; Back07 (87,-15,-6) r30; Back08 (-77,-46,51) r31; Back09 (-10,-46,82) r41; Back10 (25,-46,82) r28; Back11 (25,-46,39) r25; Back12 (-49,-46,82) r28; Back13 (31,-15,-6) r31; Back14 (80,-46,39) r27; Back15 (60,-46,82) r40; Back16 (-64,-10,-2) r33; Back17 (-77,-46,87) r31; Back18 (50,-46,54) r25; Back19 (50,-46,25) r25; Dansa (-71,-30,40) r25; Nuke01 (40,-46,40) r20; Nuke02 (60,-46,40) r20 |
| 31 | Box (-48,-27,32); Car01_A/B/C (10/-14/-33,-27..-30,32); Car02_A/B/C (-18/6/25,-27..-30,-101); Parking01-14 (y -15, the lot grid); Trailer (105,-52,-17) r53 |
| 32 | Machin01-03 (-43/-8/24,-15,-21); Training01-08 (y -15) |
| 33 | Bill01-04 (roofs, y -83 / -131); car01 / 02 (y -25); Hodou01-04 (pavements); Syadou01-09 (road) |
| 34 | MSG01 (-34,-21,21) r55; MSG02 (100,-21,21) r109; MSG03 (100,-21,102) r111: a three-cell line, no heights |
| 35 | Hunsui01 / 02 (basins, cost 10); Trafalgar01-39 (a 7-wide grid of the square) |

### 4.2 The room-specific rules (`ComChkAroundRule`, rule id = stage << 8 | n) [C]
The CPU's think tables test these conditions:

| rule | test |
|---|---|
| 0x1E01 `ST30CageOn` | his plane id is 0xCB (cage top) and he is below y -10, and a roof cell of `GetBackOpenSpaceCheck` is open |
| 0x1E07 `ST30_EnemyOnTheHigh` | room 30: he is on the ground (y > -1) and his target is up (y < -20) |
| 0x1F01 `ST31_EnemyOnTheHigh` | room 31: the same |
| 0x2101 / 0x2102 | room 33: his plane id is 0xD5 / 0xD6 |
| 0x2103 `GetCopterChance` | heli status 2 or 3, and he is within 120 (XZ) of (50, 0, 150) |
| 0x2104 `CanRidetCopter` | (8-byte function: a constant [L]) |
| 0x1E02-0x1E06 | **always false** (disabled) |

Rooms 32, 34 and 35 have **no room rules**: there the CPU only walks the graph and fights. Which tables react to these
rules was not decoded: COM `FM00..` hold 0x1F01 and 0x2102 at fixed offsets [L], and COM `TM00..62` / `COMB` / `WAIT`
are the think and combo tables.

### 4.3 What the CPU does with them [C where marked]
* **Find the player:** route over the area graph to the target's area, walking area to area (§4.1) [C]. The cost
  makes it go round high places unless the target is on one; a cage at 100 is a last resort [C costs, L behaviour].
* **Climb after him:** it gets up exactly as a player does: it runs into the climb wall of the linked edge (§3.1),
  or presses Square at a ladder or the heli ladder (never at a pole, 17.27) [L: the run is the only way up and the CPU uses the same
  `CaseDash`].
  * The room-30 roof climb-out (0xDB) is the one thing a CPU cannot do [C].
  * `ST30_EnemyOnTheHigh` / `ST31_EnemyOnTheHigh` are the hooks that make it go up after a player on the walkway or a
    car [C rule, L use].
* **Objects:** `CComMacro_UseGimmick` presses **0x80 and holds a stick direction** from its parameters [C]. It is the
  same press as a player's, so every §1 object is open to it. Which table rows call it was not decoded.
* **Gates:** it takes a gate through the same press, walking (`CGate4` reads its virtual pad), and only when +0x1D0 == 0
  [C, re_doors §1.1]. When it chooses to is in the think tables [not decoded].
* **Helicopter:** rule 0x2103 (heli low and the CPU near the landing area) [C]; it boards with the press (§1). There is
  also `CComMacro_WaitForHeli` [C name].
* **Weapons:** `GetWeaponRouteInfo` routes to a weapon's area [C]. Weapon use is in the think tables.
* **Wall touches:** `CMovesInfo::BackStageObjWall`. In room 30, when it touches attribute 0xDA it fetches cardboard
  202's position (`GetAttackGimmickPos(0xCA)`) for the walk-to-target macro [C], presumably to whip or run the target
  into it [L].

### 4.4 For our core, in short
* One press bit for every object, the same for the CPU.
* The CPU's pathing is data HCTP ships per room: the W cells and the HIT graph with costs. The converter can carry it
  as lines.
* The CPU climbs by running into climb walls, like a whipped or running man.

---------------------------------------------------------------------------------------------------
## 5. Short form for svr-fighter
1. **Interact:** one button, the press edge; HCTP's is Square (Xbox X), the coordinator chose Y. Each object's reach,
   facing and states are in the §1 table. Gates: walking only, within 10. Forklift: Circle tips, Square gets off.
   Helicopter: held Triangle lets go.
2. **Into objects:** only a whipped man (+0x24B, from act 800 / 12089), a man in 660, or the attacker's own strike,
   run or run-strike trigger objects. A struck man never does. Three whip-pair acts (crate 12034, trailer 12078,
   fountain 12027) fire on the thrower's act 800 frames 50..56 (fountain 48..50) facing the object.
3. **Forced climb:** a whipped man running into a climb wall plays the whipped act of §3.1 (cage 263, crate 664, car
   262, ladders 263 / 12069).
4. **Heights:** up only by running into climb walls or by the button objects. Down only by GapIn (30), LadderDown
   (33), pole, lion, heli, or falls through open edges. Edges with no wall face above the floor are walked off (3.2a). Dives: from the strike button when
   the target is ≥ 8 lower and within 35 + 0.6 × drop.
5. **CPU:** area cells (CHIT W) and a cost graph (CHIT HIT) give the route to the target. Climbing uses the same climb
   walls and buttons. Room rules exist for 30 (enemy high, cage), 31 (enemy high) and 33 (planes, heli). It uses
   objects by pressing the action button with a stick direction.

## 6. Not traced
* The CPU's think tables (COM TM / FM / COMB / WAIT): which rows react to the room rules, call UseGimmick, take gates
  or pick weapons.
* The S (plane) files' layout.
* Which file room 36 uses.
* The exact acts behind 262 / 664 / 263 (their motion data, not read here).

## 7. Irish whip direction (act 800)

Asked by svr-fighter, 22 Dec. [C] = read in code, [L] = inferred. Addresses are SLES_520.36.

**Yaw convention [C]:** `Dir` (0x144550) = atan2(-dz, dx) - 90°. The walk tables `walk_x` / `walk_z` (0x418eb4 / 0x418ee4)
give sector d's step: d 0 = -z, 2 = -x, 4 = +z, 6 = +x (45° steps). Yaw θ faces (-sin θ, -cos θ): yaw 0 faces -z.

**Which act is a whip [C]:** `Nage` (0x1c7f90) plays act 800 through `MakeThrow` when the grapple has **no direction**
(`MakeNageType`: +0x278 = 0 when +0x3B0 = -1, else dir/2+1) and he is not running. The rope / corner / tag cases
of `Nage` pick their own acts.

**Pad sector +0x3B0 [C]** (`COperate::TransactionPre`, 0x1e6af0):
* d-pad first (`GetPadHoukou`, table `HoukouTbl` 0x418e90: down 0, down-left 1, left 2, up-left 3, up 4,
  up-right 5, right 6, down-right 7);
* else, for a human only, the left stick outside 0x79..0x85, rounded to 8 sectors;
* -1 = neutral;
* a COM uses its virtual pad (index | 8), so it has the d-pad and no stick.

**CaseThrow, act 800 (0x1edce0) [C]:**
* **Frame 20 only**, the direction is chosen into +0x24C (travel sector) and an angle:
  1. **Stick / d-pad held** (+0x3B0 != -1): sector = d, angle = `GetTransDir(d)` = d × 45°. Add the camera yaw
     `g_cam20_y` only when `IsRotCamera()` (stage +0x311B0..B8 not all zero) and he is not a COM.
     8-way, no free angle.
  2. **Else Square held (+0x1D8 & 0x80) and a weapon near** (`GetNearWeaponTbl`: nearest `g_pWeapon` of type 2 / 5 / 6 / 11,
     lying (act -1, 11000, 15000, 15010, 15300), same ring side (+0x172), within 30): sector and angle point
     **straight at the weapon** (free angle). A weapon with +0x188 bit set also writes its +0x171 into the victim's +0x249.
  3. **Else (nothing held):** sector = round((yaw + 180°) / 45°), i.e. **behind the thrower**.
     Outside the ring (+0x172 = 0), if that sector is cardinal (even) the angle snaps to it (`GetTransDir`);
     diagonal sectors keep yaw + 180° unsnapped.
* **In the arena only** (`IsArena`): inside the ring, odd sectors pick a corner (`GetCornerRadi`, corner = sector/2).
  Near the cage fence, `GetFenceCornerRadi` applies. The corner is written to +0x249.
  The backstage rooms skip this block.
* **Target yaw +0x288** = angle + 180° (cases 1 and 3; case 2 stores it directly).
  The **thrower ends facing away from the travel direction**.
* **Frames 20..52:** the thrower's yaw turns toward +0x288 by `objRadian::Destination` at 0.2 rad (11.5°) a frame.
  Each frame the pair is set ±5 about their start midpoint along that yaw, and the victim's yaw = thrower's + 180°.
* At frame 42 `ChainbarWallCrash` is called if no button was pressed.
* At frame 50 (+0x230 presses), 0x40 → act 878 and 0x80 → act 873 (follow-ups, not traced).

**Pair geometry [L]:** R(yaw)·(0,0,5) is -5·forward, so in root space the victim is ahead of the thrower and faces him.
The run away from the thrower must come from the act 800 motion / its exit, not read here.
The reliable value is the travel sector +0x24C (the ring uses it to pick the corner): stick direction, else behind the thrower.

**Aim help [C]:**
* only the weapon aim (case 2), the cardinal snap (case 3) and the ring corners;
* nothing aims at walls or backstage objects;
* objects instead test the thrower (`CheckHammerObjNear`: act 800 frames 50..56, yaw within ±30° of the object's angle;
  see re_hctp_rules.md).

**COM [C names, L meanings]:**
* whips through `CComCmd_HThrow*` commands: `HThrowDir` presses a key from the command's parameter (+0x2C, from the
  think tables); `2Corner`, `2TB`, `WP2Corner`, `NonWP2Corner`, `2FarRope`, `2NearRope`, `2Fance` (stage plus random
  keys), `2GuidRing`, `2RingIn`, `2Hikimodoshi*`, `2NearWeapon` (`HThrowAnyKey`: presumably Square for the weapon
  aim), `2Rockup`;
* no command targets a backstage object; the think tables that pick them are not decoded;
* `GetTransDir` adds no camera yaw for a COM.

**+0x280 [C]:**
* `MakeThrow` sets the victim's +0x280 = `nonstop[CCharHp::Level]` + 60 for act 800, + 128 for other callers.
  `nonstop` = {60, 70, 80, 90, 95, 100}, so 120..160 frames for a whip.
* `CCharHp::ActionLink` (0x1f55b0) takes 1 a frame, unless +0x189 bit 1 or +0x192 bit 7 is set.
* Not only a run counter: `ToDaiDown`, `DownNage` and `COperate::TransactionCase` (`JumpFight` once it is ≤ 0) read it too.
* In `CaseDash` (0x1ee6f0), outside the ring, a whipped runner (+0x24B = 1) with +0x280 ≤ 0 sets the "may stop" flag (1eeb3c).
  What ends the run there in a backstage room is not traced [L: the stop / `JumpFight` path].

**Running into a wall [C path, L entry condition]:** `CaseDash` reads the hit wall attribute +0x17B:
* climb attributes go to the climb acts (whipped: `MadeDash`, e.g. 0xFE → 262);
* any other attribute falls through to `JumpStop` (1f03d0): act 50 phase 2, the run's stop.

## 8. Play-test 2 answers (user_feedback_1222b.md points 1, 3, 5, 8, 12)

Asked by the coordinator, 22 Dec. [C] read in code / data, [L] inferred, [G] guess.

### 8.1 Falls (their 3)
**HCTP has no height-based fall rule.** Whether a fall act plays depends on his state, not on the height [C]:

| case | what plays | where |
|---|---|---|
| **walks / runs / stands off an edge**, alone | no fall act: gravity (0.09 an update, §8.7) moves him in his current act. On landing, `CCharGravity` (0x1cc7e0) plays **285** only if vy > 0.7 (0.6 on the world floor) **and** he is in `WalkFight` or `Dash` | every room, **except** the drop zones of rooms 30 and 33 (next rows, §8.6), which give one nudge and 660 |
| drop shorter than about **2.5** on a raised floor, **1.9** on the world floor (§8.7) | **nothing**: no landing act, no damage | steps, kerbs, car bonnets |
| lying / hit-reacting / in any other act when he goes over | gravity only, **no** landing act; he stays in that act | |
| **hit while climbing** (acts 256, 257, 262, 263, 265-268, 716), **hit in mid-air** (`CMot::Kuutyuu`), already in 660, or +0x18D bit 3 | reaction **660** (`CCharAtari::GetYarareAction`, 0x1cb578..0x1cb648) | |
| **the drop test fires, alone or in a paired act** (corrected, §8.6) | one nudge, then `MakeDrop`: **660** on him, his partners let go | **rooms 30 and 33 only** (`CellCheck_BackOpenSpace` / `CellCheck_TimesSquare`) |
| a grapple throw that carries him off a car / box / trailer roof (room 31) or any other room | no 660 (no drop test there); gravity in the throw / down act, no landing act | 31, 32, 34-36 |
| helicopter drop / dive off | 12502 / 12503 (their own acts) | 33 |

* **660** is multi-phase: when it lands (its motion end), the phase is picked from his posture (`CMot::Posion` 0..3 → +0xA8),
  so he lands face up or face down [C, `CCharExActCase::ActionLink` 0x1dab28].
* **Damage:** HCTP deals damage only through `Da` (0x1c52f0) and `SetDamage`.
  * A fall's damage comes from **motion key commands** in the act's data, handled in `CAttribute::SetAttr`:
    key 0x56, and key 0x20 → `Da`. When he is not synced, `Da` hurts **himself** with the attack record at +0x398 (by
    body part, `tbl_parts`) [C path].
  * Which keys 660 / 285 carry, and so how much and to which part, is in the motion data, not read [L].
  * ~~No code reads the fall height for damage~~ **Wrong, see §11.1:** a landing more than 25 below the start plays 676, which hurts.
  * So the user's "you don't take damage or do the falling animation all the time" matches HCTP's rule: only the cases above fall [L].

### 8.2 Weapons (their 8, 12)
Weapon *n* is model file 1000 + 10 × *n* in the room package. Names below are from the models' internal names [C files, L names].

| room | weapon models in the package | placed at start | made by objects (trigger) |
|---|---|---|---|
| 30 | 8 lid, 9 trash can, 56 cardboard box, 57 barrel, 148 lead pipe | 50000 `w` 8 (-78,-31,85), 9 (-43,0,13); 230 trash can (-93.3,-30,98.2); 231 trash can (88,0,13) | cardboard 202 → **56** (whip / run-strike); drums 218 → **57** (strike / whip / run-strike / valve); pipes 209 → **148** 60 frames after the hit |
| 31 | 35 (name not found), 102 (`k0102`) | 50000 `w` 35 (10,0,10), 102 (-10,0,-15) | none |
| 32 | 4 (`k0003` model: the **chair** [L]), 7, 53 TV (`k0053`), 55 locker door (`rokka`), 148 lead pipe | none | shelf item 465 → **7**; shelf item 466 → **4** (the chair on the shelf, their 12); pipe stands 468 → **148** ×2; TV 435 → TV [L 53]; lockers 400 → door **55** — all mask 4 (whip or 660) |
| 33 | 10 (`n10`), 12 glass, 52 tire (`k1053_taiya`) | none | shop windows 550 → **12** glass (whip) |
| 34 | 8, 9, 10, 13 extinguisher, 52 tire, 102 | 50000 `@w` 8, 9, 10, 13, 52 ×2, 102; extinguisher 610 → **13** at its spot | |
| 35 | 8, 9, 10, 102 | 50000 `@w` 8, 9, 10, 102 | |
| 36 | 3 (`k0003`): the **stone lion's head**, not a can | 50000 `@w` 3 at (0,0,0), inside the tower: below | |

* **`@w`** = two flags: `w` (1) weapon, `@` (0x10) = skipped when `GamePart` is 6 (`MakeStgObj` 0x22d3b0) [C]. The story event manager
  sets GamePart [C writers], so 6 is most likely a story scene [L]. In a match the line is placed like a plain `w` [C].
* **Room 36, weapon 3: nobody can ever get it** [C code and data; not seen in play].
  * It is the lion's head. The only other maker of weapon 3 is `CGmRion::MyAction` 0x26c6c8: a broken lion drops it 10 frames later at the
    lion's place. But the lion never breaks: its flag +0xA0 is written only by the constructor (0) and its `EventStart` 0x26caa0 is empty.
  * The one from 50000.txt lies at (0,0,0). The tower's standing collision 2019 is a closed ring of four walls at x, z = +-35, y 0..-50, all
    facing out: no gap. The nearest a man's centre gets is 35 away, the pick-up reach is 15.
  * The tower falls only at flood state 2 (`CGmTower::MyAction` 0x26d114), and nothing starts the flood. So no event frees it either.
  * For the port: leaving it out **is** what a player of HCTP sees. Put outside the tower it is an addition, and should be the lion's head
    (`hctp_lionhead`), not the trash can. Audit row 36-12 calls it a trash can: wrong.
* **Limit:** `g_pWeapon` has **72** slots; `MakeWeaponGame` / `GetWeaponAki` take the first free one [C].
  There is no per-room cap below that.
* **What makes one appear:**
  1. the room's start lines;
  2. the objects in the table above, when they are triggered;
  3. a breakable weapon hit hard: `CWeaponEvent::Event` replaces it with two pieces (weapons 33 / 34). One piece
     fades out (`CWeaponKieru`, 64 frames), then the original is deleted [C].
* **What makes one disappear:** only that break, and the fade of the break piece. HCTP has no timer that removes weapons [C: these are the only `CWeaponKieru` users].
* **Does a throw spawn a weapon?** Not by itself [C]. A weapon appears only when a whip, a run, a strike or a fall in 660
  sets off one of the objects above. Each object gives **its own** weapon, **once** (one-shot objects).
  **No trash can or kendo stick ever comes from an object:** trash cans are placed only (room 30 ×3, 34, 35). No kendo
  stick appears in any backstage room's weapon set, unless 35 or 102 is one [L].

### 8.3 The CPU (their 1)
* **Out of the room-30 cage** [C]:
  * The command `CComCmd_PickUpGimick` (0x27be90) checks the cage (`GetBackOpenSpaceCheck`).
  * It walks to the wire wall (`WalkToPos`), then runs `CComMacro_ST30CageShake` (0x294280). That macro presses Square
    with a stick direction until he is in **12045** (the grab), then presses Square every frame while in 12045. The
    12th press breaks the net (**12046**), and the macro ends.
  * He then walks out through the broken panel (graph link ami01 ↔ Back04, ami02 ↔ Back06, cost 100).
  * He never climbs out over the top: the 0xDF climb faces are outside only, and the roof climb-out 0xDB is human only.
  * The same command, with other parameters, drives the forklift (`GetPosForkLift`, then `UseGimmick`).
  * The rows that call it for the forklift are decoded in §10.9; those for the cage are not.
* **Up to a man on the Times Square ledge / roofs (room 33)** [C path, L detail]:
  * `CComMacro_Walk2NextArea` follows the HIT route; the roofs Bill01-04 are reached only through Bill02 ↔ Syadou02.
  * At each wall it asks `CMovesInfo::CanGoUp` (0x2c4380), which reads the touched attributes +0x17B / +0x17F. Ladder
    walls 0xE0 / 0xE6 are in the climb set, so he **runs into the ladder wall** (`CComPadAction::Dash`) and plays
    **12069**, exactly as a player does. The way down is `LadderDown` (12070) or walking off.
  * Room 30 extras in `CanGoUp`:
    * returns 5 when `GapIn` is possible and the target is more than 10 lower: he jumps down;
    * returns 3 at a 0xDB / 0xFF attribute when the route's next entry is 10: the macro then presses Square plus a
      direction. That attempt fails at CaseFight's human-only check [C].
* **Gates:** no COM command or macro targets a gate, and the CHIT graph is per room [C].
  * The CPU can only set one off when its virtual pad presses Square while walking within 10 of a gate point, with +0x1D0 = 0 (re_doors §1.1).
  * So HCTP's CPU never *decides* to take a gate; it can happen only incidentally [L]. The coordinator's rule (ours never does) is stricter, and that is fine.

### 8.4 Stuck on the trailer / pair acts (their 5)
**In HCTP the pair act starts at once, during the whip, with the thrower holding the victim** [C]:
* Every pair act is tested by `CheckHammerObjNear` or the fountain check, which need the thrower in act 800:
  * crate 207 → 12034;
  * trailer 317 → 12078;
  * fountains 710 / 711 → 12027;
  * fountain basin attribute 0xE3 at act 800 frame 48 → 12027.
* The window is frames **50..56** (fountain 48..50), i.e. data frames 25..28, facing the object's way, root in its zone.
* The pair is still synced then: the victim is the thrower's +0x3C partner, ±5 about their midpoint (§7). **The attacker
  is always there, because the whip has not let go yet.**
* After the release a whipped runner who reaches the object has **no** pair act:
  * crate: he plays 12032 alone (`CheckHammer`: running and facing into its front);
  * trailer: he runs into its low strip (0xDC) and climbs it, act 12523 [C], §11.4b.
* **HCTP has no "stuck, stunned, then a grapple starts it" state** [C: no object reads a grapple]. The user's wanted rule is
  2011's own backstage design, not HCTP's. Choosing it is a decision, not a port.
* Victim-only objects are fine with no thrower: lockers 12071, shower 12086, steam jets, TV, windows.

### 8.5 Fall damage, decoded from the motion keys (coordinator, "match the original exactly for falls")

**Where the keys are [C]:**
* `GameLoad_Motion` loads `/MOT/GAME` (M.PAC group MOT, entry GAME: `_unpacked/m/MOT_GAME/0000N.bin`). Entries 0..4 are
  the `g_pKey` banks.
* Bank layout:
  * 0x000: a 256-byte table giving the length of each key id;
  * 0x100: u32 count n;
  * 0x104: n records of 16 bytes: u32 key, u32 data offset (0xFFFFF = none), u32 data-frame count, u32. The key is
    act << 16 | sub << 8 | sub2, compared on 30 bits;
  * the data follows the records.
* The data is a frame stream (`CEKey::GetData`):
  * a byte b < 0x60 skips b frames;
  * 0x60 is followed by a length byte; any other b ≥ 0x61 gives length b - 0x60. That many bytes belong to the current frame.
* In a frame's bytes, a first byte with bit 0x80 starts the key section: (b & 0x7F) bytes of keys, each `[id, params]`
  with the length from the table. The bone data follows.
* `CMotionData::SetKey` reads data frame = act frame counter >> 1, so data frame f is game tick 2f [L: the exact tick within 2f..2f+1].
* `CAttribute::SetAttr` handles the keys. The ones that matter:
  * **0x56**: if the act has a partner track (`ChkData(act, sub, 1)`) and the partner is synced, it calls `Da(partner)`;
    else +0x3DC = self, `Da(self)`;
  * **0x20**: `Da(self)`;
  * **0x5F**: +0x280 (stun timer) += param;
  * 0x6F: rumble; 0xC0: sound; 0x52: `SetFront` (root offset); 0x10: `CCharMotionPts::Set`.
* My scripts: `E:\SvR2011 Work\hctp\falls\dump.py <act...>` (every key) and `report.py <act...>` (the damage keys and the
  record below).

**What `Da` deals [C]:**
* `Da(self)` uses the record at +0x398. While +0xAC < 2, `CCharExSetAtk` fills that from `tblDefAtk` (0x413450,
  1907 × 12 bytes, keyed by u16 act).
* `Da(partner)` uses the partner's +0x3E0. `JumpActDouki` copies the thrower's +0x398 into it at the moment the pair
  act starts.
* Damage per part (`AddHp` 0x1f4c90), from record bytes 4..7:
  * head = (u16@4 >> 6) & 63;
  * body = (u32@4 >> 12) & 63;
  * arms = byte6 >> 2;
  * legs = byte7 & 63.
* The part masks are `bit_parts` {1, 2, 12, 48}; `Da` passes 0xFF (all parts).
* Each part's value is scaled by (100 + `tbl_hosei_sd5`[ability difference]) / 100, the same as every other hit, and
  a part's HP is clamped at -100.

**The fall acts [C data]:**

| act | what | damage key | record (head/body/arms/legs) |
|---|---|---|---|
| 660 subs 0-7 (frames 9 / 9 / 27 / 8 / 12 ×4) | the fall (hit while climbing / in the air, `MakeDrop` in 30 / 33) | **none**: only rumble 0x6F [19] at frame 2 / 3 / 1 / 1 / 5 | no record |
| 285 (18 frames) | landing from a walk / run fall | **none** (keys 0x62, 0xC0 [3], 0x6F [24] at frame 2; 0x52 / 0x58 at 17) | no record |
| 661, 662 (43) / 666 (48) / 667 subs 0-3, 6 | other down / fall acts | none | no record |
| climbs 256, 257, 262, 263, 264-268, 716; ladders 12069 / 12070; jump-down 12572; pole 12009 / 12510; heli 12000 / 12001 / 12502 / 12503; roof climb-out 12092 | | none | no record |
| **664** (32 frames) | **whipped / running into a crate's climb face (0xFB)** | **0x56 at data frame 2** → `Da(self)` | **7 / 7 / 2 / 2** (raw `98020300c671080221000000`) |

**Wrong, corrected in §11.1 (falls of more than 25 do hurt, through act 676).** My older reading:

So **HCTP gives no fall damage at all**:
* no fall act or landing act carries a damage key [C data];
* no code reads the fall height [C].
* The only damage near a fall is the strike that knocked him off, or 664.
* "Hit off the cage / crate / ladder" plays 660 when he was in a listed climb act (cage 263, crate 256 / 262, the climb acts),
  which is undamaged. A man hit on a ladder (12069 / 12070) is not in the 660 list, so he takes the normal hit reaction
  [C: `GetYarareAction`'s 660 list does not hold 12069 / 12070].
* `MakeDrop` in rooms 30 / 33: the dropped man plays 660 (no damage key) and the partner is let go. The grapple's own keys
  up to that frame have already been applied; nothing more is dealt.

**Pair acts with an object (for svr-fighter's key check) [C data]:**

| act | key | record |
|---|---|---|
| crate 12034 | 0x56 at thrower frame 109 (sub2 0) → `Da(victim)` | 12034's own record is 0 / 12 / 0 / 0 (raw `022fab030ec000000a0c0000`) |
| trailer 12078 | 0x56 at thrower frame 120 → `Da(victim)` | 12078 has no record |
| fountain 12027 | 0x56 at thrower frame 111 → `Da(victim)` | 12027 has no record |
| locker 12071 (solo) | 0x56 at frame 26 → `Da(self)` | 0 / 12 / 0 / 0 |
| shower 12086 (solo) | 0x56 at frame 22 → `Da(self)` | 0 / 12 / 0 / 0 |
| crate solo 12032 | no damage key | |
| 15740 / 15750 (whipped into the carried object) | 0x5F [244] at frame 14 / 21: stun only | |

**Closed by §11.2: the new act's own record is used, so crate 12034 deals body 12.** The older reading:

**Open [L]:** the pair acts' damage uses the record JumpActDouki copied at the start. The gimmick calls it while the
thrower is still in act 800, whose record is all zero (raw `200300000000000021000000`). If nothing refreshes +0x3E0, the
crate, trailer and fountain slams deal 0 damage in HCTP; otherwise the crate's would be body 12. I found no other writer
of +0x3E0 [C], so 0 is the reading of the code, but it is unchecked in a running game.

### 8.6 The drop tests, the 660 list and 285, exactly (svr-fighter's A-D) [C unless marked]

**Correction:** `MakeDrop` plays 660 on a **lone** man too.
* `CSyncAct::GetAllSync` (0x1cdd80) walks to the head of his sync chain (+0x20 = previous, +0x24 = next) and lists
  every entry. A lone man's chain is just himself, so the count is 1.
* `MakeDrop` gives each entry that is his own `JumpAct(660)`.
* Every other entry (a partner) is released by `CMot::EtcDown` (0x1d2260):
  * the result is 0 when he is standing, 1 or 2 when he is down: a body-part-height test against a floor line, and the
    sign of his part-0 up axis picks 1 or 2 [L: face up / face down];
  * 1 → `JumpAct(0)`;
  * 2 → `JumpAct(a1)`, where a1 is left over from inside `EtcDown`: 0, or 1 for acts 450..457 [C; L: the lying acts];
  * 0 → `JumpFight(partner, 1)`, so he stands.
* No speed is set by `MakeDrop`; the speed comes from the room test.

**Room 30, `CellCheck_BackOpenSpace`** (0x260610), every frame:
* **skip** when he is in act 660, 667, 263 or 12572, or lying (`Down`);
* **when:** root y (+0xE4) ≤ -20, and the body point (+0xF0 → part-0 matrix row 3, his hips) has x ≥ -50 and z ≤ 57.
* The nudge (root **and** body point both moved, and 'GRAV' velocity set; @9488 = -0.1, @9489 / @9490 are the
  hole pushes):

| where (body point) | push |
|---|---|
| 15 < x < 18 | x -= 7, vx = -0.1; and if z > 55, z -= 7, vz = -0.1 |
| x ≤ 15 | z -= 7, vz = -0.1 |
| any x, z < 20 | z -= 7, vz = -0.1 |
| none of these, `LeftDrop` set, body y < -28, 30 < x < 50, 30 < z < 50 | toward the hole's middle (35..45 on each axis), 7 a step |
| the same with `RightDrop`, 50 < x < 70 | middle 55..65 |

* If anything moved: `MakeDrop` and return true (the rest of his frame's state code is skipped).
* **Alone or paired, he is moved once:** 660 is set the same frame, and 660 is on the skip list from then on. So it is
  **one 7-step plus 660**, not 7 every frame [C]. A man who is lying, or in 263 (cage climb) or 12572 (jump-down), is
  never nudged.

**Room 33, `CellCheck_TimesSquare`** (0x260b50), every frame:
* **skip** in 660 / 667;
* **when** he is in `Fight` (stance: act 1700..1799, act 12023, or +0x18A bit 3) or `Walk` (70..77 or +0x18D bit 7)
  or `Dash` or `Appeal` (taunt);
* **and** root y in (-109, -75) or (-59, -30). These are the bands with no floor under the -110 roof and the -60 ledge.
* Then z -= 5 (root), 'GRAV' vz = -0.5, `MakeDrop` → **660 on him**, return true. One push, then 660.
* **So 660 does come from room 33**, for a man who walks off the roof or the ledge. A paired man is in a grapple act,
  not Fight / Walk / Dash / Appeal, so in 33 the test only ever catches a lone man [C].
* The note in §3.2a that "the band carries him past the -60 ledge" holds only through the -0.5 vz from that one push
  plus gravity [L: no further pushes once he is in 660].

**The 660 list in `GetYarareAction`** (0x1cb578..0x1cb648), in order. A hit turns into 660 when:
1. `CMot::Kuutyuu` (0x1d2e20): he is **not on the ground** (+0x17C bit 0 clear) **and** his part-0 point (+0x40
   matrix y) is above line - 1, **and** the points of parts +0x80 and +0x90 [L: the feet] are above the line.
   * The line: in the backstage (+0x172 = 1) it is his root y - 4;
   * +0x172 = 0: y -16; +0x172 = 10 (cell roof): y -51.
   * (y up is negative: "above" = smaller y.) So he must be off the ground with hips and feet more than about 4-5 above
     his root's height.
2. his act is 660 already;
3. his phase +0xA8 is 110 or 111 (the air phases of dives / jumps, e.g. 12502 / 12510 subs 110 / 111);
4. `RingInOut` (ring ropes);
5. act **256, 257, 262, 263, 265, 266, 267, 268, 716**;
6. **+0x18D bit 3**.
   * This bit is in the act defaults from `GetDefStsBit` (0x1bcbc0; bit 43 of the u64 OR'd into +0x188 at every act
     start). It is the "ignore ordinary walls" collision flag (re_hctp_rules §4).
   * Decoded per act with my emulator (`falls/defsts.py`): set for 256 / 262; **not** set for 12500, 12045, 12069,
     12070, 12572, 12009, 12034, 12078, 12027, 263, 285, 50, 70, 1700.
   * Gimmicks set it themselves for some acts: the 0xDC drop 12523, and the fountain throw 12027 on both men.

* **So a man hit during the room acts 12500 (crates), 12045 (cage wall shake) or 12069 / 12070 (ladder) does NOT
  get 660** from this list, unless his feet are off the ground (`Kuutyuu`) or a gimmick set the bit. He takes the
  normal hit reaction.
* **Which hits reach it:** `GetYarareAction` is called only from `CCharAtari::Ateta` (0x1cf640): a hit sphere of an
  attack touching him, i.e. strikes, grapple strikes, dives, swung weapons and thrown weapons (weapons carry their
  own `CWpAtari`) [C caller; L thrown weapons].
* Objects do not go through it: gimmicks play their reaction acts (12014 and others) with `JumpAct` directly.

**285 and standing still:** yes.
* `WalkFight` = `Walk` (70..77, or +0x18D bit 7) or `Fight` (stance 1700..1799, 12023, or +0x18A bit 3) [C].
* The stance acts are standing still, so a man standing (or in the stance) when he drops more than ~2.5 (1.9 on the world floor, §8.7) plays 285 [C].
* `Dash` = 50, 51, 12022, or +0x18D bit 6.

**Fall damage: corrected in §11.1, falls of more than 25 hurt (act 676).** 285, every phase of 660 and 441-482 carry no 0x56 / 0x20 key (svr-fighter checked the banks
too); the damage is in 676, which follows them.


### 8.7 Falling speed: 0.09 for every man, and what a jump's phase 111 adds (svr-fighter's three questions, 23 Dec) [C unless marked]
By reading code only; nothing was run. *Update* = one game update, 50 a second.

**1. Does any fall of a man keep 0.08? No.**
* `CCharGravity::ActionLink` (0x1cc7e0) sets the gravity to **0.09** at the start of every update in which +0x30 is 0. `Init`
  (0x1cc790) puts 0.08 and +0x30 = 0, so its 0.08 is replaced before it is ever added.
* All functions that look up the link 'GRAV' were read. Only two write +0x30 or the gravity: `WheelFrisbee` (0x225b10: 0.04) and
  `BodySoap` (0x225cc0: 0.0001), both for **thrown weapons**. The others write only the velocity. [L: a pointer kept elsewhere
  would not show up in that search.]
* Whether gravity acts at all is +0x18B bit 3: off by default in 12091 and 12510, on in 683, 676, 285 and 660.

**2. Added before the move? Yes, always:** one shared routine. Order: 0.09 set; ground test; vy += 0.09; x += vx, z += vz; y += vy.

**3. The limits** are constants in the code, not worked out from the gravity. There are **two** for 285 (only in `Walk`, `Fight`, `Dash`):

| where he lands | test | smallest drop that plays 285, at 0.09 |
|---|---|---|
| a raised floor | vy > **0.7** (0x464c70), tested at the next update | more than about **2.5** (vy 0.72 in update 8) |
| the world floor, y = 0 | vy > **0.6** (0x464c08), in the same update | more than about **1.9** (vy 0.63 in update 7) |

* The two drops are worked out from vy = 0 [L, one update either way]. The old "3.6" was worked out with 0.08 and one update too late.
* **676 at more than 25** (0x1ea6fc, 0x1ea844) compares heights (y - +0x25C). It does not depend on the gravity: keep 25.
* Fallen after n updates: 0.045 × n × (n + 1). 10 → 4.95, 14 → 9.45, 19 → 17.1, 24 → 27.0, 28 → 36.5.

**4. Not asked, but it changes two of the four places: in phase 111 gravity is not the only thing that moves him.**
* `CCharExDrop` (0x1d66d0) and `TransactionCase` (0x1ea74c) run while +0xA8 = **111**. `CCharExDrop` does not test the act.
  * `TransactionCase` switches gravity **on** (this is how 12510 falls) and adds the carried speed +0x320 to x, y, z.
  * `CCharExDrop` renews +0x320 from +0x340, his own measured movement (part 0, the hips) one update earlier. x and z are limited to
    ±**0.6**, y to 0 or more (down only). Then it adds the y part **once more**.
* So the way down feeds itself: step(n) = 0.09 n + 2 × step(n-2). It is much faster than plain gravity.

| updates in 111 | 4 | 6 | 8 | 9 | 10 |
|---|---|---|---|---|---|
| gravity alone | 0.9 | 1.9 | 3.2 | 4.1 | 5.0 |
| with the carried speed, hips still at the start | 1.4 | 4.8 | 12.8 | 20.2 | 30.5 |

  [C the code; **L the table**: worked out by me from the order of the links (gravity, `TransactionCase`, status, `CCharExDrop`). Any
  downward speed of the hips at the end of phase 110 makes it faster still.]
* The phase ends when he is on the ground or y > 0.5: then 112, or 676 if more than 25 down.

**The four places:**

| ours | HCTP |
|---|---|
| walking off an edge (fall.cpp) | 0.09, nothing else |
| thrown off an edge (fall.cpp) | 0.09, nothing else, unless his act is in phase 111 |
| leap off a pole (12510, room33.cpp) | phase 110: **gravity off**, the animation alone moves him; 111: 0.09 **plus the carried speed** |
| rider off the forklift (683, room31.cpp) | 12091: gravity off; 683 phase 110: gravity on by the act's default; 111: 0.09 **plus the carried speed** [L that 683 reaches `TransactionCase` 0x1ea74c: no exception found] |

The throw off the bike (12089) has no phase 111, so §10.2b stands.

---------------------------------------------------------------------------------------------------
## 9. Room 32: the unbroken wall 430 between the camera and the lockers

**In HCTP this view does not come up: nobody can be behind the wall until it is broken.**

* **The strip is sealed** [C data, L "no way round"]. Room coordinates:
  * static walls (00999.hmd) enclose x -58.6..9, z 28.2..68.9 on the left, the back and the right;
  * its open front is filled by the wall's own collisions at z 28.41: 2074 = x -65..-46.9 and -9.1..10, 2073 = x -46.9..-9.1.
    They overlap the static walls' ends (-58.6 and 9);
  * `gmWallAct` (0x2f0ed0) adds both every frame while the state is below 5, i.e. until the break act ends.
* **Nobody starts there** [C]: `SetGameStartPos` (0x1fc900) has a table for room 32 (0x4199d0), (x, z):
  (-9, 4.5), (-2.6, 22.5), (9, 4.5), (15.3, 22.5), (27, 4.5), (33, 22.5). All are in front of z 28.4.
* The lockers and showers need a man whipped into them, so they are usable only after the break [L].
* Not checked: story scenes that place men themselves.

**1. Nothing hides the unbroken wall** [C].
* `gmWallDraw` (0x2f12d0) tests only its state (+0x80) and the fade counter (+0x84). No camera, wrestler or line test.
  State 2 (start) draws 1288, state 3 draws 1354 (cracked), state 4 draws 1289 + 1318 (falling piece).
* `MyDrawAlpha` (0x2f15b0) fades only 1289 + 1318: from the break act's frame 64, alpha (80 - n) / 80. After that
  the whole object is gone, its sides included.
* The `w` flag exists only for the stage's own models (50001). 430's are gimmick models; body 0 has only `n`.
* Not read: the common `CSkinModel` draw. Back-face culling would not matter: the camera faces the wall's front.

**2. The camera does not change in normal play** [C, re_camera §1.1 / §3.2].
* The 50005 areas fire only at tick 4 of an act that has the move-camera bit (+0x18E bit 0). Then the eye is fixed.
* **Label correction to re_camera §1.4:** the file's comment on (-40, 0, 50) r 15 is "in front of the bath" (the
  showers), not "the wall"; the area is inside the strip. The one on (-42, 0, 8.4) r 20 reads as "in front of the
  sandbag" [L: misspelt].

**3. So there is no HCTP behaviour to copy for it.** If the port's men get behind the unbroken wall in real play, the
fault is how they got there. The picture `b30_lockers_aid.png` is from a test aid.

---------------------------------------------------------------------------------------------------
## 10. Play-test 3 answers (user_feedback_1222c.md points 2, 3, 4, 5, 7, 8)

Marks as above: [C] read in the code / data, [L] likely, [G] unknown. Nothing here was watched in a running HCTP.
Lengths are **60 Hz ticks** (data frame × 2). Counters called "updates" are game updates (50 a second on this PAL disc;
use the same number at 60, as elsewhere). Yaw 0 faces -z, yaw 90° faces -x, -y is up.

### 10.1 Objects that go see-through (their 8) [C]
**The test is not the camera's distance.** The camera's heading is fixed (it looks to +z), so each object has a fixed box on
its far side. A wrestler in the box = the object covers him = it is drawn see-through. Any wrestler counts, not only the
player's. Only these objects do it:

| object | room | box (a man's position) | alpha | how | only while |
|---|---|---|---|---|---|
| cardboard 202 | 30 | world x 20..50, y -1..1, z -20..20 | 0.3 | at once | not knocked over |
| barrels 218 | 30 | world x 35..53, y -31..-29, z 80..120 | 0.3 | at once | not knocked over |
| drum 340 | 31 | world x -4..26, z ≥ -30 | 0.3 | at once | not knocked over |
| sandbag 415 | 32 | x ±10 of the bag's present foot, z 0..+40 behind it | 0.3 | at once | always |
| lions 700 / 701 | 35, 36 | x ±20 of the lion, z +10..+50 behind it | 0.3 | at once | not broken |
| tower (stage model 40) | 35 | his **body point** (+0xF0): x -22..22, z 35..140 | 28/128 = 0.22 | **ramp** | always |
| weapons type 2 and 6, standing (act 11000) | any | body point x ±16, z +6..+21 of it (type 2: x -19..+17, z +6..+36); root y > -1 | 0.22 | ramp | in act 11000; no room 30-36 has one of its own |

* **Ramp:** alpha is a byte, 0x80 = solid. Per update: alpha += trunc((target - alpha) × 0.15), at least 1. It snaps to 0x80
  from 0x79 up, and to 0x1C below 0x24. The target may change only when alpha is exactly 0x80 or 0x1C, so a started fade
  finishes first.
* "At once" has no ramp: 1.0 one frame, 0.3 the next.
* Code: 0x2ff240 (202, 218), 0x2d9150 (340), 0x2b4fe0 (415), 0x26c8f0 (lion), 0x22c990 (tower), 0x1dcbc0 (weapons).
* **Nothing else fades for this reason** [C: every caller of the material alpha and vanish calls, and every object function
  that reads the wrestler list, was checked]: not the trailer, cars, fence, shelves, wall 430 or crate 207. The near walls
  (`w` layers) are never drawn at all.
* If the user wants more objects to fade than this list, that is an addition, not HCTP's rule.

### 10.2 The motorbike (weapon 35, room 31) (their 2) [C]
**Get on:** Square with the **stick neutral**, stance or walk, no weapon, bike picked by `GetWeapon` (within 15) and
|height difference| < 3. He is put at the bike's position and yaw.
* Side: his offset from the bike, crossed with the bike's facing. At bike yaw 0: man at +x → **1903**, else → **1906**.
  84 ticks each, speed 0, then → 1900.

**Acts:** 1900 ride (96, loops), 1901 / 1902 lean while turning (yaw going down / up), 1908 reverse (64, loops), 1907 get off
(110), 1909 parked. 1904 / 1905 (a spin on the spot with a hit from tick 24 to 96) have data but no code starts them.

**Speed** (units per update; parameter row 300: max **1.3**, accelerate **0.02**, drag **0.01**, brake **0.02**, turn **4.5**):

| state | input | effect |
|---|---|---|
| stopped (speed < 0.05) | hold Cross | speed 0.2, act 1900 |
| | hold Triangle | reverse, act 1908 (starts at 0.02, then 0.2) |
| rolling | hold Cross | +0.02 up to 1.3 |
| | hold Triangle or R1 | -0.02, at 0 → 1900 |
| | nothing | the drag (-0.01) is always on, also under Cross and the brake, **but not in acts 12087-12090** (reach, grab, drag, throw) |
| stopped or rolling forward (1900-1902) | Circle held, and nothing before it in the order below | 12090, reach for a man |
| stopped or rolling forward (1900-1902) | Square held, and nothing before it in the order below | 1907, get off. Reverse (1908) reads only Triangle: letting it go stops the bike at once, then Square works |

* **Order of the buttons**, all read as held (+0x1D8), the first one down is the only one that counts [C]: standing (`BikeWait`
  0x2295c0) Cross, Triangle, Circle, Square, and R1 is not read; rolling (`BikeDash` 0x2298d0) Cross, Triangle or R1, Circle,
  Square. So under gas or brake there is no reach and no getting off.
* **Steering:** the stick is a wanted world yaw (8 ways, 45° each; +180° in reverse). Each update yaw turns toward it by at
  most (speed / 2) × 4.5°, in reverse 0.3 × 4.5°. So 2.9° at top speed, nothing when standing. Man and bike share one yaw.
* **Moving:** the bike moves speed along its facing (backwards in 1908); the man is put on the bike's position.
* **A wall:** no crash, no act, and the speed is not cut. The bike's own spheres join the man's push-out body, so both are
  pushed out and slide along [C the spheres and the shared push; L how it looks].
* **Riding into a man: no hit.** 1900-1902 carry no attack key and no attack record. He is only pushed aside [L the push].
* **Knocked off:** when the rider's pairing with the bike breaks (any hit act), the bike stands where it is, act 0, on the
  floor, and can be mounted again after 11 ticks.
* **Get off (1907):** the brake 0.02 and the drag 0.01 both work, so **0.03 per update**, never below 0. While the speed after
  the brake is still over 1.0, the clocks of man and bike are set back by 1 each update: the act stands at its start.
  No steering (`BikeCurve` is not called), the yaw stays. From tick 71 the speed no longer moves the bike. At tick 80 the
  bike goes to 1909, free, on the floor, speed 0. [C `GetOff` 0x2294b0, `Operate` 0x228fe0]
  From 1.3 (worked out, not seen): the act stands about 10 updates, the bike is still by about tick 34, way about 28; from 1.0
  about 17. So it never rolls at tick 71.
* **Getting off beside a wall** [C, 27 Dec, read; not seen in play]: Square starts 1907 at once (`BikeWait` 0x229658, `BikeDash` 0x2299d8). No test of the side, no mirrored motion, no refusal: always the same side, hips 14.6 to -x at the end (4 at tick 60, 9 at 84).
  * **The walls hold him off all through**: 1907 has no default bit and no key that takes his collision or push-out away, and the wall test (0x1debe8 to 0x1dee68, `PlaceStandard` 0x1dd8a0) asks for no act.
  * **The bike gives way with him** until tick 80: the two are one pair, and `SetLocTrn` (0x1e0418 to 0x1e055c) moves the partner by the same push. Its balls are in his list too. From 1909 (tick 80) it stands by itself.

**Drag a man (Circle):**
1. **12090** (66): the hit part is live from tick 6 to 62. A touch deals nothing; it makes that man the partner. Not if
   he is immune, paired, lying or getting up.
2. **12087** pair (106), both immune, the man put at the rider's position / yaw. Speed +0.005 per update up to **0.65**.
3. **12088** pair (120, loops): steer as usual; Cross +0.02 up to 0.65. Ends on **Circle** or after **301 updates**.
4. **12089** pair: until tick 45 he stays at the rider. At **45** he is thrown: velocity = 2 × the bike's motion, up 0.5,
   raised 1, gravity on, immunity off. His part is 154 ticks and he counts as a *whipped* man (§2.1), but objects answer him
   only after the rider's part has ended (tick 82, see below). Rider's part 84, then 1900. **How far he goes: 10.2b.**
   * Damage key 0x56 at tick 48 → `Da(partner)`. 12089's own record is 6 / 14 / 0 / 0; that is the one used (§11.2).

Sound: engine SE 0x94 from the first tick of the first act after getting on, pitch 0..2 = 2 × speed / 1.3; stops at 1907.
The wheels spin with the distance travelled.

### 10.2b How far the thrown man goes (svr-fighter's six questions, 23 Dec) [C unless marked]
**Short: two movements add up, and the larger one is in the animation.** The throw gives 32 × the bike's speed (20.8 at 0.65). The
root motion of 12089 part 1 gives **23.4 forward and 11.0 to his -x side** after tick 45, whatever the speed. At 0.65 his hips end
**44.2 forward, 11.0 aside (45.5 straight)** from where they were at the release. By reading code and data; nothing was run.

*Update* = one game update, 50 a second on this disc. *Tick* = +0xB0, 60 a second, 6 ticks in 5 updates. Forward = the way the bike
faced at the release (-z of his own frame).

**1. The bike's speed in 12089** (`BikeRelease` 0x229fa0, end of `Operate` 0x229308)
* **It does not change:** no drag (skipped for acts 12087-12090), Cross is not read, no limit is tested. Steering still works.
* The 0.65 limit is applied in 12087 every update, in 12088 only while Cross is held. As nothing slows the bike there, it stays.
* 12087 adds 0.005 an update for about 87 updates, so **even from a standing bike he is thrown at about 0.43 or more** [L ±0.01].
  Real throws lie between 0.43 and 0.65. A throw at 0 or 0.3 cannot come out of the normal course of the acts.
* "2 × the motion" = 2 × the bike's step of the **previous update**, i.e. 2 × speed: **1.3 an update at most**.

**2. In the air** (`CCharGravity::ActionLink` 0x1cc7e0, once per **update**)
* Up speed 0.5; gravity **+0.09** an update (added before the move: 0.41 up in the first, then 0.32 ...). Not 0.08: that is the
  value set at creation, overwritten while +0x30 is 0. Nothing sets +0x30 on a man (§8.7).
* **The sideways velocity stays whole.** He starts 1 up, tops out at 2.15 up (update 5) and is down on **update 12** (tick 59).

**3. On the road**
* From update 13 the sideways velocity is **× 0.8 each update** (before the move): 1.04, 0.83, 0.67 ... It adds 4 × the throw
  velocity in all, 90 % of it in 10 updates. It does not stop at once and does not last to the end of the act.
* Up speed = 0, **no physical bounce**. The bounce you see is in the animation: hips 1.9 above the root at tick 84, 7.0 at 108, 2.1 at 126.
* The floor test here is his **root** height (+0xE4), not his limbs: all his body balls are kept clear of it in the air.

**4. Root motion of part 1** (data, 0.01 units; **ticks**, so real time): **added** to the velocity. World hips = root (+0xE0) + the
data turned by his yaw. At the end (key 0x52, then act 443) the root is put under the hips, so the way is kept (`CSara::Pos` 0x1c44d0).

| tick | 45 | 54 | 60 | 66 | 72 | 84 | 96 | 108 | 120 | 132 | 152 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| x | -7.1 | -7.9 | -8.6 | -10.0 | -10.5 | -13.0 | -14.7 | -15.7 | -16.5 | -17.4 | -18.1 |
| z (forward is minus) | +4.1 | +1.1 | -0.7 | -3.9 | -6.2 | -10.1 | -12.5 | -14.7 | -16.7 | -18.4 | -19.3 |
| height of the hips | 5.8 | 6.4 | 6.1 | 5.2 | 4.5 | 1.9 | 5.4 | 7.0 | 3.0 | 2.0 | 1.7 |

  Alone from 45 to the end: **23.4 forward, 11.0 to -x**, 25.8 straight. The last key turns him 110° and starts 443 (lying).

**5. Totals from tick 45 to lying (hips)**. All of these are **added up by me** (script, one step per update; the inputs are the
numbers above). About 89 updates = 1.8 s in every case.

| bike speed | throw: 12 updates in the air + sliding | root motion | together forward | straight |
|---|---|---|---|---|
| 0 (theory) | 0 | 23.4 | 23.4 | 25.8 |
| 0.3 (theory) | 7.2 + 2.4 = 9.6 | 23.4 | 33.0 | 34.8 |
| 0.43 (least in practice) | 10.3 + 3.4 = 13.8 | 23.4 | 37.1 | 38.7 |
| **0.65** | 15.6 + 5.2 = 20.8 | 23.4 | **44.2** | **45.5** |

  Counted from the **bike's place at the release** instead (he hangs 4.1 behind it): forward 19.3 + 32 × speed, 40.1 at 0.65.
  The bike itself goes on at its speed meanwhile.

**6. Walls, cars, objects**
* **Walls:** he is pushed out every update like anyone. Nothing cuts his velocity or ends the act, so he slides along the wall or
  stays against it while 12089 plays on. A normal whipped man is different: `CaseDash` reads the push and plays a wall act. That
  code never runs in 12089 (`TransactionCase` leaves at 0x1e96f4 for the bike acts), so no climb and no wall act either.
* **Cars and other objects:** `CheckAttack` (0x199910) refuses a man who is still paired. He is paired until the rider and the bike
  go to 1900 at tick 82, 31 updates after the release. **Until then he sets nothing off**, only the collision holds him. From tick
  82 to 152 he counts as whipped (ball of 8 round the hips) and objects answer with their usual act (§2.2, §10.6).
* While paired, a push from a wall is also handed to the rider and the bike (`SetLocTrn` 0x1e02f0) [C the code; L how it looks].
* What he does to a third man in his way was not traced.

**For a 60 a second port:** the velocity numbers count updates. Used as they are once per 60 Hz frame, the **distance is the same**
(a sum of steps); he only lands 2 ticks earlier. Root motion runs in ticks, so it needs no change. Do not halve or scale either one.

### 10.3 The shopping cart (weapon 10, rooms 34 / 35) (their 2)
**It is pushed, not ridden** [C data]. It has no vehicle code: it is an ordinary weapon of class 4, and class 4's motions
hold both hands level at chest height (y -10.7) with the cart on the floor about 10 in front of him. My older notes and
`hctp_weapons.py`'s comment "ridden" are wrong for the cart. (Acts 1910-1919, "Car", have no motions: unused.)

All acts are (act, sub **4**); part 0 = man, part 1 = cart.

| input | act | ticks | what |
|---|---|---|---|
| Square at it, stick neutral | the weapon pick-up | | as for any weapon |
| (standing) | 15020 | 54, loops | hands on the bar |
| stick | 15030 / 15060 / 15040 / 15050 | 50, loop | by stick against the direction to his target, quarter turns (0 = forward, 15030; see 13.1) |
| **Triangle** | 15070 | 38, loops | runs with it, rolling sound 85; Triangle again → 15020 |
| **Cross** | 15120 | 60 | shoves it: cart hits at ticks **28..40**, he keeps it |
| Cross at a lying man | 15150 | 60 | the same shove |
| Cross while running | 15110 | 46 | both go 23.3 forward, cart hits at ticks **4..26**, he keeps it |
| **Circle** | 15090 | 82 | lets it go: cart runs 33.8 forward in 80 ticks, hits from tick **26**, then stands (15000) |
| Circle while running | 15100 | 62 | he goes 38.6 forward; at tick 24 the cart is loose (15160, hits while loose) |
| Square | | | lets go, the cart stands there |

* Hit sphere (0, -4, 0) r 4, hit sound 32. Record of 15110 / 15120 / 15150: 4 / 4 / 4 / 4 (head / body / arms / legs) [C]. The
  released cart's record was not traced [G].
* Its sphere joins his push-out body, so the cart stops him at walls [C the sphere, L the feel].
* **For the port:** like=91 (a trolley that can't be lifted) blocks all this. It needs class 4's own motions, or at least
  walk / run / shove / release with the cart on the floor in front.

### 10.4 The forklift 320 (room 31) (their 3) [C]
**Get on:** Square edge, stance / walk / run, no weapon, his body sphere (r 5) touching one of two spheres (r 10) at the lift
±10 sideways. Put at the lift's position / yaw, immune. Side as for the bike: +x at yaw 0 → **12080**, else **12081** (54).
Then 12085 and state "driving". Square edge while driving: **12084** (72), speed 0, parked at once.
**Beside a wall 12084 is not held off** [C, 27 Dec]: as it starts, the code itself switches his push-out off (+0x18A bit 6, +0x18B bit 0; 0x2fb588 to 0x2fb5bc), and neither the motion nor a new act puts it back before the end. No test of the side, no mirrored motion,
no refusal: always to +x, 12080's side, hips 13 out. The lift is about 7 half wide, so right beside a wall his middle can end some 6 past it [computed, not seen]. The push-out is back with his next act.

**Driving:** 12085 straight, 12082 / 12083 turning.
* Speed: Cross +0.015 up to 1.0; Triangle -0.03 down to -1.2; R1 brakes 0.05 toward 0; nothing: -0.0125 forward, +0.0075
  in reverse, toward 0. It moves **0.75 × speed** per update.
* Yaw toward the stick's 45° step (+180° in reverse) by |speed| × 1.41° per update.

**The crate, step by step.** The forks are one node of the lift; the crate (1317) sits at that node each frame.
1. **Circle edge** (driving, loaded): the fork node rises from 0 to **-18** (18 up); the crate rises with it. The move is
   eased: step = (goal - now) × 0.05 × s, s growing 0 → 4 over 20 updates [C numbers, L the exact formula].
2. **When the forks arrive (no second press)** the crate plays **act 86** (92 ticks: it tips and falls off, sound 144 at
   tick 38) and stops following the lift. The forks start down again by the same easing.
3. Fades: crate from update 60 to 140, shadow 30 to 70 (× 5/6 on PAL). Dust particle 57 at the crate 29 updates after the tip.
4. When the forks are down it is empty. **Circle again** raises them; at the top they come down by themselves.
5. **Reload:** empty, forks down, and the forks' foot (r 2) over zone 321: x -97.8..-77.8, z -126.5..-66.5 → crate back in act
   85, shown over 65 updates, everything reset.

**A man there** [C]:
* under the falling crate: four spheres r 10 on the crate's nodes 0..3, from the tip until it has faded to 112/128;
* under the forks coming down: one sphere r 12 at the fork node;
* touching either → **340** (also his paired partner), unless lying, already in 340, or the driver. No damage key in 340.
* The loaded crate also pushes men away: sphere r 12 at (0, -12, -15) of the lift, gone once tipped; the falling and lying crate
  has a ball of r 8 for weapons only (17.6).

**So the user's "does not lift the box and tip it" = steps 1 and 2 must follow from one press.** Tracks: room 31's 50102 bank,
acts 85 (1 frame) and 86 (46 frames).

### 10.5 The big truck, room 31 (their 4)
**The way up exists; my older notes missed it.** They listed attribute 0xDC / act 12523 as "passes through walls". It is the
truck climb [C]:
* **Climb face:** the open strip under the trailer's side: x **91.1**, z **-61.6..26.1**, y **0..-5** (00999.hmd triangles
  96, 97, low byte 0xDC). The side above it (-5..-34.5) is plain wall.
* **Trigger:** **running** into it head-on (his own run or whipped), as every climb (re_hctp_rules §3.1). Walking never
  climbs, no button. Unlike the car climb it does not check `ClimbOK`. With a weapon: no climb, he stops and stands (15020); only 0xFE goes up with one (17.35) [C].
* **Act 12523**, 172 ticks. Yaw = into the wall. Gravity off, wall push-out off (+0x18A b6, +0x18B b0, +0x18D b3, +0x188
  b7). His position is not snapped at the start.
* **End:** the last key moves him **34.41 up, 12.26 forward, 1.57 sideways, yaw -9°**. That is the trailer's roof (y -34.5).

**On top:** roof x 91.1..116.7, z -64.5..30 at y -34.5, walls on north, south and east; ordinary floor, everything works.
**Down (corrected, §11.1):** at the open **west edge (x 91.1, z -61.6..26.1)** he gets **660**, then the hurting landing **676**.
From above, Cross at a man at least 8 lower is a dive (§3.4).

**A throw off the roof, also missed before** [C] (`NageParking` 0x398140). A grapple throw becomes the pair act **12524** when:
* thrower y ≤ -30 and x ≤ 109; victim x ≤ 99 and not east of the thrower;
* thrower's yaw between 45° and 135° and victim's between -135° and -45° (victim nearer the edge, face to face).

Then thrower yaw = 90°, victim yaw = -90°, victim x = 96. Thrower 192 ticks, damage key 0x56 at tick 134. The victim goes
(sub 0) 146 → 110 → 111 falling → 112 landing, 150 → lying (act 1).
This also corrects §2.1 and §8.4: the whip pairs are not the only "man into the scenery" pair acts.

The **box** (x -58.3..-36.7, z 19.8..43.3): climb face south only (0xFE, z 19.8) → 256 (own run) / 262 (whipped), 12 up.

### 10.6 What a thrown man does at each object (their 5)
**There is no "leaning" act in HCTP.** He goes into the object's own act. If the data ends before the object lets him go, he
**holds the last pose** (past the last frame no pose is set, re_hctp_rules §5.3).

**The crate ("chest") 207, room 30** [C]. Counter = updates since it started:

| time | whipped at it: thrower still holding | he runs into it (own run, or released) |
|---|---|---|
| 0 | pair **12034**: both put at the crate's position, **thrower yaw = crate yaw, victim yaw = crate yaw + 180°** (the older row had these swapped); crate (12034,0,2) | **12032** at the crate's position and yaw; crate (12032,0,1) |
| 0..340 / 0..176 | victim part (12034,0,1), 340 ticks; thrower part 266, then free | 176 ticks |
| then to 420 | act **1660**: no motion data, he holds the last pose: he is inside the crate | the same |
| 420 | **12043**: climbs out (396 ticks); crate (12043,0,1) | the same |
| about 816 | lying (act 1) | the same |
| 901 | crate can be used again | |

* So he stays in it about **7 s** (420), and is free only after about **13.6 s**.
* Immune while inside; in 12034 it is the thrower who may be hit after tick 210 [C the flag, L the reading].
* Condition for "runs into it": running, root within 5 of the zone, yaw 150°..210° from the crate's.
* Any other whipped approach to the crate is the climb wall (664), not the shut-in.

**All objects.** "Moves" = the root's travel during the act, backwards unless said:

| object | act | ticks | moves | then |
|---|---|---|---|---|
| cardboard 202, fence 319, drum 340, box 341, shelves / stands 440 445 467, items 460-468, TV 435, wall 430, shop windows 550 | 12014 sub 1..5 at random [C; the sub for 435, 550: L] | see below | | |
| barrels 218 | 12014 sub 0 or 4 | | | |
| cars 310 / 318 | 12014 sub 0..5 | | | |
| 12014 sub 0 | | 64 | 11.8 | stands |
| 12014 sub 1 | | 196 | 36.3 | lying (0) |
| 12014 sub 2 | | 78 | 13.4 | stands |
| 12014 sub 3 | | 128 | 8.3 | lying (0) |
| 12014 sub 4 | | 146 | 14.2 | stands |
| 12014 sub 5 | | 66 | 12.3 | lying (1) |
| railings 206, pipes 209, forklift crate | 340 | 64 | 11.8 | stands |
| swinging sandbag 415 | 340 or 342 | 64 / 92 | 11.8 / 2.0 | stands |
| crate side (0xFB), taxi (0xD9), whipped | 664 | 64 | 6.6 back from where he began, after 4.4 towards the wall (corrected 27 Dec, was "forward"; he does not get up there, 17.37) | stands |
| lockers 400 | **12071**, then **12072** | 98, frozen while the timer (120) runs after the door act (74), then 90 | 0, then 18.3 forward | stands |
| toilet 405 | **12076**, then **12077** | 254, then 126 (§10.7) | 0, then 7.0 forward | stands |
| shower 420 | **12086** | 260 | 14.2 forward | stands |
| generator 311 | **12079** | 258 | 7.8 | lying (448) |
| trailer side 317 | pair **12078** | victim 342, thrower 304 | | lying (476) |
| fountain 710 / 711 | pair **12027** | 260 / 272 | | |
| steam jets | 12047 (206), 12041 (no motion: hidden in the crate, out at 300 by 12043), 12518, 678 | | | |

"Stands" = the end op 0x58 back to stance [L]; "lying" = a jump to that act in the data [C].

### 10.7 Room 32's toilet 405 (their 7) [C]
**In HCTP it does not loop.** 12076's data does have a loop at its end (tick 160 back to 8), but the object stops him before it:
* **0:** whipped (or falling) man: act **12076** at the toilet's position / yaw, immune. Door counter = 0, state 0.
* Each update, once the door counter is **≥ 101**, his act frame is **set back by one**: he freezes in the pose of about tick 101.
* Counter **254**: act **12077** at the same place, immune, door counter = 0, state 1. 126 ticks, once, then he stands.
* From tick 31 of 12077 on the toilet is free again; cool-down 60 updates.

The port's loop is this missing hold.

**The door** (model 1293) is **always drawn** and always solid (2032 follows it): it never appears or disappears. It is turned
by code round its hinge node; object act 84 is **not** used for it. At rest it stands open at **-168°**. Keys (counter:
angle), in between a turn over the ticks to the next key:

| state | keys |
|---|---|
| 0, he goes in | 0: -168, 18: -156, 26: -162, 52: -110, 72: -65, 82: 0, 88: -7, (94: 0) |
| 1, he comes out | 0: 0, 28: -88, 36: -95, 50: -78, 68: -24, 84: -151, 102: -154, (114: -168) |

* **The door is at each angle at that angle's own tick** (-156 at 18, shut at 82, -168 at 114): at key i the code takes angle
  **i+1** as the goal, over t(i+1) - t(i) (`DoorMotion` 0x2b44d0, the load at 0x2b45e8). The bracketed entries are real goals:
  seven turns over eight keys [C tables and key setting; L that the turn is linear]. (An earlier version of this section said
  "one key later": wrong.)
* So: shut at 82, bounces to -7 at 88, shut from 94 until 254; then opens, swings, and rests open from 114.

### 10.8 Corrections made with this
* re_hctp_rules §2 row 207: thrower and victim yaw were swapped. §3.2 row 0xDC: it is the climb onto the trailer.
* §3.1 / §2.2 rows "0xDC": the same. §2.1 "only three whip-pair acts": plus 12524 (a grapple throw, not a whip).
* The cart: pushed, not ridden.

### 10.9 The COM and the vehicles (svr-fighter's question)
Sources: the COM's think tables on the disc (`COM/SMnn` = general, one of 52 per wrestler; `COM/ST31` = room 31 only), its state
function `GetMotionToCate` (0x262d00) and the commands. Buttons are the COM's virtual pad. Script: `rules\com.py`.

**1. A COM whose opponent rides** [C tables and code]
* There is **no rule for it: no waiting, no keeping away.** A rider has state 0x10B (bike) or 0x10C (forklift). No row in any
  wrestler's general tables (all SM / TM) or in room 31's asks for that as the *opponent's* state (only the referee's tables SG00 / SG03
  have a row for "holds a weapon", which covers riders: it grapples). Both fall under group **0x100
  "standing man"**, so the COM uses its normal rows, the same for both vehicles.
* Close (under 16): grapple about half the time, else strikes or combos. Example SM00: grapple 45, strike 10, combo 20, small rest
  walking (at under 12: grapple 65-75). Further away: walks or runs to him as to any man. With a weapon: weapon strikes / throws.
* **Cart:** a man with the cart is "a man holding a weapon" (0x104), again in group 0x100. No difference.
* So 82349 updates beside a driver is not HCTP's behaviour. **For the port: treat a rider as a standing target.**

**2. Can the rider be hit?**
* **Yes, by strikes and running attacks** [C]: the hit test (`Ateta` 0x1cf640) asks only for the immunity bit (+0x188 b2) and
  has no test for riding. Immune: getting on the forklift (12080 / 12081) and the bike's drag pair (12087-12089). Driving
  (12082 / 12083 / 12085) and riding (1900-1902, 1908) are not immune. The damage is the attack's own.
* **By the standing grapple, without a hold** [C, read in code, not seen in play; corrected 26 Dec]. The try (act 220) has one ball of radius 5 live at ticks 12 and 13,
  9 x (height factor)^2 in front of the grabber's root and 15 up. It must touch one of the driver's body balls; no distance number and no angle test. `Nage` 0x1c7f90 then
  refuses the hold: his lower foot is about 10 up and the limit is 4 (test at 0x1c9490). `Ateta` does not stop there (0x1cfca8 to 0x1cfd50) but goes on as if it were a **blow**, with an empty attack record:
  he gets a hit act, which the lift turns into 12091. So he comes off, **there is no pair act, the grabber plays his try to the end**, and there is no damage [L: the record is all zero].
* **By the running grapple:** nothing happens if he counts as in the air (`DashNage` asks `Kuutyuu`) [C]; whether a driver does depends on his ground bit +0x17C, not settled [open].
* **By a thrown weapon** [C: it ends in the same `Ateta` 0x1cf640, §13.10].
* **He can neither catch the weapon nor reverse anything** [C, 26 Dec]: neither test asks for riding or for empty hands, but both ask for an act that allows reversals (+0x18A bit 5), and none of these does: 1900-1910 (bike), 12080-12085 (forklift), 15020-15199 (cart, any weapon). Not by default (`GetDefStsBit`), not by an op in their motions, and the vehicles' own code sets other bits only. The computer man the same: his press has no effect there.
* **Whether the grapple reaches him** past the pushing (17.6) [computed 26 Dec from the balls, his pose and act 220; facing straight at him; not seen in play]. He sits 5.5 to 6 behind the lift's
  origin, hips 15.6 and chest 19.4 up. Gap left between the ball and his body, 12 updates into the try, for height factor 0.88 / 1.0 / 1.095 (negative = touches):

  | from | stands from the origin / from his seat | gap |
  |---|---|---|
  | side, level with the seat | 10.1 / 7.2 pressing on, 15.8 / 12.4 let go | -2 to -6: **always** |
  | side, level with the lift's middle | 9.9 / 11.3, 12.6 / 13.8 | -2.7 to -5: **always** |
  | side, level with the forks | 16.9 / 21.7, 19.7 / 24.5 | +3.3 / +1.4 / -0.2, +4.4 / +2.5 / +0.8: practically no, with the crate no |
  | behind | 20.4 / 14.9 pressing on | +1.5 / -0.5 / -2.3: **normal and tall men** |
  | behind | 22.9 / 17.4 let go | +2.2 / +0.2 / -1.6: tall men |
  | front, forks empty | 22.4 / 27.9, 24.9 / 30.4 | +7 to +11: **never** |
  | front, with the crate | 28.4 / 33.9, 31.3 / 36.8 | +13 to +18: **never** |

  Uncertain by about 1.1: whether act 220's own small step forward counts for the ball.

| | forklift | bike | cart |
|---|---|---|---|
| his act | the hit's act is **replaced: at the next update any act other than 12082 / 12083 / 12085 becomes 12091** [C] (8 ticks, at the lift's position / yaw, wall push-out off), then **683 sub 110** falls → 111 → 112 (130) → **446**, lying face up | the normal hit act for the blow [C]; no special fall | the normal hit act |
| vehicle | driver state cleared, stays there, engine off; can be boarded again [C] | pairing breaks: act 0, on the floor, free after 11 ticks [C] | goes loose (15160), as any dropped weapon [C] |

* So every hit, light or heavy, throws the driver off the forklift. The standing grapple does it too, as a blow (above; no pair act).
* 12084 (getting off by himself) is the driver's own act and is not replaced.

**3. Does the COM ride? Yes: bike and forklift** [C]
* **When** (SM tables, all 52 the same; COM empty-handed, standing or walking, opponent **25 or more** away):
  * forklift, looked at first: nobody is on it and the COM is within **60** of its boarding point → command 0x140F, weight **30 of
    100**: walks there, presses Square;
  * else the bike: free, within **100** (height within 15) → command 0x140E, weight **30 of 100**: picks it up as a weapon.
  * Personality and difficulty shift the weights a little.
* **What it does on it** (ST31; opponent's state must be in "any", i.e. not one of the untouchable ones):
  * 90 %: `CComCmd_MoveWihtBike` (0x27e0c0), **the same for both vehicles**: holds Cross plus the stick through **8 fixed points**, two
    laps of (x, z) = (-30, 0), (60, 0), (60, -60), (-30, -60); a point counts as reached within **10**;
    then presses Square until he stands.
  * 10 %: gets off (0x2201).
  * It does **not** chase the opponent. If the opponent comes within **15**, it taps **Circle** instead of driving on: on the bike
    that is the grab (12090), on the forklift it lifts the box, or the empty forks.
* When its walk-to-target command runs while it is riding, it presses Square: it gets off to fight on foot [C].
* **Cart:** no row of its own. It can only be picked as "a weapon near" and is then used like one [L].
* The coordinator may still choose that our COM never rides; these are HCTP's numbers if it should.

## 11. Play-test 4 answers (user_feedback_1223.md points 3, 4, 7, 8, 9, 10)

Read from the disc's code and data only, nothing seen in a running game. [C] = proven from code / data, [L] = likely, [G] = guess.
Buttons are HCTP's. In the port's layout Cross is X (strike), Square is Y (action) and Circle is B. Damage = head / body / arms / legs.

### 11.1 Coming off the trailer, and falls in general (their 10): the user is right [C]
**My earlier "falls deal no damage" was wrong.** I had only looked for damage keys in 660 and 285, and missed the act that follows 660.

* **Room 31 has its own drop test** (`HicDrop` 0x1e70e0, branch 0x1e7680), run every frame. All of these must hold:
  * root y < **-30**, gravity on, **hips x between 70 and 92** (the trailer's west edge is x 91.1);
  * not already in 660, not in a dive (acts 3500..3699) unless that dive has landed (sub 112).
* Then `MakeDrop` → **act 660**, a partner is let go (§8.6). Root x and z × 0.99, and velocity vx = -x × 0.005, vz = -z × 0.005
  (about -0.46 in x: away from the trailer). **So walking, running or being pushed to the edge always gives 660, never 285.**
* **Landing** (`TransactionCase` 0x1ea608): 667, and in the same frame, **if he is more than 25 below where the fall began
  (+0x25C, stored once when 660 starts), act 676 instead**. The trailer is 34.5 high, so it is always 676.
* **Act 676:** 88 ticks, bank 0, damage key 0x56 at **tick 4** → himself, record **31 / 31 / 31 / 31**
  (raw `a402831fdff77d1f0a000000`), sounds 28 + 17 at tick 2 and 13 at tick 4, ends lying (act 1).
  For scale: the locker or shower is 0 / 12 / 0 / 0, a cart shove 4 / 4 / 4 / 4.
* **The same test at the end of every jump phase** (0x1ea84c, any act in sub 110 → 111, start = root y at sub 110): more than 25 down →
  676 instead of the landing phase 112. By the code that covers a **dive from the trailer, the throw off the roof 12524, and the
  pole jump 12510** [C the test; L that each of them reaches it: no exception found].
* **Buttons on the roof:** Square does nothing, Cross at a man at least 8 lower is the dive. **There is no safe way down.**
* Rooms 30 / 33: the same landing rule, so their drops of more than 25 through 660 (roof 110, ledge 60) hurt too.
* Unchanged: 285 (a walk-off where no drop test exists) has no damage, whatever the height. 660 of 25 or less → 667, no damage.

### 11.2 Bike: grab and throw (their 3) [C]
Details in §10.2. In short:

| step | rider | other man | ticks |
|---|---|---|---|
| **Circle** while riding | **12090** part 0, reach live tick 6-62, no damage | - | 66 |
| the reach touches him | **12087** part 0 | 12087 part 1, put at the bike's place and yaw | 106 |
| dragging, steer, **Cross** speeds up to 0.65 | **12088** part 0 | 12088 part 1 | 120, loops |
| **Circle**, or after 301 updates | **12089** part 0 → 1900 | 12089 part 1 → lying (443) | 84 / 154 |

* Bike = part 2 of each. He can be grabbed unless he is immune, paired, lying or getting up. No on-screen prompt was found [L].
* Thrown at tick 45 of 12089: velocity 2 × the bike's own motion plus 0.5 up. Both stay immune until then. Distance: §10.2b.
* **Damage at tick 48: 6 / 14 / 0 / 0** to the thrown man. (Closes the open point: `JumpActDouki` starts both acts first, each start
  loads the act's own record, and only then copies it to the victim. So **crate 12034 deals 0 / 12 / 0 / 0**, not 0. Pair acts with
  no record of their own, 12078 / 12027, reuse the thrower's last one, which is act 800's zeros.)
* **Into things:** +0x24B = 1 marks him as *whipped* [C]. In room 31 the objects that answer a whipped man are cars 310 / 318, fence 319,
  generator 311 (its yaw condition), drum 340 and box 341. They answer with their usual act (§2.2). 12089 counts as
  running for the mask [C], but only from tick 82, when the pair is over (§10.2b part 6).

### 11.3 Shopping cart: a man put into it (their 8) [C]
* **Start:** holding the cart, standing: **Cross + stick up or down** (`CaseWeaponFight` 0x1f3eb4) → act **15250** (60 ticks, cart live ticks
  28-40). Neutral, left or right = the plain shove 15120. It is not a whip and not a bare-hand grapple.
* **It takes him if** the cart touches a man who is standing on the floor, at the same height, and **facing the pusher within 67.5°**.
  Otherwise it is an ordinary cart hit, 4 / 4 / 4 / 4.

| act (sub 4) | pusher, part 0 | other man, part 1 | cart, part 2 |
|---|---|---|---|
| **15251** (stick down) / **15252** (up), same motion | 128 ticks → stance; damage at tick 4: **4 / 4 / 4 / 4** | 68 ticks, heaved in | 68 ticks |
| **15472**, from tick 66, without the pusher | - | rides, 196 ticks, falls out about tick 100-126, ends lying (act 0) | rolls on, ends standing free (15000) |

* In 15472 man and cart travel together: he ends about 49 back, the cart about 72 on. No steering, no ram and no attack key in it.
* **Reversal:** 15490 (80 ticks): the other man takes the cart and hits back; attacker → stance, the other man → 15020 holding it [L reading].

### 11.4 Cars in the parking lot (their 9): no explosion there in HCTP's code [C]
**Room 31, cars 310 and 318** (`CGmBrokenCar::MyAction` 0x2ec050). There is no counter and no damage threshold. Three separate events:

| event | needs | car | man |
|---|---|---|---|
| zone A, once | strike, whipped or running man (mask 13), not in 660 | act 35, glass, part A flies off, sound 0x21 | 12014, sub 0..5 |
| zone B, once | the same | act 34 (dented), glass, part B, **smoke 58 (310) / 59 (318) for 300 ticks** | 12014, sub 0..5 |
| crush, after A **and** B | a man slammed or lying on its roof takes damage | act 36, particles 55 / 56 for 10 ticks, sounds 0x6F + 0x21 | keeps his own act |

After the crush each whipped man again gets 12014 and the car act 37. 12014 deals no damage. The car's `ChainExplosion` is the empty base function.

**The explosion belongs to room 33's taxis** (`GmCarRun`). Rewritten 23 Dec from the code for svr-fighter. It corrects three things
said here before: the radius is not 16, the man who sets it off is **not** hit, and a man holding a weapon **is** hit.
"Update" = one game update, **50 a second on this PAL disc**, not a motion tick (60 a second); see "Driving" below. -y is up; a taxi's position is its origin on the road (y 0), and it drives along +x.

**1. Who sets it off** [C] (`CarBombCheck` 0x1a6d60 → `IsRoofFall` 0x1a7050, every update while the taxi is driving or standing).
For each man in slot order, the first one who passes all of this:
* **touching:** a sphere of radius **15**, centred **10 below his root** (root y + 10), touches the taxi's *body* collision (below);
* **height:** his root y is **above -25 and below -5** (-25 < y < -5);
* **state**, one of:

| state | acts | notes |
|---|---|---|
| dive attack, falling | 3500..3849 **with sub 111** | any dive, off a pole, the helicopter or a ledge |
| `IsHeliDown` acts, falling or landing | **12510, 12502, 12503** **with sub 111 or 112** | the plain pole jump and both plain ways off the helicopter |
| hurt this update (`IsDamage`, set by `Da` 0x1c52f0) **and** in | a fall reaction 4970..5399, or lying (`Down`), or 12510 / 12502 / 12503 / **676** | so 676 on the roof sets it off at its damage key, tick 4 |

* **It goes off in the air, not at the landing.** From y -25 he is already within reach, 10 above the roof. The landing changes sub 111 to 112 (or to
  676 when he fell more than 25) only when he meets the floor. Off a pole (76.8 up) he has more than 50 to fall before he enters the band.
* **He need not be right above it:** the sphere also touches the edges, so falling past the side within about 15 of the body counts too.
* Sub 110 (the take-off) never counts. 12510 and 12502 go 110 → 111 after 72 ticks; 12503 starts in 111. From a pole or the helicopter all of them are in 111 before y -25 [L: from the heights].
* Standing, walking, climbing or fighting on the roof does nothing. Nor does a throw's own damage while he is still in the throw's act
  [C: the act lists; L: which slams end in 4970..5399].
* **660 alone does not count.** A man in 660 sets it off only through the 676 that follows a drop of more than 25.

**2. The taxi's size** [C data]. Two collisions, in the car's own frame (x = driving direction, z = sideways), both moved with it each update:

| kind (table row) | body (`+0x60`): x | z | bonnet / boot y | roof y, x range | run-over box (`+0x64`) |
|---|---|---|---|---|---|
| 540 (2001) | -30.0..27.0 | ±9.6 | -10 | -14.9, x -14..1.7 | x -28.8..9.6, z ±11.6, y 0..-17.8 |
| 541 (2004) | -29.0..29.0 | ±9.7 | -10 | -14.6, x -10.4..4.3 | the same |
| 542 (2007), the long one | -40.2..37.7 | ±9.5 | -10 | -15.0, x -24..17 | x -42..24.9, z ±12, y 0..-17.8 |
| 543 (2014) | -27.8..26.6 | ±9.7 | -10 (bonnet only) | -17.4, x -23..1.6 | as 540 |

* The body is a real solid for everybody: it is added to the room's collision every update it is not blown up. Sloped windscreens join roof and bonnet.
* The explosion test uses the **triangles of the body**, not a distance from its centre. A box with these numbers is a fair stand-in.
* Lane z 157.5 (515, 525) uses kind 542 only; lanes z 114 and 70 draw one of 540..543 at each start.
* The number of taxis depends on the men in the match: 6 for up to three men, then **9 - men** (4 men: 5, 6 men: 3).

**3. Standing on it, and getting up** [C] (`CarRun` 0x1a6340)
* **Yes, he can stand on it**: roof, bonnet and boot are floor triangles.
* **Carried only while the taxi is below its cruising speed and not braking.** Each update in that phase, every man with root y < -1 whose sphere
  (r 10, at the root) touches the body gets the taxi's own step added to his x. One such man: the taxi creeps, acceleration / 4 and top
  speed / 4. Two or more: it stops for 60 updates, again and again while they stay.
* **At full speed there is no carrying and no slowing:** the men check is skipped once speed = cruising speed, so it drives out from under him.
* Speeds and braking per kind: "Driving" below. It brakes for men,
  weapons in the box ahead (x 14.7..102.5, or 21.7..114.9 for 542; z ±19.5; a man counts when three of his body parts are in the box and lower than 20 up), or the lane's other taxi within 120 ahead.
* **There is a climb:** the upright sides of the bonnet and boot, front and back faces included, carry **0xD9** (16 triangles on 540..542; on 543 only the bonnet's 8).
  A man who **runs** into one, facing within 45°, plays **(256, 2)**: 50 ticks, **10 up and 4.3 forward**, so he stands on the bonnet or boot. A **whipped** man
  plays **664** there (7 / 7 / 2 / 2 to himself; he bounces off and stands on the ground, 17.37). The door sides (attribute 0xFF) are plain wall.
  A taxi rolling faster than a third of its cruising speed runs over a man who is walking, running or taunting first (12014).

**3b. Driving: the numbers** [C data 540..543 + code] (added 23 Dec)

| kind | acceleration per update | braking per update | cruising speed per update | wait before a run, updates |
|---|---|---|---|---|
| 540 | 0.02 ± 0.0025 | **0.1** | 0.8..1.4 | 200 ± 50 |
| 541 | 0.01 ± 0.003 | **0.1** | 0.6..1.6 | 140 ± 80 |
| 542 | 0.015 ± 0.0035 | **0.12** | 0.4..1.8 | 110 ± 100 |
| 543 | 0.015 ± 0.0035 | **0.12** | 0.4..1.8 | 110 ± 100 |

* Acceleration (never below 0.001), cruising speed and wait are drawn once per run, evenly over the range. A wait is at least 1.
* **Each update, once:** speed += acceleration while below cruising speed (capped at it), or speed -= braking down to 0; then x += speed.
  Nothing halves or scales the step.
* **End of the lane without a blow-up:** the same routine as after one (`ChangeCarInit` 0x1a5ab0), in the update where x reaches the lane's end: back to
  the start, speed 0, a new kind, and the wait of the **new** kind from the table. No fade, no tyre.
* **First run of the match:** the wait comes from the lane instead: 515: 300, 521: 500, 523: 200, 525: 900, 527: 700, 529: 500, ± the kind's own spread.
* **How often is an update?** One pass of the main loop: `AllAction` once, then one wait for the screen (`AppMainLoop` 0x1003d0). This disc sets PAL
  (`AppInitialize`, mode 3) and the match does not reset the mode, so **50 a second**. The fighters' motion clock makes up for it (`SetKey` 0x1b69d0:
  6 ticks in 5 updates = 60 a second); the taxi's code does not. So the disc's taxi cruises at 40..70 units a second (kind 540), not 48..84.
* **For a 60 Hz port:** either the numbers as they are, once per 60 Hz frame (what re_hctp_rules §5.4 advises for all gimmick timers: they look written for
  60 and not adapted to PAL [L]; an NTSC disc was not read), or this disc's real-time pace: speed × 5/6, acceleration and braking × 25/36, waits × 6/5.
  Halving is right in neither case.

**4. The blast** [C] (`ChainExplosion` 0x1a6dd0, `GmExplosion::Action` 0x199cb0)
* **Centre:** the taxi's origin at that moment (on the road, y 0). It stays there.
* **Radius:** R = data word 5 of the kind: **70; 140 for kind 542**. At update t it is R × t / 16 for t = 1..15, then stays at R × 15 / 16
  (**65.6 / 131.3**) for t = 16..19; removed at t = 20. A sphere, measured in 3D to the man's root, tested every update.
* **The man who set it off is left out**, for the whole blast and for every taxi it chains to. He just goes on with his act: the taxi's collision is gone from
  the next update, so he falls on to the road and lands there (12510 off a pole: 676, and its own damage). In the fall-reaction case (4970..5399) the one
  left out is his **opponent** (+0x3C), if he has one.
* **Everyone else in range**, once each (the hit sets immune, +0x188 bit 2, and a man already immune is skipped):
  1. yaw set at once to face the centre;
  2. root y < -3 → `CSara::Pos(hips y)`, then **660**; else **12015** (146 ticks, about 30 back, gets up, no damage key).
* **Paired acts:** a man in sync is skipped, **except** in the weapon acts 15020 (stand), 15030..15060 (walk), 15070 (run) and 15110..15150 (strikes).
  So the man **holding a weapon is hit** like anyone else, but not during his other weapon acts while synced [C code; L that the weapon is what syncs him].
  That he drops it is the usual rule for leaving the weapon acts [L].
* **Lying:** no test for it. A lying man in range gets 12015 too, straight from the floor.
* **No damage** from the blast itself; only a 660 that ends more than 25 lower (676) hurts.
* Looks: particles 13 and 21 at the car (y - 4) on for **10 updates**, 8 lights, sound 0x6D, camera shake.

**5. After it** [C] (`FrameActive` 0x1a5f30)
1. The wreck stays, **without collision**, and plays its own motion (car act 11..14 by kind). It flickers: drawn every second update.
   Counter from 106 / 114 / 110 / 112 (kinds 540..543), then 30 more updates of fading.
2. When that ends (about 137 / 145 / 141 / 143 updates) **a tyre (weapon 52) is made** at the wreck, offset (23.1, -9.3), (12.8, -11.0), (12.4, -11.4) or
   (21.5, -9.6) in x, z by kind, x kept within -170..70. Only in weapon slots 1 and 2, whichever is free: at most two tyres.
3. **The taxi comes back:** a new kind is drawn, it goes to the start of its lane, waits as in "Driving" (3b),
   and drives again. It can explode again. "Once per taxi" only meant once per run.
* **Other taxis:** at t = 15 every live object whose own origin is within R × 15 / 16 gets its `ChainExplosion`. Any taxi in range **blows up
  the same way**, with its own full blast from its own origin, and can chain on. Lanes are about 43 apart, so neighbours are often in range.
  A taxi already blown up ignores it. The helicopter's own version only sets one value of its flight (+0xA8 = -10, not traced [G]). A taxi still waiting at its start would count too [C: no test for the wait].

**Room 31's cars never explode** (their `ChainExplosion` is the empty base function).

### 11.4b A whipped man who meets the trailer or the fountain with no pair act (svr-fighter's question 6) [C]
There is no lean, no turn and no hit reaction for this in HCTP. `CaseDash` (0x1ee6f0) treats him as any runner, by the attribute he runs into, when the
push is from the front (within about 34°):

| where | attribute | he does |
|---|---|---|
| trailer side, z -61.6..26.1 (the strip y 0..-5) | 0xDC | **12523: climbs onto the trailer**, whipped or not (172 ticks, 34.4 up, no damage) |
| rest of the trailer's side (z below -61.6 or above 26.1) | none (0xFF) | **stops**: act (50, 2), 10 ticks, then stance |
| fountain rim | 0xE3 | **12021**, whipped or not: 72 ticks, 26.7 forward and **19.4 up**, no damage, then stance. That is the height of the fountain's middle (collision 2025, top 19.9) [L: he stands on it] |
| any other plain wall | none | the same stop |

* The stop comes on his **second** blocked update (counter +0x24E). His yaw is kept: he ends standing, facing the wall.
* A glancing hit (more than about 34° off) is not a stop: he is pushed along the wall and runs on.
* A whipped man also stops by himself, the same (50, 2), when his run counter (+0x280, 120..160) is used up.
* So at both objects he normally ends **on or in** the object, not leaning on it. The pair acts (12078, 12027) come only while the thrower still holds him (§8.4).

### 11.5 The pole in Times Square (their 7) [C] (`PoleAction` 0x241d20)
* **Square at the base** → 12009 sub 0 climb (152 ticks), sub 1 = on top. The root stays at the base; the height (-76.8) is only in the motion.

| on top | act |
|---|---|
| Left / Right held | turns round the pole, 3° per tick |
| **Cross** pressed | **his own dive attack**, sub 110, aimed at the opponent (12510 if that man is on the helicopter) |
| **Square** held | **12510**, the plain jump off: 72 ticks, 18 falling, landing 156, lying |
| 600 ticks | 12510 by itself |

* **There is no climb-down in HCTP.** The user's wish (Y climbs down, X jumps) differs from the disc: there Y jumps off and X dives.
* **The jump starts at the top:** before every jump the code calls `CSara::Pos(hips y)` (0x1c44d0): **root x / z := hips x / z, root y := hips y, and
  the motion's offsets shrink by the same amount.** The port starts 12510 at the foot, so that move is what is missing.
* 12510 itself: about 71 forward, 11 up, then down. The drop is over 25, so by §11.1 it ends in **676** [L].

### 11.6 Forklift crate (their 4) [C]
* **Place:** the crate sits at the lift's node **bone01** (table 0x412a20, entry 1), not at the lift's origin. In the model that is
  **(0, -2, -10.8)**: **10.8 ahead** along the forks and **2 up**, plus the forks' rise (0..18 up). Yaw = the lift's, no other offset.
  * Check: the crate's middle is then 16.8 ahead and 8.9 up, in line with its push sphere (0, -12, -15) r 12.
  * **The port puts the crate at the lift's own origin (`ForkliftRecs`), so it stands 10.8 too far back, inside the lift.** Its underside should be 1.4 above the floor.
  * Act 86 (the tip) starts from the same place; the shadow and the fall hits follow it.
* **Reload:** no button. Driver on, crate tipped, **forks fully down again**. Each tick a sphere r 2 at the same node, y set to 0, against
  zone 321 (x -97.8..-77.8, z -126.5..-66.5) → crate back in act 85, fades in over 65 ticks.
  * No wait for the old crate's fade was found: only the forks count. The port waits 140 updates and tests 15 ahead, not 10.8.
  * Raising the empty forks with Circle blocks it until they are down again.
  * Why no crate came back in the user's match is not known: the log does not show whether he reached the zone [G].

### 11.7 How hard act 676 is in HCTP itself (svr-fighter's question)
Read from code and disc data; nothing was measured in a running HCTP.

**Full health [C]:** `CCharHp` (0x1f4180) gives **120 to each of the four parts**, separately (current +0x20..+0x26, maximum
+0x28..+0x2E). There is no fifth, common bar: the overall level is the sum of the four over the sum of the maxima (0x1f4470, 0x1f4500).
* Some modes start lower: rule +0x17 (Slobber Knocker, per re_doors.md) gives everyone but player 0 2/3 (mode 2: player 4 gets 4/3);
  rule +0x0E gives 80 % or 60 % (by `heavy`); rule +0x15 with +0x11 gives 60 %. **Backstage (25 Dec) [C]:** rules 0x10-0x15 have none of them, so 120; **0x16, the 10 minute match, has +0x15 and +0x11 set: 72 a part for all six**. The save's match options (`ConvertOpt2Rule` 0x182050) cannot change these bytes. Rule 0x3C (Slobber Knocker code) has +0x17 = 2.
* The per-player bytes at g_common+0x10E (+0x20 per player) are then added to the current values. `SetCommon` (0x130f68) sets them to 0 before an exhibition match.

**What `AddHp` (0x1f4c90) does with the record [C]:** for each part on its own, never summed or spread:

    d = clamp(attacker's ability byte 0 - victim's ability byte 4 - (victim is CPU controlled ? 4 : 0), -20, 20)
    percent = 100 + sign(d) * tbl_hosei_sd5[|d|]
    loss = value * percent / 100 (cut to a whole number; at least 1 if the value is not 0)

* `tbl_hosei_sd5` (0x418fe0), |d| 0..20: 0 10 20 30 35 40 45 49 53 57 61 64 67 70 73 75 77 79 81 83 85.
* No difficulty setting is read here. Slobber Knocker: x 1.5 for everyone but player 0. A part stops at -100; below 0 it creeps back
  to 0, above 0 this code gives nothing back. No other cap; a record value cannot be stored above 63.
* **In a fall he is both attacker and victim** (`Da(self)`), so d = his own byte 0 - his own byte 4 (- 4 if CPU).
* `Da(self)` returns before `ChkKo` / `ChkGiveup` / `ChkFinish`: the fall itself never knocks out or ends the match.

**Act 676, 31 / 31 / 31 / 31, share of a full part:**

| who | loss per part | share of 120 |
|---|---|---|
| equal bytes, player controlled | **31** | **26 %** |
| equal bytes, CPU controlled | 20 | 17 % |
| the 72 disc roster entries with abilities, player | 17 .. 44, median 31 | 14 .. 37 % |
| the same, CPU | 12 .. 37, median 20 | 10 .. 31 % |

So from full health, at 31 a time, the parts reach 0 on the **fourth** fall.

**For comparison, d = 0** (names from MOVES.PAC, 64-byte entries, act at +40; values from `tblDefAtk`):

| move | act | head / body / arms / legs | hardest part, share |
|---|---|---|---|
| Snap Jab | 3015 | 5 / 5 / 3 / 1 | 4 % |
| Clothesline 1 (standing) | 3003 | 7 / 7 / 2 / 1 | 6 % |
| Scoop Slam 1 | 5014 | 0 / 10 / 0 / 0 | 8 % |
| Suplex 1 | 4972 | 0 / 12 / 0 / 0 | 10 % |
| Stone Cold Stunner 2 | 5021 | 30 / 1 / 0 / 0 | 25 % |
| Rock Bottom | 5160 | 2 / 30 / 0 / 0 | 25 % |
| bike throw | 12089 | 6 / 14 / 0 / 0 | 12 % |
| **fall** | **676** | **31 / 31 / 31 / 31** | **26 %, on all four parts** |

676 has the largest total (124) of all 1907 records; next is 92 (Chokeslam 1, 4300). It is about three scoop slams on the body
and a finisher's worth on every part at once: hard, but about a quarter of full health, not all of it.

**Decision (user, 23 Dec): "follow HCTP's rule, match the original exactly"**, so the fall uses the formula above, not a flat 31.
* The five ability bytes run 2..20 on the disc. By which kind of wrestler scores high, byte 0 is strength, 1 submission, 2 speed,
  3 technique and 4 stamina / endurance [L: read from the roster's values, no label found in code].
* 2011 wrestlers have no such bytes. How 2011's own ratings map onto 2..20 is the port's choice, not something HCTP answers.

---------------------------------------------------------------------------------------------------
## 12. Backstage with 3, 4 and 6 men (svr-fighter's six questions, user_feedback_1223b.md point 1)

All from SLES_520.36 and the disc's data; nothing here was seen in a running game. [C] = read in code or data, [L] = likely,
[G] = not known. Places are HCTP's (x, z), -y up, angle in degrees. **Angle [L, from the tables]:** forward is
(-sin a, -cos a), so -90 faces +x and 0 faces -z. To ours: x' = dx - x, z' = dz - z with the rooms' usual (dx, dz).

### 12.1 Which match types go backstage [C]
A rule record is 64 bytes (0x455ac0 + 64 * rule). Byte +0x0D = backstage allowed (`CGate4` reads it), +0x22 = men. Teams come from
`s_GameTypeTbl` (0x45ac60). Only the HARDCORE menu types have the byte, plus two that are not in that menu:

| rule | type | men | team of slot 0, 1, 2 .. |
|---|---|---|---|
| 0x10 | single | 2 | 0 1 |
| 0x14 | triple threat | **3** | 0 1 2 |
| 0x15 | fatal 4-way | **4** | 0 1 2 3 |
| 0x11 | tornado tag | **4** | 0 1 0 1 |
| 0x12 | tornado 6-man tag | **6** | 0 1 0 1 0 1 |
| 0x13 | triple threat tornado tag | **6** | 0 1 0 1 2 2 |
| 0x16 | time limit | **6** | 0 1 2 3 4 5 |
| 0x3C / 0x53 | backstage-only mode of 3 men (Slobber Knocker code) / a special 2-man rule | 3 / 2 | |

* There is **no 5-man type**. All tag types are tornado: everybody is active, nobody waits.
* The stage pick offers rooms 30-35 for every one of them. 36 is not on the list. No room refuses a man count. Times Square (33) only once unlocked: 12.1b.

### 12.1b Where a match can start, and where the doors then lead (coordinator's question, 24 Dec)
Read in the menu, gate and set-up code; not seen in a running game. Exhibition menu only, unless said.

**The pick** (`CStageSelectFrame` 0x2cb200, made by `ArenaSelectNext` 0x1322e0) [C]
* Three pages: 6 normal arenas (stages 0, 1, 4, 5, 8, 9), 14 PPV arenas, **6 backstage places = rooms 30, 31, 32, 33, 34, 35**
  (`s_convBackStageNo` 0x469620).
* **Room 33, Times Square, is hidden until hide item 11 is unlocked** (`SetHiddenItem` 0x2cba60, `IsArenaOpen` 0x3060b0): the same item
  that opens gate 209. The other five are open from the start.
* The random pick can land on a backstage place too; it skips locked ones.
* Names as the menu shows them (`g_StringList` 0x40dc70, ids 0x128-0x12D, English) [C]: 30 "Arena Back Entrance", 31 "Parking Lot",
  32 "Training Room", 33 "Times Square", 34 "Outside Arena A", 35 "Outside Arena B".

**For which match types** (`s_GameTypeTbl` 0x45ac60, byte +0x1e: 0 = all pages, 1 = arenas only, 2 = backstage only) [C]

| types | pages | place under the cursor at first |
|---|---|---|
| the seven HARDCORE types, rules 0x10-0x16 (single, tornado tag, 6-man tag, 2-2-2, triple threat, fatal 4-way, time limit) | all: any arena or any of the six places | 30 |
| 0x3C, Slobber Knocker | backstage only | none: always starts in 35, whatever is picked (12.1c) |
| 0x28 | all pages, but its rule has no backstage byte (+0x0D = 0), so no gate works. What this type is was not read [G] | arena 0 |
| nearly all others | arenas only; a few have one fixed stage | |

**Do the doors work from any start?** Yes, in the seven hardcore types [C]. `CGate4::Action` asks the rule byte, never the start place.
Where two of them lead does depend on it: `SetCommon` (0x131200-0x131254) also stores a "start arena" (`CommonStartStage`, g_common+0x201):

| match started in | stored start arena | gate 206 (31, the road out) | gate 201 (30, the ramp up) |
|---|---|---|---|
| room 35, Fountain Square | **0x17** | **room 35** | arena 0x17 |
| room 30, 31, 32, 33 or 34 | **0** | room 34 | arena 0 |
| arena 0x16 or 0x17 | itself | room 35 | that arena |
| any other arena | itself | room 34 | that arena |

* So a match is in one of two worlds for good: **Fountain Square world: 30, 31, 32, 35. New York world: 30, 31, 32, 34, and 33 when
  item 11 is unlocked.** From a start in 35 nobody gets to 34 or 33; from a start in 30-34 nobody gets to 35.
* 33's own gate 210 is not locked: a match started there can always leave to 34, and come back since the item is then unlocked anyway.
* Every room has a way back, so all rooms of one world can be reached from any start in it.
* A gate needs 300 updates after the room is loaded (re_doors 1.1); that holds for the first room too.
* **Slobber Knocker differs** (rule +0x17 = 2): gates work only when men 1-4 are all beaten, and only one way:
  35 -> 33 -> 34 -> 31 -> 30 -> 32. There it does cross from 35 to 33 (`CMoveStage` 0x22ec24).

**Room 36** [C for menus and gates]
* Not in the six, not in the random pick, and no gate leads to it (`g_stg_audi_list` 0x419fb0 has 30-35 for gates 200-211).
* The season's walk-around menu offers 30, 31, 32 and two more stages, 40 and 43 (`CreateCommandStageSel` 0x363ee0); not 36.
* The computer's stage lookup stops at 35 (`ComGetNowStage` 0x2be320 gives 0 for 36), so it has no room data of its own there.
* The code does know the room: the tower (0x26d3c0) and `CStage` (0x2214e8) test for 0x24.
* The name right after the six, id 0x12E "England Plaza B", is in no stage list; another entry reads "ENGLAND PLAZA  B(TEST)". Probably
  room 36's name, a place that was cut or only for testing [L: by its position; nothing in the code ties the name to 0x24].
* **Not sure [G]:** stages can also come from the season scripts (`nvGameArena` 0x257c60, `nvGameStart`), event data (`UploadEvent`
  0x22424c) and the title demo (`demo_stg`). Those were not decoded, so a story scene or match there cannot be ruled out.
  A player cannot choose it, that much is certain.
* **A name to watch:** several notes call 36 "dry". By the floor data (re_hctp_rules 2.5) 36 is the one with the water a man wades in
  and without lion plinths; 35 is the one with a plain floor. Same room number either way.

### 12.1c Slobber Knocker "ANYWHERE" (rule 0x3C), HCTP's backstage one (core's question, 24 Dec)
Read from the code and data, not seen in a running game. The menu has three: TIME LIMIT (0x3A) and NO LIMIT (0x3B) in arenas (rule byte
+0x17 = 1) and **ANYWHERE** (0x3C, +0x17 = 2). Only the last is described here.

**Course** [C]
* The player picks only his man. **The start room is always 35**, whatever was picked (`CGameSetupSD5_0` 0x1faf4c), the computer's level
  always 0, the lowest (0x1faf58).
* Six rooms in one order: **35, 33, 34, 31, 30, 32** (`slobber_stage` 0-5). **Four men in each, 24 in all**, fixed by room
  (`tblAnySlobberChar` 0x465280, roster id x 100). A fifth stands in when the player himself is one of the four:

| room | men 1, 2, 3, 4 | stand-in |
|---|---|---|
| 35 | 83, 29, 25, 10 | 39 |
| 33 | 4, 6, 45, 47 | 19 |
| 34 | 23, 12, 64, 26 | 28 |
| 31 | 7, 8, 0, 1 | 66 |
| 30 | 56, 9, 5, 3 | 85 |
| 32 | 22, 44, 2, 21 | 30 |

  Names, from a list on the disc (`MOVES.PAC` 0x5b8d; its 13 names that the record tables also give agree) [C]: 0 The Rock,
  1 Steve Austin, 2 Triple H, 3 Undertaker, 4 Rob Van Dam, 5 Kurt Angle, 6 Chris Jericho, 7 Kane, 8 Booker T, 9 Chris Benoit, 10 Edge,
  12 Matt Hardy, 19 Scott Steiner, 21 Vince McMahon, 22 Eric Bischoff, 23 Rey Mysterio, 25 Test, 26 Big Show, 28 Tajiri, 29 Rikishi,
  30 Ric Flair, 39 John Cena, 44 Brock Lesnar, 45 Shawn Michaels, 47 Goldberg, 56 Eddie Guerrero, 64 A-Train, 66 Kevin Nash, 83 Rhyno,
  85 Ultimo Dragon.
* **When the next one comes** (`AnySlobberWait::Action` 0x22fc00): man 1 at once when the loading is over; man 2, 3, 4 **90 updates after
  the man before him is beaten**. Until then he is hidden and out of play. So it is one against one all the time.
* **Where:** man 1 stands **20 in front of the player, facing him** (turned by 180 degrees), in his stance. Men 2-4 at fixed places
  (`tblAnySlobberPos` 0x466260: x, y, z, angle in radians), running in (below), seen through a fixed camera
  (`tblAnySlobberPosCam` 0x466380) that is made as he appears:

| room | man 2: place, angle; camera | man 3 | man 4 |
|---|---|---|---|
| 35 | (-60,0,-75) -45; (10,-25,-145) | (60,0,-75) 45; (-10,-25,-145) | (-20,0,-227) 180; (-20,-25,-152) |
| 33 | (62,0,180) 0; (62,-25,105) | (-20,0,34) -135; (4,-25,-11) | (-25,0,34) 180; (25,-25,59) |
| 34 | (192,-2,65) 90; (257,-35,-20) | (10,-2,101) -90; (95,-25,86) | (90,-2,135) 0; (90,-25,65) |
| 31 | (66,0,35) 0; (51,-25,-35) | (60,0,-108) 180; (10,-25,-8) | (-68,0,-16) -90; (2,-30,4) |
| 30 | (70,-31,85) 90; (40,-56,30) | (-75,-31,100) -90; (-75,-56,25) | (70,-31,85) 90; (40,-56,30) |
| 32 | (-80,0,23) 0; (-80,-25,-47) | (30,0,30) 0; (30,-25,30) | (-83,0,-20) -135; (-43,-25,-60) |

  The rows go by `slobber_stage`, not by room number; that they belong to these rooms follows from the order above.
* **Between rooms:** a gate works only when all four are beaten and only to the next room (12.1b), and it still waits its 300 updates.
  The loading takes the four beaten men out and brings the next four (`MakeGameLoad_CharSlobber` 0x230090).
* **What goes through a gate with the player** [C]: his object is never made anew (`Rear` 0x2301e0 only places him, starts his stance and
  sets +0x172 and the gravity), and nothing in the gate code writes health, limb damage or the special meter. So **all three carry over**.
  This holds for every match type. **What he holds does not:** held weapons are hidden at the press and `Front` 0x230120 deletes all
  weapons with the old room. (Ours lets weapons travel: the user's wish.)
* **The running in** (men 2-4) [C]: act 54 is 2 frames long and starts act 50, the ordinary **run**. He runs the way he is turned, which
  leads into the room. A counter (+0x254) is set to **40** as he appears; while it runs his buttons and stick are zeroed
  (`TransactionPre` 0x1e6cd8-0x1e6dd0). At 0 he is put in his stance, **whatever act he is in**, a down too. From then on he can act.
  Man 1 has the same 40 updates without buttons, but stands in his stance.
  He is in play and drawn from the first update, and nothing that tests a hit reads the counter, so he **can be hit at once** [L: by
  searching for its readers, not by following a hit].
* **The camera** [C]: type 2 of `CFixCamera`. It is made with one place, looks at what is happening from there [L] and deletes itself
  after **61 updates** (0x208424-0x208450), whether he is still running or not. It lasts 21 updates into his stance.
  **Neither the player nor the clock stands still:** the pad stop is written only by the gate and the game's start and end, the
  clock stop only by the gate and the referee. The player can move and strike throughout.

**End** [C] (`CRef::Miteru` 0x1f9130-0x1f9450)
* **Lost:** the player is beaten, in any room. **Won:** man 4 is beaten in room 32. Nothing else ends it; there is no time limit.
* A beaten man stays down (no getting up: 0x1e9fe4, 0x1ea110).

**Shown** [C unless marked]
* The match clock counts up; it is the result: a won match's time (updates / 3600 = minutes) goes into a table of the ten best
  (`ReNewRank` 0x39a6b8, `TimeRenew`), which stores the wrestler's name and number; the default table runs from 9:30 to 11:45.
  Then `SloberEndSequence` (0x39ac80, 0x39ae10): a time among the ten asks for the player's own name first (`NameEntryFrame` 0x2af310: up to 21
  characters, four sets of them changed with L / R, not empty and not blanks only), stored at +22, and the table follows. A time outside the ten
  and a lost match get no entry and show the table alone [L for the lost one: the rank is 0xff, that its sequence starts was not followed].
* **No count of beaten men** was found for this mode: `slobber_cnt` is used only by the arena kinds. A notice comes for each fall as in
  other matches of several men (`DispIronResult`), and a result picture at the end (animation 11 [L]). Their looks were not read.

**Numbers** [C]
* Health at the start: men 1-3 **x 2/3**, man 4 **x 4/3**, the player as always (0x1f41dc). Damage taken by everyone but the player **x 1.5**.
* The special-move meter fills with **x 2.5** in place of the speed table, for everyone (0x1e5cac).
* The finishing test (17.18) gets **+1** on its number of hits (0x1f4784).
* **The count is faster:** (t + 60) / 70 in place of (t + 80) / 90, so one, two, three at updates 10, 80, 150 in place of 10, 100, 190
  (0x1f98b4). The same in all three kinds.
* "The turning at the start" (12.3) does not matter here: at the start and after a door nobody but the player is there, and man 1 is
  put in front of him already turned.

### 12.2 Start places [C] (`SetGameStartPos` 0x1fc900)
**Rooms 30, 31, 35, 36** use one common layout, chosen by the highest **team** number, added to the room's centre:
30 (0,0), 31 (0,0), 35 (0,-126), 36 (0,-126).

| sides | team | 1st man | 2nd man | 3rd man |
|---|---|---|---|---|
| 2 | 0 | (-15,0) -90 | (-20,10) -90 | (-20,-10) -90 |
| 2 | 1 | (15,0) 90 | (20,10) 90 | (20,-10) 90 |
| 3 | 0 | (-18,19) -45 | (-19,18) -45 | |
| 3 | 1 | (18,19) 45 | (19,18) 45 | |
| 3 | 2 | (-18,-19) -135 | (-19,-18) -135 | |
| 4 | 0 / 1 / 2 / 3 | (-20,20) -45 / (20,20) 45 / (-20,-20) -135 / (20,-20) 135 | | |
| 6 | 0-3 | as with 4 sides | | |
| 6 | 4, 5 | **zeros: both on the room's centre, angle 0** | | |

* "nth man" counts within his team in slot order. With 3 sides, partners start 1.4 apart, i.e. inside each other.
* **Rooms 32, 33, 34** ignore teams and use six places of their own, by slot:

| slot | 32 | 33 | 34 |
|---|---|---|---|
| 0 | (-9,4.5) -107 | (-80,140) -74 | (50,90) -74 |
| 1 | (-2.6,22.5) 74 | (-50,140) 74 | (80,90) 74 |
| 2 | (9,4.5) -141 | (-80,120) -88 | (50,70) -88 |
| 3 | (15.3,22.5) 0 | (-50,120) 88 | (80,70) 88 |
| 4 | (27,4.5) 96 | (-80,100) -120 | (50,50) -120 |
| 5 | (33,22.5) 72 | (-50,100) 120 | (80,50) 120 |

* Height: the floor under the point.
* A story match can replace any man's place, angle and act (g_common +0x114 + 0x20 * slot).
* **Fewer places than men:** no check. Time limit in rooms 30, 31, 35, 36 puts slots 4 and 5 on one point; nothing in this function
  separates them. The ordinary body push presumably does [L].
* First target (`SetStartTarget`): the first man in slot order who is on another team.

### 12.3 Doors with more than two men [C] (`CMoveStage` 0x22ec00.., `Rear` 0x2301e0; the rest is in re_doors.md)
* The first man in slot order who is on a gate with the button pressed takes it. **Everybody travels, whatever the count.** Nobody is
  left behind, nobody follows later, teams play no part.
* When it starts, every other man is put into act 0 at once, undrawn and frozen, whatever he was doing (down, held, holding, high up).
  **The door scene shows the leaver only.** Pairs are broken by this.
* In the new room each man is placed by his **slot number**. The leaver gets no special place. All stand (`JumpFight`).
* Then targets are set in slot pairs (0-1, 2-3, 4-5). If the partner slot is empty the next man is taken: with 3 men, slot 2 gets
  slot 0. After that slots 0-6 are **turned to face their target**, unless rule +0x17 is set (rule 0x3C only).
  * Teams are not checked: in the triple threat tornado tag, slots 4 and 5 are partners and arrive facing each other.
  * **This corrects re_doors.md §1.2 and its table**, which say they face the doorway: that rotation is written first, then replaced.

### 12.4 Arrival places
Offsets from the entry marker, in its own frame (+z = out through the doorway), the same for every room [C]:
slot 0 (-9,-25), 1 (9,-25), 2 (-9,-41), 3 (9,-41), 4 (-12,-33), 5 (12,-33), 6 (0,-33), 7 (14,-43). Turned into the rooms
[computed by me from the markers; the turn is the one re_doors.md uses]:

| room, marker | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| 30, 201 (y 0) | (63,4.5) | (63,-13.5) | (47,4.5) | (47,-13.5) | (55,7.5) | (55,-16.5) |
| 30, 202 (y -30) | (50.2,82.2) | (62.9,69.4) | (38.9,70.9) | (51.6,58.1) | (42.4,78.6) | (59.4,61.7) |
| 30, 204 (y -30) | (-84,81.5) | (-66,81.5) | (-84,65.5) | (-66,65.5) | (-87,73.5) | (-63,73.5) |
| 31, 205 (y 0) | (-64.7,-38) | (-52,-25.3) | (-53.4,-49.3) | (-40.7,-36.6) | (-61.2,-45.8) | (-44.2,-28.8) |
| 31, 206 (y 0) | (62.7,-76) | (50,-88.7) | (51.4,-64.6) | (38.6,-77.4) | (59.2,-68.2) | (42.2,-85.2) |
| 32, 203 (y 0) | (17,5) | (35,5) | (17,-11) | (35,-11) | (14,-3) | (38,-3) |
| 33, 210 (y 0) | (41,49) | (41,31) | (25,49) | (25,31) | (33,52) | (33,28) |
| 34, 207 (y -1.6) | (147,110) | (165,110) | (147,94) | (165,94) | (144,102) | (168,102) |
| 34, 209 (y -1.6) | (165,99) | (165,81) | (149,99) | (149,81) | (157,102) | (157,78) |
| 35, 208 (y 0) | (9,-200) | (-9,-200) | (9,-184) | (-9,-184) | (12,-192) | (-12,-192) |

y is the marker's (10 further up when it is above 40, which none here is). HCTP makes no wall or object test on these places. I did not
check them against the rooms' collision either.

### 12.5 Targets and doors, 3+ men
**The basic step** (`UpdateTarget` 0x1bb610) [C]: next slot in order, wrapping; skips empty slots, himself, inactive men and status 5. A man
of status 4 is skipped unless he is status 4 himself.

**Player** (`TransactionPre` 0x1e6700..) [C, a few lines not followed to the end]:
* automatic setting: in a pair act the target is the pair partner; otherwise the man in a fan in the stick's direction;
* manual setting: R1 pressed = next man, held for more than 10 ticks = the nearest man.

**CPU** [C]. Which command does what (**the weights and when they are asked: §17.27**; the ones that stood here came from a list that is not used backstage):

| command | new target |
|---|---|
| ResetTarget3 | nearest fighting enemy other than the present one, within 200; else the one with the lowest +0x280 |
| ResetTarget4 | a random one of the enemies within 70 whom nobody targets; else as 3 |
| ResetTarget5 | an enemy whom nobody targets; else as 3 |
| ResetTarget6 | an enemy who is grappling, then one dragging, then one already targeted and near, then the nearest |
| ResetTarget7 | as 4, but first a man without "the right" (a tag term, no use in hardcore) |
| ResetTarget8 | nearest enemy who is up and has "the right" |
| TargetChangeNearKenri | time limit: the title holder; else an enemy who is pinning; else the nearest with "the right" |

* The states and the order of the lists: §17.27.
* **Doors:** as §4.3 / §8.3. No CPU command aims at a door with any man count. He goes when somebody goes.

### 12.6 The camera [C]
* It frames **every** man who exists, is active and drawn, and is not status 5 (`IsReflected`). All count the same, the player too. There is no
  distance at which somebody is dropped.
* Start view: target = the mean of all men, eye (0,-40,-70) from it, pitch **-22.5**. This is because every hardcore rule has byte +0x11 = 1, so
  it holds for 2 men too. This **corrects** the "-11.25 for 1-on-1" reading in re_camera.md §2.2 for the backstage types.
* Heading: the men's x values are averaged by halving as it goes, so with 3 or more the later slots weigh more. Still at most 9.2 degrees.
* The move cameras (`IsWazaCameraOK`) are off with 6 or more men, so probably the rooms' fixed shots as well [L].

### 12.7 Limits and shared objects
* 8 wrestler slots, 72 weapon / object slots [C]. No per-room man limit and no extra objects for more men [C: none found].
* `SetCommon` tells the model choice whether there are fewer than 5 men, probably for lighter models with 5 or more [L].
* **An object serves one man or one pair at a time** [C for the ones read]. The hit tests go through the slots 0..7 and return the **first** man
  inside, not the nearest:
  * attack objects (`GmAttackBase::CheckAttack`): after one hit the object ignores everyone for **60** ticks. A second man touching it
    in that time gets nothing;
  * toilet 405: while it holds its man (+0x74) the 60 is renewed every tick and nobody else is tested;
  * the shutting object (`CGmShutObject`) and the wall-throw object (`CGmThrowObjectNear`) test for a man only while their busy byte
    (+0x74 / +0x6C) is 0;
  * a pair that comes to a busy object gets no reaction from it. There is no queue. What then stops them is the ordinary collision.
* Not checked one by one: the other objects of §8.4 / §10 [G].

### 12.8 Where HCTP has no data
1. Start places for the 5th and 6th man when all six are separate sides (time limit) in rooms 30, 31, 35 and 36.
2. Any 5-man backstage match.
3. Start places made for rooms 30, 31, 35 and 36: they only have the common layout.
4. Arrival places made for one room: only the common offsets, with no wall test.
5. CPU behaviour made for 3, 4 or 6 men backstage, and any door use by the CPU.

## 13. Weapons with their own animations (weapons chat's seven questions, 23 Dec point 4)

Read from the code and the motion data of the disc; **nothing here was seen running**. [C] = read there, [L] = likely,
[G] = not known. Type = weapon type (+0x1E0, column 2 of PROP); number = weapon number (+0x30, model / 10).
Data frame f = tick 2f (60 ticks a second). -y is up, -z is forward. Tracks: in a strike, 0 = man, 1 = weapon; in a
**paired** act, 0 = attacker, 1 = victim, 2 = weapon. The sub (+0xA8) of a weapon act is the weapon type.

### 13.0 The short answer for the TV (type 15) and the blue chair (type 3)

| | TV and box, type 15 | Blue chair, type 3 |
|---|---|---|
| Pick up | 15080, 8 frames | 15080, 14 frames |
| Stand / walk | 15020 / 15030-15060 | same |
| Cross, no stick or left / right | always **15120** (25 f) | no stick 15120 (27 f), left / right **15140** (30 f) |
| Cross, stick up side | 15250, on a hit → **15251** (paired) | same |
| Cross, stick down side | 15250, on a hit → **15252** (paired) | same |
| Cross over a lying man | 15150 (38 f) | 15150 (29 f) |
| Run | Triangle, 15070 | same |
| Cross while running | 15110 (46 f) | 15110 (37 f), or 15115 (see 13.1) |
| Circle / Circle while running | throw 15090 / 15100 | same |
| Square | lets go of it | same |
| Plain strike that turns into a paired act | **never** | 15120 → 15121, 15110 → 15111, 15140 → 15141 |
| After 15251 | man empty-handed, the TV flies off (15160) | man keeps the chair |
| After 15252 | the same as 15251 | man empty-handed, the chair lies there |
| Hand | right hand, except throws and paired acts | right hand when carried; the man's root in most swings |
| Set up, stand on, lean in a corner | no | no (15010 standing exists for type 3, no act of the man uses it here) [L] |
| Breaks | never | never; the arena chair (number 4) bends |

### 13.1 The acts and what starts them (question 1)

**Man, standing or walking with a weapon: `CaseWeaponFight` 0x1f3a30 [C]**, in this order of buttons:

| Button | Result |
|---|---|
| Triangle | 15070 run; direction = stick, else his facing; 8-tick turn |
| Square | in the arena, near a usable corner with the stick towards it and a 15520 record for the type: 15520. Type 6 or number 5 (table): 1608 set-up. **Everything else: lets go** (`JumpFight(man, 1)`); the weapon loses its holder and drops through 15160 [L] |
| Circle | 15090 throw; direction = stick, without stick towards his target (+0x3FC) |
| Cross | see below |
| none | 15020 stand; with stick **15030 forward, 15040 back, 15050 to his left, 15060 to his right**, measured against the direction to his target (+0x3FC), not his facing. **Corrected 25 Dec**: the first text had both pairs swapped. [C] `weapon_walk_act` 0x418f10 = 15030, 15060, 15040, 15050; index = (step direction - target direction, rounded to quarter turns), read at 0x1f4004-0x1f40ac; both angles are atan2(-z, x) - 90 degrees, so 0 = towards the target and 1 (15060) = a step to -x when the target is at -z; y is down, so that is his right (his left hip is at +x in the rest pose). hctp-weapons measured the same on the clips of types 15 and 3 (re_weapons.md 4.1p). **Type 4, the cart:** 15040 is clearly backwards and 15070 forwards, but 15030 does not measure clearly either way, and 15050 / 15060 measure opposite to type 15's. The code makes no exception for the cart: pushed forwards it plays 15030 [C], whatever the clip looks like [picture open] |

**Turning while he carries a weapon (25 Dec) [C, not seen running]:** one place turns a man to his target, `CLookTargetChar_Real::ActionLink` 0x1dbad0: each update his yaw goes
towards the direction to his target (+0x3FC) by at most a fixed step, by the shorter way, and stops exactly on it (`objRadian::Destination`). No easing, no dead zone. It works only while
state bit 29 (+0x18B bit 5) is on, bit 18 is off and he has a target. The stick never turns him in these acts, only moves him and picks the act.

| Act | Turns? | Step an update |
|---|---|---|
| 15020 stand | **no**: every new act clears the bit (`ExAction` 0x1bfcdc), 15020 has none of its own and nothing sets it there. He keeps the yaw he had | 0 |
| 15030-15060 walk | yes, all four: `CaseWeaponFight` sets the bit each update (0x1f3abc) | **9.0 degrees** (0.15708, 0x464dd0) |
| 15120, 15130, 15140, 15150 | yes, ticks 0-7 only (`TransactionPre` 0x1e6498-0x1e6524) | **21 degrees** (0.36652, 0x464dc8) |
| 15110, 15115 | no | 0 |
| 15070 run | no; a run's start turns to its direction over 8 updates (`CMuku`: 180 / 8 = 22.5 at most each) | |

50 updates a second, so 450 degrees a second while walking. No exception for the cart or any other weapon.

**Cross [C]:** `MakeNageType` gives +0x278 from the pad sector (§10): 0 none, 1 = down / down-left, 2 = left / up-left,
3 = up / up-right, 4 = right / down-right.
1. Lying target (`DownKougekiOK`: target down or sitting in a corner, same area, distance < 25, height difference < 8)
   → **15150**, whatever the stick does.
2. +0x278 = 1 or 3 → **15250**. The value 3 is then set to 0, 1 stays; that picks the paired act on a hit: **3 (up) → 15251,
   1 (down) → 15252**. Exception: locker door (number 55), where 1 / 3 become 0 / 2 first, so it never does 15250.
3. Otherwise the strike: types 2, 3, 6: none → 15120, 2 / 4 (left / right) → 15140. All other types → 15120. Number 5 with
   stick → 15130. For types 2, 3 and 6 the code also computes 15130, for up / down, but rule 2 takes those directions first.
4. Number 13 (extinguisher) has no strike here; it sprays.

So type 11, 13 and 16 have 15130 / 15140 records in the data that this code never asks for.

**Man running with a weapon: `CaseWeaponDash` 0x1ecf70 [C]:** Cross → 15110 (15115 instead for type 3 when the man's running
move is 1770); Circle → 15100; Triangle, or a wall met nearly head-on, → 15020 (17.35; this said "or the target reached" too: there is no such test in it); at the ring edge 15190 out, 15180 in.

**All acts.** "Types" = which types have a record on the disc.

| Act | Whose | What | Types |
|---|---|---|---|
| 15000 | weapon | lies on the floor | all |
| 15010 | weapon | stands | 1, 3, 6, 7, 11 |
| 15020 | man + weapon | stand holding it. Sub2 200-217 exist for type 1 only: idle gestures [L] | all |
| 15030 / 15040 / 15050 / 15060 | man + weapon | walk forward / back / to his left / to his right (corrected 25 Dec) | all |
| 15070 | man + weapon | run | all |
| 15080 | man + weapon | pick up. If the weapon is more than 9 above him: straight to 15020 | all |
| 15090 / 15100 | man + weapon | throw standing / running | all |
| 15110 | man + weapon | running strike | all |
| 15111 | paired | 15110 has hit | 3, 16 |
| 15115 / 15116 | man + weapon / paired | second running strike / has hit | 3 |
| 15120 | man + weapon | strike | all but 13 |
| 15121 | paired | 15120 has hit | 3, 16 |
| 15122 | - | record for type 0 only; nothing found that starts it | 0 |
| 15130 / 15131 | man + weapon / paired | strike / has hit | 2, 3, 6, 11, 16 / 3, 16 |
| 15140 / 15141 | man + weapon / paired | strike / has hit | 2, 3, 6, 16 / 3, 16 |
| 15150 | man + weapon | on a lying man | all |
| 15160 | weapon | in the air | all |
| 15170 | weapon | landed (19 frames), then 15000 | all |
| 15180 / 15190 | man + weapon | roll into / out of the ring. **15180 is also the climb onto a 0xFE front with the weapon in his hands** (room 31 only: its cars and its box; 17.35). 15190: arena only | all but 4 |
| 15250 | man + weapon | strike with the stick up / down | 0-6, 11, 13-16 |
| 15251 / 15252 | paired | 15250 has hit | 0-4, 6, 11, 15, 16 |
| 15260 | - | start not found [G] | 3, 14 |
| 15261 | paired | special move with a weapon in the hand, from `Chk_SmackDown` 0x1e4740 (special button, target within 20 and dazed [L], types 3 and 14 only). Type 14 always 15261; type 3 takes the act from the man's move table | 3, 14 |
| 15270 / 71, 15280 / 81 | paired | other special moves of type 3, by the move table [L] | 3 |
| 15330 / 15331 | man + weapon | 2-3 frames, then 15020; start not found [G] | 0-5, 13, 16 / 4, 11, 15 |
| 15430 | man + weapon | start not found [G]; also counted by the defence code | not 4, 11 |
| 15470 | man + weapon | 6 frames, then 15020; start not found [G] | all |
| 15471 | man + weapon | takes a weapon from the ring apron | 1, 2, 3, 6, 11 |
| 15472 / 15475 | - | type 4 only / type 1 only; start not found [G] | |
| 15476 | man + weapon | **catches** a thrown weapon (see 13.5) | 0-4, 6, 11, 13-16 |
| 15490 | paired | the target **takes the weapon away** (reversal) | 0-4, 6, 11, 13, 15, 16 |
| 15500-15502 | man + weapon | hit while he stands holding it (act 15020 only, not by a thrown weapon, §13.4): three random variants, then 15020. He keeps the weapon | 0-4, 6, 11, 13, 15, 16 |

**15490 [C]:** from 15110, 15115, 15120, 15130, 15140 and 15250 when the target's reversal succeeds (heights ok, not on the
apron). Track 0 is the old holder and ends in the plain fighting stance; track 1 is the reverser and ends in 15020 **with the
weapon**. For type 15: 55 frames for the old holder, 45 for the reverser and the weapon.

**Pick-up (`GetWeapon`) [C]:** the weapon must be lying or standing (15000, 15010, 15300), in the same area, not type 12 / 99,
and nearer than its own reach (+0x2E0). Details (25 Dec):
* **Reach = the weapon's bounding radius + 6.5, at least 15** (`CWeaponReflect` 0x20e638-0x20e660, once as the weapon is made). The radius is half the
  longest side of the box round the spheres of its line in M.PAC WPON/PROP (set 0), so it goes by model number, not by class or 3D model.
  **15.0**: 3, 4, 7, 8, 9, 10, 12, 13, 52, 53 (TV), 56 (box), 57 (drum), 102, 148. **15.5: 55 (locker door)**, and the table 5. 21: 35 (motorbike). 18.25: 11 (ladder).
  The 15.0 that `GetWeapon(CChar*)` hands on is never read: there is no cap above.
* The distance is **flat** (x, z), from the man's root bone (+0xF0: hips, not the object's own place) to the weapon's place (+0xE0).
* It takes the **nearest** weapon first and tests the reach of that one only.
* **Only with the stick let go** (`CaseFight` 0x1f20ac: +0x3B0 = -1), new press of bit 0x80 [Square, L]. Nearest all round him, no direction asked; he turns to it
  by himself (0x1f281c). With the stick held the button picks up nothing but a ladder that lies there (0x1f34b4).
* Height: at most 2 below him and less than 3 above (0x1e4b94-0x1e4bcc with 0x1f20c0; 6 in room 35).

### 13.2 Timing: hit windows and when the act ends [C]

Weapon spheres are live from "on" to "off" (data frames; ticks = × 2). All "end" frames lead to 15020 with the same type.

| Act | Type 15 on-off / length | Type 3 | Type 0 | Type 2 | Type 11 | Type 16 |
|---|---|---|---|---|---|---|
| 15110 | 9-31 / 46 | 8-13 / 37 | 8-31 / 46 | 4-13 / 26 | 7-14 / 43 | 8-13 / 37 |
| 15120 | 7-12 / 25 | 11-14 / 27 | 7-12 / 25 | 8-13 / 23 | 8-14 / 32 | 11-14 / 27 |
| 15130 | - | 13-19 / 35 | - | 8-11 / 22 | 8-14 / 32 | 12-15 / 30 |
| 15140 | - | 12-15 / 30 | - | 10-13 / 26 | - | 12-15 / 30 |
| 15150 | 15-19 / 38 | 12-18 / 29 | 15-19 / 38 | 9-17 / 33 | 17-28 / 40 | 12-18 / 29 |
| 15250 | 7-12 / 25 | 11-14 / 27 | 7-12 / 25 | 8-13 / 23 | 8-14 / 32 | 11-14 / 27 |

Type 13 has no weapon spheres: in 15110 the man's own body hits (f 11-14). Type 15 swing sound: 15120 f 6, 15110 f 8, 15150 f 14.

**Paired acts**, length and the frame where the damage is given:

| Act | Attacker (track 0) | Victim (track 1) | Weapon (track 2) |
|---|---|---|---|
| 15251 type 15 | 75, damage f 51, ends **without weapon** | 120, then act 0 | 67, then 15160: flies off |
| 15252 type 15 | the same numbers as 15251 | | |
| 15251 type 3 | 75, damage f 51, ends holding the chair | 120, then act 0 | 75, stays with him |
| 15252 type 3 | 77, damage f 45, ends without weapon | 90, then act 0 | 75, then 15000: lies there |
| 15251 / 52 type 0 | 119, damage f 77, ends without weapon | 112 | 118, then 15000 |
| 15121 type 3 | 27, damage f 1, ends holding it | 42, then act 446 | 27 |
| 15111 type 3 | 27, damage f 0, ends holding it | 43, then act 0 | 27 |

Type 16 has the numbers of type 3, except 15121: damage f 0 and the victim ends in act 0.

### 13.3 Where the type decides (question 2)

* **15120 → 15121 and the like (`DoukiWazaWeapon` 0x1cef20) [C]:** a hit with 15110, 15115, 15120, 15130 or 15140 becomes act + 1
  only if that act **has a record for the type** (so: types 3 and 16), both are in the same area, heights are ok, the victim
  faces the attacker within ± 67.5°, is neither airborne nor down, and the attacker is not behind him. Otherwise a normal hit.
* **15250 → 15251 / 15252 [C]:** same function, for every type with a record. If its conditions fail, 15250 is a normal hit.
* Type 15 **can** strike, strike running, do 15250, hit a lying man, be thrown, be let go, be caught, be taken away. It
  **cannot** do 15130 / 15140, turn a plain strike into a paired act, be set up, stand or be put in a corner: no records [C].
  Nothing was found that lets a man stand on it [L].
* Types 0 and 15 are close: the same lengths and hit windows (13.2), and the same first weapon keys in 15090, 15150 and 15476;
  in 15020, 15080, 15110, 15120 and 15250 the weapon sits differently in the hand [C].

### 13.4 Damage and reaction (question 3)

**The record (`tblDefAtk` 0x413450, by act) [C]:** 15110, 15115, 15120, 15130, 15140, 15150, 15160, 15250 and 15251 all have the
**same** one: power 6, total 14, head / body / arms / legs 4 each, reaction level 1. 15121: head 16, body 4, total 20.
15261, 15271, 15281: head 20, total 20. 15111, 15116, 15131, 15141, 15252, 15490: no record of their own, so the record of the
strike before them stays in force.

**Then `CCharExSetAtk::ActionLink` 0x1d7a00 scales by the weapon NUMBER, not the type [C].** Each value = min(31, int(value × 3 × f)),
and power + 10:

| f | Weapon number | Each body part | Total |
|---|---|---|---|
| 0.5 | 8 lid, 9 can, 10 cart, 55 locker door, 56 box | 6 | 21 |
| 1 | everything else: 53 TV, 4 chair, 57 barrel, 7 bat, 148 pipe, 12 display, 52 wheel, 3 can, 149 plate, 13 extinguisher, 5 table | 12 | 31 (cap) |
| 1.5 | 33, 35 | 18 | 31 |
| 2 | 14 belt, 102 hammer | 24 | 31 |

So per swing: type 15 = TV 12, **box only 6**; type 3 chair 12; type 0 barrel and can (3) 12, can (9) 6; type 2 display 12;
type 11 locker door 6; type 13 extinguisher 12; type 16 wheel 12. The same for every swing except 15121. After that the
strength / defence scaling of §8.5.

**Only the struck body part loses it, not all four (25 Dec) [C].** Every strike, with or without a weapon, ends in `SetDamage(hitter, victim,
tbl_parts[result byte 2])` (0x1d04fc, 0x1d05bc, 0x1d08c4, 0x1d0960); byte 2 is the number of the victim's own hit sphere (`Collison` 0x142008,
passed on unchanged for a weapon in the hand, 0x20f258) and `AddHp` skips the parts outside that mask. Spheres: 0 head, 1-2 body, 3-8 arms,
9-14 legs. The first pair that touches counts, his spheres tried in that order for each sphere of the weapon, so the head goes before the rest.
All four lose together only through the damage key of a paired motion (`Da` 0x1c5438, mask 0xFF): 15121 and the grapple moves.

**Reaction of a standing victim (`GetYarareAction` 0x1ca9d0) for level 1 [C]:**

| Attacker is | Victim's act |
|---|---|
| in front of him (± 45°) | **330** (head hit: 410 or 411 by part; if he was already in 360, 360 again) |
| at his side | 390 or 391 |
| behind him | 380 |
| any side, when the hit takes his last strength | 360 |

Running from the front (acts 50 / 51, or the motion's own running bit; **not 15070**): 350 or 420. In 15251 / 15252 / 15121 / 15111
the victim's act is track 1.

**A victim who holds a weapon himself (25 Dec) [C, all read in `CCharAtari::Ateta`; not seen running]:** `GetYarareAction` knows nothing of it. The test
stands after it and overrides its answer: 0x1d04c4 `WeaponFight(victim)` = **his act is exactly 15020** (0x1d1c90). It is the only start of 15500 in the game.

* **Only standing still with it.** Walking or running with it (15030-15070), picking up (15080), his own swing or throw (15090-15250): the normal reaction
  of the table above. Those acts take no weapon along: `DelSync` parts them and the weapon goes to 15160 by itself (`ChkDouki` 0x20dd84): it drops.
* **Any blow another man lands**: strike or swung weapon, every level, every side, near ropes or corner too. Level, side and part are not asked.
  In that branch his part loses the usual damage (`SetDamage` 0x1d04fc), then 15500 starts at once (0x1d0514). He is not turned.
* **His last strength too:** the branch leaves before `ChkKo` (0x1d09b8), so no 360 and no `SetKO` from that blow. He keeps standing and keeps the weapon.
* **What comes before it and so still wins:** his immunity (+0x188 bit 2), the grapple holds (`Nage`, `DashNage`, `DownNage`), the reversal of 15250 and of strikes (he has no
  reversal in 15020, `GetDefStsBit`), and a man who runs into him without a blow (0x1cf890).
* **What comes after it and so never happens to him:** the paired strikes (`DoukiWaza` 0x1d0874) and the paired swings (`DoukiWazaWeapon` 0x1d08f4: 15111, 15121 ...).
* **A thrown weapon does not go this way.** With himself as attacker the function jumps from 0x1cfc04 over the test to 0x1d090c: normal reaction (§13.10), and
  **his own weapon drops**, in 15020 as in every other act.
* **The blast** starts 660 / 12015 itself (§11.4), and a room object that starts an act on him does the same: never 15500, his weapon drops.
* **Which of the three:** `MaxActRand(15500, his type)` 0x1ca910: the game's random table (0x419a90, 256 different bytes) modulo the number of acts from 15500 to 15509
  that type has. Three for each type that has any, so 86 / 85 / 85 in 256: even. No memory of the last one.
* **Frames:** types 0, 15: 15 each. Types 1, 2, 13: 32. Type 4: 27. Types 6, 11: 26. Types 3, 16: **15 / 26 / 48**. Then 15020. While it runs his act is no longer 15020: a second blow
  in it gets the normal reaction and the weapon drops.

### 13.5 Thrown weapons (question 5) [C]

* 15090 / 15100: the weapon follows the man until its own track ends, then 15160: type 15 and type 3 at **f 15 (tick 30)** for 15090
  and **f 12 (tick 24)** for 15100. The man ends without weapon: type 15 f 28 / f 34, type 3 f 31 / f 43.
* Start speed per tick, turned by the throw direction: **(0, -0.3, -1.5)**, the same for all weapons (then changed for the tyre 52, §13.11, and the soap 38) and for both throws. Standing:
  direction = stick, else towards the target. Running: his facing.
* In the air per tick: vertical + 0.09 (down), horizontal × 0.98 (× 0.999 for number 38). Landed (15170): horizontal × 0.8.
* Hit test: all PROP spheres of the weapon, from the first tick of 15160. PROP drop sound on landing, hit sound on a man.
* **Corrected 25 Dec: a hit does not stop it.** It flies on and can hit the next man, each man once a throw. Only a tyre (52) is stopped, §13.11.
* **A swung weapon does not send it back** [C, corrected 25 Dec; not seen running]. `CWpAtari::Ateta` 0x20f1b4-0x20f218: a live weapon blow whose spheres touch a weapon in 15160 looks up 'GRAV' in the chain of the weapon **in the hand**
  and turns that one's x and z speed round, plainly a slip: a held weapon doesn't move by it. The thrown one keeps its way. What does happen: its list of men already passed is cleared (`ClearHit`), so it can hit everyone again,
  the thrower too; and the swinging man's pad rumbles (`CVib::Make`(him, 1)). Once a blow.
* **A weapon that is only dropped hurts nobody** [C, 25 Dec; not seen running]. The hit state is the low 6 bits of the weapon's +0x18C: 0 = off, 1 = live, **0x3F = dead**.
  * Thrown (15090, 15100) or flying off at the end of its own track (15250, 15251): it goes into 15160 by itself, and key 87 at 15160's first frame makes it live.
  * Dropped because the pair broke (the man was hit, or let go; a throw broken off before the release too): `ChkDouki` 0x20dd84 puts it into 15160 and writes 0x3F. Key 87 then does nothing (0x1b3f54), and
    `CWpAtari::ActionLink` (0x20efe8) gives a weapon with 0x3F no hit spheres at all, so a blow doesn't touch it either.
  * On the floor (15170) neither hits: the state is reset at the act's start and there is no key 87 in it.
  * One exception in the same function: a weapon in act 1548 whose man is hurt goes into 15160 without the 0x3F (0x20dc94). What 1548 is was not looked up.
* **Catch:** if the target's reversal succeeds, he goes to 15476 (23 frames), turns to the weapon and then stands with it in 15020.
  * **One test for each man and throw** [C]: at the first update a sphere touches him the weapon notes him (`CAtariControl::Action` 0x1cd834, `SetID`) and passes him over from then on. No catch at that update = hit.
  * **The test is the one for a strike's reversal** [C]: `Kaeshi(man, 0, 0)` 0x1c4f60. The strike reversal button, pressed at most 18 / 16 / 14 / 12 / 10 / 8 / 6 updates ago (0x464b30, by his +0x2FC) plus half his ability byte (`CPRO` +0x23). No facing is asked.
  * **He must be in an act that allows reversals** (+0x18A bit 5: `GetDefStsBit` 0x1bcbc0, or op 0x51 [21] in the motion) [C]: 1700-1899 stance, 70-73 walk, 50 run, many hit reactions (300-330, 390, 391, 400 ...).
    **Standing or moving with a weapon (15020-15080) is not one: an armed man cannot catch.** Op 0x51 [21] stands in 15500 from frame 3 (he has just been hit while armed). Should he catch there, +0x284 becomes the new
    weapon (0x1cf808), his old one is no longer tied to him (`DelSync` 0x1bfc60) and goes to 15160 by itself (`ChkDouki` 0x20dd84): it drops.
  * **The computer does not go for a catch** [C read, not seen]: it has no code for one. It rolls for a reversal (`CComMacro_CounterNormal` 0x293ca0, once, then not for 31 updates, chance by `ComLevel`) only while its *target's own* hit window
    is open (+0x18C bits 0-5 or +0x188 bit 1, 0x1d4f94) or the target grapples. The throws 15090 / 15100 open none on the man, and the weapon in the air is not looked at. It can catch only by luck, with a press made for something else still in its window.
* Reaction by the same function as 13.4, but with the victim as his own attacker: §13.10.

### 13.6 The hand (question 6) [C]

There is **no table of offsets per model**. Each weapon track says which bone it hangs on, and its own bone 0 gives the place
relative to that bone, frame by frame. The weapon's matrix = bone matrix of the man × (rotation, position) of track bone 0.

| Key in the weapon track | Hangs on |
|---|---|
| 188 (0xBC) | bone index 12, `r_te` = **right hand** |
| 187 (0xBB) | bone index 8, `l_te` = left hand |
| 186 (0xBA) | the man's root: the track then moves the weapon in the man's own space |
| 185 (0xB9) | nothing (free) |
| 181 / 182 / 183 / 189 / 190 / 191 (0xB5-B7, BD-BF) | index 3 neck, 1 hips, 4 head, 0 root, 5 left collar, 9 right collar |

Position units: raw × 0.01. Rotation: raw × π / 32768, order as for the men's bones. It is always **one** bone; where it
looks like two hands, only the man's pose does that.

| Type | Right hand (188) | Root (186) |
|---|---|---|
| 15 | 15020-15080, 15110, 15120, 15150, 15250, 15470, 15476, 15500 | 15090, 15100, 15251, 15252, 15490 |
| 3 | 15020-15080, 15140, 15150, 15470, 15476 | 15110, 15115, 15120, 15250, 15111, 15121, 15251, 15252, 15490, 15500 |
| 0 | 15020-15080, 15110-15150, 15250, 15476, 15500 | 15090, 15100, 15251, 15252, 15490 |
| 2 | 15020-15080, 15251, 15252, 15470, 15476, 15500 | 15090-15150, 15250, 15490 |
| 11 | all but the next column | 15251, 15252, 15490 |
| 16 | 15020-15080, 15130, 15140, 15150 | 15110, 15120, 15250, 15251, 15252, 15490, 15500 |

* Type 3 and 16 in 15090 / 15100, and type 3 in 15130, have **no key**: the weapon would keep the bone it had. But the positions
  in 15090 (about 7 to 16 up) only make sense from the root, so treat them as root [L].
* A track that is only 1 frame long (type 15 in 15020, type 3 in 15020 / 15080) = fixed in the hand.

First key of the track, relative to the bone, position and rotation in degrees (x, y, z):

| Act | Type 15 | Type 3 |
|---|---|---|
| 15020 | (2.68, -5.27, -1.69) (-85, -73, -7) | (3.29, -2.77, -2.49) (96, -66, -178) |
| 15080 | (1.80, -5.29, -1.78) (30, -83, -127) | as 15020 |
| 15120, 15250 | (1.71, -4.77, -1.24) (31, -64, -123) | root: (-6.02, -12.45, -5.56) (-42, -8, 55) |
| 15150 | (1.31, -5.51, 0.33) (98, -72, 150) | as 15020 |
| 15090 | root: (-5.45, -10.98, -4.34) (-44, -10, 79) | (4.99, -7.47, -4.83) (163, -44, -175) |

These are for checking only; play the whole track, because the TV shifts in the hand during the swing.

### 13.7 Breaking (question 4) [C]

* **TV, box, barrel, lid, chair, wheel and locker door never break and never change model.** There is no hit counter for it.
* The breaking code (`CWeaponEvent`, made only at 0x22d8ac) belongs to weapon number **32** alone, the ring steps, and only when
  its placement asks for it: it becomes 33 and 34 when a running man or a thrown weapon hits it.
* **Bending (`CWeaponChairBend` 0x211a90) [C], corrected 27 Dec.** Every weapon made in a match has it but numbers 2, 6 and 32; it does something for seven numbers.
  It turns one bone: `bone03` of number 4, `bone01` of 7, 8, 9, 148, 149 and 150. One count per weapon, 0 at the start.
  * **In 15121 (`ActionLink` 0x211bf0): by 10 degrees an UPDATE about z, 5 updates, so 50 degrees** (it was wrong here: "per hit"). No test of the number: all
    seven do it whose class has 15121 (3: the chair 4, the lid 8, 149). With the count at 5 or more nothing happens.
  * **In 15010** (stands): straight again, count 0. Nothing in the backstage rooms was found to put a weapon in 15010 [L]; lying (15000) or a pick-up does not straighten it.
  * **One per hit, up to 9 (`Ateta` 0x211d00), never for number 4:** 148 and 150 by 5 degrees about **y**, 8 and 149 by 5 about **z**, 9 (the can) moves the bone
    0.1 along +y (**down**, 0.9 at most) from its rest place. 7 (bat) counts, but its bone gets no turn: no change to see. The turn is always 5 x the count, set anew.
  * What a hit is (`CWpAtari::Ateta` 0x20f110): the weapon is in a hand and plays the same act as its holder; what it touches is **no weapon**; and the
    holder's act is still the same after the hit. So nothing when the strike becomes a paired act (15121, 15251 ...) or is reversed, and nothing for a throw. Once per man and swing.
    A man the blow does nothing to counts as well.
  * So the lid: 15120 that becomes 15121 = 50 degrees at once; a plain hit = 5 more on the count. After a 15121 the next plain hit sets 6 x 5 = 30: it goes back a little.
  * **Backstage: the blue chair never bends.** Its model in room 32 (and 47) has no `bone03`, only the arenas' chair has, and without the bone nothing runs
    (0x211b2c) [C code, D models]. Left over for the rooms: the lid and the can (30, 34, 35) and the pipe (30, 32). No room has 149 or 150.

### 13.8 WPON / KAGE (question 7)

The **shadow**, yes [C]: read only by `CWeaponMaruKage` 0x20ad50 (made by `AddWeaponShadow`), the round blob under a weapon.
{weapon number, n = size, two points = its ends in the weapon's own space}, all × one common scale. Safe to leave out.

### 13.9 Not known
Starts of 15260, 15330, 15331, 15430, 15470, 15472 and 15475; bending backstage.

### 13.10 Damage and reaction of a thrown weapon, settled in the code (hctp-weapons, 23 Dec) [C read, not seen in play]
**There is no fixed number for a TV, a chair or a can.** The weapon's own record (15160) is never used for a hit by a loose weapon.
`CWpAtari::Ateta` 0x20f110 (loose branch 0x20f2a8) calls the *victim's* `CCharAtari::Ateta`, so attacker = victim from there on.

* **Damage** = the victim's own record at +0x398, scaled by his own offence against his own defence (`SetDamage(victim, victim, part)` 0x1cbed0
  -> `AddHp` 0x1f4c90). That record is his own last attack: `GetDefAtk` 0x1d7870 leaves its powers alone when an act has no record.
  It is all zeros at the start of the match (0x1bafc8), so **a man who has not attacked yet loses nothing**.
* **Only one body part is hurt, picked by the weapon's slot in `g_pWeapon`** (+0x1D0 -> result byte 2 -> `tbl_parts` 0x412d90), not by where
  it hits. The four values of a record are taken in the order of `bit_parts` 0x418ff8 (1, 2, 12, 48):

| Weapon slot | Value of the record used |
|---|---|
| 0 | 1st (head) |
| 1, 2 | 2nd (body) |
| 3-8 | 3rd (arms) |
| 9-14 | 4th (legs) |
| 15-23 | none: 0 damage |

* Examples before the strength scaling: his last attack was a weapon swing (12 each) -> 12 on one part; a lid, can 9 or box swing -> 6; a 1/1/1/1
  strike -> 1; no attack yet -> 0. The thrown thing itself changes nothing but the hit sound.
* **Reaction**, standing man: the direction "to the attacker" is from himself to himself, which `atan2f` 0x145dd0 turns into a **fixed room
  direction, yaw -45** (towards +x -z). So it depends on where he faces in the room, not on where the weapon comes from:

| His yaw, measured from -45 | Act |
|---|---|
| within 45 | 330 when the level of his own last record is 1; 300 (1 in 16: 360) when it is 0 |
| 45 to 132 **more** than -45 (his yaw 0 to 87) / 45 to 132 **less** (-90 to -177) | **390** / **391** [C 0x1cbc5c, 0x1cbe70: direction minus his yaw, 512..1499 of 4096 = 391, 2597..3584 = 390] |
| more than about 132 away | 380 (level 0: 370) |
| any, level 2 in his own last record | 360 |

  These are HCTP's yaws. Our rooms stand turned by 180 (`hctp_props.to_2011`) and a 2011 man at yaw y faces the same formula (hctp.h `FacingX`), so in 2011's yaw the
  fixed direction is **+135**, not -45; more and less stay as they are.

  Slots 10-12 give 410 and slot 13 gives 411 before any of this (a man who is not running), slots 2 and 3 give 400 from the front at level 0.
  The special places (ropes, corner, lying, paired) come first as in every hit.
* **Which variant of the reaction (25 Dec)** [C, 0x1d0a1c..0x1d0b48; not seen running], the same for every blow, not only a thrown weapon: `GetMaxSubRand` 0x1690a0 = `rand()` modulo the number of
  variants the act has. Nothing else counts, not the part, level, slot or strength: 300 one of 6, 330 of 5, 360 of 4, 370 and 400 of 3, 350 of 2, 380 has only x 0, 390 / 391 of 2. 410 and 411 are always x 0. If this hit knocks him out, the act becomes 360 first and the variant is drawn from its 4 (from 410 / 411: always 360 x 0).
  A man already beaten (+0x174) gets 360 in place of 300, 330, 390, 391, 400, 410 and 411, and 380 in place of 370, by `tblDmgSts` 0x413300.
* **How he lies after it** (joints computed on Hogan's skeleton; units of 10 cm [L]):
  * 360 x 0 -> act 0, on his back. 360 x 1 and x 3 -> act 1, flat on his face.
  * 360 x 2 -> **act 2: on his knees and forearms, face down** (`Yotsu`, all fours; hips 4.9 high, shins on the floor, head 2.7). It counts as down (`Down`); at lying time 0 he gets up by act 21, like
    from his face. The motion 360 x 2 itself ends flat on his face, in the pose of act 1, so the change to act 2 lifts the hips by about 3.
  * 380 ends in the pose of act 2 -> **act 48, no lying act**: he gets up at once from his knees, face down, one hand off the floor, and stands at its end (89 frames, 178 updates; then the normal
    next act). `Down` does not hold 48 and no lying time is needed.
* **Which slot a start weapon has (25 Dec)** [C]: `MakeStgObj` gives **every** row of the room's 50000 list the first free slot (0x22d490),
  the `m` rows (doors) too; letters are looked at afterwards. Skipped rows take none: `@` only in game part 6, `h` only with many men (no room of 30-36 has an `h`).
  The kind 95 placements come after the whole list, at their first update, in placement order (`GmWeaponPosRot` 0x29a970, slot -1 = first free).

| Room | Slots at the start | First free |
|---|---|---|
| 30 | 0 lid, 1 can, 2-4 doors 201 / 202 / 204, 5 can (placement 230), 6 can (231) | 7 |
| 31 | 0 motorbike, 1 hammer 102, 2-3 doors 205 / 206 | 4 |
| 32 | 0 door 203 | 1 |
| 33 | 0 door 210, 6 tyre at z 160, 7 tyre at z 70 (`HeliAction`, fixed slots) | 1 |
| 34 | 0 lid, 1 can, 2 cart, 3 extinguisher, 4-5 wheels, 6 hammer, 7-8 doors 207 / 209 | 9 |
| 35 | 0 lid, 1 can, 2 cart, 3 hammer, 4 door 208 | 5 |
| 36 | 0 weapon 3 | 1 |

  Everything else in the rooms (lockers, pipes, TV, lion head, thrown objects) is made later and takes the first free slot then.
* **The spheres of a loose weapon turn with it** [C]: `CWpAtari::ActionLink` 0x20ef30 puts each PROP point through the weapon's matrix of part 0 (+0x40,
  0x20f080), the one it is drawn with, so the tumbling of 15160 is in it. All points use part 0; the radius is PROP's, unchanged. (Act 234 only: y = the weapon's y - 3.)
* This is plainly a slip in HCTP: slot numbers land where a body part belongs. It is still what the disc does.

**For the port:** it can be decided, but it is no number per weapon. An exact copy needs the victim's last record and the slot. If that
is not wanted, keep 2011's damage; do not present 12 per part (15160, §13.4) as HCTP's thrown damage, it never takes effect.

### 13.11 The weapon spots 469 and 544, and the tyre's own flight (25 Dec, for svr-fighter) [C, not seen running]
**They are not spots.** `gmWeaponHitEvent::WatchWeapon` (0x299bb0) runs every update while the room is on, goes through all 72 weapons and takes those of number p0. It never asks for a place, a plane or a distance:
the object's own place is not read. p1 says which test: 0 `CheckThrowHit`, 1 `CheckAttack`, 2 nothing. No sound in any of them.

* **469 (room 32, TV 53, p1 = 1): dead in HCTP, no sparks ever.** `CheckAttack` (0x299d70) would start p2-p5 at the weapon while its holder's "weapon attack" flag is set (`IsWeaponAttack`, `GmGameFlg` +0x11 + his number).
  Nothing in the program sets that flag: the eight bytes are only cleared, twice an update. The setters there are write +0, +9 and +0x61. [C: every use of both pointers to the flags was read]
* **544 (rooms 33 and 34, tyre 52, p1 = 0): a tyre that has hit a man stops.** `CheckThrowHit` (0x299cb0): the tyre's +0x1F8 = the number of the man it hit last (set by `CWpAtari::Ateta` 0x20f324 when it is loose
  and touches a man, -1 otherwise). If it is set: he is in 15476 (he has caught it): only cleared. Else **all three speeds to 0**, and cleared. **No sparks**: this test never looks at p2 / p3, so 25 / 26 are not started.
  * Its act stays 15160, so it falls from there. On the way down it can still hit another man, not the same one again.
  * Once for each hit, wherever in the room. In rooms 30, 31, 32, 35 and 36 a tyre is not stopped (no 544 there).
* **No other weapon is stopped by a hit.** The victim's reaction doesn't touch the weapon, and no other function that looks up its 'GRAV' link does it at a hit. It passes him and flies on with its normal drag and drop.
* **The tyre flies its own way** (`WheelFrisbee` 0x225b10, called once as its 15160 starts, by number 52, in every room):
  * its gravity is **0.04** an update instead of 0.09;
  * thrown by a man with a target: d = distance to the target in x / z; the start speed along the floor x **min(1 + d / 60, 3)**, and the speed up = **0.5 + (how much higher the target's root is than his) / 30**, at most 3
    (it replaces the 0.3; a target lower than 15 makes it start downwards);
  * without a target: the speed along the floor x 1.1 and it starts **0.2 down**;
  * dropped with no speed: only the gravity.
  * The 0.98 an update in the air stays.

---------------------------------------------------------------------------------------------------
## 14. Whipping a man into the trailer, and every object where facing counts (user_feedback_1223c.md) [C unless marked]
By reading code and data; nothing was run.

### 14.1 The answer: the THROWER stands with his back to the trailer
**The user remembers it right.** The man whose back counts is the one who does the whip, not the victim. There is one scene, it starts
**during the whip**, and there is no "stuck to it, then a second grapple".

**For the player:** stand close to the trailer with your back to it, grapple with **Circle and no direction**, and let go of the stick: he
is thrown behind you, into the trailer. (Or push the stick towards the trailer: the thrower turns his back to it by himself.)

**The test** (`gmHammerThrowAtk` 0x3983e0 + `CheckHammerObjNear` 0x26c110), every update, for each man:

| condition | value |
|---|---|
| act | he is the **thrower** of the plain whip, act **800**, part 0 (not the pull-back 801 / 803 or the other whips) |
| time | ticks **50..56** of it (it is 78 long; the victim's own part ends at 52) |
| facing | his yaw within **±30°** of 90° = facing **-x**, straight **away** from the trailer. A diagonal whip (45°) fails |
| place | his root in x **85..100**, y -1..1, z **-100..30**. The trailer's side is x 91.1, so within about **6** of it |
| speed, stamina, victim's facing | **not tested**. No button is read at this moment |

* Why the back: at tick 20 the way is chosen (stick, else behind him, §7); in ticks 20..52 he turns to face **away** from it, victim 10 before him.
* The place test is on the thrower, so what counts is **his** distance. The object is never tested against the victim.
* Any COM or human can do it. It has no cool-down of its own.

### 14.2 The scene, act 12078
| | thrower, part 0 | victim, part 1 |
|---|---|---|
| place | x **84.02**, y and z = the **victim's** at that moment, yaw 90 (back to the trailer) | the same spot, yaw 270 |
| length | 304 ticks, then stance | 342 ticks, then **lying** (476) |
| flag | +0x18A bit 6 on both | |

* So the thrower moves by a few units only: he was already within 6 of the trailer. z is taken from the victim.
* **Damage:** key 0x56 at the thrower's tick **240**, but 12078 has no record and act 800's is all zeros: **0 / 0 / 0 / 0** (§11.2).
* Sounds: thrower tick 6 (SE 6) and tick 240 (SE 10). Camera shake once, at the thrower's tick **240** (key 86; corrected 23 Dec: keys 16 at ticks 2 and 6 are
  face and hand poses). Pad rumble at tick 10 for both.
* He cannot leave it: both are paired to the end. After it he lies like after any slam.

### 14.3 When the test fails
The whip goes on as normal and the victim runs. If he then meets the trailer (§11.4b): z -61.6..26.1 → **12523, he climbs onto it**; else he stops
(50, 2). A man thrown at it from a distance therefore **never** gets 12078 and never sticks to it.

### 14.4 Every object in rooms 30-36 where facing counts
| object (room) | whose facing | rule | act |
|---|---|---|---|
| trailer 317 (31) | thrower | back to it, ±30° | 12078 pair |
| crate 207 (30), whip | thrower, act 800 ticks 50..56, root within **5** of the zone | **back to it, ±30°** (his yaw = the crate's, -90 = facing +x) | 12034 pair, body 12 |
| crate 207 (30), running in | the runner, own run or whipped | facing **into** it, ±30° | 12032 alone |
| fountains 710 / 711 (35) | thrower, act 800 ticks **48..50**, within **24.5** of the centre, on the ground | **back to the centre, ±22.5°** | 12027 pair, both put 25 out from the centre |
| generator 311 (31) | whoever touches it (whipped, or striking / running himself) | **facing it, ±45°** (\|yaw\| ≥ 135 = towards +z). With his back or side to it: nothing at all | 12079 |
| lions 700 / 701 (35) | the runner, own run only | ±5.7° of the zone's line | 12005-12007 |
| all climb walls (§3.1) | the runner | facing into the wall, ±45° | per wall |
| crate side 0xFD (30) with a carried object | the whipped man | picks front / back act | 15740 / 15750 |

* The three "back to it" scenes use the same whip and the same player's rule.
* **Every other object has no facing test**: cars, fence, drums, pipes, railings, cardboard, lockers, toilet, showers, TV, shelves, wall 430, windows.

### 14.5 For the port
* 2011's whip lets go earlier than HCTP's. **Test at the last update before 2011's whip releases the victim** (or at the release), with the four
  conditions of 14.1; then start 12078 with both men. As the thrower must be within 6 of the side, nobody is pulled across the room [L].
* The stunned state with a second grapple (`stuck.cpp`: trailer, fountains) is not HCTP's and goes. The crate's follow-up grapple too.

---------------------------------------------------------------------------------------------------
## 15. The action button, the end of the match, cameras (svr-fighter and hctp-doors, 23 Dec) [C unless marked]

Read in code and data, not seen in a running game.

### 15.1 Square with a weapon and an object at the same spot
* `CaseFight` 0x1f1fd0: a pick-up needs the **stick neutral** (+0x3B0 == -1), a weapon in `GetWeapon`'s reach and less than 3 of height between
  (6 in room 35). With the stick held Square does ladder down, edge down and the like, never a pick-up (except the type-6 weapon in act 15010).
* **Gate against weapon: the gate wins.** `CObjControl::AllAction` 0x13dcd0 runs its groups in rising order: the gate is group 1 (0x22f220), the
  man group 4 (0x1ba27c). `CMoveStage`'s constructor changes his act and sets padstop at once, so the pick-up test no longer finds him in stance.
* **Switch, valve, cage grab, edge down:** need the stick held, so they never meet a pick-up.
* **Treadmill, rides, pole, helicopter with the stick neutral: the weapon wins.** They read +0x1DA and ask for Walk / Fight; +0x1DA is written in the same
  routine that starts the pick-up (0x1f411c / 0x1f4124), so they see the pick-up act.

### 15.2 Treadmill 425 (`Training` 0x2b3190)
* **Cross** presses = faster, **Square** = off. 121 updates without a Cross press: one level down, off at the lowest.
* Level by the sum of the last 10 gaps between presses (updates): < 80 up, 80-99 middle, >= 100 down. 5 or more gaps of exactly 1: lowest level.

### 15.3 Who wins (`CRef::Miteru` 0x1f8fe0, rule records 0x455ac0; bit 7 of a rule byte = the options cannot change it)
| rule | men | the match ends |
|---|---|---|
| 0x10 | 2 | at the first fall |
| 0x14 / 0x15 | 3 / 4 | at the **first fall** (byte 0x0B): one man is beaten, the man who beat him wins. No elimination |
| 0x11 / 0x12 / 0x13 | 4 / 6 / 6 in teams | at the first fall: his team wins. Own partners cannot be pinned (`ChkFallOK`) |
| 0x16 | 6, each for himself | after **10 minutes**, fixed. One man is the holder; only he can be pinned, made to give up or knocked out, and whoever does it is the new holder. The holder at the end wins |

* 0x16's first holder: the first man whose record +0x112 is 7 (the hardcore belt [L]), else slot 0.
* Fixed for all seven: falls count anywhere (byte 1 = 2), submission on (byte 7), no rope break, no count-out (bytes 3, 5).
* **K.O.:** byte 2 is 0 in the record and not locked, so it is the player's match option (off unless switched on); `ChkKo` 0x1f4a10 returns 0 without it.
  With it on, damage can end the match (`Da` 0x1c5584). [C code, L that the option is called K.O.]
* Time limit: 10 by default for 0x10-0x13 and free to change; none for 0x14 / 0x15.
* **No pin camera backstage:** `MakeFallCamera` 0x207b70 returns when +0x172 (in the backstage) is set.

### 15.4 The victory scene (`drDoramock`, `DoramockStart` 0x39d480)
* Not after a draw: then straight to the menus.
* **Arena:** the arena chosen for the match (g_common+0x201); if that is 30 or more, arena 0; 25 becomes 26.
* **Winner's part only** for rules 0x10-0x16 (`SelectDoramockType` = 1); `SpecialMatch` changes nothing for them.
* **Which scene (`SetWinner` 0x39cc10):**
  1. a single winner whose own win animation is set (his record +0xEA): scene 6248 + a number from the saved animation;
  2. else a random one of up to 10 from the table EVT.PAC, EVTD / DORA: one row a wrestler (his record +0x166), columns by case. In all 86 rows the
     winner's list for this case has one scene, so there is nothing random in practice.
* **Outside the season:** one man (or three partners) wins -> the wrestler's own scene, 39 different ones between 6201 and 6260; two winners against two losers
  (tornado tag, and the triple tag 0x13) -> **6295** for everybody. Created men: 6258 or 6260. The scenes are EVTDORA.PAC, EVDR / number.
* Row = the wrestler's own number; who gets which scene and what is in it: 15.9.

### 15.5 Cameras: corrects re_camera.md 3.1, 3.2 and what I wrote in N6 and ALL-38 / 39
* `MakeRopeAct` 0x1d7564-0x1d7590 calls `MakeCam` with "no camera, flag only" in the backstage for **every act but 5631 / 5632** (re_camera has it the
  other way round). So backstage **HCTP plays no move-authored cameras in grapples and finishers**. Exceptions: 5631 / 5632, and the
  exit acts 15900-15919, which are asked for apart.
* What a move with camera channels does there is set +0x18E bit 0, which lets the room's **fixed area camera** take the shot. The 3-in-4 chance
  (0x1d6ff4) is the arena's: backstage the flag is **always** set. It is cleared at **every act change** (`ExAction` 0x1bfc68 restores +0x188..0x18F from +0x190; found by hctp-doors).
* **Area cameras** (50005.txt: area centre, radius, 1 to 3 eyes; the same eye is not taken twice in a row if the second draw differs). One starts when a flagged man is at tick 4 of an
  act inside the sphere, and ends when his act changes. Rooms 30 (5 areas), 31 (4), 32 (2), 35 (4); 33 and 34 have none.
* `IsWazaCameraOK` still applies: camera option on, fewer than 6 men, nobody else waiting for a tag.

### 15.6 The door scene
* The exit acts **have their own camera**: channel 50 for 15900, 15902, 15904, 15907, 15909, 15919 (MOT_GAME 00004.bin). The bank ids carry bit 14 there
  (32284 = 15900) and `CEKey::Search` masks it off, which is why they were missed. `CCamMot` sets wazacamera = 1 from its first update for acts
  >= 15900, so the **`w` pieces behind the doors are drawn**.
* Eye = the leaver's place and turn x the key (s16 x 0.01, -y up), zoom 2.0 from the first key.
* Fade: op 18 = black, full, 0x3c x 5/6 = 50 updates, over the whole screen, men included (draw group 8, men 1). The new room's `CStage` clears it at once
  (`Init(0,0,0,0)` 0x220bd4): a cut, not a fade-in [L for the look].

### 15.7 Pad rumble: 2011 plays HCTP's by itself (24 Dec, audit ALL-25) [C code and data of both games]
* HCTP: key 111 -> `CVib::Make(man, n)` 0x1ffae0 -> pattern n of MISC.PAC MISC / PVIB (64 patterns: a list of small motor on / off and big motor
  0-255, one pair an update, played h times). n 0 = pattern 18 (he is hit), 1 = pattern 34 (he hits), any other n = pattern n.
* 2011 has the same: its motion reader sub_823C5588, case 111 -> vtable +412 = sub_823C34B8 -> sub_823B4B48(man, n) -> sub_823B45E8 (0 -> 18,
  1 -> 34) -> sub_826B03E8. Its table (misc.pac, `BIV_`) is **equal to HCTP's in all 64 patterns**. So the key copied with an act is enough.
* Both only rumble for a man a player controls whose vibration option is on (2011: man +2648). Build 43's test log had no "rumble pad" line at
  all, not for ordinary hits either: the option in the test save, or another gate in sub_823B4B48 [not known which].
* **Not from a key:** objects a man's body hits (`GmAttackBase::CheckAttack` 0x1994d8) and cars (`CGmBrokenCar`) call Make(man, 1); when exactly: 17.16. In ours
  that would be sub_823B4B48(man, 1) at the hit.

### 15.8 Room 36's waves do not follow the man (24 Dec) [C]
* The net of 33 x 33 points stands still. At each update in which he moves more than 0.5, it is pressed down **at the point under his hips**
  (`Drop` 0x29c960), and that wave runs outward from there. A moving man leaves a row of rings behind him; a man standing still makes none.
* Strength of one press: s = 0.2 + 0.3 x random (0 to 1). The 4 neighbours go down by s / 8 = 0.025-0.0625, the 4 corner points by s / 16; the
  point itself is not moved. (re_effects.md 16 had the strength as a guess.)

### 15.9 The victory scenes: who gets which (24 Dec) [C data; names from HCTP's own records]
Outside the season, one winner. Times = keys / 30. Every scene: one motion of the winner (track x 0), one camera (track x 7, zoom = op 112), one segment.
The scripts also list three more men, a fourth stand-in (model 5130) and two belts, switched off. Only Austin's has props that are on (2031, twice). The model numbers in
the scripts are the makers' stand-ins; the winner takes the place.

| scene | seconds | winner |
|---|---|---|
| 6201 | 20.4 | The Rock |
| 6203 | 10.4 | Triple H |
| 6204 | 12.7 | Undertaker |
| 6205 | 16.5 | Rob Van Dam |
| 6206 | 11.5 | Kurt Angle |
| 6207 | 9.2 | Chris Jericho |
| 6209 | 15.3 | Booker T |
| 6210 | 11.1 | Chris Benoit, Tazz |
| 6211 | 7.5 | Edge |
| 6212 | 9.3 | Christian |
| 6213 | 11.4 | Matt Hardy |
| 6214 | 10.5 | Jeff Hardy |
| 6215 | 15.7 | Lita |
| 6216 | 9.4 | Bubba Ray Dudley |
| 6218 | 9.5 | William Regal |
| 6219 | 7.7 | Lance Storm |
| 6221 | 7.2 | Stephanie McMahon |
| 6224 | 10.8 | Rey Mysterio |
| 6226 | 11.4 | The Undertaker (record 72) |
| 6227 | 8.4 | Big Show |
| 6228 | 12.5 | Trish Stratus |
| 6229 | 11.6 | Tajiri |
| 6230 | 10.1 | Rikishi |
| 6231 | 5.0 | Ric Flair |
| 6232 | 15.4 | Stacy Keibler |
| 6233 | 12.7 | Hulk Hogan (record 78) |
| 6235 | 15.3 | Torrie Wilson |
| 6237 | 15.9 | Billy Gunn |
| 6238 | 10.1 | A-Train |
| 6239 | 12.9 | Victoria |
| 6241 | 9.4 | The Hurricane |
| 6242 | 9.8 | John Cena |
| 6244 | 6.0 | Eric Bischoff, Rico, Chavo Guerrero, Mike Chioda, Michael Cole, Earl Hebner, Jim Ross, Jerry Lawler, Jonathan Coachman, Linda McMahon, Shelton Benjamin, Ultimate Warrior, Hillbilly Jim, Ultimo Dragon |
| 6245 | 10.3 | Shawn Michaels |
| 6246 | 24.1 | Steve Austin |
| 6247 | 9.6 | Goldust |
| 6258 | 19.3 | Eddie Guerrero, Billy Kidman, Sgt. Slaughter, Rodney Mack, Batista, Randy Orton, Val Venis, Al Snow, Steven Richards, Roddy Piper, Ted DiBiase, Jimmy Snuka, Sean O'Haire, Charlie Haas, Animal, Hawk, Iron Shiek, Nicholai Volkoff, George Steele, Rhyno, Jazz; **created men** |
| 6259 | 6.5 | Kane, D-Von Dudley, Scott Steiner, Vince McMahon, Bradshaw, Test, Hulk Hogan (record 32), Rosie, Jamal, Molly Holly, Spike Dudley, Brock Lesnar, Goldberg, Kevin Nash |
| 6260 | 14.6 | Sable; **created women** |
| 6295 | 9.1 | **a winning pair**, both men in it |

* Own win animation (create-an-animation): 6248 + his number; 6248-6253 were looked at, 4 or 8 s each.
* Format = the entrances'. `tools/hctp_entrance.py` (`parse_sevp`, `build(.., ground_fix=False)`) converts all 40 scenes above and 6248-6253 without an error, and every
  event block is valid for 2011. Offline only, nothing seen in a game. Lost on the way: face and hand poses without 2011's pac folder, and HCTP's sounds (op 192).
* Not read: the season's lists, and how 2011 is to start such a scene.

### 15.10 From the decision to the victory scene (26 Dec, for svr-fighter) [C code, not seen running]
* **The wait is a plain count, the same for everybody: 240 updates.** Once the result is set (g_common+0x258), `TopAction` 0x2e0a80 stops calling `MainLoop` and only counts;
  at 241 `LoopEndAct` 0x2e0bf0 ends the match and starts the scene (15.4). The picture goes black over the last 30 (from 211 on). It asks for nobody's act, place, vehicle or weapon.
  Counted 1:1 as elsewhere: 4 s at 60 a second (4.8 s on a PAL console). A match left through the pause menu: only the last 30.
* **The pad is dead for everybody from the decision on, computer men too:** padstop is set to 1 and nothing counts it down any more, so `TransactionPre` 0x1e5f00 gives each man no
  button and no stick (+0x1D8, +0x1DA, +0x3B0). The computer's thinking stops as well (`CComIf::Action` 0x230e40).
* **Nobody is put into an act.** I found nothing that takes the winner or a third man off a vehicle or sets him into a stance or a pose. The world goes on; each man finishes what he is in.
* **So a rider stays on and rolls out,** by the ordinary rules for no button: the bike loses 0.01 an update (from 1.3 it stands after 130), the forklift 0.0125 (from 1.0 after 80; in
  reverse 0.0075, from -1.2 after 160). A man already dragged behind the bike: no drag loss in 12088, and he is still thrown when its 301 updates are up, if that falls within the 240.
* **Cart or weapon in hand:** he keeps it and comes to stand in its armed stance. Nothing drops it.
* **The clock** stands from the decision on (PlayTimeStop).

## 16. Answers for builds 46 and 48 (24 Dec; HCTP's code only, no game run)

### 16.1 A badly hurt man runs as fast as a fresh one [C]
* `CaseFight` (0x1f1aa0..0x1f1c78) starts act 50 on a **press** of the run button (+0x1DA bit 0x10). It reads no health on the way.
* His speed (`ChgDashTrans` 0x1f0ed0) is a fixed step along his facing, set by his own speed rating r (0x18C picks which of his two rating
  lists): **0.8625 x (1 + 0.05 x (r - 14))** from r = 14 up, **0.8625 x (1 + 0.0214 x (r - 14))** below. No health in it.
* The climb test asks for the act (`Dash`), the wall byte, his facing and his feet's height (`ClimbOK` 0x1d3630: 45 degrees, one foot lower than 2.9 above the ground). **Never his speed.**
* A leg hurt below 20 of 100 only makes him play act 511 now and then once he stands or walks again (`CLegPain`, 900 updates). It stops no run. Arm, head and body have the same (17.38).

### 16.2 The extinguisher's spray [C] (`GmSyoukakiShot` 0x2df470, `ShotAction` 0x29a4e0, `Hit` 0x2df570)
* Not a cone: each shot is **one ball of radius 7** that flies. It starts 8.4 in front of the sprayer's **root**, at the root's height (not at the nozzle).
* It flies straight at **0.8** an update (low) or **1.44** (high), its direction his facing + up to **0.2 radians** (11.5 degrees) either way at random. It lives **28** updates.
* It hits a man when his **root** is nearer than 7 in 3D. So the furthest root it reaches: low 8.4 + 22.4 + 7 = **37.8**, high 8.4 + 40.3 + 7 = **55.7**.
* First man in slot order; the shot is then gone. Passed over: a man in a pair act, unless he stands, walks, runs or strikes with a weapon. And a man who is invincible (+0x188 bit 2). Lying men are not excluded.
* Direction = shot's direction against his facing: within 45 degrees (from behind) 370, beyond 135 (he faces it) 300, else 390 / 391 by side. 300 and 370
  have three variants at random: **x 0 to 2 only**, also of 300, which has six (the game's random table modulo 3: 86 / 85 / 85 in 256). **390 / 391 always x 0** [C 0x2df608, 0x2df6e8]. Already in that act: nothing, and the shot flies on. `Hit` takes no health; whether the acts' own keys do was not read.
* Low: a press sets a counter to 30, it runs down 1 an update; a shot when counter & 7 is 1 (so four a press), and while held also 1 update in 8 at random. High: every 5 ticks of 15250.
* Units: 300 for each **weapon** (index = the weapon's slot), low 1 and high 2 an update. At 0 it goes back to 300 and he throws it (15090). Picking up doesn't refill it.
  (A slip of HCTP's: the pick-up clears the entry with the **man's** slot number. Extinguisher in weapon slot 2, picked up by man 2 = empty at once. Not worth copying.)

**More of it (25 Dec, for svr-fighter) [C, not seen running]:**
* **Sides:** d = shot's direction - his yaw, -180..180. |d| > 135: 300. |d| < 45: 370. Else **d below 0: 390, above 0: 391**. That is the **other way round than for a blow or a thrown weapon**
  (§13.4, §13.10): the shot comes from d + 180, so one that comes from +45..+135 of his facing gives 390, where a blow from there gives 391. HCTP's code says so in both places.
* **He holds a weapon:** `Hit` starts 300 / 370 / 390 / 391 with `JumpAct` itself, never 15500. Those acts take no weapon along: **it drops**.
  Reached with a weapon: 15020-15070 and 15110-15150. In a pair with his weapon and so passed over: 15080, 15090, 15100, 15250, 15500-15502.
* **Who else is reached:** the code asks only two things, +0x188 bit 2 (invincible) and `IsSync`. Not the act, the height, the ground or a wall. So a man alone on a climb, in a room object's act, knocked down or
  getting up is hit if his root is nearer than 7, and goes to the same four acts. **660 (the fall) is invincible by its own default bits** (`GetDefStsBit`), and so are acts whose object sets the bit. The climb
  acts 12500-12519 and the hit acts have no such bit of their own.
* **Effects:** `ParticleEventStart(row, n, place, which, turn)`: n = **how many emitters the row has** (the control's data word 0 = 2), which = -1: the first of them not running, or a number: only that one.
  A man takes the first free one when his spray starts and **keeps it** until it ends; so two men at most have a visible spray of a kind. It is asked for again each update the button is held (low), or
  with each shot (high), and starts again only when its run is over.
* **Nozzle** (`SetSyoukakiParticlePos` 0x2dfe40): not the weapon at all. The man's **root + 3 forward, 10 up**, turned to his **yaw + 180**; set anew every update while he sprays, so it goes with him.
* **SE 157 once when a spray starts**, not with each shot (low 0x2dfb9c, high 0x2dfd64; only while he has no emitter yet). If both emitters are taken, it sounds at every update (low) or shot (high) instead.

### 16.3 The 10-minute match, rule 0x16 [C]
* The clock is on the screen and counts **down** (`caSd5Game2D::Action` 0x234724). It ends the match at 36000 updates: 10 minutes at 60 a second, 12 real minutes on PAL. Ours at 60: 36000.
* Over the holder's head hangs a **mark that turns** (`DrawTitleMark` 0x2997b0: 11 x his height factor above his head, 0.01 radians a draw), only in this rule.
* `PlayTimeStop` stops the clock: set by a door (re_doors.md 1.2) and once the match is decided. The pause menu [L]: the whole game stands still.

### 16.4 The victory scene: end, and who is in it [C]
* 120 updates after its start the end menu comes up **over the running scene** (`drDoramockWait` 0x39d2a0). The scene has no end of its own and no skip button in this code: the
  choice in that menu ends it. What stands there after the motion's last key was not read.
* Three partners who win: one man's own scene. Two winners against two losers and 2-2-2: 6295.

### 16.5 2-2-2 = rule 0x13 [C]
Partners: slots 0 + 2, 1 + 3, 4 + 5. Places: 12.2, the three rows for 3 sides (partners 1.4 apart); in rooms 32 to 34 the six places by slot.

## 17. Numbers for builds 47 and 48 (24 Dec)
From HCTP's code and data; nothing here was seen running. [C] unless marked.

### 17.1 Crate cart 220 against men (`MyAction` 0x2a6ea0)
* While it drives out: a man who hits it or is hit against it (attack mask 0xF) gets **340**. At the end of its drive: anybody touching it who is not invincible.
* **12519 is only asked, never started, here**: a man already in 12519 is left alone. Nothing in this code starts it by number.
* **Pin exception:** when he or his pair partner is pinning, nobody gets an act; the partner is let go instead (+0x280 = 0, +0x364 = 2). Any other pair: 340.
* Then 219 is switched on, crates, cart and shadow fade over 60 updates, the cart's fall act plays, and the cart's collision stays for 100 updates before the shutters close.

### 17.2 15740 / 15750 (`CaseDash` 0x1ef590)
* A **whipped** man against a touched **weapon object** (+0x160), not a carried man. The weapon goes into his +0x284 and plays in a pair with him.
* The wall he touches must carry **0xFD** and belong to an object of kind 5 (a weapon), at his height within 2 (`PlaceStandard` 0x1ddcc0); the pair is asked for class **11**, the table family [C].
  So it is a table standing there; backstage has none, the locker door (class 11 too) is only carried or lying [L: weapon collisions not read one by one]. Room 30's 0xFD wall has no object: (262, 2).
* d = angle between his facing and the object's, 0..180: below 45 or above 135 -> **15740**; between -> **15750**.

### 17.3 Helicopter, act 12020 (`GmCharSync` 0x240060)
* 12020 is **taking over the hanging place**, not falling off. A man in 12510 (pole jump), higher than y -70 and within 20 in XZ of the hanging man: the hanging man drops
  (12503 at sub 111), the newcomer hangs in 12020 at sub 111, moves 1 an update per axis to the hang point, and below 6 squared distance goes on in 12001.
* A hanging man whose act becomes anything but 12000, 12001 or 12020 is let go **at once** (12503 at sub 111). Section N7 of the audit had this wrong.

### 17.4 The sandbag (room 32: `gmWallAct` 0x2f0ed0, `gmSandBagCheck` 0x2f2050)
* The bag breaks wall 430 by touch: a ball of radius 16, 10 above the wall's position, against the bag. Only while the push timer runs (about 60 updates after a push).
  No least swing. **One hit** each time, then 60 updates pause. The bag's second swing turns round with 0.75 of its power.
* Push strength: strike 2, running strike 2.5, weapon strike 2.75, whipped man 1.5, others 0.5; it falls by x 0.93 an update.
* The bag hits a **man** only with a swing sum above 18 and the timer **below 50** (`gmSBAtari` 0x2b4dd8; corrected 24 Dec, found by svr-fighter), and only one who stands, walks, runs or taunts.

### 17.5 The SmackDown meter on the training machines (`Training` 0x2b3190, `GmLvCheck` 0x2b37a0, `AddSmackdown` 0x1e5c60)
* The last 10 gaps between Cross presses count. **No gain before 10 presses.** Sum of the 10 gaps: below 80 updates one level up (0 to 2), 80 to 99 toward level 1, 100 or more one down.
  Five or more gaps of 1 update (a turbo pad): list cleared, no gain. 121 updates without a press: one level down; at level 0 he gets off.
* Each counted press: s = **2, 2, 4** at level 0, 1, 2 (5, 7, 11 x 100 / 240, cut off), then x speed / 2 (option: 4, 5, 6 or 7; x 5/2 more with rule byte 0x17), at least 1.
  Meter += that x 100 / max; max = **100, 95, 90, 85, 80** for 0, 1, 2, 3, 4 SmackDowns he already has. At 100: one SmackDown more, meter 0, SE 604.
* Square gets off. Any other act ends it: 12059, but **not** when he is in a pair (0x2b3204; corrected 24 Dec, found by svr-fighter).

### 17.6 The forklift pushes men (`CGmVehicleReflect` 0x26f620, `CReflect::Han` 0x1e0660)
Balls in the lift's own frame (x, y, z; up is -y):

| ball | centre | radius |
|---|---|---|
| 0 | (0, -8, 12) | 7 |
| 1 | (0, -9, -1) | 8.5 |
| 2 | (0, -8, -14) | 7 |
| 3, only with the crate loaded | (0, -12, -15) | 12 |
| 4 | (0, -12, -1) | 11.5 |

**Corrected 26 Dec** [C]:
* **Only balls 0, 1, 2 and the loaded crate's 3 push men.** Ball 4 and the thrown or lying crate's ball (8) carry flag 0x40, and `Han` drops those pairs when either side has 6 or more balls (0x1e0768 to 0x1e07b0); a man has 6.
* A man is moved by **0.1 x overlap** an update for each touching pair (overlap = both radii - distance), away from **the lift's origin**, not from the ball. 0.5 x overlap when `HicInTheGap`, which is false backstage.
* The walking factor (x 0.5 x 0.3) applies when the **other** side walks (acts 70 to 77). The lift never does, so a walking man gets the full 0.1 (this said 0.015).
* The lift is **no solid body** for men: no vehicle function adds its collision to the list. 2075 only gives the corner points its middle and wheels are worked out from at the start (corrected 27 Dec: it is no wall test). Its wall test: 17.34.
* **A lying man is pushed too, in full** [C, 26 Dec]: neither the pair loop (0x1deb08 to 0x1debb0) nor `Han` nor `SetCharHan` 0x1e0580 asks for lying; lying acts (441 to 452, 460, 471 to 482) have the same default state bits as standing ones.
  What stops it: collision off (+0x188 bit 0), +0x188 bit 5, no push-out (+0x18A bit 6), +0x18B bit 0; and two men of one pair act do not push each other.
  His balls are the same four, at the bones' real places (`CReflect::ActionLink` 0x1df470): neck point 0.8 of the way to the hips (r 3), hips (2.3), between the shins (2.7), and the root ball, which is only **2** in acts 441 to 452 and 471 to 482, on the floor.
  Lying that puts the first two within about 1 of the hips and the shins' ball 4 to 6 from the root towards the feet [computed from the poses].
* **The crate's ball does not rise with the forks** [C]: `SetBoxSpehre` 0x2fba00 writes the constants (0, -12, -15) and radius 12 or 0, at the start, at the drop and at the reload only; `CGmModelReflect::ActionLink` 0x26f540 turns them by the lift's own place and rotation, not by the fork's.
* **The falling and lying crate's ball** (`BoxThrowReflect` 0x2fba70) [C, 26 Dec]: a set of its own on the crate, r 8, flag 0x40, so not for men. It is there from the tip until the crate has faded to 48 of 128
  (+0x16C is the fade, not a clock): 98 updates PAL, 119 at 60. Its height is 12 below the crate's own origin, and that stays where the raised fork node was (20 up, 10.8 ahead of the lift's middle): **8 above the floor, always**, so it just rests on it (corrected 27 Dec, was 6).
  Ahead: the crate's root node plus 8, **away from the lift**. Only the node's place is taken, not its turn, so the 8 does not tip over with it. Ahead of the lift's middle as it stood at the tip [computed from act 86]: 18.8 at tick 0, 20 at 8, 26 at 16, 29 at 20, 36 at 26, **36.8 from tick 32 on**; the lying crate's middle is then about 38 ahead.
  The push goes away from the crate's origin, 10.8 ahead of where the lift's middle was at the tip.

**Loose weapons at the lift** [C from the code; not seen in play]:
* A loose weapon has push balls of its own (`CWeaponReflect` 0x20e520, 0x20e690): the PROP spheres, 1 to 5 of them, in every loose act alike (15160 in the air, with r at least 3; 15170 landing; 15000, 15010 lying). It is in the same list as men and lifts.
* No weapon has 6 balls, so nothing is dropped: **balls 0, 1, 2, 4, the loaded crate's 3 and the tipped crate's ball all push it**. 0.1 x overlap an update for each pair of balls that touch, level only, away from the lift's origin (from the crate's origin for the tipped crate).
* **It does not stop, bounce or turn.** Only its place is moved (`SetLocTrn` 0x1e02f0); speed, act, damage and the list of men it has hit stay, and touching the lift does not count as ground. The lift is no wall for it either.
  * One exception: **number 38, the soap** (`ReflectObj` 0x2e5180): from tick 15 of 15160 any push against its way turns the speed round on the push's larger axis, x 0.7 to 1.3.
* The pushes add up to more than the throw's 1.5 an update near the middle, so in effect it does not get through [computed, one ball, thrown from 10 up; `wplift.py`, `wpdrv.py`]:
  * from the front it comes down about 18 to 21 before the middle (22 to 25 with the crate loaded), where without the push it would end at 13;
  * from the side it is held back and slides off to the front or the back; one lying under the lift is moved out to the edge of the balls within about 40 updates;
  * a lift that drives over a lying weapon shoves it along and to the side, and passes it at last.
  * The driver sits inside the reach of ball 4: thrown from the side or behind the weapon's middle still comes within about 4 to 10 of him (without the push under 1 to 6), from the front not under 15.
* A weapon in the hand adds its balls to the man's (0x20ec54 to 0x20eca8), so he then meets the lift with those too.

### 17.7 The throw from the bike and the pull onto it: a blend
* **General:** every HCTP motion starts from the pose the man has and reaches its first key over that key's length. A first key at frame f takes 2f updates at 60 a second (PAL: 5/6 of it); at frame 1 it is there in the first update (17.36).
* 12088 and 12089, both men: 6 frames = **12 updates**. The pull 12087: 3 frames = 6 updates. 12090: 4 frames = 8.
* One exception (`BikeTrail` 0x229e00): the thrown man's root **rotation** is set just before the end, so it snaps. Root place and all other bones take the 12 updates.

### 17.8 The shake of key 86 (`CCamaraYurasu` 0x1b32c0)
13 updates, n = 0 to 12: the view moves up and down by **0.9 x cos(n x 67.5 degrees) x (1 - 0.07 n)**. Only from a synced pair act. The taxi's explosion uses the same shake.

### 17.9 Computer men: which table, which states
* **Order** (`SerchNextCommand` 0x268610): the room's list (ST30-ST35), then TM (3 and more men), then his own SM list (§17.27; **corrected 25 Dec: not SG01**). A general command (low byte 0) is then looked up in his own FM table.
* **1402 = he is being pinned** (HCTP's own name: `FallSare`); 1401 = he pins. **706** = big down (`DaiDown`), **707** = down after a SmackDown move (`SmackDownedDown`).

### 17.10 Computer men: the whip into a wall (command 0xA0A, `CComCmd_HThrow2Fance` 0x283be0)
* The direction comes from the **floor triangle he stands on**: files `/CHIT/S30` to `S35`, the material's colour: red = plane id, green = direction, 0 = none.
  F7 up-left, F8 left, F9 down-left, FA down, FB down-right, FC right, FD up-right, FE up: **that one direction, always**. **FF = up or down, half each.** It is pressed as the stick, so screen directions [L].
* No direction under him: no stick. Room 35 has none anywhere, room 33 only at the far pavement (z above 180: up), room 34 only below z 39.
* All 756 triangles with their codes: `E:\SvR2011 Work\hctp\rules\whip_dirs.csv` (from the disc: not for the repo).
* **How often:** §17.27 point 4 (**corrected 25 Dec:** 30% in rooms 30 to 34, not only 30; the 5% rows with key 401 never apply backstage).

### 17.11 Computer men: weapons, cardboard, helicopter
* **Pick up** (`CComCmd_PickUpNearWeapon` 0x27bca0, `IsWeaponHasFallen` 0x2639b0): the nearest weapon under 60 in XZ and at most 15 higher or lower, lying (15000, 15010, 15300), not type 23.
  Types 5 and 11 in 15300 count as 60 further away. Room 32: type 5 is out while wall 430 stands. Never in room 35, never on planes CA, CB, CE (the cage and what is under it).
  When and how often: §17.27 point 3 (corrected 25 Dec).
* **Cardboard 202** (`BackStageObjWall` 0x2c4300): called only while he **walks to his target** (`CComMacro_Walk2Target` 0x28cdb0): in room 30 with wall byte DA he takes 202's place as the point to go to: he runs there and strikes. No whip.
* **Helicopter, rule 2103:** its status is 2 or 3 and he is within 120 of (50, 0, 150). Then **30%** in three situations of every man's SM table (0% while it isn't there):
  he walks to a fixed point, waits, jumps on, and gets down after four points.

### 17.12 The player's target with 3 and more (`TransactionPre` 0x1e6700; closes 12.5)
Marker option, three settings:
* **0, automatic:** in a pair act the partner. Else, with the stick held: men in a 45-degree fan in its direction, in the same place, **nearer than 16** and nearer than the present target
  (present one under 20: nearer than 9 as well; under 10: nearer than 6 as well). Stick free: no change. A same-side man is never taken.
* 0 is the default (`SetDefOptState` 0x181f50).
* **1, manual:** R1 pressed = next man he can fight. **2:** R1 = next man of all.
* R1 held longer than 10 updates = the nearest man.

### 17.13 Gate 201 and the arena
re_doors.md section 3: they arrive at the arena's marker 200 (top of the entrance stage, about (0, -12, 288)), all of them; the same match goes on; an arena gate there leads back to 201.

### 17.14 The area camera's flag (15.5)
Settled: cleared at every act change (15.5). My earlier "it stays set" was wrong.

### 17.15 A hurt man: running, walking, lying (one more slowing found) [C]
* **Run:** as 16.1, no health in it. **Walk** (`ChgWalkDir` 0x1f0c50): 0.4485 an update along one axis, 0.322 on each of two (area camera: 0.39), times the same
  rating factor: 1 + 0.05 (r - 14), below 14 0.0214. **No health.** How fast the getting-up motion plays: no health found.
* **How long he lies does depend on it** (+0x280, updates; `AddHp` 0x1f4c90). Each hit adds **2 x (D + 30 n)**, the sum at most 800:
  n = how many of his 4 body parts are at 0 or below; D = 45 (30%), 55 (50%), 100 (20%); **a special always has 100** (bit 5 of byte 2; the bit in the table counts for nothing, it is cleared at each act's start and set only for a special: 17.24, corrected 25 Dec).
  So one on one every emptied part adds 60 updates a hit. With 3 or more sides: 2 x (1.5 D + 70 n). Men left over on his side: 2 x (1.75 D + 80 n). A computer man: all x 1.75.
  Attacks with 0 in the low 6 bits of byte 4 add nothing when called with kind 2.
* It goes down 1 an update. A new press (stick or the four buttons) takes 30 off with a chance of 2 in 256 (in the big down 1 in 256: `BigGlo` 0x1d1050 = motion block 1 of act 0 or 1, the same test as `DaiDown` 0x1d32c0, set by `ToDaiDown`; not "any act from 2 up", as this said until 24 Dec).
* A man in one of the weapon acts of `DQWeaponAct` (0x1d37d0) draws at least 55, when the rule forbids weapons (rule byte 0x1B, 0x1f5080). **Never backstage:** the byte is 0 and locked (0x80) in all seven
  backstage rules 0x10 to 0x16 (`g_defRule` 0x455ac0, 64 bytes a rule) [C].
* **Doubled by luck, in every match** (`ChkKo` 0x1f4a10; the K.O. option is asked only later, 0x1f4bb0). After each strike (`Ateta` 0x1d09b8) and each move's hit (`Da` 0x1c5584)
  by a man who is not his partner: a chance of (P x (1 + n) - m) in 100 (P = the hit's power, byte 3, low 6 bits; m = his weakest part, at least 0), and then 1 in 4:
  his lying time **x 2** (after the cap of 800, so up to 1600) and P x 2, which the finishing test below and a later cover then use. In the 10 minute match only for the holder.
  The other doubling (0x1c55a4) comes with a real K.O. and so only with the K.O. option on. It ends the match.
* `Da` on himself (a fall: the hitter is himself) ends before all of this (0x1c5558): no doubling and no 100. `Da` by another also sets the **hitter's** own lying time to 0 (0x1c5458).
* A finishing hit (`ChkFinish` 0x1f4760, only from `Da`): a chance of (P x (2 + 2 n) - m) in 100, then 100 more.
* With one part empty, +0x280 above 120 and luck he goes into the big down (`ToDaiDown` 0x1d31a0).

### 17.16 Rumble at objects and cars: pattern 34 [C]
* Pattern 34: 6 updates, played **twice** = 12 updates. Small motor 1 0 0 0 1 1; big motor 255 209 255 255 255 255 (of 255). It is what every hit he lands gives him
  (key 111 with 1), and ours has the same table: sub_823B4B48(man, 1).
* It goes to **the man whose body hits the object**, never to the others, and at an object only when all of this holds:
  he is **not striking** (`Dageki`, `DashDageki`, act 660 are out: he was thrown or ran into it), the object has an act for him and that act is **12014**
  (0x2EEE, number 1 to 5 at random). Objects with another act: no rumble. Same man, same object: not again for 60 updates.
* Cars: every stage of damage (both windows, bonnet, the last hit) gives it to the man who did it, also when he strikes or stands on the car.
* An object that flies into a man calls nothing here; he feels what his own hit act carries as key 111.

### 17.17 The 10 minute match: what happens at a fall (`Miteru` 0x1f8fe0, `CGame::MainLoop` 0x1f71d8) [C]
* **Play never stops.** The clock runs on, the pads stay live, no cut, no fade, nobody is moved or placed. In one update: result set, holder changed, result and the "beaten" marks cleared.
* **New holder** = the man who pinned, made him give up or knocked him out. All holder flags go to 0, his to 1; the mark (16.3) hangs over him from the next draw.
* **Where they are after a pin** (`TransactionCase` 0x1e9bcc): exactly where the pin was. Both leave it by the pin act's own later motion block, the same block for both:
  two blocks on after a three count when the act has it, else one on (the kick-out's). The beaten man's lying time is set to 0 there: he gets up at once.
* **Heard:** the referee's "three" (`FallSe`), then the bell three times, 60, 80 and 100 updates after the fall.
* **Shown:** the "3" of the count, then once the 2D notice for that kind of fall (`DispIronResult` 0x1f80f0: number 7 pin, 6 knock-out, 3 give-up). No name of the new holder. Its picture was not read.
  The camera of the count (`MakeFallCamera`) never comes backstage.
* At 36000 updates the pads stop, the bell rings, the holder wins.

### 17.18 A cover: how it is decided (`DownNage` 0x1ca230, `TransactionCase` 0x1e99ac, `CRef::Fall` 0x1f97b0) [C]
There is no meter. It is decided by his lying time (+0x280), one draw as the cover begins, and whether he presses anything at all.
* **As it begins** (0x1ca698): 15 times in 16, a lying time below 60 becomes 60 + 0..31. Then + 40 for each step of his health, all four parts together:
  76% or more 0, 63% 1, 51% 2, 38% 3, less 4. Then the finishing test (chance (P x (2 + 2 n) - m) in 100, P of the last hit): + **210** and the cover is **marked** (+0x176).
* **The count:** 1 after 10 updates, 2 after 100, 3 after 190 ((t + 80) / 90).
* **His time runs only once he has pressed any button since the cover began** (+0x230). Until then it stands still (+0x189 bit 1). Then 1 off an update, and 30 off by luck as in 17.15.
  At 0 he is out, at any count, marked or not, and also if he has not pressed (0x1e9ba4 looks only at the time).
* **At the three:** has he pressed anything and the cover is not marked, he **always** gets out at the last moment, whatever time he has left. While the count stands at 2 (updates 100-189, all 90 of them, 0x1f9954): the same by a chance of 3 in 256 an update, so about 65 in 100 are out before the three.
  So a man who presses is beaten only by a marked cover, and one who presses nothing always. After the three or a kick-out his lying time is 0.
* The other man lets go with Square (as the bit 0x80 elsewhere), when the two are more than 2 apart in height, and in the 10 minute match when the covered man is not the holder.
* A move that ends in a cover by itself takes its mark from its own last hit (`Da` 0x1c56a4), without the + 40 steps and the 210.
  What tells the two apart is the way in, no timer: `DownNage` runs only when a man grabs one who lies there (`Ateta` 0x1cfd3c). In a move with its own cover the two stay in the pair from the hit on.
* `CRef` +0x3C = 0 is the count without a referee, as above; backstage has none [L]. With one, his slaps count.
* **The computer covered, or lying** (`CComCmd_Recover` 0x2850a0 -> `CComPadAction::Recovery` 0x271230) [C]: it draws nothing about the cover and does not look at the count, his health or the mark. It presses the stick as a person would:
  * once an update, while (the match's play time, updates) mod 50 is below **N**, one of the four directions by chance (0x1000 / 0x8000 / 0x4000 / 0x2000), then nothing until the next 50. N goes by the difficulty (`ComLevel` 0..3):

    | state | Easy | Normal | Hard | SmackDown! |
    |---|---|---|---|---|
    | covered, or lying | 10 | 20 | 25 | 30 |
    | +0x2c8 bit 13 or 14 (not read which) | 10 | 25 | 30 | 40 |
    | in a hold (the other man's +0x189 state is 1), or he holds a man himself (bit 53; read for 17.21) | 10 | 20 | 30 | 40 |
    | +0x2c8 bit 2 (not read which); a button of the four is pressed with the stick | 5 | 10 | 15 | 20 |

    (`s_RecoverHitSpeed` 0x529510, filled from `/COM/WAIT` records 0x56-0x59 [C]; the level names are the menu's order [L].)
  * The 50 run on the match's clock, not from the cover, so his first press comes at the latest 40 / 30 / 25 / 20 updates after the cover begins, on average 16 / 9 / 6 / 4. **He always presses before the three**, so only a marked cover beats him.
  * A direction other than the last update's is a new press: about 8 / 15 / 19 / 23 new ones in 50 updates [L, from the chances], each with the 30 off by luck of 17.15.
  * In the port the 50 and N go in as they are, 60 updates a second, like every other update count (re_hctp_rules.md 5.4): the lying time and the count's 10 / 100 / 190 do too, and scaling one of them alone would change the odds.
  * Covered = in a pair with a man whose +0x189 state is 2 (`UpdateKindBit` 0x1d5538, +0x2c0 bit 56). While bit 30 of +0x2c0 is set he presses nothing (not read which state).

### 17.19 When the computer covers a man who is down (`/COM` SM / TM tables, `CComCmd_Fall` 0x282a60) [C unless marked]
He decides only when his last command is done (`SerchNextCommand` 0x268610). The row is found by the place, his own state, the distance and **the other man's state**; one draw of 100 then picks the command.
Command 0x704 is the cover. It is only in rows with game rule 0xA03 (rule byte 1 = 2, cover anywhere: all backstage rules).

**1. The chance, a decision, standing beside him (nearer than 14) with empty hands**

| the man lies | 1 on 1 (rule 0x10) and Slobber Knocker (0x3C): SM | rules 0x11-0x16: TM |
|---|---|---|
| **in the big down** (state 706: act 0 or 1, motion block 1) | **100** | **100** (TM has no row for it, so SM's is used) |
| **after a SmackDown move** (state 707: less than **250** updates since he was in one of the hitter's four special acts) | **100** | **100** (same) |
| any other way (state 700) | **5 / 5 / 10** | **5** |

* The same in every wrestler's table (52 of 52 assignments, SM and TM). **The level changes nothing here** (level byte 0x22 = none).
* **The three columns** (`GetGameProgress` 0x249430) are the only place where health comes in, by the loss of each of the **computer's own** four body parts:
  0 = no part has lost 31%; 1 = some part has; 2 = one part has lost 86%, or two have lost 61% each. It is also 2 when the **other** man's is 2 (0x249968).
  So 10% needs one of the two to be badly hurt; before that 5%, from the first second on. No minimum damage, no match time, no energy, no side he lies on.
* **The way to a sure cover is the big down** (`ToDaiDown` 0x1d31a0, as he comes to lie): his lying time is 121 or more, at least one body part is empty, and 1 in 2 (always with rule byte 0x1A set).
  Three more tests (17.22): he is not beaten, no special on him as he lies is still running, and P of the last hit is 2 or more. (Until 25 Dec this called P "a counter"; it is not one.)
* **Has he a SmackDown move in stock** (+0x2ac > 0), then on an ordinary down he does not cover at all: he does the special on the lying man (SM00 100%; most others 70% + 10 a level, else holds or pulls up). On 706 / 707 he covers.
* Target already beaten: he takes another target.

**2. What he does instead (ordinary down), and how he gets there**

| | strike him (0x500) | ground hold (0x700) | pull up (0x801) | the other pull up (0x802; from behind [L]) | cover | change target (0x10a, 0x10b) |
|---|---|---|---|---|---|---|
| SM00 | 15 / 15 / 10 | 40 | 25 | 15 | 5 / 5 / 10 | - |
| TM | 15 | 35 | 25 | 10 | 5 | 5 + 5 |

  (Strike, hold and pull up differ a little by wrestler, the cover never. No taunt in these rows.)
* **With something in his hands he never covers:** within 14 he lets the weapon go first (0x2203, 100%), then decides again.
* **Farther away he does not choose a cover, he goes there first** and decides anew beside him. Big down / after a special: up to 35 he walks, 100%; beyond, walk 50, run 50.
  Ordinary down, up to 35: walk 60 / 65 / 70, back off or circle 20 / 10 / 0, run 20 / 25 / 30; beyond: walk 45, circle 10, run 45.
* **The cover itself:** he turns to the man, waits **25 updates**, walks on until he is at the right spot, then presses the grab with the stick down. Not at once.
  Dragging to the middle first is for the ring only.
* After most commands there is a wait before the next decision, `/COM/WAIT` by rule and level: 15 / 0 / 0 / 0 for rule 0x10 and 0x3C, 30 / 5 / 0 / 0 for 0x11-0x16 (Easy .. SmackDown!) [L that the four bytes are the levels].

**3. Backstage, more people, walls**
* Backstage has no chances of its own: it is the row above. The room lists ST30-ST35 have no row for a man who lies there in the ordinary way.
* The place must be "same floor": height difference below 20 and at most one step between their areas (+0x1fc < 2) [L]. **No test for a wall** in the choice.
* 3 or more: the flat 5 of TM. And (`ThinkAction` 0x265d8c, all rules with a cover except 0x10): **when an enemy other than his target is covering somebody, he drops everything and makes the nearest such man his target, always.**

**4. When he gives up**
* Before the grab (`IsAbortChek` 0x271430, `IsTimerStatCheck` 0x2719c0): the man is **up again** (standing); **300 updates** have gone by; there is no target; he himself is in a state in which he cannot act [L].
  It also ends without a cover when one of the two is out, or the man sits in a corner.
* While covering (0x2677ac): he lets go (Square) when **his cover does not count** (the man is out, or in the 10 minute match not the holder) or **another man's cover began before his** [L for "before": it takes the one with the largest count, `FirstFalling` 0x2c2d80].
  Nothing else: no timer, and he does not let go because somebody comes near.

### 17.20 The special meter in backstage matches [C unless marked]
**It fills there exactly as in the arena.** `AddSmackdown(man, n)` (0x1e5c60) has no test of the place (+0x172), the arena or the match.
Fields: +0x2B4 meter 0..99, +0x2AC specials in stock, +0x2B0 the most he can hold, +0x2B8 specials earned so far (stops at 4).

**1. The amounts** (whole numbers, each step cut off)
* a = n x 100 / 240. Then a x speed / 2, speed = 4 / 5 / 6 / 7 by a save option (`GetSmackSpeed`, save +0x45513, 0..3 into `tblAddSmack` 0x418f38). **A new save has 1, so speed 5** (`SetDefOptState` 0x181f50, byte 9); the menu's name is SMACKDOWN ICON CHARGE SPEED [L]. In a Slobber Knocker (rule byte 0x17) a x 5 / 2 instead. At least 1.
* While the stock is not full: meter += a x 100 / {100, 95, 90, 85, 80}[specials earned], so each one earned makes the next cheaper.
* At 100: meter 0, stock + 1, sound 0x25C. What was over 100 is lost. With a full stock nothing is added.

| who gets it | n |
|---|---|
| the man whose strike or weapon hits (`SetDamage` 0x1cc034) | the damage dealt, all four parts together (point 3) |
| the man whose move hurts (`Da` 0x1c54fc); nothing when it is himself who is hurt | the same |
| he grabs a man who is in the air (`NageKuuYarare` 0x1c58d8; corrected 26 Dec, 17.31) | the damage |
| taunts, acts 7000-7009 and 9000-9999 (0x1f5800) | the taunt's tick / 16, **once, on its last frame** (point 3) |
| the training machines | 17.5 |

The man who is hit gets nothing. Start: meter 0; stock and maximum come from the select record (+0xD, +0xC): **0 and 5** in an exhibition match (point 3). A Slobber Knocker newcomer: stock 0, maximum 2 (0x1fb8c0).
**Doors:** no gate code writes any of the four fields. He keeps all of it.

**2. Doing the special** (`Chk_SmackDown` 0x1e3470)
Needs a target, stock of 1 or more, and the special key (+0x1DC bit 4); without the key only the prompt shows. Both men in the same kind of place (+0x172 equal), so it works backstage. Nearer than 20 (25 for the running ones), height by `TakasaChk`. Costs 1 of the stock.
He has two special slots (move table 8 and 9). The move's number says what state the target must be in:

| the target | move numbers | backstage |
|---|---|---|
| standing dazed, from the front | 4700-5299 and others | yes |
| standing dazed, from behind | 5500-5649 | yes |
| lying, the upper body side | 5950-6099 | yes, but not 5950, 5970, 6000, 6001, 6005, 6007 |
| lying, the legs side | 6100-6249 | yes |
| lying, ring's middle | 6250-6269 | no |
| while he himself runs | 3300-3499, 4550-4699 | yes |
| dazed or sitting in a corner, on the ropes | 5650-5897 | no corner or ropes there [L] |
| 6270-6299 | | no (0x1e3e20) |

The ones marked "not" need the ring's middle and are refused when either man has +0x172 (0x1e3ae8). The function's last part (dives and weapon specials, which do work backstage): 17.25 point 3.
* An ordinary standing man who is **not dazed** cannot be given one from the front.
* **Reversal (corrected 26 Dec):** `Kaeshi(target, 2, 0)` (0x1c4f60) wants **both** guard buttons (L2 and R2) and the ordinary window: 18 to 6 updates + half his ability byte. The fixed 30 that stood here was wrong: two arguments mixed up. It asks for no stock; the man whose special is reversed pays his 1 all the same. All of it: 17.31.
* **The COM:** beside a lying man 70 % + 10 a level (17.19); beside a dazed man up to 100 %, by the wrestler's table.

**3. Four details (25 Dec)** [C]
* **Taunts.** `ChkAddSmackdown` is called from the motion's own event keys 0x58 and 0x59 (`SetAttr` 0x1b3bf8, 0x1b3c70), the keys that end an act. It is not called in every update.
  In the motion banks 249 of the 279 records 9000-9733 have key 0x58, 243 of them on the last frame and 3 more one frame before it; none has 0x59. So the points come once, when the taunt has played to its end; a taunt broken off gives nothing.
  n = the tick there / 16 = length in data frames / 8. The middle one is 99 data frames: n 12, which at speed 5 is 12 points with no special earned yet. Range 1 to 40.
  The 30 without the key give nothing themselves: 9000-9015 and 9051-9060 (some of 9000-9015 also have a record with the key), 9034, and 9513, 9551, 9622, whose last frame has a jump key.
  Acts 7000-7009 pass the test too, but the disc's banks have no such motion (a created taunt? [G]).
* **Stock and maximum at the start.** `InitInfo` (0x130718, 0x130734) and the select screen (0x286fbc) set stock 0 and maximum 5, the same for every man and every exhibition match type; `SetCommon` (0x130f5c) copies them.
  The player can set both from 0 to 5 per man on the select screen's SMACKDOWN ICONS page (`SetSDIcon` 0x28a690). The Slobber Knocker sets 5 and 5 there (0x24e7a4). Season matches fill them on a path of their own.
* **The damage** is the sum of the losses after the ability percent (`AddHp` 0x1f4f74-0x1f4fcc): per part hit, damage x percent / 100, cut off, at least 1 when the move's figure for the part is not 0.
  It is added up **before** the part is stopped at -100 (0x1f4ff0), so an empty part counts its full loss. Only the parts the hit names count.
* Nothing is added when the man hurt is a referee (`IsHebner`) or, in `SetDamage`, the hitter himself.

**4. A special pays like any other move, but it hurts far less than 100** (svr-fighter's question of 25 Dec) [C unless marked]
* **No exception for it.** Between `Da`'s `AddHp` and `AddSmackdown` there is only the test for himself and the referee. Key 0x56 (0x1b41f0-0x1b4260) asks for no act number. +0x23C = 600 changes P and two bits (17.24), never the four damages. `SmackDownStart` / `SmackDownType` are not read there. Read again to the end on 25 Dec: `AddHp` is the one function that deals it (four callers), a part's loss is record x ability percent and nothing else (x 1.5 in a Slobber Knocker); its random part goes only to the lying time; `SetDamage` hands a strike's or dive's record on as it is, so the height of a dive counts for nothing; `JumpActDouki` copies the record unchanged. The one factor near it is the **weapon's** (x 3 x its own, 13.4; at most 31 a part), which the specials with a weapon in hand (15261, 15271, 15281) get like any swing.
* **The disc's numbers**, all four parts together, before the ability percent (at most 85 % more or less):

  | moves | lowest | middle half | middle | highest |
  |---|---|---|---|---|
  | what the 169 records have in slots 8 and 9 | 4 | 16-20 | **18** | 32; one dive 44 |
  | their own grapple moves, all slots | 1 | 10-14 | **12** | 22 |
  | strikes 3000-3299, sum | 1 | 12-18 | 17 | 23 |
  | strikes, hardest single part | | | **7** | 12 |

  A strike loses only the parts its hit names, so its single part is nearer to what it pays [L].
* One damage key in each paired special. Twelve can go on into act 6422 or 6423, which has a second key and no record, so they may pay twice [L]. Holds pay once, at the end (17.21).
* **So at speed 5 the middle special gives 17 points of 100**, the hardest paired one 32. It never refills itself in one hit, short of the hardest dive with the full ability percent and four specials earned.

**5. A dive or a blow: the struck part, or all four?** (svr-fighter's question of 25 Dec) [C unless marked]
It goes by what the touch becomes, not by the act's number. `Ateta` first asks `DoukiWaza` (0x1ce4f0): has the act a **two-man form for a man in this state**? If yes, both play it and its damage key 0x56 takes **all four parts** (`Da`). If no, `SetDamage` takes **the struck part only**. So the same act can do either.

| form (sub act) | when | which acts have it |
|---|---|---|
| 10 | he stands and is met from the front (+-67.5 degrees), not in the air, not already reacting, by one kind of hit | the running blows 3300-3499 mostly (59 of 93), 31 of 138 of 3000-3299, one dive |
| 20, 22, 25 | dazed in the corner or on the ropes: not backstage | 3300-3499 |
| 30 / 40 | he lies **on his back**, nearer than 12, by side | 24 of the dives 3500-3699, 2 of 3700-3849. 15 of the 24 hurt in act 1332 that follows, with the dive's own numbers |
| 50 | he stands, met from the front, the diver higher | 14 of 3500-3549 |

* All need the same kind of place. A guard press can turn it round.
* **Dives 3700-3849: struck part only, 16 of 19.** The other dives without a fitting form too, for instance on a man who lies on his face.
* **Stomps and elbows at a lying man are 3850-3939** (slots 0x38 on, `Dageki`; running 0x5B [L]), not 3300-3499. None has a two-man form: struck part only.
* Middle values head / body / arms / legs of the acts that hit one part: 3000-3299 7 / 7 / 3 / 1, 3300-3499 about 10 / 7 / 6 / 1, 3500-3549 11 / 11 / 6 / 1, 3550-3699 1 / 12 / 1 / 1, 3700-3849 12 / 12 / 6 / 1, 3850-3939 7 / 7 / 7 / 7 (9 at most). Running blows in the two-man form: 9 in all in the middle, mostly on the head.

### 17.21 Submissions in backstage matches [C unless marked]
**1. Starting one.** There is no submission button of its own. The ordinary **grapple button** on a lying man (`DownNage` 0x1ca230) does the ground move for the stick's direction and the side he stands on (move table 0x29 + direction upper body, 0x2E + direction legs). Stick down is the cover. It is a hold when the move in that slot is one: **41 moves in the motion banks have a struggle**.
No test of the place, except that both must be in the same kind (+0x172), so it does not differ backstage.

**2. The struggle** (`OpereteSubmission` 0x2f7340, each update in phases 103-105)
* **Meter = 8 x health % + 100** of the held man's part the move attacks most (its largest damage): 100 with the part at 0 %, 900 at 100 %. 0 = he gives up, 1000 = he is out.
* A **new** press counts: any stick direction or face button (+0x1DA & 0xF0F0). Holding does not. Each press is worth the man's **submission ability** (at least 1), for the holder and the held man alike.
* Help near the end: holder + 2 while the meter is under 250, + 1 under 500; held man + 1 from 750, + 2 from 876. The help is added to the worth of **each press**; an update without a new press counts 0, help included (0x2f75dc, 0x2f7600). So with nobody pressing for 8 updates the meter stands still.
* Each man's last **8 updates** are added up and compared: the holder's larger = meter - 1, the held man's larger = + 1, equal = it stays. So it moves **1 an update at most**, however fast they press.
* **It ends by itself** after more than max(60, 30 x the holder's submission ability) updates: the held man is let go.
* So a tap needs a start meter no larger than that time, even with a held man who does nothing. The ability runs 2..20 on the disc (arithmetic from the numbers above):

  | holder's ability | up to 3 | 5 | 10 | 15 | 20 |
  |---|---|---|---|---|---|
  | longest hold, updates | 60-90 | 150 | 300 | 450 | 600 |
  | a tap only when the part has at most | never | 6 % | 25 % | 43 % | 62 % |

  With a healthy part a hold is damage only. A held man at 100 % is out after 100 updates of being ahead.
* **Giving up:** at 0 at once and always, when rule byte 7 is on and the place counts (rule byte 1 = 2, all backstage rules); not between partners; in the 10 minute match only a held man who has the mark (the same test as for covers) [L].
* **Damage once, at the end** (`SetSubmissionDamage` 0x2f6fe0), however it ends: the move's four part damages x (128 - (meter / 10) / 2) / 100, so 1.28 at a tap, about 0.78 at an escape. It feeds the holder's special meter like any move.
* After it: the held man's lying time (+0x280) is **0**, so he may rise at once; the holder cannot be hit for the act's rest (+0x188 bit 2).
* The rope break and the crawling (phases 102, 104, 105) are off when +0x172 is set. The rope mark on the gauge is 101 = off.
* A move that is a hold can also bring a tap by luck through its ordinary damage keys: `Da` 0x1c55e4 → `ChkGiveup(.., 0)`, only for moves with the submission flag. The chance rises with each part at 0.

**3. What frees him**

| | |
|---|---|
| a third man strikes the **holder** | **nothing**: `Ateta` (0x1cfb24) drops every hit on a man whose +0x189 state is 1. No damage, no reaction. |
| a third man strikes the **held man** | no such test: he takes the ordinary hit (damage and act). His new act takes him out of the pair (`ExAction` 0x1bfc60 → `DelSync`); the holder then drops out of his own act [L: the branch at 0x1e8d18 does that for a man whose pair is gone; not followed for the hold's phases] |
| compare the cover (state 2) | there a hit on the man who covers lets the other go (+0x364 = 2) |
| a wall or a prop | nothing found in the struggle's code. |
| room 31's crates | they hit both; only the cover has an exception (0x2a6fe8), so a man in a hold gets act 340 |

State 1 is set as the hold's act starts and cleared when the struggle ends (0x2f7a78).

**4. The COM**
* **Taking a hold:** beside a lying man, group 0x700 (ground move) is 10-50 % by the wrestler, most often 40 (TM rules most often 35). Which ground move is a second draw: only **ten** of about 50 wrestlers have a "submission" pick (0x708) in the ordinary rows: eight with 50 %, one 40 %, one 85 %. For them that is roughly 1 in 5 decisions, against 1 in 20 for a cover. The others draw a direction (35 / 35 / 30) and get a hold only if that slot has one.
  0x708 (0x2904e0) picks at random among those of his four ground slots that are holds.
  In a submission match (rule type 0x49 or 0x4A) 0x708 is 85-90 % for all.
* **In a hold:** the same for the holder (+0x2C0 bit 53) and the held man (bit 54): `Recovery(2)`, 17.18: random directions in N of every 50 updates, **N = 10 / 20 / 30 / 40** from Easy to SmackDown!. The level changes nothing else in it.
* So two COMs are even but for the ability and the help, and the clock decides most holds. [L]

### 17.22 The big down: its last three tests, how he lies in it, how he gets up [C unless marked]
**1. The tests of `ToDaiDown` (0x1d31a0)**
* **+0x30 of the health object is P**, the finishing value of the **last hit** (17.15; attack record byte 3, low 6 bits). It must be **2 or more**. It is not a counter:
  each hit writes it anew (`AddHp` 0x1f5428; x 1.5 for a Slobber Knocker newcomer), it doubles by `ChkKo`'s luck (17.15), and it goes to **0 as he starts to get up** (acts 20 / 21, 0x1da4d4).
  So it limits nothing by number: the big down can come again after every hit that is hard enough.
* In the attack table (`tblDefAtk` 0x413450, 1907 records): P is 0 in 849, 1 in 233, **2 or more in 825**. A special and a weapon swing each add 10, so those always pass (exact conditions: 17.24).
* Going into it raises P by **10 x empty parts**. So a cover then is marked (17.18, chance P x (2 + 2 n) in 100; the weakest part is 0) at least **48 in 100 with one part empty**, always with two. That is what the big down is for.
* **+0x174**: he is beaten (`SetDead` 0x1f8828: pinned, gave up, knocked out). Then no big down.
* **+0x192 bit 7**: a special done on him **as he lay** is still being played (`CDownKotei` 0x1e29d0, made by `Chk_SmackDown`; it goes when the other man leaves that act). While it is set he does not get up either.
* The test runs as he comes to lie: act 0 or 441-452 → act 0 (not when he comes from act 430); act 1 or 471-482 → act 1 (not from act 460). He is put into block 1 **at once**, without playing the act 441-482 to its end.

**2. How he lies: act 0 (on his back) and act 1 (on his face), motion block 1** (joints computed on Hogan's skeleton, 10 cm units [L])

| | block 0, ordinary down | block 1, big down |
|---|---|---|
| act 0, back | 339 frames; turns about, one knee up (5.4), a hand up to 5 | **40 frames; flat on his back, arms and legs spread** (hands 6.7 to each side, feet 5), **nearly still**: no joint moves more than 0.7 |
| act 1, face | 99 frames; one arm by the head, hands move up to 2.4 | **37 frames; flat on his face, both arms stretched out past the head, legs spread**, no joint moves more than 0.3 |

* Both loop: act 0 from frame 8, act 1 from frame 6 (the last frame is the same pose as that one). A frame is 2 ticks.
* It does **not** make the lying time longer. (Rule byte 0x1A does, x 1.5; it is 0 in all seven backstage rules and in 0x3C.)
  What differs is that a press takes 30 off half as often (17.15), so he lies longer.

**3. Getting up**
* No motion of its own. At lying time 0: act **20** from his back (block 0, 23 frames), act **21** from his face (47 frames), as from any down (0x1ea000, 0x1ea12c).
* With the stick held he rolls up instead (`OkiKorogari` 0x1e59a0): one of acts 24-27 from his back, 28-31 from his face, by the stick's direction.
* Act 20 has a block 2 (88 frames, starts flat with one knee up). It is used only by a wrestler whose number / 100 is 72 (0x1da500; name not looked up).

### 17.23 A man's height factor, and where his hands and feet go (svr-fighter's question of 25 Dec, the bike's grips) [C unless marked]
**Short:** HCTP scales the whole man by his own factor, on the motorbike and the forklift too. Undertaker's is only **1.037**.

**1. The factor**
* `+0x164` = record word +0x112 / 4096. The records are M.PAC group CHAR entry ALL, 368 bytes each; `CreateGameChar` 0x1fba44 reads it. A created wrestler has a second one, +0x168, for the root only when the foot correction is off; 1.0 for everybody else.
* Values: Trish 0.879; Stephanie, Victoria 0.905; Rey Mysterio 0.911; Tajiri, Eddie 0.937; Rob Van Dam 0.947; Benoit 0.953; Jericho 0.958; Michaels 0.963; Angle 0.969; Flair 0.979; Edge 0.990; Cena 0.995; Booker T 1.000; The Rock, Triple H, Orton 1.010; Austin, Lesnar, Goldberg 1.016; Test, Batista 1.031; **Undertaker 1.037**; A-Train 1.047; Hogan 1.053; Kane 1.068; Big Show, Nash 1.095.
* It multiplies the model once, when the man is made: every bone offset (`MakeInvertMatrix` 0x14fc00) and every vertex (`ScaleVertex` 0x14fdf0). Weapons, bike and cart have none.

**2. The root**
* Only its **height** in the motion is multiplied (`TransChg_Y` 0x1b5910, called at 0x1b6880); sideways and forwards are not. The multiplier moves to a new value by a fifth of the gap an update.
* Which one: normally his own; 1.0 if key 64 says 1; his partner's if key 64 says 3.

**3. Hands and feet (`CCharIK`; key 64 = `40 m a b c d`: m the root, a b the hands, c d the feet)**
* A plain skeleton of factor 1.0 plays the same motion beside him (`CDmyBone`; upper arm 2.5, forearm 2.636, wrist to hand 2.85). Each hand and foot is then moved, by bending arm or leg, to where that skeleton has it, enlarged by a factor:

| value | hand or foot goes to |
|---|---|
| 0 | no correction in a match (0x1b9090): the turned bones as they are, his own size |
| 1 | the place on a body of factor 1.0 |
| 2 | the place on a body of **his own** factor |
| 3 | the place on a body of his partner's factor |
| 4 | the place at factor 1.0, its height above his base times the partner's factor |

* **Every act starts with 2 for both hands and both feet and his own factor for the root** (0x1d92cc; flags +0x188 are taken anew from +0x190 at 0x1bfc68). Key 64 changes it. A change is spread over about 10 updates.

**4. Which acts have key 64**
* **Bike 1900-1909: none. Forklift 12080-12091 and the bike's drag 12087-12089: none.** So: his own size. No function of the bike or the vehicles reads the factor. A man put on the bike is not moved for it.
* So on the bike the wrists are at 10.8 x factor [computed]: 9.8 for 0.905, 11.2 for Undertaker, 11.8 for Big Show, against grips at 10.9. **HCTP has a gap of its own, about 0.3 for Undertaker, 0.9 for Big Show, and about 1.1 too low for the smallest.**
* Room acts at size 1.0 throughout (1 1 1 1 1): 12006, 12007, 12016, 12028, 12069, 12517, 12572. There the men are placed against scenery, and the root and limbs are those of factor 1.0.
* **Weapons:** both hands at 1.0, root and feet his own, in 15020-15080 of type 3 (chair) and in 15020 of type 15 (TV and box). So a tall man's hands stay on the weapon, which is not scaled. Type 11's strikes: 0 for the hands. The cart (type 4): none, his own size.
* Many paired moves use 1, 3 and 4 (425 motion tracks have the key in all).

### 17.24 P, the finishing value: what goes into it and when (svr-fighter's question of 25 Dec) [C unless marked]
**1. Made at the start of the act, not at the hit.** `CCharExSetAtk` 0x1d7a00 runs once when an act starts (called from `JumpAct`; only at +0xAC 0 or 1).
It copies the act's 12 bytes from `tblDefAtk` to the man's +0x398 and changes them there; P = +0x39B, low 6 bits. **An act without a record changes nothing**: the old values stay, with what was added.
After a turn-over (act 1000, 1050, 1100 or 1150, now or as the act before) the record is taken as it is: no bonus.

| step | when | P |
|---|---|---|
| record | the act has one | 0 to 31. **Weapon swings 15110-15160, 15250, 15251: 6.** 15121: 14. 15261, 15271, 15281: 30 |
| special | +0x23C is exactly 600 (point 3) | + 10, no cap. It also sets bits 2 and 5 of byte 2 (bit 5: always 100 lying time) |
| weapon | `DQWeaponAct` 0x1d37d0 is true (point 2) | + 10, at most 31 |
| rule | rule byte 7 set, bytes 1 and 2 both 0, bit 6 of byte 2 | + 5. **Never backstage** (byte 1 is 2) |
| out of play (+0x173), except in acts 2400-2599 | | 0. Not one on one |
| his own moves 0x73, 0x74, 0x75 (move table; names not looked up) | act = one of them | + 5, at most 31 (0x1da46c, after all the others) |

Before all this bits 2 and 5 of byte 2 are cleared (0x1d7a74), so what the table has there never counts.

**2. The weapon + 10 goes by the act number only**, not by "holds a weapon": 15110-15159, 15250-15252, 15260, 15261, 15270, 15271, 15280, 15281, 15290, 15291, 15550-15554, 15560-15564.
* So a chair swing (15120) has **16**, 15121 24, 15251 16, 15150 on a lying man 16, a special with the weapon in hand **31**. 15111, 15116, 15131, 15141, 15252 are without a record or in the list without one: they keep the swing's 16.
* **Not** in it: 15160 and 15300 (loose weapon), 15470-15490, vehicles.
* **Thrown weapon, or one that falls on him:** the victim counts as his own attacker (13.10), so P = what is in **his own** +0x398, from his own last act with a record. The weapon adds nothing.
* **Objects that make him play an act** (`CheckAttack` 0x199514 sets the hitter to himself): the record of that act: locker 12071 and shower 12086 have 3, electric box 12079 has 6.

**3. The special + 10**
* `Chk_SmackDown` writes +0x23C = 600 and +0x240 = the move's act just before the jump, in all 15 places: every kind of special, also from a corner and with a weapon. There is no other writer, so a stolen one gets it if it is done through there [L].
* While he is in that act it stays 600. Once he is in another act it counts down by 1 an update (0x1e6414). So the act that **directly** follows still sees 600 as it starts and gets the + 10 too, if it has a record; a later one does not.
* A **reversed** special never gets it (`Chk_SmackDownKAeshi` leaves before 600 is written).
* A hit he takes while his special's time runs sets his own +0x23C to 0, unless that hit is a special itself (0x1f552c).
* In a paired move both men's 12 bytes are exchanged once, as the pair starts (`JumpActDouki` 0x1e4e8c, to +0x3E0). **Every hit of the move uses that copy**, so each has the + 10, not only the last.
* Both together: only the specials with the weapon in hand: 30 + 10 + 10, capped to 31.

**4. Who sees it.** `AddHp` 0x1f5428 writes it to the victim's health object; it was complete long before. So `ChkKo` (strike `Ateta` and move `Da`), `ChkFinish` (`Da`), the big down and a later cover all see the full value.
Four empty parts and a chair swing: ChkFinish 16 x (2 + 2 x 4) = 160 in 100, so a cover is **always** marked. With one part empty 64, with none 32 less his weakest part's health.

**5. Back to 0** (all writers of it read)
* As act **20 or 21** starts (0x1da4d4). **Not** by the roll-ups 24-31 and not by being pulled up: P stays until the next hit writes it anew or he gets up by 20 / 21.
* In `Da` when a hold's victim is at the ropes (`RopeBreak`, 0x1c5398; lying time 0 as well).

**6. His own fall** (`Da` with himself as the hitter, 0x1c53cc): `AddHp` **does write P**, from his own +0x398, before `Da` leaves. So after a missed dive a cover and the big down go by the dive's own P (records of 3500-3849: 0 to 20, mostly 9 or 12; + 10 if it was a special).
If the act he falls in has a record of its own, that one. No doubling, no 100 more, no mark.
A man grabbed while he is in the air (`NageKuuYarare` 0x1c587c; 17.31): fixed record 0x412ad0, P 0.

### 17.25 Grapples backstage: every man's own moves (svr-fighter's question of 25 Dec) [C unless marked]
**Yes: a man plays the moves of his own table in rooms 30-36, as in the ring.** Nothing in the way from the button to the move asks for the room or the backstage rule in order to swap a move, and there is no "one throw for everybody".
Read: `MakeNageType` 0x1e1f40, `Nage` 0x1c7f90, `DashNage` 0x1c9d70, `DownNage` 0x1ca230, `GetWazaTbl` 0x1e4ca0, `CCharProp` 0x1cd980 (copies the table; its swaps need rule bytes 4, 9, 0xE or 0x29, all 0 in rules 0x10-0x16). "One throw for everybody" (12225) is 2011's rule, not HCTP's.

Direction d: 0 = stick let go, 1-4 = the stick's four directions (+0x3B0 / 2 + 1). Slots are places in his move table.

**1. Which slot**

| the grapple | d = 0 | d = 1-4 |
|---|---|---|
| standing, from the front | whip (800) | 0x0A + d: the **hold** (4848, 4923, 4929, 4844 ...; nearly the same for everybody) |
| again out of the hold (`CaseGr` 0x1f3700: from update 5, the hitter only) | whip | first direction 1: **0x0F + d**, 2: **0x13 + d**, 3: **0x78 + d**, 4: **0x7C + d** = his 16 own moves |
| from behind | whip | 0x1F + d |
| from behind, the target dazed | whip | 0x24 + d |
| the target runs at him | 0x5F | 0x5F + (1, 2, 1, 2) |
| he runs (`DashNage`) | target dazed or running: 0x56 + ..., from behind 0x5D, 0x5E when dazed; otherwise the fixed 4575 / 4572 | |
| on a lying man, upper body side | pulls him up | 0x29 + d |
| on a lying man, legs side | pulls him up | 0x2E + d |

* The whip for d = 0 comes before the table is used, so slots 0x1F and 0x24 do not matter there.
* In the hold: grapple again = one of the 16; strike = a blow, the hold ends; the other man's guard = 883 (he gets out); hitter's fourth button = 802.
* A dazed man from the front: the same row as a standing one, with the first direction choosing the hold.
* Reversed: act 903 or 808, or the reversal belonging to that move if it has one; whip 801.
* `GetMochiagaranAct` 0x1ce3f0: a target at least 2 weight classes [L] heavier than the hitter: 293 of the moves (the lifts) become a failed lift. The same in the ring.

**2. What is changed outside the ring, by one test (+0x172 not 0)**
Only the moves **6250-6299** (made for the ring's middle):
* standing: **4819** instead (0x1c9cb8);
* on a lying man: he pulls him up instead.
Only 10 of the slots looked at (0x10-0x17, 0x29-0x32, 0x79-0x80) hold one, in eight records; Rey has three. As a special they are refused (17.20).

**3. Specials** (slots 8 and 9): his own, 17.20. On a dazed man from the front and from behind yes; on a lying man yes, both sides, less the six numbers there; while he runs yes. Not: 6250-6299 and those for a man in the corner or on the ropes. **New, 17.20 had left it out:** his own **dive** as a special, moves 3500-3699 (`Chk_SmackDown` 0x1e437c-0x1e46d0; 32 of the 338 special slots in the 169 records hold one). Backstage it goes from any edge where the ordinary dive goes (`DiveDageki` 0x1d60f0, 3.4): he walks or stands at the ready (WalkFight or act 1600), is more than **8 higher** than the target (6 in act 1600), nearer than 35 + 0.6 x the difference. Then:
  * 3500-3549: target standing **dazed**, distance 10 to 40; he is held dazed (lying time 1000);
  * 3550-3699: target **lying**, distance 10 to 45.
  The height test of the ring (y -20) is skipped when +0x172 is not 0.
  * With a weapon in hand of kind 3 or 14 (+0xA8 [L]): the weapon special in slot 6 or 7 (15271 for nearly all; kind 14 always 15261), dazed target from the front, nearer than 20. Backstage yes.

**4. Corner and rope moves.** Their rows are asked only when the target is in a corner, on the ropes or on the apron, and all those branches need +0x172 = 0. There is no replacement: backstage a man never gets into these states, so the ordinary rows above are used.

**5. Near a wall.** **No test before the move.** `Nage`, `DownNage` and `DashNage` look at height (4, 3, 3), the kind of place and both men's states, nothing about free space. The move just plays; a push out of a wall during it is handed on to the partner in x and z (`SetLocTrn` 0x1e0418), so the pair moves as one and stays together.
The one exception looks at the place: room 31, on the trailer's roof (`NageParking`, 10.5), any grapple move that reaches the end of `Nage` becomes 12524 at the edge. The throws into objects (section 14) are the whip's, d = 0, not the moves'.

**Not read:** the names of the moves; whether a hold ends by itself in a small push [L: by its own motion].

**6. The spec for the port** (coordinator, 25 Dec, by the user's standing rule that HCTP's own behaviour decides)
HCTP **lets every man use his own moves** backstage; it does not replace them. So in HCTP rooms with "normal moves" **OFF**:

| what | in the port |
|---|---|
| grapples from the front, from behind, on a stunned man, running, on a lying man (both sides) | each man's own 2011 moves in those slots; never 12225 in their place |
| own finishers: stunned man from the front or behind, lying man, running, dive from an edge | his own 2011 ones |
| moves and finishers that need a corner or the ropes | not possible: there are none. No substitute move |
| moves made for the ring's middle | HCTP changes only its numbers 6250-6299 (standing 4819, lying: pulls him up; as a finisher refused). Which 2011 moves are of that kind is not known here; none is to be limited by guess |
| near a wall | no refusal before the move; the pair is pushed out together |
| whip, throws into objects, 12524 on the trailer's roof | stay HCTP's |
| covers and kick-outs | HCTP's rule (17.18), no meter |

**ON** = 2011's full normal move-set with its own pins and meter: the user's own addition.
The buttons are 2011's; HCTP's two-step hold (4 x 4) is told above as its rule, how 2011's slots are reached is svr-fighter's to say.

### 17.26 Crate 207: running in by himself, from the first update (svr-fighter's question of 25 Dec) [C unless marked]
**1. When it takes him** (`CheckHammer` 0x26c040, called from `CGmShutObject::MyAction` 0x2a5470)
* Only `Dash` (act 50, 51, 12022 or +0x18D bit 6) and his yaw (+0xD4) 150 to 210 degrees from the crate's; before it his root within 5 of zone 2053. **No act frame, no speed, no distance run.**
* A run from standing has no act of its own before it: the press starts act **50** at once (`CaseFight` 0x1f1c7c). The start and the stop (phase 2) are phases of 50, so they count too. So a man who stands within 5 of the zone, facing it, is taken on the run's first update, or one later [L: order of the two objects].
* Facing: he turns to the run's direction over 12 updates (`CMuku`, 0x1f1da4). If he stood turned away, he is taken only once his yaw is inside the 30 degrees.

**2. How he gets there: a jump, not a slide**
* In the same update: act 12032, then +0xE0 = the crate's place and +0xD4 = the crate's yaw, written straight in. `CSara::Pos(vector)` 0x1c4660, which moves the object and keeps the picture where it was, is **not** called here.
* The act change first folds the hips' x and z into his place (`ExAction` 0x1bfda4), so nothing of the old place is left over. Place and yaw have no blend.
* Only the pose blends: joints and the hips' offset **from his place** go from the old pose to 12032's first key, which is reached at frame 1 = **the first update** (corrected 27 Dec, 17.36; this said 2). The hips' first offset is z -6.07.
* So HCTP shows the jump of up to about 20 units in one update as well.
* The same way for the pair 12034 and the climbing out 12043 (place and yaw written straight in).

### 17.27 Computer men: when they choose, and what (svr-fighter's seven questions of 25 Dec) [C unless marked; read, not seen running]
**The lists.** `SearchATable` 0x267b20 goes through them in this order; the first row that fits (his state, the target's state, distance, place, rule) is drawn from:
1. the room's own list, ST30 to ST35 (only in its room);
2. TM, one per man: loaded for rules 0x11 to 0x16, so not one on one (0x10) and not in Slobber (0x3C);
3. SM, one per man.

**SG01 is not one of them**: it is for men who are out of play (+0x173 set: the waiting tag partner). Nobody backstage is. The 52 TM and 52 SM lists are nearly alike; the numbers here are the common ones.

**Distance to the target**, called here near = under 16 (14 when he stands behind him or the target lies; behind him and under 12 is a class of its own, 0x301, with rows that come first; corrected 25 Dec, `GetTargetDistance` 0x263650), mid = to 25, middle-far = to 35, far = more.

**1. How often.** One draw (random 0-99 against the weights) when his last command is over **and** he can act: not hit, staggering, striking or in a pair act. So a weight is per decision. If nothing came out: again next update.
After a strike, an attack or a hold on a lying man, a weapon swing or a strong grapple he waits first: one on one and Slobber 15 updates on Easy, else 0; with 3 and more men 30 on Easy, 5 on Normal, else 0.
The difficulty also moves some weights by 5 or 10 a level (mostly in the lists' other rows; not every row was checked).

**2. Helicopter** (rule 2103, SM). He is free, empty-handed and at about his target's height; it is there (film frames 0-959 and 1700-2779) and he is within 120 of (50, 0, 150). Three situations, **30%** each:
target up at mid or middle-far; target in another state there; target far. A busy or a lying target has rows of its own without it.
* The command: walk to (50, 0, 150) (within 2 counts as there), stand during frames 0-219 and 1700-2779, press the grab button every update during 220-959. Over when he hangs, or after 1000 updates in all, walk and wait together (corrected 25 Dec; point 8).
* Hanging (ST33): target up there too: move 60, change target 40. Target lying within 35: dive 100; lying further: ride 100. Other target within 35: dive 20, change target 20, move 60; further: ride 20, change target 30, move 50.
  In all of room 33's own rows "change target" is ResetTarget4 (0x10B), and "target up there too" is one on a pole: state 1c01 is act 12009, the pole from the first step of the climb (corrected 25 Dec; not any high ground).
  Ride: steer to x, z (-150, 80), (70, 80), (-150, 80), (70, 80), then get down.
* On top of a pole (12009): target hanging: dive 50, change target 50; else dive 100.
  **He never climbs a pole of his own choice** (25 Dec): no list has a command for it, and the route's climb test (`CanGoUp` 0x2c4380) knows walls and ladders, not poles. Only by accident: the grab button within 10 of a pole, as when a weapon lies there [L]. These two rows are for that case.
* On the ground, target hanging or on a pole: empty-handed: fetch a tyre (within 400) 50, change target 20, move 30. With a tyre: throw 30 (100 when the heights differ), walk 50, change target 20. Other weapon: throw 50, change target 20, move 30.
* The same three situations have, in room 31, the bike (lying within 100) and the empty forklift (within 60): 30% each. Riding: ride on 90, get off 10.

**3. Weapons.**
* **Pick up** (17.11), empty-handed: **10%** (15% in 5 of the lists) when the target is up or lying at mid / middle-far, or is far. With 3 and more men also when it is busy in a pair act there. Never when it is near, and not when he has a SmackDown stock and the target is up within 35.
* **Armed:** target up and near: swing 50, second weapon attack (0x2300, the weapon grapple [L]) 50; mid: 25 and 25, else moving; beyond: only moving. Lying near: swing 80, step 20; lying further: walk.
* **Hurls it** (0x2203 = `CComCmd_ThrowWeapon`): **100%** at a target in big down (706), after a SmackDown move (707) or on a ladder, from any distance. Rooms 30 and 31: 100% when he is low and the target more than 20 higher.
  (An earlier "never throws" was wrong.)
* Room 34, tyre: lying near: swing 80; else near 50 / 50; far and not lying: hurl 50. Extinguisher within 35: spray 70 (three kinds: 20, 30, 20), hurl 20.
* **Puts it down** (0x2201) only with 3 and more men: 30% when the target is locked in a grapple within 25.

**4. Whip into a wall** (0xA0A). One of the choices when he is free and empty-handed, the target near and up, groggy or staggering, and **he** stands on a triangle with a direction (groggy = acts 53, 220, 234 or +0x2C0 0x200; staggering = 284, 511-514; a blow's reaction is groggy only while its motion has the flag: 300, 319, 330, 331, 340-342, 360, 370, 390, 391, 400, see 17.33; the others are neither [corrected 26 Dec]): grapple 40, **whip 30**, strong grapple 15, steps 15.
Not rolled inside a grapple. In rooms 30, 31, 32, 33 and 34, not in 35. With a SmackDown stock the special comes first (not from behind).
* The 5% rows (key 401) need floor planes 250-253; no room 30-35 has one.
* Without a direction: grapple 50-65, strong grapple 20-30, a general whip command (0xA00) 5. That last one is looked up in the FM list, which was not read; it holds 0xA0A among others.

**5. Change of target** (R3 to R6 = ResetTarget3 to 6, 12.5). None one on one and in Slobber. **Never while the target is up and free.** Weights in %, the rest is moving or attacking:

| target | triple threat, 4-way | teams (0x11-0x13) |
|---|---|---|
| busy in a pair act | near R3 20, R4 35, R5 10; to 35 R3 10, R4 25 | near R3 10, R4 10; to 35 nearest other 35 |
| lying | near R3 5, R4 5; to 35 R3 10, R4 20, R5 5; far R3 15, R4 25, R5 5 | near R3 5, R4 5; to 35 R3 5, R4 5, R6 10; far R3 10, R4 10, R6 20 |
| pins somebody | none: he breaks it up (near: attack 100; mid: walk 50, attack 50; else run) | the same |
| is being pinned | the same as above | near R4 80, R5 20; mid R4 70, R5 10; else R4 60, R5 20 |
| busy, he is armed | R3 20, R4 30 | the same |
| in a grapple, he is armed | to 25 R3 30, R4 20; else R3 35, R4 15 | the same |
| he is dragging a man, target busy | R3 60 | the same |

* Rule 0x16 (all against all) has its own rows: 45-50% `TargetChangeNearKenri` when busy, 35% when lying beyond near.
* A man in big down or after a SmackDown move, near: he covers him, 100% (0x704 = `CComCmd_Fall`). Backstage always, as falls count anywhere.
* Apart from the draw, `ThinkAction` changes his target when another enemy is covering somebody (not one on one).

**6. Room 34.** The walk command (`CComMacro_Walk2Target`) presses the stick straight at the target every update: no cell limit and no stop at an edge. The three cells of 4.1 serve only the route search, for a target two or more areas away.
So he leaves them after his target and only walls stop him [C code, L conclusion].

**7. Another height or area.** Target more than 5 higher or lower, or two or more areas away: his SM list has one row, 100%: go to the target's area.

**8. How long a command lasts** (updates; `IsTimerStatCheck` 0x2719c0, `IsAbortChek` 0x271430; limits filled in by `com_command_sys_init` 0x271ac0). The next draw comes when the list is empty and he can act.

| command | over when |
|---|---|
| walk to the target (0x101) | he faces him and is nearer than 16, or holds somebody: then 15 more standing; at the latest 150 in all |
| walk to middle distance (0x11A) | he faces him and is nearer than 25, then 15; at the latest 150 |
| walk past him (0x102) | 75 |
| steps to the side (0x103) | 150 |
| to him and back (0x11C) | towards for 50 (cut short when near), away until 100, then 15 |
| side, back (0x11D) | side 50, back 100: 150 |
| side, run (0x11E) | side 50, then the run key until he runs |
| side, back, run (0x11F); back, run (0x120) | 50, 100, run; 50, run; at the latest 150 |
| wait (0x112 to 0x117) | 5, 15, 25, 50, 75, 200 |
| run at the target (0x201) | as soon as he runs; the draws go on while he runs. With no command a run is stopped after about 150 [L] or at a wall |
| pick up a weapon, helicopter | done, or 1000 |

* **The target's state or distance class does not end a walk.** Only: near (above), no target left, a wall or edge touched, his own run starting, or he himself no longer free (hit, held, staggering [L: flag names]).
* Being held or grappled throws the whole list away (`ComSystemAction`), and so does a hit from somebody who is not his target: he then changes target first (0x108 or 0x110) [L: the flag is read as "hit"].
* **Another enemy covers somebody** (`ThinkAction` 0x265a90, `NearKenriEnemyFallShiteru` 0x2bf330): looked at every update; the nearest one of another team, in play, not his present target, **nearer than 200** on the floor plan. It breaks off the running command and puts 0x108 in its place. Not one on one.
* Put down (0x2201): the grab key alone, **no direction**.
* **Faces him** (`IsAiteMuku` 0x2bedb0): the target's bearing is within **45 degrees** of his own yaw when nearer than 10, within **22.5 degrees** from 10 on. "Nearer than 16" is 14 for a target lying down or when he stands behind it. Once he is there the 15 updates run on, whatever happens to the distance.

### 17.28 What is solid: our rooms against HCTP's, face by face (25 Dec) [C data and code; ours read from set mods_b50b and the source, not seen running]
**Method.** Every triangle of 00999.hmd and of each placed object's solid shape, moved to our room, looked for in the finished mod (`E:\SvR2011 Work\hctp\rules\sides\cmp_coll.py`). In HCTP an
object is solid only if its class calls `ClinkCollison::Add` (0x21de00) each update; 19 functions do.
* **Rooms 30 to 36: no triangle is lacking.** The faces we have more of are the doubles of hctp_coll.py. So a gap in the room's own walls is HCTP's own and stays.
* Places a man can walk into in HCTP as well: lockers, shelves, showers, treadmills (hit zones only, never added). They stay.

**Solid in HCTP, not in ours**
| object | HCTP | ours |
|---|---|---|
| sandbag 415 (32) | 2072, an eight-sided post (corners at 3.7 / 0 and 2.6 / 2.6) from 11.6 above its last bone to 5.3 below, moved and added every update (0x2b49e0, 0x2b49fc) | no triangles; `BagTouches` is used for hits only |
| toilet door 405 (32) | param 8 = 2032, 7 x 7 x 20 high from the floor up, goes with the **middle of the door** (below), added every update (0x2b4450, 0x2b446c) | no triangles |
| crushed car 310 / 318 (31) | once crushed, 2098 / 2102 in place of 2090 / 2099 (0x2ec068): 310's top 13.4 high, not 17.4 | the whole car's shape stays (`CarCrush`) |

**Solid in ours, not in HCTP**
| object | HCTP | ours |
|---|---|---|
| lions 700 / 701 | 2010 is never made: the constructor writes 0 to its place (0x26c23c) and nothing else sets it | 2010 is in. Room 35: the room's own plinth walls stand in the same place, no difference. **Room 36 has none there** |
| fountains 705 / 706 | 2017 is never made (constructor 0x26dac0 makes two models only) | 2017 is in, with 0xE3. Room 35: inside the room's own basin but for 1.2 at two corners. **Room 36 has no basin walls** |

**Where the toilet door's box stands.** Its place is the position in the model's third matrix (bone01's), +0xD8 + 0xB0, read after the door is set. That array is not the bones' places: it is
inverse rest pose x world (`MakeInvertMatrix` 0x14fc00, `Update` 0x151138), what the vertices are drawn with (0x1513c4). So its position is where the model's own middle goes, not the hinge (5.52, -11.5, 0.37).
The box keeps the object's yaw, it does not turn with the door. Offset from the object's place, in the object's own axes: h - h turned by the door's angle, height 0. It agrees with the middle of the drawn door
to 0.4 at each angle (`sides\door.py`) [C code, computed; the turn's sign is that of the drawn door]:

| door angle | x, z |
|---|---|
| 0, shut | 0, 0 |
| -7 | 0.1, -0.7 |
| -65 | 3.5, -4.8 |
| **-168, at rest, open** | **11.0, -0.4** |

The sandbag's box is different: it takes the bone's real place (`GetWorldMatrix`, +0xD0).

**Other ways to be solid in HCTP, checked:** `CStage` also makes solid balls (`CDmyReflect`, place and radius) from a stage file 50006 (0x2211e4, GamePart 1): none of rooms 30 to 36 has one. The other
balls there are for rule byte 0x29 (`MakeChainbarDmyReflect`), not backstage. Room 32 has a 10050.hmd, a table's box that the ring arenas have as well; nothing in the room's placements names it [L: left over].
Room 36's findings of open_sides.py (wall_a, tra_fence_a, obj0623n1: 4.5 to 5.5 into the drawn thing) are HCTP's own: all 480 of the room's triangles are in ours. They stay.

Generator 311 (its solid plane stands 0.3 before the room's wall) and the shop windows 550 (behind the room's wall) make no difference.

### 17.29 No stamina: nothing runs out but the parts' health and the special stock (svr-fighter's question of 26 Dec) [C unless marked; read, not seen running]
* **There is no such value.** Searched: every place in the game code that reads a field of the man from +0x150 up, changes it and writes it back, and what the objects tied to a man do each update
  (`CCharHp`, the four pain objects, the grapple counter). What counts there: lying time (+0x280), the four parts, meter and stock (17.20), the finishing value's 600 (+0x23C), guard press age, short button and wall timers.
  None goes down for running, striking or grappling. (A search by pattern: a value kept in some other way could be missed [L: none].)
* **Running** has no time limit: `CaseDash` ends it on a second press of the run button, at walls and by what he meets. The run's speed: 16.1. `CaseFight` starts one on the press alone.
* **The "stamina" rating** (11.7, byte 4, the name is [L]) is a fixed number that makes hits hurt less. It is not used up.
* **What does come by itself, each update** (`CCharHp::ActionLink` 0x1f55b0): the lying time falls by 1; a part **below 0** gets 1 back with a chance of 2 in 256, up to 0 and no further. Parts at 0 or more never heal.
* **The one look of a worn-out man:** with one of his four parts under a fifth of its full health (`ChkBuiRed` 0x1f4c30) his standing act becomes **1705** (0x1d9ae0). A list of special standing acts is left alone. It comes from damage, and changes only how he stands. His walk and run keep their speed (17.15).
* **Losing a weapon.** He holds it through a pairing (`CSyncAct`), and any new act that is not a weapon act ends that. Read through for backstage:

| what | he loses it |
|---|---|
| Square; Circle (throw); 15252, and 15251 with a type 15 | yes, his own doing (13.0) |
| a hit that puts him into another act | yes; not the hits that leave him in a weapon act (15500, 13.x) |
| any other act forced on him: a fall off an edge (660), an object's act, being grabbed | yes [L: follows from the rule, each not read alone] |
| time, number of swings, running, a hurt arm | **no**. Weapons have no counter for the man (13.7). The hurt-arm act 512 starts only from `Fight`, `Walk` or the dazed act 3 (`Glo`; this said "a lying act" until 28 Dec), and 15020-15060 are neither of the first two |
| +0x173 = 4 (0x1f3a50) | yes, but that is a place outside the ring's match, not used backstage [L] |

So in HCTP's rooms with the normal moves off: the man's stamina stays full, and nothing but the table above takes a weapon from him.

### 17.30 The worn-out stance 1705, and how a man stands at all (svr-fighter's question of 26 Dec) [C unless marked]
* **2011 has HCTP's 1705.** M.PAC MOT/GAME bank 0 and m.pac MOT/BM03 item 1 (MOT/RRBS item 1 the same bytes): 57 frames both, every joint within 0.011 units over all frames, no angle more than 1.4 degrees off.
  The jump at the end is the same; two of its three other keys are of a newer kind (op 21 for 16). Nothing has to be taken from the disc. (1700 is not the same in both: 52 and 55 frames, hands up to 4.4 apart.)
* **2011's branch for 1705** (0x82293384 in `sub_82292D50`) is HCTP's 0x1f1760-0x1f18dc: the walk round the ring outside it. In HCTP it asks for +0x172 = 0, in 2011 for +444 = 0, so not backstage [L: 444 = 0x172]. No fault to fear there.
* **But our men do not stand in the stance.** In the logs of eight games (m6, m7, m8, HCTP and SYM rooms) they were 67507 updates in act 20500 and 56 in 1700, nearly always 1 update at a time: the way into 20500.
  A 1705 from `sub_82191420` would show for that one update. It would also miss every test of ours that asks for exactly 1700 (world.cpp's arrival, act.cpp, weaponuse.cpp).
* **What he shows in 20500** is the clip number at his 'eMad' component +3846, x at +3848 (10 = standing). `sub_8228BBA8` writes the number: 20500, or 20501 / 20502 / 20503 by two bytes of his record (+245 up to 2 or from 4 on, +244 = 1; build and sex [G]);
  20510 while a counter runs (+436), 20520 to 20523 by +428. All are YMBs clips in BM03 item 7, x 10 of 121 or 122 frames. It is the place armwalk.cpp already uses for the armed stand (its six layers, 832 apart).
  So the stance needs 1705 as a YMBs clip under a number of its own (hctp_armed_walk.py makes such clips from an HCTP track), named there while he stands empty-handed and one part is under a fifth.
* **HCTP's rule, exactly:** the act he has just gone into is a stance (`Fight`: 1700-1799, 12023, or +0x18A bit 3), none of 1735, 1737, 1738, 1740, 1743, 1744, 1765-1768, 1771, 1773, 1789, and at least one part has 5 x health < its full health (`ChkBuiRed`).
  Tested as an act starts [L: he cannot lose health while he stands, so each update comes to the same]; +0x18A bit 3 keeps 1705 a stance. Walking and running have no such look. With a weapon he stands in 15020: no stance, so no 1705.
* **Every man has his own stance in HCTP, backstage too:** `JumpFight` takes it from slot 0 of his move table, with no test of the place. The disc's 169 records name **40 different ones** (1700: 66 men, 1702: 28, the others 8 or fewer; none is on the list above).
  His walk is slot 0x33 (6610 for 165 of 169), his run slot 0x5C (6801 for 157, 6802 for 12). Ours all stand in the 20500 family, a handful of clips by build. New row ALL-83.
* **2011's men have a stance of their own in the same place:** halfword 0 of the move table (`sub_821931D8`, `sub_8218E600(man, 0)`; svr-fighter's reading). Act 20500 does not look at it. HCTP's rule is "his own", with no test of the number, so a 2011 stance
  HCTP does not have (2011's range goes on to 1859) is taken as it is.
* **The 13 stances left alone are the same motions in 2011** (BM03 item 1; nine within 0.02 units, 1789 0.22, 1738, 1767 and 1768 with a few frames up to 4.3 apart, mean 0.06 at most), so HCTP's list can be used by number.
* **What 2011's men really have** (`hctp_stances.py list`, run 26 Dec): of its 322 wrestler records 240 name 1700, 31 name 1775, one 1788, for which there is no motion in item 1, and 50 hold 0. The last two kinds fall back to 1700. So "his own stance" gives two in ours, 40 in HCTP. A created man's stance is not in this count.
* **Written, read against this section, agrees** (6e23346f, 70a263f5; not built, not run): the stance changes only while he does something else; act 20500 and its number stay for the rest of the game; the clip is the loop alone, without the way in.

### 17.31 Reversing a special, and the grab at a man in the air (svr-fighter's questions of 26 Dec) [C unless marked]
**1. Reversing a special** (`Chk_SmackDownKAeshi` 0x1e32c0, called at 12 places of `Chk_SmackDown` 0x1e3470)
* **No stock is asked of the man who reverses, and he pays nothing.** Neither `Chk_SmackDownKAeshi` nor `Kaeshi` reads +0x2AC. All writers of +0x2AC on a man were gone through: match start and newcomers, `AddSmackdown` (+ 1), and the two below. None is the reverser's.
* **The man whose special is reversed pays 1, as if it had worked.** A reversal leaves by the same way out (0x1e480c) with the answer 1, and `Draw` (0x1bb9ac-0x1bb9c8) takes 1 from his stock for every answer 1.
* **So HCTP is not like SYM**, where the reverser needs one and both pay (svr-fighter, after sym-code).
* **The buttons: both, L2 and R2.** The kind asked for is 2 (+0x268). `MakeKaeshiKind` 0x1e1f70 sets it from this update's presses (+0x1DA bits 0 and 1): L2 alone 0 (strikes), R2 alone 1 (grapples), both 2; the second button may follow while the press is at most 4 updates old.
* **The window:** 18 / 16 / 14 / 12 / 10 / 8 / 6 updates (0x464b30, by +0x2FC) + half his ability byte (`CPRO` +0x23), as for a strike. A press is forgotten after 30 updates. The fixed 30 belongs to a third argument of 2, which no caller found gives.
* +0x2FC goes up by 1 when he plays one of 26 reversal acts (table 0x413280) and down by 1 when he is hurt, but not below 0 to 3 by his health together (`Level4`: 80 %, 66 % and 41 % are the steps; less health, higher number).
  So each reversal makes the next harder, and so does being badly hurt.
* He must be in an act that allows reversals (+0x18A bit 5). By default the dazed act 3 and the lying acts 0 and 1 do; standing armed (15020) does not.
* **What can't be reversed this way:** the specials at the function's other jumps have no such call, among them the dive (0x1e4614) and the special with the weapon in hand (0x1e47d4).
* **The opponent's special (stolen):** with 2 or more in stock and L2 held, in the first 30 updates of the thief's **own** act (+0xB4: 0 at `JumpAct`, + 1 an update in `SetKey` 0x1c219c). The other man's act is not looked at. No ability is asked. It costs 2: 1 at 0x1e4818 and 1 in `Draw`. Reversed, it costs 2 as well.
  * Then the other man's two moves **take the place of** his own (0x1e35e0): his own are not tried. If one of the three is missing (one in stock, no L2, 30 updates gone by), the special key does his own.
  * **The computer never steals on purpose.** Its three special macros (0x2926c0, 0x292970, 0x292a00) press L1 alone or with the d-pad's up, never L2; no chance, no level. By luck, with a counter press for something else in the same update [L].

**2. The grab at a man in the air** (`NageKuuYarare(grabber, target)` 0x1c5820). **The same as SYM's; 17.20 had it wrong.**
* `Nage` (the standing grapple) calls it when the target is `Kuutyuu`: not on the ground, both feet more than 4 above the ground under him (backstage). First the two must fit in height: the target's lower foot within 4 of the grabber's own ground, otherwise no grab.
* The target goes into **660**. The grabber plays no act here. The running grapple (`DashNage` 0x1c9de4) refuses a man in the air.
* The damage: record 0x412ad0 with the mask for all four parts, but **only the body** has a number in it. No ability percent is applied (both tables 0). The amount is on the disc.
* **Who is paid:** the grabber, `AddSmackdown(grabber, damage)`, unless the target is a referee (`IsHebner`). The target gets nothing.
* Both pads rumble, a hit sound plays, and a referee's running count is cleared if he was in it [L].
* A second caller (0x1c82d4) is for the gap of the cage: not backstage.
* **2011 beside it** (svr-fighter's reading, 26 Dec): one reversal button for everything; 15 / 13 / 11 / 9 updates by difficulty, times a factor from three of his abilities. A stolen finisher: only with an ability, RB held, the other man's two tried first and his own if none fits, costs 1.

### 17.32 The reversal window, step by step (row ALL-87; the coordinator, 26 Dec: this window in HCTP's rooms, on 2011's one button) [C unless marked]
All whole numbers. Per man: **age** (+0x264, -1 = no press), **kind** (+0x268), **count** (+0x2FC).

**Each update, in this order** (`TransactionPre` 0x1e6dd4-0x1e6e14)
1. If age is 0 or more: age + 1; if it is now 31 or more: -1.
2. `MakeKaeshiKind`: only if his act allows reversals (+0x18A bit 5) and a guard button went down **in this update**:
   * age is -1: age = 0 and the kind is set.
   * age is 0 or more: **the press does not start the age again.** It can only make the kind "both" while age is at most 4. So who presses too early has to wait until the first press is 31 updates old; hammering the button does not help.

**The question** (`Kaeshi` 0x1c4f60), asked at the moment the blow, the grapple or the special would take hold
* window = {18, 16, 14, 12, 10, 8, 6}[count, at most 6] (0x464b30) + (ability byte >> 1).
* Yes when age is not -1, **age is not more than the window**, his act allows reversals, and the kind fits.
* The ability is byte 3 of the five (`CPRO` +0x20 on), 2 to 20 on the disc, technique [L]. So the window is 7 to 28.
* The difficulty is not in it, for a player or for the computer. A yes does not use the press up: the age runs on.

**The count**
* + 1 as a reversal act starts, for the man on the second side of the pair, the one who reverses (`ExAction` 0x1bfe00-0x1bfe28, +0xAC = 1). The acts are the 26 of 0x413280 (`CMot::Kaeshi` 0x1d20c0).
* - 1 at **every** `AddHp` on him (strike, weapon, each hit of a move, fall; also one that takes nothing), then raised to at least the floor.
* The floor, by his health after that hit (`Level4` 0x1f45d0: sum of the four parts, below 0 counts as 0, x 100 / sum of the four full values, cut off): 80 and more: 0; 66 to 79: 1; 41 to 65: 2; 40 and less: 3.
* It has no upper limit: past 6 the window stays the smallest, but as many more hits are needed to bring it down. The floor is looked at only when he is hit. It starts at 0 and age at -1 (0x1e5dd4-0x1e5e0c clears +0x220 to +0x38F); nothing else writes the count.

**For ours**
* HCTP makes 50 updates a second (PAL), the port 60, counted 1 : 1 as everywhere in the rooms.
* With one button there is no kind: leave out that test and the 4 updates for the second button. By design: the port's controls are the same in every match type and can be changed on the controls page.
* 2011's wrestlers have no such byte. OURS: 2011's **technical** rating (+299 of his ratings, 0-19 in a match) + 1, held at 2 to 20. HCTP's five bytes are strength, submission, speed, technique, stamina (11.7, [L]); 2011's five at +296 are grapple, submission, speed, technical, durability, in the same order, and 2011's own window goes by +299 too.
* Online: age and count belong to the match's own state, from the update's presses only, no clock and no difference between the machines.

**Written: `reversal.cpp`, 6160cde3, d1fa2ad7, e890da32** (26 Dec, players only, HCTP's rooms with normal moves off). Read against the above: agrees. A caught weapon (15476) is not one of the 26 acts and doesn't count.

**Tests (Main's list, 26 Dec; none run yet).** The `reversal:` line of the log gives age, window and count.
1. Early press: once, about 40 updates before the blow lands, and not again: no reversal. Once in time: reversal.
2. Hammered button, the first press far too early: no reversal until that press is 31 updates old.
3. First and seventh reversal without being hit in between: count 0 and 6, the window 12 shorter (18 -> 6, + half his ability both times).
4. After heavy damage: 40 % health or less: count at least 3 after the next hit, the window 6 shorter than at the start.
5. A special: reversed by the same window; its owner pays one all the same.
6. A thrown weapon: caught by the same window; the count stays as it was.
7. A match in the ring on two difficulties: no `reversal:` line, 2011's window as before (15 / 13 / 11 / 9 by difficulty).

### 17.33 The computer man's reversal (`CComMacro_CounterNormal` 0x293ca0) [C unless marked; read, not seen in a running HCTP]
He has no way of his own past the rule: he **presses the guard button by chance**, and that press then goes through 17.32 like a player's (his act must allow it, the window, the count).

**When he rolls:** each update, if his target's hit window is open (+0x18C bits 0-5 or +0x188 bit 1), or the target is grappling for him (`PreNage` 0x1d3ec0: acts 220, 234, 53, their first 8 to 19 updates). Also for a special: the target could do one now (+0x236 = 1) and holds the special's button (L1); then he presses both.
**One roll**, hit or miss, then none for the next 31 updates, whatever comes. So of several quick blows he answers at most one.
Not at all when his presses are blocked (+0x2C0 bit 60).

**The roll:** a number from 0 to 99 (`randMTi` mod 100) less D; he presses when it is **below** the sum of
* **base**, by his state and the difficulty (below)
* **health**, current points of his parts (120 each when well): blow (arms + legs) / 20; grapple or special (body + arms) / 20; armed man (arms + legs) / 10
* **ability**: (byte 3 >> 1) squared, / 4: 0 to 25
* **D**, only when he is down: hits taken in a row x (difficulty 0-3 + 1) / 2. The row ends after 250 updates without a hit. D counts twice, once on each side.
Every division is cut to a whole number, toward 0. **A part below 0 goes into the sum as it is** (0x293d58-0x293d6c, 0x293ec0-0x293f3c: no floor), so it makes the chance smaller still.

**Which state, in this order** (0x293d74-0x293dc4; the first that fits):
1. in a grapple: +0xA8 = 250 from its update 9 on, or acts 8100-8198 (`Grapple`, `GrappleDageki`; +0x2C0 bit 35). Not every pair act: a man inside a throw is not in it.
2. groggy: act 3 or +0x18C bit 7 (`Glo`; bit 9), or groggy in the ropes, acts 540, 560, 710 (`RopeGlo`; bit 16)
3. down: `YukaDownAll` 0x264a40
4. everything else: as on his feet. A man who is being hit belongs here **unless his motion has the groggy flag** (corrected 26 Dec: all hit reactions stood under groggy; a bit misread).

**The groggy flag** (+0x18C bit 7 = bit 39 of the state word at +0x188) [C: all motions of the five banks searched]. A motion sets it with op 0x51 [39] and clears it with op 0x50 [39]; at each new act the word starts from the act's defaults (0x1bfc68), and no act has bit 39 there. 153 acts set it, most only for a part of their length:
* the dazed stand 3, from its start; recoils 269-289 (not 284); the hit reactions 300, 319, 330, 331, 340-342, 360, 370, 390, 391, 400, nearly all from the start until shortly before their end. The other hit reactions don't have it.
* the end of a move, for the man it was done to (side 1 of many acts 1200-5900), and for the reversed man in reversals (801, 808, 809, 811, 903 ...)
* 6031, 6360-6420, 12013-12086, 15500-15502 and 15520 for a few updates
* **Not** 284, 511-514, 53, 220, 234.
The whole list with frames: shared notes, `hctp_groggy_flag.txt`. The same flag is the 0x200 of +0x2C0 in 17.27.

The base values come from the disc (`COM/CR00`: 16 bytes of head, then state x 48 + difficulty x 12, five signed 16-bit numbers: blow, grapple, from an armed man, not used, special; states 0 on his feet, 1 in a grapple, 2 groggy, 3 down). They are not copied here (the shared notes have them, `hctp_com_reversal_base.md`); a build would take them through the converter.
* Blow and grapple have the same values, from about -20 on Easy to about +15 on SmackDown!. An armed man's blow is far easier to reverse (10 to 15 more on Easy, 40 to 50 more on SmackDown!), a special harder (20 to 25 less on Easy, 10 to 15 less on SmackDown!).
* Groggy is a little worse than on his feet, a grapple differs by 5 at most, down is the same as on his feet.

Of the three files `CR00`-`CR02` 00 and 01 are the same; 02 (always) belongs to two records of `SSLI`, 49 and 51; who they are was not looked up.

**Worked out** (on his feet, in full health, Easy / Normal / Hard / SmackDown!), in %:

| ability | blow or grapple | armed man | special |
|---|---|---|---|
| 2 | 0 / 7 / 17 / 22 | 24 / 44 / 64 / 84 | 0 / 0 / 2 / 12 |
| 10 | 3 / 13 / 23 / 28 | 30 / 50 / 70 / 90 | 0 / 0 / 8 / 18 |
| 20 | 22 / 32 / 42 / 47 | 49 / 69 / 89 / 100 | 0 / 7 / 27 / 37 |

* The chance falls with his health: with those parts at 0, 12 less (24 less against an armed man), and more below 0.
* So the difficulty **does** matter for the computer man, through the roll; it has no part in the window.
* A press is not yet a reversal: it can be too old when the blow or the grapple takes hold (window 7 to 28).
* From referee's counts of 5 on the roll is replaced (100 - 10 x count) outside the ring; not looked at whether a backstage match can get there [L: no].

**For ours:** all of it is in the match's own state plus one number by chance, so it needs the match's own chance generator, the same on both machines. In 2011 the matching places are: his target's hit window, the ability +299 as above, 2011's four health values, and his press as an ordinary one (+1348), with +1533 (the AI's word) left at 0. That a press can be put there for a computer man is not checked.

### 17.34 The forklift at a wall (svr-fighter's question of 27 Dec, after m16's lift stuck at the trailer) [C unless marked; read, not seen in a running HCTP]
**Short:** the driving code has no wall test and never refuses a move. Move and turn always happen; afterwards the lift's balls are pushed out of the walls by the same pass as the men, and **only its place** is corrected. Speed and turn stay. So it slides along, turns on the spot at a wall, and cannot get stuck.

**1. Balls and what they meet** (`CReflectControl::Action` 0x1debe0 to 0x1dee68, `PlaceStandard` 0x1dd8a0)
* The balls of 17.6: **0, 1, 2 and 4**, (x, y, z) r: (0, -8, 12) 7; (0, -9, -1) 8.5; (0, -8, -14) 7; (0, -12, -1) 11.5. z- is the fork's side. Flag 0x40 matters between two bodies only, so ball 4 counts here and is the widest.
* **Not the loaded crate's ball 3**: `SetBoxSpehre` writes its flags as 0x32 (0x2fba3c), and the 2 in it leaves a ball out of the wall pass (0x1dec94). The tipped crate's ball (0x40) is tested, for the crate, not for the lift.
* Against: the room's own collision, and every object that puts its collision in the stage list in that update: in room 31 the cars 310 and 318 (whole or crushed), 311, the fence 319, the drum 340, the box 341, as long as they are solid. Balls neither hit nor break them. Left out: collision with the owner number -2 (ball flag 0x20; what has it was not traced).
* The raised floor: its front edge is an ordinary wall (x = 91.1, 0 to 5 high, attribute 0xDC, solid wall above it). No ball reaches the floor itself, and the lift's height is set to 0 every update (0x2fbbc8), so it never climbs.

**2. On contact: pushed out along the wall's normal, at once and in full**
* A ball is held by a face when its centre lies over the triangle, less than r in front of it or up to half r behind it (`PreCollison` 0x142140); it is put **exactly r in front** of the face (0x1423f0). If no face holds it, the first edge nearer than r pushes it straight away from the edge (0x142750).
* The lift gets the difference as a shift of its place (`SetLocTrn` 0x1e02f0). The next update of the driving begins by reading that place back (+0x5E0 = the model's place, 0x2fb478 to 0x2fb4c0) and drives on from there.
* **Speed (+0x628): not touched by any wall.** Everything that writes it is the pedals, getting on and getting off. **Turn: not taken back**; if the turned lift sticks into a wall, it is moved away from the wall instead.

**3. When, how often, corners**
* After the move, once an update, for every ball from the same place of the lift.
* Within one ball the faces work one after the other, each from where the last one left it, so in a corner a ball leaves both walls. That is the room's own collision (0x143820 to 0x1439d8); of one object's collision only the first face that holds the ball counts in an update, then corners, then edges (0x143a3c to 0x143bd0).
* Between the balls: **not added up. For x and for z separately the largest shift of all balls counts** (0x1decdc to 0x1dee0c). The two may come from different balls.
* What is left over is caught in the next update.

**4. Forwards, in reverse, with the crate:** no difference at all; the pass knows neither speed nor direction nor forks. With the crate loaded its box goes into a wall by what it reaches past ball 2.

**5. Bike and cart:** not `CVehicleBase` (the lift is its only class; 312 is the passing traffic, without any collision). The bike is weapon number 35 and the cart a weapon too. Their balls are WPON/PROP's points, put into the **man's** ball list while he is in the same act (0x20ebb8 to 0x20eca8), and the same pass moves man and vehicle together; the speed is not cut there either (10.x, "A wall").
* Bike: (0, -5, 0), (0, -5, -6.5), (0, -5, 8), (0, -5, 12.5), all r 5. Its balls carry 0x80 as well, so faces of class 2 hold it that let a man through.
* Cart: (0, -4, 0) r 4.

**The place of m16's fault, worked out** (`forkwall.py`: this rule on room 31's own walls, without the objects). Ours (56.8, -418.6) is HCTP's (83.2, -19.1), 7.9 from the trailer's edge. HCTP's lift never gets that near: its middle stays 11.5 away alongside (79.6; ours 60.4) and 21 away nose on (70.1; ours 69.9).
* Nose on with full gas it stands there at speed 1, is pushed back 0.75 an update, and backs away freely in reverse.
* At a slant it slides along the edge to the next wall. In both corners tried it comes to rest and reverses out.
* Nose on with the stick to the side it turns on the spot, still at speed 1, and drives off.
* Put at our place, it is out in one update: 2.6 to 9 sideways, by its heading.

**For ours:** always take the new place and heading; run the four balls from there through the stage test, each from its own start; take the largest shift for x and for z; add it; keep the speed. No "already in a wall" case is needed.

### 17.35 Running with the shopping cart, and at a wall (svr-fighter's question of 27 Dec) [C unless marked; read, not seen in a running HCTP]
**Short:** a run with the cart stops only at a wall he meets nearly head-on, and then he just stands there with it (15020). At a slant he runs on at full speed and slides along.

`CaseWeaponDash` 0x1ecf70, once an update in act 15070, for every weapon type alike:
* **Speed:** his place goes **0.8** along his facing (constant 0x4650b0, 0x1ecf94 to 0x1ecff4), from the first update on. No speeding up, no slowing down; the motion itself stays on the spot (type 4's 15070).
* **Direction:** fixed at the press: the stick's way, else his facing; he turns to it in 8 updates (`CMuku`, 0x1f3c28). `CaseWeaponDash` never reads the stick: no steering while he runs, and letting the stick go does not stop him.
* **Wall:** two conditions, both needed.
  * The push he got (+0x130) is over 0.2 in x or in z (0x1ed000 to 0x1ed060).
  * It comes from the front: its direction against his facing is 0x681 to 0x97F of 4096, so within about 34 degrees of straight back (0x1ed15c, 0x1ed1c4). (+0x249 is always -1 here: the press sets it, 0x1f3ad4.)
* **Then** act 15020 with the same variant (0x1ed4c8). No wall act, no climb: what follows there (15180) needs the ring apron (+0x177) or attribute 0xFE (next point). So it is **not** the plain run's ending (`CaseDash`, wall acts). With the stick held he walks from the next update; a new run needs a new press of Triangle.
* **The climb with a weapon, 15180** (0x1ed6a0 to 0x1ed738; found by svr-fighter 27 Dec, read again here). It is asked in the same update, after the two wall conditions and the 15020 above:
  * The apron (+0x177) is asked **first** and needs his facing and `RingIn` (0x1d60c0). On an apron 0xFE is not asked at all.
  * No apron: attribute **0xFE** (+0x17B) and no other, with `ClimbOK` (0x1d3630) true. Then act 15180 with his weapon, and `SetClimbRot` (0x1e1980) turns him square to the wall. Fronts: the cars and the box platform, all in room 31. At every other climb wall he stands.
  * 27 frames. The last one's key 0x4F moves his place **12.06 up, 19.11 forward** and goes on to 15020 (type 5: 19.13 forward; type 15, the TV and the box: 11.74 up, 18.98 forward). With empty hands, 256: 12 and 12.99.
  * **Class 11 (locker door) and class 6:** 58 frames, 12.92 up, 19.40 forward. The weapon's own track leaves for 15160 (in the air) at its frame 31 (class 6: 29), and he ends without it.
  * Class 4, the cart, has no 15180 in the bank. What HCTP then shows at a 0xFE front: not traced.
  * Default state bits (`GetDefStsBit`, 0x1bd18c): +0x188 bit 7 and +0x18D bit 3, so ordinary triangles are ignored; no gravity bit (+0x18B bit 3). Unlike 256 it does not have +0x18A bit 6 (push-out undone).
* **Otherwise** the run goes on: the shared pass pushes his place out (17.34), the 0.8 is not cut.
* Other ends: Triangle → 15020, Circle → 15100, Cross → 15110. No test for a target reached.
* Not traced: whether being pushed by another man also counts in +0x130.

### 17.36 Getting on and off a vehicle: what is drawn (svr-fighter's question of 27 Dec) [C unless marked; read, not seen in a running HCTP]
**Short:** he is drawn at the vehicle at once, with its yaw. HCTP has no easing from where he stood, neither by a call of its own nor by the blend. Only the pose blends, and the hips' offset **from his place** with it.

**1. The order when he gets on** (bike 0x1f231c to 0x1f2354, forklift 0x2fc248 to 0x2fc294)
* `JumpAct` runs the act change (`ExAction`) at once, inside the call; **after** it the vehicle's place and yaw are written straight into +0xE0 and +0xD0.
* `CSara::Pos(vector)` 0x1c4660, the call that moves a man and keeps the picture where it was (SYM's `SetCharaPos` does the same by svr-fighter's report), exists in HCTP, but only `CMoveStage` (the change of rooms, 0x22ec64) uses it.
* `ExAction` folds the hips' x and z into his place, and sets the offset to 0, for nearly every act. **Not** for walking and the bike's acts (`Bike`: 1900 to 1909, 12087 to 12090; 0x1bfd5c to 0x1bfd74).

**2. The blend's length** (`DataAnalysis` 0x1b77d0, `CMotionHokan` 0x1b60b0)
* From the value drawn last to the first key, in a straight line, joints and hips alike. The key's length is 2 x frames ticks, on PAL 5/6 of it.
* A first key at frame **1** is cut to 1 update: it is there in the first update, nothing blends (0x1b7e30 to 0x1b7e48).

| act | hips' offset at the first key (x, z) | reached | drawn |
|---|---|---|---|
| 1903 / 1906 on the bike | +-6.45, 5.21 | frame 4: 8 ticks, 7 updates PAL | at once at the bike's middle, then 6.45 out to the side in those ticks |
| 12080 / 12081 on the forklift | +-9.28, 1.36 | frame 1: 1 update | at once beside the lift, in the first pose |
| 1900 to 1902, 1908 seat | 0, 6.4 to 6.6 | 4: 8 ticks | no step: the offset is the same as before |
| 12082, 12083, 12085 seat | +-0.18, 5.49 | 5: 10 ticks | no step |
| 1907 off the bike | 0, 6.56 | 4: 8 ticks | no step: starts from the seat, ends 14.8 to the side |
| 12084 off the forklift | 0.18, 5.49 | 3: 6 ticks | no step: starts from the seat, ends 13.2 to the side |
| 15080 cart, picking it up | 0, 0 | 4: 8 ticks | he stays where he is |

**3. The seat acts starting anew:** the hips' offset is never put back to 0 there. The bike's acts are left out of the fold; the forklift's 12082 to 12085 are written straight into +0xA4 without `JumpAct` (0x2fb524 to 0x2fb534, 0x2fb58c), so no act change runs; a motion starting over isn't an act change either. So the 5 to 6 forward stay, and nothing jumps.
**4. After getting off** comes the stance, by `JumpFight`: that one folds, so his place goes to where his hips are, and he stands on where he is drawn.
**5. The cart (15080):** he isn't moved. His yaw is set to the cart's direction in one update (0x1f281c). The cart comes to him: its own key is one frame long, so it is in his hands in the first update [L: the cart's side only read in the data].

### 17.37 Climbing a car, a taxi, a crate: where he starts, what the wall does, what holds him on top (svr-fighter's question of 27 Dec) [C unless marked; read, not seen in a running HCTP]
**1. Where he starts.** Nothing puts him at a fixed distance. He starts where the run's balls stop him at the wall; `SetClimbRot` 0x1e1980 only turns him square to it. While running (act 50) three balls meet walls (`CReflect::ActionLink` 0x1df470):
the root ball **r 3** at the hips' x and z, 3 above his place; one near the neck, r 3, 0.6 to 0.9 ahead of the hips; one between the shins, r 2.7, behind them.
So his place is **3.0 to 3.6** from a wall 10 high (the neck ball is half over its edge), and up to 3.9 from one of 12 and more [computed from the poses; up to one step of the run nearer: L].
**2. The wall does nothing to him during 256 and 262.** Their default state bits (`GetDefStsBit` 0x1bcbc0) hold +0x18A bit 6, push-out undone, and +0x18D bit 3, ordinary triangles ignored. Gravity (+0x18B bit 3) is cleared after the act starts. Not so for **664**: neither bit, the wall stays solid.
**3. The end.** Key 0x4F (0x1b4f20) in the act's last frame moves his **place** by fixed numbers, turned by his yaw. If the floor height `GetPlace` gives is less than 1 from the new height, he gets that height.

| act | wall | up | forward | his place, inside the edge [computed] |
|---|---|---|---|---|
| (256, 0) | 0xFE, own run | 12 | 12.99 | 9.1 to 10 |
| (262, 0) | 0xFE, whipped | 12 | 7.16 | 3.3 to 4.2 |
| (256, 1) | 0xFB, own run | 20 | 8.32 | 4.4 to 5.3 |
| (256, 2) | 0xD9 and 0xFD, own run | 10 | **4.31** | **0.7 to 1.3** |
| (262, 2) | 0xFD, whipped | 10 | 7.16 | 3.6 to 4.2 |
| 664 | 0xFB and 0xD9, whipped | 0 | none: 4.4 towards the wall, then 6.6 back from the start | he stays below |

**4. What holds him there: one ball under his hips.** No ray, no feet. Standing: r **3.5**, walking 4, its bottom at his place's height. In the stance the shin ball is left out and the neck ball is far above the floor. `Collison` 0x1437d0 tries every triangle's face first, then corners, then edges:
* centre over the bonnet's face: lifted to exactly r above it. **He stands, however near the edge he is.**
* centre outside the edge: only the edge touches the ball and pushes it away from itself, so out as well as up. With gravity on again he rolls off [L: the course of it not computed].
* So the limit is the hips' centre at the edge. The standing poses 1700 to 1705 sway at most 0.8 forward, never back.

### 17.38 A badly hurt man: his speed stays, what does change (the user's decision of 28 Dec, asked by the coordinator) [C = read in code or data; nothing here was seen in a running HCTP]
**Short:** HCTP never slows a hurt man, neither running nor walking, neither player nor computer. The one run that health changes is a whip: the worse he is hurt, the **longer** it goes on, at the same speed.

**1. Speed**
* **Run** [C]: `ChgDashTrans` 0x1f0ed0, called only from `CaseDash` (0x1ee79c). 0.8625 an update x the factor of his own speed rating (16.1). Nothing else goes in: no health, no difficulty, no question whether a computer plays him.
* **Walk** [C]: `ChgWalkDir` 0x1f0c50, 0.4485 x the same factor (17.15). **Armed:** the run is 0.8 for everybody (17.35).
* **Starting a run** [C]: the press alone (`CaseFight`). No health asked, no limit in time (17.29).
* **How sure "never" is** [C]: his health is an object that code has to look up by its tag ("HP"). All places that do were listed: none is in the run, the walk, the climbs or getting up. (Searched by the tag's usual form; a pointer kept elsewhere could be missed [L: none].)
* **Whipped** [C] (`MakeThrow` 0x1c5740, `Level` 0x1f4470): he stops by himself after 120, 130, 140, 150, 155 or 160 updates, fresh to worst. Steps by all four parts together, a sixth of the full sum each.

**2. The computer man** [C]
* **The same functions and the same speed.** He presses the run button on his virtual pad (`CComPadAction::Dash` 0x271110) and goes through `CaseDash` like a player.
* What differs is **how often he chooses to run**, by three stages of health (`GetGameProgress`, 17.19: 0 well, 1 hurt, 2 badly hurt; 2 also when the other man is). One on one, in the rows where it differs, mostly a little **more** when hurt:
  target up at mid distance 20 / 25 / 30 % of his choices, seen from another side 10 / 15 / 20; a few rows the other way (45 / 35 / 35). Counted over the 52 SM lists: of 5927 rows with a run, 701 give it more weight when he is badly hurt, 63 less, 5163 the same. The 52 TM lists (3 and more men): 1 more, 52 less (15 / 10 / 10), 2131 the same. The rooms' own lists: none. **No row runs when he is well and never when he is hurt.**

**3. What does change for a hurt man** (stays as HCTP has it). "Part" = head, body, arms, legs.

| what | when | rule | |
|---|---|---|---|
| **Worn-out stance** 1705 (ALL-82) | a part under a fifth | 17.30. Not while walking, running, or armed | [C] |
| **He holds the hurt part**, once, then goes on (ALL-90) | that part under 20 of 100 | point 4 | [C] |
| **He lies longer** | parts at 0 or below, n of them | + 60 updates a hit for each, one on one (17.15) | [C] |
| **Big down** | a part at 0 or below | lying time over 120, and luck (17.19) | [C] |
| **Getting up** | - | only later, by the lying time. No other motion or speed by health found | [C] |
| **Climbing** | - | **nothing**: neither health nor speed is asked | [C] |
| **Covered** | all parts together | lies 0 / 40 / 80 / 120 / 160 updates longer by five steps (`Level5`: 76, 63, 51, 38 of 100), 0x1ca740; the rest 17.18 | [C] |
| **Finishing hit, luck doubling, K.O., giving up** | his weakest part, his empty parts | 17.15, 17.21 | [C] |
| **Reversing** | all parts together | a shorter window (17.32) | [C] |
| **Computer man's reversal** | the parts he uses | a smaller chance (17.33) | [C] |
| **Computer man's cover** | one of the two badly hurt | 10 % for 5 (17.19) | [C] |

**4. Holding the hurt part** (`CLegPain` 0x1d8300, `CArmPain`, `CBodyPain`, `CHeadPain`; my notes had the leg alone) [C unless marked]

| part | act | frames | set off by one of the acts |
|---|---|---|---|
| legs | 511 | 58 | 441, 444, 471, 474 |
| arms | 512 | 38 | 442, 445, 472, 475 |
| head | (513, 0 or 1), half each | 123 / 133 | 446, 447, 452, 476, 477, 482 |
| body | (514, 0 or 1), half each | 104 / 111 | 443, 448 to 451, 473, 478 to 481 |

* **Set off** in two ways, always with that part under 20 of 100:
  * he goes into one of the acts above (a blow on that part as he lies [L]), 1 time in 6 (0x1d95f8 to 0x1d9980);
  * he **does** a grapple move on a dazed man, 100 in 256: the first such part, counted from a random one (`MakeGloNagePain` 0x1d8f90, for the man who grapples).
    **Which moves** (all of `Nage` 0x1c7f90 read, svr-fighter's question of 28 Dec) [C]: both calls (0x1c97fc from behind, 0x1c9d1c from the front) stand at its very end, just before the pair act starts, and ask only `Glo` of the target. So whatever leaves earlier draws nothing:
    * **the whip** (stick in the middle, +0x278 = 0), from both sides, so also every throw into an object. One exception: a man in act 3 variant 6, grabbed from the front, gets a move with the middle too, and that one counts;
    * **specials**: `Chk_SmackDown` starts them itself, never through `Nage`. The **running** grapple and one on a **lying** man: other functions (`DashNage`, `DownNage`);
    * a grapple that is **reversed**;
    * from the front, a move numbered 6250-6299 while +0x172 is not 0: it becomes 4819;
    * the pair 4400 / 4401 / 4408 / 4409 (4402 / 4403 / 4412 / 4413 from behind): direction 1, both wrestlers' numbers ending in 3;
    * the cases with a branch of their own (corner, ropes, apron, fence 230 / 240 / 290, a stunned man on a weapon's hit 15110-15150, more than 4 apart in height).
    **Not** left out: the throw off the trailer's roof in room 31 (12524 replaces the move after the draw), a move swapped because the other is too heavy, a move with its own cover.
* Then for **900** updates; setting it off again starts the 900 anew. It plays at his first update standing, walking or dazed (act 3), and again each time he has lain down in between. **Never out of a run**, and not while he stands armed (15020).
* While it plays he can't start a run, and that is all it does to his running [L: the acts are neither stance nor walk].
* **2011 has all four motions** in M.PAC MOT/GAME bank 0, the same frames and variants. Whether its own code still plays them was not read; svr-fighter's logs of our games have none.

**5. For the test** (Main's): a man at the worst damage runs in room 30, as player and as computer, his speed from the update log beside a fresh man's **with the same speed rating**; then back at the ring he limps as before. If he stops once to hold a leg or his head, that is HCTP's own (point 4), not the old limp.

### 17.39 Running at a lying man and pressing grapple: HCTP has no cover from the run and no slide (svr-fighter's question of 28 Dec, the user's list, point 21) [C read in code and data; nothing seen in a running HCTP]
**Wrestlers only. A special REFEREE does slide into the count: act 202, 17.41 (found 29 Dec).**
**Short:** a running man's grapple press is always the **running grapple**, act 53, and that one refuses a man who lies. He lunges over him and nothing happens. To cover he has to stop first; the cover is then the ordinary one.

**1. The press in the run**
* `CaseDash` 0x1ef158: Circle (+0x1DA bit 0x20) -> stick direction noted (`MakeNageType`) -> act **53**. It asks neither for the target nor whether he lies. Not while whipped, not in the stop phase (act 50 variant 2).
* A hit of 53 goes to `DashNage` only (`Ateta` 0x1cfcb8), never to `DownNage`. `DashNage` leaves at once on `Down` (0x1c9db0): no pair, no act for either man.
* Act 53 itself: 50 frames, its hips go about 37 forward and sink (y -9.5 to -5.4 in the middle, -8.5 at the end). So it **is** a long low lunge over the lying man, by the motion alone; it takes hold of nobody who lies.
* The other buttons in the run: strike `DashDageki` (17.25; on a lying man his running attack), L1 (0x400) act 57, 27 frames, about 25 forward with the hips down to 4.5 (`CComCmd_DashCrouch` by name; a roll or a duck [L]). Neither is a cover.

**2. Where a cover starts**
* A fresh cover comes from one place: act **234** hits, `DownNage` 0x1ca230, direction 1 (stick down), slot 0x2A (upper body) or 0x2F (legs). The only other place that reads those slots is `TransactionCase` 0x1e85f0: from the hold in which he drags the lying man (1011, 1058, 1111, 1155).
* Act 234 is started in one place, `CaseFight` 0x1f1ee8: standing or walking, never running. It wants the target down, less than **22** away and less than 8 in height, the same kind of place (`DownNageOK` 0x1d2060). It takes hold at its counts 6 and 7.
* **Coming out of a run:** the run button again stops him (`JumpStop`, act 50 variant 2, 5 frames = 10 updates). His speed is **0 from the first update** of it (0x1ee870 clears the step), and the motion has no way of its own. No slide there either. Then Circle works as from a stand.

**3. What moves him in the cover:** the motions. 234: hips from 5.5 to 14.3 ahead of his place in 26 frames. 1004 (upper body) phase 0: 6.4 to 11.4 ahead in 23 frames. No speed of the run is carried on, there is no act of its own for a cover out of the run.

**4. Ring, computer, count**
* No test of the place in any of this: the ring is the same.
* The computer's cover (`CComMacro_Fall` 0x28fa90) presses the same grapple button on his pad (`CComPadAction::Throw`), so the same rules.
* The count is always the ordinary one (17.18): it starts with the pair.
* SYM: not read here.

**For point 21:** a slide into the cover would be **ours**, not HCTP's. The nearest thing HCTP shows is the lunge of act 53.

### 17.40 Does the weapon he has just dropped push him? (Main, 29 Dec)
**Yes, but softly: 0 to 2.6 over the whole of act 12516, about 1.3 with the table.** Rule read in the code, sizes computed, nothing seen in a running HCTP.

* **Who** [C]: once the pair is broken the weapon is an ordinary body in the push list. The only pair left out is one that is still tied together (`IsSync`, 0x1deb98); nothing remembers who held it last.
  So it pushes the man who let go of it, and everybody else, alike. That it can't hurt (13.5) changes nothing here. 12516 and 12517 switch nothing off: no default state bits, and their only keys are 0x51 [26], 0x40, 0x4F and the end.
* **How hard** (`Han` 0x1e0660) [C]: 0.1 x overlap an update for each pair of balls that touch, level only, from origin to origin, not eased by anything. The man takes it in full.
  The weapon takes the same the other way; only 0.15 of it when the man walks (acts 70 to 77 or the walk bit).
* **It falls straight down** [L]: nothing on that way gives it a speed (`ChkDouki` 0x20ddc0 only changes the act); the 1.5 of 13.5 belongs to the throws. So it leaves his balls after 5 to 18 updates.
* **Sizes** [computed: `wdrop.py`; hand and weapon as in the first frame of 15020 / 15070, his four balls through 12516, the fall without the weapon's tumbling and without the blend into the act]:

| Weapon number | Dropped standing | Dropped running |
|---|---|---|
| 5 table | 1.4 | 1.3 |
| 55 locker door | 1.3 | 1.2 |
| 4 chair | 1.1 | 1.4 |
| 53 TV | 0.9 | 1.7 |
| 7 bat | 1.5 | 0 |
| 12 display | 1.2 | 0 |
| 3 can, 57 barrel | 0.8 | 0.7 |
| 56 box, 52 wheel, 148 pipe | 0.1 to 0.3 | 0 to 0.9 |
| 13 extinguisher | 2.4 | 2.6, all in one update |

* **Against ours:** 2011 pushes about 5 there, SYM 0 to 2.9. With 59830057 he isn't pushed at all: 1 to 2 less than HCTP, against 3 to 4 too much without it. It stays on in HCTP's rooms; others are still pushed, as in HCTP.

### 17.41 The special referee's slide into the count: act 202 (Extras' question, 29 Dec) [C read in code and data; nothing seen in a running HCTP]
**Short:** running, he presses **Square** (the button that is the running strike otherwise) while a pin is being counted: act **202**, a dive 17 forward in 16 frames. It ends in his counting act 190 and the **first** count comes by itself; each further one is a press of Square.

* **Start** (`CaseDash` 0x1f0930 to 0x1f09e4): bit 0x80 of +0x1DA; the man's role +0x1D0 = 1; the count object (`g_pRef` +0x24) in state 1, a pin; nobody in act 190 or 202 already; no other man with +0x2F4 = 1 (0x1d27d0).
  Not while whipped, not in the stop phase, not in his running strike. If any of the referee's conditions fails: 51, the running strike.
  * **No distance, no direction, no test which side** [C]: he dives where he runs, from anywhere, and may miss the men. Nothing turns or places him towards them.
  * +0x3B0 = 4 changes the act to 55 (0x1f09cc); what 4 means was not looked up.
* **The motion:** 202, main game bank, 16 frames = 32 updates (not turned into 2011's), nothing at his own feet: his place goes **17.1** forward, his hips 15 (they start 4 ahead) and down from 7.0 to **2.2** at frame 8, 5.7 at the end. At the end he lies on his left hand with the right one raised.
  Its last frame starts **190, variant 1** (key 0x32 [190, 0, 1]).
* **Where he ends:** 17 ahead of where he pressed, less what the men push him back: act 202 has the same default state bits as the run, so the push is on [C], how far that is was not computed.
* **Act 190:** 0 = down from standing (9 frames, then 1), 1 = the count (101 frames), 2 = up again (31), 3 = up after the three (47).
* **The count** (`TransactionCase` 0x1ebbdc): at count **8** of variant 1 the number goes up by one, without a press: so one comes 40 updates after Square in the run.
  From count 31 on a press of Square takes the next: the clock goes back to 0 and the number rises 8 updates later. **The third is there at once**, with variant 3. No press: after the 101 frames he stands up (variant 2) and the count is cleared.
* **From a stand** (`CaseFight` 0x1f1fdc to 0x1f20a0): Square -> 190 variant 0, no distance either; in the ring only, unless falls count anywhere.
* **The computer's referee** does the same with his pad: `CRefCmd_DashCnt3` = run at the target (`CComMacro_Dash2Target`), press 0x80 (`CRefMacro_Fall3DCount`), then two more presses, 50 to 150 updates apart by whom he favours.
