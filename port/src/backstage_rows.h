// WWE SmackDown vs. Raw 2011 - which folders in Mods/Backstage hold backstage rows and their weapons: every reader asks here.
//
// A backstage mod is one row (arena.pac, manifest row=), or several in one: its manifest names them in rows=<a>,<b>,...
// and each is rows/<name>/, a folder as a one-row mod is; they are on or off together. In a rows= mod only the named ones count,
// in that order. The rooms' own weapons: _hctp_weapons/<folder>/ (the converter's shared place), then weapons/<folder>/
// in each mod that is on. The same folder name twice is one weapon, the first found.
// A row counts only when its OWN manifest has type=backstage, row=, hctp=<a room> above 0 and needs= 2.3.0 or later (Main, 24 Dec):
// older backstage mods, which replace or add to the stock one, stay off, and so do the rooms the converters of 2.1.0 - 2.1.5 wrote. A
// rows= mod's own needs= wakes nothing: an old row packed into a new mod is still old. A line given twice: the last. (test aid SVR2011_TEST_BACKSTAGE_MODS=all: those too)
// Several rows can start in one world: a row's world=<folder> names the folder beside its own that has their arena.pac, gimmick.pac, hctp.txt
// and sounds; its own manifest has the rest (row=, hctp= the room it starts in, box=, start=, weapons=) and its vs/ pictures.
// layout=<n> in the mod's own manifest: the way its files lie, 1 without the line. A mod of a later one than kBackstageLayout is left out whole.
// No game parts in here.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "mod_folder.h"

namespace svr2011 {

inline std::vector<std::filesystem::path> BackstageModDirs(const std::filesystem::path& mods, bool on_only = true) {
  std::error_code ec;
  std::vector<std::filesystem::path> out;
  for (std::filesystem::directory_iterator it(mods / "Backstage", ec), end; !ec && it != end; it.increment(ec))
    if (on_only ? IsModOn(*it) : IsModFolder(*it)) out.push_back(it->path());
  std::sort(out.begin(), out.end());
  return out;
}

inline constexpr size_t kMaxBackstageRows = 48;  // (of all mods together; more are left out, each with a warning in the log; what sets it: move_packs.cpp
                                               // kMaxGimmickPacs, the text of the game's pac list)

constexpr int kBackstageLayout = 1;
inline int BackstageLayout(const std::filesystem::path& mod) {
  std::ifstream in(mod / "manifest.txt", std::ios::binary);
  int n = 1;
  for (std::string l; std::getline(in, l);)
    if (l.rfind("layout=", 0) == 0) n = std::max(1, std::atoi(l.c_str() + 7));
  return n;
}

// A folder's name out of a manifest: the spaces round it off; "" when it is more than a name.
inline std::string BackstageFolderName(std::string n) {
  while (!n.empty() && (n.back() == '\r' || n.back() == ' ')) n.pop_back();
  while (!n.empty() && n.front() == ' ') n.erase(0, 1);
  return n.empty() || n[0] == '.' || n.find_first_of("/\\:") != std::string::npos ? "" : n;
}

// The rows rows= names, and whether there is such a line at all. A name that is more than a folder's name is left out.
inline bool BackstageRowNames(const std::filesystem::path& mod, std::vector<std::string>* names) {
  std::ifstream in(mod / "manifest.txt", std::ios::binary);
  for (std::string l; std::getline(in, l);) {
    if (l.rfind("rows=", 0) != 0) continue;
    for (size_t at = 5; at < l.size();) {
      const size_t end = std::min(l.find(',', at), l.size());
      const std::string n = BackstageFolderName(l.substr(at, end - at));
      at = end + 1;
      if (!n.empty() && std::find(names->begin(), names->end(), n) == names->end()) names->push_back(n);
    }
    return true;
  }
  return false;
}

// "2.10.0" is at least 2.3.0: by numbers, what is missing is 0. Anything else after a number ends it ("2.3.0b" is 2.3.0).
inline bool BackstageNeedsMet(const std::string& needs) {
  constexpr long kFirst[3] = {2, 3, 0};
  const char* p = needs.c_str();
  while (*p == ' ') ++p;
  for (const long want : kFirst) {
    char* end = nullptr;
    const long n = *p >= '0' && *p <= '9' ? std::strtol(p, &end, 10) : 0;
    if (n != want) return n > want;
    p = end && *end == '.' ? end + 1 : "";
  }
  return true;
}

// Where a row's rooms are: its own folder, or the one its world= names (as in rows=, never a path: empty when it is one). *line: what
// world= says.
inline std::filesystem::path BackstageDataDir(const std::filesystem::path& row, std::string* line = nullptr) {
  std::ifstream in(row / "manifest.txt", std::ios::binary);
  std::string world;
  bool has = false;
  for (std::string l; std::getline(in, l);)
    if (l.rfind("world=", 0) == 0) world = l.substr(6), has = true;
  while (!world.empty() && (world.back() == '\r' || world.back() == ' ')) world.pop_back();
  if (line) *line = world;
  if (!has || world.empty()) return row;
  world = BackstageFolderName(world);
  return world.empty() ? std::filesystem::path() : row.parent_path() / world;
}

inline bool BackstageRowAwake(const std::filesystem::path& row) {
  const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_MODS");
  if (v && std::string(v) == "all") return true;
  std::ifstream in(row / "manifest.txt", std::ios::binary);
  bool type = false, name = false, room = false, version = false;
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (l.rfind("type=", 0) == 0) type = l == "type=backstage";
    if (l.rfind("row=", 0) == 0) name = l.size() > 4;
    if (l.rfind("hctp=", 0) == 0) room = std::atoi(l.c_str() + 5) > 0;
    if (l.rfind("needs=", 0) == 0) version = BackstageNeedsMet(l.substr(6));
  }
  return type && name && room && version;
}

