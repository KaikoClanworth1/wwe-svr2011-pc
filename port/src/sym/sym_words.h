// SmackDown! Shut Your Mouth's words at a match's end (sym_words.cpp).
#pragma once

namespace rex::ui {
class ImGuiDrawer;
class ImmediateDrawer;
}  // namespace rex::ui

namespace svr2011 {
// (svr2011_app.cpp, once, beside the other overlays)
void InstallSymWords(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate);
}  // namespace svr2011
