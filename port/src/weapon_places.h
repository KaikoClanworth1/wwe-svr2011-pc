// WWE SmackDown vs. Raw 2011 - the backstage rooms' own weapons and the 42 weapon places (160-201). A set is one folder of them
// (Mods/Backstage/_hctp_weapons, or a package's own weapons/): in a match in its rooms its weapons have the places from the last one down,
// by folder name, on every game alike; every other match has the player's mods on all 42. The packs of a set lie in our weapon tables under
// numbers of their own, which the game's search is sent to in such a match; the settings, which the game reads once, are written afresh.
// No game parts in here: tools/dev/test_weapon_places.cpp runs it alone.
#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace svr2011 {

constexpr uint32_t kSetPacks = 1000;  // (set s, place p: number kSetPacks * (s + 1) + p; the game's own go to 150, then from 40000)
constexpr int kMostSets = 30;

inline uint32_t SetPack(int set, int place) { return kSetPacks * uint32_t(set + 1) + uint32_t(place); }
inline bool IsSetPack(uint32_t id, int first, int last) {
  return id >= kSetPacks && id < kSetPacks * uint32_t(kMostSets + 1) && int(id % kSetPacks) >= first && int(id % kSetPacks) <= last;
}

// The place of a set's weapon n (by folder name; one that is switched off keeps its place), 0: none left.
inline int SetPlace(size_t n, int first, int last) { return n < size_t(last - first + 1) ? last - int(n) : 0; }

// Which of `sets` (weapon folders) a row's match uses, the row's data in `row`: the nearest one up from there; -1: none.
inline int SetOfRow(const std::vector<std::filesystem::path>& sets, const std::filesystem::path& row) {
  const std::filesystem::path end = row.root_path();
  for (std::filesystem::path p = row.lexically_normal(); !p.empty(); p = p.parent_path()) {
    for (size_t i = 0; i < sets.size(); ++i)
      if (sets[i].parent_path().lexically_normal() == p) return int(i);
    if (p == end || p == p.parent_path()) break;
  }
  return -1;
}

// The folder of a row's weapon `name`, as the row's match has it: in its own set alone, whatever other mods bring under the same name.
// Empty: its set doesn't have it, or it is switched off there. (A folder without any weapon in it is no set: weapon_mods.cpp ReadSet)
inline std::filesystem::path RoomWeapon(std::vector<std::filesystem::path> sets, const std::filesystem::path& row, const std::string& name) {
  std::error_code ec;
  std::erase_if(sets, [&](const std::filesystem::path& set) {
    for (std::filesystem::directory_iterator d(set, ec), end; !ec && d != end; d.increment(ec))
      if (std::filesystem::exists(d->path() / "weapon.pac", ec) && !std::filesystem::exists(d->path() / "disabled", ec)) return false;
    return true;
  });
  const int set = SetOfRow(sets, row);
  if (set < 0) return {};
  const std::filesystem::path p = sets[size_t(set)] / name;
  return std::filesystem::exists(p / "weapon.pac", ec) && std::filesystem::exists(p / "manifest.txt", ec) && !std::filesystem::exists(p / "disabled", ec)
             ? p
             : std::filesystem::path();
}

// The game's settings object (made once by sub_8227FC68 / sub_8227F790): +0 the entries, 40 bytes each, +4 how many, +8 for each weapon id
// (0-201) the number of its entry. An entry: u16 id * 10, u8 the type of its motions (+2), u8 hits before it breaks (+3), u8 weight (+4), f32 damage (+8),
// five u16 sounds (+12), then the hit spheres: their numbers in the object's list (+22, five a variant) and how many (+37, one a variant).
constexpr size_t kEntry = 40;

inline const uint8_t* EntryOf(const uint8_t* index, const uint8_t* entries, uint32_t count, int id) {
  if (id < 0 || id > 201 || index[id] >= count) return nullptr;
  const uint8_t* e = entries + kEntry * index[id];
  return (e[0] << 8 | e[1]) == id * 10 ? e : nullptr;
}

// The entry the game would have made of a mod's record (weapon_mods.cpp AddRecords): like='s, the first variant only, with its own values.
struct EntryValues {
  int place = 0, grip = 0, break_hits = -1;
  float damage = -1.0f;
  int weight = -1;
};
inline void MakeEntry(uint8_t* out, const uint8_t* like, const uint8_t* sounds, const EntryValues& v) {
  uint8_t e[kEntry];
  std::memcpy(e, like, kEntry);
  std::memset(e + 27, 0, 10), std::memset(e + 38, 0, 2);
  e[0] = uint8_t(v.place * 10 >> 8), e[1] = uint8_t(v.place * 10);
  if (v.grip > 0) e[2] = uint8_t(v.grip);
  if (v.break_hits >= 0) e[3] = uint8_t(v.break_hits);
  if (v.weight >= 0) e[4] = uint8_t(v.weight);
  if (v.damage >= 0.0f) {
    const uint32_t d = std::bit_cast<uint32_t>(v.damage);
    e[8] = uint8_t(d >> 24), e[9] = uint8_t(d >> 16), e[10] = uint8_t(d >> 8), e[11] = uint8_t(d);
  }
  if (sounds) std::memcpy(e + 12, sounds + 12, 10);
  std::memcpy(out, e, kEntry);
}

}  // namespace svr2011
