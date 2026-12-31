# Face motion: SvR 2011's face track and other games' faces

State 29 Dec 2026. Tools: `tools/face_rig.py` (2011's track), `tools/k24_face.py` (WWE 2K24's face clips and
the bridge), used by `tools/k24_entrance.py`. Nothing here has been seen in a game yet; what is measured and
what is a guess is said at each point.

## 1. 2011's face track (y1)

A person in an entrance or cutscene bank has four tracks: y0 body, **y1 face**, y2 / y3 hands. Moves have no
face track (in a move bank y is the person: attacker, victim, partner); a move's face comes from op 68, which
picks one of 18 stock faces.

Measured (read back byte for byte on 8,103 records of six stock entrances):

- A record's pose is a run of sub-records, one bone each:
  - `[id] [n] [u32 little-endian]` - the bone's full local turn, reached n + 1 frames later. x is in the lowest
    10 bits, y in the next 11, z in the top 11, each a full circle; the turn is Rz * Ry * Rx, as the character
    file's own node angles. Checked: every bone's keys lie round its rest pose in ch104 (medians 0.2 - 13 degrees,
    left and right alike).
  - `[7b] [id] [n] [3 x s16 little-endian]` - a shift added to the bone's place in its parent.
- The ids are the game's own table (program image 0x820135C0, pairs of name and id), which follows the fingers'
  table (ids 0 - 29):

  | id | bone | id | bone | id | bone |
  |---|---|---|---|---|---|
  | 30 / 31 | l_eye / r_eye | 42 | u_kuchi | 51 - 56 | sita_00 .. 05 (tongue; most models have none) |
  | 32 / 33 | l_mabuta / r_mabuta (upper lids) | 43 | u_kuchi_00 | 57 / 58 | l_hoho / r_hoho |
  | 34 / 35 | l_meziri / r_meziri | 44 / 45 | l_u_kuchi / r_u_kuchi | 59 | hana |
  | 36 - 38 | l_mayu_00 .. 02 | 46 | d_kuchi (jaw) | 60 / 61 | l_mayu_03 / r_mayu_03 |
  | 39 - 41 | r_mayu_00 .. 02 | 47 / 48 | d_kuchi_00 / _01 | 62 | miken |
  | | | 49 / 50 | l_kuchi / r_kuchi | 63 - 66 | l / r_hoho01, l / r_hoho02 |

- What the stock tracks do (in the model's own axes: x across the face, y down, z to the back): an upper lid
  shuts with a turn of about 24 degrees about +x and opens 6 past rest; the jaw opens up to 22 degrees about +x.
  Lids and eyes are only turned; brows, cheeks, nose and lips are turned and shifted.
- The body's reader (`sub_82391380`) skips `7b` records: the face is read somewhere else (not found).

The shift's unit is 0.01 model unit (`face_rig.SHIFT_UNIT`), the body root's s16 unit. Measured 29 Dec: WWE '12's
shifts (cm; a model unit is 10 cm) against 2011's over 45 entrances of each: about 10 units to the cm on all 32 axes
with enough data (median 9.5), the same sign on every one.

A key written at frame f with count n is likely reached at f + n, not f + n + 1 (indirect: the same performance in WWE '12: error
1.4 degrees against 2.0 one frame later; it could be one frame off). `build_track` still counts as the body's keys do, so that face and body
stay together; the difference is one frame.

`face_rig.py`: `read_pose`, `write_pose`, `build_track` (keys only where a bone moves), `info`.

## 2. WWE 2K24's face motion

Measured:

- A 2K24 face has no bones for expressions: the head mesh carries 375 shapes named by FACS units (`au027_u` jaw
  open, `au045_l` blink, `au001` / `au002` / `au004` brows, `au012` lip corner ...; `a__b` are corrections for
  two units together). `k24_char.shapes` reads them.
- Face motion is in its own clips, never in a body clip: beside every entrance body clip `<n>_a_<x>_m` a
  `<n>_a_<x>_m_facial` of the same length, and 418 `face_anim_*` clips in
  `animbanks/ingame/general_purpose/facial.anims`. A face clip has 8 or 9 bone tracks (eyes, jaw, tongue, teeth)
  and 712 curves, one a shape; 127 of them ever move in facial.anims (the plain units - the corrections are
  worked out by 2K24 while it plays).
- The curves: at the clip header's +0x18 offset: u32 curves, u32 keys in all, three u64 offsets (each from its
  own field) to the curve table, the key frames (u16) and the key values (u8). A curve is u16 keys, u8, u8,
  f32 step, f32 lowest, u32 CRC-32C of the unit's name in lower case, u32 first key; value = lowest + step * u8.
  Checked on names: every one of the head's 375 shapes has its curve.

