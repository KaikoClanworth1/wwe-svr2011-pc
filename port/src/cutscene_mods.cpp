// WWE SmackDown vs. Raw 2011 - Story Designer cutscenes from mods, and stories whose scene isn't there.
//
// A Story Designer scene is a script EVP? <n> and a track bank EVT? <n> (as an entrance) in pac\evt\RSC0-3.pac, n 4000
// to 4999 (the game's own: 4000-4353); its menu row is in pac\menu\sas.pac SASE/DATA child 0. A story's moment names its
// scene by that number alone (docs/CUTSCENE_PORTING.md).
//
// 1. A scene that isn't there (a removed mod, a story from another PC, Start Without Mods): the game crashed while the
// show loaded, and the editor reads the scene's menu row unchecked (sub_82650418, sub_826509C8). Where the game makes a
// script's or a track bank's file name (sub_82751C60, sub_827744A8: "/EVP<group>/<n>", every group tried) and where it
// looks a row up (sub_82646360), such a number gets a calm stock scene with the moment's people in it and 8 pages. The
// story keeps its number: with the mod back it plays as before. This needs no cutscene mod.
//
// Their rows are in the game's own 17 categories, after its scenes, sorted by name, the source game in front: "[WWE13]
// ASSAULT WITH CHAIR 1" (user, 15 Dec). WWE '13, 2K14 and 2K15 hold the same scenes under the same numbers: one installed
// from two of them is listed once, the first game's; the other keeps its number and files, for the stories that use it.
//
// 2. Mods\Cutscenes\<id>\ (type=cutscene): scenes.txt, a line a scene, tabs between:
//    scene <key> <wanted number> <evp file> <evt file> <category 0-16> <people: 0,1,2> <flags: 24 hex digits or -> <name> <description>
// The number is never the mod's to choose: each PC gives every key one (Mods\Cutscenes\numbers.txt, kept when the mod
// goes), the wanted one when it's free - so converted scenes normally have the same number everywhere - else the next
// free one. Nothing is written into a mod. Two mods with one key share the scene when the files are the same; else the
// second's key is "<key>@<folder>", a scene of its own.
//
// 3. Stories: Saves\.universe\story_scenes.txt keeps the key each moment uses (NoteScenes, from story_mods.cpp when the
// game wrote a story). At the start a key whose number is another one here (numbers.txt lost, only the saves copied) is
// put right in the story, as story_mods.cpp does for superstars.

#include "cutscene_mods.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "mod_folder.h"
#include "move_packs.h"
#include "startup_pump.h"

namespace fs = std::filesystem;
using svrfmt::Bytes;

REX_EXTERN(sub_826A17D0);

namespace {

constexpr int kFirst = 4354, kLast = 4999;     // (the numbers the game's own scenes leave)
constexpr uint32_t kStrings = 0xD000;          // our string ids: name, description per number (no table of the game has them)
constexpr uint32_t kMenu = 0x82EC4C88;         // -> Story Designer's menu data; +40 the story being edited (none while one plays)
constexpr uint32_t kPlayer = 0x82EC4C84;       // -> the story being played: +3048 its moments, +3052 how many (sub_82629C20)
constexpr uint32_t kStoryMoments = 21220, kMoment = 4056, kMoments = 500;
constexpr uint32_t kFileMoments = 0x4E98;      // (the same moments in Saves\<NN>ScriptShow.sas, from the scene's number)
constexpr size_t kMaxTracks = 3200000;         // (the game's largest story scene: 3.4 MB; Story Designer's: 2.9 MB)
constexpr int kCategories = 17, kBranching = 1, kEncounter = 5, kShowIntro = 15;

rex::memory::Memory* g_memory = nullptr;

struct Number {
  std::string key, people, name;
};
struct Scene {
  int number = 0, category = 0, wanted = 0;
  std::string key, evp, evt, people, name, text, mod;  // (mod: its name=)
  uint8_t flags[12] = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1};  // (a row's first 12 bytes; +10 the places: 1 the ring)
  fs::path dir;
};
struct Note {
  uint32_t moment = 0;
  std::string key;
  int number = 0;
};

std::mutex g_mutex;
std::map<int, Number> g_numbers;       // (numbers.txt)
std::map<std::string, int> g_by_key;
bool g_numbers_changed = false;
fs::path g_numbers_file, g_notes_file;
std::map<int, Scene> g_scenes;         // the installed scenes, by number
std::map<std::string, std::vector<Note>> g_notes;
std::map<uint32_t, uint32_t> g_tables;  // menu object -> our copy of its table
std::map<uint32_t, uint32_t> g_text;    // string id -> guest text

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint16_t Be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t Le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | p[2] << 16 | p[1] << 8 | p[0]; }

