// How long a hurt man lies, in an HCTP room, as in HCTP [C AddHp__7CCharHp 0x1f4c90, ActionLink__7CCharHp 0x1f55b0; re_play_rules.md 17.15].
// 2011 keeps the time in the same counter (+1760; HCTP +0x280), adds to it in the same place (sub_821F5938 asks sub_821F3DE0 how much) and
// takes 1 off an update as HCTP does; what a hit adds and what a press takes off are its own. Here both are HCTP's.
// (written 24 Dec, potential until it is played)
#include "hctp/hctp.h"
#include "weapon_mods.h"

#include <algorithm>

#include "backstage_normal.h"

namespace svr2011::hctp {
namespace {
constexpr uint32_t kLeft = 1760, kPort = 1152, kSide = 1800, kGone = 446, kClock = 0x82EDDBE8 + 32;  // (kClock: updates a second)
constexpr uint32_t kDifficulty = 0x82E3DE00 + 10342;  // (0 EASY .. 3 LEGEND)
constexpr float kMost = 800.0f, kPress = 30.0f;

LastHit g_last[8];
const AtMatchStart g_fresh_hits([] { Fresh(g_last); });

// The big down, ToDaiDown 0x1d31a0 [C re_play_rules.md 17.19]: as he comes to lie (act 0 or 1) with 121 or more to lie and a part of his
// health empty, 1 in 2. A computer man always covers him then. (Not here: that none
// comes while a special done on him as he lay still plays.)
struct Down {
  uint32_t man = 0;
  bool lies = false, big = false, rises = false, flat = false;  // (flat: his way of lying in it has been started)
};
Down g_down[8];
const AtMatchStart g_fresh_downs([] { Fresh(g_down); });

// (the last signature or finisher a man was in, whose, and when: acts 3500-3849, the game's own test sub_821B35A0 [C], or the one the other man has
// paid for: many have other numbers, 4574 and 5006 [seen: tm4_winez, m4_tour1])
struct Special {
  uint32_t by = 0, frame = 0;
};
Special g_special[8];
const AtMatchStart g_fresh_specials([] { Fresh(g_special); });

void InSpecial(uint8_t* base, uint32_t man) {
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF, by = Rd32(base + man + 96);
  if (!by || ((act < 3500 || act > 3849) && !SpecialNow(base, by))) return;
  if (const int i = Slot(base, man); i >= 0) g_special[i] = {by, Rd32(base + kMatchFrames)};
}

void ComesToLie(uint8_t* base, uint32_t man, uint32_t hp, float left) {
  const int i = Slot(base, man);
  if (i < 0) return;
  Down& d = g_down[i];
  if (d.man != man) d = {man};
  const bool lies = (Rd32(base + man + 212) & 0x7FFF) < 2 && !Rd32(base + man + 96);
  if (lies == d.lies) return;
  d.lies = lies, d.flat = false;
  // (... after a hit with a finishing value of 2 or more, and not one who is beaten already [17.22 C]. It raises that value by 10 a part
  // that is empty: a cover then is marked about every second time with one, always with two)
  const LastHit hit = LastHitOn(base, man);
  const bool can = lies && left >= 121.0f && EmptyParts(base, hp) > 0 && hit.power >= 2 && !base[man + kGone];
  d.big = can && (RoomRand() & 1);
  if (can && !d.big) UpdateLogNote(fmt::format("lying: fighter {} could go into the big down (1 in 2) and doesn't", i));
  if (d.big) g_last[i].power += 10 * EmptyParts(base, hp);
  if (d.big) UpdateLogNote(fmt::format("lying: fighter {} in the big down, {:.0f} left, {} parts empty", i, left, EmptyParts(base, hp)));
}

// The finishing value of a hit is gone as he starts to get up by act 20 or 21 (0x1da4d4); no roll-up and no pull-up does that [17.24 C].
void Rises(uint8_t* base, uint32_t man) {
  const int i = Slot(base, man);
  if (i < 0 || g_down[i].man != man) return;
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  const bool rises = act == 20 || act == 21;
  if (rises && !g_down[i].rises) g_last[i].power = 0;
  g_down[i].rises = rises;
}

// The finishing value of a blow with a weapon: made as the act starts (CCharExSetAtk 0x1d7a00), the act's own value and 10 for one of the
// weapon acts (DQWeaponAct 0x1d37d0), 31 at most [17.24 C]. 2011's sub_821FC330 is the same step - it adds a special's 10 and marks the
// special's lying time by itself [C asm] -, but it has no weapon part and nothing in these acts' records [L a chair blow gave 0].
int WeaponPower(uint32_t act, int power, bool special) {
  const bool swing = act >= 15110 && act <= 15159, held = act >= 15250 && act <= 15252;
  const bool specials = act == 15261 || act == 15271 || act == 15281;
  const bool other = act == 15260 || act == 15270 || act == 15280 || act == 15290 || act == 15291 || (act >= 15550 && act <= 15554) ||
                     (act >= 15560 && act <= 15564);
  if (!swing && !held && !specials && !other) return power;
  const int own = act == 15121 ? 14 : specials ? 30 : swing || held ? 6 : power - (special ? 10 : 0);
  return std::min(std::max(own, 0) + 10 + (special ? 10 : 0), 31);
}

// SYM's: the act's own value only. Its 10 more for a weapon (and three times the damage) ask rule byte 0x1D first (CCharExSetAtk 0x17f1ec), and
// that is 0, fixed, in all its backstage rules (RuleDat, 16 to 22, 40, 60). A special's 10 has no cap. 15121, 15131, 15141 have no record: the
// swing's before them stays (tools/sym/re/re_sym_world.md 3.5 D).
int SymWeaponPower(uint32_t act, int power, bool special) {
  int own = 0;
  if (act == 15261 || act == 15271 || act == 15281)
    own = 30;
  else if (act == 15555 || act == 15565)
    own = 3;
  else if ((act >= 15110 && act <= 15160) || (act >= 15250 && act <= 15252) || (act >= 15550 && act <= 15554) || (act >= 15560 && act <= 15564) ||
           act == 15730)
    own = 6;
  else
    return power;
  return own + (special ? 10 : 0);
}
}  // namespace

bool ComputerMan(const uint8_t* base, uint32_t f) {
  if (!svr2011::P2POnlineMode()) return Rd32(base + f + kPort) >= 4;
  const uint32_t control = Rd32(base + f + 2592);  // (+64: his AI, the same in every game of the match - cpu_smart.cpp)
  return control >= 0x10000u && Rd32(base + control + 64) != 0;
}

}  // namespace svr2011::hctp
REX_EXTERN(sub_82396E80);
namespace svr2011::hctp {
// How he lies in it: flat, arms and legs spread, nearly still - HCTP's acts 0 and 1, motion block 1 [C 17.22]. In the rooms' own bank under the same
// acts (2011 asks for 0 and 1 to know who lies) with x 65, as 2011 has an x 1 of its own. A set without them: the plain way, as before.
void BigDownMotion(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kFlat = 65;
  if (Cur().game || !RoomNumbers()) return;
  for (uint32_t i = 0; i < 8; ++i) {
    Down& d = g_down[i];
    const uint32_t man = Rd32(base + kChars + 4 * i);
    if (!man || d.man != man || !d.lies || !d.big || d.flat || Rd32(base + man + 96)) continue;
    const uint32_t act = Rd32(base + man + 212);
    if ((act & 0x7FFF) > 1) continue;
    d.flat = true;
    if (!HasKey(ctx, base, act & 0x7FFF, kFlat, 0)) continue;
    const float yaw = RdF(base + man + 276);
    PlaceRoot(base, man, RdF(base + man + 288), RdF(base + man + 292), RdF(base + man + 296));  // (as act.cpp RawJumpAct: started where he is)
    const auto saved = ctx;
    ctx.r3.u64 = man, ctx.r4.u64 = act, ctx.r5.u64 = kFlat, ctx.r6.u64 = 0, ctx.f1.f64 = 0.0;
    sub_82396E80(ctx, base);
    ctx = saved;
    WrF(base + man + 276, yaw);
    UpdateLogNote(fmt::format("lying: fighter {} lies flat, act {} x {}", i, act & 0x7FFF, kFlat));
  }
}

int EmptyParts(const uint8_t* base, uint32_t hp) {
  int n = 0;
  for (uint32_t k = 0; k < 4; ++k) n += int16_t(uint16_t(base[hp + 56 + 2 * k]) << 8 | base[hp + 57 + 2 * k]) <= 0;
  return n;
}

namespace {
// What a hit adds. kind: 2 a whole hit (counts as 1), else a factor as it is.
int Adds(const uint8_t* base, uint32_t hp, uint32_t atk, int kind) {
  const uint32_t man = Rd32(base + hp + 32);
  const bool hard = base[atk + 23] & 0x20;
  if (kind == 2 && !(Rd32(base + atk + 4) >> 6 & 0x3F)) return 0;  // (an attack with no lying time of its own)
  const int times = kind == 2 ? 1 : kind;
  const int luck = RoomRand() & 0xFF;
  int d = times * (hard || luck >= 0xCC ? 100 : luck >= 0x4C ? 55 : 45);
  // the sides there are, and whether a man of his is left over once up to three rounds have taken one off each
  int side[7] = {}, sides = 0;
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i); f && !base[f + kGone])
      if (const uint32_t s = Rd32(base + f + kSide); s < 7) ++side[s];
  for (const int s : side) sides += s != 0;
  for (int round = 0; round < 3; ++round) {
    bool out = false;
    for (int& s : side)
      if (s && !--s) out = true;
    if (out) break;
  }
  const uint32_t own = Rd32(base + man + kSide);
  const int empty = EmptyParts(base, hp);
  if (own < 7 && side[own]) d = (d * 7 >> 2) + 80 * empty;
  else if (sides >= 3) d = (d * 6 >> 2) + 70 * empty;
  else d += 30 * empty;
  if (ComputerMan(base, man)) d = d * 7 >> 2;
  return 2 * d * times;
}

}  // namespace

