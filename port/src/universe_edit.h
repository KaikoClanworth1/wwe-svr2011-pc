// Extra Universe Mode: EDIT UNIVERSE in the WWE Universe hub's left menu, under MY WWE (docs/EXTRA_UNIVERSE.md 18).
// Its rows: EDIT SCHEDULE, EDIT SHOWS, EDIT CHAMPIONSHIPS, EDIT CUTSCENES, RESET UNIVERSE. Drawn with the hub's own
// sprites and texts (its layout's groups of 256-byte sprites), so it looks as the game's menu does. Only with the
// option extra_universe on.
#pragma once

#include <cstdint>

namespace rex::memory {
class Memory;
}
namespace rex::input {
class InputSystem;
}

namespace svr2011 {

void InstallUniverseEdit(rex::memory::Memory* memory, rex::input::InputSystem* input);

// As the game reads player 1's controller (frame_rate.cpp's hook; pad_state: the XINPUT_STATE it got, or null):
// the menu's sprites, and the buttons taken from the game while the cursor is in EDIT UNIVERSE.
// guest_context: the hook's PPCContext (for the top picture, made by the game's own functions).
void UniverseEditTick(uint8_t* base, uint8_t* pad_state, void* guest_context);

// The Universe hub's menu is on the screen (as of the last pad reading).
bool UniverseEditHubUp();

// The game sees an idle controller: the cursor is in EDIT UNIVERSE, or about to step into it.
bool UniverseEditHoldsInput();

}  // namespace svr2011