## 3. The bridge (first try)

`k24_face.unit_table` makes, from the maker's own 2K24 files, a table: for each unit what 2011's face bones do.
None of it is kept in the tools; the Mod Maker keeps it in the convert cache.

- The 2K24 head is laid over the 2011 template's head (upper lids on upper lids, mouth on mouth), and each
  template vertex takes the move of the 2K24 vertex lying on it - looked up on its own side of the mouth, so a
  lower lip never takes an upper lip's move. The fit is on the TEMPLATE's skin and weights: a face track is
  played by whoever makes the entrance, a stock superstar too.
- Jaw: the turn of the chin about the hinge 2K24's own jaw-open shape shows. Lids: 2011's own closing angle by
  how much of the blink unit's move is in the unit. Other bones: shifts by least squares (ridge 0.2) on what is
  left.
- Cena's head: 121 units; for 66 the bones give back half or more of the shape's movement, jaw open 92%.
- Pictures (the stock head posed offline, `F:\SvR2011 2K24\proof\face_k24_d.png`): a roar, a big smile, a hit
  and "eyes closed" read as what they are.

`k24_entrance.py` writes 2K24's own face on every scene that has a `_facial` clip, 2011's stand-in on the others.

Not done: the eyes' own turns (2K24's J_Eye tracks), the tongue, the corrections, women's templates (the table
is fitted on ch104).

## 4. Faces in moves

Measured:

- A 2011 move sets a face with the event `10 00 <id u16>` in a person's motion: it plays one of the game's own
  face MOTIONS, m.pac `MVMT/STAT/99` (the hand poses' library), ids 1000 - 1058, 1099, 1400, 1500, 1800 - 1802,
  all in the y1 format above (`k24_face.stock_faces`). 9,776 such events in the 8,236 motions of BM01 / BM02;
  most used 1011, 1000, 1010, 1012, 1028, 1025. `10 03 <1800 - 1802>` is another channel (not read).
- Op 68 is NOT the expression: its table (0x82DA1540) holds body bone numbers (8, 12, 15, 19, 0, 0, 1, 2 ...),
  and stock motions use only n 1 - 4. MOVE_PORTING.md 2.6 calls it "face events"; what it does is not read.
- A 2K24 move sets a face the same way: the event `PlayFace` in the clip, argument `Expression` (a name such as
  `Face_Anim_Pain_Hit_Head_Mouth_Open`), `Frames` (fade-in) and `CustomAnimation`. 274,949 such events in 68,344
  clip nodes of moves, 78 expressions.
- Reading them needed two things of `ratanim.adefs`: the file's argument table (`k24_anim.arguments`: the first
  `sgra`, 13,376 entries of name hash, kind, value) and the right pairing of a trigger with its name
  (`k24_anim.triggers`): **the name stands BEFORE its `girt`**. Until 29 Dec the name after a trigger was taken
  as its own, which named each trigger as the next one. Checked on the arguments (the trigger after `PlayFace`
  carries Expression / Frames / CustomAnimation, the one after `AudioSFX` an SFX name). Effect on what was
  already converted: a move's `Attack` frames are the same in 16 of 18 microphone clips, but `Breakout` (where a
  person can act again) was read up to 67 frames (at 60 a second) early, `PropTake` up to 34, `AttackOff` 1 - 7.

Built (first try): `moves_port.k24_faces` drops the template's face events of a person whose 2K24 clip has
`PlayFace` events and writes one `10 00 <id>` for each, at its own moment; `k24_face.stock_face` picks the 2011
face motion for an expression by the words in its name (`FACE_RULES`, chosen by looking at pictures of 2011's
face motions on the stock head: `F:\SvR2011 2K24\proof\face_lib_a.png`, `_b.png`). The Stone Cold Stunner
(50598): attacker clench - stare - calm, victim scream at the hit, gritted teeth, bared teeth, gritted teeth,
where the template gave the victim one face for the whole move.

`k24_face.expression_map` (the nearest 2011 face motion by its look on the template's skin) is there as a
second opinion; it is not used: it put a hit with the mouth open on the calm face.

**WWE '12 to 2K17** (`moves_port.own_faces`, 29 Dec 2026). Their moves set faces as 2011 does, by event; no move motion
sampled in '12 and '13 (3,100 blocks) keys a face bone or an expression.

- The event is command 0 of a block's list, at 60 frames a second: slot, id, blend (WWE '12: three u32; from '13 on
  u8 slot, u16 id, u8 blend, padding). Slot 0 is the face, 1 and 2 are the hands. Two layouts turn up rarely, of type 2
  and without the blend.
