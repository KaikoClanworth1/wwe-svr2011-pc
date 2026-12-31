# SYM rooms over LAN: what hctp-baseline's kit needs from us

The kit is the shared one, `svrtest.ps1 lan` from Online's worktree; hctp-baseline runs it (on m3 or later, after HCTP's own C1 is clean). No game here has been played yet.

| Option | Value |
|---|---|
| `--mods` | `E:/SvR2011 Work/hctp/lan_m33/set` (hctp-baseline, 29 Dec: mods_b55 and mods_13 in one package, its match.txt inside; entries symworld, symcity, symwinter, sym138). To be made again after mods_14 |
| the room | through the lobby, as players do: `--p1 none`, `SVR2011_TEST_BACKSTAGE_MODS=1` on both games, `--host-env "SVR2011_TEST_ROOM_PICK=SYM Backstage"` (the name exactly as in `row=`: also `SYM New York`, `SYM Winter`, `Plaza B (SYM)`). The people come from the lobby's picks (`--picks1`, `--picks2`) |
| step lines | `SVR2011_TEST_TICK_LOG=1` on both |
| not | `SVR2011_TEST_BACKSTAGE_ROW` with `--rule 1B`: they skip the lobby, so the run does not show that both sides are offered the room and agree on it (Online by hctp-baseline, 25 Dec). For a look only, never for a row |
| `--pad1` `--pad2` | `moves_host.txt`, `moves_join.txt`: they walk together, then own grapple moves, two by the host, one by the joiner, about 110 s |
| `--clock` `--play` | `600,1200,1800,3600`, `115s` |

- **Own moves in a SYM room:** as above. Right: the joiner is offered the room and both agree on it, every dump the same, `the own move plays, not the room's throw` in both logs. The stick's
  way is right for the start's camera only; a miss is a miss on both sides, so the comparison still counts.
- **No package on the other side, or an older one** (`--join-mods none` or the older folder): the room is **not offered**, on either side, and the menu goes on. A room that is offered there is the
  fault. (SYM's disc alone against both discs is no release case any more, Main, 25 Dec.)
- **N6, the holder rule:** `SVR2011_TEST_HCTP_SIX=2` on both games gives 6-MAN's room the ten minutes with a holder, but it is only heard when the match was shaped for
  six: by the menu, or online by the host's PORT RULES with BACKSTAGE for six (`online.backstage`, match_types.cpp) [read]. `--rule 70` alone does not do that. So the host
  must choose it in CREATE SESSION: the kit takes a file of pad steps for that page (`--session <file>`). **Not written: the steps must come from a real look at the page.** The log says `HCTP's ten minutes with a holder`. Without that line the game shows nothing for N6.
- **N8, dropping out:** three players and an end by PID at a clock, not in the kit yet; hctp-baseline asks the online chat how a player should drop out.
