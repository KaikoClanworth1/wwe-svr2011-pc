// New titles' rows in Saves\titles.txt (title_new.cpp) - the reading and writing, with no game parts in here:
// tools/dev/test_title_rows.cpp runs them on made-up files. A row: <title's mod folder> TAB <holder> TAB <holder 2>
// TAB <number one contender>, each "-" (nobody), a game id, or "m:<superstar mod folder>" (its id can change).
// A superstar mod that is off or deleted this run (as mod_ids.txt): its text is kept as read and written back while
// that place is still empty; a new champion (or contender) meanwhile replaces it. A tag title with one holder away
// keeps both as read and stands vacant here.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "universe_ids_core.h"

namespace svr2011::title_rows {

constexpr uint32_t kNone = 0x200;
using IdOf = std::function<uint32_t(const std::string& folder)>;  // a superstar mod's id this run, 0: not here
using FolderOf = std::function<std::string(uint32_t id)>;          // the mod at an id, "": a game superstar

// One place (holder 1, holder 2, contender): its id this run, and the text kept for a mod that is away.
struct Place {
  uint32_t id = kNone;
  std::string away;
};

inline Place ReadPlace(const std::string& s, const IdOf& id_of) {
  Place p;
  if (s.empty() || s == "-") return p;
  if (s.rfind("m:", 0) == 0) {
    p.id = id_of(s.substr(2));
    if (!p.id) p.id = kNone, p.away = s;  // (off or deleted: the title stands empty, the name is kept)
    return p;
  }
  char* end = nullptr;
  const unsigned long v = std::strtoul(s.c_str(), &end, 10);
  p.id = end && end != s.c_str() && v < kNone ? uint32_t(v) : kNone;
  return p;
}

// A place as the file has it: while it is empty, what was read for a mod away.
inline std::string PlaceText(uint32_t id, const std::string& away, const FolderOf& folder_of) {
  if (id == kNone) return away.empty() ? "-" : away;
  const std::string mod = folder_of(id);
  return mod.empty() ? std::to_string(id) : "m:" + mod;
}

// A row's line split: false for a line that isn't one (a #card row too: card_a / card_b are its fields then).
inline bool SplitRow(const std::string& line_in, std::string& folder, std::string& a, std::string& b, std::string& c) {
  std::string line = line_in;
  while (!line.empty() && line.back() == '\r') line.pop_back();
  std::vector<std::string> f;
  for (size_t at = 0;;) {
    const size_t tab = line.find('\t', at);
    f.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
    if (tab == std::string::npos) break;
    at = tab + 1;
  }
  if (f.size() < 3 || f[0].empty()) return false;
  folder = f[0], a = f[1], b = f[2], c = f.size() > 3 ? f[3] : std::string();
  return true;
}

// A title's three places from its row. A tag title with either holder away: both kept as read, both empty here
// (a team of one would hold it otherwise).
struct Held {
  Place p[3];
};
inline Held ReadRow(const std::string& a, const std::string& b, const std::string& c, bool tag, const IdOf& id_of) {
  Held h;
  h.p[0] = ReadPlace(a, id_of), h.p[1] = ReadPlace(b, id_of), h.p[2] = ReadPlace(c, id_of);
  if (!tag) {
    h.p[1] = Place();
  } else if (!h.p[0].away.empty() || !h.p[1].away.empty()) {
    for (int i = 0; i < 2; ++i) {
      const std::string& s = i == 0 ? a : b;
      h.p[i].id = kNone;
      h.p[i].away = (s.empty() || s == "-") ? std::string() : s;
    }
  }
  return h;
}

// A title with no row yet: its maker's first champion (champion_id=, "a,b" a tag title). A superstar mod not here:
// vacant, the text kept - it holds the title once that mod is there (nobody having won it meanwhile).
inline Held Seed(const std::string& first, bool tag, const IdOf& id_of) {
  Held h;
  if (first.empty()) return h;
  const size_t comma = first.find(',');
  const std::string a = first.substr(0, comma), b = comma == std::string::npos ? std::string() : first.substr(comma + 1);
  if (tag && b.empty()) return h;  // (a tag title needs both: vacant)
  h = ReadRow(a, tag ? b : std::string(), std::string(), tag, id_of);
  return h;
}

// The rows of the old file that stay as they are: titles not installed now (the mod switched off and on again keeps
// its holders). #card rows go: the save names this run's cards only.
inline std::vector<std::string> KeptLines(const std::string& text, const std::function<bool(const std::string&)>& installed) {
  std::vector<std::string> keep;
  size_t at = 0;
  while (at < text.size()) {
    size_t e = text.find('\n', at);
    if (e == std::string::npos) e = text.size();
    std::string l = text.substr(at, e - at);
    at = e + 1;
    while (!l.empty() && l.back() == '\r') l.pop_back();
    const std::string folder = l.substr(0, l.find('\t'));
    if (!folder.empty() && folder != "#card" && !installed(folder)) keep.push_back(l);
  }
  return keep;
}

inline std::string RowLine(const std::string& folder, const uint32_t id[3], const std::string away[3], const FolderOf& folder_of) {
  return folder + '\t' + PlaceText(id[0], away[0], folder_of) + '\t' + PlaceText(id[1], away[1], folder_of) + '\t' +
         PlaceText(id[2], away[2], folder_of);
}

// ---- #card rows and superstar mods away (universe_ids_core.h) ------------------------------------------------------
// A card on a new title is saved as a plain card plus a #card row. When someone on it is a mod away this run,
// universe_ids gives the card a stand-in (or leaves the away id); were the row put on, the stand-in could win the
// belt. So a #card row goes on its card only when its title's holder isn't kept for a mod away and nobody on the card
// is away - whichever of the two loads came first: the card is judged by the save's own ids (universe_ids' parts
// undone) and mod_ids.txt, never by what memory shows.

// A person (the save's own id v at field off) is a superstar mod away this run - as ids::MakePlan decides it: a
// line for the field whose mod isn't here (one that moved to another id follows it: here; with Mods\Superstars
// missing, unreadable or empty, none is), every lined mod while World::mods_there is false (the core's block - the
// game no longer sets it), or no line and an empty mod-pool slot.
inline bool PersonAway(uint32_t off, uint32_t v, const ids::IdLines& lines, const ids::World& w,
                       const std::set<uint32_t>& empty_pool) {
  if (v >= kNone) return false;
  const auto it = lines.find(off);
  const bool line = it != lines.end() && it->second.first == v && !it->second.second.empty();
  if (!w.mods_there) return line;
  const std::string now = w.folder_at ? w.folder_at(v) : std::string();
  if (line) {
    if (now == it->second.second) return false;
    const uint32_t n = w.id_of ? w.id_of(it->second.second) : 0;
    return !(n && n != v);
  }
  if (!now.empty()) return false;
  return empty_pool.count(v) != 0;
}

// The save's own ids on a card (card: its offset in the save image) - memory with universe_ids' parts undone.
inline std::array<uint32_t, 6> CardIds(const uint8_t* save, uint32_t card, const std::vector<ids::Unit>& units) {
  std::array<uint32_t, 6> out{};
  for (uint32_t k = 0; k < 6; ++k) {
    const uint32_t f = card + 16 + k * 12;
    out[k] = ids::Rd16(save + f);
    for (const ids::Unit& u : units)  // (as BeforeSave decides: the original while memory still has what was put)
      if (u.off == f && u.orig.size() == 2 && u.ours.size() == 2 && out[k] == ids::Rd16(u.ours.data()))
        out[k] = ids::Rd16(u.orig.data());
  }
  return out;
}

inline bool CardAway(const uint8_t* save, uint32_t card, const std::vector<ids::Unit>& units, const ids::IdLines& lines,
                     const ids::World& w, const std::set<uint32_t>& empty_pool) {
  const auto people = CardIds(save, card, units);
  for (uint32_t k = 0; k < 6; ++k)
    if (PersonAway(card + 16 + k * 12, people[k], lines, w, empty_pool)) return true;
  return false;
}

// The card a #card row was saved for, to know it again: its 88 bytes with the title and its bit left out (bytes 1 and
// 4: what the row puts on) and the people as the save has them (universe_ids' parts undone). Taken when the row is
// first judged; a card whose bytes differ later (its night played, a new card booked at that index, another save) is
// not that card - the row is dropped for good.
inline std::vector<uint8_t> CardSig(const uint8_t* save, uint32_t card, const std::vector<ids::Unit>& units) {
  std::vector<uint8_t> sig(save + card, save + card + 88);
  sig[1] = 0, sig[4] = 0;
  const auto people = CardIds(save, card, units);
  for (uint32_t k = 0; k < 6; ++k) ids::Wr16(sig.data() + 16 + k * 12, people[k]);
  return sig;
}

// The signature as titles.txt keeps it beside a #card row ("#card TAB index TAB folder TAB hash"): 16 hex digits.
inline std::string CardHash(const std::vector<uint8_t>& sig) {
  uint64_t h = 1469598103934665603ull;  // (FNV-1a)
  for (uint8_t b : sig) h = (h ^ b) * 1099511628211ull;
  char out[17];
  std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(h));
  return out;
}

// What a #card row does on an ask. ok: -1 not judged, 0 dropped, 1 on. has_hash: the row's hash is known (from the file,
// or - a row from before hashes - the card's when first judged). same: the card in memory has it. cards_in: the save's
// cards are known to be in memory (the load hook, or Universe booking from them).
enum class RowStep { kWait, kJudge, kKeep, kDrop };
inline RowStep CardRowStep(int ok, bool has_hash, bool same, bool cards_in) {
  if (ok == 0) return RowStep::kDrop;
  if (ok < 0) return !has_hash || same ? RowStep::kJudge : cards_in ? RowStep::kDrop : RowStep::kWait;
  return same ? RowStep::kKeep : RowStep::kDrop;
}

// A #card row is put on its card this run only when neither its title's holder nor anyone on the card is away. Not
// put on, the card plays as an ordinary match (a stand-in as usual); the next save has no #card row for it - one
// defence less.
inline bool CardRowApplies(bool holder_away, bool someone_away) { return !holder_away && !someone_away; }

}  // namespace svr2011::title_rows
