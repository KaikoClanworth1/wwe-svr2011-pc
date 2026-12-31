# Entrance pyro: prtcls.pac and the PRTC particle format

Work in progress, for drawing pyro in the Mod Maker's Full preview (checklist: "Full preview pyro").
For now the preview only lists an entrance's set ("Pyro plays in game, not here: 21 emitters: fireworks,
smoke, flashes"). [C] = checked in data, [L] = likely.

## The file

`pac/prtcls.pac` is an EPAC with these groups [C]:

| group | entries | what |
|---|---|---|
| PCE6 / LPE6 | 290 each, `0050` ... `8500` | a stock entrance's set, keyed by entrance number (`%04d`). LPE6 is the second copy (low-poly / other screen mode [L]) |
| PCCH / LPCH | 96, `5001` ... `5105` | created-entrance parts (kind 5, `/PCCH/%04d`) |
| PCGE / LPGE | 6, `GAME RYAL ECW_ INFE FREE JERI` | arena and show sets |
| PCGI | 0 | |

How the game picks a set (code) is in docs/OTHER_GAMES_ENTRANCES.md, "Pyro" (`sub_8275F548`, `sub_8275F490(kind, n)`,
name table at 0x82D60EC0).

## A set (PCE6/`nnnn`)

A PACH, ids [C]:

- **0 - 99**: the entrance's own emitters. 115 of the 290 sets have some (0-39 used, e.g. 104 Jericho 21, 176 28).
- **110 - 133, 210 - 223**: the same 38 light emitters in every set (byte-identical between 0100 and 0139; Light0001,
  Cross01/02, LightW). These are the stage lights [L].
- **16000**: which emitters share textures, not times: u32 count, then 36-byte records `{u32 2, f32 a, f32 b, 0 ...}`:
  emitter a uses b's (111, 112 ... -> 110).

An emitter is a PACH with up to 2 parts [C]:

- **part 0: `PRTC`**: the particle script. Header `PRTC 00060000 f0170000 04000100 ...` (version 0x600 [L]), then
  named chunks: `rootchk`, effect names (`Light`), and many `cmd_chk` command chunks (343,000 across all sets).
  The emitter's textures are named after `TexGroup` / `texture` (e.g. `Light0001`, `Smoke0001`, `FireW003`).
- **part 1**: the texture group, present only in the first emitter of a group (110 carries 22,048 bytes, while 111-133
  are 2,500 each and share it [L]). It holds `.dds` DXT5 images named like the TexGroup entries.

Texture name -> what it looks like (from the names; used by the preview's note): Hanabi / FireW = fireworks,
Fire0x = flames, Smoke = smoke, Tsubu (grains) = sparks, Tama (balls) = fireballs, Bo0x = jets, Light / Cross /
LG = flashes.

## Firing

In the entrance (EVP), the effect object is the cast of type `00000000 00010000` (Cena 139: object 11). Its
tracks sit in slots 11-18, 60-68 and 160-218 with sub-tracks y0/1/10/50+ [C]. No track starts a stage emitter: a
timetable does (30 Dec, read in code and data). Command 108 `<1> <emitter> <where, ff = off>` only hangs one on a person
or a prop (8 of 2011's entrances; source command 225 is converted to it).

**The timetable** is `pac/gm.pac`, group `GMEV`, name `%04d` = the number in the entrance's EVP, the same number that picks
its PCE6 set (`sub_824B0090`, from `sub_8275F8A0` / `sub_8275FB28`; `/PGEN/%04d` is tried first). It is the package format of the
backstage objects: PACH {0 rows, 1 `GMPD` {u32 rows, u32 words}, 2 words, 3 PACH {10000: places}, 4 models, 5 motions, 6}, each
part BPE. In all 286 GMEV of 2011 parts 4-6 are the same empty ones, and the loader (`sub_824B8020`) skips a missing part. A row is
u16 {id, type, words, first word}, little-endian. `sub_824B8AB8` makes an object for each. Its words are floats:

| word | meaning |
| --- | --- |
| 1 | emitter |
| 2, 3 | start: scene (0 / 5 / 10 / 15 / 20 ...), frame in it at 60 a second |
| 4, 5 | end: scene, frame |
| 6 | 0 = stop the emission, else remove it at the end |
| 7 | the sound again after so many updates, 0 once |
| 9 | not 0: the place is moved in height in some arenas (`sub_828B5678`) |
| 10 | sound, 0 none (the converter reads which ones 2011 has from the player's own gm.pac) |
| 11 | crowd / camera number, -1 none (not followed) |
| 12, 13 | handed on with the start (not followed) |

`sub_824BED98` / `sub_824BF3F8` compare them with the running scene and frame each update and call `sub_82152258` (start), `sub_82152268`
(stop), `sub_82152288` (remove) with pack slot 1. Types: 1 the entrance's own emitters; 8 and 9 the stage lights (110+, 210+), made or not by
the arena (`sub_828B56B8`); 2 and 10 as 1 with a condition; 6 (11 words), 11, 12 other timed things. Example: Kane 107 starts 0-2 at
scene 0 frame 60 and 10-23 at scene 20 frame 404.

The later games keep the format: SvR 2010 to 2K15 `pac/gm.pac` (WWE '13 also `gm_dlc01.pac`), 2K16 / 2K17 one
`pac/gimmick/gmevNNNN.pac` each, 2K17's as HSPC / SHDC. All 2,781 were read (2010 321, '12 302, '13 364, 2K14 434, 2K15 444, 2K16 455, 2K17
461), 1,068 of them with fireworks; for 96 % ('12 on) every row names an emitter that the entrance's PCE6 has. Undertaker 103, Triple H 102,
DX 700 and 702 have the same rows and scene lengths in 2011 and 2K15: the clock is the same.

## Next

1. Find the PRTC reader in the recompiled code (the loader is `sub_826A31B8`; follow it to the parser of `rootchk` /
   `cmd_chk`).
2. Decode the cmd_chk commands: emit rate, lifetime, velocity, gravity, size/colour/alpha over life, blend.
3. Map the effect object's track events to emitter ids and positions.
4. A small CPU particle system in the Mod Maker (billboards, additive / alpha blend) drawn in the preview's scene.
