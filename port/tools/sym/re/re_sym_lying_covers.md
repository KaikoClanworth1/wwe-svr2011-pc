# How long a hurt man lies, and how a cover is decided: SYM, HCTP

Read 24 Dec from both discs' code (SYM `all.dis`, HCTP `all.dis`); nothing played on a PS2. +0x270 = SYM's lying time (HCTP +0x280, 2011 +1760), updates.

## The same in both

* **What a hit adds** (`AddHp` 0x230b00): 2 x (D + 30 n); three sides or more 2 x (1.5 D + 70 n); men left on his side 2 x (1.75 D + 80 n); D = 45 / 55 / 100
  by luck (below 76, below 204, else, of 256), 100 with the attack's hard bit (SYM: byte 2, bit 4; HCTP: bit 5); the computer x 1.75; at most 800.
* **Doubled by luck** (`ChkKo` 0x2308d0, the finishing test with 1 + n, then 1 in 4), from strikes (`Ateta` 0x165638) and moves (`Da` 0x15c4f0).
* **`Da` 0x15c2f0:** the hitter's own time to 0; a finishing hit (2 + 2 n) + 100 and the mark. **`ToDaiDown`:** over 120, a part empty.
* **A cover begins** (`DownNage` 0x161e40): below 60 it becomes 60 + 0..31, 15 times in 16; + 40 a step of `Level5` (76 / 63 / 51 / 38 in 100); the finishing test marks it.
* **The count** (`CRef::Fall` 0x13ac10): (t + 80) / 90, so 1 / 2 / 3 at 10 / 100 / 190. A time of 0 lets him out, marked or not.

## Different

| | SYM | HCTP |
|---|---|---|
| the time during a cover | runs from the first update (0x226b38 clears the stop bit each update, no test) | stands still until he has pressed anything |
| out at the three, not marked | **always** (0x13ad84 to 0x13ade0: no test of a press) | only if he has pressed |
| out while it stands at 2, not marked | 3 in 256 an update, pressed or not | the same chance, only if he has pressed |
| a marked cover's time | **+ 420** (0x161f3c) | + 210 |
| pressing (`ActionLink` 0x231100) | while the stick or one of the four is **held** (+0x1c8, `GetPad`): 1 in 256 an update, 30 off | at a **new** press (+0x1da): 2 in 256, 30 off |
| ... in the big down (`BigGlo`) | nothing | 1 in 256 |
| the computer (`CComAction::Recovery` 0x2396f0) | each update the action runs: one of four directions or none by chance (1 in 5 each), and a button every other update; no step by difficulty there. How often the action is chosen was not read | new directions in N of every 50 updates, N by difficulty |

So in SYM **only a marked cover wins**. One who presses nothing is out of every other; in HCTP he loses it.

`BigGlo` (SYM 0x16a1f0, HCTP 0x1d1050): motion block 1 of act **0 or 1**, the two lying acts, in both games: the state `ToDaiDown` sets. HCTP's note 17.15 has
"any act from 2 up": the branch at 0x1d106c is taken for acts below 2 and skips the line that clears the answer.

## What SYM's rooms use

SYM's own: HCTP's code with these differences behind `Cur().game` in `lying.cpp` and `cover.cpp`. Written 24 Dec against HCTP's 54fad65d, syntax checked on a
trial merge, **not merged, not built**: `sym-lying-covers.patch` in the notes folder of this group of chats. "Held" is 2011's controller (+2584): +52 the buttons
now, +56 the stick's way, -1 none [C sub_8221D480]. The log lines are HCTP's (`lying: ..`, `cover: ..`).
