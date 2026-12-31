// WWE SmackDown vs. Raw 2011 - character select: BACK picks a random superstar.
//
// Based on Chanakya's match tools (their random superstar button). A press opens the "M" tile's list (managers.cpp)
// with one superstar in it, drawn from those this player may choose: A takes them, BACK draws another, B goes back to
// the grid. Offline only. Setting random_superstar_button. BACK + another button isn't a press (the online overlay's
// BACK + RB).
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// Each controller reading (frame_rate.cpp), as the game gets it.
void RandomPickPad(uint32_t user, const uint8_t* state);
// The select cursor's per-frame update, after the game's own (mystery_opponent.cpp's hook of sub_82465038).
void RandomPickFrame(PPCContext& ctx, uint8_t* base, uint32_t cursor);
void InstallRandomPick(rex::ui::ImGuiDrawer* drawer);

// managers.cpp: a random superstar shown in the "M" list for this cursor (0: none - no such tile on this grid).
bool RandomPickPossible(PPCContext& ctx, uint8_t* base, uint32_t cursor);
uint32_t RandomPickShow(PPCContext& ctx, uint8_t* base, uint32_t cursor);

}  // namespace svr2011
