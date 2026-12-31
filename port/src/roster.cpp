// WWE SmackDown vs. Raw 2011 - roster rules the port lifts.
//
// Divas and male superstars in one match: character select only lets a pick
// join when it has the gender of the ones already picked. sub_82734CA0
// (match, slot) - may this character take this slot - asks sub_827336A0
// (match, -1, a, b) for the gender the picks so far share (0 male, 1 diva,
// 2 none / mixed) and refuses a pick of the other one; with a diva picked the
// select screen also switches to the Divas roster and greys the SUPERSTARS
// tile (sub_8244C4F8 tries both genders through sub_82734CA0). Answering
// "none" lets either gender join. The engine plays mixed matches already
// (Mixed Tag: men and divas in one match), and nothing refuses to start one.
// (Divas title matches keep their own rule: sub_824518A8.)
//
// In the match itself the game still treats a man and a diva as people who
// don't fight: a character's gender is byte +504 of its data (character +2588
// - the superstar's own data, so a mod diva or a female CAW is a diva too).
// - The referee (sub_8221E4C8 on a hit, with DQs on): a man hitting a diva,
//   sub_8221E420(attacker, victim), is disqualified ("WINS BY WAY OF DQ"); the
//   same test turns a man's submission hold on a diva into a break
//   (sub_82219830).
// - The CPU: its behaviour script asks the gender of itself (AI +0, its
//   person) and of its target (AI +20) - sub_827F99E8 is male, sub_827F9A10 is
//   a diva - and "a man facing a diva" (sub_8280F9A8), and branches away from
//   fighting her; its "nearest opponent" action sub_82804C00 only looks at men.
// With mixed_gender_matches (and always online, where every game must play the
// same rules) none of that applies: the hit isn't a DQ, the hold can win, and
// the CPU sees its target as the same kind of opponent as itself (its own
// gender) and picks its targets from everyone. Everything else that reads the
// gender stays: moves, motions, voices and commentary, and the game's own
// MIXED TAG match (live +61), whose rules are the point of it.

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "generated/default/svr2011_init.h"
#include "p2p.h"
#include "roster.h"

namespace svr2011 {
uint32_t MainMenuRow();  // (menu_hooks.cpp: the main menu's last choice - 0 PLAY, 1 UNIVERSE, 2 ROAD TO WRESTLEMANIA, 3 CREATE MODES, 4 ONLINE)
}

REXCVAR_DEFINE_BOOL(mixed_gender_matches, true, "Gameplay",
                    "Divas and male superstars may be picked for the same match");
REXCVAR_DEFINE_BOOL(same_superstar_twice, true, "Gameplay",
                    "One superstar may be picked more than once in a match (John Cena vs John Cena), also in Universe "
                    "and the Story Designer and Royal Rumbles' entrants - not in Road to WrestleMania");

REX_EXTERN(__imp__sub_827336A0);
REX_HOOK_RAW(sub_827336A0) {
  if (REXCVAR_GET(mixed_gender_matches)) {
    ctx.r3.u64 = 2;  // (no shared gender: anyone may join)
    return;
  }
  __imp__sub_827336A0(ctx, base);
}

// The select screens' rosters (report 881069): sub_82734560(list, pick class, ...) keeps the list's characters
// a match type may have - its rule record's +64 (+65 for the other side): 1 / 4 / 7 men only, 2 / 5 / 8 divas
// only, 3 / 6 / 0 / 11 everyone (MIXED TAG 11). Every 6-person type is 1 (6-MAN 08 / 0B, the ROYAL RUMBLEs
// 14-18, ELIMINATION CHAMBER 27 / 28, 23, 25, 29, 2A, 35, 4C, 56): no stock diva on the grid and the DIVAS tile
// greyed, mixed_gender_matches or not - sub_82734CA0 itself already lets her join (the shared gender above).
// With the option a men-only class keeps everyone; the rule record is left as it is. (Called from the filter's
// hook in superstar_mods.cpp - one hook per function - before the game's code.)
namespace svr2011 {
void MixedRosterClass(PPCContext& ctx) {
  if (REXCVAR_GET(mixed_gender_matches)) {
    const int32_t cls = ctx.r4.s32;
    if (cls == 1 || cls == 4 || cls == 7) {
      static std::atomic<int> lines{0};
      if (++lines <= 5)
        REXLOG_INFO("mixed gender: a select roster of pick class {} (men only) keeps everyone (from {:08X})", cls,
                    uint32_t(ctx.lr));
      ctx.r4.s64 = 3;  // (everyone)
    }
  }
}
}  // namespace svr2011

