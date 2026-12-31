# WWE 2K24 weapons in the Mod Maker: what full support needs (24 Dec 2026)

For whoever adds "port a 2K24 weapon" to the Mod Maker. It says what the command-line tools do today for the
microphone, what each step needs from the player, and what is still open. Each claim is marked:

- **RUN** seen in a test game (Testing's build b8 = controlled-tests + branch `k24-weapon-motions`),
- **FILE** measured in the game's or 2K24's files,
- **GUESS** not measured.

Background: `K24_FORMATS.md` (2K24's formats), `K24_WEAPON_MOTION_DESIGN.md` (the game side and the first runs).
Tools, all in `port/tools`: `k24_cak.py`, `k24_anim.py`, `k24_weapon.py`, `k24_weapon_motions.py`,
`k24_retarget.py`. Game side: branch `k24-weapon-motions` (not on main; nothing here works without it).

## 1. What the player must own, and what a mod may hold

| Needed | From | May it be inside a shared mod? |
|---|---|---|
| WWE 2K24's folder (bakedfile*.cak, oo2core_9_win64.dll) | the player's own copy | no. The Mod Maker reads it in place and ships no part of it, the Oodle DLL included |
| SvR 2011's `m.pac` (MOT/WE00, MOT/WEAP, MOT/WEAT) and `misc.pac` | the player's own game | no. 2011's own keys are game data |
| The converted body tracks (`m<id>_<y>.bin`) | made on the player's PC from 2K24's clips | they are 2K24's animation in another format: treat as the other games' ported content is treated |
| The weapon tracks (`m<id>_1.bin`, `m15121_2.bin`, ...) | **copies of 2011's own weapon track records, moved in time** | **open, see 8.1**: these are 2011 game data inside the mod's folder |

Licences: Bakery (Nenkai) is MIT, usable with credit. AuroraForge is GPL-3.0: the formats were learned from it,
no code is copied; keep it that way.

## 2. The mod on disk

`Mods\Weapons\<folder>\`

```
manifest.txt     type=weapon / name= / like=<stock weapon id> / pool= / (sounds=, see 8.4)
weapon.pac       the model (k24_weapon.py)
motions.txt      one line a track:   motion <id> <y> <frames> <file>
hold.bin, m<id>_<y>.bin   the tracks
```

Rules the game-side reader enforces (**RUN**: a kit that breaks one is refused or left out, the game goes on):
plain file names only (no folders), every track passes the game's own track check, 1 MB a bank,
a private x (128-191) per mod weapon. `k24_weapon_motions.py set <mod> <game>` runs the same track check in
Python and exits 1 with the reason: **the Mod Maker must run it after every build and show its message.**

`base like` (a line in motions.txt that pulls in every 2011 key of the like's type): allowed only when the
like's type is one a match loads (MOT/WEAP or MOT/WEAT). For a type no match loads (the dumbbell's 58, and 21,
41, 37) it is refused by the tools: those sets in WE00 are unproven and type 58's pick-up walks the holder 3.5
units the wrong way, after which every hit missed (**RUN**). Without the line the mod brings only what it
replaces and everything else plays the steel chair's motion (**RUN**).

## 3. The steps, as the tools run them today

Every command below is in `F:\SvR2011 2K24\out\build_mic_full.sh` (the kit's build script, not in the repo).
`K24_GAME` must be set to the 2K24 folder.

1. **Extract** the prop and the bank: `k24_cak.py` (only the files needed: `weapons.anims`, `ratanim.adefs`,
   `skel_male_std.jsfb`, one base model for the rest pose, the prop's folder).
2. **Model**: `k24_weapon.py <cak dir> <prop> <game> <out> --like 27 --name ...` -> weapon.pac + manifest.txt.
3. **Hold key**: `k24_weapon_motions.py hold <mod> <game> --place x y z --turn x y z` -> hold.bin and the line
   `motion 15020 1 1 hold.bin`: where the weapon sits in the right hand. One key. (**RUN**: in the fist.)
4. **One-person motions**: `k24_retarget.py write ... <clip> --id <id> --hit <frame> --end <frame>`.
5. **Two-person motions**: `k24_retarget.py pair ... <attacker's clip> <victim's clip> --id <id> --start <contact
   frame> --end <frame>`.
6. **Check**: `k24_weapon_motions.py set <mod> <game>` (exit 0 = installable).

Options every motion of the microphone uses: `--events-type 3` (the body track's events come from the steel
chair's motion of that id: the set a match is proven to play) and `--right-hand <pose>` (the right hand's pose
id in every hand event; the left hand is set to the ring idle hand, 10, because the chair is held in both).

## 4. The slots: 2011's weapon motions and the 2K24 clip for each

2011 asks for a weapon motion by id; y is the track (0 the holder, 1 the weapon or - in a two-person motion -
the victim, 2 the weapon in a two-person motion). What each id is comes from the files (root path, hand
height, hit window) and, where marked, from a run.

| id | What it is | Tracks | 2K24 clip (microphone) | Options beyond section 3 | State |
|---|---|---|---|---|---|
| 15020 | the hold (weapon's place in the hand) | 1 | none: one key from `hold` | | **RUN** in the fist |
| 15120 | standing swing, the miss | 0, 1 | `wpn_atk_mic_vs_stand_f_miss` | `--hit 24 --end 100` | **RUN** plays, hit lands. Fingers still open for a moment in the wind-up (8.2); accepted for the first version |
| 15121 | standing swing that connects | 0, 1, 2 | `wpn_atk_mic_vs_stand_f_atk` + `_def` | `--start 24 --end 100 --gap 10.0` | **RUN** both play, victim to his knees (without `--gap`). With `--gap`: **not run** (8.3) |
| 15110 | running attack, the miss | 0, 1 | `wpn_mic_atk_run_vs_stand_f_miss` | `--hit 32 --travel 32 --end 120 --end-turn` | converted 24 Dec, **not run** |
| 15111 | running attack that connects | 0, 1, 2 | `wpn_mic_atk_run_vs_stand_f_atk` + `_def` | `--start 16 --end 168 --end-turn` | converted 24 Dec, **not run** |
| 15080 | pick-up from the floor | 0, 1 | `wpn_mic_pickup_from_ground` | `--start 30 --hit 30 --end 100 --hand-at 3 --end-turn` | converted 24 Dec, **not run**, in its own kit (see below) |
| 15150 | strike at an opponent on the floor (hand goes down to 3-4 units above the mat, **FILE**) | 0, 1 | none fits | | left as the chair's. `wpn_atk_mic_vs_kneeling_f_miss_a` swings 11 units up: it would pass over a lying victim |
| 15010, 15000, 15015 | the weapon lying / standing by itself | weapon only | none needed | | the chair's |
| 15160, 15170 | the weapon let go and falling (weapon track only, **RUN**: asked at the drop) | weapon only | none: 2K24's `wpn_mic_drop_*` are body clips, 2011's drop has no body motion | | the chair's, drop works (**RUN**) |
| 15180, 15190 | jumps with the weapon (root rises 12-13 units) | 0, 1, 10+ | none | | the chair's |
| 15250, 15251 | grapple with the weapon (2-3 people, 5 tracks) | 0, 1, 2, 50, 51 | none (`wpn_mic_cop_*` is another thing: 2K24's own scene) | | the chair's |
| 15490 | 3 tracks, both end 4-10 units ahead: **GUESS** a reversal | 0, 1, 2 | candidates `wpn_atk_mic_vs_stand_f_rev_atk` + `_rev_def` | | not converted: what 2011's 15490 is has not been seen in a run |
| 15500-15502 | **GUESS** throwing / handing over (the holder walks 11 units forward) | 0, 1 | candidate `wpn_mic_throw_miss_a` | | not converted, same reason |

2K24 clips of the microphone with no 2011 slot found: the heavy attacks (`wpn_mic_atk_heavy_*`,
`wpn_atk_heavy_mic_*`; the pair's attacker clip has no name in the bank), the attacks from behind
(`*_vs_stand_b_*`), the four taunts (`wpn_mic_taunt_0x`), pick-up from the apron, drop from the ring,
`nav_mic_grip`, `mgr_mic_slide_ring_in`. Type 58 (the microphone's like) has no id for a heavy
attack or for one from behind (**FILE**); the chair has ids type 58 lacks (15115, 15116, 15122 and more, not
looked into). Those clips could only come in by replacing another slot.

Kits (F:\SvR2011 2K24\out): `full\k24_microphone` = hold, 15120, 15121, 15110, 15111.
`full_pickup\k24_microphone` = the same plus 15080. The pick-up is apart because a wrong pick-up moves the
holder and then every later hit can miss (that is how the first kit failed); it joins the main kit after a run
shows the hit still lands after it.

## 5. How each number was found, so the Mod Maker can find it without a person

A 2K24 frame is 1/60 s; a 2011 key is 2 frames. All of this is **FILE** work the tools could do themselves
(today the numbers are typed in by hand):

- **Pair, `--start` (the contact):** the frame where the attacker's right hand is nearest the victim's head.
  Standing: frame 24. Running: frame 16 (2.2 units apart). 2011 starts the two-person motion at the moment its
  hit window touches the victim, so the pair begins at the contact, not at the clip's start.
- **Miss, `--hit`:** the frame the hit should land on = the contact frame of the same attack's pair, counted in
  the miss clip (standing 24). The running miss runs differently from its pair; 32 was taken from the hand's
  highest point (frame 30) plus the swing down. This is the weakest number in the kit.
- **`--end`:** where the clip has come to rest (the root and the hands stop moving). 2K24's clips idle for 1-2 s
  at the end; that tail is cut.
- **`--travel` (running clips only):** 2K24's running miss runs 45 degrees off the way its first frame's hips
  face. The tool turns the whole clip so that the way gone by that frame is 2011's front. Use the `--hit`
  frame. Nothing is scaled: the microphone's run covers 32 units, the chair's 28, type 58's 21.
- **`--hand-at 3` (pick-up only):** 2011's pick-up starts already bent over the weapon (the chair's first key
  has the hands 8 units ahead of the root, 3.5 above the mat). 2K24's walks up first. The motion therefore
  begins at the frame the right hand is lowest (`--start 30`) and is moved so that hand is where the chair's
  hands are on its first key. **GUESS**: that the game lays the weapon under those hands.
- **`--end-turn`:** 2011's end event (op 82, bytes `52 ll hh`) holds the root's turn about the vertical on the
  last key, 65536 a turn (**FILE**, four stock motions agree within 4 degrees: type 58's 15111 114.8 / 114.6,
  its 15110 -9.7 / -9.7, the kendo stick's 15121 victim 180 / 177.7, its 15490 25.5 / 21). **RUN**: it is
  added to the person's turn when the motion ends (the chair's -9.7 degrees: yaw 0.63 -> 0.46 after 15121). Needed where the 2K24 clip ends turned (the running
  attacker ends 162 degrees round). The victim's end event is left as the chair's.
- **`--gap 10.0` (standing pair only):** **RUN**, from the game's position log (run 20261224-034210, and the
  steel chair's control run): from the pair's first frame the game turns the attacker to face the victim and
  slides the ATTACKER's base back along the line between them until the two bases are 10.0 apart; what is left
  of the way shrinks to 0.6 every 4 frames (measured at +4, +8, +16: 40, 64, 88 % done). The victim's base
  stays; his turn is the attacker's + 180 degrees. 2K24's two are 6.32 apart at the contact, so without a
  correction the attacker slid 3.2 units away from the victim during the hit. With `--gap` both frames are the
  line's and the attacker's root goes forward by what his base goes back. Where 10.0 comes from in the game is
  not found (a standing grapple's is 15); **a running pair's layout is not measured** (15111 has no `--gap`).
- **`--right-hand`:** 226 (right fist) with the chair's events (kit nb3) is the version to merge (Main,
  24 Dec). **RUN**: fist closed at the hip, fingers curled round the handle when raised, but in the wind-up
  (arm across the chest) the fingers are still straight, the microphone lying across them. 210 (ring idle
  hand) is worse: the last two fingers stick out. Neither pose value removes the open moment.

- **`--right-hand 2k24`** (24 Dec): the right hand's pose events come from the clip's own finger bones.
  **FILE**: 2K24's clips do carry finger tracks (`J_IndexF0_R` .. `J_ThumbF3_R`, 19 bones a hand). The tool
  takes the bend at the knuckle and the middle joint of the four fingers from the joints' places (no rest pose
  involved), and picks the nearest of 2011's hand shapes (m.pac MVMT/STAT/99, read from the player's game). A new
  event is written only where 2K24's fingers move 15 degrees. Measured for the microphone: the swing, the hit and
  both running clips hold ONE grip from the first frame to the last (the fingers move at most 2 degrees), bends
  68 70 / 90 56 / 90 55 / 86 46 - nearest shape 203 (the tight fist), 17 degrees a joint off; 226 is 18 off and
  looser at the knuckles (65 against 68-90). The pick-up goes from a half-open hand (225) to 203 one key later.
  So 2K24 gives no reason for an open moment: the swing should ask for one shape once, or for none.
  `--right-hand none` writes no right-hand events; `--hand-every <keys>` asks again every so many keys.
  **Not run**: kits `full_f1` (2k24: 203 once), `full_f2` (none), `full_f3` (203 on every key).
  What the open moment is, by the pictures of nb3 (shots at +3, +7, +11, +15 of 15120): a tight fist at +3 and
  +7, open at +11, curled at +15. A guess, not traced: a CHANGE of shape passes through the open hand, and the
  hand held before the swing is not 226. 2011's own one-handed swings all ask 226 once on key 0, the dumbbell's
  too - but no match loads the dumbbell's type, so its swing was never seen by its makers.

Per weapon, by a person or a preset: `like=` (which stock weapon it behaves as), the hold key's place and turn,
`pool=`, and later `sounds=`.

## 6. What the Mod Maker screen needs

1. Pick the 2K24 folder (remember it), check `oo2core_9_win64.dll` is there, list the props (Props/<id>_<name>).
2. Pick a prop -> model preview, name, `like=` from a short list of stock weapons a match loads motions for
   (so that `base like` becomes possible later), pool.
3. A hold step: the weapon in a fist, three place and three turn numbers with a live preview. For the
   microphone the numbers exist; for another prop they do not.
4. A motion list = section 4's table for the chosen weapon class: each row has the clip found by name, its
   frames filled in by the rules of section 5, a preview (`k24_retarget.py preview` draws both people and the
   weapon line), and an on/off switch. Rows whose state is not **RUN** start off.
5. Build -> run `set` -> show its verdict -> install to `Mods\Weapons`.
6. Say plainly on the page: needs a game build with own weapon motions; online plays the like's motions.

Clip names: a weapon class has a short word in 2K24's names (`mic`). Two orders exist for the same class:
`wpn_atk_<word>_...` and `wpn_<word>_atk_...`. The victim's clip ends `_def`, the attacker's `_atk` (or `_a`),
the weapon's own track `_w` / `_wpn` (not used: 2011's weapon tracks are used instead), the miss `_miss`, a
reversal `_rev_*`. 74 clips of weapons.anims have no name (K24_FORMATS.md). **Only the microphone's class has
been read; other classes' words and clip sets are not listed yet.**

## 7. Tests a new weapon needs before its rows may default to on

Testing's scripted tests (F:\SvR2011 Testing\probes): `k24_step0` (the stock like under a private x: same
health as plain), `k24_mic_nb2kit` (pick-up, hold picture, swing, hit lands and takes the stock health, 2 shots
inside 15121, drop, second start of the game, the steel chair with and without the kit). Still to be written:
a running attack (miss and hit), a strike after the pick-up from the mod's own 15080, a CPU holder.

## 8. Open

Before the merge (after 2.3.0), Main's list: the hit sound chosen by the user's ear, and a run with the CPU as
the holder. Kit nb3's settings are the version to merge.

1. **2011's data inside a finished mod's files.** Decided by Main, 24 Dec: none of it may be in a mod that is
   shared or that the Mod Maker makes; until the game builds it from the player's own files the kits are
   private test kits. What a kit holds today that comes from 2011's files:
   - the weapon tracks (`m<id>_1.bin`, `m<id>_2.bin` of a pair): the like's own records, moved in time
     (28-70 bytes a track);
   - the EVENTS inside every body track (`m<id>_0.bin`, a pair's `_1.bin`): the steel chair's event bytes for
     that id (hand poses, sound and effect marks, the end event), moved in time; only the hand poses and the
     end turn are ours;
   - `weapon.pac`: built on a stock weapon's pack (`k24_weapon.py --template`, default 87 the drink cup): its
     node and material frame are 2011's, the mesh and texture are 2K24's;
   - `hold.bin`: ours (one place and turn), with the like's event bytes if its hold key has any.
   To build (k24-weapon-motions, one commit, after 2.3.0): the mod names the slot, the like, the events' type
   and the moved frame numbers; the game takes the records from the player's m.pac when it loads the mod (one
   code path for PC, Android and Switch), logs a clear line when m.pac lacks the track, and the weapon then
   plays its like's motions. The same question for weapon.pac belongs to every weapon mod, not only 2K24's.
2. **Right hand in the wind-up**: still open for a moment with every events set and pose tried (**RUN**, nb2,
   nb3, nb4). The handler of the hand event (op 21) is not traced. The real fix would be 2K24's own finger
   data for the clip (not read yet); Main: fine for the first version, no more test rounds for it.
3. **Attacker's place in 15121**: cause found (section 5, `--gap`), the corrected track is in the kit, not run.
4. **Hit sound**: 2011 names weapon sounds by a fixed list of weapon ids. The hook is on main (c06ba36a: a mod
   sounds as its `sounds=`, else its `like=`) and merged into k24-weapon-motions (aae602b0, not built yet).
   The dumbbell 27 is not on the list, so the microphone needs `sounds=`: the kits have `sounds=102` (the
   sledgehammer's) as a first pick, **not heard**; the user chooses by ear.
5. **Online**: both sides play the like's motions by design; a by-the-match x is not built.
6. **Arms**: no arm IK; hands are 1.4-1.8 units off 2K24's place on average (the two skeletons' proportions).
7. Everything in section 4 marked "not run".
