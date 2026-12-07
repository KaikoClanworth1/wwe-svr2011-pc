# Extra Universe Mode - adding to it

A short guide for the next contributor: where each part lives, how to add a page, a row, a brand rule or a booked
match, the files it reads and writes, and how to test. The full record of how each part was found and checked is
`EXTRA_UNIVERSE.md` (its section numbers are quoted here as §n); the stock Universe's own structures are in
`UNIVERSE.md`.

Everything is behind the option `extra_universe` (off: the stock WWE Universe). Keep it that way: every hook first
checks `ExtraUniverseOption()` / `REXCVAR_GET(extra_universe)`.

## 1. Where things live

| File | What is in it |
| --- | --- |
| `src/universe_edit.cpp` / `.h` | The hub's CREATE and EDIT UNIVERSE rows and every page of ours: input (one `UniverseEditTick` a frame), the rows each page shows, and the drawing - copies of the game's own sprites (§30, §48). MY WWE's BRAND page tiles (§49 6c). |
| `src/extra_universe.cpp` / `.h` | The engine: the week plan and custom shows (§1-7), titles and belts, rankings, rivalries, tournaments, divisions, match counts and added matches (§30-32), pay-per-view brands (§37), reset (§45), brands and the third brand / custom brands (§46, §49), Survivor Series 3-on-3 (§47), cutscenes off (§43). All the side files. |
| `src/universe_watch.cpp` / `.h` | WATCH: Y on the VS screen - every person CPU (§44). |
| `src/universe_log.cpp` | The `SVR2011_TEST_UNIVERSE_LOG` logger: cards, days, places, pairs, as they change. |
| `src/universe_mods.cpp`, `src/superstar_mods.cpp` (its Universe hooks) | Superstar mods in Universe: their places, pairs and teams. |

The engine's public entry points are all declared in `extra_universe.h`, grouped by feature, each with a comment.

## 2. The hub's pages (`universe_edit.cpp`)

**State.** `g_active` (a page of ours has the pad), `g_menu` (0 CREATE, 1 EDIT UNIVERSE), `g_row` (the row of that
heading), `g_page` (the page open, -1 none), plus each page's own globals (`g_page_row`, `g_show`, `g_belts`, ...).

**The pages** (`g_page`): 0 EDIT SCHEDULE; 1 EDIT SHOWS' list; 10 a show (EDIT SHOW, the draft look §48.1; the
pay-per-view keeps the form look), 11 delete it?, 12 save it?; 2 EDIT CHAMPIONSHIPS (the draft look), 13 save it?,
20 DIVISIONS, 21 RANKINGS; 3 EDIT CUTSCENES; 4 / 5 / 6 RESET UNIVERSE; 30 CREATE TOURNAMENT, 31 TOURNAMENTS, 32 cancel
it?; 40 CREATE BELT; 50 CREATE RIVALRY, 51 RIVALRIES, 52 end it?; 60 a division, 61 its members, 62 divisions, 63
remove it?; 70 a brand's members, 71 ADD SUPERSTAR, 72 move the partner?, 73 BRANDS' cards, 74 save them?, 75
release a brand?

