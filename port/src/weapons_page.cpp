// WWE SmackDown vs. Raw 2011 - MY WWE -> OPTIONS -> WEAPONS (see weapons_page.h).

#include "belt_hang.h"
#include "weapons_page.h"
#include "backstage_access.h"
#include "match_types.h"

#include <algorithm>
#include <deque>
#include <map>
#include <array>
#include <cctype>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"

#include "graphics_page.h"
#include "match_hud.h"
#include "pad_map.h"
#include "pad_types.h"
#include "online_mods.h"
#include "p2p.h"
#include "title_new.h"
#include "weapon_icon.h"
#include "weapon_mods.h"

REXCVAR_DEFINE_STRING(extreme_weapons, "", "UI",
                      "MY WWE -> OPTIONS -> WEAPONS: the Extreme Rules weapons, <bgEtc weapon id>:<count 0-10>,... "
                      "(empty: the game's own set)");

namespace {

using Clock = std::chrono::steady_clock;

// The weapons the page offers (bgEtc.pac STG/WPON pack ids; the order is the
// online property's: 2 bits each - never reorder, only add at the end). The
// game's own Extreme Rules nine first, in its order (sub_82301148).
struct Weapon {
  int id;
  const char* name;
  int game;  // how many the game's own set has
  int kb;    // its pack in bgEtc.pac unpacked (KB): what loading it takes
};
constexpr Weapon kWeapons[] = {
    {87, "DRINK CUP", 1, 37},       {15, "TITLE BELT", 1, 83},    {60, "CRUTCH", 1, 42},        {89, "GUITAR", 1, 374},
    {11, "LADDER", 1, 135},         {88, "KENDO STICK", 1, 91},   {5, "TABLE", 1, 178},         {63, "TRASH CAN", 1, 157},
    {90, "MOP", 1, 221},            {4, "STEEL CHAIR", 0, 305},   {102, "SLEDGEHAMMER", 0, 59}, {65, "FIRE EXTINGUISHER", 0, 115},
    {27, "DUMBBELL", 0, 122},       {21, "BASEBALL BAT", 0, 198}, {84, "TIRE", 0, 216},
};
constexpr int kCount = int(std::size(kWeapons));
static_assert(kCount <= 15, "the online property holds 15 weapons");
constexpr int kMaxEach = 10;
// (100: thirteen pages of the wheel under the ring - LB turns them)
constexpr int kMaxTotal = 100;
constexpr uint32_t kProperty = 0x1000F002;
constexpr uint32_t kModProperty = 0x1000F003;  // (the host's mod weapons, weapon_mods.h: their keys' hash, 0 none)
// (the game's weapons again, 4 bits each - 0x1000F002 holds 2: weapons 0-7, then 8-14 with bit 31 set)
constexpr uint32_t kCountsLow = 0x1000F009, kCountsHigh = 0x1000F00B;
constexpr uint32_t kListCount = 72;
// A match's room (weapons-100, 23 Dec). A choice of nine or fewer: an entry of the load list and a weapon made for
// each, as the game's nine. More: each DIFFERENT weapon is loaded once and its copies come from that one entry - the
// maker (sub_821CF178) takes a model's first entry however many objects it makes (the stock steps: one entry, two
// placed), and an object owns nothing of the entry: its matrices, its physics body and whether it is broken are its
// own, put into the shared model just before each draw (sub_821CFE58, sub_821CDE80). The copies are no objects until
// a search pulls them out (MakeForSearch). So the count costs no list or table room, only the different weapons do:
// the game holds 48 loaded entries a match (sub_8227B400's table: a list of 61 crashed the load); the list stays
// within 40 - 8 kept for what the match itself may load later (run-ins, ladder and table rigs, backstage rooms, a
// mod arena's own weapons) - 28 different ones in a normal match (its own 12, then ours). Their packs together
// within kMatchKb. The same rule on every platform: online every peer builds the host's set. svrfmt's
// kWeaponsPerMatch / kWeaponKinds / kWeaponMatchKb (modmaker/svrfmt/weapon.h) say the same.
constexpr uint32_t kListRoom = 40;
constexpr int kMaxKinds = 28;
constexpr int kMatchKb = 6000;
constexpr int kPlaces = 8;  // (a page of the wheel under the ring: the places a search's screen shows)

// The page's rows: the game's weapons (kWeapons, in that order - the property's), then the weapon mods that may be
// in Extreme Rules matches (weapon_mods.h, pool=extreme), by id.
struct Row {
  int id;
  std::string name;
  int game;  // how many the game's own set has
  int kb;    // unpacked pack (KB)
  const svr2011::WeaponMod* mod;  // (a weapon mod's row)
};
const std::vector<Row>& Rows() {
  static const std::vector<Row> rows = [] {
    std::vector<Row> r;
    for (const Weapon& w : kWeapons) r.push_back({w.id, w.name, w.game, w.kb, nullptr});
    for (const auto& m : svr2011::WeaponMods()) {
      if (m.hctp) continue;  // (the HCTP rooms place their own)
      if (!m.extreme) continue;
      std::string n = m.name;
      for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
      r.push_back({m.id, n, 0, m.kb, &m});
    }
    return r;
  }();
  return rows;
}
int RowCount() { return int(Rows().size()); }
using Counts = std::vector<int>;  // (a count a row)

// The match's weapons keep the game's own shape: its nine Extreme Rules entries in the load list (one a weapon), nine
// weapons made from them - only their models change (the chosen ones, then the lightest chosen one again to make up
// nine: those stay hidden, never under the ring), within the KB of the game's nine. A longer list (22 models)
// crashed the load (lr 8215A008), so did weapons skipped or made twice from one entry (20 Oct).
int KbOf(uint32_t id) {
  for (const Row& r : Rows())
    if (uint32_t(r.id) == id) return r.kb;
  return 200;
}
std::string NameOf(uint32_t id) {
  for (const Row& r : Rows())
    if (uint32_t(r.id) == id) return r.name;
  return std::to_string(id);
}

std::mutex g_mutex;
Counts g_count;        // under g_mutex: this game's choice
bool g_custom = false;  // under g_mutex: not the game's own set

Counts GameSet() {
  Counts c(size_t(RowCount()), 0);
  for (int i = 0; i < RowCount(); ++i) c[size_t(i)] = Rows()[size_t(i)].game;
  return c;
}

int Total(const Counts& c) {
  int n = 0;
  for (int v : c) n += v;
  return n;
}

// The session property: bit 31 set (never 0), 2 bits a weapon (the game's weapons only).
uint32_t Encode(const Counts& c) {
  uint32_t v = 0x80000000u;
  for (int i = 0; i < kCount && i < int(c.size()); ++i) v |= uint32_t(std::clamp(c[size_t(i)], 0, kMaxEach)) << (2 * i);
  return v;
}
Counts Decode(uint32_t v) {
  Counts c(size_t(RowCount()), 0);
  for (int i = 0; i < kCount; ++i) c[size_t(i)] = int(v >> (2 * i) & 3);
  return c;
}

// ... and the counts whole, in two more (a session without them - F00B's bit 31 - is read by the first one).
uint32_t CountsWord(const Counts& c, int from) {
  uint32_t v = 0;
  for (int i = 0; i < 8 && from + i < kCount && from + i < int(c.size()); ++i)
    v |= uint32_t(std::clamp(c[size_t(from + i)], 0, kMaxEach)) << (4 * i);
  return from ? v | 0x80000000u : v;
}
void ReadCounts(Counts& c, uint32_t low, uint32_t high) {
  for (int i = 0; i < kCount; ++i)
    c[size_t(i)] = std::clamp(int((i < 8 ? low >> (4 * i) : high >> (4 * (i - 8))) & 15), 0, kMaxEach);
}
static_assert(kMaxEach <= 15 && kCount <= 15, "4 bits a weapon, bit 31 of the second word the mark");

// This game's weapon mods in a choice: {key, count} (the online tables carry them - online_mods.h).
std::vector<std::pair<std::string, int>> ModPicks(const Counts& c) {
  std::vector<std::pair<std::string, int>> out;
  for (int i = kCount; i < RowCount() && i < int(c.size()); ++i)
    if (c[size_t(i)] > 0) out.emplace_back(Rows()[size_t(i)].mod->key, c[size_t(i)]);
  std::sort(out.begin(), out.end());
  return out;
}
uint32_t PicksHash(const std::vector<std::pair<std::string, int>>& picks) {
  if (picks.empty()) return 0;
  uint32_t h = 2166136261u;
  for (const auto& [key, n] : picks) {
    for (unsigned char ch : key) h = (h ^ ch) * 16777619u;
    h = (h ^ uint32_t(n)) * 16777619u;
  }
  return 0x80000000u | (h & 0x7FFFFFFFu);
}

// The host's properties for the sessions this game hosts (its choice, or the game's set).
void Publish() {
  Counts c;
  {
    std::lock_guard lock(g_mutex);
    c = g_custom ? g_count : GameSet();
  }
  svr2011::P2PSetHostProperty(kProperty, Encode(c));
  svr2011::P2PSetHostProperty(kCountsLow, CountsWord(c, 0));
  svr2011::P2PSetHostProperty(kCountsHigh, CountsWord(c, 8));
  if (!svr2011::WeaponMods().empty()) svr2011::P2PSetHostProperty(kModProperty, PicksHash(ModPicks(c)));
}

// extreme_weapons: "<id>:<count>,..." for the game's weapons, "mod:<folder>:<count>" for a weapon mod (its id is
// given out per install - Mods\Weapons\ids.txt - so a pick by id didn't survive another install or another mod
// order). A mod's id still reads (older settings) while that id is one of this install's mods.
void LoadSettings() {
  Counts c = GameSet();
  std::string s = rex::cvar::Query<std::string>("extreme_weapons");
  if (!s.empty()) {
    std::fill(c.begin(), c.end(), 0);
    std::stringstream ss(s);
    std::string unknown;
    int picked = 0;
    for (std::string item; std::getline(ss, item, ',');) {
      int row = -1, n = 1;
      if (item.rfind("mod:", 0) == 0) {
        const size_t colon = item.find(':', 4);
        const std::string folder = item.substr(4, colon == std::string::npos ? std::string::npos : colon - 4);
        if (colon != std::string::npos) n = std::atoi(item.c_str() + colon + 1);
        for (int i = kCount; i < RowCount(); ++i)
          if (Rows()[size_t(i)].mod && Rows()[size_t(i)].mod->folder == folder) row = i;
      } else {
        const size_t colon = item.find(':');
        const int id = std::atoi(item.c_str());
        if (colon != std::string::npos) n = std::atoi(item.c_str() + colon + 1);
        for (int i = 0; i < RowCount(); ++i)
          if (Rows()[size_t(i)].id == id) row = i;
      }
      if (row < 0) {
        if (n > 0) unknown += (unknown.empty() ? "" : ", ") + item;
        continue;
      }
      c[size_t(row)] = std::clamp(n, 0, kMaxEach);
      picked += c[size_t(row)];
    }
    if (!unknown.empty())
      REXLOG_WARN("[svr2011] weapons: picks that match no weapon here (a removed mod, another install's id): {} - left out",
                  unknown);
    if (picked == 0) {  // (nothing valid left: the game's own set - an empty choice would leave nothing under the ring)
      REXLOG_WARN("[svr2011] weapons: no valid pick in extreme_weapons \"{}\" - the game's own Extreme Rules weapons", s);
      c = GameSet(), s.clear();
    }
  }
  {
    std::lock_guard lock(g_mutex);
    g_count = c;
    g_custom = !s.empty() && c != GameSet();
  }
  Publish();
}

void SaveSettings() {
  std::string s;
  {
    std::lock_guard lock(g_mutex);
    g_custom = g_count != GameSet();
    if (g_custom)
      for (int i = 0; i < RowCount(); ++i) {
        const Row& r = Rows()[size_t(i)];
        if (r.mod && !g_count[size_t(i)]) continue;  // (mods not picked: left out)
        s += (s.empty() ? "" : ",") + (r.mod ? "mod:" + r.mod->folder : std::to_string(r.id)) + ":" +
             std::to_string(g_count[size_t(i)]);
      }
  }
  rex::cvar::SetFlagByName("extreme_weapons", s);
  svr2011::SaveConfigSetting("extreme_weapons", "\"" + s + "\"");
  Publish();
}

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

// The game's Extreme Rules nine (sub_82301148 loads them, sub_8227B938 makes them).
constexpr uint32_t kGameNine[] = {87, 15, 60, 89, 11, 88, 5, 63, 90};
constexpr uint32_t kLiveSettings = 0x82E3DE00, kExtremeOption = 56;
constexpr uint32_t kObjects = 0x82DE0220, kObjectSlots = 72, kObjectSlot = 1152;
// sub_8227B938's code (its own calls of the weapon maker sub_821CF178; the
// placed ones go through sub_821D2070 and stay as they are).
constexpr uint32_t kMakerFirst = 0x8227B938, kMakerEnd = 0x8227C0A0;

// The set this match uses, when it isn't the game's (whose: for the log).
bool WantedSet(Counts& want, const char*& whose) {
  // Online the session's (the host's; Ranked: the game's), offline this game's.
  whose = "this game's";
  const svr2011::P2PLobby lobby = svr2011::P2PMatchLobby();
  if (lobby.in) {
    const auto v = svr2011::P2PSessionProperty(kProperty);
    const bool ranked = svr2011::P2PRanked().value_or(false);
    if (ranked || !v) return false;
    want = Decode(*v);
    if (const auto low = svr2011::P2PSessionProperty(kCountsLow), high = svr2011::P2PSessionProperty(kCountsHigh);
        low && high && (*high & 0x80000000u))
      ReadCounts(want, *low, *high);
    whose = lobby.host ? "this game's (hosting)" : "the host's";
    // (the host's weapon mods that every player has: the lobby's tables, each in this game's ids - online_mods.h)
    for (const auto& [id, n] : svr2011::OnlineModWeapons())
      for (int i = kCount; i < RowCount(); ++i)
        if (Rows()[size_t(i)].id == id) want[size_t(i)] = std::clamp(n, 0, kMaxEach);
  } else {
    std::lock_guard lock(g_mutex);
    if (!g_custom) return false;
    want = g_count;
  }
  return want != GameSet();
}

// This match's nine (ChooseExtremeWeapons): the chosen weapons first (g_real of them), then the make-up ones.
std::vector<uint32_t> g_nine;
size_t g_real = 0;

// Test aid SVR2011_TEST_WEAPONS_N=<n>[:<model>[:make]] (weapons-more research): n more entries of <model> (default 89,
// the guitar) at the end of the match's load list, and with ":make" one weapon made from each after the game's -
// what more weapons cost (heaps 53 / 38, the maker's object table), and where it fails. Only with WEAPONS picks.
struct MoreAid {
  int n = 0;
  uint32_t model = 89;
  bool make = false;
};
const MoreAid& More() {
  static const MoreAid a = [] {
    MoreAid r;
    const char* v = std::getenv("SVR2011_TEST_WEAPONS_N");
    if (!v) return r;
    r.n = std::atoi(v);
    if (const char* c = std::strchr(v, ':')) {
      r.model = uint32_t(std::atoi(c + 1));
      r.make = std::strstr(c + 1, ":make") != nullptr;
    }
    return r;
  }();
  return a;
}
int g_more_added = 0;

// The different weapons of a list, in its order.
std::vector<uint32_t> KindsOf(const std::vector<uint32_t>& all) {
  std::vector<uint32_t> out;
  for (const uint32_t id : all)
    if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
  return out;
}

// The chosen weapons as nine models (empty: the game's set). More than nine chosen: the nine are different ones (made
// up with the lightest), `extra` the different ones past them, `copies` every chosen weapon (nine or fewer: empty).
std::vector<uint32_t> NineOf(const Counts& want, std::string& names, std::string& dropped, size_t* real_n = nullptr,
                             std::vector<uint32_t>* extra = nullptr, std::vector<uint32_t>* copies = nullptr,
                             const uint8_t* here = nullptr) {
  std::vector<uint32_t> real;
  // (the game's weapons in their table's order, then the weapon mods by their online key - "<folder>\t<pack hash>\t
  // <like>", the same on every game - not by this install's row order: online every peer builds the same nine, the
  // same places under the ring and the same floor items from the host's picks, whatever order its Mods\Weapons is in)
  std::vector<std::pair<std::string, int>> mods;
  for (int i = 0; i < RowCount() && i < int(want.size()); ++i) {
    const Row& r = Rows()[size_t(i)];
    if (r.mod) {
      if (want[size_t(i)] > 0) mods.emplace_back(r.mod->key, i);
      continue;
    }
    for (int k = 0; k < want[size_t(i)]; ++k) real.push_back(uint32_t(r.id));
  }
  if (here)  // (a ring match with a backstage room: the room's weapons have some of the mods' numbers)
    std::erase_if(mods, [&](const auto& m) {
      const Row& r = Rows()[size_t(m.second)];
      if (svr2011::PlayersWeaponHere(here, uint32_t(r.id))) return false;
      dropped += fmt::format("{}{} (its number is a backstage weapon's in this match)", dropped.empty() ? "" : ", ", r.name);
      return true;
    });
  std::sort(mods.begin(), mods.end());
  for (const auto& [key, i] : mods)
    for (int k = 0; k < want[size_t(i)]; ++k) real.push_back(uint32_t(Rows()[size_t(i)].id));
  const bool by_kind = real.size() > std::size(kGameNine);  // (each different one loaded once)
  auto fits = [&] {
    if (real.size() > size_t(kMaxTotal)) return false;
    const std::vector<uint32_t> loaded = by_kind ? KindsOf(real) : real;
    if (loaded.size() > size_t(kMaxKinds)) return false;
    int kb = 0, light = KbOf(87);
    for (uint32_t id : loaded) kb += KbOf(id), light = std::min(light, KbOf(id));
    const int makeup = loaded.size() < std::size(kGameNine) ? int(std::size(kGameNine) - loaded.size()) : 0;
    return kb + makeup * light <= kMatchKb;
  };
  while (!real.empty() && !fits()) {
    dropped += fmt::format("{}{}", dropped.empty() ? "" : ", ", NameOf(real.back()));
    real.pop_back();
  }
  for (int i = 0; i < RowCount(); ++i) {
    const int n = int(std::count(real.begin(), real.end(), uint32_t(Rows()[size_t(i)].id)));
    if (n) names += fmt::format("{}{} x{}", names.empty() ? "" : ", ", Rows()[size_t(i)].name, n);
  }
  // (past the nine: more load-list entries - ChooseExtremeWeapons)
  if (by_kind) {
    if (copies) *copies = real;
    real = KindsOf(real);
  }
  std::vector<uint32_t> more;
  if (real.size() > std::size(kGameNine)) {
    more.assign(real.begin() + std::ptrdiff_t(std::size(kGameNine)), real.end());
    real.resize(std::size(kGameNine));
  }
  if (extra) *extra = more;
  if (real_n) *real_n = real.size();
  // (the make-up: the lightest of the drink cup and the chosen ones - what fits() above counts. It took the lightest
  // CHOSEN one even when the cup was lighter: two 472 KB picks were counted at 1203 KB and loaded nine copies, 4.2 MB -
  // the weapons' heap spilled to the fallback memory; Extras, 22 Dec)
  uint32_t light = 87;
  for (uint32_t id : real)
    if (KbOf(id) < KbOf(light)) light = id;
  while (real.size() < std::size(kGameNine)) real.push_back(light);
  return real;
}

// While sub_8227B938 makes the match's weapons: the chosen ones still to make.
bool g_making = false;
std::vector<uint32_t> g_plan;
int g_mapped = 0, g_skipped = 0;
// The chosen weapons made for this match (for the stock under the ring); empty: the game's.
std::vector<uint32_t> g_made;
// More than nine chosen: the different ones past the nine that got a load-list entry, every different one loaded, and
// all the chosen weapons in rounds - one of each, then the second of each ... - as they lie on the wheel's pages
// (ChooseExtremeWeapons), so every different weapon is on the first pages. Empty g_rounds: nine or fewer.
std::vector<uint32_t> g_extra, g_loaded, g_rounds;
bool g_by_need = false;  // (this match: a chosen weapon is made when a search pulls it out)
struct Tally {
  int made = 0, reused = 0, none = 0, taken = 0, back = 0, most = 0, refused = 0;
} g_tally;
// The stock under the ring: *0x82E3C06C -> {s32 count, +4 models -> s32 model ids (what each place holds), +8
// entries -> s32 model ids (-1: taken)}, both filled alike (sub_822DF8D0), a heap object the game frees with its
// arrays at the match's end (sub_82B8E9B8). A search under the ring (sub_822E0170) takes a place still in +8 and
// pulls out the hidden weapon of ITS +4 model (sub_821D16B0) - so both arrays change together: with only +8 changed
// the search asked for the game's weapon that was never made (ours in its place) and came out empty-handed
// (2.1.6 report: chosen mod weapons never taken from under the ring). More chosen weapons than its places: they
// wait in a queue and take turns in the places (below) - the stock keeps its own size: a search's screen lists 8
// places, and a longer stock (2.1.6 before 30 Oct) let a CPU go searching with only the places past those left: it
// could pick none and searched for ever (a player's report: "locked up when the cpu was going to get a weapon").
constexpr uint32_t kUnderRing = 0x82E3C06C;
constexpr uint32_t kOurPlaces = 64;
uint32_t g_our_entries = 0, g_our_models = 0;  // (guest: ours, allocated once)
uint32_t g_lent_stock = 0, g_lent_entries = 0, g_lent_models = 0, g_lent_count = 0;  // the game's, while ours are in
// The chosen weapons waiting for a place, and per place the weapons taken out of it that may come back to it.
uint32_t g_turn_stock = 0;
std::deque<uint32_t> g_waiting;
std::vector<std::deque<uint32_t>> g_out_of;

// The wheel's pages: more chosen weapons than the stock's places - the stock is lent our arrays of 8 places (one
// page, what a search's screen shows and what a CPU picks from: sub_82828A50 takes the first 8), the other pages wait
// here. LB in a search turns to the next page (RB is the search's own cancel) (the person's controller +72: the buttons pressed this frame, from the
// lockstep pad word - the same frame on every peer); a page with nothing left is skipped. A weapon taken keeps its
// place on its page (the object's +1632, which the game gives back to sub_822DF8A8 when it returns: our place number
// over all pages); after a take the page is one with weapons left - when no other search is open, one by the match
// frame (the CPUs' searches find weapons of every page).
struct Page {
  uint32_t models[kPlaces], entries[kPlaces];
};
std::vector<Page> g_pages;
int g_page = 0;
uint32_t g_pulled = 0;           // (the weapon a search just pulled out: sub_821D16B0)
uint32_t g_searching = 0;        // (the search in sub_822E0170 now)
uint32_t g_search_ctl = 0;       // (test aid: the last searching person's controller)
std::map<uint32_t, uint32_t> g_searches;  // open searches -> the match frame last seen
std::atomic<int64_t> g_mark_until{0};
int64_t MarkMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
std::atomic<int> g_mark_page{0}, g_mark_pages{0};
// The names on the mark: the buttons that turn the page for the searching player (empty: arrows only).
std::mutex g_mark_mutex;
std::string g_mark_lb, g_mark_rb;  // (under g_mark_mutex)

// A pad input's name for a controller type (pad_map.h's labels are Xbox's).
std::string PadName(int input, svr2011::PadType type) {
  const std::string x = svr2011::PadInput(input).label;
  if (type != svr2011::PadType::kPlayStation) return x;
  static const std::pair<const char*, const char*> kPs[] = {
      {"A", "CROSS"}, {"B", "CIRCLE"}, {"X", "SQUARE"}, {"Y", "TRIANGLE"}, {"LB", "L1"},
      {"RB", "R1"},   {"LT", "L2"},    {"RT", "R2"},    {"BACK", "SELECT"}, {"START", "OPTIONS"}};
  for (const auto& [from, to] : kPs)
    if (x == from) return to;
  return x;
}
// A keyboard's key for a button: the first key of its keybind_* setting ("Q,I" -> Q; none: empty).
std::string BoundKey(const char* setting) {
  std::string v;
  try {
    v = rex::cvar::Query<std::string>(setting);
  } catch (...) {
    return {};
  }
  v = v.substr(0, v.find(','));
  while (!v.empty() && v.back() == ' ') v.pop_back();
  while (!v.empty() && v.front() == ' ') v.erase(0, 1);
  for (char& c : v) c = char(std::toupper(static_cast<unsigned char>(c)));
  return v;
}

// A weapon seen: shown and drawn (+476 / +492, as the game counts the ones out from under the ring, sub_8220DB58).
bool WeaponSeen(const uint8_t* base, uint32_t o) {
  return !Rd32(base + o + 2596) && Rd32(base + o + 476) && Rd32(base + o + 492);
}

// The match's end, more than nine weapons chosen: the wheel's places and the object table's slots counted - each place
// taken should be a weapon out (visible, its +1632 the place) and every other one back on its page.
void LogTally(const uint8_t* base) {
  if (!g_by_need || g_pages.empty()) return;
  int places = 0, taken = 0, free_slots = 0, visible = 0, out = 0, broken = 0;
  for (const auto& p : g_pages)
    for (int i = 0; i < kPlaces; ++i)
      if (p.models[i] != 0xFFFFFFFFu) ++places, taken += p.entries[i] == 0xFFFFFFFFu;
  for (uint32_t i = 0; i < kObjectSlots; ++i) {
    const uint32_t o = Rd32(base + kObjects + i * 4);
    if (!o) {
      ++free_slots;
      continue;
    }
    if (!WeaponSeen(base, o)) continue;
    ++visible, out += int32_t(Rd32(base + o + 1632)) >= 0, broken += Rd32(base + o + 2584) != 0;
  }
  REXLOG_INFO("[svr2011] weapons: the match's end - {} places on {} pages, {} taken now ({} taken in all, {} back); {} "
              "made for a search ({} in a hidden one's slot), {} searches empty-handed; {} weapons visible ({} from "
              "under the ring, {} broken; at most {} out as a search opened, {} searches refused), {} of {} slots free",
              places, g_pages.size(), taken, g_tally.taken,
              g_tally.back, g_tally.made, g_tally.reused, g_tally.none, visible, out, broken, g_tally.most,
              g_tally.refused, free_slots, kObjectSlots);
}

void GiveBackStock(uint8_t* base, uint32_t stock = 0) {
  if (!g_lent_stock) return;
  LogTally(base);
  if ((stock ? stock : Rd32(base + kUnderRing)) == g_lent_stock && Rd32(base + g_lent_stock + 8) == g_our_entries) {
    Wr32(base + g_lent_stock, g_lent_count);
    Wr32(base + g_lent_stock + 4, g_lent_models);
    Wr32(base + g_lent_stock + 8, g_lent_entries);
  }
  g_lent_stock = 0;
  g_pages.clear(), g_page = 0, g_searches.clear(), g_pulled = 0, g_search_ctl = 0;
}

bool Paging(uint32_t stock) { return stock && !g_pages.empty() && stock == g_lent_stock && stock == g_turn_stock; }
int Left(const Page& p) {
  int n = 0;
  for (uint32_t e : p.entries) n += e != 0xFFFFFFFFu;
  return n;
}
void SaveView(const uint8_t* base) {
  Page& p = g_pages[size_t(g_page)];
  for (uint32_t i = 0; i < uint32_t(kPlaces); ++i)
    p.models[i] = Rd32(base + g_our_models + i * 4), p.entries[i] = Rd32(base + g_our_entries + i * 4);
}
void LoadView(uint8_t* base, int page) {
  g_page = page;
  const Page& p = g_pages[size_t(page)];
  for (uint32_t i = 0; i < uint32_t(kPlaces); ++i)
    Wr32(base + g_our_models + i * 4, p.models[i]), Wr32(base + g_our_entries + i * 4, p.entries[i]);
}
// The next page with weapons left, by `dir` (1, -1) from `from` (none: `from`).
int NextPage(int from, int dir) {
  const int n = int(g_pages.size());
  for (int k = 1; k < n; ++k) {
    const int q = ((from + dir * k) % n + n) % n;
    if (Left(g_pages[size_t(q)])) return q;
  }
  return from;
}
// An open search pulling one out (+52): its place is read again when the pull ends - the page must not turn then.
bool SearchPulling(uint8_t* base) {
  const uint32_t frame = Rd32(base + 0x82E3CD0C);
  for (const auto& [s, f] : g_searches)
    if (f + 2 >= frame && Rd32(base + s + 52)) return true;
  return false;
}
bool OtherSearchOpen(uint8_t* base) {
  const uint32_t frame = Rd32(base + 0x82E3CD0C);
  for (const auto& [s, f] : g_searches)
    if (s != g_searching && f + 2 >= frame) return true;
  return false;
}


}  // namespace

