# Own belts in scenes: the flat strap, and how it was solved (22 Dec 2026)

Solved for 2.3.0 by borrowing a game belt's id: see "Solved" at the end. What comes before it is the search, on branch
`belt-strap` (parked, not merged).

## The bug

A new title's own belt is a band copy of a game belt: its SOBJ entries moved to ids with the hundreds 7-9
(`svrfmt/belt_copy.h`). In an entrance the copy hangs **flat**, as in its bind pose.
- Evan Bourne: the strap goes up through his face.
- Randy Orton: a flat board on his shoulder.
- R-Truth: a flat strap in his hand.

The game's belt in the same scene, on a title with `belt=US` and no copy, is worn round the waist, folded over the
shoulder, or folded in the hand.

## What is known

- **The id decides.** The game's exact 5003 bytes, stored under 5703 (test mod `nt_raw`), hang flat too, and black.
  Nothing in the file causes it.
- **The file.** Compared offline (`beltcmp.cpp`, svrfmt's own code), the copy and the original have:
  - the same 6 PACH parts (0 JBOY, 10 texture bundle, 30, 100 XML mipmap list, 1000, 1010 font), in the same order,
    with the same ids and the same layout;
  - unpacked, the same bytes, except the texture-name strings at the end of part 0.

  A copy made with no renames is unpacked identical. Only our BPE re-encode is bigger.
- **The model name** (the JBOY's own "5003", from part 0's name table) is kept by the copy. title_belts logs
  `5003 x1.20` right after `/SOBJ/5703` loads. Renaming it to 5703 (test mod `nt_named`) is still flat.
- **The scene's object rows.**
  - Rows are `*(obj+12)+40`, 32 bytes each, count u16 at +34; the SOBJ id is at row+4 and the flag at +10.
  - Two writers swap a placeholder for the getter's id:
    - the caller of `sub_82754A18` at 8275D4A8;
    - `sub_827712E0`, through `sub_82754C68(id, 1)`.
  - In an entrance only getter `e` (`sub_82753E40`, pose 0) answers.
- **The loader** `sub_827710C8(scene, obj)`, run once from the state machine `sub_827713D8` (state at scene+20):
  - Each row's id is looked up in the scene's table of loaded objects: scene+40 holds 72 ids (a cache by id), and
    scene+328 the owning row (-1 free).
  - If the id isn't there, the loader takes a free slot (row+16) and queues `{u16 id, u8 slot}` through `sub_8229FCE0`
    and `sub_827ACA10`. It then keys the slot with the id.
  - Two rows with the same id share one slot and one model.

## Ruled out (each run in game)

| Tried | Result |
| --- | --- |
| SOBJ/LIST (64-byte LE records: u16 id + name, for example 5003 "U.S. Title - Folded2"), with the band's rows added through pack.txt | still flat |
| `sub_827BBC48`, the table at 0x82065A38 keyed by id - 5000 | never called in an entrance |
| The row given back its stock id after the load: hook on `sub_827710C8`, the load done with the own id (run `final_own2`) | still flat; the reader doesn't take the row's id after the load |
| `sub_8218FDD0`, the motion key (id, x, y) | never asked with these ids |

The kinds tests `sub_82753AF8` (1000-2999) and `sub_82753B78` (4000-4999) pass 57xx, so they aren't the cause.

Left open:
- the scene+40 cache key, read by some later lookup;
- something keyed during the load itself.

## Pictures and runs

All under `E:\SvR2011 Work\titles1222`:
- `strap_pair_090.png`, `strap_pair_102.png`: Bourne, own copy against the game's belt.
- `pair_orton_shoulder.png`, `pair_bourne_waist.png`, `pair_rtruth_hand.png`: own copy against the game's belt.
- `final_own.png`, `final_off.png` (the same run with the test switch), `final_stock.png`, `final_own2.png`: the
  triple-threat contact sheets.
- `sheet_strapR.png` (`nt_raw`), `sheet_strapN.png` (`nt_named`).

The runs are in `runs\svrtest\*_strapA2`, `*_strapC`, `*_strapR`, `*_strapN` and `*_final_*`.

## On this branch

- `svr2011::BeltStockId` (title_new.h): the getters' own->stock pairs first. Otherwise hundreds 7-9 back to 0, and
  only when the result is a game belt id; no id of evtobj.pac or its LIST changes.
- title_belts' `IsBeltName` and `IsWaistBelt` use it.
- The loader hook, which doesn't help.
- Test aids:
  - `SVR2011_TEST_BELT_LOG=1` logs the getters, the rows given back and the motion lookups;
  - `SVR2011_TEST_BELT_MAP_OFF=1` turns the hook off.

## A next idea (Main, 22 Dec)

Borrow a game belt's id that nobody in the match has, and serve `/SOBJ/<that id>` from the mod's belt during that
match. That is the same route as a title mod that replaces a game belt's look, which looks right.

## Solved: the borrowed id (2.3.0)

Each own belt borrows, for one match, the ids of a game title nobody in that match holds or fights for. The scene
then sees a real game id, and the own copy's bytes are read under it. `docs/TITLE_MODS.md` "Its own belt in a match"
has the details.

The earlier "still flat" reading of run `*_b_a` (Orton) was wrong. Orton carries the US belt that way with the game's
own belt too: getter a, 2003. The case that is really broken is Bourne's (getter e, 5003). Once he entered, his
borrowed belt sat round his waist. It wasn't the merge either: the overlay's evtobj.pac has every stock entry byte for
byte.

What these runs proved (runs `runs\svrtest\*_b_*`, sheets `borrow_*.png` in the kit):

| Run | Result |
| --- | --- |
| `b1` Bourne, US lender | his own belt worn round the waist |
| `b2` R-Truth | his own belt worn round the waist |
| `bc` two own belts at once (US + IC lenders) | both right; a US copy on IC's ids fits the pose |
| `bb3` against the real US champion | IC lent; Miz keeps the stock US belt |
| `h1`/`h2` lend a held title (test aid) | Miz entering first or second gets the stock belt in his first scene |
| `w` a WHC copy | borrows US's ids |

The copier's case-insensitive renames came after `w`. Before them, a WHC copy's plate and US copies' relief picked up
other textures.
