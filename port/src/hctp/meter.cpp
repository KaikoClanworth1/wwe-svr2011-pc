// HCTP's special meter in its rooms [C AddSmackdown 0x1e5c60; re_play_rules.md 17.20]. Whole numbers, 0 to 99; at 100 it is one special more in
// stock and 0 again, and with a full stock nothing is added. Who hurts the other gets the damage dealt, all four parts together; the man who
// is hurt gets nothing, and nothing goes away with time. A taunt (acts 9000 to 9899) pays once: HCTP's by its length when it has played to its end, SYM's as it starts.
// 2011's meter (his stats block, man +2572: +144 the meter, -1 to 1; +148 what waits to be added; +180 how long a full one stays) is written
// from ours every update: full as long as he has a special in stock - that is what lets him and the computer man do a finisher -, else the
// part of the next one. 2011's own gains, losses and its signature at half a meter (man +2032) are left out: HCTP has one kind of special.
// The functions at the top are the room's numbers, HCTP's and SYM's [C re_sym_world.md 3.5 C, by sym-code].
// 2011's taunts have no mark at their end as HCTP's motions do: played out is when his clock came to the motion's last frame [seen: 91, 90 and 89
// frames ended at 178, 176 and 175]; one he is hit out of or breaks off himself pays nothing.
// In both games a special pays like any other move, and it hurts like one: 18 of the four parts together in the middle (HCTP 4 to 32, SYM 8 to 30), a
// grapple 12 (22 / 20 at most) [C re_play_rules.md 17.20 point 4, re_sym_world.md 3.5 C]. 2011's own records say about the same (5006: 14, 4574: 13,
// 4991: 13), but backstage it makes much more of them, in two steps: the mean of the parts a hit has goes to all four (lying.cpp, sub_821F3A88), and a
// finisher hurts 3 times, a signature 1.5 times as much (sub_821F22C0). So a finisher took 84 to 108, a grapple 24 to 72, and each special paid for the
// next one [seen: tm4_winez, m4_tour1]. These rooms leave both out: OwnDamage.
// With BACKSTAGE MATCHES: NORMAL MOVES AND PINS it is 2011's too (the user's option).
// (written 25 Dec, potential until it is played; only the match's own state: the same in both games online)
#include "hctp/hctp.h"
#include "hctp/match_sum.h"

#include <algorithm>
#include <cstdlib>

#include "backstage_normal.h"
#include "infinite_finishers.h"
#include "match_types.h"

REX_EXTERN(sub_8221CB68);  // (r3 a man's input: is RB held, the game's command 18)
REX_EXTERN(sub_82394608);  // (how many frames a motion has, -1 none: r3 the lists, r4 it, r5, r6 its x and y)

