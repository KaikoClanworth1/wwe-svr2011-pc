// The save's superstar-mod ids while their mods are away (universe_ids.h) - the decisions, with no game parts in
// here: tools/dev/test_universe_ids.cpp runs them on a made-up save image. `save` is the save image (the game's
// *0x82E407B4 onward, big-endian u16 ids).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace svr2011::ids {

constexpr uint32_t kNobody = 0x200;
constexpr uint32_t kTeams = 0xF5C8, kTeamSize = 270, kTeamCount = 70;
constexpr uint32_t kHolders = 0x7CD70, kTitles = 14;
constexpr uint32_t kP = 0x364B4, kCards = kP + 14942, kList = kP + 20808, kListRows = 240;
constexpr uint32_t kImageSize = kHolders + kTitles * 4;  // (what a test image must hold at least)

inline uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline void Wr16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

// The save's superstar-id fields (the same list as superstar_mods.cpp's IdFields - refs.bin's).
inline const std::vector<uint32_t>& Fields() {
  static const std::vector<uint32_t> f = [] {
    std::vector<uint32_t> v;
    for (uint32_t t = 0; t < kTeamCount; ++t)
      for (uint32_t k = 0; k < 5; ++k) v.push_back(kTeams + t * kTeamSize + 2 + k * 2);
    for (uint32_t k = 0; k < kTitles * 2; ++k) v.push_back(kHolders + k * 2);
    for (uint32_t c = kCards; c + 88 <= kList; c += 88)
      for (uint32_t k = 0; k < 6; ++k) v.push_back(c + 16 + k * 12);
    for (uint32_t k = 0; k < kListRows; ++k) v.push_back(kList + k * 12), v.push_back(kList + k * 12 + 2);
    return v;
  }();
  return f;
}
inline bool InTeams(uint32_t off) { return off >= kTeams && off < kTeams + kTeamCount * kTeamSize; }
inline bool InHolders(uint32_t off) { return off >= kHolders && off < kHolders + kTitles * 4; }

inline std::string Kind(uint32_t off) {
  char b[64];
  if (InHolders(off)) std::snprintf(b, sizeof b, "title %u holder %u", (off - kHolders) / 4, (off - kHolders) / 2 % 2);
  else if (InTeams(off)) std::snprintf(b, sizeof b, "team %u", (off - kTeams) / kTeamSize);
  else if (off >= kCards && off < kList) std::snprintf(b, sizeof b, "card %u person %u", (off - kCards) / 88, (off - kCards) % 88 / 12 - 1);
  else if (off >= kList && off < kList + kListRows * 12) std::snprintf(b, sizeof b, "list %u", (off - kList) / 12);
  else std::snprintf(b, sizeof b, "field %05X", off);
  return b;
}

// mod_ids.txt: "<field hex>\t<id>\t<folder>[\t<base>]" a line, '#' a note. base: the mod's base superstar when the line
// was written (from 2.3.0's second step on; 0 / missing in an older line) - a card's stand-in once the mod is gone.
struct IdLine {
  uint32_t first = 0;   // (the id the field held)
  std::string second;   // (the mod's folder)
  uint32_t base = 0;    // (its base superstar, 0 not known)
  bool operator==(const IdLine& o) const { return first == o.first && second == o.second && base == o.base; }
};
using IdLines = std::map<uint32_t, IdLine>;
inline IdLines ParseIds(const std::string& text) {
  IdLines out;
  std::istringstream in(text);
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == '\n')) l.pop_back();
    const size_t a = l.find('\t'), b = a == std::string::npos ? a : l.find('\t', a + 1);
    if (l.empty() || l[0] == '#' || b == std::string::npos) continue;
    const size_t c = l.find('\t', b + 1);
    IdLine line;
    line.first = uint32_t(std::strtoul(l.substr(a + 1, b - a - 1).c_str(), nullptr, 10));
    line.second = l.substr(b + 1, c == std::string::npos ? std::string::npos : c - b - 1);
    if (c != std::string::npos) line.base = uint32_t(std::strtoul(l.c_str() + c + 1, nullptr, 10));
    const uint32_t off = uint32_t(std::strtoul(l.substr(0, a).c_str(), nullptr, 16));
    if (off <= kImageSize - 2) out[off] = line;  // (a damaged file: never a field past the save image)
  }
  return out;
}

