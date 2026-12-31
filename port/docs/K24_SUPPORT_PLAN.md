# WWE 2K24 as a Mod Maker source: moves, entrances, movies, songs, character models

Survey of 24 Dec 2026, after the weapons work (`K24_FORMATS.md`, `K24_WEAPON_MODMAKER.md`).
Every tool reads both games from the player's own folders. No file of either game goes into the
repository or into a download. Each line says **measured** (read from the files or seen in a run)
or **guess**.

Nothing in this document has been run in a game. Counts come from the archive listings
(`k24_cak.py list`), formats from file headers.

## 1. What is where in 2K24

| Kind | Path in the archives | Count | Format |
|---|---|---|---|
| Moves | `Animation/Acts/Basic/MotionArea_<from>_<to>.anims` | 125 banks | ANIM/TBUF, as weapons |
| In-match general | `Animation/animbanks/ingame/...` (strikes, grabs, reversals, dive, pin, tag ...) | 101 banks | same |
| Move data | `Animation/Data/MotionAreaData.jsfb`, `GameAnimData.jsfb` | 2 | JSFB, not read |
| Entrances | `Animation/Entrance/<n>.anims` + `<n>.adefs` | 1,456 + 2,057 | ANIM + adefs |
| Entrance staging | `Cutscene/<n>_cdef.jsfb`, `Cutscene/CutsceneAssembly/Entrance/` | 3,344 + 602 | JSFB, not read |
| Victory scenes | `Animation/Victory/<n>` | 2,829 files | as entrances |
| Movies | `Movies/**.bk2` (titantron 441, SS 1,683, Arena 478, others) | 3,345 | Bink 2 |
| Movie tables | `Movies/MovieRegistry.jsfb`, `SuperstarTronPackages.jsfb`, `ArenaTronPackages.jsfb` | 3 | JSFB, not read |
| Songs | `sound/music.pck`, `music_1.pck` .. `music_8.pck` (loose files, 1.9 GB) | 9 | Wwise package "AKPK" |
| Characters | `Characters/<id>_<name>/<attire>/<id>_Attire.mdl` + `.mtls` + `Textures/*.tex` | 452 folders | "MDL!" + .tex |
| Hair / cloth | `.hair_ywa`, `.other_ywa`, `.ycl`, `.hpl` beside each attire | | not read |

All of the above: measured from the listings.

## 2. Moves

**State, 25 Dec:** `moves_port.py` converts 2K24's moves (`k24_moves.py`; the layout is in K24_FORMATS.md, "Moves and
entrances"). Seen in the game: Stone Cold Stunner, Chokeslam 5 and Tombstone 1 to the landing, Back Elbow by an X press
with its hit. F-5 2 up to the spin (the throw not seen). Full Nelson Bulldog starts the wrong way round (cause open). Not
tested: Superkick, a grapple by the stick, dives, springboards, corner moves, sounds, damage, online. Not offered on the
Mod Maker's page yet. The points below are the plan as first written; missing 1 and 2 are solved.

- **Have:** the bank decoder (`k24_anim.py`, all 942 weapon clips and the taunt / strike / react /
  move banks decode: measured), the retarget to 2011's skeleton with one person or a pair
  (`k24_retarget.py write` / `pair`), finger reading, 2011 key writing, seen in a match for the
  microphone.
- **Missing:**
  1. Which clips make one move. A bank holds clip ids only (FNV-1a 64 of the lower-case name:
     measured). Names for the weapon banks came from `AnimSystem/ratanim.adefs`. The move banks
     have no .adefs beside them (measured: 0 in `Acts/Basic`), so the link move -> attacker clip
     + victim clip must come from `MotionAreaData.jsfb` or the move tables. Not read.
  2. The bank numbers (`MotionArea_00160_00162`) look like ranges of move ids: guess.
  3. The victim. 2K24's victim clips are made for its ragdoll: in the weapon pair the victim's
     pose on the mat was the clip's own and looked crumpled on 2011's skeleton (measured, picture).
     Each move needs a check of the victim's landing.
  4. 2011's move record: hit frames, damage, camera, sounds. Same answer as for weapons and for
     the other porters (`moves_port.py`): take them from a 2011 move the modder names as "like",
     time-mapped to the new length.
- **Output:** a move pack, the format `moves_port.py` already writes. No new game code expected
  (guess: move packs take any key).
- **First test:** one standing grapple, attacker + victim, as a move pack over a stock move.

### 2.1 The move table (read 24 Dec, files only)

- `MoveData/CAMMoveData.jsfb` (archive bakedfile02) is the move list: 13,625 records, 58 fields
  each. Field 0 = the move's name as shown in the game, field 1 = a number (u32). measured
- Field 1 is the move's **motion area**: for 12,577 of the 13,625 records it is one of the 9,642
  area numbers that have clip names. measured. Field 4 is a second area number in 9,953 records
  (meaning not known). Fields 2, 3 (64-bit) and the lists in fields 10, 33, 37, 38, 56 are not read.
- A move's clips are named `<area, 5 digits><letter><3 digits>`, for example `00161a000`. The
  names are in `AnimSystem/ratanim.adefs` (37,347 such names) and a bank id is FNV-1a 64 of the
  name, as for weapons. measured: all 17 clips of `MotionArea_00160_00162.anims` resolve.
- Letters counted over all names: a 23,643, b 12,652, c 643, w 179, p 117, d 89, g 20, q 4.
  Guess: a = attacker, b = victim, c / d = third and fourth person, w = weapon, p = prop.
  A simple strike or grapple has `a000` + `b000` only (three moves checked).
- The u16 table after the ids in a bank is the clip's area number. measured on one bank
- Bank reader fix: the id table starts on an 8-byte boundary (4 bytes of padding when the clip
  count is odd). `k24_anim.Bank` read shifted ids for such banks before. Weapons bank unchanged
  (942 clips, 868 named).
- **Solved 25 Dec** (was open: which bank file holds a given area): `Animation/Acts/Basic/MotionArea_<from>_<to>.anims`,
  all of them; see K24_FORMATS.md. What was written before: the 125 `MotionArea_<from>_<to>.anims` banks stop
  at area 15,820; the areas of ordinary moves are higher (three checked: 50,022, 50,671, 59,903).
  Many files under `Animation/CaeAdvanced` are listed by a hash instead of a name; the move banks
  are probably among them. Next step: an index of clip id -> bank over those files.

## 3. Entrances, single and tag

**State, 25 Dec:** `entrance_port.py` converts single entrances (`k24_entrance.py`). Seen in the game: Stone Cold's, played to
its end, feet right on the turnbuckle. About 36 more were converted from files only. Not done: ropes, props, face,
events, lights, the intro scene, the titantron, tag and manager entrances. Fault seen: one camera frame inside his legs.
The points below are the plan as first written.

- **Have:** the same decoder and retarget; 2K24's clips carry finger tracks (measured) and 2011's
  entrances take finger tracks (y2 / y3: measured in `HAND_POSES.md`), so the hands can be carried
  fully here, unlike in a match.
- **Missing:**
  1. The staging file (`<n>_cdef.jsfb`): which clip plays when, the cameras, the stops on the
     ramp and in the ring. Not read.
  2. Tag entrances: where they are is not found yet. Guess: own numbers in the same folders,
     with two or more people named in the staging file.
  3. Cameras and lights (`Cutscene_Light/`, camera tracks): not read.
  4. Path length: 2K24's ramp and ring distances against 2011's (the other entrance porters
     scale the walk; same job here).
- **Output:** an entrance pack as `hctp_entrance.py --pack` writes (move pack + create-an-entrance
  parts). Tag: as `svr10_entrance.py` / the tag porters do it.
- **First test:** one short single entrance without props, motion only, 2011's own cameras.

## 4. Movies

Owner: the Mod Maker chat (Main, 24 Dec), as for 2K24 props into rooms and weapons.

- **Format:** Bink 2 (`.bk2`). ffmpeg on this PC decodes Bink 1 only (measured: its decoder list
  has `binkvideo`, no Bink 2).
- **Route:** `port/tools/bink2_convert.py` (on main) with a decoder the player has installed.
  Mod Maker chat: it has worked on 41 samples.
- **Rule:** never a game's own `bink2w64.dll`. It is licensed to that game. No tool of ours calls
  it (an earlier draft of this section proposed that; it was never built).
- **Missing:** the three movie tables (which movie belongs to which superstar / arena), sound
  tracks inside the movies (guess: titantrons have none).
- **First test:** one titantron to a media pack, shown on the tron.

## 5. Songs

Owner: the 2K24 chat. Tool: `port/tools/k24_music.py` (`list [filter]`, `get <number or text> <out.mp3|.wav>`).

