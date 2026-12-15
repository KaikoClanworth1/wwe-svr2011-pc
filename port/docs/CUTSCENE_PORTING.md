# Cutscenes from other games in Story Designer - research and plan

15 December 2026. Research only: nothing is built and no game was run. From player suggestion 20261214-220240-bae6bd.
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

- **A moment names its scene by plain number**: u16 at +0 (4025 = PROMO: TAUNT). +16: six people. From +68: the
  captions the player types, 260 bytes each. There is no recorded speech. [D]
- **A scene's pages** are the script's slots 0, 5, 10 ... (answers use 10-12, 20-22, 30-32): up to 8, about one per
  caption. Up to 5 people in a stock scene; the moment has room for 6. [D]
- **Location mask** (entry +10): 01 ring, 08 GM's office, 10 outside / car park, 80 restaurant, 7F anywhere. [L]
- **Track bank:** y0 body, y1 face, y2 / y3 hands per person; the camera; the props. Median 0.47 MB unpacked,
  largest 2.87 MB (Road to WrestleMania's: 3.44 MB). [D]

**New scenes can be added, not only replaced** (from code and data; not run):
- The game looks a script up by number in every EVP group (already used by ported entrances and victory scenes). [C]
- It treats a scene number from **4000 to 4999** as Story Designer's (`sub_82761530`). Numbers 4354-4999 are free, 646 of
  them. [C]
- The menu parser (`sub_82646660`) takes its counts from the data; only the **17 categories are fixed**. New scenes go into
  existing categories. [C]
- Open [?]: whether the list screen itself has a row limit; how many captions a new scene offers; special cases for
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
  re-cut by Yuke's between the games and not compared. Three branching / commentary scenes stand elsewhere (0.3 m and 2.7 m off:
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
| people | the converter puts generic bodies in; Story Designer puts the player's cast there [L: the first test shows it] |
| who stands where | the cast fills the script's people slots: 2011's scenes use 0-6, and 20 Universe scenes also use 7 (the manager). Those need moving to a free slot (small, [?] how the game maps its six cast places to slots) |
| fingers | only the first person's: **extend to all** (small) |
| faces | a stock 2011 face loop stands in; no lip movement matched to the scene. The source's face rig is **not** converted (large, skip at first) |
| lights / effects | an entrance's lights stand in: wrong for a scene. **Use the nearest stock scene's, or none** (small) |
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
- **How many fit:** 646 free numbers; about 400 in RSC3's table, more over the four pacs. Only the playing scene is in memory, so
  the count costs disk space (0.2-3 MB a scene unpacked). Cap a scene at the largest stock size until a bigger one is proven.
- **Numbers are given per PC**, as mod superstar ids are: two mods can't clash.
- **Mod removed:** today a story with an unknown number would ask for a script that isn't there; what the game then does is not
  known [?]. So extend `story_mods.cpp`: note each moment's mod scene beside the save, put a stock stand-in (same number of
  people and location) when the mod is gone, and the scene back when it returns. The caption text stays.
- **Online:** matches don't play these scenes. Sharing a story through Community Creations is the risk: story uploads are **not
  checked for mods today**. Refuse a story with a mod scene, with the existing "uses mods" message.
- **Android / Switch:** the same game code. The Android launcher has to learn the new type. Converting and viewing are PC only. Untested.

## 7. Plan

| step | what | cost | risk |
|---|---|---|---|
| **1. First proof** | below | small, no game code; one game slot | the result decides the rest |
| 2. New numbers and menu rows | a scene as its own number in the menu, named, next to the stock ones; row limit, captions | medium (game code) | medium: list screen not read yet |
| 3. Missing scenes | the stand-in notes; the upload refusal | small to medium | low |
| 4. Converter | `cutscene_port.py` (list / convert): '13 Story Designer + Universe; fingers for all, lights, missing props, sounds | medium | low: 1 cm already |
| 5. Viewer | Full preview for scenes: everyone drawn with a stand-in body, pages | medium | low to medium |
| 6. Mod Maker page + `type=cutscene` | pick a disc, browse, watch, tick, build; launchers install it; manual and format docs | medium | low |
| 7. Real superstars in the viewer, rooms | | large | medium |
| 8. Story-mode scenes ('12, '13, 2K14, 2K15, then 2010) | page cutting, sets, special props | large | high: people, rooms and story props are specific |

Steps 1-6 make a complete feature. 7 and 8 are worth deciding later.

### The first proof

**Not a WWE '12 or SvR 2010 Story Designer scene**: 2011 has those, so a success would look the same as the stock game.

Use **WWE '13's Universe scene 5206 "Skirmish 2"**: three people in the ring, new to 2011, only the belts every
scene carries. It has the same people slots (0, 1, 2), the same four pages and the same three props as 2011's 4062
"PRE-MATCH: RESPECT", so a difference on screen can only be the scene itself.
1. A test pack puts it in place of 4062 (`pacentry evt\RSC0.pac EVPU / EVTU 4062`). No game code changes.
2. On a copied story whose moment uses that scene, play it hidden: shots per page show the cast, the camera and the captions.
3. In the same run, a second moment patched to a **new number (4400)** shows whether the game plays a number that isn't in its menu, and
   a third patched to a number with **no script** shows what a removed mod would do.

That answers the three biggest open questions in one game slot.
