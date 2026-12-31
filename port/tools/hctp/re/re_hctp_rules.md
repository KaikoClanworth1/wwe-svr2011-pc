# How HCTP itself decides and plays the backstage (read from SLES_520.36)

Written 17 Dec 2026 for the `hctp-full-fix` port, from the code and data only (not from our port).
Marks: **[C]** read in the code or the data, **[L]** likely (the code says so but a link in the chain was not
read), **[G]** guess. Addresses are EE addresses in SLES_520.36. Units as HCTP: 1 = 10 cm, **y down**
(negative y = up). Angles in radians unless said. "Frame" = one HCTP game update (see 5.6 for the PAL note).

Tools used (scratch, not in the repo): `eedis.py` + a wrapper that decodes the EE-only opcodes (lq/sq,
lqc2/sqc2, MMI) and float constants; a full disassembly dump; a GOBJ / placement dumper. To check a fact:
`python port/tools/hctp/eedis.py dis <symbol>`.

This file corrects `re_gimmicks.md` where they disagree (list in 6).

---------------------------------------------------------------------------------------------------
## 0. The wrestler fields every rule reads (CChar / C3DObject)

| field | meaning | how known |
|---|---|---|
| +0x40 / +0x44 | pointer to body part 0 / part 1 matrix (world); +0x30 in it = that part's world position | [C] CheckAttack, CheckCollisionChar |
| +0xA4 | current act (motion key `act`) | [C] every CMot predicate |
| +0xA8 | current sub1 of the act | [C] JumpStop |
| +0xB0 | frame of the current act | [C] CGmShutObject (`< 210`), CheckHammerObjNear (`50..56`) |
| +0xD0 / +0xD4 | rotation vector; **+0xD4 = yaw** | [C] every placement writes +0xD4 |
| +0xE0 / +0xE4 / +0xE8 | position (root, on the floor); +0xE4 = y | [C] |
| +0x164 | body scale (sphere radii are multiplied by it) | [C] |
| +0x17B / +0x17F | touched wall attribute (low byte of the HMD triangle word), written by `PlaceStandard` | [C] |
| +0x188 bit 2 | **gimmick-immune ("muteki")**: `CheckCollisionChar_NotMuteki`, the steam and `CheckAttack` skip him | [C] |
| +0x18A bit 6 | set by every gimmick that places a wrestler for an act (meaning not read; "placed by a gimmick") | [C] writes, [G] meaning |
| +0x18C low 6 bits | which attack parts (fist / foot spheres) are live this frame | [C] CheckCharaAttackAll |
| +0x1D8 | pad buttons held | [C] TransactionPre |
| +0x1DA | pad buttons **pressed this frame** (edge, `Game_GetOnPadNR`); the CPU's pad is pad index \| 8 | [C] |
| +0x24B | **1 = Irish-whipped runner** (set by `MakeThrow`, `Nage`; cleared by `CaseFight`, `TransactionCase`, `SetUpNewEnemy`) | [C] |
| +0x280 | run length counter of a whipped runner (MakeThrow: from table `nonstop` + 0x3C / + 0x80) | [C] |
| +0x390 | wrestler index 0..7 | [C] |
| +0x3B0 | stick direction 0..7 (-1 none); world angle = dir x 45 deg (+ camera yaw when the camera turns and he is human) (`GetTransDir`) | [C] |
| +0x3C | link to the opponent he is paired with (thrower / thrown) | [C] ShutObject uses it as the whip victim |

State predicates (`CMot::*`, act = +0xA4) [C]:

| predicate | true when |
|---|---|
| `Walk` | act 70..77, or +0x18D bit 7 |
| `Fight` (standing in stance) | act 1700..1799, or act 12023, or +0x18A bit 3 (stance act comes from the wrestler's table, default 1700: `JumpFight`) |
| `WalkFight` | Walk or Fight |
| `Dash` (running) | act 50 or 51, or act 12022, or +0x18D bit 6 - **own run and whipped run alike** |
| `WeaponDash` | act 15070 |
| `MotBkStgThrow` | act 12089 and +0x24B == 1 (thrown by the backstage throw) |
| `Dageki` (strike) | act 3000..3999 |
| `DashDageki` (running strike) | act 3300..3499 |
| `DagekiWeapon` | act 15110..15150 |
| `IsOtiruAct` (falling) | act 4970..5400 |
| `Down` (lying) | `AoWaza` (face up: EtcDown, act 441..452, Ao(), act 430) or `UtsuWaza` (face down: act 471..482, act 460 ...) or `YotsuWaza` |
| act 660 (0x294) | the drop / fall act (`MakeDrop`) |

---------------------------------------------------------------------------------------------------
## 1. Trigger rules

There are four kinds of trigger in HCTP's gimmick code. Every placed object uses one of them.

### 1.1 Hit triggers (the "attack mask")

`GmAttackBase` is the base of CGmThrowObject (+ ThrowObjectRepeat, ThrowObjectHIdden), gmAttackObjBase
(+ gmAttackObjFade, gmAttackObjWeapon, gmAttackObjAndWeapon), gmRack, gmBrokenWall, gmTVClash, GmLocker,
gmToilet, gmShower, gmSandBag, GmShowWindow, CGmRion, CGmTower [C ctors]. Not all of them call the shared
`CheckAttack` (their own `MyAction` decides; see the room tables). The shared test, each frame, while the
object is not on cool-down:

`GmAttackBase::CheckAttack` (0x199370) [C]:
1. cool-down: +0x6C counts down; nothing is tested while > 0. After a hit it is set to **60 frames**.
2. `CheckCharaAttackAll(collision, mask)` (0x199630) over the 8 wrestlers. For each:
   * pre-filter: a cube around his part-0 position of half size 9.5 x scale against the collision's bounding
     box, then the collision's bounding sphere [C];
   * `m = CheckAttack(wrestler, collision)` (0x199910), the **state mask**, below;
   * `m & mask == 0` -> not him;
   * he must have live attack parts (+0x18C & 0x3F) **unless** he is running / whipped (m has 2 or 4);
   * then each of his hit spheres (`GetAtariSphere` table) whose part is live (or every sphere when running /
     whipped) is tested at **radius 2** (6 in a weapon dash, act 15070) against the collision triangles; the
     first touching sphere wins. `GmSetCheckAttackFlg(his index, m)` records it.
3. On the first hit only (+0x70 == 0): +0x70 = 1, the class's `EventStart` (object act, weapon, particles,
   activations), `GmAt_Init`.
4. Reaction on the wrestler found (+0x74 = him) **on every hit**, not only the first:
   * skipped when he is in act 660, a strike (Dageki) or a running strike (DashDageki) - a striker is never
     knocked down by the thing he hits [C];
   * reaction act 12014 -> `JumpAct(12014, rand % 5 + 1)` (variants 1..5), pad vibration, +0x18C bit 7;
   * any other reaction act -> `JumpAct(act)`;
   * then +0x188 bit 2 (immune) = the object's +0x72 (1 for all of them), so he is immune to gimmicks until
     his act clears it [C write, L clear];
   * his +0x3DC = his own index; +0x25C = his y at the hit.

`CheckAttack(wrestler, collision)` (0x199910), the state mask [C]:

| bit | state | test sphere |
|---|---|---|
| 1 | strike act 3000..3999 | centre his root raised by 10 (y - 10), radius 8 |
| 2 | **running himself** (Dash / WeaponDash / MotBkStgThrow) with +0x24B != 1 | part 0, r 8 |
| 4 | **whipped**: running with +0x24B == 1 (Irish whip, backstage throw), **or act 660 (falling off / dropped)** | part 0, r 8 |
| 8 | running strike act 3300..3499 | part 0, r 8 |
| 0x10 | weapon strike act 15110..15150 | part 0, r 20 |
| + | whatever `GmSetCheckAttackFlg` left for him (the last hit mask) | |

Returns 0 (no trigger) when:
* he is in a paired act (link 'SYNC' and `CSyncAct::IsSync`) and is not swinging a weapon;
* the mask is 0: **standing, walking, in stance, lying, sitting, being carried, in a grapple, taunting, climbing
  do not trigger hit gimmicks** [C];
* he is gimmick-immune (+0x188 bit 2) and not in act 660 and has no recorded hit mask;
* the sphere does not touch the collision.

Note: a thrown wrestler (body slam, suplex, any grapple throw) is not "whipped": only `MakeThrow` (the Irish
whip, act 800 on the thrower) and `Nage` set +0x24B. A grapple only triggers objects through act 660 or
through classes that read their own states (1.3) [C].

The masks the rooms use:

