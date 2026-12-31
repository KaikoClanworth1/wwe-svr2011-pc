# SYM backstage in SvR 2011: what was found and how it fits a mod

For the Mod Maker's developers and for modders. SYM is WWE SmackDown! Shut Your Mouth (PlayStation 2). This file is kept
while the port is made (the user, 23 Dec 2026: "keep a .md file of everything you find so we can add support to mod
maker"). It follows `HCTP_MODDING.md`: read that first; this file says only what SYM adds or does differently.

Each chat writes its own section file in `port/docs/sym_modding/` and the main chat assembles them here. Every section
has the same six parts: 1 what it adds, 2 how it was done, 3 what is in the mod, 4 what is data and what is still
hard-coded, 5 how it fits a `.svrmod`, 6 state (played / aid only / written, never run).

| file | owner | covers |
|---|---|---|
| `10_source.md` | sym-rules | SYM's disc layout and rules against HCTP's: stages, gates, objects, acts, what a tool must read |
| `20_rooms.md` | sym-rooms | the converter: formats where they differ from HCTP's, tables, commands, worlds, limits met |
| `30_code.md` | sym-code | the per-room hook, SYM's own kinds (train, cars, snow, The World, Boiler Room) |
| `40_audio.md` | sym-audio | music and sound containers, room beds, place sounds |
| `90_testing.md` | whoever runs the tests | what was tested how, per function |

Nothing from the disc in this file or in the repository: formats, offsets and our own numbers only.

## State, 24 Dec 2026 (night)

- Converted: all 14 rooms (our numbers 120, 122-129, 132-134, 136, 138) and three worlds (symworld, symcity, symwinter);
  sets in `E:\SvR2011 Work\sym\mods_2`, four `.svrmod` packages in `E:\SvR2011 Work\sym\svrmod` (not for playing yet:
  the test exe does not read the weapons inside a package).
- Game code: `port/src/sym/*` plus small edits in the HCTP core, each inactive without a `game sym` line
  (`port/tools/sym/re/core_edits.md`). Three test builds; the third is `E:\SvR2011 Work\sym\exe_s3` (65eb461b),
  notes in `port/tools/sym/re/build_notes.md`.
- Played in hidden games on the third build: every room and world once, no crash; all "aid only". Without aid: a ring
  match and a stock backstage room after a SYM room, and the Corridor's turning camera over two thirds of the ring.
  The table per room and function, the open faults and "How to play it" are in `sym_modding/90_testing.md`.
- Things a Mod Maker must know that HCTP did not need: a room's `game` line and the camera's `pivot` (ten rooms turn
  their camera), SYM's own gate scene, furniture made solid by balls per weapon number (found, not yet in code),
  the `w` model flag that hides outer walls from the match camera. Each is in its section file.

## Kept as SYM has it (not faults of the port)

The user decided on 24 Dec 2026, asked by Main about the Corridor's far camera: "Keep it SYM". No limit on the camera's
distance and no addition. Main applies the same to the Station's map board.

- **Station (123): the camera can stand behind the "Manhattan Bus" map board** and show a blurred grey picture while both
  men stand at the platform's edge. SYM's own match camera rule puts it there too (run offline with the men at the same
  places; 1 of 500 random placings); SYM's camera does not avoid objects and only cuts away what is closer than 1 unit.
  Not compared with a PS2 picture. A camera that goes round the board would be an addition. Detail: `sym_modding/50_camera.md`
  section 14.
- **Corridor (120): black above the block and past the floor's edge** is SYM's own (a dark lid, no ceiling; the outer
  wall is hidden from the match camera). Detail: `port/tools/sym/re/re_sym_rooms.md`.
