// HCTP's reversal window in its rooms [C re_play_rules.md 17.32; row ALL-87], on 2011's one button. Does he reverse? HCTP: his press is at most so many
// updates old: 18 to 6 by how often he has reversed lately and how much he is hurt, and half his ability more. No difficulty in it. Who presses too early
// has to wait until that press is 31 updates old.
// 2011 has the same clock: his press's age (+1348, -1 none), one more every update (sub_82214790), a press counts only when there is none
// (sub_822131B8), forgotten after a time (+116 of his control). So only the time, the window and the count are ours; everything else that 2011 asks (his act
// allows it, he can still stand, the fields it writes, ..) stays. 
// A COMPUTER man goes by the same rule, once the room's set has HCTP's 16 numbers ('comreverse'; without them he is asked as in 2011): he presses by
// chance, one roll an opening, hit or miss, and none for the next 31 updates [C 17.33]. All of 2011's own way for him is in sub_828162C8, which is left out then:
// his rolls, and the sure reversal on LEGEND after some hits (+1533, sub_82815AD0). Rests: the referee's count of 5, HCTP's two people who always reverse.
// OURS: the ability (HCTP's byte, 2 to 20) is his own technical rating, 0 to 19, and 1 (OwnRating: the match's copy is 20 for everybody).
// HCTP's rooms with the normal moves off only; SYM's rooms keep 2011's.
// (written 26 Dec, potential until it is played; only the match's own state: the same in both games online)
#include "hctp/hctp.h"
#include "hctp/match_sum.h"

#include <algorithm>

#include "backstage_normal.h"

REX_EXTERN(sub_827FC298);
REX_EXTERN(sub_828083D0);
REX_EXTERN(sub_82194570);

