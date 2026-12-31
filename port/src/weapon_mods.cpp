// WWE SmackDown vs. Raw 2011 - weapon mods (see weapon_mods.h).
//
// bgEtc.pac's STG/WPON (and STG3/WPON, the backstage areas') is a PACH: weapon packs by id (each a PACH: the
// model JBOY at 0x0, its texture set at 0xA, ...) and the weapon settings - the text 0x9C40 (the developers',
// not complete) and the table the game uses, 0x9C41: "=A2\1", u32 version 100, u32 size, u32 records at 0x40,
// u32 record size 0x68, ..., u32 count at +0x1C; records (little-endian) {u16 model = pack id x 10, u16 type
// (the grip / moves family), u16 hits to break (0 never), u16 weight (0 light .. 3 can't lift), f32 damage,
// 5 x {f32 x, y, z, radius} hit spheres, sounds ...}. A mod's pack goes in by its id, its record is a copy of
// the like= weapon's with the model number its own.

#include "weapon_mods.h"

#include "arena_mods.h"
#include "crowd_fight.h"
#include "backstage_access.h"
#include "backstage_normal.h"
#include "match_types.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>

#include "guest_mem.h"
#include "generated/default/svr2011_init.h"

#include "backstage_rows.h"
#include "mod_folder.h"
#include "no_mods.h"
#include "../modmaker/svrfmt/jboy.h"
#include "../modmaker/svrfmt/weapon.h"
#include "../modmaker/svrfmt/pac.h"
#include "startup_pump.h"
#include "title_mods.h"
#include "title_new.h"
#include "weapon_grips.h"
#include "weapon_ids.h"
#include "weapon_places.h"
#include "weapon_sounds.h"

namespace {

namespace fs = std::filesystem;

constexpr int kFirstId = svrfmt::kWeaponFirstId, kLastId = svrfmt::kWeaponLastId;
constexpr uint32_t kSettingsTable = 0x9C41;
constexpr size_t kRecordAt = 0x40, kRecord = 0x68;

std::vector<svr2011::WeaponMod> g_mods;  // (the player's)

// The rooms' own (weapon_places.h): each set's folder and weapons, and the set of the match loaded last (-1: the player's mods everywhere).
struct RoomSet {
  fs::path dir;
  std::vector<svr2011::WeaponMod> mods;  // (id: the place)
};
std::vector<RoomSet> g_sets;
std::atomic<int> g_set{-1};

int SetOf(const fs::path& row) {
  std::vector<fs::path> dirs;
  for (const RoomSet& s : g_sets) dirs.push_back(s.dir);
  return svr2011::SetOfRow(dirs, row);
}
// The weapon on a place in a match with set `set`: a room's own, else the player's; null: neither.
const svr2011::WeaponMod* WeaponOn(int set, int place) {
  if (set >= 0 && size_t(set) < g_sets.size())
    for (const auto& m : g_sets[size_t(set)].mods)
      if (m.id == place) return &m;
  for (const auto& m : g_mods)
    if (m.id == place) return &m;
  return nullptr;
}

fs::path Game() { return rex::filesystem::GetExecutableFolder(); }

std::vector<std::string> Lines(const fs::path& file) {
  std::vector<std::string> out;
  std::ifstream in(file);
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    out.push_back(l);
  }
  return out;
}

uint32_t Le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
void PutLe32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8), p[2] = uint8_t(v >> 16), p[3] = uint8_t(v >> 24); }

// Stable ids: Mods/Weapons/ids.txt ("<folder>\t<id>" a line; who gets which: weapon_ids.h).
std::map<std::string, int> ReadIds(const fs::path& file) {
  std::map<std::string, int> ids;
  for (const auto& l : Lines(file)) {
    const size_t tab = l.find('\t');
    if (tab != std::string::npos) ids[l.substr(0, tab)] = std::atoi(l.c_str() + tab + 1);
  }
  return ids;
}

// The settings table with the mods' records added (empty: not the expected table).
svrfmt::Bytes AddRecords(const svrfmt::Bytes& table, std::vector<svr2011::WeaponMod>& mods) {
  if (table.size() < kRecordAt || std::memcmp(table.data(), "=A2", 3) || Le32(&table[16]) != kRecord) return {};
  uint32_t count = Le32(&table[0x1C]);
  if (kRecordAt + size_t(count) * kRecord > table.size()) return {};
  // (the table ends in empty records: the used ones are those with a model number)
  std::vector<svrfmt::Bytes> records;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = &table[kRecordAt + i * kRecord];
    if (r[0] | r[1]) records.emplace_back(r, r + kRecord);
  }
  for (auto& m : mods) {
    if (!m.id) continue;  // (left out)
    const svrfmt::Bytes* like = nullptr;
    for (const auto& r : records)
      if (int(r[0] | r[1] << 8) == m.like * 10) like = &r;
    if (!like) {
      REXLOG_WARN("[svr2011] weapon mods: {} - like={} is no weapon of the game: left out", m.folder, m.like);
      svr2011::StartupFailed(m.folder, "its manifest names a weapon the game doesn't have (like=) - left out");
      m.id = 0;
      continue;
    }
    svrfmt::Bytes r = *like;
    const int model = m.id * 10;
    r[0] = uint8_t(model), r[1] = uint8_t(model >> 8);
    // break_hits= (+4, u16: hits before it breaks) and sounds= (+0x5C, 12 bytes: another weapon's sound numbers -
    // +0x60 it hits somebody as it flies, +0x62 it lands from a throw, +0x64 it breaks: the beer bottle 110's glass)
    // over like='s: a light tube holds and swings as the kendo stick and breaks as a bottle. The sounds by name (hit,
    // knocks, drops) go by the weapon's id: sub_825F6380 below.
    if (m.grip > 0) r[2] = uint8_t(m.grip), r[3] = 0;  // grip= (+2, u16: the type its motions go by)
    if (m.damage >= 0.0f) {  // damage= (+8, f32: nothing of the game's reads it, so a player's mod has it as a factor on its hits)
      const float own = std::bit_cast<float>(Le32(&r[8]));
      if (!m.hctp && std::isfinite(own) && own > 0.0f) m.factor = std::clamp(m.damage / own, 0.1f, 3.0f);
      PutLe32(&r[8], std::bit_cast<uint32_t>(m.damage));
    }
    if (m.weight >= 0) r[6] = uint8_t(m.weight), r[7] = 0;  // weight= (+6, u16)
    if (m.break_hits >= 0) r[4] = uint8_t(m.break_hits), r[5] = uint8_t(m.break_hits >> 8);
    if (m.sounds > 0) {
      const svrfmt::Bytes* from = nullptr;
      for (const auto& o : records)
        if (int(o[0] | o[1] << 8) == m.sounds * 10) from = &o;
      if (from) std::copy(from->begin() + 0x5C, from->begin() + 0x68, r.begin() + 0x5C);
      else {
        REXLOG_WARN("[svr2011] weapon mods: {} - sounds={} is no weapon of the game: like='s sounds", m.folder, m.sounds);
        m.sounds = 0;
      }
    }
    if (!m.play) {  // (what it plays by, its model number aside: part of its online key)
      uint32_t h = 2166136261u;
      for (size_t i = 2; i < kRecord; ++i) h = (h ^ r[i]) * 16777619u;
      for (const auto& hit : m.hits)  // (not in the record: HitsOf)
        for (const float v : hit)
          for (int k = 0; k < 4; ++k) h = (h ^ (std::bit_cast<uint32_t>(v) >> 8 * k & 0xFF)) * 16777619u;
      m.play = h ? h : 1;
    }
    records.push_back(r);
  }
  std::sort(records.begin(), records.end(), [](const svrfmt::Bytes& a, const svrfmt::Bytes& b) {
    return (a[0] | a[1] << 8) < (b[0] | b[1] << 8);
  });
  records.emplace_back(kRecord, 0), records.emplace_back(kRecord, 0);  // (the two empty ones the game's has)
  svrfmt::Bytes out(table.begin(), table.begin() + kRecordAt);
  for (const auto& r : records) out.insert(out.end(), r.begin(), r.end());
  PutLe32(&out[8], uint32_t(out.size()));
  PutLe32(&out[0x1C], uint32_t(records.size()));
  return out;
}

}  // namespace

// The weapons in a match come from STG/WPON as the game read it at start (a bgEtc.pac copy served in its place
// was never what the loader looked in, 21 Oct). Every reader looks a child up through a handle - {u32 the PACH in memory, u32 where its children's data starts
// (from the PACH: 8 + count * 12)} - with sub_826A0D98(handle, id), a binary search by id: the weapon loader
// (sub_8227DD80, through sub_821528D0) and the settings table's reader (sub_8227C660, once). At a search in the
// game's WPON / WPBS (STG, or STG3 the backstage areas') the handle is pointed at ours (LoadWeaponMods; put in guest
// memory at the first search); the game's own pointer is put back before the handle frees what it holds (sub_826A0D78), so the game
// frees its own buffer.
rex::memory::Memory* g_memory = nullptr;

