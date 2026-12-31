// HCTP rooms: moving props carry their collision (re_hctp_rules.md 4.3). The room's collision is baked at rest in the
// stage's triangles, which can't follow a prop; so while a prop moves its baked triangles are out (DropCollision) and
// here, each update, its collision box goes with it - the rest box (hctp.txt box=) moved and turned as the prop is -
// and any wrestler standing in it is pushed out through its nearest side (as HCTP pushes a body out of a moving
// pack; a man on top of it stays on top). Props: the room-30 cart while it rolls, the taxis while they drive. The
// forklift pushes men with balls instead (ForkliftBalls).
// The taxis are more than that (re_play_rules.md 11.4 3): a man stands on their roof, bonnet and boot and climbs onto them. So each
// has its body as triangles of its own, in a second block of the kind the stage's are in, and the game's test of a sphere against
// the stage (sub_826AB2E8, hook in crowd_fight.cpp) goes on to the taxis near it.
#include "hctp/hctp.h"

#include "match_types.h"

#include <rex/system/xmemory.h>

REX_EXTERN(__imp__sub_826AB2E8);

namespace svr2011::hctp {

namespace {

constexpr float kBody = 3.0f;    // a wrestler's body radius in x / z (his spheres: 2.0-3.5)
constexpr float kOnTop = 1.0f;   // feet this close to the box's top (or above it): on it, not in it
constexpr float kHeight = 18.0f; // a wrestler's height (feet to head)

// A box: centre (cx, cz), half sizes (hx, hz) along its own axes, turned by 'turn' (radians, x / z), top / bottom y.
struct Box {
  float cx = 0, cz = 0, hx = 0, hz = 0, turn = 0, top = 0, bottom = 0;
};

Box RestBox(const Prop& p) {
  Box b;
  b.cx = (p.box[0] + p.box[1]) / 2, b.cz = (p.box[4] + p.box[5]) / 2;
  b.hx = (p.box[1] - p.box[0]) / 2, b.hz = (p.box[5] - p.box[4]) / 2;
  b.top = std::min(p.box[2], p.box[3]), b.bottom = std::max(p.box[2], p.box[3]);
  return b;
}

// The rest box moved by (mx, mz) and turned by 'turn' about the prop's own place (px, pz) moved likewise.
Box Moved(const Prop& p, float mx, float mz, float turn) {
  Box b = RestBox(p);
  const float ox = b.cx - p.x, oz = b.cz - p.z, c = same::cos(turn), s = same::sin(turn);
  b.cx = p.x + mx + c * ox + s * oz;
  b.cz = p.z + mz - s * ox + c * oz;
  b.turn = turn;
  return b;
}

// Out of 'b' by its nearer side and a body off it, from (x, z). -> he was in it
bool OutOf(const Box& b, float* x, float* z) {
  const float c = same::cos(b.turn), s = same::sin(b.turn);
  // (the place in the box's own axes)
  const float dx = *x - b.cx, dz = *z - b.cz;
  const float lx = c * dx - s * dz, lz = s * dx + c * dz;
  const float px = b.hx + kBody - std::fabs(lx), pz = b.hz + kBody - std::fabs(lz);
  if (px <= 0 || pz <= 0) return false;
  float nx = lx, nz = lz;
  if (px < pz) nx += std::copysign(px, lx); else nz += std::copysign(pz, lz);
  *x = b.cx + c * nx + s * nz, *z = b.cz - s * nx + c * nz;
  return true;
}

void PushOut(uint8_t* base, const Box& b, uint32_t skip, const char* what) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f || f == skip || OurAct(base, f)) continue;  // (a man in a room act is placed by it)
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    if (y <= b.top + kOnTop || y - kHeight >= b.bottom) continue;  // (on top of it, or under / over it)
    float wx = x, wz = z;
    const bool in = OutOf(b, &wx, &wz);
    // A blow's motion carries his body up to 12 ahead of his place, and he is put where the body is when it ends: held by his place alone, he went 11 into
    // the forklift and came back out 7 in one update [C tm12_ridf196_2 u 4240-4243; sym-code found it at SYM's car]. So the body is held out too, all of him
    // by the same step, as at a wall (sweep.cpp).
    const Pose pose = State(i).pose;
    if (const uint32_t body = Rd32(base + f + 304);
        body && !State(i).paired && !Arriving(f) && (pose == Pose::Strike || pose == Pose::RunStrike || pose == Pose::WeaponStrike)) {
      const float hx = RdF(base + body) + (in ? wx - x : 0.0f), hz = RdF(base + body + 8) + (in ? wz - z : 0.0f);
      float ox = hx, oz = hz;
      if (OutOf(b, &ox, &oz)) {
        MoveWhole(base, f, wx - x + ox - hx, wz - z + oz - hz);
        if (g_log) REXLOG_INFO("hctp: {} holds fighter {}'s body off, all of him by ({:.1f} {:.1f})", what, i, wx - x + ox - hx, wz - z + oz - hz);
        continue;
      }
    }
    if (!in) continue;
    if (State(i).paired) PushWhole(base, f, wx - x, wz - z);
    else if (Arriving(f)) PlaceBody(base, f, wx, y, wz, RdF(base + f + 276));
    else MoveWhole(base, f, wx - x, wz - z);  // (a hit man's fall carries his body on from his place too: he stays where he fell)
    if (g_log) REXLOG_INFO("hctp: {} pushes fighter {} out ({:.1f} {:.1f} -> {:.1f} {:.1f})", what, i, x, z, wx, wz);
  }
}