// ChkFinish 0x1f4760: by luck, as many in 100 as his weakest part's health m is short of the attack's power (its low six bits, twice
// that once it was doubled) x times.
bool Finishes(const uint8_t* base, uint32_t hp, int power, int times) {
  if (AnywhereMatch()) {
    times += AnywhereOwn() ? 1 : 2;  // (HCTP 0x1f4784 [C 12.1c]; SYM two more in its rule 60 [sym-weapons, re_sym_world.md])
    // (and the blow counts half more on everybody but the player: AddHp puts it on the blow's strength, CCharHp +0x30, which only the chances
    // read [C HCTP 0x1f542c-0x1f5478, SYM 0x231004]. His health: at sub_821F5938)
    if (Rd32(base + hp + 32) != Rd32(base + kChars)) power = power * 3 / 2;
  }
  int m = 0x7FFF;
  for (uint32_t k = 0; k < 4; ++k) m = std::min(m, int(int16_t(uint16_t(base[hp + 56 + 2 * k]) << 8 | base[hp + 57 + 2 * k])));
  m = std::max(m, 0);
  const int reach = power * times;
  return m < reach && (RoomRand() & 0xFF) * 100 < (reach - m) * 256;
}

// SYM's ChkRank 0x2306f0 (HCTP's always says yes): three classes by overall rating. A man of a higher class than the other is only beaten
// after as many special moves as he stands classes above him. 2011 counts those itself, as SYM does (+1396, sub_821F57E0; SYM +0x2c4).
// OURS, the classes: SYM has 80 and 70 on its own scale, which runs lower (its best 90, 12 of 70 people at 80 or more; 2011's best 98, 54
// of 84). 92 and 84 part 2011's roster as SYM's is. The rating is 2011's own (sub_828B7950, from the seven at the start of his record), as
// it is kept with the match's people (sub_828B5BC0: +1724 of 1952 each), the number a player sees. Not from the seven in a match: as the
// people are made (sub_828B5E28, every match), each is divided by 5 and held to 0-19, so by them everybody was class 0 [33 of 33 lines on
// exe_m4, EDGE and KANE]. 2011's own readers count that way too: +296 against 19 and 18 (sub_822F3840), +299 against 15 (sub_822E35E8).
bool RankAllows(const uint8_t* base, uint32_t by, uint32_t man) {
  if (!Cur().game || !by || !man) return true;
  const auto overall = [base](uint32_t f) {
    const uint32_t people = Rd32(base + 0x82EDEA88), first = people >= 0x10000u && people < 0xF0000000u ? Rd32(base + people) : 0;
    const uint32_t slot = Rd32(base + f + 1156);
    return first >= 0x10000u && first < 0xF0000000u && slot < 8 ? int(Rd32(base + first + 1952 * slot + 1724)) : 0;
  };
  const auto fighting = [base](uint32_t f) {  // (the seven he fights with: for the log)
    const uint32_t about = Rd32(base + f + 2588);
    int sum = 0;
    if (about >= 0x10000u && about < 0xF0000000u)
      for (uint32_t k = 36; k < 43; ++k) sum += base[about + k];
    return sum;
  };
  const auto rank = [](int rating) { return rating >= 92 ? 2 : rating >= 84 ? 1 : 0; };
  const int his = rank(overall(man)), other = rank(overall(by)), specials = int(Rd32(base + man + 1396));
  const bool yes = his - other <= specials;
  if (UpdateLogOn())
    UpdateLogNote(fmt::format("rank: class {} against a man of class {} with {} special moves taken: {} (overall {} against {}, the seven in the match, 0-19 each, sum {} and {})",
                              other, his, specials, yes ? "yes" : "no", overall(by), overall(man), fighting(by), fighting(man)));
  return yes;
}

