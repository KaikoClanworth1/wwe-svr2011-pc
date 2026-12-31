// BACKSTAGE ACCESS in the practice ring (the user, 29 Dec 2026): a setting of its own, OFF at first, with the match card's choices.
//
// The practice ring is a match of the game's own, rule 00 in arena 29, that never comes through sub_823EEB98, where a match gets its choice
// (backstage_choice.h). The main menu lies over the same scene. Every arena is loaded by sub_821DF558: the arena's number stands in the match's
// settings by then, nothing of its stage is read yet [C, asm]. There the practice ring gets its choice - so a change counts from its next load on -
// and any other load of arena 29 (Road to WrestleMania's, a story's, another caller's) gets none. With OFF nothing here is asked or changed.
//
// SVR2011_TEST_PRACTICE_PROBE=1: a line for every load of an arena (who asked, the rule, the memory free) and, every 5 s, whether the match's clock
// ran, the menu that is open and the memory free. SVR2011_TEST_PRACTICE_ACCESS=hctp|sym|symwinter|symplaza|off: in place of the setting.
#include "practice_access.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "backstage_access.h"
#include "backstage_choice.h"
#include "graphics_page.h"
#include "menu_hooks.h"
#include "match_hud.h"
#include "p2p.h"

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_STRING(practice_backstage_access, "off", "Gameplay",
                      "BACKSTAGE ACCESS in the practice ring: off, hctp, sym, symwinter or symplaza - go backstage from it, into that room mod's rooms (from its next load on)");

namespace {

using svrfmt::Rd32;

constexpr uint32_t kLive = 0x82E3DE00, kArena = 64, kClock = 0x82E3CD0C, kStory = 0x82E3C1F4;
constexpr uint32_t kPracticeArena = 29, kPracticeMenu = 0x10;  // (the main menu's group: MY WWE > PRACTICE ARENA)
constexpr const char* kName[] = {"off", "hctp", "sym", "symwinter", "symplaza"};  // (backstage_choice.h's numbers)
static_assert(std::size(kName) == size_t(svr2011::kBackstageChoices) + 1);

std::atomic<int> g_step{0};

bool Probe() {
  static const bool on = std::getenv("SVR2011_TEST_PRACTICE_PROBE") != nullptr;
  return on;
}

// The choice, 0 for off: what isn't installed counts as off.
int Picked() {
  static const char* const test = std::getenv("SVR2011_TEST_PRACTICE_ACCESS");
  const std::string now = test ? test : REXCVAR_GET(practice_backstage_access);
  for (int c = 1; c <= svr2011::kBackstageChoices; ++c)
    if (now == kName[c]) return svr2011::BackstageChoiceRow(c) >= 0 ? c : 0;
  return 0;
}

// The group of the main menu that is there now (0: none; its object, as menu_hooks.cpp's MainMenuOnScreen reads it). Any thread.
constexpr uint32_t kMenuObject = 0x82E3DB68, kMenuGroup = 380;
std::atomic<const uint8_t*> g_base{nullptr};
uint32_t MenuNow() {
  const uint8_t* base = g_base.load(std::memory_order_acquire);
  const uint32_t menu = base ? Rd32(base + kMenuObject) : 0;
  return menu ? Rd32(base + menu + kMenuGroup) : 0;
}
bool RowShows() { return MenuNow() == kPracticeMenu; }

// The game's practice and menu module asks for it (sub_82B8DC40, sub_82B8ED00, sub_82B90D30), no story match.
bool PracticeRingLoads(const uint8_t* base, uint32_t lr) {
  const auto in = [lr](uint32_t at, uint32_t words) { return lr > at && lr <= at + 4 * words; };
  return Rd32(base + kLive + kArena) == kPracticeArena && base[kLive] == 0 && !Rd32(base + kStory) && !svr2011::P2POnlineMode() &&
         !svr2011::P2PMatchLobby().in && (in(0x82B8DC40, 257) || in(0x82B8ED00, 220) || in(0x82B90D30, 272));
}

class Row final : public rex::ui::ImGuiDialog {
 public:
  explicit Row(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!RowShows()) return void(g_step = 0);
    std::vector<int> can = {0};
    for (int c = 1; c <= svr2011::kBackstageChoices; ++c)
      if (svr2011::BackstageChoiceRow(c) >= 0) can.push_back(c);
    const bool open = can.size() > 1;
    size_t at = size_t(std::find(can.begin(), can.end(), Picked()) - can.begin()) % can.size();
    if (const int step = g_step.exchange(0); open && step) {
      at = (at + can.size() + size_t(step + int(can.size()))) % can.size();
      rex::cvar::SetFlagByName("practice_backstage_access", kName[can[at]]);
      svr2011::SaveConfigSetting("practice_backstage_access", "\"" + std::string(kName[can[at]]) + "\"");
      REXLOG_INFO("backstage access: {} chosen for the practice ring", kName[can[at]]);
    }
    const auto hits = svr2011::DrawHudRow(io.DisplaySize.x, io.DisplaySize.y, 0.04f, open ? "BACKSTAGE ACCESS  LB/RB" : "BACKSTAGE ACCESS",
                                          can[at] ? svr2011::BackstageChoiceLabel(can[at]) : "OFF",
                                          open ? "Counts from the next time the practice ring loads." : "Needs a backstage mod: HCTP or SYM rooms.", "", !open);
    if (open && ImGui::IsMouseClicked(0)) {
      const ImVec2 m = io.MousePos;
      const auto in = [&](const float (&r)[4]) { return m.x >= r[0] && m.x <= r[2] && m.y >= r[1] && m.y <= r[3]; };
      if (in(hits.left)) g_step = -1;
      if (in(hits.right)) g_step = 1;
    }
  }
};

