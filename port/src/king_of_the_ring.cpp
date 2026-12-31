// WWE SmackDown vs. Raw 2011 - KING OF THE RING (see king_of_the_ring.h).
#include "king_of_the_ring.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cstdlib>
#include <mutex>
#include <random>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>

#include "frame_rate.h"
#include "graphics_page.h"
#include "match_hud.h"
#include "match_tools.h"
#include "menu_panel.h"
#include "mystery_opponent.h"
#include "util.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_INT32(king_of_the_ring_size, 8, "UI", "KING OF THE RING: 4, 8 or 16 superstars (written by the game's menu)");
REXCVAR_DEFINE_STRING(king_of_the_ring_state, "", "UI",
                      "KING OF THE RING: the tournament being played, a round's superstars between the semicolons (written by the game)");

namespace {

using svr2011::NowMs;
using svrfmt::Rd32;

constexpr uint32_t kChars = 0x82E3CC50, kFrames = 0x82E3CD0C, kMatch = 0x82EDEB48;
constexpr uint32_t kSlots = 432, kSlotSize = 2116, kLost = 447, kBeatenBy = 448;
constexpr int kSizes[] = {4, 8, 16};
constexpr int64_t kBannerTime = 7000;  // ms
constexpr int kSettle = 10;            // updates from the first one beaten to the result (both may be)

// The rounds so far, each its superstars in bracket order (1st against 2nd, 3rd against 4th, ...); the player is always
// the first, as long as they are in it. The last round of one superstar is the king.
using Bracket = std::vector<std::vector<uint32_t>>;

std::mutex g_mutex;  // (the bracket and what goes with it)
Bracket g_rounds;
bool g_loaded = false;
bool g_new = false;      // the panel: start a new one
bool g_make = false;     // this match starts a new one
std::string g_opponent;  // this match's, by name and id
uint32_t g_opponent_id = 0;
uint8_t* g_base = nullptr;

std::atomic<bool> g_on{false};
bool g_counted = false;  // this set-up's match has its result (the world update's thread, as the next two)
int g_beaten_for = 0;
uint32_t g_last_frame = 0;

std::string g_banner, g_banner_sub;  // (under g_mutex)
int64_t g_banner_at = 0;

std::mt19937& Rng() {
  static std::mt19937 rng{std::random_device{}()};
  return rng;
}

bool Running(const Bracket& r) { return !r.empty() && r.back().size() > 1; }

int Size() {
  int n = REXCVAR_GET(king_of_the_ring_size);
  if (const std::string v = svr2011::Env("SVR2011_TEST_KING"); !v.empty()) n = std::atoi(v.c_str());
  return std::find(std::begin(kSizes), std::end(kSizes), n) == std::end(kSizes) ? 8 : n;
}

// "139,161,...;139,...": every round half of the one before, each id from it. Anything else: none.
Bracket Parse(const std::string& s) {
  Bracket rounds(1);
  uint32_t n = 0;
  bool digits = false;
  for (size_t i = 0; i <= s.size(); ++i) {
    const char c = i < s.size() ? s[i] : ';';
    if (c >= '0' && c <= '9') {
      n = std::min<uint32_t>(n * 10 + uint32_t(c - '0'), 100000), digits = true;
      continue;
    }
    if ((c != ',' && c != ';') || !digits || n >= 1000) return {};  // (0: the Created Superstar in save slot 0)
    rounds.back().push_back(n), n = 0, digits = false;
    if (c == ';' && i < s.size()) rounds.emplace_back();
  }
  const size_t size = rounds[0].size();
  if (size != 4 && size != 8 && size != 16) return {};
  for (size_t r = 1; r < rounds.size(); ++r) {
    if (rounds[r].size() * 2 != rounds[r - 1].size()) return {};
    for (size_t i = 0; i < rounds[r].size(); ++i)
      if (rounds[r][i] != rounds[r - 1][2 * i] && rounds[r][i] != rounds[r - 1][2 * i + 1]) return {};
  }
  return rounds;
}

// (g_mutex held, as in what follows)
void Load() {
  if (g_loaded) return;
  g_loaded = true;
  if (const std::string s = REXCVAR_GET(king_of_the_ring_state); !s.empty()) g_rounds = Parse(s);
}
void Save() {
  std::string s;
  for (size_t r = 0; r < g_rounds.size(); ++r)
    for (size_t i = 0; i < g_rounds[r].size(); ++i) s += (i ? "," : r ? ";" : "") + std::to_string(g_rounds[r][i]);
  rex::cvar::SetFlagByName("king_of_the_ring_state", s);
  svr2011::SaveConfigSetting("king_of_the_ring_state", "\"" + s + "\"");
}

std::string NameOf(uint32_t id, bool player = false) {
  std::string n = g_base ? svr2011::Upper(svr2011::SuperstarName(g_base, id)) : std::string();
  return !n.empty() ? n : player ? "YOU" : "?";
}
std::string RoundName(size_t left) {
  return left == 2 ? "FINAL" : left == 4 ? "SEMI-FINAL" : left == 8 ? "QUARTER-FINAL" : "FIRST ROUND";
}

// The next round, the player's match as told, the others drawn.
void Advance(bool player_won, bool player_in) {
  const auto& now = g_rounds.back();
  std::vector<uint32_t> next;
  for (size_t i = 0; i + 1 < now.size(); i += 2)
    next.push_back(!i && player_in ? now[player_won ? 0 : 1] : now[i + Rng()() % 2]);
  g_rounds.push_back(next);
}

// One superstar replaced by another wherever they are in the bracket.
void Replace(uint32_t was, uint32_t with) {
  for (auto& round : g_rounds) std::replace(round.begin(), round.end(), was, with);
}

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_on.load() || !svr2011::InMatch()) return;
    std::lock_guard lock(g_mutex);
    const int64_t t = NowMs() - g_banner_at;
    if (!g_banner.empty() && t < kBannerTime)
      svr2011::DrawHudBanner(io.DisplaySize.x, io.DisplaySize.y, g_banner, g_banner_sub, float(t) / float(kBannerTime));
  }
};

