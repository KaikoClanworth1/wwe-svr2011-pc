// WWE SmackDown vs. Raw 2011 - the window sizes the screen offers (display_modes.cpp).
#pragma once

#include <vector>

namespace svr2011 {

struct DisplaySize {
  int w = 0, h = 0;
};

// The sizes the display `hwnd` is on reports to Windows (EnumDisplaySettings:
// distinct, at least 854 x 480 and at most the desktop's), with the desktop's
// own size; smallest first. Empty: use a fixed list (not Windows, Proton,
// fewer than two sizes). Test aid: SVR2011_TEST_DISPLAY_MODES=7680x4320,
// 5120x2880,... - that list (the largest is the desktop's).
std::vector<DisplaySize> DisplaySizes(void* hwnd);

// The refresh rate (Hz) of the display the game's window is on, as Windows has it set now; 0: not known (no window
// found, not Windows, Proton).
int GameDisplayRefreshHz();
// Android: GameDisplayRefreshHz is the screen's highest rate at its size (a phone's 90 / 120 / 144 Hz mode), the rate
// in-between frames can have; AskDisplayRate(hz) asks for the screen's mode nearest to `hz` while the game is in front
// (60: as without it - GameActivity). Elsewhere: nothing.
void AskDisplayRate(int hz);

}  // namespace svr2011