REX_EXTERN(__imp__sub_823F8DE0);
namespace {
// A place's picture on the wheel: sub_823F8DE0(screen, place, weapon) looks the weapon up in the game's nine (0x82015890:
// chair, kendo stick, guitar, mop, sledgehammer, table, trash can, ladder, crutch) and shows the kendo stick for any
// other. One of the player's mods is asked for as its like= weapon - the kendo stick still where that isn't one of the
// nine. Only the screen's own byte (+5780 + place, read by its drawing alone): the weapon in the place stays the mod.
void ShowPlaceIcon(PPCContext& ctx, uint8_t* base) {
  const uint64_t weapon = ctx.r5.u64;
  const uint32_t id = ctx.r5.u32;
  svr2011::WeaponIconPlace(ctx.r3.u32, ctx.r4.u32, id);  // (its own picture, where it has one: weapon_icon.h)
  if (svr2011::ModWeapon(id) && !svr2011::RoomsOwnWeapon(id))
    for (const auto& m : svr2011::WeaponMods())
      if (!m.hctp && uint32_t(m.id) == id) {
        ctx.r5.u64 = uint32_t(m.like);
        break;
      }
  __imp__sub_823F8DE0(ctx, base);
  ctx.r5.u64 = weapon;
}

// The page turned: the open searches' screens show the new page's places (sub_823F8DE0: a place's icon; +5736 a
// word a place, 1: taken - what sub_822E0170 writes when a search opens).
void TurnPage(uint8_t* base, PPCContext& ctx, int page, const char* why) {
  if (page == g_page || page < 0 || page >= int(g_pages.size())) return;
  SaveView(base);
  const int was = g_page;
  LoadView(base, page);
  const uint32_t frame = Rd32(base + 0x82E3CD0C);
  for (const auto& [s, f] : g_searches) {
    const uint32_t ui = Rd32(base + s + 40);
    if (f + 2 < frame || !ui || !Rd32(base + s + 44)) continue;
    for (uint32_t i = 0; i < uint32_t(kPlaces); ++i) {
      PPCContext c = ctx;
      c.r3.u64 = ui, c.r4.u64 = i, c.r5.u64 = Rd32(base + g_our_models + i * 4);
      ShowPlaceIcon(c, base);
      Wr32(base + ui + 5736 + i * 4, Rd32(base + g_our_entries + i * 4) == 0xFFFFFFFFu ? 1 : 0);
    }
  }
  REXLOG_INFO("[svr2011] weapons: under the ring - page {} of {} ({}; was {}, {} left on it)", page + 1,
              g_pages.size(), why, was + 1, Left(g_pages[size_t(page)]));
}
}  // namespace

