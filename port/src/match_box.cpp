// A match's black box (match_box.h, docs/LOG_DIAGNOSTICS.md). The world update's own thread writes it (after the
// update's jobs: MatchTypesUpdate), so what it notes is the same frame for everyone; readers (the watchdog thread's
// match end and stuck checks, the crash reporter) take the lock - the crash reporter only tries it. Characters: the
// match's list at 0x82E3CC50 (ten pointers; +212 the motion, +24 its frame, +288 / +292 / +296 the root position,
// +1156 the person: 0-5 wrestlers, 6 the referee, 7 / 8 the announcers). Weapons: 72 object slots at 0x82DE0220
// (+80 the model number, +44 the holder: a person, 0xFF none).
#include "match_box.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "arena_mods.h"
#include "cam_mod_moves.h"
#include "cpu_smart.h"
#include "match_diag.h"
#include "superstar_mods.h"
#include "generated/default/svr2011_init.h"
#include "match_record.h"
#include "side_files.h"
#include "move_packs.h"
#include "p2p.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DECLARE(int32_t, frame_rate);
REXCVAR_DECLARE(int32_t, cpu_reversal_chance);
REXCVAR_DECLARE(int32_t, cpu_reversal_rates);
REXCVAR_DECLARE(int32_t, cpu_damage_level);
REXCVAR_DECLARE(int32_t, cpu_pin_level);
REXCVAR_DECLARE(int32_t, cpu_momentum_level);

