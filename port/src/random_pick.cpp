// WWE SmackDown vs. Raw 2011 - character select: BACK picks a random superstar (see random_pick.h).
#include "random_pick.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

#include "graphics_page.h"
#include "match_hud.h"
#include "p2p.h"
#include "pad_types.h"
#include "players.h"
#include "util.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_BOOL(random_superstar_button, true, "Gameplay", "Character select: BACK shows a random superstar");

namespace {

using svr2011::NowMs;
using svrfmt::Rd32;

constexpr uint16_t kBackButton = 0x0020;
constexpr uint32_t kStoryContext = 0x82E3C1F4, kSelect = 0x82EDE630;
constexpr uint32_t kScreen = 272, kPlayer = 284, kState = 4948, kStatePick = 4;  // (the select cursor's)
constexpr int64_t kFresh = 300, kScript = 1500;                                  // ms

std::atomic<int64_t> g_pressed[svr2011::kMaxPlayers] = {};  // ms: a press not used yet (0: none)
std::atomic<int64_t> g_script{0};                           // ms: a menu script of the game's got BACK
std::atomic<int64_t> g_seen{0};                             // ms: a cursor that can pick

// The controller that moves the cursor of this slot: its own, player 1's for a computer's.
uint32_t PadOf(const uint8_t* base, uint32_t slot) {
  const uint32_t mgr = Rd32(base + kSelect), page = mgr ? Rd32(base + mgr + 13520) : 9;
  if (page > 8 || slot > 5) return 0;
  const uint32_t port = Rd32(base + mgr + 120 + page * 1352 + slot * 204 + 56);
  return port < svr2011::kMaxPlayers ? port : 0;
}

class Hint final : public rex::ui::ImGuiDialog {
 public:
  explicit Hint(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (NowMs() - g_seen.load() > 200 || svr2011::GuestPagesHoldInput()) return;
    std::string button = "BACK";
    if (svr2011::PlayerPadType(0) == svr2011::PadType::kKeyboard) {
      const std::string keys = rex::cvar::Query<std::string>("keybind_back");
      button = svr2011::Upper(keys.substr(0, keys.find(',')));
      if (button.empty()) return;  // (its keys taken away in the controls page: nothing to name)
    }
    svr2011::DrawHudTag(io.DisplaySize.x, io.DisplaySize.y, 0.02f, 0.035f, button + ": RANDOM", 1.0f);
  }
};

}  // namespace

// BACK at a page run by a menu script ("FromSelect" is called in it). The select screens' cursor has no BACK of its own
// (its listener at 0x8201BC10: +64 START and +68 BACK do nothing, in every state); should such a page be open over
// them, the press is the page's.
REX_EXTERN(__imp__sub_82BABF08);
REX_HOOK_RAW(sub_82BABF08) {
  g_script = NowMs();
  __imp__sub_82BABF08(ctx, base);
}

namespace svr2011 {

void InstallRandomPick(rex::ui::ImGuiDrawer* drawer) { new Hint(drawer); }

void RandomPickPad(uint32_t user, const uint8_t* state) {
  if (user >= kMaxPlayers) return;
  // (at the release, if nothing else was pressed meanwhile)
  static bool alone[kMaxPlayers] = {};
  static uint16_t last[kMaxPlayers] = {};
  const uint16_t now = uint16_t(state[4] << 8 | state[5]);
  if (now == kBackButton && !last[user]) alone[user] = true;
  if (now & ~kBackButton) alone[user] = false;
  if (!now && last[user] == kBackButton && alone[user]) g_pressed[user] = NowMs();
  if (!now) alone[user] = false;
  last[user] = now;
}

void RandomPickFrame(PPCContext& ctx, uint8_t* base, uint32_t cursor) {
  if (!cursor || !REXCVAR_GET(random_superstar_button) || P2POnlineMode() || Rd32(base + kStoryContext) ||
      Rd32(base + cursor + kState) != kStatePick)
    return;
  const uint32_t screen = Rd32(base + cursor + kScreen);
  if (!screen) return;
  const uint32_t bits = Rd32(base + screen + 92);
  float fade;
  std::memcpy(&fade, &bits, 4);
  if (!(fade >= 255.0f) || !RandomPickPossible(ctx, base, cursor)) return;  // (not taking input yet, or no such tile)
  g_seen = NowMs();
  const uint32_t slot = Rd32(base + cursor + kPlayer), pad = PadOf(base, slot);
  if (const int64_t at = g_pressed[pad].exchange(0); !at || NowMs() - at > kFresh) return;
  if (NowMs() - g_script.load() < kScript) {
    REXLOG_INFO("[svr2011] character select: BACK went to a menu script of the game's - no random superstar");
    return;
  }
  const uint32_t id = RandomPickShow(ctx, base, cursor);
  REXLOG_INFO("[svr2011] character select: player {} - random superstar {}", slot, id);
}

}  // namespace svr2011
