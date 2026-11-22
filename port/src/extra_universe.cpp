// Extra Universe Mode, steps 1 and 2 (extra_universe.h; the design is docs/EXTRA_UNIVERSE.md, the map
// docs/UNIVERSE.md).
//
// The game's calendar is one day counter; sub_825B7788 (day -> show type) alone decides where it stops, and a
// show's cards are booked into its type's slots for the week when its day arrives (UNIVERSE.md 10.4). So:
//  - the plan answers sub_825B7788 (the pay-per-view Sunday stays the game's);
//  - a custom show answers its base show's type, and around sub_825AFAC8 (the advance to the next show) the base
//    show's cards for that week are taken out before the game books the custom show into the slots, and put back
//    when the calendar leaves the day;
//  - the save writer gets the stock view: the base show's cards and the day of the last stock show.
#include "extra_universe.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>

#include "generated/default/svr2011_init.h"
#include "native/texture_packs.h"
#include "no_mods.h"

REXCVAR_DEFINE_BOOL(extra_universe, false, "Gameplay",
                    "Extra Universe Mode: the week plan in Saves/.universe/extra_plan.txt - stock shows on other days "
                    "and custom shows (off: the stock WWE Universe)");

REX_EXTERN(__imp__sub_825AFAC8);

namespace svr2011 {
thread_local bool t_in_name = false;  // (inside sub_82443410: the hub's show name)
namespace {

namespace fs = std::filesystem;

constexpr uint32_t kSavePtr = 0x82E407B4, kUniverse = 0x364B4, kDay = 23696, kCard = 88;
constexpr uint32_t kWeekCards = 4 * kCard;  // (a show's cards of one week: 4, Superstars uses 3)
constexpr uint32_t kMagic = 0x58554E33;     // "XUN3"
constexpr uint32_t kBlockSize = 0x5CA0;     // (the Universe block)

struct Entry {
  int type = -1;      // -1: the game's own show for the day; 0 none; 1 RAW, 2 SmackDown, 4 Superstars
  std::string show;   // a custom show's name (type = its base show's)
  int arena = -1;     // a custom show's arena (-1: its base show's)
  uint32_t text = 0;  // the name as a game string (guest memory)
  // its pictures: (the stock texture's content hash, the file) - shown in place of that texture on its day
  std::vector<std::pair<uint64_t, fs::path>> textures;
};
struct Show {
  std::string name;
  int base = 0;
  std::array<uint8_t, 4> has{};                       // (per week of the month)
  std::array<uint8_t, 4 * kWeekCards> cards{};
};
struct Stash {  // the base show's cards while a custom show uses their slots
  bool valid = false;
  int type = 0;
  uint32_t week = 0, day = 0;  // (day: the custom show's)
  std::array<uint8_t, kWeekCards> cards{};
};

std::mutex g_mutex;
rex::memory::Memory* g_memory = nullptr;
fs::path g_plan_file, g_side_file, g_side_backup;
std::array<Entry, 7> g_plan;
bool g_plan_ok = false;
std::vector<Show> g_shows;
Stash g_stash;
// (around a save)
// A day the plan gives no show, while the save sits on it (the plan changed, or the option was just turned on):
// it keeps the game's own show until the calendar leaves it.
uint32_t g_hold_day = 0;
uint32_t g_last_day = 0;  // (the day last seen: a smaller one is a new Universe)
// A custom show is booked from another script variant than its base show (the same variant gives nearly the base
// show's card again): the base type's variant byte holds the custom show's for its day.
bool g_variant_on = false;
uint32_t g_variant_at = 0;
uint8_t g_variant_stock = 0, g_variant_custom = 0;
bool g_swapped = false;
uint32_t g_real_day = 0;
std::array<uint8_t, kWeekCards> g_custom_now{};

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

bool On() {
  return g_plan_ok && REXCVAR_GET(extra_universe);
}

uint8_t* Block(uint8_t* base) {
  const uint32_t save = Rd32(base + kSavePtr);
  return save ? base + save + kUniverse : nullptr;
}

// The game's own table (UNIVERSE.md 4.2).
int StockType(uint32_t day) {
  static const int kByDay[7] = {1, 0, 0, 4, 2, 0, 0};
  const uint32_t dow = day % 7;
  if (dow == 6) return (day + 1) % 28 == 0 ? 5 : 0;
  return kByDay[dow];
}

const Entry* PlanEntry(uint32_t day) {
  if (StockType(day) == 5) return nullptr;  // (the pay-per-view keeps its Sunday)
  const Entry& e = g_plan[day % 7];
  return e.type < 0 ? nullptr : &e;
}
int PlanType(uint32_t day) {
  const Entry* e = PlanEntry(day);
  return e ? e->type : StockType(day);
}
const Entry* CustomAt(uint32_t day) {
  const Entry* e = PlanEntry(day);
  return e && !e->show.empty() ? e : nullptr;
}

// A show type's cards of a week in the block (UNIVERSE.md 3.3): RAW and SmackDown 4 a week, Superstars 3.
uint8_t* Slots(uint8_t* p, int type, uint32_t week, uint32_t* size) {
  const uint32_t at = type == 1 ? 16350 : type == 2 ? 14942 : 17758, per = type == 4 ? 3 : 4;
  *size = per * kCard;
  return p + at + week * per * kCard;
}
uint32_t Week(uint32_t day) { return (day / 7) & 3; }

Show& ShowOf(const Entry& e) {
  for (Show& s : g_shows)
    if (s.name == e.show) return s;
  g_shows.push_back({});
  g_shows.back().name = e.show;
  g_shows.back().base = e.type;
  return g_shows.back();
}

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::string Trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
int BaseType(const std::string& name) {
  const std::string n = Lower(Trim(name));
  return n == "raw" ? 1 : n == "smackdown" ? 2 : n == "superstars" ? 4 : n == "none" ? 0 : -1;
}

// Show mods: Mods\\Shows\\<folder>\\manifest.txt with type=show, name=, base=raw | smackdown | superstars, and
// optionally arena=<number>, day=<a weekday, for the launcher's plan page>. Off with a "disabled" file in the
// folder or Start Without Mods. The plan names one by its folder or its name.
struct ShowMod {
  std::string folder, name;
  int base = 0, arena = -1;
  std::vector<std::pair<uint64_t, fs::path>> textures;  // textures\<anything>_<hash16>.png / .dds, as texture packs
};
// The textures' overrides set now (the show of the current day's).
std::vector<uint64_t> g_look;
const Entry* g_look_of = nullptr;

bool HashOfStem(const std::string& stem, uint64_t* hash) {
  if (stem.size() < 16) return false;
  uint64_t h = 0;
  for (size_t i = stem.size() - 16; i < stem.size(); ++i) {
    const char c = char(std::tolower(static_cast<unsigned char>(stem[i])));
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    h = h << 4 | uint64_t(c <= '9' ? c - '0' : c - 'a' + 10);
  }
  *hash = h;
  return stem.size() == 16 || stem[stem.size() - 17] == '_';
}
std::vector<ShowMod> g_show_mods;

void ReadShowMods() {
  g_show_mods.clear();
  if (NoMods()) return;  // (Start Without Mods: no_mods.h)
  fs::path dir = rex::filesystem::GetExecutableFolder() / "Mods" / "Shows";
  if (const char* test = std::getenv("SVR2011_TEST_EXTRA_SHOWS")) dir = test;  // (test aid: another folder of show mods)
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return;
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_directory(ec) && e.path().filename().string()[0] != '.' && !fs::exists(e.path() / "disabled", ec) &&
        fs::exists(e.path() / "manifest.txt", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  std::string names;
  for (const fs::path& f : folders) {
    std::ifstream in(f / "manifest.txt", std::ios::binary);
    ShowMod m;
    m.folder = f.filename().string();
    std::string line, type;
    while (std::getline(in, line)) {
      const size_t eq = line.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = Lower(Trim(line.substr(0, eq))), value = Trim(line.substr(eq + 1));
      if (key == "type") type = Lower(value);
      else if (key == "name") m.name = value.substr(0, 47);
      else if (key == "base") m.base = BaseType(value);
      else if (key == "arena" && !value.empty()) m.arena = std::atoi(value.c_str());
    }
    if (type != "show") continue;
    if (m.name.empty()) m.name = m.folder.substr(0, 47);  // (as the launcher lists it)
    if (m.name.empty() || m.name.find(',') != std::string::npos || m.base <= 0) {
      REXLOG_WARN("[svr2011] extra universe: Mods/Shows/{}: not a show mod (type=show, name=<no comma>, base=raw | "
                  "smackdown | superstars)", m.folder);
      continue;
    }
    for (fs::recursive_directory_iterator it(f / "textures", ec), end; !ec && it != end; it.increment(ec)) {
      if (!it->is_regular_file(ec)) continue;
      const std::string ext = Lower(it->path().extension().string());
      uint64_t h = 0;
      if ((ext == ".png" || ext == ".dds") && HashOfStem(it->path().stem().string(), &h)) m.textures.emplace_back(h, it->path());
    }
    names += fmt::format("{}\"{}\" ({}{})", names.empty() ? "" : ", ", m.name, m.folder,
                         m.textures.empty() ? "" : fmt::format(", {} pictures", m.textures.size()));
    g_show_mods.push_back(std::move(m));
  }
  if (!g_show_mods.empty()) REXLOG_INFO("[svr2011] extra universe: {} show mod(s): {}", g_show_mods.size(), names);
}
const ShowMod* FindShowMod(const std::string& what) {
  const std::string w = Lower(what);
  for (const ShowMod& m : g_show_mods)
    if (Lower(m.folder) == w || Lower(m.name) == w) return &m;
  return nullptr;
}

void ReadPlan() {
  ReadShowMods();
  g_plan = {};
  g_plan_ok = false;
  std::ifstream in(g_plan_file);
  if (!in) {
    REXLOG_INFO("[svr2011] extra universe: on, no plan ({}) - the stock week", g_plan_file.string());
    return;
  }
  static const char* kDays[7] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
  std::string line, text;
  bool bad = false;
  while (std::getline(in, line)) {
    if (line.size() >= 3 && uint8_t(line[0]) == 0xEF && uint8_t(line[1]) == 0xBB && uint8_t(line[2]) == 0xBF) line.erase(0, 3);  // (a UTF-8 mark at the file's start)
    line = Trim(line);
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const std::string day = Lower(Trim(line.substr(0, eq))).substr(0, 3), what = Trim(line.substr(eq + 1));
    int d = -1;
    for (int i = 0; i < 7; ++i)
      if (day == kDays[i]) d = i;
    if (d < 0) continue;
    Entry e;
    std::vector<std::string> parts;
    for (size_t at = 0;;) {
      const size_t c = what.find(',', at);
      parts.push_back(Trim(what.substr(at, c == std::string::npos ? c : c - at)));
      if (c == std::string::npos) break;
      at = c + 1;
    }
    if (parts.size() == 1 && BaseType(parts[0]) >= 0) {
      e.type = BaseType(parts[0]);
    } else if (parts.size() == 1) {
      if (const ShowMod* m = FindShowMod(parts[0])) {
        e.show = m->name, e.type = m->base, e.arena = m->arena, e.textures = m->textures;
      } else {  // (not installed, switched off, Start Without Mods: the day is free)
        e.type = 0;
        REXLOG_INFO("[svr2011] extra universe: plan - no show mod \"{}\" (Mods/Shows), {} is free", parts[0], kDays[d]);
      }
    } else {
      e.show = parts[0].substr(0, 47);
      e.type = BaseType(parts[1]);
      if (parts.size() > 2 && !parts[2].empty()) e.arena = std::atoi(parts[2].c_str());
      bad |= e.type <= 0 || e.show.empty() || parts.size() > 3;
    }
    g_plan[d] = e;
  }
  // each stock show at most once a week: a second one would be booked over the first (UNIVERSE.md 10.4)
  for (int type : {1, 2, 4}) {
    int n = 0;
    for (uint32_t d = 0; d < 7; ++d) {
      const Entry& e = g_plan[d];
      const int t = e.type < 0 ? StockType(d) : e.show.empty() ? e.type : 0;
      n += t == type;
    }
    bad |= n > 1;
  }
  if (bad) {
    g_plan = {};
    REXLOG_WARN("[svr2011] extra universe: the plan is not valid (a base that is not raw / smackdown / superstars, "
                "or a stock show twice a week) - the stock week");
    return;
  }
  g_plan_ok = true;
  g_look_of = nullptr;
  for (const Entry& e : g_plan)  // (a show with pictures: textures get their content hash from the start)
    if (!e.textures.empty()) {
      native::texture_packs::KeepHashes();
      break;
    }
  for (Entry& e : g_plan)  // (the names as game strings)
    if (!e.show.empty() && g_memory) {
      e.text = g_memory->SystemHeapAlloc(uint32_t(e.show.size() + 1));
      if (e.text) std::memcpy(g_memory->TranslateVirtual<char*>(e.text), e.show.c_str(), e.show.size() + 1);
    }
  for (int d = 0; d < 7; ++d) {
    const Entry& e = g_plan[d];
    const int t = e.type < 0 ? StockType(uint32_t(d)) : e.type;
    text += fmt::format("{}{}={}{}", d ? " " : "", kDays[d], e.show.empty() ? "" : e.show + "/", t);
  }
  REXLOG_INFO("[svr2011] extra universe: plan {} (show types: 1 RAW, 2 SmackDown, 4 Superstars)", text);
}

uint32_t VariantAt(int type) { return type == 1 ? 12 : type == 2 ? 13 : 14; }  // (UNIVERSE.md 3: P + 12 / 13 / 14)
void PutVariant(uint8_t* p, const Entry& e, uint32_t day) {
  g_variant_at = VariantAt(e.type);
  g_variant_stock = p[g_variant_at];
  g_variant_custom = uint8_t((g_variant_stock + 1 + day % 7) % 11);  // (11 variants a set; never the stock one)
  p[g_variant_at] = g_variant_custom;
  g_variant_on = true;
}
void TakeVariant(uint8_t* p) {
  if (!g_variant_on) return;
  if (p[g_variant_at] == g_variant_custom) p[g_variant_at] = g_variant_stock;
  g_variant_on = false;
}
// The day went back: a new Universe. The custom shows' cards are the old one's.
void CheckNewUniverse(uint32_t day) {
  if (day < g_last_day) {
    for (Show& s : g_shows) s.has = {}, s.cards = {};
    g_stash = {};
    g_variant_on = false;
    REXLOG_INFO("[svr2011] extra universe: day {} after day {} - a new Universe, the custom shows' cards cleared", day,
                g_last_day);
  }
  g_last_day = day;
}

// The Universe block as the save file gets it: ties the side file to the save it was written with. The game builds
// the save before its "overwrite?" question - a NO leaves the old save file with a newer side file, which this
// tells apart (the side file before it is kept as extra.bak).
uint32_t BlockHash(const uint8_t* p) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < kBlockSize; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}

// ---- the side file: the custom shows' cards (with each game save)
void WriteSide(uint32_t real_day, uint32_t file_day, const std::string& on_show, uint32_t hash) {
  std::vector<uint8_t> out(20 + 48);
  Wr32(&out[16], hash);
  std::memcpy(&out[20], on_show.data(), std::min<size_t>(on_show.size(), 47));
  Wr32(&out[0], kMagic), Wr32(&out[4], real_day), Wr32(&out[8], file_day), Wr32(&out[12], uint32_t(g_shows.size()));
  for (const Show& s : g_shows) {
    std::array<uint8_t, 56> head{};
    std::memcpy(head.data(), s.name.data(), std::min<size_t>(s.name.size(), 47));
    head[48] = uint8_t(s.base);
    std::memcpy(&head[49], s.has.data(), 4);
    out.insert(out.end(), head.begin(), head.end());
    out.insert(out.end(), s.cards.begin(), s.cards.end());
  }
  std::error_code ec;
  fs::create_directories(g_side_file.parent_path(), ec);
  const fs::path part = fs::path(g_side_file).concat(".part");
  if (FILE* f = std::fopen(part.string().c_str(), "wb")) {
    const bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    if (!ok) return;
    if (fs::exists(g_side_file, ec)) fs::rename(g_side_file, g_side_backup, ec);
    fs::rename(part, g_side_file, ec);
  }
}
bool ReadSide(const fs::path& file, uint32_t* real_day, uint32_t* file_day, std::string* on_show, uint32_t* hash) {
  g_shows.clear();
  std::ifstream in(file, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (d.size() < 68 || Rd32(&d[0]) != kMagic) return false;
  *hash = Rd32(&d[16]);
  on_show->assign(reinterpret_cast<const char*>(&d[20]), strnlen(reinterpret_cast<const char*>(&d[20]), 47));
  *real_day = Rd32(&d[4]), *file_day = Rd32(&d[8]);
  const uint32_t n = Rd32(&d[12]);
  const size_t each = 56 + 4 * kWeekCards;
  if (d.size() < 68 + n * each) return false;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* p = &d[68 + i * each];
    Show s;
    s.name.assign(reinterpret_cast<const char*>(p), strnlen(reinterpret_cast<const char*>(p), 47));
    s.base = p[48];
    std::memcpy(s.has.data(), p + 49, 4);
    std::memcpy(s.cards.data(), p + 56, s.cards.size());
    g_shows.push_back(std::move(s));
  }
  return true;
}

}  // namespace

void InstallExtraUniverse(rex::memory::Memory* memory, const fs::path& saves) {
  g_memory = memory;
  g_plan_file = saves / ".universe" / "extra_plan.txt";
  g_side_file = saves / ".universe" / "extra.bin";
  g_side_backup = saves / ".universe" / "extra.bak";
  if (!REXCVAR_GET(extra_universe)) return;
  std::lock_guard lock(g_mutex);
  ReadPlan();
}

int ExtraUniverseShowType(uint32_t day, int stock) {
  if (!On() || stock == 5) return -1;
  if (day == g_hold_day && g_hold_day) return -1;
  return PlanType(day);
}

void ExtraUniverseLoaded(uint8_t* base) {
  if (!On()) return;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p) return;
  const uint32_t day = Rd32(p + kDay);
  // (this hook also runs without a new image, e.g. from the Save Data Manager: still on our custom show's day)
  if (g_stash.valid && g_stash.day == day && CustomAt(day)) return;
  g_stash = {};
  g_swapped = false;
  g_hold_day = 0;
  if (PlanType(day) == 0 && StockType(day) != 0) {
    g_hold_day = day;
    REXLOG_INFO("[svr2011] extra universe: the save is on day {}, a day the plan leaves free - its show stays until the next advance", day);
  }
  g_last_day = day;
  g_variant_on = false;
  uint32_t real_day = 0, file_day = 0, hash = 0;
  std::string on_show;
  const uint32_t have = BlockHash(p);
  bool found = false;
  for (const fs::path& f : {g_side_file, g_side_backup}) {
    if (ReadSide(f, &real_day, &file_day, &on_show, &hash) && file_day == day && hash == have) {
      found = true;
      if (f == g_side_backup) REXLOG_INFO("[svr2011] extra universe: the shows' file is not this save's - its backup is");
      break;
    }
  }
  if (!found) {  // (another save, or a save the game built and the player did not overwrite with)
    if (!g_shows.empty() || fs::exists(g_side_file))
      REXLOG_INFO("[svr2011] extra universe: the shows' file is not this save's (day {}) - its cards are left out", day);
    g_shows.clear();
    return;
  }
  const Entry* e = real_day != file_day ? CustomAt(real_day) : nullptr;
  if (real_day != file_day && (!e || e->show != on_show)) {
    // (the plan changed while the save sat on a custom show: it carries on from the last stock show)
    REXLOG_INFO("[svr2011] extra universe: the save was on \"{}\" (day {}), not in the plan there now - on day {}", on_show,
                real_day, file_day);
    return;
  }
  if (!e) return;
  // the save has the stock view (ExtraUniverseForSave): back onto the custom show's day
  Show& s = ShowOf(*e);
  const uint32_t week = Week(real_day);
  uint32_t size = 0;
  uint8_t* slots = Slots(p, e->type, week, &size);
  g_stash.valid = true, g_stash.type = e->type, g_stash.week = week, g_stash.day = real_day;
  std::memcpy(g_stash.cards.data(), slots, size);
  if (s.has[week]) std::memcpy(slots, &s.cards[week * kWeekCards], size);
  Wr32(p + kDay, real_day);
  g_last_day = real_day;
  PutVariant(p, *e, real_day);
  REXLOG_INFO("[svr2011] extra universe: save loaded on \"{}\" (day {}, kept in the save as day {})", e->show, real_day,
              file_day);
}

