// CREATE AN ENTRANCE: the attire row under the EASY / ADVANCED popup (cae_attire.h).
#include "cae_attire.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>

#include <imgui.h>

#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

namespace svr2011 {
namespace {

rex::input::InputSystem* g_input = nullptr;
ImFont* g_font = nullptr;

std::mutex g_mu;
bool g_open = false;          // (the popup is up: the row shows)
uint32_t g_id = 0;            // (its superstar)
uint32_t g_mask = 1;          // (his attires, bit 0 = attire 1)
uint32_t g_attire = 1;        // (the row's)
uint32_t g_chosen_id = 0;     // (A took the popup with it: the editor's)
uint32_t g_chosen = 1;
std::chrono::steady_clock::time_point g_opened{};

uint16_t PadButtons() {
  rex::input::X_INPUT_STATE s = {};
  if (!g_input || !g_input->HeldState(0, &s)) return 0;
  uint16_t b = s.gamepad.buttons;
  constexpr int kDead = 16000;
  if (s.gamepad.thumb_lx < -kDead) b |= rex::input::X_INPUT_GAMEPAD_DPAD_LEFT;
  if (s.gamepad.thumb_lx > kDead) b |= rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT;
  return b;
}

// The next / previous attire he has (wrapping).
uint32_t Step(uint32_t attire, uint32_t mask, int dir) {
  for (int k = 1; k <= 4; ++k) {
    const int a = (int(attire) - 1 + dir * k + 8) % 4 + 1;
    if (mask >> (a - 1) & 1) return uint32_t(a);
  }
  return attire;
}

class Row final : public rex::ui::ImGuiDialog {
 public:
  explicit Row(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    uint32_t attire, mask;
    {
      std::lock_guard<std::mutex> lock(g_mu);
      if (!g_open) return;
      attire = g_attire, mask = g_mask;
    }
    // The popup's box (1280 x 720 frame: x 548-958, y 303-403; its rows 573-933 x 318-348 / 360-390) one row taller:
    // its frame down to y 446, a row 404-434 in the look of its unselected row.
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const float gw = std::min(w, h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f;
    const float s = gh / 720.0f, ox = (w - gw) * 0.5f, oy = (h - gh) * 0.5f;
    auto P = [&](float x, float y) { return ImVec2(ox + x * s, oy + y * s); };
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = g_font ? g_font : ImGui::GetFont();
    dl->AddRectFilled(P(550, 398), P(956, 444), IM_COL32(16, 17, 22, 250));
    const ImU32 kEdge = IM_COL32(205, 205, 210, 255);
    dl->AddRectFilled(P(548, 398), P(550.5f, 446), kEdge);
    dl->AddRectFilled(P(955.5f, 398), P(958, 446), kEdge);
    dl->AddRectFilled(P(548, 443.5f), P(958, 446), kEdge);
    dl->AddRectFilledMultiColor(P(573, 404), P(933, 434), IM_COL32(88, 88, 94, 255), IM_COL32(88, 88, 94, 255),
                                IM_COL32(44, 44, 50, 255), IM_COL32(44, 44, 50, 255));
    char text[24];
    std::snprintf(text, sizeof text, "ATTIRE %u", attire);
    const float fs = 21.0f * s;
    const ImVec2 z = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, text);
    const ImVec2 c = P(753, 419);
    dl->AddText(font, fs, ImVec2(c.x - z.x * 0.5f + 1.5f * s, c.y - z.y * 0.5f + 1.5f * s), IM_COL32(0, 0, 0, 180), text);
    dl->AddText(font, fs, ImVec2(c.x - z.x * 0.5f, c.y - z.y * 0.5f), IM_COL32(255, 255, 255, 255), text);
    if (mask & ~(1u << (attire - 1))) {  // (more than one: the arrows, LEFT / RIGHT)
      const ImU32 kArrow = IM_COL32(255, 255, 255, 230);
      const float ax = c.x - z.x * 0.5f - 22 * s, bx = c.x + z.x * 0.5f + 22 * s;
      dl->AddTriangleFilled(ImVec2(ax - 6 * s, c.y), ImVec2(ax + 5 * s, c.y - 7 * s), ImVec2(ax + 5 * s, c.y + 7 * s), kArrow);
      dl->AddTriangleFilled(ImVec2(bx + 6 * s, c.y), ImVec2(bx - 5 * s, c.y - 7 * s), ImVec2(bx - 5 * s, c.y + 7 * s), kArrow);
    }
  }
};

Row* g_row = nullptr;
uint16_t g_prev = 0;
bool g_wait_release = true, g_was_open = false;

}  // namespace

// Once a frame (the game loop's world update, frame_rate.cpp - the overlay's draw doesn't run for a hidden window):
// the row's input while the popup is up.
void CaeAttireFrame() {
  std::lock_guard<std::mutex> lock(g_mu);
  const uint16_t b = PadButtons();
  if (!g_open) {
    g_prev = b;
    g_was_open = false;
    return;
  }
  if (!g_was_open) g_wait_release = true, g_was_open = true;  // (just up: the A that opened it is still down)
  if (std::chrono::steady_clock::now() - g_opened > std::chrono::minutes(5)) {  // (left some other way)
    g_open = false;
    return;
  }
  if (g_wait_release) {
    if (!b) g_wait_release = false;
    g_prev = b;
  }
  const uint16_t pressed = g_wait_release ? 0 : uint16_t(b & ~g_prev);
  g_prev = b;
  const uint32_t before = g_attire;
  if (pressed & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) g_attire = Step(g_attire, g_mask, -1);
  if (pressed & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) g_attire = Step(g_attire, g_mask, +1);
  if (g_attire != before) REXLOG_INFO("[svr2011] cae attire: row shows attire {}", g_attire);
  if (pressed & (rex::input::X_INPUT_GAMEPAD_A | rex::input::X_INPUT_GAMEPAD_B)) {
    const bool take = pressed & rex::input::X_INPUT_GAMEPAD_A;
    g_chosen_id = take ? g_id : 0;
    g_chosen = take ? g_attire : 1;
    g_open = false;
    REXLOG_INFO("[svr2011] cae attire: {} - superstar {} attire {}", take ? "taken" : "popup closed (B)", g_id, g_attire);
  }
}

void InstallCaeAttireOverlay(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input) {
  g_input = input;
  g_row = new Row(drawer);
}

void SetCaeAttireFont(ImFont* font) { g_font = font; }

void CaeAttirePopup(uint32_t id, uint32_t attire_mask) {
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_open && g_id == id) return;  // (built again while up: as it is)
  g_open = true;
  g_id = id;
  g_mask = attire_mask ? attire_mask : 1;
  g_attire = 1;
  g_opened = std::chrono::steady_clock::now();
  REXLOG_INFO("[svr2011] cae attire: popup for superstar {} (attires {:X})", id, g_mask);
}

uint32_t CaeAttireChosen(uint32_t id) {
  std::lock_guard<std::mutex> lock(g_mu);
  return g_chosen_id == id ? g_chosen : 1;
}

void CaeAttireEnd() {
  std::lock_guard<std::mutex> lock(g_mu);
  g_chosen_id = 0;
  g_chosen = 1;
}

}  // namespace svr2011
