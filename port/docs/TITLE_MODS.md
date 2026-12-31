# Title mods

A title mod replaces one of the game's championships: its name, its belt's textures and its picture
in the menus. It changes no ids, so saves, Universe holders and online play are untouched (title
mods are cosmetic: they don't count as mods for online matches).

## New titles (2.3.0)

From 2.3.0 (the mod says `needs=2.3.0`; an older game's launcher says so). Test aid `SVR2011_TEST_NEW_TITLES_OFF=1`: the
game leaves `new=1` mods out, as before 2.3.0 (one log line each).

A mod with `new=1` adds a title beyond the game's own instead of replacing one: `type=title`, `new=1`,
`name=`, `champion=`, `belt=<key>` (the game's belt model the holder carries: default IC, a tag title WWE_TAG), `short=` (the entrance's banner, where the game adds "CHAMPION" after it; without it the
holder's form less that word) and `kind=tag` for a tag title. Up to 32.

**Works so far:** Championship Scramble's title list and a match on the title; the holder's banner in an entrance;
holders kept beside the save.

**Its own belt in a match: a borrowed id (2.3.0).** An own belt is a copy of a belt under new SOBJ ids (`belt_band=` /
`belt_ids=`, below), but the game's scenes treat a belt by its id: under its own ids a copy hangs flat
(`docs/OWN_BELT_STRAP.md`). So during a match it borrows a game title's ids (`title_new.cpp`, `BeltLend*`):
- The lender is a title nobody in the match holds or fights for. The match setup's slots hold id x 100 + attire, plus
  the title at stake, and the holders come from the title table. The belt the copy was made from goes first. The World
  Heavyweight belt (5009 is the entrances' placeholder) and WCW are never lenders. Two own belts in one match borrow
  from two titles.
- Every belt getter answers the lender's id for the own title. `sub_826B87B0` reads `/SOBJ/<lender id>` as the own
  copy's entry.
- The loans are chosen at the match's first own-title getter call: `sub_823EEB98` arms it, the menus end it. They are
  never online, and the table is published whole.
- If a lender's real title is asked for during a loan (a run-in or a manager), its aliases end at once when the own
  title isn't in the scene now loading, else when the next scene loads. From then on the own title shows the game's
  belt.
- No free lender (a match with very many champions): the game's belt for that match, logged.

Test aids: `SVR2011_TEST_BELT_LOG=1` logs the getters, the lenders and the holders; `SVR2011_TEST_BELT_LEND_HELD=1`
lends a title held in the match; `SVR2011_TEST_BELT_MAP_OFF=1` answers the copy's own id, as before.

The copier (`svrfmt/belt_copy.h`, also used by `svrmod belt-copy` and by `title_port --new --belt-from`) renames
every texture without regard to case, as a whole name, in every part. `tools/dev/test_belt_copy.cpp` checks it over
every title belt of 2011, 2008, 2009 and 2010.

**Online:** new titles aren't offered: `sub_8244C9B0`'s hook leaves them off the list while `P2POnlineMode()`. A new title's
index is its place in this game's folders, so two games can't agree on one, and the other may not have the mod.

**Announcer and match screens:** a Universe match on a new title plays as a plain match for everything that reads the setup's
person title (`sub_828BA010`, +468: 255, as nothing stakes it): no title lines, no title intro, no "new champion" moment. The
title changes hands after the match.

**Not yet:** other screens' lists (title select), a belt or art of its own (the holder carries a stock belt model; screens show the
`belt=` title's picture or none), a tag title's own two-face rankings row and page layout, a Mod Maker page.

**Its picture (2.3.0, in progress):** `picture.dds` in the mod's folder (or `picture=<file>`), a whole 256 x 256 DXT5 DDS
as a superstar's small render, the
whole picture stretched to it; `picture_aspect=<w>:<h>` its real shape (none: 1:1). A screen draws it in the largest
rect of that shape inside its art box (Scramble: its right 85%, clear of the heading; against the right edge,
centred top to bottom) (the art widget's place and size while our picture is on it, put back
after), so it keeps its shape. A wide belt picture on a see-through background looks best (the DDS keeps the PNG's
alpha: DXT5). At start the port packs the pictures into `Mods\SuperstarOverlay\titlepics.pac`
(group `TTLA`, entry `<n>` for new title n, BPE-packed as the game's renders) and mounts it with the superstar overlay.
A screen asks the game's render manager (one a screen: `*(*0x82EDE620 + 128)`, +20 slots, +24 the slots of 56 B,
key `{id, 2, 10, 0, 0, 0}`, `sub_8273A900` asks, `sub_82739808` gives the handle or the default at +40) for render
id 10001 + n; the manager asks the files for `SSFC/<id>` and the vfs hook answers `TTLA/<n>` (`TitleArtAlias`).
Superstar renders are 4-digit names (attire * 1000 + id), so 5 digits are never theirs. The handle goes on the art
widget through a picture object of our own (+220: it wins over the screen's index +0x4C, seen 22 Dec).
- Championship Scramble: the cursor's row, a new title with a picture, shows it once the slot has it (the last
  slot the screen leaves empty at open); every other new-title row is hidden with its own +220 - never another title's
  art, never a picture left from before. No picture, a picture that isn't a whole 256 x 256 DXT5, or no free slot:
  no art.
- Test aids: `SVR2011_TEST_TITLE_ART=<id>` (Scramble's first art widget gets that render from slot 2; logs the
  widgets, the manager's slots, the rankings' art and the Universe match screen's list), `SVR2011_TEST_TITLE_ART_ASK2=<id>`
  (a second id into slot 1, with `SVR2011_TEST_VFS_LOG` the name asked), `SVR2011_TEST_TITLE_ART_DUMP=<folder>` (each
  screen's layout once, a second after it opens - up to 24 - to find title select's picture). Scramble is PLAY > FATAL-4-WAY > CHAMPIONSHIP SCRAMBLE.

## Title matches outside Universe (`src/title_exhibition.cpp`)

The select screen has them already. State 9 asks "TITLE MATCH?" (A plain, X title), state 10 is the row of the titles the picked
superstar holds (LEFT / RIGHT, from the slot's list at record +124 / +128; the rule's +85..+98 flags decide what is on it), and A stakes it (record
+36, +40). Two things kept it from showing: `sub_8245DD48` said yes only for titles outside Universe's seven, and after the attire menu the game
goes on to state 13 without asking. The hooks change both: not online, not in Championship Scramble (rule 38), not on Universe's own cards.

The stake reaches the person's byte (+468), `sub_828BAF58`'s lists and `sub_8243D680` at the end of the match, which writes the holder; the
game's autosave then saves it. The win banner says "Title Successfully Retained" or "New Champion Crowned". The holder table is the one Universe reads,
so an exhibition win changes the Universe champion, whichever brand the new one is on.

A tag title: row 10 takes A only when the stake is legal (`sub_82732D68` is one input); holders picked after others were refused in tests, and B goes back to the question.

Test aids: `SVR2011_TEST_EXH_TRACE` (select states, the end of the match), `SVR2011_TEST_EXH_HOLDER=<title>,<id>[,<id>][;...]`. `SVR2011_TEST_LOSE`'s person loses to person 0,
so the holder must not be person 0 to see a change; read the end-of-match line for who won.


Holder writes: `sub_825B7EB0` (a finished Universe card), `sub_825B1488` (titles outside Universe's list, after a
simulated match), `sub_8243D680` (end of match, from the setup's people) and `sub_8257B268` (a superstar removed).

A played Universe match on a new title changes hands in `sub_825B2710`'s hook (the match is recorded): it calls
`sub_825B7EB0` on the card. The game's other route doesn't serve: `sub_825B3A40` stakes the holder's title in the setup's
slot (+36, +40), only under 14, and it only takes when the holder is in the match; the select screen (`sub_82463FD0`,
`sub_82737150` -> `sub_82734070`) clears the slot's +36; so `sub_828BAF58`'s lists (setup + 0xFD98 + 2872 / 2932, from the
person's byte at +468) were empty at the end of the match in every run, and `sub_8243D680` wrote nothing. Whether a stock
title takes that route in a real Universe match wasn't settled: the one stock run never staked its title.

- The game's table is at 0x82EDEB50, 14 rows x 16 B, all 14 in use: holder a, holder b, +8 a group, +12 kind (2 = tag),
  +13 display order. Names: `sub_82588698(title, kind)`, kind 0 the name, 1 the short name.
- A new title's index is 32 + its place in folder order, for that run only: nothing stores the index. (Not 14 up: Universe's lists use 14 for "no title".)
- Holders are in `Saves	itles.txt`, one row per mod folder: holder a, holder b, each an id, `m:<mod folder>` or `-`.
  The file is written once the save file has changed (the game builds its save before it asks, so a save turned down
  at its prompt doesn't count). The save itself is never changed, so removing the mod takes only its holders. The row
  stays while the mod is off or gone, and the title comes back with its holders if the mod returns.
- Hooks: `src/title_new.cpp`, the title module's functions in 828BD488-828BDEF8 plus 828C22E0 and 8243B0A8, the name
  above, the list below. Each is the game's own with no new title installed.
- Championship Scramble's list (`sub_8244C9B0`): 11 rows on screen, the game's own 11 first. With new titles the rows
  scroll in the list's on-move function (`sub_8244CF50`). The art of a row is a widget (`sub_82452A48`: row -> widget
  1342-1352); its picture is the widget's +0x4C, an index in the screen's own table of the images it uses (+0x50 the name),
  so a scrolled row's widget gets its title's picture, and a new title has its `belt=` title's. Art of its own would need
  entries in that table and a texture built from the mod's picture: not done.
- `sub_82732D68` (select screen: is this pick allowed) marks titles in a 14-entry stack list. With a new title in the
  picks the same rules run in the hook, so nothing writes past the list. Written from the game's code; no run has
  confirmed that path was taken.
- Universe's per-title store (`sub_825B6BE0`, P+20776) is 8 rows of 4 B, only for the titles in the list at 0x8206D6BC
  (`sub_828BDA98`). It returns a pointer, so a new title can have its row in a side buffer.
- Universe (in progress). `brand=raw|smackdown|both` puts a new title in Universe, `like=<key>` picks its rank class
  (`sub_825B74D0`: 0 world, 1 tag, 2 midcard, 3 women, 4 none). Universe's titles are 0, 1, 4, 5, 7, 11, 12. Its loops over
  titles run on past 13 to the new ones (`NewTitleLoop_*` in `svr2011_config.toml`). A title's Universe row is in a side
  buffer, not yet saved. The rankings screens (`sub_8249B208`) show 4 fixed rows per brand, the third with two faces for
  the tag title, so the last row carries the brand's new titles: moving past it shows the next one (`sub_8249B600`), and
  picking it opens that title's page (`sub_8249CAC8`, from +2944). A tag title is on that row too, both names on the line
  and one face (its own row of two faces, the third, isn't used). A tag title starts with the game's two-person team (`sub_828C02C0`,
  70 x 270 B) of the brand with the most points, and is defended on a four-person card with both holders on one side. No art: the row hides it;
  the title's page still shows the row's stock belt.
- Universe's cards (save + 0x364B4 + 14942, 66 x 88 B: +1 the title, +2 people, +4 bit 0 a title match). A card on a new
  title is saved as a plain match, with a `#card` row in `Saves\titles.txt`; it comes back on a load if the mod is there,
  and stays a plain match if not. A Universe title with no holder gets one the first time Universe is asked: of the
  brand, in the roster, holding nothing, the best in its rank class (`sub_825ADE20`), lowest id on a tie. Contenders are saved in the row.
- AI bookings: cards come from scripts with fixed titles (`sub_825C6BD8`), with no list to add to, and `sub_825C7480` only
  serves a special case from `sub_825B5700`. So `sub_825B3738`'s hook, once its job has copied a show's cards (it runs on
  opening Universe too), makes a plain one on one to play with a new title's holder in it a defence, one time in two,
  kept the same for a card between loads. A holder not booked that show doesn't defend.
- A superstar mod holding a title, the mod gone: the title has no holder, and a new one is picked on opening Universe.
- Universe's match screen shows a title match's picture from a stack list by title; a new title has its `belt=` title's.
- `sub_825C1EA0` lists holders in a 96 B heap block: it grows by 4 B a new title (`NewTitleList_825C1EF8`). `sub_824AC5B8` reads a
  string table by title: a new title goes through as its `belt=` title, with its own name swapped in (`NewTitleSay_*`, not reached in a test).
- Test aids: `SVR2011_TEST_NEW_TITLES` (the table in the log; =<id> gives the first new title that holder, in memory),
  `SVR2011_TEST_NEW_TITLE_CARD` (every two-person card a title match: =1 the first new title, =s<n> stock title n),
  `SVR2011_TEST_NEW_TITLE_HOLDER=<id>[,<title>]` (after a load, that superstar holds it).
  `SVR2011_TEST_NEW_TITLE_BOOK` (every chance is a defence; the show's cards in the log). `SVR2011_TEST_LOSE` doesn't
  decide the winner reliably: read the result on the "after the match" line.

## The mod

`Mods\Titles\<folder>\`:

- `manifest.txt`:
  - `type=title`
  - `title=<key>`: one of `IC`, `US`, `WWE`, `WHC`, `WWE_TAG`, `WORLD_TAG`, `ECW`, `DIVAS`, `WOMENS`,
    `HARDCORE`, `CRUISER`, `MILLION`, `WCW` (WCW has no belt textures in the tables: name and picture only)
  - `name=<the new name>` (optional: without it the game's name stays)
  - `champion=<the holder's title>` (optional: "WWE Champion" for "WWE Championship"; without it the name
    less its "ship", or the name and "Champion") - the Universe rankings' "INTERCONTINENTAL CHAMPION"
  - `short=`, `author=`, `version=` as other mods
- `textures\`: pictures named as in texture packs, `<anything>_<hash16>.dds` or `.png`, any size. The
  game shows each in place of the stock texture with that hash:
  - the belt's textures (`evtobj` and `bgEtc` `k20xx_*`): entrances, celebrations, cut scenes and the
    belt picked up in a match. Hashes: `tools/data/belt_weapon_textures.json`.
  - the title's menu picture, `belt_<title>` in `menuHD.pac` and `menuSD.pac` (title select,
    championship screens). Hashes: `tools/data/title_pictures.json`.
- `pack.txt` (optional): `pacentry evt\evtobj.pac SOBJ <id> <file>` lines replace whole belt models
  (move packs' pac overlay, `src/move_packs.cpp`). Not made by the tools yet.

Off with the launcher's switch (a `disabled` file in the folder) or Start Without Mods. Two mods on
one title: the first by folder name wins, the other is left out (the game log says so).

## Making one

```
py tools/title_port.py titles
py tools/title_port.py make --title IC --out <dir> --name "SvR PC Championship" --picture <png>
    --set 2002_01=<png> --set 2002_02=<png> ... --svrmod
```

A new title (behind the gate): `py tools/title_port.py make --new --name "SvR PC Championship" --out <dir> --belt US --like US
--brand raw --svrmod`.

`titles` lists each title's belt textures and menu pictures (names, sizes). `make` writes the mod
folder and, with `--svrmod`, the file to install (launcher Mods tab, or copy the folder into
`Mods\Titles`).

### A belt from another game (suggestion 5ee174)

SvR 2008, 2009 and 2010 keep their belts as 2011 does: SOBJ entries with the same ids (2004, 2014, 2024, 3004 ...
for the WWE title; `data/belt_weapon_textures.json` lists each title's) in `pac/evt/_EvtObj.pac`. Each is a model
(part 0), its textures (0xA) and its attach text (0x64). Most of 2011's own entries add a second texture set and bend
data (0x1E, 0x3E8, 0x3F2), but some of its belts (Hardcore 2015 / 2025, 2309, 2310, 2513) are the three old parts byte
for byte, so an old entry loads as it is.

```
py tools/title_port.py belts --game svr2010 --src <2010 disc> --game11 <2011 game folder>
py tools/title_port.py make --title WWE --name "WWE Championship" --belt-from svr2010 --belt-src <2010 disc> --out <dir>
```

`belts` lists the source game's title belts and whether each differs from 2011's (by its model). `--belt-from` copies
that game's entries for the title into `belt/<id>.bin` with `pacentry evt\evtobj.pac SOBJ <id> belt/<id>.bin` lines in
`pack.txt` (the move packs add them; `Mods\Titles` is a move-pack root) and notes `belt_from=` in the manifest. The
Mod Maker's Championship titles page has it as "Belt model", using the disc set on My game discs. WWE '12 / '13 belts
(another model format) come later.

A new title can have its own belt (2.2.7, behind the new-titles gate): `make --new ... --belt-from <game> --belt-src <disc> --belt-title <KEY>` copies that belt's entries under new SOBJ ids in a free band (hundreds 7-9 of each thousand - not 6: the game's placeholder ids reach 2605-2607; the band from the mod id), with `belt_band=` and `belt_ids=` (every new id) in the manifest. The game asks for a belt through four getters, picked by the placeholder id a scene carries (sub_82754A18: 827540D8, 82753F10, 82753C78, 82753E40 - the 5000s, which an entrance asks for). For a new title (`title_new.cpp`, `BeltGetter`) each asks for its `belt=` title's entry and gives the band's copy of it when the port has one, else that title's own: 2010's IC belt has no 5000s entry, so an entrance shows 2011's IC belt. Two new titles on one band: the later keeps its `belt=` title's belt. `SVR2011_TEST_BELT_LOG=1` logs each getter's (title, pose) -> id.

### A belt of your own shape (2.3.0)

The Championship titles page's "The belt's shape" writes the belt out for Blender: one FBX for each of its 7-9 models
(bones and weights in it) and the textures as PNG. Importing the folder puts the changed models in the mod: `belt/<id>.bin`
with `pack.txt` lines for one of the game's titles, the belt's band for a new one. Code: `svrfmt/belt_fbx.cpp`,
`modmaker/belt_model.cpp`.

- A changed stretched belt (the 2000s) is carried to the shapes whose own FBX wasn't changed: the shapes share their
  texture layout, so each of its points is found on them by its place in the picture, its part and its neighbours. A
  shape where too little is found keeps the game's model, with a note. **The Hardcore belt's folded shape** finds only
  56 of 100 points: gaps can show in it, so change that shape's own FBX. A part away from the game's surface (an enlarged
  plate, a new part) goes there with its whole surroundings.
- Points without weights get those of the game's belt there. A new part takes the shader of the part it is joined to or
  named after, and can have a PNG of its own (up to 256 x 256).
- No entry gets more than 64 KB bigger than the game's biggest of its kind, unpacked (2004: 1,194,814 bytes; in entrances
  5004: 1,366,130) and as stored (2005: 681,984; 5005: 837,120). The 64 KB: a model written here packs a fifth worse than
  the game's. Not seen in the game yet at that size.
- The belt picked up in a match is another model (`bgEtc.pac` STG/WPON pack 14, one child for each of the 14 titles by its
  index, a small folded copy). The mod gets one made from its folded shape, `belt/pickup.bin`; the game side is
  `src/weapon_mods.cpp` PickupForLoad (branch belt-pickup, off until it has been seen).
- `svrmod belt-export | belt-import | belt-test <evtobj.pac> <ids> ...` do the same without the page; in a
  `--title-test` file `belt_export=<folder>` and `belt_import=<folder>`.

## How the game does it

- Name: `src/title_mods.cpp`. Each title has a fixed list of string ids, found by text in the English
  `string.pac`; the ids are the same in every language.
  - A string that is the name alone gets the mod's name, in capitals where the game wrote it so.
  - A phrase with the name in it ("INTERCONTINENTAL CHAMPIONSHIP OPPORTUNITY") gets the title's name
    in the language in use swapped for the mod's.
  - The string lookup (`sub_82153EF8`, `menu_hooks.cpp`) asks `TitleModString` first.
- Textures: `native/texture_packs.cpp` indexes the enabled title mods' `textures\` ahead of the
  launcher's texture packs.
- Belt models: `Mods\Titles` is one of move packs' roots (`pack.txt` pacentry lines).

Test aid: `tools/dev/svrtest.ps1` places `type=title` mods in `Mods\Titles` (`--mods <folder>`).
