// CREATE AN ENTRANCE: which attire's entrance the editor makes (per-attire entrances, docs/ENTRANCE_ATTIRES.md).
//
// The EASY / ADVANCED popup (sub_8245E6B8) gets a row of the port's under its two: "< ATTIRE n >" in the popup's own
// look, LEFT / RIGHT through the superstar's own attires. A takes the popup's row (EASY / ADVANCED CREATION) with
// that attire: the editor then makes that attire's entrance (superstar_mods.cpp: the slot wears it, its own block is
// edited and SAVE keeps it in <saves>\.entrances\attires.bin; attire 1 is the superstar's own entrance as before).
#pragma once

#include <cstdint>

struct ImFont;
namespace rex::input {
class InputSystem;
}
namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

void InstallCaeAttireOverlay(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input);
void SetCaeAttireFont(ImFont* font);

// The popup is up for superstar `id` with these attires (bit 0 = attire 1): the row shows ATTIRE 1.
void CaeAttirePopup(uint32_t id, uint32_t attire_mask);
// The attire CREATE AN ENTRANCE's editor makes for `id` (1-4): what the row showed when A took the popup; 1 when
// none (or another superstar). Ends with CaeAttireEnd (the editor left, a match).
uint32_t CaeAttireChosen(uint32_t id);
void CaeAttireEnd();
// Once a frame, on the game's thread (frame_rate.cpp): the row's LEFT / RIGHT / A / B while the popup is up.
void CaeAttireFrame();

}  // namespace svr2011
