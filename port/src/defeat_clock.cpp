// WWE SmackDown vs. Raw 2011 - DEFEAT THE CLOCK (ONE ON ONE -> MORE MATCHES).
//
// Based on Chanakya's match tools (its rule, times and best time). A normal one on one (rule 0x00, match_types.cpp)
// player 1 has to win in the time chosen on the row's panel (menu_panel.h): their best time (5:00 until there is one)
// or 2 to 15 minutes. At 0:00 player 1 loses to the opponent - the lost byte (+447) and who by (+448), as any fall, so
// the game's own end of the match follows. A win faster than the best time becomes it.
//
// The time is the match's own frame count (0x82E3CD0C, 60 a second from the bell): a pause stops it, and a REMATCH,
// which doesn't set the match up again, starts it over by itself. Offline only (its row is in the offline menus).
// Test aids: SVR2011_TEST_MODE=defeat_clock, SVR2011_TEST_CLOCK=<seconds>.
#include "defeat_clock.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <string>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

#include "frame_rate.h"
#include "graphics_page.h"
#include "match_hud.h"
#include "match_tools.h"
#include "menu_panel.h"
#include "util.h"

REXCVAR_DEFINE_INT32(defeat_clock_time, 0, "UI",
                     "DEFEAT THE CLOCK: the time to win in, seconds (0: the best time; written by the game's menu)");
REXCVAR_DEFINE_INT32(defeat_clock_best, 0, "UI", "DEFEAT THE CLOCK: player 1's fastest win, seconds (0: none yet)");

namespace {

constexpr uint32_t kChars = 0x82E3CC50, kFrames = 0x82E3CD0C, kMatchOver = 0x82E3DE00 + 288;
constexpr uint32_t kLost = 447, kBeatenBy = 448, kPerson = 1156, kTeam = 1800;
constexpr int kFirstBest = 300, kTimes[] = {0, 120, 180, 240, 300, 420, 600, 900};  // s (0: the best time)
constexpr int64_t kBannerTime = 6000;                                               // ms

using svr2011::NowMs;

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

std::atomic<bool> g_on{false};
std::atomic<int> g_limit{kFirstBest};  // this match's, s
std::atomic<int> g_left{-1};           // s left (-1: not running)
bool g_done = false;                   // this match is decided (the world update's thread)
uint32_t g_last_frame = 0;
std::atomic<int> g_result{0};          // the banner: 1 won, 2 won and a new best time, 3 time's up
std::atomic<int> g_result_time{0};     // s
std::atomic<int64_t> g_result_at{0};   // ms

std::string Clock(int s) {
  const std::string sec = std::to_string(s % 60);
  return std::to_string(s / 60) + ":" + (sec.size() < 2 ? "0" : "") + sec;
}
int Best() { return std::clamp<int>(REXCVAR_GET(defeat_clock_best), 0, 3600); }
int Limit() {
  if (const std::string v = svr2011::Env("SVR2011_TEST_CLOCK"); !v.empty()) return std::max(std::atoi(v.c_str()), 1);
  const int t = std::clamp<int>(REXCVAR_GET(defeat_clock_time), 0, 3600);
  return t ? t : Best() ? Best() : kFirstBest;
}
void Save(const char* key, int value) {
  rex::cvar::SetFlagByName(key, std::to_string(value));
  svr2011::SaveConfigSetting(key, std::to_string(value));
}

void Result(int kind, int seconds) {
  g_done = true;
  g_result_time = seconds, g_result_at = NowMs(), g_result = kind;
}

class Hud final : public rex::ui::ImGuiDialog {
 public:
  explicit Hud(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_on.load() || !svr2011::InMatch()) return;
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (const int left = g_left.load(); left >= 0 && svr2011::MatchHudVisible())
      svr2011::DrawHudPanel(w, h, "DEFEAT THE CLOCK", Clock(left), "", left <= 30);
    // (the match's clock stops at its end: the banner goes by its own time)
    const int64_t t = NowMs() - g_result_at.load();
    if (const int r = g_result.load(); r && t < kBannerTime)
      svr2011::DrawHudBanner(w, h, r == 3 ? "TIME'S UP" : "YOU DEFEATED THE CLOCK",
                             r == 3 ? "YOUR OPPONENT WINS" : Clock(g_result_time.load()) + (r == 2 ? "  -  NEW BEST TIME" : ""),
                             float(t) / float(kBannerTime));
  }
};

