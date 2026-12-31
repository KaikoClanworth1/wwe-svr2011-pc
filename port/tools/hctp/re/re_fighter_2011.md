# How SvR2011 runs a wrestler: state, act start / end, position, collision, climb spots, AI

Read-only research, 17 Dec 2026, for the shared act player and trigger reader (HCTP_FULL_PLAN.md phase 2).
Tags: **[C]** read from code or data, **[L]** likely, **[G]** guess. Addresses are guest addresses in
`port/generated/default/svr2011_recomp.*.cpp`. `f` = a fighter (pointer from the list at `0x82E3CC50`).
Code helpers in this note use hctp_room.cpp's `Rd32 / RdF / WrF / Wr32`.

How it was read: the recompiled asm (comments) indexed per function, plus the decrypted XEX image for vtables and
constants (retail key, basic compression: `port/assets/default.xex` -> a flat image at 0x82000000; the script and the
image stay in the session scratchpad, nothing from the disc is in the repo). The act-flag table in §1.3 was produced by
symbolically running `sub_8218A0D0` for every act 0..31999.

---------------------------------------------------------------------------------------------------------------------
## 0. Short answers (what breaks our wrestlers)

1. **Act 0 is lying face up, act 1 lying face down** - not standing [C]. 2011's own per-act handler for act 0 is the
   get-up (`sub_822E8260` -> `sub_82215E88`, which plays 37 or 20 x4), 441-452 end in act 0, 471-482 in act 1, and the
   act start snaps acts 0 / 1 / 443 / 447 to the ground. HCTP names them the same way (`CMot::Ao` = act 0, `Utsu` = 1,
   `Yotsu` = 2, `Glo` = 3). So every `JumpAct(f, 0)` in hctp_room.cpp (doors 2857 / 2991, SvR acts 1632) **lays the
   wrestler down; he then gets up by himself at once** (down timer `f+1760` <= 0) or stays down (timer > 0): the
   "random falls". And every test `m == 0` meaning "standing" (Fighters 2521, Room31Fighter 1694, Afoot 1719, the door
   prompt 3023) is wrong. Act 20 is not the stance: 20-48 are getting up [C].
2. **The fighting stance is 1700-1859, the walk 70-77, running 50/51** [C predicates; names L from HCTP]. Backstage
   20500 belongs to the 20500-21499 family that `sub_82161168` treats like entrances / cinematics (with 16001-19999,
   30000-30999): no act flags at all, and none of the game's own walk logic (T22 search, wall switch from the walk
   handler, IsRunning) sees it [C].
