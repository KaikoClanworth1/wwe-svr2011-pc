// WWE SmackDown vs. Raw 2011 - BACKSTAGE MATCHES: NORMAL MOVES AND PINS (backstage_normal, OFF by default).
//
// The game plays its backstage rooms (rules 0x1B-0x21 1 on 1, 0x70-0x76 2 on 2) with a K.O. win and no pins, and with
// one throw for everybody: the grapple handler sub_822E35E8 looks up the wrestler's own move, asks for a room action
// (a throw into an object ...), and when there is none starts motion 12225 whatever the own move was. With the option:
//   - the own move plays there instead. The handler skips its throw when the victim is in one of a few states, the
//     first asked by sub_82294EF8 - its answer at that one call is "yes" here, and the handler goes on as in the ring.
//     Room actions still come first; whips stay the room's throw (8030: no ropes to run into).
//   - pinfalls count anywhere (live rules +1 = 2: a room's fighters are "outside", area 1) and a K.O. doesn't win
//     (+2 = 0). Without a referee (+33 = 0) the game counts by itself (sub_822446E0).
//   - momentum builds as in the ring, so signatures and finishers come: the meter's update (sub_821F6158) drops what
//     the hits earned when sub_828B4BD8 says "a backstage match" - it says no there (its hook: match_types.cpp).
//   - the CPU covers: the rooms have AI machines of their own (AtkNearBS, DownBS ...), none with a pin. DownBS - the
//     opponent is down - picks by chance between strikes, grapples, pulling him up and a taunt; the taunt is a cover
//     here ("walk to him", action 22), its chance by his damage and the PINS setting (cpu_smart.cpp runs it).
//   - after a pair move everybody is kept in front of the walls: pair moves run without wall collision.
// Off in online and LAN matches (both sides would need the same rules) and in story matches. Off: nothing here changes
// anything.
// In the HCTP rooms the own moves play whatever the option, online too: HCTP has every man's own move table backstage, specials and all
// (re_play_rules.md 17.25 [C]; the user, 23 Dec, "make it so we can use our normal moveset in backstage"). There the option picks 2011's
// covers with their meter instead of HCTP's (hctp/cover.cpp): the first pin or submission ends every match there, with 2, 3, 4 and 6 people, and
// no K.O. does, as in HCTP (re_play_rules.md 15.3 [C]: falls count anywhere, no elimination, no count-out, no rope break;
// K.O. is a match option there, off).
// All rooms of a world are one match with one rule, so the rules hold through its doors. What HCTP has of its own still
// comes first: its pair acts and vehicles are started by the rooms' code, whips stay whips, and a man stuck to an object is
// asked for before the own move (sub_824B3A88: hctp/stuck.cpp). A pair move's end is tested for walls there by the rooms' own
// code (hctp/act.cpp), not by Walls below.
#include "backstage_normal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "arena_mods.h"
#include "hctp/slobber_anywhere.h"
#include "infinite_finishers.h"
#include "match_types.h"
#include "p2p.h"

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_BOOL(backstage_normal, false, "Gameplay",
                    "BACKSTAGE MATCHES: superstars use their normal move-sets and a pin wins, not a K.O. (offline matches only)");

namespace svr2011::hctp {
int OwnRating(const uint8_t* base, uint32_t man, uint32_t which);  // (hctp/state.cpp: his own, 0-19; 1 submission; -1 not known)
}

