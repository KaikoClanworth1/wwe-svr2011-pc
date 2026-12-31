// WWE SmackDown vs. Raw 2011 - KING OF THE RING (ONE ON ONE -> MORE MATCHES): a knockout tournament of 4, 8 or 16.
//
// Based on Chanakya's match tools (the tournament and its bracket). Each round is a normal one on one (rule 0x00) from
// the row: the player picks their superstar, the opponent is the bracket's (mystery_opponent.h does the COM panel and
// the match's slot, without its secrecy). The other matches are drawn. A win goes on to the next round, a loss ends the
// tournament and the rest is drawn; a match with no winner is played again. Whoever the player picks has their place, so
// a Created Superstar can be used. The tournament is kept (setting king_of_the_ring_state) until it ends or a new one is
// started on the row's panel. Offline only.
// Test aids: SVR2011_TEST_MODE=king, SVR2011_TEST_KING=<4, 8 or 16>.
#pragma once

#include <cstdint>
#include <string>

namespace rex::memory {
class Memory;
}
namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

void InstallKingOfTheRing(rex::ui::ImGuiDrawer* drawer, rex::memory::Memory* memory);

// A match is set up (sub_827374A0): one of the tournament's.
void KingOfTheRingSetup(bool on);
// The opponent for this pick of the player's (their superstar id): a tournament is made if there is none to go on with.
uint32_t KingOfTheRingOpponent(uint8_t* base, uint32_t player);
// Their name, for the select and versus screens ("" before the player's first pick).
std::string KingOfTheRingOpponentName();
// The bracket over the loading screen (an ImGui foreground draw, display pixels).
void DrawKingOfTheRing(float display_w, float display_h);
// Each world update (match_types.cpp MatchTypesUpdate).
void KingOfTheRingUpdate(uint8_t* base);

}  // namespace svr2011