- The ids are 2011's, measured for every game (30 Dec): its face library (ZMOT/CA90, tree 900; 2K17: motParts.pac) through
  `w13_face` against 2011's, over every frame, the median of the bones. For the ids both have: the same face within 0.6 - 1.6 degrees,
  the nearest of all 2011's faces being its own namesake ('12, compared earlier with another average: 0.8 - 2.7), except:

  | game | another face there | copies of a 2011 face, under numbers 2011 lacks |
  |---|---|---|
  | WWE '12 | none (1051 = 1050 there; no 1099) | 1034 = 1033; 1059 - 1063 = 1054 |
  | WWE '13 | 1099; 1051 has no motion | 1034 = 1033; 1059 = 1054; 1060, 1062 = 1058; 1061 = 1040; 1063 = 1010 |
  | WWE 2K14 | 1011, 1052, 1099; 1051 has no motion | 1034, 1060, 1062 as '13 |
  | WWE 2K15 - 2K17 | 1011, 1099 | 1059, 1061, 1063 as '13 |

  1011 is a much used one: from 2K14 on 70 frames long instead of 50 and 6 degrees off. 1080 - 1090 are new in 2K14 (2K15 on: from
  1081) and like no face of 2011.
- The later libraries have gaps, though the moves still call some of these numbers (1003 and 1058 often): 2K14 lacks 1003, 1031,
  1033, 1040, 1050, 1053, 1055, 1057, 1059, 1061, 1063; 2K15 - 2K17 lack 1003, 1034, 1041, 1051, 1054, 1056, 1058, 1060, 1062. '13's
  data for 1003, 1041, 1056 and 1058 is in 2K15's and 2K16's packs under no other number either. What such a call shows there is not known.
- Rule (`moves_port.OTHER_FACES`): a number whose face is not measured to be 2011's is not used; the template's own faces stay until
  the source's next one.
- What that means, counted over every move of each game (attacker and victim, read from the files, moves not converted):

  | game | moves | with a face of their own used | every face their own | face calls left to the template |
  |---|---|---|---|---|
  | WWE '12 | 4446 | 4106 | 4102 | 12 of 45894 |
  | WWE '13 | 4600 | 4494 | 4488 | 30 of 53548 |
  | WWE 2K14 | 4919 | 4731 | 2280 | 6675 of 59600 (11 %) |
  | WWE 2K15 | 5242 | 4821 | 1580 | 11626 of 64829 (18 %) |
  | WWE 2K16 | 5068 | 4649 | 1550 | 10904 of 60895 (18 %) |
  | WWE 2K17 | 7225 | 6507 | 2189 | 8487 of 44854 (19 %) |

  Nearly all of it is 1011, 1003 and, from 2K15 on, 1058. With this table 12 moves were converted again (two a game): only the
  faces differ from the tool without own faces, and the fallback is the template's face at that frame. Not played.
- What the tool does: the template's face events of a person are dropped and the source's written at their own moments.
  A block without any keeps the template's. The blend is not carried over (2011's event has none).