namespace svr2011 {
namespace {

constexpr uint32_t kChars = 0x82E3CC50, kMatchFrames = 0x82E3CD0C, kLive = 0x82E3DE00;
constexpr uint32_t kObjects = 0x82DE0220, kObjectSlots = 72;
constexpr uint32_t kMotion = 212, kMotionFrame = 24, kPerson = 1156, kRole = 2624;
constexpr int kPeople = 10, kMotions = 32, kEvents = 64;
constexpr uint32_t kStanding = 20500;
bool Lying(uint32_t m) { return m >= 430 && m <= 448; }  // (match_diag.cpp: 473-478, selling, stand up straight in stock too)

using svrfmt::Rd32, svrfmt::RdF;

struct MotionNote {
  uint32_t clock = 0, motion = 0, slot = 0, move = 0xFFFF;
  float frame = 0;
};
struct Person {
  uint32_t ch = 0, person = 0xFF;
  std::array<MotionNote, kMotions> ring{};
  uint32_t n = 0;  // (notes made; the ring holds the last kMotions)
  float x = 0, y = 0, z = 0;
  uint32_t motion = 0;
  // (report 7c294c / d28ee2: people the match's own list doesn't name - an entrance scene's - by their roster
  // record, looked up once as they appear: the superstar id, its name, and whether the record was there at all)
  uint32_t superstar = 0xFFFF;
  std::string roster_name;
  bool looked = false, no_record = false;
  const MotionNote& at(uint32_t k) const { return ring[k % kMotions]; }
};
struct Event {
  uint32_t clock = 0;
  std::string text;
};

std::mutex g_box;
uint8_t* g_base = nullptr;
bool g_on = false;           // (a match is being noted)
uint32_t g_last_clock = 0;
std::array<Person, kPeople> g_people;
std::array<Event, kEvents> g_events;
uint32_t g_event_n = 0;
uint32_t g_rule = 0xFFFFFFFF;
std::array<uint32_t, kObjectSlots> g_object{}, g_holder{};
std::map<uint16_t, std::string> g_pack_of;  // move id -> the pack (its folder), this match

// The camera (report ec87bf, "camera not moving after a move": the view stayed on the mat with no HUD while the match
// ran on). Who built the scene view last (MatchBoxCameraView, any thread) and, per world update, the camera's kind,
// the game's camera mode, and a big move's camera cut (the match camera's +268 set; sub_822280B0 builds one snap frame
// as it begins and ends): the moves on when it began (people 0-5 not standing, walking or lying) and when the last of
// them ended.
constexpr uint32_t kCameraMode = 0x82E3CCF8;
constexpr uint32_t kFollowBuild = 0x82228894, kCutBuild = 0x822281B4, kRumbleBuild = 0x82331AFC, kBackstageBuild = 0x822F324C;
constexpr uint32_t kCutOn = 268;    // (match camera: a big move's camera cut on)
constexpr uint32_t kCutHeld = 300;  // (world updates after its moves ended: 5 s)
std::atomic<uint32_t> g_view_lr{0}, g_view_camera{0};
std::atomic<float> g_eye_x{0}, g_eye_y{0}, g_eye_z{0};
struct Camera {
  uint32_t lr = 0, mode = 0;
  bool cut = false;
  uint32_t cut_clock = 0, ended_clock = 0;  // (ended: 0 while one of its moves is on)
  std::array<uint32_t, 6> cut_motion{};     // (the moves' motions when it began; 0: none)
  bool told = false;
  std::array<uint32_t, 4> other{};  // (other builders noted this match)
  // a camera that stopped: its eye hasn't moved since `still_clock` (the people's places then, to see them move)
  float ex = 0, ey = 0, ez = 0;
  uint32_t still_clock = 0;
  std::array<std::array<float, 2>, 6> still_at{};
  bool told_still = false;
} g_cam;
constexpr uint32_t kStillHeld = 300;  // (world updates: 5 s)
constexpr float kStillMoved = 10.0f;  // (how far someone moved meanwhile)
std::string CameraKind(uint32_t lr) {
  switch (lr) {
    case 0: return "none";
    case kFollowBuild: return "follow";
    case kCutBuild: return "snap";
    case kRumbleBuild: return "rumble";
    case kBackstageBuild: return "backstage";
    default: return fmt::format("{:08X}", lr);
  }
}
std::string CutMotions() {
  std::string s;
  for (uint32_t i = 0; i < 6; ++i)
    if (g_cam.cut_motion[i]) s += fmt::format("{}{}:{}", s.empty() ? "" : " ", i, g_cam.cut_motion[i]);
  return s.empty() ? std::string("no move") : s;
}
std::array<uint8_t, kPeople> g_told_teleport{}, g_told_nan{}, g_told_missing{};
uint32_t g_told_refloop = 0, g_logged = 0;
std::vector<std::string> g_logged_why;
// Motion ids a bank list missed (look-ups: any thread), a bit each. A list of 16 was too few: a match's weapons probe
// many motions their grip has none of (superstar_mods.cpp's grip fallback leaves the game's own probes misses), every
// match passed 16 about 10 s in, and later misses weren't kept - the missing-motion guard (match_types.cpp) was blind
// for the rest of the match (22 Dec; a list of 512 filled up in a 24-weapon Extreme Rules match too).
std::array<std::atomic<uint32_t>, 65536 / 32> g_missed{};
std::atomic<uint32_t> g_missed_n{0};  // (distinct misses this match)
std::array<std::atomic<uint32_t>, 65536 / 32> g_found{};  // motion ids some bank list had, this match (a bit each)
bool g_test_crash = false;  // (SVR2011_TEST_BOX=crash: a fault once the update is done)
std::atomic<uint32_t> g_test_missing{0};  // (SVR2011_TEST_BOX=missing: this id counts as never found)
bool Found(uint32_t id) {
  return id != g_test_missing.load(std::memory_order_relaxed) &&
         (g_found[(id & 0xFFFF) / 32].load(std::memory_order_relaxed) >> (id % 32) & 1);
}
bool g_restart = false;
bool g_referee = false;  // (a referee was seen this match: not the menu's attract match)  // (the match clock went back to 0: the bell after the entrances - the box starts again)
uint32_t g_match_number = 0;

void AddEvent(uint32_t clock, std::string text) {
  g_events[g_event_n % kEvents] = {clock, std::move(text)};
  ++g_event_n;
}

std::string MoveText(uint32_t move, uint32_t slot) {
  if (move == 0xFFFF) return "-";
  const auto it = g_pack_of.find(uint16_t(move));
  return fmt::format("{} slot {:03X} {}", move, slot * 2, it != g_pack_of.end() ? "pack " + it->second : std::string("game"));
}

const char* State(uint32_t m) { return Lying(m) ? "lying" : m == kStanding ? "standing" : "-"; }

void StartMatch(uint8_t* base) {
  g_people = {}, g_events = {}, g_event_n = 0, g_rule = 0xFFFFFFFF;
  g_object.fill(0), g_holder.fill(0xFF);
  g_told_teleport.fill(0), g_told_nan.fill(0), g_told_missing.fill(0), g_told_refloop = 0, g_logged = 0, g_logged_why.clear();
  for (auto& m : g_missed) m.store(0, std::memory_order_relaxed);
  g_missed_n = 0;
  for (auto& f : g_found) f.store(0, std::memory_order_relaxed);
  g_test_missing = 0;
  g_pack_of.clear();
  g_referee = false;
  g_cam = {};
  g_view_lr = 0, g_view_camera = 0;  // (the match camera is made anew: the next view names it)
  for (const auto& [kind, folder] : MovePacks())  // (once a match: which pack each pack move comes from)
    for (const uint16_t id : MovePackMoves(kind, folder)) g_pack_of.emplace(id, folder);
  ++g_match_number;
  (void)base;
}

// A detector fired: the box into the log (compact) - outside the lock.
std::vector<std::string> g_pending;

void Detect(const std::string& why) { g_pending.push_back(why); }

// Test aid: SVR2011_TEST_BOX=<what>[,<match clock>] - once a match (clock 600, from the bell), a detector's case made up for
// person 0 (teleport: lying 440 then standing; nan: a NaN position; missing: its motion missed by every bank;
// refloop: the referee's count step repeating) or a crash (crash: a fault on the world update's thread).
void TestBox(uint32_t clock, bool referee, Person*& p0, bool& nan_test) {
  static const char* v = std::getenv("SVR2011_TEST_BOX");
  static size_t done = 0;
  static bool bell = false;  // (the clock counted from the bell: it also runs through the entrances, then resets)
  if (!v) return;
  if (clock < 60) done = 0;
  if (clock <= 2) bell = referee;
  if (!bell) return;
  char list[64] = {};
  int at = 600;
  std::sscanf(v, "%63[a-z+],%d", list, &at);
  std::vector<std::string> cases;
  for (const char* q = list; *q;) {
    const char* e = std::strchr(q, '+');
    cases.emplace_back(q, e ? size_t(e - q) : std::strlen(q));
    q = e ? e + 1 : q + std::strlen(q);
  }
  if (done >= cases.size() || clock < uint32_t(at) + uint32_t(done) * 120 || !p0 || !p0->ch) return;
  const std::string w = cases[done++];
  AddEvent(clock, "test: " + w);
  if (w == "teleport") {
    p0->ring[p0->n % kMotions] = {clock, 440, 0, 0xFFFF, 0}, ++p0->n;
    p0->ring[p0->n % kMotions] = {clock + 1, kStanding, 0, 0xFFFF, 0}, ++p0->n;
    Detect(fmt::format("person {} stood up from lying 440 with no get-up (test)", p0->person));
  } else if (w == "nan") {
    nan_test = true;
  } else if (w == "missing") {
    MatchBoxMotionLooked(p0->motion | 0x10000, false);  // (test: missed, and never found)
  } else if (w == "refloop") {  // (his motion 23004 four times now: the detector below sees it)
    for (int k = 0; k < 4; ++k) AddEvent(clock, "referee motion 23004"), AddEvent(clock, "referee motion 20500");
    AddEvent(clock, "referee motion 23004");
  } else if (w == "crash") {
    g_test_crash = true;  // (after the update lets the box go: the crash report reads it)
  }
}

}  // namespace

bool MatchBoxMotionMissing(uint32_t id) {
  id &= 0xFFFF;
  if (!id || Found(id)) return false;
  return g_missed[id / 32].load(std::memory_order_relaxed) >> (id % 32) & 1;
}

void MatchBoxMotionLooked(uint32_t id, bool found) {
  const bool test = id & 0x10000;  // (SVR2011_TEST_BOX=missing: counts as never found)
  id &= 0xFFFF;
  if (!id) return;
  if (found) {
    auto& w = g_found[id / 32];
    if (!(w.load(std::memory_order_relaxed) >> (id % 32) & 1)) w.fetch_or(1u << (id % 32), std::memory_order_relaxed);
    return;
  }
  if (test) g_test_missing = id;
  // (test aid SVR2011_TEST_MISSED_LIMIT=<n>: only the first n distinct misses kept, as before 22 Dec with 16 - the
  // guard's gap shown)
  static const uint32_t limit = [] {
    const char* v = std::getenv("SVR2011_TEST_MISSED_LIMIT");
    return v ? uint32_t(std::strtoul(v, nullptr, 10)) : 0u;
  }();
  auto& w = g_missed[id / 32];
  const uint32_t bit = 1u << (id % 32);
  if (w.load(std::memory_order_relaxed) & bit) return;
  if (limit && g_missed_n.load(std::memory_order_relaxed) >= limit) {
    static std::atomic<bool> told{false};
    if (!told.exchange(true)) REXLOG_INFO("[svr2011] match box: test - {} misses kept, motion {} and later ones not", limit, id);
    return;
  }
  if (!(w.fetch_or(bit, std::memory_order_relaxed) & bit) && g_missed_n.fetch_add(1) + 1 == 17)
    REXLOG_INFO("[svr2011] match box: a 17th missed motion ({}) - 16 were kept before 22 Dec", id);
}

void MatchBoxUpdate(PPCContext& ctx, uint8_t* base) {
  (void)ctx;
  if (!base) return;
  const uint32_t clock = Rd32(base + kMatchFrames);
  const uint32_t c0 = Rd32(base + kChars);
  {
    std::lock_guard lock(g_box);
    g_base = base;
    if (!c0 || c0 < 0x40000000u) {  // (no match running)
      g_last_clock = clock;
      return;
    }
    if (!clock) {  // (the clock before the bell, or reset at it: the box starts with the clock's run)
      g_restart = g_on;
      g_last_clock = 0;
      return;
    }
    if (!g_on || g_restart || clock < g_last_clock) StartMatch(base), g_on = true, g_restart = false;
    g_last_clock = clock;
    // The rule (changes: a match type's own steps - THREE STAGES OF HELL's falls ...)
    if (const uint32_t rule = base[kLive]; rule != g_rule) {
      AddEvent(clock, fmt::format("rule {:02X}{}", rule, g_rule == 0xFFFFFFFF ? "" : fmt::format(" (was {:02X})", g_rule)));
      g_rule = rule;
    }
    Person* p0 = nullptr;
    bool nan_test = false, referee = false;
    for (int i = 0; i < kPeople; ++i) {
      Person& p = g_people[size_t(i)];
      const uint32_t ch = Rd32(base + kChars + uint32_t(i) * 4);
      if (ch < 0x40000000u || (ch & 3)) {
        p.ch = 0;
        continue;
      }
      if (p.ch != ch) p = {}, p.ch = ch;
      p.person = Rd32(base + ch + kPerson);
      if (!p.looked) {  // (once a person: the roster record by person - as match_types.cpp's match line reads it)
        p.looked = true;
        if (const uint32_t roster = Rd32(base + 0x82EDEA88)) {
          const PPCContext saved = ctx;
          ctx.r3.u64 = roster;
          ctx.r4.u64 = p.person;
          sub_828B5A18(ctx, base);
          const uint32_t rec = ctx.r3.u32;
          ctx = saved;
          if (rec) {
            p.superstar = uint32_t(base[rec + 0x20]) << 8 | base[rec + 0x21];
            for (uint32_t at = 0x22; at < 0x22 + 40 && base[rec + at] >= 0x20 && base[rec + at] < 0x7F; ++at)
              p.roster_name += char(base[rec + at]);
          } else {
            p.no_record = true;
          }
        }
      }
      // (the referee: person 6 - or, in a Special Guest Referee match (rule 0x53), the one with the referee's role
      // (+2624 = 1) wherever he stands: that match has no person 6, and its box was "no referee: not written")
      const bool is_ref = p.person == 6 || (base[kLive] == 0x53 && Rd32(base + ch + kRole) == 1);
      if (is_ref) g_referee = referee = true;
      if (p.person == 0) p0 = &p;
      p.x = RdF(base + ch + 288), p.y = RdF(base + ch + 292), p.z = RdF(base + ch + 296);
      const uint32_t motion = Rd32(base + ch + kMotion);
      const uint32_t prev = p.n ? p.at(p.n - 1).motion : ~0u;
      p.motion = motion;
      if (motion == prev) continue;
      uint32_t slot = 0, move = 0xFFFF;
      LastMoveOf(ch, slot, move);
      p.ring[p.n % kMotions] = {clock, motion, slot, move, RdF(base + ch + kMotionFrame)};
      ++p.n;
      if (is_ref) AddEvent(clock, fmt::format("referee motion {}", motion));
      // lying -> standing with no get-up between (the "falls, then pops up standing" reports)
      if (p.person < 6 && motion == kStanding && prev != ~0u && Lying(prev) && g_told_teleport[size_t(i)] < 2) {
        ++g_told_teleport[size_t(i)];
        Detect(fmt::format("person {} stood up from lying {} with no get-up", p.person, prev));
      }
    }
    TestBox(clock, referee, p0, nan_test);
    // The camera: its kind and mode each update; a cut's moves; a cut held past its moves (ec87bf)
    {
      const uint32_t lr = g_view_lr.load(std::memory_order_relaxed);
      g_cam.lr = lr, g_cam.mode = Rd32(base + kCameraMode);
      const uint32_t cam = lr == kFollowBuild || lr == kCutBuild ? g_view_camera.load(std::memory_order_relaxed) : 0;
      if (lr && lr != kFollowBuild && lr != kCutBuild)
        for (auto& o : g_cam.other) {
          if (o == lr) break;
          if (!o) {
            o = lr;
            AddEvent(clock, fmt::format("camera view built from {} (mode {})", CameraKind(lr), g_cam.mode));
            break;
          }
        }
      // Test aid: SVR2011_TEST_CUT_HOLD=<s> - the match's first camera cut is held on (+268 set again) for <s> seconds
      // after the game ends it: a cut that outlives its move, for the detector below.
      static const uint32_t hold = std::getenv("SVR2011_TEST_CUT_HOLD") ? uint32_t(std::atoi(std::getenv("SVR2011_TEST_CUT_HOLD"))) * 60 : 0;
      static uint32_t hold_match = 0, hold_until = 0;
      if (hold && cam >= 0x40000000u && !(cam & 3) && g_cam.cut && !Rd32(base + cam + kCutOn) && hold_match != g_match_number)
        hold_match = g_match_number, hold_until = clock + hold,
        AddEvent(clock, fmt::format("test: the camera cut held on for {} s", hold / 60));
      if (hold && hold_match == g_match_number && clock < hold_until && cam >= 0x40000000u && !(cam & 3))
        svrfmt::Wr32(base + cam + kCutOn, 1);
      const bool cut = cam >= 0x40000000u && !(cam & 3) && Rd32(base + cam + kCutOn) != 0;
      if (cut && !g_cam.cut) {
        g_cam.cut_clock = clock, g_cam.ended_clock = 0, g_cam.cut_motion.fill(0);
        for (const Person& p : g_people)
          if (p.ch && p.person < 6 && p.motion && p.motion != kStanding && p.motion != 20400 && !Lying(p.motion))
            g_cam.cut_motion[p.person] = p.motion;
        AddEvent(clock, "camera cut on (" + CutMotions() + ")");
      } else if (!cut && g_cam.cut) {
        AddEvent(clock, fmt::format("camera cut off after {:.1f} s", (clock - g_cam.cut_clock) / 60.0));
      }
      g_cam.cut = cut;
      if (cut && !g_cam.ended_clock) {
        bool on = false;
        for (const Person& p : g_people)
          if (p.ch && p.person < 6 && g_cam.cut_motion[p.person] && p.motion == g_cam.cut_motion[p.person]) on = true;
        if (!on) g_cam.ended_clock = clock;
      }
      // A camera that stopped while the people move on (ec87bf: the view stayed on the mat) - the game's own eye, before
      // MATCH CAMERA or the free camera move it
      if (lr && g_cam.mode != 1) g_cam.still_clock = 0;  // (play's camera only: entrances (6) and the rest stand still)
      if (lr && g_cam.mode == 1) {
        const float ex = g_eye_x.load(std::memory_order_relaxed), ey = g_eye_y.load(std::memory_order_relaxed),
                    ez = g_eye_z.load(std::memory_order_relaxed);
        if (!g_cam.still_clock || std::fabs(ex - g_cam.ex) + std::fabs(ey - g_cam.ey) + std::fabs(ez - g_cam.ez) > 0.05f) {
          g_cam.ex = ex, g_cam.ey = ey, g_cam.ez = ez, g_cam.still_clock = clock;
          for (const Person& p : g_people)
            if (p.ch && p.person < 6) g_cam.still_at[p.person] = {p.x, p.z};
        } else if (clock - g_cam.still_clock >= kStillHeld && !g_cam.told_still) {
          for (const Person& p : g_people) {
            if (!p.ch || p.person >= 6) continue;
            const float moved = std::hypot(p.x - g_cam.still_at[p.person][0], p.z - g_cam.still_at[p.person][1]);
            if (moved < kStillMoved) continue;
            g_cam.told_still = true;
            Detect(fmt::format("the camera hasn't moved for {:.0f} s while person {} moved {:.0f} ({}, mode {}, eye {:.0f}, {:.0f}, {:.0f})",
                               (clock - g_cam.still_clock) / 60.0, p.person, moved, cut ? std::string("a cut: ") + CutMotions() : CameraKind(lr),
                               g_cam.mode, ex, ey, ez));
            break;
          }
        }
      }
      if (cut && g_cam.mode == 1 && g_cam.ended_clock && clock - g_cam.ended_clock >= kCutHeld && !g_cam.told) {
        g_cam.told = true;
        Detect(fmt::format("a camera cut held {:.0f} s after its move ended ({}; the cut began at clock {}, eye {:.0f}, {:.0f}, {:.0f})",
                           (clock - g_cam.ended_clock) / 60.0, CutMotions(), g_cam.cut_clock, g_eye_x.load(),
                           g_eye_y.load(), g_eye_z.load()));
      }
    }
    // A NaN or far-away position (a wrestler thrown out of the world)
    for (int i = 0; i < kPeople; ++i) {
      Person& p = g_people[size_t(i)];
      if (!p.ch || g_told_nan[size_t(i)]) continue;
      const bool bad = !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::fabs(p.x) > 2000.f ||
                       std::fabs(p.z) > 2000.f || std::fabs(p.y) > 1000.f || (nan_test && &p == p0);
      if (bad) g_told_nan[size_t(i)] = 1, Detect(fmt::format("person {} at a NaN / far position ({}, {}, {}){}", p.person, p.x,
                                                             p.y, p.z, nan_test && &p == p0 ? " (test)" : ""));
    }
    // A person in a motion no bank has (a look-up of it missed)
    {
      for (int i = 0; i < kPeople; ++i) {
        Person& p = g_people[size_t(i)];
        const uint32_t id = p.motion & 0xFFFF;
        if (!id || !p.ch || g_told_missing[size_t(i)] >= 1) continue;
        // (missed by a look-up and found by none - and not in the match's banks: a look-up in one bank list (a weapon
        // grip's probe) can miss a motion another has; with every miss kept, not only the first 16, those showed up -
        // a healthy pair in 302, a CPU walking in 20400. The guard in match_types.cpp checks the same.)
        // (SVR2011_TEST_BOX=missing marks a motion the banks have: that one skips the banks' check)
        const bool test_id = id == g_test_missing.load(std::memory_order_relaxed);
        if (!MatchBoxMotionMissing(id) || (!test_id && MotionInMatchBanks(base, uint16_t(id)))) continue;
        {
          g_told_missing[size_t(i)] = 1;
          AddEvent(clock, fmt::format("motion {} missed by every bank (person {})", id, p.person));
          Detect(fmt::format("person {} is in motion {}, which no bank has", p.person, id));
        }
      }
    }
    // The referee's motions repeating a step (the "count goes 1, 2, 2, 2 ..." reports): one motion (not standing) four
    // times within 6 s - his idle 191 / 192 come 4-9 s apart, a count's steps under a second
    if (g_told_refloop < 2) {
      std::vector<std::pair<uint32_t, uint32_t>> ref;  // (motion, clock), newest first
      for (uint32_t k = g_event_n; k-- > 0 && g_event_n - k <= kEvents && ref.size() < 16;) {
        const Event& e = g_events[k % kEvents];
        if (e.text.rfind("referee motion ", 0) == 0) ref.emplace_back(uint32_t(std::atoi(e.text.c_str() + 15)), e.clock);
      }
      if (!ref.empty() && ref[0].first != kStanding && ref[0].second == clock) {
        int same = 0;
        for (const auto& [m, c] : ref)
          if (m == ref[0].first && clock - c <= 360) ++same;
        if (same >= 4) {
          ++g_told_refloop;
          Detect(fmt::format("the referee repeats motion {} {} times within 6 s", ref[0].first, same));
        }
      }
    }
    // Weapons, every 10 updates: made, picked up, dropped, gone (broken / removed). The holder is the person whose
    // held object (+1828) is the weapon's id (+1152); the weapon's +44 is only its state (8 taken up, 12 in hand, 2 ...),
    // which the box once printed as the person (a 1v1 online box: "picked up by person 8 / 12").
    const auto Holder = [&](uint32_t o) -> uint32_t {
      const uint32_t id = Rd32(base + o + 1152);
      if (id == ~0u) return 0xFF;  // (-1: a person's "nothing held")
      for (uint32_t p = 0; p < 9; ++p)
        if (const uint32_t c = Rd32(base + kChars + p * 4); c && Rd32(base + c + 1828) == id) return p;
      return 0xFF;
    };
    if (clock % 10 == 0)
      for (uint32_t i = 0; i < kObjectSlots; ++i) {
        const uint32_t o = Rd32(base + kObjects + i * 4);
        const uint32_t model = o ? Rd32(base + o + 80) : 0;
        if (o && model >= 1000) continue;  // (not a weapon)
        if (o != g_object[i]) {
          if (g_object[i] && !o) AddEvent(clock, fmt::format("weapon slot {} gone", i));
          if (o && clock > 60) AddEvent(clock, fmt::format("weapon slot {} made (model {})", i, model));
          g_object[i] = o, g_holder[i] = o ? Holder(o) : 0xFF;
          continue;
        }
        if (!o) continue;
        const uint32_t h = Holder(o);
        if (h != g_holder[i])
          AddEvent(clock, h == 0xFF ? fmt::format("weapon slot {} (model {}) dropped by person {}", i, model, g_holder[i])
                                    : fmt::format("weapon slot {} (model {}) picked up by person {}", i, model, h));
        g_holder[i] = h;
      }
  }
  std::vector<std::string> pending;
  pending.swap(g_pending);
  for (const auto& why : pending) MatchBoxLog(why.c_str());
  if (g_test_crash) {
    REXLOG_WARN("[svr2011] box: test - a fault on the world update's thread");
    rex::FlushLogging();
    *static_cast<volatile int*>(nullptr) = 1;
  }
}

std::string MatchBoxText(const char* why, bool full) {
  // (names and mods: the match line's, match_diag.cpp - before the box's lock)
  const auto people = g_base ? MatchPeople(g_base) : std::vector<MatchPerson>{};
  std::lock_guard lock(g_box);
  if (!g_on) return {};
  uint8_t* base = g_base;
  std::string s = fmt::format("match box ({}), match {}, clock {}\n", why, g_match_number, g_last_clock);
  const std::string manifest = ArenaModManifest();
  std::string arena_mod;
  if (const size_t at = manifest.find("name="); at != std::string::npos)
    arena_mod = manifest.substr(at + 5, manifest.find('\n', at) - at - 5);
  s += fmt::format("  rule {:02X}, arena {}{}, frame rate {}, {}, CPU tab: reversal chance {} rates {} damage {} pin {} momentum {}"
                   " (-1: the game's); {}\n",
                   base ? base[kLive] : 0, base ? Rd32(base + kLive + 64) : 0, arena_mod.empty() ? "" : " - mod " + arena_mod,
                   REXCVAR_GET(frame_rate), P2POnlineMode() ? "online" : "offline", REXCVAR_GET(cpu_reversal_chance),
                   REXCVAR_GET(cpu_reversal_rates), REXCVAR_GET(cpu_damage_level), REXCVAR_GET(cpu_pin_level),
                   REXCVAR_GET(cpu_momentum_level), svr2011::SmartTuningLine());
  s += fmt::format("  camera: {} (mode {}), eye ({:.0f}, {:.0f}, {:.0f})", g_cam.cut ? std::string("cut") : CameraKind(g_cam.lr), g_cam.mode, g_eye_x.load(),
                   g_eye_y.load(), g_eye_z.load());
  if (g_cam.cut)
    s += fmt::format(", a cut since clock {} ({}){}", g_cam.cut_clock, CutMotions(),
                     g_cam.ended_clock ? fmt::format(", its move ended at clock {}", g_cam.ended_clock) : std::string());
  s += "\n";
  const uint32_t show = full ? kMotions : 8;
  for (const Person& p : g_people) {
    if (!p.ch) continue;
    std::string name = "?", mod;
    for (const auto& m : people)
      if (m.person == p.person) name = m.name, mod = m.mod;
    if (name == "?") {  // (not in the match's own list: its roster record as it was seen - logs and reports only)
      const std::string folder = p.superstar != 0xFFFF ? svr2011::SuperstarModFolder(p.superstar) : std::string();
      name = p.no_record ? "? (no roster record)"
             : p.superstar == 0xFFFF ? std::string("?")
             : fmt::format("? (superstar {}{}{})", p.superstar, p.roster_name.empty() ? "" : " " + p.roster_name,
                           folder.empty() ? "" : ", mod " + folder);
    }
    s += fmt::format("  person {} {}{}: motion {} ({}), at ({:.0f}, {:.0f}, {:.0f})\n", p.person, name,
                     mod.empty() ? "" : " - mod " + mod, p.motion, State(p.motion), p.x, p.y, p.z);
    std::string seq;
    std::vector<std::string> moves;
    for (uint32_t k = p.n > show ? p.n - show : 0; k < p.n; ++k) {
      const MotionNote& m = p.at(k);
      seq += fmt::format("{}{}@{}", seq.empty() ? "" : " ", m.motion, m.clock);
      const std::string mv = m.move ? MoveText(m.move, m.slot) : std::string("-");
      if (mv == "-") continue;
      moves.erase(std::remove(moves.begin(), moves.end(), mv), moves.end());
      moves.push_back(mv);
    }
    s += "    motions (motion@clock): " + seq + "\n";
    if (moves.size() > 8) moves.erase(moves.begin(), moves.end() - 8);
    std::string ml;
    for (const auto& m : moves) ml += (ml.empty() ? "" : " | ") + m;
    s += "    moves: " + (ml.empty() ? std::string("-") : ml) + "\n";
  }
  const uint32_t ev = full ? kEvents : 12;
  std::string evs;
  for (uint32_t k = g_event_n > ev ? g_event_n - ev : 0; k < g_event_n; ++k)
    evs += fmt::format("    {} {}\n", g_events[k % kEvents].clock, g_events[k % kEvents].text);
  s += "  events (clock text):\n" + (evs.empty() ? std::string("    -\n") : evs);
  return s;
}

void MatchBoxCameraView(uint32_t lr, uint32_t camera, float eye_x, float eye_y, float eye_z) {
  g_view_lr.store(lr, std::memory_order_relaxed), g_view_camera.store(camera, std::memory_order_relaxed);
  g_eye_x.store(eye_x, std::memory_order_relaxed), g_eye_y.store(eye_y, std::memory_order_relaxed);
  g_eye_z.store(eye_z, std::memory_order_relaxed);
}

std::string MatchBoxCameraTrail() {
  std::lock_guard lock(g_box);
  if (!g_on) return {};
  std::string s = fmt::format(" | cam {} {} eye {:.0f} {:.0f} {:.0f}", g_cam.cut ? std::string("cut") : CameraKind(g_cam.lr),
                              g_cam.mode, g_eye_x.load(), g_eye_y.load(), g_eye_z.load());
  if (g_cam.cut)
    s += fmt::format(" {} {:.0f}s{}", CutMotions(), (g_last_clock - g_cam.cut_clock) / 60.0,
                     g_cam.ended_clock ? fmt::format(" ended {:.0f}s", (g_last_clock - g_cam.ended_clock) / 60.0) : std::string());
  return s;
}

void MatchBoxLog(const char* why) {
  {
    std::lock_guard lock(g_box);
    if (!g_on || g_logged >= 3) return;
    const std::string key = why;
    if (std::find(g_logged_why.begin(), g_logged_why.end(), key) != g_logged_why.end()) return;
    g_logged_why.push_back(key);
    ++g_logged;
  }
  const std::string text = MatchBoxText(why, false);
  MatchRecordBox(text);  // (the match's folder: box.txt - match_record.h)
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = text.find('\n', at);
    REXLOG_WARN("[svr2011] box: {}", text.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
}

void MatchBoxMatchEnded() {
  // (backstage matches, rumbles and rooms have no referee either: a match being recorded is a real one - its folder waits for this end)
  const bool recorded = MatchRecordRuns();
  {
    std::lock_guard lock(g_box);  // (the menu's attract match - no referee - isn't written)
    REXLOG_INFO("[svr2011] box: the match's end (match {}, {}{})", g_match_number, g_on ? "noted" : "not noted",
                g_referee ? "" : recorded ? ", no referee, recorded" : ", no referee: not written");
    if (!g_on || !(g_referee || recorded)) return;
  }
  const std::string text = MatchBoxText("the match's end", true);
  {
    std::lock_guard lock(g_box);
    g_on = false;
  }
  MatchRecordEnded(text);  // (the match's folder: box.txt, match.json complete, done.txt - match_record.h)
  if (text.empty()) return;
  namespace fs = std::filesystem;
  const std::string log = rex::cvar::Query<std::string>("log_file");
  std::error_code ec;
  // (the log's folder: log_file's, else the SDK's own sequential logs in <the current folder>\logs - on Android
  // <the game folder>/logs, the current one being "/")
#if defined(__ANDROID__)
  const fs::path dir = log.empty() ? rex::filesystem::GetExecutableFolder() / "logs" : fs::u8path(log).parent_path();
#else
  const fs::path dir = log.empty() ? fs::current_path(ec) / "logs" : fs::u8path(log).parent_path();
#endif
  // logs\matchbox_<n>.txt: the newest 3 kept (1 newest) - on the side files' thread, no disk waited for at a match's end
  DoLater([dir, text] {
  std::error_code ec;
  for (int k = 3; k > 1; --k) fs::rename(dir / fmt::format("matchbox_{}.txt", k - 1), dir / fmt::format("matchbox_{}.txt", k), ec);
  if (FILE* f = std::fopen((dir / "matchbox_1.txt").string().c_str(), "wb")) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    REXLOG_INFO("[svr2011] box: the match's box in {} ({} bytes)", (dir / "matchbox_1.txt").string(), text.size());
  }
  });
}

void MatchBoxCrashText(FILE* f) {
  MatchRecordCrashText(f);  // (the match's folder, marked unfinished: match_record.h)
  if (!f || !g_box.try_lock()) return;  // (a crash inside the box's own work: no box)
  const bool on = g_on;
  g_box.unlock();
  if (!on) return;
  const std::string text = MatchBoxText("a crash", true);
  std::fputs(text.c_str(), f);
}

}  // namespace svr2011