namespace {

constexpr uint32_t kLive = 0x82E3DE00, kChars = 0x82E3CC50, kMatchFrames = 0x82E3CD0C;
constexpr uint32_t kData = 2588, kGender = 504;  // (character +2588 -> its data; +504: 1 diva)
constexpr uint32_t kMixedTag = 61;               // (live +61: the MIXED TAG match's own rules)

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

// Men and divas fight as anyone does in this match.
bool SameRules(const uint8_t* base) {
  if (base[kLive + kMixedTag]) return false;
  return REXCVAR_GET(mixed_gender_matches) || svr2011::P2POnlineMode();
}

// (each kind of change, the first few times: the log shows what happened - from the game's thread and
// the AI's)
enum Kind { kReferee, kHold, kCpu, kTarget };
void Note(Kind kind, uint32_t a, uint32_t b, const uint8_t* base) {
  static std::atomic<int> count[4] = {};
  static const char* kNames[4] = {"referee (no DQ)", "hold (no forced break)", "cpu (fights her / him)",
                                  "cpu target (anyone)"};
  if (++count[kind] <= 5)
    REXLOG_INFO("mixed gender: {} - {:08X} and {:08X} as any two opponents (match frame {})", kNames[kind], a, b,
                Rd32(base + kMatchFrames));
}

}  // namespace

// sub_8221E420(attacker, victim): 1 when a man hits a diva (the referee's DQ, a hold's break).
REX_EXTERN(__imp__sub_8221E420);
REX_HOOK_RAW(sub_8221E420) {
  const uint32_t a = ctx.r3.u32, v = ctx.r4.u32, lr = uint32_t(ctx.lr);
  __imp__sub_8221E420(ctx, base);
  if (ctx.r3.u32 && SameRules(base)) {
    Note(lr > 0x8221E4C8 && lr < 0x8221E560 ? kReferee : kHold, a, v, base);  // (sub_8221E4C8: the referee)
    ctx.r3.u64 = 0;
  }
}

// sub_8280F9A8(ai, a, b): the CPU's "a man facing a diva".
REX_EXTERN(__imp__sub_8280F9A8);
REX_HOOK_RAW(sub_8280F9A8) {
  const uint32_t a = ctx.r4.u32, b = ctx.r5.u32;
  __imp__sub_8280F9A8(ctx, base);
  if (ctx.r3.u32 && SameRules(base)) {
    Note(kCpu, a, b, base);
    ctx.r3.u64 = 0;
  }
}

// sub_827F99E8 / sub_827F9A10(ai, character): the CPU asks whether someone is a man / a diva - about
// anyone but itself (its target), it gets its own answer.
namespace {
void AskAsSelf(PPCContext& ctx, uint8_t* base) {
  const uint32_t ai = ctx.r3.u32, who = ctx.r4.u32;
  if (!ai || !who || !SameRules(base)) return;
  const uint32_t self = Rd32(base + ai);
  if (!self || self == who || !Rd32(base + self + kData) || !Rd32(base + who + kData)) return;
  if (base[Rd32(base + self + kData) + kGender] != base[Rd32(base + who + kData) + kGender]) {
    Note(kCpu, self, who, base);
    ctx.r4.u64 = self;
  }
}
}  // namespace

REX_EXTERN(__imp__sub_827F99E8);
REX_HOOK_RAW(sub_827F99E8) {
  AskAsSelf(ctx, base);
  __imp__sub_827F99E8(ctx, base);
}

REX_EXTERN(__imp__sub_827F9A10);
REX_HOOK_RAW(sub_827F9A10) {
  AskAsSelf(ctx, base);
  __imp__sub_827F9A10(ctx, base);
}