// (a search's screen opening: sub_822E0170 asks for its eight places)
REX_HOOK_RAW(sub_823F8DE0) { ShowPlaceIcon(ctx, base); }

// The stock under the ring is freed (the match's end): the game's own entries back in it first.
REX_EXTERN(__imp__sub_82B8E9B8);
REX_HOOK_RAW(sub_82B8E9B8) {
  GiveBackStock(base);
  __imp__sub_82B8E9B8(ctx, base);
}

// ... and its arrays (+4, +8: the entries) freed with the game's heap: sub_822DFCE0(stock). Quitting a match frees
// it from the world update (sub_822FA930) before sub_82B8E9B8 - with our entries still in, the game freed our
// system-heap array: a crash or a black screen after QUIT MATCH (a player's report, 23 Oct).
REX_EXTERN(__imp__sub_822DFCE0);
REX_HOOK_RAW(sub_822DFCE0) {
  GiveBackStock(base, ctx.r3.u32);
  __imp__sub_822DFCE0(ctx, base);
}

// The chosen weapons beyond the stock's places take turns in them. A weapon taken from place i (sub_822DF890(stock,
// i): its entry -1, its model returned) leaves the place to the next one waiting (both arrays); a weapon coming back
// to place i (sub_822DF8A8(stock, i): the entry back to the place's model when it is -1) finds it filled by then
// and waits in turn instead - its hidden object is pulled out when its turn comes.
REX_EXTERN(__imp__sub_822DF890);
REX_HOOK_RAW(sub_822DF890) {
  const uint32_t stock = ctx.r3.u32, i = ctx.r4.u32;
  const uint32_t models = stock ? Rd32(base + stock + 4) : 0;
  const uint32_t taken = models && i < 64 ? Rd32(base + models + i * 4) : 0;
  if (Paging(stock) && i < uint32_t(kPlaces)) {
    const uint32_t place = uint32_t(g_page * kPlaces) + i;
    ++g_tally.taken;
    __imp__sub_822DF890(ctx, base);
    SaveView(base);
    // (the weapon pulled out keeps the place it came from over all pages: its +1632, set to `i` by the taker)
    if (g_pulled && Rd32(base + g_pulled + 1632) == i) Wr32(base + g_pulled + 1632, place);
    g_pulled = 0;
    REXLOG_INFO("[svr2011] weapons: under the ring - page {} place {}: {} taken", g_page + 1, i, int32_t(taken));
    if (!OtherSearchOpen(base)) {  // (the next search's page: one with weapons left, by the match frame)
      std::vector<int> left;
      for (int q = 0; q < int(g_pages.size()); ++q)
        if (Left(g_pages[size_t(q)])) left.push_back(q);
      if (!left.empty()) TurnPage(base, ctx, left[Rd32(base + 0x82E3CD0C) % left.size()], "after a take");
    }  // (another search open: the page stays - its wheel shows what it picks from; an empty page turns when it ends)
    return;
  }
  __imp__sub_822DF890(ctx, base);
  if (stock != g_turn_stock || !stock || i >= g_out_of.size()) return;
  g_out_of[i].push_back(taken);
  if (g_waiting.empty()) return;
  const uint32_t next = g_waiting.front();
  g_waiting.pop_front();
  Wr32(base + models + i * 4, next);
  Wr32(base + Rd32(base + stock + 8) + i * 4, next);
  REXLOG_INFO("[svr2011] weapons: under the ring - place {}: {} taken, {} in its place", i, int32_t(taken), next);
}
REX_EXTERN(__imp__sub_822DF8A8);
REX_HOOK_RAW(sub_822DF8A8) {
  const uint32_t stock = ctx.r3.u32, i = ctx.r4.u32;
  if (Paging(stock)) {  // (`i`: the place over all pages - the take above)
    const uint32_t page = i / uint32_t(kPlaces), at = i % uint32_t(kPlaces);
    if (page >= g_pages.size()) return;
    if (g_by_need)  // (given back once: a broken one fading out kept its place's number and could give it back again,
      for (uint32_t k = 0; k < kObjectSlots; ++k)  // with another weapon taken from there by then)
        if (const uint32_t o = Rd32(base + kObjects + k * 4); o && Rd32(base + o + 1632) == i) Wr32(base + o + 1632, ~0u);
    g_tally.back += g_pages[page].entries[at] == 0xFFFFFFFFu;
    if (int(page) == g_page) {
      ctx.r4.u64 = at;
      __imp__sub_822DF8A8(ctx, base);
      SaveView(base);
    } else if (Page& p = g_pages[page]; p.entries[at] == 0xFFFFFFFFu) {
      p.entries[at] = p.models[at];
    }
    REXLOG_INFO("[svr2011] weapons: under the ring - {} back on page {} place {}", int32_t(g_pages[page].models[at]),
                page + 1, at);
    if (!Left(g_pages[size_t(g_page)]) && !OtherSearchOpen(base)) TurnPage(base, ctx, int(page), "a weapon back");
    return;
  }
  if (stock == g_turn_stock && stock && i < g_out_of.size() && !g_out_of[i].empty()) {
    const uint32_t entries = Rd32(base + stock + 8);
    if (entries && Rd32(base + entries + i * 4) != 0xFFFFFFFFu) {  // (the place is filled: back in the queue)
      const uint32_t back = g_out_of[i].front();
      g_out_of[i].pop_front();
      g_waiting.push_back(back);
      REXLOG_INFO("[svr2011] weapons: under the ring - {} back, waiting (place {} has {})", int32_t(back), i,
                  int32_t(Rd32(base + entries + i * 4)));
      return;
    }
    // (the place is empty: the weapon back is its own again - the game puts the place's model in the entry)
    Wr32(base + Rd32(base + stock + 4) + i * 4, g_out_of[i].front());
    g_out_of[i].pop_front();
  }
  __imp__sub_822DF8A8(ctx, base);
}

// Every weapon made is also entered in two lists of fixed size, and the game never looks whether they have room:
//  - the action list ("ACTL", *0x82E3CDAC, made by sub_823AC650, 304 bytes): +72 how many, 48 entries from +76; then a
//    second list, its count at +268, 8 entries from +272 - to the block's end. sub_823ACC90 adds one.
//  - the collision list ("RCTL", made by sub_821E6440, 336 bytes): +72 how many, 64 entries from +76, to +332.
//    sub_821E6918 adds one; sub_821E70C0 tries every pair of it once a frame.
// One entry too many was written over what follows: weapons-100's test with all 72 object slots taken had the 65th and
// on over the first weapon object, right behind the collision list - its vtable a pointer into another weapon, the
// crash at lr 821D22C0. Nothing is added past the end now (said once a match): that one has no collision / action.
// Counted only while the list lives: noted when its constructor has run, forgotten as its destructor starts
// (sub_823AC4A8 / sub_821E4990 - the game's own *0x82E3CDAC keeps pointing at the freed one), and only with its own
// vtable. No list: 0, nothing left out. (One left out does no harm when it's removed: sub_8226E2D8, both lists' remover,
// writes the count back as it was when it doesn't find it.)
constexpr uint32_t kActionMax = 48, kCollisionMax = 64, kActionVtable = 0x82012D78, kCollisionVtable = 0x82004030;
std::atomic<uint32_t> g_action_list{0}, g_collision_list{0};  // (guest: the list objects)
uint32_t ListCount(const uint8_t* base, uint32_t list, uint32_t vtable) {
  return list && Rd32(base + list) == vtable ? Rd32(base + list + 72) : 0;
}
uint32_t ActionCount(const uint8_t* base) { return ListCount(base, g_action_list.load(), kActionVtable); }
uint32_t CollisionCount(const uint8_t* base) { return ListCount(base, g_collision_list.load(), kCollisionVtable); }
bool ListFull(const uint8_t* base, const char* name, uint32_t count, uint32_t max, std::atomic<uint32_t>& told) {
  if (count < max) return false;
  const uint32_t match = Rd32(base + 0x82EDEB48);
  if (told.exchange(match) != match)
    REXLOG_ERROR("[svr2011] weapons: the match's {} list is full ({} of {}) - one more left out of it; the game wrote "
                 "past its end", name, count, max);
  return true;
}
// Room for one more weapon, with `spare` places of each kind left over: object slots and both lists. The same on every
// peer (the match's own objects); heap 38's free bytes are not (mods, platform) - and a full heap 38 takes the fallback.
std::atomic<uint8_t*> g_lists_base{nullptr};
bool WeaponFits(const uint8_t* base, uint32_t spare) {
  uint32_t used = 0;
  for (uint32_t i = 0; i < kObjectSlots; ++i) used += Rd32(base + kObjects + i * 4) != 0;
  return used + spare < kObjectSlots && CollisionCount(base) + spare < kCollisionMax && ActionCount(base) + spare < kActionMax;
}
// Test aid SVR2011_TEST_LIST_LOG=1: each new highest count of a list in a match (any match, no chosen weapons needed).
void NoteListPeak(const uint8_t* base, const char* name, uint32_t count, uint32_t max, std::atomic<uint64_t>& peak) {
  static const bool on = std::getenv("SVR2011_TEST_LIST_LOG") != nullptr;
  if (!on) return;
  const uint64_t match = Rd32(base + 0x82EDEB48), was = peak.load();
  if ((was >> 32) == match && uint32_t(was) >= count) return;
  peak = match << 32 | count;
  REXLOG_INFO("[svr2011] weapons: test - the {} list's highest so far: {} of {} (match {}, frame {})", name, count, max, match,
              Rd32(base + 0x82E3CD0C));
}
REX_EXTERN(__imp__sub_821E6440);
REX_HOOK_RAW(sub_821E6440) {
  const uint32_t list = ctx.r3.u32;
  __imp__sub_821E6440(ctx, base);
  g_collision_list = list;
  g_lists_base = base;
}
REX_EXTERN(__imp__sub_821E4990);
REX_HOOK_RAW(sub_821E4990) {
  uint32_t list = ctx.r3.u32;
  g_collision_list.compare_exchange_strong(list, 0);
  __imp__sub_821E4990(ctx, base);
}
REX_EXTERN(__imp__sub_823AC650);
REX_HOOK_RAW(sub_823AC650) {
  const uint32_t list = ctx.r3.u32;
  __imp__sub_823AC650(ctx, base);
  g_action_list = list;
}
REX_EXTERN(__imp__sub_823AC4A8);
REX_HOOK_RAW(sub_823AC4A8) {
  uint32_t list = ctx.r3.u32;
  g_action_list.compare_exchange_strong(list, 0);
  __imp__sub_823AC4A8(ctx, base);
}
REX_EXTERN(__imp__sub_821E6918);
REX_HOOK_RAW(sub_821E6918) {
  static std::atomic<uint32_t> told{0xFFFFFFFFu};
  if (ListFull(base, "collision", CollisionCount(base), kCollisionMax, told)) return;
  __imp__sub_821E6918(ctx, base);
  static std::atomic<uint64_t> peak{~0ull};
  NoteListPeak(base, "collision", CollisionCount(base), kCollisionMax, peak);
}
REX_EXTERN(__imp__sub_823ACC90);
REX_HOOK_RAW(sub_823ACC90) {
  static std::atomic<uint32_t> told{0xFFFFFFFFu};
  if (ListFull(base, "action", ActionCount(base), kActionMax, told)) return;
  __imp__sub_823ACC90(ctx, base);
  static std::atomic<uint64_t> peak{~0ull};
  NoteListPeak(base, "action", ActionCount(base), kActionMax, peak);
}

