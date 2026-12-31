// WWE SmackDown vs. Raw 2011 - a small panel over the match menus (see menu_panel.h).
#include "menu_panel.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

#include <imgui.h>

#include <rex/ui/imgui_dialog.h>

#include "frame_rate.h"
#include "graphics_page.h"
#include "hctp/slobber_anywhere.h"
#include "match_hud.h"
#include "match_tools.h"
#include "menu_touch.h"
#include "script_input.h"
#include "util.h"

namespace {

using svr2011::NowMs;

constexpr int64_t kShown = 200;  // ms: the panel's last drawing still counts
constexpr int kMaxLines = 6;
constexpr uint16_t kLb = 0x0100, kRb = 0x0200, kX = 0x4000;

struct Row {
  uint32_t group, row, label;
};
std::mutex g_mutex;  // (the rows, the arrows)
std::vector<Row> g_rows;
float g_hits[kMaxLines][2][4] = {};  // the arrows, fractions of the 16:9 picture
std::atomic<int> g_lines{0}, g_line{0}, g_step{0};
std::atomic<int64_t> g_seen{0};  // ms

std::vector<svr2011::MenuPanel*>& Panels() {
  static std::vector<svr2011::MenuPanel*> panels;
  return panels;
}

// The label of the row with a panel that the cursor is on, if the game draws it now (0: none).
uint32_t LabelNow() {
  uint32_t group = 0, row = 0, label = 0;
  if (svr2011::InMatch() || !svr2011::ScriptMenuState(&group, &row)) return 0;
  {
    std::lock_guard lock(g_mutex);
    for (const Row& r : g_rows)
      if (r.group == group && r.row == row) label = r.label;
  }
  const char* name = label == svr2011::hctp::kAnywhereLabel        ? svr2011::hctp::kAnywhereName
                     : label == svr2011::hctp::kAnywhereOtherLabel ? svr2011::hctp::kAnywhereOtherName
                                                                   : svr2011::MatchToolsName(label);
  return name && !svr2011::GuestPagesHoldInput() && svr2011::MenuTextShown(name) ? label : 0;
}

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const uint32_t label = LabelNow();
    svr2011::MenuPanel* panel = nullptr;
    if (label)
      for (svr2011::MenuPanel* p : Panels())
        if (p->For(label)) {
          panel = p;
          break;
        }
    if (label != label_ || panel != panel_) {
      if (panel_) panel_->Gone();
      panel_ = panel, label_ = label;
      g_step = 0, g_line = 0;
      if (panel) panel->For(label);  // (Gone may have cleared it)
    }
    const float dw = io.DisplaySize.x, dh = io.DisplaySize.y;
    const float w = std::min(dw, dh * 16.0f / 9.0f), h = w * 9.0f / 16.0f, ox = (dw - w) * 0.5f, oy = (dh - h) * 0.5f;
    if (!panel || w <= 0) return;
    const int lines = std::clamp(panel->Lines(), 1, kMaxLines), line = std::clamp(g_line.load(), 0, lines - 1);
    g_lines = lines;
    if (const int step = g_step.exchange(0)) panel->Step(line, step);
    {
      std::lock_guard lock(g_mutex);
      for (int i = 0; i < kMaxLines; ++i) {
        if (i >= lines) {
          for (auto& side : g_hits[i]) std::fill(std::begin(side), std::end(side), -1.0f);
          continue;
        }
        // (at the top, over the logo: the menus' lists and their description line are below)
        const svr2011::HudRowHits hits = svr2011::DrawHudRow(
            dw, dh, 0.07f + 0.058f * float(i), panel->Name(i) + (i == line ? "   LB / RB" : ""), panel->Value(i), "",
            i + 1 < lines ? ""
                          : (lines > 1 ? svr2011::ButtonName(0, 'X') + ": NEXT LINE   " : "") + svr2011::ButtonName(0, 'A') + ": START");
        for (int k = 0; k < 4; ++k) {
          const float from = k % 2 ? oy : ox, size = k % 2 ? h : w;
          g_hits[i][0][k] = (hits.left[k] - from) / size, g_hits[i][1][k] = (hits.right[k] - from) / size;
        }
      }
    }
    g_seen = NowMs();
    if (ImGui::IsMouseClicked(0)) svr2011::MenuPanelTap((io.MousePos.x - ox) / w, (io.MousePos.y - oy) / h);
  }

 private:
  svr2011::MenuPanel* panel_ = nullptr;
  uint32_t label_ = 0;
};

}  // namespace

namespace svr2011 {

MenuPanel::MenuPanel() { Panels().push_back(this); }

void InstallMenuPanels(rex::ui::ImGuiDrawer* drawer) { new Overlay(drawer); }

void MenuPanelRowsClear() {
  std::lock_guard lock(g_mutex);
  g_rows.clear();
}
void MenuPanelRowAdd(uint32_t group, uint32_t row, uint32_t label) {
  std::lock_guard lock(g_mutex);
  g_rows.push_back({group, row, label});
}

uint16_t MenuPanelPad(uint16_t buttons) {
  static uint16_t last = 0, held = 0;  // (held: kept from the game until let go)
  const uint16_t pressed = buttons & ~last;
  last = buttons;
  if (NowMs() - g_seen.load() < kShown) {
    if (pressed & kLb) g_step = -1;
    if (pressed & kRb) g_step = 1;
    if (pressed & kX) g_line = (g_line.load() + 1) % std::max(g_lines.load(), 1);
    held |= buttons & (kLb | kRb | kX);
  }
  held &= buttons;
  return buttons & ~held;
}

bool MenuPanelTap(float x, float y) {
  if (NowMs() - g_seen.load() >= kShown) return false;
  std::lock_guard lock(g_mutex);
  for (int i = 0; i < kMaxLines; ++i)
    for (int side = 0; side < 2; ++side) {
      const float(&r)[4] = g_hits[i][side];
      if (x < r[0] || x > r[2] || y < r[1] || y > r[3]) continue;
      // (a touch may come both ways, as a tap and as the overlay's mouse: once)
      static std::atomic<int64_t> tapped{0};
      if (const int64_t now = NowMs(); now - tapped.exchange(now) > 150) g_line = i, g_step = side ? 1 : -1;
      return true;
    }
  return false;
}

}  // namespace svr2011
