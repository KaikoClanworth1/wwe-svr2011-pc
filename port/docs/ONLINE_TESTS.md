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
| The Rumble before 93bfd9's fix | `SVR2011_TEST_RUMBLE_OWN_MOVES=1` on both games |

`--p1 <name>` replaces the lobby's picks with records each game makes itself, so use `--p1 none` whenever the test is
about what the lobby sends.
