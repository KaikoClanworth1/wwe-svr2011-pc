// WWE SmackDown vs. Raw 2011 - controlled tests (debug suite only: docs/CONTROLLED_TESTS.md).
//
// dbg_test=<file>[;<file>...] with dbg_boot=match: each file is one test - a set-up, steps and what must happen - run
// in the booted match, one after the other. No CPU takes part: every person is a "player" whose pad is this file's
// (dbg_match pads=0,1,...), so a person nobody gives a step stands still, and is hit, grappled and pinned as any
// player is. Nothing of the game's own logic is changed: places are written once at the set-up (as the game's
// SVR2011_TEST_PLACE aid does), weapons made with the game's own call, the rest is pad input.
//
// A test file, one command a line ('#' a comment; pN = person 1-6; frames = match frames, 60 a second):
//   name <text>                 (default: the file's name)
//   match <dbg_match line>      (the runner's: people=..., arena=, rule= - tools/dev/ctest.ps1; not read here)
//   seed <n>                    (the runner's: SVR2011_TEST_RAND_SEED)
//   mods <folder,...> / args <game options>   (the runner's: Mods folders to load, more --options)
//   limit <frames>              the whole test's time limit from its set-up (default 1800)
//   start [rule <hex>] [people <n>]   for a match the MENUS start (a svrtest script; no dbg_boot=match): the test
//                               waits, taking no pad, until a match with that live rule and that many people runs
//   pads <a>,<b>,...            the pad (0-3, -1 none) that plays person 1, 2, ... - as svrtest's --pads / --ports
//                               gave them; "pN press" goes to that pad (default: person N's is pad N-1). Two people
//                               on one pad (tag partners) share its presses.
//   ready <n>,<n>,...           who must stand before the test begins (default: everyone; a tag partner waiting on
//                               the apron - motions 7010 / 7015 - counts as ready without it)
//   health pN <n> [keep]        each of his four body parts' health to n (stats +56..+62); keep: written again at
//                               every update until the test ends (a hold's damage and the game's recovery undone)
//   place pN <where> [face pM | yaw <radians>]     put there and held there while he stands idle - until his first
//                               other motion (a press of his, a hit taken): an idle stance keeps its own base, and
//                               the game put a man placed for 10 frames only back where he stood (first run, 23
//                               Dec). <where>: <x>,<z> (inside the ropes: the
//                               mat, else the floor), centre, corner1-4, apron1-4, floor1-4 (sides: 1 +z, 2 +x, 3 -z,
//                               4 -x; corners: 1 +x+z, 2 +x-z, 3 -x-z, 4 -x+z), or "by pM <distance> [front|behind]"
//   weapon <model | mod:<folder>> <where>   a weapon lying there (a model the match loaded; a weapon mod by its folder)
//   state / give / damage / momentum ...    FAIL "not supported yet" (kept as words so no test thinks it has them)
//   pN press <buttons> [frames] buttons down for that many frames (9), then up; the script goes on when they are up
//   pN hold <buttons>           down until "pN release"; "pN hold" alone / "pN release": all up, sticks too
//   pN stick <L|R> <x> <y> [frames]   -1..1; without frames until release
//   pN trigger <L|R> <0-1> [frames]
//   wait <condition> [within <frames>]   FAIL when it doesn't come in time (default: the test's limit)
//   need <condition> [within <frames>]   as wait, for the set-up: when it doesn't come the test is NOT RUN - neither
//                               passed nor failed (what is tested was never reached)
//   expect <condition>          FAIL when it isn't so now
//   frames <n>                  n frames pass
//   mark                        "reacts" counts from here (every "press" marks too)
//   shot                        a picture (dbg_out\shot_9NNNNN.png)
//   find pN <x>,<z>             research: where in his data (his own 4096 bytes and each block one of its pointers
//                               leads to, 2048 bytes) the place x, ?, z is kept - to the log and the trace. For the
//                               base a paired move starts from, which "place" doesn't move (23 Dec: a placed man
//                               hit with a chair was put back at his old spot by the hit's two-person motion)
//   option dq off               the live match's disqualification setting off (set-up aid; see the guide)
//   wall on | off               on: the steps count pad reads, not match frames - for a paused game (the pause menu:
//                               "p1 press START", then presses) and across a restart of the match; off again after
//   snap pN / diff pN           research: a copy of his data (his own 4096 bytes and his stats block), and later what
//                               differs from it (pointers left out) - what a hit leaves behind that a reset must undo
//   hotkey <key> [ms]           a free-camera key (free_cam.h FreeCamScriptKey: F6 on / keep, F5 game camera, F7 no
//                               UI, W A S D Q E, arrows, [ ] zoom) - timed by the wall clock: for pictures only
// <buttons>: A B X Y LB RB LS RS START BACK UP DOWN LEFT RIGHT joined with '+'.
// <condition> (with "not" before it: the opposite):
//   pN motion <id>[,<id>...]    his motion (+212) is one of them
//   pN standing                 motion 0 / 20 / 20400 / 20500
//   pN reacts                   since the last mark he left his standing motions (a hit, a grapple: a passive person)
//   pN holds                    something in hand (+1828 not -1)
//   pN hurt [<n> | =<n>]        since the last mark his health (the four body parts' sum, stats +56..+62) went down
//                               (by at least n / by exactly n)
//   pN near pM <distance>       their places that close (x, z)
//   pN at <x>,<z> <distance>
//   pN area <n>                 +444 (0 the ring, 1 outside)
// Each test ends with one log line - "SVRTEST: PASS <name> (<frames> frames)", "SVRTEST: FAIL <name>: step <line
// no> '<line>': <why> [<people's states>]" or "SVRTEST: NOTRUN <name>: ..." (a "need" that didn't come; the people
// not all standing before the test) - appended to <dbg_out>\ctest.txt too; a FAIL takes a picture
// (shot_999NNN.png). Each test also leaves <dbg_out>\<n>_<name>.trace.txt - every motion and health change with its
// frame and place - and the PASS / FAIL line carries the trace's hash: two runs of a controlled test have the same.
// A word a test file has that isn't known here fails the test at its start: nothing is skipped silently.
// Between two tests of one start the people's health goes back to the bell's and weapons lying in the ring are put
// far out (ResetBetween: what it can't reset is listed there).
// A test whose name starts with "_" is a helper (the runner's --between file: e.g. the pause menu's restart): its
// line is "AUX <name> ..." and no reset is done round it.
// After the last test the game ends itself.

#include "debug_suite/debug_suite.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "crowd_fight.h"
#include "free_cam.h"
#include "weapon_mods.h"
#include "frame_rate.h"
#include "../../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_STRING(dbg_test, "", "Debug", "SVRDBG: controlled test files (a;b;c), run in dbg_boot=match's match");