- **Measured on the files (25 Dec):**
  - The song list is `Audio/MusicList.jsfb` (bakedfile01): 562 records with number, owner
    (superstar, show, "Showcase BGM" ...), title and a kind byte (what the kinds mean is not read).
  - The sound is in the loose Wwise packages of `<game>\sound`: `music.pck` holds the sound bank,
    `music_1.pck` .. `music_8.pck` hold 521 streams (Wwise Vorbis, 2 channels, 48,000 Hz).
  - The link is the event name `Play_MUS_ID_<number>` (FNV-1 hash) -> action -> sound -> stream.
    548 of the 562 songs resolve; 14 have no event in this bank (not looked for elsewhere).
  - Decoding needs NO download: the port's own vgmstream-cli (Mod Maker Tools\vgmstream) decodes
    them. Two songs decoded to full-length, non-silent sound (2:12 for song 8).
- **Not checked:** nobody has listened. That song 8 really is "The Time Is Now" rests on the event
  name, not on an ear. The other packages (ra, lines, sfx, ssvo, crowds) are not read.
- **Output:** an .mp3 levelled like the other converters' themes; the Mod Maker puts it where its
  existing song import puts any .mp3 (entrance theme in a media pack, jukebox / user music).
- **First test:** the user listens to one exported song; then one as an entrance theme in a run.
- **Rule:** no song files in the repository or in a public mod pack by us: the tool reads the
  player's own game.

## 6. Character models

Owner: the 2K24 chat. Tool: `port/tools/k24_char.py` (`info`, `picture`, `obj`, `build`).

- **Measured on the files (26 Dec, 139 John Cena):**
  - A character is two models on one skeleton: `BaseModel/baseModel.mdl` (body, head, eyes, mouth;
    209 bones) and `<attire>/<id>_Attire.mdl` (clothes, pads, boots, hair, cap; 211 bones). They join
    by bone name. An earlier note said the base model had 118 bones and no legs: that was a reading
    bug (jiggle bones carry 32 more bytes); `k24_anim.mdl_bones` still has it and stops early.
  - Skin: after a mesh's vertex streams, u16 bone count, u16 P, vertices x P u16 bone numbers, 4-byte
    aligned, vertices x P u8 weights (every vertex sums to 255 on both models). Layout in the tool's
    head comment.
  - Textures: the .mtls names a colour map a material; the .tex files decode to pictures (DXT1
    colour, BC7 normal). Several archives hold the same texture in different sizes; the biggest is taken.
- **Built, not run:** `build` poses the model onto the 2011 template's rest pose (the PS2 converter's
  `pose`), names the weights by 2011 bones (helper bones fold into the bone they sit on), and hands a
  model.json to `svr11_build.py` (the FBX import's builder). Cena's default attire: 29,929 vertices,
  400 vertex pages (needs 2.1.6 or newer), report ok. A tool-drawn picture looks right; no game has
  loaded it.
- **Left out in this first version:** the eye's small overlays,
  cloth simulation meshes, normal maps (channel layout not read), the face shapes (2.9 MB after the
  head's skin, not read).
- **Body under the clothes, entrance gear (measured, built):** the attire's `HPL!` chunk lists, per
  detail level, the body vertices the clothes cover (by the per-vertex id stored after the skin), in
  two sets: 0 = as worn in the match, 1 = with the entrance gear on. Entrance gear = meshes whose
  flags have bit 0 (Cena: shirt, cap, towel). `build` drops a triangle when all three vertices are
  listed, and writes the gear as the builder's `entrance_gear` (entry kind 4). Cena: match model
  21,206 vertices / 293 pages, entrance model 26,115 / 352.
- **Face (user request 26 Dec: "translate the facial animations too"):**
  - Measured: 2K24 moves a face with SHAPES, not bones. The head is skinned to the head bone only;
    after its per-vertex ids come 375 shapes named by FACS units (au027_u jaw open, au045_l / _r
    blink, au001 / 002 / 004 brows, au012 lip corner up ...; "a__b" = corrections). Format decoded
    (`k24_char.shapes`, layout in its comment); checked: still vertices decode to 0, jaw open moves
    the chin 3.2 cm down and 1.6 cm back, blink moves the left lid at +x.
  - Built, not run: the 2K24 head gets 2011's face bones. Jaw share from au027_u (fitted as a turn
    about a hinge), eyelid share from au045, the fine bones (lip corners, brows, cheeks, nose) from
    the template's own head laid over it (eyes on eyes, mouth on mouth). Teeth, tongue (on 2K24's
    J_Jaw -> d_kuchi), mouth inside and lashes are in now. So 2011's own face animation should move
    the face. An offline try (jaw bone turned 14 degrees) opens the mouth cleanly; the blink try is
    not convincing (the pivot and angle were my guess): only a game run shows it.
  - Guess: teeth and mouth textures come from 2K24's shared set 00000.
  - Not done: 2K24's own face motion inside its move and entrance clips (which track drives which
    unit is not read; the clips are the Mod Maker chat's). It needs a table unit -> 2011 face bone
    motion, which the shapes above can give.

