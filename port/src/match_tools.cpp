// WWE SmackDown vs. Raw 2011 - more match types, based on Chanakya's match
// tools (see match_tools.h): their texts.
#include "match_tools.h"

#include <cstring>
#include <iterator>
#include <map>
#include <mutex>

#include <rex/cvar.h>
#include <rex/system/xmemory.h>

#include "pad_types.h"
#include "team_matches.h"
#include "util.h"

namespace svr2011 {

namespace {
constexpr const char* kText[] = {
    "GAUNTLET TURMOIL",
    "Six superstars, each on his own: two start, and when one is beaten the next comes in. The last one left wins.",
    "PICK THE FALLS",
    "Three Stages of Hell your way: choose each fall. LB / RB: the fall's rule, X: the next fall.",
    "PICK THE FALLS: TLC",
    "Three falls you choose, with tables, ladders and the prize there. LB / RB: the fall's rule, X: the next fall.",
    "PICK THE FALLS: CELL",
    "Three falls you choose, inside Hell in a Cell. LB / RB: the fall's rule, X: the next fall.",
    "MORE MATCHES",
    "More matches, and MATCH CREATOR.",
    "DEFEAT THE CLOCK",
    "Win before the time runs out, or your opponent wins. LB / RB: the time.",
    "I QUIT",
    "Make your opponent say it: beat them down, stand over them and have the referee ask. No disqualifications.",
    "KING OF THE RING",
    "Win every round of the tournament. LB / RB: how many superstars; a tournament you started goes on.",
    "2 VS 2 VS 2",
    "Three teams of two, all six in the ring at once.",
    "2 VS 2 VS 2 CELL",
    "Three teams of two inside Hell in a Cell.",
    "2 VS 2 VS 2 LADDER",
    "Three teams of two in a Ladder match.",
    "3 VS 3 CELL",
    "Two teams of three inside Hell in a Cell, all six at once.",
    "3 VS 3 LADDER",
    "Two teams of three in a Ladder match, all six at once.",
    "1 ON 2 TABLE",
    "You against two opponents in a Table match.",
    "1 ON 2 LADDER",
    "You against two opponents in a Ladder match.",
    "1 ON 2 TLC",
    "You against two opponents in a TLC match.",
    "1 ON 2 CELL",
    "You against two opponents inside Hell in a Cell.",
    "1 ON 3 TABLE",
    "You against three opponents in a Table match.",
    "1 ON 3 LADDER",
    "You against three opponents in a Ladder match.",
    "1 ON 3 TLC",
    "You against three opponents in a TLC match.",
    "1 ON 3 CELL",
    "You against three opponents inside Hell in a Cell.",
    "1 ON 4",
    "You against four opponents, all at once.",
    "1 ON 4 LADDER",
    "You against four opponents in a Ladder match.",
    "1 ON 4 CELL",
    "You against four opponents inside Hell in a Cell.",
    "2 ON 3 LADDER",
    "Two against three in a Ladder match, all five at once.",
    "2 ON 3 CELL",
    "Two against three inside Hell in a Cell, all five at once.",
    "5-WAY",
    "Five superstars, each on their own.",
    "5-WAY LADDER",
    "Five superstars, each on their own, in a Ladder match.",
    "5-WAY CELL",
    "Five superstars, each on their own, inside Hell in a Cell.",
};
static_assert(std::size(kText) == kMatchToolsTextEnd - kMatchToolsText);
uint32_t g_text[std::size(kText)] = {};
std::mutex g_mutex;
std::map<uint32_t, bool> g_matches;  // by the match object (the game has a few)
uint32_t g_last = 0;
}  // namespace

bool MatchToolsMatch(uint32_t match) {
  std::lock_guard lock(g_mutex);
  const auto it = g_matches.find(match ? match : g_last);
  return it != g_matches.end() && it->second;
}
void SetMatchToolsMatch(uint32_t match, bool on) {
  std::lock_guard lock(g_mutex);
  g_matches[match] = on, g_last = match;
}

const char* MatchToolsName(uint32_t id) {
  return id < kMatchToolsText || id >= kMatchToolsTextEnd ? nullptr : kText[id - kMatchToolsText];
}

std::string ButtonName(uint32_t player, char button) {
  switch (PlayerPadType(player)) {
    case PadType::kPlayStation: return button == 'A' ? "CROSS" : button == 'B' ? "CIRCLE" : button == 'X' ? "SQUARE" : "TRIANGLE";
    case PadType::kKeyboard: {
      const std::string keys = rex::cvar::Query<std::string>("keybind_" + Lower(std::string(1, button)));
      if (const std::string first = Upper(keys.substr(0, keys.find(','))); !first.empty()) return first;
      break;
    }
    default: break;
  }
  return std::string(1, button);
}

uint32_t MatchToolsString(uint32_t id, rex::memory::Memory* memory) {
  if (!memory) return 0;
  if (const std::string text = TeamMatchText(id); !text.empty()) {
    static std::map<uint32_t, uint32_t> made;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    uint32_t& at = made[id];
    if (!at) {
      at = memory->SystemHeapAlloc(uint32_t(text.size() + 1));
      if (at) std::memcpy(memory->TranslateVirtual<char*>(at), text.c_str(), text.size() + 1);
    }
    return at;
  }
  if (id < kMatchToolsText || id >= kMatchToolsTextEnd) return 0;
  const uint32_t k = id - kMatchToolsText;
  if (!g_text[k]) {
    const uint32_t n = uint32_t(std::strlen(kText[k]) + 1);
    g_text[k] = memory->SystemHeapAlloc(n);
    if (g_text[k]) std::memcpy(memory->TranslateVirtual<char*>(g_text[k]), kText[k], n);
  }
  return g_text[k];
}

}  // namespace svr2011
