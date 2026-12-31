// WWE SmackDown vs. Raw 2011 - the port's match HUD (Three Stages of Hell's
// score, the Slobber Knocker count): when it shows, and its look.
//
// It shows only while the match itself runs: in a match (frame_rate.h
// InMatch) and its clock (0x82E3CD0C, the match's frame count) going up -
// which it doesn't in the menus, select, entrances, pauses, replays and the
// end screens. Its look follows the game's own menus and versus screen: a
// slanted black panel with a white rim and a red edge, bold italic white
// text with a shadow.
#pragma once

#include <cstdint>
#include <string>

struct ImFont;
struct ImDrawList;

namespace svr2011 {

// Each world update (match_types.cpp MatchTypesUpdate): the clock.
void MatchHudTick(uint8_t* base);

// True while the match runs (see above).
bool MatchHudVisible();

// The match's frame count at the last update (60 a second from the bell).
uint32_t MatchHudFrames();

// The fonts (OnConfigureFonts; null: ImGui's).
void SetMatchHudFonts(ImFont* menu, ImFont* title);
// The menu font for a page of our own (ImGui's when there is none).
ImFont* MatchHudFont();

// A panel at the top centre of the game's 16:9 area: `left` (gold) and
// `right` (white), e.g. "THREE STAGES OF HELL", "1 - 0   FALL 2: FALLS COUNT
// ANYWHERE" (an ImGui foreground draw; the display size in pixels). `note`: a small line
// under it; `alarm`: `right` in red (a clock's last seconds).
void DrawHudPanel(float display_w, float display_h, const std::string& left, const std::string& right, const std::string& note = "",
                  bool alarm = false);

// A banner across the middle (a stage change): `big` over `sub`; `t` 0..1
// of its time (it slides in, holds, fades).
void DrawHudBanner(float display_w, float display_h, const std::string& big, const std::string& sub, float t);

// A small slanted tag in the game's menu style, its left end at `x`, centred on `y` (0..1 of the game's area).
void DrawHudTag(float display_w, float display_h, float x, float y, const std::string& text, float alpha);

// The match's time in the top right corner of the game's area (`left`: the top left).
void DrawHudClock(float display_w, float display_h, const std::string& time, bool left);

// A question over the lower middle of the picture: `title`, a bar filled to `value` (0..1, red) and a line under it
// (I QUIT: how close they are to giving in).
void DrawHudMeter(float display_w, float display_h, const std::string& title, float value, const std::string& note);

// Test aid SVR2011_TEST_HUD_SHOT=<path prefix>: a picture of the game's frame with the port's text over it, <prefix><n>.bmp,
// the first time each text shows (digits left out: not one a second). For drawings of one's own: call it after them.
void HudShot(const std::string& what, ImDrawList* list = nullptr);  // (list: a window's own, inside its Begin and End)

// An option row in the game's menu style (online PORT RULES): a slanted bar
// across the game's area at `y` (0..1 of its height), `label` (gold) on the
// left, "<  value  >" on the right, `note` (small, white) under it and a
// button legend under that; `highlight` draws its red edge brighter. The
// arrows' boxes (display pixels) come back for clicks / taps. `off`: nothing to choose now - greyed, no arrows.
struct HudRowHits {
  float left[4] = {}, right[4] = {};  // x0, y0, x1, y1
};
HudRowHits DrawHudRow(float display_w, float display_h, float y, const std::string& label, const std::string& value,
                      const std::string& note, const std::string& legend, bool off = false);

}  // namespace svr2011