struct Swapped {
  uint32_t handle, original, start;  // the game's PACH and data start the handle had
};
struct WponCopy {
  std::string group;  // "STG/WPON", "STG/WPBS", "STG3/WPON"
  svrfmt::Bytes data;  // the copy's table, unpacked
  uint32_t guest = 0;  // ... in guest memory
  std::vector<Swapped> handles;  // pointed at the copy
};
std::vector<WponCopy> g_wpons;
std::mutex g_wpons_mutex;  // (look-ups come from the loader's thread and others)

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void PutBe32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

// Whether the PACH in memory is the game's own of this copy: the copy's ids without the mods' (160-201, and the rooms' packs).
bool IsOriginalOf(const uint8_t* pach, const WponCopy& c) {
  const uint32_t n = Le32(pach + 4), mine = Le32(c.data.data() + 4);
  if (n == 0 || n >= mine) return false;
  uint32_t j = 0;
  for (uint32_t i = 0; i < mine; ++i) {
    const uint32_t id = Le32(c.data.data() + 8 + i * 12);
    if (j < n && Le32(pach + 8 + j * 12) == id) ++j;
    else if ((id < uint32_t(kFirstId) || id > uint32_t(kLastId)) && !svr2011::IsSetPack(id, kFirstId, kLastId)) return false;
  }
  return j == n;
}

void PointAtCopy(uint8_t* base, uint32_t handle) {
  if (g_wpons.empty() || !g_memory || !handle) return;
  const uint32_t now = Be32(base + handle);
  if (!now) return;
  const uint8_t* const pach = svr2011::GuestMem(base, now);  // (the file itself: from 0xE0000000 up when the file cache had no room for it)
  if (std::memcmp(pach, "PACH", 4)) return;
  std::lock_guard lock(g_wpons_mutex);
  for (auto& c : g_wpons) {
    if (c.data.empty() || now == c.guest || !IsOriginalOf(pach, c)) continue;
    const uint32_t n = Le32(pach + 4), mine = Le32(c.data.data() + 4);
    const uint32_t start = Be32(base + handle + 4);
    if (start != 8 + n * 12) {
      REXLOG_WARN("[svr2011] weapon mods: the {} weapons' handle isn't as known (data at {:X}, {} weapons) - the game's only",
                  c.group, start, n);
      c.data.clear();
      return;
    }
    if (!c.guest) {
      c.guest = g_memory->SystemHeapAlloc(uint32_t(c.data.size()));
      if (!c.guest) {
        REXLOG_WARN("[svr2011] weapon mods: no guest memory for the {} weapons ({} KB) - the game's only", c.group,
                    c.data.size() / 1024);
        c.data.clear();
        return;
      }
      std::memcpy(base + c.guest, c.data.data(), c.data.size());
      REXLOG_INFO("[svr2011] weapon mods: the {} weapons looked up in ours ({} weapons, the game's {})", c.group, mine, n);
    }
    c.handles.push_back({handle, now, start});
    PutBe32(base + handle, c.guest);
    PutBe32(base + handle + 4, 8 + mine * 12);
    return;
  }
}

// A mod's own hit spheres (hit1= ..), in guest memory; 0: it has none, or there was no memory (like='s then). Not in the settings with the others:
// the game keeps the spheres of all weapons in one list of 100 (sub_8227F790), and an entry has a byte for a place in it.
std::map<const svr2011::WeaponMod*, uint32_t> g_hits;
std::mutex g_hits_mutex;
uint32_t HitsOf(uint8_t* base, uint32_t id, uint32_t* count) {
  const svr2011::WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  if (!m || m->hits.empty() || !g_memory) return 0;
  std::lock_guard lock(g_hits_mutex);
  const auto [it, fresh] = g_hits.try_emplace(m, 0);
  if (fresh) {
    it->second = g_memory->SystemHeapAlloc(uint32_t(m->hits.size() * 16));
    if (!it->second) REXLOG_WARN("[svr2011] weapon mods: {} - no guest memory for its hit spheres: like='s", m->folder);
    else
      for (size_t i = 0; i < m->hits.size(); ++i)
        for (size_t k = 0; k < 4; ++k) PutBe32(base + it->second + 16 * i + 4 * k, std::bit_cast<uint32_t>(m->hits[i][k]));
  }
  *count = uint32_t(m->hits.size());
  return it->second;
}

bool InOurTables(uint32_t pach) {
  std::lock_guard lock(g_wpons_mutex);
  for (const auto& c : g_wpons)
    if (c.guest && c.guest == pach) return true;
  return false;
}

// Before a match's weapons are loaded (sub_8227ED88; sub_82327DD0 calls it too): whose the 42 places are, for this match. The settings are
// read once in a run (sub_8227C660, in the first load), so every place a room uses gets the entry of the weapon it has now, each time that
// changes - none is put back after a match: the next load sets them for itself.
constexpr uint32_t kSettings = 0x82E3BEA0, kLiveArena = 0x82E3DE00 + 64, kStory = 0x82E3C1F4;
std::atomic<bool> g_access{false};  // (g_set is there for a ring match with a room loaded: the player's other mods are in it too)
// The rooms' weapons that come with a ring match (backstage_access.h): their set, -1 none.
int AccessSet(const uint8_t* base) {
  const int row = svr2011::BackstageAccessRow(base);
  return row >= 0 ? SetOf(svr2011::BackstageRows()[size_t(row)].dir) : -1;
}
uint32_t g_settings_of = 0;  // (the object written last, and for which set)
int g_settings_set = -1;

void WriteSettings(uint8_t* base) {
  const uint32_t o = Be32(base + kSettings);
  const int set = g_set;
  if (!o || g_sets.empty() || (o == g_settings_of && set == g_settings_set)) return;
  const uint32_t count = Be32(base + o + 4);
  uint8_t* entries = base + Be32(base + o);
  const uint8_t* index = base + o + 8;
  std::set<int> places;
  for (const RoomSet& s : g_sets)
    for (const auto& m : s.mods) places.insert(m.id);
  int n = 0;
  for (const int place : places) {
    const svr2011::WeaponMod* m = WeaponOn(set, place);
    if (!m) continue;  // (nobody's in this match)
    const uint8_t* to = svr2011::EntryOf(index, entries, count, place);
    const uint8_t* like = svr2011::EntryOf(index, entries, count, m->like);
    if (!to || !like) {
      REXLOG_WARN("[svr2011] weapon mods: no settings for {} on place {} ({} entries)", m->folder, place, count);
      continue;
    }
    svr2011::MakeEntry(entries + (to - entries), like, m->sounds > 0 ? svr2011::EntryOf(index, entries, count, m->sounds) : nullptr,
                       {m->id, m->grip, m->break_hits, m->damage, m->weight});
    ++n;
  }
  g_settings_of = o, g_settings_set = set;
  REXLOG_INFO("[svr2011] weapon mods: {} of the {} places the rooms use have their settings for this match ({})", n, places.size(),
              set >= 0 ? g_sets[size_t(set)].dir.parent_path().filename().string() : std::string("the player's mods"));
}

// How many hit spheres a weapon has (r3 its number, r4 the variant: a mod has the first alone), and where one is (r5 which): x, y, z, radius. Every reader
// of them asks these two [C asm: the four functions with the weapons' collision].
REX_EXTERN(__imp__sub_8227F048);
REX_HOOK_RAW(sub_8227F048) {
  uint32_t n = 0;
  if (ctx.r4.u32 == 0 && HitsOf(base, ctx.r3.u32, &n)) {
    ctx.r3.u64 = n;
    return;
  }
  __imp__sub_8227F048(ctx, base);
}
REX_EXTERN(__imp__sub_8227F090);
REX_HOOK_RAW(sub_8227F090) {
  uint32_t n = 0;
  if (const uint32_t at = ctx.r4.u32 == 0 ? HitsOf(base, ctx.r3.u32, &n) : 0; at && ctx.r5.u32 < n) {
    ctx.r3.u64 = at + 16 * ctx.r5.u32;
    return;
  }
  __imp__sub_8227F090(ctx, base);
}

// An arena mod's own announce table and cover (SetMatchDesk). The game knows them by their numbers, 6 and 7 (sub_8221EB08 who is put through one,
// sub_8221ECC8 / sub_8221EED0 its break, sub_821CEEF8 the cover), so those stay and the loader gets other bytes for them. It asks twice for a
// weapon's pack (sub_8227DD80 [C asm]): sub_821528D0 unpacks it into a block of the game's own, which the game frees later, and sub_82152878 says how
// long it is. For these two both are asked of a small PACH of ours with that one pack in it, so the block is the game's in every way.
// Written 27 Dec, potential until it is played.
struct MatchDesk {
  std::string file;      // (for the log)
  svrfmt::Bytes pack;    // the weapon's pack, unpacked; empty: the game's own
  uint32_t guest = 0;    // {the PACH, where its data starts, 0, 0}, the PACH - there while a match's weapons load
  bool use = false;      // (this load: the loader was given it, so its length is asked of it too)
};
MatchDesk g_desk[2];
std::mutex g_desk_mutex;
constexpr uint32_t kDeskHandle = 16, kDeskData = 8 + 12;  // (one entry: number, offset, length)
constexpr size_t kDeskMost = 1024 * 1024;  // (the game's: 212,580 and 234,012 bytes)
constexpr const char* kDeskName[2] = {"announce table", "announce table's cover"};