namespace svr2011::dbg {
namespace {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::WrF;

constexpr uint32_t kChars = 0x82E3CC50, kMatchFrames = 0x82E3CD0C;
constexpr float kRopes = 28.8f, kMat = -12.0f;
constexpr uint32_t kHoldPlace = 10;

struct Pad {
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};
struct Timed {  // (a press / stick / trigger with frames: undone when they are over)
  uint32_t until = 0;
  uint16_t buttons = 0;
  bool lstick = false, rstick = false, ltrig = false, rtrig = false;
};
struct Step {
  int line = 0;
  std::string text;
  std::vector<std::string> w;
};
struct Test {
  std::string name, file, bad;  // (bad: a line not understood - the test fails at its start)
  uint32_t limit = 1800;
  int start_rule = -1, start_people = 0;  // ("start rule 03 people 5": the match the test waits for)
  uint32_t ready = 0x3F;                  // ("ready 1,2,5": who must stand before the test begins)
  int pad_of[6] = {0, 1, 2, 3, -1, -1};   // ("pads 0,2,0,2,1": the pad that plays each person)
  std::vector<Step> steps;
};
struct Placed {
  uint32_t f = 0, until = 0;
  float x = 0, y = 0, z = 0, yaw = 0;
  uint8_t area = 0;
};
struct Seen {  // (the trace: a person's last motion, health and place)
  uint32_t motion = ~0u;
  int health = -1;
  float x = 0, z = 0;
  bool placed_now = false;  // (a "place" this update: its move is no jump)
};

// Each person's motion root: the 'CMMD' component's data of *(person + 2596), +176 / +180 / +184 - what the start of
// his next motion re-bases him on (sub_82396250), and what the game's own placers write (the match start's
// sub_822AD738, sub_8237DA18). Found and proven by the HCTP rooms' code (branch hctp-full-fix, hctp/fighter.cpp
// PlaceRoot); without it a placed man was drawn at his new place and hit, thrown and paired from his old one
// (chair_light_miss, 23 Dec). Looked up once an update, where there is a ctx for the game's own lookup.
uint32_t g_root[6] = {};
uint32_t CompData(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t tag) {
  if (comp < 0x10000u || comp >= 0xF0000000u) return 0;
  const auto saved = ctx;
  ctx.r3.u64 = comp, ctx.r4.u64 = tag;
  sub_8269DFB0(ctx, base);
  const uint32_t c = ctx.r3.u32;
  ctx = saved;
  const uint32_t data = c ? Rd32(base + c + 24) : 0;
  return data >= 0x10000u && data < 0xF0000000u ? data : 0;
}

std::vector<Test> g_tests;
std::atomic<bool> g_active{false};   // (tests left)
std::atomic<bool> g_running{false};  // (a test runs: pad 1 is the tests' too - before it the boot's own presses)
std::recursive_mutex g_pad_mutex;
Pad g_pads[4];

// (the game thread's)
size_t g_test = 0, g_step = 0;
bool g_started = false, g_all_done = false;
uint32_t g_start_frame = 0, g_step_since = 0, g_frames_until = 0, g_last_frame = 0, g_quit_frames = 0;
uint32_t g_now = 0;                  // (the steps' clock: one a match frame; with "wall on" one a pad read)
bool g_wall = false;
std::vector<uint32_t> g_made;        // (weapon objects the tests made: what the reset between tests moves away)
std::vector<uint8_t> g_snap[6];      // ("snap pN": his own 4096 bytes, then 512 of his stats block)
std::vector<Timed> g_timed[4];
bool g_left_standing[6] = {};
int g_mark_health[6] = {};
int g_keep_health[6] = {-1, -1, -1, -1, -1, -1};  // ("health pN <n> keep")
Seen g_seen[6];
std::string g_trace;
Placed g_placed[6];
int g_pass = 0, g_fail = 0, g_not_run = 0;

bool Standing(uint32_t m) { return m == 0 || m == 20 || m == 20400 || m == 20500; }
uint32_t Char(uint8_t* base, int p) { return p >= 0 && p < 6 ? Rd32(base + kChars + uint32_t(p) * 4) : 0; }

// "p1".."p6" -> 0..5, else -1.
int Person(const std::string& s) {
  return s.size() == 2 && (s[0] == 'p' || s[0] == 'P') && s[1] >= '1' && s[1] <= '6' ? s[1] - '1' : -1;
}

uint16_t Buttons(const std::string& s, bool& ok) {
  static const std::pair<const char*, uint16_t> kNames[] = {
      {"UP", 0x1}, {"DOWN", 0x2}, {"LEFT", 0x4}, {"RIGHT", 0x8}, {"START", 0x10}, {"BACK", 0x20}, {"LS", 0x40},
      {"RS", 0x80}, {"LB", 0x100}, {"RB", 0x200}, {"A", 0x1000}, {"B", 0x2000}, {"X", 0x4000}, {"Y", 0x8000}};
  uint16_t b = 0;
  std::stringstream list(s);
  std::string one;
  while (std::getline(list, one, '+')) {
    bool found = false;
    for (const auto& [name, bit] : kNames)
      if (one == name) b |= bit, found = true;
    if (!found) ok = false;
  }
  return b;
}

bool Pair(const std::string& s, float& a, float& b) { return std::sscanf(s.c_str(), "%f,%f", &a, &b) == 2; }

// His health: the four body parts' left (stats *(+2572) +56..+62, i16 each; +64..+70 what they had at the bell - as
// cpu_smart.cpp and backstage_normal.cpp read them). -1: no stats.
int Health(const uint8_t* base, uint32_t c) {
  const uint32_t stats = c ? Rd32(base + c + 2572) : 0;
  if (!stats) return -1;
  int left = 0;
  for (uint32_t k = 0; k < 8; k += 2) left += int(int16_t(uint16_t(base[stats + 56 + k] << 8 | base[stats + 57 + k])));
  return left;
}

uint32_t Fnv(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char ch : s) h = (h ^ ch) * 16777619u;
  return h;
}

// A place from word `at` on: <x>,<z> | centre | corner1-4 | apron1-4 | floor1-4 | by pM <distance> [front|behind].
// `used`: the words taken (0: not understood). The apron is at the mat's height outside the ropes (area 1).
constexpr float kCorner = 22.0f, kApron = 31.5f, kFloor = 46.0f;
size_t Where(uint8_t* base, const std::vector<std::string>& w, size_t at, Placed& p) {
  if (at >= w.size()) return 0;
  const std::string& s = w[at];
  static const float kSide[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}}, kDiag[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
  const int n = !s.empty() && s.back() >= '1' && s.back() <= '4' ? s.back() - '1' : -1;
  const std::string head = n >= 0 ? s.substr(0, s.size() - 1) : s;
  if (s == "centre" || s == "center") return p.x = 0, p.z = 0, p.y = kMat, p.area = 0, 1;
  if (head == "corner" && n >= 0) return p.x = kDiag[n][0] * kCorner, p.z = kDiag[n][1] * kCorner, p.y = kMat, p.area = 0, 1;
  if (head == "apron" && n >= 0) return p.x = kSide[n][0] * kApron, p.z = kSide[n][1] * kApron, p.y = kMat, p.area = 1, 1;
  if (head == "floor" && n >= 0) return p.x = kSide[n][0] * kFloor, p.z = kSide[n][1] * kFloor, p.y = 0.f, p.area = 1, 1;
  if (s == "by" && at + 2 < w.size()) {
    // (in front of the other: on the line his facing points along; behind: the other way. A yaw of 0 faces -z: the
    // facing is (-sin, -cos) - seen in the first probe, 23 Dec: a man the game turned to a chair toward +x+z of him
    // had yaw -2.28, and the bell's face-off has the two yaws pointing away from each other by (sin, cos))
    const uint32_t o = Char(base, Person(w[at + 1]));
    if (!o) return 0;
    const bool behind = at + 3 < w.size() && w[at + 3] == "behind", front = at + 3 < w.size() && w[at + 3] == "front";
    const float d = std::strtof(w[at + 2].c_str(), nullptr) * (behind ? -1.f : 1.f), yaw = RdF(base + o + 276);
    p.x = RdF(base + o + 288) - std::sin(yaw) * d, p.z = RdF(base + o + 296) - std::cos(yaw) * d;
    p.y = RdF(base + o + 292), p.area = base[o + 444];
    return behind || front ? 4 : 3;
  }
  if (!Pair(s, p.x, p.z)) return 0;
  const bool ring = std::fabs(p.x) < kRopes && std::fabs(p.z) < kRopes;
  p.y = ring ? kMat : 0.f, p.area = ring ? 0 : 1;
  return 1;
}

// His place (+288..+296), facing (+276), the body's place and its two copies (crowd_fight.cpp PutBody), and the
// area (+444: 0 the ring, 1 outside).
void Put(PPCContext& ctx, uint8_t* base, const Placed& p) {
  // (the game's own "put him at x, y, z": sub_8237DA18(person, x, y, z) - his place, his body's and his motion
  // root's, as the game does it wherever it moves a man itself; then what it leaves, below)
  {
    const auto saved = ctx;
    ctx.r3.u64 = p.f;
    ctx.f1.f64 = p.x, ctx.f2.f64 = p.y, ctx.f3.f64 = p.z;
    sub_8237DA18(ctx, base);
    ctx = saved;
  }
  // (the root first: x and z; its height - the hips' - moves by as much as his own does)
  for (int i = 0; i < 6; ++i)
    if (Rd32(base + kChars + uint32_t(i) * 4) == p.f && g_root[i]) {
      const float dy = p.y - RdF(base + p.f + 292);
      WrF(base + g_root[i] + 176, p.x), WrF(base + g_root[i] + 184, p.z);
      if (std::fabs(dy) > 0.01f) WrF(base + g_root[i] + 180, RdF(base + g_root[i] + 180) + dy);
    }
  WrF(base + p.f + 288, p.x), WrF(base + p.f + 292, p.y), WrF(base + p.f + 296, p.z);
  WrF(base + p.f + 276, p.yaw);
  if (const uint32_t body = Rd32(base + p.f + 304))
    for (uint32_t at : {0u, 704u, 768u}) WrF(base + body + at, p.x), WrF(base + body + at + 4, p.y), WrF(base + body + at + 8, p.z);
  base[p.f + 444] = p.area;
}

// The weapon object nearest to a person (the 72 slots at 0x82DE0220: place +288.., model +80, state +44 - 0xFF none,
// 8 being taken, 12 in hand): how far, and how many degrees off his facing it lies - a press that picks nothing up
// explains itself.
std::string NearestWeapon(uint8_t* base, uint32_t c) {
  constexpr uint32_t kWeapons = 0x82DE0220;
  float best = 1e30f;
  std::string s = "no weapon object";
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + kWeapons + i * 4);
    if (w < 0x40000000u || (w & 3)) continue;
    const float dx = RdF(base + w + 288) - RdF(base + c + 288), dz = RdF(base + w + 296) - RdF(base + c + 296);
    const float d = std::sqrt(dx * dx + dz * dz);
    if (!(d < best)) continue;
    if (RdF(base + w + 288) == 0.f && RdF(base + w + 296) == 0.f && base[w + 44] == 0xFF) continue;  // (the stock's hidden ones)
    float off = (std::atan2(-dx, -dz) - RdF(base + c + 276)) * 57.29578f;
    while (off > 180.f) off -= 360.f;
    while (off < -180.f) off += 360.f;
    best = d;
    s = fmt::format("nearest weapon slot {} model {} state {} at {:.1f},{:.1f},{:.1f}: {:.1f} away, {:.0f} deg off his facing, "
                    "height {:+.1f}, area {}", i, Rd32(base + w + 80), base[w + 44], RdF(base + w + 288), RdF(base + w + 292),
                    RdF(base + w + 296), d, off, RdF(base + w + 292) - RdF(base + c + 292), base[w + 444]);
  }
  return s;
}

