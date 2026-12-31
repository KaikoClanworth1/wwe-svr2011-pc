# SYM backstage converter (SmackDown! Shut Your Mouth, PS2 PAL SLES_512.83 -> SvR 2011 room mods)

Everything is made from the player's own disc image and 2011 game folder. Nothing converted belongs in git: output goes to a
work folder outside. HCTP's tools (`../hctp/`) are used as a library and not changed.

## Commands

```
py build_all.py  <disc image> <2011 pac folder> <work> <mods> [--jobs 1] [--no-worlds] [--no-pictures] [--no-sound] [--gate <script.ps1>] [--svrmod <folder>]
py build_room.py  <disc image> <2011 pac folder> <work> <mods> [room ...]      one row mod per room; no room: all 14 areas
py build_world.py <disc image> <2011 pac folder> <work> <mods> [symworld|symcity|symwinter ...]      no name: all three
py shots.py       <work>/unpacked <mods> <pictures> [room ...]                 four views of each room, drawn from the mod itself
py shots.py --best <work>/unpacked <mods> <pictures>                          the best view of each room, and all on one sheet
py sym_motion.py  <bank> [act ...]                                             list a motion bank
```

`build_all.py` does everything: unpacks, builds the weapons, all rooms and worlds (`--jobs` at a time, up to 2 GB each), sound, the pictures and, if asked, the
packages. The others do one part. `build_room.py` and `build_world.py` expect the weapons to be there already (`sym_weapons.py`).

Room number = stage + 100. Of the 2011 folder only `gm.pac`, `bg/bg78.pac`, `bg/bgEtc.pac` (weapons) and `menu/MatchHD.pac` are read. A room takes about 30
seconds, a world a minute or two. Never build the same room twice at once: a build deletes its folder first.
Set `PYTHONIOENCODING=utf-8` when the output goes to a file.

## Files

| file | does |
|---|---|
| `sym_unpack.py` | disc image -> stage folders, motion banks, the program |
| `sym_tables.py` | names, worlds, key ranges; tables read from the program; the 50000 / 50001 texts |
| `sym_stage.py` | room models, light and collision -> what `hctp/world_stage.py` takes |
| `sym_gates.py` | gates as `door` lines, exit acts, door leaves |
| `sym_gimmicks.py` | placed objects: `prop`, `gkey`, `gcar` and `gim` lines |
| `sym_lines.py` | places, posts, drops, the train, Plaza B's vehicles for SYM's own room code |
| `sym_fx.py` | emitters -> 2011 effect scripts, `fx` lines |
| `sym_motion.py`, `sym_acts.py` | motion banks; which act goes on which key |
| `sym_weapons.py` | the 21 weapons of the rooms as weapon mods in `<mods>/_hctp_weapons` |
| `build_room.py`, `build_world.py`, `build_all.py` | put it together |
| `sym_pack.py` | `.svrmod` packages |
| `sym_sound.py`, `sym_music.py` | sound (docs/sym_modding/40_audio.md) |

Formats: `re/re_sym_formats.md`. What the objects do: `re/re_sym_rooms.md`, `re/re_sym_vs_hctp.md`. What is in a mod and the
limits: `port/docs/sym_modding/20_rooms.md`.

## Traps

- Texture names match whatever their case.
- Exit acts are u16, the gate map is bytes.
- Gate 119 stands twice in the Corridor: the second is 1119, men arrive at the first.
- Gate 140 leads into Station and has no way back in SYM (the train is): gate 900 is ours, a stand-in for the train.
- Lockers rest on motion p2, everything else on p1.
- Parked cars: a bone comes before its parent in the file; put parents first or the parts fly apart.
- Four rooms have no floor triangles: "no floor under a gate place" is no fault there.
- Plaza B's bike and cars are in no stage folder: BG.PAC group `SOBJ`, each with its own textures, and the two cars use the same names.
- `SVR2011_SVRMOD` must name `svrmod.exe`: every build packs its models with it.
- A rebuilt room is silent until `sym_sound.py` has run on it; `build_all.py` does that. `actsrc.txt` in a mod tells it where each act came from.
- A mod folder is deleted and written anew by every build.
- The pictures come from our own renderer. It matches motion tracks by place in the file, so an odd car pose there need not be
  one in the game.

## Gates that stay shut

A gate that leads out of its world has no `door` line: it stands there and does nothing.

- `symworld`: Corridor 118 (arena), Corridor 135 (Plaza), Corridor 142 (arena), Corridor 143 (arena), Parking 123 (Plaza)
- `symcity`: Parking 128 (Outside Corridor), Corridor 118 (arena), Corridor 119 (Outside Corridor), Corridor 137 (VIP Room), Corridor 138 (Locker Room), Corridor 142 (arena), Corridor 143 (arena)
- `symwinter`: Parking 128 (Outside Corridor), Corridor 118 (arena), Corridor 119 (Outside Corridor), Corridor 137 (VIP Room), Corridor 138 (Locker Room), Corridor 142 (arena), Corridor 143 (arena)

The Corridor's 142 and 143 and 118 lead to the arena, which no backstage mod has.