std::vector<std::string> Split(const std::string& l, char by) {
  std::vector<std::string> out(1);
  for (char c : l)
    if (c == by) out.emplace_back();
    else out.back() += c;
  return out;
}
std::vector<std::string> Lines(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  std::vector<std::string> out;
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (out.empty() && l.rfind("\xEF\xBB\xBF", 0) == 0) l.erase(0, 3);
    if (!l.empty() && l[0] != '#') out.push_back(l);
  }
  return out;
}
bool WriteText(const fs::path& to, const std::string& text) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  const fs::path part = fs::path(to).concat(".tmp");
  {
    std::ofstream o(part, std::ios::binary | std::ios::trunc);
    o << text;
    o.close();
    if (!o) return false;
  }
  fs::rename(part, to, ec);
  return !ec;
}
uint32_t Fnv(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) h = (h ^ c) * 16777619u;
  return h;
}

// ---- the numbers (g_mutex held)
void SaveNumbers() {
  if (!g_numbers_changed || g_numbers_file.empty()) return;
  std::string t = "# The number each cutscene has on this PC: number, scene, people, name. Kept when its mod is removed, so a\n"
                  "# story finds the scene again once the mod is back. Made by the game.\n";
  for (const auto& [n, x] : g_numbers) t += std::to_string(n) + "\t" + x.key + "\t" + x.people + "\t" + x.name + "\n";
  if (WriteText(g_numbers_file, t)) g_numbers_changed = false;
  else REXLOG_WARN("[svr2011] cutscenes: {} could not be written", g_numbers_file.string());
}
void Put(int n, const std::string& key, const std::string& people, const std::string& name) {
  g_numbers[n] = {key, people, name};
  g_by_key[key] = n;
  g_numbers_changed = true;
}
// The number of a key: its own, else the wanted one when free, else the first free one from a place of the key's own
// (the same on every PC when nothing is in the way). With none left, that of a scene no mod here has and no story names.
int NumberOf(const std::string& key, int wanted, const std::set<std::string>& installed) {
  if (auto it = g_by_key.find(key); it != g_by_key.end()) return it->second;
  const auto free = [](int n) { return n >= kFirst && n <= kLast && !g_numbers.count(n); };
  int n = free(wanted) ? wanted : 0;
  const int count = kLast - kFirst + 1, from = int(Fnv(key) % uint32_t(count));
  for (int i = 0; i < count && !n; ++i)
    if (free(kFirst + (from + i) % count)) n = kFirst + (from + i) % count;
  if (!n) {
    std::set<std::string> named;
    for (const auto& [story, notes] : g_notes)
      for (const Note& x : notes) named.insert(x.key);
    for (const auto& [m, x] : g_numbers)
      if (!installed.count(x.key) && !named.count(x.key)) {
        REXLOG_INFO("[svr2011] cutscenes: no number left - {} (not installed) gives {} up", x.key, m);
        n = m;
        g_by_key.erase(x.key);
        break;
      }
  }
  if (n) Put(n, key, "", "");
  return n;
}

// ---- the mods
bool ReadScenes(const fs::path& dir, std::vector<Scene>& out) {
  bool ours = false;
  std::string mod = dir.filename().string();
  for (const std::string& l : Lines(dir / "manifest.txt")) {
    ours |= l == "type=cutscene";
    if (l.rfind("name=", 0) == 0 && l.size() > 5) mod = l.substr(5);
  }
  if (!ours) return false;
  for (const std::string& l : Lines(dir / "scenes.txt")) {
    const auto c = Split(l, '\t');
    if (c.size() < 10 || c[0] != "scene") continue;
    Scene s;
    s.dir = dir, s.mod = mod, s.key = c[1], s.wanted = std::atoi(c[2].c_str()), s.evp = c[3], s.evt = c[4];
    s.category = std::atoi(c[5].c_str()), s.people = c[6], s.name = c[8], s.text = c[9];
    if (c[7].size() == 24)
      for (int i = 0; i < 12; ++i) s.flags[i] = uint8_t(std::strtoul(c[7].substr(size_t(i) * 2, 2).c_str(), nullptr, 16));
    if (s.key.empty() || s.name.empty() || s.category < 0 || s.category >= kCategories) continue;
    // (a file of the mod's own folder: never a path out of it)
    const auto inside = [](const std::string& f) {
      return !f.empty() && f.find("..") == std::string::npos && f.find(':') == std::string::npos && f[0] != '/' && f[0] != '\\';
    };
    if (!inside(s.evp) || !inside(s.evt)) continue;
    for (std::string* f : {&s.evp, &s.evt}) std::replace(f->begin(), f->end(), '\\', '/');
    out.push_back(s);
  }
  return true;
}
std::string FileMark(const fs::path& f) {
  std::error_code ec;
  const auto size = fs::file_size(f, ec);
  const auto t = fs::last_write_time(f, ec);
  std::string name = f.string();
#ifdef _WIN32  // (the same folder can come spelled another way: the launcher's start, a double-click)
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(c >= 'A' && c <= 'Z' ? c + 32 : c); });
#endif
  return name + " " + std::to_string(ec ? 0 : size) + " " + std::to_string(ec ? 0 : (long long)(t.time_since_epoch().count()));
}
bool SameFile(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) return false;
  Bytes x, y;
  return svrfmt::ReadFile(a.string(), x) && svrfmt::ReadFile(b.string(), y) && x == y;
}
// A script and a track bank the game can take: '0FOP' with its size, YMKs.
bool Usable(const Scene& s, std::string& why) {
  Bytes p;
  if (!svrfmt::ReadFile((s.dir / fs::u8path(s.evp)).string(), p)) return why = "no " + s.evp, false;
  if (p.size() < 0x80 || std::memcmp(p.data(), "0FOP", 4) || size_t(Be32(&p[4])) + 8 > p.size() + 256) return why = s.evp + " is not a scene script", false;
  std::error_code ec;
  const fs::path t = s.dir / fs::u8path(s.evt);
  const auto size = fs::file_size(t, ec);
  char magic[4] = {};
  std::ifstream in(t, std::ios::binary);
  if (ec || !in.read(magic, 4) || std::memcmp(magic, "YMKs", 4)) return why = s.evt + " is not a track bank", false;
  if (size > kMaxTracks) return why = s.evt + " is too big (" + std::to_string(size / 1024) + " KB)", false;
  return true;
}

