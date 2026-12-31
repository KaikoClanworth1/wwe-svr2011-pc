# Unused match types - research

Status (2026-10-01): research done; several match types are now in the menus (see Implemented). Sources: the original game data (`Extract GameFiles`), the string table dump (`port/runs/strings_all.txt`), and the recompiled game code.

## Summary

Every match the game can play is a **rule record**. There are 119 (ids 0x00-0x76) in `pac/misc.pac`, chunk `RUL\0`. Each exhibition menu row points at one record by id. **36 ids have no menu row.** Several of them are complete, ordinary matches that the game's own code already handles, so they can likely be restored by adding a menu row, with no code changes:

| Restore | Ids | Effort | Confidence |
|---|---|---|---|
| **Falls Count Anywhere**: 1v1, tornado tag, triple threat, fatal-4-way | 0x2B, 0x2E, 0x2F, 0x30 | menu rows only | high: full records, code checks the ids, and the menu labels survive in the cut rows' slots |
| **Steel Cage "pin & give up"**: 1v1, triple threat, fatal-4-way | 0x40, 0x41, 0x42 | menu rows only | high: the records differ from the shipped cage only in one rule flag |
| **Royal Rumble 15-man and 25-man** | 0x15, 0x17 | menu rows only | high: the rumble-size code handles 10/15/20/25/30 |
| **Battle Royal "over the top rope"**: 4-man and 6-man | 0x24, 0x25 | menu rows only | high: own rule flag and code check |
| **Gauntlet, 5 people** | 0x58 | menu row | medium: used by story code too |
| **Special Referee** | 0x53 | built (2.2.8): PLAY > SPECIAL REFEREE, see "SPECIAL REFEREE as built" at the end | played: one on one, tag team and tornado tag, CPU and player referee |
| **Lumberjack** | 0x55 | menu row + checks of what story code sets up | low: looks Road to WrestleMania only |
| Single/tag **with manager** | 0x01, 0x02, 0x05, 0x06, 0x2C, 0x2D | menu rows + character select for manager slots | low: overlaps the "managers playable" work |

**Cut, with only names left (no rule record, so these would need new game logic):**
- I Quit
- Ultimate Submission
- Beat the Clock Gauntlet
- Iron Man Anywhere / Hell in a Cell / Table, and their triple-threat versions (Iron Man exists only as 1v1, 0x36)
- Diva Royal Rumble
- Hardcore (as a match), Hardcore Triple Threat Tornado
- Mask Pull-Off, Pipe Meter Challenge, Finisher Marathon, Grab Bag
- Parking Lot Brawl (the shipped "PARKING LOT" backstage area covers it)
- 2 Out of 3 Falls, Buried Alive (one title-card string only)

**No trace at all:** Ambulance, Casket, Punjabi Prison, Bra & Panties, Pillow Fight, Evening Gown, Fulfill Your Fantasy, King of the Ring, Street Fight, No Holds Barred (except a stray "NO DQ" string).

## How matches are defined

- **Menu.** `pac/menu/menu.pac` entry MFLO/0000 holds 0x74-byte records (see `port/tools/patch_menu.py`). Match leaves open screen 0x7D0 and carry the **rule id at +0x5C**. Other fields on match leaves: +0x58 = 2, +0x60 = 1, +0x6C = 0x2710, +0x70 = 2.
- **From the menu row to the match** (code):
  1. `sub_8243FCC8` (0x8243FD48) turns the row into group = 2000 + id.
  2. `sub_824402A0` turns the group back into the id. Match Creator screens 1330-1335 map to 0, 3, 0xD, 0xE, 0x23, 0xF; anything else gives 119 = none.
  3. `sub_8245B948` passes the id to `sub_82737CE0`, which calls `sub_827374A0(matchObj = *0x82EDE630, id)`.
  4. That reads the rule record with `sub_828B4A48(id)` = `*(0x82EDE954) + id*100`, and a second 64-byte record (resource type 9) with `sub_828B4B70`.
  5. Live match settings are at 0x82E3DE00 (`sub_825740C8`); byte 0 is the rule id.
  6. The in-match name is string 0x6B08 + id (`sub_824990E8`).
- **Rule record** (misc.pac at 0x9A30: `RUL\0`, u32 LE count 0x77, then 100-byte LE records from 0x9A38; an identical copy at 0x415A30; loaded by `sub_828B5108` / `sub_828B4E78`):

| Offset | Meaning |
|---|---|
| +0 | u16 number of participants |
| +2..+19 | six slots of 3 bytes: index, team, kind. Kind 0 = wrestler, 1 = special referee (only 0x53), 2 = manager, 3 = waiting gauntlet entrant |
| +36 | 1 normal, 4 special (backstage / rumble / chamber / ...); a guess |
| +40 | forced arena (bgNN), 0 = free: rumble 22, chamber 20, backstage 78, 0x56 = 19 |
| +28 / +32 / +44 / +48 | category, sub-name, menu family and label string ids |
| +56 | full name string id (0x9EEF list) |
| +60 | internal name string id (0x52D0 list) |
| +64..+99 | 36 rule flag bytes, partly decoded: f7 cage, f8 over the top rope, f11 timed, f14 entrant count. Pin & give-up cage differs from the normal cage only in f5. |

- **Rule predicates** in code (0x828B3E88-0x828B4E30). Each tests which ids belong to a family; this is how the game knows a given id is a cage, rumble and so on:
  - rumble 0x14-0x18 and 0x56, with rumble size from `4AC8`;
  - Elimination Chamber 0x27/0x28;
  - gauntlet 0x52/0x58;
  - Extreme Rules 0x4D-0x50;
  - First Blood 0x29/0x2A;
  - Hell in a Cell 0x31-0x35;
  - **cage 0x3C-0x42** (includes pin & give-up);
  - Table 0x44-0x47; TLC 0x48-0x4B; Ladder 0x37-0x3A;
  - battle royal 0x22-0x25, with **over the top rope 0x24/0x25** (`48E0`);
  - **Falls Count Anywhere 0x2B-0x30** (`4880` / `4D10`);
  - manager 1, 2, 5, 6, 7, 0x2C, 0x2D (`4970`);
  - backstage and parking lot / GM office / in-ring brawl families.
- **Direct id checks elsewhere:**
  - Falls Count Anywhere ids: `sub_8275E600`, `8275E718`, `8275E970`, `8275E788`, `8275E878`, `8220CBC8`, `82225C68`.
  - 0x42: `82225C68`.
  - 0x53 Special Referee: `sub_8260E150` (a participant-role-1 path).
  - 0x55 Lumberjack: `sub_82613DA0`, `82614298`, `825EEA80`, `82225D68`, `825EAC18`.
  - 0x57/0x58: `822BB1E8`, `828B4D50`, `82301148`.
- **Road to WrestleMania** scenario dispatcher `sub_822C3D08` runs in game mode 7 (+10416; RTWM sets it in `sub_82368A90`). It switches on ids 0x54, 0x55, 0x57, 0x59, 0x5A, 0x5C, 0x5D and 0x61, so those are story matches.

## All rule ids without a menu row

From the rule table itself. Names are its full name and internal name.

| Id | Record | Participants (slot kinds) | Assessment |
|---|---|---|---|
| 01 | SINGLE w/MANAGER: no manager vs w/manager | 3 (0,0,2) | manager slot; character select would have to offer managers |
| 02 | SINGLE w/MANAGER: w/manager vs w/manager | 4 (0,0,2,2) | as 01 |
| 05 | TAG TEAM w/MANAGER: no manager vs w/manager | 5 (..2) | as 01 |
| 06 | TAG TEAM w/MANAGER: w/manager vs w/manager | 6 (..2,2) | as 01 |
| 15 | 15-MAN ROYAL RUMBLE (arena 22) | 6 | **easy**: a row in ROYAL RUMBLE |
| 17 | 25-MAN ROYAL RUMBLE (arena 22) | 6 | **easy** |
| 19 | BACKSTAGE (generic, 1v1, arena 78) | 2 | the old "pick the area in game" backstage; the 7 named areas replaced it |
| 1A | BACKSTAGE / LOCKER ROOM BRAWL (2v2) | 4 | as 19 |
| 24 | 4-MAN BATTLE ROYAL OVER THE TOP ROPE | 4 | **easy**: a row in FATAL-4-WAY |
| 25 | 6-MAN BATTLE ROYAL OVER THE TOP ROPE | 6 | **easy**: a row in 6-MAN |
| 2B | SINGLE FALLS COUNT ANYWHERE | 2 | **easy**: the 1v1 row (label A054 is still in the cut slot) |
| 2C | FCA no manager vs w/manager | 3 (..2) | manager |
| 2D | FCA w/manager vs w/manager | 4 (..2,2) | manager |
| 2E | FALLS COUNT ANYWHERE TORNADO TAG | 4 | **easy**: a TWO ON TWO row (label A062) |
| 2F | TRIPLE THREAT FALLS COUNT ANYWHERE | 3 | **easy** (label A06B) |
| 30 | FATAL-4-WAY FALLS COUNT ANYWHERE | 4 | **easy** (label A073) |
| 40 | STEEL CAGE PIN & GIVE UP | 2 | **easy**: shipped cage plus pin/submission wins |
| 41 | STEEL CAGE TRIPLE THREAT PIN & GIVE UP | 3 | **easy** |
| 42 | STEEL CAGE FATAL-4-WAY PIN & GIVE UP | 4 | **easy** (`82225C68` also checks it) |
| 53 | SPECIAL REFEREE | 3 (0,0,**1**) | the third person is a playable referee; needs character select to fill a kind-1 slot; in-match code exists (`8260E150`). Medium-high risk |
| 54 | OFFICE STAGE brawl (arena 78) | 3 | story (RTWM dispatcher) |
| 55 | LUMBER JACK MATCH | 6, teams 0, 1, 2, 3, 3, 3 | 2 wrestlers + 4 lumberjacks; story code sets it up; medium-high to bring to exhibition |
| 56 | 15-MAN ROYAL RUMBLE, arena **19** (the Druid arena) | 6 | story copy of 0x15 |
| 57 | SINGLE / NORMAL TAG TEAM | 5 (0,0,2,2,3) | story |
| 58 | GAUNTLET MATCH | 5 (0,0,3,3,0) | a 5-person gauntlet (the shipped 0x52 has 4); worth a try |
| 59 | HANDICAP THE DIRT SHEET BRAWL | 3 | story |
| 5A, 5D, 5E | THE DIRT SHEET BRAWL | 2-3 | story |
| 5B | TORNADO TAG TEAM (copy) | 4 | story copy |
| 5C | ARMAGEDDON HELL IN A CELL (copy) | 6 | story copy |
| 5F | SINGLE STEEL CAGE with 3 people | 3 | story |
| 60 | TAG TEAM (copy) | 4 | story copy |
| 61, 62 | PARKING LOT / GM OFFICE OFFICE-STAGE brawls | 2-3 | story |
| 63-68 | IN RING BRAWL 1v1, 2v2, 3v3, 1v2, 1v3, 2v3 | 2-6 | in-ring brawls (strings A4D8-A4DD); probably story or Universe (start a fight in the ring); untested |

