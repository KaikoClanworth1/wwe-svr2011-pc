# Extra Universe Mode - design

A design for review. Nothing here is built. The facts about the stock game come from `UNIVERSE.md`
(sections named below); each is marked there as read in the code or seen in a running game.

The goal, in the user's words: any day of the week can hold any custom show; a custom show has its own logo,
arena, announcers and banners; shows can be shared as .svrmod files; the week is edited inside the game's
Universe menus; it must feel like part of the game; rivalries and belts must work on custom shows; and
everything must show correctly.

## 1. How the stock game works, and where a custom show can plug in

| Stock fact | Where | What it means for us |
|---|---|---|
| The only clock is a day counter. The weekday decides the show: Monday RAW (type 1), Thursday Superstars (type 4), Friday SmackDown (type 2), the last Sunday of a 28-day month a pay-per-view (type 5). | `UNIVERSE.md` 4.1, 4.2: `sub_825B7788` | One function decides where the calendar stops. Hooking it moves or adds shows. Seen: Tuesday answered as RAW or Superstars runs as a normal show. |
| Tuesday, Wednesday, Saturday and most Sundays have no show. | 4.2 | Free days. |
| Cards live in the save per show type and week: 4 weeks x 4 (RAW, SmackDown), 4 x 3 (Superstars), 6 (pay-per-view). | 3.3, 4.4 | There are no card slots for a fifth show. |
| A show's cards are built when its day arrives, whatever is in the slots. | 10.4 | A second RAW in one week overwrites Monday's results. Custom shows need their own card storage. |
| Show type 3 is in the switches but has no card table. Forced on a day, the booking poll crashes. | 10.4: `sub_825B3738` | Type 3 is not a free show type. |
| There is no "show" record. Each screen asks for the show type and the month and picks its own name, logo and loading picture. | 4.6 | A custom show's look is a set of small overrides, one per screen. |
| Each show type loads its own arena (RAW 1, Superstars 17, SmackDown 0). | 10.2 | The arena can be overridden per show. The function that picks it is not found yet. |
| Points, rivalries, contenders and the pay-per-view card are driven by match results, not by the show. | 10.1, 10.3 | Matches on a custom show feed the same rankings, rivalries and title pictures. |
| The save file is written only when the game saves, not on an advance. | 10.1 | We can control what a save holds at the moment it is written. |

## 2. The main design choice: a custom show borrows a stock show type

Two ways to add a show were considered.

**A. New show type ids.** Every custom show gets its own type number. Every function that switches on the
type (12 call sites outside the Universe code, more inside, plus the booking job and its script sets) has no
case for it. Type 3 shows what happens: a crash in the first one reached. Each of those places would need a
hook and a test.

**B. A base type and a card swap (recommended).** Each custom show names a stock show it is based on: RAW,
SmackDown or Superstars. On its day the game is told the base type, so booking, simulation, match end,
rankings and rivalries all run as stock code. The port does two things around it:

1. **Card swap.** When the calendar arrives on a custom show's day, the port moves the base show's cards for
   that week out to a side file and empties the slots; the game then books the custom show into them. When
   the calendar leaves the day, the custom show's cards move to the side file and the base show's cards come
   back. Monday's RAW results are intact again.
2. **Identity overrides.** While a custom show is the current show, the port answers the name, logo, loading
   picture, arena and announcers for it (section 5).

Choice B needs a handful of hooks instead of dozens, and the parts the user cares most about (rivalries and
belts working) are stock code from the first step.

This answers the question "is type 3 enough, or does each show need its own type id": neither. Type 3 stays
unused; a custom show is "base type + the port's own show id".

## 3. The week plan

A week plan is seven entries, Monday to Sunday. Each entry is a stock show, a custom show, or nothing.

- **Free days:** a custom show can sit on any day with no show.
- **Moving a stock show:** RAW on Tuesday is just a plan entry. No card swap is needed, as long as each stock
  show appears at most once a week.
- **Replacing a stock show:** the stock show's entry is removed and a custom show takes the day.
- **A stock show twice a week:** not allowed as a stock show (it would overwrite itself). The user makes it a
  custom show based on that stock show instead; the editor can offer this in one step.
- **Two shows on one day:** proposed as not allowed. The day counter is the game's only clock and every
  screen assumes one show per day. With seven days and three stock shows there is room for four custom shows
  a week without it.
- **Pay-per-view:** stays on the last Sunday of the month and wins that day. A custom show on Sunday runs on
  the other three Sundays.
- **Limits:** any number of shows installed; one per day in the plan.

The plan is the same every week (NXT every Tuesday). Different plans per week of the month are possible later
with the same storage.

## 4. Storage and what "off" means

**Side file:** `Saves\.universe\extra.bin`, next to the Universe mods' side table. It holds the week plan, and
for each custom show in use its cards (four weeks, like a stock show) and the base show's cards while they are
swapped out. It belongs to the save it sits beside.

**The save file always holds stock data.** When the game writes the save while a custom show is the current
show, the port puts the base show's cards back into the image for the write and swaps again afterwards. The
only non-stock thing a save can then hold is a day counter on a day that has no stock show.

**The launcher option:** "Extra Universe Mode", off by default.

- Off: no hook does anything, the side file is not read or written, and the plan is ignored. Stock Universe
  runs exactly as now.
- Turning it off in the middle of a Universe: the save has stock cards (above). If the day counter is on a
  custom show's day, the stock game finds no show there and moves to the next stock show. This is how the
  stock "next show" search reads in the code; it must be confirmed in a test before the option ships.
- Turning it on again: the side file is still there and the plan resumes.
- A show mod that is missing or switched off: its day counts as free; its cards stay in the side file.
- New Universe (the day counter back at 84): the side file's cards are cleared, the plan is kept.

## 5. A custom show's look

Each row is one override, active only when the option is on and a custom show is the current show.

| What the player sees | Stock source | Override | Known? |
|---|---|---|---|
| Show name (hub, loading, news) | `sub_82443410`, strings 27100-27102 | the show's name | function known |
| Hub logo | `sub_82496F20`, four fixed logo widgets | the base show's widget with the show's logo picture | function known; picture swap to be tried |
| "TONIGHT" banner on the hub | part of the hub | the show's banner picture | not located |
| Loading picture | `sub_82595F38`, `/LOAD/UN13-15` | the show's loading picture | function known |
| Arena | per show type (1, 17, 0) | a stock arena number or an installed arena mod | values seen; the picker is not found |
| Announcers | Cole and Lawler in every stock show seen | the show's pair | not located |
| Ring look, titantron, crowd signs | come with the arena | an arena mod brings its own | follows the arena |
| VS screen and match intro | not checked | the show's logo if they show one | to check |
| Schedule and calendar page | hub SCHEDULE menu | the week plan's shows on their days | not read yet |
| Rankings and news | driven by results | nothing to do | stock |

The pictures use the port's existing texture replacement (as title mods' pictures and texture packs do), so
no game file is changed.

**Logo from the Paint Tool:** a show can name a Paint Tool logo of the save instead of a picture file. The
port already reads Paint Tool logos for created superstars. This is a later step.

## 6. Rivalries, titles, rosters

- **Results:** a match on a custom show is a stock match of the base type. Points, rivalry and ally values,
  news events and cutscene triggers follow as on the base show. Seen for forced days: the relationship pass
  and the points changes run the same.
- **Contenders and the pay-per-view:** "#1 contender's" matches on a custom show fill the same eight
  contender rows, so the month's pay-per-view picks them up.
- **Titles:** by default the base show's titles (RAW: 0, 12, 5, 11; SmackDown: 1, 12, 4, 7). A show's own title
  list is an override of that table while the show is current. New-title mods can be listed once they are out
  of their test gate.
- **Roster:** by default the base show's brand. A show can ask for both brands or a list of superstars. The
  list needs the booking scripts' people selectors, which are not fully read yet (`UNIVERSE.md` open list 2);
  until then a show's roster is "the base brand" or "both".
- **Match count:** the base show's (4 or 3). More matches per show waits for the "added matches" blocks
  (open list 1).

## 7. The show mod (.svrmod)

A new mod kind, `type=show`, in `Mods\Shows\<folder>\`. A .svrmod is a zip of the folder, as for other mods.

`manifest.txt`:

- `type=show`
- `name=<the show's name>` (NXT), `short=`, `author=`, `version=` as other mods
- `base=raw | smackdown | superstars`
- `day=<monday..sunday>` (a suggestion; the week plan decides)
- `arena=<stock arena number>` or `arena_mod=<arena mod's folder name>`
- `announcers=<pair>` (once located)
- `roster=base | both` (later: `superstars=<names>`)
- `titles=<title keys>` (optional, later)

Pictures in the folder: `logo.png`, `banner.png`, `loading.png` (any size; scaled like texture pack pictures).

A show whose arena mod is not installed uses the base show's arena, and the launcher says so.

No game or DLC content goes into a show mod: it is a manifest and the maker's own pictures.

## 8. The week editor inside the game

The target: a row in the Universe hub's left menu, under SCHEDULE, named EDIT WEEK. It opens a page in the
hub's own style: seven day rows, LEFT / RIGHT cycles through "no show", the stock shows and the installed
custom shows, A confirms, B goes back with the stock "save changes?" prompt.

Whether a row can be added to the hub's left menu is not known yet (it is a different menu from the main
menu, where the port already adds rows). If it cannot, the page opens from MY WWE > OPTIONS, where the port
already has its own pages drawn with the game's fonts.

Rules the editor enforces: one show per day, each stock show at most once, a change applies from the next
day the calendar reaches (the current show finishes first).

Until the in-game editor exists, the launcher edits the plan (step 2 below), so the feature can be tested
end to end early.

## 9. Online, Android, Switch

- **Online:** Universe is offline only. A show mod changes nothing in a match that both players must agree
  on, so it stays out of the online mod checks. An arena mod named by a show follows the arena mods' own
  online rules.
- **Android:** the same game code. The option goes into the app's settings; show mods install through the
  app's mod import. The editor must work by touch (the menus already do). Pictures count against texture
  memory on small phones.
- **Switch:** the same game code and option. Show mods on the SD card as other mods.
- **Problem reports:** the report should say whether the option is on and name the week plan.

## 10. Risks

1. **The save and the side file drift apart** (a crash between a swap and a save, a save copied without its
   side file). Guard: the side file records the day and week it was written for; on a mismatch the port
   keeps the save's cards and drops its own.
2. **Turning the option off mid-Universe.** Covered by "the save always holds stock data", but the stock
   game's behaviour on a day with no show needs its test.
3. **A screen that shows the base show's name or logo** because its override was missed. Each screen is
   checked with a screenshot in step 4.
4. **The arena picker and the announcers are not found.** If the picker cannot be hooked cleanly, the arena
   is set the way the test-match aid already sets it.
5. **The hub menu cannot take a new row.** Fallback in section 8.
6. **Save writes on other threads** while a swap is in progress. The swap happens inside the save writer's
   own hook, on its thread.
7. **Per-mod saves and the save cleaner** must learn about the side file.

## 11. Steps, each testable alone

0. **Reading, no build:** find the arena picker, the announcer source, the hub banner and the schedule page;
   read the stock load path on a day with no show; check whether the hub menu takes a row.
   *Test:* one logging run in a test folder.
1. **The option and the hook.** `sub_825B7788` answers from a week plan; plan limited to moving stock shows.
   *Test:* RAW on Tuesday for a simulated month; option off gives the stock calendar on the same save.
2. **The side file, the card swap, the save-time swap, and a plan page in the launcher.** A custom show is a
   name and a base only.
   *Test:* a show on Tuesday based on RAW for a month: Monday's RAW cards intact, the Tuesday cards kept,
   points and rivalries move, the pay-per-view takes its contenders; save, restart, same state; option off
   loads and plays on.
3. **The show mod kind.** `Mods\Shows`, the loader, the launcher's mod list. (Mod Maker chat: a "Show" page
   and the Paint Tool logo; Discovery: the new kind.)
   *Test:* install, switch off, remove a show mod with a Universe in progress.
4. **The look.** Name, hub logo, banner, loading picture, arena, then announcers.
   *Test:* screenshots of every Universe screen on a custom show's day.
5. **The in-game week editor.**
   *Test:* scripted input through the page; the plan after a restart.
6. **Rosters and titles of a show, Paint Tool logos, more matches per show.**
7. **Android and Switch checks, problem report fields.**

Steps 1 and 2 give a working custom show with stock looks; everything after is presentation and tools.

## 12. Questions for the user

1. One show per day - is that acceptable, or is a double-header day wanted?
2. Is "based on RAW / SmackDown / Superstars" acceptable as how a custom show gets its match style and
   default roster?
3. Should the pay-per-view Sunday stay fixed, or should the plan be able to move it too?

## 13. Decisions and step 0 results

**The user's answers (22 November 2026):** one show per day; custom shows are based on RAW, SmackDown or
Superstars; the pay-per-view Sunday stays fixed.

**Step 0, read in the code (`UNIVERSE.md` 4.7):**

- **Arena picker: found.** `sub_825A6810` switches on the show type and calls `sub_82734BC8(screen, arena, 0)`;
  for a pay-per-view the arena comes from the month (`..., 1)`). Type 3 would get arena 2. A custom show's
  arena is one hook here.
- **Announcers:** the same two (Cole, Lawler) on RAW, Superstars, SmackDown and the pay-per-view. The stock
  game has no per-show announcers to override; another pair for a custom show is a new feature of its own
  (models and commentary), not a lookup to redirect. It moves to the last step.
- **Schedule page: a fixed grid.** A table at `0x8201F510` holds 13 cells of 32 bytes: four weeks of RAW,
  Superstars, SmackDown, and one pay-per-view cell, each with its week, show type, the four neighbour links for
  the cursor, a widget row and a column. The hub finds "today's cell" by matching the show type within the
  week (`sub_8249FFE0`). A custom show appears there as its base show's cell. Showing more shows than three a
  week on that page needs our own drawing; it joins step 4.
- **A day with no show.** The advance (`sub_825AFAC8`) raises the day until `sub_825B7788` answers a show. Nothing
  found moves the day at load; the hub on a no-show day gets no "today's cell". So a save must never be
  written on a custom show's day. Design change to section 4: at write time the save gets the base show's
  cards **and the day of the last stock show**; the side file keeps the real day. With the option off the
  game loads on that stock show, finished, and advances from there - a state the stock game makes itself.
- **Hub banner and the hub's left menu:** not read yet. The banner's show logo is likely part of the show
  name text (`sub_82443410`). The menu row is needed only in step 5.

**Files (steps 1 and 2 as built):** the plan is `Saves\.universe\extra_plan.txt`, a line a day
(`tue=NXT,raw`, `mon=none`, `wed=raw`); the shows' cards are in `Saves\.universe\extra.bin`. The side file is
written only when the game saves, so it cannot run ahead of the save.

## 14. Built and seen so far (22 November 2026)

Built on the branch, off by default (`extra_universe`): the week plan, the card swap, the save view, a custom
show's own script variant, its arena and its name on the hub and the VS screen. Plan line:
`tue=NXT,raw,17` (name, base show, arena number - the arena is optional).

Seen in hidden test games:

- A stock show on another day, a custom show on a free day, three custom shows a week: the base show's cards
  are byte-identical before and after the custom show's day.
- **Own card:** the base type's script variant byte holds another variant for the custom show's day
  (stock + 1 + weekday, of 11) and the game's own value otherwise. NXT's card then has other match types and
  people than Monday's RAW.
- **Arena:** a match on NXT with arena 17 loaded arena 17 (its base, RAW, loads 1).
- **Name:** "NXT" shows on the hub's ticker and on the VS screen. The loading screen and the hub's logo still
  show RAW (step 4).
- **Saves:** the game saves from the Save Data Manager (SAVE, YES, then "overwrite?" YES) and by itself after a
  played match. Both gave a file with the base show's finished cards, the game's own variant and the last
  stock show's day. Restarted with the option on: back on NXT, the show finished, RAW's cards back. Restarted
  with the option off: a stock Universe on the finished RAW, advancing to Superstars.
- **The game builds the save before it asks "overwrite?".** The side file therefore carries a check value of
  the Universe block it was written with, and the one before it is kept as `extra.bak`; a side file that does
  not match the save is left out.
- **Plan changed while the save sat on NXT** (Tuesday freed, or another show put there): the game carries on
  from the finished RAW.

Not tested: a new Universe (the code clears the custom shows' cards when the day goes back; no scripted way to
start one was found). Not done: numbers of points and rivalry values compared against a stock run.

## 15. The show mod as built (step 3)

`Mods\Shows\<folder>\manifest.txt` (a .svrmod is a zip of the folder, as other mods):

| Field | Needed | Meaning |
|---|---|---|
| `type=show` | yes | the mod kind |
| `name=<text>` | yes | the show's name as the game shows it; up to 47 characters, no comma |
| `base=raw` / `smackdown` / `superstars` | yes | the stock show it borrows (match count, roster brand, titles) |
| `arena=<number>` | no | the arena its matches load; without it the base show's |
| `day=<weekday>` | no | a suggestion for the plan page; the game does not read it |
| `short=`, `author=`, `version=` | no | as other mods |

Reserved for step 4, not read yet: `logo.png`, `banner.png`, `loading.png` in the folder; `arena_mod=<arena mod's
folder>`; later `roster=`, `titles=`, `announcers=`.