- **Hair (26 Dec, built, not run; tried on 369 Seth Rollins):**
  - Measured: a hair mesh's material has no colour texture. Its `g_comboMap` ("rai") holds red =
    root to tip, green = the strands (opacity), blue = strand id; the colour is the mesh's vertex
    colour (linear light) times a grey from `g_rootColor` to `g_tipColor`. Beards and brows
    (`M_Combinations`) are the same kind. `M_Hair_CS` is the hair mesh a second time (what for: not
    read) and is left out.
  - Built: one baked texture a hair mesh (its brighter-half mean vertex colour: a guess for the
    look; two-tone hair comes out one colour), drawn as cut-out, both sides.
  - Moving hair: 2K24's bone chains `Hair_bNN`, `Hair_bNN_00` ... become the builder's `hair_chains`
    (kami_bNN). 2011 moves 16 chains of 16 joints at most: the 16 the hair leans on most are kept
    (Seth has 23), the others' weights go to the nearest kept chain. The chain settings are the
    builder's stock line; 2K24's own hair physics file (.hair_ywa) is not read.
  - Seth: match model 44,097 vertices / 649 pages (hair alone 284), entrance 60,426 / 845. Inside
    the 1024-page limit, but heavy; a six-man with him is untested.
  - Builder fix needed for this (one line, `svr11_build.face_pivots`): with both a moved face and
    hair chains it raised IndexError on the appended chain nodes.
  - Lighter models (26 Dec, built, offline pictures only): 2K24 stores four detail levels per mesh.
    When a model is over `--max-vertices` (29,000) the tool steps meshes down a level in a fixed
    order (hair strands, beard, clothes, teeth ...), each level with its own hide list. Seth: match
    24,042 vertices / 453 pages (was 44,097 / 649), entrance 421 pages. Asuka 378 / 406, Alexa
    Bliss 422 / 457.
  - Fur (`FurShader`) has a real colour map: drawn solid with it (Seth's jacket is black now).
  - Hair of two or three colours (measured on Seth, Asuka, Alexa Bliss): the hair has no colour
    texture, the colour is the vertex colour times a grey ramp from root to tip. The tool fits a
    root and a tip colour per colour group (up to 3 groups; a group is kept when it is far enough
    from the others and holds 8 % of the hair), bakes one texture per group and splits the hair
    parts by group (`_c<n>`). The report lists the colours under `hair`. A guess inside it: the
    thresholds (0.12 colour distance, 8 % share); a smooth dye fade across the head becomes two or
    three flat groups, not a fade.
  - Not seen in the game yet: all of the above.

## 7. Order proposed

1. **Moves**: most is there already; the open point is the move -> clips table.
2. **Entrances** (single, then tag): same tools plus the staging file.
3. **Character models**: the largest job; skin weights first.
4. **Movies**: the Mod Maker chat, through `bink2_convert.py`.
5. **Songs**: waits for the user's answer on the decoder.

## 8. For the Mod Maker

Each kind gets a converter with the usual contract (`games | list | convert`, JSON on stdout,
progress on stderr) taking the 2K24 folder as the game. Until a kind's first test has passed in
a game, the Mod Maker should not offer it.

## 9. Arenas (survey 26 Dec, files only; user: "get ready to work on port over 2k24 arenas")

- **Where they are (measured on the listing and one arena):** 2K24 does not keep an arena in one
  file. It is put together from parts, all under `Arena/`:
  - `Main/<5 digits>/` (about 110 folders): the show's own set. E.g. `Main/00001/WWE18_01_RAW.mdl`
    (9.3 MB unpacked, one model: stage, trusses, LED frames, curtains, carpet; 22 materials) with
    its `.mtls`, `Textures/`, `collision/collision*.bdy / .idx` (play, AI and sound collision),
    `light/*.jsfb`, `Layout_light_NN.inst` (placed lights), `ibl/` (ambient light), and
    `<id>.jsfb` (the scene list: 92 KB, names light renderers; the rest of its fields are numbers).
    `Main/00321` is a backstage brawl area.
  - `Stadium/<name>/` (12): the building: seats bowl model (`NXT.mdl` ...), `Layout_*_chair.inst`
    (where the crowd's chairs go), lights, Havok collision (`havok/*.hkt`).
  - `Commonness/<kind>/<item>/` (about 18,000 files): the shared parts an arena picks: Floor, Apron
    (238), Titantron (hundreds of items, named by show: `00006_NXT`, `00009_WrestleMania30`),
    Minitron, Barricade, Header, Wall_L / Wall_R, Ceiling_Lighting, LED posts, Turnbuckle, Ring_Mat,
    Corner_Post, Rope, Stairs, Commentary_Seat, Skydome, Curtain.
  - `Match_types/` (Ladder, Cage, Chamber, HIAC, Wargames, Cell): the gimmick structures.
  - `Audience/` (top level): the crowd people as models.
  - `Arena/ArenaData.jsfb` (bakedfile02, 67 KB): the arena list. Its strings are hashed: which
    Main set, stadium and common parts make one arena is NOT read yet. Arena display names: not found.
- **What reads today:** `k24_weapon.read_mdl` reads the RAW set's model (no bones: `k24_char.read`
  refuses it, it wants a BONE chunk). `.mtls` and `.tex` read as for characters. `.inst`, `.bdy /
  .idx`, `.hkt`, the lights and `ArenaData.jsfb` are not read.
- **How it would go into 2011 (the PS2 arena route, `ps2_arena.py`, proven on ten PS2 games):** a
  2011 host arena keeps its ring, crowd, tables, lights, cameras and light zones; the host's
  dressing (model ids 0-899) is replaced by the other game's models as JBOY; a flat visibility
  tree; collision from the source if readable, else the host's. Limits known from the big-arena
  work: about 130,000 vertices and 17 MB an arena file, models under about 430 KB each unpacked.
- **Order proposed:** (1) one Main set alone on the RAW host (stage and ramp in place, scale and
  axes right, textures); (2) the arena list, so a 2K24 arena's parts are picked by the game's own
  table, not by hand; (3) stadium bowl, thinned by 2K24's own detail levels; (4) titantron and
  apron pictures; (5) collision (ramp and stage heights); (6) lights. Crowd stays the host's.
- **Open before any work starts:** who owns it (the Mod Maker chat has the PS2 arena converter and
  the 2K24 props; I have the 2K24 readers) and its place after 2.3.0: asked Main.
- **The arena list, first reading (26 Dec, owner now: the 2K24 chat, by Main):** `ArenaData.jsfb`
  is one vector of 193 records of up to 107 fields. Field 1 = the arena's number, and it is the
  `Main/<number as 5 digits>` folder (96 % of the values are such folders); fields 5 and 99 are
  Main numbers too (which set is drawn; a parent arena: guess). Fields 18 and 60 are 32-bit
  numbers with 6 and 9 different values (stadium? gimmick?: guess); they are NOT FNV-1 / FNV-1a /
  CRC-32 / CRC-32C of any Stadium, Match_types or Global folder name in any case. Eight fields
  are 64-bit numbers (645 different): not FNV-1 / FNV-1a 64 of any Arena path or name. The small
  fields (6, 7, 38, 40, 52, 63, 64 ...) fit numbered Header / Minitron items of `Commonness`, but
  with so few values that it proves nothing. So: set by number is known; stadium and shared
  parts by table are still open. The numbered `Commonness` items look like Create-An-Arena parts.

### 9.3 First set built (26 Dec, files only, no game)

`tools/k24_arena.py` (`info`, `build <2K24 folder> <arena number> <2011 game folder> <out arena.pac>
[--host 1] [--max-texture 512] [--tone 0.6] [--picture out.png]`) builds one show set, Arena/Main/<n>/,
on a 2011 host arena the PS2 arenas' way. It calls ps2_arena / arena_port / hctp2jboy unchanged.

- Measured: an arena's set model has no BONE part and one detail level; `k24_char.read` takes it.
  2K24 and 2011 share the arena axes (up = -Y, stage on +Z; 2011's RAW titantron sits at z +224..354,
  2K24's RAW stage at +327..372 after scaling); 2K24 is in cm, 2011 in 10 cm: scale 0.1, no turn.
- Arena 1 (WWE18_01_RAW): 95 meshes, 182,747 vertices, 93,360 triangles in 2K24; 98,355 vertices after
  joining equal ones. Built: 15 models, 70 meshes, 98,373 vertices, 17 textures at 512; biggest model
  392,636 bytes; file 8,079,360 bytes (host bg01 9,637,888). Against 2011: 106 meshes with the host's
  ring (a stock arena 446, limit 900); dressing vertices 98,373 (stock 65,450, about 130,000 have loaded).
- Guesses, to be judged in the game: vertex colour (a flat grey, `--tone`; 2011 bakes light there),
  textures opaque unless the alpha is a clear cut-out, movie screens on `titantron_movie` with the
  first UV set, model flag line `n` for every model.
- Missing: the floor, stands and building (2K24's Stadium and Commonness parts; which belong to an
  arena is still not read), 2K24's collision (the host's stays), lights, normal maps.
- The tool picture is flat-shaded (texture average colours), a shape check only.

### 9.4 Which parts make an arena (26 Dec, measured, files only)

- The 64-bit numbers in `Arena/ArenaData.jsfb` and in the definition files are FNV-1a 64 of the
  lower-case file path with forward slashes (`arena/stadium/fleetcenter_new/fleetcenter_new.jsfb`);
  a folder is hashed with its closing slash. 323 of ArenaData's numbers were named this way: the
  select picture `ui/assets/textures/arenas/arena_<n>.tex`, the collision
  `environment/gameareacollisions/gameareacollision_arena_<n>.jsfb`, and the arena's definition.
- The assembly table is `Environment/ArenaDefs/ArenaDefinition_<n>.jsfb` (251 files, one an arena, a few
  hundred bytes): a list of path hashes naming every part.
- Arena 1 (the RAW set WWE18_01_RAW) is made of: stadium `Arena/Stadium/FleetCenter_New` plus
  `Arena/Stadium/FleetCenter_Ads`; shared parts Commonness `Fence/Modern_2017`,
  `Floor_Mattress/Modern_RAW`, `Barricade/RAW2017_NEW`, `Ceiling_Lighting/Modern`, `Skydome/Sky_Black`;
  `Arena/Global/Ring_Default.jsfb`; crowd `Audience/AudienceDefs/Crowd00.jsfb`; props
  `Environment/PropsSet/PropsSet_RAW_2019.jsfb`; its own set, textures, lights and ibl in `Arena/Main/00001`.
- Arena 726 (the current RAW, set WWE22_RAW2021) uses the same stadium pair, with Commonness
  `Titantron`, `Header`, `Floor`, `Wall_L`, `Wall_R` of `00061_RAW_2021`, `Barricade/Modern_LED`,
  `Floor_Mattress/Smackdown_2020`, and the ibl of Main/00701.
- Arena 1 has a definition but no record in ArenaData (not selectable in 2K24's menus; 186 of the 193
  records name a Main folder).
- FleetCenter_New holds one model (3.1 MB packed), its chair model and chair layouts (`.inst`), 53
  textures, collision and lights. Not read yet: the stadium's `.jsfb` variants (full crowd, empty seats,
  banners), the `.inst` layouts, and the size of the stadium against 2011's limits.

### 9.5 The whole arena built (26 Dec, files only, no game)

`k24_arena.py build` now reads the arena's definition and takes every Stadium and Commonness part with
the show set (`--set-only` for the set alone; `--budget`, `--crowd host|none`).

- Measured: every part's model is already in its place (no part needs moving). Arena 1 whole: show set
  98,355 vertices, stadium FleetCenter_New 282,521, fence 82,316, ceiling lighting 69,738, barricade
  31,763, floor mat 4,811, adverts 1,759: 571,263 vertices, 554,564 triangles (equal ones joined).
- Thinning (own code, no library): vertices are joined on a grid that grows with the distance from the
  ring (2.5 cm at the ring, 11 cm at 50 m for this arena), searched until the arena has 120,000
  vertices. Far ironwork and trusses lose detail first.