// What this run has: the mod in a slot ("" none), a folder's id now (0 not installed / off), the mod pool's empty
// slots (asked only when needed), and whether Mods\Superstars is there and can be read (`why` when not).
struct World {
  std::function<std::string(uint32_t)> folder_at;
  std::function<uint32_t(const std::string&)> id_of;
  std::function<std::set<uint32_t>()> empty_pool;
  // A card's stand-in for an away mod (a card can't hold nobody: the card's result reads each person's record -
  // sub_825B7E00 - and 0x200 has none): the mod's base superstar if it is there, usable and of the mod's gender, else
  // 0 (the card is left as the save has it). folder "" - not known.
  // base: the line's base superstar (0 none) - used when the folder is gone.
  std::function<uint32_t(const std::string& folder, uint32_t base)> stand_in;
  // An installed mod's base superstar (0 none), for mod_ids.txt.
  std::function<uint32_t(uint32_t id)> base_at;
  bool mods_there = true;
  std::string why;
};

// Mods\Superstars as this run finds it - for the log only ("" there and readable). The game's pass is an ordinary
// one in every case: which mod is where comes from the mods the game loaded (none when the folder is missing,
// unreadable or empty); mod_ids.txt and pool_placeholders.bin are in Saves\.universe, not under Mods; and the save
// gets every original back before the writer (BeforeSave). A block (World::mods_there false - Plan::blocked) left the
// save's ids on the empty slots' placeholders, and the game's own night dropped such a member from its team for good
// (Main, 2.3.0: a missing folder lost carlito's team with Kane) - so the game never asks for one now.
inline std::string ModsFolderNote(bool there, bool readable) {
  return !there ? "Mods\\Superstars is not there" : !readable ? "Mods\\Superstars could not be read" : "";
}

// A part of the save the running game sees otherwise: a team's count and members (12 B), a title's two holders
// (4 B), a card person or a list id (2 B).
struct Unit {
  uint32_t off = 0;
  std::vector<uint8_t> orig, ours;
  std::string what, folders;
  std::map<uint32_t, std::string> field_folder;  // (each field's mod as the save names it: mod_ids.txt keeps it)
  std::map<uint32_t, uint32_t> field_base;       // (and its base superstar, as the line had it)
  bool late = false;      // (the late-written block: the title holders)
  bool restored = false;  // (the originals are in memory for the writer)
};

struct Plan {
  std::vector<Unit> units;
  std::vector<std::string> log;
  int moved = 0, away = 0, emptied = 0, drift = 0, stood_in = 0, cards_left = 0;
  bool blocked = false;  // (World::mods_there false while the save names mods - the game no longer asks: ModsFolderNote)
  // Lines understood but not acted on - a card left as the save has it, or every line of a blocked session: no part
  // carries their mod, so IdsText keeps them as they are while their field still holds that id (Main: without this
  // the next save dropped them, or wrote the slot's new mod on them).
  IdLines kept;
};

