# Entrances: how 2011 picks one, per-attire entrances, entrance outfits

Research for checklist D5 (entrance per attire, entrance outfits). Game side:
`src/superstar_mods.cpp` (manifest `attire<N>_entrance=`, hooks below). Converters for other
games' entrances: `tools/entrance_port.py`, docs/OTHER_GAMES_ENTRANCES.md.

Tags: [C] confirmed in code or data or in game, [L] likely, [G] guess.

## 1. The profile's entrance block [C]

E = profile + 0x1C0 (284 bytes). The pac (`ch/chEtc.pac` CHAR/PRO) stores the u16 values
little-endian; guest memory is big-endian (`superstar_mods.cpp` writes the high byte first).
The entrance manager keeps a copy per match slot: S = E + 4 at `mgr + 36 + idx * 280`
(manager `sub_8274FD18()`, copied by `sub_82755FB8`).

| E | S | meaning |
|---|---|---|
| 0x04-0x0D | 0-9 | default copy of music, movie, entrance, champion, multi-title |
| 0x10 | 12 | music (254 = USER PLAYLIST, name at 0xCC); getter `sub_82756468` |
| 0x12 | 14 | movie (700-899 = USER MOVIES); getter `sub_82756648` |
| 0x14 | 16 | **entrance number**; getter `sub_82756538(mgr, idx, part 0)` |
| 0x16 | 18 | **champion entrance**; getter `sub_82756718` |
| 0x18 | 20 | **multi-title entrance**; getter `sub_82756768` |
| 0x1C + p*34 | 24 + p*34 | created-entrance part p (0-4), its number at +14 |
| 0xC7 | 195 | 0 = the single number at 0x14; else a created entrance (per-part numbers) |
| 0xC8 / 0xC9 | 196 / 197 | flags of the normal / champion version (stage effects) [L] |
| 0xCC | 200 | USER PLAYLIST name (UTF-16BE) |

A created part (34 bytes, big-endian u16s in memory; seen in a save's ADVANCED CREATION entrance,
Alicia Fox 297, 2026-10-20): +8 a value of the CAE list category 14 (values 100+, one per
superstar - 157 = ALICIA FOX) [L: the scene's lighting or camera set], +10 the pyro (category 12,
5000 = NONE, 5042 "STAGE BROTHERS OF DESTRUCTION"...), +14 the motion (10000 + 1000p + entrance
number: categories 15 / 7 / 8 / 9 / 10), +16..+22, +26, +28, +32 = 9999 (the default), the rest 0.
The CAE lists themselves: `pac\DLC.pac` ENEX/LSD, per category u16 count then 6-byte rows {value,
string id, unlock} (docs/CAE_MOD_MOTIONS.md).

**`cae=<file>`** (superstar mods): a whole 284-byte block as the game holds it (big-endian, e.g. a
save's created entrance); its +0x1C..+0xC9 (the five parts and the created-entrance flags) is
copied into the mod's profile while the slot's parts are its base's or ones the port set before
(`.applied` `cae=<hash>`), so a player's own CREATE AN ENTRANCE edit stays. Test aid:
`SVR2011_TEST_DUMP_ENTRANCES=<file>` writes every profile's block (`id hex`) once the profiles
are set up. Played 2026-10-20: Rock Chain with Alicia Fox's created entrance walked out with it.

Examples: Cena 139 / 602 John_Cena_Champ / 602; Kane 107 / 600 / 610; Batista, Rey (123),
Undertaker (103): own / own / 610 "General Champ A Normal"; divas multi-title 614.

## 2. How a match picks the number [C]

`sub_8275ED10` walks the entrance queue (68-byte entries at `*(0x82E3DDFC) + 5872 + k*68`):
a single wrestler -> `sub_8275EB48`, a team -> `sub_8275E3D8` (team record +26), others
`sub_8275E330`. For each of the 5 parts: `n = sub_82756538(mgr, idx, p)`, then
`n = sub_8275E480(this, n, title1, title2, idx)`, which

- turns Undertaker 103 into 410 ("with Druid") on some arenas;
- with one title takes the champion number (if not 0), with two the multi-title one;
- on slope-ramp arenas 518 -> 519, 729 -> 730;
- **Rey Mysterio's "Evil" attire:** `sub_82758718(mgr, idx, 123, 1)` (his id, attire 1, still
  his stock entrance) -> **512** (a plain walk-out). This is the only attire-dependent entrance
  in the game, and it is code, not data; Swagger's (267) attire 1 changes only music (1010)
  and movie;
