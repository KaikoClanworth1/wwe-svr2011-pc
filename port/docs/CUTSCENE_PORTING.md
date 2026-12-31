# Cutscenes from other games in Story Designer

15 December 2026. Sections 1-8: the research, the plan and the first proof, as written before anything was built. **Section 9: what was built for 2.2.8
and what was tested.** From player suggestion 20261214-220240-bae6bd.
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
| props | done where 2011 has the prop (see above; in a hand: "A prop in a hand" below). Missing ones can be added as entrance props are now |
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


## 9. What was built (2.2.8)

Steps 2-6 of the plan. The player's side is in `docs/MOD_MAKER_MANUAL.md` (Cutscenes tab), the file format in `docs/SVRMOD_FORMAT.md` 3.12.

**In the game** (`src/cutscene_mods.cpp`, with `story_mods.cpp`, `move_packs.cpp`, `superstar_mods.cpp`, `title_new.cpp`, `online.cpp`)
- The scenes of every `Mods\Cutscenes\<id>` go into one generated pack, `Mods\SuperstarOverlay\cutscenes\all`, which the move pack merge takes. `made.txt`
  says what it was made from; it is deleted first and written last, so a start stopped at any moment makes the pack again.
- **Numbers** are given on each PC (`Mods\Cutscenes\numbers.txt`, 4354-4999) and never written into a mod.
- **The list:** each scene is in its own one of the game's 17 categories, after the game's scenes, sorted by name, with its game in front: `[WWE13] ASSAULT WITH
  CHAIR 1` (the user's choice, 15 December; the first build had a category MODDED in FOUND's place - the screen has 17 rows and no more). A scene of no known game is `[MOD]`.
  A scene's section is the source menu's, except that the PRE-MATCH and POST-MATCH scenes where somebody is attacked are in ATTACK (`ATTACKS` in `cutscene_port.py`): ATTACK 58,
  POST-MATCH 27, MID-MATCH 18, PRE-MATCH 13, ENCOUNTER 1.
  The three games hold the same scenes under the same numbers, so one installed from two of them is listed once, the first game's. The other keeps its number and files for
  the stories that use it, and either stands in for the other when only one is installed.
- **A scene that isn't there** plays one of the game's own talking scenes, chosen by the moment's people; the story keeps its number. The cast is read from the story
  being edited (`*82EC4C88` +40) or played (`*82EC4C84`, its moments at +3048, how many at +3052). In memory a cast entry is u16 id, attire, FF, role.
- **Stories** remember their scenes' keys beside the saves (`Saves\.universe\story_scenes.txt`). A key with another number here is put right at the start.
- A caption whose speaker isn't installed has no name and a blank picture (it crashed at 0x11).
- A modded scene has no picture of its own in the moment list: it gets one of the game's (`/RSCP/<number>` of `menuHD.pac`).
- Community Creations refuses a story that uses modded scenes.

