// CREATE AN ENTRANCE: the attire row under the EASY / ADVANCED popup (cae_attire.h).
#include "cae_attire.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

#include "native/native_renderer.h"

// (stb_truetype for the test shot's text: a static copy of its own, as ImGui's)
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

namespace svr2011 {
namespace {

// (XINPUT_GAMEPAD buttons, as the guest's state holds them: big-endian at +4)
constexpr uint16_t kLeft = 0x0004, kRight = 0x0008, kA = 0x1000, kB = 0x2000;

ImFont* g_font = nullptr;

std::mutex g_mu;
bool g_open = false;          // (the popup is up: the row shows)
uint32_t g_id = 0;            // (its superstar)
uint32_t g_mask = 1;          // (his attires, bit 0 = attire 1)
uint32_t g_attire = 1;        // (the row's)
uint32_t g_chosen_id = 0;     // (A took the popup with it: the editor's)
uint32_t g_chosen = 1;
std::chrono::steady_clock::time_point g_opened{};
uint16_t g_prev = 0;
bool g_wait_release = true, g_was_open = false;

// The next / previous attire he has (wrapping).
uint32_t Step(uint32_t attire, uint32_t mask, int dir) {
  for (int k = 1; k <= 4; ++k) {
    const int a = (int(attire) - 1 + dir * k + 8) % 4 + 1;
    if (mask >> (a - 1) & 1) return uint32_t(a);
  }
  return attire;
}

// The row's look, in the 1280 x 720 frame - the popup's box (x 548-958, y 303-403; its rows 573-933 x 318-348 /
// 360-390, 41 apart) one row taller: its frame down to y 446, a row 404-434 in the look of its unselected row.
// Shared by the overlay and the test frame grab.
struct Rect {
  float x0, y0, x1, y1;
  uint32_t top, bottom;  // (RGBA; a vertical gradient)
};
struct Layout {
  std::vector<Rect> rects;
  std::string text;
  float text_cx = 753, text_cy = 419, text_size = 21;
  bool arrows = false;
};
Layout RowLayout(uint32_t attire, uint32_t mask) {
  Layout l;
  const uint32_t box = IM_COL32(16, 17, 22, 250), edge = IM_COL32(205, 205, 210, 255);
  const uint32_t bar_top = IM_COL32(88, 88, 94, 255), bar_bottom = IM_COL32(44, 44, 50, 255);
  l.rects = {{550, 398, 956, 444, box, box},
             {548, 398, 550.5f, 446, edge, edge},
             {955.5f, 398, 958, 446, edge, edge},
             {548, 443.5f, 958, 446, edge, edge},
             {573, 404, 933, 434, bar_top, bar_bottom}};
  l.text = "ATTIRE " + std::to_string(attire);
  l.arrows = (mask & ~(1u << (attire - 1))) != 0;
  return l;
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
    const Layout l = RowLayout(attire, mask);
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const float gw = std::min(w, h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f;
    const float s = gh / 720.0f, ox = (w - gw) * 0.5f, oy = (h - gh) * 0.5f;
    auto P = [&](float x, float y) { return ImVec2(ox + x * s, oy + y * s); };
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = g_font ? g_font : ImGui::GetFont();
    for (const Rect& r : l.rects) {
      if (r.top == r.bottom) dl->AddRectFilled(P(r.x0, r.y0), P(r.x1, r.y1), r.top);
      else dl->AddRectFilledMultiColor(P(r.x0, r.y0), P(r.x1, r.y1), r.top, r.top, r.bottom, r.bottom);
    }
    const float fs = l.text_size * s;
    const ImVec2 z = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, l.text.c_str());
    const ImVec2 c = P(l.text_cx, l.text_cy);
    dl->AddText(font, fs, ImVec2(c.x - z.x * 0.5f + 1.5f * s, c.y - z.y * 0.5f + 1.5f * s), IM_COL32(0, 0, 0, 180),
                l.text.c_str());
    dl->AddText(font, fs, ImVec2(c.x - z.x * 0.5f, c.y - z.y * 0.5f), IM_COL32(255, 255, 255, 255), l.text.c_str());
    if (l.arrows) {  // (more than one attire: LEFT / RIGHT)
      const ImU32 kArrow = IM_COL32(255, 255, 255, 230);
      const float ax = c.x - z.x * 0.5f - 22 * s, bx = c.x + z.x * 0.5f + 22 * s;
      dl->AddTriangleFilled(ImVec2(ax - 6 * s, c.y), ImVec2(ax + 5 * s, c.y - 7 * s), ImVec2(ax + 5 * s, c.y + 7 * s), kArrow);
      dl->AddTriangleFilled(ImVec2(bx + 6 * s, c.y), ImVec2(bx - 5 * s, c.y - 7 * s), ImVec2(bx - 5 * s, c.y + 7 * s), kArrow);
    }
  }
};

// ---- Test aid SVR2011_TEST_CAE_ATTIRE_SHOT=<file.ppm>: a hidden test has no window to show the overlay (and its
// shots are the game's frame without the port's overlays), so the frame under the popup is captured and the row
// drawn onto it in software from the same layout and the overlay's font (its atlas' glyphs) - the row's look as the
// overlay draws it, once, the first time the row shows ATTIRE 2 or more (else ATTIRE 1 after 2 s).
enum class Shot { kOff, kWaiting, kRequested, kDone };
Shot g_shot = Shot::kOff;
std::string g_shot_file;
std::chrono::steady_clock::time_point g_shot_since{};

void Blend(std::vector<uint8_t>& rgb, uint32_t w, uint32_t h, int x, int y, uint32_t abgr, float cover) {
  if (x < 0 || y < 0 || uint32_t(x) >= w || uint32_t(y) >= h) return;
  const float a = float(abgr >> 24) / 255.0f * cover;
  uint8_t* p = &rgb[(size_t(y) * w + uint32_t(x)) * 3];
  const float c[3] = {float(abgr & 0xFF), float(abgr >> 8 & 0xFF), float(abgr >> 16 & 0xFF)};
  for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::lround(p[k] * (1 - a) + c[k] * a));
}