namespace svr2011::hctp {
namespace {
constexpr uint32_t kAge = 1348, kStats = 2572;
constexpr uint32_t kCatch = 15476, kForgotten = 30, kNone = 0xFFFFFFFFu;
constexpr uint32_t kDifficulty = 0x82E3DE00 + 10342;  // (0 EASY .. 3 LEGEND)
constexpr uint32_t kRollAgain = 31, kRowEnds = 250;

struct Reverser {
  uint32_t man = 0;
  int count = 0;
  uint32_t act = 0, yes = 0;  // (his act; match frame + 1 of the last yes, until his act changes: then it counts)
  uint32_t rolled = 0;        // (a computer man: match frame + 1 of his last roll)
  int row = 0;                // (hits taken in a row, and match frame + 1 of the last)
  uint32_t hit = 0;
  uint32_t press = 0;         // (a computer man: his press comes in this update's own step)
  uint32_t control = 0;       // (... and whose control it is, sub_82194570: set with it)
  uint32_t asked = 0, rolls = 0;  // (for the log: updates his AI came by, openings it rolled at)
};
Reverser g_reverser[8];
const AtMatchStart g_fresh_reverser([] { Fresh(g_reverser); });

bool Ruled(const uint8_t* base) { return OwnMeter(base) && !Cur().game; }

Reverser* Of(const uint8_t* base, uint32_t man) {
  if (!man || !Ruled(base)) return nullptr;
  uint32_t i = 0;
  while (i < 8 && Rd32(base + kChars + 4 * i) != man) ++i;
  if (i == 8 || (ComputerMan(base, man) && !ComReverseLine(0, 0))) return nullptr;
  if (g_reverser[i].man != man) {
    g_reverser[i] = {man, 0, Rd32(base + man + 212) & 0x7FFF};
    const auto own = [&](uint32_t which) { return OwnRating(base, man, which); };
    const uint32_t record = Rd32(base + man + 2588);
    UpdateLogNote(fmt::format("ratings: fighter {} (0-19): grapple {}, submission {}, speed {}, technical {}, durability {}; the match's copy: technical {}", i, own(0), own(1),
                              own(2), own(3), own(4), record ? int(base[record + 299]) : -1));
  }
  return &g_reverser[i];
}

int Half(const uint8_t* base, uint32_t a) { return int16_t(uint16_t(base[a]) << 8 | base[a + 1]); }

int Ability(const uint8_t* base, uint32_t man) {
  const int own = OwnRating(base, man, 3);
  return own >= 0 ? std::clamp(own + 1, 2, 20) : 10;
}

// His act allows no reversal in HCTP [C 10.9, 13.5, 17.33: +0x18A bit 5]: who rides, and who stands, walks, runs or strikes with a weapon in his hands
// (HCTP's 15020 to 15199; 2011's own armed walk is 20400). His other acts go by 2011's own word (+552).
bool NoReversal(const uint8_t* base, uint32_t man) {
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  return HasRide(man) || (Rd32(base + man + 1828) != kNone && ((act >= 15020 && act <= 15199) || BackstageWalk(act)));
}

int Window(const uint8_t* base, const Reverser& r) {
  constexpr int k[] = {18, 16, 14, 12, 10, 8, 6};
  return k[std::clamp(r.count, 0, 6)] + Ability(base, r.man) / 2;
}

// What his target does to him now: 0 a blow, 1 a grapple, 2 a blow with a weapon, 3 a special; -1 nothing to reverse. By 2011's own signs, the ones its
// computer goes by: the blow's hit volumes are out (sub_827FBEF8), the grapple's acts 220, 234, 53 and their updates (sub_827FC298: HCTP's acts too), the
// special's last updates before it can be reversed (sub_828083D0).
int Opening(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t foe) {
  const auto saved = ctx;
  const auto asks = [&](auto* f, uint32_t a, uint32_t b) {
    ctx.r3.u64 = a, ctx.r4.u64 = b;
    f(ctx, base);
    const uint32_t v = ctx.r3.u32;
    ctx = saved;
    return v != 0;
  };
  if (Rd32(base + foe + 2224) == man) {
    if (asks(sub_828083D0, 0, man)) return 3;
    if (!Rd32(base + foe + 1780) && asks(sub_827FC298, 0, foe)) return 1;
  }
  const uint32_t act = Rd32(base + foe + 212) & 0x7FFF;
  if (act == 50 || act == 51 || act == 750 || Rd32(base + foe + 632) || !(Rd32(base + foe + 480) || Rd32(base + foe + 596))) return -1;
  return act >= 15020 && act <= 15190 ? 2 : 0;  // (armed: by the act, not by what he holds: 15250's special isn't)
}

// Does the computer press? [C 17.33: a number from 0 to 99 less D, below base + health + ability + D; every division cut to a whole number]
void ComRolls(PPCContext& ctx, uint8_t* base, Reverser& r, uint32_t does) {
  const uint32_t now = Rd32(base + kMatchFrames) + 1, foe = Rd32(base + r.man + 2224), hp = Rd32(base + r.man + kStats);
  if (!foe || foe == r.man || !hp || (r.rolled && now - r.rolled <= kRollAgain)) return;
  // (his control: a part of every man, the one sub_822131B8 gets. +2592 is a computer man's AI: other fields)
  ctx.r3.u64 = r.man;
  sub_82194570(ctx, base);
  const uint32_t control = ctx.r3.u32;
  if (control < 0x10000u || Rd32(base + control + 32) != r.man) {
    if (!r.asked++) UpdateLogNote(fmt::format("reversal: computer {}: his control isn't found ({:08X}), no rolls", Slot(base, r.man), control));
    return;
  }
  const int kind = Opening(ctx, base, r.man, foe);
  if (!(r.asked++ % 600)) UpdateLogNote(fmt::format("reversal: computer {} asked {} times, {} rolls", Slot(base, r.man), r.asked, r.rolls));
  if (kind < 0) return;
  ++r.rolls;
  r.rolled = now;
  const FState st = ReadState(base, r.man);
  // (1 held in a grapple, not every pair act: 2011's lock-up; 2 groggy, also in the ropes; 3 down; 0 all else, also staggering (284, 511 to 514))
  const uint32_t a = st.act;
  const int state = (a >= 21100 && a < 21300) || (a >= 8100 && a <= 8198)          ? 1
                    : GroggyAct(a) || a == 540 || a == 560 || a == 710 ? 2
                    : Lying(st.pose)                                              ? 3
                                                                                  : 0;
  const int level = std::min<int>(base[kDifficulty], 3);
  const auto left = [&](uint32_t part) { return Half(base, hp + 56 + 2 * part); };  // (0 head, 1 body, 2 arms, 3 legs; under 0 as it is)
  const int health = kind == 0 ? (left(2) + left(3)) / 20 : kind == 2 ? (left(2) + left(3)) / 10 : (left(1) + left(2)) / 20;
  const int half = Ability(base, r.man) >> 1;
  const int down = state == 3 && r.row && now - r.hit <= kRowEnds ? r.row * (level + 1) / 2 : 0;
  const int below = ComReverseLine(state, level)[kind] + health + half * half / 4 + down, number = RoomRand() % 100;
  const bool presses = number - down < below, free = Rd32(base + r.man + kAge) == kNone;
  // (his AI's step 8, as 2011's roll leaves it [C sub_828352D8]: he drops what he was about to do. Only without its button: that step forgets his last press as
  // it begins [C sub_82824058], so ours comes after it, in ReversalUpdate)
  if (presses && free) r.press = 1, r.control = control, Wr32(base + does, 8), Wr32(base + does + 4, 0), Wr32(base + does + 28, 10), Wr32(base + does + 32, 0);
  constexpr const char* kWhat[] = {"a blow", "a grapple", "an armed blow", "a special"};
  UpdateLogNote(fmt::format("reversal: computer {} rolls against {}: {} of {} (state {}, level {}, health {}, ability {}, down {}): {}", Slot(base, r.man), kWhat[kind],
                            number, below + down, state, level, health, half * half / 4, down, !presses ? "no" : free ? "presses" : "pressed already"));
}
}  // namespace

// Every update: did the act after a yes begin? One more reversal of his. (not the catch of a thrown weapon, 15476: it is none of HCTP's 26 acts)
void ReversalUpdate(uint8_t* base, uint32_t man) {
  Reverser* r = Of(base, man);
  if (!r) return;
  if (r->press) {  // (as sub_822131B8 leaves it when both of its buttons go down)
    r->press = 0;
    Wr32(base + man + kAge, 0), Wr32(base + man + 1356, 2);
    Wr32(base + r->control + 116, kForgotten);
  }
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  if (act != r->act && r->yes && Rd32(base + kMatchFrames) + 1 - r->yes <= 2) r->count += act != kCatch, r->yes = 0;
  r->act = act;
}

// He was hit, his health is taken off already: one less, but not under what his health says.
void ReversalHit(const uint8_t* base, uint32_t man) {
  Reverser* r = Of(base, man);
  if (r) {
    const uint32_t now = Rd32(base + kMatchFrames) + 1;
    r->row = r->hit && now - r->hit <= kRowEnds ? r->row + 1 : 1, r->hit = now;
  }
  const uint32_t hp = r ? Rd32(base + man + kStats) : 0;
  if (!hp) return;
  int now = 0, full = 0;
  for (uint32_t k = 0; k < 4; ++k) now += Half(base, hp + 56 + 2 * k), full += Half(base, hp + 64 + 2 * k);
  const int left = full > 0 ? std::max(now, 0) * 100 / full : 100;
  r->count = std::max(r->count - 1, left >= 80 ? 0 : left >= 66 ? 1 : left >= 41 ? 2 : 3);
}

uint32_t ReversalSum(const uint8_t* base) {
  Sum s;
  for (const Reverser& r : g_reverser) {
    const uint32_t who = Who(base, r.man);
    s.All(who, r.count, r.act, r.yes, r.rolled, r.row, r.hit, r.press, who < 8 ? Rd32(base + r.man + kAge) : kNone);
  }
  return s.v;
}
}  // namespace svr2011::hctp

