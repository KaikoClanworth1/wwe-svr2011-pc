// WWE SmackDown vs. Raw 2011 - CREATE MODES -> SUPERSTAR LOOKS (suggestion 0df1ea): a stock superstar's attire gets
// parts of a Created Superstar (hair, chin beard, hats, glasses... - the model parts), with their colours and a
// position / size nudge. Written to the player's own Mods\StockLooks\looks.txt (stock_looks.h); built at the next
// start. Saves are only read (the .cas files, for the parts and colours).
//
// Three columns: SUPERSTAR (LB / RB: its attire), CREATED SUPERSTAR (LB / RB: ORIGINAL / ATTIRE 1-3), PARTS (A:
// on / off) with the nudge rows under them (LEFT / RIGHT). X saves the look, Y removes it, B goes back. Keyboard:
// arrows, Enter, PageUp / PageDown (LB / RB), S, Delete, Esc; touch: tap a row, the footer's buttons.
#pragma once

#include <cstdint>

struct ImFont;

namespace rex::ui {
class ImGuiDrawer;
}
namespace rex::input {
class InputSystem;
}
namespace rex::memory {
class Memory;
}

namespace svr2011 {

// (memory: the row's label is made in guest memory, in the game's language)
void InstallStockLooksPage(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input, rex::memory::Memory* memory);
void SetStockLooksPageFonts(ImFont* menu, ImFont* title);
// base: guest memory (the roster's names).
void OpenStockLooksPage(uint8_t* base);
bool StockLooksPageHoldsInput();

// The menu: CREATE MODES' row (match_types.cpp adds it after CREATE A MOVE-SET) and its label (menu_hooks.cpp's
// string lookup: 0 for other ids).
constexpr uint32_t kStockLooksLabel = 0x0FA0B203;
constexpr uint32_t kCreateModesGroup = 0x04, kStockLooksRow = 6;
uint32_t StockLooksString(uint32_t id);

}  // namespace svr2011
