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

// Test aid (SVR2011_TEST_STARTUP_BAR_SHOT): the draw list's triangles filled over black, as a 24-bit .bmp.
inline void SaveDrawList(const ImDrawList* dl, ImGuiIO& io, const std::string& file) {
  const int w = int(io.DisplaySize.x), h = int(io.DisplaySize.y);
  const ImTextureData* tex = io.Fonts ? io.Fonts->TexData : nullptr;
  if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || !tex || !tex->Pixels) return;
  std::vector<float> rgb(size_t(w) * h * 3, 0.0f);
  const auto texel = [&](int x, int y, float out[4]) {
    x = std::clamp(x, 0, tex->Width - 1), y = std::clamp(y, 0, tex->Height - 1);
    const unsigned char* p = tex->Pixels + (size_t(y) * tex->Width + x) * tex->BytesPerPixel;
    if (tex->BytesPerPixel == 4) {
      for (int i = 0; i < 4; ++i) out[i] = p[i] / 255.0f;
    } else {
      out[0] = out[1] = out[2] = 1.0f, out[3] = p[0] / 255.0f;
    }
  };
  const auto sample = [&](float u, float v, float out[4]) {  // (bilinear)
    const float x = u * tex->Width - 0.5f, y = v * tex->Height - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    float a[4], b[4], c[4], d[4];
    texel(x0, y0, a), texel(x0 + 1, y0, b), texel(x0, y0 + 1, c), texel(x0 + 1, y0 + 1, d);
    for (int i = 0; i < 4; ++i)
      out[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy;
  };
  for (const ImDrawCmd& cmd : dl->CmdBuffer) {
    for (unsigned e = 0; e + 2 < cmd.ElemCount; e += 3) {
      const ImDrawVert* v[3];
      for (int i = 0; i < 3; ++i) v[i] = &dl->VtxBuffer[int(cmd.VtxOffset + dl->IdxBuffer[int(cmd.IdxOffset + e + i)])];
      const float area = (v[1]->pos.x - v[0]->pos.x) * (v[2]->pos.y - v[0]->pos.y) -
                         (v[2]->pos.x - v[0]->pos.x) * (v[1]->pos.y - v[0]->pos.y);
      if (area == 0.0f) continue;
      const int x0 = std::max(0, int(std::floor(std::min({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}))));
      const int x1 = std::min(w - 1, int(std::ceil(std::max({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}))));
      const int y0 = std::max(0, int(std::floor(std::min({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}))));
      const int y1 = std::min(h - 1, int(std::ceil(std::max({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}))));
      for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
          const float px = x + 0.5f, py = y + 0.5f;
          float b[3];
          b[0] = ((v[1]->pos.x - px) * (v[2]->pos.y - py) - (v[2]->pos.x - px) * (v[1]->pos.y - py)) / area;
          b[1] = ((v[2]->pos.x - px) * (v[0]->pos.y - py) - (v[0]->pos.x - px) * (v[2]->pos.y - py)) / area;
          b[2] = 1.0f - b[0] - b[1];
          if (b[0] < 0 || b[1] < 0 || b[2] < 0) continue;
          float col[4] = {0, 0, 0, 0}, uv[2] = {0, 0};
          for (int i = 0; i < 3; ++i) {
            for (int c = 0; c < 4; ++c) col[c] += b[i] * float((v[i]->col >> (8 * c)) & 0xFF) / 255.0f;
            uv[0] += b[i] * v[i]->uv.x, uv[1] += b[i] * v[i]->uv.y;
          }
          float t[4];
          sample(uv[0], uv[1], t);
          const float a = col[3] * t[3];
          float* out = &rgb[(size_t(y) * w + x) * 3];
          for (int c = 0; c < 3; ++c) out[c] = out[c] * (1 - a) + col[c] * t[c] * a;
        }
    }
  }
  const int row = (w * 3 + 3) & ~3;
  std::vector<unsigned char> bmp(54 + size_t(row) * h, 0);
  const auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) bmp[at + i] = uint8_t(v >> (8 * i)); };
  bmp[0] = 'B', bmp[1] = 'M';
  put32(2, uint32_t(bmp.size())), put32(10, 54), put32(14, 40), put32(18, uint32_t(w)), put32(22, uint32_t(h));
  bmp[26] = 1, bmp[28] = 24;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      for (int c = 0; c < 3; ++c)
        bmp[54 + size_t(h - 1 - y) * row + x * 3 + (2 - c)] =
            uint8_t(std::clamp(rgb[(size_t(y) * w + x) * 3 + c], 0.0f, 1.0f) * 255.0f + 0.5f);
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    std::fwrite(bmp.data(), 1, bmp.size(), f);
    std::fclose(f);
  }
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
        SaveDrawList(dl, io, std::string(shot) + std::to_string(++count) + ".bmp");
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
