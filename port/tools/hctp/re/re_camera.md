# HCTP's in-match camera in the backstage rooms 30-36, and the limits to give ours (18 Dec)

What this note covers: what HCTP (PAL SLES_520.36) does with its match camera in rooms 30-36, so that our camera
keeps out of view what HCTP never shows.

Marks: [C] read in code (all.dis / `eedis.py`) or disc data; [L] likely; [G] guess. No game was run and nothing was
built. Scratch scripts are in `E:\SvR2011 Work\hctp\cam`:
* `rooms.py` / `rooms.txt`: each room model's box, its 50001 flags and comment, and the collision box;
* `lim.py`: the limit numbers below;
* `b78.py`: stock bg78 models with their flags.

Coordinates:
* **HCTP**: room-local, y up is negative.
* **Ours**: after `build_room.py`, which turns the room a half turn and moves it by the ROOMS offset (dx, dz) [C]:
  `x' = dx - x`, `y' = y`, `z' = dz - z`.

  | room | dx | dz |
  |---|---|---|
  | 30 | 180.0 | -440.0 |
  | 31 | 140.0 | -437.7 |
  | 32 | 103.5 | -388.0 |
  | 33 | 86.5 | -308.0 |
  | 34 | 205.0 | -334.0 |
  | 35 | 235.0 | -490.0 |
  | 36 | 235.0 | -469.0 |

  The world builds (`build_world.py`, hctpfountain) place rooms by their own transform. The converter must write the
  cam lines from whatever transform it used (§5).

---------------------------------------------------------------------------------------------------
## 1. The camera class and the per-room data

### 1.1 Which camera
* `MakeCamGame` makes the in-match camera:
  * `CCamGame20` (a turning camera) only when the stage has entry 50004. No room 30-36 has one [C code + data].
  * `CCamGame5` in the arena [C].
  * **`CCamGame3` in every backstage room** [C].
* `CCamGame3::Action` reads no stage data except a ladder test (`LadderUp`, g_pStage+…). It reads no collision, box,
  plane or distance table [C: the only g_pStage read in it is at 0x205144].
* **HCTP has no eye box, no target box, no distance limits and no camera collision, in any room** [C].

### 1.2 What keeps the backsides out of view: a fixed heading plus hidden layers
1. **The heading is fixed** [C, `Init` / `InitChar` / `Action`]:
   * the base view direction is `camera_zd` = (0, 0, 1): it looks along HCTP +z;
   * the eye stays on the -z side of the wrestlers;
   * pitch is fixed;
   * yaw moves at most ±9.2 deg off +z (§2.3).
   In our coordinates **the eye is on the +z side, looking toward -z**, in every room. `svr08_stage.py` says 2011's
   own parking-lot camera does the same [C doc].
2. **Per-room layers drawn only by move cameras** [C code + data]:
   * 50001 flag `w`: the camera-side ("front") wall, the ceiling, the objects in front, and the backdrops behind or
     beside the camera.
   * The legend in 50001.txt reads: `w ゲーム中は技カメラのみ表示` (in play, shown only by the move camera).
   * The parser (0x2201F4) and `CStage::DrawOneModel` (0x2221A0) do this [C]:

     | letter | stored | effect when drawn |
     |---|---|---|
     | `w` | +0x1D8 = 2 | skipped while GamePart == 1 and `GameVariables::wazacamera` == 0 |
     | `e` | +0x1D8 = 1 | skipped while GamePart is 1 or 5 |
     | `g` | +0x1D8 = 8 | drawn only in GamePart 1 |
     | `h` | +0x1D8 = 4 | drawn only when `heavy` is set |
     | `n` | +0x1D9 \|= 0x20 | near clip |
     | `z` | +0x1D9 \|= 0x10 | no z-write |
     | `k` | +0x1D9 \|= 8 | |
     | `s` | +0x1D9 \|= 4 | |
     | `a` | +0x1D9 \|= 2 | |
     | `r` | +0x1D9 \|= 0x40 | also drawn mirrored across the YZ plane |
     | `y` | +0x1D9 \|= 0x80 | also drawn turned 180 deg about Y |
     | `m(n)` | +0x1D6 | |
     | `l(n)` | +0x1D4 | |

   * GamePart 1 is the match: `MakeGameStart` sets it [C]. Story events set 6.
   * `CCamGame3` / 5 / 20 set wazacamera = 0 every frame. `CCamMot` (move cameras) and `CFixCamera` (fixed cameras)
     set it to 1 [C].
