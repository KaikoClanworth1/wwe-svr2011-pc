// The two winter rooms: snowballs that hit, and foot prints (M "Snow"; H 1.7, 1.9). The heaps they are taken from are records of
// type 60 (gimmicks.cpp), the falling flakes are effect lines.
// Whom a ball meets and where a foot falls are read from where things are; what the hit does is the core's (ThrownWeaponHits).
// (Written, not built.)
#include "sym/sym.h"

namespace svr2011::sym {

namespace {

constexpr int kHeap = 291, kPuff = 444, kPuffRun = 20, kPrints = 10;
constexpr uint32_t kWeapons = 0x82DE0220;
constexpr float kFlies = 0.8f;    // [G] a ball that goes further than this in an update was thrown
constexpr float kStride = 8.5f;   // [G] a foot print every so far, left and right by turns

struct Ball { uint32_t w = 0, by = 0; float x = 0, y = 0, z = 0; bool flew = false; };
Ball g_balls[72];
struct Walk { uint32_t f = 0; float x = 0, z = 0; bool left = false; };
Walk g_walks[8];
int g_print = 0;  // (the next of the room's ten to be laid; SYM has ten for each man)

int BallModel() {
  for (const WeaponSpot& w : Cur().weapons)
    if (w.hid == kHeap) return w.model;
  return -1;
}

void Gone(uint8_t* base, uint32_t w) { PutWeapon(base, w, RdF(base + w + 288), RdF(base + w + 292) + kGone, RdF(base + w + 296)); }

void Balls(PPCContext& ctx, uint8_t* base) {
  const int model = BallModel();
  if (model < 0) return;
  for (uint32_t k = 0; k < 72; ++k) {
    Ball& b = g_balls[k];
    const uint32_t w = Rd32(base + kWeapons + 4 * k);
    if (!w || int(Rd32(base + w + 80)) != model) {
      b = {};
      continue;
    }
    if (b.w != w) b = {w};
    const float x = RdF(base + w + 288), y = RdF(base + w + 292), z = RdF(base + w + 296);
    const float speed = same::hypot(x - b.x, y - b.y, z - b.z);
    const uint32_t holder = Rd32(base + w + 96);
    const Ball was = b;
    b.x = x, b.y = y, b.z = z;
    if (holder) {
      b.by = holder, b.flew = false;
      continue;
    }
    if (y > 500.0f || !was.by || speed > 60.0f) continue;  // (gone, only lying there since it was made, or just put somewhere)
    if (speed < kFlies) {
      if (b.flew) Gone(base, w), b.by = 0, Say("a snowball lands and is gone");
      continue;
    }
    b.flew = true;
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i);
      if (!f || f == was.by || State(i).paired) continue;
      const float fx = RdF(base + f + 288), fy = RdF(base + f + 292), fz = RdF(base + f + 296);
      // (one who drives is hit as any other: SYM's test asks for no act)
      if (VehicleReach(base, f, fx, fz) <= 0.0f && (OurAct(base, f) || (!OnFeet(State(i).pose) && State(i).pose != Pose::WeaponStrike))) continue;
      // (the way it went this update, against the man)
      const float dx = x - was.x, dz = z - was.z, l2 = std::max(0.001f, dx * dx + dz * dz);
      const float s = std::clamp(((fx - was.x) * dx + (fz - was.z) * dz) / l2, 0.0f, 1.0f);
      if (same::hypot(was.x + dx * s - fx, was.z + dz * s - fz) > 4.5f || y > fy || y < fy - 20.0f) continue;
      // (as every thrown weapon, 0x17821c: he takes what his own last attack takes, on the part the ball's place in the room's list names, and
      // reacts by the way he faces in the room - the core's; before the ball is put away)
      ThrownWeaponHits(ctx, base, f, w);
      const float head[3] = {fx, fy - 17.0f, fz};
      FxRow(ctx, base, kPuff, fx, fz, head, kPuffRun), FxRow(ctx, base, kPuff + 1, fx, fz, head, kPuffRun);
      Gone(base, w), b.by = 0, b.flew = false;
      Say(fmt::format("a snowball hits fighter {} and bursts", i));
      break;
    }
  }
}

void Prints(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    Walk& w = g_walks[i];
    const uint32_t f = Man(base, i);
    if (!f) {
      w = {};
      continue;
    }
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296), d = same::hypot(x - w.x, z - w.z);
    if (w.f != f || d > 3 * kStride) w = {f, x, z, w.left};
    if (d < kStride || !OnFeet(State(i).pose) || OurAct(base, f)) continue;
    const float yaw = RdF(base + f + 276), side = w.left ? 1.6f : -1.6f;
    // (print_0 .. print_9 wait under the floor; the oldest is taken again)
    if (const int p = PropIndex(fmt::format("print_{}", g_print)); p >= 0)
      for (int rec : Cur().props[size_t(p)].recs) MoveRec(ctx, base, rec, x + same::cos(yaw) * side, y, z - same::sin(yaw) * side, 0, yaw, 0);
    g_print = (g_print + 1) % kPrints;
    w = {f, x, z, !w.left};
  }
}

}  // namespace

bool SnowHits(uint8_t* base, uint32_t weapon) {
  if (HctpRoom() != 134 && HctpRoom() != 136) return false;
  const int model = BallModel();
  return model >= 0 && int(Rd32(base + weapon + 80)) == model;
}

void UpdateSnow(PPCContext& ctx, uint8_t* base) {
  if (HctpRoom() != 134 && HctpRoom() != 136) return;  // (Cur().number is only known in a world)
  Balls(ctx, base);
  Prints(ctx, base);
}

void ForgetSnow() {
  std::fill(std::begin(g_balls), std::end(g_balls), Ball{});
  std::fill(std::begin(g_walks), std::end(g_walks), Walk{});
  g_print = 0;
}

void SumSnow(const uint8_t* base, Sum& weapons) {
  for (const Ball& b : g_balls)
    if (b.w) weapons.All(Who(base, b.by), b.flew, b.x, b.y, b.z);
}

}  // namespace svr2011::sym
