# Three things of SYM's match menu that HCTP has not: scope

24 Dec, a plan; **nothing written**. SYM read from its program (`re_sym_world.md` 3.4 and the addresses below), our side at c0140f81. Nothing seen played.

## 1. The time choice

**SYM.** The time is a match option, default 10 minutes, changeable in *six* backstage types, not only Time Limit (`RuleDat` +6 = 0x0a): 16 single, 17 2-2,
18 3-3, 19 2-2-2, 22 Time Limit, 40 I Quit. 10, 15, 20, 30; "no limit" too, but for Time Limit. Triple threat and fatal 4-way have none (locked, 0x80), Slobber
Knocker ANYWHERE 10 fixed (0x8a).

**2011.** The live rules' +8 is the time, minutes; the MATCH CREATOR has a TIME LIMIT row. For the backstage rules it is locked (record +8, bit 0x80; the
families in `KeepFamily`, `KeepLocked`). Core: `match_types.cpp` writes 10 for ONE ON ONE, TWO ON TWO, 2-2-2 and 10 MINUTES, 0 for 3-3 as for three and four.

**Also a difference today:** SYM's 3-3 has 10 minutes by default, ours none.

**Proposal.** (a) The numbers: one function "minutes for this SYM match" at the live rules, for rows of 100 to 199: 10 also for 3-3. Few lines. (b) The choice: look first
whether 2011's own TIME LIMIT row can be opened for these matches and whether its page can be reached from BACKSTAGE at all (not examined). If not: a setting
"SYM BACKSTAGE: TIME LIMIT", 10 / 15 / 20 / 30 / none, on our settings page. That page (`graphics_page.cpp`) is not SYM's file.
**Files:** `match_types.cpp`; for (b) perhaps `graphics_page.cpp`. **Core agrees to:** the SYM branch at the live rules. **Size:** small. **Online:** the host's choice
must reach the other side, or 10 there.

## 2. I Quit (rule 40, two men)

**SYM.** No pins (+0 = 0), giving up to holds locked off (+5 = 0x80): only the microphone wins.
* One microphone (weapon type 2) lies halfway between the two at the start (`MakeWeaponMic` 0x13c780; Station: fixed at -70, -12, 70). It is made again in each new room (`SetAny` 0x13fc84).
* Who holds it presses circle at a man who is down on his back, his front or sitting at a corner, nearer than 20, on the same floor (`IQuit` 0x169b70). The other's lying
  time becomes 0. Pair act 1005 or 1105 (by the side he stands on), a man on his front is turned over first.
* At update 160 (act 1005) or 165 (1105) the finishing test, 2 + empty parts (`ChkFinish`), decides. Yes: he quits
  (`SetDead` kind 2, 0x228aa0). No: the act goes on, the match too.
* The end shows a picture of its own for 180 updates (`LoopResult` 0x138db0).

**2011.** Nothing with a microphone. Nearest: its backstage ONE ON ONE with pins off; giving up is a way to lose that the match-end judge knows. It has a microphone as a
weapon (type 63), which our foam hands already use.

