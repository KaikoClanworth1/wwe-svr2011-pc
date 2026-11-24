// CREATE AN ENTRANCE: the attire row under the EASY / ADVANCED popup (cae_attire.h) - its state and input. The row
// itself is the game's own sprites (superstar_mods.cpp, CaeAttireSprites): the popup shown as the game's 3-row one.
#include "cae_attire.h"

#include <chrono>
#include <cstdint>
#include <mutex>

#include <rex/logging.h>

namespace svr2011 {
namespace {

// (XINPUT_GAMEPAD buttons, as the guest's state holds them: big-endian at +4)
constexpr uint16_t kLeft = 0x0004, kRight = 0x0008, kA = 0x1000, kB = 0x2000;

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

}  // namespace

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

bool CaeAttireRow(uint32_t* attire, uint32_t* mask) {
  std::lock_guard<std::mutex> lock(g_mu);
  if (attire) *attire = g_attire;
  if (mask) *mask = g_mask;
  return g_open;
}

// Player 1's pad as the game read it (frame_rate.cpp's XamInputGetState hook - where the scripted pad and the
// touch controller show too): the row's LEFT / RIGHT, and the A / B that close the popup. Nothing is taken from the
// game (the popup ignores LEFT / RIGHT; its A / B are its own).
void CaeAttirePad(const uint8_t* state) {
  std::lock_guard<std::mutex> lock(g_mu);
  const uint16_t b = uint16_t(state[4] << 8 | state[5]);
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
