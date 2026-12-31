# 80. Light, shine, see-through things and effects

Only what differs from `../hctp_modding/`; words are explained there. The user's points 3, 7, 8 and 12 of 23 Dec.

**State: potential.** Causes come from SYM's program, 2011's program and shaders, and pictures of the rooms. The code passes the
compiler's syntax check: written, not built. The converter change ran on copies for rooms 127-129 (stages) and all 14 rooms (glass
lines). Seen in a game so far: the rule against the shine, in 128.

| point | cause | what changes | needs |
|---|---|---|---|
| 3, 8: men shine in 127, 128, 129 | 2011's edge glow goes by a light's direction, black or not | the rooms' `light` line | room rebuild |
| 7: floor cage of 129 missing | a glow layer above it writes depth | layers with `a` are added, with `z` | room rebuild |
| 12: glass of 128 | whole and broken pane mixed up after a hit | `Break` in `gimmicks.cpp` (in exe_s4, no window hit there yet) | a test |
| grey panes in play4 (24 Dec) | our own `glass` line | the line goes out of every room | data only |
| white mist in 136 | the camera stood inside a lamp's shaft of light, a layer with `a` | as point 7 | room rebuild |
| effects 3/100-103 "not in its pack" | asked for before the pack was loaded; asked again 2 s later | nothing | - |
| effects 201 204 226-228 304 340 381 | SYM places them in none of the rooms that name them | nothing | - |

## 1. Glass

**SYM.** Type 46 is type 8 with another draw mode. A hit puts the broken model (p4, 14 parts) **in the place of** the whole one, plays motion
p2 on it once, fades it between updates p5 and p6 (40, 80), and then draws nothing. Panes are blended texel by texel, after everything solid.

**Ours.** `Break` showed the broken pane and then went on with the whole one: that flew and faded, and the broken one stood there for good. The
note "the broken pane stays" in `re_sym_rooms.md` was the reason, and is wrong. The user hit window 247 in the first session (exe_s3).

**No `glass` line.** An earlier version of this page said 2011's solid pass draws a pane's texel there or not, and held panes at 0.996 with a line
`glass <prop>`, which sends them to 2011's blended pass (`sub_824B1160`). That was wrong [measured in pictures]:

| | what is behind the pane comes through | seen in |
|---|---|---|
| without the line | 0.57 (one coat of the texture there: 0.6) | `game_sym128_outside_corridor.jpg`, exe_s3: clear glass |
| with the line | 0.28 (one coat there: 0.75, two: 0.56, four: 0.31) | `user_1224b_3.webp`, exe_s4: a dark grey sheet |
| SYM, by its order of faces from the camera's side | two coats [likely] | not seen |

So the normal pass blends a pane already, and the blended pass covers about as four coats would; why was not found in the code. The white blotches are
the texture's own picture of lamps (`garasu`, fully solid there): SYM has them too. The jagged steps are 2011's shadows on the pane. The panes
stick out 5 past both ends of the trolley as SYM places them. The code still knows the word `glass`; nothing should write it.
Open: splinters that fade go through the blended pass, so they may turn darker as the fade begins.

Car windows, the train's panes and the foot prints are drawn the same way, without a line; not looked at in pictures.

## 2. The shine on the men

2011's skin gets a glow at its edges: strongest where the surface turns away from the camera, for each light in slots 0-2 that shines **from
behind the man towards the camera**. There are two kinds of vertex shader. One multiplies by the light's colour, the other
(`17C615C4CD236D9C`, `6B087BD58DC75967`, two more) uses **the direction alone**, so a black light glows as much as a bright one. Slot 3, where
`light.cpp` puts the strongest light, is not in the glow.

Worked out from that shader, with the rooms' camera (heights 5 to 20 degrees), z as measured below:

| room | `light.cpp` as it is: before / with the rule | with y put right: before / with the rule |
|---|---|---|
| 127, 129 | 0.86 / 0.01 | 0.32 / 0 |
| 128 | 0.74 / 0.03 | 0.31 / 0 |
| the other eleven, their line unchanged | 0.01 | 0 |

**Seen in 128:** strong bright edges on both men in `run_sym128_s3.jpg` (old line), none in `user_1224b_1.webp`, `_2` and `_4` (the rule; other men). 127 and 129 are
not looked at yet.

Those are the three rooms the user named. The figures are worked out; these are measured in pictures of old builds:

* `light_127_before_after.jpg`: in the second picture (`sym127_s4`) the light from behind is black but keeps its direction. The rim is as strong.
* Room 132 has no light from behind, and no rim.

