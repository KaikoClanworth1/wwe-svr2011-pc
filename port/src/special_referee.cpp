// WWE SmackDown vs. Raw 2011 - SPECIAL REFEREE (match_types.cpp: the TRIPLE THREAT rows playing the game's own
// rule 0x53): the player refereeing's prompt.
//
// The special referee is the person with the role +2624 1 (person 2 of rule 0x53). A CPU referee counts by itself;
// a player's referee counts only when his A is pressed (the game's virtual pad press: 11 Nov research,
// svr2011-wwe13-research) - each press one number of a pin (judge mode 1) or a count-out (mode 4). The judge is
// *0x82E3BC84: +92 its mode, +100 the count, +112 the person it judges. While a pin or a count-out waits on a player
// referee, the match HUD (match_hud.h) shows which button counts.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include <imgui.h>

#include <rex/logging.h>

#include <rex/cvar.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "match_hud.h"
#include "match_types.h"
#include "pad_types.h"
#include "../modmaker/svrfmt/bytes.h"

namespace {

using svrfmt::Rd32;
constexpr uint32_t kChars = 0x82E3CC50, kJudge = 0x82E3BC84, kMatchFrames = 0x82E3CD0C;
constexpr uint32_t kRole = 2624, kPort = 1152;
constexpr uint32_t kModePin = 1, kModeCountOut = 4;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::atomic<int64_t> g_prompt_at{0};  // last world update a count waited on a player referee
std::atomic<uint32_t> g_prompt_port{0}, g_prompt_mode{0};

std::string CountButton(uint32_t port) {
  switch (svr2011::PlayerPadType(port)) {
    case svr2011::PadType::kPlayStation: return "CROSS";
    case svr2011::PadType::kKeyboard: {
      std::string k = rex::cvar::Query<std::string>("keybind_a");
      k = k.substr(0, k.find(','));
      std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return char(std::toupper(c)); });
      return k.empty() ? "A" : k;
    }
    default: return "A";
  }
}

class RefereePrompt final : public rex::ui::ImGuiDialog {
 public:
  explicit RefereePrompt(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (NowMs() - g_prompt_at.load() > 300 || !svr2011::MatchHudVisible()) return;
    svr2011::DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, CountButton(g_prompt_port.load()),
                          g_prompt_mode.load() == kModePin ? "COUNT THE PIN" : "COUNT HIM OUT");
  }
};

}  // namespace

namespace svr2011 {

void InstallSpecialRefereeOverlay(rex::ui::ImGuiDrawer* drawer) { new RefereePrompt(drawer); }

void SpecialRefereeUpdate(uint8_t* base) {
  const uint32_t clock = Rd32(base + kMatchFrames);
  if (!clock) return;
  // (once a match, 2 s in: who has which role - +2624: 0 wrestler, 1 the special referee, 4 the normal referee - and
  // who plays him, +1152: a pad 0-3, else the CPU)
  static uint32_t last_clock = 0;
  static bool told = false;
  if (clock < last_clock) told = false;
  last_clock = clock;
  if (!told && clock >= 120) {
    told = true;
    std::string who;
    for (uint32_t i = 0; i < 10; ++i)
      if (const uint32_t c = Rd32(base + kChars + i * 4))
        who += " " + std::to_string(i) + ": role " + std::to_string(Rd32(base + c + kRole)) + " port " +
               std::to_string(Rd32(base + c + kPort)) + ";";
    REXLOG_INFO("special referee: people -{}", who);
  }
  uint32_t ref = 0;
  for (uint32_t i = 0; i < 6 && !ref; ++i)
    if (const uint32_t c = Rd32(base + kChars + i * 4); c && Rd32(base + c + kRole) == 1) ref = c;
  const uint32_t judge = Rd32(base + kJudge);
  if (!ref || !judge) return;
  const uint32_t port = Rd32(base + ref + kPort), mode = Rd32(base + judge + 92);
  if (port >= kMaxPlayers || PlayerPadType(port) == PadType::kNone) return;  // (the CPU referees)
  if (mode != kModePin && mode != kModeCountOut) return;
  g_prompt_port = port, g_prompt_mode = mode;
  g_prompt_at = NowMs();
}

}  // namespace svr2011
