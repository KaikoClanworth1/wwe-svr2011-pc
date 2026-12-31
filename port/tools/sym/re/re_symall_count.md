# Eleven rooms in one world (`symall`), Plaza B's way back: numbers from the converter's side (sym-rooms, 27 Dec 2026)

For `access-sym-all-rooms-plan.md` (hctp-doors) and `re_sym_full_backstage.md` 4.2 (sym-code). Read from `mods_12`'s finished files and the code of 6c37cdff.
Nothing was converted, made or played. (e) = estimate.

| | nine | + 124, 125 | eleven | limit |
|---|---|---|---|---|
| objects | 115 | 31 + 31 | **177** | 140, ours |
| models that hold something | 62 | 6 + 8 | 76 | - |
| meshes in them | 825 | 122 + 140 | 1087 | none known |
| models, unpacked | 4.55 MiB | 1.49 | 6.04 | |
| pictures, unpacked | 7.93 MiB | 2.55 | 10.48 | |
| **the stage file, unpacked** | 13.36 MiB | 4.03 | **17.39 MiB** | **17, ours** |
| arena.pac, packed | 15.5 MiB | 2.3 (e) | 17.8 MiB (e) | **17, ours** |

The 124 and 125 of this table are symcity's, whose pictures are made as a world's are; 120, 122, 123 and 126 have the same sizes in both worlds.

## Answers
1. **Objects: 177.** 118 was `mods_9r`, before the beams and car bodies were stacked; the nine have 115 since `mods_10`. 174 in 20_rooms.md 7.1 is older too.
   140 is only our own number (`build_world.py` `MAX_OBJ`). `hctp_gimmick.build` takes any last number it is given; HCTP's world uses `LAST_OBJ` 1159. In the mod's files only the `room` lines carry them, and
   the code reads those without a limit. So nothing found in our tools or files breaks at 1140 to 1176. That the game has 1000 to 1255 is HCTP's note, not tested by us above 1139.
2. **"11 rooms of 10" has two sources, both to be raised:**
   - converter: `sym_tables.OBJ_ACT` has ten first motion keys (an eleventh room stops with an IndexError);
   - models, 20 numbers a room: the eleventh gets 200 to 219. `world_stage.py` counts 0 to 199 as the rooms' (`STOCK_MODELS`), and so does the code: `HctpWorldVisibility` hides 0 to 199 only, `room_data.cpp` drops `behind`
     numbers from 200. bg78 itself has nothing from 199 to 399, so the numbers are free. **core's "nothing stops at 10 rooms" holds for a ring trip only as far as `backstage_access.cpp` does the hiding; the `behind` line is lost there
     too.** Without code: put a room without a `behind` line last. All nine and all six of today have one, so it is one line for core.
3. **Motion keys: no new hundred is needed.** Rooms 122, 124 and 132 (134 and 136 too) have no object motion at all, their hundreds are empty. Eight of the eleven rooms need one, ten are there. The keyless ones can
   share one; small change in `build_world.py`. The code uses a room's first key only to add to it (`ObjAct`, `rideway.cpp`).
   **14000 to 14099 is not free:** 14000 to 15999 are the game's weapon motions, and our own hooks take them so (`superstar_mods.cpp` `HctpWeaponX` and `sub_82395E10`, `weapon_grips.cpp`); the access counts a room's motions only up to 13999.
   Two rooms that both have motions can't share a hundred without a change: the Corridor and The World use +0 to +61 for their people, the others +0 to +29.
4. **17 MiB is in three places, and the first one doesn't stop, it spoils:** `world_stage.py` `ARENA_FILE_MAX` holds the file AND the unpacked stage under 17 MiB and **halves pictures until they fit, only noted in the log**.
   Eleven rooms are over in both, so symall would come out with coarser pictures. It must be raised for this world alone (`build_world.py` can set it before the call; that file is HCTP's). `build_world.py` `FILE_MAX` is
   not used by anything, `access_stage.py` `FILE_MAX` is the checking tool's. The game's side: `kArenaFileMax` 21 MiB; the made file has its own limit (doors: 20 MiB).
5. **Lines: ours for eleven rooms are 76 with a model that holds something;** the stage's other lines are bg78's own. Empty and comment lines can go from our side, no tool of ours reads them back; doors has shown they take no place.
6. **Plaza B, a proposal only:** the way back at the kerb of the plaza, **(12, 0, -468)**, looking at the plaza; the men at **(34, -459) and (34, -477)**, faces to the road. The road is flat (y 0) there and walkable from x 5. The kerb is at x 5, behind it
   the pavement, and at x -137, z -519 to -417 a piece of the plaza's front that looks like its gate (picture not checked). Nearest weapon the lid (76, -417), 66 away; the vehicles stand at z -267, 200 away, and the match's own places at
   (60, -317) and (30, -317). There is no door to be seen: it is a spot on the pavement. A vehicle can stand on it, so the prompt needs the men's places to be free.

**From core, 27 Dec:** the 200 of answer 2 is cured in 81a6d635 (`behind` up to 398; not played, for the build after m23). Object motions stay below 13900. Stage models 174 and 178 can't be hidden by the game's own call:
both are empty stubs in every set of `mods_12`, and `build_world.py` now stops if a room would get one. A room gets the 14th place only with more than ten models; the most today is ten (122).

Not counted: effects. doors has 2,379 KB for nine, sym-code 580 KB; the two measure different things, not cleared here.

## What symall would cost in our tools (not done)
`WORLDS` one line; `MAX_OBJ` 160 or more for it alone; one key hundred for the keyless rooms; `STOCK_MODELS` / 220 models and 17 -> 21 MiB for it alone; no row of its own. No measurement of memory exists for it.

## Found on the way: the Corridor's men have no shadow
Its own matches show none either (`sym_m16_120_corridor_bar.jpg`, `sym_m4_120_corridor_men_near.jpg`, `run_m21_way120.jpg`). The letter `p` is on model 0, but the floor under the men is model 19, see-through, letters `n s`: SYM's floor mirrors the room,
which stands a second time below it (y to 50). It is the only one of the 14 rooms like that: in the others the topmost floor, or the one right below a glow, has `p`. 2011 has `p` on see-through models of its own (`206 s z l(102) n p` in bg01).
Cure, potential: `sym_stage.py` gives 120's see-through model the letter, for the next set. Not converted, not played. To look at: the shadow itself, and none on the glass of the shops.
