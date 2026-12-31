# HCTP backstage audio: music, room ambience, place sounds (18 Dec 2026)

Marks: **[C]** read in code / data, **[L]** likely, **[G]** guess. EE addresses are SLES_520.36 (PAL).
Disc paths are the extract's (`D:\Xbox Games Ports\HCTP Extract`); the converter reads the player's disc or
extract through `discfs`. Nothing from the disc is committed: the converted files go to the mod folders only.

**Disc audio rule (coordinator / user, 18 Dec):** the music, ambience and place sounds are made at build
time from the player's own disc or extract (hctp_music.py, hctp_sound.py) into the mod folders and the shared
`Mods/Backstage/_hctp_music` folder. They are never committed and never go into a release zip.

Contents: 1 what HCTP plays · 2 the files · 3 what the port has today · 4 how the port can play it (route) ·
5 the hctp.txt lines · 6 the core spec · 7 tests · 8 open points / user decisions.

---------------------------------------------------------------------------------------------------
## 1. What HCTP plays in a backstage match

### 1.1 Entry points [C]
* `GameMainSequence::TopAction` -> `CSound::StartSeane` (0x1ae950) at match start; `~GameMainSequence` ->
  `CSound::EndSeane` (deletes the music player).
* `StartSeane`: makes the music player `CSD5BGMPlayer` (s_pInstance 0x526450) and starts it:
  `g_common+0x204` == 0 -> `PlayRandomOrder` (the playlist), else `PlayByIndex(0x27 + v)` (one chosen track,
  looped: a3 = 1). Then, on the DVD (`sce_file_get_media_type` == 2), if `IsExBGMStreamMode()`:
  `CSD5SuperStarCheer(2)` and `CSD5EnvironmentSounds(3)`, else `CSD5EnvironmentSounds(2)`.
* `CSD5EnvironmentSounds` ctor -> `StartBG_Env` (0x1adf90). The room change (`CMoveStage`, the doors) calls
  `end_background_enviromentMusic` in its **ctor** (the door starts) and `start_background_enviromentMusic`
  in its **Action** once the new stage is set up and `IsGimmickLoadEnd()` (drawing back on) [C]. So at a door:
  **the ambience fades out at the start of the move and the new room's ambience starts when the new room
  shows; the music is NOT restarted** (only its volume is set again) [C].

### 1.2 Music = HCTP's general in-match playlist, not a room theme [C]
* `PlayRandomOrder` -> `pj_sound_random_bgm_taracks` -> `GetNextBGMTrack` (0x1ae6b0): `s_SD5BGM_TRACKS`
  (0x4116b0) = 16 rows {afs 1, entry 0..15}, played in `s_SD5BGMORDER` (0x4116f0) order, cycling n % 16;
  `bgm_oder_mix` shuffles slots 0-3 among themselves and 4-15 among themselves [C].
* AFS 1 = `bgm/BGM001.afs` (`afs_filename` table 0x411760, 256-byte rows registered in order: 0 BGM000,
  1 BGM001, 2 BGM002, 3 BGM003, 4 BGM004, 5-8 PMV000-003, 9 LOGOS_P, 10 PBP000, 11 CHEER, 12 BG_ENV) [C table,
  L registration index = row]. Same as ps2_media.py's HCTP rule (music i = BGM00<i/40>.AFS entry i%40).
* Each random track is started with loop = 0 (`PlayByAFS(..., 0)`) and the player moves to the next when it
  ends (`CSD5BGMPlayer::Action`) [C call, L next-on-end].
* The same 16 tracks are HCTP's entrance-music indexes 40-55 and the "match music" option (index 39 + v)
  [C]. They are ~2 min stereo 48 kHz ADX (table 2.1): HCTP's licensed soundtrack cuts [L, by length; not
  listened to].
* **Volume**: `StartBG_Env` sets the music player to **0x70 (112/128 = -1.2 dB)** in stages 30-35, 0x80
  elsewhere (room 36 too) [C].
* So **the same playlist plays in every room, and goes on through doors**; there is no per-room track.

### 1.3 Ambience = one looping stream per room [C]
`StartBG_Env`, stream mode: a second `CBGMPlayer` at volume 0x80, `PlayByAfs(12, n, loop 1)`:

| stage | BG_ENV entry | length / loop (from the ADX header) | also |
|---|---|---|---|
| 30 boiler room | 10 | 87.6 s, loop 16.10-80.49 s | reverb 0x103 mode 20 |
| 31 car park | 11 | 84.4 s, loop 22.86-74.43 s | reverb 25 |
| 32 training room | 12 | 78.9 s, loop 6.42-70.68 s | reverb 20 |
| 33 Times Square | 13 | 116.7 s, loop 9.78-86.31 s | reverb 4 |
| 34 plaza / stairs | 14 | 101.5 s, loop 3.51-86.62 s | reverb 4 |
| 35 fountain square | 15 | 123.0 s, loop 6.50-85.33 s | reverb 4; + `PlayEnvInGame(0x13F)` |
| 36 (and every non-backstage stage) | **1** (default branch) | 21.2 s, loop 2.59-16.41 s | reverb 0x105 mode 8, music 0x80 |

(all 24 kHz stereo CRI ADX) [C code + header]. What each ambience holds (boiler hum, traffic, water...) is
not known until listened to [G]. Room 36 taking the generic entry 1 is what the code does [C].
* Spectra (mono mix, 4096-pt FFT, scratch spec.py) [C numbers, L meaning]: entries 0-4 and 20 have no lows
  (< 150 Hz: 0-2 %), 54-60 % of their energy at 0.5-2 kHz, centroid 1.7-2.4 kHz, noise-like (flatness 0.4) =
  **crowd murmur / cheer beds** (the arena beds; entry 1 = the one every arena stage gets). The room beds 10-15
  are low-heavy (22-54 % under 150 Hz, centroid 0.8-1.7 kHz): hum, traffic, water. So **room 36 in HCTP gets an
  arena crowd bed** [L]. Both files are built (`amb36.wav` = entry 1, `amb36_fountain.wav` = room 35's entry
  15); the `amb 36` line picks one (converter: HCTP_ROOM36_BED=hctp|fountain).
  **Default = `hctp` since 23 Dec (the user's rule: where HCTP's own behaviour is known, that is the answer): the
  crowd bed, no SE 319, the music at HCTP's arena level (vol=1.47, heard as 1.0 at most: SetVolume clamps).**
  HCTP_ROOM36_BED=fountain gives the old stand-in: room 35's bed and water.
