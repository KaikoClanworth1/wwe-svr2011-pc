// A cover in an HCTP room, as in HCTP [C DownNage 0x1ca230, TransactionCase 0x1e99ac, CRef::Fall 0x1f97b0; re_play_rules.md 17.18]: no bar.
// The covered man's lying time (+1760) stands still until he presses anything, then runs down; at 0 he is out. At the three one who
// has pressed gets out whatever is left, unless a finishing hit marked the cover as it began. 2011's count has HCTP's own times here
// (1 / 2 / 3 at 10 / 100 / 190 [C logs]) and stays; its bar (the object of sub_82317A60: +48 who covers, +52 who is covered, +68 state,
// 3 = he is out) is kept but not run and not shown. With BACKSTAGE MATCHES: NORMAL MOVES AND PINS (the user's addition) all of it is 2011's.
// (written 24 Dec for ALL-74, potential until it is played; read for online - the same in both games -, not run there)
#include "hctp/hctp.h"

#include <algorithm>
#include <cmath>

#include "backstage_normal.h"

REX_EXTERN(sub_8221B050);

namespace svr2011::hctp {
namespace {
constexpr uint32_t kLeft = 1760, kPad = 2584, kStats = 2572;
constexpr uint32_t kJudge = 0x82E3BC84;  // (*: +96 its tick, +100 the count, +112 the slot of the man who covers)
constexpr uint32_t kThree = 184;         // (6 before the 3's tick, 2011's own last moment for a kick-out: sub_82246378)

struct Cover {
  uint32_t bar = 0, man = 0, by = 0, frame = 0, began = 0;
  float left = 0;
  bool pressed = false, marked = false, out = false;
};
Cover g_covers[4];  // (six men: more than one at a time)
const AtMatchStart g_fresh_covers([] { Fresh(g_covers); });

Cover& Of(uint32_t bar, uint32_t frame) {
  Cover* old = &g_covers[0];
  for (Cover& c : g_covers) {
    if (c.frame > frame) c = {};  // (another match's)
    if (c.bar == bar) return c;
    if (c.frame < old->frame) old = &c;
  }
  return *old;
}

bool Ruled(const uint8_t* base) {
  return HctpRoomMatch() && svr2011::BackstagePinsActive(base) && !svr2011::BackstageNormalActive(base);
}

// (Level5 0x1f4690: how worn he is, all four parts together, 0-4)
int Worn(const uint8_t* base, uint32_t hp) {
  int left = 0, all = 0;
  for (uint32_t k = 0; k < 8; k += 2)
    left += int16_t(uint16_t(base[hp + 56 + k]) << 8 | base[hp + 57 + k]), all += int16_t(uint16_t(base[hp + 64 + k]) << 8 | base[hp + 65 + k]);
  const int part = all > 0 ? left * 100 / all : 0;
  return part >= 76 ? 0 : part >= 63 ? 1 : part >= 51 ? 2 : part >= 38 ? 3 : 4;
}

void Begin(uint8_t* base, Cover& c, uint32_t bar, uint32_t man, uint32_t by) {
  c = {bar, man, by, Rd32(base + kMatchFrames), Rd32(base + kMatchFrames), RdF(base + man + kLeft)};
  const uint32_t hp = Rd32(base + man + kStats);
  if (!hp) return;
  const LastHit hit = LastHitOn(base, man);
  // (a move that ends in the cover by itself: its own last hit marks it, without the rest. HCTP: DownNage only runs when one who lies
  // there is grabbed; here: the pair has held since that hit)
  const bool own = hit.by == by && !hit.free;
  if (own) {
    c.marked = hit.finishing;
  } else {
    if (c.left < 60.0f && (RoomRand() & 0xFF) >= 16) c.left = 60.0f + float((RoomRand() & 0xFF) >> 3);
    c.left += 40.0f * float(Worn(base, hp));
    c.marked = Finishes(base, hp, hit.power, 2 + 2 * EmptyParts(base, hp)) && RankAllows(base, by, man);
    if (c.marked) c.left += Cur().game ? 420.0f : 210.0f;  // (SYM 0x161f3c)
  }
  UpdateLogNote(fmt::format("cover: fighter {} by {}: {:.0f} left, worn {}, {} parts empty, last hit's power {}{}{}", Slot(base, man), Slot(base, by), c.left,
                            Worn(base, hp), EmptyParts(base, hp), hit.power, own ? ", the move's own cover" : "", c.marked ? ", MARKED" : ""));
}

void Run(PPCContext& ctx, uint8_t* base, uint32_t bar) {
  const uint32_t man = Rd32(base + bar + 52), by = Rd32(base + bar + 48), frame = Rd32(base + kMatchFrames);
  if (!man || !by) return;
  Cover& c = Of(bar, frame);
  if (c.bar != bar || c.man != man || c.by != by || frame - c.frame > 30) Begin(base, c, bar, man, by);
  const uint32_t passed = std::min<uint32_t>(frame - c.frame, 4);
  c.frame = frame;
  if (c.out) return;
  const uint32_t judge = Rd32(base + kJudge);
  const bool counts = judge && int(Rd32(base + judge + 112)) == Slot(base, by) && Rd32(base + by + 516) == 2;
  const uint32_t tick = counts ? Rd32(base + judge + 96) : 0;
  // (SYM: his time runs and he gets out at the two or the three whether he presses or not, tools/sym/re/re_sym_lying_covers.md)
  const bool sym = Cur().game != nullptr;
  const char* why = nullptr;
  // (HCTP: the man on top lets go with the strike button, when they are more than 2 apart in height, and in the ten minutes one who isn't the holder
  // [C 17.18]. OURS: it looks like a kick-out, 2011 has no other end for a cover)
  if (!sym && frame - c.began > 10) {
    const int holder = svr2011::HctpTitleHolder(base);
    if (!ComputerMan(base, by) && Pressed(base, by) & kButtonX) why = "let go by the button";
    else if (std::fabs(RdF(base + man + 292) - RdF(base + by + 292)) > 2.0f) why = "let go, not on one level";
    else if (holder >= 0 && uint32_t(holder) != Rd32(base + man + 1156)) why = "let go, he isn't the holder";
    else if (ComputerMan(base, by))  // (another man's cover began before his: he gives up his own [17.19 C, "before" L])
      for (const Cover& o : g_covers)
        if (o.bar && o.bar != bar && !o.out && frame - o.frame <= 4 && o.began < c.began) why = "let go, another cover was first";
  }
  for (uint32_t k = 0; k < passed && !why; ++k) {
    bool press = false;
    if (ComputerMan(base, man)) {
      press = ComputerPresses(base, frame - k);
    } else if (sym) {
      press = HoldsPad(base, man);
    } else if (!k) {
      const auto saved = ctx;
      ctx.r3.u64 = Rd32(base + man + kPad);
      if (ctx.r3.u32) sub_8221B050(ctx, base), press = ctx.r3.u32 != 0;
      ctx = saved;
    }
    if (press && !c.pressed) UpdateLogNote(fmt::format("cover: fighter {} presses at tick {}", Slot(base, man), tick));
    c.pressed |= press;
    if (c.pressed || sym) c.left -= 1.0f;
    if (press && (RoomRand() & 0xFF) < (sym ? 1 : 2)) c.left -= 30.0f;
    if (c.left <= 0.0f) why = "his time is over";
    else if (!c.pressed && !sym) continue;
    else if (!c.marked && tick >= kThree && tick <= 190) why = "at the three";
    else if (!c.marked && tick >= 100 && tick < kThree && (RoomRand() & 0xFF) < (sym ? 2 : 3)) why = "at the two";  // (all the while it stands at 2)
  }
  WrF(base + man + kLeft, std::max(c.left, 0.0f));
  if (!why) return;
  c.out = true;
  WrF(base + man + kLeft, 0.0f);
  Wr32(base + bar + 68, 3);
  UpdateLogNote(fmt::format("cover: fighter {} is out at tick {}: {}", Slot(base, man), tick, why));
}
}  // namespace

bool Covered(const uint8_t* base, uint32_t man) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  for (const Cover& c : g_covers)
    if (man && c.man == man && !c.out && frame - c.frame <= 4) return Ruled(base);
  return false;
}
}  // namespace svr2011::hctp

