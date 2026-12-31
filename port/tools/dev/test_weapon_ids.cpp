// Test of src/weapon_ids.h and src/mod_folder.h without the game: which folders are mods, which number a weapon mod gets.
//   clang++ -std=c++20 -I src -I modmaker tools/dev/test_weapon_ids.cpp -o <somewhere>/ids.exe     (or clang-repl: #include it, then
//   weapon_ids_test("<an empty folder>"))
#include "mod_folder.h"
#include "weapon_ids.h"
#include "svrfmt/weapon.h"

#include <cstdio>
#include <fstream>

inline int weapon_ids_test(const std::string& work) {
  using namespace svr2011;
  namespace fs = std::filesystem;
  int bad = 0;
  auto check = [&](bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what), bad += !ok; };
  const fs::path mods = fs::path(work) / "Mods", weapons = mods / "Weapons";
  auto name = [](int i) { char b[16]; std::snprintf(b, sizeof b, "w%03d", i); return std::string(b); };
  auto there = [&](const std::string& f) { return WeaponFolderThere(mods, f); };
  auto on = [&](const std::string& f) {  // (either folder's, as weapon_mods.cpp's list)
    return (fs::exists(weapons / f) && !fs::exists(weapons / f / "disabled")) || fs::exists(mods / "Backstage" / "_hctp_weapons" / f);
  };
  constexpr int kFirst = svrfmt::kWeaponFirstId, kLast = svrfmt::kWeaponLastId, kMost = svrfmt::kWeaponModsMost;
  std::map<std::string, int> ids;
  std::vector<std::pair<std::string, int>> back;
  bool changed = false;
  auto id_for = [&](const std::string& f, const std::set<int>& keep = {}) {
    back.clear(), changed = false;
    return WeaponIdFor(ids, f, kFirst, kLast, there, on, keep, back, changed);
  };
  auto give = [&](const std::string& f, const std::set<int>& keep = {}) {
    fs::create_directories(weapons / f);
    return id_for(f, keep);
  };
  check(kLast <= 201 && kMost == 42, "the last id is inside the game's settings index (0-201): 42 mods");
  bool order = true;
  for (int i = 0; i < kMost; ++i) order = order && give(name(i)) == kFirst + i && back.empty();
  check(order, "42 mods get 160-201 in order, nothing taken back");
  check(give(name(5)) == 165 && !changed, "a known mod keeps its id, the file isn't written");
  auto was = ids;
  check(give("new1") == 0 && ids == was && !changed, "42 on + 1: no id, nobody loses one");
  std::ofstream(weapons / name(3) / "disabled") << "off";
  check(give("new1", {163}) == 0 && ids == was, "one is off, but its number is kept (extreme_weapons by number): no id");

  for (int i : {10, 15, 20, 25, 30, 35}) fs::remove_all(weapons / name(i));
  fs::create_directories(mods / (".new-Weapons-" + name(10)));
  fs::create_directories(mods / ".old" / ("Weapons-" + name(15) + "-0"));
  fs::create_directories(weapons / ("." + name(20) + ".old"));
  check(give("new1", {185}) == 190 && back.size() == 1 && back[0].first == name(30),
        "10, 15, 20 being replaced and 185 kept by number: 190 is taken back, only that one, not the switched-off one's");
  check(!ids.count(name(30)) && ids[name(35)] == 195, "the other removed mod keeps its line");
  check(ids[name(3)] == 163 && ids[name(41)] == 201, "installed ones unchanged, the switched-off one too");
  check(give(name(35)) == 195 && back.empty(), "a removed mod installed again gets its number back");
  check(give("new2", {185}) == 163 && back.size() == 1 && back[0].first == name(3), "none removed: the switched-off one's is taken");
  std::set<int> used;
  for (const auto& [k, v] : ids) used.insert(v);
  check(used.size() == ids.size() && ids.size() == size_t(kMost), "no number twice, 42 lines");

  // The mods of an install from before (ids up to 255), as the game reads them at a start: by folder name.
  auto start = [&](std::vector<std::string>& left) {
    std::map<std::string, int> got;
    std::vector<fs::path> folders;
    for (const auto& e : fs::directory_iterator(weapons))
      if (IsModOn(e)) folders.push_back(e.path());
    std::sort(folders.begin(), folders.end());
    left.clear();
    for (const auto& f : folders) {
      const std::string n = f.filename().string();
      if (const int id = id_for(n)) got[n] = id;
      else left.push_back(n);
    }
    return got;
  };
  auto sound = [&](const std::map<std::string, int>& got) {
    std::set<int> v;
    for (const auto& [k, id] : got)
      if (id < kFirst || id > kLast || !v.insert(id).second) return false;
    return true;
  };
  std::vector<std::string> left;
  fs::remove_all(mods), ids.clear();
  for (int i = 0; i < 43; ++i) fs::create_directories(weapons / name(i)), ids[name(i)] = i == 7 ? 210 : i < 7 ? 160 + i : 159 + i;
  was = ids;
  auto got = start(left);
  check(got.size() == 42 && sound(got) && left == std::vector<std::string>{name(7)}, "43 mods on, one with id 210 from before: 42 in 160-201, that one left out");
  was.erase(name(7));
  check(got == was, "... and the 42 others keep theirs");
  fs::remove_all(weapons / name(20));
  got = start(left);
  check(got.size() == 42 && sound(got) && left.empty() && got[name(7)] == was[name(20)], "one of them removed: the one with 210 gets its number");
  fs::remove_all(mods), ids.clear();
  for (int i = 0; i < 96; ++i) ids[name(i)] = 160 + i;  // (96 different ones over time, four still there)
  for (int i : {2, 50, 60, 95}) fs::create_directories(weapons / name(i));
  got = start(left);
  check(got.size() == 4 && sound(got) && left.empty() && got[name(2)] == 162, "96 lines, 4 installed, three past 201: all four get one, 162 stays");
  const auto again = start(left);
  check(again == got && !changed, "the next start: the same ids, nothing written");

  fs::remove_all(mods);
  ids.clear();
  bool all = true;
  for (int i = 0; i < 300; ++i) {  // (one after the other installed and removed: the report's case)
    const int id = give(name(i));
    all = all && id >= kFirst && id <= kLast;
    fs::remove_all(weapons / name(i));
  }
  check(all && ids.size() == size_t(kMost), "300 different mods one after the other: each gets an id");
  check(!WeaponFolderThere(mods, "w1") && (fs::create_directories(mods / ".old" / "Weapons-w1-b-0"), !WeaponFolderThere(mods, "w1")) &&
            WeaponFolderThere(mods, "w1-b"), "another mod's staging copy (w1-b) isn't w1's");
  bool each = true;
  for (const fs::path& p : {mods / ".new-Weapons-w2", mods / ".old-Weapons-w2", mods / ".old" / "Weapons-w2-3", weapons / ".w2.new", weapons / ".w2.old"}) {
    each = each && !WeaponFolderThere(mods, "w2");
    fs::create_directories(p);
    each = each && WeaponFolderThere(mods, "w2");
    fs::remove_all(p);
  }
  check(each, "each of the five staging names alone counts as there");
  // The HCTP rooms' own weapons: Mods/Backstage/_hctp_weapons, sharing the 42 ids.
  const fs::path hctp = mods / "Backstage" / "_hctp_weapons";
  auto give_hctp = [&](const std::string& f) {
    fs::create_directories(hctp / f);
    back.clear(), changed = false;
    return WeaponIdFor(ids, f, kFirst, kLast, there, there, {}, back, changed);
  };
  fs::remove_all(mods), ids.clear();
  for (int i = 0; i < kMost - 2; ++i) give(name(i));
  check(give_hctp("hctp_tv") == 200 && give_hctp("hctp_box") == 201 && back.empty(), "HCTP: after the 40 mods of the player, 200 and 201");
  was = ids;
  check(give("new1") == 0 && ids == was, "HCTP: its weapon isn't taken for a removed mod: a 43rd gets no id");
  // (then the second call for a mod of the player: the HCTP weapons count as not on)
  auto on_player = [&](const std::string& f) { return fs::exists(weapons / f) && !fs::exists(weapons / f / "disabled"); };
  back.clear(), changed = false;
  check(WeaponIdFor(ids, "new1", kFirst, kLast, there, on_player, {}, back, changed) == 200 && back.size() == 1 && back[0].first == "hctp_tv" &&
            changed && ids["hctp_box"] == 201, "HCTP: the player's 41st takes one of its two weapons' ids");
  check(give_hctp("hctp_tv") == 0 && back.empty() && ids["new1"] == 200, "HCTP: ... and that weapon is left out");
  fs::remove_all(weapons / "new1");
  ids = was;
  std::ofstream(weapons / name(3) / "disabled") << "off";
  check(give_hctp("hctp_can") == 0 && ids == was && !changed, "HCTP: never the id of a mod that is only off: none left");
  check(give_hctp("hctp_tv") == 200 && !changed, "HCTP: the next start: the same id");
  fs::remove_all(weapons / name(5));
  check(give_hctp("hctp_can") == 165 && back.size() == 1 && back[0].first == name(5), "HCTP: a removed mod's id is taken");
  check(give("new1") == 163 && back.size() == 1 && back[0].first == name(3), "HCTP: a mod of the player still takes a switched-off one's");
  fs::remove_all(hctp / "hctp_box");
  check(!there("hctp_box") && give("new2") == 201 && back.size() == 1 && back[0].first == "hctp_box", "HCTP: its weapon removed: the id is free again");
  std::vector<fs::path> both = {weapons / "a", weapons / "hctp_tv", hctp / "hctp_box", hctp / "hctp_tv"};
  check(DropSameNames(both, 2) == std::vector<std::string>{"hctp_tv"} && both == std::vector<fs::path>({weapons / "a", weapons / "hctp_tv", hctp / "hctp_box"}),
        "HCTP: the same folder name in both: the player's stays, HCTP's is left out");
  check(DropSameNames(both, 3).empty() && both.size() == 3, "HCTP: nothing after the player's: nothing left out");
  fs::remove_all(mods);
  ids = {{"low", 12}, {"a", 160}, {"b", 160}};
  fs::create_directories(weapons / "b");
  check(give("low") == 161 && give("a") == 160 && give("b") == 160, "a number out of range is replaced; same number twice (by hand): left");
  check(WeaponIdsByNumber("88:1,mod:paddle:2,161:0,170:3,171") == std::set<int>({88, 170, 171}), "extreme_weapons: numbers picked, not folders or 0 times");
  check(WeaponIdsByNumber("").empty(), "extreme_weapons empty");
  fs::remove_all(mods);
  for (const char* f : {"on", "off", ".x.old", ".x.new", ".removed", "a.b"}) fs::create_directories(weapons / f);
  std::ofstream(weapons / "off" / "disabled") << "off";
  std::ofstream(weapons / "ids.txt") << "file";
  std::set<std::string> mod, enabled;
  for (const auto& e : fs::directory_iterator(weapons)) {
    if (IsModFolder(e)) mod.insert(e.path().filename().string());
    if (IsModOn(e)) enabled.insert(e.path().filename().string());
  }
  check(mod == std::set<std::string>({"a.b", "off", "on"}), "mod folders: no dot names, no files");
  check(enabled == std::set<std::string>({"a.b", "on"}), "mods that are on: not the switched-off one");
  fs::remove_all(mods);
  // (backstage_rows.h: a mod that is one row, one with rows=, one switched off, one of the .new copies)
  const fs::path bs = mods / "Backstage";
  auto put = [](const fs::path& f, const char* text) { fs::create_directories(f.parent_path()), std::ofstream(f, std::ios::binary) << text; };
  check(BackstageRowDirs(mods).empty() && BackstageWeaponDirs(mods).empty(), "backstage: no folder at all: no rows, no weapons");
  put(bs / "one" / "arena.pac", "x"), put(bs / "one" / "manifest.txt", "type=backstage\r\nneeds=2.3.0\r\nrow=One\r\nhctp=30\r\n");
  put(bs / "two" / "manifest.txt", "type=backstage\r\nrows=zz, aa,gone,../one,zz,bad\\up\r\n");
  for (const char* r : {"aa", "zz", "unnamed"}) put(bs / "two" / "rows" / r / "arena.pac", "x"), put(bs / "two" / "rows" / r / "manifest.txt", "type=backstage\r\nrow=R\r\nhctp=31\r\nneeds=2.10\r\n");
  put(bs / "old" / "arena.pac", "x"), put(bs / "old" / "manifest.txt", "type=backstage\r\nrow=Old\r\n"), put(bs / "old" / "weapons" / "bat" / "weapon.pac", "x");
  put(bs / "old0" / "arena.pac", "x"), put(bs / "old0" / "manifest.txt", "row=Old\r\nhctp=0\r\n");
  put(bs / "two" / "arena.pac", "x"), put(bs / "off" / "arena.pac", "x"), put(bs / "off" / "disabled", "");
  put(bs / ".one.new" / "arena.pac", "x"), put(bs / "_hctp_weapons" / "can" / "weapon.pac", "x");
  put(bs / "one" / "weapons" / "lid" / "weapon.pac", "x"), put(bs / "two" / "weapons" / "bell" / "weapon.pac", "x");
  put(bs / "off" / "weapons" / "tyre" / "weapon.pac", "x");
  check(BackstageRowDirs(mods) == std::vector<fs::path>({bs / "one", bs / "two" / "rows" / "zz", bs / "two" / "rows" / "aa"}),
        "backstage rows: a one-row mod as ever, then rows= in its own order; not named, missing, off, a path, without hctp=: left out");
  // (one row's manifest, each case)
  auto awake = [&](const char* text) { return put(bs / "case" / "manifest.txt", text), BackstageRowAwake(bs / "case"); };
  check(awake("type=backstage\nrow=A\nhctp=30\nneeds=2.3.0") && awake("needs= 3\r\nhctp=30 \r\nrow=A\r\ntype=backstage \r\n") &&
            awake("type=backstage\nrow=A\nhctp=30\nneeds=2.1.6\nneeds=2.10.0"), "awake: 2.3.0, 3, 2.10.0, the last needs= counts");
  check(!awake("type=backstage\nrow=A\nhctp=30") && !awake("type=backstage\nrow=A\nhctp=30\nneeds=2.1.6") &&
            !awake("type=backstage\nrow=A\nhctp=30\nneeds=2.3.0\nneeds=2.2.9") && !awake("type=backstage\nrow=A\nhctp=30\nneeds=") &&
            !awake("type=backstage\nrow=A\nhctp=30\nneeds=new"), "asleep: no needs=, an old one, an old one last, an empty one, a word");
  check(!awake("type=backstage\nrow=A\nneeds=2.3.0") && !awake("type=backstage\nhctp=30\nneeds=2.3.0") && !awake("row=A\nhctp=30\nneeds=2.3.0") &&
            !awake("type=arena\nrow=A\nhctp=30\nneeds=2.3.0") && !BackstageRowAwake(bs / "nothing"), "asleep: no hctp=, no row=, no type or another, no manifest");
  fs::remove_all(bs / "case");
  // (rows that share a world's files, and the package's layout number)
  const fs::path pack = bs / "pack";
  const char* const row = "type=backstage\r\nrow=R\r\nhctp=33\r\nneeds=2.3.0\r\n";
  put(pack / "manifest.txt", "type=backstage\r\nrows=a,b,c,d,e,f\r\n"), put(pack / "rows" / "w" / "arena.pac", "x");
  put(pack / "rows" / "a" / "manifest.txt", (std::string(row) + "world= w \r\n").c_str());
  put(pack / "rows" / "b" / "manifest.txt", (std::string(row) + "world=gone").c_str());
  put(pack / "rows" / "c" / "manifest.txt", (std::string(row) + "world=../w").c_str()), put(pack / "rows" / "c" / "arena.pac", "x");
  put(pack / "rows" / "d" / "manifest.txt", (std::string(row) + "world=").c_str()), put(pack / "rows" / "d" / "arena.pac", "x");
  put(pack / "rows" / "e" / "manifest.txt", row);
  std::vector<std::string> out;
  check(BackstageRowsOf(pack, &out) == std::vector<fs::path>({pack / "rows" / "a", pack / "rows" / "d"}) && BackstageDataDir(pack / "rows" / "a") == pack / "rows" / "w" &&
            BackstageDataDir(pack / "rows" / "d") == pack / "rows" / "d", "world=: spaces off, the folder beside it; an empty line is the row's own");
  for (const auto& what : out) std::printf("      %s\n", what.c_str());
  check(out.size() == 4, "world= that is missing or a path, a row with no arena.pac or no folder: left out, a line for each");
  put(pack / "manifest.txt", "type=backstage\nlayout=1\nrows=a"), out.clear();
  check(BackstageRowsOf(pack, &out).size() == 1 && out.empty(), "layout=1: as without the line");
  put(pack / "manifest.txt", "type=backstage\nrows=a\nlayout=2\r\n");
  check(BackstageRowsOf(pack, &out).empty() && out.size() == 1, "layout=2: the whole mod left out, one line");
  fs::remove_all(pack);
  check(BackstageWeaponDirs(mods) == std::vector<fs::path>({bs / "_hctp_weapons", bs / "one" / "weapons", bs / "two" / "weapons"}),
        "backstage weapons: the shared place, then each mod that is on and has a row");
  check(there("can") && there("lid") && there("bell") && there("tyre") && there("bat") && !there("none"), "a room's weapon keeps its id, its mod switched off too");
  fs::remove_all(mods);
  std::printf("%s: %d failed\n", bad ? "FAIL" : "PASS", bad);
  return bad;
}

int main(int argc, char** argv) { return argc > 1 ? weapon_ids_test(argv[1]) : 2; }
