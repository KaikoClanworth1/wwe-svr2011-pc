// WWE SmackDown vs. Raw 2011 - the value of each installed backstage row (backstage_match.h), worked out once in a run, off the game's
// threads. About a second for the 13 rows of the test set, so nothing is kept on disk: what is said is always about the files as they are.
// No game parts in here.
#include "../backstage_match.h"

#include <chrono>
#include <map>
#include <mutex>
#include <thread>

#include <rex/logging.h>

#include "../backstage_rows.h"
#include "../weapon_places.h"
#include "match_value.h"

namespace fs = std::filesystem;

namespace svr2011 {
namespace {

std::mutex g_mu;
bool g_started = false;
bool g_ended = false;
std::map<fs::path, RoomValue> g_values;

std::string Name(const fs::path& p) {
  const auto u = p.filename().u8string();
  return {u.begin(), u.end()};
}

// match.txt's words after "room <row>", empty without such a line. *there: whether there is a match.txt.
std::vector<std::string> Said(const fs::path& row, bool* there) {
  const bool in_package = row.parent_path().filename() == "rows";
  const auto d = match_value::Read((in_package ? row.parent_path().parent_path() : row) / "match.txt");
  *there = d.has_value();
  for (const std::string& l : match_value::Lines(d.value_or("")))
    if (auto w = match_value::Split(l, ' '); w.size() >= 3 && w[0] == "room" && w[1] == Name(row)) return {w.begin() + 2, w.end()};
  return {};
}

void Work(fs::path mods) {
  const auto t0 = std::chrono::steady_clock::now();
  std::map<fs::path, match_value::Parts> done;
  const auto places = BackstageWeaponDirs(mods);
  size_t ready = 0, all = 0;
  for (const auto& row : BackstageRowDirs(mods)) {
    RoomValue r;
    try {
      const fs::path data = BackstageDataDir(row);
      // (a room's weapons are its own mod's, as in its match: another mod may bring some of the same names)
      const auto v = match_value::Room(row, data, [&](const std::string& n) { return RoomWeapon(places, data, n); }, &done);
      bool there = false;
      const auto said = Said(row, &there);
      r.content = v.content;
      const auto from = match_value::Split(v.made_from, ' ');
      r.disc = from[0], r.own = from.size() > 1 ? from[1] : "-";
      r.files = !there ? RoomFiles::kOld : v.value.empty() || said.empty() || said[0] != v.value ? RoomFiles::kChanged : RoomFiles::kReady;
      if (r.files == RoomFiles::kReady) r.value = v.value;
      REXLOG_INFO("backstage rooms: '{}' {} (content {}, disc {}, 2011 {}){}", Name(row),
                  r.files == RoomFiles::kReady ? "value " + v.value
                  : r.files == RoomFiles::kOld ? "has no match.txt: not for online play; its value would be " + v.value
                                               : "isn't as it was made: not for online play",
                  r.content, r.disc, r.own,
                  r.files != RoomFiles::kChanged ? ""
                  : !v.wrong.empty()             ? " - " + v.wrong
                                                 : " - worked out " + v.value + ", match.txt says " + (said.empty() ? "nothing" : said[0]));
    } catch (const std::exception& e) {
      r = {RoomFiles::kChanged, "", "", "", ""};
      REXLOG_WARN("backstage rooms: a row's value can't be worked out: {}", e.what());
    } catch (const match_value::Bad& b) {
      r = {RoomFiles::kChanged, "", "", "", ""};
      REXLOG_WARN("backstage rooms: a row's match.txt {}", b.what);
    }
    ++all, ready += r.files == RoomFiles::kReady;
    std::lock_guard lock(g_mu);
    g_values[row] = r;
  }
  REXLOG_INFO("backstage rooms: {} of {} rows can be compared online ({:.1f} s)", ready, all,
              std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  std::lock_guard lock(g_mu);
  g_ended = true;
}

}  // namespace

RoomValue BackstageRoomValue(const fs::path& mods, const fs::path& row) {
  std::lock_guard lock(g_mu);
  if (!g_started) {
    g_started = true;
    std::thread([mods] {
      try {
        Work(mods);
      } catch (const std::exception& e) {  // (the folders themselves can't be read: no row is ready)
        REXLOG_WARN("backstage rooms: {}", e.what());
        std::lock_guard l(g_mu);
        g_ended = true;
      }
    }).detach();
  }
  if (const auto it = g_values.find(row); it != g_values.end()) return it->second;
  RoomValue r;
  if (g_ended) r.files = RoomFiles::kChanged;  // (not one of the rows there were at the start)
  return r;
}

}  // namespace svr2011
