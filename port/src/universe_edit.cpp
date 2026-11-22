// EDIT UNIVERSE in the WWE Universe hub (universe_edit.h).
//
// The hub's left menu is five ready-made arrangements in its layout: groups 6-10 ("universemenu01" - "05"), one for
// each top item being open - MATCHES (SELECT MATCH, CUSTOM MATCH), SCHEDULE, RANKINGS (RAW, SMACKDOWN), NEWS, MY WWE
// (SUPERSTARS, TEAMS). Group 1 has a sprite per arrangement; the one whose hidden flag (+196) is 0 is drawn. The
// cursor runs down all the rows in turn and wraps from TEAMS to SELECT MATCH.
//
// A sprite is 256 bytes: +4 x, +8 y (in its arrangement), +20 width, +24 height, +196 hidden; a text sprite has its
// text at +216 (a C string) and its colour at +200 / +204 / +208 (dimmed while the cursor is in the right panel).
// In MY WWE's arrangement (group 10): 0-3 the other items' bars, 4-6 the open item's frame (top, middle, bottom),
// 7 / 8 the two rows' bars, 9 / 10 the selected row's bar, 11-15 the items' texts, 16 / 17 the rows' texts.
//
// EDIT UNIVERSE is built from copies of those sprites. The game sets which arrangement is drawn every frame, so
// ours go into the one on screen: each frame the group table's entry for it (count, sprites) is pointed at a
// longer copy of our own - the game's sprites, then ours - and pointed back at the start of the next frame's
// pass, with whatever the game wrote into the copy meanwhile carried over. The group table and the sprites are
// one block of the layout's, so no entry is ever freed by itself.
//  - closed: its bar and text under the game's menu;
//  - open (DOWN from TEAMS): in the copy MY WWE's rows and frame are hidden and its bar drawn closed; under it the
//    open EDIT UNIVERSE: frame, title, five rows.
#include "universe_edit.h"

#include "extra_universe.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/memory.h>

