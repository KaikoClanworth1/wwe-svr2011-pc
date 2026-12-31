// SYM: the furniture (the VIP Room's weapons 163-165, hctp.txt 'solid'): it is pushed, and it slides. [c] re_sym_world.md 3.7
//
// SYM (CReflectControl::Action 0x2ca950, Han 0x2cc2c0): every ball of the one against every ball of the other, once an update; each side takes a
// tenth of the overlap, level, along the line from place to place; no speed is kept, nothing turns. So a piece goes at about half the speed
// of who pushes it and stops as he stops; its balls are put out of the walls (PlaceStandard 0x2c9c10); one piece shoves the next; whipped, thrown
// and lying men and loose weapons push it too. A new visit and a rematch set it up anew.
//
// OURS (Main, 25 Dec: nobody stands, lies or comes to rest in a piece):
// - the man is put wholly outside, not by a tenth; the piece takes half of what he came in by. At a steady walk that is SYM's half speed.
// - a piece doesn't go further into a man who isn't the one pushing it: nobody is squeezed.
// - a piece doesn't go where it takes a man's way out, or the way to a gate: the free floor is searched before each step (ShutOut).
// - a piece goes at most kInto into another one, and shoves it by half of that, not by a tenth: SYM's are 2 in each other at a walk, more at a
//   run, and held by a wall they sink in. The speed is the same.
// - a man on his feet is one point here, where SYM has six balls; a weapon is one ball. One who lies, gets up, falls, is hit or is in a move
//   with somebody has the five on his bones too, and those push as SYM's do: a tenth each (Limbs).
// All of it in the match's step, by its own state and same::'s maths: equal on both sides online.
#include "sym/sym.h"

#include <array>