3. **Correction to re_hctp_rules.md §8.3:** GamePart 1 *is* the match, so the 50005 fixed cameras are live in normal
   backstage matches (§3.2).
4. **2011 has the same letter.** Stock bg78's 50001 puts `w` on exactly one wall per room plus the ceiling and the
   things on it [C data, b78.py]:
   * park_wall02 (z -325.4..-319.1) and park_lig10;
   * gm_room02 + gm_GM_Door + gm_ten01 + gm_light01 + gm_sprink;
   * lock_pc_waku / Door / top / pic;
   * lock_riv_waku / top / Door.

   So 2011 very likely keeps HCTP's meaning (hide in normal play) [L]. Our converter passes HCTP's `w` lines into
   bg78's 50001 (`world_stage.py`, `svr08_stage.build_flags`) [C]. `build_world.py` drops the `w` models altogether
   (HCTP_DROP_W) [C]. Not checked: that 2011's draw really skips `w` in a backstage match [G]. One test shot settles
   it (§5.3).

### 1.3 Projection [C unless marked]
* **CCamGame3:** `SD4ViewScreenMatrix(view_screen, 1536)`, which calls `sceVu0ViewScreenMatrix` with:
  * scrz 1536;
  * ax = screen width / 640;
  * ay = 0.9 × 1.13 = 1.017;
  * centre (2048, 2080);
  * near 1, far 8192.

  The horizontal field of view is about 2 × atan(320 / 1536) = **23.5 deg** [L: the 640 width]. The vertical is
  16-19 deg [L: 448 or 512 lines]. That is narrower than 2011's game camera (re_doors / doorcam measured about 23 deg
  vertical [L]).
* **CFixCamera:** starts at scrz 665.6 (about 51 deg horizontal) and zooms (§3.2).
* **CCamera defaults** (ctor): near 1, far 30000.
* **All rooms share these values.** There is no per-room field of view.

### 1.4 Per-room numbers (HCTP; ours in brackets)

**Collision box** (`00999.hmd`, the walkable/fight area) [C data]:

| room | x | z | ours x | ours z |
|---|---|---|---|---|
| 30 | -95.6..92.6 | -28.0..104.9 | 87.4..275.6 | -544.9..-412.0 |
| 31 | -86.6..116.7 | -112.2..56.7 | 23.3..226.6 | -494.4..-325.5 |
| 32 | -88.4..44.8 | -25.0..68.9 | 58.7..191.9 | -456.9..-363.0 |
| 33 | -202.3..125.3 | 6.9..279.4 | -38.8..288.8 | -587.4..-314.9 |
| 34 | -80.0..240.0 | -8.0..160.0 | -35.0..285.0 | -494.0..-326.0 |
| 35 | -247.9..247.9 | -232.0..98.8 | -12.9..482.9 | -588.8..-258.0 |
| 36 | -240.0..240.0 | -232.0..120.0 | -5.0..475.0 | -589.0..-237.0 |

**What is drawn in play on the camera side** (HCTP -z, our +z). These are the edges HCTP relies on; the shell is from
rooms.txt [C data]:

| room | camera-side edge | edge in ours | walls / shell top |
|---|---|---|---|
| 30 | black cover (4) z -150 | z -290 | -105 |
| 31 | black cover (5) z -270 | z -167.7 | -120 (cover -162) |
| 32 | body (0) z -130 | z -258 | front wall and ceiling -50, body -97 |
| 33 | road01 z -180 | z -128 | open (buildings -398) |
| 34 | ground z -420 | z +86 | open |
| 35 / 36 | ground_c / road_a z -336, then road_b on to -986 with no backdrop in play (bg_f hidden) | z -154 | open (backdrops -209..-412) |

Room 32 lists a cover model 3, but there is no 00003.yobj.

**The 50005 fixed-camera areas** (§3.2) [C data]. Each line is: area centre, radius r, then 2-3 eye points. The
format is `%f %f %f %f  %f %f %f  %f %f %f  %f %f %f` (0x465C30). Japanese comments are translated.

* **Room 30:**
  * front of the cage: (43, 0, -3) r 25; eyes (-37, -23, -72), (86, -15, 13)
  * centre: (-27, 0, 20) r 30; eyes (42, -83, 24), (-100, -70, -40)
  * machine left: (-20, -31, 85) r 20; eyes (-91, -52, 66), (-20, -36, 37)
  * machine right: (30, -31, 85) r 20; eyes (67, -40, 85), (2, -28, 26)
  * under the net: (50, -31, 40) r 15; eyes (1, -76, 18), (83, -52, 77)
* **Room 31:**
  * in front of the generator: (45, 0, 38.4) r 25; eyes (8.8, -30, -2.8), (80, -40, -80)
  * beside the trailer: (105, -34, 4.5) r 25; eyes (40, -20, -22.6), (41, -55, -19.3)
  * in front of the trailer: (105, -34, -39.8) r 25; eyes (11, -60, -60), (60, -25, -97)
  * middle of the lot: (-15, 0, -28) r 40; eyes (61, -50, -61), (-62, -50, -131)
* **Room 32:**
  * in front of the wall: (-40, 0, 50) r 15; eyes (-10.7, -46, -62), (-62, -46, -32)
  * in front of the back: (-42, 0, 8.4) r 20; eyes (13.5, -12, 13.8), (-87, -15, 16)
* **Room 35:**
  * centre 1: (0, 0, -126) r 37; eyes (-50, -5, -200), (70, -10, -200), (102, -12, -106)
  * centre 2: (0, 0, -61) r 25; eyes (-102, -60, -106), (102, -60, -106), (0, -60, -200)
  * upper left: (-86, 0, 16) r 37; eyes (-102, -35, -106), (-200, -45, -30)
  * upper right: (86, 0, 16) r 37; eyes (160, -35, -70), (200, -45, 0)
* **Rooms 33, 34 and 36** have no 50005.
* **Room 33's 50003** holds light zones (street lamps), not cameras [C data].

**Fountain rooms versus the street** [C data]:
* **35 against 36:** the same models, except:
  * 36 has no water (30), no tower (40 tou) and no bus (36);
  * 36 has fence_a (40);
  * 36's collision reaches z 120 (35: 98.8) and |x| 240 (35: 247.9);
  * **36 has no fixed cameras.**
* **Both fountain rooms are mirrored:** most models carry `r`, so the -x half is drawn again at +x. The converter must
  have emitted the mirror copies, or half the square is missing [L: not checked here].
* **The street (33) is the odd one:** its `w` layers are not on the camera side but at HCTP +x: bil_02 / bil_03 /
  ubil_02, x 386..1494, the right-hand buildings. Its left (bil_04, people01, x < -350) and far side (bil_00 / 01,
  z 177..578) are always drawn. With the right side hidden, the street ends in black beyond road01's x 360 [C data].
* **Room 34:** its only `w` layer is the skyline bill01 (x -1682..1355, z -590..743). In play there is no sky, only
  the background colour (re_effects §7.1).

---------------------------------------------------------------------------------------------------
## 2. The rule each frame (`CCamGame3::Action` 0x204F30, `InitChar` 0x204920)

### 2.1 What it frames [C]
* **Who:** every wrestler that `IsReflected` passes (in the match, drawn). Each counts the same: **no weighting toward
  the player**.
