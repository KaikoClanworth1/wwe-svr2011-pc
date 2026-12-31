# WWE 2K24 as a source: file formats (23 Dec 2026)

Tools: `port/tools/k24_cak.py` (archives), `port/tools/k24_anim.py` (animation banks, skeletons).
Both are our own code. Credit: the archive layout was learned from Nenkai's Bakery / CakeTool (MIT).
AuroraForge (GPL-3.0) was looked at for the TBUF / ANIM header only (version numbers); none of its
code is used, and it does not decode the keys.

Each line says how it is known: **measured** (checked on the game's files) or **guess**.

## Archives: bakedfile*.cak ("FDIR" v9.2)

- Header 0x5C bytes: "FDIR", u16 version (major low byte), u16 flags (bit 15 = tables scrambled),
  then scrambled: file count, folder count, chunk count, 5 x {size, CRC-32C, offset} (folder lookup,
  file lookup, file entries, folder entries, names). measured
- Table cipher: 8-byte steps; u32 A is xored with the cipher u32 before it (the key for the very
  first), u32 B with cipher A. So only the first u32 of each table needs the key. measured
- **The key needs no derivation from the archive's name**: file count = file lookup size / 12, so
  key = first cipher u32 xor that. Proven per archive by the table CRCs (01: E4D1CB26, 03: B77ED7EA). measured
- Names: u8 length, bytes xored with (i + (offset of the name >> (8 * i mod 32))). measured
- File entry 0x22 bytes + 4 per chunk: name offset, folder index, stored size, type tag, u64 offset,
  full size, u16 chunks, u32 flags, chunk end offsets. measured
- flags: bit 8 = first 0x100 bytes scrambled (key from stored size, archive key and offset, FNV-like);
  bits 16-29 = chunk size in 1 KiB units (0x400 = 1 MiB on every file seen). A file is compressed
  when it has a chunk size and a full size; the low byte is 0 everywhere. measured
- Chunks are Oodle (oo2core_9_win64.dll, the player's own copy); a chunk whose stored size equals its
  full size is stored plain. measured: mdl, jsfb and a 12 MB .anims come out byte-identical to
  Bakery + Oodle.
- Havok files (.hkt) have full size 0 and are stored plain. measured
- Textures (.tex, tag "TEX!"): a 0x28-byte header, then the pixel data as chunks. NOT done yet in our
  reader (Bakery turns them into .dds).
- bakedfile03 / 71 hold newer copies of paths in 01 / 55. measured for weapons.anims (8.7 MB in 01,
  12.4 MB and 942 clips in 03). "Later archive wins" is a guess.

### The other 2K games (25 Dec 2026, `k24_cak.py` + `dev/test_k2_cak.py`)

Only 9.2 was read from a real game. The others come from Bakery's source (Nenkai, MIT) and from archives baked with Bakery.CLI 2.0.1
and locked by the test; which game has which version is what Bakery's notes say. The Mod Maker calls them experimental.

| version | game | header, tables | tables locked with | a file | pictures |
|---|---|---|---|---|---|
| 6.7, 6.8 | WWE 2K20 | 0x58, body + 8; entry 0x1C | XOR chain | whole, or in a "RES!" box | "TEX!" + header v9-11 |
| 8.2 / 8.3 | WWE 2K22 | 0x58; entry 0x20 | add / rotate | whole Oodle, or "RES!" | same |
| 8.7 | WWE 2K23 | 0x58; entry 0x1D | XOR chain | whole Oodle, or "RES!" | same |
| 9.2 | WWE 2K24 | 0x5C, body + 12; entry 0x22 + 4 a chunk | XOR chain | Oodle chunks | header v13 |
| 9.3 | WWE 2K25 | as 9.2 | as 9.2 | as 9.2 | pixels only; header v14 in `_textures.tdb` by FNV-1a 64 of the path |
| 9.9 | WWE 2K26 | header can be locked too; entry 0x22 + 5 a chunk | not known | - | not read: refused with a message |

- The key needs no name: in the XOR chain games the file count is known (size of the lookup table / 12); in 8.2 and 8.3 the header has
  two words that are always 0. The CRC-32C of the smallest table proves it.
- Not read: Crunch-packed pictures ("CRN!"), 8.1 (a 2K21 beta), 9.1.
- Bakery 2.0.1 writes 9.9's list of files into 9.2 and 9.3 archives as well and can't open those itself, so the test bakes 9.9 and turns
  it into 9.3. 9.2 is checked on the real game instead.
- `k24_props.py try` lists what of a game can be read (the page's "Check this game").

## Skeleton: AnimSystem/wwe/characters/assets/skeletons/skel_*.jsfb

FlatBuffer, file id "Skel". Root table: field 0 name, 1 a float (196 for skel_male_std: height in
cm, guess), 4 the bones, 5 face shape names (134), 6 and 7 not read.

- Bone: field 0 name, 1 parent = FNV-1a 64 of the parent's name (72 of 72 resolve), 2 translation
  table (x, y, z), 3 rotation table (x, y, z in degrees). measured
- base, vector and J_Root name no parent; read as a chain. guess (it gives a correct figure)
- Rest rotation = Rz * Ry * Rx. measured against the clips' hips, spine, neck, head and wrist.
- skel_male_std: 75 bones, centimetres, bones run along their own +x, up is -y after the chain.

## Animation bank: Animation/animbanks/**/*.anims

- "MINA", u32 count, count x u32 block size, count x u64 id, count x u16 (0xFFFF mostly), padding
  (its length differs between banks), then the blocks back to back up to the file's end. measured
- **A clip's u64 id is FNV-1a 64 of its lower-case name.** The names are in AnimSystem/ratanim.adefs
  ("_rev", u32 6, "czis", packed size, "uzis", full size, zlib; 115 MB unpacked, a tagged tree with
  reversed four-letter tags: edon, tnve, girt, sgra ...). 868 of the 942 clips of weapons.anims get a
  name this way. measured. The 74 others: names not in that file (not looked for elsewhere).
- Block: "TBUF", u32 2, u32 size of the ANIM part, u32 3; "ANIM", u32 11. measured
- ANIM +0x20: u32 id, u16 track count, u16 frame count. +0x34: the track records. measured
- Track: u32 **CRC-32C of the bone's name in lower case** (73 of 73 resolve on skel_male_std), u8 1,
  u8 has-position, u16 record size (0x14 or 0x20), then 12 bytes per channel: i32 offset from the
  field itself, u32 (0, or a second offset on some many-segment channels: not understood, not
  needed), u16 key count, u8 segment count, u8 rate level << 4. measured
- Channel data: one 32-byte header per segment: i32 offset of the key bits from the header itself,
  u16 keys, u16 widths, 3 x f32 step, 3 x f32 lowest value. A header with widths 0 and offset 0 is
  one fixed value for its keys: 4 x f32 at +16 (rotation w, x, y, z; position: one unused, then
  x, y, z). measured (with the position read from the first three, feet sank 15 cm in late frames)
- Key: bit-packed, lowest bit first. Components c2, c1, c0 with widths ((w >> 10) & 31) + 1,
  ((w >> 5) & 31) + 1, (w & 31) + 1; value = lowest + step * c. Rotation keys carry 2 more bits:
  which of x, y, z, w is left out (the positive root). measured: every segment's size fits
  keys x bits exactly; of 159,000 neighbouring rotation keys in 60 clips, 12 differ by more than
  a dot of 0.9 (fast moves).
- Keys are spread evenly over the clip's frames; a channel may have fewer keys than frames
  (238 frames: 238, 120, 80, 61, 49, 41, 13 keys = every 1, 2, 3, 4, 5, 6, 20 frames). guess that fits
- Rotations are full local rotations; positions are offsets added to the rest translation
  (hips +1.97 on a rest of -108.7). measured by the figure standing on the floor.
- Frame rate: 60 per second. The definitions' own help texts count in "(60fps)" frames, event times
  in the .adefs are in clip frames, and the lengths fit (pick up from the ground 161 frames = 2.7 s). measured, indirectly
- All 942 clips of weapons.anims decode. 522 have 73 tracks (a body); the 3-track ones are the
  weapon's own motion (tracks "base" = its path beside the body, "root", and one unnamed).
- taunt_attire, strikes, react, referee (all clips) and general_purpose_acts_001_112 (61 of 4607
  sampled) decode with the same code. measured

## The microphone ("mic") class

Weapon classes in weapons.anims by clip count: megaphone 120, trash can 103, stop sign 80, table 79,
mic 77, football 74, kendo 66, chair 49, steel steps 46, ladder 33 ...
The 77 mic clips (`k24_anim.py names <bank> <ratanim.adefs> _mic_`), suffix = who it is for:
_atk / _a attacker, _def victim, _w / _wpn / _prop the weapon, none = the holder alone.

| role | clips |
|---|---|
| hold / carry | nav_mic_grip |
| pick up | wpn_mic_pickup_from_ground, _from_apron |
| drop | wpn_mic_drop_l, _r, _from_ring_superstar, _from_ring_referee |
| light hit | wpn_mic_atk_vs_stand_f (atk, def, rev_atk, rev_def), wpn_atk_mic_vs_stand_b (same), _vs_stand_f_miss, _vs_kneeling_f_miss |
| heavy hit | wpn_mic_atk_heavy_vs_stand_f, wpn_atk_heavy_mic_vs_stand_b (atk, def, miss, rev) |
| running hit | wpn_mic_atk_run_vs_stand_f, _b (atk, def, miss) |
| throw | wpn_mic_throw_miss_a |
| taunts | wpn_mic_taunt_01, _02_toss, _03_rock, _04_feint |
| other | wpn_mic_cop_superstar / _referee_vs_stand_m (a grab at the weapon), mgr_mic_slide_ring_in, _vs_ambulance_f_miss |

In every body clip of the class the lowest toe stays between -0.9 and +3.7 cm of the floor. measured

## The 74 clips of weapons.anims without a name

Their ids are not the hash of any word in ratanim.adefs (bakedfile03's copy). Clips are stored in name
order, so the neighbours tell roughly what they are. Not searched: other .adefs files, the .jsfb tables.

| clips | count | tracks | named clip before | named clip after |
|---|---|---|---|---|
| 74-85 | 12 | 10/73 | nav_table_grip_wpn | wpn_apple_chunk_f_wpn |
| 135-136 | 2 | 3 | wpn_atk_mic_vs_stand_f_rev_def | wpn_belt_drop_mir_a |
| 157-158 | 2 | 12/73 | wpn_chair_mantle_85cm_from_walk_w | wpn_chair_pickup_b_a |
| 179-187 | 9 | 12/73 | wpn_chair_strk_mrope_miss_wpn | wpn_chair_taunt_male_v1_a |
| 329 | 1 | 3 | wpn_kendo_pickup_l_w | wpn_kendo_pickup_r_a |
| 534-535 | 2 | 3/73 | wpn_mic_atk_vs_stand_f_def | wpn_mic_atk_vs_stand_f_rev_atk |
| 582-589 | 8 | 3/73 | wpn_steel_steps_heavy_atk_vs_kneeling_f_wpn | wpn_steel_steps_normal_atk_vs_kneeling_90l_rev_a |
| 608-616 | 9 | 3/73 | wpn_steel_steps_normal_atk_vs_seated_f_rev_wpn | wpn_steel_steps_normal_atk_vs_supine_a |
| 618 | 1 | 73 | wpn_steel_steps_normal_atk_vs_supine_a | wpn_steel_steps_normal_atk_vs_supine_wpn |
| 620-639 | 20 | 3/73 | wpn_steel_steps_normal_atk_vs_supine_wpn | wpn_steel_steps_ringside_to_ring_a |
| 754-755 | 2 | 10/73 | wpn_table_block_exit_w | wpn_table_corner_lean_pickup_a |
| 813-814 | 2 | 73 | wpn_table_steal_w | wpn_table_strike_stand_b_rev_a |
| 818-820 | 3 | 10/73 | wpn_table_strike_stand_b_rev_wpn | wpn_table_strike_stand_f_rev_a |
| 824 | 1 | 10 | wpn_table_strike_stand_f_rev_wpn | wpn_table_strike_stand_miss_a |

## Props: the model (.mdl, "MDL!") and textures (.tex)

Read by `k24_weapon.py` (model) and `k24_cak.py` (textures). Checked on prop 0159 only.

- .mdl: "MDL!", u32 0x28, u32 0, box lowest and highest (6 x f32), then chunks {tag, u32 size}: TEXT (strings:
  u32 count, offsets, text), BONE, AtPt, MTL!, MBfD, LODs, HPL!, END!. measured
- MBfD: +0x2A u32 vertex count, u32 stream count. Per stream: 12 bytes of hashes, u16 semantic, u16 format,
  u16 type (numbers of TEXT strings), u16 0, then the data aligned to its component size; a stream's header
  starts 4-aligned except the first. Streams of 0159: POSITION 3 x f32, NORMAL 4 x s8 (x y z, one unused),
  TANGENT, BINORMAL, PackedTBN, two TEXCOORD 2 x f32. measured (the streams end 0x1088 bytes before the chunk
  does: what follows is not read)
- LODs: +10 u32 index count, then u16 triangle list. measured (one level in 0159)
- Triangles wind the other way from SvR 2011's (all 744 against their normals). measured
- Centimetres. The origin is the hand; the working end is toward -x: the same as 2011's baseball bat. measured
  on the shapes; how the weapon is turned about its long axis in the hand: NOT known.
- .mtls: shader yPBR, colorMap Microphone_color, g_nrmMap Microphone_nrm. Only the colour map is used.
- .tex: 0x28-byte header (version 13: size, format hash, mips, bit 2 of +0x24 = compressed; layout from
  Bakery), then the pixel data as Oodle chunks. 0159: colour 512 x 512 BC1 with 10 mips, normal BC7. measured:
  the colour map opens as a correct picture.

## SvR 2011 weapon mod from a prop (`k24_weapon.py`)

Built on a stock weapon's pack (default 87, the drink cup: one node, one mesh, one texture, yDefault):
header, node, shader parameters and the texture's NAME stay; vertices, texture coordinates and one
triangle strip are the prop's. Scale 0.1, triangles turned, texture cut to 256. `jboy.validate` passes;
the pack is 78 KB. NOT yet seen in the game (no test slot yet): size, grip and the roll in the hand are open.

## Clip events (ratanim.adefs) and what they give the port

`k24_anim.py events <ratanim.adefs> <clip> ...` lists a clip's triggers as frame|name. In the clip's node every
"girt" is a trigger: u32, u64, f32 frame, "sgra", u32 count, arguments; the event's name is in there as FNV-1a 64
of its text (every trigger of the clips looked at resolves to a word of the file). Frames are clip frames, 60 a
second. measured

- The hit of a pair is the VICTIM clip's "Attack"; "RingShake" is where he lands; the attacker's "Breakout" is
  where he can act again, and what comes after it is a slow settle the game cuts short. reading of the names;
  the numbers are measured
- J_anim_origin's world transform is the same on every frame of a clip, and differs between the two clips of a
  pair: it is the pair's shared origin. Each person = (origin's transform)^-1 x his own pose. measured on the
  light hit (attacker 1.03 m from it, the victim on it)

| 2K24 clip | frames | hit ("Attack") | victim lands | attacker free ("Breakout") |
|---|---|---|---|---|
| wpn_mic_atk_vs_stand_f (light) | 231 | 8 | 37 | 55 = 0.92 s |
| wpn_mic_atk_run_vs_stand_f (running) | 261 | 8 | 42 | 75 = 1.25 s |
| wpn_mic_atk_heavy_vs_stand_f (heavy, two hits) | 561 | 39 and 272 | 338 | 322 = 5.4 s |
| wpn_mic_pickup_from_ground | 161 | PropTake 29 | | 72 = 1.2 s |
| wpn_mic_drop_r | 131 | PropDrop 20 | | 20 = 0.33 s |
| wpn_mic_cop_superstar_vs_stand_m (struggle) | 301 | PropTake 103 | | 192 = 3.2 s |

## SvR 2011's weapon motions (what the 2K24 clips have to become)

A motion's key is (id, x, y): x = the weapon's type (settings record +2), y = person (0 attacker, 1 victim; a
y = 2 or 10 track in these banks is not a body). One sub-bank per type in m.pac MOT/WEAT (plain matches),
MOT/WEAP (Extreme Rules), MOT/WEPB, MOT/WE00 (every type). 1 key = 1/30 s. measured
(`svr10_moves.bank_index`). Type 58 (the dumbbell) has the smallest full set, 19 ids. Roles read off stick-figure
sheets of each (drawn with ymks + w13_retarget.Skel11), so they are readings, not names from the game:

| id | keys (y0 / y1) | what the sheet shows |
|---|---|---|
| 15000, 15015, 15160, 15170 | 1-8 | no body motion (a flat pose): the weapon's own or a placeholder |
| 15020 | - / 1 | one pose, victim only |
| 15080 | 6 / 2 | from a crouch up to standing: the end of the pick-up |
| 15110 | 36 / 5 | a stepping overhead swing alone (1.2 s): the light attack that misses |
| 15111 | 30 / 66 | the light hit: swing, the victim falls on his back (1.0 s / 2.2 s) |
| 15120 | 46 / 5 | a bigger swing alone (1.53 s): the strong attack that misses |
| 15121 | 26 / 36 | the strong hit: the victim is thrown down (0.87 s / 1.2 s) |
| 15150 | 16 / 5 | a short low swing (0.53 s): probably on a downed opponent |
| 15180 | 13 / 1 | from lying to standing: getting up with the weapon |
| 15190 | 12 / 1 | from standing down to the floor (it has the weapon hit windows): not understood |
| 15250 | 35 / 1 | a pose change alone (1.17 s): taunt or wind-up |
| 15251 | 160 / 188 | a long two-person move ending with the victim down (5.3 s / 6.3 s) |
| 15490 | 24 / 19 | two people face to face: the struggle over the weapon |
| 15500-15502 | 10 / 1 | three copies of one quick step (0.33 s): probably drop / throw |

Trimmed at "Breakout", the 2K24 clips are close to these lengths (light hit 0.92 s against 1.0 s, drop 0.33 s
against 0.33 s); the heavy hit is the exception (5.4 s against 0.87 s; it is nearer 15251).

## The two rest poses of 2K24, and the retarget (`k24_retarget.py`)

- A model's "BONE" chunk (`k24_anim.mdl_bones`): f32 2.0, f32 0.5, u32 count, u32; 33 bytes a bone: u16 name,
  i16 parent, 3 x f32 translation, 3 x f32 angles in radians (R = Rz * Ry * Rx), u8 0, i32 -1. measured on a
  base model (118 bones, no legs) and the microphone
- It is the skin's rest pose: upright, arms out sloping down, elbows 20 degrees bent, fingers curled; left +x,
  up -y, front -z, the same axes as SvR 2011. measured (shoulder 20 / 155 cm, wrist 73 / 141 cm)
- skel_*.jsfb is a DIFFERENT pose at the arm bones (collarbones 97 degrees or more away under every angle
  order, shoulders 14, elbows straight); 27 bones agree, the legs are only there. So the retarget takes the
  model's table, and the legs from skel_*.jsfb.
- Retarget rule: a bone keeps its own turn from the rest pose (as w13_retarget.py), after each 2K24 rest bone
  is turned the shortest way onto 2011's rest bone (they are up to 21 degrees apart: collarbones 21, legs 15).
- Light hit pair, cut at 2K24 frame 110 (56 keys): the solved hands' turn is 2K24's to within 0.6 degrees;
  hands sit 14-18 cm, feet 6-8 cm, the head 15 cm from 2K24's scaled joints (the skeletons' proportions differ,
  nothing is pinned); the lowest foot stays within -0.4 .. +1.2 units of its first key (attacker). measured
- Not right yet: the victim lying on the mat looks crumpled in the preview. Not done: hand / foot pinning,
  events in the motion, writing a bank.

## Where SvR 2011 builds a weapon motion's key (read in the recompiled code, 23 Dec)

- Every motion is looked up by sub_823941F8(banks, id, x, y, out); only the key is known there. (hooked by
  us in superstar_mods.cpp: the grip fallback)
- sub_8218FDD0(person, id, x), 62 call sites: sets motion (id, x, y = 0) on the person via sub_82396E80, takes
  the object he holds (person +1828 = slot in the weapon objects at 0x82DE0220), sets (id, x, y = 1) on THAT
  OBJECT, writes the person into the object's +96 and ties the two together. So here the person and his weapon
  are both known, and one x serves both.
- It follows that y = 1 of a one-person weapon motion is the WEAPON's own track (the short 1-5 key tracks), not
  a victim. In the two-person ids (15111, 15121, 15251, 15490) y = 1 is a body. How the victim's key is asked
  for, and from whose weapon its x comes: NOT read yet.
- 15080, 15110 and 15190 appear as constants in the code; 15111 does not (derived, probably 15110 + 1).
- The preview of the light hit with 2K24's own skeleton above the converted one (rt3_light_hit.png) shows the
  victim curled on the mat in both: that is the clip, not the conversion.

## Moves and entrances (`k24_moves.py`, `k24_entrance.py`, 25 Dec)

- **Move clips:** `Animation/Acts/Basic/MotionArea_<from>_<to>.anims`. Clip id = FNV-1a 64 of `<area, 5 digits><a-d><part, 3
  digits>`. Names of the moves: `MoveData/CAMMoveData.jsfb` (UTF-8).
- **Parts carry the same numbers as 2011's x** (measured on 24 moves of one person that both games have): 0 = the attacker
  alone, 10 = the hit with both, 25 / 26 / 27 = the hit in the corner, 30 / 40 / 50 = the hits of a dive, 80 and 90 up =
  reversals.
- **Placing a pair (grapples):** the victim as stored; the attacker turned round (front) or as stored (from behind), 1500
  root units back in front, 1000 from behind, 0 in the corner and on dives. Seen right for four front moves; from behind
  is in question (the bulldog's start).
- **Placing a hit:** the victim as stored; the attacker turned by 180 degrees and 1000 units back for parts 10 and 50, 0 for
  25-27; parts 30 / 40 face as the 2011 base does. Part 10 seen in the game, the rest measured on files only.
- **The 2011 base of a strike** must be a move of one person from the same moveset slots (the bits of its WAZE record: 13-16
  standing, 89 running, 36 / 92 on a lying man, 46-61 corner). On a two-person base the strike passes through (seen).
- **Entrances:** five scenes (x 0 / 5 / 10 / 15 / 20), the names of the body clips are in `cutscene/<n>_cdef.jsfb`; the world is
  2011's (cm). The pelvis height is mapped by where the feet stand (floor, mat, turnbuckle), not by one scale.

## Proof

`k24_anim.py sheet <bank> <clip> <skel> <png>`: stick figures, front and side. Clips 0, 3 and 100
of weapons.anims show a standing person moving smoothly with the feet on the floor.

## Open

1. How the game ties prop 0159 to the "mic" class, and the events of each clip (hit frame, sounds):
   both are in ratanim.adefs, whose tree is not parsed yet (only its words are read).
2. Textures in our own reader; the .mdl model; the 3-22 track clips.
3. Retarget to SvR 2011's skeleton (w13_retarget.py / moves_port.py).
