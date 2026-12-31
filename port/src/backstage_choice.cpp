// BACKSTAGE ACCESS on the match card - see backstage_choice.h and docs/BACKSTAGE_ACCESS.md.
//
// The row stands on the VS screen (its update sub_8247A3D8; +764 the match's set-up: its rule, at +8 the player's 28-byte MATCH CREATOR
// record, +84 its arena; +772 a screen opened over it; +5044 is 8 once it is up). LB / RB do nothing there of the game's. The choice is a
// setting (backstage_access), OFF at first. It counts from the match's load on, for a rematch too: a load without a VS screen before it
// keeps what the match before had if rule and arena are the same, and has none otherwise (the title's own matches).
//
// Online the match card isn't there: the host picks it in PORT RULES (online_rules.cpp), what is sent is Choice's number, and the lobby agrees on the
// room mod (online_rooms.h). BackstageChoiceAtLoad takes that match's in place of the setting; the way opens as online_access.h says.
//
// The arena's file with the room: made by svrfmt's AccessMerge from the arena file as it is served now (a custom arena, one with its own
// screens, the game's) and the room mod's; its .stamp names both files' sizes and times, and a file whose stamp differs is made again.
// The newest six are kept. It is started on the VS screen, in the background; a load that comes first waits for it.
//
// Test aids: SVR2011_TEST_BACKSTAGE_CHOICE=off|hctp|sym|symwinter|symplaza - every match's, whatever the row says (a replay sets it);
// SVR2011_TEST_BACKSTAGE_KINDS=1 - the kinds of match that are "not yet" as well; SVR2011_TEST_BACKSTAGE_ELEVEN=1 / 0 - SYM's eleven rooms (kElevenRooms).

#include "backstage_choice.h"
#include "fps_overlay.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

#include <imgui.h>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/thread.h>
#include <rex/ui/imgui_dialog.h>

#include "arena_mods.h"
#include "backstage_access.h"
#include "graphics_page.h"
#include "match_hud.h"
#include "touch_controls.h"
#include "match_tools.h"
#include "match_types.h"
#include "online_access.h"
#include "online_rooms.h"
#include "p2p.h"
#include "util.h"
#include "../modmaker/svrfmt/access_stage.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_STRING(backstage_access, "off", "Gameplay",
                      "BACKSTAGE ACCESS: off, hctp, sym, symwinter or symplaza - go backstage from a ring match, into that room mod's rooms (offline matches; online the host picks it)");