void ExtraUniverseForSave(uint8_t* base, bool before) {
  if (!On()) return;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p) return;
  if (!before) {
    if (!g_swapped) return;
    g_swapped = false;
    uint32_t size = 0;
    uint8_t* slots = Slots(p, g_stash.type, g_stash.week, &size);
    std::memcpy(slots, g_custom_now.data(), size);
    Wr32(p + kDay, g_real_day);
    if (g_variant_on) p[g_variant_at] = g_variant_custom;
    return;
  }
  const uint32_t day = Rd32(p + kDay);
  CheckNewUniverse(day);
  const Entry* e = CustomAt(day);
  if (!e || !g_stash.valid || g_stash.day != day) {
    WriteSide(day, day, "", BlockHash(p));
    return;
  }
  // the file gets the stock view: the base show's cards, and the day of the last stock show (a day the stock
  // game has a show on - with the option off it carries on from there)
  uint32_t size = 0;
  uint8_t* slots = Slots(p, g_stash.type, g_stash.week, &size);
  std::memcpy(g_custom_now.data(), slots, size);
  Show& s = ShowOf(*e);
  std::memcpy(&s.cards[g_stash.week * kWeekCards], slots, size);
  s.has[g_stash.week] = 1;
  std::memcpy(slots, g_stash.cards.data(), size);
  uint32_t file_day = day;
  while (file_day > 84 && StockType(file_day) == 0) --file_day;
  Wr32(p + kDay, file_day);
  g_real_day = day;
  g_swapped = true;
  if (g_variant_on) p[g_variant_at] = g_variant_stock;
  WriteSide(day, file_day, e->show, BlockHash(p));
}

