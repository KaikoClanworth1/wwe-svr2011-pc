// CREATE A MOVE-SET: the move packs' own moves as a MOD group, and a moveset naming a move whose
// pack is gone. docs/CAM_MOD_MOVES.md.
//
// The game's move table (*(0x82E3C214)): +60 the MOVS/WAZE records (160 bytes, big-endian after
// the load: +0 / +8 category bits, +0x10 the name, +0x78 the unlock key, +0x90 the move id), +72 +
// cat * 4 the category lists (u16 record indices, counts at +584 + cat * 2, built from the bits that
// move_packs.cpp's PatchWaze gives the packs' moves: svr2011::PackMove), +840 + list * 4 the
// 26 lists CREATE A MOVE-SET's tabs show (counts at +944 + list * 2), filled by sub_82378A68 in
// record order. A moveset keeps a u16 move id per slot (profile + 2 * slot, CAWs and superstars alike).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>

#include "big_roster.h"
#include "cam_mod_moves.h"
#include "caw_limits.h"
#include "crowd_fight.h"
#include "frame_rate.h"
#include "match_diag.h"
#include "move_packs.h"
#include "online_mods.h"
#include "p2p.h"
#include "text_guard.h"

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"

namespace {

constexpr uint32_t kMoveTable = 0x82E3C214;
constexpr uint32_t kRecordSize = 160;

using svrfmt::Rd32, svrfmt::Rd16, svrfmt::Wr16, svrfmt::Wr32;

rex::memory::Memory* g_memory = nullptr;
std::mutex g_mutex;
std::map<uint16_t, uint32_t> g_labels;  // move id -> guest "MOD: <name>" (lives for the whole run)

bool IsModRecord(uint8_t* base, uint32_t records, uint16_t index) {
  return svr2011::PackMove(Rd16(base, records + index * kRecordSize + 0x90));
}

constexpr uint8_t kSlotCategory[224] = {  // (sub_8237A430: 128 = not a CAM slot)
    128, 128, 128, 103, 107, 104, 106, 105, 108,   0,   0,   0,   0, 128, 128,   2,
      2,   3,   3,   4,   4,   5,   5, 128, 128, 128, 128, 128, 128, 128, 128,   6,
     11,   7,  12,   8,   8,   9,  10,  13,  13, 128,  13, 128,  13,  13,  14,  14,
     15,  16,  16,  96,  97, 128, 128, 128, 128, 128, 128, 128, 128,  26,  26,  26,
     26,  28,  30,  30,  30,  30,  20,  32,  32,  32,  32,  19,  35,  35,  35,  35,
     17,  33,  33,  33,  33,  18,  34,  34,  34,  34, 128, 128, 128, 128,  27,  27,
     27,  27, 128,  29, 128, 128,  38, 128,  36, 117, 128, 128,  40, 128,  36, 119,
    128, 128,  39, 128, 128, 118, 128, 128,  41, 128, 128,  43, 128, 128,  42,  67,
    128, 128, 128,  50, 128,  50,  46, 128, 128, 128,  48, 128, 128, 128, 128,  51,
    128,  51,  47,  49, 128,  54,  52,  53, 128, 128, 128,  62,  60,  61,  64,  63,
     58, 128,  59, 128,  55, 128,  56,  57,  88,  88,  87,  87,  70,  72,  74,  76,
    128,  73,  75,  84,  83,  77,  78,  79,  80,  90,  90,  89, 128,  92, 128,  91,
     91,  95,  95,  93,  94,  98, 128, 101, 101, 101, 101, 102, 102, 102, 102, 100,
    100,  82,  81,  68,  69,  21,  22, 128,  23,  24,  25, 116, 115, 115, 115, 128};

// A created finisher (16001-19999, 30000-30999): its own records, not in the category lists.
bool CreatedFinisher(uint16_t id) { return (id >= 16001 && id <= 19999) || (id >= 30000 && id <= 30999); }

}  // namespace