void DrawRowInto(std::vector<uint8_t>& rgb, uint32_t w, uint32_t h, const Layout& l) {
  const float gw = std::min(float(w), h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f;
  const float s = gh / 720.0f, ox = (w - gw) * 0.5f, oy = (h - gh) * 0.5f;
  for (const Rect& r : l.rects) {
    const int x0 = int(ox + r.x0 * s), x1 = int(ox + r.x1 * s), y0 = int(oy + r.y0 * s), y1 = int(oy + r.y1 * s);
    for (int y = y0; y < y1; ++y) {
      const float t = y1 > y0 + 1 ? float(y - y0) / float(y1 - y0 - 1) : 0;
      uint32_t c = r.top;
      if (r.top != r.bottom) {
        c = 0;
        for (int k = 0; k < 32; k += 8)
          c |= uint32_t(std::lround((r.top >> k & 0xFF) * (1 - t) + (r.bottom >> k & 0xFF) * t)) << k;
      }
      for (int x = x0; x < x1; ++x) Blend(rgb, w, h, x, y, c, 1.0f);
    }
  }
  // (the text: the overlay's menu font - segoeuib.ttf, svr2011_app.cpp - rasterized here with stb_truetype; ImGui
  // 1.92 bakes its glyphs on the render thread, not readable from this one)
  const float fs = l.text_size * s;
  const float cx = ox + l.text_cx * s, cy = oy + l.text_cy * s;
  float text_w = 0;
  static std::vector<uint8_t> ttf = [] {
    std::vector<uint8_t> d;
    if (FILE* f = std::fopen("C:/Windows/Fonts/segoeuib.ttf", "rb")) {
      std::fseek(f, 0, SEEK_END);
      d.resize(size_t(std::ftell(f)));
      std::fseek(f, 0, SEEK_SET);
      if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
      std::fclose(f);
    }
    return d;
  }();
  stbtt_fontinfo info;
  if (!ttf.empty() && stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
    const float sc = stbtt_ScaleForPixelHeight(&info, fs);
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
    for (char ch : l.text) {
      int adv = 0, lsb = 0;
      stbtt_GetCodepointHMetrics(&info, ch, &adv, &lsb);
      text_w += adv * sc;
    }
    const float baseline = cy - fs * 0.5f + ascent * sc;
    for (int pass = 0; pass < 2; ++pass) {  // (its shadow, then white)
      const float d = pass ? 0 : 1.5f * s;
      const uint32_t colour = pass ? IM_COL32(255, 255, 255, 255) : IM_COL32(0, 0, 0, 180);
      float pen = cx - text_w * 0.5f + d;
      for (char ch : l.text) {
        int gw2 = 0, gh2 = 0, xo = 0, yo = 0;
        unsigned char* bm = stbtt_GetCodepointBitmap(&info, sc, sc, ch, &gw2, &gh2, &xo, &yo);
        for (int y = 0; bm && y < gh2; ++y)
          for (int x = 0; x < gw2; ++x)
            if (const uint8_t a = bm[y * gw2 + x])
              Blend(rgb, w, h, int(pen) + xo + x, int(baseline + d) + yo + y, colour, a / 255.0f);
        if (bm) stbtt_FreeBitmap(bm, nullptr);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, ch, &adv, &lsb);
        pen += adv * sc;
      }
    }
  } else {
    REXLOG_WARN("[svr2011] cae attire: test shot - no segoeuib.ttf, the row's text left out");
  }
  if (l.arrows) {  // (the two triangles)
    const float ax = cx - text_w * 0.5f - 22 * s, bx = cx + text_w * 0.5f + 22 * s;
    for (int side = 0; side < 2; ++side) {
      const float tip = side ? bx + 6 * s : ax - 6 * s, back = side ? bx - 5 * s : ax + 5 * s;
      for (int y = int(cy - 7 * s); y <= int(cy + 7 * s); ++y) {
        const float half = (7 * s - std::fabs(float(y) - cy)) / (7 * s);  // (0 at the corners, 1 on the axis)
        const float reach = back + (tip - back) * half;
        for (int x = int(std::min(back, reach)); x <= int(std::max(back, reach)); ++x) Blend(rgb, w, h, x, y, IM_COL32(255, 255, 255, 230), 1.0f);
      }
    }
  }
}