// The forklift pushes men with three balls, and a fourth for the crate on its fork; it is no solid body for them (CGmVehicleReflect 0x26f620, CReflect::Han
// 0x1e0660 [C re_play_rules.md 17.6, corrected 26 Dec]). The balls in its own frame (across, up, behind). For every ball of his that touches one of them he is
// moved by a tenth of what they overlap, away from the lift's origin, at once, so the next pair sees him there. His own balls as HCTP's hang together at his
// hips and under them [computed from its poses]; they go with his body, which a blow's motion carries ahead of his place.
// A man lying or in the air is pushed just the same, his balls where his bones are [C 17.6].
void ForkliftBalls(uint8_t* base, const Prop& p) {
  struct Ball {
    float y, z, r;
  };
  constexpr Ball kBalls[] = {{-8, 12, 7}, {-9, -1, 8.5f}, {-8, -14, 7}, {-12, -15, 12}};
  constexpr float kStands[][2] = {{-10.9f, 3.0f}, {-10.3f, 2.3f}, {-2.6f, 2.7f}, {-3.5f, 3.5f}};  // (over his feet, radius)
  constexpr float kWalks[][2] = {{-12.5f, 3.0f}, {-11.6f, 2.3f}, {-3.5f, 2.7f}, {-4.0f, 4.0f}};
  const float s = same::sin(g_fork.heading), c = same::cos(g_fork.heading);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    const Pose pose = State(i).pose;
    if (!f || f == g_fork.rider || OurAct(base, f)) continue;
    float at[3];
    if (Arriving(f) || !HipsOf(base, f, at)) at[0] = RdF(base + f + 288), at[1] = RdF(base + f + 292) - 8.0f, at[2] = RdF(base + f + 296);
    const float feet = RdF(base + f + 292), up = feet - at[1];
    struct His {
      float x, y, z, r;
    };
    std::vector<His> his(4);
    const bool upright = !Lying(pose) && up > 5.0f && up < 14.0f;
    if (upright) {
      for (int k = 0; k < 4; ++k) {
        const float* b = pose == Pose::Walk ? kWalks[k] : kStands[k];
        his[k] = {at[0], feet + b[0], at[2], b[1]};
      }
    } else {
      // (a little from the hips toward the head, the hips, between the shins, on the floor under the hips)
      const auto bone = [&](uint32_t part, uint32_t k) {
        const uint32_t m = Rd32(base + f + 112 + 4 * part);
        const float v = m >= 0x10000u && m < 0xF0000000u ? RdF(base + m + 48 + 4 * k) : at[k];
        return std::fabs(v - at[k]) < 25.0f ? v : at[k];
      };
      float a[3], shins[3];
      for (uint32_t k = 0; k < 3; ++k) {
        a[k] = at[k] + 0.15f * (bone(4, k) - at[k]);
        shins[k] = 0.175f * (bone(14, k) + bone(18, k)) + 0.325f * (bone(15, k) + bone(19, k));
      }
      his[0] = {a[0], a[1], a[2], 3.0f}, his[1] = {at[0], at[1], at[2], 2.3f}, his[2] = {shins[0], shins[1], shins[2], 2.7f};
      his[3] = {at[0], feet - 2.0f, at[2], 2.0f};
    }
    for (const auto& b : HeldWeaponBalls(base, f)) his.push_back({b[0], b[1], b[2], b[3]});  // (the weapon in his hands adds its own [C 0x20ec54])
    float mx = 0, mz = 0;
    for (int n = 0; n < Cur().steps; ++n)
      for (const Ball& b : kBalls) {
        if (&b == &kBalls[3] && g_fork.crate != 0) continue;
        const float bx = g_fork.x + s * b.z, bz = g_fork.z + c * b.z;
        for (const His& h : his) {
          const float over = b.r + h.r - same::hypot(same::hypot(h.x + mx - bx, h.z + mz - bz), h.y - (p.y + b.y));
          const float dx = at[0] + mx - g_fork.x, dz = at[2] + mz - g_fork.z, away = same::hypot(dx, dz);
          if (over <= 0.0f || away < 0.01f) continue;
          mx += dx / away * 0.1f * over, mz += dz / away * 0.1f * over;
        }
      }
    if (mx == 0.0f && mz == 0.0f) continue;
    PushWhole(base, f, mx, mz);
    if (g_log && State(i).act != 0 && same::hypot(mx, mz) > 1.0f) REXLOG_INFO("hctp: the forklift's balls push fighter {} by ({:.1f} {:.1f})", i, mx, mz);
  }
}

