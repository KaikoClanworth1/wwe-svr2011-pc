# Cutscenes from other games in Story Designer - research and plan

15 December 2026. Research, then the first proof in the game (section 8). No game or tool code is changed. From player suggestion 20261214-220240-bae6bd.
Tags: **[D]** checked on the game files, **[C]** read in the game's code, **[L]** likely, **[?]** open.

## 1. The short answer

- It can be done, and most of the converter exists. A Story Designer scene is **the same kind of file as an entrance**:
  an EVP script (people, camera, props, places) and an EVT track bank. [D]
- **SvR 2010 and WWE '12 Story Designer scenes are not worth porting**: 2011 already has them. The new material is in
  **WWE '13** (2K14 and 2K15 carry the same bank on): 56 more Story Designer scenes and 106 generic Universe scenes
  made for any superstars.
- The converter written for entrances already turns those into 2011 scenes, with every person, the camera and the
  props. Measured against scenes both games ship, bodies are about **1 cm** from Yuke's own 2011 version. [D]
- New work: the menu list, safe handling of a missing scene, finger / face / sound polish, and a viewer with more than
  two people.

## 2. How SvR 2011's Story Designer scenes work

| piece | where | what |
|---|---|---|
| the scenes | `pac\evt\RSC0-3.pac`, groups EVPU-X / EVTU-X | 198 scripts, numbers 4000-4353 [D] |
| the menu list | `pac\menu\sas.pac`, entry `SASE/DATA`, child 0 | 17 categories, 194 scenes of 24 bytes: flags, location mask, scene number, name string, description string [D] |
| "(Ans 1-3)" sets | same entry, child 3 | which scenes are the answers of a BRANCHING scene [D] |
| stock stories | `sas.pac` `SAS0-5/0000-0003` | per language [D] |
| the player's story | `Saves\NNScriptShow.sas` | 500 moments of 4056 bytes |

- **A moment names its scene by plain number**: u16 at +0 (4025 = PROMO: TAUNT). +5 how many people, +8 / +12 the first and
  last page to play. +16: six people of 8 bytes: superstar id, then **which of the script's people he plays** (+3). +64: 12
  captions of 260 bytes: page, type (1 a person of the scene, 3 a commentator), who, 0, text. There is no recorded speech. [D]
- **A scene's pages** are the script's slots 0, 5, 10 ... (answers use 10-12, 20-22, 30-32): up to 8, about one per
  caption. Up to 5 people in a stock scene; the moment has room for 6. [D]
- **Location mask** (entry +10): 01 ring, 08 GM's office, 10 outside / car park, 80 restaurant, 7F anywhere. [L]
- **Track bank:** y0 body, y1 face, y2 / y3 hands per person; the camera; the props. Median 0.47 MB unpacked,
  largest 2.87 MB (Road to WrestleMania's: 3.44 MB). [D]

**New scenes can be added, not only replaced** (seen in the game: section 8):
- The game looks a script up by number in every EVP group (already used by ported entrances and victory scenes). [C]
- It treats a scene number from **4000 to 4999** as Story Designer's (`sub_82761530`). Numbers 4354-4999 are free, 646 of
  them. [C]
- The menu parser (`sub_82646660`) takes its counts from the data; only the **17 categories are fixed**. New scenes go into
  existing categories. [C]
- Open [?]: whether the list screen itself has a row limit; how the scene editor treats a scene that isn't in the menu; special cases for
  certain scene numbers elsewhere in the code.

## 3. The other games

| game | Story Designer | generic Universe scenes | story-mode scenes (in-engine) | pre-rendered movies |
|---|---|---|---|---|
| **SvR 2010** | 109, **all in 2011** (same numbers; 54 of 55 compared have the same track lengths) | none found | 367 Road to WrestleMania (Season0-3), many of them short intro pieces | the opening only |
| **WWE '12** | 201: 2011's 198 + 3 WCW show intros | none found as scripts | 170 Road to WrestleMania (Season0-5) + 27 intros | `movies\season`: loading screens only |
| **WWE '13** | 254: 2011's 198 + **56 new** (APA office and card game, titantron messages, conchairto, stable betrayal, tag upset, 4 new branching sets ...; 18 are Attitude Era show intros) | **106** (5000-5661: attacks, run-ins, betrayals, belts, hand-shakes) | 67 Attitude Era | 23 `.bik2`, 1.6 GB |
| **2K14** | 263: '13's + 11 WrestleMania intros | the same 106 | 71 (30 Years of WrestleMania) | 33 `.bik2`, 1.8 GB |
| **2K15** | no Story Designer in the game, but the same 263 scenes are on the disc (`Universe04-08.pac`) | the same 106 | 61 (2K Showcase) | 23 `.bk2` + 2 NXT |

- The counts are scripts in the files [D]; what each looks like was not watched.
- 2K15 was found: `D:\Roms\Xbox 360\WWE\WWE 2K15.iso`, read directly. Nothing was extracted or downloaded.
- **Movies are a separate job.** Story Designer has only match and scene moments, so a movie moment would be a new kind. Converting
  the files is solved (`bink2_convert.py`). Suggest leaving them out.
- **SvR 2007** has 170-odd season scenes in the older script form (a converter exists for its entrances), **HCTP** keeps scripts in
  `SEVP` as its entrances. Both would probably work later, after the five above; not tested. [L]

## 4. What converts today

Run offline with the current tools, unchanged (`tools/wwe13_entrance.py convert`, `svr10_entrance.py`):

- **WWE '13's new scenes: 162 of 162 converted** (56 Story Designer, 106 Universe), about 11 s each. Median 0.3 MB, largest 1.0 MB
  (the largest stock scene: 2.9 MB). 8 + 2 of them use a prop 2011 lacks.
- **Accuracy:** 24 random Story Designer scenes both games ship, 343 body and camera tracks of the same length. Bodies: median 0.9 cm
  from Yuke's 2011 version, 90% within 1.2 cm; floor position median 0.0 cm. Cameras were not measured here. 46 tracks were
  re-cut by Yuke's between the games and not compared. Two scenes (4338, 4040) stand elsewhere (0.3 m and 2.7 m off:
  another desk or spot). [D]