namespace svr2011 {
void InstallCamModMoves(rex::memory::Memory* memory) { g_memory = memory; }

// A created finisher's id is its record's index plus a base its first part sets (sub_825CF928 / sub_825D0098):
// 17000-19999 -> index id - 17000, 16001-16999 -> id - 16001, 30000-30999 -> id - 30000. The 130 records (216 bytes,
// +102 the part count, s8) are at save image (*0x82E407B4) + 0x29054. A match copies the record the id points at
// (sub_8257A748, sub_82B94D28): an empty one is a finisher with no parts - the button does nothing (report 35cad9:
// a Created Superstar's slot 17 held 17022, record 22 empty; CREATE A MOVE-SET showed "none"). The game's own
// delete (sub_825D5EB8) puts the default back for ids 0-321 only; an imported Created Superstar brings its ids
// without the records. Healed once a save is loaded: such a slot gets its category's default (CategoryDefaultMove:
// the game's own moves, never a pack's), so the next save writes it so. A save with no such slot is left as it is.
int HealCreatedFinishers(uint8_t* base) {
  constexpr uint32_t kSaveImage = 0x82E407B4, kFinishers = 0x29054, kFinisherSize = 216, kFinisherCount = 130;
  constexpr uint32_t kCaws = 0x13F9C, kCawSize = 1724, kCawMoves = 260, kCawCount = 50;
  constexpr uint32_t kProfiles = 0x82E7C920, kProfileSize = 1056;
  const uint32_t image = Rd32(base, kSaveImage);
  if (!image) return 0;
  const auto broken = [&](uint16_t id, const char** why) {
    int index = -1;
    if (id >= 17000 && id <= 19999) index = id - 17000;
    else if (id >= 16001 && id <= 16999) index = id - 16001;
    else if (id >= 30000 && id <= 30999) index = id - 30000;
    if (index < 0) return false;
    if (uint32_t(index) >= kFinisherCount) return *why = "past the 130 records", true;
    if (int8_t(base[image + kFinishers + uint32_t(index) * kFinisherSize + 102]) <= 0) return *why = "its record is empty", true;
    return false;
  };
  int healed = 0;
  const auto heal = [&](uint32_t moves, const std::string& who) {
    for (uint32_t slot = 0; slot < 224; ++slot) {
      const uint16_t raw = Rd16(base, moves + 2 * slot), id = raw & 0x7FFF;
      const char* why = "";
      if (!CreatedFinisher(id) || !broken(id, &why)) continue;
      const uint32_t cat = kSlotCategory[slot];
      const uint16_t def = cat < 128 ? CategoryDefaultMove(int(cat)) : 0;
      if (!def) {
        REXLOG_WARN("[svr2011] created finishers: {} slot {} holds created finisher {} ({}) - no default for category {}, left",
                    who, slot, id, why, cat);
        continue;
      }
      Wr16(base, moves + 2 * slot, uint16_t((raw & 0x8000) | def));
      ++healed;
      REXLOG_WARN("[svr2011] created finishers: {} slot {} held created finisher {} ({}) - now move {} (category {}'s default)",
                  who, slot, id, why, def, cat);
    }
  };
  for (uint32_t k = 0; k < kCawCount; ++k) {
    const uint32_t rec = image + kCaws + k * kCawSize;
    if (std::all_of(base + rec, base + rec + kCawSize, [](uint8_t b) { return b == 0; })) continue;  // (a free slot)
    heal(rec + kCawMoves, fmt::format("Created Superstar slot {}", k));
  }
  std::set<uint32_t> seen;
  const auto profile = [&](uint32_t id) {
    const uint32_t index = RosterIndex(base, id);
    if (index < kMaxIndices && seen.insert(index).second) heal(RosterEntry(kProfiles, kProfileSize, index), fmt::format("id {}", id));
  };
  for (uint32_t id = kCawCount; id < 322; ++id) profile(id);
  for (uint32_t id = kFirstHighId; id <= kLastHighId; ++id) profile(id);
  if (healed) REXLOG_WARN("[svr2011] created finishers: {} move-set slot(s) healed after the save's load", healed);
  return healed;
}
}  // namespace svr2011

// CREATE A MOVE-SET's list rows (sub_82BA1AC8(page, tab, first row)): each of the 13 rows' text element
// (*(*(page + 620) + 8) + ((row + *(page + 1112)) << 8)) keeps a pointer to its record's name at +216. A pack
// move's row points to "MOD: <name>" - unless the record's own name has it (move_packs.cpp names pack moves so
// everywhere since 29 Oct, the match HUD too).
REX_EXTERN(__imp__sub_82BA1AC8);
REX_HOOK_RAW(sub_82BA1AC8) {
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82BA1AC8(ctx, base);
  const uint32_t table = Rd32(base, kMoveTable);
  if (!g_memory || !page || !table) return;
  const uint32_t records = Rd32(base, table + 60), count = Rd32(base, table + 56);
  const uint32_t items = Rd32(base, page + 620);
  if (!records || !items || !Rd32(base, items + 8)) return;
  for (uint32_t row = 0; row < 13; ++row) {
    const uint32_t el = Rd32(base, items + 8) + ((row + Rd32(base, page + 1112)) << 8);
    const uint32_t name = Rd32(base, el + 216);
    if (name < records + 16 || (name - 16 - records) % kRecordSize || (name - 16 - records) / kRecordSize >= count) continue;
    const uint32_t rec = name - 16;
    const uint16_t id = Rd16(base, rec + 0x90);
    if (!svr2011::PackMove(id)) continue;
    // (the record's own name says it already - PatchWaze names pack moves "MOD: <name>": no "MOD: MOD: ")
    if (!std::strncmp(reinterpret_cast<const char*>(base + name), "MOD: ", 5)) continue;
    uint32_t label = 0;
    {
      std::lock_guard lock(g_mutex);
      if (auto it = g_labels.find(id); it != g_labels.end()) {
        label = it->second;
      } else {
        const std::string text = svr2011::CleanUtf8(
            "MOD: " + std::string(reinterpret_cast<const char*>(base + name), strnlen(reinterpret_cast<const char*>(base + name), 63)), 68);
        label = g_memory->SystemHeapAlloc(uint32_t(text.size() + 1));
        if (label) std::memcpy(g_memory->TranslateVirtual<char*>(label), text.c_str(), text.size() + 1);
        g_labels[id] = label;
      }
    }
    if (label) base[el + 216] = uint8_t(label >> 24), base[el + 217] = uint8_t(label >> 16), base[el + 218] = uint8_t(label >> 8), base[el + 219] = uint8_t(label);
  }
}

