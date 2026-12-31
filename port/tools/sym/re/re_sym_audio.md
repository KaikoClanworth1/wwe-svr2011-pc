# SYM audio: containers, which sound plays where, and what the port needs (23 Dec 2026)

SYM = SmackDown! Shut Your Mouth, PS2, `SLES_512.83`. Marks: **[C]** read in the program, **[D]** read in the disc's data,
**[L]** likely, not proved. Stage n = port room n + 100. HCTP's side is in `port/tools/hctp/re/re_audio.md`.
Tools: `../sym_music.py`, `../sym_sound.py`.

## 1. Music

**Files [D]: different from HCTP** (HCTP: CRI ADX in one AFS). `ADS/BGMn/BGMnnn.ADS`, Sony ADS: `SShd`, u32 size 24, codec 0x10
(PS-ADPCM), rate 44100, 2 channels, interleave, loop start, loop end (samples); then `SSbd`, u32 size, data. vgmstream reads it.

**Track table [D]:** `PAC/SE.PAC` group `BGM` entry `DATA`: u32 count (134), rows of 0x60: name (0x40), title (0x18), volume at +0x58
(100 for all of ours), loop flag at +0x5c. Tracks 5-11 are "Match BGM 1" to "7"; all loop. Songs 5-10 loop from sample 0.

**Which song [C], `SetBackGroundMusic` 0x20e480:**

- Music option off (`g_common+0x254ee` = 0): none. A song chosen in the options (`+0x254ed` = n, not 0): song n + 4.
- Default: by chance, cumulative table 0x399310 = 10 25 45 65 85 100, so song 5: 10 %, 6: 15 %, 7, 8, 9: 20 % each, 10: 15 %.
  Song 11 only by the option. Season: 5 + (random % 6).
- Kept in `g_common+0x4a663`: **one song, looped, for the whole match, the same in every room.** HCTP plays 16 songs one after the other.

**At a door [C], `CMoveStage::Action` 0x14c040:** from update 120 the music fades over 60 updates; the new stage's set-up stops all
sound, starts the bed, then plays the same song **from its beginning**. HCTP's music goes on through a door.

**On Station's train [C], `CGmMoveStage::Action` 0x29af10:** the same call as at a door, `StopBGMFadeOut(0, 60)`, at update 360 of the
departure (its camera's start, 60, + 300). It ends by asking for the new stage as a door does (gp-0x7aa8, -0x7aa0), so the song starts from its
beginning in Times Square [L: same request, the set-up was read for the door]. With `g_common+0x4a6e1` = 1 the camera starts at once and
the fade is at 299; what sets that byte was not read. Between fade and arrival no music, about 5 s.

## 2. Levels

- Options 0-3 pick 0, 5, 10, 15 from the volume table (k x 0x400, at most 0x3fff); music and sounds both default to 2 = 0x2800 [C].
  Both have the same scale, so SYM's balance is that of its files [L: the driver's own scaling of the two was not read].
- **No distance [C]:** `GameSE` 0x1d5420 -> `CallSE` 0x1d5650 -> `PlaySE` 0x1c37f0 pass no position. Every sound is at full level from
  anywhere. HCTP fades them from 200 to 2000 units.

## 3. SE.PAC

A DPAC, as HCTP's `SOUND.PAC` is not (its reader is `hctp_unpack.dpac`; pad the header with 64 zero bytes). Group `SND`: `BLT ` and
banks `BK0 ` to `BK18` (names of 4 characters, filled with spaces).