// The generated pack: <out>\all\pack.txt and the scenes' files under their numbers (the script's own number follows;
// the tracks linked, or copied). made.txt - what it was made from - goes first and comes last: a start stopped in
// between makes it again.
void MakePack(const fs::path& out) {
  std::error_code ec;
  if (g_scenes.empty()) {
    fs::remove_all(out, ec);
    return;
  }
  const fs::path dir = out / "all";
  std::string made = "cutscenes 1\n";
  for (const auto& [n, s] : g_scenes)
    made += std::to_string(n) + " " + FileMark(s.dir / fs::u8path(s.evp)) + " " + FileMark(s.dir / fs::u8path(s.evt)) + "\n";
  {
    std::ifstream was(dir / "made.txt", std::ios::binary);
    const std::string had((std::istreambuf_iterator<char>(was)), std::istreambuf_iterator<char>());
    if (had == made && fs::exists(dir / "pack.txt", ec)) return;
  }
  fs::remove(dir / "made.txt", ec);
  fs::remove(dir / "pack.txt", ec);
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  std::string pack = "# the Cutscenes mods' scenes (made by the game at its start)\n";
  int count = 0, step = 0;
  svr2011::StartupStep("Preparing cutscenes", int(g_scenes.size()));
  for (auto it = g_scenes.begin(); it != g_scenes.end();) {
    const auto& [n, s] = *it;
    svr2011::StartupItem(++step, s.name);
    svr2011::KeepWindowAlive();
    Bytes p;
    const std::string id = std::to_string(n);
    bool ok = svrfmt::ReadFile((s.dir / fs::u8path(s.evp)).string(), p) && p.size() > 0x40;
    if (ok) {
      p[0x20] = uint8_t(n >> 8), p[0x21] = uint8_t(n);
      ok = svrfmt::WriteFile((dir / (id + ".evp")).string(), p);
    }
    const fs::path from = s.dir / fs::u8path(s.evt), to = dir / (id + ".evt");
    if (ok) {
      fs::create_hard_link(from, to, ec);
      if (ec) ok = fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    }
    if (!ok) {
      REXLOG_WARN("[svr2011] cutscenes: {} ({}) could not be written: left out", s.name, s.dir.filename().string());
      svr2011::StartupFailed(s.name, "the cutscene could not be copied (is the disk full?) - left out");
      it = g_scenes.erase(it);
      continue;
    }
    // (a pac's table holds some 400 scenes more: RSC3's group, then RSC1's)
    const char* where = count < 380 ? "evt\\RSC3.pac EV%cX " : "evt\\RSC1.pac EV%cV ";
    for (const char c : {'P', 'T'}) {
      char head[48];
      std::snprintf(head, sizeof head, where, c);
      pack += std::string("pacentry ") + head + id + " " + id + (c == 'P' ? ".evp" : ".evt") + "\n";
    }
    ++count, ++it;
  }
  if (!WriteText(dir / "pack.txt", pack) || !WriteText(dir / "made.txt", made))
    REXLOG_WARN("[svr2011] cutscenes: the pack could not be written");
}

