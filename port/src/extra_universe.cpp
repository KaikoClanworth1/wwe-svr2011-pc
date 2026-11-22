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
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/svr2011_init.h"

REXCVAR_DEFINE_BOOL(extra_universe, false, "Gameplay",
                    "Extra Universe Mode: the week plan in Saves/.universe/extra_plan.txt - stock shows on other days "
                    "and custom shows (off: the stock WWE Universe)");

REX_EXTERN(__imp__sub_825AFAC8);

namespace svr2011 {
namespace {

namespace fs = std::filesystem;

constexpr uint32_t kSavePtr = 0x82E407B4, kUniverse = 0x364B4, kDay = 23696, kCard = 88;
constexpr uint32_t kWeekCards = 4 * kCard;  // (a show's cards of one week: 4, Superstars uses 3)
constexpr uint32_t kMagic = 0x58554E31;     // "XUN1"

struct Entry {
  int type = -1;      // -1: the game's own show for the day; 0 none; 1 RAW, 2 SmackDown, 4 Superstars
  std::string show;   // a custom show's name (type = its base show's)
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
fs::path g_plan_file, g_side_file;
std::array<Entry, 7> g_plan;
bool g_plan_ok = false;
std::vector<Show> g_shows;
Stash g_stash;
// (around a save)
// A day the plan gives no show, while the save sits on it (the plan changed, or the option was just turned on):
// it keeps the game's own show until the calendar leaves it.
uint32_t g_hold_day = 0;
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

void ReadPlan() {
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
    line = Trim(line);
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const std::string day = Lower(Trim(line.substr(0, eq))).substr(0, 3), what = Trim(line.substr(eq + 1));
    int d = -1;
    for (int i = 0; i < 7; ++i)
      if (day == kDays[i]) d = i;
    if (d < 0) continue;
    Entry e;
    const size_t comma = what.rfind(',');
    if (comma == std::string::npos) {
      e.type = BaseType(what);
      bad |= e.type < 0;
    } else {
      e.show = Trim(what.substr(0, comma)).substr(0, 47);
      e.type = BaseType(what.substr(comma + 1));
      bad |= e.type <= 0 || e.show.empty();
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
  for (int d = 0; d < 7; ++d) {
    const Entry& e = g_plan[d];
    const int t = e.type < 0 ? StockType(uint32_t(d)) : e.type;
    text += fmt::format("{}{}={}{}", d ? " " : "", kDays[d], e.show.empty() ? "" : e.show + "/", t);
  }
  REXLOG_INFO("[svr2011] extra universe: plan {} (show types: 1 RAW, 2 SmackDown, 4 Superstars)", text);
}

// ---- the side file: the custom shows' cards (with each game save)
void WriteSide(uint32_t real_day, uint32_t file_day) {
  std::vector<uint8_t> out(16);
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
    if (ok) fs::rename(part, g_side_file, ec);
  }
}
bool ReadSide(uint32_t* real_day, uint32_t* file_day) {
  g_shows.clear();
  std::ifstream in(g_side_file, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (d.size() < 16 || Rd32(&d[0]) != kMagic) return false;
  *real_day = Rd32(&d[4]), *file_day = Rd32(&d[8]);
  const uint32_t n = Rd32(&d[12]);
  const size_t each = 56 + 4 * kWeekCards;
  if (d.size() < 16 + n * each) return false;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* p = &d[16 + i * each];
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

void InstallExtraUniverse(const fs::path& saves) {
  g_plan_file = saves / ".universe" / "extra_plan.txt";
  g_side_file = saves / ".universe" / "extra.bin";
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
  g_stash = {};
  g_swapped = false;
  g_hold_day = 0;
  uint8_t* p = Block(base);
  if (!p) return;
  const uint32_t day = Rd32(p + kDay);
  if (PlanType(day) == 0 && StockType(day) != 0) {
    g_hold_day = day;
    REXLOG_INFO("[svr2011] extra universe: the save is on day {}, a day the plan leaves free - its show stays until the next advance", day);
  }
  uint32_t real_day = 0, file_day = 0;
  if (!ReadSide(&real_day, &file_day)) return;
  if (day != file_day) {  // (another save, or a save from before the last side file: the save is right)
    REXLOG_INFO("[svr2011] extra universe: the save is on day {}, the shows' file on day {} - its day is dropped", day,
                file_day);
    return;
  }
  const Entry* e = real_day != file_day ? CustomAt(real_day) : nullptr;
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
    return;
  }
  const uint32_t day = Rd32(p + kDay);
  const Entry* e = CustomAt(day);
  if (!e || !g_stash.valid || g_stash.day != day) {
    WriteSide(day, day);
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
  WriteSide(day, file_day);
}

// Test aid SVR2011_TEST_EXTRA_VIEW=<folder>: 25 s after the calendar arrives on a custom show's day, once a day, the
// save image as the save writer would get it (view_<day>.bin; the side file is written too) - a save file made
// from it (the kit's img2save.py) is what a game save on that day leaves.
void ExtraUniverseTestTick(uint8_t* base) {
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