// -- Submission holds [HCTP: a rule byte of its own, on in every backstage match, re_play_rules.md 15.3 C] --
// 2011's button for one gives +1808 = 5 (the hold of his move-set for that end of the man: slots 105, 111, 117 in sub_822E2350), but 3 when
// sub_828B4BD8 says "a backstage match" (its hook: match_types.cpp). The rooms' rule records allow holds (+18, +19, +24 are 0) and the hold
// itself is the ring's; its struggle is HCTP's (hold.cpp). (written 25 Dec, potential, not run)
namespace svr2011 {
namespace {
thread_local uint32_t t_chooser = 0;
}
bool HctpHoldChosen(uint8_t* base) {
  using namespace hctp;
  const uint32_t man = t_chooser;
  if (!man || !HctpRoomMatch() || !BackstagePinsActive(base) || BackstageNormalActive(base) || !base[0x82E3DE00 + 7]) return false;
  const uint32_t foe = Rd32(base + man + 2224);
  if (!foe || !Lying(ReadState(base, foe).pose)) return false;
  // (+1800 his side: no hold on a partner in HCTP's rooms [C 17.21]. In SYM's one starts and hurts, but he can't give up to it: hold.cpp MayGiveUp
  // [sym-rules: Nage 0x15fdf0 asks for no team, Da 0x15c524 does])
  if (!Cur().game && Rd32(base + foe + 1800) == Rd32(base + man + 1800)) return false;
  static uint32_t said = 0;
  if (said++ < 40)
    REXLOG_INFO("hctp: fighter {} takes a submission hold on {} (match frame {})", Slot(base, man), Slot(base, foe), Rd32(base + kMatchFrames));
  return true;
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_8220D7F0);
REX_HOOK_RAW(sub_8220D7F0) {
  svr2011::t_chooser = ctx.r3.u32;
  __imp__sub_8220D7F0(ctx, base);
  svr2011::t_chooser = 0;
}

// sub_82318110(the bar): its update. (+72 set: another struggle's, left alone)
REX_EXTERN(__imp__sub_82318110);
REX_HOOK_RAW(sub_82318110) {
  using namespace svr2011::hctp;
  const uint32_t bar = ctx.r3.u32;
  if (bar && !Rd32(base + bar + 72) && Ruled(base)) return Run(ctx, base, bar);
  __imp__sub_82318110(ctx, base);
}

// sub_82316DE8(a man) -> his bar, else 0. The match's screen display (sub_824050C0) finds none, so it draws none.
REX_EXTERN(__imp__sub_82316DE8);
REX_HOOK_RAW(sub_82316DE8) {
  const uint32_t from = uint32_t(ctx.lr);
  __imp__sub_82316DE8(ctx, base);
  if (ctx.r3.u32 && !svr2011::hctp::Rd32(base + ctx.r3.u32 + 72) && from >= 0x824050C0u && from < 0x82405A48u && svr2011::hctp::Ruled(base))
    ctx.r3.u64 = 0;
}