// The pass over a loaded save: what each field should show while playing. Nothing is written.
inline Plan MakePlan(const uint8_t* save, const IdLines& ids, const World& w) {
  Plan plan;
  if (!w.mods_there) {
    bool names = false;
    for (const auto& [off, line] : ids) names |= !line.second.empty() && Rd16(save + off) == line.first;
    if (names) plan.blocked = true, plan.log.push_back(w.why + " - the save names mods: nothing changed");
    for (const auto& [off, line] : ids)
      if (!line.second.empty()) plan.kept[off] = line;
    return plan;
  }
  std::map<uint32_t, uint32_t> see;
  std::map<uint32_t, std::string> folder_of;
  std::map<uint32_t, uint32_t> base_of;
  std::set<uint32_t> empty_pool;
  bool pool_read = false;
  for (const uint32_t off : Fields()) {
    const uint32_t v = Rd16(save + off);
    if (v >= kNobody) continue;
    const auto it = ids.find(off);
    const bool line = it != ids.end() && it->second.first == v;
    if (it != ids.end() && !line && !it->second.second.empty()) ++plan.drift;
    const std::string now = w.folder_at(v);
    if (line && !it->second.second.empty()) {
      const std::string& was = it->second.second;
      if (now == was) continue;
      const uint32_t n = w.id_of(was);
      folder_of[off] = was, base_of[off] = it->second.base;
      if (n && n != v) {
        see[off] = n, ++plan.moved;
        plan.log.push_back(Kind(off) + " - mod '" + was + "' is id " + std::to_string(n) + " now (was " + std::to_string(v) + "): it follows");
      } else {
        see[off] = kNobody, ++plan.away;
        plan.log.push_back(Kind(off) + " - mod '" + was + "' " + (now.empty() ? "is not installed" : "is not in its slot (" + now + " is)") +
                           " - nobody while it is away (kept in the file)");
      }
      continue;
    }
    if (!now.empty()) continue;  // (a mod there and no line: as the save has it - who it was can't be known)
    if (!pool_read) empty_pool = w.empty_pool(), pool_read = true;
    if (empty_pool.count(v)) {
      see[off] = kNobody, ++plan.emptied;
      plan.log.push_back(Kind(off) + " - id " + std::to_string(v) + " is an empty mod slot and no line says whose it was - nobody while playing (kept in the file)");
    }
  }
  // cards: never nobody. A stand-in (not on a title card - a win there must not make it champion; not one already on
  // the card; two away people never the same one), else the card stays as the save has it.
  std::map<uint32_t, std::set<uint32_t>> taken;  // card -> people on it (and stand-ins given)
  for (auto it = see.begin(); it != see.end();) {
    const uint32_t off = it->first;
    if (off < kCards || off >= kList || it->second != kNobody) {
      ++it;
      continue;
    }
    const uint32_t card = kCards + (off - kCards) / 88 * 88;
    auto& on = taken[card];
    if (on.empty())
      for (uint32_t k = 0; k < 6; ++k) on.insert(Rd16(save + card + 16 + k * 12));
    const uint32_t away = Rd16(save + off);
    uint32_t sub = 0;
    std::string why;
    if (save[card + 4] & 1) why = "a title match - the card stays as it is";
    else if (!w.stand_in || !(sub = w.stand_in(folder_of[off], base_of[off]))) why = "no stand-in (the mod's base superstar not known or not usable) - the card stays as it is";
    else if (on.count(sub)) why = "its stand-in " + std::to_string(sub) + " is on the card already - the card stays as it is", sub = 0;
    if (!sub) {
      plan.log.push_back(Kind(off) + ": " + why);
      ++plan.cards_left;
      if (!folder_of[off].empty()) plan.kept[off] = IdLine{away, folder_of[off], base_of[off]};
      it = see.erase(it);
      continue;
    }
    on.insert(sub);
    it->second = sub, ++plan.stood_in;
    plan.log.push_back(Kind(off) + " - stand-in " + std::to_string(sub) + " for " + std::to_string(away) + " while playing (the card's own id kept in the file)");
    ++it;
  }
  if (plan.drift)
    plan.log.push_back(std::to_string(plan.drift) + " line(s) of mod_ids.txt no longer match the save (another copy of it) - those fields left alone");
  std::set<uint32_t> teams, titles;
  for (const auto& [off, v] : see) {
    if (InTeams(off)) teams.insert((off - kTeams) / kTeamSize);
    else if (InHolders(off)) titles.insert((off - kHolders) / 4);
    else {
      Unit u;
      u.off = off, u.what = Kind(off), u.folders = folder_of[off];
      u.field_folder[off] = folder_of[off], u.field_base[off] = base_of[off];
      u.orig = {save[off], save[off + 1]};
      u.ours = {uint8_t(v >> 8), uint8_t(v)};
      plan.units.push_back(u);
    }
  }
  for (const uint32_t t : teams) {  // (the others move up, as DropRepeatedMembers does; the count follows)
    Unit u;
    u.off = kTeams + t * kTeamSize;
    const uint8_t* p = save + u.off;
    u.orig.assign(p, p + 12);
    std::vector<uint32_t> keep;
    const uint32_t count = Rd16(p);
    for (uint32_t k = 0; k < 5; ++k) {
      const uint32_t f = u.off + 2 + k * 2, id = Rd16(p + 2 + k * 2);
      if (id >= kNobody) continue;
      const auto s = see.find(f);
      const uint32_t shown = s == see.end() ? id : s->second;
      if (shown < kNobody) keep.push_back(shown);
      if (s != see.end()) u.folders += (u.folders.empty() ? "" : ", ") + folder_of[f], u.field_folder[f] = folder_of[f], u.field_base[f] = base_of[f];
    }
    u.ours.assign(12, 0);
    const uint32_t n = std::min<uint32_t>(count, uint32_t(keep.size()));
    Wr16(u.ours.data(), n);
    for (uint32_t k = 0; k < 5; ++k) Wr16(u.ours.data() + 2 + k * 2, k < keep.size() ? keep[k] : kNobody);
    u.what = "team " + std::to_string(t) + " (" + std::to_string(n) + " of " + std::to_string(count) + " members while playing)";
    plan.units.push_back(u);
  }
  for (const uint32_t t : titles) {  // (a tag title with one holder away: both or neither)
    Unit u;
    u.off = kHolders + t * 4, u.late = true;
    const uint8_t* p = save + u.off;
    u.orig.assign(p, p + 4);
    const uint32_t a = Rd16(p), b = Rd16(p + 2);
    const auto sa = see.find(u.off), sb = see.find(u.off + 2);
    uint32_t na = sa == see.end() ? a : sa->second, nb = sb == see.end() ? b : sb->second;
    if (b != kNobody && (na == kNobody) != (nb == kNobody)) na = nb = kNobody;
    u.ours.assign(4, 0);
    Wr16(u.ours.data(), na), Wr16(u.ours.data() + 2, nb);
    u.what = "title " + std::to_string(t) + (na == kNobody ? " (vacant while playing)" : " (its holders' new ids)");
    for (const uint32_t f : {u.off, u.off + 2})
      if (see.count(f)) u.folders += (u.folders.empty() ? "" : " ") + folder_of[f], u.field_folder[f] = folder_of[f], u.field_base[f] = base_of[f];
    plan.units.push_back(u);
  }
  return plan;
}