- Built: 19 models, 193 meshes (229 with the host's ring; stock 446, limit 900), 119,628 vertices,
  199,998 triangles, 55 textures at 512, biggest model 383,068 bytes, file 11,075,584 bytes (host bg01
  9,637,888; limit 22,020,096).
- Left out: models named `*_SPM` and the seats (`*chair*`, laid out by `.inst` files, not read), the
  props set, the sky, 2K24's crowd, 2K24's ring (the host's ring stays).
- Open, for the game to judge: no crowd (the host's crowd stood where the host's stands were, so it is
  emptied); collision is the host's (2011's is a list of wall quads, 130 for RAW; 2K24's `.bdy/.idx`
  are not read), so the walkable ramp is 2011 RAW's, not 2K24's longer one; lights are the host's;
  how the thinned trusses look from the ring cameras; the guesses of 9.3.

### 9.6 Collision and seats (26 Dec, files only, no game)

- Collision, measured: 2K24's `collision/collision.bdy` is 2011's own format (the "HMD " file: u32 count,
  96-byte records of 23 floats and a u32 surface kind; a 3x4 frame, three corner points in the plane),
  in cm. Its surface kinds are 2011's (0xFFFFFF, 0xF5, 0xD7, 0x900, 0x10900, 0xA0000, 0xB0000, 0xC0000),
  plus three no stock 2011 arena has (0xFFFF05, 0xFFFF11, 0xFFFF12; 27 arenas read).
  `k24_arena.py` now writes the show set's collision into both of the host's pairs (995/996, 997/999),
  lengths scaled by 0.1, index rebuilt by `svr08_stage.index_build`; records of the three unknown kinds
  are left out. Arena 1: 385 surfaces kept, 77 left out (`--host-collision` keeps the host's).
  A guess until a game run: that the kinds mean the same in both games, and that nothing walkable was
  among the 77.
- Seats, measured: a `.inst` layout is `INST` + chunks TEXT (names `AP_ROOT_<n>`), INST (u32 count, then
  a 3x4 matrix of 12 floats an instance, translation in the fourth column, cm), GRP!, END!.
  FleetCenter_New: 296 floor chairs, 981 in `Layout_Arena_chair`, more in the stadium layouts. Not
  built: every chair as its own model copy would be far over the vertex budget; a flat stand-in a
  chair is the likely way, to be decided after the arena has loaded once.
- Main, 26 Dec: the arena runs only on exe_m14 or later (the stage heap is 6 MB and nearly full; a
  full one crashed on load before m14). Note the log's "the stage's heap has N of 6112 KB in use".


### 9.7 Seats, materials, textured pictures (27 Dec, files only, no game)

- Seats, measured: a stadium's table (`fleetcenter_new.jsfb`) names a chair model and, after it, the
  `.inst` layout that places it: `Arena/Global/arena_chair` with `layout_stadiumfloor_chair` (296) and
  `Arena/Global/stadium_chair` with `layout_stadium_chair` (13,565). The other layouts in the folder
  belong to the stadium's other tables (full crowd 18,085, low attendance, barricade, arena chair).
  A chair model is one mesh a detail level (the coarser copies are meshes of the later levels only:
  `k24_char.read` now takes them and marks them `first_level`).
- Built the 2011 arenas' way (stock RAW: `stand_chair0/1` strips): chairs side by side are chained into
  rows; a row is one flat strip of the chair's front view at its back rest and one of its view from
  above at its seat, the picture repeated once a chair, bending only where the row bends. The two views
  are drawn by the tool from 2K24's chair model into one 128 x 512 cut-out picture a chair kind.
  Arena 1: 13,861 chairs as 1,216 rows, 10,228 vertices. The rest of the arena is thinned to what the
  seats leave of the budget (109,700; grid 14 cm at 50 m, was 11).
- Materials, measured in the `.mtls` of arena 1's parts: `t_BRDF` 53 (colour + bump picture; HSV change
  and UV scroll all 0), `t_IlluminationMask` 8, `T_Movie_Mask` 6, `t_Translucency` 2, `t_BRDF_VS_OPT` 1.
  - `t_IlluminationMask` is "lit by itself", not a light proxy as 9.3 had it: the ads, the exit signs
    and the stadium ceiling were left out by mistake. Now drawn: at full brightness where the mask is
    plain white (ads, exit signs: 31 parts), as a plain lit surface where it has a mask picture of its
    own (the ceiling). Only the one without a colour picture (the LED bake proxy) is left out.
  - `t_Translucency` (glass of the boxes, the fence grille): the colour picture's alpha is kept; soft
    alpha goes to models of their own with 2011's flag `s` (1 model: the glass), a clear cut-out stays
    a cut-out (the grille).
  - The banner ring (`Stadium/fleet_center_single_banner`, named by the stadium's table from another
    folder) is now taken: a movie screen, on 2011's tron video.
  - Not carried: bump, roughness and metal pictures (2011's own arena models name a second `_n`
    picture a mesh; `hctp2jboy.convert` writes one: a change for its owners, not made here); vertex
    colours (2K24's are white on most meshes, a mask on the mat, 0 on scattered vertices: not baked
    light, so the flat `--tone` stays).
- Textures: 2K24's colour maps of these parts are 512 or less for 53 of 66, 1024 for 11, 2048 for 2; a
  stock 2011 arena's are mostly 256. The 512 limit stays.
- Pictures are now textured (the tool's own small renderer, three views: stage, stands, floor chairs).
- Built: 20 models, 210 meshes (246 with the host's), 119,930 vertices, 64 textures, file 11,268,096
  bytes. Guesses for the game, new: how repeated chair pictures look at a distance, the glass with
  flag `s`, full brightness of the ads against 2011's lights.

### 9.8 Ringside chairs, the crowd, arena animation (27 Dec, files only, no game)

- "Missing textures", checked: every drawn surface of arena 1 has its colour picture (70 materials
  listed with picture, size and mean colour). What looked missing in the tool picture: the arena floor
  (two triangles of 80 m, dropped by the picture where they pass the camera: now cut instead), the
  movie screens (a flat blue in the picture; the tron video in the game), and parts not carried:
  2K24's ring (the host's ring stays), the props set, the sky.
- Ringside chairs: the barricade part's table also names `arena_chair` + `layout_barricade_chair.inst`
  (724 chairs). Seat layouts are now taken from every part's table: 14,585 chairs in all, 1,610 rows.
- The crowd, measured on the 2011 side: the far crowd (about 10,600 seats) is a seat list inside the
  game, the same in every arena (`src/crowd_off.cpp`, report f3dd4f); the arena's packs 0x4E20 / 0x4E2A
  hold the people models, the ringside seat tables (rows at fixed places round the 2011 ring) and area
  quads. So no arena file can seat 2011's moving crowd in 2K24's stands; that takes game code (a seat
  list read from the mod: 2K24's seat places are known, 16 bytes a seat in the game's buffer).
- `--crowd flat`, a still stand-in from files alone: 2K24's audience models (`Audience/Man_00` ...;
  A-pose, arms lowered by the tool through their skin weights) drawn as front views, eight in one
  512 x 256 cut-out picture; one more strip a seat row, a person a chair, each row starting at another
  person. 2K24 colours crowd clothes at run time from `AudienceTextureParameters` (the pictures are
  white): the tool gives shirt and leg colours of its own. 6,690 vertices; the arena with it: 118,636
  vertices, 11,122,688 bytes (`out/arena00001_crowd`). It needs the manifest lines `crowd=0` and
  `crowd.far=0`, or the game's far crowd floats in 2011 RAW's bowl shape.
- Arena animation, surveyed (not converted):
  - 2K24: the set's moving lights are models `light_NN` (3 bones: root, pan, tilt) placed by
    `Layout_light_NN.inst` (arena 1: 207 fixtures in 7 layouts) and listed in `light/lightObjects.jsfb`
    and `light/LightGroup.jsfb` (207 names `E_Fspot<n>`). They are driven by `LightShow/`: 1,057
    `Chases/chaseNNNN.jsfb` (1.8-5.8 KB, tag `Pres`), `Scenes/lightshowscenes.jsfb` (442 KB),
    `lightshowbase.jsfb`, 35 post-process files. Crowd motion is `Audience/Animation/Yra*.bin` (8.5 MB).
    Arena models have no bones and no motion of their own; `.hkt` files are physics.
  - 2011: an arena's light sets are entry 0x7530 (keyed position, rotation, colour; sets 50-59 are the
    moving crowd lights) and its object motions 0x7531 (a 29-byte record a frame: place, turn, size)
    that swing the beam models flagged `m(n)`.
  - The way: fixture places -> beam models with `m(n)`; a chase -> keys of 0x7531 (pan, tilt) and
    0x7530 (colour). First step: read a chase (a flatbuffer without its schema) far enough to get
    pan, tilt, colour and time per light group. Not started.

### 9.9 The game's far-crowd seat list, as read (27 Dec, from the recompiled code only; no game, no code)

