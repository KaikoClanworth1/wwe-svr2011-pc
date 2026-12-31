# 40. SYM audio: music, beds, place sounds

Only what differs from `../hctp_modding/30_audio.md`; the words are explained there. Evidence and addresses are in
`port/tools/sym/re/re_sym_audio.md`. **Potential:** built and checked as files, not yet heard or run in the game.

## 1. What it adds

- SYM's six match songs, shared by all SYM rooms.
- A bed for 12 of the 14 rooms. The Stock Room and the Outside Corridor have none in SYM.
- Street sounds at fixed intervals (Plaza, Times Square, Parking, The World, and the Boiler Room's own).
- Footsteps and falls by floor: plain, wood, metal, snow. Door, train, sprinkler, alarm and vehicle sounds are in the mod, ready for the code.
- The hit and drop sound of each of the 18 weapons that are SYM's or HCTP's.

## 2. How it was done

| Sound | On the SYM disc | In the mod |
|---|---|---|
| Music | `ADS/BGM0/BGM005.ADS` ... `BGM010.ADS`, 44.1 kHz stereo | `_sym_music/bgm00.mp3` ... `bgm05.mp3` + `music.txt` |
| Beds | sequences in `PAC/SE.PAC`, banks 4 to 6 | `audio/bed<SE>.wav`, a loop of 60 s or more |
| Timed sounds | the same banks | `audio/env<SE>_<updates>.mp3`, a loop that is mostly silence |
| Place sounds | banks 0, 2, 11 and 14 to 17 | `sounds/b<bank>_<sequence>.wav` |

One command, on finished room mods, as often as wanted (about 2 s a room; the songs once, 25 s):

```
py port/tools/sym/sym_sound.py <disc image> <room mod> [<room mod> ...] --unpacked <sym_unpack's folder>
```

- From a converter: `sym_sound.apply(disc, mod_folder, rooms=[133], unpacked=folder)`, as the last step. A rebuilt room needs it again.
- It replaces only the `music`, `amb`, `se`, `actse`, `wepse` and `doorse` lines of `hctp.txt`, then checks that every file named is there and not silent.
- It needs `vgmstream-cli` (or `SVR2011_VGMSTREAM`), `ffmpeg` and Python's `numpy`.
- SYM stores a sound as a small tune played on samples. The tool has a player for it; copying samples out, as for HCTP, is not enough.

## 3. What is in the mod

- `hctp.txt` lines as HCTP's. New: an `se` line may name several files, SYM's random picks. The game takes the first for now.
- `music.txt` in the song folder: `tracks=`, `weights=`, `mode=one-loop`, `loop<n>=`, `gain=`. The game does not read these yet.
- `amb 0 audio/winner_cheer.wav vol=1.00`: the crowd in the winner's scene after the match. Room 0 is no room; without the line only the
  winner's music plays there.
- `actsrc.txt` (optional input, not read by the game): `<mod act> <motion bank> <SYM act> <variant> [<object> [<first frame>]]`, one line per converted act. It
  gives the act its sounds. First frame: where in SYM's motion our clip begins, if its start was cut off; the sounds move with it. The exit acts, 12900 to 12919, need no line.

- `wepse <weapon> <hit SE> <drop SE>`: a weapon's sounds, by its mod's folder. Taken from SYM's weapon table, so the same
  for every player, with or without HCTP's disc. The line is not part of what online players must have alike.

| weapon | hit | drop |
|---|---|---|
| chair, trash can, its lid, steel sheet | 84 | 79 |
| baseball bat | 9 | 72 |
| sledgehammer | 80 | 80 |
| lead pipe | 80 | 78 |
| fire extinguisher | 74 | 74 |
| nine foam hands | 76 | 76 |
| snowball | 123 | 123 |
| shopping cart (a prop: the line's name is `cart`) | 85 | 85 |

The table and the kendo stick are 2011's own and keep 2011's sounds (the user: what 2011 has stays 2011's).
SYM has no sound for picking a weapon up, and none for one of these weapons breaking.

## 4. What is data and what is still hard-coded

- **Data:** the songs, beds, timed sounds, every place sound and its level, the floors' sounds, the act keys.
- **In the tool:** which bed, timed sounds and banks a room has (tables at the top of `sym_sound.py`, read from SYM's program).
- **Hard-coded in the game, as HCTP:** the first song is one of four, the next follows it, music goes on through doors and on Station's train (SYM fades it and starts it anew), sounds fade with distance.
  SYM differs in all four. The requests are in `re_sym_audio.md` 7.
- **Needs room code:** the train, the sprinkler, the alarm, vehicles.

## 5. How it fits a `.svrmod`

As HCTP's: the song folder has no `arena.pac`, so the backstage list skips it, and `music ../_sym_music` finds it beside the rooms. A room takes
up to 10 MB of sound, the songs 28 MB once. Sound from the disc never goes into a release: the player's own disc makes it.

## 6. State, 27 December 2026

| Part | State |
|---|---|
| Songs, beds, timed and place sounds for all 14 rooms | built from the disc image; file check passes; **never run** |
| Act sounds | written by `build_all.py`, whose last step this tool is, from the room builder's `actsrc.txt`; **never run** |
| Steps and falls | SYM's rule is HCTP's (walking silent, running SE 2, falls SE 33 by floor), so the shared code stays on: no `floorse` line; right by the logs of exe_m6's games (none doubled), not heard |
| One song by chance, no distance, random picks | not in the game yet: requests written |
| Restart at a gate and on the train | in the code with its calls (05ecfc2e, f2878924); look for `hctp: music fade (stage change)` and `hctp: music restart` in the log |
| Train, sprinkler, alarm, vehicles | files made; nothing plays them yet |
| SYM's weapon sounds, 18 folders | written, not played. In the sets from `mods_9`; older sets have 2011's sounds for them |
| The cart's hit | line `wepse cart 85 85` and its sample written; not played. The code (7a96f3b2) is in exe_m2 (main cd7cb577); a build without it plays SE 32 |

## Checking by log that nothing is missing or silent

- `port/tools/sym/test/sound_check.py list <set folder> <out.tsv>` writes the sounds each room must have, with the level of each file.
- Play the rooms with `SVR2011_TEST_SOUND_LEVELS=1` (Windows builds that have the switch; the mute may stay on). The game then logs a
  `sound level: start` and `end` line for each sound, and a warning for a silent one.
- `sound_check.py <list.tsv> <game.log> [more logs]` compares them: `ok`, `no level`, `FAULT` or `not called` for each sound.
- It shows that the right file sounded, how loud and how long. It does not show how it sounds: that takes a listen.

## Size in the joined package (measured 25 Dec, MB deflated)

| kind | `mods_10`, 18 folders | `mods_10b`, 4 | each file once | and beds as one turn |
|---|---|---|---|---|
| beds (4 different: 173, 175, 178, 180) | 132.4 | 57.4 | 23.4 | 4.6 |
| place and weapon sounds (153 different) | 35.2 | 16.2 | 9.0 | 9.0 |
| timed street sounds (6) | 1.9 | 1.0 | 0.4 | 0.4 |
| songs (6, already once) | 26.9 | 26.9 | 26.9 | 26.9 |
| all | 196.4 | 101.5 | 59.7 | 40.9 |

- **Each file once:** in `sounds/sym/`, by the packer, lines rewritten. The sets on disk stay as they are. In SYM's sets the same name is always
  the same file (checked in `mods_10b`). An `se` line may name several files: each one has to be rewritten, not the first alone.
- **Beds as one turn:** `BED_SECONDS` in `sym_sound.py` repeats a bed's loop to fill 60 s; the turns are equal, sample for
  sample. Windows goes on from a looped `.wav`'s end to its top without a gap, so one turn is the same sound there. The Switch
  has none either (read by hctp-audio, not measured). **Android has a gap at every turn, today too:** it closes the file and opens it again. With
  one turn it would come many times as often. So the beds stay at 60 s until Android rewinds (some 10 to 15 lines in
  `src/music.cpp`, not written, needs a hearing on a phone). Then: `BED_SECONDS = 0`. The turn written is the last of four, so a steady one.
- **Not done, by the user's rule (no loss of quality, no new decoder):** a lower rate, more compressed songs, FLAC.