namespace svr2011::hctp {
namespace {
constexpr uint32_t kStats = 2572, kSignature = 2032;
constexpr uint32_t kSpendAgain = 240;  // (2011 asks for the price of one finisher at two places: once in this many updates)

struct Meter {
  uint32_t man = 0, spent = 0;
  int points = 0, stock = 0, earned = 0;  // (nothing at the start, in both games)
  uint32_t taunt = 0;
  float frame = 0;
  int frames = 0;  // (his taunt's motion: how many)
  uint32_t special = 0, since = 0;  // (the act he paid for a special in, until he is out of it; and when)
  uint32_t reversed = 0;            // (match frame + 1 his special was last reversed: that price is paid, 2011 takes none for it)
  uint32_t act = 0, act_since = 0;  // (his act, and the match frame it began: HCTP's +0xB4 counts from there)
};
Meter g_meter[8];
thread_local uint32_t t_may_steal = 0;  // (the man whose choice of a special runs, if he may do the other man's)
const AtMatchStart g_fresh_meter([] { Fresh(g_meter); });

// -- the room's numbers ---------------------------------------------------------------------------------------------------------------------
// what a hit of n damage is worth; what it takes to fill the meter after so many specials earned; the most he can have in stock.
// (the speed is an option in both, 4 to 7: a new save's)
bool Sym() { return Cur().game != nullptr; }
int Worth(int n) { return std::max(1, n * 100 / 240 * (Sym() ? 4 : 5) / 2); }  // (a Slobber Knocker ANYWHERE: 5 / 2 whatever the option [C 12.1c], the same)
int ToFill(int earned) {
  constexpr int k[] = {100, 95, 90, 85, 80}, s[] = {100, 80, 60, 40, 40};
  return (Sym() ? s : k)[std::clamp(earned, 0, 4)];
}
// (a Slobber Knocker ANYWHERE, both games': the player 5, the men who come in 2 [C HCTP SetupAnySlobber 0x230014, SYM 0x2cf9ac and 0x13e544])
int Most(const uint8_t* base, uint32_t man) {
  if (AnywhereMatch()) return man == Rd32(base + kChars) ? 5 : 2;
  return Sym() ? 2 : 5;
}
// a taunt, as damage of so much: HCTP's by its ticks (60 a second)
int Taunt(int ticks) { return Sym() ? 6 : ticks / 16; }
// -------------------------------------------------------------------------------------------------------------------------------------------

int Half(const uint8_t* base, uint32_t a) { return int16_t(uint16_t(base[a]) << 8 | base[a + 1]); }

Meter* MeterOf(uint8_t* base, uint32_t man) {
  const int i = Slot(base, man);
  if (i < 0) return nullptr;
  if (g_meter[i].man != man) {
    g_meter[i] = {man};
    // (test aid SVR2011_TEST_MOMENTUM: the ring's sliders do nothing here, so he starts with a full stock)
    static const bool aid = std::getenv("SVR2011_TEST_MOMENTUM") != nullptr;
    if (aid) g_meter[i].stock = Most(base, man);
  }
  return &g_meter[i];
}

void Write(uint8_t* base, uint32_t man, const Meter& m) {
  const uint32_t stats = Rd32(base + man + kStats);
  if (stats < 0x10000u || stats >= 0xF0000000u) return;
  WrF(base + stats + 144, m.stock > 0 ? 1.0f : float(m.points) / 100.0f);
  WrF(base + stats + 148, 0.0f);
  Wr32(base + stats + 180, m.stock > 0 ? 600u : 0xFFFFFFFFu);  // (it runs down to the end of a full meter: put back every update)
  Wr32(base + man + kSignature, 0);
}
}  // namespace

bool OwnMeter(const uint8_t* base) {
  return RoomNumbers() && !svr2011::BackstageNormalActive(base);
}

// Test aid SVR2011_TEST_HCTP_DAMAGE=0: 2011's damage in the rooms, as in m4 (to compare a match's length).
bool OwnDamage(const uint8_t* base) {
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_HCTP_DAMAGE"); return v && *v == '0'; }();
  return !off && OwnMeter(base);
}

void MeterGive(uint8_t* base, uint32_t man, int n, const char* why) {
  Meter* m = OwnMeter(base) && n > 0 ? MeterOf(base, man) : nullptr;
  if (!m || m->stock >= Most(base, man)) return;
  const int add = Worth(n) * 100 / ToFill(m->earned), had = m->points;
  m->points += add;
  if (m->points >= 100) {
    m->points = 0, ++m->stock;
    m->earned = std::min(m->earned + 1, 4);
  }
  UpdateLogNote(fmt::format("meter: fighter {}: {} for {} ({}): {} -> {}, {} in stock", Slot(base, man), add, n, why, had, m->points, m->stock));
}

namespace {
// Once an update: is he out of his special? (its later parts have other acts, the other man still in his hands; and a second's grace, for one he
// pays for before its own act begins, a run or a dive)
void WatchSpecial(const uint8_t* base, uint32_t man, Meter& m) {
  if (m.special && (Rd32(base + man + 212) & 0x7FFF) != m.special && !Rd32(base + man + 96) && Rd32(base + kMatchFrames) - m.since > 60) m.special = 0;
}

// Once an update: his taunt, and its pay.
void WatchTaunt(PPCContext& ctx, uint8_t* base, uint32_t man, Meter& m) {
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  const float frame = RdF(base + man + 24);
  const uint32_t was = m.taunt;
  const int ticks = int(m.frame);
  m.taunt = act >= 9000 && act < 9900 ? act : 0;
  if (was && was == m.taunt && frame >= m.frame) return void(m.frame = frame);  // (it goes on)
  const bool out = was && m.frames > 0 && ticks >= int(LastTick(m.frames)) - 4;
  m.frame = frame, m.frames = 0;
  if (m.taunt) {
    const auto saved = ctx;
    ctx.r3.u64 = Rd32(base + 0x82E3CC40), ctx.r4.u64 = act, ctx.r5.u64 = Rd32(base + man + 216), ctx.r6.u64 = Rd32(base + man + 220);
    sub_82394608(ctx, base);
    m.frames = ctx.r3.s32;
    ctx = saved;
  }
  if (Sym() ? m.taunt != 0 : out) MeterGive(base, man, Taunt(ticks), "his taunt");
}
}  // namespace

// (a Slobber Knocker ANYWHERE takes the player's along from room to room, each a match of its own: slobber_anywhere.cpp)
MeterKept MeterTake(uint8_t* base, uint32_t man) {
  const Meter* m = MeterOf(base, man);
  return m ? MeterKept{m->points, m->stock, m->earned} : MeterKept{};
}
void MeterPut(uint8_t* base, uint32_t man, const MeterKept& k) {
  if (Meter* m = MeterOf(base, man)) m->points = k.points, m->stock = k.stock, m->earned = k.earned;
}

int SpecialsInStock(const uint8_t* base, uint32_t man, uint32_t* spent) {
  if (!man || !OwnMeter(base)) return -1;
  int i = 0;
  while (i < 8 && Rd32(base + kChars + 4 * uint32_t(i)) != man) ++i;
  if (i == 8) return -1;
  const Meter& m = g_meter[i];
  const bool his = m.man == man;
  if (spent) *spent = his ? m.spent : 0;
  return his ? m.stock : 0;
}

bool SpecialNow(uint8_t* base, uint32_t man) {
  const int i = man && OwnMeter(base) ? Slot(base, man) : -1;
  return i >= 0 && g_meter[i].man == man && g_meter[i].special;
}

// (match_sums.cpp: two in stock and three look the same in 2011's own fields)
uint32_t MeterSum(const uint8_t* base) {
  Sum s;
  for (const Meter& m : g_meter) s.All(Who(base, m.man), m.points, m.stock, m.earned, m.spent, m.taunt, m.frame, m.frames, m.special, m.since, m.reversed, m.act, m.act_since);
  return s.v;
}

HitParts PartsLeft(const uint8_t* base, uint32_t hp) {
  HitParts p;
  for (uint32_t k = 0; k < 4; ++k) p.left[k] = Half(base, hp + 56 + 2 * k);
  return p;
}

// The damage of a hit in HCTP's 120 a part, of the parts it took from (parts: 1 head, 2 body, 12 arms, 48 legs; a strike one, a pair act 255).
// Both games stop a part at -100; there the attack's own number counts, for HCTP adds up before that.
int DamageDealt(const uint8_t* base, uint32_t hp, uint32_t atk, uint32_t parts, const HitParts& before) {
  constexpr uint32_t kPart[4] = {1, 2, 12, 48};
  const HitParts now = PartsLeft(base, hp);
  const uint32_t record = Rd32(base + atk + 4);
  int sum = 0;
  for (int k = 0; k < 4; ++k) {
    if (!(parts & kPart[k])) continue;
    const int lost = std::max(0, before.left[k] - now.left[k]);  // (plain, also with less than 120 a part: TIME LIMIT)
    sum += now.left[k] <= -100 ? std::max(lost, int(record >> (27 - 5 * k) & 31)) : lost;
  }
  return sum;
}
}  // namespace svr2011::hctp

