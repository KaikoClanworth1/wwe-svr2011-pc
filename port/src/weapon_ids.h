// WWE SmackDown vs. Raw 2011 - the weapon mods' ids (weapon_mods.cpp): which number a mod's folder gets.
//
// Mods/Weapons/ids.txt keeps "<folder>\t<id>", ids 160-201 (2.2.9 and before: to 255, which the
// game's settings index has no room for - svrfmt/weapon.h). An id stays its folder's, installed, switched off or
// removed, so a mod installed again gets its number back. Only when no id is free is one taken back for a mod that is
// on: from a folder that is gone, else from one that is switched off. An id past the last one counts as none: its mod
// gets another. Nothing else goes by the number: the WEAPONS picks, backstage rows and online keys name the folder
// (only picks saved by 2.1.5 and before go by it: `keep`; one past 201 is dropped with a log line).
// No game parts in here: tools/dev/test_weapon_ids.cpp runs it alone.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "backstage_rows.h"

namespace svr2011 {

// `folder`'s id: its own, else the first free one, else the lowest one whose folder is gone, else the lowest one whose
// folder is off (given `there` as `on`: never that - the HCTP rooms' own weapons) (added to `taken_back`, its line leaves `ids`) - never one in `keep`; 0: none left. `changed`: ids has
// a new line.
inline int WeaponIdFor(std::map<std::string, int>& ids, const std::string& folder, int first, int last,
                       const std::function<bool(const std::string&)>& there, const std::function<bool(const std::string&)>& on,
                       const std::set<int>& keep,
                       std::vector<std::pair<std::string, int>>& taken_back, bool& changed) {
  if (const auto it = ids.find(folder); it != ids.end() && it->second >= first && it->second <= last) return it->second;
  std::map<int, std::vector<std::string>> of;  // (id -> its folders: two only in a file changed by hand)
  for (const auto& [name, id] : ids)
    if (name != folder) of[id].push_back(name);
  int id = first;
  while (id <= last && of.count(id)) ++id;
  if (id > last) {
    for (const auto* used : {&there, &on}) {
      for (id = first; id <= last; ++id) {
        if (keep.count(id)) continue;
        bool unused = true;
        for (const auto& name : of[id]) unused = unused && !(*used)(name);
        if (unused) break;
      }
      if (id <= last) break;
    }
    if (id > last) return 0;
    for (const auto& name : of[id]) ids.erase(name), taken_back.emplace_back(name, id);
  }
  ids[folder] = id, changed = true;
  return id;
}

// Takes out of `folders` those from `first` on whose folder name one before `first` has: an id is a name's. -> their names.
inline std::vector<std::string> DropSameNames(std::vector<std::filesystem::path>& folders, size_t first) {
  std::vector<std::string> out;
  std::set<std::filesystem::path> names;
  for (size_t i = 0; i < first && i < folders.size(); ++i) names.insert(folders[i].filename());
  for (size_t i = first; i < folders.size();)
    if (names.count(folders[i].filename())) {
      out.push_back(folders[i].filename().string());
      folders.erase(folders.begin() + std::ptrdiff_t(i));
    } else {
      ++i;
    }
  return out;
}

// The ids extreme_weapons names by number ("<id>:<count>", as 2.1.5 saved a mod; since then "mod:<folder>:<count>").
inline std::set<int> WeaponIdsByNumber(const std::string& picks) {
  std::set<int> out;
  for (size_t at = 0; at < picks.size();) {
    const size_t end = std::min(picks.find(',', at), picks.size());
    const std::string item = picks.substr(at, end - at);
    at = end + 1;
    if (item.rfind("mod:", 0) == 0) continue;
    const size_t colon = item.find(':');
    if (colon == std::string::npos || std::atoi(item.c_str() + colon + 1) > 0) out.insert(std::atoi(item.c_str()));
  }
  return out;
}

// Whether Mods/Weapons/<folder> is there, on or off, or just being replaced: its copy beside it, as the installers
// put it - Android Mods/.new-Weapons-<folder> and .old-Weapons-<folder>, the launcher Mods/.old/Weapons-<folder>-<n>,
// the Mod Maker Mods/Weapons/.<folder>.new and .<folder>.old. What can't be read counts as there.
// The backstage rooms' own weapons (backstage_rows.h) share the ids: there as well.
inline bool WeaponFolderThere(const std::filesystem::path& mods, const std::string& folder) {
  namespace fs = std::filesystem;
  const auto there = [](const fs::path& p) {
    std::error_code ec;
    return fs::status(p, ec).type() != fs::file_type::not_found;
  };
  const fs::path weapons = mods / "Weapons";
  for (const fs::path& place : BackstageWeaponDirs(mods, false))
    if (there(place / folder)) return true;
  if (there(weapons / folder) || there(weapons / ("." + folder + ".old")) ||
      there(weapons / ("." + folder + ".new")) || there(mods / (".new-Weapons-" + folder)) || there(mods / (".old-Weapons-" + folder)))
    return true;
  const fs::path olds = mods / ".old";
  if (!there(olds)) return false;
  std::error_code ec;
  const fs::path::string_type start = fs::path("Weapons-" + folder + "-").native();
  for (fs::directory_iterator it(olds, ec), end; !ec && it != end; it.increment(ec)) {
    const fs::path::string_type name = it->path().filename().native();
    if (name.size() > start.size() && name.compare(0, start.size(), start) == 0 &&
        std::all_of(name.begin() + start.size(), name.end(), [](auto c) { return c >= '0' && c <= '9'; }))
      return true;
  }
  return bool(ec);
}

}  // namespace svr2011