// A computer man presses as HCTP's does (CComPadAction::Recovery 0x271230): stick directions by chance in the first updates of each 50 of
// the match's, a new one nearly 4 times in 5; how many by the difficulty.
bool ComputerPresses(const uint8_t* base, uint32_t frame, bool hold) {
  // (SYM, CComAction::Recovery 0x2396f0: every update one of the four ways or none, 1 in 5 each, and a button every other update; how
  // often that action is the one that runs is not read)
  if (Cur().game) return (frame & 1) || (RoomRand() & 0xFF) < 205;
  constexpr uint32_t kBurst[2][4] = {{10, 20, 25, 30}, {10, 20, 30, 40}};
  return frame % 50 < kBurst[hold][std::min<uint32_t>(base[kDifficulty], 3)] && (RoomRand() & 0xFF) < 200;
}

// SYM counts what is held (+0x1c8, GetPad), not a new press. 2011's controller (+2584): +52 the buttons now, +56 the stick's way, -1 none.
bool HoldsPad(const uint8_t* base, uint32_t man) {
  const uint32_t pad = Rd32(base + man + 2584);
  return pad && ((Rd32(base + pad + 52) & (kButtonA | kButtonB | kButtonX | kButtonY)) || Rd32(base + pad + 56) != 0xFFFFFFFFu);
}