namespace {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;

constexpr uint32_t kLive = 0x82E3DE00;          // the match's live rules: +0 its rule
constexpr uint32_t kStoryContext = 0x82E3C1F4;
constexpr uint32_t kChars = 0x82E3CC50;
constexpr uint32_t kMatchFrames = 0x82E3CD0C;
constexpr uint32_t kStage = 0x82E35530;
constexpr uint32_t kThrowQuestion = 0x822E7530;  // (sub_822E35E8: back from sub_82294EF8, before its throw 12225)

bool RoomRule(uint32_t rule) { return (rule >= 0x1B && rule <= 0x21) || (rule >= 0x70 && rule <= 0x76); }

// (an HCTP room: after a pair move its own code looks for the walls)
bool HctpRoom() {
  const int r = svr2011::g_active_row;
  return r >= 0 && size_t(r) < svr2011::BackstageRows().size() && svr2011::BackstageRows()[size_t(r)].hctp > 0;
}

// The match being played has the option's rules (the setting changed during a match counts from the next one: its
// rules are built when it is set up).
bool g_rules = false;  // (a pin wins)
bool g_moves = false;  // (... and the own moves)
bool Pins(const uint8_t* base) { return g_rules && RoomRule(base[kLive]) && base[kLive + 1] == 2 && !base[kLive + 2]; }
bool Active(const uint8_t* base) { return g_moves && Pins(base); }

// -- The walls ------------------------------------------------------------------------------------------------------

constexpr float kWaist = 8.0f;        // the test sphere above the floor (y goes down)
constexpr float kRadius = 5.0f;       // ... for a free place
constexpr float kWayRadius = 2.0f, kWayStep = 0.5f;  // ... walked along the way he went
constexpr float kCoverRadius = 6.0f;  // ... for a cover beside someone who is down
constexpr float kMaxNudge = 24.0f, kMaxWay = 100.0f;

// A sphere pushed out of the room's triangles (sub_826AB2E8 with no cell list tests them all): how many pushes it
// took (0 free, -1 no collision to ask).
int StageSphere(PPCContext& ctx, uint8_t* base, float* c, float r, int tries) {
  const uint32_t stage = Rd32(base + kStage);
  if (!stage) return -1;
  const auto saved = ctx;
  const uint32_t sp = (saved.r1.u32 - 0x400) & ~15u, sph = sp + 0x200;  // (the sphere below the callees' frames)
  ctx.r1.u64 = sp, ctx.r3.u64 = stage;
  sub_821874C8(ctx, base);  // the live area's collision
  const uint32_t trip = ctx.r3.u32;
  if (!trip || !Rd32(base + trip + 176)) {
    ctx = saved;
    return -1;
  }
  for (uint32_t o = 0; o < 64; o += 4) Wr32(base + sph + o, 0);
  WrF(base + sph + 16, c[0]), WrF(base + sph + 20, c[1]), WrF(base + sph + 24, c[2]), WrF(base + sph + 28, 1.0f);
  WrF(base + sph + 32, r);
  Wr32(base + sph + 36, 0x80);
  int pushes = 0;
  for (; pushes < tries; ++pushes) {
    ctx.r1.u64 = sp, ctx.r3.u64 = trip, ctx.r4.u64 = sph, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 255;
    sub_826AB2E8(ctx, base);
    if (ctx.r3.u32 == 0) break;
  }
  c[0] = RdF(base + sph + 16), c[1] = RdF(base + sph + 20), c[2] = RdF(base + sph + 24);
  ctx = saved;
  return pushes;
}

// Someone put somewhere: his place and his body's three copies of it (as crowd_fight.cpp's PutBody).
void Put(uint8_t* base, uint32_t f, float x, float z) {
  WrF(base + f + 288, x), WrF(base + f + 296, z);
  if (const uint32_t body = Rd32(base + f + 304))
    for (uint32_t at : {0u, 704u, 768u}) WrF(base + body + at, x), WrF(base + body + at + 8, z);
}

// The first wall between two places that he went through from its front: where he is put, in front of it.
bool ThroughWall(PPCContext& ctx, uint8_t* base, const float* a, const float* b, float* out) {
  const float mx = b[0] - a[0], mz = b[2] - a[2], d = std::sqrt(mx * mx + mz * mz);
  if (!std::isfinite(d) || d < 0.05f || d > kMaxWay) return false;
  const int steps = int(std::ceil(d / kWayStep));
  for (int k = 0; k <= steps; ++k) {
    const float t = float(k) / float(steps);
    float c[3] = {a[0] + mx * t, a[1] + (b[1] - a[1]) * t - kWaist, a[2] + mz * t};
    const float c0[3] = {c[0], c[1], c[2]};
    if (StageSphere(ctx, base, c, kWayRadius, 1) <= 0) continue;
    const float px = c[0] - c0[0], py = c[1] - c0[1], pz = c[2] - c0[2], ph = std::sqrt(px * px + pz * pz);
    if (!(ph > 0.01f) || ph < std::fabs(py) * 0.6f) continue;  // (a floor or a step)
    const float nx = px / ph, nz = pz / ph;
    if ((nx * mx + nz * mz) / d > -0.3f) continue;  // (beside his way, not in front of him)
    const float surface = c[0] * nx + c[2] * nz - kWayRadius;
    const float d0 = a[0] * nx + a[2] * nz - surface, d1 = b[0] * nx + b[2] * nz - surface;
    if (d0 < 1.5f || d1 >= 0.0f) continue;
    const float cut = d0 / (d0 - d1), cx = a[0] + mx * cut, cz = a[2] + mz * cut;
    const float tx = c[0] - nx * kWayRadius, tz = c[2] - nz * kWayRadius;
    if (std::fabs((cx - tx) * -nz + (cz - tz) * nx) > 2.0f * kWayRadius) continue;  // (past a corner's edge)
    out[0] = cx + nx * 2.0f, out[1] = b[1], out[2] = cz + nz * 2.0f;
    return true;
  }
  return false;
}

struct Person {
  uint32_t f = 0;
  bool room = false;                  // no wall right beside him (a cover needs the place)
  bool paired = false;
  int check = 0;                      // updates left in which his new place is tested
  uint32_t motion = 0;                // the pair move
  float was[3] = {};                  // his place at the last update alone
  float from[3] = {};                 // ... when the pair move took him
};
Person g_people[6];

// Whether a cover has its place beside each of them: for the CPU's choice, so in every match with the pins, the own moves on or off (an
// HCTP room has the pins without them - until 25 Dec this was asked in Walls only, and the CPU there never chose a cover).
void PlaceToCover(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kChars + uint32_t(i) * 4);
    if (!f || (Rd32(base + kMatchFrames) + uint32_t(i)) % 10) continue;
    Person& p = g_people[i];
    if (p.f != f) p = {f};
    float c[3] = {RdF(base + f + 288), RdF(base + f + 292) - kWaist, RdF(base + f + 296)};
    p.room = StageSphere(ctx, base, c, kCoverRadius, 1) <= 0;
  }
}

