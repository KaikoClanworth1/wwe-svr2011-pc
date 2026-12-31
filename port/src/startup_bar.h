// The loading bar over the still black window while the port prepares mods at start (user, 15 Dec 2026: "add a
// loading bar ... so it not just a" black screen; "the user can see what the game is loading").
//
// The start-up steps report what they do (startup_pump.h StartupStep / StartupItem). This draws that report: the
// step's name, "n of total: item" and a bar of the items done - no bar where a step has no count, never a made-up
// percentage. It is an ImGui dialog painted from the UI thread by the presenter (the swap chain exists before the
// steps run; the game has drawn no frame yet), asked for by KeepWindowAlive. One path for Direct3D 12 / 11 and
// Vulkan. Nothing is shown before the steps have run for kShowAfterMs: a quick start looks as it did.
// If a backend can't paint at this point the start is today's: the paint is only asked for, never waited on.
//
// Test aids: SVR2011_TEST_STARTUP_BAR=1 shows it from the first step (no wait); SVR2011_TEST_STARTUP_SLOW=<ms>
// sleeps that long at every report change, so a short start can be looked at.
// SVR2011_TEST_STARTUP_BAR_SHOT=<path prefix>: a picture of the bar per step (and at a counted step's middle),
// <prefix><n>.bmp. A hidden test window can't be captured and frame shots are taken before the overlay, so the
// picture is made here: the bar's own draw list (the triangles and the font texture ImGui hands the GPU) filled
// in software. It shows what is drawn, not that the screen showed it - the "loading bar: shown" log line and a
// look on a real screen are the proof of that.
#pragma once

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/presenter.h>
#include <rex/system/interfaces/graphics.h>

#include "draw_list_shot.h"
#include "startup_pump.h"

namespace svr2011 {

namespace startup_bar_detail {
constexpr int64_t kShowAfterMs = 700;

inline rex::ui::Presenter*& BarPresenter() {
  static rex::ui::Presenter* p = nullptr;
  return p;
}
// (the pages' fonts - Segoe UI Bold, the title's italic; null where the PC has none: ImGui's own)
inline ImFont*& MenuFont() {
  static ImFont* f = nullptr;
  return f;
}
inline bool& Shown() {  // (drawn at least once: said in the log)
  static bool shown = false;
  return shown;
}

class StartupBar final : public rex::ui::ImGuiDialog {
 public:
  explicit StartupBar(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const StartupProgress p = StartupProgressNow();
    if (p.step.empty()) return;
    static const bool at_once = std::getenv("SVR2011_TEST_STARTUP_BAR") != nullptr;
    if (!at_once && startup_detail::NowMs() - p.started_ms < kShowAfterMs) return;
    if (!Shown()) {
      Shown() = true;
      startup_detail::BarDrawn() = true;  // (no toast over it: startup_pump.h)
      REXLOG_INFO("[svr2011] loading bar: shown {} ms into the start-up steps ({})",
                  startup_detail::NowMs() - p.started_ms, StartupProgressText(p));
    }
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const float gw = std::min(w, h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f;
    const float x0 = (w - gw) * 0.5f, y0 = (h - gh) * 0.5f;
    const float s = gh / 720.0f;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = MenuFont() ? MenuFont() : ImGui::GetFont();
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(0, 0, 0, 255));

    const float bw = gw * 0.56f, bh = 10.0f * s;
    const float bx = x0 + (gw - bw) * 0.5f, by = y0 + gh * 0.80f;
    // the step ("Installing superstar mods"), the item under the bar ("12 of 40: Sabu")
    const float title = 30.0f * s, sub = 21.0f * s;  // (not "small": a Windows macro)
    const ImVec2 ts = font->CalcTextSizeA(title, FLT_MAX, 0.0f, p.step.c_str());
    dl->AddText(font, title, ImVec2(x0 + (gw - ts.x) * 0.5f, by - ts.y - 16.0f * s), IM_COL32(255, 255, 255, 255),
                p.step.c_str());
    if (p.total > 0) {
      const float f = std::clamp(float(std::max(p.done - 1, 0)) / float(p.total), 0.0f, 1.0f);
      dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(48, 48, 52, 255), bh * 0.5f);
      if (f > 0.0f)
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::max(bw * f, bh), by + bh), IM_COL32(214, 168, 60, 255),
                          bh * 0.5f);
    }
    std::string line;
    if (p.total > 0 && p.done > 0) line = std::to_string(p.done) + " of " + std::to_string(p.total);
    if (!p.item.empty()) line += (line.empty() ? "" : ": ") + p.item;
    if (!line.empty()) {
      // (a long name: cut to the bar's width, its start kept)
      std::string cut = line;
      ImVec2 ls = font->CalcTextSizeA(sub, FLT_MAX, 0.0f, line.c_str());
      while (ls.x > bw && cut.size() > 8) {
        cut.pop_back();
        while (!cut.empty() && (uint8_t(cut.back()) & 0xC0) == 0x80) cut.pop_back();  // (whole UTF-8 letters)
        line = cut + "...";
        ls = font->CalcTextSizeA(sub, FLT_MAX, 0.0f, line.c_str());
      }
      dl->AddText(font, sub, ImVec2(x0 + (gw - ls.x) * 0.5f, by + bh + 12.0f * s), IM_COL32(190, 190, 196, 255),
                  line.c_str());
    }
    // (test aid: a picture per step, and at a counted step's middle - the foreground list holds only the bar now)
    static const char* shot = std::getenv("SVR2011_TEST_STARTUP_BAR_SHOT");
    if (shot && *shot) {
      static std::string last;
      static int count = 0;
      const std::string key = p.step + (p.total > 0 && p.done >= (p.total + 1) / 2 ? " mid" : "");
      if (key != last && count < 40 && (p.total == 0 || p.done >= 1)) {
        last = key;
        svr2011::SaveDrawList(dl, io, std::string(shot) + std::to_string(++count) + ".bmp");
      }
    }
  }
};

inline void Paint() {
  if (rex::ui::Presenter* presenter = BarPresenter()) presenter->PaintFromUIThread(true);
}
}  // namespace startup_bar_detail

// The pages' menu font (svr2011_app.cpp OnConfigureFonts).
inline void SetStartupBarFont(ImFont* menu) { startup_bar_detail::MenuFont() = menu; }

// Before the start-up steps, on the UI thread. (The dialog stays for the process's life and draws nothing once
// the report is empty.)
inline void InstallStartupBar(rex::ui::ImGuiDrawer* drawer, rex::ui::Presenter* presenter) {
#if defined(__SWITCH__)
  // (a paint before the game's first frame has never run on a console: its start stays as it was)
  (void)drawer, (void)presenter;
  return;
#endif
  if (!drawer || !presenter || std::getenv("SVR2011_NO_STARTUP_BAR")) return;
  new startup_bar_detail::StartupBar(drawer);
  startup_bar_detail::BarPresenter() = presenter;
  startup_detail::BarInstalled() = true;
  startup_detail::PaintHook() = &startup_bar_detail::Paint;
}

}  // namespace svr2011
