// BACKSTAGE ACCESS in the practice ring (docs/BACKSTAGE_ACCESS.md) - see practice_access.cpp.
#pragma once

#include <cstdint>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// The row in MY WWE > PRACTICE ARENA (LB / RB).
void InstallPracticeAccess(rex::ui::ImGuiDrawer* drawer);
// Player 1's buttons as the game last read them.
void PracticeAccessPad(uint16_t buttons);
// Each update of the world, practice ring or not (hctp_room.cpp's HctpRoomUpdate).
void PracticeAccessUpdate(uint8_t* base);

}  // namespace svr2011