// (cpu_difficulty.cpp, sub_8221DD88: does this man reverse?) Before it: our window's answer into his press's age, 0 (in time) or none; after it the age is put
// back. 0xFFFFFFFE: not ours, nothing was touched.
uint32_t svr2011::HctpReversalAsk(uint8_t* base, uint32_t man) {
  using namespace hctp;
  const Reverser* r = Of(base, man);
  if (!r) return 0xFFFFFFFEu;
  const uint32_t age = Rd32(base + man + kAge);
  Wr32(base + man + kAge, int32_t(age) >= 0 && int32_t(age) <= Window(base, *r) && !NoReversal(base, man) ? 0 : kNone);
  return age;
}

void svr2011::HctpReversalAsked(uint8_t* base, uint32_t man, uint32_t age, bool yes) {
  using namespace hctp;
  Reverser* r = age != 0xFFFFFFFEu ? Of(base, man) : nullptr;
  if (!r) return;
  Wr32(base + man + kAge, age);
  const int window = Window(base, *r);
  if (yes) r->yes = Rd32(base + kMatchFrames) + 1;
  if (yes || age != kNone)
    UpdateLogNote(fmt::format("reversal: fighter {}: {} (press {} updates old, window {}, count {}{})", Slot(base, man), yes ? "yes" : "no", int32_t(age), window,
                              r->count, NoReversal(base, man) ? ", rides or armed" : ""));
}

// sub_822131B8(man, his control): his press of the button. A new one is forgotten after HCTP's 30 updates; 2011's own time varies.
REX_EXTERN(__imp__sub_822131B8);
REX_HOOK_RAW(sub_822131B8) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32, control = ctx.r4.u32;
  const bool fresh = Of(base, man) && Rd32(base + man + kAge) == kNone;
  __imp__sub_822131B8(ctx, base);
  if (fresh && !Rd32(base + man + kAge)) Wr32(base + control + 116, kForgotten);
}

// sub_828162C8(his AI's part for reversals; +4 what he does next, +20 he and his target): the computer's own way to a reversal. In its place HCTP's roll.
// It does nothing else [C]: it writes its own fields, which nobody else reads, what he does next, his press's age and +1533; its one caller, sub_82811D58,
// takes no answer but looks whether he does step 8 now.
REX_EXTERN(__imp__sub_828162C8);
REX_HOOK_RAW(sub_828162C8) {
  using namespace svr2011::hctp;
  const uint32_t who = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 20) : 0, man = who ? Rd32(base + who) : 0;
  const uint32_t does = who ? Rd32(base + ctx.r3.u32 + 4) : 0;
  Reverser* r = does && man && ComReverseLine(0, 0) && ComputerMan(base, man) ? Of(base, man) : nullptr;
  if (!r) return __imp__sub_828162C8(ctx, base);
  const auto saved = ctx;
  ComRolls(ctx, base, *r, does);
  ctx = saved;
}