// (cpu_difficulty.cpp, sub_821F5370) 2011 adds to the meter of the man with these stats: not in these rooms.
bool svr2011::HctpMeterHeld(const uint8_t* base) { return hctp::OwnMeter(base); }

// sub_821F5450(stats): the step of the meter's update that makes and takes 2011's signature. In its place: ours into 2011's fields.
REX_EXTERN(__imp__sub_821F5450);
REX_HOOK_RAW(sub_821F5450) {
  using namespace svr2011::hctp;
  const uint32_t stats = ctx.r3.u32, man = stats && OwnMeter(base) ? Rd32(base + stats + 32) : 0;
  Meter* m = man ? MeterOf(base, man) : nullptr;
  if (!m) return __imp__sub_821F5450(ctx, base);
  if (const uint32_t act = Rd32(base + man + 212) & 0x7FFF; act != m->act) m->act = act, m->act_since = Rd32(base + kMatchFrames);
  ReversalUpdate(base, man);
  WatchSpecial(base, man, *m);
  WatchTaunt(ctx, base, man, *m);
  Write(base, man, *m);
}

// sub_821F22C0(the attacker, a number): how much more a special hurts, 3 or 1.5, and whether it does. Asked by the damage (sub_821F32C8) only here: the
// other two put it on 2011's own kick-out and momentum.
REX_EXTERN(__imp__sub_821F22C0);
REX_HOOK_RAW(sub_821F22C0) {
  if (uint32_t(ctx.lr) != 0x821F3670u || !svr2011::hctp::OwnDamage(base)) return __imp__sub_821F22C0(ctx, base);
  ctx.r3.u64 = 0;  // (no: the ordinary rating; the number is 1 already)
}