bool InWeaponLoader(uint32_t lr) { return lr >= 0x8227DD80 && lr < 0x8227ED88; }

// The biggest free block of one of the game's heaps (table *0x82EC5F48, 36 bytes a heap: start, end; a block's header: +0 where it ends, +8 the
// next free one, in 16 bytes from the start); 0: none, or the list can't be followed.
uint32_t BiggestFree(const uint8_t* base, uint32_t heap) {
  const uint32_t table = Be32(base + 0x82EC5F48);
  const uint32_t start = table ? Be32(base + table + heap * 36) : 0, end = table ? Be32(base + table + heap * 36 + 4) : 0;
  if (!start || end <= start) return 0;
  const uint32_t units = (end - start) >> 4;
  uint32_t big = 0, blocks = 0;
  for (uint32_t at = Be32(base + start + 8); at && at < units && blocks < 20000; ++blocks) {
    const uint32_t to = Be32(base + start + at * 16) & 0x0FFFFFFF, next = Be32(base + start + at * 16 + 8);
    if (to <= at || to > units) break;
    big = std::max(big, (to - at) * 16u);
    if (next <= at) break;
    at = next;
  }
  return big;
}

// At the start of a match's load: the packs told since, in guest memory. A backstage arena has no announce table.
void DesksForLoad(uint8_t* base) {
  std::lock_guard lock(g_desk_mutex);
  for (int part = 0; part < 2; ++part) {
    MatchDesk& d = g_desk[part];
    d.use = false;
    if (d.guest) g_memory->SystemHeapFree(d.guest), d.guest = 0;
    if (d.pack.empty() || !g_memory || Be32(base + kLiveArena) == 78) continue;
    d.guest = g_memory->SystemHeapAlloc(uint32_t(kDeskHandle + kDeskData + d.pack.size()));
    if (!d.guest) {
      REXLOG_WARN("[svr2011] weapon mods: no guest memory for the arena's own {} ({}) - the game's", kDeskName[part], d.file);
      continue;
    }
    uint8_t* p = base + d.guest;
    std::memset(p, 0, kDeskHandle + kDeskData);
    PutBe32(p, d.guest + kDeskHandle), PutBe32(p + 4, kDeskData);
    std::memcpy(p + kDeskHandle, "PACH", 4);
    const uint32_t head[4] = {1, uint32_t(6 + part), 0, uint32_t(d.pack.size())};  // (how many; number, offset, length)
    for (int i = 0; i < 4; ++i)
      for (int k = 0; k < 4; ++k) p[kDeskHandle + 4 + 4 * i + k] = uint8_t(head[i] >> 8 * k);
    std::memcpy(p + kDeskHandle + kDeskData, d.pack.data(), d.pack.size());
  }
}
void DesksAfterLoad() {
  std::lock_guard lock(g_desk_mutex);
  for (MatchDesk& d : g_desk) {
    if (d.guest) g_memory->SystemHeapFree(d.guest), d.guest = 0;
    d.use = false;
  }
}

// The handle the loader's question about weapon `id` goes to: the arena's own, 0 the game's. `first`: it is about to unpack it - only where the
// two heaps it needs have room for it, the last one (53: the unpacked pack) and the weapons' own (38: what is made of it).
uint32_t DeskHandle(const uint8_t* base, uint32_t lr, uint32_t id, bool first) {
  if ((id != 6 && id != 7) || !InWeaponLoader(lr)) return 0;
  std::lock_guard lock(g_desk_mutex);
  MatchDesk& d = g_desk[id - 6];
  if (!d.guest) return 0;
  if (first) {
    const uint32_t unpacked = BiggestFree(base, 53), weapons = BiggestFree(base, 38), needs = uint32_t(d.pack.size()) + 64 * 1024;
    d.use = unpacked >= needs && weapons >= needs;
    if (d.use)
      REXLOG_INFO("[svr2011] weapon mods: the arena's own {} is loaded ({}, {} KB; the biggest free blocks: heap 53 {} KB, heap 38 {} KB)",
                  kDeskName[id - 6], d.file, d.pack.size() / 1024, unpacked / 1024, weapons / 1024);
    else
      REXLOG_WARN("[svr2011] weapon mods: no room for the arena's own {} ({}, {} KB; the biggest free blocks: heap 53 {} KB, heap 38 {} KB) - the game's",
                  kDeskName[id - 6], d.file, d.pack.size() / 1024, unpacked / 1024, weapons / 1024);
  }
  return d.use ? d.guest : 0;
}
void DeskNotUsed(uint32_t id) {
  std::lock_guard lock(g_desk_mutex);
  g_desk[id - 6].use = false;
  REXLOG_WARN("[svr2011] weapon mods: the arena's own {} ({}) unpacked to nothing - the game's", kDeskName[id - 6], g_desk[id - 6].file);
}

// The belt picked up in a title match, of a title whose mod has one of its own (title_mods.h TitlePickupBelt). The game's belt weapons are 14 -
// its pack holds a belt for each title by the title's index, the loader takes the staked title's (match +0x10CFC, sub_828B9558) or, where
// there is none (a new title's index), belt 0, the WWE Championship's - and 15, one plain belt, which title_belt_weapon puts by the bell [C asm].
// For the time a match's weapons load both are asked of small PACHs of ours, as the desks are: {14: {0: the belt}} and {15: the belt}. Only the
// look: number, place, reach, hits and sounds stay the game's, so it may differ between two players online.
// SVR2011_TEST_PICKUP_BELT=1: off for everybody until it has been seen right in a game (written 29 Dec, nothing played).
constexpr bool kPickupForAll = false;
constexpr size_t kPickupMost = 512 * 1024;
bool PickupOn() {
  static const bool on = kPickupForAll || std::getenv("SVR2011_TEST_PICKUP_BELT") != nullptr;
  return on;
}
struct PickupBelt {
  std::string name;
  uint32_t size = 0;
  uint32_t guest = 0;            // both handles, then their PACHs - there while a match's weapons load
  uint32_t handle[2] = {};       // 14's, 15's
  bool use[2] = {};
};
PickupBelt g_pickup;
std::mutex g_pickup_mutex;

void PutLeHead(uint8_t* p, uint32_t id, uint32_t size) {  // (a PACH with one entry: its 20 bytes)
  std::memcpy(p, "PACH", 4);
  const uint32_t head[4] = {1, id, 0, size};
  for (int i = 0; i < 4; ++i)
    for (int k = 0; k < 4; ++k) p[4 + 4 * i + k] = uint8_t(head[i] >> 8 * k);
}

void PickupDrop() {  // (g_pickup_mutex held)
  if (g_pickup.guest) g_memory->SystemHeapFree(g_pickup.guest);
  g_pickup = {};
}

const char* DeskPackFault(int part, const svrfmt::Bytes& p);

void PickupForLoad(uint8_t* base) {
  if (!PickupOn() || !g_memory) return;
  std::lock_guard lock(g_pickup_mutex);
  PickupDrop();
  const uint32_t match = Be32(base + 0x82EDEB48);
  const uint32_t title = match ? Be32(base + match + 0x10CFC) : 255;
  if (title >= 64) return;  // (255: no title at stake)
  fs::path file = svr2011::TitlePickupBelt(int(title));
  if (const int of = svr2011::NewTitleBeltOf(int(title)); file.empty() && of >= 0) file = svr2011::TitlePickupBelt(of);  // (it carries that title's belt)
  if (file.empty()) return;
  const std::string name = file.parent_path().parent_path().filename().string();
  std::error_code ec;
  svrfmt::Bytes p;
  const auto size = fs::file_size(file, ec);
  const char* fault = ec || !svrfmt::ReadFile(file.string(), p) ? "it can't be read" : size > kPickupMost ? "it is bigger than 512 KB" : nullptr;
  if (!fault) p = svrfmt::Unpack(p), fault = p.size() > kPickupMost ? "it is bigger than 512 KB" : DeskPackFault(1, p);
  if (fault) {
    REXLOG_WARN("[svr2011] title mods: {}'s belt to pick up is left out, {} - the game's", name, fault);
    return;
  }
  constexpr uint32_t kHead = 8 + 12, kHandles = 32;
  const uint32_t n = uint32_t(p.size()), first = (kHead + kHead + n + 15) & ~15u;
  g_pickup.guest = g_memory->SystemHeapAlloc(kHandles + first + kHead + n);
  if (!g_pickup.guest) {
    REXLOG_WARN("[svr2011] title mods: no guest memory for {}'s belt to pick up - the game's", name);
    return;
  }
  g_pickup.name = name, g_pickup.size = n;
  const uint32_t at[2] = {g_pickup.guest + kHandles, g_pickup.guest + kHandles + first};
  std::memset(base + g_pickup.guest, 0, kHandles + first + kHead);
  for (int i = 0; i < 2; ++i) {
    g_pickup.handle[i] = g_pickup.guest + 16 * uint32_t(i);
    PutBe32(base + g_pickup.handle[i], at[i]), PutBe32(base + g_pickup.handle[i] + 4, kHead);
  }
  PutLeHead(base + at[0], 14, kHead + n);
  PutLeHead(base + at[0] + kHead, 0, n);
  std::memcpy(base + at[0] + 2 * kHead, p.data(), n);
  PutLeHead(base + at[1], 15, n);
  std::memcpy(base + at[1] + kHead, p.data(), n);
}
void PickupAfterLoad() {
  std::lock_guard lock(g_pickup_mutex);
  if (g_pickup.guest) PickupDrop();
}

