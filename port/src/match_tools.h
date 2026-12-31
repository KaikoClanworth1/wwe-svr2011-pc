// WWE SmackDown vs. Raw 2011 - more match types, based on Chanakya's match
// tools (the match rules and screens of the WWE13 Mode add-in and the Match
// Editor, rebuilt here on the port's own hooks): what they share.
//
// Their names and descriptions are one table (match_tools.cpp): menu.pac
// names a text by its string id, MatchTypeString (match_types.cpp) asks here
// for the ids from kMatchToolsText on.
#pragma once

#include <cstdint>
#include <string>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// String ids: a label, then its description.
constexpr uint32_t kMatchToolsText = 0x0FA0B180;
enum MatchToolsText : uint32_t {
  kTurmoilLabel = kMatchToolsText,  // GAUNTLET TURMOIL (gauntlet_eliminator.cpp)
  kTurmoilText,
  kPickFallsLabel,  // PICK THE FALLS (three_stages.cpp): a label and a description per ring - normal, TLC, the cell
  kPickFallsText,
  kPickFallsTlcLabel,
  kPickFallsTlcText,
  kPickFallsCellLabel,
  kPickFallsCellText,
  kMoreMatchesLabel,  // ONE ON ONE -> MORE MATCHES (match_types.cpp)
  kMoreMatchesText,
  kClockLabel,  // DEFEAT THE CLOCK (defeat_clock.cpp)
  kClockText,
  kIQuitLabel,  // I QUIT (iquit.cpp)
  kIQuitText,
  kKingLabel,  // KING OF THE RING (king_of_the_ring.cpp)
  kKingText,
  kTeamText,  // the team and handicap matches: a label and a description each, in kTeamRows' order (team_matches.h: the first 21)
  kTeamTextLast = kTeamText + 2 * 21 - 1,
  kMatchToolsTextEnd
};

// The text of such an id as a guest string (0: not one of these).
uint32_t MatchToolsString(uint32_t id, rex::memory::Memory* memory);
// The same as plain text (null: not one of these).
const char* MatchToolsName(uint32_t id);

// The match that is set up is one of these types: DEFEAT THE CLOCK, I QUIT, GAUNTLET TURMOIL, KING OF THE RING, PICK THE
// FALLS, a team or handicap match (match_types.cpp, at each set-up; a REMATCH keeps it). No BACKSTAGE ACCESS in them yet
// (backstage_choice.cpp). `match`: the match object set up (sub_827374A0's r3), 0 the last one.
bool MatchToolsMatch(uint32_t match = 0);
void SetMatchToolsMatch(uint32_t match, bool on);

// How a player's controller calls a button ('A', 'B', 'X', 'Y'): CROSS on a PlayStation one, its key on the keyboard.
std::string ButtonName(uint32_t player, char button);

}  // namespace svr2011