**Proposal.** A row **SYM I QUIT** in ONE ON ONE's BACKSTAGE (8 areas + HCTP + SYM + this = 11 of 14), its submenu the 14 rooms, as 10 MINUTES is made. Then:
1. menu row, the kind kept beside `g_six`, live rules: no pin, no give-up, 10 minutes (`match_types.cpp`: core's);
2. the microphone in each room, between the men (`sym/`, data of sym-weapons);
3. his button at a man who is down, the finishing test (`Finishes`, already there), the loss (`sym/iquit.cpp`, new);
4. acts 1005 and 1105 with their turning over converted as pair acts (sym-anims);
5. the CPU: SYM's "pin" command is "fetch the microphone" while he has none, else "use it"; by the kind of down and the damage (`re_sym_world.md` 3.4).

**First to find out:** how to make a man lose by giving up from our code so that the bell, the winner's scene and the result screen follow. If that does not work, the rest is no use: a
small test first. **Core agrees to:** the menu row and "no pin, no give-up" for it. **Size:** medium.

## 3. Slobber Knocker: ANYWHERE (rule 60, one against pairs)

**SYM.** Not endless, as our SLOBBER KNOCKER is: a road of five fixed rooms, 10 minutes, pins and holds both win anywhere.

| room | opponents (superstar number x 10 + attire) |
|---|---|
| 26 Parking | 230 Faarooq, 240 Bradshaw |
| 28 Outside Corridor | 120 Matt Hardy, 130 Jeff Hardy |
| 20 Corridor | 360 Billy, 350 Chuck |
| 33 Locker Room | 480 X-Pac, 260 Big Show |
| 32 VIP Room | one alone: 300 Ric Flair or 210 Vince McMahon, by luck; never the player himself |

(`tblAnySlobberChar` 0x3ad8f0, places `tblAnySlobberPos` 0x3ad920; a pair the player belongs to is replaced by 150 Bubba Ray Dudley, 160 D-Von.)
* No gate opens before the opponents of the room are beaten, and then only the road's own; the Locker Room's leads straight to the VIP Room (0x14be00).
* The next two stand in the new room (`SetAny` 0x13f15c: the old ones removed, the new ones loaded). Difficulty 2.
* His count is quicker: 1 / 2 / 3 at 10 / 80 / 150, a kick-out at the two 1 in 256, not 3. Best times are kept (`SetResultSlobberTimeRanking`).
* The last man beaten = won at once, no winner scene; the ten best times take a name. The player beaten = lost. Time up counts as a win of 10:00 by the code (sym-rules).

**2011.** Our SLOBBER KNOCKER is the arena's gauntlet (0x52): six people loaded, the same ones in turn. A match has six people; SYM's road needs ten. Putting a new
superstar into a slot in mid match crashed when it was tried (`slobber_knocker.cpp`, "Not done").
The rooms are no problem: `symworld` holds all five, and the row that starts in Parking is among the 14.

**Not to be started here** (SYM Main, 24 Dec): HCTP has its own, rule 0x3C (HCTP's `re_play_rules.md` 12.1b); core will probably build it, and SYM's can then use the same code. What
differs, HCTP read in the same places (`CGate4::Action` 0x22f720, `MakeAnySlobberChar` 0x1fb7f0, table 0x465280, `MakeGameLoad_CharSlobber` 0x230090):

| | SYM, rule 60 | HCTP, rule 0x3C |
|---|---|---|
| opponents at once | 2; in the last room 1 | 4 in every room |
| the road | 26, 28, 20, 33, 32: five rooms, starts in Parking | 35, 33, 34, 31, 30, 32: six |
| a gate works when | men 1 and 2 are beaten | men 1 to 4 are beaten |
| the one gate that leads elsewhere | the Locker Room's (33) to the VIP Room (32), not to the Corridor | 35's to 33 |
| the player among the opponents | the whole pair is replaced by 150, 160; Flair and McMahon stand in for each other | each room has a fifth, who takes his place |
| 300 updates before a gate works | yes | yes |
| time | 10 minutes, fixed | not read here |
| his count | 1 / 2 / 3 at 10 / 80 / 150; out at the two 1 in 256 | not read here |

The same in both: the beaten are removed and the next loaded at the gate, no way back, only the road's own gates. So one code with these as data: men a room, the road, the
door that leads elsewhere, the table of opponents. Both need the same first test: two or four superstars exchanged behind the black picture of a gate.

## Order

1a (the numbers), I Quit's loss test, 1b, 2. All after the 14 rows work. 3 follows HCTP's.

**Time up** in types 16 to 19 and 40: a draw, no winner scene (sym-rules).

**Not read yet:** how often SYM's CPU decides; what sets its deepest down (0x707).