LastHit LastHitOn(uint8_t* base, uint32_t man) {
  const int i = Slot(base, man);
  return i >= 0 && g_last[i].frame <= Rd32(base + kMatchFrames) ? g_last[i] : LastHit{};
}

namespace {
uint32_t ByPerson(const uint8_t* base, uint32_t person) {
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i); f && Rd32(base + f + 1156) == person) return f;
  return 0;
}
}  // namespace
LooseWeapon& LooseHit() {
  static thread_local LooseWeapon loose;
  return loose;
}
bool WeaponNumbers() {
  static const bool on = [] { const char* v = std::getenv("SVR2011_TEST_WEAPON_NUMBERS"); return v && *v == '1'; }();
  return on;
}
}  // namespace svr2011::hctp

bool svr2011::HctpAfterSpecial(uint8_t* base, uint32_t man, uint32_t by) {
  const int i = hctp::RoomNumbers() && man && by ? hctp::Slot(base, man) : -1;
  if (i < 0 || hctp::g_special[i].by != by) return false;
  const uint32_t frame = hctp::Rd32(base + hctp::kMatchFrames);
  return frame >= hctp::g_special[i].frame && frame - hctp::g_special[i].frame < 250;
}

bool svr2011::HctpBigDown(const uint8_t* base, uint32_t man) {
  if (!hctp::RoomNumbers() || !man) return false;
  for (uint32_t i = 0; i < 8; ++i)
    if (hctp::g_down[i].man == man && hctp::Rd32(base + hctp::kChars + 4 * i) == man) return hctp::g_down[i].lies && hctp::g_down[i].big;
  return false;
}

bool svr2011::GameDownChoice(uint8_t* base, uint32_t f, uint32_t foe, DownChoice* c) {
  using namespace hctp;
  return RoomNumbers() && Cur().game && Cur().game->down && Cur().game->down(base, f, foe, *c);
}

int svr2011::GameSpecialChoice(uint8_t* base, uint32_t f) {
  using namespace hctp;
  if (!f || !RoomNumbers() || !Cur().game || !Cur().game->special) return -1;
  if (SpecialsInStock(base, f, nullptr) < 0) return -1;  // (the option NORMAL MOVES AND PINS: 2011's meter, 2011's way)
  return Cur().game->special(base, f);
}