namespace svr2011::sym {
namespace {

constexpr float kFoot = 3.0f;     // (his foot ball)
constexpr float kMost = 0.6f;     // [G] (the most one man moves it in an update: what SYM's tenth gives at most on a man who is right in it)
constexpr float kTouch = 0.05f;   // (less is no push: who stands put out stands on the edge itself)
constexpr float kInto = 0.8f;     // [G] (a run's half is 0.37 an update: with half of it for each piece the shoved one keeps up)
constexpr float kWeapon = 2.0f;   // [G] (a loose weapon's ball)
constexpr float kLift = 1.0f;     // (the balls stand on the floor: over it for the walls' test)
constexpr float kFits = 1.5f;     // (the most a wall puts it aside in one step)

// The free floor of the room, without the furniture: cells reached from the middle of the pieces by a man's sphere. Searched once per visit, a part each update.
constexpr int kSide = 96;
constexpr float kCell = 1.5f, kWaist = 8.0f;
struct Floor {
  int room = -1, seen = 0;
  float x = 0, y = 0, z = 0;  // (its first cell's middle)
  std::array<uint8_t, kSide * kSide> free{};
  std::vector<int> open;
  size_t next = 0;
  bool begun = false, done = false;
  int cells = 0;
};
Floor g_floor;
const AtMatchStart g_fresh_floor([] { g_floor = {}; });

const Prop* Of(const Solid& s) {
  const int k = PropIndex(s.name);
  return k < 0 ? nullptr : &Cur().props[size_t(k)];
}

void Search(PPCContext& ctx, uint8_t* base) {
  Floor& g = g_floor;
  const auto look = [&](int c) {
    if (g.free[size_t(c)]) return;
    float at[3] = {g.x + kCell * float(c % kSide), g.y - kWaist, g.z + kCell * float(c / kSide)};
    g.free[size_t(c)] = StageSphere(ctx, base, at, kFoot, 1) == 0 ? 1 : 2;  // (2: a wall)
    if (g.free[size_t(c)] == 1) g.open.push_back(c), ++g.cells;
  };
  if (!g.begun) {
    float x = 0, y = -1.0e6f, z = 0;
    int n = 0;
    for (const Solid& s : Here().solids)
      if (const Prop* p = Of(s)) x += p->x, z += p->z, y = std::max(y, p->y), ++n;
    if (!n) return;
    g.begun = true;
    g.x = x / float(n) - kCell * kSide / 2, g.y = y, g.z = z / float(n) - kCell * kSide / 2;
    look(kSide / 2 * kSide + kSide / 2);
  }
  for (int k = 0; k < 100 && g.next < g.open.size(); ++k) {
    const int c = g.open[g.next++], cx = c % kSide, cz = c / kSide;
    if (cx > 0) look(c - 1);
    if (cx + 1 < kSide) look(c + 1);
    if (cz > 0) look(c - kSide);
    if (cz + 1 < kSide) look(c + kSide);
  }
  if (g.next < g.open.size()) return;
  g.done = true;
  Say(fmt::format("furniture: {} pieces, the free floor is {} cells of {}", Here().solids.size(), g.cells, kCell));
}

// Who is cut off from the largest free floor, with piece 'moved' at (x, z) off its place: bit i a man, bit 8 + k a gate
uint32_t ShutOut(uint8_t* base, const Solid* moved, float x, float z) {
  static std::array<uint8_t, kSide * kSide> at;  // (0 not free or not reached yet, else the number of its part)
  static std::array<int, kSide * kSide> todo;
  constexpr uint8_t kNew = 255;
  const Floor& g = g_floor;
  for (size_t c = 0; c < at.size(); ++c) at[c] = g.free[c] == 1 ? kNew : 0;
  for (const Solid& s : Here().solids) {
    const Prop* p = Of(s);
    if (!p) continue;
    for (const SolidBall& b : s.balls) {
      const float bx = p->x + b.x + (&s == moved ? x : s.ox) - g.x, bz = p->z + b.z + (&s == moved ? z : s.oz) - g.z, r = b.r + kFoot - 0.01f;
      const int x0 = std::max(0, int((bx - r) / kCell)), x1 = std::min(kSide - 1, int((bx + r) / kCell) + 1);
      const int z0 = std::max(0, int((bz - r) / kCell)), z1 = std::min(kSide - 1, int((bz + r) / kCell) + 1);
      for (int cz = z0; cz <= z1; ++cz)
        for (int cx = x0; cx <= x1; ++cx) {
          const float dx = kCell * float(cx) - bx, dz = kCell * float(cz) - bz;
          if (dx * dx + dz * dz < r * r) at[size_t(cz * kSide + cx)] = 0;
        }
    }
  }
  int most = 0;
  uint8_t main = 0, part = 0;
  for (int c = 0; c < kSide * kSide && part < kNew - 1; ++c) {
    if (at[size_t(c)] != kNew) continue;
    ++part;
    int n = 0;
    const auto take = [&](int o) {
      if (at[size_t(o)] == kNew) at[size_t(o)] = part, todo[size_t(n++)] = o;
    };
    take(c);
    for (int k = 0; k < n; ++k) {
      const int o = todo[size_t(k)], cx = o % kSide, cz = o / kSide;
      if (cx > 0) take(o - 1);
      if (cx + 1 < kSide) take(o + 1);
      if (cz > 0) take(o - kSide);
      if (cz + 1 < kSide) take(o + kSide);
    }
    if (n > most) most = n, main = part;
  }
  const auto reaches = [&](float px, float pz, float r) {
    const int n = int(r / kCell) + 1, mx = int((px - g.x) / kCell), mz = int((pz - g.z) / kCell);
    for (int cz = std::max(0, mz - n); cz <= std::min(kSide - 1, mz + n + 1); ++cz)
      for (int cx = std::max(0, mx - n); cx <= std::min(kSide - 1, mx + n + 1); ++cx) {
        const float dx = g.x + kCell * float(cx) - px, dz = g.z + kCell * float(cz) - pz;
        if (at[size_t(cz * kSide + cx)] == main && dx * dx + dz * dz <= r * r) return true;
      }
    return false;
  };
  uint32_t out = 0;
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i); f && !reaches(RdF(base + f + 288), RdF(base + f + 296), 3.5f)) out |= 1u << i;
  for (size_t k = 0; k < Cur().doors.size() && k < 16; ++k)
    if (!reaches(Cur().doors[k].x, Cur().doors[k].z, 8.0f)) out |= 1u << (8 + k);
  return out;
}