For the later game-side piece (Main: after 2.3.0, on this branch): a mod's own seats in place of the
stock ones. Read from `sub_821809F8` (a section's draw) and `sub_8217DCE8` (the per-frame pass).

- `0x82D61290` is not the seat list itself: it is two copies of a per-frame block of `0x1E00C` bytes
  (`0x82E35380` says which copy, flipped once a frame). A block:
  - `+0`  pointer to the seat records: 16 bytes a seat, section `s` at `+ s * 0x3000`;
  - `+4`  pointer to the 20 counts (u32 a section);
  - `+8`  pointer to a float a seat, section `s` at `+ s * 0xC00` (written every frame from
    `sub_82178A18(stage, section)`: one value for the whole section);
  - `+0xC`     u32 a seat, section `s` at `+ s * 0xC00`: its detail level this frame (0-2);
  - `+0xF00C`  u32 a seat, same layout: flags this frame (`0x20000000` / `0x40000000` from the in-view
    test `sub_821784B8(record)`, `0x80000000` copied from bit 31 of the record's word `+12`; a seat
    with either of the top two bits set is not drawn).
- The limit, measured from that layout: 20 sections x 768 seats (0x3000 / 16, 0xC00 / 4; the loops end
  at 0x3C000 and 15360) = 15,360. The stock list uses 531-533 a section (about 10,650): "10,600" is
  what stock fills, not the room there is. Not read yet: how big the block behind pointer `+0` is
  allocated (if it is 20 x 0x3000, all of 2K24's 14,585 seats fit; if it is sized to the stock count,
  10,650).
- What the far-crowd code reads a seat: the 16-byte record as a whole goes to `sub_821784B8` (in view
  or not) and to `sub_82177A00(record, float, (word +12 >> 15) & 0xFFFFFE00)`, which makes the seat's
  matrix; word `+12` bit 31 is a flag. So a record is most likely a place (three floats) and a packed
  word (heading and kind): the field meanings are NOT read yet. A section is one person model in
  three detail levels with one texture (`stage + s * 28 + level * 560 + 776 / 780`), so sections are
  "who sits there", not places.
- Not found yet: who fills the records and the counts (no other function in the crowd's code range
  names `0x82D61290` directly; the pointers at `+0` / `+4` are set elsewhere). The arena's `0x4E21`
  (FPZd + 5 small tables, 3 KB) is not it.
- Which 2K24 seats: if the room is 15,360, all 14,585, dealt out to the 20 sections in turn along
  each row (so every section's people are spread over the whole bowl, as stock) at 730 a section. If
  it is the stock count, the 10,650 nearest the ring: the floor and ringside chairs first, then the
  stands row by row from the bottom (the top rows of the upper tier go).
- First game-side step when code is allowed: log pointer `+0`, the counts and one section's 16-byte
  records in a stock arena (one run), to settle the record's fields and the block's size. The still
  crowd (`--crowd flat`) stays the fallback.

### 9.10 One LightShow chase decoded (27 Dec, files only)

- `tools/k24_jsfb.py` reads a `.jsfb` (FlatBuffers) without its schema: tables, vectors, texts and
  numbers by size and by what an offset points at (kinds it cannot prove are marked `?`).
- `LightShow/Chases/Chase0012.jsfb` (4,584 bytes, tag `Pres`), all of it:
  - field 0: 4 lists (25, 12, 4, 4 entries). An entry: a key of up to three small numbers (which
    lights: `(1, 2)`, `(3, 4, 1)`, `(11)`; the fourth list uses 100-102), two tables left at their
    defaults, and a list of one scene number.
  - field 1: 4 palettes of 46 colours (three bytes: red, green, blue), e.g. slot 7 = (44, 146, 0),
    slot 10 = (215, 215, 215).
  - nothing else: a chase holds no times, angles or motion of its own.
- Every scene number of the chase is found in `LightShow/Scenes/lightshowscenes.jsfb` (tag `Scen`,
  2,349 scenes: 359 with small numbers, 1,990 with 32-bit name hashes). A scene: its number and a list
  of steps, a step being four tables and a few numbers (seen: `15, 30, 240` in the third table, a
  byte `6` / `18` in field 6). What those mean (pan, tilt, speed, which palette slot) is not read yet.
- `lightshowbase.jsfb` (tag `Ligh`): 123 records numbered from 100, small numbers each (likely which
  chase plays when); not read further.
- So the chain is: show table -> chase (which lights do which scene, with which colours) -> scene
  (the motion). Next, when asked: the scene's fields, then one scene baked to 2011 keys (0x7531 pan
  and tilt, 0x7530 colour). Nothing is converted yet.

### 9.11 A LightShow scene's fields (27 Dec, files only)

- Decision, user 27 Dec: the 2K24 work goes into 2.3.0 (Main told; Main names turns and slots).
- Reading rule fixed: one table cannot tell the number 12 from an offset of 12, and the first tally
  followed false offsets. `k24_jsfb.py --schema` now types a field from all tables of its kind at
  once (an offset only where it is a multiple of 4 landing on a table, vector or text in nearly all).
  2K24's program holds no field names (searched: none of tilt, strobe, dimmer, gobo, chase), so the
  layout below is measured and the meanings are told from the values.
- `lightshowscenes.jsfb`, measured over all 2,349 scenes / 6,882 steps:
  - scene: field 0 its number (small, or a 32-bit hash), field 1 its steps (1 step: 1,122 scenes;
    2: 500; up to 22).
  - step: four tables A, B, C, D (always there, mostly partly empty) and three plain fields:
    - A: 0 a byte, always 1 (230 steps); 1 a whole number (6,248 steps: 20, 10, 30, 2, 4, 6, 40, 12,
      15, 60, 64, 5 ...); 2 a whole number (169: 30, 15, 90 ...).
    - B: 0 a byte 1 (566); 1 a whole number (750: 32, 10, 2, 40, 15, 8 ...); 2 a float (42: 1.2,
      2, 1.5, 1.3).
    - C: 0 a byte 1 or 2 (3,251); 1 and 2 whole numbers (about 3,000 each: 25, 15, 10, 5, 30, 50,
      80, 120); 3 a whole number (3,389: 240 in 2,226, then 180, 150, 350, 50, 30, 220, 400).
    - D: 1 a whole number (1,774: -20, 322, -40, 20, -60, -140, 45, -90, -170); 2 (422: 60, 16,
      180, -50); 3 (153: 326 in 123).
    - field 4 a whole number (223: 0, 150, 250, 350, 200, 500); field 5 a float (38: 1.5, 1.3, 1.2,
      2); field 6 a byte (6,697 steps, 45 different values, 6 the most common).
- Meanings, by the values (guesses until one is seen against 2K24 running):
  - steps are played one after the other and loop; A.1 = how long the step lasts, in frames (scene
    101: 8, 16, 8, 16 ...; another: 5 x6 then 30, 150); A.2 = a fade time.
  - field 6 = the colour: a slot of the chase's palette (45 values seen, a palette has 46 slots;
    scene 101 alternates slot 2 with 1, 3, 5). This one fits best.
  - D = where the light points, in degrees (D.1 tilt, D.2 pan: -170 .. 322).
  - C = a swing about that aim: C.0 its shape, C.1 / C.2 how far each way in degrees, C.3 one
    round in frames (240 = 4 s at 60).
  - B = a flash: B.1 its rate; field 4 = brightness in percent; the floats = a multiplier.
- A chase entry, as `--schema` shows for chase 12: key bytes (up to three), table 1 and table 2 with
  an occasional small byte (5 and 4 of 45), one scene number.
- To settle the guesses: a 2K24 screen recording of one entrance whose chase is known, or the user
  judging one converted scene in 2011. Not converted yet.

### 9.12 One scene baked onto 2011's moving lights (27 Dec, files only, no game)

- 2011's moving lights, measured in stock RAW's 0x7530 (little-endian; the note of 13 Oct had the
  key right, my first read used the wrong byte order): light set 20, channels 50-55, 241 frames. A
  key is 25 bytes: u8 = frames run through to the next key (0 when the next frame has one; set 107
  keys every second frame with 1), three floats = where the light falls x 100, three s16 turns
  (never changed: -90, 0, -90), three u16 = colour x 4096. The last key stands behind a 3-byte event
  `82 01 00`. Stock tracks move the place (paths of about 140 units) and run the colour round.
- `tools/k24_lights.py`: `find` (187 of the 2,349 scenes have a swing in every step and three colours
  or more; each with a chase that uses it), `show`, `bake`.
