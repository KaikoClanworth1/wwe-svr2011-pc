// HCTP rooms: climbing by walking into a climb wall (T22 spots), and the test log of the wall switch and the T22 search.
#include "hctp/hctp.h"
#include "backstage_access.h"

namespace svr2011::hctp {

// -- Climbing ----------------------------------------------------------------
//
// In HCTP a wrestler who walks into a climbable wall (collision attribute
// 0xFB crates, 0xFD crate top, 0xF4 ladder, 0xDF cage) climbs it. The room's
// converter gives those walls 0xDF and puts a T22 walk-into-wall spot (the
// HCTP climb motion as its key) in front of each. 2011 reaches its T22
// search (sub_824B6A70) only from the ring-style walk handler; backstage
// fighters walk in motion 20500, which never gets there. So: after a
// fighter's collision (sub_821E5910), when he has pressed into a 0xDF wall
// for a few frames while walking, the T22 search is asked here (it checks
// the spot's range, snaps and turns him and plays the key).
namespace {

struct Climber {
  uint32_t fighter = 0;
  int pressing = 0;    // frames in a row against a 0xDF wall
  int cooldown = 0;    // frames before another try
  uint32_t frame = 0;  // (the match frame last counted)
  uint32_t hit = 0;    // (the last match frame he walked into a climb wall, + 1)
  float x[8] = {}, z[8] = {};  // (where he was the last 8 counted frames: the way he walks in)
};
Climber g_climbers[8];
const AtMatchStart g_fresh_climbers([] { Fresh(g_climbers); });

}  // namespace

void Climb(PPCContext& ctx, uint8_t* base, uint32_t f) {
  int slot = -1;
  for (int i = 0; i < 8; ++i)
    if (Rd32(base + kChars + i * 4) == f) slot = i;
  if (slot < 0) return;
  if (g_climb_from_walls) return;  // (climbattr rooms climb from the wall itself: wallclimb.cpp)
  Climber& c = g_climbers[slot];
  if (c.fighter != f) c = {f};
  // (on his feet - standing, walking or running, state.cpp; the touched attribute is there every other frame
  // while he pushes: the collision pushes him out, the next frame he walks back in)
  const bool walking = OnFeet(ReadState(base, f).pose);
  const uint8_t touched = base[f + 455];
  const uint32_t frame = Rd32(base + 0x82E3CD0C);  // (the match frames: kMatchFrames, below)
  if (walking && (touched == 0xDF || g_climb_attr[touched])) c.hit = frame + 1;
  // (counted once a frame: this runs for each of his collision parts, and only one of them meets the wall)
  if (frame == c.frame) return;
  c.frame = frame;
  c.x[frame % 8] = RdF(base + f + 288), c.z[frame % 8] = RdF(base + f + 296);
  if (c.cooldown > 0) --c.cooldown;
  if (c.hit && c.hit + 1 >= frame)  // (the wall this frame or the one before)
    ++c.pressing;
  else if (c.pressing > 0)
    --c.pressing;
  if (g_log && c.pressing && c.pressing % 4 == 0)
    REXLOG_INFO("hctp: fighter {} presses into a climb wall ({} frames)", slot, c.pressing);
  if (c.pressing < 12 || c.cooldown > 0 || g_no_grab) return;
  const float yaw_was = RdF(base + f + 276);
  const float wx = RdF(base + f + 288) - c.x[(frame + 1) % 8], wz = RdF(base + f + 296) - c.z[(frame + 1) % 8];
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_824B6A70(ctx, base);
  const uint32_t started = ctx.r3.u32;
  ctx = saved;
  // (the climb the spot started: watched by the act player - an end and a time limit like the room's own acts)
  if (started) Adopt(base, f, End::Feet, "a T22 climb spot");
  c.cooldown = 30;
  c.pressing = 0;
  // (a spot's yaw comes from its wall's normal, and HCTP's collision winds some faces - the ladder, the crate
  // stack - the other way: the climb then played with his back to the wall. He walks into the wall, so the
  // climb faces against his walk - a fighter in a climb at yaw y faces (-sin y, -cos y))
  if (started && wx * wx + wz * wz > 1.0f) {
    const float y = RdF(base + f + 276);
    if (same::sin(y) * wx + same::cos(y) * wz > 0.0f) WrF(base + f + 276, y > 0.0f ? y - 3.14159265f : y + 3.14159265f);
  }
  REXLOG_INFO("hctp: fighter {} pressed into a climb wall at ({:.1f} {:.1f} {:.1f}): {} (yaw {:.2f} -> {:.2f})", slot,
              RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296),
              started ? fmt::format("climbs (motion {})", Rd32(base + f + 212)) : std::string("no spot in range"),
              yaw_was, RdF(base + f + 276));
}

}  // namespace svr2011::hctp

using svr2011::hctp::g_log, svr2011::hctp::Allow, svr2011::hctp::Climb, svr2011::hctp::HctpRoomActive, svr2011::hctp::Rd32;