// A weapon put down (sub_821D2070(slot, position, rotation, model, ...)): made, then stored in the object table
// (0x82DE0220, 72 slots) at `slot` - any free one when it is -1, as every caller passes. With all 72 taken the search
// found none and the store went to slot -1 (0x82DE021C, the word before the table); a slot outside 0-71 would write
// past it, over the globals that follow (+0x350 the frame manager's pointer ...). Such a weapon is left out now (no
// object made - every caller copes with the 0, as when the maker fails), said once a match. (Looked at for report
// 7c294c, a draw-pass crash on a system entry of 7 - not its cause: no caller passes a slot past the table.)
REX_EXTERN(__imp__sub_821D2070);
REX_HOOK_RAW(sub_821D2070) {
  const int32_t slot = ctx.r3.s32;
  bool full = false;
  if (slot == -1) {
    full = true;
    for (uint32_t i = 0; i < kObjectSlots && full; ++i) full = Rd32(base + kObjects + i * 4) != 0;
  }
  const bool lists_full = !full && !WeaponFits(base, 0);  // (never a weapon without its collision or action)
  if (full || lists_full || slot < -1 || slot >= int32_t(kObjectSlots)) {
    static std::atomic<uint32_t> told_match{0xFFFFFFFFu};
    const uint32_t match = Rd32(base + 0x82EDEB48);
    if (told_match.exchange(match) != match)
      REXLOG_ERROR("[svr2011] weapons: a weapon put down {} - left out (model {}, the object table has {} slots; "
                   "past them it wrote over the game's globals)",
                   full ? "with every slot taken" : lists_full ? "with the match's lists full"
                        : fmt::format("for slot {}", slot), ctx.r7.s32, kObjectSlots);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_821D2070(ctx, base);
}

// The weapon maker (sub_821CF178(-1, model, 0, 0) -> the object): while the
// match's weapons are made, each of the game's Extreme Rules nine becomes the
// next chosen weapon (none left: not made).
REX_EXTERN(__imp__sub_821CF178);
REX_EXTERN(__imp__sub_821CDBA0);
REX_EXTERN(__imp__sub_821CECB0);
REX_EXTERN(__imp__sub_821CD8A0);
namespace {
// The weapons' heap (38), its free bytes and the biggest free block, for the test aids' lines: the game's heap table
// (*0x82EC5F48, 36 bytes a heap: start, end); a block's 16-byte header: +0 where it ends (16-byte units from the
// start, the low 28 bits), +8 the next free block; the start's own +8 the first free one (sub_8269A8D8 walks it so).
std::string WeaponRoom(const uint8_t* base) {
  int used = 0;
  for (uint32_t i = 0; i < kObjectSlots; ++i) used += Rd32(base + kObjects + i * 4) != 0;
  const uint32_t table = Rd32(base + 0x82EC5F48);
  const std::string lists = fmt::format("{} of {} slots used, collision list {} of {}, action list {} of {}", used, kObjectSlots,
                                        CollisionCount(base), kCollisionMax, ActionCount(base), kActionMax);
  if (!table) return lists;
  const uint32_t start = Rd32(base + table + 38 * 36), end = Rd32(base + table + 38 * 36 + 4), units = (end - start) >> 4;
  uint64_t free = 0;
  uint32_t big = 0, blocks = 0;
  for (uint32_t at = Rd32(base + start + 8); at && at < units && blocks < 20000; ++blocks) {
    const uint32_t to = Rd32(base + start + at * 16) & 0x0FFFFFFF, next = Rd32(base + start + at * 16 + 8);
    if (to <= at || to > units) break;
    free += (to - at) * 16u, big = std::max(big, (to - at) * 16u);
    if (next <= at) break;
    at = next;
  }
  return fmt::format("{}, heap 38 ({:08X}-{:08X}) {} KB free in {} blocks, the biggest {} KB", lists, start, end, free / 1024,
                     blocks, big / 1024);
}
}  // namespace
REX_HOOK_RAW(sub_821CF178) {
  const uint32_t lr = uint32_t(ctx.lr);
  if (g_making && lr >= kMakerFirst && lr < kMakerEnd &&
      std::find(std::begin(kGameNine), std::end(kGameNine), ctx.r4.u32) != std::end(kGameNine)) {
    if (g_plan.empty()) {
      ++g_skipped;
      ctx.r3.u64 = 0;
      return;
    }
    ctx.r4.u64 = g_plan.front();
    if (size_t(g_mapped) < g_real) g_made.push_back(g_plan.front());  // (the make-up ones stay hidden)
    g_plan.erase(g_plan.begin());
    ++g_mapped;
  }
  const uint32_t model_in = ctx.r4.u32;
  __imp__sub_821CF178(ctx, base);
  // (test aid SVR2011_TEST_MAKER_LOG=1: every object made - model, caller, the object)
  if (static const bool maker_log = std::getenv("SVR2011_TEST_MAKER_LOG") != nullptr; maker_log)
    REXLOG_INFO("weapon maker: model {} by {:08X} -> {:08X}, frame {} - {}", int32_t(model_in), lr, ctx.r3.u32,
                Rd32(base + 0x82E3CD0C), WeaponRoom(base));
  if (lr == 0x821986D8)  // (the ladder prize - below)
    REXLOG_INFO("[svr2011] ladder prize: model {} made ({:08X})", int32_t(model_in), ctx.r3.u32);
}

// The ladder matches' prize, for reports (2.1.7 report 67f402: Money in the Bank with an invisible briefcase - no
// briefcase object made at all; not reproduced here). The match's parts (sub_822B2DA8, each one named:
// sub_822B2AC8(part, name)) include the prize rig by the live settings' +69 (2: /STG/LADM, the briefcase's - Money
// in the Bank; 3: /STG/LADC; 1: /STG/LADU, in no pac), read from bgEtc.pac. The prize manager (sub_8223C7D8, at
// 0x82E3BC30) then makes the prize, sub_8223B798: over the rig's node list (*0x82E3BF34: nodes at +76, count at
// +164), node 1 gets the briefcase (model 23, sub_821986C0 -> the maker above, lr 821986D8) - fewer than 2 nodes: no
// briefcase. Logged: the rig part, the node count, the prize made.
REX_EXTERN(__imp__sub_822B2AC8);
REX_HOOK_RAW(sub_822B2AC8) {
  const uint32_t name = ctx.r4.u32;
  __imp__sub_822B2AC8(ctx, base);
  const char* n = name ? reinterpret_cast<const char*>(base + name) : "";
  if (std::strncmp(n, "/STG/LAD", 8) == 0)
    REXLOG_INFO("[svr2011] ladder prize: rig {} (live settings +50 {} +69 {})", n, base[kLiveSettings + 50],
                base[kLiveSettings + 69]);
}

// A title ladder match hangs the title's own belt: bgEtc.pac's STGL/<title>, 0000-0013, the number asked of the match
// (sub_828B9558) at one place (lr 822B30A4). A new title (32 up, title_new.h) has no such file: it gets the one of the
// belt it was built on (belt=), else the WWE title's. Only this file's number: the match's title stays what it is.
// A title whose belt a mod changed, and a new title with an own belt: the file made from it (belt_hang.h).
// SVR2011_TEST_PRIZE_FALLBACK=0: as without this.
REX_EXTERN(__imp__sub_828B9558);
REX_HOOK_RAW(sub_828B9558) {
  const bool prize = uint32_t(ctx.lr) == 0x822B30A4;
  __imp__sub_828B9558(ctx, base);
  if (!prize) return;
  const uint32_t title = ctx.r3.u32;
  uint32_t file = title;
  if (const int own = svr2011::HangingBeltFile(int(title)); own >= 0) {
    ctx.r3.u64 = file = uint32_t(own);
  } else if (title > 13) {
    static const char* const off = std::getenv("SVR2011_TEST_PRIZE_FALLBACK");
    const int of = svr2011::NewTitleBeltOf(int(title));
    if (!off || *off != '0') ctx.r3.u64 = file = of >= 0 && of <= 13 ? uint32_t(of) : 0;
  }
  REXLOG_INFO("[svr2011] ladder prize: title {} at stake, the belt file STGL/{:04}", title, file);
}

REX_EXTERN(__imp__sub_8223B798);
REX_HOOK_RAW(sub_8223B798) {
  const uint32_t list = Rd32(base + 0x82E3BF34);
  const int32_t nodes = list ? int32_t(Rd32(base + list + 164)) : -1;
  if (nodes < 2)
    REXLOG_WARN("[svr2011] ladder prize: the rig has {} nodes - no briefcase (list {:08X})", nodes, list);
  else
    REXLOG_INFO("[svr2011] ladder prize: the rig has {} nodes", nodes);
  __imp__sub_8223B798(ctx, base);
}

namespace svr2011 {

void ExtremeWeaponsMaking(uint8_t* base, bool begin, PPCContext& ctx) {
  if (begin) {
    GiveBackStock(base);  // (a new match: none of ours left in the game's stock)
    g_turn_stock = 0, g_waiting.clear(), g_out_of.clear();
    g_making = false;
    g_by_need = false, g_tally = {};
    g_made.clear();
    Counts want;
    const char* whose;
    if (!base[kLiveSettings + kExtremeOption] || !WantedSet(want, whose)) return;
    if (g_nine.size() != std::size(kGameNine)) return;
    g_plan = g_nine;
    g_made.clear();
    g_mapped = g_skipped = 0;
    g_making = true;
    return;
  }
  if (!g_making) return;
  g_making = false;
  if (More().make && g_more_added > 0) {  // (test aid: one weapon made from each added entry)
    int made = 0, failed = 0;
    for (int k = 0; k < g_more_added; ++k) {
      PPCContext c = ctx;
      c.r3.s64 = -1, c.r4.u64 = More().model, c.r5.u64 = 0, c.r6.u64 = 0;
      __imp__sub_821CF178(c, base);
      (c.r3.u32 ? made : failed) += 1;
    }
    int used = 0;
    for (uint32_t i = 0; i < kObjectSlots; ++i) used += Rd32(base + kObjects + i * 4) != 0;
    REXLOG_WARN("[svr2011] weapons: test - {} more weapons made, {} failed; the object table {} of {} slots used", made,
                failed, used, kObjectSlots);
  }
  // (more than nine chosen: the wheel holds every one of them, made when a search pulls it out - MakeForSearch)
  if (!g_rounds.empty()) {
    g_made = g_rounds;
    g_by_need = true;
    int used = 0;
    for (uint32_t i = 0; i < kObjectSlots; ++i) used += Rd32(base + kObjects + i * 4) != 0;
    REXLOG_INFO("[svr2011] weapons: {} chosen weapons of {} different ones, made as they are pulled out (the object "
                "table {} of {} slots used)", g_rounds.size(), g_loaded.size(), used, kObjectSlots);
  }
  if (g_mapped != int(std::size(kGameNine)) || g_skipped)
    REXLOG_WARN("[svr2011] weapons: the game made {} of its Extreme Rules weapons (nine expected; {} not made)",
                g_mapped + g_skipped, g_skipped);
  REXLOG_INFO("[svr2011] weapons: the match's Extreme Rules weapons made - {} chosen, {} make-up ones (hidden)",
              std::min<size_t>(size_t(g_mapped), g_real), g_mapped > int(g_real) ? g_mapped - int(g_real) : 0);
  g_plan.clear();
}

bool ManyWeaponsChosen(const uint8_t* base) { return base[kLiveSettings + kExtremeOption] && !g_rounds.empty(); }

int ExtremeWeaponsPlacedModel(int i, int model) {
  // (WEAPONS EVERYWHERE's table, ladder, trash can and guitar lying about: the chosen ones, by the record's place.
  // The list is written twice - as the weapons are made, sub_8227B938, and as they are put in place, sub_8227D130,
  // which puts each record on the next object made only if its model is the record's - so both must give the same
  // models. A turn counter did not (its reset needed record 0 to be one of these, and it is a chair in every list):
  // with OPTIONS -> WEAPONS picks, the made and placed models differed and no weapon of the list was put down -
  // HELL IN A CELL: TABLES & LADDERS with no tables or ladders, report 59e547)
  if (!g_making && g_real && i >= 0 && (model == 5 || model == 11 || model == 63 || model == 89))
    return int(g_nine[size_t(i) % g_real]);
  return model;
}

void ExtremeWeaponsPlaced(uint8_t* base, rex::memory::Memory* memory) {
  {  // (for reports, every match: its weapons and prizes as placed - slot:model@x,y,z; a ladder match's prize hangs high)
    std::string s;
    for (uint32_t i = 0; i < kObjectSlots; ++i) {
      const uint32_t o = Rd32(base + kObjects + i * 4);
      if (!o) continue;
      float p[3];
      for (int k = 0; k < 3; ++k) {
        const uint32_t v = Rd32(base + o + 288 + uint32_t(k) * 4);
        std::memcpy(&p[k], &v, 4);
      }
      s += fmt::format(" {}:{}@{:.0f},{:.0f},{:.0f}", i, Rd32(base + o + 80), p[0], p[1], p[2]);
    }
    REXLOG_INFO("[svr2011] weapons: placed -{}", s);
  }
  if (g_made.empty()) return;
  const uint32_t stock = Rd32(base + kUnderRing);
  if (!stock) return;
  const int32_t n = int32_t(Rd32(base + stock));
  const uint32_t models = Rd32(base + stock + 4), entries = Rd32(base + stock + 8);
  if (n <= 0 || n > 64 || !entries || !models) return;
  // The game's nine in it (by model id) become the chosen ones made, in turn; the chosen ones left over take the
  // places of the game's beyond them (none: -1, as a weapon already taken).
  size_t next = 0;
  int changed = 0;
  std::string was, now;
  for (int32_t i = 0; i < n; ++i) {
    uint8_t* e = base + entries + uint32_t(i) * 4;
    const uint32_t model = Rd32(e);
    was += fmt::format(" {}", int32_t(model));
    if (std::find(std::begin(kGameNine), std::end(kGameNine), model) != std::end(kGameNine)) {
      Wr32(e, next < g_made.size() ? g_made[next++] : 0xFFFFFFFFu);
      Wr32(base + models + uint32_t(i) * 4, Rd32(e));  // (what the place holds: the search pulls this one out)
      ++changed;
    }
    now += fmt::format(" {}", int32_t(Rd32(e)));
  }
  // (the chosen ones left over wait their turn: a place whose weapon is taken gets the next one - TakeTurns below)
  g_turn_stock = stock;
  g_waiting.assign(g_made.begin() + std::ptrdiff_t(std::min(next, g_made.size())), g_made.end());
  g_out_of.assign(size_t(n), {});
  // ... or, with a stock of 8 places or fewer, pages of the wheel: page 1 the stock as it is now, then the ones
  // left over 8 a page; the stock lent our arrays of 8 (given back at its end: GiveBackStock).
  if (!g_waiting.empty() && n <= kPlaces && memory) {
    if (!g_our_entries) g_our_entries = memory->SystemHeapAlloc(kOurPlaces * 4);
    if (!g_our_models) g_our_models = memory->SystemHeapAlloc(kOurPlaces * 4);
    if (g_our_entries && g_our_models) {
      Page p0;
      for (uint32_t i = 0; i < uint32_t(kPlaces); ++i) {
        const bool in = int32_t(i) < n;
        p0.models[i] = in ? Rd32(base + models + i * 4) : 0xFFFFFFFFu;
        p0.entries[i] = in ? Rd32(base + entries + i * 4) : 0xFFFFFFFFu;
      }
      g_pages.assign(1, p0);
      for (size_t k = 0; k < g_waiting.size(); k += size_t(kPlaces)) {
        Page p;
        for (size_t i = 0; i < size_t(kPlaces); ++i)
          p.models[i] = p.entries[i] = k + i < g_waiting.size() ? g_waiting[k + i] : 0xFFFFFFFFu;
        g_pages.push_back(p);
      }
      g_lent_stock = stock, g_lent_count = uint32_t(n), g_lent_models = models, g_lent_entries = entries;
      Wr32(base + stock, uint32_t(kPlaces));
      Wr32(base + stock + 4, g_our_models);
      Wr32(base + stock + 8, g_our_entries);
      // (test aid SVR2011_TEST_WHEEL_DRAIN=<n>: all but the last n weapons of the pages taken from the start - the
      // 30 Oct case: every weapon taken, then more searches)
      if (const char* d = std::getenv("SVR2011_TEST_WHEEL_DRAIN")) {
        int keep = std::atoi(d);
        for (size_t q = g_pages.size(); q-- > 0;)
          for (int i = kPlaces; i-- > 0;)
            if (g_pages[q].entries[i] != 0xFFFFFFFFu && keep-- <= 0) g_pages[q].entries[i] = 0xFFFFFFFFu;
        REXLOG_WARN("[svr2011] weapons: test - the pages drained, {} weapons left", std::atoi(d));
      }
      LoadView(base, 0);
      g_waiting.clear();
      g_searches.clear(), g_pulled = 0;
      std::string pages;
      for (const Page& p : g_pages) {
        pages += " |";
        for (const uint32_t m : p.models) pages += fmt::format(" {}", int32_t(m));
      }
      REXLOG_INFO("[svr2011] weapons: under the ring ({} places):{} ->{} ({} pages:{})", n, was, now, g_pages.size(),
                  pages);
      return;
    }
  }
  std::string waiting;
  for (const uint32_t m : g_waiting) waiting += fmt::format(" {}", m);
  REXLOG_INFO("[svr2011] weapons: under the ring ({} places):{} ->{}{}", n, was, now,
              g_waiting.empty() ? std::string() : fmt::format(" (waiting for a place:{})", waiting));
}

void ChooseExtremeWeapons(uint8_t* base, uint32_t list) {
  g_nine.clear(), g_real = 0;
  g_extra.clear(), g_loaded.clear(), g_rounds.clear();
  if (!list) return;
  Counts want;
  const char* whose;
  if (!WantedSet(want, whose)) {
    if (P2PMatchLobby().in) REXLOG_INFO("[svr2011] weapons: online - the game's Extreme Rules weapons");
    return;
  }
  // The game's nine, in its order, are a run in the list: the chosen nine in their places.
  uint8_t* l = base + list;
  const uint32_t n = std::min(Rd32(l), kListCount);
  std::vector<uint32_t> ids(n);
  for (uint32_t i = 0; i < n; ++i) ids[i] = Rd32(l + 4 + 4 * i);
  const auto run = std::search(ids.begin(), ids.end(), std::begin(kGameNine), std::end(kGameNine));
  if (run == ids.end()) {
    REXLOG_WARN("[svr2011] weapons: the Extreme Rules weapons not found in the match's list ({} ids) - the game's kept", n);
    return;
  }
  std::string names, dropped;
  size_t real = 0;
  std::vector<uint32_t> extra, copies;
  const std::vector<uint32_t> nine = NineOf(want, names, dropped, &real, &extra, &copies, base);
  if (real == 0) {  // (no weapon of the choice fits / is here: the game's own - never nine hidden make-up ones)
    REXLOG_WARN("[svr2011] weapons: Extreme Rules weapons, {} choice has none that can be made here{} - the game's own",
                whose, dropped.empty() ? "" : " (left out: " + dropped + ")");
    return;
  }
  g_real = real;
  const uint32_t at = uint32_t(run - ids.begin());
  for (size_t k = 0; k < nine.size(); ++k) Wr32(l + 4 + 4 * (at + uint32_t(k)), nine[k]);
  g_nine = nine;
  // (the chosen ones past the nine: more entries at the list's end, within kListRoom - the rest left out)
  {
    uint32_t count = Rd32(l);
    std::string no_room;
    for (const uint32_t m : extra) {
      if (count >= kListRoom || count >= kListCount) {
        no_room += fmt::format("{}{}", no_room.empty() ? "" : ", ", NameOf(m));
        continue;
      }
      Wr32(l + 4 + 4 * count++, m);
      g_extra.push_back(m);
    }
    Wr32(l, count);
    if (!no_room.empty())
      REXLOG_WARN("[svr2011] weapons: left out - {} (no room in this match: its list holds {} of {} entries)", no_room,
                  count, kListRoom);
  }
  if (!copies.empty()) {
    g_loaded.assign(nine.begin(), nine.begin() + std::ptrdiff_t(real));
    g_loaded.insert(g_loaded.end(), g_extra.begin(), g_extra.end());
    for (int round = 1; round <= kMaxEach; ++round)
      for (const uint32_t m : g_loaded)
        if (std::count(copies.begin(), copies.end(), m) >= round) g_rounds.push_back(m);
  }
  {
    std::vector<uint32_t> all(nine.begin(), nine.begin() + std::ptrdiff_t(real));
    all.insert(all.end(), g_extra.begin(), g_extra.end());
    LoadWeaponIcons(all);
  }
  REXLOG_INFO("[svr2011] weapons: the match's load list - {} entries ({} at most with weapons past the nine; {} of "
              "them past the nine)", Rd32(l), kListRoom, g_extra.size());
  g_more_added = 0;
  if (More().n > 0) {  // (test aid: n more entries at the list's end)
    uint32_t count = Rd32(l);
    while (g_more_added < More().n && count < kListCount) Wr32(l + 4 + 4 * count++, More().model), ++g_more_added;
    Wr32(l, count);
    REXLOG_WARN("[svr2011] weapons: test - {} more load-list entries of model {} ({} in the list)", g_more_added,
                More().model, count);
  }
  if (!dropped.empty())
    REXLOG_WARN("[svr2011] weapons: left out - {} (no room: {} weapons, {} KB in a match)", dropped, kMaxTotal, kMatchKb);
  REXLOG_INFO("[svr2011] weapons: Extreme Rules weapons, {} choice: {}", whose, names.empty() ? "none" : names);
}

}  // namespace svr2011

// ---------------------------------------------------------------------------
// The page (the BACKGROUNDS page's look).

namespace {

rex::input::InputSystem* g_input = nullptr;
ImFont* g_menu_font = nullptr;
ImFont* g_title_font = nullptr;
std::atomic<bool> g_open_requested{false};
std::atomic<bool> g_open{false};
std::atomic<bool> g_wait_release{false};

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* text) {
  dl->AddText(font ? font : ImGui::GetFont(), size, at, colour, text);
}
ImVec2 TextSize(ImFont* font, float size, const char* text) {
  return (font ? font : ImGui::GetFont())->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
}

float Hint(ImDrawList* dl, float x, float cy, float s, const char* button, ImU32 colour, const char* label) {
  const float r = 13 * s;
  dl->AddCircleFilled(ImVec2(x + r, cy), r, colour, 24);
  const float gs = 16 * s;
  const ImVec2 gz = TextSize(g_menu_font, gs, button);
  Text(dl, g_menu_font, gs, ImVec2(x + r - gz.x * 0.5f, cy - gz.y * 0.5f), IM_COL32(255, 255, 255, 255), button);
  const float ls = 18 * s;
  const ImVec2 lz = TextSize(g_menu_font, ls, label);
  Text(dl, g_menu_font, ls, ImVec2(x + r * 2 + 8 * s, cy - lz.y * 0.5f), IM_COL32(230, 230, 235, 255), label);
  return x + r * 2 + 8 * s + lz.x + 26 * s;
}

class WeaponsPage final : public rex::ui::ImGuiDialog {
 public:
  explicit WeaponsPage(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  uint16_t PadButtons();
  void Change(int i, int by, bool wrap = false);
  void GameSetBack();

  int sel_ = 0, top_ = 0;
  uint16_t prev_buttons_ = 0;
  bool wait_release_ = false;
  Clock::time_point repeat_at_{}, opened_at_{};
};

uint16_t WeaponsPage::PadButtons() {
  using namespace rex::input;
  X_INPUT_STATE s = {};
  if (!g_input || !g_input->HeldState(0, &s)) return 0;
  uint16_t b = s.gamepad.buttons;
  constexpr int kDead = 16000;
  if (s.gamepad.thumb_ly > kDead) b |= X_INPUT_GAMEPAD_DPAD_UP;
  if (s.gamepad.thumb_ly < -kDead) b |= X_INPUT_GAMEPAD_DPAD_DOWN;
  if (s.gamepad.thumb_lx > kDead) b |= X_INPUT_GAMEPAD_DPAD_RIGHT;
  if (s.gamepad.thumb_lx < -kDead) b |= X_INPUT_GAMEPAD_DPAD_LEFT;
  return b;
}

int KindsIn(const Counts& c) { return int(std::count_if(c.begin(), c.end(), [](int n) { return n > 0; })); }

// One more (by +1; wrap, for A: the most -> 0) or one less.
void WeaponsPage::Change(int i, int by, bool wrap) {
  {
    std::lock_guard lock(g_mutex);
    int& c = g_count[size_t(i)];
    if (by > 0) {
      const int next = c >= kMaxEach ? (wrap ? 0 : c) : c + 1;
      if (next == c || (next > c && Total(g_count) >= kMaxTotal)) return;
      if (!c && KindsIn(g_count) >= kMaxKinds) return;
      c = next;
    } else {
      c = std::max(0, c - 1);
    }
  }
  SaveSettings();
}

void WeaponsPage::GameSetBack() {
  {
    std::lock_guard lock(g_mutex);
    g_count = GameSet();
  }
  SaveSettings();
}

void WeaponsPage::OnDraw(ImGuiIO& io) {
  using namespace rex::input;
  constexpr int kVisible = 7;
  if (g_open_requested.exchange(false)) {
    sel_ = top_ = 0;
    wait_release_ = true;  // (the A that opened the page is still down)
    opened_at_ = Clock::now();
    g_open = true;
    REXLOG_INFO("[svr2011] weapons: page open");
  }
  if (!g_open) {
    if (g_wait_release && (!g_input || PadButtons() == 0)) g_wait_release = false;
    return;
  }

  const uint16_t buttons = PadButtons();
  if (wait_release_) {
    if (buttons == 0 && Clock::now() - opened_at_ > std::chrono::milliseconds(150)) wait_release_ = false;
    prev_buttons_ = buttons;
  }
  const uint16_t pressed = wait_release_ ? 0 : uint16_t(buttons & ~prev_buttons_);
  constexpr uint16_t kRepeat = X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN | X_INPUT_GAMEPAD_DPAD_LEFT |
                               X_INPUT_GAMEPAD_DPAD_RIGHT;
  uint16_t act = pressed;
  const auto now = Clock::now();
  if (pressed & kRepeat) {
    repeat_at_ = now + std::chrono::milliseconds(400);
  } else if (!wait_release_ && (buttons & kRepeat) && now >= repeat_at_) {
    act |= buttons & kRepeat;
    repeat_at_ = now + std::chrono::milliseconds(110);
  }
  if (!wait_release_) prev_buttons_ = buttons;
  auto key = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  if ((act & X_INPUT_GAMEPAD_DPAD_UP) || key(ImGuiKey_UpArrow)) sel_ = (sel_ + RowCount() - 1) % RowCount();
  if ((act & X_INPUT_GAMEPAD_DPAD_DOWN) || key(ImGuiKey_DownArrow)) sel_ = (sel_ + 1) % RowCount();
  sel_ = std::clamp(sel_, 0, RowCount() - 1);
  bool more = (pressed & (X_INPUT_GAMEPAD_A)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
              ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false);
  const bool right = (act & X_INPUT_GAMEPAD_DPAD_RIGHT) || key(ImGuiKey_RightArrow);
  bool less = (act & X_INPUT_GAMEPAD_DPAD_LEFT) || key(ImGuiKey_LeftArrow);
  bool game = (pressed & X_INPUT_GAMEPAD_Y) || ImGui::IsKeyPressed(ImGuiKey_Y, false);
  bool back = (pressed & (X_INPUT_GAMEPAD_B | X_INPUT_GAMEPAD_START | X_INPUT_GAMEPAD_BACK)) ||
              ImGui::IsKeyPressed(ImGuiKey_Escape, false);

  float fw = io.DisplaySize.x, fh = fw * 9.0f / 16.0f;
  if (fh > io.DisplaySize.y) fh = io.DisplaySize.y, fw = fh * 16.0f / 9.0f;
  const float ox = (io.DisplaySize.x - fw) * 0.5f, oy = (io.DisplaySize.y - fh) * 0.5f;
  const float s = fh / 720.0f;
  auto P = [&](float x, float y) { return ImVec2(ox + x * s, oy + y * s); };
  auto inside = [&](ImVec2 a, ImVec2 b) {
    const ImVec2 m = io.MousePos;
    return m.x >= a.x && m.x < b.x && m.y >= a.y && m.y < b.y;
  };
  const bool tap = !wait_release_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  const ImU32 kWhite = IM_COL32(255, 255, 255, 255), kGrey = IM_COL32(170, 170, 178, 255),
              kDim = IM_COL32(120, 120, 128, 255), kGreen = IM_COL32(90, 200, 90, 255),
              kGold = IM_COL32(255, 200, 60, 255);
  const float row_h = 62, gap = 6, list_top = 134;
  if (tap) {
    for (int r = 0; r < kVisible && top_ + r < RowCount(); ++r) {
      const float y = list_top + r * (row_h + gap);
      if (inside(P(80, y), P(744, y + row_h))) {
        sel_ = top_ + r;
        more = true;
      }
    }
  }
  if (more || right) Change(sel_, +1, more);
  if (less) Change(sel_, -1);
  if (game) GameSetBack();
  Counts count;
  bool custom;
  {
    std::lock_guard lock(g_mutex);
    count = g_count;
    custom = g_custom;
  }
  if (sel_ < top_) top_ = sel_;
  if (sel_ >= top_ + kVisible) top_ = sel_ - kVisible + 1;
  top_ = std::clamp(top_, 0, std::max(0, RowCount() - kVisible));
  const int total = Total(count);

  ImDrawList* dl = ImGui::GetForegroundDrawList();
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 110));
  dl->AddRectFilled(P(60, 40), P(1220, 684), IM_COL32(8, 8, 12, 235), 10 * s);
  dl->AddRectFilledMultiColor(P(62, 42), P(1218, 260), IM_COL32(40, 40, 48, 120), IM_COL32(40, 40, 48, 120),
                              IM_COL32(8, 8, 12, 0), IM_COL32(8, 8, 12, 0));
  dl->AddRect(P(60, 40), P(1220, 684), IM_COL32(235, 235, 240, 255), 10 * s, 0, 2.5f * s);
  dl->AddRectFilled(P(66, 46), P(1214, 80), IM_COL32(24, 24, 30, 255), 6 * s);
  for (float x = 76; x < 1206; x += 7)
    for (float y = 52; y < 76; y += 7) dl->AddCircleFilled(P(x, y), 1.2f * s, IM_COL32(70, 70, 80, 255));
  dl->AddQuadFilled(P(164, 46), P(606, 46), P(588, 80), P(152, 80), IM_COL32(12, 12, 16, 255));
  dl->AddQuad(P(164, 46), P(606, 46), P(588, 80), P(152, 80), IM_COL32(235, 235, 240, 255), 2 * s);
  {
    const char* title = "OPTIONS";
    const float ts = 34 * s;
    const ImVec2 sz = TextSize(g_title_font, ts, title);
    Text(dl, g_title_font, ts, ImVec2(P(378, 0).x - sz.x * 0.5f, P(0, 63).y - sz.y * 0.5f), kWhite, title);
    const float ps = 22 * s;
    const ImVec2 psz = TextSize(g_menu_font, ps, "WEAPONS");
    Text(dl, g_menu_font, ps, ImVec2(P(634, 0).x, P(0, 63).y - psz.y * 0.5f), kWhite, "WEAPONS");
  }
  {
    const float ss = 21 * s, cy = P(0, 108).y;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%d WEAPONS IN EXTREME RULES MATCHES", total);
    Text(dl, g_menu_font, ss, ImVec2(P(84, 0).x, cy - TextSize(g_menu_font, ss, buf).y * 0.5f), kWhite, buf);
    const char* note = custom ? "YOUR SET" : "THE GAME'S SET";
    const ImVec2 nz = TextSize(g_menu_font, 17 * s, note);
    Text(dl, g_menu_font, 17 * s, ImVec2(P(1196, 0).x - nz.x, cy - nz.y * 0.5f), custom ? kGold : kGrey, note);
  }
  for (int r = 0; r < kVisible && top_ + r < RowCount(); ++r) {
    const int i = top_ + r;
    const float y = list_top + r * (row_h + gap);
    const bool sel = i == sel_;
    const ImVec2 a = P(80, y), b = P(744, y + row_h);
    if (sel) {
      dl->AddRectFilledMultiColor(a, b, IM_COL32(150, 18, 20, 255), IM_COL32(95, 8, 10, 255), IM_COL32(95, 8, 10, 255),
                                  IM_COL32(150, 18, 20, 255));
      dl->AddRect(a, b, IM_COL32(230, 60, 60, 255), 3 * s, 0, 1.5f * s);
    } else {
      dl->AddRectFilled(a, b, IM_COL32(34, 34, 40, 235), 3 * s);
    }
    const float ns = 21 * s, ds = 16 * s;
    Text(dl, g_menu_font, ns, P(100, y + 7), count[i] || sel ? kWhite : kGrey, Rows()[size_t(i)].name.c_str());
    char sub[64];
    if (const auto* m = Rows()[size_t(i)].mod) std::snprintf(sub, sizeof sub, "A weapon mod (%s)", m->folder.c_str()); else std::snprintf(sub, sizeof sub, "%s", Rows()[size_t(i)].game ? "In the game's Extreme Rules set" : "Not in the game's set");
    Text(dl, g_menu_font, ds, P(100, y + 35), sel ? IM_COL32(235, 205, 205, 255) : kDim, sub);
    if (count[i]) {
      char num[16];
      std::snprintf(num, sizeof num, "x %d", count[i]);
      const ImVec2 nz = TextSize(g_menu_font, 26 * s, num);
      Text(dl, g_menu_font, 26 * s, ImVec2(P(724, 0).x - nz.x, P(0, y + row_h * 0.5f).y - nz.y * 0.5f), kGreen, num);
    }
    if (!count[i]) {
      const ImVec2 oz = TextSize(g_menu_font, ds, "NONE");
      Text(dl, g_menu_font, ds, ImVec2(P(724, 0).x - oz.x, P(0, y + 22).y), kDim, "NONE");
    }
  }
  {
    const float tp = list_top, h = kVisible * (row_h + gap) - gap;
    dl->AddRectFilled(P(750, tp), P(754, tp + h), IM_COL32(40, 40, 48, 255), 2 * s);
    const float bh = h * std::min(1.0f, float(kVisible) / float(RowCount()));
    const float by = RowCount() > kVisible ? tp + (h - bh) * top_ / float(RowCount() - kVisible) : tp;
    dl->AddRectFilled(P(750, by), P(754, by + bh), IM_COL32(200, 200, 208, 255), 2 * s);
  }
  const ImVec2 da = P(766, list_top), db = P(1200, list_top + kVisible * (row_h + gap) - gap);
  dl->AddRectFilled(da, db, IM_COL32(24, 24, 30, 245), 6 * s);
  dl->AddRect(da, db, IM_COL32(70, 70, 80, 255), 6 * s, 0, 1.0f * s);
  {
    auto line = [&](float y, float size, const char* text, ImU32 colour) { Text(dl, g_menu_font, size, P(790, y), colour, text); };
    line(list_top + 14, 16 * s, "EXTREME RULES", kDim);
    line(list_top + 52, 24 * s, Rows()[size_t(sel_)].name.c_str(), kWhite);
    char buf[64];
    std::snprintf(buf, sizeof buf, count[sel_] ? "%d IN EACH MATCH" : "NOT IN THE MATCHES", count[sel_]);
    line(list_top + 84, 17 * s, buf, count[sel_] ? kGreen : kGold);
    line(list_top + 140, 16 * s, "The weapons of Extreme Rules matches:", kGrey);
    line(list_top + 164, 16 * s, "under the ring, and lying about in", kGrey);
    line(list_top + 188, 16 * s, "WEAPONS EVERYWHERE. Chairs and the", kGrey);
    line(list_top + 212, 16 * s, "steps are there in every match.", kGrey);
    line(list_top + 268, 16 * s, "Online the host's set is used;", kDim);
    line(list_top + 292, 16 * s, "Ranked matches keep the game's.", kDim);
    const int kinds = KindsIn(count);
    std::snprintf(buf, sizeof buf, "%d OF %d WEAPONS, %d OF %d DIFFERENT", total, kMaxTotal, kinds, kMaxKinds);
    line(list_top + 340, 16 * s, buf, total >= kMaxTotal || kinds >= kMaxKinds ? kGold : kDim);
    // (the room: each different one is loaded once - too many heavy ones leave the last ones out)
    // (worked out again only as the choice changes, not every drawn frame)
    static Counts last;
    static std::string dropped;
    if (count != last) {
      std::string names;
      last = count, dropped.clear();
      NineOf(count, names, dropped);
    }
    if (!dropped.empty()) {
      const size_t n = size_t(std::count(dropped.begin(), dropped.end(), ',')) + 1;
      std::snprintf(buf, sizeof buf, "NO ROOM FOR %zu: %s", n, dropped.substr(0, dropped.find(',')).c_str());
      line(list_top + 372, 16 * s, buf, kGold);
      line(list_top + 396, 16 * s, "Different weapons share the room;", kDim);
      line(list_top + 420, 16 * s, "heavy ones take more of it.", kDim);
    } else if (total >= kMaxTotal) {
      line(list_top + 372, 16 * s, "That's the most a match can have.", kGold);
      line(list_top + 396, 16 * s, "Take one away to add another.", kDim);
    } else if (kinds >= kMaxKinds) {
      line(list_top + 372, 16 * s, "No more different ones fit a match.", kGold);
      line(list_top + 396, 16 * s, "You can still add more of the", kDim);
      line(list_top + 420, 16 * s, "weapons you have picked.", kDim);
    } else {
      line(list_top + 372, 16 * s, "Different weapons take room, more of", kDim);
      line(list_top + 396, 16 * s, "the same don't: with big custom", kDim);
      line(list_top + 420, 16 * s, "arenas pick fewer different ones.", kDim);
    }
  }
  {
    const float cy = P(0, 660).y;
    float x = P(84, 0).x;
    const float x_b = x;
    x = Hint(dl, x, cy, s, "B", IM_COL32(200, 40, 40, 255), "BACK");
    const float x_a = x;
    x = Hint(dl, x, cy, s, "A", IM_COL32(60, 160, 60, 255), "ONE MORE");
    const float x_l = x;
    x = Hint(dl, x, cy, s, "<", IM_COL32(90, 90, 100, 255), "ONE LESS");
    const float x_y = x;
    x = Hint(dl, x, cy, s, "Y", IM_COL32(215, 170, 20, 255), "THE GAME'S SET");
    if (tap && io.MousePos.y > cy - 16 * s && io.MousePos.y < cy + 16 * s) {
      if (io.MousePos.x >= x_b && io.MousePos.x < x_a) back = true;
      else if (io.MousePos.x >= x_a && io.MousePos.x < x_l) Change(sel_, +1, true);
      else if (io.MousePos.x >= x_l && io.MousePos.x < x_y) Change(sel_, -1);
      else if (io.MousePos.x >= x_y && io.MousePos.x < x) GameSetBack();
    }
  }
  if (back) {
    std::string s2;
    for (int i = 0; i < RowCount(); ++i)
      if (count[i]) s2 += fmt::format("{}{} x{}", s2.empty() ? "" : ", ", Rows()[size_t(i)].name, count[size_t(i)]);
    REXLOG_INFO("[svr2011] weapons: page closed - {}: {}", custom ? "your set" : "the game's set", s2.empty() ? "none" : s2);
    g_wait_release = true;
    g_open = false;
  }
}

}  // namespace