| mask | meaning | used by |
|---|---|---|
| 12 | whipped or running strike | 202 cardboard stack |
| 13 | strike, whipped, running strike (**fixed in CGmThrowObject's constructor**, not a parameter) | every CGmThrowObject (206, 209, 319, 340, 341) and 218 drums |
| 15 | strike, own run, whipped, running strike | 220 cart while it moves |
| p0 of gmAttackObj* | per tag | room 32 shelves |

### 1.2 "Action button" triggers (switches, valves, cage wall, lockers ...)

`CGmSwitchBase::CheckSwitch` (0x2ce2e0) is the shared test [C]; the cage wall (CGmWireNetting) has the same
test inline:
1. some wrestler's **root** (+0xE0, his feet) within **5** of the zone collision (`CheckCollisionCharRoot`);
2. he holds no weapon (`GmGameFlg::IsWeaponAct`);
3. he **pressed** the action button this frame (+0x1DA & 0x80; the CPU presses its own pad the same way);
4. he is walking, standing in stance or running (`WalkFight` or `Dash`) - not lying, not in a move;
5. a stick direction is held (+0x3B0 != -1) and its world angle is within **+-30 deg of the object's yaw**
   (dir 4 counts as angle 0 in CheckSwitch only). So he must push toward the object.

Which face button 0x80 is on the pad was not traced [G: the game's "action" button].

### 1.3 Classes that read states themselves

Each is in its room table. The patterns:
* **Whip into it** (`CheckHammer`, 0x26c040): `Dash` (own run or whipped run) and his yaw within 150..210 deg of
  the object's yaw (running into its front) [C].
* **Whip someone into it** (`CheckHammerObjNear`, 0x26c110): the *thrower* is in act 800 (Irish whip) at frame
  50..56, +0xAC == 0, his yaw within +-30 deg of the object's yaw, root in the zone; his partner (+0x3C) is the
  one shut in [C].
* **Knocked down on it** (CGmComeOffObject): on a frame he takes damage (`GmGameFlg::IsDamage`, set by
  `Da()`), he is falling (4970..5400) or lying (`Down`), has an opponent link, y < -3.9 and his root is inside
  the panel's bounding sphere [C].
* **Body touches it** (`CheckCollisionChar`): sphere at part 1 radius 9.5 x scale against the collision; the
  `_NotMuteki` form skips immune wrestlers [C]. Used by hit particles (steam), the cart when parked.

### 1.4 Hit particles (steam)

Placement types < 100 are particles from GM.PAC GMMC_GOBJ 00101 (96-byte records) [C]. Only particle types
23 / 24 / 25 / 26 hurt; in the in-game table only **30..34 (type 24, the steam jets, model 1237)** have a
collision and a reaction act [C data]:

| particle | hit coll | reaction act | word 22 (shut in crate 207) | word 23 (also releases paired acts) |
|---|---|---|---|---|
| 30 | 2058 | 12518 | 0 | 0 |
| 31 | 2058 | 12041 | 1 | 0 |
| 32 | 2058 | 12047 | 0 | 0 |
| 33 | 2068 | 678 | 0 | 0 |
| 34 | 2058 | 12047 | 0 | 1 |

(fields: +0x4C hit collision, +0x50 act, +0x58, +0x5C - **not** words 13/14 as re_gimmicks says.)

`CGmNoActiveHitPolygonParticle::MyAction` (0x2490f0), while the particle's birth flag is on [C]: every
wrestler who is not immune, not lying (`Down`), not already in the reaction act, not in 12572 (jump down),
whose body sphere (part 1, r 9.5 x scale) touches the jet collision: `DoukiJumpAct(him, act)` (plays the act
on him and on every wrestler synced with him: those are put to act 0 if `EtcDown` = 1, to their own stance
via JumpFight otherwise), his yaw = the particle's yaw, his opponent link cleared (word 23 = 0) or +0x18B
bit 3 set (word 23 = 1; skipped if +0x17C is set or he is in 12522). No cool-down: he stays out of it only
because he is then in the reaction act.

### 1.5 Room-30 cage cells (hits through the fence)

`GmAtariCheck` (0x2a7500), called from `CCharAtari::Ateta` before any wrestler-vs-wrestler hit, only when the
stage is 30: if both wrestlers have a non-zero cell and the cells differ, the hit is **dropped** [C]. Weapon
pick-up (`GetWeapon`) is refused the same way between the wrestler's cell and the weapon's [C]. Cells are
written only by CGmWireNetting instances 0 and 2 (room 30 table) and never reset to 0 [C].

### 1.6 What never triggers anything [C]

* Standing still, walking past, being in a grapple or a paired act, lying still: no hit object reacts (1.1).
  Only the knock-down counter of the roof (1.3) and the steam (1.4) touch a lying or passing wrestler.
* Action-button objects need the press **and** the stick toward them; pressing while lying, in a move or with
  a weapon does nothing.
* An object on cool-down (60 frames after each hit), a one-shot object after its first trigger (+0x70 stays
  1 unless the "infinite" flag is set - gmAttackObj* p7 != 0), an object whose activation flag is off.
* Messages to ids that are never placed (they have no instance).

---------------------------------------------------------------------------------------------------
## 2. Every placed object, room by room

How to read the tables [C unless marked]:
* `#n` = record index in the room's `50100/10000.bin`; positions and yaws as placed (degrees here, radians in
  the data). `p0..` = the tag's floats **after** param[0]; param[0] is the object's model ("model").
* Objects start **active** unless the table says "starts off" (the class turns itself off in its constructor).
  Each frame `CGmActionCtrl::Action` runs `MyAction` of every active object in creation (placement) order.
* "solid" = the class adds that collision to the stage collision list (`ClinkCollison::Add`, g_pStage+0x3118C)
  in the frames named, so wrestlers are pushed out of it like any wall (part 4). A collision that is only
  tested, never added, is a trigger volume and blocks nobody.
* No gimmick calls a damage function: **damage comes from the reaction act's own motion data** [C: no gimmick
  calls `Da` / `SetDamage`; L: the acts carry the damage].
* Particles (types < 100) are visual only, except 30..34 (1.4). Types: 0 sprite / 1 polygon (always on);
  14..18 "NoActive" kinds (dormant until a birth flag or `ParticleEventStart`); 20 fountain surface; 22 spray.
  The "pool" = type 63 x3 at (10/20/30,0,0), used by GmCharAction 580 (generic move effect: when any wrestler is
  at act 4752 or 4753 frame 30, or 4788 frame 190, particle 63 starts at his bone 4 + (0,0,-5) turned by his yaw).
* SE = sound id given to `PlaySE_FromAttribute`; particle ids are GOBJ 00101 rows (another chat decodes them).
* Weapon numbers are HCTP weapon ids (stage file 1000 + 10 x id).
* Times are HCTP frames. `SetModelVanish(a, b)` stores both values **x 5/6** (this PAL build counts model fades
  in 50 Hz ticks; the data is written in 60 Hz frames) [C].
* "the 1.2 test" = the action-button test of 1.2; "mask n" = the hit test of 1.1 with that mask.

### 2.0 Room 30, Arena Back Entrance (stage 0x1E; GOBJ table 1)