**A bank [D]** is a PAC of 3: 0 HD (chunks as HCTP's), 1 BD (PS-ADPCM), 2 a PAC of Sony SQ sequences. **The difference from HCTP:** a
sound is a sequence (often several notes on several programs), not one program, so it has to be played, not copied out.

**HD offsets.** Program: u32 split offset, +4 splits, +5 split size, +6 volume, +7 pan, +8 transpose, +9 detune. Split (20 bytes): u16 set,
+2 low note, +4 high note, +16 volume, +17 pan, +18 transpose, +19 detune. Set: +3 count, +4 u16 samples. Sample: u16 VAG, +2 / +4
velocity range, +11 base note, +12 detune, +13 pan, +16 volume, +18 ADSR 1, +20 ADSR 2 [D for those that vary; ADSR, detune and pan L].

**SQ [D].** Chunk `IECSidiM`: ticks per quarter (480) at +0x18, events from +0x1a. As MIDI with running status, except: note off has one data
byte, and **bit 7 set on an event's last data byte means the next event follows at once, with no delta byte**. Loop: controller 99 = 0
is the start, controller 99 = 1 the end. `ff 51 03` tempo, `ff 2f` end.

**BLT [D+C]**, 209 rows of 48 bytes, `<HHhH2I16H`: SE number, first sequence, bank, mask of floor materials, 16 x 4 bits place types per
material, then per material 4 bits per place type: which random picks exist.

- Row (`GetBankDef` 0x1d5720): the first with that SE whose bank is loaded. Material missing: material 0, or silence when 0 is missing
  too. Place type missing: type 0, or silence.
- Sequence (`GetSearchSE` 0x1d5900): first + the picks of all cells before (material by material, place type by place type) + a random
  one of the cell's own.
- Place type (`effectType` 0x397560): stages 22 24 34 36 = 3; 25 27 = 2; 23 26 28 29 = 1; the rest 0.
- **The pick [C]:** `rand() & 3`; an empty place goes on to the next that is filled, round again. Picks are always filled from the first [D], so of three the
  first has 2 chances in 4, of two 3 in 4. SE 0 has no sound on any floor of stages 20-38 [D]: 22 and 24 are silent for a man there.
- `ChangeSE` 0x1d5c00: with a material other than 0, SE 11-16 become 33, and 22 and 24 become 0.

**Floor material [C], `GameSE`:** byte 1 of the touched face's attribute (man +0x175); in the Boiler Room 9 for a man dashing on the stairs
(-60, -60 to -10, 30); if none: 10 in the snow stages 34 and 36, else man +0x166 = 1 outside an arena. On the faces [D]: 2 in stages
27, 28, 29; 9 in 29; no other. An object's own act plays in material 0.

**Banks loaded in a match [C], `BlockSeqLoad` 0x1c45a0:** 0, 2, 11 always (3 with some rules); stages 20 22 24 26 34 36 38: 14 and 4 (38 also
17); 25 27 30 31 32 33 37: 15 and 5; 23 28 29: 16 and 6; 21 and 35: none. A sound whose bank is not loaded is silent, so these keys of
SYM's own acts are silent there: 46 (first key of an exit act) everywhere, 131 in 24 and 36, 50 in 26, 129 in 28, and the brake 203
outside stage 38. The tool leaves them out on purpose.

## 4. Beds and timed sounds [C]: the `EnvSE` classes, made again at every stage set-up

"every N" counts updates (60 a second) from the set-up; the first is at N.

| stages | bed | timed |
|---|---|---|
| 20 Corridor | 173 | |
| 22 Plaza, 24 Times Square, 34, 36, 38 | 173 | 185 every 3600, 186 every 1200, 192 every 4500 |
| 26 Parking | 173 | 186 every 3600 |
| 25 The World | 175 | 197 every 2400 |
| 32 VIP Room, 33 Locker Room, 30, 31, 37 | 175 | |
| 29 Boiler Room | 178 | 115 every 900 |
| 23 Station | 180 | the train, below |
| 27 Stock Room | none | 194 loops while the sprinkler runs, 195 while the alarm is on |
| 28 Outside Corridor, 35, 21 | none | |

- **Train** (`CTrainGimmick::MyAction` 0x2935b0 sets the state): 1 -> loop 188; 2 -> stop 188, play 189; 3 -> 191. 190 is a key of an object act.
- **Vehicles:** bike 107, 162, 167; car 106 (start), 107, 203 (brake). **Shutter:** 99. **Weapons:** a drop and a hit sound each
  (`GetSE_Drop`, man +0x37c), 77 for one weapon event. **Particle effects** can start a sound from their own parameters (+0x78).

## 5. Act sounds

- Motion event op 192, as HCTP. The track's record sizes differ (`re_sym_world.md` 6).
- In a stage's `50102` bank y is the object's number, not the actor.
- The exit acts 15900-15919 are in `MOT/TAG` (and `ADV`): 101 when the leaf opens, 102 when it shuts, 1 (walking) or 2 (running) per step.
- **They are heard [C]:** HCTP mutes act sounds during a room change; SYM's `GameSE` has no such test. Hence `doorse=on`.

### Steps and falls: SYM's rule is HCTP's, so `floorse` stays on (24 Dec)

- **Walking is silent [D]:** acts 70-77, both versions of each, have no key 192. **No code plays a step [C]:** of all callers of `GameSE`, only the
  motion keys (`CCharMotion::SetKey`) can; the others are hits, throws, weapons, referee, rooms.
- **Running [D]:** SE 2 twice a turn (acts 50 and 51), also with a weapon (15070, 13 of its 28 versions).
- **Falls [D+C]:** the acts carry SE 11-16, which `ChangeSE` turns into 33 on every floor but the ring.
- **Where the shared code differs from SYM:** an armed walk (15030-15060) has SE 2 twice a turn for weapon classes 3 (folding chair, lid, iron plate), 6 (ladder) and 11 (table), and
  our code keeps every walk silent. Small steps in other acts (turns, stops) are often SE 1 on the disc; our code plays 2 for all of them.
- **Not twice [C, read in sym-merge-hctp 9ab0fd5f]:** `FloorSounds` skips a man whose act has `actse` lines, and is silent during a door scene; 2011's own
  step is taken away before that. With `floorse=off` 2011's own steps would come back, on the walk too.

### The foam hands' own stands (27 Dec)

Act 15020, class 1 in `MOT/TAG` [D]: hand 66 (y 200, 146 frames) SE 48 at 37, 58, 80; hand 161 (y 212, 108 frames) SE 1 at 40, 64; the other seven have no key.
- **SE 48 is silent backstage [C+D]:** its only row is in bank 8. A match (`GameSEBankLoad`, mode 2) loads bank 8 for stages 0-17 only, `PlaySE` 0x1c38f0 plays nothing
  without the bank, and `ReleaseSound` empties all banks as a scene ends (its callers: entrance, season, game). In an arena it would sound.
- **SE 1 is heard**, and every set has it for that room's floors.
- **Hand 161's clip begins at the disc's frame 8:** SYM's round goes back to 8 (0-7 are the way in). So its sounds are at the clip's 32 and 56, every 99 frames (3.3 s).
- For the later set: the actsrc row `20424 m/TAG.bin 15020 1 212 8`; the last column is the disc's frame the clip begins at, `sym_sound.py` takes it off each key and leaves
  out those before it: `actse 20424 32 1 0`, `actse 20424 56 1 0`. Hand 66 needs no row. The core's part (`ActSounds` with the motion's number, his act stays 20400) is
  7dbbea17 on hctp-full-fix, first in exe_m17 (sym-weapons). Not shown in a game yet.

