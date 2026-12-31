// A submission hold in an HCTP room runs as in HCTP [C OpereteSubmission 0x2f7340; re_play_rules.md 17.21]. One meter: 0 he gives up, 1000
// he is out; it starts by the health of the part the hold attacks, and the man whose presses of the last 8 updates weigh more moves it by 1.
// After max(60, 30 x the holder's ability) updates the held man is let go. 2011's hold (sub_82219830's object: +40 who holds, +44 who is
// held, +80 its phase, 2 the struggle, +92 the holder's strength, +96 / +100 the way out and its goal, +104 what is left until he gives up,
// +144 the part, +156 he may give up now) runs its own code; its three numbers are set here before each update, so its bars and its ends are
// used. OURS: the ability (HCTP's own 2..20) is his own submission rating (OwnRating: 0-19, a fifth of the menu's) and 1. The damage comes once, at its end, however it ends, x (128 - meter / 20) / 100 [C]; OURS: of
// 20, HCTP's middle hold (there the move's own four numbers). A third man's hit on the holder does nothing [C Ateta 0x1cfb24]. With BACKSTAGE MATCHES: NORMAL MOVES AND PINS there are no holds (Main).
// (written 25 Dec, potential until it is played; only the match's own state and the shared random: the same in both games online)
#include "hctp/hctp.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "backstage_normal.h"
#include "hctp/slobber_anywhere.h"
#include "match_types.h"

REX_EXTERN(sub_8218F550);  // (a pair starts)

