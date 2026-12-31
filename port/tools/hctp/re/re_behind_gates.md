# What stands behind each gate (door scenes)

23 Dec 2026, for the user's note "Walking into blackness needs fixing in the real game there is SOMETHING behind those doors."
**[C]** decoded from the disc or read in code, **[L]** likely, **[G]** guess. Offline work: the disc's stage models drawn from
our own door shots. No game was run.

## Short answer

- **The disc has a piece behind every door.** Room 30 model 42, room 31 model 43 and room 32 model 41 are small corridor
  pieces: floor, back wall, painted band [C data and picture].
- **The open ways have their street, skyline or wall too** [C].
- All of them carry the letter `w` in 50001 ("in the game, shown by the move cameras only" [C, the file's own legend]). So
  `build_world` leaves them out (`HCTP_DROP_W`). Room 30's piece is in the mod, at parking id 17, but with its `w`, so 2011 does
  not draw it in play.
- `re_doors.md` 2 said "none of these matter to the door scene". **That was wrong.**
- **HCTP draws them in the door scene** [C, hctp-rules]: each exit act has a moving camera of its own on the disc, and that
  camera (`CCamMot`) turns the `w` models on. `e` stays off. The clear colour is black in every room.
- So HCTP **has** door cameras. `re_doors.md` said it had none: their bank ids carry bit 14 (act | 0x4000), channel 50.

## The original door cameras (use these; they replace our made-up shots)

`door_shots.py` reads them from the player's disc and writes them as lines in world units. Checked offline against the decoded
track: at most 0.15 units and 0.3 degrees off. The axis order was confirmed by the pictures: level (3.8 degrees of roll at
most, left out), and on the man all the way [C data, L that nothing else moves the view].

| act | gates | the shot |
|---|---|---|
| 15900 | 202 | close behind his side, through the doorway, creeping in |
| 15907 | 203 | from high up, sinking to the height of his head |
| 15902 | 204, 205 | close behind his side, through the open double door |
| 15919 | 206, 207, 208 | stands still and low, turns with him: first the room behind him, then the way out |
| 15909 | 209, 210 | from ahead of him; he runs at the camera and past it, and it turns after him |

The lens is 26.4 degrees high on a 4:3 picture (field number 56). At 204 and 205 a strip at the left edge has no model behind
it: the open left leaf hangs there.

## Per gate, from our own old and new shots

(Only for a game without `doorpath`.)

"Empty" = share of the opening where nothing is drawn, today -> with the pieces, from the shot named.

| gate | room | missing HCTP models | what they show | empty | shot |
|---|---|---|---|---|---|
| 202 | 30 | 42 | corridor, blue and green band | 87 % -> 4 % | **new** (from the old one 82 % stays empty: it looks past the piece) |
| 203 | 32 | 41 | corridor, grey walls, brown rails | 81 % -> 0 % | as it is |
| 204 | 30 | 42 | wide corridor, blue and green band | 94 % -> 0 % | as it is |
| 205 | 31 | 43 | corridor, block wall, blue base | 91 % -> 0 % | as it is |
| 206 | 31 | 4, 12, 3 | front wall, flight cases, the far part | 54 % -> 0 % | as it is |
| 207 | 34 | none | the station steps, drawn already | 8 % -> 8 % (behind the lit windows, empty on the disc too) | as it is |
| 208 | 35 | 31, 34 | the shopping street and the clock tower | 54 % -> 0 % | as it is |
| 209 | 34 | 41, 40 | skyline | 62 % -> 5 % | **new** (from the old one 35 % stays empty) |
| 210 | 33 | 26, 19 | the buildings across the street | 65 % -> 3 % | **new** (from the old one 14 % stays empty) |

## Spec 1: converter (`hctp_fake56.py`, `world_stage.py`, `build_world.py`)

1. For each room take these models into **one model of their own, parking id 15** (free in every room of both worlds):

   | room | 30 | 31 | 32 | 33 | 34 | 35 |
   |---|---|---|---|---|---|---|
   | HCTP models | 42 | 2, 3, 4, 12, 43 | 41 | 19, 20, 26 | 40, 41 | 31, 33, 34 |

   Room 30's 42 moves from id 17 to 15, so the rule is the same everywhere. All other `w` models stay out.
2. Flags `n w`. **Keep the `w`**: without the game's new code nothing then changes in play. Room 31's model 4 is the wall between
   the camera and the room, so it must never show in play.
3. **Do not send their see-through parts to the shared layer 19** (`split_alpha`): that layer is always drawn, so pieces of them
   would hang in the room in play. Keep every part in model 15. It concerns room 31's `yuka04-06` (road markings), room 34's
   `bill01_01/02/07`, `bill02_03/05`, `bill03_01` (whole house fronts: they must stay solid to the eye, so no plain cut at
   128 without looking at the result) and the cut-outs `wal03_01` and `en_sa02`.
4. No collision for them. The exit act ignores walls, and nobody else goes there.
5. A line per room in `hctp.txt`, after its `room` line: `behind <stage model>` with the world's number (20k + 15).
   Example, room 31 as second room: `behind 35`.
6. `door_shots.lines(unpacked, did, gate, way_out, act, last)` after each `door` line. `last` = the act frame of black.
   Lines: `doorpath <gate> <act frame> <eye x y z> <target x y z> <fov>`, 2 to 52 a gate, 182 in hctpworld without `last`.
   `doorcam` lines stay beside them for older games.
7. Fade times as on the disc: 68 30 98 for the doors, 93 30 123 for 206-208, 103 30 133 for 209 and 210. So `FADE_GATE` goes.
8. `DOORCAM_GATE`, the fallback; the other six stay:

   ```
   202: ((101.51, -46.00, -464.19), (108.51, -40.56, -531.36), 56)
   209: ((61.00, -17.60, -372.00), (14.14, -12.09, -427.96), 56)
   210: ((74.50, -16.00, -400.00), (14.61, -9.73, -342.62), 55)
   ```
   The new 202 shot also has no crate stack (218_16) between the camera and the man.
9. Cost: 29 to about 1,160 triangles and 3 to 51 mesh parts a room (under the 64 of `MAX_MESHES`), textures 128 x 128 or smaller. The world is 13.4 MB of the
   converter's 17 MB; check the size after the build.

## Spec 2: game code (`room_data.cpp`, `HctpWorldVisibility`)

1. Read `behind <model>` into the room (default none).
2. While `DoorSceneActive()`, take the letter `w` off the current room's `behind` model; put it back when the scene ends (at black,
   with `DoorSceneSwitched`), and on a restart. 2011 sets that letter with `sub_8252FED8(id, 1)`;
   `(id, 0)` clears it (bit 2 of the flag record's byte 6, read in the asm by svr-fighter, 23 Dec). Only 2011's stage reset sets
   it, for 2, 5 and 18, so model 15 is safe. Drafted for build 43 (`core-43-behind-doors.patch`), not built or run.
3. The switch must be in place in the scene's first picture, or the opening flashes empty.
4. Read `doorpath` lines. A gate that has them uses them and not its `doorcam` lines: eye and target go straight from one line to
   the next, by update (two to an act frame), so the shot does not step. The last line holds.
5. With a `doorpath`, leave out the early fade (`kOutPast` / `kOutFade`): the disc's camera stays on the man, and the disc's
   fade frame counts. The hard cap of 600 updates is far above the longest act.
6. **Hide the other wrestlers during the scene, as HCTP does** (`+0x188` bit 0: no update, no draw), and show them under black. The
   doors' shots see 3 to 27 % of the room's floor, the open ways' 38 to 85 %, so a waiting man would often stand in the picture.
   In 2011 `sub_82195218` draws a wrestler and leaves out one whose +2704 is not 0; where that word is 1, `sub_822740A0` draws him
   see-through [C asm, svr-fighter]. The game sets the word anew every frame, so the draft holds back the two draws instead. What
   the hidden men carry is hidden too.

Points 4 to 6 are drafted for build 43 (`core-43-doorpath.patch`), not built or run. A gate with `doorpath` lines needs all three
fade numbers in its `door` line; without them the fade falls in the act's last 20 updates. `gate_line` always writes them.

7. Draw flags otherwise unchanged; no fog and no background colour is needed.

## What to look at in the first test

- All nine gates: the piece is there from the first picture to black, and is gone after the fade-in.
- In play, rooms 30 to 35: nothing new in view, most of all room 31's front wall and room 35's street.
- All gates: the shot runs smoothly, does not go through a prop or a wall, and nobody else is in it.
- The waiting men's **shadows**: they are drawn elsewhere, so they may stay on the floor (206 to 210 show most floor).
- 209, 210: he runs past close to the camera; look for a clipped body.
- Fallback shots at 202, 209, 210. The numbers pass the offline check (opening in, body in, nothing between). Moving the camera
  5 units cuts a corner of the opening or his first step at the worst, never hides him.
- 202: the room's black cover (model 4) and the leaf, half open toward him, do not hide the corridor [L].

## How it was checked

Scripts in `E:\SvR2011 Work\hctp\doorcam\` (not in the repository): `srcview.py` draws the disc's models in our coordinates,
`behind.py` compares with and without the `w` models, `search2.py` finds shots, `final.py` draws the nine, `shots_behind.json` holds
the numbers. Pictures in its folder `behind\` (disc art: never commit them).