std::string States(uint8_t* base) {
  std::string s;
  for (int p = 0; p < 6; ++p)
    if (const uint32_t c = Char(base, p))
      s += fmt::format("{}p{} motion {} at {:.1f},{:.1f} yaw {:.2f} holds {} health {}", s.empty() ? "" : "; ", p + 1,
                       Rd32(base + c + 212), RdF(base + c + 288), RdF(base + c + 296), RdF(base + c + 276),
                       int32_t(Rd32(base + c + 1828)), Health(base, c));
  return s;
}

void Tell(const std::string& line) {
  REXLOG_WARN("SVRTEST: {}", line);
  std::ofstream f(OutFolder() / "ctest.txt", std::ios::binary | std::ios::app);
  f << line << "\n";
}

void Release(int pad) {
  std::lock_guard<std::recursive_mutex> lock(g_pad_mutex);
  g_pads[pad] = Pad{};
  g_timed[pad].clear();
}

// The test's trace to its file; its hash for the result line.
std::string EndTrace() {
  const Test& t = g_tests[g_test];
  std::ofstream f(OutFolder() / fmt::format("{}_{}.trace.txt", g_test + 1, t.name), std::ios::binary | std::ios::trunc);
  f << g_trace;
  // (the hash: of what must be the same in every run of the test - not the reset's line, which only a test after
  // another one has, nor the text after a press's " | " and the slot of the weapon in a hand, which depend on how
  // many weapons were made before)
  std::string same;
  std::istringstream lines(g_trace);
  for (std::string line; std::getline(lines, line);) {
    if (line.rfind("0 reset:", 0) == 0) continue;
    if (const size_t bar = line.find(" | "); bar != std::string::npos) line.erase(bar);
    same += std::regex_replace(line, std::regex("holds [0-9]+"), "holds w") + "\n";
  }
  return fmt::format("{:08X}", Fnv(same));
}

void NextTest(uint8_t* base, uint32_t frames) {
  for (int i = 0; i < 4; ++i) Release(i);
  ++g_test, g_step = 0, g_started = false, g_start_frame = 0;
  g_wall = false;
  g_running = false;
  std::fill(std::begin(g_keep_health), std::end(g_keep_health), -1);
  if (g_test >= g_tests.size()) {
    g_all_done = true, g_quit_frames = frames;
    Tell(fmt::format("DONE {} passed, {} failed, {} not run", g_pass, g_fail, g_not_run));
  }
  (void)base;
}