uint32_t ExtraUniverseString(uint8_t* base, uint32_t id) {
  if (!t_in_name || id < 27100 || id > 27102 || !On()) return 0;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
  return e && id == (e->type == 1 ? 27100u : e->type == 2 ? 27101u : 27102u) ? e->text : 0;
}

// Test aid SVR2011_TEST_EXTRA_VIEW=<folder>: 25 s after the calendar arrives on a custom show's day, once a day, the
// save image as the save writer would get it (view_<day>.bin; the side file is written too) - a save file made
// from it (the kit's img2save.py) is what a game save on that day leaves.
void ExtraUniverseTestTick(uint8_t* base) {
  // The current day's show's pictures: set as texture overrides while the calendar is on its day, cleared after.
  if (On()) {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
    if (e && e->textures.empty()) e = nullptr;
    if (e != g_look_of) {
      for (uint64_t h : g_look) native::texture_packs::ClearOverride(h);
      g_look.clear();
      if (e)
        for (const auto& t : e->textures) {
          native::texture_packs::SetOverride(t.first, t.second);
          g_look.push_back(t.first);
        }
      g_look_of = e;
      REXLOG_INFO("[svr2011] extra universe: pictures - {}", e ? fmt::format("\"{}\", {}", e->show, g_look.size()) : "the game's own");
    }
  }
  // Test aid SVR2011_TEST_EXTRA_NEW=<day>: once, when the calendar is on that day, the day counter goes back to 84
  // as a new Universe leaves it - the next advance or save sees it (CheckNewUniverse).
  static const char* new_at = std::getenv("SVR2011_TEST_EXTRA_NEW");
  static bool new_done = false;
  if (new_at && !new_done && On()) {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    if (p && Rd32(p + kDay) == uint32_t(std::atoi(new_at))) {
      new_done = true;
      if (g_variant_on) p[g_variant_at] = g_variant_stock;
      Wr32(p + kDay, 84);
      REXLOG_INFO("[svr2011] extra universe: test - day {} set back to 84", new_at);
    }
  }
  static const char* dir = std::getenv("SVR2011_TEST_EXTRA_VIEW");
  if (!dir || !On()) return;
  static uint32_t seen_day = 0, done_day = 0;
  static auto since = std::chrono::steady_clock::now();
  uint32_t day = 0;
  {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    if (!p) return;
    day = Rd32(p + kDay);
    if (!CustomAt(day) || !g_stash.valid || g_stash.day != day) return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (day != seen_day) seen_day = day, since = now;
  if (day == done_day || now - since < std::chrono::seconds(25)) return;
  done_day = day;
  ExtraUniverseForSave(base, true);
  const std::string file = fmt::format("{}/view_{}.bin", dir, day);
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    std::fwrite(base + 0x82E407C0, 1, 0x812C0, f);
    std::fclose(f);
  }
  ExtraUniverseForSave(base, false);
  REXLOG_INFO("[svr2011] extra universe: test - the save view of day {} written to {}", day, file);
}

}  // namespace svr2011