- Baked: scene 1503422526 as chase 66 uses it: three steps of 60, 60 and 40 frames, swing 15 / 15
  degrees, one round in 240 frames, colour slots 8, 12, 13 = (0, 235, 224), (100, 40, 10),
  (50, 10, 90) of the chase's first palette. Each of the six stock moving lights goes round the
  middle of its own stock path; 481 frames, a key every 4 frames and one either side of each colour
  change (130 keys; the six tracks are 21,018 bytes, stock's 27,224: no more stage memory).
- Kit: `F:\SvR2011 2K24\out\arena00001_lights\arena.pac` (11,198,464 bytes) = `arena00001_full`
  with only entry 0x7530 changed, and in it only set 20's channels 50-55 (checked by reading back).
- Guesses the game run settles (all marked GUESS in the tool): A.1 = frames at 60 a second; field 6
  = the palette slot, and palette 0 of the four; C.1 / C.2 = degrees, drawn as a path of
  150 x tan(angle) units (2011's moving lights have a place, not an angle); shape 1 = round;
  C.3 = frames a round; whether set 20's lights show at all in a plain match on this arena (they
  are 2011's crowd lights). One scene only until it has been seen.

### 6.x A 2K24 body on 2011's motions: where the root is and how long the legs are (27 Dec, files only)

- The fault (seen in the Mod Maker's idle stance, Cena with "tiny black feet"): the build set the model on
  2K24's `J_Hips` at 10 cm a unit. Against stock ch104: 2011's root is the point between the hip joints
  (`J_Hips` lies 0.71 units above them) and 2K24's shin is longer (4.85 against 4.35). The soles were 10.86
  under the root, stock's 9.42: he stood 14 cm under the floor and only the shoe tops showed. The shoes
  were never missing (2,558 vertices, bound to foot, toe and shin).
- How 2011 poses a body (`ymbs_retarget.pose`, the game's rule as the Mod Maker's preview builds it): its
  main motions (YMBs: stances, grapples) do not turn the limb bones. Ankles and wrists are put on targets
  given from the root, and a limb is bent as two EQUAL parts, each as long as the hip-to-knee (shoulder-
  to-elbow) distance. Stock: thigh 4.35 = shin 4.35, upper arm 2.81 = forearm 2.82. So a ported body
  needs the root at the hip joints, thigh = shin = the template's, and a foot as high as the template's;
  its overall size matters little. 2K24's arms are stock's already (2.82 / 2.81).
- `k24_char.py build --fit legs` (now the default): the body at 2K24's size on the hip joints; thighs and
  shins drawn along their bones to the template's lengths (Cena: thigh x0.996, shin x0.897); the foot made
  as high as the template's, by 15% at most (Cena's sneakers: x0.85, the sole then 0.3-0.5 cm under the
  floor). `--fit size` (the first cure, kept to compare): the whole body x0.927.
- Both laid over ch104 with the game's pose rule, five keys (idle 20400 x10; lock-up 21100 both people;
  21201 both people), differences to stock in units of 10 cm:
  - legs: knees within 0.03, soles +0.03 in all five; wrists equal; neck 0.5-0.6 lower, shoulders
    0.04-0.9 lower and 0.27 wider (2K24's trunk).
  - size: neck 0.9-1.1 lower, shoulders 0.3-1.1 lower, knees up to 1.0 off, soles 0.2 under the floor (its
    thigh 4.05 and shin 4.49 stay unequal). With height= 1.08 the trunk is the legs fit's, but the
    soles come 1.1 under the floor if the game stretches only the skeleton (not known).
  - So `legs` is the one for the test game (kit `k24_cena_b`; Seth rebuilt the same way); `report.json`
    gives `fit`, `legs` (the shares) and `height` 1.0.
- All 508 different attire models of the 452 characters read once (62 s): none refused. 23 attires have
  more bones than their base model (skirts, coats, long hair; up to 421 against 211): the extra bones
  fold into the nearest 2011 bone, so that cloth is stiff for now. They are the ones whose
  `char_sweep.txt` line says "own bones" above 0 (`F:\SvR2011 2K24\out\char_sweep.txt`).
- Arenas: `k24_arena.py list` (number | the set's model name | stadium; 106 arenas with a show set; the
  files hold no show names by number). Most definitions name only the set folder's preload table, not
  the model: the set is now taken from that folder (arena 726 and the like could not be read before).
  The build prints `manifest: crowd=0` and `manifest: crowd.far=0` when the crowd is none or flat. One
  whole build of arena 1 with `--crowd flat` and pictures: 390 s, 905 MB peak, one core.

### 9.13 The far crowd's logging run, prepared (27 Dec; no code yet, for the build turn after m22)

What 9.9 could not read from the code: who fills the seat records, how big their block is, what the 16
bytes of a seat mean. One test aid settles all three; it reads only.

- The aid (debug suite only, `SVR2011_TEST_CROWD_SEATS=<folder>`), in `crowd_off.cpp` beside the hook of
  `sub_821809F8` it already has: the first time a section is drawn in a match, and once more 600 frames
  later, it writes
  - one log line: the block index (`0x82E35380`), the three pointers at block `+0` / `+4` / `+8`, the 20
    counts, and for pointer `+0` the 16 bytes before it (the heap's own header, if it has one: the
    block's size);
  - one file `seats_<arena>_<n>.bin`: 20 x 0x3000 bytes from pointer `+0` as they are (245 KB), and the
    20 counts. Records past a section's count show whether the room is really 768 (zeros or old data)
    or the next thing in memory.
  - a watch for the writer: `sub_8217DCE8` only flags seats, so the aid also logs, once, the first
    100 calls of `sub_82177A00` (record, float, word) with their caller: its other callers are where
    records are read, and the one that writes them is a caller of those.
  The earlier aid `SVR2011_TEST_PLACED_CROWD=log` (branch float-f3dd4f, never merged) logged
  "crowd seats:" from the same buffer: reuse its reader if Main still has that branch.
- The runs, hidden and muted as always, a plain one-on-one, stock people, crowd on HIGH:
  1. stock arena 1 (RAW), no mod: the reference file;
  2. a stock arena with another bowl (WrestleMania): equal files = one list for every arena, as f3dd4f
     found; different = the list follows the arena after all, and the plan changes;
  3. `arena00001_full` (no crowd, `crowd.far=0`): the section must not be made at all (no file): the
     check that the switch the still crowd relies on works on this kit.
- Read offline from the two files: the record's fields (three floats and a word is the guess: a seat's
  place should fall in rows, 10 cm units, and the word's top bits should group by row or side), the
  true room a section (768?), which sections sit where.
- Then, in the same build turn or the next: a mod's seat file (the arena row writes it from 2K24's
  14,585 chair places: place, heading, 16 bytes a seat in the game's own layout) copied over the list
  when the match's arena is a mod with `crowd.seats=<file>` in its manifest; counts set; nothing else
  touched. Online: the file is part of the mod both sides have.

### 9.14 The microphone on main's mechanism (27 Dec, written and syntax-checked, not built)

- Branch `k24-weapon-ring` from main 7b98153f, one commit (8e9e8de1): `K24_WEAPON_REBASE.md` carried
  out. In `superstar_mods.cpp` main's "is it a room's weapon" became a number (`OwnXOf`: 0, a room's
  `0xC0 | type`, or a weapon mod's private x 128-191); `SetNow.own`, `ManPlays.key`'s low byte,
  `RingWeaponOwn` and `RingWeaponX` carry it; the two gates open when a weapon mod of the type has a
  set. Carried as they were: `weapon_motions.cpp/.h`, the `motions.txt` reader in `move_packs.cpp`.
  Not carried: the old setter code and the hit-data / sound aliases (the number no longer reaches the
  game's fields).
- Read for the rooms: with no weapon mod that has a set, `WeaponMotionType` is false and
  `WeaponMotionX` is -1 everywhere, so every answer is 0 or `0xC0 | type` exactly where it was true or
  false before; the rooms' log lines are unchanged.
- Checked: NDK syntax check of `superstar_mods.cpp`, `move_packs.cpp`, `weapon_mods.cpp`,
  `weapon_motions.cpp`; `hook_check.py`: 914 functions, none twice (no new hook). Not checked: the
  Windows compiler, and anything in a game.
- 27 Dec, after Main read 8e9e8de1: as it stood the microphone would never have played its own motions.
  `WeaponMotionX` asked `WeaponModId(folder)`, which on main answers for a backstage row only (0 in an
  ordinary match); on the old branch it had looked through the player's mods. Cured in 5b75d709: the
  weapon is told by its number as the match has it, `PlayersWeaponIs(id, folder)` in `weapon_mods.cpp`
  (`WeaponOn(g_set, id)`, not a room's own, this folder). `g_set` is written at each match's weapon load
  (`sub_8227ED88`), before any motion of that match is searched; it stays -1 with no rooms installed.
  Other calls the carried code leans on, compared between the old base f382926b and main: `ReadEntry`,
  `ReadToc`, `FileStamp`, `ContentStamp`, `P2POnlineMode`, `struct Packs`, `struct TocEntry` are the
  same text; `struct Motion` gained `moved` (null for a weapon mod's motions: the id-moving code skips
  them); `WeaponMods()` changed but is not called by this code.
- The kit's rule: a microphone run FAILS if the log has no line
  `[svr2011] weapon motions: a weapon mod of type <N> plays its own motions under x <M> (first <id>)`.
- The crowd's logging aid is written as its own commit on the same branch (the newest there):
  `SVR2011_TEST_CROWD_SEATS=<folder>`, debug suite only, reads only: one log line `crowd seats: ...` and
  `seats_<arena>_<n>.bin` (88-byte head: "SEAT", arena, 20 counts; then 20 x 0x3000 bytes), twice a run.
  The watch on `sub_82177A00`'s callers (9.13) is left out: it would be a new hook on a function that
  runs for every seat; the dump comes first.

### 9.15 Cut-out parts need the model's flag (27 Dec, from the Mod Maker's first picture of the arena)

- Seen in the Mod Maker's 3D view of `arena00001_crowd`: every person of the picture crowd a filled
  rectangle. The texture in the file was right (upright people, alpha, DXT5: read back from the pac). The
  fault was the model's flag line: 2011 draws by the model's flags in 0xC351, not by the picture: none =
  opaque whatever the alpha, `c` = cut out, `s` / `k` / `i` / `j` = blended, `a` / `o` = added (the Mod
  Maker's `editor.cpp` follows the same rule). The build wrote `n` for everything but the glass, so the
  crowd, the seat rows and the fence grille would have been solid in the game too. What looked like an
  upside-down face was the picture's fill colour round each head (the eyes are above the beard).
- Cured: a cut-out picture's parts go into models of their own with `c n` (3 models without the crowd,
  4 with it), beside the `s n` model of the glass. The tool's pictures now follow the same rule (holes
  only where the model has the flag), with two more views: `_ring` (from above a ring corner) and
  `_crowd` (close to the floor chairs).
- The two white slanted lines over the ring in that view are not in the file (inside the ring's space up
  to 6 m there is only the mat and RAW's ring kit) and stand in the Mod Maker's view of stock RAW as well:
  its to find. The dark floor round the ring is 2K24's ringside mat (a charcoal picture at 0.6
  brightness); the pale slab is the steel plate at the ramp's foot (a light scratched-steel picture).
- Kits rebuilt: `arena00001_full` 11,206,656 bytes, `arena00001_crowd` 11,122,688, `arena00001_lights`
  11,200,512 (the same scene baked onto the new full).
- The crowd's clothes (Main, 27 Dec: the colour lay on as a straight box, shoulders white above a hard line).
  The colour had been put on the finished picture by rows. Now it is put into each body's own texture
  before the person is drawn (`cloth_colours`): a white or grey texel is cloth, and which cloth comes from
  the piece of the body's surface its triangle belongs to (pieces = triangles joined through shared
  vertices: a shirt worn over the trousers is one piece down to its hem; a body that is one skin from
  neck to foot goes by height, belt at the pelvis bone or two fifths down). Nothing outside the person
  is touched. Arms lowered a little more (41 degrees) so they stay inside the tile.
- The person's tile doubled to 128 x 512 (eight in one 1024 x 512 picture, 524,416 bytes as DXT5). A
  picture the tool makes itself (chairs, crowd) is no longer shrunk to `--max-texture` and is written
  as a clean cut-out: shrunk, its edges went soft, the build took it for a solid picture and the crowd
  came out as dark rectangles (caught in the tool's own picture before anything was sent).
- `arena00001_crowd` now: file 11,206,656 bytes; its texture set unpacked 10,457,440 bytes
  (`arena00001_full` 9,932,992; stock RAW 7,751,008); 240 meshes, 118,636 vertices as before.

### 9.16 First game runs (28 Dec, exe_m23, the baseline chat's slot)

- The arena LOADS and plays (kits full, crowd, lights; one-on-one, to the end, 0 critical). The seat rows are
  cut-out chairs, stands and barricades stand, a man outside the ring stands on the floor.
- Memory: "the stage's heap has 6111 of 6112 KB in use, 2666 KB more of the stage in the fallback memory"
  (crowd kit 2581 KB in 200 blocks). The file's models unpack to 6,387 KB (stock RAW 2,608). Main: keep the
  120,000 vertices on the fallback; `--budget` stays a switch (about 65,000 would fit the heap).
- Too dark, the floor and mat near black, no shadows on them. Measured on stock RAW: its vertex colours bake
  0.3-0.75 over brighter pictures (mat: 105 x 0.74 = 78; mine 67 x 0.6 = 40), and its ground, mat and ramp
  floor carry flag `p`. Cured: `--tone` is 1.0 by default; walked floors (flat, at the ground) go into models
  flagged `p` (ground, mat, the ramp's plate).
- The crowd kit: people are clean cut-outs filling the stands. Faults and cures: people on the camera's side
  showed their faces (one flat picture seen from behind) -> a second, one-sided piece a row with a back view
  (the picture is now fronts over backs, 1024 x 1024), 5 mm behind the front one; 2011 shows the side where
  cross(P1 - P0, P2 - P0) points along the normal (30,048 of 30,048 of 2K24's own triangles). People stood in
  2011's announce desk -> chairs and people left out around the host's commentary chairs (model `ji_chair`:
  63 chairs). The eight repeated -> each row starts at another person and has a shade of its own.
- The lights kit: nothing showed in a match. Stock RAW from the same camera DOES show coloured light, on the
  stands (deep red, purple patches), not on ring or men. 2011's moving lights are in set 20, the set of its
  own crowd; my models were on the default set. Second kit, a guess: `k24_lights.py bake ... --lit` puts
  the arena's models on set 20.
- "its stage collision has 0 raised floor piece(s) along the aisle: its entrance stage walked flat":
  probably right for this set (an LED floor at ground level); the entrance run shows it.
- The .test steps did not run on m23 (the step reader was only on another branch; in main now).

### 9.17 The far crowd's seat list, read from the game's own dump (28 Dec)

`SVR2011_TEST_CROWD_SEATS` on stock RAW (seats_1_0.bin, the same at frame 600):
- All three blocks are fixed memory of the game: floats at 0x82DEA330 (20 x 0xC00), counts at 0x82DF9330
  (20 u32), seats at 0x82DF9380 (20 x 0x3000), ending exactly at the index word 0x82E35380. So the room
  is 768 seats a section, 15,360 in all; stock uses 531-533 (10,646) and the rest is zero. 2K24's
  14,585 seats fit.
- A seat, 16 bytes, big-endian: three floats x, y, z in 2011 units (y up negative: 0 .. -232; x +-621,
  z -834 .. 739), then a word: bit 31 a flag (never set in the list), bits 15-30 the seat's bearing as a
  16-bit angle in steps of 0x200 (45 .. 315 degrees; it follows atan2(x, z) of the place to 0.31 rad:
  the stand's direction, the person looks the other way), low 15 bits a number (426 different, 67 ..
  25,904: not read; the animation's start or the person's kind).
- Every section holds seats from all over the bowl (a section is a person model, not a place), as 9.9
  guessed.
- So a mod's own seats need no new memory: the list written over in place after the game has filled it,
  the 20 counts set. Still unknown: who fills it (not needed for that), and the low 15 bits.

### 6.y Bones, bump pictures (28 Dec)

- Seth crashed in the load on m23: 225 bones x 64 bytes refused by the game's heap 29 (Main's reading; the
  cure is the game's). Counted: stock 102, Cena 102, Asuka 162, Seth 225, Alexa Bliss 308; the extra are
  the hair chains' joints. None is dead (16 chain roots and 14 template helpers carry no vertex but are
  needed). Each of an attire's three models (body, hair, eyelash) carries the whole table; only the hair
  needs the chain bones (a saving in `svr11_build.py`, not made). `--hair-joints N` (off): a chain keeps N
  joints, evenly along it.
- Cena in the match: right in shape, holds fit (Kane's chin lock), but his skin flat and off-colour.
  Numbers against 2011's Cena and Kane: the colour picture is not darker (brightness 116 against 103 and
  105) but less red; vertex colours, ambient and diffuse are the same; the bump picture was the builder's
  flat one. 2K24 keeps its muscle shape in the bump picture only. Now carried for every lit part (red and
  green are x and y; blue is not z: worked out). Kit `k24_cena_c`. Shine mask and tint left for the look.


### 9.18 Normals and winding as 2011 stores them (28 Dec, measured on stock files; not yet seen in a game)

2011 stores a surface's normal pointing AWAY from the side it is seen from, and winds its triangles so that
cross(P1 - P0, P2 - P0) lies along that stored normal (jboy.strip_to_tris' order). Measured: stock RAW (the
ground's normals are +y, down; every mesh agrees), stock characters ch104 and ch139 (normals into the body,
99.99% of triangles agree), stock weapons 3, 27 and 87. 2K24's normals point at the viewer and its triangles
are wound against them. So every 2K24 tool turns the NORMALS round and keeps 2K24's triangle order
(k24_arena.py, k24_char.py, k24_weapon.py, b9cf2143). Before that the arena and the microphone had both the
wrong way and characters the normals: lit from behind - the black floor and mat, flat grey barricades, Cena
dark in a match and blown out to white on the ramp. Thinning (k24_arena.thin_piece) keeps a thin panel's two
sides apart and gives a triangle that still disagrees vertices of its own (96.7% agree in the RAW kit).
A converter for any other game should be checked with the same measurement before its first game run.

### 9.19 The far crowd is seated from the arena file: seating areas (28 Dec, read from the code, proven on the dump; not yet seen in a game)

2011 seats its far ("bowl") crowd itself when the arena loads, from text children of the crowd packs 0x4E20
and 0x4E2A of the arena file:

| child | first line | used |
|---|---|---|
| 21201 | `; NR` | as written |
| 21202 | `; R`  | as written AND mirrored in x |
| 21203 / 21204 | the same pair | instead of 21201 / 21202 for some match set-ups (three switches of the match, sub_82173280; not read further) |
| 21200 | - | a third text the loader asks for; no stock arena has it |

A line is one flat four-cornered area: twelve numbers, four corners `x y z` in METRES, z up, y the depth
(2011: x = 10 x, y = -10 z, z = 10 y). Order: back left, back right, front left, front right; the people look
from the back edge to the front edge; seen from above, back-left to back-right turns against the look
(stock: `6.3 -32.653 0   -6.3 -32.6527 0   6.3 -22.4997 0   -6.3 -22.4997 0`).

The code: sub_82173280 loads the texts into the stage (+628 / +632 texts, +644 / +648 sizes); sub_8217DCE8, the
stage's maker (from sub_8227B200), fills every area - about one row a metre of depth (0.6 m deep = one row,
stock has such), about one person every 0.88 m along a row, placed with chance - into a list of at most
12,000, sets each seat's word (bearing; bit 30 for about half; the low 15 bits a number from the seat's
distance, floored at 48) and deals the seats round the 20 sections: total / 20 a section, 768 places each.
The list at 0x82DF9380 (9.17) is only this maker's output.

Proof: all 10,646 seats of the dump (9.17) lie inside the areas of stock RAW's 21201 + 21202 + 21202 mirrored.
Every stock arena has the same four texts (same hash in bg01, bg05, bg11): that is why the far crowd is the
same in every arena and stands in the air over a ported stand (report f3dd4f). A ported arena can bring its
own areas: no game code. (An older note called these files "walk-area quads": wrong.)

`k24_arena.py build ... --crowd game [--far-areas 100]`: 2K24's chair rows (the feet line of each) are joined -
rows in one line across an aisle of up to 2.5 m, then rows one behind the other while each end keeps its own
step - into areas, written to 21201 and 21203; 21202 and 21204 keep their head line only; the host's placed
people are emptied. RAW 2018: 1,614 row pieces, 402 areas. Kept to stock's own numbers until a game says more:
100 areas by default (stock 8 + 94 lines), 10,600 people; the biggest areas first (100 areas: about 6,740
people; all 402: about 10,100). Manifest: `crowd=0` (no fights in the crowd) and `crowd.far=1`.
Unproven until the run: an empty `; R` text; more areas than stock; the frame rate with more people than
stock's 10,646 would never be exceeded by the tool.
For the Mod Maker (after the run has shown it works): the arena editor and the older arena converters can
write the same four texts for any ported arena - areas drawn over its stands - instead of turning the far
crowd off.

### 9.20 What the game runs of 28-29 Dec showed (exe_m24, m25, m31; the baseline chat's slots)

Seen in the game: the arena lit and drawn with the normals of 9.18; the far crowd seated from the arena's own
areas (9.19) in a match. What follows was learnt from those runs, each from a fault.

- **Seating areas, the limits** (the Limit Breaking chat, from the code; a kit with 396 lines crashed in
  sub_82178390): 128 LINES in all, a mirrored line (`; R`) counted once, about 11,900 people; a seat's word
  holds its line's number in 7 bits and a mirror bit. The tool: `--far-areas 128`, ringside rows first,
  matching pairs written once as mirrored lines. RAW 2018: 128 lines, about 8,970 people, 7% of the row
  metres left empty.
- **The crowd's models are shared**: the far crowd is drawn with the same people models (800 / 400 /
  100_body x 20) as the placed people. They stay in the pack; the placed people are switched off in the seat
  tables 21100 / 21101 / 21150 (`; off <token>`, the group's count 0).
- **Films** play on arena MODELS 800-899 only, by the picture's name: `titantron_movie` (the entrance film),
  `arena_movie` (the show's loop). A film model as stock has it: one node, one mesh, vertex layout 0, the
  picture named twice, shader yDefault. The tool builds its screens inside the host's own film models.
  A superstar's film is laid out as stock's own: the big screen's picture in the top rows (0..0.652 of the
  height), a strip for the stage below. For such a film (sub_828B5250 says 1, the superstar films' layout)
  the game draws **808** and 806, for a film that is one picture **803** and 807. Stock RAW's 808 is 803's
  mesh with the picture's top only. A kit with 803 alone: the film ran (the log) and the big screen stayed
  blank in every entrance. The tool writes both (808 not yet seen in a game).
- **Light**: a model's line in 0xC351 names its light set, `l(n)`; none = set 100. Stock RAW's stands (from
  about 300 units out) are on set 108, red and purple in a match: seen working. In an entrance the game
  lights the hall plainly whatever the set, and stock's hall stays dark because its pictures are painted
  dark: mean linear brightness of the far models' pictures 0.062 (stock RAW's stands) against 0.207 (2K24's
  hall, made to be lit by its lamps). The tool sets the far models' vertex colour to 0.58,
  (0.062 / 0.207) ** (1 / 2.2). Not yet seen in a game.
- **The entrance's height**: the game walks an entrance over a flat hall (y 0) or over stock's raised stage
  (18 up), told from the collision (StageRaised in arena_mods.cpp: a flat floor triangle under y -10 along
  the aisle, |x| < 40, z 200..320). 2K24's stage is 9.6 up: it counted as flat and the man walked through
  it. The tool moves the visible parts and the collision by the difference of the two floors, so that the
  floor follows the host's: 0 until z 94, rising to -18.1 at z 238, flat from there.
- **A collision record** (HMD, 24 floats): a 4 x 4, rows 0-2 columns 0-2 the turn R, the 4th column (the
  triangle's least x, greatest x, 0), row 3 the move t, [15] = 1; local = world @ R + t with local y = 0;
  [16:22] the three corners' local (a, b); [22] the greatest |a| or |b|; [23] the kind.
- **Backstage choices** are refused when any stage collision corner lies behind z -152 or beyond x 380
  (2011's arenas end at z -119): the tool clips its collision at z -119 and x 370.
- **Still dark in an entrance: the people**. The far crowd is lit little in an entrance in stock too; the lit
  people at stock's barricade are its PLACED people (the seat tables), which this arena has switched off.
  Placed people at 2K24's first rows are not built.

### 6.z Attires in the game (28-29 Dec)

- A mesh's flags say when it is worn: bit 0 entrance only, bit 1 match only, bits 8 and 11 a second choice of
  an entrance piece (left out). Teeth, tongue and the mouth's inside use the BODY colour picture. The eye's
  inner corner is the mesh M_Head_Caruncle. 2011's lid bone moves the upper lid only.
- The builder keeps the 4 strongest bones of a vertex: face weights are smoothed after that cut, not before.
- 2K24 stores every wrestler at one size (about 188 cm); the real height and weight are in
  Roster/CharProfileTable.roster.jsfb (field 6 cm, field 17 lb), written to report.json as `k24`.
- Pictures: the tool packs an attire's pictures itself, by the surface each covers (plain parts with their
  bump pictures in one sheet, cut-out parts in another), each with a rim of 12 pixels of its own edge - without
  the rim the head's picture mixed with its neighbour at the neck (a light line, a bluish patch). The rim is
  not yet seen in a game.

### 9.21 Ambient light measured from 2K24's environment pictures (29 Dec, files only)

For the Mod Maker's light presets "based on 2K24". Tool: `tools/k24_env.py <2K24> <arena> ... [--json]`.

- 2K24 has no small "key light + ambient" record per show. A hall is lit by real fixtures
  (`Arena/Main/<n>/light/lightObjects.jsfb`, `Arena/Commonness/Ceiling_Lighting/<show>/Ceiling_Lighting.jsfb`,
  61 shows by name); their angles and ranges read, the colour field NOT identified.
- The ambient is a picture: `Arena/Main/<n>/ibl/Textures/PreFltEnv.tex` (132 arenas), BC6H HDR, 256 px,
  5 to 7 cubes of 6 faces. `ibl/illumination.gi.jsfb` names boxes `IBL_01`.. with a middle and a size in cm
  (arena 1: two hall-sized boxes, one 14.5 x 7.6 x 18 m, one 5.55 x 3.04 x 5.55 m = the ring, one at z 29.9 m =
  the stage). GUESS: which cube is which box; the cube with the strong bluish light from below is in every
  arena and is taken for the ring (light thrown back by the lit canvas).
- The tool prints, for each cube, the mean linear colour from above and from below (`--json`: one line an
  arena, with the cube it takes for the hall and for the ring). RULE (Main, 29 Dec, the user's): no light
  numbers measured from a game are kept in the repository or a release, rounded or not; the Mod Maker's
  "Lights from a disc or game folder" runs this tool on the maker's own files. It decodes the BC6H blocks itself
  (all 14 modes; `--check <blender.exe>` compared 1,536 faces of 48 arenas with Blender's reading: equal),
  so a maker needs no Blender. Hall and ring cube are guesses: the page lets the maker switch.
- Not done: the light-show palettes by show (which chase belongs to which show is not known).