// ---- a scene that isn't there
struct StandIn {
  int number;
  std::vector<int> people;
};
// The game's own talking scenes with 8 pages, playable in the ring, by the people they have (a script's people: 0-3 the
// cast, 4 an interviewer, 5 a Diva).
const StandIn kStandIns[] = {{4203, {0}},          {4032, {0, 1}},       {4012, {0, 5}},       {4059, {0, 1, 2}},
                             {4019, {0, 1, 4}},    {4013, {0, 1, 5}},    {4044, {0, 1, 2, 3}}, {4061, {0, 1, 2, 4}},
                             {4201, {0, 2, 3, 4}}, {4102, {0, 1, 2, 3, 4}}};

// The moment's people: the story in memory (a moment: its type, then from +8 the scene's number, +5 how many people,
// +16 8 bytes each: u16 id, attire, FF, which of the script's people he plays; sas.pac's sample stories have that one a
// byte earlier, until the game has read them).
std::set<int> MomentPeople(uint8_t* base, int number) {
  std::set<int> out;
  const uint32_t data = Be32(base + kMenu), story = data ? Be32(base + data + 40) : 0, player = Be32(base + kPlayer);
  uint32_t first = story ? story + kStoryMoments : 0, count = story ? kMoments : 0;
  if (const uint32_t moments = player ? Be32(base + player + 3048) : 0) first = moments, count = std::min(Be32(base + player + 3052), kMoments);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* m = base + first + i * kMoment;
    if (m[0] != 1 || Be16(m + 8) != number) continue;
    const int n = std::min<int>(m[8 + 5], 6);
    std::set<int> a, b;
    for (int k = 0; k < n; ++k) a.insert(m[8 + 16 + 8 * k + 4]), b.insert(m[8 + 16 + 8 * k + 3]);
    static int told = 0;
    if (told++ < 6) {
      std::string hex;
      char t[4];
      for (int k = 0; k < 16 + 6 * 8; ++k) std::snprintf(t, sizeof t, "%02X", m[8 + k]), hex += t, hex += k % 8 == 7 ? " " : "";
      REXLOG_INFO("[svr2011] cutscenes: moment {} names scene {}: {}", i, number, hex);
    }
    const auto good = [&](const std::set<int>& s) { return int(s.size()) == n && (s.empty() || *s.rbegin() < 10); };
    const std::set<int>& s = good(a) ? a : b;
    if (good(s)) out.insert(s.begin(), s.end());
    else
      for (int k = 0; k < n; ++k) out.insert(k);
  }
  return out;
}
// The same scene from another of the three games, installed (0 none): one earlier in kGames, or any when `number` itself
// isn't there.
struct Game {
  const char *key, *prefix;
};
constexpr Game kGames[] = {{"wwe13", "[WWE13]"}, {"wwe2k14", "[2K14]"}, {"wwe2k15", "[2K15]"}};
int GameOf(const std::string& key) {
  for (int i = 0; i < 3; ++i)
    if (key.compare(0, std::strlen(kGames[i].key) + 1, std::string(kGames[i].key) + "/") == 0) return i;
  return -1;
}
int Twin(int number) {
  const auto it = g_numbers.find(number);
  const int game = it == g_numbers.end() ? -1 : GameOf(it->second.key);
  if (game < 0) return 0;
  const std::string scene = it->second.key.substr(it->second.key.find('/'));
  const bool here = g_scenes.count(number) != 0;
  for (int i = 0; i < (here ? game : 3); ++i) {
    const auto n = i == game ? g_by_key.end() : g_by_key.find(kGames[i].key + scene);
    if (n != g_by_key.end() && g_scenes.count(n->second) && svr2011::EntranceScriptExists(n->second)) return n->second;
  }
  return 0;
}
std::string Label(const Scene& s) {
  const int game = GameOf(s.key);
  return std::string(game < 0 ? "[MOD]" : kGames[game].prefix) + " " + s.name;
}

int StandInFor(uint8_t* base, int number) {
  {
    std::lock_guard lock(g_mutex);
    if (const int twin = Twin(number)) return twin;
  }
  std::set<int> people = MomentPeople(base, number);
  if (people.empty()) {
    std::lock_guard lock(g_mutex);
    if (auto it = g_numbers.find(number); it != g_numbers.end() && !it->second.people.empty())
      for (const auto& p : Split(it->second.people, ',')) people.insert(std::atoi(p.c_str()));
  }
  if (people.empty()) people = {0, 1};
  // (the most of them, then the fewest others: a seventh place, or a sixth person, has none in the game's own)
  const StandIn* best = nullptr;
  int best_score = -1000;
  for (const StandIn& s : kStandIns) {
    int have = 0;
    for (int p : s.people) have += int(people.count(p));
    const int score = have * 10 - int(s.people.size());
    if (score > best_score) best = &s, best_score = score;
  }
  std::string key;
  bool tell;
  {
    std::lock_guard lock(g_mutex);
    static std::set<int> told;
    tell = told.insert(number).second;
    if (auto it = g_numbers.find(number); it != g_numbers.end()) key = it->second.key + " " + it->second.name;
  }
  if (tell)
    REXLOG_INFO("[svr2011] cutscenes: scene {} ({}) isn't installed: the game's {} plays in its place ({} people); the story "
                "keeps its number", number, key.empty() ? "unknown here" : key, best->number, people.size());
  return best->number;
}