namespace svr2011::hctp {
namespace {
constexpr uint32_t kLeft = 1760, kPad = 2584, kStats = 2572;
enum class Ends { kNone, kGivesUp, kOut, kLetGo };

struct Hold {
  uint32_t by = 0, man = 0, began = 0, frame = 0;
  int meter = 0, start = 0, updates = 0, longest = 0, refused = 0, ability[2] = {}, sums[2][8] = {};
  uint32_t buttons[2] = {}, stick[2] = {};
  float strength = 0, goal = 0, will = 0;
  Ends end = Ends::kNone;
  int hurts[4] = {};  // (what 2011's hits have been worth so far, each part: how his damage is shared out at the end)
  uint32_t part = 0;  // (the part it is for)
};
Hold g_holds[4];
const AtMatchStart g_fresh_holds([] { Fresh(g_holds); });

bool Ruled(const uint8_t* base) {
  return HctpRoomMatch() && svr2011::BackstagePinsActive(base) && !svr2011::BackstageNormalActive(base) && base[0x82E3DE00 + 7];
}

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

int Ability(const uint8_t* base, uint32_t man) {
  const int own = OwnRating(base, man, 1);
  return own >= 0 ? std::clamp(own + 1, 2, 20) : 10;
}

// (new presses only: a button that was up, the stick in a direction it was not in - 0 up .. 7, -1 at rest)
bool Presses(const uint8_t* base, Hold& h, int side, uint32_t frame) {
  const uint32_t man = side ? h.man : h.by;
  if (ComputerMan(base, man)) return ComputerPresses(base, frame, true);
  const uint32_t pad = Rd32(base + man + kPad);
  if (!pad) return false;
  const uint32_t buttons = Rd16(base + pad + 50), stick = Rd32(base + pad + 56);
  const bool press = (buttons & ~h.buttons[side]) || (stick <= 7 && stick != h.stick[side]);
  h.buttons[side] = buttons, h.stick[side] = stick;
  return press;
}

// (what a press is worth more near the end, 0x2f75dc / 0x2f7600)
int Help(int side, int meter) {
  return side ? (meter >= 876 ? 2 : meter >= 750 ? 1 : 0) : (meter < 250 ? 2 : meter < 500 ? 1 : 0);
}

// (by the man who holds: the object's place in memory may be another in the other game)
Hold* Find(uint32_t by) {
  for (Hold& h : g_holds)
    if (by && h.by == by) return &h;
  return nullptr;
}

// A new hold in `object`: the oldest place is used again.
Hold& Begin(uint8_t* base, uint32_t object, uint32_t by, uint32_t man, uint32_t frame) {
  Hold* h = Find(by);
  if (!h) h = &*std::min_element(std::begin(g_holds), std::end(g_holds), [](const Hold& a, const Hold& b) { return a.frame < b.frame; });
  *h = {};
  const uint32_t hp = Rd32(base + man + kStats), part = Rd32(base + object + 144) & 3;
  h->by = by, h->man = man, h->began = frame, h->frame = frame - 1, h->part = part;
  const int now = hp ? int16_t(Rd16(base + hp + 56 + 2 * part)) : 0, full = hp ? int16_t(Rd16(base + hp + 64 + 2 * part)) : 0;
  const int health = full > 0 ? std::clamp(now * 100 / full, 0, 100) : 100;
  h->meter = h->start = 8 * health + 100;
  h->ability[0] = Ability(base, by), h->ability[1] = Ability(base, man);
  h->longest = std::max(60, 30 * h->ability[0]);
  h->strength = RdF(base + object + 92), h->goal = RdF(base + object + 100), h->will = RdF(base + object + 104);
  for (int side = 0; side < 2; ++side)
    if (const uint32_t pad = Rd32(base + (side ? man : by) + kPad)) h->buttons[side] = Rd16(base + pad + 50), h->stick[side] = Rd32(base + pad + 56);
  UpdateLogNote(fmt::format("hold: fighter {} holds {}: part {} at {} %, meter {}, abilities {} / {}, {} updates at most", Slot(base, by), Slot(base, man),
                            part, health, h->meter, h->ability[0], h->ability[1], h->longest));
  return *h;
}

// (not between partners; in the 10 minute match only who has the mark: the others are held until the time is over)
bool MayGiveUp(const uint8_t* base, const Hold& h) {
  const int holder = svr2011::HctpTitleHolder(base);
  return Rd32(base + h.man + 1800) != Rd32(base + h.by + 1800) && (holder < 0 || uint32_t(holder) == Rd32(base + h.man + 1156));
}

// SYM has no struggle [re_sym_world.md 3.5 B]: nobody's buttons count. The move has one moment that hurts, and there one draw decides whether
// he gives up (ChkGiveup 0x230760: power x (1 + empty parts) - his weakest part, in 100); else it runs to its end and he is free. OURS: 2011's
// holds loop and are not SYM's, so all have the times of SYM's middle one (109 and 159 frames of two updates) and its 133 holds' mean power.
void RunPlain(const uint8_t* base, Hold& h, uint32_t frame) {
  constexpr int kHurts = 218, kOver = 318, kPower = 6;
  const int was = h.updates;
  h.updates += int(std::min<uint32_t>(frame - h.frame, 4));
  h.frame = frame;
  if (h.end != Ends::kNone) return;
  if (was < kHurts && h.updates >= kHurts) {
    const uint32_t hp = Rd32(base + h.man + kStats);
    // (a hold that is a special move: 10 more, as any [0x17f1b0]; 2011's mark of it in the attack record of the man who holds, +2176)
    const int power = kPower + (base[h.by + 2199] & 0x20 ? 10 : 0);
    UpdateLogNote(fmt::format("hold: the moment that hurts, power {}", power));
    if (hp && MayGiveUp(base, h) && Finishes(base, hp, power, 1 + EmptyParts(base, hp)) && RankAllows(base, h.by, h.man))
      h.end = Ends::kGivesUp;
  } else if (h.updates > kOver) {
    h.end = Ends::kLetGo;
  }
}

void Run(const uint8_t* base, Hold& h, uint32_t frame) {
  // (2011 refused it by a test of its own, sub_821F24A8: nobody stays in a hold that is over)
  if (h.end == Ends::kGivesUp && ++h.refused > 10) h.end = Ends::kLetGo;
  if (Cur().game) return RunPlain(base, h, frame);
  for (uint32_t n = std::min<uint32_t>(frame - h.frame, 4); n && h.end == Ends::kNone; --n) {
    int sum[2] = {};
    for (int side = 0; side < 2; ++side) {
      // (a player's pad is read once a call)
      const bool press = (n == 1 || ComputerMan(base, side ? h.man : h.by)) && Presses(base, h, side, frame - (n - 1));
      h.sums[side][h.updates % 8] = press ? h.ability[side] + Help(side, h.meter) : 0;
      for (const int v : h.sums[side]) sum[side] += v;
    }
    h.meter += (sum[1] > sum[0]) - (sum[0] > sum[1]);
    ++h.updates;
    h.meter = std::max(h.meter, 0);
    if (!h.meter && MayGiveUp(base, h)) h.end = Ends::kGivesUp;
    else if (h.meter >= 1000) h.end = Ends::kOut;
    else if (h.updates > h.longest) h.end = Ends::kLetGo;
  }
  h.frame = frame;
}

const char* Name(Ends e) { return e == Ends::kGivesUp ? "he gives up" : e == Ends::kOut ? "he is out" : e == Ends::kLetGo ? "let go, his time is over" : "ended by the game"; }
}  // namespace

// 2011's hit in the middle of a hold (lying.cpp): kept for its end; his health stays as it was.
bool HoldKeeps(uint8_t* base, uint32_t by, uint32_t man, uint32_t hp, const HitParts& before) {
  Hold* h = !Cur().game && Ruled(base) ? Find(by) : nullptr;
  const uint32_t act = Rd32(base + by + 212) & 0x7FFF;
  if (!h || h->man != man || act < 21000 || act > 21499 || Rd32(base + kMatchFrames) - h->frame > 4) return false;
  const HitParts now = PartsLeft(base, hp);
  for (uint32_t k = 0; k < 4; ++k) {
    h->hurts[k] += std::max(before.left[k] - now.left[k], 0);
    base[hp + 56 + 2 * k] = uint8_t(uint32_t(before.left[k]) >> 8), base[hp + 57 + 2 * k] = uint8_t(before.left[k]);
  }
  return true;
}
namespace {
// HCTP's is one number a move, whatever the hold's length, 10 to 30 in all four parts of its 41 holds, the middle one 20 [C re_play_rules.md 17.45]. OURS: 20
// for all of 2011's, shared out as 2011's own hits were; none yet: all on the part it is for.
constexpr int kWorth = 20;
void Hurt(uint8_t* base, Hold& h) {
  const uint32_t hp = Rd32(base + h.man + kStats);
  int all = 0, sum = 0, most = 0;
  for (const int n : h.hurts) sum += n;
  if (!sum) h.hurts[h.part] = sum = kWorth;
  for (int k = 1; k < 4; ++k)
    if (h.hurts[k] > h.hurts[most]) most = k;
  int rest = kWorth;
  for (int& n : h.hurts) n = n * kWorth / sum, rest -= n;
  h.hurts[most] += rest;
  const bool more = AnywhereOwn() && Slot(base, h.man) > 0;  // (AddHp: a Slobber Knocker's others lose the half more, by a hold too [C 0x2f7144])
  for (uint32_t k = 0; hp && k < 4; ++k) {
    int n = std::exchange(h.hurts[k], 0) * (128 - std::clamp(h.meter, 0, 1000) / 20) / 100;
    if (n <= 0) continue;
    if (more) n += n / 2;
    const int left = std::max(int(int16_t(Rd16(base + hp + 56 + 2 * k))) - n, -100);
    base[hp + 56 + 2 * k] = uint8_t(uint32_t(left) >> 8), base[hp + 57 + 2 * k] = uint8_t(left);
    all += n;
  }
  if (!all) return;
  UpdateLogNote(fmt::format("hold: fighter {} is hurt by {} at its end, meter {}", Slot(base, h.man), all, h.meter));
  MeterGive(base, h.by, all, "his hold");
}
}  // namespace
// (one that ended without its own last update: a third man took the held one out of it)
void HoldsSettle(uint8_t* base) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  for (Hold& h : g_holds)
    if (h.by && frame > h.frame && frame - h.frame > 4) {
      if (Slot(base, h.man) >= 0 && Slot(base, h.by) >= 0) Hurt(base, h);
      h = {};
    }
}
// Nobody's hit lands on a man who holds another, but the held man's own.
bool HoldGuards(const uint8_t* base, uint32_t hitter, uint32_t man) {
  if (!man || Cur().game || !Ruled(base)) return false;
  const Hold* h = Find(man);
  return h && h->man != hitter && h->end == Ends::kNone && Rd32(base + kMatchFrames) - h->frame <= 4;
}