void Walls(PPCContext& ctx, uint8_t* base) {
  static const bool off = std::getenv("SVR2011_TEST_BSN_NOWALLS") != nullptr;  // (test aid: the check off)
  for (int i = 0; i < 6; ++i) {
    Person& p = g_people[i];
    const uint32_t f = Rd32(base + kChars + uint32_t(i) * 4);
    if (!f) {
      p = {};
      continue;
    }
    if (p.f != f) p = {f};
    const float at[3] = {RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296)};
    if (const uint32_t with = Rd32(base + f + 96)) {
      if (!p.paired) std::copy(p.was, p.was + 3, p.from), p.paired = true;
      p.motion = Rd32(base + f + 212);
      (void)with;
      continue;
    }
    if (p.paired) p.paired = false, p.check = 3;  // (the move's end puts him on his body an update or two later)
    if (p.check > 0 && !off && !HctpRoom()) {
      --p.check;
      float to[3] = {at[0], at[1], at[2]};
      const bool through = (p.from[0] || p.from[2]) && ThroughWall(ctx, base, p.from, at, to);
      float free[3] = {to[0], to[1] - kWaist, to[2]};
      const int pushes = StageSphere(ctx, base, free, kRadius, 8);
      const float d = std::hypot(free[0] - to[0], free[2] - to[2]);
      const bool in_wall = pushes > 0 && std::isfinite(d) && d > 0.5f && d <= kMaxNudge;
      if (in_wall) to[0] = free[0], to[2] = free[2];
      if (through || in_wall) {
        Put(base, f, to[0], to[2]);
        REXLOG_INFO("backstage: person {} ended move {} {} at ({:.1f}, {:.1f}) - from ({:.1f}, {:.1f}), put at ({:.1f}, {:.1f}), "
                    "match frame {}", i, p.motion, through ? "behind a wall" : "in a wall", at[0], at[2], p.from[0], p.from[2],
                    to[0], to[2], Rd32(base + kMatchFrames));
        p.was[0] = to[0], p.was[1] = at[1], p.was[2] = to[2];
        continue;
      }
    }
    std::copy(at, at + 3, p.was);
  }
}