### The winner's scene after the match (29 Dec)

- **SYM plays a cheer of its own there [C+D]:** `DoramockEventView::FirstProcess` 0x351188 calls `GameSE(no man, SE 56)` once as the scene starts (so does the
  entrance, 0x3014ec). SE 56 is only in bank 8: sequence 36, stereo, a loop. It ends with the scene
  (`StopSoundAll`, 0x3509a8).
- **After a backstage match too:** `DispWinPose` 0x13c164 puts an arena in the stage's place when the match was not in one, then runs the scene. `SetupSound(7)` loads
  banks 0, 2, 8 and 11.
- The music with it is the winner's own (`PlayBGM`, 0x351070 for a team, 0x3510c0 and 0x35112c else).
- **How it ends [C]:** no fade of its own. At the scene's last 60 updates (0x3512e0: frame + 60 past the last one, or a button) the picture fades out over 60 updates
  (SetFadeState) and the theme with it (StopBGMFadeOut 60), the crowd stays as loud as it was; 60 updates on, at black, `StopAllSE` cuts it dead (0x351498). The theme's
  fade and this StopAllSE only if the event's +0x2c is 2 (the theme's also on cancel); else the crowd ends with `StopSoundAll` as the scene is taken down (0x3509a8).
  Ours in main b299607a: the cheer fades 1.5 s with the theme.
- In the mod: `audio/winner_cheer.wav`, one turn, at the beds' level, and `amb 0 audio/winner_cheer.wav vol=1.00` (read by hctp-audio's audio-winner.patch, for m35;
  an older build doesn't use the line). `sym_sound.py <disc> <mod> --cheer` adds only these two to a finished mod.

### Weapons (25 Dec)

`WPON/PROP` (`M.PAC`), as HCTP's: {weapon x 10, class, hit SE, drop SE, hit balls} [D]. Read from the player's disc at every conversion.

