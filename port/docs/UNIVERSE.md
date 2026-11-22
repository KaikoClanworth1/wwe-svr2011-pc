# WWE Universe: map of the game's code and save data

A working map of Universe mode in the Xbox 360 game as the port runs it: where its data sits in the save, how
the calendar and the cards work, and which functions do what. It is for people fixing Universe reports or adding
Universe features to the port.

Each fact carries one of three marks:

- **[code]** read from the recompiled game code (static reading, not yet watched in a running game)
- **[seen]** watched in a running game or in a save file (from earlier port work)
- **[guess]** a reasoned reading that still needs a test

Version 1 is a static pass. The open list at the end says what is not known yet.

## 1. Where things are

| What | Where |
| --- | --- |
| Save image in memory | `0x82E407C0`, `0x812C0` bytes; pointer at `0x82E407B4` |
| Universe block `P` | save + `0x364B4`, `0x5CA0` (23,712) bytes; getter `sub_8257A490` |
| Teams and stables | save + `0xF5C8`, 70 x 270 bytes; getter `sub_8257B758` |
| Title holders | save + `0x7CD70`, 14 titles x 2 u16 ids (`0x200` = none) |
| Welcome screen flag | save + `0x7DBAF` (file `0x7DBC7`), 1 = show |
| Brand of a superstar | roster record + 17: 0 RAW, 1 SmackDown, 4 legends, 6 free agent / unused id |
| Universe code | about `0x825A4000`-`0x825CF000` (815 functions); core `0x825AA000`-`0x825CB000` |
| Universe menus | about `0x82493000`-`0x824A7000` |
| Match-end glue | `0x822FF000`, `0x82329000`-`0x8232A300` |

SaveData.dat on disk: block A (image below `0x3C158`) is at image + `0x1C`; block B (image from `0x3C15C`) is at
image + `0x18`. Checksum: big-endian u16 at file `0x1A` = byte sum of file `0x1C`..`0x812DC`. An edited save
with a wrong sum is refused silently. [seen]