namespace svr2011 {
namespace {

namespace fs = std::filesystem;
using svrfmt::Bytes, svrfmt::Rd32;

constexpr uint32_t kLive = 0x82E3DE00;          // (the match's settings: 64 option bytes, the rule at +0; +64 its arena)
constexpr uint32_t kStoryContext = 0x82E3C1F4;  // (Road to WrestleMania)
constexpr uint32_t kRules = 0x82EDE954, kOptions = 11900, kOptionSize = 64, kNumRules = 119;
constexpr size_t kKeep = 3;                     // (made arena files kept: with all rooms up to 18 MB each)
// All of a world's rooms, or the one the way leads to alone: so much of the console's memory has to be free as the match starts to load, in MB. The reading
// comes before the arena is loaded and goes by the number of men: 139 with two or three, 127 with four, 115 with six, in every first load so far (PC, builds 16 to 38;
// 139 on the Fold and the A51 with two), the big test arena and long hair included; mod superstars not measured. Most used from there to the lowest moment, over whole trips: HCTP 54,
// SYM's nine 61. To keep 40 MB these would be 95 / 100 / 100; not raised before a match with mod superstars has been measured, as under them only one room is left.
// (the winter rooms, six of them, as SYM's nine; Plaza B is one room, there is nothing less to take)
constexpr uint32_t kFullNeeds[] = {0, 60, 80, 80, 0};
// The motions of a table that lies in a room: so much more than kFullNeeds. 3 MB stay (the size of its part of
// the file; not measured with and without). MOT/RUWM, 9.5 MB while it is read, doesn't count on top: it is read before the room's objects, and what was free as it was asked
// for, less 9.5, was above the lowest moment in every run with eleven rooms (six men: 69 as it was asked for, 57 the lowest; two: 86 and 67) [30 Dec].
constexpr uint32_t kTableNeeds = 3;
// SYM's way with eleven rooms, Times Square and The World too, from a set of its own (symall) that only this takes. On for the PC since 30 Dec: two and four men
// there and back, six loaded, nothing missing in the pictures, 57 to 81 MB free at the lowest (at least 40 asked). On for Android since 30 Dec: on the Fold (APK 202991)
// two men through all 22 doors and back, 139 MB at the load and 79 at the lowest; four men 127 and 66 through the first three doors (the walk broke at a grapple, not
// played whole; six not loaded there). The Switch keeps the nine until it has been walked on it. Not online and not in the practice ring: those have the nine.
#if defined(__SWITCH__)
constexpr bool kElevenRooms = false;
#else
constexpr bool kElevenRooms = true;
#endif
// (MB, as kFullNeeds. Used up to the lowest moment, the table's motions loaded: 72 with two men through all 22 doors, 139 to 67; 64 with four, 127 to 63; 58 with six loaded
// and two of them away, 115 to 57 [exe_m38i, 30 Dec]. So 43 stay at the lowest start seen, 115, if six men use as much as the two did. All six away: not measured)
constexpr uint32_t kElevenNeeds = 110;
constexpr const char* kFolder = "ArenaAccess";

// (new ones go at the end: the numbers are what a host would send; a choice is the way's number and one)
enum Choice : int { kOff = 0, kHctp = 1, kSym = 2, kSymWinter = 3, kSymPlaza = 4 };
constexpr const char* kName[] = {"off", "hctp", "sym", "symwinter", "symplaza"};
constexpr const char* kLabel[] = {"OFF", "HCTP", "SYM", "SYM WINTER", "SYM PLAZA (CARS)"};

Choice FromName(const std::string& s) {
  for (int i = 0; i < int(std::size(kName)); ++i)
    if (s == kName[i]) return Choice(i);
  return kOff;
}

// Has the mod with these files this room among several? (Read once for each folder: the match card asks at every picture.)
bool HasRoom(const std::string& dir, int number) {
  static std::mutex mutex;
  static std::map<std::string, std::vector<int>> known;
  std::lock_guard lock(mutex);
  const auto [it, fresh] = known.try_emplace(dir);
  if (fresh) {
    std::ifstream in(fs::path(dir) / "hctp.txt");
    for (std::string l; std::getline(in, l);)
      if (int n = 0; std::sscanf(l.c_str(), "room %d", &n) == 1) it->second.push_back(n);
  }
  return std::find(it->second.begin(), it->second.end(), number) != it->second.end();
}

// The set with all eleven of SYM's rooms (-1: none, or it is off). Its objects' package has to have a name of its own: the match finds its row by that.
constexpr int kTimesSquare = 124, kTheWorld = 125;
int ElevenRow(Choice c) {
  static const std::string test = Env("SVR2011_TEST_BACKSTAGE_ELEVEN");
  if (c != kSym || !(test.empty() ? kElevenRooms : test != "0")) return -1;
  const int start = BackstageAccessWayStart(c - 1);
  const auto& rows = BackstageRows();
  for (size_t i = 0; i < rows.size(); ++i) {
    const BackstageRow& r = rows[i];
    if (r.hctp != start || r.gimmick.size() != 4 || r.dir.empty()) continue;
    if (!HasRoom(r.dir, start) || !HasRoom(r.dir, kTimesSquare) || !HasRoom(r.dir, kTheWorld)) continue;
    if (std::count_if(rows.begin(), rows.end(), [&](const BackstageRow& o) { return o.gimmick == r.gimmick; }) == 1) return int(i);
  }
  return -1;
}

// The installed room mod of a choice (-1: none).
int RowOf(Choice c) {
  if (c == kOff) return -1;
  const int way = c - 1, room = BackstageAccessWayRoom(way), start = BackstageAccessWayStart(way);
  const auto& rows = BackstageRows();
  for (size_t i = 0; i < rows.size(); ++i) {
    const BackstageRow& r = rows[i];
    if (r.hctp != start || r.gimmick.size() != 4 || r.dir.empty()) continue;
    if (c == kSym && HasRoom(r.dir, kTimesSquare)) continue;  // (the eleven rooms' set: ElevenRow's alone)
    if (start != room && !HasRoom(r.dir, room)) continue;  // (the Winter Plaza alone: there is no way into it from the ring)
    if (BackstageAccessWayAside(way) && !(r.has_box && r.box[0] - r.box[2] > kAccessRoomSide)) continue;  // (a set from before 28 Dec: its road runs through the ring)
    return int(i);
  }
  return -1;
}

// ---- which matches

bool In(uint32_t rule, uint32_t lo, uint32_t hi) { return rule >= lo && rule <= hi; }

enum class Kind { kYes, kLater, kNoWayOut, kBackstage, kOther };
// `o`: the match's option bytes - the rule's own record on the match card, the live ones at the load. Bit 7 there: "locked".
// Whether the ring can be left goes by what is round it (+9 cage, +20 cell, +41 chamber, +59 inferno) and by over the top rope (+6), not
// by RING OUT (+27: the count-out, held while they are away). A battle royal without over the top rope still has "no exiting" (+4, locked in its record) unless
// the player picked a RING OUT in the MATCH CREATOR (match_types.cpp BattleRoyalRingOut): nobody could get to the gate.
bool BattleRoyal(uint32_t rule) { return rule == 0x22 || rule == 0x23; }
Kind KindOf(uint32_t rule, const uint8_t* o) {
  if (In(rule, 0x19, 0x21) || rule == 0x54 || In(rule, 0x61, 0x62) || In(rule, 0x69, 0x76)) return Kind::kBackstage;
  if (In(rule, 0x14, 0x18) || rule == 0x56) return Kind::kNoWayOut;
  for (const int k : {6, 9, 20, 41, 59})
    if (o[k] & 0x7F) return Kind::kNoWayOut;
  if (BattleRoyal(rule) && (o[4] & 0x7F)) return Kind::kNoWayOut;
  if (In(rule, 0x57, 0x5F) && rule != 0x58) return Kind::kOther;  // (the story's)
  if (In(rule, 0x60, 0x68) || rule >= kNumRules) return Kind::kOther;
  static constexpr uint8_t kProven[] = {0x00, 0x04, 0x0D, 0x0E, 0x29, 0x2A, 0x2B, 0x2E, 0x2F, 0x30, 0x36, 0x37, 0x38, 0x39, 0x3A,
                                        0x3B, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4D, 0x4E, 0x4F, 0x50};
  const bool yes = std::find(std::begin(kProven), std::end(kProven), rule) != std::end(kProven);
  return yes && !(o[58] & 0x7F) && (o[34] & 0x7F) <= 4 ? Kind::kYes : Kind::kLater;
}
// Not yet in the types of match_tools.h, whose rule is often a plain match's.
Kind NotYet(Kind k, bool tools) { return tools && k == Kind::kYes ? Kind::kLater : k; }
bool Allowed(Kind k) {
  static const bool all = !Env("SVR2011_TEST_BACKSTAGE_KINDS").empty();
  return k == Kind::kYes || (all && k == Kind::kLater);
}
// More men than the way's rooms are for (`o` as above): SYM lets only two into Plaza B.
bool TooMany(Choice c, const uint8_t* o) { return c != kOff && (o[34] & 0x7F) > BackstageAccessWayMen(c - 1); }
constexpr const char* kTooMany = "SYM PLAZA (CARS) is for two fighters only.";
const char* WhyNot(Kind k) {
  switch (k) {
    case Kind::kNoWayOut: return "The ring can't be left in this match.";
    case Kind::kBackstage: return "This match is backstage already.";
    case Kind::kLater: return "Not in this type of match yet.";
    default: return "Not in this match.";
  }
}

// ---- the arena's file with the room

struct Made {
  bool ok = false;
  bool passing = false;  // (failed for a file that can't be read or written: a full drive - not remembered, tried again)
  std::string why;   // (not ok: for the log)
  std::string file;  // relative to the game folder
  int row = -1;      // (the room mod it was made with)
  AccessPlaces at;
};

fs::path Folder() { return BackstageModsRoot() / kFolder; }

std::string Stamp(const fs::path& p) {
  std::error_code e1, e2;
  const auto size = fs::file_size(p, e1);
  const auto time = fs::last_write_time(p, e2).time_since_epoch().count();
  return e1 || e2 ? std::string() : fmt::format("{} {}", uint64_t(size), int64_t(time));
}

std::string Line(const std::string& text, const std::string& key) {
  std::istringstream in(text);
  for (std::string l; std::getline(in, l);)
    if (l.rfind(key, 0) == 0) return l.substr(key.size(), l.find_last_not_of("\r\n ") + 1 - key.size());
  return {};
}

// The room's models and collision out of its hctp.txt, or all rooms'. A mod with one room has no line for it: all the file has is the room's.
bool ReadRoom(const std::string& dir, int number, bool& all, svrfmt::AccessRoom& r, std::string& why) {
  std::ifstream in(fs::path(dir) / "hctp.txt");
  if (!in) return why = "the room mod has no hctp.txt", false;
  int rooms = 0;
  bool there = false;
  std::vector<std::pair<uint32_t, uint32_t>> every;
  for (std::string l; std::getline(in, l);) {
    if (l.rfind("room ", 0) != 0) continue;
    ++rooms;
    uint32_t lo = 0, hi = 0;
    int n = 0, o0 = 0, o1 = 0, code = 0, t0 = 0, t1 = 0;
    float box[4];
    if (std::sscanf(l.c_str(), "room %d %u %u %d %d %d %f %f %f %f %d %d", &n, &lo, &hi, &o0, &o1, &code, &box[0], &box[1], &box[2],
                    &box[3], &t0, &t1) != 12 || hi < lo)
      continue;
    every.push_back({lo, hi});
    if (n != number) continue;
    there = true;
    if (all) continue;
    r.models = {{lo, hi}}, r.triangles = t1;  // (the rooms before it in the file come along: OnlyThisRoom takes them out)
    return true;
  }
  if (rooms && !there) return why = fmt::format("the room mod has no room {}", number), false;
  all = all && every.size() > 1;
  if (!every.empty()) r.models = every;
  return true;
}

// The floor a man stands on: a level triangle, else the game's own ground at y 0 (sub_821E5910 puts back whoever would go below it), inside the
// arena's walls. Arenas 9 and 22 have no raised stage: their walkway and its end are that ground, drawn there too. A slope is no place.
bool Standing(const std::vector<svrfmt::StageTriangle>& t, float x, float z, float& y) {
  if (svrfmt::FloorAt(t, x, z, y)) return true;
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (const auto& s : t) {
    const auto& c = s.at;
    int plus = 0, minus = 0;
    for (size_t i = 0; i < 3; ++i) {
      const auto &p = c[i], &q = c[(i + 1) % 3];
      x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), z0 = std::min(z0, p[2]), z1 = std::max(z1, p[2]);
      const float side = (q[0] - p[0]) * (z - p[2]) - (q[2] - p[2]) * (x - p[0]);
      plus += side > 0.01f, minus += side < -0.01f;
    }
    const float area = (c[1][0] - c[0][0]) * (c[2][2] - c[0][2]) - (c[1][2] - c[0][2]) * (c[2][0] - c[0][0]);
    if (std::fabs(area) >= 0.01f && !(plus && minus)) return false;
  }
  if (x < x0 + 5.0f || x > x1 - 5.0f || z < z0 + 5.0f || z > z1 - 5.0f) return false;
  y = 0.0f;
  return true;
}

// How far before the gate the first wall stands on the straight way from where they come back (0: none). A man stops 3.5 before a wall at most.
float WallBefore(const std::vector<svrfmt::StageTriangle>& t, const float* back, const float* gate) {
  const float o[3] = {back[0], back[1] - 10.0f, back[2]}, d[3] = {gate[0] - o[0], gate[1] - 10.0f - o[1], gate[2] - o[2]};
  const float length = std::hypot(d[0], d[2]);
  float first = 1.0f;
  for (const auto& s : t) {
    const auto& c = s.at;
    float a[3], b[3], v[3];
    for (int i = 0; i < 3; ++i) a[i] = c[1][i] - c[0][i], b[i] = c[2][i] - c[0][i], v[i] = o[i] - c[0][i];
    const float h[3] = {d[1] * b[2] - d[2] * b[1], d[2] * b[0] - d[0] * b[2], d[0] * b[1] - d[1] * b[0]};
    const float det = a[0] * h[0] + a[1] * h[1] + a[2] * h[2];
    if (std::fabs(det) < 0.001f) continue;
    const float u = (v[0] * h[0] + v[1] * h[1] + v[2] * h[2]) / det;
    const float q[3] = {v[1] * a[2] - v[2] * a[1], v[2] * a[0] - v[0] * a[2], v[0] * a[1] - v[1] * a[0]};
    const float w = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det, at = (b[0] * q[0] + b[1] * q[1] + b[2] * q[2]) / det;
    if (u >= 0.0f && w >= 0.0f && u + w <= 1.0f && at > 0.0f) first = std::min(first, at);
  }
  return (1.0f - first) * length;
}

// The gate at the ring and where they come back: the arena mod's backstage_gate= / backstage_arrive=, else the top of the ramp - there has
// to be floor in both.
bool FindPlaces(const Bytes& arena, const std::string& manifest, AccessPlaces& p, std::string& why) {
  const auto t = svrfmt::StageTriangles(arena);
  if (t.empty()) return why = "the arena has no stage collision", false;
  for (const auto& s : t)
    for (const auto& c : s.at)
      if (c[2] < kAccessRoomLine + 5.0f) return why = fmt::format("the arena's floor reaches to z {:.0f}, where the rooms are", c[2]), false;
  float gate[5] = {0, -18, 287, 180, 10}, back[4] = {0, -18, 264, 0};
  const std::string g = Line(manifest, "backstage_gate="), b = Line(manifest, "backstage_arrive=");
  if (!g.empty() && std::sscanf(g.c_str(), "%f,%f,%f,%f,%f", &gate[0], &gate[1], &gate[2], &gate[3], &gate[4]) < 4)
    return why = "backstage_gate= isn't x,y,z,facing[,reach]", false;
  if (!b.empty() && std::sscanf(b.c_str(), "%f,%f,%f,%f", &back[0], &back[1], &back[2], &back[3]) != 4)
    return why = "backstage_arrive= isn't x,y,z,facing", false;
  if (!g.empty() && b.empty()) back[0] = gate[0], back[2] = gate[2] - 23;
  if (!Standing(t, gate[0], gate[2], gate[1])) return why = fmt::format("no floor at the gate ({:.0f}, {:.0f})", gate[0], gate[2]), false;
  if (!Standing(t, back[0], back[2], back[1])) return why = fmt::format("no floor to come back to ({:.0f}, {:.0f})", back[0], back[2]), false;
  std::copy(gate, gate + 3, p.gate), p.reach = std::clamp(gate[4], 3.0f, 40.0f);
  if (const float w = WallBefore(t, back, gate); w > 0.0f && w + 3.5f + 2.0f > p.reach)
    return why = fmt::format("a wall {:.0f} before the gate ({:.0f}, {:.0f}): nobody gets there", w, gate[0], gate[2]), false;
  p.back_y = back[1], p.facing = back[3] * 3.14159265f / 180.0f;
  // (six men round it: {to the right, behind}, for one who looks at the ring)
  static constexpr float kRound[6][2] = {{9, 8}, {-9, 8}, {9, -8}, {-9, -8}, {22, 0}, {-22, 0}};
  const float c = std::cos(p.facing), s = std::sin(p.facing);
  for (size_t i = 0; i < 6; ++i) {
    float* q = p.back[i];
    q[0] = back[0] + c * kRound[i][0] + s * kRound[i][1], q[1] = back[2] - s * kRound[i][0] + c * kRound[i][1];
    float y = 0;
    const bool floor = Standing(t, q[0], q[1], y) && std::fabs(y - p.back_y) <= 3.0f;
    const float at[3] = {q[0], p.back_y, q[1]}, from[3] = {back[0], p.back_y, back[2]};
    const bool wall = WallBefore(t, from, at) > 0.0f;  // (the stage's floor goes on behind its back wall: a place there is out of the arena)
    if (!floor || wall) {
      if (i < 4) return why = fmt::format("{} ({:.0f}, {:.0f})", floor ? "a wall between where they come back and" : "no floor for everybody to come back to", q[0], q[1]), false;
      q[0] = back[0], q[1] = back[2] + (i == 4 ? 0.0f : 0.1f);  // (a narrow stage: the fifth and sixth in the middle)
    }
  }
  p.sides = g.empty() && b.empty();
  for (const float side : {-1.0f, 1.0f}) {
    const float at[3] = {side * kSideX, gate[1], gate[2]}, middle[3] = {side * 44.0f, back[1], 264.0f};
    float floor = 0;
    p.sides = p.sides && Standing(t, at[0], at[2], floor) && std::fabs(floor - gate[1]) <= 3.0f && !(WallBefore(t, middle, at) > 0.0f) && !(WallBefore(t, back, middle) > 0.0f);
    for (const auto& q : kSideBack) {
      float y = 0;
      p.sides = p.sides && Standing(t, side * q[0], q[1], y) && std::fabs(y - p.back_y) <= 3.0f;
    }
  }
  return true;
}

// "own:now own:now ...", as the note beside a made file has them.
bool ReadNumbers(const std::string& s, std::vector<std::pair<uint32_t, uint32_t>>& out) {
  out.clear();
  std::istringstream in(s);
  for (std::string w; in >> w;) {
    uint32_t own = 0, now = 0;
    if (std::sscanf(w.c_str(), "%u:%u", &own, &now) != 2 || now >= 399) return false;
    out.push_back({own, now});
  }
  return !out.empty();
}

std::mutex g_make_mutex;             // (one is made at a time)
std::map<std::string, Made> g_made;  // (by its stamp: as made or found in this run; under g_make_mutex)
std::string g_in_use;                // (the made file an arena plays now; under g_make_mutex)

// Older ones go, by their exact names, with the copies crowd_off.cpp made of them.
void Tidy(const fs::path& keep) {
  std::error_code ec;
  std::vector<std::pair<fs::file_time_type, fs::path>> all;
  for (const auto& e : fs::directory_iterator(Folder(), ec)) {
    const std::string name = e.path().filename().string();
    const bool ours = std::any_of(std::begin(kName) + 1, std::end(kName), [&](const char* c) { return name.ends_with(fmt::format("_{}.pac", c)) || name.ends_with(fmt::format("_{}1.pac", c)); });
    if (!e.is_regular_file(ec) || !ours) continue;
    std::error_code e1;
    const auto used = fs::last_write_time(e.path().string() + ".stamp", e1);  // (written again each time it is used)
    all.emplace_back(e1 ? fs::file_time_type::min() : used, e.path());
  }
  std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (size_t i = kKeep; i < all.size(); ++i) {
    const fs::path& p = all[i].second;
    const std::string name = p.filename().string();
    if (p == keep || name == g_in_use) continue;
    fs::remove(p, ec), fs::remove(p.string() + ".stamp", ec);
    std::erase_if(g_made, [&](const auto& m) { return fs::path(m.second.file).filename() == name; });
    for (const char* half : {"", "half_"}) {
      const fs::path copy = BackstageModsRoot() / "ArenaCrowdless" / (std::string(half) + kFolder + "_" + name);
      fs::remove(copy, ec), fs::remove(copy.string() + ".stamp", ec);
    }
    REXLOG_INFO("backstage access: {} deleted, the oldest of {}", name, all.size());
  }
}

// The file for arena `number` as `source` (relative; empty: the game's own) has it, with all of the world's rooms or the one alone. Any thread; slow the first time.
Made Make(int number, const std::string& source, const std::string& manifest, Choice c, bool all, bool eleven = false) {
  std::lock_guard lock(g_make_mutex);
  Made m;
  const int row = eleven ? ElevenRow(c) : RowOf(c);
  if (row < 0) return m.why = "its room mod isn't installed", m;
  m.row = row;
  const BackstageRow& r = BackstageRows()[size_t(row)];
  const fs::path game = BackstageModsRoot().parent_path();
  const fs::path arena = source.empty() ? game / "pac" / "bg" / fmt::format("BG{:02}.PAC", number) : game / fs::u8path(source);
  const fs::path room = fs::path(r.dir) / "arena.pac";
  const std::string s1 = Stamp(arena), s2 = Stamp(room), s3 = Stamp(fs::path(r.dir) / "hctp.txt");
  if (s1.empty() || s2.empty() || s3.empty()) return m.passing = true, m.why = "a file is missing: " + (s1.empty() ? arena : room).string(), m;
  std::string stem = Lower(arena.stem().string());
  if (stem == "arena") stem = Lower(arena.parent_path().filename().string());
  const std::string name = fmt::format("{}_{}{}.pac", stem, kName[c], eleven ? "11" : all ? "" : "1");
  const std::string stamp = fmt::format("4|{}|{}|{}|{}|{}|{}|{}|{}", all, source, s1, r.dir, s2, s3, Line(manifest, "backstage_gate="),
                                        Line(manifest, "backstage_arrive="));
  if (const auto it = g_made.find(stamp); it != g_made.end()) {
    std::error_code ec;
    if (!it->second.ok) return it->second;
    if (fs::exists(Folder() / name, ec)) {
      fs::last_write_time((Folder() / name).string() + ".stamp", fs::file_time_type::clock::now(), ec);  // (used last: Tidy)
      return it->second;
    }
  }

  const auto t0 = std::chrono::steady_clock::now();
  Bytes a, b, out;
  svrfmt::AccessRoom part;
  m.at.all_rooms = all;
  if (!svrfmt::ReadFile(arena.string(), a)) m.passing = true, m.why = "the arena's file can't be read";
  else if (ReadRoom(r.dir, BackstageAccessWayRoom(c - 1), m.at.all_rooms, part, m.why) && FindPlaces(a, manifest, m.at, m.why)) {
    const fs::path file = Folder() / name, note = file.string() + ".stamp";
    std::error_code ec;
    std::string had, numbers;
    if (std::ifstream in(note); in) std::getline(in, had), std::getline(in, numbers);
    if (had == stamp && fs::exists(file, ec) && ReadNumbers(numbers, m.at.models)) {
      m.ok = true;
    } else {
      svrfmt::AccessResult res;
      if (!svrfmt::ReadFile(room.string(), b)) m.passing = true, m.why = "the room's file can't be read";
      else if (svrfmt::AccessMerge(a, b, part, out, res, m.why)) {
        m.at.models = res.numbers;
        numbers.clear();
        for (const auto& [own, now] : res.numbers) numbers += fmt::format("{}:{} ", own, now);
        fs::create_directories(Folder(), ec);
        const fs::path tmp = file.string() + ".tmp";
        fs::remove(note, ec);
        m.ok = svrfmt::WriteFile(tmp.string(), out);
        if (m.ok) fs::rename(tmp, file, ec), m.ok = !ec;
        if (!m.ok) m.passing = true, m.why = "the file can't be written (is the drive full?)", fs::remove(tmp, ec);
        else
          REXLOG_INFO("backstage access: {} made - {} models of {}, {} textures ({} under a new name), {:.1f} MB (the arena {:.1f}), {:.1f} s{}",
                      file.string(), res.models, m.at.all_rooms ? "all rooms" : "one room", res.textures, res.renamed, double(out.size()) / 1e6, double(a.size()) / 1e6,
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(),
                      res.lost.empty() ? std::string() : fmt::format(", {} textures found nowhere", res.lost.size()));
      }
    }
    if (m.ok) {
      std::ofstream(note, std::ios::trunc) << stamp << "\n" << numbers << "\n";
      m.file = fmt::format("Mods/{}/{}", kFolder, name);
      Tidy(file);
    }
  }
  if (!m.ok) REXLOG_WARN("backstage access: no {} {} with {} - {}", kLabel[c], all ? "rooms, all of them," : "room", arena.string(), m.why);
  if (!m.passing) g_made[stamp] = m;
  return m;
}

// All rooms if the arena can have them, else the one. eleven: SYM's eleven before the nine, if they are there (the file can get too big: AccessMerge's limit).
Made MakeBest(int number, const std::string& source, const std::string& manifest, Choice c, bool eleven) {
  if (eleven && ElevenRow(c) >= 0)
    if (Made m = Make(number, source, manifest, c, true, true); m.ok && m.at.all_rooms) return m;
  Made m = Make(number, source, manifest, c, true);
  return m.ok || m.passing ? m : Make(number, source, manifest, c, false);
}

// In the background, from the match card: the last one asked for.
struct Wanted {
  int number = -1;
  std::string source, manifest;
  Choice choice = kOff;
  bool eleven = false;
  bool operator==(const Wanted&) const = default;
};
std::mutex g_want_mutex;
std::condition_variable g_want_wake;
Wanted g_want, g_done_for;  // (under g_want_mutex, as the next)
bool g_worker = false, g_new = false;
int g_done = 0;  // (1 there, -1 it can't be, -2 a file couldn't be read or written)

void Worker() {
  rex::thread::set_current_thread_name("backstage access");
  for (;;) {
    Wanted w;
    {
      std::unique_lock lock(g_want_mutex);
      g_want_wake.wait(lock, [] { return g_new; });
      g_new = false, w = g_want;
    }
    const Made m = MakeBest(w.number, w.source, w.manifest, w.choice, w.eleven);
    std::lock_guard lock(g_want_mutex);
    g_done_for = w, g_done = m.ok ? 1 : m.passing ? -2 : -1;
  }
}
// A failure of the drive's isn't for good: the next Ask tries again (a new choice, a new match).
void TryAgain() {
  std::lock_guard lock(g_want_mutex);
  if (g_done == -2) g_done = 0, g_done_for = g_want = {};
}
// 0 on its way, 1 there, -1 it can't be, -2 a file couldn't be read or written.
int Ask(const Wanted& w) {
  std::lock_guard lock(g_want_mutex);
  if (w == g_done_for) return g_done;
  if (w == g_want) return 0;
  g_want = w, g_new = true;
  if (!g_worker) g_worker = true, std::thread(Worker).detach();
  g_want_wake.notify_one();
  return 0;
}

// The arena's file as it is without a room of ours in it.
struct Swap {
  int arena = -1;
  std::string file, before;
};
std::mutex g_swap_mutex;
Swap g_swap;
std::string SourceOf(int arena) {
  const std::string now = ArenaFileNow(arena);
  std::lock_guard lock(g_swap_mutex);
  return g_swap.arena == arena && now == g_swap.file ? g_swap.before : now;
}

// ---- the row

struct Card {
  bool shown = false;
  Kind kind = Kind::kOther;
  int arena = -1;
  bool tools = false;  // (its match is one of match_tools.h's)
  bool many = false;   // (more than two men: TooMany)
};
std::mutex g_card_mutex;
Card g_card;
std::atomic<int64_t> g_card_at{0};
std::atomic<int> g_step{0};
std::atomic<bool> g_card_seen{false};  // (a match card since the last load)
std::atomic<int> g_card_tools{-1};     // (its Card::tools, kept when the card goes, before the load; -1: none shown)
std::atomic<int> g_now{kOff};          // (this match's)

bool Online() { return P2POnlineMode() || P2PMatchLobby().in; }

Choice Picked() { return FromName(REXCVAR_GET(backstage_access)); }

class Row final : public rex::ui::ImGuiDialog {
 public:
  explicit Row(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (NowMs() - g_card_at.load() > 250) return;
    Card card;
    {
      std::lock_guard lock(g_card_mutex);
      card = g_card;
    }
    if (!card.shown) return;
    if (card.kind == Kind::kBackstage && SymTimeOffered()) return TimeRow(io);
    std::vector<Choice> can = {kOff};
    for (const Choice c : {kHctp, kSym, kSymWinter, kSymPlaza})
      if (RowOf(c) >= 0) can.push_back(c);
    std::string note;
    const bool open = Allowed(card.kind) && can.size() > 1;
    if (!Allowed(card.kind)) note = WhyNot(card.kind);
    else if (can.size() == 1) note = "Needs a backstage mod: HCTP or SYM rooms.";
    const int step = g_step.exchange(0);
    size_t at = 0;
    if (open) {
      for (size_t i = 0; i < can.size(); ++i)
        if (can[i] == Picked()) at = i;
      if (step) {
        TryAgain();
        at = (at + can.size() + size_t(step + int(can.size()))) % can.size();
        rex::cvar::SetFlagByName("backstage_access", kName[can[at]]);
        SaveConfigSetting("backstage_access", fmt::format("\"{}\"", kName[can[at]]));
        REXLOG_INFO("backstage access: {} chosen on the match card", kLabel[can[at]]);
      }
      const auto has = [&](Choice c) { return std::find(can.begin(), can.end(), c) != can.end(); };
      if (can[at] == kSymPlaza && card.many) {
        note = kTooMany;
      } else if (can[at] != kOff) {
        const int there = Ask({card.arena, SourceOf(card.arena), ArenaModManifest(), can[at], ElevenRow(can[at]) >= 0});
        note = there > 0 ? "Press Y at the top of the ramp to go backstage." : there == -2 ? "A file can't be read or written. Is the drive full?" : there < 0 ? "Not in this arena." : "Getting the arena ready...";
      } else if (!has(kSym) && !has(kSymWinter) && !has(kSymPlaza)) {
        note = "The SYM rooms mod isn't installed.";
      } else if (!has(kHctp)) {
        note = "The HCTP rooms mod isn't installed.";
      } else if (!has(kSym) || !has(kSymWinter) || !has(kSymPlaza)) {  // (an older set, or not all of it)
        note = fmt::format("The SYM rooms mod installed here has no {}.", kLabel[!has(kSym) ? kSym : !has(kSymWinter) ? kSymWinter : kSymPlaza]);
      }
    }
    const HudRowHits hits = DrawHudRow(io.DisplaySize.x, io.DisplaySize.y, 0.04f, open ? "BACKSTAGE ACCESS  LB/RB" : "BACKSTAGE ACCESS",
                                       kLabel[can[at]], note, "", !open);
    if (open) {  // (the touch MENU layout's LB / RB say what they change here)
      svr2011::TouchPromptCaption(0, 0x0100, "BACKSTAGE <");
      svr2011::TouchPromptCaption(0, 0x0200, "BACKSTAGE >");
    }
    if (open && ImGui::IsMouseClicked(0)) {
      const ImVec2 m = io.MousePos;
      const auto in = [&](const float (&r)[4]) { return m.x >= r[0] && m.x <= r[2] && m.y >= r[1] && m.y <= r[3]; };
      if (in(hits.left)) g_step = -1;
      if (in(hits.right)) g_step = 1;
    }
  }

