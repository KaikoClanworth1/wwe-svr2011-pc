# Staff mods: the referee and the ring announcer an arena brings

A staff mod gives an arena its own referee or ring announcer. The match keeps the role's own person (the referee is
id 255, the ring announcer 187 on RAW-brand arenas and 188 on the others); only the model drawn for that person
changes. Rosters, saves and the match itself stay as they are, so online play is not affected.

## The mod

`Mods\Staff\<folder>`: `manifest.txt` and `ch.pac`.

| Field | Meaning |
|---|---|
| `type=staff` | the mod kind |
| `role=referee` or `role=ring_announcer` | the role it takes |
| `name=`, `author=`, `version=` | as other mods |

`ch.pac` is a character model pac: its attire 1 body model is used (a superstar's `<id>02` entry, or a stock staff
pac's `<id>00`). The Mod Maker's Staff page makes one from a superstar mod or a model pac.

An arena mod names its staff in its manifest: `referee=<staff folder>`, `ring_announcer=<staff folder>` (the Arena
page's Referee and Ring announcer pickers). A stock arena, or a name that isn't installed, keeps the game's own.

## Size limit

These people are loaded with small fixed model memory of their own, not with a wrestler's budget. A ported
superstar's model (about 4.8 MB) crashed the match load as the referee. So a staff model may be no bigger than the
role's own stock model (its body entry, measured from the disc's `pac\ch` files):

- referee: 1,986,304 bytes (`ch255.pac`)
- ring announcer: 1,184,000 bytes (`ch188.pac`). The game uses 187 or 188 by the arena's brand, so the limit is the
  smaller of the two. This refuses, on purpose, even a model the size of Justin Roberts' own (1,409,280 bytes).

The numbers are in `modmaker/svrfmt/staff_limits.h`, read by the game (a bigger model is left out at start-up with a
log line) and by the Mod Maker (its check points to Reduce detail on the Superstar page).

## Not served

Commentators (Michael Cole 150, Jerry Lawler 153) sit at the desk with a small seated model (EMD kind 6, about a
sixth of a superstar's body); no superstar model fits it. A `role=commentator` mod is refused, and the Mod Maker says
why. New voices (ring announcer calls, commentary) are not part of this.

## Proof (23 November 2026, hidden test runs)

- The Umaga port as the referee was refused at start-up with its sizes in the log.
- The stock ring announcer's model (187) as the referee was drawn in the ring and counted the pin.
- The other ring announcer's model (188) as the ring announcer on a RAW-hosted arena (where the game uses 187) did his
  intro in the ring with the microphone; the log names the model swap. No side-by-side stock shot was taken.