// sub_821B35A0(man): is he in one of the acts 3500 to 3849? From the damage: then the hit counts by how far he dives down, up to 3 times (+1476,
// sub_82299EC0). HCTP and SYM: a man's height plays no part [C re_play_rules.md 17.20, re_sym_world.md 3.5 C].
REX_EXTERN(__imp__sub_821B35A0);
REX_HOOK_RAW(sub_821B35A0) {
  if (uint32_t(ctx.lr) == 0x821F376Cu && svr2011::hctp::OwnDamage(base)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_821B35A0(ctx, base);
}

// sub_822D02F8(man): he pays for a finisher. One of the stock; the meter toward the next one stays as it is.
REX_EXTERN(__imp__sub_822D02F8);
REX_HOOK_RAW(sub_822D02F8) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32;
  Meter* m = man && OwnMeter(base) ? MeterOf(base, man) : nullptr;
  if (!m) return __imp__sub_822D02F8(ctx, base);
  ctx.r3.u64 = 1;
  const uint32_t now = Rd32(base + kMatchFrames);
  if (m->reversed == now + 1) return;  // (reversed in this update: paid below, and he does no special)
  m->special = Rd32(base + man + 212) & 0x7FFF, m->since = now;
  if (m->stock <= 0 || svr2011::InfiniteFinishersOn() || (m->spent && now - m->spent < kSpendAgain)) return;
  --m->stock, m->spent = now;
  Write(base, man, *m);
  UpdateLogNote(fmt::format("meter: fighter {} does a special in act {}: {} left in stock, meter {}", Slot(base, man), Rd32(base + man + 212) & 0x7FFF,
                            m->stock, m->points));
}

