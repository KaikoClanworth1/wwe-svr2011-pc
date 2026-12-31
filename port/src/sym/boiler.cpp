// Walls and heights: Boiler Room's ladder (H 3.3), the drops SYM knows by place (H 4), and a whipped man against a plain wall (H 3.2).
// (Written, not built. The COM's way between the two floors: ways.cpp.)
#include "sym/sym.h"

namespace svr2011::sym {

namespace {

constexpr uint32_t kUp = 12503, kDown = 13903, kHardLand = 13911;
constexpr float kAtLadder = 5.0f, kPlainSpeed = 0.35f;
constexpr uint8_t kPlainWall = 0xED;

const Spot* Named(const char* name) {
  const auto it = Here().spots.find(name);
  return it == Here().spots.end() ? nullptr : &it->second;
}

bool AnyoneOn(uint8_t* base, uint32_t but) {
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i); f && f != but && (Playing(base, f, kUp) || Playing(base, f, kDown))) return true;
  return false;
}

uint32_t g_climbing = 0;                     // (he was put at the ladder's foot already)
struct Falling { uint32_t f = 0; float dx = 0, dz = 0, solid = 0; bool pass = false; };
Falling g_falling[8];

}  // namespace

bool FallOff(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z, float dx, float dz, const char* why) {
  if (!TestJumpAct(ctx, base, f, 660)) return false;
  PlaceFighter(base, f, x, y, z, RdF(base + f + 276));
  SnapRoot(base, f);
  Wr32(base + f + 496, 1), base[f + 457] = 0;  // (as at the drops below)
  g_falling[i] = {f, dx * kPlainSpeed, dz * kPlainSpeed, y + 12.0f, true};
  Say(fmt::format("fighter {} {} at ({:.1f} {:.1f} {:.1f}): act 660", i, why, x, y, z));
  return true;
}

bool WallsFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  // landed from more than 25 up (the core started it): SYM's 676 has no damage row, so his last attack's (H 4.2), key at frame 2
  if (st.act == kHardLand && RdF(base + f + 24) < float(Ticks(4))) HurtsAs(base, f, LastBlow(base, f));
  // up: the core's wall code F4 starts the climb where he stands; SYM's place is the ladder's own
  if (Playing(base, f, kUp)) {
    if (const Spot* s = Named("ladder_up"); s && g_climbing != f && RdF(base + f + 24) < 6.0f) {
      PlaceFighter(base, f, s->x, s->y, s->z, s->yaw);
      g_climbing = f;
      Say(fmt::format("fighter {} climbs the ladder", i));
    }
    return false;
  }
  if (g_climbing == f) g_climbing = 0;

  Falling& d = g_falling[i];
  // (the room's mesh left out for the first 12 down, as the core's own drops: he would land on the edge he left)
  if (d.f == f && d.pass && (st.pose != Pose::Fall || RdF(base + f + 292) > d.solid)) Wr32(base + f + 496, 0), d.pass = false;
  if (d.f == f && st.pose == Pose::Fall) {
    PlaceBody(base, f, st.px + d.dx, RdF(base + f + 292), st.pz + d.dz, RdF(base + f + 276));
    return false;  // (the fall and the landing are the core's)
  }
  d = {};
  if (OurAct(base, f) || Arriving(f) || st.pose == Pose::Fall || st.paired) return false;
  // down (BoilDown 0x22d210): at the ladder's head, the stick toward it, nothing pressed; one man on it at a time
  if (const Spot *s = Named("ladder_down"), *foot = Named("ladder_up");
      s && foot && OnFeet(st.pose) && std::fabs(st.px - s->x) < kAtLadder && std::fabs(st.pz - s->z) < kAtLadder && std::fabs(st.py - s->y) < 4.0f &&
      StickToward(base, f, st.px + foot->x - s->x, st.pz + foot->z - s->z, 0.9f) && !AnyoneOn(base, f)) {
    if (!StartAct(ctx, base, f, {.key = kDown, .end = End::Feet, .coll = Coll::Pass}, "climbs down the ladder")) return false;
    PlaceFighter(base, f, s->x, s->y, s->z, s->yaw);
    Say(fmt::format("fighter {} climbs down the ladder", i));
    return true;
  }
  // (in a dive nobody is dropped, HicDrop__FP5CChar 0x225180 asks DiveDageki 0x16ad80: acts 3500 to 3699. The user's m25 game, 09:15:11: a dive off the
  // rail turned into 660 as he went over the pit)
  if (st.act >= 3500 && st.act < 3700) return false;
  for (const FallBox& b : Here().falls) {
    if (st.px < b.x0 || st.px > b.x1 || st.pz < b.z0 || st.pz > b.z1 || st.py < b.y0 || st.py > b.y1) continue;
    if (!TestJumpAct(ctx, base, f, 660)) break;
    const float dx = b.cx - st.px, dz = b.cz - st.pz, l = std::max(1.0f, same::hypot(dx, dz));
    PlaceFighter(base, f, st.px, RdF(base + f + 292), st.pz, RdF(base + f + 276));  // (660 starts with his root at his hips)
    Wr32(base + f + 496, 1), base[f + 457] = 0;  // (and not 'standing on something' any more: he would land at once)
    d = {f, dx / l * kPlainSpeed, dz / l * kPlainSpeed, RdF(base + f + 292) + 12.0f, true};  // [G] the speed, so that he clears the edge
    Say(fmt::format("fighter {} over the edge at ({:.1f} {:.1f} {:.1f}): act 660", i, st.px, st.py, st.pz));
    return true;
  }
  if (Whipped(st.pose) && base[f + 455] == kPlainWall) {
    const float nx = RdF(base + f + 400), nz = RdF(base + f + 408);
    if (same::hypot(nx, nz) < 0.5f) return false;
    base[f + 1287] = 0;  // (no longer whipped)
    if (!Play(ctx, base, f, 664, "whipped into a wall", YawToward(-nx, -nz))) return false;
    Say(fmt::format("fighter {} whipped into a plain wall: act 664", i));
    return true;
  }
  return false;
}

void ForgetWalls() { g_climbing = 0, std::fill(std::begin(g_falling), std::end(g_falling), Falling{}); }

void SumWalls(const uint8_t* base, Sum& men) {
  men.Add(Who(base, g_climbing));
  for (const Falling& d : g_falling) men.All(Who(base, d.f), d.dx, d.dz, d.solid, d.pass);
}

}  // namespace svr2011::sym