namespace svr2011 {

std::vector<std::pair<std::string, int>> HostModWeaponPicks() {
  Counts c;
  {
    std::lock_guard lock(g_mutex);
    c = g_custom ? g_count : GameSet();
  }
  return ModPicks(c);
}

// The wheel's page mark: "LB  WEAPONS 2 / 3  RB" under a search's screen while the stock has pages.
class WheelMark final : public rex::ui::ImGuiDialog {
 public:
  explicit WheelMark(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const int pages = g_mark_pages.load();
    if (pages < 2 || MarkMs() > g_mark_until.load()) return;
    // (LB only: RB is the search's cancel. The player's button for it named; none known - a keyboard with no key
    // bound, a CPU's search - no button promised; touch: an arrow)
    std::string l;
#if defined(__ANDROID__)
    l = ">  ";
#endif
    {
      std::lock_guard lock(g_mark_mutex);
      if (!g_mark_lb.empty()) l = g_mark_lb + " >  ";
    }
    DrawHudTag(io.DisplaySize.x, io.DisplaySize.y, 0.05f, 0.615f,  // (just above the wheel, bottom left)
               fmt::format("{}WEAPONS {} / {}", l, g_mark_page.load() + 1, pages), 1.0f);
  }
};

void InstallWeaponsPage(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input) {
  g_input = input;
  LoadSettings();
  new WeaponsPage(drawer);  // lives for the whole run
  new WheelMark(drawer);
}

void SetWeaponsPageFonts(ImFont* menu, ImFont* title) {
  g_menu_font = menu;
  g_title_font = title;
}

void OpenWeaponsPage() { g_open_requested = true; }

bool WeaponsPageHoldsInput() { return g_open.load() || g_wait_release.load(); }

}  // namespace svr2011