// CREATE A MOVE-SET's tab lists filled (sub_82378A68): the packs' moves ("MOD: " names) go to the end of
// each list, in their order - a MOD group under the game's moves (list 25's first row, NONE, stays). A pack move
// the game can't play (move_packs.cpp MoveUsable 0: a record from 16000 up that never starts, or its motions missing
// or left out of the banks) leaves the list: its preview froze the editor's wrestlers (report 0d04a0), and a
// moveset given it keeps the base's move in a match anyway.
REX_EXTERN(__imp__sub_82378A68);
REX_HOOK_RAW(sub_82378A68) {
  __imp__sub_82378A68(ctx, base);
  const uint32_t table = Rd32(base, kMoveTable);
  if (!table) return;
  const uint32_t records = Rd32(base, table + 60);
  if (!records) return;
  int moved = 0;
  std::set<uint16_t> dropped;
  for (uint32_t l = 0; l < 26; ++l) {
    const uint32_t list = Rd32(base, table + 840 + l * 4);
    const uint16_t n = Rd16(base, table + 944 + l * 2);
    if (!list || n < 2) continue;
    std::vector<uint16_t> keep, mods;
    for (uint16_t i = 0; i < n; ++i) {
      const uint16_t idx = Rd16(base, list + 2 * i);
      if (!IsModRecord(base, records, idx)) {
        keep.push_back(idx);
      } else if (svr2011::MoveUsable(Rd16(base, records + idx * kRecordSize + 0x90)) == 0) {
        dropped.insert(Rd16(base, records + idx * kRecordSize + 0x90));
      } else {
        mods.push_back(idx);
      }
    }
    if (mods.size() + keep.size() == n && mods.empty()) continue;
    uint16_t i = 0;
    for (const uint16_t v : keep) Wr16(base, list + 2 * i++, v);
    for (const uint16_t v : mods) Wr16(base, list + 2 * i++, v);
    if (i != n) Wr16(base, table + 944 + l * 2, i);
    moved += int(mods.size());
  }
  static int logged = 0;
  if ((moved || !dropped.empty()) && logged++ < 4) {
    std::string ids;
    for (const uint16_t id : dropped) ids += " " + std::to_string(id);
    REXLOG_INFO("[svr2011] cam mods: {} MOD rows grouped at the end of the move lists{}", moved,
                dropped.empty() ? std::string()
                                : fmt::format("; {} pack move(s) the game can't play left out:{}", dropped.size(), ids));
  }
}

// A move by category and id (sub_8237D4C8(table, cat, id) -> its record, NULL when the category list
// hasn't it): saving a moveset (sub_8237E9E0) reads the tag-team finisher's record +115 without a check
// (returning to 0x8237EBF4) - a removed pack's move there crashed the save. It gets record 0 ("* test
// motion *", no category: the code's "none").
REX_EXTERN(__imp__sub_8237D4C8);
REX_HOOK_RAW(sub_8237D4C8) {
  const uint32_t lr = uint32_t(ctx.lr), id = ctx.r5.u32, table = ctx.r3.u32;
  __imp__sub_8237D4C8(ctx, base);
  if (ctx.r3.u32 || lr != 0x8237EBF4 || !table) return;
  ctx.r3.u64 = Rd32(base, table + 60);
  static int logged = 0;
  if (logged++ < 8) REXLOG_WARN("[svr2011] cam mods: tag-team finisher {} has no record (pack removed?) - saved as it is", id & 0xFFFF);
}