// sub_82213AE8(man, his special's act, the reversal's act, which): is his special reversed by the man at +2224? 1: yes, and the reversal runs. In
// HCTP it costs him one of his stock as if it had worked, and the other nothing, who needs none [C re_play_rules.md 17.31]. In SYM a
// reversal costs both men one special of their stock, and who has none can't reverse one: it goes through [C Chk_SmackDownKAeshi 0x221b10,
// Chk_SmackDown 0x221cf0, Draw 0x152ff4: read by sym-code]. Neither has done a special then: no mark, and `spent` stays (SYM's computer waits by it).
// 2011 takes nothing for a reversed special but in one case: the opponent's weapon snatched for it (809, sub_822010A8 and sub_82201278) answers "done", and
// sub_822DA8B8 lets the man pay in the same update; `reversed` keeps that second price away. INFINITE FINISHERS costs nothing, and asks for nothing.
// ("no" is 2011's own: the two fields of the other man as it leaves them.) The window: reversal.cpp in HCTP's rooms.
REX_EXTERN(__imp__sub_82213AE8);
REX_HOOK_RAW(sub_82213AE8) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32, foe = man && OwnMeter(base) ? Rd32(base + man + 2224) : 0;
  Meter *his = foe ? MeterOf(base, man) : nullptr, *foes = foe ? MeterOf(base, foe) : nullptr;
  if (!his || !foes) return __imp__sub_82213AE8(ctx, base);
  const bool free = svr2011::InfiniteFinishersOn();
  if (Sym() && !free && foes->stock <= 0) {
    Wr32(base + foe + 1348, 0);
    Wr32(base + foe + 1356, 0xFFFFFFFFu);
    ctx.r3.u64 = 0;
    return;
  }
  const uint32_t age = Rd32(base + foe + 1348), way = Rd32(base + foe + 1356);
  __imp__sub_82213AE8(ctx, base);
  if (!ctx.r3.u32) {
    if (!Sym()) Wr32(base + foe + 1348, age), Wr32(base + foe + 1356, way);  // (HCTP: a no leaves his press as it is; reversal.cpp)
    return;
  }
  his->reversed = Rd32(base + kMatchFrames) + 1;
  if (free) return;
  if (Sym()) --foes->stock;
  his->stock = std::max(his->stock - 1, 0);
  Write(base, foe, *foes);
  Write(base, man, *his);
  UpdateLogNote(fmt::format("meter: fighter {} reverses fighter {}'s special: {} and {} left in stock", Slot(base, foe), Slot(base, man), foes->stock,
                            his->stock));
}

// The other man's special, stolen: in HCTP a man with two in stock who holds the grapple's second button has the other man's two moves in the place of
// his own, in the first 30 updates of the act he is in himself; it costs two, reversed or not, and the computer man never does it [C re_play_rules.md
// 17.31]. 2011: only with the ability (sub_828BE038, +1624 of his record), RB held (command 18), one, no time, and his own if none of them fits.
// HCTP's rooms with the normal moves off; SYM's keep 2011's.
REX_EXTERN(__imp__sub_828BE038);
REX_HOOK_RAW(sub_828BE038) {
  using namespace svr2011::hctp;
  constexpr uint32_t kStealIn = 30;
  const uint32_t man = ctx.r3.u32;
  if (uint32_t(ctx.lr) != 0x822DE134u || !man || !OwnMeter(base) || Sym()) return __imp__sub_828BE038(ctx, base);  // (from the choice of the special, sub_822DDF78)
  const Meter* m = ComputerMan(base, man) ? nullptr : MeterOf(base, man);
  ctx.r3.u64 = m && (m->stock >= 2 || svr2011::InfiniteFinishersOn()) && m->act == (Rd32(base + man + 212) & 0x7FFF) &&
               Rd32(base + kMatchFrames) - m->act_since < kStealIn;
  t_may_steal = ctx.r3.u32 ? man : 0;
}

