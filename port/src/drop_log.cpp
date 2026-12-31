// WWE SmackDown vs. Raw 2011 - a player who drops out of an online match: the step at which the CPU takes him over, and the log (a test
// aid, SVR2011_TEST_DROP_LOG=1).
//
// The game makes him a CPU in the first step that finds him not connected (sub_828937E0). Its network layer marks him so on one agreed turn;
// that is the same step of the match on every game only if a turn is always one step. kTakeoverSteps makes it sure without that: he is
// taken over that many steps after his last input, and every game has the same inputs at the same steps. Until then he stands, as he does
// between his last input and the mark anyway. No message is needed. It can't help where the layer left the games with different last
// inputs: the log's sum of his last 32 tells that.
//
// The game's network layer (gss) counts the lockstep's turns itself - one turn is one input of every player - and ends a lost
// player's inputs on a turn of its own choosing (docs/ONLINE_VPS_PLAN.md 6.2). This writes down what it does, the same lines on
// every game, so two logs can be laid side by side:
//   drop: turn/frame lines every 300 frames   (turn minus frame must stay the same number on every game)
//   drop: layer ...                           (its state: 0 runs, 7 waits for an input, 16 agrees on a lost player's last turn)
//   drop: peer ...                            (a player's connection, the last turn it counts for him)
//   drop: last input / marked gone / CPU ...  (the last frame with an input of his, the frames of the "left" message and the takeover)
//
// The layer's transport is a fixed block at 0x82EE1650: +0 its state (7: a match), +4 the step in it, +68 / +70 the turn (low 15
// bits / the rest), +2784 how many players, +2940..+2946 the lowest and highest last turn anyone named for the lost players, +2952
// who named the highest; a player is 136 bytes from +608: +0 his number, +16 his connection (10 / 11 gone, 12 left), +28 his last
// turn, +56 bit 0 in the match, bit 1 gone for the lockstep.
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <string>

#include "drop_takeover.h"
#include "generated/default/svr2011_init.h"
#include "match_diag.h"
#include "net_sim.h"
#include "online_chat.h"

