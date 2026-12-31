# The CPU's AI: how it decides, and a plan to make it smarter and harder

Research for the 17 Nov 2026 request ("make it smarter, do more actions, understand and predict the player, be a
challenge; CPUs rarely use finishers or try to beat you hard"). Everything here is from the game's own code
(`port/generated`), its data (`pac/com.pac`) and hidden test matches with a decision log. Nothing in this document
changes the game yet: the only code on the branch is a read-only test aid (`src/cpu_ai_trace.cpp`,
`SVR2011_TEST_JUDE_LOG=1`). Builds on `docs/CPU_DIFFICULTY.md` (the CPU tab, LEGEND+).

## 1. How the AI picks actions

The AI is **data, not code**. `com.pac` holds it, in the engine's own format ("JUDE"):

| File in com.pac | What it is |
|---|---|
| `AIUN/SS`, `MNG`, `REF`, `IF` | the top level of a superstar, a manager, the referee, an interferer |
| `AIE/CMN` | shared by all: four strategy tables (`100`-`103`), the condition names table, 16 small number tables (`10`-`24`, `50`) whose rows have four columns - EASY / NORMAL / HARD / LEGEND |
| `AIE/S999` (also `I999`, `M999`, `R999`) | the superstar's common state machines: 4122 states in about 400 named machines |
| `AISC/AISJ/AISM/AISU/AISY` | Road to WrestleMania's scripted AIs (names like `TornCenaOrton`, `MessiahAttack`, `FinTheoryOrtonA`, `CSID13_C_01`) |
| `AIDB/STR` | 1744 names of machines and states |

Each update (`sub_8280CFD0`, on the AI's own thread) first fills what the CPU "sees" (section 3), then:

1. **Strategy** (`JUDESTRATEGY` + `JUDELOCALLAYOUT` + `JUDEACTIVITY`): a table of rows, each a list of conditions that
   must all hold; the first row that holds names an **activity** - one state machine. Conditions are numbered 1-699
   (`sub_82859388` routes them to seven evaluators: `sub_82856B00` 1-99, `sub_828578E8` 100-199, `sub_82853E38`
   200-299, `sub_82854DF8` 300-399, `sub_82858B08` 400-499, `sub_82855D80` 500-599, `sub_828539E8` 600-699).
2. **State machine** (`JUDESTATEMACHINE`, 32-byte states; runner `sub_828526E0`): a state has up to four slots
   `(type, a, b)` and four next-state numbers. The types:

   | Type | Meaning | Code |
   |---|---|---|
   | 1 | the machine's entry | `sub_82852458` |
   | 3 | **percentage pick**: the slots' `a` are chances that sum to 100 | `sub_82852500` |
   | 4 | **condition branch**: the first slot whose condition `a` holds | `sub_828523B0` |
   | 5 | **go-chance**: carry on with chance `a` %, else give the machine up | in `sub_828526E0` |
   | 6 | wait `b` frames | `sub_82859E20` |
   | 8 | a taunt | |
   | 10-712 | an **action** (`sub_8285A8C8`): 11 grapple, 106 strike, 19 strong grapple, 22 pin, 64/65/66 finisher, 69/70/71 signature, 176/182 walk, 178 run, 13 taunt, 170 throw out of the ring, 253 leave the ring, 317/318 pull-back strike / grapple, 352/354 strike combo ... | |

3. **Behaviour**: an action becomes one of about 400 low-level behaviours (the factories `sub_82812838` and its
   twin, already hooked for the weapons work), and a behaviour **presses buttons on a virtual controller**
   (`sub_82833C20`, 157 commands: face buttons, sticks, triggers). The CPU plays the same game the player does.

The machine names say what exists: `AtkNearW1`-`W6`, `AtkNearY1`, `AtkNearO1`, `AtkNearR1` (attack a near opponent
whose damage is white / yellow / orange / red), `AtkMiddle..`, `DownNearN/MidN/FarN`, `StunnedRR/RO/OR/OO`,
`CGroggy..`, `TopRopeGroggy..`, `TreeOfWoe..`, `F01Front`..`F15IWCounter` (a finisher from each position),
`S01Front`..`S15IWCounter` (a signature), `PinCombo`, `GetWeapon`, `GetApronWeapon`, `AtkWeapon..`, `WeaponSteal`,
`GetTable`, `TableFinisher1-4`, `GetLadder`, `RideLadder`, `GetGlory`, `EscapeCage`, `ClimbCage`, `ApronDive..`,
`Springboard`, `DiveCounter`, `StrikeReversal`, `GrappleReversal`, `KickReversal`, `ComeBack`, `Durability`,
`FiredUp`, `RunFallCut` (break a partner's pin), `HotTag`, `NoCountOutAct`, `StartOfMatch`.

**Per-superstar inputs.** No personality file per superstar was found for normal matches: the superstar-specific
machines are Road to WrestleMania's. What differs per superstar comes through conditions - weight class
(`BranchWeight`, `BranchLWeight/HWeight`), high-flyer moves (`SelectHighFly`), abilities (`Durability`, `ComeBack`,
`Resurrection`, `RefShield`, `StealTaunt`), which special moves the move-set has for the current position, and
man / diva.

**The random numbers.** Every roll above reads the game's one fixed 256-byte table (`0x82057B98`) through one shared
counter (the byte at `0x82EE6A2C`): 189 functions in the game use it, 69 of them in the AI. `rand()` is not used by the
AI. So the AI is deterministic given the same inputs - which is what online lockstep already relies on.

## 2. Why finishers and signatures are rare

Finisher and signature use is not rolled against a "use it" chance: when a strategy row for a finisher holds (a
special move is available for the opponent's position - the AI keeps a 4-entry table of them at AI `+1956`, filled by
`sub_827FB798`, asked by `sub_827FF630` - and the match allows finishers, `sub_8280E518`), the `Fxx` machine runs and
does it, then pins (`Finisher: [64] -> PinCheck -> PinFall [22]`). In a test with fast momentum the CPU played its
finisher 12 s after its momentum filled and pinned at once.

What makes them rare is everything before that:

- **The CPU does little.** On NORMAL against an idle player it made about 19 decisions a minute, half of them walks.
- **Go-chances.** Every `AtkNear..` machine - the bread-and-butter "I am next to him, attack" - starts with
  `Step [5:50]`: half the time the CPU decides to attack, it gives up instead. Others: a pin after an attack on a
  red-damage opponent 5 % (`AtkNearR1.StepB`, `AtkNearO1.StepB`), fetch a weapon 5 %, a weapon from under the apron
  5 %, a ladder 15 %, steal a taunt 25 %.
- **Soft picks.** Inside `AtkNearW1`: 80 % of the picks go to the weak branch, 5 % each to pull-back strike / grapple,
  10 % to a strike combo; then 30-40 % of the "emote" branches are taunts.
- **Momentum.** Momentum is the float at stats `+144` (character `+2572`), 0-1. With few hits landed it fills
  slowly, and the difficulty's gain scale (`docs/CPU_DIFFICULTY.md`) is the same for the CPU as for the player.
- **Difficulty** changes some of this through the four-column tables in `AIE/CMN` and explicit branches
  (`BranchLevel` -> `StepEasy / StepNormal / StepHard / StepLegendary`: 0 / 0 / 25 / 50 % in the `DFxx` machines,
  0 / 60 / 80 / 100 % in `RRRecovery`), not through a finisher chance.

Measured numbers: section 7.

## 3. What the AI reads of the opponent today

`sub_8280CFD0` copies each update, for itself, its target and three more people: position, facing, area (ring,
apron, outside, top rope: `+444`, `+446`), down / standing (`+440`, `+441`), the motion's class, distances, angle
classes (front / back / side), who holds whom, and the **damage of each body part** (four sums at `+1904`..`+1916`).
The conditions add: the opponent's damage colour, stunned / groggy / on the top rope / in the tree of woe / on a
table / on a ladder, momentum states, the referee's state, count-out and pin counts, weapons near, the match's rules.

What it does **not** read: anything about what the player has been doing. There is no memory of the player's last
moves, no count of repeated moves, no notion of "he always reverses grapples". Reversals are a roll per incoming
move (`sub_82835200`: PROB x the move's value), blind to history.

## 4. Proposed design

Principle: the game's files are not touched; stock behaviour is unchanged at stock settings; every lever is a hook
that changes a number the AI's own machinery already uses, so the CPU still only does things the game can do.

New rows on the CPU tab (OPTIONS -> GRAPHICS -> CPU), all AUTO (the game's own) by default:

| Row | What it changes | Where |
|---|---|---|
| **AGGRESSION** 0-10 | the go-chances (type 5) of the attack machines raised toward 100 %; taunt / emote picks lowered | the state runner: the roll's result, same single draw |
| **MOVE CHOICE** 0-10 | percentage picks (type 3) re-weighted toward strong grapples, combos, running and pull-back attacks, corner / rope / top-rope machines: more variety, fewer weak strikes | `sub_82852500`: the chances used for the pick |
| **FINISHERS** 0-10 | signature / finisher go-chances and the `DFxx` difficulty steps at their top; when a special move is stored, the attack machines' picks lean to the ones that set it up (groggy, corner) | types 4/5 in the `F`/`S`/`DF` machines |
| **PINS** 0-10 | the 5 % pin check after attacks on an orange / red opponent raised; pin after a signature too | `AtkNearO1/R1.StepB`, `PinCheck` |
| **KICK-OUTS** 0-10 | the CPU's own kick-out (see 4.1) | to be located first |
| **READS THE PLAYER** on / off | new: a small memory per CPU of the player's last moves by kind (standing strike, standing grapple, ground strike, ground grapple, finisher, weapon). A kind used 3+ times in the last 8 gets its reversal chance raised (the six reversal getters `sub_82815738`..`sub_82815990`, already hooked); a blocked / reversed kind decays. Also: the opponent's momentum full -> the CPU's reversal chance for finishers up | `cpu_difficulty.cpp`'s hooks + the hit bookkeeping |
| **WEAPONS / ENVIRONMENT** 0-10 | go-chances of `GetWeapon`, `GetApronWeapon`, `GetLadder`, `GetTable`, `ApronDive`, `Springboard` | type 5 |
| **RING-OUT** follow / wait | when the player is outside, go after him instead of standing in the ring taunting (`NoCountOutAct` / `WalkROCount5`) | the strategy row's pick |

Presets: **AUTO** (all the game's own), **LEGEND+** (as today), and a new top preset **SMART AI**: every new row
at its smart end, on top of LEGEND+'s numbers. Recommendation: the new rows stay AUTO by default and are **not** tied
to the DIFFICULTY option - a player on LEGEND today gets exactly today's LEGEND until they pick the preset. (If the
user prefers, LEGEND could take a mild setting of the new rows later; that is one line.)

### 4.1 Kick-outs

Section 7 has what was measured. The CPU's kick-out is the AI pressing its virtual controller during the count (a
single timed tap; the pin code `sub_823184F0` takes it), so the lever is the behaviour that decides whether and when
to tap. That behaviour and its chance are the first thing to map in the build; the row then raises the chance
(and never above what the damage model allows a perfect player).

### 4.2 What "smart" will not do

No reading of the player's controller, no reaction faster than the game's own reversal windows, no moves the
move-set lacks, no extra damage beyond the existing DAMAGE row. Harder through decisions, not cheating.

## 5. Online

CPUs in online matches run on every machine in lockstep; a different decision on one machine is a desync.

- **Settings**: the new rows travel in the host's session property with the existing CPU tuning (`0x1000F006`,
  `cpu_difficulty.cpp` `Pack`; a second property word for the new rows), so every machine uses the host's values. A
  machine that does not get them (an older client) uses AUTO - and an older client in the lobby turns the new rows
  off for everyone (the version check already keeps mixed versions apart).
- **Random numbers**: no new draws. Every lever changes how one existing draw is *used* (the chance it is compared
  with), never how many draws happen, so the shared counter advances exactly as in the stock game.
- **State**: the player-memory of READS THE PLAYER is built only from match events that are themselves in lockstep
  (moves landed / reversed, by person), never from local input or wall-clock time.
- **The AI thread**: decisions are made on the AI's own thread in the stock game too; the hooks keep to the data that
  thread already reads.
- **Test**: a private loopback LAN match (svrtest lan + a CPU slot, both games on this PC, no server contact) with
  the lockstep step check on (`MSH1`), SMART AI on the host only: the match must stay in sync to the end; then the
  same with the rows AUTO as the control.

## 6. How "harder" is measured

`E:\SvR2011 Work\cpuai` (`run.ps1`, `analyze.py`): hidden, muted matches in test slot 2, player 1 scripted, the
decision log on. Three scripted players - **spam** (strikes only), **aggr** (strikes, grapples, the finisher button,
pins, movement), **def** (reversal taps and a few strikes) - against the CPU at each difficulty, several matches each
(the CPU's starting momentum varies run to run). Per match: who won and how fast, damage the CPU dealt and took,
finishers and signatures the CPU used, pins tried, kick-outs made, reversals, decisions a minute, time spent idle.
The same table before and after, for AUTO, LEGEND+ and SMART AI.

## 7. Measurements (stock, 17 Nov)

Stock game, no behaviour change, RANDY ORTON as the CPU against JOHN CENA as player 1. Small samples - they show
the shape, not exact rates.

**A real CPU-vs-CPU match** (report dd404b's recording: 30 minutes, Extreme Rules, two mod superstars, CPU tab all
AUTO; one sample a second):

| | CPU 1 | CPU 2 |
|---|---|---|
| Finisher-range motions (3500-3649) in 30 min | 2 | 0 |
| Seconds standing or strolling (motions 20500 / 20400) of 1801 | 289 (16 %) | 356 (20 %) |

About one finisher per 15 minutes per CPU at best. (Mod superstars: a ported finisher may use another motion number,
so this can undercount.)

**The CPU against an idle player** (player 1 presses nothing):

| Difficulty | Match length | CPU decisions a minute | Hits landed before the pin | How it ended |
|---|---|---|---|---|
| EASY | 44 s | 17 | 3 | finisher at 25 s (momentum started at 0.8), pin, 3 count |
| NORMAL | 36 s | 28 | 4 | pin combo, 3 count |
| HARD | 95 s | 34 | 22 | 3 count |
| LEGEND | 48 s | 37 | 6 | pin combo, 3 count |

A player who does not press the kick-out loses in under two minutes on every difficulty - so these runs say nothing
about finisher rates. The CPU's momentum at the bell differed between runs (0.0, 0.8, 1.0).

**The CPU against a scripted player** (fixed button patterns, no awareness of the ring):

| Player | Difficulty | Length | CPU decisions a minute | CPU's actions | Reversal rolls taken | Ended |
|---|---|---|---|---|---|---|
| aggr | NORMAL | 79 s | 35 | 14 walks to the centre, 13 taunts, 2 grapples | 1 of 8 | player counted out |
| aggr | LEGEND | 58 s | 33 | 5 grapples, 2 running strikes, pin combo | 1 of 2 | 3 count |
| spam | NORMAL | 114 s | 33 | 17 walks to the centre, 13 taunts, 3 grapples, 1 strike | 4 of 29 | player counted out |
| spam | LEGEND | 190 s | 31 | 15 grapples, 8 strikes, 2 taunts | 18 of 34 | 3 count |
| def | LEGEND | 126 s | 31 | 6 grapples, 3 running strikes, 3 taunts | 12 of 17 | 3 count |

No finisher or signature action in any of these five matches. Two things stand out: on NORMAL, once the player is
outside the ring the CPU stays in the middle, taunts and waits for the count (`NoCountOutAct` / `WalkROCount5`)
instead of following; and about a third of all decisions are walks.

**The CPU's kick-out** (player 1 made to pin the CPU every 24 s after three forced moves; CPU not badly hurt):
EASY 8 of 8 kick-outs at the count of 1 (26-45 frames in), LEGEND 8 of 8 (28-47 frames). Each one is the machine
`Recover` -> action 224 -> the pinned behaviour (19). How its chance falls with damage, and by difficulty, is not
measured yet: forced moves did not hurt the CPU enough.

**What these runs could not give**: a win rate and finishers per minute against a player who fights back. The
scripted players are too simple - thrown out of the ring they never climb back, and they never press the kick-out. The
build's first step is a better test player (section 8).

## 8. Build order, if the plan is approved

1. **Test player**: a scripted player that reads the match (where the ring and the opponent are, whether it is down
   or pinned) and presses the pad accordingly - walks back in, kicks out by a set skill, attacks. Three styles
   (aggressive, defensive, one-move spammer). And a CPU-vs-CPU test match where both really have an AI (today
   `--cpu all` leaves person 0 without one). Then the baseline table of section 6, stock, all four difficulties.
2. **Map what is still open**: the pinned behaviour's kick-out chance; which `AIE/CMN` number table drives what; the
   strategy rows that lead to the `F`/`S` machines.
3. **Levers**, one row at a time, each with its own before / after numbers: AGGRESSION, MOVE CHOICE, FINISHERS, PINS,
   KICK-OUTS, RING-OUT, WEAPONS / ENVIRONMENT, then READS THE PLAYER.
4. **The CPU tab rows, the SMART AI preset**, the session property, the launcher's copy of the tab.
5. **Online**: the loopback LAN match of section 5, SMART AI on and off.
6. Regression: stock settings give the stock decisions (the decision log of a recorded match replayed with the rows
   AUTO must match line for line).

## 9. Test aid on this branch

`SVR2011_TEST_JUDE_LOG=1` (`src/cpu_ai_trace.cpp`, reads only): each state a CPU enters (`jude: person N state
[type:a,b] ...`), each action (`jude: person N action <id>`), and once a second each wrestler's stats block
(`+144` = momentum). Kit: `E:\SvR2011 Work\cpuai` - `asm.py` (asm of a function, callers, constants), `case.py`
(a switch's cases), `xex_image.py` (the game image), `pach.py` / `sm.py` / `namer.py` (com.pac's containers, state
machines, a logged state's names), `run.ps1` / `analyze.py` (a logged match, its counts).

**The CPU's submission holds** (read in com.pac, 30 Dec): its holds begin with the strong grapple (19), which 14 of
`AIE/S999`'s machines have. In the ordinary ones it is a rare pick: 5 % on a man who is down (`1671`, condition 6),
5 % of an 80 % branch at arm's length (`1674`, condition 102), before `cpu_ai_moves` raises it. The hold itself is a machine
of one state (`169`: action 42). Seen in 2 matches with the log (acts 21450, 21100), in 7 others not once.
Whether a hold by the CPU may count is asked of the live rules' +7 (`0x82E3DE00`; +1 pins).

`SVR2011_TEST_CPU_HOLD=<seconds>` (test aid, not run yet): from that match clock on, the CPU's next such grapple or strike is the 19
its machine has beside it, until a hold is on - once a match. The `jude: frame` line each second has the rules, the
result, the difficulty, the place in the table of rolls, both men's health and motion.

## 10. What is built (branch cpu-ai, 17-22 Nov)

The user's answer to the plan: go, and **smarter at every difficulty** - not only a preset; the harder difficulties
also tougher; the CPU tab's rows stay so each lever can be tuned.

`src/cpu_smart.cpp` (`cpu_smart.h`, `cpu_smart_machines.inc`). Eight levers, each `-1` AUTO (by the match's
difficulty), `0` the game's own, `1`-`10` stronger; svr2011.toml `cpu_ai_*`:

| Lever | What it changes | How |
|---|---|---|
| `cpu_ai_aggression` | attack machines' go-chances up (50 % -> 95 % at 10), taunt / emote picks down | the machine's chances rewritten for the run (`sub_828526E0`), put back after |
| `cpu_ai_moves` | the attack picks evened out: rare branches (strong grapples, combos, pull-back, corner) up | the same |
| `cpu_ai_finishers` | the finisher set-up machines (`DFxx`: 0 / 0 / 25 / 50 % by difficulty) raised on all four; a CPU's momentum gain x (1 + 0.06 x lever); no signature / finisher in a match's first 60 s - 1.5 s x lever (the early match, below) | the same; `sub_821F4D90`'s hook (stats `+148`); `sub_827FF630` answers no |
| `cpu_ai_pins` | the pin check after an attack on a hurt opponent (5 %) up to 80 % at 10 | the machine's chances |
| `cpu_ai_kickouts` | "stays down" x (1 - lever x 10 / 8 / 4 / 0 % by the CPU's damage white / yellow / orange / red; until 24 Nov 6 % on every colour), the rest to the late kick-out; in the match's first lever x 15 s it grows from 0 to that | `sub_82814F20` inside `sub_82821398` |
| `cpu_ai_weapons` | fetch a weapon / ladder / table (5-15 %) up to 50 % | the machine's chances |
| `cpu_ai_ringout` | with the opponent outside: go after him (10 % in `WalkRO2`) up to 85 % | the machine's chances |
| `cpu_ai_reads` | a kind of attack used 3+ times in the opponent's last 8: the CPU's reversal charge for it x (1 + 0.05 x lever per repeat past two), at most x 3; finishers always + 3 % x lever | the six charge getters (`cpu_difficulty.cpp`) |

AUTO (`kSmartAuto`), by difficulty - aggression, moves, finishers, pins, kick-outs, weapons, ring-out, reads:
EASY 3 5 4 3 2 3 5 2; NORMAL 5 6 6 5 4 4 7 4; HARD 7 8 8 7 7 6 8 7 (kick-outs 5 until 24 Nov); LEGEND 9 9 10 9 8 8 9 10. (Kick-outs were 0 and 2
on EASY and NORMAL at first: more finishers against a low kick-out made those matches shorter - raised on 22 Nov.)

**Which machines.** 92 of AIE/S999's machines by the name id of their entry state: 72 attack machines, 7 finisher
set-ups, 3 ring-out, 10 weapon. Everything else (ladder / cage / cell / Rumble / tag logic, the referee, managers,
Road to WrestleMania's scripted AIs) is untouched.

**The CPU's kick-out, as the game has it** (com.pac AIE/CMN table 23: "stays down" %, EASY / NORMAL = HARD = LEGEND):

| The CPU's damage | 1st pin of the match | 2nd | 3rd and later |
|---|---|---|---|
| white | 0 / 0 | 20 / 0 | 40 / 0 |
| yellow | 40 / 0 | 60 / 10 | 80 / 25 |
| orange | 60 / 30 | 80 / 75 | 100 / 80 |
| red | 100 / 50 | 100 / 90 | 100 / 100 |

HARD and LEGEND kick out no more than NORMAL - the player's report dd404b in one table. The roll's other outcomes:
kick out early, kick out late; the tap comes 25-50 / 50-75 / 75-100 frames into the count by the CPU's damage.

**The CPU tab** (OPTIONS -> GRAPHICS -> CPU): nine new rows under the six old ones - CPU AI (AUTO / SMART AI /
ORIGINAL / CUSTOM) and AI: AGGRESSION, MOVE VARIETY, FINISHERS, PINS, KICK-OUTS, WEAPONS, FOLLOWS YOU OUT, READS
YOUR MOVES (AUTO, OFF, 1-10), then INFINITE FINISHERS and the title belt row. Proven with scripted page keys (the
preset's cycle, single levers, the saved values); the page's look is a by-hand check - a hidden test's shots are
the game's picture without the page.

**Online.** The host's eight levers in session property `0x1000F007` (4 bits each, 0xF AUTO; AUTO online = NORMAL's,
as the game uses NORMAL there), set at the game's start. A host without the property: the game's own AI. Two
versions cannot share a match: a session is refused unless both games' port version is the same text (`p2p.cpp`
`Mismatch`) - developer builds all say "dev", so that guard is for releases. Loopback lockstep with a CPU slot
(Cena v Orton v a CPU Triple H, rule 0D; 21-22 Nov): the same states in both games at every clock checked, with the
levers on AUTO, with all levers 0, and again with the early-match rules - both games logged the same machine
changes and the same held-back special moves.

**Test aids.** `SVR2011_TEST_SMART_PERSONS=<person>,..` (only those wrestlers get the levers: new against old in one
match), `SVR2011_TEST_SMART_LOG=1`, `cpu=all` now gives person 0 an AI (slot `+4` = 1: the people record's `+12`),
`ports=` takes 9 (as he is), `svrtest lan --slot <n> --ports 9,9,-1`.

**The early match (22 Nov).** The game sometimes starts a match with one wrestler's momentum meter full and the
other's empty (about 1 match in 5 here, stock too; the full meter drains again within half a minute). A stock CPU
on EASY / NORMAL never uses it; with the FINISHERS lever it hit its finisher 7 seconds in and won in 20 seconds. So:
(since 24 Nov, on the user's word: a minute at least - EASY 60 s, NORMAL 60 s, HARD 105 s, LEGEND 120 s with the
AUTO values - and the chance grows as the square of the time, so a red CPU pinned in the first minute usually
kicks out too; the sentence below is the first version)
a pinned CPU's "stays down" chance grows from 0 over the kick-out lever x 15 s (EASY 30 s, NORMAL 60 s, HARD 75 s,
LEGEND 2 min), and the CPU's "have I a signature / finisher" answer (`sub_827FF630`, asked by its conditions) is no
for the first 60 s - 1.5 s x the FINISHERS lever. Both read the match's frame count (`0x82E3CD0C`); every lever at 0
leaves the game's own behaviour.

### Before and after, CPU against CPU (JOHN CENA v RANDY ORTON, per CPU; 21-22 Nov)

One build (cpu-ai with main b4a72484), each match to its end or the test's 9 minutes; 40 matches, none with a
fault. "Special moves" = the finisher / signature button's actions (64-66; the set-up machines press the same one
for either, so the two are not told apart - the game's separate signature machines never ran in any match).

Stock (every lever 0), 3 matches a difficulty:

| | min / match | decisions / min | attacks / min | special moves / 10 min | pins / 10 min | kick-outs / pins |
|---|---|---|---|---|---|---|
| EASY | 4.8 | 24.4 | 6.6 | 0.0 | 1.7 | 2 / 5 |
| NORMAL | 5.4 | 24.4 | 5.9 | 0.6 | 1.5 | 2 / 5 |
| HARD | 3.2 | 27.9 | 6.7 | 0.5 | 3.2 | 3 / 6 |
| LEGEND | 3.6 | 23.6 | 6.8 | 2.8 | 3.3 | 4 / 7 |

The first defaults (AUTO before the early-match rules; kick-outs EASY 0, NORMAL 2), 3 matches a difficulty:

| | min / match | decisions / min | attacks / min | special moves / 10 min | pins / 10 min | kick-outs / pins |
|---|---|---|---|---|---|---|
| EASY | 4.1 | 19.4 | 5.1 | 2.0 | 2.4 | 3 / 6 |
| NORMAL | 2.9 | 24.0 | 5.9 | 2.9 | 2.9 | 2 / 5 |
| HARD | 6.2 | 27.1 | 6.3 | 2.2 | 2.2 | 6 / 8 |
| LEGEND | 7.3 | 27.7 | 5.9 | 1.8 | 1.4 | 3 / 6 |

The defaults as they are now (kick-outs EASY 2, NORMAL 4; the early-match rules), EASY and NORMAL 2 matches, HARD
and LEGEND 3:

| | min / match | decisions / min | attacks / min | special moves / 10 min | pins / 10 min | kick-outs / pins |
|---|---|---|---|---|---|---|
| EASY | 5.3 | 22.9 | 5.5 | 1.4 | 1.9 | 2 / 4 |
| NORMAL | 4.2 | 25.8 | 5.9 | 1.8 | 1.8 | 1 / 3 |
| HARD | 6.1 | 29.3 | 6.8 | 1.1 | 1.4 | 3 / 5 |
| LEGEND | 6.4 | 28.0 | 7.0 | 1.3 | 2.3 | 7 / 9 |

New against old in one match (the first defaults, one wrestler with the levers, the other stock): NORMAL - the new
CPU won both (once as each wrestler); HARD - one match unfinished at 9 minutes, one lost by the new CPU.

**What the numbers say, and do not.** Small samples: a row is 1-3 matches, and one match's length swings from 2 to
9 minutes. What holds across the rows: special moves come at every difficulty (stock EASY / NORMAL: almost never -
their set-up machines' go-chance is 0); HARD and LEGEND matches last about twice as long with more kick-outs. What
does not show: more decisions or attacks a minute - the AGGRESSION and MOVE VARIETY levers change which machine
steps pass, but the count of actions a minute stayed where it was. LEGEND's special moves fell (2.8 -> 1.3: the early grace and longer matches spread them, and stock LEGEND's 50 %
set-up chance was there already). NORMAL matches are still a little shorter than stock (5.4 -> 4.2 min). Not measured at all: a human against the new CPU, weapons, ring-out and the
READS lever's effect on a player (it fired in every match - a repeated kind's reversal charge x 1.1 up to the x 3 cap).

**The pin bar and the kick-out by damage (24 Nov, report 0b9b1a: a player took about five finishers, kicked out of
ten pins, then pinned the CPU without a special move).** Read in the generated code and the image, not run yet.

*The player's kick-out bar* is the pin object (made by `sub_82317A60`: `+48` the pinner, `+52` the pinned), updated by
`sub_82318110`. The bar runs 0-120; holding fills `+92` at the rate `+96`, and letting go inside the zone
`+76`..`+80` kicks out (state `+68` 3), outside it fails (state 2, the fill drains 6 a frame, then another try).
- zone start `+76` = `sub_82316FB8`: a 19-step table 10, 15, ... 60, 75, 70, 75 ... 100 by the pinned wrestler's total
  damage (health at the bell `+64..70` minus health left `+56..62` of the stats block, / 19), plus small terms by
  a rating and the weight classes, 0-100;
- zone end `+80` = `sub_82317390` = the start + a width: the health left in the four body parts, weighted, / 120
  each, 4-120 in all.
So the game's zone moves up the bar with damage, and narrows only by what the body parts have left: finishers to
one part leave it wide. **PIN BAR BY DAMAGE** (`cpu_pin_bar` 0-10, 0 the game's own; CPU tab, after PIN KICK-OUT;
the phone app's CPU card): the width x (1 - lever x 8 % x min(1, 1.5 x damage taken / total health)), never under
4, for a wrestler a person plays (his `+2592` controller's `+64` is 0 - the same in every game of an online
match). Online the host's value: session property `0x1000F008`. match.json `cpu_ai.pin_bar`; the replay script
passes it. Test log (`SVR2011_TEST_SMART_LOG`): "smart: pin bar of person".

*The CPU tab's PIN KICK-OUT row is not this bar.* `sub_8221DD88` (15 / 13 / 11 / 9 frames by difficulty) is a
"pressed within N frames" check with 28 callers and three kinds: x 1.0-0.8 by a damage score, x 1.0-0.8 by a
count on the character (`+1978`), x 0.9 after three minutes, +-1 by a rating, x 0.8-1.2 by a game slider, floor 2.
That reads as the timed-press (reversal-style) window, not the pin bar. **Confirmed in one hidden run** (24 Nov,
`SVR2011_TEST_WINDOW_LOG=1`, HARD, a scripted player tapping the reversal, the CPU made to pin him at 70 s): six
callers, all in attack code, kinds 0 and 1, for both wrestlers; six accepted presses during strikes and grapples
(window 10 frames); no call at all in the 132 frames of the pin count. So the row sets how long a reversal press
counts, and nothing about the pin. The row's name and help have been wrong since it shipped; behaviour unchanged,
a new name is proposed to Main (REVERSAL WINDOW).

*The CPU's kick-out* (AI: KICK-OUTS): the lever now takes "stays down" away by the CPU's damage - white lever x
10 %, yellow 8 %, orange 4 %, red none (it was 6 % on every colour). At 10: a white CPU always kicks out, a red
one stays down as the game has it. The early-match rule is unchanged. The tables above were measured with the
old shape. Seen in hidden runs (24 Nov): EASY, lever 6 - yellow "stays down 40 -> 21", orange "60 -> 46"; PIN BAR
BY DAMAGE 10 - "starts 14, width 21 -> 20" at 6 % damage, "starts 18, width 21 -> 18" at 11 % (the scripted
player never got more hurt, and never let go inside the zone: a kick-out through the bar is a hand check).

The new shape, 3 CPU-vs-CPU matches each (Cena v Orton, AUTO, hidden; old shape in brackets, from the table above):

| | min / match | special moves / 10 min | pins / 10 min | kick-outs / pins |
|---|---|---|---|---|
| HARD | 3.9 (6.1) | 1.3 (1.1) | 3.0 (1.4) | 4/7 (3/5) |
| LEGEND | 7.0 (6.4) | 1.2 (1.3) | 2.2 (2.3) | 8/9 (7/9) |

HARD matches are shorter again (stock 3.2 min): a red CPU now stays down as the game has it. LEGEND is where it
was; two of its three matches ended without a pin. Three matches a cell: a direction, not a size.

HARD's AUTO kick-out value went from 5 to 7 for that (user, 24 Nov). Three more HARD matches with 7: 0.7, 7.4 and
4.3 min (mean 4.1; kick-outs 2 of 4). The 0.7 is one match lost at 41 s: a CPU already at red damage, pinned inside
the early-match time, stayed down on a 19 % chance. Without it the mean is 5.9 - three matches cannot tell 5 from 7.

**Open.** The game's signature machines (`S01Front`...) never
start - worth a look at their strategy conditions. 
**Replays** (22 Nov). match.json's `cpu_ai` has `in_use` - the eight values the CPUs play with (AUTO resolved by
the difficulty, online the host's) - and the difficulty, read every world update so a recording cut short has them
right from the bell; `tools/replay_match.ps1` starts the replay's game with them and the CPU tab's five values.
Replays stay approximate (format 1): the same levers, not every decision the same.