void Fail(uint8_t* base, uint32_t frames, const std::string& why, bool not_run = false) {
  const Test& t = g_tests[g_test];
  const Step* s = g_step < t.steps.size() ? &t.steps[g_step] : nullptr;
  const bool aux = !t.name.empty() && t.name[0] == '_';
  Tell(fmt::format("{} {}: {}{} [{}] (trace {})", aux ? "AUX-FAILED" : not_run ? "NOTRUN" : "FAIL", t.name,
                   s && g_started ? fmt::format("step {} '{}': ", s->line, s->text) : std::string(), why, States(base),
                   EndTrace()));
  if (!aux) ++(not_run ? g_not_run : g_fail);
  RequestShot(999000 + int(g_test));
  NextTest(base, frames);
}

// A condition from word `at` on: 1 so, 0 not so, -1 not understood. `used`: the words it took.
int Cond(uint8_t* base, const std::vector<std::string>& w, size_t at, size_t& used) {
  bool negate = false;
  size_t i = at;
  if (i < w.size() && w[i] == "not") negate = true, ++i;
  if (i + 1 >= w.size()) return -1;
  const int p = Person(w[i]);
  const uint32_t c = Char(base, p);
  const std::string& what = w[i + 1];
  if (p < 0) return -1;
  int r = -1;
  size_t n = 2;
  const uint32_t motion = c ? Rd32(base + c + 212) : 0;
  if (what == "standing") {
    r = c && Standing(motion);
  } else if (what == "reacts") {
    r = g_left_standing[p];
  } else if (what == "holds") {
    r = c && int32_t(Rd32(base + c + 1828)) != -1;
  } else if (what == "hurt") {
    // ("hurt": by 1 or more; "hurt 5": by 5 or more; "hurt =5": by exactly 5)
    const int lost = c ? g_mark_health[p] - Health(base, c) : 0;
    if (i + 2 < w.size() && w[i + 2] != "within" && (w[i + 2][0] == '=' || std::isdigit(static_cast<unsigned char>(w[i + 2][0])))) {
      const bool exact = w[i + 2][0] == '=';
      const int want = std::atoi(w[i + 2].c_str() + (exact ? 1 : 0));
      r = exact ? lost == want : lost >= want, n = 3;
    } else {
      r = lost >= 1;
    }
  } else if (what == "motion" && i + 2 < w.size()) {
    r = 0, n = 3;
    std::stringstream list(w[i + 2]);
    std::string one;
    while (std::getline(list, one, ','))
      if (c && uint32_t(std::strtoul(one.c_str(), nullptr, 10)) == motion) r = 1;
  } else if (what == "area" && i + 2 < w.size()) {
    r = c && base[c + 444] == uint8_t(std::atoi(w[i + 2].c_str())), n = 3;
  } else if (what == "near" && i + 3 < w.size()) {
    const uint32_t o = Char(base, Person(w[i + 2]));
    n = 4;
    if (c && o) {
      const float dx = RdF(base + c + 288) - RdF(base + o + 288), dz = RdF(base + c + 296) - RdF(base + o + 296);
      r = std::sqrt(dx * dx + dz * dz) <= std::strtof(w[i + 3].c_str(), nullptr);
    } else {
      r = 0;
    }
  } else if (what == "at" && i + 3 < w.size()) {
    float x = 0, z = 0;
    n = 4;
    if (!Pair(w[i + 2], x, z)) return -1;
    if (c) {
      const float dx = RdF(base + c + 288) - x, dz = RdF(base + c + 296) - z;
      r = std::sqrt(dx * dx + dz * dz) <= std::strtof(w[i + 3].c_str(), nullptr);
    } else {
      r = 0;
    }
  }
  if (r < 0) return -1;
  used = (i - at) + n;
  return negate ? !r : r;
}

// Between two tests of one start: the people's health back to what they had at the bell (stats +64.. into +56..),
// and every weapon lying about put far out on the floor (place and area only: a lying weapon has no motion of its
// own to put it back), so the next test finds the ring as the first did. What it does goes into the trace. Not
// reset: momentum, limb states, a weapon still in a hand (a test ends with its hands empty), a broken weapon.
void ResetBetween(uint8_t* base) {
  constexpr uint32_t kWeapons = 0x82DE0220;
  std::string told;
  for (int p = 0; p < 6; ++p) {
    const uint32_t c = Char(base, p), stats = c ? Rd32(base + c + 2572) : 0;
    if (!stats) continue;
    const int was = Health(base, c);
    std::memcpy(base + stats + 56, base + stats + 64, 8);
    if (Health(base, c) != was) told += fmt::format(" p{} health {} -> {}", p + 1, was, Health(base, c));
    if (int32_t(Rd32(base + c + 1828)) != -1) told += fmt::format(" p{} STILL HOLDS a weapon", p + 1);
  }
  int moved = 0;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + kWeapons + i * 4);
    // (only weapons a test made, lying free: the match's own - the steps, the bell's things - stay where they are)
    if (!w || std::find(g_made.begin(), g_made.end(), w) == g_made.end() || base[w + 44] != 0xFF) continue;
    if (std::fabs(RdF(base + w + 288)) > 80.f) continue;  // (away already)
    WrF(base + w + 288, 90.f + float(moved) * 4.f), WrF(base + w + 292, 0.f), WrF(base + w + 296, 90.f);
    base[w + 444] = 1;
    ++moved;
    told += fmt::format(" weapon slot {} (model {}) away", i, Rd32(base + w + 80));
  }
  g_trace += "0 reset:" + (told.empty() ? std::string(" nothing to do") : told) + "\n";
  REXLOG_INFO("SVRTEST: reset between tests:{}", told.empty() ? std::string(" nothing to do") : told);
}

void Mark(uint8_t* base) {
  std::fill(std::begin(g_left_standing), std::end(g_left_standing), false);
  for (int p = 0; p < 6; ++p) g_mark_health[p] = Health(base, Char(base, p));
}