// A match's move for a slot: sub_8218E580(fighter, slot) the raw id, sub_8218E600(fighter, slot) the id with
// the game's own substitutions (88 callers: every attack asks it). A slot naming a move with no usable record
// (its pack removed, or a profile from another PC) would play a motion that isn't there: the match gets the
// first move of the slot's category instead. The moveset itself is untouched, so the move comes back with
// its pack. (The profile copy sub_82193620 isn't on an exhibition match's path: the getters are.)
namespace {
// Test aid: SVR2011_TEST_MISSING_MOVE=<slot>:<id> (or all:<id>) makes the match see that id (no record) in
// that slot (every slot).
const std::pair<int, int>& TestMissing() {
  static const std::pair<int, int> test = [] {
    const char* v = std::getenv("SVR2011_TEST_MISSING_MOVE");
    int s = -1, id = 0;
    if (v && std::sscanf(v, "all:%d", &id) == 1) return std::make_pair(999, id);
    if (v && std::sscanf(v, "%d:%d", &s, &id) == 2 && s >= 0 && s < 224) return std::make_pair(s, id);
    return std::make_pair(-1, 0);
  }();
  return test;
}

// Whether the match's motion banks have motion `id` (any x, y): the bank lists *0x82E3CC40 / *0x82E3C108, 68 slots
// each, a bank's entries at +276 (16 bytes, sorted by id << 16 | x << 8 | y, count at +272) - as sub_82394740 looks
// one up. No lists (a menu): true, nothing to judge by.
bool MotionInBanks(uint8_t* base, uint16_t id) {
  const auto at = [&](uint32_t a) { return base + a + REX_PHYS_HOST_OFFSET(a); };
  bool any = false;
  for (const uint32_t list_at : {0x82E3CC40u, 0x82E3C108u}) {
    const uint32_t list = Rd32(base + list_at);
    if (!list) continue;
    any = true;
    for (uint32_t k = 0; k < 68; ++k) {
      uint32_t b = Rd32(at(list + 4 * k));
      if (!b) continue;
      if (Rd32(at(b)) != 0x734B4D59 && Rd32(at(b)) != 0x73424D59) b -= 16;
      const uint32_t n = Rd32(at(b + 272));
      if (!n || n > 65536) continue;
      uint32_t lo = 0, hi = n;  // (the first entry at or past id << 16)
      while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (Rd32(at(b + 276 + mid * 16)) < uint32_t(id) << 16) lo = mid + 1;
        else hi = mid;
      }
      if (lo < n && Rd32(at(b + 276 + lo * 16)) >> 16 == id) return true;
    }
  }
  return !any;
}

// The fallback for a category in this match: its first candidate the banks have (report 0afa16, 2.2.4: category 3's
// first game move, 5109, has a record and category bits but no motion in any bank - a pack move's slot fell back to
// it after a lock-up and both wrestlers froze in motion 5109). Picked once per category while the bank lists stay.
uint16_t MatchDefault(uint8_t* base, uint32_t cat) {
  static std::mutex mu;
  static uint32_t lists = 0;
  static std::map<uint32_t, uint16_t> picked;
  const uint32_t now = Rd32(base + 0x82E3CC40) ^ (Rd32(base + 0x82E3C108) << 1);
  {
    std::lock_guard lock(mu);
    if (now != lists) lists = now, picked.clear();
    if (const auto it = picked.find(cat); it != picked.end()) return it->second;
  }
  uint16_t pick = svr2011::CategoryDefaultMove(int(cat));
  // (the banks are filled while the match loads: judged from 2 s of the match world on - before that the first
  // candidate, not kept)
  if (Rd32(base + 0x82E3CD0C) < 120) return pick;
  if (!MotionInBanks(base, pick)) {
    const uint16_t skipped = pick;
    for (const uint16_t id : svr2011::CategoryDefaultMoves(int(cat)))
      if (id != skipped && !svr2011::NoMotionMove(id) && !svr2011::MoveMissing(id, true) && svr2011::StockPlays(id) &&
          MotionInBanks(base, id)) {
        pick = id;
        break;
      }
    REXLOG_WARN("[svr2011] cam mods: category {}'s fallback move {} has no motion in this match's banks - {}", cat,
                skipped, pick != skipped ? fmt::format("{} instead", pick) : std::string("no other move found, kept"));
  }
  std::lock_guard lock(mu);
  picked[cat] = pick;
  return pick;
}

