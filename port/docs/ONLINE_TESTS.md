# Online tests: two games on one PC

`tools/dev/svrtest.ps1 lan` starts a host and a joiner, hidden and muted, on a private test server, has them play one
match and compares the two games. For us only; nothing here is packaged. Never use the live server or a player's files.

## The fixture must have DLC and an edited save

The game loads a save into its tables **only after DLC has mounted**. With no DLC in the user data, both games play on
factory-fresh superstars, and nothing that depends on a player's save can go wrong in the test. That hid report 93bfd9
(online Royal Rumbles that differed) from every LAN run up to the 2.2.8 pass.

The standing fixture is `E:\SvR2011 Work\lan_fixture` (its `README.md` lists the files):

| Player | DLC packages | Save |
|---|---|---|
| `ud_host` | the test DLC set | fresh |
| `ud_join` | the same set | the same save, with the stock men's move-sets changed |

Both players need the same DLC, or the joiner isn't shown the session.

### Setting it up

1. Make the base fixture with `make_fixture.py` (accounts, configs, two fresh saves).
2. Copy the test DLC set into both players: `ud_*\0000000000000000\5451085D\00000002\<package>` and
   `...\5451085D\Headers\00000002\<package>.header`. Use real copies, never links to an install: the game patches the
   DLC's `string.pac` at start.
3. Change the joiner's move-sets: `edit_movesets.py <save in> <save out> 1`. It gives each stock man the next one's
   moves and corrects the checksum. In `SaveData.dat` the profiles are at `0x3C178 + index * 1056` (moves in the first
   0x1C0 bytes), the records at `0x1C + index * 260`, and the checksum at `0x18` is the byte sum of `0x1C..0x812DB`.
4. Pass `--online-wait 45000`. With a save loaded, opening ONLINE uploads the Paint Tool data and saves first, and the
   scripted presses are lost while it does.
5. After a first run, copy each `work\lan_ud_*\game_files_check.txt` into `ud_*`. Without it a game hashes its files for
   about a minute at start with ONLINE off, and that run fails.

**Check that the edit is live** before trusting a run. With `SVR2011_TEST_STEP_LOG` set, the `people: test` lines end
with "this game's table: moves ...". That value must differ between the two games for an edited superstar.

## Comparing the two games