- Checked on files, not in a game: 30 moves (5 - 7 a game from '12 and '13, 4 - 5 from the others; standing and ground moves, dives,
  tag moves, two signature moves, three of the ground holds' numbers 56xxx), each converted with the old tool and the new: every
  one gets its own faces, and poses, other events and all other files are byte for byte what they were.
- Not covered: the holds and taunts 2011 keeps as `YMBs` (their motions keep the template's events).

**SvR 2007 to 2009:** a converted move carries its own motion's events, so its own face ids, already. 2009's library
(MVMT/STAT/99) has the same faces, reworked (28 of 32 nearest to their namesake, jaw opening by number 0.95 alike). 2008's
(MOT/GAME/99) likely the same: every length as 2011's within a frame and the jaw 0.78 alike, but the poses 4 - 21 degrees off and not
nearest to their namesakes. 2007's library was not found: not shown; its moves also call numbers from 1107 up, not looked at.
**SvR 2006 and the other PS2 games:** no move motions are converted
(only movesets, by the moves' names), so there is nothing to give a face to.

## 5. WWE '12, WWE '13 and WWE 2K14: their own faces (`tools/w13_face.py`)

Used by every entrance of the three games (`wwe13_entrance.py`) and by the Story Designer scenes of '13 and 2K14
(`cutscene_port.py`). Potential: checked on files and pictures, not yet in a played entrance.

**The rig is 2011's.** The "hashed bones with no map" between `Bip Head` and the clavicles are 2011's 31 face bones
under their own names (`yanm_decode.name_hash`), with the same rest directions. Differences: the head bone's axes (half
a turn about x), cm instead of model units, and one more bone, `d_kuchi_t`, between the jaw and the lower lip.

**WWE '12** keys those bones in the body record (y0).

**WWE '13 and 2K14** key expressions instead. The body record's track `l_eye` has no turn there but the part 0x0002
(`unk2` in yanm_decode): u32 offset, u32 count of 12-byte entries {u32 name hash, u32 keys' offset, u16 keys, u8 4,
u8 16}, a key being u32 time (60 a second), f32 strength, f32 and f32 the control points before and after it. Between two
keys the strength runs as a squad: (1 - h) * line between the strengths + h * line between the control points,
h = 2u(1 - u). 53 controls in all; the short names can be read from their hash (Mad, Rage, GRR, F_V, A_AH, o, w).

What a control does: every character file carries the same library (child 0x6e, a YANM of 62 frames on the 31 face
bones: frame 0 the rest, 1 - 9 brows, 10 - 14 lids, 15 - 20 eyes, 21 - 25 jaw, 26 - 51 mouth, 52 - 61 speech). The same bytes
in the four character files compared (three of '13, one of 2K14). Strength 10 is the full pose, 15 for the two eye
sliders; seven controls are sliders between two poses. Which control is which frame (`w13_face.EXPRESSIONS`) came from
least squares on 663 scenes that '12 and '13 have with the same length: gains of 0.100 a unit. Sure for nearly all;
hardly any data for 48f426bf (23 / 24), 26094f0a (43), e527cb66 (44), and by the free places left only: 270bc790 (42),
21b6c3fd (50 / 51). Poses add up as turn vectors on the rest turn.

**How close:** '13's controls through the library against '12's bones, 60 scenes: 0.9 degrees and 0.08 cm on average, R2
0.94 (median). The converted tracks against 2011's own where the entrance is the same (Austin, The Rock, Triple H): '12
0.4 - 1.4 degrees, '13 / 2K14 0.3 - 0.7 (median of the bones). The later games changed some things on purpose: the jaw
opens wider for some people (Austin 37 degrees against 22), The Rock looks elsewhere in '13.

A segment whose source has no face motion, or one that never moves, keeps 2011's stand-in (`face_tracks.py`).

**WWE 2K15 to 2K17** hold a face in one of three ways, all read by the same code (30 Dec; checked on files: 2K15 282,
2K16 458 and 2K17 292 converted whole, the own face on every segment, 31 bones, keys to its end; not played):

- a record of its own beside the body's, y1: '12's 32 bones under the same names, unit and rest pose (against '13's library, the
  nearest frame of each bone: 0.0 - 0.4 degrees, median of the bones). The body's record can hold the bones too, standing still
  (2K17's 292): y1 goes first.
- the bones in the body's record, as '12.
- '13's controls, the same 53. 2K15's library is '13's (no difference). In 2K16 / 2K17 `library` finds none, so those few entrances
  (3 of about 140 sampled) keep 2011's stand-in.

No recording with a y1 is shared with an older game (nine compared with 2K14 by the body), so there is no comparison of the same
performance, unlike '12 - 2K14.

Not done, entrances only: SvR 2006's own rig.

Not done, entrances only: 2K15 - 2K17 (a 32-track y1), SvR 2006's own rig.

## Scenes that call their faces by number (WWE '13, `scene_face.py`, 30 Dec 2026)

107 of WWE '13's Story Designer scenes key no face at all: event id 0 type 3 on the person names one, `00 <number u16>
<blend u8>` at 60 frames a second (first byte 01 / 02: a hand). 2,109 face calls, 43 numbers, 1000 - 1063.

- The numbers are 2011's. '13's library (mot01.pac `ZMOT/CA90`, 900 / variant / number) against 2011's (m.pac
  `MVMT/STAT/99`), through `w13_face`: the same length to a frame, the bones' turns off by 0.4 - 2 degrees (median bone), shifts
  by about 1 mm; of 32 numbers 31 are nearest to their namesake, 1099 is not (no scene calls it).
- Moves both games ship, with the same three or more face moments: 8,250 of 8,450 have the same number. With one or
  two moments 56 %: '13 changed many of those.
- Numbers 2011 lacks are copies inside '13's library: 1034 = 1033, 1059 = 1054, 1060 and 1062 = 1058, 1061 = 1040 (no
  difference), 1063 as good as 1010 (0.7 degrees). 2K14's and 2K15's differ a little (section 4); the
  tables are `moves_port.COPIED_FACES` and `OTHER_FACES`, the latter left alone: another face than 2011's, or none to compare.
- What the tool does: 2011's scenes have a face track and no such event, so 2011's own motion (read from the maker's
  m.pac) is written into the track from each call on, looped, over the call's blend, and goes on over the segments. A
  person who has been called nothing yet keeps the stand-in of `face_tracks.py`; a segment with a face keyed in the source keeps that.
- Variant 0 of each number is used. Which one '13 plays is not known.
- Not known: 8 of the 12 hand calls (5005, 5019, 5210) name a pose the scene's own finger keys do not show. The converted
  hands follow the keys.
- Whole scenes, old conversion against new: all 117 offered ones of '13 (104 changed, 13 without a call the same byte for
  byte), 26 each of 2K14 and 2K15 (14 with calls changed, 12 without the same). In every changed scene only face tracks
  differ, their number and lengths are the same; a scene grows by up to 72 KB. 2K15's 12 scenes with keyed faces get them.
- Not played yet (scene 5603, old beside new, is the row).

## How the game plays a face track (read from its code, 30 Dec)

- `sub_823B1AF8` starts a motion in one of four places: 0 face, 1 and 2 hands, 3 the eyes' own (1800). Place 3 names
  only l_eye and r_eye, and is applied after the face.
- `sub_823B1CC0` reads a record on every second tick (60 ticks a second). A key with count n takes 2(n + 1) ticks; a key
  with count 0 in the very first record is there at once. So a key written at frame f is reached at the end of frame f + n.
- A turn (`sub_823B1940`) starts from the bone as it stands. A shift (`sub_823B0A78`) starts from the last key's value,
  reached or not. The unit is 0.01, and exactly the 23 bones of type 2 in the table at 0x820136FC take one:
  34-37, 39, 40, 42, 44-47, 49, 50, 57-66. Not the eyes, the lids, l/r_mayu_02, u_kuchi_00, d_kuchi_01 and the tongue.
- **A shift for one of those is not skipped.** The reader goes on 3 bytes instead of 9 and takes the six bytes x y z for a
  turn key (bone = x's low byte, count = its high byte). Nothing happens while that is no face bone (a zero shift); at
  30-66 that bone gets a turn of nonsense, at 119, 120, 121 and 123 the rest of the record is misread.
  `face_rig.build_track` leaves such shifts out, whatever a converter hands it.
- **One key a bone in a record.** With two, the second turn starts from the bone as it stands and the first is lost.
  `face_rig.build_track` wrote two in the first record (the value, and the first move), so each page's first move started
  from the face of the page before, for up to 60 frames. Now the first record sets the bone at frame 1's value and the
  moves start at frame 1, as in 2011's own tracks. 2K24's and the keyed faces of '12 to 2K17 go through the same writer.
- **The speaker's lips.** `sub_82695D80` runs for the page's speaker and starts 10000 (the talking face) in place 0, the
  scene face's own place; that is why the speaker's mouth can move where the track holds it shut.
- Checked by running these rules on scene 5603's twelve tracks: within 0.6 degrees of the wanted face, at most one frame
  early. Not yet played with the new writer.

## Seen in the game: '12 to 2K17's own faces (30 Dec 2026, hctp-baseline, exe_m38i, writer of 2e4d17538)

Each row twice, with the source's face and with none (the move: with the template's). Skin, lids, lips and nose whole in all.

- '13's entrance 101 (controls): teeth bared, then the mouth closing, as the track has it; without: mouth shut.
- 2K16's entrance 458 (bones): lids sinking to nearly shut, the mouth opening with teeth, as computed beforehand.
- '13's move 50285 (2011's faces called by number): the victim screams; with the template's he clenches his teeth.
- 458 worn by a woman (306): her nose the same with and without; lids and mouth move. Lids half shut over white eyes is the
  source's own: its eyes are turned up most of the time (11 degrees in the median, 12 there), the lids 14 down.
- Why a man's face fits a woman: shifts are added to the wearer's own place, and full turns fit because the rest turn of every
  face bone is the same in the 22 characters read (one exception: u_kuchi of ch100, 2.4 degrees). 2011's 522, 101 and
  629 only turn the nose (up to 13 degrees), never shift it.
- Lids past shut: '13 / 2K14's controls add up to -33.2 degrees at most in 76 motions (shut is -28). '12 has the same
  motion as bones, at -33.7: the original does it too, so nothing is held back.
- Not seen: '12, 2K14, 2K15 and 2K17 in the game (the same two ways of storing a face), a move's face over the shoulders.