- **Story-mode scenes:** 3 each from WWE '12, 2K14 and 2K15 converted. SvR 2010: 49 of Season0's 81 did; the rest stop in the
  script reader (a longer script tail, [L]) and need a fix.
- "Converted" means the files are written and read back. None has been seen moving yet.

| piece | state |
|---|---|
| bodies, all people | done |
| camera (cuts, zoom, both angles) | done; the third camera track (y2) is dropped |
| ropes, turnbuckles | done |
| props | done where 2011 has the prop (see above). Missing ones can be added as entrance props are now |
| cars and bikes | done for the known models |
| people | the converter puts generic bodies in; Story Designer puts the player's cast there [seen, section 8] |
| who stands where | the cast fills the script's people slots: 2011's scenes use 0-6, and 20 Universe scenes also use 7 (the manager). The moment names the script's person itself, so they may work as they are [L] |
| fingers | only the first person's: **extending it to all is one line**, done for the proof and right in the game |
| faces | a stock 2011 face loop stands in; no lip movement matched to the scene. The source's face rig is **not** converted (large, skip at first) |
| lights / effects | an entrance's lights stand in: wrong for a scene. **Use the nearest stock scene's, or none** (small; none were used in the proof, and the ring looked right) |
| sound effects | unmapped events are dropped. Needs a table of ids (medium) |
| speech | none needed: Story Designer uses typed captions. Story-mode scenes lose their voices |
| pages | Story Designer and Universe scenes already come in pages. **Story-mode scenes are one long take**: they need cutting into pages at the camera cuts (medium, [?]) |
| rooms | scenes in the ring, on the ramp and in generic backstage rooms fit 2011's. Story-mode sets that exist only in the source game need their room ported first |

## 5. The viewer in the Mod Maker

The **Full preview** window already plays a whole entrance or victory scene: body, fingers, camera, zoom, props, arena, sound,
timeline (`modmaker/full_preview.cpp`). Victory scenes are the same thing as a cutscene with one person drawn.

| needed | size |
|---|---|
| read scenes from RSC / Season pacs and from a pack, all slots instead of five | small |
| draw every person: the renderer holds one model (+ a dummy). Step 1: one body model drawn once per person, each with its own clip (the draw call already takes a clip), tinted per person | small to medium |
| step 2: a real superstar per person (up to 6 models loaded at once) | large |
| page buttons, sample captions, a list of scenes per game disc with names and people | medium |
| backstage rooms behind the scene (the arena loader reads bg pacs; rooms not tried) | medium, [?] |

## 6. As a mod