// Test aid: SVR2011_TEST_UNDER_RING_LOG=1 - each search under the ring (sub_822E0170: a wrestler at the apron
// pulls out a hidden weapon), with its first argument - to see the searches happen in a test match (the item 10
// guard check, match_types.cpp)
REX_EXTERN(__imp__sub_822E0170);
REX_EXTERN(__imp__sub_82194620);
// LB in the controller's words (the game's own button order, not XInput's - the command table's bit numbers: X 7,
// A 6, B 5, Y 4, LB 10, RB 11; padw6, 22 Dec). Only LB turns the page: RB (bit 11, command 4) is the search's own
// cancel, asked from inside it; LB is never asked while a search is open.
// The bit is the game's own command's - command 7 (LB's: running), its button bit the command table's first byte
// (0x82D9E398, 22 bytes a command) - so whatever gives that command turns the page: a remapped layout's button, a
// keyboard's key, the touch button (each lands on the game's words before this). Online the words are the shared ones
// (the same frame on every peer).
// (test aid SVR2011_TEST_WHEEL_BITS=<lb hex>,<rb hex> overrides them; rb 0: none)
bool WheelLogOn() {
  static const bool log = std::getenv("SVR2011_TEST_WHEEL_LOG") != nullptr;
  return log;
}
uint16_t WheelBit(const uint8_t* base, bool rb) {
  static const std::pair<uint16_t, uint16_t> bits = [base] {
    const uint8_t n = base[0x82D9E398 + 7 * 22];
    std::pair<uint16_t, uint16_t> b{uint16_t(n < 16 ? 1u << n : 0x0400u), 0};
    REXLOG_INFO("[svr2011] weapons: the wheel turns on command 7 (button bit {:04X})", b.first);
    if (const char* v = std::getenv("SVR2011_TEST_WHEEL_BITS")) {
      b.first = uint16_t(std::strtoul(v, nullptr, 16));
      if (const char* c = std::strchr(v, ',')) b.second = uint16_t(std::strtoul(c + 1, nullptr, 16));
    }
    return b;
  }();
  return rb ? bits.second : bits.first;
}
REX_HOOK_RAW(sub_822E0170) {
  static const bool log = std::getenv("SVR2011_TEST_UNDER_RING_LOG") != nullptr;
  static int logged = 0;
  static uint32_t last = ~0u;  // (called each frame of a search: logged on its first)
  const uint32_t frame = Rd32(base + 0x82E3CD0C);
  if (log && logged < 40 && frame != last && frame != last + 1) {
    ++logged;
    REXLOG_INFO("[svr2011] weapons: test - under-ring search ({:08X}), match frame {}", ctx.r3.u32, frame);
  }
  last = frame;
  const uint32_t s = ctx.r3.u32;
  if (Paging(Rd32(base + kUnderRing)) && s) {
    g_searches[s] = frame;
    // (the page shown is empty - nothing on it can be picked any more, a second search open or not - and weapons are
    // left on another: it turns, unless a search is pulling one out; Main, 22 Dec: two searches on a page with one
    // weapon, the first takes it)
    if (!Left(g_pages[size_t(g_page)]) && NextPage(g_page, 1) != g_page && !SearchPulling(base))
      TurnPage(base, ctx, NextPage(g_page, 1), "the page shown is empty");
    for (auto it = g_searches.begin(); it != g_searches.end();) it = it->second + 2 < frame ? g_searches.erase(it) : ++it;
    const uint32_t person = Rd32(base + s + 32), ui = Rd32(base + s + 40);
    // (a search's screen open, not pulling one out yet: its person's LB / RB this frame turn the page)
    if (person && ui && Rd32(base + s + 44) && !Rd32(base + s + 52)) {
      PPCContext c = ctx;
      c.r3.u64 = person + 1120;
      __imp__sub_82194620(c, base);
      const uint32_t ctl = c.r3.u32;
      g_search_ctl = ctl;
      const uint16_t pressed = ctl ? uint16_t(base[ctl + 72] << 8 | base[ctl + 73]) : 0;
      if (static const bool log = std::getenv("SVR2011_TEST_WHEEL_LOG") != nullptr; log && pressed)
        REXLOG_INFO("[svr2011] weapons: test - search {:08X} pressed {:04X} (held {:04X})", s, pressed,
                    uint16_t(base[ctl + 74] << 8 | base[ctl + 75]));
      g_searching = s;
      // (one page for all: with another search open the page stays - a press does nothing - so no wheel changes
      // under a person who is choosing or pulling one out)
      const uint16_t lb = WheelBit(base, false), rb = WheelBit(base, true);
      // (LB: the next page with weapons left, round to the first after the last)
      // (not on a frame the search itself acts on - the pick (command 2: A) or the cancel (command 4: RB) pressed
      // with it: the take or the way out comes first, from the page shown; the LB of that frame does nothing)
      static const uint16_t acts = [base] {
        uint16_t b = 0;
        for (const uint32_t cmd : {2u, 4u})
          if (const uint8_t n = base[0x82D9E398 + cmd * 22]; n < 16) b = uint16_t(b | 1u << n);
        return b;
      }();
      if ((pressed & (lb | rb)) && (pressed & acts) && WheelLogOn())
        REXLOG_INFO("[svr2011] weapons: test - LB with the search's own button ({:04X}): no turn", pressed);
      if ((pressed & (lb | rb)) && !(pressed & acts) && !OtherSearchOpen(base)) {
        TurnPage(base, ctx, NextPage(g_page, (pressed & lb) ? 1 : -1), (pressed & lb) ? "LB" : "RB");
        // (the press is the page's: taken out of this frame's pressed buttons, so nothing else sees a new LB - no run
        // set off as the search ends; held, it does what holding it does in the stock game)
        const uint16_t left = uint16_t(pressed & ~(lb | rb));
        base[ctl + 72] = uint8_t(left >> 8), base[ctl + 73] = uint8_t(left);
      }
      g_searching = 0;
    }
    // (the page mark: while a search's screen shows on this game - online the local player's: +5776)
    if (ui && (!svr2011::P2PMatchLobby().in || Rd32(base + ui + 5776)))
    {
      g_mark_page = g_page, g_mark_pages = int(g_pages.size()), g_mark_until = MarkMs() + 250;
      // (the buttons named: the ones the player's CONTROLLER layout puts on LB / RB - pad_map swaps them before the
      // game's words, so the game's LB / RB bits stay; a CPU's or no player's: none named)
      // (by the player's controller type - pad_types.h: Xbox names, PlayStation names, a keyboard's bound keys
      // (keybind_left/right_shoulder: layouts are the controllers' only); a phone's touch buttons: arrows only)
      const uint32_t port = person ? Rd32(base + person + 1152) : ~0u;
      std::string lb, rb;
#if !defined(__ANDROID__)
      if (port < uint32_t(svr2011::kPadMapPlayers)) {
        const svr2011::PadType type = svr2011::PlayerPadType(port);
        if (type == svr2011::PadType::kKeyboard) {
          lb = BoundKey("keybind_left_shoulder"), rb = BoundKey("keybind_right_shoulder");
        } else if (type != svr2011::PadType::kNone) {
          const uint64_t layout = svr2011::PadMapLayout(port);
          for (int i = 0; i < svr2011::kPadInputs; ++i) {
            const std::string t = svr2011::PadInput(i).token;
            if (t == "lb") lb = PadName(svr2011::PadMapPhysical(layout, i), type);
            if (t == "rb") rb = PadName(svr2011::PadMapPhysical(layout, i), type);
          }
        }
      }
#endif
      std::lock_guard lock(g_mark_mutex);
      // (test aid, with SVR2011_TEST_WHEEL_LOG: the mark's button name when it changes - shots miss the overlay)
      if (static const bool log = std::getenv("SVR2011_TEST_WHEEL_LOG") != nullptr; log && lb != g_mark_lb)
        REXLOG_INFO("[svr2011] weapons: test - the page mark names \"{}\" (port {:X})", lb, port);
      g_mark_lb = lb, g_mark_rb = rb;
    }
  }
  g_searching = s;
  __imp__sub_822E0170(ctx, base);
  g_searching = 0;
}

