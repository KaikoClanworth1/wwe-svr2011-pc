// WWE SmackDown vs. Raw 2011 - DEFEAT THE CLOCK (ONE ON ONE -> MORE MATCHES), based on Chanakya's match tools: a
// normal match player 1 has to win in time - see defeat_clock.cpp.
#pragma once

#include <cstdint>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// A match is set up: it is one, or not (match_types.cpp).
void DefeatClockSetup(bool on);
// Each world update.
void DefeatClockUpdate(uint8_t* base);
// The time over the match, and the row's panel.
void InstallDefeatClock(rex::ui::ImGuiDrawer* drawer);

// Its time is on the screen (the MATCH CLOCK stays away).
bool DefeatClockShown();

}  // namespace svr2011