// sub_82804C00(ai): the CPU's target (AI +2728) = the nearest person in the match (a wrestler, manager or
// valet still in it, role +2624 0 / 2 / 3, state +446 0) - but only men. The same here with everyone (done
// here, not by hiding the divas' gender for the call: the AI runs on its own thread).
REX_EXTERN(__imp__sub_82804C00);
REX_HOOK_RAW(sub_82804C00) {
  if (!SameRules(base)) return __imp__sub_82804C00(ctx, base);
  const uint32_t ai = ctx.r3.u32, self = Rd32(base + ai);
  auto rdf = [&](uint32_t a) {
    const uint32_t v = Rd32(base + a);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
  };
  float nearest = rdf(0x82069900);  // (the game's limit)
  int32_t best = -1;
  bool diva = false;
  for (uint32_t i = 0; i < 9; ++i) {
    const uint32_t c = Rd32(base + kChars + i * 4);
    if (!c || c == self) continue;
    const uint32_t role = Rd32(base + c + 2624);
    if ((role != 0 && role != 2 && role != 3) || base[c + 446]) continue;
    const float dx = rdf(self + 288) - rdf(c + 288), dz = rdf(self + 296) - rdf(c + 296);
    const float d = dx * dx + dz * dz;
    if (d < nearest) {
      nearest = d, best = int32_t(i);
      const uint32_t data = Rd32(base + c + kData);
      diva = data && base[data + kGender];
    }
  }
  if (best >= 0) {
    const uint32_t v = uint32_t(best);
    for (uint32_t k = 0; k < 4; ++k) base[ai + 2728 + k] = uint8_t(v >> (24 - 8 * k));
    if (diva) Note(kTarget, self, Rd32(base + kChars + v * 4), base);
  }
}