- returns its input when no `/EVP?/n` script exists (so a missing number = no entrance), and a
  changed number in 1-699 resets 0xC7 (a champion entrance drops a created entrance).

Match slot record: 52 bytes at `*(0x82E3DDFC) + 132 + idx * 52`; +16 the costume key
`id * 100 + attire * 10 + kind`; +45 / +47 the title bytes (255 = none).

## 3. `attire<N>_entrance=<number>` (superstar mods) [C]

Hooks on the three getters (`sub_82756538` part 0, `sub_82756718`, `sub_82756768`): when the
slot's costume key is a mod with an entrance for that attire (mod attire N = attire digit N-1),
all three return it, so the attire walks out with it with or without a title. Not when the
wrestler has a created entrance (S+195) or a team entrance (`sub_82756260(mgr, idx)`).
`entrance=` still sets all three of 0x14/0x16/0x18 (else a mod holding a title would play its
base's champion entrance).

Checked in game: Sabu with `attire1_entrance=139` walked out with John Cena's entrance (his
props, salute, ring pose), the match followed; log `superstar mods: Sabu attire 1: entrance 139`.

## 4. Entrance outfits [C]

Model pac entries are named `%06d%02d`: id, attire * 10 + kind. Kind 2 = the match model,
**kind 4 = the entrance model**. `sub_828C3AC8` picks the entrance model per member: kind 4 if
that file exists for the attire, kind 1 for Created Superstars (ids < 50) [L], else - played in game
2026-10-13, a Cena mod in attire 2 - **attire 1's kind 4** (`..04`) when it exists, not the attire's
kind 2: with no `..14` Cena entered attire 2 in attire 1's cap and shirt, with an added `..14` (a copy
of his attire-2 model) without the cap [C]. So an added kind-4 entry for another attire is worn, and
leaving an attire's gear out needs an explicit kind 4 of its own (e.g. a copy of its kind 2);
`sub_82750BD8` builds the entrance character from that key. Stock kind-4 entries: 00010304
Undertaker, 00013104 Punk, 00013904 Cena, 00014504 HBK, 00017504 Morrison (coats, hats).
No event that toggles costume parts was found: the outfit stays for the whole entrance and the
match model replaces it at the cut [L].

For mods: `RenameModel` keeps the kind digit and `AttireMask` counts only kind 2, so **a kind-4
EMD entry in a mod's ch.pac (or attireN.pac) already works as that attire's entrance outfit**.
A mod built from Undertaker / Punk / Cena / HBK / Morrison's pac inherits that superstar's
entrance coat unless the entry is dropped (a Mod Maker check).

Ported models (`w13_char.entrance_split`, report 08b661): a WWE '12-2K17 match model (kind 2) with an extra model at
PACH child 0x1d - worn for the entrance only: WWE '13 Val Venis's towel, ch356's necklace, 2K14 Hogan's T-shirt in his
04 - and no kind 4 of its own becomes kind 2 without it + kind 4 with it; when that kind 4 is attire 1's, the other
attires without one get a copy of their kind 2 as kind 4 (else they would enter in attire 1's). Checked in game: Val
Venis walks out in the towel, the match model has none.

Per-(id, attire) prop and belt attach offsets come from a text table read by `sub_82761C88`.

## 5. A player's own entrance per attire (CREATE AN ENTRANCE) [C, hidden runs on PC]

Any superstar (stock, DLC, mod, Created) can have its own entrance per attire, made in the game.

**Where the match takes it.** `sub_82755FB8(mgr)` copies each match slot's 280-byte block (the
character's profile `+452` = E+4: music, movie, entrance, title entrances, the created parts and
flag, the playlist name) into S. It runs 3 times a match load, with the slots' costume keys already
set; empty slots hold key 51200 (kind 0). After it (superstar_mods.cpp):
1. `ModAttireMedia`: a mod's `attire<N>_music=` (a game theme 1-253) and `attire<N>_titantron=` (a
   game titantron, the movie number) go into S+12 / S+14. Online too: both games have them.
2. `AttireEntrances`: a slot whose superstar has the player's own block for the attire it wears gets
   it whole (and the number getters of section 3 leave that slot alone). Not online (lockstep /
   the online menus): the other game has no copy.