namespace svr2011 {
namespace {

constexpr uint32_t kRoot = 0x82EDE628;
constexpr uint32_t kRec = 256;
constexpr int kRows = 5;
const char* const kTitle = "EDIT UNIVERSE";
const char* const kRowText[kRows] = {"EDIT SCHEDULE", "EDIT SHOWS", "EDIT CHAMPIONSHIPS", "EDIT CUTSCENES", "RESET UNIVERSE"};

rex::memory::Memory* g_memory = nullptr;
rex::input::InputSystem* g_input = nullptr;
std::atomic<bool> g_active{false};      // the cursor is in EDIT UNIVERSE
std::atomic<bool> g_at_teams{false};    // the game's cursor is on TEAMS, in the left menu: DOWN is ours
std::atomic<bool> g_wait_release{false};
int g_row = 0;
uint32_t g_layout = 0;
uint32_t g_title_text = 0;
std::array<uint32_t, kRows> g_row_text{};
uint16_t g_pad_was = 0;
std::chrono::steady_clock::time_point g_repeat_at{};

constexpr uint32_t kExtra = 16;   // (our sprites after the game's)
constexpr uint32_t kMost = 24;    // (the game's sprites in an arrangement, at most: 20)
struct Swapped {  // the on-screen arrangement's table entry pointed at our copy
  bool on = false;
  uint32_t entry = 0, at = 0, count = 0;  // (the table entry; the game's sprites and their number)
  std::vector<uint8_t> shown;              // (our copy as we left it: what differs later, the game wrote)
};
Swapped g_swap;
uint32_t g_copy = 0;  // (guest memory for the copy: (kMost + kExtra) sprites)

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
void WrF(uint8_t* p, float v) {
  uint32_t u;
  std::memcpy(&u, &v, 4);
  Wr32(p, u);
}
float RdF(const uint8_t* p) {
  const uint32_t u = Rd32(p);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

uint32_t Text(const char* s) {
  const uint32_t at = g_memory->SystemHeapAlloc(uint32_t(std::strlen(s) + 1));
  if (at) std::strcpy(g_memory->TranslateVirtual<char*>(at), s);
  return at;
}

}  // namespace

void InstallUniverseEdit(rex::memory::Memory* memory, rex::input::InputSystem* input) {
  g_memory = memory;
  g_input = input;
}

bool UniverseEditHoldsInput() { return false; }  // (the pad is taken in the tick, as the game reads it)

void UniverseEditTick(uint8_t* base, uint8_t* pad_state) {
  using namespace rex::input;
  if (!ExtraUniverseOption() || !g_memory) return;
  auto rd = [&](uint32_t a) { return Rd32(base + a); };
  const uint32_t root = rd(kRoot), layout = root ? rd(root + 128) : 0, groups = layout ? rd(layout + 12) : 0;
  auto group = [&](uint32_t g, uint32_t* count) {
    *count = groups ? rd(groups + g * 12) : 0;
    return groups ? rd(groups + g * 12 + 4) : 0;
  };
  uint32_t n1 = 0;
  const uint32_t flags = group(1, &n1);
  // (the hub's layout: group 1 has the six "universemenu" sprites)
  const bool hub = flags && n1 == 6 && std::memcmp(base + flags + 80, "universemenu01", 14) == 0;
  if (!hub || layout != g_layout) {  // (gone, or another one: nothing of ours is in it)
    g_swap = {};
    g_layout = hub ? layout : 0;
    if (hub) REXLOG_INFO("[svr2011] universe edit: the hub's menu found (layout {:08X})", layout);
    if (!hub) {
      g_active = false, g_at_teams = false;
      return;
    }
  }
  // ---- the game's arrangement back in its table entry; what the game wrote into our copy goes into its own
  if (g_swap.on) {
    const uint8_t* ours = base + g_copy;
    for (uint32_t i = 0; i < g_swap.count * kRec; ++i)
      if (ours[i] != g_swap.shown[i]) base[g_swap.at + i] = ours[i];
    Wr32(base + g_swap.entry + 76, g_swap.count);
    Wr32(base + g_swap.entry + 112, g_swap.at);
    g_swap.on = false;
  }

  int open = -1;  // the game's open item: 0 MATCHES ... 4 MY WWE
  for (int i = 0; i < 5; ++i)
    if (rd(flags + uint32_t(i) * kRec + 196) == 0) open = open < 0 ? i : 5;
  if (open < 0 || open > 4) {  // (none, or two: between screens)
    g_at_teams = false;
    return;
  }
  uint32_t nw = 0;
  const uint32_t wwe = group(10, &nw);
  if (!wwe || nw < 18) return;
  // the cursor on TEAMS with the left menu in charge: its selected bar shown, the menu's texts at full colour
  const bool at_teams = open == 4 && rd(wwe + 10 * kRec + 196) == 0 && RdF(base + wwe + 11 * kRec + 200) > 0.9f;
  g_at_teams = at_teams && !g_active;
  if (static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_EDIT_LOG") != nullptr; log) {
    static int was = -1;
    const int now_state = open * 100 + (at_teams ? 10 : 0) + (g_active ? 1 : 0);
    if (now_state != was) REXLOG_INFO("[svr2011] universe edit: test - open item {}, on TEAMS {}, ours {} (rows' bars {} {}, text colour {:.2f})", open, at_teams, g_active.load(), rd(wwe + 9 * kRec + 196), rd(wwe + 10 * kRec + 196), RdF(base + wwe + 11 * kRec + 200));
    was = now_state;
  }
  if (g_active && open != 4) g_active = false;  // (the game moved on by itself)

  // ---- the controller
  // (the controller as the game just read it: XINPUT_STATE, big-endian - buttons at +4, the left stick's y at +10)
  uint16_t pad = 0;
  if (pad_state) {
    pad = uint16_t(pad_state[4] << 8 | pad_state[5]);
    const int16_t ly = int16_t(pad_state[10] << 8 | pad_state[11]);
    if (ly > 16000) pad |= X_INPUT_GAMEPAD_DPAD_UP;
    if (ly < -16000) pad |= X_INPUT_GAMEPAD_DPAD_DOWN;
  }
  const uint16_t pressed = uint16_t(pad & ~g_pad_was);
  const bool take = pad_state && (g_active || g_wait_release || (at_teams && (pad & X_INPUT_GAMEPAD_DPAD_DOWN)));
  const auto now = std::chrono::steady_clock::now();
  uint16_t act = pressed;
  if (pad & (X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN)) {
    if (pressed) g_repeat_at = now + std::chrono::milliseconds(400);
    else if (now >= g_repeat_at) act |= pad & (X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN), g_repeat_at = now + std::chrono::milliseconds(120);
  }
  g_pad_was = pad;
  if (g_wait_release && pad == 0) g_wait_release = false;
  if (take) std::memset(pad_state + 4, 0, 12);  // (the game sees an idle controller: buttons, triggers, sticks)
  if (!g_active) {
    if (at_teams && (pressed & X_INPUT_GAMEPAD_DPAD_DOWN)) {
      g_active = true;
      g_row = 0;
      REXLOG_INFO("[svr2011] universe edit: opened");
    }
  } else {
    if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_row = std::min(g_row + 1, kRows - 1);
    if (act & X_INPUT_GAMEPAD_DPAD_UP) {
      if (g_row == 0) g_active = false, g_wait_release = true;  // (back up to TEAMS, where the game's cursor still is)
      else --g_row;
    }
    if (pressed & X_INPUT_GAMEPAD_B) g_active = false, g_wait_release = true;
    if (pressed & X_INPUT_GAMEPAD_A) REXLOG_INFO("[svr2011] universe edit: {} chosen", kRowText[g_row]);
    if (!g_active) REXLOG_INFO("[svr2011] universe edit: closed");
  }

  // ---- our sprites, after the game's in a copy of the arrangement on screen
  if (!g_title_text) {
    g_title_text = Text(kTitle);
    for (int i = 0; i < kRows; ++i) g_row_text[i] = Text(kRowText[i]);
    g_copy = g_memory->SystemHeapAlloc((kMost + kExtra) * kRec);
  }
  uint32_t count = 0;
  // (the arrangement's own record - the "set" its group 1 sprite points at: +76 its sprite count, +112 its sprites)
  const uint32_t entry = rd(flags + uint32_t(open) * kRec + 192), game = group(uint32_t(6 + open), &count);
  if (!entry || rd(entry + 76) != count || rd(entry + 112) != game) return;
  if (!g_copy || !game || count < 13 || count > kMost) return;
  std::memcpy(base + g_copy, base + game, size_t(count) * kRec);
  uint32_t at = g_copy + count * kRec;
  const uint32_t end = at + kExtra * kRec;
  auto next = [&] { const uint32_t r = at; if (at + kRec < end) at += kRec; return r; };
  auto put = [&](uint32_t from, float y) {  // a copy of one of MY WWE's sprites, at another height
    const uint32_t to = next();
    std::memcpy(base + to, base + from, kRec);
    WrF(base + to + 8, y);
    Wr32(base + to + 196, 0);
    return to;
  };
  auto text = [&](uint32_t from, float y, uint32_t string, bool lit) {
    const uint32_t to = put(from, y);
    Wr32(base + to + 216, string);
    const float c = lit ? 1.0f : 0.47f;
    WrF(base + to + 200, c), WrF(base + to + 204, c), WrF(base + to + 208, c);
  };
  if (!g_active) {
    // closed: a bar and its text under the game's menu
    const float y = (open == 1 || open == 3) ? 90.0f : 132.0f;  // (all closed: MY WWE ends at 88; one open: at 130)
    put(wwe + 0 * kRec, y);  // (a closed item's bar)
    text(wwe + 11 * kRec, y, g_title_text, RdF(base + wwe + 11 * kRec + 200) > 0.9f);
  } else {
    // open (the arrangement is MY WWE's): its frame, rows and their texts hidden, its bar drawn closed
    for (uint32_t i : {4u, 5u, 6u, 7u, 8u, 9u, 10u, 16u, 17u}) Wr32(base + g_copy + i * kRec + 196, 1);
    WrF(base + g_copy + 15 * kRec + 8, 72.0f);  // (MY WWE's text: a closed item's height)
    for (uint32_t o : {200u, 204u, 208u}) WrF(base + g_copy + 15 * kRec + o, 1.0f);  // (and a closed item's colour)
    put(wwe + 0 * kRec, 72.0f);
    const float top = 90.0f;
    put(wwe + 4 * kRec, top);                               // the frame: top
    const uint32_t middle = put(wwe + 5 * kRec, top + 8);    // middle, stretched to five rows
    WrF(base + middle + 24, 42.0f + 18.0f * float(kRows - 2));
    put(wwe + 6 * kRec, top + 50 + 18.0f * float(kRows - 2));  // bottom
    text(wwe + 15 * kRec, top + 1, g_title_text, true);
    for (int i = 0; i < kRows; ++i) {
      const float y = top + 17 + 18.0f * float(i);
      put(wwe + (i == g_row ? 9u : 7u) * kRec, y);  // (the selected row's bar, or a row's)
      text(wwe + 16 * kRec, y, g_row_text[i], true);
    }
  }
  const uint32_t total = (at - g_copy) / kRec;
  g_swap.on = true, g_swap.entry = entry, g_swap.at = game, g_swap.count = count;
  g_swap.shown.assign(base + g_copy, base + g_copy + size_t(count) * kRec);
  Wr32(base + entry + 76, total);
  Wr32(base + entry + 112, g_copy);
}

}  // namespace svr2011
