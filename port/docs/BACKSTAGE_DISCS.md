# tools/backstage_discs.py: the backstage rooms from a mod maker's own discs

Only the maker of a mod needs the discs; everybody else installs the .svrmod (the user, 25 Dec 2026: "only mod makers need the discs since they make the
weapons into a mod to be used in .svrmods format").

The command behind the Mod Maker's page **Arena > Rooms from your discs** (`modmaker/backstage_discs.cpp`). It checks the discs and
the tools, runs HCTP's and SYM's converters, joins their sets with `hctp/pack_combined.py` and leaves one mod in layout 1
(`hctp_modding/95_svrmod_package.md` 9.5): one big mod for both games (the user, 25 Dec 2026). `tools/dev/backstage_discs_standin.py` answers in its place for pictures of the page; it makes no rooms.

| part | whose |
|---|---|
| the page; `backstage_discs.py` (checks, order, progress, joining with the installed mod, clean-up) | Mod Maker chat |
| `tools/hctp/convert.py`; the packer (`hctp/pack_combined.py`, `hctp/pack_svrmod.py`, 95_svrmod_package.md) | hctp-effects |
| `tools/sym/convert.py` | sym-rooms |

All of them: stdout one JSON object; stderr `progress <0-100> <text>` lines and the log; exit 0 ok, 2 something is missing or wrong
(nothing was written), 3 failed. `error` is for the player: plain sentences, no paths, no traces.

## The page calls

    py tools/backstage_discs.py check --src <disc> --game <2011 folder>
      {"ok": true, "game": "hctp"|"sym", "serial": "SLES_520.36", "name": "...", "mod_mb": N, "work_mb": N, "warnings": [...]}
      ("minutes": N is shown when it is there)

    py tools/backstage_discs.py make --game <2011 folder> --out <new folder> --work <folder> --hctp <disc> [--sym <disc>]
      {"ok": true, "out": "...", "rows": [...], "warnings": [...]}

    py tools/backstage_discs.py save --mod <mod folder> --out <file.svrmod> [--name <text>] [--author <text>] [--version <text>]
      {"ok": true, "out": "...", "bytes": N, "files": N, "rows": [...]}

- The page shows every line of `warnings` word for word.
- `check` finds the game by the disc's id and runs its converter's `--check` (an unknown id: both converters are asked). The page asks for twice every `mod_mb` (the
  converted rooms and the finished mod lie side by side at the end) plus the larger `work_mb` (a converter's other work files) before it starts.
- `make` says everything that is missing at once and checks every disc in full (each converter's `--check`) before it writes anything.
- `--hctp` is always needed: Shut Your Mouth's rooms take the weapons and the cart from Here Comes the Pain's (Main, 25 Dec).
- Without `--sym` the mod has only Here Comes the Pain's rooms. The page then offers no saving: a .svrmod is always the full mod.
- The rows are those the converters name in their answer (`rows`), in that order; those of `GAMES` when an answer has none.
- `--out` exists only when the whole mod is there. A folder already there is cleared only when it is empty or this mod's (`id=backstage_classics`); else the run stops first. The page then puts it in the installed one's place and keeps it on or off (new: off).
- `save` writes every file of a mod deflated, without `disabled` and dot files, and changes only `name=`, `author=` and `version=` in the mod's own manifest, which `match.txt` doesn't
  cover. It works `match.txt` out again first and refuses rooms that no longer agree with it, then reads the file back and compares it. The page adds the Mod Maker's own check.
- After a stop or a failure `--work` stays and the same command goes on from there. When the disc or a converter changed, it starts again. After a success it is removed.

## What a converter answers to

    py tools/<hctp|sym>/convert.py <disc> <2011 folder> <set folder> --work <folder> [--check] [the game's own `args` in GAMES]
      {"ok": true, "warnings": ["<for the player>"], "mod_mb": N, "work_mb": N, "minutes": N}                              (SYM also gets --hctp <HCTP's set> when both discs are given)

- `--check`: everything the converter needs from the disc, the 2011 folder and the tools; writes nothing.
- The set folder is what `Mods/Backstage` would hold: a folder for each row in `GAMES[...]['rows']`, `_<game>_music`, `_<game>_sounds`, `_hctp_weapons`.
- The same command again goes on after a stop. The tools come by `SVR2011_SVRMOD`, `SVR2011_VGMSTREAM` and `SVR2011_FFMPEG` (ffmpeg's folder is also first in PATH).
- Runs on Setup's Python: the script's own folder is **not** on `sys.path` there, so each script that imports a neighbour adds its folder itself.
- Only .py files are shipped (`package.ps1`: `tools\hctp`, `tools\hctp\mot`, `tools\sym`). No bash, no compiler, no prepared data from a disc.

## Disc versions

**Whether a disc can be used is its converter's decision**, never the page's or this command's (Main, 24 Dec). The disc converted and tested is taken as it is
(SLES_520.36, SLES_512.83). A modded copy or another release goes through the converter's checks of everything it goes by: when all is there it is converted
with a warning ("This version of the disc hasn't been tried by us yet." / "This disc differs from the original (a modded or untried version)."), when not it is
refused with what differs. `ids` in GAMES only say which game a disc is.

Measured on 24 Dec 2026: HCTP 225 MB, work 460 MB, 14 minutes, 1.5 GB of memory; SYM 196 MB, work 65 MB at the end of the run (100 said), 8 minutes, 706 MB.
The shares of the progress bar are the minutes. The numbers in GAMES are only used when a converter's `--check` gives none.