3. **A JumpAct is a full state change** [C]: vt+8 (`sub_82196DF0`) unlinks the 'SYNC' pair chain, re-bases the
   position on the physics body, reloads the 304-byte act-flag block `f+476` (template `f+780` + `sub_8218A0D0`), clears
   the running flags, and **clears `f+96` (the partner)** for nearly every act. A pair started with two JumpActs ends
   with no partner on either side: whatever reads `f+96` later (act 1000's events, the pin judge, the jump event)
   finds 0. The game starts a pair only through `sub_8218F550`, which re-links after both JumpActs.
4. **Collision is switched per act by the flag block, not by a call** [C]: `f+476` (flag 0) = 0 -> no collision at all;
   `f+556` = 1 -> no stage collision; `f+496` != 0 -> the stage mesh (walls and floors) ignored; `f+564` = 1 -> no wrestler push; `f+740` != 0 ->
   no push up (no landing). Flags reset at every act start, so writing one after a JumpAct lasts exactly that act.
5. **Walls are one-sided slabs** [C]: a body sphere is tested against a triangle only when its centre is between
   0.5 r behind and r in front of the face; it is then put r in front. Wrong-winding faces pull a wrestler **through**
   (he reaches the back side first and is snapped to the front), and a sphere that crosses more than 1.5 r in one
   frame passes through. Touched attributes (`+455`) only come from spheres with flag 0x10.
6. **T22 spots** take their yaw from the locator's rotation, not from the wall; the range test is in x/z; and **any
   wrestler above y -40 blocks every T22 spot** (`sub_824B6758`) [C].
7. Root motion is re-based at every act start from the body (`*(f+304)`), so `f+288` alone never sticks [C].

---------------------------------------------------------------------------------------------------------------------
## 1. State

### 1.1 What "state" is in 2011

There is no separate state word: **the act number `f+212` is the state** (with variant `f+216` = x and track `f+220` =
y), exactly as in HCTP (`CMot::*` predicates all test the act at `CChar+0xA4`) [C]. On top of it:

| field | meaning | tag |
|---|---|---|
| `f+212 / +216 / +220` | act, variant x, track y. Bit 15 of the act passed to JumpAct goes to `+240` (a flag), not into +212 | C |
| `f+228 / +232 / +236` | the previous act / x / y (saved by `sub_82395E10`) | C |
| `f+24` / `+28` | motion frame (float) / previous frame | C |
| `f+476 .. +779` | **act-flag block** (76 words, current act), rebuilt at every act start | C |
| `f+780 .. +1083` | its template, copied into +476 first | C |
| `f+96` | partner / opponent of the current pair (both sides point at each other) | C |
| `f+220` in a pair | **0 = the one who drives (attacker), 1 = the one driven (victim)**: `sub_8218F550` plays (K,x,0) on a, (K,x,1) on v | C |
| `f+1828` | held weapon slot (-1 none); weapon table `0x82DE0220[72]` | C |
| `f+1286` / `+1287` | running / whipped-running flags (cleared at most act starts) | C |
| `f+1760` | float; the act-0 / act-1 handlers don't get up while it is > 0 (down time left) | C read, L meaning |
| `f+444` | area: 0 ring, 1 floor outside, 10 cell roof, 11 ... | C |
| `f+446` / `f+447` | "out of the match" / lost (AI target filter skips `+446 != 0`; get-up skips `+447 != 0`) | C reads, L meaning |
| `f+455`, `+457`, `+400` | touched wall attribute, supported (bit 0), wall normal: see §4 | C |
| `f+2624` | role (0 wrestler, 2/3 manager-valet, 4 / 11 / 13 others); `f+2572` AI stats, `f+2584` controller | C |
| `f+0` vtable | `0x82002E30` = CChar (type 1, `sub_82195BA0`); `0x8200FFF8` = type 4 (`sub_82375F18`, 4752 bytes, act reset `sub_82376670`) | C |

The type-4 class has a lighter act reset (`sub_82376670`: re-links nothing, does not clear `+96`). Which class the
backstage fighters are is not proven: **test: log `Rd32(f)` once per fighter in a room** (0x82002E30 expected).

### 1.2 Act families (2011 predicates; HCTP names where they match)

| acts | 2011 code that tests it | meaning | tag |
|---|---|---|---|
| 0 | `sub_821B67B8` (act==0) -> get-up handler | lying face up (HCTP Ao) | C |
| 1 | `sub_821B67C8` -> `sub_82217620` (plays 21 / 38) | lying face down (Utsu) | C |
| 2, 3 | - | all fours (Yotsu), groggy (Glo) | L (HCTP) |
| 0-19 | flag +44 (`f+520`) only these | "on the ground" family | C flag, L name |
| 20-48 | `sub_821B1DA8` | getting up (24-31 rolling, flag +52; HCTP Koro 24-32, FuraOki 37-48) | C / L |
| 50, 51 | `sub_821B6A18` / IsRunning `sub_821B6A48` (+ `+632` and `+1286 == 1`) | running | C |
| 59 | (port's kWhipRun) | run after an Irish whip | L |
| 70-77 | `sub_821B69D8` (with 9900-9999 and flag `+636`) | walking (HCTP Walk 70-77) | C / L |
| 300-699 | `sub_821B1E78`; drops the weapon at act start when x == 0 | being hit (HCTP Damage 300-700) | C |
| 441-452 / 471-482 | `sub_821B5380` / `sub_821B53A0` -> back to act 0 / act 1 | down, face up / face down variants (443, 448 / 476) | C |
| 660-666 | flag +8 (`f+484`) | falls (660 x0-7, 661, 662, 666) | C flag, L |
| 999-1199 | flag +36 (`f+512`) only these | lift / pick-up family (HCTP Hikiokoshi 1001/1051/1101/1151) | C flag, L |
| 1700-1859 | `sub_821B1ED8`, `sub_821B6AD0` (or flag `+544`) | fighting stance (HCTP Fight 1700-1799) | C / L |
| 2800-2899 | `sub_821B5698` | weapon-carry-type acts (releases +1828 at a pair end) | C test, G meaning |
| 3000-3499, 3850-3929 | `sub_821B3490`, `sub_821B34C8` | strikes standing / at a downed man (HCTP DagekiStand 3000-3299, DagekiDown 3850-3929) | C / L |
| 15000-15800 | `sub_821B3178` | weapon acts | C test, L |
| 256 / 262, 241, 2305, 31000/31001 | flags +80 +144 on 256 / 262 | climb, steps, ladder, cell wall | C |
| 12200-12217 | flag +80 (stage collision off) | run / whip into a T33 object | C |
| 16001-19999, 20500-21499, 30000-30999 | `sub_82161168` ('eMad' component acts) | entrances / cinematics; **20500 backstage walk is one** | C |

### 1.3 The act-flag block

`sub_8218A0D0(act, x, y, f+476)` sets words in the block after `sub_82196DF0` copied the template `f+780` into it and
cleared `+88` / `+108`. Motion data events change the same words mid-act: the event handlers `sub_823C30D0` (set) and
`sub_821D5340` (clear) call `sub_823969E8(block, index, value)`, whose index -> offset table is at `0x82396A08` (index
0..9 -> +0..+36, 10/11/12 -> +40 (1/2/4), 13 -> +44, 16 -> +56, 22 -> +80, 24 -> +88, 27 -> +100, 43 -> +144 ...) [C].

Flags set by `sub_8218A0D0`, x = 0 (full list: run `allflags.py` from the session scratchpad; summary) [C table, L names]:

| word | fighter field | acts (x 0) | what reads it |
|---|---|---|---|
| +0 | `f+476` | template only | 0 -> no wrestler push and no stage collision (`sub_821E70C0`) |
| +8 | `f+484` | 660, 8000-8028, 1977-1983 ... | falls |
| +20 | `f+496` | 149-179, 230-243, 290-299, 580-640, 2400-2599, 3500-3649, 5650-5849 | stage pass: sphere flag 0x2 -> the stage mesh ignored (walls and floors) |
| +36 | `f+512` | 999-1199 | lift family |
| +44 | `f+520` | 0-19 | on the ground |
| +76 | `f+552` | 0-50, 70-73, 300-330, 441-490, 1700-1859, 9000-9999 ... | (also set at act start for many cases) |
| +80 | `f+556` | 180-189, 256/257/262, 552-554, 640, 12200-12217, 24200-24399, 28450-28462 ... | **no stage collision** |
| +88 | `f+564` | 28000-28499 (paired), 937, 1600, 4456-4476 | **no wrestler-wrestler push** |
| +100 | `f+576` | 0-59, 70-99, 300-404, 1700-2099, 3000-3499 ... | ground lock in the ring (y clamped to the ring floor) |
| +132 | `f+608` | 109-148, 1200-1299, 1500-1689, 2100-2399, 16001-16999 ... | act start does **not** re-base the position on the body |
| +144 | `f+620` | 149-189, 230-243, 256, 262, 290-299, 4450-4477 | stage pass: sphere flags 0x102 (walls back on via the 0x100 path) |
| +160 | `f+636` | (template / events) | moving act (with 70-77) |
| +220 | `f+696` | 16001-19999 | entrance acts |
| +264 | `f+740` | (events) | stage correction y zeroed: no push up |
| +268 | `f+744` | 1581, 1598, 15256, 27000-27031, 28600-28607 | wrestler-push special case |

**20500 and our converted keys 12500-12799 get no flag at all** [C]: full stage collision, wrestler push on, not
ground-locked, position re-based at their start.

### 1.4 The state table

| state | test | tag |
|---|---|---|
| standing (fighting stance) | `act in 1700..1859` | C test / L name |
| backstage idle / walk | `act == 20500` (or 20400 in crowd fights); moving: compare `+288/+296` with last frame | C |
| walking (ring walk) | `act in 70..77` or `f+636 != 0` | C / L |
| running by himself | `(act == 50 \|\| act == 51 \|\| f+632) && f+1286 == 1 && !f+1287` | C (`sub_821B6A48`) / L for 1287 |
| running whipped | `f+1287 != 0` (p2 of T21 compares it) or act 59 | L |
| thrown / knocked flying | `f+484 != 0` (falls) or act in 660..666; the victim side of a pair (`f+96 && f+220 == 1`) | L |
| being hit | `act in 300..699` | C test / L name |
| attacking (strike) | `act in 3000..3499 \|\| 3850..3949` | C test / L name |
| in a paired move | `f+96 != 0 && Rd32(f+96 +96) == f`; side: `f+220` 0 drives, 1 driven | C |
| lying face up / down | `act == 0` / `act == 1`; any down state: `f+520 != 0` (0-19), or 441-452 (up) / 471-482 (down) | C |
| getting up | `act in 20..48` | C |
| climbing | `act == 256 \|\| act == 262 \|\| act == 241 \|\| act == 2305 \|\| act in 31000..31001`, or our climb keys | C (2011's own) |
| airborne | `sub_821B9450(f)`: `!(f+457 & 1)` and every bone above the area level | C |
| carrying a weapon | `Rd32(f+1828) != 0xFFFFFFFF` | C |
| pinning / pinned | pinner `Rd32(f+516) == 2` (frame_rate.cpp), pinned = its `+96` | C (port) |
| out cold | `act in 0..19 && RdF(f+1760) > 0` | L - **test: log +1760 after a finisher** |

```cpp
// The fighter-state reader. One call per fighter per frame, after the game's update.
enum class Pose : uint8_t { Unknown, Stance, BackstageWalk, Walk, Run, WhipRun, Hit, Attack, PairDrive, PairDriven,
                            LyingUp, LyingDown, Down, GettingUp, Fall, Climb, Air, Entrance };
struct FighterState {
  uint32_t act, x, y, partner;
  float frame;
  Pose pose;
  bool on_ground, weapon, running, no_stage_col, no_push;
};
inline bool In(uint32_t a, uint32_t lo, uint32_t hi) { return a >= lo && a <= hi; }
FighterState ReadState(uint8_t* base, uint32_t f) {
  FighterState s{};
  s.act = Rd32(base + f + 212) & 0x7FFF, s.x = Rd32(base + f + 216), s.y = Rd32(base + f + 220);
  s.frame = RdF(base + f + 24);
  s.partner = Rd32(base + f + 96);
  s.weapon = Rd32(base + f + 1828) != 0xFFFFFFFFu;
  s.running = (s.act == 50 || s.act == 51 || Rd32(base + f + 632)) && base[f + 1286] == 1;
  s.no_stage_col = Rd32(base + f + 476) == 0 || Rd32(base + f + 556) == 1;
  s.no_push = Rd32(base + f + 476) == 0 || Rd32(base + f + 564) == 1;
  s.on_ground = Rd32(base + f + 520) != 0 || In(s.act, 441, 452) || In(s.act, 471, 482);
  const bool paired = s.partner && Rd32(base + s.partner + 96) == f;
  const uint32_t a = s.act;
  if (paired) s.pose = s.y == 0 ? Pose::PairDrive : Pose::PairDriven;
  else if (a == 0 || In(a, 441, 452)) s.pose = Pose::LyingUp;
  else if (a == 1 || In(a, 471, 482)) s.pose = Pose::LyingDown;
  else if (a < 20) s.pose = Pose::Down;
  else if (a <= 48) s.pose = Pose::GettingUp;
  else if (s.running) s.pose = Pose::Run;
  else if (base[f + 1287] || a == 59) s.pose = Pose::WhipRun;
  else if (In(a, 70, 77) || Rd32(base + f + 636)) s.pose = Pose::Walk;
  else if (In(a, 300, 699)) s.pose = Pose::Hit;
  else if (In(a, 660, 666) || Rd32(base + f + 484)) s.pose = Pose::Fall;
  else if (In(a, 1700, 1859)) s.pose = Pose::Stance;
  else if (In(a, 3000, 3499) || In(a, 3850, 3949)) s.pose = Pose::Attack;
  else if (a == 256 || a == 262 || a == 241 || a == 2305 || In(a, 31000, 31001)) s.pose = Pose::Climb;
  else if (In(a, 20500, 21499)) s.pose = Pose::BackstageWalk;
  else if (In(a, 16001, 19999) || In(a, 30000, 30999)) s.pose = Pose::Entrance;
  if (s.pose == Pose::Unknown && !(base[f + 457] & 1)) s.pose = Pose::Air;  // (cheap; sub_821B9450 is the full test)
  return s;
}
```

The acts of our own room bank (12500-12799) are reported as Unknown: the act player knows them (it started them).
**Test that settles the names**: `SVR2011_TEST_MOTION_LOG=1` in a room with the CPU fighting, one minute; every act
seen with its x/y and `f+520/+556/+564`.

---------------------------------------------------------------------------------------------------------------------
## 2. Starting an act

### 2.1 `sub_82396E80(obj, K, x, y, f1 = start frame)` [C]

= `sub_82395E10(obj, K, x, y, r8 = 1, f1)`. In order:
1. `+228/+232/+236` = old act / x / y; `+212` = K & 0x7FFF, `+240` = bit 15 of K; `+216` = x, `+220` = y;
   `+244..+256` = 0; the 'MoHo' holder's +56 = 0.
2. `+24` = f1 (snapped to the frame step at 25 / 50 Hz global rate).
3. component `'BldC'` (0x426C6443) gets `sub_82155560(act, x, y)` (the act's blend data).
4. **r8 = 1: vt+8 = the act reset** (fighter: `sub_82196DF0`, §2.2).
5. `'eMad'` component's `+3232 = -1`; for a non-cinematic act the 'BldC' component `sub_823B8710`.
6. `sub_82395D58` binds the motion (key lookup in the bank `*0x82E3CC40`); if the key is missing the 'MoHo'
   component's +32 = 0 (motion off) - **a key that isn't in the bank leaves the wrestler with no motion but in the act**.
7. `+28 = +24`, `'ONAK'` component `sub_8226CC80`.

Needs: the key present in the bank (check `sub_82394520(*(0x82E3CC40), K, x, y)` first - hctp_room's HasKey does). No
partner, no position, no facing are set: callers snap first or after.

### 2.2 The act reset `sub_82196DF0` (CChar vt+8) [C]

Run at every JumpAct of a type-1 fighter:
- leaving an 'eMad' (cinematic, incl. 20500) act: `sub_823A05C8` ends it;
- **`sub_823AD258(SYNC)`**: takes the fighter out of any synchronised chain ('SYNC' 0x53594E43, a linked list
  +36 / +40); every member's owner gets `sub_82395908(owner, 1)`;
- the act-flag block: `+476 := +780` (template), `+564 = 0`, `+584 = 0`, then `sub_8218A0D0(act, x, y, f+476)`;
- clears +1944, +1804, +1966/1967 (255/-1), +1998, +1301..1307, +2022/2023, +2123, +1432, +1348 = -1;
- running flags `+1286 / +1287 / +1294` cleared unless the new act is a run (`sub_821B6A18`) or he keeps running;
- weapon: `+1828 = -1` (dropped) when the new act is a hit reaction 300-699 with x == 0, a lift (sub_821B9788) with
  x == 0, or the act is in the release set (`sub_821BDFC0`) with x == 0;
- **position re-base**: unless the act is 2800-2899, 3500-3699, 5850-5949, 1620-1628, 2600-2698, a walk (69D8) or
  flag `+608` is set: `sub_82396250(motion comp, sentinel)` = `f+288/+296 := body (*(f+304)) +0/+8`, the root-motion
  accumulators lose their last delta;
- acts 447, 0, 1, 443: `sub_8218EB88(f)` (ground height);
- **`f+96 = 0`** unless (act 6677/6678 with x 1/2) or act in {15350, 15360, 23102, 23112} (`sub_821B51C8`,
  `sub_821B2910`);
- 1164/1168 sub-objects vt+24 (reset), +2612 = 0, +2613 = 1, +1576/+1580 = 0, and more per act family.

### 2.3 How the game starts a synchronised pair: `sub_8218F550(a, v, K, x)` [C]

1. `a+96 = v`, `v+96 = a`.
2. Variant x: for some K it picks x itself (130 + random over the variants present, 135 / 136 for 903 x15, 130 / 135
   for 7037 / 7038 by the 'CPRO' component's byte +504 of each).
3. Acts 7200 / 7440 / 7344 and `sub_821B3DD0(K)`: `sub_8217C2B8(a, 28, 1)`.
4. **`JumpAct(a, K, x, 0)`, then `a+96 = v`; `JumpAct(v, K, x, 1)`, then `v+96 = a`** - the reset cleared +96, the
   pair re-sets it after each.
5. Copies the per-pair tables: `+2172..` -> partner `+2284..` (8 words each way), `+2276/+2280` = person ids,
   `+2319..` / `+2327..` 8 bytes each way from each one's 'CPRO' component (0x4350524F, holder `+2632`) +296.
6. **`sub_823AE788(SYNC(a), SYNC(v))`**: links both into one SYNC chain (from then on the pair is skipped by the
   wrestler push, the stage push-out of one moves the other in x/z (§4.4), and the jump event drives both).
7. flag `+8` = 1 on both blocks (`sub_8286E4C0`), the 'CATA' components cleared (`sub_823AC478`), flag `+36` = 1 on
   both, `sub_8269C9A0(11, a+1088, v+1088)`.
8. Then by move class: `sub_821B57F8(K)` -> `sub_8221A628`; `sub_821B9F10` -> `8220AB68 / 8220ACA8`; else
   `sub_82202EC8(a, v)`, vt+64, the 6 controller slots `sub_821A30D8`, `sub_821819C0(a, v)`.
9. **No placement** - callers do it (T33: `sub_824B23F0` snaps the victim to the spot / object, `sub_824B2810` steps
   him along his facing).

The game itself calls `sub_8218F550` with gimmick-bank keys (T33 grapple `sub_824B3480`: K = p1 = 12312 etc.), so
**calling it with our room keys is the supported way** [C]. Requirement: both (K, x, 0) and (K, x, 1) in the bank.

**The crash at act 1000 frame 64** [L]: 1000 is in the 999-1199 lift family (flag +36), a paired act; its motion
carries a jump / pair event at frame 64 whose handler (`sub_821D4B50`, or slot 123 `sub_821D66D8` -> `sub_82191AA8`)
calls `sub_8218F550(f, f+96, ...)`; with `f+96 == 0` the first store `stw r3,96(r4)` writes guest address 96. The pair
link was lost because the act was started with a plain JumpAct. Never use 1000-1199 without `sub_8218F550`.

### 2.4 Leaving the previous state [C]

| what | done by | note |
|---|---|---|
| grapple partner released | the reset clears own `f+96`; SYNC unlinked | the partner's `+96` still points at him until its own next act: **JumpAct both** |
| weapon | kept, except hit reactions / lifts with x 0 and `sub_821BDFC0` acts (then `+1828 = -1`); the release event (`sub_821D5340` index 16) also drops it for 2200-2299 / 2800-2899 | to keep a weapon through an act, restore `+1828` after the JumpAct (the weapon object's own `+96` holder stays) [L] |
| hit colliders | the act-flag block is rebuilt; 'CATA' attack data cleared only by `sub_8218F550` | an act with no flags has the template's colliders [L] |
| running | `+1286/1287/1294` cleared (non-run acts) | |
| AI | not told - it reads acts every frame on its own thread (§6) | |

```cpp
// Start an act on one wrestler: (K, x, y) from the room bank, placed after the start (the game's own order: T22
// sub_824B67D0 plays first, then snaps, because the reset re-bases the position on the body).
bool StartAct(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t x, uint32_t y, float px, float py,
              float pz, float yaw, bool keep_weapon) {
  if (!HasKey(ctx, base, key, x, y)) return false;
  const uint32_t weapon = Rd32(base + f + 1828);
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = key, ctx.r5.u64 = x, ctx.r6.u64 = y, ctx.f1.f64 = 0.0;
  sub_82396E80(ctx, base);  // full reset: SYNC unlinked, +96 cleared, flags rebuilt
  ctx = saved;
  if (keep_weapon) Wr32(base + f + 1828, weapon);
  PlaceBody(base, f, px, py, pz, yaw);  // +288..+296, +276 and body +0/+4/+8 (+704/+768 copies)
  return true;
}

// Start a synchronised pair the way the game does (links, SYNC, per-pair tables), then place both.
bool StartPair(PPCContext& ctx, uint8_t* base, uint32_t a, uint32_t v, uint32_t key, uint32_t x, float ax, float ay,
               float az, float ayaw, float vx, float vy, float vz, float vyaw) {
  if (!HasKey(ctx, base, key, x, 0) || !HasKey(ctx, base, key, x, 1)) return false;
  const auto saved = ctx;
  ctx.r3.u64 = a, ctx.r4.u64 = v, ctx.r5.u64 = key, ctx.r6.u64 = x;
  sub_8218F550(ctx, base);
  ctx = saved;
  PlaceBody(base, a, ax, ay, az, ayaw);
  PlaceBody(base, v, vx, vy, vz, vyaw);
  return Rd32(base + a + 96) == v && Rd32(base + v + 96) == a;
}
```

Converted pair keys must therefore be authored as (K, x, 0) attacker and (K, x, 1) victim tracks with the same x, the
2011 convention (T33 uses x = 1).

---------------------------------------------------------------------------------------------------------------------
## 3. Ending an act

### 3.1 How 2011 leaves a finished motion [C]

Two mechanisms, both in data or per-act code - nothing generic watches "motion over":
1. **Jump events in the motion data.** The fighter's event vtable (`0x8200FFF8` slots 64+ / CChar's equivalent) has
   per-op handlers; the jump handler `sub_821D4B50` reads `[op][u16 act][u8 x]`. For a pair act (`sub_821B57F8`) with a
   partner it restarts the pair with `sub_8218F550(f, f+96, act (| 0x8000 when the current act has bit 15), x)`;
   otherwise it stores the pending act / x in the event component (+92 / +96 pointers, frame +104 = 0) and rebinds
   the motion of both partners (`sub_82395D58`), or returns 0 with no partner so the caller does a plain act change.
   The HCTP converter keeps ops 49/50/51 only when the target is converted or jump-mapped (`hctp2ymks.py` JUMP_OPS).
2. **Per-act handlers ("character job")**: a vtable of ~120 handlers at `0x82008790..0x82008984`, each "if the act is
   mine (predicate), act" - e.g. `sub_822E8260` act 0 -> get up, `sub_822E82C0` act 1 -> get up face down,
   `sub_822E81A0` 441-452 -> act 0, `sub_822E8200` 471-482 -> act 1, others poll `sub_823960B0(f, frame)` and start
   the next act at a frame. They cover the game's own act families only.

So **an act with no jump at its end and no handler (20500 excepted: the 'eMad' code drives it) stays on its last
frame** [L] - the "stuck" wrestler. Test: play a converted key with its jumps stripped on one wrestler, log `+212`,
`+24` for 300 frames; expected +212 unchanged, +24 stops at N-1.

### 3.2 Why `JumpAct(f, 0)` leaves him lying, and 443 / 448 / 476 / 1000

- **0 is lying face up** (§0). The act-0 handler `sub_82215E88` gets him up only when `f+1760 <= 0`, `+447 == 0`,
  not in 450-457 etc.; then plays 37 (when `sub_821943C8(+80)`) or 20 x4 / x0 by `+446` and the 'CCBO' component (holder +2632) +112.
  With the timer at 0 he gets up at once (a fall + get-up on screen); with time left he lies there.
- **443 / 448** (441-452) are face-up down states; when they end, `sub_82215D28` puts him in act 0 (unless
  `sub_821F7280` says the AI / player acts first), and act 0 gets him up. Right for "victim left on his back".
- **476** (471-482) is the same face down, ending in act 1 -> `sub_82217620` (21 / 38).
- **1000** is not "lying": it is a paired lift act (§2.3). Wrong for any end state.

### 3.3 The right calls [C for the mechanics, L for the choice of acts]

```cpp
// Remember what he was doing before our act, to give it back.
struct Saved { uint32_t act = 20500, x = 0, y = 0; };
Saved Before(uint8_t* base, uint32_t f) { return {Rd32(base + f + 212) & 0x7FFF, Rd32(base + f + 216), Rd32(base + f + 220)}; }

// (a) attacker back on his feet: his previous standing act (20500 for backstage walkers, 1700 + x for the ring
//     stance); never 0 / 20 / 1000.
void EndOnFeet(PPCContext& ctx, uint8_t* base, uint32_t f, const Saved& s) {
  uint32_t act = s.act;
  if (act < 70 || (act >= 300 && act < 700) || (act >= 999 && act < 1200)) act = 20500;  // (he was down / hit / paired)
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = act, ctx.r5.u64 = act == s.act ? s.x : 0, ctx.r6.u64 = 0, ctx.f1.f64 = 0.0;
  sub_82396E80(ctx, base);
  ctx = saved;
}

// (b) victim on the floor, face up (0) or down (1), getting up by himself after 'down' seconds of game time
//     (+1760: the get-up handler waits while it is > 0; its unit and who counts it down are not traced - L;
//     test: write 2.0 and time the get-up).
void EndOnFloor(PPCContext& ctx, uint8_t* base, uint32_t f, bool face_down, float down) {
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = face_down ? 1 : 0, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.f1.f64 = 0.0;
  sub_82396E80(ctx, base);  // acts 0/1 also run the ground-height query at their start
  ctx = saved;
  WrF(base + f + 1760, down);
}

// (c) an act cut short: give both their acts back (each JumpAct clears its own +96 and leaves the SYNC chain); the
//     driven one goes to the floor, the driver to his feet. Props of the act: stop their motion (StopPoseCopy).
void CutShort(PPCContext& ctx, uint8_t* base, uint32_t a, const Saved& sa, uint32_t v) {
  EndOnFeet(ctx, base, a, sa);
  if (v) EndOnFloor(ctx, base, v, false, 0.0f);
  if (v && Rd32(base + v + 96) == a) Wr32(base + v + 96, 0);
  if (Rd32(base + a + 96) == v) Wr32(base + a + 96, 0);
}
```

End detection, as the game does for T33 (`sub_824B2960`): **`(Rd32(f+212) & 0x7FFF) != key`** (someone - a hit, the
jump event - replaced it), or `RdF(f+24) >= frames - 1` for our own keys (we know N). Both must be checked: a wrestler
hit during an act is no longer in it, and the act player must then let go of him without touching his act.

Better than code at the end: **give each converted key a jump event** (op 49/50/51 via `--jumpmap`) to 2011's own
continuation - victim 443 (face up) / 476 (face down), attacker 20500 (or 1700) - then the motion ends cleanly inside
the game, at the right frame, with no hook. Pair keys end on a pair jump only if the next act is a pair act too.

---------------------------------------------------------------------------------------------------------------------
## 4. Position and collision

### 4.1 The position copies [C unless marked]

| copy | role |
|---|---|
| `f+288/+292/+296` (+300 = 1) | the wrestler's position, what everything reads |
| `f+272..+284` | rotation, `+276` yaw (wrapped to +-pi; `sub_8218CEF0(f, d)` turns) |
| body `*(f+304)` +0/+4/+8 | the physics body's position. **Every act start re-bases x/z of `f+288` on it** (`sub_82396250` from `sub_82196DF0`, unless flag `+608` or the act families in §2.2) - hence "writing +288 alone doesn't stick" |
| body +704, +768 | two more copies the body eases from (port observation online, hctp_room.cpp PlaceBody) [L] |
| component `+368..+376` | this frame's accumulated collision correction (cleared by `sub_821E70C0`) |
| component `+116` | the landed height (sphere y + r) when the stage pushed it up |

Order in one frame [L - the update loop itself is reached through vtables and was not walked]:
1. control: input / AI pad (`sub_82216C58` -> `sub_8221D320`; CPU `sub_8221D148` -> AI `sub_827EB298`);
2. the character job: act handlers (§3.1), walk / run movement `sub_82306F90` (adds the run velocity to `+288`, calls
   the wall switch `sub_82306B10` when `+455 != 0`);
3. motion advance: the root-motion delta (motion component +16..+24, accumulated in +160..+168 / +64..+72) moves
   `+288`; motion events fire (jump, flags);
4. **collision manager `sub_821E70C0`** (once a frame): clears the touched bytes, wrestler-wrestler pass, stage pass,
   applies the correction `sub_821E6998` to `+288` and the spheres;
5. body / draw update from `+288` [G].

**Test**: a REX hook logging `f+288` and `*(f+304)` at the entry and exit of `sub_821E70C0` and of `sub_82216C58`, 60
frames of walking: shows which of 1-5 writes the body.

Root motion: the act's track y0/y1 root translation is applied every frame relative to where the act started (the
re-based body position). A converted HCTP act therefore moves the wrestler by its own root path - it needs the
start place set **after** the JumpAct (as `sub_824B67D0` does) and its end place is wherever the root path ends.

### 4.2 Gravity, ground, supported

- No gravity integration was found for walking or standing acts: the height is the motion root y plus the
  stage's upward push-outs [L]. Downward motion exists only in acts whose root goes down (falls 660-666).
- **World floor y = 0** [C]: `sub_821E5910` first clamps any sphere whose bottom is below y 0 (`y + r > 0`, y down is
  positive) to `y = -r`, unless the owner's `+924` and `+920` are both set.
- `+457` bit 0 = "pushed up this frame" (total stage dy < -0.01), bit 1 / `+458` = history (shifted each frame by
  `sub_821E70C0`); the component's `+116` = landed height. `sub_821B9450` = airborne.
- In the ring (`+444 == 0`) with flag `+576` (100) set and `+556` clear, the sphere is held at the ring floor height
  returned by `sub_8219B8B0` [C]; outside the ring nothing holds a wrestler down.

**So a wrestler who walks off a raised floor keeps his height** until an act with a falling root plays [L]. **Test**:
walk off room 30's catwalk (y -30) and log +292 / +457 for 120 frames.

### 4.3 The collision manager `sub_821E70C0` [C]

Per frame, for each collision component c (owner `o = c+32`, body spheres `c+56[c+48]`):
1. clears `o+368..+396`, `o+450..+456`, `o+459..+462`, shifts `+457` into `+458`, clears `+457` bit 0.
2. **Wrestler-wrestler pass** (pairs of components, vt+32 does the push), skipped when: `o+476 == 0`, `o+564 == 1`
   (flag 88), the two are in one SYNC chain (a pair), or the `+744 / +692 / +556` special cases; also a held weapon
   (+80 == 11, act 15010) vs its holder.
3. **Stage pass**, skipped for the whole component when `o+476 == 0`, act in {1682, 1683, 1684, 3501, 3561, 11152}, or
   **`o+556 == 1` (flag 80)**. For each sphere with radius != 0 and sphere flag 0x2 clear: `sub_821E5910(c, sphere,
   out)`; keeps the largest |dx|, |dy|, |dz| over the spheres (dy only from spheres with flag 0x1 clear).
4. `o+740` (flag 264) != 0: dy = 0. `sub_821E6998(c, d, 0)` adds d to `o+288` and the spheres; **if `o+648` (flag
   172) == 0 and he is in a SYNC chain, the partners move by the same x/z** - a pair pushed out of a wall moves together.

### 4.4 The stage driver `sub_821E5910(c, sphere, out)` [C]

Sphere: `+16..+24` x y z, `+32` radius, `+36` flags (0x1 no y, 0x2 skip normal triangles, 0x10 records touches, 0x80
collides with class-2 triangles, 0x100 forced on).
1. world floor clamp (§4.2);
2. pass 1: objects / weapons in `stage+22512` (not with SYNC partners; `+416` touched object, class >= 128 ->
   `sub_822C7C00`);
3. ring / arena-specific floors (`sub_821871B0` arenas: `sub_821E4B40` tables) or `sub_821E5408`;
4. **pass 2, only outside the ring (`o+444 != 0`)**: `o+620 != 0` (flag 144) -> sphere flags |= 0x102;
   `o+556 != 0` or `o+496 != 0` (flags 80 / 20) -> |= 0x2. A sphere with 0x2 and not 0x100 skips the stage mesh.
   Cells: `2*int(|v|/10) + (v<0)` for v = z-r, z, z+r (deduplicated, < 120: **|z| < 600**); for each,
   `sub_826AB2E8(trip(area), sphere, cellList, n, 255)`;
5. touched data, **only from spheres with flag 0x10, once a frame (`+455` still 0), attribute top byte 0, low byte
   not 0 / 0xF9 / 0xFF**: `+455` = low byte, **`+400..+412` = the touched triangle's front normal** (world, from the
   TRIP's `+192`, written by `sub_826AA988` = the triangle's local (0,-1,0)), `+416 = 0`; `+459/+462` = byte 1,
   `+461` = byte 2, `+460` = the first low byte;
6. out = sphere moved - sphere before; dy < -0.01 -> `+457 |= 1`, component `+116` = y + r.

### 4.5 Triangles: why thin or one-sided walls are walked through [C]

Broad phase `sub_826A9CD8(record, sphere)`: record `+12` / `+28` = **x min / x max** (svr08_stage.py `tri_xrange`
writes them; re_runtime.md calls them a y range - it is x) must overlap `x +- r` (both 0 = always). Then the sphere
centre goes into the triangle's frame (`sub_8216B248` with the record matrix): **d = -local y must satisfy
`-0.5 r <= d < r`**, and `|local x|, |local z| <= +88 + r` (near flag 1 edge band, 3 inside). Narrow `sub_826AAFE0`:
class 2 needs sphere flag 0x80, class 3 always, others need flag 0x2 clear (or 0x100); the in-plane test accepts both
windings; **the face push-out puts the centre at d = r on the front side** (local y = -r), vertex / edge modes the same
way.

Consequences:
- **Front = local -y = where the wrestler must be.** A wall whose front faces into the solid (wrong winding /
  matrix) lets him reach the back face; as soon as he is within 0.5 r behind it he is **snapped to the front, i.e.
  through the wall**.
- **Tunnelling**: a sphere that moves from d >= r to d < -0.5 r in one frame is never "near": max safe step
  per frame is 1.5 r (sphere radii: read `c+56[i]+32`; **test**: log them once - the running speed in a frame must
  stay under 1.5 x the smallest radius that carries walls).
- A thin wall needs **two faces back to back** (one per side), or a box thicker than the largest step; a lone plane
  stops only from its front.
- A sphere centred beyond the triangle's in-plane extent + r slides off its edge (edge / vertex modes push it round).
- Floors are the same: front up (local -y = world -y).
- A triangle only exists for the query in the z-cells it is indexed in (`index_build`); a moved triangle must be in
  every cell along its path.

What collision data must look like to hold: per room HMD with every face's front pointing into the walkable space;
walls as closed boxes or double faces; floors front up, overlapping walls at the base; x range words right; cells
rebuilt; attributes: 0xFF / 0 / 0xF9 for "no touch event", 0xED for room walls, 0xDF (or our own tags) for trigger
faces - and only faces meant to trigger carry them.

### 4.6 Switching collision for one act [C]

All per act, reset at the next act start (write after the JumpAct):

| want | write | notes |
|---|---|---|
| no stage collision at all (walls and floors) | `Wr32(f+556, 1)` | whole stage pass skipped |
| stage mesh ignored, ring floor clamps kept | `Wr32(f+496, 1)` | sphere 0x2 |
| no push up (no landing) | `Wr32(f+740, 1)` | dy zeroed |
| no wrestler-wrestler push | `Wr32(f+564, 1)` | or SYNC-link the two |
| nothing at all | `Wr32(f+476, 0)` | also no wrestler push |
| walls off but floors on | **no flag** - disable the wall triangles: record `+12/+28` far away, or the 5th argument of `sub_826AB2E8` (lr 0x821E626C) = their low byte | |

Motion data can do the same mid-act with the set / clear flag events (index 22 = +80, 5 = +20, 24 = +88; table §1.3).

### 4.7 Is a place free; nearest free place [C mechanics, L recipe]

`sub_826AB2E8(trip, sphere, 0, 0, 255)` with no cell list tests **every triangle** of the area and pushes the sphere
out of the first one it overlaps; it returns that triangle's attribute (0 = free). Repeating until it returns 0 walks
the sphere to the nearest free place around it.

```cpp
// A place is free for a wrestler-sized sphere (radius r, centre at the waist) in the current stage area; 'out' gets
// the nearest free position (unchanged if free). Sphere and frame on the guest stack, as hctp_room's SpawnWeapon does.
bool PlaceFree(PPCContext& ctx, uint8_t* base, float x, float y, float z, float r, float* out) {
  const auto saved = ctx;
  const uint32_t sp = (saved.r1.u32 - 0x400) & ~15u, sph = sp + 0x200;  // (sphere 64 bytes; callee frames below sp)
  for (uint32_t o = 0; o < 64; o += 4) Wr32(base + sph + o, 0);
  WrF(base + sph + 16, x), WrF(base + sph + 20, y), WrF(base + sph + 24, z), WrF(base + sph + 28, 1.0f);
  WrF(base + sph + 32, r);
  Wr32(base + sph + 36, 0x80);  // (class-2 triangles too; 0x2 clear)
  ctx.r1.u64 = sp;
  ctx.r3.u64 = Rd32(base + 0x82E35530);  // stage
  sub_821874C8(ctx, base);                // TRIP of the live area
  const uint32_t trip = ctx.r3.u32;
  bool was_free = true;
  for (int i = 0; trip && i < 8; ++i) {
    ctx.r1.u64 = sp, ctx.r3.u64 = trip, ctx.r4.u64 = sph, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 255;
    sub_826AB2E8(ctx, base);
    if (ctx.r3.u32 == 0) break;
    was_free = false;  // (pushed out of one triangle; test again from there)
  }
  out[0] = RdF(base + sph + 16), out[1] = RdF(base + sph + 20), out[2] = RdF(base + sph + 24);
  ctx = saved;
  return was_free;
}
```

Use it before every `PlaceFighter` at an act's end place (two spheres, waist and chest height, r of the body's
largest sphere), and keep a wrestler from being put inside a prop. Wrestlers are not in the TRIP: test the other
fighters' `+288` with the wrestler radius separately. **Untested** - the struct layout beyond +16..+36 is what the
driver reads; confirm with one call at a known wall in a test room.

---------------------------------------------------------------------------------------------------------------------
## 5. T21 / T22 spots

`sub_824B6A70(f)` (the walk handler calls it when `+455` is 0xDF / 0xE0 and he is not running) [C]:
1. walks all gimmick elements (`*0x82E3DBCC`, count +16), type 22 only;
2. `sub_824B69E0(elem, f)`:
   - **`sub_824B6678`**: radius `p0 >= 0.01` and **x/z distance** from the locator (`elem+32`) to `f+288` <= p0
     (`sub_8269E610` is x/z only - height is not checked);
   - **`sub_824B6758`** must find nobody: busy when **any** wrestler (slots 0-8) is already in act `(int)p1`, **or
     any wrestler is higher than y -40** (`f+292 < -40.0`). One wrestler on a high roof switches every T22 spot off;
   - the key `(int)p1, 0, 0` must be in the bank;
3. `sub_824B67D0(elem, f)`: **JumpAct(f, p1)** (x 0, y 0, frame 0), then:
   - element with a model (`elem+92`): `f+288..+300` = the T23 object's `+288..` (x, y, z - **y too**), `f+272..+284`
     = the object's rotation (whole), body x/z;
   - else: `f+288 / +296` = locator x / z (y kept), body x / z, **`f+276` = locator rotation y** (`vt+24` -> +4),
     wrapped to +-pi.

**The yaw comes from the locator, never from the wall** [C]. The direction the wrestler faces for a climb is whatever
the converter wrote in the T22's locator rotation; hctp_room's yaw flip after the start (Climb, lines 160-166) patches
a wrong locator.

T21 (`sub_824B6168`, running into 0xDF / 0xED): same element walk for types 21 / 31, p2 = required running state vs
`f+1287`, p3 use limit, vt+72 busy, vt+60 start [C, re_svr2011.md §4].

**Keep T22 or climb from the wall?** The driver exposes, for the first touch of the frame by a 0x10 sphere: the
attribute (`+455`), the triangle's **front normal (`+400`)**, bytes 1 / 2 (`+459/+461`); not the triangle index
or its corners [C]. That is enough to start a climb from the wall itself:

```cpp
// In the sub_821E5910 hook (after __imp__): a climbable face touched by a walking / running wrestler.
// Front normal n points out of the wall, towards him; he faces into it: yaw = atan2(-nx, -nz).
const uint8_t attr = base[f + 455];
if (g_climb_attr[attr]) {
  const float nx = RdF(base + f + 400), nz = RdF(base + f + 408);
  const float yaw = std::atan2(-nx, -nz);
  // climb key for this attribute (byte 1 / byte 2 of the face can carry the height class: +459 / +461)
  // start: StartAct(...) at his own x/z, then the climb's root carries him up; check PlaceFree at the top.
}
```

Pros of the wall route: no spot data, any face of the right attribute works, the facing is the wall's, the busy
rule (-40) and the x/z-only range do not apply. Cons: `+455/+400` come only from spheres with flag 0x10 and once a
frame, and the touch needs the wall in front of him in the right winding (§4.5) - **test**: log `+455` and `+400`
while walking into room 30's crate stack from each side. T22 stays useful for door-like acts that must start from an
exact place.

---------------------------------------------------------------------------------------------------------------------
## 6. AI

- The AI runs on its own thread (roster.cpp, `sub_82804C00`) and acts only through its pad: the controller update
  `sub_8221D148` (r3 = controller +32) steps the AI `sub_827EB298`; the character job reads the pad once a frame
  [C, port notes].
- **Target**: `sub_82804C00(ai)` -> `ai+2728` = index of the nearest person (role `+2624` 0 / 2 / 3, `+446 == 0`),
  x/z distance only [C, roster.cpp]. The AI pair object (`sub_8280CFD0`: +0 the character, +20 its target) carries
  it (slobber_knocker.cpp).
- **Leave someone alone during an act** [L]: in the `sub_82804C00` hook (roster.cpp already replaces it) skip
  fighters the act player marks busy, and clear `pair+20` if it names one; for a CPU that is itself in an act, skip its
  controller update in a `sub_8221D148` hook (frame_rate.cpp shows how) so its pad stays empty while the act runs.
  Do not use `+446` for it: the match logic reads it as out of the match.
- **Walls**: the AI unsticks itself from walls by the touched normal (`sub_82829BA8`: reads the target's `+444`,
  `+1828` and `+400/+408` and picks a stick direction away from the wall); other AI routines read `+455` (243 in
  `sub_8284D4E0/7F8`, any in `sub_828509C0`) [C, re_svr2011.md].
- **Gimmicks**: the CPU uses T33 spots through `sub_824B2D28` / `sub_82295398` (prompt and AI choice); T21 / T22
  fire for anyone who runs / walks into the wall, CPU included - there is no AI decision to climb [C/L]. To make a
  CPU climb or use an HCTP gimmick, the act player must decide (distance, random, a cool-down) and start the act
  itself (§2) [L].
- **Out of reach**: the target pick ignores height, so a man on a roof or a crate is "nearest" and the CPU walks
  under him and pushes into the wall. Add `|dy| < 10` (or "reachable by a climb spot") to the pick in the same hook,
  and let the unstick routine work [L].

---------------------------------------------------------------------------------------------------------------------
## 7. Tests that would settle the open points

| question | test |
|---|---|
| which class the room fighters are | log `Rd32(f)` per fighter once (0x82002E30 = CChar) |
| state names (1.2) | motion log in a CPU-vs-CPU room match, 1 min: act / x / y, `+520 +556 +564` |
| end of an act with no jump | play a converted key without jumps, log `+212 +24` 300 frames |
| `+1760` unit | `EndOnFloor(.., 2.0f)`, time the get-up |
| who writes the body | log `+288` / `*(f+304)` around `sub_821E70C0` and `sub_82216C58` |
| walking off a ledge | room 30 catwalk, log `+292 +457` |
| sphere radii vs speed | log `c+56[i]+32` and the run step per frame |
| wall touch data | log `+455 +400 +408` walking into the crate stack from 4 sides |
| PlaceFree | one call at a known wall: returns non-zero, out is r in front of it |

## Helper scripts (session scratchpad, not in the repo)

`q.py` (asm index: `dis`, `calls`, `grep`, `gf`), `small.py` (small functions in a range), `img.py` (words / floats
from the decrypted image), `xex.py` (decrypt + decompress `default.xex`), `emu.py` (symbolic run of
`sub_8218A0D0`), `allflags.py` (§1.3 table), `acts.py` (JumpAct call sites with their constants).