uint32_t MatchMove(uint8_t* base, uint32_t slot, uint32_t got) {
  if (slot >= 224) return got;
  static bool once = false;
  if (!once) {
    once = true;
    REXLOG_INFO("[svr2011] cam mods: match move getter active (slot {} move {})", slot, got & 0x7FFF);
  }
  // Test aid: SVR2011_TEST_MOVE_LOG=1 logs the first 2000 distinct (slot, move) pairs the match asks for (menus ask
  // too: 200 ran out before a match).
  static const bool trace = [] { const char* v = std::getenv("SVR2011_TEST_MOVE_LOG"); return v && *v == '1'; }();
  if (trace) {
    static std::mutex tmu;
    static std::map<uint32_t, bool> seen;
    std::lock_guard lock(tmu);
    if (seen.size() < 2000 && !seen[slot << 16 | (got & 0xFFFF)]) {
      seen[slot << 16 | (got & 0xFFFF)] = true;
      REXLOG_INFO("[svr2011] cam mods: match asks slot {} (category {}) -> move {}", slot, kSlotCategory[slot], got & 0x7FFF);
    }
  }
  // Test aid: SVR2011_TEST_SLOT_MOVE=<slot>[,<slot>...]:<id> - every person's move in those slots is that one, as if
  // in the moveset (a pack's move started the game's own way - a CPU's finisher with SVR2011_TEST_MOMENTUM)
  static const std::pair<std::vector<int>, int> slot_move = [] {
    std::pair<std::vector<int>, int> r{{}, 0};
    const char* v = std::getenv("SVR2011_TEST_SLOT_MOVE");
    const char* colon = v ? std::strchr(v, ':') : nullptr;
    if (!colon) return r;
    r.second = std::atoi(colon + 1);
    for (const char* p = v; p < colon; ++p)
      if (p == v || p[-1] == ',') r.first.push_back(std::atoi(p));
    return r;
  }();
  if (std::find(slot_move.first.begin(), slot_move.first.end(), int(slot)) != slot_move.first.end())
    return (got & 0x8000) | uint32_t(slot_move.second);
  const auto& test = TestMissing();
  bool planted = false;
  if (test.first == int(slot) || (test.first == 999 && kSlotCategory[slot] < 128))
    got = (got & 0x8000) | uint32_t(test.second), planted = true;
  // Test aid: SVR2011_TEST_HELD_MOVE=<slot>:<id> (or all:<id>): the match sees that id there, judged as a moveset's
  // move would be (a save holding a move with no motion - NoMotionMove)
  static const std::pair<int, int> held = [] {
    const char* v = std::getenv("SVR2011_TEST_HELD_MOVE");
    int s = -1, id = 0;
    if (v && std::sscanf(v, "all:%d", &id) == 1) return std::make_pair(999, id);
    if (v && std::sscanf(v, "%d:%d", &s, &id) == 2 && s >= 0 && s < 224) return std::make_pair(s, id);
    return std::make_pair(-1, 0);
  }();
  if (!planted && (held.first == int(slot) || (held.first == 999 && kSlotCategory[slot] < 128)))
    got = (got & 0x8000) | uint32_t(held.second);
  const uint32_t cat = kSlotCategory[slot];
  const uint16_t id = uint16_t(got & 0x7FFF);
  // (no move table in a match - 0x82E3C214 is a menu's: what the game loaded is asked, move_packs.cpp)
  // (online: a move from a pack not every player has - its category's default on every game: online_mods.h)
  // (a networked match - P2PMatchLobby().in, the same on every peer: the rules every peer judges the same only -
  // NoMotionMove and the missing / left-out pack motions depend on each player's own files, and lockstep peers must
  // pick the same move. Asked last: it takes p2p's lock. Test aid SVR2011_TEST_ONLINE_MOVES=1: judged as networked)
  static const bool test_online = [] { const char* v = std::getenv("SVR2011_TEST_ONLINE_MOVES"); return v && *v == '1'; }();
  const auto networked = [] { return test_online || svr2011::P2PMatchLobby().in; };
  // A pack move in a signature / finisher slot (15-18) the game won't start there: its record lacks that category
  // (a port on a grapple's template - reports 765ca3 / 7a9f7f, AnimIT ports: fine as grapples, nothing as finishers;
  // the Mod Maker's porter gives such moves a signature / finisher template or the bits), or its id is a created
  // finisher's (16001-19999, 30000-30999: in a finisher slot the match copies that created finisher's record). Said once a move,
  // nothing changed: the move stays as the player set it.
  if (slot >= 15 && slot <= 18 && id && svr2011::PackMove(id)) {
    const int has = svr2011::MoveHasCategory(id, int(cat));
    const bool cf = slot >= 17 && CreatedFinisher(id);  // (a match copies the finisher slots' created records: sub_8257A748)
    if (cf || has == 0) {
      static std::mutex wmu;
      static std::set<uint16_t> warned;
      std::lock_guard lock(wmu);
      if (warned.size() < 64 && warned.insert(id).second) {
        const std::string pack = svr2011::MovePackOf(id);
        REXLOG_WARN("[svr2011] cam mods: pack move {}{} is in a {} slot but {} - it won't play as one; port it again "
                    "with a signature / finisher template (the Mod Maker's porter does)",
                    id, pack.empty() ? std::string() : " (" + pack + ")", cat == 2 ? "signature" : "finisher",
                    cf ? "its id is a created finisher's (16001-19999, 30000-30999)"
                                        : cat == 2 ? "its record has no signature category" : "its record has no finisher category");
      }
    }
  }
  // (and a pack move the game can't play - a record from 16000 up that never starts, MoveUsable 0: a moveset saved
  // with one before CREATE A MOVE-SET left them out of its lists (report 0d04a0) - judged from this player's packs,
  // so not in a networked match)
  if (cat >= 128 || !id || (CreatedFinisher(id) && !svr2011::PackMove(id)) ||
      !(planted || svr2011::MoveMissing(id, false) || (svr2011::MoveMissing(id, true) && !networked()) ||
        !svr2011::OnlinePackMoveAllowed(id) ||
        (svr2011::PackMove(id) && svr2011::MoveUsable(id) == 0 && !networked())))
    return got;
  const uint16_t def = MatchDefault(base, cat);
  if (!def) {
    static int nolog = 0;
    if (nolog++ < 8) REXLOG_WARN("[svr2011] cam mods: slot {} move {} has no record and category {} has no move to use", slot, id, cat);
    return got;
  }
  static std::mutex mu;
  static std::map<uint32_t, bool> logged;
  {
    std::lock_guard lock(mu);
    if (logged.size() < 64 && !logged[slot << 16 | id]) {
      logged[slot << 16 | id] = true;
      // (which rule: report 723277 - a Created Superstar's DLC moves swapped out, the player with the DLC)
      const char* why = planted ? "test aid"
                        : svr2011::MoveMissing(id, false) ? "a move a pack once gave, no pack gives now"
                        : svr2011::NoMotionMove(id) ? "its record has no motion in the game's or the DLC's motion pacs"
                        : svr2011::MoveMissing(id, true) ? "its pack's motions missing or left out"
                        : !svr2011::OnlinePackMoveAllowed(id) ? "online: a pack not every player has"
                                                              : "a pack move the game can't start";
      REXLOG_WARN("[svr2011] cam mods: slot {} move {} has no record (pack removed?) or can't be played - {} in this match "
                  "({})", slot, id, def, why);
    }
  }
  return (got & 0x8000) | def;
}
}  // namespace