class Panel final : public svr2011::MenuPanel {
 public:
  bool For(uint32_t label) override { return label == svr2011::kKingLabel; }
  int Lines() override {
    std::lock_guard lock(g_mutex);
    Load();
    return Running(g_rounds) && g_new ? 2 : 1;
  }
  std::string Name(int line) override {
    std::lock_guard lock(g_mutex);
    return Running(g_rounds) && !line ? "TOURNAMENT" : "SUPERSTARS";
  }
  std::string Value(int line) override {
    std::lock_guard lock(g_mutex);
    if (!Running(g_rounds) || line) return std::to_string(Size());
    if (g_new) return "START A NEW ONE";
    return RoundName(g_rounds.back().size()) + ": " + NameOf(g_rounds.back()[0], true) + " VS. " + NameOf(g_rounds.back()[1]);
  }
  void Step(int line, int by) override {
    std::lock_guard lock(g_mutex);
    if (Running(g_rounds) && !line) {
      g_new = !g_new;
      return;
    }
    const auto at = std::find(std::begin(kSizes), std::end(kSizes), Size()) - std::begin(kSizes);
    rex::cvar::SetFlagByName("king_of_the_ring_size", std::to_string(kSizes[(at + by + 3) % 3]));
    changed_ = true;
  }
  void Gone() override {
    if (changed_) svr2011::SaveConfigSetting("king_of_the_ring_size", std::to_string(Size()));
    changed_ = false;
  }

 private:
  bool changed_ = false;
};

}  // namespace