// The rows' folders of the mods that are on, in the menu's order: by the mods' folder names, a rows= mod's in its own order.
// (*left_out: a line for the log for each one that can't be shown)
inline std::vector<std::filesystem::path> BackstageRowsOf(const std::filesystem::path& mod, std::vector<std::string>* left_out = nullptr) {
  std::error_code ec;
  std::vector<std::filesystem::path> out;
  const auto say = [&](const std::string& what) {
    if (left_out) left_out->push_back(what);
  };
  if (const int n = BackstageLayout(mod); n > kBackstageLayout) {
    say(mod.filename().string() + ": layout " + std::to_string(n) + " needs a newer version (this one knows " + std::to_string(kBackstageLayout) + ")");
    return out;
  }
  const auto add = [&](const std::filesystem::path& row) {
    std::string world;
    const std::filesystem::path data = BackstageDataDir(row, &world);
    if (!data.empty() && std::filesystem::exists(data / "arena.pac", ec)) {
      if (BackstageRowAwake(row)) out.push_back(row);
    } else if (!world.empty()) {
      say("row '" + row.filename().string() + "': its world '" + world + "' " + (data.empty() ? "is no folder's name" : "has no arena.pac beside it"));
    } else if (row != mod) {
      say("row '" + row.filename().string() + "' of " + mod.filename().string() + ": no arena.pac");
    }
  };
  std::vector<std::string> names;
  if (!BackstageRowNames(mod, &names)) add(mod);
  for (const auto& n : names) add(mod / "rows" / n);
  return out;
}
inline std::vector<std::filesystem::path> BackstageRowDirs(const std::filesystem::path& mods, std::vector<std::string>* left_out = nullptr) {
  std::vector<std::filesystem::path> out;
  for (const auto& d : BackstageModDirs(mods))
    for (const auto& r : BackstageRowsOf(d, left_out)) out.push_back(r);
  return out;
}

// The places the rooms' own weapons lie in, first come first served.
inline std::vector<std::filesystem::path> BackstageWeaponDirs(const std::filesystem::path& mods, bool on_only = true) {
  std::error_code ec;
  std::vector<std::filesystem::path> out;
  const auto add = [&](const std::filesystem::path& p) {
    if (std::filesystem::is_directory(p, ec)) out.push_back(p);
  };
  add(mods / "Backstage" / "_hctp_weapons");
  for (const auto& d : BackstageModDirs(mods, on_only))
    if (!on_only || !BackstageRowsOf(d).empty()) add(d / "weapons");
  return out;
}

}  // namespace svr2011