namespace {

constexpr uint32_t kTransport = 0x82EE1650, kNetObject = 0x82EDE914;

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

bool On() {
  static const bool on = [] { const char* v = std::getenv("SVR2011_TEST_DROP_LOG"); return v && *v && *v != '0'; }();
  return on;
}

uint32_t Turn(const uint8_t* base) { return Rd16(base + kTransport + 70) << 15 | Rd16(base + kTransport + 68); }

// "turn 1234, frame 1200, clock 1150"
std::string At(uint8_t* base) {
  const uint32_t obj = Rd32(base + kNetObject);
  return "turn " + std::to_string(Turn(base)) + ", frame " + (obj ? std::to_string(Rd32(base + obj + 2276)) : std::string("-")) + ", clock " +
         std::to_string(svr2011::MatchClock(base));
}

struct Peer {
  uint32_t state = 0, last_turn = 0, flags = 0;
  bool operator==(const Peer&) const = default;
};
struct Seen {
  uint32_t state = ~0u, step = ~0u, turns = 0, count = 0;
  std::array<Peer, 16> peers{};
  uint32_t frame = ~0u;
  std::array<uint32_t, 6> got{}, input_frame{}, left{};
} g_seen;  // (the game's network thread of the match only)

void Watch(uint8_t* base) {
  const uint8_t* t = base + kTransport;
  Seen& s = g_seen;
  const uint32_t state = Rd32(t), step = Rd32(t + 4);
  // (a missing input for a frame or two is every match's daily bread: the step 7 is said once it stands, below)
  static uint32_t stands = 0;
  stands = state == 7 && step == 7 ? std::min(stands + 1, 1000u) : 0;
  const bool waits = step == 7 && stands < 30;
  if ((state != s.state || step != s.step) && !waits) {
    REXLOG_INFO("drop: layer state {} step {} -> state {} step {} at {}", int32_t(s.state), int32_t(s.step), int32_t(state), int32_t(step), At(base));
    s.state = state, s.step = step;
  }
  if (state != 7 && state != ~0u) return;  // (no match)
  const uint32_t turns = Rd32(t + 2940) ^ Rd32(t + 2944) << 1;
  if (turns != s.turns) {
    s.turns = turns;
    REXLOG_INFO("drop: last turns named: lowest {}, highest {} by player {} at {}", Rd16(t + 2942) << 15 | Rd16(t + 2940),
                Rd16(t + 2946) << 15 | Rd16(t + 2944), t[2952], At(base));
  }
  const uint32_t count = std::min<uint32_t>(Rd32(t + 2784), 16);
  for (uint32_t k = 0; k < count; ++k) {
    const uint8_t* p = t + 608 + k * 136;
    const Peer now{Rd32(p + 16), Rd16(p + 28), Rd32(p + 56) & 3};
    if (now == s.peers[k]) continue;
    REXLOG_INFO("drop: peer {}{}: connection {}, last turn {}, {}{} at {}", p[0], p[0] == Rd32(t + 604) ? " (this game)" : "", now.state, now.last_turn,
                now.flags & 1 ? "in the match" : "not in the match", now.flags & 2 ? ", gone for the lockstep" : "", At(base));
    s.peers[k] = now;
  }
  const uint32_t obj = Rd32(base + kNetObject);
  if (!obj) return;
  const uint8_t* o = base + obj;
  const uint32_t frame = Rd32(o + 2276);
  if (frame == s.frame) return;
  if (frame < s.frame) s.got = {}, s.input_frame = {}, s.left = {};  // (a new match)
  s.frame = frame;
  for (uint32_t k = 0; k < std::min<uint32_t>(Rd32(o + 2236), 6); ++k) {
    const uint8_t* e = o + k * 72;
    const uint32_t got = Rd32(e + 44), left = Rd32(e + 32);
    if (got == 1) s.input_frame[k] = frame;
    if (got != 1 && s.got[k] == 1)
      REXLOG_INFO("drop: slot {}: last input at frame {}, none (got {}) at {}", Rd32(e + 4), s.input_frame[k], got, At(base));
    if (left != s.left[k]) REXLOG_INFO("drop: slot {}: marked as left ({}) by {}, his last input at frame {}", Rd32(e + 4), left, At(base), s.input_frame[k]);
    s.got[k] = got, s.left[k] = left;
  }
  if (frame % 300 == 0) REXLOG_INFO("drop: {}, turn - frame = {}", At(base), int32_t(Turn(base) - frame));
}

// Another player who has left the running match or is lost, once each: the step check has to know (online_chat.h). The layer is the ROYAL
// RUMBLE's too.
void TellGone(uint8_t* base) {
  static uint32_t told = 0;  // (a bit a player; the match's network thread only)
  const uint8_t* t = base + kTransport;
  if (Rd32(t) != 7) {
    told = 0;
    return;
  }
  const uint32_t count = std::min<uint32_t>(Rd32(t + 2784), 16);
  for (uint32_t k = 0; k < count; ++k) {
    const uint8_t* p = t + 608 + k * 136;
    const uint32_t connection = Rd32(p + 16);
    if (connection < 10 || connection > 12 || p[0] == Rd32(t + 604) || told >> k & 1) continue;
    told |= 1u << k;
    svr2011::OnlinePlayerGone(svr2011::MatchClock(base));
  }
}

// How many steps after his last input the CPU has him. 0: as the game does it. (Every game of a match needs the same: a constant of the
// version, no setting.) Test aid: SVR2011_TEST_DROP_STEPS=<n>, the same on all games.
constexpr uint32_t kTakeoverSteps = 0;
uint32_t TakeoverSteps() {
  static const uint32_t n = [] { const char* v = std::getenv("SVR2011_TEST_DROP_STEPS"); return v && *v ? uint32_t(std::atoi(v)) : kTakeoverSteps; }();
  return n;
}
struct Entry {
  uint32_t without = 0;  // (steps since his last input)
  uint32_t inputs = 0;   // (how many he gave)
  std::array<uint32_t, 32> last{};
  bool told = false;
};
struct Inputs {
  uint32_t net = 0, frame = 0;
  std::array<Entry, 6> entries{};
} g_inputs;  // (the match's thread only)

}  // namespace

namespace svr2011 {

void DropInputsTaken(const uint8_t* base, uint32_t net) {
  const uint8_t* o = base + net;
  const uint32_t frame = Rd32(o + 2276);
  if (net != g_inputs.net || frame < g_inputs.frame) g_inputs = {net};  // (a new match)
  g_inputs.frame = frame;
  for (uint32_t k = 0; k < std::min<uint32_t>(Rd32(o + 2236), 6); ++k) {
    Entry& e = g_inputs.entries[k];
    if (Rd32(o + k * 72 + 44) == 1) e.last[e.inputs++ % e.last.size()] = Rd32(o + k * 72 + 52), e.without = 0;
    else ++e.without;
  }
}

}  // namespace svr2011