The port adds files next to the save: `Saves\.universe\mods.bin` (the mods' Universe entries and pair bytes),
`Saves\.mods\refs.bin` (mod ids in cards, teams and titles, stored by mod folder), and the title mods' own
holders file.

## 2. The Universe object

Game code never keeps a pointer to `P`. Each user makes a small object on its stack with `sub_825AC1E8`
(203 call sites) and drops it with `sub_825AC248` (283 call sites). [code]

| Offset | Content |
| --- | --- |
| +0 | vtable `0x820321B0` |
| +4 | `P` |
| +8 | vtable `0x820321AC` (the pair-table part; pair functions get `this + 8`, so their +4 is the table) |
| +12 | `P + 3616`, the pair table |

## 3. The Universe block `P`

All offsets are decimal from `P`. Layout read from the reset function `sub_825B6C60` and the accessors. [code]

| Offset | Size | Content |
| --- | --- | --- |
| 0 | 12 | one byte per month: which script variant that month's pay-per-view uses (4.5) |
| 12, 13, 14 | 1 each | script variant for RAW, SmackDown, Superstars (reset: 0, 1, 0) |
| 16 | 150 x 24 | superstar entries (3.1) |
| 3616 | 11,325 | pair table, one signed byte per pair of places (3.2) |
| 14942 | 16 x 88 | SmackDown cards: 4 weeks x 4 matches |
| 16350 | 16 x 88 | RAW cards: 4 weeks x 4 matches |
| 17758 | 12 x 88 | Superstars cards: 4 weeks x 3 matches |
| 18814 | 6 x 88 | pay-per-view cards: 6 matches |
| 19342 | 4 x 88 | added matches, SmackDown (this week's show only) |
| 19694 | 4 x 88 | added matches, RAW |
| 20046 | 4 x 88 | added matches, Superstars |
| 20398 | 4 x 88 | added matches, pay-per-view |
| 20750 | u16 | a superstar id, `0x200` none (getter `sub_825ACA88`) [purpose open] |
| 20754 | u16 | a superstar id, `0x200` none (get `sub_825ACA78`, set `sub_825AD2D8`, clear `sub_825AD2F0`) |
| 20756 | u8 | a value stored with the id at 20754 |
| 20760 | u32 | a counter (`sub_825AD6D0` adds 1, called from `sub_825B22B0`) |
| 20764-20772 | 3 x u32 | cleared at reset [purpose open] |
| 20776 | 8 x 4 | one row per Universe title: u16 id of its number one contender (`0x200` none), cleared every month |
| 20808 | 240 x 12 | event list (3.4) |
| 23688 | u16 | cursor into a story list, moved after a weekly show (4.3) |
| 23690 | u16 | cursor into a story list, moved after a pay-per-view (reset: 2) |
| 23692 | u8 | set to 1 when an event is added to the list; cleared by `sub_825AD600` (menus) |
| 23693 | u8 | flag (set `sub_825AD620`, clear `sub_825AD610`) [purpose open] |
| 23696 | u32 | the day counter `D` (reset: 84) |
| 23700 | 2 x u32 | 50 bits, one per created superstar id (get `sub_825ACCF0`, set `sub_825AD6A8`) |
| 23708 | u8 | flag bits: `0x80` (set/clear `sub_825AD648`, read `sub_825ACCB0`), `0x40` (set `sub_825AD630`, read inverted by `sub_825ACC98`), `0x20` (`sub_825AD678`, `sub_825ACCD0`) |
| 23709 | 3 | cleared at reset |

Earlier port notes call the tables at 14942 / 16350 / 17758 / 18814 "T1 / T3 / T4 / T5". T1 is SmackDown and
T3 is RAW; the numbers are not the show types.

### 3.1 Superstar entry (24 bytes) and places

150 places. `sub_825B7660(id)` gives the place, or -1: [code]

| Place | Who |
| --- | --- |
| 0-49 | created superstars: place = id |
| 50-69 | downloaded superstars (roster record +257 set): place = id |
| 70-149 | disc superstars: 70 + index in the id list at `0x82DACA40` (80 u16; 68 used, the rest 321) |

The disc list: 100 101 102 103 104 107 110 112 115 117 122 123 125 127 131 132 135 137 139 143 145 158 160 161
164 165 169 174 175 176 177 178 179 182 201 205 208 218 219 224 234 251 261 262 263 265 267 268 271 272 275 276
277 278 279 281 282 283 284 290 291 292 293 294 295 297 305 306.

So the "150 superstar limit" is 50 created + 20 downloaded + 80 disc places, each with a fixed owner. A mod
has no place of its own; the port gives it a side entry (`universe_mods.cpp`).

`sub_825B75A8(id, need_owned)` = may this id be in Universe: not `0x200`, owned if asked (`sub_828C1288`),
usable (`sub_828B7E70`), and created, downloaded, or in the disc list.

Entry fields (all u16). Class order is the title class of 5.1: [code]

| Offset | Content |
| --- | --- |
| +0, +4, +2, +6 | points for class 0 (world), 1 (tag), 2 (mid-card), 3 (women); set by `sub_825B7040`, capped at 998 by `sub_825AE3D0`; read by `sub_825B6F30` |
| +8, +12, +10, +14 | rating in each class, stored every Monday by `sub_825AE858` (`sub_825B64F0`) |
| +16, +20, +18, +22 | rating in each class, stored at each month change and after each pay-per-view by `sub_825AE980` (`sub_825B6530`); read by `sub_825B6FB8` |

The stored value comes from `sub_825ADBC8(this, id, title)`. In a real save it is the points again, except
that a title's holder has 1000 (ids 139 with title 0 and 123 with title 1 both read 1000 in the test save).
So the two snapshots are "rating last week" and "rating last month", for the rankings' movement arrows. A
place nobody has used yet holds 500 / 600 / 600 / 0 points. [seen in a save file]

### 3.2 Pair table (allies and enemies)

One signed byte per pair of places, in a strict upper triangle: places a < b are at
`a * (299 - a) / 2 + b - 1` (11,175 bytes used of the 11,325 the table has; in a real save no byte outside the
triangle is set). `sub_825AD850(this, id_a, id_b)` gives the index, -1 for none. Callers add the index to their
own table pointer. Positive = allies, negative = enemies: in the test save the tag champions 281 / 282 hold
+102 and a long feud holds -128. [seen in a save file]

- `sub_825AD950(this, a, b, delta)` adds, clamped to -128..127 (35 call sites)
- `sub_825AD9C8(this, a, b)` reads; `sub_825AD8E0` sets
- `0x32` (50) is the value a new team's members get [seen]
- After a played match the relationship pass `sub_825C3D70` copies the whole table to its stack
  (`sub_825AC1D0`), works there and copies it back (`sub_825AC1C0`). A simulated show never runs this pass.
  [seen]

### 3.3 A card (88 bytes)

Cleared by `sub_825B66C0(card, 119)`. [code]

| Offset | Content |
| --- | --- |
| +0 | match rule (119 = empty card) |
| +1 | title at stake, `0xFF` none |
| +2 | number of people slots in use |
| +3 | state: 0 = empty, 1 = booked and not played yet, 2 = finished [seen in a save file] |
| +4 | flag bits; bit 0 = title match [seen] |
| +6 | signed: for an added match, the list position it goes after (-1 at clear) |
| +7-+14 | cleared [purpose open] |
| +16 | people: 6 slots x 12 bytes |

Person slot: +0 u16 id (`0x200` none), +2 u8, +3 the side (0, 1), +4 signed (-1, 0 or 6 seen), +5 the result
once the match is finished (0 before; 1, 2, 3, 4 seen - which is the winner is open), +6-+11.
`sub_825B6798(card, out, slot)` reads a slot and `sub_825B6968(card, slot, in)` writes one.

Rules 20-24 and 86 (`sub_828B3E88` answers 1: the 30-man matches) use another form: 30 u16 ids at +16,
+76 a signed slot index, +77 four bytes of bits (one per slot).

### 3.4 Event list (240 x 12 bytes)

Entry: five u16 ids at +0..+8 (`0x200` none), +10 a kind byte (0 = end of the list). `sub_825ACBE0` counts
entries; `sub_825AEAA8` appends one and sets `P + 23692`. An entry of kind 3 also makes a kind-20 entry
through `sub_825AD468`. [code] What the kinds mean is open; the menus read the list from about ten places
(`0x824936C0`-`0x8249FA68`).

## 4. The calendar

### 4.1 Day counter

`D` at `P + 23696` counts days. A new Universe starts at `D` = 84. [code]

| Value | Formula | Function |
| --- | --- | --- |
| day of week | `D % 7` (0 = Monday) | `sub_825B7710` |
| week of the month | `(D / 7) & 3` | `sub_825B7828`, object form `sub_825AC488` |
| month | `(D / 28) % 12` | `sub_825B7838`, `sub_825AC498` |
| year | `D / 336` | `sub_825B7868`, `sub_825AC4A8` |
| season | year, or year - 1 while month < 3 | `sub_825AC4C8` |
| raw `D` | | `sub_825AC4B8` |

A month is 28 days and a year 336. `D` = 84 is month 3, week 0, a Monday. `sub_825AD310` folds `D` back
when it passes 1,680,000,000.

### 4.2 Which show a day has

`sub_825B7788(D)` (object form `sub_825AC278`) gives the show type from the table at `0x82032288`. [code]

| Day | Show type | Cards | Matches |
| --- | --- | --- | --- |
| Monday | 1 RAW | `P + 16350 + week x 352` | 4 |
| Thursday | 4 Superstars | `P + 17758 + week x 264` | 3 |
| Friday | 2 SmackDown | `P + 14942 + week x 352` | 4 |
| Sunday, only when `(D + 1) % 28 == 0` | 5 pay-per-view | `P + 18814` | 6 |
| other days | 0 none | | |

That is 4 / 4 / 3 / 6, as report 9075b8 saw. Earlier dumps agree: day 101 was a Superstars show with 3 cards
and day 102 a SmackDown show with 4. [seen]

`sub_825ABAD0(out, type, week)` fills a 16-byte "show" record: +0 type, +4 number of cards, +8 the cards,
+12 the added-matches block. It gives the added block only when `week` is the current week; for any other
week +12 is 0.

### 4.3 Moving to the next show

`sub_825AFAC8` (called from `sub_824A1430` and `sub_8245B948` in the menus, and from `sub_825B0EC8`): [code]

1. `sub_825C1EA0` and `sub_825C2690` run first (the show's people and title holders list; second one open).
2. `D` goes up one day at a time until a day with a show. Each Monday on the way runs `sub_825AE858`
   (weekly ranks).
3. Year turned over (month 11 to 0): the twelve month bytes `P + 0..11` each go up by one, modulo counts
   from the Universe data object at `*0x82EC4B74` (+4 onward).
4. Otherwise, month changed: contender rows cleared (`sub_825B6B40`), `sub_825AE858` and `sub_825AE980`
   run. Month 2 to 3 also runs `sub_825AD310` and `sub_82585C20(28 + season - 1)` for seasons 1-5 (an
   unlock or award per completed season). [guess for the meaning]
5. New day is a pay-per-view: `sub_825AE980`; `P + 12` and `P + 13` go up by 2 and `P + 14` by 1, modulo
   counts in the data object (+52, +56); the cursor at `P + 23690` steps through the list at `*0x82EC4BBC`.
   Any other show: the cursor at `P + 23688` steps through the list at `*0x82EC4BB8` (`sub_825C0840`).
6. The new show's cards and its added-matches block are cleared (`sub_825ABC30`). The cards are then built
   by the booking job (section 6).

The pointers at `0x82EC4B5C`-`0x82EC4BC4` are 0 at boot: Universe's data comes from `pac\wuniData.pac` (4.5).

### 4.4 The list of matches on the hub

`sub_825ABCB0(show, out)` builds the list the menus use: up to 8 rows of 12 bytes (card pointer, index,
is-added flag). The regular cards come first; then each added match whose +3 is not 0 is inserted after the
position in its +6. [code]

- `sub_825ABE98(show, i)`: row `i`'s card; `sub_825AC5D0(this, i)` the same for today's show (41 call sites)
- `sub_825AC908(this)`: number of matches today = regular count + added matches in use
- `sub_825AC9C0(this)`: how many of them have +3 set
- `sub_825AC640(this, out, i)`: a copy of match `i` with its people packed
- `sub_825ADED8(this, i)`: match `i`'s rule; `sub_825AE108(this, out, i, slot)`: one person of match `i`

So the game has room for 4 more matches per show, and the list code already merges them, up to 8 in all.
Earlier testing never saw the added blocks filled and found no writer; a Custom Match replaced the next
regular card instead. [seen] Functions that touch the added blocks and are not read yet: `sub_825B30E8`,
`sub_825B3350`, `sub_825BE3F8`, and the small `sub_825B60E0`-`sub_825B6150` group. This is the lead for
"more matches per show".

### 4.5 The booking data: `pac\wuniData.pac`

A 135 KB EPAC with one group `WWEU` of three PACH entries. [seen: unpacked and parsed]

| Entry | Content |
| --- | --- |
| `WCID` | 4 files, magic `WCI\x10` (not read yet; 20, 43, 40 and 68 records) |
| `MTDT` | 14 match-script sets, magic `WMT\x10` (below) |
| `BLTS` | a PACH with 310 entries (not read yet; the name says belts) |

The game also names `UNVS/%1d%03d` and `UNVS/%04d` entries (Universe scenes; where they live is open).

`MTDT` sets, pointers kept at `0x82EC4B80` (14 of them, getter `sub_825B6098`):

| Set | Used for | Variants | Weeks | Matches a week |
| --- | --- | --- | --- | --- |
| 0-11 | the pay-per-view of month 0-11 | 3 (set 2 has 4) | 1 | 6 (one variant has 5) |
| 12 | RAW and SmackDown | 11 | 4 | 4 |
| 13 | Superstars | 11 | 4 | 3 |

`sub_825B6178(show type)` picks the set (1 and 2 -> 12, 4 -> 13). The variant is the byte in `P`: `P + 12` for
RAW, `P + 13` for SmackDown, `P + 14` for Superstars, `P + month` for a pay-per-view (`sub_825ADE88` ->
`sub_825B6570`). RAW starts on variant 0 and SmackDown on 1, and both step by 2 after each pay-per-view, so the
two brands never run the same script in a month. [code]

File layout (little-endian in the file; `sub_825BD6E0` swaps it after loading):

```
+0  "WMT\x10"
+4  u32 variants
per variant:  u16 number (1-based), u16 weeks, "resv"
  per week:   u32 matches, then matches x 140 bytes
```

Lookups: `sub_825BD7F8(set, variant)` -> `sub_825BCDD0(variant, week)` -> `sub_825BCCB0(week, match, x)`.

A 140-byte match record: +0 match number (1-based), +4 and +8 small numbers, +16 and +20 the match kind and
sub-kind (`sub_825BCE08(kind, sub)` turns them into a match rule; table at `0x82032350`), +24 a selector, then
4-byte people selectors (`FF 00 FF FF` = unused). The selector codes (champion, contender, rival, random of a
brand ...) are not decoded yet.

So the number of matches of a show comes from this data, but the card tables in the save have fixed room:
4 / 4 / 3 / 6.

### 4.6 Where a show gets its name and pictures

There is no "show" record. Every screen asks for the show type (`sub_825AC278`, 12 call sites outside the
Universe code) and the month (`sub_825AC498`, 21 call sites) and switches on them itself. [code]

| What | Where | How |
| --- | --- | --- |
| Show name | `sub_82443410` | string 27100 RAW, 27101 SmackDown, 27102 Superstars; a pay-per-view by month: months 0-2 = 27112-27114, months 3-11 = 27103-27111 |
| "weeks until" text | `sub_82443558` | strings 27120-27131 and 27220-27231 by month |
| Loading picture | `sub_82595F38`, `sub_82595D10` | `/LOAD/UN%02d`: 01-12 the month's pay-per-view, 13 RAW, 14 SmackDown, 15 Superstars |
| Loading text | `sub_82595DA8` | strings 5300 / 5301 with the week number |
| Hub show logo | `sub_82496F20` | four fixed logo widgets; one is shown by show type, a pay-per-view picks one of the four by month |

Show type 3 exists in every switch but has no card table, no script set and no weekday. Tuesday, Wednesday and
Saturday never have a show. These are the free places a custom show could use.

Arena by show: section 4.7. Show type 3 is not usable as it is: forced on a day, the booking
poll crashes (section 10.4).

### 4.7 Arena of a show, and the schedule grid

`sub_825A6810(-, screen)` picks the arena on the match set-up screen (callers `sub_8245B948`, `sub_825B3A40`) and
calls `sub_82734BC8(screen, arena, flag)`: [code; RAW, Superstars, SmackDown and month 3 seen]

| Show type | Arena | flag |
| --- | --- | --- |
| 1 RAW | 1 | 0 |
| 2 SmackDown | 0 | 0 |
| 3 (unused) | 2 | 0 |
| 4 Superstars | 17 | 0 |
| 5 pay-per-view, months 0-11 | 9, 10, 11, 12, 16, 15, 14, 4, 6, 18, 7, 8 | 1 |

`sub_825AAB10` answers whether the loaded arena is the show's own (the same table; month 1 reads 20 there, not
10). `sub_825A8C10` reads the live arena for show types 1, 2 and 4 (use not read).

The hub's schedule page works from a fixed table at `0x8201F510`: 13 cells of 32 bytes - week, show type, four
neighbour cell pointers (the cursor's moves), a widget row (54-57) and a column (0, 4, 8; 12 for the
pay-per-view). Order per week: RAW, Superstars, SmackDown; the 13th cell is the pay-per-view. `sub_8249FFE0`
sets the hub's current cell (+2036): the pay-per-view cell on type 5, else the cell of this week whose show type
is today's; no match leaves it 0. [code]

## 5. Titles and rankings

### 5.1 Classes and brands

`sub_825B74D0(title)` gives the class (jump table at `0x825B74FC`): [code]

| Class | Titles |
| --- | --- |
| 0 world | 0, 1 |
| 1 tag | 12 |
| 2 mid-card | 4, 5, 9 |
| 3 women | 7, 11 |
| 4 none | 2, 3, 6, 8, 10, 13 |

`sub_825B8500(brand, class)` gives the brand's title for a class (table at `0x82032268`): RAW 0, 12, 5, 11;
SmackDown 1, 12, 4, 7. Title 12 is shared by both brands.

### 5.2 Functions

- `sub_825AF0F0`: contenders of a title; it lists only people of the title's brand
  (`sub_828B8038(id, 1)`), which is why a mod with brand 6 was missing (report e7e305) [seen]
- `sub_825B0888(this, title, out, 50)`: ranking list for the rankings screen `sub_8249B208`
- `sub_825ADBC8(this, id, title)`: the rank of `id` for a title (used by the weekly and monthly passes)
- `sub_825ADE20`: holder by rank (used when a title has no holder)
- `sub_825B6BE0(list, title, slot)`: the title's row in the contender table `P + 20776`
- `sub_825B2710`: after a match, hands the title over; reads the card's result through `sub_825B7EB0`
- `sub_825B1488` (from `sub_8245C2B0`): sets holders for titles outside the list of seven
- `sub_825C1EA0`: lists the show's people and every title's holder in a 96-byte block

## 6. Booking, match end, teams

### 6.1 The booking job

Cards are built by a job object on a worker thread and copied into the save when it is done. [code]

- Job classes (vtables near `0x82032C18`-`0x82032C7C`): three weekly ones whose "build match" entry is
  `sub_825C7848` with the show type fixed to 1, 2 or 4 (`sub_825C79D8` / `79E0` / `79E8`), a pay-per-view one
  (`sub_825C7A48`) and one more (`sub_825C7E30`). The job's main function is `sub_825C80B0`.
- A weekly job reads its script as: set = `sub_825B6178(type)`, variant = the `P` byte for that type, week =
  the current week, then one 140-byte record per match.
- Record +8 is a title code (1-27) that `sub_825C7150` turns into a title: fixed ones (9 and 20 = title 5,
  10 = 11, 11 and 26 = 0, 12 and 22 = 4, 13 = 7, 14 and 27 = 1, 15 and 25 = 12, 24 = 9) or one of four values
  the job holds at +4 / +8 / +12 / +16 (codes 4, 8, 19 / 2, 6, 17 / 1, 5, 16 / 3, 7, 18, 21, 23), which look
  like the show's own brand titles. [guess for the last part]
- Record +16 / +20 become the match rule through `sub_825BCE08`. For kind 0 the rule is
  `[119, 0, 1, 2, 3, 5, 6, 8, 13, 14, 16, 18, 19, 37, 38, 24][sub-kind]`.
- `sub_825B3738` is the poll the menus call: when the job says done it takes today's show
  (`sub_825ABAD0`), and for each built match copies 88 bytes into the save's card - only into a card whose
  state byte +3 is 0 (or, in its second mode, not 2). So a card that was already made, played or edited is
  not overwritten by a rebuild.
- How the job picks the people for each record (the 4-byte selectors) is not decoded; it is easier to learn
  from a logging run than from the code.

### 6.2 Relationship rules

The pass `sub_825C3D70` runs about twenty small rule functions (`sub_825C28D0`-`sub_825C3400`). Each gets a
2-byte row (a signed amount and a cap) and the match's people, and calls `sub_825AD950` with the amount, some
scaled by a value from the two superstars' roster records (+219). The rules look at each person's side
(slot +3) and result (slot +5; `sub_825C0EB0` tests it). The amounts are data, not constants in code; one
fixed -12 is in `sub_825C3D70` itself. Menus set pairs directly: 50 for new allies (`sub_82489EB8`), 80 in
`sub_8257B268`, 0 to clear (`sub_824ACE38`, `sub_824ACF78`); `sub_82489EB8` compares a pair with 30. [code]
### 6.3 Match end and teams

- Match end: `sub_822FF720` / `sub_8232A048` -> `sub_825B5A98` -> `sub_825B4E38` -> `sub_825C3D70`
  (relationship pass) and `sub_825C3A20` (teams).
- Team joins: `sub_825C3A20` -> per side `sub_825C3498` -> `sub_825B7B40(a, b)` (may they team) ->
  `sub_825AD188` (add to a team, no duplicate check) or `sub_825ACFF8` (new team). For the player's own
  superstar the game asks first: `sub_825A6410` stores, `sub_82495660` asks (text 27202), `sub_825A6430` does it.
- Team record (270 bytes): +0 u16 count, +2 five u16 ids, +12 a byte per member, +40 pair data, +0x50 name.
- A stock event restarts a won match as a Submission or Falls Count Anywhere match (announcer lines in
  string.pac). Its trigger is not found yet.

## 7. What the port hooks

| Function | Port file | Why |
| --- | --- | --- |
| `sub_825B7660`, `sub_825B75A8`, `sub_825B7B40`, `sub_825AD850`, `sub_825B6C60` | `superstar_mods.cpp`, `universe_mods.cpp` | mods get a side entry and side pair bytes |
| `sub_828C1288` (callers `0x825AF190`, `0x825CA518`) | `superstar_mods.cpp` | mods count as owned for rankings |
| `sub_825AC1E8`, `sub_825B2710`, `sub_825B3738`, `sub_825B74D0`, `sub_825B6BE0`, `sub_825C1EA0` | `title_new.cpp` | new title mods in Universe (behind a test switch) |
| roster record +17 | `superstar_mods.cpp` (`UniverseBrand`) | a mod whose base has brand 6 gets a brand once |
| save + `0x7DBAF` | `universe_welcome.cpp` | the welcome screen stays accepted |
| teams table | `universe_mods.cpp` | log of team changes; repeated members removed |

Test aids: `SVR2011_TEST_LOSE=<person>,<seconds>` ends a match, `SVR2011_TEST_UNIVERSE_CARD=<id>:<id>,...`
swaps people on cards at load, `SVR2011_TEST_SAVE_DUMP=<dir>` dumps the save image, `SVR2011_TEST_TILE=2,2`
opens the mods list on the select grid.

## 8. Open list

1. The added-matches blocks: who writes them, and whether the hub plays one (the "more matches" request).
2. The booking scripts: the people selector codes in `MTDT`, `WCID`, `BLTS`, the `UNVS` scenes, and the job that turns a script into cards (`sub_825B3738`, `sub_825C6BD8`, `sub_825C7848`).
2a. Ring look per show; what `sub_825A8C10` does with the live arena. (Announcers: the same pair in every show seen.)
3. Pair bytes: the rule rows (amount, cap) the relationship pass uses, and the levels where two people count as allies or enemies.
4. Cutscene and run-in triggers, the match restart event, and the event list kinds.
5. Card bytes +7-+14 and person slot bytes +3-+11.
6. `P + 20750`, `20754`, `20756`, `20760`-`20772`, `23693`, the flag bits at `23708`, the 50 created-superstar bits.
7. Points: how much a win, a loss and a title match move them.
8. Turning Universe off and on, and what a new Universe regenerates.
9. Everything marked [code] or [guess] needs one check in a running game with save dumps.

## 9. How this map was made

`E:\SvR2011 Work\universe` holds the kit: `idx.py` indexes `port\generated\default` into `funcs.pkl`
(55,727 functions with their PowerPC lines, calls and return addresses), `q.py` lists a function, its callers
or callees, `udump.py` prints the Universe block of a SaveData.dat, `wuni.py` unpacks `wuniData.pac` into `wuni\`, and `summ.py` writes `table.txt`, one line per Universe function (size, callers, save regions
touched, globals, callees). Data tables were read from a dump of the loaded image
(`SVR2011_DUMP_IMAGE=<file>`).

## 10. Seen in a running game (21-22 November 2026)

All in hidden test games with this branch's build, a private user data folder and the logging aid
(`SVR2011_TEST_UNIVERSE_LOG`). The filtered log of the month run is `month_ulog.txt` in the kit.

### 10.1 A new Universe and a month of shows

- The default block is in memory before any save loads: day 84, variants RAW 0 / SmackDown 1 / Superstars 0,
  176 pair bytes set, all cards empty. The save loads only after the title screen.
- Entering the hub starts the booking job; about 10 s later today's cards are in the save (state 1). The same
  happens after each advance. Cards of later weeks stay empty until their day.
- Days seen: 84 RAW, 87 Superstars, 88 SmackDown, ... 109 SmackDown, 111 pay-per-view, 112 RAW (month 4, week 0),
  115, 116. Matches: RAW 4, Superstars 3, SmackDown 4, pay-per-view 6.
- A simulated match sets the card's state to 2 and each person's slot byte +5 to the finishing place
  (1 = winner).
- Points: winners gain and losers lose a few points in the classes they have (about +6 and -9 to -16 in a
  singles match). Pair bytes: opponents about -21, tag partners about +19 (108 -> 127), a few bystanders +-5.
- Each advance: the event list is cleared (it holds only the current show's news), about 90 pair bytes step
  towards 0 (enemies by about 8, allies by 2-6), and 20 (Thursday) to 50-58 (Monday, pay-per-view) superstars
  lose a few points.
- Event kinds seen: 0 (cleared), 1, 11, 14, 16, 19, 20. Kind 20 came with a tag win (the two partners), kinds 16
  and 19 with singles results. Meanings still open.
- The save file is not written on an advance. The file stayed at day 84 until something else saved.

### 10.2 Arena and announcers

| Show | Arena (live record +64) |
|---|---|
| RAW | 1 |
| Superstars | 17 |
| SmackDown | 0 |
| Pay-per-view, month 3 | 12 |

Michael Cole and Jerry Lawler were the announcers in all four. The first RAW match (a one on one) loaded a third
wrestler on team 0: a run-in.

### 10.3 Contenders and the pay-per-view

- The 8 contender rows fill during the month, one by one, after "#1 contender's" matches. Rows by title:
  0 -> title 0, 1 -> title 1, 2 -> title 4, 3 -> title 5, 4 -> title 7, 5 -> title 11, 6 and 7 -> the two
  contenders for title 12 (tag).
- The pay-per-view card was 6 title matches (flags 01): titles 5 (three people), 12, 4, 11, 1, 0 - each
  champion against the row's contender. Row 4 (title 7) had a contender but no match.
- A simulated title match changed the holder at once (title 4: 275 -> 276).
- The rows are cleared (0x200) on the first day after the pay-per-view.
- When the pay-per-view day starts, the three weekly variants change (0/1/0 -> 2/3/1): next month's scripts.

### 10.4 A show on a free day (test aid `SVR2011_TEST_UNIVERSE_DOW`)

- Tuesday answered as type 1 (RAW): after Monday's RAW the game stops on day 85, builds RAW cards, simulates
  and advances to Thursday. It builds them in the same week's slots: Monday's finished cards are overwritten.
- Tuesday answered as type 4 (Superstars): the same; Thursday's Superstars is then built again over them.
- Tuesday answered as type 3: crash in the booking poll `sub_825B3738` (lr 825B37DC, a null card table).
- So `sub_825B7788` alone decides where the calendar stops, cards are rebuilt on arrival whatever their state,
  and a custom show needs its own card slots and its own branch in the booking poll.

### 10.5 Test recipe

Kit `E:\SvR2011 Work\universe`: `run.ps1` (one hidden run in a shared test folder; restores the base save
first), `mkroute.py` (a route for N shows), `img2save.py` (a save folder from a save image dump), `sheet.py`
(a contact sheet of shots).

Hub route: SELECT MATCH is highlighted on arrival, A enters the list, X simulates the cursor's match, DOWN
moves on; after the last, X asks to go to the next event (NO first): LEFT with a short press, then A. After
an advance the cursor is already in the list - no A, or it opens the match. A played match: A through the
select screens (`pressuntil A match: rule`); `SVR2011_TEST_LOSE=1,8` ends it.

Save image to file: file[0x1C + i] = image[i] below 0x3C154, file[0x18 + i] = image[i] from 0x3C158. Saves built
this way loaded on days 87, 88 and 111.

The hidden window gives no window shots; hub shots came from a debug-suite build (`--dbg_from=start
--dbg_shot=every:3:60`).
