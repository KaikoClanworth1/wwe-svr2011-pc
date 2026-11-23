// Test aids for WWE Universe (universe_log.h): a log of what Universe changes in the save image, and a show type
// per day of the week. Layout as docs/UNIVERSE.md: P = save + 0x364B4.
#include "universe_log.h"

#include "extra_universe.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/svr2011_init.h"

REX_EXTERN(__imp__sub_825B7788);

namespace svr2011 {
namespace {

constexpr uint32_t kSavePtr = 0x82E407B4, kUniverse = 0x364B4, kTitles = 0x7CD70, kLive = 0x82E3DE00;
constexpr uint32_t kEntries = 16, kPairs = 3616, kPairBytes = 11325, kCards = 14942, kCardsEnd = 20750, kCard = 88;
constexpr uint32_t kHead2 = 20750, kEvents = 20808, kEventCount = 240, kTail = 23688, kEnd = 23712, kDay = 23696;
constexpr uint32_t kPlaces = 150;

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

bool LogOn() {
  static const bool on = std::getenv("SVR2011_TEST_UNIVERSE_LOG") != nullptr;
  return on;
}

// a test game: the exe in runs\svrtest\ (its UserData is svrtest's private copy)
bool TestGame() {
  static const bool test = [] {
    std::string exe = rex::filesystem::GetExecutableFolder().string();
    std::replace(exe.begin(), exe.end(), '/', '\\');
    std::transform(exe.begin(), exe.end(), exe.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return exe.find("\\runs\\svrtest\\") != std::string::npos;
  }();
  return test;
}

// SVR2011_TEST_UNIVERSE_DOW: the show type per day of the week, -1 the game's own
const std::array<int, 7>& TestDays() {
  static const std::array<int, 7> v = [] {
    std::array<int, 7> r;
    r.fill(-1);
    const char* e = std::getenv("SVR2011_TEST_UNIVERSE_DOW");
    if (!e) return r;
    if (!TestGame()) {
      REXLOG_WARN("[svr2011] test: SVR2011_TEST_UNIVERSE_DOW ignored - not a test game (runs\\svrtest\\)");
      return r;
    }
    for (const char* p = e; *p;) {
      int day = -1, type = -1, n = 0;
      if (std::sscanf(p, "%d:%d%n", &day, &type, &n) >= 2 && day >= 0 && day < 7 && type >= 0 && type <= 5) {
        r[size_t(day)] = type;
        REXLOG_INFO("[svr2011] test: Universe day of week {} has show type {}", day, type);
      }
      p += n > 0 ? n : 1;
      while (*p == ',' || *p == ' ') ++p;
    }
    return r;
  }();
  return v;
}

std::string Hex(const uint8_t* p, uint32_t n) {
  std::string s;
  for (uint32_t i = 0; i < n; ++i) s += fmt::format("{:02X}", p[i]);
  return s;
}

// The game's own answers (sub_825B7788, sub_825B7828, sub_825B7838), for the log's lines.
int ShowType(uint32_t d) {
  static constexpr int kByDay[7] = {1, 0, 0, 4, 2, 0, 0};
  const uint32_t day = d % 7;
  if (day == 6) return (d + 1) % 28 == 0 ? 5 : 0;
  return kByDay[day];
}

std::string CardName(uint32_t off) {  // (a card's offset from P)
  struct Table {
    uint32_t at, count, per_week;
    const char* name;
  };
  static constexpr Table kTables[] = {{14942, 16, 4, "SmackDown"}, {16350, 16, 4, "RAW"},        {17758, 12, 3, "Superstars"},
                                      {18814, 6, 0, "PPV"},        {19342, 4, 0, "added SmackDown"}, {19694, 4, 0, "added RAW"},
                                      {20046, 4, 0, "added Superstars"}, {20398, 4, 0, "added PPV"}};
  for (const Table& t : kTables) {
    if (off < t.at || off >= t.at + t.count * kCard) continue;
    const uint32_t i = (off - t.at) / kCard;
    return t.per_week ? fmt::format("{} week {} #{}", t.name, i / t.per_week, i % t.per_week) : fmt::format("{} #{}", t.name, i);
  }
  return fmt::format("card at {}", off);
}

bool BigRule(uint32_t rule) { return (rule >= 20 && rule <= 24) || rule == 86; }  // (sub_828B3E88: the 30-id form)

std::string CardText(const uint8_t* c) {
  std::string s = fmt::format("rule {} title {} people {} state {} flags {:02X} after {} +7 {}", c[0], c[1], c[2], c[3], c[4],
                              int(int8_t(c[6])), Hex(c + 7, 9));
  if (c[0] == 119) return s;
  if (BigRule(c[0])) {
    s += fmt::format(" ids");
    for (uint32_t i = 0; i < 30; ++i)
      if (const uint32_t id = Rd16(c + 16 + i * 2); id != 0x200) s += fmt::format(" {}", id);
    s += fmt::format(" +76 {}", Hex(c + 76, 5));
    return s;
  }
  for (uint32_t i = 0; i < 6; ++i) {
    const uint8_t* q = c + 16 + i * 12;
    if (Rd16(q) == 0x200) continue;
    s += fmt::format(" | {} title {} side {} +4 {} rest {}", Rd16(q), q[2], int(int8_t(q[3])), int(int8_t(q[4])), Hex(q + 5, 7));
  }
  return s;
}

std::string EntryText(const uint8_t* e) {
  return fmt::format("points {}/{}/{}/{} week rating {}/{}/{}/{} month rating {}/{}/{}/{} (world/tag/mid/women)", Rd16(e), Rd16(e + 4),
                     Rd16(e + 2), Rd16(e + 6), Rd16(e + 8), Rd16(e + 12), Rd16(e + 10), Rd16(e + 14), Rd16(e + 16), Rd16(e + 20),
                     Rd16(e + 18), Rd16(e + 22));
}

// A pair byte's index -> its two places: sub_825AD850's order, the strict upper triangle - place a < b at
// a * (299 - a) / 2 + b - 1 (checked against a save file: no byte outside it is ever set).
void PairOf(uint32_t index, uint32_t& a, uint32_t& b) {
  for (a = 0; a + 1 < kPlaces; ++a) {
    const uint32_t first = a * (299 - a) / 2 + a;  // (b = a + 1)
    if (index >= first && index < first + (kPlaces - 1 - a)) {
      b = a + 1 + (index - first);
      return;
    }
  }
  a = b = kPlaces;  // (past the triangle: the table's unused end)
}

struct Seen {
  uint32_t save = 0;
  std::vector<uint8_t> block;                 // P's bytes as last logged
  std::array<uint8_t, 28> titles{};
  uint32_t rule = ~0u, arena = ~0u;
  uint32_t settle = 0;                        // ticks left in which changes are a save still coming in
};
Seen g_seen;

void Summary(const uint8_t* p, const char* why) {
  const uint32_t d = Rd32(p + kDay);
  REXLOG_INFO("[svr2011] universe log: {} - day {} (weekday {}, week {}, month {}, year {}) show type {}; variants RAW {} "
              "SmackDown {} Superstars {} month bytes {}; head2 {} tail {}",
              why, d, d % 7, (d / 7) & 3, (d / 28) % 12, d / 336, ShowType(d), p[12], p[13], p[14], Hex(p, 12),
              Hex(p + kHead2, kEvents - 32 - kHead2), Hex(p + kTail, kEnd - kTail));
}

void Cards(const uint8_t* p, const uint8_t* old, bool all) {
  for (uint32_t off = kCards; off + kCard <= kCardsEnd; off += kCard) {
    if (old && !std::memcmp(p + off, old + off, kCard)) continue;
    if (all && p[off] == 119 && !p[off + 3]) continue;  // (an empty card: not in a list of everything)
    REXLOG_INFO("[svr2011] universe log: {}: {}", CardName(off), CardText(p + off));
  }
}

}  // namespace

void UniverseLogTick(uint8_t* base) {
  if (!LogOn()) return;
  static uint32_t frames = 0;
  if (++frames % 10) return;
  const uint32_t rule = base[kLive], arena = Rd32(base + kLive + 64);
  const uint32_t save = Rd32(base + kSavePtr);
  if (rule != g_seen.rule || arena != g_seen.arena) {
    g_seen.rule = rule, g_seen.arena = arena;
    const uint32_t d = save ? Rd32(base + save + kUniverse + kDay) : 0;
    REXLOG_INFO("[svr2011] universe log: match settings rule {:02X} arena {} (Universe day {}, show type {})", rule, arena, d,
                ShowType(d));
  }
  if (!save) return;
  const uint8_t* p = base + save + kUniverse;
  const uint8_t* titles = base + save + kTitles;
  if (save != g_seen.save || g_seen.block.empty()) {
    g_seen.save = save;
    g_seen.block.assign(p, p + kEnd);
    std::memcpy(g_seen.titles.data(), titles, g_seen.titles.size());
    g_seen.settle = 60;  // (about 10 s)
    Summary(p, "save image seen");
    return;
  }
  const uint8_t* old = g_seen.block.data();
  const bool block_same = !std::memcmp(p, old, kEnd), titles_same = !std::memcmp(titles, g_seen.titles.data(), g_seen.titles.size());
  if (g_seen.settle) {
    // A save coming in (the load writes it over several seconds): one list at the end, not thousands of changes.
    if (!block_same || !titles_same) g_seen.settle = 30;
    g_seen.block.assign(p, p + kEnd);
    std::memcpy(g_seen.titles.data(), titles, g_seen.titles.size());
    if (--g_seen.settle == 0) {
      Summary(p, "save loaded");
      Cards(p, nullptr, true);
      std::string t;
      for (uint32_t i = 0; i < 14; ++i) t += fmt::format("{}{}:{}/{}", i ? " " : "", i, Rd16(titles + i * 4), Rd16(titles + i * 4 + 2));
      REXLOG_INFO("[svr2011] universe log: title holders {}", t);
      uint32_t events = 0, pairs = 0;
      for (uint32_t i = 0; i < kEventCount && p[kEvents + i * 12 + 10]; ++i) ++events;
      for (uint32_t i = 0; i < kPairBytes; ++i) pairs += p[kPairs + i] != 0;
      REXLOG_INFO("[svr2011] universe log: {} events in the list, {} pair bytes not 0", events, pairs);
    }
    return;
  }
  if (block_same && titles_same) return;

  if (Rd32(p + kDay) != Rd32(old + kDay) || std::memcmp(p, old, 16) || std::memcmp(p + kHead2, old + kHead2, kEvents - 32 - kHead2) ||
      std::memcmp(p + kTail, old + kTail, kEnd - kTail))
    Summary(p, "changed");
  if (std::memcmp(p + kEvents - 32, old + kEvents - 32, 32)) {
    std::string t;
    for (uint32_t i = 0; i < 8; ++i) t += fmt::format("{}{}", i ? " " : "", Rd16(p + kEvents - 32 + i * 4));
    REXLOG_INFO("[svr2011] universe log: contender rows {}", t);
  }
  Cards(p, old, false);

  uint32_t shown = 0, more = 0;
  for (uint32_t k = 0; k < kPlaces; ++k) {
    const uint8_t* e = p + kEntries + k * 24;
    if (!std::memcmp(e, old + kEntries + k * 24, 24)) continue;
    if (shown >= 24) {
      ++more;
      continue;
    }
    ++shown;
    REXLOG_INFO("[svr2011] universe log: place {}: {} (was {})", k, EntryText(e), EntryText(old + kEntries + k * 24));
  }
  if (more) REXLOG_INFO("[svr2011] universe log: ... and {} more places changed", more);

  shown = more = 0;
  for (uint32_t i = 0; i < kPairBytes; ++i) {
    if (p[kPairs + i] == old[kPairs + i]) continue;
    if (shown >= 60) {
      ++more;
      continue;
    }
    ++shown;
    uint32_t a = 0, b = 0;
    PairOf(i, a, b);
    REXLOG_INFO("[svr2011] universe log: pair byte {} (places {} / {}): {} -> {}", i, a, b,
                int(int8_t(old[kPairs + i])), int(int8_t(p[kPairs + i])));
  }
  if (more) REXLOG_INFO("[svr2011] universe log: ... and {} more pair bytes changed", more);

  for (uint32_t i = 0; i < kEventCount; ++i) {
    const uint8_t* e = p + kEvents + i * 12;
    if (!std::memcmp(e, old + kEvents + i * 12, 12)) continue;
    REXLOG_INFO("[svr2011] universe log: event {}: kind {} ids {} {} {} {} {} +11 {:02X}", i, e[10], Rd16(e), Rd16(e + 2), Rd16(e + 4),
                Rd16(e + 6), Rd16(e + 8), e[11]);
  }
  // (the 32 bytes before the event list: the "#1 contender" rows, 8 x u16 by brand and class, and what follows them)
  if (std::memcmp(p + kEvents - 32, old + kEvents - 32, 32))
    REXLOG_INFO("[svr2011] universe log: contender rows {} (were {})", Hex(p + kEvents - 32, 32), Hex(old + kEvents - 32, 32));
  if (!titles_same) {
    for (uint32_t i = 0; i < 14; ++i)
      if (std::memcmp(titles + i * 4, g_seen.titles.data() + i * 4, 4))
        REXLOG_INFO("[svr2011] universe log: title {} holders {}/{} (were {}/{})", i, Rd16(titles + i * 4), Rd16(titles + i * 4 + 2),
                    Rd16(g_seen.titles.data() + i * 4), Rd16(g_seen.titles.data() + i * 4 + 2));
  }
  g_seen.block.assign(p, p + kEnd);
  std::memcpy(g_seen.titles.data(), titles, g_seen.titles.size());
}

}  // namespace svr2011

// (day counter) -> the day's show type. Test aid SVR2011_TEST_UNIVERSE_DOW: another type for a day of the week.
REX_HOOK_RAW(sub_825B7788) {
  const uint32_t day = ctx.r3.u32;
  __imp__sub_825B7788(ctx, base);
  const int plan = svr2011::ExtraUniverseShowType(day, int(ctx.r3.u32));  // (extra_universe.h: the week plan)
  if (plan >= 0) ctx.r3.u64 = uint64_t(plan);
  const int type = svr2011::TestDays()[day % 7];
  if (type >= 0) ctx.r3.u64 = uint64_t(type);
}