// Test aid SVR2011_TEST_WHEEL_LOG=1: the commands asked of a searching person's controller (sub_8221BEE0(ctl, command,
// mode); the command table 0x82D9E398, 22 bytes a command: its first two bytes the button bits) - once a command and
// mode a match: does anything else read LB / RB (bits 8, 9) while a search is open?
REX_EXTERN(__imp__sub_8221BEE0);
REX_HOOK_RAW(sub_8221BEE0) {
  static const bool log = std::getenv("SVR2011_TEST_WHEEL_LOG") != nullptr;
  if (log && g_search_ctl && ctx.r3.u32 == g_search_ctl && ctx.r4.u32 < 256 && ctx.r5.u32 < 8) {
    static std::vector<uint8_t> told(256 * 8);
    static uint32_t told_match = ~0u;
    if (const uint32_t m = Rd32(base + 0x82EDEB48); m != told_match) told_match = m, std::fill(told.begin(), told.end(), 0);
    if (!told[ctx.r4.u32 * 8 + ctx.r5.u32]++) {
      const uint8_t* t = base + 0x82D9E398 + ctx.r4.u32 * 22;
      REXLOG_INFO("[svr2011] weapons: test - a searching person's controller asked command {} mode {} (bits {} {}, "
                  "lr {:08X})", ctx.r4.u32, ctx.r5.u32, t[0], t[1], uint32_t(ctx.lr));
    }
  }
  __imp__sub_8221BEE0(ctx, base);
}

// A CPU's choice to go searching under the ring (sub_828578E8, the AI's conditions - match_types.cpp calls this
// first: it counts the places left on the page shown, none: it doesn't go): an empty page left while another search
// was open turns now, when none is open any more.
namespace svr2011 {
uint32_t SpawnWeapon(PPCContext& ctx, uint8_t* base, int model, float x, float z, bool ring);  // (crowd_fight.cpp)
namespace {
// Test aids, once a match, more than nine chosen: SVR2011_TEST_WEAPONS_LITTER=<n>[,<frame>] - n of them lie about (the
// floor round the ring, then the mat): frame time, the object table full; SVR2011_TEST_WEAPONS_BREAK=<frame>[,<id>] -
// every visible weapon (of that id) broken at once, as its last hit does (sub_821CD8A0(object, 1)).
bool LitterOne(uint8_t* base, PPCContext& ctx, int i) {
  const int model = int(g_loaded[size_t(i) % g_loaded.size()]);
  const bool ring = i >= 48;
  const int col = ring ? (i - 48) % 6 : i % 12, row = ring ? (i - 48) / 6 : i / 24;
  const float x = ring ? -40.0f + 16.0f * float(col) : -66.0f + 12.0f * float(col);
  const float z = ring ? -40.0f + 16.0f * float(row) : (i / 12 % 2 ? 1.0f : -1.0f) * (88.0f + 14.0f * float(row));
  return SpawnWeapon(ctx, base, model, x, z, ring) != 0;
}
// (SVR2011_TEST_WEAPONS_LITTER_EVERY=<frames>: LITTER's weapons one at a time, one every so many frames, on the game's
// own update thread - not all at once on the AI's)
int LitterEvery() {
  static const int n = [] {
    const char* v = std::getenv("SVR2011_TEST_WEAPONS_LITTER_EVERY");
    return v ? std::atoi(v) : 0;
  }();
  return n;
}
void WeaponAids(uint8_t* base, PPCContext& ctx) {
  static const char* litter = std::getenv("SVR2011_TEST_WEAPONS_LITTER");
  static const char* smash = std::getenv("SVR2011_TEST_WEAPONS_BREAK");
  if ((!litter && !smash) || !g_by_need || g_loaded.empty()) return;
  static uint32_t littered = ~0u, smashed = ~0u, last = 0;
  const uint32_t frame = Rd32(base + 0x82E3CD0C), match = Rd32(base + 0x82EDEB48);
  if (frame < last) littered = smashed = ~0u;  // (another match - its address can be the last one's)
  last = frame;
  const auto after = [](const char* v) { const char* c = std::strchr(v, ','); return c ? std::atoi(c + 1) : 0; };
  if (litter && LitterEvery() <= 0 && littered != match && frame >= uint32_t(after(litter) ? after(litter) : 120)) {
    littered = match;
    int made = 0;
    const int n = std::atoi(litter);
    for (int i = 0; i < n; ++i) made += LitterOne(base, ctx, i);
    REXLOG_WARN("[svr2011] weapons: test - {} of {} weapons put about, frame {} - {}", made, n, frame, WeaponRoom(base));
  }
  if (smash && smashed != match && frame >= uint32_t(std::atoi(smash))) {
    smashed = match;
    std::string s;
    for (uint32_t i = 0; i < kObjectSlots; ++i) {
      const uint32_t o = Rd32(base + kObjects + i * 4);
      if (!o || Rd32(base + o + 2596) || (after(smash) && int(Rd32(base + o + 80)) != after(smash))) continue;
      PPCContext c = ctx;
      c.r3.u64 = o, c.r4.u64 = 1;
      __imp__sub_821CD8A0(c, base);
      s += fmt::format(" {}:{}", i, Rd32(base + o + 80));
    }
    REXLOG_WARN("[svr2011] weapons: test - broken at once, frame {} (slot:model):{}", frame, s);
  }
}
}  // namespace

// (each world update of a match, the game's update thread: crowd_fight.cpp)
void WeaponLitterUpdate(uint8_t* base, PPCContext& ctx, uint32_t frame) {
  static const char* litter = std::getenv("SVR2011_TEST_WEAPONS_LITTER");
  if (!litter || LitterEvery() <= 0 || !g_by_need || g_loaded.empty()) return;
  static uint32_t last = ~0u, next_at = 0;
  static int i = 0, made = 0;
  if (frame < last) next_at = 120, i = made = 0;  // (another match: its address can be the last one's)
  last = frame;
  if (i >= std::atoi(litter) || frame < next_at) return;
  next_at = frame + uint32_t(LitterEvery());
  made += LitterOne(base, ctx, i++);
  if (i % 5 == 0 || i == std::atoi(litter))
    REXLOG_WARN("[svr2011] weapons: test - {} of {} weapons put about one by one, frame {} - {}", made, i, frame,
                WeaponRoom(base));
}

void ExtremeWeaponsAiCondition(uint8_t* base, PPCContext& ctx) {
  WeaponAids(base, ctx);
  if (const uint32_t stock = Rd32(base + kUnderRing); Paging(stock) && !Left(g_pages[size_t(g_page)]) &&
                                                       !OtherSearchOpen(base) && NextPage(g_page, 1) != g_page)
    TurnPage(base, ctx, NextPage(g_page, 1), "the page shown is empty");
}
}  // namespace svr2011

// Test aid SVR2011_TEST_PAD_WORD_LOG=1: the controllers' new buttons (sub_8221D480(ctl, word): +72 = word's low half
// & ~previous) - each press logged, 400 lines a run: which bit a pad button is in the game's words.
REX_EXTERN(__imp__sub_8221D480);
REX_HOOK_RAW(sub_8221D480) {
  static const bool log = std::getenv("SVR2011_TEST_PAD_WORD_LOG") != nullptr;
  const uint32_t ctl = ctx.r3.u32;
  if (svr2011::BackstageAccessPadsStopped()) ctx.r4.u64 = 0;  // (on the way to a ring match's room or back)
  else if (svr2011::HctpInRoom()) ctx.r4.u64 = svr2011::HctpPadWord(base, ctl, ctx.r4.u32);  // (HCTP rooms: the CPU's steering)
  __imp__sub_8221D480(ctx, base);
  if (static int lines = 0; log && lines < 3000 && ctl) {
    const uint16_t pressed = uint16_t(base[ctl + 72] << 8 | base[ctl + 73]);
    // (the characters by lobby slot, 0x82E3CC50: each one's controller (sub_82194620(c + 1120)) and port (+1152,
    // as sub_821EC340 reads it; a player's 0-3))
    uint32_t port = ~0u;
    for (uint32_t k = 0; k < 8 && pressed; ++k) {
      const uint32_t c = Rd32(base + 0x82E3CC50 + k * 4);
      if (!c) continue;
      PPCContext q = ctx;
      q.r3.u64 = c + 1120;
      __imp__sub_82194620(q, base);
      if (q.r3.u32 == ctl) port = Rd32(base + c + 1152);
    }
    if (pressed) {
      ++lines;
      REXLOG_INFO("[svr2011] pad word: controller {:08X} (port {:X}, +108 {:08X}) pressed {:04X} (held {:04X})", ctl,
                  port, Rd32(base + ctl + 108), pressed,
                  uint16_t(base[ctl + 74] << 8 | base[ctl + 75]));
    }
  }
}

