# SYM's file formats against HCTP's

Marks: **[p]** proven: every file of stages 20-38 parses, and the result was looked at in a rendered picture; **[d]** read in
the data; **[c]** read in the program; **[l]** likely. "Same" = HCTP's reader is used unchanged. HCTP's formats:
`port/docs/hctp_modding/80_source_decoding.md`. Nothing here was seen in a played game.

## 1. Containers

| part | against HCTP |
|---|---|
| disc file system, EPAC, PACH, BPE | same [p] |
| **DPAC** (`M.PAC` and others) | entry names are 4 characters, filled with spaces: `STG `, `APP `, `TAG ` [p] |
| `MOT` entries | each entry is **one** motion bank, not a list of numbered banks [p] |
| texture bank (200) | same [p]; stages 22, 34, 38 have a second one, 201 [p] |

`M.PAC` MOT: `STG ` lights, 15000 + 10 x stage + 0-3 the men's, + 4-7 the room's (no men in it); `APP ` acts at objects, and
the bystanders 10700-10761; `TAG ` acts of two, and the gate exits 15900-15921.

## 2. Stage folder

| entry | what | against HCTP |
|---|---|---|
| 0-99 | room models, YOBJ | same [p] |
| 200, 201 | textures | same; **names match whatever their case** (SP3D01 in a model, sp3d01 in the bank): without that the bystanders are grey [p] |
| 999 | room collision, HMD | same records [p]; stages 26, 28, 33, 38 hold **no floor triangles** (2011's own floor at 0 serves) [d] |
| 1000 + 10 n | model of object n of 50000 | same rule [p] |
| 10000 + 10 n | collision of weapon n lying in the room (10050 the table, 11010 / 11030 cars) | SYM only [d], not converted |
| 50000 | placed objects, text | same fields [p]; read to the first `;`; n 163-165 with `w t` = the VIP Room's table and sofas; `w` without `t` = a weapon [c] |
| 50001 | draw letters, text | same letters [p]; `h`, `g` not known |
| 50004-50006 | walking points, cameras, posts, text | re_sym_world.md |
| 50100 | place table of the gimmicks | section 4 |
| 50101 | their models and collisions | YOBJ, HMD: same [p] |
| 50102 | their motions | section 3 |
| 50103 | the gimmicks' records | section 4 |

Textures named but on no bank of the disc: `kage_5`, `kabe_test`, `n07_02` [d]. Heights: Boiler Room floors at -42.6, -32.6
and 0, Station -9.8, The World -12 (y points down).

## 3. Motion bank

Head (256 event sizes), directory (`key u32, offset u32, frames u32, -`), key = id << 16 | variant << 8 | track: as HCTP [p].
Three differences:

1. **Ids carry 0x4000** in some banks: use the low 14 bits (0x7FFF ends the list).
2. **Stream**: a byte under 0x80 skips that many frames; else a record of `(byte & 0x7F) * 2` bytes, filled up to an even
   size. HCTP: skips under 0x60, sizes to the byte. The fill byte has to be cut off again by reading the pose.
3. **Wide bone types** (16-bit y, z of neck, hand and toe) in every bank.

`sym_motion.py` writes HCTP's layout, `hctp/mot/hctp2ymks.py` does the rest. Proof: every track of APP and TAG but 90 and 491
(tracks y 11, 12, 30-32: not needed) reads to its last byte; the compared acts equal HCTP's (re_sym_vs_hctp.md 5.1).
A screen fade is event 18 in the act itself.

## 4. Gimmicks

`50100/10000.bin` places, 50103 records: 124 bytes each, from id 200 to 489. What each field does by type: `sym_gimmicks.py`
(head) and `re_sym_vs_hctp.md` 1. What the converter had to know:

- **Ids 200-489** have a record; 100-103 are the parked cars (code only: model 1000 + id, broken + 10; collision 2000 + id).
- Turn order x, then y, then z, all three used by the steam jets [c][p].
- At rest an object plays motion p1 (type 43, the lockers: **p2**); hit: p2. A record with no rest motion stands still.
- Many objects are drawn only later (broken model, fallen part): own model numbers in the record.
- Areas are boxes on the floor: middle, turn, half sizes, and a height range.

## 5. Emitters (types 0-3, 5, 48, 61, 70)

Read in `CParticleInitBaseParam` 0x2e4c90, `LocalAction` 0x2e6550, `LoacalActionInitParticle` 0x2e6850 [c]:

| field | meaning |
|---|---|
| h0 | particles at most |
| h1, h2 | tries an update, each born 1 time in h2 |
| h3, h4 | life in updates, and up to h4 more |
| f0 | place, + or - |
| f1, f2 | speed along the emitter's -z; part of it that goes any way |
| f3-f5 | scale of the model (a flat square) |
| f6-f8, f15 | steady drift; f15 more of it down |
| f9, f10 | growth of the scale an update: f9 + pi x f10 (**the same for all**: the program has no random part there) |
| f11 | spin, + or - |
| f12, f13 | end of the fade in, start of the fade out, as parts of the life |
| f14 | gravity |

Types 1, 3 and 70 are drawn additive. Types 5, 47, 48, 70 are made switched off and wait for another object; type 2 runs
p-times on and off; 0 and 1 always.

## 6. Tables in the program (its symbol names are in the file)

| table | what |
|---|---|
| `tblGateStg` | byte pairs (stage, gate there), from gate 115 |
| `tblGateAct` | u16 exit act per gate |
| `start_pos_tbl_stage`, `start_pos_tbl_arena` | middle of each stage; men round it, rows by number of teams. Rows 5 to 7 put everyone past the fourth on the middle, so row 8 serves 6 men |
| `arenaName_option` | the 14 areas of the menu |

`M.PAC` WPON / PROP: the weapons' settings, text `{model, class, sound, sound, hit spheres}`.
