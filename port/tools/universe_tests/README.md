# Extra Universe Mode test scripts

Hidden, muted test games through `tools/dev/svrtest.ps1` (scripted pad input only, CPU cores 8-15), each run on a copy
of a months-in Universe save; every script writes `<kit>\proof\<name>\summary.txt` with "result: as expected" or
"OFF PLAN" per run. What each covers: `docs/EXTRA_UNIVERSE_ADDONS.md` section 7.

They run the debug build `out/build/DebugSuiteUni/svr2011_dbg.exe` (build it first; `tour_round2.ps1` refuses a build
older than `src`).

**The kit** - set `SVR2011_UNIVERSE_KIT` to a folder holding:

| Folder | What |
| --- | --- |
| `saves_months` | a copy of a Universe save some months in (`SaveData.dat` + `.universe\`) - your own game's data, never a player's, never in the repository |
| `ud`, `ud1` | userdata folders the scripts fill from `saves_months` before each run |
| `shows_edit` | show mods for the custom show runs (`ecw`, `hh`, `nxt` folders, each a `manifest.txt` - see `docs/EXTRA_UNIVERSE.md` 7) |
| `proof` | made by the scripts: logs, shots, summaries |

```powershell
$env:SVR2011_UNIVERSE_KIT = "E:\SvR2011 Work\universe"
powershell -ExecutionPolicy Bypass -File .\third_tests.ps1
powershell -ExecutionPolicy Bypass -File .\tour_round2.ps1 -Chain N
```

**From a git worktree**, also set `SVR2011_SVRTEST` to the main checkout's `port\tools\dev\svrtest.ps1`. Otherwise
the worktree's own svrtest makes its own game folders (about 1.2 GB each) inside the worktree, not the shared ones.

Two test folders at most (`runs\svrtest\game` / `game2`); start two scripts about 90 s apart. `udump.py` prints a
save's Universe day and places (used by `rs_tests.ps1` and `tour_round2.ps1`).
