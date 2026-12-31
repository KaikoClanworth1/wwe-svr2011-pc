// WWE SmackDown vs. Raw 2011 - a smarter CPU (cpu_smart.h, docs/CPU_AI.md).
//
// The CPU's AI is data (com.pac): state machines whose states are percentage picks (type 3), condition branches
// (4), go-chances (5) and actions (10+). The game runs a machine in sub_828526E0 (its +0: the machine's first
// state, 32 bytes each - +0 the name id, +4 four slots of (type, a, b), +28 four next-state numbers). For that
// call, a machine of a known class (cpu_smart_machines.inc) has its chances rewritten by the levers, and put back
// after: the game's files and its other readers never see a change, and every roll is still the game's own draw
// from its own table - only the number it is compared with differs. So a match's rolls stay in step online, where
// every game uses the host's levers (session property 0x1000F007).
//
// Also here: the CPU's kick-out (its fail chance by damage, pins so far and difficulty: com.pac AIE/CMN table 23,
// read by sub_82814F20 for sub_82821398's roll), the reversal charge of a kind of attack the opponent repeats, and
// a CPU's momentum gain.
#include "cpu_smart.h"

#include "backstage_access.h"
#include "backstage_normal.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "graphics_page.h"
#include "p2p.h"

#include "generated/default/svr2011_init.h"

