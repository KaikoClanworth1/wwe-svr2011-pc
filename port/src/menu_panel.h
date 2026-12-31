// WWE SmackDown vs. Raw 2011 - a small panel over the match menus: what a match type's row lets the player choose
// before the match (THREE STAGES OF HELL's falls, ...), shown while the cursor is on that row. Up to a few lines, one
// of them the chosen one: X goes to the next, LB / RB change it, or a click / tap on any line's arrows; A plays the row
// as always. The three buttons are kept from the game while it shows.
#pragma once

#include <cstdint>
#include <string>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// A panel: made once, never freed (it registers itself). All but the constructor run on the drawing thread.
class MenuPanel {
 public:
  MenuPanel();
  virtual ~MenuPanel() = default;
  // The rows it belongs to, by their label's string id (match_tools.h); asked with the row the cursor is on.
  virtual bool For(uint32_t label) = 0;
  virtual int Lines() = 0;
  virtual std::string Name(int line) = 0;
  virtual std::string Value(int line) = 0;
  virtual void Step(int line, int by) = 0;  // (-1 / +1)
  virtual void Gone() {}                    // the cursor left its row (or the row was picked): the time to save
};

void InstallMenuPanels(rex::ui::ImGuiDrawer* drawer);

// The match menus' rows with a panel (match_types.cpp, each time it makes the table).
void MenuPanelRowsClear();
void MenuPanelRowAdd(uint32_t group, uint32_t row, uint32_t label);

// Player 1's buttons each controller reading (frame_rate.cpp): what the game gets of them.
uint16_t MenuPanelPad(uint16_t buttons);
// A click or tap, fractions of the 16:9 picture; true: it was on an arrow.
bool MenuPanelTap(float x, float y);

}  // namespace svr2011