// The handle the loader's question about weapon 14 or 15 goes to, 0 the game's (as DeskHandle).
uint32_t PickupHandle(const uint8_t* base, uint32_t lr, uint32_t id, bool first) {
  if ((id != 14 && id != 15) || !InWeaponLoader(lr)) return 0;
  std::lock_guard lock(g_pickup_mutex);
  if (!g_pickup.guest) return 0;
  bool& use = g_pickup.use[id - 14];
  if (first) {
    const uint32_t unpacked = BiggestFree(base, 53), weapons = BiggestFree(base, 38), needs = g_pickup.size + 64 * 1024;
    use = unpacked >= needs && weapons >= needs;
    REXLOG_INFO("[svr2011] title mods: {}'s own belt to pick up (weapon {}, {} KB; the biggest free blocks: heap 53 {} KB, heap 38 {} KB){}", g_pickup.name,
                id, g_pickup.size / 1024, unpacked / 1024, weapons / 1024, use ? "" : ": no room - the game's");
  }
  return use ? g_pickup.handle[id - 14] : 0;
}
bool PickupInUse() {  // (weapon 14 is the mod's own)
  std::lock_guard lock(g_pickup_mutex);
  return g_pickup.use[0];
}
void PickupNotUsed(uint32_t id) {
  std::lock_guard lock(g_pickup_mutex);
  g_pickup.use[id - 14] = false;
  REXLOG_WARN("[svr2011] title mods: {}'s own belt to pick up (weapon {}) unpacked to nothing - the game's", g_pickup.name, id);
}

// What is wrong with a table's / cover's pack (unpacked), nullptr nothing: every part inside the file, and those the game's own has.
const char* DeskPackFault(int part, const svrfmt::Bytes& p) {
  if (p.size() < 8 || std::memcmp(p.data(), "PACH", 4)) return "it is no weapon pack (a PACH)";
  if (p.size() > kDeskMost) return "it is bigger than 1 MB unpacked";
  const uint32_t n = Le32(&p[4]);
  if (!n || n > 64 || 8 + size_t(n) * 12 > p.size()) return "its list of parts is damaged";
  bool has[3] = {};
  int64_t last = -1;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t id = Le32(&p[8 + i * 12]), at = Le32(&p[12 + i * 12]), size = Le32(&p[16 + i * 12]);
    if (int64_t(id) <= last) return "its parts are out of order";  // (the game looks one up by halves)
    last = id;
    if (uint64_t(8) + n * 12 + at + size > p.size()) return "a part of it reaches past its end";
    if (size >= 8) has[0] |= id == 0, has[1] |= id == 10, has[2] |= id == 11;
  }
  if (!has[0]) return "it has no model (part 0)";
  if (!has[1]) return "it has no pictures (part 10)";
  if (part == 0 && !has[2]) return "it lacks the table's part 11";
  return nullptr;
}

REX_EXTERN(__imp__sub_8227ED88);
REX_HOOK_RAW(sub_8227ED88) {
  if (!g_sets.empty()) {
    // (the backstage arena's own load only: the row stays set after its match - as for load_weapons=, match_types.cpp)
    const auto& rows = svr2011::BackstageRows();
    const int row = svr2011::g_active_row;
    const bool room = row >= 0 && size_t(row) < rows.size() && !Be32(base + kStory) && Be32(base + kLiveArena) == 78;
    const int access = room ? -1 : AccessSet(base);
    const int set = room ? SetOf(rows[size_t(row)].dir) : access;
    g_access = access >= 0;
    if (g_set.exchange(set) != set)
      REXLOG_INFO("[svr2011] weapon mods: the places are {} from this match on", set >= 0 ? "the rooms' weapons'" : "the player's mods'");
    WriteSettings(base);
  }
  DesksForLoad(base);
  PickupForLoad(base);
  __imp__sub_8227ED88(ctx, base);
  PickupAfterLoad();
  DesksAfterLoad();  // (the loader has made its own copies)
}

// 2011 lets a man's weapon go after his fourth hit with it, or its fourth in all, if it never breaks (a part of the weapon, tested each update
// he stands with it: +16 the weapon, +24 its hits, +28 his with it; sub_8227F160(id) the hits it breaks after, 0 never [C asm]). Not one of
// the rooms' own: HCTP and SYM have no such count. The game's own, the player's mods and one that breaks: as in 2011.
REX_EXTERN(sub_8227F160);
REX_EXTERN(__imp__sub_82281EA8);
REX_HOOK_RAW(sub_82281EA8) {
  const uint32_t part = ctx.r3.u32;
  if (part && (int32_t(Be32(base + part + 24)) >= 4 || int32_t(Be32(base + part + 28)) >= 4))
    if (const uint32_t w = Be32(base + part + 16)) {
      const uint32_t id = Be32(base + w + 80);
      const svr2011::WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
      if (m && m->hctp) {
        const auto saved = ctx;
        ctx.r3.u64 = id;
        sub_8227F160(ctx, base);
        const bool never = ctx.r3.u32 == 0;
        ctx = saved;
        if (never) {
          REXLOG_INFO("[svr2011] weapon mods: {} stays in the hand after {} hits ({} of his)", m->folder, Be32(base + part + 24), Be32(base + part + 28));
          PutBe32(base + part + 24, 0), PutBe32(base + part + 28, 0);
        }
      }
    }
  __imp__sub_82281EA8(ctx, base);
}

REX_EXTERN(__imp__sub_8227C660);
REX_HOOK_RAW(sub_8227C660) {
  __imp__sub_8227C660(ctx, base);
  WriteSettings(base);
}

REX_EXTERN(__imp__sub_826A0D78);
REX_HOOK_RAW(sub_826A0D78) {
  if (!g_wpons.empty()) {
    std::lock_guard lock(g_wpons_mutex);
    for (auto& c : g_wpons)
      for (auto it = c.handles.begin(); it != c.handles.end(); ++it)
        if (it->handle == ctx.r3.u32) {
          if (Be32(base + it->handle) == c.guest) {
            PutBe32(base + it->handle, it->original);
            PutBe32(base + it->handle + 4, it->start);
          }
          c.handles.erase(it);
          break;
        }
  }
  __imp__sub_826A0D78(ctx, base);
}

REX_EXTERN(__imp__sub_826A0D98);
REX_HOOK_RAW(sub_826A0D98) {
  static const bool log = std::getenv("SVR2011_TEST_WEAPON_LOOKUP") != nullptr;  // (test aid: the settings' look-ups)
  const uint32_t handle = ctx.r3.u32, lr = uint32_t(ctx.lr);
  uint32_t id = ctx.r4.u32;
  PointAtCopy(base, handle);
  // (a match in a room: its weapons' places lead to the room's own packs - in our weapon tables only; a pack's parts have numbers as low)
  if (const int set = g_set; set >= 0 && id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) && InOurTables(Be32(base + handle)))
    for (const auto& m : g_sets[size_t(set)].mods)
      if (uint32_t(m.id) == id) ctx.r4.u64 = id = svr2011::SetPack(set, m.id);
  if (const uint32_t room = svr2011::AccessCollisionId(lr, id); room != id) {  // (backstage_access.h)
    ctx.r4.u64 = room;
    __imp__sub_826A0D98(ctx, base);
    return;
  }
  if (const uint32_t crowd = svr2011::CrowdCollisionId(base, lr, id); crowd != id) {  // (crowd_fight.h)
    const auto saved = ctx;
    ctx.r4.u64 = crowd;
    __imp__sub_826A0D98(ctx, base);
    if (ctx.r3.s32 >= 0) return;
    ctx = saved;  // (no crowd collision in this arena: its own)
  }
  __imp__sub_826A0D98(ctx, base);
  if (log && ctx.r3.s32 < 0 && lr >= 0x8227DD80 && lr < 0x8227ED88)  // (the loader: a search that found nothing)
    REXLOG_INFO("[svr2011] weapon lookup: id {} not in PACH {:08X} ({} children, first id {}) (lr {:08X})", id,
                Be32(base + handle), Le32(svr2011::GuestMem(base, Be32(base + handle) + 4)), Le32(svr2011::GuestMem(base, Be32(base + handle) + 8)), lr);
  if (log && (id & 0xFFFF) == kSettingsTable)
    REXLOG_INFO("[svr2011] weapon lookup: settings in PACH {:08X} ({} children) -> {} (lr {:08X})", Be32(base + handle),
                Le32(svr2011::GuestMem(base, Be32(base + handle) + 4)), ctx.r3.s32, lr);
}

