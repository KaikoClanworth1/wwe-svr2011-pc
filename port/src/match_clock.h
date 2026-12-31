// WWE SmackDown vs. Raw 2011 - the MATCH CLOCK (OPTIONS -> GAME, off by default): the match's time in a corner.
#pragma once

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

void InstallMatchClock(rex::ui::ImGuiDrawer* drawer);

}  // namespace svr2011