// One step: true when it is done (the next one runs the same frame), false to stay on it. A failure moves on to the
// next test itself.
enum class Did { kDone, kWaits, kFailed };
Did Run(PPCContext& ctx, uint8_t* base, uint32_t frames, const Step& s) {
  const auto& w = s.w;
  const auto bad = [&](const char* why) {
    Fail(base, frames, why);
    return Did::kFailed;
  };
  if (w[0] == "name" || w[0] == "match" || w[0] == "seed" || w[0] == "limit" || w[0] == "mods" || w[0] == "args" ||
      w[0] == "start" || w[0] == "pads" || w[0] == "ready")
    return Did::kDone;  // (the runner's lines, and the ones read when the file is)
  if (w[0] == "health") {
    const int p = w.size() >= 3 ? Person(w[1]) : -1;
    const uint32_t c = Char(base, p), stats = c ? Rd32(base + c + 2572) : 0;
    if (p < 0 || !stats || (w.size() == 4 && w[3] != "keep") || w.size() > 4) return bad("health pN <n> [keep]");
    const int was = Health(base, c), n = std::clamp(std::atoi(w[2].c_str()), 0, 32767);
    for (uint32_t k = 0; k < 8; k += 2) base[stats + 56 + k] = uint8_t(n >> 8), base[stats + 57 + k] = uint8_t(n);
    if (w.size() == 4) g_keep_health[p] = n;
    g_trace += fmt::format("{} health p{} {} each part{} (was {} in all)\n", frames - g_start_frame, p + 1, n,
                           w.size() == 4 ? ", kept" : "", was);
    return Did::kDone;
  }
  if (w[0] == "mark") return Mark(base), Did::kDone;
  if (w[0] == "option") {
    // ("option dq off": the live match's disqualification setting +27 to 0, as a No DQ match has it - a set-up aid
    // for weapon tests in a booted match, whose settings the select screens didn't make; it is in the trace)
    if (w.size() != 3 || w[1] != "dq" || w[2] != "off") return bad("option dq off is the only option");
    g_trace += fmt::format("{} option dq off (was {})\n", frames - g_start_frame, base[0x82E3DE00u + 27]);
    base[0x82E3DE00u + 27] = 0;
    return Did::kDone;
  }
  if (w[0] == "state" || w[0] == "give" || w[0] == "damage" || w[0] == "momentum") return bad("not supported yet");
  if (w[0] == "shot") {
    static int n = 0;
    return RequestShot(900000 + n++), Did::kDone;
  }
  if (w[0] == "hotkey" && w.size() >= 2) {  // (the free camera's keys, as script_input.h's "hotkey": F6, ], W ...)
    if (!svr2011::FreeCamScriptKey(w[1].c_str(), w.size() >= 3 ? std::atoi(w[2].c_str()) : 0)) return bad("unknown hotkey");
    return Did::kDone;
  }
  if (w[0] == "wall" && w.size() == 2 && (w[1] == "on" || w[1] == "off")) {
    g_wall = w[1] == "on";
    g_trace += fmt::format("{} wall {}\n", frames - g_start_frame, w[1]);
    return Did::kDone;
  }
  if ((w[0] == "snap" || w[0] == "diff") && w.size() == 2) {
    const int p = Person(w[1]);
    const uint32_t c = Char(base, p), stats = c ? Rd32(base + c + 2572) : 0;
    if (!c) return bad("no such person");
    std::vector<uint8_t> now(4096 + 512, 0);
    std::memcpy(now.data(), base + c, 4096);
    if (stats && svr2011::GuestReadable(stats) && svr2011::GuestReadable(stats + 511)) std::memcpy(now.data() + 4096, base + stats, 512);
    if (w[0] == "snap") {
      g_snap[p] = std::move(now);
      return Did::kDone;
    }
    if (g_snap[p].size() != now.size()) return bad("diff pN needs a snap pN before it");
    const auto word = [](const std::vector<uint8_t>& v, size_t o) { return uint32_t(v[o]) << 24 | uint32_t(v[o + 1]) << 16 | uint32_t(v[o + 2]) << 8 | v[o + 3]; };
    const auto pointer = [](uint32_t v) { return v >= 0x40000000u && v < 0xC0000000u && !(v & 3); };
    std::string out;
    int n = 0;
    for (size_t o = 0; o + 4 <= now.size(); o += 4) {
      const uint32_t a = word(g_snap[p], o), b = word(now, o);
      if (a == b || pointer(a) || pointer(b)) continue;
      if (++n > 140) continue;
      float fa, fb;
      std::memcpy(&fa, &a, 4), std::memcpy(&fb, &b, 4);
      const bool flt = std::fabs(fa) > 1e-4f && std::fabs(fa) < 1e5f && std::fabs(fb) > 1e-4f && std::fabs(fb) < 1e5f;
      out += o < 4096 ? fmt::format(" +{}:", o) : fmt::format(" stats+{}:", o - 4096);
      out += flt ? fmt::format("{:.2f}>{:.2f}", fa, fb) : fmt::format("{:X}>{:X}", a, b);
    }
    const std::string line = fmt::format("diff p{}: {} words differ{}{}", p + 1, n, n > 140 ? " (the first 140)" : "", out);
    g_trace += fmt::format("{} {}\n", frames - g_start_frame, line);
    REXLOG_INFO("SVRTEST: {}", line);
    return Did::kDone;
  }
  if (w[0] == "find" && w.size() >= 3) {
    const uint32_t c = Char(base, Person(w[1]));
    float x = 0, z = 0;
    if (!c || !Pair(w[2], x, z)) return bad("find pN <x>,<z>");
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 0.06f; };
    const auto scan = [&](uint32_t at, uint32_t size) {
      std::string hits;
      for (uint32_t o = 0; o + 12 <= size; o += 4)
        if (near(RdF(base + at + o), x) && near(RdF(base + at + o + 8), z)) hits += fmt::format(" +{}", o);
      return hits;
    };
    std::string found = fmt::format("find p{} {:.2f},{:.2f}: own{}", Person(w[1]) + 1, x, z, scan(c, 4096));
    for (uint32_t o = 0; o < 4096; o += 4) {
      const uint32_t ptr = Rd32(base + c + o);
      // (a guest heap block: aligned, in the heaps' range, and not inside his own data)
      if (ptr < 0x40000000u || ptr >= 0xC0000000u || (ptr & 3) || (ptr >= c && ptr < c + 4096)) continue;
      if (!svr2011::GuestReadable(ptr) || !svr2011::GuestReadable(ptr + 2047)) continue;
      if (const std::string h = scan(ptr, 2048); !h.empty()) found += fmt::format("; *(+{}){}", o, h);
    }
    g_trace += fmt::format("{} {}\n", frames - g_start_frame, found);
    REXLOG_INFO("SVRTEST: {}", found);
    return Did::kDone;
  }
  if (w[0] == "frames" && w.size() >= 2) {
    if (!g_frames_until) g_frames_until = frames + uint32_t(std::atoi(w[1].c_str()));
    if (frames < g_frames_until) return Did::kWaits;
    return g_frames_until = 0, Did::kDone;
  }
  if (w[0] == "place" && w.size() >= 3) {
    const int p = Person(w[1]);
    const uint32_t c = Char(base, p);
    Placed pl{c, frames + kHoldPlace};
    if (!c) return bad("no such person in the match");
    const size_t took = Where(base, w, 2, pl);
    if (!took) return bad("place pN <where>: the place isn't understood");
    const size_t k = 2 + took;  // (the words after the place)
    pl.yaw = RdF(base + c + 276);
    if (w.size() > k && (w.size() != k + 2 || (w[k] != "yaw" && w[k] != "face"))) return bad("after the place: face pM | yaw <radians>");
    if (w.size() == k + 2 && w[k] == "yaw") pl.yaw = std::strtof(w[k + 1].c_str(), nullptr);
    if (w.size() == k + 2 && w[k] == "face") {
      // (the other's place: where his own "place" line puts him when it came before, else where he is; +z is yaw 0)
      const int o = Person(w[k + 1]);
      const uint32_t oc = Char(base, o);
      if (!oc) return bad("face: no such person");
      const bool set = g_placed[o].f == oc;
      const float ox = set ? g_placed[o].x : RdF(base + oc + 288), oz = set ? g_placed[o].z : RdF(base + oc + 296);
      pl.yaw = std::atan2(pl.x - ox, pl.z - oz);  // (the facing is (-sin, -cos))
    }
    g_placed[p] = pl;
    g_seen[p].placed_now = true;
    Put(ctx, base, pl);
    g_trace += fmt::format("{} place p{} at {:.2f},{:.2f},{:.2f} yaw {:.3f}\n", frames - g_start_frame, p + 1, pl.x, pl.y,
                           pl.z, pl.yaw);
    return Did::kDone;
  }
  if (w[0] == "weapon" && w.size() >= 3) {
    Placed at;
    if (!Where(base, w, 2, at)) return bad("weapon <model | mod:<folder>> <where>: the place isn't understood");
    int model = std::atoi(w[1].c_str());
    if (w[1].rfind("mod:", 0) == 0) {
      const std::string folder = w[1].substr(4);
      for (uint32_t id = 105; id < 256 && model <= 0; ++id)  // (the player's own mod in this match; WeaponModId answers for a room's only)
        if (svr2011::PlayersWeaponIs(id, folder)) model = int(id);
      if (model <= 0) model = svr2011::WeaponModId(folder);
      if (model <= 0) return bad("no weapon mod of that folder is loaded (Mods\\Weapons; ctest --mods)");
    }
    if (model <= 0) return bad("weapon: a model id or mod:<folder>");
    // (on the mat or the floor: the game's call knows those two - an apron place lies on the floor beside it)
    const uint32_t made = svr2011::SpawnWeapon(ctx, base, model, at.x, at.z, at.area == 0);
    if (!made) return bad(fmt::format("weapon {} wasn't made (no free slot, or the match didn't load that model)", model).c_str());
    g_made.push_back(made);
    g_trace += fmt::format("{} weapon {} at {:.1f},{:.1f}\n", frames - g_start_frame, model, at.x, at.z);
    return Did::kDone;
  }
  if (w[0] == "wait" || w[0] == "expect" || w[0] == "need") {
    size_t used = 0;
    const int r = Cond(base, w, 1, used);
    if (r < 0) return bad("condition not understood");
    const size_t rest = 1 + used;  // (after the condition: nothing, or "within <frames>")
    if (rest < w.size() && (w[0] == "expect" || w[rest] != "within" || w.size() != rest + 2))
      return bad("words after the condition that aren't known");
    if (r) return Did::kDone;
    if (w[0] == "expect") return bad("not so");
    uint32_t within = 0;
    if (1 + used + 1 < w.size() && w[1 + used] == "within") within = uint32_t(std::atoi(w[2 + used].c_str()));
    if (within && frames >= g_step_since + within) {
      Fail(base, frames, fmt::format("not within {} frames", within), w[0] == "need");
      return Did::kFailed;
    }
    return Did::kWaits;
  }
  if (const int who = Person(w[0]); who >= 0 && w.size() >= 2) {
    const int p = g_tests[g_test].pad_of[who];  // (his pad)
    if (p < 0 || p > 3) return bad("this person has no pad (the test's \"pads\" line)");
    std::lock_guard<std::recursive_mutex> lock(g_pad_mutex);
    Pad& pad = g_pads[p];
    const std::string& what = w[1];
    const auto frames_at = [&](size_t i) { return i < w.size() ? uint32_t(std::max(std::atoi(w[i].c_str()), 1)) : 0u; };
    if (what == "release" || (what == "hold" && w.size() == 2)) {
      pad = Pad{};
      g_timed[p].clear();
      return Did::kDone;
    }
    if ((what == "press" || what == "hold") && w.size() >= 3) {
      bool ok = true;
      const uint16_t b = Buttons(w[2], ok);
      if (!ok) return bad("buttons not understood");
      if (what == "press" && g_step_since != frames) {  // (its second visit: waits for the buttons to be up)
        for (const Timed& t : g_timed[p])
          if (t.buttons & b) return Did::kWaits;
        return Did::kDone;
      }
      pad.buttons |= b;
      if (what == "hold") return Did::kDone;
      // (9 frames: 150 ms, the press the weapon kits before this one picked up with)
      g_timed[p].push_back({frames + std::max(frames_at(3), 1u) * (w.size() > 3 ? 1 : 9), b});
      Mark(base);
      if (const uint32_t c = Char(base, p)) {
        const std::string at = fmt::format("{} p{} press {} at {:.2f},{:.2f},{:.2f} yaw {:.3f} facing byte {} area {} motion {} "
                                           "+2208 {} holds {} | {}", frames - g_start_frame, p + 1, w[2], RdF(base + c + 288),
                                           RdF(base + c + 292), RdF(base + c + 296), RdF(base + c + 276), base[c + 440],
                                           base[c + 444], Rd32(base + c + 212), int32_t(Rd32(base + c + 2208)),
                                           int32_t(Rd32(base + c + 1828)), NearestWeapon(base, c));
        g_trace += at + "\n";
        REXLOG_INFO("SVRTEST: {}", at);
      }
      return Did::kWaits;
    }
    if (what == "stick" && w.size() >= 5) {
      const bool left = w[2] == "L";
      const auto v = [&](size_t i) { return int16_t(std::clamp(std::strtof(w[i].c_str(), nullptr), -1.f, 1.f) * 32767.f); };
      (left ? pad.lx : pad.rx) = v(3), (left ? pad.ly : pad.ry) = v(4);
      if (const uint32_t n = frames_at(5)) {
        Timed t{frames + n};
        (left ? t.lstick : t.rstick) = true;
        g_timed[p].push_back(t);
      }
      return Did::kDone;
    }
    if (what == "trigger" && w.size() >= 4) {
      const bool left = w[2] == "L";
      (left ? pad.lt : pad.rt) = uint8_t(std::clamp(std::strtof(w[3].c_str(), nullptr), 0.f, 1.f) * 255.f);
      if (const uint32_t n = frames_at(4)) {
        Timed t{frames + n};
        (left ? t.ltrig : t.rtrig) = true;
        g_timed[p].push_back(t);
      }
      return Did::kDone;
    }
  }
  return bad("command not understood");
}