class Panel final : public svr2011::MenuPanel {
 public:
  bool For(uint32_t label) override { return label == svr2011::kClockLabel; }
  int Lines() override { return 1; }
  std::string Name(int) override { return "TIME TO WIN IN"; }
  std::string Value(int) override {
    const int t = kTimes[At()];
    return t ? Clock(t) : "YOUR BEST TIME: " + (Best() ? Clock(Best()) : "NONE YET (" + Clock(kFirstBest) + ")");
  }
  void Step(int, int by) override {
    const int n = int(std::size(kTimes));
    rex::cvar::SetFlagByName("defeat_clock_time", std::to_string(kTimes[(At() + by + n) % n]));
    changed_ = true;
  }
  void Gone() override {
    if (changed_) Save("defeat_clock_time", kTimes[At()]);
    changed_ = false;
  }

 private:
  static int At() {
    const auto* const t = std::find(std::begin(kTimes), std::end(kTimes), int(REXCVAR_GET(defeat_clock_time)));
    return t == std::end(kTimes) ? 0 : int(t - kTimes);
  }
  bool changed_ = false;
};

}  // namespace

namespace svr2011 {

void InstallDefeatClock(rex::ui::ImGuiDrawer* drawer) {
  new Hud(drawer);
  new Panel();
}

bool DefeatClockShown() { return g_on.load() && g_left.load() >= 0; }

void DefeatClockSetup(bool on) {
  g_on = on;
  g_done = false;
  g_last_frame = 0;
  g_left = -1;
  g_result = 0;
  if (!on) return;
  g_limit = Limit();
  REXLOG_INFO("defeat the clock: {} to win (best {})", Clock(g_limit.load()), Best() ? Clock(Best()) : "none");
}

void DefeatClockUpdate(uint8_t* base) {
  if (!g_on.load()) return;
  const int32_t frame = int32_t(Rd32(base + kFrames));
  const uint32_t player = Rd32(base + kChars);
  if (!InMatch() || frame <= 0 || !player) {
    g_left = -1;
    return;
  }
  if (uint32_t(frame) < g_last_frame) {  // (a new match without a set-up: a REMATCH)
    g_done = false;
    g_result = 0;
    g_limit = Limit();  // (the best time may be a new one)
    REXLOG_INFO("defeat the clock: a new match (a rematch) - {} to win", Clock(g_limit.load()));
  }
  g_last_frame = uint32_t(frame);
  const int gone = frame / 60, limit = g_limit.load();
  if (g_done) return;
  g_left = std::max(limit - gone, 0);
  // The opponents: the match's people (0-5) of another team.
  const uint32_t team = Rd32(base + player + kTeam);
  uint32_t opponent = 0;
  bool won = false;
  for (uint32_t i = 1; i < 6; ++i) {
    const uint32_t c = Rd32(base + kChars + i * 4);
    if (!c || Rd32(base + c + kTeam) == team || Rd32(base + c + kTeam) >= 16) continue;
    if (!opponent) opponent = c;
    won = won || base[c + kLost];
  }
  if (base[player + kLost]) {  // (beaten in time, or both: no win)
    g_done = true;
    REXLOG_INFO("defeat the clock: player 1 lost at {}", Clock(gone));
    return;
  }
  if (won) {
    const int time = std::max(gone, 1);
    // (a test's time is no record: a few seconds would stay the best time for good)
    const bool best = svr2011::Env("SVR2011_TEST_CLOCK").empty() && (!Best() || time < Best());
    if (best) Save("defeat_clock_best", time);
    Result(best ? 2 : 1, time);
    REXLOG_INFO("defeat the clock: won in {} (of {}){}", Clock(time), Clock(limit), best ? " - the new best time" : "");
    return;
  }
  if (Rd32(base + kMatchOver)) {
    g_done = true;
    REXLOG_INFO("defeat the clock: the match ended at {} with no winner", Clock(gone));
    return;
  }
  if (gone < limit || !opponent) return;
  base[player + kLost] = 1;
  base[player + kBeatenBy] = uint8_t(Rd32(base + opponent + kPerson));
  Result(3, limit);
  REXLOG_INFO("defeat the clock: time's up at {} - player 1 loses", Clock(limit));
}

}  // namespace svr2011