// How much of his health the opponent of `person` has lost (0-1; the four body parts together): 0 when he is out of
// the match or not in the room.
double DamageOfTheOneDown(const uint8_t* base, int person) {
  if (person < 0 || person >= 6) return 0;
  auto part = [&](uint32_t a) { return int(int16_t(uint16_t(base[a] << 8 | base[a + 1]))); };
  const uint32_t f = Rd32(base + kChars + uint32_t(person) * 4), foe = f ? Rd32(base + f + 2224) : 0;
  const uint32_t stats = foe ? Rd32(base + foe + 2572) : 0, who = foe ? Rd32(base + foe + 1156) : 6;
  if (!stats || who >= 6 || Rd32(base + f + 96) || Rd32(base + foe + 96) || !g_people[who].room) return 0;
  int left = 0, total = 0;  // (health left, health at the bell)
  for (uint32_t k = 0; k < 8; k += 2) left += part(stats + 56 + k), total += part(stats + 64 + k);
  return total > 0 ? std::clamp(double(total - std::max(left, 0)) / total, 0.0, 1.0) : 0;
}

}  // namespace

namespace svr2011 {

bool BackstageNormalAllowed(const uint8_t* base) {
  return REXCVAR_GET(backstage_normal) && !P2POnlineMode() && !P2PMatchLobby().in && !Rd32(base + kStoryContext);
}

bool BackstageNormalActive(const uint8_t* base) { return Active(base); }
bool BackstagePinsActive(const uint8_t* base) { return Pins(base); }

void BackstageCover(const uint8_t* base, uint8_t* states, int person, int pins) {
  // (states of 32 bytes: a name, four slots of type / a / b, four next states)
  auto slot = [&](int state, int k) { return states + state * 32 + 4 + k * 6; };
  auto get = [](const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; };
  auto set = [](uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); };
  constexpr int kTaunt = 6;
  // (the game's own bytes only: the picks near and far lead to the taunt [13: he is down])
  if (get(slot(kTaunt, 0)) != 13 || get(slot(kTaunt, 0) + 2) != 6) return;
  const bool hctp = HctpRoom() && !g_moves;  // (HctpDownPicks sets the chances)
  const double taken = DamageOfTheOneDown(base, person);
  // (none while he is fresh; badly hurt: 30 % of the decisions, up to 80 % with PINS at 10)
  const int chance = int(std::lround((30 + 5 * std::clamp(pins, 0, 10)) * std::clamp((taken - 0.3) / 0.4, 0.0, 1.0)));
  for (const int pick : {3, 11}) {  // (near him, further away)
    int cover = -1, sum = 0;
    for (int k = 0; k < 4; ++k) {
      if (get(slot(pick, k)) != 3) continue;
      if (states[pick * 32 + 28 + k] == kTaunt) cover = k;
      else sum += int(get(slot(pick, k) + 2));
    }
    if (cover < 0 || sum <= 0) continue;
    int rest = 100 - chance, last = -1;
    for (int k = 0; k < 4; ++k) {
      if (k == cover || get(slot(pick, k)) != 3) continue;
      const int a = int(get(slot(pick, k) + 2)) * (100 - chance) / sum;
      set(slot(pick, k) + 2, uint32_t(a)), rest -= a, last = k;
    }
    set(slot(pick, last) + 2, get(slot(pick, last) + 2) + uint32_t(rest));
    set(slot(pick, cover) + 2, uint32_t(chance));
  }
  // (the cover: to him, then the pin - each only while he is down)
  set(slot(kTaunt, 0), 176), set(slot(kTaunt, 0) + 2, 6), set(slot(kTaunt, 0) + 4, 0);
  set(slot(kTaunt, 1), 22), set(slot(kTaunt, 1) + 2, 6), set(slot(kTaunt, 1) + 4, 0);
  static uint32_t said = 0;
  static int last_chance[6] = {-1, -1, -1, -1, -1, -1};
  if (!hctp && person >= 0 && person < 6 && last_chance[person] != chance && said++ < 200) {
    last_chance[person] = chance;
    REXLOG_INFO("backstage: person {} covers at {} % (damage of the one down {:.2f}, PINS {}, match frame {})", person,
                chance, taken, pins, Rd32(base + kMatchFrames));
  }
}

