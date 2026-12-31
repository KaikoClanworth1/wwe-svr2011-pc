// Backstage access in an online match (online_access.h): when the way backstage opens, worked out without any game parts, so that it can be
// tested alone (tools/dev/test_online_access.cpp).
//
// The room's objects are there at another moment in each game, so "mine are there" can't open the way: it has to open in both at the same
// step of the match. Two parts:
// - each game tells the others, by message, what it has loaded for the trip (its answer) and which load of theirs it has heard of;
// - a game that has the same answer from everybody puts a mark into the pad word it sends. Every game takes the same words at the same step,
//   so the step at which the last player's mark is in is the same everywhere: there it opens. A message lost or late only makes it later.
// The mark: a word's top byte is the right stick, 0 at rest, else 8 and up (sub_8221B378 [C asm]: 8 to 15 for a light push, up to 128 to
// 255). 1 to 7 never come from the game. It is taken out again before the game sees the word.
// The same the other way: a game whose room has gone puts the other mark in, and at the step it comes the way shuts everywhere, for this match.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace svr2011::access {

constexpr uint32_t kMark = 5, kGone = 6;

struct Answer {
  uint32_t load = 0;   // the sender's load this is about (0: none)
  uint32_t heard = 0;  // the load of mine it had heard of
  std::string text;
};

struct Way {
  uint32_t load = 0;    // this game's, another number for each match (0: no access in this match)
  std::string mine;     // ("": not there yet)
  std::map<uint64_t, Answer> theirs;
  std::array<bool, 8> said{};  // (by the player's place in the match)
  bool open = false;
  bool shut = false;   // (somebody's room has gone)
  bool gone = false;   // (this game's)
  uint32_t clock = 0;  // (the match's, at the last step)

  // (at another moment in each game: so what the steps count starts afresh in Step, not here)
  void Begin(uint32_t number) { load = number, mine.clear(), theirs.clear(), gone = false; }
  void Gone() {
    if (load && !mine.empty()) gone = true, mine.clear();
  }
  void Heard(uint64_t who, Answer a) {
    if (load && a.load) theirs[who] = std::move(a);
  }
  // Everybody has what I have, and says so of this match of mine.
  bool Same(const std::vector<uint64_t>& others) const {
    if (!load || mine.empty() || others.empty()) return false;
    for (const uint64_t x : others) {
      const auto it = theirs.find(x);
      if (it == theirs.end() || it->second.heard != load || it->second.text != mine) return false;
    }
    return true;
  }
  // The word this game sends.
  uint32_t Put(uint32_t word, bool same) const {
    if (!load || shut) return word;
    if (gone) return (word & 0x00FFFFFFu) | kGone << 24;  // (at once, a held stick or not: every game gets this word, so it lets go in all of them)
    return same && !open && !(word >> 24) ? word | kMark << 24 : word;
  }
  // A word as it comes, in every game at the same step: as the game would have had it.
  uint32_t Take(uint32_t place, uint32_t word) {
    const uint32_t top = word >> 24;
    if (!top || top >= 8) return word;
    if (top == kMark && place < said.size()) said[place] = true;
    if (top == kGone) shut = true;
    return word & 0x00FFFFFFu;
  }
  // ... and after all of a step's words (places: a bit for each that came). now: the match's clock, the same at a step in every game. It stands at 0
  // before the bell: until then what came was the last match's, or of a game that hasn't come to this one yet.
  void Step(uint32_t places, uint32_t now) {
    if (!places) return;
    const bool anew = !now || now < clock;
    clock = now;
    if (anew) said = {}, open = shut = false;
    if (shut) open = false;
    if (anew || open || shut) return;
    for (uint32_t i = 0; i < said.size(); ++i)
      if ((places >> i & 1) && !said[i]) return;
    open = true;
  }
};

inline std::vector<uint8_t> Write(uint8_t kind, uint64_t session, uint64_t from, const Way& w) {
  std::vector<uint8_t> o{kind};
  const auto put = [&](uint64_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; --i) o.push_back(uint8_t(v >> (8 * i)));
  };
  const size_t n = w.mine.size() < 1000 ? w.mine.size() : 1000, k = w.theirs.size() < 8 ? w.theirs.size() : 8;
  put(session, 8), put(from, 8), put(w.load, 4), put(k, 1);
  size_t i = 0;
  for (const auto& [who, a] : w.theirs)
    if (i++ < k) put(who, 8), put(a.load, 4);
  put(n, 2), o.insert(o.end(), w.mine.begin(), w.mine.begin() + long(n));
  return o;
}
// (what another PC sent: nothing in it is trusted to be there)
inline bool Read(const uint8_t* p, size_t size, uint64_t me, uint64_t* session, uint64_t* from, Answer* a) {
  size_t at = 1;
  bool ok = size > 1;
  const auto get = [&](int bytes) {
    uint64_t v = 0;
    if (!(ok = ok && size - at >= size_t(bytes))) return v;
    for (int i = 0; i < bytes; ++i) v = v << 8 | p[at++];
    return v;
  };
  *session = get(8), *from = get(8), a->load = uint32_t(get(4)), a->heard = 0;
  const size_t k = size_t(get(1));
  if (!ok || k > 8) return false;
  for (size_t i = 0; i < k; ++i) {
    const uint64_t who = get(8);
    const uint32_t load = uint32_t(get(4));
    if (ok && who == me) a->heard = load;
  }
  const size_t n = size_t(get(2));
  if (!ok || n > 1000 || size - at < n) return false;
  a->text.assign(reinterpret_cast<const char*>(p + at), n);
  return a->load != 0;
}

}  // namespace svr2011::access
