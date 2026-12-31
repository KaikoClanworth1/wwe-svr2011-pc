// WWE SmackDown vs. Raw 2011 - I QUIT (ONE ON ONE -> MORE MATCHES).
//
// Based on Chanakya's match tools: the question, its numbers (reach, waits, how the pressure rises), the motions and
// what makes the asker the winner are from there.
//
// The match is the game's SUBMISSION one (rule 0x43: only a give up wins) without disqualification, count-out and rope
// breaks (IQuitLive); its own submission holds work as always. On top, a wrestler standing by an opponent who is down
// can have the referee ask, when free to act (Free): a player with the pin button (B - no pin then), a CPU once the opponent has been down
// 2.5 s. While he asks, the referee kneels by the one who is down (motion 203, his submission check), who stays down;
// the asker stands (20500). The pressure rises: a player holds out by mashing A / B / X / Y, a CPU gives in more readily
// with every question. At the top they quit - the lost byte (+447) and who by (+448), the game's own end of a match;
// 6 s held out is a NO, and nobody asks again for 12 s.
//
// The question stops at once, with no answer, when the match is over, when either of the two is beaten, out of the ring
// or knocked out of their place, or when somebody else comes into the match (a run-in). Nothing is held after that:
// the motions are only played again while it goes on.
//
// Time is the match's frame count (0x82E3CD0C): a pause stops it, a REMATCH starts over. A CPU's answer comes from that
// count too, not from chance outside the game: a recorded match plays back the same. Offline only.
// Test aids: SVR2011_TEST_MODE=iquit, SVR2011_TEST_IQUIT_ASK=1 (a CPU asks at once, from any distance),
// SVR2011_TEST_IQUIT_ANSWER=no,yes (a CPU's answers to a match's questions in turn, the last one for all after),
// SVR2011_TEST_IQUIT_LOG=1 (once a second while somebody is down: who isn't free to ask, and why).
#include "iquit.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include <imgui.h>

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

#include "../modmaker/svrfmt/bytes.h"
#include "frame_rate.h"
#include "generated/default/svr2011_init.h"
#include "match_hud.h"
#include "match_tools.h"
#include "pad_types.h"
#include "report_page.h"
#include "util.h"