// The advance to the next show (UNIVERSE.md 4.3): the day counter goes up until a day has a show.
REX_HOOK_RAW(sub_825AFAC8) {
  using namespace svr2011;
  uint8_t* p = On() ? Block(base) : nullptr;
  if (!p) {
    __imp__sub_825AFAC8(ctx, base);
    return;
  }
  std::unique_lock lock(g_mutex);
  const uint32_t day = Rd32(p + kDay);
  CheckNewUniverse(day);
  TakeVariant(p);  // (the game's own variant for its advance: a pay-per-view day picks the next month's from it)
  uint32_t next = day + 1;
  while (PlanType(next) == 0 && next < day + 64) ++next;
  const Entry* from = CustomAt(day);
  const Entry* to = CustomAt(next);
  uint32_t size = 0;
  if (from) {  // (the custom show's finished cards: kept)
    Show& s = ShowOf(*from);
    const uint8_t* slots = Slots(p, from->type, Week(day), &size);
    std::memcpy(&s.cards[Week(day) * kWeekCards], slots, size);
    s.has[Week(day)] = 1;
  }
  // (two custom shows of one base in one week, back to back: the base show's cards stay out)
  const bool same = from && to && from->type == to->type && Week(day) == Week(next) && g_stash.valid;
  Stash coming;
  if (to && !same) {  // (before the game clears and books the slots)
    coming.valid = true, coming.type = to->type, coming.week = Week(next), coming.day = next;
    std::memcpy(coming.cards.data(), Slots(p, to->type, coming.week, &size), size);
  }
  lock.unlock();
  __imp__sub_825AFAC8(ctx, base);
  lock.lock();
  p = Block(base);
  if (!p) return;
  g_last_day = Rd32(p + kDay);
  if (to && g_last_day == next) PutVariant(p, *to, next);
  if (same) {
    g_stash.day = next;
    REXLOG_INFO("[svr2011] extra universe: day {} \"{}\" -> day {} \"{}\"", day, from->show, next, to->show);
    return;
  }
  if (from && g_stash.valid) {
    std::memcpy(Slots(p, g_stash.type, g_stash.week, &size), g_stash.cards.data(), size);
    REXLOG_INFO("[svr2011] extra universe: day {} \"{}\" left - show type {}'s week {} cards back", day, from->show,
                g_stash.type, g_stash.week);
  }
  g_stash = coming;
  if (to)
    REXLOG_INFO("[svr2011] extra universe: day {} \"{}\" - show type {}'s week {} cards kept aside", next, to->show,
                to->type, coming.week);
}