// sub_821F3DE0(his health, the attack, damage, kind) -> what the hit adds to his lying time.
REX_EXTERN(__imp__sub_821F3DE0);
REX_HOOK_RAW(sub_821F3DE0) {
  using namespace svr2011::hctp;
  const uint32_t hp = ctx.r3.u32, atk = ctx.r4.u32;
  const int kind = ctx.r6.s32;
  __imp__sub_821F3DE0(ctx, base);
  if (!RoomNumbers() || !hp || !atk) return;
  const uint32_t man = Rd32(base + hp + 32);
  if (!man) return;
  const float had = RdF(base + man + kLeft), was = float(ctx.f1.f64), adds = float(Adds(base, hp, atk, kind));
  ctx.f1.f64 = std::min(adds, kMost - had);
  static int told = 0;
  if (told++ < 200)
    UpdateLogNote(fmt::format("lying: fighter {}: had {:.0f}, a hit adds {:.0f} (2011: {:.0f}), {} parts empty", Slot(base, man), had, adds, was,
                              EmptyParts(base, hp)));
}

// sub_821F3A88(his health, the attack, ..; f1 the rating in percent): takes the hit off his four parts. Backstage 2011 gives all four the mean of the
// parts the hit has (it asks sub_828B3FD8, then sub_828B4C68, whether the match is such a one) [C; seen: 117 / 117 / 117 / 117]. HCTP and SYM: each part its own [C
// re_play_rules.md 11.7, re_sym_world.md 3.5 C], and an empty one decides covers, holds and the big down. So here, as 2011 itself does in the ring.
// The full health is 120 a part in all three games.
namespace {
thread_local bool t_by_part = false;
}
REX_EXTERN(__imp__sub_828B3FD8);
REX_HOOK_RAW(sub_828B3FD8) {
  if (t_by_part) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_828B3FD8(ctx, base);
}
REX_EXTERN(__imp__sub_828B4C68);
REX_HOOK_RAW(sub_828B4C68) {
  if (t_by_part) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_828B4C68(ctx, base);
}
REX_EXTERN(__imp__sub_821F3A88);
REX_HOOK_RAW(sub_821F3A88) {
  // (everywhere: a blow with a player's weapon mod that has its own damage. The hit is the weapon's if its record is one of the weapons' acts and the hitter,
  // r5 his person, holds it; his own fall isn't. Its factor goes on the rating, as the game's own do: a part that is hit loses 1 at least)
  using namespace svr2011::hctp;
  const uint32_t hp = ctx.r3.u32, atk = ctx.r4.u32, act = atk ? Rd32(base + atk) >> 16 & 0x7FFF : 0;
  const uint32_t man = hp ? Rd32(base + hp + 32) : 0, by = man ? ByPerson(base, ctx.r5.u32) : 0;
  uint32_t with = 0;
  float factor = 1.0f;
  if (by && by != man && act >= 15000 && act < 16000)
    if (const uint32_t slot = Rd32(base + by + 1828); slot < 72)
      if (const uint32_t weapon = Rd32(base + 0x82DE0220u + 4 * slot)) with = Rd32(base + weapon + 80), factor = svr2011::WeaponDamageFactor(with);
  // (hit by one that was thrown or knocked loose he is his own attacker, by a record without an act [C asm sub_8222F010])
  const bool loose = by && by == man && atk && !act && LooseHit().id;
  if (loose) with = LooseHit().id, factor = LooseHit().factor;
  if (factor != 1.0f) ctx.f1.f64 = double(float(ctx.f1.f64) * factor);
  const HitParts had = with && WeaponNumbers() ? PartsLeft(base, hp) : HitParts{};
  t_by_part = OwnDamage(base);
  __imp__sub_821F3A88(ctx, base);
  t_by_part = false;
  if (with && WeaponNumbers()) {
    const HitParts now = PartsLeft(base, hp);
    const float apart = std::hypot(RdF(base + man + 288) - RdF(base + by + 288), RdF(base + man + 296) - RdF(base + by + 296));
    REXLOG_INFO("weapon numbers: frame {}: weapon {} {} fighter {}, act {}, factor {:.2f}: takes {} / {} / {} / {} (head, body, arms, legs), {:.1f} from its holder", Rd32(base + kMatchFrames),
                with, loose ? "loose hits" : "in the hand hits", Slot(base, man), act, factor, had.left[0] - now.left[0], had.left[1] - now.left[1], had.left[2] - now.left[2],
                had.left[3] - now.left[3], apart);
  }
}