// Is the file name at `path` one the game has (sub_826A17D0(path, 0): its size's place, 0 none)?
bool Exists(PPCContext& ctx, uint8_t* base, uint32_t path) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = path, ctx.r4.u64 = 0;
  sub_826A17D0(ctx, base);
  const bool yes = ctx.r3.u32 != 0;
  ctx = saved;
  return yes;
}

// At most n bytes of a name, never half a character.
std::string Cut(const std::string& s, size_t n) {
  if (s.size() <= n) return s;
  while (n && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
  return s.substr(0, n);
}

uint32_t Text(const std::string& s) {
  const uint32_t at = g_memory ? g_memory->SystemHeapAlloc(uint32_t(s.size() + 1)) : 0;
  if (at) std::memcpy(g_memory->TranslateVirtual<char*>(at), s.c_str(), s.size() + 1);
  return at;
}

}  // namespace

// ---- hooks

// sub_82751C60(number, path, size): a script's file name.
REX_EXTERN(__imp__sub_82751C60);
REX_HOOK_RAW(sub_82751C60) {
  const PPCContext in = ctx;
  __imp__sub_82751C60(ctx, base);
  const int n = int(in.r3.u32);
  if (!svr2011::IsStoryScene(n) || Exists(ctx, base, in.r4.u32)) return;
  ctx = in;
  ctx.r3.u64 = uint32_t(StandInFor(base, n));
  __imp__sub_82751C60(ctx, base);
}

// sub_827744A8(number, path, size, &end): a track bank's, and its group's end mark.
REX_EXTERN(__imp__sub_827744A8);
REX_HOOK_RAW(sub_827744A8) {
  const PPCContext in = ctx;
  __imp__sub_827744A8(ctx, base);
  const int n = int(in.r3.u32);
  if (!svr2011::IsStoryScene(n) || Exists(ctx, base, in.r4.u32)) return;
  ctx = in;
  ctx.r3.u64 = uint32_t(StandInFor(base, n));
  __imp__sub_827744A8(ctx, base);
}

// sub_82646360(menu, number) -> the scene's menu row, 0 none (callers read it unchecked).
REX_EXTERN(__imp__sub_82646360);
REX_HOOK_RAW(sub_82646360) {
  const PPCContext in = ctx;
  __imp__sub_82646360(ctx, base);
  const int n = int(in.r4.u32 & 0xFFFF);
  // (4055-4058: the game's own title scenes by the belt's size, no rows of theirs - left to its own checks)
  if (ctx.r3.u32 || !svr2011::IsStoryScene(n) || (n >= 4055 && n <= 4058)) return;
  ctx = in;
  ctx.r4.u64 = uint32_t(StandInFor(base, n));
  __imp__sub_82646360(ctx, base);
}