// A fighter's stage collision, once a frame (sub_821E5910(collision
// component); the fighter at component +32).
// The weapon he let go of for an act of ours (act.cpp Drops) doesn't push him while that act lasts. The game's pass over the loose objects (the list
// of the stage's +22512) leaves out the one whose partner id, +40, is his own, +8: so it did while he held it, and the push began as he let go -
// 5 units beside a falling table [C sym-rooms NB64, runs m32_glasstable]. SYM pushes him softly there, a tenth of the overlap: 0 to 2.9 on that fall
// by its code. None at all is OURS, and nearer to it than 5. Every other object stays as it is.
namespace svr2011::hctp {
struct NotPushedBy {
  uint8_t* base;
  uint32_t at[4] = {}, was[4][2] = {}, n = 0;
  NotPushedBy(uint8_t* b, uint32_t f) : base(b) {
    const uint32_t w = DroppedFor(base, f), stage = w ? Rd32(base + 0x82E35530) : 0, list = stage ? Rd32(base + stage + 22512) : 0;
    const uint32_t head = list ? Rd32(base + list + 32) : 0;
    uint32_t node = head ? Rd32(base + head + 20) : 0;
    for (int k = 0; node && k < 512 && n < 4; ++k, node = Rd32(base + node + 20)) {
      const uint32_t o = Rd32(base + node + 24);
      if (!o || Rd32(base + o + 32) != w) continue;
      at[n] = o, was[n][0] = Rd32(base + o + 40), was[n][1] = Rd32(base + o + 44), ++n;
      Wr32(base + o + 40, Rd32(base + f + 8)), Wr32(base + o + 44, Rd32(base + f + 12));
    }
  }
  ~NotPushedBy() {
    while (n) --n, Wr32(base + at[n] + 40, was[n][0]), Wr32(base + at[n] + 44, was[n][1]);
  }
  NotPushedBy(const NotPushedBy&) = delete;
};
}  // namespace svr2011::hctp

REX_EXTERN(__imp__sub_821E5910);
REX_HOOK_RAW(sub_821E5910) {
  const uint32_t comp = ctx.r3.u32;
  const uint32_t f = comp ? Rd32(base + comp + 32) : 0;
  const svr2011::AccessPlace place(base, ctx.r4.u32);  // (a room beside a ring arena: backstage_access.h)
  if (f && svr2011::hctp::UpdateLogOn() && svr2011::hctp::RoomMan(base, f)) svr2011::hctp::UpdateLogSphere(base, f, ctx.r4.u32);
  if (f && svr2011::hctp::RoomMan(base, f) && svr2011::hctp::WeaponStage(ctx, base, comp, f, ctx.r4.u32, ctx.r5.u32)) return;
  {
    const svr2011::hctp::NotPushedBy dropped(base, f && svr2011::hctp::RoomMan(base, f) ? f : 0);
    __imp__sub_821E5910(ctx, base);
  }
  if (f && svr2011::hctp::RoomMan(base, f)) Climb(ctx, base, f);
}

// Bodies against bodies, a pair of components at a time (sub_821E8C80(one, other), from sub_821E70C0 before the pass above): a loose weapon is a body
// too, and it was this that pushed him - only a table (models 5 and 9) writes the FD that stood in his +455 in just those updates [C asm; sym-rooms
// NB64, runs m32_glasstable, m39b_glasstable: 5 to 6 units]. The weapon he let go of and he pass each other by while his act lasts. OURS, as above.
REX_EXTERN(__imp__sub_821E8C80);
REX_HOOK_RAW(sub_821E8C80) {
  const uint32_t a = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 32) : 0, b = ctx.r4.u32 ? Rd32(base + ctx.r4.u32 + 32) : 0;
  const auto left = [&](uint32_t man, uint32_t w) { return svr2011::hctp::DroppedFor(base, man) == w && svr2011::hctp::RoomMan(base, man); };
  if (a && b && (left(a, b) || left(b, a))) return;
  __imp__sub_821E8C80(ctx, base);
}

REX_EXTERN(__imp__sub_82306B10);
REX_HOOK_RAW(sub_82306B10) {
  const uint32_t f = ctx.r3.u32;
  if (g_log) {
    static int b = 0;
    static std::chrono::steady_clock::time_point t;
    if (Allow(b, t))
      REXLOG_INFO("hctp: wall switch: fighter {:08X} attr {:02X} motion {} running {}", f, base[f + 455],
                  Rd32(base + f + 212), base[f + 1286]);
  }
  // (a climbattr room: HCTP's climb bytes are the core's - 2011's own cases for them would start its acts or stop
  // the run first; wallclimb.cpp)
  if (svr2011::hctp::g_climb_from_walls && svr2011::hctp::RoomMan(base, f) && svr2011::hctp::WallClimbByte(base[f + 455])) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82306B10(ctx, base);
}

REX_EXTERN(__imp__sub_824B6A70);
REX_HOOK_RAW(sub_824B6A70) {
  const uint32_t f = ctx.r3.u32;
  __imp__sub_824B6A70(ctx, base);
  if (g_log) {
    static int b = 0;
    static std::chrono::steady_clock::time_point t;
    if (Allow(b, t))
      REXLOG_INFO("hctp: T22 search: fighter {:08X} -> {}", f, ctx.r3.u32);
  }
}

REX_EXTERN(__imp__sub_82394520);
REX_HOOK_RAW(sub_82394520) {
  const uint32_t key = ctx.r4.u32, x = ctx.r5.u32, y = ctx.r6.u32;
  if (svr2011::hctp::PairRefused(key)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82394520(ctx, base);
  if (g_log && key >= 12500 && key < 13600) {
    static int b = 0;
    static std::chrono::steady_clock::time_point t;
    if (Allow(b, t)) REXLOG_INFO("hctp: motion key {} ({}, {}) -> {:08X}", key, x, y, ctx.r3.u32);
  }
}