Menu labels from cut rows that still sit in their slots:
- A054, A062, A06B, A073: Falls Count Anywhere in 1v1, 2v2, triple threat and fatal-4-way.
- A080 MONEY IN THE BANK: the 6-man MITB row ships labelled "LADDER" (A09C).
- A088-A08B and A0A9-A0AC: older backstage areas.
- Iron Man duration submenus: A08F-A091, A0A6-A0A8, A0CD.
- Royal Rumble size submenu A0CC.

## Arenas and objects (data)

The arenas are `pac/bg/bgNN.pac`; arena number N is string 0x9C42 + N.

- **Shipped and selectable:** bg00-bg18 (12 of them need unlocking).
- **Automatic arenas:** bg20 (Elimination Chamber), bg22 (Royal Rumble), bg78 (backstage, including the parking lot with cars).
- **Story rooms:** bg66, bg67, bg76/77/79, bg80.
- **Create mode:** bg23 (create-moves ring); bg29 (practice arena).
- **Not offered:**
  - **bg19 "DRUID ARENA"** (the Undertaker story arena): complete, and it has a menu thumbnail `arena_drui`, but there's no unlock string. Rule 0x56 (story 15-man rumble) forces it. A good candidate for the arena list.
  - **bg24** (Superstars-style arena, no crowd textures) and **bg26** (a RAW test copy): not in the game's file list, but both copies of stages shipped in bg25.pac.
  - **bg25** "WWE APPROVAL": a test bundle that also holds an old SmackDown-era crowd-brawl stage (STG/0025).
- **Match structures** (bgEtc.pac):
  - Steel cage (CAGE).
  - Two Hell in a Cell structures:
    - the old breakable cell (CELL, with breakable fence panels);
    - the new larger cell (CELO), plus a CELO copy without collision (CELT).
  - Elimination Chamber with pods (CHAI).
  - MITB briefcase and ladder-championship hanging belt (LADM / LADC), plus 14 hanging-prize sets (STGL).
  - Weapons, including **parking-lot tires** `plb_tires07-09`. The weapon parameter table also lists a bumper, tire iron, bat, pool cue, TVs and a pillow, some marked for crowd brawls.
- **Not present:** ambulance, casket, Punjabi Prison, Buried Alive structures, lumberjack-specific props.

## How a restore would be done (when asked)

- **Menu rows.** `port/tools/patch_menu.py` and `src/game_files.cpp` already add rows to MFLO/0000 (GRAPHICS, EXIT, ACHIEVEMENTS). A match row is a copy of a sibling match leaf with +0x5C set to the new id and its own label.
  - **The MFLO table's slot is full.** Each added row must replace a hidden record (8 exist; 3 are already used) or the table must be moved.
  - For more than about 5 rows, a port-side hook that adds rows in memory is better than patching the file.
- **Labels.** Where the cut label still exists (A054, A062, A06B, A073, A080) use it; otherwise add a port string, as menu_hooks.cpp does for GRAPHICS.
- **Test each restored id in game:**
  - win conditions (FCA pins outside the ring, cage pin/submission, rumble count, over-the-top eliminations);
  - the in-match name;
  - the results screen;
  - Universe and records, which store match ids.
- **Special Referee, Lumberjack and manager matches** first need character-select work (slot kinds 1 and 2), which overlaps the "managers playable" task.

## Character-select pointers (for the roster-limits work)

- **Rule record slot kinds** (+2..+19): 0 wrestler, 1 referee, 2 manager, 3 waiting entrant.
- **Flag byte f1** (+65: 3, 6 or 9) may be a roster or gender filter (unverified). Mixed Tag has f0 = 0x0B.
- `sub_828B4970`: the manager-rule predicate.
- `sub_827374A0` (0x82737768-0x827377C8): counts manager slots and subtracts them from the participant count.
- **Participant role** +2624 is set from the slot data by `sub_8257C290`, called at 0x825BE550 and 0x825BE608 (`sub_825BE3F8`).
- `sub_8260E150` (0x8260E1F0): role 1 together with rule 0x53 (Special Referee).

## Open questions

- The meaning of most rule flag bytes and of the 64-byte second record (resource type 9).
- Whether Universe or Story Designer can already pick the FCA / cage pin & give-up ids: script natives `sub_82BB2D80` / `sub_82BB2E08` read family lists that include FCA 0x2B, 0x2E, 0x2F, 0x30.
- The in-ring brawl ids 0x63-0x68: who uses them.
- Whether the Druid arena works as an exhibition arena.

## Implemented (`port/src/match_types.cpp`)

**Menu rows are added at runtime**, not in menu.pac:
- `sub_82BAA6E8(menus, table, size)` parses MFLO/0000. Its caller frees the table afterwards.
- It reads only header +4 (total) and +8 (shown), copies every shown record into 76-byte entries, and builds its group index from the table. All of that is sized dynamically.
- The hook hands it a copy with rows inserted after their anchors and both counts raised. No file-size limit applies, and patch_menu.py's hidden-record trick isn't needed for these rows.
- A submenu finds its rows by (depth, parent node, +0x38). New groups and nodes get ids above the existing ones, and their rows go at the end of the table.

**Rows added** (all tested in game with test saves):

| Menu | Row | Rule | Notes |
|---|---|---|---|
| ONE ON ONE | FALLS COUNT ANYWHERE | 0x2B | the cut row's own label A054 |
| TWO ON TWO | FALLS COUNT ANYWHERE TORNADO TAG | 0x2E | label A062 |
| TRIPLE THREAT | FALLS COUNT ANYWHERE | 0x2F | label A06B |
| FATAL-4-WAY | FALLS COUNT ANYWHERE | 0x30 | label A073; played (4 picks, match card, match) |
| ROYAL RUMBLE | 15-MAN, 25-MAN | 0x15, 0x17 | labels 5313/5314; the select screen opens (play-through not tested) |
| 6-MAN | LUMBERJACK | 0x55 | see below |
| TRIPLE THREAT / FATAL-4-WAY / 6-MAN | BACKSTAGE > the 7 areas | 0x70-0x76, reshaped | see below |

**Backstage with 3, 4 or 6 people.** The area comes from the rule id; 0x70-0x76 are the 2v2 areas.
- `sub_8243FCC8(?, group, row)` returns 2000 + rule. The hook notes when the row is in one of the new submenus' groups.
- `sub_827374A0(match, rule)` sets the match up (it runs as the row is picked, before character select). There the rule's record is reshaped like normal triple threat (0x0D), fatal-4-way (0x0E) or 6-man battle royal (0x23). The fields copied:
  - of the 100-byte record: +0..+27 (people, start places and teams, +20, +24), **+44, +52 and +64**, which choose the select screen;
  - **+35 of the 64-byte option record**, the people count. (The earlier note said +43; the file shows +35.)
- Setting up any other match restores the record.
- Played: a triple threat in the GM office and a 6-man match in the GM office.

**Lumberjack (0x55).**
- Its record keeps its 6 people: 3 fighters (teams 0, 1, 2) and 3 lumberjacks (team 3).
- Its select fields (+24, +36, +44, +52, +64) come from 0x23, giving the 6-person select screen. Without this, select shows 2 slots and crashes on the second pick.
- The story script (`sub_822C3D08` -> `sub_822BB158`, story mode only) marks lumberjacks for the AI (character +2572 -> +168 = 1). The port does the same from `sub_82225D68` (the per-character competitor check, which runs in every match).
- Played: the lumberjacks stay outside the ring while the others fight.

**Test aid.** `SVR2011_TEST_RULE=<hex>` plays that rule from ONE ON ONE -> NORMAL.

## 50-man Royal Rumble: not done

The rumble size comes from `sub_828B4AC8`, a hard-coded table (0x14 -> 10, 0x15 -> 15, 0x16 -> 20, 0x17 -> 25, 0x18 -> 30, 0x56 -> 15), not from the record. 30 is built into the engine:
- the entrant list u32[30] (match object +13544);
- **30 in-match character objects** of 2116 bytes each (match state +424..+63904), with about 40 accessors;
- rumble tables of 30 entries;
- a 32-bit entrant mask in `sub_82735A90`;
- live settings u32[30].

A 50-man rumble would need "slot recycling": reload an eliminated entrant's character slot with entrant 31 onwards, and track numbers and eliminations on the port side. That is a large, risky change (high effort). The 15- and 25-man sizes were added instead.

## Whole backstage as an arena (done)

**Menu.** FREE-ROAMING BACKSTAGE (label 0x9C90) is the last row of every BACKSTAGE list:
- 1v1: rule 0x19;
- 2v2: rule 0x1A;
- triple threat / fatal-4-way / 6-man: rule 0x1A, reshaped for 3, 4 or 6 people.

**Rooms.** bg78 loads every room. The 'CFRS' task (`sub_825310B8`, every frame) hides all but the corridor, the interview set and the one room at the camera position, which shows black through doorways.
- The hook shows rooms 0, 2-9 after the update (`sub_8252FFF0(task, room, 1)`) for rules 0x19/0x1A outside story mode.
- It keeps the objects the game always hides hidden (`sub_8252FF40`).

**"Is backstage".** `sub_821852E0` deliberately says no for 0x19, so the match got the ring camera and the AI stood still. The hook returns yes for 0x19/0x1A outside story mode. That gives:
- the backstage camera (`sub_82313D98` makes it);
- a working AI;
- the fight box.

**Fight box.** A backstage match keeps its fighters in a box set up by `sub_8224EF28(box)` per area: centre +32/+36/+40, half sizes +64..+76, also copied to 0x82D9E9D4..E0 for the clamp `sub_821E5408` and the AI.
- The whole backstage has no area there, so the box stayed a point. Fighters were pinned at the origin, and grapple pairs shot out of the level.
- The hook gives it a box around all of the backstage: centre (-10, 0, -40), half sizes 520/510/525/515. The backstage's own wall mesh (bg78 HMD 0x3E4, the whole outline) then keeps everyone in, as in story mode.

**Rule records.** Rules 0x19/0x1A get the parking lot's records (0x1B / 0x70) apart from their names. That was tried for the AI and kept; the "is backstage" hook was what fixed it.

**Camera.**
- **Distance:** the backstage camera's distance (`sub_822F26B8`: camera+932 = radius x 3.7) is x 2.4/3.7 in arena 78, so closer.
- **Framing** (`sub_82227690`, a sphere around all competitors): with more than 2 people, it becomes the average position of the fighters within 220 of the player (the first competitor), with radius at most 90. The camera stays on the player's fight; a fight elsewhere is left out.

**Tested:**
- 1v1: the CPU fights.
- 6-man: everyone stays inside; the camera stays close on the player's fight.