// Test aid: SVR2011_TEST_HCTP_HOLD=1, fighters 0 and 1: from match update 600 he lays the other down and takes him into 2011's own hold 21450: asked for by the
// hold's own number, the game plays the move before it, 10282, and then the loop [C asm sub_8221A628; L m23_start30fps]; 10282 itself has no loop [L hold1_m40c]); a second after both are up again 4870, a move that ends in its own cover [L m27_start30]. =2: worn down at once, he gives up
// (the match is over). By the match's own updates alone: the same in both games online, with the same setting. An aid: how one gets there on the pad isn't shown by it.
void HoldTest(PPCContext& ctx, uint8_t* base) {
  static const int on = [] { const char* v = std::getenv("SVR2011_TEST_HCTP_HOLD"); return v ? std::atoi(v) : 0; }();
  static int step = 0;
  static uint32_t since = 0;
  static bool looped = false;
  static const AtMatchStart fresh([] { step = 0, since = 0, looped = false; });
  if (!on || step > 5 || Cur().game || !Ruled(base) || Rd32(base + 0x82E3DF20)) return;
  const uint32_t by = RoomChar(base, 0), man = RoomChar(base, 1), now = Rd32(base + kMatchFrames);
  if (!by || !man || DoorSceneActive() || ArrivalActive()) return;
  const FState &a = State(0), &b = State(1);
  const bool paired = Rd32(base + by + 96) || Rd32(base + man + 96), free = !paired && OnFeet(a.pose) && OnFeet(b.pose);
  const auto pair = [&](uint32_t key) {
    const auto saved = ctx;
    ctx.r3.u64 = by, ctx.r4.u64 = man, ctx.r5.u64 = key, ctx.r6.u64 = 0;
    sub_8218F550(ctx, base);
    ctx = saved;
  };
  const auto next = [&](int to, const char* what) {
    step = to, since = now;
    REXLOG_INFO("hctp test: {} (match update {})", what, now);
  };
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  if (step == 0 && now >= 600 && free) {
    PlaceFighter(base, man, x, y, z, 0.0f);
    TestJumpAct(ctx, base, man, 449);
    next(1, "he is laid down");
  } else if (step == 1 && now - since >= 30 && !paired) {
    if (!Lying(b.pose)) return void(next(9, "FAILED: he doesn't lie"));
    PlaceFighter(base, by, x - 10.6f, y, z + 1.9f, YawToward(10.6f, -1.9f));
    pair(21450);
    next(2, "the hold is started");
  } else if (step == 2) {
    Hold* h = Find(by);
    if (h && !std::exchange(looped, true)) {
      REXLOG_INFO("hctp test: the hold's loop runs (match update {})", now);
    }
    if (h && on == 2 && h->updates > 120 && h->end == Ends::kNone) h->meter = 0;
    // (the held man may be let down before the loop takes him again: over only when the other is out of the move before it too)
    const uint32_t act = Rd32(base + by + 212) & 0x7FFF;
    if (now - since > 60 && !paired && !h && act != 10282 && act != 10292) next(3, looped ? "the hold is over" : "FAILED: the hold's loop never came");
  } else if (step == 3 && now - since >= 60 && free) {
    PlaceFighter(base, by, x + 19.0f, y, z, YawToward(-1.0f, 0.0f));
    PlaceFighter(base, man, x, y, z, YawToward(1.0f, 0.0f));
    pair(4870);
    next(4, "the move with the cover is started");
  } else if (step == 4) {
    if (Covered(base, man)) next(5, "he covers him");
    else if (now - since > 600) next(9, "FAILED: no cover came");
  } else if (step == 5 && !Covered(base, man)) {
    next(9, "the cover is over");
  }
}