**Which way a direction is stored** [measured 24 Dec, HCTP's test chat, build 43, one white light a room, `b43_lightdir_close.jpg`]:

| axis | `light.cpp` stores | seen | right |
|---|---|---|---|
| y | the opposite of the line | a light from above lights chin and belly, tops of head and shoulders black | **as the line has it** |
| z | the opposite of the line | a light from the camera's side lights that side | as it is |
| x | the opposite of the line | right in its own run (reported by HCTP's chat) | as it is |

So neither the old code nor HCTP's de6a0dd8 (all three turned) is right; only y is to be turned. The pictures of SYM's rooms fit: the same man's dark
cloth in 127, light from behind off / on, measured 1.08 to 1.20, expected 1.14 (0.68 with z reversed); in 132 his shoulder tops are dark. An unused
light must then be stored as (0, 1, 0). The repair is HCTP's commit c93befbe (`light.cpp` alone; no picture with it yet); SYM takes the file
unchanged in the build after exe_s4. Heads and shoulders get more light with it: if they are too pale, the doubling `kMenLight` is the suspect, not the lines. The rule below holds with and without it.

**Rule** (`no_edge_glow` in `sym_stage.py`). A light that travels towards SYM's -z by more than 0.3:

* as strong as the strongest: made stronger by 0.0002, so it takes slot 3 (127, 129: both lights keep their full strength);
* weaker: put out **and turned straight down**, a quarter of its colour goes into the ambient (128).

For a room of your own: no light, not even a black one, may shine from behind the men into the camera, except the strongest.

## 3. Layers that are added to the picture (`a`)

**SYM** adds them; `z` keeps them out of the depth. (An earlier version of this page gave an alpha limit of a quarter: that is HCTP's. SYM's
test for `a` and `s` is 0x5001d, any alpha over 1 of 128.) **Ours** drew them blended at a quarter strength as a plain
see-through layer (`s`), which writes depth everywhere. In 129 the ceiling light's pool (model 20) lies 0.8 above the grating (model 17), so
the grating was thrown away behind it: the missing cage.

**Rule.** A layer with `a` is converted as HCTP's (`hctp_layers.glow`, `additive_jboy`) and keeps `a`; `z` is always added (no depth written).

The mist of 136 is layer 42, shafts of light under the street lamps (texture `hikari01`), which cross each other. The camera stood in one: the
picture shows its straight sides. Added, a shaft gives at most a third of its colour, as in SYM. If it still
covers the view, the camera is where SYM's never is; that is `50_camera.md`'s matter.

**Lamps whose light moves** (letters `a` and `l(n)`), left out of every set up to `mods_8`:

| rooms | model | motion | what |
|---|---|---|---|
| 127 | 15 | 2906 | the red lamp above the alarm box: 0.05 to 0.7 and back, 2 s, always on |
| 129 | 15 | 2906 | the red light on the walls under the gallery (x 188 to 240) |
| 122, 134, 138 | 65 | 2201 | the glow of the Plaza's lamp heads: yellow, pink, blue and back, 6 s |

2011 has the same tool, a light set as the model's ambient (`hctp_layers.py` uses it for HCTP). `moving_light` reads the motion from
`M.PAC STG`; a record says how long the way to its colour takes. Sets are numbered (room - 100) x 100 + n mod 100, as a world holds several
rooms. Patch: `sym-lamps.patch` for `sym_stage.py`. Converted on a scratch copy for 122, 127, 129 and the light set read back; not in a set, not seen in a game.

### 3.0 See-through models are drawn by number: the floor first (Corridor 120, 29 Dec)

* **Fault (NB51, mods_13):** dark rectangles in the floor under the people at the ticket windows.
* **Cause:** SYM's stage model 16 (`n s`) is seven flat pieces of 10 x 10, one under each bystander, y -0.4: a round, soft, nearly black spot of about 20 % at
  most, meant as his shadow [C data]. In our set these pieces are in model 4 and the floor, itself see-through, is model 19. A see-through model writes depth, so the floor behind each piece
  is thrown away and the piece's whole square shows. That 2011 draws by number is **likely, not proven**; the Boiler Room 129 once had the same fault.
* **Cure (`corridor-floor-NB51.patch` for `sym_stage.py`, room 120 only):** the floor goes in before every see-through or added layer that lies on it. Dry run right: same models and letters,
  floor 3 below layers 8, 9, 10 and 12. **Not applied, not converted, not played.**
* **Swap `arena.pac` and `hctp.txt` together:** the line `behind` in `hctp.txt` names models by number (1 3 9 10 becomes 1 4 8 12).
* **For a room of your own:** a floor with `s` needs a lower number than everything with `s` or `a` that lies on it.

### 3.1 Surfaces without `s`, `a` or `k`

**SYM** draws them in its solid pass, whose test (TEST 0x5050d, `CStage::Draw` 0x149650, `DrawOneModel` 0x148f00) throws away every texel
of alpha 80 of 128 or less. A model the table 50001 doesn't list is drawn too, with no letters. A line that begins with `;` counts as not there.

**Times Square** (124, 136), sym-rooms' picture `s6_front_light_edges.jpg`: a pale beam with a straight edge and a jagged dark patch on the
road. Both are model 43, the glow on the subway entrance's lamps: two crossed panes a lamp. Its line is `;43 a n z`, so SYM draws it
solid and shows only its core (1.3 % of the texture; its alpha ends at 95 of 128). We drew all of it, with depth: one pane cut the other off at
their crossing (the straight edge), and both hid the light pools of model 41 behind them (the jagged one, the outline of the texture) [likely].

**Rule** (`solid_pass`, for `sym_stage.py`). In such a model a texture that loses more than 40 % by the test keeps only what passes. It changes four
models: 43 in 124 and 136; `glass00` in 125, the small panes round four little lamps on the ledge
(nothing passes: SYM doesn't draw them); `yuka02` in 127, the grating over the pipe pit, 11.6 deep (its bars stay, 30 %; one sees the pipes through it). Elsewhere
only soft edges differ (people, trees, signs); those stay soft here, a known difference.

### 3.2 The headlight beams of the driving cars (found 25 Dec; written: converter ed14b807, code 34ff22c4; separate beams seen right on exe_m7, stacked ones not seen yet)

**Seen** (exe_m6, mods_10, `m6_tour3i`, room 136, `sym_m6_136_FAULT_light_beam_cuts_can.jpg`): where a beam crosses a loose can, a piece of the can is
missing and the street shows; the beams have hard edges.

**SYM** [C]: `CCarParam::FrameShowStage` 0x298b70 draws the body with the room. `CCarParam::FrameShow` 0x298ab0 draws the beam (model 1180 to 1184) in the
later pass of `DrawFin` 0x255960, with ALPHA 0x48: colour x alpha is **added**. That pass has TEST 0x53201: hidden by what stands before it, but it writes
**no depth**. So a beam only ever brightens.

**Ours.** `built_in` / `glow` (`sym_gimmicks.py`, `build_room.py`) build the beam into the car's body. 2011's normal object pass (`sub_824B1040`) blends, but
writes depth everywhere [C asm]. What is drawn later behind the beam is thrown away: the can. The beam's crossed panes, and the beams of two cars, cut each
other the same way: the hard edges [likely]. It is also blended, not added. No letter on the mesh helps: the object draw (`sub_826F75C8`) reads only the side
bit from a mesh and sets no depth write and no blend [C asm]. It goes by whole objects: +1128 = 1 adds and writes no depth (`sub_824B4B08`).

**Where:** all driving cars, rooms 122, 124, 134, 136. What else is see-through over a weapon or a man:

| thing | same fault? |
|---|---|
| shaft of light in 136 (layer 42), all other layers with `a` | no in sets with section 3: added, no depth |
| steam, snow, spray (2011's particles) | not expected; not looked at over a weapon |
| the train's and the parked vehicles' panes | they write depth in SYM too (TEST 0x5120d): no difference meant |
| windows of type 46: 247 to 249 in 128, 312 in 125 and 135 | **yes, by reading**: SYM draws these late, without depth. Not seen. Their cure waits for the count of coats below |

**Cure: converter and a little code; it goes into the single remaking.**

1. The beam leaves the body and is a prop of its own with `m=<n> blend=<n>:1`, as the bike's brake light (the core's `BlendProps`), its material without
   shine as `additive` in `sym_stage.py`.
2. A beam a car would be 29 more objects: symcity 125 + 29, symwinter 134 + 29, of 140. So **one object a lane** holds the lane's two or three
   beams, one above the other; the code moves the object so that the right one lies on the car. That is 10 more a set: symcity 135,
   symwinter 144. The bodies stacked the same way in the Plaza's four lanes give 7 back: symcity 128, symwinter 137.
3. `PutCar` (`cars.cpp`) moves by the car's place **and** its storey. With separate beams (a single room's set) it needs no change: it moves the beam's model already.
   The line (34ff22c4): `gimstack <gim's name> <prop's name> <model>:<storey> ..`, storey = how far the model lies below the
   prop's first one. Storeys 3000 apart rather than 1000: with a lower one wanted, the ones over it stand that high above the car.

**Agreed by SYM Main and Main (25 Dec), first as a TEST set of 136 only:** a beam over the loose can, over a man, over the snowy ground, and two beams
crossing. No picture from a PS2 exists: the comparison is with SYM's draw rule as read above and the preview from the disc's models. A set of one room has
separate beams, so it does not test the stacks: their part of E22 (sky, light on a tall object) needs a stacked set before the remaking.
**Stacked (the worlds, `mods_11`), by arithmetic:** `cars.cpp` lifts the object by the wanted model's storey, so with a lane's second or third car the others hang 3000 or 6000 above the road; with the first they
are under it. The lanes begin some 400 from the room's middle, so what hangs there stands steeper than 70 degrees up while the car is that near: outside any match camera [likely; no picture yet].
The type 46 windows (128, 125, 135) are not part of this; they wait for the count of coats.

**Read through before the first set (25 Dec), no fault found:** mode 1 is source x alpha + what is behind (`sub_8270D3A0`: factors 6 and 1), the same sum as
SYM's ALPHA 0x48, so the beams keep their own textures and need no `glow`. The beams' material has no diffuse: the baked light is the room's ambient alone (136:
0.35 0.35 0.42), alike at every turn. The code moves the cars before `BlendProps` in the same update, so the move cannot take the adding away again.

**Measured (exe_m6, trial set mods_10b, `m6_beams`, 25 Dec): the beams are as bright as SYM's. One layer, no factor.**
SYM's own beam model (each triangle once; texture x colour x 2 x alpha; the colour is the ambient 0.35 0.35 0.42) was projected into the pictures 20000, 75000 and
155000 and set against "picture less empty road" (the median of the still camera's pictures). Ours / SYM's: red 0.93, green 0.98, blue 0.99; the cone (`light`) and the
patch on the road (`light2`) alike, and about the same from weak to strong light: no glow, no exposure, no second layer. Front and back of the cone are both in it: SYM
draws both. Left over: about 10 of 255 rms, from a camera fitted by eye and Edge's joints and from what the car hides. That SYM lights the beam with the room's ambient,
as the car, is read, not seen: no PS2 picture exists.

*Corrected the same evening:* 6e8fe929 said "two layers, alpha x 0.5". Wrong: the reckoning had left out the PS2's x 2 (`hctp_light.py`, first lines). Found by hctp-effects.
49f734c9 had put the 0.5 into the converter; it has to go. There is no second object either: a record's other one is a companion model (1500 + n), and the finished `gimmick.pac` holds none (models 0 and 1040 to 1086, read).

**The straight edges are SYM's own.** The cone is a closed shape of flat faces that ends in the open; the same edges stand in the projected model, at the same places.
The texture fades along the beam and across `light2`, not to the cone's outline: near the lamp the alpha is highest (up to 158) along one border of `light`.
No softening: that would be ours, not SYM's.

## 4. Effects

* **3/100-103.** Only in the first room of a world, 0.5 s after it opens, once each. `fx.cpp` asks again every 120 updates; the line is written at every
  failure and never came a second time, though the men stayed there 8 more seconds. So they ran, 2 s late.
* **201, 204, 340, 381** (125), **226, 227, 228** (129), **304** (127): a record switches them on, but SYM's room has none placed. SYM shows
  nothing there either. 304 is placed in 128 and has its effect.

### 4.1 Newspapers (type 66, number 473)

The user, 24 Dec, playing play5: "News papers are floating in Time square".

**What they are.** Flat models (1350, 11 x 9 units), five in the Plaza (122) and five in Times Square (124), none in the winter rooms.

**Cause.** The room's table puts them 4.92 units over the ground. SYM never shows that: `CNewsPaperParam::FrameActive` (0x29b200), on
every update, multiplies a height above 1.8 by 0.098. After the first update they lie at **0.48**. In stage 22 it also holds z at 30 or
less, the kerb: three of the five start over the pavement and lie on the road from the first update on. We copied the table's place.

**In the wind.** Each driving car (type 40) within **20 units** (SYM compares the squared distance with 400, the height counts) adds to the
paper's speed: away from the car, squared distance / 100. The paper turns by squared distance / 2000 radians. Its speed falls by a
tenth per update. It never leaves the ground.

| part | where | state |
|---|---|---|
| height 0.48; the Plaza's kerb | `y`, `z` of the `prop` and `gim` lines in `hctp.txt` (the core puts still objects where that text says) | flat in 124 on exe_s6 (test aid); the Plaza not seen |
| blown by cars | `src/sym/sym_effects.cpp`; also settles the height itself when the data is old | seen in 124 on exe_s6 (test aid) |

### 4.2 The extinguisher's spray (type 65, record 452)

With weapon 13 in act 15250, from update 21 to 69, SYM sprays ahead of the man. A man standing up to 15 ahead and 5.5 to a side plays act 341,
without damage. `sym_effects.cpp` does it now (written, not built). It starts at the weapon's part 8, the nozzle, as SYM's does; if
2011's weapon has none near the man, at his right hand (the log says which). Open: which button starts 15250 in 2011.

### 4.3 Light that changes (written, not built)

All in `src/sym/sym_effects.cpp`; the lines come from `tools/sym/sym_light.py`. For the men `light.cpp` asks `LightHere` for each man.

**The alarm in 127** (type 50, record 259, `cbCRedFlash2::MainAction` 0x254fb0). While it goes, SYM puts one colour in place of all three lights
and the ambient one, on the men and on the stage. The colour is (A - B) x part + B, A = 0.6 0.3 0.3 and B = 0.5 0.3 0.3, part 0 to 1 in 24
updates, then down and up in 16 each. So it is a steady red with a small pulse, not a light that goes on and off. Line:
`symflash <stage r g b> <the men's light for the colour 1 1 1>`.
The stage's light is in its vertices, so 2011's stage light set (100) is multiplied instead. The factor is the least-squares one over all vertices:
2.92, 2.92, 2.74 x the colour, that is about 1.6 / 0.88 / 0.82 of the room's own light. Per vertex the true red factor runs from 1.4 to 2.0,
as SYM lights each one anew. The set is multiplied again whenever the game works it out (hook of `sub_8257F460`) and put back at the end. Weapons
lying about use another set and keep their light.

**Light in parts of a room** (50003, `CAreaLight::Action` 0x150240): 120 seven rectangles, 124 and 136 one, 125 five, 129 two. A man in one goes over from
the room's light to the rectangle's: weight sin(acos(d)), d = 0 in the middle and 1 at the edge, colours and directions. Several
are taken one after the other. A motion number 0 leaves that light alone. Line: `symlight <x0> <z0> <x1> <z1> <as the 'light' line, without the room>`.

### 4.4 Sweat (type 6, records 230-235; written, not built)

`CCharaSwetParam` 0x2fca30: a man who is hurt, or is in act 300, 370-372, 390 or 391, gives off drops from his chest (part 2) for 15 updates, again 40
updates after the start at the earliest. SYM shows none once a **fifth** man is in the match (it asks whether place 4 is empty).
125, 126 and 134 have no sweat model on the disc; in 122 and 138 the model's texture `ase` is in none of the room's banks. No sweat in these five.
In a world all rooms share four effects.
SYM's acts are its own light hits on a standing man: 300 front, 370 behind, 390 / 391 sides (371 and 372 are not on its disc). 2011 plays 300-302, 303-305, 306 and 307 there [C asm, `sub_82232A10`;
found by core, 25 Dec]. Until then the code asked for SYM's numbers and never met one, so only lost health started the sweat. Now it takes 300-307; written, not built. The acts matter only
for a hit that takes no health; 2011's heavier ones and the legs' 308 / 309 are not among SYM's six, so there it still goes by the health, as in SYM.

### 4.5 Looked at, nothing to add

| what | SYM | here |
|---|---|---|
| fog (60100) | share of fog = max / 255 x (distance - near) / (far plane - near), far plane 5000 or 10000. 125: max 1, so 0.4 % at most. 132: near 60, max 800: 3 to 6 % at 150 units, the far corner. Every other room: none | left out: not to be seen |
| coloured mist (type 64) | green or red from the head of a man in act 4788, 4752 or 4753, a wrestler's own spit moves | 2011's move table has none of the three. It has its own `Poison Mist` (4530) with its own effect; whether that shows in a mod's room is E18 |

### 4.6 The late first effects (3/100-103)

The match's first room asks for its running effects before their pack is there, and `fx.cpp` asked again only 120 updates later.
`fx-first-room.patch` (svr-fighter's file): after a miss every 6 updates, for 5 s at most. Written, not built.

### 4.7 First pictures of exe_s10 with mods_10 (25 Dec, run s10_edge, room 123)

**No shadow under the men.** Not new: none in `game_play_sym_new_york_station.jpg`, `s8_realsub_045.jpg`, nor in the other SYM and HCTP room
pictures looked at; 2011's ring in the same run of tests has one.
* SYM draws one: `CChar::DrawShadow` 0x153340, the man's own shape flattened on the floor under him, slightly see-through [C]. The floor in it
  keeps 112 / 128 = 0.875 of its brightness (ALPHA 0xA9, fixed value 112), once a point, however many parts overlap [C]; HCTP's room 30 with `p` has about 0.82.
* **A weapon has none in any SYM room** [C + data]. `CWeapon::DrawShadow` 0x175F90 draws one only from a shadow model of its own (+0x220). `AddModel` 0x175060 puts
  a stage's model 1000 + 10 n + k at +0x200 + 4 k, so that is entry 1000 + 10 n + 8 (k = 9, +0x224, is the other shadow, a volume). No stage 120 to 138 has an entry ending in 8 or 9;
  the Station has 1020, 1080 (the lid), 1130, 2210, 2490, 2620. So a lid at rest without a shadow is right, and nothing is to be added for weapons.
  With `p` 2011 draws its own under a weapon that moves (HCTP's room 34, m8: a lid in flight has one, the can at rest none; `re_effects.md` 19): more than SYM has.
* **All 14 rooms, 26 Dec** (Main's question; Parking on m9, `sym_m9_126_can_1.jpg` to `_5.jpg`: neither men nor weapons have one) [C + data, no picture of the original]:

  | what | SYM draws | rooms |
  |---|---|---|
  | a man | his own shape, flat on the floor under him | the same code in all; no test of the room, none for snow. Fainter (80 / 128, not 112) on the arena's ramp only. Not drawn: a hidden man, one thrown out of a Rumble |
  | a weapon, lying, in the hand or in the air | nothing | all: no shadow model on the disc |
  | the two cars of Plaza B (weapons 101, 103) | their shape, flat on the floor, as a man's (`SOBJ` entry 8) | 138 |
  | its motorbike (44) | a shadow volume (`SOBJ` entry 9, slot +0x224) | 138 |
  | the cars that drive by | a flat model of their own; ours have it (`cars.cpp`) | 122, 124, 134, 136 |

  HCTP's round spot is not in SYM: no `MaruKage`, `AddWeaponShadow` or `KAGE` in its program, all three in HCTP's.
  **Missing in every set up to `mods_10`:** the three vehicles' shadows in 138. Converter 850098d8, `sym_shadow.py` f269e531: props `shade_44`, `shade_101`, `shade_103` (kind `sym`, `blend=<n>:0`), a flat
  picture each, the bike's from its volume seen from above; `vehicles.cpp` takes them along. Seen on exe_m11 with `mods_TRIAL_138`.
  **Measured there** (`m11_bike138`, `m11_bike138worn`): under the bike 0.86 (road, front wheel) and 0.90 (on the white line, rear wheel), meant 0.875; the men (`p`) 0.77 to 0.81.
  The cars' (`m11_bike138free` 900004, `m11_bike138car` 900005): 0.87 and 0.88 across the shadow's own edge, 0.85 to 0.91 beside it: right.
  **The bike's was meant wrong, too light** (corrected 26 Dec, later that day): SYM most likely keeps **half** of the floor under it, not 0.875. `CWeapon::DrawShadow` first fills the
  picture's alpha with 0, the volume (`CSkinModel::DrawShadow` 0x1201d0) can only write 0x40 there, bits masked, and the last step keeps 1 - alpha / 128 [C]. So under the bike it is 0.5 or black
  [likely 0.5; how its two passes work together is not understood]. An earlier note here took 16 for the fill: that colour is replaced by 0 before the draw. `sym_shadow.py` has 0.5 now.
  Seen on exe_m12 with `mods_11` (`shots/sym_m12_138_bike_shadow.jpg`): road 42 to 45, shadow 24 to 28, 0.55 to 0.64 of it; one shape, not black, nothing doubled, the outline fits the bike. Kept.
  **The driver's own shadow shows inside the car's**, 0.79 of it, 0.71 of the road (900004: an arm and his body). SYM most likely shows it too, about 0.77 of the road. Men and cars darken under
  one test (TEST 0x54000: only where alpha is under 128), which would hide him, but the bike's draw comes between: men are in draw list 1, weapons in list 2 in the order they are made, the
  bike before the cars (`CGameSetup` 0x13d3e0), and its fill clears that mark over the whole picture [C; seen on no PS2]. So nothing should be left out for him. (3b215921 left it out; taken back in fcabc91b.)
* **Ways to get them here:**

  | way | gives | needs | online value |
  |---|---|---|---|
  | letter `p` | the men's, soft, about 0.82 of the floor (SYM 0.875); a moving weapon's too | the set only, in the converter since 79abab6d | changes |
  | 2011's own weapon shadow left out in SYM's rooms | SYM's state: weapons have none | code in the core: `sub_821CFE58` in HCTP's `doorscene.cpp` does it already as a test aid | no change |
  | HCTP's round spot | one under every weapon: not SYM's | a prop and `weapon_shadow` lines in the set, the core's code | the prop not checked |
  | vehicles' shadows in 138 | SYM's | a flat prop for each and a line of code that takes it along | changes |

  Proposal: `p` in the one remaking, no round spot, the moving weapon's left out. First E19 in Parking at the spot of these pictures.
  **Decided by Main, 26 Dec:** so, with Plaza B's vehicles added (`tools/sym/sym_shadow.py`).
* **None, not a faint one** (26 Dec). Parking's pictures divided by each other (4 / 5 and 2 / 3, same camera, Kane elsewhere): the floor by his feet is 1.000 of the same floor
  without him, 1 % to 99 % of its points 0.995 to 1.005; nothing of a shadow's shape at 8 times the contrast. The letters agree: no room of `mods_10`, `mods_10w` or
  `mods_TRIAL_light_can` has `p` on any model in its 50001, all 14 rooms and the worlds read. Only the trials `mods_10p` (122: models 0, 1, 3), `mods_10h` (136: 0, 3) and `mods_10f` (132: 0, 4) have it: the man's
  shadow on the VIP Room's carpet (`sym_m9_132_man_through_sofa.jpg`) is 2011's own. How dark it is: not measured, no picture of that place without him.
* **E19 in Parking with `p`** (exe_m10, `mods_TRIAL_p126`, `sym_m10_126_men_shadow.jpg`): both men have a shadow in their own shape, close by the feet, a little to one side. **0.77 to 0.83**
  of the floor beside it, about 0.81 (sym-rooms' medians; 0.02 to 0.03 either way), as HCTP's room 30; SYM 0.875. On this floor 110 for 119 of 255: left so. No number for it is known, in the room
  or the game; `p` only says which models take the shadow. Weapons have none, lying or flying: `doorscene.cpp` leaves 2011's out where a room says `game sym`.
  **128 has it too** (same set and build, `sym_m10_128_men_shadow_close.jpg`): 0.80 to 0.86 of the yellow floor beside it under Kane in both `sym_m10_128_can_*.jpg`; Edge's lies behind the
  glass and the rack there, and shows through the glass in `_lid_noline.jpg`.
  **Cost of `p`, `mods_11` on exe_m15 (sym-rooms): none that shows, `p` stays.** 122: 60.0 fps in the mean, lowest 59.6, at most 402 draws; 138: 60.0, lowest 58.4, at most 449; no draw lost. No run without
  `p` on the same build to set beside them. Men lying in 122 (`m15f_gates9` 900010, 900017): nothing wrong at them, their shadow hardly to be told from the dark tiles.
  Still to be seen: a man by a wall; 134's numbers.
* `sym_m8_123_NB18_train_gone.jpg` (Station, m8, mods_10): Edge without a shadow is this same point: mods_10 is of 06:41, the letter went into the converter at 09:09 (79abab6d).
* Cause [C data]: 2011's stage text 50001 has a letter `p`, "a model that shadows fall on" (the file's own legend; `pg` in play only, `pe` in
  scenes only). 2011's ring floor and the floor of its backstage rooms have it (bg78 0, 20, 40, 60, 80, 100, 120, 148). `sym_stage.py` writes a model's letters from
  SYM's text, and SYM has no such letter there: the Station's floor (model 0, `eki`) is plain `n`. HCTP's rooms 31 to 36 lack it too; its room 30 has it (below).
  Not the light lines; not looked for in the test's settings, as the rooms cannot show one whatever they say.
* Fix (converter, potential): `p` on every solid model. In `sym_stage.py` since 79abab6d, for the next sets; not converted or played yet. No code. A built
  set can get it in its 50001 text alone. On the screen only the picture changes, but **not for online**: `match_file.py` counts a stage's letters as deciding, so every
  room gets a new online value, a set with only its text changed too.
* In all 14 rooms the main floor is a solid model (sym-rooms, letters run over all rooms); small see-through or cut-out pieces of floor (`s`, `k`) get no `p`.
* Cost, open: a room's solid models are joined into one or two. If 2011 draws those again for the shadows it takes draw commands, most in 122, 134 and 138: watch
  the draw queue in E19. Too much: `p` on the floor alone, one more model a room.
* **The letter works in a converted room** (hctp-effects): HCTP's room 30 has `p` on its concrete floor and walls (model 0), set by hand in `hctp_fake56.py`, and the man on
  it has a shadow in `b30_can_white.png` (22 Dec); the steel plate beside it (model 3, `n`) shows none. In that picture the shadow has the man's shape, lies close
  under and around his feet (light from nearly straight above, as SYM's), and the floor in it has about 0.82 of its brightness beside it (90 to 110 of 255).
* **HCTP's room 34 on m4** (`hctp_m4_shadows_none_solid_floor.png`: none / every solid model / floor only): with `p` both men have a soft shadow close by their feet, a little to
  one side; without it none. "Every solid" and "floor only" look the same there, nothing doubled. 60 fps in the median with and without [hctp-effects]. HCTP's converter gives `p` to every
  solid model since 993d382a. The rule for SYM stays every solid model for now; still to be seen in a SYM room: a man by a wall, one lying down, the frame rate in 122, 134, 138.
* Not known from it: shadows on walls, the cost, and SYM's own darkness to compare with. Trials: one SYM room with and without; HCTP's room 34 without, on both solid
  models, on the floor only. If shadows on walls look wrong, `p` only on models with a floor.

**Black weapons on the floor** (lid 32 of 255, steel sheet 48; the same sheet 135 from another side).
* **Cause, by the m4 pictures and log of 25 Dec (no set with the levels seen yet): the weapons' textures have one level only** (`hctp_weapons._dds` writes `mips 1`; 2011's own weapon textures have
  the whole chain, 5 to 10 levels [C data, bgEtc.pac]). Drawn smaller than the texture, that is far away or seen flat, the game reads levels that are not there: dark grey, no texture.
  * `m4_tour2`, Plaza (122): the can's cap and the lid have the same artwork. The cap, seen from the front, is bright. The can's barrel fades smoothly to black where it runs
    away from the camera, only in the farther shots. The lid's top (seen flat) is dark; its side has texture near and is flat dark from farther off; its small handle is bright. [L]
  * Station: the lid's top is one colour, spread 0.1; the sheet's top is textured, as bright as worked out, in the nearer picture, and flat in the farther one, its edge textured in both.
  * **The light was never short**: the log shows the copy at 2.00 / 2.00 in rooms 120 and 122 too (at the match's start 0.80 / 0.25). That half of it goes missing, as this section said before, was my error: a flat grey taken for texture.
  * **Shown by the log** (`m4_tour2a`, exe_m4, `SVR2011_NATIVE_TEXTURE_LOG=1`) [L]: textures 466 to 473 come in the order and sizes of the lid's, the can's and the extinguisher's
    files. The files have 1 level, the game sets them up with 3, so it reads two levels that nobody filled. Which grey stands there is chance or the game's; not looked for.
  * **Close up the lid is right**: `sym_m4_122_plaza_weapon_kane_swings_lid.jpg` (in the hand) and `sym_m4_122_plaza_kane_down_lid.jpg` (on the floor, middle distance) show its texture, lit.
    So the levels alone explain the black. The Station's close-ups are still to come.
  * Fix (converter, potential): the whole chain down to 1 x 1, like the stock files. Written by hctp-weapons (`hctp_weapons.MIP_CHAIN`, 5ec47dd1, 6e7e1184), on
    since 0f2c471e and here since merge 01868614; SYM's own weapons get it through `W.pack`. Seen in HCTP's room 34, not in a SYM room yet.
  * **Decided (Main, 25 Dec): the levels alone.** hctp-baseline's pair on m4, mods_b50 against mods_b50m: the lid, the can's end and the hammer's handle are grey with all levels, black
    without (`hctp_m4_black_lid_before_after.png`). `MIP_CHAIN` goes on for both games (on by default since 0f2c471e). In the same picture HCTP's can is olive and dull beside 2011's own: that is
    the light painted into it, not its texture. The texture is neutral (157 / 156 / 157), the painted light has 0.20 to 0.26 of full and less blue: 65 / 65 / 60 come out [worked out]. Defaults stay so until the pictures below.
  * **The light on the rooms' own weapons is open again (Main, 25 Dec), decided by three looks before the one remaking:** A = painted light as now + levels; B = `SEEN_LIGHT`
    (`HCTP_WEAPON_SEEN=1`); C = `LIT_BY_CODE`, no painted light, the game lights them. All with the levels, same places, same exe (m5).
    SYM's rooms: **122 dark, 123 bright**, 120 for the foam hand (its only room). We have no PS2 pictures of SYM, so the yardstick is SYM's own light worked out from the disc: light x 2 on the
    texture, camera 15 degrees down [worked out, `CWeapon::Draw` 0x175DC0, `CLight::Update` 0x15BD00]:

    | weapon | room | SYM, lying, top | SYM, held, facing the camera | A |
    |---|---|---|---|---|
    | lid | 122 | 0.65 | 0.53 | 0.64 on the face, 0.60 all round |
    | lid | 123 | **2.08** | 0.66 | the same |
    | sheet | 122 | 0.69 | 0.63 | 1.00 / 0.70 by face, 0.85 all round |
    | sheet | 123 | **1.34** | 0.63 | the same |
    | foam hand | 120 | 0.66 | 0.57 | 0.40 / 0.53 by face, 0.47 all round |

    The can (two materials, lies on its side) all round: 0.54 to 0.64 in 122, 0.76 to 0.92 in 123; A 0.47 in both. A is measured in mods_10; B was given as about x 1.22 for HCTP's room 30, so
    about 0.78 on the lid. **Painted light is one value for every room: B can't give the lid 0.65 in 122 and 2.08 in 123.** Expected for C against A, lid lying: about the same in 122,
    about 3 times brighter in 123. Read it as C / A and B / A of the same patch in the same picture place, leaving out points at 255; a wall patch beside it must be equal in all three.
    A held lid shows whether the side lights come from the right side (thought then that 2011's don't turn with the camera; they do, see below, so the 1.4 at the end of this point is void).
    That hardly matters for a lid lying down: camera level / 15 / 22.5 degrees down gives 0.61 / 0.65 / 0.67 in 122 and 2.07 / 2.08 / 2.04 in 123. Held in 123: 0.82 / 0.66 / 0.58, so C, which
    has the level camera's light, may show the held lid up to 1.4 times brighter than SYM.
    HCTP's folders (agreed with hctp-effects), in `E:\SvR2011 Work\hctp`: A `weapons_b51a`, B `mods_b51`, C `mods_b51c`, each `\_hctp_weapons`. Copy, never edit: hard links. (Deleted 26 Dec after the decision; `mods_b52c` is look C, `mods_b52` the painted one.)
    Stock kendo stick and table are another question: with and without `SVR2011_TEST_HCTP_STOCK_WEAPON_LIGHT=1` (043e31a9), m5.
  * **The rooms' see-through textures have the same fault** [L + C data] (this and the next point went missing from here in 4eb43554 by mistake): `hctp_fake56.dds` wrote one level for all that is
    not solid. Of the Plaza's 28 in arena.pac and 10 in gimmick.pac, those with both sides of 32 or more are set up with 3 levels; with a side of 16 it stays 1. Fences, grates, panes and the like
    can so change, darken or vanish from afar; it may have a part in the old points on the cage (129) and the glass (128). Fixed by hctp-effects (3624c553, on; `HCTP_ROOM_MIPS=0` = as before;
    cut-outs keep their solid share, spread evenly). Here since merge 01868614: every SYM set made from then on has it, mods_10 and older don't. Not in a game yet.
  * **The levels change no online value**: `match_file.py` leaves pictures out, of rooms and of weapons (entries 10, 40, 41; tried with a lid of longer pictures: same hash). `LIT_BY_CODE` and
    `SEEN_LIGHT` do change it (the model; the first the manifest too).
* The model has a light painted into its vertex colours (`hctp_weapons.model`, `soft=True`): a quarter of each light from every side, from the
  room the model was read from, not the one it lies in. The lid's top gets 0.33 of its texture's colour, the sheet's 0.35 or 0.49 (which side lies up
  is not known). [measured in mods_10]
* 2011 multiplies that by the weapon's own copy of light set 100 (object +1648, the set's index +1636, taken by `sub_821CE2B0`, sent by `sub_821CFE58`)
  [C]. The room's set 100 is a flat 2.0 [L]. The part of the texture the lid's top shows has 168 of 255, so with its levels there it should show about 110, the sheet 98 or 141.
* 2011's gloss is on them too, a little (the sheet's black / grey change is the missing levels, not this): the plain shader adds `SpecularCol x SpecularLev x (..)^5` without the light's colour [C, shader
  B456EC67B06BDEB3], and the weapons keep level 0.5, power 5. SYM has no gloss. The rooms' and props' level is already 0.
* SYM lights a weapon with the men's light of the room it is in (`CWeapon::Draw` 0x175DC0 -> `CLight::Update`) [C]. For a top face in room 123
  that is about 0.9 of full from the lights alone, before the ambient: much brighter than what is painted in.
* Fix for the light, both parts together:
  1. converter (`hctp_weapons.py`, used by both games): no light painted in, gloss level 0;
  2. code (`hctp/light.cpp`): the room's men light written into each weapon's copy too, as `LightOne` does for a man (area lights and the alarm come with it).
  Part 1 without part 2 makes them too bright or white, as `b30_can_white.png` was; part 2 without part 1 lights them twice. The models count in a room's online value: every
  player's set must be made again. Without a painted light the models from the two discs should also differ less (70_weapons.md).
* Stock weapons (kendo stick, table) have no painted light; they take part 2 as they are.
* **Patches**, in the shared notes folder, not in this branch's code yet (the log line is, d523e87a): `weapon-light-log.patch` (the log line, for the next shared build) and
  `weapon-light-b.patch` (on top of it: `LightWeapon` for all 72 weapon objects once an update and when one takes its set again,
  `sub_821CE2B0`). Both pass a syntax check; not built, not run. HCTP's motorbike, television and locker door stay as they are: HCTP lights them with
  the room's light. SYM does that for its class 171 only [C, 0x175DC0].
* For part 1: today's painting weighs the lights by the material's first colour and the ambient by its second (sheet, chair, foam hands 0.5 / 0.75, lid 1.0 / 0.5 on SYM's
  disc; HCTP's differ in part, its chair 1.0 / 0.27). The brightnesses measured above have them in already. Without the painting the
  two go into `g_f4MatDifCol` and `g_f4MatAmbCol`: 2011's plain shader multiplies the same way [C]. Left at 1.0 the weapons get too bright.
  Written by hctp-weapons (`hctp_weapons.LIT_BY_CODE`, 3c2d3f93, off until the code part is in). None of SYM's 18 is its class 171, so all 18 take the men's light.
* **The code part is in** (core, 79d81420 on hctp-full-fix, for the build after m4; syntax checked, not run). Changed against the patch: a room's own weapon
  is lit only with `light=code` in its manifest, so the list of three names is gone and older sets look as before. The converter must write that line for each
  model it makes without a painted light, all but HCTP's three. Without the line such a model is flat and mostly too bright, with it on a painted one it is lit twice.
* **First log lines** (core's word, exe_m4, HCTP room 30, `tm4_winez`): index 5, set 100, copy fill 0.80 / 0.25 at the first update and 2.00 / 2.00 two
  seconds later; bank and drawn set 2.00, factor 1.00, both words -1. So the copy is what is sent, and there it is whole.
  The same in SYM's rooms 120 and 122 (`m4_tour1`, `m4_tour2`).
* **Decided by Main, 26 Dec: look C, `light=code`, for both games** (HCTP 8ca009a6, here b9eb51ba; HCTP's `re_effects.md` 19). SYM's own eleven follow the same switch.
* **What our rooms give a weapon** [worked out from the disc and the `light` lines; no picture]: SYM's own men's light of the room, the same number as SYM's with a level camera in 13 of the
  14 rooms. In **128** the men's line has one light put out against the skin's bright edge (section 2) and a weapon got that too: 0.42 for 0.62 on the side that light falls on, 0.85 for 1.03
  on top (material 1.0 / 0.5, level camera). Cured by the line `symlight weapons ..` (`sym_light.weapon_line`, `sym_effects.cpp`), only written there.
  **Seen on exe_m10**, the same places with and without the line (`sym_m10_128_*_line.jpg`, `_noline.jpg`): the can's lid end 0.92 of what it was (reckoned 0.92), the lid's top 1.05 to 1.06
  (reckoned 1.06 with the camera 20 degrees down). The sides towards +x and -x: in no picture.
* **HCTP's can in SYM's rooms**, brightness against its texture. End cap: the lid end (material 1.0 / 0.5), upright, facing the camera to 60 degrees either way; top: the barrel's upper side
  (0.5 / 0.75). Where it lies by itself, with the light patch there:

  | room | place (x, z), how | end cap | barrel's top |
  |---|---|---|---|
  | 122 Plaza | 215, -387, stands: no end cap to see | 0.50 to 0.56 | 0.67 |
  | 126 Parking | 125, -330, lies, turned 45 | 0.57 to 0.65 | 0.74 |
  | 125 The World | 85, -376, lies, turned 45 | 0.56 to 0.82 | 0.86 |
  | 124 Times Square | 207, -476, lies, turned 60, in a patch (0.58) | 0.81 to 0.97 | 1.17 |
  | 136 Winter Times Square | 107, -476, lies, turned 60 | 0.64 to 0.90 | 1.36 |
  | 138 Plaza B | 106, -447, stands | 0.50 to 0.56 | 0.67 |

  Dark against bright: 126 against 136, the same can lying; its top must be 1.8 times brighter in 136. The Boiler Room (129) and the Stock Room (127) are not dark for a weapon: more light
  than the Plaza from the front and above, less from the sides (material 1.0 / 0.5: 0.99 / 1.50 / 0.29 and 1.11 / 1.62 / 0.41, Plaza 0.56 / 0.61 / 0.47).
* **Measured on m9, look C**: HCTP's can laid over the picture as a model (its place and turn fitted), then each point's texture times SYM's own light there, cut off at 255 as the
  PS2 does, against the picture. 1.0 = as bright as the texture:

  | picture | end cap: SYM's light | picture | side: SYM's light | picture | pure white on the side: SYM's light | picture |
  |---|---|---|---|---|---|---|
  | `sym_m9_126_can_4.jpg` | 0.54 | 0.55 | 0.71 | 0.72 | none | none |
  | `sym_m9_136_can_3.jpg` | 0.89 | 0.90 | 1.13 | 1.14 | 24 % | 23 % |
  | `sym_m9_136_can_5.jpg` | 0.89 | 0.86 | 1.16 | 1.17 | 22 % | 20 % |

  Winter Times Square: the cap seen from inside through the open end, its upper part; the side: the left part, upper half, free of the mist. The right part lies in it and is 8 to 10 % brighter.
  So look C is right in both rooms, and the can there is white in places because SYM's own light makes it so. SYM cuts off twice, the light at 1.0 before the times 2 and the
  colour at 255 after it [read in its vector program]; this can never reaches the first, and 2011 has the second as well.
* **2011 lights a weapon in the camera's axes, as SYM does** [measured, not read in its code]: with the room's lights turned with the camera (heading and tilt) Parking's lid end comes to 1.01 of
  the picture, 136's to 1.01 and 0.97, and 128's two changes come out right; with lights that stand still in the room 0.89, 1.08, 1.03 and a top that would change by 1.20. So the line's numbers
  are SYM's own at any camera, and the half turn (`Write` turns x and z) is right. Whether the men's light goes with the camera too: not looked at.

## 5. In the mod, and what is hard-coded

Data: the `light` line, the stage letters. In the code: which slot is free of the glow
(`light.cpp`). `src/sym/sym_effects.cpp`: the newspapers' rules and
the Plaza's kerb (room 122); its `glass` line is not used. Also there: the sweat's rows, times and acts, the flash's 24 and 16 updates (its
colours are in the `gim` line).

## 6. Tests

| no. | room, needs | do | proof |
|---|---|---|---|
| E1 | 127, 128, 129, then 133; rebuilt sets, `light.cpp` without de6a0dd8; y turned or not makes no difference to the rim | two bare-chested men in the open, camera at rest, same men in all four | skin edges in 127-129 as in 133, no white rim; log `HCTP's light on the wrestlers x2.00` |
| E2 | 129; rebuilt | look at the middle of the floor under the ceiling lights | the grating is drawn, the light pool lies over it |
| E3 | 128, `glass` lines out | stand by windows 247-249, untouched | **no** log line `panes are drawn see-through`; clear glass as in `game_sym128_outside_corridor.jpg`, with the lamps' white blotches |
| E4 | as E3 | whip a man into a window | `hits g247_N (type 46 ..): act 340`; the whole pane is gone at once, splinters fly, fade, **nothing** stands there after 1.5 s; the sound of glass |
| E5 | as E4 | leave by the gate and come back | no pane where it was broken |
| E6 | 136; rebuilt | the place of `game_sym136_mist.jpg` | the street and both men are clear through the shaft |
| E7 | 123, `glass` lines out | the train at the stop | its panes are see-through |
| E8 | 124 and 122, `hctp.txt` with the new heights, any build | look at a paper from the side, by a man's feet | it lies on the ground |
| E10 | 124, a set with `solid_pass` | the place of `s6_front_light_edges.jpg` | a small bright core at each subway lamp, no beam, no dark patch on the road |
| E11 | 125 and 127, the same | the little lamps on the ledge in 125, place (65, -14, -476); the grating in 127, (125, 0, -414) | the lamps without a grey pane round them; between the grating's bars one sees the pipes and the pit's floor, not black and not the void |
| E12 | 127 and 129, a set with `sym-lamps.patch` | still camera, 4 pictures over 1.5 s | the red light swells and fades |
| E13 | 122, the same | still camera at a lamp head, 3 pictures over 4 s | its glow changes colour |
| E14 | 127, the build with the spray | strike with the extinguisher | log `fighter N sprays from the nozzle`, `the spray hits fighter N: act 341`; white spray ahead of him |
| E15 | 127, build and set with 4.3 | whip a man into the alarm box `g257_17` | log `the room's light turns red`; room and men red until the shutter is open again, then exactly as before |
| E16 | 125 and 124, the same | 125: one man in the middle of the stage, one 39 beside him; 124: one before the entrance, one on the pavement | 125: blue light on one, red on the other; 124: the first brighter |
| E17 | 127, a set with sweat | two men fight; then the same with five men | drops from the hurt man's chest, log `effect row 230`; with five men none |
| E18 | any room | a man with move 4530 (Poison Mist) does it | 2011's mist is there |
| E9 | 122, the build with the wind | stand by the road until cars have passed on the near lane | papers slide away from the car and turn; log `g473_N blown by a car` |
| E19 | 123, a set with `p` on the solid models | two men in the open, then one by a wall; then a stock room and the ring | a shadow on the floor under each man; none missing or doubled in the stock room and the ring |
| E20 | 123, a set with `MIP_CHAIN` on | lid and sheet near and far, on the floor and in the hand | textured and grey at every distance, never flat black |
| E21 | done for 120, 122 and HCTP 30 (exe_m4) | - | the weapons' light is whole; the black comes from the textures' missing levels (4.7) |
| E22 | 136 and 124, a set and build with 3.2 | the place of `sym_m6_136_FAULT_light_beam_cuts_can.jpg`: a can, then a man, behind a passing car's beam; two cars side by side; the same spot without a car | can and man whole and a little brighter in the beam, never darker; **no light or car in the sky** (stacks), beam and body lit as in a single room's set; no hard edges where beams cross; the beam goes with its own car, none left in the air; brightness against one coat worked out |

**If E1 still shows a white rim:** run 127 once with `SVR2011_TEST_HCTP_LIGHT=0` (2011's own light). Rim gone: it is our light line. Rim still
there: it is not the men's light at all, and the search goes on in 2011's gloss and bloom.
