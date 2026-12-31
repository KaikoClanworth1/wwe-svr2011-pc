// HCTP rooms: strikes and hit reactions that carry a man through a wall (run 2: room 30 strike 3505 over the
// railing 206 and 30 down to the ground, u 88-179; room 34 strike 3130 through room wall tri 8; room 36 strike 3941
// through the tower 707_5). The room's walls hold from their front side only, and a strike moves him by its own root
// motion; once his centre is past a wall's surface nothing pushes him back.
//
// Each update, for a man in a single act of the game's (a strike, a running or weapon strike, a hit reaction): the
// way from where the last update left him to where he is now is walked in small steps with a waist sphere pushed by
// the room's triangles (StageSphere: room walls and the solid props baked into the room's collision). The first
// step pushed back against his way (horizontally) is a wall in front of him; its surface is where that sphere ends
// minus its radius. Only if his centre is now past that surface is he moved - along the wall's normal, back to the
// distance he had at the last update (at most kBody): his sideways movement is kept. Not crossing anything: never
// moved.
//
// Left alone: pairs, our own acts and climbs (the act player and the climb code place them), whipped runs (a whip into
// a gimmick is the gimmick's business), placement jumps (more than kJumpMove: act.cpp's free-place test), door scenes
// (the caller skips them).
//
// Guesses [G], each here: kRadius / kStep / kWaist (the sweep sphere), kAgainst (how square a push must face his way),
// kBody (how far in front he is put back at most); the crossing must be within 2 kRadius of where the sphere touched.
// SVR2011_TEST_HCTP_NOSWEEP=1 turns it off.
//
// CrossBack (act ends that jump): an act's end re-bases him onto where its root left his body - r3_hctp32_ai u 3436,
// the treadmill step-off 12659 ended 6 past room 32's front wall (z -363); r3_hctp30_ai2 t 69.5, the pair 5006 ended
// 3.5 past room 30's (z -412). Out there nothing holds him and the free-place sphere finds no wall (its back side
// doesn't push), so he walked back in through it. The same walk from where the act started (or the last update left
// him) to the end: the first surface he went through from its front puts him back in front of it where he crossed.
// Also off with SVR2011_TEST_HCTP_NOSWEEP.
#include "hctp/hctp.h"