| weapon | hit | drop | HCTP's, where it has the weapon |
|---|---|---|---|
| chair 4, lid 8, can 9 | 84 | 79 | the same |
| steel sheet 149 | 84 | 79 | |
| table 5 | 86 | 77 | |
| bat 7 | 9 (3 picks) | 72 | 83 / 72 |
| kendo stick 150 | 9 (3 picks) | 76 | |
| sledgehammer 102 | 80 | 80 | 80 / 74 |
| lead pipe 148 | 80 | 78 | the same |
| extinguisher 13 | 74 | 74 | 74 / 158 |
| nine foam hands | 76 | 76 | |
| snowball 95 | 123 | 123 | |
| shopping cart 10 | 85 | 85 | 32 / 0 (hctp-audio) |

SE numbers are each game's own list: the same number need not be the same recording.

- **Hit [C]:** `CWpAtari::Ateta` 0x1780c0 puts `GetSE_Hit` in the man (+0x37c); `SetDamage` 0x1632e0 (and `CCharAtari::Ateta` 0x163a08) plays it with his
  floor. **Drop [C]:** `CWeapon::ExAction` 0x177460 plays `GetSE_Drop` once, material 0. These samples are the same on every floor.
- **Break: SYM has no such sound for any weapon [C].** `BreakSE` 0x139940 is the referee's rope break call. `CWeaponEvent` 0x17a6f0 (SE 77) splits weapon 32,
  the ring steps, in two. The chair bends without a sound of its own (`CWeaponChairBend`). Only the table: the man who goes through it has SE 65 (with
  47, 14, 19) in his acts 15371 and 15381, class 11 [D].
- **Banks:** all in 2 and 11, so in every room, but 85 (cart) and 123 (snowball), in bank 14: rooms 120 122 124 126 134 136 138. The cart is in 124, the
  heaps in 134 and 136.
- **Lines:** the same 18 in every set, by the weapon mod's folder. None for the table and the kendo stick: they are 2011's own and keep 2011's sounds (the
  user: what 2011 has stays 2011's). The cart, a prop there, has `wepse cart 85 85`: read only by a
  build with 7a96f3b2 (in exe_m2, main cd7cb577; not played); without it the core plays 32, HCTP's number. A weapon with a line has all other events of 2011's muted, a break too.
- **Before these lines** a mod weapon was not silent: main's hook on `sub_825F6380` gives it the sounds of its `like=` weapon (`weapon_mods.cpp`), 2011's.

## 6. Converted, and what was chosen

- Everything rendered at the bank's own rate (22050, 32000 or 44100). Beds: one steady turn of the loop, repeated to at least 60 s. The step
  at the join was measured on seven loops: below the sound's own usual steps in all of them.
- One gain for all, music at -24 LUFS on average. Place sounds get 11.9 dB more, because the core plays them at 0.254.
- Timed sounds are extra `amb` loops, one period long (two with two picks), the sound ending exactly at N. So it starts its own length early,
  and random picks alternate.
- Five sounds are louder than full scale when their notes add up. They are cut where the PS2's would be [L] and written a little lower.
- Envelope slopes (decay, sustain) are not played; one sound of room 128 has one.
- The snow floor's samples are written as variant 1, because the core gives a plain floor 1.
- Weapons: `wepse` lines from the disc's own table (section 5).

## 7. Requests for the HCTP audio chat (`port/src/hctp/audio.cpp`), most useful first

1. **Songs from `music.txt`:** `tracks=6`, `weights=10 15 20 20 20 15`, `mode=one-loop`: pick one for the match by weight and loop it. Today one
   of the first four starts, evenly, and the next follows. HCTP's `music.txt` has none of these but `tracks=`: unchanged.
2. **Restart at a door**, for `mode=one-loop`: fade 1 s, then the same song from its start in the new room.
   **One call for gates and train, `AudioRestart()` (here since 05ecfc2e, its calls since f2878924: `doorscene.cpp`, `train.cpp`):** fades the song to 0 over 1 s (60 updates), stops it, starts no next one while the room is
   the same; in the new room the same file from its start. Guard: no new room after 20 s, or the trip called off = start it again there.
   Log: `hctp: music fade (stage change)`, then `hctp: music restart bgmNN.mp3 handle ..`. Called by SYM's code only: train trip at 360
   (`Trip()`, `g_train.t`), gates at update 120 of the passage. HCTP never calls it. Doesn't need request 1.