// how far point (px, py, pz) with r around it is in the piece, off its place by (x, z): its deepest ball; 0 or less: outside. (Level, as he is put out)
float Deep(const Prop& p, const Solid& s, float x, float z, float px, float py, float pz, float r, float tall) {
  float most = -1.0e6f;
  for (const SolidBall& b : s.balls) {
    if (py < p.y + b.y - b.r - 1.0f || py - tall > p.y + b.y + b.r) continue;  // (above it, or under it)
    most = std::max(most, b.r + r - same::hypot(px - (p.x + b.x + x), pz - (p.z + b.z + z)));
  }
  return most;
}

float g_was[8][2] = {};  // (each man's place as his bones were set; what moved him since then moved them too)

// Where his foot ball stands: under his hips, on the floor (ActionLink__8CReflect: x and z of the bone +0x40, the height of his place). A walker has them
// at his place; a swing, a blow or a throw carries them up to 30 off it, and the ball at the empty place was pushed there by nothing one could
// see (m10_gaterows, update 2258). Within 3 of the place it is the place, as it was: a stance sways.
struct Foot { float x = 0, z = 0; bool off = false; };
Foot FootOf(uint8_t* base, uint32_t f) {
  constexpr float kSway = 3.0f, kFar = 40.0f;
  const float x = RdF(base + f + 288), z = RdF(base + f + 296);
  const int i = Slot(base, f);
  const uint32_t m = Rd32(base + f + 112 + 4);
  if (i < 0 || m < 0x10000u || m >= 0xF0000000u) return {x, z};
  const float dx = RdF(base + m + 48) - g_was[i][0], dz = RdF(base + m + 56) - g_was[i][1], d = same::hypot(dx, dz);
  if (!(d > kSway && d < kFar)) return {x, z};
  const float part = 1.0f - kSway / d;
  return {x + dx * part, z + dz * part, true};
}

float DeepMan(uint8_t* base, const Prop& p, const Solid& s, float x, float z, uint32_t f) {
  const Foot o = FootOf(base, f);
  return Deep(p, s, x, z, o.x, RdF(base + f + 292), o.z, kFoot, kBodyHeight);
}

// two pieces' deepest balls (as SYM's: in space)
float DeepPiece(const Prop& p, const Solid& s, float x, float z, const Prop& q, const Solid& t) {
  float most = -1.0e6f;
  for (const SolidBall& a : s.balls)
    for (const SolidBall& b : t.balls) {
      const float level = same::hypot(p.x + a.x + x - (q.x + b.x + t.ox), p.z + a.z + z - (q.z + b.z + t.oz));
      most = std::max(most, a.r + b.r - same::hypot(level, p.y + a.y - (q.y + b.y)));
    }
  return most;
}

void Held(Solid& s, int why, const char* text, uint32_t who = 0) {
  if (s.told <= 0) s.why = 0;  // (each reason once in 300 updates)
  if (s.why >> why & 1) return;
  s.why |= 1 << why, s.told = 300;
  Say(fmt::format("{} is held: {}{}", s.name, text, who ? fmt::format(" ({:x})", who) : ""));
}