namespace svr2011 {

void InstallKingOfTheRing(rex::ui::ImGuiDrawer* drawer, rex::memory::Memory* memory) {
  g_base = memory->virtual_membase();
  new Overlay(drawer);
  new Panel();
}

void KingOfTheRingSetup(bool on) {
  std::lock_guard lock(g_mutex);
  g_on = on;
  g_counted = false, g_beaten_for = 0, g_last_frame = 0;
  g_opponent.clear(), g_opponent_id = 0, g_banner.clear();
  if (!on) return;
  Load();
  g_make = g_new || !Running(g_rounds);
  REXLOG_INFO("king of the ring: {}", g_make ? "a new tournament of " + std::to_string(Size()) : "the " + RoundName(g_rounds.back().size()));
}

uint32_t KingOfTheRingOpponent(uint8_t* base, uint32_t player) {
  std::lock_guard lock(g_mutex);
  if (!g_on.load() || player >= 512) return 0;  // (512: nobody. 0 is a Created Superstar)
  // (the match has its result - a REMATCH, or its people asked for again: the same opponent, the bracket as it is)
  if (g_counted) return g_opponent_id;
  if (g_make) {
    std::vector<uint32_t> in = {player};
    const size_t size = size_t(Size());
    while (in.size() < size) {
      const uint32_t id = RandomSuperstar(base, player, in);
      if (!id) break;
      in.push_back(id);
    }
    // (not enough of the player's gender: a smaller one)
    size_t n = size;
    while (n > in.size()) n /= 2;
    if (n < 4) return 0;
    in.resize(n);
    g_rounds = {in};
    g_make = g_new = false;
    REXLOG_INFO("king of the ring: {} superstars", n);
  } else {
    // Whoever the player picks now has their place; someone else in the bracket who is that superstar gets the old one's.
    const uint32_t was = g_rounds.back()[0];
    if (was != player) {
      for (const uint32_t id : std::vector<uint32_t>(g_rounds[0]))
        if (id != was && SameSuperstar(base, id, player)) Replace(id, 1000);  // (a mark)
      Replace(was, player);
      // (not a Created Superstar, ids below 50: only the select screen makes one ready to play)
      const uint32_t other = was >= 50 && !SameSuperstar(base, was, player) ? was : RandomSuperstar(base, player, g_rounds[0]);
      Replace(1000, other ? other : was);
    }
    // Anyone who isn't installed any more: someone else.
    for (const uint32_t id : std::vector<uint32_t>(g_rounds[0]))
      if (id != player && SuperstarName(base, id).empty())
        if (const uint32_t other = RandomSuperstar(base, player, g_rounds[0])) Replace(id, other);
  }
  Save();
  const uint32_t opponent = g_rounds.back()[1];
  g_opponent = NameOf(opponent), g_opponent_id = opponent;
  REXLOG_INFO("king of the ring: {} - {} against {} ({})", RoundName(g_rounds.back().size()), player, opponent, g_opponent);
  return opponent;
}

std::string KingOfTheRingOpponentName() {
  std::lock_guard lock(g_mutex);
  return g_opponent;
}

void KingOfTheRingUpdate(uint8_t* base) {
  if (!g_on.load() || g_counted) return;
  const int32_t frame = int32_t(Rd32(base + kFrames));
  const uint32_t me = Rd32(base + kChars), them = Rd32(base + kChars + 4), match = Rd32(base + kMatch);
  if (!InMatch() || frame <= 0 || !me || !them || !match) return;
  if (uint32_t(frame) < g_last_frame) g_beaten_for = 0;  // (a REMATCH after no result)
  g_last_frame = uint32_t(frame);
  // (test aid SVR2011_TEST_KING_FALL=<s>:<0|1>: after <s> seconds player 1 (0) or the opponent (1) is beaten)
  static const std::string fall = svr2011::Env("SVR2011_TEST_KING_FALL");
  if (const size_t at = fall.find(':'); at != std::string::npos && frame >= std::atoi(fall.c_str()) * 60 && !base[me + kLost] && !base[them + kLost]) {
    const bool mine = fall[at + 1] == '0';
    base[(mine ? me : them) + kLost] = 1, base[(mine ? me : them) + kBeatenBy] = mine ? 1 : 0;
    REXLOG_INFO("king of the ring: test - person {} is beaten", mine ? 0 : 1);
  }
  const bool lost = base[me + kLost], won = base[them + kLost];
  if (!lost && !won) return;
  if (++g_beaten_for < kSettle) return;
  std::lock_guard lock(g_mutex);
  if (!Running(g_rounds)) return;
  const uint32_t opponent = Rd32(base + match + kSlots + kSlotSize + 8) / 100;
  if (lost && won) {
    if (g_beaten_for == kSettle) {
      REXLOG_INFO("king of the ring: no winner - the match is played again");
      g_banner = "NO WINNER", g_banner_sub = "THE MATCH IS PLAYED AGAIN", g_banner_at = NowMs();
    }
    return;
  }
  g_counted = true;
  if (opponent != g_rounds.back()[1]) {
    REXLOG_WARN("king of the ring: the opponent is {}, not {} - the match doesn't count", opponent, g_rounds.back()[1]);
    return;
  }
  Advance(won, true);
  while (lost && Running(g_rounds)) Advance(false, false);
  Save();
  const std::string king = Running(g_rounds) ? "" : NameOf(g_rounds.back()[0], won);
  if (lost) g_banner = "ELIMINATED", g_banner_sub = king + " IS THE KING OF THE RING";
  else if (!king.empty()) g_banner = "KING OF THE RING", g_banner_sub = king;
  else g_banner = "YOU ADVANCE", g_banner_sub = RoundName(g_rounds.back().size()) + " AGAINST " + NameOf(g_rounds.back()[1]);
  g_banner_at = NowMs();
  REXLOG_INFO("king of the ring: player 1 {} at frame {} - {}: {}", won ? "won" : "lost", frame, g_banner, g_banner_sub);
}

void DrawKingOfTheRing(float dw, float dh) {
  std::lock_guard lock(g_mutex);
  if (g_rounds.empty()) return;
  const float w = std::min(dw, dh * 16.0f / 9.0f), h = w * 9.0f / 16.0f, ox = (dw - w) * 0.5f, oy = (dh - h) * 0.5f, s = h / 720.0f;
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  ImFont* font = svr2011::MatchHudFont();
  const ImU32 white = IM_COL32(255, 255, 255, 255), gold = IM_COL32(255, 200, 60, 255), grey = IM_COL32(130, 130, 136, 255);
  const auto text = [&](float x, float y, float size, float room, const std::string& t, ImU32 colour) {
    const ImVec2 z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, t.c_str());
    if (z.x > room && z.x > 0) y += size * 0.5f * (1.0f - room / z.x), size *= room / z.x;
    dl->AddText(font, size, ImVec2(x, y), colour, t.c_str());
  };
  dl->AddRectFilled(ImVec2(0, 0), ImVec2(dw, dh), IM_COL32(8, 8, 12, 255));
  dl->AddRectFilled(ImVec2(ox, oy + 84 * s), ImVec2(ox + w, oy + 88 * s), IM_COL32(200, 30, 32, 255));
  text(ox + 0.05f * w, oy + 26 * s, 46 * s, 0.55f * w, "KING OF THE RING", white);
  text(ox + 0.68f * w, oy + 36 * s, 32 * s, 0.27f * w, RoundName(g_rounds.back().size()), gold);
  const size_t size = g_rounds[0].size();
  size_t columns = 1;
  for (size_t n = size; n > 1; n /= 2) ++columns;
  const float top = 108 * s, area = h - top - 28 * s, column = 0.90f * w / float(columns), box = std::min(34 * s, area / float(size) * 0.84f);
  const auto y_of = [&](size_t round, size_t i) {
    return oy + top + area * (float(i) + 0.5f) / float(size >> round);
  };
  for (size_t r = 0; r < columns; ++r)
    for (size_t i = 0; i < size >> r; ++i) {
      const float x = ox + 0.05f * w + column * float(r), y = y_of(r, i), right = x + column - 26 * s;
      const bool known = r < g_rounds.size(), over = r + 1 < g_rounds.size();
      const uint32_t id = known ? g_rounds[r][i] : 0;
      const bool out = over && g_rounds[r + 1][i / 2] != id, mine = known && !i, now = known && !over && i < 2 && Running(g_rounds);
      dl->AddRectFilled(ImVec2(x, y - box * 0.5f), ImVec2(right, y + box * 0.5f), now ? IM_COL32(92, 16, 20, 255) : IM_COL32(30, 30, 36, 255), 3 * s);
      if (r + 1 < columns) {  // (to the next round)
        const ImU32 line = IM_COL32(90, 90, 98, 255);
        const float mid = right + 13 * s;
        dl->AddLine(ImVec2(right, y), ImVec2(mid, y), line, 2 * s);
        dl->AddLine(ImVec2(mid, y), ImVec2(mid, y_of(r + 1, i / 2)), line, 2 * s);
        if (i % 2) dl->AddLine(ImVec2(mid, y_of(r + 1, i / 2)), ImVec2(right + 26 * s, y_of(r + 1, i / 2)), line, 2 * s);
      }
      if (known) text(x + 8 * s, y - box * 0.36f, box * 0.72f, right - x - 16 * s, NameOf(id, mine), out ? grey : mine ? gold : white);
    }
  svr2011::HudShot("bracket " + RoundName(g_rounds.back().size()) + (g_rounds.size() > 1 ? " later" : ""));
}

}  // namespace svr2011