inline void PutUnits(uint8_t* save, const std::vector<Unit>& units) {
  for (const Unit& u : units) std::memcpy(save + u.off, u.ours.data(), u.ours.size());
}

// Before the writer: the originals back where the running game still has what we put; a part changed since (the
// player's or the game's new value) is saved as it is and leaves the list. Returns the parts put back.
inline int BeforeSave(uint8_t* save, std::vector<Unit>& units, std::vector<std::string>& log) {
  int n = 0;
  for (auto it = units.begin(); it != units.end();) {
    uint8_t* p = save + it->off;
    if (std::memcmp(p, it->ours.data(), it->ours.size()) != 0) {
      log.push_back(it->what + " was changed while playing - the new value is saved (" + it->folders + " not put back)");
      it = units.erase(it);
      continue;
    }
    std::memcpy(p, it->orig.data(), it->orig.size());
    it->restored = true, ++n, ++it;
  }
  return n;
}

// After the writer: "nobody" again; returns the parts that didn't take it.
inline int AfterSave(uint8_t* save, std::vector<Unit>& units) {
  int bad = 0;
  for (Unit& u : units) {
    if (!u.restored) continue;
    std::memcpy(save + u.off, u.ours.data(), u.ours.size());
    u.restored = false;
    bad += std::memcmp(save + u.off, u.ours.data(), u.ours.size()) != 0;
  }
  return bad;
}

// The loader's late write: a late part back as the file has it - ours again. Returns how many.
inline int LateWrite(uint8_t* save, const std::vector<Unit>& units) {
  int n = 0;
  for (const Unit& u : units)
    if (u.late && u.orig != u.ours && std::memcmp(save + u.off, u.orig.data(), u.orig.size()) == 0)
      std::memcpy(save + u.off, u.ours.data(), u.ours.size()), ++n;
  return n;
}

// mod_ids.txt for the save as it is written (the originals in): each field naming a mod, and the mod - from the
// parts kept for an away mod, else a kept line (Plan::kept) while the field still holds its id, else the slot's mod now.
inline std::string IdsText(const uint8_t* save, const std::vector<Unit>& units, const World& w, int* lines = nullptr,
                           const IdLines* kept = nullptr) {
  std::map<uint32_t, std::string> known;
  std::map<uint32_t, uint32_t> known_base;
  for (const Unit& u : units) {
    for (const auto& [off, folder] : u.field_folder) known[off] = folder;
    for (const auto& [off, b] : u.field_base) known_base[off] = b;
  }
  std::string text = "# universe_ids.cpp: the save's fields that name a superstar mod (field\tid\tfolder\tbase)\n";
  int n = 0;
  for (const uint32_t off : Fields()) {
    const uint32_t v = Rd16(save + off);
    if (v >= kNobody) continue;
    const auto k = known.find(off);
    const auto kl = kept ? kept->find(off) : IdLines::const_iterator();
    const bool held = kept && kl != kept->end() && k == known.end() && kl->second.first == v;
    const std::string folder = k != known.end() ? k->second : held ? kl->second.second : w.folder_at(v);
    if (folder.empty()) continue;
    const auto kb = known_base.find(off);
    const uint32_t base = kb != known_base.end() ? kb->second : held ? kl->second.base : w.base_at ? w.base_at(v) : 0;
    char b[24];
    std::snprintf(b, sizeof b, "%05X\t%u\t", off, v);
    text += b + folder + "\t" + std::to_string(base) + "\n", ++n;
  }
  if (lines) *lines = n;
  return text;
}

}  // namespace svr2011::ids