// A blow of his own, acts 3000 to 3499, takes from the one part it lands on, in 2011's match too: but backstage 2011 gave that to all four [seen: act 3129,
// 1 / 1 / 1 / 1], and its records are made for it: head / body / arms / legs 2 / 2 / 2 / 1 in the middle. HCTP and SYM have 7 / 7 / 2 / 1 most often, HCTP
// 3.3 and 3.1 times as much on head and body for the same act numbers, the arms and legs alike [C tblDefAtk]. Each part its own needs their size, or a
// blow hardly counts. The moves are 2011's, so this is OUR measure, not a rule of the disc: head and body x 3.5, 12 at most. A stomp or a drop on a lying
// man, 3850 to 3999, is as small in 2011, 2 / 2 / 3 / 2, where HCTP has 7 on every part and 9 at most: all four x 3.5, 9 at most. The record as the
// game's table hands it over (weapon_mods.cpp, sub_82155240).
// A room package with 'blow' lines has its own game's numbers for them, dives too: those then, and no measure.
void svr2011::HctpBlowRecord(uint8_t* base, uint32_t act, uint32_t record) {
  using namespace hctp;
  if (act < 3000 || act >= 4000 || !record || !OwnDamage(base)) return;
  uint32_t word = Rd32(base + record + 4);
  if (const uint32_t line = BlowLine(act)) {
    if (word & ~0xFFFu) Wr32(base + record + 4, line | (word & 0xFFFu));  // (a phase that takes nothing stays so)
    return;
  }
  const bool low = act >= 3850;  // (at a lying man)
  if (!low && act >= 3500) return;
  for (const int shift : {27, 22, 17, 12}) {
    if (!low && shift < 22) break;
    const uint32_t n = word >> shift & 31, more = std::max(n, std::min(low ? 9u : 12u, n * 7 / 2));
    word = (word & ~(31u << shift)) | more << shift;
  }
  Wr32(base + record + 4, word);
}

// The parts a blow with a 'blow' line takes from (as DamageDealt has them): one of its numbers [OURS]. The games' numbers belong to their own moves: most
// running blows and grabbing dives there have one number, on one part, and ours may touch another; many blows and dives of 2011 end in a phase with a
// motion for the other man, which takes from all parts, where 7 / 7 / 2 / 1 would be 17. So: a single number counts on its own part whatever is touched; else the
// part touched; else (all parts, or none of the four) the highest. A blow with a weapon has the weapon's amounts: not here.
static uint32_t BlowTakes(const uint8_t* base, uint32_t atk, uint32_t parts) {
  using namespace svr2011::hctp;
  constexpr uint32_t kPart[4] = {1, 2, 12, 48};
  const uint32_t line = BlowLine(Rd32(base + atk) >> 16);  // (the record's own act: he may be in his next one by now)
  if (!line || (Rd32(base + atk + 4) & ~0xFFFu) != line) return parts;
  int numbers = 0, best = 0, touched = -1;
  const auto amount = [&](int k) { return line >> (27 - 5 * k) & 31; };
  for (int k = 0; k < 4; ++k) {
    numbers += amount(k) != 0;
    if (amount(k) > amount(best)) best = k;
    if (parts != 255 && parts & kPart[k] && amount(k) && touched < 0) touched = k;
  }
  return kPart[numbers > 1 && touched >= 0 ? touched : best];
}

// sub_822E1500(man, the other): he grabs a man in the air, who plays 660. 2011's record for it (kAirGrab, a constant: act 660, power 0) takes nothing. The
// games' own takes something, and the grabber's meter gets it like any hit [C NageKuuYarare: SYM 0x15c7a0, read by sym-code]. With a 'blow 660' line in
// the package its amounts are in the record for this one call; the hit below does the rest. Without one: as it was.
constexpr uint32_t kAirGrab = 0x82D9F228;
REX_EXTERN(__imp__sub_822E1500);
REX_HOOK_RAW(sub_822E1500) {
  using namespace svr2011::hctp;
  const uint32_t line = OwnDamage(base) ? BlowLine(660) : 0, word = Rd32(base + kAirGrab + 4);
  if (!line || Rd32(base + kAirGrab) >> 16 != 660) return __imp__sub_822E1500(ctx, base);
  Wr32(base + kAirGrab + 4, line | (word & 0xFFFu));
  __imp__sub_822E1500(ctx, base);
  Wr32(base + kAirGrab + 4, word);
}