// A move's hit data (sub_82155240: motion r3, x r4 -> 32 bytes at r5; misc.pac WAZA/DATA's EXH records): what a hit
// takes. A weapon's goes by its grip (x), and the game has none at all for two of its own, the baseball bat (21) and the
// tire (41): zeros, so the hit knocked down and took no health (23 Dec, stock and mod). Those two get the steel chair's
// (3), as they play its motions (superstar_mods.cpp, sub_823941F8). Only those: other types without any (placed and
// thrown things) and a weapon's motions with no hit in them stay misses. Online every peer needs it: the same version.
REX_EXTERN(__imp__sub_82155240);
REX_HOOK_RAW(sub_82155240) {
  static const bool off = std::getenv("SVR2011_TEST_HIT_FALLBACK_OFF") != nullptr;  // (test aid: the game's own zeros)
  const uint32_t id = ctx.r3.u32, x = ctx.r4.u32, out = ctx.r5.u32;
  __imp__sub_82155240(ctx, base);
  if (ctx.r3.u32) svr2011::HctpBlowRecord(base, id, out);  // (an HCTP or SYM room only)
  if (ctx.r3.u32 || off || id < 15000 || id >= 16000) return;
  uint32_t as = 3;
  if (x != 21 && x != 41) {  // (the dumbbell, the extinguisher: what they lack goes by the set the motion is from)
    as = svr2011::WeaponGripSource(id, x);
    if (as == x) return;
  }
  ctx.r3.u64 = id, ctx.r4.u64 = as, ctx.r5.u64 = out;
  __imp__sub_82155240(ctx, base);
  if (!ctx.r3.u32) return;  // (none for the chair either: zeros again)
  base[out + 2] = uint8_t(x);  // (the record's own x, as the callers write it on a miss)
  static std::atomic<uint64_t> told{0};
  if (!(told.fetch_or(1ull << x) >> x & 1))
    REXLOG_INFO("[svr2011] weapons: no hit data for grip {} in the game - grip {}'s instead (motion {})", x, as, id);
}

// A motion's sound events (sub_82154B30: tables r3, motion r4, x r5, y r6; misc.pac WAZA/DATA child 1): which sound at
// which frame, by type as the hit data. A weapon playing another type's motion (weapon_grips.h) has that one's, whose
// frames fit it; where that has none, its own. (With no record for the type the game answers with the motion's last
// one, whatever its type: so the record is looked at.)
REX_EXTERN(__imp__sub_82154B30);
REX_HOOK_RAW(sub_82154B30) {
  const uint32_t tables = ctx.r3.u32, id = ctx.r4.u32, x = ctx.r5.u32, y = ctx.r6.u32;
  if (const uint32_t as = svr2011::WeaponGripSource(id, x); as != x) {
    ctx.r5.u64 = as;
    __imp__sub_82154B30(ctx, base);
    if (const uint32_t at = ctx.r3.u32) {
      const uint8_t* r = base + at + REX_PHYS_HOST_OFFSET(at);  // (motion, x, y)
      if (svrfmt::Rd16(r) == (id & 0xFFFF) && r[2] == as && r[3] == (y & 0xFF)) return;
    }
    ctx.r3.u64 = tables, ctx.r4.u64 = id, ctx.r5.u64 = x, ctx.r6.u64 = y;
  }
  __imp__sub_82154B30(ctx, base);
}

// A weapon's sounds by name ("weapon_<name>_<event>"; sub_825F6380: event data r3, event r4 0x18739..0x1874D, weapon
// id r5): a fixed switch on the id, so a mod's (160-201) had none - its hits, knocks and drops were silent. A mod is
// asked for as the weapon it sounds as: sounds=, else like=. (The kendo stick 88 and 142 have numbers there instead of
// a name; the baseball bat 21, dumbbell 27 and tire 84 are not in it: mods like those have what they have.)
REX_EXTERN(__imp__sub_825F6380);
REX_HOOK_RAW(sub_825F6380) {
  static const bool off = std::getenv("SVR2011_TEST_WEAPON_SOUNDS_OFF") != nullptr;  // (test aid: none, as before)
  const uint32_t id = ctx.r5.u32;
  if (!off && id >= uint32_t(kFirstId) && id <= uint32_t(kLastId))
    if (const svr2011::WeaponMod* m = WeaponOn(g_set, int(id))) {
      const int as = m->sounds > 0 ? m->sounds : m->like;
      ctx.r5.u64 = uint32_t(as);
      static std::atomic<uint64_t> told{0};
      if (const uint64_t bit = 1ull << (id - kFirstId); !(told.fetch_or(bit) & bit))
        REXLOG_INFO("[svr2011] weapon mods: {} ({}) sounds as weapon {}", m->folder, id, as);
    }
  __imp__sub_825F6380(ctx, base);
}

REX_EXTERN(__imp__sub_821528D0);
REX_HOOK_RAW(sub_821528D0) {
  static const bool log = std::getenv("SVR2011_TEST_WEAPON_LOOKUP") != nullptr;  // (test aid: the loader's look-ups)
  uint32_t pach = ctx.r3.u32;
  const uint32_t id = ctx.r4.u32, lr = uint32_t(ctx.lr);
  if (InWeaponLoader(lr) && id >= uint32_t(kFirstId) && id <= uint32_t(kLastId))
    if (const svr2011::WeaponMod* m = WeaponOn(g_set, int(id))) svr2011::WeaponSoundsWanted(*m);
  if (const uint32_t desk = DeskHandle(base, lr, id, true)) {  // (the arena's own announce table or its cover)
    const auto saved = ctx;
    ctx.r3.u64 = desk;
    __imp__sub_821528D0(ctx, base);
    if (ctx.r3.u32) pach = desk;
    else {
      DeskNotUsed(id);
      ctx = saved;
      __imp__sub_821528D0(ctx, base);
    }
  } else if (const uint32_t belt = id == 15 ? PickupHandle(base, lr, id, true) : 0) {  // (the staked title's own belt)
    const auto saved = ctx;
    ctx.r3.u64 = belt;
    __imp__sub_821528D0(ctx, base);
    if (ctx.r3.u32) pach = belt;
    else {
      PickupNotUsed(id);
      ctx = saved;
      __imp__sub_821528D0(ctx, base);
    }
  } else
    __imp__sub_821528D0(ctx, base);
  if (log && lr >= 0x8227DD80 && lr < 0x8227ED88) {
    const uint8_t* h = base + pach;
    const uint32_t data = uint32_t(h[0]) << 24 | uint32_t(h[1]) << 16 | uint32_t(h[2]) << 8 | h[3];  // (*handle: the PACH)
    const uint8_t* p = svr2011::GuestMem(base, data);
    const uint32_t n = Le32(p + 4);
    const uint32_t last = n && n < 4096 ? Le32(p + 8 + (n - 1) * 12) : 0;
    REXLOG_INFO("[svr2011] weapon lookup: PACH {:08X} ({:c}{:c}{:c}{:c}, {} children, last id {}) id {} -> {:08X} (lr {:08X})",
                data, char(p[0]), char(p[1]), char(p[2]), char(p[3]), n, last, id, ctx.r3.u32, lr);
    if (!ctx.r3.u32 && n && n < 4096) {
      std::string ids;
      for (uint32_t i = n > 12 ? n - 12 : 0; i < n; ++i)
        ids += fmt::format(" {}@{:X}", Le32(p + 8 + i * 12), Le32(p + 8 + i * 12 + 4));
      REXLOG_INFO("[svr2011] weapon lookup: its last ids (id@offset):{}", ids);
    }
  }
}

// (the second question: how long the pack is, unpacked)
REX_EXTERN(__imp__sub_82152878);
REX_HOOK_RAW(sub_82152878) {
  if (const uint32_t desk = DeskHandle(base, uint32_t(ctx.lr), ctx.r4.u32, false)) ctx.r3.u64 = desk;
  else if (ctx.r4.u32 == 15)
    if (const uint32_t belt = PickupHandle(base, uint32_t(ctx.lr), 15, false)) ctx.r3.u64 = belt;
  __imp__sub_82152878(ctx, base);
}