// One step of a piece. by: the men who push it, a bit each. False: it stays
bool Step(PPCContext& ctx, uint8_t* base, Solid& s, float dx, float dz, uint32_t by) {
  const Prop* p = Of(s);
  if (!p || !g_floor.done || g_floor.cells < 50) return false;  // (its floor not known: it stays)
  float x = s.ox + dx, z = s.oz + dz;
  // the walls put it aside; twice, for a corner
  for (int k = 0; k < 3; ++k) {
    float ax = 0, az = 0;
    for (const SolidBall& b : s.balls) {
      const float at[3] = {p->x + b.x + x, p->y + b.y - kLift, p->z + b.z + z};
      float c[3] = {at[0], at[1], at[2]};
      if (StageSphere(ctx, base, c, b.r, 4) < 0) return false;
      if (std::fabs(c[0] - at[0]) > std::fabs(ax)) ax = c[0] - at[0];
      if (std::fabs(c[2] - at[2]) > std::fabs(az)) az = c[2] - at[2];
    }
    if (std::fabs(ax) + std::fabs(az) < 0.02f) break;
    if (k == 2) return Held(s, 1, "a wall"), false;
    x += ax, z += az;
  }
  const float gone = same::hypot(x - s.ox, z - s.oz);
  if (gone < 0.005f) return Held(s, 1, "a wall"), false;
  if (gone > kFits) return Held(s, 1, "a wall"), false;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || (by >> i & 1)) continue;
    const float then = DeepMan(base, *p, s, x, z, f);
    if (then > kTouch && then > DeepMan(base, *p, s, s.ox, s.oz, f)) return Held(s, 2 + i, "a man in its way", 1u << i), false;
  }
  for (const Solid& t : Here().solids) {
    const Prop* q = &t == &s ? nullptr : Of(t);
    if (!q) continue;
    const float then = DeepPiece(*p, s, x, z, *q, t);
    if (then > kInto && then > DeepPiece(*p, s, s.ox, s.oz, *q, t)) return Held(s, 10, "another piece"), false;
  }
  if (const uint32_t out = ShutOut(base, &s, x, z))
    if (const uint32_t was = ShutOut(base, nullptr, 0, 0); out & ~was) return Held(s, 11, "it would shut somebody in or a gate off", out & ~was), false;
  if (s.quiet <= 0) Say(fmt::format("{} slides, pushed by {}", s.name, by ? fmt::format("fighters {:x}", by) : "another piece or a weapon"));
  s.ox = x, s.oz = z, s.quiet = 30, s.slid = true;
  return true;
}

// SYM's status word of an act (GetDefStsBit 0x1538f0, run for every number): with +0x178 bit 5 or +0x17A bit 6 nothing moves him (SetCharHan).
// 2011 has the same numbers. Lying (441-490), a hold (800) and the throws are not among them
bool Stays(const FState& st) {
  constexpr uint32_t kStays[][2] = {{100, 189}, {230, 233}, {240, 243}, {256, 257}, {262, 262}, {290, 293}, {580, 639}, {1250, 1299}, {2400, 2599},
                                    {2700, 2999}, {5650, 5849}, {15430, 15430}};
  for (const auto& r : kStays)
    if (st.act >= r[0] && st.act <= r[1]) return true;
  return !st.x && ((st.act >= 3500 && st.act <= 3649) || (st.act >= 3800 && st.act <= 3849));
}

// The balls on his bones (ActionLink 0x2cb4b0): head, chest, hips, toes; along: the ball's way from the bone on the bone's own x
constexpr struct {
  uint32_t part;
  float along, r;
} kBalls[] = {{4, 0.0f, 2.5f}, {2, 0.0f, 2.3f}, {1, 2.0f, 2.5f}, {16, -0.8f, 2.0f}, {20, -0.8f, 2.0f}};
struct Body {
  float hx = 0, hz = 0;         // (his hips)
  std::array<SolidBall, 5> at;  // (r 0: not with him yet)
};

Body BodyOf(uint8_t* base, uint32_t f) {
  Body o;
  const int i = Slot(base, f);
  const float mx = i < 0 ? 0 : RdF(base + f + 288) - g_was[i][0], mz = i < 0 ? 0 : RdF(base + f + 296) - g_was[i][1];
  o.hx = RdF(base + f + 288), o.hz = RdF(base + f + 296);
  if (const uint32_t m = Rd32(base + f + 112 + 4); m >= 0x10000u && m < 0xF0000000u) o.hx = RdF(base + m + 48) + mx, o.hz = RdF(base + m + 56) + mz;
  for (size_t n = 0; n < o.at.size(); ++n) {
    const auto& k = kBalls[n];
    const uint32_t m = Rd32(base + f + 112 + 4 * k.part);
    if (m < 0x10000u || m >= 0xF0000000u) continue;
    const float x = RdF(base + m + 48) + k.along * RdF(base + m) + mx, y = RdF(base + m + 52) + k.along * RdF(base + m + 4),
                z = RdF(base + m + 56) + k.along * RdF(base + m + 8) + mz;
    if (same::hypot(x - o.hx, z - o.hz) < 25.0f) o.at[n] = {x, y, z, k.r};
  }
  return o;
}