bool HctpDownRules() { return HctpRoom() && !g_moves; }

void HctpDownPicks(uint8_t* base, uint8_t* states, int person) {
  if (!HctpRoom() || g_moves || person < 0 || person >= 6) return;  // (with the own moves on: 2011's machine and the cover above)
  auto slot = [&](int state, int k) { return states + state * 32 + 4 + k * 6; };
  auto set = [](uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); };
  auto type = [&](int state, int k) { return uint32_t(slot(state, k)[0]) << 8 | slot(state, k)[1]; };
  // (the machine's states: 2 a weapon first or not, 3 the picks beside him, 4 strike, 5 grapple or pull up, 6 the taunt - made the cover by
  // BackstageCover -, 7 grapple, 8 pull up, 9 a gesture, 11 the picks further away, 12 running strike, 13 to him, 14 a gesture, 15 ours)
  constexpr int kOwn = int(kBackstageDownStates);
  if (type(2, 0) != 3 || type(3, 0) != 3 || type(4, 0) != 21 || type(5, 0) != 3 || type(6, 1) != 22 || type(7, 0) != 20 || type(8, 0) != 15 ||
      type(11, 0) != 3 || type(12, 0) != 23 || type(13, 0) != 176)
    return;
  auto picks = [&](int state, std::initializer_list<std::pair<int, int>> list) {  // (chance, next state; 100 in all)
    int k = 0;
    for (const auto& [chance, next] : list) {
      set(slot(state, k), chance ? 3 : 0), set(slot(state, k) + 2, uint32_t(chance)), set(slot(state, k) + 4, 0);
      states[state * 32 + 28 + k++] = uint8_t(chance ? next : 0);
    }
    for (; k < 4; ++k) std::fill(slot(state, k), slot(state, k) + 6, uint8_t(0)), states[state * 32 + 28 + k] = 0;
  };
  const uint32_t f = Rd32(base + kChars + uint32_t(person) * 4), foe = f ? Rd32(base + f + 2224) : 0;
  if (!foe) return;
  // (another game's room: its own rule in place of HCTP's after a special move, and its own chances)
  DownChoice own;
  const bool game = GameDownChoice(base, f, foe, &own), sure = HctpBigDown(base, foe) || (game ? own.sure : HctpAfterSpecial(base, foe, f));
  // (a hold: one decision in five for a man who is good at them - ten of HCTP's fifty; here: from 80 on, where 2011's own holds begin to
  // be stronger -, hardly ever for the others. His own rating, the menu's divided by five: his record in the match can say 20 for everybody)
  const int hold = hctp::OwnRating(base, f, 1) >= 16 ? 25 : 2;
  // (how far it has gone, GetGameProgress: a part of his own has lost 31 % - 1; one 86 % or two 61 %, his or the other's - 2)
  auto worn = [&](uint32_t man) {
    const uint32_t hp = Rd32(base + man + 2572);
    int some = 0, much = 0, most = 0;
    for (uint32_t k = 0; hp && k < 8; k += 2) {
      auto part = [&](uint32_t a) { return int(int16_t(uint16_t(base[a] << 8 | base[a + 1]))); };
      const int full = part(hp + 64 + k), loss = full > 0 ? (full - std::max(part(hp + 56 + k), 0)) * 100 / full : 0;
      some += loss >= 31, much += loss >= 61, most += loss >= 86;
    }
    return most || much >= 2 ? 2 : some ? 1 : 0;
  };
  const bool two = base[kLive + 34] <= 2 || hctp::AnywhereOwn();  // (a Slobber Knocker ANYWHERE: one on one's list [C 17.19])
  const int far_gone = worn(foe) == 2 ? 2 : worn(f), cover = two && far_gone == 2 ? 10 : 5;
  if (sure) {
    picks(2, {{100, 10}});
    picks(3, {{100, 6}});
    picks(11, {{100, 13}});
  } else if (game) {  // (the same for any number of men)
    const int rest = std::max(0, 100 - own.cover - own.strike - own.ground - own.pull - own.taunt), beside = std::max(1, own.ground + own.pull + rest);
    const int ground = own.ground * 100 / beside, again = rest * 100 / beside, held = ground / 10;  // [G] (of his ground moves a tenth is a hold)
    picks(3, {{own.cover, 6}, {own.strike, 4}, {beside, 5}, {own.taunt, 9}});
    picks(5, {{100 - ground - again, 8}, {ground - held, 7}, {held, kOwn}, {again, 13}});
    picks(11, {{25, 12}, {75, 13}});
  } else {
    if (two) picks(3, {{cover, 6}, {20 - cover, 4}, {80, 5}});
    else picks(3, {{5, 6}, {15, 4}, {70, 5}, {10, 13}});  // (HCTP's last 10: another target; here he thinks again)
    picks(5, {{50 - hold, 7}, {50, 8}, {hold, kOwn}});    // (grapple and hold 40, pull up 40 there)
    picks(11, {{25, 12}, {75, 13}});                      // (no gesture; the running strike is 2011's)
  }
  states[4 * 32 + 28] = 0;  // (a strike, then he thinks again)
  // (the ring's state "SS": to him, then the button of a submission hold - each only while he is down)
  std::fill(slot(kOwn, 0), states + (kOwn + 1) * 32, uint8_t(0));
  set(slot(kOwn, 0), 176), set(slot(kOwn, 0) + 2, 6);
  set(slot(kOwn, 1), 19), set(slot(kOwn, 1) + 2, 6);
  static int last[6] = {-1, -1, -1, -1, -1, -1};
  static uint32_t said = 0;
  if (const int now = sure ? 100 : game ? own.cover : cover; last[person] != now && said++ < 200) {
    last[person] = now;
    REXLOG_INFO("backstage: person {} covers at {} %, {} rule{} (match frame {})", person, now, game ? "the room's own" : "HCTP's",
                sure ? ", the big down or a special move" : "",
                Rd32(base + kMatchFrames));
  }
}

