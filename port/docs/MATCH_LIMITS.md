# Fixed sizes in a match: the action list, the collision list, the crowd's areas

Read from the code (28 Dec 2026), not played unless a line says so. Addresses are the game's.

## The action list: 48 places

An object of 304 bytes on the match, tag `ACTL`. Every wrestler and every weapon that can hit takes one place.

| offset | what |
|---|---|
| +72 | how many |
| +76 | 48 pointers |
| +268 / +272 | a second list: its count, 8 pointers. No code was found that fills it |

| function | what it does |
|---|---|
| `sub_823ACD00`, `sub_823AC650` | makes it (304 bytes), sets it up |
| `sub_823AC518` | clears both lists |
| `sub_823ACC90` | adds one, without a check of its own |
| `sub_8226E2D8` | takes one out (used for both lists) |
| `sub_823AC758` | the hit check: every attacker against every other entry, then against the second list |
| `sub_822B58C8` | reads the entries' places |

- Searched by the tag, the global pointer (0x82E3CDAC, only ever written) and the helper functions: no save, online or replay code uses it, and
  no other table or bit mask of 48 belongs to it. A weapon's "already hit" memory holds 8 ids, not places in this list.

## The collision list: 64 places

336 bytes, tag `RCTL`: count at +72, 64 pointers from +76, and right behind them, at +332, a function pointer. `sub_825310B8` sets it
(0x82530E50 or 0), `sub_82530428` and `sub_82530FD0` clear it, and the check `sub_821E70C0` calls it.

## When a list is full

The game writes on past the end. Our hooks in `src/weapons_page.cpp` stop that: a weapon that finds no place in a list or in the 72 objects isn't
made, any other entry too many is left out, and the log says so once a match. A full list is no crash any more.

Backstage rooms stop earlier (`src/hctp/world.cpp`): no new weapon with fewer than 9 places free in either list, or from 57 weapon objects on.
Those places are kept so the match's own late pieces, a broken table's for example, still get in.

Measured, one six-man SYM trip in Extreme Rules (`tm23_e7citymem6c`): at most 39 objects, action list 39, collision list 45. In the two trips
read, the collision list was always 6 ahead of the action list.

## Could they be bigger?

**Action list to 64: possible, not done.** It gives such a trip about 10 more weapons: rooms would then stop at action 50, because the collision
list is at 56. More than 64 gains nothing for the same reason. It takes:

- a larger object, its set-up and its clearing (small hooks);
- `sub_823AC758` rewritten in C++, because it reads the second list where entry 49 would go. It decides every hit in every match, so that is the risk;
- the number 48 changed in `weapons_page.cpp` and `hctp.h`;
- the same build for both players online, since the size decides which weapons are made.

**Collision list: not worth it.** The function pointer is in the way: the larger check `sub_821E70C0` would have to be rewritten and the
places that set the pointer redirected.

Decision (Main, 28 Dec): both stay, and so do the rooms' free places, until a game shows rooms coming out short (row W11, six men through all SYM
Winter rooms).

## The far crowd's seating areas

Limits for an arena's texts 21201 / 21202 (or 21203 / 21204). The game checks none of them; `src/arena_mods.cpp` leaves out lines that don't fit
and logs how many.

| limit | the game's | ours |
|---|---|---|
| lines, both texts together, a mirrored line once | 128 | 128 |
| people, a mirrored line's once | 12,000 | 11,900 |
| people, a mirrored line's twice | 15,360 | 15,160 |

Stock has 102 lines and about 10,650 people. 128 is final: a seat keeps its line's number in 7 bits. Without the guard, lines from 134 on
crash the load (a 2K24 arena with 396).