* **Which points:** per wrestler, three bone points: object +0x50 → +0x30, plus +0x80 and +0x90 (head and body
  bones [L]).
  * With rule byte 0x13 set, a point 2 lower; a wrestler on a ladder (`LadderUp`) adds the ladder's point [C].
  * `GimmickCamera` (0x242620) adds a point in stage 0x1F (31, the parking lot) only: while the forklift (gimmick
    type 0x51) has state +0x624 == 2, its position + RotY(yaw)·(0, 0, -3), y 0 [C].
* **One wrestler alone:** his screen box counts 3× as wide and 4/3 as tall, so he is not framed tight [C].

### 2.2 How the eye moves (start and framing) [C]
**Corrected 24 Dec (read again in the disassembly; sym-camera read SYM's camera of the same name on its own and has the same steps):**
* **It looks 22.5 deg down in play, always.** Both ways through `InitChar` set the wanted heading from @9057; 11.25 (@9056) is only where the
  non-hardcore start begins, and it is eased away. With a ladder rule 26.25.
* **Points:** the head (bone 4) and both feet (bones 16 and 20), not the body.
* **Step:** s starts at 0.64 and is **halved before every pass** (x 0.8 once under 0.01), so 8 passes add up to about 0.64, not to 2.7.
* **Picture: 512 x 512 lines** (corrected again 24 Dec): `GameRender::Init` 0x1fed40 (called by `GameStartSequence::LoopEndAct` 0x1fd738, right before
  `MakeGameMain`) sets the display to 512 x 512 and the flicker filter on; 640 x 256 is the start-up's and the menus' (0x1002e8, 0x1a934c). With it
  `SD4ViewScreenMatrix` 0x2035c0 scales x by 512 / 640 and y by 0.9 x 1.13 = 1.017, axis 32 lines under the middle. The angle seen is the same as
  with 640 x 256; the limits in the table below are such dots and lines, so heights 180 / 210 / 270 are of 512, widths 300 / 400 / 440 of 512.
* **Eye:** follows its place by 0.1 (x), 0.125 (y) and 0.125 (z) an update, there at once within 0.12. It sets off only when it is far enough away.
* Run offline (men 17 tall): two men 10 apart: 92 from them; 40: 120; 120: 343. One behind the other, 40 apart: 177. One man: 122. Two men lying: 53.
  2011's lens is narrower: 17 degrees high [C: sub_822F2A38 writes it to the view's object +80 after every backstage view], so 1.096 of
  that gives the same size. (Up to build 48 it was taken for 23 degrees, measured in a picture: 0.805, the men 1.36 times too big.)
  The area cameras count the men in the match's dots too: across 0.8 of the projection, up and down 2 x 1.017 (0x2088a8, 0x208938). (Build 47 still counts with 640 x 256: 59, 151, 430, 91, 76, 67.)
* **Room 30's low railing** (model 18 "saku", z -33, 8 to 13 high) has no `w`: HCTP draws it in play too, so men lying behind it are seen through it.

* **Start (`InitChar`):**
  * target = the mean of the wrestlers' +0xE0 positions;
  * eye = target + (0, -20, -70) when all of these hold: fewer than 4 wrestlers, and rule bytes 0x11, 0x12, 0x18,
    0x14, 0x13, 0x0E and 0x06 all clear;
  * otherwise eye = target + (0, -40, -70);
  * pitch `RotX` -11.25 deg (@9056) in the first case, -22.5 deg (@9057) otherwise.
    Backstage hardcore types always take the second case (byte 0x11 = 1): re_play_rules.md §12.6.

  What those rule bytes are is not checked [G: match kinds such as ladder (0x13) and handicap].