// One superstar twice (suggestions aa8e16 / 1b4391, 13 Dec): sub_82734CA0 (match, slot) - may the slot's character
// take it: 0 none, 1 refused, 2 yes - refuses a character another pick already is: the side's picks (count +88) by
// "same person" (sub_828B6DF0, the records' +228), the next ones (count +92) by id, each only when that pick's +80
// (picked) is set. The engine plays one superstar in two slots - his own attire each, entrances, tags, the result
// (mirror runs: Cena vs Cena, a Cena & Cena tag, a mod twice). With same_superstar_twice (always online, where both
// games must judge alike) the other picks of this one have +80 cleared while the game's code runs and put back after:
// its other checks - gender, the match type's class, tag teams - stay. Not in Road to WrestleMania, and not in the
// Royal Rumble's entrant editor (+13680: its own lists - slobber_knocker.cpp keeps the random fill from repeating; the 6 picks may).
// Universe too (user, 15 Dec): the matches the player sets up - its own cards are booked elsewhere (the job behind
// sub_825B3738, never this check). What its after-match code does with him twice: results are kept per slot
// (sub_825AE520), the pair table has no pair of one superstar with himself (sub_825AD850: -1) - and the three places
// that would store him twice are guarded: the tag title's two holders and its two contenders (title_new.cpp), a team
// of his own (sub_825B7B40, superstar_mods.cpp). The Story Designer's lists don't ask this check: they offer everyone
// for each place.
// Royal Rumbles too, every size and Universe's as well (suggestion 397c76, 18 Dec): the 6 picks here, and the entrant
// editor - the screen that changes the list's entrants (sub_82491xxx: the 30 at +636, LEFT = the places emptied for
// new picks) opens the pick screen (sub_82452428) in its entrant mode, +13680 set by sub_82733790. There two checks
// keep a superstar out: the list it offers leaves out everyone already entered (sub_82492328's same-person test at
// 0x82492454 - sub_828B6DF0 below answers "no" there), and this check refuses anyone picked in that visit (its list
// at +13696, count +13816: the count reads 0 for the call). The random fill's repeats still go (slobber_knocker.cpp).
namespace svr2011 {
bool RumbleRule(uint32_t rule);
bool SameTwiceAllowed() {
  if (P2POnlineMode()) return true;
  if (!REXCVAR_GET(same_superstar_twice)) return false;
  return MainMenuRow() != 2;
}

bool SameTwiceAllowed(uint32_t) { return SameTwiceAllowed(); }  // (Universe Rumbles too since 397c76)

bool RumbleRule(uint32_t rule) { return (rule >= 20 && rule <= 24) || rule == 86; }  // (sub_828B3E88)

// A man grappling a groggy diva plays a scene of the game's own, up to three times a match each (his +2021 counts):
// motions 7140-7143 (sub_822E1750) or 7145 (sub_822E35E8). They're in MOT/BM03 and MOTP/GAME only, and a Royal Rumble
// has neither: sub_82182168 and sub_82162348 load the smaller MOT/RRBS in their place for these rules. Stock Rumbles
// have no divas among the men; with mixed_gender_matches (always on online) the two started a motion no bank has and
// stood in it for the rest of the match (reports 6b6f83, d67769). So in those rules his count reads 3 while the game
// picks: he does his own move, as from the fourth time on in any match. Only the match's rule decides - alike in
// every game of an online match. Test aid: SVR2011_TEST_RUMBLE_SCENES=1 - the scenes are left in.
NoMixedGrappleScene::NoMixedGrappleScene(uint8_t* base, uint32_t attacker, uint32_t target) {
  constexpr uint32_t kSceneCount = 2021;
  constexpr uint8_t kMax = 3;
  static const bool off = std::getenv("SVR2011_TEST_RUMBLE_SCENES") != nullptr;
  if (off || !attacker || !RumbleRule(base[kLive]) || base[attacker + kSceneCount] >= kMax) return;
  // (whoever the target is: nothing else reads the count, and the game may go on to another one, his +2276)
  count_ = base + attacker + kSceneCount;
  was_ = *count_;
  *count_ = kMax;
  const auto gender = [&](uint32_t who) {  // (0 a man, 1 a diva, -1 nobody)
    const uint32_t data = who ? Rd32(base + who + kData) : 0;
    return data ? int(base[data + kGender]) : -1;
  };
  const uint32_t other = target < 9 ? Rd32(base + kChars + target * 4) : 0;
  if (gender(attacker) != 0 || gender(other) != 1) return;
  static std::atomic<int> lines{0};
  if (++lines <= 20)
    REXLOG_INFO("mixed gender: Royal Rumble - a man grapples a diva (person {}, in motion {}): his own move, the "
                "man-and-diva scenes aren't loaded here (match frame {})", target, Rd32(base + other + 212),
                Rd32(base + kMatchFrames));
}

NoMixedGrappleScene::~NoMixedGrappleScene() {
  if (count_) *count_ = was_;
}
}  // namespace svr2011

// "Same person" (sub_828B6DF0(a, b): records' +228) as the entrant editor builds its list (sub_82492328, the call at
// 0x82492454): "no" with same_superstar_twice, so the entrants already in stay in the list (see above).
REX_EXTERN(__imp__sub_828B6DF0);
REX_HOOK_RAW(sub_828B6DF0) {
  if (uint32_t(ctx.lr) == 0x82492454 && svr2011::SameTwiceAllowed()) {
    const uint32_t sel = Rd32(base + 0x82EDE630);  // (the selection, 0x82EE0000 - 6608: as the builder reads it)
    if (sel && svr2011::RumbleRule(Rd32(base + sel + Rd32(base + sel + 13520) * 1352))) {
      ctx.r3.u64 = 0;
      return;
    }
  }
  __imp__sub_828B6DF0(ctx, base);
}

