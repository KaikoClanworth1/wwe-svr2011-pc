# 30. Room audio: music, background sound, place sounds

How a room mod gets its own music, a background sound for each room, and sounds that come from a place in the room.

Words used here:

- **Room mod**: a backstage mod with a row of its own (`docs/BACKSTAGE_MODS.md`) and a file `hctp.txt` beside its `manifest.txt`.
- **World**: a room mod that holds several rooms joined by doors.
- **HCTP**: *SmackDown! Here Comes the Pain* (PS2), the game the first rooms came from.
- **Bed**: a long loop that plays for as long as you are in a room (wind, traffic, a crowd far away).
- **Place sound**: a short sound made at a point in the room. It gets quieter with distance from the camera.
- **SE number**: the number of a place sound. The numbers are HCTP's own.
- **Variant**: a second number for a version of the same sound, for example another material. 0 is the normal one.
- **Act**: a numbered motion of a wrestler or an object. **Act frame**: its clock, 30 a second. The game does two updates per act frame.
- **Voice**: one sound that is playing. The port has 16 voices for all sounds it plays from files.
- **LUFS**: a measure of how loud something sounds. Closer to 0 is louder.
- **[G]**: a guess.

## 1. What it adds

In a normal backstage match SvR 2011 plays its menu songs and one garage sound. A room mod can now have:

- **Its own music**: up to 16 songs, shuffled. The song goes on through doors. The game's own music is muted meanwhile.
- **A bed for each room**, with more loops on top if wanted (the fountain's water is one). It changes when you go through a door.
- **Place sounds**, started by a frame of an act (a push, a footstep, a crash) or by the room's code (an engine, breaking glass).
- **Sounds that move**, such as an engine that follows its vehicle.
- **The player's own volume settings**: music follows the MUSIC setting, everything else the SFX setting. A change is heard within about a second.
- **The right behaviour at pauses, doors, restarts and the end of the match.**

## 2. How it was done

### 2.1 Where the sounds came from

| Sound | On the HCTP disc | In the mod |
|---|---|---|
| Music | `BGM/BGM001.AFS`, entries 0-15: CRI ADX, 48 kHz stereo | `bgm00.mp3` to `bgm15.mp3`, 192 kbit/s |
| Beds | `BGM/BG_ENV.AFS`, entry 10 + (room - 30) for rooms 30-35, entry 1 for room 36: CRI ADX, 24 kHz, with loop points | `audio/amb<room>.wav`, 16-bit, only the part between the loop points |
| Fountain water (room 35) | a short note sequence in `PAC/SOUND.PAC`, bank `B8B5` | `audio/amb35_water.wav`, a 96 s loop |
| Place sounds | `PAC/SOUND.PAC`: a bank per room (`B330` to `B334`) and a general one (`BK2B`), Sony HD/BD | `sounds/r<room>_se<SE>_<variant>.wav`, mono, at the sample's own rate |

A modder with their own sound files needs none of this. The game only sees MP3 and WAV files and a few lines of text.

### 2.2 The tools

The room converter `tools/backstage_port.py` does all of it as its last step (`hctp_audio`) and adds the lines to `hctp.txt`. The parts also run alone, from `port/tools/hctp`:

```
py hctp_music.py <disc> music <shared folder> [--vgmstream exe]
py hctp_music.py <disc> amb <room> <mod folder> [--music <shared folder>] [--vgmstream exe]
py hctp_music.py <disc> cheer <mod folder> --music <shared folder>      (the winner's scene's cheer alone)
py hctp_se.py <disc> <room> <out folder> <se>[.<variant>] ...
```

- `hctp_music.py` makes the music and the beds. Started alone, it does not make room 35's water; the room converter does.
- `hctp_se.py` makes place sounds.
- `act_se.py` has no command line. It reads the acts in the finished mod, looks up the sound keys in the original motions, writes the `actse` and `se` lines and asks `hctp_se.py` for each file.
- `bank_check.py` checks at the end that every sound file named in `hctp.txt` exists.
- `vgmstream-cli` decodes ADX and `ffmpeg` encodes. The Mod Maker has both. Without `vgmstream-cli` the room is still built, but gets no music, beds or place sounds.
- Settings: `SVR2011_VGMSTREAM` (path of the decoder), `HCTP_DOOR_SE=off` (writes `doorse=off`), `HCTP_ROOM36_BED=fountain` (room 36 gets room 35's bed and water).

### 2.3 Levels

- The 16 songs measured -8.7 to -11.2 LUFS. All get **one** gain, which puts their average at -24 LUFS. One gain keeps the differences between songs.
- The beds get the same gain, so the balance between music and beds stays as it was.
- Place sounds keep their file level. The game code turns them down by a fixed amount (x 0.254, about -12 dB).
- With distance, a place sound is at full level up to 200 units from the camera and silent from 2000. In between it is `1 - sin(d / 2000 x 90 degrees)`. Height is ignored.

At exactly 200 units the level drops at once from 1 to about 0.84. That is how the curve is in HCTP.

### 2.4 The game code

All of it is in `port/src/hctp/audio.cpp`, unless another file is named.

| Function | What it does |
|---|---|
| `AudioLoad` | reads the audio lines of `hctp.txt` when the room loads |
| `UpdateAudio` | runs every update: next song, bed of the current room, doors, pause, volume settings |
| `AudioDoor` | starts the bed's 0.8 s fade when a door scene goes dark (called from `doorscene.cpp`) |
| `AudioStop` | stops everything when the room unloads or the match restarts |
| `AudioEvent` | listens to the game's own sound events: pause, resume, music stop |
| `PlaySe`, `SeMove`, `StopSe` | start, move and stop a place sound |
| `ActSounds` | plays the sound keys an act has just passed (called from `act.cpp` for wrestlers and `objects.cpp` for objects) |
| `SoundEar` | gets the camera's place, which is where the listener stands (called from `camera.cpp`) |
| `HctpDropsSound` | keeps the game's `Play_Backstage_Ambient_*` sounds out of the room |

- `HctpDropsSound` is called by the hook on `sub_82BEC030`, through which the game posts every sound event by name (`superstar_mods.cpp`).
- The files play through `HostSoundStart` and its sister functions in `src/music.cpp`, the same player media mods use.
- `JukeboxHold` in `src/jukebox.cpp` mutes the game's own music and lets it go again.
- The match's frame counter is at `0x82E3CD0C`. The volume settings are floats at `*(0x82EC4C18) + 36`: +0 music, +8 SFX.

### 2.5 What happens when

| Moment | Music | Bed |
|---|---|---|
| Room has loaded (30 updates) | a shuffled song starts, the game's music is muted | the room's loops start |
| Song ends | the next one starts | goes on |
| Door scene | goes on | fades in 0.8 s; the new room's bed starts when that room is there |
| Pause menu | pauses | pauses |
| Restart | stops; a new shuffle starts | starts again |
| Result of the match | goes on | goes on |
| Logo wipe after the match | fades in 0.5 s | fades in 0.5 s |
| Room unloads | stops, the game's music comes back | stops |

The shuffle keeps songs 0-3 and 4-15 apart: the first four songs you hear are always from 0-3. After the last song the same order starts again.

### 2.6 Traps we hit

| What went wrong | Cause | What to do |
|---|---|---|
| The music cut out at the end of the match | The match's frame counter stops at the pin while the wrestlers still move. The code took that for a pause. | A pause now also needs the game's own pause event. Never read "the counter stands" as "paused". |
| Two songs at once | The game starts a menu song about 2 s after the room's music. The first test log left out frame 0, where it is posted. | Mute it with `JukeboxHold`. Swallowing the event broke the game's music state. |
| Beds stayed quieter than planned | A voice's level stops at 1.0. `vol=1.85` was accepted and played as 1.0. | What is above 1 is now added as gain when the file starts. A loud file can distort, so making the file louder with care is still better. |
| The fountain was far too loud and pulsed | Two note levels were swapped, and loops under a second long are heard as a beat. | Use long loops. The water is now 96 s, laid from crossfaded pieces. |
| A short silence at each loop end | The player lets the file run out and opens it again. | Potential fix: a looped `.wav` (16-bit) goes on from its top inside the running voice, on Windows, Android and Switch. So make the file seamless. |
| Hundreds of sounds in seconds, others lost | An act was held near its end and fired its keys at every update, or a caller fired every update. | The same key is played at most once per 0.4 s in one place, the same sound once per 0.25 s. |
| Place sounds 12 dB too loud | They were played at full level beside music that had been turned down. | The fixed x 0.254. |
| A door's shutting sound never came | Its key was one frame after the room switch. | In a door scene SE 102 is brought forward to frame 92. |

### 2.7 Sounds by floor

- Each collision face has an attribute. Its second byte is the floor's material: 1 plain, 2 wood or grating, 6 wet, 9 metal. 0 or 255 counts as 1.
- The game keeps the byte of the face a wrestler touches in his own data (+462). `Material` in `audio.cpp` reads it there.
- An act's sound plays in that variant. If the room has no `se` line for it, variant 0 plays. Objects always use 1.
- SE 11 to 16 are falls on the ring mat. In a room they play as SE 33, the fall on a hard floor.
- `act_sounds` in `hctp_se.py` tells the converter which variants a room needs.
- SE 109, 110, 111, 138, 140, 154, 157 and 33 variant 5 play at full level from anywhere when the room's code starts them. That is a fixed list (`Everywhere`).

### 2.8 Weapon sounds

- The game names a weapon's sounds from a fixed list of weapon ids. Weapon mods have ids from 160 up, which are not in it. So they made no hit or landing sound. Since 23 December (main, 4e07546c) the game asks for them as the weapon in the mod's `sounds=`, or else its `like=` [read in the code, not checked by ear].
- For the rooms' weapons, `WeaponSound` in `audio.cpp` steps in at `sub_825E69C0`, which every weapon sound passes, and plays the two sounds of the `wepse` line.
- The landing sound plays once per fall. Later bounces within a second are left out.
- `weapon_lines` in `hctp_se.py` writes the lines and the samples.
- This works only in a room mod. A weapon without a `wepse` line, and every weapon outside such a room, sounds as its `sounds=` or `like=` weapon.
- The game also has numbered sounds per weapon (a flying hit, landing from a throw, breaking) that may not pass this function. If so, a thrown weapon with a `wepse` line sounds twice. To be checked in a test log.

## 3. What is in the mod

### 3.1 Files

| File | What |
|---|---|
| `hctp.txt` | all audio lines |
| `audio/*.wav` | the beds. About 5 to 8 MB each, the water 6 MB |
| `sounds/*.wav` | place sounds. About 0.5 to 2 MB for a room |
| `../_hctp_music/bgm00.mp3` to `bgm15.mp3` | the music, in one folder shared by all the rooms, beside the mod folders. 49 MB |
| `../_hctp_music/music.txt` | a note for the converter: `tracks`, `groups`, `gain`, `lufs`. **The game does not read it** |

The folder names `audio` and `sounds` are only our habit. The lines name the files, so any folder works.

File types:

- Music must be MP3, because the names are fixed.
- Beds should be WAV. The code reads the length from the WAV header, for its log lines only. On Windows MP3, M4A, AAC, WMA and FLAC should play too [G, not tried here].
- Place sounds: WAV was used. The other types should play too [G].

### 3.2 Keys in `hctp.txt`

One line per entry, values separated by spaces. **Paths can't contain spaces.** Paths are relative to the mod folder. Unknown lines are ignored.

| Line | Values | Range and default |
|---|---|---|
| `music <folder> vol=<v>` | folder with `bgm00.mp3` to `bgm15.mp3`; level | `vol` 0 to 2, default 1. Above 1 the file itself is made louder. The last `music` line counts. No line: no room music, and the game's own music plays |
| `musicecho <room> <folder> vol=<v>` | a room; a folder inside the music folder with a second file per song, same names; level | The song's echo alone, at full strength. It is played along with the song. `vol` 0 to 1 is the room's strength (HCTP: 0.03 to 0.2). Use the song's sample rate. No line: no echo on the music |
| `amb <room> <file> vol=<v>` | room number; loop; level | `vol` 0 to 2, default 1. Above 1 the file itself is made louder. The first line of a room is its bed, further lines play on top. Room 0: the cheer of the winner's scene after a match |
| `se <room> <se> <variant> <file>` | room number; SE number; variant; file | whole numbers. If a variant has no line, variant 0 is played. No line at all: silent |
| `actse <act> <frame> <se> <variant>` | act number in the mod; act frame; SE number; variant | whole numbers. As many lines per act as wanted. They count in every room of a world. The variant is read but not used: the floor decides it (section 2.7) |
| `wepse <weapon> <hit se> <drop se> [<break se>] [steps]` | a weapon of `_hctp_weapons` by its folder, or one of the game's own by its number; the sound when it hits a man; the sound when it lands; the sound when it breaks; `steps`: a man walking with it is heard | whole numbers, the last two in any order. No break number: breaking is silent. The number of a game weapon, the break sound and `steps` need a build after 48. No line: it sounds as its `sounds=` or `like=` weapon, see section 2.8 |
| `doorse=on` or `doorse=off` | sounds of the exit act in a door scene | default on. Written without spaces |
| `floorse=on` or `floorse=off` | on: SvR 2011's own steps and falls sound as HCTP's in the room (walking silent, running and other steps SE 2, big steps 3, falls 33, by floor material) | default on. Needs `se` lines 2 and 33 for the room, else SvR 2011's own stay. Written without spaces |
| `sound <se> <file>` | an older kind of place sound | still read, but no code plays it any more. Don't use it |

Examples:

```
music ../_hctp_music vol=0.875
amb 35 audio/amb35.wav vol=1.00
amb 35 audio/amb35_water.wav vol=0.67
se 33 154 0 sounds/r33_se154_0.wav
actse 12632 65 115 0
doorse=on
```

`vol=` has to come straight after the file or folder. The room number is the one in the world's `room` line, or `hctp=` in `manifest.txt` for a single room.

The converter writes `music` with `vol=0.875`, and `vol=1.470` for room 36 alone, which is HCTP's level for its arenas. A world has one music level for all its rooms.

If a bed's file or the music folder is missing, the game writes a warning to its log and plays on without it. A missing place sound gives no warning at load.

## 4. What is data and what is still hard-coded

Already data: which files play, their levels, the bed per room, the place sounds per room, and which act frame plays which sound.

Still in the code:

| In the code | Where | What it should become |
|---|---|---|
| Song names `bgm00.mp3` to `bgm15.mp3`, and 16 songs | `NextTrack`, `Shuffle` | a list of files, any names and types |
| Shuffle groups 0-3 and 4-15 | `Shuffle` | a key, or the folder's `music.txt`, or simply one group |
| The bank check asks for all 16 songs and `music.txt` | `bank_check.py` | check only the songs named |
| Fades 0.8 s (door) and 0.5 s (match end) | `kFadeSeconds`, `kEndFade` | keys, with these as defaults |
| Place sound level 0.254, distances 200 and 2000 | `kSeLevel`, `Near` | `vol=`, `near=`, `far=` on the `se` line |
| Which sounds play at full level from anywhere | `Everywhere` | a word on the `se` line |
| HCTP's materials per room and weapon sounds | `hctp_se.py`: `FLOOR_MATERIALS`, `WEAPON_SE` | read from the mod's collision and the weapon's manifest |
| Which exit acts sound in a door scene: only those with an SE 101 key | `ActSounds` | a mark on the door or the act |
| SE 102 brought to frame 92 in a door scene | `kShutBefore` | the right frame in the `actse` line |
| Which acts and sounds the converter looks for | `act_se.py`: `CODE_SE`, `CAR_OBJ_ACTS`, `H3`, `OBJ_H3` | not needed for a modder's own sounds |
| Sounds started by room code | see below | a sound field on the object or event |

Sounds started by code, each with its SE number written in:

| SE | What | File |
|---|---|---|
| 162 | steam jet | `room30.cpp` |
| 33 variant 5, 111 | car hit, car crushed | `room31.cpp` |
| 150 | forklift engine, a moving loop | `room31.cpp` |
| 148 (`0x94`) | bike engine, a moving loop | `rides.cpp` |
| 32 | the shopping cart rams a man | `rides.cpp` |
| 138 | sandbag | `room32.cpp` |
| 109 | taxi explosion | `room33.cpp` |
| 154 | shop window | `room33.cpp` |
| 159 | helicopter, a moving loop | `room33.cpp` |

A modder can already change how these sound, by pointing the `se` line of that room and number at another file. They can't yet put such a sound on an object of their own.

Not possible yet: a loop that stands at a fixed place (a radio, a fire). `PlaySe` can do it, but no line in `hctp.txt` starts one. A line such as `loopse <room> <se> <x> <y> <z>` would be a small job.

## 5. How it fits a `.svrmod`

### 5.1 The package

A `.svrmod` is a zip of one mod folder. The launcher unpacks it into `Mods/Backstage/<id>/` and nowhere else. `audio/` and `sounds/` travel in it as they are.

**The shared music folder does not fit.** `../_hctp_music` lies outside the mod folder, so the package can't carry it. There are two ways:

1. **For a modder's own music: put the songs inside the mod**, for example in `music/`, with the line `music music vol=1`. The game reads this today, because the folder is relative to the mod. Nobody has run it.
2. **For the converted HCTP rooms: the Mod Maker makes the shared folder on the player's machine**, once, from the player's own disc, and puts it in `Mods/Backstage/_hctp_music`. The game's list of rooms skips it, because it has no `arena.pac`.

**Never put sounds converted from a game disc in a package that is shared, in a release or online.** The rooms built from HCTP hold such sounds, so those mods are made at home and stay there.

### 5.2 What the Mod Maker should ask

- **Music**: a list of songs with add, remove and play; one level for all. Until the names are free, it writes them as `bgm00.mp3` and up, as MP3.
- **For each room**: a bed, further loops on top, a level for each. A play button that repeats the loop, so a bad joint is heard.
- **Place sounds**: a table of SE number, variant, file. Names would help more than numbers ("push", "glass").
- **Act sounds**: pick an act, scrub through its motion, drop a sound on a frame.
- **Door sounds**: on or off.
- Numbers for new sounds: use some that HCTP doesn't use, for example from 200 up. HCTP's room sounds are 100-162, its general ones 1-87, and 319 is the water. Nothing in the code limits the number.

With fewer than 16 songs the game plays those it finds. Their numbers still matter: 0-3 are always played first.

### 5.3 What it can do and check before packing

- Level the songs together to -24 LUFS with one gain, and give the beds a level under them. HCTP's room 35 bed measured -39 LUFS, its water -43, the music as played about -25. Those are good targets.
- Warn about `vol` above 1. It makes the file louder, so a loud song can distort.
- Warn about beds shorter than about 20 seconds. We use 50 to 96 s.
- Every file named exists, no spaces in paths, every `amb` and `se` room number is a room of the mod.
- Every `actse` act exists in the mod and its frame is inside the act.
- Every `actse` sound has an `se` line in at least one room. Without one it is silent, which may be meant.

### 5.4 Limits

- **16 voices** in all for everything the port plays from files. Music takes 1, each bed or layer 1, each engine 1. If none is free, a new sound is not played. Media mods share them.
- A player for a voice is made the first time it is needed and then kept, so many sounds at once cost some memory for the rest of the session.
- No limit in the code on the number of `se`, `actse` or `amb` lines. The biggest world has 136, 238 and 5.
- Sizes of our sets: a single room 6 to 16 MB of sound, the biggest world 38 MB, the music 49 MB. The files are read from disk as they play. They do not use the game's own memory heaps.
- Sounds are not placed left or right, only louder or quieter.
- **Echo is part of the files.** The player has none of its own. Songs are the exception: their echo is a second file (`musicecho`), because a song goes on into rooms with another echo. Our converter writes each room's sounds and beds with that room's echo in them, as strong as HCTP has it. SvR 2011's own sounds (voices, crowd, hits) get theirs while they play: the game reads the echo's numbers from `chip.txt` in the folder a `musicecho` line names, and takes the strength from that line. Without `chip.txt` they stay dry. In your own mod, put the echo into your WAV files: a sound that plays once needs its tail in the file, a loop needs the tail folded back into its start.

### 5.5 With other mods and online

- Only the room that is being played is heard, so two room mods don't disturb each other.
- **Media mods**: a pack that replaces the menu music plays it itself, outside the game's music player. Whether it is muted in a room is not tested.
- **MY MUSIC** songs of the jukebox are held back in the room and come back after the match.
- **Online**: sound changes nothing in the match. It has its own random numbers, so each player may hear another song. Sound files are left out of the check that compares two players' mods. `hctp.txt` is part of it, so a changed level counts as another version of the mod.
- **Sending mods to players who join**: today the game loads such copies of superstar mods only. If room mods are added, two things matter. MP3, WAV, M4A and OGG are allowed file types; FLAC, AAC and WMA are not (`modmaker/svrfmt/mod_travel.cpp`). And rooms made from a game disc must be kept out, because their sounds would be sent too.
- **Backstage mods are switched off in normal versions of the port** (`BackstageModsOff` in `src/no_mods.h`). Until that changes, a room mod can be installed but does not play.

## 6. State

"Seen in the log" means a hidden, muted test: the right thing was started at the right time, but nobody listened. "The user" is the port's owner, in normal matches.

| What | State |
|---|---|
| Music starts once, goes to the next song | seen in the log in all rooms; heard by the user in play. Level not judged yet |
| The game's own music muted in the room, back after the match | seen in the log and in the measured sound level |
| Beds, their loops, the change at a door | seen in the log; heard by the user in play |
| Pause and resume | seen in the log of the user's own match, in the version before the match-end change. To be run again |
| Fountain water, new version | potential fix. The old one was reported as strange and too loud; the new one has not been heard |
| Room 36 with HCTP's crowd bed | converted, not heard |
| Music and bed going on under the result, 0.5 s fade at the wipe | potential fix. Compiled only, never run |
| Place sounds of the acts (locker, TV, toilet, racks, wall, drums, crates, shutter, sandbag) | seen in the logs of the user's own matches, builds 37 and 40, no test aid. How they sound has not been judged one by one |
| Door sounds (101, 102) | seen in the logs of the user's own matches. The quieter level was chosen by the user |
| Forklift and bike engine | start and stop in the logs of the user's own match and of played tests |
| Taxi sounds (107, 109, 110) and the shop window (154) | written; not in any log of 22 and 23 December |
| Extinguisher (157) | converted, not started by any code |
| The game's garage sound kept out | seen in the log of a user's match |
| Step and fall sounds by floor material | potential. Code written; the samples come with the next converted set. The same for wet steps in room 36's water (standing or walking in it; falls there mostly stay dry, as in HCTP) |
| Full level from anywhere for car, glass, wall, sandbag and taxi sounds | potential. Compiled only |
| Room 36's music at HCTP's level | potential. Compiled only |
| Hit and landing sounds of the rooms' weapons | potential. Compiled only; the lines come with the next converted set |
| Echo per room, as HCTP has, in place sounds and beds | potential. In the converter, measured, not heard; comes with the next converted set |
| Echo on the music | potential. Written, files checked, never run in the game or heard; needs build 46 and the converted set after `mods_b45` |
| Echo on the game's own sounds | potential. Written and measured outside the game; needs a build with it and a converted set with `chip.txt` |
| Gap at the loop end (beds, engines) | potential fix, all systems. Tested with the player code alone, not on a phone or console |
| Songs inside the mod folder | should work from the code; a test package with songs and echoes was built and read back. Never run in the game |
| The winner's scene with the winner's music, which HCTP plays after a backstage match | the sound is written (his theme in this game, looped, and HCTP's cheer from the `amb 0` line; both fade as the scene ends), not played yet. It needs the scene itself, which SvR 2011 does not have here |
