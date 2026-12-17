# CREATE A MOVE-SET: mod moves

Moves that move packs add (Mods\Moves\<pack>, a superstar mod's moves\) can be put in any superstar's
or CAW's moveset like the game's own. Code: `src/cam_mod_moves.cpp`, plus `src/move_packs.cpp`
(PackMove, CategoryDefaultMove, MoveMissing, LoadMoveTables).

## What the player sees

- Every move list ends with the packs' moves, each row named `MOD: <name>` (CREATE A MOVE-SET's 26
  tab lists, re-ordered after the game fills them, sub_82378A68). Only the list rows carry the
  prefix: the move record's own name - the one the match HUD shows - stays as it is (a superstar
  mod's ported finisher is "Mandible Claw", not "MOD: Mandible Claw").
- Picking, previewing and saving work as for any move: the moveset keeps the move's id.

## A pack removed later

- CREATE A MOVE-SET keeps the id (the row shows nothing until the pack is back).
- Saving a moveset whose tag-team finisher is such a move no longer crashes (sub_8237E9E0 read the
  finisher's record without a check; sub_8237D4C8 gets record 0 for that caller).
- In a match the slot plays its category's default move instead (first game move of the category
  the game always shows), with a log line `cam mods: slot S move M has no record (pack removed?) - D
  in this match`. Only the match changes: with the pack back, the move is back.
- "Missing" is narrow on purpose: a move a pack gave once (ids kept in
  `Mods\PacOverlay\pack_moves.txt`), no pack gives now, and the stock game can't play (no stock
  record with category bits, no stock EXH data). Stock movesets name moves without records, bits or
  EXH data that play fine, so nothing wider is safe. Profiles from another PC with that PC's pack
  ids are not covered.

## How it works

- Move records: misc.pac MOVS/WAZE (160 bytes: +0 / +8 category bits, +0x10 name, +0x78 unlock,
  +0x90 id). The menu's move table (*(0x82E3C214): +60 records, +72 + cat * 4 category lists, +840 +
  list * 4 the 26 CAM tab lists) exists only in menus - a match has none, so the match side uses
  tables `LoadMoveTables` reads from misc.pac at start-up (and refreshes at each MOVS/WAZE load).
- CAM list rows: sub_82BA1AC8(page, tab, first row) fills 13 rows; row element
  `*(*(page + 620) + 8) + ((row + *(page + 1112)) << 8)` keeps the name pointer at +216 - a pack
  move's row gets a persistent `MOD: <name>` string.
- A match asks a slot's move through sub_8218E600(fighter, slot) (88 callers) and sub_8218E580; both
  hooked. Slot -> category: sub_8237A430 (table `kSlotCategory`, 155 CAM slots).

## Tested (2026-10-13/14)

- CAM -> Alicia Fox -> SPECIAL MOVES -> SIGNATURES -> ALL: ends with MOD: HURRICANRANA 9 ... MOD: SS
  CAMEL CLUTCH ... MOD: SNAPMARE & DROPKICK 2 (65 pack moves grouped).
- A normal match: no move replaced. Test aid `SVR2011_TEST_MISSING_MOVE=all:28888` (a move id with no
  record in every slot): 64 replaced, the match plays. Sabu's move pack hidden: his 5 pack moves
  replaced (slot 81 move 3305 -> 5360, ...), the match plays, no crash.
- Test aids: `SVR2011_TEST_MISSING_MOVE=<slot>:<id>` / `all:<id>`, `SVR2011_TEST_MOVE_LOG=1` (the first
  200 slot / move pairs a match asks for).

## Created finishers with no record (report 35cad9, 2.2.9)

A move-set slot can name a created finisher (ids 16001-16999, 17000-19999, 30000-30999 = a record index plus
a base) whose record is empty or past the save's 130 records. The match copies that empty record: the
finisher button does nothing, and CREATE A MOVE-SET shows "none". The report's Created Superstar had slots 17/18 =
17022 / 6054, and record 22 was empty.

**The heal** (`HealCreatedFinishers`, cam_mod_moves.cpp, called from superstar_mods.cpp's sub_8257A218 "save
loaded" hook): after a save loads, every such slot gets its category's default move (`CategoryDefaultMove`: the
game's own moves, never a pack's), with one log line each:
`created finishers: Created Superstar slot 0 slot 17 held created finisher 17022 (its record is empty) - now move
5109 (category 3's default)`. It covers the 50 Created Superstar records in the save image and every roster
profile (stock ids 50-321, mods, big-roster ids 323-502). It is in memory only. The game's next save writes it,
and a save with no such slot is left as it is.

- The save loads only after the DLC mounts, through sub_827237B0 (its DLC check: a save that needs DLC packs that
  aren't installed returns 3 and isn't loaded, so there is no heal either). A test save for this needs the test user
  data's DLC, or its DLC mask (file 0x7DC60, u32) set to 0 with the checksum (0x18) redone.
- Online: the heal runs on the local save at its load, before any session. Peers get the owner's
  (healed) profile from the lobby, so every peer has the same moves. A peer's own heal never touches another
  player's data. No online code hashes SaveData.dat (a grep of online*.cpp found only the backup on import).
- Not healed: a Created Superstar's copy of its record in its .cas (0x1483C4). It is written again when the
  Created Superstar is saved. The match reads the save image, not that copy. Per-mod save files of mods that are
  off are healed only once the mod is on and the save is written.

**Tested 17 Dec** (debug build, the test user data with save copies made from the report's 130 finisher records):
save B (Created Superstar 0 slots 17/18 = 17022, record empty) healed both slots to 5109 at the load. The match
asked slots 17/18 -> 5109, and the match played and ended. Saved through SAVE DATA MANAGER: the file holds 5109
(0x140DE), and its checksum is right. Loaded again: nothing healed, 5109 kept, the .cas checksums agree. Save A
(17021, record 21 has parts): left as it is. Clean save (no created finisher): no heal line. Saving it changed only
the bytes the game's own SAVE DATA MANAGER save changes on every save (the same 76 bytes as save B's write, minus
the 4 healed bytes). Not tested: the finisher performed in the ring (the CPU didn't use it in the
test matches), Android / Switch, a release build, an online match.

**Import (idea 2, not done; the user decides):** launcher/caw_import.c and Android CawImport.java copy a Created
Superstar's record without the finisher records its slots name. A fix would need to:

1. Read the source SaveData's finisher records for each created-finisher id in the record's 224 slots.
2. Copy them into free records of the target save (part count 0).
3. Give each copied record its new id (same base, new index) in the imported record and in its .cas copy.
4. Redo the checksums (the SaveData sum, the CAW record pair, the .cas).

With no source save (a lone .cas), reset those slots to the category default, as the heal does. The heal
already covers any import that leaves an empty record behind.

**Known, not worked on:** `svrtest match --boot` stays at the practice ring ("fast start: gave up skipping") on this
test user data, so the runs here used the menu route.
