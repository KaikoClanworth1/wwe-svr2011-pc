# HCTP backstage effects (particles, lights, sounds) and how SvR2011 can play them

Research only, nothing run in a game. Tags: **[C]** confirmed from code or data, **[L]** likely, **[G]** guess.
HCTP addresses are EE addresses in `SLES_520.36` (`port/tools/hctp/eedis.py`). 2011 addresses are guest
addresses (`sub_XXXXXXXX` in `port/generated/default/svr2011_recomp.*.cpp`).
Scratch scripts that made the tables below: `E:\SvR2011 Work\hctp\effects\py` (`rooms.py`, `ptbl.py`,
`pmodels.py`, `evscan.py`, `scan.py`, `calls.py`); their outputs sit next to them (`*.txt`). They read the
disc dump; nothing from the disc is in this file except ids, offsets and descriptions.

Contents: 1 HCTP side · 2 SvR2011 effect system · 3 sounds · 4 stage lights · 5 mapping table · 6 open points.

---------------------------------------------------------------------------------------------------
## 1. HCTP side

### 1.1 How a particle exists [C]

* Particles are **gimmick objects**. A placement record (`50100/10000.bin`) whose type t < 100 makes
  `CGmBaseParticle::CreateParticle(t, rec, mgr)` (0x193a40) with `ParticleData = GM.PAC GMMC_GOBJ/00101[t]`
  (65 records of 96 bytes after a 16-byte head; 00100 is the menu table). The object's id is t, its
  position / rotation the record's. **An id that is not placed in the room has no emitter: every start
  call for it is a silent no-op** (no crash in HCTP).
* Every emitter is registered with the draw manager at creation; its pool (`h3` particles) is allocated
  once (`CParticleActiveParam::Init` 0x1925d0). Nothing is allocated when it fires.
* Start / stop:
  * `CSetParticleBirthFlag(delay, id, on)` (0x225ed0): after `delay` frames sets the birth flag (+0x6c of
    the active param) of **every placed instance** of id.
  * `ParticleEventStart(id, n, pos, which, rot)` (0x299ea0): finds the first instance (index < n, or
    `which`) whose birth flag is clear, sets it, moves the emitter to pos / rot. Returns -1 when all are busy
    (that is why rooms place pools, e.g. `t63 x3`).
  * `ParticleEventStop(id)`, `ParticleEventSetPos(id, pos, rot)`, `CChangeParticleData(delay, id, newData)`
    (0x2261a0: swaps the emitter's ParticleData row).
  * "NoActive" classes clear the flag at creation and switch themselves off after `f12` frames
    (`MyAction` 0x248480: +0x90 = f12, counter +0x94). All other classes are **on from the room's first frame**.
* `CreateParticle` type -> class [C]: 0 Sprite, 1 Polygon, 3 EmitCircleSprite, 4 EmitCirclePolygon,
  14 NoActiveSpriteReflectGround (bounces off y=0), 15 NoActiveSprite, 16 NoActivePolygon,
  17 NoActiveEmitCircleSprite, 18 NoActiveEmitCirclePolygon, 20 FountainSurface (water plane),
  21 FloodSurface, 22 Spray, 23 NoActiveHitSprite, 24 NoActiveHitPolygon, 25 HitSprite, 26 HitPolygon,
  8-13 / 27 event classes (BirthCharBone, BirthWeaponBone, Move).
* Sprite classes draw the first texture of model `h1` as camera-facing quads (VU1 packets,
  `CParticleSprite::Show` 0x1a8840); polygon classes draw model `h1` itself once per particle with
  `RotZ(spin)`, `SetScale(size)` and `MaterialDiffuseColorChange(alpha)` (0x194410). All particle models are
  5 x 5 (or 10 x 10 / 1 x 1) single quads.

### 1.2 ParticleData, 96 bytes [C unless marked]

| off | field | meaning (reader) |
|---|---|---|
| +0x00 h0 | type | class, list above (`CreateParticle`) |
| +0x02 h1 | model | 1000+ model of the room's 50101 (CGmControl+0x818); sprite texture = its first texture (`GetParticleTex0` 0x193980) |
| +0x04 h2 | blend | GS ALPHA mode (`DrawParticle` 0x194ab0 -> `SetRegAlpha` 0x163c40): **0 normal (ALPHA 0x44), 1 additive (0x48: Cs*As + Cd)**, 2 = ALPHA 0x0E [G: subtractive] |
| +0x06 h3 | pool | particles alive at most |
| +0x08 h4 | births / frame | tries per frame (`FrameActive` 0x192870) |
| +0x0A h5 | chance % | each try births if `rand%100 < h5` |
| +0x0C h6 | life | frames (`InitParam` 0x192b10; age += 1/life) |
| +0x0E h7 | ? | not read by the shared code [L unused or class-specific] |
| +0x10 h8 | sprite mode | copied to the sprite info +0x60 (`MyDrawParticle` 0x1940e0) [L sub-mode / texture frames, G] |
| +0x12 h9 | spawn radius | birth position = emitter + random unit vector x h9 |
| +0x14 h10 | cone | FULL emit angle in degrees (each birth +- half of it) around the emitter's +z (`GetEmitRandRotY` 0x1931b0, then a random roll) |
| +0x16 h11 | ? | 0 in every row |
| +0x18 f0 | sprite param | to sprite info +0x64 [G: aspect / stretch] |
| +0x1C f1 | speed | initial speed along the cone direction, rotated by the emitter's rotation |
| +0x20..+0x28 f2-f4 | drift | added to the POSITION every frame, a steady extra speed (not an acceleration) |
| +0x2C f5 | size | start size (scale of the 5-unit quad) |
| +0x30 f6 | growth | added to the size every frame (size clamped at 0) |
| +0x34 f7 | spin spread | random start angle (x pi) and random spin speed (+-f7) |
| +0x38 f8 | spin accel | added to the spin speed every frame |
| +0x3C f9 | fade-in end | alpha = `AlphaLerp2(age, f9, f10)`: 0 -> 1 until f9, 1 until f10, then -> 0 |
| +0x40 f10 | fade-out start | " |
| +0x44 f11 | gravity | added to vel.y every frame (+ = down; y is down in both games) |
| +0x48 f12 | active frames | NoActive classes switch off after this many frames (0 = until stopped) |
| +0x4C f13 | hit collision | Hit classes: HMD id of the damaging volume (`CGmNoActiveHitPolygonParticle` ctor 0x248f60) |
| +0x50 f14 | reaction act | wrestler act when he touches the volume (`DoukiJumpAct`) |
| +0x54 f15 | ? | Hit classes keep it at +0x74 [G] |
| +0x58 f16 | dust flag | Hit classes: 1 -> `CCallJumpInDust(207)` on the victim, skip act 0x2A4 |
| +0x5C f17 | down check | Hit classes: 1 -> only standing wrestlers |
Colour: every particle starts RGB 128,128,128 (`Init`); **there is no colour in the table** - the colour is the
texture's. Alpha byte = alpha x 128.

### 1.3 Particle models (texture names say what they are) [C names, L meaning]

| model | texture | rows | what |
|---|---|---|---|
| 1237 | zyouki | 30-34 | steam (room 30) |
| 1353 | mist01 | 63 | Muta / Tajiri green mist (every room) |
| 1250 / 1335 | kemuri2 | 42 / 57-59 | exhaust / forklift / car-part smoke (31) |
| 1251 | tyre_yogore | 43 | tyre marks (31) |
| 1283 | hibana | 48-54, 62 | electric sparks (31, 32) |
| 1284 | kemuri | 45-47, 55, 56 | smoke (31) |
| 1231 | syoukaki_smoke (mist01) | 40, 41 | fire-extinguisher spray (32, 34) |
| 1310 / 1311 | yuge1 / yuge2 | 36 / 37 | shower steam (32) |
| 1312 | shower_tex | 35 | shower water (32) |
| 1325 / 1332 | parapara / parapara_kemuri | 60 / 61 | wall debris crumbs / dust (32) |
| 1118 | glass01 | 38 | shop-window glass shards (33) |
| 1119 | smoke02 | 39, 64 | shop-window dust (33) |
| 1210 | redspark | 23, 25 | sparks (33, 34) |
| 1214 | smoke02 | 13, 14, 17, 18, 21, 22 | taxi smoke (33) |
| 1216 | bom01 | 24 | explosion flash (33) |
| 1222 | damage01 | 26 | impact flash (33, 34) |
| 1200 | suiteki | 0, 1, 2, 11, 12 | water drops / jets (35, 36) |
| 1223 / 1224 | mizukemuri / sibuki | 4, 5, 7, 27 / 3, 6, 8 | water mist / splash (35, 36) |
| 1227 | suimen | 9, 10 | water surface (35, 36) |
| 1208 | suna | 15, 16, 19 | sand / dust (35, 36) |

### 1.4 Every effect by room [C unless marked]

Frames are HCTP frames (60 Hz game frames; motion keys are 30 fps data played at 60, so an act's key
frame k = game frame 2k [C, re_motion.md]). Positions are HCTP room coordinates (y down).
`SE n` = sound effect number (§1.6). "row" = ParticleData row (= placement type).

**All rooms**
| what | trigger | effect |
|---|---|---|
| mist (row 63, polygon, model 1353, 40 alive, 16 births/frame at 10 %, life 100, size 0.1 growing 0.1/f, fade 0.15-0.8, spawn r 2, cone 20 deg, speed -0.2 = backwards, normal blend) | `GmCharAction` 580: any wrestler at (act, frame) (4752, 30), (4753, 30), (4788, 190) | `ParticleEventStart(63, 3, bone 4 + (0,0,-5) turned by his yaw)`; pool `t63 x3` placed in every room but 36 (36 has no 580 either) |

**Room 30, Arena Back Entrance**
| gimmick | trigger | effects |
|---|---|---|
| valves 210 / 215 (`CGmSwitchOnOffParticle`) | X at the valve (act 12036 open / 12037 close; 121-frame gap, auto-off 250) | `SE 162` at the valve (`PlaySE_FromAttribute(valve, 0xA2, 0)`, `SwitchParticle` 0x2ceb00) + birth flag of steam 32 (210) / 34 (215) on/off. Acts 12036 / 12037 carry `SE 124` at key 0 and 13 / 0 and 20 (valve squeak) |
| steam 32 at (60.2,-45,98.4) ry -135; 34 at (-54.3,-13.3,55) ry 110 | the valves | type 24 hit polygon, model 1237. Row 32: pool 30, 12 births/frame at 10 %, life 29, speed 1.3, accel (0, 0.11, 0) [y down: slows / drifts down], size 0.1 +0.176/f, spin, fade 0.107-0.165, gravity -0.01 (rises). Row 34: pool 40, 18 at 15 %, life 25, speed 1.2, size 0.05 +0.186/f, fade 0.189-0.02 (short), f17=1. Both damage: HMD 2058, reaction act **12047** (burn) |
| steam rows 30, 31, 33 | valves 205 / 214 | **dead data**: 205 / 214 are not placed |
| cardboard stack 202, barrels 218, pipes 209, railings 206 | knocked over | **no particle** (their particle params p5 / p6 = -1). Sounds come from the object acts in 50102: pipes fall (act 24) `SE 78` x5 at keys 8-31, shutter open (25) `SE 119`, barrels fall (26) `SE 120`, railing fall (28) `SE 33`, crates fall off the cart (29) `SE 144`, cardboard collapse (33) `SE 118` |
| equipment crate 207 | whip-in | acts 12032 (`SE 101` x5, `SE 115`), 12034 (`SE 84`, `SE 33`, camera shake key 109), 12043 climb out (`SE 114` key 38) |
| cage wall 203 | grab / break | acts 12045 (`SE 66` keys 12, 24), 12046 (`SE 66` key 21) - fence rattle |
| button 208 / lamps 217 | X | act 12035 (no SE); lamp 217 = `CGmSwitchLight` drawing with the "on" ambient (CMotionLight slots 0x24 / 0x25, keys 3000 / 3001) - a model light, not a stage light |
| cart 220, shutter 201 | button | shutter acts 25 / 30 and the crate act 29 carry the sounds above; no particle |

**Room 31, Parking Lot**
| gimmick | trigger | effects |
|---|---|---|
| generator 311 (`CGmPowerSupply`, `EventStart` 0x2d8c70) | wrestler thrown into it (act 12079) | sparks: rows 45 / 48 on at 0 off at 40, 46 / 49 on at 60 off at 100, 47 / 50 on at 100 off at 140 (45-47 kemuri smoke at (32.3..57.2, -6.6..-17.2, 60) ry 180, polygon; 48-50 hibana type 14 sparks that bounce on the floor, sprite, **additive**, pool 140, 60 births/frame at 30 %, life 25-29, speed 1.5-1.9, size 0.15, gravity 0.1); **lights to (0.15, 0.15, 0.15) for 160 frames** (`CChangeLightColor` 0x226560); **glare** `CDrawGlare(0, 160, 0xED)` (full-screen white sprite fading out); act 12079 `SE 121` + `SE 122` at keys 10, 22, 42, 68 (its key 86 does not shake, see 1.5) |
| sparks 51-53 at the generator | none | **dead data** [L]: placed, but no code or param switches them on |
| broken cars 310 / 318 (`CGmBrokenCar` 0x2ec0xx) | strike / whip into a part (mask 0xD) | `SE 33` variant 5 (body on metal); smoke row 58 / 59 (kemuri2, type 16) on, off after 300 frames |
| " | crushed: a wrestler goes down on the roof | `SE 111` + `SE 33`/5; smoke row 55 / 56 (kemuri, type 18 ring emitter, pool 120, 40 births at 80 %, life 20, speed 3.5, size 0.5 +0.2/f) on, off after 10 frames; vibration |
| car part acts (50102 34, 35) | | `SE 33`, `SE 75` x2, `SE 86` x2 |
| forklift 320 (`CVehicleForkLift::OperationVehicle` 0x2fc..) | drive | `SE 150` (engine) on getting on / driving; exhaust row 57 (kemuri2) `CSetParticleBirthFlagAndBirthPos(0, 57, on, pos)` then off after 10 - re-fired while driving |
| fence 319 / trailer 317 / oil drums 340 / box 341 | throw into | no particles; acts: 37 `SE 111`, 86 `SE 144`, 93 `SE 75` x3, 94 `SE 120`, 96 `SE 86`; trailer slam 12078 `SE 6`, `SE 10`, shake |
| motorbike (`CBike`, the rideable weapon 102 [L]) | riding | `SE 148`; exhaust row 42 at the bike, tyre marks row 43 (`SetBikeParticle` 0x229c50, `ParticleEventStart(42/43, 1, ...)` + `SetPos` each frame). Placed only in 31 [C]; the bike is the 50000 `w 102` [L] |
| background traffic car 312 | | no effect |

**Room 32, Training Room**
| gimmick | trigger | effects |
|---|---|---|
| showers 420 (`gmShower`) | X at the shower (act 12086, `SE 130` x2; key 86 without a shake, see 1.5) | water row 35 (shower_tex, polygon, pool 80, 2 births, life 25, size 0.1, gravity 0, f12 180) via `ParticleEventStart(35, m_ShowerNum, ...)`; steam rows 36 / 37 (`SetYugePos`) |
| broken wall 430 (`gmBrokenWall::gmWallDmg` 0x2f11xx) | hits | `SE 140`; stops dust row 61, starts debris row 60 (`ParticleEventStart(60, 2, ...)`) at (-45 / -11.9, -49.8, 29.9) |
| TV 435 (`gmTVClash`) | knocked off | sparks row 54 (hibana, type 15 sprite, **additive**, pool 120, 30 at 80 %, life 15) `ParticleEventStart(54, 1)` at (0.1,-12,24.9) |
| weapon-hit spot 469 (`gmWeaponHitEvent`, weapon 53) | weapon 53 hits it | sparks row 62 at the weapon (+0x30) |
| sandbag 415 (`gmSandBag`) | swing / hit | `SE 138` |
| lockers 400, toilet 405, racks 440/445/467, treadmills 425 | | object acts' sounds: lockers 69/73 `SE 126`, 70/71 `SE 127`/`SE 129`, treadmill 75-77 `SE 135`, racks 78/79/82 `SE 33`, 80 `SE 86`, 81 `SE 141`, wall 83 `SE 140`, TV 84 `SE 131-133`, 87 `SE 137`, 88-91 `SE 72/73/76/78/79`; acts 12076 / 12077 `SE 127`, `SE 131-133` |
| extinguisher smoke rows 40 / 41 | | **dead in 32**: model 1231 is in the package but 40 / 41 are not placed |

**Room 33, Times Square**
| gimmick | trigger | effects |
|---|---|---|
| taxis (`GmCarRun`, cfg 540-543) | run into a wrestler | `SE 110` (`ChecKRunColl`) |
| " | blown up (`ChainExplosion` 0x1a6dd0) | smoke rows from the cfg (p14 = 13, p15 = 21; type 18) born at the car (y - 4); **8 stage-light slots set** (`CMotionLight::Set(i, cfg key + i, 1)` = explosion flash light motion); `SE 109`; `GmExplosion(radius, pos)` knocks nearby wrestlers; camera shake |
| shop windows 550 (`GmShowWindow`) | thrown through | glass row 38 (glass01, type 16, pool 40, 5 births at 80 %, life 30, speed 1, gravity 0.09) and dust row 39 (smoke02) `ParticleEventStart(38/39, n+1, window pos)`; `SE 154` |
| helicopter 512 (`GmHeli`) | flying / hits | `SE 159` (`PlaySE_InGame`, rotor loop [L]); `HeliSpark` births sparks rows 23 (redspark, type 17, additive) / 24 (bom01) at the contact point |
| weapon-hit spot 544 (weapon 52) | weapon 52 hits | rows 25 (redspark) + 26 (damage01) |
| smoke rows 17, 22 (x6 each), 14, 18 | | **dead** [L]: placed / in the table, no taxi cfg names them |
| taxi object acts 11-14 | | `SE 107` |

**Room 34, Outside the Arena**
| gimmick | trigger | effects |
|---|---|---|
| fire extinguisher (`GmSyoukakiControl` 610) | fired low / high | rows 40 / 41 (mist01, polygon) `ParticleEventStart(40/41, n, nozzle)` + `SE 157` |
| weapon-hit spot 544 (weapon 52) | weapon 52 hits | rows 25 + 26 |
| gas tank 670 / drum 671 (`gmWeaponTrackGas` / `gmWeaponTrackDrum`: `ParticleEventStart(2 ...)` / `ChainExplosion` -> `GmExplosion`), cars 680 / 681 | | **dead data**: not placed in 34 (the converter notes say the same: room 34's other objects are dead) |

**Rooms 35 / 36, Fountain Square (36 = the one with water to wade in)**
| gimmick | trigger | effects |
|---|---|---|
| fountains | always on from the first frame (types 0 / 1 / 20 / 22 are not "NoActive") | 0 / 1 water jets (sprite, suiteki, pool 90, 20 births at 20 %, life 35, speed 1.8, size 0.9 -> grow, gravity 0.11, blend 1 = **additive**), 3 / 6 splash (sibuki), 4 / 7 mist, 5 x8 ring spray, 11 / 12 central spray (type 22, additive), 15 / 16 sand at the lions; 36 adds 9 x2 (water surface) and 19 x3 (sand) |
| tower 707 (`CGmTower::MyAction`, 36 only) | falls | sand 19 on at 165; rows 0 -> 2, 3 -> 8, 4 -> 27 at 200 (`CChangeParticleData`); 1, 5, 6, 7 off at once, 0, 3, 4 off at 340; `CDrawFakeBlur` 396 / 188. HCTP_BACKSTAGE.md calls the tower fall dead code [not re-checked here] |
| flood 702 / 709 (`CGmFloodObservation`) | | flood surface row 10 - dead per HCTP_BACKSTAGE.md |
| sounds | | room bank 35 is empty (list 39 has no SE) [C]: the fountain rooms have no gimmick sounds |

### 1.5 Motion event ops that make effects (`CAttribute::SetAttr` 0x1b35c0) [C]

Converted acts keep these ops byte for byte (`hctp2ymks.py --events keep`).

| op | args | HCTP does | used in backstage acts |
|---|---|---|---|
| 192 (0xC0) | u8 se | sound: wrestler -> `GameSE(char, se, 0)`; object / weapon -> `PlaySE_FromAttribute(obj, se, 0)` | 4338 times in all banks; every SE in §1.4 |
| 17 (0x11) | u8 n, s16 key | n >= 100: stage object n-100 (`SPDR` list) `JumpAct(key)`; n < 100: `CMotionLight::Set(n, key, 0)` (stage light motion) | **none** in MOT_GAME 0/4 or any 50102 |
| 86 | - | the damage call; camera shake (`CamaraYurasu`) too, but only in a pair act whose partner is in sync (`IsSync`, 0x1b41b4; hctp_audit N1). Alone: damage only | shakes: 12027, 12034, 12078. No shake: 12071, 12079, 12086 (solo acts) |
| 96-99 | - | `RingYure` ring shake | generic moves |
| 111 | u8 | `CVib::Make` pad rumble | everywhere |
| 56 | ... | blood spray, red flash, blood texture | a few generic moves |
| 22 | ... | `CFakeBlurControl::Set` | - |
| 117 / 118 | ... | audience / audience light | - |
**No motion op starts a particle** [C: SetAttr calls no particle function]. Particles come only from the
gimmick classes, `GmCharAction`, `CBike` and the vehicles.

### 1.6 Sounds [C]

* `PlaySE_FromAttribute(obj, se, variant)` (0x3ad790): volume from the camera distance to obj+0xE0
  (`127 x (1 - sin(d / 2000 x pi/2))`, full under 200, silent at 2000); variant = material (`material2attr_no`,
  e.g. 5 for car metal on SE 33). `GameSE(char, se, x)` for wrestlers. SEs 0xD0-0xD2 / 0xCA / 300-325 are
  sequences (`PlayMidi`), the rest `play_msin`.
* Banks: `SOUND.PAC` (DPAC) groups `ADX` (LIST, BK0, SFX, ...) and `CHEE` (BK1M ... B335, B8xx). Each bank is a
  PAC of 3: 0 = Sony HD (`IECSsreV` header), 1 = BD (PS-ADPCM samples), 2 = SQ PAC. `LIST/0` maps every SE
  number to a slot: SE 1-87 slot 2 (generic fight bank), **SE 100-162 slot 3 = the room bank**,
  `CSD5_SfxFileList::SetScene` (0x1ac940) puts bank index 9 + (room - 30) in slot 3 for rooms 30-35 and -1 for
  room 36 [C]; that index is the room's bank B330 + (room - 30) [L: by the SE lists, whose content matches the
  rooms - 124 / 162 in the room-30 list, 157 in the room-34 list].
* Room banks hold only their room's SEs (`LIST/34..39`, 8-byte rows {u16 se, u8, u8 program}, program = se - 100):

| room | bank | SEs |
|---|---|---|
| 30 | B330 | 101 102 114 115 116 117 118 119 120 124 143 144 161 162 |
| 31 | B331 | 101 102 111 112 113 120 122 143 144 145 146 147 148 150 |
| 32 | B332 | 101 102 125-141 143 144 |
| 33 | B333 | 101-110 154 159 |
| 34 | B334 | 156 157 158 |
| 35 / 36 | B335 (empty) | none |
An SE called in a room whose bank lacks it is silent (e.g. `SE 121` in 12079: B331 has no 121) [C list, L silent].

* Meanings from where they are used [L]: 101 / 102 door open / close (door exit acts 15900-15919, crate),
  107 taxi, 109 explosion, 110 car hits a wrestler, 111 car roof crush / fence, 114 crate climb-out, 115 crate
  lid slam, 118 cardboard, 119 shutter, 120 barrels / drums, 122 electric shock, 124 valve squeak,
  126-129 locker, 130 shower, 131-133 TV, 135 treadmill, 137 rack, 138 sandbag, 140 wall breaking,
  141 shelf, 144 crates / heavy fall, 148 motorbike, 150 forklift engine, 154 shop window glass, 157
  extinguisher, 159 helicopter, 162 steam hiss. Generic bank: 1 footstep, 2 / 3 body hits, 33 body on
  metal (variants by material), 63 ladder rung, 66 chain-link fence, 75 / 86 metal crash, 78 pipes [L].

---------------------------------------------------------------------------------------------------
## 2. SvR2011: the game's own effect system

Guest image used for strings and tables: `E:\SvR2011 Work\hctp\effects\s11\image.bin` (default.xex decrypted;
offset = address - 0x82000000). Helper scripts: `xref11.py` (who builds an address), `gref.py` (who reads a
global), `callcount.py --callers/--callees`, `prt.py` / `gmgb.py` (effect packs).

### 2.1 Effect packs on disc [C]

* `pac\prtcls.pac` (EPAC) groups: **PCE6** / LPE6 (entrance pyro, 290 entries by entrance number), **PCCH**
  (5001-5105, character effects), **PCGE** (match packs `GAME`, `RYAL`, `ECW_`, `INFE`, `FREE`, `JERI`),
  PCGI (empty). LP* = the same sets for the other video mode [L].
* A pack = PACH of **effects keyed by id**; each effect = PACH {0: `PRTC` script, 1: texture block (optional)};
  id 16000 = the copies' table: u8 count, u8 0, count x 36 bytes {u16 0, u16 2, float id, float master, zeros; an entry whose first u16 is not 0 is skipped} [C
  `sub_82152F60`, `sub_821525B8`]. An effect without its own texture block gets its master's textures **only if it is listed
  there** (GAME 82 / 83 = copies of 81, 91-99 of 90); else it has none and its draws are skipped ("object was gone").