bool ByHisBody(const FState& st) {
  return st.paired || Lying(st.pose) || st.pose == Pose::GettingUp || st.pose == Pose::Fall || st.pose == Pose::Hit;
}

// The room's walls: what of the step (gx, gz) would bring any of his balls, or the one under his hips, deeper into one is taken out of it.
// So he slides along a wall and never goes through it, whatever pushes him. (SYM: each ball put out of the walls, the furthest way counts,
// PlaceStandard 0x2c9c10; here he isn't put out, 2011 does that itself: only not in)
void AtWalls(PPCContext& ctx, uint8_t* base, uint32_t f, float& gx, float& gz) {
  const Body o = BodyOf(base, f);
  const float floor = RdF(base + f + 292);
  std::array<SolidBall, 6> balls;
  balls[0] = {o.hx, floor, o.hz, kFoot};
  std::copy(o.at.begin(), o.at.end(), balls.begin() + 1);
  for (int k = 0; k < 4; ++k) {
    bool deeper = false;
    for (const SolidBall& b : balls) {
      if (b.r <= 0) continue;
      const float at[3] = {b.x + gx, std::min(b.y, floor - b.r - kLift), b.z + gz};
      float c[3] = {at[0], at[1], at[2]};
      if (StageSphere(ctx, base, c, b.r, 4) < 0) return void(gx = gz = 0);
      const float ex = c[0] - at[0], ez = c[2] - at[2], e = same::hypot(ex, ez);
      if (e < 0.01f) continue;
      const float in = (gx * ex + gz * ez) / e;
      if (in > -0.001f) continue;
      gx -= in * ex / e, gz -= in * ez / e, deeper = true;
    }
    if (!deeper) return;
  }
  gx = gz = 0;  // (a corner)
}

// He and the one he is in a move with, together (SetLocTrn)
void Shove(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st, float gx, float gz) {
  const uint32_t with = st.paired ? st.partner : 0;
  if (ByHisBody(st) || FootOf(base, f).off)
    for (int k = 0; k < 2; ++k)
      for (const uint32_t m : {f, with})
        if (m) AtWalls(ctx, base, m, gx, gz);
  for (const uint32_t m : {f, with})
    if (m) MoveMan(base, m, RdF(base + m + 288) + gx, RdF(base + m + 296) + gz);
}

void PutOut(PPCContext& ctx, uint8_t* base, const Prop& p, const Solid& s, uint32_t f, int i) {
  const FState& st = State(i);
  for (const SolidBall& b : s.balls) {
    const float y = RdF(base + f + 292);
    const Foot o = FootOf(base, f);
    const bool soft = o.off && ByHisBody(st);  // (thrown or in a move: a tenth, as his other balls, and not in an act that stays)
    if (soft && Stays(st)) return;
    if (y < p.y + b.y - b.r - 1.0f || y - kBodyHeight > p.y + b.y + b.r) continue;
    const float dx = o.x - (p.x + b.x + s.ox), dz = o.z - (p.z + b.z + s.oz), d = same::hypot(dx, dz), over = b.r + kFoot - d,
                by = soft ? std::min(over / 10, kMost) : over;
    if (over <= 0 || d < 0.01f) continue;
    Shove(ctx, base, f, st, dx / d * by, dz / d * by);
    if (g_log) REXLOG_INFO("sym: {} pushes fighter {} by {:.1f}{}", s.name, i, by, o.off ? " (his hips, off his place)" : "");
  }
}

// How deep his body is in the piece, for the log: a line as it gets in, at 90 and 300 updates, and as it is out for 5
struct Inside { int t = 0, out = 0; float most = 0; };
std::array<std::array<Inside, 8>, 16> g_inside;

