// The glare of the game's own scenes, off while a scene of ours plays around an exhibition match (Main, 29 Dec).
//
// A scene's camera event 58 (200, n) loads row n of misc.pac's scene settings (sub_8228A540: BATS/INIT child 0x67, list 0)
// into the picture's settings object (*0x82EDE250): +84 the glare on, +88 / +92 two more flags, +96 bloom, +100 star,
// +104 the bright pass's threshold. The original's scenes ask for row 1: on, 0.40, 1.60, 0.90 - what is above 0.9 in a
// colour channel glows, so the lit skin of a man who is down burns out red and a white shirt white. That is the
// original's own look (the shader and its numbers are the game's), and its stories, Universe, Road to WrestleMania and
// the winner's scenes keep it. A match has the glare off in 98 of the 100 arenas (sub_82583988: child 0x66, list 0), so a
// scene of ours takes a row that is off too, and the match after it loads its arena's own row as ever.
// SVR2011_TEST_SCENE_GLARE=1 leaves the scene's own row (for comparing).
//
// scene_glare = false (Mali mode sets it): every scene takes the row that is off. With the glare on the game draws its
// bright pass and blurs into small targets, about 16 more render passes a frame (20 against 4), and a render pass
// has a fixed cost on a tile-based GPU: on a Galaxy A51 (Mali-G72) the winner's scene and the menu after a match
// ran at 40-47 pictures a second with the match before them at 57, the phone cool (30 Dec, build 202991).
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/runtime.h>
#include <rex/memory.h>

#include "generated/default/svr2011_init.h"

REXCVAR_DEFINE_BOOL(scene_glare, true, "GPU",
                    "The glare of the game's own scenes (winner's scenes, stories): false leaves it out - about 16 fewer "
                    "render passes a frame in them (weak phones; Mali mode sets it)");

REX_EXTERN(sub_825740C8);  // (-> the match screen object: +64 the arena)
namespace svr2011 {
bool ExhibSceneOn();  // (exhib_scenes.cpp: a scene of ours is under way, from its take until its end)
}

namespace {
constexpr uint32_t kPicture = 0x82EDE250;  // -> the picture's settings object
constexpr uint32_t kRowOff = 14;           // the first of the empty rows: every flag 0, every value 0

std::atomic<bool> g_off_line{false};    // scene_glare false: one line for the first scene's row left out
std::atomic<bool> g_match_line{false};  // a scene of ours had its row changed: one line for the row the match loads

uint32_t Rd32(const uint8_t* base, uint32_t a) {
  const uint8_t* p = base + a;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
float RdF(const uint8_t* base, uint32_t a) {
  const uint32_t v = Rd32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void Line(const uint8_t* base, const char* what, uint32_t number, const char* note) {
  const uint32_t o = Rd32(base, kPicture);
  if (o < 0x40000000u || o >= 0xC0000000u) return;
  REXLOG_INFO("[svr2011] scene glare: {} {}{}: glare {}, bloom {:.2f}, star {:.2f}, threshold {:.2f}", what, number, note,
              Rd32(base, o + 84) ? "ON" : "off", RdF(base, o + 96), RdF(base, o + 100), RdF(base, o + 104));
}
bool KeepOwn() {
  static const bool keep = [] {
    const char* v = std::getenv("SVR2011_TEST_SCENE_GLARE");
    return v && *v == '1';
  }();
  return keep;
}
}  // namespace

// A scene's own row (r3 its number).
REX_EXTERN(__imp__sub_8228A540);
REX_HOOK_RAW(sub_8228A540) {
  if (!svr2011::ExhibSceneOn()) {
    const uint32_t own = ctx.r3.u32;
    const bool off = !REXCVAR_GET(scene_glare) && !KeepOwn();
    if (off) ctx.r3.u64 = kRowOff;
    __imp__sub_8228A540(ctx, base);
    if (off && !g_off_line.exchange(true)) Line(base, "scene_glare false, a scene's row", own, " left out");
    return;
  }
  const uint32_t row = ctx.r3.u32;
  if (!KeepOwn()) ctx.r3.u64 = kRowOff;
  __imp__sub_8228A540(ctx, base);
  // (a line for the first page only: every page asks again)
  if (!g_match_line.exchange(true)) Line(base, "our scene, row", row, KeepOwn() ? " as it is" : " left out");
}

// The arena's own rows: at a match's load, and at a scene's.
REX_EXTERN(__imp__sub_82583988);
REX_HOOK_RAW(sub_82583988) {
  __imp__sub_82583988(ctx, base);
  if (svr2011::ExhibSceneOn() || !g_match_line.exchange(false)) return;
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u64 - 1024;
  sub_825740C8(c, base);
  Line(base, "the match after it, arena", Rd32(base, c.r3.u32 + 64), "'s own row");
}