* **Framing:** all points are projected with the current view (`RotTransPersN`). The screen box (units 1/16 px) moves
  a camera-local offset (x pan, y rise, z dolly), with step s:

  | test | move |
  |---|---|
  | centre x > 0x80B1 | pan x + 3s |
  | centre x < 0x8090 | pan x − 3s |
  | centre y outside (0x80A ± 1) × 16 | rise ± 2s |
  | width > 0x1B80 (440 px) or height > 4320 (270 px) | dolly back 3s |
  | width < 0x12C0 (300 px) and height < 2880 (180 px) | dolly in 2s |
  | width < 0x1900 (400 px) and height < 3360 (210 px) | dolly in s |

* **Passes:** 8 a frame; 4 in the arena with 6+ wrestlers; **20 while +0x150 < 2** (the first frames, a snap). s
  starts at 0.64 (@9495) and shrinks ×0.8 a pass (×0.5 below 0.01).
* **Bounds:** there is **no bound on the offset** except this fit. Distance follows the spacing: two men s apart need
  about d ≈ (s + 12) × 3.5 … (s + 12) × 5.1 (L, from scrz 1536 and the 300-440 px band):

  | spacing s | distance d |
  |---|---|
  | 20 | 112-164 |
  | 60 | 251-369 |
  | 150 | 565-830 |

* **Height:** set only by the pitch and the rise. **No floor and no ceiling** [C].

### 2.3 Heading and smoothing [C]
* **Yaw:**
  * the wrestlers' x (their `*(f+0xF0)` x, a body point [L]) is summed, halving as it goes (about the mean), and
    clamped to ±100;
  * multiplied by 0.0016 rad (@9493): **at most ±9.2 deg** off +z;
  * used only while one of them has +0x172 set (the human wrestler [L]); otherwise the plain +z heading.
* **Direction:** eased toward the target direction by 0.03 a frame (`objVector::Linear`, @9494).
* **Eye offset:** follows at 0.12 a frame (@9497) [L].
* **Ladder:** while someone is up a ladder (rule byte 0x13 + `LadderUp`), pitch -26.3 deg (@9492).

### 2.4 Walls, sides, fixed angles
* **Walls:** nothing. No push-in, no slide, no cut [C]. The eye often stands outside the room shell, behind the
  hidden front wall. In the training room (walls 50 high) it is above the hidden ceiling; with the bands in §2.2 the
  eye is 40-80 up [L].
  * `n` near-clips the shell models.
  * The "黒画面隠し" (black-screen cover) models (30: 4, 31: 5, 32: 3) close the void behind the open front [L from
    the name and boxes].
* **No side switches and no turning camera** [C: no 50004].
* **Fixed angles only in the 50005 areas,** during move cameras (§3.2).

---------------------------------------------------------------------------------------------------
## 3. Special cameras