 private:
  // (a match in one of SYM's or HCTP's rooms is backstage already: the row has its time limit instead [match_types.h SymTimeOffered])
  static void TimeRow(ImGuiIO& io) {
    if (const int step = g_step.exchange(0)) SymTimeStep(step);
    const int minutes = SymTimeMinutes();
    const HudRowHits hits = DrawHudRow(io.DisplaySize.x, io.DisplaySize.y, 0.04f, "TIME LIMIT  LB/RB", minutes ? fmt::format("{} MINUTES", minutes) : "NO LIMIT",
                                       minutes ? "When the time is up, the match is over." : "", "", false);
    svr2011::TouchPromptCaption(0, 0x0100, "TIME <");
    svr2011::TouchPromptCaption(0, 0x0200, "TIME >");
    if (!ImGui::IsMouseClicked(0)) return;
    const auto in = [m = io.MousePos](const float (&r)[4]) { return m.x >= r[0] && m.x <= r[2] && m.y >= r[1] && m.y <= r[3]; };
    if (in(hits.left)) g_step = -1;
    if (in(hits.right)) g_step = 1;
  }
};

}  // namespace

int BackstageChoiceRow(int choice) { return choice > 0 && choice <= kBackstageChoices ? RowOf(Choice(choice)) : -1; }
const char* BackstageChoiceLabel(int choice) { return choice > 0 && choice <= kBackstageChoices ? kLabel[choice] : nullptr; }
static_assert(std::size(kName) == size_t(kBackstageChoices) + 1);