// Does the hold `man` is in still run (no giving up by 2011's own tests then: HCTP's meter alone decides)?
bool HoldUndecided(const uint8_t* base, uint32_t man) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (!man || !Ruled(base)) return false;
  for (const Hold& h : g_holds)
    if (h.man == man && frame >= h.frame && frame - h.frame <= 4) return h.end != Ends::kGivesUp;
  return false;
}
}  // namespace svr2011::hctp

bool svr2011::HctpRoomNow() { return hctp::HctpRoomActive(); }
// (SYM too: Nage 0x15fdf0 and DownNage 0x1619b0 take the man's own move table in every place, re_sym_world.md 3.5 E)
bool svr2011::HctpOwnMoves() { return hctp::HctpRoomMatch(); }

bool svr2011::HctpHoldUndecided(const uint8_t* base, uint32_t man) { return hctp::HoldUndecided(base, man); }

// sub_82219830(the hold): its update.
REX_EXTERN(__imp__sub_82219830);
REX_HOOK_RAW(sub_82219830) {
  using namespace svr2011::hctp;
  const uint32_t o = ctx.r3.u32;
  const uint32_t by = o ? Rd32(base + o + 40) : 0, man = o ? Rd32(base + o + 44) : 0;
  const uint32_t act = by ? Rd32(base + by + 212) & 0x7FFF : 0;
  if (by && man && act >= 21000 && act <= 21499 && Rd32(base + o + 80) == 2) svr2011::SpecialRefereeHold(by, man, Rd32(base + kMatchFrames));
  if (!by || !man || act < 21000 || act > 21499 || Rd32(base + o + 80) != 2 || !Ruled(base)) return __imp__sub_82219830(ctx, base);
  const uint32_t frame = Rd32(base + kMatchFrames);
  Hold* h = Find(by);
  if (!h || h->man != man || frame < h->frame || frame - h->frame > 4) h = &Begin(base, o, by, man, frame);
  Run(base, *h, frame);
  // (its bars: what is left until he gives up, and his way out)
  const float half = float(h->meter) / float(std::max(h->start, 1)), out = float(h->meter - h->start) / float(std::max(1000 - h->start, 1));
  WrF(base + o + 92, h->end == Ends::kLetGo ? 0.0f : h->strength);
  WrF(base + o + 96, h->end == Ends::kOut ? h->goal : h->goal * std::clamp(out, 0.0f, 0.95f));
  WrF(base + o + 104, h->will * std::clamp(half, 0.05f, 1.0f));
  const uint32_t before = Rd32(base + by + 216);
  __imp__sub_82219830(ctx, base);
  // (over: 2011 has set both men's variant - 4 gives up, 6 let go, 7 out)
  const uint32_t now = Rd32(base + by + 216);
  if (Rd32(base + by + 212) == act && now == before) return;
  if (!Cur().game) Hurt(base, *h), WrF(base + man + kLeft, 0.0f);  // (he may rise at once; SYM: nothing of the kind read)
  UpdateLogNote(fmt::format("hold: fighter {} by {}: {} after {} updates, meter {} of {} (2011's end {})", Slot(base, man), Slot(base, by), Name(h->end),
                            h->updates, h->meter, h->start, now));
  *h = {};
}