REXCVAR_DEFINE_INT32(cpu_ai_aggression, -1, "Gameplay", "The CPU attacks more and taunts less, 0-10 (0 the game's own, -1 AUTO: by difficulty)");
REXCVAR_DEFINE_INT32(cpu_ai_moves, -1, "Gameplay", "The CPU varies its attacks: strong grapples, combos, corner moves, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_ai_finishers, -1, "Gameplay", "The CPU sets up and reaches its signature / finisher, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_ai_pins, -1, "Gameplay", "The CPU pins a hurt opponent, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_ai_kickouts, -1, "Gameplay", "The CPU kicks out of pins, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_ai_weapons, -1, "Gameplay", "The CPU fetches weapons, ladders and tables, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_ai_ringout, -1, "Gameplay", "The CPU follows an opponent out of the ring, 0-10 (-1 AUTO)");
REXCVAR_DEFINE_INT32(cpu_pin_bar, 0, "Gameplay", "Your pin kick-out zone shrinks faster with the damage you have taken, 0-10 (0 the game's own)");
REXCVAR_DEFINE_INT32(cpu_ai_reads, -1, "Gameplay", "The CPU reverses a kind of attack the opponent repeats, 0-10 (-1 AUTO)");

namespace svr2011 {
namespace {

constexpr uint32_t kProperty = 0x1000F007;  // the host's SmartTuning (Pack)
constexpr uint32_t kPinBarProperty = 0x1000F008;  // the host's PIN BAR BY DAMAGE (0-10)
// The kick-out lever by the pinned CPU's damage (white, yellow, orange, red): how much of "stays down" a lever
// step takes away. A badly hurt CPU stays down as the game has it (report 0b9b1a).
constexpr double kKickByDamage[4] = {0.10, 0.08, 0.04, 0.0};
constexpr uint32_t kGame = 0x82E3DE00, kDifficulty = 10342;
constexpr uint32_t kMatchFrames = 0x82E3CD0C;
constexpr double kEarlyKickFrames = 15 * 60;                       // the kick-out lever's early match: lever x 15 s,
constexpr double kEarlyKickFloor = 60 * 60;                        // a minute at least; the chance grows as time squared
constexpr int kGraceFrames = 60 * 60, kGraceLeverFrames = 90;      // no special moves for 60 s - the lever x 1.5 s
constexpr const char* kCvars[kSmartLevers] = {"cpu_ai_aggression", "cpu_ai_moves",   "cpu_ai_finishers", "cpu_ai_pins",
                                              "cpu_ai_kickouts",   "cpu_ai_weapons", "cpu_ai_ringout",   "cpu_ai_reads"};

int& Lever(SmartTuning& t, int i) {
  int* const v[kSmartLevers] = {&t.aggression, &t.moves, &t.finishers, &t.pins, &t.kickouts, &t.weapons, &t.ringout, &t.reads};
  return *v[i];
}
int Lever(const SmartTuning& t, int i) { return Lever(const_cast<SmartTuning&>(t), i); }

// (the property: 4 bits a lever, 0xF AUTO)
uint32_t Pack(const SmartTuning& t) {
  uint32_t v = 0;
  for (int i = 0; i < kSmartLevers; ++i) {
    const int l = Lever(t, i);
    v |= (l < 0 ? 0xFu : uint32_t(std::clamp(l, 0, 10))) << (i * 4);
  }
  return v;
}
SmartTuning Unpack(uint32_t v) {
  SmartTuning t;
  for (int i = 0; i < kSmartLevers; ++i) {
    const uint32_t b = (v >> (i * 4)) & 15;
    Lever(t, i) = b > 10 ? -1 : int(b);
  }
  return t;
}

std::atomic<uint32_t> g_local{0xFFFFFFFFu};  // (packed)
std::atomic<int> g_pin_bar{0};               // this game's PIN BAR BY DAMAGE
std::atomic<int> g_level{1};                 // the match's difficulty as the game uses it (the machine hook keeps it)

void Publish() {
  P2PSetHostProperty(kProperty, g_local.load());
  P2PSetHostProperty(kPinBarProperty, uint32_t(g_pin_bar.load()));
}

void Load() {
  static const bool done = [] {
    SmartTuning t;
    for (int i = 0; i < kSmartLevers; ++i) Lever(t, i) = std::clamp(rex::cvar::Query<int32_t>(kCvars[i]), -1, 10);
    g_local = Pack(t);
    g_pin_bar = std::clamp(rex::cvar::Query<int32_t>("cpu_pin_bar"), 0, 10);
    Publish();
    if (g_pin_bar) REXLOG_INFO("[svr2011] PIN BAR BY DAMAGE: {}", g_pin_bar.load());
    if (t != SmartTuning{})
      REXLOG_INFO("[svr2011] CPU AI: aggression {}, moves {}, finishers {}, pins {}, kick-outs {}, weapons {}, ring-out {}, "
                  "reads {} (-1 AUTO, 0 the game's own)", t.aggression, t.moves, t.finishers, t.pins, t.kickouts, t.weapons,
                  t.ringout, t.reads);
    return true;
  }();
  (void)done;
}

bool Log() {
  static const bool on = std::getenv("SVR2011_TEST_SMART_LOG") != nullptr;
  return on;
}
// Test aid: SVR2011_TEST_SMART_PERSONS=<person>[,<person>...] - only those wrestlers' AIs get the levers (the others
// play the game's own AI: new against old in one match).
int PersonMask() {
  static const int mask = [] {
    const char* v = std::getenv("SVR2011_TEST_SMART_PERSONS");
    if (!v || !*v) return -1;
    int m = 0;
    for (const char* p = v; *p; ++p)
      if (*p >= '0' && *p <= '7') m |= 1 << (*p - '0');
    return m;
  }();
  return mask;
}

uint32_t R32(const uint8_t* base, uint32_t a) {
  const uint8_t* p = base + a;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint32_t R16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
void W16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
float RF(const uint8_t* base, uint32_t a) {
  const uint32_t v = R32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void WF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  uint8_t* p = base + a;
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}
bool Ptr(uint32_t p) { return p >= 0x40000000u && p < 0xF0000000u && !(p & 3); }

// The difficulty as the game's AI uses it: its DIFFICULTY in a single-player match (the mode block sub_82573F18
// returns - *0x82E3DDFC + 8696 - has 0 at +4), else NORMAL.
int MatchLevel(const uint8_t* base) {
  const uint32_t root = R32(base, 0x82E3DDFC);
  if (!Ptr(root)) return 1;
  const int level = R32(base, root + 8696 + 4) == 0 ? int(int8_t(base[kGame + kDifficulty])) : 1;
  return level >= 0 && level <= 3 ? level : 1;
}

// The AI being thought for on this thread (sub_827F0F70's object: its +0 the AI, whose +0 is the character).
thread_local int t_person = -1;
thread_local int t_kick = 0;  // (inside the kick-out roll: the lever)

int PersonOfCharacter(const uint8_t* base, uint32_t ch) {
  if (!Ptr(ch)) return -1;
  const uint32_t p = R32(base, ch + 1156);
  return p < 8 ? int(p) : -1;
}

// The levers for a wrestler's AI (person -1: not known - everyone's).
SmartTuning For(int person) {
  const int mask = PersonMask();
  if (mask >= 0 && (person < 0 || !(mask >> person & 1))) return kSmartStock;
  if (person > 5) return kSmartStock;  // (the referee, the announcers)
  return EffectiveSmartTuning(g_level.load());
}

// ---- the machines

enum Class : uint8_t { kNone, kAttack, kSetup, kRingOut, kWeapon };
const std::unordered_map<uint32_t, Class>& Classes() {
  static const std::unordered_map<uint32_t, Class> map = {
#include "cpu_smart_machines.inc"
  };
  return map;
}

constexpr uint32_t kState = 32, kMaxStates = 64;
struct State {
  uint8_t* p;
  uint32_t type(int k) const { return R16(p + 4 + k * 6); }
  uint32_t a(int k) const { return R16(p + 6 + k * 6); }
  uint32_t next(int k) const { return p[28 + k]; }
  bool used(int k) const { return type(k) || a(k) || R16(p + 8 + k * 6); }
  void set_a(int k, uint32_t v) { W16(p + 6 + k * 6, v); }
};
enum Kind { kOther, kEmote, kTaunt, kSelectEmote, kCentre, kGoOut, kPinCheck, kLevel };

struct Machine {
  uint32_t name = 0, states = 0;
  std::vector<uint8_t> own, changed;  // the game's bytes, and the levers'
  SmartTuning tuning{-2, 0, 0, 0, 0, 0, 0, 0};
  int changes = 0;
};
std::mutex g_mutex;
std::unordered_map<uint32_t, Machine> g_machines;  // by the first state's address

// The states a machine reaches from its first one: how many there are (the highest reached + 1), 0 when a number
// leaves the limit (not a machine).
uint32_t Reach(uint8_t* first) {
  bool seen[kMaxStates] = {true};
  uint32_t stack[kMaxStates] = {0}, top = 1, count = 1;
  while (top) {
    State s{first + stack[--top] * kState};
    for (int k = 0; k < 4; ++k) {
      if (!s.used(k) && !s.next(k)) continue;
      const uint32_t n = s.next(k);
      if (n >= kMaxStates) return 0;
      if (!seen[n]) seen[n] = true, stack[top++] = n, count = std::max(count, n + 1);
    }
  }
  return count;
}

Kind KindOf(uint8_t* bytes, uint32_t states, uint32_t i, int depth = 0) {
  if (i >= states) return kOther;
  State s{bytes + i * kState};
  const uint32_t t0 = s.type(0);
  if (t0 == 13) return kTaunt;
  if (t0 == 195) return kCentre;
  if (t0 == 196 || t0 == 181 || t0 == 253) return kGoOut;
  if (t0 == 4 && s.a(0) >= 192 && s.a(0) <= 197) return kPinCheck;
  if (t0 == 4 && s.a(0) == 200) return kLevel;
  bool any = false, all8 = true, all3 = true, emotes = true;
  for (int k = 0; k < 4; ++k) {
    if (!s.used(k)) continue;
    any = true;
    if (s.type(k) != 8) all8 = false;
    if (s.type(k) != 3) all3 = false;
    else if (depth || KindOf(bytes, states, s.next(k), 1) != kEmote) emotes = false;
  }
  if (any && all8) return kEmote;
  if (any && all3 && emotes) return kSelectEmote;
  return kOther;
}

// A percentage pick's chances moved: `share` of the favoured slots' total as asked, the others scaled to keep the
// sum. Whole numbers; the rounding's rest goes to the largest favoured slot.
void SetPick(State s, const std::array<double, 4>& w, int total) {
  int sum = 0, big = -1;
  std::array<int, 4> v{};
  for (int k = 0; k < 4; ++k) {
    if (s.type(k) != 3) continue;
    v[k] = std::clamp(int(std::lround(w[k])), 0, 100);
    sum += v[k];
    if (big < 0 || v[k] > v[big]) big = k;
  }
  if (big < 0) return;
  v[big] = std::clamp(v[big] + total - sum, 0, 100);
  for (int k = 0; k < 4; ++k)
    if (s.type(k) == 3) s.set_a(k, uint32_t(v[k]));
}

int Transform(Machine& m, Class cls, const SmartTuning& t) {
  m.changed = m.own;
  uint8_t* own = m.own.data();
  int changes = 0;
  std::vector<bool> level_step(m.states, false);
  for (uint32_t i = 0; i < m.states; ++i)
    if (KindOf(own, m.states, i) == kLevel) {
      State s{own + i * kState};
      for (int k = 0; k < 4; ++k)
        if (s.type(k) == 4 && s.next(k) < m.states) level_step[s.next(k)] = true;
    }
  for (uint32_t i = 0; i < m.states; ++i) {
    State o{own + i * kState}, s{m.changed.data() + i * kState};
    const uint32_t t0 = o.type(0);
    if (t0 == 5) {  // a go-chance
      const int a = int(o.a(0));
      int b = a;
      const Kind after = KindOf(own, m.states, o.next(0));
      if (cls == kAttack && after == kPinCheck) {
        if (a < 80) b = a + (80 - a) * t.pins / 10;
      } else if (cls == kAttack && a > 0 && a < 100) {
        b = a + int(std::lround((100 - a) * t.aggression * 0.09));
      } else if (cls == kSetup && level_step[i]) {
        b = a + int(std::lround((100 - a) * t.finishers * 0.08));
      } else if (cls == kWeapon && a > 0 && a < 50) {
        b = a + (50 - a) * t.weapons / 10;
      }
      b = std::clamp(b, 0, 100);
      if (b != a) s.set_a(0, uint32_t(b)), ++changes;
      continue;
    }
    if (t0 != 3) continue;  // a percentage pick
    std::array<double, 4> w{};
    std::array<Kind, 4> kind{};
    int total = 0, picks = 0;
    for (int k = 0; k < 4; ++k)
      if (o.type(k) == 3) w[k] = double(o.a(k)), total += int(o.a(k)), kind[k] = KindOf(own, m.states, o.next(k)), ++picks;
    if (picks < 2 || total <= 0) continue;
    const std::array<double, 4> was = w;
    if (cls == kAttack) {
      auto idle = [&](int k) { return kind[k] == kEmote || kind[k] == kTaunt || kind[k] == kSelectEmote || kind[k] == kCentre; };
      double busy = 0, freed = 0;
      int busy_n = 0;
      for (int k = 0; k < 4; ++k)
        if (o.type(k) == 3 && !idle(k)) busy += w[k], ++busy_n;
      if (busy > 0 && t.aggression > 0) {  // (taunts and emotes down, their share to the attacks)
        for (int k = 0; k < 4; ++k)
          if (o.type(k) == 3 && idle(k)) freed += w[k] * 0.08 * t.aggression, w[k] -= w[k] * 0.08 * t.aggression;
        for (int k = 0; k < 4; ++k)
          if (o.type(k) == 3 && !idle(k)) w[k] += freed * w[k] / busy;
        busy += freed;
      }
      if (busy_n >= 2 && t.moves > 0) {  // (the attacks evened out: the rare branches up)
        const double mean = busy / busy_n;
        for (int k = 0; k < 4; ++k)
          if (o.type(k) == 3 && !idle(k)) w[k] += (mean - w[k]) * t.moves * 0.075;
      }
    } else if (cls == kRingOut && t.ringout > 0) {
      double go = 0;
      for (int k = 0; k < 4; ++k)
        if (o.type(k) == 3 && kind[k] == kGoOut) go += w[k];
      const double want = go + (0.85 * total - go) * t.ringout / 10.0;
      if (go > 0 && go < total && want > go)
        for (int k = 0; k < 4; ++k)
          if (o.type(k) == 3) w[k] *= kind[k] == kGoOut ? want / go : (total - want) / (total - go);
    }
    if (w != was) {
      SetPick(s, w, total);
      for (int k = 0; k < 4; ++k)
        if (s.a(k) != o.a(k)) {
          ++changes;
          break;
        }
    }
  }
  return changes;
}

// The machine at `first`, with the levers `t`: its changed bytes (null: nothing to change).
Machine* Prepare(uint8_t* base, uint32_t first, const SmartTuning& t) {
  const uint32_t name = R32(base, first);
  const auto cls = Classes().find(name);
  if (cls == Classes().end()) return nullptr;
  Machine& m = g_machines[first];
  uint8_t* guest = base + first;
  if (m.name != name || m.own.empty() || std::memcmp(m.own.data(), guest, m.own.size()) != 0) {
    const uint32_t states = Reach(guest);
    if (!states) return nullptr;
    m.name = name, m.states = states, m.own.assign(guest, guest + states * kState), m.tuning.aggression = -2;
  }
  if (m.tuning != t) {
    m.tuning = t;
    m.changes = Transform(m, cls->second, t);
    if (Log())
      REXLOG_INFO("[svr2011] smart: machine {} (class {}, {} states) - {} chances changed (aggression {} moves {} finishers "
                  "{} pins {} weapons {} ring-out {})", name, int(cls->second), m.states, m.changes, t.aggression, t.moves,
                  t.finishers, t.pins, t.weapons, t.ringout);
  }
  return m.changes ? &m : nullptr;
}

// ---- reads the player

struct Memory {
  uint8_t kinds[8] = {};
  int count = 0, last_kind = -1;
  uint32_t last_frame = 0;
};
std::unordered_map<uint32_t, Memory> g_memory;  // by the roll object

}  // namespace

void InstallSmartCpu() { Load(); }

void SmartNoteLevel(const uint8_t* base) { g_level = MatchLevel(base); }

SmartTuning LocalSmartTuning() {
  Load();
  return Unpack(g_local.load());
}

SmartTuning EffectiveSmartTuning(int level) {
  Load();
  SmartTuning t;
  if (P2PMatchLobby().in) {
    const auto host = P2PSessionProperty(kProperty);
    if (!host) return kSmartStock;  // (a host without it - an older game: the game's own AI)
    t = Unpack(*host);
  } else {
    t = Unpack(g_local.load());
  }
  const SmartTuning& d = kSmartAuto[std::clamp(level, 0, 3)];
  for (int i = 0; i < kSmartLevers; ++i)
    if (Lever(t, i) < 0) Lever(t, i) = Lever(d, i);
  return t;
}

int LocalPinBar() {
  Load();
  return g_pin_bar.load();
}
int EffectivePinBar() {
  Load();
  if (!P2PMatchLobby().in) return g_pin_bar.load();
  const auto host = P2PSessionProperty(kPinBarProperty);  // (a host without it - an older game: the game's own)
  return host ? int(std::min<uint32_t>(*host, 10)) : 0;
}
void SetPinBar(int v) {
  Load();
  g_pin_bar = std::clamp(v, 0, 10);
  rex::cvar::SetFlagByName("cpu_pin_bar", std::to_string(g_pin_bar.load()));
  SaveConfigSetting("cpu_pin_bar", std::to_string(g_pin_bar.load()));
  Publish();
  REXLOG_INFO("[svr2011] PIN BAR BY DAMAGE set: {}", g_pin_bar.load());
}

void SetSmartTuning(const SmartTuning& t) {
  Load();
  g_local = Pack(t);
  for (int i = 0; i < kSmartLevers; ++i) {
    rex::cvar::SetFlagByName(kCvars[i], std::to_string(Lever(t, i)));
    SaveConfigSetting(kCvars[i], std::to_string(Lever(t, i)));
  }
  Publish();
  REXLOG_INFO("[svr2011] CPU AI set: aggression {}, moves {}, finishers {}, pins {}, kick-outs {}, weapons {}, ring-out {}, "
              "reads {}", t.aggression, t.moves, t.finishers, t.pins, t.kickouts, t.weapons, t.ringout, t.reads);
}

std::string SmartTuningLine() {
  const SmartTuning t = LocalSmartTuning();
  return fmt::format("CPU AI: aggression {} moves {} finishers {} pins {} kick-outs {} weapons {} ring-out {} reads {} (-1 AUTO "
                     "by difficulty, 0 the game's own; difficulty in use {})", t.aggression, t.moves, t.finishers, t.pins,
                     t.kickouts, t.weapons, t.ringout, t.reads, g_level.load());
}
std::string SmartTuningJson() {
  // (the page's values, and "in_use": what the match's CPUs play with - AUTO resolved by the difficulty, online the
  // host's - which a replay sets as they are: tools/replay_match.ps1)
  const SmartTuning t = LocalSmartTuning(), u = EffectiveSmartTuning(g_level.load());
  return fmt::format("{{\"aggression\": {}, \"moves\": {}, \"finishers\": {}, \"pins\": {}, \"kickouts\": {}, \"weapons\": {}, "
                     "\"ringout\": {}, \"reads\": {}, \"difficulty\": {}, \"in_use\": [{}, {}, {}, {}, {}, {}, {}, {}], \"pin_bar\": {}}}",
                     t.aggression, t.moves, t.finishers, t.pins, t.kickouts, t.weapons, t.ringout, t.reads, g_level.load(),
                     u.aggression, u.moves, u.finishers, u.pins, u.kickouts, u.weapons, u.ringout, u.reads, EffectivePinBar());
}

uint32_t SmartReversalCharge(uint8_t* base, uint32_t self, int kind, uint32_t charge) {
  const int reads = For(t_person).reads;
  if (reads <= 0 || kind < 0 || kind > 5) return charge;
  std::lock_guard lock(g_mutex);
  Memory& m = g_memory[self];
  const uint32_t frames = R32(base, kMatchFrames);
  if (frames < m.last_frame) m = Memory{};  // (a new match)
  if (kind != m.last_kind || frames - m.last_frame > 30) {  // (one attack asks more than once)
    std::memmove(m.kinds + 1, m.kinds, 7);
    m.kinds[0] = uint8_t(kind);
    m.count = std::min(m.count + 1, 8);
  }
  m.last_kind = kind, m.last_frame = frames;
  int same = 0;
  for (int i = 0; i < m.count; ++i) same += m.kinds[i] == kind;
  double scale = 1.0;
  if (same >= 3) scale += (same - 2) * 0.05 * reads;  // (the third of a kind in the last eight: from there up)
  if (kind == 4) scale += 0.03 * reads;               // (a finisher: guarded)
  scale = std::min(scale, 3.0);
  if (Log() && scale > 1.0) {
    static int lines = 0;
    if (lines++ < 200)
      REXLOG_INFO("[svr2011] smart: reversal charge of kind {} x {:.2f} ({} of the last {}; {} -> {})", kind, scale, same,
                  m.count, charge, uint32_t(charge * scale));
  }
  return uint32_t(std::min(charge * scale, 100000.0));
}

void SmartMomentumGain(uint8_t* base, uint32_t stats, float before) {
  if (!Ptr(stats)) return;
  const float after = RF(base, stats + 148);
  if (!(after > before)) return;
  const uint32_t ch = R32(base, stats + 32);
  if (!Ptr(ch)) return;
  const uint32_t control = R32(base, ch + 2592);  // (the character's AI controller: +64, an AI runs for him)
  if (!Ptr(control) || !R32(base, control + 64)) return;
  const int fin = For(PersonOfCharacter(base, ch)).finishers;
  if (fin <= 0) return;
  WF(base, stats + 148, before + (after - before) * (1.0f + 0.06f * float(fin)));
}

}  // namespace svr2011

// An AI's think (its object's +0: the AI, whose +0 is the character): who, for the hooks below.
REX_EXTERN(__imp__sub_827F0F70);
REX_HOOK_RAW(sub_827F0F70) {
  using namespace svr2011;
  const int was = t_person;
  t_person = -1;
  if (const uint32_t brain = ctx.r3.u32; Ptr(brain))
    if (const uint32_t ai = R32(base, brain); Ptr(ai)) t_person = PersonOfCharacter(base, R32(base, ai));
  __imp__sub_827F0F70(ctx, base);
  t_person = was;
}

// A machine's run: its chances as the levers have them, for the call.
REX_EXTERN(__imp__sub_828526E0);
REX_HOOK_RAW(sub_828526E0) {
  using namespace svr2011;
  const uint32_t m = ctx.r3.u32;
  const uint32_t first = Ptr(m) ? R32(base, m) : 0;
  if (!Ptr(first) || !R32(base, m + 4)) {
    __imp__sub_828526E0(ctx, base);
    return;
  }
  g_level = MatchLevel(base);
  SmartTuning t = For(t_person);
  if (HctpComWeapons(base)) t.weapons = -100;  // (HCTP's rooms: the go-chances of the weapon machines at 0 - hctp/comchoice.cpp does it)
  // (in the room of a ring match: the weapons he'd go for lie at the ring, and he picks the nearest of the whole arena)
  if (BackstageAccessThinks()) t.weapons = -100;
  // (BACKSTAGE MATCHES, normal moves and pins: the room's own machine for an opponent who is down has no cover)
  if (R32(base, first) == kBackstageDownMachine && BackstagePinsActive(base)) {
    if (HctpComWaits(t_person)) return;  // (HCTP's rooms: his man doesn't lie yet; the next update asks again)
    std::lock_guard lock(g_mutex);
    std::vector<uint8_t> own(base + first, base + first + (kBackstageDownStates + 1) * kState);  // (one more: HctpDownPicks')
    if (Machine* machine = Prepare(base, first, t))
      std::memcpy(base + first, machine->changed.data(), std::min(machine->changed.size(), own.size()));
    BackstageCover(base, base + first, t_person, t.pins);
    HctpDownPicks(base, base + first, t_person);
    __imp__sub_828526E0(ctx, base);
    std::memcpy(base + first, own.data(), own.size());
    return;
  }
  // (... and with INFINITE FINISHERS its machines that set a finisher up need one too)
  if (const uint32_t count = BackstageNormalActive(base) ? BackstageSetupStates(R32(base, first)) : 0) {
    std::lock_guard lock(g_mutex);
    std::vector<uint8_t> own(base + first, base + first + count * kState);
    if (Machine* machine = Prepare(base, first, t))
      std::memcpy(base + first, machine->changed.data(), std::min(machine->changed.size(), own.size()));
    BackstageSetupCover(base, base + first, count, t_person);
    __imp__sub_828526E0(ctx, base);
    std::memcpy(base + first, own.data(), own.size());
    return;
  }
  if (t == kSmartStock) {
    __imp__sub_828526E0(ctx, base);
    return;
  }
  std::lock_guard lock(g_mutex);
  Machine* machine = Prepare(base, first, t);
  if (!machine) {
    __imp__sub_828526E0(ctx, base);
    return;
  }
  std::memcpy(base + first, machine->changed.data(), machine->changed.size());
  __imp__sub_828526E0(ctx, base);
  std::memcpy(base + first, machine->own.data(), machine->own.size());
}

// The CPU's kick-out roll (sub_82821398, from the pinned behaviour's start): outcome 0 / 1 kicks out, 2 stays down.
// Its chances come from sub_82814F20(table, damage 0-3, pins so far 0-2, outcome, level): with the lever, part of
// "stays down" goes to the late kick-out - the less hurt the CPU, the more of it (kKickByDamage; red: none).
REX_EXTERN(__imp__sub_82821398);
REX_HOOK_RAW(sub_82821398) {
  using namespace svr2011;
  const int was = t_kick;
  t_kick = For(t_person).kickouts;
  __imp__sub_82821398(ctx, base);
  if (Log()) REXLOG_INFO("[svr2011] smart: kick-out roll of person {} (lever {}): outcome {}", t_person, t_kick, ctx.r3.u32);
  t_kick = was;
}
REX_EXTERN(__imp__sub_82814F20);
REX_HOOK_RAW(sub_82814F20) {
  using namespace svr2011;
  const uint32_t object = ctx.r3.u32, damage = ctx.r4.u32, pins = ctx.r5.u32, outcome = ctx.r6.u32, level = ctx.r7.u32;
  __imp__sub_82814F20(ctx, base);
  if (t_kick <= 0 || outcome < 1 || outcome > 2 || damage > 3 || pins > 2 || level > 3 || !Ptr(object)) return;
  const uint32_t owner = R32(base, object);
  if (!Ptr(owner)) return;
  const uint32_t table = R32(base, owner + 24);
  if (!Ptr(table)) return;
  const uint32_t row = table + ((damage * 3 + pins) * 3) * 4 + level;
  const int late = base[row + 4], down = base[row + 8];
  // (and the early match: "stays down" grows from 0 to that over the lever x 15 s from the bell - no 20-second
  // matches off a meter the game hands out full at the start; the match's own frame count, the same in every game)
  // (24 Nov, the user: the early match protects a red CPU too - a minute at least on every difficulty, and the
  // chance grows as the square of the time, so in the first minute even a red CPU usually kicks out: HARD's lever 7
  // at 41 s gave 39 % of the table, now 15 %)
  const double part = std::min(1.0, double(R32(base, kMatchFrames)) / std::max(kEarlyKickFloor, t_kick * kEarlyKickFrames));
  const double early = part * part;
  const int keep = int(std::lround(down * std::max(0.0, 1.0 - kKickByDamage[damage] * t_kick) * early));
  if (Log())
    REXLOG_INFO("[svr2011] smart: kick-out chances, damage {} pin {} level {}: stays down {} -> {} (lever {})", damage,
                pins, level, down, keep, t_kick);
  ctx.r3.u64 = uint64_t(outcome == 2 ? keep : late + (down - keep));
}

// The kick-out zone's end for a pinned wrestler (r3 the pinned, or r4 when r3 is null; r5 a table row): the zone's
// start (sub_82316FB8: 10-100 of the bar's 120 by his total damage) + its width (4-120, from the health his four
// body parts have left). The game narrows the zone by the parts' health only - five finishers to the head leave it
// wide (report 0b9b1a). PIN BAR BY DAMAGE narrows the width further by the total damage taken, for a wrestler a
// person plays (no AI runs for him: the same answer in every game of an online match; the host's value).
REX_EXTERN(__imp__sub_82316FB8);
REX_EXTERN(__imp__sub_82317390);
REX_HOOK_RAW(sub_82317390) {
  using namespace svr2011;
  const uint32_t pinned = ctx.r3.u32 ? ctx.r3.u32 : ctx.r4.u32, row = ctx.r5.u32;
  __imp__sub_82317390(ctx, base);
  const int lever = EffectivePinBar();
  if (lever <= 0 || !Ptr(pinned)) return;
  const uint32_t stats = R32(base, pinned + 2572), control = R32(base, pinned + 2592);
  if (!Ptr(stats)) return;
  if (Ptr(control) && R32(base, control + 64)) return;  // (an AI runs for him: the CPU's kick-out is its own roll)
  const int end = ctx.r3.s32;
  ctx.r3.u64 = pinned, ctx.r4.u64 = 0, ctx.r5.u64 = row;
  __imp__sub_82316FB8(ctx, base);
  const int start = ctx.r3.s32, width = end - start;
  ctx.r3.s64 = end;
  if (width <= 4) return;  // (the game's own smallest zone)
  int left = 0, total = 0;  // (the four body parts: health left +56.., health at the bell +64..)
  for (uint32_t k = 0; k < 8; k += 2) {
    left += int16_t(R16(base + stats + 56 + k));
    total += int16_t(R16(base + stats + 64 + k));
  }
  if (total <= 0) return;
  const double taken = std::clamp(double(total - std::max(left, 0)) / total, 0.0, 1.0);
  const int narrow = std::max(4, int(std::lround(width * (1.0 - 0.08 * lever * std::min(1.0, 1.5 * taken)))));
  ctx.r3.s64 = start + narrow;
  if (Log())
    REXLOG_INFO("[svr2011] smart: pin bar of person {}: starts {}, width {} -> {} (damage taken {:.2f}, lever {})",
                PersonOfCharacter(base, pinned), start, width, narrow, taken, lever);
}

// "Has he a signature / finisher for this situation" (the AI's conditions ask: r3 the AI, r4 the situation, r5 / r6
// the kinds 15 / 16 and 17 / 18; 1 yes). With the FINISHERS lever the CPU leaves its special moves alone in the
// match's first 45-60 s (the keener, the shorter): a meter the game hands out full at the bell is not spent on a
// finisher seven seconds in. Lever 0: the game's own answer.
REX_EXTERN(__imp__sub_827FF630);
REX_HOOK_RAW(sub_827FF630) {
  using namespace svr2011;
  const uint32_t ai = ctx.r3.u32;
  __imp__sub_827FF630(ctx, base);
  if (!ctx.r3.u32 || !Ptr(ai)) return;
  // (another game's room with a meter that starts empty: its own rule, no waiting time)
  if (const int own = GameSpecialChoice(base, R32(base, ai)); own >= 0) return void(ctx.r3.u64 = uint64_t(own));
  const int fin = For(PersonOfCharacter(base, R32(base, ai))).finishers;
  if (fin <= 0) return;
  const uint32_t frames = R32(base, kMatchFrames);
  if (frames >= uint32_t(kGraceFrames - fin * kGraceLeverFrames)) return;
  if (Log()) {
    static uint32_t last = ~0u;
    if (frames / 300 != last) {
      last = frames / 300;
      REXLOG_INFO("[svr2011] smart: special move held back at frame {} (finishers {})", frames, fin);
    }
  }
  ctx.r3.u64 = 0;
}

// Whether an AI may walk over a square of its ground grid (r3: the square, 24 bytes - +3 its kind; r4: who). A place off
// the grid has no square: sub_8281FD78 passes 0 then, and the game reads through it (24 Dec: a crash in a FATAL-4-WAY,
// two men standing behind the barrier). No square: not walkable, as an unknown kind - the way ends before it.
REX_EXTERN(__imp__sub_82851658);
REX_HOOK_RAW(sub_82851658) {
  static const uint32_t hole = [] {  // (test aid SVR2011_TEST_AI_GRID_HOLE=<n>: every n-th look-up as if off the grid)
    const char* v = std::getenv("SVR2011_TEST_AI_GRID_HOLE");
    return v ? uint32_t(std::atoi(v)) : 0u;
  }();
  static std::atomic<uint32_t> looks{0};
  if (hole && ++looks % hole == 0) ctx.r3.u64 = 0;
  if (!ctx.r3.u32) {
    static std::atomic<uint32_t> told{0};
    if (const uint32_t n = ++told; n <= 3 || (n & (n - 1)) == 0)
      REXLOG_WARN("[svr2011] CPU: a way leads off the ground's grid - it ends there (lr {:08X}, {} times)", uint32_t(ctx.lr), n);
    return;  // (r3 = 0)
  }
  __imp__sub_82851658(ctx, base);
}
