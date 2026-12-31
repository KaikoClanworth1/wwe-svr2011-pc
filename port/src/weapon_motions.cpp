// WWE SmackDown vs. Raw 2011 - a weapon mod's own motions (weapon_motions.h): the sets of this start.

#include "weapon_motions.h"

#include <algorithm>
#include <atomic>
#include <bitset>
#include <fstream>
#include <sstream>

#include <rex/logging.h>

#include "p2p.h"
#include "weapon_mods.h"

namespace {

struct State {
  std::vector<svr2011::WeaponMotionSet> sets;
  std::bitset<256> types;
  int by_x[256];
};
// (set at start, read by the game's threads: one made whole and then shown; an older one is never freed - a start
// makes one or two)
std::atomic<const State*> g_state{nullptr};

}  // namespace

namespace svr2011 {

void SetWeaponMotionSets(std::vector<WeaponMotionSet> sets) {
  auto* s = new State;
  std::fill(std::begin(s->by_x), std::end(s->by_x), -1);
  for (auto& set : sets) {
    if (set.x < kWeaponMotionFirstX || set.x > kWeaponMotionLastX || set.type < 0 || set.type > 127 || set.ids.empty())
      continue;
    std::sort(set.ids.begin(), set.ids.end());
    set.ids.erase(std::unique(set.ids.begin(), set.ids.end()), set.ids.end());
    s->by_x[set.x] = int(s->sets.size());
    s->types.set(size_t(set.type));
    s->sets.push_back(std::move(set));
  }
  for (const auto& set : s->sets)
    REXLOG_INFO("[svr2011] weapon motions: {} - {} motion ids as x {} (its like's type {})", set.folder, set.ids.size(),
                set.x, set.type);
  g_state.store(s->sets.empty() ? nullptr : s, std::memory_order_release);
  if (s->sets.empty()) delete s;
}

bool SaveWeaponMotionSets(const std::filesystem::path& file, const std::vector<WeaponMotionSet>& sets) {
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  for (const auto& s : sets) {
    out << s.folder << '\t' << s.x << '\t' << s.type << '\t';
    for (uint16_t id : s.ids) out << id << ' ';
    out << '\n';
  }
  return bool(out);
}

bool LoadWeaponMotionSets(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  std::vector<WeaponMotionSet> sets;
  for (std::string l; in && std::getline(in, l);) {
    const size_t a = l.find('\t'), b = a == std::string::npos ? a : l.find('\t', a + 1),
                 c = b == std::string::npos ? b : l.find('\t', b + 1);
    if (c == std::string::npos) continue;
    WeaponMotionSet s;
    s.folder = l.substr(0, a);
    s.x = std::atoi(l.c_str() + a + 1);
    s.type = std::atoi(l.c_str() + b + 1);
    std::istringstream ids(l.substr(c + 1));
    for (unsigned id; ids >> id;) s.ids.push_back(uint16_t(id));
    sets.push_back(std::move(s));
  }
  const bool any = !sets.empty();
  SetWeaponMotionSets(std::move(sets));
  return any;
}

bool WeaponMotionType(uint32_t x) {
  const State* s = g_state.load(std::memory_order_acquire);
  return s && x < 256 && s->types.test(x);
}

int WeaponMotionX(int weapon_id, int type, uint32_t id) {
  const State* s = g_state.load(std::memory_order_acquire);
  if (!s || P2POnlineMode()) return -1;
  for (const auto& set : s->sets) {
    // (by the number as this match has it - weapon_mods.h: WeaponModId answers for a backstage row only, so with it no weapon mod
    // had its own motions in an ordinary match: found by Main reading 8e9e8de1, 27 Dec)
    if (set.type != type || weapon_id <= 0 || !PlayersWeaponIs(uint32_t(weapon_id), set.folder)) continue;
    return std::binary_search(set.ids.begin(), set.ids.end(), uint16_t(id)) ? set.x : -1;
  }
  return -1;
}

bool WeaponMotionAny() { return g_state.load(std::memory_order_acquire) != nullptr; }

int WeaponMotionLikeType(uint32_t x) {
  if (x < uint32_t(kWeaponMotionFirstX) || x > uint32_t(kWeaponMotionLastX)) return -1;
  const State* s = g_state.load(std::memory_order_acquire);
  return s && s->by_x[x] >= 0 ? s->sets[size_t(s->by_x[x])].type : -1;
}

}  // namespace svr2011