- The port's own check runs every 300 match clocks, in Royal Rumbles too. The log says `match state the same ... (the
  step check works)` once, or `match out of step ... from clock N` with both games' summaries.
- `SVR2011_TEST_STICK_WRONG=<clock>` (one game only, a backstage room): from that clock on the step check finds another stick's turn there and must
  say "out of step ... [differs: the stick's turn]" at its next look; the men still turn by the right one, so the step logs stay the same.
- `SVR2011_TEST_STEP_LOG=<file>` (give each game its own with `--host-env` / `--join-env`) writes one line per match
  clock: the random counter and every wrestler's entrant number, state, motion and exact position. In a match in step
  the two files are the same line by line. Lines from before the match (the title demo) differ and don't count.
- `--clock` state dumps list only the people named at the match start. In a Rumble that is the first two.

A run proves something only if what could differ is in it: let the scripted players fight, let CPUs come in, and play
past an elimination. Thirty seconds of two idle wrestlers is not a Rumble test.

## Useful options

| For | Use |
|---|---|
| Online Royal Rumble | `--rumble`, `--p1 none` and pick step files |
| CPUs in a normal match | `--p1 none`, host env `SVR2011_TEST_LOBBY_CPUS=12` (lobby slots 1 and 2) |
| A longer, lossy link | both games: `SVR2011_TEST_NET_DELAY=30,40,2` and `SVR2011_TEST_NET_TUNNEL=1` |
| One slow game | `SVR2011_TEST_SLOW_MS=14` and `SVR2011_TEST_SLOW_IN_MATCH=1` |
| One game with a slow GPU | that game: `SVR2011_TEST_GPU_MS=24` (in a match each frame drawn takes a made-up GPU that long; the real one, which both games share, isn't loaded) |
| A room or arena that can't be put in place on one PC | that game: `SVR2011_TEST_PLACE_FAIL=<part of its path>` (`rows/hctpworld`, `ArenaAccess`, `Arenas/<id>`) |
| The Rumble before 93bfd9's fix | `SVR2011_TEST_RUMBLE_OWN_MOVES=1` on both games |

`--p1 <name>` replaces the lobby's picks with records each game makes itself, so use `--p1 none` whenever the test is
about what the lobby sends.

## Rooms and arenas from mods

Give the joiner a game folder of its own (`--join-mods <the same package>`). From one folder both games make
`Mods/ArenaOverlay` in the same moment, and one of them is left without the room's file (29 Dec 2026: out of step from
the first check, 281 walls in the way grid against 239).

A game puts the room's file in place before it answers the lobby. The rows for that:

| Row | One of the two games | Wanted |
|---|---|---|
| PF1 | the joiner has `SVR2011_TEST_PLACE_FAIL=rows/hctpworld` | both lobbies say that its game can't put the room in place; both play the game's own area, in step |
| PF2 | the same on the host | as PF1 |
| PF3 | the room is agreed, then the joiner leaves the lobby | "its file is out again" in both logs; the next offline backstage match is the game's own area |
| PF4 | backstage access, the joiner has `...=ArenaAccess` | the match runs in step, the way backstage stays shut in both |
| PF5 | offline, `...=rows/hctpworld`, that room picked | the notice on the screen, the game's own area is played |

What a match needs as it loads (`MatchLoads`, menu_hooks.cpp) came after an online match until 29 Dec 2026, not before it: `sub_823EEB98` runs as the scene before is taken down, and online that
is the match's own way out. Now the lobby's set-up (`sub_824F6868`) marks the match and its load (`sub_823282C8`) does the work once. Each online match has one line `an online match loads (for ...)` in both logs.

| Row | What to play | Right |
|---|---|---|
| ML1 | any online match, then a second one in a new session, then an offline match | the line above once for each online match on both sides, in step; for the offline one `record: a match loads` before it, no line `online match loads` |
| ML1b | the session is dropped in the middle of an online match (`svrtest lan --drop`), then in the same game an offline match with BACKSTAGE ACCESS on | the offline match has its access (`backstage access: ... for this match`) and `record: a match loads` before it; the same once more with the drop while the match loads |
| ML2 | both have the same arena mod with another base than its place in SELECT ARENA; online INFERNO MATCH in it | both logs, before the match: `the live settings' arena X plays as arena Y`; fire at the ring's sides, the temperature rises, the match can be won, in step |
| LV | an online BACKSTAGE match (PORT RULES, one of the game's own areas), a second one in a mod's room, then B out of ONLINE to the main menu and an offline match | both logs `match: rule 1B, arena 78` for each of the two; leaving, `the live rules of rule 00 built as they are` and the main menu comes (until 29 Dec 2026 the game crashed there: lr 826A0FC0) |

FRAME RATE 30 online (`SetFrameClock`, frame_rate.cpp): still 60 updates a second, exchanged as ever; every other frame isn't drawn. It helps a game whose GPU is too slow, not one whose CPU is.

| Row | What to play | Right |
|---|---|---|
| GPU60 | a ring match, the joiner with `SVR2011_TEST_GPU_MS=24` and `frame_rate = 60` | in step; both below 60 updates a second (`net:` lines): the slow GPU slows both down |
| GPU30 | the same with the joiner's `frame_rate = 30` | in step; both at 60 updates a second; the joiner's `fps:` lines about 30, its log `every other frame shown`; the host's not |
| CPU30 | the joiner at `frame_rate = 30` with `SVR2011_TEST_DRAWN_MS=14` instead: each frame shown costs its CPU 14 ms more | in step; the updates a second of both say whether a frame longer than 16.7 ms is made up for by the short one behind it |