**Known:**
- Wall collision is skipped during grapples in every area (`sub_821E5910`), so a grapple at a wall could still push a pair through it. Not seen in testing.
- The camera doesn't avoid walls, so a wall can come between it and the fighters.
- Some areas behind the fighters render dark or black. These look like unlit room shells seen from outside.

## Lumberjack: a custom version (research, 2026-10-03)

**What a real Lumberjack match needs:** two wrestlers in the ring, only they can win. The lumberjacks stand around the ring on the floor. A wrestler who leaves the ring is attacked by them and thrown back in, and there are no count-outs.

**What the game's own Lumberjack (rule 0x55, Road to WrestleMania only) is:**
- **Record:** 6 people, teams 0, 1, 2, 3, 3, 3. That's a three-way fight with three lumberjacks on team 3. The "is a competitor" check `sub_82225D68` says no for team 3 in rule 0x55, and `sub_825EEA80` says no for people 3 and up.
- **Start places:** the placement table (below) puts the three lumberjacks on the floor around the ring.
- **Behaviour:** the story script `sub_822BB158` only sets one AI value on team 3 (character +2572 -> +168 = 1). It does not keep them outside. In test, all four lumberjacks walked into the ring about 3 s after the start and brawled. In the first test, with the 6-man select layout, a team that included lumberjacks won by pinfall. The engine has no lumberjack AI to switch on.

**Start places (done, see match_types.cpp):** `sub_822AD738(placer, rule, ?)` places people from a table at placer+4.
- **Entry layout:** 88 bytes per rule id. +0 is the id, then 6 people x 12 bytes: kind (1 = wrestler, 2 = manager), then int16 x, y, z and facing, in tenths. y is -120 in the ring and 0 on the floor.
- **Last record:** kind 6, the referee.
- **Examples:** managers (rule 02) stand at (400, 0, 110). Tag partners (03) use kind 1 with a value 0x1B62 (the apron) at (220, -120, 227).

**Now:** 2 wrestlers and 4 lumberjacks (person 2 is moved to team 3 and to the floor at (500, 0, 0)), all four starting on the floor, one per side. They still walk in and fight.

**Manager slots (tried):** making people 2-5 kind 2 (managers) changes the select screen to 2 picks (the match card still says LUMBER JACK MATCH). But exhibition never fills manager slots, so the match was a plain one on one. Using them would mean filling the slots ourselves: random superstars, or picks. The people list is not in the live settings at 0x82E3DE00, which only holds per-slot flags at +0xFC..+0x101.

**Custom version - done (2026-10-04, match_types.cpp):**
1. **Who:** you pick 2 wrestlers (the select fields of rule 0x00), and 4 random lumberjacks are chosen.
   - They are selectable, not DLC, of the picks' gender, and not a pick under another id (same name or same person, +228).
   - They are written into the live match's slots (*0x82EDEB48 +432 + i*2116: +8 id*100+attire, which MUST be attire 2; +54 id; +5 team 3; +4 kind 2; -8 CPU) as `sub_828BBEF0` builds the people.
2. **At most 4:** `sub_828BBEF0` takes exactly 6 people from the slots (an unrolled check of 6 slot blocks), then the referee (person 6) and the commentators (7-8). Raising the record's people count is ignored. Raising it before the select screen crashes its set-up (`sub_827374A0` reads 6 slots). 6-8 lumberjacks would mean redoing the people builder and the per-person tables.
3. **Staying outside:** as managers (kind 2) they keep to posts on the floor about 55 out, one per side. As wrestlers (kind 0) they start in the ring and brawl. With entrances off, wrestlers get the in-ring start places.
   - Neither role (+2624: 0 wrestler, 2 manager), the AI mark (+168), the info kind (+12) nor the target (+2224, a character pointer) makes a manager fight during a match. The AI kind is fixed when the character is made.
   - Moving a character by writing +288/+272 or the body does not stick.
4. **Going for a wrestler:** a per-update controller.
   - A wrestler is on the floor when y > -6 outside +-30 (in the ring y = -12; +444 byte: 0 ring, 1 outside).
   - After half a second there, the nearest lumberjacks within 20 (two at most) each start the paired move 1000 with him once, via `sub_82191AA8(fighter, opponent, 1000)` from the fighter control hook `sub_82216C58`. Back in the ring, he can be punished again on his next trip out.
   - Not done: a "throw him back in" move. The candidates checked (804/806/901) are running attacks.
5. **No count-outs:** the rule's 64-byte record (misc.pac OPT, +8 + id*64; bit 7 = locked) has byte 5 = count out (normal 0x0A, Lumberjack/FCA/ER/cage 0x80 = locked off). In a match the live byte 5 is 0.
6. **Can't win:** managers are not competitors (`sub_82225D68`, `sub_825EEA80` say no for team 3 / people 2+).
7. **Referee ejection:** string.pac has the referee motions REFEREE WARNING / GET DOWN / EJECT MANAGER (0x3220, a motion name) and "MANAGER EJECTED" (0x8D2, a message). No ejection was seen in the tests.

## Lumberjack attacks (2026-10-06)

**Why the old tries froze:** the ids tried earlier (4999, 3500, ...) are misc.pac move-table ids, not motion ids. Motion ids are what a fighter's +212 shows: 20500 idle, 1000 lying down, 20 getting up.

**Starting a motion:** `sub_82191AA8(fighter, opponent, motion)` (= `sub_8218F550(..., 0)`) sets both fighters' opponent (+96) and puts both into the same motion.
- So only paired moves work.
- A strike (3128-3130; the victim plays 300-307) would make the victim throw it too.

**Motions seen in CPU fights** (`SVR2011_TEST_MOTION_LOG=1`):
- 102: lock-up;
- 120: a front grapple;
- 8030: a throw (the victim then plays 6801 -> 50, down);
- 10901: a throw (the victim then plays 449, down);
- 5630: also a grapple.

**What didn't work:**
- `sub_8220AB68(fighter, motion)`: a motion request to one fighter. It needs +96 set; with it set, a manager's motion doesn't change.
- Buttons in the input object (`sub_8221D320`; +68 pressed, +72, +76 held; X = 0x10): managers ignore them. Their AI drives +56 instead, and CPU wrestlers' AI doesn't use the input object at all.

**Interference is a DQ:** a lumberjack (a manager, team 3) who hurts a wrestler gets lost byte (+447) 7, and the judge ends the match ("WINS BY WAY OF DQ"; live +288 3, the lumberjack the loser).
- Live +4 = 1 doesn't stop it.
- `LumberjackBeforeJudge` (called from the judge hook in `slobber_knocker.cpp`) clears that byte on lumberjacks, and the match goes on.

**Now:** a wrestler on the floor for 0.5 s is grappled by the nearest lumberjacks (two at most), in turn 120, 8030, 10901 (`kAttackMotions`). He gets the lumberjacks again on each trip out.

**Not done: a "throw him back in" move.** No paired motion that rolls the victim into the ring has been found yet.

**Test aids:**
- `SVR2011_TEST_LJ_FORCE=<s>`: a lumberjack attacks person 0 every `<s>` seconds;
- `SVR2011_TEST_LJ_MOTION=<id,...>`: the attack motions;
- `SVR2011_TEST_MOTION_LOG=1`: each fighter's motion changes;
- `tools/lumberjack_test.ps1`: each menu step is checked in the log (`tools/lim_step.ps1`), because the title's demo match starts if a press comes too early.

## Weapons everywhere (done)

A No DQ match with weapons already lying in and around the ring at the bell.

**Where the game's placed weapons come from:**
- The table is bgEtc.pac `STG/WPON` (`STG/WPBS` backstage) entry 45010, loaded by `sub_8227D938`. It is kept at `*(0x82E3BE98)`:
  - +4 s16 count;
  - +8 -> 8-byte heads {s16 key, n, link, pad};
  - +12 -> {int count; record*} per key.
- The key is the rule id. The link (1000-1002) is the shared ringside set: announce tables, steps, bell, belt.
- Each record is 28 bytes: f32 position, f32 rotation (degrees), s16 motion (15010 lying, 15000 standing, 15305 stacked), u8 place (0 ring, 1 floor), u8 model.
- Models: 4 chair, 5 table (every other one becomes 9), 11 ladder, 63 trash can, 89 guitar, 60 crutch, 90 mop, 17 tire, 112 barbell.
- `sub_8227B938` makes the weapons as the match loads; `sub_8227D130` (from match init `sub_822ADE80`) places them at the start and stows the rest under the ring.
- Models must be in the per-match load list `*(0x82E3C0E8)` (built by `sub_82301148`), or the weapon silently doesn't appear.
- Extreme Rules (0x4D-0x50, live option +56) loads 87, 15, 60, 89, 11, 88, 5, 63 and 90 (plus chair 4 in every match), but has no records.

**What the port does (`match_types.cpp`):**
- A WEAPONS EVERYWHERE row follows each EXTREME RULES row.
- ONE ON ONE's list is full: a list shows at most 14 rows, so a 15th row isn't displayed. There, EXTREME RULES becomes a submenu holding EXTREME RULES and WEAPONS EVERYWHERE.
  - A submenu's rows need depth +0x16 = the parent's + 1.
  - +0x04 is the description string; +0x64 is not.
- For that match, the rule's {count, records} entry points at the port's 8 records while `sub_8227B938` and `sub_8227D130` run, and is put back afterwards:
  - 2 chairs in the ring;
  - 2 tables by the apron;
  - a ladder;
  - a trash can;
  - a guitar;
  - a chair on the floor.
- Tested: 1 on 1 (0x4D) and triple threat (0x4F), with screenshots of the weapons in place.

## Match Creator / option locks (research, 2026-10-05; not done yet)

**OPT record (64 bytes, `*(0x82EDE954)+11900+id*64`, misc.pac OPT at 0xC8B4):**
- Bit 7 = locked; bits 0-6 = the value (forced when locked).
- Bytes:
  - 1 pinfall; 2 KO; 3 rope break; 4 DQ off; 5 count-out; 6 over the top rope; 7 give up; 8 minutes; 9 cage bits; 12 iron man falls;
  - 20 Hell in a Cell; 21 timed; 26 last man standing; 27 ring out; 32 interference (forced 0 offline); 33 outside allowed (guess);
  - **34 people count** (+35 is a free-for-all flag); 36 tornado; 37 elimination; 38 entrance; 40 first blood; 41 chamber; 44 escape door; 56 extreme rules; 58 tag; 59 inferno.
- The rules screen's rows come from `sub_82470BC0`: row disabled if its OPT byte has bit 7.
- The live settings come from `sub_828C48E8`: the user's value is used only where unlocked.

**Match Creator steps:**
- misc.pac `/MRME/MRPD` (PACH at 0x932000, loader `sub_82490558`): per-family "allowed" bytes. 0x09 free, 0x00 disabled. Example: tag allows only the standard ring.
- Families come from `sub_82490918`.