REX_EXTERN(__imp__sub_8218E600);
REX_HOOK_RAW(sub_8218E600) {
  const uint32_t fighter = ctx.r3.u32, slot = ctx.r4.u32;
  __imp__sub_8218E600(ctx, base);
  ctx.r3.u64 = MatchMove(base, slot, ctx.r3.u32);
  svr2011::NoteMove(fighter, slot, ctx.r3.u32);  // (a frozen match's report: match_diag.h)
  svr2011::CrowdMoveAsked(fighter, slot);         // (a taunt by the barricade: crowd_fight.h)
}
REX_EXTERN(__imp__sub_8218E580);
REX_HOOK_RAW(sub_8218E580) {
  const uint32_t fighter = ctx.r3.u32, slot = ctx.r4.u32;
  __imp__sub_8218E580(ctx, base);
  ctx.r3.u64 = MatchMove(base, slot, ctx.r3.u32);
  svr2011::NoteMove(fighter, slot, ctx.r3.u32);
  svr2011::CrowdMoveAsked(fighter, slot);
}

// A chain going on (reports 0e7c43 / 07ca33 / bd538a, Android 2.2.0: Jeff Hardy '09, Jeff Hardy '08 and CM Punk '09
// mods, both people in motion 102 or 103 at one spot). sub_822104F8(ch) says the chain goes on; each of its three
// callers then runs sub_822106F0(ch), which looks for ch's motion (+212) in its chain slots 57-60
// (sub_8218E600(ch, 56 + i)) to pick the next hit from a 4 x 4 table on its stack. Its search never stops at 4: with a
// moveset whose slots 57-60 don't hold that motion it read slot after slot, then the stack far past the table - the
// crash in sub_822106F0, about 3400 slots on. Here: when the motion isn't in those slots, 04F8's own "no" (no chain;
// its callers' usual way on), and a line. Test aids: SVR2011_TEST_CHAIN_LOG=1 a line for every chain that goes on;
// SVR2011_TEST_CHAIN_FORCE=1 04F8 says "goes on" every time it is asked (a chain's next hit out of any motion: the
// motion is in no chain slot); SVR2011_TEST_CHAIN_GUARD_OFF=1 the game's own way (no check here).
REX_EXTERN(__imp__sub_822104F8);
REX_HOOK_RAW(sub_822104F8) {
  const uint32_t ch = ctx.r3.u32;
  __imp__sub_822104F8(ctx, base);
  static const bool force = [] { const char* v = std::getenv("SVR2011_TEST_CHAIN_FORCE"); return v && *v == '1'; }();
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_CHAIN_GUARD_OFF"); return v && *v == '1'; }();
  if (force && ch) ctx.r3.u64 = 1;
  if (!ctx.r3.u32 || !ch || off) return;
  const auto saved = ctx;
  const uint32_t motion = Rd32(base, ch + 212);
  uint32_t slots[4] = {}, at = 0;
  for (uint32_t i = 1; i <= 4; ++i) {  // (the getter sub_822106F0 asks - its hook above: the same answers)
    ctx.r3.u64 = ch;
    ctx.r4.u64 = 56 + i;
    sub_8218E600(ctx, base);
    slots[i - 1] = ctx.r3.u32 & 0xFFFF;
    if (!at && slots[i - 1] == motion) at = i;
  }
  ctx = saved;
  static const bool log = [] { const char* v = std::getenv("SVR2011_TEST_CHAIN_LOG"); return v && *v == '1'; }();
  if (log)
    REXLOG_INFO("[svr2011] chain: person {:08X} (superstar {}) motion {}, slots 57-60 {} {} {} {} - {}", ch,
                Rd32(base, ch + 1156), motion, slots[0], slots[1], slots[2], slots[3],
                at ? "hit " + std::to_string(at) : std::string("not there"));
  if (at) return;
  ctx.r3.u64 = 0;
  static std::atomic<int> told{0};
  if (const int n = ++told; n <= 10 || n % 100 == 0)
    REXLOG_WARN("[svr2011] chain: superstar {} in motion {}, but its chain slots 57-60 hold {} {} {} {} - no chain "
                "(the game read past its table here: a crash) ({} times)",
                Rd32(base, ch + 1156), motion, slots[0], slots[1], slots[2], slots[3], n);
}

