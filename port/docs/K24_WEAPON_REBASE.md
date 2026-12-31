# A weapon mod's own motions on main's mechanism (the microphone's re-base)

27 Dec 2026, read only: main `ff2868c3` (`src/superstar_mods.cpp`, `backstage_access.h`) against branch
`k24-weapon-motions` (`aae602b0`). Nothing built. For the build turn Main names after m22 closes; the page
goes to the chat that wrote main's side.

## Two mechanisms for one job

Both let a weapon play a motion set of its own although the game keys weapon motions by the weapon's type
(the x of a motion key) and a ring match has only some types.

| | main (rooms' weapons at the ring) | k24-weapon-motions (a weapon mod) |
|---|---|---|
| whose set | a weapon of a loaded backstage room: `RoomsOwnWeapon(model +80)` | a weapon mod with `motions.txt`: `WeaponMotionX(weapon id, type, id)` |
| when | `BackstageAccessRow(base) >= 0` (or an HCTP room match) | every match, offline |
| private number | `0xC0 \| type` (192-255): one set a type | one a mod, 128-191 |
| where it lives | inside the two bank searches only (`HctpWeaponX` in the `sub_82394740` hook and the first search); the game's fields keep the type | written into the call of the setter `sub_82396E80` (r5), so it reaches +216 of the man and weapon; the searches turn it back when the banks lack the key |
| who decides | `sub_82395E10` (every motion set) notes object, id, x and "own" in `t_set` / `g_man_plays`; a search asks `RingWeaponOwn`: the motion being set now, else who plays it (+212 / +216), else who holds what | the setter's caller: the object, the weapon he holds (+1828) for y 0, his partner's for y 1 (+96 both ways) |
| falls back | per id: `InBanks(id, 0xC0 \| x)`, else the type | per id: the set's id list, else the type |

Main's is the better base: the private number never leaves the searches, so the about 30 functions that
test a weapon's type from +216 never see it. Mine proved in a run that a private number in +216 plays the
same (step 0), but it is a risk main's does not take. The "whose weapon" rule is the same in both (own
weapon for y 0, the partner's for y 1 through +96).

## What a weapon mod needs that main lacks

1. **The gate.** `sub_82395E10`'s hook and `RingWeaponX` return at once without a backstage row. A weapon
   mod's set must count in every match. The gate becomes "a backstage row, or any weapon mod with a set
   installed" (`WeaponMotionType(x)`, cheap: the first question).
2. **Which weapon, not only "own".** `RingWeaponOwn` answers yes or no and the number is then `0xC0 | x`.
   Two weapon mods made like the same weapon (two microphones like the dumbbell, type 58) need two sets,
   so the answer must be the weapon's number: `t_set.own` and `g_man_plays[].key`'s low bit become the
   private x (0 = none), and the count in `RingWeaponOwn` keeps the number of the weapon that plays.
   Rooms' weapons keep `0xC0 | type`; a mod weapon gives `WeaponMotionX(...)` (128-191). The ranges do
   not meet.
3. **The mod's set in the banks.** Main's sets come with the room's files. A mod's come from
   `Mods/Weapons/<folder>/motions.txt`, merged into the banks every match loads
   (`move_packs.cpp`, the reader of `k24-weapon-motions`, into `Mods/PacOverlay`).
4. **Online.** A mod's numbers are each PC's own: `WeaponMotionX` gives -1 online and the like= weapon's
   motions play, on every game. Main's rooms need no such rule.

Not needed any more: the look-up alias in `weapon_mods.cpp` (hit data asked with a private x), since the
number no longer reaches the game's fields.

## Lines

- Stay mine, moved onto the new branch as they are: `src/weapon_motions.cpp`, `src/weapon_motions.h`
  (the sets, their numbers, save / load of the list), the `motions.txt` reader and its merge in
  `src/move_packs.cpp` (beside main's "one id, two packs" scan: both sections stay), the line in
  `CMakeLists.txt`.
- Dropped: in `superstar_mods.cpp` `WeaponOfSetterCall`, `OwnWeaponMotionX`, the step-0 test aid
  `ForceWeaponX` / `ForcedWeaponXSearch`, the two fall-back lines in the searches; in `weapon_mods.cpp`
  the alias. The trace aid `TraceWeaponMotion` is already in main.
- Changed in main's code, about 40 lines in `superstar_mods.cpp`: the two gates of (1), the bool to a
  number of (2) in `SetNow`, `ManPlays`, `RingWeaponOwn`, `RingWeaponX` and the `sub_82395E10` hook.

## The check in the build turn

HCTP's and SYM's own weapons at the ring as before (the backstage chat's rows), a match with no weapon mod
and no backstage row byte-equal in its motion log to main, then the microphone: single swing 15120,
running pair 15121, the two-person 15111 with the victim's key, two weapon mods of one like= type side by
side, a CPU holding it, and an online pair (the like='s motions on both).

## Open questions for the backstage chat

- Is `RingWeaponOwn`'s "nobody plays it" branch (held, and the ring has no such motion) wanted for a mod
  weapon too? With a set that has `base like` the banks always have the like's motion, so it would never
  fire; fine either way.
- May `t_set.own` become a number without touching your rows' logs ("backstage access: type N plays the
  rooms' own motions")? The line would stay for rooms; a mod weapon gets a line of its own.