* What the beds are, from their spectra and envelopes (scratch bed.py; NOT listened to) [L]:
  - 30 (entry 10): a deep steady machine drone - tone at 41 Hz with harmonics 82 / 123 / 205 Hz, near mono, almost
    nothing above 1 kHz: boiler / generator hum.
  - 31 (entry 11): a low rumble (70 Hz) with slow swells and some changing top end: a big car park's room tone with
    distant engines / traffic.
  - 32 (entry 12): quiet room tone with an electrical buzz (360 / 480 / 720 Hz = mains harmonics: lights or
    ventilation) and a few short high clicks: an indoor gym.
  - 33 / 34 (entries 13 / 14): broadband outdoor wash with slow swells, no tones; the two have the same spectrum
    band for band (likely the same street recording, cut differently): city traffic / street noise.
  - 35 (entry 15): low outdoor rumble with slow swells and a few low thumps, little top end: distant city; no
    clear water hiss in the bed itself [G: the fountain may be room 35's extra sequence, SE 319].
  - 36 (entry 1, what HCTP gives it): a crowd murmur bed - no lows, all 0.2-4 kHz, strongly swelling: the arena
    crowd every arena stage gets.
* Not-stream fallback [C]: when `IsExBGMStreamMode()` is false (`rule+0x0E` set, or `rule+0x22` >= 6, or
  rule 0x0D / 0x3C) the rooms get sequenced beds instead: `PlayBaseCheerInEntrance(0x136 + room - 30)` =
  SEs 310-315, slot 8 (`LIST` parts 184-189, sequences 0-5 of the room's B8B0..B8B5 bank [L]). A normal 1-on-1
  backstage brawl is in stream mode [L]. The port only needs the stream beds.
* Room 35 extra: `PlayEnvInGame(0x13F)` = SE 319, slot 8, sequence 8 (`LIST` 189) - a sequenced loop on
  top of the bed (fountain water [G]). Sequenced (Sony SQ), not a plain sample [C]; see 8.3.
* `LIST` 185/187/188 also list SEs 317, 321-324 for rooms 31/33/34 (sequences 6, 10-14) but no code calls
  them with a literal id [C grep]; unused [L].
* Reverb per room: `CSkCtrl::SetEffectMode(0x103, mode)` (SPU2 reverb) [C]; now in our files (section 16).

### 1.4 Place / event sounds [C] (re_effects.md 1.4-1.6 has every trigger)
* Room banks `B330`-`B334` (SOUND.PAC, Sony HD/BD) hold the room SEs 100-162 (re_effects.md 1.6 table);
  B335 is empty: the fountain rooms have no gimmick sounds [C].
* Generic SEs 1-87 (slot 2): `SetScene` puts bank index 3 (stage < 26) or **4** (backstage) in slot 2 [C];
  index 4 = `BK1G` by the bank order (B330 = 9) [L]. The prop acts use 33 (body on metal, material
  variants), 66 (fence), 75 / 86 (metal crash), 78 (pipes), 6 / 10 (trailer), 63 (ladder), 84 [C acts].
* Played by: motion op 192 (`SetAttr`) at act keys - `GameSE(char, se)` on a wrestler, `PlaySE_FromAttribute
  (obj, se, variant)` on an object, volume `127 x (1 - sin(d / 2000 x pi/2))` from the camera (full under
  200, silent past 2000); and direct calls in the gimmick classes (valves, cars, taxis, heli, glass) [C].
* **Footsteps by floor** (corrected 23 Dec; this said "none"; found by hctp-rules, hctp_audit.md N2): there are. See section 14.
* Loops among them: forklift engine 150 and bike 148 while driven, helicopter 159 while flying [L].

---------------------------------------------------------------------------------------------------
## 2. The files on the disc

### 2.1 `BGM/BGM001.AFS` (match playlist) [C header, vgmstream r2117]
16 entries, CRI ADX v4, 48 kHz stereo, 120-195 s: 0 122.3, 1 125.3, 2 120.5, 3 123.5, 4 195.5, 5 127.6,
6 126.4, 7 124.7, 8 127.5, 9 123.1, 10 128.6, 11 122.4, 12 133.0, 13 132.0, 14 151.2, 15 126.6 s. Some carry
loop points (used only when a track is the chosen one, looped); the playlist plays each to its end.

### 2.2 `BGM/BG_ENV.AFS` (ambience) [C]
21 entries, CRI ADX v4, 24 kHz: 0-4 stereo beds (59.6 / 21.2 / 17.1 / 12.0 / 15.8 s), 5-9 and 16-19 one
mono 4.8 s placeholder each, 10-15 the backstage rooms (1.3), 20 a 15.8 s bed. All loop (header loop points).

### 2.3 Decoding
`vgmstream-cli` (shipped: main checkout `port/third_party/vgmstream`, Mod Maker `Tools\vgmstream`; found by
`wwise.find_vgmstream`) decodes ADX and reports the loop points (`-m`); it does not open the AFS itself, so
the entry is cut out first (as `ps2_media.Afs` does). ffmpeg (Mod Maker's `svr10_superstar.ffmpeg()`)
encodes. Nothing new to download or install.

---------------------------------------------------------------------------------------------------
## 3. What the port has today [C, port/src/hctp + mods_pal4]
* Music: none. Ambience: none of HCTP's. What 2011 itself posts in an HCTP room (its own
  `Backstage_Ambient_*`?) - asked of hctp-baseline (SVR2011_TEST_SOUND_LOG run, notes hctp-audio-events.md).
* Place sounds: only three own WAVs are converted (hctp_sound.OWN: 162 room 30, 135 / 138 room 32 (135 has no
  sample), 159 room 33) and played (`PlaySound` in room30.cpp steam, room32.cpp sandbag, room33.cpp heli),
  once, at 0.8, no distance, no SFX setting.
* Not triggered anywhere: every other SE of re_effects.md 1.4 - doors 101 / 102, valve squeak 124, crate
  114 / 115, cardboard 118, shutter 119, barrels 120, crates 144, generator 121 / 122, car 111 / 33, forklift
  150, bike 148, trailer 6 / 10, taxis 107 / 109 / 110, shop glass 154, extinguisher 157, lockers 126-129,
  shower 130, TV 131-133, racks 137 / 141, wall 140, fence 66, pipes 78. The 2011-cue mapping of re_effects.md
  3 / 5.1 is not in the core (no `sub_825E8E40` / `sub_82BEC030` call in port/src/hctp).

---------------------------------------------------------------------------------------------------
## 4. Route in the port (the simplest that already exists)
`svr2011::HostSoundStart(file, loop, volume)` (music.h; a pool of 16 voices, mp3 / m4a / wav / flac on PC
and Android, pause / volume / active) is what the jukebox, media mods and the HCTP sounds already use.
* (a) **Music**: the 16 tracks as mp3 in ONE shared folder `Mods/Backstage/_hctp_music/` (no arena.pac, so
  `LoadBackstage` skips it [C arena_mods.cpp]); the core plays HCTP's shuffle (0-3 and 4-15 shuffled apart),
  one track after another, at the game's MUSIC volume x 0.875. Shared, because 16 tracks x ~3.5 MB in each
  of the nine mods would be ~500 MB. It does not change at a door (HCTP doesn't).
* (b) **Ambience**: per room one WAV of the loop region only (loop start .. loop end, 24 kHz stereo, ~6-8 MB),
  `HostSoundStart(loop = true)` - the whole file loops. The intro before the loop start is dropped (it plays
  once per room in HCTP) [L: nobody will miss it; a gap at the wrap on PC is possible, judge by ear].
* (c) **Place sounds**: own WAVs from the player's disc for every SE the room's acts and gimmicks call
  (room bank + the generic BK1G ones), played with HCTP's distance curve at the SFX volume; fired from the
  act keys (op 192) and from the gimmick code. Faithful, and avoids the open question whether 2011's cue
  banks are resident in an HCTP row. (This is wider than music; see 8.4.)

Levels: music tracks to -24 LUFS (ps2_media's level for mod themes), the ambience beds get the SAME gain as the
tracks' mean gain, so HCTP's music / ambience balance stays; the game then applies 0.875 to music.

---------------------------------------------------------------------------------------------------
## 5. hctp.txt / manifest lines (proposed)
    music <folder relative to the mod> vol=0.875        e.g. music ../_hctp_music vol=0.875
    amb <room> <wav in the mod> vol=1.0                   e.g. amb 30 audio/amb30.wav vol=1.0
In a world, one `amb` per room (the `room` line's number). The music folder holds `bgm00.mp3`..`bgm15.mp3`
and `order.txt` (`0-3 4-15`: the two shuffle groups). bank_check: every `amb` file and the music folder's 16
files must exist.

---------------------------------------------------------------------------------------------------
## 6. Core spec (for svr-fighter) - see the message of 18 Dec; summary
* Room start (first frame of the HCTP room): if no music voice is playing, start the shuffle; start the
  room's `amb` (loop). Door: fade the ambience out over the door scene's black (HCTP: fade at the start of
  the move), start the next room's when the new room shows; music untouched.
* Match end (results / exit to menu) and rematch: stop both; a rematch starts fresh (one voice each, never
  two: keep the handles, stop before start).
* Pause menu: HostSoundPause both, resume on close. Volumes: music = game MUSIC setting x vol, ambience and
  place sounds = SFX setting (media_mods `Volume(base, 0 / 1)`); re-read every second (HostSoundVolume).
* Log lines (muted tests): `hctp: music start <file> handle <h>`, `hctp: music next <file>`,
  `hctp: music stop`, `hctp: amb start <room> <file> handle <h>`, `hctp: amb loop <room>` (each wrap, by
  elapsed time vs length), `hctp: amb stop <room> (door|end|pause)`, `hctp: sound <se> at <d> vol <v>`.

---------------------------------------------------------------------------------------------------
## 7. Tests (phase 3, by log lines) - in status.md rows when wired

---------------------------------------------------------------------------------------------------
## 8. Open points / user decisions
8.1 Decided 18 Dec: port HCTP's 16-track playlist as HCTP plays it (shuffled, each once, all rooms, not
    restarted at a door, HCTP's level x the music setting). If 2011 plays its own music in a backstage match,
    ours replaces it in HCTP rooms only. Tracks measure -8.7..-11.2 LUFS (mastered songs) -> gain -13.7 dB.
8.2 Room 36 gets HCTP's generic bed (entry 1 = an arena crowd bed by its spectrum) - faithful, or room 35's
    fountain bed? Both built; one amb line picks.
8.3 Room 35's extra loop SE 319 = B8B5 sequence 8: program 95, whose two samples are white-noise-like (flatness
    0.75-0.88, centre 6 kHz) = **the fountain's water spray** [L]; the bed (entry 15) has no water hiss. Rendered by
    hctp_music.water35 as a 24 s loop of both samples' loop regions (notes 65 / 82, velocities 60 / 40, pitch by the
    sample roots 60 / 72 - the SQ's note encoding is only partly decoded [G]) at the bed's gain; played as a second
    `amb 35` line on top of the bed (audio.cpp layers). Listen check: level and colour vs HCTP.
8.5 Place sounds (stage 2) [C code, not built]: hctp_se.py renders (room, SE, variant) from the room bank or BK2B
    (LIST part 21 = BK2B: the only generic list with 78 and 33's variants 0-9); lines `se <room> <se> <var> <wav>`
    and `actse <act> <HCTP frame> <se> <var>`; audio.cpp PlaySe (HCTP's camera-distance curve x SFX level),
    ActSounds, SoundEar. SE 66 (fence) and 121 (room 31) have no list row: silent in HCTP, left out.
8.4 Decided: place sounds as their own stage after music + ambience (room banks B330-B334 + the BK1G SEs the
    rooms use, act keys + gimmick code, distance + SFX setting; SE 319 if an SQ render is possible).

---------------------------------------------------------------------------------------------------
## 9. For the merge (to Main, with this branch)
* The Mod Maker's install / copy of an HCTP backstage mod (type=backstage with `hctp=` in manifest.txt, or any
  hctp.txt holding a `music` line) must also install the shared folder **`Mods/Backstage/_hctp_music`**
  (bgm00.mp3 .. bgm15.mp3 + music.txt) beside the mod folders, once; the `music ../_hctp_music` line reads it
  relative to the mod. It has no arena.pac, so the backstage list skips it [C arena_mods.cpp LoadBackstage].
* Where it comes from: `backstage_port.py` hctp_convert / hctp_world write it to `<out's parent>/_hctp_music`
  (hctp_music.music(), from BGM/BGM001.AFS on the player's own HCTP disc). It is disc audio: never committed,
  never in a release zip, never uploaded (online mod transfer must skip it as it skips the mods' other disc data).
* Without it the rooms still play (their ambience); the game logs `hctp: music: <path> missing` once per match.

---------------------------------------------------------------------------------------------------
## 10. Paused 18 Dec (user: "pause all hctp stuff") - state and open items
Proven by log (muted, potential until heard): music start / next / pause / reload / stop at the room unload (T0-T8);
ambience per room, loops, doors (fixed d2a2ae7e), room 35 water layer; wrestler-act place sounds once per play
(held-act flood fixed ef66d50f + fc1a8c95); valve 124, crate 114/115, heli 159 loop, glass 154, forklift 150 loop start.
Open:
- Next build (not yet built): fc5845fb (PlaySe 0.25 s same-spot guard), 6d90e686 (StopSe log line), svr-fighter's
  4f376fa2 (CarHit cooldown) and the object-act sounds (prop clock obj +24 [L]).
- Tests waiting: prop-act sounds R30/R32/R33 (list sent to hctp-baseline), forklift loop stop at get-off (needs
  6d90e686), taxi explosion 109 (no route in the kit), bike 148 and extinguisher 157 (not placed in code yet).
- Listen checks for the user: music level vs 2011, the beds, room 35/36 water level and colour (SE 319 pitch /
  velocity only partly decoded [G]), BK2B as the generic bank.
- For the merge: section 9 (Mod Maker installs _hctp_music; never shipped).

---------------------------------------------------------------------------------------------------
## 11. The user's play-test, 22 Dec (points 17, 9, 5): what was wrong
**Correction.** Section 3 / 10 and hctp-audio-events.md said 2011 plays no music of its own in an HCTP room. Wrong:
`SVR2011_TEST_SOUND_LOG` leaves out every event at match frame 0, and that is where it is posted. The music log and the
jukebox lines of the same scripted runs had it.
* **17, music [C log].** 2011 posts `Play_Menu_Music` about 1.3-2 s after our `music start`, before the bell, in every
  backstage match, scripted ones too (b24_end30: 18:54:54.979 ours, 18:54:56.363 theirs; the user's: 01:36:42.174 ours,
  01:36:44.225 `jukebox: now playing ORIGINAL THEME 9`). It is the menu jukebox's shuffle, on to its next song at a
  song's end, stopped by `Stop_Menu_Music` at the match's end. With MY MUSIC songs on, one of those can start instead.
  Fix: `JukeboxHold(true)` when our first track starts, `false` when the room unloads: 2011's music goes on muted (the
  jukebox's own MY MUSIC way), because swallowing Play_Menu_Music broke the game's music state before. That the mute
  works inside a match is [L] until a run with SVR2011_AUDIO_LEVEL shows it.
* **9 and 5, doors [C code].** HCTP plays **no sound at all** during a room change: the press sets `AnyNowLoad` = 1
  (CMoveStage ctor 0x22ece8), op 192 does nothing while it is 1 (SetAttr 0x1b4c34), and it is cleared once the new stage
  is in (0x22f0ac). So SE 101 / 102 in the exit acts are never heard, nor their footsteps; an open gateway has none
  either. The user's log at gate 206 holds only SE 1 (nine footsteps at 0.8, no 101). ActSounds is now silent while a
  door scene runs. SE 101 was the right number, sample and pitch by the bank's data; 102 never came (its key, frame 99,
  is past the switch in 12902).
* **Too loud [C code, L the SPU's scale].** HCTP's levels, options at full: music -6.5 dB (rooms 30-35: s_BGMVolLV -2 dB,
  then 0x70/0x80 on CRI's dB scale - not the 112/128 = -1.2 dB of section 1.2), room bed 0 dB, place sounds 85/127 =
  -3.5 dB. We played place sounds at full scale and the music at -14.9 dB: 12 dB too loud against it. Now (audio.cpp
  kSeLevel, hctp_music AMB_VOL / WATER_VOL): place sounds -11.9 dB, beds +5.3 dB, music as it was.
* The distance is on the ground plane only (GetKyoriXZ), and a split's transpose and the program / split / sample volumes
  count (hctp_se): 116, 118, 120, 130, 132, 133, 140, 154, 158 and variants 6 of 1 / 2 / 3 / 33 change pitch or layer.
* **Door sounds, decided 22 Dec (coordinator; the user is asked): kept, our choice, not HCTP's.** `doorse=on` (default) plays the
  exit act's keys at gates with a leaf (202-205) at the place sounds' level: 101 at the push, footsteps, 102 as it shuts
  (12902's key 99 brought to frame 92, before the switch). `doorse=off` in hctp.txt = HCTP's silence. Open gateways
  (201, 206-210) are silent either way.
* **The user's decision, 22 Dec: "keep the door sound quieter"** = `doorse=on`, as built. Settled.
* Point 17's fix is 82987f4e (JukeboxHold), in build 26: not proven inside a match yet (checks M1-M3).
* **Still open: point 5.** Our lines at gate 206 are footsteps only, but 2011 has door events of its own
  (`Backstage_Open_Door01`, `Backstage_Close_Door01`, `Kick_Door`) that no "hctp: se" line would show, and the user's run
  didn't log 2011's events. **Also open: 2011's own backstage ambience** - "none plays" (section 10, 18 Dec) rests on
  the same incomplete log. Both: a run with `SVR2011_JUKEBOX_EVENT_LOG=1` (every event by name, frame 0 included).
* **Build 26's checks (hctp-baseline, 22 Dec; runs snd_idle26 / snd_idle25 / snd_reload26 / snd_door / M1).**
  - The mute works in a match [C log]: the game's mix, idle in room 30, median rms 0.0078 against build 25's 0.0597; the
    song 2011 picks later stays silent. The menu's music is 0.036-0.046 (six samples), HCTP's tracks about 0.040 as
    played (calculated): the level stays as it is until the user has heard it. Not run: "let go" and the menu music back.
  - 102 "missing" is the test's doing, not a fault shown [C log]: the `tour` aid took another door in the middle of both
    scenes (204's ended with "door 202 -> 203", 202's with "door 204 -> 205"), after 96 and 70 updates. Two updates are
    one act frame: 102 is due at update 184 (12902) / 156 (12900), the switch at 198 (all the user's 204 / 205 scenes
    ran 198). Unproven until a run without the tour.
  - 2011 posts its own ambience, `Play_Backstage_Ambient_Garage01`, twice about 1 s before the bell [C log]; that it is
    heard is not shown. audio.cpp `HctpDropsSound` drops `Play_Backstage_Ambient_*` in HCTP rooms; it needs its one call
    in the sound event hook (superstar_mods.cpp). Potential fix, not built.
  - Point 5 is still open: no run has gone through gate 206 with a scene.
* **Full door scenes on build 26 (hctp-baseline, aid only; runs d26_A, d26_B, d26_Boff).** 101 once and 102 once at 202,
  203 and 204, vol 0.25, each scene 198 updates; `doorse=off`: no se line at 204 or 206. Not run: 205, and 206 with
  doorse=on.
* **Point 5, likely cause [L]: our own footsteps, 12 dB too loud.** Parking Lot -> Outside the Arena is gate 206 -> 207,
  taken once in the user's log (01:38:51). It played nine SE 1 at vol 0.80-0.82 and nothing else of ours; SE 1 is a
  low thump (65 % of its energy under 250 Hz), mean -19.8 dB against the door push 101's -19.9 dB, so as loud as the
  door. 2011 names no door event there (d26_Boff), only steps and a nameless "Play_" (what it plays is not known).
  Since 45ec0295 an open gateway plays no sound of ours at all. The user has not judged it.
* **Rest of the door list, build 26 (aid only; d26_D, d26_E).** 205 passes like 202-204. 206 with doorse=on: no se line,
  no 2011 event named after a door; only the nameless "Play_" is unexplained. Point 5 waits for the user's ear.
* **"let go" works, build 26, played form (snd2, 22 Dec 06:26:58).** On EXIT: our music and bed stop, the hold ends,
  2011's music is unmuted 2.5 s later and MENU THEME 6 plays at rms ~0.030. Themes differ (THEME 8 in the same run
  before the match: 0.029-0.085; THEME 2 in snd1: 0.036-0.046) and the mute is an on / off notification (jukebox.cpp
  MuteGameMusicLocked), so a partial loss is unlikely; the same theme before and after was not compared.

---------------------------------------------------------------------------------------------------
## 12. The user's play, 23 Dec (build 37 + mods_b36): "Fountain Square effects are super loud ... the water effect is
playing strangly"
Log: svrtest/20261223-055546_hctp_userplay37. Rooms 36 (06:04:58-06:05:34) and 35 (06:06:13-06:06:24).
* **What loops there [C log]:** the room bed and the water layer, one voice each, started once. Nothing is restarted
  each update or overlaps itself. The only place sounds were four SE 2 at 0.20-0.25 in room 36.
* **Our render of SE 319 was wrong [C data].** Sequence 8 is volume 127, expression 80, note 82 at velocity 60, note 65
  at 40. We had the two velocities swapped, no expression, no program / split volume, and note 82 without its split's
  +4 semitones. The low layer was 11 dB too loud against the sequence's data (velocity / expression linear: [G]).
* **"Strangely" [L]:** the low layer's 0.93 s loop repeats as a pulse (autocorrelation 0.51 at 0.935 s). It now is laid
  from crossfaded pieces (0.4 s) of the same loops, our choice; HCTP repeats its short loops.
* **A gap at each loop end [C code]:** the host voice drains, is destroyed and the file opened again (music.cpp Run), so
  every looped file has a short silence: the water every 24 s (once in the user's room 36), beds every 51-79 s. The
  file is 96 s now; the cure is code (spec to svr-fighter: loop inside Feed).
* **Levels.** SetVolume stops at 1.0, so `vol=1.85` / `1.24` were both heard as 1.0: the "+5.3 dB beds" of section 11
  never happened. As heard (LUFS): music about -25, bed 35 -39.0, water -33.6: the water was over the bed, 8 dB under
  the music. Now AMB_VOL 1.0 (no change to the ear, every room) and WATER_VOL 0.67 (85/127 under the bed, HCTP's
  ratio): water -43.4, about 10 dB quieter than it was and 17 under the music. Room 36 took the same file until its default became HCTP's (1.3).
* Potential fix: file work only, not heard. Rooms 35, 36 and hctpfountain need converting again.
* `HctpDropsSound` works in the user's match [C log]: every Play_Backstage_Ambient_Garage01 "is not passed on".

## 13. The end of the match (the user, 23 Dec: "When the match ends the music just CUTS to nothing")
* **Our fault [C log, code].** 2011's match frame counter stands still from the pin on, while the wrestlers still move
  under the result. audio.cpp took a standing counter for a pause: `hctp: music pause / amb pause` 0.3 s after the pin
  (userplay40, frame 27376; b24_end30 the same), silent until the room's unload. The recorder's line "replay recorder
  playing" comes at every pause too; the end differs by having no pause menu line.
* **What 2011 does there [C log, b24_end30, scripted; s after the counter stopped]:** +2 `Play_end_match_5014` (the
  result), +7 `match end: step 0`, then a press: +12.7 the logo wipe, +13.8 `Stop_Menu_Music` + `Stop_All_Audio`, +14.9
  `Pause_start` (the load), +15.7 our unload. **No winner's theme and no result music of its own**: its match music
  (muted under ours) runs on to the wipe. The next menus start their own music.
* **What HCTP does [C code].** Nothing fades and nothing is paused: `LoopTopAction` runs the music (next track included)
  and the bed goes on under the result. `GameMainSequence` counts from the result (+0xC): 240 updates, the last 30 with
  the picture going to black (alpha 12..128, LoopEndAct 0x2e0c60); past 240 the sequence is deleted and
  `EndSeane` (0x1aea60) stops music and bed dead, the picture black by then. No FadeStop is called for either.
* **What follows in HCTP [C code]:** `DoramockStart` -> the winner's victory scene, for the backstage rules 0x10-0x16 too
  (SelectDoramockType = 1: the winner's part only), not after a draw. The stage number is put back below 30 first, so it
  is not held in the room. Its music is the winner's own (`CEventBGM::StartDoramock` 0x2b5e10: his record +0x17B, looped)
  with cheer 0x12F; at the scene's end FadeStop(90).
* **The winner's scene's sound, ours (ALL-51; 29 Dec, `audio-winner.patch` for main; compiles, not built, not played).** The scene is
  victory.cpp's: it calls `AudioWinner(base, man)` as it starts and `AudioWinnerOver()` as its last fade starts; without them
  nothing sounds. The start stops the match's music and the bed dead (EndSeane), then the man's theme, looped: his victory track, else
  his USER PLAYLIST song (both our own voices, faded over 1.5 s at the end), else the game's own by its number.
  - The game's own theme [C asm]: `sub_821664B0(message)` is what 2011's end task plays it by (channel *(0x82EC4C18) + 56, its +256 = 1:
    it starts again when it ends); `sub_82193380(his 'CPRO' component, message)` fills the message from his entrance;
    `sub_82166520(0)` stops it by Stop_Entrance_Music, whose fade is the sound bank's own, not our 1.5 s.
  - 2011's match music runs on muted under HCTP's: it is stopped at the decision, 240 updates before, so that the unmuting for
    the theme brings nothing else up.
  - The cheer 0x12F [C 0x1ae450]: SEs 0x12C-0x130 are BG_ENV entries 0-4, looped, volume 0x80 as the beds; only in a match whose sounds
    don't stream is it a sequence (`LIST` 180-182). Entry 3, 9.5 s, is hctp.txt's `amb 0` line (no room has that number).
* **Fix (audio.cpp only; compiles, not built or run):** paused = the game's own `Pause_start` / `Pause_ALL_Audio` and the
  counter standing 0.3 s, until the counter moves. At the match's end both play on, and `Stop_Menu_Music` (the wipe)
  ends them. The 0.5 s fade there is ours: HCTP cuts under black, 2011's wipe is a logo. The menus' music is let go there
  too (it was at the unload, about 2 s later).
* Log to expect: no `music pause` after the pin; at the wipe `hctp: the match is over: music and amb fade 0.5 s`, then
  `music stop (match over)`, `amb stop <room> (match over)`, `jukebox: let go`. In a real pause: `music pause` /
  `music resume` as before.
* **2011's own "match over" word [C code, not watched in a run]: `0x82E3DF20`** (game block sub_825740C8 = 0x82E3DE00, +288;
  HCTP's twin is g_common+0x258). 0 at a match's start (sub_82B8E2B8, with the counter); the falls judge and the other
  enders write the result (sub_82245618, 82245DF8, 822473B0, 82244E88, 82246BF0, ...). The counter's only step,
  sub_82324228, reads it: not 0 -> it is set to 13, the last frame is kept (+9964) and the counter stays; 0 -> the counter
  goes up if the word 0x82E3CCFC (the world held; many writers) is 0. So `counter stands` alone means neither pause nor end.
  Two tasks (sub_82324738, 82324938) put it to 0 for a while and hold the value themselves: which, not looked at.

## 14. Which variant HCTP really plays (hctp-rules' N2, checked in the code, 23 Dec)
`PlaySE_FromAttribute(obj, se, variant)` 0x3ad790 [C]:
* **With an object (a man, a stage object) the variant asked for is not used.** It is the object's material (+0x181: the second byte of
  the floor face's attribute, PlaceStandard 0x1de66c). +0x172 is his place: GetPlace writes 1 when the stage is not an arena (0x1e195c),
  stage objects get 1 when made (0x22d518). With a place, material 0 becomes variant **1**, and SE 11..16 (IsMatSfx) become SE **33**.
* **With no object (0) the variant asked for is used and the volume is 127: no distance.** So called: car hits (33 variant 5, 111),
  sandbag 138, shop glass 154, wall 140, extinguisher 157, taxi 109 and 110. Done in audio.cpp (1375c691, section 15).
* An act's op 192 always comes with its man or object (SetAttr 0x1b4c4c / 0x1b4c6c), so **every `actse` variant we write is wrong for SE 1, 2,
  3 and 33**: 0 is the ring-mat row; a plain backstage floor is 1. By the samples 1.1 and 2.1 are shorter and quieter than 1.0 and 2.0
  (mean -8 and -6 dB); 3.1 is about as loud. An object's own material is taken as 0 [L]; the cars' act keys (we write 5) then play 1 too.
* Rows: SE 1, 3 and 33 have 0-7 and 9, SE 2 has 0, 1, 2, 6, 9; every other SE one row, 0, which stands for all.
* Fixed in audio.cpp, potential (section 15); the samples wait for the converter (`hctp_se.act_sounds`). The faces needed nothing.
* Also found: room 36's music `vol=1.47` was cut at 1.0 by the voice, 3.3 dB short at full MUSIC setting: fixed, section 15.

## 15. The audit's rows, 23 Dec (all potential: compiled, not built, run or heard)
* **Levels above 1** (room 36's music): what is over 1 goes into the file's gain at its start (`HostSoundStart` gain_db), the voice's volume
  carries the rest. Log: "at 3.3 dB".
* **Full volume from anywhere**: SE 109, 110, 111, 138, 140, 154, 157 and 33.5 when room code plays them; log line has "everywhere". The
  same numbers as an act's key fade as before (HCTP passes the man or object there).
* **Material**: 2011 keeps the touched face's attribute byte 1 at fighter +462 (sub_821E5910; cleared each pass by sub_821E70C0) - HCTP's
  +0x181 - and our converted rooms still carry HCTP's bytes [C, mods_b43: room 30 2 and 9, walls 8 and 9; 31 9; 34 walls 2; 35 6]. So
  audio.cpp reads it from the man; none / 255 = 1; SE 11..16 -> 33. The `actse` variant is not used any more. Objects: 1 [L].
  Room 36's water (6 from the splash object 709, 0x248234) has no face: still missing, needs a per-man "in the water" flag.
* **Weapons (ALL-71)** [C]: WPON/PROP's third number = m_nHitSe (0x209ff8), fourth = m_nDropSe (0x20a00c). The hit goes to the victim's
  +0x3a0 and sounds with his damage; the drop sounds once in ExAction (0x20e3f4). In 2011 every weapon sound passes sub_825E69C0(ev: +0
  event, +8 weapon id, +12 weapon object, +64 force); sub_825F6380 makes "weapon_<name>_<event>" from the id with a fixed list. Ids from
  160 up (every weapon mod, not only HCTP's) are not in it: **no sound**. The audit's "2011's own hit and break sounds" was wrong [C by
  code, no log yet]. Events: 0x18739 break, 3A pick-up, 3B strike, 3C strike weak, 49 collide, 4A catch, 4D landing (force > 7 primary,
  > 1.5 secondary, else settling). Ours: strike -> hit SE, first landing after a second's quiet -> drop SE, the rest silent. Lines `wepse`.
* **Reverb (ALL-54)**, as first read. Section 1.3's "mode 20" was misread: command 13 of the sound thread (0x2e3650) sends arg 0 as the effect
  type (0x83) and args 1, 2 as its depth left / right (0x84) [C]. Rooms 30-35: type 3 (studio B), depth 20, 25, 20, 4, 4, 4 of 127
  (-16, -14, -16, -30 dB); 36: type 5 (hall), depth 8 (-24 dB) [type names L: libsd's order]. Not known: which voices are sent to it (the
  banks' own sample flags; the streamed music and beds), the exact filter numbers (LIBSD in _IRX272.PAC, packed). -> done, section 16.

## 16. The rooms' echo (ALL-54), 23 Dec: read from the sound modules, written into the files (potential, not heard)
`PAC/_IRX272.PAC` holds the sound chip's modules, BPE-packed: part 20 libsd, 30 modhsyn, 40 sksound, 200 CRI ADX (addresses below
are in the unpacked module's code). Our side: `hctp_echo.py`, called by `hctp_se.write` and `hctp_music.amb`.
* **Type** -> libsd's table at 0x4a90, 0x44 bytes each (mask, then the 32 registers) [C 0xd38]: 3 = 00B1 007F 70F0 ..., 5 = 01A5 0139
  6000 ... . Read from the player's disc at conversion, not in the repo. Addresses count 4 samples (0x110) at 24 kHz.
* **Depth** d -> both echo volumes d x 32767 / 127, on both cores (sksound 0xbf8) [C]. The dry sound stays full.
* **Which sounds**: a sample's last byte (+41), bits 1 / 2 dry left / right, 4 / 8 echo left / right, 0x30 the core (modhsyn 0x40d8,
  0x6b8c) [C]. In BK2B and B330-B334 every sample has both echo bits, but room 33's glass (SE 154): left only.
* **Streams too** (music, beds): the ADX driver is loaded without a core number, so it plays on core 0 (200: 0x200), whose mixer sends
  streamed input to the echo (0xFF0, bits 0x30: libsd 0x177c, also modules 100 and 151) at full level (0x4550) [C by code].
* **Made by us**: the chip's loop run once on an impulse per side, then applied as a filter at each sound's own rate; the chip's own
  rounding left out, its 48 -> 24 -> 48 kHz filters only approached (nothing from 10-12 kHz up) [L]. Loops folded round (SE 148, 150, 159,
  the beds). A file ends where the echo stays 60 dB under the sound's peak.
* A steady noise's echo against the dry sound: rooms 30, 32 -15 dB, 31 -13, 33-35 -29, 36 -24. 60 dB down after 0.95 s (type 3), 2 s (type 5).
* **Still dry**: 2011's own sounds (voices, crowd, its moves and steps), the music (one set of files for all rooms, and it goes on through
  doors), room 35's water layer (kept as it is until the user has heard it; its echo would be 29 dB under). An echo on the
  music would need a second, echo-only voice in step with it, with the room's level: core work.
* `HCTP_ECHO=off` writes dry files, to compare.

## 17. Room 36: when a man is in the water (rows 36-03, 36-06), 23 Dec
[C] 709 (`CGmFloodObservation`, params 2021, 2023, 0) asks for each man `CheckInSurfaceOfWater` (0x26d790): his part 1 (the hips, [L]) as a ball
of 4.5 against collision 2021, two triangles = one flat piece: y -10, x -236..236, z -236..70 in HCTP's room. The ball counts from its own
radius above it to half of that below (PreCollison 0x142140): **hips 7.75 to 14.5 over the floor**. So a man who stands or walks there is wet,
one who lies there is not. The spray particle's action (0x248234) writes material 6 for each such man at every update.
Ours: x' = tower.x - x, z' = tower.z - z (707 stands on the room's zero point): dx -236..236, dz -70..236. `InWater` in
audio.cpp (bfdd7439, for build 43): syntax check only, potential. Steps in it take SE variant 6; most falls stay dry, as in HCTP.

## 18. Mod weapons' sounds since main's 4e07546c (in build 42), read 23 Dec
Main's hook on sub_825F6380 turns a mod's weapon id (160-201) into its `sounds=` / `like=` weapon. Ours on sub_825E69C0 comes before it: a weapon
with a `wepse` line in an HCTP room never gets there, all others do. So with a set without `wepse` lines (mods_b43) HCTP's weapons sound as
2011's own (chair 4, trash can 63, ...), and with the next set as HCTP's.
Open: the weapon table's numbered sounds (+0x60 flying hit, +0x62 landing from a throw, +0x64 break; Main's note) were not found on sub_825E69C0's
way. If they play by themselves, a thrown `wepse` weapon sounds twice. A log with SVR2011_TEST_SOUND_LOG and a throw tells it.

## 19. The echo on the music (ALL-54, the rest), 24 Dec: written, potential, not run in the game or heard
HCTP echoes its music as everything else (section 16). A song goes on through the doors while the rooms' echoes differ, so the echo can't be in the song's file.
The strength is only a volume (depth / 127): one echo-only copy serves every room of one echo type.
* **Files** (`hctp_music.py music_echo`, 0f8e2079): `_hctp_music/echo_studio/` (rooms 30-35) and `echo_hall/` (36), one MP3 per song, same name, same sample
  rate (so a decoder's delay is the same for both), full depth. 21 MB each; a folder is made only for the rooms in the row. Peaks 0.30 to 0.44, nothing clips.
  Checked on one song: echo file against song, 0 samples apart. 200 s to make both for all 16.
* **hctp.txt**: `musicecho <room> <folder in the music folder> vol=<depth / 127>`. Works unchanged inside a package (`music music`).
* **Player** (`audio.cpp`, be43e62e, for build 46): the echo is opened with the song, both held 0.25 s and let go together; level =
  MUSIC setting x `music` vol x the room's depth; changes at the room's change; pause, last fade and stop as the song. A finished song's echo rings out under the next.
  One more of the 16 voices. Log: "music echo <folder> runs +0.1 ms against its song".
* **`music.cpp`** (shared code, Windows player only), same commit: a looped `.wav` goes back to its top inside the running voice. Before, each turn closed and reopened the
  file: a hole every turn, worst for the bike's engine (SE 148, 1.7 s), then the forklift, the helicopter and the beds. HCTP loops them without one.
* Tested with the player class alone in a small program, muted: the loop's data repeats sample for sample over 3.5 turns; 14 songs with their echoes held first: 11 within
  0.4 ms, 3 at 10 ms (one step of the sound output); without holding up to 30 ms.
* On phones and the Switch the loop is as before and the offset is not logged.

## 20. 2011's own steps, falls and weapon bumps (ALL-56, ALL-57), 24 Dec: 32878b4a, potential, not built, run or heard
* **Where 2011 keeps them** [C]: not in the motions. `misc.pac` BATS/INIT, entry 0xE6: part 3 = one 8-byte row per act {u16 act, u8 x, u8 y, u16 first, u16 count},
  part 4 = the lists, 4 bytes each {s16 sound, s16 frame}. **`first` starts again at 0 in 120 places (121 blocks): add up the counts instead** (found by sym-audio; they sum to 57670, the list's length). sub_82154D00 plays them. 101 walk, 102 start_walk, 103 stop_walk, 104 run, 105 start_run, 106 stop_run,
  107 land_high_place, 108 land_top_rope, 109 Big_one_leg_step, 110 big_both_leg_step, 111 land, 112 rubbing, 113 rubbing_very_short, 114 heel. Checked with a log
  (act 20: the same five in the same order). They reach the sound engine as "Play_<name>" on object 0xBBA + slot (slots 0 and 1 seen, more men assumed).
* **HCTP** [C]: steps come only from op 192 keys; no code plays any. Its walk (acts 70-77, `CMotF::Walk`) has none in any bank: **walking is silent**. Its run (50, 51) has two SE 2.
* **Both games side by side** (counted again 24 Dec with the lists read right; the first count, 78 moves, was wrong): acts 70-77, 50 and 51 have the same numbers in both. 2011 has two
  steps a turn on the walk; the run's are on the same frames. 1855 act numbers carry sounds in both games, 355 of them look like the same move (two thirds of HCTP's keys within a frame of a
  2011 one). There, a step of 2011 has an HCTP sound beside it in: walk 214 of 357, start_walk 267 of 411, stop_walk 196 of 475, run 100 of 137, land 78 of 110, and it is SE 2 most often, then 1
  (run: 2, then 3). Heel and rubbing: 19 of 37 have none, and no one sound stands out in the rest. The named falls (`drop_to_*`, `pound_from_*`) have one of SE 11-16 beside them in 70 of 106 cases, none in 23.
  Voices match too: 9009 = SE 47, 9010 = 48, 9011 = 49, 9012 = 50.
* **Ours** (`audio.cpp` FloorDrops / FloorSounds): walking silent; run SE 2; other steps and landings SE 2; the big steps and jumps down SE 3; heel and rubbing silent;
  `drop_to_*` and `pound_from_*` SE 33; all with the floor's material and at most one a man each 0.25 s (running 0.1 s). The first two are HCTP's [C]; the choice for acts only 2011 has is ours [L].
  `floorse=off` in hctp.txt, or a set without the samples (SE 2 and 33 of the room), keeps 2011's.
* **Weapons with `wepse`**: 2011's numbered sounds are dropped too: `Play_PU_*` (picking up; HCTP has none) and `Play_*_drop_*`, which becomes HCTP's drop sound for the weapon last let go
  (within 5 s) [L: the event does not name the weapon]. Shared one-second guard with the landing of section 15, so it sounds once.
* Left as 2011's: punches, kicks, grunts, voices, rolling. They are not place sounds.
* Log: "hctp: floor sounds: N steps and falls in HCTP's sound, N walking steps and N others silent as in HCTP".

## 21. The bike's engine (31-29): no tyre squeal, but a pitch we lacked, 24 Dec: 32878b4a (its call in rides.cpp: svr-fighter), potential, not built, run or heard
* **SE 148 is the engine**, not a squeal: `ActionLink__5CBikeFv` (0x228e60) starts it when a man gets on and it loops while he rides [C]. Nothing else asks for 148.
  No squeal was found in the bike's code; the marks (43) come without a sound.
* **Its pitch follows the speed** [C]: each update `SetSEPitch_FromAttribute(148, 2 x speed / top)`, held to 0..2, x 8192 = the bend; the sound module (0x4610) takes 8192
  off and scales by the sample's bend range, 256 = 2 semitones (128 to one: 0x4574). Standing (or backwards): 2 down; half speed: its own; top speed: 2 up. The bike is the only caller.
* Ours: `HostSoundPitch` (music.cpp, Windows only so far; other platforms keep one pitch), `SePitch` (audio.cpp), called from rides.cpp beside the engine's `SeMove`.

## 22. Walking with a weapon: not always silent (asked by the SYM chats), 24 Dec; 25 Dec: written in part, potential, not built
* **HCTP** [C]: the armed walk is acts 15030, 15040, 15050, 15060 (`CMotF::WeaponWalk` 0x1d1ca0), one set per weapon class. Classes **3, 6, 11 and 16** have SE 2 twice a
  turn (frames 10 or 11, and 23, of 24); every other class has none. HCTP's own weapons of those classes: chair 4, lid 8 (3), locker door 55 (11), tyre 52 (16). The armed run, 15070, has two SE 2 for every class.
  SYM has the same for 3, 6 and 11 (re_sym_audio.md, request 8).
* **2011**: the armed walk is act 20400, x = its weapon type. In the build 42 logs it posts "walk" / "start_walk" with type 3 (chair) and nothing with type 33 (trash can). FloorSounds
  (32878b4a) takes 20400 for a walk and silences them: wrong for chair, lid, locker door and tyre.
* **To do, after the build that has 551a5958**: a fourth field on the `wepse` line, `wepse <folder> <hit se> <drop se> steps`; a man walking with such a weapon in his hand gets SE 2 for his steps. Open: whether
  2011 posts steps for the types the locker door and the tyre are held as; if not, ours have to be timed by the stride. The table of section 20 has no row for 20400 or 20500 (sym-audio), so
  where the walk's events come from is not known: a log has to tell (asked of hctp-baseline). SYM: classes 3, 6 and 11 only, it has no 16.
* **Written 25 Dec**: `wepse <folder or 2011's weapon number> <hit se> <drop se> [<break se>] [steps]`. `steps` turns the "walk" events 2011 posts in act 20400 into SE 2. Still open: a weapon type
  for which 2011 posts none stays silent (type 33 did in the build 42 logs); its steps would have to be timed by the stride. The break number is for SYM (event 0x18739); HCTP's lines have none.

## 23. The cart's and the motorbike's act sounds were missing (found 25 Dec); written in a3b3eb1d, comes with the next set, not played
* HCTP's cart row in WPON/PROP is 32, 0 [C, read off the disc]: SE 32 for a man hit is right. Act 15110 has SE 32 as a key too (frame 9).
* Up to mods_b47d no set has `actse` lines for the ride acts (act_se.py knew the acts 126xx, 128xx, 129xx up to 12919 and the rooms' objects). The keys on the disc, [act: frame/SE], track 0:
  12944: 3/47. 12956: 4/85 8/2 17/2. 12958: 6/2 21/2 29/1 39/1. 12959: 4/2 14/2 21/2. 12960: 9/32. 12961: 8/48 19/2. 12962: 19/2. 12965: 8/48 19/2.
  12966, 12967: 2/10 7/2 7/48 17/2 24/2 28/3 36/3 36/48 47/2 53/2. 12968: 2/6 15/6 15/5. 12969: 7/2 19/2. 12971: 26/28 26/64 44/28 51/64 63/28 79/28.

## 24. The room's echo on 2011's own sounds (ALL-54, the rest), and the sounds on Android and Switch, 29 Dec: written, potential, not built, run or heard
* **Echo**: the game's finished mix (six channels, 256 samples, 48 kHz) passes sub_82D11398 on its way out; it calls sub_82D11150 with the frame at lr 82D11460
  just before the output call [C]. audio.cpp hooks that one and adds the echo: the chip's own loop at 24 kHz (`ChipEcho`), its 32 registers from
  `<echo folder>/chip.txt` (hctp_echo.chip, written by hctp_music.music_echo). The room and its strength come from the `musicecho` line there already is: no new line.
  A set without chip.txt: no echo, as before. The same code on Windows, Android and Switch. Only the sound that goes out is changed; the match reads none of it.
* Checked outside the game against the converter's own echo, noise under 5 kHz: 0.5 to 0.6 dB louder, the difference 20 dB under the echo; 7 us for a frame of 5.3 ms on this PC.
  It takes in the whole mix: voices, hits, and the pause menu's clicks too.
* **Android** (`audio-player-android-switch.patch`, music.cpp is Main's): every looped sound had a gap at each turn, as the file was opened again; a 16-bit .wav is now read without
  a decoder and goes on from its top. The bike engine's pitch works there and on the Switch. Song and echo are ready before they are let go together. Run on the PC with a
  stand-in for the sound output: 4 turns, 0 bytes differ.
* All sounds are streamed on every system: about 0.3 s (Android), 0.5 s (Switch), 0.4 s (Windows) in memory for each.