- **New type `type=cutscene`**, folder `Mods\Cutscenes\<id>`: a manifest (name, description, category, people, locations, source game)
  plus the EVP / EVT files. One mod can hold many scenes. Not `type=moves`: online compares move packs, and a scene must not
  stop two players from meeting.
- **Into the game:** the existing overlay (`pacentry`) puts scripts in a copy of `RSC3.pac`. The menu rows are added to
  `SASE/DATA` as the game reads it, so several mods can't overwrite each other's list. Names through the port's own strings.
- **How many fit:** 646 free numbers; about 400 in RSC3's table, more over the four pacs. A show loads all its scenes' scripts (30-110 KB each) at once but
  the tracks of one scene at a time, so the count costs disk space (0.2-3 MB a scene unpacked). Cap a scene at the largest stock size until a bigger one is proven.
- **Numbers are given per PC**, as mod superstar ids are: two mods can't clash.
- **Mod removed:** today a story with an unknown number **crashes the game while the show loads** (section 8). This has to be fixed
  before any release of the feature. Extend `story_mods.cpp`: note each moment's mod scene beside the save, put a stock stand-in (same number of
  people and location) when the mod is gone, and the scene back when it returns. The caption text stays.
- **Online:** matches don't play these scenes. Sharing a story through Community Creations is the risk: story uploads are **not
  checked for mods today**. Refuse a story with a mod scene, with the existing "uses mods" message.
- **Android / Switch:** the same game code. The Android launcher has to learn the new type. Converting and viewing are PC only. Untested.

## 7. Plan

| step | what | cost | risk |
|---|---|---|---|
| **1. First proof** | section 8 | **done** | it plays; a missing scene crashes |
| 2. New numbers and menu rows | a scene as its own number in the menu, named, next to the stock ones; row limit, captions | medium (game code) | medium: list screen not read yet |
| 3. Missing scenes | the crash stopped in the game itself (a stock scene in its place), then the stand-in notes and the upload refusal | small to medium | low; **must ship with step 2** |
| 4. Converter | `cutscene_port.py` (list / convert): '13 Story Designer + Universe; fingers for all, lights, missing props, sounds | medium | low: 1 cm already |
| 5. Viewer | Full preview for scenes: everyone drawn with a stand-in body, pages | medium | low to medium |
| 6. Mod Maker page + `type=cutscene` | pick a disc, browse, watch, tick, build; launchers install it; manual and format docs | medium | low |
| 7. Real superstars in the viewer, rooms | | large | medium |
| 8. Story-mode scenes ('12, '13, 2K14, 2K15, then 2010) | page cutting, sets, special props | large | high: people, rooms and story props are specific |

Steps 1-6 make a complete feature. 7 and 8 are worth deciding later.

## 8. The first proof (15 December 2026)

Three hidden, muted runs of the 2.2.8 candidate (f203a2c7) in `svrtest\game2`, no code changes. A move pack put three things into the overlay:
'13's 5206 "Skirmish 2" in place of 2011's 4062, '13's 5200 "Hegemony" as the new number 4400, and an edited copy of the sample story
THE ANIMAL UNLEASHED (its first moments use these scenes). Story Designer -> LIST -> PLAY.

![The proof](cutscene_proof.jpg)

| tried | result |
|---|---|
| **5206 in place of 4062** | **plays**: Batista, Jericho and Big Show in the ring, bodies, fingers of all three, camera cuts and captions |
| **4400, a number the game never had** | **plays**: Orton and Cena, with captions. It is not in the scene menu; PLAY doesn't need it there |
| the story after them | goes on: the stock Batista promo played as it should |
| **4777, a number with no script** | **the game crashes** (reading a bad address, guest lr 826BB8DC) about 5 s after the show starts loading, once it has looked for the script in every group; seen once. With only that moment put back to its own scene, the same story played: the missing script is the cause |

Notes:
- The belt props each person carries stayed hidden, as in stock scenes when nobody is champion. A scene with a visible prop wasn't tried.
- In 5200 the camera cuts to a close view of the titantron for a moment. The camera keys are the source's own; whether WWE '13 shows
  the same there isn't known.
- Seen in stills, about two a second, not as video. Faces use the stand-in track and looked neutral; not judged closely.
- **No side-by-side with the WWE '13 original**: it would need the real game or an emulator.
- Not tried: opening such a moment in the scene editor, saving the story, backstage scenes, Android, Switch.

Kit: `E:\SvR2011 Work\cutscene` (build.py, the pack, shots).