Off with a `disabled` file in the folder (the launcher's switch) or Start Without Mods. A folder whose manifest is
not a valid show is left out with a log line.

The plan (`Saves\.universe\extra_plan.txt`) names a show mod by its folder or its name: `tue=nxt`. A show that is
not installed or is switched off leaves its day free (a log line says so); the plan line stays, so the show is
back on its day when the mod is. `tue=NXT,raw,17` (a show without a mod) still works and is for tests.

For the Mod Maker: a show mod is this manifest plus, from step 4, three pictures. For the launcher: list
`Mods\Shows` like the other kinds; the plan page writes the folder name. The test harness places `type=show` in
`Mods\Shows` (`tools/dev/svrtest.ps1`).

Step 4's pictures need one thing outside this file's reach: the hub logo and the loading picture are stock
textures (`/LOAD/UN13`-`15`, the hub's four logo widgets), and a custom show must replace them only on its own
day. Texture packs replace a texture by its content hash for the whole run. So step 4 needs a small addition to
the texture packs: an override for a hash that can be set and cleared while the game runs (and drops the cached
texture). That is the native renderer's code; to be agreed through Main.

## 16. Step 3 and the first looks as built (22 November 2026, later)

Changes to section 15:

- `name=` may be left out: the folder's name is the show's name (as the launcher lists it).
- `arena=` takes only the game's own arena numbers (0-29). Another number is ignored and the base show's
  arena is used: 205 was tried and left the match on an unrelated arena (5). An arena mod has no number; a show
  on an arena mod needs `arena_mod=<folder>` (step 4, through the arena mods' `RedirectArena`).
- **Pictures:** `textures\<anything>_<hash16>.png` or `.dds` in the show's folder, named as in texture packs by
  the content hash of the stock texture they replace. They are shown in place of that texture only while the
  calendar is on the show's day. For a RAW-based show the hub's panel is `menuHD_PPV_rawHD2`
  (`db0b5805ad14462c`, the logo, 256x128) and `menuHD_PPV_BG_raw` (`65717fca9222a304`, the panel's background,
  512x128). The SmackDown and Superstars panels' hashes and the loading pictures (`/LOAD/UN13`-`15`, not in the
  dump) are still to be listed; then `logo.png` / `loading.png` can be mapped by the base show so a mod maker
  needs no hashes.

The texture packs got a small run-time override for this (`native/texture_packs.h`: `KeepHashes`,
`SetOverride`, `ClearOverride` and two counters). The texture cache uploads a texture again when its own
override is set, changed or cleared. Nothing in it runs unless a show with pictures is in the plan.

Seen in hidden test games:

- The launcher's plan file (two `#` lines, shows by folder, by name with spaces, `thu=none`) with its three
  test mods: two read, the disabled one left out; seven shows a week (days 84, 85, 86, 88, 89, 90, 91, 92, 93),
  each custom show on its own script variant, the base shows' cards back after each.
- NXT's two test pictures on the hub on Tuesday; RAW's own on Monday before and the Monday after; Superstars and
  SmackDown untouched (`proof_look_nxt_pictures.png` in the kit).
- A new Universe, by the test aid that sets the day back (`SVR2011_TEST_EXTRA_NEW`): "a new Universe, the custom
  shows' cards cleared", and the week carries on. The game's own restart choice was not found for a script.

## 17. The SCHEDULE page, logo / banner by base show, arena mods (22 November 2026)

**Show mod, added files and field** (on top of sections 15-16):

- `logo.png`, `banner.png`: the hub panel's logo (256x128) and background (512x128). Mapped to the base show's
  stock textures, so no hashes are needed. PNG works on every device; `.dds` only where the GPU has DXT.
- `calendar.png`: the show's square tile on the SCHEDULE page's calendar (128x128; without it `logo.png` is used,
  stretched).
- `arena_mod=<arena mod's folder>`: the show's matches play in that arena mod, put on the show's arena tile
  (`arena=`, else the base show's arena) through the arena mods' `UseArenaMod` and taken off when the show's day is
  left. The arena mod brings its own VS look, loading screen, title card and screens. Not installed: the base
  show's arena, with a log line.

**The SCHEDULE page.** The calendar is a month of 7 x 4 day squares, but the game has sprites only for RAW,
Superstars, SmackDown and the pay-per-view: each week is a group of 16 sprites of 256 bytes in the hub's layout,
4 a cell (dim tile, bright tile, today's mark, cursor). A sprite: +4 x (33 Monday, 44 a day), +8 y, +20 / +24
size, +40 colour, +52 alpha, +64 the layout's texture id, +196 hidden, +220 a picture object when its texture is
set by name (the pay-per-view tile: `sub_823CBCB8(out, bank, name)` then `sub_827023A0(object, handle)`).
`sub_824A12A0` fills the page (opened, a month turned, the cursor moved); `sub_824A1050` one cell.

After the game's fill the port now:

- moves a stock show's cell to its planned day, or hides it when the plan has taken the show out;
- gives each custom show a cell: a sprite the fill left hidden (or the unused pay-per-view sprites of weeks 1-3),
  made a copy of the pay-per-view's bright tile at the show's day, with a picture object of its own;
- shows the show's `calendar.png` through a stand-in texture: menuHD's `cale_*` set, which the game has but never
  draws (it uses `calender_*`). Each custom show gets one stand-in; its picture replaces it by a run-time texture
  override. Eight stand-ins, so eight different custom tiles. A show without a picture shows its base show's tile;
- dims a custom cell whose day has gone by, as the game does;
- puts every changed sprite back before the game's next fill.

Seen: a plan of NXT on Tuesday, ECW on Wednesday and HAVOC on Saturday shows the three tiles in their columns in
all four weeks beside RAW, Superstars, SmackDown and the pay-per-view (`port/out/proof/schedule_custom.png`). A
played NXT match with `arena_mod=raw_is_war_wwe13` loaded the arena mod with its VS screen and loading screen
(`nxt_day.png`).

Not done on this page: the cursor still moves over the game's own cells only (a custom cell cannot be picked to
"simulate up to here"); "today" is still marked on the base show's cell on a custom show's day; a moved stock
show keeps the game's own day for its dim / bright state; pictures for pad-picture-sized textures are hashed only
once a run-time override exists.

## 18. EDIT UNIVERSE in the hub (23 November 2026)

The Universe hub's left menu has a sixth item, EDIT UNIVERSE, under MY WWE (`src/universe_edit.cpp`). The cursor
steps into it with DOWN from TEAMS and back with UP or B. Its five rows: EDIT SCHEDULE, EDIT SHOWS, EDIT
CHAMPIONSHIPS, EDIT CUTSCENES, RESET UNIVERSE. The right panel is the team list's layout with our own words.

How it is drawn: the hub's layouts are sprite tables (root `*0x82EDE628`: hub +128, team list +136). A group of
sprites is drawn through its "set" record (the sprite's +192: +76 count, +112 sprites). Each frame the port
points that record at a longer copy of the game's sprites with its own rows added, and puts it back when the
cursor leaves. The game's own sprites are never changed, so nothing is left behind. Input is taken in the pad
hook (`frame_rate.cpp`, `sub_82905058`) before the game's cached reading; the game sees an idle pad meanwhile.

- **EDIT SCHEDULE** (seen): the week, a row a day. UP / DOWN a day, LEFT / RIGHT its show (a stock show that
  another day has is passed over), B or A writes `extra_plan.txt`. Today's show stays until the next advance.
- **RESET UNIVERSE** (seen): asks first. Puts the Universe block back as the game makes it at start (day 84),
  clears the custom shows' cards, keeps the champions and the week plan, then leaves the hub.
- **EDIT CHAMPIONSHIPS** (seen, `port/out/proof/edit_championships.png`): section 19.
- **EDIT SHOWS** (seen, `edit_shows_list.png`, `edit_shows_show.png`): the show mods listed; A opens one - BASE SHOW
  and ARENA with LEFT / RIGHT (the base show's own arena, the game's 0-18, the arena mod the show came with), B
  writes `base=` / `arena=` / `arena_mod=` into its `manifest.txt`. NEW SHOW makes `Mods\Shows\my_show_<n>`
  ("MY SHOW n", RAW's base). Name, logo and banner stay with the launcher: the hub has no text entry.
- **EDIT CUTSCENES**: "NOT AVAILABLE YET".

Open: keyboard, a real pad and Android touch are untested (only the scripted pad); MY WWE's label is too dark
while EDIT UNIVERSE is open.

**The top picture** (the panel's strip over the page's name): the base show's hub banner in place of the teams' crowd strip - the show under the cursor on EDIT SHOWS, RAW's on the other pages. The hub's own banner sprite ("dummy_BG", drawn from a picture object) is the model; our objects are copies of its object set to the menu textures `PPV_BG_raw` / `PPV_BG_SD` / `PPV_BG_super` by name, made once a layout with the game's two functions the SCHEDULE page's tiles use, called from the pad hook with the hook's context saved and put back. Seen in a hidden run (Direct3D 12): RAW's banner on EDIT SCHEDULE, SmackDown's on a SmackDown-based show. Not seen: Superstars'. A custom show's own banner file is not shown here (its base show's is); the hub's own banner object could not be reused, as the game sets it to the open item's picture.

## 19. EDIT CHAMPIONSHIPS: the brands' belts

The game keeps one table of belts by brand (`0x82032268`, `UNIVERSE.md` 5.1): RAW's four, then SmackDown's four,
by class - world, tag team, mid-card, women's. Stock: RAW WWE, Unified Tag, United States, Divas; SmackDown World
Heavyweight, Unified Tag, Intercontinental, Women's.

The page lists the eight rows. LEFT / RIGHT goes through the game's 14 titles: a tag team title only in
a tag team row, a singles title in the others, one title in one place (the tag team title alone may be both
brands'). B or A writes `Saves\.universe\extra_titles.txt` (`raw=WWE,UNIFIED_TAG,US,DIVAS`, `smackdown=...`).
The page says that a custom show defends its base show's championships.

While the table is not the game's own (and `extra_universe` is on):

- `sub_825B7560(brand 1 / 2, class)` and `sub_825B8500(brand 0 / 1, class)`, the table's only two readers,
  answer from our table (contenders, rankings, the pay-per-view, the booking's brand title codes);
- `sub_825B74D0(title)` gives the class our table has the title in, and 4 "none" for a title in no brand;
- `sub_828BDA98(title)` ("one of Universe's titles?") says yes for the titles in our table only;
- the booking's title code (`sub_825C7150`): the weekly job holds its show's four titles itself (+12 world, +8
  tag team, +16 mid-card, +4 women's) as the game's own numbers, whatever the table says, and codes 15 / 25 are a
  fixed 12 - the hook gives the title our table has in that place (the brand from the title; for the tag team
  title from the job's other titles).

The titles' numbers: 0 WWE, 1 World Heavyweight, 2 WWE Tag, 3 World Tag, 4 Intercontinental, 5 United States,
6 Cruiserweight, 7 Women's, 8 Hardcore, 9 ECW, 10 WCW, 11 Divas, 12 Unified Tag, 13 Million Dollar.

Seen (23 November 2026, simulated shows from a new Universe, RAW = WWE, WWE Tag, Hardcore, Divas; SmackDown =
World Heavyweight, Unified Tag, Intercontinental, Cruiserweight): the page; the file; RAW's cards booked with
titles 8 and 2 where the stock run books 5 and 12; no error through four shows.

**No "none".** A slot without a title (255) crashed the booking job when its script asked for that class's title
(RAW's tag team slot empty: guest read at lr `825CA568`, first hub entry). The page and the file take titles only.

**Only titles with a champion.** A month simulated with RAW = WWE, WWE Tag, Hardcore, Divas and SmackDown =
World Heavyweight, Unified Tag, Intercontinental, Cruiserweight (Hardcore, WWE Tag and Cruiserweight vacant): no
error; the weekly shows and the pay-per-view booked the moved-in belts (the pay-per-view's first card was title 8
where the stock one is title 5). But a vacant belt never got a champion: every match for it, the pay-per-view's
too, was a "#1 contender's" match (card flags 02), and the holder stayed empty. So LEFT / RIGHT passes over a
title without a champion (`ExtraUniverseTitleHeld`, the holder table at save + `0x7CD70`), and the page says so.

Not seen yet: a moved-in belt changing hands in a played match; the rankings page's pictures and the announcer's
lines for a title from outside the stock seven; what the eight contender rows at `P + 20776` hold after a change
in the middle of a month (they were filled for the old titles). The names on the page are fixed English words,
not a title mod's name.

## 20. Design: a custom show with its own belts (not built)

Today a custom show is its base show for everything about titles: it defends the base brand's four belts, its "#1
contender's" matches fill the base brand's contender rows, and the month's pay-per-view takes them from there.
"NXT has an NXT Championship that RAW does not defend" needs four things.

1. **Which belts.** A show mod line `titles=<world>,<tag team>,<mid-card>,<women's>` (keys; a new-title
   mod's folder once those leave their test gate), also editable on the EDIT CHAMPIONSHIPS page as a third,
   fourth ... block of four rows under SmackDown's. A belt may be in one show's list only (the base brand's table
   counts), so a title never has two sets of contenders.
2. **Defended on the show.** While a custom show with own belts is the current show, the two table readers answer
   with the show's four instead of the base brand's - the same switch the card swap already makes for the show's
   cards (on arrival and when the calendar leaves the day). The booking job then books title matches on those
   belts with no other change. `sub_825B74D0` / `sub_828BDA98` count every listed show's belts, whatever show is
   current, so rankings and title screens always know them.
3. **Contenders (side rows).** The contender table at `P + 20776` has one row per brand belt. A custom show's
   belts get rows of their own beside the save (in `extra.bin`, as the show's cards are), swapped into the base
   brand's rows with the cards. So the base brand's contenders for its own belts wait untouched while the custom
   show is on, and come back when the calendar leaves the day. The rankings (`sub_825B0888`) are computed from the
   superstars' points by class, not stored per title, so they need no rows - but they list the base brand's
   people; a show's own roster is a later step.
4. **The pay-per-view.** The month's pay-per-view books one match per brand belt from the contender rows. A
   custom show's belts have no place on that card. Two ways, to be chosen after reading how the pay-per-view job
   fills its six cards: (a) the pay-per-view takes over a card for each custom belt that has a contender (fewer
   plain matches); (b) the custom show's last day of the month is its own "big show": the title match is booked
   there with the #1 contender, and the pay-per-view is left alone. (b) needs no change to the pay-per-view job
   and is the first to try.

Save and "off": nothing new in the save file. Holders are in the game's own holder table (14 titles, all of
them storable today), the side rows are in `extra.bin`. With the option off the belts are plain titles outside
Universe again, with the holders they had.

Order of work: 2 (the switch, no rows: contenders shared with the base brand - testable at once), then 3, then
4 (b). Risks: the hand-over after a match (`sub_825B2710`) and the "title has no holder" pass
(`sub_825ADE20`) run on the current table, so a belt of a show that is not current must not be touched by
them - to be watched in the first test.

## 21. EDIT CUTSCENES: what the runs showed (23 November 2026, nothing built)

**Card +7 is not a cutscene byte.** It is the booking script's title code (`UNIVERSE.md` 6.1) kept on the card:
RAW's first week had 1, 2, 19, 4 (mid-card, tag team, world, world) with titles 5, 12, 0, 0, and the
pay-per-view's six cards 9, 15, 12, 10, 14, 11 with titles 5, 12, 4, 11, 1, 0 - exactly `sub_825C7150`'s table.
Forcing +7 to 0 on RAW's cards (test aid `SVR2011_TEST_UNIVERSE_CARD7`) changed nothing that could be told
apart from chance. +8 went 0 -> 1 on one card when it was opened; +9 / +10 (`03 1C` on the code-19 card) are
not read yet.

**No Universe cutscene has been caught yet.** Four played RAW matches from a new Universe, two of them with no
input after PLAY (shots every 3 s): the entrances, then the match - no scene before the bell. What looked like an
attack before the match in the sheets was the match's own first seconds (the broadcast marks are up; the port's
"match: rule" line comes some seconds after the bell). One earlier run listed a third person on the player's
side in a one on one match (David Hart Smith); the same card played again without him - so a run-in is drawn by
chance per play, not stored on the card. The log asks for `Sound\SeasonVO\<number>.ogg` files around the
entrances (not on the disc: refused) - the story voice lines' loader, a place to start from.

So "cutscenes off per show" cannot be a card byte. Next: read the run-in (`UNIVERSE.md` 6.3, the person on team
0) and the scene player from the match set-up side - who decides before a Universe match that a scene or a
run-in happens - and gate it there by the show of the day. A new Universe has few rivalries, so the test save
for it should be one some months in (the kit's real-save copy).

## 22. The user's list, stage (a): cards the port writes (23 November 2026)

The first stage of the approved order (title matches on weekly shows, "#1 contender's" matches, pick the winner, ... all need it): the port can read a match card and write one of its own into a show's slot.

- `ExtraUniverseReadCard`, `ExtraUniverseWriteCard`, `ExtraUniverseCardAt` (extra_universe.h). A written card is "booked, not played": rule, the title, the people with their sides, flags (01 a title match, 02 a "#1 contender's" match), +6 -1, +11 and +15 124 as on every card the game books, the script's title code (+7) 0. A finished card is never written over; the 30-man form is refused.
- What every booked card showed in the logs: +1 holds a title on matches that are not title matches too (flags 00) - the belt the script's line is about; only the flags make it a title match.
- Test aid `SVR2011_TEST_UNIVERSE_OWNCARD=<table>:<week>:<index>=<rule>,<title>,<flags>,<id>/<side>,...` (several with `;`, id `h<title>` = that title's holder): replaces the card once the game has booked it.
- Seen (one hidden run, a new save, Monday's RAW simulated, option off): two of RAW's four cards replaced by ours. The title match (WWE title, flags 01, the champion against another superstar) was simulated like the game's own: finishing places written, the champion lost, **the title's holder changed to the winner** and the news list got its title-change entry. The "#1 contender's" card (flags 02, United States title) was simulated and finished too. The calendar went on to Thursday.
- Not seen: what a won "#1 contender's" card of ours leaves behind (the contender rows are not in the test log yet); a card of ours played, not simulated (entrances, the title on the VS screen, the belt after the match); a tag team or multi-person card; a card of ours on SmackDown, Superstars or the pay-per-view; with the option on and a custom show.

### 22.1 Stage (b), first looks: a title card of ours played; the contender rows (23 November 2026)

- **Played, not simulated** (hidden run with shots, a new save, RAW's first card replaced by ours: WWE title, flags 01, the player as the challenger): the hub's list shows the match with the belt's picture, the match screen says CHAMPIONSHIP, the match plays in RAW's arena, the result banner says "Title Successfully Retained" (the champion won by count out: the idle player stood outside the ring, and the champion's ally ran in during the match - the game's own interference), the card is finished with the finishing places, the holder is unchanged, and the news list gets the same entry as a simulated one. A played card also gets flag bit 40 and the player's slot +4 = 0. Picture: `port/out/proof/own_title_card_played.png`.
- **Correction to 22:** the news entry of kind 1 holds the card's two people in the card's order for every title match, retained or lost; it is not a "title changed" entry. Three runs: lost by the champion (holder changed), retained simulated, retained played - the entry had the same shape each time.
- **The contender rows did not move.** The test log now prints the 32 bytes before the event list when they change (`contender rows`). A "#1 contender's" card of ours (flags 02, United States title) was simulated and won, and those bytes stayed as they were. Open: whether a stock flags-02 card moves them (not in this run), and which function writes them - the next thing to read before item 4 is built.
- Not seen: a title of ours lost in a played match (the belt changing hands on the screen); the lose test aid did not decide this match (the count out came first).

### 22.2 What makes a number one contender: the card's kind (+5)

- From the code: the after-match pass (`sub_825B4E38`) takes today's card, and when its byte **+5 is 10** it writes each winner (a person whose finishing place is the winning one) into the contender row of the card's title (`sub_825AD368(this, title, id, n)`; the rows: UNIVERSE.md 10.3). Flags 02 is not read there: it is the "#1 CONTENDER'S MATCH" label.
- Confirmed in one hidden simulated run (new save, RAW): our card with flags 02 and kind 10 for the United States title - the winner went into that title's row. In 22.1 the same card with kind 0 left the rows alone.
- The game's own cards in that run: kinds 1, 2, 9 and 10 seen. RAW's main event was title 0, flags 00, **kind 10**: a contender match without the label, and its winner went into the WWE title's row. So the game books contender matches silently too.
- `UniverseCard::kind` holds +5; the writer writes it; the test log prints it (`kind`); the test aid takes `<flags>/<kind>`. The log already printed the rows when they change (`contender rows`), in the block of changes - 22.1's run had no such line because nothing changed.
- Open: what kinds 1, 2 and 9 mean (1 and 2 look like the script's plain singles and tag lines); whether a row filled by our card gets its pay-per-view title match like the game's own (a month run).

## 23. Stage (b): title matches and "#1 contender's" matches on weekly shows (23 November 2026)

The user's items 3 and 4. EDIT SHOWS lists the game's three shows (RAW, SMACKDOWN, SUPERSTARS) above the custom ones, and every show's page has two more rows:

| Row | Choices |
| --- | --- |
| TITLE MATCHES | PPV ONLY (the game's own) / MONTHLY / EVERY 2 WEEKS / EVERY WEEK |
| #1 CONTENDERS | GAME'S OWN / SHOWN / NONE |

- **Stored** in `Saves\.universe\extra_matches.txt`, a line a show: `<raw | smackdown | superstars | show:<folder>>=<pay-per-view | monthly | biweekly | weekly>,<game | shown | none>`. A custom show's line is there too, not in its mod's manifest: it is the player's choice, not part of the mod. A show left out is as the game makes it.
- **Applied** by `ExtraUniverseMatchesTick`, once the game has booked the day (every card of today's show booked, none played): booked cards are changed in place. It needs the option, not a week plan. At the stock choices nothing is written.
- **#1 CONTENDERS.** SHOWN: the game's own contender matches (kind 10, section 22.2) get the label (flags 02). NONE: label and kind taken off, so the match makes no contender.
- **TITLE MATCHES.** Due every week, in the month's first and third week (every 2 weeks), or in its second week (monthly; the pay-per-view is the fourth week's Sunday). Among the day's matches the candidates are those already about a title that has a champion, in a form that fits (two people for a singles title, two against two for a tag team title); which one is taken changes week by week. The champion goes on side 0 against the month's number one contender for that title (the contender rows, the game's seven titles), else against the person the game booked on the other side. The card gets flags 01; a contender kind is taken off. A day that already has a title match is left alone (so a reload does not make a second one).
- **Seen** (hidden runs, new saves, the day simulated, Direct3D 12):
  - the pages by scripted pad: RAW set to EVERY WEEK / SHOWN and a custom show to MONTHLY, the file written (`port/out/proof/show_matches/`);
  - RAW with `weekly,shown`: match 1 became a United States title match, the champion against the booked challenger (flags 01), simulated, the champion kept the title; the main event got the "#1 contender's" label and its winner went into the WWE title's row;
  - a custom show (NXT on Monday, base RAW) with `weekly,none`: the same title match; the main event lost its contender kind and no contender was made.
- **Not seen:** a title match against the month's number one contender (needs a later week with a row filled); the turn of the weeks (monthly, every 2 weeks) and the belts' turn over a month; a tag team title match; SmackDown and Superstars; any of it played, not simulated; the pay-per-view after a month of weekly title matches; with EDIT CHAMPIONSHIPS' belts changed (the contender rows are read by the game's own seven titles only).

### 23.1 A simulated month with the match settings (24 November 2026)

One hidden run, a new save, `raw=weekly,shown` and `smackdown=biweekly,none`, every match simulated through the pay-per-view into the next month:

- RAW had a title match every Monday, a different belt by the week: United States, the tag team title (the champions against the booked team), the WWE title **against the month's number one contender** (the contender won: the holder changed), the WWE title again the week after (the new champion against the old one, who won it back), and the United States title on the next month's first Monday.
- SmackDown had its title match in the month's first and third week only; its contender matches lost their kind, and its titles' contender rows stayed empty.
- The contender rows filled from RAW's shown contender matches (WWE, United States, Divas, the two tag team rows), and the pay-per-view booked its six title matches as before - the United States and tag team challengers were the rows' contenders; SmackDown's titles, with no contender, still got a challenger from the game. The rows were cleared after the pay-per-view.
- The page's help now follows the cursor's row.
- The log's error lines (925, memory allocation refusals) are the same number as in the earlier month run without these settings.
- Not seen: MONTHLY; Superstars; a custom show over a month; anything played; with EDIT CHAMPIONSHIPS' belts changed.

## 24. Stage (c): pick the winner (24 November 2026)

The user's item 7. In the hub's match list, **LB or RB held as SIMULATE (X) is pressed**: the left or the right side of the match wins the simulation. X alone is the game's own result. The game is given X without the shoulder buttons.

- How: `sub_825AE520(this, show type, week, match, winner's slot, loser's slot, r9)` writes a match's result into its card (the winner's side the winning place, the loser's the losing one). A simulated match comes through it with the game's pick; our hook turns the two slots when the picked side is not the winner's (`ExtraUniverseSimPick`, good for 5 seconds, one match). The after-match passes read the card as usual, so titles, contenders and points follow the picked result.
- Seen (one hidden run, a new save, RAW, scripted pad): four matches simulated with LB, RB, RB, LB - three results turned (a tag team match among them), one was already the picked side's; each card's finishing places agree with the pick.
- Not seen: a picked title match changing the holder (it goes through the same card, as in section 22); a match with three sides or more (the pick is left or right only); the 30-man form (left alone); a real pad or keyboard; and nothing on the screen tells the player about LB / RB yet - the hub's button bar is not mapped.

### 24.1 The hint in the hub's button bar (24 November 2026)

The user's choice: the control stays LB / RB + X, and the button bar says so. While MATCHES is open the bar shows "LB/RB + X: PICK WINNER" after the game's own prompts (`port/out/proof/pick_winner/button_bar_hint.png`, hidden run).

- The bar is group 84 of the layout at the hub root's +52: the buttons' pictures ("smartmenu_a" ...), and one text sprite "font000_button" that has no string of its own - the game draws its prompts through it. Ours is a copy of that sprite with a string, added to the group's set (found by the set record whose sprites are the group's). **That sprite is right-aligned: its x is where the text ends** (405 for ours; test aid `SVR2011_TEST_EDIT_HINT_X`).
- What did not work, for the next reader: the label "SIMULATE" is string 487, but the bar never asks the string function for it while the hub is up, so overriding the string changes nothing; the sprite and its set hold no string to append to.
- Test aid `SVR2011_TEST_UNIVERSE_FIND_STRING=<text>`: logs the string ids (0-40000) whose text holds it.
- Known limits: the hint is shown whenever MATCHES is the open item, also on its SELECT MATCH / CUSTOM MATCH step (the game's own bar already shows SIMULATE there); seen on Direct3D 12 at 16:9 only - other aspect ratios and Android's touch bar are not checked; a keyboard player sees "LB/RB" (the pad's names), not their keys.

## 25. CREATE (the user's request, 24 November 2026) and typed names - notes, nothing built

The user: a CREATE heading above EDIT UNIVERSE under MY WWE, with rows that make new things. Approved rows and order: CREATE SHOW, (Edit Divisions), CREATE RIVALRY, CREATE BELT with the own-belts work (section 20), CREATE PAY-PER-VIEW with brand-exclusive pay-per-views, CREATE DIVISION and CREATE TOURNAMENT with their stages. No cut-scene, tag team or match row. **Names are typed in the game: no list of ready names, and no CREATE row ships without typing.** A created belt may start vacant; the page says a vacant belt waits for a tournament (the game never crowns one, section 19).

The game's name-entry screen (its on-screen keyboard; the port's PC typing already feeds it, `keyboard_typing.cpp`), from reading the code:
- It is a task object of 1680 bytes with the keyboard object inside it at +308. `sub_82721620(r3, r4, r5, .., r8)` makes it: nothing when such a task is already in the task manager, else it allocates, builds it with `sub_82721478(obj, r4, r5, -1, r8)` and adds it to the manager.
- Its one direct caller (`sub_8271AA10`) is a Create A Superstar page's own method and passes a kind of name from that page; other screens reach it through virtual calls, so what the hub's TEAMS page passes is not readable from the calls.
- Test aid: with `SVR2011_TEST_UNIVERSE_LOG` a log-only hook prints each opening's arguments, caller and the guest stack's return addresses. Next: a run into MY WWE -> TEAMS (and the Create A Superstar NAME keyboard) to read them, then try the call from EDIT SHOWS.

## 26. Stage (d): Edit Divisions - design from the code (nothing built)

The user's item 1: per brand, who goes after the world title and who after the secondary title. A second page inside EDIT CHAMPIONSHIPS.

- The game's own rule is one function: `sub_828BD9D0(person, title, mode)` answers whether a person may go after a title (the women's titles for women only, the cruiserweight title by weight; everything else is open to everyone). The Universe side asks it when it lists a title's contenders (`sub_825AF0F0`, together with "the person is of the title's brand"), in `sub_825AFFD8` and in the booking job (`sub_825C9F98`); the other callers are title screens outside Universe.
- So a division is one more "no" there, for callers in the Universe code only: a person set to MID-CARD is refused for a title of the world class, one set to WORLD for a title of the mid-card class (the class from the belt table, section 19). BOTH is the game's own.
- The page: the Universe's people (the save's places) by brand with a value each - BOTH / WORLD / MID-CARD; women and the tag team classes have one title each and no choice. Names from the roster records. Stored in `Saves\.universe\extra_divisions.txt`, a line a person.
- To check in runs: that the rankings screen and the points per class (which do not ask this function) still read sensibly - the rankings screen lists by points, so a mid-carder may still show in the world ranking until Edit Rankings (stage e) deals with it; that a champion set to the other division keeps the belt until beaten.

## 27. Rendering's review of the texture overrides; Edit Divisions as built (24 November 2026)

**The review's fixes** (textures.cpp, texture_packs.*):
- An override set, changed or cleared always takes a new slot for the texture (frames in flight sampled a resource not filled yet). One slot per change.
- `KeepHashes(area)` is gone: `KeepSize(width, height)` keeps a short list of exact sizes and `HashFor` checks it. Registered at install whenever the option is on (before, only when the plan at start had a show with pictures - a show added later in the editor came after the hub's logos were first uploaded, unhashed).
- Pad pictures' sizes look in the overrides only; no lock on uploads while no override was ever set; the sampler tests the replaced count.
- **Sizes measured** (texture hash log, hidden runs): RAW's, SmackDown's and Superstars' hub logos 256x128 and panels 512x128 - the two sizes in the list. The calendar's stand-in tiles are not one size: `cale_dummy` 256x128, `cale_ex` and `cale_Noc` 256x256 (a size 30 of the hub's own textures have; the other five not measured). So **one calendar stand-in for now**: the first custom show with a `calendar.png` shows it, a second one gets its base show's tile. More when the sizes are settled with Rendering. The menuSD variants of the logos are not measured (no run at that picture size).
- There is no loading-picture override in the code.
- Seen after the fixes: a SmackDown-based custom show on its day - its logo and banner on the hub, its calendar tile on the SCHEDULE page (`port/out/proof/review_fixes/`).

**Edit Divisions** (stage (d), the user's item 1): EDIT CHAMPIONSHIPS' last row DIVISIONS opens a second page - the roster's names (the roster's order, 175 in the test save) with BOTH / WORLD / MID-CARD each, left / right changes it, written at once to `Saves\.universe\extra_divisions.txt` (`<id>=<world | mid-card>`). The rule: section 26's hook on `sub_828BD9D0` for callers in the Universe code.
- Seen (hidden runs): the page by scripted pad (`port/out/proof/divisions/`), the file written; a simulated Monday with five people set - the contender list asked 40 times and was refused for the wrong class each time, and RAW's main event (the WWE title's contender match) was booked with two other people than in every earlier run of that save.
- Not seen / limits: only the contender list's caller (`825AF1CC`) showed in the log - the booking job's own call and `sub_825AFFD8` did not come up in one Monday; a plain match "about" a title (not a contender or title match) still had a person of the other division; the list is not by brand and lists women too (the setting does nothing for them); a champion set to the other division; the rankings screen (stage e); real pad / keyboard.

**The button bar's hint** (24.1): it should show only while the bar offers SIMULATE, and still shows on MATCHES' SELECT MATCH step where the bar has no X. The bar's button pictures' records do not differ between the two (logged); what the game uses to show X is not found yet.

**The name-entry task** (25): `sub_82721620` is called once at start-up (from `8271AAD0`, small numbers as arguments), so it makes a long-lived task that has the keyboard inside it, not "the keyboard being opened". Opening is a method of that task - still to find.

### 27.1 Later the same day: the hint's gate, the keyboard search (reading only)

- **The hint** is now shown only on the match list: MATCHES' own two rows (the hub's group 6: rows 7 / 8, their selected bars 9 / 10, texts 16 / 17 - the same shape as MY WWE's group 10) have neither selected bar shown while the cursor is in the list. From a dump of the group, not yet seen in a run.
- **The keyboard, corrected.** The class at `0x8274A310` (constructor; it polls the keystrokes) is the game's USB-keyboard **device**, a kind-3 input device built on a common base (`sub_82747888(this, 3, ..)`), and `sub_82721620` makes the task that holds it, once at start-up - so section 25's "name-entry task" was the wrong thing. The on-screen keyboard screen is whoever asks that device for keys while it is open. The caller at start-up is a method of an object in `0x8271A000`-`0x82722000` (about 150 functions; `sub_8271A320` is its per-frame update, `sub_8271AD90` -> `sub_8271AA10` made the task with a "kind" from the object's +44: 3, 4, 5 or 7) - a candidate for the screen itself, not proven.
- The cheap way to settle it is one run with the Create A Superstar NAME keyboard open and a log-only hook on the device's poll (`sub_8274B0A8`) printing the guest stack's return addresses: the frames above it are the screen's update, and its object is the thing to open. No probe of unknown memory: the stack walk stays inside the stack.

### 27.2 256x256 in the kept sizes: the measure Rendering asked for

Rendering chose 256x256 in the exact list (all the calendar stand-ins back, section 27's one-tile limit gone), after a measure. The texture perf line now ends with the content hashes done at upload and their time. Two hidden runs of the same route (the hub, a played match of about 20 s, back to the hub; a new save; the option on), with and without 256x256 kept (`SVR2011_TEST_EXTRA_NO_256`):

| | uploads | content hashes | their time, whole run | busiest 5 s |
| --- | --- | --- | --- | --- |
| 256x256 kept | 2034 | 145 | 1.97 ms | 60 hashes, 0.83 ms |
| not kept | 2065 | 46 | 0.50 ms | 11 hashes, 0.06 ms |

About 1.5 ms more over the whole run and under 1 ms in the match load's busiest five seconds - inside the 2 ms a load that was asked for. One run each, on a PC with other work going on.

- Seen with it: the SCHEDULE page with three custom shows, each with its own calendar tile (`port/out/proof/review_fixes/calendar_three_custom_tiles.png`).
- The hint's gate (27.1) seen for the "no" case: no hint on MATCHES' SELECT MATCH step (`port/out/proof/pick_winner/no_hint_on_select_match_step.png`). On the list itself it was last seen before the gate went in.
- Still unmeasured: the other five stand-ins' sizes (a fourth custom show with a calendar picture uses the first of them), the menuSD variants.

### 27.3 The hint's gate, right this time; the keyboard found on TEAMS

- **The gate of 27.1 was wrong**: it hid the hint on the match list too (Main's check caught it - run C's "no hint on SELECT MATCH" would have passed a gate that hides it everywhere). A log of MATCHES' rows in both steps showed what does differ: the rows' bars are the same, but **in the list the game dims CUSTOM MATCH's text (sprite 17) and keeps SELECT MATCH's (16) at full colour**. The gate is now that. Seen in one hidden run, both ways: the hint after SIMULATE on the match list, none on the SELECT MATCH step (`port/out/proof/pick_winner/hint_on_match_list.png`, `no_hint_on_select_match_step.png`).
- **The keyboard.** The hub's MY WWE -> TEAMS page opens the game's on-screen keyboard to rename a team (`port/out/proof/keyboard/hub_teams_keyboard.png`: the field with the name, "LEFT 7", the key grid). `sub_82721620` is not called then: it only builds the menu helper task at start-up (the task holds the keyboard widget, section 25 / 27.1 - the widget is the on-screen keyboard after all, as `keyboard_typing.cpp` treats it).
- The helper task has small functions round it (found by the task's tag `HMCl`): log-only hooks on eleven of them (`SVR2011_TEST_UNIVERSE_LOG`, registers only, once per caller). When the TEAMS keyboard opened, one call came 33 ms before it: `sub_82721AB8(0, tag, 0x80)` from `0x827310C0` - inside the text-field code (`sub_82730110` is the field's insert, hooked by the lobby chat). So **a text field object opens the keyboard**; the function round `0x827310C0` and whoever calls it from the TEAMS page are the next thing to read.

## 28. Typed names: what opens the keyboard, and a trial (24 November 2026; built, not run)

- The game's text-field code opens the on-screen keyboard: `sub_82731028(field, mode)`, reached from `sub_827319B0(name-input wrapper, parameters)` - the general "ask for a text" call (eight callers in the game).
- The hub has a small name-input object of its own for TEAMS' "rename a team" (class round `0x82488A08`; built by `sub_82488B28` from `sub_8246DC20`, gone in `sub_82488BB8`): its text at +80 (65 bytes), the wrapper at +160, and `sub_82488C98(this)` - 45 lines - clears the text, fills the parameters (the buffer, 64 bytes, 21 characters) and calls `sub_827319B0`. `sub_82488F40` is the state that calls it.
- **The trial**: on a custom show's page in EDIT SHOWS, Y calls `sub_82488C98` on that object (`ExtraUniverseTypeStart`, from the pad hook with the context saved and put back); while the keyboard is up the port leaves the pad alone; when it has closed, the text at +80 becomes the show's name (`name=` in the manifest, written on leaving the page). Hooks on the object's making and going keep its address.
- To learn from the first run: whether the object is there while the cursor is on EDIT UNIVERSE; whether the hub underneath reacts to the pad while the keyboard is up (the TEAMS page is not in its waiting state); whether a team gets renamed.

## 29. Stage (e): Edit Rankings - design from the code (nothing built)

The user's item 2 (and 11: each show its own rankings, after this).
- A superstar's rank for a title is points in the title's class (0-998; UNIVERSE.md 3.1), and a title's holder reads 1000. `sub_825B7040(entry, title, value)` writes the points for the title's class into a superstar's entry; `sub_825B7660(id)` looks to be the id's entry.
- The game's own ranking list: `sub_825B0888(this, title, out, max)` - singles titles through `sub_825AF2B8`, which takes the title's contenders from `sub_825AF0F0` (the function Edit Divisions' rule is asked from: **so the rankings screen already follows the divisions** - the 40 refusals of section 27's run came from there), then fills a record a person (36 bytes: the id at +4, the rank value at +28, the points at +32). `this` is only used for `this + 4` = the Universe block.
- The page (a third page in EDIT CHAMPIONSHIPS, or its own row - to settle with the user): pick a title, the game's own list for it (asked from the pad hook, like the top picture's objects), move a superstar up or down - by giving them one point more than the one above / one less than the one below, never the champion's 1000.
- First run for it is log-only: the list's records for one title beside the rankings screen's picture, and `sub_825B7660`'s answer for two ids.
- Item 11 (a show's own rankings) then needs a second set of points per custom show in the side file, swapped in like the cards - not designed yet.

### 28.1 The trial's two runs: not there, then a crash

- Run 1: Y did nothing. The hub's name-input object is not made with the hub; the game makes it at the moment a team is renamed. No team was touched.
- Run 2: the trial made its own object with the game's maker (`sub_8246DC20`, no arguments: 272 bytes and the constructor) and called `sub_82488C98` on it - **the test game crashed** inside `sub_82731028` (called through `sub_827319B0`), writing near address 0. The object's wrapper at +160 has a pointer at +16 (the object's +176) to the big text-field object (the one with the insert function `sub_82730110`), and a bare object has none: the maker is one case of a larger "make a part of a screen by its number" function (`sub_8246DF30`), and the game's menu code attaches the text field after it.
- So the trial is **off for players**: Y only works with the test switch `SVR2011_TEST_EXTRA_TYPE`. Nothing typed in the game ships yet.
- Two ways on, both reading first: (a) let the hub start its own rename flow (the menu code then builds and wires everything) and take the text at the point where the game would write the team's name, skipping that write; (b) find what the menu code puts at +176 / +180 and do the same. (a) uses more of the game's own path and is the one to try first: find the TEAMS page's "rename" step and the function that stores a team's name.
- The capitals fix for a custom show's name is in the same build; not caught in a shot yet (the ticker was on its match lines in the shots looked at).

### 29.1 The ranking list's records, from a log of the game's own calls; capitals seen

One hidden run (a new save, "Halloween Havoc" on Monday), the hub's RANKINGS opened:
- The rankings screen asks `sub_825B0888(this, title, out, 50)` once a title (0, 5, 12, 11 on RAW's page) and gets **the number of records back** (28, 28, 7, 8). A record is 9 words: five ids (`0x200` none; one for a singles title, the team's for a tag team title), the number of ids, the rank value (1000 for a champion, 2000 for tag team champions), and the points twice (now and at the last snapshot - equal in a new save).
- The list comes **champion first, then by the rank value downward** - so "move up one place" is "one point more than the one above", as section 29 has it, and the champion's line is not movable.
- The screen-maker `sub_8245A0A8` was not called once in this run (hub, rankings, the superstar select): it is not how those screens are made, so the name keyboard's screen (1316) is asked for some other way - still to read.
- **Capitals**: the ticker wrote the show's name as HALLOWEEN HAVOC (`port/out/proof/capitals/ticker_name_in_capitals.png`; the stored name is "Halloween Havoc"). The banner bar is the show's own picture, no text. A match screen with the show's name was not reached in this run (the route stopped at the superstar select).

### 29.2 Edit Rankings as built, and its first run

EDIT CHAMPIONSHIPS' tenth row RANKINGS opens the page: TITLE (left / right: the singles titles of the belt table), then the title's ranking as the game lists it (`ExtraUniverseRanking`: the game's own `sub_825B0888` called from the pad hook with a stand-in `this` of 8 bytes that points at the Universe block) - CHAMPION on the holder's line, the rank value on the others. On a line, right moves the superstar up one place and left down one: `ExtraUniverseRankSwap` swaps the two neighbours' points for the title's class in their entries (a place from `sub_825B7660(id)`; a tie is put one point apart), never with the champion. Singles titles only.
- Seen (one hidden run, a new save): the page opened with the WWE title's 28 lines - no crash on the stand-in; SHEAMUS moved above EDGE and the list, asked again from the game, came back in that order; a second "up" against the champion did nothing; "down" put EDGE back above (`port/out/proof/divisions/rankings_page_first_run.png`).
- A fault that shot showed, fixed after the run and **not re-shot**: the number column printed the record's second number - the rating at the last weekly snapshot - so a moved superstar showed the old figure (2 SHEAMUS 833 above 3 EDGE 847). It prints the rank value now, the number the list is ordered by.
- Not seen: the title changed on the page (pressed in the route, not looked at); the game's own RANKINGS screen after a move (it asks the same function, so it should agree); the mid-card and women's titles; what Monday's weekly snapshot and a month change make of swapped points; real pad / keyboard.
- **The keyboard, one step on**: with a log on the game's "ask for a text" call, the hub's TEAMS rename came through `sub_82731E40` (one of that call's eight callers; return address `82731F24`), called from hub code at `824A4E60`, with its own object. That is the path to read for typed names - not the name-input object of section 28.

### 29.3 Edit Rankings, second run: the column, and the game's own screen

One more hidden run (a new save): SHEAMUS moved up one place on the page.
- The number column prints the rank value: 2 SHEAMUS 847, 3 EDGE 833 (`port/out/proof/divisions/rankings_page_fixed_column.png`).
- **The game's own RANKINGS screen agrees**: RAW -> WWE CHAMPIONSHIP shows CHAMPION JOHN CENA, #1 CONTENDER SHEAMUS, 2 EDGE (`game_rankings_after_move.png`); its list calls in the log have the two in the new order, with the old snapshot figure beside the new value - which is what its "last week" arrows are drawn from.
- Still not looked at: the title changed on the page (pressed, no picture checked); the mid-card and women's titles; the weekly snapshot and a month change after a swap; real pad / keyboard.

### 28.2 The TEAMS page's own three steps, and the trial rebuilt on them (built, not run)

The hub's TEAMS rename is a small state machine in the page itself (`sub_824A4D78`, its step at +292):
1. make a text-input object: 108 bytes (`sub_82150000`) built by `sub_82730EC8(obj, 53)`, with the page's heap made current round it (`sub_8269A178(page)`, `sub_8269A478()`, `sub_8269AC60(heap)`), then one word copied into the part the object points to at +20;
2. when `sub_82356128(obj)` answers ready: `sub_82731E40(obj, -1, 1, the team's name now, buffer, 128, 23, 0)` - the keyboard opens over the buffer;
3. each frame `sub_8272D4C8(obj)`: 1 = the text is in the buffer (the page stores it with `sub_828C03B8(team, buffer)`), 2 = cancelled; then the object is ended by its first virtual function `(obj, 1)`.

The trial (`ExtraUniverseTypeStart` / `ExtraUniverseTyped`, section 28) now does these steps itself from the pad hook, with a buffer of its own in guest memory, the hub's root object standing in for "the page" when the heap is asked for, and 21 characters. The name-input object and its hooks of 28 / 28.1 are gone. Still only with `SVR2011_TEST_EXTRA_TYPE`.
- What a run must show: that it opens, that the typed text comes back, that the hub underneath does not also act on the pad while the keyboard is up, and that nothing is left behind after it closes.

## 30. Stage (f): up to 8 matches a show, 10 a pay-per-view - design from what is known (a first test switch built, not run)

The user's item 10, first half. The numbers are the game's own room: every show type has four **added match** cards beside its regular ones (UNIVERSE.md 3 and 4.4: RAW 4 + 4, SmackDown 4 + 4, Superstars 3 + 4, the pay-per-view 6 + 4), and the list the menus use (`sub_825ABCB0`) already holds up to 8 rows: the regular cards, then each added card whose state is not 0, put in after the place its +6 names. The game itself never fills them (never seen filled in any save or run).
- So more matches = our own cards (section 22's writer) in the added slots, written once the game has booked the day - the same moment as the match settings of section 23. The result writer goes by the list's row, so a simulated or played added match should end like any other.
- The first thing to see is whether the hub shows and plays a fifth match at all. For that: the card writer and its test aid now reach the added slots (`ExtraUniverseCardAt` tables 11 RAW, 12 SmackDown, 13 pay-per-view, 14 Superstars; `UniverseCard::after`), so `SVR2011_TEST_UNIVERSE_OWNCARD=11:0:0=0,5,00/1,<id>/0,<id>/1` puts a fifth match after RAW's fourth.
- To settle with that run and the next: the hub's list with more than four rows (it scrolls from the fourth in the shots so far); the match's line in the ticker and its picture; that the added block is cleared with the next show (the doc says the booking clears it); the pay-per-view's seventh.
- Then the setting: a MATCHES row on a show's page (the game's own number, up to 8; a pay-per-view up to 10) and who is in the extra matches - people of the show's brand who are not on the card yet, taken in rank order from the game's ranking lists (section 29), singles and tag in turn. That part needs the user's word on what the extra matches should be.

### 28.3 Typing works (one hidden run, the test switch on)

EDIT SHOWS -> the custom show "ECW" -> Y: the text input was made, the "ask for a text" call opened the game's on-screen keyboard, the scripted typing put "Nitro" in, ENTER closed it, the port got the text back, ended the object, and on leaving the page the show's manifest had `name=Nitro`; the page and the list show NITRO (`port/out/proof/keyboard/show_renamed_by_typing.png`). No crash, no error; the save's seven teams are unchanged in the log; the page under the keyboard was where it had been left (the hub did not act on the keys). The hub's root object does stand in for "the page" when the heap is asked for.
- Not seen: a picture of the keyboard itself in this flow (the shots looked at are after it); CANCEL (B) and an empty text; the 21-character limit; a real pad or keyboard; typing twice in a row; what the starting text looks like in the field.
- Still behind `SVR2011_TEST_EXTRA_TYPE` until those are looked at and the page says how to rename (a row or a help line).

### 30.1 A fifth match: the first look

One hidden run (a new save, RAW, the option on): our card in RAW's first added slot, "after" the fourth.
- The hub's list has five lines and scrolls to it; the ticker counts it; SIMULATE on it went through the result writer as match 5 of the show and the card is finished with its finishing places (`port/out/proof/more_matches/fifth_match_listed.png`).
- **The last line is always the MAIN EVENT**: put after the fourth, ours took that title and the game's own main event became an ordinary line. So extra matches go in **before** the show's last regular card ("after" = the regular count less two), and the game's main event stays the main event.
- Not seen: a fifth match played; the next show clearing the added slot; six to eight; the pay-per-view's.

---

*24 November 2026, the storage rule: the pictures this file names under `port/out/proof/` are gone for the merged stages (top picture, cards, show matches, pick the winner, divisions, rankings, the review fixes, capitals) - they were shown to the owner and to the coordinating chat when made. Pictures of open stages are kept in the Universe kit on E: (`proof/keyboard`, `proof/more_matches`), and new ones go there.*

### 30.2 MATCHES as built, and the first runs of it and of the typing way-in (24 November 2026)

**MATCHES**: every show's page has the row (GAME'S OWN / 5 / 6 / 7 / 8); EDIT SHOWS lists a fourth stock entry PAY-PER-VIEW whose page has only MATCHES (GAME'S OWN / 7-10); stored as a third field in `extra_matches.txt` (`raw=pay-per-view,game,8`). `ExtraUniverseFillMatches` (from the pad hook, once a day, when every regular card is booked and the first added slot is empty) asks the game's rankings of the brand's world and mid-card titles, takes the superstars who are not on the card line by line, and writes the added cards: one on one, then a tag team match every other one, no title, kind 1 / 2, "after" = the regular count less two.
- Run (a new save, RAW set to 8): four added matches made; the hub's list shows eight, ours as MATCH #4-#7 and the game's last match still last (`KITmore_matches\eight_matches_tag_team.png (the later run's; the first run's picture is gone)`); one of them simulated and finished.
- **Wrong in that run: the tag team rule.** The two-against-two cards were written with rule 13, my reading of the numbering - the hub labels that card TRIPLE THREAT. So 13 is a triple threat rule; the plain TAG TEAM number is still to find (next try: 5, by the test switch `SVR2011_TEST_EXTRA_TAG_RULE`; the label on the screen decides). Until it is found the tag part must not ship.

**Typing** (the switch on): the keyboard came up from a custom show's page (`KITkeyboard\keyboard_from_edit_shows.png`); B cancelled it and the name stayed. Two faults seen:
- **The press that closed the keyboard also reached the hub**: after the cancel the game was back on the main menu. On the frame the typing ends the port now gives the game an idle pad (as it does until the button is let go). Fixed in the code, not seen in a run yet.
- The field started empty ("LEFT 20" after one letter): the text to start from is not shown, so the name is typed anew, not edited.
- Not reached in that run (the hub had been left): more than 21 characters, typing twice.

### 30.3 The second runs

- **The tag team rule is 3.** From the rule table in `docs/MATCH_TYPES_RESEARCH.md` (0 single, 1-2 single with managers, 5-6 tag team with managers, 0x0D triple threat), and seen: the hub labels our two-against-two card TAG TEAM, with the four superstars' pictures (`KITmore_matches\eight_matches_tag_team.png`). RAW with 8: MATCH #4 one on one, #5 one on one... the list as made: one on one, tag team, one on one, tag team, then the game's own last match.
- **Typing: the pad is the open problem.** The fix of 30.2 changed nothing: a cancel with B still left the hub. So it is not the closing frame - **the hub's left menu acts on the pad the whole time the keyboard is up** (in the game's own TEAMS rename the focus is in the team list and the page is in its waiting state, which is what keeps the menu still). Typing from a PC keyboard goes through the game's keystroke path, which the hub does not read - that way worked (28.3). With a pad, d-pad, A and B reach both.
  - Ways on, all reading first: find the hub's own input step and hold it back while the keyboard is up; or find the hub's "who has the pad" state and give it to the right panel with the TEAMS page parked in an idle step of its rename state machine.
  - Until then typing stays behind its test switch. Not reached again: more than 21 characters, typing twice, the starting text.

### 30.4 A month by the calendar: the weekly shows hold, the pay-per-view crashes

One hidden run (a new save; RAW 8 and the pay-per-view 9 from the file; SmackDown set to 6 **on the page by the scripted pad** - the file had `smackdown=pay-per-view,game,6` after it): then SCHEDULE, the cursor on the month's pay-per-view, "simulate up to the selected date".
- **The weekly shows held for the month.** Every Monday RAW got its four added matches (days 84, 91, 98, 105), every Friday SmackDown its two (88, 95, 102, 109) - so each show's added slots were empty again when its next day came (the game clears them), and the game's own "simulate everything" wrote a result for each added match like any other (six results a SmackDown).
- **The pay-per-view crashed the game.** On day 111 the three added matches were written, and at the first match's result the game's after-match pass crashed: `sub_825B1C90` called from `sub_825B4E38`, return address `825B1CCC`, reading near address 0. Every regular match of a pay-per-view is a title match; ours carry no title (255) - the likely cause, not looked at yet.
- So **the pay-per-view is not filled** and its entry is not in EDIT SHOWS' list; both only with the test switch `SVR2011_TEST_EXTRA_PPV_MATCHES`. "Up to 10 a pay-per-view" is not done.
- Still not seen for the weekly part: 5 and 7; Superstars; a custom show; an added match played; the MATCHES row's picture on the page.

### 30.5 An added match played

One hidden run (a new save, RAW at 8, the lose test aid): the list's fourth line - one of ours, a TAG TEAM match - was played to its end in RAW's arena (rule 3, four superstars and the referee), the result went through the played path of the result writer as match 4 of the show, the added card is finished with its finishing places and the played flag, and the game went back to the hub. No error.
- With all four added cards put "after" the same place, the list shows them in the reverse of the order they were made (the last made comes first). Harmless; noted.
- Not seen: Superstars and a custom show with more matches; 5 and 7; real pad / keyboard.
- Unexplained: after that played added match its card's title field (+1) read 5, where the port had written 255 (no title). Not followed up; the result writer is the one place known to write to a played card.

### 30.6 The pay-per-view's crash: read, not run (24 November 2026)

From the code alone:

- A show's match count (`sub_825AC908`) is **the regular table's size** (RAW / SmackDown 4, Superstars 3, the pay-per-view 6 - the show record's +4, set by `sub_825ABAD0`) **plus every added card in use** (its +3 not 0; up to 4).
- A show's match list (`sub_825ABCB0`) is made in a buffer of **8 rows** of 12 bytes (card, index, added or not): the regular cards in order, then each added card in use put in after place "after" - but only when "after" is below the rows made so far and "after" + 1 is below 8; rows pushed past the eighth are lost.
- "Row i's card" (`sub_825AC5D0` -> `sub_825ABE98`) returns **no card** for a row at or past the list's length, or past 8.
- The after-match pass's "is every other match played" loop (`sub_825B1C90`) walks the **count** and reads each row's card without a check. With 6 + 4 = 10 the ninth row has no card: the crash seen (lr 825B1CCC, a read near 0).
- So the weekly shows hold by arithmetic (4 + 4 = 8, 3 + 4 = 7) and the pay-per-view cannot have more than **2** added matches (8 in all) as the game stands. `ExtraUniverseFillMatches` now stops at 8 rows; the pay-per-view stays behind `SVR2011_TEST_EXTRA_PPV_MATCHES` until a run shows it.
- A second trap of the same kind, not hit: an added card whose "after" is not below the rows made so far is counted but not listed - the same read of no card, on any show. Ours go after place regular - 2, which is always there.
- **More than 8 rows** (10 a pay-per-view, stage (i)'s 12 / 24) needs the list itself made longer: `sub_825ABCB0` fills a buffer its callers own (96 bytes on their stacks, as in `sub_825ABE98`), with the 8 written into its loops. Every caller would have to be given a longer list, or the three functions (count, list, row's card) replaced by the port's own for a show with more - a job of its own, to be read before it is promised.
- No sign that the title field's 5 (30.5) has anything to do with it: none of these functions writes to a card.

### 30.7 Typing with a pad: where the reading stands

- The game's keyboard takes the pad through the game's own pad reading - the same reading the hub's left menu gets - so the port's pad hook cannot give one an idle pad and the other the real one. Only keystrokes (a PC keyboard) have a path of their own.
- Not found by reading: the hub's own input step. The hub pages share a base (`sub_8248A750` makes it, `sub_8248A7F0` ends it; twelve pages), and TEAMS' modes are reached through its function table (`sub_824A4EE0`, no direct caller), so the way from the hub's update down to the left menu goes through tables in the game image, which is not readable here as plain data. `sub_8248AB10` / `sub_8248ABF0` (called first in TEAMS' modes) are the message box and its answer, not a focus switch.
- What one run with a log could give: the hub root's and the left menu's function tables read from the running game (known, mapped objects), so that the menu's step can be named and held back while the keyboard is up.

### 30.8 The two runs after the reading (24 November 2026)

- **The pay-per-view with 8 matches held.** One hidden run (a new save; RAW 8 and the pay-per-view 8 from the file, SmackDown 6 by the scripted pad; `SVR2011_TEST_EXTRA_PPV_MATCHES`), "simulate up to the selected date" on the month's pay-per-view: on day 111 two added matches were made (one on one, tag team), the result writer wrote **all eight results** (show type 5, matches 0-7) and the game went on into the next month (RAW day 112, 119, SmackDown 116) - no crash, no error. Lines kept: `E:\SvR2011 Work\universe\proof\more_matches\ppv_8_results.txt`. Not seen: the pay-per-view's list on the hub's screen with 8 rows; an added pay-per-view match played; 7.
- **The typing log did not name the hub's input step.** The run logged the hub root's function table and words in three states - the left menu in charge, inside a page's list, the game's keyboard up. The root (table `8205F030`: `8271DD98`, `827205C8`) is a sprite task: between the states nothing differs in it or in the objects it points at but ticker and help text. Who has the pad is kept somewhere else - in the hub's own object (the one `sub_82486188` builds), which the root does not point at.
- Next, one run: test aid `SVR2011_TEST_IMAGE_DATA=<file>` writes the image's data (82000000-82150000, mapped pages only) to a file in the kit once. With it the function tables of every hub class can be read off-line (the pages' table at `8201FE50`, their base's at `8201DFB8`, and the rest), so no further run is needed for tables. The file is game content: kit only, never the repository.

### 30.9 The pay-per-view's switch off; the combined run (24 November 2026)

- **In the code now**: the pay-per-view is filled like the weekly shows (8 rows at most: 2 added), its entry is back in EDIT SHOWS' list, and its MATCHES row offers GAME'S OWN / 7 / 8 (a higher number from an older file is shown and used as 8). `SVR2011_TEST_EXTRA_PPV_MATCHES` is gone.
- **One hidden run** (a new save; only `ppv=pay-per-view,game,8` in the file; twelve shows simulated one by one - the route of the first month test - to the pay-per-view's day; the debug build's hidden shots):
  - **The image data was written** (336 of 336 pages, 1.3 MB, `E:\SvR2011 Work\universe\image_data.bin` - kit only). Checked: the hub pages' table at `8201FE50` reads as functions, `sub_824A4EE0` at entry 16.
  - **The pay-per-view's day came with 8 cards**: the game's six (all title matches, kinds 20-26) and ours - one on one and tag team, no title, "after" place 4, so before the game's last card (`proof\more_matches\ppv_8_cards.txt`).
  - **On screen, the first rows only**: the hub's list on the pay-per-view (BACKLASH TONIGHT), the cursor on the first and the second match, the hint in the button bar (`ppv_8_list_first_rows.png`, `ppv_8_list_row2.png`). The list shows three and a half rows at a time; **the shots ended before the route scrolled on** (the twelve shows took about 70 s longer than planned), so rows 5-8 - ours and the main event in the last place - are **not seen on screen**. The route itself ran to its end (seven steps down, one up) with no crash and no error.
- A way to the pay-per-view's day that takes a minute, for the next look: none yet - the game wrote no save in that run. The harness waits 240 s for a route's end; this run got past that by giving the route in two parts (the second added to the run's input file after the first's end).

### 30.10 Typing with a pad: the hub's input gate, read from the image data (potential fix, not run)

With the image's data the classes can be followed by their function tables:

- **The hub** is the class with the table `8201EB10` (made by `sub_824958F0`, from `sub_8248C248`; 612 bytes). Its fields: +288 the open page's object, +292 the step of its leave / save-question flow (`sub_82495660`), +296 the step of its page-switch state machine (`sub_82493B98`, the table's entry 16 - the same place as a page's own step, `sub_824A4EE0` on TEAMS), +56 the left menu's item. `sub_82495180` makes the pages.
- (The class around `sub_82486188`, taken for the hub in section 28, is the WWE SHOP's - `online.cpp` hooks two of its functions.)
- **Every menu has an input receiver at +28** (the hub's table `8201EA88`, a page's e.g. `8201FDC8`): entry 1 `sub_823D6250` is its read of the pad each frame, entries 2 / 3 (`sub_823D4F18`, `sub_823D4FC0`) hand buttons and directions to the menu's own answers - on the hub entry 10 / 13 down and up, 18 choose, 19 back (`sub_82493660`: the sound, then the hub leaves).
- **The gate is the receiver's +224**: `sub_823D6250` clears the buttons and returns while it is 0; 1 becomes 2 on the next frame (a frame without input); at 2 it reads. Entry 4 (`sub_8274B098`) writes 0, entry 5 (`sub_82349D80`) writes 1. The hub's page switch calls entry 4 on the hub's receiver and entry 5 on the page's when a page takes over - that is what keeps the left menu still under the game's own TEAMS rename.
- **In the code**: a hook on the hub's step `sub_82493B98` (the hub in r3, every frame) writes 0 to the hub's gate (hub + 252) while our typing keyboard is up and 1 again when it is gone, only if it had been open. Typing stays behind `SVR2011_TEST_EXTRA_TYPE` until a run with the scripted pad shows: letters picked with the pad go into the field, the hub does not move or leave, B closes only the keyboard, and the menu answers again afterwards.

### 30.11 Typing with a pad: seen (24 November 2026)

One hidden run with the scripted pad only (a new save, three custom shows, `SVR2011_TEST_EXTRA_TYPE`; the debug build's hidden shots): EDIT SHOWS, the first custom show's page, Y.
- **The keyboard opened and the hub stood still**: "the hub's input held (its gate was 2)". With A, right, A, down, A, right, right, A the pad picked 6, 7, i, p on the key grid; START (the keyboard's ENTER) gave the text back - "67ip" - and the page showed SHOW 67IP. The hub's menu did not move and the hub was not left (`proof\keyboard\pad_typing_keyboard.png`, `pad_typing_name_set.png`, `pad_typing_log.txt`).
- **Typing twice, and B**: Y again opened the keyboard a second time; one letter, then B: "cancelled", the keyboard closed, the page still open with its name unchanged, the hub still there ("the hub's input back" both times).
- **The menu answers afterwards**: down / up on the page, B back to the list - the show listed as 67IP, written to its manifest - B back to the left menu, up / down there (`pad_typing_list_after.png`).
- To put right before players get "Y: RENAME": while the keyboard is up the panel behind it shows the game's own TEAMS list (our page's rows are off and the stock ones show through); the field starts empty, not with the show's name; more than 21 characters and a real pad / PC keyboard / touch are not seen.

### 30.12 The pay-per-view's list on the hub: ours are not in it (24 November 2026)

One hidden run (the route of 30.9 with the list scrolled to its end, 9 s a row, the last row held):
- The pay-per-view's day came again with its 8 cards (the game's six, ours two, "after" place 4, state 1).
- **On the hub the list has the game's six matches only.** After seven steps down the cursor stands on the WWE Championship match - the game's last card, the main event - with the Divas and World Heavyweight title matches above it: the game's cards 4, 5 and 6 in a row, **our two not between them** (`proof\more_matches\ppv_8_list_last_rows_ours_missing.png`). The first rows (30.9) were the game's 1-4. So on the pay-per-view our added matches cannot be seen, played or picked on the hub, though they get results when the show is simulated as a whole (30.8).
- On a weekly show the same cards are listed (30.3). What differs is not read yet. One lead from the code: the show record keeps its added table only when the week it was asked for is the calendar's week of the day (`sub_825ABAD0`'s last lines); the count and "row i's card" ask with the day's own week, the hub's list may ask for the pay-per-view with another one. To read: which caller of `sub_825ABAD0` builds the hub's list and what week it passes for show type 5; and what the hub does at the end of a pay-per-view whose two added cards were never played.
- **So the pay-per-view is back behind `SVR2011_TEST_EXTRA_PPV_MATCHES`** (filling and its entry in EDIT SHOWS; the row's 7 / 8 limit stays in the code). Not shipped until the list shows them.

### 30.13 Why the pay-per-view's list had no added matches: timing, not the pay-per-view (potential fix, not run)

Read after 30.12:
- Every list the hub's pages make of a show's matches goes through the same record, asked with the day's own show type and week (`sub_825AC908` the count, `sub_825AC5D0` a row's card, `sub_825AC9C0` / `sub_825AC640` from the MATCHES page - `sub_824967A8`, `sub_82497B38`, `sub_8249DE20`). The lead of 30.12 (another week for the pay-per-view) is wrong: with the cards there, the count is 8 and the rows are there.
- What was different in the runs of 30.9 and 30.12: **the match list was open when the calendar arrived on the day.** The hub builds the list at that moment; our cards were made in the pad hook's next tick (the log: made at 14:31:37.744, the route's "next show" a moment before) - after the list. In every run where our matches were seen in the list (30.1-30.5) the hub was entered, or the list opened, after the day had come. So the same must happen on a weekly show whose day arrives with the list open; it was not noticed because the walk to the pay-per-view used the game's own number on the weekly shows.
- **Potential fix**: the day's added matches are also made from a hook on the count itself (`sub_825AC908`, the first thing every list asks), so they exist before any list of the new day is built. The pad hook's tick keeps its call (a simulated run of days never opens a list); one of the two runs at a time.
- The pay-per-view stays behind `SVR2011_TEST_EXTRA_PPV_MATCHES` until a run shows its 8 rows. A short run can show the fix on a weekly show: RAW and Superstars with more matches in the file, the list open, RAW's matches simulated, "next show" - Superstars' list must have its added row at once.

### 30.14 The keyboard's leftovers

- **The page behind the keyboard** (potential fix, not run): the tick returned as soon as it saw the keyboard up, before drawing our page, so the game's TEAMS list showed through. It now skips only the pad handling.
- **The field starts empty** - open. The ask (`sub_82731E40` -> `sub_827319B0`) takes the starting text from the parameters' +8 into the keyboard object's +28, and the hub's TEAMS rename passes its text the same way we do (a plain pointer to the name, `sub_823692E8` = the team record + 80). Why ours is not shown is not found; the rest of `sub_827319B0` and the keyboard's own "open" are to be read.

### 30.15 The three runs after the fixes (24 November 2026)

- **A weekly show arriving with the list open: its added matches are in the list at once.** Superstars 5 from the file, RAW the game's own; the list open, RAW's four matches simulated, "next show": Superstars' list came up with five rows - MATCH #1, #2, #3 (ours, tag team), #4 (ours, one on one), MAIN EVENT in the last place (`proof\more_matches\next_show_list_open_top.png`, `next_show_list_open_end.png`). No run of the build before the fix on this route; the before-state is 30.12.
- **The pay-per-view's list has its 8 rows** (the same route as 30.12, `SVR2011_TEST_EXTRA_PPV_MATCHES`): the game's five title matches, then MATCH #6 (ours, tag team) and MATCH #7 (ours, one on one), then the WWE Championship match - the main event - in the last place (`ppv_8_list_rows_5_to_7.png`, `ppv_8_list_rows_6_to_8_main_event_last.png`). Our rows are headed MATCH #n where the game's show their title. So 30.13's reading holds: it was the moment the list is built, on every show.
- **The keyboard**: our page stays drawn behind it; and **the starting text is shown** - "Halloween Havoc", LEFT 6 (`proof\keyboard\pad_typing_page_behind_start_text.png`). The game's keyboard shows it as a selection: the first key typed replaces it (the name came back as "6"), which is why the shot of 30.11, taken after a key, looked empty. The game's own behaviour; 30.14's open point is closed.
- Still to see before either is switched on for players: the pay-per-view with 7; an added pay-per-view match played by hand; the end of a pay-per-view played match by match with ours in it; typing more than 21 characters; a real pad, a PC keyboard, touch.

### 30.16 Both on for players (24 November 2026)

Two more hidden runs, then the test switches came off:
- **A pay-per-view played to its end with ours in it.** At the pay-per-view's day (8 from the file) SIMULATE on each of the 8 rows in turn: eight results (show type 5, matches 0-7; two titles changed hands in the game's own matches), our two rows marked WON / LOST like the others, then the game's "next show" question and **RAW's day 112 with its own four matches** - the show closed as usual, no crash, no error (`proof\more_matches\ppv_8_simulated_one_by_one.png`, `ppv_8_next_day_raw.png`).
- **Typing at the limit.** With the pad, 25 presses of a key: the field stopped at 21 (LEFT 0), START gave back 21 characters. With a PC keyboard (the script's `type`), "Monday Nitro Live Tonight 99" came back as "Monday Nitro Live Ton"; the list shows MONDAY NITRO LIVE TON next to its base show without running into it (`proof\keyboard\pad_typing_21_limit.png`, `pc_keyboard_long_name_in_list.png`).
- **In the code now**: `SVR2011_TEST_EXTRA_PPV_MATCHES` and `SVR2011_TEST_EXTRA_TYPE` are gone. The pay-per-view is filled up to 8 and has its entry in EDIT SHOWS (MATCHES: GAME'S OWN / 7 / 8). On a custom show's page Y opens the game's keyboard for its name and the help's last line reads "Y: RENAME THE SHOW."
- Not seen, for the 2.2.7 test pass: the pay-per-view with 7; an added match of any show played by hand on a pay-per-view; a real pad, a real PC keyboard (the script's keys go the same path), touch / Android's own keyboard; other languages' key grids; a name of 21 capitals in the hub's ticker.

## 31. CREATE SHOW - design from the code (nothing built; 24 November 2026)

What is there already:
- EDIT SHOWS' last row NEW SHOW makes a show at once: a folder `Mods\Shows\my_show_<n>` with a manifest (`name=MY SHOW n`, `base=raw`), reread, and its page opened (`ExtraUniverseNewShow`). On that page: BASE SHOW, ARENA, TITLE MATCHES, #1 CONTENDERS, MATCHES, and now Y for its name. The show is on no day until EDIT SCHEDULE gives it one. Without pictures it looks like its base show (logo, banner, calendar tile) - pictures come from the Mod Maker or the launcher.
- The left menu's EDIT UNIVERSE is drawn by the port under the game's MY WWE (one closed bar; open: a frame with five rows, in MY WWE's arrangement), reached with "down" from TEAMS. A second heading above it is more of the same drawing and one more step in that up / down chain.
- Typed names work with a pad and a PC keyboard (21 characters; the starting text is shown selected).

The proposal:
- **CREATE**: a heading between MY WWE and EDIT UNIVERSE, opened like EDIT UNIVERSE; down from its last row goes on to EDIT UNIVERSE, up from its first back to TEAMS. For now one row, **CREATE SHOW**; the other approved rows are added with their stages.
- **CREATE SHOW**: A opens the keyboard at once, empty. Cancel: nothing is made. A name: the show is made - its folder from the name (small letters, digits and `_`; a number added if taken), the name as typed in the manifest - and its page opens, the same page as EDIT SHOWS', with one more row on top:
  - **DAY**: NOT ON THE SCHEDULE / MONDAY ... SUNDAY - the week plan's line for the show, so a new show can be put on air from its own page. A day that has a show: that show leaves the day (as in EDIT SCHEDULE; the pay-per-view keeps its Sunday).
- B leaves the page; the show is in EDIT SHOWS' list from then on.

For the user to decide:
1. EDIT SHOWS' NEW SHOW row: taken out (CREATE SHOW is the one place a show is made), or kept as a second way in. Proposed: out.
2. The DAY row: on the new show's page only, or on every custom show's page in EDIT SHOWS too. Proposed: every custom show's page.
3. The CREATE heading with one row until the next stages bring theirs. Proposed: yes.
4. A way to delete a made show in the game (a row or a button with a question), or only in the Mod Maker / by its folder. Proposed: X on the show's page with an "are you sure" - a show on the schedule gives its day back to the stock show.
5. A show made in the game has no pictures of its own. Proposed: say so on the page ("LOGO, BANNER: MOD MAKER OR LAUNCHER" - the line that is there today).

To read before building: nothing new in the game - it is the port's own menu drawing, the week plan writer (`ExtraUniverseSetPlan`) and the manifest writer. Runs to ask for when built: the heading in the left menu with the scripted pad (up / down through TEAMS, CREATE, EDIT UNIVERSE and back), a show made and named, put on a day, seen on the hub on its day; cancel makes nothing.

## 32. More than 8 matches on a show - what it would take (read, nothing built; 24 November 2026)

Three limits stand in the way, all in the game's own code:
1. **Four added cards a show.** The save has four added slots for each of RAW, SmackDown, Superstars and the pay-per-view (352 bytes each, back to back, the contender rows right after them) - no room for a fifth. The count (`sub_825AC908`) reads exactly four, the list builder (`sub_825ABCB0`) walks exactly 352 bytes. Good news: the added tables are reached only through the show record (`sub_825ABAD0` puts their address in the record's +12; one more function, `sub_825B6C60`, touches RAW's - to read), so the record can be pointed at a table of the port's own.
2. **Eight rows in the list.** `sub_825ABCB0` writes into a buffer its caller owns: 8 rows of 12 bytes on the caller's stack, with the 8 compared in five places. Its eight callers: "row i's card" (`sub_825ABE98`, 14 callers of its own - the one everybody else goes through) and seven that keep the list themselves (`sub_825ABF10`, `sub_825AC288`, `sub_825AC9C0`, `sub_825ACD18`, `sub_825ACE50`, `sub_825AE198`, `sub_825AEF60`; 45 to 141 lines each, each with its own "below 8").
3. **Where the extra cards live.** More than four added cards cannot be in the save, so they need a file of the port's own beside it (as the week plan's side files), written and read with the save, cleared when the game clears its own added slots, and guest memory of the port's own while the game runs.

So the job is: a table of the port's own for a show's added cards; the count, "row i's card" and the list builder answered by the port for a show with more than the game can hold; and each of the seven list keepers either answered by the port too or shown not to matter past row 8. Not read yet: what each of the seven is for (results screen, news, the booking job, the hub's "matches played" count are the likely ones), whether the hub's list screen itself can scroll past 8 rows, the result writer and the after-match pass with a match index of 8 and more, and a show saved half played.

That is a stage of its own - larger than anything in section 30 - and the 8 now in place (5-8 a show, 7-8 the pay-per-view) is what the game's own structures carry. 10 a pay-per-view and stage (i)'s 12 / 24 both need all of the above; there is no cheaper half step to 10.

### 31.1 CREATE SHOW as built (24 November 2026; built, not run)

The user's answers: NEW SHOW out of EDIT SHOWS; the DAY row on every custom show's page; delete with X and a question; the heading ships with the one row; **no line about logo and banner on the page** (what a game-made show looks like is still to be decided by the user).

- **The left menu**: two bars of ours under the game's - CREATE, then EDIT UNIVERSE. Down from TEAMS goes into CREATE (its frame open with the row CREATE SHOW, EDIT UNIVERSE a closed bar under it); down again into EDIT UNIVERSE (CREATE a closed bar above its frame); up the same way back. B leaves either.
- **CREATE SHOW**: A opens the game's keyboard, empty. Cancelled: nothing made. A name: `ExtraUniverseNewShow(base, name)` makes `Mods\Shows\<folder>` - the folder from the name (small letters and digits, other characters as `_`, a number added when taken), the manifest with the name as typed and `base=raw` - and the show's page opens. B on that page goes back to CREATE.
- **A custom show's page** (from CREATE SHOW or EDIT SHOWS): SHOW, **DAY**, BASE SHOW, ARENA, TITLE MATCHES, #1 CONTENDERS, MATCHES. DAY: NOT ON THE SCHEDULE / MONDAY ... SUNDAY, written on leaving the page through the week plan (`ExtraUniverseSetShowDay`: the show's old day goes back to the game's own show, the new day's show leaves it). The last help line: "Y: RENAME THE SHOW.   X: DELETE IT."
- **Delete**: X asks "DELETE <NAME>?" - A: DELETE, B: CANCEL. `ExtraUniverseRemoveShow`: the show off the week plan, its folder **moved to `Mods\Shows\.removed\`**, not erased (a show from the Mod Maker has its pictures in the folder; folders starting with a dot are not read as shows). Its line in the match settings file stays and does nothing.
- **EDIT SHOWS' list** ends with the last show; its help says where a new one is made.
- For the routes of the kit: the left menu has one more step - TEAMS, CREATE SHOW, EDIT SCHEDULE, EDIT SHOWS ... - so a route that counted eight steps down to EDIT SHOWS needs nine.
- To see in a run: the two bars closed and each open (the one-row frame is the five-row frame squeezed - its look is a guess until seen); a show made and named, given a day, B, the week plan and the list; the hub on that day; cancel makes nothing; delete and its day back; a name that is all signs (folder `my_show`).

## 33. LOOK - a picture picked in the game for a show (the user's answer, 24 November 2026; plan from the code, nothing built)

The user: a LOOK row on a show's page - logo, banner and the calendar tile if it fits - choosing from pictures already installed: other shows' logos and banners, show mods' pictures, Paint Tool images if they can be reached. Through the run-time override path, exact sizes only.

How a show gets its look today: its folder's `logo.png` / `banner.png` (or .dds) replace its base show's hub logo and banner by content hash while its day is the calendar's (`SetOverride(hash, file)`; the hashes of RAW's, SmackDown's and Superstars' pictures are in `kBasePictures`), and `calendar.png` (else the logo) replaces a stand-in tile on the SCHEDULE page. The override takes **a picture file**. The sizes hashed: 256x128 (logos), 512x128 (banners), 256x256 (tiles).

What can be reached, by source:
1. **Another show mod's pictures** - files already (`Mods\Shows\<folder>\logo.png, banner.png, calendar.png`). Reachable as they are: all three.
2. **Paint Tool images** - reachable. A slot of `Saves\00PaintTool.pt` (and of the pages' files in `Saves\.paint\`) holds its canvas as 256x256 pixels of 32 bits (the format the launcher's Paint Tool tab and `tools\pt_tool.py` read). A square: it fits the **calendar tile** exactly and the **logo** (256x128) scaled to its height and centred; it does not make a 512x128 banner - the banner would stay the base show's.
3. **The game's own shows' logos and banners** (RAW's on a SmackDown-based show, and so on) - not files: they are textures inside the game's data. Reachable only by **keeping a copy the first time the game uploads one**: the texture code already has a texture's pixels at that moment when dumping is on (`DumpPixels`), so a short list of wanted hashes (the ones in `kBasePictures`) could be saved once as pictures in the player's own data folder. That is a change in the renderer's texture code (Rendering to review), and such a look can be picked only after the game has shown that show once. Nothing of the game's goes into the repository or a release: the copies are made on the player's machine from their own game.
4. **The pay-per-views' logos** (Backlash and the rest) - not now: their texture hashes and sizes are not known (a dump run would give them), and a size outside the three is not hashed at all.

The plan:
- **One row LOOK** on a custom show's page, left / right through: ITS OWN (the folder's pictures, or the base show's look when it has none) - each other show mod by name - RAW / SMACKDOWN / SUPERSTARS (when its copy exists) - the used Paint Tool images, by slot number.
- The pick is a line in the show's manifest (`look=own | show:<folder> | stock:<raw|smackdown|superstars> | paint:<page>:<slot>`); **the show's own pictures are never overwritten**. A look that is gone (a mod removed, a slot emptied) falls back to ITS OWN.
- What each kind sets: a show mod's - logo, banner, tile (what it has); a stock show's - logo and banner, the tile if its texture is found; a Paint Tool image - logo and tile, the banner stays.
- Pictures the port makes (from a Paint Tool slot, from a kept texture) are written at exactly the hashed sizes - 256x128, 512x128, 256x256 - into `Saves\.universe\looks\`; a show mod's own files are used as they are, as today.
- **Preview**: the page's top strip already draws the base show's banner texture; with the picked look's override on while the page is open, the strip shows the banner picked. The logo and tile are seen on the hub and the SCHEDULE page.

Limits, to be said before building:
- A Paint Tool image gives no banner. A stock show's look needs that show to have been on screen once. No pay-per-view logos.
- Up to 200 Paint Tool slots in one left / right row: only the used ones are offered; a picker with thumbnails would be its own job.
- The content-hash overrides have been seen on Direct3D 12 at 16:9 only - Vulkan, Direct3D 11 and Android are unseen for the looks as for the show mods' pictures today.
- Seen so far: at most a handful of calendar stand-ins (eight exist, three sizes measured) - a ninth custom show with a tile has none.

Proposed order: (a) show mods' pictures and Paint Tool images - port code only, no renderer change; (b) the stock shows' looks with the renderer's keep-a-copy, after Rendering's word; (c) pay-per-view logos only if asked, after a dump run.

### 31.2 CREATE SHOW: the first run (24 November 2026)

One hidden run (a new save, a throwaway copy of three show mods, the scripted pad and the script's keyboard):
- **The left menu**: CREATE open with its one row and EDIT UNIVERSE a closed bar under it; EDIT UNIVERSE open with CREATE a closed bar above - both as the game's own items look (`proof\create\menu_create_open.png`, `menu_edit_universe_open.png`). The one-row frame holds.
- **Cancel makes nothing**: A, the keyboard, B - "cancelled, nothing made", the show mods still three.
- **A show made**: A, "Nitro", ENTER - folder `nitro`, the manifest `name=Nitro`, `base=raw`; its page opened with SHOW NITRO, DAY, BASE SHOW ... and the help's "Y: RENAME THE SHOW.   X: DELETE IT." (`new_show_page_day.png`).
- **Its day**: DAY to TUESDAY, B - the plan written (`tue=nitro`), the cursor back in CREATE; EDIT SCHEDULE shows TUESDAY NITRO, EDIT SHOWS lists NITRO with RAW as its base (`schedule_with_new_show.png`, `shows_list_with_new_show.png`).
- **The hub on its day**: RAW's four matches simulated, "next show": the calendar on Tuesday with a show - the base show's look (RAW's logo and backdrop, the show has no pictures) and four matches (`hub_on_new_shows_day.png`). Not on the shot: the show's name (the ticker had moved on).
- **Not reached: delete.** The route pressed B once too often on the hub after "next show" (the left menu had the cursor already), so the game went into its leave-and-save question and the rest of the route ran beside the menus. A route fault, nothing of the feature's; X and its question are unseen.

## 34. Item 11, a show's own rankings - design from what is known (nothing built; 24 November 2026)

What a ranking is in the game: points per superstar per class of title (world, mid-card, tag team, women's) in the save's place entries; a title's list is its brand's people ordered by the points of its class, the holder on top (section 29). A custom show takes its base show's roster and titles, so today it has **the same rankings as its base show** - what happens on NXT moves RAW's order and the other way round.

"Its own rankings" can then only mean **a second set of points for the show**:
- kept in the port's side file beside the save, one set a custom show that has the row switched on;
- put into the save's place entries when the calendar arrives on the show's day and taken out again when it leaves - the same swap, at the same moments, as the show's cards (section 4), so the game's own code (results, the booking, the #1 contender, our title-match setting) works on the show's set while it is the show of the day and on the base show's the rest of the week;
- champions are not points (a holder reads 1000 by the title), so a title's champion is the same on both.

What follows from that, to be said before building:
- The hub's RANKINGS screen shows the set of the day's show - RAW's list on RAW's day, NXT's on NXT's day. To look at a show's ranking on another day, EDIT CHAMPIONSHIPS' RANKINGS page gets a SHOW row (the base show / each custom show with its own set) and reads the set from the side file.
- The game's weekly pass over the points (the snapshot behind the up / down arrows, Mondays) runs on the set that is in the save that day; the other sets miss it, so their arrows are not to be trusted. The order itself is.
- A set in the side file must stay in step with the save (a save loaded from before, a reset): the same day stamp as the cards' side file, and RESET UNIVERSE clears the sets.
- To read first: every place the points are read or written outside the three known functions, and what the month change does to them.

For the user:
1. Is that the meaning - a custom show's matches move its own order only, and its title matches take their challenger from its own order? (The other reading, "the base show's ranking but only the superstars who appear on this show", needs shows with rosters of their own, which is not on the list.)
2. A row on the show's page: RANKINGS - BASE SHOW'S / ITS OWN, the first as the start. Yes?
3. A show switched to ITS OWN starts from a copy of its base show's order at that moment, or with everybody level?

### 33.1 LOOK, part (a) as built (24 November 2026; built, not run)

The user's answers: (a) show mods' pictures and Paint Tool images first; (b) the stock shows' looks after Rendering has reviewed the renderer change; no pay-per-view logos; a Paint Tool image gives the logo and the tile, the banner stays the base show's.

- **The manifest's line** `look=` - nothing or `own`, `show:<folder>`, `paint:<slot 1-200>`. A show's own `logo` / `banner` / `calendar` files are found as before and never written over; the look decides which pictures go onto its base show's textures: its own, the other show mod's three, or a Paint Tool image's two with its own banner (the base show's when it has none). A look that is gone - the mod removed, the slot emptied - reads as its own.
- **A Paint Tool image**: slot 1-20 from `Saves\00PaintTool.pt`, 21-200 from the pages' files in `Saves\.paint`; the slot's 256x256 picture as the launcher reads it. Written into `Saves\.universe\looks\` as `paint_<slot>_tile.png` (256x256, as it is) and `paint_<slot>_logo.png` (256x128: the picture at half size in the middle, see-through at the sides) - exactly the hashed sizes; rewritten only when the picture changed.
- **The row**: LOOK, the last row of a custom show's page - ITS OWN, each other show mod that has pictures (by name), PAINT TOOL <n> for each used slot; written with the page.
- **Not built**: the preview in the page's top strip (the look is seen on the hub on the show's day and on the SCHEDULE page); part (b).
- To see in a run: a show given another show mod's look and a Paint Tool image's - the hub's logo on its day, the SCHEDULE tile; the manifest line; ITS OWN again; a test save's Paint Tool file with a used slot (the kit's has to be checked for one first).

### 31.3 CREATE SHOW: delete seen (24 November 2026)

One hidden run that stayed inside our own menus (the build with LOOK's row in it; CREATE SHOW's code as in 31.1): a show made and put on Tuesday; EDIT SHOWS, its page, X - "DELETE NITRO?  A: DELETE  B: CANCEL" with its two help lines (`proof\create\delete_question.png`); B - the page again, nothing deleted; X, A - "show nitro deleted": the plan written without its Tuesday line, its folder in `.removed\nitro`, the list without it and the cursor on the last show (`list_after_delete.png`, `delete_log.txt`). 0 errors. The EDIT SCHEDULE page after it is not on a shot (the shots ended first); the plan file has no line for Tuesday.
- The second run before it had missed delete as the first did: after the game's "next show" the cursor is in the match list, and the route took it for the left menu. Routes that go on after "next show" start from the list.
- Not seen: a show deleted on its own day (the calendar standing on it); the show's name on the hub's ticker on its day; X on a show from the Mod Maker with pictures (the same path, the folder moved whole).

### 34.1 Item 11: the user's answers and the points in the code (read, nothing built)

The user: a show's own set of points, champions shared; a RANKINGS row on the show's page, BASE SHOW'S / ITS OWN, starting as BASE SHOW'S; ITS OWN starts from a copy of the base show's order.

From the code:
- A superstar's points are **four 16-bit numbers at the start of their place entry** (`P + 16 + place * 24`): +0 the world class, +2 mid-card, +4 tag team, +6 women's (`sub_825B7040(entry, title, value)` picks the place by the title's class from `sub_825B74D0`; values up to 998 - `sub_825AE3D0`). A place is the superstar's id for the game's roster, 70 + a row of a table for the others (`sub_825B7660`).
- The points are written through `sub_825B7040` from two functions (`sub_825AE3D0`, `sub_825AECE8`) and the entries are reached through `sub_825B7660` from eleven; whether anything walks the entries without it (the weekly pass) is still to be read.
- So a set is small: for each superstar of the show's brand (the list EDIT CHAMPIONSHIPS' DIVISIONS page already makes), the four numbers.

The plan:
- A file of the port's own beside the save (`Saves\.universe\extra_points.txt`): a set a show that has ITS OWN, the base brand's set while a show's is in the save, and which set is in the save now with the day it went in.
- The swap at the moments the show's cards are swapped: arriving on the show's day - the brand's numbers out to the file, the show's in (the first time: left as they are, the copy); leaving it - the show's out, the brand's back.
- The same care as the cards' file: a save from before the swap (the day stamp does not fit) - the file's "in the save now" is dropped and the numbers in the save are taken as the brand's; RESET UNIVERSE clears the file.
- EDIT CHAMPIONSHIPS' RANKINGS page: a SHOW row above TITLE (the base shows, each show with its own set) - the list for a set that is not in the save is ordered by the port from the file's numbers, the champion first.
- To read before building: the weekly pass and the month change (what they do to the four numbers of everybody), and the card swap's own code for the exact moments.

### 33.2 LOOK part (a): the first run - the pick and the pictures, not the screen (24 November 2026)

One hidden run (a new save, a throwaway copy of three show mods): a show made, its page, LOOK stepped four to the right - ITS OWN, ECW, HALLOWEEN HAVOC, NXT, **PAINT TOOL 1** - and the page left.
- **Written**: the manifest got `look=paint:1`; the show read back as "2 pictures, look paint:1"; `Saves\.universe\looks\paint_001_logo.png` is 256x128 with the slot's picture at half size in the middle and see-through sides, `paint_001_tile.png` 256x256 (`proof\look\`). 0 errors.
- **Not seen: the look on the screen** - the hub's logo on the show's day and the SCHEDULE tile. The route was to wait on log lines; one wait was placed after the line it waited for had already been written (the script's wait only sees lines from its own start on), it gave up after its 180 s, and the run's time ended with the cursor still on the show's page. A route fault again; by Main's rule no second try.
- For the routes: a wait on a log line goes directly after the press that causes the line, with no step between.

### 34.2 Item 11: what else touches the points; where the swap belongs (read, nothing built)

- **Nothing walks the place entries by itself.** The one loop over 24-byte records in the Universe code with 16-bit reads (`sub_825C9AD0`) is the save's byte-order pass over another structure. The points are reached through `sub_825B7660` from eleven functions - readers `sub_825AD790`, `sub_825AD850`, `sub_825ADBC8`, `sub_825ADD30`, `sub_825ADDA8`, the two list makers `sub_825AF2B8` / `sub_825AF488` - and written through `sub_825B7040` from `sub_825AE3D0` (three callers: the awards after a match) and `sub_825AECE8` (four writes, called from menu code `sub_82722F68` - to read what it is before building).
- So a set is the first 8 bytes of each of the brand's place entries, and swapping those 8 bytes at the right moments is the whole of it for the game's code. The rest of an entry (16 bytes, the weekly snapshot among them) is not swapped: the arrows on the rankings screen compare with the wrong set's snapshot on a show's first day back - the limit said in section 34.
- **Where it belongs in the port**: the side file (`Saves\.universe\extra.bin`) already holds each custom show's cards, is tied to the save by a hash of the Universe block, keeps a backup for the "overwrite? - no" case, and is swapped at arrival / leaving (`g_swapped`, around `PutVariant`). A show's points and the brand's set-aside points go into the same records - a new version of the file's format, the old one read as "no points" - so the points get the same care without a second mechanism. RESET UNIVERSE already drops the file's state.
- The row on the show's page (RANKINGS: BASE SHOW'S / ITS OWN) is one more value in the show's manifest or settings line; EDIT CHAMPIONSHIPS' RANKINGS page gets its SHOW row.
- Build order: the file's new format with reading of the old; the swap beside the cards'; the row; the page's SHOW row; then runs - a custom show's match moving only its own order, the base show's order as it was on the next day, a save and a load in between, an old side file.

### 34.3 Item 11 as built: a show's own rankings (24 November 2026; built, not run)

- **`sub_825AECE8`** (the one writer read last): it gives a created superstar their starting points in the four classes from their ratings (person below 50; called from the creation menus). So a superstar created later gets their start in the set that is in the save at that moment.
- **The row**: RANKINGS, the last row of a custom show's page - BASE SHOW'S / ITS OWN (the settings file's line for the show gets the word `own-rankings`).
- **The swap** (`PointsArrive` / `PointsKeep` / `PointsLeave`, extra_universe.cpp): on the advance to the show's day its numbers go into the save's place entries and the base show's are kept aside; on the advance away the show's are kept and the base show's go back; around a save the file gets the base show's (the "stock view", as with the cards) and the show's set goes into the side file - after the shows' records, under its own mark, so a build without it still reads the file; a save loaded on the show's day gets the set put in again. A new Universe and RESET UNIVERSE drop the sets.
- **One thing decided in the building, to be confirmed**: the answer was "ITS OWN starts from a copy of the base show's order". As built, **a superstar belongs to the show's set from the first time their points change on the show's day**; until then their numbers are the base show's as they are that day. So the show's order starts as the base show's, a superstar's matches on the show move only the show's order from then on - and a superstar who has never been on the show keeps following the base show instead of standing still at the day the row was switched. The reason: the swap has no way to tell a brand's people apart at its moments, and a frozen copy of everybody would have shown the other brand's rankings as they were weeks ago on every day of the custom show. A frozen copy for the base brand's people only is possible (the person's brand is a byte of their roster record, the title's brand a table) and is the alternative if the user wants the answer to the letter.
- **Not built**: the SHOW row on EDIT CHAMPIONSHIPS' RANKINGS page (to look at a show's order on another day); the arrows' limit of 34 stands.
- To see in runs: a custom show with ITS OWN on its day - "its own rankings in"; its matches simulated; the advance - "out (N superstars...)" with N above 0; the base show's ranking as it was before the show; back on the show a week later - the show's order as it left it; a save on the show's day and a load; an old side file read.

### 34.4 A show's own rankings: the first run (24 November 2026)

The user: as built is right - a superstar joins the show's own order with their first points change there.

One hidden run (a new save; NXT on Tuesday and `show:nxt=...,own-rankings` from the files; 58-60 frames a second): RAW's four matches simulated, the advance - **"NXT - its own rankings in (0 superstars with points of its own)"** with its cards kept aside; NXT's four matches simulated; the advance - **"NXT - its own rankings out (9 superstars with points of its own), the base show's back"**, the cards back, the calendar on Thursday's Superstars. 0 errors (`proof\rankings\own_rankings_log.txt`).
- So the swap runs at both ends and the show's matches leave their mark in its set only.
- Not seen: the numbers themselves (RAW's order before and after NXT's day on the rankings screen; NXT's order on its next day); a save on the show's day and a load; an old side file; a superstar created while a show's set is in.

### 34.5 For the guide (section 11, test routes): the script's log waits

What the runs of this day taught about `until <text>` in a route:
- It sees log lines **from its own start on**. A line written before the step begins is missed, and the step then waits out its 180 s and goes on.
- A line the game writes **while a press is still being held** is written before the next step starts: a result's line after `press X 300`, the day's change after `press A 300`. A wait for it, put directly after the press, misses it every time.
- It does catch what comes a moment after the press is let go: a page opening, the keyboard coming up, the hub being built after the menu choice.
- So: plain waits after presses whose effect is immediate (the timings proven in earlier runs), `until` only for things that take longer than the press; and `--wait` on the run long enough that one missed `until` cannot end it.
- After the game's "next show" the cursor is in the match list, not the left menu.
- A route that ends in a state check (`where`) still needs that state reached: three runs here ended beside the menus because one step was counted wrong before a sure point. Stay inside one menu where the steps can be counted, and do not put a second aim behind a first one in the same run.

### 34.6 A show's own rankings: save, load, an older side file (24 November 2026)

Three hidden launches on one test save (NXT on Tuesday with ITS OWN; 0 errors each; `proof\rankings\`):
1. **A save on the show's day.** RAW simulated, the advance ("its own rankings in (0 ...)"), two of NXT's matches simulated, the hub left with the game's save. The save file was written, and the side file beside it grew to 4486 bytes: its header, NXT's cards record, and after it the rankings mark with NXT's set (`save_on_show_day_log.txt`).
2. **The load.** The game started again on that save: "save loaded on NXT (day 85, kept in the save as day 84)" and **"its own rankings in (5 superstars with points of its own)"** - the set came back from the side file onto the base show's numbers the save holds (`load_on_show_day_log.txt`). The route then meant to play NXT's other two matches and advance; it simulated one (the list's cursor stands on the first unplayed match after a load, the route had counted from the top), so the "out" after a load is not seen.
3. **An older side file.** The same save with both side files cut back to their first 1532 bytes - the format before the rankings: loaded on NXT's day as before, "its own rankings in (0 ...)", no error (`old_side_file_log.txt`). The show's set is gone, as it must be; nothing else is.
- Still not seen: the numbers on the rankings screens; the "out" after a load; the game's "overwrite? - no" with a rankings set in the newer side file (the cards' backup path, shared); a created superstar while a show's set is in.

### 34.7 The RANKINGS page's SHOW row (24 November 2026; built, not run)

EDIT CHAMPIONSHIPS -> RANKINGS now has a first row SHOW above TITLE: THE DAY'S SHOW (the order the save has now - the only one in which a superstar can be moved), THE BASE SHOWS (offered while a show's own set is in the save: the order set aside), and each show that has a set of its own and is not the day's.
- A list for a set that is not in the save: the set is put into the place entries for the length of the game's own list call (`ExtraUniverseRankingOf`) and taken out again, so the game itself orders it - divisions, champion on top and all - exactly as it would on that show's day. A base-brand superstar the show has not touched reads with the base show's number, as on the show's day.
- The cursor opens on TITLE as before; up goes to SHOW. On another show's order left / right on a superstar does nothing and the help says why.
- To see: on a show's own day SHOW offers THE BASE SHOWS and the two orders differ after the show's matches; on another day the show's name is offered and gives the order it had; moving a superstar still works on THE DAY'S SHOW.

### 34.8 The SHOW row seen; the numbers on screen (24 November 2026)

Three hidden launches (NXT on Tuesday with ITS OWN): the state made as in 34.6 (RAW simulated, two of NXT's matches, the save); then the save loaded and the RANKINGS page looked at.
- **The page** (`proof\rankings\rankings_the_days_show_nxt.png`, `rankings_the_base_shows.png`), the WWE title, on NXT's day after two of its matches:
  - SHOW < THE DAY'S SHOW > - 1 JOHN CENA CHAMPION, 2 EDGE 999, 3 RANDY ORTON 826, 4 BATISTA 823, **5 CHRIS JERICHO 809, 6 SHEAMUS 809**, 7 TRIPLE H 806;
  - SHOW < THE BASE SHOWS > - the same down to 4, then **5 SHEAMUS 821, 6 CHRIS JERICHO 809**, 7 TRIPLE H 806.
  So a superstar who lost on NXT stands lower in NXT's order, and RAW's order, set aside, still has him where RAW left him - the numbers the log-only runs did not show.
- The second launch missed the page (the left menu took one more step to TEAMS on a save loaded on a custom show's day than on a new save, so the route's count opened EDIT SHOWS); the third used a new test aid instead of counting.
- **Test aid `SVR2011_TEST_EDIT_GOTO=<create | schedule | shows | championships | rankings>`**: once, when the game's cursor comes onto TEAMS, the cursor is put on that row of ours (rankings: the page opened). A route uses `pressuntil DOWN universe edit: test - gone to` and starts from a sure place. For the guide's notes (34.5): the count of steps to TEAMS is not the same in every state of the hub - do not count them.
- Not seen: a show's name in the SHOW row on another day (the set of a show that is not the day's); the title changed with another show's order showing; a move tried on another show's order (the help line says it is not possible there).

### 33.3 LOOK part (a): seen on the screen (24 November 2026)

One hidden run (a new save; NXT on Tuesday with `look=paint:1` in its manifest; RAW simulated, "next show"): the hub on NXT's day shows **the Paint Tool picture as the show's logo**, in the logo's place between the two superstars, with NXT's own banner behind it - the banner stayed, as decided (`proof\look\hub_with_paint_tool_look.png`). The log: "NXT (nxt, 4 pictures, look paint:1)", "pictures - NXT, 4". 0 errors.
- The picture comes as it was painted: this one has a white ground, so the logo is a white square with the drawing on it. A Paint Tool image drawn on a see-through ground would sit on the banner like the game's own logos; the port does not cut a ground away.
- Not seen: the SCHEDULE page's tile; another show mod's look; ITS OWN again after a pick; a slot of pages 2-10; Vulkan / Direct3D 11 / Android.

## 35. Item 8, tag teams that last - what breaks a team, and a design (read, nothing built; 24 November 2026)

**How the game breaks a team** (`sub_825C2408`, called once a person from the relationship pass `sub_825C3D70` - so only after a match that was played, never after a simulated one):
- it takes the person's team (`sub_828C0650(id, 512, 512)` -> the 270-byte team record);
- a team that holds a member who is one of the two tag team champions is left alone;
- on the pass's first kind of call only people whose finishing place in the match is 2 or 4 are looked at (`sub_82790D38`);
- then for each member: the relationship **level** with every other member (`sub_825AF998`: the pair's value 0-19 is level 0, 20-29 level 1, 30-49 level 2, 50-79 level 3, 80-109 level 4, 110 and up level 5; enemies the same with a minus). A member who has **no teammate at level 2 or above** - no pair value of 30 or more - is taken out of the team (`sub_828C0EE0`, `sub_828C10D0`); a team left with one member is wiped (`sub_828C0188`).
- New teammates start at 50 (level 3); the relationship rules of the same pass move the values after every played match (losing together costs), so a team that keeps losing drifts under 30 and falls apart. That is the "teams do not last".
- Teams are made by the same pass (`sub_825C3A20`: people who teamed and may team - `sub_825B7B40` - join or make a team), and the booking job looks teams up when it fills a tag match (`sub_828C0650` from `sub_825CA018`, `sub_825CA5F8`, `sub_825CD9D0`), so a team that exists is booked as a team.

**The design**: a hook on `sub_825C2408` (not hooked anywhere) that does not let the game take a member out of a team that is set to last. The pair values still move as the game moves them - teammates can come to dislike each other - but the team stays until the player breaks it up on the hub's own TEAMS page. Nothing in the save changes shape.

For the user:
1. **One switch or team by team?** (a) one switch - TAG TEAMS: AS THE GAME DECIDES / LAST - no team is ever broken up by the game; or (b) a page listing the teams, each with LASTS: YES / NO (and the switch for all on top). Proposed: (b) is what "like the newer WWE games" would be, (a) is small and can ship first.
2. **Where**: a sixth row under EDIT UNIVERSE, EDIT TEAMS (the heading's frame grows by one row); or, for (a) alone, a row on an existing page.
3. **Our own added tag matches** (the MATCHES row's extras, section 30) pair superstars from the rankings, not by team. With teams that last they should take existing teams of the brand first and only then pair by ranking. Proposed: yes.
4. Should a team set to last also be kept from **growing** (the game adds a third and fourth member after matches)? Proposed: no - only breaking is stopped.

To read before building (b): the team records' names and members for the page (the hub's TEAMS page shows them: `sub_8257B758` and the 0x828C0000 helpers), and which place of our own keeps the "lasts" marks (a file by team slot beside the save, cleared with a new Universe).

### 34.9 A fault in the own rankings as merged, found and put right (24 November 2026)

Found while reading for item 8: the place entries are **150** (created superstars 0-49, downloads 50-69, the disc's list 70-149 - `universe_mods.cpp` has had the number all along), and the pair table - the friendships - starts right after them at `P + 3616`. The swap of 34.3 took 322 "places" (the number of roster ids, read off a loop in `sub_825AECE8` that walks people, not entries), so for a show with ITS OWN rankings it also treated eight of every 24 bytes of the first 4,100 bytes of the pair table as points: friendship values changed on the show's day in those bytes were kept in the show's set and **the base show's old values put back when the day was left**, and put in again on the show's next day.
- Who it could touch: a Universe with a custom show set to RANKINGS: ITS OWN, on the builds of main between the merge of item 11 and this fix - nothing released. A show with BASE SHOW'S (the start) never swapped anything.
- The fix: `kPlaces = 150`; the side file's mark for the sets is now `XPT2`, so a set written by the faulty build is not read (the show starts its own order again from the base show's).
- The runs of 34.4-34.8 stand for what they showed (the swap at both ends, save and load, the page), but "9 superstars with points of its own" after four matches counted pair bytes among them: with 150 places the number after a show is the people of its matches. To be seen again in the next run that has a show with ITS OWN.
- Superstar mods keep their entries outside the save's table and are not part of a set: on a show with ITS OWN a mod's superstar keeps the base show's numbers. A limit, said here.

### 35.1 Tag teams that last, as built (24 November 2026; built, not run)

The user's answers: one switch for all teams, no page of teams; inside EDIT CHAMPIONSHIPS; the extra tag matches take existing teams first; only breaking up is stopped, the game may still add members.

- **The switch**: EDIT CHAMPIONSHIPS' eleventh row, TAG TEAMS - AS THE GAME DECIDES / LAST, written at once (the shows' settings file gets the line `tag-teams=last`). The page shows ten rows and a line of help; with the cursor on the last row the first belt's row scrolls off. The help follows the cursor on the three last rows.
- **The hook** on `sub_825C2408`: with LAST the game's break-up check after a played match does nothing. Teams are still made and grown by `sub_825C3A20`; friendships still move.
- **The extra tag matches** (section 30): each side is two free members of one of the save's teams when there is such a team among the brand's people not on the card, else the next two of the ranking as before; the log says "(a team)".
- **Test aid** `SVR2011_TEST_PAIR=<id>:<id>=<value>[,...]`: the friendship of two superstars set once with the hub up, through the game's own setter - a team's members under 30 for the proof.
- The proof needs a played match (the pass does not run after a simulated one): a team with its members' friendship set low, a tag match with it on the card played and lost - without the switch the team log says "dissolved", with it the check is skipped and the team is still there.

### 34.10 The own rankings on the fixed build (24 November 2026)

The route of 34.4 again, on the build with 150 places: "its own rankings in (0 ...)", NXT's four matches simulated, "its own rankings out (**9** superstars with points of its own)". The four matches of that day have nine people on their cards - 3 (one comes with a manager), 2, 2, 2 - so the number is the matches' people and nothing else (`proof\rankings\own_rankings_fixed_log.txt`). 0 errors.

### 35.2 Tag teams that last: the proof (24 November 2026)

Two hidden launches on one new save, each with the same played match: DX's two members' friendship set to 0 (`SVR2011_TEST_PAIR=102:145=0`), RAW's first card replaced by a tag match - Morrison & R-Truth against DX (`SVR2011_TEST_UNIVERSE_OWNCARD`), played, DX losing at 12 seconds (`SVR2011_TEST_LOSE`). 0 errors each (`proof\teams\`).
1. **TAG TEAMS: AS THE GAME DECIDES** (the control): after the match "team 7 DX dissolved - it had 102, 145, now none (during a match)". The game's break-up as read in 35.
2. **TAG TEAMS: LAST** (`tag-teams=last` in the settings file): after the same match "tag teams last: the break-up check for a match's people skipped", and no change of any team in the log - DX is still a team.
- Not seen: the TAG TEAMS row on the screen (the setting came from the file) and the page's scroll with eleven rows; an extra tag match taking a team ("(a team)" in the log); a team growing while LAST is on.
- Seen beside it, the game's own and not looked into: on entering the hub team 2 gets a third member (219) and loses him again at the next advance, "outside a match" - with LAST off as well as on.
- **The row seen** (a short hidden launch, the cursor put on EDIT CHAMPIONSHIPS by the test aid): ten steps down - the page scrolls by one, RAW WORLD off the top, TAG TEAMS the last row with `< AS THE GAME DECIDES >` and its help line under it; right - `< LAST >`, "tag teams - last (written by the editor)", the settings file's line `tag-teams=last` (`proof\teams\tag_teams_row_as_the_game_decides.png`, `tag_teams_row_last.png`).

## 36. Items 6 and 5, tournaments with qualifying matches - a design from what is built (nothing built; 24 November 2026)

The game has nothing of the kind in Universe; a tournament is the port's own, made of pieces that are there now:
- **cards of our own** on a show's day (the four added slots a show has: section 22, 30; made the moment the day's matches are first counted, 30.13);
- **the results read back**: a finished card holds each person's finishing place, played or simulated (22, 30.5);
- **a final that means something to the game**: a card of kind 10 makes its winner the title's #1 contender by the game's own after-match pass (22.2);
- **typed names** and the CREATE heading (31), **the rankings** as the source of entrants (29), a file beside the save for its state.

**The proposal**
- **CREATE -> CREATE TOURNAMENT**: its name (typed), SHOW (a weekly show, stock or custom), PRIZE (#1 contender for one of the show's singles titles), SIZE (4 or 8), QUALIFYING (off / on), and it starts with the show's next day.
- **Entrants**: the top of the prize title's ranking on that show (the champion left out) - 4 or 8. With QUALIFYING on, the week before round one is a qualifying night: each place in the bracket is fought for by two superstars (the top 8 or 16 of the ranking, 1st against the last and so on), the winners enter.
- **Rounds**: one round a week on the tournament's show, as that night's added matches (4, 2, 1; a qualifying night of 4, or two nights of 4 for a bracket of 8). The final is the kind-10 card: its winner is the #1 contender, as after one of the game's own contender matches.
- **Advancing**: when the calendar leaves the show's day the port reads the round's cards - winners go on; a match that was not played or simulated is decided for the higher seed.
- **The bracket**: a page under CREATE (the row reads TOURNAMENT once one is running): the rounds, who is through, who is out, the next night. Cancel there.
- **State**: a file beside the save (`extra_tournament.txt`), with the day it belongs to; a save loaded from before the last round takes the bracket back to what that day had (rounds are kept by day).

**Limits to say now**
- A show has four added slots a night: on a tournament night the tournament's matches take them, and the MATCHES row's extras give way that night. A round of 8 first-round matches needs two nights.
- A tournament match is headed MATCH #n in the hub's list like any added match; the game has no "TOURNAMENT" heading and what else that heading can carry is not read. The bracket page and the ticker are where it shows.
- One tournament at a time for a show (the proposal: one at a time in all, to start with).
- A vacant title as the prize: the game never crowns a champion for a vacant belt by itself (19), and whether a title match on a vacant title crowns its winner is not known - to read; until then the prize is the #1 contender's place.
- The pay-per-view as the final's night would need one of its two added slots and the month to fit - a later step.

**For the user**
1. Sizes 4 and 8 - and 16 (four nights and more)? Proposed: 4 and 8.
2. The prize: #1 contender for a title - enough to start with, or is a title on the line (a vacant belt's tournament) the point? Proposed: #1 contender first; a vacant belt's tournament once it is read whether the game can crown.
3. Entrants from the top of the ranking, or picked one by one on the page? Proposed: the ranking, with a way to swap one out later.
4. Qualifying as described (a night of one-off matches for the bracket's places)? 
5. One tournament at a time?
6. The final on the weekly show (proposed), or held for the month's pay-per-view?

### 36.1 The user's answers; a vacant belt's title match, read; several tournaments at once (24 November 2026)

The user: sizes 4 and 8; #1 contender tournaments now, **vacant-belt tournaments as soon as it is proven that the game crowns the winner of a title match on a vacant belt**; entrants from the title's ranking with a swap on the bracket page; the final on the weekly show; the qualifying night as described; **more than one tournament at a time** (different shows), or its cost said first.

**Does the game crown on a vacant belt? By the code: yes.**
- After a simulated match the hub's path (`sub_825B5600`: the result, the after-match pass `sub_825B4E38`, then `sub_825B7EB0(card)`) changes a title like this: the card must be a title match (its flags' bit 1); the winners are the people of the winning side (up to six); **if one of them already holds the title nothing changes** - the champion kept it; otherwise each winner is written as a holder (`sub_828BD5B8(title, id, place)`). Nothing asks that there was a champion or that the champion is on the card. A vacant title's holders are 0x200 - no winner "already holds" - so the winner is written.
- After a played match Universe titles go the same way (the function for the others, `sub_825B1488`, passes over the seven titles Universe handles - `sub_828BDA98`).
- Not read: what the hub draws for a title match whose title has no champion (the champion's picture, the "c" mark), and the booking job on the weeks after.
- **The proof to run**: a title made vacant by a test aid (`SVR2011_TEST_VACATE=<title>`), a title match for it between two superstars put on RAW's card, simulated - the holder log must go from none to the winner. One short launch.

**Several tournaments at once: small.** A tournament's matches go into its own show's added slots on its own night, so tournaments on different shows do not meet. The cost against "one at a time": the state file holds a list, the bracket page gets a first row to pick the tournament, CREATE TOURNAMENT refuses a show that has one running (four slots a night do not carry two brackets). The pay-per-view is not involved. Built for several from the start.

### 36.2 A vacant belt is crowned by a title match: proven (24 November 2026)

Two short hidden launches (a new save; the United States title made vacant by `SVR2011_TEST_VACATE=5`; RAW's first card replaced by a title match for it; SIMULATE on it):
1. The Miz against R-Truth: the holder log went "title 5 holders 512/512" (vacant) -> "218/512" - but 218, the winner, was also the champion before the title was vacated, so the launch was done again;
2. **John Morrison against R-Truth, neither a former holder: "title 5 holders 512/512" -> "title 5 holders 272/512"** - R-Truth, the winner of the match (`proof\tournament\vacant_belt_crowned_log.txt`). 0 errors in both.
- The hub draws such a match like any title match of ours: the belt's picture between the two superstars, the row headed MATCH #n (`proof\tournament\vacant_title_match_on_the_hub.png`).
- So a tournament's final can be a title match for a vacant belt, and its winner is the champion by the game's own hand. **A vacant belt waits for a tournament**: the game's own booking never gave a vacant brand belt a champion in the month run (section 19) - only a card of ours does.
- Not seen: a played (not simulated) title match on a vacant belt - the same function by the reading (36.1); a vacant tag team title (two holders).

### 36.3 Tournaments as built (24 November 2026; built, not run)

- **CREATE** has three rows now: CREATE SHOW, CREATE TOURNAMENT, TOURNAMENTS.
- **CREATE TOURNAMENT**: its name first (the keyboard), then a page - NAME (Y types it again), SHOW (the weekly shows, the game's and yours), TITLE (the singles titles of the show's base brand; Superstars: both brands'), PRIZE (#1 CONTENDER / THE TITLE (VACANT)), SIZE (4 / 8), QUALIFYING (NONE / A NIGHT BEFORE IT), START. START makes it or says in the help line why not: the show has one running, the title has a champion (for the vacant-title prize), the title's ranking is too short.
- **Its people**: the top of the title's ranking as the game lists it at that moment, the champion left out - 4 or 8, twice as many with a qualifying night - set first against last, second against last but one.
- **A night**: on the show's day, when its regular cards are booked and its added slots empty, up to four of the stage's pairs become added matches (one on one, before the show's last regular card). The MATCHES row's extras give way that night. A stage of more than four pairs goes on over the show's next night.
- **The final**: a "#1 contender's" card for the title (kind 10: the game makes the winner the contender), or a title match for the vacant title (the game writes the winner as champion - 36.2).
- **Results**: as the calendar leaves the show's day each pair's card is read - the winner's finishing place is 1 or 3; a match nobody played or simulated goes to the pair's first. Winners meet in the order of their pairs. The last one is the tournament's winner.
- **TOURNAMENTS**: the bracket - the tournament (left / right: another), its stage's name, the people a row each with a pair's second marked "VS", THROUGH / OUT once fought, WINNER at the end. Before the first night left / right on a superstar puts the next of the ranking who is not in it in the place. X: cancel (asked).
- **State**: `Saves\.universe\extra_tournaments.txt`, a line a tournament; several at once, one a show. RESET UNIVERSE clears it. It is **not tied to the save** yet as the cards' side file is: a save loaded from before a round keeps the bracket as it stood after it - a limit to say, and to put right with the side file's care if the user wants.
- Test aid: `SVR2011_TEST_EDIT_GOTO` also takes `tournament` and `tournaments`.
- To see in runs: the three rows; a tournament of 4 made on RAW and its bracket; RAW's list with the two semi-finals as added matches; the week simulated to the next RAW - the final; the winner and the #1 contender's row; then the same for a vacant title; the swap; the qualifying night; 8; a custom show; two tournaments at once.

### 36.4 Tournaments: the first two launches, a fault, and the file tied to the save (24 November 2026)

- **Launch 1, a tournament made on the page** (the cursor put on CREATE TOURNAMENT by the test aid): the name typed, the page - NAME KING OF THE RING, SHOW RAW, TITLE WWE, PRIZE #1 CONTENDER, SIZE 4, QUALIFYING NONE, START - and A on START: "made - raw, title 0, 4 people ... 110,160,279,161", the bracket page with EDGE / VS BATISTA / SHEAMUS / VS RANDY ORTON under "KING OF THE RING - SEMI-FINALS" (`proof\tournament\create_tournament_page.png`, `bracket_semi_finals.png`). The left menu's CREATE frame holds its three rows. 0 errors.
  - Seen wrong there and put right: the bracket page carried the title CREATE TOURNAMENT; its help still offered the swap although the night had gone onto the cards in the same moment (the page now looks at the brackets again twice a second); and the night went onto the cards at once, on the day the tournament was made - **a tournament now has no night on the day it is made**, so its people can be changed that day, as the page says.
- **Launch 2, played through by simulating - a fault.** RAW's list had its four matches and the two semi-finals, all six simulated; but **no round was read** when the day was left, and a week later the same two semi-finals were put on the card again. The reading sat in the advance's hook behind the test "a week plan is in use", and this save has none. Put right: the results are read first thing in that hook, plan or no plan.
- **The file tied to the save**, as Main asked before any merge: with each game save the brackets go into a copy named for that save (the day in the file and the Universe block's hash - `extra_tournaments.sav`), the copy before it kept (`.bak`, for the game's "overwrite? - no"). A save loaded takes its copy's brackets, or the kept one's. A save neither copy knows keeps only the tournaments that have not moved since its day; what is ahead of it is taken off (the load hook also runs without a load, so "unknown" must not wipe a bracket made today).
- Not yet seen after these changes: anything - the next launches are the play-through again, then the second round (a vacant title's final, the swap, the qualifying night, 8, a custom show, two at once, an older save loaded).

### 36.5 The tournament played through (24 November 2026)

One hidden launch on the build of 36.4 (a new save without a week plan; the bracket of launch 1 in the file, made "before today"; everything simulated): `proof\tournament\play_through_log.txt`, 0 errors.
- **RAW, day 84**: the two semi-finals put on the card (Edge - Batista, Sheamus - Orton), the list's six matches simulated. Leaving the day: "110 beat 160", "279 beat 161".
- Superstars and SmackDown simulated; **RAW, day 91**: "110 against 279 - the final, for the #1 contender's place". The hub heads that row **#1 CONTENDER'S MATCH** - the game's own heading for a card of that kind (`final_as_contenders_match.png`).
- The final simulated; leaving the day: "110 beat 279", **"tournament King of the Ring won by 110"**; the file's line ends with the winner.
- The title's #1 contender row holds 110 after the final. It held 110 already - Edge had won the game's own contender match that week - so this launch does not show the row change by our final; that a kind-10 card of ours sets the row was shown in 22.2.
- Not seen yet: the bracket page during and after (THROUGH / OUT, WINNER); the save-tied copies; and the second round of runs.

### 36.6 What else waits behind "a week plan is in use"

Asked by Main after 36.4's fault. Every other use of that test in the port (`On()`: the option and a valid plan) guards something that only exists through a plan - a custom show on a day: its show type, its cards' swap at arrival / leaving / save / load, its own rankings' swap, its name in the game's strings, its arena and pictures. What works for a player without a plan asks for the option alone: the shows' match settings (the title-match rewrite, put right earlier), the added matches, pick the winner, divisions, the rankings page, the brands' belts, tag teams that last, and - since 36.4 - the tournaments. Nothing else found on the wrong side.

### 36.7 Tournaments: the second round of launches (24 November 2026)

Two chains of hidden launches side by side, each stopping at its first launch off plan (`proof\tournament\round2_A.txt`, `round2_B.txt`: the lines of every launch). The tournaments were put into the file "made before today" unless said; everything simulated; 0 errors throughout.

Chain A, all five as expected:
1. **A vacant title's final**: the United States title made vacant; "175 against 272 - the final, for the vacant title"; after the match "title 5 holders 272/512 (were 512/512)"; "won by 272". The tournament's winner is the champion.
2. **The swap** (the bracket page opened by the test aid, a tournament made today): right on the first superstar, left on the second - the file went from 110,160,279,161 to 104,110,279,161; the page reads CHRIS JERICHO / VS EDGE / SHEAMUS / VS RANDY ORTON under TOURNAMENTS (`bracket_after_swap.png`).
3. **A qualifying night** (4, qualifying on - eight people): four matches on RAW's card (eight rows in the list), four "beat" lines on leaving, and a week later the two semi-finals between the four winners.
4. **Made on the page with SIZE 8 and QUALIFYING on**: "made - raw, title 0, 16 people (a qualifying night first)"; the bracket page shows BIG SIXTEEN - QUALIFYING NIGHT and its first pairs (`bracket_qualifying_sixteen.png`).
5. **Two nights for eight pairs**: RAW's first night took four of them, their winners were read, the next RAW took the other four.

Chain B, three as expected, then off plan:
1. **A custom show** (NXT on Tuesday by the plan): "show:nxt day 85: 110 against 160" and the second semi-final on NXT's card; both read on leaving.
2. **Two at once**: Raw Cup's semi-finals on RAW and their results; Blue Cup's on SmackDown four days later and theirs; and Raw Cup's final on the next RAW - each on its own show, neither in the other's way.
3. **The #1 contender's row changed by our final**: a final between 160 and 161 on RAW; the row for the WWE title read 110 before, **160 right after the final's result** (and 110 again when the game's own contender match of the same night was simulated after it - the game's own doing, the later match wins the row).
4. **A save, then an older save loaded - not done.** The route's "leave the hub and save" did not get the game to write its save file in this state (after "next show"): the game built the save - the brackets' copy for it was written - but the file on disk stayed the first day's. So the next launch started on day 84 with a bracket from after day 84's round. Two things came of it:
   - a real gap, put right: a round is read as its day is left, so the bracket then belongs to the day after - it was stamped with the day itself, and a save still on that day kept it. It is stamped day + 1 now, and such a save takes the tournament off (there is no copy for it).
   - the check itself still has to be run: with the save really written (the route to be seen with shots first), the newer save, then the older file back - the bracket of the older save's copy must come back.
- Not seen after this round: the bracket page during a tournament (THROUGH / OUT) and at its end (WINNER); cancel; a played tournament match; the older save.

### 36.8 Tournaments: the third round of launches (24 November 2026)

Before the launches, by Main's word: **on a #1 contender final's night the game's own #1 contender match for the same title is a plain match.** The game's regular card with kind 10 or the contender label for that title loses both (flags bit 02 off, kind 0) when our final is placed, and a line says so. Only the same title's, only on the final's night, only when the prize is the contender's place.

Chain C, in `runs\svrtest\game2`:
1. **The label taken off**: a final between 160 and 161 on RAW with the game's own contender match for the WWE title on the same card - "raw day 84 match 4: the game's own #1 contender's match for title 0 is a plain match tonight (the final decides)"; every match simulated; the WWE row at the end of the night **160, the final's winner** (in 36.7 it had gone back to the game's own winner).
2. **The bracket pages**: during a tournament the people read THROUGH or OUT pair by pair (`bracket_through_out.png`: BIG SIXTEEN - QUALIFYING NIGHT); a finished one reads OVER and WINNER with the name (`bracket_winner.png`). Seen there and changed after: a finished tournament's help read "X: CANCEL THE TOURNAMENT" - it reads "X: TAKE IT OFF THE LIST" now, and the question "TAKE <NAME> OFF THE LIST? / A: TAKE IT OFF / B: KEEP IT - ITS WINNER KEEPS THE PRIZE" (built, not seen).
3. **The save - why it was never written.** Shots of the leaving steps show the game's two questions: "Are you sure you want to save ...?" (`save_question.png`) and then, a save being there already, "Are you sure you want to overwrite ...? All previous progress ... will be lost." (`overwrite_question_no_first.png`) - **both with NO under the cursor.** The route answered the first with LEFT, A and the second with A alone: NO, and the game went on to "continue without saving?". So: the route's fault, not the game's and not ours. The right steps: B, B, LEFT, A, LEFT, A.
   - It also shows the order the design counted on (36.4): the game builds the save - our copy is written - **before** the overwrite question. A player who answers NO there has our copy one save ahead of the file; the copy kept from the save before is the file's. Twice NO in a row and neither copy is the file's: then only the tournaments that have not moved since the file's day stay (the day + 1 stamp of 36.7).
- Still to run: save, a newer save, the older file back, with the right steps. Not seen: cancel on the page, the take-off question, a played tournament match.

### 36.9 The older-save check: run, and a fault it found (24 November 2026)

Chain D in `game2`, with the right leaving steps (B, B, LEFT, A, LEFT, A) and a finished tournament riding along:
1. **A save after the first round**: the game's save file written; our copy "save 87 1CE105E5".
2. **That save loaded, played on to the final, saved again**: "tournaments - 2 with this save (day 87)" on loading; the final "won by 161"; the second save written.
3. **The older file put back and loaded - OFF PLAN**: "tournaments - 1 taken off: they belong to a later day than this save's (day 87)" - the fallback, not the kept copy. Nothing wrong was shown (the save's day has no bracket from after it), but the bracket of that save was gone, not brought back.

**The cause** is in the files after the second save: `.sav` and `.bak` both read "save 94 CFE0399F". The game builds a save **twice** when it overwrites - once before its "overwrite?" question, once as it writes - and each time the copy there was moved to "the one before". So the second build pushed the first build's copy (the same save) over the older save's. **The shows' side file (`extra.bin` / `extra.bak`, in main since the cards) keeps its copies the same way and has the same fault.**

**Potential fix, built, not run**: a copy is kept as "the one before" only when it belongs to another save (day and block hash differ); the same save built again replaces its own copy. Both files.

Also seen: a finished tournament's help reads "X: TAKE IT OFF THE LIST" (`finished_take_off_help.png`). The question after X was not in the shots (they ended before it).
- Still to run: the three launches again with the fix (the older file back must read "the copy kept from the save before"). Not seen: cancel, the take-off question, a played tournament match.

### 36.10 The older-save check with the fix (24 November 2026)

The same three launches in `game2`, this time with a stock week plan (`mon=raw`) so that the shows' side file is written with each save as well:
1. **First save** (day 87): tournaments' copy "save 87 817C854E"; side file day 87, the same hash; no "one before" yet - the second build of the same save replaced its own copy, both files.
2. **Loaded, played to the final, saved** (day 94): copy "save 94 06735D14", **the one before "save 87 817C854E"**; side file day 94 / 06735D14, **the one before day 87 / 817C854E**. (Without the fix both read the day-94 save.)
3. **The older file back, loaded**: "tournaments - 2 with this save (day 87, the copy kept from the save before)" - the bracket of that save back: Keep at its final's pair, not yet fought, where the newer save had it won.
- The side file's part of the fix stands on its own: it touches only `WriteSide` and needs nothing of the tournaments.
- Not seen: the take-off question (X was pressed, the shots show the bracket page before and after, not the question), cancel, a played tournament match.
- Seen after (one more launch): X on a finished tournament asks "TAKE DONE CUP OFF THE LIST? / A: TAKE IT OFF / B: KEEP IT - ITS WINNER KEEPS THE PRIZE" (`take_off_question.png`); B went back to the bracket. The two launches before had caught it too - the shots looked at were the ones after B. Not seen still: A on the question (the line going), cancel of a running tournament, a played tournament match.

## 37. Stage (j): brand-exclusive pay-per-views and a show's own belts - a design from what is known (nothing built; 24 November 2026)

### 37.1 What the game does, as far as it is read or seen

- **One pay-per-view a month**, the last Sunday, show type 5. Its card is six regular cards built by the pay-per-view job from the month's script set (`UNIVERSE.md` 4.5, 6.1). In every run so far all six were **title matches**: titles 5, 12, 4, 11, 1, 0 - RAW's United States, the tag team title, SmackDown's Intercontinental, RAW's Divas, SmackDown's World Heavyweight, RAW's WWE - each champion against the title's contender row (`P + 20776`). The Women's title (7) had a contender and no match.
- The script's title codes are fixed numbers turned into titles by `sub_825C7150`, which we hook already (EDIT CHAMPIONSHIPS, section 19): a belt moved into a brand's place is booked in that place.
- **The contender rows are cleared the day after the pay-per-view**, all eight.
- The pay-per-view's name is a string by month (`sub_82443410`, hooked for the custom shows' names), its loading picture `/LOAD/UN01-12`, its arena by month, its hub logo one of four widgets by month.
- What is ours already: cards written by the port (section 22), title and contender matches on weekly shows (23), the list filled up to 8 rows, the pay-per-view's too (30), tournaments whose final is a contender's match or a vacant belt's title match (36), typed names (28).
- Not read: how the job picks the people of a record (the selectors); whether a pay-per-view script ever books a match without a title.

### 37.2 Brand-exclusive pay-per-views - the plan

**A setting a month**, twelve rows on the PAY-PER-VIEW page of EDIT SHOWS under MATCHES, each named as the game names that month's event: BOTH BRANDS (the game's own) / RAW / SMACKDOWN / one of the player's shows (it counts as its base show's brand; its own belts once 37.3 is built). Stored as a line in `extra_matches.txt` (`ppv-brands=both,raw,smackdown,...`).

On an exclusive event's day, as its cards arrive (the place the list is filled from already):
1. **A title match of the other brand is taken off the card**: its card becomes a match of the event's brand, written by the port as the extra matches are - people of the brand not yet on the card, by rank, existing teams first. The tag team title is both brands': its match stays when its champions are the event's brand's, else it goes the same way.
2. **The other brand's contenders are not lost**: their rows are put aside before the game clears them the day after and put back after it, so they stand for the next event their brand is on (side file, tied to the save as the rest).
3. **The brand's fourth belt gets its match**: the game never books the Women's / a fourth belt on the pay-per-view; an exclusive event has the room, so the first freed card is that title match when its row has a contender.
4. The other brand's people are not on the card at all, so nothing of theirs moves that night; the extra matches (7, 8) are the brand's own as well.

What is deliberately left alone: the job itself (the cards are changed after it, as everywhere else in this feature), the event's name, arena, logo and loading picture.

Risks to settle in the first launches: that a card changed after the job is not rebuilt by the booking poll (it copies only into cards whose state is 0 - ours are written with the state the game's own have; seen holding for the weekly title matches); the rows' put-aside around the clearing day in a save / load; a month where the brand has fewer than four belts with contenders.

### 37.3 A show's own belts - the plan (section 20, with what has been learnt since)

The fourteen titles are all the game has; seven are in no brand's place in a new Universe (WWE Tag, World Tag, Cruiserweight, Hardcore, ECW, WCW, Million Dollar). **CREATE BELT** gives one of those to a show:
- the page: SHOW (a custom show; RAW and SmackDown change theirs on EDIT CHAMPIONSHIPS), PLACE (world / tag team / mid-card / women's - a tag team title only in the tag team place), TITLE (the free ones), NAME (typed; shown wherever the game writes the title's name - the title mods' string table does this for a mod's name already), START (vacant, or the top of the show's ranking as champion);
- a show has up to four, one a place; a place without an own belt stays the base brand's;
- **vacant belts work now**: a tournament for the belt crowns it (36.5), and the page offers to make one;
- defended on the show: while the show is the current one, the table's readers answer with its belts (section 20 point 2), with contender rows of its own beside the save (point 3);
- its big night: the show's own title matches by its TITLE MATCHES setting (23) and, with 37.2, the pay-per-views set to that show.

Titles beyond the fourteen (new-title mods) stay behind their own gate; nothing here depends on them.

Order of work: 37.2 first (it is made of pieces that are built), then 37.3's switch with shared contender rows, then its own rows, then CREATE BELT's page and the typed name.

### 37.4 CREATE PAY-PER-VIEW - what it can be

The game has one event a month and switches on the month everywhere (name, arena, logo, loading picture, script). Two readings of the row:
- **(a) the month's event made the player's own**: pick a month, type a name, pick the brand (37.2) and the number of matches. The typed name replaces the event's name wherever the game writes it; the logo, loading picture and arena stay that month's unless a look is picked (a later step, with Rendering, as the stock shows' looks).
- **(b) a second big night in a month**: a show that happens once a month (or once a year) on a chosen day, built on the custom shows (name, arena, look, up to 8 matches, the brand's title matches that night). It needs the week plan to learn "only in week N" and, for a yearly one, the month. Larger; it does not touch the game's own event.

### 37.5 Questions for the user

1. Brand-exclusive: a setting for each of the twelve events (BOTH / RAW / SMACKDOWN / one of your shows) - is that the wish, or one switch for the whole year (for example alternating RAW, SmackDown, both)?
2. The matches that replace the other brand's title matches: plain matches of the brand by ranking (as the extra matches), or should the first of them be a #1 contender's match?
3. The other brand's contenders: keep their place for the next event their brand is on (proposed), or give them their title match on their own weekly show that week?
4. The tag team title on an exclusive event: only when its champions are of the event's brand (proposed), or always?
5. CREATE PAY-PER-VIEW: (a) the month's event renamed and set up, (b) a second big night of your own, or both - and if both, which first?
6. CREATE BELT: is "one of the seven titles no brand uses, with a typed name" what is meant, up to four a show and one a place? Or must it be a brand-new title with its own belt picture (that waits for the new-title mods)?
7. A created belt's first champion: vacant with a tournament offered (proposed), or the show's top-ranked superstar at once, or the player's pick?

### 37.6 The user's answers and brand-exclusive pay-per-views as built (24 November 2026; built, not run)

The answers: a setting for each of the twelve events; the first replacement is a #1 contender's match of the event's brand, the rest plain matches by ranking; **the other brand's title matches are on that brand's weekly show that week** (not held for its next event - 37.2's point 2 is dropped); the tag team title is on an exclusive event only when its champions are of the event's brand; CREATE PAY-PER-VIEW is (a), the month's own event renamed and set up; CREATE BELT is one of the seven unused titles with a typed name, vacant at first, crowned by a tournament. Exclusive events first, then own belts.

Built:
- **The setting**: `extra_matches.txt` has a line `ppv-brands=` with twelve words, a month of the day counter each (28 days a month, month 3 the first of a new Universe): `both`, `raw`, `smackdown` or `show:<folder>` (the show's base brand; a show built on Superstars counts as both).
- **The page**: EDIT SHOWS -> PAY-PER-VIEW has MATCHES and then twelve rows, the events by the game's own names (strings 27103-27114) in the Universe year's order, eight at a time with the cursor's in sight; left / right: BOTH BRANDS / RAW / SMACKDOWN / each of the player's shows on RAW or SmackDown. Written on leaving the page.
- **The night** (`ExclusiveNight`, from the place the list is filled): once the six cards are booked and none played, each title match of a belt that is the other brand's alone - or both brands' with a champion of the other brand (the roster record's Universe brand, +17) - comes off. In the freed places, in order: a belt of the brand's own that has a champion and a number one contender and no match that night (the fourth belt the game leaves out); **one #1 contender's match for the brand's world title** (label and kind 10, the two highest of the brand's world and mid-card rankings who are not on the card); then one-on-one matches by ranking. The extra matches (7, 8) take the brand's people only.
- **The other brand's week**: on its weekly show in the event's week (the month's fourth week; the stock show, or a show built on it when the plan has no stock one), each of its belts with a champion and a number one contender gets its title match - a booked card of the right shape, the one about that title first - champion against the contender. Its other settings (TITLE MATCHES) see a title match already there and add none.
- **The night's new contender is kept**: the game clears every contender row after a pay-per-view. As the day is left the winner of the night's #1 contender's match is read, and put back in the title's row once the game's pass is over - only if the row is empty then; a log line says what the row held.

Not known until run: whether the game clears the rows in the advance itself or later (then the winner would be cleared after being put back - the log line and the next shows will tell); a plain card in a pay-per-view's regular slot (the weekly title matches are changed cards, these are written ones); the event's week when the brand's show has fewer fitting cards than belts with contenders. Not built yet: the event's typed name (CREATE PAY-PER-VIEW), own belts.

### 37.7 Brand-exclusive pay-per-views: the first launches (24 November 2026)

In `runs\svrtest\game`, two launches as planned, then the page once more after a fix.

**The page** (`proof\ppv\page_first_events.png`, `page_last_events.png`): PAY-PER-VIEW has MATCHES and the twelve events, eight at a time, scrolling with the cursor; BACKLASH set to RAW and the last, WRESTLEMANIA XXVI, to SMACKDOWN; on leaving "pay-per-view brands - both,both,smackdown,raw,both,..." and the same line in the file. First seen with every event named "* TONIGHT": the game's show-name strings for a pay-per-view are a logo mark and that word - the name itself is a picture. The rows now take **the name of the month's arena** (string 0x9C42 + arena, the table of `UNIVERSE.md` 4.7): BACKLASH, EXTREME RULES, THE BASH, NIGHT OF CHAMPIONS, SUMMERSLAM, HELL IN A CELL, BRAGGING RIGHTS, SURVIVOR SERIES, TLC, ROYAL RUMBLE, ELIMINATION CHAMBER, WRESTLEMANIA XXVI (seen; three had "PPV " in front - taken off after, not seen).

**A month by simulation, Backlash RAW's** (a new save, every show simulated; `proof\ppv\month_raw_event.txt`):
- The rows filled through the month as the game does: WWE 110, Intercontinental 276, United States 261, Divas 292, the tag team pair 131 / 321.
- **SmackDown, day 109 (the event's week)**: "match 2 - title 4 is defended here this week (the pay-per-view is the other brand's): champion 275 against the number one contender 276". The World Heavyweight and Women's titles had no contender when the show began.
- **Backlash, day 111**: the two SmackDown title matches off - "match 3 - a #1 contender's match for title 0: 102 against 160" and "match 5 - a match of the brand: 271 against 145". The tag team title's match stayed (its champions RAW's). RAW's four belts were all on the card already, so the left-out-belt step had nothing to do. The night simulated without error; the row for title 0 went to 102 with the contender match's result.
- **The day after**: "pay-per-view left - title 0's number one contender is 102 (... the row was 512 after the game's pass)" and the rows read 102 512 512 512 ... - **the game clears the rows inside its advance, and the put-back holds.**

Two things the run showed, changed after it (built, not run):
- "has no number one contender" was logged every frame of the day (1700 lines): once a day now.
- **A contender made on the weekly show of the event's week itself** (the World Heavyweight row went to 267 during day 109's show, after the show's cards were set): his title match came off the pay-per-view and the row was cleared the day after - a contender lost. Now the other brand's contenders who had no title match on their show that week keep their row over the game's clearing (the same put-back), for the month to come.
- Not seen: an event set to SmackDown (the Women's title as the left-out belt) or to a custom show; the tag team title with the other brand's champions; a played match on an exclusive night; the kept contender's line.

### 37.8 A month with the event SmackDown's (24 November 2026)

One more month by simulation in `runs\svrtest\game`, Backlash set to SmackDown (`proof\ppv\month_smackdown_event.txt`), as expected:
- **RAW, day 105 (the event's week)**: "match 4 - title 0 is defended here this week: champion 139 against the number one contender 110" and "match 1 - title 5 ...: champion 218 against ... 261"; the tag team title and the Divas title had no contender yet - each said once (the line no longer repeats).
- **Backlash, day 111**: RAW's four title matches off (United States, tag team - its champions RAW's - Divas, WWE). In their places: "match 1 - the brand's own title 7: champion 182 against the number one contender 164" (**the Women's title, which the game never books on a pay-per-view**), "match 2 - a #1 contender's match for title 1: 103 against 276", and two matches of the brand. The night simulated without error.
- **The day after**: "title 11's number one contender 291 had no title match this month: kept for the month to come" (the Divas contender, made after RAW's show), "title 1's number one contender is 103"; the rows read 512 103 512 512 512 291 512 512. The WWE and United States contenders, who had their matches on RAW, were cleared as the game does.

Two things it showed, changed after (built, not run):
- **The main event was a plain match**: the game's last card was RAW's WWE title match, and a match by ranking was written there. Now, when the last place is one of the changed ones, the brand's world title match (else its last title match) changes places with it.
- **The tag team contenders were not kept** (the belt is both brands', its champions RAW's, their match off the card): a both-brands belt with the other brand's champions is treated as that brand's for the keeping too.
- Not seen: those two; an event set to a custom show; a played match on an exclusive night.

### 37.9 The SmackDown month again, and the event-name strings (25 November 2026)

The same month once more (`proof\ppv\month_smackdown_event_2.txt`), as expected, with the two changes of 37.8 seen:
- **The main event**: after the four RAW title matches came off, "the title match of match 5 is the main event (it changed places with match 6)" - the World Heavyweight title match last, the match by ranking in its old place. The night simulated without error and the #1 contender's match set the row (176).
- **The tag team contenders kept**: "title 12's number one contender 131 had no title match this month: kept for the month to come", beside the Divas contender (292) and the night's new World title contender; the rows the day after: 512 176 512 512 512 292 131 321.
- Seen in passing: the two tag team contenders (131, 321), free that night, were put against each other in a match by ranking. Nothing wrong for the game; a team's two members could be kept apart from each other in these matches - not done.

**The event-name strings** (test aid `SVR2011_TEST_UNIVERSE_STRINGS=<from>-<to>,...`, log only): a show's name in text is one private-use character and words - U+E145 RAW, U+E146 SmackDown, U+E147 Superstars, U+E148 to U+E153 the twelve events from month 3 on (the font draws the logo for it). 27100-27114 are "<logo> TONIGHT", 27120-27131 "<logo> THIS SUNDAY" and 27220-27231 "<logo> %d WEEKS AWAY", the last two in the order month 3, 4 ... 11, 0, 1, 2. So an event's typed name can stand in the logo character's place in these 36 strings (the ticker); the hub's logo picture, the loading picture and the arena stay the month's.

### 37.10 CREATE PAY-PER-VIEW as built (25 November 2026; built, not run)

The user's reading (a): the month's own event renamed and set up.
- **The row**: CREATE has a fourth row, CREATE PAY-PER-VIEW. A opens the pay-per-view's page (the one EDIT SHOWS has) under that title, the cursor on the first event.
- **An event's row**: left / right whose night it is (37.6); **Y types its name** with the game's keyboard, starting from the name it has; X gives it the game's own name back. The row shows the typed name, and the help line the game's own while one is typed. Written on leaving the page: `extra_matches.txt`, a line `ppv-name-<month>=<text>` an event (upper case, 24 characters).
- **Where the name shows**: in the 36 strings of 37.9 - "<name> TONIGHT", "<name> THIS SUNDAY", "<name> %d WEEKS AWAY" - in the logo character's place (the string lookup's hook, the option alone). The hub's logo picture, the loading picture and the arena stay the month's, by the user's word.
- The number of matches stays one setting for every event (the page's MATCHES row).
- Test aid: `SVR2011_TEST_EDIT_GOTO=ppv`.
- To see: the row in the menu (four rows in CREATE's frame), the page's title, typing, the ticker with the name, and whether a line already on screen changes at once or with the next time the hub builds it.

### 37.11 CREATE PAY-PER-VIEW: the first launch, and team-mates kept apart (25 November 2026)

**Team-mates apart** (Main's word after 37.9): in the port's one-on-one matches by ranking - an exclusive night's and a show's added matches - the second superstar is never of a tag team the first is in (the save's team table). Built, not run.

**The launch** in `runs\svrtest\game`, then one short one for the ticker (`proof\ppv\create_ppv_launches.txt`):
- CREATE shows four rows, CREATE PAY-PER-VIEW the last (`create_menu_four_rows.png`); A: "CREATE PAY-PER-VIEW chosen", the page under that title with the cursor on the first event.
- Y, "Night of Glory" typed with the scripted keyboard, ENTER, right: the row reads NIGHT OF GLORY - < RAW >, the help "Y: NAME THE EVENT.  X: ITS OWN NAME: BACKLASH" (`create_ppv_page_named.png`; the three "PPV " prefixes are gone too). On leaving: "pay-per-view of month 3 - named "NIGHT OF GLORY"", the brands' line, and the file has `ppv-name-3=NIGHT OF GLORY`.
- **The ticker - not seen yet.** After the name was written the ticker went on showing the Backlash logo and "4 WEEKS AWAY": the hub builds that line when it opens, before the name. In the second launch, the name in the file from the start, the log has "string 27220 asked: month 3's event, its typed name" five times as the hub opened - the game asked for the line and got the name - but the shots were taken with the match list open, where the ticker shows only the match under the cursor. So: the lookup works; the line on screen is still to be seen; and a name typed in the hub shows in the ticker from the next time the hub is opened.
- Seen and changed after: with the cursor on the new row the panel showed CREATE SHOW's description - it has its own now ("A MONTH'S EVENT MADE YOURS: ITS NAME, WHOSE NIGHT IT IS. / ITS LOGO AND ARENA STAY THE GAME'S."; not seen).
- **The ticker, seen** (one more short launch, the name in the file, the cursor in CREATE where the ticker goes through its lines): **"NIGHT OF GLORY 4 WEEKS AWAY"** in the ticker's own lettering, between the main event's line and "RAW TONIGHT" (`ticker_typed_name.png`). The new row's own description shows in the panel too. By Main's word a name typed in the hub showing from the next time the hub opens is fine for now; a cheap way to build the line again at once is to be taken if one turns up. Not seen: "<name> TONIGHT" and "THIS SUNDAY" (the event's own day and week), X on an event's row, a name of the full 24 characters.

## 38. Own belts and CREATE BELT - what the code says, a fault found on the way, and the build plan (25 November 2026; read, the fault's fix built, not run)

### 38.1 How the game finds a title's contender row (read from the code)

`sub_825B6BE0(list, title, slot)` is `list + 4 * sub_825B6B68(-, title, slot)`, and `sub_825B6B68` is short: **title 12 with slot 1 is row 7; any other title's row is its place among the titles 0-13 for which `sub_828BDA98` says "one of Universe's"**; -1 (no row) for a title that is not. Stock: 0, 1, 4, 5, 7, 11, 12 - rows 0-6, and 7 for the tag team title's second contender. Eight rows of four bytes in the save, nothing checks the eighth.

What follows from it, with EDIT CHAMPIONSHIPS' own belts (where `sub_828BDA98` answers from our table):
- **The rows move with the table.** RAW's mid-card belt set to Hardcore (8) in place of United States (5): the Universe titles are 0, 1, 4, 7, 8, 11, 12 - the Women's title is row 3 now, Hardcore row 4.
- **A tag team title other than 12 has one row**: its second slot is its first again (both contenders written to one place).
- **Two different tag team titles make eight titles**: title 12's own row is then 7 - the same as its second contender's. And a ninth would be past the table: not possible today (eight places), **but every own belt counted as "one of Universe's" would be** - section 20's point 2 as written would write past the save's rows.

### 38.2 The fault (in main since stage (b)), and its fix

The port's own reading of the rows used a fixed list (WWE 0, World 1, Intercontinental 2, United States 3, Women's 4, Divas 5, tag 6 and 7). With moved belts that is **another title's row**: a weekly title match "against the number one contender" (23), and now an exclusive night's and its week's title matches (37), would take the contender of a different title - held back only by the checks that he is not the champion. With the game's own belts the fixed list is right, which is why no run showed it (every run of those had stock belts).

Potential fix, built, not run: one function gives a title's row as the game does (the place among the table's titles, row 7 for title 12's second, none for another tag team title's second), and every reader and writer of ours uses it - `ExtraUniverseMatchesTick`, the exclusive night, the kept contenders. A tag team title other than 12 gets no title match "against the number one contenders" from us (one row cannot hold a team); it keeps the booked challengers.

### 38.3 Own belts - the build plan

A custom show's own belt must not be "one of Universe's" for the row count (38.1), yet it needs contenders, rankings and title matches. So:

1. **The list**: `extra_titles.txt` gets a line a show, `show:<folder>=<world>,<tag team>,<mid-card>,<women's>` with `-` for "the base brand's". A title may be in one place only (the brands' table counts). CREATE BELT writes it.
2. **Rows of their own**: the game's row lookup is hooked already for the new-title mods (`sub_825B6BE0`, title_new.cpp); an own belt's title gets a row in guest memory there (two ids - so a tag team belt of a show has both contenders, which the game's own rows cannot give it), kept in the shows' side file with each save. The brands' eight rows stay exactly the game's.
3. **Defended on its show**: while the show is the day's show, the two table readers and the booking's title code answer with the show's belt in a place that has one (the switch made where the cards and the rankings change over - arrival, the advance, save and load). `sub_828BDA98` and the class function say yes / the class for an own belt at all times, the row count apart (it is done in our hook of the lookup, not by the game's loop).
4. **Vacant at first**: the holder table has all fourteen titles; a created belt's holders are emptied (asked first when the title has a champion from outside Universe). CREATE BELT ends by offering CREATE TOURNAMENT for it (prize: the belt) - the crowning is built (36).
5. **Its name**: typed; shown through the title mods' string table for that title (name, "<name> CHAMPION" forms) - the same route a title mod's `name=` takes; a title mod on the same title wins.
6. **Its big nights**: the show's TITLE MATCHES setting, and the pay-per-views set to that show (37) - there the show's belts are "the brand's".
7. **CREATE BELT's page**: SHOW, PLACE, TITLE (the free ones), NAME (typed), then MAKE; a list of the show's belts with X to give one back.

Order: 2 and 3 with a test aid first (one show, one belt, seen booked and defended; rows and save / load), then 4 and the page, then 5, then 6. Risks to watch from the first launch: the hand-over after a match and the "no holder" pass run on the table of the day; the rankings screen's fixed four rows a brand; a belt of a show that is not on that day must be left alone by both.

Open questions for Main / the user: none needed to start - the user's answers of 37.6 cover it (one of the seven unused titles, a typed name, vacant, crowned by a tournament).

### 38.4 Own belts, step one as built (25 November 2026; built, not run)

- **The list**: `extra_titles.txt` lines `show:<folder>=<world>,<tag team>,<mid-card>,<women's>`, `-` for a place that stays the base brand's; a title a brand or an earlier show has is refused (logged). The editor's writing of the brands' lines keeps the shows' lines.
- **For the hooks**: an own belt is "one of Universe's titles" with its place's class at all times (`ExtraUniverseBeltClass`, which title_new.cpp's two hooks ask already); while its show is the day's show (taken once a frame and right after the advance, a RAW- or SmackDown-based show), the two table readers and the booking's title code answer with it in its place.
- **Rows**: `ExtraUniverseOwnRow(list, title, slot)` - an own belt's two contender places in guest memory (one block for the fourteen titles), and, while any show has a belt of its own, the brands' titles' rows by our table alone (so the game's count never shifts them or runs past the eighth). **One call-out added in title_new.cpp's hook of `sub_825B6BE0`** (one hook a function; it is the title-mods work's file). The port's own readers of the rows go the same way.
- Test aid `SVR2011_TEST_HOLDER=<title>:<id>` (a champion for a belt without one).
- Not built yet: the own rows in the side file (they are lost with the game's end - a contender made is gone until the next contender's match), their clearing after a pay-per-view, vacating on creation, the page, the name, the pay-per-view side.
- To see first: NXT on Tuesday with Hardcore as its mid-card belt - the booking's cards about title 8, a title match for it, the hand-over; RAW's own cards before and after untouched; whether the game lists contenders for a title whose brand it does not know (`sub_825AF0F0` takes the title's brand's people).
### 38.5 The contender rows with a moved belt: seen (25 November 2026)

On a branch with this fix alone (off main), one hidden launch in `runs\svrtest\game` - RAW's mid-card belt the Million Dollar title (held by 261 in the test save), `raw=weekly`, RAW's four cards about that title (the card aid), and a test aid `SVR2011_TEST_CONTENDER=<title>:<id>` that writes a contender once the hub is up and logs, for every title, the row the game's own lookup gives (`sub_825B6BE0`, asked from the game) beside the port's (`proof\rows\moved_belt_rows.txt`):
- **The rows agree**, title by title: WWE 0, World Heavyweight 1, Intercontinental 2, Women's 3, Divas 4, the tag team title 5 and 7, Million Dollar 6; no row for the titles outside the table. (The fixed list had Women's 4, Divas 5, the tag team title 6 and none for Million Dollar.)
- **The weekly title match takes the right contender**: "raw day 84 match 1 - a title match for title 13: champion 261 against the number one contender 104", the row read back as 104 at place 6 beside the Divas contender at 4.
- Two launches: in the first the aid wrote the contender before the save was loaded (the load wrote over it; the aid waits for the hub now) - the rows already agreed there. In the second the game started late and the title screen's step took over a minute; its log's line of the hub's match preview looked like a match under way and the game was stopped by its PID before the route's last wait - after every line above was in the log. Nothing of the fix was off.

### 38.6 Own belts, step one: the first launch (25 November 2026)

One hidden launch in `runs\svrtest\game` (`proof\belts\nxt_hardcore_first.txt`): NXT on Tuesday by the plan, `show:nxt=-,-,HARDCORE,-`, `show:nxt=weekly,shown`, the Hardcore title's champion set to 175 by the test aid; RAW simulated, then NXT. As expected:
- "show nxt - its own belts: world -1, tag team -1, mid-card 8, women's -1" as the file is read; RAW's Monday as ever.
- As the calendar arrives on Tuesday: "the day's show defends its own belts - ... mid-card 8 ...", and at once "show:nxt day 85 match 1 - **a title match for title 8: champion 175 against the booked challenger 261**" - so the booking made one of NXT's cards about title 8 (the booking's title code answered with the show's belt) and the show's weekly title match took it. The night simulated without error.
- RAW's contender row read 0 after Monday where the runs before read 110: the simulated #1 contender's match went to the other man (id 0 is the test save's created superstar, DEFAULT, who is in that match) - taken as chance, not checked further.
- Not seen: a contender made for the own belt (its rows beside the save), the belt changing hands, the rankings page for it, RAW's shows after an NXT night, a save and a load.

### 38.7 Own belts: the rest as built (25 November 2026; built, not run)

- **The rows kept**: the own belts' contender rows are one more part of the shows' side file (mark `XRW1`, after the rankings), written with each save and read with it; a side file without the part means "nobody". They are cleared when the game clears its own - the day after a pay-per-view - before the kept contenders are put back.
- **CREATE BELT**: a fifth CREATE row. Its page: SHOW (the player's shows on RAW or SmackDown), PLACE (world / tag team / mid-card / women's), TITLE (the titles no brand and no show uses that fit the place), then MAKE IT THE SHOW'S BELT - the title's holders and contenders are emptied (**vacant**), the file written, the message says a tournament crowns it. A place that has an own belt shows it and offers GIVE THE PLACE BACK (the title keeps the champion it has). EDIT CHAMPIONSHIPS passes over a show's own belt.
- **CREATE TOURNAMENT** offers a show's own belts in the places it has them (the same three singles places).
- **The pay-per-view side**: an event set to a show (37) takes the show's own belts as the night's four - a title match of the base brand's belt in such a place comes off like the other brand's, and that belt is defended on the brand's stock show in the event's week.
- Test aid: `SVR2011_TEST_EDIT_GOTO=belt`.
- **Not built: the typed name.** The user's CREATE BELT has one; a title's name is written through the title mods' string table (`TitleModString`, title_mods.cpp - another chat's file), which has no way in for a name from outside a mod yet. Until then the page shows the game's name of the title.
- Not known until run: a tournament for an own belt takes its people from the game's ranking of the title - whether the game ranks anybody for a title outside the brands' table is not seen; what the booking does on the show with the belt vacant (the game books "#1 contender's" matches for a vacant belt - 19).

### 38.8 CREATE BELT and a vacant own belt's night: seen; the typed name as built (25 November 2026)

Two hidden launches in `runs\svrtest\game` (`proof\belts\create_belt_and_vacant_night.txt`), both as expected:
- **The page** (`create_belt_page.png`, `create_belt_made.png`): CREATE's fifth row; SHOW NXT, PLACE MID-CARD, TITLE going through the free titles (Cruiserweight, then Hardcore), MAKE IT THE SHOW'S BELT. After A: "show nxt - place 2: title 8 is its own belt, vacant", the row TITLE reads HARDCORE - ITS OWN, the last row GIVE THE PLACE BACK, the message "MADE, AND VACANT: CREATE TOURNAMENT CROWNS IT."; the file has `show:nxt=-,-,HARDCORE,-`. (Changed after: the cursor leaves that last row once the belt is made - a second A would have given it back.)
- **RAW's Monday, the row and its match** (Main's question on 38.6): "day 84 left - a #1 contender's match for title 0 (table 1, card 3; kind 10, flags 00): 0, 110 - won by 110; the title's row holds 110". The match is between id 0 (the test save's created superstar) and 110, and the row is its winner. So the 0 of 38.6 was the other man winning that match - the two results there are, and nothing of ours writes that row on a Monday.
- **NXT's Tuesday with the belt vacant**: the game booked **two "#1 contender's" matches for title 8** on the show (label on, kinds 1 and 2 - not kind 10): won by 201 and 179, and the title's row stayed empty. That is the game's own way with a vacant belt (section 19: it labels the matches, makes no contender and crowns nobody) - the reason a created belt needs its tournament. The show's weekly title match went to the base brand's WWE title against its contender (NXT has no world belt of its own).
- Not seen: an own belt's contender made (the belt needs a champion first: a tournament for it), its rows through a save and a load, the belt changing hands.

**The typed name** (built, not run), by Main's word in title_mods.cpp itself: `TitleModOutsideName(key, name)` - a slot a title, put into the table of the strings that name a title at the start for every title no mod names (so the table is never changed while the game asks), counted only while it has a name, its texts under their own lock. The same strings a mod's `name=` reaches: the name alone, phrases with it, the "<name> Champion" forms. Ours: `extra_titles.txt` lines `name:<KEY>=<text>`; **Y on CREATE BELT's page**, on a place that has an own belt, types it (starting from the name it has); a belt given back loses its name; a title mod on the same title wins. The Unified tag team title has no entry in that table (it cannot be an own belt anyway: both brands have it).

### 38.9 An own belt's name seen; a tournament for it finds nobody - and why (25 November 2026)

One hidden launch in `runs\svrtest\game` (`proof\belts\belt_name_and_tournament.txt`): NXT's mid-card belt the Hardcore title with `name:HARDCORE=Iron Belt` in the file from the start.
- **The name in the game's own texts**: the strings that name the title read "IRON BELT" (776, 929, 27168) and "Iron Belt" (12415) - each in the case the game wrote its own, as a title mod's name is.
- **Typed on the page**: Y on the place, "North American Title", ENTER - "title 8 - named "North American Title"", the row reads NORTH AMERICAN TITLE - ITS OWN, the file has `name:HARDCORE=North American Title` (`belt_named_on_page.png`). CREATE TOURNAMENT's TITLE row shows the name for NXT too (`tournament_for_own_belt_page.png`) - our pages take an own belt's typed name wherever they name a title.
- **CREATE TOURNAMENT for it: "THE TITLE'S RANKING HAS 0 SUPERSTARS, 4 ARE NEEDED."** The game ranks nobody for a title outside the brands' table (the question left open in 38.7). Changed after (built, not run): a tournament for an own belt takes its people - and the bracket page's swaps - from **the base brand's ranking for the same place** (NXT's mid-card belt: RAW's mid-card title's ranking). And the page's PRIZE goes to "the title" by itself when the title picked has no champion.
- What the same finding means beyond tournaments, not solved: the game's own contender lists for an own belt are empty, so the game itself will not name a number one contender for it; contenders for an own belt come from our tournaments (prize: the #1 contender's place) and the show's weekly title match takes the booked challenger otherwise. A rankings page for an own belt would show nobody.

### 38.10 A created belt crowned by its tournament (25 November 2026)

Two hidden launches in `runs\svrtest\game` (`proof\belts\tournament_to_champion.txt`). The user's word on 38.9's limit: own belts ship as they are, the limit in the notes, a ranking of their own later.

- **The tournament made for the own belt**: "tournament "Crown" made - show:nxt, title 8, 4 people, prize the vacant title: 272,279,261,175" - the people of RAW's mid-card ranking (38.9's change), the prize the title by itself.
- **Played through by simulation**: NXT's Tuesday (day 85) the semi-finals - 279 beat 272, 175 beat 261; the next Tuesday (day 92) "279 against 175 - the final, for the vacant title"; **"title 8 holders 175/512"** as the final ended, "won by 175". A created belt, named on the page, has its first champion.
- The launch's summary says OFF PLAN for two lines of mine that expected the wrong words: the holder line's "(were ...)" part is not 512/512 in that log, and the show's one weekly title match went to the WWE title that week (the belts take turns, section 23) - not a fault of the build.
- **Seen and changed after** (built, not run): with a champion the game still books a match "#1 contender's" for the own belt each NXT night in the form it uses for a title it cannot rank (label on, kind 1 or 2) - **nobody becomes the contender** (day 99: "145, 160 - won by 145; the title's row holds 512"). Now, on a show's night, the first such match for an own belt that has a champion is made a real one (kind 10: the game's own pass writes the winner to the belt's row), a second one for the same belt loses its label. Then the show's title match for the belt has its number one contender like any other.
- RAW's contender rows again as their matches say (days 84, 91, 95: the row is the winner each time).

**For the notes (the user's decision):** a show's own belt has no ranking of its own in this version. The game's RANKINGS page lists nobody for it, and the game does not pick its challengers by rank: its number one contender comes from the "#1 contender's" match on the show or from a tournament, and a tournament for it takes its people from the base brand's ranking for the same place.

### 38.11 A contender for an own belt, and the rows through a save - first run (25 November 2026)

Two hidden launches in `runs\svrtest\game` (`proof\belts\contender_and_save_first.txt`): NXT's mid-card belt the Hardcore title with a champion by the test aid; RAW, NXT, Superstars, SmackDown, RAW simulated, a save on NXT's second night; then that save loaded and the night simulated.
- **The game makes a contender for an own belt** (38.10's change, seen in the second launch): "show:nxt day 92 match 1 - a #1 contender's match for the show's own title 8: its winner is the number one contender" and, as the day was left, "a #1 contender's match for title 8 (table 1, card 0; kind 10, flags 02): 145, 160 - won by 160; **the title's row holds 160**" - written by the game's own pass through the row lookup's hook into the belt's row beside the save.
- **RAW's row and its match, in one run** (the last word on 38.6): "day 84 left - a #1 contender's match for title 0 (...): 0, 110 - won by 0; the title's row holds 0".
- **A clash, changed after** (built, not run): on the first NXT night the match just made the belt's real contender's match was then taken by the show's weekly title match for the same belt ("match 1 - a title match for title 8: champion 175 against the booked challenger 160") - so no contender was made that night. The title match now leaves that card alone and takes another card about the belt (the second labelled one, made plain).
- **The rows through a save: the path ran, the proof is empty.** Because of the clash the belt had no contender when the save was made: "the own belts' contender rows written with the save: title 8: 512/512" (twice - the save built twice, 36.9), and on loading "side file extra.bin - ... read: title 8: 512/512", "save loaded on "NXT" (day 92 ...)". Written and read, but "nobody" both times: to be run again with a contender in the row.

### 38.12 A contender for an own belt, kept through a save and a load: seen (25 November 2026)

The two launches of 38.11 again on the fixed build (`proof\belts\contender_and_save.txt`), as expected with real ids at every step. (One run between them was thrown away: it had used a debug build from before the fix - a build command run from the wrong folder, an old log's last line read as its result. The kit's script now refuses to launch a build older than any file of `port\src`.)
- **NXT's first night (day 85)**: "match 1 - a #1 contender's match for the show's own title 8: its winner is the number one contender", "match 2 - a second ... a plain match", and the show's weekly title match on **match 2** - "a title match for title 8: champion 175 against the booked challenger 104" - the contender's match left alone. As the day was left: "a #1 contender's match for title 8 (table 1, card 0; kind 10, flags 02): 139, 110 - won by 139; **the title's row holds 139**".
- **The save, a week later on NXT's day**: "side file - the own belts' contender rows written with the save: **title 8: 139/512**" (twice: the save's two builds), the game's save file written.
- **That save loaded**: "side file extra.bin - the own belts' contender rows read: **title 8: 139/512**", "save loaded on "NXT" (day 92, kept in the save as day 91)", the show's own belts taken at once; the night simulated - a new contender's match for the belt, "won by 279; the title's row holds 279".
- Not seen: the belt defended against its number one contender (the show's one title match a week went to another belt both weeks after the row was filled), the belt changing hands in a title match, the rows' clearing after a pay-per-view, an event set to a show, a belt given back, a title mod on an own belt's title.

## 39. CREATE RIVALRY - a design from what is known (nothing built; 25 November 2026)

### 39.1 What the game has

- **One number a pair of superstars** (the pair table, `UNIVERSE.md` 3.2): above zero allies, below zero enemies, -128 to 127. MY WWE -> SUPERSTARS lets the player make two superstars allies or enemies (the menus set 50, 80 or 0).
- **It moves only by played matches**: the relationship pass after a match (about twenty small rules, 6.2) adds and takes away; a simulated show never runs it.
- **The booking knows rivals**: the match scripts' people selectors include "rival" (4.5; not decoded - how a rival is chosen, most likely by the lowest pair value on the brand, is to be read before building), and the cut-scenes are gated by such pairs (section 21).
- **No rivalry as a thing**: nothing has a start, a length or an end; there is no "this feud ends at the pay-per-view".
- Ours already: a pair's value set through the game's own setter (the test aid of section 35), cards written by the port, added matches, a pay-per-view's card changed after the booking (37), a list kept with the save (tournaments, 36.4), typed names.

### 39.2 What CREATE RIVALRY could be

A rivalry as a thing the port keeps - two superstars of a show, from a start to a final match:
1. **Made enemies** as it is created (the pair's value set low), so the game's own booking and cut-scenes treat them as rivals from that night.
2. **A match a week on their show**, written by the port as an added match (or in place of a plain one): one on one the first week, then by turns a tag team match with a partner each (an ally, or the next of the ranking), a match against the rival's partner, one on one again.
3. **The final match** at the pay-per-view that ends it (the next one their brand is on - with 37, the brand's own night), in the match type picked on the page; for the title when one of the two holds one and the page says so.
4. **The end**: the result kept on a RIVALRIES page (who won, the weeks' matches), the pair back to neutral or left as enemies.
- Kept in `extra_rivalries.txt`, tied to the save as the tournaments are (a copy with each save, the one before kept).
- Pages: CREATE RIVALRY (SHOW, the two SUPERSTARS from the show's people, ENDS AT, FINAL MATCH, FOR THE TITLE) and RIVALRIES (the running and finished ones, X to end one), as tournaments have.

To read before building: how the booking picks a "rival" and from which value on; which match rules the hub can start for a pay-per-view card of ours (the rule table, `MATCH_TYPES_RESEARCH.md`); that an added match of ours between enemies gets the game's own run-ins and cut-scenes or stays plain.

### 39.3 Questions for the user

1. What should a created rivalry do: only make the two enemies (the game does the rest by itself), or also get a match every week on their show from the port, and a final match at a pay-per-view? (Proposed: all three.)
2. Between two superstars only, or two tag teams as well? (Proposed: superstars first, teams after.)
3. Its length: until the next pay-per-view (proposed), or a number of weeks picked on the page?
4. The final match: a type picked on the page from a list (which types matter most - for example Extreme Rules, Steel Cage, Hell in a Cell, Last Man Standing, Ladder, TLC, Submission, I Quit), or left to the game?
5. When one of the two is a champion: can the final be for the title (a switch on the page)?
6. A name: typed (as shows and tournaments have), or none - the rivalry is called by its two superstars?
7. When it ends: the two back to neutral, or still enemies?
8. How many at once: one a superstar and as many as wanted overall (proposed), or a limit a show?

### 39.4 Read for the build (the code and MATCH_TYPES_RESEARCH.md; nothing run)

- **How strong a pair is** (`sub_825AF998`, read): the pair's number plus what `sub_825ADA48` adds for a registered team and for holding a tag team title together, kept to -128..127; then by its size - below 20 nothing, 20-29 level 1, 30-49 level 2, 50-79 level 3, 80-109 level 4, 110 and over level 5 - with the sign: plus allies, minus enemies. **Enemies for the game is level -2 or lower: -30 and below** (`sub_825AFA90`; allies +30 and above, `sub_825AFA58`). So a created rivalry sets the pair to -110 or lower for the strongest level, and "back to neutral" is 0.
- **Who reads it**: the hub's superstar pages (`sub_825AA2C8`), the team pass after a match, and the booking job - `sub_825CA5F8`, called from four of its people pickers - takes the raw value of a pair; the after-match pass's rules add to it. How the pickers weigh it (who counts as "the rival" of a selector) is still to be read with the first build.
- **Match types a final could be** - the game's one-on-one rules by number: Extreme Rules 0x4D, Steel Cage 0x3C, Hell in a Cell 0x31, Last Man Standing 0x3B, Ladder 0x37, TLC 0x48, Table 0x44, First Blood 0x29, Inferno 0x51, Iron Man 0x36. **I Quit and Ultimate Submission are not in this game** (the list of 39.3's question 4 named them wrongly). Whether a card of ours with such a rule starts from the hub like a plain one is to be seen in the first launch.

### 39.5 The user's answers and CREATE RIVALRY as built (25 November 2026; built, not run)

The answers: all three - enemies at once, a match a week on their show from the port, a final at the pay-per-view that ends it; two superstars (teams later), until the next pay-per-view; the final's type from a list, with a title switch when one of them is champion; a typed name; still enemies after it; any number at once, one a superstar.

Built:
- **The list**: in the tournaments' files, lines `#rivalry|name|show|a|b|rule|for the title|the pay-per-view's day|weeks|day on a card|state|winner|made|changed` (a comment to a build without them) - so a rivalry goes with each save, the copy before kept, exactly as a bracket does.
- **Made**: the pair's value set to -120 through the game's own setter (the strongest enemies), the end the next pay-per-view night the show's brand is on (with 37: not the other brand's own night).
- **A match a week** (`ExtraUniverseFillMatches`): on the show's night, the first added slot - one on one, the next week a tag team match with a partner each (the next of the ranking who is not the other's team-mate), by turns; the show's extra matches follow in the slots after it. Not on the day it is made, not on a tournament's night, and **not when one of the two is on the game's card that night** (said in the log) - they would wrestle twice.
- **The final**: on the pay-per-view's night an added match in the rule picked - or, for the title one of them holds, **the card's own title match for that title made theirs** (the rival in the challenger's place, the rule set); if the card has none, an added title match.
- **The result**: as the pay-per-view's day is left the final's card is read (finishing place 1 or 3), the rivalry is over with its winner; a rivalry whose pay-per-view passed without a final ends without one. The pair is left alone: enemies still.
- **Pages**: CREATE has seven rows now - CREATE RIVALRY (the name first; NAME, SHOW, DIVISION men's / women's, SUPERSTAR, AGAINST - the show's brand's rankings merged, without those already in a rivalry - FINAL MATCH, FOR THE TITLE, START) and RIVALRIES (each with its week and days left, or OVER and the winner; X ends one, asked first).
- The final's types: ONE ON ONE, EXTREME RULES, STEEL CAGE, HELL IN A CELL, LAST MAN STANDING, LADDER, TLC, TABLE, FIRST BLOOD, INFERNO, IRON MAN.
- Test aids: `SVR2011_TEST_EDIT_GOTO=rivalry | rivalries`.
- Not known until run: seven rows in CREATE's frame; a card with a gimmick rule on a pay-per-view (simulated, then played); how often "one of the two is on the game's card" leaves a week without their match; whether the game itself books the two together once they are enemies.

### 39.6 CREATE RIVALRY: the first launches (25 November 2026)

Two hidden launches in `runs\svrtest\game` (`proof\rivalry\page_and_month.txt`), both as expected.

**The page** (`create_rivalry_page.png`, `rivalries_page.png`): CREATE's frame holds seven rows. CREATE RIVALRY, "Blood Feud" typed, its page - NAME, SHOW RAW, DIVISION MEN'S, SUPERSTAR JOHN CENA, AGAINST THE MIZ (the first two of RAW's merged rankings: 28 superstars), FINAL MATCH STEEL CAGE, FOR THE TITLE "YES: WWE", START. After A: "rivalry "Blood Feud" made - raw: 139 against 218, enemies now; the final on day 111 (rule 3C, for the title)", and the RIVALRIES page: BLOOD FEUD - WEEK 1, 27 DAYS LEFT, "JOHN CENA AGAINST THE MIZ. THE FINAL: STEEL CAGE, FOR THE TITLE.  X: END IT."

**The month by simulation**, the files as the page left them:
- RAW, day 91: "one on one (rule 00) - 139 / 218" - a fifth match on the card.
- RAW, day 98: "one of the two is on the game's card already, no match of ours tonight".
- RAW, day 105: "a tag team match (rule 03)" - 139 and 102 against 218 and 271.
- The pay-per-view, day 111: "match 6: the final, for title 0 - champion 139 against 218 (rule 3C; the card's title match made theirs)" - the main event a steel cage match for the WWE title between the two; simulated without error.
- The day after: "rivalry "Blood Feud" is over - 139 beat 218 in the final".
- One week of three without their match, then (the rule of 39.5). Not seen that the game itself booked the two together.
- Changed after: a tag team match's people were logged in a muddled order - "a & partner against b & partner" now.
- Not seen: a played final in a gimmick rule (only simulated), a final that is not for a title (an added match on the pay-per-view), the title changing hands in the final, a women's rivalry, two rivalries on one show, X on the RIVALRIES page, a rivalry through a save and a load (the files are the tournaments', whose path is seen), a rivalry on a custom show, the ended one's line "OVER: ... WON" on the page.

### 39.7 The user's (b): the game's own match made the rivalry's (25 November 2026; built, not run)

The user's word on 39.6's skipped week: when one of the two is on the game's card in a plain one-on-one, that match becomes the rivalry's - the rival in the other man's place. Built so, with its limits: not when that match is a title match, a "#1 contender's" match or a team match; not when the rival is on a different card himself (both would be taken out of the game's bookings); and when the game has the two in one match already, that is their match of the week. Each case says so in the log.

Seen (one hidden launch in `runs\svrtest\game`, `proof\rivalry\game_match_made_theirs.txt` and `.png`): a rivalry between John Cena and The Miz from the day before, RAW's first night, where the test save has Sheamus against John Cena - "raw day 84 match 3: the game's one on one for 139 made theirs - 218 in 279's place", and the hub's list reads MATCH #3 THE MIZ VS JOHN CENA. Not seen: the other cases (a title or team match, both on different cards, the two together already).

## 40. CREATE DIVISION - a design from what is built (nothing built; 25 November 2026)

### 40.1 What there is

- The game has no divisions of its own in Universe beyond what a title allows by itself (the women's titles for women, the cruiserweight title by weight): one function answers "may this person go after this title" (`sub_828BD9D0`, section 26).
- EDIT CHAMPIONSHIPS -> DIVISIONS (stage (d), in main) hooks it: a superstar set to WORLD or MID-CARD is refused for the other class of his brand's titles. Two fixed divisions a brand, no names, no list of their own.
- Own belts (38) showed what is missing for a title outside the brands' table: the game ranks nobody for it and names no contender by rank - its people have to come from us.

### 40.2 What a created division could be

A named group of superstars around one title of a show:
1. **Its members**: picked from the show's people on a list page (a tick each), any number.
2. **Its title**: one of the show's belts - a brand's, or a show's own (CREATE BELT). **Only its members go after that title**: the same "no" as today's divisions, for everybody else. Whether a member may still go after the show's other singles titles is a switch (a closed division, or an open one).
3. **A ranking of its own for an own belt**: the members in the order of their points - what a tournament for the belt takes its people from (in place of 38.9's "the base brand's ranking for the place"), and what the port's own picks use. This is the "ranking of its own" the own belts wait for, without touching the game's RANKINGS screen.
4. **Its matches**: the show's extra matches (the MATCHES setting) can prefer members against members when the division has a switch for it - so a division is seen on the show, not only in who challenges.
- Kept in `extra_divisions.txt` beside the per-superstar lines (a block a division: name, show, title, switches, ids), a settings file like it - not tied to a save (a division is a rule, not a state).
- Pages: CREATE DIVISION (the name typed; SHOW, TITLE, CLOSED / OPEN, MATCHES AMONG ITS OWN, then MEMBERS - the list with ticks) and the division in a DIVISIONS list to change or remove.

### 40.3 Questions for the user

1. Is that what a division is for you - a named group of superstars who alone go after one title of a show? Or something else (a weight class, a stable, a brand within a brand)?
2. May a superstar be in more than one division? (Proposed: yes for open divisions, one only when a division is closed.)
3. Closed or open: may a division's members still go after the show's other singles titles? (Proposed: a switch a division, open by default.)
4. Should the show's extra matches put members against members (a switch a division)? (Proposed: yes.)
5. For a show's own belt: is "the division's members, ordered by their points" the ranking you want for it - for tournaments and the port's own picks, the game's RANKINGS screen left alone for now? (Proposed: yes.)
6. Tag team and women's divisions: needed now, or singles men's and women's first and tag teams later? (Proposed: singles first.)
7. What becomes of EDIT CHAMPIONSHIPS -> DIVISIONS (the fixed WORLD / MID-CARD per superstar): keep it beside the created divisions, or fold it into them? (Proposed: keep it; a created division is one more rule on top.)

### 40.4 The user's answers and CREATE DIVISION as built (25 November 2026; built, not run)

The answers, all as proposed: a named group around one title of a show, only its members go after it; open by default with a CLOSED switch - several open divisions a superstar, one closed; the show's extra matches put members against members (a switch, on by default); for an own belt its members ordered by points are its ranking, the game's RANKINGS screen left alone; singles (men's and women's) first, tag teams later; EDIT CHAMPIONSHIPS -> DIVISIONS kept beside.

Built:
- **Stored** in `extra_divisions.txt` beside the per-superstar lines: `division:<name>|<show>|<title>|<closed>|<matches>|<members' ids>` - a settings file, not tied to a save.
- **The rule** (the hook of `sub_828BD9D0`, the game's "may this person go after this title", for Universe's callers): a title that is a division's is refused to everybody who is in no division of that title; a closed division's members are refused every other singles title. **A title's holder is never refused** (the belt is his). Each refusal is logged with the test log on.
- **A division's ranking**: `ExtraUniverseDivisionRanking` - its members by their points in the title's class, the holder left out. A tournament for a division's title takes its people from it (for a show's own belt in place of 38.9's base-brand ranking); its swaps too.
- **Members against members**: on the show's night, a one-on-one extra match takes two free members of a division with MATCHES AMONG ITS OWN first; and a member drawn by ranking meets a fellow member before anybody else.
- **Pages**: CREATE gets its eighth row, CREATE DIVISION - the left menu now shows seven rows at a time and scrolls with the cursor (an eighth would reach the ticker; 39.6 measured seven filling the space). The row opens the divisions made so far and NEW DIVISION (A: a name typed, then its page; A on a division: change it; X: remove it, asked). A division's page: NAME (Y), SHOW, TITLE (the show's world, mid-card and women's - its own belts in the places it has them), CLOSED, MATCHES AMONG ITS OWN, MEMBERS (A: the show's people - its brand's rankings, men's or women's by the title - each IN or not), SAVE.
- Test aid: `SVR2011_TEST_EDIT_GOTO=division`.
- To see: the scrolling menu; a division's refusals in the game's own lists and bookings (the title's ranking screen will show its members only); the contender rows for such a title; a closed division's members gone from the other rankings; a women's division; a tournament for a division's title.

### 40.5 CREATE DIVISION: the first launches (25 November 2026)

Two hidden launches in `runs\svrtest\game` (`proof\division\page_and_night.txt` and three shots), both as expected.

**The page**: the left menu scrolled to its eighth row - CREATE SHOW out of sight, CREATE TOURNAMENT ... CREATE DIVISION in it, EDIT UNIVERSE under the frame clear of the ticker (`menu_scrolled_and_list.png`); the divisions' list with NEW DIVISION; "Cruiser Club" typed; RAW, the United States title; MEMBERS - the show's people by ranking with IN ticks (`members.png`); SAVE: "division "Cruiser Club" made - raw, title 5, open, matches among its own: 139,218,110,272", the list then reads CRUISER CLUB - UNITED STATES, 4 (`saved.png`); the file has the line.

**RAW's night** with `division:Cruiser Club|raw|5|0|1|218,175,272,261,276` in the file and six matches:
- The game asked, for its United States title's contender list (from `825AF1CC`, `sub_825AF0F0`), about the brand's people one by one: "person 110 is not for title 5 (the title is a division's, he is not in it)" for everybody outside the division - the members were not refused.
- The extra matches: "a match of a division: 218 against 175", then a tag team match of two teams. The night simulated without error.
- Not seen: what the game's own booking does for the title over weeks (its contender's matches between members only); a closed division (its members gone from the other rankings); a women's division; a tournament for a division's title (the division's ranking); a division on a custom show with an own belt; changing and removing a division on the page.

### 33.4 LOOK part (b): the stock shows' looks - a plan for Rendering's review (25 November 2026; nothing built)

What it is for: on a custom show's page, LOOK offers today ITS OWN, other show mods' pictures and Paint Tool images (part (a), in main). Part (b) adds **RAW / SMACKDOWN / SUPERSTARS**: a SmackDown-based show wearing RAW's logo and banner, and so on. The user's word: logos and banners (and the tile if it fits), no pay-per-view logos, through the run-time override path.

The difficulty: the override path takes **a picture file** (`SetOverride(hash, file)`), and the stock shows' pictures are not files - they are textures inside the game's data. Two ways to get a file, on the player's machine from their own game (nothing of the game's into the repository or a release):

**Way 1 - the renderer keeps a copy the first time it uploads one** (the one asking for Rendering's review):
- A short wanted list in `texture_packs`: `KeepCopy(hash, file)` - the content hashes of the three shows' hub logos (256x128) and panels (512x128) already in `kBasePictures` (nine logos, three panels: Superstars has six logo variants), each with the PNG it is to become in `Saves\.universe\looks\` (`stock_raw_logo.png` ...). A hash is taken off the list once its file exists (at start, or once written).
- In `textures.cpp`, at the place a hashed upload's content hash is known (beside `WantDump` / `Dump`, line ~1029): `if (tag && h && texture_packs::WantCopy(h)) texture_packs::Copy(h, width, height, DumpPixels(...))` - the same top-level RGBA8 the dumps take, the same swizzle.
- The PNG written on the **dumps' writer thread** (`DumpThread`, its queue), not the upload's.
- Cost: those sizes are hashed already whenever the option is on (KeepSize, 27.2); `WantCopy` is a check of a short list, nothing at all once every copy exists, nothing with the option off. One `DumpPixels` (one level, 256x128 or 512x128) per copy, once per player.
- Limit: a stock show's look can be picked only once that show's hub has been on screen once (the copy is made then). The page says so ("RAW'S LOOK: AFTER RAW HAS BEEN ON ONCE").

**Way 2 - from the data files, no renderer change**: the pictures are named textures in `menuHD.pac` (`menuHD_PPV_rawHD2` and the like); the Mod Maker's texture tools could write the three shows' logos and banners to `Saves\.universe\looks\` from the player's game folder at first setup. No upload-time code, but it decodes the textures our own way (not as the game shows them) and needs the names found for all twelve pictures; the menuSD variants are other names again.

What the port side does either way (part (a)'s code): LOOK's choices gain RAW / SMACKDOWN / SUPERSTARS (not the show's own base - that is ITS OWN) when their files exist; the manifest line `look=stock:<raw|smackdown|superstars>`; the show's day then overrides its base show's logo and banner hashes with those files, as a show mod's pictures do. The calendar tile: the stock shows' tiles are not among the measured textures - the logo stands in, as for a show without `calendar.png`.

Questions for Rendering:
1. Way 1 or Way 2? (Mine: Way 1 - the game's own pixels, a few lines beside the dumps.)
2. Way 1: is the dumps' writer thread and queue the right place for these writes, also when dumping is off (the thread is started only with dumping or packs today)?
3. Way 1: `DumpPixels` on the upload thread once per copy (two textures, ~0.2 MB) - acceptable, or should the blocks be queued and decoded on the writer?
4. The menuSD variants (a lower picture setting) have other hashes and sizes, unmeasured: copy those too when seen, or HD only and say so?
5. Android and the other backends: anything in their texture paths that makes this differ (the overrides themselves are seen on Direct3D 12 only)?

### 33.5 Rendering's answer and LOOK part (b) as built (25 November 2026; built, not run)

Rendering (on 33.4): **Way 1**, I build both sides, it reviews the diff; with conditions, all followed:
- **Its own writer, not the dumps'**: `texture_packs` has a copy queue and thread of its own (`KeepCopy` / `WantCopy` / `Copy`, the thread started by the first `KeepCopy`, low priority as the loader); `EncodePng` and `WriteAll` reused; written to `<file>.tmp` and renamed; a hash leaves the wanted list only once the rename has worked - a failed write logs one line and stays wanted.
- **The upload path**: in `textures.cpp`, beside the dumps: `WantCopy` before decoding - an atomic count first (0: one load, no lock); a texture both dumped and copied is decoded once.
- **menuSD too, never across variants**: the names index says which of `kBasePictures`' hashes are menuSD (RAW's and SmackDown's second logo, three of Superstars' six; the banners are menuHD only) - a stock look puts a copy on a picture of the same variant, the first copy of that show's that exists. **But the SD sizes are unmeasured and not in the kept sizes** - an SD menu's logos and panels may never be hashed, so neither the copies nor today's `logo.png` / `banner.png` would reach them: a measure is the first launch asked for (the game uses its SD menus when the video mode is below 1280 wide and 720 high - `is_hi_def` in the kernel's video mode - so low phone resolutions and small windows are the players concerned).
- **The pictures in `Saves\.universe\looks\`**, never at the folder's top level: the three problem reports (launcher `report.c`, Android `ProblemReport.java`, Switch `nx_report.cpp` - its `List(dir, false)` checked: files only) take the folder's top-level files; a comment at the write says so. The other readers of `.universe` (save cleaners, the mods' Universe files) name their own files.

The Universe side: every stock logo and panel hash is wanted at start when the option is on (`stock_<hash>.png`); the LOOK row lists RAW / SMACKDOWN / SUPERSTARS (not the show's own base), with "(SEEN ONCE FIRST)" while that show's pictures have no copy yet; `look=stock:<show>`; a picture of the base with no copy in its variant keeps the show's own picture (or the game's). The tile: the show's own, else the stock show's HD logo.

Limits: a stock look needs that show's hub seen once; a copy made after the plan was read is taken at the next start or the next change on the page; Superstars' three HD logos (two PPV_super, one PPV_super2) - the first copy that exists is used, which is the one the hub drew.

### 33.6 LOOK part (b): the launches (25 November 2026)

In `runs\svrtest\game` (`proof\look\launches.txt`, `nxt_wearing_smackdown.png`, `sd_measure_hash_log.txt`):
- **The copies**: RAW, Superstars and SmackDown simulated - "texture copies:" for each show's hub logo (256x128) and panel (512x128) as the hub showed it: RAW `db0b5805...` and `65717fca...`, Superstars `85aeab60...` (PPV_super2) and `3aaf8f7f...`, SmackDown `fddcf97f...` and `923fe2d9...` (the second of its two panel hashes). Six PNGs in `Saves\.universe\looks\`, 21-106 KB each.
- **A stock look on the screen**: the copies kept, NXT (built on RAW) on Monday with `look=stock:smackdown` - the hub shows **SmackDown's blue "X" panel and its SMACKDOWN HD logo** on NXT's night (`nxt_wearing_smackdown.png`).
- **The SD menus: not reached.** Two hub launches with the video mode 854x480 - the second with the window 854x480 as well (the log's settings line says so) and the texture hash log kept: the hub drew the **menuHD** pictures (RAW's `db0b5805...` copied again) and **none of the five menuSD hashes** in 200 hashed uploads. So a window or video mode under 1280x720 does not make this game use its SD menus here; what does (something read once at boot, or never on these builds) is not found. Since no player is known to get them, the SD-size gap Rendering named has no case to fix yet: the copies wait for SD pictures as written, and the kept sizes stay as they are until an SD menu is seen.
- Android passes no window or video-mode size, and a fresh config's preset is 720p: phones get the HD menus as the PC does.

### 32.1 More than 8 matches: the second reading (25 November 2026; nothing built)

**Who uses the list** (callers counted in the recompiled code):
- `sub_825AC908`, the show's match count: 27 callers - the hub's screens, the booking, the after-match pass, the results.
- `sub_825ABE98(show, i)`, row i's card: 14 callers, `sub_825AC5D0` (today's show's row i) among them with 33 of its own. These go through one place: answered by the port for i >= 8, they reach a card of ours.
- **The seven that keep the list themselves** all have one shape (read in `sub_825AC9C0`, `ACE50`, `ACD18`, `AE198`, `AEF60`): a loop from 0 to the count, the list built again into an 8-row buffer on the stack, and **row i taken only while i < 8 - else the card pointer is 0**, and the loop reads the card's byte +3 (or more) at guest address 0 + offset. That is the crash of 30.4 (`sub_825B1C90` reading a ninth row) in seven more places: **with a count above 8, every one of them reads guest memory near 0.**
  - `sub_825AC9C0` (108 lines): how many of today's matches are played or booked (+3 not 0) - asked by the hub (`824967A8`), `825A56A0`, `825A9318`, `825AB160`.
  - `sub_825ACE50` (189), `sub_825ACD18` (182: the match set-up screen's caller `8245B948`), `sub_825AE198` (317: the hub's superstar pages, a person's results tonight - `sub_825C0EB0` the finishing place), `sub_825AEF60` (228: from `825B3980`, writes people through `sub_825B6968`), `sub_825ABF10` (165: the booking poll `825B3738`), `sub_825AC288` (288: the booking job's build-a-match and `825A4E90`).

**So the work, in stages** (each its own launches):
1. A table of the port's own for a show's matches past the fourth added card (guest memory; with each save in the side file, cleared when the game clears its added slots), and `sub_825AC908` / `sub_825ABE98` answering past 8.
2. **The seven keepers replaced by native ones** that walk the rows through `sub_825ABE98` - each read whole first (what it returns, what it writes), then written again, then compared with the game's own on an 8-row show (the same answers) before any show goes past 8.
3. `sub_825B1C90` and the after-match pass with a match index of 8 and more (30.4's crash) - read.
4. The hub's match list screen: whether its widgets scroll past 8 rows (it scrolls from the fourth today) or have 8 slots of their own.
5. Then 10 on a pay-per-view, then 12 / 24 a show (the user's stage (i)).

Not known yet: which of the seven run while a match is played (the after-match path) - a wrong answer there loses a result, not just a line on a screen; whether anything outside these keeps a match index in a byte or a field of 3 bits; a save written with more than 8 matches read by a build without this.

### 33.7 LOOK part (b): Rendering's review (25 November 2026)

The renderer part (`port/src/native`) is OK to merge (read, not run). Its two nits, done: the menuSD hashes are not asked for at all until an SD menu is known to be shown (wanted for ever, they would keep a lock check on the upload path in every session); a failed copy is tried again when the texture is next uploaded - usually the next start - and the log says so. SD menus were never seen: looked for with the video mode and the window at 854x480 and the texture hash log (no menuSD hash among 200 hashed uploads). Still unrun: copies and overrides on Vulkan, Direct3D 11 or a phone.

## 41. A custom show's own referee and ring announcer (25 November 2026; built, not run)

The user (via Main): a show's own announcers in 2.2.7, built on the staff mods in main (`STAFF_MODS.md`: `Mods\Staff`, `type=staff`, `role=referee | ring_announcer`, a model in `ch.pac` drawn for the role's own person - the referee id 255, the ring announcer 187 / 188); the commentators cannot be swapped (the desk's seated models), and the page says so.

- **The page**: a custom show's page has two more rows, REFEREE and RING ANNOUNCER - THE ARENA'S OR THE GAME'S, then each installed staff mod of that role by name (a folder no longer installed reads "(NOT INSTALLED)"). The help line: "THE COMMENTATORS STAY THE GAME'S: THE DESK MODELS." The page now has eleven rows; it shows those that fit and scrolls with the cursor.
- **Stored** in the show's manifest: `referee=<staff folder>`, `ring_announcer=<staff folder>` - the keys an arena mod uses.
- **Applied**: at a Universe match's set-up on the show's day (the hook that puts the show's arena on), the show's choice is taken; the day's tick drops it when the day is not a custom show's. The staff mods' model lookup (`StaffKeyFor`, superstar_mods.cpp) asks the show's choice first, then the arena mod's, then the game's own; its log says whose. A staff mod too big for the role is left out at start as before.
- Outside this file: `superstar_mods.cpp/.h` - the lookup's first question and `StaffModsOf(role)`, the installed staff mods for the page.
- Test kit: two staff mods made from the game's own ring announcer models (`E:\SvR2011 Work\universe\staff_ref`, `staff_ann` - game content, kit only), as STAFF_MODS.md's proof did.

### 41.1 The show's own staff: the launch (25 November 2026)

Mod Maker's five notes (the staff code's owner, via Main) checked before the run: the hook stays cheap - the show's staff are read at the match's set-up and only a copy is read in the lookup, behind its own small lock; the lookup's own gates (no staff mods, not a body model, not id 255 / 187 / 188) come first; the folder is matched by folder and role; the log-once key now carries its source ("show" / "arena"); no commentator row.

One hidden launch in `runs\svrtest\game` with the two kit staff mods passed by `--mods` (`proof\staff\launch.txt`), as expected:
- At start: "staff mods: Test Announcer (staff_ann) as ring_announcer - key 1000", "Test Referee (staff_ref) as referee - key 1001".
- NXT on Monday with both in its manifest; RAW's first match of the night (DEFAULT against Chris Jericho) started from the hub: "the day's show's staff - referee staff_ref, ring announcer staff_ann", then **"staff mods: the show's referee is Test Referee (model EMD/00100100 for id 255)"** and **"the show's ring_announcer is Test Announcer (model EMD/00100000 for id 187)"**; the match ran with them and its result was written.
- The shots were taken during the match's loading screen (RAW's own loading picture on NXT's night - `loading_screen_on_nxt_night.png`, the next task's subject), not of the ring: the referee and ring announcer are proven by the model lookups in the log, not on a picture.
- Not seen: the two rows on the page; a show whose arena mod also names staff (the show's choice first); a staff mod uninstalled after it was picked; the page's scrolling past nine rows.
- Main's note after the merge, done (built, not run): a show naming a staff mod that is not installed now falls back to its arena mod's choice, then the game's own - the log says which.

## 42. A custom show's own loading picture - the measure (25 November 2026; nothing built)

The user (via Main): a show's own loading picture in 2.2.7, through the override path, Rendering to review. Known: the loading screen before a Universe match is `/LOAD/UN13` (RAW), `UN14` (SmackDown), `UN15` (Superstars) - `sub_82595F38` / `sub_82595D10`; the texture names index lists the Universe loading pictures as pairs `LoadHD UNIV01` / `UNIV02` (15 of each, 30 hashes; no LoadSD ones).

Two hidden launches in `runs\svrtest\game` with the texture hash log, RAW's first match started from the hub (`proof\loading\match_load_hash_log.txt`, every hashed upload from the match's start on):
- The loading screen came up at 13:33:52 ("record: a match loads"). **None of the 30 UNIV01 / UNIV02 hashes was in the log**, in either launch; the only LoadHD textures hashed then were `wwelogo_move` and `wwelogo_text` (256x128). Around it: thirty-odd unnamed DXT1 (format 2) textures of 640x640 and 320x320 at 13:33:49-50, and one unnamed 1280x720 of format 6 at 13:34:00.
- So the loading picture is either uploaded in a way the hash log does not see, or hashed to other values than the names index's. Not settled - a question for Rendering, whose code it is, before any measure of cost: where the big loading picture goes through the texture cache, and whether the 640x640 / 320x320 DXT1 set is it.

## 43. EDIT CUTSCENES: where the game picks a Universe scene (25 November 2026; read from the code, nothing built or run)

Follows section 21 (no scene caught in four played RAW matches of a new Universe; card +7 is not a scene byte).

**The pick is made at a match's set-up, in one function**, `sub_825AAE08` (from `sub_825AB040` <- `sub_825AB120`), on the Universe match object G = `*(0x82EC4B50)`:
1. G+3028 == 1: `sub_825BC8F0(.., 1, 42)` - one fixed scene (table 1, entry 42; what sets G+3028 is not read yet).
2. Else, when none of G+3028, G+28, G+3036 is 1: `sub_825A4E90` - **the booking script's own scenes for this card.** The card's MTDT record (UNIVERSE.md 4.5) has two 20-byte scene requests at +52 and +72 (four people selectors, +16 the scene kind 1-5, +17 the entry). A card with test bit 1 or 3 (`sub_825B6B08`) gets none; a pay-per-view of month 2 gets none. A request taken marks the card (`sub_825B6A78`, written back by `sub_825AE4B8`), so the scene is not picked twice.
3. If that took nothing: `sub_825BC348` - the free scenes, picked from the scene tables by the people and their pairs (through `sub_825BAA90` -> `sub_825BA858`).
4. Then the people a scene brings (four 40-byte rows at G+2080, 512 = none) are **added to the match** (`sub_828BB290`) - this is where a run-in's third person comes from (section 21, UNIVERSE.md 10.2).

Each pick fills one of five scene slots (G+36 + 408 x kind; +4 the entry, -1 none; +172 the scene's script; +404 in use) through `sub_825A51D0`; `sub_825AACD8` empties them before each match. The scene tables are five pointers at `0x82EC4B5C` (`sub_825B5FC0(kind)`: +4 a u16 count, 528-byte entries).

**Playing**: a small script player (`sub_825C57C8`, opcodes 2-70, from `sub_825C5E78`) runs a slot's script - at set-up / between parts by `sub_825B34A0(kind)` (from `sub_825B5518`), and during the match by the state machine `sub_825B4730` (state at +380, from the match loop `sub_823291E0`). The scene objects build their file names `UNVS/%1d%03d` / `UNVS/%04d` in `sub_825CC298` (number +64, group +68). Separate from all of the above: scenes **9000 and 9100** made by `sub_825BF4E0` (`sub_825C05A8` <- `sub_825B58B0` <- `sub_822F8BB0`) - what they are is not known; not gated by the plan below.

**So a per-show OFF switch needs no card byte**: the three pickers (`sub_825BC8F0`, `sub_825A4E90`, `sub_825BC348`) each have this one caller. Hooked to return "nothing picked" on a day whose show has cutscenes off, no slot is filled, no scene plays and no scene person is added to the match. The game's own after-match passes do not read the slots (`sub_825B2710` reads slot data only to show a title scene - to be checked in the run).

Plan (for Main's OK, nothing built):
- a. **Measure first** (log only, test aid): which picker took what for each match (kind, entry, scene number at `sub_825CC230`, people added), on a COPY of a save some months in - section 21 says a new Universe has almost none. Played matches, scripted input, hidden.
- b. **The switch**: EDIT SHOWS -> a show's page -> **CUTSCENES: GAME'S OWN / OFF**, for the game's three shows, the pay-per-view and custom shows; stored with the show's match settings in `extra_matches.txt` (a third field, read as GAME'S OWN when missing, so old files stay good). Applied by the three hooks, reading the day's show.
- c. **Proof**: the same save and route twice, GAME'S OWN then OFF: scenes / run-in people in the first, none in the second.
- Open: G+3028's fixed scene (1, 42), the 9000 / 9100 scenes, and whether the title scene after a title change counts as a cutscene for OFF.

### 42.1 The loading picture: Rendering's reading, and a design on the arena mods' path (25 November 2026; nothing built)

- Rendering: format 2 is k_8, not DXT1. The 640x640 / 320x320 set, with new hashes at the same addresses every 20-50 ms, is **a Bink movie's planes** (hashing stops after kPackChanges). The 1280x720 format 6 is a resolved render target. Nothing in the texture path filters the UNIV pictures, so they were **never uploaded** in those runs. A content-hash override is the wrong tool here.
- `LoadHD.pac`'s LOAD group has entries UN01-UN15 (packed; UN13 names UNIV01). The port already swaps the NOW LOADING pictures **by name, as the game unpacks them** (`sub_826AEF10`, arena_mods.cpp "The loading and VS screens"). That is how arena mods' `load.dds` and superstar mods' loading pictures (1024 x 512 DXT5, the superstar's beating the arena's) already work, while a match loads (`SetMatchLoading`). There's no upload hashing and no KeepSize.

Design (for Rendering's and Main's OK):
- A show mod's picture: `load.dds` (1024 x 512 DXT5) or a manifest `loading=<file>`, as for superstar mods; a `.png` of any size accepted too, fitted to 1024 x 512 and encoded once (svrfmt's Resize / DdsEncode, which the title-card swap already uses).
- arena_mods.cpp gets `SetShowLoading(file)` beside `SetSuperstarLoading`. Order: **a superstar mod's, then the show's, then the arena mod's**, then the game's (to be confirmed). `LoadLoadingPictures` also reads the game's pictures at start when a show mod has one (its own thread, as now).
- Set from the Universe side at match set-up (the `sub_825A6810` hook, where the show's staff is taken): the show of the day's picture on a custom show's day, "" on every other day.
- Cost: none on any screen while no show mod has a picture. With one, it's the same as an installed arena mod with a loading picture: LoadHD read once on a thread at start, and the unpack check while a match loads.
- Open, for the first run: whether the Universe match's loading screen shows these pictures at all, or plays the movie over them (the planes in section 42). If it's the movie, this path doesn't reach it and the route is Rendering's: the movie swapped at its open.
- Rendering's OK (25 November 2026). The first run's proof needs three things: a hash-log line "format 20 1024x512" at the loading screen, the swap's own log line, and a frame shot. The run in section 42 had no 1024x512 DXT5 upload near the loading screen at all. If the swap's line appears and no such upload follows, that screen doesn't draw the picture: what's seen is the movie, and the movie swap is the next talk.

### 42.2 A show's own loading picture: built (25 November 2026)

- A show mod's `load.dds` (1024 x 512 DXT5, as for arena and superstar mods), or its manifest's `loading=<file>`, is shown on the NOW LOADING screen of that show's matches. It's applied at the match's set-up (the `sub_825A6810` hook, beside the show's staff) through `SetShowLoading` in arena_mods.cpp, and cleared on any day that isn't a custom show's. Order (the user's): a superstar mod's picture, then the show's, then the arena mod's, then the game's. The game's loading pictures are read at start when a show mod has one (`AnyShowLoading`, as for superstar mods).
- Seen (one hidden run in `runs\svrtest\game2`; NXT on Monday with a test picture made in the kit, two plain colours): the swap's line "the show's loading picture ...nxt\load.dds" at the match's set-up, then 1024x512 DXT5 uploads, and the NOW LOADING screen before NXT's first match showed the test picture under the game's own logo (`proof\loading\show_loading_picture_nxt.png`). So this screen draws the pictures, not the movie of section 42.
- Not seen: the order against an installed arena mod's or a superstar mod's picture (NXT's arena mod was not installed in that folder); SD; a pay-per-view; Android and Switch. Not done: a PNG of any size (the game links no PNG decoder outside texture_packs) - a .dds only for now.

### 43.1 The measure (25 November 2026; test aid SVR2011_TEST_UNIVERSE_SCENES, log only)

- **A months-in save of our own** (Main: never a copy of the user's): a fresh private save, three months simulated show by show, one month per launch, each saved and loaded by the next. The saved day went 84 -> 112 -> 140 -> 168 (`saves_months` in the kit). The first try, one long launch, never moved the calendar and was stopped; a 3-minute check of the same start moved it, so the month-per-launch chain now stops when the saved day doesn't move.
- **Simulated matches never reach the scene set-up**: three months of simulation, not one line from the aid. Scenes are a played match's only.
- **Played (day 168, RAW, the copy of that save, the opponent losing at 40 s)**: the same first card played twice. Once: picker 2 (the script's scenes) took nothing, picker 3 (free scenes) filled nothing. The other time: **picker 3 filled slot 3 with entry 1**, and after the match a scene object UNVS number 1 of group 3 was made (`UNVS/3001`): an after-match story scene, drawn by chance per play. The second card: nothing taken. The fixed-scene flag G+3028 was 0 at every set-up.
- **9000 and 9100** (group 5) are made at **every** played match's set-up, with or without a story scene: the match's standard pieces, not a story scene. OFF leaves them.
- **The fixed scene (picker 1)**: its flag G+3028 is cleared at each match's end, and set to 1 only from a menu (`sub_8242D2C0`, through an object at +540). Not seen set in four set-ups. OFF leaves it, as it isn't a story scene picked from the people.
- **The title change**: the hand-over (`sub_825B2710`) reads slot 3's people when `sub_825A6408` says so - a scene that hands a title over. The new champion's moment after a won title match is not picked at set-up (the result isn't known then), so blocking pickers 2 and 3 should leave it as the user wants. To be shown in the proof run.

So (b): OFF blocks **picker 2 and picker 3** on the show's days; no slot is filled, no story scene plays, no scene people (run-ins) join the match. Picker 1, 9000/9100 and the title change stay the game's.

### 43.2 CUTSCENES: GAME'S OWN / OFF - built (25 November 2026)

- **EDIT SHOWS -> a show's page -> CUTSCENES** (every page's last row: RAW, SmackDown, Superstars, the pay-per-view, custom shows): GAME'S OWN or OFF. Help: "OFF: NO STORY SCENES OR RUN-INS ON ITS NIGHTS. A NEW CHAMPION'S MOMENT STAYS."
- **Stored** in `extra_matches.txt` as the word `no-scenes` at the end of the show's line (`raw=pay-per-view,game,no-scenes`); missing means the game's own, so older files read as before.
- **Applied** (needs the option, not a week plan): on the day of a show set OFF, picker 2 (`sub_825A4E90`, the booking script's scenes) and picker 3 (`sub_825BC348`, free scenes) take nothing (`ExtraUniverseScenesOff`). No slot is filled, no story scene plays, no scene person joins. Picker 1, 9000/9100 and the title change are left alone. The log says "cutscenes off on day N (show)" once a day.
- **Seen** (four hidden launches in `runs\svrtest\game`, the months-in save's copy, day 168 RAW, each opponent losing at 40 s; `proof\scenes`):
  - GAME'S OWN, two matches played: the second got a free story scene (slot 3 entry 10, `UNVS/3010` made after the match). The measure's launch had one in two plays too.
  - OFF, the same two matches: both pickers took nothing, no scene object but 9000/9100, and both matches played out.
  - OFF with a WWE title match of ours (`SVR2011_TEST_UNIVERSE_OWNCARD`, the champion 139 losing): the title went 139 -> 160, and the new champion got the belt in the ring (`off_new_champion_belt.png`), then the game's own end menu. The first title launch ended its wait too early to tell; a second launch kept the people line.
- **Not seen**: a custom show or SmackDown / Superstars / the pay-per-view set OFF (same code path, keyed like the match settings); the page by pad (the row's logic is the existing rows' pattern); a script scene (picker 2 took nothing in every play here, ON or OFF); more plays than two a side - scenes are drawn by chance.

### 43.3 OPTIONS -> GAME -> CUTSCENES: how often (29 December 2026; built, not seen in a game)

A player's idea through the user: a slider for how often Universe matches get a story scene. Behind `SVR2011_SCENE_RATE` until seen in a game (without it the row is hidden and the game's own pick runs).

- **The row**: EDIT UNIVERSE -> EDIT CUTSCENES' first row, HOW OFTEN (with Extra Universe Mode, beside the shows' switches), and OPTIONS -> GAME -> CUTSCENES (after EXTRA UNIVERSE MODE; for WWE Universe without it too): GAME'S OWN (the start value: everything as before), then 0 to 100 in steps of 10. One setting, saved as `universe_scene_rate` (-1 = GAME'S OWN).
- **One roll per played match**, at the set-up (`sub_825AAE08`). A miss: pickers 2 and 3 take nothing, as a show set OFF. A hit: picker 2 is the game's; if it took nothing, picker 3 is asked until a slot is filled (60 at most, each its own draw). A draw whose slots are all among the last 4 scenes taken (kind, entry) is put back (G +36 to +2836, all the picker writes) and asked again; if only those come, the first of them is kept. Who it casts stays the game's pick.
- **Why re-ask and not a chance of our own**: `sub_825BAA90` takes an entry of chance 100 or more at once, else rolls `rand % (count x 100)` against the entries' chances (`sub_825C8E60`, from the two people's byte +21). So the game's own rate is the entries' average chance, and a pair with no entry gets nothing at any setting: the log line "none for these people".
- **Left out** (the game's own, untouched): Slobber Knocker, an HCTP or SYM room, a match of six (the set-up itself gives no scene person a place then). A show set CUTSCENES OFF, SPECIAL REFEREE and the types no ally runs into stay off (`ExtraUniverseScenesOff`, checked first). Online, exhibition and story modes never reach the set-up: `sub_825AB040` needs G, an offline session and the mode block's Universe flag (+128 +5556, written only by `sub_825A4C08` / `sub_825A4C68`).
- **Exhibition (step B)**: not built. The scene player (`sub_825B4730` from the match update) reads G with no check, a played scene writes into Universe (the match count G+20 at its end, `sub_825B5A98`; a script scene's card mark `sub_825B6A78`; its script's opcodes, never audited), so an exhibition with scenes needs G and the flag made for it, a snapshot and restore of the Universe block, the save kept out, and the opcode audit.
- **Random numbers**: our roll is our own (not the game's). The re-asks use the game's Mersenne Twister (`sub_826AB848`: 624 words at 0x82ED6A30, the index at 0x82DB10F8); it is put back as the first ask left it, so the match, its recording and a replay draw the same numbers as with the game's single ask. The scene taken and the people it brings are in the match like the game's own pick (a recording starts at the bell with them).
- **Log**: "universe scenes: CUTSCENES n - match m (p people): a scene / no scene / the game's own", and on a hit "picker 3 asked k time(s): kind a entry b (r recent put back)".
- **To see in a game**: a months-in save's copy, RAW, CUTSCENES 100 then 0, a few matches each (a scene / none each time); 50 over ten matches; the same pair twice running at 100 (another entry the second time, when it has one); a woman's match and a mod's.

### 32.2 More than 8 matches: the seven list keepers, one by one (25 November 2026; read, nothing built)

**The shared list** (`sub_825ABCB0(record, buf)`; the show record from `sub_825ABAD0(type, week)`: +4 the regular count, +8 the regular cards, +12 the four added cards). Each row is 12 bytes: the card's address, its index (the regular number, or the added slot 0-3), and 1 for an added card. The regular cards first, then each added card in use (+3 not 0) put in after the row its +6 names. **At most 8 rows**: a ninth is dropped. `sub_825ABE98(record, i)` answers row i's card, 0 for i >= 8. The count `sub_825AC908` is regular + added in use, so it can pass 8 while the list cannot.

Each keeper below, and whether it breaks with more than 8 (a "row" past 7 = card address 0):

1. **`sub_825AC9C0(this)`** (45 lines; the hub `824967A8`, `825A56A0`, `825A9318`, `825AB160`): **how many of today's cards are booked or played** (+3 not 0). Row 8+ reads byte 3 at guest address 0. **Breaks.** Native: the same count over our rows.
2. **`sub_825ABF10(record, i)`** (73; the booking poll `825B3738`): **takes added card i off the show.** It needs a card with test bit 3 (`sub_825B6B08`) that is an added one (slot < 4 and the card at added + 88 x slot), moves the later added cards' +6 down by one, and empties it (`sub_825B66C0(card, 119)`). Returns 1 when done. Row 8+: returns 0 (nothing done) - **safe**, but a card of ours past the save's four could never be taken off. Native for our rows; the game's for its own.
3. **`sub_825AC288(this, set, type, week, match)`** (128; the booking job's build-a-match `825C7908` and the scene picker `825A4F90`): **which script branch a match takes.** A 4 x 8 table on its stack (weeks x matches, each 1 to start); for each earlier week of the month it walks that week's rows, makes 0-3 from the card's +8 / +12 bytes, looks up the week's script record (`sub_825BCDD0` / `sub_825BCCB0`), and the record's link (+92 + 12 x that) writes a later cell. It returns `table[week x 8 + match]`. Row 8+ in an earlier week: card 0, then a read of byte 8 near 0 - **breaks**. A match index of 8+ reads the next week's cell, or past the table on week 3 - wrong, though not a crash. Our extra matches are never script matches, so: native, walking rows 0-7 only, and 1 (the default branch) for a match of 8 and more.
4. **`sub_825ACD18(this)`** (78; the match set-up screen `8245BD5C`): **is the night over** - 0 when no card is booked; else 0 while any card is still 1 (booked, not played); else 1. Row 8+ reads near 0 - **breaks**. Native: the same over our rows.
5. **`sub_825ACE50(this, i)`** (80; `825A93DC`, `825AB238`): **row i's place among the booked cards** (0, 1, 2 ...), or 0 when row i is empty. It keeps an 8-int array on its stack whose ninth entry is the row buffer's first word: row 8+ writes into the list it is reading, then reads near 0 - **breaks**. Native: the same over our rows.
6. **`sub_825AE198(this, out, person)`** (141; a superstar's page, `825AA500`): **a person's record this month** - for every week up to now and every show (RAW, SmackDown, Superstars), each played card (+3 = 2) the person is on: matches, wins (`sub_825C0EB0` = 1), the second count (`sub_82790D38`), and the last finishing place. It checks the card address for 0 and skips it - **safe** past 8, but our extra matches would **not be counted** in the page's record. Native (the same over our rows) if they should count.
7. **`sub_825AEF60(this)`** (100; `825B3980`): **created superstars taken out of Universe** - for every person on today's cards whose id is below 50 and flagged in the bit set at P+23700, the slot's byte +7 is set to 1 (`sub_825B6798` / `sub_825B6968`); then each flagged id goes (`sub_825AEB80`), the two references at P+20750 / P+20754 are cleared if they name it, and both bit sets are cleared. Row 8+: byte 2 at address 0 - **breaks**. Native: the same over our rows, calling the game's three helpers.

**So**: five break with a count above 8 (1, 3, 4, 5, 7). One is safe but couldn't remove our cards (2). One is safe but leaves our cards out of a record (6). All seven become native ones that walk the rows through one row function of ours: the game's eight, then our table's. Each would be compared with the game's own on a show of 8 or fewer (the same answers) before any show passes 8, as 32.1 stage 2 says. None of the seven writes a result. The writes are 2's emptying a card, 3's stack table, and 7's slot byte +7 and bit sets.

Still to read before any code (32.1 stages 3 and 4): `sub_825B1C90` and the after-match pass with an index of 8+ (30.4's crash), and the hub list's widgets past 8 rows. **Questions for Main / the user:** should a show's extra matches count in a superstar's monthly record (6)? Is the order of work OK: stage 1 (our table, the count and row i past 8), then these seven one at a time with the 8-row comparison, then stages 3 and 4, and only then a show above 8?

### 32.3 More than 8 matches: the after-match pass and the other readers (25 November 2026; read, nothing built)

Main (the user's line): extra matches past 8 **count in a superstar's monthly record** (keeper 6 goes native too). The order is approved: our table inert first, then the seven one at a time with the 8-row comparison, then the after-match pass and the hub list, then a show above 8.

**The after-match pass `sub_825B4E38(this, match, r14)`**: every use of the match index goes through **row i's card** (`sub_825AC5D0` -> `sub_825ABE98`). That includes its helpers `sub_825B1A70`, `sub_825B4328`, `sub_825B1BB0`, `sub_825C1C48`, the relationship pass `sub_825C3D70`, `sub_825B3E30` (through `sub_825AC640` / `sub_825ADED8` / `sub_825AE098`, each of them `sub_825ABE98`) and the title hand-over `sub_825B2710` (its one "8" is a two-step loop of 4 bytes, not a match). **None keeps an 8-row list or a table by match.** The result writer `sub_825AE520`, the card write-back `sub_825AE4B8` and a person's slot `sub_825AE108` go through `sub_825ABE98` too.
- **`sub_825B1C90(this, i)`** ("is every match but i played", from the after-match pass): walks the count, takes each card through `sub_825AC5D0` **with no check** - row 8+ = card 0, then byte 3 near 0: **30.4's crash**. Once `sub_825ABE98` answers rows past 8 with our cards (stage 1), it reads real cards: **nothing of its own to replace.**

**The other readers of the show record** (not the seven; they take the count and the rows another way):
- `sub_825ABBC8(record)` - a record's count (as `sub_825AC908`, for any show and week). It needs ours added, as the count does.
- Three loops on that count that take each card through `sub_825AC520` (-> `sub_825ABE98`) **with no check**: `sub_825CCDD8` (the booking job: has a played kind-10 match for the tag team title, any show, any week of the month), `sub_825CD0F8` (the booking job), `sub_825AA2C8` (a screen, 530 lines). Past 8, **the same crash as `sub_825B1C90`, and the same cure**: stage 1's row answer.
- `sub_825AC060(record, i)`: row i's regular number, -1 for an added card - through `sub_825ABE98`, so ours read as added (-1). Safe.
- `sub_825AC0E8` / `sub_825AD240`: the game's own "add a match" - the first free slot among the save's four, an 88-byte copy into it. It only knows those four: when they're full it adds nothing (returns 0). Safe. Our cards past the fourth are written by the port, not by this.

So **stage 1 is the cure for everything that goes through `sub_825ABE98`**: the after-match pass, the result writer, the hub's rows, the booking job's checks. That's two counts (`sub_825AC908`, `sub_825ABBC8`) and one row answer (`sub_825ABE98`) taking our table. **Only the seven keepers have their own 8-row buffer** and must be replaced one by one. Stage 1 stays inert while no show is above 8: our table is empty, the counts and rows are the game's.

Next to read: stage 4, the hub's match list widgets past 8 rows.

### 32.4 More than 8 matches: the hub's MATCHES page (25 November 2026; read, nothing built) - a blocker

The hub page object (the one whose +52 is the button bar's layout, section 24.1) is built for 8 matches:
- **+3984: eight card copies of 88 bytes** (to +4688), filled by **`sub_824967A8`** (from `82497E08`, `824980A0`, `824983A8`, `8249895C`), which copies **every card of the count** (`sub_825AC640(i)` into +3984 + 88 x i) **with no cap**. Right after them: +4688 the count, +4700 the month, +4704, +4720, +4728, and **+4732 the list of 8 match numbers**, then +4764 / +4768.
- **`sub_82497B38`** fills the list at +4732 with the booked matches, **at most 8** (the rest left out), and puts its length in +60. The cursor is +56.
- Readers of the copies (+3984 + 88 x i, +3987 the state): `sub_824965B8`, `sub_824977C0`, `sub_824990E8` (786 lines), `sub_82495F48`, `sub_82498A68`, `sub_82497CD0`, `sub_82498988`. Readers of the list: `sub_82497CD0` and `sub_82498988` (the cursor's row by match number, a loop of 8).

**With a count of 9 or more, `sub_824967A8` writes past the 8 copies, over the page's own count, month and match list. 24 would run about 1.4 KB past the list, maybe past the page object itself.** It's a write into the page, not a read near 0, so the result is unpredictable rather than an at-once crash. Today's limit of 8 (the MATCHES row: 5-8 a show, 7-8 the pay-per-view) is exactly what fits.

The ways past it, each to be read further before choosing:
- **A. The hub shows 8 at a time**: the copy loop capped at 8, and the hub's page of matches moved by a window (e.g. LEFT / RIGHT on the MATCHES list switches between matches 1-8, 9-16, 17-24). The page's copies and list are refilled for the window; everything outside the hub keeps true match numbers. Needs: every hub reader above to turn a row of the window into the true match number when it calls the game's match functions (play, simulate, pick the winner). The calls from the page with a match number have to be found and read first.
- **B. A bigger page**: the page object's allocation made larger, with the copies and list moved to the end. Every reader above uses fixed offsets (+3984, +4688, +4732 ...), so all of them would change: by far the largest, and touching UI code that runs every frame.
- **C. Matches past 8 aren't on the hub list**: the hub lists 8; the rest of the night (9-24) is simulated by the port when the day is left, with the results written through the game's own result writer (the same as the hub's SIMULATE), and seen in the news and records. Smallest, but the player can't play or pick those matches.

**Question for Main / the user:** which way (A, B or C)? A is the likely one if the player should play matches 9-24. C if a show of 12 / 24 is mostly for a fuller card. The seven keepers (32.2) and stage 1 (32.3) are needed in every case.

### 32.5 More than 8 matches, stage 1: our table (25 November 2026; built, not run)

The user's choice (via Main): **A** - the hub shows 8 at a time, LEFT / RIGHT for 9-16 and 17-24, every match playable, simulatable and pickable. Extra matches count in a superstar's monthly record.

Stage 1, **inert while empty**:
- **Our table**: guest memory for 4 shows (RAW, SmackDown, the pay-per-view, Superstars - the save's added tables 11-14) x 16 cards of 88 bytes, each show's cards stamped with the absolute week (day / 7) they're for. Another week reads as none. A card is in use when +3 is not 0, and the used ones are taken in order.
- **The answers**: `sub_825AC908` (today's count) and `sub_825ABBC8` (a record's count) add the show's cards in use. `sub_825ABE98` (row i's card) answers a row past the game's rows (regular + the save's added in use, at most 8) with our card i - rows. The show of a record is found from its +12, the save's added table of that show, which the record only has for the current week. With the table empty every show, each costs one atomic load and gives the game's own answer.
- **With the save**: the side file gets a section "XEX1" after the own belts' rows (the four week stamps and the cards). It's read back with the save; a side file without it means none. An older build stops reading before it.
- Nothing writes into the table yet: the MATCHES row still offers 5-8. The seven keepers (32.2) come next, one at a time, each compared with the game's own on a show of 8 or fewer.

### 32.6 Stage 1 inert + keepers 1, 4, 5 compared (25 November 2026)

Two hidden launches in `runs\svrtest\game`, the months-in save's copy (day 168, RAW), `SVR2011_TEST_KEEPERS` on (`proof\keepers`):
- **No "DIFFERS"** in either. Keeper 1 (booked count) agreed with the game's own 23 and 31 times, keeper 5 (a row's place) 21 and 29 times. The match was played as before (with the game's own run-in in the second), and the second launch simulated the rest of the night, left the day (168 -> 171) and saved. **The side file had no XEX1 section** (the table empty) in both.
- **Keeper 4 (night over) was never called**: its one caller in the match set-up screen asks only on one path (`sub_825A6CD0` = 1 and +1956 = 0) that neither route took. Main: not hunted with more runs; compared once a show above 8 exists.
- The first launch's route didn't get back to the hub after the match (its own fault: too short a wait before A on EXIT); the second's did.

### 32.7 Stage 2: all seven keepers written (25 November 2026; built, keepers 2/3/6/7 not run)

One commit each, so any one can be backed out: 99e06394 (the native row walk + keeper 1), 6ae4b8b2 (4), 5de15a69 (5), ecb241b7 (3), a95dbc10 (6), b7647641 (2), 04b37966 (7). Debug and release build clean.
- **Keeper 3** (`sub_825AC288`, the script branch) needed only a guard: it walks the month's *earlier* weeks, which have no added cards and none of ours (`sub_825ABAD0` gives the current week's only), so it never meets a ninth row. A match index of 8+ (a card of ours) takes the default branch, 1, instead of reading past the game's 4 x 8 table.
- **Keeper 6** (`sub_825AE198`, the monthly record) native over every week's rows, then ours, so extra matches count (Main). Compared beside the game's by `SVR2011_TEST_KEEPERS` (the five output words).
- **Keeper 2** (`sub_825ABF10`, take an added card off): a row of ours is taken as the game takes its own (bit 3 by `sub_825B6B08`, then emptied by `sub_825B66C0(card, 119)`); the game's rows stay the game's. Nothing to compare until a row of ours exists.
- **Keeper 7** (`sub_825AEF60`, created superstars out): native only when today has cards of ours. It writes as it goes, so it isn't run beside the game's: no comparison; on any other show the game's runs alone.
- Keepers 1, 4, 5, 6 and 7 answer natively only when **today's show has cards of ours** (`TodayHasMine`). Keeper 2 when the row is ours, keeper 3 when the index is 8+. With the table empty, every one is the game's own.
- To see in a run (a folder when one is free): keeper 6 beside the game's on a superstar's page (the months-in save: a person with matches this month). Keepers 2, 4 and 7 only once a show above 8 exists.

Next: the A read - every hub call that turns the MATCHES page's row into a match number (play, simulate, pick the winner), for windows of 8 (32.4).

### 32.8 The A read: how the hub turns a row into a match (30 November 2026; read, nothing built)

- **PLAY needs no mapping.** The match the game plays is G+24, written only by `sub_825AB040`: in the normal mode (G+28 = 1, set by the reset `sub_825A80A0`) it's `sub_825A55B0`, **the first unplayed match** over the whole count (each through `sub_825ADFB8` -> row i's card). With stage 1's full count and rows, that's already a true match number past 8. The game plays a night's matches in order; the hub doesn't choose which.
- **SIMULATE has one choke point**: `sub_825B5600(this, match, mode)` (simulates match i: `sub_825B11D8` / `sub_825B1388`, then the after-match pass). Its hub callers are `sub_824965B8`, `sub_824966D0` and `sub_824A1430`, which pass **the page's row**. The match set-up screen `sub_8245C2B0` passes a true number.
- **The page's own calls with its row**: `sub_825ADFB8` (a match's state) from `sub_824965B8`, `sub_824966D0`, `sub_82497200`, `sub_82497E10`, `sub_824A00A0`, `sub_824A1430`; `sub_825AC640` (a card copy) from `sub_82494F00`, `sub_824965B8`, `sub_824967A8` (the filler), `sub_82497200`; `sub_825AC5D0` from `sub_82497B38` (the list) and `sub_8249DE20`; the count `sub_825AC908` from most of them.
- **Pick the winner** (24): our result-writer hook finds the card with `ExtraUniverseCardAt(type, week, match)`, which knows only the regular cards. A pick on an added match (5-8 today) finds no card and silently keeps the game's result. Fixed by taking row `match` of `ShowRows` instead, which covers the added cards and ours.

**The design (for Main's OK):**
1. **A window** 0 / 1 / 2 for today's show, used only while today has more than 8 rows (else 0: inert).
2. **Window scope**: each hub page function above is hooked to raise a scope counter while it runs (one thread, the UI's). Inside the scope, today's count answers the window's (at most 8), and row i of today's record answers row 8 x window + i. So the page's 8 card copies, its list, its state reads and its rows all agree with the window, and nothing outside the hub page (the after-match pass, the booking, the result writer, the native keepers) ever sees it.
3. **`sub_825B5600` called inside the scope**: the row becomes the true match number (+ 8 x window), and the simulation runs with the scope lowered, so it sees the whole night.
4. **Switching**: a button on the MATCHES list moves the window, then the page is refilled through the game's own filler and list builder. **Question**: LEFT is the game's own (off the list, towards leaving the day, which the kit routes use), and LB / RB are held for pick-the-winner. Proposal: **LT / RT** switch the pages, with the button bar's hint "LT/RT: MATCHES 9-16". Or another button?
5. The button bar hint and the list's header show which 8 are on the page.

PLAY stays in order (the game's rule): the next unplayed match is played, whichever page is shown. **Question 2**: OK, or should PLAY take the page's cursor match?

### 32.9 The proof runs, and a correction to 32.8 (30 November 2026)

**Correction to 32.8:** PLAY does **not** take the first unplayed match. **A on the MATCHES list plays the cursor's match**: the set-up runs in its cursor mode (G+28 = 0) with the row the set-up screen took from the page (`sub_825B3A40(.., setup, match, ..)` builds the rule and people, then `sub_825AB040` reads G+24). Seen: page 2's row 2 set up match index 1 (match 2, already simulated). The "first unplayed" mode (G+28 = 1) is the set-up screen's other path. So PLAY needs the page's offset too. The window shown when A is pressed on the list (the list seen on screen in the last 300 ms) is kept for 10 s, and both of those take + 8 x window. Seen: "the match built from row 2 = match 10", set-up match index 9, the result written to match 9.

Hidden runs in `runs\svrtest\game2` on a copy of the months-in save (day 168 RAW; `proof\pages`):
- **Pages**: LT / RT change the page at the press (applied in the hub's own tick). Page 2 shows matches 9-11 with the real main event last. The matches are numbered by their true place (page 1: MATCH #4 ... #7). The hint takes turns with the pick's, 3 s each, and fits the bar: "LT/RT: 1-8 (PAGE 1/2)".
- **Pick the winner**: on page 2 (match 9) and on an added match (5): the pick turned the result in both (a7c22c56's fix, proven).
- **Simulation**: rows 1-11 went to matches 1-11, the result writer's match numbers 0-10 in the same order, and all 11 were finished (X24).
- **Fewer matches**: this save's roster gives 11, so the night had 11 at a setting of 12 or 24 ("the night has 11 matches, not 24: only 20 superstars were free"). The added matches' pool now leaves out records named DEFAULT, the empty created-superstar slots that the game's own check `sub_825B75A8(id, 0)` passes (they made two DEFAULT matches before).
- **The night left**: 168 -> 171 after a night of 11.
- **8 or fewer** (X0): no page lines, keepers 1 and 5 the same as the game's (31 and 29 times, no DIFFERS), the bar as before.
- **MAIN EVENT** showed on page 1's last row: `sub_824970D8(page, row)` shows the header on the list's last row (+60 - 1). Now, on a page that isn't the night's last, the list's length is one more for that call.
- **Not run yet on the final build** (17ea6517): the DEFAULT filter by name, the MAIN EVENT header, and PLAY's people after the `sub_825B3A40` mapping. The run before showed the mapping right, but the card was DEFAULT vs DEFAULT.
- Kit traps: twice the test game was still running after the route's end (the folder's game.log held open); stopped by its PID. The X24 / X0 routes missed the game's own "proceed to the next event?" question (route only).

### 32.10 The added matches' pool: only people with a brand (30 November 2026)

The gap named in the merge 94ff4574 (DEFAULT vs DEFAULT with more matches than free superstars): ids 0-3 were taken from the title rankings and passed the game's own Universe check, `sub_825B75A8(id, 0)` and `(id, 1)` alike. These are created superstars the game counts as in Universe, never named (DEFAULT) and with no brand; the game's own booking never books them, as it books by brand. So the pool asks the game's check in mode 1, as the booking does, and takes only people with a brand (the roster's +17): RAW / SmackDown and shows built on them their brand's people, an exclusive pay-per-view its brand's, Superstars and a shared pay-per-view either brand. One log line says who was left out and why: "the added matches' pool: N free in the rankings, M taken; left out: X without a brand, Y of the other brand, Z the game does not book".

Seen (one hidden run in `runs\svrtest\game2`, the months-in save's copy, day 168 RAW at 12): "24 free in the rankings, 16 taken; left out: 8 without a brand". The added cards no longer have ids 0-3, no DEFAULT match was made, and the night had 9 matches. The 16 are the same real superstars the earlier runs took (their 20 were these 16 and ids 0-3). The roster dump prints only a match's people, so ids 0-3's records weren't printed. The route didn't leave the day (built for 11 matches, the night had 9: route only).

## 44. WATCH - a Universe match CPU against CPU (1 December 2026; built, runs below)

From BryanCisf's Universe mod (PR #66, MIT): the user asked for his features the port lacks, built the port's way (1 December 2026). His PLAY AS was the first. The game fields below were found by **BryanCisf**; the code (`universe_watch.cpp`) is the port's own.

**Step 0 (three hidden runs, the months-in save):** in the port, picking a Universe match opens the game's own superstar select with the controller bar ("1P [pad]" over one person, "COM" over the other); LEFT / RIGHT move 1P between the two; there's no spot with no player. So each controller already chooses whom it plays (CONTROL PARTNERS for tag is the game's too); what's missing is CPU against CPU. BryanCisf needed a PLAY AS page because his direct preview skips the select screen. The user chose **only WATCH** (1 December; a full PLAY AS page was built and run first, then left out).

**WATCH:** with Extra Universe on, a Universe match's VS screen has "Y WATCH" beside its button bar; Y plays the match with everyone the CPU's, and its result counts as a played match's.
- **Which VS screen:** an exhibition's is the same screen with the same tabs (PLAY, MATCH CREATOR, SELECT ARENA, SIMULATE: tabs 1 2 4 16), and `sub_825A6CD0`, the select mode and the rule read the same in both; the Universe set-up `sub_825AB040` runs only after PLAY. So the hub tells: A on its MATCHES list (`universe_edit.cpp`, the list seen within 300 ms) marks the next VS screen a Universe match's; the mark ends at the match build, or when the list is on screen again 2 s after.
- **Y:** in the VS screen's update (`sub_8247A3D8(screen)`, a new hook, the game thread): every person's controller as the VS screen keeps it set to the CPU - the select manager `*0x82EDE630`, mode at +13520, records at +120 + mode x 1352 + place x 204: +44 the controller (-1 the CPU; what the match set-up reads), +56 its badge - the cursor (+72) put on PLAY (the tab of value 1 among screen +280 + 4 x k) and the game's own A called (`sub_8247AFC8(screen + 28)`).
- **The build:** `sub_828BC5E8(match)` (the hook in `test_match.cpp`, match == `*0x82EDEB48`): the people at match +432 + i x 2116 (+8 the person x 100): the byte at -8 set to 1 (the CPU), the low 3 bits of the byte at -4 to 6 (the CPU). A tag lineup rebuilt on the way loses +44, so these are written too, once.
- **The people:** the pane `sub_827323D8(manager)`: +88 the count (up to 6), records of 204 bytes at +120 (+0 the person, +4 set; 322 an empty place). The Royal Rumble (`sub_828B3E88(*pane) == 1`) has its own entrant list: Y does nothing there.
- **The hint** is drawn over the bar in the game's font (as the port's other pages), only while a Universe match's VS screen updates.

**Log lines:** "universe watch: WATCH - <name> (<id>), ... by the CPU", "universe watch: the match built CPU against CPU - <id> <id> ...".

**The PLAY AS page, built and left out** (for the record): a page on PLAY with CPU / 1P-4P per person, CONTROL PARTNERS and WATCH; in six hidden runs it set the build's bytes as chosen (2P / 1P swapped, a tag partner following 1P, CPU against CPU). Two lessons kept above: the exhibition's VS screen looks the same (the page opened there at first), and a person of an earlier match can sit in a place this match doesn't use (seen once: id 131 after a tag match).

**Seen** (hidden runs in `runs\svrtest\game2`, the months-in save's copy, day 168 RAW; `E:\SvR2011 Work\universe\pa_tests.ps1`): Y on match 1's VS screen - "WATCH - TED DIBIASE (261), R-TRUTH (272) by the CPU", "the match built CPU against CPU - 261 272", and in the match "person 0 - the CPU", "person 1 - the CPU", the entrances playing; the tag match (match 3) - its four people the CPU's in the match; PLAY without Y - player 1's controller as before, no WATCH line; Extra Universe off and an exhibition - Y does nothing of ours. Not seen: the "Y WATCH" hint - the debug suite's shots are the game's frame, before the port's overlays (a hand check); a real second controller.

Also seen in the WATCH runs, not ours and not investigated (Main, 1 December): one Universe one-on-one with no Y pressed (Ted DiBiase vs R-Truth) had its rule line list LUKE GALLOWS as person 2, team 0 - a person of match 3 (a tag) left in a place this match doesn't use.

## 45. RESET UNIVERSE - a backup first, then Year 1 with nothing of ours left (1 December 2026; built, runs below)

From BryanCisf's Universe mod (PR #66, MIT), item 2 of the user's six. Ours existed (section 18: the day-84 block back, our cards and brackets cleared, the hub left); his adds a backup, two warnings and the game's own champions. The user chose (1 December, through Main) to **wipe everything**: a stock Year 1, our set-up included; the backup is what makes that safe.

**Step 0** (one hidden run, the months-in save): our reset put the day back to 84 but left the champions as they were (titles 1, 4, 11 and the unified tag team title kept the months-in holders; a stock start has 123, 275, 297 and 281 / 282). The champions are not in the Universe block (they are at save + the titles' offset, `universe_log.cpp`).

**As built** (`ExtraUniverseReset`, `universe_edit.cpp` pages 4-6):
- **Two steps:** "ARE YOU SURE?" (A goes on), then "LAST WARNING - YEAR 1: EVERY RESULT GOES. YOUR SHOWS, WEEK PLAN AND BELTS GO TOO." (A resets); B at either cancels. Then a page with the result: "UNIVERSE RESET TO YEAR 1 - SAVE THE GAME TO KEEP IT. BACKUP: <date-time>" (A leaves the hub, as before), or "NOT RESET" and why.
- **The backup:** `<user data>\Backups\UniverseReset\<yyyymmdd-hhmmss>\` - `SaveData.dat` and the whole `Saves\.universe` as they are on disk. Failed: nothing reset.
- **Our set-up** (`extra_plan.txt`, `extra_titles.txt`, `extra_matches.txt`, `extra_divisions.txt`, `extra_tournaments.txt` / `.sav` / `.bak`, `extra.bin` / `.bak`) is moved into the backup's `setup\` folder and read again as if there were no files: no week plan, the stock belts, the game's match counts, no divisions, tournaments or rivalries. Show mods' own files (`Mods\Shows`) stay; only their day in the plan goes. The stock looks' copies (`looks\`) stay (pictures of the game's, not set-up).
- **The Universe:** the game's own Universe reset `sub_825A6798` (the Universe block only), the Royal Rumble's winner none (block +20750 = 0x0200: the game's reset keeps it), then the game's own default holders per title, `sub_828BD6C8(title)` for 0-13 (all three found by **BryanCisf**; the title reset goes through `title_new.cpp`'s hook, so a title mod's row is reset its own way). Not our day-84 copy of the block any more: that copy is taken before a save's created superstars load, so after a reset their empty places were back in Universe and the first RAW was booked DEFAULT vs EDGE, DEFAULT vs CHRIS JERICHO and a DEFAULT main event (seen 1 December; the reset as it was in 2.2.6 likely did the same).
- **Not saved:** the game's save is what keeps the reset. A marker, `Saves\.universe\extra_reset_pending.txt`, names the backup and the save file as it was (size and FNV-1a). At the next start, an unchanged save file means the reset never got saved: the set-up comes back from the backup and the marker goes. The game's save removes the marker. His recovery does the same for his files.
- **Saving:** after a reset, B in the hub leaves Universe without the game's save question (nothing it counts as changed); the question comes once a show is played or simulated. The result page says so.
- **Not reset:** his other steps (the default tag teams, the relationships, his own unified-tag handling); the teams' list read the same 7 teams before and after.

**Seen** (hidden runs in `runs\svrtest\game2`, the months-in save's copy with four set-up files of ours added; `E:\SvR2011 Work\universe\rs_tests.ps1`): B at the last warning - nothing changed, no backup; the reset - the four files in the backup's `setup\`, the marker, titles 1 / 4 / 11 / 12 back to 123, 275, 297, 281 / 282 (were 131, 278, 174, 175 / 272), day 84; quit unsaved, then a start - `the set-up back ... (4 files)`, the marker gone; the reset, RAW simulated, saved - `RESET UNIVERSE saved - kept`, the save file at day 87, no set-up file left, a start after - stock champions, nothing put back. The first RAW after the reset: 272 vs 110, 103 / 135 vs 107 / 179, 145 vs 104, 161 vs 102 (no created-superstar place).

### 45.1 Saved at once; the stock teams and relationships too (1 December 2026, the user's follow-up)

- **Saved at once:** A on the result page starts the hub's own save, ``sub_8248B810(hub, 0)`` (hub = ``*0x82E3DBBC``; every save path of the hub calls it, ``sub_82495660`` among them), and leaves the hub 6 s after the save's image is built (our ``ExtraUniverseForSave`` after), 40 s at most; the player's buttons wait meanwhile. Seen: "Saving content", "Save Successful" about 4.6 s after the image, the save file at day 84, the marker gone, the next start at day 84 with nothing put back. The marker and the set-up's return stay as a backstop (a crash during the save).
- How it was found: B in the hub after a reset saves nothing - the game's "save needed" mark is G + 3040 (``sub_825A63F8`` reads it, ``sub_825A63F0`` sets it), but setting it and leaving by B did not save either (B's save comes from the night's end, not the hub's exit). The save task is made at the hub's start by ``sub_8248BAF0`` (``sub_827232A8``, the save / load task's constructor, kept at hub + 10552); ``sub_8248B810`` starts it. Its busy word +10556 stays set after the save, so the page waits for the image instead.
- **Stock tag teams:** the team table (save + 0xF5C8, 70 x 270) as at start - taken before a save loads once the seven stock teams are there (BryanCisf's rule: first members 281, 104, 131, 175, 135, 103, 102, the rest empty) - is compared record by record on a team's identity only - the count and its five members (before +0x50) and its name (+0x50, a C string of up to 48) - and a record whose identity differs gets its first 128 bytes back. The rest of a record differs between the start-up table and any loaded save's, empty records too (what follows the name's end, much of +128..+269: seen in a diff of records 0, 7 and 40), so it is not the team and stays. The months-in save's teams are the stock seven, so "0 put back" there: a changed team put back is not shown by a run.
- **Relationships:** the input the game's relationship loader ``sub_825A66F8`` got at start (1432 bytes) is kept by a hook and the loader runs again with it at the reset (BryanCisf's way). Not checked by a run: no log of the relationships themselves yet.
- **Rankings' points:** the game's own reset zeroes every place's points (seen: places 70, 71, 78, 80 had 500 / 600 / 600 before); our earlier day-84 copy had kept them. Rankings start from the game's own Year 1.

## 46. EDIT BRANDS - superstars between RAW, SmackDown and the free agents (1 December 2026; built, runs below)

From BryanCisf's Universe mod (PR #66, MIT), item 3 of the user's six: his EDIT BRANDS / ADD SUPERSTAR, built the port's way. His SELECT BRAND popup waits for item 6 (the third brand).

**Step 0** (hidden runs, the months-in save; test aid ``SVR2011_TEST_BRAND_WATCH=1`` logs changes of the brand bytes and of the team table's identities): MY WWE -> SUPERSTARS -> a superstar -> the brand logo opens the game's own page of six logos (RAW, SMACKDOWN, ECW, the legends' W, WCW, WWE). Picking one writes the roster record's **+17 only** (+16 stays): Alicia Fox to the legends' logo 0 -> 4, Chris Jericho RAW -> SMACKDOWN 0 -> 1, at once; leaving asks "Would you like to save these settings?" (default NO). **A tag team is left as it is** (Jericho & The Miz stayed a team with its members on two brands).

**As built** (``universe_edit.cpp`` pages 70-72, ``extra_universe.cpp`` ``ExtraUniverseBrandPeople`` / ``SetBrand`` / ``TeamPartners``): EDIT UNIVERSE gets a row EDIT BRANDS (RESET UNIVERSE moves to the last row).
- Page 70: row 0 the brand - RAW, SMACKDOWN, FREE AGENTS (LEFT / RIGHT) - then its members (everyone the game has in Universe, its own check ``sub_825B75A8(id, 1)``; the legends, +17 = 4, left out), a champion marked. A moves one on: RAW -> SMACKDOWN -> FREE AGENT. X: ADD SUPERSTAR. B back.
- Page 71, ADD SUPERSTAR: everyone not on the brand, with theirs; A marks / unmarks, START moves the marked ones here.
- Page 72: a member of a tag team (the save's team table) moved, and a partner not on the new brand: "MOVE <PARTNER> TOO? A: YES / B: ONLY <NAME>". The team stays a team either way, as on the game's own page (Main, 1 December).
- **The champion rule** (his): a holder of any title (save + 0x7CD70) can't go to the free agents - "<NAME> HOLDS THE <TITLE>: VACATE OR MOVE IT FIRST." RAW <-> SMACKDOWN is allowed, as on the game's page.
- **Written:** +17 at once, the same byte as the game's page; +16 is left (``superstar_mods.cpp``'s guard keys on it). No side file, no override hook. **Saved when the page is left after a change** (Main's follow-up, 1 December): B starts the hub's own save, the same call as RESET UNIVERSE's (45.1); the hub stays. No change: no save. Seen: "EDIT BRANDS' save written - the hub stays" and the next start with the move kept; leaving with no change, no save.
- Test aid ``SVR2011_TEST_BRAND_AT=<id>``: the page opens with the cursor on that superstar. The page's opening line logs each brand's count.

## 47. Survivor Series' 3-ON-3 ELIMINATION (1 December 2026; built, runs below)

From BryanCisf's Universe mod (PR #66, MIT), item 4 of the user's six.

**Step 0** (hidden runs, the months-in save, the test aid below): the game books a pay-per-view as the calendar reaches its day (setting the day straight to 307 left last month's played cards; from day 305, SmackDown simulated, the game moved on to 307 and booked Survivor Series). The stock card: one on one (title 5), a tag team match (title 12, sides 0 1 0 1), one on one (title 4), a triple threat (title 11), rule 54, rule 81 (title 1) - **no six-person elimination**. BryanCisf's booker adds one: the game's rule 0x0B, the six-person elimination tag ("its record already enables elimination"), each person's side (+19 of their 12 bytes) 0 0 0 / 1 1 1.

**As built** (``ExtraUniverseFillMatches``): with Extra Universe on, on the pay-per-view of month 10 (Survivor Series) the first added slot after the rivalries' is ours - rule 0x0B, six people, sides 0 0 0 / 1 1 1, no title, kind 2, placed before the main event (after = regular - 2). The people: the added matches' pool (in the rankings, not on the card, with a brand, booked by the game's own check), no champion. A shared night: RAW's first three against SmackDown's (brand against brand); a brand's own pay-per-view: its 1-3 against 4-6. Not six free: none that night, and a line says why. On by default with Extra Universe (Main, 1 December); with MATCHES set for the pay-per-view it is one of them, with the game's count the one added match. Off: the stock card.

**Test aid** ``SVR2011_TEST_UNIVERSE_DAY=<day>``: the first loaded save's day set to it, once. To reach a night far in the year: set the day before it (a month is 28 days, its pay-per-view on day 27: Survivor Series 307 - use 305, SmackDown, and simulate the night). Kept for Release Testing's Universe chains (Main, 1 December).

**Log lines:** "Survivor Series day 307 - a 3-on-3 elimination (rule 0B): <a> <b> <c> (RAW) against <d> <e> <f> (SmackDown)" (or "(the brand's 1-3) ... (its 4-6)"); "no 3-on-3 elimination tonight: N and M free, not three and three".

**Seen** (hidden runs in `runs\svrtest\game2`, the months-in save from day 305): the 3-on-3 booked - 102 262 145 (RAW) against 267 112 276 (SmackDown), rule 11 (0x0B), six people, sides 0 0 0 / 1 1 1, after card 4; RAW's own Survivor Series - 110 265 160 against 271 219 104; Extra Universe off - the stock card. **Not run:** the 3-on-3 simulated or played. On a night reached by the day aid the game simulates nothing (X does nothing on the list), with or without our card - seen with Extra Universe off too; PLAY starts the first unplayed match. To run on a calendar played up to Survivor Series.

**The long calendar** (2 December, Main's order; ``E:\SvR2011 Work\universe\sv_long.ps1``, runs\svrtest\game, no day aid): the months-in save (day 168) to Survivor Series with every show simulated - months 6-9 (four weeks of RAW / Superstars / SmackDown and each month's pay-per-view), then month 10's four weeks. **long_simulated**: day 307 booked "a 3-on-3 elimination (rule 0B): 110 145 279 (RAW) against 131 176 125 (SmackDown)", the night simulated - "added PPV #0: rule 11 ... people 6 state 2" (the result written) - and day 308 followed. **long_played**: day 307 booked (102 145 160 against 125 276 267), A on the 3-on-3 - "match: rule 0B", the match started. Both as expected: the 3-on-3 is simulated and played on a real calendar (the day aid's jumped calendar could not simulate it, 47 above).

## 48. The look of CREATE / EDIT UNIVERSE: as the game's TEAMS screens (1 December 2026; the user's request)

The user (1 December): "Menus like the other shot is how Create and EDIT Universe should be modeled after to keep that vanilla look" - the hub's TEAMS list and the team edit menu. **Step 0** (a hidden run through every page, side by side with TEAMS): ours showed "THE HART DYNASTY" on every page's banner, a list with no heading, numbers or scroll bar and a second value column, two dim help lines at the panel's foot, and label / value rows for forms where the game has centred buttons with a blue SAVE. Behaviour stays as it was: only the drawing and where the help sits change (Main, 1 December).

**A, the banner** (built): the banner's name is the frame's group ``name_set02`` (0 its dark bar, 1 the name text - ``name_set01``'s text, which the old title code changed, is one the game hides). Its text sprite now carries the page's name (EDIT SCHEDULE, EDIT SHOWS, EDIT BRANDS, CREATE BELT, TOURNAMENTS...).

**B, the list** (built): the TEAMS list's sprites - 0 the heading (x 16, y 99, "TEAM NAME" there), 1-3 the scroll thumb (its ends and middle, centred on their y), 4 the track (x 315, from y 112, 150 long), 28.. the numbers (x 16, from y 112, 14 apart), 39.. the names (x 42). Our heading word per page (DAY, SHOW, BELT, DIVISION, RIVALRY, SUPERSTAR, RANKING); numbers on lists of things (shows, divisions, rivalries, a division's people, DIVISIONS' superstars, EDIT BRANDS' members after its BRAND row, ADD SUPERSTAR), counted from the window's first, at the rows' scale; the scroll bar placed for the window when the list is longer than its rows. Test aid ``SVR2011_TEST_UNIVERSE_EDIT_LOG``: the list group's sprites once.

**C, the help** (built, Main's choice): the help's action phrases ("A: ...", "X: ...", "Y: ...", "START ...", "LEFT / RIGHT ...") on the button bar after the game's prompts, as "LB/RB + X: PICK WINNER" - together when they fit (about 26 characters), else each in turn, 3 s; the rest, the explanation, one dim line at the list's foot. The bar's set is now found on every hub screen, not only on MATCHES. Seen: EDIT BRANDS - "X: ADD SUPERSTAR" / "A: TO SMACKDOWN" in turn, "IN THE SAVE WITH THE GAME'S SAVE." at the foot. Also: the numbers are copies of the row's NAME sprite moved to the numbers' x - the game's number sprites draw their row's own number whatever string they get (a scrolled list's first was numbered 2). Tried and parked: the help in the hub's ticker - its lines ("<show> TONIGHT" 27100, "MATCH #n" 27140.., "<event> %d WEEKS AWAY" 27223) are asked once when the hub opens and cycled, so answering them while a page is up changed nothing; it would need the game's ticker builders (82443510, 824436B0) run again.

**Seen** (game2): screenshots of every page (``E:\SvR2011 Work\universe\proof\brands\look2``, ``lookb``); the chains N, Fp, B2, V1, D1 (the pages' routes), EDIT BRANDS' partner / champion / ADD SUPERSTAR runs and RESET UNIVERSE's cancel / save-now runs as before.

**D, the forms** (built, part 1 - the forms; part 2 the questions next). Step 0b (game2, MY WWE -> TEAMS, A on a team): the team edit menu (TEAM NAME / MEMBERS / ENTRANCE / TAG TEAM MOVES / SAVE) is the TEAMS screen's own layout (root + 136), beside the list's group 11: group 13 (frame ``teamsetting_set``) the menu - five rows centred at x 165, y 144 + 18k, 260 wide: dark bars ``wideuse02_0N`` (alpha 0.1), red cursor bars ``wideuse13_0N`` (the selected one shown), centred texts ``font000_0N`` (scale 0.8), the last row the blue ``wideuse14_05`` (SAVE); group 15 (``member_set``) the MEMBERS form - a title strip (``SS_line`` + ``font001_title``, y 107), value rows 296 wide 18 apart, labels at x 24, values ``font000_mem0N`` right at x 304, the blue button ``wideuse14_06`` (164 wide) under the rows with its centred ``font000``; group 17 (``entrance_set``) the ENTRANCE form - the same and, on its TYPE row, a black value box ``wideuse02_03A`` (x 235, 152 wide) with the arrows ``corsor01L/R``. The three groups are not drawn on the list screen, so ours are COPIES of their sprites added to the list's group (both sets at 240, 17: the same panel).
Our forms - a show (page 10), CREATE TOURNAMENT (30), CREATE BELT (40), CREATE RIVALRY (50), a division (60) - now: the list's sprites off; the title strip with the form's name (a show's page: the show's name, its SHOW row dropped); each row a dark bar, its label at the left (the ENTRANCE form's label text, 7 above the bar's middle) and its value at the right (the MEMBERS form's name text, 8 above); the cursor's row the red bar; on the row LEFT / RIGHT changes, the value in the black box between ``<`` and ``>`` - the ENTRANCE form's own arrows are animated by that form as it runs, and copied they draw nothing (seen); the action row (START, SAVE, MAKE IT THE SHOW'S BELT) the blue button under the rows, red with the cursor on it; the help's one dim line at the foot. Rows 18 apart from y 126, closer when more must fit above the help line (a custom show's nine: about 14). When the groups are not as expected the page is drawn as a list and the log says so once (``universe edit: forms NOT found``) - in every run it said ``drawn as the game's MEMBERS / ENTRANCE form``.
Also with D: an action phrase longer than the bar's room (about 26 characters - ``A: IT STARTS WITH THE SHOW'S NEXT NIGHT``) goes to the foot line, not the bar (on the bar it ran over BACK); the staff help reads ``MODS/STAFF`` (the game's font draws a backslash as a yen sign).
**Seen** (game2): shots of CREATE RIVALRY, CREATE TOURNAMENT, a division, RAW's page, a new custom show (Night Shift: nine rows), CREATE BELT and the pay-per-view page - cursor, arrows, button blue / red (``E:\SvR2011 Work\universe\proof\forms``); the chains N, Fp, B2, V1, D1, EDIT BRANDS partner_yes / add and RESET UNIVERSE cancel as before.

**D, part 2 - the questions** (built): remove a division?, end a rivalry?, cancel a tournament?, delete a show?, the reset's warnings and result, the tag partners' question - drawn in the team menu's style from group 13 (copies into the list's group as in part 1): the question's lines centred in the menu's text (``font000_01``), the first on the menu's dark bar; the A answer on the menu's blue bar (SAVE's ``wideuse14_05``), its words without "A:"; the B answer on the button bar (``B: CANCEL``) when it fits there, else a dim line under the blue bar. Without group 13 as expected: drawn as a list, said once (``universe edit: questions NOT found``); every run said ``drawn as the game's team menu``. Also: a foot line no longer ends in ",." (a comma before the full stop dropped).
**Seen** (game2): shots of the reset's last warning, DELETE NIGHT SHIFT?, MOVE THE MIZ TOO? (``E:\SvR2011 Work\universe\proof\forms\q_*``); the chains N, Fp, B2, V1, D1, EDIT BRANDS partner_yes / partner_no / add, RESET UNIVERSE cancel as before.
**Next** (Main, 2 December): the user's drafts for EDIT SHOW, EDIT CHAMPIONSHIPS and EDIT BRANDS - the game's own pictures (brand logos, show strips, belt art), SAVE CHANGES / CANCEL rows, B with unsaved changes asks as the game's MY WWE does; step 0 finds the pictures first.

### 48.1 The user's drafts: EDIT SHOW, EDIT CHAMPIONSHIPS, EDIT BRANDS (2 December 2026)

The user sent three drafts ("edit show should look more like this draft, same with edit championships and edit brands ... reuse the same assets from the game"). Main's answers: SAVE CHANGES and CANCEL rows (BACK on BRANDS); B with unsaved changes asks as the game's MY WWE does - "Would you like to save these settings?" (yes writes, no leaves unwritten), B with none just leaves; only these three pages (the other forms keep D); step 0 first, then A, B, C.

**Step 0, the pictures** (test aid ``SVR2011_TEST_BANKS``: every texture bank hanging off the hub's root or the layouts it holds asked for names; menuHD.pac's names read with ``svrfmt.py``): ``root + 152`` the belt bank - ``belt_*`` for every title (``belt_WWE``, ``belt_WorldHeavy``, ``belt_WWETag``, ``belt_WorldTag``, ``belt_Interconti``, ``belt_US``, ``belt_Cruiser``, ``belt_Womens``, ``belt_Hardcore``, ``belt_ECW``, ``belt_WCW``, ``belt_Divas``, ``belt_UF``, ``belt_million``); ``root + 228`` the hub's (``MENU/USMI``): the show logos ``PPV_raw`` / ``PPV_sd`` / ``PPV_super``, every pay-per-view's logo, the banners ``PPV_BG_*``, ``BG_*`` belt art for 7 titles, ``brandlogo_RAW`` / ``SD``; ``root + 232`` MY WWE's (``MENU/UMSI``): ``brandlogo_RAW`` / ``SD`` / ``ECW`` / ``FA`` / ``LGD`` / ``WCW``. No arena preview anywhere in the menu packs (arenas have only loading pictures, loaded with the match). Pictures are made with ``ExtraUniversePicture`` (bank + name; ``ExtraUniverseBankHas`` asks first) and drawn by copies of the hub's picture sprite (group 12's ``dummy_BG``).

**A, EDIT SHOW** (built; a show's page - the pay-per-view's keeps D): the top banner off, the page uses the panel. A red title bar EDIT SHOW; EVENT NAME; the SHOW LOGO tile (``PPV_raw`` / ``PPV_sd`` / ``PPV_super`` by base show; caption DEFAULT, a custom show its look's name) and the ARENA tile (the base show's banner; caption the arena's name); CHAMPIONSHIPS - four tiles WORLD / SINGLES / TAG TEAM / WOMEN (EDIT CHAMPIONSHIPS' places 0, 2, 1, 3; a custom show's own belt in a place before its brand's), each the title's ``belt_*`` picture (none found: its name), and CHAMPION: <name> (``ExtraUniverseChampionNames``, both of a tag title, VACANT) of the place shown; then a window of four value rows - the page's fields, SAVE CHANGES, CANCEL. Keys: the CHAMPIONSHIPS row (``g_page_row`` -1, above the fields): LEFT / RIGHT the place, its name on the red bar (a thin bar under the tile drew as a block - the bar has a least height); A on it opens the championship picker once B is built. SAVE CHANGES (row = fields) writes and leaves; CANCEL (fields + 1) leaves unwritten; B: no change - leaves; a change - page 12, the question in D's question style (A yes: written; B no: ``NOT written - cancelled``).
**Seen** (game2): shots of RAW's page, the CHAMPIONSHIPS row, the question, a new custom show switched to SmackDown (logo, banner, belts and champion follow); the runs ``E:\SvR2011 Work\universe\sh_tests.ps1`` - save, cancel, ask_yes, ask_no, plain_b, champ_row - as expected; the chains N, Fp, B2, V1, D1, EDIT BRANDS, RESET UNIVERSE.

**B, EDIT CHAMPIONSHIPS** (built) as the draft's "SELECT CHAMPIONSHIP": the top banner off; a red SELECT CHAMPIONSHIP bar; the slot's brand (RAW / SMACKDOWN CHAMPIONSHIPS), its belt's name and CHAMPION: <name>; "<PLACE> / n OF m"; a grid of six of the belts the slot can take - the same round LEFT / RIGHT walks (fitting the slot, held, no other slot's but the shared tag team title) plus its own - each its ``belt_*`` picture and name, the slot's on the red bar; under it a window of three of the page's rows: the eight slots, DIVISIONS, RANKINGS, TAG TEAMS, and new SAVE CHANGES (row 11: written, left) and CANCEL (row 12: left unwritten). The cursor off the slots: the last slot stays shown. B with a change asks the save question (page 13: A written, B ``NOT written - cancelled``); without, B leaves. A on EDIT SHOW's CHAMPIONSHIPS row opens the page on the show's brand place (RAW / SmackDown shows; ``g_champ_from_show``) and leaving it goes back to the show's page with its row and its own "changed" as they were (the two pages share ``g_page_row`` / ``g_page_changed``). DIVISIONS / RANKINGS / TAG TEAMS as before (TAG TEAMS still written at once).
**Seen** (game2): shots of the page (RAW WORLD: WWE and MILLION DOLLAR, the two held titles that fit) and of the question; sh_tests belt_save, belt_ask_no, from_show (and the six EDIT SHOW runs) as expected; the chains N, Fp, B2, V1, D1, EDIT BRANDS, RESET UNIVERSE as before.

**C, EDIT BRANDS** (built) as the draft's "BRANDS": EDIT BRANDS opens on a new page 73, the brands' cards - RAW, SMACKDOWN, FREE AGENTS, each its logo from MY WWE's bank (``root + 232``: ``brandlogo_RAW`` / ``SD`` / ``FA``), its name, MAJOR SHOW (the free agents: NO SHOW), the day its show is on by the week plan and its superstars; the cursor's card its name on the red bar - then SAVE CHANGES and BACK. A on a card: that brand's superstars (page 70, as before - B there back to the cards). SAVE CHANGES: after a move the hub's own save (as before on leaving), left. BACK or B: after a move the save question (page 74 - A yes: the hub's save; B no: this visit's moves UNDONE, in reverse - each move keeps the brand it had, ``g_brand_undo``), else left. ECW's card comes with item 6 (the third brand). Test aid ``SVR2011_TEST_BRAND_AT``: the cards' cursor on the superstar's brand, the members page's on him once A opens it.
**Seen** (game2): shots of the cards, the question; br_tests' routes take the card step (and leaving answers the question): partner_yes / partner_no / champion / add / saved / saved_next / leave_save / leave_save_next / leave_nochange, new back_no (the move undone, no save) and save_row (SAVE CHANGES saved) - as expected; sh_tests 9/9; the chains N, Fp, B2, V1, D1, RESET UNIVERSE as before.

**E, EDIT CUTSCENES** (built; the EDIT UNIVERSE row read NOT AVAILABLE YET before): page 3, a list in the TEAMS list's look - heading SHOW, numbered rows - of every show (RAW, SMACKDOWN, SUPERSTARS, PAY-PER-VIEW, then the player's) with its CUTSCENES: GAME'S OWN or OFF - each show's ``no_scenes``, the same switch as the CUTSCENES row of a show's page (43). LEFT / RIGHT toggles the cursor's show (< > on its row); B or A leaves, the changed shows written (``ExtraUniverseSetShow``, logged per show and ``EDIT CUTSCENES left (n written)``). No SAVE / CANCEL rows - as the other lists of the D look (Main). The bar: LEFT / RIGHT: ON / OFF; the foot: what OFF does.
**Seen** (game2): shots of the page with RAW OFF and reopened; sh_tests cuts_raw (written once) and cuts_none (nothing written), with the other 9 runs; EDIT BRANDS partner_yes / add / back_no; the chains N, Fp, B2, V1, D1, RESET UNIVERSE cancel as before.

## 49. The third brand and custom shows as brands (2 December 2026; item 6 of the user's six, stage 6a built)

From BryanCisf's Universe mod (PR #66, MIT): "the game's spare show slot (shown as ECW by default) can become a full major brand". The user (2 December): custom shows as brands too - "each custom show (e.g. NXT) can be its own brand with its own roster, and MY WWE's BRAND screen gets a tile for each". Main's answers: +17 = 2 for custom-brand members too, a side file telling the brands apart, a way back (release to RAW / SmackDown); ECW's show SUPERSTARS by default, OFF possible; stages 6a (ECW), 6b (custom shows as brands), 6c (MY WWE's BRAND page), 6d (pay-per-views); cutscenes off on brand nights; every swap logged.

**Step 0** (game2, hidden; test aids ``SVR2011_TEST_SET_BRAND=<id>:<brand>,...`` - those superstars' +17 set once when the hub is found - and ``SVR2011_TEST_ROSTER_DUMP=<file>``):
- MY WWE's six-logo picker writes +17 only: RAW 0, SMACKDOWN 1, **ECW 2**, LEGENDS 4, **WCW 5**, the **WWE** logo 6 (= the free agents). 3 unused.
- Eight superstars set to 2, two weeks simulated: the cards each show books on its own night (RAW day 175, Superstars 178, SmackDown 179) had none of them - but 131, a champion (his title's match on SmackDown, his team partner's tag match on RAW). A control run with RAW <-> SmackDown swaps: RAW's new week took the moved-in, dropped the moved-out - the game reads +17 when it books. So **2 parks a superstar** as the legends are.
- The Superstars show books from RAW and SmackDown members (+17 0 / 1) only. The game books no ECW roster anywhere.
- **Women:** the roster record has no mark of it (the dump: no byte or bit splits the divas from the men but the id's low byte). Their places in Universe do: every diva's points are world 0, mid-card 0, women > 0; every man's women 0 (the test save). ``IsWoman``: women's points > 0, or no world and no mid-card points.

**6a, ECW** (built):
- **Members:** +17 = 2 - MY WWE's own ECW logo moves people on and off it.
- **Its show:** ``extra_matches.txt``'s line ``third-brand=off | superstars | show:<folder>`` (no line: superstars). EDIT BRANDS' ECW card: LEFT / RIGHT - NO SHOW, SHOW: SUPERSTARS, SHOW: <a show of the player's>; written with SAVE CHANGES (or the question's YES), as it was on NO.
- **Its night** (``ThirdBrandNight``, from ``ExtraUniverseFillMatches`` - the game's "how many matches" - once the night's cards are booked): every person on each card is replaced by a member - a woman by a woman, a tag team's two by two free members of one team of the brand first, nobody twice; a title or #1 contender's match becomes a plain match (the brand has no belts yet); each card logged "<was> -> <now>". Fewer than 8 members: the game's card stays (logged). No added matches of ours on a re-cast night. Cutscenes off on a re-cast night (``g_third_recast_day``).
- **EDIT BRANDS:** four cards - RAW, SMACKDOWN, ECW (brandlogo_ECW; its show, its day, its members and "(8 NEEDED)" when short), FREE AGENTS - then SAVE CHANGES, BACK; the members page's BRAND row and A's next brand go RAW -> SMACKDOWN -> ECW -> FREE AGENT.
- **Champions:** a title's holder can't be moved to ECW either (the free agents' rule: "HOLDS THE <TITLE>: VACATE OR MOVE IT FIRST"). MY WWE's own ECW logo isn't refused yet (6c, with the BRAND page).
**Seen** (hidden): third_tests (runs\svrtest\game, ``E:\SvR2011 Work\universe\third_tests.ps1``) - recast (ten on ECW: day 171's three matches re-cast, 284 158 -> 102 110, 174 291 -> 56 297 (divas), 175 104 -> 125 145 with its contender's stake off, all three simulated), few (five: the game's card stays), show_off, option_off - as expected; shots of the cards (ECW < NO SHOW >) and ECW's members; br_tests 13/13 incl. ecw_move (176 1 -> 2) and ecw_show (written off), champion (131 refused: not to ECW); sh_tests 11/11; the chains N, Fp, B2, V1, D1, RESET UNIVERSE cancel as before.

**6b, custom shows as brands** (built):
- **The file:** ``Saves\.universe\extra_brands.txt`` - ``show=<folder>`` a show that is its own brand, ``member=<id>,<folder>`` its members (their +17 is 2, as ECW's: the game books them nowhere; the file tells the brands apart - ECW's members are the 2s without a line). In RESET UNIVERSE's setup files.
- **EDIT SHOW** (a custom show): a BRAND row before CUTSCENES - THE BASE SHOW'S / ITS OWN (ECW's show reads ECW'S SHOW and does not change). Written with SAVE CHANGES or the question's YES; back to THE BASE SHOW'S releases its members. Its help: "WITHOUT EXTRA UNIVERSE NOBODY BOOKS THEM: EDIT BRANDS' X RELEASES THEM."
- **EDIT BRANDS:** the brands are RAW, SMACKDOWN, ECW, each custom brand (the show's name in the logo's tile, OWN BRAND, its day, members, "(8 NEEDED)"), FREE AGENTS - four cards in sight, the window following the cursor; the members page's round and ADD SUPERSTAR take them; a move writes +17 and the file's line (undone on the question's NO). ECW's SHOW list leaves out the shows that are brands. The champion rule covers them.
- **The way back** (Main): X on ECW's or a custom brand's card - "RELEASE <N> OF <BRAND> TO RAW / SMACKDOWN?" (page 75; A: released at once, saved with the moves) - a custom show's members to its base show's brand (Superstars: by turns), ECW's by turns. A deleted custom show releases its members too. The Extra Universe option's text says it: before switching it off, X on their brand's card.
- **Its nights:** a brand show's nights are re-cast as ECW's (``ThirdBrandNight`` with its folder); the ECW night takes only the 2s without a line. More of one kind on a card than the brand has free (a divas' triple threat, two divas): a one on one of two of them instead of the game's card.
**Seen** (hidden, game): nxt_night (NXT its own brand, ten members, Tuesday: four of four re-cast - 295 293 294 -> 56 297 "a one on one: not 3 of its women free" - and ECW, nobody else on 2: "0 members, 8 needed", the Superstars card the game's), nxt_brand_row ("show nxt - its own brand"), nxt_card (ADD SUPERSTAR two "to the custom brand nxt", X - "brand nxt released - 2 members back to RAW", the hub's save) and 6a's four - as expected; game2: br_tests, sh_tests, the chains, RESET UNIVERSE.

**6c, MY WWE's BRAND page** (built):
- **Step 0** (layout dumps while moving the game's cursor): the page is MY WWE's layout (``root + 132``) group 24 (31 sprites: the title, the hovered brand's name - sprite 2 - six tiles ``wideuse02_01..06``, six cursor bars ``wideuse03_01..06`` (the one shown is the cursor), the PAINT TOOL LOGO row ``wideuse02_07`` / ``wideuse13_07``, the logos ``brandlogo_RAW / SD / ECW / LGD / WCW / FA``, the locks), drawn by group 2's ``SS_brand`` sprite's set; **the page is up when that sprite is shown** (group 2 shows ``SS_list``, ``SS_setting`` or ``SS_brand`` for the list, the superstar's page and the logos). The superstar's name: group 3's ``font001_name``.
- **The custom brands' tiles:** the game's logos moved up a little (rows at y 148 / 194, 42 high; PAINT TOOL LOGO at 228), a tile a custom brand under them (y 253, three in sight). The game's cursor and A stay the game's - our tiles have their own buttons: **Y** moves our mark along them, **X** joins the marked one (+17 = 2, extra_brands.txt); the bar says "Y: CUSTOM BRANDS" / "X: JOIN <NAME>", what was done, or "MY WWE'S BRAND: <NAME>" for a member. (A cursor of ours in the game's grid would need the page's input held - not done.)
- **Champions:** the game's own logos already refuse them - its ATTENTION box: "<NAME> currently holds the <TITLE>, and can not belong to a Brand other than Raw or SmackDown." Our X refuses as well ("HOLDS THE <TITLE>: VACATE OR MOVE IT FIRST"); a champion's +17 turned to 2 by anything else is put back (a safety net, not seen needed).
- **Leaving a custom brand:** a member the game's logos move (her +17 changed while her page is up) loses her extra_brands.txt line.
- **The banner:** a custom brand's member has the ECW logo there (her +17); the brand's name is drawn in its place (group 3 copied: ``brandlogo_ECW`` off, a ``font001_name`` copy).
- Not done: our hint stays on the bar behind the game's ATTENTION box.
- Test aid ``SVR2011_TEST_SET_HOLDER=<title>:<id>``: that superstar the title's holder when the hub is found.
**Seen** (hidden, game): picker_join (Alicia Fox: Y marks NXT, X - "to the custom brand nxt", the banner reads NXT), picker_refuse (her made the Divas champion: the game's ECW logo - its own ATTENTION box, her brand kept; X - "the custom brand refused"), picker_leave (an NXT member moved by the game's logos: "2 -> 0", her line gone) and the 11 runs of 6a / 6b; game2: br_tests, sh_tests, the chains, RESET UNIVERSE.

**6d, the brands' pay-per-views** (built): a month's word in ``ppv-brands=`` can be ``ecw``, or ``show:<folder>`` for a custom show that is its own brand (whatever its base); EDIT SHOWS' PAY-PER-VIEW page offers ECW and those shows. That night (``ExtraUniverseFillMatches``, type 5, before the exclusive nights' code) the game's six cards are re-cast with the brand's members, as its weekly nights - a title or contender's stake taken off; too few members (under 8): the event as before (a brand show's base brand's exclusive night, ECW's - both brands'). Cutscenes off on any re-cast night, pay-per-views too.
- **Limit:** six matches take 12-14 people. With fewer members, the cards left after the brand ran out keep the game's people (RAW / SmackDown), logged per card - seen with ten members: 4 of 6 re-cast. A shared night ("both") does not bring ECW or the custom brands in.
**Seen** (hidden, game; the day aid on day 193, SmackDown simulated, day 195 booked): ppv_ecw and ppv_nxt (ten members: four of six re-cast, a divas' match among them; matches 5-6 kept, logged), ppv_ecw_few (five: the game's card) and the 10 runs of 6a-6c; game2: br_tests, sh_tests, the chains, RESET UNIVERSE.

**Polish after 6d** (Main, 2 December): (1) "14 FOR A FULL PAY-PER-VIEW" where the player chooses - the PAY-PER-VIEW page's value for an ECW or custom brand month ("ECW - 14 FOR A FULL PAY-PER-VIEW", members counted once a second) and the ECW / custom brand card under 14 members ("10 MEMBERS - 14 FOR A FULL PAY-PER-VIEW"); a kept card's log line says "- other brands' people on it". (2) MY WWE's BRAND page: a custom brand's tile shows the show's picture (its calendar stand-in texture, ``ExtraUniverseShowPictureName`` - a show in the week plan with a picture) left of its name; our mark is the TEAMS forms' blue bar (``wideuse14_06``), shown only once Y has been pressed - the game's cursor stays its red frame; X acts only on a marked tile; the bar says "Y: CUSTOM BRANDS" until then, then "X: JOIN <NAME>" / "Y: NEXT CUSTOM BRAND".
**Seen** (hidden): shots of the picker (the NXT logo on its tile, the blue mark beside the game's red cursor), the cards (ECW "10 MEMBERS - 14 FOR A FULL PAY-PER-VIEW"), the PAY-PER-VIEW page (every month "ECW - 14 FOR A FULL PAY-PER-VIEW"); third_tests 14/14 (picker_refuse now presses Y before X), br_tests, sh_tests, the chains, RESET UNIVERSE (33/33).

## 50. Planned add-on: translated Universe pages (item 5 - out of 2.2.7; design only, not built)

The user (7 December): 2.2.7 as soon as possible; translations out of it. The design, kept for whoever adds them:
- **Languages:** the port's own - the ``user_language`` cvar (1 EN, 3 DE, 4 FR, 5 ES, 6 IT), read at start; the game's font has the accents (``menu_hooks.cpp``'s tables are UTF-8).
- **One choke point:** every text our pages draw passes ``PoolText`` / ``Text`` / the button bar's hint (``universe_edit.cpp``). A ``Tr(text)`` there translates the final string - no edit at the ~330 places that build them (universe_edit 282, extra_universe 48, universe_watch 3, all upper case).
- **The catalogue:** ``port/src/lang/universe_{fr,de,es,it}.inc``, compiled in, UTF-8, upper case. Exact rows ``{"SAVE CHANGES", "..."}`` and templates with ``{}`` for what stays as it is - names, numbers, show names: ``{"CHAMPION: {}", "..."}``, ``{"{} MEMBERS", "..."}``. Exact first, then the template whose fixed parts match most text; no word-by-word guesses, names never translated. The bar / foot line split (48 C) happens first, so each phrase is its own row.
- **Spanish** from BryanCisf's catalogue (PR #66, ``universe_locale_es.inc``, about 600 rows, MIT - credited) where our English is the same; French, German, Italian new - to be checked by a speaker before a release.
- **Coverage:** a test aid ``SVR2011_TEST_LANG_MISSING=1`` logs each drawn string without a row (once each); a tour of every page per language (``--user_language=3/4/5/6``) ends with none missing, with shots.
- **Not translated:** the game's own strings (already the game's languages), save and side-file contents, log lines.
- Open when it is picked up: compiled in (no missing files) or a text file players can correct.