void InstallBackstageChoice(rex::ui::ImGuiDrawer* drawer) { new Row(drawer); }  // (lives for the whole run)

void BackstageChoicePad(uint16_t buttons) {
  static uint16_t was = 0;
  const uint16_t pressed = buttons & ~was;
  was = buttons;
  if (NowMs() - g_card_at.load() > 250) return;
  if (pressed & 0x0100) g_step = -1;  // LB
  if (pressed & 0x0200) g_step = 1;   // RB
}

void BackstageChoiceVsScreen(const uint8_t* base, uint32_t screen) {
  constexpr uint32_t kMatch = 764, kOver = 772, kState = 5044, kUp = 8;
  if (screen < 0x10000) return;
  g_card_seen = true;
  Card c;
  const uint32_t match = Rd32(base + screen + kMatch), rules = Rd32(base + kRules);
  if (match && rules && !Rd32(base + screen + kOver) && Rd32(base + screen + kState) == kUp && !Online() && !Rd32(base + kStoryContext)) {
    const uint32_t rule = Rd32(base + match);
    if (rule < kNumRules) {
      uint8_t o[kOptionSize];
      std::memcpy(o, base + rules + kOptions + rule * kOptionSize, kOptionSize);
      const uint8_t* own = base + match + 8;  // (the MATCH CREATOR's: +0 the ring, +7 over the top rope, +17 RING OUT)
      if (own[0]) o[9] = 1;
      if (own[7]) o[6] = 1;
      if (BattleRoyal(rule) && own[17]) o[4] = 0;
      c.tools = MatchToolsMatch(match), g_card_tools = c.tools ? 1 : 0;
      c.shown = true, c.kind = NotYet(KindOf(rule, o), c.tools), c.arena = ArenaNumberFor(int(Rd32(base + match + 84)));
      c.many = TooMany(kSymPlaza, o);
    }
  }
  {
    std::lock_guard lock(g_card_mutex);
    g_card = c;
  }
  g_card_at = NowMs();
}