| # | id | class | where (yaw) | params | what HCTP does |
|---|---|---|---|---|---|
| 0 | t32 | particle 32 (steam, type 24) | (60.19,-45,98.41) -135 | hit 2058, act 12047 | jet of valve 210; birth flag off until the valve opens; hurts (1.4) |
| 1 | t34 | particle 34 (steam) | (-54.29,-13.31,54.97) 110 | 2058, 12047, word 23 = 1 | jet of valve 215; hurts and releases paired acts |
| 2-4 | t63 x3 | pool | (10/20/30,0,0) | | |
| 5 | 201 | CGmShutter, **starts off** | (-15,-14,61) | model 1236; p0 25 open act; p1 34; p2 48; p3 1265 closing model; p4 30 close act | turned on by 208: plays 25, vanish (48-34, 48); at its end it turns itself off. `CloseShutter` (from 220): model 1265 plays 30; when that ends: activates 208, clears every 217's lamp flag, `InitArrangement` of 220 and of itself (cycle re-armed). No collision of its own |
| 6 | 202 | gmAttackObjAndWeapon | (35,0,-15) 60 | model 1243 cardboard; p0 **mask 12**; p1 2061; p2 33 object act; p3 12014; p4 226 weapon tag; p5,p6 -1; p7 0 one-shot; p8 32 idle | **solid** 2061 until triggered. Trigger: whipped wrestler or running strike touching it. Then act 33, collision no longer added, reaction 12014 (1..5) on him, **weapon 56** (cardboard box) from tag 226: act 15000, (40,0,-10), 'LIGH' +0xA4 = 1. Drawn at alpha 0.3 while a wrestler is inside x 20..50, y -1..1, z -20..20 |
| 7,8 | 203 | CGmWireNetting (instances 0,1) | (20,0,49.7) 90; (20,0,29.74) 90 | model 1242; p0 2063 wall; p1 2064 grab zone | **solid** 2063 always (2120 = top bar only, once broken). Grab: the 1.2 test on zone 2064 -> he plays **12045**, the wall (12045,0,1); he is put **at the wall's position with the wall's yaw**, his pos/yaw/part-0 matrix saved. While held: each press counts; the **12th press after the grab** -> `BreakNet`; **181 frames without a press** while still in 12045 -> saved pos/yaw/matrix put back, `JumpStop`, wall act 12060, released. `BreakNet`: wall (12046,0,1), his act field set to 12046 (frame 0), wall vanish (50,150), collision -> 2120 at the wall's pos/yaw, the partner panel (0<->1, 2<->3) breaks too (no act for anyone there) |
| 9,10 | 203 | CGmWireNetting (instances 2,3) | (50,0,19.75) 0; (70,0,19.75) 0 | as above | as above. Instances 0 and 2 write the cage cells (1.5): instance 0: x<-10 or z<-10 or y<-20 -> none; z>0 and x<20 -> outside (2); x>=20 and z>20 -> inside (1); instance 2: x<=0 none; z<20 outside; x>20 inside; fallback (instance 0, or broken): 15 (19 broken) < x < 45: z<=20 outside else inside. Wrestlers in 12045/12046 are inside |
| 11,12 | 206 | CGmThrowObject | (-23.58,-30,64.47) 180; (5.52,-30,64.47) 180 | model 1232 railing; p0 2050; p1 **340**; p2 28 fall; p3 42, p4 30 vanish; p5,p6 -1; p7 0; p8 0 | **solid** 2050 until hit; **mask 13**. Then act 28, vanish (42,72), collision gone -> the walkway edge is open (3.4). Reaction 340. Never re-arms |
| 13 | 207 | CGmShutObject | (-68.94,0,11.84) -90 | model 1233 crate; p0 2053 zone; p1 0 rest act; p2 12031, p3 12030 (not used by the code); p4 **12032**; p5 **12034**; p6 **12043**; p7 2054 | **solid** 2054 always. Idle, someone's root within 5 of 2053: (a) `CheckHammerObjNear` (he is the thrower, act 800 frame 50..56, facing within +-30 deg of the crate's yaw) -> crate (12034,0,2), `JumpActDouki(thrower, partner, 12034)`, **both put at the crate's position**, thrower yaw = crate yaw, partner yaw = crate yaw + 180; the partner is shut in; or (b) `CheckHammer` (running, own or whipped, yaw 150..210 deg from the crate's) -> crate (12032,0,1), he plays 12032 at the crate's pos/yaw. In (a) the shut-in man is immune while 12034 frame < 210. At **420** frames: crate (12043,0,1), he plays **12043** at the crate's pos/yaw (climbs out). Re-armed at **901**. `JumpIn(man)` (steam particle word 22): crate (12041,0,1), man put at (-80,0,-30), out at 300 with 12043, re-armed at 421 |
| 14,15 | 208 | CGmSwitch | (11.5,0,60); (-53,-31,105.14) | model 1235; p0 2056 zone; p1 12035; p2..p4 220, 201, -1 | the 1.2 test -> **12035**, his **x,z** = the switch's (y kept), `CMuku` turns him to the switch's yaw over 5 frames; activates 220 and 201; lamp flag on every 217; turns off every 208 until 201's close ends |
| 16 | 209 | CGmThrowObject | (22,-30,104.5) | model 1234 pipes; p0 2051; p1 340; p2 24; p3 60, p4 30; p5 211 (unplaced); p6 -1; p7 23 idle; p8 **148**, p9 bone 4, p10 60 delay | as 206; 60 frames after the hit **weapon 148** (lead pipe) is made at the model's bone 4, 'LIGH' +0xA4 = 1 |
| 17 | 210 | CGmSwitchOnOffParticle | (-9.6,-31,105.04) | model 1238 valve; p0 2057; p1 12036 open; p2 12037 close; p3 particle 32; rest -1 | the 1.2 test and >= **121** frames since the last turn. Closed -> **12036**, he is put at the **valve's full position**, valve (12036,0,1), particle 32 on, SE 0xA2; **210 only:** barrel stack 218 falls if it has not (its `EventStart`). Open -> 12037 / (12037,0,1), particle off. Yaw: within 0.1 rad (or past 3.1) of the valve's -> snapped, else `CMuku` over 10 frames. Auto-close **250** frames after opening. Busy until his act leaves the open/close act |
| 18,19 | 212, 213 | CGmComeOffObject | (40,-30.59,39.74); (60,-30.59,39.74) | model 1241; p0 2060 panel (attr 0x200); p1 221 / 222 | **solid** 2060 while intact. Knock-down rule 1.3 within the panel's bounding sphere: 1st -> shake 18 frames; **2nd -> `ComeOff`**: activates 221/222, `CGmModelFall` 50, vanish (20,20), `SetLeftDrop` (212) / `SetRightDrop` (213), and the other half comes off too. No act here: the fall is 3.4 (`CellCheck_BackOpenSpace` -> `MakeDrop`) |
| 20 | 215 | CGmSwitchOnOffParticle | (-33.5,-31,105.04) | as 210, particle 34 | as 210, no barrel link |
| 21,22 | 217 | CGmSwitchLight | as 208 | model 1246; p1 3001, p2 3000 light slots | lamp with the "on" ambient while its flag is set. Visual only |
| 23 | 218 | gmAttackObjAndWeapon | (45,-30,76) | model 1252 drums; p0 **mask 13**; p1 2069; p2 26; p3 12014; p4 224; p7 0; p8 0 | **solid** 2069 until it falls. Trigger: strike, whip, running strike, or valve 210. Act 26; reaction 12014 (1..5) **overridden the same frame by (12014, 0 or 4)** on whoever triggered it, even a striker; **weapon 57** (barrel) from tag 224 at (45, **+30**, 76). Alpha 0.3 while a wrestler is in x 35..53, y -31..-29, z 80..120 |
| 24 | 220 | CGmCrateAndWinch, **starts off** | (-15,0,90) | model 1264 crates; p0 1262 cart; p1 1263 shadow; p2 2062 moving coll; p3 29; p4 31 | `InitArrangement`: crates act 31, all three shown at (-15,0,90), `CObjMove` toward (-15,0,-11) (ratio 0.05, scale 4, 20), +0xC4 = 240. When on: models and 2062 follow the move; **solid** 2062 while moving and for 100 frames after a hit. On the way: `CheckCharaAttackAll(2062, 15)` (only striking / running / whipped wrestlers touching it); at the end: `CheckCollisionChar_NotMuteki` (any body). Hit: if he or his partner is in a paired act with +0x189 bits 2..4 = 2 -> the partner's +0x280 = 0, +0x364 = 2 (let go); else he plays **340** (not when in 12519). Activates 219 (no-op), vanish cart/shadow (60,160), crates (60,130), move stopped, crates act 29. **240** frames later: `CloseShutter` on 201, turns itself off |
| 25,26 | 221, 222 | CGmCollision, **starts off** | = 212 / 213 | p0 2103 (attr 0xDB box) | when on: **solid** 2103 (climb-out walls of the broken roof, 3.3) |
| 27 | 230 | GmWeaponPosRot | (-93.29,-30,98.15) -90 | weapon 9, act 15000, (-93.3, **+30**, 98.2), flag 0 | **weapon 9** (trash can) on its first frame. The data's y is +30, under the floor; the props there are at -30. Use -30 [L] |
| 28 | 231 | GmWeaponPosRot | (88,0,13) 90 | weapon 9 at (88,0,13) | trash can on the floor |
| 29 | 580 | GmCharAction | | | |

Unplaced (no instance; messages to them do nothing) [C]: 200, 204, 205, 211, 214, 216, 219, 223, 900; 224-226 are
data read by 218/202. 50000.txt: weapons **8** (lid) (-78,-31,85), **9** (-43,0,13); gates 201, 202, 204.

### 2.1 Room 31, Parking Lot (GOBJ table 2)

