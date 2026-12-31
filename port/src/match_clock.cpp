// WWE SmackDown vs. Raw 2011 - the MATCH CLOCK (OPTIONS -> GAME, off by default).
//
// Based on Chanakya's match tools (the idea and its place). The time since the bell, top right - top left with the
// performance overlay up there. It is the match's own frame count (60 a second, match_hud.h): a pause stops it, a
// REMATCH starts it over. It only shows: nothing in the match reads it. DEFEAT THE CLOCK has its own.
#include "match_clock.h"

#include <cstdint>
#include <string>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>

#include "defeat_clock.h"
#include "fps_overlay.h"
#include "hctp/slobber_anywhere.h"
#include "match_hud.h"

REXCVAR_DEFINE_BOOL(match_clock, false, "UI", "Show the match's time in a corner while a match runs (OPTIONS -> GAME)");

namespace {

class Hud final : public rex::ui::ImGuiDialog {
 public:
  explicit Hud(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!REXCVAR_GET(match_clock) || !svr2011::MatchHudVisible() || svr2011::DefeatClockShown() ||
        svr2011::hctp::AnywhereMatch())  // (its own clock counts over all its rooms)
      return;
    const uint32_t s = svr2011::MatchHudFrames() / 60;
    const std::string sec = std::to_string(s % 60);
    svr2011::DrawHudClock(io.DisplaySize.x, io.DisplaySize.y, std::to_string(s / 60) + ":" + (sec.size() < 2 ? "0" : "") + sec,
                          svr2011::PerfOverlayCorner() == 1);
  }
};

}  // namespace

namespace svr2011 {

void InstallMatchClock(rex::ui::ImGuiDrawer* drawer) { new Hud(drawer); }

}  // namespace svr2011