// The same for the loose weapons, in the air, landing and lying (HCTP 17.6: Han drops the lift's big ball and the tipped crate's only against a man's six
// balls, and no weapon has that many). Only its place is moved: it flies on, hits and lands as before. Near the lift's middle the pushes are more than a
// throw's speed, so it doesn't get through.
void ForkliftPushesWeapons(uint8_t* base, const Prop& p) {
  static uint32_t pushed[72];  // (updates in a row, for the log)
  static float from[72][2];
  static const AtMatchStart fresh([] { std::fill(std::begin(pushed), std::end(pushed), 0u); });
  constexpr float kBalls[][3] = {{-8, 12, 7}, {-9, -1, 8.5f}, {-8, -14, 7}, {-12, -1, 11.5f}, {-12, -15, 12}};  // (up, behind, radius; the last: the loaded crate)
  constexpr float kTipped = 10.8f;  // (the crate's place on the lift: room31.cpp)
  // the tipped crate's ball: how far ahead of where the lift stood, by updates; 8 over the floor all the time [C 17.6, 0x2fbae8, from act 86's data]
  constexpr float kOut[][2] = {{0, 18.8f}, {8, 20.0f}, {16, 26.0f}, {20, 29.0f}, {26, 36.0f}, {32, 36.8f}};
  constexpr int kTippedFor = 119;                   // updates, until it has faded to 48 of 128
  struct Push {
    float x, y, z, r, ox, oz;  // (its middle and radius, and what it pushes away from)
  } push[6];
  int n = 0;
  const float s = same::sin(g_fork.heading), c = same::cos(g_fork.heading);
  for (int k = 0; k < (g_fork.crate == 0 ? 5 : 4); ++k)
    push[n++] = {g_fork.x + s * kBalls[k][1], p.y + kBalls[k][0], g_fork.z + c * kBalls[k][1], kBalls[k][2], g_fork.x, g_fork.z};
  if (g_fork.crate == 1 && g_fork.crate_t <= kTippedFor) {
    const float ts = same::sin(g_fork.tip_h), tc = same::cos(g_fork.tip_h), t = float(g_fork.crate_t);
    float out = kOut[5][1];
    for (int k = 4; k >= 0; --k)
      if (t < kOut[k + 1][0]) out = kOut[k][1] + (kOut[k + 1][1] - kOut[k][1]) * (t - kOut[k][0]) / (kOut[k + 1][0] - kOut[k][0]);
    push[n++] = {g_fork.tip_x - ts * out, p.y - 8.0f, g_fork.tip_z - tc * out, 8.0f, g_fork.tip_x - ts * kTipped, g_fork.tip_z - tc * kTipped};
  }
  for (uint32_t i = 0; i < 72; ++i) {
    const auto balls = LooseWeaponBalls(base, i);
    float mx = 0, mz = 0;
    const uint32_t w = balls.empty() ? 0 : Rd32(base + 0x82DE0220 + 4 * i);
    const float x = w ? RdF(base + w + 288) : 0.0f, z = w ? RdF(base + w + 296) : 0.0f;
    if (w && same::hypot(x - g_fork.x, z - g_fork.z) < 80.0f)
      for (int step = 0; step < Cur().steps; ++step)
        for (int k = 0; k < n; ++k)
          for (const auto& b : balls) {
            const Push& q = push[k];
            const float over = q.r + b[3] - same::hypot(same::hypot(b[0] + mx - q.x, b[2] + mz - q.z), b[1] - q.y);
            const float dx = x + mx - q.ox, dz = z + mz - q.oz, away = same::hypot(dx, dz);
            if (over <= 0.0f || away < 0.01f) continue;
            mx += dx / away * 0.1f * over, mz += dz / away * 0.1f * over;
          }
    if (mx == 0.0f && mz == 0.0f) {
      if (pushed[i] && w)
        UpdateLogNote(fmt::format("forklift: weapon {} (model {}) pushed for {} updates, from ({:.1f} {:.1f}) to ({:.1f} {:.1f}), act {}", i, Rd32(base + w + 80),
                                  pushed[i], from[i][0], from[i][1], x, z, Rd32(base + w + 212)));
      pushed[i] = 0;
      continue;
    }
    if (!pushed[i]++) from[i][0] = x, from[i][1] = z;
    PlaceObject(base, w, x + mx, RdF(base + w + 292), z + mz);
  }
}