// sub_821F5938(his health, the attack, .., kind, .., .., the other man's person): a hit, all of it. What HCTP does after it, his health
// taken off by then [C re_play_rules.md 17.15]: ChkKo 0x1f4a10 doubles the time and the power by luck, 1 in 4 of those it picks (in the
// 10 minute match only the holder's); Da 0x1c5458 / 0x1c566c (kind 2) ends the hitter's own time and gives a finishing hit 100 more. A
// partner's hit doubles nothing, his own fall (he is the hitter himself) does none of it.
REX_EXTERN(__imp__sub_821F5938);
REX_HOOK_RAW(sub_821F5938) {
  using namespace svr2011::hctp;
  const uint32_t hp = ctx.r3.u32, atk = ctx.r4.u32, by = ctx.r9.u32;
  const int kind = ctx.r6.s32;
  uint32_t parts = ctx.r5.u32;
  const bool room = RoomNumbers() && hp && atk;
  if (room && OwnDamage(base))
    if (const uint32_t who = ByPerson(base, by); who && who != Rd32(base + hp + 32)) ctx.r5.u64 = parts = BlowTakes(base, atk, parts);
  const HitParts before = room ? PartsLeft(base, hp) : HitParts{};
  __imp__sub_821F5938(ctx, base);
  if (!room) return;
  if (const uint32_t man = Rd32(base + hp + 32), hitter = ByPerson(base, by); man && hitter && hitter != man && HoldKeeps(base, hitter, man, hp, before)) return;
  // (HCTP's Slobber Knocker ANYWHERE: half more health for everybody but the player [C AddHp 0x1f4e84-0x1f4ebc, 12.1c], besides the blow's strength,
  // Finishes. SYM's course: the strength only [sym-rules])
  if (AnywhereOwn() && Rd32(base + hp + 32) != Rd32(base + kChars)) {
    const HitParts now = PartsLeft(base, hp);
    for (uint32_t k = 0; k < 4; ++k)
      if (const int more = (before.left[k] - now.left[k]) / 2; more > 0) {
        const int left = std::max(now.left[k] - more, -100);
        base[hp + 56 + 2 * k] = uint8_t(uint32_t(left) >> 8), base[hp + 57 + 2 * k] = uint8_t(left);
      }
  }
  const uint32_t man = Rd32(base + hp + 32), hitter = ByPerson(base, by);
  if (man) ReversalHit(base, man);
  if (!man || !hitter) return;
  int power = base[atk + 3] & 0x3F;
  const bool sym = Cur().game != nullptr;
  if (hitter == man) {
    // (his own fall, a missed dive: its value counts for a cover and the big down, without a mark, a doubling or the 100 more [17.24 C].
    // An act without a record leaves the last hit's in HCTP; 2011 empties the record there. SYM the same: Da 0x15c344)
    if (const int i = Slot(base, man); i >= 0 && Rd32(base + atk)) {
      g_last[i] = {man, Rd32(base + kMatchFrames), power, false, false, Rd32(base + man + 212) & 0x7FFF};
      UpdateLogNote(fmt::format("lying: fighter {}: his own fall, power {}", i, power));
    }
    return;
  }
  const uint32_t with = Rd32(base + hitter + 212) & 0x7FFF;
  const bool special = base[atk + 23] & 0x20;
  const int dealt = DamageDealt(base, hp, atk, parts, before);
  if (OwnMeter(base)) {
    const HitParts now = PartsLeft(base, hp);
    UpdateLogNote(fmt::format("damage: fighter {}'s {} {}: {} / {} / {} / {}, {} for the meter", Slot(base, hitter), SpecialNow(base, hitter) ? "special" : "act", with,
                              before.left[0] - now.left[0], before.left[1] - now.left[1], before.left[2] - now.left[2], before.left[3] - now.left[3], dealt));
  }
  MeterGive(base, hitter, dealt, "his hit");
  power = sym ? SymWeaponPower(with, power, special) : WeaponPower(with, power, special);
  UpdateLogNote(fmt::format("lying: fighter {}: a hit by {} in act {}, power {}", Slot(base, man), Slot(base, hitter), with, power));
  const float had = RdF(base + man + kLeft);
  float left = had;
  const int holder = svr2011::HctpTitleHolder(base);
  if (Rd32(base + man + kSide) != Rd32(base + hitter + kSide) && (holder < 0 || uint32_t(holder) == Rd32(base + man + 1156)) &&
      Finishes(base, hp, power, 1 + EmptyParts(base, hp))) {
    // (ChkKo 0x1f4a10: one in four of these lies twice as long; the others are knocked out, if the rule has it - HCTP's Slobber Knocker ANYWHERE
    // only, byte 2 = 0x81 - by a special move that is no hold: the mark CCharExSetAtk::ActionLink 0x1d7a00 sets. 2011's record: +23 0x20 a
    // special, +21 0x02 a hold)
    if (!(RoomRand() & 3)) left *= 2, power *= 2;
    else if (AnywhereOwn() && special && !(base[atk + 21] & 0x02)) AnywhereKnockOut(base, man, hitter, fmt::format("act {}, power {}, {} parts gone", with, power, EmptyParts(base, hp)));
  } else if (AnywhereOwn() && special && !(base[atk + 21] & 0x02)) {
    AnywhereKnockOut(base, man, hitter, fmt::format("act {}, power {}, {} parts gone", with, power, EmptyParts(base, hp)), false);
  }
  const bool twice = left != had;
  bool finishing = false;
  if (kind == 2) {
    WrF(base + hitter + kLeft, 0.0f);
    finishing = Finishes(base, hp, power, 2 + 2 * EmptyParts(base, hp)) && RankAllows(base, hitter, man);
    if (finishing) left += 100.0f;
  }
  if (const int i = Slot(base, man); i >= 0) g_last[i] = {hitter, Rd32(base + kMatchFrames), power, finishing, false, with};
  if (left == had) return;
  WrF(base + man + kLeft, left);
  UpdateLogNote(fmt::format("lying: fighter {}: {:.0f} becomes {:.0f}{}{}", Slot(base, man), had, left, twice ? ", doubled by luck" : "",
                            finishing ? ", a finishing hit: 100 more" : ""));
}