namespace {
std::atomic<bool> g_practice_in{false};  // (the room that is in is the practice ring's)

// This load's match gets the choice (`armed`; off: a room still in is taken out), its arena file goes in. practice: the practice ring's load
// (practice_access.h) - with a memory figure of its own, and not told to the match's recording.
void Arm(uint8_t* base, Choice armed, bool online, bool tools, bool practice) {
  const uint32_t rule = base[kLive], arena = Rd32(base + kLive + 64);

  {  // The arena's own file back, if it still has ours.
    std::unique_lock lock(g_swap_mutex);
    const Swap was = std::exchange(g_swap, {});
    lock.unlock();
    if (was.arena >= 0 && ArenaFileNow(was.arena) == was.file) RedirectArena(was.arena, was.before);
  }
  SetBackstageAccess(-1, 0, {}, {});
  g_now = kOff, g_practice_in = false;
  if (armed == kOff || arena >= 100) return;
  // (online only as offered: online_rules.cpp puts the choice into ONE ON ONE - NORMAL's list alone. Looked at again here, with what every game of the match has
  // alike: should another match ever carry it, the way is shut in all of them)
  if (const int men = base[kLive + 34] & 0x7F; online && (rule != 0x00 || men > 2)) {
    REXLOG_WARN("backstage access: {} agreed online, but not in this match (rule {:02X}, {} fighters): only in ONE ON ONE - NORMAL, the way stays shut in every game",
                kLabel[armed], rule, men);
    return;
  }
  const Kind kind = NotYet(KindOf(rule, base + kLive), tools);
  if ((Online() && !online) || Rd32(base + kStoryContext) || g_active_row >= 0 || !Allowed(kind) || TooMany(armed, base + kLive)) {
    REXLOG_INFO("backstage access: {} chosen, but not in this match (rule {:02X}, arena {}): {}", kLabel[armed], rule, arena,
                Online() && !online ? "online" : Rd32(base + kStoryContext) ? "Road to WrestleMania" : g_active_row >= 0 ? "a backstage match" : !Allowed(kind) ? WhyNot(kind) : kTooMany);
    return;
  }
  const std::string before = ArenaFileNow(int(arena));
  const auto t0 = NowMs();
  // (test aid SVR2011_TEST_BACKSTAGE_ROOMS=all|one: whatever the memory says)
  static const std::string rooms = Env("SVR2011_TEST_BACKSTAGE_ROOMS");
  // (The game comes here on the way out of a match too, EXIT, with that match's stage still loaded: the memory free then says nothing of the next
  // match's. 70 MB made it "one room", and a file of one room for a second in the black: tm23_a4w. What the last load found holds on.)
  static struct Load { Choice armed = kOff; uint32_t mb = 0; } lasts[2];
  Load& last = lasts[practice];
  const bool leaving = BackstageAccessStageThere() && last.armed == armed;
  // (test aid SVR2011_TEST_BACKSTAGE_MB=<n>: the load counts as this many MB free. It is read before the arena is loaded, so no arena mod lowers it; six men leave 115)
  static const int test_mb = std::atoi(Env("SVR2011_TEST_BACKSTAGE_MB").c_str());
  const uint32_t now_free = test_mb > 0 ? uint32_t(test_mb) : ConsoleMemoryFree(), mb = leaving ? last.mb : now_free;
  if (leaving) REXLOG_INFO("backstage access: the last match's stage is still loaded, {} MB of memory free - the {} MB of its own load count", now_free, mb);
  last = {armed, mb};
  const bool one = rooms == "one" || (rooms != "all" && mb && mb < kFullNeeds[armed]);
  if (one) REXLOG_WARN("backstage access: one room only - {} MB of memory free, all rooms want {}", mb, kFullNeeds[armed]);
  const bool eleven = !one && !online && !practice && ElevenRow(armed) >= 0 && (rooms == "all" || !mb || mb >= kElevenNeeds);
  if (!one && !eleven && !online && !practice && ElevenRow(armed) >= 0) REXLOG_WARN("backstage access: nine rooms, not eleven - {} MB of memory free, those want {}", mb, kElevenNeeds);
  const Made m = one ? Make(int(arena), before, ArenaModManifest(), armed, false) : MakeBest(int(arena), before, ArenaModManifest(), armed, eleven);
  if (!m.ok) {
    REXLOG_WARN("backstage access: this match plays without it - {}", m.why);
    return;
  }
  {
    std::lock_guard lock(g_make_mutex);
    g_in_use = fs::path(m.file).filename().string();
  }
  if (!RedirectArena(int(arena), m.file)) {
    // (online the way stays shut in every game, online_access.h)
    ShowNotice("No backstage access in this match: its file couldn't be put in place (is the drive full?).", 8.0f);
    REXLOG_WARN("backstage access: this match plays without it - {} couldn't be put in place", m.file);
    return;
  }
  {
    std::lock_guard lock(g_swap_mutex);
    g_swap = {int(arena), m.file, before};
  }
  const BackstageRow& row = BackstageRows()[size_t(m.row)];
  const bool has_eleven = eleven && m.row == ElevenRow(armed);
  const uint32_t needs = has_eleven ? kElevenNeeds : kFullNeeds[armed];
  AccessPlaces at = m.at;
  const bool has_table = std::count(row.load_weapons.begin(), row.load_weapons.end(), 5) ||
                         std::any_of(row.weapons.begin(), row.weapons.end(), [](const auto& w) { return w.model == 5; });
  // (laid out by the rooms' own code, in a room behind the first)
  if (has_table && at.all_rooms && BackstageRoomCode()) {
    at.table = !mb || mb >= needs + kTableNeeds;
    if (!at.table)
      REXLOG_WARN("backstage access: the table's motions don't load for the room - {} MB of memory free, they want {}: no table lies there unless the match's "
                  "own rule brings them", mb, needs + kTableNeeds);
  }
  at.online = online;
  SetBackstageAccess(armed - 1, arena, row.gimmick, at);
  if (online) OnlineAccessBegin(true);
  if (!practice) g_now = armed;
  g_practice_in = practice;
  REXLOG_INFO("backstage access: {}, {}, {} MB of memory free, for this match (rule {:02X}, arena {}, {}) - gate at ({:.0f} {:.0f} {:.0f}), waited {} ms", kLabel[armed],
              has_eleven ? "all eleven rooms" : m.at.all_rooms ? "all rooms" : "one room", mb, rule,
              arena, before.empty() ? "the game's own" : before, m.at.gate[0], m.at.gate[1], m.at.gate[2], NowMs() - t0);
  if (armed == 2) REXLOG_INFO("backstage access: the two gates at the sides of the stage are {}", m.at.sides ? "open" : "shut: no room for them in this arena, or it has its own gate");
}
}  // namespace