* `PRTC` [C layout seen, semantics L]: a node tree (`rootchk`, named emitters such as `Smoke01`, `Hibana01`) of
  `cmd_chk` command records `{name "cmd_chk", u32 command, u32, -1, u32 size, params...}` - keyed commands such as
  texture (`Smoke0001.tga`), colour (three floats 150/255/150), size, life. Decoded since: 2.6
  (writing one from scratch works offline).
* Texture block [C]: `u32 count, u32 0x100, u32 0, u32 16`, count x {char name[16], "dds\0", u32 size,
  u32 offset}, then plain **DDS files (DXT5)** - replacing a texture = replacing a DDS of the same name.
* Effects in the packs a backstage match has (texture names say what they are):

| pack (slot) | id | textures | what [L] |
|---|---|---|---|
| GAME (0) | 5 | Smoke0001, Tsubu0001 | dust puff (landings) |
| | 81, 82, 83 | Hibana01/02, Bachi01/02, Thunder01/02, Light0004/0021 | **electric sparks** (3 instances) |
| | 90-99 | Bo01-03, Sweat01, Tsubu0001 | sweat spray at hits (10 instances, `sub_82151720` plays 90 + n) |
| | 135, 136 | Fire01/02, FireSt, Light, LightG | fire with glow |
| | 210-213 | Fire01/02, Smoke, SmokeSt, Light | fire with smoke |
| 78PK (3) - **every converted HCTP row carries this one** (`hctp_gimmick.py`: `(1, top[1])`, 78PK's entry 1) [C] | 5, 63, 69, 70, 71 | Smoke0001, Tsubu0001 | dust / smoke |
| | 80 | Hahen001-003 | **shards / debris** |
| | 85 | Fire01, Light0001, Smoke0001 | fire |
| | 90-99 | Sweat | sweat |
| 78HW (3) | 25, 26, 27, 45 | Light0008, Smoke0001 | lit smoke / steam [G] |
| | 50 | Hahen001, Light, Ring0007, Thund0001, Tsubu0005 | **electric explosion** (played by `sub_825309D0`) |
| | 63, 72 | Smoke, Tsubu | dust |
| 78PL / 78RL (3) | 20, 45, 65 | Light0008, Smoke0001 | lit smoke |
| | 55 | Tsubu0005, **Water002** | **water splash** |
| | 60 | Light, Thund0003-0005, Tsubu0005 | electric arcs |
| 78GM (3) | 0, 40, 50 | Hahen, Light, Ring, Thund (40: KeyBoard01) | breaking electronics |
| | 2 | Fire01, Ground0003, Light, Smoke, Tsubu | explosion with scorch [G] |
| | 10, 11, 30, 70, 71 | Hahen001, Ring0007 (30: + Ground0003, Smoke) | debris bursts |
| | 1, 20, 60 | Smoke / Light+Smoke | smoke |
| 78IS / 78GL / 78AP / 78PS | 5 ... 99 | dust, lit smoke, 50 (GL), 80/85 (AP, PS) | as above |
| INFE (0, Inferno only) | 100-103, 110-113, 120-123, 130 | Fire01/03, Light, LightG, Tama, Smoke | Inferno ring fire |
| FREE | 0-70 | Bearer, WWElogo, Hosya, Ring | **dead**: no code names /PCGE/FREE [C: not in the path table] |
Full lists: `E:\SvR2011 Work\hctp\effects\s11\gmgb_effects.txt`.

### 2.2 The effect manager [C]

* Global **`*(0x82DDBBC8)`** = manager. **16 slots** at mgr+52 + 8*s; **pack object at mgr+52+8*s+4**
  (8312 bytes, ctor `sub_82153570`). Pack fields: +3152 **effect count** = highest id + 1 (from table 16000 or
  the highest entry), +80 emitter array (**432 bytes per id**, ids without an entry get an empty emitter),
  +84+id active byte, +3148 loaded flag. Ids are **u8** (< 255; 255 = "every effect", slot 16 = "every slot").
* Path of a request (`sub_82152B20`, table of format strings at 0x82D60EC0): kind 0/1 `/PCE6/%04d` (entrance
  pyro), 2 `/PCOT/%04d`, **3 = the match pack**: `/PCGE/RYAL` (rumble), `/PCGE/ECW_` (settings+56/+39),
  `/PCGE/INFE` (settings+59 bit 0), `/PCGE/JERI` (`sub_828B4E48`), else **`/PCGE/GAME`**; 5 `/PCCH/%04d`,
  6 `/PCGI/%04d`, **7 `/PCGE/ST%02d`** (a per-stage pack: no stock entry exists); kinds 0/1/5 first try
  `/PGEN` `/PGOT` `/PGCH` (DLC copies) if present. Request = 24 bytes `{u32 kind, u32 number, u16, u32 31, u32 37,
  u32}` (`sub_82152518`).
* Loading: `sub_82151D88(req, slot)` (refuses an occupied slot), unload `sub_82151C08(mgr, slot)`.
  * **slot 0 = the match pack**, (re)loaded by `sub_82327848` / `sub_82B8E010` with kind 3 - in a backstage
    brawl that is `/PCGE/GAME`.
  * **slot 3 = the area's gimmick package effects**: `sub_824B8398` (GMGB loader, vtable 0x82020F8C+4) reads
    the package's entry 1 and parses it into slot 3's pack (`sub_821531B8(pack, data, size)`).
  * slots 2 / 3 / 6 / 7 are also loaded by entrance code (`sub_822F9220`, `sub_82B8E2B8`, `sub_82B90388`)
    [C calls, L meaning: entrance pyro / character effects].
  * gimmick elements T1/T2/T8-T10 (class `sub_824BEA80` -> effect part `sub_824BF310`) pick slot 1, 2, 4-10 by
    their type field (+76, `sub_824BF270`); **T27** (`sub_824BB190`, update `sub_824BB070`) is a ready "effect
    spot": params[0] = effect id, [1] = slot, [2] = 1 one-shot, [3] -> req+4, [4] -> req+8; it plays while
    obj+112 is set, at its matrix obj+128. No stock data has a T27 (re_svr2011.md).
* Commands: `sub_821520F8(op, req)` with req = `{u8 slot, u8 id, u32 +4, u32 +8, u32 +12, u32 +16}`; wrappers
  `sub_82152258` op 0 **start**, `sub_82152268` op 1 **stop** (emitter state 2: no new particles [L]),
  `sub_82152288` op 2 **kill** (state 3), `sub_82152298` / `sub_821522A8` ops 3 / 4 (`sub_823D93D8(e, 1/0)`,
  [G] show / hide), `sub_821522B8(slot,id)` op 5 = active flag, **`sub_82152300(slot,id)` op 6 = still playing**,
  `sub_82152278` op 7 (state 4 [G]), `sub_82152348` op 8 [G].
  Start (`sub_82152688`): active = 1, `sub_823D98B8(e, req+8, req+12)` (+140 / +160 of the emitter: req+8 is a
  flag - T27 passes params[4] != 0 [G loop]), `sub_823D9E38(e, req+4)` (written to every sub-emitter [G colour /
  owner]). Stock callers pass 0 / 1 / 0 / 0.
* Placing: **`sub_82151950(slot, id, mtx)`** -> `sub_823D9EA0`: copies a **64-byte 4x4 matrix** (rows: axes,
  **row 3 = position x, y, z, 1**; `sub_821505A0` = identity, `sub_8269F3F0(m, &(rx, ry, rz, 1))` = rotation)
  and the camera matrix into the emitter. Stock code calls it after the start and every frame while an
  effect should follow something (T27, `sub_824BF3F8`).
* **Ready-made world-position call: `sub_82534D40(u8 id, const vec4* pos, float yaw /*f1*/)`** = start
  effect `id` of **slot 3** (the gimmick pack) at pos, turned by yaw (identity + `sub_8269F3F0(m,(0,yaw,0,1))`,
  pos copied into row 3). Used by `sub_825309D0` (78HW electric box: id 50) and the script command
  `sub_8256A028` (id at a person's bone: `sub_8236DF00` bone position) [C].

### 2.3 Is an unloaded id the crash? No [C]

Every path checks: manager null, slot >= 16, **slot without a pack**, **id >= the pack's count**, and an
emitter without a definition (+40 == 0) - each returns without doing anything (`sub_821520F8`,
`sub_82151A40`, `sub_82152688` .. `sub_82152850`, `sub_823D98B8`, `sub_823D9E38`, `sub_823D9EA0`).
A start for an id the pack lacks is a silent no-op. Converted HCTP acts can't reach it either: they carry
**no** op 108 / 21 / 17 / 193 (counted over MOT_GAME 0 / 4 backstage acts and every 50102 bank: only op 64,
x30, besides the ones of §1.5) [C], and 2011 skips op 192 (`sub_8239D750` `cmpwi 192`, HCTP_ENTRANCE_EVENTS.md).
What can crash instead:
1. **Host pointers handed to guest code** [C rule]: the req and the matrix must be in guest memory (the guest
   stack as `SpawnWeapon` does: `ctx.r1 - N`), never a C++ local's address.
2. Calling before the match exists or from a non-game thread: call from the per-frame hook hctp_room already
   uses (after the CFRS update), never from an ImGui / host thread [L].
3. `sub_824B8398` with an empty slot 3 [C path, G whether it happens]: if slot 3 has no pack when a GMGB with an
   entry 1 loads, it loads an empty request into **slot 0** (`li r4,0` before `sub_82151D88`) and then calls
   `sub_821531B8(nullptr, ...)` (reads guest 0xC68). Stock backstage works, so slot 3 is filled before that in
   stock rows; a converted row loaded another way (world rows, test routes skipping parts of the setup) may
   not be. Test 6.1 settles it.
4. Too many objects / models for puffs (the stage loader's ~400-mesh / 17 MB window, HCTP_BACKSTAGE.md) - a
   memory crash, not an effect one.

### 2.4 Limits [C unless marked]

16 slots; 255 ids per pack; a running id restarts when started again (one emitter per id) - **a pool needs
copies** (stock: sweat 90-99; HCTP: `t63 x3`); particles per emitter come from the PRTC [L]; pack memory from
the general allocator `sub_821513C0` (78PK's pack: 105 KB data + 100 x 432 B emitters).

### 2.5 Shipping our own effects in a mod

* **(a) Our GMGB entry 1 (recommended)**: the converter already writes `(1, top[1])` = 78PK's pack. Replace it
  with a merged pack built from the player's own 2011 `gm.pac` / `prtcls.pac` (nothing from either disc goes in
  the repo): 78PK's ids + e.g. 78HW 50 / 25, 78PL 55 / 60, 78GM 2 / 10 / 30 / 40, GAME 81 at free ids
  (copies for pools: duplicate the PRTC entry without textures, as 82/83 do). It loads into slot 3 with the room,
  so `sub_82534D40` plays any of them.
* **(b) HCTP looks**: clone a stock effect and swap the DDS (same name, DXT5) for the HCTP texture converted from
  the player's ISO (zyouki, suiteki, sibuki, hibana, kemuri, glass01, mist01) - the stock emitter's motion with
  HCTP's picture. PRTC edits: 2.6.
* **(c) A separate pack**: add `PCGE/STnn` to prtcls.pac with move_packs' `pacentry` and load it into a free slot
  (4-15 are unused in a backstage match [L, 6.1]) with `sub_82151D88({kind 7, number nn}, slot)`; frees the
  room from 78PK's ids. Unload with `sub_82151C08` when the match ends.
* Not (d): replacing `/PCGE/GAME` - every match would get it.

### 2.6 The PRTC script, decoded [C code: loader `sub_823DD148` / `sub_823DE718`, commands 0x82014E78]

Little-endian. Head 92 bytes: "PRTC", 0x600, work size, u16 layers, u16 1, 0, 0, struct sizes 288 336 48 48 144 104 288 16,
1, layers, commands, particles x3, 1, textures, command memory. Work size = 288 + 336 x layers + 48 x commands + parameter
bytes + 144 x particles + command memory + 288 + 16 x textures (+ 64 a particle in type 2 layers). `hctp_fx.write_prtc` rebuilds
78GM's effect 1 byte for byte; the sums agree for all stock effects tried.
* Layer: "rootchk\0", u32 type (2 = models turned in space), u32 **blend: 0 normal, 1 additive** [C read by sub_823D9498; which is
  which L, from the stock textures: smoke 0, glints / sweat / lights 1], name[16], u16 particles, u16 commands, 10 x u16.
* Command: "cmd_chk\0", u32 number, u32 first update, u32 last (0xFFFFFFFF = for ever), u32 parameters, the floats (22: a
  16-byte texture name first), u32 extra memory (22: 0x60, 2 / 16 / 19: 0x10, 7: 0x20).
* 0 births: a whole number P0 an update, +- P1 x random (0 +- k gives about k / 4), P2 life, P3 +-, P4 speed along +x, P5 +-, P6 cone.
  1 pull an update (P1 positive = up; P3 1 = world). 2 fade: P0 updates in, P1 out. 3 / 4 birth shape: radius. 5 angle P0 +- P1, spin P2 +-
  P3 (degrees). 7 moves the emitter. 8 drag. 13 size P0 to P1 over ages P3 to P4. 17 texture scale / wrap. 20 start velocity P0-2 +- P3-5
  (y down; P6 0 = turned with the emitter). 21 start angle +-. 22 texture. 25 colour. 27 keyed size. A quad is 2 x size across (HCTP: 5 x).
* An effect reads as finished once its births' last update is past and its particles are gone; one that births for ever never finishes.
  Starting a running id again clears its particles.
* HCTP rows 0-7, 32, 34-37 are written this way (`hctp_fx.NATIVE`), numbers and textures from the player's disc.

---------------------------------------------------------------------------------------------------
## 3. Sounds in SvR2011

* 2011 audio is **Wwise**: every sound is an event posted by name, `sub_82BEC030(name, object, flags, callback,
  cookie)` -> playing id (0 = failed) (media_mods.cpp). Package `Game Files\sound\Game.pck` (+ Crowd, Entrance,
  Comm ...); event / cue names in `pac\sound.pac` INFO (`E:\SvR2011 Work\hctp\effects\s11\info_*.txt`).
* **Numbered cues**: `sub_825E8E40(object, u16 id, r5, r6)` maps a cue id to its event `<Name>_<id>_<x>_<y>`
  [C call, L mapping]. It is what motion op **193 `c1 lo hi`** calls (`sub_823306B0`: object 0) [C]; weapons
  call it with their own ids on `object+1120` (`sub_82282440`), and `sub_821D2BC0` calls it on `r5+1120` with
  r5 = 1 [C]; that r5 is a fighter and +1120 his sound object [L], so a cue on it is heard at the fighter.
* Stock backstage cues (ids from the names) [C names]: 6102 / 6103 Impct_TV_Big / Sml, 6104 / 6105 DustBox (bin)
  sml / big, 6106 Table_Food, **6107 Impct_DrumCan, 6108 Impct_Brk_DrumCan**, 6109 / 6110 / 6115 board,
  **6111 Impct_IronDoor**, 6112 FlowerPot, **6113 / 6114 Impct_Box_Open / Close**, **6116 Impct_Box**,
  **6118 Impct_Locker, 6119 Locker_Squeak**, 6150 **Explosion_TV**, 6151 / 6152 picture, **6153 Sprinkler**,
  **6154 Elect_Lamp**, 6155 TrpyShlf, 6156 BookShlf, 6157 Statue, 6158 BnchPrss, 6159 NotePC, 6160 DsktopLmp,
  6161 Break_Desk, 6162 WodLocker, **6163 Crash_GlassDoor**, 6164 VendMachin, 6165 LundryBox, 6167 Up_Stair,
  6168 Jump_Floor, **6169 Shake_IrnPillar**; cage / chamber: 1400 climb_cage, **1401-1403 crash_to_cage
  weak / med / strong**, 1404-1406 Crash_chain, 1410 cage_door_impact, 1411 cage_part_impacts, **1412
  cage_ceiling_fall**, 1413 cage_opening, 1414 face_rub_cage, 1310-1312 Crash_box sml / med / lrg,
  1415 / 1416 CmbrDoor open / close, **1320 Crash_Glass**, 1417 HitGlass; weapons 2010-2281 (PU / Brk / Str /
  Climb), 2003 sledgeham_drop, 2013 table_drop, 2027 ladder_fall, **2400 Stk_match, 2401 Ignite_table**;
  4065 Cena_Jeep_engine.
  Named only (post with `sub_82BEC030`): `Backstage_Open_Door01`, `Backstage_Close_Door01`,
  `Backstage_Knock_Door01`, `Kick_Door`, `Backstage_Ambient_Area01-03 / Garage01 / Hallway`, `Car_Crush`,
  `Car_Hit_Front / Rear / Side`, `Car_explosion_1st / _last`, `Car_in_flames`, `Car_hit_person_driveoff_1st`,
  `Car_hi_speed_driveoff_1st`, `Car_lincoln_idle`, `Horny`, `CarDoorOpen`, `Hit_Equip_Box`, `Hit_Windshield`,
  `LCDTV_Crash`, `Generic_Fireworks`, `Footsteps_going_up_steel_steps`, `FS_backstage`.
* Which banks are loaded in a backstage match: the cue names are stock and 2011's own backstage gimmicks use
  them [L]; stock backstage acts carry **no** op 193 (78PK / HW / PL / RL / GM / IS / GL: none; 78AP one,
  6535) [C], so the gimmick code posts them. Whether each event's bank is resident in an HCTP row = test 6.2
  (the playing id `sub_82BEC030` returns is the check).
* HCTP SE -> nearest 2011 sound (all [L] by name; listen test 6.3):

| HCTP SE (use) | 2011 | how |
|---|---|---|
| 162 steam hiss | 6153 Sprinkler (spray hiss) [G] | cue, or own sound |
| 124 valve squeak | 6119 Locker_Squeak | cue |
| 66 chain-link fence (grab / break) | 1401 / 1402 / 1403 crash_to_cage, 1404-1406 Crash_chain | cue on the fighter |
| 101 / 102 door open / close (exit acts) | `Backstage_Open_Door01` / `Backstage_Close_Door01` (1415 / 1416 chamber doors) | name |
| 114 crate climb-out, 115 crate lid | 6113 Impct_Box_Open, 6114 Impct_Box_Close | cue |
| 118 cardboard collapse, 144 crates fall | 6116 Impct_Box, 1312 Crash_box_lrg | cue |
| 119 shutter | 6111 Impct_IronDoor | cue |
| 120 barrels / drums | 6107 Impct_DrumCan, 6108 Impct_Brk_DrumCan | cue |
| 78 pipes falling | 6169 Shake_IrnPillar, 2034 Brk [G] | cue |
| 33 / 75 / 86 body on metal, metal crash | 1403 crash_to_cage_strong, 6111 Impct_IronDoor, `Car_Hit_Side` | cue / name |
| 111 car roof crush | `Car_Crush` | name |
| 109 explosion | `Car_explosion_1st`, 6150 Explosion_TV | name / cue |
| 110 car hits a wrestler, 107 taxi | `Car_Hit_Front`, `Car_hit_person_driveoff_1st`, `Horny` | name |
| 121 / 122 electric shock | 6154 Elect_Lamp, 6150 Explosion_TV | cue |
| 126-129 locker | 6118 Impct_Locker, 6119, 6162 | cue |
| 130 shower | 6153 Sprinkler | cue (loop) |
| 131-133 TV | 6102 / 6103, 6150, `LCDTV_Crash` | cue |
| 137 / 141 rack, shelf | 6155 TrpyShlf, 6156 BookShlf | cue |
| 140 wall breaking | 6161 Break_Desk, 6110 [G] | cue |
| 154 shop window | 6163 Crash_GlassDoor, 1320 Crash_Glass | cue |
| 63 ladder rung | 6167 Up_Stair, `Footsteps_going_up_steel_steps` | cue |
| 148 motorbike, 150 forklift engine | 4065 Cena_Jeep_engine, `Car_lincoln_idle` | cue / name (loop) |
| 157 extinguisher | the 2011 extinguisher weapon (65) sounds itself | - |
| 138 sandbag, 135 treadmill, 159 helicopter, 147 / 145 / 146 / 112 / 113 / 116 / 117 / 143 / 161 / 125 / 134 / 136 / 139 (room-only, unused by acts) | none | **own sound** |
| 1-87 (generic hits, falls, footsteps) | 2011 plays its own for the converted acts' moves | nothing |

* **Own sounds from the player's disc**: a room bank = Sony HD/BD (`B330` ... `B334` in SOUND.PAC, §1.6).
  HD chunks (`IECS` + `Vers`, `Head`, `Vagi`, `Smpl`, `Sset`, `Prog`) [C seen]: SE s -> program s - 100 ->
  sample set -> sample -> Vagi entry (BD offset, rate) -> PS-ADPCM -> PCM (B330 has 14 VAGs for its 14 SEs).
  The converter (`backstage_port.py`, from the ISO through `discfs`) writes `Mods\Backstage\<room>\sounds\se<n>.wav`
  (the first tone at its base pitch; a sequence with several notes is approximated [L]); the effects layer plays
  it with **`svr2011::HostSoundStart(file, false, volume)`** (music.h: any format the songs can be, one voice
  each, `HostSoundVolume` to change it). Volume = the game's SFX setting (`*(0x82EC4C18)+36`, media_mods.cpp
  `Volume(base, 1)`) x HCTP's distance curve `1 - sin(d / 2000 x pi/2)` (full under 200 units).

---------------------------------------------------------------------------------------------------
## 4. Stage lights in SvR2011 (the generator's lights-out)

* Light bank object **`*(0x82EC1A84)`** (the area's 0x7530 sets as loaded; arena_lights.cpp edits the bank at
  unpack): +100 set ids, +108 count, +104 / +120 per-set objects, +112 the current set [C fields].
  `sub_8257E8D0(L, set id)` -> index (-1 none); **`sub_8257E7A0(L, index)` makes that set current** (applies it:
  `sub_822247E0`, renderer refresh `sub_826E3E10(.., 1)`) - the same call the entrance light zones use
  (`sub_822C7910`: `+1444` set id). The match's own lookups: set 10 (wrestlers), 20 (crowd), 30 / 31, 100, 500.
* HCTP's `CChangeLightColor(160, 0.15)` darkens **everything** for 160 frames; 2011's sets light the wrestlers
  (10-14) and arena models by their l(n) set, so a set switch darkens the wrestlers only [L].
* Two ways:
  1. **Screen overlay (recommended first)**: draw a black rectangle at alpha 0.85 over the 3D view for 160
     frames and HCTP's glare (NOT a white sprite, as this said: section 18) - the same ImGui layer
     DoorPromptOverlay already uses for the door fade. No game data, no crash risk; it darkens the HUD too
     unless drawn before it [L].
  2. **Dark set**: at bank unpack (arena_lights.cpp's place) scale a spare set's colour keys x 0.15 (same size,
     in place - e.g. the entrance-ramp sets 200-202, unused in a backstage area [L]); at the shock call
     `sub_8257E7A0(L, index of the dark set)`, after 160 frames back to set 10 (or to the set +112 held). The
     generator's own model can glow with GAME 81 sparks.
* Flicker: HCTP's generator has none (a steady 0.15) [C]; the taxi explosion sets 8 CMotionLight slots to light
  motions (§1.4) - an orange flash: overlay (1) in orange for ~20 frames.

---------------------------------------------------------------------------------------------------
## 5. Mapping: each HCTP effect -> the 2011 call

Positions: the converter writes world positions (2011 coordinates, the room already moved / turned) into
hctp.txt; an `fx <hctp row> <id> <x> <y> <z> <yaw>` line per placed emitter (§1.4 positions run through the
same transform as props) is what the effects layer needs [proposal]. "slot 3 id" = in the room's GMGB entry 1
(78PK's today; others after §2.5 (a)).

| HCTP effect | 2011 call | args | fallback (no stock match) |
|---|---|---|---|
| steam 32 / 34 (valves, damaging) | `FxAt(3, 25 or 45 [from 78HW], nozzle, yaw)` every 20 frames while on; damage stays ours (Steam volume) | merged pack id | today's 5 zyouki puffs; later 78HW 25 clone with HCTP's zyouki DDS |
| generator sparks 48-50 (+ smoke 45-47, lights 0.15 x 160, glare) | `FxAt(0, 81/82/83, generator)` at 0 / 60 / 100, `FxStop` at 40 / 100 / 140; smoke `FxAt(3, 69/70/71)`; §4 overlay; cue 6154 / 6150 on the victim | GAME + 78PK | overlay only |
| broken car smoke 58 / 59 (300 f), crush smoke 55 / 56 (10 f) | `FxAt(3, 69..71, part)` + `FxStop` after 300 / 10; `Car_Crush` / 1403 | 78PK | none |
| forklift exhaust 57 | `FxAt(3, 5 or 63, exhaust)` every 10 frames while driving | 78PK | none |
| bike exhaust 42 / tyre marks 43 | `FxAt(3, 63)` / none | 78PK | skip the marks |
| shower water 35, steam 36 / 37 | `FxAt(3, 55 [78PL water], head)` looping, `FxAt(3, 25 [78HW], ...)` | merged pack | moved puff model |
| broken wall debris 60 / dust 61 | `FxAt(3, 80, wall)` + `FxAt(3, 69)`; 78GM 10 / 30 better | 78PK / merged | none |
| TV sparks 54 | `FxAt(0, 81, tv)` + cue 6150 / 6102 | GAME | none |
| weapon-hit sparks 62 / 25 + 26 | `FxAt(0, 82, weapon)` | GAME | none |
| shop window glass 38 + dust 39 | `FxAt(3, 80, window)` + `FxAt(3, 69)`, cue 6163 | 78PK | none |
| taxi explosion (13 / 21 smoke, bom 24, light) | `FxAt(3, 85, car)` + `FxAt(0, 210, car)` (fire + smoke), `Car_explosion_1st`, orange overlay | 78PK + GAME | none |
| heli sparks 23 / 24 | `FxAt(0, 83, contact)` | GAME | none |
| extinguisher 40 / 41 | none: 2011's extinguisher weapon makes its own | - | - |
| mist 63 (moves 4752 / 4753 / 4788) | not a backstage effect: leave to 2011's own moves | - | - |
| fountains 0-12 (jets, splash, mist, ring spray, surface) | `FxAt(3, 55 [water], jet)` looping per jet | merged pack | clone 55 with suiteki / sibuki DDS; the water surface is a static model |
| sand 15 / 16 / 19 | `FxAt(3, 69, lion)` when a wrestler lands [L trigger] | 78PK | none |
| tower fall (36), flood (35 / 36) | dead in HCTP (HCTP_BACKSTAGE.md) | - | - |
| dead rows: 30 / 31 / 33 (room 30), 51-53 (31), 40 / 41 (32), 14 / 17 / 18 / 22 (33) | skip | - | - |

### 5.1 C++ (guest calls in hctp_room.cpp's style; `Rd32` / `Wr32` / `WrF` big-endian helpers, guest stack for every pointer)

```cpp
// Effects: the manager at *(0x82DDBBC8), slot s's pack at mgr + 52 + 8*s + 4.
constexpr uint32_t kFxMgr = 0x82DDBBC8;
uint32_t FxPack(uint8_t* base, int slot) {
  const uint32_t m = Rd32(base + kFxMgr);
  return m && slot >= 0 && slot < 16 ? Rd32(base + m + 52 + 8 * uint32_t(slot) + 4) : 0;
}
// the pack has a defined effect `id` (else starting it does nothing)
bool FxHas(uint8_t* base, int slot, int id) {
  const uint32_t p = FxPack(base, slot);
  if (!p || id < 0 || id >= int(Rd32(base + p + 3152))) return false;
  return Rd32(base + Rd32(base + p + 80) + 432u * uint32_t(id) + 40) != 0;
}
// Starts effect `id` of `slot` at world (x, y, z) turned by yaw - sub_82152258(req) then
// sub_82151950(slot, id, matrix), as the stock T27 spot does. For slot 3 sub_82534D40 does both.
bool FxAt(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw = 0.0f) {
  if (!FxHas(base, slot, id)) return false;
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  const uint32_t req = ctx.r1.u32 + 0x80, rot = ctx.r1.u32 + 0xA0, mtx = ctx.r1.u32 + 0x100;
  std::memset(base + req, 0, 24);
  base[req + 0] = uint8_t(slot), base[req + 1] = uint8_t(id);
  ctx.r3.u64 = req;
  sub_82152258(ctx, base);                       // op 0: start
  ctx.r3.u64 = mtx;
  sub_821505A0(ctx, base);                       // identity
  WrF(base + rot + 0, 0), WrF(base + rot + 4, yaw), WrF(base + rot + 8, 0), WrF(base + rot + 12, 1);
  ctx.r3.u64 = mtx, ctx.r4.u64 = rot;
  sub_8269F3F0(ctx, base);                       // rotation (as sub_82534D40)
  WrF(base + mtx + 48, x), WrF(base + mtx + 52, y), WrF(base + mtx + 56, z), WrF(base + mtx + 60, 1);
  ctx.r3.u64 = uint32_t(slot), ctx.r4.u64 = uint32_t(id), ctx.r5.u64 = mtx;
  sub_82151950(ctx, base);                       // place
  ctx = saved;
  return true;
}
// op 1 stop (no new particles) / op 2 kill; op 6 = still playing
void FxCmd(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), int slot, int id) {
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x100;
  const uint32_t req = ctx.r1.u32 + 0x80;
  std::memset(base + req, 0, 24);
  base[req + 0] = uint8_t(slot), base[req + 1] = uint8_t(id);
  ctx.r3.u64 = req;
  fn(ctx, base);                                 // sub_82152268 (stop) or sub_82152288 (kill)
  ctx = saved;
}
bool FxPlaying(PPCContext& ctx, uint8_t* base, int slot, int id) {
  const auto saved = ctx;
  ctx.r3.u64 = uint32_t(slot), ctx.r4.u64 = uint32_t(id);
  sub_82152300(ctx, base);
  const bool on = ctx.r3.u32 != 0;
  ctx = saved;
  return on;
}
// Gimmick-pack effect at a place, the game's own call: sub_82534D40(id, &pos, yaw)
void FxRoom(PPCContext& ctx, uint8_t* base, int id, float x, float y, float z, float yaw) {
  if (!FxHas(base, 3, id)) return;
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  const uint32_t pos = ctx.r1.u32 + 0x80;
  WrF(base + pos, x), WrF(base + pos + 4, y), WrF(base + pos + 8, z), WrF(base + pos + 12, 1);
  ctx.r3.u64 = uint32_t(id), ctx.r4.u64 = pos, ctx.f1.f64 = yaw;
  sub_82534D40(ctx, base);
  ctx = saved;
}

// Sounds: a numbered cue (op 193's ids, e.g. 6107 Impct_DrumCan) on a fighter's sound object
// (fighter + 1120), or 0 = not placed.
void Cue(PPCContext& ctx, uint8_t* base, uint32_t fighter, uint32_t id) {
  const auto saved = ctx;
  ctx.r3.u64 = fighter ? fighter + 1120 : 0;
  ctx.r4.u64 = id, ctx.r5.u64 = fighter ? 1 : 0, ctx.r6.u64 = 0;   // (r5 as sub_821D2BC0 / op 193)
  sub_825E8E40(ctx, base);
  ctx = saved;
}
// A named event ("Car_Crush"): sub_82BEC030(name, object, 0, 0, 0) -> playing id (0 = not played: its bank
// isn't loaded). The name goes on the guest stack.
uint32_t Event(PPCContext& ctx, uint8_t* base, const char* name, uint32_t object) {
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  const uint32_t s = ctx.r1.u32 + 0x80;
  std::strncpy(reinterpret_cast<char*>(base + s), name, 0x100);
  ctx.r3.u64 = s, ctx.r4.u64 = object, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 0;
  sub_82BEC030(ctx, base);
  const uint32_t id = ctx.r3.u32;
  ctx = saved;
  return id;
}

// Lights: make light set `set` current (the entrance zones' call); -1 if the bank has no such set.
constexpr uint32_t kLightBank = 0x82EC1A84;
int LightSet(PPCContext& ctx, uint8_t* base, int set) {
  const uint32_t L = Rd32(base + kLightBank);
  if (!L) return -1;
  const auto saved = ctx;
  ctx.r3.u64 = L, ctx.r4.u64 = uint32_t(set);
  sub_8257E8D0(ctx, base);
  const int idx = int(ctx.r3.s32);
  if (idx >= 0) ctx.r3.u64 = L, ctx.r4.u64 = uint32_t(idx), sub_8257E7A0(ctx, base);
  ctx = saved;
  return idx;
}
```
`sub_82BEC030`'s argument order is media_mods.cpp's comment [L]; the media-mods hook on it will also see these
calls (fine: it only acts on names a mod replaces). HCTP's `PlaySE_FromAttribute` distance curve can be kept by
choosing `fighter` = the one nearest the gimmick.

---------------------------------------------------------------------------------------------------
## 6. Open points and the short test that settles each

| # | question | test (one hidden game, `svrtest.ps1 --slot 2`, an HCTP row, `SVR2011_TEST_HCTP_LOG=1`) |
|---|---|---|
| 6.1 | which slots hold packs in an HCTP row; is slot 3 filled before `sub_824B8398` (crash path 2.3-3) | log `FxPack` / count for slots 0-15 at the room's first frame and at the bell; log slot 3 at `sub_824B8398`'s entry (a hook) - expect slot 0 = GAME (ids up to 213), slot 3 = 78PK (ids up to 99) |
| 6.2 | are the backstage cues / named events resident | at frame 300 call `Event()` for each mapped name and `Cue()` for each id; log the playing ids (0 = not resident); unmuted run not allowed - the ids are the proof |
| 6.3 | does each mapped sound fit | by-hand listen list for the user (muted tests can't judge sound: feedback rule) |
| 6.4 | do `FxAt` / `FxRoom` show where expected; req+8 / req+4 meaning | ROOF=puff-style switch: `FxAt(0, 81, fighter 0 + (0,-15,0))` and `FxRoom(80, ...)` at frame 300, shot at 300 / 310 / 330; then req+8 = 1 and see whether it loops |
| 6.5 | merged GMGB pack (2.5 a) loads | build a room with 78HW 50 / 78PL 55 copied in at free ids, log slot 3's count, `FxHas` for the new ids, shot after `FxRoom` |
| 6.6 | DDS swap (2.5 b) | 78PL 55 with suiteki as `Water002` (same size / DXT5), shot |
| 6.7 | dark light set (4.2) | log the bank's set ids (L+100 .. count +108) in bg78; switch to a scaled spare set for 160 frames; shots before / during / after |
| 6.8 | own HCTP sounds | converter writes se162.wav from B330; `HostSoundStart` logs a handle (>= 0) and `HostSoundActive` true for its length |

---------------------------------------------------------------------------------------------------
## 7. Room looks settled from the disc (17 Dec): what stays, what is left out, what is open

Decisions are the coordinator's (17 Dec); evidence is HCTP code (SLES_520.36 via `eedis.py`) and disc data [C], or
reading of it [L].

### 7.1 Room 34's black sky - faithful, stays
HCTP has no sky there. Stage 34 holds models 0-41 (ground, madi, wall, tree, eki, saku, track, singou) and gimmick models
01080-02020; none is a dome or a backdrop [C data]. The two skyline models 40 / 41 (bill01) are flagged `w`: drawn only by
move cameras, never in play [C 50001.txt]. Above them HCTP shows its background colour: the `CStage` constructor writes
`CRender`+0x101A0 and +0x10310 = 0x3F800000_80000000 (an RGBAQ: R = G = B = 0, A = 0x80, Q = 1.0) for every stage, before
it reads 50001 (0x21FFF4..0x220030) [C code; L that this is the frame's clear colour]. 60100.txt of rooms 33 / 34 is all 0
where the other rooms have 0.025 [C data; L meaning].

### 7.2 Light layers left out by mistake: rooms 33 and 35 (corrected 23 Dec, found by hctp-rules; converted the same day, section 15)
Until then `hctp_fake56.py` dropped every stage model that is additive (`a`) and has a motion (`m(..)`) or a light motion (`l(..)`). The reason
given here before was wrong: it said the keys are in no motion bank. They are in MOT_GAME entry 7, the bank `g_pKeyStg` those
letters read; the bank packs its numbers, so a plain search does not find them [C data, read with hbank.py].
In rooms 30-35 the rule dropped these five models and no others (room 36 has no such model: hctp-rules) [C data]:

| room | model | flags | what | key |
|---|---|---|---|---|
| 33 | 45-47 | `a n z m(13300)`-`m(13302)` | 207 x 207 light pools on the ground, `zlig00`, green / yellow | they move: loops of 240, 240 and 220 frames (8 s, 8 s, 7.3 s: 30 key frames a second), positions in hctp_audit N12 |
| 33 | 48 | `a n z l(3305)` | quads 47 to 85 up along the house fronts, `flight01` / `flight03` | brightness 0.01, 0.6 at frame 9, 0.01 at 12: one flash a second (loop of 30 frames, 30 a second) |
| 35 | 30 | `r a z n l(405)` | the water of the fountain basins, `water_a`, 3.6 up, with falling water up to 20; its textures scroll (N10) | one value, 0.375: no motion. Not a flood sheet |

HCTP draws all of them [L: nothing found that hides them]. Drawn as plain layers in 2011, 45-47 stood still as solid squares and
30 was an opaque sheet; to be right they need the additive look, their brightness, and the motion or scroll: section 15.

### 7.3 Fountain water 1225 / bowl 1226 (rooms 35 / 36) - how HCTP draws them
`CGmFountain` (ctor 0x26DAC0, `GmInit` 0x26DD00, `MyAction` 0x26DC40, `MyDraw` / `MyDrawAlpha`) [C code]:
- param 1 = 1225 `hunsui_mizu` (our 1043 / 1045, texture `hun_c`: RGB 42 / 67 / 71, alpha mean 48, max 224) is a
  `CGmSimpleModel` drawn in the alpha pass: `SetAlphaBlend(1)` -> GS ALPHA 0x48 = Cs x As + Cd (additive), TEST 0x5120D
  (alpha test > 0x20, a failed pixel writes colour only, z test GEQUAL), alpha x its fade (`FrameShow` 0x26E380).
- param 2 = 1226 `hunsui_sara` (our 1044 / 1046) is a `CGmModel` drawn opaque; `GmInit` plays act 12029 on it, which is
  in no bank on the disc, so it never moves.
- `MyAction` vanishes both over 70 frames at flood frame 200 - the flood is dead code, so never.
2011 side: gimmick JBOY meshes carry no blend state (every 2011 gimmick mesh is `yDefault` / `yReflect` / `yBumpMap` /
`yUVScroll`, `+88` = 4 / 6; props draw with an alpha cut-off). 2011's additive exists only as a stage model flag in 50001:
bg00 / bg01 model 66 `ar_sak_a` is `a k r` with no light motion [C data]. Open: the coordinator chooses (the fountain water
as a stage `a k` layer, or kept as a prop).

### 7.4 Prop turns: a model is drawn at -a
`hctp_props.to_2011` gives a = pi - ry_h. The collision is HCTP `rot_y(ry_h)` and then the room's 180-degree map, which is
2011 rotY(ry_h + pi) = rotY(-a), so the model's locator takes -a too. At 0 / 180 the two are the same.
* [C pictures] cars 310 / 318, crate 207 and forklift 320 (build 26, its crate box 2097) were half round at a; the doors
  are drawn at -a.
* [C data, `corners.py`] stack 202 (ry_h 60) was 120 degrees off at a, the lions 700 / 701 (+-45) 90 degrees; at -a their
  corners lie on their collision's within 1 unit (room 35's lions: the edge they share; its collision 2010 is longer).
  A footprint can't tell -a from -a + pi: that part is the rule above. No game picture of these three yet.
* [C picture] room 32's shelves 440 / 445 (+-90) at a show their closed backs to the room (build 26, d26_A shot 900011).
* test/view.py's `place` turns by the opposite sign to 2011's rotY: its pictures show a prop at -a as if it were at a.
* hctp.txt keeps the plain ry = a (the core turns the men by it) and names the drawn turn as mry where it differs.
* Open: the `heli` lines' yaw is still pi - ry (up to 14 degrees the wrong way; the rider turns by it as well); the `fx`
  lines take -a since 7f2e26e9 (before: a, so valves 32 / 34, TV 54 and the lion sand sprayed 90-140 degrees off).

### 7.4b Stage models 2, 5 and 18 are never drawn in play
Entering a backstage room `sub_82531F30` hides every room's models (`sub_82530428`), shows this room's (parking: ids 0-19) and
then calls `sub_8252FED8(id, 1)` for ids **2, 5 and 18** [C asm]: it sets bit 2 of the flag record's byte 6 - the letter `w`, so
only move cameras draw them, whatever our 50001 says. (`sub_821828D0(stage, id)` = the record, stage + 0x484 + 12 x id: byte 6
= 1 e / 2 w / 4 h / 8 g, byte 7 = the draw letters, byte 8 = 0x80 shown.) Ids 6, 11 and 16 lose 0x80 in some
rooms and scenes. In a world only the first room (ids 0-19) is hit; the next rooms' 22, 25, 38 .. are not.
* 5: room 30's fixed cage was on it until 65efa9a5 (pictures lt2_after_v1 / _v2 show only its props 203 / 212 / 213).
* 18: the see-through layer (`hctp_alpha`) of every room until 23 Dec. [C pictures: b40_steam_sheet steam0_0 / _1, the cage's
  poles with no wire even before the blue stripe; b40_fount_sheet, room 35's balustrade without balusters, as our offline view
  with model 18 left out.] Lost: cage wire, pallets, hangers' wheels (30); arrows, chain, signs, hubcaps, car shadows (31);
  plants, shirts, flag, shadows (32); passers-by (33); lane marks, fence shadow, house fronts (34); trees, balusters, columns, road
  words (35 / 36). Now on 19, which nothing hides [C asm; the picture is open].

### 7.5 Fountain spray (rooms 35 / 36): where and how big
ParticleData GM.PAC `GMMC_GOBJ/00101` (= 00103 = 00105), placements of stage 35 with rot x 90 deg (+z -> up) [C data]:
| rows | where (2011, room 35; room 36 z -343) | look |
|---|---|---|
| 0 / 1 jets | basin centres (361 / 109, -20, -364): 20 above the ground | additive sprites (`suiteki`), 4.5 units across growing to ~4.8, 4 births / frame, up to 90 alive, life 35 updates, speed 1.8 in a 30-degree cone round straight up, gravity 0.11: top ~32-35 above the ground, falling out to ~30 from the centre at ~18 above it; fade in to 40 % of life, out after 80 % |
| 3 / 6 splash | the same centres, -20 | additive `sibuki`, ~1 birth / frame, 20 alive, 5 units -> ~7, speed 2.0 cone 20, gravity 0.18: rises ~10 |
| 4 / 7 mist | the same centres, -20 | normal blend `mizukemuri`, 0.3 births / frame, 16 alive, 8 units -> ~10.6, nearly still |
| 5 x8 ring | 12 from each centre, -8 | 0.08 births / frame, at most 5 alive each, 8 units, still |
| 11 / 12 central | (0, +40 / +46, 0) in HCTP = under the floor | rise at most ~7.5: never seen |
Ours plays 2011's 78PL 55 water splash (cloned with `suiteki`) on these rows, at its own size; the coordinator keeps it if
the basin picture shows it at that place and roughly that size (a fan ~60 across, up to ~35 above the ground).

## 8. Bone palettes: every moving prop was on its neighbour's bone (22 Dec)

* 2011's mesh palette entry p is **node p - 1** (0 = none) [C data]: of gm.pac's 61 multi-node models, 80 single-entry
  meshes lie in node p - 1's sphere, none only in node p's. The character tools of port/tools always counted so.
* The HCTP converter counted from 0 (hctp2jboy.convert), so in the game each part took the node before its own. It explains
  the door pictures of build 22 (keep\user\m22_doorswing*.png): 204's left leaf stayed ajar (on root) and its right leaf
  swung round the left leaf's hinge; 203 never opened; 202's side panel swung in place of its leaf.
* 92a8e3e1 (y turns negated) was judged on those pictures - the wrong leaf - and is taken back: HCTP's turns go over as
  they are. (The props' own placing at -a is another matter and stays.)
* Fix: `hctp2jboy.palette_from_1`; every HCTP prop also loses the model's own node (`drop_model_node`), as the track's
  bones count from root. Rooms 25 / 26 (the first SvR's) keep the old numbering: not looked at.
* Check: `py part_check.py <mod>`: each part's points by bone name against the disc's yobj, the leaves posed at rest / wide.
* HCTP's leaves: 15900 / 15907 turn the single leaf **toward** the one going through (he pulls it, up to 64 deg, and it
  falls shut behind him); 15902 pushes both double leaves away from him, each on its outer hinge, up to 90 deg.

## 9. The rooms' light: HCTP's formula and how ours is made (22 Dec)

* `CStageLv0::Draw` -> `SetBGLight` -> `DrawStageModel__10CSkinModelFv`; VU1 strip program [C]:
  `colour = min(1, v * (m0 * sum(max(0, N.Lk) * Ck) + m1 * A))`, pixel = texture * colour * 2 (GS modulate, 255 / 128).
  v = vertex colour, m0 / m1 = the submesh's first two material values. No specular, no fog.
* The lights: M.PAC MOT GAME 7, ids 15000 + 10 * stage + 4..6 (light) and 7 (ambient); 14000 + .. when GamePart is not 1
  (the match) [C]. 0..3 of each ten light the men. Direction from the key's three turns; the turn order and the sign of
  the light's z are from the usual form, not from a picture [L].
* 2011 draws a stage model with light set 100 of stage entry 30000: stock fill 0.823 and three lights of 0.125 [C data:
  a track's colour is at record byte 19, after the frame's length byte]. (First read one byte early as 2.84: the left
  half of light30_pair_offline.png, "as it is now", is far too bright. The right half, the look the user picked, is
  HCTP's own maths and not touched by this. Build "lit" of 22 Dec, 03:22, wrote its fill one byte early as well: dark,
  yellow walls, blue floors.)
* 2011's final grading over a room is next to nothing [C pictures: lt_before_v1 / _v2 against the maths, 16783 flat
  pixels]: game = 0.97 x (texture x v), the same in r, g and b - the fill and lights above. No correction needed.
* Props take the same set: they darkened as the walls did in the faulty build (0.36-0.46 against 0.39-0.46).
* Ours (hctp_light.py): the whole formula goes into the vertex colours when a room is built (HCTP's room lights never
  move), light set 100 becomes a flat fill of 2.0, the specular level 0. On since 22 Dec (the user: "yes the right side is the look",
  light30_pair_offline.png); HCTP_LIGHT=0 builds as before.
* Open: the corrected light in a game picture; the 'l(n)' stage flag (a light that moves).

## 10. HCTP's own weapons (22 Dec, the user's points 8 and 12)

Weapon n is model `1000 + 10 n` of its room's pack. `hctp_weapons.py` makes each one a 2011 weapon mod from the player's
disc, in `Mods/Backstage/_hctp_weapons/<folder>` (weapon.pac + manifest), behaving as the 2011 weapon in "like".
Pictures (offline, not the game): `runs/keep/hctp_weapons_own.png`; what we showed before: `hctp_weapons_before.png`.

| HCTP | what | where HCTP has it (how many) | before | now: folder / like |
|---|---|---|---|---|
| 3 | stone lion head | never seen: 36's lies inside the tower; 35 / 36's lions never break (MyAction 0x26C654 reads the flag +0xA0, only the ctor writes it: 0) | trash can / left out | none (hctp_weapons.py can make it: hctp_lionhead / 63) |
| 4 | blue chair | 32: shelf 466 drops it (1) | 2011's dark chair | hctp_chair / 4 |
| 7 | baseball bat | 32: shelf 465 (1) | kendo stick | hctp_bat / 102 |
| 8 | trash can lid | 30, 34, 35 lying (1 each) | trash can | hctp_lid / 4 |
| 9 | trash can | 30 lying (3), 34, 35 (1 each) | 2011's dark can | hctp_can / 63 |
| 10 | shopping cart | 34, 35 (1 each); 33: shop window (half the time) | left out | hctp_cart / 66 (91's look and sounds): stands, can't be lifted or ridden |
| 12 | display dummy | 33: shop windows (the other half; 4 windows) | left out | hctp_display / 102 |
| 13 | fire extinguisher | 34 (1) | 2011's 65 | hctp_extinguisher / 65 |
| 35 | motorbike | 31 (1) | left out | hctp_motorbike / 66 (91's sounds): stands, can't be lifted or ridden |
| 52 | hubcap | 34 lying (2), 33 lying (1); burnt-out cars 33 / 34 | stacked boxes | hctp_hubcap / 4 |
| 53 | television | 32: the TV falls (1) | hidden | hctp_tv / 63 |
| 55 | locker door | 32: after each locker's exit act (2) | hidden | hctp_lockerdoor / 4 |
| 56 | cardboard box | 30: stack 202 falls (1) | 2011's 17 | hctp_box / 63 |
| 57 | barrel | 30: drum stack 218 falls (1) | trash can | hctp_barrel / 63 |
| 102 | sledgehammer | 31, 34, 35 (1 each) | kendo stick | hctp_hammer / 102 |
| 148 | lead pipe | 30: pipes 209 (1); 32: pipe shelves 468 (2) | kendo stick | hctp_pipe / 102 |

* The user's "random" trash can and kendo stick: our `weapon` lines are HCTP's own changes of an object into a weapon
  (drums -> barrel, pipes -> lead pipe) with the wrong model on them. HCTP makes nothing else from a throw [C].
* A mesh's word +0x8C says what its texture's alpha is [C data, all stock weapons]: 3 = shine, drawn solid (chair, tables,
  hammer: alpha means 59-170); 0 / 1 = opacity (textures at 255, or with holes). The first set had 0 with a shine alpha
  of 48: every solid part see-through (game picture w9_hammer). Now 3, cut-outs 1. The same word with a shine alpha is the
  way to give the rooms' props a shine.
* Light: 2011 draws them under light set 100, a flat 2 in our rooms (section 9), so unlit they are twice their texture: white
  (b30_can_white.png; the cart's red measured x 1.5-2.1). HCTP `CWeapon::Draw` 0x20BE10 [C]: 35, 53, 55 (and 0xAB, 0x7F3)
  take the room's light (`SetBGLight`), all others the men's (`CLight::Update` / `GetGameLight`, g_GameLight +0..+0x68).
  Now baked into the vertex colours with the light of the room the model is read from, N.L softened to 1/4 + N.L/4 [our
  choice: the same on average, no black side when it is turned in the hand]. That DrawObj weighs the light by the two
  material colours as DrawStageModel does is [L]. Offline picture only so far.
* Grips [C code + data]: the pick-up act 15080 runs the motion (15080, grip); a backstage match loads MOT/WEPB, which has
  it for grips 2 3 4 5 14 30 33 37 44 45 46 61 62 63 only. No bank of the game has it for 47 (the trolley's): the motorbike
  as 91 froze a man for the rest of the match (lg9_31, u 650). 15 (steps) and 11 (tables) aren't in WEPB either. What a man
  may pick up is `sub_8218E990`: grips 12, 34, 99 never; the settings' weight 3 is not looked at. The nearest one is
  chosen by `sub_821916C8`.
* Lines: `weapon <gobj> <folder> x y z <yaw rad>`, world `spawn <folder> x y z <yaw rad>`; `weapons=` / `load_weapons=`
  carry folder names. The core of build 28 reads numbers there: these mods need the core that takes names.
* **How they lie** (baseline, build 33: the lid of room 35 upright in the air). HCTP starts every room weapon in act **15000**, lying
  (`MakeStgObj` 0x22D68C; only the cart in 15440) [C]. Our core gives **15010** in both places that put one down (`match_types.cpp`
  ApplyRowWeapons, `hctp/objects.cpp` SpawnWeapon). 2011's two motions by grip [C data, m.pac MOT/WEPB; heights above the ground]:

  | grip (like) | 15000 | 15010 | ours on it |
  |---|---|---|---|
  | 3 (4 chair) | flat, 0.35 up | **set up on its legs**: root upright, 4.7 up | lid, hubcap, blue chair, locker door: on edge; the lid (radius 3.3) 1.4 off the ground |
  | 33 (63 can) | on its side, 2.9 up | standing on its bottom | can, barrel, box, TV: HCTP's can lies (15000, 2.8 up) |
  | 37 (65 extinguisher) | on its side, 0.8 up | standing, 6.7 up | extinguisher: HCTP's lies (0.8 up) |
  | 2 (102 hammer) | flat, 0.9 up | none in the bank | hammer, bat, pipe: flat either way (picture) |

  2011's own backstage list (bgEtc.pac WPBS 45010) has chairs in both. MATCH_TYPES_RESEARCH.md's "15010 lying, 15000 standing" is
  the wrong way round for these. To do in the core: 15000 for the HCTP rooms' weapons; no converted file changes.
* **Where they rest**: `CWeapon::ExAction` (0x20e240) sets the gravity bit (+0x18B b3) and clears the speed in act 15000, and
  `CCharGravity` drops it until its contact points stand on the floor [C]. So a room weapon lies on the floor under its 50000.txt
  place, not at that height: `build_props.lie()`. Only room 30's upper level differs: floor (00999.hmd) -30.3, lid -31, can beside it -30.
* Not made: hubcaps from cars that burnt out (offsets by car model: 1100 (23.07, -9.28), 1101 (12.78, -11.04), 1102
  (12.42, -11.41), 1103 (21.53, -9.64)); gmWeaponHitEvent 469 (TV hit: fx row 62) and 544 (hubcap hit: rows 25 + 26).

## 11. The shine in the outdoor area (point 9): 2011's edge glow, fed by HCTP's level light

* 2011's skin (yBumpMapSS) adds in the vertex shader [C, 12 shaders with g_f4Fairy]:
  `glow = Fairy.x * FairyLv.x * (1 - |N.V|) * sum over lights 0, 1, 2 of colour * max(0, -V.L)^Fairy.y`, L to the light:
  the edges light up when a light stands behind the man, level with the camera. Stock wrestlers have Fairy (2.5, 4) /
  (10, 4), FairyLv 1 or 5 [C data, ch100 / ch104]. Light 3 is not in the sum. The gloss uses light 0 only.
* Stock set 10 keeps its strongest light (0.58) in slot 3.
* **Which way the copy's directions point (24 Dec), from pictures with one single light** (hctp-baseline, build 43: t43_ldir30, t43_ldir31,
  t43_ldix31): y as the light travels, **x and z as the way to the light**. The `light` line holds the way it travels on all three, so the core
  stores (-x, y, -z). That is a half turn round the vertical axis. It fits the shaders, which want the way the light travels
  (343DE1E38D573034: `dot(n, -Vec)`; the men's own normals point inwards): they work in a space turned half round against the room.
  Where that turn is made: next point.
  * **HCTP's men's lights turn with the camera, 2011's don't (25 Dec) [C].** HCTP: `CLight::Update` 0x1c4a80 turns each of the three directions by
    the transposed `world_view` (w = 0) before `SetLightVector`, for every man and weapon (re_weapons.md 4.1v). 2011: nothing is done to the
    directions on their way (sub_826E3CD0, sub_826EAED0), and skin shader 17C615C4CD236D9C sets them against the room's own positions (read for
    the edge glow only). That explains the half turn [follows from both, not seen]: the axes of a match camera at our +z that looks along -z are
    the room's turned half round. So ours are right for a level match camera and stay in the room when it moves.
    Differences: move cameras from the other side (a man lit from the wrong side), and the match camera's tilt (22.5 degrees down in one m4 run).
    A patch that turns them by the game's view is written (men-light-camera.patch, for a build after m5), not built. It changes the look the user
    picked on 24 Dec, so pictures with and without come first. The `light` lines stay as they are.
  * The light is the room's, not the man's: two men who face opposite ways are both lit on the same side.
  * Up to build 43 y was the wrong way round: every light from above came from below. Turned in c93befbe, for build 44.
* The glow with the right directions, strength 2.0, camera 5-20 degrees up. "In play" = from our +z side, 60 degrees either way: the match
  camera stands there and turns by 9.2 at most (re_camera.md). Only move cameras go round.

| room | which lights are in slots 0-2 | in play: highest | all round: highest / mean |
|---|---|---|---|
| 30 / 31 / 32 | all but the strongest | 0 | 0.29 / 0.04 |
| 33 / 35 / 36 | all but the strongest | 0 | 0.40 / 0.06 |
| **34** | all three (the user, 22 Dec: "very shiny") | **1.38** | 1.38 / 0.39 |
| 34 | all but the strongest | 0 | 0.76 / 0.15 |
| 34 | the strongest out, the second folded into the fill (builds to 44) | 0 | 0.35 / 0.05 |

  Only room 34 has a light from behind the men towards the camera, its strongest. So that one goes into slot 3, and **folding the second is not
  needed in play**. It costs light: a man's front (surface straight to the camera) gets 1.10 of HCTP's values, folded only 0.78; the
  indoor rooms have 1.04, 33 / 35 / 36 1.24. The y sign hardly matters for the glow: 34's strong lights are level.
  Worked out from the shader; the pictures were taken for the directions only.
* **The user picked the turned light (24 Dec)**, from pictures side by side: "right looks better, match hctp". Build 44 has the directions,
  45 also room 34's second light as a light of its own; the strongest stays in slot 3. Room 34 is not seen yet.
* **A second kind of skin shader leaves the colour out** [C, 24 Dec; vs 17C615C4CD236D9C, 6B087BD58DC75967, 7A6F84A17B4E0B28,
  C7961D7A4BEEDFCE]: `(1 - |N.V|) * max(0, -V.L)^Fairy.y` for lights 0-2 with no light colour, so a light set to black glows on.
  A light not used must also point straight down (stored (0, 1, 0)). Ours until 43: slot 2 in every room, slot 0 in room 34. Which
  men are drawn with these is not known.

## 12. Turns and places of the props' acts (points 2, 10, 11), from HCTP's code

Man's yaw in 2011 = HCTP's + 180 degrees; `FighterYaw(prop.ry)` is HCTP's "tag's turn".
| prop | HCTP | ours | to do |
|---|---|---|---|
| crate 207, whipped in | thrower: the tag's turn; the thrown man: the tag's turn **+ pi** (0x2A5440, constant 0x468B90), both on the tag's place | both the tag's turn | victim `FighterYaw(cr.ry, pi)` |
| crate 207, climbs out (frame 420) | place and turn = the tag's, no pi, either way in (0x2A561C..0x2A5670) | the same | - |
| crate 207, runs in alone | the tag's turn | the same | - |
| shower 420 | place = the tag's, turn = **0** whatever the tag's (0x2B3D64) | 2011 yaw 0 | HCTP 0 is 2011 **pi** |
| locker 400 | place and turn = the tag's (0x2D72E0..0x2D72FC) | the same | the turn is right; the choice is not: |
| lockers, which one | one: his act is no longer a whip after the first | hit box 7 wide grown by 16, the two 12.5 apart: both run, the second (right, 400_1) wins | the nearest in x only, one a throw (showers: grown by 8, 20.25 apart: 3 units of overlap, the same) |
| drums 218 | no place or turn taken: he plays 12014 where he stands, the stack falls by itself (26) | the same | nothing: man and drum only overlap in the picture |

## 13. Driven props and fading objects: what the converter gives (user_feedback_1222c points 2, 3, 4, 8)

The rules themselves are in re_play_rules.md 10. None of this has been seen in the game yet.

**Forklift 320.** Its forks (node bone01 of 1317) are a model of their own, `m=` id **91317**, on the lift's place and
turn; its record moves up with the lift, and crate 1319 with it. The lift by itself (0 -> 18 up): 2.7 at update 5, 6.2 at
10, 10.9 at 20, 15.5 at 40, 17.1 at 60, 17.7 at 80, there after ~88.

**Motorbike 35 (room 31) and cart 10 (rooms 34, 35)**: props `bike` / `pushcart`, no longer weapons. Man's track y 0 and the
object's y 1 start from one place and turn; with a victim y 1 is the victim and y 2 the object. The object alone (1909,
15000, 15160, 15170) is on y 0. The bike's `p=` is HCTP's table 300: top speed, gain, roll loss, brake, turn. A loose prop
stands in its rest key.

| key | HCTP act | | key | HCTP act |
|---|---|---|---|---|
| 12940 | 1900 straight | | 12955 | 15060 right |
| 12941 / 12942 | 1901 / 1902 turning, heading going down / up | | 12956 | 15070 run |
| 12943 / 12946 | 1903 / 1906 get on, from the bike's local +x / -x | | 12957 | 15080 take hold |
| 12944, 12945 | 1904, 1905 (no code starts them) | | 12958 / 12959 | 15090 / 15100 let go, running |
| 12947 | 1907 get off | | 12960 | 15110 ram |
| 12948 | 1908 back | | 12961 / 12962 | 15120 / 15150 shove, at a lying man |
| **12949** | 1909 parked (rest) | | 12963 / 12964 | 15160 / 15170 loose, landed |
| **12950** | 15000 cart alone (rest) | | 12965 | 15250 grapple attack |
| 12951 | 15020 stand with it | | 12966 / 12967 | 15251 / 15252 with a victim |
| 12952 / 12953 / 12954 | 15030 forward / 15040 back / 15050 left | | 12968 / 12969 | 15490 reversal / 15500 hit while holding |

12687-12690 = 12087-12090, the bike's throw. Not converted: 15330 / 15331, 15470-15476, 15501 / 15502.
Room 33's carts in the shop window stay weapons.

**Hands on the bike's grips: OUR addition, not HCTP's** (Main agreed, 25 Dec). The converter puts event key 64 (`40 01 01 01 01 01`: root, both hands,
both feet at size 1.0) at frame 0 of the man's track in 1900, 1901, 1902 and 1908, so that tall and small men reach the grips. HCTP has no such key on
1900-1909; its men miss the grips a little too. 2011 obeys the key without new code (`sub_823C5588` -> `sub_823C4D28`) [C]. Not seen on the bike yet; to look
at: a very tall and a very small man riding, and no jump when getting on and off. `RIDE_SIZE` in `build_room.py`.

**Rest poses** (vertices through each act's track). Bike 1350: its model pose is act 1909's, wheels on the floor (y 0.01).
Cart 1100: on the floor (-0.11) in the model pose too, but act 15000 turns it **-90 degrees** about y: without its act
(12950) it stands crosswise. Crate 1319: its model pose has the sides **5 units out** (20 wide, 5.6 below its place); acts
85 / 86 pull them in (10 wide, 0.63 below). It needs 12785 or 12786 on it all the time.
Act 86 (12786) starts at the raised forks, 18 up: the crate lands at count 32 and its lowest point stays 18.0 below its
place to the end, so it lies on the floor when the element is 18 above the lift's floor and left there.

**Toilet door** (DoorMotion 0x2b44d0): at key i it sets the goal to angle **i + 1** (`lwc1 4(v1)` at 0x2b45e8, v1 = angles +
4 i) over t(i+1) - t(i), so each angle is reached at its own tick: -156 at 18, shut at 82. re_play_rules 10.7 reads one key
late. Our keys 12932 / 12933 are right as they are.

**The big truck.** Attribute 0xDC is in our collision as on the disc: room 31 at x 48.9, z -463.8..-376.1, y -5..0
(1004 records 96, 97), plain wall above, nothing in front of it. Key 12823 is in the bank, and 12824 (12524, the throw off
the roof). The user's log of build 31 has no touch of 0xDC by the player: the fault was the start rule, not the data.

**Fading an object (re_play_rules 10.1).** 2011 can draw our props with a changing alpha [C, code read; not run]:
* Every arena object is drawn by `sub_826FDBD0(object)`, which hands `object + 224` (float, 1 = solid) to `sub_826F75C8`:
  that sends it to the shaders as `g_fMdlAlpha`. A wrestler's model has the same field; his fade is written there by
  `sub_824B4C40` / `sub_824B4910`.
* The object's draw does not turn blending on: it keeps the state it finds. The game's own second pass for a fading man
  (`sub_824B4B08`) sets it round the draw: `sub_826E1F78(dev, 1)` added, `sub_826E22A8(dev, 0)` no z write, draw,
  then the old blend (read before with `sub_826E2928(dev)`) and z write 1. dev = `[0x82EDDC30]`.
* So for a prop: its record's object + 224 = the alpha, and that pair of calls round `sub_826FDBD0` for it only. No change
  in the converted files. Open: a mesh with a cut-out (texture alpha) may drop below the cut-off at 0.22-0.3, and an
  object left without a first pass that writes z shows its own back parts through the front.
* Room 35's **tower** (HCTP stage model 40, translucent in HCTP too) was merged with the ground layer 19; now it is a
  stage model of its own, parking id **10** in the lone room 35, **9** in hctpfountain (it leaves the camera-only walls out). In room 36 it is a plain model and does not fade.
  hctp.txt says where: `stagefade <model> <x0> <x1> <z0> <z1> <alpha>` - the model counted from the room's first id (the
  `room` line's low id; 0 in a lone room), the box for a man's body point in our coordinates.
* A **stage model's** object is `[stage + 6028 + 4 x id]`, its alpha again at + 224 [C: sub_82186500 draws it through
  vtable + 108]. The draw turns blending on itself when byte `stage + 1163 + 12 x id` has bit 0x40, and z write off when it
  has 0x08.

**Knocked off the forklift** (12091, then HCTP act 683) [C data; not seen in the game]. 683 is in MOT_GAME 0, only as variants
110-112 (an earlier note said it was on no bank: only variant 0 was looked up). Converted as key **12970**, same variants, track 0;
the poses are HCTP's exactly. Data frames, two act counts each:

| key, variant | frames | what | root (x, up, z) from where he is put | ends by |
|---|---|---|---|---|
| 12691, 0 | 4 | on his seat, one still pose | (-1.6, 17.7, 5.5), still | jump (op 50) to 12970 variant 110 |
| 12970, 110 | 7 | tipped over, one still pose | (-7.6, 21.4, 4.4), still | op 90: variant 111 |
| 12970, 111 | 9 | in the air | (0, 0, 0): the code moves him, the track doesn't | nothing: held until he meets the floor |
| 12970, 112 | 65 | lands on his side, rolls onto his back (on it from frame 24) | (0, 5.8, 0) to (-9.9, 1.7, -4.5) | yaw + 40.1 degrees (op 82, 7301), then the lying act |

He ends **face up**. The jump at 112's end is op 49 with a 16-bit act, bytes 190, 1 = **446** (lying face up, then getting up), not act
190 variant 1; ours goes to 2011's 443, as every face-up end. The fall's phases are the pole jump's (12510 = 12810). Sounds: SE 28 at
frames 0 and 28 of variant 112 (no `actse` line: those lines name no variant).

**The motorbike's front wheel** (build 33: not drawn, at rest and riding). Its bone01 hangs on bone05 (root > bone02, steering > bone05
> bone01), so in bone-number order the child came before its parent. None of 681 stock models (gm, bgEtc, bg78) has that, and of ours
only the bike [C data]. 2011 multiplies nodes out in list order (`sub_826E5450`) [C]. Now parents come first
(`hctp2jboy.parents_first`): root, bone02, 03, 04, 05, 01, 06, 07; seen drawn in build 35.
**Track bones go by name** [C]: an object's motion part ('S3MW', constructor `sub_823C1310`) looks up "root", "bone01" .. "bone39"
(table 0x82012F70; a wrestler's names at 0x82DA0F80 when the model has "kubi") and track bone k drives the node of that name, a
missing name node 0. The order in the list doesn't matter. So 78898dc2's renumbering of the bike's 14 tracks (mods_b34, mods_b35)
was wrong: the front wheel's roll went to bone05, the fork's top, and the wheel circled it (b35_wheel_closeups.png); the
steering went to bone01, the rear wheel's roll to bone03 (no faces). Undone: bones 1 / 4 = the wheels' roll, 2 = steering, 3 = stand.
Seen in hctp31 (mods_b36, exe_b35, test aid; b36m_wheel_closeups.png): wheel in the fork, bars turn with it, spokes differ from picture
to picture; drag and throw fine. Not judged: side stand, backwards, the worlds.

## 14. The shower, the fountains, and which effects have been seen (23 Dec, user_feedback_1223 points 1 and 5)

**Shower** [C]. HCTP (`GmShowerCheck` 0x2b3c40, `SetYugePos` 0x2b3e70): water 35 at the head at once, 180 updates; 10 updates later steam
36 (450) and 37 (240) start at the shower, then 36 follows the victim's root bone. Ours started all three, but (a) the looks were crossed
(35 steam, 36 / 37 water), (b) 36 played where HCTP parks it, 40 units away, (c) the borrowed splash was over after 65 updates.
**Fountains** [C]. The borrowed splash births for 30 updates, is gone at about 65 and was only looked at every 120: all jets puffed
together, then about a second of nothing. HCTP's jet is steady: about 4 births an update, 90 drops at most, up to 15 units high.
**Both, and the valves' steam** [C code + the set's own data]: the 38 steam and water copies (101-109, 111-139) of every set up to
mods_b36 were not in the pack's table 16000 (2.1), so they had no texture: the null-object draw commands of status.md.
All are potential fixes. Build 40 with set mods_b38 (b40_shower / steam / exhaust_sheet): shape, place and timing show, but every copy
was drawn with whatever texture was bound last (brown splinters): mods_b38's added table entries began 2, 0 instead of 0, 2, so the
loader skipped them. Fixed from set mods_b40: the shower seen
on build 40 (test aid, e40_shower_sheet.png): pale water 60-180 updates, white soft steam, 0 "object was gone" lines (42,000 before).
**Effects drawn over things in front of them** (steam over the sandbag 50 units nearer, exhaust over the forklift and a crate): the start
request's +8 must be 1 [C: the game's own `sub_82534D40` passes +4 0, +8 1, +12 0, +16 0]. `sub_823D98B8` keeps it in the emitter
(+140); while it is 0 the draw `sub_823D9498` sets a render state (`sub_826E21D0(ctx, 1)`) that the full-screen draws also set
(0x823A8D5C): no depth test [L]. The port's `FxPut` (src/hctp/fx.cpp) clears the whole request, so it passes 0.

Effect rows against the kept pictures (runs/, runs/keep, to build 38). "Started" = the core has a call for it, or a log line shows it.

| rows | what | started | seen in a test picture |
|---|---|---|---|
| 45-50 | 31: generator smoke and sparks | yes | **yes** (r3_fx_generator2, all three bursts) |
| 0, 1, 3-7 | 35 / 36: fountain jets, splash, mist | yes | only the old puffs (b3_water_sheet); the new jets never |
| 9 | 36: water surface | a model, not an effect | yes (b3_water_sheet) |
| 32, 34 | 30: valve steam | yes (32 in 13 log lines) | only the old row of puffs (r3 / t_room30_215); as an effect never |
| 35, 36, 37 | 32: shower water, steam | yes (one log) | never |
| 54 | 32: TV sparks | yes (2 log lines) | never |
| 60, 61 | 32: wall debris, dust | yes (2 log lines) | never (the wall's pieces are, r3_fx_wall) |
| 55, 56, 58, 59 | 31: car smoke | call only | never (r3_fx_generator: car broken, no smoke to see) |
| 57 | 31: forklift exhaust | call only | never |
| 13, 21 | 33: taxi explosion | call only | never |
| 38, 39 | 33: window glass, dust | yes (2 log lines) | never |
| 15, 16 | 35 / 36: lion sand | call only | never |
| 42 | 31: bike exhaust | **no call** | never |
| 23, 24 | 33: helicopter sparks | **no call** | never |
| 25, 26 | 33: weapon-hit spot | **no call** | never |
| 62 | 32: weapon-hit spot | **no call** | never |
| 43 | 31: tyre marks | no 2011 effect, no line | never |
| 40, 41, 63 | extinguisher, move mist | left to 2011's own | - |
| 11, 12, 19 and the dead rows of 1.4 | not visible in HCTP either | left out | - |

### 14.1 Rows 15 / 16, 38 / 39, 42, 55-61 (after mods_b36)

* Types 17 / 18 spray a flat ring: direction 90 degrees off the emitter's axis +- half the cone, any angle round it [C
  `GetEmitRandRotY__26CParticleCircleActiveParamFv` 0x193260]. 2011: command 0 speed with a 360 degree turn round y.
* The green glow behind the forklift (build 37 + mods_b36, b37_box_sheet.png) was the borrowed 78PK effect 5: its smoke is
  coloured (150, 255, 150) and its dots (153, 255, 153) [C data]. Rows 55-59, 42, 15 / 16, 38 / 39 and 60 / 61 are now their own
  effects with HCTP's textures and numbers, like the water and steam. Potential fix, checked offline only.
* Row 57 has no end of its own (births for as long as it runs): start once, move it, stop it.
* 23 Dec: the last borrowed ones are HCTP's own now too: 13 / 21, 23-26, 45-50, 54, 62; new: 40 / 41 (extinguisher) and 63 (mist).
  The core already starts and stops 13, 21, 45-50 and 54 by row number, so these need no new build. Nothing starts 23-26, 40, 41, 42, 62
  and 63 yet. Known difference: HCTP's generator sparks (type 14) bounce once on the floor, ours fall through it (written since: section 18). Offline only, not run.
* Later on 23 Dec: row 63 is out again (our men do 2011's moves; 2011's mist move brings its own). **Row 43, the bike's marks, is in**
  (id 230 / 231): 2011's layer type 2 draws a picture turned in space, and its own 78GM effect 2, layer `Ground`, lies on the floor by
  command 21 = (90, 0, 0) [C data]; the size rule (+ 64 bytes a particle) holds for the stock ones checked. HCTP's model 1251 is 1.9 x 2.4 at
  size 1, so the picture is put on a square. Its length lies along the emitter's z: the core must turn the emitter with the bike.
  Rows 42 and 43 birth until they are stopped (HCTP restarts them in every update).
  * **A black square in the bike's marks is HCTP's own way (25 Dec) [C code and data; HCTP's picture not seen].** Row 43 lays one mark an update, each
    lives 180, and nothing asks whether the bike moves: `SetBikeParticle` 0x229c50 looks at the speed alone (over 0.01 at 0x466158, or braked harder than
    the parameter in this update), and a wall doesn't cut the speed (re_play_rules.md 10.2). One mark is faint; 20 on one spot leave 15 % of the
    ground's light, 40 leave 6 %. Seen on m5 (tm5_bikelane): he reached out at u 15093, stood at (145.2, -448.1) from 15099 to 15155 at full speed, 56 marks.
  * Known difference: HCTP's emitter runs 30 updates from each start (`MyAction` 0x248480) and isn't stopped by `SetBikeParticle`, so up to 30 more
    marks (or puffs of row 42) come after the bike has stopped. The core stops both rows at once.
* **Blended props** (`build_props.py`, only with `HCTP_BLEND=1`; needs a game that reads `blend=`): shadows 1263, 1333, 1334, 1336, 1282, 1337 and
  the rotor 1108 (its second layer, scroll 0.488) mode 0, brake light 1338 mode 1, seven records with bone07's place + 0.5 in the model. The
  sandbag's shadow has the bag's height taken out: the bag hangs at -50. With it the `lamp 208 <model> 3000 3001` line of room 30.

## 15. Texture layers, scrolling, moving lights and glows (23 Dec; `hctp_layers.py`)

Checked offline only: the converted rooms 33, 34 and 35 were read back. Nothing here has been seen in the game yet.

### 15.1 HCTP
* A sub mesh has **up to four texture layers** of 48 bytes at its start; their count is the u16 at +0xC0 (the u16 after it is the
  vertex count) [C code `DrawStageModel` 0x155180, C data]. A layer: f4 colour for the lights, f4 colour for the ambient (4th value
  = the layer's alpha), u32 mapping, u32 flags, u32 texture, u32 scroll number. The sub mesh is drawn once per layer, the same
  points, with the model's own blend.
* Mapping 0 = plain, 1 / 2 = a reflection (**not converted**), 3 = plain plus an offset from the file's **scroll list**
  (count at 0x38, list at 0x3C, + 8; two floats each). The offset grows by that value 50 times a second (PAL) [C code].
* `l(n)`: light motion n of MOT_GAME 7 becomes the model's ambient; the room's three lights stay [C code `DrawOneModel` 0x2221A0
  -> `SetAmbient`]. `m(n)`: the model moves by motion n. Both have 30 key frames a second.

### 15.2 2011
* Shader `yUVScroll`: offset = 0.01 x `g_fScrollU / V` x the model's clock [C shader]; the clock grows by 1 an update, 60 a second
  [C code `sub_826E6ED0`]. HCTP's value v is therefore 100 x v x 50 / 60. A value over a quarter of the picture is a jump, not a
  glide: it is kept jump for jump (100 x v), so it runs at 60 jumps a second instead of 50.
  An additive stage model's texture is the exception (28 Dec, `fuse`): room 30's metal plate (stage 41, -0.44) flickered on a sharp
  picture. It now has what two updates show together and glides by half of what two jumps come to, 0.06. Offline only, not run.
* Stage flag `a`: colour x alpha is added to the picture, alpha test > 1 [C code 0x821868E8-0x82186918, `sub_8270D3A0`]. The old
  note "drawn in its light motion's colour" is not confirmed by the code: the squares were solid. For the glow models of a room (24 Dec) the reason
  was the material's shine, `g_fSpecularLev` 0.5, which 2011 adds whatever the texture shows; with 0 the button lamps are a soft green (seen, build 45).
  The converter now multiplies the texture by its alpha and gives it full alpha: right whichever way 2011 reads it.
* `l(n)`: light set n of stage entry 30000 (elements 0 / 1 = fill, 10-12 = lights). `m(n)`: motion n of entry **30001**, a YMKs bank
  read when the stage is loaded, if it is there [C code `sub_82183C10`]. bg78 has none; bg03's has one motion. A key:
  count, f3 place x 100, f3 turn, f 1.0; one frame an update; event `82 01 00` on the last frame starts again [C data bg00].

### 15.3 What the converter makes of it
| room, model | made |
|---|---|
| 35: 30 | basin water: additive, both layers, both scrolls, 0.375 bright |
| 35 / 36: 1225 | falling water: all four layers (0.2, 0.4, 0.3, 0.2 strong), each with its scroll |
| 35 / 36: 6, 1226 | the thin water over the stone (0.15 strong) scrolls down; in the see-through layer 19 |
| 33: 45-47 | light pools moved by motions 13300-13302 (480, 480 and 440 updates) |
| 33: 48 | flash: light set 3305 (60 updates); the steady part the room's lights add (up to 0.40) is a still copy beside it |
| 33: 22, 43 / 34: 7 | boards and people scroll |
| 30: 41 | the glint on the floor (jumps); it was left out completely before |
| 30: 40, 31: 40, 32: 21, 33: 40, 34: 21 / 22, 35: 39 | street lights, shower glass: additive at full strength (was a plain layer at a quarter) |

31/41 has no faces in HCTP's own file. Models 1285 / 1286 (cars, room 31) have no moving wheels: what scrolls is a faint
reflection on their windows, about 3 of 255 levels; the taxis' the same. Not converted.

**Room 30's button lamps** (217 x2, model 1246, `CGmSwitchLight`) are in the stage too: additive, light set 3000 = green, up and
down in 80 key frames (160 updates). Set 3001 (red, steady) is in entry 30000 as well: HCTP uses it while the button's cycle runs
[C code 0x2CA480, 0x2CA690]. The change of set needs the core; without it the lamps stay green.

A lamp is in the finished stage twice, on purpose: HCTP lights it with the room's three lights plus the moving set, and a 2011
stage model takes one light set. So one model holds the moving part, another the steady part; as added layers they sum. HCTP cuts
the sum off where texture x colour x 2 is full, 2011 doesn't: until 26 Dec the lamps were too dark for most of the cycle and their
patch on the floor pulsed green, where HCTP's is always at full. `hctp_layers.split_light` now puts the cut-off curve into the set.
Reckoned against HCTP's curve (share of full, largest error): lamp 0.39 before, 0.00 now; floor patch 0.88 before, 0.04 now; room
33's flash 48 0.33 before (red), 0.00 now. Not seen in a game yet.

**Blend calls of 2011** [C code, vtable 0x8205E4A0]. `sub_826E1F78(dev, n)` is the blend **mode**: 0 normal, 1 added, 2 taken
away - not on / off as section 13 says. On / off is `sub_826E1EE8` (now: `sub_826E28D8`), alpha test on / off `sub_826E1F30`
(`sub_826E2900`), its value `sub_826E2218` (`sub_826E29F0`), its rule `sub_826E1FC0` (`sub_826E2950`), z write `sub_826E22A8`
(`sub_826E2A18`), the mode's getter `sub_826E2928`.

`HCTP_LAYERS=0` builds as before: rooms 33 and 35 come out byte for byte the same.

## 16. Room 36's water: basins, waves and spray (24 Dec; audit 36-04, 36-05, 36-09)

[C] unless marked. All of it asks 709 (`CGmFloodObservation`, only room 36) which men are in the water (re_audio.md 17).

**The basins' water** is particle row 9 (type 20, `CGmFountainSurfaceOfWater`), placed twice, at both fountains, 4 up. It has two parts:
* model 1213: a flat 155.6 square with two layers of `water_a`, 0.176 and 0.157 strong, steps (0.001, -0.001) and (-0.001, 0.002) an update.
  **Ours had no water in these basins at all** (room 35 has it as stage model 30). Now in the see-through layer 19, `hctp_fake56.pool_water`.
* a wave net (`CWater`, stage 36 50101/3000): 33 x 33 points, 5 apart, -80 .. 80, added (ALPHA 0x48), colour (0.8, 0.9, 1.0) at 0.8, with
  the picture `suimen` mirrored in it: u, v = (1 - d / (1 + d.y)) / 2, d the way from the eye to the point (0x29cbe0); only the net's points over
  the basin show (587 of 1089, bits at 57008), 0.6 strong. Ours (24 Dec, `hctp_fake56.pool_mirror`): the net at rest, added, mirrored as seen from the
  room's middle 25 up; it doesn't change with the view. About 7-18 of 255 levels, 57 where a lamp is mirrored.

**Waves**: at each of the 8 men who is in the water, moves his hips more than **0.5 an update** (x and z) and is over the net, the net is pressed
down at every update (`Drop` 0x29cae0). Next height = half the sum of the four neighbours - the height before; a quarter of the net an
update, so a wave runs 0.71 x 5 in 4 updates = 0.88 an update. One press is 0.2 to 0.5 deep, an eighth of it at each of the 4 next points (0x29c960). Nothing damps it but the level being kept.
Ours: `RIPPLE`, ids 235-243 (a copy for each of the 8 men), a flat ring that grows at that speed for 24 updates; a new one every 4 updates, which stays where it was made while the
emitter goes on with the man [L 0x823e0490: speeds are turned to world at birth]. A quarter as strong as the picture itself; strength, width and life are a guess [G].

**Spray**: rows 11 and 12 (type 22, `CGmSprayParticle` 0x2481d0), both the same: `suiteki`, added, 6.5 births an update, life 13, straight up in a cone of
80 degrees. f12 is the **man's number**: 0 and 1. The row starts off at every update and is on only while its man is in the water, moves more than 0.5 an
update and his hips are less than 12 over the floor (y > -12); its place is then his hips + 5 down. It is not run at all when g_pChar 3 or 4 is
there, so with four men there is none. In room 35 the two rows are placed too, but 709 is not: never seen.
Section 7.5 took them for a spray under the floor. In the converter for room 36, ids 232-234.

Checked offline only: the basins' water reads back from the stage file with both steps; the pack has 161 entries. Nothing seen in the game.

## 17. The forklift's crate: models 1319, 1341 and 1336 (24 Dec)

[C 0x2fb750, 0x2fbb90, 0x2fbdb0]
* 1319 (`kibako_big`, seven bones) is the crate that tips off and breaks: acts 85 and 86. Act 85 closes its sides by 5 each, and then it is
  the same box as 1341 (`kibako_big_a`): 10 x 15 x 10, in the same place [D].
* HCTP draws **1341 for as long as the crate is on the forks**, in one piece, so that it can fade: under full strength it is drawn without
  writing depth. From the tip-off on it draws 1319. Same size, same picture: **1341 is not needed**, 1319 in act 85 does.
* 1336 is the crate's painted shadow, at the crate's x and z, 0.3 over the floor. Its **strength** goes by the crate's height: `0.5 + 0.5 * (18 -
  height) / 18`, never under 0.5: 0.94 with the forks down (the crate is 2 up), 0.5 with them up. Ours stays at full strength.

## 18. Light changes in play, the generator's glow and bounce, the helicopter and the headlights (24 Dec; audit 31-09, 32-13, 33-06, 33-29)

[C] unless marked. Written in the converter, nothing seen in the game. The core has to be told each of it (last list).

**Light and motion keys** (MOT GAME 7, `CMotionLight::Action` 0x200140, `ObjColor` 0x200cb0): a key's first byte + 1 is a length in key frames (2 updates each).
The key's value is where the light goes **from its frame on**, straight, reached after that length: at the next key. We had it reached at the key's own frame,
one key early. Times Square's flash 3305 now rises over 3 frames from 9 and falls over 18, as in HCTP; the pools 13300-13302 and the button lamps too.

**Three events change the room's eight lights** (0-2 + ambient 3 the men's, 4-6 + ambient 7 the room's):

| event | what HCTP does |
|---|---|
| generator 311 (`CChangeLightColor` 0x226560) | all eight at 0.15 for 160 updates, then back at once |
| television 435 (`gmTVClash::EventStart` 0x2f1930) | both ambients by light motion 3200: 0.1 to 0.8 and back, three times, 6 updates a leg, then 0.8 until its act ends (52 updates) |
| a taxi blows up (`ChainExplosion` 0x1a6dd0) | motions 15600-15607: the six lights and the men's ambient to full white by update 14, back by 42; the room's ambient stays. Then a camera shake (`CamaraYurasu` 0x1b32c0): the view up and down by 0.9 x cos(67.5 deg x i) x (1 - 0.07 i), i = 0 .. 12, the same at any distance |

Our room light is in the vertex colours, so a change of it can only be one factor for the whole room. `hctp_light.show_lines` works it out: the factor nearest to HCTP's
formula over all vertices of the room. Left-over error 0.05 (generator), 0.01-0.08 (television), 0.10 (taxi) of full light.

**The glare** (`CDrawGlare(0, 160, 0xED)`) is a bloom: the picture at 64 x 64, less 237 of 255, spread by 1, 2 and 4 texels four ways and added. Only the sparks are
that bright, so only they glow. Ours: a soft glow in the picture of 48-50 (`HALO`); its strength is a guess [G].

**The sparks' bounce** (type 14, 0x193740): at the floor vx and vz x 0.7, vy x -0.7. None of 2011's 36 particle commands was found to do that. Ours: a second burst
from where they land (`bounce`: about 17 updates later, 23-30 units on), ids 244-249. The places are a cloud, not each spark's own.

**The helicopter** (`GmHeli::DrawPropeller` 0x23eba0). All added to the picture but 1111:

| model | drawn |
|---|---|
| 1108 rotor, 1109 windows and lamps | always, with the body |
| 1110 red tail lamp | always; strength over a cycle of 60 updates: up over 30, full to 50, down to 0 at 60 |
| 1116 dust, on the ground under it | while it is less than 100 up: (1 - (height - 60) / 40) / 3 |
| 1111 green mark | while someone rides and it is 100 up or more: on the ground at the rider's x and z (on a taxi's roof when one is there), turning 3 degrees an update. Normal blend |
| 1112 red mark | while the rider is in act 12001: on his opponent, following by 2 an update, over everything |
| 1114 the body, added at 0.3 | in the flight's last part, **in place of** the solid body, which is left out then (0x23e990). Set right on 29 Dec: before, this said "added again" |

**The faint helicopter** [C]. 0x242840 divides its flight by its motion's tick (+0xB0): 220, 960, 1700, 2780. From 2780 on, 112 ticks to the path's end,
HCTP draws the body only in `DrawPropeller`, added at 0.3 (0x466ec0); its rotor and lamps go on. A tick is half a path frame: ours from the `heli` line 1390 on.
In the set: 1114 a second time, last of the `helimark` models, the same model file. Our choice [G]: solid while a man hangs on it and while it flies back.

**The taxis' headlights** (`GmCarRun::DrawLight` 0x1a6cc0): models 1104-1107, one for each taxi kind, added, half a turn to the taxi's yaw, while it drives and has not blown up.

**Pictures mirrored in windows** (24 Dec, `hctp_layers.flatten`): the second layer of the passing cars, the four taxis and the pipe 319 is worked into their first
picture. Exact for the taxi 1102, whose layer lies still. The others at their mean: theirs slides, jumps or turns with the view, and a 2011 prop's picture can't move.
Row 63 is a green mist of three of HCTP's own moves, not of a room: 2011's moves bring their own. Nothing to start.

**For the core:** the `show` lines; rows 100 + n and 200 + n started with row n (48-50), never stopped; the props `helimark` and `taxilights` placed (parked at y 5000);
the strength of 1110 and 1116; starts for rows 23 / 24, 25 / 26, 40 / 41 and 62.

**The title mark** (24 Dec, `hctp_mark.py`; `CYmpCtrlGame2D::DrawTitleMark` 0x2997b0): model 1002 of GAME2D.PAC, GA2D / DALL (request at 0x2337f4), part 3. An eight-sided
diamond with the SmackDown logo, 1.23 wide, 3.48 high, origin 0.03 under its lower tip. At the holder's head, 11 x his height factor up, turning 0.01 a draw. Even light 0.5,
no blend. Not drawn in acts 12071, 12076, 12077 and 12086. One object a package, `titlemark` in hctp.txt. Checked offline only.

**2011's own effects in the packs** (78PK's, slot 3): are they ever asked for? sub_82152258 starts every effect; build 47 notes each id 2011 itself starts there in the update log
("effects: 2011 itself starts 3/<id>"), build 48 also marks one the pack lacks. First match (t47_winw, 24 Dec, 14 minutes, room 30, no hazards): none. Not proof: one room, one match,
and the note has not been seen to work yet. Nothing is taken out of a pack before several matches in every room.

## 19. The weapons' light: given by the game (26 Dec; light=code)
**Decided: `LIT_BY_CODE` on (8ca009a6).** Main's rule was: the painted light stays if it fits in pictures, else light=code goes in.

Pictures: build m8, the can on the floor and the lid in a man's hands, rooms 30 (bright) and 34 (dark), sets mods_b51 (painted) and mods_b51c (light=code). The can lies the
same in all four, so its model was laid over it (outline 99.3 % the same, place within a unit) and each pixel divided by its texture. **HCTP's side is worked out from
its lights and materials on the disc, not taken from a capture: there is none.** Brightness against the texture:

| | HCTP, worked out | b51, painted | b51c, light=code |
|---|---|---|---|
| can's end face, room 30 | 0.62 | 0.66 | 0.58 |
| can's end face, room 34 | 0.32 | 0.70 | 0.33 |
| can's side, room 30 | 0.56 | 0.56 | 0.55 |
| can's side, room 34 | 0.59 | 0.57 | 0.59 |
| mean difference a pixel, of 255, rooms 30 / 34 | | 9.0 / 23.1 | 5.8 / 3.3 |
| lid in the hands, rooms 30 / 34 (rough: his pose differs, HCTP for a flat lid) | 0.92 / 0.47 | 0.90 / 0.92 | 1.07 / 0.53 |

The lid in room 30 is tilted towards the light in b51c's picture; the most HCTP's light can give there is 1.06. Nearly white (250 or more) are 3.7 % of its
face; HCTP's texture under 1.06 gives 3.4 %. So it is not burnt out more than HCTP's own.

A painted weapon looks the same in every room, in the colour of the room it was painted for (yellowish in 34, where HCTP's light is grey). The TV and the locker
door keep the room's painted light and lose their shine (specular level 0.5 -> 0): HCTP has none. The motorbike as a weapon is in no room of ours; the bike that is ridden is a
room's object and does not change. Not measured: the other weapons and rooms, a weapon while a room's light changes (`show`).

**Open: no shadow under a weapon at rest** (the can, both rooms, both sets, m8); the lid in flight and the locker door have one [pictures, baseline]. HCTP draws a round
one under every weapon (`CWeaponMaruKage` 0x20ad50, WPON / KAGE). Not the model: lid and can come from one converter with the same flags.

## 20. The round shadow under a weapon (26 Dec) [C read in the code and on the disc, not seen in play]

Units as HCTP (1 = 10 cm, y down). `CWeaponMaruKage`: made for every weapon (`AddWeaponShadow` 0x20b390), drawn by 0x20af90.

* **Model:** entry 2000 of the room package (the code looks for "number 1000", which is entry - 1000). One flat square of 10 x 10 round its
  origin, texture `kyouki_shd` (32 x 32, black, a soft round spot, alpha 25 % at most). Rooms 30-35 have it, the same file as the
  arenas. Room 36 has none, so a weapon there has no shadow.
* **Table:** M.PAC WPON / KAGE, read at the start (0x20aa70) over the built-in one (0x419bf0): {weapon number, size n, end 1, end 2}, all x 0.1.
  A row for each weapon of ours except the lion's head (3), the bike (35). The ends are points in the weapon's own space.
* **Lay-out:** both ends go through the weapon's matrix; their heights are dropped. Centre = the middle between them; it is turned so that its
  length runs from end to end (yaw only, it always lies flat). **Width = n, length = n + the flat distance between the ends.** So it
  stretches with the weapon and gets shorter as the weapon stands up. Lying flat: can 7 x 10, pipe 1 x 15, locker door 8 x 8 (both ends at 0).
* **Height:** 0.1 above the weapon's *place* (+0xE4), never lower than 0.6 above height 0. No ray to the floor. Size and strength do not depend on the height.
  * Lying: the place is where gravity stopped, so on a truck's roof or a raised floor it lies there.
  * In a hand (fixed to a bone): the place is set to 0, 0, 0 (0x1c3424), so the shadow is at 0.6 above height 0 under the hand, also when the man stands higher.
  * In the air: at the weapon's place, so it goes up and down with it as far as the place does [L].
* **When:** whenever the weapon is drawn: +0x188 bit 0 (drawn) and bit 4 (shadow), both set when the weapon is made. No test of act, holder or scene.
  Cleared for a broken table that vanishes and for one placed chair (0x22dd1c; condition not read further).
* It does not write depth (`SetGSRegisterZBUF(1)`).
* **HCTP's other weapon shadow** (`CWeapon::DrawShadow` 0x20c170, the model thrown flat on the floor) needs extra models (variants 4, 5 and 8 of a weapon).
  No room 30-36 has one, so the round spot is the only shadow a weapon has backstage.

**In our rooms** (`hctp_wshadow.py`, 26 Dec; not in a set, not seen in a game): one pool of 17 squares for a world, a prop of kind `weaponshadow` that every
room names with the same records, and the table as `weapon_shadow` lines.
HCTP's rooms only: SYM draws no shadow under a weapon backstage.