namespace svr2011::hctp {

void MoveWhole(uint8_t* base, uint32_t f, float dx, float dz) {
  // (the walk keeps his place itself: without this his next step undid it, and he walked right through the forklift, 10 ways of 10 [C tm16_fork16_2])
  MoveWalk(base, f, dx, 0.0f, dz);
  const float x = RdF(base + f + 288) + dx, y = RdF(base + f + 292), z = RdF(base + f + 296) + dz;
  WrF(base + f + 288, x), WrF(base + f + 296, z);
  const uint32_t b = Rd32(base + f + 304);
  if (b)
    for (uint32_t at : {0u, 704u, 768u})
      WrF(base + b + at, RdF(base + b + at) + dx), WrF(base + b + at + 8, RdF(base + b + at + 8) + dz);
  // (the root goes where his body is, not on his place: a blow's motion carries the body up to 12 ahead, and the act that follows puts him on the root. On his
  // place, a swing held off in its very last update ended with a jump back of 12 [C tm15_ridn196 u 2304, tm14_ridf196 u 4308].
  // Its height is his hips' as well, as in PlaceBody: a floor's height there can let the next act start with his hips on the floor)
  PlaceRoot(base, f, b ? RdF(base + b) : x, b ? RdF(base + b + 4) : y, b ? RdF(base + b + 8) : z);
}

// HCTP CReflect::SetLocTrn (0x1e02f0): what a solid thing pushes a man by, his partner in a paired act is moved by as well, x and z,
// at once - either man's push, so a hold or a throw goes out as one, and the second is looked at where the first one's put him.
void PushWhole(uint8_t* base, uint32_t f, float dx, float dz) {
  MoveWhole(base, f, dx, dz);
  const uint32_t o = Rd32(base + f + 96);
  if (Slot(base, o) >= 0 && o != f && Rd32(base + o + 96) == f) MoveWhole(base, o, dx, dz);
}

namespace {

constexpr float kRadius = 2.0f;    // [G] the game's body spheres are 2-3.5 [C r2]
constexpr float kStep = 0.5f;      // step along his way (a quarter of the radius: a wall can't fall between steps)
constexpr float kWaist = 8.0f;     // as the free-place sphere (act.cpp): above the floor, below a railing's top [G]
constexpr float kAgainst = -0.3f;  // the push's direction against his way's: below this it faces him
constexpr float kBody = 2.0f;      // back in front of the surface at most this far
constexpr float kMinMove = 0.05f, kJumpMove = 3.0f;
constexpr float kFarCross = 40.0f;  // CrossBack: a longer jump is a placement of ours or the game's, not a walk [G]
constexpr float kStartClear = 1.5f; // CrossBack: his start this far in front of the surface at least - nearer, he
                                    // stood inside or against that prop and its push isn't a wall he went through
const bool kSweep = std::getenv("SVR2011_TEST_HCTP_NOSWEEP") == nullptr;

bool SweptPose(Pose p) {
  return p == Pose::Strike || p == Pose::RunStrike || p == Pose::WeaponStrike || p == Pose::Hit;
}

// The same for his body. A strike's motion can carry the body far from the root - a weapon swing, 15110, lunges it 35
// ahead, and the act's end puts him where the body is -, at up to 2.4 an update, which the game's own spheres miss
// [C build 26 cage26 u 17070-17074: the body from x 163.4 to 154.0 through the cage's wall at 160, the root at 168]. So
// the body's way is tested like the root's, and he is moved back whole: root and body by the same step, as the game's
// own push-out moves him.
struct BodyWas {
  uint32_t f = 0;
  float x = 0, y = 0, z = 0;
};
BodyWas g_body_was[8];
const AtMatchStart g_fresh_sweep([] { Fresh(g_body_was); });
constexpr float kBodyMove = 8.0f;  // (further in an update: put somewhere)

void SweepBodies(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    const FState& s = State(i);
    BodyWas& w = g_body_was[i];
    const uint32_t b = s.f ? Rd32(base + s.f + 304) : 0;
    if (!b) {
      w = {};
      continue;
    }
    const float x = RdF(base + b), y = RdF(base + b + 4), z = RdF(base + b + 8);
    const BodyWas from = w;
    w = {s.f, x, y, z};
    // (the weapon acts 15000-15999 that aren't swings too: 15250's body goes 14 ahead)
    if (from.f != s.f || s.paired || OurAct(base, s.f) || Arriving(s.f) ||
        !(SweptPose(s.pose) || (s.act >= 15000 && s.act < 16000)))
      continue;
    const float mx = x - from.x, mz = z - from.z, d = std::sqrt(mx * mx + mz * mz);
    if (!std::isfinite(d) || d < kMinMove || d > kBodyMove) continue;
    const float ux = mx / d, uz = mz / d;
    const int steps = int(std::ceil(d / kStep));
    for (int k = 0; k <= steps; ++k) {
      const float t = float(k) / float(steps);
      float c[3] = {from.x + mx * t, from.y + (y - from.y) * t, from.z + mz * t};
      const float c0x = c[0], c0y = c[1], c0z = c[2];
      if (StageSphere(ctx, base, c, kRadius, 1) <= 0) continue;
      const float px = c[0] - c0x, pz = c[2] - c0z, py = c[1] - c0y, ph = std::sqrt(px * px + pz * pz);
      if (!(ph > 0.01f) || ph * ph < 0.25f * (ph * ph + py * py)) continue;  // (a floor or a step)
      const float nx = px / ph, nz = pz / ph;
      if (nx * ux + nz * uz > kAgainst) continue;
      const float surf = c[0] * nx + c[2] * nz - kRadius;
      const float d0 = from.x * nx + from.z * nz - surf, d1 = x * nx + z * nz - surf;
      if (d1 >= 0.0f) break;       // (still in front: the game's own collision has him)
      if (d0 < 0.0f) continue;     // (he was behind it already: not this update's crossing)
      const float cut = d0 / (d0 - d1), tx = c[0] - nx * kRadius, tz = c[2] - nz * kRadius;
      if (std::fabs((from.x + mx * cut - tx) * -nz + (from.z + mz * cut - tz) * nx) > 2.0f * kRadius) break;
      const float back = std::min(d0, kBody) - d1;
      MoveWhole(base, s.f, nx * back, nz * back);
      w.x += nx * back, w.z += nz * back;
      const std::string text = fmt::format(
          "sweep: fighter {} act {} ({}): his body crossed a wall at ({:.1f} {:.1f} {:.1f}) normal ({:.2f} {:.2f}) - from "
          "({:.1f} {:.1f}) to ({:.1f} {:.1f}), all of him back {:.1f}",
          i, s.act, PoseName(s.pose), c0x, c0y, c0z, nx, nz, from.x, from.z, x, z, back);
      REXLOG_INFO("hctp: {}", text);
      UpdateLogNote(text);
      break;
    }
  }
}

}  // namespace