void BackstageChoiceAtLoad(uint8_t* base, bool session) {
  TryAgain();
  if (BackstageAccessByTestVariable()) return;
  const uint32_t rule = base[kLive], arena = Rd32(base + kLive + 64);
  static uint32_t last_rule = ~0u, last_arena = ~0u;
  static Choice own = kOff;  // (this player's own choice, for the matches offline)
  static const std::string test = Env("SVR2011_TEST_BACKSTAGE_CHOICE");
  bool tools = MatchToolsMatch();  // (the last set-up's; with a match card before it, that card's match)
  if (g_card_seen.exchange(false)) {
    own = Picked();
    if (const int shown = g_card_tools.exchange(-1); shown >= 0) tools = shown == 1;
  }
  else if (rule != last_rule || arena != last_arena) own = kOff;
  if (!test.empty()) own = FromName(test);
  // (a session's match: what its lobby agreed on, never this player's own)
  const bool online = session;
  const Choice armed = online ? Choice(std::clamp(OnlineRoomAccess(), 0, kBackstageChoices)) : own;
  OnlineAccessBegin(false);
  last_rule = rule, last_arena = arena;
  Arm(base, armed, online, tools, false);
}

void BackstageChoiceOut(uint8_t* base) {
  if (g_now == kOff || BackstageAccessByTestVariable()) return;
  REXLOG_INFO("backstage access: a lobby opens - the last match's rooms go out of its arena");
  OnlineAccessBegin(false);
  Arm(base, kOff, false, false, false);
}

int BackstageArenaGate(const uint8_t* base, int arena) {
  if (Online() || Rd32(base + kStoryContext) || arena < 0 || arena >= 100 || RowOf(kHctp) < 0) return -1;
  const int there = Ask({arena, SourceOf(arena), ArenaModManifest(), kHctp});
  return there < 0 ? -1 : there;
}

bool BackstageArenaLoads(uint8_t* base) {
  TryAgain();
  Arm(base, kHctp, false, false, false);
  if (g_now != kHctp) return false;
  BackstageAccessFromRoom();
  return true;
}

bool BackstageChoicePracticeIn() { return g_practice_in; }

void BackstageChoiceAtPractice(uint8_t* base, int choice) {
  if (choice <= 0 && !g_practice_in) return;  // (a room that is in is a match's own: BackstageChoiceAtLoad put it there for this very load)
  TryAgain();
  Arm(base, choice > 0 && choice <= kBackstageChoices ? Choice(choice) : kOff, false, false, true);
}

std::string BackstageChoiceNow() { return kName[g_now.load()]; }

}  // namespace svr2011