REX_EXTERN(__imp__sub_8288D468);
REX_HOOK_RAW(sub_8288D468) {  // (is player r4 connected?)
  const uint32_t from = uint32_t(ctx.lr), k = ctx.r4.u32;
  __imp__sub_8288D468(ctx, base);
  if (from != 0x82893868 || ctx.r3.u32 || k >= 6) return;  // (the lockstep's tail, before it gives a player to the CPU: asked once a step until it has)
  Entry& e = g_inputs.entries[k];
  const uint32_t wanted = TakeoverSteps();
  if (e.without < wanted) {
    ctx.r3.u64 = 1;
    return;
  }
  if (e.told) return;
  e.told = true;
  uint32_t sum = 2166136261u;
  for (uint32_t i = 0; i < e.last.size(); ++i) sum = (sum ^ e.last[(e.inputs + i) % e.last.size()]) * 16777619u;
  REXLOG_INFO("online: player {} has left - the CPU takes him over {} steps after his last input (wanted {}; {} inputs, the last 32: {:08X}) at {}", k + 1, e.without,
              wanted, e.inputs, sum, At(base));
  if (wanted && e.without > wanted) REXLOG_WARN("online: the CPU takes player {} over later than the {} steps wanted: the games may differ", k + 1, wanted);
}

REX_EXTERN(__imp__sub_829B43C8);
REX_HOOK_RAW(sub_829B43C8) {  // (the layer's update: once a frame, also while the match stands)
  svr2011::NetMatchClock(svr2011::MatchClock(base));  // (net_sim.h: a test's held-back player)
  __imp__sub_829B43C8(ctx, base);
  TellGone(base);
  if (On()) Watch(base);
}

// The lost player's inputs that only some of the others got (original bug, 30 Dec 2026: three games, the last packets of the one who dropped
// reached one of the two left; both stood for good at "Attempting to restore the connection"). Whoever has the highest last turn sends the
// others what they lack (sub_829CC4D8), each input as a packet as if from the lost player: the layer's mark "GSMM", the header, the input. Its
// connections (kind 17) want two bytes in front, the length without them. Everywhere else the packet is built two bytes on, but here it stands
// at the buffer's start and the length is written over the first half of the mark: the others throw it away as foreign, wait for the input,
// and he waits for theirs. So the packet is moved up behind its length and the mark made whole again before it goes out.
REX_EXTERN(__imp__sub_829CBCE8);
REX_HOOK_RAW(sub_829CBCE8) {  // (sends to every player still there: r4 the packet, r5 its length)
  // (test aid SVR2011_TEST_NO_PASS_ON=1: as the game does it, so the wait never ends by itself - net_stats.cpp then ends the match)
  static const bool as_before = [] { const char* v = std::getenv("SVR2011_TEST_NO_PASS_ON"); return v && *v == '1'; }();
  if (!as_before && uint32_t(ctx.lr) == 0x829CC828 && ctx.r4.u32 && ctx.r5.u32 >= 8) {
    uint8_t* p = base + ctx.r4.u32;
    const uint32_t length = Rd16(p);
    if (length + 2 == ctx.r5.u32 && p[2] == 0x4D && p[3] == 0x4D) {
      std::memmove(p + 4, p + 2, length - 2);
      p[2] = 0x47, p[3] = 0x53;
      REXLOG_INFO("online: a lost player's input that others lack is passed on: player {}, turn {}", (p[7] & 31) + 1, length >= 11 ? Rd16(p + 11) : 0);
    }
  }
  __imp__sub_829CBCE8(ctx, base);
}

REX_EXTERN(__imp__sub_829B8E88);
REX_HOOK_RAW(sub_829B8E88) {  // (starts agreeing on the last turn with the others)
  if (On()) REXLOG_INFO("drop: a player went silent for the timeout: asks the others for the last turn at {}", At(base));
  __imp__sub_829B8E88(ctx, base);
  if (On()) REXLOG_INFO("drop: asked ({})", ctx.r3.u32);
}

REX_EXTERN(__imp__sub_82892A48);
REX_HOOK_RAW(sub_82892A48) {  // ("%s has left and will be replaced by AI": r4 the player's index)
  if (On()) REXLOG_INFO("drop: the \"has left\" message for player {} at {}", ctx.r4.u32, At(base));
  __imp__sub_82892A48(ctx, base);
}

REX_EXTERN(__imp__sub_828DB6B0);
REX_HOOK_RAW(sub_828DB6B0) {  // (a character's AI on / off)
  if (On() && uint32_t(ctx.lr) >= 0x828937E0 && uint32_t(ctx.lr) < 0x828938D0)  // (from the lockstep's tail: a lost player's)
    REXLOG_INFO("drop: the CPU takes over (AI object {:08X}) at {}", ctx.r3.u32, At(base));
  __imp__sub_828DB6B0(ctx, base);
}
