// WATCH in WWE Universe (universe_watch.h, EXTRA_UNIVERSE.md 44).
//
// The game's own superstar select gives each connected controller a person and has no place for none, so a Universe
// match can't be watched CPU against CPU. With Extra Universe on, Y on a Universe match's VS screen does it:
//  - the VS screen's update (sub_8247A3D8(screen), the game thread) sees Y; the screen's tabs are screen +280 + 4 x k,
//    tab 1 PLAY, the cursor at screen +72; the cursor is put on PLAY and the game's own A (sub_8247AFC8(screen + 28))
//    is called, so the match goes on as PLAY would;
//  - before that, everyone's controller as the VS screen keeps it is the CPU's: the select manager *0x82EDE630, mode
//    at +13520, records at +120 + mode x 1352 + place x 204 - +44 the controller (-1 the CPU), +56 its badge;
//  - and at the match build (sub_828BC5E8(match), match == *0x82EDEB48) the people at match +432 + i x 2116 (+8 the
//    person x 100): the byte at -8 is 1 for the CPU, the low 3 bits of the byte at -4 the controller (6 the CPU). A
//    tag lineup rebuilt on the way loses +44, so the build's bytes are written too, once.
// Those fields were found by BryanCisf for his Universe mod (MIT); this code is the port's own.
// The Royal Rumble's entrants are another list: there the VS screen's Y does nothing of ours.

#include "universe_watch.h"
#include "nx_hint.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include <fmt/format.h>
#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"

#include "extra_universe.h"

REX_EXTERN(sub_827323D8);
REX_EXTERN(sub_828B3E88);
REX_EXTERN(__imp__sub_8247AFC8);

namespace svr2011 {
namespace {

using Clock = std::chrono::steady_clock;

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

constexpr uint32_t kManager = 0x82EDE630, kLiveMatch = 0x82EDEB48;

uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint64_t r3) {
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u64 - 2048;
  ctx.r3.u64 = r3;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = was;
  return result;
}

ImFont* g_menu_font = nullptr;
std::atomic<bool> g_picked{false};             // (a Universe match picked on the hub's list, its match not built yet)
std::atomic<int64_t> g_picked_at{0};
std::atomic<int64_t> g_vs_seen_at{0};          // (a Universe match's VS screen updated: the hint shows)
bool g_watch = false;                          // (the game thread: the next match build is everyone the CPU's)
uint16_t g_buttons_was = 0;

int64_t Now() { return Clock::now().time_since_epoch().count(); }
int64_t Ms(int ms) { return std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(ms)).count(); }

std::atomic<uint16_t> g_pad{0};  // (player 1's buttons as the game last read them)
uint16_t PadButtons() { return g_pad.load(); }

// The people's places in the select manager (empty: none, or the Royal Rumble's own entrant list).
std::vector<std::pair<uint32_t, uint32_t>> Places(PPCContext& ctx, uint8_t* base) {
  std::vector<std::pair<uint32_t, uint32_t>> out;  // {place, person}
  const uint32_t manager = Rd32(base + kManager);
  if (!manager) return out;
  const uint32_t pane = Call(ctx, base, sub_827323D8, manager);
  if (!pane || Call(ctx, base, sub_828B3E88, Rd32(base + pane)) == 1) return out;
  const uint32_t n = Rd32(base + pane + 88);
  if (!n || n > 6) return out;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t r = pane + 120 + i * 204, id = Rd32(base + r);
    if (id < 512 && id != 322 && Rd32(base + r + 4)) out.emplace_back(i, id);  // (322: an empty place)
  }
  return out;
}

}  // namespace

void UniverseWatchPad(uint16_t buttons) { g_pad = buttons; }

void UniverseWatchMatchPicked() {
  g_picked = true;
  g_picked_at = Now();
}

void UniverseWatchListSeen(bool on_list) {
  if (on_list && g_picked.load() && Now() - g_picked_at.load() > Ms(2000)) g_picked = false;
}

void UniverseWatchCommit(uint8_t* base, uint32_t match) {
  g_picked = false;  // (this match is built: the next one is told again)
  if (!g_watch) return;
  g_watch = false;
  if (!match || match != Rd32(base + kLiveMatch)) return;
  std::string line;
  for (uint32_t i = 0; i < 6; ++i) {
    uint8_t* slot = base + match + 432 + i * 2116;
    const uint32_t id = Rd32(slot + 8) / 100;
    if (id >= 512) continue;
    slot[-8] = 1;
    slot[-4] = uint8_t((slot[-4] & ~7) | 6);
    line += fmt::format(" {}", id);
  }
  REXLOG_INFO("[svr2011] universe watch: the match built CPU against CPU -{}", line);
}

}  // namespace svr2011