void Sweeps(PPCContext& ctx, uint8_t* base) {
  if (!kSweep) return;
  SweepBodies(ctx, base);
  for (int i = 0; i < 8; ++i) {
    const FState& s = State(i);
    if (!s.f || !s.has_prev || s.paired || !SweptPose(s.pose) || OurAct(base, s.f)) continue;
    const uint32_t f = s.f;
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    const float mx = x - s.prev_px, mz = z - s.prev_pz, d = std::sqrt(mx * mx + mz * mz);
    if (!std::isfinite(d) || d < kMinMove || d > kJumpMove) continue;
    const float ux = mx / d, uz = mz / d;
    // (walk his way: the first sphere pushed back against it is the wall in front)
    const int steps = int(std::ceil(d / kStep));
    for (int k = 0; k <= steps; ++k) {
      const float t = float(k) / float(steps);
      float c[3] = {s.prev_px + mx * t, s.prev_py + (y - s.prev_py) * t - kWaist, s.prev_pz + mz * t};
      const float c0x = c[0], c0z = c[2], c0y = c[1];
      if (StageSphere(ctx, base, c, kRadius, 1) <= 0) continue;
      const float px = c[0] - c0x, pz = c[2] - c0z, py = c[1] - c0y;
      const float ph = std::sqrt(px * px + pz * pz);
      // (a floor, a ramp or a step pushes up: not a wall)
      if (!(ph > 0.01f) || ph * ph < 0.25f * (ph * ph + py * py)) continue;
      const float nx = px / ph, nz = pz / ph;
      if (nx * ux + nz * uz > kAgainst) continue;  // (beside his way, or behind: not in front of him)
      // the wall's surface along n: the pushed sphere touches it
      const float surf = c[0] * nx + c[2] * nz - kRadius;
      const float d0 = s.prev_px * nx + s.prev_pz * nz - surf, d1 = x * nx + z * nz - surf;
      if (d1 >= 0.0f) break;  // (his centre is still in front: the game's own collision has him)
      // (where his way crosses that surface must be by the place the sphere touched it - not past a corner's edge,
      // which only looks like a wall from one sphere)
      const float tx = c[0] - nx * kRadius, tz = c[2] - nz * kRadius;
      const float cut = d0 > d1 ? std::clamp(d0 / (d0 - d1), 0.0f, 1.0f) : 0.0f;
      const float lat = (s.prev_px + mx * cut - tx) * -nz + (s.prev_pz + mz * cut - tz) * nx;
      if (std::fabs(lat) > 2.0f * kRadius) break;
      const float back = std::clamp(d0, 0.0f, kBody) - d1;
      if (!(back > 0.0f) || back > d + kBody) break;  // (no sense: leave him)
      const float ox = x + nx * back, oz = z + nz * back;
      const std::string text = fmt::format(
          "sweep: fighter {} act {} ({}) crossed a wall at ({:.1f} {:.1f} {:.1f}) normal ({:.2f} {:.2f}) - from "
          "({:.1f} {:.1f}) to ({:.1f} {:.1f}), back {:.1f} to ({:.1f} {:.1f})",
          i, s.act, PoseName(s.pose), c0x, c0y, c0z, nx, nz, s.prev_px, s.prev_pz, x, z, back, ox, oz);
      // (one line an act: he can push into it at every update)
      static uint32_t told_act[8] = {}, told_f[8] = {};
      static int quiet[8] = {};
      if (told_f[i] != f || told_act[i] != s.act || ++quiet[i] >= 120) {
        told_f[i] = f, told_act[i] = s.act, quiet[i] = 0;
        REXLOG_INFO("hctp: {}", text);
      }
      UpdateLogNote(text);
      // (his body keeps its own distance from his place: a blow at a man on the ground, 3940, has it 21 ahead, and put on his
      // place it was back out there an update later - the view's aim went to and fro by 11 [C t41_play41 u 1973-1977])
      constexpr uint32_t kCopies[3] = {0u, 704u, 768u};
      const uint32_t b = Rd32(base + f + 304);
      float off[3][3] = {};
      if (b)
        for (int n = 0; n < 3; ++n)
          for (int v = 0; v < 3; ++v) off[n][v] = RdF(base + b + kCopies[n] + 4 * v) - RdF(base + f + 288 + 4 * v);
      PlaceBody(base, f, ox, y, oz, RdF(base + f + 276));
      if (b)
        for (int n = 0; n < 3; ++n) {
          WrF(base + b + kCopies[n], ox + off[n][0]);
          WrF(base + b + kCopies[n] + 4, y + off[n][1]);
          WrF(base + b + kCopies[n] + 8, oz + off[n][2]);
        }
      // (and the root with it, as in MoveWhole: the next act starts there)
      if (b) PlaceRoot(base, f, RdF(base + b), RdF(base + b + 4), RdF(base + b + 8));
      if (g_body_was[i].f == f) g_body_was[i].x += nx * back, g_body_was[i].z += nz * back;
      break;
    }
  }
}