**Converter** (`tools/cutscene_port.py`): 117 scenes each in WWE '13, 2K14 and 2K15, the same ones. All 117 of '13 were converted: people, pages and track lengths equal the source's.
Left out: show intros (built around that game's movies), scenes with a choice, in a backstage room, or with a prop 2011 doesn't have. Not converted: voices, sounds, the source's facial animation.

**Tested in hidden runs on the PC**
| what | result |
|---|---|
| 117 scenes in the list; pick, save, reload, play | works (the list in its final layout: ATTACK has 5 pages, long names are narrowed to fit; picked and played) |
| one scene from '13 and 2K14 | listed once; the hidden copy plays; with '13's uninstalled, 2K14's plays in its place |
| visible prop (chair), one page, six people, role 7 | play, and the story goes on into its match |
| missing scenes, also with six people and an uninstalled superstar: play and editor | no crash; a stand-in that fits the cast |
| an old story with KNOCKED OUT and MONEY FOUND, mods on and off | opens and plays |
| Mod Maker file, launcher install, saved story | plays |
| numbers.txt lost; another number; two mods with one scene | put right; one copy, or two named entries |
| start-up stopped at five points | the next start makes the same files |
| a story saved again while its mod is missing | the file and its notes stay the same |
| Community Creations (private test server) | a story with modded scenes, installed or not, is refused; one without them uploads |
| 117 scenes: first start / later starts | about 6 s more, once / no extra |

2K14 and 2K15: all 117 of each convert too (files only). Not tested: a phone, the Switch, how each of the 117 looks in the game, and a side-by-side with WWE '13 itself.

**A trap for test stories:** a sample story's moment in `sas.pac` (SAS0) is laid out differently from a saved one: captions at +64 (12 of 260 bytes), the cast's role one byte
earlier. A thirteenth caption overwrites the moment's choice record, and the scene then waits for a choice that never comes.

## 10. Every game's generic scenes, compared by content (15 December 2026)

The user asked for SvR 2010, WWE '12, 2K16, 2K17 and 2K18 too, "all scenes with 0 duplication". Files only. Compared: every person's joints and every camera, at seven points of every page
(2010 against 2011: the track bytes; '12 against 2011: joint positions after conversion).

| game | generic scenes | already in SvR 2011 | the same 117 | left out | new |
|---|---|---|---|---|---|
| SvR 2010 | 109 | 109 | - | 0 | **0** |
| WWE '12 | 201 | 198 | - | 3 show intros (WCW) | **0** |
| WWE '13 | 360 | 198 | 117 | 45: 20 with a choice, 18 show intros, 4 in a backstage room, 2 with a missing prop, 1 copy (4651 = 4009) | **117** |
| 2K14, 2K15 | 369 each | 197 | 117 | 55: the same 20, 4 and 2, and 29 show intros | 0 |
| 2K16, 2K17 | 93 each | 9 | 79 | 5 of the above | 0 |

- **Same scene** means: the same people and pages, and on the tracks of equal length a typical joint within 3 degrees (3 cm against 2011). The real values are far from the limit: 2010 against 2011: 1,974 of 2,046
  person and camera tracks are byte for byte equal; '12 against 2011: 0.8 cm typical, 2.1 cm the worst scene; '13 against 2K14: 0.01 degrees.
- **Near misses, all taken as the same scene:** 2K16 / 2K17 have other arm movement for one person in 4109 2 ON 1, 4116 GUEST ATTACK and 4249 HELP FROM FRIENDS (4-10 degrees), and other cameras in 4123, 5002, 5202, 5401, 5630, 5631 and
  5634. 5002 ATTACK THIRD PERSON 1 has one longer person track from 2K14 on. 4351 WHOSE CHAIR? (Ans1), 4066, 4121 and 4212 were re-cut on one page. 5415 DISPUTE WITH A GUEST 1 is 5401 with one person instead of two: both are offered.
- **Story modes** aren't generic scenes (fixed people, voices, sets, one long take): about 367 in 2010, 197 in '12, 67 in '13, 71 in 2K14, 61 in 2K15, 74 in 2K16 (the Austin showcase).
- 2K16 and 2K17 read with the present converter, so nothing there needs new format work. They aren't offered: they would add no scene.
- **WWE 2K18** has no Xbox 360 version. Its files would need a reader of their own, and its scenes were not seen.
- **What could still be had from '13:** the 20 scenes with a choice (five sets: the question and three answers), 2 scenes with a prop to port, 4 backstage ones with their room.

## 11. Story Designer scenes around an exhibition match: a reading (29 December 2026; nothing built or run)

Asked by Main after a player's idea (Universe cutscenes in exhibition matches; EXTRA_UNIVERSE.md 43.3 has why Universe's own scenes can't
be used there). The idea: a Story Designer scene (4000-4999) before an exhibition match or after it, with the match's own people cast in.
Read by the Cutscene Porting and Universe chats. **[C]** = read in the game's code, **[seen]** = seen in an earlier test game, **[?]** = not known.

**Read [C]**
- A one-scene story can be made in memory with no `.sas` behind it: `sub_82761198` frees an old play object, makes a new one (3152 bytes,
  `sub_8262B270`, constructor `sub_8262AE28`; freed by `sub_822FC588`), builds a default story header (20112 bytes, `sub_82628680`), gives it
  to the play object (`sub_8262A1E8`), builds one moment on the stack (`sub_82627FB0`: scene number, the script's own people as cast, first /
  last page `sub_82626608` / `sub_82626618`), then `sub_82629870(play, 0)` and `sub_8262A6A0(play, moment, 1)`.
- It reads its scene from an object at `*0x82EDE668` (+4 the number). Its caller `sub_82761530` has no direct caller found (a table entry or
  dead code): its steps would be copied, not called.
- `sub_827617B8` (a 272-byte object's constructor) frees the play object (`sub_8262B078`, 0 into `0x82EC4C84`); it doesn't make one.
- A match moment checks its people against its type (`sub_8266AE90`, also `sub_826356B0`), so not every exhibition type would pass.
- Scenes that fit two people in the ring, from the scripts' people (the cast's role byte must name these, not always 0 and 1):
  PRE-MATCH 4107 Kicked (0,2), 4111 Object (0,2), 4112 Big Dive (0,2), 4113 Under the Ring (0,2), 4246 Undertaker Arrives (0,1);
  POST-MATCH 4156 Hand-Shake (0,1), 4160 Title Win (0,1), 4162 Rumble (0,1), 4150 Not Done (0,2), 4151 Reversed (0,2), 4157 Bitter (0,2),
  4261 Carried Away (0,5: 5 the Diva's place). 4160, 4162 and 4246 are special cases by name. Which role wins or attacks isn't read.
- The scene list (`SASE/DATA` child 0) has no people count; that is in the EVP script.

**Seen [seen]** (earlier Story Designer tests, not for this idea)
- A scene moment goes on into its match moment.
- At a story's end PLAY lands on the practice ring, "Press START button For Main Menu", not back in the LIST.
- A 13th caption overwrites the moment's choice record and the scene then waits for ever (section 9's trap).

**Not known [?]**
- What PLAY in the LIST calls; whether a play object can hold scene, match, scene built this way.
- What playing a story writes (the `.sas`, the save, a "played" mark, achievements, records). PREVIEW in the editor saves the story first;
  the player was never compared before and after.
- Whether a scene plays with no captions.

**What it would take**
1. A proof run, about a day: at an exhibition's match start, a one-scene story built the `sub_82761198` way (4107, the two people), then on
   into the ordinary match; the save compared byte for byte before and after.
2. If it holds: the post-match side at the result (the winner known), the story's end replaced by the exhibition's own way on, a scene pool
   with each scene's roles, captions (texts in five languages) or none, a setting.
3. Proof rows: match types, women, mods, a missing modded scene (`cutscene_mods.cpp`'s stand-in reads the play object's moments at +3048 /
   +3052, so ours must be laid out as the game's).
Several days after 1, medium risk (the play object's life and the change of mode, Story Designer to exhibition and back). One on one only
(no fitting scene for tag or more). A scene before and after the match, not run-ins during it.

## 12. Exhibition scenes, the second reading (29 December 2026; read in code and data, nothing run)

Decided for 2.3.0. The Universe chat leads (`src/exhib_scenes.cpp`: hooks, choice, setting). **[C]** read in code, **[D]** measured in the
scene files, **[?]** open.

**Launch block** [C]: `*0x82E3DDFC` (`sub_82573EA8`), 23,824 bytes. +76 story number (0-9 a save slot, 100-102 built in, no `.sas`), +80 u16 moment
to start at (FFFF: the start), +84 / +88 / +92 the player's own cast entry, +96 what the menu asked for, +108 the runner's kind (0 start,
1 editor preview, 2 go on after a scene or match), +128 people data (`sub_82573EB8`), +5872 match setup (`sub_82573EF8`, 2,808 bytes, its scene
list at its +500), +8680, +8696. Game mode number: `sub_825740C8()` + 10416 (8 story runner, 9 Story Designer's menus).

**App states** [C]: `*0x82E35464` is the mode; `sub_8286E4C0(mode, factory)` puts a 4-byte factory object at mode +8. Its vtable: `0x820031A0` show
(menus, a match and a scene all run in it), `0x820059DC` clean up and build again (every ordinary way on), `0x820059E0` the story runner
(112 bytes, `sub_822FEA90`, update `sub_822FF130`).

**PLAY's own call** [C]: there is no direct one. The show's leaving function `sub_82250340` decides:
mode number 8 (a scene or match of a story ended) -> +108 = 2, runner; mode 9 with +96 == 0 (PLAY) -> +108 = 0, runner; +96 == 1 (PREVIEW) -> +108 = 1,
runner; everything else, an exhibition's menus and its match too -> `0x820059DC`. So that function is the one place for both sides: before
the match (the menus' show ends) and after it (the match's show ends).

**The runner** [C]: +40 play object, +64 kind, +68 stage. 0 `sub_822FCE50` makes the play object (`sub_8262B270`) -> 1 -> 3 `sub_822FB458` header
(`sub_8262A1E8(play, header)`, `sub_82629870(play, moment)`) -> 4 `sub_822FB6E0` moments (`sub_8262A6A0(play, moments, count)`) -> 7 `sub_822FEBF0` /
`sub_822FDCD8` fill the match setup for a scene and go to the show -> (kind 2) 5 `sub_822FD800` result, branch, on -> 8 `sub_822FD0B0` the end.
**The end** goes to `0x820059DC` too and frees the play object (`sub_822FC588`): the same way on as from the menus. Only the editor's
preview goes back to the show.

**The route** (proposal, [?] until run): after `sub_82250340` has done its work and left a `0x820059DC` factory at mode +8, keep a copy of the setup,
set +76 = 100, +80 = FFFF, +108 = 0 and make the factory `0x820059E0`. While our flag is on, hand our own header and one moment to
`sub_8262A1E8` and `sub_8262A6A0`. At `sub_822FD0B0` (kind not the editor's) put the setup and the mode number back; its own `0x820059DC` then goes on
into the match, or into the menu after it.
- `sub_822FDCD8` overwrites the match setup and mode number and touches the people data (+128; no pointers found in it, 29 Dec: its destructor frees nothing). What must be kept is
  the first thing the proof has to show: compare the block before and after.
- Open: which show ended (the menus' or the match's), whether the runner's step 5 asks to save for story 100, the profile writes.

**Play object** (3,152 bytes) [C]: +0 kind (1 editor), +28 the chain table from the header, +32 u16 current moment, +3048 moments, +3052 count (`sub_8262A6A0`
frees the old and copies count x 4,056 bytes), +3144 the asset object. `sub_8262A670` gives the current moment.

**Captions** [C]: a page's person holds the page (`+112`) only when it has a caption (`sub_826978D0`: count at +1348 over 0). With none nothing holds it and
the page ends with its motion. So a scene should run through by itself without captions, and nothing waits for a button. [?] until seen.

**Roles** [D]: from the hips' height in the track banks (a man on his feet or on the mat), page by page. "Role" is the cast record's role byte.

| scene | role 0 | role 1 / 2 |
|---|---|---|
| 4107 KICKED, 4111 OBJECT, 4112 BIG DIVE, 4113 UNDER THE RING (before) | attacks | 2: is beaten, stays down |
| 4246 UNDERTAKER ARRIVES (before) | speaks, leaves the ring | 1: appears |
| 4150 NOT DONE (after) | **winner**, beats him again | 2: loser, down from the first page |
| 4151 REVERSED (after) | **loser**, down, then turns it round | 2: winner, ends down |
| 4157 BITTER (after) | **loser**, down, attacks the hand offered | 2: winner, ends down |
| 4156 HAND SHAKE (after) | winner, stays in the ring | 1: loser, leaves |
| 4160 TITLE WIN, 4162 RUMBLE (after) | winner, on the turnbuckles | 1: loser, outside |

**WWE '13's, when the player has ported them** (by the source's number; the game's number comes from the mod's `scenes.txt`) [D]:

| when | scenes | role 0 | the other role |
|---|---|---|---|
| before | 5000 (role 1), 5009, 5010, 5015, 5019, 5004 | attacks | is beaten |
| before | 5007 PRE-MATCH SURPRISE ATTACK | attacks | 2 is beaten (its text says the other way round) |
| before | 4123 CHARGE OPPONENT ENTRANCE, 5205 SKIRMISH 1 | either | 2 / 1 either |
| after | 5600, 5601 | winner, beats him again | 2 loser, down from the start |
| after | 4281 RIVAL'S TRON 1 | winner | 2 loser, gets away |
| after | 5609 HIT WITH A PIPE, 5658 ORTON'S TEACHING | loser, attacks | 2 winner |
| after | 4125 RIVAL'S TRON 2 | loser, attacks from behind | 2 winner (its text says the other way round) |
| after | 5614 WATCH YOUR BACK, 5628 HANDSHAKE RESPONSE | loser, attacks | 2 winner |
| after | 4166 ATTACK-AND-REVERSAL | winner | 1 loser, attacks and is thrown out |
| after | 5605 RESPECT, 5606 DISRESPECT, 5653 PRAISE FOR THE WINNER 1 | winner | 1 loser |
| after | 5639 RIVAL APPEARS 1, 5642 DECLARATION OF WAR 1 | winner | 1 loser, on the ramp |

5009 / 5010 say "champion" of the one beaten, 5633 / 5655 / 5611 / 5612 show a belt, 5618 / 5619 / 5622 / 5626 / 5204 / 5650 are partners, managers or Divas,
5604 and 5621 aren't clear: not in a pool for any two people.

### Created superstars in a scene of ours (29 Dec 2026, read, nothing run)

- **The cast entry.** A created one (sub_828B6CB0: number 0-49) has at +2 the tens and at +3 the last digit of his model's
  number (sub_826266C0, sub_82626718, sub_828B72B8: who x 100 + (+2) x 10 + (+3)): of a match screen's pick, `pick % 100 / 10`
  and `pick % 10`. Everybody else has -1 at +3.
- **Why he can't simply be in the cast.** The runner reads every created one from the story's OWN file: sub_822FAED0 marks them
  (a word each at runner +100's block +49620, room for 15), sub_822FAF88 loads each marked one through runner +44 into that
  block (3,308 bytes each). A built-in story (number 100 on, and so ours) has no +44: it is 0, and sub_8262E4A0 writes through it.
- **A way (not tried).** While our story runs: sub_822FAED0 not called (the marks are zero from the runner's constructor,
  sub_822FAD60), and sub_828B5E28 called from sub_822FDCD8 with r6 = 0 in place of the empty block entry, which is what it gets
  for everybody else when the play object's +3040 is set (sub_8262B1A0): the person's own data as it is in the game now.
- **The progress of a built-in story.** sub_822FD800 step 4 writes the next moment into the profile (sub_8262FA78 ->
  sub_8257A360: u16 at [0x82E407B4] + 2 x (story + 111190)) and starts a save when the launch block's +8 is set, without
  asking. exhib_scenes.cpp leaves it out while our story runs.

### The two holders, the way back and QUIT (29 Dec 2026, read; [seen] only where it says so)

- **Two holders.** The menus' (`sub_8243F5C0`, `0x82E3CCF8` = 6) and the match's (`sub_82165840`, 1). A scene taken at the menus' show end is
  still in the menus' one and has no 3D camera: crash in `sub_822B1928` [seen, ex1f38c]. A Story Designer PLAY starts its runner with 1
  [seen, sdref38c]. So ours is taken in the match holder's first state, after `sub_82198048`.
- **The way back.** The runner's end (`sub_822FD0B0`, step 2 -> stage 9) stores the clean-up `0x820059DC`; the holder ends and `sub_82165290`
  says what comes next: 4 the menus (`sub_825759E0`), 2 the match again (`sub_82197C98`). Ours answers 2 and calls only `sub_82197BD0`, a fresh
  holder; that sets `0x82E3CD00` to 0, so the take's value goes back after it.
- **QUIT in a scene ends through the same step.** The pause's QUIT sets the play object's +4 to 1 (`sub_82629840`), the runner asks "Are you
  sure you want to quit?" (`sub_822FD800` steps 1-3); YES goes to `sub_822FD0B0`, NO sets +4 to 0 and plays the scene again. +4, read before
  `sub_822FD0B0` frees the object, tells a quit (the menus) from an end (the match).
- With the mode number put back, `sub_82165290` reads +288 / +9968 / +283 / +282 of the match structure, which may hold an earlier match's.
- **Universe or exhibition:** launch +5684 is only the select mode, on after a plain exhibition too [seen, ex1m38]. `[0x82EC4B50]` +28 tells:
  1 from PLAY, 0 from the UNIVERSE list. With +5684 on the scene's show would be the UNIVERSE show class (`sub_822500E8`): off while it plays.
- **Words:** only the game's own nine scenes are TALKING:YES; `exhib_story.cpp` has their lines (`kLines`), on pages read from the tracks.
- **The last page:** the last page, with words and no loop, waits for A for ever (the page player's +112, set in `sub_826978D0`; i1s, 29 Dec:
  5 minutes). While a scene of ours is on, `exhib_story.cpp`'s hook on the caption box's step (`sub_82697C80`) goes on by itself, as A
  does, 10 seconds after the words are all there and the page's tracks at their end (so a long last page isn't cut). The pause word
  0x82E3CCFC stops the count. **It did not fire (e1s, m38e) [seen]:** no line, page 3 of 4107 stood 4.5 minutes. Since then it asks only what A asks (the
  box up, no choice), after 10 seconds with the scene's clock ([0x82E3CD50] +272) still, 20 at the latest (40 for a page that doesn't wait for A), and
  logs what it sees at each page and every 5 seconds.
  **Why [seen, f1s on m38f]:** 4107's last page loops: its clock runs past 301 of 334 and goes back by 120 for ever, so it never stands still, +52 stays 0,
  and +112 is 0 too (`sub_826978D0` sets +112 only on a page that does not loop; the box's +1548 is "loops", not "a page follows"). The mark
  is the camera's slot +208 in the script (9999 = no loop). Of the pool's last pages only 4107's, 4111's and 4112's loop; no '13 one does [D].
  f1s went on after 40 s, the late way, and reached the match. Now the 10 seconds start when the clock goes back, stands still or the tracks
  are at their end, with the words there (or 5 s after the page came): about 16 s expected on 4107. The 20 / 40 s ways never come before the page's own
  length and 10 s. The new rule isn't played yet.
- **The net under it:** `exhib_story.cpp`'s hook on the page player's step (`sub_82764250`) asks none of those words: a page that stood its own
  length and 60 seconds more with no press on any pad ends as A ends it (WARN "ended by the net"). After a press the count stands while the
  pause word is set. With `SVR2011_TEST_EXHIB_SCENE` the same hook writes every word once a second ("a second: ..."), and a line when the words'
  box's step wasn't called for a second [the lines seen, f1s; the net has not been needed yet].

- **First full run (k1m38d, 29 Dec) [seen in the log]:** scene 4107 taken in holder 1, its cameras filled, its own end, answer 4 -> 2, one fresh holder,
  EDGE v KANE played to EXIT; 70 plain values put back, 0 differ after. No picture of the scene: the route's presses skipped it in 7 s.
- **A PLAY match with Universe on is a Universe match, scene or not.** `sub_822500E8` makes the UNIVERSE show class for `sub_825A6CD0` = 1 (+5556 on),
  `0x82E3CCF8` = 1 and `0x82E3CD00` = 0, and `sub_82197BD0` sets that 0 for every match. The plain exlog run (16:04, no scene) has the same
  "9000 / 9100" line [seen]. The result writer `sub_825B2710` has a branch of its own for `[0x82EC4B50]` +28 = 1: it makes a new record of the
  people who fought instead of taking the card's, then `sub_825B5A98` counts +20 up: the game's Custom Match, which takes the show's next place.

- **The match set-up is written over too [read]:** `*0x82EDEB48` (0x10D00 bytes, flat: mode, options, the arena at +244, 30 slots of 2116 from +432).
  A story moment writes its own mode, cast and options there (`sub_822FE280`) and `sub_828BBEF0` copies them to the match structure (+0..+63 the
  options). The match, its AI and the result read both; +0, +4 and +44 of the match structure stayed the scene's in k1m38d and k2m38d. +44 is
  read by the CPU's AI (`sub_827F8B20`, `sub_827FF630`, `sub_82830C20`, `sub_82862BA0`). Since 29 Dec `ExhibPutBack` puts both back whole.
  Not shown: that this is why Kane stood still in k2m38d.
- **In-match Universe scenes differ from run to run** (one random pick a match): k1 / k2 (after our scene) had slot 3 entry 54, the plain runs slot 1
  entry 11 / 16 with a third man in the match. The pick is made before our scene. Compare CPU behaviour with Universe off, or with the same pick.

### After a match (29 Dec 2026, read; written behind the test value the same day, not built or played)

- **The game has no scene slot after a match.** Answer 1 of `sub_82165290` runs `sub_827ACA10`, an empty function: nothing comes next. The
  winner's own scene (`docs/VICTORY_SCENES.md`) plays inside the match's end, before the holder goes.
- **Order at the end of a match** (`sub_8232A048`, the match's teardown): `sub_825B5A98` books the result, then `sub_82574050` clears the
  result: +288 = 0, +9968 = -1; then +283 = 0. So when `sub_82165290` is asked the result is booked, the winner is gone, and it answers 4
  (or 2 for a rematch, +282).
- **A way for ours:** keep winner and result at the entry of `sub_8232A048`; at an answer 4 say 2 once, `sub_82197BD0` alone makes a fresh
  match holder, the scene is taken in its first state as before a match, and after its end the answer is always 4, the menus.
- `sub_825B5A98` books the result and raises the Universe show's +20, for the UNIVERSE show's class only (it needs `[0x82EC4B54]`). Our scene runs with
  +5556 off, so that class isn't made: before a match +20 stayed the same over the scene (k1m38d) [seen]; after one the same is expected, to be watched.
- **As written** (`exhib_scenes.cpp`): `SVR2011_TEST_EXHIB_SCENES=4151` (any scene of the pool's after side) plans it at the menus' show end by the same
  gates, for that match commit; no scene before that match. Result, winner's and loser's slots (+288, +9968, +9969) are read as
  `sub_8232A048` clears them, or at the show's end. `ExhibScenesAfterMatch`, last in the hook of `sub_82165290`: a 4 becomes 2, a fresh holder, the scene taken
  in its first state. None after a quit (result 13), a draw, online or in a room; a REMATCH keeps the plan for its own end. The scene's end or its QUIT:
  the menus. If the holder can't take it, its clean-up runs at once, never the match again.
- The setting picks scenes after a match since 30 Dec, half of its scenes (`kSettingAfter`), after the endings seen only (`SeenEnding`: result 1 a pin,
  2 a knockout). No Universe scene for such a match either. The save after 4150 and 4151 (KO, Universe on) is the same, byte for byte, as without a scene [seen].
- **A page all white (4150, 5603) was the test's story, not the scene [seen, 30 Dec].** A moment holds 8 camera entries of 28 bytes at +3184 in
  `sas.pac`, +64 in memory (first byte FF = none, second byte the page): such a page is shown through the match's ring camera. A test script that copies one of the game's
  moments and changes its scene must empty them (`FF` and 27 zeros each). White in 6 of 6 plays with them, 43 of 43 pictures right without.
  Ours come from `sub_82627FB0` (`sub_82627E30`), which empties them [read]. So 4150 is in the pool again; not seen yet as a scene after an exhibition match.
- **The setting alone started nothing until 29 Dec** [read]: the show's end and the runner's end left at once without a test value. Test it with
  `exhibition_scene_rate` above 0 and no `SVR2011_TEST_EXHIB_SCENE`.

## A prop in a hand (29 Dec)

Measured against 2011's own scenes. Played 30 Dec: '13's 5603 (exe_m38f), both hands on the chair's frame. The others: potential. `wwe13_entrance.scene_prop_track`.

- **What was wrong.** The converter knew two frames, "in a hand" (the right one) and "not in a hand". A prop in the LEFT hand
  got the right hand's and hung turned over; one on a hand's grip bone (161) or by event 220 got none.
- **Measured on the 139 scenes '13 and 2011 both ship** (first pose of each segment within 3 degrees and 0.25 cm of 2011's own):

| Source event | 2011 | Frame | Before | Now |
|---|---|---|---|---|
| 167 right hand | 188 | (x, z, -y) | 192 of 219 | 192 of 219 |
| 166 left hand | 187 | (x, -z, y) | 0 of 114 | 106 of 114 |
| 161 `95` / `86`, the right / left hand's grip bone | 188 / 187 | turned 45 degrees, 11 cm along the hand | 0 of 18 | 18 of 18 |
| 220 | 188 | the right hand's | 0 of 34 | 28 of 34 |
| 164 | 183 | as it is | 0 of 34 | 34 of 34 |

  (The rest are takes of 2011's own.) What an earlier segment left the prop on goes on, until 164 / 165 / 179 puts it down.
- **What changes for a maker:** six of the 117 scenes offered per game: 4283, 5603, 5629, 5630, 5631 (a chair in the left hand),
  5212 (161). All others come out as before, byte for byte. A scene converted earlier stays as it is until it is converted again.
- **Not done:** a prop's own joints (a chair that folds) are not turned in a scene, as before.
