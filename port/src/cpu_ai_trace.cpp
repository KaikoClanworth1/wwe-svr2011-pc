// WWE SmackDown vs. Raw 2011 - a test aid: what each CPU's AI decides (docs/CPU_AI.md).
//
// The CPU's AI is data: com.pac's state machines (JUDESTATEMACHINE), whose states hold up to four slots - a
// percentage pick (type 3), a condition branch (type 4), a wait (type 5) or an action (type 10 and up: 64 finisher,
// 69 signature, 22 pin, 11 grapple, 106 strike ...). A state's runner is sub_82859E20 (its +32: the four slots,
// +56 the unit, whose +0 is the AI object of sub_8280CFD0, whose +0 is the character); an action starts in
// sub_8285A8C8 (+12 its number). SVR2011_TEST_JUDE_LOG=1 logs each state a CPU enters and each action, and once a
// second each wrestler's stats block (character +2572) for the momentum fields. Reads only.
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>

#include <fmt/format.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

namespace {

bool On() {
  static const bool on = std::getenv("SVR2011_TEST_JUDE_LOG") != nullptr;
  return on;
}
uint32_t R32(const uint8_t* base, uint32_t a) {
  const uint8_t* p = base + a;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint32_t R16(const uint8_t* base, uint32_t a) { return uint32_t(base[a]) << 8 | base[a + 1]; }
float RF(const uint8_t* base, uint32_t a) {
  const uint32_t v = R32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
bool Ptr(uint32_t p) { return p >= 0x40000000u && p < 0xF0000000u && !(p & 3); }

// The person (0-5 wrestlers) of a unit, or -1.
int PersonOfUnit(const uint8_t* base, uint32_t unit) {
  if (!Ptr(unit)) return -1;
  const uint32_t ai = R32(base, unit);
  if (!Ptr(ai)) return -1;
  const uint32_t ch = R32(base, ai);
  if (!Ptr(ch)) return -1;
  const uint32_t person = R32(base, ch + 1156);
  return person < 16 ? int(person) : -1;
}

}  // namespace

// Once a second (match frames), a wrestler's stats block - from the state runner, which runs each update.
namespace {
void StatsLine(const uint8_t* base, uint32_t unit) {
  if (!Ptr(unit)) return;
  const uint32_t ai = R32(base, unit);
  if (!Ptr(ai)) return;
  const uint32_t ch = R32(base, ai);
  if (!Ptr(ch)) return;
  const uint32_t person = R32(base, ch + 1156);
  if (person >= 6) return;
  static bool slots_logged = false;  // (once: the match's people records - *0x82E3DDFC + 132 + i * 52, +12 the "has an AI" byte)
  if (!slots_logged) {
    slots_logged = true;
    const uint32_t people = R32(base, 0x82E3DDFC);
    for (uint32_t i = 0; i < 6 && Ptr(people); ++i) {
      std::string hex;
      for (uint32_t o = 0; o < 52; ++o) hex += fmt::format("{:02X}{}", base[people + 132 + i * 52 + o], o % 4 == 3 ? " " : "");
      REXLOG_INFO("[svr2011] jude: people record {}: {}", i, hex);
    }
  }
  static uint32_t last[6] = {};
  const uint32_t frames = R32(base, 0x82E3CD0C);
  if (frames - last[person] < 60) return;
  last[person] = frames;
  const uint32_t stats = R32(base, ch + 2572);
  std::string s;
  if (Ptr(stats))
    for (uint32_t o = 128; o < 216; o += 4) s += fmt::format(" {}:{:.1f}/{:X}", o, RF(base, stats + o), R32(base, stats + o));
  REXLOG_INFO("[svr2011] jude: person {} update frame {} level {}/{} motion {} target {} stats{}", person, frames,
              R32(base, ai + 28), R32(base, ai + 32), R32(base, ch + 212),
              Ptr(R32(base, ai + 20)) ? int(R32(base, R32(base, ai + 20) + 1156)) : -1, s);
}
}  // namespace

// A state's runner: at its start (phase 0), the state's slots.
REX_EXTERN(__imp__sub_82859E20);
REX_HOOK_RAW(sub_82859E20) {
  const uint32_t st = ctx.r3.u32;
  if (On() && Ptr(st)) StatsLine(base, R32(base, st + 56));
  if (On() && Ptr(st) && R32(base, st + 60) == 0) {
    std::string s;
    for (uint32_t k = 0; k < 4; ++k) {
      const uint32_t t = R16(base, st + 32 + k * 6), a = R16(base, st + 34 + k * 6), b = R16(base, st + 36 + k * 6);
      if (t || a || b) s += fmt::format(" [{}:{},{}]", t, a, b);
    }
    REXLOG_INFO("[svr2011] jude: person {} state{}", PersonOfUnit(base, R32(base, st + 56)), s);
  }
  __imp__sub_82859E20(ctx, base);
}

// An action starts.
REX_EXTERN(__imp__sub_8285A8C8);
REX_HOOK_RAW(sub_8285A8C8) {
  const uint32_t act = ctx.r3.u32;
  if (On() && Ptr(act)) {
    static std::atomic<int> dumped{0};
    std::string s;
    if (dumped++ < 12)
      for (uint32_t o = 0; o < 40; o += 4) s += fmt::format(" {:X}", R32(base, act + o));
    REXLOG_INFO("[svr2011] jude: person {} action {}{}", PersonOfUnit(base, R32(base, act)), R32(base, act + 12), s);
  }
  __imp__sub_8285A8C8(ctx, base);
}
