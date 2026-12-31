// WWE SmackDown vs. Raw 2011 - a weapon mod's turn and place by its state (see weapon_pose.h).
#include "weapon_pose.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"
#include "weapon_mods.h"

REX_EXTERN(sub_821510B0);  // (the motion component at r3 = an object's +1120)

namespace svr2011 {
namespace {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::WrF;

// Not for the players until it has been seen right: true turns it on for everybody.
constexpr bool kForAll = true;  // (on as experimental since 31 Dec, the user's word: not tested in a match)
bool On() {
  static const bool on = kForAll || [] {
    const char* v = std::getenv("SVR2011_TEST_WEAPON_POSE");
    return v && *v == '1';
  }();
  return on;
}

constexpr uint32_t kMatchFrames = 0x82E3CD0C, kWeapons = 0x82DE0220;
constexpr int kMostBones = 16;
enum State { kFloor, kPickup, kHold, kWalk, kRun, kSwing, kThrow, kSetup };
constexpr const char* kNames[kWeaponStates] = {"floor", "pickup", "hold", "walk", "run", "swing", "throw", "setup"};

// A turn as a quaternion (w, x, y, z) and a move in the model's units.
struct Place {
  float q[4] = {1, 0, 0, 0}, t[3] = {};
  bool None() const { return q[0] > 0.9999999f && t[0] == 0 && t[1] == 0 && t[2] == 0; }
};

// (weapon_hold.cpp: R = Rz Ry Rx, the move in cm)
Place Of(const WeaponPose& p) {
  constexpr float d = 3.14159265f / 360.0f;
  const float cx = std::cos(p.turn[0] * d), sx = std::sin(p.turn[0] * d), cy = std::cos(p.turn[1] * d), sy = std::sin(p.turn[1] * d),
              cz = std::cos(p.turn[2] * d), sz = std::sin(p.turn[2] * d);
  Place o;
  o.q[0] = cz * cy * cx + sz * sy * sx, o.q[1] = cz * cy * sx - sz * sy * cx, o.q[2] = cz * sy * cx + sz * cy * sx, o.q[3] = sz * cy * cx - cz * sy * sx;
  for (int k = 0; k < 3; ++k) o.t[k] = p.move[k] / 10.0f;
  return o;
}

Place Between(const Place& a, const Place& b, float s) {
  Place o;
  float dot = 0;
  for (int k = 0; k < 4; ++k) dot += a.q[k] * b.q[k];
  const float sign = dot < 0 ? -1.0f : 1.0f;  // (the short way round)
  dot = std::min(1.0f, dot * sign);
  float wa = 1.0f - s, wb = s;
  if (dot < 0.9995f) {
    const float angle = std::acos(dot), sin = std::sin(angle);
    wa = std::sin((1.0f - s) * angle) / sin, wb = std::sin(s * angle) / sin;
  }
  float len = 0;
  for (int k = 0; k < 4; ++k) o.q[k] = wa * a.q[k] + wb * sign * b.q[k], len += o.q[k] * o.q[k];
  len = std::sqrt(len);
  for (int k = 0; k < 4; ++k) o.q[k] = len > 1e-6f ? o.q[k] / len : float(k == 0);
  for (int k = 0; k < 3; ++k) o.t[k] = a.t[k] + (b.t[k] - a.t[k]) * s;
  return o;
}

// One for each of the match's weapons, by its slot: two of a kind, in two men's hands, each have their own.
struct Seen {
  uint32_t weapon = 0, id = 0;
  int state = -1;
  Place from, to;
  uint32_t since = 0;         // the update the state came with
  uint32_t frame = 0, moved = 0;  // its holder: the update he was last looked at, and last seen to move
  uint32_t holder = 0;
  float at[2] = {};
};
std::array<Seen, 72> g_seen;
uint32_t g_frame = 0;
int g_told = 0;

bool Moves(const uint8_t* base, Seen& s, uint32_t holder, uint32_t frame) {
  const float now[2] = {RdF(base + holder + 288), RdF(base + holder + 296)};
  if (holder != s.holder) s.holder = holder, s.frame = frame, s.moved = 0, s.at[0] = now[0], s.at[1] = now[1];
  if (frame != s.frame) {
    const float dx = now[0] - s.at[0], dz = now[1] - s.at[1], updates = float(frame - s.frame);
    if (dx * dx + dz * dz > 0.02f * 0.02f * updates * updates) s.moved = frame;
    s.frame = frame, s.at[0] = now[0], s.at[1] = now[1];
  }
  return s.moved && frame - s.moved < 8;  // (a step's still moment is still a walk)
}

int StateOf(const uint8_t* base, uint32_t weapon, Seen& s, uint32_t frame) {
  const uint32_t act = Rd32(base + weapon + 212) & 0x7FFF, holder = Rd32(base + weapon + 96);
  if (!holder || Rd32(base + holder + 1828) != Rd32(base + weapon + 1152)) {
    s.holder = 0;
    if (act == 15010 || act == 15300) return kSetup;
    if (act == 15160 || act == 15305 || (act >= 15900 && act <= 15931)) return kThrow;
    return kFloor;
  }
  const uint32_t his = Rd32(base + holder + 212) & 0x7FFF;
  const bool moves = Moves(base, s, holder, frame);
  if (his == 15080 || his == 15085) return kPickup;
  if (his == 15090 || his == 15100) return kThrow;
  if ((his >= 15110 && his <= 15299) || (his >= 15550 && his <= 15599)) return kSwing;
  return !moves ? kHold : base[holder + 1286] ? kRun : kWalk;
}

// How it is drawn now; false: as it is.
bool Shown(const uint8_t* base, uint32_t weapon, Place* out) {
  const uint32_t id = Rd32(base + weapon + 80), slot = Rd32(base + weapon + 1152), frame = Rd32(base + kMatchFrames);
  const WeaponMod* m = slot < g_seen.size() && Rd32(base + kWeapons + 4 * slot) == weapon ? PosedWeapon(id) : nullptr;
  if (!m) return false;
  if (frame < g_frame) g_seen.fill({});  // (a new match, a restart)
  g_frame = frame;
  Seen& s = g_seen[slot];
  const bool fresh = s.weapon != weapon || s.id != id;
  if (fresh) s = Seen{}, s.weapon = weapon, s.id = id;
  const int state = StateOf(base, weapon, s, frame);
  const float blend = float(m->pose_blend);
  auto now = [&] {
    const float part = blend > 0 ? std::min(1.0f, float(frame - s.since) / blend) : 1.0f;
    return part >= 1.0f ? s.to : Between(s.from, s.to, part * part * (3.0f - 2.0f * part));
  };
  if (state != s.state) {
    const Place to = Of(m->pose[size_t(state)]);
    s.from = fresh ? to : now();  // (first seen: there at once)
    s.to = to, s.since = frame, s.state = state;
    // (with the acts it was told by, the weapon's and its holder's: a number this table doesn't know shows here)
    if (++g_told <= 600)
      REXLOG_INFO("[svr2011] weapon pose: {} (weapon {}, slot {}) is in '{}' at update {}: its act {}, type {}, holder's act {}", m->folder, id, slot, kNames[state], frame,
                  Rd32(base + weapon + 212) & 0x7FFF, Rd32(base + weapon + 1156), s.holder ? int(Rd32(base + s.holder + 212) & 0x7FFF) : -1);
  }
  *out = now();
  return !out->None();
}

// 4 x 4 as the game keeps a bone: rows the axes, the fourth its place; a point goes x A + p.
struct Mat {
  float a[3][3], p[3];
};
Mat Read(const uint8_t* at) {
  Mat m;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) m.a[r][c] = RdF(at + 16 * r + 4 * c);
  for (int c = 0; c < 3; ++c) m.p[c] = RdF(at + 48 + 4 * c);
  return m;
}
void Write(uint8_t* at, const Mat& m) {
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) WrF(at + 16 * r + 4 * c, m.a[r][c]);
  for (int c = 0; c < 3; ++c) WrF(at + 48 + 4 * c, m.p[c]);
}
// (first one, then two)
Mat Mul(const Mat& one, const Mat& two) {
  Mat o{};
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      for (int k = 0; k < 3; ++k) o.a[r][c] += one.a[r][k] * two.a[k][c];
  for (int c = 0; c < 3; ++c) {
    o.p[c] = two.p[c];
    for (int k = 0; k < 3; ++k) o.p[c] += one.p[k] * two.a[k][c];
  }
  return o;
}
bool Inverse(const Mat& m, Mat* out) {
  const auto& a = m.a;
  const float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                    a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
  if (!std::isfinite(det) || std::fabs(det) < 1e-9f) return false;
  Mat o;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) {
      const int r1 = (c + 1) % 3, r2 = (c + 2) % 3, c1 = (r + 1) % 3, c2 = (r + 2) % 3;
      o.a[r][c] = (a[r1][c1] * a[r2][c2] - a[r1][c2] * a[r2][c1]) / det;
    }
  for (int c = 0; c < 3; ++c) o.p[c] = -(m.p[0] * o.a[0][c] + m.p[1] * o.a[1][c] + m.p[2] * o.a[2][c]);
  *out = o;
  return true;
}
// The model's own turn and move as such a matrix: the hold's R works on a column, so its rows here are R's columns.
Mat Local(const Place& s) {
  const float w = s.q[0], x = s.q[1], y = s.q[2], z = s.q[3];
  const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
                         {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
                         {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
  Mat m;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) m.a[i][j] = r[j][i];
  for (int k = 0; k < 3; ++k) m.p[k] = s.t[k];
  return m;
}

}  // namespace