// sub_82646660(menu + 64, table, size): the scene list as read from sas.pac (little-endian still): u32 categories, each
// {u16 index, u16 scenes, u32 name, u32 description} and its 24-byte rows {u8 its category's index, 11 flags, u16 number,
// u16 unlock (FFFF none), u32 name, u32 description}. The mods' scenes follow the game's in each.
REX_EXTERN(__imp__sub_82646660);
REX_HOOK_RAW(sub_82646660) {
  const uint32_t from = ctx.r4.u32, size = ctx.r5.u32, object = ctx.r3.u32;
  {
    std::lock_guard lock(g_mutex);
    std::vector<const Scene*> mine;
    for (const auto& [n, s] : g_scenes)
      if (svr2011::EntranceScriptExists(n) && !Twin(n)) mine.push_back(&s);  // (the merge took it)
    struct Category {
      uint8_t text[8];
      Bytes rows;
    };
    std::vector<Category> game;
    bool ok = from && size >= 4 && Le32(base + from) == uint32_t(kCategories);
    for (uint32_t i = 0, at = 4; ok && i < uint32_t(kCategories); ++i) {
      const uint8_t* d = base + from + at;
      if (at + 12 > size) { ok = false; break; }
      const uint32_t rows = uint32_t(d[2] | d[3] << 8) * 24;
      if ((d[0] | d[1] << 8) != int(i) || at + 12 + rows > size) { ok = false; break; }
      Category c;
      std::memcpy(c.text, d + 4, 8);
      c.rows.assign(d + 12, d + 12 + rows);
      game.push_back(std::move(c));
      at += 12 + rows;
    }
    if (!ok && !mine.empty()) REXLOG_WARN("[svr2011] cutscenes: the scene list isn't as expected - the mods' scenes aren't in it");
    if (ok && !mine.empty() && g_memory) {
      std::sort(mine.begin(), mine.end(), [](const Scene* a, const Scene* b) { return a->name != b->name ? a->name < b->name : a->number < b->number; });
      int added[kCategories] = {};
      const auto le = [](uint8_t* p, uint32_t v) { for (int k = 0; k < 4; ++k) p[k] = uint8_t(v >> 8 * k); };
      for (const Scene* s : mine) {
        // (BRANCHING's need the game's answer table, SHOW-INTRO's are the empty arena: no mod's scene can be one)
        const int in = s->category == kBranching || s->category == kShowIntro ? kEncounter : s->category;
        uint8_t r[24] = {};
        std::memcpy(r, s->flags, 12);
        r[12] = uint8_t(s->number), r[13] = uint8_t(s->number >> 8), r[14] = r[15] = 0xFF;
        const uint32_t id = kStrings + uint32_t(s->number - kFirst) * 2;
        le(r + 16, id), le(r + 20, id + 1);
        game[size_t(in)].rows.insert(game[size_t(in)].rows.end(), r, r + 24);
        ++added[in];
      }
      Bytes out(4);
      le(out.data(), uint32_t(kCategories));
      for (size_t i = 0; i < game.size(); ++i) {
        Category& c = game[i];
        const size_t n = c.rows.size() / 24;
        const uint8_t head[4] = {uint8_t(i), 0, uint8_t(n), uint8_t(n >> 8)};
        out.insert(out.end(), head, head + 4);
        out.insert(out.end(), c.text, c.text + 8);
        for (size_t k = 0; k < n; ++k) c.rows[k * 24] = uint8_t(i);
        out.insert(out.end(), c.rows.begin(), c.rows.end());
      }
      uint32_t& mem = g_tables[object];  // (the same size every time: the scenes are fixed for the run)
      if (!mem) mem = g_memory->SystemHeapAlloc(uint32_t(out.size()), 0x10);
      if (mem) {
        std::memcpy(base + mem, out.data(), out.size());
        ctx.r4.u64 = mem, ctx.r5.u64 = uint32_t(out.size());
        static bool told = false;
        if (!told) {
          std::string per;
          for (int i = 0; i < kCategories; ++i) per += (i ? " " : "") + std::to_string(added[i]);
          REXLOG_INFO("[svr2011] cutscenes: {} scenes added to Story Designer's list (by category: {}); {} more are the same scene "
                      "from another game", mine.size(), per, g_scenes.size() - mine.size());
        }
        told = true;
      }
    }
  }
  __imp__sub_82646660(ctx, base);
}