// The choice (sub_822DDF78) goes through up to four moves, his own (+40: 0, 1) and the other man's (2, 3), and asks these three first, in this order. 1 from
// the first two: go on; 1 from the third: the next move. So his own are passed over while he steals.
static bool OwnLeftOut(PPCContext& ctx, uint8_t* base) {
  using namespace svr2011::hctp;
  const uint32_t choice = ctx.r3.u32, man = Rd32(base + choice);
  if (!man || t_may_steal != man || !OwnMeter(base) || Sym() || Rd32(base + choice + 40) >= 2) return false;
  const auto saved = ctx;
  ctx.r3.u64 = Rd32(base + choice + 8);
  sub_8221CB68(ctx, base);
  const bool held = ctx.r3.u32 != 0;
  ctx = saved;
  if (held) ctx.r3.u64 = 1;
  return held;
}
REX_EXTERN(__imp__sub_822DAAB0);
REX_HOOK_RAW(sub_822DAAB0) {
  if (!OwnLeftOut(ctx, base)) __imp__sub_822DAAB0(ctx, base);
}
REX_EXTERN(__imp__sub_822DAC18);
REX_HOOK_RAW(sub_822DAC18) {
  if (!OwnLeftOut(ctx, base)) __imp__sub_822DAC18(ctx, base);
}
REX_EXTERN(__imp__sub_822DA4D8);
REX_HOOK_RAW(sub_822DA4D8) {
  if (!OwnLeftOut(ctx, base)) __imp__sub_822DA4D8(ctx, base);
}

// sub_822DA8B8(the choice: +0 the man, +20 not 0 a move of the other man's, +40 which of the four, 2 and 3 the stolen): the special starts, or its
// reversal, and he pays one for it (above). A stolen one: the second.
REX_EXTERN(__imp__sub_822DA8B8);
REX_HOOK_RAW(sub_822DA8B8) {
  using namespace svr2011::hctp;
  const uint32_t choice = ctx.r3.u32, man = Rd32(base + choice);
  const bool stolen = OwnMeter(base) && !Sym() && Rd32(base + choice + 20) && Rd32(base + choice + 40) >= 2;
  __imp__sub_822DA8B8(ctx, base);
  Meter* m = stolen && !svr2011::InfiniteFinishersOn() ? MeterOf(base, man) : nullptr;
  if (!m || m->stock <= 0) return;
  --m->stock;
  Write(base, man, *m);
  UpdateLogNote(fmt::format("meter: fighter {}: the other man's special, one more for it: {} left in stock", Slot(base, man), m->stock));
}

// HCTP has no stamina [C re_play_rules.md 17.29]: nothing runs out from running, striking or grappling, and no weapon leaves a man's hands for
// it. 2011's (sub_821F2C08: r3 his stats, f1 what is added or taken; +184 what is left, 1 to 0) counts only with the match's option, +188 of
// his stats: off for this one call it stays full, as in a match without the option; the sweat, in the same function, goes on. SYM's rooms and the
// rooms with the normal moves on keep 2011's.
REX_EXTERN(__imp__sub_821F2C08);
REX_HOOK_RAW(sub_821F2C08) {
  using namespace svr2011::hctp;
  const uint32_t stats = ctx.r3.u32;
  const bool blow = WeaponNumbers() && stats && ctx.lr >= 0x821F55A8 && ctx.lr < 0x821F56F0;  // (what a blow costs, by the weight of the weapon in his hand)
  const float had = blow ? RdF(base + stats + 184) : 0.0f, asks = float(ctx.f1.f64);
  if (!stats || !OwnMeter(base) || svr2011::hctp::Cur().game) {
    __imp__sub_821F2C08(ctx, base);
  } else {
    const uint32_t option = Rd32(base + stats + 188);
    Wr32(base + stats + 188, 0);
    __imp__sub_821F2C08(ctx, base);
    Wr32(base + stats + 188, option);
  }
  if (!blow) return;
  const uint32_t man = Rd32(base + stats + 32), slot = man ? Rd32(base + man + 1828) : 72, weapon = slot < 72 ? Rd32(base + 0x82DE0220u + 4 * slot) : 0;
  if (weapon)
    REXLOG_INFO("weapon numbers: frame {}: fighter {}'s blow with weapon {} asks {:.4f} stamina: {:.4f} -> {:.4f}{}", Rd32(base + kMatchFrames), Slot(base, man),
                Rd32(base + weapon + 80), asks, had, RdF(base + stats + 184), Rd32(base + stats + 188) ? "" : " (the match's stamina option is off)");
}