bool Load(const std::string& file, Test& t) {
  std::ifstream f(file);
  if (!f) return false;
  t.file = file;
  const size_t slash = file.find_last_of("/\\"), dot = file.rfind('.');
  t.name = file.substr(slash == std::string::npos ? 0 : slash + 1,
                       dot == std::string::npos || (slash != std::string::npos && dot < slash) ? std::string::npos
                                                                                                : dot - (slash == std::string::npos ? 0 : slash + 1));
  std::string line;
  for (int n = 1; std::getline(f, line); ++n) {
    if (const size_t hash = line.find('#'); hash != std::string::npos) line.erase(hash);
    std::stringstream words(line);
    Step s{n};
    for (std::string word; words >> word;) s.w.push_back(word);
    if (s.w.empty()) continue;
    for (const std::string& word : s.w) s.text += (s.text.empty() ? "" : " ") + word;
    static const char* const kWords[] = {"name", "match", "seed", "limit", "place", "weapon", "wait", "need", "expect", "frames",
                                         "mark", "shot", "hotkey", "find", "option", "wall", "snap", "diff", "state", "give", "damage", "momentum", "mods", "args",
                                         "start", "pads", "health", "ready"};
    const bool known = Person(s.w[0]) >= 0 || std::any_of(std::begin(kWords), std::end(kWords), [&](const char* k) { return s.w[0] == k; });
    if (!known && t.bad.empty()) t.bad = fmt::format("line {} '{}': the word '{}' isn't known", n, s.text, s.w[0]);
    if (s.w[0] == "name" && s.w.size() >= 2) t.name = s.text.substr(5);
    if (s.w[0] == "limit" && s.w.size() >= 2) t.limit = uint32_t(std::max(std::atoi(s.w[1].c_str()), 1));
    if (s.w[0] == "start") {
      bool ok = s.w.size() == 3 || s.w.size() == 5;
      for (size_t i = 1; ok && i + 1 < s.w.size(); i += 2) {
        if (s.w[i] == "rule") t.start_rule = int(std::strtol(s.w[i + 1].c_str(), nullptr, 16));
        else if (s.w[i] == "people") t.start_people = std::atoi(s.w[i + 1].c_str());
        else ok = false;
      }
      if (!ok && t.bad.empty()) t.bad = fmt::format("line {} '{}': start [rule <hex>] [people <n>]", n, s.text);
    }
    if (s.w[0] == "ready" && s.w.size() == 2) {
      t.ready = 0;
      std::stringstream list(s.w[1]);
      for (std::string one; std::getline(list, one, ',');)
        if (const int who = std::atoi(one.c_str()); who >= 1 && who <= 6) t.ready |= 1u << (who - 1);
    }
    if (s.w[0] == "pads" && s.w.size() == 2) {
      std::stringstream list(s.w[1]);
      std::string one;
      for (int i = 0; i < 6 && std::getline(list, one, ','); ++i) t.pad_of[i] = std::clamp(std::atoi(one.c_str()), -1, 3);
    }
    t.steps.push_back(std::move(s));
  }
  return true;
}

}  // namespace

