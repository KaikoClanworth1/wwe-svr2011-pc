# Universe

Universe extends the game's WWE Universe mode with a calendar editor, a
third major brand, editable rosters and championships, rankings, match card
tools and local multiplayer control. It is designed and developed by
**BryanCisf** (see [CONTRIBUTORS.md](../../CONTRIBUTORS.md)).

This guide covers Universe 0.5.3 as included in the port: what each feature
does, where to find it in the game, and where its code lives. For build and
review notes, see [universe-integration.md](universe-integration.md).

## Contents

- [Where to find it](#where-to-find-it)
- [Features](#features)
  - [Customize Universe](#customize-universe)
  - [Calendar, shows and PPVs](#calendar-shows-and-ppvs)
  - [Larger match cards](#larger-match-cards)
  - [Brands and rosters](#brands-and-rosters)
  - [Divisions](#divisions)
  - [Championships](#championships)
  - [Rankings](#rankings)
  - [Match card tools](#match-card-tools)
  - [Match Stakes](#match-stakes)
  - [Play As](#play-as)
  - [Rivalries](#rivalries)
  - [PPV booking](#ppv-booking)
  - [Reset Universe](#reset-universe)
  - [Spanish](#spanish)
- [Controls](#controls)
- [Saved data](#saved-data)
- [Settings](#settings)
- [Code map](#code-map)
- [Changes outside the Universe files](#changes-outside-the-universe-files)
- [Build notes](#build-notes)
- [Tests](#tests)
- [Known limitations](#known-limitations)
- [Credits and licence](#credits-and-licence)

## Where to find it

Everything starts in the game's WWE Universe menu:

| In the game | What it opens |
|---|---|
| **CUSTOMIZE UNIVERSE** (a separate row in the Universe menu) | The Universe editor: calendar, brands and reset. |
| **SELECT MATCH** (replaces the native MATCHES box) | The current card, with the card tools below. |
| The match card | Edit a match (RB), reorder the card (Y), open a match's preview. |
| The match preview (VS screen) | Match Stakes (Y), Simulate, Save and Play As. |
| Rankings | The third brand's rankings and Edit Rankings (X). |
| My WWE | Brand selection and brand logos for each Superstar. |

The editor screens are drawn in the game's own style: native frames, the red
selection bar, the button footer and the game's fonts.

## Features

### Customize Universe

The editor's home screen has three cards:

| Card | What it does |
|---|---|
| **EDIT CALENDAR** | Create, edit or delete weekly shows, minor shows and PPVs. |
| **EDIT BRANDS** | Manage the brands, their rosters, divisions and championships. |
| **RESET UNIVERSE** | Restart Universe at Year 1, with two warnings and a full backup. |

The three cards use original artwork from `port/assets/universe-settings/`,
embedded in the executable.

### Calendar, shows and PPVs

**EDIT CALENDAR** shows the month in the native Schedule style and lets you
change the whole year.

- **Weekly shows:** choose the day of each brand's show and how many matches it
  has. A show can be **major** (its own brand, roster and championships) or
  **minor** (a smaller show that borrows Superstars from the major brands).
- **Minor shows:** create a minor show or series on a free weekday. It
  appears in the calendar with its own logo and arena.
- **PPVs:** create a PPV on any free weekend, edit an existing one, or delete
  a custom one. For each event you choose:
  - name (up to 24 characters), logo and arena, from the game's own art or
    from installed mods;
  - the host brands (one brand for an exclusive PPV, or several);
  - the number of matches (up to 12) and the template it is built from;
  - the championships it defends.
- **Protected events:** the game's landmark events, such as WrestleMania,
  stay protected: they cannot be deleted or replaced, and their native story
  content (Royal Rumble winner, WrestleMania challenge) is preserved.
- **Show conversion:** a weekly show can be converted between major and minor.
  The editor asks for confirmation, releases the members as Free Agents if
  needed and keeps every card that already has results.

Code: `universe_calendar_page.cpp`, `universe_schedule_native.cpp`,
`universe_native_editor.cpp` (forms), `universe_appearance.cpp` (logos and
arenas), `universe_ppv.cpp`, models in `universe_calendar_model.h`,
`universe_minor_model.h`, `universe_ppv_model.h`, `universe_ppv_policy.h` and
`universe_ppv_theme_model.h`.

### Larger match cards

The native Universe stores four matches per weekly show. Universe allows up to
**7 matches on a weekly show** and **12 on a PPV**:

- The extra matches live in guest heap memory and in a side file. The native
  save keeps its original layout, so older builds can still read it.
- The match card menu, its rows, focus sprites and scene templates are
  extended to show the extra matches.
- When Universe is turned off (`universe_five_matches = false`) or the event
  is a protected native road event, the original native routines run
  unchanged.

Code: `universe_shows.cpp`, `universe_card_engine.cpp.in`,
`universe_card_menu.cpp.in`, `universe_scene_adapter.cpp.in`,
`universe_card_limits.h`, `universe_card_plan.h`, `universe_card_storage.h`,
`universe_card_rebooking.h`.

### Brands and rosters

- **Third major brand:** the game's spare show slot (shown as ECW by default)
  can become a full major brand, with its own weekly show, roster,
  championships, rankings and PPVs.
- **EDIT BRANDS:** a card for each brand with its logo. **EDIT BRAND** opens a
  full-screen page in the WWE 2K14 style: the brand's options at the top, the
  logo and roster details on the left, and the members on the right.
- **ADD SUPERSTAR:** a full-screen picker with each Superstar's render,
  overall rating, current brand and held championships. START saves the
  additions at once.
- **Remove members:** removed Superstars become Free Agents when you save.
- **Brand changes:** moving Superstars between brands is applied as one
  transaction. A backup is made first, and cards that already have results are
  never rebooked.
- **My WWE:** each Superstar's brand logo and name follow the saved brand,
  including the third brand. A full-screen SELECT BRAND popup replaces the
  native six-logo selector.
- **Champions:** an active champion cannot be released to Free Agents by
  accident. The editor asks you to move or vacate the championship first.

Code: `universe_rosters.cpp`, `universe_native_editor.cpp`,
`universe_menu.cpp`, `universe_edit_transaction.h`, `universe_team_policy.h`,
`universe_tag_alliance_policy.h`, `nxt_booking_policy.h`.

### Divisions

**EDIT DIVISIONS** groups each brand's roster into divisions. The divisions are
shared by the third brand's rankings, the roster previews and PPV booking, so
a Superstar only competes for the championships of their division.

Code: `universe_rosters.cpp` (`universe_rosters.h`).

### Championships

- **Assign championships to brands:** each brand has four championship slots
  (world, singles, tag and women's). A belt can be **shared** by up to three
  major brands. Rankings and MY WWE use the same title assignments. A
  registered team can rank for a shared tag title when both partners belong
  to eligible brands.
- **ASSIGN CHAMPION:** pick a new champion (or both tag champions) from the
  brand's roster, or **LEAVE VACANT**.
- **Vacant championships:** a vacant belt is booked as a match between the
  best contenders and keeps its native title presentation. The winner is
  crowned through the native settlement.
- **Future cards:** when a championship changes, future title matches are
  rebooked. Played or started cards are never changed.

Code: `universe_titles.cpp.in`, `universe_titles.h`, `universe_titles_model.h`,
`universe_title_booking_model.h`, `universe_title_roster_policy.h`,
`universe_champion_policy.h`.

### Rankings

- **Third brand rankings:** the Rankings menu gets a third row for the third
  brand, with its assigned championships, logos and champion portraits.
- **EDIT RANKINGS** (X or Delete on a championship's ranking page):
  - **PICK / PLACE** moves a contender to another position;
  - **SWAP MODE** swaps two positions;
  - **START** saves and **B** discards.
- **Protected #1 contender:** a #1 contender set by hand is protected for 28
  days, or until the next PPV of their brand. Future title matches are rebooked
  with them.
- **Earned title shots:** if someone earned their title shot by winning a
  match, the editor warns you before you replace them.
- After that, the ranking moves with the game's own points, within limits so
  it does not change all at once.

Code: `universe_titles.cpp.in`, `universe_rankings.h`,
`universe_native_editor.cpp` (the editor), `universe_match_order_model.h`
(position bonuses).

### Match card tools

On the current card (**SELECT MATCH**):

- **Edit a match (RB / R):** a popup with two modes.
  - **JUST CHANGE THE PARTICIPANTS:** keep the match type and stipulation and
    change who is in it.
  - **CUSTOMIZE FREELY:** opens the native Custom Match screens. The original
    participants are preloaded in the selector, one per team in tag matches,
    and are set READY automatically when the new match has the same number of
    places. In the VS preview, **SAVE** replaces SELECT ARENA and writes the
    edited match back to the card. Back works as before.
- **Reorder the card (Y / T):** move matches up and down, including the main
  event. Position on the card adds a small ranking bonus to the winner.
- **Direct preview:** selecting a match opens its VS preview straight away,
  with the participants' resources read ahead so the preview loads faster.
- **Simulate:** simulate a match from its preview, with its stipulation.

Code: `universe_native_editor.cpp`, `universe_shows.cpp`,
`universe_match_order_model.h`, `universe_result_model.h`,
`universe_native_editor_model.h`.

### Match Stakes

In a match's VS preview, **Y** opens **MATCH STAKES**. It changes what the
match is worth:

| Option | Effect |
|---|---|
| **KEEP CURRENT STAKES** | No change. |
| **NON-TITLE MATCH** | Removes the championship or title shot. |
| **CHAMPIONSHIP \| title** | A title match. The champion must be in it. A vacant belt shows **VACANT CHAMPIONSHIP**. |
| **#1 CONTENDER \| title** | The winner becomes the #1 contender and earns a title shot. |
| **WINNER TAKES ALL \| title + title** | Two champions of different belts, one on one. The winner takes both. |

- It works in one-on-one, triple threat, fatal 4-way, six-person and tag
  (2 vs. 2) matches, on every brand and on PPVs and minor shows.
- Everything is checked again before the match starts. If a stake is no longer
  valid (for example, the champion changed or someone moved brand), the match
  becomes non-title and the change is logged.
- The choice is shown in the preview's banner and on the card, and it is saved
  in `match_stakes.cfg`, tied to the save.

Code: `universe_shows.cpp` (selection, settlement and saving),
`universe_match_stakes.h`, `universe_editor_input.cpp` (popup).

### Play As

When you press **PLAY** in a Universe match preview, a **PLAY AS** screen lets
each local player choose who to control before the match starts:

- **Controller index:** every connected player (1P to 4P) with an icon for
  their device: Xbox controller, PlayStation controller or keyboard. The
  keyboard counts as a player after the controllers.
- **Assignment:** each participant row shows its controller or **CPU**. A
  (or Q) cycles the row's controller. One controller can only control one
  participant.
- **START (or Enter)** starts the match, and needs at least one human player.
  **B (or Esc)** goes back to the preview.
- **CONTROL PARTNERS** (tag matches): also control teammates that have no
  player.

Code: `universe_native_editor.cpp` (`OpenPlayAs`, `HandlePlayAs`,
`UniverseCommitPlayAs`), `universe_editor_input.cpp` (`DrawPlayAs`) and
`test_match.cpp` (applies the controller choice when the match starts).

### Rivalries

- **Rivalry editor:** create, edit and delete rivalries: the two sides, a
  championship, the target event and the story phase.
- **Automatic title rivalries:** when someone becomes #1 contender, a rivalry
  with the champion can start automatically.
- **Weekly booking:** the weekly cards are booked with more variety (tag
  matches and women's matches on the opening slots), while a rivalry keeps its
  slot. The native Royal Rumble winner keeps their WrestleMania challenge and
  main event.

Code: `universe_stories.cpp`, `universe_stories.h`, `universe_story_model.h`.

### PPV booking

- **Exclusive PPVs:** a one-brand PPV only uses that brand's Superstars, with
  an eight-person minimum. Shared PPVs combine the host brands.
- **Title defenses:** each brand's championships are defended on its own PPVs.
  The third brand's champions face their best contender. A vacant belt is
  decided between the two best contenders.
- **Survivor Series:** its 3-on-3 elimination match is enabled through the
  native Match Creator.
- **Road to WrestleMania:** the native Rumble, WrestleMania and story matches
  are preserved.

Code: `universe_ppv.cpp`, `universe_ppv_policy.h`, `universe_ppv_model.h`,
`universe_card_engine.cpp.in`.

### Reset Universe

**RESET UNIVERSE** restarts Universe at Year 1 after two warnings. Both
default to CANCEL. Before anything changes, it:

1. backs up `SaveData.dat` and the whole `.universe` folder to
   `Backups/UniverseReset/<time>`;
2. archives the Universe side files listed in [Saved data](#saved-data);
3. runs the game's own Universe reset.

If the backup or archive fails, nothing is reset and the files are put back.
Created Superstars, mod profiles and other game data are never touched.
Save the game afterwards to keep the reset.

Code: `universe_shows.cpp` (`UniverseResetMode`),
`universe_reset_recovery.h`.

### Spanish

All new menus, popups and button labels are translated into Spanish. The
language follows the launcher's language setting when the game starts.

Code: `universe_locale.cpp`, `universe_locale.h`, `universe_locale_es.inc`.

## Controls

| Where | Controller | Keyboard | Action |
|---|---|---|---|
| Editor screens | D-pad / stick | Arrow keys | Move |
| Editor screens | A | Q / Enter | Select |
| Editor screens | B / Back | Esc | Back |
| Editor screens | X | Delete | Remove |
| Editor screens | START | Enter | Save (roster pickers, names) |
| Editor screens | LB / RB | Page Up / Page Down | Previous / next month or page |
| Match card | RB | R | Edit the match |
| Match card | Y | T | Reorder the card |
| Ranking page | X | Delete | Edit Rankings |
| Match preview | Y | — | Match Stakes |
| Play As | A | Q | Change controller |
| Play As | START | Enter | Start the match |

The footer of each screen shows the buttons for the active device. It uses
the port's button glyphs, so it follows the player's own keybinds.

## Saved data

Universe keeps its own data in `Saves/.universe/`, next to the native save:

| File | Contents |
|---|---|
| `calendar.cfg` | Weekly show days and the calendar history. |
| `minor_shows.cfg` | Minor shows and series. |
| `ppv.cfg`, `ppv_cards.bin` | Custom PPVs and their cards. |
| `appearance.cfg` | Names, logos and arenas of shows and PPVs. |
| `shows.bin` | Larger weekly match cards. |
| `rosters.cfg` | Brands, rosters and divisions. |
| `titles.cfg`, `title_holders.cfg`, `title_vacancy.cfg` | Championship assignments, holders and vacancies. |
| `title_rankings.cfg`, `title_contenders.bin` | Edited rankings and earned title shots. |
| `match_stakes.cfg` | Match Stakes choices and the saved card order. |
| `team_tenure.cfg`, `tag_brand_tenure.cfg`, `alliance_tenure.cfg`, `team_supplements.cfg` | Tag team history. |
| `rivalries` | Rivalries. |

- Files that depend on the save's progress (match stakes, rankings, title
  shots) store a fingerprint of `SaveData.dat`. They are ignored if they do not
  match the loaded save, so loading an older save never brings back newer
  changes.
- Files are written to a temporary file and then renamed, so a crash never
  leaves a half-written file.
- The native save keeps its original layout.

Code: `universe_save_fingerprint.h`, `universe_calendar_storage.h`,
`universe_card_storage.h`, `universe_edit_transaction.h`.

## Settings

In `svr2011.toml`, section `[Universe]`:

| Setting | Default | Effect |
|---|---|---|
| `universe_five_matches` | `true` | Larger calendar and match cards. `false` runs the native Universe. |
| `universe_nxt` | `false` | Experimental: use the installed NXT DLC arena for the Superstars show. |
| `universe_nxt_rotation` | `true` | NXT: prefer the Superstars least booked on the RAW and SmackDown cards. |

## Code map

All files are in `port/src/`.

| File | Responsibility |
|---|---|
| `universe_menu.cpp` | Universe menu: the CUSTOMIZE UNIVERSE row, the SELECT MATCH row, the third brand's ranking row. |
| `universe_native_editor.cpp` | All editor screens: calendar, PPV and show forms, brands, rosters, divisions, championships, rivalries, edit rankings, match edit, match order, simulation, Play As, direct preview, reset. |
| `universe_editor_input.cpp` | Input for the editor and the overlays (Match Stakes, Play As, simulation popups), arena thumbnails and pad icons. |
| `universe_calendar_page.cpp` | The calendar page. |
| `universe_schedule_native.cpp` | Native Schedule screen: minor show tiles, dates and navigation. |
| `universe_appearance.cpp` | Show and PPV names, logos and arenas, including mod art. |
| `universe_shows.cpp` | Weekly card extension, results, Match Stakes, card order, reset and the side files. |
| `universe_ppv.cpp` | PPV booking, exclusive PPVs, title defenses and the Road to WrestleMania. |
| `universe_stories.cpp` | Rivalries and weekly booking variety. |
| `universe_rosters.cpp` | Brands, rosters and divisions. |
| `universe_titles.cpp.in` | Championships, rankings, edit rankings and their screens. |
| `universe_card_engine.cpp.in` | Native booking routines adapted for larger cards. |
| `universe_card_menu.cpp.in` | The larger match card menu. |
| `universe_scene_adapter.cpp.in` | Scene templates for larger cards. |
| `universe_locale.cpp` | Spanish captions. |
| `universe_tournaments.cpp` | Inactive compatibility stubs for tournament hooks. |
| `*_model.h`, `*_policy.h` | Pure logic with no game calls (calendar, PPV, cards, titles, rankings, teams). The offline tests use these. |

## Changes outside the Universe files

These port files connect Universe features to the native menus, the match
setup, the save system and the build:

| File | Change |
|---|---|
| `svr2011_app.cpp` | Installs the editor input and the editor font. |
| `graphics_page.cpp` | Lets the editor and the calendar hold menu input. |
| `menu_hooks.cpp` | Supplies the editor's and the shows' text to the game's string lookup. |
| `online.cpp` | Fills the button help footer while an editor screen is open. |
| `superstar_threads.cpp` | Writes the Universe side files and the rankings before the game saves. |
| `test_match.cpp` | Commits Play As and vacant title matches when a match starts, and uses the show's arena. |
| `title_exhibition.cpp` | Exposes the title exhibition's finish step to Universe. |
| `managers.cpp` | Keeps the booked participant (including mods) when the select screen opens. |
| `mystery_opponent.cpp` | Sets the preloaded participants READY in Customize Freely. |
| `pad_icons.cpp`, `pad_icons.h` | Brand badges and backgrounds on the select screen. |
| `rtwm_streak.cpp` | Calls the select screen's Universe background and badge after the native draw. |
| `title_new.cpp`, `title_mods.cpp`, `title_mods.h` | The championship list for assigned and independent tag belts, and title names. |
| `match_types.cpp` | Survivor Series 3-on-3 elimination. |
| `arena_mods.cpp` | Arena choices for shows and PPVs. |
| `superstar_mods.cpp`, `superstar_mods.h` | PPV candidate checks and Superstar render files for the editor. |
| `menu_touch.cpp`, `menu_touch.h` | Draws a menu element for the new menu rows. |
| `native/textures.cpp`, `native/texture_packs.*` | Menu artwork replacement and icon textures. |
| `universe_mods.cpp`, `universe_mods.h` | Superstar mods in brands and rosters. |
| `svr2011.rc` | Embeds the three Customize Universe card images. |
| `svr2011_config.toml` | New mid-function hooks for the championship list and the Schedule. |
| `CMakeLists.txt` | Universe sources, adapters and version. |

## Build notes

- **Native adapters:** some Universe routines are adapted copies of the
  game's own functions. The repository does not contain any game code: the
  templates (`*.cpp.in`) mark which lines to copy (`@rex-copy`) and check a
  fingerprint of each original function (`@rex-check`).
  `port/tools/generate_universe_adapters.py` fills them in from your local
  ReXGlue output at build time. If ReXGlue generates a function differently,
  the build stops and names the adapter to review.
- **New hooks:** `svr2011_config.toml` adds mid-function hooks, so the game
  code must be generated again before building.
- **Version:** `SVR2011_UNIVERSE_VERSION` in `CMakeLists.txt` is shown in the
  editor's settings card.
- **Tournaments:** `SVR2011_WITHOUT_TOURNAMENTS=1` keeps the tournament code
  out of this release.
- **Logging:** `universe_logging.h`. Public builds log errors and warnings;
  private builds also log booking, menu and match details. The log lines start
  with `Universe`.

## Tests

The offline tests compile the pure logic and check it without starting the
game. From a Visual Studio developer shell with Python:

```powershell
python port/tools/tests/check-match-order.py
python port/tools/tests/check-match-stakes.py
python port/tools/tests/check-direct-match-preview.py
```

`check-direct-match-preview.py` needs the locally generated game code.

## Known limitations

- **Tournaments** (King of the Ring) are in development and are not included.
- **Art:** the Universe beta's embedded NXT logo and HD championship art are
  not part of the port. The game's own art or installed mods are used instead,
  so some logos and portraits can look different.
- **Third brand:** it uses the RAW labels and presentation for championship
  matches, because the game only has RAW and SmackDown versions.
- **Attires:** the direct match preview has no attire picker. To change an
  attire, use **EDIT → CUSTOMIZE FREELY** and the native selection screen.

## Credits and licence

Universe is designed and developed by **BryanCisf**. The original Universe
contributions are covered by the MIT licence in
[`port/src/universe/LICENSE`](../src/universe/LICENSE). The rest of the port
keeps its own licence and notices.