**One frame of `UniverseEditTick`, in order:**
1. the hub found (its layout), our copies released (`Release`), the engine's per-frame work (`ExtraUniverseFillMatches`);
2. MY WWE's BRAND page (§49 6c), the button bar's hint;
3. input: `pressed` / `act` from the pad; one `else if (g_page == N)` block a page - the keys and what they write;
4. the left menu's rows (CREATE / EDIT UNIVERSE);
5. the right panel: `rows` / `help` / `bar_row` built for the page (`prow` - which row's page - then `g_page`), the
   help split for the bar and the foot line (§48 C), then drawn - as a list, a form, a question, or a draft page.

**Adding a page**
1. Pick an unused `g_page` number; open it from a row (the `pressed & X_INPUT_GAMEPAD_A` block of the left menu) or
   from another page.
2. Add its key block (`} else if (g_page == N) {`): move a row with `act` (repeats while held), change a value with
   `pressed`; leave with `g_page = -1` (or back to its list), always `g_wait_release = true`.
3. Add its rows in the panel's builder (`} else if (prow == R && g_page == N) {`): `rows.push_back({label, value})`,
   `help` (actions as `"A: ..."` go to the bar, the rest to the foot line), `bar_row` (the cursor's row),
   `list_head` / `numbered(...)` for a list.
4. Pick its look: a **list** draws by itself; a **form** - add the page to `form_page`; a **question** (A / B) -
   add it to `question_page` and give rows `"A: ..."` / `"B: ..."`; a **draft page** (free layout, pictures) - see
   the `draft_page` branch (`draft_show`, `draft_belts`, `draft_brands`) and copy its helpers.
5. A setting: write it through an `ExtraUniverseSet...` of the engine when the page is left (or SAVE CHANGES on the
   draft pages - B with a change asks "Would you like to save these settings?", §48.1).

**Drawing helpers** (all copies of the game's own sprites, so the look is the game's): `Begin` / `Add` / `AddText` /
`End` on a `Copy` (a group drawn from a longer copy of ours - declared together, with comments); `PoolText(i, text)`
(guest strings, one slot each); in the draft branch `box`, `text`, `picture` (a picture of the game's by bank and
name - `ExtraUniversePicture`), `draw_picture`. The texture banks: §49 step 0 (`root + 152` belts, `+ 228` the hub's,
`+ 232` MY WWE's).

**Adding a row to an existing form:** add it to the page's `rows` in the builder and to its key block (a field number
or a row index); if the page has a fixed row count (`fields`, a `std::min(..., N)`), raise it. The EDIT SHOW page's
fields are listed in its key block's comment.

## 3. Brands (`extra_universe.cpp` §46, §49)

- A superstar's brand is the roster's byte +17: 0 RAW, 1 SMACKDOWN, 2 ECW (the third brand - the game books nobody
  with it), 4 LEGENDS, 5 WCW, 6 the free agents. `ExtraUniverseSetBrand` writes it; `ExtraUniverseBrandByte` reads it.
- A custom brand's member is +17 = 2 plus a line in `extra_brands.txt` (`ExtraUniverseSetBrandFolder`).
- The brands' tabs in EDIT BRANDS: `BrandCount` / `TabValue` / `TabFolder` / `TabName` / `InTab` (RAW, SMACKDOWN,
  ECW, each custom brand, FREE AGENTS last). A move is `BrandMove(who, tab)` - it keeps the undo list.
- **A brand rule** (who may move where): `BrandMove` - today the champion rule (a title's holder stays on RAW /
  SmackDown). MY WWE's own page: the watch in the BRAND page block.
- **The way back:** `ExtraUniverseReleaseBrand(folder)` (X on a card, a deleted show, BRAND back to the base show's).

## 4. Booking (`ExtraUniverseFillMatches`)

Called from the game's "how many matches" (`sub_825AC908`, before the match list is built) and each frame; once the
day's cards are booked by the game it does, in order:
1. an ECW / custom brand pay-per-view: the cards re-cast with its members (`ThirdBrandNight`, below) - the night
   ends there;
2. a RAW / SmackDown exclusive pay-per-view: the other brand's title matches off (`ExclusiveNight`, §37);
3. ECW's show or a custom brand show: re-cast (`ThirdBrandNight`, §49: a woman for a woman by `IsWoman`, teams first,
   stakes off, a one on one when one kind runs short; under 8 members the game's card stays) - the night ends there;
4. a tournament's night (`TournamentNight`) - ends there;
5. the rivalries' matches (`RivalryTonight`);
6. Survivor Series' 3-on-3 (§47);
7. the added matches, from the pool (the titles' rankings merged, people of the right brand the game books).

**A new booked match kind:** add a step there - read the night's cards with `ExtraUniverseCardAt` / `ExtraUniverseReadCard`,
write with `ExtraUniverseWriteCard` (an added slot: the `added_table` cards, `after` = the regular card it follows),
take people from the pool (`single` / `team`) so nobody is booked twice, and log one line a card. Rules and sides:
`UniverseCard` (+0 rule, people with sides; §3.3 of `UNIVERSE.md`); rule numbers: `docs/MATCH_TYPES_RESEARCH.md`.

## 5. Side files (`Saves\.universe\`)

| File | Format | Written by |
| --- | --- | --- |
| `extra_plan.txt` | the week plan: `mon=raw` ... a stock show, `none`, or a show mod's folder | EDIT SCHEDULE, the launcher |
| `extra_matches.txt` | `<show>=<pay-per-view|monthly|biweekly|weekly>,<game|shown|none>[,<matches>][,own-rankings][,no-scenes]`; `tag-teams=last`; `ppv-brands=` 12 words (`both`, `raw`, `smackdown`, `ecw`, `show:<folder>`); `ppv-name-<m>=`; `third-brand=off|superstars|show:<folder>` | EDIT SHOWS, EDIT CUTSCENES, EDIT BRANDS |
| `extra_titles.txt` | `raw=` / `smackdown=` four titles by key | EDIT CHAMPIONSHIPS |
| `extra_divisions.txt` | the divisions | the division pages |
| `extra_tournaments.txt` / `.sav` / `.bak` | tournaments | the tournament pages |
| `extra_brands.txt` | `show=<folder>` (its own brand), `member=<id>,<folder>` | EDIT SHOW's BRAND row, EDIT BRANDS, MY WWE's BRAND page |
| `extra.bin` / `.bak` | the custom shows' cards and own rankings | the engine |

A show mod: `Mods\Shows\<folder>\manifest.txt` (`type=show`, `name=`, `base=raw|smackdown|superstars`, `arena_mod=`,
`look=`, ...) and its pictures (`logo.png`, `banner.png`, `calendar.png`) - §7. RESET UNIVERSE moves every
`extra_*` file aside with a backup (`kSetupFiles`) - add a new side file to that list.

## 6. Test aids (environment variables of the game)

| Variable | What it does |
| --- | --- |
| `SVR2011_TEST_UNIVERSE_LOG=1` | logs cards, days, places, pairs as they change |
| `SVR2011_TEST_EDIT_GOTO=<schedule, shows, championships, rankings, brands, reset, create, tournament, tournaments, ppv, belt, rivalry, rivalries, division>` | the cursor put on that row of ours when the hub opens |
| `SVR2011_TEST_UNIVERSE_DAY=<day>` | the calendar's day set at load (cards booked; a jumped calendar can't simulate) |
| `SVR2011_TEST_SET_BRAND=<id>:<brand>,...` | those superstars' +17 set when the hub opens |
| `SVR2011_TEST_SET_HOLDER=<title>:<id>` | that superstar the title's holder |
| `SVR2011_TEST_BRAND_AT=<id>` | EDIT BRANDS opens on that superstar |
| `SVR2011_TEST_EXTRA_SHOWS=<folder>` | the show mods read from there |
| `SVR2011_TEST_EXTRA_LAYOUT_DUMP=<folder>` | every 4 s the hub's layouts' sprite groups dumped - to find a screen's sprites |
| `SVR2011_TEST_BANKS=1` | the texture banks asked for pictures by name |
| `SVR2011_TEST_ROSTER_DUMP=<file>` | the roster records written once |
| `SVR2011_TEST_UNIVERSE_EDIT_LOG=1` | the hub's open item, our page, the bar's pictures, logged |

## 7. Test scripts (`tools/universe_tests/`)

PowerShell scripts that run hidden, muted test games through `tools/dev/svrtest.ps1` on the CPU cores 8-15, each run
on a copy of a months-in Universe save, and write a summary with "result: as expected / OFF PLAN" per run. They need
a kit folder (the save copy `saves_months`, the userdata `ud` / `ud1`, the show mods `shows_edit`) - set `$kit` at the
top; the save and the mods are the player's own game data and are not in the repository.

| Script | What it covers |
| --- | --- |
| `third_tests.ps1` | ECW and custom brands: re-cast nights, BRAND row, cards, MY WWE's page, pay-per-views |
| `br_tests.ps1` | EDIT BRANDS: moves, partners, champions, ADD SUPERSTAR, saves, undo, ECW |
| `sh_tests.ps1` | EDIT SHOW, EDIT CHAMPIONSHIPS, EDIT CUTSCENES: save / cancel / the question |
| `rs_tests.ps1` | RESET UNIVERSE |
| `ss_tests.ps1`, `sv_long.ps1` | Survivor Series 3-on-3 (the long one plays the calendar to day 307) |
| `tour_round2.ps1 -Chain <N|Fp|B2|V1|D1|...>` | the older chains: pay-per-view names and brands, belts, rivalries, divisions |
| `fm_shots.ps1 -Name x -Goto y -Steps @(...)` | one run with shots every 3 s - for looking at a page |

Two test folders at most (`runs\svrtest\game`, `game2`; `--slot 1` / `2`); start two sets about 90 s apart (a
render-start crash was seen once when two games and a build started together).
