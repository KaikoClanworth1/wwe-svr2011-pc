// WWE SmackDown vs. Raw 2011 - two sound options for matches (OPTIONS -> GAME), both off by default. Based on Chanakya's
// match tools (their entrance music on entry and dynamic crowd).
//
// THEME ON ENTRY (match_entry_theme, seconds): whoever comes into a running match - a gauntlet's next one, an entrant,
// somebody who interferes - gets the first 5, 10 or 15 seconds of their theme, once a match. Not when the game plays one
// itself (the Royal Rumble), and not at a tag.
// CROWD BUILDS UP (match_crowd): extra cheers of the game's own, louder and more often as the match goes on and after
// near falls.
// Offline only; the time is the match's own frame count, so a pause stops it.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

void InstallMatchSounds(rex::memory::Memory* memory);
// Each world update (match_types.cpp MatchTypesUpdate).
void MatchSoundsUpdate(PPCContext& ctx, uint8_t* base);
// Every sound event the game posts by name (superstar_mods.cpp's hook of sub_82BEC030).
void MatchSoundsEvent(const char* e);

}  // namespace svr2011