void ShotStep() {  // (under g_mu, once a pad read)
  if (g_shot == Shot::kOff || g_shot == Shot::kDone) return;
  if (g_shot == Shot::kWaiting) {
    if (!g_open) return;
    if (g_attire > 1 || std::chrono::steady_clock::now() - g_shot_since > std::chrono::seconds(2)) {
      native::RequestFrameCapture();
      g_shot = Shot::kRequested;
    }
    return;
  }
  std::vector<uint8_t> rgb;
  uint32_t w = 0, h = 0;
  if (!native::TakeFrameCapture(rgb, w, h)) return;
  DrawRowInto(rgb, w, h, RowLayout(g_attire, g_mask));
  if (FILE* f = std::fopen(g_shot_file.c_str(), "wb")) {
    std::fprintf(f, "P6\n%u %u\n255\n", w, h);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    REXLOG_INFO("[svr2011] cae attire: test shot of the row (ATTIRE {}) - {} ({}x{})", g_attire, g_shot_file, w, h);
  }
  g_shot = Shot::kDone;
}

}  // namespace

void InstallCaeAttireOverlay(rex::ui::ImGuiDrawer* drawer) {
  new Row(drawer);
  if (const char* f = std::getenv("SVR2011_TEST_CAE_ATTIRE_SHOT"); f && *f) g_shot_file = f, g_shot = Shot::kWaiting;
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
  g_shot_since = g_opened;
  REXLOG_INFO("[svr2011] cae attire: popup for superstar {} (attires {:X})", id, g_mask);
}

// Player 1's pad as the game read it (frame_rate.cpp's XamInputGetState hook - where the scripted pad and the
// touch controller show too): the row's LEFT / RIGHT, and the A / B that close the popup. Nothing is taken from the
// game (the popup ignores LEFT / RIGHT; its A / B are its own).
void CaeAttirePad(const uint8_t* state) {
  std::lock_guard<std::mutex> lock(g_mu);
  const uint16_t b = uint16_t(state[4] << 8 | state[5]);
  ShotStep();
  static const bool log = std::getenv("SVR2011_TEST_ATTIRE_LOG") != nullptr;  // (the pad words the row sees)
  if (log && g_open && b != g_prev)
    REXLOG_INFO("[svr2011] cae attire: pad {:04X} (was {:04X}, waiting for a release {})", b, g_prev, g_wait_release);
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
  if (pressed & kLeft) g_attire = Step(g_attire, g_mask, -1);
  if (pressed & kRight) g_attire = Step(g_attire, g_mask, +1);
  if (g_attire != before) REXLOG_INFO("[svr2011] cae attire: row shows attire {}", g_attire);
  if (pressed & (kA | kB)) {
    const bool take = (pressed & kA) != 0;
    g_chosen_id = take ? g_id : 0;
    g_chosen = take ? g_attire : 1;
    g_open = false;
    REXLOG_INFO("[svr2011] cae attire: {} - superstar {} attire {}", take ? "taken" : "popup closed (B)", g_id, g_attire);
  }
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