// sub_82218368(the hold): "may he give up now" (+156), asked right before 2011 looks at what is left (+104).
REX_EXTERN(__imp__sub_82218368);
REX_HOOK_RAW(sub_82218368) {
  using namespace svr2011::hctp;
  const uint32_t o = ctx.r3.u32;
  __imp__sub_82218368(ctx, base);
  if (o && svr2011::SpecialRefereeForcedTap(Rd32(base + o + 44))) {  // (a player referee calls a tap that never came)
    WrF(base + o + 104, 0.0f), Wr32(base + o + 156, 1);
    return;
  }
  // Test aid: SVR2011_TEST_TAP=<updates> - a man held that long is worn down (+104 0, +156 1, as above); whether he taps, and what comes of
  // it, is the game's and the referee's. By itself it takes his worst part low, a roll at the hold's start (+449 of the holder) and time:
  // eight holds of 600 to 800 frames on a man with nothing left brought none (29 Dec).
  static const uint32_t test_tap = [] { const char* v = std::getenv("SVR2011_TEST_TAP"); return v ? uint32_t(std::atoi(v)) : 0u; }();
  if (test_tap && o && Rd32(base + o + 80) == 2 && Rd32(base + o + 112) >= test_tap) {
    static uint32_t told = 0;
    if (const uint32_t man = Rd32(base + o + 44), frame = Rd32(base + kMatchFrames); frame < told || frame - told > 120) {
      const uint32_t by = Rd32(base + o + 40);
      REXLOG_INFO("test: fighter {} is worn down in {}'s hold after {} updates, frame {} (had {:.2f} left, may give up {}, roll {})", Slot(base, man),
                  Slot(base, by), Rd32(base + o + 112), frame, RdF(base + o + 104), Rd32(base + o + 156), base[by + 449]);
      told = frame;
    }
    WrF(base + o + 104, 0.0f), Wr32(base + o + 156, 1);
    return;
  }
  const Hold* h = o && Ruled(base) ? Find(Rd32(base + o + 40)) : nullptr;
  if (!h || Rd32(base + o + 80) != 2) return;
  const bool up = h->end == Ends::kGivesUp;
  Wr32(base + o + 156, up);
  if (up) WrF(base + o + 104, 0.0f);
}