| # | id | class | where (yaw) | params | what HCTP does |
|---|---|---|---|---|---|
| 0,1 | t42, t43 | particles (type 16; 1250 / 1251) | (-128.3,0,21.38); (-98.3,0,21.38) | | dormant [L traffic] |
| 2-10 | t45..t53 | 45-47 (type 16, 1284); 48-53 (type 14, 1283) | (32..57, -6.6..-17.2, 60.04) 180 | | generator sparks: 311 turns 45 and 48 on at once (off at 40), 46/49 at 60 (off 100), 47/50 at 100 (off 140); 51-53 dormant |
| 11,14 | t55, t58 | 55 (type 18), 58 (type 16) | (-8.52,0,32); (5.73,0,31.98) | | car 310: crush smoke (on 10 frames), part-B smoke (off at 300) |
| 12,15 | t56, t59 | 56, 59 | (-14.35,0,-99); (1.19,0,-99) | | the same for car 318 |
| 13 | t57 | 57 (type 18) | (-167.68,0,21.38) | | dormant |
| 16-18 | t63 x3 | pool | | | |
| 19 | 310 | CGmBrokenCar | (-8.52,0,32) -90 | p0..p5 models 1269 body, 1270 dented body, 1271, 1272 part A, 1273 part B, 1274 glass; p6 2090 body; p7 2091 hit A; p8 2092 hit B; p9..p12 acts 34, 35, 36, 37; p13 2098 crushed body; p14 55, p15 58 | **solid** 2090 (2098 once crushed). **Hit A** (mask 13 on 2091, not in act 660, once): body act 35, glass act 39, part A (35,0,1) + vanish (30,130), model 2 act 35, wrestler **(12014, rand % 6)** (variant 0..5) + vibration; if B not yet: models 1 and 4 act 35; SE 0x21. **Hit B** (mask 13 on 2092, once): particle 58 on (off at 300), body becomes model 1 (dented) act 34, glass act 38, part B (34,0,1) + vanish (30,150), model 2 act 34, wrestler (12014, rand % 6); if A not yet: part A act 34. **Crush** (A and B done, `CheckDownAttack(2090)`: damaged this frame while falling-with-opponent or lying, y < -3.9, root inside the body's bounding sphere): body act 36, model 2 (36,0,1) + vanish (30,150), glass vanish, particle 55 on 10 frames, vibration, SE 0x6F + 0x21, collision -> 2098. **After**: mask 4 on 2098, or a knock-down on it -> body act 37, the whipped one (12014, rand % 6) |
| 20 | 311 | CGmPowerSupply (a CGmThrowObjectRepeat) | (44.26,0,54.36) | no model; p0 2071; p1 **12079**; p2 -1; p3 -1; p4..p11 0; p12 **300** | **solid** 2071. Mask 13 **and his \|yaw\| >= 135 deg**; no immune flag. Hit: sparks (above), `CDrawGlare(0,160,0xED)`, **`CChangeLightColor(160 frames, 0.15/0.15/0.15)`** (room lights down), reaction **12079**, re-armed after 300 |
| 21 | 312 | CGmMoveCar | (-180,-10,91.27) 179 | p0 1285, p1 1286 cars; p2..p4 313/314/315; p5 200; p6 1333 | background traffic on the path points; **no collision, no wrestler test** |
| 22-24 | 313-315 | GmObjectBase (kind 74) | (-90,-10,91.27); (150,-20,98.79); (269.86,-20,109.21) | | path points for 312 |
| 25 | 317 | gmHammerThrowAtk | (89.02,0,-6.25) 90 | box (85,-1,-100)..(100,1,30); p6 **12078** | root in the box and `CheckHammerObjNear` (thrower, act 800 frame 50..56, facing within +-30 deg of 90): `JumpActDouki(thrower, partner, 12078)`; thrower moved to the partner's position, then **both x = 84.02** (z kept); thrower yaw 90, partner 270 (whip into the trailer side) |
| 26 | 318 | CGmBrokenCar | (1.19,0,-99) 90 | 1326..1331; 2099, 2100, 2101; 34..37; 2102; 56, 59 | as 310 |
| 27 | 319 | CGmThrowObject | (45,0,48.5) | model 1239 fence; p0 2055; p1 12014; p2 93; p3 68, p4 60 | as 206: mask 13, solid until hit, act 93, vanish (68,128), reaction 12014 (1..5) |
| 28 | 320 | CVehicleForkLift | (-55.22,0,-56.45) 90 | 1317 lift; 1334 shadow; 2075 body; 1319 crate; 85, 86 crate acts; 2097 crate coll; 1336; 1341; 2076 | **get on** (`StandVehicle`): not in 12084, no weapon, press, Walk/Fight/Dash, his part-1 sphere (r 5) touching a ride sphere (r 10, at the lift +-10 along its local x) -> **12080 / 12081** by side, **his pos/rot = the lift's**, immune, +0x620 = driver. **Drive** (`CVehicleBase::OperationVehicle`): held 0x40 forward, 0x08 brake, 0x10 reverse, stick steers; press 0x80 gets off (act 12091). The lift pushes wrestlers through reflect spheres (`CGmVehicleReflect`, part 4). Dropped crate: wrestlers whose bones touch it (`CheackSphereCollisionCharBone`) and who are not lying -> `DoukiJumpAct(340)`; reloaded at 321 (2096) |
| 29 | 321 | CForkliftBoxSupply | (-87.78,0,-96.45) | p0 2096 | reload zone |
| 30 | 340 | CGmThrowObjectHIdden | (11.04,0,-34.62) 180 | model 1339 drum; p0 2104; p1 12014; p2 94; p3 46, p4 30 | as CGmThrowObject. Alpha 0.3 while a wrestler has z >= -30 and -4 <= x <= 26 |
| 31 | 341 | CGmThrowObjectRepeat | (81.37,0,44.69) | model 1340 box; p0 2105; p1 12014; p2 96; p7 95 idle; p12 **60** | **always solid**; mask 13; act 96 on a hit; re-armed after 60 |
| 32 | 580 | GmCharAction | | | |

Dead [C: never created]: 300, 316, 330-332 (skateboard). 50000.txt: weapons 35 (10,0,10), 102 (-10,0,-15); gates 205, 206.

### 2.2 Room 32, Training Room (GOBJ table 3)

| # | id | class | where (yaw) | params | what HCTP does |
|---|---|---|---|---|---|
| 0,1 | t35 x2 | particle 35 (type 16, 1312) | (-49.96 / -29.98,-26.19,90.5) | | shower steam (420 p7) |
| 2,3 | t36 x2 | particle 36 (type 16, 1310) | (-89.74 / -100,0,70.2) | | shower water (420 p1; instance = shower index) |
| 4,5 | t37 x2 | particle 37 (type 16, 1311) | (-49.91 / -29.67,0,81.54) | | second jet (420 p2) |
| 6,7 | t54 x2 | particle 54 (type 15, 1283) | (0.07,-12.01,24.88) | | TV sparks (435) |
| 8,9 | t60 x2 | particle 60 (type 16, 1325) | (-44.96 / -11.91,-49.85,29.87) | | wall debris (430) |
| 10 | t61 | particle 61 (type 16, 1332) | (-29.37,-17.38,30.69) | | wall dust (430) |
| 11 | t62 | particle 62 (type 16, 1283) | (-111.22,0,70.2) | | sparks for 469 |
| 12-14 | t63 x3 | pool | | | |
| 15,16 | 400 | GmLocker | (3.21,0,58.93); (-9.31,0,58.93) | model 1260 door A; p0 1261 door B; p1 **12071**; p2 70, p3 69 door acts; p5 2030 hit volume (z-15, not solid); p6 **12072**; p7 72, p8 71 exit acts | **mask 4**. Reaction 12071, then the locker's reaction act is cleared. He is **put at the locker's pos/rot**, immune, +0x18D b3; doors 70 / 69. After door B's 69 ends a **120**-frame timer runs and **his act frame is held back by 1 each frame** (frozen on the last pose). Timer out: doors 72 / 71, he plays **12072** (immune, b3). When door B's 71 ends: **weapon 55** (locker door) at door B's bone 4 - (21, 0, -0.24) with a spin; the locker is then done for good |
| 17 | 405 | gmToilet | (-80,0,29.64) | no model; p0 2032 hit; p1 1293 door; p3 84; p4 **12076**; p6 **12077**; p7 2032 door coll | **mask 4**. Hit: door state 0, he is put at the toilet's pos/rot, immune, b3; cool-down held at 60 while busy. Door frame >= 254: door state 1, he plays **12077** there. In state 0 with door frame >= 101 his frame is held back. State 1 and his frame >= 31: free, re-armable. Door collision (following the door bone) **solid** always |
| 18 | 415 | gmSandBag | (-40,-50,0.24) | model 1280; p0 2072; p1 1282 shadow; p2..p5 2, 2.5, 1.5, 0.5 | mask 0x1F. Strikes / running strikes / weapon strikes / whips push the bag (two-pendulum swing, SE 0x8A). While the swing (+0x98 + +0xCC) > 18 and within 50 frames of a push: every wrestler standing, walking, running, taunting, or standing / walking / running with a weapon, not immune, not already in 340/342, whose part-1 sphere (r 6) touches 2072 -> **340 or 342** (random), SE 0x8A. The bag's collision follows it and is **solid**. The swinging bag also cracks the wall (430) |
| 19,20 | 420 | gmShower | (-31.25,0,70.25); (-51.5,0,70.25) | model 1282; p0 **12086**; p1 36, p2 37 water; p3 2030 hit (z+2); p4 120; p5 1292 door; p6 92 door act; p7 35 steam; p8 1313 glass | **mask 4**. Hit: this shower's water 36/37 stopped, steam 35 started, doors 92, he is put at the shower's position with **yaw 0**, b3, cool-down 300; 10 frames later the water restarts (only if fewer than 7 wrestlers). Reaction 12086 |
| 21-23 | 425 | gmTrngMch | (-28.28 / 3.66 / 35.62,0,-19.42) | model 1287; p1 **6** radius; p5..p7 75, 76, 77 machine acts | no hit trigger. Get on: press, no weapon, Fight or Walk, root within 6 -> **12073** (levels 12073 / 12074 / 12075), **pos = machine pos, yaw = -90 deg**. Mashing raises the level (machine 75/76/77; `AddSmackdown`); press again or a paired act -> `JumpFight` (off); a sync act on him -> 12059 |
| 24 | 430 | gmBrokenWall | (-27.5,0,30) | model 1288 whole, p0 1289 broken; p1 2074 (sides) / p2 2073 (middle) colls; p5 60; p11 12014; p12 1318 falling piece, p13 1354 cracked | **mask 12**, or the swinging sandbag (sphere at the wall's position, 10 up, r 16): the state starts at 2; the **1st hit** (-> 3) shows the cracked model (SE 0x8C, particles 60/61); on the **2nd hit** (-> 4) the wall model becomes the broken one, the falling piece plays and **TV 435's EventStart** runs. Its collisions are **solid** until the break act ends, then both go; the broken wall and piece fade out over 80 frames from act frame 64 [C] (re_play_rules §9) |
| 25 | 435 | gmTVClash | (0.07,0,25.5) | 1290 TV, 1291 stand; p1 80, p2 81; p3 12014; p4 53, p5 54; p8 3200; p9 2094 | **mask 4**, or from the wall. EventStart: TV 80 / stand 81, sparks, `CMotionLight::Set(3, 7)` (flicker); at the act's end `SetStageLight` and a **weapon** (the TV) is made there. Collision **solid** [C Add; L when] |
| 26-29 | 440 x4 | gmRackWithObj | (-62.5,0,57.8) -90; (-62.5,0,43) -90; (47.8,0,17.4) 90; (47.8,0,2.6) 90 | model 1294; p0 78; p1 12014; p2 2030 | **mask 4**; shelf shakes (78) **every time** (re-arms itself; 60-frame cool-down). 2030 is a trigger only (the shelf body is room geometry) |
| 30 | 445 | gmRackWithObj | (-93.43,0,-17.69) -90 | model 1295; 79; 12014; 2030 | as 440 |
| 31 | 460 | gmAttackObjFade | (47.8,0,17.4) 90 | model 1322; p0 mask 4; p1 2030; p2 89; p3 12014; p4 30 | items on shelf #28: fall (89) when someone is whipped into the shelf, then fade |
| 32 | 465 | gmAttackObjWeapon | (-93.43,0,-17.69) -90 | 1323; mask 4; 2030; 90; 12014; p4 **7** | item on shelf 445: falls, then **weapon 7** at the model + (1, -5.01, 0) |
| 33 | 466 | gmAttackObjWeapon | (-62.5,0,43) -90 | 1324; 4; 2030; 91; 12014; **4** | item on shelf #27 -> **weapon 4** |
| 34,35 | 467 x2 | gmRackWithObj | (-45.84 / -72.16,0,-29.76) 180 | 1320; 87; 12014; 2095 | pipe stands, as 440 |
| 36,37 | 468 x2 | gmAttackObjWeapon | = 467 | 1321; 4; 2095; 88; 12014; **148**; offset (3.4,-10.9,1.71), rot 90 | pipes -> **weapon 148** each |
| 38 | 469 | gmWeaponHitEvent | (-122.44,0,70.2) | p0 53 weapon type; p1 1; p2 62 | effect only: a type-53 weapon hit there starts particle 62 [L] |
| 39 | 580 | GmCharAction | | | |

Dead: 410 gmBodySoap, 475 CGmDispWeaponAppointMotion. 50000.txt: gate 203, no loose weapons.

### 2.3 Room 33, Times Square (GOBJ table 4)

| # | id | class | where | params | what HCTP does |
|---|---|---|---|---|---|
| 0-31 | t13, t17, t21-t26 | particles 13, 17, 21, 22 (type 18), 23, 25 (17), 24, 26 (16) | rows at z +-198..+-380, y 3.09 | | street steam / vents; visual |
| 32-41 | t38 x5, t39 x5 | particles 38 (1118), 39 (1119) | (-178..-249,-0.49,165.28 / 131.77) | | window glass (550) |
| 42-44 | t63 x3 | pool | | | |
| 45 | 512 | GmHeli | (964.93,-9.31,295.2) | model 1114; p0 2000; p1 100; p6 513, p7 514 (tags read with `GetTblParam`); 1108..1112, 1116; 23, 24 | flies its own path. Ladder (`ChatchHeli`): heli low (world y > -65), press, no weapon, Walk/Fight/Dash, near the ladder (120 band) -> **12000**, attached. On it: `GmLadderControll` / `GmCharSync` (12xxx acts); `GmHeliAtariCheck` (its other case, a timer past 1200, never comes up: 360 is taken off first, 0x2411bc; found by svr-fighter): the rider hitting a pole top -> sparks, detached, **12503**. Creates the 4 poles below |
| - | 517-520 | GmTimesPole x4 (built by 512) | 517 (-223,-85,40) top 15; 518 (-5,-85,40); 519 (-123,-85,-159); 520 (107,-85,-159); models 1275..1278 | | **climb**: Walk/Fight/Dash, on the ground (\|y\| < 0.1), press, no weapon, pole free, horizontal distance < 10 -> **12009**, **put at the pole base, yaw = 90 deg - his angle around the pole** (facing it), immune. On it (`PoleAction`): stick / buttons pick the acts; after **600** frames -> **12510** (jump off) |
| 46-57 | 515-530 | GmCarMany (-> GmCarRun) x6, GmObjectBase lane ends x6 | lanes z 157.5 / 114 / 70, from x -598 / -667 to 547 / 477 | car kind from 540-543 (read by `CarData_RandomSelect`); start delays 200..900 | taxis drive the lanes. **Run over** (`ChecKRunColl`, speed > max/3): a wrestler **walking, running or taunting**, on the ground (y >= -1), not already in 12014, whose sphere at his root raised 10 (r 5) touches the car -> **(12014, 0)**, SE 0x6E. Standing in stance or lying is never run over. **Explode** (`CarBombCheck`, once): someone on the roof (y -25..-5; sphere 10 below his root, r 15, touching the car) who lands a dive (`AllDiveDageki`, sub 111), comes off the helicopter, or takes damage while falling with an opponent / lying -> `ChainExplosion`: particles, flash, SE 0x6D, camera shake, `GmExplosion` (r 70 / 140, not 16; who is hit: corrected in re_play_rules §11.4) |
| 58 | 531 | GmObjectBase (kind 60) | (968.32,-9.31,64.14) | model 1117 | plain model, no behaviour |
| 59 | 544 | gmWeaponHitEvent | (-248.57,3.09,357.12) | p0 52; p1 0; p2 25, p3 26 | effect when a type-52 weapon is thrown into it [L] |
| 60-63 | 550 x4 | GmShowWindow | (-151.5 / -99.57 / 4.13 / 49.38,-14,220.86) | p0 **12014**; p1 38, p2 39; p3 1115 glass; p4 2070; p5 **12**; p6 10; p7 60 | **mask 4**. Glass particles, glass broken, **weapon 12** (glass) at the window 10 up with act 15160, SE 0x9A; reaction 12014 |
| 64 | 580 | GmCharAction | | | |

Unplaced **but live** (read through `GetTblParam`): 513, 514, 517-520, 540-543 [C]. 50000.txt: gate 210.

### 2.4 Room 34, Outside the Arena (GOBJ table 5)

| # | id | class | where | what HCTP does |
|---|---|---|---|---|
| 0-3 | t25 x2, t26 x2 | particles 25 (17), 26 (16) | at (-173.88..14.36, 3.09, 380.27): far outside this room (data copied from 33) | visual |
| 4-7 | t40 x2, t41 x2 | particles 40/41 (1231) | (-18.31 / -37.48, 50.65, -33.89 / -5.57) | extinguisher spray, moved to the nozzle by 610 |
| 8-10 | t63 x3 | pool | | |
| 11 | 544 | gmWeaponHitEvent | (-248.57,3.09,357.12) | as room 33, outside this room [L dead in practice] |
| 12 | 580 | GmCharAction | | |
| 13 | 610 | GmSyoukakiControl | (-0.15,50.65,-33.89) | p0 2. Makes **weapon 13** (fire extinguisher) at its spot. A wrestler holding weapon 13: act 15080 frames < 4 reset the spray; act 15250 -> `ShotHigh`; with Walk/Fight and the button -> `ShotLow`: particles 40/41 at the nozzle, SE 0x9D, act 15090 on him; `GmSyoukakiShot::Hit` plays a reaction on wrestlers in the spray [C calls; L acts] |

Dead [C: never created]: 600-602, 630-635, 640-645, 650, 660-667, 670, 671, 680-683, 690, 691. 50000.txt: weapons
8, 9, 10, 13, 52 x2, 102 written `@w` (flag 0x10: placed or skipped by a rule test not traced [L]); gates 207, 209.

### 2.5 Rooms 35 and 36, Fountain Square (GOBJ tables 6 and 7)

Both place the same lions and fountains. Room 36 is the flooded square: its 00999 floor is 432 triangles of
attribute 0x0100E2 (water surface, read through `CGmFloodObservationInfo`) and it has **no lion plinths**; room
35's 00999 has the plinth walls (y 0..-12) and the statue faces [C data].

| # (35 / 36) | id | class | where | params | what HCTP does |
|---|---|---|---|---|---|
| 0-13 / 0-13 | t0, t1, t3..t7 | particles 0/1 (sprite), 3-7 (polygon) | basins (+-126, -20 / -8, -126) | | always-on fountain spray |
| - / 14,15 | t9 x2 | particle 9 (fountain surface, 1227) | (+-126,-4,-126) | | room 36 water surface |
| 14,15 / 16,17 | t11, t12 | particles 11/12 (spray) | (0,40,0); (0,46.09,0) | | central spray |
| 16,17 / 18,19 | t15, t16 | particles 15/16 (type 16, 1208) | (+-45,-10,-45) | | lion particles (700/701 p11) |
| - / 20-22 | t19 x3 | particle 19 (type 16) | (0,0,-150 / -102.36 / -60) | | room 36 only, dormant |
| 18-20 / - | t63 x3 | pool | | | room 36 has no pool and no 580 |
| 21 / - | 580 | GmCharAction | | | |
| 22 / 23 | 700 | CGmRion | (-45.78,0,-45.78) 45 | model 1205; p0 2010 (**never created**: no gimmick collision); p1 2011 + p2 **12006**; p3 2012 + p4 **12007**; p5 2013 + p6 **12005**; p7 1206, p8 12018, p9 1207, p10 12019 (broken lion: dead, its flag is only cleared); p11 15 | **run at it**: `CheckDash` = running himself (a whipped runner, +0x24B = 1, is refused) with yaw within +-5.7 deg of the zone's line, root in the zone (area test). Zone 2011: yaw ~ lion + 90 -> 12006; 2012: yaw ~ lion - 90 -> 12007; 2013: yaw ~ lion -> 12005. He gets **yaw = lion yaw, position = lion position**, the act, then his vt+0x44 reset (the act's root motion carries him up). On top (12008 / 12011 / 12012): a timer counts; **holding button 0x40**, or **601** frames -> **3550** (dive off), lion free. Alpha 0.3 while a wrestler is in the box lion x +-20, z +10..+50 |
| 23 / 24 | 701 | CGmRion | (44.22,0,-45.78) -45 | as 700, p11 16 | as 700 |
| 24 / - | 702 | CGmFloodObservation | (0,70,0) | 2021, 2023, 1 | holds the flood state; nothing ever sets it past 0 -> **no flood** [C: only the constructor writes it] |
| - / 42 | 709 | CGmFloodObservation | (0,70,0) | 2021, 2023, 0 | room 36: per wrestler "in water" (`CheckInSurfaceOfWater`: sphere part 1 r 4.5 vs 2021, or the area test) |
| 25 / 25 | 703 | GmObjectBase (kind 27) | (0,100,0) | model 1209 | plain model |
| 26 / 26 | 704 | GmObjectBase (kind 28) | (0,-24,72) | p0 2018 | data only, never used - dead |
| 27,28 / 27,28 | 705, 706 | CGmFountain | (+-126,0,-126) | 2017 water, 1225 / 1226 models, 2025 basin | animates the water; no wrestler test |
| 29-40 / 30-41 | 708 x12 | GmObjectBase (kind 34) | basin centres, yaw 0..300 step 60 | p0 2024 | data only, never used - dead |
| - / 29 | 707 | CGmTower | (0,0,0) | 1218..1221; acts 20, 21, 22; 2019, 2022 | falls only at flood state 2 -> never; its standing collision is **solid** [C Add; L condition] |
| 41,42 / - | 710, 711 | GmFountainThrow | placed (126,0,126); centre from p0,p1 = (-126,-126) / (126,-126) | | thrower on the ground (y >= -2), **act 800 frame 48..50**, +0x24B = 0, within **24.5** (dist^2 <= 600) of the centre, facing within +-22.5 deg of the centre->him line -> both moved to centre + RotY(that angle) (0,0,-25), `JumpActDouki(thrower, partner, 12027)`, thrower yaw := partner yaw, +0x18B b0 and +0x18D b3 on both |

50000.txt: room 35 gate 208 and `@w` weapons 8, 9, 10, 102; room 36 `@w` weapon 3.

---------------------------------------------------------------------------------------------------
## 3. Climbing, heights, ledges

### 3.1 Where climbing is decided

HCTP has **no climb spots**: climbing comes from the wall triangle the wrestler is pushed against [C].
* Every frame `CReflectControl::Action` clears the touched-attribute bytes (+0x177..+0x17B, +0x17E, +0x17F),
  then `PlaceStandard` pushes his body sphere out of every collision (part 4). When a triangle with a non-zero,
  non-0xFF low byte pushes him, that byte goes to **+0x17B** and the triangle's normal to **+0x150** [C].
* `CaseDash` (0x1ee6f0) is the state handler while **running** (`Dash`). It computes s3 = 2 ("ran into a wall
  head-on") when his push-back vector (+0x130) is not tiny (|x| or |z| > 0.1) and comes from the front: with no
  stick held (+0x249 = -1) its direction relative to his facing is within 0x681..0x980 of 4096 (146..214 deg),
  otherwise outside +-135 deg. s3 = 0 when he is stopping (sub 2) or a 'MUKU' turn is running [C].
* Only then, with +0x17B != 0, the attribute picks the act (table 3.2) [C]. **A walking or standing wrestler
  never climbs a wall in HCTP**: every wall climb is a run into it [C: the only readers of +0x17B that start
  climbs are CaseDash and CaseWeaponDash; CaseFight reads it only for 0xDB].
* "whipped" below = `MadeDash`: running with +0x24B = 1 (an Irish-whipped runner). "own run" = running himself.
* `ClimbOK` (0x1d3630): his yaw within **45 deg** of facing into the wall (wall normal angle + 180), and his
  body parts +0x80 / +0x90 (feet [L]) at y > -2.9 (on the ground). Fails -> `JumpStop` (he stops) [C].
* `SetClimbRot` (0x1e1980): **yaw = angle of the wall normal (+0x150) + 180 deg** (he faces into the wall). His
  position is **not** moved: the climb act starts where the push-out left him, against the wall [C].
* After the act is chosen most branches set +0x188 bit 7 and **clear +0x18B bit 3 (gravity off)** (some also
  +0x18A b6, +0x18B b0, +0x18D b3: listed). All of these return to the wrestler's defaults at his next act
  change (5.3) [C].

### 3.2 Wall attributes (low byte of the HMD word), CaseDash order [C]

| attr | rooms using it | needs `ClimbOK` | act (own run) | act (whipped) | extra |
|---|---|---|---|---|---|
| 0xFE | 31 (cars 2090/2098 x16, 00999 x2) | yes | 256 | 262 | gravity off, 188 b7 |
| 0xFB | 30 (00999: crate side) | yes | (256, 1) | 664 | |
| 0xFD | 30 (crate top -> walkway) | no | (256, 2) | (262, 2); whipped while +0x160 is set -> `JumpActDoukiWithWeapon` 15740 or 15750 (chosen by his yaw against that object's, 45 / 135 deg bands [L]), he is put at that object's position (+0x160 = the object he carries or holds [G]) | |
| 0xDD | - | yes | 12016 | 12016 | |
| 0xDC | 31 (00999 x2) | no | 12523 | 12523 | **the climb onto the trailer** (re_play_rules §10.5): 34.4 up, 12.3 forward; sets 18A b6, 18B b0, 18D b3, 188 b7: no wall push-out during it |
| 0xFC | - | yes | (256, 3) | (262, 3) | |
| 0xF6 | - | no | 1671 (not inside a Hell-in-a-Cell) | same | |
| 0xF7 | - | no | (256, 2) | 679 | |
| 0xF4 | 30 (ladder) | no; `GmLadderCheck` | **263**, refused if anyone is in act 282 or another wrestler is in 263 within 10 / 10 / 3 (x / z / y) | same | **pos forced to (-46, 0, 55), yaw 180 deg** (stage 30 only) |
| 0xF2 / 0xF3 / 0xF0 / 0xF1 / 0xEE | - | no | 265 / 266 / 267 / 268 / 271 | same | |
| 0xED | - | whipped: no | (falls to the 0xF5 test) | stage 25: 677, else 664 | |
| 0xF5 | - | yes | 294 (+0x170 = 3, or 1 if x < 0) | z > 70: 291; \|x\| < 22.5: 262; else 291 | |
| 0xE6 | 33 (00999 x7) | no | **12517** | same | |
| 0xE7 / 0xE8 | - | no | 12516 | same | |
| 0xE0 | 33 (00999 x2, Times Square ladders) | no | **12069**, refused while anyone is in 12069 / 12070 | same | |
| 0xE5 | - | yes; and -3.70 <= x <= 3.70 | 256 | 262 | |
| 0xD9 | - | yes | (256, 2) | 664 | |
| 0xE4 | 35 (2018, never created) | - | stop | flood on and whipped: (12503, 111), pushed 2 x (-0.45 along his facing) and 0.3 up, 'GRAV' vy -0.5 | dead (no flood) |
| 0xE3 | 35 (fountain basin 2017 x12, 00999 x32) | no | **12021** | same; but a thrower in act 800 at frame 48 (tick 48) instead plays **12027** and his partner (12027,0,1) (the fountain throw, as GmFountainThrow) | |
| 0xE2 | 36 (00999 water x432) | no | 12028 | same | |
| **0xDF** | 30 (cage panels 2063/2066, 00999 x2) | **no** | **263** | same | |
| 0xDE | - | no | 12038 | same | sets 18A b6 |
| other non-zero | | | `JumpStop` | | |

Room 35's lion box 2010 carries 0xE9 / 0xEA / 0xEB, which CaseDash does not handle; and 2010 is never created
(2.5). The lion climb is CGmRion's own run test (2.5), not a wall attribute [C].

`CaseWeaponDash` (running with a weapon) also reads +0x17B: only 0xFE, for the climb with the weapon in his hands, act 15180 (room 31 only: its cars and its box). The roll into the ring, the same act, is the apron's (+0x177) [C, re_play_rules.md 17.35].

### 3.3 Climbing out of the broken roof (0xDB) [C]

In `CaseFight` (standing / walking state), reached after the strike button (0x40) branch [L: also one other
branch]: touched attribute **0xDB** (collision 2103 of 221/222), stick held, **human player only**
(`GetComActive` false: the CPU never does this), and the stick direction (camera-turned) dotted with the wall
normal (+0x150) < -0.5 (pushing into the wall) -> **12092**, and a `CMuku` turns him to `GetClimbRot` (into
the wall) over 8 frames.

### 3.4 Ledges and dropping [C]

* `HicDrop` (called first thing in `TransactionCase`, every frame, unless loading): skipped in act 660 and for
  a diving strike unless sub 0x70; in Hell-in-a-Cell rules it is the cell roof code; otherwise
  `HicDrop_BackStage`: stage 30 -> `CellCheck_BackOpenSpace`, stage 33 (0x21) -> `CellCheck_TimesSquare`. A
  true result skips the rest of his frame's state handling.
* `CellCheck_BackOpenSpace` (room 30), **every frame**: wrestler not in 660 / 667 / 263 / 12572, not lying,
  y <= -20 (high up), and his body point (the vector at +0xF0 [L: a body part]) at x >= -50 and z <= 57 - i.e.
  high up but **outside** the walkway (z > 64) and the crate tops (x < -56): he is over the room, so he is
  nudged off the edges he could catch on, root and body point together:
  * 15 < x < 18 (just west of the cage's left wall): x -= 7, 'GRAV' vx = -0.1; and if z > 55 also z -= 7, vz -0.1;
  * x <= 15: z -= 7, vz = -0.1; z < 20 (in front of the cage): z -= 7, vz = -0.1;
  * else, LeftDrop set, y < -28 and 30 < x < 50, 30 < z < 50 (over the left roof hole): pushed 7 toward its
    middle on each axis outside 35..45 (vx / vz +-0.4); RightDrop the same for 50 < x < 70 (middle 55..65);
  * if anything moved: `MakeDrop`, and true.
* `CellCheck_TimesSquare` (room 33), every frame: not in 660 / 667, **standing, walking, running or taunting**,
  and -109 < y < -75 or -59 < y < -30 (two heights with no floor to stand on [L]): z -= 5, 'GRAV' vz = -0.5,
  `MakeDrop`.
* **`MakeDrop` (0x1e6ea0) plays 660 on a lone wrestler too** (corrected 22 Dec, re_play_rules §8.6).
  `GetAllSync` lists his whole sync chain; a lone man's chain holds only himself. Each entry that is him gets
  `JumpAct(660)`. Every other entry (a partner) is let go by `EtcDown`: 1 → act 0, 2 → act 0 / 1, 0 (standing) →
  `JumpFight` [C].
* Gravity (`CCharGravity`, link 'GRAV', 0x1cc7e0): velocity (+0x40, +0x44, +0x48); g = 0.09 an update for every
  man (re_play_rules 8.7). Each frame x += vx, z += vz; **only when +0x18B bit 3 is set** y += vy. On the ground (+0x17C b0)
  or not above y -0.1: a landing with vy > 0.7 while walking / standing / running plays **285**; vy = 0; vx, vz
  x 0.8. The code itself only clamps at y = 0 (sets +0x17C); higher floors stop him through `PlaceStandard`
  (part 4) [C; L the floor side].
* So **"gravity off during an act"** = +0x18B bit 3 cleared after the `JumpAct` (all wall climbs, 3.1); **"back
  on"** = his next act change, which reloads the default flag bytes (5.3).

### 3.5 Jumping down (`GapIn`) [C]

Room 30 only (`CPossible::GapInBkStg` checks stage 30). In `CaseFight`'s action branch [L: the pick-up / climb
button branch, after `GetWeapon`, `ChainbarUp`, `HicInOut`, `LadderDown`, `RingOut`]:
`GapIn_BackOpenSpace`: y <= -28 and x >= -50 and either
* x < 17, stick dir 0 and z < 70; or
* x > 20 and z <= 55, and (stick dir 0: always; stick dir 2: x < 30).
Then **yaw = dir x 45 deg + 180 deg** (raw pad direction, not camera-turned), act **12572**, `SetGapPos`:
stick dir 0: z = 63 if x < 20, else z = 23; any other dir: x = 23. (`SetGapPos` also has a stage-31 branch,
x = 93, that `GapInBkStg` never reaches - dead.)

### 3.6 Ladders down (`LadderDown`, table `stLadder` 0x467980) [C]

Two entries, both stage 33: point (-50, -60, 175) and (130, -60, 208), stick dir 0, act 12070, yaw 180 deg.
Within 10 horizontally (dist^2 <= 100) and 1 vertically of the point, with that stick dir and `LadderActCheck`
true: he is put on the point (pos and part-0 position), act 12070, yaw 180 [C; the act's sub / the second
act id 12069 is the climb up via 0xE0].

### 3.7 Fights on top [C/L]

Nothing special: the walkway, crate tops, cage roof and car / taxi roofs are ordinary floor triangles, and
all moves work there [L]. What reacts to fights up there: the roof halves (2nd knock-down on a half, 2.0),
the cars' crush and the taxis' explosion (knock-down / dive on the roof, 2.1 / 2.3), the walkway edges and the
open roof (3.4), and the cage cells (y < -20 is "no cell" for instance 0: no hit veto up there).

---------------------------------------------------------------------------------------------------
## 4. Body against world

### 4.1 One push-out for everything [C]

* Every wrestler (and weapon, vehicle) has a `CReflect`: a body sphere. `CReflectControl::Action` (0x1de9a0)
  runs once per frame over all of them:
  1. clears the touched-attribute bytes;
  2. **wrestler vs wrestler**: for each pair, unless either has +0x188 bit 0 = 0 (collision off) or +0x18B bit
     0 = 1 (no body push), and unless they are synced together (a paired act), `CReflect::Han`: cube then sphere
     test, then both are pushed apart (half each, 0.5; walking / running and Hell-in-a-Cell gap cases change the
     share) [C calls; L exact share];
  3. **body vs world**: `PlaceStandard` for each wrestler with +0x188 bit 0 set and act != 1682;
  4. `SetLocTrn` writes the result back to his position; in the arena `RepulsionSquare` keeps the ring.
* `PlaceStandard` (0x1dd8a0) walks the stage collision list (g_pStage+0x3118C: the room's own collision **plus
  every gimmick collision added this frame**, plus other objects' collision packs) and, for each pack whose
  bounding sphere he touches, calls `objTriangleCollisonPac::Collison(sphere)`, which **moves the sphere** out
  of each triangle: the centre is put in the triangle's frame, and if it is over the triangle and closer than
  the radius it is set to exactly the radius in front of the face (pass 0); then vertex and edge passes [C].
  A triangle whose word has byte 2 = 1 (e.g. room 36's water 0x0100E2) gives a **step**: x and z are put back
  and the sphere is lifted by the larger horizontal push instead [C]. Byte 2 = 2: only for spheres with flag
  0x80; byte 2 = 3: also blocks spheres with flag 2 [C].
* The pack's owner may be another object with a 'REFL' link (a moving prop, a wrestler's body pack): then half
  of the push he got is handed to that owner (+0x140 / +0x148) so the two push each other [C].
* Walls never set a position directly; a wrestler moves (walk, run, root motion, gravity) and is pushed back
  every frame. The push-back vector (+0x130) is what `CaseDash` reads to see "ran into a wall" (3.1) [C].

### 4.2 The flags that change it (all on the wrestler) [C]

| flag | effect |
|---|---|
| +0x188 bit 0 | collision on at all (off -> no `PlaceStandard`, no body push) |
| +0x18B bit 0 | no wrestler-vs-wrestler push for him |
| **+0x18A bit 6** | walls are still tested (attribute recorded) but **the push-out is undone**: he passes through. Set by the gimmicks that place a wrestler for an act (valve 210 / 215 (`CGmSwitchOnOffParticle` 0x2ce8e8 / 0x2ce948), crate, locker, toilet, treadmill, forklift, lion, pole, cage wall, crate climb-out, fountain throw ...). **Not** the wall switch 208: `CGmSwitch` / `CGmSwitchBase` never touch +0x188..0x18F, and `GetDefStsBit(12035)` = 0 (svr-fighter, 22 Dec) [C] |
| +0x188 bit 5 | same as +0x18A b6 |
| +0x18D bit 3 | sphere flag 2: ordinary triangles (byte 2 != 3) are ignored [C test; L meaning] |
| +0x18B bit 3 | gravity on (3.4) |
| +0x188 bit 2 | gimmick-immune (1.1) |
| +0x188 bit 7 | set by wall climbs (meaning not traced) [G] |

All of them are reset at his next act change from his default copy (+0x190..+0x197) [C, 5.3].

### 4.3 Moving props [C]

* A moving prop's collision is a `objTriangleCollisonPacWeaponMove` pack moved each frame with `Move(pos, rot)`
  and **added to the list every frame it should block** (cart 220 while moving, sandbag,
  taxis `GmCarRun`, toilet door, CGmShutObject 2054). Wrestlers are pushed out of it like out of any wall, the
  same frame (4.1).
* The forklift and its crate are **not** in that list (corrected 26 Dec): only its reflect spheres (`CGmVehicleReflect::AddReflectSphere`) push wrestlers [C], re_play_rules 17.6.
* Hit gimmicks that fall (206, 209, 202, 218, cars' parts) stop adding their collision when triggered, so the
  space opens [C].

### 4.4 During grapples and paired acts [C/L]

* Paired wrestlers (synced) are not pushed against each other (4.1 step 2) [C].
* A wrestler put somewhere by a gimmick carries +0x18A b6 for that act, so the act's root motion is not fought
  by walls (he can end inside a prop: the act's own data is trusted) [C flags; L intent].
* Ordinary grapples: both keep normal world collision (no +0x18A b6) [L: the grapple code was not read].

---------------------------------------------------------------------------------------------------
## 5. How acts end

### 5.1 Starting an act [C]

`C3DObject::JumpAct(act, sub1, sub2, startFrame, callHook)` (0x1c08b0): +0xB8 = previous act, +0xA4 = act &
0x7FFF (bit 15 -> +0xBC flag), +0xC0 = 0, +0xA8 = sub1, +0xAC = sub2, **+0xB0 = start frame** (in ticks, 5.4),
+0xB4 = 0 (ticks since start), then (when callHook) the object's `ExAction`.
`CChar::ExAction` (0x1bfc30): `CSyncAct::DelSync` (**any act change breaks a pairing**), **flag bytes +0x188..
+0x18F reloaded from +0x190..+0x197**, +0x18B b0 and b5 cleared, other per-act housekeeping. Gimmicks set their
own flags after `JumpAct`, so they hold for exactly that act.

### 5.2 The jump operations in the motion data [C]

The event block of a key record (bit 7 records, `CAttribute::SetAttr` 0x1b35c0) can change the act:

| op | bytes | effect |
|---|---|---|
| 0x01 | n | frame := 2n (loop / skip inside the act) |
| 0x0A | u16 | frame := 2 x u16 |
| 0x30 (48) | act8 | `JumpAct(act8)` |
| **0x31 (49)** | u16 act | `JumpAct(act)` |
| **0x32 (50)** | u16 act, s1 | `JumpAct(act, s1)` |
| **0x33 (51)** | u16 act, s1, s2 | `JumpAct(act, s1, s2)` |
| 0x02 | act8, f | `JumpAct(act8, 0, 0, 2f)` |
| 0x03 | u16 act, s1, f | `JumpAct(act, s1, 0, 2f)` |
| 0x53 | u16 act, s2, f | `JumpAct(act, 0, s2, 2f)` |
| 0x34 | | frame := 0, sub1 += 1 (next variant) |

These are the "jumps to 2011's downs 443 / 448 / 476" etc. the converter keeps or drops.

### 5.3 The last frame [C]

`CMotionData::SetKey` asks `CEKey::GetData` for the frame; past the end it gets -1 and **sets no pose**: the
wrestler **holds his last pose** while the tick keeps counting. Nothing in the motion player starts another
act. So an act ends only by (a) a jump op in its data, (b) the state code (`TransactionCase` / `Case*`) that
watches the act and frame, or (c) a gimmick watching frames (the crate's 420, the locker's timer, the shower's
cool-down ...). Gimmick objects use `CGmModel::IsMotionEnd` for their models.

### 5.4 Ticks, frames and PAL [C]

* +0xB0 counts **60 Hz ticks**; a data frame is tick >> 1 (motion data is 30 frames a second).
* On this PAL disc `SetKey` adds one extra tick every 6th (when tick % 6 == 5): 6 ticks per 5 updates, so the
  game updates at 50 Hz and animations keep real-time speed.
* Act-frame tests in gimmicks are in ticks: "act 800 frame 50..56" = data frames 25..28; "12034 frame < 210"
  = 105 data frames.
* Gimmick timers (+0x70, +0x90, cool-downs) count **updates** (50 per second on this disc; the same numbers on
  an NTSC disc would be 60 per second [L]). For a 60 Hz port use the numbers as 60 Hz frames [L].
* Model fades (`SetModelVanish`) are stored x 5/6 [C].

### 5.5 How a paired act releases both [C]

* `JumpActDouki(a, b, act)`: a random sub (rand4) when the bank has variants; a plays (act, sub, 0), b plays
  (act, sub, 1) (track 1 is the partner's), 'CPRO' links, `SetSync` pairs them, their hit lists cleared,
  `DoukiAction` runs their actions in lockstep.
* The pairing ends when **either** changes act (`ExAction` -> `DelSync`), e.g. by a jump op at the end of the
  paired act, or a gimmick / damage `JumpAct`.
* Forced releases: `MakeDrop` (660 on him, the others to 0 / stance), the cart (partner +0x280 = 0, +0x364 = 2),
  `DoukiJumpAct` (steam: the reaction on him, partners to 0 or stance), `GmExplosion`.

---------------------------------------------------------------------------------------------------
## 6. What re_gimmicks.md gets wrong (corrected here)

1. Particle record: hit collision and reaction act are at +0x4C / +0x50 (words 19 / 20), plus +0x58 (shut in
   crate 207) and +0x5C (also hits paired partners) - not words 13 / 14.
2. "Unplaced tags have no instance, so they are dead": true for messages, but tags can be **read as data**
   through `GetTblParam`: room 33's 513, 514, 517-520 (the four poles) and 540-543 (taxi kinds) are live.
3. Cage wall: the break comes on the **12th button press after the grab** (+0x1DA is the pressed-this-frame
   edge), not "about 11 presses"; 181 frames without a press lets go.
4. Crate 207: 12034 is the *thrower* near the crate (act 800 frame 50..56, facing the crate's way) shutting his
   partner in; **12032 is anyone running into the crate front** (own run or whipped). Climb-out at 420 (300
   after `JumpIn`).
5. Climbing: the 0xFB / 0xFD / 0xFE choice is **own run vs whipped run** (`MadeDash`), not walk vs run. All
   CaseDash climbs need a run into the wall head-on; walking into a wall never climbs. 0xDF does not check
   `ClimbOK`.
6. 0xDB climb-out: human players only (the CPU cannot), stick into the wall (dot < -0.5).
7. `MakeDrop` plays 660 on him alone or paired (corrected 22 Dec; an earlier version said lone men only fall).
8. Jump-down yaw = pad direction x 45 deg + 180 deg; only pad directions 0 and 2 qualify.
9. Cart 220: while moving it only hits wrestlers who are striking, running or whipped (mask 15); standing ones
   are hit only when it has arrived.
10. Barrel stack 218: whoever triggers it (even a striker) is forced into (12014, 0 or 4) by 218's own code.
11. Lion (rooms 35/36): the dive is **button 0x40 held**, not the action button; whipped runners cannot climb.
12. Rooms 35/36: the lion's collision 2010 (with 0xE9-0xEB) is never created; room 35's plinths are in 00999,
    room 36 has none.

---------------------------------------------------------------------------------------------------
## 7. Not traced (still unknown)

* Which face button the pad bits 0x80 (action), 0x40, 0x20 are [G: 0x80 the pick-up / action button].
* `CReflect::Han`: the exact share of the wrestler-vs-wrestler push and the walk / run cases.
* `objTriangleCollison` vertex / edge passes and the sphere flags 1, 4, 0x10, 0x20 in detail; what +0x188 b7
  does; what +0xF0 points to.
* gmBrokenWall: the exact crack-stage count per hit (the break is on stage 3); gmTVClash's weapon id.
* GmHeli / GmTimesPole / CVehicleForkLift: the per-button act tables while riding / on the pole / driving.
* `GmSyoukakiShot::Hit`: the reaction acts of the extinguisher spray.
* The `@w` weapon flag (0x10) in 50000.txt: which rule test places or skips those weapons.
* The damage each reaction act does (it is in the acts' event data, not in the gimmick code).
* The CPU's use of gimmicks (`CComMacro_*`, `CAroundInfo::ST30CageOn`, `CMovesInfo::CanGoUp` /
  `BackStageObjWall`) - not read here.

## 8. Room 35: the match camera that never frames the wrestlers (17 Dec)

Marks as above: [C] read in code or in a run's own numbers, [L] inferred from them, [G] a guess.

### 8.1 Cause: the test's parked CPU, not the room

* **Every failing run of room 35 parks person 2.** `room.ps1 -Mode walk -Park auto` (baseline.ps1) sets
  `SVR2011_TEST_HCTP_PARK1`. `roomdata.py park_spot` picks the free ground place *farthest from the box centre*.
  Every frame `HctpBeforeFrame` (src/hctp_room.cpp) then `PlaceBody`s wrestler 1 (KANE, the CPU) there, before the
  game's update. [C]
  * The park spots, and their distance from his match start (125, -450):

    | room | park spot | distance |
    |---|---|---|
    | 32 | (178.7, -376.0) | 91 |
    | 31 | (212.4, -349.1) | 134 |
    | 33 | (255.2, -350.4) | 164 |
    | 34 | (250.0, -338.0) | 168 |
    | 36 | (16.0, -250.0) | 228 |
    | **35** | **(455.1, -270.8)** | **376** (the room's box: x -12.9..482.9, z -588.8..-258.0) |

    [C: the logs' first `coll` lines, r2_batch_log.txt `park: 455.1,-270.8`]
  * r2_hctp35_walk, r3_hctp35_next, r3_v35_* (all, lions, …) and r2_d35_* all park there. [C]
* **The parked CPU's body flies away from him.** The CPU still walks at the player. The park writes +288, the body
  and its +704 / +768 copies every frame; then the game's update moves him again.
  * r2_hctp35_walk, i=1 [C: hctp_updates.log, frames 2290-2300]:
    * His +288 runs from (417.8, -2.6, -294.4) to (102.9, -23.8, -491.0) at (-35.2, -2.4, -21.9) a frame, then
      jumps back to the far end. That line passes through the park spot (455.1, 0, -270.8).
    * His body (`*(f+304)`) is carried the same way past him: (-301, -63, -706) at u 2280, (-1016, -105, -1164) at
      u 2373.
  * State dumps agree [C: state_clock_000600]: "position" (-596.4, -48.0, -841.9), "root" (128.2, -15.3, -454.2).
  * The park writes positions only. What carries the body (run speed, root motion counted from a re-based act start)
    was not traced. [L]
* **The match camera frames the bodies.** Our `sub_82227690` hook reads each competitor's `*(f+304)` (+0/+4/+8)
  [C, match_types.cpp]. With two people it keeps the game's own sphere "around every competitor" [L: the hook's
  comment; the native code was not read]. In an HCTP row, `frame_heights` also moves the centre up to the flung
  body's height (y -105) [C]. So the sphere's centre is hundreds of units off EDGE, in the empty square: the
  pictures.
* **Distance between the two bodies the camera frames** [C: hctp_updates.log, every update]:

  | run | median | p90 | max |
  |---|---|---|---|
  | r2_hctp35_walk | 564 | 849 | 1293 |
  | r2_hctp36_walk | 185 | 262 | 598 |
  | r2_hctp31_walk | 129 | 239 | 545 |
  | r2_hctp33_walk | 141 | 209 | 433 |
  | r2_hctp34_walk | 116 | 187 | 506 |
  | r2_hctp32_walk | 72 | 111 | 416 |
  | **r2_hctp35_ai** (nobody parked) | **14** | **27** | **58** |
  | r2_hctp36_ai | 12 | 24 | 58 |

  b_hctp35_walk's state dumps give a median of 298 [C]. The gap grows with the park distance, and 35's is the
  largest. [L]
* **Room 35 itself frames fine.** r2_hctp35_ai (both CPU, no park) shows both wrestlers in all 12 shots [C:
  sheet.png]. b_hctpfountain_door (ai, no park) frames them too [C].
  * So the converter's offsets, box, the +127.5 z move and the stage collision are not the cause.
  * The +127.5 move keeps room 35's collision at z -588.8..-258.0, inside 2011's |z| < 600 cells [C: arena.pac HMD,
    690 records, all frames orthonormal, x-range words match their corners].
  * `camera_height=45` and `box=` are written the same way for every room [C: build_room.py].
* **Room 36 has the same fault, milder.** Its park spot is 228 away: the camera stands far out and the wrestlers
  are small but in the picture [C: r2_hctp36_walk sheet]. The hctpfountain world (rooms 35 + 36) has no fault when
  nobody is parked [C].

### 8.2 The change (test side; the core owns the aid)

Owner: **core** (the test aid in src/hctp_room.cpp and the camera hook in src/match_types.cpp), with the test
script. Nothing changes in the converter or in game play: without `SVR2011_TEST_HCTP_PARK1` nothing changes. Either
change will do; (a) is the smaller.

* **(a) Leave the parked wrestler out of the framing.** At the top of the `sub_82227690` hook's competitor loop
  (match_types.cpp):

  ```cpp
  static const bool parked = std::getenv("SVR2011_TEST_HCTP_PARK1") != nullptr;
  if (parked && i == 1) continue;   // (test aid: the parked CPU is not framed)
  ```

  Then, for `n == 1` (before `frame_heights`), write the sphere around that one wrestler:

  ```cpp
  if (parked && n == 1) {
    WrF(base + sphere + 16, xs[0]);
    WrF(base + sphere + 20, ys[0] - 10.0f);
    WrF(base + sphere + 24, zs[0]);
    WrF(base + sphere + 32, 20.0f);
  }
  ```

  The radius 20 is a guess [G]; the stock framing of one standing man is about that [L: r2_hctp35_ai's median gap
  14 gives a sphere of about 7 + a margin].
* **(b) Park him nearer, so the gap stays small.** In `roomdata.py park_spot`, take a free place 60-100 from the
  fight box centre, not the farthest one. This still frames both men, and the drift stays (~2x the park distance).

Not recommended: a cap on the sphere radius for HCTP rows. Real matches never show the gap: 58 at most across
r2_hctp35_ai and r2_hctp36_ai [C].

### 8.3 HCTP's own backstage camera (to match, not needed for the fix)

* **Which camera.** `MakeCamGame` [C]:
  * `CCamGame20` (a turning camera) when `IsRotCamera`: g_pStage+0x311B0..B8 is non-zero. Only the stage entry
    50004 sets that, as "%f %f %f", and no backstage room 30-36 has a 50004.
  * Else `CCamGame5` in the arena (`IsArena`).
  * **Else `CCamGame3`: every backstage room, room 35 included.**
* **Its start** (`InitChar`) [C]:
  * Target = the mean of the wrestlers' +0xE0 positions.
  * Eye = target + (0, -20, -70) for a 1-on-1 with none of rule bytes 0x06 / 0x0E / 0x11-0x14 / 0x18 set, else
    (0, -40, -70). -Y is up; the eye is on HCTP's -z side, which is our +z after the half turn.
  * Pitch = `RotX` -11.25 deg (pi/16) in the first case, -22.5 deg (pi/8) otherwise.
* **Its framing** (`Action`) [C for the steps, L for the units]:
  * No sphere and no distance factor. It collects points per wrestler: three bone objects (+0x50, +0x80, +0x90 →
    +0x30), +2 y when rule byte 0x13 is set, and a ladder point when he is up a ladder. `GimmickCamera` adds the
    gimmicks' points.
  * It projects them with the current view (`RotTransPersN`) and moves the eye in steps until their screen box fits:
    * width: between 0x12C0 and 0x1B80 (4800-7040; screen units of 1/16 px [L] → 300-440 px);
    * height: between 3360 and 4320 (210-270 px [L]).
    * centre: near 0x8000 / 0x80B1 / 0x8090.
  * 8 passes a frame (4 in the arena with 6+ people, 20 in the first frames, while +0x150 < 2). The step starts at
    0.64 and is scaled by 0.8 or 0.5 each pass.
  * The eye then eases 0.03 a frame toward the result (`Linear` with @9494 = 0.03).
  * Yaw: the wrestlers' facing term (their `*(f+0xF0)`) summed and clamped to ±100, times 0.0016 rad: at most ±9.2
    deg. The pitch is -26.3 deg while one is up a ladder (rule byte 0x13).
  * So HCTP frames the **drawn skeleton**, not a physics body, by screen size, not by radius x 3.7.
* **Fixed cameras, room 35** (stage entry 50005 = 0xC355, read only when `GamePart == 1` [C]; what GamePart 1 is
  was not checked [G: a story / season part]):
  * Each line is an area sphere (x y z r in room-local HCTP units), then 2-3 camera points.
  * `MakeFixCamera` adds a `CFixCamera`, which takes over while a wrestler is inside the sphere (`IsInChar` [L]).
  * Room 35's four areas:

    | area | centre | r |
    |---|---|---|
    | fountain 1 | (0, 0, -126) | 37 |
    | fountain 2 | (0, 0, -61) | 25 |
    | left | (-86, 0, 16) | 37 |
    | right | (86, 0, 16) | 37 |

  * Rooms 30, 31 and 32 have 50005 too; rooms 33, 34 and 36 have none.
  * Our port shows no fixed cameras. In 1-on-1 exhibition play that matches, unless GamePart 1 is exhibition [G].

Scratch: E:\SvR2011 Work\hctp\rules\cam35 (tris.py: the built room's HMD, its frames and the triangles under a
point).