// The VS screen's update (r3 = the screen): Y in a Universe match - everyone the CPU's, then the game's PLAY.
REX_EXTERN(__imp__sub_8247A3D8);
REX_HOOK_RAW(sub_8247A3D8) {
  using namespace svr2011;
  const uint32_t screen = ctx.r3.u32;
  if (screen >= 0x10000 && g_picked.load() && ExtraUniverseOption()) {
    g_vs_seen_at = Now();
    const uint16_t buttons = PadButtons();
    const bool y = (buttons & rex::input::X_INPUT_GAMEPAD_Y) && !(g_buttons_was & rex::input::X_INPUT_GAMEPAD_Y);
    g_buttons_was = buttons;
    int play = -1;
    for (int k = 0; k < 5; ++k)
      if (Rd32(base + screen + 280 + k * 4) == 1) play = k;
    const auto places = y && play >= 0 ? Places(ctx, base) : std::vector<std::pair<uint32_t, uint32_t>>{};
    if (places.size() >= 2) {
      const uint32_t manager = Rd32(base + kManager), mode = Rd32(base + manager + 13520);
      std::string line;
      for (const auto& [place, id] : places) {
        if (mode < 10) {
          const uint32_t rec = manager + 120 + mode * 1352 + place * 204;
          Wr32(base + rec + 44, 0xFFFFFFFFu);
          Wr32(base + rec + 56, 0xFFFFFFFFu);
        }
        line += fmt::format("{}{} ({})", line.empty() ? "" : ", ", ExtraUniversePersonName(base, int(id)), id);
      }
      REXLOG_INFO("[svr2011] universe watch: WATCH - {} by the CPU", line);
      g_watch = true;
      Wr32(base + screen + 72, uint32_t(play));  // (the cursor on PLAY: the game's A plays the match)
      PPCContext a = ctx;
      a.r3.u64 = screen + 28;
      __imp__sub_8247AFC8(a, base);
    }
  }
  __imp__sub_8247A3D8(ctx, base);
}

// ---- the hint: "Y WATCH" beside the VS screen's button bar while a Universe match's VS screen is up

namespace {

class WatchHint final : public rex::ui::ImGuiDialog {
 public:
  explicit WatchHint(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    using namespace svr2011;
    if (!g_picked.load() || Now() - g_vs_seen_at.load() > Ms(250)) return;
    float fw = io.DisplaySize.x, fh = fw * 9.0f / 16.0f;
    if (fh > io.DisplaySize.y) fh = io.DisplaySize.y, fw = fh * 16.0f / 9.0f;
    const float ox = (io.DisplaySize.x - fw) * 0.5f, oy = (io.DisplaySize.y - fh) * 0.5f, s = fh / 720.0f;
    ImFont* font = g_menu_font ? g_menu_font : ImGui::GetFont();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float r = 10 * s, x = ox + 700 * s, cy = oy + 682 * s;  // (after the bar's ENTRANCE hint)
    const char* button = "Y";
    ImU32 disc = IM_COL32(215, 170, 20, 255);
    svr2011::NxHint(button, disc);
    dl->AddCircleFilled(ImVec2(x + r, cy), r, disc, 24);
    const ImVec2 gz = font->CalcTextSizeA(13 * s, FLT_MAX, 0.0f, "Y");
    dl->AddText(font, 13 * s, ImVec2(x + r - gz.x * 0.5f, cy - gz.y * 0.5f), IM_COL32(255, 255, 255, 255), "Y");
    const ImVec2 lz = font->CalcTextSizeA(16 * s, FLT_MAX, 0.0f, "WATCH");
    dl->AddText(font, 16 * s, ImVec2(x + 2 * r + 6 * s, cy - lz.y * 0.5f), IM_COL32(235, 235, 240, 255), "WATCH");
  }
};

}  // namespace

namespace svr2011 {
void InstallUniverseWatch(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input) {
  (void)input;
  new WatchHint(drawer);  // lives for the whole run
}
void SetUniverseWatchFonts(ImFont* menu) { g_menu_font = menu; }
}  // namespace svr2011