3. **No distance:** a line `sefar=off` in `hctp.txt`: every place sound at full level.
4. **Open gateways:** `doorse=all`: act sounds also at a gate whose exit act has no key 101 (walked or run through).
5. **Random picks:** an `se` line may name several files: `se 120 2 0 a.wav b.wav c.wav`. Written like that already; the core takes the first.
6. **Materials:** an object's act plays variant 0 (now a man's or 1); Boiler Room stairs 9 while dashing; SE 22 and 24 on a floor are SE 0.
7. **Loops the room code starts and stops** (SYM's hook needs them): `PlaySe(..., loop)` and `StopSe` for 188, 194, 195; the files are in the sets.
8. **Armed walk:** SE 2 at each step of a man who walks with a weapon of SYM's class 3, 6 or 11 (section 5); today silent.
   **Done, in exe_m2 (main cd7cb577), not played:** `StepSound` (`src/sym/sym_rooms.cpp`) gives SE 2 by the weapon's 2011 type (3, 6, 11). hctp-audio's word `steps` in a
   `wepse` line (4cded95b) does the same for HCTP's rooms, so our lines don't carry it. Both together would still be one step.
   For SYM: chair 4, lid 8, steel sheet 149 (class 3); the table (11) is 2011's own and has no line; the ladder (6) lies in none of our rooms. SYM has no class 16, neither weapon nor act.
   The armed run (15070) has two SE 2 in classes 0-8, 11, 13, 14 and 15, none in 9 (vehicles, never carried).
   Class numbers mean the same families as HCTP's where both were compared (0, 2, 3, 4, 11, 15), but a weapon can have moved: the
   extinguisher is class 1 in SYM and 13 in HCTP. Neither class has walk steps.

Also `port/tools/hctp/bank_check.py`: it wants `bgm00` to `bgm15`. Ask it to read `tracks=` in `music.txt`. Until then `sym_sound.check` covers
the sound half, and that one error is expected on a SYM set.

## 8. Test by log (hidden, muted). Nothing here has been run yet

Room 133 as the example:

    hctp: audio: music ...\_sym_music (1.000), 1 ambience loop(s), 36 place sound(s), <n> act(s) with sound keys, ... door sounds on
    hctp: music start bgm0[0-3].mp3 handle <0 or more>
    hctp: amb start 133 bed175.wav handle <0 or more>

- Street rooms 122, 124, 134, 136, 138: four `amb start` lines, three ending in `(layer)`: `env185_3600.mp3`, `env186_1200.mp3`,
  `env192_4500.mp3`. 126 has `env186_3600.mp3`, 125 `env197_2400.mp3`, 129 `env115_900.mp3`.
- 127 and 128 have no bed: no `amb start` line is right there.
- `hctp: se <se>.<variant> room 1NN ... handle <n>` for the acts in the room's bank (`actse` lines, written from `actsrc.txt`): leaving
  through a door leaf gives `se 101`, `se 102` and steps, `se 1`. An act sound SYM itself has no sample for writes no line.
- Steps (builds with `FloorSounds`): `hctp: floor sounds: N steps and falls in HCTP's sound, N walking steps and N others silent as in HCTP`. Walking adds no
  `se 2`; running gives `se 2.<floor>`; a fall `se 33.<floor>`. Wrong: two `se 2` or `se 33` lines for one step or fall of one man.
- Wrong: any `missing`, any `handle -1`, `music: no track in`.
- Weapons, with a set that has `wepse` lines: the `hctp: audio:` line at the start says `18 weapon(s)`. A man hit
  by the weapon: `hctp: se <hit>.0 room 1NN at (...) ... handle <0 or more>`; let go or thrown, as it lands: `hctp: se <drop>.0 ...`, once, not for every bounce.
  Example, 122: lid or can 84 then 79; pipe 80 then 78; extinguisher 74 and 74. 120: foam hand 76 and 76. 134: snowball 123 (its landing too).
- `0 weapon(s)`, or `[svr2011] weapon mods: <folder> (<id>) sounds as weapon <n>`: the lines are missing or not read; 2011's sounds play.
- With `SVR2011_TEST_SOUND_LOG=1`: the same hit must not also show 2011's `weapon_<name>_<event>`. Its `..._drop_...` may show: that log is written before
  our code takes the event away.