namespace svr2011 {

void InstallCutscenes(rex::memory::Memory* memory) { g_memory = memory; }

void PrepareCutscenes(const fs::path& game, const fs::path& saves, bool load_scenes) {
  std::lock_guard lock(g_mutex);
  const fs::path mods = game / "Mods" / "Cutscenes";
  g_numbers_file = mods / "numbers.txt";
  g_notes_file = saves.empty() ? fs::path() : saves / ".universe" / "story_scenes.txt";
  g_numbers.clear(), g_by_key.clear(), g_notes.clear(), g_scenes.clear(), g_numbers_changed = false;
  for (const std::string& l : Lines(g_numbers_file)) {
    const auto c = Split(l, '\t');
    const int n = std::atoi(c[0].c_str());
    if (c.size() < 4 || n < kFirst || n > kLast || c[1].empty() || g_numbers.count(n) || g_by_key.count(c[1])) continue;
    g_numbers[n] = {c[1], c[2], c[3]}, g_by_key[c[1]] = n;
  }
  if (!g_notes_file.empty())
    for (const std::string& l : Lines(g_notes_file)) {
      const auto c = Split(l, '\t');
      if (c.size() < 4) continue;
      g_notes[c[0]].push_back({uint32_t(std::atoi(c[1].c_str())), c[2], std::atoi(c[3].c_str())});
    }
  // (numbers.txt lost with the Mods folder: the stories' notes give their scenes' numbers back)
  for (const auto& [story, notes] : g_notes)
    for (const Note& x : notes)
      if (!g_by_key.count(x.key) && x.number >= kFirst && x.number <= kLast && !g_numbers.count(x.number)) Put(x.number, x.key, "", "");
  if (!load_scenes) return;
  std::error_code ec;
  std::vector<fs::path> dirs;
  for (const auto& e : fs::directory_iterator(mods, ec))
    if (svr2011::IsModOn(e)) dirs.push_back(e.path());
  std::sort(dirs.begin(), dirs.end());
  std::vector<Scene> found;
  for (const auto& d : dirs) {
    std::vector<Scene> s;
    if (!ReadScenes(d, s) || s.empty()) {
      REXLOG_WARN("[svr2011] cutscenes: {}: no scenes in it (scenes.txt)", d.filename().string());
      svr2011::StartupFailed(d.filename().string(), "this cutscene mod has no scenes in it - install it again");
      continue;
    }
    for (Scene& x : s) {
      if (std::string why; !Usable(x, why)) {
        REXLOG_WARN("[svr2011] cutscenes: {}: {} left out - {}", d.filename().string(), x.name, why);
        svr2011::StartupFailed(x.name, "this cutscene's files are missing or damaged - left out; install " + x.mod + " again");
        continue;
      }
      found.push_back(std::move(x));
    }
  }
  std::map<std::string, size_t> first;
  std::vector<Scene> use;
  for (Scene& s : found) {
    auto [it, fresh] = first.insert({s.key, use.size()});
    if (!fresh) {
      const Scene& a = use[it->second];
      if (a.dir == s.dir) continue;  // (the same scene twice in one mod)
      if (SameFile(a.dir / fs::u8path(a.evp), s.dir / fs::u8path(s.evp)) && SameFile(a.dir / fs::u8path(a.evt), s.dir / fs::u8path(s.evt))) {
        REXLOG_INFO("[svr2011] cutscenes: {} is in {} and {}: one copy", s.name, a.dir.filename().string(), s.dir.filename().string());
        continue;
      }
      // (another version of it: a scene of its own, named after its mod)
      const std::string folder = s.dir.filename().string();
      s.key += "@" + folder, s.wanted = 0;
      if (!first.insert({s.key, use.size()}).second) continue;
    }
    use.push_back(std::move(s));
  }
  std::set<std::string> installed;
  for (const Scene& s : use) installed.insert(s.key);
  int left_out = 0;
  for (Scene& s : use) {
    s.number = NumberOf(s.key, s.wanted, installed);
    if (!s.number) {
      ++left_out;
      continue;
    }
    Number& x = g_numbers[s.number];
    if (x.people != s.people || x.name != s.name) x.people = s.people, x.name = s.name, g_numbers_changed = true;
    g_scenes[s.number] = s;
  }
  if (left_out) REXLOG_WARN("[svr2011] cutscenes: {} scene(s) left out: Story Designer has room for {}", left_out, kLast - kFirst + 1);
  if (left_out)
    svr2011::StartupFailed("Cutscenes", std::to_string(left_out) + " left out: Story Designer has room for " + std::to_string(kLast - kFirst + 1) +
                                            " modded cutscenes - switch a cutscene mod off");
  SaveNumbers();
  MakePack(game / "Mods" / "SuperstarOverlay" / "cutscenes");
  if (!g_scenes.empty()) REXLOG_INFO("[svr2011] cutscenes: {} scenes from {} mod(s)", g_scenes.size(), dirs.size());
}

uint32_t CutsceneString(uint32_t id) {
  if (id < kStrings || id > kStrings + uint32_t(kLast - kFirst) * 2 + 1) return 0;
  std::lock_guard lock(g_mutex);
  if (auto it = g_text.find(id); it != g_text.end()) return it->second;
  const auto s = g_scenes.find(kFirst + int(id - kStrings) / 2);
  if (s == g_scenes.end()) return 0;
  const std::string mod = Cut(s->second.mod, 28);
  if (id % 2) return g_text[id] = Text(mod + ":  " + s->second.text);  // (the description: whose scene it is first)
  const std::string label = Label(s->second);
  int same = 0;
  for (const auto& [n, x] : g_scenes) same += !Twin(n) && Label(x) == label;
  return g_text[id] = Text(label + (same > 1 ? " - " + Cut(mod, 18) : ""));
}

// Story Designer shows a scene's picture, /RSCP/<number> of menuHD.pac; a mod's scene has none (a black box). One of
// the game's: a fight for a fighting scene, else the stand-in's with as many people.
uint32_t ScenePictureMissing(const char* name) {
  const char* n = name && *name == '/' ? name + 1 : name;
  if (!n || !g_memory || std::strncmp(n, "RSCP/", 5) || std::strlen(n) != 9) return 0;
  const int number = std::atoi(n + 5);
  if (number < kFirst || number > kLast) return 0;
  std::lock_guard lock(g_mutex);
  static std::map<std::string, uint32_t> names;
  if (const auto it = names.find(name); it != names.end()) return it->second;
  int picture = 4032, people = 2;
  if (const auto it = g_numbers.find(number); it != g_numbers.end() && !it->second.people.empty())
    people = int(Split(it->second.people, ',').size());
  const auto s = g_scenes.find(number);
  if (s != g_scenes.end() && s->second.flags[1]) picture = 4105;
  else
    for (const StandIn& x : kStandIns)
      if (int(x.people.size()) == std::min(people, 5)) { picture = x.number; break; }
  std::string other(name);
  other.replace(other.size() - 4, 4, std::to_string(picture));
  REXLOG_DEBUG("[svr2011] cutscenes: picture {} -> {}", name, other);
  return names[name] = Text(other);
}

std::string CutsceneKeyOf(int number) {
  std::lock_guard lock(g_mutex);
  const auto it = g_numbers.find(number);
  return it == g_numbers.end() ? std::string() : it->second.key;
}

int CutsceneNumberOf(const std::string& key) {
  std::lock_guard lock(g_mutex);
  std::set<std::string> installed;
  for (const auto& [n, s] : g_scenes) installed.insert(s.key);
  const int n = NumberOf(key, 0, installed);
  SaveNumbers();
  return n;
}

// (declared in exhib_story.h: cutscene_mods.h is taken in by many files)
int CutsceneInstalled(const std::string& key);
int CutsceneInstalled(const std::string& key) {
  std::lock_guard lock(g_mutex);
  for (const auto& [n, s] : g_scenes)
    if (s.key == key) return n;
  return 0;
}

std::vector<std::string> StoryModScenes(const uint8_t* story, size_t size) {
  std::vector<std::string> out;
  std::lock_guard lock(g_mutex);
  std::set<int> seen;
  for (uint32_t i = 0; i < kMoments; ++i) {
    const size_t p = kFileMoments + size_t(i) * kMoment;
    if (p + kMoment > size) break;
    const int n = Be16(story + p);
    if (Be16(story + p - 6) == 0xFFFF || story[p - 8] != 1 || n < kFirst || n > kLast || !seen.insert(n).second) continue;
    const auto it = g_numbers.find(n);
    out.push_back("cutscene " + (it == g_numbers.end() || it->second.name.empty() ? std::to_string(n) : it->second.name));
  }
  return out;
}

int PutScenesRight(const std::string& story, Bytes& d, int64_t* delta) {
  std::vector<Note> notes;
  {
    std::lock_guard lock(g_mutex);
    if (const auto it = g_notes.find(story); it != g_notes.end()) notes = it->second;
  }
  int changed = 0;
  for (Note& x : notes) {
    const size_t p = kFileMoments + size_t(x.moment) * kMoment;
    if (x.moment >= kMoments || p + kMoment > d.size() || d[p - 8] != 1 || Be16(&d[p]) != x.number) continue;
    const int want = CutsceneNumberOf(x.key);
    if (!want || want == x.number) continue;
    const int by = (want >> 8) + (want & 0xFF) - (x.number >> 8) - (x.number & 0xFF);
    d[p] = uint8_t(want >> 8), d[p + 1] = uint8_t(want);
    const uint32_t sum = Be32(&d[p - 4]) + uint32_t(by);
    for (int k = 0; k < 4; ++k) d[p - 4 + size_t(k)] = uint8_t(sum >> (24 - 8 * k));
    *delta += by;
    REXLOG_INFO("[svr2011] cutscenes: {} moment {}: {} is {} here, not {}", story, x.moment, x.key, want, x.number);
    x.number = want;
    ++changed;
  }
  if (changed) {
    std::lock_guard lock(g_mutex);
    g_notes[story] = notes;
  }
  return changed;
}

bool NoteScenes(const std::string& story, const Bytes& d) {
  std::lock_guard lock(g_mutex);
  const std::vector<Note> before = g_notes.count(story) ? g_notes[story] : std::vector<Note>{};
  std::vector<Note> now;
  for (uint32_t i = 0; i < kMoments; ++i) {
    const size_t p = kFileMoments + size_t(i) * kMoment;
    if (p + kMoment > d.size()) break;
    if (Be16(&d[p - 6]) == 0xFFFF || d[p - 8] != 1) continue;
    const int n = Be16(&d[p]);
    if (n < kFirst || n > kLast) continue;
    if (const auto it = g_numbers.find(n); it != g_numbers.end()) now.push_back({i, it->second.key, n});
    else
      for (const Note& x : before)
        if (x.moment == i && x.number == n) now.push_back(x);
  }
  const bool same = now.size() == before.size() && std::equal(now.begin(), now.end(), before.begin(), [](const Note& a, const Note& b) {
                      return a.moment == b.moment && a.key == b.key && a.number == b.number;
                    });
  if (same) return false;
  REXLOG_INFO("[svr2011] cutscenes: {} - {} moment(s) use a mod's scene", story, now.size());
  if (now.empty()) g_notes.erase(story);
  else g_notes[story] = std::move(now);
  return true;
}

void SaveSceneNotes() {
  std::lock_guard lock(g_mutex);
  if (g_notes_file.empty()) return;
  std::string t;
  for (const auto& [story, notes] : g_notes)
    for (const Note& x : notes) t += story + "\t" + std::to_string(x.moment) + "\t" + x.key + "\t" + std::to_string(x.number) + "\n";
  if (!WriteText(g_notes_file, t)) REXLOG_WARN("[svr2011] cutscenes: {} could not be written", g_notes_file.string());
}

}  // namespace svr2011
