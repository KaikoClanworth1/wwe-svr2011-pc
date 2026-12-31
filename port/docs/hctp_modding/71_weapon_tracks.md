# 71. Weapon tracks (the weapon part of 70, animations)

This file covers only what is special about weapon motions. The motion formats, bone maps, the track converter
(`hctp2ymks.conv_track`), 50 / 60 timing, root motion and the room bank are in `70_animations.md`. The weapon as a mod
(settings, sets, the search rule, placing) is in `60_weapons.md`.

State on 23 Dec 2026: read from both games' data and checked offline. **No converted weapon track has been seen in a
played match.** Meanings marked "likely" are not confirmed.

## 1. What it adds

A converted weapon act brings three things 2011 normally takes from its own data: how the man moves with the weapon,
where the weapon is in each frame, and when the weapon can hit. All three come from the source game, so a weapon is
carried and swung as it was there.

## 2. How it was done

### 2.1 The key and the tracks

Both games find a weapon motion by `act << 16 | type << 8 | track` (HCTP calls the type "class"). Acts are 15000-15999.

| act has | track 0 | track 1 | track 2 |
|---|---|---|---|
| the weapon alone (lying 15000, in the air 15160, landing 15170) | the weapon | | |
| one man (hold, pick-up, strike) | the man | the weapon | |
| a man and a victim (pair act, for example 15121, 15251) | the man | the victim | the weapon |

The throws 15180 / 15190 also have a track 10 with 5-byte keys in both games. Its purpose is not known. The converter
leaves 2011's own there.

A man's or victim's track is body animation and converts like any other (`70`). A weapon track is an object track:
per frame the turn of the weapon's bone 0 and the place of its root, relative to an anchor bone of the man.

### 2.2 The hold key

Act 15020, track 1, is one frame: where the weapon sits while the man just holds it. The man's track 0 of 15020 is his
idle with it. This single key decides whether a weapon looks right in the hand, so it is the first thing to check in a
picture. The two games' hold keys for the same type differ, because the models' own frames differ. That is why a
weapon played with converted tracks must keep the source model's frame (`60`, 2.5).

### 2.3 Events on a weapon track

Events are bytes at a frame: one op byte, then arguments. The same ops exist in both games' weapon tracks.

| op | bytes | meaning | confidence |
|---|---|---|---|
| 188 | `bc` | the weapon hangs on the man's right hand from this frame | read in HCTP's code; likely the same in 2011 (the byte is in 2011's own tracks) |
| 186 | `ba` | the weapon hangs on the man's root (two-handed swings, throws, pair acts) | the same |
| 6 | `06 0c`, `06 12`, `06 00` | starts with every attach; argument's meaning not read | unknown |
| 184 | `b8 02` | 2011 only (types 15 and 33); likely a two-hand hold | guess |
| 87 | `57 <mask>` | hit window on: the weapon's spheres can hit from this frame | read in both |
| 94 | `5e` | hit window off | read in both |
| 109 | `6d ..` | swing sound; sits one frame before the window on the man's and the weapon's track | read in both |
| 49, 50, 51 | jump | go to another act when this one ends or a condition holds | read in both |

**The hit window is in the weapon's own track**, not the man's, in both games. It is converted with the track, so the
source game's timing comes along. Example for the standing strike 15120 of type 15: HCTP on at frame 7, off at 12;
2011's own on at 16, off at 23.

The mask byte differs: HCTP writes `bf`, 2011 `3f` (six sphere groups). What bit 7 does in 2011 is not read. If a
converted strike never connects, clearing bit 7 in the converter is the first thing to try.

### 2.4 Jumps

A jump names an act, and in weapon acts also a class and a track. Two things need care:

- **The class byte must become the set's 2011 type.** A jump to (15020, class 15) becomes (15020, type 15). Where a
  class falls back to another class's act, the byte becomes that class's 2011 type if it has a set, else the set's own
  (`_retype` in `hctp_weapon_motions.py`).
- **Op 51 is five bytes in weapon acts of both games**, though both event-size tables say four. Parsed as four, one
  byte is left over and the converter reports event bytes past the table. The converter treats it as five (`_five`).

Jumps from a victim's track to the source game's standing and lying acts are mapped to 2011's acts by the room build's
jump map (`build_room.JUMPMAP`), like all other converted acts.

### 2.5 Conversion steps

`hctp_weapon_motions.add_set`, for one type:

1. Copy every base key of the type from 2011's WE00 bank to the private type number (`60`, 2.3). The base bank and
   the target bank must have the same event-size table, or the tool stops.
2. For each source act and each track 0-2: find the track's kind (man or victim = body, last track = object; a lone
   track 0 is the weapon), fix the jumps' class bytes, convert with `conv_track`, insert under the private number. A
   converted key replaces the base key of the same act and track.
3. Read every converted key back with 2011's record reader. Any fault stops the build.

Dropped in conversion, because the op does not fit 2011: the screen fade (op 18, in six of the trash can's keys) and
op 185 (one byte in HCTP, two in 2011; twice in the chair's keys).

### 2.6 Traps

| trap | cause |
|---|---|
| One act with tracks from both games | the source has the man's track of an act but not the weapon's (or the reverse), so the base's stays. The man and the weapon then move to different timings. `list` prints such acts. In the six HCTP sets there is one (15160 of the locker door's class). |
| Acts differ in length between games | expected: the TV's strike is 25 frames in HCTP, the steps' is 45 in 2011. The game's length probes read the converted key, so the act ends when the converted motion ends (read in code, not run). |
| An act exists in one game only | a source-only act is in the set but plays only if something starts it. A 2011-only act plays 2011's motion from the base, with 2011's hold place: the weapon may jump in the hand for that act. |
| Some callers ask for `act | 0x8000` | none of the six types' WE00 banks has such a key, so those requests pass through unchanged. |

## 3. What is in the mod

Only keys in the room bank inside `gimmick.pac` (`60`, 3.2): `act << 16 | (0xC0 | type) << 8 | track`, each with its
frame count. There is no text file for them. `hctp_weapon_motions.py list` prints the full table for a build.

## 4. Data and hard-coded

Data: every track, its length, hold place, attach bone, hit window, sounds and jumps.

Hard-coded:

- Which track number is whose (2.1) is the game's own rule.
- Which act a button or a state starts is the game's (`60`, 4).
- The converter knows HCTP's class numbers (`SETS`), the door's unwanted table acts (`SKIP`) and the op numbers above.
  Another source game needs its own table; games of this engine line up to 2011 are likely to share the ops (guess).
- Track 10 of the throws is never converted.

## 5. How it fits a `.svrmod`

See `60`, 5. For tracks, the Mod Maker would need to show per act: the three tracks with their source (base or own)
and length, the attach bone over time, the hit window, and a warning for mixed acts and for strikes without a window.
A preview of act 15020 with the weapon's model is the cheapest useful check.

## 6. State

| item | state |
|---|---|
| Key layout, track order, hold key form, ops 87 / 94 / 109 and the jumps | read in both games' data |
| Ops 186 / 188 as root and right hand | read in HCTP's code; in 2011 likely, not confirmed |
| Six sets converted, converted keys read back with 2011's reader, 0 faults | offline check |
| Type-15 set in the room banks | built, never run |
| The weapon's place in the hand, the hit connecting, act ends at the converted length | **not seen; the first TV test decides** |