// sub_82192E90(counter, how much): 2011 adds 240 after each hit of a finisher (sub_8221F858, the attacker in 3500..3849). HCTP has no such.
REX_EXTERN(__imp__sub_82192E90);
REX_HOOK_RAW(sub_82192E90) {
  if (uint32_t(ctx.lr) == 0x8221FD68u && svr2011::hctp::RoomNumbers()) return;
  __imp__sub_82192E90(ctx, base);
}

// sub_821F44E8(his health): the counter's update. 2011 takes as much again off while he presses; HCTP 30 at a time, seldom.
REX_EXTERN(__imp__sub_821F44E8);
REX_HOOK_RAW(sub_821F44E8) {
  using namespace svr2011::hctp;
  const uint32_t health = ctx.r3.u32, man = RoomNumbers() && health ? Rd32(base + health + 32) : 0;
  const float had = man ? RdF(base + man + kLeft) : 0.0f, clock = RdF(base + kClock);
  __imp__sub_821F44E8(ctx, base);
  static uint32_t seen = 0;
  if (const uint32_t frame = Rd32(base + kMatchFrames); frame != seen) {
    if (frame < seen) std::fill(std::begin(g_last), std::end(g_last), LastHit{});  // (a new match)
    seen = frame;
    if (RoomNumbers()) HoldsSettle(base);
  }
  if (man && !Rd32(base + man + 96))
    if (const int i = Slot(base, man); i >= 0) g_last[i].free = true;
  if (man) ComesToLie(base, man, health, had), InSpecial(base, man);
  if (man) Rises(base, man);  // (SYM the same: 0x1807bc)
  if (!man || had <= 0.0f || clock <= 0.0f) return;
  if (Covered(base, man)) return WrF(base + man + kLeft, had);
  const float step = 60.0f / clock, now = RdF(base + man + kLeft);
  if (had <= step) return;  // (it ends now)
  // (2011: more than the step off = he pressed)
  const bool sym = Cur().game != nullptr;  // (tools/sym/re/re_sym_lying_covers.md)
  const bool press = ComputerMan(base, man) ? ComputerPresses(base, Rd32(base + kMatchFrames)) : sym ? HoldsPad(base, man) : had - now > step * 1.01f;
  if (!press) {
    if (now < had - step) WrF(base + man + kLeft, had - step);
    return;
  }
  float left = had - step;
  // (half as seldom in variant 1 of acts 0 and 1, the big down, BigGlo 0x1d1050; else not while he runs whipped)
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  const bool big = act < 2 && (Rd32(base + man + 216) == 1 || svr2011::HctpBigDown(base, man));
  // (SYM, ActionLink 0x231100: 1 in 256, in the big down nothing)
  const int chance = sym ? !big : big ? 1 : 2;
  if ((big || act != 59) && (RoomRand() & 0xFF) < chance) left -= kPress;
  WrF(base + man + kLeft, std::max(left, 0.0f));
}