void Note(const uint8_t* base, const Solid& s, size_t k, int i, float deep, const Body& o, uint32_t act) {
  if (k >= g_inside.size()) return;
  Inside& n = g_inside[k][size_t(i)];
  if (!n.t && deep <= 0.3f) return;
  const auto where = [&] {
    const Floor& g = g_floor;
    const int mx = int((o.hx - g.x) / kCell), mz = int((o.hz - g.z) / kCell);
    bool on = false;
    for (int z = std::max(0, mz - 3); z <= std::min(kSide - 1, mz + 4); ++z)
      for (int x = std::max(0, mx - 3); x <= std::min(kSide - 1, mx + 4); ++x)
        on |= g.free[size_t(z * kSide + x)] == 1 && same::hypot(g.x + kCell * float(x) - o.hx, g.z + kCell * float(z) - o.hz) <= 3.5f;
    return fmt::format("hips at ({:.1f} {:.1f}), {}", o.hx, o.hz, on ? "inside the room" : "THROUGH THE WALL");
  };
  if (!n.t++) Say(fmt::format("{}: fighter {}'s body is {:.1f} in it, act {}, {}", s.name, i, deep, act, where()));
  n.most = std::max(n.most, deep);
  n.out = deep <= 0.3f ? n.out + 1 : 0;
  if (n.out >= 5) {
    Say(fmt::format("{}: fighter {}'s body is out of it after {} updates, {:.1f} at most, {}", s.name, i, n.t - n.out, n.most, where()));
    n = {};
  } else if (n.t == 90 || n.t == 300) {
    Say(fmt::format("{}: fighter {}'s body is STILL {:.1f} in it after {} updates, act {}, {}", s.name, i, deep, n.t, act, where()));
  }
}

// The balls on his bones push as SYM's do. His place alone lay outside the sofa and his chest in it (m9_slidewin2, update 2515: the head 8.5
// from his place)
void Limbs(PPCContext& ctx, uint8_t* base, const Prop& p, Solid& s, size_t n, uint32_t f, int i) {
  const FState& st = State(i);
  const Body o = BodyOf(base, f);
  // (the way: from his hips to the piece's place. SYM's: from his place, which a throw leaves behind here, 15 off)
  const float wx = p.x + s.ox - o.hx, wz = p.z + s.oz - o.hz, d = same::hypot(wx, wz);
  float by = 0, deep = 0;  // (by: how far each of the two has gone so far)
  if (ByHisBody(st) && d >= 0.01f && d <= 60.0f)
    for (const SolidBall& k : o.at)
      for (const SolidBall& b : s.balls) {
        if (k.r <= 0) continue;
        const float level = same::hypot(p.x + b.x + s.ox - k.x + 2 * by * wx / d, p.z + b.z + s.oz - k.z + 2 * by * wz / d);
        const float over = k.r + b.r - same::hypot(level, p.y + b.y - k.y);
        if (over > 0) by += over / 10, deep = std::max(deep, over);
      }
  Note(base, s, n, i, deep, o, st.act);
  if (by < 0.005f) return;
  by = std::min(by, kMost);
  const int other = st.paired && st.partner ? Slot(base, st.partner) : -1;
  Step(ctx, base, s, wx / d * by, wz / d * by, 1u << i | (other >= 0 ? 1u << other : 0));
  if (Stays(st)) return;
  Shove(ctx, base, f, st, -wx / d * by, -wz / d * by);
  if (g_log) REXLOG_INFO("sym: {} pushes fighter {}'s body by {:.2f}", s.name, i, by);
}

// The loose weapons: a tenth each, as SYM's. One in flight pushes the piece and flies on (its way is 2011's)
void Weapons(PPCContext& ctx, uint8_t* base, const Prop& p, Solid& s) {
  for (uint32_t k = 0; k < 72; ++k) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
    if (!w || Rd32(base + w + 96) || HeldWeapon(base, k)) continue;
    const float wx = RdF(base + w + 288), wy = RdF(base + w + 292), wz = RdF(base + w + 296);
    if (std::fabs(wy - p.y) > 20.0f) continue;  // (put away)
    const float over = Deep(p, s, s.ox, s.oz, wx, wy, wz, kWeapon, 2.0f);
    if (over <= kTouch) continue;
    const float dx = wx - (p.x + s.ox), dz = wz - (p.z + s.oz), d = same::hypot(dx, dz);
    if (d < 0.01f) continue;
    const float step = std::min(over / 10, kMost);
    Step(ctx, base, s, -dx / d * step, -dz / d * step, 0);
    const uint32_t act = Rd32(base + w + 212);
    // (lying, or landing: SYM asks for no act. 2011's own kendo stick lies in 15305, its physics' act: it can't be moved by its place, so it stays
    // where it is and the piece goes the whole way. m8_slide, update 2290: 5.5)
    if (act != 15000 && act != 15010 && act != 15170) continue;
    const float to[3] = {wx + dx / d * step, wy, wz + dz / d * step};
    float c[3] = {to[0], wy - kWeapon - kLift, to[2]};
    if (StageSphere(ctx, base, c, kWeapon, 1) == 0) PlaceObject(base, w, to[0], to[1], to[2]);
  }
}

}  // namespace