void InstallTests() {
  std::stringstream list(REXCVAR_GET(dbg_test));
  std::string file;
  while (std::getline(list, file, ';')) {
    if (file.empty()) continue;
    Test t;
    if (Load(file, t)) {
      g_tests.push_back(std::move(t));
    } else {
      // (a test that can't be read is a failed test, told at once: the runner counts lines)
      REXLOG_WARN("SVRTEST: FAIL {}: the file can't be read", file);
      std::ofstream f(OutFolder() / "ctest.txt", std::ios::binary | std::ios::app);
      f << "FAIL " << file << ": the file can't be read\n";
      ++g_fail;
    }
  }
  if (g_tests.empty()) return;
  g_active = true;
  REXLOG_INFO("SVRDBG: {} controlled test(s) - every person's pad is the tests'", g_tests.size());
}

bool TestActive() { return g_active.load(std::memory_order_relaxed); }

bool TestPad(uint32_t user, uint8_t* state) {
  if (!TestActive() || user >= 4 || !state || !InMatch()) return false;
  // (pad 0 is the boot's or the script's until a test runs. The other pads: in dbg_boot=match's match the tests' from
  // the entrances on - nobody else plays them; in a match the menus start only while a test runs - a script's own
  // presses on them, for the entrances and between tests, arrive.)
  if (!g_running.load(std::memory_order_relaxed) && (user == 0 || !BootedMatch())) return false;
  static uint32_t packet = 0;
  Pad p;
  {
    std::lock_guard<std::recursive_mutex> lock(g_pad_mutex);
    p = g_pads[user];
  }
  const uint32_t n = ++packet;
  state[0] = uint8_t(n >> 24), state[1] = uint8_t(n >> 16), state[2] = uint8_t(n >> 8), state[3] = uint8_t(n);
  state[4] = uint8_t(p.buttons >> 8), state[5] = uint8_t(p.buttons);
  state[6] = p.lt, state[7] = p.rt;
  const int16_t sticks[4] = {p.lx, p.ly, p.rx, p.ry};
  for (int i = 0; i < 4; ++i) state[8 + i * 2] = uint8_t(uint16_t(sticks[i]) >> 8), state[9 + i * 2] = uint8_t(sticks[i]);
  return true;
}

void TestFrame(uint8_t* base) {
  if (!TestActive() || !base) return;
  // (a test runs and the match clock has stood for 600 frames - the match ended (a chair hit ended one, 23 Dec), a
  // replay or a pause: the steps count by that clock and would wait for ever. The test fails, with what stands.
  // Not while a test counts pad reads itself: "wall on".)
  if (!g_all_done && g_running.load()) {
    static uint32_t last = 0, still = 0;
    const uint32_t now = Rd32(base + kMatchFrames);
    still = now == last && !g_wall ? still + 1 : 0, last = now;
    if (still >= 600) {
      still = 0;
      Fail(base, g_now, "the match clock stood still for 600 frames (the match ended, or a replay / pause holds it)");
      // (the tests after it can't run in this match: the end of this start - the runner gives them a new one)
      if (!g_all_done) {
        g_test = g_tests.size(), g_all_done = true;
        Tell(fmt::format("DONE {} passed, {} failed, {} not run - the rest of the list needs a new start", g_pass, g_fail, g_not_run));
      }
    }
    return;
  }
  if (!g_all_done) return;
  // (the last picture written, then the end: 90 frames on)
  static uint32_t after = 0;
  if (++after >= 90) {
    REXLOG_WARN("SVRTEST: the game ends itself");
    QuitNow(g_fail ? 1 : 0);
  }
}