// A pack inside a pack (sub_82152928(handle, id) -> a handle of its own with its own copy, 0 none): the loader opens 14, the titles' belts, with it.
REX_EXTERN(__imp__sub_82152928);
REX_HOOK_RAW(sub_82152928) {
  if (const uint32_t belt = ctx.r4.u32 == 14 ? PickupHandle(base, uint32_t(ctx.lr), 14, true) : 0) {
    const auto saved = ctx;
    ctx.r3.u64 = belt;
    __imp__sub_82152928(ctx, base);
    if (ctx.r3.u32) return;
    PickupNotUsed(14);
    ctx = saved;
  }
  // (then the belt of the staked title's index, else belt 0, the WWE Championship's: a new title's index gets the belt it carries, belt=)
  constexpr uint32_t kTitlesBelt = 0x8227DE4C;
  if (uint32_t(ctx.lr) == kTitlesBelt && ctx.r4.u32 < 64 && PickupOn() && !PickupInUse())
    if (const int of = svr2011::NewTitleBeltOf(int(ctx.r4.u32)); of >= 0) {
      REXLOG_INFO("[svr2011] title mods: the belt to pick up of new title {} is title {}'s", ctx.r4.u32, of);
      ctx.r4.u64 = uint32_t(of);
    }
  __imp__sub_82152928(ctx, base);
}

namespace {

constexpr int kSpareLike = 88;  // (the kendo stick: any weapon of the game's would do)

// A weapon's manifest (m.path); false: left out, said why.
bool ReadManifest(svr2011::WeaponMod& m) {
  std::array<std::array<float, 4>, 5> hits{};  // (radius 0: none)
  for (const auto& l : Lines(fs::path(m.path) / "manifest.txt")) {
    if (l.rfind("name=", 0) == 0) m.name = l.substr(5);
    if (l.rfind("like=", 0) == 0) m.like = std::atoi(l.c_str() + 5);
    if (l.rfind("damage=", 0) == 0) {
      char* end = nullptr;
      const float v = std::strtof(l.c_str() + 7, &end);
      while (*end == ' ' || *end == '\t' || *end == '\r') ++end;
      if (end == l.c_str() + 7 || *end || !std::isfinite(v))
        REXLOG_WARN("[svr2011] weapon mods: {} - {} is no number: like='s damage", m.folder, l);
      else if (m.damage = std::clamp(v, 0.0f, 10.0f); m.damage != v)
        REXLOG_WARN("[svr2011] weapon mods: {} - {} is outside 0 to 10: {}", m.folder, l, m.damage);
    }
    if (l.rfind("break_hits=", 0) == 0) m.break_hits = std::clamp(std::atoi(l.c_str() + 11), 0, 99);
    if (l.rfind("weight=", 0) == 0) {
      char* end = nullptr;
      const long v = std::strtol(l.c_str() + 7, &end, 10);
      while (*end == ' ' || *end == '\t') ++end;
      if (end != l.c_str() + 7 && !*end && v >= 0 && v <= 2) m.weight = int(v);
      else REXLOG_WARN("[svr2011] weapon mods: {} - {} isn't 0, 1 or 2: like='s weight", m.folder, l);
    }
    if (l.size() > 5 && l.rfind("hit", 0) == 0 && l[3] >= '1' && l[3] <= '5' && l[4] == '=') {
      std::array<float, 4> h{};
      const char* at = l.c_str() + 5;
      bool good = true;
      for (float& v : h) {
        char* end = nullptr;
        v = std::strtof(at, &end);
        good = good && end != at && std::isfinite(v) && std::fabs(v) <= 50.0f;
        at = end;
      }
      while (*at == ' ' || *at == '\t') ++at;
      if (good && !*at && h[3] >= 0.1f && h[3] <= 30.0f) hits[size_t(l[3] - '1')] = h;
      else REXLOG_WARN("[svr2011] weapon mods: {} - {} is left out (x y z within 50, a radius from 0.1 to 30)", m.folder, l);
    }
    // (a room's own weapon only: its room's bank has the motions; a type without a pick-up motion can't be held anywhere)
    if (l.rfind("grip=", 0) == 0) {
      const int g = std::atoi(l.c_str() + 5);
      if (m.hctp && g >= 2 && g <= 63) m.grip = g;
      else REXLOG_WARN("[svr2011] weapon mods: {} - {} is left out (a backstage room's own weapon, 2 to 63)", m.folder, l);
    }
    if (l.rfind("light=", 0) == 0) m.lit = m.hctp && l.substr(6) == "code";
    if (l.rfind("bend=", 0) == 0) {  // (a room's own weapon only, see weapon_mods.h)
      char how[8] = {}, axis = 0;
      float by = 0.0f;
      const bool read = std::sscanf(l.c_str() + 5, "%7s %c %f", how, &axis, &by) == 3 && axis >= 'x' && axis <= 'z' && std::isfinite(by);
      const bool turn = std::string(how) == "turn", move = std::string(how) == "move";
      if (m.hctp && read && (turn || move) && by != 0.0f && std::fabs(by) <= (turn ? 20.0f : 1.0f)) m.bend = axis - 'x' + (turn ? 1 : 4), m.bend_step = by;
      else REXLOG_WARN("[svr2011] weapon mods: {} - {} is left out (turn or move, x y or z, 20 degrees or 1 at most a hit)", m.folder, l);
    }
    if (l.rfind("sounds=", 0) == 0) m.sounds = std::atoi(l.c_str() + 7);
    static constexpr const char* kOwnSounds[svr2011::kWeaponSounds] = {"sound_hit=", "sound_drop=", "sound_break="};
    for (size_t k = 0; k < std::size(kOwnSounds); ++k) {  // (a player's mod only: a room's has its game's, hctp/audio.cpp)
      if (l.rfind(kOwnSounds[k], 0) != 0) continue;
      if (m.hctp) REXLOG_WARN("[svr2011] weapon mods: {} - {} is left out (a backstage room's own weapon)", m.folder, l);
      else m.own_sounds[k] = l.substr(std::strlen(kOwnSounds[k]));
    }
    if (l.rfind("pose=", 0) == 0 && !m.hctp) {  // (a player's mod only, see weapon_mods.h)
      static constexpr const char* kStates[svr2011::kWeaponStates] = {"floor", "pickup", "hold", "walk", "run", "swing", "throw", "setup"};
      bool given[svr2011::kWeaponStates] = {};
      std::stringstream parts(l.substr(5));
      for (std::string part; std::getline(parts, part, ';');) {
        std::stringstream in(part);
        std::string name;
        if (!(in >> name)) continue;
        float v[6] = {};
        int n = 0;
        while (n < 6 && in >> v[n]) ++n;
        std::string rest;
        in.clear();
        bool good = !(in >> rest);
        for (int k = 0; k < n; ++k) good = good && std::isfinite(v[k]) && (k < 3 || std::fabs(v[k]) <= 200.0f);
        const auto state = std::find_if(std::begin(kStates), std::end(kStates), [&](const char* s) { return name == s; }) - std::begin(kStates);
        if (good && name == "blend" && n == 1 && v[0] >= 0.0f && v[0] <= 60.0f) m.pose_blend = int(v[0]);
        else if (good && state < svr2011::kWeaponStates && (n == 3 || n == 6)) {
          for (int k = 0; k < 3; ++k) m.pose[size_t(state)].turn[k] = std::fmod(v[k], 360.0f), m.pose[size_t(state)].move[k] = v[3 + k];
          given[state] = true;
        } else
          REXLOG_WARN("[svr2011] weapon mods: {} - pose part '{}' is left out (a state with 3 or 6 numbers, moves within 200; blend 0 to 60)", m.folder, part);
      }
      // (a simple mod names one: the walk is the hold's and the run the walk's where they have none of their own)
      if (!given[3]) m.pose[3] = m.pose[2];
      if (!given[4]) m.pose[4] = m.pose[3];
      for (const auto& p : m.pose)
        for (int k = 0; k < 3; ++k) m.posed = m.posed || p.turn[k] != 0.0f || p.move[k] != 0.0f;
    }
    if (l.rfind("pool=", 0) == 0) {
      m.extreme = l.find("extreme") != std::string::npos;
      m.backstage = l.find("backstage") != std::string::npos;
    }
  }
  for (const auto& h : hits)
    if (h[3] > 0.0f) m.hits.push_back(h);
  if (m.hctp && !m.hits.empty()) {  // (hctp/weaponuse.cpp lays a room's weapon down by like='s first one)
    REXLOG_WARN("[svr2011] weapon mods: {} - hit1= to hit5= are left out (a backstage room's own weapon)", m.folder);
    m.hits.clear();
  }
  if (m.like <= 0) {
    REXLOG_WARN("[svr2011] weapon mods: {} has no like=<a stock weapon> in its manifest: left out", m.folder);
    svr2011::StartupFailed(m.folder, "its manifest names no weapon to build on (like=) - left out");
    return false;
  }
  return true;
}

// A weapon's pack (m.path), checked; false: left out, said why. m.kb and the first parts of m.key.
bool ReadPack(svr2011::WeaponMod& m, svrfmt::Bytes& p) {
  if (!svrfmt::ReadFile((fs::path(m.path) / "weapon.pac").string(), p) || !svrfmt::IsPach(svrfmt::Unpack(p))) {
    REXLOG_WARN("[svr2011] weapon mods: {} - weapon.pac is no weapon pack (a PACH): left out", m.folder);
    svr2011::StartupFailed(m.folder, "its weapon file (weapon.pac) is not a weapon - left out");
    return false;
  }
  // Its model (entry 0) must be a SvR2011 JBOY: WWE '13 / 2K14 ones (0xB8-byte meshes, a material name at +0x7C)
  // crash the game as it makes the weapon.
  if (const char* why = svrfmt::BadWeaponModel(svrfmt::Unpack(p))) {
    REXLOG_WARN("[svr2011] weapon mods: {} - weapon.pac's model {}: left out", m.folder, why);
    return false;
  }
  m.kb = svrfmt::WeaponKb(svrfmt::Unpack(p));
  uint64_t h = 0xCBF29CE484222325ull;  // (FNV-1a of the pack as stored)
  for (uint8_t b : p) h = (h ^ b) * 0x100000001B3ull;
  m.key = fmt::format("{}\t{:016X}\t{}", m.folder, h, m.like);
  return true;
}

// A folder of the rooms' own weapons: each on its place (weapon_places.h).
RoomSet ReadSet(const fs::path& in) {
  RoomSet set;
  set.dir = in;
  std::error_code ec;
  std::vector<fs::directory_entry> folders;
  for (const auto& e : fs::directory_iterator(in, ec))
    if (fs::exists(e.path() / "weapon.pac", ec)) folders.push_back(e);
  std::sort(folders.begin(), folders.end(), [](const auto& a, const auto& b) { return a.path().filename().string() < b.path().filename().string(); });
  for (size_t n = 0; n < folders.size(); ++n) {
    svr2011::WeaponMod m;
    m.folder = m.name = folders[n].path().filename().string();
    m.path = folders[n].path().string();
    m.hctp = true;
    m.id = svr2011::SetPlace(n, kFirstId, kLastId);
    if (!svr2011::IsModOn(folders[n])) continue;
    if (!m.id) {
      REXLOG_WARN("[svr2011] weapon mods: {} is left out - {} has more than {} weapons", m.folder, in.string(), kLastId - kFirstId + 1);
      svr2011::StartupFailed(m.folder, fmt::format("a backstage weapon is missing: a room holds {} of its own", kLastId - kFirstId + 1));
    } else if (ReadManifest(m)) {
      set.mods.push_back(std::move(m));
    }
  }
  return set;
}

}  // namespace