namespace {

using svr2011::NowMs;
using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;

constexpr uint32_t kChars = 0x82E3CC50, kFrames = 0x82E3CD0C, kMatchOver = 0x82E3DE00 + 288;
constexpr uint32_t kPartner = 96, kMotion = 212, kPlace = 288, kArea = 444, kState = 446, kLost = 447, kBeatenBy = 448,
                   kPort = 1152, kPerson = 1156, kRunning = 1286, kTeam = 1800, kTarget = 2224;
constexpr uint32_t kPlaces[] = {kPlace, 0xF90, 0xFD0};  // (x, y, z and its two copies)
constexpr uint32_t kPeople = 6, kReferee = 6;
constexpr uint32_t kStand = 20500, kAsking = 203;
constexpr float kReach = 45.f, kRefX = 13.f, kRefZ = 5.f;  // (the ring is about 100 across)
constexpr uint32_t kCpuWait = 150, kAskTime = 360, kCooldown = 720, kReplay = 18;  // frames
constexpr int64_t kAnswerTime = 3500, kFresh = 250;                                // ms
constexpr uint16_t kFace = 0xF000, kB = 0x2000, kKeep = 0x0030;                     // (kKeep: START, BACK)

bool Lying(uint32_t m) { return m >= 430 && m <= 448; }  // (match_box.cpp)

// On their feet and free to act, as the climb into the crowd asks (crowd_fight.cpp): standing (0, 20), the stance with
// or without a weapon and walking (20400, 20500), not running (+1286), not in a pair's motion (+96 the partner). An
// attack, a taunt, a climb and a pick-up have motions of their own.
bool Free(const uint8_t* base, uint32_t c) {
  const uint32_t m = Rd32(base + c + kMotion);
  return (m == 0 || m == 20 || m == 20400 || m == kStand) && !base[c + kRunning] && !Rd32(base + c + kPartner);
}

std::atomic<bool> g_on{false};

// What each player's controller does now (set by the world update, for IQuitPad).
enum PadMode { kPlay, kMayAsk, kHoldsOut, kAsks };
std::atomic<int> g_pad_mode[svr2011::kMaxPlayers] = {};
std::atomic<int64_t> g_pad_at{0};  // ms: the last world update
std::atomic<bool> g_ask[svr2011::kMaxPlayers] = {};
std::atomic<int> g_presses{0};

// The question (the world update's thread).
struct Ask {
  bool on = false;
  uint32_t asker = 0, down = 0;  // (the match's people, 0-5)
  uint32_t from = 0, motion = 0, active = 0;
  bool quits = false;
};
Ask g_now;
uint32_t g_asks[kPeople] = {}, g_down_since[kPeople] = {};
uint32_t g_quiet_until = 0, g_last_frame = 0;
// The two of the question (0: none), for the control's hook: they begin nothing while it goes on (IQuitHolds).
std::atomic<uint32_t> g_held[2] = {};
int g_modes[svr2011::kMaxPlayers] = {};  // (this update's PadModes, given to the pads at its end)
bool g_done = false;

// For the overlay.
std::atomic<float> g_pressure{-1.f};  // (below 0: nobody is asked)
std::atomic<int> g_answer{0};         // 1 I QUIT, 2 NO
std::atomic<int64_t> g_answer_at{0};  // ms

void Reset() {
  g_now = Ask();
  std::fill(std::begin(g_asks), std::end(g_asks), 0u);
  std::fill(std::begin(g_down_since), std::end(g_down_since), 0u);
  g_quiet_until = 0;
  g_done = false;
  g_pressure = -1.f;
  g_answer = 0;
  for (auto& a : g_ask) a = false;
  for (auto& m : g_pad_mode) m = kPlay;
  for (auto& h : g_held) h = 0u;
}

uint32_t Person(uint8_t* base, uint32_t i) { return Rd32(base + kChars + i * 4); }
bool InIt(uint8_t* base, uint32_t c) { return c && !base[c + kState] && !base[c + kLost] && !base[c + kArea]; }
// The people in the match now, a bit each (+446 0: not waiting to come in).
uint32_t Active(uint8_t* base) {
  uint32_t bits = 0;
  for (uint32_t i = 0; i < kPeople; ++i)
    if (const uint32_t c = Person(base, i); c && !base[c + kState]) bits |= 1u << i;
  return bits;
}
// The local player with this wrestler (-1: the CPU's).
int PlayerOf(uint8_t* base, uint32_t c) {
  const uint32_t port = c ? Rd32(base + c + kPort) : ~0u;
  return port < svr2011::kMaxPlayers ? int(port) : -1;
}
void Play(PPCContext& ctx, uint8_t* base, uint32_t c, uint32_t motion) {
  PPCContext k = ctx;
  k.r3.u64 = c, k.r4.u64 = motion;
  sub_82397228(k, base);
}
// A number 0..1 for a CPU's answer, from the match itself.
float Draw(uint32_t frame, uint32_t asks) {
  uint32_t x = frame * 0x9E3779B1u ^ (asks + 1) * 0x85EBCA6Bu;
  x ^= x >> 15, x *= 0x2C1B3C6Du, x ^= x >> 12, x *= 0x297A2D39u, x ^= x >> 15;
  return float(x >> 8) / float(1u << 24);
}

void Stop(uint32_t frame, const char* why) {
  g_now.on = false;
  g_pressure = -1.f;
  g_quiet_until = frame + kCooldown;
  REXLOG_INFO("i quit: the question stops - {}", why);
}

void Start(PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t asker, uint32_t down) {
  const uint32_t d = Person(base, down);
  g_now = Ask{true, asker, down, frame, Rd32(base + d + kMotion), Active(base), false};
  uint32_t before = 0;
  for (uint32_t n : g_asks) before += n;
  const uint32_t asks = g_asks[down]++;
  g_now.quits = Draw(frame, asks) < std::min(0.8f, 0.15f + 0.2f * float(asks));  // (a CPU: more readily each time)
  if (static const std::string answers = svr2011::Env("SVR2011_TEST_IQUIT_ANSWER"); !answers.empty()) {
    size_t at = 0;
    for (size_t next; before && (next = answers.find(',', at)) != std::string::npos; --before) at = next + 1;
    g_now.quits = answers[at] == 'y';
  }
  g_presses = 0;
  g_answer = 0;
  g_pressure = 0.1f;
  Play(ctx, base, Person(base, asker), kStand);
  REXLOG_INFO("i quit: person {} has person {} asked (question {})", asker, down, asks + 1);
}

// The question goes on: the three of them kept in place, the pressure, the answer.
void Step(PPCContext& ctx, uint8_t* base, uint32_t frame) {
  const uint32_t a = Person(base, g_now.asker), d = Person(base, g_now.down), ref = Person(base, kReferee);
  if (!InIt(base, a) || !InIt(base, d)) return Stop(frame, "one of the two is out of the ring, or out of the match");
  if (Active(base) & ~g_now.active) return Stop(frame, "somebody came into the match");
  if (Lying(Rd32(base + a + kMotion))) return Stop(frame, "the asker is down");
  // (a hold or a move of two that began all the same is the game's to finish: 20500 played into a submission hold left the
  // hold's own update - which takes 20500 to 21499 for its motions, sub_82219830 - without its man: a crash)
  if (Rd32(base + a + kPartner) || Rd32(base + d + kPartner)) return Stop(frame, "a move of two has begun");
  const uint32_t t = frame - g_now.from;
  if (Rd32(base + d + kMotion) != g_now.motion) Play(ctx, base, d, g_now.motion);  // (his get-up starts at once)
  const bool ref_here = ref && !base[ref + kArea] && !Lying(Rd32(base + ref + kMotion));
  if (ref_here)
    for (uint32_t o : kPlaces)
      WrF(base + ref + o, RdF(base + d + kPlace) + kRefX), WrF(base + ref + o + 8, RdF(base + d + kPlace + 8) + kRefZ);
  if (t % kReplay == 0) {
    if (Rd32(base + a + kMotion) != kStand) Play(ctx, base, a, kStand);
    if (ref_here && Rd32(base + ref + kMotion) != kAsking) Play(ctx, base, ref, kAsking);
  }
  const float s = float(t) / 60.f;
  float p = PlayerOf(base, d) >= 0 ? 0.1f + s * 0.24f - float(g_presses.load()) * 0.07f  // (about 4 presses a second)
            : g_now.quits          ? 0.1f + s * 0.2f
                                   : 0.1f + 0.55f * std::sin(std::min(s, 6.f) / 6.f * 3.14159f);
  p = std::max(p, 0.f);
  g_pressure = std::min(p, 1.f);
  if (p >= 1.f) {
    // (the game gives a give up to the partner of the one who gives in: the asker, both ways)
    Wr32(base + d + kPartner, a), Wr32(base + a + kPartner, d), Wr32(base + d + kTarget, a), Wr32(base + a + kTarget, d);
    base[d + kLost] = 1;
    base[d + kBeatenBy] = uint8_t(Rd32(base + a + kPerson));
    g_now.on = false, g_done = true;
    g_pressure = -1.f;
    g_answer_at = NowMs(), g_answer = 1;
    REXLOG_INFO("i quit: person {} quits - person {} wins", g_now.down, g_now.asker);
  } else if (t >= kAskTime) {
    g_answer_at = NowMs(), g_answer = 2;
    Stop(frame, "the answer is NO");
  }
}

// Nobody is asked: who may.
void Look(PPCContext& ctx, uint8_t* base, uint32_t frame) {
  static const bool eager = svr2011::EnvFlag("SVR2011_TEST_IQUIT_ASK"), log = svr2011::EnvFlag("SVR2011_TEST_IQUIT_LOG");
  if (frame < g_quiet_until) return;
  for (uint32_t i = 0; i < kPeople; ++i) {
    const uint32_t a = Person(base, i);
    if (!InIt(base, a)) continue;
    if (!Free(base, a)) {  // (B stays the game's in any other state)
      if (log && frame % 60 == 0 && std::any_of(std::begin(g_down_since), std::end(g_down_since), [](uint32_t s) { return s != 0; }))
        REXLOG_INFO("i quit: person {} isn't free - motion {}, running {}, partner {:08X} (its motion {})", i,
                    Rd32(base + a + kMotion), base[a + kRunning], Rd32(base + a + kPartner),
                    Rd32(base + a + kPartner) ? Rd32(base + Rd32(base + a + kPartner) + kMotion) : 0);
      continue;
    }
    for (uint32_t j = 0; j < kPeople; ++j) {
      const uint32_t d = Person(base, j);
      if (j == i || !InIt(base, d) || !g_down_since[j] || Rd32(base + d + kTeam) == Rd32(base + a + kTeam) || Rd32(base + d + kPartner)) continue;
      const float dx = RdF(base + a + kPlace) - RdF(base + d + kPlace), dz = RdF(base + a + kPlace + 8) - RdF(base + d + kPlace + 8);
      if (dx * dx + dz * dz > kReach * kReach && !eager) continue;
      const int player = PlayerOf(base, a);
      if (player >= 0) {
        g_modes[player] = kMayAsk;
        if (!g_ask[player].exchange(false)) continue;
      } else if (frame - g_down_since[j] < kCpuWait && !eager) {
        continue;
      }
      Start(ctx, base, frame, i, j);
      return;
    }
  }
}

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_on.load() || !svr2011::InMatch()) return;
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    // (the match's clock stops at its end: the answer goes by its own time)
    const int64_t t = NowMs() - g_answer_at.load();
    if (const int answer = g_answer.load(); answer && t < kAnswerTime)
      svr2011::DrawHudBanner(w, h, answer == 1 ? "I QUIT!" : "NO!", answer == 1 ? "THE MATCH IS OVER" : "THE MATCH GOES ON",
                             float(t) / float(kAnswerTime));
    if (!svr2011::MatchHudVisible() || NowMs() - g_pad_at.load() > kFresh) return;
    std::string mash, ask;
    for (uint32_t p = 0; p < svr2011::kMaxPlayers; ++p) {
      const int mode = g_pad_mode[p].load();
      const auto b = [&](char c) { return svr2011::ButtonName(p, c); };
      if (mode == kHoldsOut) mash = "MASH " + b('A') + " / " + b('B') + " / " + b('X') + " / " + b('Y') + " TO HOLD OUT";
      if (mode == kMayAsk && ask.empty()) ask = b('B');
    }
    if (const float p = g_pressure.load(); p >= 0.f)
      svr2011::DrawHudMeter(w, h, "DO YOU QUIT?", p, mash);
    else if (!ask.empty())
      svr2011::DrawHudPanel(w, h, ask, "DO YOU QUIT?");
  }
};

}  // namespace