**Arena:**
- `sub_828B5558` with RUL +36: 0 any, 1 flagged arenas, 2 none, 3 arena 20, 4 = RUL +40.

## Slobber Knocker (done, a4ae58f)

**Menu:** HANDICAP -> SLOBBER KNOCKER (after GAUNTLET, group 0x0B).
- Uses the gauntlet rule 0x52, reshaped while it is played:
  - the 1 on 1 select screen (rule 0x00's select fields);
  - 5 people (the count from 0x58; OPT +34);
  - people 2-4 are waiting opponents (team 1). They are kind 2 during select so they aren't picked, and kind 3 in the match. They are random superstars of player 1's gender.

**Gauntlet at run time:**
- Characters at 0x82E3CC50:
  - +446 state: 0 in, 1 waiting, 4 beaten;
  - +447 lost; +448 by whom; +1800 team; +2624 role (3 waiting); +2348 walked in; +476 still present (0 once gone).
- The judge `sub_82245618` brings in a waiting teammate (+446 0) of the loser, and ends the match when there is none.
- The entry task `sub_82328AA0` walks in an active entrant with +476 0 and +2348 != 1 once the match time passes info +40 (s16). An entry time of 0 never walks in.

**Endless:** a beaten opponent, once gone (state 4, lost 0, +476 0 for 1 s), waits again: state 1, role 3, +2348 0, entry time 1. The line goes round the 4 opponents. If a fall comes with no one waiting, a beaten one waits at once.

**The count:** an ImGui overlay "SLOBBER KNOCKER  BEATEN: n" over the match. Falls are counted in the judge hook.

**Not done: a new superstar each time.**
- Unloading a beaten opponent's slot (`sub_8217CCD8`, as the Royal Rumble does) and loading a new one as the run-in task does (`sub_822F5AD8`, `sub_8217CB48`/`CB68`, `sub_8224AB90`) works most times. But the characters' job (thread 22: `sub_82252610` -> `sub_82258CC0`, a per-character component, obj+136) can still use the freed character, and crashes.
  - Waiting for +476 0, setting state 5, and doing it inside the judge (the match's update) all still crashed sometimes.
- The game's swap task (`sub_825BDF60` / `sub_825BDFD8`, from `sub_825A85B8`) fills empty person slots only. With a live character in the slot, the draw crashed.
- A safe point to free a character is needed. The Royal Rumble eliminates first (`sub_8223FD78`), and its manager `sub_8224C1B8` notifies listeners before reusing a slot.

**Test aids:** `SVR2011_TEST_SK_LOG=1`, `SVR2011_TEST_SK_BEAT=<s>` (the opponent loses), `SVR2011_TEST_SK_LOSE=<s>` (player 1 loses).

## Slobber Knocker: Anywhere (all six rooms played by a script, the men beaten by the test)

HCTP's backstage one (`re_play_rules.md` 12.1c): 1 against 4 in each of six HCTP rooms (35, 33, 34, 31, 30, 32), one man at a time, 24 in all, against the clock. All of it is in `hctp/slobber_anywhere.cpp`.

**Menu:** HANDICAP, right under SLOBBER KNOCKER; the list then has 14 rows, the most it shows. Picked as a ONE ON ONE (0x1B) in room 35. Only with HCTP's rooms and the tables from the maker's disc (`slobber.txt` in the room package), one player, offline.

**From room to room** (read in the game's code):
- Each room is a match of its own: rule 0x70 shaped like the 6-man battle royal 0x23, five people, the player team 0 and the four others team 1.
- At the gate, under black, the match's flow object (vtable 0x82008E28 for a match from the menus, else 0x82008BC8; same phase numbers) goes down the way of the game's QUIT (seen in all rooms, 1.3 s): `sub_82322628` (no winner, a fade, 0x82E3BCC0 = 2), then phase 15, which goes to 18 and to the end, past the results and their menu. Phase 13 (`sub_822FF268`) is no teardown: it goes 13, 9, 10, 11 and starts the match again in the same scene (seen).
- `sub_82165290` then says what comes next (`sub_821653C0` acts on it: 1 nothing, 2 the match again, 4 the menus): 2, and in the place of the game's restart `sub_82197C98` the next room is set up and loaded by `sub_82197C40`. The restart itself would put the people of the last match back (copy at set-up +1720); `sub_82197C40` keeps the new ones and loads, and is what the menus' start `sub_82575250` runs. RESTART MATCH (`sub_822FF280` in both flows, phase 30 in the second) goes the same way, to room 35.
- Health, meter, clock and the held weapon are carried over by us.
- Waiting men: state 1, role 3, +476 = 0, far off. The match's box follows everybody: `sub_8224F7B0` moves its middle each update towards the half between the smallest and largest place of all nine men (`sub_8224F338` x, `sub_8224F4C8` z), but for those of role 1 or with byte +1632; so the waiting men have role 1 during that call. They are also left out of the clamp `sub_821E5408`. A beaten one: state 4, lost 0, before the judge.

**Its end, as HCTP's:** a time among the ten best asks for a name (up to 21 characters, four sets, LB / RB), then the table; any other win and a lost match show the table alone. Our own: the banner before it, a time kept without a name after 60 s with nobody there, and the file, `Saves/.info/anywhere_times.txt`, never the save.

**Test aids:** `SVR2011_TEST_MODE=anywhere`, `SVR2011_TEST_ANYWHERE_BEAT=<n>` (each man is beaten n updates after he came, the player is sent through each gate; such times count for the table like any other). `SVR2011_TEST_ANYWHERE_WAY=<a digit for each gate, the last for all that follow>`: 1 as QUIT does (without the variable too), 2 by way of a win and the results (each room is then booked in WWE Universe by `sub_825B5A98`, which QUIT's result 13 stops), 3 straight to phase 17.

## Match Creator unlocks (done, first set)

**MATCH CREATOR pages:**
- The `/MRME/MRPD` tables at misc.pac 0x932000 (PACH, 11 chunks, data base 0x93208C) have chunk pairs (defaults, allowed) per page:
  - 1/2 ENVIRONMENT, 8 rows;
  - 3/4 WIN CONDITION, 11 rows;
  - 7/8 RULES, 6 rows;
  - 5/6 and 9/10 are combination tables.
- One byte per family (68 families; `sub_82490918`: table 0x8201E4F8, u32 rule ids) and row. 0x09 free, 0x00 greyed.
- Loaded by `sub_82490558(loader)` into loader +48/+52 (env), +64/+68 (win), +72/+76, +80/+84 (rules), +88/+92.

**Port (`match_types.cpp`, hook on `sub_82490558`):**
- K.O. and FINISHER MATCH are allowed wherever pin and give up is (the cages and others).
- A TIME LIMIT is allowed wherever it was greyed.
- The INFERNO ring is allowed for triple threat (family 28) and fatal-4-way (family 36).
- Royal Rumble (60), Elimination Chamber (48/49) and backstage (12/26/55) are left alone.
- Tested:
  - a steel cage with K.O. and Finisher Match on played to the end;
  - a triple threat in the Inferno ring played 2 minutes.

**Per-match rule locks (OPT bit 7, hook on `sub_828B5078`):**
- K.O., ROPE BREAK and GIVE UP are unlocked, and DQ where it is locked on.
- Not for Royal Rumble, Elimination Chamber, backstage, story rules or Lumberjack.
- These are the rules screens that read the OPT record (`sub_82470BC0`, the online lobby `sub_824F4270`). MATCH CREATOR uses MRPD instead.

**Not unlocked (likely to break):**
- count-outs in matches of more than 2;
- over the top rope outside battle royals;
- structures for tag / 6-man;
- chamber;
- interference (forced off offline in `sub_828C48E8`).

## Elimination rows (done)

**The engine already supports elimination with 3 or 4 people.** MATCH CREATOR -> RULES -> ELIMINATION (MRPD rules row 3) is offered by the game itself for triple threat and fatal-4-way: normal, falls count anywhere and extreme rules. It is not offered with a cage, cell, ladder, table, TLC or backstage.

**What happens with it on:**
- A pin or give up sets the loser to state 4: the judge `sub_82245618` eliminates instead of ending.
- The eliminated wrestler leaves the ring (area 1), and the match goes on.
- The last fall decides the winner (live +288 / +9968).
- End steps and highlights run as usual.

**Port (`match_types.cpp`):** an ELIMINATION row after NORMAL (and FALLS COUNT ANYWHERE) in TRIPLE THREAT (0x0D) and FATAL-4-WAY (0x0E).
- The live rules are built by `sub_828C48E8(rule, live, saved)` from the option record and the player's MATCH CREATOR record for the rule (28 bytes, +18 = ELIMINATION).
- For these rows the saved +18 is 1 during that call, and restored after. The player's MATCH CREATOR settings are not changed.
- Setting only the live +37 byte was NOT enough: the first fall ended the match.

**Tested:**
- triple threat and fatal-4-way ELIMINATION rows: two eliminations, then the winner; highlights played;
- a plain triple threat afterwards had live +37 = 0.

**Test aid:** `SVR2011_TEST_FALL_LOG=1` (`slobber_knocker.cpp`) logs every character's state, lost and team, plus the 64 live option bytes, whenever a fall state changes, and the judge's decision.

## Three Stages of Hell (done)

**Menu:** ONE ON ONE -> EXTREME RULES submenu, the 3rd row (after WEAPONS EVERYWHERE). The row is a normal one on one (rule `0x00`); `match_types.cpp` marks the match and `three_stages.cpp` does the rest.

**How it works:** it is one match, not three, so health and damage carry over.
- The falls judge `sub_82245618` (hooked in `slobber_knocker.cpp`) first calls `ThreeStagesBeforeJudge`.
- A fall is a character's lost byte (+447). If the fall doesn't win the match, it is counted for the other wrestler and taken back (lost and beaten-by set to 0), and the judge goes on.
- The live rules (`0x82E3DE00`) then switch to the next stage. The game reads them mid-match:
  - fall 2, FALLS COUNT ANYWHERE (as rule `0x2B`): +1 = 2, +17 = 1, and no rope break, count-out or ring-out;
  - fall 3, LAST MAN STANDING (as rule `0x3B`): +26 = 1, and no pinfall, give up, count-out or ring-out.
- Overlay: the score and the current fall at the top of the screen. It is kept up by each world update (`ThreeStagesUpdate`), because the judge isn't called during an LMS count.

**Tested:**
- falls 1 and 2 were forced. In fall 3 the CPU played Last Man Standing on its own: the STAND UP / tap-or-hold count showed, and the match ended "RANDY ORTON WINS BY WAY OF KO" (2-1);
- the first test forced all three falls, and the match-end steps and highlights ran.

**Not seen in tests:** a pin outside the ring in fall 2 (the rules are the same bytes as rule `0x2B`).

**Game behaviour:** a long match can bring a run-in. The game loads two hidden characters at match start (slots 2 and 3, role 3 "waiting", one per side), and one walked out about 2 minutes into fall 3. It appears to be the game's own feature: no port code adds those characters.

**Crash found on the way:** `sub_8217AB58` is the sibling of the queued callback `sub_8217A718` that `frame_rate.cpp` already guards. It read a gone object's +156 part (guest 0x5E0) 16 s into a fall-3 test. It is now guarded the same way.

**Test aids:**
- `SVR2011_TEST_3S_FALL=<s>`: every `<s>` seconds person 1, then person 0, loses a fall (falls 1 and 2 only);
- `SVR2011_TEST_3S_LOG=1`: the live bytes and characters, once a second.

## Championship Scramble (done, 9e347c4)

**What it is:** the game's own match, cut from the menus: rule 0x26 (5 people, timed, the clock locked on), MATCH CREATOR family 61. Its row is still in the menu table (PLAY's last record, label A038 CHAMPIONSHIP SCRAMBLE, screen 0x7D0, rule 0x26) with flag 4 at +0x3C hiding it.
- Showing the PLAY row isn't enough: rows in PLAY only open submenus, and picking it does nothing.
- So it is a row in FATAL-4-WAY (`kRows`: after NORMAL, label A038, rule 0x26).

**Everything after the row is native:**
- the title pick ("CHAMPIONSHIP SCRAMBLE 5 MINUTE"; titles only change hands in Universe / Title Settings);
- a 5-person select with an ENTRY ORDER option, and the vs screen "CHAMPIONSHIP SCRAMBLE";
- in the match: 2 start and one more comes in about each minute until all 5 are in (role 3 waiting entrants);
- a pin doesn't set anyone's lost byte: a short cut-scene celebrates the new interim champion and the fight goes on;
- at the 5:00 bell the last one to score a fall wins, the referee raises his hand, then highlights and results.

**Tested:** from the menu (title pick, 5 picks, the match running), and two full 5-minute CPU runs (`SVR2011_TEST_RULE=26`, `SVR2011_TEST_MATCH=... cpu=all`): entries, mid-match pins, the result at the bell, no crash.

**Note:** FATAL-4-WAY now has 14 rows, the most a list shows.

**Test aid:** `SVR2011_TEST_MENU_DUMP=<hex group>` logs a group's menu records, and any record of rule 0x26, as the table is read.

## Match Creator: everything allowed (2.0.5)

**Tables:** `sub_82490558(loader)` loads misc.pac `/MRME/MRPD`'s 10 tables to loader +48, +52, +64, +68, +72, +76, +80, +84, +88, +92 (chunks 1-10).
- Per family (68; `sub_82490918`, table 0x8201E4F8): defaults 1/3/7, allowed 2 ENVIRONMENT (8 rows), 4 WIN CONDITION (11), 8 RULES (6).
- Combinations:
  - 5: ring structure x win;
  - 6: a win row's value x the others (24 lines; 0x0A is the row itself);
  - 9, 10: the same for the rules.
- Cells: 0x09 free, 0x00 greyed, 0x02-0x04 fixed.

**Now:** every 0x00 cell is 0x09, except the following, which keep the game's own cells:
- the kept families: Royal Rumble, Elimination Chamber, backstage, in-ring brawls, and the INFERNO 1 on 1 (family 1);
- FLAMING TABLE (only a table match's own);
- CLIMB OUT / ESCAPE (a cage's own, via ring x win);
- OVER THE TOP ROPE in a cage, cell or chamber ring, and in team families (14-27, 45-47, 52);
- the CHAMBER ring;
- the INFERNO ring outside 1 on 1 / triple threat / fatal-4-way normal;
- ladder / TLC families: no cage/cell/inferno ring and no new win conditions.

**Live rules:** the option record's locked-off bytes (0x80) that the MATCH CREATOR's rows set are opened while `sub_828C48E8` builds a match's live rules, so the saved choice counts. Bytes that are locked on keep their value.

**RING OUT (report 591fee, 2.2.9):** the only row freed where the record locks the option ON (+4 "no exiting" = 0x81), so the choice did nothing: battle royals 0x22-0x25 and cages 0x3C-0x42.
- 0x22 / 0x23 with OVER THE TOP ROPE off: +4 is opened while the live rules are built when saved +17 is not 0 (offline only). Count-outs eliminate one person there (live +29 is on, `sub_82244E88`).
- Greyed again: the cage families (9, 20, 32, 41), and in chunk 9 the cage / inferno rings, OVER THE TOP ROPE on, climb out and escape.
- BATTLE ROYAL's own default has OVER THE TOP ROPE on: the game then plays 0x25 / 0x24. `svrtest --rule 23` plays 0x25 too; set it up in the menus to test 0x23.
- MATCH CREATOR settings last until the match is picked again from the menu; that is the game's own way (same with `SVR2011_TEST_MC_OLD=1`).

**Saved record (28 bytes) -> live bytes:**
- +0 ring (live 9, 14, 20, 25, 38, 41, 46, 59, 63);
- +4 pin/give up (1, 7);
- +5 2 out of 3 (13); +6 ironman (12, 22);
- +7 over the top (6, 4); +8 K.O. (2);
- +9 last man standing (26); +10 finisher (23); +11 first blood (40);
- +12 flaming table (39); +13 climb out (28, 9); +14 escape (44);
- +15 ring out (27); +16 rope break (3); +17 DQ / count-out (4, 5);
- +18 elimination (37, 11, 29); +19 falls count anywhere (1 = 2); +20 time limit (8, 21, 10).

**Sweep** (`tools/mc_sweep.ps1`, `runs/mc_list.txt`; 23 rules x 11 options, CPU only, 40 s each; `SVR2011_TEST_MC` sets the saved record):
- 192 OK and 10 ended normally.
- The 29 "frozen" were mostly test artifacts: the OVER THE TOP ROPE first-time help box waits for A, and hold struggles (an RS bar) wait for player 1's pad even with `cpu=all`.
- **Crashes:**
  - tag (0x03, 0x09) and 6-man (0x08) with over the top rope or the inferno ring;
  - INFERNO 1 on 1 (0x51) with last man standing.
- **Hangs / idle CPU:**
  - ladder/TLC families in cage/cell/inferno;
  - fatal-4-way ladder with last man standing (the job thread busy, the draw waiting);
  - the inferno ring in tag/ladder/ER/submission matches.
- **Not tested:** fatal-4-way IRONMAN stuck once (already allowed by the game).

**Test aids:** `SVR2011_TEST_MC="<saved byte>=<value>,..."`, `SVR2011_TEST_MC_OLD=1` (the game's own tables).

## Hell in a Cell: Tables & Ladders (done)

**Menu:** each HELL IN A CELL row (ONE ON ONE 0x31, TWO ON TWO 0x32, TRIPLE THREAT 0x33, FATAL-4-WAY 0x34) becomes a submenu: HELL IN A CELL, then TABLES & LADDERS. Not the 6-man cell (0x35): the Extreme Rules option (+56) that loads the table and ladder models crashed 6-man matches. Switch mod `hiac_tables_ladders`.

**How:** the WEAPONS EVERYWHERE machinery (`match_types.cpp`): the rule's placed-weapon list is swapped for `kPlacedCell` while the weapons are made and placed, and the live rules get the Extreme Rules bytes (+3 0, +10 0, +27 0x80, +56 1).
- The cell's walls are at about ±55 (the AI's wall zone runs 40.3-55.3). Weapons at 44 from the middle ended up against the wall and the CPUs couldn't pick them up (8 tries, nothing in hand); at 40 they can.
- Tested: 1-on-1 and triple threat, CPU vs CPU, 150-180 s each. The weapons are made, the CPUs go for the ladders and use them (a weapon in hand 48-60 s of a minute), no crash.
- Test aid: `SVR2011_TEST_MODE=cell_weapons` (ONE ON ONE NORMAL plays it); with `SVR2011_TEST_RULE=33` the triple threat one.

## Hell in a Cell roof (research, 2026-10-08)

- The game has roof fighting: help texts CLIMB CELL WALL, STOP CLIMBING CELL, CLIMB DOWN FROM CEILING, SHOVE OPPONENT OFF CEILING, BREAK CELL CEILING (grapples on the two breakable middle sections), CELL SIGNATURE / FINISHER; commentary "THROWN FROM THE TOP OF THE CELL", "RIGHT THROUGH THE CELL".
- The cell is live option +20 (118 functions read it through `sub_825740C8`). `sub_828B4758` (rule 0x31-0x35) has one caller.
- The roof is a level reached through the climb, not ground at a height:
  - a person's height (+292) written in a match is put back within a second;
  - the start table (`sub_822AD738`, y in tenths) at -900: the game puts the person on the floor under the spot (the ring).
- The AI has a cell-wall climbing zone (type 10, `sub_8281B040`: x 40.3-55.3).
- The on-roof state (2026-10-13): area +444 = 10, set by the ground function `sub_8218EB88` from the REAL position vector *(char+304) (+288..296 is a copy; y is down: the roof is y -60.5, |x|,|z| < 55.3). The collision step keeps area 10 people on the roof (`sub_821E5910`), over a broken panel it drops them. No climb history needed: shove-off (1640/1641), break-through (1674, panel flags 0x82E2BE7C bits 0x2 / 0x8) and climbing down (1672/1681) key off the area, position, motion and the flags. No pins on the roof (`sub_8218DF58`: area 0 only; FCA any area but 10).
- **Built: HELL IN A CELL: START ON THE ROOF** (each cell submenu, switch mod `hiac_roof_start`; online a PORT RULES option on the cell rules): from the bell for 1.5 s everyone is held at a corner spot (±30, ±30, off the middle panels) - on the roof from the match's first frame. CPUs fight up there; with no pins they can go on long (a 4-CPU fatal-4-way stayed up 4 min) - the game's own ways down (shove-off, break-through, climbing down) end it; no safety net (setting the panels' break flags alone left the roof model whole: an invisible hole). CPUs left alone up there climb down (below). Tested 1v1 (P1 idle: thrown off after ~1 min), 2v2 and fatal-4-way (down by ~2 min), online 1v1 (same on both).

**CPUs alone on the roof climb down** (any cell match): a CPU (match slot controller -8 = 1 and controller port +1152 >= 4; humans never) alone on the roof (area +444 10, no other wrestler 0-5 up there) for 25 s of match frames takes the game's own climb-down - the action button pushed towards an edge: from its free state (post-hook of `sub_82292D50`, char = *(state+280)) the octant +2212 is set towards the farthest-out side (0 -z, 2 -x, 4 +z, 6 +x; > 20 out), the game's edge check `sub_821BE8F8` asked, then `sub_82397228(char, 1672)` (as the action dispatcher `sub_8230A760` does). Only match state decides (frames, places, slots): the same on both machines online. A CPU alone up there often comes down by itself within seconds; the stuck cases were fights up there. Test aids: `SVR2011_TEST_ROOF_DOWN=0` off, `SVR2011_TEST_ROOF_DOWN_SECS=<s>`, `SVR2011_TEST_ROOF_DOWN_LOG=1`, `SVR2011_TEST_ROOF_SKIP=<person>` (starts in the ring). Tested 1v1 (CPU alone, wait 1 s): climbed down, landed by the ring, the match went on; an idle human alone up there 2+ min was left alone.

- Test aids: `SVR2011_TEST_CELL=1` (each second: the first two people's position, +441, +444, motion, +516), `SVR2011_TEST_CELL_ROOF=<y>` (put them at that height at frame 180), `SVR2011_TEST_CELL_START=<y tenths>` (the start table).

## Gauntlet Eliminator (done)

**Menu:** HANDICAP -> GAUNTLET ELIMINATOR and G. ELIMINATOR: EXTREME RULES (after SLOBBER KNOCKER). Switch mod `gauntlet_eliminator`.

**How (`gauntlet_eliminator.cpp`, set-up in `match_types.cpp`):** the gauntlet rule 0x52 for six (its record's people count is a big-endian u16: 0x0600 crashed the set-up), each on his own team. Player 1 and the first opponent are picked on the 1 on 1 select screen; the four entrants are random (kind 3, waiting).
- Entries: at 1:00, 2:00, 3:00, 4:00 the next waiter's state goes 0 (as the judge brings one in) and the gauntlet's entry task walks him down; sooner when only one is left in the ring. Setting only the entry time (info +40) did nothing for waiters of other teams.
- Eliminations: before the falls judge, a fall that doesn't decide the match puts the loser out (state 4: he leaves) and takes the fall back. The last fall is the judge's: it ends the match with the pinner as the winner.
- The AI's opponent-pair update (`sub_8280CFD0`) read past NULL when one was alone in the ring while the next entrant walked down: its own opponent pick found nobody. In this match the update is skipped while no opponent is at ringside (|x|, |z| < 58).
- EXTREME RULES: 6-man's weapons (chairs, hand weapons; no +56) and DQ off (live +4 1).
- HUD: "N LEFT    NEXT ENTRANT m:ss".
- Tested: CPU vs CPU, 330 s with a forced fall every 35 s: four eliminations, the entrants in on time, the judge ended the match (winner 5); the EXTREME RULES one 150 s. Test aids `SVR2011_TEST_MODE=gauntlet_eliminator` / `gauntlet_eliminator_er`, `SVR2011_TEST_GE_BEAT=<s>`, `SVR2011_TEST_GE_LOG=1`.

## Gauntlet Turmoil (not run in the game yet)

Based on Chanakya's match tools (the rule; built on the port's own Gauntlet Eliminator).

**Menu:** HANDICAP -> GAUNTLET TURMOIL, after G. ELIMINATOR: EXTREME RULES. Switch mod `gauntlet_turmoil`.

**How:** the Gauntlet Eliminator without its timer. The waiting entrants' times (info +40) are held at 0x7000; when one is left in the ring - or nobody, two beaten at once - the next comes in 3 s later. Eliminations, the last fall and the HUD ("N LEFT") are the Eliminator's. Test aids: `SVR2011_TEST_MODE=gauntlet_turmoil`, and the Eliminator's `SVR2011_TEST_GE_BEAT` / `SVR2011_TEST_GE_LOG`.

## The menus' limits (read from the code, 24 Dec 2026)

- A row that opens a list: `sub_82BAA050` takes the first group whose first row has depth (+0x16) one more than the row's and hangs from its node (+0x38). Two lists under one node at one depth: only the first ever opens.
- No limit on the number of groups there: `sub_82BAA378` sizes the index by the highest group. (A limit of about 0x60 was reported from outside; not found in these functions.)
- `match_types.cpp` `CheckMenu` logs the highest group and node each time the table is read, and warns of lists that never open, nodes out of order and lists of more than 14 rows. With every switch on: highest group 3D, node 139; ONE ON ONE had 15 rows (MATCH CREATOR was the one out of sight) until MORE MATCHES.

## Steel Cage / Inferno: Weapons Inside (done)

**Menu:** each STEEL CAGE row (0x3C-0x3F) and INFERNO MATCH (0x51) becomes a submenu: the match, then WEAPONS INSIDE. Switch mods `cage_weapons`, `inferno_weapons`. Same machinery as HELL IN A CELL: TABLES & LADDERS (`kStructures` in `match_types.cpp`).
- Weapons in the ring (`kPlacedRing`): three chairs and the hand weapons every match loads (102, 72, 28). Not tables or ladders: with the Extreme Rules option (+56, which loads those models) the cage crashed at its start (`sub_824186E8` with no event data, as 6-man did). No DQ (live +4 1).
- Tested: CPU vs CPU, 120 s each. Weapons placed in the ring, inside the ropes (the Inferno's fire stays outside them), no crash.
- Test aids: `SVR2011_TEST_MODE=cage_weapons` / `inferno_weapons`.

## Three Stages of Hell: sets of stages (done)

**Menu:** THREE STAGES OF HELL (EXTREME RULES submenus, and 6-MAN / HANDICAP) is a submenu of sets:
- NORMAL / FCA / LMS (as before), NORMAL / BLOOD / FINISHER, NORMAL / LMS / SUBMISSION - every mode;
- CELL: BLOOD / LMS / SUB - one on one, two on two, triple threat, fatal-4-way, played as that mode's Hell in a Cell (0x31-0x34: the cell stands from the bell).
- TABLE / LADDER / TABLE and TABLE / TLC / LADDER - one on one, two on two, triple threat, fatal-4-way, played as that mode's TLC match (0x48-0x4B: tables, ladders and the prize from the bell). Switch mod `three_stages_tables_ladders` (inside the Three Stages submenu); online PORT RULES options on the TLC rules.
Under the `three_stages_of_hell` switch mod.

**The prize hangs again** (sets 3 and 5): a fall for the prize is the climb controller's lost code 6 (`sub_8223D7E8` / `sub_8223C170`; `SetLost` = `sub_82243660(char, reason, by)`). The climber keeps it as his held weapon (char +1828 = prize +1152) and stays in the prize-held pose 28113, which only ends with the match. For a prize fall that doesn't end the match - or a prize taken in a table stage, which doesn't count - `three_stages.cpp` takes the fall back (again for 1.5 s, the controller may give it again), then:
- the climber lets go (+1828 = -1) and falls off his ladder the game's own way when a ladder goes over (`sub_82289118`): the ladder object (table 0x82DE0220, type +80 11) he is on gets +44 -1, +96 0, then `sub_82396E80(char, 28159, 6, 0, 0.0)` (28160 / 28364 are the other falls; r5 6 = the ladder motion class, char +216);
- the prize manager (pointer at 0x82E3BC30; +52 the prize, +112 pull count) re-hangs it: `sub_8223BA48(manager)` (vtable +16), the game's own at a match (re)start - the prize back at its hang spot, its state block from its template, the hooks / rope re-placed.
- Motions: 28110 hanging from the prize (pulls; a pull wins at the 4th 10 %, 5th 30 %, then always), 28113-28115 the prize pulled down / held, 1641-1643 the other grab; 20500 standing idle. A ladder +212 15010 = standing.
- Tested: set 5 from its ladder fall (CPU vs idle P1) - the prize fall counted, the climber fell off, the prize hung again, fall 3 (TABLE) went on.

**How (`three_stages.cpp` kSets / ApplyStage):** each stage starts from the match's own rules (saved at its first update) and sets only what wins a fall: +1 pinfall, +7 give up, +17 falls count anywhere, +18 table, +19 ladder, +24 TLC, +26 last man standing, +40 first blood. What loads at the bell (a cell, a cage, the prize, table / ladder models) can't change mid-match, so a set needing one is played in that rule from the start.
- Count-outs are off in every stage: a count-out ends the match outside the falls judge (a normal fall 1 ended so).
- Fall 1's rules are applied when the match itself starts (`InMatch`), not on the clock left over from the title's demo match.
- FIRST BLOOD is the game's own rule (+40); with CPUs it is slow - in the game's own First Blood match (0x29) nobody bled in 4 minutes either.
- FINISHERS (the port's): a pin or submission counts only within 10 s after a finisher or signature move's cinematic (the world held: `frame_rate.cpp`'s paused round calls `ThreeStagesCinematic`); any other fall is taken back. It does NOT check who did the move: during the cinematic both people play the same paired motion and point at each other (+96), and no attacker / defender field showed in their first 0x3000 bytes.
- Test aids: `SVR2011_TEST_3S_SET=<0-4>` (with `SVR2011_TEST_MODE=three_stages`, and `SVR2011_TEST_RULE` the set's match), `SVR2011_TEST_3S_STAGE=<0-2>` (start at that stage), `SVR2011_TEST_PAUSE_LOG=1` (the world held), `SVR2011_TEST_CHAR_DUMP=<file>` (the first two people every 6 updates).

## Three Stages of Hell: pick the falls (not run in the game yet)

Based on Chanakya's match tools (the choice of falls); offline only.

**Menu:** the last rows of each THREE STAGES OF HELL list: PICK THE FALLS (the mode's normal ring), and in one on one, two on two, triple threat and fatal-4-way PICK THE FALLS: TLC (0x48-0x4B) and PICK THE FALLS: CELL (0x31-0x34) - sets 6-8. Switch mod `three_stages_pick`. With the cursor on such a row a panel at the top shows the three falls: X the next fall, LB / RB (or a click / tap on the arrows) its rule; A plays. The buttons are kept from the game meanwhile. Kept in the setting `three_stages_falls`.
- Falls: NORMAL, FALLS COUNT ANYWHERE, LAST MAN STANDING, NO DISQUALIFICATION, FINISHERS, SUBMISSION, RANDOM; TLC adds TABLE, TLC, LADDER; the cell has NORMAL, LAST MAN STANDING, FINISHERS, SUBMISSION, RANDOM. No FIRST BLOOD (see the sets above). RANDOM is drawn as the match is set up, not one of the other falls while there is another; a REMATCH keeps it.
- In the TLC match a NORMAL fall is a pin or give up (its own rule is the prize), and every fall keeps TLC's own byte (+24), as the TABLE and LADDER ones do.
- To check in the game: the panel's place; LAST MAN STANDING as fall 1 or 2 (it ends from its own count, not the falls judge); a pin or a LAST MAN STANDING count in the TLC match with +24 on.
- Test aids: `SVR2011_TEST_3S_SET=<6-8>` and `SVR2011_TEST_3S_FALLS=<9 numbers>`, as the setting ("0,1,2;7,0,9;0,6,2": the `Kind` numbers in `three_stages.cpp`, 11 RANDOM).

## Defeat the Clock, and MORE MATCHES (not run in the game yet)

Based on Chanakya's match tools (the rule, the times, the best time); offline only.

**Menu:** ONE ON ONE's last row, MATCH CREATOR, becomes MORE MATCHES: I QUIT (below), DEFEAT THE CLOCK, FALLS COUNT ANYWHERE (moved: as a 15th row it pushed MATCH CREATOR out of sight), MATCH CREATOR. Further one on one matches go in `kMoreRows`; with none of them switched on the list is as before. Switch mod `defeat_clock`. The row's panel (`menu_panel.h`): LB / RB the time - YOUR BEST TIME (5:00 until there is one), 2, 3, 4, 5, 7, 10 or 15 minutes.

**How (`defeat_clock.cpp`):** a normal one on one (rule 0x00). The time is the match's frame count (0x82E3CD0C / 60), so a pause stops it and a REMATCH starts it over. At 0:00 player 1's lost byte (+447) is set, beaten by the opponent (+448): the game's own end follows. A win in time shows its time; faster than the best (`defeat_clock_best`), it is the new one. The last 30 s are red.
- To check in the game: MATCH CREATOR opens from the submenu and B comes back; the clock's start against the bell; time running out while someone is pinned or held.
- Test aids: `SVR2011_TEST_MODE=defeat_clock`, `SVR2011_TEST_CLOCK=<seconds>`.

## I Quit (not run in the game yet)

Based on Chanakya's match tools (the question, its numbers and motions, what makes the asker the winner); one on one, offline only.

**Menu:** ONE ON ONE -> MORE MATCHES -> I QUIT. Switch mod `i_quit`.

**How (`iquit.cpp`):** the game's SUBMISSION match (rule 0x43) with rope breaks (+3), count-out (+5), +10 and disqualification (+27) off in the live rules. Its own submission holds still win.
- Asking: by an opponent who is down (motion 430-448) within 45 units, both in the ring: a player with the pin button (B, on any controller; the game doesn't get it, so no pin), a CPU after 2.5 s. Against a CPU, against a player, and CPU against CPU.
- Meanwhile the one who is down is kept in the lying motion, the referee beside them (place +288 and its copies +0xF90, +0xFD0) in motion 203, the asker in 20500. A bar shows the pressure: a player holds out by mashing the face buttons, a CPU gives in more readily each time. Full: lost byte 1, by the asker, with the two set as each other's partner (+96) and target (+2224). 6 s: NO, and no question for 12 s.
- It stops at once when the match is over, either of the two is beaten or out of the ring, the asker goes down, or somebody comes into the match.
- Time and the CPU's answer come from the match's frame count, and the buttons are taken after the match recording has them: a replay goes the same way.
- To check in the game: the referee's place and motion, how the three go on after a NO and after a stop, the rule's name on the VS screen (SUBMISSION).
- Test aids: `SVR2011_TEST_MODE=iquit`, `SVR2011_TEST_IQUIT_ASK=1` (a CPU asks at once, from any distance).

## King of the Ring (not run in the game yet)

Based on Chanakya's match tools (the tournament and its bracket); offline only.

**Menu:** ONE ON ONE -> MORE MATCHES -> KING OF THE RING. Switch mod `king_of_the_ring`. The row's panel: 4, 8 or 16 superstars; with a tournament going on, its next match, or START A NEW ONE.

**How (`king_of_the_ring.cpp`):** each round is a normal one on one (rule 0x00) from the row, with MYSTERY OPPONENT's way of filling in the COM panel and slot 1 (`mystery_opponent.cpp`, `MysteryGiven`), without its secrecy.
- The player picks their superstar each round, and whoever they pick has their place: a Created Superstar's data is made by the select screen, so it can't be filled in. If that superstar is elsewhere in the bracket, the two change places.
- The opponent's name covers the COM panel and their half of the versus screen; the bracket covers the loading screen.
- Read from the lost bytes (+447), one result per set-up (a REMATCH doesn't count again): a win draws the other matches and goes on, a loss draws the rest. Both beaten: no winner, the match is played again; leaving the match as well.
- Kept in `king_of_the_ring_state` (ids, a round between semicolons). Superstars no longer installed are replaced.
- To check in the game: back out of the COM panel and pick someone else; a Created Superstar; a title at stake; the loading screen's end with entrances off; no winner by a double count-out.
- Test aids: `SVR2011_TEST_MODE=king`, `SVR2011_TEST_KING=<4, 8 or 16>`.

## Random superstar, THEME ON ENTRY, CROWD BUILDS UP (not run in the game yet)

Based on Chanakya's match tools; offline only.
- **Random superstar (`random_pick.cpp`, setting `random_superstar_button`, on):** BACK at character select opens the "M" tile's list with one random superstar in it. A takes them, BACK draws another, B goes back. Needs `managers_tile`. To check: BACK does nothing else on that screen; the hint's place.
- **THEME ON ENTRY (`match_sounds.cpp`, `match_entry_theme`, OPTIONS -> GAME, off):** 5, 10 or 15 s of the theme for whoever comes into a running match, once a match. A theme of the game's own through its music manager (`sub_825F1718`, `sub_8261F040`, stopped by `sub_8261F838`), a mod's as a host sound. Not at a tag, and not when the game posts a `Play_MUS_` event for them within half a second.
- **CROWD BUILDS UP (`match_crowd`, OPTIONS -> GAME, off):** the game's own cheers on the crowd's sound object (0xBC3), 22 s down to 6 s apart: from 0.12 to 0.6 in eight minutes, a near fall adds 0.22.

## Team and handicap matches (not run in the game yet)

Based on Chanakya's match tools (which teams on which match, which option bytes, and which combinations fail); offline only.

**Menu:** MATCH CREATOR becomes MORE MATCHES in the lists (`kTeamRows` in `team_matches.h`; switch mod `team_matches`, off: the lists are as before). The first 21 rows, more below:
- FATAL-4-WAY: 5-WAY, 5-WAY LADDER, 5-WAY CELL;
- 6-MAN: 2 VS 2 VS 2, the same with CELL and LADDER, 3 VS 3 CELL, 3 VS 3 LADDER;
- HANDICAP: 1 ON 2 and 1 ON 3 with TABLE, LADDER, TLC, CELL; 1 ON 4, 1 ON 4 LADDER / CELL; 2 ON 3 LADDER / CELL.

**How (`ShapeTeams`):** the played rule's record gets its number of people (+0; option +34) and each slot's place, team and kind, and goes back at the next set-up (`RestoreRule`). Tag matches (0x08, 0x13) become tornado: option +14 and +58 0, +36 1. 5-WAY takes the option rules of the fatal-4-way (0x0E, +1..+32) but for +11 and +31, the select screen's CONTROL PARTNER (YES there leaves the select screen without a cursor). Five people in the 6-person Ladder (0x4C) or cell (0x35): the select fields (+20, +24, +36, +44, +52, +64) of 0x13, the game's five-person tag.
- The author's runs: 2 VS 2 VS 2 and its CELL, 3 VS 3 CELL and LADDER, 1 ON 2 TABLE and LADDER, 1 ON 4 and its LADDER and CELL, 2 ON 3 LADDER, 5-WAY. The others follow the same pattern and nobody has run them. None have run in the port's own version.
- **A row is offered only once it has run to its end in the game** (`proven` in `kTeamRows`, false for all now); `SVR2011_TEST_TEAM_ROWS=1` shows them all.
- To check in the game: partners not hitting each other in the ones made from triple threat and fatal-4-way (option +35, free for all, stays on), who wins a CELL or TLC match for a team, the 5-person select screens on 0x4C / 0x35.
- Test aid: `SVR2011_TEST_MODE=team` with `SVR2011_TEST_TEAM=<0-95>` (the row of `kTeamRows`), or a list `53,25,69`: one row after the other, a match each time the menus set one up. `SVR2011_TEST_MODE_ONCE=1`: only the first match. `SVR2011_TEST_TEAM_ROWS=1`: every row in the menus, and the blows that hurt a partner in the log ("team rows: ...").

### Every size and every kind (28 December 2026)

At most six people. **G** the game's own row, **21** one of the first 21 team rows, **N** new (28 December; written, not run), **-** not made (why: below).

| people | normal | table | ladder | TLC | cell | cage | chamber | extreme rules | no DQ | submission | last man | inferno |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 v 1 | G | G | G | G | G | G | N | G | - | G | G | G |
| 2 v 2 | G | G | G | G | G | G | N | G | - | N | N | - |
| 3-way | G | G | G | G | G | G | N | G | - | N | N | N |
| 4-way | G | G | G | G | G | G | N | G | - | N | N | N |
| 5-way | 21 | N | 21 | N | 21 | N | N | - | N | N | - | - |
| 6-way | N | N | G | N | G | N | G | - | N | N | - | - |
| 3 v 3 | G | N | 21 | N | 21 | N | G | - | N | N | - | - |
| 2 v 2 v 2 | 21 | N | 21 | N | 21 | N | N | - | N | N | - | - |
| 1 v 2 | G | 21 | 21 | 21 | 21 | N | N | N | - | N | N | - |
| 1 v 3 | G | 21 | 21 | 21 | 21 | N | N | N | - | N | N | - |
| 1 v 4 | 21 | N | 21 | N | 21 | N | N | - | N | N | - | - |
| 2 v 3 | G | N | 21 | N | 21 | N | N | - | N | N | - | - |
| 1 v 5 | N | N | N | N | N | N | N | - | N | N | - | - |
| 2 v 4 | N | N | N | N | N | N | N | - | N | N | - | - |

- LAST MAN for five and six: not made, it never ended with six in Three Stages of Hell. INFERNO in teams: tag matches crashed with its ring in MATCH CREATOR. EXTREME RULES for five and six: the match's weapon models (option +56) crashed with six people in October (`sub_824186E8`); NO DQ stands in, without the weapons. Fewer people have EXTREME RULES and need no NO DQ.
- **TABLE and TLC for five and six are the risky ones**: these matches hold four, and six people froze or crashed the author's version within 80 s. That was without the port's bigger heaps, so they are written and must be played before anybody gets them.
- **CAGE for five and six** is a risk too: the author counts it among the matches that handle four, but never tried it. The author also found that six people on a four-person match made the select screen wait for picks without a place; these rows borrow the select screen of a match with as many people (not tried).

**How:** `team_matches.h` makes the rows from two lists, the teams (`kTeamShapes`) and the kinds (`kTeamKinds`). A row plays the game's own rule of that kind for as many people, or the four-person one; the submission, last man and inferno options are those of the one on one matches 0x43, 0x3B, 0x51. The first 21 keep their numbers.
- **Start places** (`sub_822AD738`): five and six people in 0x08, 0x13, 0x3F, 0x47, 0x4B start on the battle royal's six places; the referee keeps his own.
- **Chamber**: `sub_828BB4C8` deals six entry numbers. The empty slots get the last ones, so nobody waits for a pod of a missing person, and `sub_822D4D70` stops after the last pod with somebody in it. With teams the first two are opponents. The game's team chamber ends when one team is out (live +11 or +36); with three teams both are off for the judge until one team is left.
- **Menus**: in MORE MATCHES each team shape with more than one row is a list of its own (at most 9 rows, a list shows 14).

**Test rows** (`SVR2011_TEST_MODE=team`, `SVR2011_TEST_TEAM=<row>`), each to its end; what each proves:

| row | match | proves |
|---|---|---|
| 53 | 2 v 2 v 2 CHAMBER | three teams: goes on after the first team is out, the starters are opponents, ends with one team |
| 25 | 3-WAY CHAMBER | fewer than six: one pod opens, the others stay shut, it ends |
| 69 | 1 ON 4 CHAMBER | five people, uneven teams, the 5-person select screen on the chamber |
| 47 | 3 VS 3 CAGE | six in the cage, the start places, who wins by getting out |
| 91 | 2 ON 4 CELL | uneven six in the cell, partners not hitting each other |
| 45 | 3 VS 3 TABLE | six with tables: does it freeze |
| 46 | 3 VS 3 TLC | six with everything: does it freeze (the biggest of all) |
| 44 | 6-WAY SUBMISSION | six for themselves on the tag rule, the start places, the submission options |
| 65 | 1 ON 3 LAST MAN | the last man options with teams, that it ends |
| 32 | 4-WAY INFERNO | four with the fire |
| 58 | 1 ON 2 EXTREME RULES | teams on the extreme rules match |

And once through the menus with `SVR2011_TEST_TEAM_ROWS=1`: 6-MAN -> MORE MATCHES -> 3 VS 3 -> CAGE, B back up to PLAY, no "match types: menu" warning in the log. If 45 or 46 fails, the table and TLC rows for five and six go (33, 34, 40, 41, 45, 46, 50, 51, 66, 67, 72, 73, 79, 81, 88, 90).

## Online Player Match: match types (2026-10-09)

**The online CREATE SESSION -> MATCH TYPE screen** (native code; its data static in the image):
- Categories at 0x82028D10: {label 4E2C.., list, count}; each list holds online type ids (1-0x1A).
- Online types at 0x82028A60: {id, list, count}, a list of {rule, 0, 0} (12 bytes) per people count. 1v1: type 1 NORMAL 0x00; 2 LADDER 0x48, 0x37; 3 EXTREME RULES 0x51, 0x2B, 0x36, 0x3B, 0x43, 0x44, 0x4D; 4 CAGE 0x31, 0x3C, 0x40; 5 BACKSTAGE 0x1B-0x21. 3-man ER is type 0xB (0x46, 0x2F, 0x4F).
- Names: rule record +60 through the string lookup (`sub_82520270`).
- Not used by it: the people lists at 0x8201C488 (`sub_82470818`) and the Match Creator families.
- The session carries the rule (property 0x1000000C), so a joiner plays it as any rule.
- **Men or women (30 Dec 2026):** the lobby's wrestler list has a filter of its own, `sub_824C42C0`, called from the list's making `sub_824C48C0` - not `sub_82734560`, where the port's mixed-gender hook sits, so that option has no effect online. The session's setting is +96 of its settings: 0 men, 1 women, anything else the rule record's own class (+64 / +65). CREATE SESSION > MATCH RULES > GENDER (`sub_825232A0`, texts 20033 / 20034 / 20035) steps between 0 and 1 only. Byte 62 of the rule's 64-byte entry (table at `*(0x82EDE954)` + 11900) holds the default in its low 7 bits and 0x80 = the row is locked; 2 stands there for one rule, 07 MIXED TAG, locked. Seen on the screen and played with two divas (test row WOM): 3600 clocks the same on both sides.

**FIRST BLOOD online (done):** types 3 and 0xB get 0x29 / 0x2A before EXTREME RULES MATCH (lists copied to port memory; the image's records made writable for the two words). Switch mod `online_first_blood`. Tested: listed, picked, session created, lobby "FIRST BLOOD".

**The port's own types:** not as pseudo rules (no free rule ids: 0x53-0x62 are story/special, and the online flow reads the record's people/slots throughout). Design B: a game-styled PORT RULES row on CREATE SESSION (LB/RB, touch, mouse), session property 0x1000F001 = mode << 16 | set (p2p.h `SetPortRules` / `PortRules`, online-207), the same panel read-only in the lobbies; applied before setup on both sides.
- Research aid: `SVR2011_TEST_ONLINE_TRACE=1` (family lookups, list getters, rule-record getter, with callers).
- **Done (online_rules.cpp).** Choices by rule: normal 1v1/tag/3-man/4-man, 6-man, handicap: NONE, WEAPONS EVERYWHERE (played as the Extreme Rules rule 0x4D-0x50 where there is one), Three Stages sets 0-2; Extreme Rules 0x4D-0x50: WEAPONS EVERYWHERE; Hell in a Cell 0x31-0x34: TABLES & LADDERS, the cell Three Stages set; cage/inferno 0x3C-0x3F, 0x51: WEAPONS INSIDE. Hidden in Ranked (`P2PRanked()`).
- CREATE SESSION is the class with vtable 0x82023D50: made by `sub_824EAD88`, freed by `sub_824EBB78` when the session is created; `sub_824EBFF0` runs each frame of its life, `sub_824EAAF8` twice a frame while it is on top (once while the MATCH TYPE list covers it).
- The picked match: the screen reads its name through the rule-name helper `sub_824CCB38` (rule in r3) from 0x824EB3B8, as it is made and when the MATCH TYPE list returns. Not it: the session-info property-6 read `sub_824FDC78` (search results only), and 0x1000000C (not set before CONTINUE).
- The MATCH TYPE list sets up matches (`sub_827374A0`) as it is browsed: the rules are applied only while no CREATE SESSION exists.
- Tested (2026-10-09): host cycles on normal and HIAC; LAN host + joiner: the joiner gets 00010000 before joining, both set up rule 00 as 0x4D, the lobby panel on both. The match itself not watched yet.

## Live rule bytes (corrected 2026-10-12, B11)

The live rules are the first 64 bytes of the match struct at 0x82E3DE00 (built by `sub_828C48E8`, which masks every byte with 0x7F at its end: live bytes never hold the 0x80 lock bit).
- **+27 DISQUALIFICATION** (0 off). The referee's DQ count (`sub_822473B0`, `sub_82246BF0`) runs only when it is non-zero. Writing the record's locked value 0x80 after the mask left DQ on, and the pause menu's MATCH RULES row showed "Press Start Button" (its ON/OFF string table indexed past its end).
- **+4 RING OUT: no exiting** (1), **+5 count-out** (0 off, else the count). Not DQ, as older notes here said.
- **+7 GIVE UP** (0 off, 1 counts; MATCH CREATOR's +25). `sub_821F24A8` ("does he give up") says no without it; `sub_822461E8`, the AI (`sub_8280A9C0` ...) and the pause menu's MATCH RULES (`sub_82433718`) read it too. Seen 1 in the logs of rules 00, 03, 43 and 52, 0 in SPECIAL REFEREE ONE ON ONE (53): with a player as the referee the port sets it to 1 (`special_referee.cpp`, 28 Dec, not played yet).
- **+3 rope breaks**, +37 elimination, +1 pin / give up, +8 time limit, +2 K.O.
- MATCH CREATOR rows (saved record): +15 DQ -> live +27, +16 rope breaks -> +3, +17 ring out / count-out -> +4/+5.
- The rule record (100 bytes) +8: 2 where everyone is legal (triple threat, fatal-4-way, tornado 0x0F, 2 on 2 Extreme Rules 0x4E), 0 in tag rules - and 0 in the tornado 6-man 0x0B too: tag against tornado is in the option record (0x08 vs 0x0B, 0x03 vs 0x09: +13 0 -> 0x80, +29 0 -> 1, +37 0 -> 0x81). B11's +8 alone left 6-MAN WEAPONS EVERYWHERE a tag match (2.1.5 report).
- 6-MAN WEAPONS EVERYWHERE now (26 Oct): a free-for-all - rule 0x08 shaped like the 6-man battle royal 0x23 (ShapeRule, as the 6-man backstage rows; restored after), DQ off, count-outs off, out of the ring allowed; floor weapons on the camera side at z 45 (at z 54-55 they lay against the barrier, and a wrestler picking one up froze, B11). Proof: runs/proof_six_we (trail before/after: the four partners stood on the apron, 7010/7011; now all six in the ring).

## SPECIAL REFEREE as built (December 2026)

- **Menu**: the cut CHAMPIONSHIP SCRAMBLE record of PLAY (label 0xA038, group 2, node 0x10) carries the section; its rows are a new group at the table's end (`kSgrModes`, match_types.cpp). Sizes not proven yet show only with `SVR2011_TEST_SGR_ALL=1`.
- **Rules**: one on one is the game's own 0x53. Other sizes play their usual rule with one more person, kind 1. Every referee skips the normal one: `sub_828BAD18` leaves him out whenever a filled slot has kind 1.
- **Six people at most.** `sub_827374A0` (the set-up) has 6 records; TAG TEAM's rule keeps 2 manager places (+79), so with a referee it wrote past them and never ended: +79 is 0 there. The in-match person records (`sub_8224CAB8`) are 6 too, while a run-in takes the first free place of 9 (`sub_822F6018`, up to two at once). The game lets allies run in (`sub_82241978` -> `sub_822422A0`) only while the option record's people count (+34) plus the scenes' people is 4 or less: the referee must be counted there. Story scenes add people too, so a SPECIAL REFEREE match has none (`ExtraUniverseScenesOff`).
- **Select screens** by the rule's +52: 6 TRIPLE THREAT (panel 0 middle, 1 left, 2 right), 9 FATAL-4-WAY, 4 CHAMPIONSHIP SCRAMBLE, 11 the 2 on 3. `sub_82451EF8` puts player 1 on panel 0. Whoever's controller is on the referee's panel referees (28 Dec: the YOU REFEREE rows, which only started player 1 there, are gone; in the user's game player 1 refereed from the plain ONE ON ONE and TAG TEAM rows).
- **A player referee counts with A**, one number a press.
- **A player referee's calls (28 Dec, `special_referee.cpp`; read from the code, not played yet).** Five seconds each, match frames, still while a pin or count-out is counted; in the order of the button A:
  - a tap (`sub_822127E8`): A ends the match, not pressing lets it go on;
  - a foul (`sub_82212410`, unforced; with a player referee the game drops it): A disqualifies, the game's own forced foul. A blow at the referee (`sub_8221E398`) the same; the game's own disqualification at 5 in a row or 10 in all stays. The nearest offender is meant. Nothing without the DISQUALIFICATION rule (+27);
  - somebody near him in the ring who isn't in the match now: A sends a partner to his corner's apron (7012), a manager or a run-in out of the ring (move 5 / 717) and away (+1520 / +1521).
  - Y in a submission hold: a tap that never came (`sub_82218368`: may give up 1, what is left 0).