// The hub's show name (UNIVERSE.md 4.6): strings 27100 RAW, 27101 SmackDown, 27102 Superstars by show type - a custom
// show's name in place of its base show's (ExtraUniverseString, from the string lookup's hook).
REX_EXTERN(__imp__sub_82443410);
REX_HOOK_RAW(sub_82443410) {
  svr2011::t_in_name = true;
  __imp__sub_82443410(ctx, base);
  svr2011::t_in_name = false;
}

// (-, the match set-up screen): the show's arena (UNIVERSE.md 4.7) - sub_82734BC8(screen, arena, 0 / 1 pay-per-view).
REX_EXTERN(__imp__sub_825A6810);
REX_EXTERN(__imp__sub_82734BC8);
REX_HOOK_RAW(sub_825A6810) {
  using namespace svr2011;
  int arena = -1;
  if (On()) {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
    if (e) arena = e->arena;
  }
  // (only the game's own arena numbers: another number left the select screen on an unrelated arena - 205 gave 5)
  if (arena < 0 || arena > 29) {
    __imp__sub_825A6810(ctx, base);
    return;
  }
  ctx.r3.u64 = ctx.r4.u64;
  ctx.r4.u64 = uint64_t(arena);
  ctx.r5.u64 = 0;
  __imp__sub_82734BC8(ctx, base);
}