bool CrossBack(PPCContext& ctx, uint8_t* base, int slot, uint32_t f, float fx, float fy, float fz, const char* why) {
  if (!kSweep || !f) return false;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const float mx = x - fx, mz = z - fz, d = std::sqrt(mx * mx + mz * mz);
  if (!std::isfinite(d) || d < kMinMove || d > kFarCross) return false;
  const float ux = mx / d, uz = mz / d;
  const int steps = int(std::ceil(d / kStep));
  for (int k = 0; k <= steps; ++k) {
    const float t = float(k) / float(steps);
    float c[3] = {fx + mx * t, fy + (y - fy) * t - kWaist, fz + mz * t};
    const float c0x = c[0], c0y = c[1], c0z = c[2];
    if (StageSphere(ctx, base, c, kRadius, 1) <= 0) continue;
    const float px = c[0] - c0x, pz = c[2] - c0z, py = c[1] - c0y;
    const float ph = std::sqrt(px * px + pz * pz);
    if (!(ph > 0.01f) || ph * ph < 0.25f * (ph * ph + py * py)) continue;  // (a floor or a step)
    const float nx = px / ph, nz = pz / ph;
    if (nx * ux + nz * uz > kAgainst) continue;
    const float surf = c[0] * nx + c[2] * nz - kRadius;
    const float d0 = fx * nx + fz * nz - surf, d1 = x * nx + z * nz - surf;
    // (from its front - and clear of it - to its back: a crossing; anything else isn't this one)
    if (d0 < kStartClear || d1 >= 0.0f) continue;
    const float cut = d0 / (d0 - d1), cx = fx + mx * cut, cz = fz + mz * cut;
    const float tx = c[0] - nx * kRadius, tz = c[2] - nz * kRadius;
    if (std::fabs((cx - tx) * -nz + (cz - tz) * nx) > 2.0f * kRadius) continue;  // (past a corner's edge)
    const float back = std::min(d0, kBody), ox = cx + nx * back, oz = cz + nz * back;
    const std::string text = fmt::format(
        "cross back: fighter {} ({}) went through a wall at ({:.1f} {:.1f} {:.1f}) normal ({:.2f} {:.2f}) - from ({:.1f} "
        "{:.1f}) to ({:.1f} {:.1f}), put at ({:.1f} {:.1f})",
        slot, why, c0x, c0y, c0z, nx, nz, fx, fz, x, z, ox, oz);
    REXLOG_INFO("hctp: {}", text);
    UpdateLogNote(text);
    // (held: placed once he was back at his body's old place an update later [C build 26 cage26 u 17112-17113])
    PlaceFighterHeld(base, f, ox, y, oz, RdF(base + f + 276));
    return true;
  }
  return false;
}

// (the motorbike beside room 31's trailer: getting off carried him 15 to its side, through the trailer's wall, and the place at the act's end is free in
// there too, as the trailer is hollow [C tm15_veh15km u 8363-8472]. Held off in each update he never gets past the wall: the motion goes less than 1 in one)
void HoldOffWalls(PPCContext& ctx, uint8_t* base, uint32_t f, const char* why) {
  float hips[3];
  if (!HipsOf(base, f, hips)) return;
  float c[3] = {hips[0], RdF(base + f + 292) - kWaist, hips[2]};
  if (StageSphere(ctx, base, c, 4.0f, 2) <= 0) return;
  const float dx = c[0] - hips[0], dz = c[2] - hips[2];
  if (!std::isfinite(dx + dz) || same::hypot(dx, dz) < 0.01f) return;
  MoveWhole(base, f, dx, dz);
  if (same::hypot(dx, dz) > 0.1f)
    UpdateLogNote(fmt::format("held off a wall: fighter {} ({}) at ({:.1f} {:.1f}) by ({:.2f} {:.2f})", Slot(base, f), why, hips[0], hips[2], dx, dz));
}

}  // namespace svr2011::hctp