### 3.1 Move cameras (`CCamMot`, 0x203970 / `Action` 0x203E40) [C]
(Backstage: re_play_rules.md 15.5 - no move plays its own camera there; its flag only starts the area camera below. The flag is cleared at each change of
act, `ExAction` 0x1bfc68, and set again if the new act has a camera, channel 50. 2011's acts have them on the same track: 990 of 4998.)
* **When they start:** `MakeRopeAct` (act start) calls `MakeCam` when all of these hold:
  * `IsWazaCameraOK`:
    * the save option +0x45519 (move camera on) is set;
    * not GamePart 6;
    * rule bytes 0x0E and 0x06 clear;
    * fewer than 6 wrestlers, or rule byte 0x29 set;
    * no other wrestler in tag-wait, chain-box wait or CPU-active states;
  * the act has key data on channel 1.
* **Which camera:** `MakeCam` collects the act's camera channels 0x32..0x38 (50-56) from `g_pKey` and starts one at
  random. Two exceptions:
  * gate acts 15900-15919 and act 1674 always get one (the door shots);
  * acts 0x15FF / 0x1600 (5631 / 5632, `NotRingOkMoves`) only get the +0x18E bit, no camera.
* **Extra channels:** 0x3C (60) is always played when present; 0x46 (70) when save byte +0x45519 == 1.
* **What they show:** they are motion-authored, relative to the wrestler, and set wazacamera = 1, so the `w` layers
  are drawn. **This is where the skyline bill01, the front walls, the ceilings, room 33's right-hand buildings and the
  fountain square's front backdrops appear: only in grapple, finisher and door shots.**
* **Others:**
  * `MakeCamEff` (camera effects from the key data);
  * `CCamaraYurasu` (shake);
  * `MakeFallCamera` (called by the referee, `CRef::Miteru` / `Fall`: arena) [C callers].

### 3.2 Fixed area cameras (`CFixCamera`, 50005) [C]
* **Setup:** `CStage` reads 50005 only in GamePart 1 and makes one `CFixCamera` per line (type 0).
* **When one fires (`IsInChar`):** a wrestler meets all of these:
  * he is at tick 4 of an act (+0xB0 == 4);
  * his +0x18E bit 0 is set (`MakeCam` sets it when the act has move-camera channels, at 3-in-4 odds unless
    +0x240 / +0x172 [L]);
  * he is inside the area sphere.

  The camera then follows him and his sync partners.
* **What it does:**
  * picks one of the line's eye points at random, never the same as last time;
  * the eye is fixed;
  * it aims at the wrestlers' sphere;
  * the zoom starts at scrz 665.6. It zooms out 1.5 % a frame above 245 px and in 0.9 % a frame below 230 px;
  * wazacamera = 1, so the `w` layers are drawn.
* **Our port has none of this** [C: no 50005 use in the core].

### 3.3 Climbing, roof, helicopter, forklift
* **Climbing / cage / roof / truck tops:** no camera of their own. CCamGame3 frames the bones wherever they are, so
  height only moves the framing [C].
* **Ladder:** pitch -26.3 deg (§2.3) [C].
* **Forklift (room 31):** the extra framing point of §2.1 [C].
* **Helicopter ride (`GmHeli`):** calls no camera function [C: no caller in the camera list]. Its shots come from its
  acts' own move-camera channels, if any [L].
* **Arena only:** `MakeFixCameraDive` (4 fixed dive cameras, ±31.3) and `CCamGame5` [C].

### 3.4 Which of these 2011 already covers
* **Grapple and finisher shots:** 2011's own moves bring 2011's own move cameras. The converted HCTP acts carry no
  HCTP camera channels [L].
* **Door shots:** our `doorcam` lines (sibling note hctp-doorcam) [C].
* **Not covered:**
  * the 50005 fixed area cameras;
  * the forklift framing point;
  * the ladder pitch;
  * the `w`-layer switching. It works only if 2011 honours `w` the same way (§1.2.4) [G until tested].

---------------------------------------------------------------------------------------------------
## 4. Which side each room is meant to be seen from, and the surfaces that have no back

**Every room is a stage set seen from HCTP -z (our +z), from the ground to about 100 up** [C heading; L "no back"].
The PS2 drew every face from both sides (HCTP_BACKSTAGE.md). In 2011 solid shell walls stay back-face culled, so from
outside they vanish and the room's inside shows (HCTP_BACKSTAGE.md, "PS2 culling").

Things to keep out of view, per room. "Hidden" means `w`, never seen in play in HCTP.

* **30 Back Entrance** (body 1: x -120..240, z -121..150, walls to y -105.7):
  * Hidden: front wall 2 (z -122..-80), ceiling 3 (y -105..-98), front clutter 11 (z -89..-56), back props 42 "oku"
    (z 94..153).
  * No back: the body's side walls x -120 / 240 and back wall z 150 (inside faces only); the black cover 4 (x
    -120..165, z -150..90, y to -133).
  * Keep out: eye above y -105 (wall tops, no top faces); eye beyond z -150 (the cover's front edge: void); yaw past
    about ±25 deg (the side walls from outside).
* **31 Parking Lot** (body 1: x -181..473, z -215..330, top -121; cover 5: x -90..270, z -270..60, y to -162):
  * Hidden: ceiling 2; the far part 3 "oku" (x 270..510); front wall 4 (z -215..-188); far cars 23; far lights 42;
    props 12 (x 196..510); left back 43 (x -139..-62).
  * Events only (dropped): 10, 11.
  * Keep out: looking past HCTP x 270 (the far part is a move-camera set); eye above -120; eye beyond z -270.
* **32 Training Room** (body 0: x -120..100, z -130..90, top -97):
  * Hidden: front wall 1 (z -90..-70), ceiling 2 (y -51..-50), front objects 10 with shadows 22, lights 40, back piece
    41 (x 10..50, z 30..70).
  * Keep out: eye above about -92; eye beyond z -130 (the body's front edge; the cover 3 has no model); yaw past about
    ±25 deg.
  * Walls are 50 high, so a high eye sees their tops [L].
* **33 Times Square** (road01: x -660..360, z -180..1200):
  * Hidden: the right-hand buildings bil_02 / bil_03 / ubil_02 (HCTP x > 386).
  * Always drawn: the far buildings bil_00 / 01 (z 177..578, facing -z), bil_04 and people01 on the left (x < -350).
  * No back: the far buildings' backs and the road's ends (x 360, z -180).
  * Keep out: views toward HCTP +x (our -x) past the road's end; eye behind z -180.
* **34 Outside the Arena** (ground: x -540..780, z -420..635):
  * Hidden: only the skyline bill01 / bill01_windowlt (all round).
  * Seen: the town madi01-06 (z 343..657), station eki (x -302..0, z 95..305), walls, fences, track.
  * Keep out: any view toward HCTP -z (no backdrop at all on the camera side: ground, then black); the town's backs.
* **35 / 36 Fountain Square** (ground and roads mirrored by `r`: x -280..280; collision z -232..99 / 120):
  * Hidden: the front backdrop bg_f (z -1083..-466, the camera side), side backdrops bg_l (x -1022..-505) and bg_r
    (x 580..1017), and the surround bg_bg.
  * Always drawn: far backdrops bg_ng_a/b/c (z 170..372), church (x 410..720), canada (x -525..-401), sauth (x
    391..581), all facing the square.
  * No back: those backdrops seen from behind or edge-on, and the open road ends at z -986.
  * Keep out: views toward HCTP -z; eye beyond z about -450 (bg_f's inner face, if 2011 draws it).

---------------------------------------------------------------------------------------------------
## 5. Spec for svr-fighter (core) and hctp-effects (converter)

### 5.1 The line (the converter writes it into hctp.txt, one per room, from its own transform)
```
cam <room> yaw0=<deg> yaw=<deg> pitch=<deg>,<deg> dist=<min>,<max> eye=<xmin>,<xmax>,<ytop>,<ybot>,<zmin>,<zmax>
```
All numbers are in our (built) coordinates:
* `yaw0`: the heading of target → eye. 0 = eye toward +z. It is HCTP's -z side, turned by the room's transform:
  0 for every `build_room` room. A world build's gate axes give other values.
* `yaw`: the most the heading may turn off yaw0 (HCTP 9.2) [C].
* `pitch`: the eye's least and most elevation above the target (HCTP 11.25 normal, 22.5 other rules, 26.3 ladder)
  [C]. 2011 keeps its own pitch inside the band.
* `dist`: eye-target distance band [G, from §2.2's fit band and the room depth].
* `eye`: box the eye must stay in [L, from §1.4: the collision box ± 20 in x, its far edge as zmin, the camera-side
  edge of what is drawn in play less 2 as zmax, the shell top + 5 as ytop, 10 up as ybot].

Proposed lines for `build_room` (numbers from lim.py):
```
cam 30 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,300 eye=67.4,295.0,-100,-10,-544.9,-292.0
cam 31 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,300 eye=3.3,246.6,-115,-10,-494.4,-169.7
cam 32 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,260 eye=38.7,211.9,-92,-10,-456.9,-260.0
cam 33 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,450 eye=-58.8,308.8,-175,-10,-587.4,-130.0
cam 34 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,450 eye=-55.0,305.0,-175,-10,-494.0,84.0
cam 35 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,450 eye=-32.9,502.9,-195,-10,-588.8,-42.0
cam 36 yaw0=0 yaw=9.2 pitch=11.25,26.3 dist=75,450 eye=-25.0,495.0,-195,-10,-589.0,-21.0
```
* The converter derives the box from data: collision box; camera-side edge = the least HCTP z of the non-`w`,
  non-`e` shell models flagged `n` (the cover where there is one); top = the shell's least y.
* Rooms 35 / 36: −450 HCTP (in front of bg_f), as the road models run on.
* Room 34: the ground's edge −420.

### 5.2 The clamp rule (core, in the view hook sub_82227150, after 2011 has made eye E and target T)
1. **Only in normal play** in an HCTP room with a cam line. Not during:
   * 2011's move or finisher cameras;
   * doorcam shots;
   * entrances or cut-scenes.

   Those are authored shots, as HCTP's move cameras are.
2. **Set the direction.** v = E − T. Heading h = atan2(v.x, v.z) − yaw0, clamped to ±yaw. Elevation e =
   atan2(−v.y, |v.xz|), clamped to the pitch band. d = |v|, clamped to dist.
3. **Rebuild the eye:** E' = T + d · (sin(yaw0 + h) cos e, −sin e, cos(yaw0 + h) cos e).
4. **Clamp to the box:** E'.x into [xmin, xmax], E'.y into [ytop, ybot], E'.z into [zmin, zmax]. Keep T; the camera
   re-aims at the same target. This is a slide along the box face, not a push toward the wrestlers.
   * If clamping in z brings d below dist.min, accept it (the wrestlers are at the box edge).
5. **Smooth:** ease the clamped eye at 0.12 a frame (HCTP's offset rate), with a snap on the first 2 frames of the
   match or after a room change (HCTP's 20-pass start).
6. **Optional, matches HCTP:** turn toward the wrestlers' mean HCTP-local x. Target h = −clamp(mean x_HCTP, ±100) ×
   0.0016 rad, with x_HCTP = dx − x [L for the sign].

### 5.3 Checks before trusting it
* **One test shot settles `w`:** in room 30, the front wall (model 2) must be absent in normal play and present in a
  finisher shot. If 2011 ignores `w`, the core must hide `w` layers itself in normal play. Otherwise the clamp has to
  keep the eye inside the front wall, which in room 32 (50 high) leaves too little room [L].
* **Build 15 run h15_frontwall30 (18 Dec, hctp-baseline):**
  * Setup: a fixed view from outside the front wall looking in, eye (180, -45, -375) → target (180, -10, -470).
  * Result: the wall (z -409.7) is never drawn in 180 normal-play frames.
  * Why it doesn't settle `w`: back-face culling hides a one-sided interior wall seen from outside whether or not
    `w` works. The ceiling (y -105) and the back props 42 (30-75 up at the far wall) are out of that frame.
  * The deciding shot is the reverse view, from inside toward our +z: eye (180, -45, -470) → target
    (180, -30, -375).
    * `w` works: no wall, the open front shows.
    * Only culling: the wall's inside face shows.
  * Or a finisher camera aimed at the front wall.
* **Per room:** frame both men at each collision-box corner (§1.4). None of §4's "keep out" may show.
* **Rooms 35 / 36:** confirm the `r` mirror copies are built (§1.4).

---------------------------------------------------------------------------------------------------
## 6. Not traced
* The exact meaning of rule bytes 0x06 / 0x0E / 0x11-0x14 / 0x18 / 0x29 (match kinds) [G].
* +0x172 and +0x240 (human / CPU [L]).
* What +0xF0 points to (a body point [L]).
* The 0.12 easing's exact target [L].
* 2011's own `w` handling in its draw [G] (§5.3).
* 2011's own backstage camera: how far its yaw turns.