// Test aid SVR2011_TEST_PICK_LOG=1 (report 881069, divas in 6-person matches): each answer of sub_82734CA0
// (match, slot) - may the slot's character take it (0 none, 1 refused, 2 yes) - with the character, its roster
// gender (+208, 1 diva) and the rule record's +64 / +65 (the match type's pick rule). 400 lines at most.
REX_EXTERN(__imp__sub_82734CA0);
REX_HOOK_RAW(sub_82734CA0) {
  static const bool log = std::getenv("SVR2011_TEST_PICK_LOG") != nullptr;
  const uint32_t match = ctx.r3.u32, slot = ctx.r4.u32, lr = uint32_t(ctx.lr);
  const uint32_t side = Rd32(base + match + 13520);
  const uint32_t rec = match + side * 1352;
  // (test aid SVR2011_TEST_PICK_SAME=1: at the select screen's confirm of slot 1 - the call from 0x8245E41C - it takes
  // slot 0's superstar, as if the player had picked that tile again: a scripted run can't steer the grid's cursor)
  static const bool same_test = std::getenv("SVR2011_TEST_PICK_SAME") != nullptr;
  if (same_test && slot == 1 && lr == 0x8245E41C) {
    const uint8_t* p0 = base + rec + 120;
    uint8_t* p1 = base + rec + 120 + 204;
    if (const uint32_t first = Rd32(p0); first && first != Rd32(p1)) {
      REXLOG_INFO("[svr2011] same superstar twice: test - slot 1 {} -> slot 0's {}", Rd32(p1), first);
      std::memcpy(p1, p0, 4);
    }
  }
  const uint32_t ch = Rd32(base + rec + slot * 204 + 120);
  // (the other picks of this one: +80 cleared for the game's code, put back after)
  uint32_t cleared[32];
  uint32_t n_cleared = 0;
  if (ch && slot < 32 && !Rd32(base + match + 13680) && svr2011::SameTwiceAllowed(Rd32(base + rec))) {
    const uint32_t n = std::min<uint32_t>(Rd32(base + rec + 88) + Rd32(base + rec + 92), 32);
    for (uint32_t k = 0; k < n; ++k) {
      if (k == slot) continue;
      const uint32_t pick = rec + 120 + k * 204;
      const uint32_t other = Rd32(base + pick);
      if (!other || !Rd32(base + pick + 80)) continue;
      bool same = other == ch;
      if (!same) {
        PPCContext c = ctx;
        c.r3.u64 = other, c.r4.u64 = ch;
        sub_828B6DF0(c, base);
        same = c.r3.u32 != 0;
      }
      if (!same) continue;
      cleared[n_cleared++] = pick + 80;
    }
  }
  uint8_t saved[32][4];
  for (uint32_t i = 0; i < n_cleared; ++i) {
    std::memcpy(saved[i], base + cleared[i], 4);
    std::memset(base + cleared[i], 0, 4);
  }
  // (the entrant editor's visit list: hidden for the call)
  const bool editor = ch && Rd32(base + match + 13680) && svr2011::RumbleRule(Rd32(base + rec)) &&
                      svr2011::SameTwiceAllowed();
  const uint32_t visit = editor ? Rd32(base + match + 13816) : 0;
  if (visit) Wr32(base + match + 13816, 0);
  __imp__sub_82734CA0(ctx, base);
  if (visit) {
    Wr32(base + match + 13816, visit);
    static std::atomic<int> lines{0};
    if (lines.fetch_add(1) < 20 && lr != 0x82466878)
      REXLOG_INFO("[svr2011] same superstar twice: entrant editor - superstar {} asked with {} pick(s) of this visit "
                  "set aside -> {}", ch, visit, ctx.r3.u32);
  }
  for (uint32_t i = 0; i < n_cleared; ++i) std::memcpy(base + cleared[i], saved[i], 4);
  if (n_cleared) {
    static std::atomic<int> lines{0};
    if (lines.fetch_add(1) < 20)
      REXLOG_INFO("[svr2011] same superstar twice: slot {} (superstar {}) - {} other pick(s) of him set aside for the "
                  "check -> {}", slot, ch, n_cleared, ctx.r3.u32);
  }
  // (not the grid's per-frame asks - 0x82466878 each slot, 0x8244C640 / 0x8244C67C each gender: they filled the 400)
  if (!log || lr == 0x82466878 || lr == 0x8244C640 || lr == 0x8244C67C) return;
  const uint32_t rule = Rd32(base + rec), rul = Rd32(base + rec + 1348);
  static int lines = 0;
  if (lines++ < 400)
    REXLOG_INFO("pick check: rule {:02X} (+64 {} +65 {}) slot {} character {} -> {} (from {:08X})", rule,
                rul ? base[rul + 64] : 255, rul ? base[rul + 65] : 255, slot, ch, ctx.r3.u32, lr);
}