// Test aid SVR2011_TEST_ACTION_LOG=1 (the under-ring search test - a player's search): the action button's place
// check sub_82309C60(person) -> 0 nothing / 1 into the ring (sub_821CEE10, checked first) / 2 under the ring / 3 the
// other place / 4 a pick-up - called from the action handler sub_8230A760 (2 with empty hands, +2208 -1: the search
// start sub_8220DB58). 2 needs sub_821871B0 (the match's weapons rule), the place turned by the facing byte (+440,
// sub_8219E108(vec, -byte)) inside x (c10344, c7084) and z (c10060, c19268), y over c7064, +446 not 4. Logged with
// all of it, so a refused press says why; and every search start (sub_8220DB58: a CPU's too) with its place and facing.
REX_EXTERN(__imp__sub_82309C60);
REX_EXTERN(__imp__sub_8219E108);
REX_EXTERN(__imp__sub_8220DB58);
namespace {
float GuestF(const uint8_t* base, uint32_t at) {
  const uint32_t u = Rd32(base + at);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
bool ActionLog() {
  static const bool log = std::getenv("SVR2011_TEST_ACTION_LOG") != nullptr;
  return log;
}
std::string ActionPlace(uint8_t* base, PPCContext& ctx, uint32_t p) {
  // (the place turned into the person's own frame, as the check does: a copy on the guest stack well below r1)
  PPCContext c = ctx;
  const uint32_t vec = (ctx.r1.u32 - 1024) & ~15u;
  std::memcpy(base + vec, base + p + 288, 16);
  c.r1.u64 = vec - 512;
  c.r3.u64 = vec;
  c.r4.u64 = uint64_t(-int64_t(base[p + 440]));
  __imp__sub_8219E108(c, base);
  return fmt::format("place ({:.1f}, {:.1f}, {:.1f}) yaw {:.3f} byte+440 {} -> own frame x {:.1f} z {:.1f}; +446 {}, "
                     "+2208 {}, +1828 {}, motion {}",
                     GuestF(base, p + 288), GuestF(base, p + 292), GuestF(base, p + 296), GuestF(base, p + 276),
                     base[p + 440], GuestF(base, vec), GuestF(base, vec + 8), base[p + 446], int32_t(Rd32(base + p + 2208)),
                     int32_t(Rd32(base + p + 1828)), Rd32(base + p + 212));
}
}  // namespace
REX_HOOK_RAW(sub_82309C60) {
  const uint32_t p = ctx.r3.u32;
  std::string before;
  if (ActionLog() && p) before = ActionPlace(base, ctx, p);
  __imp__sub_82309C60(ctx, base);
  if (static int lines = 0; ActionLog() && p && lines < 400) {
    ++lines;
    static bool told = false;
    if (!told) {
      told = true;
      REXLOG_INFO("[svr2011] action check: limits - under the ring x ({:.1f}, {:.1f}) z ({:.1f}, {:.1f}) y over {:.1f}",
                  GuestF(base, 0x82000000u + 10344), GuestF(base, 0x82000000u + 7084), GuestF(base, 0x82000000u + 10060),
                  GuestF(base, 0x82000000u + 19268), GuestF(base, 0x82000000u + 7064));
    }
    REXLOG_INFO("[svr2011] action check: person {} port {:X} -> {} ({})", Rd32(base + p + 1156), Rd32(base + p + 1152),
                ctx.r3.s32, before);
  }
}
REX_HOOK_RAW(sub_8220DB58) {
  const uint32_t p = ctx.r3.u32;
  if (static int lines = 0; ActionLog() && p && lines++ < 200)
    REXLOG_INFO("[svr2011] action check: search start - person {} port {:X} ({})", Rd32(base + p + 1156),
                Rd32(base + p + 1152), ActionPlace(base, ctx, p));
  __imp__sub_8220DB58(ctx, base);
}

// The weapon a search pulls out from under the ring (sub_821D16B0(-1, model, 0, 0) -> a hidden one of the model):
// the take that follows gives it its place over all pages (sub_822DF890 above).
// More than nine chosen: the weapon may be no object yet - it is made here first, hidden, as sub_8227B938 makes its own,
// and the game's pull then finds it. Its slot of the object table: the first free one; the last few free ones are
// left to the match (a run-in's or a rig's weapons), so with those left only the first hidden weapon of the chosen ones
// gives its slot up (it is made again when its own turn comes). By the match's state only - the table's order, the
// host's set - never this game's settings: the same slot on every peer. No slot: the search comes out empty-handed
// (sub_822E0170 copes with the 0) and the weapon stays on its page.
REX_EXTERN(__imp__sub_821D16B0);
namespace {
constexpr uint32_t kSlotsKept = 4;  // (and as many places of the action and the collision list)

// A broken weapon that has faded out (sub_822228E0, sub_82222130): back on its page, neither shown nor drawn, +1352
// set - but not marked hidden, so no search ever finds it again and it would keep its slot to the match's end.
bool Spent(const uint8_t* base, uint32_t o) {
  return !Rd32(base + o + 2596) && !Rd32(base + o + 476) && !Rd32(base + o + 492) && Rd32(base + o + 1352) &&
         !Rd32(base + o + 2584);
}

// A hidden (or spent) weapon of ours that nobody holds, takes or is linked to (the characters: 0x82E3CC50, ten; +1828
// the slot held, +96 the link of a move, a weapon's +96 its holder, +44 = 8 being taken).
bool SlotReusable(const uint8_t* base, uint32_t slot) {
  const uint32_t o = Rd32(base + kObjects + slot * 4);
  if (!o || !(Rd32(base + o + 2596) || Spent(base, o)) || Rd32(base + o + 96) || Rd32(base + o + 44) == 8) return false;
  const uint32_t model = Rd32(base + o + 80);
  if (std::find(g_loaded.begin(), g_loaded.end(), model) == g_loaded.end() &&
      std::find(g_nine.begin(), g_nine.end(), model) == g_nine.end())
    return false;  // (the match's own: the steps, the announce tables ...)
  for (uint32_t k = 0; k < 10; ++k) {
    const uint32_t person = Rd32(base + 0x82E3CC50 + k * 4);
    if (person >= 0x40000000u && !(person & 3) && (Rd32(base + person + 1828) == slot || Rd32(base + person + 96) == o)) return false;
  }
  return true;
}

// (by value: the game's destructor call as sub_821D16B0 makes it - vtable +0, r4 1)
void DestroyWeapon(PPCContext ctx, uint8_t* base, uint32_t o) {
  ctx.r3.u64 = o, ctx.r4.u64 = 1;
  ctx.ctr.u64 = Rd32(base + Rd32(base + o));
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}

// Room for a search's weapon: one more fits, or one that is out of sight gives its place up (MakeForSearch).
bool RoomForSearch(const uint8_t* base) {
  if (!g_by_need || WeaponFits(base, kSlotsKept)) return true;  // (nine or fewer: all made with the match)
  for (uint32_t i = 0; i < kObjectSlots; ++i)
    if (SlotReusable(base, i)) return true;
  return false;
}

void MakeForSearch(PPCContext& ctx, uint8_t* base, uint32_t model) {
  if (std::find(g_loaded.begin(), g_loaded.end(), model) == g_loaded.end()) return;
  int free_slots = 0;
  bool there = false, spent = false;
  uint32_t first_free = kObjectSlots, first_hidden = kObjectSlots;
  for (uint32_t i = 0; i < kObjectSlots; ++i) {
    const uint32_t o = Rd32(base + kObjects + i * 4);
    if (!o) {
      if (!free_slots++) first_free = i;
      continue;
    }
    if (!SlotReusable(base, i)) {
      there = there || (Rd32(base + o + 2596) && Rd32(base + o + 80) == model);
      continue;
    }
    // (put out of sight before it gave its place back - broken as a search was open: its place is back now)
    if (const uint32_t place = Rd32(base + o + 1632); place != ~0u) {
      if (const size_t q = place / kPlaces; q < g_pages.size() && g_pages[q].entries[place % kPlaces] == 0xFFFFFFFFu) {
        g_pages[q].entries[place % kPlaces] = g_pages[q].models[place % kPlaces];
        if (int(q) == g_page) LoadView(base, g_page);
        ++g_tally.back;
        REXLOG_INFO("[svr2011] weapons: under the ring - {} back on page {} place {} (out of sight)",
                    int32_t(g_pages[q].models[place % kPlaces]), q + 1, place % kPlaces);
      }
      Wr32(base + o + 1632, ~0u);
    }
    if (Rd32(base + o + 2596)) {
      there = there || Rd32(base + o + 80) == model;
      if (first_hidden == kObjectSlots) first_hidden = i;
    } else if (!spent) {  // (a spent one's slot is the first to go)
      spent = true, first_hidden = i;
    }
  }
  if (there) return;  // (a hidden one of the model: the game's pull takes it)
  // (few slots free, or few places in the match's two lists)
  const bool reuse = spent || (!WeaponFits(base, kSlotsKept) && first_hidden != kObjectSlots);
  const uint32_t slot = reuse ? first_hidden : first_free;
  if (slot == kObjectSlots) return;
  if (reuse) {
    DestroyWeapon(ctx, base, Rd32(base + kObjects + slot * 4));
    Wr32(base + kObjects + slot * 4, 0);
  }
  PPCContext c = ctx;
  c.r3.s64 = -1, c.r4.u64 = model, c.r5.u64 = 0, c.r6.u64 = 0;
  __imp__sub_821CF178(c, base);
  const uint32_t o = c.r3.u32;
  if (!o) return;
  Wr32(base + kObjects + slot * 4, o);
  Wr32(base + o + kObjectSlot, slot);
  c = ctx;
  c.r3.u64 = o;
  __imp__sub_821CECB0(c, base);
  ++g_tally.made, g_tally.reused += reuse;
  REXLOG_INFO("[svr2011] weapons: under the ring - {} made for a search (slot {}{}, {} free)", model, slot,
              spent ? ", a spent one's" : reuse ? ", a hidden one's" : "", free_slots - (reuse ? 0 : 1));
}
}  // namespace
REX_HOOK_RAW(sub_821D16B0) {
  const uint32_t model = ctx.r4.u32, lr = uint32_t(ctx.lr);
  // (the wheel's search sub_822E0170; sub_8220DB58, a search without the wheel: the weapon of the place faced)
  // (... and a move that has its sledgehammer / chair from under the ring, sub_82249588: it takes the place first)
  const bool move = lr == 0x82249A80;
  const bool search =
      g_by_need && (move || (lr >= 0x822E0170 && lr < 0x822E0690) || (lr >= 0x8220DB58 && lr < 0x8220DEA8));
  if (search) MakeForSearch(ctx, base, model);
  __imp__sub_821D16B0(ctx, base);
  if (search && !ctx.r3.u32) {
    ++g_tally.none;
    REXLOG_WARN("[svr2011] weapons: under the ring - no {} pulled out (every slot of the object table in use): the search "
                "comes out empty-handed", model);
  }
  if (!g_pages.empty() && !move) g_pulled = ctx.r3.u32;
}

// How many weapons from under the ring may be out at once, the Extreme Rules option on (game block +56): the game
// refuses a search with four out, in three places - a search's start (sub_8220DB58), the CPU's condition 158
// (sub_828578E8) and its search action (sub_82828628). Each comparison with 4 (svr2011_config.toml's hooks, in the
// Extreme Rules branch only) is one with this number instead. Every peer needs the same number: a build's, no setting.
// The counts stay the game's: the start counts the seen ones and gives a broken one's place back first, the CPU's two
// count every one with a place - never fewer, so a CPU that goes is not refused at the ring.
// Test aid SVR2011_TEST_WEAPONS_OUT=<1-48>: another number (offline tests).
// By room too (more than nine chosen): no more than kSlotsKept places left in the object table or one of the match's two
// lists, and no weapon out of sight to give its own up - a search finds nothing, as with one past the 15. The places kept are
// for what comes without a search (a run-in's weapon, a fan's).
namespace {
constexpr int kWeaponsOut = 15;
int WeaponsOut() {
  static const int n = [] {
    const char* v = std::getenv("SVR2011_TEST_WEAPONS_OUT");
    const int t = v ? std::atoi(v) : 0;
    if (t >= 1 && t <= 48) {
      REXLOG_WARN("[svr2011] weapons: test - {} out at once (not {})", t, kWeaponsOut);
      return t;
    }
    return kWeaponsOut;
  }();
  const uint8_t* base = g_lists_base.load();
  return !base || RoomForSearch(base) ? n : 0;
}
}  // namespace
void WeaponsOutSearch_8220DC08(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& out) {
  const int most = WeaponsOut();  // (0: no room)
  const bool go = out.s32 < most;
  if (go) g_tally.most = std::max(g_tally.most, out.s32 + 1);
  else ++g_tally.refused;
  const uint8_t* base = g_lists_base.load();
  REXLOG_INFO("[svr2011] weapons: under the ring - a search {}, {} of {} out{} - {}", go ? "opens" : "refused", out.s32, most,
              most ? "" : " (no room for one more)", base ? WeaponRoom(base) : std::string());
  cr.compare<int32_t>(out.s32, most, xer);
}
void WeaponsOutAi_8285851C(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& out) {
  cr.compare<int32_t>(out.s32, WeaponsOut(), xer);
}
void WeaponsOutAi_828287F0(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& out) {
  cr.compare<int32_t>(out.s32, WeaponsOut(), xer);
}