void UpdateFurniture(PPCContext& ctx, uint8_t* base) {
  Floor& g = g_floor;
  // (every visit and every match begins anew: Fresh has put the places back, SetUp the drawn records)
  if (g.room != RoomNo() || Cur().set_up_frames < g.seen) {
    g = {};
    g.room = RoomNo();
    g_inside = {};
    for (Solid& s : Here().solids) s.ox = s.oz = 0, s.why = s.quiet = s.told = 0, s.slid = false;
  }
  g.seen = Cur().set_up_frames;
  auto& all = Here().solids;
  if (all.empty()) return;
  if (!g.done && g.seen >= 30) Search(ctx, base);
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i)) g_was[i][0] = RdF(base + f + 288), g_was[i][1] = RdF(base + f + 296);
  for (Solid& s : all) {
    const Prop* p = Of(s);
    if (!p) continue;
    if (s.told > 0) --s.told;
    if (s.quiet > 0 && --s.quiet == 0) Say(fmt::format("{} stands at ({:.1f} {:.1f}), ({:.1f} {:.1f}) off its place", s.name, p->x + s.ox, p->z + s.oz, s.ox, s.oz));
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i);
      if (!f || OurAct(base, f)) continue;
      if (const float over = DeepMan(base, *p, s, s.ox, s.oz, f); over > kTouch) {
        const Foot o = FootOf(base, f);
        const float dx = o.x - (p->x + s.ox), dz = o.z - (p->z + s.oz), d = same::hypot(dx, dz);
        const int with = State(i).paired && State(i).partner ? Slot(base, State(i).partner) : -1;
        const float step = std::min(over / 2, kMost);
        if (d > 0.01f) Step(ctx, base, s, -dx / d * step, -dz / d * step, 1u << i | (with >= 0 ? 1u << with : 0));
      }
      PutOut(ctx, base, *p, s, f, i);
      Limbs(ctx, base, *p, s, size_t(&s - all.data()), f, i);
    }
  }
  for (size_t a = 0; a < all.size(); ++a)
    for (size_t b = a + 1; b < all.size(); ++b) {
      const Prop *p = Of(all[a]), *q = Of(all[b]);
      if (!p || !q) continue;
      const float over = DeepPiece(*p, all[a], all[a].ox, all[a].oz, *q, all[b]);
      const float dx = q->x + all[b].ox - (p->x + all[a].ox), dz = q->z + all[b].oz - (p->z + all[a].oz), d = same::hypot(dx, dz);
      if (over <= kTouch || d < 0.01f) continue;
      const float step = std::min(over / 2, kMost);
      Step(ctx, base, all[b], dx / d * step, dz / d * step, 0);
      Step(ctx, base, all[a], -dx / d * step, -dz / d * step, 0);
    }
  for (Solid& s : all)
    if (const Prop* p = Of(s)) {
      Weapons(ctx, base, *p, s);
      if (!s.slid) continue;
      s.slid = false;
      for (int rec : p->recs) MoveRec(ctx, base, rec, p->x + s.ox, p->y, p->z + s.oz, 0, p->Drawn(), 0);
    }
}

bool StaysPut(const FState& st) { return Stays(st); }

void SumFurniture(Sum& objects) {
  if (Here().solids.empty()) return;
  objects.All(g_floor.done, g_floor.cells, uint32_t(g_floor.next));
  for (const Solid& s : Here().solids) objects.All(s.ox, s.oz);
}

}  // namespace svr2011::sym