// The block: 256 bytes as the game's (+176 the count, +180 the pointers, +192 the normal of what was touched last), the pointers,
// 96 bytes a triangle, and a list of numbers a taxi.
constexpr uint32_t kBodies = 6, kTris = 40, kAll = kBodies * kTris;
constexpr uint32_t kPointers = 256, kRecords = kPointers + 4 * kAll, kLists = kRecords + 96 * kAll, kBlock = kLists + 2 * kAll;
constexpr uint32_t kDoor = 0x00FFFFFF, kClimb = 0x001010D9, kFloor = 0;  // (HCTP's bytes: plain wall, its climb, floor)
rex::memory::Memory* g_memory = nullptr;
uint32_t g_block = 0;
struct Body {
  size_t prop = 0;
  TaxiShape shape{};
  float ux = 0, uz = 0, x = 0, z = 0;
  uint32_t n = 0;    // (its triangles; 0: not built)
  bool out = false;  // (there this update)
};
Body g_bodies[kBodies];

using V3 = std::array<float, 3>;

// A triangle's record at rest at (0, 0, 0): the turn into its own plane - x along its first side, y against its front -, the
// place, and its corners about their middle. in: a point behind it.
void WriteTri(uint8_t* base, uint32_t r, const V3 (&p)[3], const V3& in, uint32_t word) {
  const auto less = [](const V3& a, const V3& b) { return V3{a[0] - b[0], a[1] - b[1], a[2] - b[2]}; };
  const auto dot = [](const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  const auto cross = [](const V3& a, const V3& b) {
    return V3{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  const auto unit = [&](V3 a) {
    const float l = std::max(1.0e-6f, std::sqrt(dot(a, a)));
    for (float& v : a) v /= l;
    return a;
  };
  const V3 u = unit(less(p[1], p[0]));
  V3 down = unit(cross(u, less(p[2], p[0])));
  if (dot(down, less(in, p[0])) < 0.0f) down = {-down[0], -down[1], -down[2]};
  const V3 w = cross(u, down);
  float lx[3], lz[3];
  for (int k = 0; k < 3; ++k) lx[k] = dot(p[k], u), lz[k] = dot(p[k], w);
  const auto [x0, x1] = std::minmax({lx[0], lx[1], lx[2]});
  const auto [z0, z1] = std::minmax({lz[0], lz[1], lz[2]});
  const float cx = (x0 + x1) / 2, cz = (z0 + z1) / 2;
  for (uint32_t k = 0; k < 3; ++k) {
    WrF(base + r + 16 * k, u[k]), WrF(base + r + 16 * k + 4, down[k]), WrF(base + r + 16 * k + 8, w[k]);
    WrF(base + r + 64 + 8 * k, lx[k] - cx), WrF(base + r + 68 + 8 * k, lz[k] - cz);
  }
  WrF(base + r + 44, 0.0f), WrF(base + r + 60, 1.0f);
  WrF(base + r + 48, -cx), WrF(base + r + 52, -dot(p[0], down)), WrF(base + r + 56, -cz);
  WrF(base + r + 88, std::max(x1 - x0, z1 - z0) / 2), Wr32(base + r + 92, word);
}

uint32_t Record(uint32_t body, uint32_t k) { return g_block + kRecords + 96 * (kTris * body + k); }

// (a new match: their triangles go out of the way first - forgotten where they stood, they would stay there, seen by nobody)
const AtMatchStart g_fresh_bodies([] {
  if (g_block && g_memory) {
    uint8_t* base = g_memory->virtual_membase();
    for (uint32_t k = 0; k < kAll; ++k) WrF(base + Record(0, k) + 12, 1.0e6f), WrF(base + Record(0, k) + 28, 1.0e6f);
  }
  Fresh(g_bodies);
});

void Build(uint8_t* base, uint32_t i) {
  Body& b = g_bodies[i];
  const TaxiShape& s = b.shape;
  constexpr float kDeck = -10.0f;
  b.n = 0;
  const auto tri = [&](V3 p0, V3 p1, V3 p2, uint32_t word) {
    const V3 a{p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, c{p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    const float area = same::hypot(a[1] * c[2] - a[2] * c[1], a[2] * c[0] - a[0] * c[2], a[0] * c[1] - a[1] * c[0]);
    if (area < 0.5f || b.n >= kTris) return;  // (a car with no boot)
    V3 p[3] = {p0, p1, p2};
    for (V3& q : p) q = {b.ux * q[0] - b.uz * q[2], q[1], b.uz * q[0] + b.ux * q[2]};
    const float mid = (s.roof0 + s.roof1) / 2;
    WriteTri(base, Record(i, b.n++), p, {b.ux * mid, -5.0f, b.uz * mid}, word);
  };
  const auto quad = [&](V3 p0, V3 p1, V3 p2, V3 p3, uint32_t word) { tri(p0, p1, p2, word), tri(p0, p2, p3, word); };
  const float h = s.half, q = s.roof_half;
  // the bonnet and the boot, then the windscreens and the roof
  quad({s.bonnet, kDeck, -h}, {s.bonnet, kDeck, h}, {s.front, kDeck, h}, {s.front, kDeck, -h}, kFloor);
  tri({s.front, kDeck, -h}, {s.front, kDeck, h}, {s.nose, kDeck, 0}, kFloor);
  if (s.boot - s.back > 0.5f) {
    quad({s.boot, kDeck, -h}, {s.boot, kDeck, h}, {s.back, kDeck, h}, {s.back, kDeck, -h}, kFloor);
    tri({s.back, kDeck, -h}, {s.back, kDeck, h}, {s.tail, kDeck, 0}, kFloor);
  }
  quad({s.bonnet, kDeck, -h}, {s.bonnet, kDeck, h}, {s.roof1, s.roof, q}, {s.roof1, s.roof, -q}, kFloor);
  const uint32_t behind = s.boot_climb ? kFloor : kDoor;
  quad({s.boot, s.boot_y, -h}, {s.boot, s.boot_y, h}, {s.roof0, s.roof, q}, {s.roof0, s.roof, -q}, behind);
  if (!s.boot_climb) tri({s.back, s.boot_y, -h}, {s.back, s.boot_y, h}, {s.tail, s.boot_y, 0}, behind);
  quad({s.roof0, s.roof, -q}, {s.roof0, s.roof, q}, {s.roof1, s.roof, q}, {s.roof1, s.roof, -q}, kFloor);
  // the sides, and the two faces of either end
  for (const float side : {-1.0f, 1.0f}) {
    const float z = side * h;
    const auto wall = [&](float x0, float y0, float x1, float y1, uint32_t word) {
      if (x1 - x0 > 0.5f) quad({x0, 0, z}, {x1, 0, z}, {x1, y1, z}, {x0, y0, z}, word);
    };
    wall(s.bonnet, kDeck, s.front, kDeck, kClimb);
    wall(s.back, s.boot_y, s.boot, s.boot_y, s.boot_climb ? kClimb : kDoor);
    wall(s.boot, s.boot_y, s.bonnet, kDeck, kDoor);
    quad({s.boot, s.boot_y, z}, {s.bonnet, kDeck, z}, {s.roof1, s.roof, side * q}, {s.roof0, s.roof, side * q}, kDoor);
    quad({s.front, 0, z}, {s.nose, 0, 0}, {s.nose, kDeck, 0}, {s.front, kDeck, z}, kClimb);
    quad({s.back, 0, z}, {s.tail, 0, 0}, {s.tail, s.boot_y, 0}, {s.back, s.boot_y, z}, s.boot_climb ? kClimb : kDoor);
  }
  for (uint32_t k = 0; k < kTris; ++k)
    if (k >= b.n) WrF(base + Record(i, k) + 12, 1.0e6f), WrF(base + Record(i, k) + 28, 1.0e6f);
  UpdateLogNote(fmt::format("taxi: body {} built, {} triangles", i, b.n));
}

// Its records moved to (x, z): the place in a record is the way back, turned into the triangle's own axes; +12 / +28 its x range.
void Move(uint8_t* base, uint32_t i, float x, float z) {
  Body& b = g_bodies[i];
  const float dx = x - b.x, dz = z - b.z;
  b.x = x, b.z = z;
  for (uint32_t k = 0; k < b.n; ++k) {
    const uint32_t r = Record(i, k);
    for (uint32_t c = 0; c < 3; ++c)
      WrF(base + r + 48 + 4 * c, RdF(base + r + 48 + 4 * c) - dx * RdF(base + r + 4 * c) - dz * RdF(base + r + 32 + 4 * c));
    // (a corner's x: its place in the plane taken back out)
    float x0 = 1.0e9f, x1 = -1.0e9f;
    for (uint32_t c = 0; c < 3; ++c) {
      const float wx = (RdF(base + r + 64 + 8 * c) - RdF(base + r + 48)) * RdF(base + r) - RdF(base + r + 52) * RdF(base + r + 4) +
                       (RdF(base + r + 68 + 8 * c) - RdF(base + r + 56)) * RdF(base + r + 8);
      x0 = std::min(x0, wx), x1 = std::max(x1, wx);
    }
    WrF(base + r + 12, x0), WrF(base + r + 28, x1);
  }
}

}  // namespace

uint32_t HctpGuestBlock(uint32_t bytes) { return g_memory ? g_memory->SystemHeapAlloc(bytes, 0x40) : 0; }

void TaxiSolid(uint8_t* base, size_t prop, const TaxiShape& s, float x, float z, float ux, float uz) {
  if (!g_memory) return;
  if (!g_block) {
    if (!(g_block = g_memory->SystemHeapAlloc(kBlock, 0x40))) return;
    for (uint32_t o = 0; o < kBlock; o += 4) Wr32(base + g_block + o, 0);
    Wr32(base + g_block + 176, kAll), Wr32(base + g_block + 180, g_block + kPointers);
    for (uint32_t k = 0; k < kAll; ++k) {
      Wr32(base + g_block + kPointers + 4 * k, g_block + kRecords + 96 * k);
      WrF(base + g_block + kRecords + 96 * k + 12, 1.0e6f), WrF(base + g_block + kRecords + 96 * k + 28, 1.0e6f);
      base[g_block + kLists + 2 * k] = uint8_t(k >> 8), base[g_block + kLists + 2 * k + 1] = uint8_t(k);
    }
  }
  uint32_t i = 0;
  while (i < kBodies && !(g_bodies[i].n && g_bodies[i].prop == prop)) ++i;
  if (i == kBodies)
    for (i = 0; i < kBodies && g_bodies[i].n; ++i) {}
  if (i == kBodies) return;
  Body& b = g_bodies[i];
  if (!b.n || b.ux != ux || b.uz != uz || std::memcmp(&b.shape, &s, offsetof(TaxiShape, boot_climb)) != 0) {
    b = {prop, s, ux, uz};
    Build(base, i);
  }
  Move(base, i, x, z);
  b.out = true;
}

bool MovingTris(uint8_t* base, uint32_t* recs, uint32_t* n) {
  (void)base;
  if (!g_block || HctpRoom() != 33) return false;
  *recs = g_block + kPointers, *n = kAll;
  return true;
}

void MovingSolids(PPCContext& ctx, uint8_t* base) {
  (void)ctx;
  // (a taxi that didn't say this update that it is there: out)
  for (uint32_t i = 0; i < kBodies; ++i) {
    Body& b = g_bodies[i];
    if (b.n && !b.out) {
      for (uint32_t k = 0; k < b.n; ++k) WrF(base + Record(i, k) + 12, 1.0e6f), WrF(base + Record(i, k) + 28, 1.0e6f);
      b = {};
    }
    b.out = false;
  }
  // the cart while it rolls and until it is gone (HCTP: solid while moving and after a hit)
  if (Prop* cart = FindKind("cart"); cart && cart->has_box && (Cur().cycle == 2 || Cur().cycle == 3))
    PushOut(base, Moved(*cart, 0.0f, Cur().cart_z - cart->z, 0.0f), 0, "the cart");
  // the forklift, moved or not: its balls alone; what was baked at its place is out from the start (HCTP has no such collision for it, re_hctp_rules.md 4.3)
  if (Prop* fl = FindKind("forklift"); fl && !RideWaits(*fl)) {
    if (!fl->moving_coll) DropCollision(base, *fl), fl->moving_coll = true;
    if (g_fork.x != 0 || g_fork.z != 0) ForkliftBalls(base, *fl), ForkliftPushesWeapons(base, *fl);
  }
  BagSolid(base);  // (room 32's sandbag)
  if (const Prop* wc = FindKind("toilet"))  // (its door, while it swings)
    if (Box b; ToiletDoorBox(*wc, &b.cx, &b.cz)) {
      b.hx = b.hz = 3.54f, b.turn = wc->ry, b.top = wc->y - 20.0f, b.bottom = wc->y;
      PushOut(base, b, 0, "the toilet's door");
    }
  // the taxis: their bodies are triangles of their own (above); what was baked at their starting place is out for good
  for (Prop& c : Cur().props)
    if (c.kind == "traffic" && !c.moving_coll) {
      if (!c.tris.empty()) DropCollision(base, c);
      c.moving_coll = true;
    }
}

}  // namespace svr2011::hctp

namespace svr2011 {

void SetHctpMemory(rex::memory::Memory* memory) { hctp::g_memory = memory; }

// After the game's own test of a sphere (+16 its middle, +32 its radius) against the stage: the taxis near it, each by the same
// test. The answer has the touched triangles' bytes, as the game's own has; the touched wall's normal goes where the game reads it.
void HctpMovingSolids(PPCContext& ctx, uint8_t* base, uint32_t trip, uint32_t sphere) {
  using namespace hctp;
  if (!g_block || !trip || !sphere || !HctpRoomActive() || HctpRoom() != 33) return;
  const uint32_t stage = Rd32(base + kStage);
  if (!stage || trip != Rd32(base + stage + 22516 + 4 * kParkingTrip)) return;
  uint32_t answer = ctx.r3.u32;
  for (uint32_t i = 0; i < kBodies; ++i) {
    const Body& b = g_bodies[i];
    if (!b.n) continue;
    const float r = RdF(base + sphere + 32) + 1.0f, dx = RdF(base + sphere + 16) - b.x, dz = RdF(base + sphere + 24) - b.z;
    const float along = dx * b.ux + dz * b.uz, across = std::fabs(dz * b.ux - dx * b.uz);
    if (along < b.shape.tail - r || along > b.shape.nose + r || across > b.shape.half + r) continue;
    ctx.r3.u64 = g_block, ctx.r4.u64 = sphere, ctx.r5.u64 = g_block + kLists + 2 * kTris * i, ctx.r6.u64 = b.n, ctx.r7.u64 = 255;
    __imp__sub_826AB2E8(ctx, base);
    const uint32_t got = ctx.r3.u32;
    if (!got) continue;
    if (const uint32_t wall = got & 0xFF; !(got >> 24) && wall && wall != 0xFF)
      for (uint32_t o = 192; o < 208; o += 4) Wr32(base + trip + o, Rd32(base + g_block + o));
    answer = answer ? ((answer | got) & 0xFFFFFF) | (answer & got & 0xFF000000) : got;
  }
  ctx.r3.u64 = answer;
}

}  // namespace svr2011