namespace svr2011 {
bool MotionInMatchBanks(uint8_t* base, uint16_t id) { return MotionInBanks(base, id); }
}  // namespace svr2011

// CREATE A MOVE-SET's superstar picked (sub_82B975E0(page), once an update): +1108 is its step - 0 slot 0's model let
// go, 1 the pick's load, 2 its wait. The let-go is only queued (*(0x82E368CC) + 76 + 4 * slot; done once a frame,
// sub_821DCEA8), and the load (sub_8257D850, sub_8257D3F8) passes over a slot whose model is there with the same id -
// always so for a man after a man: the preview loads a stand-in, 19202 for men and 19222 for women (sub_82B966F8).
// With two updates in a frame (under 60 fps) steps 0 and 1 ran in one: no load, then the model went, and step 2 waited
// for good in an empty ring (reports 8428e2, 74e993). The load waits for the let-go now, two seconds at most (a let-go
// that never comes leaves the model there: the game's own way is right then).
// Test aid SVR2011_TEST_CAM_PICK_LOG=1: each step's start, and slot 0's changes; =stuck: as if the let-go
// never came.
REX_EXTERN(__imp__sub_82B975E0);
REX_HOOK_RAW(sub_82B975E0) {
  constexpr uint32_t kModels = 0x82E368CC;  // (+0 the slots' models, 128 bytes each: +24 id, +48 there; +76 let go)
  constexpr int kMostHeld = 120;            // (updates: 60 a second)
  static const char* aid = std::getenv("SVR2011_TEST_CAM_PICK_LOG");
  static const bool log = aid != nullptr, stuck = aid && !std::strcmp(aid, "stuck");
  static int held = 0;
  const uint32_t page = ctx.r3.u32, step = Rd32(base, page + 1108);
  const uint32_t models = Rd32(base, kModels);
  const bool queued = models && (Rd32(base, models + 76) || (stuck && step == 1));
  const auto line = [&](const char* when) {
    const uint32_t slot0 = models ? Rd32(base, models) : 0;
    REXLOG_INFO("[svr2011] cam pick: {} step {} frame {} ({} updates) slot 0 id {} there {} let go queued {}", when,
                Rd32(base, page + 1108), svr2011::WorldFrame(), svr2011::WorldPassesThisFrame(),
                slot0 ? int32_t(Rd32(base, slot0 + 24)) : 0, slot0 ? Rd32(base, slot0 + 48) : 0,
                models ? Rd32(base, models + 76) : 0);
  };
  if (log) {
    const uint32_t slot0 = models ? Rd32(base, models) : 0;
    const uint32_t state = step * 4 + (slot0 && Rd32(base, slot0 + 48) ? 2 : 0) + queued;
    static uint32_t last = ~0u;
    if (state != last) line("before");
    last = state;
  }
  if (step == 1 && queued && held < kMostHeld) {
    if (!held++ && log) line("load held at");
    return;
  }
  if (held) {
    if (step == 1 && queued) REXLOG_WARN("[svr2011] cam pick: slot 0's model not let go after {} updates - loading anyway", held);
    held = 0;
  }
  __imp__sub_82B975E0(ctx, base);
  if (log && Rd32(base, page + 1108) != step) line("after");
}