// The game's own code tests a weapon's number for values from 185 to 201 (sub_82278BE0: its collision switched off; sub_82281408: 194 has
// one small hit ball in place of all its own, 198 and 200 a flag on theirs; sub_821D0A68: from 200 up a motion switch isn't set as an act
// ends). 2011 has no weapon of its own past 150: whoever has such a number is a mod or a room's weapon, and that number is only the place it
// got - another one on another PC. So at these tests each of them is a plain one, as 160 to 184 always were. No option: it changes play.
// [C asm; written 25 Dec, potential until it is played]
static void PlainWeapon(PPCRegister& number) {
  const uint32_t id = number.u32;
  if (id > uint32_t(kFirstId) && id <= uint32_t(kLastId) && WeaponOn(g_set, int(id))) number.u64 = uint32_t(kFirstId);
}
void PlainWeapon_8227978C(PPCRegister& r11) { PlainWeapon(r11); }
void PlainWeapon_82281560(PPCRegister& r10) { PlainWeapon(r10); }
void PlainWeapon_822818EC(PPCRegister& r5) { PlainWeapon(r5); }
void PlainWeapon_8228190C(PPCRegister& r11) { PlainWeapon(r11); }
void PlainWeapon_821D0EEC(PPCRegister& r11) { PlainWeapon(r11); }