// A group entrance's swap of its people's info records (report 7c294c crash 094236; with d28ee2 the same family):
// sub_825A7D58(obj) - when obj+40 isn't -1 - walks six entries: a person byte at obj+317 + 24 i (255: none), and for
// each the words at obj+2236 + 20 i + 4 and obj+2236 + 20 byte + 4, each made an info record by sub_82573EC8 (0 if
// none); it copies 52 bytes from both records, adjusts them (sub_8257C040 / sub_8257C060) and writes them back
// crosswise (+8, +12, +13 kept). Nothing else: no return value, obj itself unwritten, the caller doesn't wait on
// it. A record that isn't there (a person the game has no record for - seen with mod superstars: the box's "?") was
// read at guest 0 - a crash. Such an entry is now left out (its byte reads 255 for the call - the game's own "none"),
// the others swapped as before; logged once an entrance.
REX_EXTERN(__imp__sub_825A7D58);
REX_HOOK_RAW(sub_825A7D58) {
  using namespace svr2011;
  const uint32_t obj = ctx.r3.u32;
  // (test aid SVR2011_TEST_ENTRANCE_GUARD_OFF: the game's own call, a missing record and all - the comparison run)
  static const bool guard_off = std::getenv("SVR2011_TEST_ENTRANCE_GUARD_OFF") != nullptr;
  // (test aid SVR2011_TEST_ENTRANCE_PLANT=1: the first group swap of the run gets one bad entry - the first entry in
  // use has its person word made -1, which sub_82573EC8 (an index 0..32, else 0) has no record for: 094236's state.
  // Put back after the call. With GUARD_OFF the game's own crash, else the guard's line)
  static bool plant = std::getenv("SVR2011_TEST_ENTRANCE_PLANT") != nullptr;
  // A scene without a swap of its own (every byte 255: most scenes) gets one for the call: entry 0 with itself. Each
  // call's state is logged, so a run that planted nothing says why.
  // Proven 22 Dec in a Universe scene: guard off = 094236's crash (lr 825A7DE8, r12 827368FC), guard on = the entry
  // left out and the match starts. That proves the guard against the bad entry, not how a player's game gets one:
  // for 094236 the guard stays a potential fix. Without the switch none of this runs.
  uint32_t planted_at = 0, planted_was = 0;
  bool planted_byte = false;
  if (plant && obj >= 0x40000000u) {
    const uint32_t scene = Rd32(base + obj + 40);
    int entry = -1;
    std::string bytes;
    for (int i = 0; i < 6; ++i) {
      const uint8_t k = base[obj + 317 + 24 * i];
      bytes += fmt::format(" {}", k);
      if (k != 255 && entry < 0) entry = i;
    }
    REXLOG_INFO("[svr2011] entrance: test - group swap call ({:08X}): scene {}, person bytes{}", obj, int32_t(scene), bytes);
    if (scene != 0xFFFFFFFFu) {
      plant = false;
      if (entry < 0) {
        entry = 0;
        planted_byte = true;
        base[obj + 317] = 0;
      }
      planted_at = obj + 2236 + 20 * uint32_t(entry) + 4;
      planted_was = Rd32(base + planted_at);
      svrfmt::Wr32(base + planted_at, 0xFFFFFFFFu);
      REXLOG_WARN("[svr2011] entrance: test - a bad entry planted in the group swap ({:08X} entry {}{}, word {:08X} -> "
                  "FFFFFFFF){}", obj, entry, planted_byte ? ", the scene has no swap: one put in" : "", planted_was,
                  guard_off ? " - the guard is off" : "");
    }
  }
  const auto unplant = [&] {
    if (planted_at) svrfmt::Wr32(base + planted_at, planted_was);
    if (planted_byte) base[obj + 317] = 255;
  };
  if (guard_off || !obj || obj < 0x40000000u || Rd32(base + obj + 40) == 0xFFFFFFFFu) {
    __imp__sub_825A7D58(ctx, base);
    unplant();
    return;
  }
  const auto info = [&](uint32_t word) {
    const PPCContext saved = ctx;
    ctx.r3.u64 = word;
    sub_82573EC8(ctx, base);
    const uint32_t r = ctx.r3.u32;
    ctx = saved;
    return r;
  };
  uint8_t was[6];
  std::string bad;
  for (uint32_t i = 0; i < 6; ++i) {
    uint8_t& k = base[obj + 317 + 24 * i];
    was[i] = k;
    if (k == 255) continue;
    const uint32_t a = Rd32(base + obj + 2236 + 20 * i + 4), b = Rd32(base + obj + 2236 + 20 * uint32_t(k) + 4);
    if (info(a) && info(b)) continue;
    bad += fmt::format("{}entry {} (person byte {}, words {:08X} {:08X})", bad.empty() ? "" : ", ", i, k, a, b);
    k = 255;
  }
  __imp__sub_825A7D58(ctx, base);
  for (uint32_t i = 0; i < 6; ++i) base[obj + 317 + 24 * i] = was[i];
  unplant();
  if (!bad.empty()) {
    static uint32_t told_obj = 0;
    static int lines = 0;
    if (told_obj != obj && lines++ < 20) {
      told_obj = obj;
      REXLOG_WARN("[svr2011] entrance: a group entrance's info swap ({:08X}) - no info record for {}: left out "
                  "(reports 094236 / d28ee2)", obj, bad);
    }
  }
}