void Look(const uint8_t* base) {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point next = Clock::now();
  static uint32_t updates = 0, ran = 0, last = 0;
  const uint32_t clock = Rd32(base + kClock);
  ++updates, ran += clock != last, last = clock;
  if (Clock::now() < next) return;
  next = Clock::now() + std::chrono::seconds(5);
  REXLOG_INFO("practice probe: arena {}, rule {:02X}, story {}, clock {} (ran in {} of {} updates), menu {:X}, {} MB of memory free", Rd32(base + kLive + kArena),
              uint32_t(base[kLive]), Rd32(base + kStory) != 0, clock, ran, updates, MenuNow(), svr2011::ConsoleMemoryFree());
  updates = ran = 0;
}

}  // namespace

namespace svr2011 {

void InstallPracticeAccess(rex::ui::ImGuiDrawer* drawer) { new Row(drawer); }  // (lives for the whole run)

void PracticeAccessPad(uint16_t buttons) {
  static uint16_t was = 0;
  const uint16_t pressed = buttons & ~was;
  was = buttons;
  if (!(pressed & 0x0300) || !RowShows()) return;
  g_step = pressed & 0x0100 ? -1 : 1;  // (LB, RB)
}

void PracticeAccessUpdate(uint8_t* base) {
  g_base.store(base, std::memory_order_release);
  if (Probe()) Look(base);
  // (the main menu opens over a room: the arena, the men and the camera first)
  static bool was = false;
  const bool menu = MenuNow() != 0;
  const bool room = BackstageChoicePracticeIn();
  if (room && menu && !was && Rd32(base + kLive + kArena) == kPracticeArena) BackstageAccessBringBack();
  BackstageAccessShut(room && menu);  // (no prompt and no way through a gate under the menu)
  was = menu;
}

}  // namespace svr2011

REX_EXTERN(__imp__sub_821DF558);
REX_HOOK_RAW(sub_821DF558) {
  const uint32_t lr = uint32_t(ctx.lr);
  if (Probe())
    REXLOG_INFO("practice probe: arena {} loads for {:08X}, rule {:02X}, story {}, clock {}, {} MB of memory free", Rd32(base + kLive + kArena), lr,
                uint32_t(base[kLive]), Rd32(base + kStory) != 0, Rd32(base + kClock), svr2011::ConsoleMemoryFree());
  // (every other load takes the practice ring's room out, if it is still in: a story's arena comes here without sub_823EEB98, where a match does that)
  if (!svr2011::BackstageAccessByTestVariable()) svr2011::BackstageChoiceAtPractice(base, PracticeRingLoads(base, lr) ? Picked() : 0);
  svr2011::SessionMatchLoads(base, lr);  // (an online match's own rooms or arena: before its stage is asked for - menu_hooks.cpp)
  __imp__sub_821DF558(ctx, base);
}