// A weapon's draw copies its own matrices, one a bone, from its motion component's +64 and +68 into the model it shares with the others of
// its kind [C asm sub_821CFE58, doorscene.cpp Bent]. Bone 0 is the model's root, which the motions place: turned in its own space, and every
// other bone with it as one stiff thing (each bone x root^-1 x the turn x root). Set back as the draw ends: the match never sees it.
WeaponPosed::WeaponPosed(PPCContext& ctx, uint8_t* base, uint32_t weapon) {
  Place shown;
  if (!weapon || !On() || !Shown(base, weapon, &shown)) return;
  const uint32_t model = Rd32(base + weapon + 84);
  if (!model) return;
  const auto saved = ctx;
  ctx.r3.u64 = weapon + 1120;
  sub_821510B0(ctx, base);
  const uint32_t body = ctx.r3.u32;
  ctx.r3.u64 = model;
  ctx.ctr.u64 = Rd32(base + Rd32(base + model) + 8);  // (how many bones, as the draw asks)
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  const int bones = ctx.r3.s32;
  ctx = saved;
  if (!body || bones < 1 || bones > kMostBones) return;
  bytes_ = 64u * uint32_t(bones);
  const Mat local = Local(shown);
  for (int k = 0; k < 2; ++k) {
    const uint32_t all = Rd32(base + body + 64 + 4 * k);
    Mat back;
    // (one list for both, or two that share bytes: turned once - a second time would turn it twice, and its copy would put the turned one back)
    if (k && at_[0] && all + bytes_ > uint32_t(at_[0] - base) && all < uint32_t(at_[0] - base) + bytes_) continue;
    if (!all || !Inverse(Read(base + all), &back)) continue;
    const Mat turn = Mul(Mul(back, local), Read(base + all));
    at_[k] = base + all;
    std::memcpy(was_[k], at_[k], bytes_);
    for (int b = 0; b < bones; ++b) Write(at_[k] + 64 * b, Mul(Read(at_[k] + 64 * b), turn));
  }
}

WeaponPosed::~WeaponPosed() {
  for (int k = 1; k >= 0; --k)  // (the other way round)
    if (at_[k]) std::memcpy(at_[k], was_[k], bytes_);
}

}  // namespace svr2011