namespace svr2011 {

void InstallIQuitOverlay(rex::ui::ImGuiDrawer* drawer) { new Overlay(drawer); }

void IQuitSetup(bool on) {
  g_on = on;
  g_last_frame = 0;
  Reset();
  if (on) REXLOG_INFO("i quit: on");
}

void IQuitLive(uint8_t* live) {
  if (!g_on.load()) return;
  // (+3 rope breaks, +5 count-out, +10, +27 disqualification - as Extreme Rules' bytes: match_types.cpp sub_828C48E8)
  live[3] = 0, live[5] = 0, live[10] = 0, live[27] = 0;
}

void IQuitUpdate(PPCContext& ctx, uint8_t* base) {
  if (!g_on.load()) return;
  const int32_t clock = int32_t(Rd32(base + kFrames));
  if (!InMatch() || clock <= 0) {
    g_now.on = false;
    g_pressure = -1.f;
    for (auto& h : g_held) h = 0u;
    return;
  }
  const uint32_t frame = uint32_t(clock);
  if (frame < g_last_frame) Reset();  // (a REMATCH)
  if (frame == g_last_frame) return;  // (the match's time stands still: a finisher's camera, the end)
  g_last_frame = frame;
  std::fill(std::begin(g_modes), std::end(g_modes), int(kPlay));
  for (uint32_t i = 0; i < kPeople; ++i) {
    const uint32_t c = Person(base, i);
    if (!c || !Lying(Rd32(base + c + kMotion))) g_down_since[i] = 0;
    else if (!g_down_since[i]) g_down_since[i] = frame;
  }
  if (Rd32(base + kMatchOver) && !g_done) {
    if (g_now.on) Stop(frame, "the match is over");
    g_done = true;
  }
  if (!g_done) {
    if (g_now.on) Step(ctx, base, frame);
    else Look(ctx, base, frame);
  }
  if (g_now.on) {
    if (const int p = PlayerOf(base, Person(base, g_now.asker)); p >= 0) g_modes[p] = kAsks;
    if (const int p = PlayerOf(base, Person(base, g_now.down)); p >= 0) g_modes[p] = kHoldsOut;
  }
  g_held[0] = g_now.on ? Person(base, g_now.asker) : 0u;
  g_held[1] = g_now.on ? Person(base, g_now.down) : 0u;
  for (uint32_t p = 0; p < kMaxPlayers; ++p) {
    g_pad_mode[p] = g_modes[p];
    if (g_modes[p] != kMayAsk) g_ask[p] = false;
  }
  g_pad_at = NowMs();
}

bool IQuitHolds(uint32_t fighter) { return fighter && (g_held[0] == fighter || g_held[1] == fighter); }

bool IQuitPad(uint8_t* base, uint32_t user, uint8_t* state) {
  if (!g_on.load() || user >= kMaxPlayers) return false;
  static uint16_t last[kMaxPlayers] = {}, held[kMaxPlayers] = {};  // (held: kept from the game until let go)
  const uint16_t buttons = uint16_t(state[4] << 8 | state[5]), pressed = buttons & ~last[user];
  last[user] = buttons;
  held[user] &= buttons;
  const int mode = NowMs() - g_pad_at.load() < kFresh && !PauseMenuUp(base) ? g_pad_mode[user].load() : kPlay;
  if (mode == kMayAsk) {
    if (pressed & kB) g_ask[user] = true;
    held[user] |= pressed & kB;  // (one held from before - a whip - stays the game's)
  } else if (mode == kHoldsOut || mode == kAsks) {
    if (mode == kHoldsOut)
      for (uint16_t b = 0x1000; b; b = uint16_t(b << 1))
        if (pressed & kFace & b) ++g_presses;
    held[user] |= buttons & ~kKeep;
    std::memset(state + 6, 0, 10);  // (the triggers and sticks)
  }
  if (mode == kPlay && !held[user]) return false;
  const uint16_t out = buttons & ~held[user];
  state[4] = uint8_t(out >> 8), state[5] = uint8_t(out);
  return true;
}

}  // namespace svr2011
