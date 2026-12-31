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
#include "graphics_page.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>

#include "arena_mods.h"
#include "generated/default/svr2011_init.h"
#include "native/texture_packs.h"
#include "match_types.h"
#include "title_mods.h"
#include "big_roster.h"
#include "keyboard_typing.h"
#include "no_mods.h"
#include "universe_edit.h"
// (RESET UNIVERSE: a title's holders back to the game's own - title_new.cpp's hook, then the game's)
REX_EXTERN(sub_828BD6C8);
// (RESET UNIVERSE: the game's own Universe reset - the Universe block only, never the save-wide set-up. Found by
// BryanCisf for his Universe mod.)
REX_EXTERN(sub_825A6798);
REX_EXTERN(sub_825A63F0);  // (G's "save needed" mark: +3040 = r4)
REX_EXTERN(sub_825A66F8);  // (the game's relationship loader: hooked below, to keep its start-up input)

REXCVAR_DEFINE_BOOL(extra_universe, false, "Gameplay",
                    "Extra Universe Mode: the week plan in Saves/.universe/extra_plan.txt - stock shows on other days "
                    "and custom shows (off: the stock WWE Universe). Superstars moved to ECW or to a custom show's own brand "
                    "are booked by Extra Universe only: before switching it off, EDIT BRANDS - X on their brand's card "
                    "releases them to RAW / SmackDown");

REX_EXTERN(__imp__sub_825AFAC8);

namespace svr2011 {
thread_local bool t_in_name = false;  // (inside sub_82443410: the hub's show name)
namespace {

namespace fs = std::filesystem;

constexpr uint32_t kSavePtr = 0x82E407B4, kUniverse = 0x364B4, kDay = 23696, kCard = 88;
constexpr uint32_t kWeekCards = 4 * kCard;  // (a show's cards of one week: 4, Superstars uses 3)
constexpr uint32_t kMagic = 0x58554E33;     // "XUN3"
constexpr uint32_t kPointsMagic = 0x58505432;  // "XPT2": the shows' own rankings, after the shows in the side file
constexpr uint32_t kBlockSize = 0x5CA0;     // (the Universe block)

struct Entry {
  int type = -1;      // -1: the game's own show for the day; 0 none; 1 RAW, 2 SmackDown, 4 Superstars
  std::string show;   // a custom show's name (type = its base show's)
  std::string token;  // as the plan's line says it: raw, none, a show mod's folder, "<name>,<base>[,<arena>]"
  int arena = -1;     // a custom show's arena (-1: its base show's)
  std::string arena_mod;  // an arena mod's folder (Mods/Arenas): its matches play there, on the arena's tile
  std::string referee, ring_announcer;  // its own staff (staff mods' folders; "" the arena's or the game's own)
  fs::path loading;   // its loading picture ("" none)
  uint32_t text = 0;  // the name as a game string (guest memory)
  // its pictures: (the stock texture's content hash, the file) - shown in place of that texture on its day
  std::vector<std::pair<uint64_t, fs::path>> textures;
  fs::path calendar;  // its tile on the SCHEDULE page's calendar ("" none: its base show's tile)
  int carrier = -1;   // the stand-in texture that shows it (kCarriers)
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
uint32_t g_plan_generation = 0;   // (goes up with every plan read: what was made for the old one is stale)
bool g_plan_reload_at_advance = false;  // (the editor changed today's entry: taken at the next advance)
std::vector<Show> g_shows;
Stash g_stash;
// (around a save)
// A day the plan gives no show, while the save sits on it (the plan changed, or the option was just turned on):
// it keeps the game's own show until the calendar leaves it.
uint32_t g_hold_day = 0;
// The Universe block as the game makes it at start, before any save loads (day 84): RESET UNIVERSE puts it back.
std::vector<uint8_t> g_default_block;
// (RESET UNIVERSE, EXTRA_UNIVERSE.md 45: the game's team table as the disc has it - 70 records of 270 bytes at save
// + 0xF5C8 - taken before a save loads, once it holds the seven stock teams; and the input the game's relationship
// loader sub_825A66F8 got at start (its hook below). Both as BryanCisf's Universe mod does it.)
std::vector<uint8_t> g_default_teams;
std::vector<uint8_t> g_default_relationships;  // (under g_rel_mutex: the loader's hook can run under g_mutex)
std::mutex g_rel_mutex;
std::atomic<int> g_reset_save_built{0};  // (RESET UNIVERSE's save: the image built - ExtraUniverseForSave's after)
bool g_save_loaded = false;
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

// ---- a show's own rankings (the user's item 11; EXTRA_UNIVERSE.md 34). A superstar's ranking points are four
// 16-bit numbers at the start of their place entry (P + 16 + place * 24: world, mid-card, tag team, women's class);
// 150 places - created superstars 0-49, downloads 50-69, the disc's list 70-149 - and right after them, at P + 3616,
// the pair table (the friendships), which is NOT part of a set. (The first build of this took 322 places, the
// number of roster ids, and so swapped eight of every 24 bytes of the pair table as well: 24 November 2026, put
// right the same day; the side file's mark went from XPT1 to XPT2 so no set of that build is read.) Superstar
// mods have their entries outside the save's table (universe_mods.cpp) and keep the base show's numbers.
// A custom show with RANKINGS: ITS OWN has a set of its own: while the calendar is on its day its
// numbers are in the save, the base show's set aside - as its cards. A place belongs to the show's set from the
// first time its numbers change on the show's day ("touched"); until then it reads as the base show's, so the
// set starts as the base show's order and superstars who never appear on the show keep following it.
constexpr uint32_t kPlaces = 150, kPlaceSize = 24, kPlacePoints = 8;
using Points = std::array<uint8_t, kPlaces * kPlacePoints>;
struct PointSet {
  Points values{};
  std::array<uint8_t, kPlaces> touched{};
};
std::map<std::string, PointSet> g_point_sets;  // (by the show's name, as the cards' records)
struct PointStash {  // while a show's set is in the save
  bool valid = false;
  std::string show;
  Points base{};  // (the base show's numbers, to go back)
  Points in{};    // (what was put in: a place that differs later was touched)
};
PointStash g_point_stash;
Points g_points_now{};  // (around a save: the show's numbers while the file gets the base show's)
bool g_points_swapped = false;
Points ReadPoints(const uint8_t* p) {
  Points out;
  for (uint32_t i = 0; i < kPlaces; ++i) std::memcpy(&out[i * kPlacePoints], p + 16 + i * kPlaceSize, kPlacePoints);
  return out;
}
void WritePoints(uint8_t* p, const Points& in) {
  for (uint32_t i = 0; i < kPlaces; ++i) std::memcpy(p + 16 + i * kPlaceSize, &in[i * kPlacePoints], kPlacePoints);
}
// The show's set into the save (arriving on its day, or a save loaded on it).
void PointsArrive(uint8_t* p, const std::string& show) {
  const PointSet& set = g_point_sets[show];
  g_point_stash.valid = true, g_point_stash.show = show;
  g_point_stash.base = ReadPoints(p);
  g_point_stash.in = g_point_stash.base;
  uint32_t own = 0;
  for (uint32_t i = 0; i < kPlaces; ++i)
    if (set.touched[i]) std::memcpy(&g_point_stash.in[i * kPlacePoints], &set.values[i * kPlacePoints], kPlacePoints), ++own;
  WritePoints(p, g_point_stash.in);
  REXLOG_INFO("[svr2011] extra universe: \"{}\" - its own rankings in ({} superstars with points of its own)", show, own);
}
// What the show's day changed goes into its set (the save still has the show's numbers).
void PointsKeep(const uint8_t* p) {
  if (!g_point_stash.valid) return;
  PointSet& set = g_point_sets[g_point_stash.show];
  const Points now = ReadPoints(p);
  for (uint32_t i = 0; i < kPlaces; ++i) {
    const uint8_t* n = &now[i * kPlacePoints];
    if (std::memcmp(n, &g_point_stash.in[i * kPlacePoints], kPlacePoints) != 0) set.touched[i] = 1;
    if (set.touched[i]) std::memcpy(&set.values[i * kPlacePoints], n, kPlacePoints);
  }
}
// Leaving the show's day: its set kept, the base show's numbers back.
void PointsLeave(uint8_t* p) {
  if (!g_point_stash.valid) return;
  PointsKeep(p);
  WritePoints(p, g_point_stash.base);
  uint32_t own = 0;
  for (const uint8_t t : g_point_sets[g_point_stash.show].touched) own += t;
  REXLOG_INFO("[svr2011] extra universe: \"{}\" - its own rankings out ({} superstars with points of its own), the base show's back",
              g_point_stash.show, own);
  g_point_stash = {};
}
bool ShowOwnRankings(const std::string& token);  // (the show's RANKINGS row: defined with the shows' settings)
void TournamentResults(uint8_t* base, uint32_t day);  // (a tournament's round read back as its show's day is left)
void ClearTournaments();                               // (RESET UNIVERSE: the brackets go with the calendar)
void ForgetSetup();                                    // (RESET UNIVERSE: divisions and tournaments read anew - from no file)
void TournamentsSaved(uint32_t day, uint32_t hash);    // (the game saves: the brackets as of this save)
void TournamentsLoaded(uint32_t day, uint32_t hash);   // (a save loaded: the brackets that belong to it)

// ---- the brands' belts (EDIT CHAMPIONSHIPS). The game's table (0x82032268, UNIVERSE.md 5.1): RAW's four, then
// SmackDown's four, by class - 0 world, 1 tag team, 2 mid-card, 3 women's.
constexpr int kNoTitle = 255;
constexpr std::array<int, 8> kStockBelts = {0, 12, 5, 11, 1, 12, 4, 7};
struct TitleWord {
  const char* key;
  const char* name;
  bool tag;
};
constexpr TitleWord kTitleWords[14] = {
    {"WWE", "WWE", false},                  {"WHC", "WORLD HEAVYWEIGHT", false},   {"WWE_TAG", "WWE TAG TEAM", true},
    {"WORLD_TAG", "WORLD TAG TEAM", true},  {"IC", "INTERCONTINENTAL", false},     {"US", "UNITED STATES", false},
    {"CRUISER", "CRUISERWEIGHT", false},    {"WOMENS", "WOMEN'S", false},          {"HARDCORE", "HARDCORE", false},
    {"ECW", "ECW", false},                  {"WCW", "WCW", false},                 {"DIVAS", "DIVAS", false},
    {"UNIFIED_TAG", "UNIFIED TAG TEAM", true}, {"MILLION", "MILLION DOLLAR", false},
};
std::array<std::atomic<int>, 8> g_belts = {0, 12, 5, 11, 1, 12, 4, 7};
std::atomic<bool> g_belts_own{false};  // (not the game's own: the hooks answer)
fs::path g_belts_file;
// A custom show's own belts (EXTRA_UNIVERSE.md 38): extra_titles.txt lines show:<folder>=<world>,<tag team>,
// <mid-card>,<women's>, "-" for a place that stays the base brand's. For the hooks, without the lock: the class an own
// belt is in (-1: not one), whether there is any, and the belts of the show that is on today with its base brand.
std::map<std::string, std::array<int, 4>> g_show_belts;
std::array<std::atomic<int>, 14> g_own_class;
std::atomic<bool> g_own_any{false};
std::atomic<int> g_today_brand{-1};  // (0 RAW, 1 SmackDown: the base of the custom show of the day; -1 none)
std::array<std::atomic<int>, 4> g_today_belts;
uint32_t g_own_rows = 0;  // (guest memory: 14 titles x two contender places of 4 bytes - a title's rows of its own)
// An own belt's typed name (CREATE BELT): extra_titles.txt lines name:<KEY>=<text>. It is the title's name in the
// game's own texts while the title is a show's belt (TitleModOutsideName - a title mod on the title wins).
std::array<std::string, 14> g_belt_names;
std::array<std::string, 14> g_belt_names_shown;  // (in capitals, for our pages: "" - the game's name of the title)
void TakeShowBelts() {
  for (auto& c : g_own_class) c = -1;
  bool any = false;
  for (const auto& [folder, belts] : g_show_belts)
    for (int cls = 0; cls < 4; ++cls)
      if (belts[size_t(cls)] >= 0 && belts[size_t(cls)] <= 13) g_own_class[size_t(belts[size_t(cls)])] = cls, any = true;
  g_own_any = any;
  // (the names: only a show's own belt carries one; the Unified tag team title has no entry in the title mods' table)
  for (int title = 0; title < 14; ++title) {
    const std::string name = g_own_class[size_t(title)] >= 0 ? g_belt_names[size_t(title)] : std::string();
    TitleModOutsideName(kTitleWords[title].key, name);
    std::string shown = name;
    for (char& ch : shown) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    g_belt_names_shown[size_t(title)] = shown;
  }
}
bool BeltsActive() { return g_belts_own || g_own_any; }
constexpr uint32_t kRowsMagic = 0x58525731;  // "XRW1": the own belts' contender rows, last in the side file
constexpr uint32_t kOwnRowBytes = 14 * 8;
uint8_t* OwnRowsHost() {  // (made on first use: every place "nobody")
  if (!g_own_rows && g_memory) {
    g_own_rows = g_memory->SystemHeapAlloc(kOwnRowBytes);
    if (g_own_rows) {
      uint8_t* r = g_memory->TranslateVirtual<uint8_t*>(g_own_rows);
      for (uint32_t i = 0; i < kOwnRowBytes / 4; ++i) r[i * 4] = 0x02, r[i * 4 + 1] = 0x00, r[i * 4 + 2] = 0x02, r[i * 4 + 3] = 0x00;
    }
  }
  return g_own_rows ? g_memory->TranslateVirtual<uint8_t*>(g_own_rows) : nullptr;
}
// (for the log: the own belts' rows that hold somebody, "title a/b ...")
std::string OwnRowsText() {
  const uint8_t* r = g_own_rows ? OwnRowsHost() : nullptr;
  std::string out;
  for (int title = 0; r && title < 14; ++title) {
    const int a = r[title * 8] << 8 | r[title * 8 + 1], b = r[title * 8 + 4] << 8 | r[title * 8 + 5];
    if (g_own_class[size_t(title)] >= 0) out += fmt::format("{}title {}: {}/{}", out.empty() ? "" : ", ", title, a, b);
  }
  return out.empty() ? "none" : out;
}
void ClearOwnRows(int title = -1) {  // (every own belt's contenders, or one title's)
  uint8_t* r = g_own_rows ? OwnRowsHost() : nullptr;
  if (!r) return;
  for (uint32_t i = 0; i < kOwnRowBytes / 4; ++i)
    if (title < 0 || int(i / 2) == title) r[i * 4] = 0x02, r[i * 4 + 1] = 0x00, r[i * 4 + 2] = 0x02, r[i * 4 + 3] = 0x00;
}

// (No "none": a slot without a title crashes the booking job when its script asks for that class's title - seen
// with RAW's tag team slot empty, guest read at lr 825CA568.)
bool BeltFits(int title, int slot) {
  if (title < 0 || title > 13) return false;
  return kTitleWords[title].tag == (slot % 4 == 1);
}
// One title in one place; the tag team title alone may be both brands'.
bool BeltsValid(const std::array<int, 8>& t) {
  for (int i = 0; i < 8; ++i) {
    if (!BeltFits(t[size_t(i)], i)) return false;
    for (int k = 0; k < i; ++k)
      if (t[size_t(i)] != kNoTitle && t[size_t(i)] == t[size_t(k)] && !(i % 4 == 1 && k % 4 == 1)) return false;
  }
  return true;
}
void TakeBelts(const std::array<int, 8>& t) {
  for (size_t i = 0; i < 8; ++i) g_belts[i] = t[i];
  g_belts_own = t != kStockBelts;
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
  std::string arena_mod;
  std::vector<std::pair<uint64_t, fs::path>> textures;  // textures\<anything>_<hash16>.png / .dds, as texture packs
  fs::path calendar;  // calendar.png (square), else logo.png: its tile on the SCHEDULE page
  // LOOK (EXTRA_UNIVERSE.md 33): the manifest's look= line - "" / own, show:<folder> (another show mod's pictures),
  // paint:<slot 1-200> (a Paint Tool image: logo and tile) - and the folder's own pictures, never written over.
  std::string look;
  fs::path own_logo, own_banner, own_calendar;
  std::string referee, ring_announcer;  // (its own staff: staff mods' folders, the manifest's referee= / ring_announcer=)
  fs::path loading;  // its loading picture (EXTRA_UNIVERSE.md 42.1): the manifest's loading=<file>, else load.dds; 1024 x 512 DXT5
};
// The calendar tiles of custom shows are drawn with stand-in textures: menuHD's "cale_*" set, which the game has
// but never shows (it draws "calender_*"). Each custom show in the plan gets one, and its picture replaces that
// texture by content hash (a run-time override, on for the whole run: the stand-in is seen nowhere else).
struct Carrier {
  const char* name;
  uint64_t hash;
};
// (sizes, as the texture cache keeps exact ones only - KeepSize: "cale_dummy" 256x128, "cale_ex" and "cale_Noc"
// 256x256 - measured; the other five not measured: one of another size would show its own stock picture.)
const Carrier kCarriers[] = {
    {"cale_dummy", 0x80ef4d49ffebaa65ull}, {"cale_ex", 0xf790d62fce8b2f48ull},   {"cale_Noc", 0x6da8a149bd32ee64ull},
    {"cale_TLC", 0x5e4335e5bb5d5f5full},   {"cale_WM", 0xb9b58a1d098570b2ull},   {"cale_back", 0xf52db77a6560ac35ull},
    {"cale_bash", 0x31d3b27f1c5f0c77ull},  {"cale_brag", 0x39f55bcfd80bca16ull},
};
// logo.png / banner.png (or .dds) in a show's folder: the hub panel's logo and background of its base show - the
// stock textures by content hash (menuHD and menuSD: PPV_rawHD2, PPV_BG_raw; PPV_sdHD2, PPV_BG_SD; PPV_super,
// PPV_super2, PPV_BG_super), so a mod maker needs no hashes.
struct BasePictures {
  int base;
  std::vector<uint64_t> logo, banner;
};
const BasePictures kBasePictures[] = {
    {1, {0xdb0b5805ad14462cull, 0xa39c8b69628d3f0dull}, {0x65717fca9222a304ull, 0x2911bf3ba4778498ull}},
    {2, {0xfddcf97fa06aec48ull, 0x1389bd3af81af6ecull}, {0x6dfd3a7989466052ull, 0x923fe2d9fd46f136ull}},
    {4,
     {0x33a16d3dd553ea74ull, 0x554b9c6312751332ull, 0x85aeab608f6cc4d5ull, 0x4deac233b4bc8ad8ull, 0xa4b8bcbba70f16daull,
      0xc95e0d1dadf541cbull},
     {0x3aaf8f7f209e8e48ull}},
};
// (the hub's logos 256x128 and panels 512x128; the calendar's stand-in tiles 256x128 and 256x256 - the last one a
// size many of the game's own textures have: measured before it went in, EXTRA_UNIVERSE.md 27.2. Test aid
// SVR2011_TEST_EXTRA_NO_256: without it, for that measure.)
constexpr uint32_t kPictureSizes[][2] = {{256, 128}, {512, 128}, {256, 256}};
// The menuSD variants of the pictures above (texture names index: menuSD PPV_rawHD2, PPV_sdHD2, PPV_super x2, PPV_super2;
// the banners are menuHD only). A stock show's look puts HD on HD and SD on SD, never across.
constexpr uint64_t kSdPictures[] = {0xa39c8b69628d3f0dull, 0x1389bd3af81af6ecull, 0x4deac233b4bc8ad8ull, 0xa4b8bcbba70f16daull,
                                    0xc95e0d1dadf541cbull};
bool IsSdPicture(uint64_t h) { return std::find(std::begin(kSdPictures), std::end(kSdPictures), h) != std::end(kSdPictures); }
const char* StockKey(int base) { return base == 1 ? "raw" : base == 2 ? "smackdown" : base == 4 ? "superstars" : ""; }
// A stock show's picture, kept on the player's machine the first time the game shows it (texture_packs' KeepCopy).
// In the looks\ SUBFOLDER on purpose: the problem reports take the top-level files of Saves\.universe (launcher,
// Android, Switch) - these pictures are the game's and must stay out of them. Do not move them up a level.
fs::path StockCopyFile(uint64_t hash) { return g_plan_file.parent_path() / "looks" / fmt::format("stock_{:016x}.png", hash); }
// (a stock show's look for `kind` 0 logo / 1 banner in the variant of `target`: the first copy that exists)
fs::path StockPicture(int base, int kind, uint64_t target) {
  std::error_code ec;
  for (const BasePictures& b : kBasePictures) {
    if (b.base != base) continue;
    for (const uint64_t h : kind ? b.banner : b.logo)
      if (IsSdPicture(h) == IsSdPicture(target))
        if (const fs::path f = StockCopyFile(h); fs::exists(f, ec)) return f;
  }
  return {};
}
bool g_arena_mod_on = false;  // (we put an arena mod on a tile: taken off when the show's day is left)
// The day's custom show's own staff, for superstar_mods.cpp's model lookup (loader threads): set at a Universe
// match's set-up on its day, dropped when the day is left. Its own lock: asked from threads that never take g_mutex.
std::mutex g_staff_mutex;
std::string g_staff_referee, g_staff_announcer;
void SetShowStaff(const std::string& referee, const std::string& announcer) {
  std::lock_guard lock(g_staff_mutex);
  if (referee == g_staff_referee && announcer == g_staff_announcer) return;
  g_staff_referee = referee, g_staff_announcer = announcer;
  if (!referee.empty() || !announcer.empty())
    REXLOG_INFO("[svr2011] extra universe: the day's show's staff - referee {}, ring announcer {}", referee.empty() ? "the arena's / the game's" : referee,
                announcer.empty() ? "the arena's / the game's" : announcer);
}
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

// A Paint Tool image as a show's look. Slot 1-200: page 1's are in Saves\00PaintTool.pt (20 slots of 0x604CC bytes
// from offset 8), the other pages' one file a slot in Saves\.paint (paint_pages.h). A slot: used at +28, its
// 256x256 canvas at +44 (4 bytes a pixel: A R G B), and the 8-bit picture the game draws from - palette at
// +0x4002C + 20, pixels at +0x4002C + 0x414 - which wins where the two differ much (as the launcher reads it).
// Written as two pictures of exactly the hashed sizes into Saves\.universe\looks: the tile 256x256 as it is, the
// logo 256x128 with the picture at half size in the middle. Rewritten only when the picture changed.
bool ReadPaintSlot(int slot, std::vector<uint8_t>* rgba) {
  constexpr uint32_t kSlot = 0x604CC, kUsed = 28, kCanvas = 44, kTga = 0x4002C;
  if (slot < 1 || slot > 200 || g_plan_file.empty()) return false;
  const fs::path saves = g_plan_file.parent_path().parent_path();
  const int page = (slot - 1) / 20, k = (slot - 1) % 20;
  std::vector<uint8_t> s(kSlot);
  if (page == 0) {
    std::ifstream in(saves / "00PaintTool.pt", std::ios::binary);
    if (!in || !in.seekg(8 + std::streamoff(k) * kSlot) || !in.read(reinterpret_cast<char*>(s.data()), kSlot)) return false;
  } else {
    char name[32];
    std::snprintf(name, sizeof(name), "p%02d_s%02d.bin", page + 1, k + 1);
    std::ifstream in(saves / ".paint" / name, std::ios::binary);
    if (!in || !in.read(reinterpret_cast<char*>(s.data()), kSlot)) return false;
  }
  if (!Rd32(s.data() + kUsed)) return false;
  const uint8_t* canvas = s.data() + kCanvas;
  const uint8_t *palette = s.data() + kTga + 20, *index = s.data() + kTga + 0x414;
  int differ = 0;
  for (int i = 0; i < 65536 && canvas; ++i)
    if (std::memcmp(canvas + 4 * i, palette + 4 * index[i], 4) != 0 && ++differ > 65536 / 16) canvas = nullptr;
  rgba->resize(65536 * 4);
  for (int i = 0; i < 65536; ++i) {
    const uint8_t* p = canvas ? canvas + 4 * i : palette + 4 * index[i];
    uint8_t* o = rgba->data() + 4 * i;
    o[0] = p[1], o[1] = p[2], o[2] = p[3], o[3] = p[0];
  }
  return true;
}
bool WriteIfChanged(const fs::path& file, const std::vector<uint8_t>& bytes) {
  {
    std::ifstream in(file, std::ios::binary);
    const std::vector<uint8_t> was((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in && was == bytes) return true;
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  return bool(out);
}
bool PaintLook(int slot, fs::path* logo, fs::path* tile) {
  std::vector<uint8_t> square;
  if (!ReadPaintSlot(slot, &square)) return false;
  std::vector<uint8_t> wide(256 * 128 * 4, 0);  // (the logo: 128x128 in the middle of 256x128, see-through sides)
  for (int y = 0; y < 128; ++y)
    for (int x = 0; x < 128; ++x) {
      uint32_t sum[4] = {0, 0, 0, 0}, alpha = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const uint8_t* p = square.data() + ((2 * y + dy) * 256 + 2 * x + dx) * 4;
          for (int c = 0; c < 3; ++c) sum[c] += uint32_t(p[c]) * p[3];  // (colours weighed by how solid they are)
          alpha += p[3];
        }
      uint8_t* o = wide.data() + (y * 256 + 64 + x) * 4;
      for (int c = 0; c < 3; ++c) o[c] = alpha ? uint8_t(sum[c] / alpha) : 0;
      o[3] = uint8_t(alpha / 4);
    }
  const fs::path dir = g_plan_file.parent_path() / "looks";
  std::error_code ec;
  fs::create_directories(dir, ec);
  *logo = dir / fmt::format("paint_{:03}_logo.png", slot);
  *tile = dir / fmt::format("paint_{:03}_tile.png", slot);
  return WriteIfChanged(*logo, native::texture_packs::EncodePng(wide.data(), 256, 128)) &&
         WriteIfChanged(*tile, native::texture_packs::EncodePng(square.data(), 256, 256));
}

void ReadShowMods() {
  g_show_mods.clear();
  if (NoMods()) return;  // (Start Without Mods: no_mods.h)
  fs::path dir = rex::filesystem::GetExecutableFolder() / "Mods" / "Shows";
  if (const char* test = std::getenv("SVR2011_TEST_EXTRA_SHOWS")) dir = test;  // (test aid: another folder of show mods; ShowsDir too)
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
      else if (key == "arena_mod") m.arena_mod = value;
      else if (key == "look") m.look = Lower(value);
      else if (key == "referee") m.referee = value;
      else if (key == "ring_announcer") m.ring_announcer = value;
      else if (key == "loading" && !value.empty()) m.loading = f / value;
    }
    if (m.loading.empty() && fs::exists(f / "load.dds", ec)) m.loading = f / "load.dds";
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
    for (const char* ext : {".png", ".dds"}) {
      if (const fs::path file = f / (std::string("logo") + ext); m.own_logo.empty() && fs::exists(file, ec)) m.own_logo = file;
      if (const fs::path file = f / (std::string("banner") + ext); m.own_banner.empty() && fs::exists(file, ec)) m.own_banner = file;
      if (const fs::path file = f / (std::string("calendar") + ext); m.own_calendar.empty() && fs::exists(file, ec)) m.own_calendar = file;
    }
    g_show_mods.push_back(std::move(m));
  }
  // each show's look: its own pictures, another show mod's, or a Paint Tool image - on its base show's textures
  for (ShowMod& m : g_show_mods) {
    fs::path logo = m.own_logo, banner = m.own_banner, tile = m.own_calendar;
    if (m.look.rfind("show:", 0) == 0) {
      for (const ShowMod& o : g_show_mods)
        if (&o != &m && Lower(o.folder) == m.look.substr(5) && (!o.own_logo.empty() || !o.own_banner.empty() || !o.own_calendar.empty()))
          logo = o.own_logo, banner = o.own_banner, tile = o.own_calendar;
    } else if (m.look.rfind("paint:", 0) == 0) {
      fs::path made_logo, made_tile;  // (a square picture: the logo and the tile; the banner stays)
      if (PaintLook(std::atoi(m.look.c_str() + 6), &made_logo, &made_tile)) logo = made_logo, tile = made_tile;
    }
    const int stock = m.look == "stock:raw" ? 1 : m.look == "stock:smackdown" ? 2 : m.look == "stock:superstars" ? 4 : 0;
    for (const BasePictures& b : kBasePictures) {
      if (b.base != m.base) continue;
      // (a stock show's look: each of the base's pictures takes that show's copy in its own variant, HD or SD; one not
      // copied yet keeps the show's own picture, if it has one)
      for (uint64_t h : b.logo)
        if (const fs::path f = stock && stock != m.base ? StockPicture(stock, 0, h) : fs::path(); !f.empty() || !logo.empty()) m.textures.emplace_back(h, f.empty() ? logo : f);
      for (uint64_t h : b.banner)
        if (const fs::path f = stock && stock != m.base ? StockPicture(stock, 1, h) : fs::path(); !f.empty() || !banner.empty()) m.textures.emplace_back(h, f.empty() ? banner : f);
      if (stock && stock != m.base && tile.empty() && logo.empty())  // (the tile: the stock show's HD logo stands in)
        if (const fs::path f = StockPicture(stock, 0, b.logo.front()); !f.empty()) logo = f;
    }
    m.calendar = !tile.empty() ? tile : logo;
    names += fmt::format("{}\"{}\" ({}{}{})", names.empty() ? "" : ", ", m.name, m.folder,
                         m.textures.empty() ? "" : fmt::format(", {} pictures", m.textures.size()),
                         m.look.empty() || m.look == "own" ? "" : ", look " + m.look);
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
  ++g_plan_generation;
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
        e.show = m->name, e.type = m->base, e.arena = m->arena, e.textures = m->textures, e.arena_mod = m->arena_mod, e.calendar = m->calendar;
        e.referee = m->referee, e.ring_announcer = m->ring_announcer, e.loading = m->loading;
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
    e.token = what;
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
  {  // the calendar tiles: a stand-in texture per custom show with a picture
    int next = 0;
    for (Entry& e : g_plan) {
      if (e.show.empty() || e.calendar.empty() || next >= int(std::size(kCarriers))) continue;
      e.carrier = next++;
      native::texture_packs::SetOverride(kCarriers[e.carrier].hash, e.calendar);
    }
  }
  for (Entry& e : g_plan)  // (the names as game strings)
    if (!e.show.empty() && g_memory) {
      e.text = g_memory->SystemHeapAlloc(uint32_t(e.show.size() + 1));
      if (e.text) {
        // (in capitals, as the game's own show names are: the hub's ticker font has capitals only - "NXT Test"
        // came out as "NXT T*S*". The stored name stays as typed.)
        char* to = g_memory->TranslateVirtual<char*>(e.text);
        std::memcpy(to, e.show.c_str(), e.show.size() + 1);
        for (char* ch = to; *ch; ++ch)
          if (*ch >= 'a' && *ch <= 'z') *ch = char(*ch - 'a' + 'A');
      }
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
    g_point_sets.clear(), g_point_stash = {}, g_points_swapped = false;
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

// ---- more than 8 matches (EXTRA_UNIVERSE.md 32): a show's cards past the game's eight rows, in a table of our own.
// The game's list of a show's matches (sub_825ABCB0) holds 8 rows: the regular cards, then the four added cards of
// the save (P + kAddedAt, the current week's only). Ours come after those rows, for the same show and week: the
// counts (sub_825AC908 today's, sub_825ABBC8 any record's) add the ones in use, and row i's card (sub_825ABE98)
// answers rows past the game's with ours. Empty - every show - nothing is answered (one atomic load a call).
// Kept with each save in the side file ("XEX1"); a show's cards are for one week and read as none in another.
constexpr uint32_t kExtraMagic = 0x58455831;  // "XEX1"
constexpr uint32_t kExtraShows = 4, kExtraCards = 17;
constexpr uint32_t kAddedAt[kExtraShows] = {19694, 19342, 20398, 20046};  // RAW, SmackDown, the PPV, Superstars (tables 11-14)
uint32_t g_extra_cards = 0;  // (guest: kExtraShows x kExtraCards cards of kCard bytes, made on first use)
std::array<int32_t, kExtraShows> g_extra_week{-1, -1, -1, -1};  // (the absolute week, day / 7, a show's cards are for)
std::atomic<bool> g_extra_any{false};
// (the MATCHES page in pages of 8 - below: its scope counter, today's rows, the page's window)
thread_local int t_page_scope = 0;
std::vector<uint32_t> TodayRows(uint8_t* base);
int PageWindow(size_t rows);
int MoveUnlisted(uint8_t* base, const uint8_t* card);  // (report aa1d60 - below)
int ExtraShowOfType(int type) { return type == 1 ? 0 : type == 2 ? 1 : type == 5 ? 2 : type == 4 ? 3 : -1; }
uint8_t* ExtraCardsHost() {
  if (!g_extra_cards && g_memory) {
    g_extra_cards = g_memory->SystemHeapAlloc(kExtraShows * kExtraCards * kCard);
    if (g_extra_cards) std::memset(g_memory->TranslateVirtual<uint8_t*>(g_extra_cards), 0, kExtraShows * kExtraCards * kCard);
  }
  return g_extra_cards ? g_memory->TranslateVirtual<uint8_t*>(g_extra_cards) : nullptr;
}
void ClearExtraCards() {
  g_extra_any = false;
  g_extra_week = {-1, -1, -1, -1};
  if (g_extra_cards) std::memset(g_memory->TranslateVirtual<uint8_t*>(g_extra_cards), 0, kExtraShows * kExtraCards * kCard);
}
// (show k's cards for the block's current week: their guest address, or 0 - none, or another week's)
uint32_t ExtraCardsOf(uint8_t* base, uint32_t k) {
  if (!g_extra_any || k >= kExtraShows || !g_extra_cards || g_extra_week[k] < 0) return 0;
  uint8_t* p = Block(base);
  if (!p || int32_t(Rd32(p + kDay) / 7) != g_extra_week[k]) return 0;
  return g_extra_cards + k * kExtraCards * kCard;
}
// (show k's cards in use (+3 not 0), and the n-th of them - packed from the first)
uint32_t ExtraUsed(uint8_t* base, uint32_t cards) {
  uint32_t n = 0;
  for (uint32_t i = 0; cards && i < kExtraCards; ++i) n += base[cards + i * kCard + 3] != 0;
  return n;
}
uint32_t ExtraNth(uint8_t* base, uint32_t cards, uint32_t n) {
  for (uint32_t i = 0; cards && i < kExtraCards; ++i)
    if (base[cards + i * kCard + 3] != 0 && n-- == 0) return cards + i * kCard;
  return 0;
}
// (a show record's show: its +12 is the save's added cards of that show - the current week's record only)
int ExtraShowOfRecord(uint8_t* base, uint32_t record) {
  uint8_t* p = Block(base);
  const uint32_t added = Rd32(base + record + 12);
  if (!p || !added) return -1;
  const uint32_t at = uint32_t(p - base);
  for (uint32_t k = 0; k < kExtraShows; ++k)
    if (added == at + kAddedAt[k]) return int(k);
  return -1;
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
  if (!g_point_sets.empty()) {  // (the shows' own rankings: after the shows - a build without them reads past)
    std::array<uint8_t, 8> head{};
    Wr32(&head[0], kPointsMagic), Wr32(&head[4], uint32_t(g_point_sets.size()));
    out.insert(out.end(), head.begin(), head.end());
    for (const auto& [name, set] : g_point_sets) {
      std::array<uint8_t, 48> n{};
      std::memcpy(n.data(), name.data(), std::min<size_t>(name.size(), 47));
      out.insert(out.end(), n.begin(), n.end());
      out.insert(out.end(), set.values.begin(), set.values.end());
      out.insert(out.end(), set.touched.begin(), set.touched.end());
    }
  }
  if (g_own_any) {  // (the own belts' contender rows: with this save, as the game's own eight are in it)
    if (const uint8_t* r = OwnRowsHost()) {
      std::array<uint8_t, 4> head{};
      Wr32(&head[0], kRowsMagic);
      out.insert(out.end(), head.begin(), head.end());
      out.insert(out.end(), r, r + kOwnRowBytes);
      REXLOG_INFO("[svr2011] extra universe: side file - the own belts' contender rows written with the save: {}", OwnRowsText());
    }
  }
  if (g_extra_any && g_extra_cards) {  // (the shows' cards past the game's eight rows: after the rows - an older build stops before)
    std::array<uint8_t, 4 + 4 * kExtraShows> head{};
    Wr32(&head[0], kExtraMagic);
    for (uint32_t k = 0; k < kExtraShows; ++k) Wr32(&head[4 + 4 * k], uint32_t(g_extra_week[k]));
    out.insert(out.end(), head.begin(), head.end());
    const uint8_t* c = ExtraCardsHost();
    out.insert(out.end(), c, c + kExtraShows * kExtraCards * kCard);
    REXLOG_INFO("[svr2011] extra universe: side file - the shows' cards past eight written with the save");
  }
  std::error_code ec;
  fs::create_directories(g_side_file.parent_path(), ec);
  const fs::path part = fs::path(g_side_file).concat(".part");
  if (FILE* f = std::fopen(part.string().c_str(), "wb")) {
    const bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    if (!ok) return;
    // (the game builds a save twice when it overwrites - before its question and as it writes: the file of the same
    // save is replaced, not kept as the one before, or the one before would be lost)
    bool same = false;
    if (FILE* was = std::fopen(g_side_file.string().c_str(), "rb")) {
      uint8_t h[20]{};
      same = std::fread(h, 1, 20, was) == 20 && Rd32(&h[8]) == file_day && Rd32(&h[16]) == hash;
      std::fclose(was);
    }
    if (same) fs::remove(g_side_file, ec);
    else if (fs::exists(g_side_file, ec)) fs::rename(g_side_file, g_side_backup, ec);
    fs::rename(part, g_side_file, ec);
  }
}
bool ReadSide(const fs::path& file, uint32_t* real_day, uint32_t* file_day, std::string* on_show, uint32_t* hash) {
  g_shows.clear();
  g_point_sets.clear();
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
  // the shows' own rankings, when the file has them
  size_t at = 68 + n * each;
  constexpr size_t kSetSize = 48 + kPlaces * kPlacePoints + kPlaces;
  if (d.size() >= at + 8 && Rd32(&d[at]) == kPointsMagic) {
    const uint32_t sets = Rd32(&d[at + 4]);
    at += 8;
    for (uint32_t i = 0; i < sets && d.size() >= at + kSetSize; ++i, at += kSetSize) {
      const char* name = reinterpret_cast<const char*>(&d[at]);
      PointSet set;
      std::memcpy(set.values.data(), &d[at + 48], set.values.size());
      std::memcpy(set.touched.data(), &d[at + 48 + set.values.size()], set.touched.size());
      g_point_sets[std::string(name, strnlen(name, 47))] = set;
    }
  }
  // the own belts' contender rows, when the file has them (none: a save from before them - nobody)
  ClearOwnRows();
  if (d.size() >= at + 4 + kOwnRowBytes && Rd32(&d[at]) == kRowsMagic) {
    if (uint8_t* r = OwnRowsHost()) {
      std::memcpy(r, &d[at + 4], kOwnRowBytes);
      REXLOG_INFO("[svr2011] extra universe: side file {} - the own belts' contender rows read: {}", file.filename().string(), OwnRowsText());
    }
    at += 4 + kOwnRowBytes;
  }
  // the shows' cards past the game's eight rows, when the file has them (none: an older save - none)
  ClearExtraCards();
  constexpr size_t kExtraBytes = 4 + 4 * kExtraShows + size_t(kExtraShows) * kExtraCards * kCard;
  if (d.size() >= at + kExtraBytes && Rd32(&d[at]) == kExtraMagic)
    if (uint8_t* c = ExtraCardsHost()) {
      bool any = false;
      for (uint32_t k = 0; k < kExtraShows; ++k) g_extra_week[k] = int32_t(Rd32(&d[at + 4 + 4 * k])), any |= g_extra_week[k] >= 0;
      std::memcpy(c, &d[at + 4 + 4 * kExtraShows], size_t(kExtraShows) * kExtraCards * kCard);
      g_extra_any = any;
      REXLOG_INFO("[svr2011] extra universe: side file {} - the shows' cards past eight read", file.filename().string());
    }
  return true;
}

}  // namespace

namespace {
// extra_titles.txt: raw=<world>,<tag team>,<mid-card>,<women's> and smackdown= the same, by the titles' keys.
void ReadBelts() {
  std::array<int, 8> t = kStockBelts;
  std::map<std::string, std::array<int, 4>> shows;
  std::array<std::string, 14> names;
  std::ifstream in(g_belts_file);
  std::string line;
  bool any = false, bad = false;
  while (std::getline(in, line)) {
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF) line.erase(0, 3);
    line = Trim(line);
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const std::string brand = Lower(Trim(line.substr(0, eq)));
    const int b = brand == "raw" ? 0 : brand == "smackdown" ? 1 : -1;
    if (brand.rfind("name:", 0) == 0) {  // (an own belt's typed name)
      for (int k = 0; k < 14; ++k)
        if (brand.substr(5) == Lower(kTitleWords[k].key)) names[size_t(k)] = Trim(line.substr(eq + 1)).substr(0, 32);
      continue;
    }
    if (brand.rfind("show:", 0) == 0) {  // (a show's own belts: checked against the brands' once all is read)
      std::array<int, 4> own = {-1, -1, -1, -1};
      std::string what = line.substr(eq + 1);
      for (int s = 0; s < 4; ++s) {
        const size_t c = what.find(',');
        const std::string word = Lower(Trim(what.substr(0, c)));
        what = c == std::string::npos ? std::string() : what.substr(c + 1);
        for (int k = 0; k < 14; ++k)
          if (word == Lower(kTitleWords[k].key) && kTitleWords[k].tag == (s == 1)) own[size_t(s)] = k;
      }
      shows[Trim(line.substr(0, eq)).substr(5)] = own;
      continue;
    }
    if (b < 0) continue;
    std::string what = line.substr(eq + 1);
    for (int s = 0; s < 4; ++s) {
      const size_t c = what.find(',');
      std::string word = Lower(Trim(what.substr(0, c)));
      what = c == std::string::npos ? std::string() : what.substr(c + 1);
      int title = -1;
      for (int k = 0; k < 14; ++k)
        if (word == Lower(kTitleWords[k].key)) title = k;
      if (title < 0) bad = true;
      else t[size_t(b * 4 + s)] = title;
    }
    any = true;
  }
  if (any && (bad || !BeltsValid(t))) {
    REXLOG_WARN("[svr2011] extra universe: {} is not usable (a word that is no title, a title twice, or a title in the wrong slot) - the game's own belts",
                g_belts_file.string());
    t = kStockBelts;
  }
  TakeBelts(t);
  // (a show's own belt: a title no brand has and no show before it)
  std::array<bool, 14> used{};
  for (const int title : t) used[size_t(title)] = true;
  g_show_belts.clear();
  for (auto& [folder, own] : shows) {
    for (int& title : own) {
      if (title < 0) continue;
      if (used[size_t(title)]) {
        REXLOG_WARN("[svr2011] extra universe: show {} - title {} is another's already: not its own belt", folder, title);
        title = -1;
      } else {
        used[size_t(title)] = true;
      }
    }
    if (own != std::array<int, 4>{-1, -1, -1, -1}) {
      g_show_belts[folder] = own;
      REXLOG_INFO("[svr2011] extra universe: show {} - its own belts: world {}, tag team {}, mid-card {}, women's {} (-1: the base brand's)", folder, own[0], own[1], own[2], own[3]);
    }
  }
  g_belt_names = names;
  TakeShowBelts();
  if (g_belts_own)
    REXLOG_INFO("[svr2011] extra universe: the brands' belts - RAW {} {} {} {}, SmackDown {} {} {} {}", t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7]);
}
}  // namespace

// ---- RESET UNIVERSE's backup and set-up (EXTRA_UNIVERSE.md 45). The set-up files go into the backup at the reset;
// a marker in Saves\.universe names that backup and the save file as it was (its size and an FNV-1a hash). At the
// next start the marker is read: the save file unchanged (the reset never saved) - the set-up back from the backup;
// changed (saved) - the marker goes. The game's save (ExtraUniverseForSave, after) removes it too.
namespace {
const char* const kSetupFiles[] = {"extra_plan.txt", "extra_titles.txt", "extra_matches.txt", "extra_divisions.txt", "extra_brands.txt",
                                   "extra_tournaments.txt", "extra_tournaments.sav", "extra_tournaments.bak", "extra.bin",
                                   "extra.bak"};
fs::path ResetMarker(const fs::path& saves) { return saves / ".universe" / "extra_reset_pending.txt"; }
std::string SaveStamp(const fs::path& file) {  // ("<size> <hash>", "" no file)
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  uint64_t h = 1469598103934665603ull, size = 0;
  std::vector<char> buf(65536);
  for (;;) {
    in.read(buf.data(), std::streamsize(buf.size()));
    const std::streamsize got = in.gcount();
    if (got <= 0) break;
    for (std::streamsize i = 0; i < got; ++i) h = (h ^ uint8_t(buf[size_t(i)])) * 1099511628211ull;
    size += uint64_t(got);
  }
  return fmt::format("{} {:016X}", size, h);
}
bool MoveFile(const fs::path& from, const fs::path& to) {  // (a rename; across drives a copy, then the remove)
  std::error_code ec;
  fs::rename(from, to, ec);
  if (!ec) return true;
  ec.clear();
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  if (ec) return false;
  fs::remove(from, ec);
  return !ec;
}
void ResetRecovery(const fs::path& saves) {
  std::error_code ec;
  const fs::path marker = ResetMarker(saves);
  if (!fs::exists(marker, ec)) return;
  std::string backup, stamp;
  {
    std::ifstream in(marker);
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.rfind("backup ", 0) == 0) backup = line.substr(7);
      if (line.rfind("save ", 0) == 0) stamp = line.substr(5);
    }
  }
  if (!backup.empty() && !stamp.empty() && SaveStamp(saves / "SaveData.dat") == stamp) {
    int back = 0;
    for (const char* name : kSetupFiles)
      if (fs::exists(fs::path(backup) / "setup" / name, ec) && MoveFile(fs::path(backup) / "setup" / name, saves / ".universe" / name)) ++back;
    REXLOG_INFO("[svr2011] extra universe: RESET UNIVERSE was never saved - the set-up back from {} ({} files)", backup, back);
  } else {
    REXLOG_INFO("[svr2011] extra universe: RESET UNIVERSE saved since - its marker removed");
  }
  fs::remove(marker, ec);
}
}  // namespace

void InstallExtraUniverse(rex::memory::Memory* memory, const fs::path& saves) {
  g_memory = memory;
  g_plan_file = saves / ".universe" / "extra_plan.txt";
  g_side_file = saves / ".universe" / "extra.bin";
  g_side_backup = saves / ".universe" / "extra.bak";
  g_belts_file = saves / ".universe" / "extra_titles.txt";
  if (!REXCVAR_GET(extra_universe)) return;
  // The sizes of the textures a show's pictures replace get their content hash from the start, plan or no plan
  // (a show with pictures can be added later in the editor, after the hub's logos were first shown): the hub's
  // logo 256x128 and panel 512x128, exact sizes only (texture_packs.h). Test aid SVR2011_TEST_EXTRA_KEEP_SIZE=
  // <w>x<h>[,<w>x<h>...]: more sizes.
  static const bool no_256 = std::getenv("SVR2011_TEST_EXTRA_NO_256") != nullptr;
  for (const auto& size : kPictureSizes)
    if (!(no_256 && size[0] == 256 && size[1] == 256)) native::texture_packs::KeepSize(size[0], size[1]);
  // (LOOK: the stock shows' hub logos and panels, kept once each the first time the game shows them. The menuSD
  // ones only once an SD menu is known to be shown - never seen, EXTRA_UNIVERSE.md 33.6: wanted forever, they would
  // keep the upload path's lock check on for every session)
  for (const BasePictures& b : kBasePictures)
    for (const auto* list : {&b.logo, &b.banner})
      for (const uint64_t h : *list)
        if (!IsSdPicture(h)) native::texture_packs::KeepCopy(h, StockCopyFile(h));
  if (const char* more = std::getenv("SVR2011_TEST_EXTRA_KEEP_SIZE")) {
    for (const char* at = more; at && *at;) {
      unsigned w = 0, h = 0;
      if (std::sscanf(at, "%ux%u", &w, &h) == 2) native::texture_packs::KeepSize(w, h);
      at = std::strchr(at, ',');
      if (at) ++at;
    }
  }
  ResetRecovery(saves);  // (a RESET UNIVERSE the game never saved: the set-up back, before it is read)
  std::lock_guard lock(g_mutex);
  ReadPlan();
  ReadBelts();
}

std::array<int, 8> ExtraUniverseTitles() {
  std::array<int, 8> out;
  for (size_t i = 0; i < 8; ++i) out[i] = g_belts[i];
  return out;
}

// (an own belt's typed name where it has one; the text stays until the name is changed - the pages' thread alone)
const char* ExtraUniverseTitleName(int title) {
  if (title < 0 || title > 13) return "NONE";
  return g_belt_names_shown[size_t(title)].empty() ? kTitleWords[title].name : g_belt_names_shown[size_t(title)].c_str();
}

// (a show's own belt is no choice for a brand's place: EDIT CHAMPIONSHIPS passes over it)
bool ExtraUniverseTitleFits(int title, int slot) { return BeltFits(title, slot) && g_own_class[size_t(title)] < 0; }

bool ExtraUniverseTitleHeld(uint8_t* base, int title) {
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save || title < 0 || title > 13) return false;
  const uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;  // (14 titles x 2 u16 ids, 0x200 none)
  const uint32_t id = uint32_t(h[0]) << 8 | h[1];
  return id != 0x200;
}

namespace {
void WriteBeltsFile();
}
void ExtraUniverseSetTitles(const std::array<int, 8>& titles) {
  std::lock_guard lock(g_mutex);
  if (!BeltsValid(titles)) return;
  for (const int title : titles)
    if (title >= 0 && title <= 13 && g_own_class[size_t(title)] >= 0) return;  // (a show's own belt: not a brand's too)
  TakeBelts(titles);
  WriteBeltsFile();
  REXLOG_INFO("[svr2011] extra universe: the brands' belts written by the editor ({})", g_belts_file.string());
}

// An own belt's typed name ("" none), and setting it (written to the file; the game's texts take it at once).
std::string ExtraUniverseBeltName(int title) {
  std::lock_guard lock(g_mutex);
  return title >= 0 && title <= 13 && g_own_class[size_t(title)] >= 0 ? g_belt_names[size_t(title)] : std::string();
}
void ExtraUniverseSetBeltName(int title, const std::string& name) {
  std::lock_guard lock(g_mutex);
  if (title < 0 || title > 13 || g_own_class[size_t(title)] < 0) return;
  g_belt_names[size_t(title)] = Trim(name).substr(0, 32);
  TakeShowBelts();
  WriteBeltsFile();
  REXLOG_INFO("[svr2011] extra universe: title {} - {} (written by the editor)", title,
              g_belt_names[size_t(title)].empty() ? std::string("the game's own name") : "named \"" + g_belt_names[size_t(title)] + "\"");
}
// A show's own belts, by place (-1: the base brand's). The titles free for a place: in no brand's table, no show's.
std::array<int, 4> ExtraUniverseShowBelts(const std::string& folder) {
  std::lock_guard lock(g_mutex);
  const auto it = g_show_belts.find(folder);
  return it == g_show_belts.end() ? std::array<int, 4>{-1, -1, -1, -1} : it->second;
}
std::vector<int> ExtraUniverseFreeTitles(int place) {
  std::lock_guard lock(g_mutex);
  std::vector<int> out;
  for (int title = 0; title < 14; ++title) {
    bool used = g_own_class[size_t(title)] >= 0;
    for (size_t i = 0; i < 8; ++i) used |= g_belts[i] == title;
    if (!used && kTitleWords[title].tag == (place == 1)) out.push_back(title);
  }
  return out;
}
// The show's belt in a place: a free title (it starts vacant - its holders and its contenders emptied), or -1 to
// give the place back to the base brand's belt (the title keeps the champion it has). False: not possible.
bool ExtraUniverseSetShowBelt(uint8_t* base, const std::string& folder, int place, int title) {
  std::lock_guard lock(g_mutex);
  if (folder.empty() || place < 0 || place > 3) return false;
  std::array<int, 4> own = {-1, -1, -1, -1};
  if (const auto it = g_show_belts.find(folder); it != g_show_belts.end()) own = it->second;
  if (title >= 0) {
    if (title > 13 || kTitleWords[title].tag != (place == 1) || g_own_class[size_t(title)] >= 0) return false;
    for (size_t i = 0; i < 8; ++i)
      if (g_belts[i] == title) return false;
  }
  const int was = own[size_t(place)];
  own[size_t(place)] = title;
  if (own == std::array<int, 4>{-1, -1, -1, -1}) g_show_belts.erase(folder);
  else g_show_belts[folder] = own;
  TakeShowBelts();
  WriteBeltsFile();
  if (title >= 0) {
    const uint32_t save = Rd32(base + kSavePtr);
    if (save) {
      uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
      h[0] = 0x02, h[1] = 0x00, h[2] = 0x02, h[3] = 0x00;
    }
    ClearOwnRows(title);
  }
  if (was >= 0) ClearOwnRows(was), g_belt_names[size_t(was)].clear();
  if (was >= 0 || title >= 0) TakeShowBelts(), WriteBeltsFile();  // (a belt given back loses its name)
  g_today_brand = -2;  // (the day's show's belts taken again at the next tick)
  REXLOG_INFO("[svr2011] extra universe: show {} - place {}: {} (it was {}; written by the editor)", folder, place,
              title >= 0 ? fmt::format("title {} is its own belt, vacant", title) : std::string("the base brand's belt again"), was);
  return true;
}

namespace {
void WriteBeltsFile() {
  std::array<int, 8> titles;
  for (size_t i = 0; i < 8; ++i) titles[i] = g_belts[i];
  std::string text = "# Extra Universe Mode - the belts a brand's shows defend (EDIT UNIVERSE -> EDIT CHAMPIONSHIPS in the game):\n"
                     "# world, tag team, mid-card, women's. A custom show defends its base show's belts.\n";
  for (int b = 0; b < 2; ++b) {
    text += b ? "smackdown=" : "raw=";
    for (int s = 0; s < 4; ++s) {
      const int t = titles[size_t(b * 4 + s)];
      text += std::string(s ? "," : "") + (t == kNoTitle ? "NONE" : kTitleWords[t].key);
    }
    text += "\n";
  }
  for (const auto& [folder, own] : g_show_belts) {  // (the shows' own belts: kept as they are)
    text += "show:" + folder + "=";
    for (int s = 0; s < 4; ++s) text += std::string(s ? "," : "") + (own[size_t(s)] < 0 ? "-" : kTitleWords[own[size_t(s)]].key);
    text += "\n";
  }
  for (int title = 0; title < 14; ++title)
    if (!g_belt_names[size_t(title)].empty() && g_own_class[size_t(title)] >= 0) text += std::string("name:") + kTitleWords[title].key + "=" + g_belt_names[size_t(title)] + "\n";
  std::error_code ec;
  fs::create_directories(g_belts_file.parent_path(), ec);
  std::ofstream out(g_belts_file, std::ios::binary | std::ios::trunc);
  out << text;
}
}  // namespace

bool ExtraUniverseOption() { return REXCVAR_GET(extra_universe); }

int ExtraUniverseShowType(uint32_t day, int stock) {
  if (!On() || stock == 5) return -1;
  if (day == g_hold_day && g_hold_day) return -1;
  return PlanType(day);
}

void ExtraUniverseLoaded(uint8_t* base) {
  g_save_loaded = true;
  // Test aid SVR2011_TEST_UNIVERSE_DAY=<day> (EXTRA_UNIVERSE.md 47): the first loaded save's day set to it, once - to
  // reach a night far in the year without playing there. The game books a pay-per-view as the calendar reaches its
  // day, so set the day before (Survivor Series, 307: 305, SmackDown, then the night simulated). A month is 28 days,
  // its pay-per-view on day 27 of it.
  if (static const char* d = std::getenv("SVR2011_TEST_UNIVERSE_DAY"); d) {
    static bool done = false;
    if (uint8_t* p = Block(base); p && !done && Rd32(p + kDay) > 84) {
      done = true;
      REXLOG_INFO("[svr2011] extra universe: test - the save's day {} set to {}", Rd32(p + kDay), std::atoi(d));
      Wr32(p + kDay, uint32_t(std::atoi(d)));
    }
  }
  if (REXCVAR_GET(extra_universe)) {  // (the brackets of this save: before anything of ours changes the block)
    std::lock_guard lock(g_mutex);
    if (const uint8_t* p = Block(base)) TournamentsLoaded(Rd32(p + kDay), BlockHash(p));
  }
  if (!On()) return;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p) return;
  const uint32_t day = Rd32(p + kDay);
  // (this hook also runs without a new image, e.g. from the Save Data Manager: still on our custom show's day)
  if (g_stash.valid && g_stash.day == day && CustomAt(day)) return;
  g_stash = {};
  g_swapped = false;
  g_point_stash = {}, g_points_swapped = false;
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
    g_point_sets.clear();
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
  if (ShowOwnRankings(e->token)) PointsArrive(p, e->show);  // (the save has the base show's numbers)
  REXLOG_INFO("[svr2011] extra universe: save loaded on \"{}\" (day {}, kept in the save as day {})", e->show, real_day,
              file_day);
}

void ExtraUniverseForSave(uint8_t* base, bool before) {
  if (!before) g_reset_save_built = 1;
  if (!before && !g_plan_file.empty()) {  // (a RESET UNIVERSE saved: its marker goes - EXTRA_UNIVERSE.md 45)
    std::error_code ec;
    if (fs::remove(ResetMarker(g_plan_file.parent_path().parent_path()), ec))
      REXLOG_INFO("[svr2011] extra universe: RESET UNIVERSE saved - kept");
  }
  if (!On()) {  // (no week plan: nothing of the shows' to do, but the brackets go with this save too)
    if (before && REXCVAR_GET(extra_universe)) {
      std::lock_guard lock(g_mutex);
      if (const uint8_t* p = Block(base)) TournamentsSaved(Rd32(p + kDay), BlockHash(p));
    }
    return;
  }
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
    if (g_points_swapped) WritePoints(p, g_points_now), g_points_swapped = false;
    return;
  }
  const uint32_t day = Rd32(p + kDay);
  CheckNewUniverse(day);
  const Entry* e = CustomAt(day);
  if (!e || !g_stash.valid || g_stash.day != day) {
    WriteSide(day, day, "", BlockHash(p));
    TournamentsSaved(Rd32(p + kDay), BlockHash(p));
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
  if (g_point_stash.valid) {  // (the file gets the base show's rankings; the show's set goes into the side file)
    PointsKeep(p);
    g_points_now = ReadPoints(p);
    WritePoints(p, g_point_stash.base);
    g_points_swapped = true;
  }
  WriteSide(day, file_day, e->show, BlockHash(p));
  TournamentsSaved(Rd32(p + kDay), BlockHash(p));  // (the block as the file gets it: what a load will see)
}

// ---- the in-game editor (universe_edit.cpp)
namespace {
const char* StockToken(uint32_t day) {
  const int t = StockType(day % 7);  // (a plain weekday: never the pay-per-view's Sunday)
  return t == 1 ? "raw" : t == 2 ? "smackdown" : t == 4 ? "superstars" : "none";
}
}  // namespace

std::array<std::string, 7> ExtraUniversePlanTokens() {
  std::lock_guard lock(g_mutex);
  std::array<std::string, 7> out;
  for (uint32_t d = 0; d < 7; ++d) out[d] = g_plan_ok && g_plan[d].type >= 0 ? g_plan[d].token : StockToken(d);
  for (uint32_t d = 0; d < 7; ++d)  // (a stock show's line in any case: the plain word)
    if (g_plan_ok && g_plan[d].type >= 0 && g_plan[d].show.empty()) out[d] = g_plan[d].type == 1 ? "raw" : g_plan[d].type == 2 ? "smackdown" : g_plan[d].type == 4 ? "superstars" : "none";
  return out;
}

std::vector<std::string> ExtraUniverseChoices() {
  std::lock_guard lock(g_mutex);
  std::vector<std::string> out = {"none", "raw", "smackdown", "superstars"};
  for (const ShowMod& m : g_show_mods) out.push_back(m.folder);
  for (const Entry& e : g_plan)  // (a show written into the plan by hand, without a mod)
    if (g_plan_ok && !e.show.empty() && !FindShowMod(e.token) && std::find(out.begin(), out.end(), e.token) == out.end()) out.push_back(e.token);
  return out;
}

std::string ExtraUniverseChoiceName(const std::string& token) {
  std::lock_guard lock(g_mutex);
  if (token == "none") return "NO SHOW";
  if (token == "raw") return "RAW";
  if (token == "smackdown") return "SMACKDOWN";
  if (token == "superstars") return "SUPERSTARS";
  std::string name = token.substr(0, token.find(','));
  if (const ShowMod* m = FindShowMod(token)) name = m->name;
  for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
  return name;
}

namespace {
// The plan read again after the editor changed something. Today's show stays as it is until the calendar leaves it:
// its entry is taken at the next advance.
void RereadPlan(uint8_t* base) {
  uint8_t* p = Block(base);
  const uint32_t today = p ? Rd32(p + kDay) : 0;
  const bool had = g_plan_ok;
  const Entry keep = g_plan[today % 7];
  const int type_now = had ? PlanType(today) : StockType(today);
  ReadPlan();
  if (p && g_plan_ok && StockType(today) != 5) {
    Entry& e = g_plan[today % 7];
    const bool same = had ? e.type == keep.type && e.show == keep.show : (e.type < 0 ? StockType(today) : e.type) == type_now && e.show.empty();
    if (!same) {
      if (had) e = keep;
      else e = Entry{}, e.type = type_now, e.token = StockToken(today);
      g_plan_reload_at_advance = true;
    }
  }
}

fs::path ShowsDir() {
  if (const char* test = std::getenv("SVR2011_TEST_EXTRA_SHOWS")) return test;
  return rex::filesystem::GetExecutableFolder() / "Mods" / "Shows";
}

// ---- the shows' matches (EDIT SHOWS): Saves\.universe\extra_matches.txt, a line a show -
// <raw | smackdown | superstars | ppv | show:<folder>>=<pay-per-view | monthly | biweekly | weekly>,<game | shown | none>[,<matches>]
// [,own-rankings][,no-scenes]
struct MatchSet {
  int titles = 0, contenders = 0, matches = 0;
  int own_rankings = 0;  // (a custom show: 1 = its own set of ranking points; the line's last word "own-rankings")
  int no_scenes = 0;     // (CUTSCENES OFF: the word "no-scenes" - EXTRA_UNIVERSE.md 43; missing = the game's own)
};
std::map<std::string, MatchSet> g_matches;
bool g_matches_read = false;
std::string g_third_show = "superstars";
// (49, 6b: extra_brands.txt - the shows that are brands of their own, and their members)
std::vector<std::string> g_brand_shows;
std::map<int, std::string> g_brand_member;
bool g_brands_read = false;
std::atomic<uint32_t> g_third_recast_day{~0u};  // (the day the third brand's card was re-cast: its cutscenes off)  // (the line "third-brand=": off | superstars | show:<folder> - EXTRA_UNIVERSE.md 49)
std::atomic<bool> g_teams_last{false};  // (the file's line "tag-teams=last": the game breaks no team up - item 8)
// Brand-exclusive pay-per-views (EXTRA_UNIVERSE.md 37): the file's line "ppv-brands=" - twelve words, a month each
// (the month of the day counter, 28 days a month): both, raw, smackdown or show:<folder> (the show's base brand).
std::array<std::string, 12> g_ppv_brand;  // ("" both)
// An event's typed name (CREATE PAY-PER-VIEW): the file's lines "ppv-name-<month>=<text>". The game writes an event's
// name as one private-use character its font draws as the logo, in 36 strings - "<logo> TONIGHT" 27103-27114 (months
// 3-11, then 0-2), "<logo> THIS SUNDAY" 27120-27131 and "<logo> %d WEEKS AWAY" 27220-27231 (both from month 3 on):
// a named event's strings are the name and the same words, kept as game strings in guest memory.
std::array<std::string, 12> g_ppv_name;
std::array<std::array<uint32_t, 3>, 12> g_ppv_text{};
std::atomic<bool> g_ppv_named{false};  // (any name at all: the string lookup's quick way out)
void MakePpvTexts() {
  static const char* const kWords[3] = {" TONIGHT", " THIS SUNDAY", " %d WEEKS AWAY"};
  bool any = false;
  for (size_t m = 0; m < 12; ++m)
    for (size_t k = 0; k < 3; ++k) {
      g_ppv_text[m][k] = 0;
      if (g_ppv_name[m].empty() || !g_memory) continue;
      const std::string text = g_ppv_name[m] + kWords[k];
      const uint32_t at = g_memory->SystemHeapAlloc(uint32_t(text.size() + 1));  // (a few bytes a change of name, never freed: the game may hold the old one)
      if (!at) continue;
      std::memcpy(g_memory->TranslateVirtual<char*>(at), text.c_str(), text.size() + 1);
      g_ppv_text[m][k] = at;
      any = true;
    }
  g_ppv_named = any;
}
uint32_t Month(uint32_t day) { return (day / 28) % 12; }
int EventBrand(uint32_t month) {  // (0 both, 1 RAW, 2 SmackDown)
  const std::string& w = g_ppv_brand[month % 12];
  if (w == "raw") return 1;
  if (w == "smackdown") return 2;
  if (w.rfind("show:", 0) == 0)
    if (const ShowMod* m = FindShowMod(w.substr(5))) return m->base == 1 || m->base == 2 ? m->base : 0;
  return 0;
}
// A superstar's brand in Universe: the roster record's +17 - 0 RAW, 1 SmackDown (superstar_mods.cpp). 1 / 2, 0 other.
int BrandOf(uint8_t* base, int id) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32;
  const uint32_t index = RosterIndex(base, uint32_t(id));
  if (id < 0 || id >= 0x200 || index >= 512) return 0;
  const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
  if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != uint32_t(id)) return 0;
  return r[17] == 0 ? 1 : r[17] == 1 ? 2 : 0;
}
// Two superstars of one tag team (the save's team table: 70 records of 270 bytes at save + 0xF5C8 - a count, five
// ids, 512 none): our one-on-one matches by ranking never put a team's members against each other.
bool TeamMates(uint8_t* base, int a, int b) {
  const uint32_t save = Rd32(base + kSavePtr);
  for (uint32_t t = 0; save && a != b && t < 70; ++t) {
    const uint8_t* r = base + save + 0xF5C8 + t * 270;
    bool has_a = false, has_b = false;
    for (int m = 0; m < 5; ++m) {
      const int id = int(r[2 + m * 2] << 8 | r[3 + m * 2]);
      has_a |= id == a, has_b |= id == b;
    }
    if (has_a && has_b) return true;
  }
  return false;
}
const char* const kTitleWord[4] = {"pay-per-view", "monthly", "biweekly", "weekly"};
const char* const kContenderWord[3] = {"game", "shown", "none"};
fs::path MatchesFile() { return g_belts_file.parent_path() / "extra_matches.txt"; }
void ReadMatches() {
  g_matches_read = true;
  g_matches.clear();
  g_teams_last = false;
  g_third_show = "superstars";
  g_ppv_brand = {};
  g_ppv_name = {};
  struct Texts {  // (the names' game strings: made once the file is read)
    ~Texts() { MakePpvTexts(); }
  } texts;
  std::ifstream in(MatchesFile());
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (Lower(line) == "tag-teams=last") {
      g_teams_last = true;
      continue;
    }
    if (Lower(line).rfind("third-brand=", 0) == 0) {
      const std::string w = Trim(line.substr(12)), low = Lower(w);
      g_third_show = low == "off" || low == "superstars" ? low : low.rfind("show:", 0) == 0 && w.size() > 5 ? "show:" + w.substr(5) : std::string("superstars");
      continue;
    }
    if (Lower(line).rfind("ppv-name-", 0) == 0) {
      const size_t eq = line.find('=');
      const int m = std::atoi(line.c_str() + 9);
      if (eq != std::string::npos && m >= 0 && m < 12) g_ppv_name[size_t(m)] = Trim(line.substr(eq + 1)).substr(0, 24);
      continue;
    }
    if (Lower(line).rfind("ppv-brands=", 0) == 0) {
      size_t at = 11;
      for (int m = 0; m < 12 && at <= line.size(); ++m) {
        const size_t c = line.find(',', at);
        const std::string w = Trim(line.substr(at, c == std::string::npos ? c : c - at));
        const std::string low = Lower(w);
        g_ppv_brand[size_t(m)] = low == "raw" || low == "smackdown" || low == "ecw" ? low : low.rfind("show:", 0) == 0 ? "show:" + w.substr(5) : std::string();
        if (c == std::string::npos) break;
        at = c + 1;
      }
      continue;
    }
    const size_t eq = line.find('='), comma = line.find(',', eq == std::string::npos ? 0 : eq);
    if (line.empty() || line[0] == '#' || eq == std::string::npos || comma == std::string::npos) continue;
    const std::string a = Lower(Trim(line.substr(eq + 1, comma - eq - 1)));
    std::string rest = Lower(Trim(line.substr(comma + 1)));
    MatchSet m;
    if (const size_t off = rest.find(",no-scenes"); off != std::string::npos) m.no_scenes = 1, rest.erase(off, 10);
    if (const size_t own = rest.find(",own-rankings"); own != std::string::npos) m.own_rankings = 1, rest.erase(own);
    const std::string b = rest;
    for (int i = 0; i < 4; ++i)
      if (a == kTitleWord[i]) m.titles = i;
    std::string b2 = b;
    if (const size_t c2 = b.find(','); c2 != std::string::npos) {
      b2 = Trim(b.substr(0, c2));
      m.matches = std::clamp(std::atoi(b.c_str() + c2 + 1), 0, 24);
    }
    for (int i = 0; i < 3; ++i)
      if (b2 == kContenderWord[i]) m.contenders = i;
    g_matches[Trim(line.substr(0, eq))] = m;
  }
}
MatchSet MatchesOf(const std::string& key) {
  if (!g_matches_read) ReadMatches();
  const auto it = g_matches.find(key);
  return it == g_matches.end() ? MatchSet{} : it->second;
}
bool ShowOwnRankings(const std::string& token) { return MatchesOf("show:" + token).own_rankings != 0; }
void WriteMatches();
}  // namespace

bool ExtraUniverseTeamsLast() {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  return g_teams_last;
}
void ExtraUniverseSetTeamsLast(bool last) {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  g_teams_last = last;
  WriteMatches();
  REXLOG_INFO("[svr2011] extra universe: tag teams - {} (written by the editor)", last ? "last" : "as the game decides");
}

namespace {
fs::path BrandsFile() { return MatchesFile().parent_path() / "extra_brands.txt"; }
void ReadBrands() {
  g_brands_read = true;
  g_brand_shows.clear(), g_brand_member.clear();
  std::ifstream in(BrandsFile());
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (line.rfind("show=", 0) == 0 && line.size() > 5) g_brand_shows.push_back(line.substr(5));
    else if (line.rfind("member=", 0) == 0) {
      const size_t c = line.find(',');
      const int id = std::atoi(line.c_str() + 7);
      if (c != std::string::npos && id > 0 && id < 0x200 && c + 1 < line.size()) g_brand_member[id] = line.substr(c + 1);
    }
  }
}
void WriteBrands() {
  std::error_code ec;
  fs::create_directories(BrandsFile().parent_path(), ec);
  std::ofstream out(BrandsFile(), std::ios::binary | std::ios::trunc);
  out << "# Extra Universe Mode - custom shows as brands (EDIT SHOW's BRAND row, EDIT BRANDS). show=<folder>: its own brand;\n"
         "# member=<id>,<folder>: a member (the roster's +17 is 2, as ECW's). Without Extra Universe nobody books them:\n"
         "# EDIT BRANDS' X on the brand's card (RELEASE) sends them back to RAW / SmackDown.\n";
  for (const std::string& f : g_brand_shows) out << "show=" << f << "\n";
  for (const auto& [id, f] : g_brand_member) out << "member=" << id << "," << f << "\n";
}
}  // namespace
std::vector<std::string> ExtraUniverseBrandShows() {
  std::lock_guard lock(g_mutex);
  if (!g_brands_read) ReadBrands();
  return g_brand_shows;
}
void ExtraUniverseSetBrandShow(const std::string& folder, bool own) {
  std::lock_guard lock(g_mutex);
  if (!g_brands_read) ReadBrands();
  const auto it = std::find(g_brand_shows.begin(), g_brand_shows.end(), folder);
  if (own == (it != g_brand_shows.end())) return;
  if (own) g_brand_shows.push_back(folder);
  else g_brand_shows.erase(it);
  WriteBrands();
  REXLOG_INFO("[svr2011] extra universe: show {} - {} (written by the editor)", folder, own ? "its own brand" : "the base show's brand");
}
void ExtraUniverseSetBrandFolder(int id, const std::string& folder) {
  std::lock_guard lock(g_mutex);
  if (!g_brands_read) ReadBrands();
  if (folder.empty()) g_brand_member.erase(id);
  else g_brand_member[id] = folder;
  WriteBrands();
}
int ExtraUniverseReleaseBrand(uint8_t* base, const std::string& folder) {
  int base_brand = -1;  // (a custom show's base: RAW 0 / SmackDown 1; -1 by turns)
  if (!folder.empty())
    for (const ExtraShow& sh : ExtraUniverseShows())
      if (sh.folder == folder) base_brand = sh.base == 1 ? 0 : sh.base == 2 ? 1 : -1;
  std::vector<int> ids;
  {
    std::lock_guard lock(g_mutex);
    if (!g_brands_read) ReadBrands();
    constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32;
    for (uint32_t id = 1; id < 0x200; ++id) {
      const uint32_t index = RosterIndex(base, id);
      if (index >= 512) continue;
      const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
      if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != id || r[17] != 2) continue;
      const auto it = g_brand_member.find(int(id));
      if (folder.empty() ? it == g_brand_member.end() : (it != g_brand_member.end() && it->second == folder)) ids.push_back(int(id));
    }
    for (const int id : ids) g_brand_member.erase(id);
    if (!folder.empty()) WriteBrands();
  }
  int turn = 0;
  for (const int id : ids) ExtraUniverseSetBrand(base, id, base_brand >= 0 ? base_brand : (turn++ % 2));
  REXLOG_INFO("[svr2011] extra universe: brand {} released - {} members back to {}", folder.empty() ? std::string("ECW") : folder, ids.size(),
              base_brand == 0 ? "RAW" : base_brand == 1 ? "SmackDown" : "RAW and SmackDown by turns");
  return int(ids.size());
}

std::string ExtraUniverseShowPictureName(const std::string& folder) {
  std::lock_guard lock(g_mutex);
  for (const Entry& e : g_plan)
    if (e.carrier >= 0 && e.token == folder) return kCarriers[e.carrier].name;
  return std::string();
}

std::string ExtraUniverseThirdBrandShow() {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  return g_third_show;
}
void ExtraUniverseSetThirdBrandShow(const std::string& show) {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  g_third_show = show;
  WriteMatches();
  REXLOG_INFO("[svr2011] extra universe: the third brand's show - {} (written by the editor)", show);
}

std::array<std::string, 12> ExtraUniversePpvBrands() {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  return g_ppv_brand;
}
void ExtraUniverseSetPpvBrands(const std::array<std::string, 12>& brands) {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  g_ppv_brand = brands;
  WriteMatches();
  std::string all;
  for (const std::string& w : g_ppv_brand) all += (all.empty() ? "" : ",") + (w.empty() ? std::string("both") : w);
  REXLOG_INFO("[svr2011] extra universe: pay-per-view brands - {} (written by the editor)", all);
}

std::array<std::string, 12> ExtraUniversePpvNames() {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  return g_ppv_name;
}
void ExtraUniverseSetPpvNames(const std::array<std::string, 12>& names) {
  std::lock_guard lock(g_mutex);
  if (!g_matches_read) ReadMatches();
  for (size_t m = 0; m < 12; ++m) {
    std::string n = Trim(names[m]).substr(0, 24);
    for (char& ch : n) ch = ch == '%' || static_cast<unsigned char>(ch) < 0x20 ? ' ' : char(std::toupper(static_cast<unsigned char>(ch)));
    if (n != g_ppv_name[m]) REXLOG_INFO("[svr2011] extra universe: pay-per-view of month {} - {} (written by the editor)", m, n.empty() ? std::string("the game's own name") : "named \"" + n + "\"");
    g_ppv_name[m] = n;
  }
  MakePpvTexts();
  WriteMatches();
}

// (for the advance hook: the day's month's event brand - the lock held; a title's contender row in the save)
int ExtraUniverseEventBrand(uint32_t day) {
  if (!g_matches_read) ReadMatches();
  return EventBrand(Month(day));
}
// A title's row among the eight contender rows, as the game finds it (sub_825B6B68, read from the code): the title's
// place among the titles 0-13 that are "one of Universe's" - with EDIT CHAMPIONSHIPS' own belts those are the titles
// in our table, so the rows move with the table - and row 7 for the second contender of title 12 alone; any other
// tag team title has one row (its second slot is the first again: the game's own doing). -1: none.
int ContenderRowIndex(int title, int slot) {
  if (title < 0 || title > 13) return -1;
  if (title == 12 && slot == 1) return 7;
  if (slot != 0) return -1;
  auto in_universe = [](int t) {  // (the brands' titles only: a show's own belt has rows of its own)
    if (!g_belts_own) return t == 0 || t == 1 || t == 4 || t == 5 || t == 7 || t == 11 || t == 12;
    for (size_t i = 0; i < 8; ++i)
      if (g_belts[i] == t) return true;
    return false;
  };
  if (!in_universe(title)) return -1;
  int row = 0;
  for (int t = 0; t < title; ++t) row += in_universe(t);
  return row < 8 ? row : -1;
}
uint8_t* ExtraUniverseContenderRow(uint8_t* base, int title, int slot) {
  if (title >= 0 && title <= 13 && g_own_class[size_t(title)] >= 0) {  // (a show's own belt)
    const uint32_t at = ExtraUniverseOwnRow(0, title, uint32_t(slot));
    return at ? base + at : nullptr;
  }
  uint8_t* p = Block(base);
  const int row = ContenderRowIndex(title, slot);
  return p && row >= 0 ? p + 20776 + uint32_t(row) * 4 : nullptr;
}
int ContenderId(uint8_t* base, int title, int slot) {  // (0x200: none)
  const uint8_t* q = ExtraUniverseContenderRow(base, title, slot);
  return q ? q[0] << 8 | q[1] : 0x200;
}

namespace {
void WriteMatches() {
  std::error_code ec;
  fs::create_directories(MatchesFile().parent_path(), ec);
  std::ofstream out(MatchesFile(), std::ios::binary | std::ios::trunc);
  out << "# Extra Universe Mode - title matches and #1 contender matches of each show (EDIT UNIVERSE -> EDIT SHOWS in the game):\n"
         "# <show>=<pay-per-view | monthly | biweekly | weekly>,<game | shown | none>[,<matches a show>]. A show left out is as the game makes it.\n";
  if (g_teams_last) out << "tag-teams=last\n";
  if (g_third_show != "superstars") out << "third-brand=" << g_third_show << "\n";  // (the third brand's show - EDIT BRANDS)
  if (std::any_of(g_ppv_brand.begin(), g_ppv_brand.end(), [](const std::string& w) { return !w.empty(); })) {
    out << "ppv-brands=";  // (a month each: both | raw | smackdown | show:<folder>)
    for (int m = 0; m < 12; ++m) out << (m ? "," : "") << (g_ppv_brand[size_t(m)].empty() ? "both" : g_ppv_brand[size_t(m)]);
    out << "\n";
  }
  for (int m = 0; m < 12; ++m)
    if (!g_ppv_name[size_t(m)].empty()) out << "ppv-name-" << m << "=" << g_ppv_name[size_t(m)] << "\n";
  for (const auto& [key, m] : g_matches)
    if (m.titles || m.contenders || m.matches || m.own_rankings || m.no_scenes) {
      out << key << "=" << kTitleWord[m.titles & 3] << "," << kContenderWord[m.contenders % 3];
      if (m.matches) out << "," << m.matches;
      if (m.own_rankings) out << ",own-rankings";
      if (m.no_scenes) out << ",no-scenes";
      out << "\n";
    }
}
}  // namespace

std::vector<ExtraShow> ExtraUniverseShows() {
  std::lock_guard lock(g_mutex);
  std::vector<ExtraShow> out;
  static const char* const kStock[4][2] = {{"raw", "RAW"}, {"smackdown", "SMACKDOWN"}, {"superstars", "SUPERSTARS"}, {"ppv", "PAY-PER-VIEW"}};
  static const int kStockBase[4] = {1, 2, 4, 1};
  static const int stock_shows = 4;  // (the PAY-PER-VIEW entry: its MATCHES row only, 7 or 8)
  for (int i = 0; i < stock_shows; ++i) {
    ExtraShow s;
    s.stock = kStock[i][0], s.name = kStock[i][1], s.base = kStockBase[i];
    const MatchSet m = MatchesOf(s.stock);
    s.title_matches = m.titles, s.contenders = m.contenders, s.matches = m.matches, s.no_scenes = m.no_scenes != 0;
    out.push_back(s);
  }
  for (const ShowMod& m : g_show_mods) {
    ExtraShow s;
    s.folder = m.folder, s.name = m.name, s.arena_mod = m.arena_mod, s.base = m.base, s.arena = m.arena;
    s.look = m.look.empty() ? "own" : m.look;
    const MatchSet ms = MatchesOf("show:" + s.folder);
    s.title_matches = ms.titles, s.contenders = ms.contenders, s.matches = ms.matches;
    s.own_rankings = ms.own_rankings != 0, s.no_scenes = ms.no_scenes != 0;
    s.referee = m.referee, s.ring_announcer = m.ring_announcer;
    out.push_back(s);
  }
  return out;
}

std::vector<ExtraLook> ExtraUniverseLooks(const std::string& folder) {
  std::lock_guard lock(g_mutex);
  std::vector<ExtraLook> out;
  out.push_back({"own", "ITS OWN"});
  for (const ShowMod& m : g_show_mods)
    if (m.folder != folder && (!m.own_logo.empty() || !m.own_banner.empty() || !m.own_calendar.empty())) out.push_back({"show:" + Lower(m.folder), m.name});
  // (the game's own shows - not the show's base: that is ITS OWN. Their pictures are copied the first time the game
  // shows them, so a show not seen yet says so)
  int base = 0;
  for (const ShowMod& m : g_show_mods)
    if (m.folder == folder) base = m.base;
  static const char* const kName[5] = {"", "RAW", "SMACKDOWN", "", "SUPERSTARS"};
  for (const int b : {1, 2, 4}) {
    if (b == base) continue;
    bool copied = false;
    for (const BasePictures& p : kBasePictures)
      if (p.base == b) copied = !StockPicture(b, 0, p.logo.front()).empty() || !StockPicture(b, 1, p.banner.front()).empty();
    out.push_back({std::string("stock:") + StockKey(b), copied ? std::string(kName[b]) : std::string(kName[b]) + " (SEEN ONCE FIRST)"});
  }
  for (int slot = 1; slot <= 200; ++slot) {  // (the used Paint Tool images: a look at each slot's used flag)
    std::vector<uint8_t> pixels;
    if (ReadPaintSlot(slot, &pixels)) out.push_back({"paint:" + std::to_string(slot), "PAINT TOOL " + std::to_string(slot)});
  }
  return out;
}

const char* ExtraUniverseArenaName(int arena) {
  static const char* const kArena[19] = {"SMACKDOWN", "RAW", "ECW", "TRIBUTE TO THE TROOPS", "SUMMERSLAM", "BREAKING POINT", "HELL IN A CELL",
                                         "SURVIVOR SERIES", "TLC", "ROYAL RUMBLE", "ELIMINATION CHAMBER", "WRESTLEMANIA XXVI", "BACKLASH",
                                         "JUDGMENT DAY", "NIGHT OF CHAMPIONS", "THE BASH", "EXTREME RULES", "SUPERSTARS", "BRAGGING RIGHTS"};
  return arena >= 0 && arena < 19 ? kArena[arena] : "THE BASE SHOW'S";
}

std::string ExtraUniverseArenaModName(const std::string& folder) {
  const fs::path dir = rex::filesystem::GetExecutableFolder() / "Mods" / "Arenas" / folder;
  std::error_code ec;
  if (folder.empty() || folder.find_first_of("/\\") != std::string::npos || !fs::exists(dir / "manifest.txt", ec) ||
      fs::exists(dir / "disabled", ec))
    return folder + " (NOT INSTALLED)";
  std::ifstream in(dir / "manifest.txt", std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF) line.erase(0, 3);
    line = Trim(line);
    if (Lower(line.substr(0, 5)) == "name=" && !Trim(line.substr(5)).empty()) return Trim(line.substr(5)).substr(0, 40);
  }
  return folder;
}

void ExtraUniverseSetShow(uint8_t* base, const ExtraShow& show) {
  std::lock_guard lock(g_mutex);
  {  // the show's matches: our own file, for the game's shows too
    const std::string key = show.stock.empty() ? "show:" + show.folder : show.stock;
    const MatchSet was = MatchesOf(key);
    const int own = show.stock.empty() && show.own_rankings ? 1 : 0;
    if (was.titles != show.title_matches || was.contenders != show.contenders || was.matches != show.matches || was.own_rankings != own ||
        was.no_scenes != int(show.no_scenes)) {
      g_matches[key] = MatchSet{std::clamp(show.title_matches, 0, 3), std::clamp(show.contenders, 0, 2), std::clamp(show.matches, 0, 24), own,
                                show.no_scenes ? 1 : 0};
      WriteMatches();
      REXLOG_INFO("[svr2011] extra universe: {} - title matches {}, #1 contender matches {}, cutscenes {} (written by the editor)", key,
                  kTitleWord[show.title_matches & 3], kContenderWord[show.contenders % 3], show.no_scenes ? "off" : "the game's own");
    }
  }
  if (show.folder.empty() || show.folder.find_first_of("/\\.") != std::string::npos) return;
  const fs::path file = ShowsDir() / show.folder / "manifest.txt";
  // the manifest's other lines stay as they are
  std::vector<std::string> lines;
  {
    std::ifstream in(file, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const size_t eq = line.find('=');
      const std::string key = eq == std::string::npos ? std::string() : Lower(Trim(line.substr(0, eq)));
      if (key != "base" && key != "arena" && key != "arena_mod" && key != "name" && key != "look" && key != "referee" && key != "ring_announcer")
        lines.push_back(line);
    }
  }
  if (lines.empty()) return;  // (no manifest: not ours to make)
  lines.push_back("name=" + show.name);
  lines.push_back(std::string("base=") + (show.base == 2 ? "smackdown" : show.base == 4 ? "superstars" : "raw"));
  if (show.arena >= 0 && show.arena <= 29) lines.push_back("arena=" + std::to_string(show.arena));
  if (!show.arena_mod.empty()) lines.push_back("arena_mod=" + show.arena_mod);
  if (!show.look.empty() && show.look != "own" && show.look.find_first_of("\r\n") == std::string::npos) lines.push_back("look=" + show.look);
  if (!show.referee.empty() && show.referee.find_first_of("\r\n") == std::string::npos) lines.push_back("referee=" + show.referee);
  if (!show.ring_announcer.empty() && show.ring_announcer.find_first_of("\r\n") == std::string::npos) lines.push_back("ring_announcer=" + show.ring_announcer);
  {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    for (const std::string& l : lines) out << l << "\n";
  }
  RereadPlan(base);
  REXLOG_INFO("[svr2011] extra universe: show mod {} written by the editor (base {}, arena {}, arena mod '{}')", show.folder, show.base,
              show.arena, show.arena_mod);
}

std::string ExtraUniverseNewShow(uint8_t* base, const std::string& name) {
  std::lock_guard lock(g_mutex);
  if (NoMods() || name.empty()) return {};
  // the folder: the name in small letters, digits and _ ; a number added when taken
  std::string stem;
  for (const char ch : name) {
    const unsigned char u = static_cast<unsigned char>(ch);
    if (std::isalnum(u)) stem.push_back(char(std::tolower(u)));
    else if (!stem.empty() && stem.back() != '_') stem.push_back('_');
  }
  while (!stem.empty() && stem.back() == '_') stem.pop_back();
  if (stem.empty()) stem = "my_show";
  // (a line of the manifest ends at a line break, and '=' and ',' have their meaning in the plan's lines)
  std::string shown;
  for (const char ch : name) shown.push_back(ch == '\n' || ch == '\r' || ch == ',' ? ' ' : ch);
  std::error_code ec;
  for (int n = 1; n < 100; ++n) {
    const std::string folder = n == 1 ? stem : stem + "_" + std::to_string(n);
    const fs::path dir = ShowsDir() / folder;
    if (fs::exists(dir, ec)) continue;
    fs::create_directories(dir, ec);
    if (ec) return {};
    {
      std::ofstream out(dir / "manifest.txt", std::ios::binary | std::ios::trunc);
      out << "type=show\nname=" << shown << "\nbase=raw\n";
    }
    RereadPlan(base);
    REXLOG_INFO("[svr2011] extra universe: show mod {} made by the editor", folder);
    return folder;
  }
  return {};
}

int ExtraUniverseShowDay(const std::string& folder) {
  const std::array<std::string, 7> tokens = ExtraUniversePlanTokens();
  for (int d = 0; d < 7; ++d)
    if (tokens[size_t(d)] == folder) return d;
  return -1;
}

void ExtraUniverseSetShowDay(uint8_t* base, const std::string& folder, int day) {
  std::array<std::string, 7> tokens = ExtraUniversePlanTokens();
  for (uint32_t d = 0; d < 7; ++d)
    if (tokens[d] == folder) tokens[d] = StockToken(d);
  if (day >= 0 && day < 7) tokens[size_t(day)] = folder;
  ExtraUniverseSetPlan(base, tokens);
}

bool ExtraUniverseRemoveShow(uint8_t* base, const std::string& folder) {
  if (folder.empty() || folder[0] == '.' || folder.find_first_of("/\\:") != std::string::npos) return false;
  ExtraUniverseReleaseBrand(base, folder);  // (49: a brand show's members back to its base brand)
  ExtraUniverseSetBrandShow(folder, false);
  ExtraUniverseSetShowDay(base, folder, -1);  // (its day back to the game's own show)
  std::lock_guard lock(g_mutex);
  std::error_code ec;
  const fs::path from = ShowsDir() / folder, aside = ShowsDir() / ".removed";
  if (!fs::exists(from / "manifest.txt", ec)) return false;
  fs::create_directories(aside, ec);
  // (put aside, not erased: a show made in the Mod Maker has its pictures in the folder)
  fs::path to = aside / folder;
  for (int n = 2; fs::exists(to, ec) && n < 1000; ++n) to = aside / (folder + "_" + std::to_string(n));
  fs::rename(from, to, ec);
  if (ec) {
    REXLOG_WARN("[svr2011] extra universe: show mod {} could not be put aside ({})", folder, ec.message());
    return false;
  }
  RereadPlan(base);
  REXLOG_INFO("[svr2011] extra universe: show mod {} deleted in the game (now {})", folder, to.string());
  return true;
}

void ExtraUniverseSetPlan(uint8_t* base, const std::array<std::string, 7>& tokens) {
  std::lock_guard lock(g_mutex);
  static const char* kDays[7] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
  std::string text = "# Extra Universe Mode - the week plan (EDIT UNIVERSE -> EDIT SCHEDULE in the game, or the launcher).\n"
                     "# A day left out keeps its stock show.\n";
  for (uint32_t d = 0; d < 7; ++d)
    if (tokens[d] != StockToken(d)) text += std::string(kDays[d]) + "=" + tokens[d] + "\n";
  std::error_code ec;
  fs::create_directories(g_plan_file.parent_path(), ec);
  {
    std::ofstream out(g_plan_file, std::ios::binary | std::ios::trunc);
    out << text;
  }
  RereadPlan(base);
  REXLOG_INFO("[svr2011] extra universe: the plan written by the editor ({})", g_plan_file.string());
}

bool ExtraUniverseReset(uint8_t* base, void* guest_context, std::string* note) {
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p || g_default_block.size() != kBlockSize || !guest_context || g_plan_file.empty()) {
    if (note) *note = "THE UNIVERSE ISN'T READY";
    return false;
  }
  // 1. the backup (EXTRA_UNIVERSE.md 45): the save file and Saves\.universe as they are on disk, in
  // <user data>\Backups\UniverseReset\<date-time>. Failed: nothing is reset.
  const fs::path saves = g_plan_file.parent_path().parent_path(), side = saves / ".universe";
  const std::time_t now = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &now);
#else
  localtime_r(&now, &tm);
#endif
  char when[32];
  std::strftime(when, sizeof when, "%Y%m%d-%H%M%S", &tm);
  const fs::path backup = saves.parent_path() / "Backups" / "UniverseReset" / when;
  std::error_code ec;
  fs::create_directories(backup / "setup", ec);
  if (!ec && fs::exists(saves / "SaveData.dat")) fs::copy_file(saves / "SaveData.dat", backup / "SaveData.dat", fs::copy_options::overwrite_existing, ec);
  if (!ec && fs::exists(side)) fs::copy(side, backup / "universe", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
  if (ec) {
    REXLOG_WARN("[svr2011] extra universe: RESET UNIVERSE - the backup failed ({}): nothing reset", ec.message());
    if (note) *note = "THE BACKUP FAILED - NOTHING RESET";
    return false;
  }
  // 2. the set-up files into the backup (the week plan, the belts, the matches, divisions, tournaments and rivalries,
  // the side sections); the marker says so. Show mods' own files (Mods\Shows) are not touched: only their day in
  // the week plan goes.
  std::vector<std::string> moved;
  for (const char* name : kSetupFiles) {
    if (!fs::exists(side / name, ec)) continue;
    if (!MoveFile(side / name, backup / "setup" / name)) {
      for (const std::string& m : moved) MoveFile(backup / "setup" / m, side / m);  // (put back: nothing reset)
      REXLOG_WARN("[svr2011] extra universe: RESET UNIVERSE - {} could not be put aside: nothing reset", name);
      if (note) *note = "A FILE COULD NOT BE MOVED - NOTHING RESET";
      return false;
    }
    moved.push_back(name);
  }
  {
    std::ofstream out(ResetMarker(saves), std::ios::trunc);
    out << "# RESET UNIVERSE not saved yet: at the next start, an unchanged SaveData.dat gets the set-up back\n"
        << "backup " << backup.string() << "\nsave " << SaveStamp(saves / "SaveData.dat") << "\n";
  }
  // 3. the Universe as at the start: the game's own reset sub_825A6798 (the Universe block only). Not our day-84 copy
  // of the block: that one is taken before a save's created superstars load, so their empty places came back into
  // Universe and were booked (DEFAULT vs EDGE - seen 1 December). Then the Royal Rumble's winner none (the game's
  // reset keeps it) and the champions the game's own, sub_828BD6C8 per title (the block holds no champions). Both
  // found by BryanCisf for his Universe mod. Our set-up as with no files.
  const uint32_t was = Rd32(p + kDay);
  {
    PPCContext& c = *static_cast<PPCContext*>(guest_context);
    const PPCContext keep = c;
    c.r1.u64 = keep.r1.u64 - 2048;
    sub_825A6798(c, base);
    c = keep;
    p[20750] = 0x02, p[20751] = 0x00;
    // the stock tag teams back (the table as at start) and the relationships the game set at start, through its
    // own loader again; the save to come (its own path): the game's "save needed" mark G + 3040, set by its setter
    // sub_825A63F0(G, 1) - the hub's B (left below by the page) then saves as after a played night. All three as
    // BryanCisf's mod (the teams, the loader) or found for this (the mark).
    // (a record is a team's identity - the count and its five members before +0x50, its name from +0x50, a C string
    // of up to 48 - then bytes that differ between the start-up table and any loaded save's in empty records too:
    // what follows the name's end and much of +128..+269 - not the team. Only a record whose identity differs is put
    // back, its first 128 bytes; the rest stays as it is. Seen 1 December.)
    int teams_changed = -1;
    if (const uint32_t save = Rd32(base + kSavePtr); save && g_default_teams.size() == 70 * 270) {
      teams_changed = 0;
      for (uint32_t t = 0; t < 70; ++t) {
        uint8_t* r = base + save + 0xF5C8 + t * 270;
        const uint8_t* z = g_default_teams.data() + t * 270;
        const size_t rn = strnlen(reinterpret_cast<const char*>(r + 0x50), 48), zn = strnlen(reinterpret_cast<const char*>(z + 0x50), 48);
        if (!std::memcmp(r, z, 0x50) && rn == zn && !std::memcmp(r + 0x50, z + 0x50, rn)) continue;
        std::memcpy(r, z, 128);
        ++teams_changed;
      }
    }
    std::vector<uint8_t> rel;
    {
      std::lock_guard rl(g_rel_mutex);
      rel = g_default_relationships;
    }
    if (!rel.empty() && g_memory) {
      if (const uint32_t in = g_memory->SystemHeapAlloc(uint32_t(rel.size()))) {
        std::memcpy(base + in, rel.data(), rel.size());
        c = keep;
        c.r1.u64 = keep.r1.u64 - 2048;
        c.r3.u64 = in, c.r4.u64 = rel.size();
        sub_825A66F8(c, base);
        g_memory->SystemHeapFree(in);
      }
    }
    if (const uint32_t g = Rd32(base + 0x82EC4B50u)) {
      c = keep;
      c.r1.u64 = keep.r1.u64 - 2048;
      c.r3.u64 = g, c.r4.u64 = 1;
      sub_825A63F0(c, base);
    }
    REXLOG_INFO("[svr2011] extra universe: RESET UNIVERSE - stock teams {} ({} put back), relationships {}, the game's save asked for",
                g_default_teams.size() == 70 * 270 ? "back" : "NOT KEPT", teams_changed, rel.empty() ? "NOT KEPT" : "back");
    for (uint64_t title = 0; title < 14; ++title) {
      c = keep;
      c.r1.u64 = keep.r1.u64 - 2048;
      c.r3.u64 = title;
      sub_828BD6C8(c, base);
    }
    c = keep;
  }
  ForgetSetup();
  g_matches_read = false;
  ReadBelts();
  ReadPlan();
  for (Show& s : g_shows) s.has = {}, s.cards = {};
  g_stash = {};
  g_point_sets.clear(), g_point_stash = {}, g_points_swapped = false;
  ClearTournaments();
  g_variant_on = false;
  g_swapped = false;
  g_last_day = 84;
  g_plan_reload_at_advance = false;
  g_hold_day = g_plan_ok && PlanType(84) == 0 ? 84 : 0;  // (the first Monday keeps its RAW when the plan has none there)
  REXLOG_INFO("[svr2011] extra universe: RESET UNIVERSE - the calendar, rankings, rivalries, cards, champions and the set-up as at the start (it was day {}); backup {} ({} set-up files in it)",
              was, backup.string(), moved.size());
  if (note) *note = std::string("BACKUP: ") + when;
  return true;
}

uint32_t ExtraUniverseString(uint8_t* base, uint32_t id) {
  if (id < 27100 || id > 27231) return 0;
  if (id >= 27103) {  // (a named pay-per-view's lines: the option alone, no week plan needed)
    if (!REXCVAR_GET(extra_universe)) return 0;
    {
      std::lock_guard lock(g_mutex);
      if (!g_matches_read) ReadMatches();
    }
    if (!g_ppv_named) return 0;
    const int kind = id <= 27114 ? 0 : id >= 27120 && id <= 27131 ? 1 : id >= 27220 ? 2 : -1;
    if (kind < 0) return 0;
    const uint32_t month = kind == 0 ? (id >= 27112 ? id - 27112 : id - 27100) : (3 + id - (kind == 1 ? 27120u : 27220u)) % 12;
    static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
    static std::atomic<uint32_t> told{0};
    if (log && told < 12) {
      ++told;
      REXLOG_INFO("[svr2011] universe log: test - string {} asked: month {}'s event, {}", id, month, g_ppv_text[month][size_t(kind)] ? "its typed name" : "the game's own");
    }
    return g_ppv_text[month][size_t(kind)];
  }
  if (!t_in_name || !On()) return 0;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
  return e && id == (e->type == 1 ? 27100u : e->type == 2 ? 27101u : 27102u) ? e->text : 0;
}

// Test aid SVR2011_TEST_EXTRA_VIEW=<folder>: 25 s after the calendar arrives on a custom show's day, once a day, the
// save image as the save writer would get it (view_<day>.bin; the side file is written too) - a save file made
// from it (the kit's img2save.py) is what a game save on that day leaves.
void ExtraUniverseTestTick(uint8_t* base) {
  ExtraUniverseMatchesTick(base);
  // Test aid (SVR2011_TEST_UNIVERSE_LOG): the game's on-screen keyboard opening and closing (keyboard_typing.h: the
  // game handles its keys each frame while it is open) - beside the lines of sub_82721620's hook, to tell whether
  // that function is what opens it.
  if (static const bool kb_log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr; kb_log) {
    static bool was = false;
    const bool now = GameKeyboardOpen();
    if (now != was) {
      was = now;
      REXLOG_INFO("[svr2011] universe log: test - the game's on-screen keyboard {}", now ? "opened" : "closed");
    }
  }
  // Test aid SVR2011_TEST_UNIVERSE_CARD7=<value>: RAW's booked, unplayed cards (every week) get that byte at +7 -
  // to see what the byte does to a played match (EXTRA_UNIVERSE.md 21). Works without the option.
  if (static const char* c7 = std::getenv("SVR2011_TEST_UNIVERSE_CARD7"); c7) {
    if (uint8_t* p = Block(base)) {
      const uint8_t value = uint8_t(std::strtoul(c7, nullptr, 0));
      for (uint32_t i = 0; i < 16; ++i) {
        uint8_t* card = p + 16350 + i * kCard;
        if (card[3] != 1 || card[7] == value) continue;
        REXLOG_INFO("[svr2011] universe log: test - RAW card {} +7 {:02X} -> {:02X}", i, card[7], value);
        card[7] = value;
      }
    }
  }
  // Test aid SVR2011_TEST_UNIVERSE_OWNCARD=<table>:<week>:<index>=<rule>,<title>,<flags>[/<kind>],<id>/<side>,... (several
  // with ';'; an id "h<title>" is that title's holder): the card, once the game has booked it, is replaced by ours
  // (ExtraUniverseWriteCard) - to see the game play a card the port wrote. Works without the option.
  if (static const char* own = std::getenv("SVR2011_TEST_UNIVERSE_OWNCARD"); own) {
    static std::vector<bool> done;
    std::string all = own;
    size_t n = 0;
    for (size_t at = 0; at < all.size(); ++n) {
      const size_t end = std::min(all.find(';', at), all.size());
      const std::string one = all.substr(at, end - at);
      at = end + 1;
      if (done.size() <= n) done.resize(n + 1, false);
      if (done[n]) continue;
      int table = 0, week = 0, index = 0, used = 0;
      if (std::sscanf(one.c_str(), "%d:%d:%d=%n", &table, &week, &index, &used) < 3 || !used) continue;
      uint8_t* card = ExtraUniverseCardAt(base, table, uint32_t(week), uint32_t(index));
      // (not booked yet; an added match's card is empty until we write it: then the show's first card must be booked)
      if (!card) continue;
      if (table >= 11) {
        const uint8_t* first = ExtraUniverseCardAt(base, table == 11 ? 1 : table == 12 ? 2 : table == 14 ? 4 : 3, uint32_t(week), 0);
        if (!first || first[3] != 1 || card[3] == 1) continue;
      } else if (card[3] != 1) {
        continue;
      }
      UniverseCard c;
      std::vector<std::string> parts;
      for (size_t a = size_t(used); a <= one.size();) {
        const size_t e = std::min(one.find(',', a), one.size());
        parts.push_back(one.substr(a, e - a));
        a = e + 1;
      }
      if (parts.size() < 4) continue;
      c.rule = int(std::strtol(parts[0].c_str(), nullptr, 0)), c.title = int(std::strtol(parts[1].c_str(), nullptr, 0));
      if (table >= 11) c.after = 3;  // (an added match: after the show's fourth - "<flags>/<kind>/<after>" for another place)
      c.flags = int(std::strtol(parts[2].c_str(), nullptr, 16));  // (<flags, hex>[/<kind>[/<after>]])
      if (const size_t s1 = parts[2].find('/'); s1 != std::string::npos)
        if (const size_t s2 = parts[2].find('/', s1 + 1); s2 != std::string::npos) c.after = std::atoi(parts[2].c_str() + s2 + 1);
      if (const size_t slash = parts[2].find('/'); slash != std::string::npos) c.kind = std::atoi(parts[2].c_str() + slash + 1);
      const uint32_t save = Rd32(base + kSavePtr);
      for (size_t i = 3; i < parts.size(); ++i) {
        UniverseCard::Person person;
        const std::string& t = parts[i];
        if (t[0] == 'h') {
          const uint8_t* h = base + save + 0x7CD70 + uint32_t(std::atoi(t.c_str() + 1)) * 4;
          person.id = h[0] << 8 | h[1];
        } else {
          person.id = int(std::strtol(t.c_str(), nullptr, 0));
        }
        if (const size_t slash = t.find('/'); slash != std::string::npos) person.side = std::atoi(t.c_str() + slash + 1);
        c.people.push_back(person);
      }
      done[n] = true;
      const bool ok = ExtraUniverseWriteCard(card, c);
      REXLOG_INFO("[svr2011] universe log: test - own card {} at table {} week {} #{}: rule {} title {} flags {:02X}, {} people (first {})",
                  ok ? "written" : "REFUSED", table, week, index, c.rule, c.title, c.flags, c.people.size(), c.people.empty() ? -1 : c.people[0].id);
    }
  }
  // Test aid SVR2011_TEST_BRAND_WATCH=1 (EDIT BRANDS step 0): each change of a roster record's brand bytes (+16, +17)
  // and of the team table's identities (count, members, name) logged as it happens.
  if (static const bool watch = std::getenv("SVR2011_TEST_BRAND_WATCH") != nullptr; watch) {
    static std::vector<uint8_t> brands, teams;
    const uint32_t save = Rd32(base + kSavePtr);
    std::vector<uint8_t> b(1024), t(70 * 128);
    for (uint32_t i = 0; i < 512; ++i) {
      const uint8_t* r = base + RosterEntry(0x82E407C0, 260, i);
      b[i * 2] = r[16], b[i * 2 + 1] = r[17];
    }
    if (save) for (uint32_t k = 0; k < 70; ++k) std::memcpy(&t[k * 128], base + save + 0xF5C8 + k * 270, 128);
    int changed = 0;  // (a save load rewrites hundreds at once: only a few changes logged)
    if (!brands.empty())
      for (uint32_t i = 0; i < 512; ++i) changed += b[i * 2] != brands[i * 2] || b[i * 2 + 1] != brands[i * 2 + 1];
    if (!brands.empty() && changed <= 6)
      for (uint32_t i = 0; i < 512; ++i)
        if (b[i * 2] != brands[i * 2] || b[i * 2 + 1] != brands[i * 2 + 1]) {
          const uint8_t* r = base + RosterEntry(0x82E407C0, 260, i);
          REXLOG_INFO("[svr2011] extra universe: test - brand of record {} (id {}) +16 {}->{} +17 {}->{}", i, r[32] << 8 | r[33],
                      brands[i * 2], b[i * 2], brands[i * 2 + 1], b[i * 2 + 1]);
        }
    if (!teams.empty() && save)
      for (uint32_t k = 0; k < 70; ++k)
        if (std::memcmp(&t[k * 128], &teams[k * 128], 0x50) || std::strncmp(reinterpret_cast<const char*>(&t[k * 128 + 0x50]), reinterpret_cast<const char*>(&teams[k * 128 + 0x50]), 48)) {
          const uint8_t* r = &t[k * 128];
          REXLOG_INFO("[svr2011] extra universe: test - team {} now {} members {} {} {} {} {} \"{}\"", k, r[0] << 8 | r[1], r[2] << 8 | r[3], r[4] << 8 | r[5],
                      r[6] << 8 | r[7], r[8] << 8 | r[9], r[10] << 8 | r[11], std::string(reinterpret_cast<const char*>(r + 0x50), strnlen(reinterpret_cast<const char*>(r + 0x50), 48)));
        }
    brands = std::move(b), teams = std::move(t);
  }
  if (g_default_block.empty() && !g_save_loaded && REXCVAR_GET(extra_universe)) {
    std::lock_guard lock(g_mutex);
    const uint8_t* p = Block(base);
    if (p && Rd32(p + kDay) == 84) g_default_block.assign(p, p + kBlockSize);
  }
  if (g_default_teams.empty() && !g_save_loaded && REXCVAR_GET(extra_universe)) {
    // (the seven stock teams' first members in their places, the rest empty: the start-up table, not a save's)
    constexpr int kFirst[7] = {281, 104, 131, 175, 135, 103, 102};
    const uint32_t save = Rd32(base + kSavePtr);
    bool stock = save != 0;
    for (uint32_t t = 0; stock && t < 70; ++t) {
      const uint8_t* r = base + save + 0xF5C8 + t * 270;
      const int first = int(r[2] << 8 | r[3]);
      stock = t < 7 ? first == kFirst[t] : (first == 512 || first == 0);
    }
    if (stock) {
      std::lock_guard lock(g_mutex);
      g_default_teams.assign(base + save + 0xF5C8, base + save + 0xF5C8 + 70 * 270);
      REXLOG_INFO("[svr2011] extra universe: the stock tag teams kept (for RESET UNIVERSE)");
    }
  }
  // Test aid SVR2011_TEST_EXTRA_LAYOUT_DUMP=<folder>: every 4 s while the hub's layout is up, all its sprite groups
  // (layout_<n>.bin: per group u32 number, u32 count, then count x 256 bytes) - up to 16 files, to read its menus.
  if (static const char* ldir = std::getenv("SVR2011_TEST_EXTRA_LAYOUT_DUMP"); ldir) {
    static int n = 0;
    static auto next = std::chrono::steady_clock::now();
    const uint32_t root = Rd32(base + 0x82EDE628), layout = root ? Rd32(base + root + 128) : 0;
    const uint32_t groups = layout ? Rd32(base + layout + 12) : 0;
    if (groups && n < 16 && std::chrono::steady_clock::now() >= next) {
      next = std::chrono::steady_clock::now() + std::chrono::seconds(4);
      if (FILE* f = std::fopen(fmt::format("{}/layout_{}.bin", ldir, n).c_str(), "wb")) {
        for (uint32_t g = 0; g < 160; ++g) {
          const uint32_t count = Rd32(base + groups + g * 12), recs = Rd32(base + groups + g * 12 + 4);
          if (!recs || !count || count > 512 || recs < 0x10000) continue;
          uint8_t head[8];
          Wr32(head, g), Wr32(head + 4, count);
          std::fwrite(head, 1, 8, f);
          std::fwrite(base + recs, 1, size_t(count) * 256, f);
        }
        std::fclose(f);
        // (the other layouts hanging off the same root: the same kind of object - its first word is the hub layout's)
        for (uint32_t o = 0; o < 1024; o += 4) {
          const uint32_t other = Rd32(base + root + o);
          // (only addresses in the heap the hub layout itself is in, word-aligned: anything else may not be memory)
          if (other == layout || (other & 3) || (other >> 24) != (layout >> 24) || Rd32(base + other) != Rd32(base + layout)) continue;
          const uint32_t og = Rd32(base + other + 12);
          if ((og & 3) || (og >> 26) != (layout >> 26)) continue;
          if (FILE* f2 = std::fopen(fmt::format("{}/layout_{}_at{}.bin", ldir, n, o).c_str(), "wb")) {
            for (uint32_t g = 0; g < 160; ++g) {
              const uint32_t count = Rd32(base + og + g * 12), recs = Rd32(base + og + g * 12 + 4);
              if (!recs || !count || count > 512 || (recs & 3) || (recs >> 26) != (layout >> 26)) continue;
              uint8_t head[8];
              Wr32(head, g), Wr32(head + 4, count);
              std::fwrite(head, 1, 8, f2);
              std::fwrite(base + recs, 1, size_t(count) * 256, f2);
            }
            std::fclose(f2);
          }
        }
        REXLOG_INFO("[svr2011] extra universe: test - layout dump {} (layout {:08X}, +0 {:08X} +4 {:08X} +8 {:08X})", n, layout,
                    Rd32(base + layout), Rd32(base + layout + 4), Rd32(base + layout + 8));
        ++n;
      }
    }
  }
  // The current day's show's pictures: set as texture overrides while the calendar is on its day, cleared after.
  if (On()) {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
    if (!e) SetShowStaff("", ""), SetShowLoading("");  // (not a custom show's day: no show's staff, no show's loading picture)
    if (g_arena_mod_on && (!e || e->arena_mod.empty())) {  // (the show's day is left: its arena mod off the tile)
      UseArenaMod("", -1);
      g_arena_mod_on = false;
    }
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
  // (a brand's own pay-per-view: the winner of its #1 contender's match - ours, a regular card of the night with
  // the label - is the brand's number one contender for the month to come. The game clears every row after the
  // pay-per-view: the winner is put back once it has. EXTRA_UNIVERSE.md 37)
  int keep_title = -1, keep_id = 0x200;
  bool ppv_left = false;  // (the game clears its eight rows: the own belts' rows go the same way)
  // (and the other brand's number one contenders who had no title match on their weekly show that week - made a
  // contender after it, or no card fitted: they keep their place for the month to come. A row is two ids.)
  struct Waiting {
    int title, a, b;
  };
  std::vector<Waiting> waiting;
  if (REXCVAR_GET(extra_universe)) {  // (a tournament's round on the day being left: with a week plan or without)
    std::lock_guard lock(g_mutex);
    if (const uint8_t* now = Block(base)) {
      const uint32_t today = Rd32(now + kDay);
      TournamentResults(base, today);
      RivalryResults(base, today);
      // Test aid (SVR2011_TEST_UNIVERSE_LOG): as a day is left, each finished "#1 contender's" match of the day's
      // show - who was in it, who won, and what the title's row holds - so a row's value can be told from its match.
      if (static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr; log) {
        const int type = g_plan_ok ? PlanType(today) : StockType(today);
        for (const int table : {type == 5 ? 3 : type, type == 1 ? 11 : type == 2 ? 12 : type == 4 ? 14 : 13})
          for (uint32_t i = 0; i < 6; ++i) {
            UniverseCard card;
            const uint8_t* c = table == 1 || table == 2 || table == 4 || table == 3 || table >= 11 ? ExtraUniverseCardAt(base, table, Week(today), i) : nullptr;
            if (!c || !ExtraUniverseReadCard(c, &card) || card.state != 2 || !(card.kind == 10 || (card.flags & 2))) continue;
            std::string people;
            int won = -1;
            for (const auto& person : card.people) {
              people += fmt::format("{}{}", people.empty() ? "" : ", ", person.id);
              if (person.place == 1 || person.place == 3) won = person.id;
            }
            REXLOG_INFO("[svr2011] universe log: day {} left - a #1 contender's match for title {} (table {}, card {}; kind {}, flags {:02X}): {} - won by {}; the title's row holds {}",
                        today, card.title, table, i, card.kind, card.flags, people, won, ContenderId(base, card.title, 0));
          }
      }
      ppv_left = today % 28 == 27;
      const int brand = today % 28 == 27 ? ExtraUniverseEventBrand(today) : 0;
      for (int cls = 0; brand && cls < 4; ++cls) {
        const int title = g_belts[size_t(2 - brand) * 4 + size_t(cls)];  // (the other brand's belts: 0 RAW, 1 SmackDown)
        const uint8_t* row = ExtraUniverseContenderRow(base, title);
        if (!row) continue;
        if (title == g_belts[size_t(brand - 1) * 4 + size_t(cls)]) {  // (both brands' belt: only with the other brand's champions)
          const uint32_t save = Rd32(base + kSavePtr);
          const uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
          if (!save || BrandOf(base, h[0] << 8 | h[1]) != 3 - brand) continue;
        }
        const int a = row[0] << 8 | row[1], b = cls == 1 ? ContenderId(base, title, 1) : 0x200;
        bool fought = false;
        for (uint32_t i = 0; i < 4; ++i) {
          UniverseCard card;
          fought |= ExtraUniverseReadCard(ExtraUniverseCardAt(base, 3 - brand, 3, i), &card) && (card.flags & 1) && card.title == title && card.state == 2;
        }
        if (a != 0x200 && !fought) waiting.push_back({title, a, b});
      }
      if (brand)
        for (uint32_t i = 0; i < 6; ++i) {
          UniverseCard card;
          if (!ExtraUniverseReadCard(ExtraUniverseCardAt(base, 3, 0, i), &card) || !(card.flags & 2) || card.kind != 10 || card.state != 2 || card.code != 0) continue;
          for (const auto& person : card.people)
            if (person.place == 1 || person.place == 3) keep_title = card.title, keep_id = person.id;
        }
    }
  }
  const auto put_back = [&] {  // (the lock held)
    if (ppv_left) ClearOwnRows();
    for (const Waiting& w : waiting) {
      uint8_t* row = ExtraUniverseContenderRow(base, w.title);
      if (!row) continue;
      const int now = row[0] << 8 | row[1];
      if (now == 0x200) {
        row[0] = uint8_t(w.a >> 8), row[1] = uint8_t(w.a);
        if (uint8_t* second = w.b != 0x200 ? ExtraUniverseContenderRow(base, w.title, 1) : nullptr) second[0] = uint8_t(w.b >> 8), second[1] = uint8_t(w.b);
      }
      REXLOG_INFO("[svr2011] extra universe: pay-per-view left - title {}'s number one contender {} had no title match this month: {}", w.title, w.a,
                  now == 0x200 ? "kept for the month to come" : "the row is filled again, left as it is");
    }
    uint8_t* q = keep_title < 0 ? nullptr : ExtraUniverseContenderRow(base, keep_title);
    if (!q) return;
    const int now = q[0] << 8 | q[1];
    if (now == 0x200) q[0] = uint8_t(keep_id >> 8), q[1] = uint8_t(keep_id);
    REXLOG_INFO("[svr2011] extra universe: pay-per-view left - title {}'s number one contender is {} (the night's #1 contender's match; the row was {} after the game's pass{})",
                keep_title, keep_id, now, now == 0x200 ? "" : ", left as it is");
  };
  uint8_t* p = On() ? Block(base) : nullptr;
  if (!p) {
    __imp__sub_825AFAC8(ctx, base);
    if (keep_title >= 0 || !waiting.empty() || ppv_left) {
      std::lock_guard lock(g_mutex);
      put_back();
    }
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
  PointsLeave(p);  // (a show's own rankings: out before the game's own pass over the day)
  lock.unlock();
  __imp__sub_825AFAC8(ctx, base);
  lock.lock();
  p = Block(base);
  if (!p) return;
  TodayBelts(base);  // (before the game books the day it has arrived on)
  put_back();
  g_last_day = Rd32(p + kDay);
  if (to && g_last_day == next) PutVariant(p, *to, next);
  if (to && g_last_day == next && ShowOwnRankings(to->token)) PointsArrive(p, to->show);
  // (the editor's change to the day just left: the plan read again once this pass is over - it still works on the
  // old plan's entries)
  struct Reload {
    ~Reload() {
      if (!g_plan_reload_at_advance) return;
      g_plan_reload_at_advance = false;
      ReadPlan();
    }
  } reload;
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
  std::string arena_mod, show;
  if (On()) {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr;
    if (e) arena = e->arena, arena_mod = e->arena_mod, show = e->show;
    SetShowStaff(e ? e->referee : std::string(), e ? e->ring_announcer : std::string());  // (its own referee / ring announcer)
    SetShowLoading(e ? e->loading.string() : std::string());  // (its own loading picture: arena_mods.cpp)
    // (only the game's own arena numbers: another number left the select screen on an unrelated arena - 205 gave 5)
    if (arena > 29) arena = -1;
    if (e && !arena_mod.empty()) {
      // an arena mod plays on a tile: the show's arena number, else its base show's arena
      const int tile = arena >= 0 ? arena : e->type == 1 ? 1 : e->type == 2 ? 0 : 17;
      if (UseArenaMod(arena_mod, tile)) {
        g_arena_mod_on = true;
        arena = tile;
      } else {
        static std::string logged;
        if (logged != arena_mod) REXLOG_WARN("[svr2011] extra universe: \"{}\" - arena mod {} is not installed (Mods/Arenas), or couldn't be put in place", show, arena_mod);
        logged = arena_mod;
      }
    }
  }
  if (arena < 0) {
    __imp__sub_825A6810(ctx, base);
    return;
  }
  ctx.r3.u64 = ctx.r4.u64;
  ctx.r4.u64 = uint64_t(arena);
  ctx.r5.u64 = 0;
  __imp__sub_82734BC8(ctx, base);
}

// The hub's SCHEDULE page fills its calendar (sub_824A12A0: on opening it, a month turned, the cursor moved). Each
// week is a group of 16 sprites (256 bytes each) in the hub's layout: RAW's, Superstars', SmackDown's and the
// pay-per-view's cell, 4 sprites a cell (dim tile, bright tile, today's mark, the cursor). A sprite: +4 x (33 Monday,
// 44 a day), +8 y, +40 red green blue, +52 alpha, +196 hidden, +220 its picture object when its texture is set by
// name ("dummy" sprites: the pay-per-view's tile). So after the game's fill:
//  - a stock show the plan moved gets its cell's x; one the plan took out is hidden;
//  - a custom show gets a sprite the fill left hidden (or the unused pay-per-view sprites of weeks 1-3) as its cell:
//    a copy of the pay-per-view's bright tile at its day, with a picture object of its own set to the show's
//    stand-in texture (kCarriers) or, without a picture, its base show's tile.
// Everything changed is put back before the game's next fill. The cursor still moves over the game's cells only.
// Test aid SVR2011_TEST_EXTRA_SCHED_DUMP=<folder>: the groups' sprites as files.
REX_EXTERN(__imp__sub_824A12A0);
REX_EXTERN(__imp__sub_823CBCB8);
REX_EXTERN(__imp__sub_827023A0);
namespace svr2011 {
namespace {
struct SavedSprite {
  uint32_t at;
  std::array<uint8_t, 256> bytes;
};
uint32_t g_sched_layout = 0;                // (the layout the saved sprites and picture objects belong to)
std::vector<SavedSprite> g_sched_saved;
std::array<uint32_t, 7> g_sched_objects{};  // a picture object per day of the week's custom show
void Keep(uint8_t* base, uint32_t at) {
  for (const SavedSprite& s : g_sched_saved)
    if (s.at == at) return;
  SavedSprite s;
  s.at = at;
  std::memcpy(s.bytes.data(), base + at, 256);
  g_sched_saved.push_back(s);
}
void WrF(uint8_t* p, float v) {
  uint32_t u;
  std::memcpy(&u, &v, 4);
  Wr32(p, u);
}
}  // namespace
}  // namespace svr2011
REX_HOOK_RAW(sub_824A12A0) {
  using namespace svr2011;
  auto rd = [&](uint32_t a) { return Rd32(base + a); };
  const uint32_t screen = ctx.r3.u32;
  {
    const uint32_t root = rd(0x82EDE628), layout = root ? rd(root + 128) : 0;
    if (layout == g_sched_layout)  // (the game's sprites as they were, for its own fill)
      for (const SavedSprite& s : g_sched_saved) std::memcpy(base + s.at, s.bytes.data(), 256);
    g_sched_saved.clear();
  }
  __imp__sub_824A12A0(ctx, base);
  const uint32_t root = rd(0x82EDE628), layout = root ? rd(root + 128) : 0, groups = layout ? rd(layout + 12) : 0;
  if (!groups) return;
  static const char* dir = std::getenv("SVR2011_TEST_EXTRA_SCHED_DUMP");
  if (dir) {
    static int n = 0;
    if (n < 3) {
      for (uint32_t g = 53; g <= 57; ++g)
        if (const uint32_t records = rd(groups + g * 12 + 4))
          if (FILE* f = std::fopen(fmt::format("{}/sched{}_group_{}.bin", dir, n, g).c_str(), "wb")) {
            std::fwrite(base + records, 1, 16 * 256, f);
            std::fclose(f);
          }
      ++n;
    }
  }
  if (!On()) return;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p) return;
  static uint32_t plan_seen = 0;
  if (layout != g_sched_layout || plan_seen != g_plan_generation) g_sched_layout = layout, g_sched_objects = {}, plan_seen = g_plan_generation;
  const uint32_t today = Rd32(p + kDay), shown = (rd(screen + 288) * 12 + rd(screen + 284)) * 28;
  const uint32_t tile = rd(groups + 57 * 12 + 4) + 13 * 256;  // (the pay-per-view's bright tile: the custom cells' model)
  const uint32_t model = rd(tile + 220), bank = rd(root + 228);
  auto picture = [&](int dow, const Entry& e) -> uint32_t {  // the show's picture object (made once a layout)
    if (g_sched_objects[dow] || !model || !g_memory) return g_sched_objects[dow];
    const uint32_t obj = g_memory->SystemHeapAlloc(320);
    if (!obj) return 0;
    std::memcpy(base + obj, base + model, 320);
    const char* name = e.carrier >= 0 ? kCarriers[e.carrier].name : e.type == 1 ? "calender_RAW" : e.type == 2 ? "calender_SD" : "calender_super";
    const uint64_t r1 = ctx.r1.u64;
    const uint32_t out = uint32_t(r1) - 512, text = uint32_t(r1) - 480;
    std::memset(base + out, 0, 32);
    std::strcpy(reinterpret_cast<char*>(base + text), name);
    ctx.r1.u64 = r1 - 1024;
    ctx.r3.u64 = out, ctx.r4.u64 = bank, ctx.r5.u64 = text;
    __imp__sub_823CBCB8(ctx, base);
    const uint64_t handle = uint64_t(rd(out)) << 32 | rd(out + 4);
    ctx.r3.u64 = obj, ctx.r4.u64 = handle;
    __imp__sub_827023A0(ctx, base);
    ctx.r1.u64 = r1;
    static int logged = 0;
    if (logged++ < 8) REXLOG_INFO("[svr2011] extra universe: schedule - \"{}\" shown with {} ({})", e.show, name, handle ? "found" : "not found");
    return g_sched_objects[dow] = obj;
  };
  for (uint32_t week = 0; week < 4; ++week) {
    const uint32_t recs = rd(groups + (54 + week) * 12 + 4);
    if (!recs || rd(groups + (54 + week) * 12) < 16) continue;
    // the stock shows' cells, by the plan
    struct StockCell {
      int type;
      uint32_t first, day;
    };
    static const StockCell kCells[] = {{1, 0, 0}, {4, 4, 3}, {2, 8, 4}};
    for (const auto& c : kCells) {
      int day = -1;
      for (uint32_t d = 0; d < 7; ++d) {
        const Entry& e = g_plan[d];
        if (e.type < 0 ? StockType(d) == c.type : e.show.empty() && e.type == c.type) day = int(d);
      }
      if (day == int(c.day)) continue;
      for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t at = recs + (c.first + i) * 256;
        Keep(base, at);
        if (day < 0) Wr32(base + at + 196, 1);
        else WrF(base + at + 4, 33.0f + 44.0f * float(day));
      }
    }
    // the custom shows' cells: sprites the fill left unused
    std::vector<uint32_t> spare;
    for (uint32_t i = 0; i < 16; ++i) {
      const uint32_t at = recs + i * 256;
      const bool empty_ppv = i >= 12 && rd(at + 52) == 0;  // (weeks without the pay-per-view: its sprites, alpha 0)
      if (rd(at + 196) == 1 || empty_ppv) spare.push_back(at);
    }
    for (uint32_t d = 0; d < 7; ++d) {
      const Entry& e = g_plan[d];
      if (e.show.empty() || e.type <= 0) continue;
      if (StockType(shown + week * 7 + d) == 5) continue;  // (the pay-per-view's Sunday)
      const uint32_t obj = picture(int(d), e);
      if (spare.empty() || !obj) break;
      const uint32_t at = spare.back();
      spare.pop_back();
      Keep(base, at);
      const float y = [&] { float f; uint32_t u = rd(recs + 8); std::memcpy(&f, &u, 4); return f; }();
      std::memcpy(base + at, base + tile, 256);
      WrF(base + at + 4, 33.0f + 44.0f * float(d));
      WrF(base + at + 8, y);
      const float light = shown + week * 7 + d < today ? 0.2157f : 1.0f;  // (a day gone by: dim, as the game's)
      WrF(base + at + 40, light), WrF(base + at + 44, light), WrF(base + at + 48, light);
      WrF(base + at + 52, 1.0f);
      Wr32(base + at + 196, 0);
      Wr32(base + at + 220, obj);
    }
  }
}

// The brands' belts (UNIVERSE.md 5.1): the two readers of the game's table - sub_825B7560(brand 1 RAW / 2 SmackDown,
// class) and sub_825B8500(brand 0 / 1, class) - answer from EDIT CHAMPIONSHIPS' table; title_new.cpp's hooks of sub_825B74D0
// (a title's class) and sub_828BDA98 (one of Universe's titles?) ask BeltClass: the class the table has the title in,
// 4 "none" for a title in no brand, as the game's own unused titles.
namespace svr2011 {
int ExtraUniverseBelt(int brand, uint32_t slot) {
  if (!BeltsActive() || !REXCVAR_GET(extra_universe) || brand < 0 || brand > 1 || slot > 3) return -1;
  // (a custom show of this brand is on today and has a belt of its own in this place: that one)
  if (g_today_brand == brand && g_today_belts[slot] >= 0) return g_today_belts[slot];
  return g_belts[size_t(brand) * 4 + slot];
}
int ExtraUniverseBeltClass(uint32_t title) {
  if (!BeltsActive() || !REXCVAR_GET(extra_universe) || title > 13) return -1;
  if (g_own_class[title] >= 0) return g_own_class[title];  // (a show's own belt: one of Universe's titles at all times)
  for (size_t i = 0; i < 8; ++i)
    if (g_belts[i] == int(title)) return int(i % 4);
  return 4;
}
// A new title as a custom show's belt (extra_universe.h). (Stubs until CREATE BELT offers new titles.)
int ExtraUniverseNewTitleShowBrand(int) { return -1; }
bool ExtraUniverseNewTitleOnToday(int) { return false; }
// For the row lookup's hook (title_new.cpp, sub_825B6BE0(list, title, slot)): with a show's own belts about, the
// game's own count of "Universe's titles" would shift the brands' rows and run past the eighth (38.1) - so the
// brands' titles get their row by our table alone, and an own belt a row of its own in guest memory. 0: the game's.
uint32_t ExtraUniverseOwnRow(uint32_t list, int title, uint32_t slot) {
  if (!g_own_any || !REXCVAR_GET(extra_universe) || title < 0 || title > 13) return 0;
  if (g_own_class[size_t(title)] >= 0) {
    OwnRowsHost();
    return g_own_rows ? g_own_rows + uint32_t(title) * 8 + (slot & 1) * 4 : 0;
  }
  const int row = ContenderRowIndex(title, int(slot & 1));
  return row >= 0 ? list + uint32_t(row) * 4 : 0;
}
}  // namespace svr2011

namespace svr2011 {
// Test aid (SVR2011_TEST_UNIVERSE_LOG): each (reader, brand, class, caller) once.
void BeltLog(int reader, uint32_t brand, uint32_t slot, uint32_t lr, int own) {
  static const bool on = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (!on) return;
  static std::mutex m;
  static std::vector<uint64_t> seen;
  const uint64_t key = uint64_t(lr) << 32 | uint64_t(reader) << 16 | (brand & 0xFF) << 8 | (slot & 0xFF);
  std::lock_guard lock(m);
  if (std::find(seen.begin(), seen.end(), key) != seen.end() || seen.size() > 400) return;
  seen.push_back(key);
  REXLOG_INFO("[svr2011] extra universe: test - belt reader {} (brand {}, class {}) from {:08X}: {}", reader, brand, slot, lr,
              own < 0 ? std::string("the game's") : std::to_string(own));
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_825B7560);
REX_HOOK_RAW(sub_825B7560) {
  const int own = svr2011::ExtraUniverseBelt(ctx.r3.s32 - 1, ctx.r4.u32);
  svr2011::BeltLog(1, ctx.r3.u32, ctx.r4.u32, uint32_t(ctx.lr), own);
  if (own >= 0) ctx.r3.u64 = uint64_t(own);
  else __imp__sub_825B7560(ctx, base);
}

REX_EXTERN(__imp__sub_825B8500);
REX_HOOK_RAW(sub_825B8500) {
  const int own = ctx.r3.u32 <= 1 ? svr2011::ExtraUniverseBelt(int(ctx.r3.u32), ctx.r4.u32) : -1;
  svr2011::BeltLog(2, ctx.r3.u32, ctx.r4.u32, uint32_t(ctx.lr), own);
  if (own >= 0) ctx.r3.u64 = uint64_t(own);
  else __imp__sub_825B8500(ctx, base);
}

// The booking's title code (UNIVERSE.md 6.1): (job, code 1-27) -> a title. Its fixed brand codes go through
// sub_825B7560 (above). The others read the job's own four titles (+12 world: codes 4, 8, 19; +8 tag team: 2, 6, 17;
// +16 mid-card: 1, 5, 16; +4 women's: 3, 7, 18, 21, 23), which the job holds as the game's own numbers whatever the
// table says [seen: 5 / 12 / 11 booked with other belts set]; codes 15 and 25 are the tag team title as a plain 12.
// With EDIT CHAMPIONSHIPS' own belts the game's title becomes the one our table has in its place - the brand by the
// title itself, for the tag team title (both brands' in the game) by the job's other titles
// (SmackDown's: 1, 4 or 7 among them).
namespace svr2011 {
int ExtraUniverseBookedBelt(uint32_t code, uint32_t title, uint32_t job_world) {
  if (!BeltsActive() || !REXCVAR_GET(extra_universe)) return -1;
  int cls = -1;
  for (uint32_t c : {4u, 8u, 19u}) if (code == c) cls = 0;
  for (uint32_t c : {2u, 6u, 17u, 15u, 25u}) if (code == c) cls = 1;
  for (uint32_t c : {1u, 5u, 16u}) if (code == c) cls = 2;
  for (uint32_t c : {3u, 7u, 18u, 21u, 23u}) if (code == c) cls = 3;
  if (cls < 0) return -1;
  int brand = -1;
  if (cls == 1) {
    if (title != 12) return -1;
    brand = int(job_world);  // (here: the job's brand, 0 RAW / 1 SmackDown, from its four titles)
  } else {
    for (int b = 0; b < 2; ++b)
      if (uint32_t(kStockBelts[size_t(b * 4 + cls)]) == title) brand = b;
  }
  if (brand >= 0 && g_today_brand == brand && g_today_belts[size_t(cls)] >= 0) return g_today_belts[size_t(cls)];  // (the day's show's own)
  return brand < 0 ? -1 : g_belts[size_t(brand * 4 + cls)].load();
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_825C7150);
REX_HOOK_RAW(sub_825C7150) {
  const uint32_t job = ctx.r3.u32, code = ctx.r4.u32, lr = uint32_t(ctx.lr);
  __imp__sub_825C7150(ctx, base);
  uint32_t world = 0;
  for (uint32_t at = 4; job && at <= 16; at += 4) {
    const uint8_t* w = base + job + at;
    const uint32_t held = uint32_t(w[0]) << 24 | w[1] << 16 | w[2] << 8 | w[3];
    if (held == 1 || held == 4 || held == 7) world = 1;
  }
  const int own = svr2011::ExtraUniverseBookedBelt(code, ctx.r3.u32, world);
  svr2011::BeltLog(3, code, ctx.r3.u32, lr, own);
  if (own >= 0) ctx.r3.u64 = uint64_t(own);
}

namespace svr2011 {
// Whether texture bank 'bank' holds a picture named 'name' (its handle looked up as ExtraUniversePicture does, no object made).
bool ExtraUniverseBankHas(void* guest_context, uint8_t* base, uint32_t bank, const char* name) {
  if (!guest_context || !bank || std::strlen(name) > 30) return false;
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const PPCContext was = ctx;
  const uint32_t r1 = ctx.r1.u32, out = r1 - 512, text = r1 - 480;
  std::memset(base + out, 0, 32);
  std::strcpy(reinterpret_cast<char*>(base + text), name);
  ctx.r1.u64 = r1 - 1024;
  ctx.r3.u64 = out, ctx.r4.u64 = bank, ctx.r5.u64 = text;
  __imp__sub_823CBCB8(ctx, base);
  const bool has = Rd32(base + out) || Rd32(base + out + 4);
  ctx = was;
  return has;
}
uint32_t ExtraUniversePicture(void* guest_context, uint8_t* base, uint32_t model, uint32_t bank, const char* name) {
  if (!guest_context || !model || !bank || !g_memory || std::strlen(name) > 30) return 0;
  const uint32_t obj = g_memory->SystemHeapAlloc(320);
  if (!obj) return 0;
  std::memcpy(base + obj, base + model, 320);
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const PPCContext was = ctx;
  const uint32_t r1 = ctx.r1.u32, out = r1 - 512, text = r1 - 480;
  std::memset(base + out, 0, 32);
  std::strcpy(reinterpret_cast<char*>(base + text), name);
  ctx.r1.u64 = r1 - 1024;
  ctx.r3.u64 = out, ctx.r4.u64 = bank, ctx.r5.u64 = text;
  __imp__sub_823CBCB8(ctx, base);
  const uint64_t handle = uint64_t(Rd32(base + out)) << 32 | Rd32(base + out + 4);
  ctx.r3.u64 = obj, ctx.r4.u64 = handle;
  __imp__sub_827023A0(ctx, base);
  ctx = was;
  REXLOG_INFO("[svr2011] extra universe: picture \"{}\" {}", name, handle ? "found" : "not found");
  return obj;
}
}  // namespace svr2011

// ---- match cards (UNIVERSE.md 3.3). A card: +0 rule (119 empty), +1 the title it is about, +2 people, +3 state,
// +4 flags, +6 -1 (not an added match), +7 the script's title code, +11 and +15 124 on every card the game books;
// then 6 people of 12 bytes: +0 id (0x200 none), +3 side, +4 -1, +5 the finishing place once played.
namespace svr2011 {
namespace {
bool BigRule(int rule) { return (rule >= 20 && rule <= 24) || rule == 86; }  // (the 30-id form)
}  // namespace

bool ExtraUniverseReadCard(const uint8_t* card, UniverseCard* out) {
  if (!card || card[0] == 119 || BigRule(card[0])) return false;
  UniverseCard c;
  c.rule = card[0], c.title = card[1], c.state = card[3], c.flags = card[4], c.kind = card[5], c.code = card[7];
  c.after = int(int8_t(card[6]));
  for (uint32_t i = 0; i < 6; ++i) {
    const uint8_t* q = card + 16 + i * 12;
    const int id = q[0] << 8 | q[1];
    if (id == 0x200) continue;
    c.people.push_back({id, int(int8_t(q[3])), q[5]});
  }
  *out = std::move(c);
  return true;
}

bool ExtraUniverseWriteCard(uint8_t* card, const UniverseCard& in) {
  if (!card || card[3] == 2 || in.people.empty() || in.people.size() > 6 || BigRule(in.rule) || in.rule < 0 || in.rule >= 119) return false;
  std::memset(card, 0, kCard);
  card[0] = uint8_t(in.rule), card[1] = uint8_t(in.title), card[2] = uint8_t(in.people.size()), card[3] = 1;
  card[4] = uint8_t(in.flags), card[5] = uint8_t(in.kind), card[6] = uint8_t(int8_t(in.after)), card[11] = 124, card[15] = 124;
  for (uint32_t i = 0; i < 6; ++i) {
    uint8_t* q = card + 16 + i * 12;
    const int id = i < in.people.size() ? in.people[i].id : 0x200;
    q[0] = uint8_t(id >> 8), q[1] = uint8_t(id), q[4] = 0xFF;
    if (i < in.people.size()) q[3] = uint8_t(in.people[i].side);
  }
  return true;
}

uint8_t* ExtraUniverseCardAt(uint8_t* base, int table, uint32_t week, uint32_t index) {
  uint8_t* p = Block(base);
  if (!p) return nullptr;
  if (table == 3) return index < 6 ? p + 18814 + index * kCard : nullptr;
  if (table >= 11 && table <= 14) {  // (the added matches: SmackDown's, RAW's, Superstars', the pay-per-view's blocks)
    static const uint32_t kAdded[4] = {19694, 19342, 20398, 20046};  // (by table 11 RAW, 12 SmackDown, 13 PPV, 14 Superstars)
    return index < 4 ? p + kAdded[table - 11] + index * kCard : nullptr;
  }
  if ((table != 1 && table != 2 && table != 4) || week > 3 || index >= (table == 4 ? 3u : 4u)) return nullptr;
  uint32_t size = 0;
  return Slots(p, table, week, &size) + index * kCard;
}
}  // namespace svr2011

// ---- the shows' matches applied: once the game has booked today's cards, the booked, unplayed ones are changed
// by the show's settings (EXTRA_UNIVERSE.md 23). Nothing is rewritten at the stock settings or with the option off.
namespace svr2011 {
namespace {
// The contender row(s) of a title (UNIVERSE.md 10.3; the game's own seven titles).
int ContenderRow(int title) { return ContenderRowIndex(title, 0); }
}  // namespace

// The belts of the custom show that is on today, for the hooks (the lock held).
void TodayBelts(uint8_t* base) {
  int brand = -1;
  std::array<int, 4> own = {-1, -1, -1, -1};
  const uint8_t* p = g_own_any && g_plan_ok ? Block(base) : nullptr;
  if (const Entry* e = p ? CustomAt(Rd32(p + kDay)) : nullptr) {
    const auto it = g_show_belts.find(e->token);
    if (it != g_show_belts.end() && (e->type == 1 || e->type == 2)) brand = e->type - 1, own = it->second;
  }
  static int told = -2;
  if (brand != g_today_brand) {
    for (size_t i = 0; i < 4; ++i) g_today_belts[i] = own[i];
    g_today_brand = brand;
    if (told != brand) {
      told = brand;
      if (brand >= 0) REXLOG_INFO("[svr2011] extra universe: the day's show defends its own belts - world {}, tag team {}, mid-card {}, women's {} (-1: the base brand's)", own[0], own[1], own[2], own[3]);
      else REXLOG_INFO("[svr2011] extra universe: the day's show has no belts of its own - the brands' again");
    }
  }
}

void ExtraUniverseMatchesTick(uint8_t* base) {
  if (!REXCVAR_GET(extra_universe)) return;  // (the option alone: a week plan is not needed for this)
  std::lock_guard lock(g_mutex);
  TodayBelts(base);
  uint8_t* p = Block(base);
  const uint32_t save = Rd32(base + kSavePtr);
  // Test aid SVR2011_TEST_CONTENDER=<title>:<id>[,...]: once, as soon as there is a save, the title's number one
  // contender - written to the row our reading gives the title (ExtraUniverseTestPairs logs the game's own row
  // beside ours for every title: the two must agree).
  if (static const char* const set = std::getenv("SVR2011_TEST_CONTENDER"); set && p && save) {
    static bool done = false;
    // (when RAW's first card of the week is booked: the save is loaded and the hub up - earlier a load writes over it)
    const uint8_t* first = ExtraUniverseCardAt(base, 1, Week(Rd32(p + kDay)), 0);
    if (!done && first && first[3] == 1) {
      done = true;
      for (const char* at = set; at && *at;) {
        const int title = std::atoi(at);
        const char* colon = std::strchr(at, ':');
        const int id = colon ? std::atoi(colon + 1) : 0x200;
        if (uint8_t* row = ExtraUniverseContenderRow(base, title)) {
          const int was = row[0] << 8 | row[1];
          row[0] = uint8_t(id >> 8), row[1] = uint8_t(id);
          REXLOG_INFO("[svr2011] extra universe: test - title {}'s number one contender is {} (row {}, it held {})", title, id, ContenderRowIndex(title, 0), was);
        } else {
          REXLOG_INFO("[svr2011] extra universe: test - title {} has no contender row", title);
        }
        at = std::strchr(at, ',');
        if (at) ++at;
      }
    }
  }
  if (!p || !save) return;
  const uint32_t day = Rd32(p + kDay);
  const int type = g_plan_ok ? PlanType(day) : StockType(day);
  if (type != 1 && type != 2 && type != 4) return;
  const Entry* custom = g_plan_ok ? CustomAt(day) : nullptr;
  const std::string key = custom ? "show:" + custom->token :  // (a show mod: its folder, as EDIT SHOWS keys it)
                           type == 1 ? "raw" : type == 2 ? "smackdown" : "superstars";
  const MatchSet set = MatchesOf(key);
  // (the month's pay-per-view is the other brand's alone: this brand's title matches are on its weekly show in the
  // event's week - the stock show, or a show built on it when the plan has no stock one)
  int event = 0;
  std::array<int, 4> displaced = {-2, -2, -2, -2};  // (-2: not that case)
  if ((type == 1 || type == 2) && Week(day) == 3) {
    if (!g_matches_read) ReadMatches();
    event = EventBrand(Month(day));
    if (event == type) {
      // (the event is a show's of this brand: the brand's belts its own ones stand in for are defended here, on the
      // stock show)
      const std::string& word = g_ppv_brand[Month(day)];
      const auto it = word.rfind("show:", 0) == 0 && !custom ? g_show_belts.find(word.substr(5)) : g_show_belts.end();
      if (it != g_show_belts.end()) displaced = it->second;
      else event = 0;
    }
    if (event && custom) {
      for (uint32_t d = 0; d < 7; ++d)
        if (PlanType(84 + d) == type && !CustomAt(84 + d)) event = 0;  // (the stock show is in the plan: there, not here)
    }
  }
  // A show's own belt that has a champion: the game labels a match of the show "#1 contender's" for it, but as for a
  // title it cannot rank - the winner becomes nobody's contender (seen: kinds 1 and 2, the row empty week after
  // week). The first such match of the night is made a real one (kind 10: the game's after-match pass writes the
  // winner to the title's row - an own belt's row beside the save); a second one for the same belt loses the label.
  if (g_today_brand >= 0 && custom) {
    uint32_t own_size = 0;
    uint8_t* own_cards = Slots(p, type, Week(day), &own_size);
    bool booked = true;
    for (uint32_t i = 0; i < own_size / kCard; ++i) booked &= own_cards[i * kCard + 3] == 1;
    std::array<bool, 14> made{};
    for (uint32_t i = 0; booked && i < own_size / kCard; ++i) {
      uint8_t* c = own_cards + i * kCard;
      const int title = c[1];
      if (title > 13 || g_own_class[size_t(title)] < 0 || !(c[4] & 2) || (c[4] & 1)) continue;
      const uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
      if ((h[0] << 8 | h[1]) == 0x200) continue;  // (vacant: the game's own way - a tournament crowns it)
      if (c[5] == 10) {
        made[size_t(title)] = true;
      } else if (!made[size_t(title)]) {
        made[size_t(title)] = true;
        c[5] = 10;
        REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - a #1 contender's match for the show's own title {}: its winner is the number one contender", key, day, i + 1, title);
      } else {
        c[4] &= uint8_t(~2);
        REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - a second #1 contender's match for title {}: a plain match", key, day, i + 1, title);
      }
    }
  }
  if (!set.titles && !set.contenders && !event) return;
  uint32_t size = 0;
  uint8_t* cards = Slots(p, type, Week(day), &size);
  const uint32_t count = size / kCard;
  // (only when the booking is in: every card booked, none played yet - so each day is done once, at its start)
  for (uint32_t i = 0; i < count; ++i)
    if (cards[i * kCard + 3] != 1) return;
  auto id_at = [](const uint8_t* q) { return int(q[0] << 8 | q[1]); };
  auto holder = [&](int title, int n) { return id_at(base + save + 0x7CD70 + uint32_t(title) * 4 + uint32_t(n) * 2); };
  auto big = [](int rule) { return (rule >= 20 && rule <= 24) || rule == 86; };
  // #1 contender matches: the label on the game's own (shown), or none of them
  if (set.contenders)
    for (uint32_t i = 0; i < count; ++i) {
      uint8_t* c = cards + i * kCard;
      if (big(c[0]) || (c[4] & 1)) continue;
      if (set.contenders == 1 && c[5] == 10 && !(c[4] & 2)) {
        c[4] |= 2;
        REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - a #1 contender's match for title {}: shown as one", key, day, i + 1, c[1]);
      } else if (set.contenders == 2 && (c[5] == 10 || (c[4] & 2))) {
        c[4] &= uint8_t(~2), c[5] = 0;
        REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - no longer a #1 contender's match (title {})", key, day, i + 1, c[1]);
      }
    }
  if (event) {
    const int first_belt = (type - 1) * 4, other_belt = (event - 1) * 4;
    std::vector<uint32_t> used;
    static uint32_t told_day = ~0u;  // (what could not be done: said once a day, this runs every frame)
    const bool tell = told_day != day;
    told_day = day;
    for (int cls = 0; cls < 4; ++cls) {
      const int title = g_belts[size_t(first_belt + cls)];
      if (title < 0 || title > 13 || holder(title, 0) == 0x200) continue;
      if (event == type && displaced[size_t(cls)] < 0) continue;  // (the show's event: only the places it has a belt of its own in)
      const bool tag = holder(title, 1) != 0x200;
      bool shared = false, there = false;
      for (int k = 0; event != type && k < 4; ++k) shared |= g_belts[size_t(other_belt + k)] == title;
      if (shared && BrandOf(base, holder(title, 0)) != type) continue;  // (both brands' belt, the event's brand's champions: on the event)
      for (uint32_t i = 0; i < count; ++i) there |= (cards[i * kCard + 4] & 1) && cards[i * kCard + 1] == title;
      const int row = ContenderRow(title);
      if (there || row < 0) continue;
      const int a = ContenderId(base, title, 0), b = tag ? ContenderId(base, title, 1) : 0x200;
      const int c0 = holder(title, 0), c1 = tag ? holder(title, 1) : 0x200;
      if (a == 0x200 || a == c0 || a == c1 || (tag && (b == 0x200 || b == a || b == c0 || b == c1))) {
        if (tell) REXLOG_INFO("[svr2011] extra universe: {} day {} - title {} has no number one contender: no title match this week (the pay-per-view is the other brand's)", key, day, title);
        continue;
      }
      // a card of the right shape: the one about this title first, else any that is no title match yet
      int pick = -1;
      for (int pass = 0; pass < 2 && pick < 0; ++pass)
        for (uint32_t i = 0; i < count && pick < 0; ++i) {
          const uint8_t* c = cards + i * kCard;
          if (big(c[0]) || (c[4] & 1) || std::find(used.begin(), used.end(), i) != used.end()) continue;
          if (pass == 0 && c[1] != title) continue;
          int people = 0, side0 = 0;
          for (uint32_t s = 0; s < 6; ++s)
            if (id_at(c + 16 + s * 12) != 0x200) ++people, side0 += c[16 + s * 12 + 3] == 0;
          if (tag ? people == 4 && side0 == 2 : people == 2 && side0 == 1) pick = int(i);
        }
      if (pick < 0) {
        if (tell) REXLOG_INFO("[svr2011] extra universe: {} day {} - no match of the show fits title {}'s title match (the pay-per-view is the other brand's)", key, day, title);
        continue;
      }
      used.push_back(uint32_t(pick));
      uint8_t* c = cards + uint32_t(pick) * kCard;
      uint32_t n0 = 0, n1 = 0;
      for (uint32_t s = 0; s < 6; ++s) {
        uint8_t* q = c + 16 + s * 12;
        if (id_at(q) == 0x200) continue;
        const int id = q[3] == 0 ? (n0++ == 0 ? c0 : c1) : (n1++ == 0 ? a : b);
        q[0] = uint8_t(id >> 8), q[1] = uint8_t(id);
      }
      c[1] = uint8_t(title);
      c[4] = uint8_t((c[4] & ~2) | 1);
      if (c[5] == 10) c[5] = 0;
      REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - title {} is defended here this week (the pay-per-view is the other brand's): champion {} against the number one contender {}",
                  key, day, pick + 1, title, c0, a);
    }
  }
  // a title match: this week's turn (monthly: the month's second week; every 2 weeks: its first and third)
  const uint32_t week = Week(day);
  const bool due = set.titles == 3 || (set.titles == 2 && (week == 0 || week == 2)) || (set.titles == 1 && week == 1);
  if (!due) return;
  std::vector<uint32_t> fit;  // the cards about a title that has a champion, in a form we can fill
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* c = cards + i * kCard;
    if (c[4] & 1) return;  // (a title match already: the game's own, or ours from before a reload)
    const int title = c[1];
    if (big(c[0]) || title > 13 || holder(title, 0) == 0x200) continue;
    // (not the night's #1 contender's match for a show's own belt - made a real one above: seen, the title match took
    // that very card and no contender was made)
    if (c[5] == 10 && g_own_class[size_t(title)] >= 0) continue;
    const bool tag = holder(title, 1) != 0x200;
    int people = 0, side0 = 0;
    for (uint32_t s = 0; s < 6; ++s)
      if (id_at(c + 16 + s * 12) != 0x200) ++people, side0 += c[16 + s * 12 + 3] == 0;
    if (tag ? people == 4 && side0 == 2 : people == 2 && side0 == 1) fit.push_back(i);
  }
  if (fit.empty()) {
    static uint32_t told = ~0u;
    if (told != day) {
      told = day;
      REXLOG_INFO("[svr2011] extra universe: {} day {} - a title match is due, but no match of the show fits one", key, day);
    }
    return;
  }
  const uint32_t pick = fit[(day / 7) % fit.size()];  // (a different belt week by week)
  uint8_t* c = cards + pick * kCard;
  const int title = c[1];
  const bool tag = holder(title, 1) != 0x200;
  const int row = ContenderRow(title);
  // the champion(s) on side 0; against the month's number one contender(s), else the people the game booked
  std::vector<int> champions = {holder(title, 0)}, others;
  if (tag) champions.push_back(holder(title, 1));
  auto is_champion = [&](int id) { return std::find(champions.begin(), champions.end(), id) != champions.end(); };
  if (row >= 0) {
    const int a = ContenderId(base, title, 0), b = tag ? ContenderId(base, title, 1) : 0x200;
    if (a != 0x200 && !is_champion(a) && (!tag || (b != 0x200 && b != a && !is_champion(b)))) {
      others.push_back(a);
      if (tag) others.push_back(b);
    }
  }
  const bool contender = !others.empty();
  if (!contender) {
    // (the booked people who are not the champions: side 1's first, then side 0's)
    for (int side = 1; side >= 0 && others.size() < champions.size(); --side)
      for (uint32_t s = 0; s < 6 && others.size() < champions.size(); ++s) {
        const uint8_t* q = c + 16 + s * 12;
        const int id = id_at(q);
        if (id != 0x200 && q[3] == side && !is_champion(id) && std::find(others.begin(), others.end(), id) == others.end()) others.push_back(id);
      }
  }
  if (others.size() != champions.size()) return;
  uint32_t c0 = 0, c1 = 0;
  for (uint32_t s = 0; s < 6; ++s) {
    uint8_t* q = c + 16 + s * 12;
    if (id_at(q) == 0x200) continue;
    const int id = q[3] == 0 ? champions[std::min<size_t>(c0++, champions.size() - 1)] : others[std::min<size_t>(c1++, others.size() - 1)];
    q[0] = uint8_t(id >> 8), q[1] = uint8_t(id);
  }
  c[4] = uint8_t((c[4] & ~2) | 1);
  if (c[5] == 10) c[5] = 0;  // (not a contender's match any more)
  REXLOG_INFO("[svr2011] extra universe: {} day {} match {} - a title match for title {}: champion {} against {} {}", key, day, pick + 1, title,
              champions[0], contender ? "the number one contender" : "the booked challenger", others[0]);
}
}  // namespace svr2011

// ---- pick the winner. sub_825AE520(this, show type, week, match, winner's slot, loser's slot, r9) writes a match's
// result into its card: the winner's side gets the winning place, the loser's the losing one (slot 6 = none; both 6:
// a draw; the 30-man form: the winner's index). A simulated match comes through it with the game's own pick; with a
// side picked in the hub (ExtraUniversePickCommit) the slots are turned so that side wins. The after-match passes
// (titles, contenders, points) then read the card as usual.
REX_EXTERN(__imp__sub_825AE520);
bool CawName(PPCContext& ctx, uint8_t* base, uint32_t slot, std::string* name, uint32_t* id);  // (superstar_mods.cpp)
namespace svr2011 {
namespace {
std::atomic<int> g_sim_pick{-1};  // (the card's side value that wins - +19 of the person's 12 bytes)
std::chrono::steady_clock::time_point g_sim_pick_at{};
std::atomic<uint32_t> g_matches_page{0};  // (the MATCHES list's page object - sub_824970D8's r3)
// The MATCHES list's cursor card: the page's own copy (sub_82497CD0 and the list's draw: +56 the cursor's row, +60
// the rows, +4732 the rows' copy numbers, the copies of 88 bytes from +3984 - the game reads +3987, a copy's state).
// Its people's ids and sides, with a key for "the same match under the cursor".
struct CursorMatch {
  uint64_t key = 0;
  std::vector<int> ids, sides;  // (the card's slots in use: id, side)
  std::vector<int> order;       // (the sides as drawn, left to right)
};
bool ReadCursorMatch(uint8_t* base, CursorMatch* out) {
  const uint32_t page = g_matches_page.load();
  if (!page) return false;
  const uint32_t rows = Rd32(base + page + 60), row = Rd32(base + page + 56);
  if (rows == 0 || rows > 8 || row >= rows) return false;
  const uint32_t copy = Rd32(base + page + 4732 + row * 4);
  if (copy >= 16) return false;
  const uint8_t* card = base + page + 3984 + copy * kCard;
  if (card[3] != 1) return false;  // (booked and not played: what SIMULATE can take)
  out->key = uint64_t(page) << 32 | row << 16 | copy;
  for (uint32_t s = 0; s < 6; ++s) {
    const int id = int(card[16 + s * 12] << 8 | card[16 + s * 12 + 1]);
    if (id == 0x200) continue;
    out->ids.push_back(id), out->sides.push_back(card[16 + s * 12 + 3]);
    out->key = out->key * 1000003u + uint64_t(id) * 7 + s;
  }
  std::vector<int> sides = out->sides;
  std::sort(sides.begin(), sides.end());
  sides.erase(std::unique(sides.begin(), sides.end()), sides.end());
  if (sides.size() < 2) return false;
  // (one wrestler a side, as the list draws them - seen in hidden runs: a Triple Threat's slot 0 on its own line on
  // top, slot 1 below on the left, slot 2 on the right; a Fatal 4-Way's slots 0 and 2 on the left, 1 and 3 on the
  // right. Two sides - singles, tag teams, handicap: side 0 on the left as before.)
  const bool singles = sides.size() == out->ids.size();
  if (singles && out->ids.size() == 3) out->order = {out->sides[1], out->sides[0], out->sides[2]};
  else if (singles && out->ids.size() == 4) out->order = {out->sides[0], out->sides[2], out->sides[1], out->sides[3]};
  else out->order = sides;
  return true;
}
std::mutex g_pick_mutex;
uint64_t g_pick_key = 0;
int g_pick_pos = -1;  // (the place in CursorMatch::order; -1 none chosen)
// A Created Superstar's name (ids 0-49 are not in the roster records RosterNameOf reads): the created roster's
// records by slot (CawName), looked up at each LB / RB press - not kept: a renamed, deleted or replaced Created
// Superstar or another save loaded shows its name as it is now.
std::string CreatedName(PPCContext* ctx, uint8_t* base, int id) {
  std::string seen;  // (none found: what the created roster has - the log line below)
  for (uint32_t slot = 0; ctx && slot < 50; ++slot) {
    std::string n;
    uint32_t got = 0;
    const bool ok = CawName(*ctx, base, slot, &n, &got);
    if (ok && int(got) == id) return n;
    if (ok && seen.size() < 300) seen += fmt::format(" {}:{}={}", slot, got, n);
  }
  REXLOG_INFO("[svr2011] extra universe: pick the winner - no Created Superstar with id {} (created roster{}; {})", id,
              ctx && Rd32(base + 0x82EDEA88) ? "" : " not loaded", seen.empty() ? "no names" : "slot:id=name" + seen);
  return {};
}
// The chosen side's labels for the hint and the log: its names in full ("A & B"), each name shortened (its last
// word - the last two when the last is 1-2 letters or JR. / SR. / II / III: TRIPLE H, REY MYSTERIO JR.), the
// save's team name (a team of two or more: its team table, 70 records of 270 bytes at save + 0xF5C8 - a count,
// five ids, the name at +0x50), and where the card draws the side - for a name not found (never "#0").
struct SideLabels {
  std::string full, shorter, team, place;
  bool missing = false;
};
std::string ShortName(const std::string& n) {
  std::vector<std::string> words;
  for (size_t at = 0; at < n.size();) {
    const size_t sp = std::min(n.find(' ', at), n.size());
    if (sp > at) words.push_back(n.substr(at, sp - at));
    at = sp + 1;
  }
  if (words.size() < 2) return n;
  std::string last = words.back();
  for (char& ch : last) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  const bool tail = last.size() <= 2 || last == "JR." || last == "SR." || last == "JR" || last == "SR" || last == "II" || last == "III";
  return tail ? words[words.size() - 2] + " " + words.back() : words.back();
}
SideLabels SideNames(PPCContext* ctx, uint8_t* base, const CursorMatch& m, int side) {
  SideLabels out;
  std::vector<int> ids;
  for (size_t i = 0; i < m.ids.size(); ++i)
    if (m.sides[i] == side) ids.push_back(m.ids[i]);
  for (int id : ids) {
    std::string n = ExtraUniversePersonName(base, id);
    if (n.empty() && id < 50) n = CreatedName(ctx, base, id);
    if (n.empty()) out.missing = true, n = fmt::format("#{}", id);  // (the log only)
    out.full += (out.full.empty() ? "" : " & ") + n;
    out.shorter += (out.shorter.empty() ? "" : " & ") + ShortName(n);
  }
  if (ids.size() < 2) out.shorter.clear();  // (one wrestler: the full name, drawn smaller when long)
  const uint32_t save = Rd32(base + kSavePtr);
  for (uint32_t t = 0; ids.size() >= 2 && save && t < 70 && out.team.empty(); ++t) {
    const uint8_t* r = base + save + 0xF5C8 + t * 270;
    size_t found = 0;
    for (int k = 0; k < 5; ++k) found += std::count(ids.begin(), ids.end(), int(r[2 + k * 2] << 8 | r[3 + k * 2]));
    if (found != ids.size()) continue;
    for (uint32_t i = 0x50; i < 0x50 + 48 && r[i] >= 0x20 && r[i] < 0x7F; ++i) out.team += char(r[i]);
  }
  // (where it is drawn: m.order's place - two sides left / right; a Triple Threat left / middle (on top) / right;
  // a Fatal 4-Way's columns top / bottom)
  const int at = int(std::find(m.order.begin(), m.order.end(), side) - m.order.begin()), n = int(m.order.size());
  static const char* const k3[3] = {"LEFT", "MIDDLE", "RIGHT"};
  static const char* const k4[4] = {"TOP LEFT", "BOTTOM LEFT", "TOP RIGHT", "BOTTOM RIGHT"};
  out.place = n == 2 ? (at == 0 ? "LEFT SIDE" : "RIGHT SIDE") : n == 3 ? k3[at] : n == 4 ? k4[at] : fmt::format("SIDE {}", at + 1);
  return out;
}
SideLabels g_pick_labels;  // (the chosen side's, taken at the press - the hint shows them)
}  // namespace
void ExtraUniversePickStep(void* guest_context, uint8_t* base, int dir) {
  if (!REXCVAR_GET(extra_universe) || !base) return;
  PPCContext* const ctx = static_cast<PPCContext*>(guest_context);
  CursorMatch m;
  if (!ReadCursorMatch(base, &m)) return;
  std::lock_guard lock(g_pick_mutex);
  if (g_pick_key != m.key) g_pick_key = m.key, g_pick_pos = -1;
  const int n = int(m.order.size());
  // (a step past the left-most / right-most clears the choice - a shoulder touched by mistake: the hint is PICK
  // WINNER again and X the game's own result)
  if (g_pick_pos >= 0 && (dir < 0 ? g_pick_pos == 0 : g_pick_pos == n - 1)) {
    g_pick_pos = -1;
    REXLOG_INFO("[svr2011] extra universe: pick the winner - choice cleared (a step past the {}-most)", dir < 0 ? "left" : "right");
    return;
  }
  g_pick_pos = g_pick_pos < 0 ? (dir < 0 ? 0 : n - 1) : g_pick_pos + (dir < 0 ? -1 : 1);
  g_pick_labels = SideNames(ctx, base, m, m.order[size_t(g_pick_pos)]);
  REXLOG_INFO("[svr2011] extra universe: pick the winner - {} chosen ({} of {} as drawn, side {}, {}{})", g_pick_labels.full,
              g_pick_pos + 1, n, m.order[size_t(g_pick_pos)], g_pick_labels.place, g_pick_labels.missing ? " - a name not found" : "");
}
void ExtraUniversePickCommit(void* guest_context, uint8_t* base, int dir) {
  if (!REXCVAR_GET(extra_universe) || !base) return;
  CursorMatch m;
  if (!ReadCursorMatch(base, &m)) return;
  bool chosen;
  {
    std::lock_guard lock(g_pick_mutex);
    chosen = g_pick_key == m.key && g_pick_pos >= 0;
  }
  if (!chosen && dir == 0) return;  // (X alone, nothing chosen: the game's own result)
  if (!chosen) ExtraUniversePickStep(guest_context, base, dir);  // (no choice on this match yet: the shoulder's end, as before)
  std::lock_guard lock(g_pick_mutex);
  if (g_pick_key != m.key || g_pick_pos < 0) return;
  const int side = m.order[size_t(g_pick_pos)];
  g_sim_pick_at = std::chrono::steady_clock::now();
  g_sim_pick = side;
  REXLOG_INFO("[svr2011] extra universe: pick the winner - {} (side {}), for the match simulated next", g_pick_labels.full, side);
  g_pick_pos = -1, g_pick_key = 0;  // (the match gets its result: no choice left on the row)
}
void ExtraUniversePickClear() {
  std::lock_guard lock(g_pick_mutex);
  g_pick_key = 0, g_pick_pos = -1;
}
std::string ExtraUniversePickHint(void* guest_context, uint8_t* base, size_t fits, size_t most) {
  if (!REXCVAR_GET(extra_universe) || !base) return {};
  CursorMatch m;
  if (!ReadCursorMatch(base, &m)) return {};
  std::lock_guard lock(g_pick_mutex);
  if (g_pick_key != m.key) g_pick_key = 0, g_pick_pos = -1;  // (the cursor on another match: the choice goes)
  if (g_pick_pos < 0) return {};
  (void)guest_context;
  // (the first that fits at full size: the names, shortened, the team; then the same at the smallest; then cut;
  // a name not found: where it is drawn)
  const SideLabels& l = g_pick_labels;
  std::vector<std::string> tries;
  if (l.missing) tries = {l.place};
  else tries = {l.full, l.shorter, l.team};
  for (const size_t limit : {fits, most})
    for (const std::string& t : tries)
      if (!t.empty() && t.size() <= limit) return t;
  const std::string& first = tries.front();
  return most > 3 && first.size() > most ? first.substr(0, most - 3) + "..." : first;
}
}  // namespace svr2011
namespace svr2011 {
namespace {
std::vector<uint32_t> ShowRows(uint8_t* base, int type, uint32_t week);  // (the more-than-8 part, below)
}  // namespace
}  // namespace svr2011
REX_HOOK_RAW(sub_825AE520) {
  using namespace svr2011;
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (log)
    REXLOG_INFO("[svr2011] universe log: test - result writer: show type {}, week {}, match {}, winner slot {}, loser slot {}, r9 {} (from {:08X})",
                ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, uint32_t(ctx.lr));
  const int side = g_sim_pick.exchange(-1);
  if (side >= 0 && std::chrono::steady_clock::now() - g_sim_pick_at < std::chrono::seconds(5) && ctx.r7.u32 < 6 && ctx.r8.u32 < 6) {
    const uint32_t type = ctx.r4.u32;
    // (row `match` of the show's week as the game lists it: the regular cards, the added ones - matches 5-8 - and
    // ours past 8. ExtraUniverseCardAt knew the regular cards only: a pick on an added match found no card.)
    const std::vector<uint32_t> rows = ShowRows(base, int(type), ctx.r5.u32);
    const uint8_t* card = ctx.r6.u32 < rows.size() ? base + rows[ctx.r6.u32] : nullptr;
    const bool big = card && ((card[0] >= 20 && card[0] <= 24) || card[0] == 86);
    if (card && !big && card[3] != 2) {
      auto side_of = [&](uint32_t slot) { return int(card[16 + slot * 12 + 3]); };
      const uint32_t won = ctx.r7.u32, lost = ctx.r8.u32;
      if (side_of(won) != side) {
        uint32_t take = 6;
        if (side_of(lost) == side) take = lost;
        for (uint32_t s = 0; s < 6 && take == 6; ++s)
          if ((card[16 + s * 12] << 8 | card[16 + s * 12 + 1]) != 0x200 && side_of(s) == side) take = s;
        if (take < 6) {
          ctx.r7.u64 = take, ctx.r8.u64 = won;
          REXLOG_INFO("[svr2011] extra universe: pick the winner - match {}: side {} wins (slot {} over slot {}; the game had slot {})",
                      ctx.r6.u32 + 1, side, take, won, won);
        }
      } else {
        REXLOG_INFO("[svr2011] extra universe: pick the winner - match {}: side {} wins (the game's own result)", ctx.r6.u32 + 1, side);
      }
    }
  }
  __imp__sub_825AE520(ctx, base);
}

// ---- test aid (SVR2011_TEST_UNIVERSE_LOG): sub_82721620(r3, r4, r5, .., r8) makes a task of 1680 bytes (built by
// sub_82721478) that holds the game's USB-keyboard DEVICE object (class at 0x8274A310: it polls the keystrokes the
// port's PC typing feeds). It runs once, seconds after start-up, with what look like text lengths (31, 79, 80) -
// it is not the on-screen keyboard being opened (EXTRA_UNIVERSE.md 27). Logged with the caller and the guest
// stack's return addresses. Nothing is changed.
REX_EXTERN(__imp__sub_82721620);
REX_HOOK_RAW(sub_82721620) {
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (log) {
    std::string stack;
    uint32_t sp = ctx.r1.u32;
    for (int i = 0; i < 10 && sp > 0x10000; ++i) {  // (the back chain: each frame's saved link register at -8)
      const uint32_t up = svr2011::Rd32(base + sp);
      // (a frame above this one, in the same 64 KB of the stack: its top is the end of mapped memory)
      if (up <= sp || up - sp > 0x4000 || (up >> 16) != (ctx.r1.u32 >> 16) || (up & 0xFFFF) > 0xFFF0) break;
      stack += fmt::format(" {:08X}", svr2011::Rd32(base + up - 8));
      sp = up;
    }
    auto text = [&](uint32_t at) {
      std::string t;
      if ((at >> 24) == 0x82 || (at >> 28) == 0xA || (at >> 28) == 7)
        for (uint32_t i = 0; i < 24; ++i) {
          const char ch = char(base[at + i]);
          if (ch < 0x20 || ch > 0x7E) break;
          t += ch;
        }
      return t;
    };
    REXLOG_INFO("[svr2011] universe log: test - name entry opened: r3 {:08X} r4 {:08X} \"{}\" r5 {:08X} \"{}\" r6 {:08X} r7 {:08X} r8 {:08X} from {:08X}; stack{}",
                ctx.r3.u32, ctx.r4.u32, text(ctx.r4.u32), ctx.r5.u32, text(ctx.r5.u32), ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, uint32_t(ctx.lr), stack);
  }
  __imp__sub_82721620(ctx, base);
}

// ---- divisions. The game's own rule is sub_828BD9D0(person, title, mode): may the person go after the title (the
// women's titles for women, the cruiserweight title by weight, the rest open). Universe asks it for a title's
// contenders (sub_825AF0F0), in sub_825AFFD8 and in the booking job (sub_825C9F98); its other callers are title
// screens outside Universe. A division is one more "no", for the Universe callers only.
REX_EXTERN(__imp__sub_828BD9D0);
namespace svr2011 {
namespace {
std::map<int, int> g_divisions;  // id -> 1 world, 2 mid-card
bool g_divisions_read = false;
// A created division (CREATE DIVISION; EXTRA_UNIVERSE.md 40): a named group of a show's superstars around one title
// of the show - only its members go after that title; closed: its members go after no other singles title; matches:
// the show's extra matches put members against members. Lines "division:<name>|<show>|<title>|<closed>|<matches>|<ids>".
struct Division {
  std::string name, show;
  int title = -1;
  bool closed = false, matches = true;
  std::vector<int> members;
};
std::vector<Division> g_created_divisions;
fs::path DivisionsFile() { return g_belts_file.parent_path() / "extra_divisions.txt"; }
bool HasId(const std::vector<int>& v, int id) { return std::find(v.begin(), v.end(), id) != v.end(); }
void ReadDivisions() {
  g_divisions_read = true;
  g_divisions.clear();
  g_created_divisions.clear();
  std::ifstream in(DivisionsFile());
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (line.rfind("division:", 0) == 0) {
      std::vector<std::string> f;
      for (size_t at = 9;;) {
        const size_t bar = line.find('|', at);
        f.push_back(line.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
        if (bar == std::string::npos) break;
        at = bar + 1;
      }
      if (f.size() < 6) continue;
      Division d;
      d.name = f[0], d.show = f[1], d.title = std::atoi(f[2].c_str()), d.closed = f[3] == "1", d.matches = f[4] != "0";
      for (const char* at = f[5].c_str(); *at;) {
        const int id = std::atoi(at);
        if (id >= 0 && id < 0x200 && !HasId(d.members, id)) d.members.push_back(id);
        at = std::strchr(at, ',');
        if (!at) break;
        ++at;
      }
      if (!d.name.empty() && d.title >= 0 && d.title <= 13) g_created_divisions.push_back(std::move(d));
      continue;
    }
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const std::string v = Lower(Trim(line.substr(eq + 1)));
    const int id = std::atoi(line.c_str());
    if (id >= 0 && id < 0x200 && (v == "world" || v == "mid-card")) g_divisions[id] = v == "world" ? 1 : 2;
  }
}
// The class of a title for the divisions: 0 world, 2 mid-card, else another (the belt table when it is ours).
int DivisionClass(int title) {
  const int own = ExtraUniverseBeltClass(uint32_t(title));
  if (own >= 0) return own;
  return title == 0 || title == 1 ? 0 : title == 4 || title == 5 ? 2 : 4;
}
}  // namespace

std::vector<ExtraPerson> ExtraUniversePeople(uint8_t* base) {
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  std::vector<ExtraPerson> out;
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32, kName = 34;  // (the roster: test_match.cpp)
  for (uint32_t id = 0; id < 0x200; ++id) {
    const uint32_t index = RosterIndex(base, id);
    if (index >= 512) continue;
    const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
    if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != id || !r[kName]) continue;
    ExtraPerson p;
    p.id = int(id);
    p.name.assign(reinterpret_cast<const char*>(r + kName), strnlen(reinterpret_cast<const char*>(r + kName), 31));
    const auto it = g_divisions.find(p.id);
    p.division = it == g_divisions.end() ? 0 : it->second;
    out.push_back(std::move(p));
  }
  return out;
}

void WriteDivisionsFile();
void ExtraUniverseSetDivision(int id, int division) {
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  if (division == 1 || division == 2) g_divisions[id] = division;
  else g_divisions.erase(id);
  WriteDivisionsFile();
}
void WriteDivisionsFile() {  // (the lock held)
  std::error_code ec;
  fs::create_directories(DivisionsFile().parent_path(), ec);
  std::ofstream out(DivisionsFile(), std::ios::binary | std::ios::trunc);
  out << "# Extra Universe Mode - divisions (EDIT UNIVERSE -> EDIT CHAMPIONSHIPS -> DIVISIONS in the game):\n"
         "# <superstar's id>=<world | mid-card> - the only singles title class the superstar goes after. Left out: both.\n"
         "# CREATE -> CREATE DIVISION: division:<name>|<show>|<title>|<closed 1>|<matches among its own 1>|<members' ids>\n";
  for (const auto& [who, d] : g_divisions) out << who << "=" << (d == 1 ? "world" : "mid-card") << "\n";
  for (const Division& d : g_created_divisions) {
    out << "division:" << d.name << "|" << d.show << "|" << d.title << "|" << (d.closed ? 1 : 0) << "|" << (d.matches ? 1 : 0) << "|";
    for (size_t i = 0; i < d.members.size(); ++i) out << (i ? "," : "") << d.members[i];
    out << "\n";
  }
}
}  // namespace svr2011
REX_HOOK_RAW(sub_828BD9D0) {
  using namespace svr2011;
  const uint32_t person = ctx.r3.u32, title = ctx.r4.u32, from = uint32_t(ctx.lr);
  __imp__sub_828BD9D0(ctx, base);
  if (!ctx.r3.u32 || from < 0x825A0000 || from >= 0x825D0000 || !REXCVAR_GET(extra_universe)) return;  // (Universe's code only)
  int division = 0;
  bool out_of_division = false, closed_out = false;
  {
    std::lock_guard lock(g_mutex);
    if (!g_divisions_read) ReadDivisions();
    const auto it = g_divisions.find(int(person));
    if (it != g_divisions.end()) division = it->second;
    // (the created divisions: a division's title is its members' alone; a closed division's members go after no other
    // singles title. A title's holder is never refused: the belt is his)
    if (title <= 13 && !g_created_divisions.empty()) {
      const uint32_t save = Rd32(base + kSavePtr);
      const uint8_t* h = save ? base + save + 0x7CD70 + title * 4 : nullptr;
      const bool holder = h && ((h[0] << 8 | h[1]) == int(person) || (h[2] << 8 | h[3]) == int(person));
      bool titled = false, member = false;
      for (const Division& d : g_created_divisions) {
        if (d.title == int(title)) titled = true, member |= HasId(d.members, int(person));
        if (d.closed && d.title != int(title) && !kTitleWords[title].tag && HasId(d.members, int(person))) closed_out = true;
      }
      out_of_division = !holder && titled && !member;
      closed_out = closed_out && !holder;
    }
  }
  if (out_of_division || closed_out) {
    static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
    static int told = 0;
    if (log && told < 40) {
      ++told;
      REXLOG_INFO("[svr2011] universe log: test - created division: person {} is not for title {} ({}; asked from {:08X})", person, title,
                  out_of_division ? "the title is a division's, he is not in it" : "he is in a closed division for another title", from);
    }
    ctx.r3.u64 = 0;
    return;
  }
  if (!division || title > 13) return;
  const int cls = DivisionClass(int(title));
  if ((division == 2 && cls == 0) || (division == 1 && cls == 2)) {
    static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
    static int told = 0;
    if (log && told < 40) {
      ++told;
      REXLOG_INFO("[svr2011] universe log: test - division: person {} ({}) is not for title {} (asked from {:08X})", person,
                  division == 1 ? "world" : "mid-card", title, from);
    }
    ctx.r3.u64 = 0;
  }
}

// ---- test aid (SVR2011_TEST_UNIVERSE_LOG): the small functions round the menu helper task (the one that holds the
// on-screen keyboard), each logged once per caller with its register arguments - to find which one a screen calls
// to open the keyboard (the hub's TEAMS page opens it: EXTRA_UNIVERSE.md 27.3). Registers only; nothing is read
// from memory and nothing is changed.
namespace svr2011 {
namespace {
void HelperCallLog(const char* name, PPCContext& ctx) {
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (!log) return;
  static std::mutex m;
  static std::vector<uint64_t> seen;
  const uint64_t key = uint64_t(uint32_t(ctx.lr)) << 32 | uint32_t(reinterpret_cast<uintptr_t>(name));
  {
    std::lock_guard lock(m);
    if (std::find(seen.begin(), seen.end(), key) != seen.end() || seen.size() >= 200) return;
    seen.push_back(key);
  }
  REXLOG_INFO("[svr2011] universe log: test - menu helper {} from {:08X}: r3 {:08X} r4 {:08X} r5 {:08X} r6 {:08X} r7 {:08X} (keyboard open: {})", name,
              uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, GameKeyboardOpen());
}
}  // namespace
}  // namespace svr2011
REX_EXTERN(__imp__sub_827216E0);
REX_HOOK_RAW(sub_827216E0) {
  svr2011::HelperCallLog("sub_827216E0", ctx);
  __imp__sub_827216E0(ctx, base);
}
REX_EXTERN(__imp__sub_82721748);
REX_HOOK_RAW(sub_82721748) {
  svr2011::HelperCallLog("sub_82721748", ctx);
  __imp__sub_82721748(ctx, base);
}
REX_EXTERN(__imp__sub_827217C0);
REX_HOOK_RAW(sub_827217C0) {
  svr2011::HelperCallLog("sub_827217C0", ctx);
  __imp__sub_827217C0(ctx, base);
}
REX_EXTERN(__imp__sub_82721830);
REX_HOOK_RAW(sub_82721830) {
  svr2011::HelperCallLog("sub_82721830", ctx);
  __imp__sub_82721830(ctx, base);
}
REX_EXTERN(__imp__sub_827218A8);
REX_HOOK_RAW(sub_827218A8) {
  svr2011::HelperCallLog("sub_827218A8", ctx);
  __imp__sub_827218A8(ctx, base);
}
REX_EXTERN(__imp__sub_82721940);
REX_HOOK_RAW(sub_82721940) {
  svr2011::HelperCallLog("sub_82721940", ctx);
  __imp__sub_82721940(ctx, base);
}
REX_EXTERN(__imp__sub_82721A38);
REX_HOOK_RAW(sub_82721A38) {
  svr2011::HelperCallLog("sub_82721A38", ctx);
  __imp__sub_82721A38(ctx, base);
}
REX_EXTERN(__imp__sub_82721AB8);
REX_HOOK_RAW(sub_82721AB8) {
  svr2011::HelperCallLog("sub_82721AB8", ctx);
  __imp__sub_82721AB8(ctx, base);
}
REX_EXTERN(__imp__sub_82721B10);
REX_HOOK_RAW(sub_82721B10) {
  svr2011::HelperCallLog("sub_82721B10", ctx);
  __imp__sub_82721B10(ctx, base);
}
REX_EXTERN(__imp__sub_82721B80);
REX_HOOK_RAW(sub_82721B80) {
  svr2011::HelperCallLog("sub_82721B80", ctx);
  __imp__sub_82721B80(ctx, base);
}
REX_EXTERN(__imp__sub_82721BF0);
REX_HOOK_RAW(sub_82721BF0) {
  svr2011::HelperCallLog("sub_82721BF0", ctx);
  __imp__sub_82721BF0(ctx, base);
}

// ---- typing a name, the way the hub's TEAMS page asks for a team's new name (sub_824A4D78, its three steps):
//  1. a text-input object: 108 bytes from the game's heap (sub_82150000) built by sub_82730EC8(obj, 53), with the
//     object's own heap made current round it (sub_8269A178 / sub_8269A478 / sub_8269AC60) and one word set in
//     the part it points to at +20;
//  2. once sub_82356128(obj) says it is ready: sub_82731E40(obj, -1, 1, the text to start from, the buffer, its
//     size, the most characters, 0) - the on-screen keyboard opens;
//  3. each frame sub_8272D4C8(obj): 1 the text is in the buffer, 2 cancelled; then the object is ended through its
//     first virtual function (obj, 1).
// The port does the same from the pad hook, with a buffer of its own (EDIT SHOWS: Y on a custom show's page).
REX_EXTERN(__imp__sub_8269A178);
REX_EXTERN(__imp__sub_8269A478);
REX_EXTERN(__imp__sub_8269AC60);
REX_EXTERN(__imp__sub_82150000);
REX_EXTERN(__imp__sub_82730EC8);
REX_EXTERN(__imp__sub_82356128);
REX_EXTERN(__imp__sub_82731E40);
REX_EXTERN(__imp__sub_8272D4C8);
namespace svr2011 {
namespace {
std::atomic<int> g_typing{0};      // 0 none, 1 the object made (waiting for "ready"), 2 the keyboard asked for
uint32_t g_type_object = 0;        // (the text-input object; the game thread only)
uint32_t g_type_room = 0;          // (guest memory: the buffer, 128 bytes, then the text to start from, 64)
std::chrono::steady_clock::time_point g_typing_at{};

uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), std::initializer_list<uint64_t> args) {
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u64 - 2048;
  uint64_t* regs[] = {&ctx.r3.u64, &ctx.r4.u64, &ctx.r5.u64, &ctx.r6.u64, &ctx.r7.u64, &ctx.r8.u64, &ctx.r9.u64, &ctx.r10.u64};
  size_t i = 0;
  for (const uint64_t v : args) *regs[i++] = v;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = was;
  return result;
}
void EndTyping(PPCContext& ctx, uint8_t* base) {
  const uint32_t obj = g_type_object;
  g_type_object = 0;
  g_typing = 0;
  if (!obj) return;
  const PPCContext was = ctx;  // (its first virtual function: the end, and its memory given back)
  ctx.r1.u64 = was.r1.u64 - 2048;
  ctx.r3.u64 = obj, ctx.r4.u64 = 1;
  ctx.ctr.u64 = Rd32(base + Rd32(base + obj));
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  ctx = was;
}
}  // namespace

bool ExtraUniverseTypeStart(void* guest_context, uint8_t* base, const std::string& start_from) {
  if (!guest_context || !g_memory || g_typing.load() || GameKeyboardOpen()) return false;
  const uint32_t root = Rd32(base + 0x82EDE628);  // (the hub's own object: its heap is the one to make ours in)
  if (!root) return false;
  if (!g_type_room) g_type_room = g_memory->SystemHeapAlloc(128 + 64);
  if (!g_type_room) return false;
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const uint32_t heap = Call(ctx, base, __imp__sub_8269A178, {root});
  const uint32_t before = Call(ctx, base, __imp__sub_8269A478, {});
  Call(ctx, base, __imp__sub_8269AC60, {heap});
  uint32_t obj = Call(ctx, base, __imp__sub_82150000, {108});
  if (obj) {
    obj = Call(ctx, base, __imp__sub_82730EC8, {obj, 53});
    if (obj) Wr32(base + Rd32(base + obj + 20) + 220, Rd32(base + 0x82E3D8D4));
  }
  Call(ctx, base, __imp__sub_8269AC60, {before});
  if (!obj) return false;
  std::memset(base + g_type_room, 0, 128 + 64);
  std::strncpy(reinterpret_cast<char*>(base + g_type_room + 128), start_from.c_str(), 63);
  // (the text to start from, in the buffer too: with it only as the call's own argument the field came up empty)
  std::strncpy(reinterpret_cast<char*>(base + g_type_room), start_from.c_str(), 21);
  g_type_object = obj;
  g_typing_at = std::chrono::steady_clock::now();
  g_typing = 1;
  REXLOG_INFO("[svr2011] extra universe: typing - the text input made ({:08X})", obj);
  return true;
}

bool ExtraUniverseTyping() { return g_typing.load() != 0; }

bool ExtraUniverseTyped(void* guest_context, uint8_t* base, std::string* text) {
  const int state = g_typing.load();
  if (!state || !guest_context) return false;
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const uint32_t obj = g_type_object;
  text->clear();
  if (state == 1) {
    if (Call(ctx, base, __imp__sub_82356128, {obj})) {
      Call(ctx, base, __imp__sub_82731E40, {obj, uint64_t(int64_t(-1)), 1, g_type_room + 128, g_type_room, 128, 21, 0});
      g_typing = 2;
      REXLOG_INFO("[svr2011] extra universe: typing - the keyboard asked for");
    } else if (std::chrono::steady_clock::now() - g_typing_at > std::chrono::seconds(5)) {
      REXLOG_INFO("[svr2011] extra universe: typing - the text input never got ready");
      EndTyping(ctx, base);
      return true;
    }
    return false;
  }
  const uint32_t answer = Call(ctx, base, __imp__sub_8272D4C8, {obj});
  if (answer != 1 && answer != 2) return false;
  if (answer == 1)
    for (uint32_t i = 0; i < 127; ++i) {
      const char ch = char(base[g_type_room + i]);
      if (!ch) break;
      text->push_back(ch);
    }
  REXLOG_INFO("[svr2011] extra universe: typing - {} \"{}\"", answer == 1 ? "the text" : "cancelled", *text);
  EndTyping(ctx, base);
  return true;
}
}  // namespace svr2011

// ---- test aid (SVR2011_TEST_UNIVERSE_LOG): sub_8245A0A8(screen id) makes a menu screen's object by its number (the
// hub's "name a team" keyboard is screen 1316: the name input of section 28). Logged with the caller and the guest
// stack's return addresses (the walk stays inside the stack), to learn how the TEAMS page asks for that screen.
// Nothing is changed.
REX_EXTERN(__imp__sub_8245A0A8);
REX_HOOK_RAW(sub_8245A0A8) {
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (log) {
    std::string stack;
    uint32_t sp = ctx.r1.u32;
    for (int i = 0; i < 12 && sp > 0x10000; ++i) {
      const uint32_t up = svr2011::Rd32(base + sp);
      if (up <= sp || up - sp > 0x4000 || (up >> 16) != (ctx.r1.u32 >> 16) || (up & 0xFFFF) > 0xFFF0) break;
      stack += fmt::format(" {:08X}", svr2011::Rd32(base + up - 8));
      sp = up;
    }
    REXLOG_INFO("[svr2011] universe log: test - screen {} made (from {:08X}; stack{})", ctx.r3.s32, uint32_t(ctx.lr), stack);
  }
  __imp__sub_8245A0A8(ctx, base);
}

// ---- test aid (SVR2011_TEST_UNIVERSE_LOG): the game's ranking list of a title, sub_825B0888(this, title, out,
// max), as the rankings screen asks for it - the title, what it returns and the first records it wrote (36 bytes a
// person, read from the buffer the game just filled). For Edit Rankings (EXTRA_UNIVERSE.md 29). Nothing is changed.
REX_EXTERN(__imp__sub_825B0888);
REX_HOOK_RAW(sub_825B0888) {
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  const uint32_t title = ctx.r4.u32, out = ctx.r5.u32, max = ctx.r6.u32, from = uint32_t(ctx.lr);
  __imp__sub_825B0888(ctx, base);
  static int lines = 0;
  if (!log || lines >= 24 || !out) return;
  ++lines;
  std::string text;
  const uint32_t count = std::min<uint32_t>({ctx.r3.u32, max, 6u});
  for (uint32_t i = 0; i < count; ++i) {
    text += " |";
    for (uint32_t k = 0; k < 36; k += 4) text += fmt::format(" {:X}", svr2011::Rd32(base + out + i * 36 + k));
  }
  REXLOG_INFO("[svr2011] universe log: test - ranking list of title {} (max {}, from {:08X}): returned {}; first records (9 words each){}", title, max, from,
              ctx.r3.u32, text);
}

// ---- test aid (SVR2011_TEST_UNIVERSE_LOG): sub_827319B0, the game's "ask for a text" call (it opens the on-screen
// keyboard through the text field), logged with its object, the caller and the guest stack's return addresses (the
// walk stays inside the stack) - to see which of its eight callers the hub's TEAMS rename is. Nothing is changed.
REX_EXTERN(__imp__sub_827319B0);
REX_HOOK_RAW(sub_827319B0) {
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  if (log) {
    std::string stack;
    uint32_t sp = ctx.r1.u32;
    for (int i = 0; i < 12 && sp > 0x10000; ++i) {
      const uint32_t up = svr2011::Rd32(base + sp);
      if (up <= sp || up - sp > 0x4000 || (up >> 16) != (ctx.r1.u32 >> 16) || (up & 0xFFFF) > 0xFFF0) break;
      stack += fmt::format(" {:08X}", svr2011::Rd32(base + up - 8));
      sp = up;
    }
    REXLOG_INFO("[svr2011] universe log: test - a text asked for: object {:08X}, from {:08X}; stack{}", ctx.r3.u32, uint32_t(ctx.lr), stack);
  }
  __imp__sub_827319B0(ctx, base);
}

// ---- rankings. sub_825B0888(this, title, out, max) fills the title's ranking - a record of 36 bytes a line: five
// ids (0x200 none), how many, the rank value, the points now and at the last snapshot - and returns the number of
// lines; `this` is only used for this + 4 = the Universe block. sub_825B7660(id) is a superstar's place (-1 none);
// a place's entry is 24 bytes from the block's +16, with the points for class 0 world at +0, 1 tag at +4, 2
// mid-card at +2, 3 women's at +6 (UNIVERSE.md 3.1).
REX_EXTERN(__imp__sub_825B7660);
namespace svr2011 {
namespace {
std::string RosterNameOf(uint8_t* base, uint32_t id) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32, kName = 34;  // (the roster: test_match.cpp)
  const uint32_t index = RosterIndex(base, id);
  if (index >= 512) return {};
  const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
  if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != id) return {};
  return std::string(reinterpret_cast<const char*>(r + kName), strnlen(reinterpret_cast<const char*>(r + kName), 31));
}
}  // namespace
std::string ExtraUniversePersonName(uint8_t* base, int id) { return id < 0 ? std::string() : RosterNameOf(base, uint32_t(id)); }
std::string ExtraUniverseChampionNames(uint8_t* base, int title) {
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save || title < 0 || title > 13) return std::string();
  std::string names;
  for (uint32_t n = 0; n < 2; ++n) {
    const uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4 + n * 2;  // (14 titles x 2 u16 ids, 0x200 none)
    const uint32_t id = uint32_t(h[0]) << 8 | h[1];
    if (id != 0x200) names += (names.empty() ? "" : " & ") + RosterNameOf(base, id);
  }
  return names;
}
namespace {
int PlaceOf(PPCContext& ctx, uint8_t* base, int id) {
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u64 - 1024;
  ctx.r3.u64 = uint32_t(id);
  __imp__sub_825B7660(ctx, base);
  const int place = ctx.r3.s32;
  ctx = was;
  return place;
}
}  // namespace

std::vector<ExtraRank> ExtraUniverseRanking(void* guest_context, uint8_t* base, int title) {
  std::vector<ExtraRank> out;
  const uint32_t save = Rd32(base + kSavePtr);
  if (!guest_context || !save || !g_memory || title < 0 || title > 13) return out;
  constexpr uint32_t kMax = 50, kRecord = 36;
  static uint32_t room = 0;  // (guest memory: a stand-in `this` of 8 bytes, then the records)
  if (!room) room = g_memory->SystemHeapAlloc(8 + (kMax + 2) * kRecord);
  if (!room) return out;
  Wr32(base + room, 0);
  Wr32(base + room + 4, save + kUniverse);
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u64 - 1024;
  ctx.r3.u64 = room, ctx.r4.u64 = uint32_t(title), ctx.r5.u64 = room + 8, ctx.r6.u64 = kMax;
  __imp__sub_825B0888(ctx, base);
  const uint32_t count = std::min<uint32_t>(ctx.r3.u32, kMax);
  ctx = was;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = base + room + 8 + i * kRecord;
    if (Rd32(r + 20) != 1) continue;  // (a team's line: singles titles only here)
    ExtraRank one;
    one.id = int(Rd32(r)), one.value = int(Rd32(r + 24)), one.points = int(Rd32(r + 28));
    one.name = RosterNameOf(base, uint32_t(one.id));
    if (one.name.empty()) one.name = fmt::format("#{}", one.id);
    out.push_back(std::move(one));
  }
  return out;
}

// Whose order the RANKINGS page can show: "" as the save has it now (the day's show), "*base" the base shows' while
// a show's own set is in the save, then each show that has a set of its own and is not the one in the save.
std::vector<std::string> ExtraUniverseRankSets() {
  std::lock_guard lock(g_mutex);
  std::vector<std::string> out;
  out.push_back("");
  if (g_point_stash.valid) out.push_back("*base");
  for (const auto& [name, set] : g_point_sets)
    if (!(g_point_stash.valid && g_point_stash.show == name)) out.push_back(name);
  return out;
}

// A title's ranking by another set of points than the one in the save: the set is put into the place entries for
// the length of the game's own list call and taken out again - the game orders it, as on its own screen.
std::vector<ExtraRank> ExtraUniverseRankingOf(void* guest_context, uint8_t* base, int title, const std::string& set) {
  if (set.empty()) return ExtraUniverseRanking(guest_context, base, title);
  Points now{}, view{};
  {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    if (!p) return {};
    now = ReadPoints(p);
    view = g_point_stash.valid ? g_point_stash.base : now;
    if (set != "*base") {
      const auto it = g_point_sets.find(set);
      if (it == g_point_sets.end()) return {};
      for (uint32_t i = 0; i < kPlaces; ++i)
        if (it->second.touched[i]) std::memcpy(&view[i * kPlacePoints], &it->second.values[i * kPlacePoints], kPlacePoints);
    }
    WritePoints(p, view);
  }
  std::vector<ExtraRank> out = ExtraUniverseRanking(guest_context, base, title);  // (not under the lock: the list asks the divisions' hook)
  {
    std::lock_guard lock(g_mutex);
    if (uint8_t* p = Block(base)) WritePoints(p, now);
  }
  return out;
}

bool ExtraUniverseRankSwap(void* guest_context, uint8_t* base, int title, const ExtraRank& upper, const ExtraRank& lower) {
  const uint32_t save = Rd32(base + kSavePtr);
  if (!guest_context || !save || upper.value >= 1000 || lower.value >= 1000) return false;  // (not the champion)
  const int cls = DivisionClass(title);
  if (cls != 0 && cls != 2 && !(title == 7 || title == 11)) return false;
  const uint32_t at = cls == 0 ? 0u : cls == 2 ? 2u : 6u;  // (world, mid-card, women's)
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  const int pu = PlaceOf(ctx, base, upper.id), pl = PlaceOf(ctx, base, lower.id);
  if (pu < 0 || pl < 0 || pu >= 150 || pl >= 150) return false;
  uint8_t* eu = base + save + kUniverse + 16 + uint32_t(pu) * 24 + at;
  uint8_t* el = base + save + kUniverse + 16 + uint32_t(pl) * 24 + at;
  int high = eu[0] << 8 | eu[1], low = el[0] << 8 | el[1];
  if (high < low) std::swap(high, low);
  if (high == low) {  // (a tie: one point apart, inside 1-998)
    if (high < 998) ++high;
    else --low;
  }
  // the lower one of the two gets the higher points, the upper one the lower
  el[0] = uint8_t(high >> 8), el[1] = uint8_t(high);
  eu[0] = uint8_t(low >> 8), eu[1] = uint8_t(low);
  REXLOG_INFO("[svr2011] extra universe: rankings - title {}: {} ({}) above {} ({}) now, points {} / {}", title, lower.name, lower.id, upper.name, upper.id,
              high, low);
  return true;
}
}  // namespace svr2011

// ---- tournaments (the user's items 6 and 5; EXTRA_UNIVERSE.md 36). The port's own: a bracket of 4 or 8 on a weekly
// show, one round a week as that night's added matches (four slots a night: a round of more takes two nights), an
// optional qualifying night before it, and a final that the game itself gives its meaning - a "#1 contender's" card
// (kind 10) or a title match for a vacant belt. State: Saves\.universe\extra_tournaments.txt, a line a tournament.
// One at a time for a show; several across shows.
namespace svr2011 {
namespace {
struct Tournament {
  std::string name, show;     // (show: the settings' key - raw, smackdown, superstars, show:<token>)
  int title = 0, prize = 0;   // (prize: 0 the title's #1 contender, 1 the title itself - a vacant belt)
  int size = 4;
  bool qualifying = false;
  int stage = 0;              // (0 the first night's list - the qualifying night's when there is one)
  int pos = 0;                // (the next pair of `alive` to be fought)
  std::vector<int> alive;     // (this stage's people, pair by pair)
  std::vector<int> winners;   // (through to the next stage so far)
  uint32_t placed_day = 0;    // (the day its matches are on the cards now; 0 none)
  int placed_table = 0, placed = 0;  // (the added table and how many pairs from `pos`)
  int winner = -1;            // (the tournament's)
  uint32_t made_day = 0;      // (no night on the day it was made: its people can still be changed that day)
  uint32_t changed_day = 0;   // (the last day a night was put on the cards or its results were read)
};
std::vector<Tournament> g_tournaments;
bool g_tournaments_read = false;
// A rivalry (CREATE RIVALRY; EXTRA_UNIVERSE.md 39): two superstars of a show from the day it is made to the next
// pay-per-view their brand is on. Kept in the tournaments' files - lines "#rivalry|..." (a comment to a build
// without them) - so it goes with each save as the brackets do.
struct Rivalry {
  std::string name, show;    // (show: the settings' key - raw, smackdown, superstars, show:<token>)
  int a = 0x200, b = 0x200;
  int rule = 0;              // (the final's match rule)
  bool for_title = false;    // (the final for the title one of the two holds)
  uint32_t end_day = 0;      // (the pay-per-view's day)
  int weeks = 0;             // (weekly matches put on the cards so far)
  uint32_t placed_day = 0;   // (the last day a match of it went on a card)
  int state = 0;             // (0 running, 1 the final is on the card, 2 over)
  int winner = -1;           // (of the final; -1 none read)
  uint32_t made_day = 0, changed_day = 0;
};
std::vector<Rivalry> g_rivalries;
fs::path TournamentsFile() { return g_belts_file.parent_path() / "extra_tournaments.txt"; }
std::string Ids(const std::vector<int>& v) {
  std::string out;
  for (const int id : v) out += (out.empty() ? "" : ",") + std::to_string(id);
  return out;
}
std::vector<int> IdsOf(const std::string& text) {
  std::vector<int> out;
  for (const char* at = text.c_str(); *at;) {
    out.push_back(std::atoi(at));
    at = std::strchr(at, ',');
    if (!at) break;
    ++at;
  }
  return out;
}
// (file: the live list, or a save's copy - whose first line is "save <day> <hash>": given back through `head`)
void ReadTournamentsFrom(const fs::path& file, std::string* head) {
  g_tournaments.clear();
  g_rivalries.clear();
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (head && line.rfind("save ", 0) == 0) {
      *head = line;
      continue;
    }
    const bool rivalry = line.rfind("#rivalry|", 0) == 0;
    if (line.empty() || (line[0] == '#' && !rivalry)) continue;
    std::vector<std::string> f;
    for (size_t at = 0;;) {
      const size_t bar = line.find('|', at);
      f.push_back(line.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
      if (bar == std::string::npos) break;
      at = bar + 1;
    }
    if (rivalry) {
      if (f.size() < 14) continue;
      Rivalry r;
      r.name = f[1], r.show = f[2], r.a = std::atoi(f[3].c_str()), r.b = std::atoi(f[4].c_str());
      r.rule = std::atoi(f[5].c_str()), r.for_title = f[6] == "1";
      r.end_day = uint32_t(std::strtoul(f[7].c_str(), nullptr, 10)), r.weeks = std::atoi(f[8].c_str());
      r.placed_day = uint32_t(std::strtoul(f[9].c_str(), nullptr, 10)), r.state = std::atoi(f[10].c_str()), r.winner = std::atoi(f[11].c_str());
      r.made_day = uint32_t(std::strtoul(f[12].c_str(), nullptr, 10)), r.changed_day = uint32_t(std::strtoul(f[13].c_str(), nullptr, 10));
      if (!r.name.empty() && r.a != r.b && r.a >= 0 && r.a < 0x200 && r.b >= 0 && r.b < 0x200 && r.rule >= 0 && r.rule < 119) g_rivalries.push_back(std::move(r));
      continue;
    }
    if (f.size() < 14) continue;
    Tournament t;
    t.name = f[0], t.show = f[1], t.title = std::atoi(f[2].c_str()), t.prize = std::atoi(f[3].c_str());
    t.size = std::atoi(f[4].c_str()) == 8 ? 8 : 4, t.qualifying = f[5] == "1";
    t.stage = std::atoi(f[6].c_str()), t.pos = std::atoi(f[7].c_str());
    t.alive = IdsOf(f[8]), t.winners = IdsOf(f[9]);
    t.placed_day = uint32_t(std::strtoul(f[10].c_str(), nullptr, 10)), t.placed_table = std::atoi(f[11].c_str()), t.placed = std::atoi(f[12].c_str());
    t.winner = std::atoi(f[13].c_str());
    if (f.size() >= 16) t.made_day = uint32_t(std::strtoul(f[14].c_str(), nullptr, 10)), t.changed_day = uint32_t(std::strtoul(f[15].c_str(), nullptr, 10));
    if (t.name.empty() || t.title < 0 || t.title > 13 || (t.alive.size() % 2 && t.winner < 0)) continue;
    g_tournaments.push_back(std::move(t));
  }
}
void ReadTournaments() {
  g_tournaments_read = true;
  ReadTournamentsFrom(TournamentsFile(), nullptr);
}
void WriteTournamentsTo(const fs::path& file, const std::string& head) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out << "# Extra Universe Mode - tournaments (CREATE -> CREATE TOURNAMENT in the game). A line a tournament:\n"
         "# name|show|title|prize (0 #1 contender, 1 the belt)|size|qualifying|stage|next pair|this stage's people|through so far|day on the cards|table|pairs|winner|made on day|last change on day\n";
  if (!head.empty()) out << head << "\n";
  for (const Tournament& t : g_tournaments)
    out << t.name << "|" << t.show << "|" << t.title << "|" << t.prize << "|" << t.size << "|" << (t.qualifying ? 1 : 0) << "|" << t.stage << "|"
        << t.pos << "|" << Ids(t.alive) << "|" << Ids(t.winners) << "|" << t.placed_day << "|" << t.placed_table << "|" << t.placed << "|" << t.winner
        << "|" << t.made_day << "|" << t.changed_day << "\n";
  // (#rivalry|name|show|a|b|the final's rule|for the title|the pay-per-view's day|weekly matches|day on a card|state|winner|made on day|last change on day)
  for (const Rivalry& r : g_rivalries)
    out << "#rivalry|" << r.name << "|" << r.show << "|" << r.a << "|" << r.b << "|" << r.rule << "|" << (r.for_title ? 1 : 0) << "|" << r.end_day << "|"
        << r.weeks << "|" << r.placed_day << "|" << r.state << "|" << r.winner << "|" << r.made_day << "|" << r.changed_day << "\n";
}
void WriteTournaments() { WriteTournamentsTo(TournamentsFile(), std::string()); }
// With each game save the brackets as they stand go into a copy named for that save - the day in the file and the
// Universe block's hash, as the shows' side file - and the copy before it is kept (the game builds a save before
// its "overwrite?" question). A save loaded: its copy's brackets, or the kept one's; a save that is neither keeps
// only the tournaments that have not moved since the day it is on (extra_tournaments.txt is the live list).
fs::path TournamentsSave() { return g_belts_file.parent_path() / "extra_tournaments.sav"; }
fs::path TournamentsSaveBefore() { return g_belts_file.parent_path() / "extra_tournaments.bak"; }
void TournamentsSaved(uint32_t day, uint32_t hash) {
  if (!g_tournaments_read) ReadTournaments();
  std::error_code ec;
  if (g_tournaments.empty() && g_rivalries.empty() && !fs::exists(TournamentsSave(), ec)) return;  // (no tournament or rivalry ever: no files)
  // (a save built again - the game does, before its "overwrite?" question and as it writes - replaces its own copy:
  // only another save's copy is kept as the one before)
  const std::string head = fmt::format("save {} {:08X}", day, hash);
  std::string was;
  if (fs::exists(TournamentsSave(), ec)) {
    std::ifstream in(TournamentsSave());
    for (std::string line; std::getline(in, line);)
      if (Trim(line).rfind("save ", 0) == 0) {
        was = Trim(line);
        break;
      }
    in.close();
    if (was != head) fs::rename(TournamentsSave(), TournamentsSaveBefore(), ec);
  }
  WriteTournamentsTo(TournamentsSave(), head);
}
void TournamentsLoaded(uint32_t day, uint32_t hash) {
  if (!g_tournaments_read) ReadTournaments();
  const std::vector<Tournament> live = g_tournaments;
  const std::vector<Rivalry> live_rivalries = g_rivalries;
  const std::string want = fmt::format("save {} {:08X}", day, hash);
  std::error_code ec;
  for (const fs::path& file : {TournamentsSave(), TournamentsSaveBefore()}) {
    std::string head;
    if (!fs::exists(file, ec)) continue;
    ReadTournamentsFrom(file, &head);
    if (head == want) {
      WriteTournaments();
      REXLOG_INFO("[svr2011] extra universe: tournaments - {} with this save (day {}{}); rivalries - {}", g_tournaments.size(), day,
                  file == TournamentsSaveBefore() ? ", the copy kept from the save before" : "", g_rivalries.size());
      return;
    }
  }
  // (not a save the copies know - a new game, a save from elsewhere, or this hook run without a load: what has not
  // moved since the save's day stays, what is ahead of it goes)
  g_tournaments.clear();
  g_rivalries.clear();
  size_t dropped = 0;
  for (const Tournament& t : live) {
    if (t.made_day > day || t.changed_day > day) ++dropped;
    else g_tournaments.push_back(t);
  }
  for (const Rivalry& r : live_rivalries) {
    if (r.made_day > day || r.changed_day > day) ++dropped;
    else g_rivalries.push_back(r);
  }
  if (dropped) {
    WriteTournaments();
    REXLOG_INFO("[svr2011] extra universe: tournaments and rivalries - {} taken off: they belong to a later day than this save's (day {})", dropped, day);
  }
}
Tournament* RunningOn(const std::string& show) {
  if (!g_tournaments_read) ReadTournaments();
  for (Tournament& t : g_tournaments)
    if (t.show == show && t.winner < 0) return &t;
  return nullptr;
}
// The first against the last, the second against the last but one ... as a list of pairs.
std::vector<int> Seeded(const std::vector<int>& in) {
  std::vector<int> out;
  for (size_t i = 0; i < in.size() / 2; ++i) out.push_back(in[i]), out.push_back(in[in.size() - 1 - i]);
  return out;
}
// A tournament night: up to four of this stage's pairs as the show's added matches. True: the night is the
// tournament's (made now or before) - the MATCHES row's extras give way.
bool TournamentNight(uint8_t* base, const std::string& key, int table, uint32_t week, int regular, int added_table, uint32_t day) {
  std::lock_guard lock(g_mutex);
  Tournament* t = RunningOn(key);
  if (!t) return false;
  if (t->placed_day == day) return true;
  if (t->made_day == day) return false;  // (made today: it starts with the show's next night - the extras as usual)
  for (int i = 0; i < regular; ++i) {
    const uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
    if (!c || c[3] != 1) return true;  // (not booked yet, or the show already under way: not tonight)
  }
  const uint8_t* first = ExtraUniverseCardAt(base, added_table, 0, 0);
  if (!first || first[3] != 0) return true;
  const int pairs = std::min(int(t->alive.size()) / 2 - t->pos, std::min(4, 8 - regular));
  if (pairs <= 0) return true;
  const bool final = t->alive.size() == 2;
  // (the final for a #1 contender's place: the game's own "#1 contender's" match for the same title on this card
  // loses that meaning tonight - its label and kind 10 - or whichever of the two was fought last would name the
  // contender. Seen: the row went to our final's winner and back to the game's match's. The tournament decides.)
  if (final && t->prize == 0)
    for (int i = 0; i < regular; ++i) {
      uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
      if (!c || (c[4] & 1) || c[1] != uint8_t(t->title) || !(c[5] == 10 || (c[4] & 2))) continue;
      c[4] &= uint8_t(~2), c[5] = 0;
      REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" - {} day {} match {}: the game's own #1 contender's match for title {} is a plain match tonight (the final decides)",
                  t->name, key, day, i + 1, t->title);
    }
  int made = 0;
  for (int k = 0; k < pairs; ++k) {
    const int a = t->alive[size_t(2 * (t->pos + k))], b = t->alive[size_t(2 * (t->pos + k) + 1)];
    UniverseCard card;
    card.rule = 0, card.after = regular - 2;
    card.title = final ? t->title : 255;
    card.flags = !final ? 0 : t->prize == 1 ? 0x01 : 0x02;  // (the final: a title match for the vacant belt, or a "#1 contender's" match)
    card.kind = final && t->prize == 0 ? 10 : 1;
    card.people.push_back({a, 0, 0}), card.people.push_back({b, 1, 0});
    uint8_t* slot = ExtraUniverseCardAt(base, added_table, 0, uint32_t(k));
    if (!slot || !ExtraUniverseWriteCard(slot, card)) break;
    ++made;
    REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" - {} day {}: {} against {}{}", t->name, key, day, a, b,
                final ? (t->prize == 1 ? " - the final, for the vacant title" : " - the final, for the #1 contender's place") : "");
  }
  t->placed_day = day, t->placed_table = added_table, t->placed = made;
  t->changed_day = day;
  WriteTournaments();
  return true;
}
}  // namespace

// The round's results as the show's day is left (the advance's hook, the lock held): each pair's card - the
// winner's finishing place is 1 or 3; a match nobody played or simulated goes to the first of the pair.
namespace {
void TournamentResults(uint8_t* base, uint32_t day) {
  if (!REXCVAR_GET(extra_universe)) return;
  if (!g_tournaments_read) ReadTournaments();
  bool changed = false;
  for (Tournament& t : g_tournaments) {
    if (t.winner >= 0 || t.placed_day != day || t.placed <= 0) continue;
    for (int k = 0; k < t.placed; ++k) {
      const int a = t.alive[size_t(2 * (t.pos + k))], b = t.alive[size_t(2 * (t.pos + k) + 1)];
      int won = a;
      bool seen = false;
      for (uint32_t i = 0; i < 4; ++i) {
        UniverseCard card;
        const uint8_t* c = ExtraUniverseCardAt(base, t.placed_table, 0, i);
        if (!c || !ExtraUniverseReadCard(c, &card) || card.people.size() < 2) continue;
        if (!((card.people[0].id == a && card.people[1].id == b) || (card.people[0].id == b && card.people[1].id == a))) continue;
        for (const auto& person : card.people)
          if (card.state == 2 && (person.place == 1 || person.place == 3)) won = person.id, seen = true;
      }
      t.winners.push_back(won);
      REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" - {} beat {}{}", t.name, won, won == a ? b : a, seen ? "" : " (not played: the first of the pair goes through)");
    }
    t.pos += t.placed;
    t.placed_day = 0, t.placed = 0;
    t.changed_day = day + 1;  // (read as the day is left: a save still on this day is from before it)
    if (t.pos * 2 >= int(t.alive.size())) {  // (the stage is over)
      if (t.winners.size() == 1) {
        t.winner = t.winners[0];
        REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" won by {}", t.name, t.winner);
      } else {
        t.alive = t.winners;  // (winner of the first pair against the winner of the second, and so on)
        t.winners.clear();
        t.pos = 0, ++t.stage;
      }
    }
    changed = true;
  }
  if (changed) WriteTournaments();
}
}  // namespace

std::vector<ExtraTournament> ExtraUniverseTournaments(uint8_t* base) {
  std::lock_guard lock(g_mutex);
  if (!g_tournaments_read) ReadTournaments();
  std::vector<ExtraTournament> out;
  for (const Tournament& t : g_tournaments) {
    ExtraTournament e;
    e.name = t.name, e.show = t.show, e.title = t.title, e.prize = t.prize, e.size = t.size, e.qualifying = t.qualifying;
    e.stage = t.stage, e.pos = t.pos, e.alive = t.alive, e.winners = t.winners, e.winner = t.winner;
    e.started = t.stage > 0 || t.pos > 0 || t.placed_day != 0;
    for (const int id : t.alive) e.alive_names.push_back(RosterNameOf(base, uint32_t(id)));
    e.winner_name = t.winner >= 0 ? RosterNameOf(base, uint32_t(t.winner)) : std::string();
    out.push_back(std::move(e));
  }
  return out;
}

// A new tournament: its people from the title's ranking as the game lists it now (the champion left out) - `size`
// of them, twice as many with a qualifying night. "" when made; else why not.
// The title whose ranking gives a tournament its people: the title's own - but the game ranks nobody for a title
// outside the brands' table (seen: 0 superstars for a show's own belt), so for an own belt the belt of its show's
// base brand in the same place.
int TournamentRankTitle(int title) {
  std::lock_guard lock(g_mutex);
  if (title < 0 || title > 13 || g_own_class[size_t(title)] < 0) return title;
  const int cls = g_own_class[size_t(title)];
  for (const auto& [folder, own] : g_show_belts)
    if (own[size_t(cls)] == title)
      if (const ShowMod* m = FindShowMod(folder); m && (m->base == 1 || m->base == 2)) return g_belts[size_t(m->base - 1) * 4 + size_t(cls)];
  return title;
}

// (a tournament's people: a division's members by their points when the title is a division's, else the title's
// ranking - for a show's own belt the base brand's)
std::vector<ExtraRank> TournamentRanking(void* guest_context, uint8_t* base, int title) {
  std::vector<ExtraRank> d = ExtraUniverseDivisionRanking(guest_context, base, title);
  return d.empty() ? ExtraUniverseRanking(guest_context, base, TournamentRankTitle(title)) : d;
}

std::string ExtraUniverseNewTournament(void* guest_context, uint8_t* base, const std::string& name, const std::string& show, int title,
                                       int prize, int size, bool qualifying) {
  if (name.empty() || name.find('|') != std::string::npos) return "A NAME, PLEASE.";
  {
    std::lock_guard lock(g_mutex);
    if (RunningOn(show)) return "THAT SHOW HAS A TOURNAMENT RUNNING.";
  }
  if (prize == 1 && ExtraUniverseTitleHeld(base, title)) return "THE TITLE HAS A CHAMPION: A #1 CONTENDER'S TOURNAMENT.";
  const std::vector<ExtraRank> ranking = TournamentRanking(guest_context, base, title);  // (not under the lock)
  std::vector<int> people;
  const size_t need = size_t(size == 8 ? 8 : 4) * (qualifying ? 2 : 1);
  for (const ExtraRank& r : ranking)
    if (r.value < 1000 && people.size() < need) people.push_back(r.id);
  if (people.size() < need) return fmt::format("THE TITLE'S RANKING HAS {} SUPERSTARS, {} ARE NEEDED.", people.size(), need);
  std::lock_guard lock(g_mutex);
  Tournament t;
  t.name = name, t.show = show, t.title = title, t.prize = prize, t.size = size == 8 ? 8 : 4, t.qualifying = qualifying;
  t.alive = Seeded(people);
  if (const uint8_t* p = Block(base)) t.made_day = t.changed_day = Rd32(p + kDay);
  g_tournaments.push_back(t);
  WriteTournaments();
  REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" made - {}, title {}, {} people{}, prize {}: {}", name, show, title, people.size(),
              qualifying ? " (a qualifying night first)" : "", prize == 1 ? "the vacant title" : "the #1 contender's place", Ids(t.alive));
  return {};
}

namespace {
void ForgetSetup() {
  g_divisions_read = false;
  g_tournaments_read = false;
}
void ClearTournaments() {
  g_tournaments_read = true;
  if (g_tournaments.empty() && g_rivalries.empty()) return;
  g_tournaments.clear();
  g_rivalries.clear();
  WriteTournaments();
}
}  // namespace

bool ExtraUniverseCancelTournament(int index) {
  std::lock_guard lock(g_mutex);
  if (!g_tournaments_read) ReadTournaments();
  if (index < 0 || index >= int(g_tournaments.size())) return false;
  REXLOG_INFO("[svr2011] extra universe: tournament \"{}\" taken off the list", g_tournaments[size_t(index)].name);
  g_tournaments.erase(g_tournaments.begin() + index);
  WriteTournaments();
  return true;
}

// Before its first night: the person at `slot` of the first list gives way to the next of the title's ranking who is
// not in the tournament (step +1), or the one before (-1).
bool ExtraUniverseTournamentSwap(void* guest_context, uint8_t* base, int index, int slot, int step) {
  int title = 0;
  std::vector<int> in;
  {
    std::lock_guard lock(g_mutex);
    if (!g_tournaments_read) ReadTournaments();
    if (index < 0 || index >= int(g_tournaments.size())) return false;
    const Tournament& t = g_tournaments[size_t(index)];
    if (t.winner >= 0 || t.stage > 0 || t.pos > 0 || t.placed_day != 0 || slot < 0 || slot >= int(t.alive.size())) return false;
    title = t.title, in = t.alive;
  }
  const std::vector<ExtraRank> ranking = TournamentRanking(guest_context, base, title);
  std::vector<int> free;  // (the ranking's people who are not in it, and the one at the slot, in the ranking's order)
  for (const ExtraRank& r : ranking)
    if (r.value < 1000 && (r.id == in[size_t(slot)] || std::find(in.begin(), in.end(), r.id) == in.end())) free.push_back(r.id);
  const auto at = std::find(free.begin(), free.end(), in[size_t(slot)]);
  if (free.size() < 2 || at == free.end()) return false;
  const int count = int(free.size()), now = int(at - free.begin());
  const int pick = free[size_t((now + (step > 0 ? 1 : count - 1)) % count)];
  std::lock_guard lock(g_mutex);
  if (index >= int(g_tournaments.size())) return false;
  g_tournaments[size_t(index)].alive[size_t(slot)] = pick;
  WriteTournaments();
  return true;
}
}  // namespace svr2011

// ---- more matches a show (EXTRA_UNIVERSE.md 30). Every show type has four "added match" cards the game never
// fills, and its match list takes them in after the place each one names. Ours go in before the show's last
// regular card, so the game's main event stays the last line.
namespace svr2011 {
namespace {
// A brand-exclusive pay-per-view (EXTRA_UNIVERSE.md 37): once the game has booked the night's six cards, the title
// matches of the other brand come off - in their places: the brand's own belt the game left out (the fourth, when
// it has a contender), then one #1 contender's match for the brand's world title, then plain matches by ranking.
// A belt of both brands stays when its champion is of the event's brand. Done once by its own result: afterwards
// no card is the other brand's title match. Not under the lock (the ranking lists are asked from the game).
void ExclusiveNight(void* guest_context, uint8_t* base, uint32_t day, int brand, const std::array<int, 8>& belts, const std::array<int, 4>& my) {
  const uint32_t save = Rd32(base + kSavePtr);
  uint8_t* p = Block(base);
  if (!save || !p) return;
  auto id_at = [](const uint8_t* q) { return int(q[0] << 8 | q[1]); };
  auto holder = [&](int title, int n) { return title < 0 || title > 13 ? 0x200 : id_at(base + save + 0x7CD70 + uint32_t(title) * 4 + uint32_t(n) * 2); };
  const int mine = (brand - 1) * 4, theirs = (2 - brand) * 4;
  auto in = [&](int from, int title) {
    for (int k = 0; k < 4; ++k)
      if (belts[size_t(from + k)] == title) return true;
    return false;
  };
  std::vector<uint32_t> moved;
  std::vector<int> on_card, defended;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint8_t* c = ExtraUniverseCardAt(base, 3, 0, i);
    if (!c || c[3] != 1) return;  // (not booked yet, or the night under way)
    UniverseCard card;
    if (!ExtraUniverseReadCard(c, &card)) continue;
    const bool title_match = (card.flags & 1) != 0;
    // (not one of the night's own four - the other brand's, or the base brand's belt a show's own one stands in for -
    // or both brands' belt with the other brand's champions)
    const bool is_mine = std::find(my.begin(), my.end(), card.title) != my.end();
    const bool away = title_match && (!is_mine || (in(theirs, card.title) && BrandOf(base, holder(card.title, 0)) == 3 - brand));
    if (away) {
      moved.push_back(i);
      continue;
    }
    if (title_match) defended.push_back(card.title);
    for (const auto& person : card.people) on_card.push_back(person.id);
  }
  if (moved.empty()) return;
  // the people: the brand's world and mid-card rankings merged line by line, nobody who is on the card
  std::vector<std::vector<ExtraRank>> lists;
  for (const int cls : {0, 2}) lists.push_back(ExtraUniverseRanking(guest_context, base, belts[size_t(mine + cls)]));  // (the brand's people)
  std::vector<int> pool;
  auto is_free = [&](int id) { return id != 0x200 && std::find(on_card.begin(), on_card.end(), id) == on_card.end(); };
  for (size_t line = 0; line < 50; ++line)
    for (const auto& list : lists)
      if (line < list.size() && is_free(list[line].id) && std::find(pool.begin(), pool.end(), list[line].id) == pool.end()) pool.push_back(list[line].id);
  auto next = [&](int against = -1) {  // (the next of the ranking - not a team-mate of the one he meets)
    for (const int id : pool)
      if (is_free(id) && (against < 0 || !TeamMates(base, against, id))) {
        on_card.push_back(id);
        return id;
      }
    return -1;
  };
  size_t at = 0;
  auto write = [&](const UniverseCard& card) {
    uint8_t* slot = ExtraUniverseCardAt(base, 3, 0, moved[at]);
    if (!slot || !ExtraUniverseWriteCard(slot, card)) return false;
    ++at;
    return true;
  };
  // 1. a belt of the brand's that has a champion and a number one contender, and no match tonight
  for (int cls = 0; cls < 4 && at < moved.size(); ++cls) {
    const int title = my[size_t(cls)];
    if (std::find(defended.begin(), defended.end(), title) != defended.end() || holder(title, 0) == 0x200) continue;
    const bool tag = holder(title, 1) != 0x200;
    const int row = ContenderRow(title);
    if (row < 0) continue;
    const int c0 = holder(title, 0), c1 = tag ? holder(title, 1) : 0x200;
    const int a = ContenderId(base, title, 0), b = tag ? ContenderId(base, title, 1) : 0x200;
    if (BrandOf(base, c0) == 3 - brand) continue;  // (both brands' belt, the other brand's champions: on their weekly show)
    if (!is_free(c0) || !is_free(a) || a == c0 || (tag && (!is_free(c1) || !is_free(b) || b == a))) continue;
    UniverseCard card;
    card.rule = tag ? 3 : 0, card.title = title, card.flags = 1, card.kind = tag ? 2 : 1;
    card.people.push_back({c0, 0, 0}), card.people.push_back({a, 1, 0});
    if (tag) card.people.push_back({c1, 0, 0}), card.people.push_back({b, 1, 0});
    const uint32_t place = moved[at];
    if (!write(card)) continue;
    for (const auto& person : card.people) on_card.push_back(person.id);
    defended.push_back(title);
    REXLOG_INFO("[svr2011] extra universe: pay-per-view day {} match {} - the brand's own title {}: champion {} against the number one contender {} (in place of the other brand's title match)",
                day, place + 1, title, c0, a);
  }
  // 2. one #1 contender's match for the brand's world title, 3. plain matches by ranking
  bool contender_made = false;
  while (at < moved.size()) {
    const int world = my[0];
    const bool contender = !contender_made && holder(world, 0) != 0x200;
    UniverseCard card;
    card.rule = 0;
    if (contender) card.title = world, card.flags = 2, card.kind = 10;
    else card.title = 255, card.flags = 0, card.kind = 1;
    const int a = next();
    const int b = a < 0 ? -1 : next(a);
    if (a < 0 || b < 0) break;
    card.people.push_back({a, 0, 0}), card.people.push_back({b, 1, 0});
    const uint32_t place = moved[at];
    if (!write(card)) break;
    contender_made |= contender;
    REXLOG_INFO("[svr2011] extra universe: pay-per-view day {} match {} - {}: {} against {} (in place of the other brand's title match)", day, place + 1,
                contender ? fmt::format("a #1 contender's match for title {}", world) : std::string("a match of the brand"), a, b);
  }
  // (the night's last match: when the game's main event was the other brand's, the brand's own world title match -
  // or its last title match - changes places with the match written there)
  if (moved.back() == 5 && at == moved.size()) {
    int main_event = -1;
    for (uint32_t i = 0; i < 5; ++i) {
      UniverseCard card;
      if (std::find(moved.begin(), moved.end(), i) != moved.end() || !ExtraUniverseReadCard(ExtraUniverseCardAt(base, 3, 0, i), &card) || !(card.flags & 1)) continue;
      if (main_event < 0 || card.title == my[0]) main_event = int(i);
      if (card.title == my[0]) break;
    }
    uint8_t* last = ExtraUniverseCardAt(base, 3, 0, 5);
    uint8_t* other = main_event < 0 ? nullptr : ExtraUniverseCardAt(base, 3, 0, uint32_t(main_event));
    if (last && other) {
      std::array<uint8_t, kCard> keep{};
      std::memcpy(keep.data(), last, kCard), std::memcpy(last, other, kCard), std::memcpy(other, keep.data(), kCard);
      REXLOG_INFO("[svr2011] extra universe: pay-per-view day {} - the title match of match {} is the main event (it changed places with match 6)", day, main_event + 1);
    }
  }
  if (at < moved.size())
    REXLOG_INFO("[svr2011] extra universe: pay-per-view day {} - {} of the other brand's title matches stay: not enough superstars of the brand free", day, moved.size() - at);
}
}  // namespace
bool InUniverse(void* guest_context, uint8_t* base, int id);  // (the game's own check, sub_825B75A8(id, 0): below)
namespace {
// A woman (EXTRA_UNIVERSE.md 49): the roster has no mark of it; her place in Universe has the women's class's points
// and none of the world's or mid-card's (seen in the test save: every diva w0 m0 f>0, every man f0). A place never
// used holds 500 / 600 / 600 / 0: a man.
bool IsWoman(PPCContext& ctx, uint8_t* base, int id) {
  uint8_t* p = Block(base);
  const int place = p ? PlaceOf(ctx, base, id) : -1;
  if (place < 0 || place >= 150) return false;
  const uint8_t* e = p + 16 + uint32_t(place) * 24;
  auto points = [&](uint32_t at) { return int(e[at] << 8 | e[at + 1]); };
  return points(6) > 0 || (points(0) == 0 && points(2) == 0);
}
// The third brand's night (EXTRA_UNIVERSE.md 49): the game books the show from RAW and SmackDown (it books nobody
// with +17 = 2 - seen); once it has, every person on its cards is replaced by a member of the brand - a woman by a
// woman - a tag team's two by a team of the brand when one is free; a title or #1 contender's match becomes a plain
// match (the brand has no belts of its own yet). Fewer than 8 members: the game's card stays. -> true: re-cast (the
// night gets no added matches of ours).
bool ThirdBrandNight(void* guest_context, uint8_t* base, const std::string& key, int table, uint32_t week, int regular, uint32_t day, const std::string& folder) {
  for (int i = 0; i < regular; ++i) {
    const uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
    if (!c || c[3] != 1) return false;  // (not booked yet, or under way)
  }
  static uint32_t done_day = ~0u;
  static bool done_recast = false;
  if (done_day == day) return done_recast;
  done_day = day, done_recast = false;
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  std::vector<int> men, women;
  for (const ExtraBrandPerson& p : ExtraUniverseBrandPeople(guest_context, base))
    if (p.brand == 2 && p.folder == folder) (IsWoman(ctx, base, p.id) ? women : men).push_back(p.id);  // (ECW: folder "")
  if (men.size() + women.size() < 8) {
    REXLOG_INFO("[svr2011] extra universe: the third brand's night ({} day {}) - {} members, 8 needed: the game's card stays", key, day, men.size() + women.size());
    return false;
  }
  // (a week's turn: the lists start further on each week)
  if (!men.empty()) std::rotate(men.begin(), men.begin() + (week * 3) % men.size(), men.end());
  if (!women.empty()) std::rotate(women.begin(), women.begin() + (week * 2) % women.size(), women.end());
  std::vector<int> used;
  auto take = [&](bool woman, int not_mate_of) {
    for (const int id : woman ? women : men)
      if (!HasId(used, id) && (not_mate_of < 0 || !TeamMates(base, not_mate_of, id))) {
        used.push_back(id);
        return id;
      }
    return -1;
  };
  auto team_of_brand = [&](bool woman, int* a, int* b) {  // (two free members of one tag team, both the brand's)
    const uint32_t save = Rd32(base + kSavePtr);
    const std::vector<int>& pool = woman ? women : men;
    for (uint32_t t = 0; save && t < 70; ++t) {
      const uint8_t* r = base + save + 0xF5C8 + t * 270;
      std::vector<int> free_members;
      for (int m = 0; m < 5; ++m) {
        const int id = int(r[2 + m * 2] << 8 | r[3 + m * 2]);
        if (id != 512 && HasId(pool, id) && !HasId(used, id)) free_members.push_back(id);
      }
      if (free_members.size() >= 2) {
        *a = free_members[0], *b = free_members[1];
        used.push_back(*a), used.push_back(*b);
        return true;
      }
    }
    return false;
  };
  int recast = 0;
  for (int i = 0; i < regular; ++i) {
    uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
    UniverseCard card;
    if (!c || !ExtraUniverseReadCard(c, &card) || card.people.empty()) continue;
    std::string was, now;
    for (const auto& person : card.people) was += fmt::format("{}{}", was.empty() ? "" : " ", person.id);
    // (a tag match - two a side: a team of the brand a side first)
    std::vector<int> ids(card.people.size(), -1);
    const bool two_a_side = card.people.size() == 4 && std::count_if(card.people.begin(), card.people.end(), [](const auto& q) { return q.side == 0; }) == 2;
    if (two_a_side)
      for (const int side : {0, 1}) {
        int k0 = -1, k1 = -1;
        for (int k = 0; k < 4; ++k)
          if (card.people[size_t(k)].side == side) (k0 < 0 ? k0 : k1) = k;
        int a = -1, b = -1;
        if (k0 >= 0 && k1 >= 0 && team_of_brand(IsWoman(ctx, base, card.people[size_t(k0)].id), &a, &b)) ids[size_t(k0)] = a, ids[size_t(k1)] = b;
      }
    bool whole = true;
    for (size_t k = 0; k < card.people.size(); ++k)
      if (ids[k] < 0) ids[k] = take(IsWoman(ctx, base, card.people[k].id), k ? ids[k - 1] : -1), whole &= ids[k] >= 0;
    if (!whole) {
      for (const int id : ids)
        if (id >= 0) used.erase(std::remove(used.begin(), used.end(), id), used.end());
      // (more of one kind than the brand has free - a divas' triple threat, two divas: a one on one of two of them
      // rather than the other brands' people on its night - seen 2 December)
      const bool woman = IsWoman(ctx, base, card.people[0].id);
      const int a = card.people.size() > 2 ? take(woman, -1) : -1, b = a >= 0 ? take(woman, a) : -1;
      if (a >= 0 && b >= 0) {
        UniverseCard single;
        single.rule = 0, single.title = 255, single.flags = 0, single.kind = 1, single.after = card.after;
        single.people = {{a, 0, 0}, {b, 1, 0}};
        if (ExtraUniverseWriteCard(c, single)) {
          ++recast;
          REXLOG_INFO("[svr2011] extra universe: the third brand's night ({} day {}) match {}: {} -> {} {} (a one on one: not {} of its {} free)", key, day, i + 1, was, a, b,
                      card.people.size(), woman ? "women" : "men");
          continue;
        }
      }
      if (a >= 0) used.erase(std::remove(used.begin(), used.end(), a), used.end());
      if (b >= 0) used.erase(std::remove(used.begin(), used.end(), b), used.end());
      REXLOG_INFO("[svr2011] extra universe: the third brand's night ({} day {}) match {} - not enough members left: the game's card ({}) stays - other brands' people on it", key, day, i + 1, was);
      continue;
    }
    for (size_t k = 0; k < card.people.size(); ++k) card.people[k].id = ids[k], now += fmt::format("{}{}", now.empty() ? "" : " ", ids[k]);
    const bool stakes = (card.flags & 3) != 0 || card.kind == 10;
    if (stakes) card.title = 255, card.flags = 0, card.kind = card.people.size() == 4 ? 2 : 1;  // (no belt of the brand's: a plain match)
    if (!ExtraUniverseWriteCard(c, card)) continue;
    ++recast;
    REXLOG_INFO("[svr2011] extra universe: the third brand's night ({} day {}) match {}: {} -> {}{}", key, day, i + 1, was, now, stakes ? " (its title / contender's stake taken off)" : "");
  }
  done_recast = recast > 0;
  if (done_recast) g_third_recast_day = day;
  REXLOG_INFO("[svr2011] extra universe: the third brand's night ({} day {}) - {} of {} matches re-cast with its {} members", key, day, recast, regular, men.size() + women.size());
  return done_recast;
}
}  // namespace
// The night's booking of ours (EXTRA_UNIVERSE_ADDONS.md 4), once the game has booked the day's cards, in order: an
// ECW / brand show's pay-per-view re-cast (ThirdBrandNight - the night ends there); a brand's own pay-per-view
// (ExclusiveNight); ECW's or a brand show's weekly night re-cast (ThirdBrandNight - ends there); a tournament's night
// (TournamentNight - ends there); the rivalries' matches; Survivor Series' 3-on-3; the added matches from the pool.
// A new kind of booked match: a step here, people taken from the pool so nobody is booked twice, ExtraUniverseWriteCard.
void ExtraUniverseFillMatches(void* guest_context, uint8_t* base) {
  if (!guest_context || !REXCVAR_GET(extra_universe)) return;
  // (one at a time: asked from the pad hook's tick and from the game's own "how many matches" - below - which the
  // ranking lists asked for here may run again)
  static std::atomic_flag busy = ATOMIC_FLAG_INIT;
  if (busy.test_and_set()) return;
  struct Free {
    ~Free() { busy.clear(); }
  } free_busy;
  std::vector<int> titles;  // (the brand's world and mid-card titles: their rankings are the people to take)
  int type = 0, regular = 0, added_table = 0, want = 0, event = 0;
  std::array<int, 8> belts{};
  std::array<int, 4> my{};  // (an exclusive night's four belts: the brand's, a show's own in the places it has one)
  std::string ppv_word;
  uint32_t week = 0, day = 0;
  std::string key;
  {
    std::lock_guard lock(g_mutex);
    uint8_t* p = Block(base);
    if (!p) return;
    day = Rd32(p + kDay);
    type = g_plan_ok ? PlanType(day) : StockType(day);
    week = Week(day);
    const Entry* custom = g_plan_ok ? CustomAt(day) : nullptr;
    // (the pay-per-view: 8 at most, see below - with 9 the game's after-match pass crashed. EXTRA_UNIVERSE.md 30.4,
    // 30.6, 30.12-30.16)
    if (type == 5) key = "ppv", regular = 6, added_table = 13;
    else if (type == 1 || type == 2 || type == 4) {
      key = custom ? "show:" + custom->token : type == 1 ? "raw" : type == 2 ? "smackdown" : "superstars";
      regular = type == 4 ? 3 : 4, added_table = type == 1 ? 11 : type == 2 ? 12 : 14;
    } else {
      return;
    }
    want = MatchesOf(key).matches;
    for (size_t i = 0; i < 8; ++i) belts[i] = g_belts[i];
    if (type == 5) event = EventBrand(Month(day));  // (a brand's own pay-per-view: its people only)
    if (type == 5) ppv_word = g_ppv_brand[Month(day) % 12];  // (49, 6d: "ecw" or a brand show's - re-cast below)
    if (event) {
      for (size_t c = 0; c < 4; ++c) my[c] = belts[size_t(event - 1) * 4 + c];
      const std::string& word = g_ppv_brand[Month(day)];
      if (const auto it = word.rfind("show:", 0) == 0 ? g_show_belts.find(word.substr(5)) : g_show_belts.end(); it != g_show_belts.end())
        for (size_t c = 0; c < 4; ++c)
          if (it->second[c] >= 0) my[c] = it->second[c];
    }
    if (type != 2 && event != 2) titles.push_back(g_belts[0]), titles.push_back(g_belts[2]);  // (RAW's world, mid-card)
    if (type != 1 && event != 1) titles.push_back(g_belts[4]), titles.push_back(g_belts[6]);  // (SmackDown's)
  }
  // (49, 6d: a pay-per-view of ECW - "ecw" - or of a custom show that is its own brand: the night re-cast with its
  // members, as their weekly nights; too few - the event as before: a brand show's base brand's, or both brands')
  if (type == 5 && (ppv_word == "ecw" || ppv_word.rfind("show:", 0) == 0)) {
    const std::string folder = ppv_word == "ecw" ? std::string() : ppv_word.substr(5);
    const std::vector<std::string> own = ExtraUniverseBrandShows();
    if ((folder.empty() || std::find(own.begin(), own.end(), folder) != own.end()) &&
        ThirdBrandNight(guest_context, base, "ppv " + (folder.empty() ? std::string("ecw") : folder), 3, 0, regular, day, folder))
      return;
  }
  if (event) ExclusiveNight(guest_context, base, day, event, belts, my);
  // (the third brand's night - EXTRA_UNIVERSE.md 49: its card re-cast; no added matches of ours that night)
  if (type != 5 && key == ExtraUniverseThirdBrandShow() && ThirdBrandNight(guest_context, base, key, type, week, regular, day, std::string())) return;
  // (a custom show that is its own brand - 49, 6b: the same with its members)
  if (type != 5 && key.rfind("show:", 0) == 0) {
    const std::vector<std::string> own = ExtraUniverseBrandShows();
    if (std::find(own.begin(), own.end(), key.substr(5)) != own.end() && ThirdBrandNight(guest_context, base, key, type, week, regular, day, key.substr(5))) return;
  }
  // (a tournament's night on this show: its matches take the added slots, the extras give way)
  if (type != 5 && TournamentNight(base, key, type, week, regular, added_table, day)) return;
  // (the rivalries' matches of the night: the first added slots - a show's weekly match, a pay-per-view's final)
  const std::vector<RivalNight> rivals = RivalryTonight(type == 5 ? std::string("ppv") : key, day);
  // (8 rows at most: the game's list of a show's matches - sub_825ABCB0, sub_825ABE98 - holds 8, while its count
  // - sub_825AC908 - is the regular table's size plus every added card in use. A ninth row has no card, and the
  // after-match pass - sub_825B1C90 - reads it without a check: the pay-per-view's crash, 6 + 4. So 2 there.
  // The same goes for an added card whose "after" is not below the rows made so far: counted, not listed.)
  const int rival_slots = std::min(int(rivals.size()), std::min(4, 8 - regular));
  // (Survivor Series - the pay-per-view of month 10: one 3-ON-3 ELIMINATION of ours, before the main event, the first
  // added slot after the rivalries' - EXTRA_UNIVERSE.md 47. The stock game books none there.)
  const bool survivor = type == 5 && Month(day) == 10;
  const int survivor_slots = survivor && rival_slots < std::min(4, 8 - regular) ? 1 : 0;
  // (more than 8 - EXTRA_UNIVERSE.md 32: the save's added slots first, as far as the game's 8 rows go, then our
  // table's cards - kept before the show's last regular card, its main event, by ShowRows)
  const int save_room = std::max(0, std::min(4, 8 - regular) - rival_slots - survivor_slots);
  const int extra = std::max(0, std::min(want - regular - rival_slots - survivor_slots, save_room + int(kExtraCards)));
  if (extra <= 0 && rival_slots <= 0 && survivor_slots <= 0) return;
  static uint32_t done_day = ~0u;  // (once a day: the lists are asked from the game, not every frame)
  if (done_day == day) return;
  const int table = type == 5 ? 3 : type;
  std::vector<int> on_card;
  for (int i = 0; i < regular; ++i) {
    const uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
    if (!c || c[3] != 1) return;  // (not booked yet, or a match of the show already played: nothing added now)
    UniverseCard card;
    if (ExtraUniverseReadCard(c, &card))
      for (const auto& person : card.people) on_card.push_back(person.id);
  }
  uint8_t* first = ExtraUniverseCardAt(base, added_table, 0, 0);
  if (!first || first[3] != 0) {  // (filled already - this day, before a reload)
    done_day = day;
    return;
  }
  done_day = day;
  // the people: the titles' rankings merged line by line, each superstar once, nobody who is on the card
  std::vector<std::vector<ExtraRank>> lists;
  for (const int title : titles) lists.push_back(ExtraUniverseRanking(guest_context, base, title));
  std::vector<int> pool;
  // (who may be booked, as the game's own booking does: in Universe by its own check, and with a brand - RAW or
  // SmackDown, the roster's +17. A brandless one - a created superstar never given a brand, DEFAULT - stays out: with
  // more than 8 matches the pool reached them. RAW / SmackDown and shows built on them take their brand's people,
  // an exclusive pay-per-view its brand's; Superstars and a shared pay-per-view either brand. Fewer matches rather
  // than DEFAULT ones.)
  const int want_brand = event ? event : type == 1 ? 1 : type == 2 ? 2 : 0;
  int seen = 0, no_brand = 0, other_brand = 0, not_in = 0;
  for (size_t line = 0; line < 50; ++line)
    for (const auto& list : lists)
      if (line < list.size()) {
        const int id = list[line].id;
        if (std::find(on_card.begin(), on_card.end(), id) != on_card.end() || std::find(pool.begin(), pool.end(), id) != pool.end()) continue;
        ++seen;
        const int brand = BrandOf(base, id);
        if (!brand) ++no_brand;
        else if (want_brand && brand != want_brand) ++other_brand;
        else if (!InUniverse(guest_context, base, id)) ++not_in;
        else pool.push_back(id);
      }
  REXLOG_INFO("[svr2011] extra universe: {} day {} - the added matches' pool: {} free in the rankings, {} taken; left out: {} without a brand, "
              "{} of the other brand, {} the game does not book", key, day, seen, pool.size(), no_brand, other_brand, not_in);
  static const int tag_rule = [] {  // (the game's plain TAG TEAM rule; test aid SVR2011_TEST_EXTRA_TAG_RULE)
    const char* e = std::getenv("SVR2011_TEST_EXTRA_TAG_RULE");
    return e ? std::atoi(e) : 3;  // (the rule table: 0 single, 1-2 single with managers, 3 TAG TEAM, 5-6 tag with
                                  // managers, 0x0D triple threat - docs/MATCH_TYPES_RESEARCH.md; 13 was labelled TRIPLE THREAT)
  }();
  // (a tag match takes the brand's existing teams first - two of a team's members that are free - and only then
  // pairs by ranking: with tag teams that last, teams are seen together. The save's team table: 70 records of 270
  // bytes at save + 0xF5C8 - a count, five ids, 512 none.)
  // (a division of the show with MATCHES AMONG ITS OWN: a member's opponent in a one on one is a fellow member first)
  const std::vector<std::vector<int>> groups = ExtraUniverseMatchGroups(key);
  std::vector<int> taken;
  auto is_free = [&](int id) { return std::find(pool.begin(), pool.end(), id) != pool.end() && std::find(taken.begin(), taken.end(), id) == taken.end(); };
  auto single = [&](int against = -1) {  // (the next of the ranking - not a team-mate of the one he meets)
    for (const auto& group : groups) {
      if (against < 0 || !HasId(group, against)) continue;
      for (const int id : group)
        if (id != against && !HasId(on_card, id) && !HasId(taken, id) && !TeamMates(base, against, id)) {
          taken.push_back(id);
          REXLOG_INFO("[svr2011] extra universe: {} day {} - {} meets {}, of his division", key, day, against, id);
          return id;
        }
    }
    for (const int id : pool)
      if (is_free(id) && (against < 0 || !TeamMates(base, against, id))) {
        taken.push_back(id);
        return id;
      }
    return -1;
  };
  auto team = [&](int* a, int* b) {
    const uint32_t save = Rd32(base + kSavePtr);
    for (uint32_t t = 0; save && t < 70; ++t) {
      const uint8_t* r = base + save + 0xF5C8 + t * 270;
      std::vector<int> free_members;
      for (int m = 0; m < 5; ++m) {
        const int id = int(r[2 + m * 2] << 8 | r[3 + m * 2]);
        if (id != 512 && is_free(id)) free_members.push_back(id);
      }
      if (free_members.size() >= 2) {
        *a = free_members[0], *b = free_members[1];
        taken.push_back(*a), taken.push_back(*b);
        return true;
      }
    }
    *a = single(), *b = single();  // (no team left: the next two of the ranking)
    return false;
  };
  // the rivalries first: slots 0 ..
  int used_slots = 0;
  for (int n = 0; n < rival_slots; ++n) {
    const RivalNight& r = rivals[size_t(n)];
    const bool busy = std::find(on_card.begin(), on_card.end(), r.a) != on_card.end() || std::find(on_card.begin(), on_card.end(), r.b) != on_card.end();
    UniverseCard card;
    card.after = regular - 2;
    if (r.final) {
      // (the final: the rule picked; for the title one of them holds when asked - then the pay-per-view's own title
      // match for that title becomes theirs: the rival in the challenger's place, the rule set)
      card.rule = r.rule, card.title = 255, card.flags = 0, card.kind = 1;
      const uint32_t save = Rd32(base + kSavePtr);
      int title = -1, champion = -1;
      for (int t = 0; r.for_title && save && t < 14; ++t) {
        const uint8_t* h = base + save + 0x7CD70 + uint32_t(t) * 4;
        const int h0 = h[0] << 8 | h[1], h1 = h[2] << 8 | h[3];
        if (h1 == 0x200 && (h0 == r.a || h0 == r.b) && title < 0) title = t, champion = h0;
      }
      const int challenger = champion == r.a ? r.b : r.a;
      bool turned = false;
      for (int i = 0; title >= 0 && i < regular && !turned; ++i) {
        uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(i));
        UniverseCard own;
        if (!c || !ExtraUniverseReadCard(c, &own) || !(own.flags & 1) || own.title != title || own.people.size() != 2) continue;
        own.rule = r.rule;
        own.people = {{champion, 0, 0}, {challenger, 1, 0}};
        own.after = -1;
        turned = ExtraUniverseWriteCard(c, own);
        if (turned) REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" - pay-per-view day {} match {}: the final, for title {} - champion {} against {} (rule {:02X}; the card's title match made theirs)", r.name, day, i + 1, title, champion, challenger, r.rule);
      }
      if (turned) {
        RivalryPlaced(r.name, day, true);
        continue;
      }
      if (title >= 0) card.title = title, card.flags = 1, card.people = {{champion, 0, 0}, {challenger, 1, 0}};
      else card.people = {{r.a, 0, 0}, {r.b, 1, 0}};
    } else {
      if (busy) {
        // (one of the two is on the game's card already. The user's word: when that is a plain one-on-one match it
        // becomes the rivalry's - the rival in the other man's place - unless the rival is on another card himself,
        // or the two are on one card already: then that is their match of the week)
        int at = -1, kept = -1, cards_with = 0;
        bool together = false;
        for (int i = 0; i < regular; ++i) {
          UniverseCard own;
          if (!ExtraUniverseReadCard(ExtraUniverseCardAt(base, table, week, uint32_t(i)), &own)) continue;
          bool has_a = false, has_b = false;
          for (const auto& person : own.people) has_a |= person.id == r.a, has_b |= person.id == r.b;
          if (!has_a && !has_b) continue;
          ++cards_with;
          together |= has_a && has_b;
          if (own.people.size() == 2 && !(own.flags & 3) && own.kind != 10 && own.state == 1 && at < 0) at = i, kept = has_a ? r.a : r.b;
        }
        if (together) {
          RivalryPlaced(r.name, day, false);
          REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" - {} day {}: the game has the two in one match tonight already", r.name, key, day);
        } else if (at >= 0 && cards_with == 1) {
          uint8_t* c = ExtraUniverseCardAt(base, table, week, uint32_t(at));
          UniverseCard own;
          ExtraUniverseReadCard(c, &own);
          const int rival = kept == r.a ? r.b : r.a;
          int out = -1;
          for (auto& person : own.people)
            if (person.id != kept) out = person.id, person.id = rival;
          own.after = -1;
          if (ExtraUniverseWriteCard(c, own)) {
            on_card.push_back(rival);
            RivalryPlaced(r.name, day, false);
            REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" - {} day {} match {}: the game's one on one for {} made theirs - {} in {}'s place", r.name, key, day, at + 1, kept, rival, out);
          }
        } else {
          REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" - {} day {}: no match of theirs tonight ({})", r.name, key, day,
                      cards_with > 1 ? "both are on the game's card, in different matches" : "the one on the game's card is in a title, contender's or team match");
        }
        continue;
      }
      taken.push_back(r.a), taken.push_back(r.b);
      card.rule = r.tag ? tag_rule : 0, card.title = 255, card.flags = 0, card.kind = r.tag ? 2 : 1;
      card.people = {{r.a, 0, 0}, {r.b, 1, 0}};
      if (r.tag) {  // (a partner each: the next of the ranking who is not the other's team-mate)
        const int pa = single(r.b), pb = single(r.a);
        if (pa >= 0 && pb >= 0) card.people.push_back({pa, 0, 0}), card.people.push_back({pb, 1, 0});
        else card.rule = 0, card.kind = 1;  // (nobody free: one on one again)
      }
    }
    uint8_t* slot = ExtraUniverseCardAt(base, added_table, 0, uint32_t(used_slots));
    if (!slot || !ExtraUniverseWriteCard(slot, card)) continue;
    ++used_slots;
    for (const auto& person : card.people) on_card.push_back(person.id);
    RivalryPlaced(r.name, day, r.final);
    std::string who;  // ("a & partner against b & partner")
    for (const int side : {0, 1}) {
      if (side) who += " against ";
      bool first = true;
      for (const auto& person : card.people)
        if (person.side == side) who += fmt::format("{}{}", first ? "" : " & ", person.id), first = false;
    }
    REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" - {} day {}: {} (rule {:02X}{}) - {}", r.name, key, day,
                r.final ? "the final" : card.people.size() == 4 ? "a tag team match" : "one on one", card.rule, card.flags & 1 ? fmt::format(", for title {}", card.title) : std::string(), who);
  }
  // Survivor Series' 3-ON-3 ELIMINATION (EXTRA_UNIVERSE.md 47): the game's rule 0x0B - the six-person elimination tag,
  // whose record already makes it an elimination - with six people, sides 0 0 0 / 1 1 1 (each person's +19). Both
  // found by BryanCisf for his Universe mod (MIT). A shared night: RAW's three against SmackDown's; a brand's own: its
  // 1-3 against 4-6. The pool's people (not on the card, with a brand, booked by the game), no champion. Not six free:
  // none tonight.
  if (survivor_slots) {
    const uint32_t save = Rd32(base + kSavePtr);
    auto champion = [&](int id) {
      for (int t = 0; save && t < 14; ++t)
        for (int n = 0; n < 2; ++n) {
          const uint8_t* h = base + save + 0x7CD70 + uint32_t(t) * 4 + uint32_t(n) * 2;
          if ((h[0] << 8 | h[1]) == id) return true;
        }
      return false;
    };
    std::vector<int> side_a, side_b;
    for (const int id : pool) {
      if (!is_free(id) || champion(id)) continue;
      const int brand = BrandOf(base, id);
      if (event ? side_a.size() < 3 : brand == 1 && side_a.size() < 3) side_a.push_back(id);
      else if (event ? side_b.size() < 3 : brand == 2 && side_b.size() < 3) side_b.push_back(id);
    }
    if (side_a.size() == 3 && side_b.size() == 3) {
      UniverseCard card;
      card.rule = 0x0B, card.title = 255, card.flags = 0, card.kind = 2;
      card.after = regular - 2;
      for (const int id : side_a) card.people.push_back({id, 0, 0});
      for (const int id : side_b) card.people.push_back({id, 1, 0});
      uint8_t* slot = ExtraUniverseCardAt(base, added_table, 0, uint32_t(used_slots));
      if (slot && ExtraUniverseWriteCard(slot, card)) {
        ++used_slots;
        for (const int id : side_a) taken.push_back(id), on_card.push_back(id);
        for (const int id : side_b) taken.push_back(id), on_card.push_back(id);
        REXLOG_INFO("[svr2011] extra universe: Survivor Series day {} - a 3-on-3 elimination (rule 0B): {} {} {} ({}) against {} {} {} ({})", day,
                    side_a[0], side_a[1], side_a[2], event ? "the brand's 1-3" : "RAW", side_b[0], side_b[1], side_b[2], event ? "its 4-6" : "SmackDown");
      }
    } else {
      REXLOG_INFO("[svr2011] extra universe: Survivor Series day {} - no 3-on-3 elimination tonight: {} and {} free, not three and three", day, side_a.size(), side_b.size());
    }
  }
  int made = 0;
  const int show_k = ExtraShowOfType(type);
  if (extra > save_room && show_k >= 0 && ExtraCardsHost()) {  // (our table: this show's cards for this week, from empty)
    // (our table's own cards are always written with title 255 - ShowRows places any other one, a game card moved in
    // by MoveUnlisted, by its +6. Such a card of this week is kept here - review (d), report aa1d60.)
    uint8_t* table = ExtraCardsHost() + uint32_t(show_k) * kExtraCards * kCard;
    const bool same_week = g_extra_week[size_t(show_k)] == int32_t(day / 7);
    for (uint32_t i = 0; i < kExtraCards; ++i)
      if (!same_week || table[i * kCard + 1] == 255 || !table[i * kCard + 3]) std::memset(table + i * kCard, 0, kCard);
    g_extra_week[size_t(show_k)] = int32_t(day / 7);
  }
  for (int k = 0; k < extra; ++k) {
    const bool tag = (k % 2) == 1;
    UniverseCard card;
    card.rule = tag ? tag_rule : 0;
    card.title = 255, card.flags = 0, card.kind = tag ? 2 : 1;
    card.after = regular - 2;  // (before the show's last regular card: every one of ours, in the order made)
    int a0 = -1, a1 = -1, b0 = -1, b1 = -1;
    bool team_a = false, team_b = false;
    if (tag) team_a = team(&a0, &a1), team_b = team(&b0, &b1);
    else {
      // (a division with MATCHES AMONG ITS OWN that has two members free: they meet first)
      for (const auto& group : groups) {
        std::vector<int> free_members;
        for (const int id : group)
          if (!HasId(on_card, id) && !HasId(taken, id)) free_members.push_back(id);
        for (size_t i = 0; a0 < 0 && i < free_members.size(); ++i)
          for (size_t j = i + 1; a0 < 0 && j < free_members.size(); ++j)
            if (!TeamMates(base, free_members[i], free_members[j])) a0 = free_members[i], b0 = free_members[j];
      }
      if (a0 >= 0) {
        taken.push_back(a0), taken.push_back(b0);
        REXLOG_INFO("[svr2011] extra universe: {} day {} - a match of a division: {} against {}", key, day, a0, b0);
      } else {
        a0 = single(), b0 = a0 < 0 ? -1 : single(a0);
      }
    }
    if (a0 < 0 || b0 < 0 || (tag && (a1 < 0 || b1 < 0))) break;
    card.people.push_back({a0, 0, 0}), card.people.push_back({b0, 1, 0});
    if (tag) card.people.push_back({a1, 0, 0}), card.people.push_back({b1, 1, 0});
    uint8_t* slot = k < save_room ? ExtraUniverseCardAt(base, added_table, 0, uint32_t(k + used_slots)) : nullptr;
    if (k >= save_room && show_k >= 0 && ExtraCardsHost()) {  // (our table's next free card - a kept moved card stays; title 255)
      uint8_t* table = ExtraCardsHost() + uint32_t(show_k) * kExtraCards * kCard;
      for (uint32_t i = 0; i < kExtraCards && !slot; ++i)
        if (!table[i * kCard + 3]) slot = table + i * kCard;
    }
    if (!slot || !ExtraUniverseWriteCard(slot, card)) break;
    if (k >= save_room) g_extra_any = true;
    ++made;
    REXLOG_INFO("[svr2011] extra universe: {} day {} - an added match ({}): {}{}", key, day, tag ? "tag team" : "one on one", a0,
                tag ? fmt::format(" & {}{} against {} & {}{}", a1, team_a ? " (a team)" : "", b0, b1, team_b ? " (a team)" : "") : fmt::format(" against {}", b0));
  }
  if (made < extra)  // (the roster ran out - only people the game has in Universe are taken: fewer matches, never DEFAULT ones)
    REXLOG_INFO("[svr2011] extra universe: {} day {} - the night has {} matches, not {}: only {} superstars were free for the added matches", key, day,
                regular + rival_slots + made, regular + rival_slots + extra, pool.size());
}
}  // namespace svr2011

// Typing a name with a controller: the hub's left menu must not act on the pad while the game's keyboard is up.
// Every menu of the hub has an input receiver at +28 (the hub's function table 8201EB10, the receiver's 8201EA88),
// and the receiver's per-frame read (sub_823D6250) does nothing while its +224 is 0 - the gate the game itself
// closes on the hub (receiver slot 4, sub_8274B098) when a page takes over, and opens again (slot 5, sub_82349D80:
// 1, which the read turns into 2 a frame later). sub_82493B98 is the hub's own step (its page-switch state machine
// at +296), run each frame with the hub in r3: while our keyboard is up the gate is closed here, and opened again
// when it is gone - only if it was open before. Read from the image's data (EXTRA_UNIVERSE.md 30.10); not run yet.
REX_EXTERN(__imp__sub_82493B98);
REX_HOOK_RAW(sub_82493B98) {
  static uint32_t held = 0;  // (the hub whose gate we closed)
  const uint32_t hub = ctx.r3.u32;
  uint8_t* gate = base + hub + 28 + 224;
  const uint32_t now = uint32_t(gate[0]) << 24 | uint32_t(gate[1]) << 16 | uint32_t(gate[2]) << 8 | gate[3];
  if (svr2011::ExtraUniverseTyping()) {
    if (now != 0) {
      gate[0] = gate[1] = gate[2] = gate[3] = 0;
      held = hub;
      REXLOG_INFO("[svr2011] extra universe: typing - the hub's input held (its gate was {})", now);
    }
  } else if (held) {
    if (held == hub && now == 0) {
      gate[3] = 1;
      REXLOG_INFO("[svr2011] extra universe: typing - the hub's input back");
    }
    held = 0;
  }
  __imp__sub_82493B98(ctx, base);
}

// A show's match count (sub_825AC908: every list of a show's matches starts with it). The hub builds its match list
// the moment the calendar arrives on a day - with the list open, before the pad hook's next tick - and showed the
// game's own matches only when ours were made a tick later (seen on the pay-per-view, EXTRA_UNIVERSE.md 30.12). So
// the day's added matches are made here too, before the count is taken. The registers are put back: the ranking
// lists are asked from the game with this context.
namespace svr2011 {
void TakeOffMapLog(uint8_t* base);  // (test aid SVR2011_TEST_TAKEOFF_MAP - below)
}  // namespace svr2011
REX_EXTERN(__imp__sub_825AC908);
REX_HOOK_RAW(sub_825AC908) {
  if (REXCVAR_GET(extra_universe)) {
    const PPCContext saved = ctx;
    svr2011::ExtraUniverseFillMatches(&ctx, base);
    ctx = saved;
  }
  // (report aa1d60: a card the save counts but the game's 8 rows leave out - a cash-in on a full night, a save from
  // before the fix - goes to our table before the count is taken)
  svr2011::MoveUnlisted(base, nullptr);
  svr2011::TakeOffMapLog(base);
  __imp__sub_825AC908(ctx, base);
  // (more than 8 matches, stage 1 - EXTRA_UNIVERSE.md 32.3: today's show's cards of our own table, past the game's rows)
  if (!svr2011::g_extra_any.load(std::memory_order_relaxed)) return;
  uint8_t* p = svr2011::Block(base);
  if (!p) return;
  const int k = svr2011::ExtraShowOfType(svr2011::StockType(svr2011::Rd32(p + svr2011::kDay)));
  if (k >= 0) ctx.r3.u64 += svr2011::ExtraUsed(base, svr2011::ExtraCardsOf(base, uint32_t(k)));
  // (the MATCHES page in pages of 8: inside its scope, the window's count)
  if (svr2011::t_page_scope > 0 && k >= 0 && svr2011::ExtraCardsOf(base, uint32_t(k))) {
    const size_t rows = svr2011::TodayRows(base).size();
    const int w = svr2011::PageWindow(rows);
    ctx.r3.u64 = uint64_t(std::min<int>(8, std::max<int>(0, int(rows) - 8 * w)));
  }
}

REX_EXTERN(__imp__sub_825AD8E0);
REX_EXTERN(__imp__sub_825B6BE0);
// Test aid SVR2011_TEST_PAIR=<id>:<id>=<value>[,...]: once, with the hub up, the friendship of two superstars is set
// (the game's own setter, sub_825AD8E0(object, a, b, value), with a stand-in object whose +4 is the pair table,
// P + 3616) - a team's members put under 30 so that the next played match lets the game break the team up.
namespace svr2011 {
void ExtraUniverseTestPairs(void* guest_context, uint8_t* base) {
  static const char* const pairs = std::getenv("SVR2011_TEST_PAIR");
  static bool done = false;
  const uint32_t save = Rd32(base + kSavePtr);
  // Test aid SVR2011_TEST_HOLDER=<title>:<id>[,...]: once, with the hub up, the title's first holder (a singles title)
  // - a champion for a belt that has none, to see a show's own belt booked and defended.
  static const char* const hold = std::getenv("SVR2011_TEST_HOLDER");
  static bool held = false;
  if (hold && !held && guest_context && save) {
    held = true;
    for (const char* at = hold; at && *at;) {
      const int title = std::atoi(at);
      const char* colon = std::strchr(at, ':');
      const int id = colon ? std::atoi(colon + 1) : 0x200;
      if (title >= 0 && title <= 13 && id >= 0 && id < 0x200) {
        uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
        const uint32_t was = uint32_t(h[0]) << 8 | h[1];
        h[0] = uint8_t(id >> 8), h[1] = uint8_t(id), h[2] = 0x02, h[3] = 0x00;
        REXLOG_INFO("[svr2011] extra universe: test - title {} held by {} (its holder was {})", title, id, was);
      }
      at = std::strchr(at, ',');
      if (at) ++at;
    }
  }
  // Test aid SVR2011_TEST_VACATE=<title>[,<title>...]: once, with the hub up, the titles have no holder (both of a
  // title's two places 0x200 at save + 0x7CD70 + title * 4) - to see whether a title match on a vacant belt crowns.
  // (with SVR2011_TEST_CONTENDER: once, every title's contender row as the game's own lookup gives it -
  // sub_825B6BE0(list, title, slot), asked from the game - beside the port's reading)
  if (static bool rows_told = false; !rows_told && std::getenv("SVR2011_TEST_CONTENDER") && guest_context && save) {
    rows_told = true;
    PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
    const uint32_t list = save + kUniverse + 20776;
    for (int title = 0; title < 14; ++title)
      for (int slot = 0; slot < 2; ++slot) {
        const uint32_t at = Call(ctx, base, __imp__sub_825B6BE0, {list, uint64_t(title), uint64_t(slot)});
        const int game = at ? int(at - list) / 4 : -1, ours = ContenderRowIndex(title, slot);
        // (a tag team title's second place other than 12's: the game gives the first again, we give none)
        const bool agree = game == ours || (slot == 1 && title != 12 && ours == -1 && game == ContenderRowIndex(title, 0));
        if (slot == 0 || game >= 0) REXLOG_INFO("[svr2011] extra universe: test - contender row of title {} place {}: the game {} - the port {}{}", title, slot, game, ours, agree ? "" : "  DIFFERENT");
      }
  }
  static const char* const vacate = std::getenv("SVR2011_TEST_VACATE");
  static bool vacated = false;
  if (vacate && !vacated && guest_context && save) {
    vacated = true;
    for (const char* at = vacate; at && *at;) {
      const int title = std::atoi(at);
      if (title >= 0 && title <= 13) {
        uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
        const uint32_t was = uint32_t(h[0]) << 8 | h[1];
        h[0] = 0x02, h[1] = 0x00, h[2] = 0x02, h[3] = 0x00;
        REXLOG_INFO("[svr2011] extra universe: test - title {} made vacant (its holder was {})", title, was);
      }
      at = std::strchr(at, ',');
      if (at) ++at;
    }
  }
  if (!pairs || done || !guest_context || !save || !g_memory) return;
  done = true;
  static uint32_t room = 0;
  if (!room) room = g_memory->SystemHeapAlloc(16);
  if (!room) return;
  Wr32(base + room, 0), Wr32(base + room + 4, save + kUniverse + 3616);
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  for (const char* at = pairs; at && *at;) {
    int a = 0, b = 0, value = 0;
    if (std::sscanf(at, "%d:%d=%d", &a, &b, &value) == 3) {
      Call(ctx, base, __imp__sub_825AD8E0, {room, uint64_t(a), uint64_t(b), uint64_t(int64_t(value))});
      REXLOG_INFO("[svr2011] extra universe: test - the friendship of {} and {} set to {}", a, b, value);
    }
    at = std::strchr(at, ',');
    if (at) ++at;
  }
}
}  // namespace svr2011

// Tag teams that last (the user's item 8; EXTRA_UNIVERSE.md 35). After a played match the relationship pass asks
// sub_825C2408 for each person of the match: a member of their team who has no teammate at friendship level 2 or
// above (a pair value of 30) is taken out, and a team left with one member is wiped - the tag team champions' team
// excepted. With TAG TEAMS: LAST (EDIT CHAMPIONSHIPS) the game does not get to do it: the pair values still move,
// the team stays until the player breaks it up on the hub's TEAMS page. Teams are still made and grown as before.
REX_EXTERN(__imp__sub_825C2408);
REX_HOOK_RAW(sub_825C2408) {
  if (REXCVAR_GET(extra_universe) && svr2011::ExtraUniverseTeamsLast()) {
    static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
    if (log) REXLOG_INFO("[svr2011] extra universe: test - tag teams last: the break-up check for a match's people skipped (from {:08X})", uint32_t(ctx.lr));
    return;
  }
  __imp__sub_825C2408(ctx, base);
}

// ---- rivalries (CREATE RIVALRY; EXTRA_UNIVERSE.md 39). The game has one number a pair of superstars and nothing
// with a start and an end; a rivalry of ours makes the two enemies as it is made (the pair's value through the
// game's own setter - enemies for the game from -30 down, the strongest level from -110), gets a match a week on
// its show (ExtraUniverseFillMatches: one on one, then a tag team match with a partner each, by turns) and its
// final on the next pay-per-view the two's brand is on, in the rule picked. The two stay enemies after it.
namespace svr2011 {
namespace {
int ShowBrand(const std::string& show) {  // (1 RAW, 2 SmackDown, 0 both)
  if (show == "raw") return 1;
  if (show == "smackdown") return 2;
  if (show.rfind("show:", 0) == 0)
    if (const ShowMod* m = FindShowMod(show.substr(5))) return m->base == 1 || m->base == 2 ? m->base : 0;
  return 0;
}
uint32_t RivalryEnd(uint32_t day, int brand) {  // (the next pay-per-view night the brand is on)
  for (uint32_t m = 0; m < 13; ++m) {
    const uint32_t ppv = (day / 28 + m) * 28 + 27;
    if (ppv <= day) continue;
    const int event = EventBrand(Month(ppv));
    if (!event || !brand || event == brand) return ppv;
  }
  return (day / 28 + 1) * 28 + 27;
}
}  // namespace

std::vector<RivalNight> RivalryTonight(const std::string& key, uint32_t day) {
  std::lock_guard lock(g_mutex);
  if (!g_tournaments_read) ReadTournaments();
  std::vector<RivalNight> out;
  for (const Rivalry& r : g_rivalries) {
    if (r.state != 0 || r.placed_day == day || r.made_day == day) continue;
    if (key == "ppv" ? r.end_day == day : (r.show == key && day < r.end_day))
      out.push_back({r.name, r.a, r.b, r.weeks % 2 == 1, key == "ppv", r.rule, r.for_title});
  }
  return out;
}
void RivalryPlaced(const std::string& name, uint32_t day, bool final) {
  std::lock_guard lock(g_mutex);
  for (Rivalry& r : g_rivalries)
    if (r.name == name && r.state == 0) {
      r.placed_day = day, r.changed_day = day;
      if (final) r.state = 1;
      else ++r.weeks;
      WriteTournaments();
      return;
    }
}
// As a day is left (the advance's hook, the lock held): a final on that day's card is read - the winner's finishing
// place is 1 or 3; a rivalry whose pay-per-view has passed without a final on a card ends without one.
void RivalryResults(uint8_t* base, uint32_t day) {
  if (!REXCVAR_GET(extra_universe)) return;
  if (!g_tournaments_read) ReadTournaments();
  bool changed = false;
  for (Rivalry& r : g_rivalries) {
    if (r.state == 2 || day < r.end_day) continue;
    for (const int table : {3, 13})
      for (uint32_t i = 0; r.state == 1 && r.winner < 0 && i < (table == 3 ? 6u : 4u); ++i) {
        UniverseCard card;
        if (!ExtraUniverseReadCard(ExtraUniverseCardAt(base, table, 0, i), &card) || card.state != 2) continue;
        bool has_a = false, has_b = false;
        for (const auto& person : card.people) has_a |= person.id == r.a, has_b |= person.id == r.b;
        if (!has_a || !has_b) continue;
        for (const auto& person : card.people)
          if ((person.place == 1 || person.place == 3) && (person.id == r.a || person.id == r.b)) r.winner = person.id;
      }
    REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" is over - {}", r.name,
                r.winner >= 0 ? fmt::format("{} beat {} in the final", r.winner, r.winner == r.a ? r.b : r.a) : std::string(r.state == 1 ? "its final was not played" : "its pay-per-view passed without a final"));
    r.state = 2, r.changed_day = day + 1;
    changed = true;
  }
  if (changed) WriteTournaments();
}

// The title a superstar holds alone (a singles title), -1 none.
int ExtraUniverseTitleOf(uint8_t* base, int id) {
  const uint32_t save = Rd32(base + kSavePtr);
  for (int t = 0; save && t < 14; ++t) {
    const uint8_t* h = base + save + 0x7CD70 + uint32_t(t) * 4;
    if ((h[0] << 8 | h[1]) == id && (h[2] << 8 | h[3]) == 0x200) return t;
  }
  return -1;
}

// The superstars a rivalry on the show can be between: the rankings of the show's brand - world and mid-card, or the
// women's - merged line by line, without those who are in a running rivalry.
std::vector<ExtraRank> ExtraUniverseRivalryPeople(void* guest_context, uint8_t* base, const std::string& show, bool women, bool free_only) {
  std::vector<int> titles;
  std::vector<int> busy;
  {
    std::lock_guard lock(g_mutex);
    if (!g_tournaments_read) ReadTournaments();
    const int brand = ShowBrand(show);
    for (int b = 1; b <= 2; ++b) {
      if (brand && brand != b) continue;
      if (women) titles.push_back(g_belts[size_t(b - 1) * 4 + 3]);
      else titles.push_back(g_belts[size_t(b - 1) * 4]), titles.push_back(g_belts[size_t(b - 1) * 4 + 2]);
    }
    for (const Rivalry& r : g_rivalries)
      if (free_only && r.state < 2) busy.push_back(r.a), busy.push_back(r.b);
  }
  std::vector<std::vector<ExtraRank>> lists;
  for (const int title : titles) lists.push_back(ExtraUniverseRanking(guest_context, base, title));
  std::vector<ExtraRank> out;
  for (size_t line = 0; line < 50; ++line)
    for (const auto& list : lists) {
      if (line >= list.size()) continue;
      const int id = list[line].id;
      if (std::find(busy.begin(), busy.end(), id) != busy.end()) continue;
      if (std::none_of(out.begin(), out.end(), [&](const ExtraRank& r) { return r.id == id; })) out.push_back(list[line]);
    }
  return out;
}

std::string ExtraUniverseNewRivalry(void* guest_context, uint8_t* base, const std::string& name, const std::string& show, int a, int b, int rule, bool for_title) {
  if (name.empty() || name.find('|') != std::string::npos) return "A NAME, PLEASE.";
  if (a == b || a < 0 || b < 0 || a >= 0x200 || b >= 0x200) return "TWO SUPERSTARS, PLEASE.";
  if (rule < 0 || rule >= 119 || (rule >= 20 && rule <= 24) || rule == 86) return "NOT A MATCH FOR TWO.";
  const uint32_t save = Rd32(base + kSavePtr);
  if (!guest_context || !save || !g_memory) return "NOT NOW.";
  Rivalry r;
  {
    std::lock_guard lock(g_mutex);
    if (!g_tournaments_read) ReadTournaments();
    for (const Rivalry& o : g_rivalries) {
      if (o.name == name) return "A RIVALRY HAS THAT NAME.";
      if (o.state < 2 && (o.a == a || o.b == a || o.a == b || o.b == b)) return "ONE OF THEM IS IN A RIVALRY ALREADY.";
    }
    const uint8_t* p = Block(base);
    if (!p) return "NOT NOW.";
    r.name = name, r.show = show, r.a = a, r.b = b, r.rule = rule, r.for_title = for_title;
    r.made_day = r.changed_day = Rd32(p + kDay);
    r.end_day = RivalryEnd(r.made_day, ShowBrand(show));
    g_rivalries.push_back(r);
    WriteTournaments();
  }
  // (enemies at once: the game's own setter, a stand-in object whose +4 is the pair table - as the test aid's)
  static uint32_t room = 0;
  if (!room) room = g_memory->SystemHeapAlloc(16);
  if (room) {
    Wr32(base + room, 0), Wr32(base + room + 4, save + kUniverse + 3616);
    Call(*static_cast<PPCContext*>(guest_context), base, __imp__sub_825AD8E0, {room, uint64_t(a), uint64_t(b), uint64_t(int64_t(-120))});
  }
  REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" made - {}: {} against {}, enemies now; the final on day {} (rule {:02X}{})", name, show, a, b, r.end_day, rule, for_title ? ", for the title" : "");
  return {};
}

std::vector<ExtraRivalry> ExtraUniverseRivalries(uint8_t* base) {
  std::lock_guard lock(g_mutex);
  if (!g_tournaments_read) ReadTournaments();
  const uint8_t* p = Block(base);
  const uint32_t day = p ? Rd32(p + kDay) : 0;
  std::vector<ExtraRivalry> out;
  for (const Rivalry& r : g_rivalries) {
    ExtraRivalry e;
    e.name = r.name, e.show = r.show, e.a = r.a, e.b = r.b, e.rule = r.rule, e.for_title = r.for_title, e.weeks = r.weeks, e.state = r.state, e.winner = r.winner;
    e.month = int(Month(r.end_day)), e.days_left = r.end_day > day ? int(r.end_day - day) : 0;
    e.a_name = RosterNameOf(base, uint32_t(r.a)), e.b_name = RosterNameOf(base, uint32_t(r.b));
    if (r.winner >= 0) e.winner_name = RosterNameOf(base, uint32_t(r.winner));
    out.push_back(std::move(e));
  }
  return out;
}

bool ExtraUniverseEndRivalry(int index) {
  std::lock_guard lock(g_mutex);
  if (!g_tournaments_read) ReadTournaments();
  if (index < 0 || index >= int(g_rivalries.size())) return false;
  REXLOG_INFO("[svr2011] extra universe: rivalry \"{}\" taken off the list (the two stay as they are)", g_rivalries[size_t(index)].name);
  g_rivalries.erase(g_rivalries.begin() + index);
  WriteTournaments();
  return true;
}
}  // namespace svr2011

// ---- created divisions (CREATE DIVISION; EXTRA_UNIVERSE.md 40)
namespace svr2011 {
namespace {
int TitleClassOf(int title) {  // (0 world, 1 tag team, 2 mid-card, 3 women's)
  const int own = ExtraUniverseBeltClass(uint32_t(title));
  if (own >= 0 && own < 4) return own;
  return title == 0 || title == 1 ? 0 : title == 12 ? 1 : title == 7 || title == 11 ? 3 : 2;
}
}  // namespace

std::vector<ExtraDivision> ExtraUniverseDivisionsList() {
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  std::vector<ExtraDivision> out;
  for (const Division& d : g_created_divisions) out.push_back({d.name, d.show, d.title, d.closed, d.matches, d.members});
  return out;
}

std::string ExtraUniverseSaveDivision(const ExtraDivision& in, const std::string& was) {
  if (in.name.empty() || in.name.find('|') != std::string::npos) return "A NAME, PLEASE.";
  if (in.title < 0 || in.title > 13 || kTitleWords[in.title].tag) return "A SINGLES TITLE, PLEASE.";
  if (in.members.size() < 2) return "TWO MEMBERS AT LEAST.";
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  for (const Division& d : g_created_divisions) {
    if (d.name == was) continue;
    if (d.name == in.name) return "A DIVISION HAS THAT NAME.";
    if (in.closed && d.closed)
      for (const int id : in.members)
        if (HasId(d.members, id)) return "A MEMBER IS IN ANOTHER CLOSED DIVISION.";
  }
  Division d;
  d.name = in.name, d.show = in.show, d.title = in.title, d.closed = in.closed, d.matches = in.matches, d.members = in.members;
  bool replaced = false;
  for (Division& o : g_created_divisions)
    if (!was.empty() && o.name == was) o = d, replaced = true;
  if (!replaced) g_created_divisions.push_back(d);
  WriteDivisionsFile();
  std::string ids;
  for (const int id : d.members) ids += (ids.empty() ? "" : ",") + std::to_string(id);
  REXLOG_INFO("[svr2011] extra universe: division \"{}\" {} - {}, title {}, {}{}: {}", d.name, replaced ? "changed" : "made", d.show, d.title,
              d.closed ? "closed" : "open", d.matches ? ", matches among its own" : "", ids);
  return {};
}

bool ExtraUniverseRemoveDivision(const std::string& name) {
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  const auto it = std::find_if(g_created_divisions.begin(), g_created_divisions.end(), [&](const Division& d) { return d.name == name; });
  if (it == g_created_divisions.end()) return false;
  g_created_divisions.erase(it);
  WriteDivisionsFile();
  REXLOG_INFO("[svr2011] extra universe: division \"{}\" removed", name);
  return true;
}

// A division's members by their points in the title's class, the title's holder left out - the ranking a show's own
// belt has none of in the game (38.9). Empty: no division has the title.
std::vector<ExtraRank> ExtraUniverseDivisionRanking(void* guest_context, uint8_t* base, int title) {
  std::vector<int> members;
  {
    std::lock_guard lock(g_mutex);
    if (!g_divisions_read) ReadDivisions();
    for (const Division& d : g_created_divisions)
      if (d.title == title)
        for (const int id : d.members)
          if (!HasId(members, id)) members.push_back(id);
  }
  std::vector<ExtraRank> out;
  const uint32_t save = Rd32(base + kSavePtr);
  const uint8_t* p = Block(base);
  if (members.empty() || !guest_context || !save || !p) return out;
  const uint8_t* h = base + save + 0x7CD70 + uint32_t(title) * 4;
  const int h0 = h[0] << 8 | h[1], h1 = h[2] << 8 | h[3];
  static const uint32_t kOffset[4] = {0, 4, 2, 6};
  const uint32_t at = kOffset[TitleClassOf(title) & 3];
  PPCContext& ctx = *static_cast<PPCContext*>(guest_context);
  for (const int id : members) {
    if (id == h0 || id == h1) continue;
    const int place = PlaceOf(ctx, base, id);
    if (place < 0 || place >= 150) continue;
    const uint8_t* e = p + 16 + uint32_t(place) * 24 + at;
    ExtraRank r;
    r.id = id, r.points = e[0] << 8 | e[1], r.value = r.points;
    r.name = RosterNameOf(base, uint32_t(id));
    if (r.name.empty()) r.name = fmt::format("#{}", id);
    out.push_back(std::move(r));
  }
  std::stable_sort(out.begin(), out.end(), [](const ExtraRank& a, const ExtraRank& b) { return a.points > b.points; });
  return out;
}

std::vector<std::vector<int>> ExtraUniverseMatchGroups(const std::string& show) {
  std::lock_guard lock(g_mutex);
  if (!g_divisions_read) ReadDivisions();
  std::vector<std::vector<int>> out;
  for (const Division& d : g_created_divisions)
    if (d.matches && d.show == show) out.push_back(d.members);
  return out;
}
}  // namespace svr2011

// ---- a custom show's own staff (EXTRA_UNIVERSE.md 41): asked by the staff mods' model lookup
namespace svr2011 {
std::string ExtraUniverseStaff(const char* role) {
  if (!REXCVAR_GET(extra_universe) || !role) return {};
  std::lock_guard lock(g_staff_mutex);
  return std::string(role) == "referee" ? g_staff_referee : std::string(role) == "ring_announcer" ? g_staff_announcer : std::string();
}
}  // namespace svr2011

// ---- test aid SVR2011_TEST_UNIVERSE_SCENES (EXTRA_UNIVERSE.md 43): log only - which of the game's three scene pickers
// took what at each Universe match's set-up (sub_825AAE08 on G = *(0x82EC4B50)), the five scene slots and the scene
// people after it, each scene object made (its UNVS number) and the separate 9000 / 9100 scenes. Nothing is changed.
namespace svr2011 {
namespace {
bool ScenesLog() {
  static const bool on = std::getenv("SVR2011_TEST_UNIVERSE_SCENES") != nullptr;
  return on;
}
uint32_t SceneG(uint8_t* base) { return Rd32(base + 0x82EC4B50u); }
}  // namespace
}  // namespace svr2011

// CUTSCENES (OPTIONS -> GAME; universe_scene_rate): how often a played WWE Universe match gets a story scene. -1 the
// game's own (as before), 0 never, 100 every match, in steps of 10. One roll at each match's set-up (sub_825AAE08): a
// miss = the booking script's scenes (picker 2) and the free scenes (picker 3) take nothing, as a show set OFF; a hit =
// picker 2 as the game's, and if it took nothing picker 3 is asked again (up to 60 times, its own draw each time) until a
// slot is filled, a scene among the last 4 taken put back for another (the slots, people and casts of G +36 to +2836, all
// the picker writes [C asm]), the last one kept if no other comes. Who it casts stays the game's pick.
// Never more than the game's own: a show set OFF stays off; SPECIAL REFEREE and the types no ally runs into have no
// scenes (ExtraUniverseScenesOff); Slobber Knocker, HCTP / SYM rooms and a match of six keep the game's own pick.
// Online matches never reach the set-up (sub_825AB040: G, offline, the mode block's Universe flag +128 +5556). An
// exhibition match with WWE Universe on DOES: the game counts it as a Universe custom match (its result written, G+20),
// and its set-up draws the scene too - "CUTSCENES 0 - match 0 (2 people): no scene" in r0a60 / r0b30, exhibition one on
// ones, 30 Dec; the game's own draw gives about one in four an attack before the bell or a run-in (Extras). So 0 stops
// those as well, and 100 gives every such exhibition one; the row's text says so. Until seen in a game: only with
// (formerly behind SVR2011_SCENE_RATE; shown since 30 Dec).
REXCVAR_DEFINE_INT32(universe_scene_rate, -1, "Gameplay",
                     "WWE Universe: how often a played match gets a story scene, 0-100 (-1: the game's own; OPTIONS -> GAME -> CUTSCENES)");
REX_EXTERN(sub_828B4A48);  // (a rule's record: +0 its people count, s16)
namespace svr2011::hctp {
bool HctpRoomLoaded();
}
namespace svr2011 {
namespace {
enum class SceneRoll { kGame, kNone, kScene };
std::atomic<SceneRoll> g_scene_roll{SceneRoll::kGame};
std::vector<uint32_t> g_filled_keys;  // (kind << 16 | entry: each slot a picker filled since the last clear, sub_825A51D0)
std::vector<uint32_t> g_recent_scenes;                    // (kind << 16 | entry, the newest last; the game thread only)
constexpr size_t kRecentScenes = 4;
constexpr int kSceneTries = 60;
// The game's Mersenne Twister (sub_826AB848, the scene draws' random numbers): 624 words at 0x82ED6A30 and the next
// index at 0x82DB10F8. The re-asks keep it as one ask would have left it, so nothing after the set-up (the match, a
// recording of it, its replay) draws other numbers than with the game's single ask.
constexpr uint32_t kTwister = 0x82ED6A30, kTwisterSize = 624 * 4, kTwisterIndex = 0x82DB10F8;
struct TwisterState {
  std::vector<uint8_t> words, index;
  void Keep(const uint8_t* base) {
    words.assign(base + kTwister, base + kTwister + kTwisterSize);
    index.assign(base + kTwisterIndex, base + kTwisterIndex + 4);
  }
  void Put(uint8_t* base) const {
    if (words.size() != kTwisterSize || index.size() != 4) return;
    std::copy(words.begin(), words.end(), base + kTwister);
    std::copy(index.begin(), index.end(), base + kTwisterIndex);
  }
};
// The match set-up's people: the rule of the selection's page (*(0x82EDE630) + its +13520 x 1352), as sub_825AAE08 reads it.
int SetUpPeople(PPCContext& ctx, uint8_t* base) {
  const uint32_t sel = Rd32(base + 0x82EDE630u);
  if (!sel) return 0;
  const uint32_t page = Rd32(base + sel + 13520);
  if (page > 8) return 0;
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u64 - 1024;
  c.r3.u64 = Rd32(base + sel + page * 1352);
  sub_828B4A48(c, base);
  return c.r3.u32 ? int(int16_t(uint16_t(base[c.r3.u32] << 8 | base[c.r3.u32 + 1]))) : 0;
}
SceneRoll RollScene(PPCContext& ctx, uint8_t* base, int* rate_out, int* people_out) {
  const int rate = UniverseSceneRate();
  *rate_out = rate, *people_out = -1;
  if (rate < 0) return SceneRoll::kGame;
  if (SlobberKnockerMatch() || hctp::HctpRoomLoaded()) return SceneRoll::kGame;
  const int people = SetUpPeople(ctx, base);
  *people_out = people;
  if (people >= 6) return SceneRoll::kGame;  // (the game itself lets no scene person join a match of six)
  if (rate == 0) return SceneRoll::kNone;
  if (rate >= 100) return SceneRoll::kScene;
  static std::mt19937 rng{std::random_device{}()};
  return int(rng() % 100) < rate ? SceneRoll::kScene : SceneRoll::kNone;
}
bool RecentScene(uint32_t key) { return std::find(g_recent_scenes.begin(), g_recent_scenes.end(), key) != g_recent_scenes.end(); }
void NoteScene(uint32_t key) {
  g_recent_scenes.erase(std::remove(g_recent_scenes.begin(), g_recent_scenes.end(), key), g_recent_scenes.end());
  g_recent_scenes.push_back(key);
  if (g_recent_scenes.size() > kRecentScenes) g_recent_scenes.erase(g_recent_scenes.begin());
}
}  // namespace
// (on for players since 30 Dec: the picker rows on m41 - 100 a scene 3 of 3, 0 none 3 of 3, 50 five and five - and Cutscene Porting's
// o1 on m40e, whole matches with scenes at 100. Its start is GAME'S OWN, so nothing changes until a player moves it.)
bool UniverseSceneRateRow() { return true; }
int UniverseSceneRate() {
  if (!UniverseSceneRateRow()) return -1;
  const int v = REXCVAR_GET(universe_scene_rate);
  return v < 0 ? -1 : std::min(v, 100);
}
void StepUniverseSceneRate(int dir) {  // (GAME'S OWN, 0, 10 ... 100, round)
  const int now = REXCVAR_GET(universe_scene_rate);
  int step = now < 0 ? -1 : std::min(now / 10, 10);
  step = (step + 1 + (dir ? dir : 1) + 12) % 12 - 1;
  const std::string next = std::to_string(step < 0 ? -1 : step * 10);
  rex::cvar::SetFlagByName("universe_scene_rate", next);
  SaveConfigSetting("universe_scene_rate", next);
  REXLOG_INFO("[svr2011] options: CUTSCENES {}", step < 0 ? std::string("GAME'S OWN") : next);
}
std::string UniverseSceneRateText() {
  const int v = REXCVAR_GET(universe_scene_rate);
  return v < 0 ? std::string("GAME'S OWN") : std::to_string(std::min(v, 100));
}
}  // namespace svr2011

// One scene a match (Main, 30 Dec): an exhibition with WWE Universe on draws a Universe scene of its own here, before EXHIBITION SCENES
// is asked (its take comes at the show's end, ~0.7 s later: x_c1). So that setting decides first, at this set-up (exhib_scenes.cpp,
// Cutscene Porting's ExhibSceneAtSetUp: true = its scene plays before this match), and then this match draws no Universe scene, whatever
// UNIVERSE SCENES says, the game's own too. ExhibUniverseSceneFilled: whether this set-up's pickers filled a slot - EXHIBITION SCENES' net.
namespace svr2011 {
bool ExhibSceneAtSetUp(PPCContext& ctx, uint8_t* base);  // (exhib_scenes.cpp)
namespace {
std::atomic<bool> g_universe_filled{false};
}
bool ExhibUniverseSceneFilled() { return g_universe_filled.load(); }
}  // namespace svr2011
REX_EXTERN(__imp__sub_825AAE08);
REX_HOOK_RAW(sub_825AAE08) {
  using namespace svr2011;
  const uint32_t g = ctx.r3.u32;
  g_filled_keys.clear();
  if (g && g == SceneG(base)) g_universe_filled = false;
  if (g && g == SceneG(base)) {
    int rate = -1, people = -1;
    SceneRoll roll = RollScene(ctx, base, &rate, &people);
    if (ExhibSceneAtSetUp(ctx, base)) {
      roll = SceneRoll::kNone;
      REXLOG_INFO("[svr2011] universe scenes: match {} - an EXHIBITION SCENES scene plays before or after it: no WWE Universe scene (one a match)",
                  Rd32(base + g + 24));
    }
    g_scene_roll = roll;
    if (rate >= 0)
      REXLOG_INFO("[svr2011] universe scenes: CUTSCENES {} - match {} ({} people): {}", rate, Rd32(base + g + 24), people,
                  roll == SceneRoll::kScene ? "a scene" : roll == SceneRoll::kNone ? "no scene" : "the game's own (left out here)");
  } else {
    g_scene_roll = SceneRoll::kGame;
  }
  const bool log = ScenesLog() && g && g == SceneG(base);
  if (log)
    REXLOG_INFO("[svr2011] universe scenes: set-up - match {}, G+28 {}, fixed-scene flag G+3028 {}, G+3036 {}", Rd32(base + g + 24),
                Rd32(base + g + 28), Rd32(base + g + 3028), Rd32(base + g + 3036));
  __imp__sub_825AAE08(ctx, base);
  g_scene_roll = SceneRoll::kGame;  // (the pickers have this one caller: nothing else rolls)
  if (g && g == SceneG(base))
    for (uint32_t k = 0; k < 5; ++k)
      if (static_cast<int32_t>(Rd32(base + g + 36 + 408 * k + 4)) != -1) g_universe_filled = true;  // (a slot's entry: a scene comes)
  if (!log) return;
  std::string slots, people;
  for (uint32_t k = 0; k < 5; ++k) {
    const uint32_t s = g + 36 + 408 * k;
    if (Rd32(base + s + 404) || static_cast<int32_t>(Rd32(base + s + 4)) != -1)
      slots += fmt::format(" [slot {}: +0 {}, entry {}, in use {}, kind byte {}]", k, Rd32(base + s), static_cast<int32_t>(Rd32(base + s + 4)),
                           Rd32(base + s + 404), base[s + 159]);
  }
  for (uint32_t k = 0; k < 4; ++k) {
    const uint32_t id = Rd32(base + g + 2080 + 40 * k);
    if (id != 512) people += fmt::format(" {}", id);
  }
  REXLOG_INFO("[svr2011] universe scenes: set-up done -{} scene people:{}", slots.empty() ? " no slot filled;" : slots + ";",
              people.empty() ? " none" : people);
}

REX_EXTERN(__imp__sub_825BC8F0);
REX_HOOK_RAW(sub_825BC8F0) {
  const uint32_t a = ctx.r4.u32, b = ctx.r5.u32;
  __imp__sub_825BC8F0(ctx, base);
  if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: picker 1 (fixed scene {}, {}) -> {}", a, b, ctx.r3.u32);
}
// CUTSCENES OFF (EXTRA_UNIVERSE.md 43): on the day of a show set OFF on EDIT SHOWS, the booking script's scenes
// (picker 2, sub_825A4E90) and the free scenes (picker 3, sub_825BC348) take nothing - no slot is filled, so no story
// scene plays and no scene person (a run-in) joins the match. Each has one caller, the match set-up sub_825AAE08,
// which reads picker 2's 0 as "nothing taken"; picker 3's result is not read. The fixed scene (picker 1), the
// 9000 / 9100 scenes of every match and the title change stay the game's. Needs the option, not a week plan.
namespace svr2011 {
bool ExtraUniverseScenesOff(uint8_t* base) {
  // SPECIAL REFEREE (15 Dec): never - a scene's people join the match, and it holds 6. (An ally running in during the
  // match is another way in, sub_822422A0: the rule's people count stops those, ShapeRule in match_types.cpp.)
  if (SpecialRefereeMatch()) return true;
  // Nor in the types that no ally runs into (KING OF THE RING, I QUIT, DEFEAT THE CLOCK, PICK THE FALLS): a scene is the other way a third
  // person comes. 28 Dec: Kofi Kingston and Evan Bourne were loaded unseen in the ring for two such matches.
  if (NoAlliesMatch()) return true;
  if (!REXCVAR_GET(extra_universe)) return false;
  std::lock_guard lock(g_mutex);
  uint8_t* p = Block(base);
  if (!p) return false;
  const uint32_t day = Rd32(p + kDay);
  const int type = g_plan_ok ? PlanType(day) : StockType(day);
  const Entry* custom = g_plan_ok ? CustomAt(day) : nullptr;
  const char* stock = type == 1 ? "raw" : type == 2 ? "smackdown" : type == 4 ? "superstars" : type == 5 ? "ppv" : nullptr;
  if (!custom && !stock) return false;
  const std::string show_key = custom ? "show:" + custom->token : std::string(stock);
  // (the third brand's nights: off too - its card re-cast, the game's scenes would name the people it had booked)
  const bool off = MatchesOf(show_key).no_scenes != 0 || (g_third_recast_day == day)  /* (a brand's night re-cast today - ECW's or a custom brand's) */;
  static uint32_t told = ~0u;
  if (off && told != day) {
    told = day;
    REXLOG_INFO("[svr2011] extra universe: cutscenes off on day {} ({}) - no story scenes or run-ins", day, custom ? custom->show : std::string(stock));
  }
  return off;
}
}  // namespace svr2011
REX_EXTERN(__imp__sub_825A4E90);
REX_HOOK_RAW(sub_825A4E90) {
  if (svr2011::ExtraUniverseScenesOff(base)) {
    ctx.r3.u64 = 0;
    if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: picker 2 (the booking script's scenes) - cutscenes off, nothing taken");
    return;
  }
  if (svr2011::g_scene_roll == svr2011::SceneRoll::kNone) {  // (CUTSCENES: this match's roll missed)
    ctx.r3.u64 = 0;
    return;
  }
  svr2011::g_filled_keys.clear();
  __imp__sub_825A4E90(ctx, base);
  // (a script scene taken on a CUTSCENES hit: one of the recent ones too)
  if (svr2011::g_scene_roll == svr2011::SceneRoll::kScene)
    for (uint32_t key : svr2011::g_filled_keys) svr2011::NoteScene(key);
  if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: picker 2 (the booking script's scenes) -> {}", ctx.r3.u32);
}
// Test aid SVR2011_TEST_FORCE_SCENE=1 (test games only - an exe under runs\svrtest): picker 3 is asked again, up to 60
// times, until it fills a scene slot - it draws by chance (about one played set-up in four took a scene), so a run that
// needs a scene (who is cast with an away mod's partner; the Logs chat's planted entry) gets one. What it takes and who
// it casts stay the game's own pick.
namespace {
std::atomic<bool> g_scene_filled{false};
bool ForceScene() {
  static const bool on = [] {
    if (!std::getenv("SVR2011_TEST_FORCE_SCENE")) return false;
    std::string exe = rex::filesystem::GetExecutableFolder().string();
    for (char& c : exe) c = char(std::tolower(static_cast<unsigned char>(c)));
    return exe.find("runs\\svrtest") != std::string::npos || exe.find("runs/svrtest") != std::string::npos;
  }();
  return on;
}
// =second: until a scene brings somebody into the match at player 1's side (rows BC23, BA26 of BACKSTAGE_ACCESS.md). A scene without one is
// put back: the picker writes nothing but the slots, people and casts of G, +36 to +2836 [C asm]. A person there: 40 bytes from +2076, +4
// who, +16 the side, +28 he joins the match.
bool ForceSecond() {
  static const bool on = [] {
    const char* v = std::getenv("SVR2011_TEST_FORCE_SCENE");
    return v && !std::strcmp(v, "second");
  }();
  return on && ForceScene();
}
// =entry:<n>: until picker 3's draw fills a slot with entry n (any kind; g_filled_keys, kind << 16 | entry) - to give two runs the same in-match
// scene (Main, 29 Dec: entry 54, Kane standing in k2m38d). =entry:<kind>:<n>: of that kind (0-3) only; =kind:<kind>: any entry of it. At most
// 200 asks; the random numbers put back as one ask leaves them. Not got: the game's own first draw is kept.
struct WantedScene {
  int kind = -1, entry = -1;  // (-1 any)
  bool Any() const { return kind < 0 && entry < 0; }
  bool Is(uint32_t key) const { return (kind < 0 || int(key >> 16) == kind) && (entry < 0 || int(key & 0xFFFF) == entry); }
  std::string Text() const {
    return (kind < 0 ? std::string() : fmt::format("kind {}{}", kind, entry < 0 ? "" : " ")) + (entry < 0 ? std::string() : fmt::format("entry {}", entry));
  }
};
WantedScene ForceEntry() {
  static const WantedScene wanted = [] {
    WantedScene w;
    const char* v = std::getenv("SVR2011_TEST_FORCE_SCENE");
    if (v && !std::strncmp(v, "kind:", 5)) w.kind = std::atoi(v + 5);
    if (v && !std::strncmp(v, "entry:", 6)) {
      const char* second = std::strchr(v + 6, ':');
      if (second) w.kind = std::atoi(v + 6), w.entry = std::atoi(second + 1);
      else w.entry = std::atoi(v + 6);
    }
    return w;
  }();
  return ForceScene() ? wanted : WantedScene();
}
uint32_t SecondOf(uint8_t* g) {
  for (uint32_t k = 0; k < 4; ++k)
    if (uint8_t* p = g + 2076 + 40 * k; svr2011::Rd32(p + 4) != 512 && svr2011::Rd32(p + 28) && !svr2011::Rd32(p + 16)) return svr2011::Rd32(p + 4);
  return 512;
}
}  // namespace
REX_EXTERN(__imp__sub_825BC348);
REX_HOOK_RAW(sub_825BC348) {
  if (svr2011::ExtraUniverseScenesOff(base)) {
    ctx.r3.u64 = 0;
    if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: picker 3 (free scenes) - cutscenes off, nothing taken");
    return;
  }
  const PPCContext was = ctx;
  g_scene_filled = false;
  if (svr2011::g_scene_roll == svr2011::SceneRoll::kNone) {  // (CUTSCENES: this match's roll missed)
    ctx.r3.u64 = 0;
    return;
  }
  if (const uint32_t g = svr2011::SceneG(base); g && svr2011::g_scene_roll == svr2011::SceneRoll::kScene) {
    // (CUTSCENES: a hit - asked until a slot is filled; one of the last few is put back for another, kept if none comes)
    // (one call can fill a slot of each kind: a draw counts as new when any slot it filled isn't a recent one)
    using svr2011::g_filled_keys;
    const std::vector<uint8_t> before(base + g + 36, base + g + 2836);
    std::vector<uint8_t> fallback;
    std::vector<uint32_t> fallback_keys;
    int asked = 0, put_back = 0;
    bool fresh = false;
    svr2011::TwisterState after_one;  // (the random numbers as the game's one ask leaves them: put back at the end)
    while (!fresh && asked < svr2011::kSceneTries) {
      ctx = was;
      std::copy(before.begin(), before.end(), base + g + 36);
      g_scene_filled = false, g_filled_keys.clear();
      __imp__sub_825BC348(ctx, base);
      if (!asked) after_one.Keep(base);
      ++asked;
      if (!g_scene_filled || g_filled_keys.empty()) continue;
      fresh = std::any_of(g_filled_keys.begin(), g_filled_keys.end(), [](uint32_t k) { return !svr2011::RecentScene(k); });
      if (!fresh) {
        ++put_back;
        if (fallback.empty()) fallback.assign(base + g + 36, base + g + 2836), fallback_keys = g_filled_keys;
      }
    }
    if (!fresh && !fallback.empty()) {
      std::copy(fallback.begin(), fallback.end(), base + g + 36);
      g_filled_keys = fallback_keys, g_scene_filled = true;
    } else if (!fresh) {
      std::copy(before.begin(), before.end(), base + g + 36);  // (nothing in 60: as the game's own empty draw)
      g_filled_keys.clear(), g_scene_filled = false;
    }
    after_one.Put(base);
    std::string took;
    for (uint32_t k : g_filled_keys) {
      svr2011::NoteScene(k);
      took += fmt::format("{}kind {} entry {}", took.empty() ? "" : ", ", k >> 16, k & 0xFFFF);
    }
    REXLOG_INFO("[svr2011] universe scenes: CUTSCENES - picker 3 asked {} time(s): {}{}", asked,
                took.empty() ? std::string("none for these people") : took,
                put_back ? fmt::format(" ({} recent put back{})", put_back, fresh ? "" : ", the last kept") : std::string());
    ctx.r3.u64 = 0;  // (its result is not read: sub_825AAE08)
    return;
  }
  if (const uint32_t g = svr2011::SceneG(base); g && !ForceEntry().Any()) {
    using svr2011::g_filled_keys;
    const WantedScene want = ForceEntry();
    const std::vector<uint8_t> before(base + g + 36, base + g + 2836);
    std::vector<uint8_t> first;
    std::vector<uint32_t> first_keys;
    svr2011::TwisterState after_one;
    int asked = 0;
    bool got = false;
    while (!got && asked < 200) {
      ctx = was;
      std::copy(before.begin(), before.end(), base + g + 36);
      g_scene_filled = false, g_filled_keys.clear();
      __imp__sub_825BC348(ctx, base);
      if (!asked++) after_one.Keep(base), first.assign(base + g + 36, base + g + 2836), first_keys = g_filled_keys;
      got = std::any_of(g_filled_keys.begin(), g_filled_keys.end(), [&](uint32_t k) { return want.Is(k); });
    }
    if (!got) std::copy(first.begin(), first.end(), base + g + 36), g_filled_keys = first_keys, g_scene_filled = !first_keys.empty();
    after_one.Put(base);
    std::string took;
    for (uint32_t k : g_filled_keys) took += fmt::format("{}kind {} entry {}", took.empty() ? "" : ", ", k >> 16, k & 0xFFFF);
    REXLOG_INFO("[svr2011] universe scenes: test - picker 3 asked {} time(s) for {}: {} ({})", asked, want.Text(), got ? "got it" : "NOT GOT in 200, the first draw kept",
                took.empty() ? std::string("nothing taken") : took);
    ctx.r3.u64 = 0;  // (its result is not read: sub_825AAE08)
    return;
  }
  if (const uint32_t g = svr2011::SceneG(base); g && ForceSecond()) {
    const std::vector<uint8_t> before(base + g + 36, base + g + 2836);
    uint32_t who = 512;
    int asked = 0;
    while (who == 512 && asked < 60) {
      ctx = was;
      std::copy(before.begin(), before.end(), base + g + 36);
      __imp__sub_825BC348(ctx, base);
      ++asked, who = SecondOf(base + g);
    }
    REXLOG_INFO("[svr2011] universe scenes: test - picker 3 asked {} time(s) for a second at player 1's side: {}", asked, who == 512 ? "none in 60" : fmt::format("superstar {}", who));
    return;
  }
  __imp__sub_825BC348(ctx, base);
  int tries = 1;
  while (ForceScene() && !g_scene_filled && tries < 60) {
    ctx = was;
    __imp__sub_825BC348(ctx, base);
    ++tries;
  }
  if (ForceScene()) REXLOG_INFO("[svr2011] universe scenes: test - picker 3 asked {} time(s), {}", tries, g_scene_filled ? "a scene taken" : "none in 60");
  if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: picker 3 (free scenes) ran");
}
REX_EXTERN(__imp__sub_825A51D0);
REX_HOOK_RAW(sub_825A51D0) {
  g_scene_filled = true;
  svr2011::g_filled_keys.push_back((ctx.r4.u32 & 0xFFFF) << 16 | (ctx.r5.u32 & 0xFFFF));
  if (svr2011::ScenesLog())
    REXLOG_INFO("[svr2011] universe scenes: slot {} filled - entry {} (from {:08X})", ctx.r4.u32, static_cast<int32_t>(ctx.r5.u32), uint32_t(ctx.lr));
  __imp__sub_825A51D0(ctx, base);
}
REX_EXTERN(__imp__sub_825CC230);
REX_HOOK_RAW(sub_825CC230) {
  if (svr2011::ScenesLog())
    REXLOG_INFO("[svr2011] universe scenes: scene object - UNVS number {}, group {} (from {:08X})", ctx.r6.u32, ctx.r5.u32, uint32_t(ctx.lr));
  __imp__sub_825CC230(ctx, base);
}
REX_EXTERN(__imp__sub_825BF4E0);
REX_HOOK_RAW(sub_825BF4E0) {
  if (svr2011::ScenesLog()) REXLOG_INFO("[svr2011] universe scenes: the 9000 / 9100 scenes (from {:08X})", uint32_t(ctx.lr));
  __imp__sub_825BF4E0(ctx, base);
}


// ---- more than 8 matches, stage 1 (EXTRA_UNIVERSE.md 32.3): the counts and row i's card take our table. Inert while
// it is empty: one atomic load, then the game's own answer.
REX_EXTERN(__imp__sub_825ABBC8);
REX_HOOK_RAW(sub_825ABBC8) {  // (a show record's count: regular + the save's added in use)
  const uint32_t record = ctx.r3.u32;
  __imp__sub_825ABBC8(ctx, base);
  if (!svr2011::g_extra_any.load(std::memory_order_relaxed)) return;
  const int k = svr2011::ExtraShowOfRecord(base, record);
  if (k >= 0) ctx.r3.u64 += svr2011::ExtraUsed(base, svr2011::ExtraCardsOf(base, uint32_t(k)));
}


// ---- more than 8 matches, stage 2 (EXTRA_UNIVERSE.md 32.2): the list keepers made native, walking the rows as the
// game's list builder sub_825ABCB0 does, then our table's cards. Each keeper below gives the game's own answer while
// no show has cards of ours; with SVR2011_TEST_KEEPERS set, the native one runs beside it and any difference is
// logged (the 8-row comparison) - nothing is changed by the test aid.
namespace svr2011 {
namespace {
// (show type 1 RAW, 2 SmackDown, 4 Superstars, 5 the pay-per-view: the regular cards of a week and their count)
bool RegularCards(int type, uint32_t week, uint32_t* at, uint32_t* count) {
  switch (type) {
    case 1: *at = 16350 + week * 352, *count = 4; return true;
    case 2: *at = 14942 + week * 352, *count = 4; return true;
    case 4: *at = 17758 + week * 264, *count = 3; return true;
    case 5: *at = 18814, *count = 6; return true;
    default: return false;
  }
}
// The rows of a show's week, as sub_825ABCB0 makes them (the regular cards; each of the save's added cards in use put
// in after the row its +6 names, while that is below the rows so far and the list below 8), then - the current week -
// our table's cards in use. Guest addresses of the cards.
// (the game's own rows - the regular cards and the save's added ones, at most 8 - before ours)
std::vector<uint32_t> GameRows(uint8_t* base, int type, uint32_t week) {
  std::vector<uint32_t> rows;
  uint8_t* p = Block(base);
  uint32_t at = 0, count = 0;
  if (!p || !RegularCards(type, week, &at, &count)) return rows;
  const uint32_t P = uint32_t(p - base), day = Rd32(p + kDay);
  for (uint32_t i = 0; i < count && rows.size() < 8; ++i) rows.push_back(P + at + i * kCard);
  if (week != Week(day)) return rows;  // (the save's added cards are the current week's: sub_825ABAD0)
  const int k = ExtraShowOfType(type);
  if (k < 0) return rows;
  const uint32_t added = P + kAddedAt[k];
  for (uint32_t a = 0; a < 4; ++a) {
    const uint8_t* c = base + added + a * kCard;
    if (!c[3]) continue;
    const int pos = int(static_cast<int8_t>(c[6]));
    if (pos >= int(rows.size()) || pos + 1 >= 8) continue;  // (the game's: such a card is counted but not listed)
    rows.insert(rows.begin() + (pos + 1), added + a * kCard);
    if (rows.size() > 8) rows.resize(8);
  }
  return rows;
}
std::vector<uint32_t> ShowRows(uint8_t* base, int type, uint32_t week) {
  std::vector<uint32_t> rows = GameRows(base, type, week);
  uint8_t* p = Block(base);
  if (rows.empty() || !p || week != Week(Rd32(p + kDay))) return rows;
  const int k = ExtraShowOfType(type);
  if (k < 0) return rows;
  const uint32_t mine = ExtraCardsOf(base, uint32_t(k));
  std::vector<uint32_t> ours, placed;
  for (uint32_t n = 0, c; (c = ExtraNth(base, mine, n)) != 0; ++n) (base[c + 1] != 255 ? placed : ours).push_back(c);
  if (!ours.empty() && !rows.empty()) rows.insert(rows.end() - 1, ours.begin(), ours.end());  // (the main event last)
  // (a game card moved into our table - MoveUnlisted, report aa1d60: the Money in the Bank cash-in after a title
  // match - goes right after the row its +6 names, counted over the whole night: sub_825B5700 builds it as match +6 + 1.
  // Ours are written with title 255; the game's cash-in card carries its title.)
  for (const uint32_t c : placed) {
    const int pos = int(static_cast<int8_t>(base[c + 6]));
    rows.insert(rows.begin() + (pos < 0 ? int(rows.size()) : std::min<int>(pos + 1, int(rows.size()))), c);
  }
  return rows;
}
// (today's show: the block's day as the game reads it - sub_825B7788 / sub_825B7828)
std::vector<uint32_t> TodayRows(uint8_t* base) {
  uint8_t* p = Block(base);
  if (!p) return {};
  const uint32_t day = Rd32(p + kDay);
  return ShowRows(base, StockType(day), Week(day));
}
// (today's show has cards of ours: the native keepers answer)
bool TodayHasMine(uint8_t* base) {
  if (!g_extra_any.load(std::memory_order_relaxed)) return false;
  uint8_t* p = Block(base);
  const int k = p ? ExtraShowOfType(StockType(Rd32(p + kDay))) : -1;
  return k >= 0 && ExtraCardsOf(base, uint32_t(k)) != 0;
}
// Report aa1d60 (Money in the Bank cash-in, Universe): after a title match the game's cash-in (sub_825B5700, when
// its prompt is taken) puts a card in one of the save's four added slots after the match's row (sub_825AD240, +6 =
// the row) and builds it as match row + 1 at once. The game's list holds 8 rows while its count takes every added card
// in use, so on a night our added matches filled - the pay-per-view's 6 + 2, RAW's 4 + 4 - the new card (or the main
// event it pushes out) is counted but not listed: building it read a null card (sub_825ADED8 + 0x54), and inside the
// cash-in match sub_825ACE50 read row 8's +3 (guest 0x3). Here such a card goes into our table instead - the native
// lists that already take more than 8 rows - placed after the row its +6 names (ShowRows). The save's slot is freed.
// (card: a card to add - copied; 0: the save's added cards in use that the game's list leaves out, if any)
bool OursAdd(uint8_t* base, int k, uint32_t day, const uint8_t* card) {
  uint8_t* host = ExtraCardsHost();
  if (!host || k < 0 || uint32_t(k) >= kExtraShows) return false;
  uint8_t* table = host + uint32_t(k) * kExtraCards * kCard;
  if (g_extra_week[size_t(k)] != int32_t(day / 7)) {  // (another week's cards: this week's start empty)
    std::memset(table, 0, kExtraCards * kCard);
    g_extra_week[size_t(k)] = int32_t(day / 7);
  }
  for (uint32_t i = 0; i < kExtraCards; ++i)
    if (!table[i * kCard + 3]) {
      std::memcpy(table + i * kCard, card, kCard);
      g_extra_any = true;
      return true;
    }
  return false;
}
int MoveUnlisted(uint8_t* base, const uint8_t* card) {
  uint8_t* p = Block(base);
  if (!p) return 0;
  const uint32_t P = uint32_t(p - base), day = Rd32(p + kDay);
  const int type = StockType(day), k = ExtraShowOfType(type);
  uint32_t at = 0, regular = 0;
  if (k < 0 || !RegularCards(type, Week(day), &at, &regular)) return 0;
  if (card) {
    if (!OursAdd(base, k, day, card)) return 0;
    REXLOG_WARN("[svr2011] extra universe: day {} - the game's added card (title {}, after row {}) had no slot left: put in our table",
                day, int(card[1]), int(static_cast<int8_t>(card[6])));
    return 1;
  }
  const uint32_t added = P + kAddedAt[k];
  int moved = 0;
  for (int round = 0; round < 4; ++round) {
    const std::vector<uint32_t> rows = GameRows(base, type, Week(day));
    uint32_t in_use = 0;
    for (uint32_t a = 0; a < 4; ++a) in_use += base[added + a * kCard + 3] != 0;
    if (regular + in_use <= rows.size()) break;  // (every card counted is listed)
    // (the card to move: one the list leaves out; else - the list full, a regular row pushed out - the game's own card
    // with a title (the cash-in), else the last slot in use)
    int pick = -1;
    for (uint32_t a = 0; a < 4 && pick < 0; ++a)
      if (base[added + a * kCard + 3] && std::find(rows.begin(), rows.end(), added + a * kCard) == rows.end()) pick = int(a);
    for (int a = 3; a >= 0 && pick < 0; --a)
      if (base[added + a * kCard + 3] && base[added + a * kCard + 1] != 255) pick = a;
    for (int a = 3; a >= 0 && pick < 0; --a)
      if (base[added + a * kCard + 3]) pick = a;
    if (pick < 0) break;
    uint8_t* c = base + added + uint32_t(pick) * kCard;
    if (!OursAdd(base, k, day, c)) break;
    REXLOG_WARN("[svr2011] extra universe: day {} - the save's added card {} (title {}, after row {}) was counted but not in the game's 8 rows: "
                "moved to our table", day, pick, int(c[1]), int(static_cast<int8_t>(c[6])));
    c[3] = 0;  // (the slot free: not in use)
    ++moved;
  }
  return moved;
}
bool KeepersCompare() {
  static const bool on = std::getenv("SVR2011_TEST_KEEPERS") != nullptr;
  return on;
}
void KeeperLog(int keeper, uint64_t game, uint64_t native, uint32_t arg) {
  static std::atomic<int> told{0}, diff{0};
  if (game != native) {
    if (diff++ < 60) REXLOG_WARN("[svr2011] extra universe: test - keeper {} DIFFERS (arg {}): game {} native {}", keeper, arg, game, native);
  } else if (told++ < 60) {
    REXLOG_INFO("[svr2011] extra universe: test - keeper {} same (arg {}): {}", keeper, arg, game);
  }
}
// keeper 1, sub_825AC9C0: how many of today's cards are booked or played (+3 not 0)
uint32_t NativeBooked(uint8_t* base) {
  uint32_t n = 0;
  for (const uint32_t c : TodayRows(base)) n += base[c + 3] != 0;
  return n;
}
// keeper 4, sub_825ACD18: the night is over - some card booked, none still booked and not played (+3 = 1)
uint32_t NativeNightOver(uint8_t* base) {
  const std::vector<uint32_t> rows = TodayRows(base);
  bool any = false;
  for (const uint32_t c : rows) any |= base[c + 3] != 0;
  if (!any) return 0;
  for (const uint32_t c : rows)
    if (base[c + 3] == 1) return 0;
  return 1;
}
// keeper 5, sub_825ACE50: row i's place among the booked cards; 0 when row i is not booked (or none)
uint32_t NativePlace(uint8_t* base, uint32_t i) {
  const std::vector<uint32_t> rows = TodayRows(base);
  if (i >= rows.size() || !base[rows[i] + 3]) return 0;
  uint32_t place = 0;
  for (uint32_t r = 0; r < i; ++r) place += base[rows[r] + 3] != 0;
  return place;
}
}  // namespace
}  // namespace svr2011

// The game's added card (sub_825AD240(this, card): into a free slot of the save's four, 0 when none is free) - report
// aa1d60: with no slot free the card goes to our table; with one, a card the game's 8 rows then leave out is moved.
REX_EXTERN(__imp__sub_825AD240);
REX_HOOK_RAW(sub_825AD240) {
  const uint32_t card = ctx.r4.u32;
  __imp__sub_825AD240(ctx, base);
  if (ctx.r3.u32 == 0 && card) {
    if (svr2011::MoveUnlisted(base, base + card)) ctx.r3.u64 = 1;
    return;
  }
  svr2011::MoveUnlisted(base, nullptr);
}

REX_EXTERN(__imp__sub_825AC9C0);
REX_HOOK_RAW(sub_825AC9C0) {
  using namespace svr2011;
  if (TodayHasMine(base)) {
    ctx.r3.u64 = NativeBooked(base);
    return;
  }
  __imp__sub_825AC9C0(ctx, base);
  if (KeepersCompare()) KeeperLog(1, ctx.r3.u32, NativeBooked(base), 0);
}
REX_EXTERN(__imp__sub_825ACD18);
REX_HOOK_RAW(sub_825ACD18) {
  using namespace svr2011;
  if (TodayHasMine(base)) {
    ctx.r3.u64 = NativeNightOver(base);
    return;
  }
  __imp__sub_825ACD18(ctx, base);
  if (KeepersCompare()) KeeperLog(4, ctx.r3.u32, NativeNightOver(base), 0);
}
REX_EXTERN(__imp__sub_825ACE50);
REX_HOOK_RAW(sub_825ACE50) {
  using namespace svr2011;
  uint32_t i = ctx.r4.u32;
  if (TodayHasMine(base)) {
    // (inside the MATCHES page, row i of the window: the label "MATCH #<place + 1>" takes the true number)
    if (t_page_scope > 0 && i < 8) i += uint32_t(PageWindow(TodayRows(base).size())) * 8;
    ctx.r3.u64 = NativePlace(base, i);
    return;
  }
  __imp__sub_825ACE50(ctx, base);
  if (KeepersCompare()) KeeperLog(5, ctx.r3.u32, NativePlace(base, i), i);
}


// keeper 3, sub_825AC288(this, set, type, week, match): which script branch a match takes - a 4 x 8 table (weeks x
// matches) on its stack, filled from the month's earlier weeks. Those weeks have no added cards and none of ours
// (sub_825ABAD0 gives the current week's only), so its walk never meets a ninth row; only a match index of 8 and
// more - a card of ours - reads past the table. Ours are never script matches: the default branch, 1.
REX_EXTERN(__imp__sub_825AC288);
REX_HOOK_RAW(sub_825AC288) {
  if (ctx.r7.u32 >= 8) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_825AC288(ctx, base);
}


// keeper 6, sub_825AE198(this, out, person): a person's record this month, for a superstar's page - every week up to
// the current one, RAW, SmackDown and Superstars: each played card (+3 = 2) the person is on - matches, wins
// (sub_825C0EB0 = 1), the second count (sub_82790D38 = 1) and the last finishing place. The game's skips rows past 8;
// the native one walks the same rows, then ours (Main: extra matches count in the record). out: id, matches, wins,
// the second count, the place - five words.
REX_EXTERN(__imp__sub_825AE198);
REX_EXTERN(__imp__sub_825B75A8);
REX_EXTERN(__imp__sub_825B6798);
REX_EXTERN(__imp__sub_825C0EB0);
REX_EXTERN(__imp__sub_82790D38);
namespace svr2011 {
namespace {
uint32_t g_keeper_room = 0;  // (guest: a person slot read by sub_825B6798, 32 bytes)
bool NativeRecord(PPCContext& ctx, uint8_t* base, uint32_t person, std::array<uint32_t, 5>* out) {
  *out = {512, 0, 0, 0, 0};
  if (!Call(ctx, base, __imp__sub_825B75A8, {person, 0})) return false;
  if (!g_keeper_room && g_memory) g_keeper_room = g_memory->SystemHeapAlloc(32);
  uint8_t* p = Block(base);
  if (!g_keeper_room || !p) return false;
  const uint32_t day = Rd32(p + kDay);
  uint32_t matches = 0, wins = 0, second = 0, place = 0;
  for (uint32_t week = 0; week <= Week(day); ++week)
    for (const int type : {1, 2, 4})
      for (const uint32_t c : ShowRows(base, type, week)) {
        if (base[c + 3] != 2) continue;
        for (uint32_t slot = 0; slot < base[c + 2]; ++slot) {
          if (!Call(ctx, base, __imp__sub_825B6798, {c, g_keeper_room, slot})) continue;
          if (uint32_t(base[g_keeper_room] << 8 | base[g_keeper_room + 1]) != person) continue;
          ++matches;
          place = uint32_t(int32_t(static_cast<int8_t>(base[g_keeper_room + 5])));
          if (Call(ctx, base, __imp__sub_825C0EB0, {uint64_t(int64_t(int32_t(place)))}) == 1) ++wins;
          if (Call(ctx, base, __imp__sub_82790D38, {uint64_t(int64_t(int32_t(place)))}) == 1) ++second;
        }
      }
  *out = {person, matches, wins, second, place};
  return true;
}
}  // namespace
}  // namespace svr2011
REX_HOOK_RAW(sub_825AE198) {
  using namespace svr2011;
  const uint32_t out = ctx.r4.u32, person = ctx.r5.u32;
  if (TodayHasMine(base)) {
    std::array<uint32_t, 5> r{};
    const bool ok = NativeRecord(ctx, base, person, &r);
    for (uint32_t i = 0; i < 5; ++i) Wr32(base + out + 4 * i, r[i]);
    ctx.r3.u64 = ok ? 1 : 0;
    return;
  }
  __imp__sub_825AE198(ctx, base);
  if (KeepersCompare()) {
    const uint32_t game_ok = ctx.r3.u32;
    std::array<uint32_t, 5> game{}, mine{};
    for (uint32_t i = 0; i < 5; ++i) game[i] = Rd32(base + out + 4 * i);
    const PPCContext was = ctx;
    const bool ok = NativeRecord(ctx, base, person, &mine);
    ctx = was;
    const uint64_t g = uint64_t(game_ok) << 60 | uint64_t(game[1]) << 40 | uint64_t(game[2]) << 24 | uint64_t(game[3]) << 8 | (game[4] & 0xFF);
    const uint64_t n = uint64_t(ok) << 60 | uint64_t(mine[1]) << 40 | uint64_t(mine[2]) << 24 | uint64_t(mine[3]) << 8 | (mine[4] & 0xFF);
    KeeperLog(6, game_ok ? g : 0, game_ok ? n : (ok ? n : 0), person);
  }
}


// keeper 2, sub_825ABF10(record, i): takes added card i off the show (the booking poll). The game's takes only the
// save's four (and nothing past row 8); a row of ours is taken as the game takes its own - test bit 3
// (sub_825B6B08), then emptied (sub_825B66C0(card, 119): +3 back to 0). Our table is packed, so no "after" to move.
REX_EXTERN(__imp__sub_825ABF10);
REX_EXTERN(__imp__sub_825B6B08);
REX_EXTERN(__imp__sub_825B66C0);
namespace svr2011 {
namespace {
// Row i of show k's list this week as sub_825ABE98's hook answers it (ShowRows): the card, and - a game row - its
// index in the game's own list (GameRows), else -1 (a card of our table). Review B1 (report aa1d60): a card placed
// mid-list (the cash-in, at +6 + 1) shifts the rows after it, so row i is not "the game's rows, then ours".
uint32_t TakeOffTarget(uint8_t* base, int k, uint32_t i, int* game_index) {
  static const int kTypeOf[4] = {1, 2, 5, 4};
  *game_index = -1;
  uint8_t* p = Block(base);
  if (!p || k < 0 || k >= int(kExtraShows)) return 0;
  const uint32_t day = Rd32(p + kDay);
  const std::vector<uint32_t> rows = ShowRows(base, kTypeOf[k], Week(day));
  if (i >= rows.size()) return 0;
  const uint32_t card = rows[i], mine = ExtraCardsOf(base, uint32_t(k));
  if (mine && card >= mine && card < mine + kExtraCards * kCard) return card;
  const std::vector<uint32_t> game = GameRows(base, kTypeOf[k], Week(day));
  const auto at = std::find(game.begin(), game.end(), card);
  if (at != game.end()) *game_index = int(at - game.begin());
  return card;
}
}  // namespace
// Test aid SVR2011_TEST_TAKEOFF_MAP=1: each time today's list changes while it has cards of our table, every row's
// take-off target is logged beside the row lookup's card (a dry run: nothing is taken off).
void TakeOffMapLog(uint8_t* base) {
  static const bool on = std::getenv("SVR2011_TEST_TAKEOFF_MAP") != nullptr;
  if (!on || !TodayHasMine(base)) return;
  uint8_t* p = Block(base);
  const int k = p ? ExtraShowOfType(StockType(Rd32(p + kDay))) : -1;
  const std::vector<uint32_t> rows = TodayRows(base);
  static std::vector<uint32_t> last;
  if (rows == last) return;
  last = rows;
  for (uint32_t i = 0; i < rows.size(); ++i) {
    int gi = -1;
    const uint32_t t = TakeOffTarget(base, k, i, &gi);
    REXLOG_INFO("[svr2011] extra universe: test - take-off map row {}: row card {:08X} (title {}, after {}) -> {} {:08X}{}", i,
                rows[i], int(base[rows[i] + 1]), int(static_cast<int8_t>(base[rows[i] + 6])),
                gi >= 0 ? "the game's row" : "our table's card", t, gi >= 0 ? fmt::format(" (game index {})", gi) : std::string(),
                t == rows[i] ? "" : " MISMATCH");
  }
}
}  // namespace svr2011
REX_HOOK_RAW(sub_825ABF10) {
  using namespace svr2011;
  const uint32_t record = ctx.r3.u32, i = ctx.r4.u32;
  const int k = g_extra_any.load(std::memory_order_relaxed) ? ExtraShowOfRecord(base, record) : -1;
  const uint32_t cards = k >= 0 ? ExtraCardsOf(base, uint32_t(k)) : 0;
  if (!cards) {
    __imp__sub_825ABF10(ctx, base);
    return;
  }
  // (row i as the row lookup lists it: a game row goes to the game's take-off at its own index, a card of ours is
  // taken off here - review B1)
  int game_index = -1;
  const uint32_t card = TakeOffTarget(base, k, i, &game_index);
  if (card && game_index >= 0) {
    ctx.r4.u64 = uint64_t(game_index);
    __imp__sub_825ABF10(ctx, base);
    return;
  }
  // (a row card in neither list - not a game row, not in our table: not expected. Nothing taken off, one log line -
  // the Universe chat's review of 56dc4cb8.)
  if (card && (card < cards || card >= cards + kExtraCards * kCard)) {
    static std::atomic<bool> told{false};
    if (!told.exchange(true))
      REXLOG_WARN("[svr2011] extra universe: take-off of row {} (show {}): card {:08X} is in neither the game's list nor our table - "
                  "nothing taken off", i, k, card);
    ctx.r3.u64 = 0;
    return;
  }
  if (!card || !Call(ctx, base, __imp__sub_825B6B08, {card, 3})) {
    ctx.r3.u64 = 0;
    return;
  }
  Call(ctx, base, __imp__sub_825B66C0, {card, 119});
  REXLOG_INFO("[svr2011] extra universe: a card of ours taken off (show {}, row {})", k, i);
  ctx.r3.u64 = 1;
}


// keeper 7, sub_825AEF60(this): created superstars taken out of Universe (from 825B3980). Each person on today's
// cards whose id is below 50 and flagged in the bit set at P + 23700 (sub_825B8570(set, 2, id)) gets slot byte +7 = 1
// (sub_825B6798 / sub_825B6968); then each flagged id goes (sub_825AEB80(this, id)), the references at P + 20754
// (with the byte at 20756) and P + 20750 that name it become 512, and both bit sets (23700, 23704) are cleared. The
// game's reads near 0 past row 8. Native - the same, over the rows then ours - only when today has cards of ours: it
// writes as it goes, so it is not run beside the game's (no comparison); on any other show the game's runs alone.
REX_EXTERN(__imp__sub_825AEF60);
REX_EXTERN(__imp__sub_825B8570);
REX_EXTERN(__imp__sub_825B6968);
REX_EXTERN(__imp__sub_825AEB80);
REX_HOOK_RAW(sub_825AEF60) {
  using namespace svr2011;
  if (!TodayHasMine(base)) {
    __imp__sub_825AEF60(ctx, base);
    return;
  }
  const uint32_t self = ctx.r3.u32;
  uint8_t* p = Block(base);
  if (!g_keeper_room && g_memory) g_keeper_room = g_memory->SystemHeapAlloc(32);
  if (!p || !g_keeper_room) return;
  const uint32_t P = uint32_t(p - base), set = P + 23700;
  for (const uint32_t c : TodayRows(base))
    for (uint32_t slot = 0; slot < base[c + 2]; ++slot) {
      Call(ctx, base, __imp__sub_825B6798, {c, g_keeper_room, slot});
      const uint32_t id = uint32_t(base[g_keeper_room] << 8 | base[g_keeper_room + 1]);
      if (id >= 50 || Call(ctx, base, __imp__sub_825B8570, {set, 2, id}) != 1) continue;
      base[g_keeper_room + 7] = 1;
      Call(ctx, base, __imp__sub_825B6968, {c, slot, g_keeper_room});
    }
  for (uint32_t id = 0; id < 50; ++id) {
    if (Call(ctx, base, __imp__sub_825B8570, {set, 2, id}) != 1) continue;
    Call(ctx, base, __imp__sub_825AEB80, {self, id});
    if (uint32_t(p[20754] << 8 | p[20755]) == id) p[20754] = 0x02, p[20755] = 0x00, p[20756] = 0;
    if (uint32_t(p[20750] << 8 | p[20751]) == id) p[20750] = 0x02, p[20751] = 0x00;
  }
  Wr32(p + 23700, 0), Wr32(p + 23704, 0);
}


// ---- more than 8 matches: the hub's MATCHES page in pages of 8 (EXTRA_UNIVERSE.md 32.8; the user's choice A). The
// page holds 8 card copies and an 8-row list. While one of the page's own functions runs (a scope counter, the UI
// thread), today's count and rows answer the page's window: at most 8, row i = row 8 x window + i. Nothing outside
// the page sees the window. A simulation asked from inside (sub_825B5600) gets the true match number and runs with
// the scope lowered. PLAY needs nothing: the game plays the first unplayed match over the whole night. LT / RT on
// the list move the window; the page is refilled by the game's own list builder and filler.
namespace svr2011 {
namespace {
std::atomic<int> g_page_window{0};
std::atomic<int> g_page_step{0};       // (LT / RT pressed: -1 / +1, taken by the page's next function)
std::atomic<uint32_t> g_page_obj{0};   // (the MATCHES page, its last filler call's r3)
std::atomic<int> g_page_pages{1};      // (for the hint: pages of today's show)
// (today's rows when today's show has cards of ours, else none - the window then does nothing)
std::vector<uint32_t> PagedRows(uint8_t* base) { return TodayHasMine(base) ? TodayRows(base) : std::vector<uint32_t>(); }
int PageWindow(size_t rows) {
  const int pages = rows > 8 ? int((rows + 7) / 8) : 1;
  g_page_pages = pages;
  int w = g_page_window.load();
  if (w >= pages) w = 0, g_page_window = 0;
  return w;
}
struct PageScope {
  PageScope() { ++t_page_scope; }
  ~PageScope() { --t_page_scope; }
};
}  // namespace
// (the button bar's hint: "" while today has 8 or fewer)
std::string ExtraUniversePageHint(uint8_t* base) {
  const size_t rows = PagedRows(base).size();
  if (rows <= 8) return {};
  const int w = PageWindow(rows), pages = g_page_pages.load();
  return fmt::format("LT/RT: {}-{} (PAGE {}/{})", w * 8 + 1, std::min<size_t>(rows, size_t(w) * 8 + 8), w + 1, pages);
}
void ExtraUniversePageStep(int step) { g_page_step = step; }
}  // namespace svr2011

REX_EXTERN(__imp__sub_825ABE98);
REX_HOOK_RAW(sub_825ABE98) {  // (row i's card)
  using namespace svr2011;
  const uint32_t record = ctx.r3.u32, i = ctx.r4.u32;
  const int k = g_extra_any.load(std::memory_order_relaxed) ? ExtraShowOfRecord(base, record) : -1;
  if (k < 0 || !ExtraCardsOf(base, uint32_t(k))) {
    __imp__sub_825ABE98(ctx, base);
    if (ctx.r3.u32) SpecialRefereeCard(base + ctx.r3.u32);  // (match_types.h)
    return;
  }
  // (a show with cards of ours: every row as ShowRows lists them - the game's, ours before its main event; inside
  // the MATCHES page's scope, today's rows of the page's window)
  uint8_t* p = Block(base);
  const uint32_t day = p ? Rd32(p + kDay) : 0;
  static const int kTypeOf[4] = {1, 2, 5, 4};
  const std::vector<uint32_t> rows = ShowRows(base, kTypeOf[k], Week(day));
  uint32_t at = i;
  if (t_page_scope > 0 && ExtraShowOfType(StockType(day)) == k) at = i < 8 ? uint32_t(PageWindow(rows.size())) * 8 + i : ~0u;
  ctx.r3.u64 = at < rows.size() ? rows[at] : 0;
  if (ctx.r3.u32) SpecialRefereeCard(base + ctx.r3.u32);
}

// The MATCHES page's refill after LT / RT: the game's own filler (the 8 card copies, sub_824967A8), list builder
// (sub_82497B38) and first-unplayed cursor (sub_82497CD0), on the page last filled - inside the scope, so they take
// the new window.
REX_EXTERN(__imp__sub_824967A8);
REX_EXTERN(__imp__sub_82497B38);
REX_EXTERN(__imp__sub_82497CD0);
namespace svr2011 {
namespace {
void PageStepTaken(PPCContext& ctx, uint8_t* base) {
  const int step = g_page_step.exchange(0);
  const uint32_t page = g_page_obj.load();
  if (!step || !page) return;
  const size_t rows = PagedRows(base).size();
  if (rows <= 8) return;
  const int pages = int((rows + 7) / 8);
  g_page_window = (PageWindow(rows) + step + pages) % pages;
  PageScope scope;
  Call(ctx, base, __imp__sub_824967A8, {page});
  Call(ctx, base, __imp__sub_82497B38, {page});
  Call(ctx, base, __imp__sub_82497CD0, {page});
  REXLOG_INFO("[svr2011] extra universe: MATCHES page {} of {} (matches {}-{})", g_page_window.load() + 1, pages, g_page_window.load() * 8 + 1,
              std::min<size_t>(rows, size_t(g_page_window.load()) * 8 + 8));
}
}  // namespace
}  // namespace svr2011

// The page's own functions, each run inside the scope (the filler and the list builder also tell which page it is).
#define SVR_PAGE_SCOPED(name, keep)                \
  REX_EXTERN(__imp__##name);                       \
  REX_HOOK_RAW(name) {                             \
    using namespace svr2011;                       \
    if (keep) g_page_obj = ctx.r3.u32;             \
    else if (!t_page_scope) PageStepTaken(ctx, base); \
    PageScope scope;                               \
    __imp__##name(ctx, base);                      \
  }
SVR_PAGE_SCOPED(sub_82494F00, false)
SVR_PAGE_SCOPED(sub_824965B8, false)
SVR_PAGE_SCOPED(sub_824966D0, false)
REX_HOOK_RAW(sub_824967A8) {
  using namespace svr2011;
  g_page_obj = ctx.r3.u32;
  PageScope scope;
  __imp__sub_824967A8(ctx, base);
}
SVR_PAGE_SCOPED(sub_82497200, false)
REX_HOOK_RAW(sub_82497B38) {
  using namespace svr2011;
  g_page_obj = ctx.r3.u32;
  PageScope scope;
  __imp__sub_82497B38(ctx, base);
}
SVR_PAGE_SCOPED(sub_82497E10, false)
SVR_PAGE_SCOPED(sub_8249DE20, false)
SVR_PAGE_SCOPED(sub_824A00A0, false)
SVR_PAGE_SCOPED(sub_824A1430, false)
#undef SVR_PAGE_SCOPED

// A simulation asked from the page (sub_825B5600(this, match, mode)): the page's row becomes the true match number,
// and the simulation - the result writer, the after-match pass - runs with the scope lowered: the whole night.
REX_EXTERN(__imp__sub_825B5600);
REX_HOOK_RAW(sub_825B5600) {
  using namespace svr2011;
  if (t_page_scope <= 0) {
    __imp__sub_825B5600(ctx, base);
    return;
  }
  const size_t rows = PagedRows(base).size();
  if (rows > 8) {
    const uint32_t row = ctx.r4.u32;
    ctx.r4.u64 = uint64_t(PageWindow(rows)) * 8 + row;
    REXLOG_INFO("[svr2011] extra universe: MATCHES page {} - simulate row {} = match {}", PageWindow(rows) + 1, row + 1, ctx.r4.u32 + 1);
  }
  const int was = t_page_scope;
  t_page_scope = 0;
  __imp__sub_825B5600(ctx, base);
  t_page_scope = was;
}

namespace svr2011 {
bool InUniverse(void* guest_context, uint8_t* base, int id) {
  if (!guest_context || id < 0 || id >= 512) return false;
  // (the game's own check, as its booking asks it: sub_825B75A8(id, 1) - mode 1 adds sub_828C1288(id), which for a
  // created superstar asks the created-superstar store whether the slot is in use. Mode 0 skipped that and passed
  // the empty slots - seen: ids 0-3 on a card, DEFAULT vs DEFAULT.)
  return Call(*static_cast<PPCContext*>(guest_context), base, __imp__sub_825B75A8, {uint64_t(id), 1}) != 0;
}
// LT / RT on the MATCHES list, applied in the hub's own tick (each frame) so the page changes at the press.
void ExtraUniversePageTick(void* guest_context, uint8_t* base) {
  if (!guest_context || !g_page_step.load() || t_page_scope) return;
  PageStepTaken(*static_cast<PPCContext*>(guest_context), base);
}
}  // namespace svr2011

// PLAY from a page (EXTRA_UNIVERSE.md 32.9): A on the MATCHES list plays the CURSOR's match - the set-up runs in its
// cursor mode (G+28 = 0) with G+24 the page's row (seen: page 2's row 2 set up match index 1). So the window shown
// when A was pressed is kept, and the set-up (sub_825AB040, once per match load) adds 8 x window to G+24 before the
// game reads it. G+28 = 1 (the game's own "first unplayed") is left alone.
namespace svr2011 {
namespace {
std::atomic<int> g_play_window{-1};
std::chrono::steady_clock::time_point g_play_at{};
// (the page of the A just pressed: for 10 s - an A on a row that starts nothing must not reach a later match)
int PlayWindow() {
  const int w = g_play_window.load();
  return w > 0 && std::chrono::steady_clock::now() - g_play_at < std::chrono::seconds(10) ? w : -1;
}
}  // namespace
void ExtraUniversePagePlay(uint8_t* base) {
  if (!base || PagedRows(base).size() <= 8) return;
  g_play_at = std::chrono::steady_clock::now();
  g_play_window = PageWindow(PagedRows(base).size());
}
}  // namespace svr2011
REX_EXTERN(__imp__sub_825AB040);
// The match built from the set-up screen's row (sub_825B3A40(.., setup, match, ..): the rule and people of match
// r5 - before sub_825AB040): the same offset.
REX_EXTERN(__imp__sub_825B3A40);
REX_HOOK_RAW(sub_825B3A40) {
  using namespace svr2011;
  const int w = PlayWindow();
  if (w > 0 && ctx.r5.u32 < 8) {
    REXLOG_INFO("[svr2011] extra universe: MATCHES page {} - the match built from row {} = match {}", w + 1, ctx.r5.u32 + 1, ctx.r5.u32 + uint32_t(w) * 8 + 1);
    ctx.r5.u64 += uint64_t(w) * 8;
  }
  __imp__sub_825B3A40(ctx, base);
}
REX_HOOK_RAW(sub_825AB040) {
  using namespace svr2011;
  const int w = PlayWindow();
  g_play_window = -1;
  const uint32_t g = Rd32(base + 0x82EC4B50u);
  if (w > 0 && g && Rd32(base + g + 28) != 1) {
    const uint32_t row = Rd32(base + g + 24);
    if (row < 8) {
      Wr32(base + g + 24, row + uint32_t(w) * 8);
      REXLOG_INFO("[svr2011] extra universe: MATCHES page {} - play row {} = match {}", w + 1, row + 1, row + uint32_t(w) * 8 + 1);
    }
  }
  __imp__sub_825AB040(ctx, base);
}

// MAIN EVENT on the night's last match only (32.9): the page's row widgets (sub_824970D8(page, row)) show the MAIN
// EVENT header on the list's last row (+60 - 1). On a page that is not the night's last, the list's length is one
// more for that call: its last row keeps its MATCH # header.
REX_EXTERN(__imp__sub_824970D8);
REX_HOOK_RAW(sub_824970D8) {
  using namespace svr2011;
  const uint32_t page = ctx.r3.u32;
  g_matches_page = page;  // (pick the winner: the cursor's card - ReadCursorMatch)
  const size_t rows = PagedRows(base).size();
  const int w = rows > 8 ? PageWindow(rows) : 0;
  if (rows > 8 && size_t(w + 1) * 8 < rows) {
    const uint32_t len = Rd32(base + page + 60);
    Wr32(base + page + 60, len + 1);
    __imp__sub_824970D8(ctx, base);
    Wr32(base + page + 60, len);
    return;
  }
  __imp__sub_824970D8(ctx, base);
}

// (the header's text itself: sub_82496B00(page, .., row) takes string 27148, MAIN EVENT, on the list's last row, else
// the row's MATCH # - seen: sub_824970D8 alone left MAIN EVENT on page 1's last row. The same one-call length.)
REX_EXTERN(__imp__sub_82496B00);
REX_HOOK_RAW(sub_82496B00) {
  using namespace svr2011;
  const uint32_t page = ctx.r3.u32;
  const size_t rows = PagedRows(base).size();
  const int w = rows > 8 ? PageWindow(rows) : 0;
  if (rows > 8 && size_t(w + 1) * 8 < rows) {
    const uint32_t len = Rd32(base + page + 60);
    Wr32(base + page + 60, len + 1);
    __imp__sub_82496B00(ctx, base);
    Wr32(base + page + 60, len);
    return;
  }
  __imp__sub_82496B00(ctx, base);
}

// The game's Universe relationship loader (r3 its input, r4 the size): the first input kept for RESET UNIVERSE (as
// BryanCisf's Universe mod does it, EXTRA_UNIVERSE.md 45).
REX_EXTERN(__imp__sub_825A66F8);
REX_HOOK_RAW(sub_825A66F8) {
  using namespace svr2011;
  const uint32_t in = ctx.r3.u32, size = ctx.r4.u32;
  if (in && size && size <= 1024 * 1024) {
    std::lock_guard lock(g_rel_mutex);
    // (only before a save is loaded: the game's start-up data, never a save's - Main's check, 1 December; in the runs
    // the first call came before even the start-up day-84 load)
    if (g_default_relationships.empty() && !g_save_loaded) {
      g_default_relationships.assign(base + in, base + in + size);
      REXLOG_INFO("[svr2011] extra universe: the start-up relationships kept ({} bytes, for RESET UNIVERSE)", size);
    }
  }
  __imp__sub_825A66F8(ctx, base);
}

// RESET UNIVERSE's save (EXTRA_UNIVERSE.md 45): the hub's own start-a-save, sub_8248B810(hub, 0) - hub = *0x82E3DBBC,
// the call every save path of the hub makes. -> its answer (0: the hub is busy, not started).
REX_EXTERN(sub_8248B810);
namespace svr2011 {
uint32_t ExtraUniverseStartSave(void* guest_context, uint8_t* base) {
  const uint32_t hub = Rd32(base + 0x82E3DBBCu);
  if (!guest_context || !hub) return 0;
  PPCContext& c = *static_cast<PPCContext*>(guest_context);
  const PPCContext keep = c;
  c.r1.u64 = keep.r1.u64 - 2048;
  c.r3.u64 = hub, c.r4.u64 = 0;
  g_reset_save_built = 0;  // (before: the image may be built inside the call)
  sub_8248B810(c, base);
  const uint32_t r = c.r3.u32;
  c = keep;
  REXLOG_INFO("[svr2011] extra universe: the hub's own save {} (RESET UNIVERSE / EDIT BRANDS)", r ? "started" : "NOT started (the hub was busy)");
  return r;
}
// (the save built since the reset's save was started: ExtraUniverseForSave's after - the file's write follows)
bool ExtraUniverseSaveBuilt() { return g_reset_save_built.load() != 0; }
}  // namespace svr2011

// ---- EDIT BRANDS (EXTRA_UNIVERSE.md 46)
namespace svr2011 {
std::vector<ExtraBrandPerson> ExtraUniverseBrandPeople(void* guest_context, uint8_t* base) {
  std::vector<ExtraBrandPerson> out;
  const uint32_t save = Rd32(base + kSavePtr);
  if (!guest_context || !save) return out;
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32, kName = 34;
  for (uint32_t id = 0; id < 0x200; ++id) {
    const uint32_t index = RosterIndex(base, id);
    if (index >= 512) continue;
    const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
    if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != id || !r[kName] || r[17] == 4) continue;
    if (!InUniverse(guest_context, base, int(id))) continue;
    ExtraBrandPerson p;
    p.id = int(id);
    p.name.assign(reinterpret_cast<const char*>(r + kName), strnlen(reinterpret_cast<const char*>(r + kName), 31));
    p.brand = r[17];
    {
      std::lock_guard lock(g_mutex);
      if (!g_brands_read) ReadBrands();
      if (const auto it = g_brand_member.find(int(id)); p.brand == 2 && it != g_brand_member.end()) p.folder = it->second;
    }
    for (int t = 0; t < 14 && p.title < 0; ++t)
      for (int n = 0; n < 2; ++n) {
        const uint8_t* h = base + save + 0x7CD70 + uint32_t(t) * 4 + uint32_t(n) * 2;
        if ((h[0] << 8 | h[1]) == int(id)) p.title = t;
      }
    out.push_back(std::move(p));
  }
  return out;
}
int ExtraUniverseBrandByte(uint8_t* base, int id) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32;
  const uint32_t index = id < 0 || id >= 0x200 ? 512 : RosterIndex(base, uint32_t(id));
  if (index >= 512) return -1;
  const uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
  return uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) == uint32_t(id) ? int(r[17]) : -1;
}
void ExtraUniverseSetBrand(uint8_t* base, int id, int brand) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32;
  const uint32_t index = RosterIndex(base, uint32_t(id));
  if (id < 0 || id >= 0x200 || index >= 512) return;
  uint8_t* r = base + RosterEntry(kRecords, kRecordSize, index);
  if (uint32_t(r[kOwnId] << 8 | r[kOwnId + 1]) != uint32_t(id)) return;
  const int was = r[17];
  r[17] = uint8_t(brand);
  REXLOG_INFO("[svr2011] extra universe: EDIT BRANDS - {} ({}) brand {} -> {}", RosterNameOf(base, uint32_t(id)), id, was, brand);
}
std::vector<int> ExtraUniverseTeamPartners(uint8_t* base, int id) {
  std::vector<int> out;
  const uint32_t save = Rd32(base + kSavePtr);
  for (uint32_t t = 0; save && t < 70 && out.empty(); ++t) {
    const uint8_t* r = base + save + 0xF5C8 + t * 270;
    std::vector<int> members;
    for (int m = 0; m < 5; ++m) {
      const int who = int(r[2 + m * 2] << 8 | r[3 + m * 2]);
      if (who != 512 && who != 0) members.push_back(who);
    }
    if (members.size() < 2 || std::find(members.begin(), members.end(), id) == members.end()) continue;
    for (const int who : members)
      if (who != id) out.push_back(who);
  }
  return out;
}
}  // namespace svr2011