// CREATE A MOVE-SET's motion block (sub_82389350: heap 42, its request's +40 bytes, else 43 MB). Each menu page's
// MVMT/ banks are copied into it one after another (sub_82388758, the file's read answer: sub_8269BC38 at its used
// end), trimmed to the moves the lists show, and nothing compares the copies with the block's end. Packs grew those
// banks (MVMT/SPE1 from 13 to 20-25 MB, MVMT/STAT ...): with enough of them the copies ran past the block onto heap
// 42's next block - the menu's names garbled and a crash (reports 8807fe, b9b3f7 - "heap free list: heap 42 ... the
// free block after it (A70BEE60) had a damaged header"; that damage reproduced here with a 20 MB block, the garbled
// names not - what lies after the block differs; the green preview wrestler is the game's own look). The block grows by
// what the packs added to the MVMT/ banks (CamMotionGrowth; heap 42 without room: the virtual fallback, the
// allocation hook in superstar_mods.cpp), and a copy that would still pass its end is cut to what fits, said once.
// Test aid SVR2011_TEST_CAM_BLOCK_MB=<n>: the block that size (the guard seen); SVR2011_TEST_CAM_GUARD_OFF=1.
namespace {
std::atomic<uint32_t> g_cam_block{0}, g_cam_end{0}, g_cam_shrunk{0};
}  // namespace
void svr2011::CamBlockShrunk(uint32_t bytes) { g_cam_shrunk = bytes; }
REX_EXTERN(__imp__sub_82389350);
REX_HOOK_RAW(sub_82389350) {
  const uint32_t obj = ctx.r3.u32, req = ctx.r4.u32;
  svr2011::ReclaimMenuMotionFiles(base, "CREATE A MOVE-SET opens");  // (the last visit's MVMT/ files: model_mem.cpp)
  static const uint32_t test_mb = [] {
    const char* v = std::getenv("SVR2011_TEST_CAM_BLOCK_MB");
    return v ? uint32_t(std::atoi(v)) : 0u;
  }();
  const uint32_t want = test_mb ? test_mb << 20 : svr2011::CamMotionGrowth() ? svr2011::kCamBlockBytes + svr2011::CamMotionGrowth() : 0u;
  g_cam_shrunk = 0;
  const uint32_t was = req ? Rd32(base, req + 40) : 0;
  if (want && req && !was) Wr32(base, req + 40, want);
  __imp__sub_82389350(ctx, base);
  if (want && req && !was) Wr32(base, req + 40, 0);
  if (const uint32_t got = g_cam_shrunk.exchange(0)) Wr32(base, obj + 56, got);  // (what the block really is)
  const uint32_t table = Rd32(base, obj + 48);
  const uint32_t block = table ? Rd32(base, table + 352 * Rd32(base, table + 704) + 344) : 0;
  g_cam_block = block;
  g_cam_end = block ? block + Rd32(base, obj + 56) : 0;
  if (want) {
    static int told = 0;
    if (told++ < 2)
      REXLOG_INFO("[svr2011] cam mods: CREATE A MOVE-SET's motion block {:.0f} MB at {:08X}", Rd32(base, obj + 56) / 1048576.0, block);
  }
}
REX_EXTERN(__imp__sub_8269BC38);
REX_HOOK_RAW(sub_8269BC38) {
  const uint32_t lr = uint32_t(ctx.lr);
  if (lr > 0x82388758 && lr < 0x82389090) {
    static const bool off = std::getenv("SVR2011_TEST_CAM_GUARD_OFF") != nullptr;
    const uint32_t dest = ctx.r3.u32, size = ctx.r5.u32, block = g_cam_block, end = g_cam_end;
    if (!off && block && dest >= block && dest < end + 0x100000 && uint64_t(dest) + size > end) {
      const uint32_t fits = dest < end ? end - dest : 0;
      static int told = 0;
      if (told++ < 4)
        REXLOG_ERROR("[svr2011] cam mods: a menu motion bank ({} bytes) would run {} bytes past CREATE A MOVE-SET's "
                     "motion block (ends {:08X}) - cut to {} bytes; its last moves may not preview", size,
                     uint64_t(dest) + size - end, end, fits);
      ctx.r5.u64 = fits;
    }
  }
  __imp__sub_8269BC38(ctx, base);
}
