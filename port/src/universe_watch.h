// WATCH in WWE Universe (universe_watch.cpp, EXTRA_UNIVERSE.md 44): with Extra Universe on, Y on a Universe match's
// VS screen plays the match CPU against CPU - everyone the CPU's, the result counting as a played match's.
//
// The game fields it uses were found by BryanCisf for his Universe mod (MIT): the select manager's controller records
// and the match build's two controller bytes per person.
#pragma once

#include <cstdint>

struct ImFont;
namespace rex::ui {
class ImGuiDrawer;
}
namespace rex::input {
class InputSystem;
}

namespace svr2011 {
void InstallUniverseWatch(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input);  // (the "Y WATCH" hint)
void SetUniverseWatchFonts(ImFont* menu);

// A match picked on the Universe hub's MATCHES list (A, universe_edit.cpp): its VS screen offers WATCH. An
// exhibition's VS screen is the same screen with the same tabs, so this is what tells them apart.
void UniverseWatchMatchPicked();
// The hub's MATCHES list on screen (universe_edit.cpp): a pick more than 2 s ago is over (left before the match).
void UniverseWatchListSeen(bool on_list);
// A match's people being built (sub_828BC5E8(match), before the game's): WATCH's CPU for everyone, once.
void UniverseWatchCommit(uint8_t* base, uint32_t match);
// Player 1's buttons as the game reads them (universe_edit.cpp's tick, the game thread): WATCH's Y - the game's own
// reading, so scripted input and every controller kind come with it.
void UniverseWatchPad(uint16_t buttons);
}  // namespace svr2011