uint32_t BackstageSetupStates(uint32_t machine) {
  if (!InfiniteFinishersOn()) return 0;
  return machine == 826 ? 11 : machine == 827 ? 14 : machine == 828 ? 9 : 0;
}

void BackstageSetupCover(const uint8_t* base, uint8_t* states, uint32_t count, int person) {
  if (DamageOfTheOneDown(base, person) < 0.6) return;
  for (uint32_t i = 0; i < count; ++i) {
    uint8_t* s = states + i * 32;
    // (a state that pulls up the one who is down [15, target 6], maybe after a walk to him [176])
    const bool pull = (!s[4] && s[5] == 15 && s[7] == 6) || (!s[4] && s[5] == 176 && !s[10] && s[11] == 15);
    if (!pull) continue;
    static const uint8_t cover[12] = {0, 176, 0, 6, 0, 0, 0, 22, 0, 6, 0, 0};
    std::copy(cover, cover + 12, s + 4);
    std::fill(s + 16, s + 32, uint8_t(0));
    static uint32_t said = 0;
    if (said++ < 40) REXLOG_INFO("backstage: person {} covers instead of another finisher (match frame {})", person,
                                 Rd32(base + kMatchFrames));
  }
}

void BackstageNormalRules(uint8_t* base, uint32_t rule, uint32_t live, bool more_men) {
  // (a room match's rules are built twice as it is handed over - 828BD2D0 and 825BC3C4 -, into records of their own
  // that the match's is filled from: never into kLive itself [test 22 Dec, bsnon])
  if (!live || !RoomRule(rule)) return;
  const bool hctp = HctpRoom();
  // (three, four and six people in an HCTP or SYM room: not before a test. Test aid: SVR2011_TEST_BSN_MORE=1 - there too)
  static const bool more = [] { const char* v = std::getenv("SVR2011_TEST_BSN_MORE"); return v && *v == '1'; }();
  const bool allowed = BackstageNormalAllowed(base);
  g_moves = allowed && (more || !(hctp && more_men));
  if (allowed && hctp && more_men)
    REXLOG_INFO("backstage: more than two people in this room: the option for the normal moves {}", more ? "acts (test switch)" : "does nothing here");
  g_rules = g_moves || (hctp && !Rd32(base + kStoryContext));
  if (!g_rules) return;
  base[live + 1] = 2;  // pinfall anywhere
  base[live + 2] = 0;  // no K.O.
  // (no referee, as in the other rooms: only the last room's rules, 0x21 / 0x76, have one - he stands in another part
  // of the building, and a cover waited for his count for ever [test 22 Dec, bs3r21])
  base[live + 33] = 0;
  if (hctp) base[live + 3] = 0, base[live + 5] = 0, base[live + 37] = 0;  // (no rope break, count-out, elimination)
  if (hctp) base[live + 7] = 1;  // (giving up counts in every HCTP match type)
  for (Person& p : g_people) p = {};
  REXLOG_INFO("backstage: {} - rule {:02X}: a pin wins, no K.O. (record {:08X})", g_moves ? "normal moves and pins" : "pins, the rooms' moves",
              rule, live);
}