void TestTick(PPCContext& ctx, uint8_t* base) {
  if (!TestActive() || !base || g_all_done || !InMatch()) return;
  const uint32_t match_frames = Rd32(base + kMatchFrames);
  if (match_frames < g_last_frame) g_made.clear();  // (a new match: its weapon objects are other ones)
  // (the clock stands - a cinematic, a pause: nothing counts, unless the test said "wall on")
  if (match_frames == g_last_frame && !g_wall) return;
  g_last_frame = match_frames;
  const uint32_t frames = ++g_now;  // (the steps' own clock from here on)
  for (int p = 0; p < 6; ++p) {
    const uint32_t c = Char(base, p);
    g_root[p] = c ? CompData(ctx, base, Rd32(base + c + 2596), 0x434D4D44) : 0;  // 'CMMD'
  }
  // (placements held, the timed presses' ends, who left his standing motions)
  for (Placed& p : g_placed)
    if (p.f && Char(base, int(&p - g_placed)) == p.f) {
      // (held while he stands idle; let go at his first other motion - its own base goes on from there - and when
      // his own left stick is moved: a walk is one of the standing motions, and a held man would walk on the spot)
      const int who = int(&p - g_placed);
      bool stick = false;
      if (const int pad = g_test < g_tests.size() ? g_tests[g_test].pad_of[who] : -1; pad >= 0 && pad < 4) {
        std::lock_guard<std::recursive_mutex> lock(g_pad_mutex);
        stick = g_pads[pad].lx != 0 || g_pads[pad].ly != 0;
      }
      if (frames < p.until || (Standing(Rd32(base + p.f + 212)) && !stick)) {
        Put(ctx, base, p);
      } else {
        g_trace += fmt::format("{} p{} let go ({})\n", frames - g_start_frame, who + 1, stick ? "his stick" : "his motion");
        p = {};
      }
    } else {
      p = {};
    }
  {
    std::lock_guard<std::recursive_mutex> lock(g_pad_mutex);
    for (int i = 0; i < 4; ++i)
      for (auto it = g_timed[i].begin(); it != g_timed[i].end();)
        if (frames >= it->until) {
          g_pads[i].buttons &= uint16_t(~it->buttons);
          if (it->lstick) g_pads[i].lx = g_pads[i].ly = 0;
          if (it->rstick) g_pads[i].rx = g_pads[i].ry = 0;
          if (it->ltrig) g_pads[i].lt = 0;
          if (it->rtrig) g_pads[i].rt = 0;
          it = g_timed[i].erase(it);
        } else {
          ++it;
        }
  }
  for (int p = 0; p < 6; ++p)
    if (const uint32_t c = Char(base, p)) {
      const uint32_t m = Rd32(base + c + 212);
      const int h = Health(base, c);
      if (!Standing(m)) g_left_standing[p] = true;
      // (a place that changes by more than 3 in one update without a "place": the game put him somewhere - the
      // put-back after a hold, a paired move's start)
      const float px = RdF(base + c + 288), pz = RdF(base + c + 296);
      if (g_started && g_seen[p].motion != ~0u && !g_seen[p].placed_now &&
          (std::fabs(px - g_seen[p].x) > 3.f || std::fabs(pz - g_seen[p].z) > 3.f))
        g_trace += fmt::format("{} p{} jumps from {:.2f},{:.2f} to {:.2f},{:.2f} (motion {})\n", frames - g_start_frame, p + 1,
                               g_seen[p].x, g_seen[p].z, px, pz, m);
      g_seen[p].x = px, g_seen[p].z = pz, g_seen[p].placed_now = false;
      if (g_started && (m != g_seen[p].motion || h != g_seen[p].health)) {
        g_seen[p].motion = m, g_seen[p].health = h;
        // (x, y, z and the facing: where the game has a hit's pair stand - the weapon and move porters' question)
        // (and the motion's x, +216: the row of the motion's key a weapon's type picks - the weapon porters')
        g_trace += fmt::format("{} p{} motion {} x {} health {} at {:.2f},{:.2f},{:.2f} yaw {:.3f} holds {} root {:.2f},{:.2f}\n",
                               frames - g_start_frame, p + 1, m, Rd32(base + c + 216), h, RdF(base + c + 288),
                               RdF(base + c + 292), RdF(base + c + 296), RdF(base + c + 276),
                               int32_t(Rd32(base + c + 1828)), g_root[p] ? RdF(base + g_root[p] + 176) : 0.f,
                               g_root[p] ? RdF(base + g_root[p] + 184) : 0.f);
      }
    }

  for (int p = 0; p < 6; ++p)
    if (g_keep_health[p] >= 0)
      if (const uint32_t c = Char(base, p), stats = c ? Rd32(base + c + 2572) : 0; stats)
        for (uint32_t k = 0; k < 8; k += 2)
          base[stats + 56 + k] = uint8_t(g_keep_health[p] >> 8), base[stats + 57 + k] = uint8_t(g_keep_health[p]);

  const Test& t = g_tests[g_test];
  if (!g_started && (t.start_rule >= 0 || t.start_people > 0)) {
    // ("start rule 03 people 5": another match - one the script plays before it - isn't this test's)
    int people = 0;
    for (int p = 0; p < 6; ++p) people += Char(base, p) != 0;
    if ((t.start_rule >= 0 && base[0x82E3DE00u] != uint8_t(t.start_rule)) || (t.start_people > 0 && people != t.start_people)) {
      g_start_frame = 0;
      return;
    }
  }
  if (!g_started) {
    // (a test starts once the bell's intro is over - 30 frames in - and everyone stands: the one before may have
    // left someone on the mat)
    bool ready = match_frames >= 30;
    for (int p = 0; p < 6; ++p)
      if (const uint32_t c = Char(base, p); c && (t.ready >> p & 1)) {
        // (a tag partner waits on the apron in 7010, 7015 now and then: ready as he is - for this check only, a
        // "pN standing" stays the ring's stance. Extras' first menu-started match, 28 Dec: NOT RUN after 1800.)
        const uint32_t m = Rd32(base + c + 212);
        if (!Standing(m) && m != 7010 && m != 7015) ready = false;
      }
    if (!g_start_frame) g_start_frame = frames;
    if (!ready) {
      if (frames >= g_start_frame + 1800)
        Fail(base, frames, "the people weren't all standing within 1800 frames before the test (a \"ready 1,2\" line names who must)", true);
      return;
    }
    g_started = true, g_running = true, g_start_frame = frames, g_step = 0, g_step_since = frames, g_frames_until = 0;
    for (Placed& p : g_placed) p = {};
    for (Seen& s : g_seen) s = {};
    g_trace.clear();
    // (not round a helper: it does its own - a restart of the match - and what it leaves is the next test's start)
    const bool helper = !t.name.empty() && t.name[0] == '_';
    const bool after_helper = g_test > 0 && !g_tests[g_test - 1].name.empty() && g_tests[g_test - 1].name[0] == '_';
    if (g_test > 0 && !helper && !after_helper) ResetBetween(base);
    Mark(base);
    if (!t.bad.empty()) return Fail(base, frames, t.bad);
    // (the live match settings 0x82E3DE00: +0 the rule, +27 disqualification (0 off), +4 ring out, +5 count-out,
    // +56 the Extreme Rules option - docs/MATCH_TYPES_RESEARCH.md. A booted match's may differ from the menus'.)
    constexpr uint32_t kLive = 0x82E3DE00;
    std::string live = fmt::format("rule {:02X}, DQ {} (0 off), ring out {}, count-out {}, extreme rules {}; +0..+63 ", base[kLive],
                                   base[kLive + 27], base[kLive + 4], base[kLive + 5], base[kLive + 56]);
    for (uint32_t i = 0; i < 64; ++i) live += fmt::format("{:02X}", base[kLive + i]);  // (a boot's against the menus')
    g_trace += "0 match: " + live + "\n";
    REXLOG_INFO("SVRTEST: start {} (match frame {}); {}", t.name, match_frames, live);
  }
  while (g_step < t.steps.size()) {
    if (frames >= g_start_frame + t.limit)
      return Fail(base, frames, fmt::format("the test's limit ({} frames)", t.limit), t.steps[g_step].w[0] == "need");
    const size_t test = g_test;
    const Did did = Run(ctx, base, frames, t.steps[g_step]);
    if (did == Did::kFailed || test != g_test) return;
    if (did == Did::kWaits) {
      if (g_step_since == frames) g_step_since = frames - 1;  // (a press's first visit: its second waits)
      return;
    }
    ++g_step, g_step_since = frames, g_frames_until = 0;
  }
  if (!t.name.empty() && t.name[0] == '_') {
    Tell(fmt::format("AUX {} ({} steps' frames)", t.name, frames - g_start_frame));
  } else {
    Tell(fmt::format("PASS {} ({} frames, trace {})", t.name, frames - g_start_frame, EndTrace()));
    ++g_pass;
  }
  NextTest(base, frames);
}

}  // namespace svr2011::dbg
