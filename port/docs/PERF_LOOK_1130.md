# Performance look, 30 Nov - 1 Dec 2026

The user asked for a look at the game's performance and what could be improved, then said "do all" to the six
candidates. This is what was measured, what was changed (branch `perf-1130`, nothing in 2.2.7), what is proven and
what is not. Kit: `E:\SvR2011 Work\perf1130`.

## Where the CPU time goes

Main e0ec9ae1, D3D12, 1280x720, hidden test matches. Thread CPU time and stack samples (the PC was busy all through,
so frame rates are not baselines; in the one quiet moment the 1v1 held 60.0 fps).

| scene | whole game | render thread F800005C | logic thread F800002C |
|---|---|---|---|
| 1v1 match | 1.3-1.5 cores | 30-36% of a core | 25% |
| 6-man match | about 1.9 cores | 39-49% | 40-44% |

- About three quarters of all CPU time is the recompiled game code. The logic and job threads are 90-100% game
  code. The render thread is the game's own D3D layer (39-47%), our renderer (about a third) and the driver (about 15%).
- The logic side is flat. The largest single items: two per-thread command-list look-ups (`sub_826DFFA0`,
  `sub_826E0060`, each calling the four-line `sub_826A5ED8`), the game's memcpy `sub_8215A000` (4-8.5% in samples),
  the register save / restore helpers (3-5%).
- The GPU Commands thread (10-17% of a core) was the SDK writing shader constants one register at a time.
- The render thread's 0.1 ms poll while it waits for the next frame makes about 1,900 wake-ups a second, but it is
  asleep there, not burning CPU: not a candidate.

## The six

| # | change | state | proof |
|---|---|---|---|
| 6 | `process_priority` 1 (above normal); hidden test games stay normal | fd59e37e made it the default; for 2.2.8 it stays 0, the player's choice (Main, 14 Dec) | measured on 5 Oct (two busy cores: 55 -> 59 fps); not re-measured |
| 3 | the game's memcpy runs as the host's, for ranges that lie apart | committed 6c5c1e25 | exact: 4,000 random copies and 2.42 M real copies done both ways, 0 different. Speed gain not measured (see below) |
| 4 | buffer look-ups through a last-used memo | committed 3b541245 | one run: renderer 2.1-2.25 ms a frame with it, 2.4-2.65 without - inside the noise below |
| 5 | SDK: float constants stored in one go on D3D12 / D3D11 | patch file, committed 03ce8ca4; Main applies it to the shared SDK after 2.2.7 | GPU Commands thread about halved in 5 pairs (D3D12 match 0.58-0.68 vs 1.16-1.49 ms a frame); match frames draw correctly on both |
| 1 | compiler: ThinLTO, direct calls, PGO | build options, off (59e9a25d, 8c32a7e6) | gain unproven - see below |
| 2 | registers as locals (the Switch build's code generation) | option `SVR2011_NV_LOCALS` + a mirror build; not measured | - |

Found on the way: `rtwm_streak.cpp` read its caller's r26 straight from the context, which is stale on Switch
(branch `switch-r26-brawl` 0bf04045).

## What the measurements can and cannot show

The A/B numbers of the first night came from a 20 s window of an unscripted CPU-vs-CPU match. That is different
work every run: the same normal exe gave 15.3 to 21.8 ms of CPU a frame across the night. A whole-run trace with a
55 s match window still varied about 15%, and the last 40 s before the bell are not the same scene every run
either (2x swings). The PC was 21-100% busy with the user's own game and other test games, and CPU time for the
same work rises when a core's second thread is busy.

So:

- Solid: the memcpy's correctness (exact check), the float-constants change (a 2x effect on one thread).
- Not shown either way: ThinLTO alone, ThinLTO + direct calls, the memcpy's speed, the buffer memo, PGO.
  PGO's two rounds: -12% (first, rough profile) and then 0% in the 1v1 / -6% in the 6-man (clean profile).
  The early "entrance" figures were samples of menus and loading (the cue line is logged when the script is
  loaded) and mean nothing.

To settle the few-percent questions: one quiet session (the user not playing, no other test games, both test
folders): the two builds run at the same time on separate cores, the same scene, about ten pairs, swapping which
folder gets which build, so that PC load is common to both. Match replay can be added for the same inputs.

## Why ThinLTO alone does nothing, and what direct calls are

Every recompiled function `sub_X` is a weak, never-inlined alias of its body `__imp__sub_X`, so that a hook can
take its place. No call between game functions can inline, with or without LTO. `SVR2011_DIRECT_CALLS`
(`tools/direct_calls.py`) sends calls to functions nobody in `port/src`, `switch` or `android` names (54,261 of
55,963) to the bodies. Those functions' names become strong symbols, so a hook the scan missed fails the link
instead of being skipped. The function table and mid-function hooks are unchanged.

## PGO, if it turns out to pay

`SVR2011_PGO_GEN=<folder>` builds a counting game (it writes its profile every 20 s, since test games are stopped,
not closed); `llvm-profdata merge`; `SVR2011_PGO_USE=<file>` builds with it. Once the SDK is built, a profile-use
build of the game's code takes about 10 minutes on four cores.

What a release would need - the user's decision, after the quiet session shows whether there is a gain:

- **A stored profile** in the repository (22 MB). It goes stale slowly: a function whose code changed since the
  profile was taken is compiled without it (the compiler's "out of date" warning, which the option silences) and
  the build still succeeds. No wrong code comes from a stale or missing profile - it only steers optimisation.
  New code simply gets no profile until the next training.
- **Or a training run per release**: a counting build, a few scripted matches, a merge, then the release build.
  About 30 minutes more per release, and always current.
- **Android needs its own.** Measured: the NDK's clang 21 cannot read the PC's clang 23 profile; after converting
  it, about 90% of functions are rejected as not matching (268 of 293, 279 of 314, 298 of 318, 271 of 301 in four
  generated files). So Android would need a counting APK and a training run on a phone, as the Switch build has.
- Any build whose code layout changes this much needs the same-results proof before release: a LAN lockstep pair
  with one game per build.
