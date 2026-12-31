# HCTP backstage doors (gates): the original scene and how to play it in SvR2011

Research only (17 Dec 2026). Tags: **[C]** read from code or decoded from data, **[L]** likely, **[G]** guess.
HCTP = `SLES_520.36` (EE addresses, `eedis.py`); 2011 = guest addresses / `port/src`.
Scratch scripts that printed the numbers below: `E:\SvR2011 Work\hctp\doors\` (`dump_acts.py`, `root.py`,
`door2.py`, `s11gm.py`, `s11rec.py`).

Units: HCTP and 2011 world units are 10 cm, y down (y -30 = 3 m up). "Act frame" = a motion frame (HCTP
`frame = tick >> 1`, 30 a second as authored, NTSC timing). Angles from motion keys: s16 x 360 / 65536.
Gate-local frame: the gate's 50000.txt point, turned by its `ry`; +z points through the doorway,
the room the wrestler leaves lies on -z.

## Short answer

- **WRONG, corrected 23 Dec: every exit act has a moving camera on the disc (channel 50, bank id act | 0x4000), and the `w`
  models are drawn with it - re_behind_gates.md.** Was: HCTP has **no door camera**. Pressing the button at a gate deletes the game camera (`StopCamGame`,
  `StopFixCam`): the view stays where the follow camera was that frame [C code, L what it shows].
- The other wrestlers, every held weapon and the weapons within 3 m of the gate are **hidden and frozen**
  at once (`+0x188` bit 0 cleared, which skips both `CChar::Action` and `CChar::Draw`) [C].
- The leaver is put **on the gate point, turned to the gate's rotation**, and plays the gate's exit act.
- The **door leaf is the gate object's own model** (stage file 1000 + id x 10: 03020 / 03030 / 03040 / 03050).
  The same act's track y1 plays on it (`JumpAct(gate, act, x0, y1)`) [C].
- The act's own op 18 fades to black over 1 s; once black, the next stage loads.
- In the new room everyone stands (`JumpFight`) at the entry gate's 8 spots, a new follow camera starts,
  and the pads stay stopped for 30 more frames [C].
- Our converter has never converted the four door models; the y1 leaf tracks are already in the world
  bank [C].

-------------------------------------------------------------------------------------------------------------
## 1. HCTP side

### 1.1 Who may use a gate (`CGate4::Action` 0x22f720) [C]

Each frame, for each of the 8 wrestlers (`g_pChar`), all of these must hold:
- the rule allows the backstage (`GetRule()+0xd`);
- the gate has existed for 300 frames (gate `+0x50` counts Actions; the gate is made at stage load, so this
  is 300 frames after arriving in a room). `+0x90` = 1 meanwhile, and the marker draws model 15 instead
  of 14 (`Draw__6CGate4` 0x22f4a0; it bobs by `counter & 63`) [C code, L look];
- gate 209 only when hide item 11 is unlocked (`HideCtrl::IsHideOpen(11)`);
- in Slobber mode (`GetRule()+0x17 == 2`), wrestlers 1-4 must all exist and have `+0x174` set (opponents
  beaten [L]), and only these moves are allowed: stage 35 -> 31, 33 -> 34, 34 -> 31, 31 -> 30, 30 -> 32;
- no stage load running (`AnyNowLoad == 0`);
- the wrestler is active (`+0x188` bit 0) and in the backstage (`+0x172 == 1`, set by Rear: `!IsArena()`);
- |dx|, |dy| and |dz| to the gate point are each under 10;
- the action button (pad bit 0x80) is pressed. A CPU wrestler reads its virtual pad (`port | 8`), so the
  CPU uses doors through its AI;
- `CMot::WalkFight` is true: he is walking or standing in his stance (corrected 23 Dec; running or lying does not count);
- for a CPU, `+0x1d0 == 0`.

The first wrestler found makes `new CMoveStage(char, dest stage, gate, exit act, entry marker)`.
- Gate 207 with stage 34 as destination becomes stage 35 / marker 208 when the match started in stage
  0x16 / 0x17. This is the fountain world's swap.
- In Slobber mode from stage 35 (0x23), the destination becomes stage 33 / marker 210.

### 1.2 The scene: `CMoveStage` ctor 0x22eb40 and `Action` 0x22ef90 [C unless marked]

**At the press (frame 0):**
1. The room's ambient music stops (`end_background_enviromentMusic`).
2. The leaver's position (`+0xe0`) and rotation (`+0xd0`) are copied from the gate object. The disassembler
   misreads those `lq`/`sq` pairs as MSA; the words decode as `lq`/`sq` [L→C]. His shadow plate (`'SARA'`
   link, `CSara::Pos`) is moved there too. Then `JumpAct(char, exit act)`.
3. The gate object: `+0x18d` bit 3 and `+0x188` bit 2 are set (motion on [L]), then
   `JumpAct(gate, exit act, x 0, y 1, frame 0)`. The door leaf plays the act's y1 track.
4. `padstop = 1000` (no pad input), `PlayTimeStop = 1` (the match clock stops), `AnyNowLoad = 1`.
5. Hidden (`+0x188` / `+0x190` bit 0 cleared):
   - every held weapon (`+0x18 != -1`);
   - every weapon that is not a gate (id < 200 or >= 212) within 30 of the gate point.
     In full (25 Dec) [C 0x22ee00..0x22ee88]: all 72 slots of `g_pWeapon`; only the gates' own ids 200..211 are left out, no other
     kind. Less than 30, a true distance in x, y and z (`GetKyori` 0x144360), from the gate object's +0xe0 to the weapon's +0xe0.
     Looked at once, at the press. +0x188 bit 0 off = no `CWeapon::Action`, no `CWeapon::Draw`; it is cleared in +0x190 too, from
     which every act change takes the flags anew (`ExAction` 0x20de94), so an act can't bring it back.
   - Neither is set again: `CMoveStage::Action` and Rear don't touch the bits; Front deletes slots 0..63 with the old room (what
     64..71 hold: not looked at). So the leaver's own weapon is hidden from the first frame and is gone after the door.
   - The motorbike is weapon 35. Getting on writes 0xff to its +0x18 (`CaseFight` 0x1f2368), getting off 0 (`CBike::GetOff`
     0x229578), and only -1 counts as not held: so a ridden bike, and one that was ridden before and stands empty, is hidden at
     any distance; one nobody has ridden yet only within the 30 [C]. Its painted shadow is drawn by `CBikeShadow::Draw`
     (0x22aaf0), which doesn't ask the bit, so the shadow would stay [C code, not seen].
   - The forklift is a room object (`CVehicleForkLift`), not in `g_pWeapon`, but its draw leaves out everything, the crate too,
     while `AnyNowLoad` is 1 (`MyDraw` 0x2fbdcc, 0x2fa97c), which is the whole scene: hidden at any distance, with a driver or
     without [C]. A driver's act is changed by point 6, so it is parked at once: state 0, no act for getting off (0x2fb198).
6. Every other wrestler gets `JumpAct(0, x 1)` (stand), `+0x188` bit 0 cleared (no Action, no Draw:
   **hidden and frozen**), and `+0x280 = 100`.
7. `sw_dq = 0`. `StopCamGame()` and `StopFixCam()` destroy the `'CAMG'` / `'CAMF'` camera objects. Nothing
   else drives the camera, so it **freezes on its last view** [L: no other writer found].
8. The new stage's data starts loading in the background
   (`MakeGameLoad_Stage(dest, Front, Rear)`, plus `MakeGameLoad_CharSlobber` in Slobber mode).

**Each frame, `Action`:** it waits for the first of these:
- the leaver's act changes;
- the act has no data at its current frame (`CEKey::ChkData`);
- the `'FADE'` object's fade has finished: counter > duration + 1, which happens one Draw after the
  fade completes.

It also needs the stage data in, no render flag 1, and no bank transfer pending. Then:
- `nAnyStage = dest`, `AnyNowLoad = 0`, `padstop = 1`;
- `StageSetUp()`:
  - Front deletes all 64 weapons and the old stage;
  - a new `CStage` is built;
  - Rear runs;
  - `MakeCamGame(0)` starts a new follow camera;
- `SetDrawFlg(0)`: the screen is not drawn while the gimmicks load.

**Next frames:**
- `padstop = 30` every frame until `IsGimmickLoadEnd()`.
- Then `SetDrawFlg(1)`, `PlayTimeStop = 0`, the object deletes itself, and the ambient music starts again.
- Who fades the screen back in is not found [L: the stage load / draw restart].

**Rear (0x2301e0), the new room:**
1. It finds the entry marker among the new stage's gate objects. Marker 200 (coming from the arena) is
   looked up as 200 or 211.
2. For each wrestler slot i (0-7):
   - `+0x172 = !IsArena()`, `CCharGravity::Init`, `SetBoardTex`;
   - **position = entry point + R(entry rot) x (offx[i], 0, offz[i] - 33)**, with
     offx = -9 9 -9 9 -12 12 0 14 and offz = 8 8 -8 -8 0 0 0 -10. That is 2.5-4.3 m into the room.
     If the result's y < -40 it is lowered by a further 10 (meaning unknown);
   - **rotation = the entry marker's rotation**, i.e. facing the doorway they just came through [L: MMI
     decode]; **corrected in re_play_rules.md §12.3: slots 0-6 are then turned to face their target**;
   - `JumpFight(char, 0)`: everyone **stands in fight state, whatever he was doing**;
   - `CCharIK::InitHosei`.
3. `AllUpdateTarget`, `InitApronWeapon`, `padstop = 30`, new sweat / blood effects, `gmStageMoveRear`
   (bike reset). Nothing plays on the entry gate's door.

**The event ops in the exit acts** (HCTP `CAttribute::SetAttr` 0x1b35c0):

| op | bytes | meaning | in the exit acts |
|---|---|---|---|
| 16 | `10 s id16` | face (s 0) / hand (s 1, 2) pose | f0: face 1126, left hand 10, right hand 210 |
| 18 | `12 r g b a t` | screen fade to (r, g, b), alpha a (0x80 = full), t ticks (PAL: t x 5/6 fields) | `12 00 00 00 80 3c`: to black in 60 ticks = **1 s = 30 act frames** |
| 192 | `c0 id` | sound effect, **skipped while `AnyNowLoad == 1`** | 0x2e at f0; 1 = footsteps; 101 = door opens; 102 = door shuts. **CMoveStage sets AnyNowLoad = 1 at the press, so all of these are silent** [C code, L heard] |
| 111 | `6f n` | `CVib::Make(char, n)`: pad rumble | 10 at the push; 12 on each running step (15909) |
| 64 | `40 m a b c d` | `'IKTE'` (`CCharIK`) settings: foot IK [L] | 15919: f0, 116, 152, 154 |

**Wrong, corrected 23 Dec:** the exit acts do have camera tracks, under bank ids with bit 14 set (re_behind_gates.md).

### 1.3 The exit acts (MOT_GAME 00004.bin; world bank 12900 + n) [C data]

Root path in gate-local units, sampled from the y0 track. The man is moved to the gate point first, so the
act's frame-0 root is where he appears: his visible start [L: the root is absolute in his frame].

| act | frames | y1 (door) | root path (x, z) | timeline (act frames) |
|---|---|---|---|---|
| **15900** | 130 | single leaf | (4.5, -13.2) f0 -> walks up to the door (5.4, -8) f17 -> turns into it -> crosses z 0 about f54 -> (0.6, 36.5) f125 | f0 SE 46 (silent). f19 push: rumble 10, SE 101. **Leaf**: 0° until f19, 6.9° f22, 32.7° f30, 55° f39, 60.7° f46, **63.6° f49**, swings back 53.9° f53, 37.8° f62, 9.7° f72, 0 f79. f78 SE 102. **Fade f68 -> black f98**. Footsteps SE 1 every ~16 f |
| **15907** | 130 | single leaf | the same as 15900 byte for byte (both tracks) | the same |
| **15902** | 130 | double leaf | (0, -12.4) f0 -> straight along x 0 -> crosses z 0 at **f35** -> (0.2, 45.5) f129 | f14 push: rumble 10, SE 101. **Leaves** (bone01 rests at 25° = closed, see 1.4; bone02 at 0): open 18° f21, 37° f29, 49° f39, 73° f49, **90° both f54**, 84-86° f58, swing shut f58-101 (bone01 overshoots 5° past shut), small bounces (±4°) settle f105-130. f99 SE 102. **Fade f68 -> black f98** |
| **15919** | 155 | none | (-0.7, **-48.7**) f0: starts 4.9 m back in the room -> walks to (-1.1, -29) f41 while **turning to look back** (root yaw about 125° away f23-53, facing forward again f71) -> crosses z 0 about f100 -> (-3.3, 29.7) f153 | footsteps; IK ops; **fade f93 -> black f123** |
| **15909** | 165 | none | (-0.2, -15) f0 -> **runs** straight along x 0 -> crosses z 0 about f8 -> (-0.2, 228.4) f163 (23 m) | rumble 12 every ~10 f (steps); **fade f103 -> black f133** |
| 15904 | 168 | none | (12.3, -25.8) -> curves left 90° -> (-36.5, 19.5) | arena gate 200 -> room 30. Fade f106 -> f136 |
| 15916 | 1 | (y0 = a door pose) | - | the double doors' rest pose: bone01 4551 (25°), bone02 0. Played at load by gates 204 / 205 (50000.txt act field) |

The scene **ends at black**. The act frames after black (f98-130, f123-155, f133-165) are never seen.

### 1.4 The door models [C files]

A gate is a 50000.txt `m` object made through the weapon / stage-model table (stage file
`1000 + id x 10`) plus `MakeCGate4`. Only four gates have a model:

| gate | room | file | name | parts (model space, units) | rest |
|---|---|---|---|---|---|
| 202 | 30 (74.25, -30, 93.49) ry 45 | 03020 | door_Training | `root`: fixed side panel x 3..14 (8 verts); `bone01` hinge (-8, 0, 0): leaf x -8..3, 25 high, 1 thick (74 verts); textures door_tr2, bou, door_tr3, door | act 0: shut |
| 203 | 32 (26, 0, 29.97) ry 0 | 03030 | door_open | `bone01` hinge (-8, 0, 0): leaf x -8..4, 24 high (40 verts); doa1, benchi02, nezi | shut |
| 204 | 30 (-74.96, -30, 106.5) ry 0 | 03040 | door_Parking | `bone01` hinge (-12.33, 0, -0.21): left leaf, modelled 25° ajar (x -12..-1.1, z 0..5.1); `bone02` hinge (12, 0, 0): right leaf x 0..12; 25 high; door_p1 | act 15916 turns bone01 by 25° = **both shut** |
| 205 | 31 (-76.06, 0, -13.94) ry -45 | 03050 | door_back | as 03040, 24 high; door01 | 15916 |

- The leaves are **separate models, not part of the room's models**.
- They are not room layers either (not `m` / `e` / `w` in 50001) and have no collision: the stage
  folders hold no 1xxxx HMD for them.
- They open about their own y axis, driven by the exit act's y1 track (`root`, `bone01`, `bone02` keys, y
  rotation only).
- Gates 201 and 206-210 have no model: they are open ways (the ramp to the arena, the road out of the
  parking lot, the street, the square).

### 1.5 Every gate's scene

| gate (room) | to | way out | act | door | scene |
|---|---|---|---|---|---|
| 201 (30) (88, 0, -4.5) ry 90 | the arena the match started in; marker 200 there (looked up as 211 if missing) | the ramp up to the arena | 15919 | none | starts 4.9 m back, looks back over his shoulder, walks out; black at f123 |
| 202 (30) upper walkway | 203 (32) | the training-room door | 15900 | 03020 single | pushes the door at f19; it swings 64° and falls shut behind him; black at f98 |
| 203 (32) | 202 (30) | back to the back entrance | 15907 | 03030 single | the same as 202 |
| 204 (30) upper walkway | 205 (31) | the parking-lot double door | 15902 | 03040 double | pushes both leaves wide (90°) at f14-54, through at f35; they swing shut and bounce; black at f98 |
| 205 (31) | 204 (30) | the double door back in | 15902 | 03050 double | the same as 204 |
| 206 (31) (74, 0, -100) ry 135 | 207 (34), or 208 (35) when the match started in 0x16 / 0x17 | the road out | 15919 | none | as 201 |
| 207 (34) (156, -1.6, 135) ry 0 | 206 (31) | | 15919 | none | as 201 |
| 208 (35) (0, 0, -225) ry 180 | 206 (31) | | 15919 | none | as 201 |
| 209 (34) (190, -1.6, 90) ry 90 | 210 (33); needs hide item 11 | the street to Times Square | 15909 | none | runs 23 m away from the view; black at f133 |
| 210 (33) (66, 0, 40) ry 90 | 209 (34) | | 15909 | none | as 209 |
| 200 / 211 (arena stages, top of the stage, (0, -12, ~288)) | 201 (30) | backstage from the arena | 15904 / 15919 | none | (arena side, not in our port) |

- No gate is a staircase or a shutter. Room 30's garage shutter is the cart gimmick, not a way out.
- **What the player sees, per gate:**
  1. The view freezes where the follow camera was.
  2. The opponent and the weapons near the door vanish. The leaver jumps to the act's start: 1.3 m back
     for a door, 4.9 m for 15919, 1.5 m for 15909.
  3. He walks into the door and pushes it open. For 15919 he first glances back.
  4. He walks out of the frozen view while the door swings shut, and the screen goes black over 1 s.
  5. The new room appears after the load with everyone standing 2.5-4.3 m inside the entry door, facing it.
  6. The normal follow camera frames them, and the pads wake 30 frames later.

### 1.6 What is not settled (HCTP)

| point | test that settles it |
|---|---|
| The camera really freezes (no hidden camera) | PCSX2 + HCTP: a save state by gate 202; frames at the press, +30, +60 |
| The leaver pops to the act's start (root absolute) | the same captures: where he stands at the press vs 2 frames later |
| Who fades back in, and when | the same run, frames after the load |
| The exit act's sounds are silent | the same run, with sound |
| The entrants face the doorway (rotation copy) | the same run, the first frame in the new room |

-------------------------------------------------------------------------------------------------------------
## 2. What our converter leaves out today

**The door leaves: never converted** [C].
- `build_props.py` / `hctp_props.py` read props from `<stage>/50101/` only.
- `build_world.doors_of` reads the `m` points as trigger places and nothing else.
- So 03020 (gate 202), 03040 (204), 03050 (205) and 03030 (203) are missing: the doorways are empty holes,
  or whatever the room shell shows behind them.
- Their motions are there already: the world bank converts 15900-15919 (`build_room.room_bank`) with every
  track. So (12900, 0, 1), (12902, 0, 1) and (12907, 0, 1) hold the leaf tracks as object tracks (`track_kind`
  'obj' for y >= 1). (12916, 0, 0) holds the double doors' rest pose: its mask covers root / bone01 / bone02,
  whose bytes read the same as a character key [L].

**Room layers** (`hctp_fake56.room_table`: 'e' always dropped; 'w' dropped in world builds, `HCTP_DROP_W=1`;
'a' + 'l(' dropped; room 30 uses the fixed `ROOM_30` table, which keeps its 'w' models):

| room | 'e' (events only) dropped | 'w' (move camera only) | other dropped |
|---|---|---|---|
| 30 | none | 2 front wall, 3 ceiling, 11, 42: **kept** (`ROOM_30`) | 41 floor shine |
| 31 | 10 event wall, 11 behind the trailer | 2 ceiling, 3 back, 4 front wall, 12 small props, 23 far cars, 41 ceiling light, 42 far lights, 43: dropped (world) | - |
| 32 | none | 1 front wall, 2 ceiling, 10 front props, 22 shadow, 40 lights, 41: dropped (world) | - |
| 33 | none | 19, 20, 26 dropped (world; 50001.txt also lists 7, 8, 12-15, 25, 27, 41, 42, which have no file) | 48 (a, l(3305)) |
| 34 | none | 40, 41 dropped (world) | - |
| 35 | none | 31-34 dropped (world) | 30 (a, l(405)) |

- **Wrong, corrected 23 Dec: the `w` pieces 30/42, 31/43 and 32/41 stand behind the doors - re_behind_gates.md.** Was: none of these matter to the door scene. HCTP draws 'w' models only while a move camera (`技カメラ`)
  runs, and the door scene has none [L: the flag test site not found]. 'e' models belong to story events,
  not to gates.
- The door scene needs only the four leaf models (+ their keys) and the gates' places.

-------------------------------------------------------------------------------------------------------------
## 3. Gate 201 and the arena

**HCTP** [C]:
- 201's destination byte is 0, which the gate ctor replaces with `CommonStartStage()` (the arena the match
  began in).
- The exit act is 15919: he walks up the ramp out of the view.
- The arena is loaded in place of the room. Everyone appears at the arena's marker 200 (or 211):
  `(0, -12, ~288)` = the top of the entrance stage, 2.5-4.3 m from it toward the ring (local -z = toward
  the ring), facing the curtain.
- The match continues there: an arena-stage gate (200 / 211, acts 15904 / 15919) leads back to room 30's
  201.

**Our port:** there is no arena in the world row (one stage: bg78 holds the backstage rooms), so
`build_world` drops 201. Three options:

1. **Leave it out** (today). 201's ramp reads as a dead end. Cheapest.
2. **A one-way exit to 2011's own arena**: the match moves from backstage to ring, as 2011's
   backstage-to-ring rule does in its own Backstage Brawl [G: that 2011 has such a path in backstage rows was
   not checked]. It needs a 2011 stage swap mid-match, which nobody has done in this port: large, unknown.
3. **A round trip inside the world**:
   - Play 15919 at 201 with the door-camera scene.
   - At black, bring everyone back in through room 30's own 201 point: as if they came in from the arena,
     HCTP's Rear for marker 201 at (88, 0, -4.5) ry 90.
   - Or show a "BACK TO THE ARENA - not in this row" prompt and do nothing.

   Low cost; it keeps the place usable without pretending.

Recommendation: 3, with the prompt text "ARENA (not in this backstage)" and no act; 2 only if the user asks.

**24 Dec: the user wants all of HCTP in, so 2 is on (row 30-30).** Nothing in the port changes the stage in a running match (THREE STAGES OF HELL stays in
one arena). The way to try [G, nothing proved]: the game's own load of a match. At the black of 15919 a second match is loaded as a rematch is, with the
same people and rule and another arena number (match_types.cpp already puts its own arena number in at a load: log "arena 78 (the match screen had 29)").
- To carry over by hand: health and limb damage, what the men hold, the clock, momentum; everything the first match counted for its result is lost.
- To look at first: does a rematch take a new arena number without the menus; which numbers hold a man's damage; the same back into the rooms through 200 / 211.
- Not as in HCTP: a loading screen in the middle (HCTP loads too, under black), the arena is 2011's own, its gate and stage top are 2011's places.
- Online: both games have to load at the same update; off there at first.

-------------------------------------------------------------------------------------------------------------
## 4. SvR2011 side: what the port has and what it can do

### 4.1 The camera

- **The view hook** `sub_82227150` (match_types.cpp): the follow camera builds the scene view
  (0x82E3CC00) from its eye `cam+304` and look direction `cam+288`. Its framed target is on the caller's
  stack (`r1 + 128 / 136`), and its kept copy is at `cam+96..104` [C].
  - Two test aids already override eye and direction there: `SVR2011_TEST_VIEW` and
    `SVR2011_TEST_CAM_FREEZE`. The door camera is the same thing driven by data [C].
  - Write eye and direction every view while the shot lasts.
  - To give the camera back, call `SnapMatchCamera()`: for 30 views it puts the eye at framed target + its
    old offset, and its own easing carries on from there (the door code already uses it). Without it the
    follow camera pans across from the shot's place.
  - Also write the kept copy (+96 / +104) so the camera's smoothing does not drag [C, from SnapMatchCamera's
    comment].
- **Field of view.** Two ways:
  - (a) **Scale the built view's x and y columns** by k = tan(fov_game / 2) / tan(fov_shot / 2), as the free
    camera's zoom does (free_cam.cpp:129). Proven offline; it does not touch the projection [C].
  - (b) Write the camera's fov (`cam+80`, degrees, set from `+240` zoom by `sub_8239C5C0`). That is known for
    the event / entrance camera; whether the follow camera is the same class is not [G].

  Use (a).
- **Online.** free_cam.h warns that 2011 places the referee from the built view, so view changes must be
  the same on both machines. The backstage has no referee. The door shot is computed from shared data and
  the world-update count, so it is the same on both [L]. The free camera itself stays offline-only.
- **2011's own scripted cameras.** The stock GMGB banks carry camera tracks for their hot-spot grapples:
  78GM 12001-12008 y50 / 51, 78PK 12300-12306 x1 y50 / 51, 78GL, 78HW, 78IS, 78PL, 78RL (`s11gm.py`) [C data].
  So 2011 plays a camera from a motion bank when a T33 pair act runs (the cinematic environment moves) [L].
  - Whether an act started with `JumpAct` on one fighter plays its y50 camera is unknown [G].
  - HCTP's exit acts have no camera track to convert anyway.
  - The converter can write one: `hctp2ymks` turns y >= 50 tracks into 2011's 29-byte camera keys, with fov.
  - Test: copy a stock y50 track (78GM 12001) onto 12900 y50, JumpAct 12900, then look.

  The hook-driven shot (above) does not depend on this answer; prefer it.
- **Replays / free camera / cutscenes.** Replays re-run the match and rebuild the same view through the
  hook, so a door shot replays as long as it is decided from the match state, not the wall clock.
  `cutscene_mods.cpp` plays whole EVT scenes, which is too heavy for a door.

### 4.2 HUD, input and AI during the shot

- **HUD.** `UiHidden()` (F7) hides the game's 2D sprites in the native renderer
  (native_renderer.cpp:5979) and the port's overlays (fps_overlay etc.).
  - Add `|| DoorSceneActive()` there and in `DoorPromptOverlay` (the prompt is already cleared while
    `g_going` runs) [C sites].
  - Other renderers (Android / Switch builds) need the same check where they test `UiHidden` [L].
- **Input.** HCTP stops all pads (`padstop`).
  - `FreeCamPad` zeroes local pads at `XamInputGetState`. That is not usable online: it is per machine.
  - Instead, in `HctpBeforeFrame` (before the game's update, already used for the held door placements),
    clear every fighter's input words `FighterInput(f) + 48 / 52 / 56` (held, pressed, stick) while the scene
    runs and for 30 updates after it, as HCTP's `padstop = 30`. This is the same on both machines [L: that
    the game reads only these words after the hook; to test].
- **AI.** The CPU drives the same input object [G]. A fighter in a scripted act ignores input until it ends.
  For the others, the door code already re-plays act 0 and holds the body (`PlaceBody`) every update.
  - Add: re-`JumpAct(0)` whenever such a fighter's motion is neither 0 nor 20.
  - Add: veto hits involving any fighter while the scene runs, in the two hit-broker hooks that already veto
    fence hits (`sub_82238F28`, `sub_8222F678`).
- **Hiding the others** (HCTP does) has no known 2011 switch.
  - Parking them under the floor (as the weapons, `PlaceBody` each update) is possible, but untested for
    fighters [G].
  - The design keeps them standing out of the shot instead (the shot looks at the door, away from the room).

### 4.3 Animating a door leaf

- **A T23 gimmick object** in the world package, like every other prop (the cart, the shutters, the
  lockers) [C: this path works].
  - Model: `build_props` converting the yobj **with its node rig** (root, bone01, bone02). These models play
    keys; the "STILL" no-rig rule is for models that never do.
  - Rest pose: the T23 record's word 5 idle key (`hctp_gimmick.build`: `idle`).
  - Opening: `PlayRec(rec, key)` (`sub_824B91C0`, hctp_room.cpp:529).
- **Keys.** An object track at y1 of the exit act may or may not play through `PlayRec(rec, 129xx, 0, 1)`
  [G]. The room-30 crate needed its own y0 copy (12559). Copy the leaf tracks to y0 keys with
  `bank_rekey.copy_track`:

  | key | source | for |
  |---|---|---|
  | 12920 | (12900, 0, 1) = 15900 y1 | 03020 |
  | 12927 | (12907, 0, 1) = 15907 y1 | 03030 |
  | 12922 | (12902, 0, 1) = 15902 y1 | 03040 / 03050 |
  | 12936 | (12916, 0, 0) = 15916, 1 frame | the double doors' rest |
  | 12937 | frame 0 of 15900 y1 (all zero) | the single doors' rest |

  Check that 12920-12939 are free in the world bank first [G].
- **A stage model with a motion** ('m(n)' layer in bg78) is the other way. 2011's stage motion layers are
  light / water layers with no rig control from our code. Not recommended.
- **Collision:** none. HCTP's doors have none. Whether the room's own collision closes the doorway (the act
  would then walk into a wall) is not known [G]. Test: log the leaver's position every update through 202 /
  204 and compare with the act's root path.

-------------------------------------------------------------------------------------------------------------
## 5. Design for the port

### 5.1 Data the converter adds (`build_world.py`, `build_props.py`, `hctp.txt`)

1. **Door leaves as props.**
   - For each gate with a model (202, 203, 204, 205 in a room of the build): convert `<stage>/0<1000+10 id>.yobj`
     with nodes (`build_props`' prop path, textures `p<k>` prefixed).
   - Place it at the gate point with the gate's ry: the same x' = -x + dx, z' = -z + dz turn and yaw rule
     as the other props.
   - One T23 record, word 5 = its rest key (12936 double, 12937 single).
   - In hctp.txt:
     `prop door<id> <3020|3030|3040|3050> door 0 <x> <y> <z> <ry> recs=<rec> tris=` and
     `key 12920 130` etc.
2. **Leaf keys** 12920 / 12922 / 12927 / 12936 / 12937 by `copy_track` from the world bank (4.3).
3. **The door line gains three fields** (older games ignore the tail: they read up to `way in`):
   `door <id> <to> <x> <y> <z> <exit act> <way out> <8 spots> <way in> <leaf prop|-> <leaf key|0> <fade at> <fade frames> <black at>`.

   Values from the act's op 18, in act frames:

   | exit act | leaf | fade at | fade frames | black at |
   |---|---|---|---|---|
   | 12900 | door202 12920 | 68 | 30 | 98 |
   | 12907 | door203 12927 | 68 | 30 | 98 |
   | 12902 | door204 / door205 12922 | 68 | 30 | 98 |
   | 12919 | - | 93 | 30 | 123 |
   | 12909 | - | 103 | 30 | 133 |
4. **The shot**, one or more lines per door: `doorcam <id> <from frame> <eye x y z> <target x y z | @0> <fov deg>`.
   - `@0` = look at the leaver's chest (his root - 12 in y), for a panning shot.
   - The converter writes the eye in world units from a gate-local recipe, then pulls it toward the target
     until the segment target -> eye clears the room's collision triangles. It has them: HMD 1003 / 1004
     per room, as `world_stage` places them.
   - Recipes [G: framing to be checked by screenshots]:

   | act | eye (gate-local: x right, y up negative, z out) | target | fov |
   |---|---|---|---|
   | doors 15900 / 15907 | (-16, -20, -40) | the doorway (0, -12, 0) | 50 |
   | doors 15902 | (14, -20, -40) | (0, -12, 0) | 55 |
   | open ways 15919 | (18, -18, -8): beside the way out | @0 (follows him as he walks up, glances back and passes) | 55 |
   | run 15909 | (-12, -16, -22): behind him | @0 until f60, then held | 50 |

5. **201** (section 3): a `door 201 0 ...` line with `to = 0` = "no room here". The game shows "ARENA (not in
   this backstage)" and plays nothing.

### 5.2 In the game, step by step

Counted in **world updates U** from the trigger, never the wall clock. An act frame lasts R updates.
- R = 2 if the world runs at 60 updates a second and the motion data at 30 [L].
- The door code today compares updates with the act's frame count (`n = Frames(act)`): if R = 2, it goes
  through halfway into the act. The log line "through after U of the act's n frames" vs what the screen
  shows settles R (test T1).

Below, Fn = act frame n = U = n x R.

**U 0 (trigger)**: a player's Y in the gate box, or a CPU walking into it 30 updates. The same rule on both
machines online (every wrestler counts as a player there).
1. Store `g_going = {door, who, U = 0}`; `DoorSceneActive()` is true.
2. **Leaver:** `JumpAct(exit act)`, then held at the gate point facing `way out` (as now). Hits on or by
   anyone are vetoed from now until U = black + 1.
3. **Others:** `JumpAct(0)`; their place is stored. Each update: held there, inputs cleared, and
   `JumpAct(0)` again if their motion is neither 0 nor 20. Their held weapons stay in their hands; HCTP hides
   them, but 2011 has no hide.
4. **Leaf:** `PlayRec(leaf rec, leaf key)`. The track starts at its own frame 0 together with the act.
5. **Camera:** the door shot from its first `doorcam` line. HUD and prompt are hidden.

**F0 -> F(fade at)**: the act plays; the leaf opens on its own track.
- Singles: push at F19, open 64° F49, shut F79.
- Doubles: push at F14, open 90° F54, shut F101.
- The camera follows the `doorcam` lines (cuts at their frames).
- Optionally, sounds: HCTP's are silent. A 2011 door SE through op 193, if one is found, could be added.

**F(fade at) -> F(black)**: the overlay fades to black, linearly, 30 act frames
(`g_fade = (U - fade_at x R) / (30 x R)`).

**F(black) + 1 update**: `GoThrough`.
1. Park the room's weapons.
2. Every fighter: `JumpAct(0)` (HCTP: `JumpFight`), placed at the other gate's spot i, facing `way in`.
   The port faces into the room; HCTP faced the doorway.
3. `SwitchRoom`.
4. Both rooms' leaves back to their rest key: `PlayRec(rest)`. The new room's door may still be mid-swing
   from an earlier trip.
5. The door shot is released, then `SnapMatchCamera()`.
6. Fade back in over 20 updates (as now).
7. Inputs stay cleared for 30 more updates (HCTP `padstop = 30`), and the hit veto ends.
8. `g_door_cd = 90` (as now). HCTP's own lock is 300 frames per gate after arrival: use
   `g_door_cd = 300 x R / 2`, or keep 90 for play.

### 5.3 Situations

- **Someone attacks the one leaving.** At the trigger all others are put in act 0 and held, and every hit
  is vetoed until black. The scene cannot be broken, as in HCTP: there the others are frozen and hidden.
  - A move already landing on that update is cancelled by `JumpAct(0)` [L].
  - The trigger needs the leaver on his feet (motion 0 / 20 / walk / run), so a grabbed or stunned man
    cannot leave. HCTP needed him walking.
- **The opponent is lying.** HCTP stands him up in the new room (`JumpFight`); the port does too
  (`JumpAct(0)` at the switch).
  - Fairer option: remember who was down (motion in 443-478) and put him down again in the new room on his
    spot (`JumpAct(443)`) [G].
- **3 or 4 wrestlers.** Everyone but the leaver is held where he stood. At the switch, fighter i goes to
  HCTP spot i (slots 0-7: left / right pairs at 2.5 m, then 4.1 m, ...).
  - The leaver is not put first: as HCTP, by slot.
  - Tag partners and outsiders are the same.
- **CPU leaves.** The same scene; the shot follows the CPU. With two CPUs, nobody watches the prompt.
  HCTP's CPU used the gate button through its AI; ours walks into it.
- **Online (lockstep).** The trigger reads only synced inputs and positions. Everything is counted in world
  updates, the shot / fade / leaf come from hctp.txt values that both machines have, inputs are cleared in
  the game's state, and the hit veto is the same on both. Local only: the prompt text and the overlay's
  drawing.
  - Test (T6): `svrtest lan`, a door at 300, positions + the room logged on both sides at 600 / 1200.
  - The existing door test showed the placements stay in step with the 10-update hold.
- **A door used during another's scene.** It cannot happen: `g_going` blocks new triggers until the switch,
  as now.

### 5.4 Tests that settle the open points (one game, the main checkout's svrtest, slot 2)

| # | point | test |
|---|---|---|
| T1 | R (updates per act frame); the scene ends at black, not halfway | `ROOF=door` through 202 with `SVR2011_TEST_HCTP_LOG=1`: the log's U at the switch vs 98; shots every 10 updates |
| T2 | the leaf plays on a T23 with its rig; y1 vs a copied y0 key | build with door202, `PlayRec(12900, 0, 1)` then 12920; shots at F30 / F50 / F80 |
| T3 | room collision at the doorway | T1's run, the leaver's position per update vs the act's root path |
| T4 | the view override + view-scale fov hold, no pan on release | T1 with `doorcam`; shots at F0, F40, the first new-room frame + 5 |
| T5 | inputs / AI held, no hits | CPU vs CPU (`ROOF=tour` off, walk-in), 3 runs; the others' motion ids logged during the scene |
| T6 | lockstep | `svrtest lan`, as 5.3 |
| T7 | a JumpAct'd act plays a y50 camera | 4.1's 78GM 12001 copy test |
| H1-H5 | the HCTP-side facts in 1.6 | PCSX2 captures (not this port's test kit) |