void BackstageNormalUpdate(PPCContext& ctx, uint8_t* base) {
  // (the first update of a match: what the match really has)
  static uint32_t frame = 0;
  const uint32_t now = Rd32(base + kMatchFrames);
  const bool first = now && (now < frame || !frame);  // (0 until the bell)
  frame = now;
  if (first && g_rules && RoomRule(base[kLive])) {
    REXLOG_INFO("backstage: the match has rule {:02X}, pinfall {}, K.O. {} - normal moves {}, pins {}{}", base[kLive],
                base[kLive + 1], base[kLive + 2], Active(base) ? "on" : "off", Pins(base) ? "on" : "off", HctpRoom() ? " (HCTP room)" : "");
  }
  if (Pins(base)) PlaceToCover(ctx, base);
  if (Active(base)) Walls(ctx, base);
}

namespace {
// Where 2011 puts a throw of the rooms' in place of a man's own grapple: not with the option, nor in an HCTP or SYM room.
bool OwnGrapples(uint8_t* base) { return Active(base) || ((Pins(base) || SymIQuitMatch(base)) && HctpOwnMoves()); }  // (I QUIT: no pins, the same moves)
thread_local uint32_t t_grappled = 0;
}  // namespace

void BackstageGrappleStart(const uint8_t* base, uint32_t victim_slot) {
  t_grappled = victim_slot < 8 ? Rd32(base + kChars + 4 * victim_slot) : 0;
}

bool BackstageOwnFromBehind(uint8_t* base) {
  if (!t_grappled || !OwnGrapples(base)) return false;
  // (a man stuck to an object: the room's own pair acts first, as the game has it)
  const uint32_t act = Rd32(base + t_grappled + 212);
  if (act == 12100 || (act >= 12200 && act <= 12231)) return false;
  static uint32_t said = 0;
  if (said++ < 40) REXLOG_INFO("backstage: the own move from behind plays, not the room's 7400 (match frame {})", Rd32(base + kMatchFrames));
  return true;
}

}  // namespace svr2011

// "Is the victim in one of the states with a move of their own" - asked by the grapple handler before a room's throw.
REX_EXTERN(__imp__sub_82294EF8);
REX_HOOK_RAW(sub_82294EF8) {
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_82294EF8(ctx, base);
  // (an HCTP room: a man has his own moves there as in the ring, whatever the option, and online too - it is the match's room, not a setting.
  // SYM's rooms the same)
  if (lr != kThrowQuestion || ctx.r3.u32 || !svr2011::OwnGrapples(base)) return;
  ctx.r3.u64 = 1;
  static uint32_t said = 0;
  if (said++ < 40) REXLOG_INFO("backstage: the own move plays, not the room's throw (match frame {})", Rd32(base + kMatchFrames));
}