Both write whole values from their sources, so the 3 copies give the same result.

**Where the blocks live.** `<saves>\.entrances\attires.bin`: "SVRATTE1", then records {u8 length,
who ("id:297", "mod:<folder>" - a mod's id moves - or "caw:<slot>:<name>", a Created Superstar: one
made in the slot later, or a new name, starts without them), u8 attire 1-4, 280 bytes}. The save itself is
never changed.

**The editor.** CREATE AN ENTRANCE's select is its own screen (no attire step; its states don't go
through `sub_82463090`), and its EASY / ADVANCED popup is `sub_8245E6B8(screen)`. The popup's labels
are a prebuilt layout (no string ids asked while it is up). The select layout (screen `+0x114`,
groups at layout `+12`: 12-byte entries {count, sprite array}) holds the popup as group 26 (7 sprites)
and the game's own 3-row popup as group 27 (10). While the popup is up, the set record drawing group
26 draws a copy of ours: its 7 sprites in their index order on group 27's geometry, plus group 27's
third bar, highlight (hidden) and text, "< ATTIRE n >" (`CaeAttireSprites`); the game's array goes
back when it closes. LEFT / RIGHT (read where the game reads player 1's pad: cae_attire.cpp) go through
the superstar's own attires (`OwnAttires`, a mod's, attire mods'; a Created Superstar's: the 4 bytes at
his save record +0x54C, one per attire - as the .cas's in 56 of 56 saved ones). A takes EASY or ADVANCED with it.
At the editor's load (`sub_82755FB8`, slot 0 the only superstar) the slot wears that attire, so S
already holds the attire's own block and the preview wears its model.

**The save.** EASY CREATION's SAVE does not build through `sub_828714E8` (ADVANCED's finish step).
So the superstar's profile entrance block is kept when the editor opens on attire 2-4, and a change
to it, seen once a pad read and at the save writer (`sub_827235D8`, before the image is built), is the
save: the edit goes to attires.bin, the profile gets its block back. Attire 1 is the profile's own,
as before.

**Proof (hidden runs, 23 Nov):** Batista: popup "< ATTIRE 2 >" in frame shots; the editor in attire
2; MOVIE changed and saved, attires.bin holds it, SaveData.dat rewritten with Batista's own block
unchanged (saveblock.py); a match in attire 2 played that block ("entrance music: slot 0 starts
music 160", the movie changed). Test aids: `SVR2011_TEST_ATTIRE_ENTRANCE=<id>:<attire>:<entrance>
[:<music>[:<movie>]]` (`:0`: only the attire), `SVR2011_TEST_ATTIRE_LOG`, `SVR2011_TEST_CAE_SPRITES=<file>`
(the popup's layouts and groups), `SVR2011_TEST_STRING_LOG=popup`.

Created Superstars (report 1f610c): ids 0-49 are the save slots; their profile is in their own record
(save + 0x13F9C + id * 1724, +260), not in the roster's - `ProfileEntrance`. Deleted (his slot
empty in the save being written: `ForgetDeletedCaws`), his blocks go. In the editor his slot's key ends in 0
(a match: 2), so `SuperstarKey` takes both, the 0 only for a filled save slot. Proven in hidden PC runs (15 Dec): the
ATTIRE row, the save (attire 1's block byte for byte the same), matches in attire 1 and 2, an edit, a delete and a
same-named one in the slot. Not run: ADVANCED CREATION's save for him, a phone.

Not done: a "same as attire 1" choice (delete a record), sending the blocks in an online match's set-up,
a run on Android.

## 6. Open

- Per-attire champion entrances for mods (`attire<N>_champion=`) - not added; a player's own block
  (section 5) carries its champion and multi-title numbers already.
- A per-attire number whose script is not installed gives no entrance (the game's fallback);
  the Mod Maker should only offer installed numbers (`entrance_port.py free-numbers` lists the
  used ones).
- A number only another installed mod brings plays on the author's PC and nowhere else (report 4b2c9d).
  The Mod Maker's Superstar page warns, naming that mod and its author, and "Put it in this mod" copies
  that one entrance in (`TakeEntrance`: EVPx / EVTx N, parts 10000 + 1000k + N, pyro PCE6 / LPE6 0NNN).
  A `victory=` scene gets the same (EVPA / EVTA N), and moves only another mod's pack brings a warning without
  the button ("share both"). Not checked: the launcher's Discovery upload.