namespace svr2011 {

void NameAccessLeftOut();

void SetWeaponModsMemory(rex::memory::Memory* memory) { g_memory = memory; }

bool SetMatchDesk(int part, const std::filesystem::path& file) {
  if (part < 0 || part > 1) return false;
  svrfmt::Bytes p;
  const char* fault = nullptr;
  std::string name;
  if (!file.empty()) {
    name = (file.parent_path().filename() / file.filename()).string();
    std::error_code ec;
    if (const auto size = fs::file_size(file, ec); ec || size > kDeskMost) fault = ec ? "it can't be read" : "it is bigger than 1 MB";
    else if (!svrfmt::ReadFile(file.string(), p)) fault = "it can't be read";
    else p = svrfmt::Unpack(p), fault = DeskPackFault(part, p);
  }
  if (fault) p.clear();
  std::lock_guard lock(g_desk_mutex);
  static std::string told[2];  // (a file once, not at every match)
  if (fault && told[part] != name) REXLOG_WARN("[svr2011] weapon mods: the arena's own {} ({}) is left out, {} - the game's", kDeskName[part], name, fault);
  told[part] = fault ? name : std::string();
  g_desk[part].file = std::move(name), g_desk[part].pack = std::move(p);
  return !fault;
}

void LoadWeaponMods() {
  g_mods.clear(), g_sets.clear();
  g_set = -1;
  {
    std::lock_guard lock(g_hits_mutex);
    g_hits.clear();  // (they go by the mods' places in the lists)
  }
  {
    std::lock_guard lock(g_wpons_mutex);
    g_wpons.clear();
  }
  if (NoMods()) return;  // (Start Without Mods: no_mods.h)
  const fs::path dir = Game() / "Mods" / "Weapons";
  std::error_code ec;
  std::vector<fs::path> folders;
  if (fs::is_directory(dir, ec))
    for (const auto& e : fs::directory_iterator(dir, ec))
      if (svr2011::IsModOn(e) && fs::exists(e.path() / "weapon.pac", ec)) folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  // (the backstage rooms' own: only there when those rooms are)
  if (!svr2011::BackstageModsOff())
    for (const fs::path& in : svr2011::BackstageWeaponDirs(Game() / "Mods"))
      if (RoomSet set = ReadSet(in); !set.mods.empty() && g_sets.size() < size_t(kMostSets)) g_sets.push_back(std::move(set));
  if (folders.empty() && g_sets.empty()) return;
  auto ids = ReadIds(dir / "ids.txt");
  bool ids_changed = false;
  std::vector<std::pair<std::string, int>> taken_back;
  std::set<std::string> on;  // (the folders with a weapon to load)
  for (const auto& f : folders) on.insert(f.filename().string());
  // (up to 2.3.0's tests a room's weapon had a number in ids.txt as well: they are the player's mods' alone)
  for (const RoomSet& set : g_sets)
    for (const auto& m : set.mods)
      if (!fs::exists(dir / m.folder, ec) && ids.erase(m.folder)) ids_changed = true;
  std::string no_id;
  const std::set<int> by_number = WeaponIdsByNumber(rex::cvar::Query<std::string>("extreme_weapons"));
  for (const auto& f : folders) {
    WeaponMod m;
    m.folder = f.filename().string();
    m.name = m.folder;
    m.path = f.string();
    if (!ReadManifest(m)) continue;
    m.id = WeaponIdFor(ids, m.folder, kFirstId, kLastId, [&](const std::string& f) { return WeaponFolderThere(dir.parent_path(), f); },
                       [&](const std::string& f) { return on.count(f) > 0; }, by_number, taken_back, ids_changed);
    if (!m.id) {  // (every id belongs to a mod that is on)
      no_id += (no_id.empty() ? "" : ", ") + m.folder;
      svr2011::StartupFailed(m.folder, fmt::format("the game holds {} weapon mods - turn off one you don't use", kLastId - kFirstId + 1));
      continue;
    }
    g_mods.push_back(m);
  }
  if (!no_id.empty())
    REXLOG_WARN("[svr2011] weapon mods: {} are on and the game holds {} - left out: {}", folders.size(), kLastId - kFirstId + 1, no_id);
  if (!taken_back.empty()) {
    std::string names;
    for (const auto& [k, v] : taken_back) names += fmt::format("{}{} ({})", names.empty() ? "" : ", ", k, v);
    REXLOG_INFO("[svr2011] weapon mods: no free id - taken back from mods that are removed or off: {}", names);
  }
  if (ids_changed) {
    fs::create_directories(dir, ec);
    std::ofstream out(dir / "ids.txt", std::ios::trunc);
    for (const auto& [k, v] : ids) out << k << '\t' << v << '\n';
  }
  if (g_mods.empty() && g_sets.empty()) return;
  // The tables with the mods: built from the game's bgEtc.pac at each start (in memory only - its file is never
  // written, nor a copy of it).
  const fs::path src = Game() / "pac" / "bg" / "bgEtc.pac";
  svrfmt::Bytes data;
  svrfmt::Epac e;
  if (!svrfmt::ReadFile(src.string(), data) || !svrfmt::EpacRead(data, e)) {
    REXLOG_WARN("[svr2011] weapon mods: pac/bg/bgEtc.pac can't be read - no weapon mods");
    g_mods.clear(), g_sets.clear();
    return;
  }
  std::map<uint32_t, svrfmt::Bytes> packs;  // (by the number each has in our tables)
  for (auto& m : g_mods) {
    svrfmt::Bytes p;
    if (ReadPack(m, p)) {
      const char* why = nullptr;
      m.thrown = svrfmt::CanBeThrown(m.like, svrfmt::Unpack(p), &why);
      if (m.thrown) REXLOG_INFO("[svr2011] weapon mods: {} can be thrown (as weapon {})", m.folder, m.like);
      else REXLOG_INFO("[svr2011] weapon mods: {} isn't thrown: {}", m.folder, why ? fmt::format("its model has no bone {}", why) : fmt::format("the game doesn't throw weapon {}", m.like));
      packs[uint32_t(m.id)] = std::move(p);
    } else m.id = 0;
  }
  for (size_t k = 0; k < g_sets.size(); ++k) {
    auto& mods = g_sets[k].mods;
    for (auto& m : mods) {
      svrfmt::Bytes p;
      if (ReadPack(m, p)) packs[SetPack(int(k), m.id)] = std::move(p);
      else m.id = 0;
    }
    mods.erase(std::remove_if(mods.begin(), mods.end(), [](const WeaponMod& m) { return !m.id; }), mods.end());
  }
  // (a room's place that no mod of the player's has: a settings record all the same, written for its weapon in the room's match)
  std::set<int> spare;
  for (const RoomSet& set : g_sets)
    for (const auto& m : set.mods) spare.insert(m.id);
  std::vector<WponCopy> tables;
  bool table_done = false;
  for (const auto& g : e.groups) {
    if (g.type != "STG " && g.type != "STG3") continue;  // (matches and backstage areas)
    for (const auto& en : g.entries) {
      // (WPBS: STG's backstage weapons - the loader's second pass in a backstage match looks there)
      if (en.name != "WPON" && en.name != "WPBS") continue;
      std::vector<svrfmt::PachEntry> kids;
      if (!svrfmt::PachRead(svrfmt::Unpack(en.data), kids)) continue;
      for (auto& k : kids)
        if (k.id == kSettingsTable) {
          std::vector<WeaponMod> records = g_mods;
          for (const int id : spare)
            if (std::none_of(g_mods.begin(), g_mods.end(), [&](const WeaponMod& m) { return m.id == id; })) {
              WeaponMod m;
              m.folder = fmt::format("(place {})", id), m.id = id, m.like = kSpareLike;
              records.push_back(std::move(m));
            }
          const svrfmt::Bytes t = AddRecords(svrfmt::Unpack(k.data), records);
          std::copy(records.begin(), records.begin() + std::ptrdiff_t(g_mods.size()), g_mods.begin());
          if (t.empty()) {
            REXLOG_WARN("[svr2011] weapon mods: {} {}'s settings table not as expected", g.type, en.name);
            continue;
          }
          k.data = svrfmt::IsBpe(k.data) ? svrfmt::BpeEncode(t) : t;
          table_done = true;
        }
      for (const auto& [id, pack] : packs) {
        if (id <= uint32_t(kLastId) && std::none_of(g_mods.begin(), g_mods.end(), [&](const WeaponMod& m) { return uint32_t(m.id) == id; }))
          continue;  // (left out as its record was made)
        kids.erase(std::remove_if(kids.begin(), kids.end(), [&](const svrfmt::PachEntry& k) { return k.id == id; }), kids.end());
        kids.push_back({id, pack});
      }
      std::sort(kids.begin(), kids.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
      WponCopy c;
      c.group = (g.type == "STG " ? std::string("STG") : g.type) + "/" + en.name;
      c.data = svrfmt::PachWrite(kids);
      tables.push_back(std::move(c));
    }
  }
  g_mods.erase(std::remove_if(g_mods.begin(), g_mods.end(), [](const WeaponMod& m) { return !m.id; }), g_mods.end());
  if (tables.empty() || !table_done || (g_mods.empty() && g_sets.empty())) {
    REXLOG_WARN("[svr2011] weapon mods: bgEtc.pac not as expected ({} weapon tables) - no weapon mods", tables.size());
    g_mods.clear(), g_sets.clear();
    return;
  }
  {
    std::lock_guard lock(g_wpons_mutex);
    g_wpons = std::move(tables);
  }
  // (its settings record as made above - like='s with break_hits= / sounds= and whatever key comes next - not the
  // manifest's lines: a key left out and the same value written out are the same weapon)
  for (auto& m : g_mods) m.key += fmt::format("\t{:08X}", m.play);
  std::string list;
  for (const auto& m : g_mods) list += (list.empty() ? "" : ", ") + m.name + " (" + std::to_string(m.id) + ", like " + std::to_string(m.like) + ")";
  REXLOG_INFO("[svr2011] weapon mods: {} ({} weapon tables): {}", g_mods.size(), g_wpons.size(), list);
  for (const RoomSet& set : g_sets) {
    list.clear();
    for (const auto& m : set.mods) list += fmt::format("{}{} ({}, like {})", list.empty() ? "" : ", ", m.folder, m.id, m.like);
    REXLOG_INFO("[svr2011] weapon mods: the rooms' own in {}: {}: {}", set.dir.parent_path().filename().string(), set.mods.size(), list);
  }
  NameAccessLeftOut();
}

// (with backstage access on: the player's mods whose number a room's weapon has, in the start-up list; the log says it at the match again)
void NameAccessLeftOut() {
  if (!BackstageAccessOn()) return;
  for (const auto& m : g_mods)
    for (const RoomSet& s : g_sets)
      if (std::any_of(s.mods.begin(), s.mods.end(), [&](const WeaponMod& r) { return r.id == m.id; })) {
        svr2011::StartupFailed(m.name, "not in matches with backstage access: too many weapon mods are on, and a backstage weapon needs its place - turn off one you don't use");
        break;
      }
}

const std::vector<WeaponMod>& WeaponMods() { return g_mods; }

int RoomWeaponId(const std::string& folder, const std::string& row_dir) {
  const int set = SetOf(row_dir);
  if (set >= 0)
    for (const auto& m : g_sets[size_t(set)].mods)
      if (m.folder == folder) return m.id;
  for (const auto& m : g_mods)
    if (m.folder == folder && m.backstage) return WeaponOn(set, m.id) == &m ? m.id : 0;  // (0: its place is the room's in there)
  return 0;
}

bool ModWeapon(uint32_t id) { return id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) && WeaponOn(g_set, int(id)); }

uint32_t ThrownAs(uint32_t id) {
  const int set = g_set;
  const WeaponMod* m = (set < 0 || (g_access && !HctpInRoomMatch())) && id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(set, int(id)) : nullptr;
  return m && !m->hctp && m->thrown ? uint32_t(m->like) : 0;
}

bool PlayersWeaponHere(const uint8_t* base, uint32_t id) {
  const int set = AccessSet(base);
  const WeaponMod* m = set >= 0 ? WeaponOn(set, int(id)) : nullptr;
  return !m || !m->hctp;
}

bool RoomsOwnWeapon(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && m->hctp;
}

bool RoomsWeaponLit(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && m->hctp && m->lit;
}

bool RoomsWeaponBend(uint32_t id, int* kind, float* step) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  if (!m || !m->hctp || !m->bend) return false;
  *kind = m->bend, *step = m->bend_step;
  return true;
}

bool RoomsWeaponIs(uint32_t id, const char* folder) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && m->hctp && m->folder == folder;
}

bool PlayersWeaponIs(uint32_t id, const std::string& folder) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && !m->hctp && m->folder == folder;
}

const WeaponMod* PosedWeapon(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && !m->hctp && m->posed ? m : nullptr;
}

const WeaponMod* OwnSoundWeapon(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  if (!m || m->hctp) return nullptr;
  for (const std::string& s : m->own_sounds)
    if (!s.empty()) return m;
  return nullptr;
}

uint32_t WeaponSoundNumber(const uint8_t* base, uint32_t id, uint32_t at) {
  const uint32_t o = Be32(base + kSettings);
  const uint8_t* e = o ? EntryOf(base + o + 8, base + Be32(base + o), Be32(base + o + 4), int(id)) : nullptr;
  return e && at + 2 <= kEntry ? uint32_t(e[at]) << 8 | e[at + 1] : 0;
}

float RoomsWeaponDamage(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m && m->hctp ? m->damage : -1.0f;
}

float WeaponDamageFactor(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  return m ? m->factor : 1.0f;
}

uint32_t WeaponSame(uint32_t id) {
  const WeaponMod* m = id >= uint32_t(kFirstId) && id <= uint32_t(kLastId) ? WeaponOn(g_set, int(id)) : nullptr;
  if (!m) return id;
  uint32_t h = 2166136261u;  // (FNV-1a)
  for (const char c : m->folder) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}

int WeaponModId(const std::string& folder) {
  // (a ring match loaded with a room: that room's row. g_active_row alone was -1 there, so no weapon of the room had a number: 27 Dec, B3 on m21)
  const auto& rows = BackstageRows();
  const int row = g_active_row >= 0 ? g_active_row : HctpRoomRow();
  return row >= 0 && size_t(row) < rows.size() ? RoomWeaponId(folder, rows[size_t(row)].dir) : 0;
}

}  // namespace svr2011
