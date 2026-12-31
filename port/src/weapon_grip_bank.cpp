// WWE SmackDown vs. Raw 2011 - see weapon_grip_bank.h.
//
// A motion key is id << 16 | x << 8 | y: x the weapon's type, y 0 the person (or a weapon alone), 1 the weapon - or the
// victim of a two-person motion, whose weapon is 2 -, 10 and up pieces, effects, cameras. A weapon track is the weapon's
// place (root, 0.01 units) and turn (bone 0) in the parent's frame, so another weapon is held right in it with one fixed
// step C between the two models: W' = W x C.
//   21 baseball bat   the kendo stick's set (44): its handle lies along z, the bat's along x
//   58 dumbbell       the set of 63 (held in one hand, the weapon still in it), put at 58's own hold (15020)
//   37 extinguisher   its own set (backstage matches load it, Extreme Rules doesn't)
//   58, 37            a motion their set lacks (the pull from under the ring 15481, the throws): 44's, at their own hold
//   41 tire           the chair's weapon tracks (3) moved so both hands are on the rubber; the bodies stay the chair's
// The game turns each angle on its own between two keys, so a turned track is written with a key every frame.
// The result has to be the same bytes on every device (online): places to 1/64 of a unit, angles whole numbers before
// anything is chosen by them.

#include "weapon_grip_bank.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

// (no fused multiply-adds: ARM and x64 round alike)
#pragma STDC FP_CONTRACT OFF

namespace svr2011 {
namespace {

using svrfmt::Bytes;
using svrfmt::Le16;
using svrfmt::Le32;

constexpr double kTurn = 3.14159265358979323846 / 32768.0;
// Where the tire lies in the chair's place (model units, 10 cm; roots are in 1/100 of one): the hands, 5.6 apart on the
// chair's frame, are then on two sides of its rubber (outer radius 4.36).
constexpr double kTireX = -45, kTireY = 0, kTireZ = 300;
constexpr size_t kHead = 0x110, kTable = 0x114, kRow = 16;

struct Mat {  // (rows; a point is a column)
  double r[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  double t[3] = {0, 0, 0};
};
Mat operator*(const Mat& a, const Mat& b) {
  Mat m;
  for (int i = 0; i < 3; ++i) {
    m.t[i] = a.t[i];
    for (int j = 0; j < 3; ++j) {
      m.r[i][j] = 0;
      for (int k = 0; k < 3; ++k) m.r[i][j] += a.r[i][k] * b.r[k][j];
      m.t[i] += a.r[i][j] * b.t[j];
    }
  }
  return m;
}
Mat Inverse(const Mat& a) {
  Mat m;
  for (int i = 0; i < 3; ++i) {
    m.t[i] = 0;
    for (int j = 0; j < 3; ++j) m.r[i][j] = a.r[j][i], m.t[i] -= a.r[j][i] * a.t[j];
  }
  return m;
}
using Vec = std::array<double, 3>;
Mat Pose(const Vec& root, const Vec& turn) {  // Rz Ry Rx
  const double cx = std::cos(turn[0] * kTurn), sx = std::sin(turn[0] * kTurn), cy = std::cos(turn[1] * kTurn),
               sy = std::sin(turn[1] * kTurn), cz = std::cos(turn[2] * kTurn), sz = std::sin(turn[2] * kTurn);
  Mat m;
  m.r[0][0] = cz * cy, m.r[0][1] = cz * sy * sx - sz * cx, m.r[0][2] = cz * sy * cx + sz * sx;
  m.r[1][0] = sz * cy, m.r[1][1] = sz * sy * sx + cz * cx, m.r[1][2] = sz * sy * cx - cz * sx;
  m.r[2][0] = -sy, m.r[2][1] = cy * sx, m.r[2][2] = cy * cx;
  for (int i = 0; i < 3; ++i) m.t[i] = root[i];
  return m;
}

// ---- a weapon track
struct Key { double at; Vec v; };
using Channel = std::vector<Key>;
struct Track {
  Channel root, turn;               // (values over time, in frames)
  std::map<uint32_t, Bytes> events;  // frame -> its event block as in the file (length byte included)
};
Vec At(const Channel& c, double f) {
  if (f <= c.front().at) return c.front().v;
  for (size_t i = 1; i < c.size(); ++i)
    if (f < c[i].at) {
      const double k = (f - c[i - 1].at) / (c[i].at - c[i - 1].at);
      Vec v;
      for (int a = 0; a < 3; ++a) v[a] = c[i - 1].v[a] + (c[i].v[a] - c[i - 1].v[a]) * k;
      return v;
    }
  return c.back().v;
}
// The first key is where the track starts; a later one with count n is reached n + 1 frames after its own.
void Put(Channel& c, uint32_t frame, int count, Vec v, bool turn) {
  if (c.empty()) {
    c.push_back({0, v});
    return;
  }
  const Vec last = At(c, frame);
  while (!c.empty() && c.back().at > frame) c.pop_back();  // (a key before the last was reached: from where it is)
  c.push_back({double(frame), last});
  if (turn)
    for (int a = 0; a < 3; ++a) {
      double d = std::fmod(v[a] - last[a], 65536.0);
      if (d >= 32768) d -= 65536;
      if (d < -32768) d += 65536;
      v[a] = last[a] + d;
    }
  c.push_back({double(frame + count + 1), v});
}

// Reads one motion as a weapon's: every bone there has all three angles (6 bytes; a person's neck, hands ... have fewer),
// and its records then end where they should. False: a person's track, a camera, an empty one.
bool ReadTrack(const Bytes& d, uint32_t frames, Track& out) {
  uint32_t frame = 0;
  size_t p = 0;
  auto f32 = [](const uint8_t* q) { return double(svrfmt::LeF(q)); };
  auto s16 = [](const uint8_t* q) { return double(int16_t(Le16(q))); };
  while (p < d.size() && frame < frames) {
    size_t size = d[p++];
    if (size < 0x60) {
      frame += uint32_t(size);
      continue;
    }
    if (size == 0x60) {
      if (p + 2 > d.size()) return false;
      size = Le16(&d[p]), p += 2;
    } else {
      size -= 0x60;
    }
    if (p + size > d.size()) return false;
    const uint8_t *q = d.data() + p, *end = q + size;
    p += size;
    if (size && *q & 0x80) {
      const size_t n = 1 + (*q & 0x7F);
      if (n > size) return false;
      out.events[frame] = Bytes(q, q + n);
      q += n;
    }
    while (q < end) {
      const uint8_t op = *q;
      const size_t left = size_t(end - q);
      if (op == 0x7F) {
        if (left < 14) return false;
        Put(out.root, frame, q[1], {f32(q + 2), f32(q + 6), f32(q + 10)}, false);
        q += 14;
      } else if (op == 0x7A) {
        if (left < 17) return false;
        const uint32_t mask = q[14] | q[15] << 8 | q[16] << 16;
        size_t bones = 0;
        for (uint32_t m = mask; m; m &= m - 1) ++bones;
        if (left < 17 + 6 * bones) return false;
        Put(out.root, frame, q[1], {f32(q + 2), f32(q + 6), f32(q + 10)}, false);
        if (mask & 1) Put(out.turn, frame, q[1], {s16(q + 17), s16(q + 19), s16(q + 21)}, true);
        q += 17 + 6 * bones;
      } else if (op < 25) {
        if (left < 8) return false;
        if (op == 0) Put(out.turn, frame, q[1], {s16(q + 2), s16(q + 4), s16(q + 6)}, true);
        q += 8;  // (the other bones of a weapon stay as the model has them)
      } else {
        return false;
      }
    }
    ++frame;
  }
  return !out.root.empty() && !out.turn.empty();
}

using Turn = std::array<int64_t, 3>;
struct Placed {
  std::array<int64_t, 3> root;  // (1/64 units)
  Turn turn;
  int pole = 0;  // y at +90 / -90 degrees: +1 / -1 (x and z turn about one axis: only their sum counts)
};
Placed Quantized(const Mat& m) {
  Placed o;
  for (int a = 0; a < 3; ++a) o.root[a] = std::llround(m.t[a] * 64);
  const double s = std::clamp(-m.r[2][0], -1.0, 1.0);
  double x, z;
  if (std::abs(s) > 0.999999) {
    o.pole = s > 0 ? 1 : -1;
    x = 0, z = std::atan2(-m.r[0][1], m.r[1][1]);
    o.turn[1] = o.pole * 16384;
  } else {
    x = std::atan2(m.r[2][1], m.r[2][2]), z = std::atan2(m.r[1][0], m.r[0][0]);
    o.turn[1] = std::llround(std::asin(s) / kTurn);
  }
  o.turn[0] = std::llround(x / kTurn), o.turn[2] = std::llround(z / kTurn);
  return o;
}
int64_t Step(int64_t to, int64_t from) {  // the short way round, -32768..32767
  return ((to - from + 32768) % 65536 + 65536) % 65536 - 32768;
}
// The same turn written so that it's reached from `last` with the least turning (two ways to write each).
Turn Nearest(const Placed& p, const Turn& last) {
  Turn best{};
  int64_t least = -1;
  Turn ways[2] = {p.turn, {p.turn[0] + 32768, 32768 - p.turn[1], p.turn[2] + 32768}};
  if (p.pole)  // (x as it was, z the rest)
    ways[0][0] = last[0], ways[0][2] = p.turn[2] + p.pole * last[0], ways[1] = ways[0];
  for (const Turn& w : ways) {
    int64_t sum = 0;
    Turn t;
    for (int a = 0; a < 3; ++a) {
      const int64_t d = Step(w[a], last[a]);
      t[a] = last[a] + d, sum += std::abs(d);
    }
    if (least < 0 || sum < least) best = t, least = sum;
  }
  return best;
}

// The track with every pose W -> W x c, a key a frame where it moves.
Bytes Moved(const Track& t, uint32_t frames, const Mat& c) {
  std::vector<Placed> k;
  for (uint32_t f = 0; f <= frames; ++f) k.push_back(Quantized(Pose(At(t.root, f), At(t.turn, f)) * c));
  Turn last = k[0].turn;
  if (k[0].pole)  // (a start at the pole: x as the first pose off it has it)
    for (const Placed& n : k)
      if (!n.pole) {
        last[0] = n.turn[0];
        break;
      }
  for (Placed& n : k) n.turn = last = Nearest(n, last), n.pole = 0;

  Bytes out;
  uint32_t written = 0;  // frames
  for (uint32_t f = 0; f < frames; ++f) {
    Bytes r;
    if (const auto e = t.events.find(f); e != t.events.end()) r = e->second;
    const Placed &from = k[f], &to = f ? k[f + 1] : k[0];
    if (!f || to.root != from.root) {
      r.push_back(0x7F), r.push_back(0);
      for (int a = 0; a < 3; ++a) {
        const float v = float(double(to.root[a]) / 64.0);
        uint32_t u;
        std::memcpy(&u, &v, 4);
        svrfmt::AppLe32(r, u);
      }
    }
    if (!f || to.turn != from.turn) {
      r.push_back(0), r.push_back(0);
      for (int a = 0; a < 3; ++a) {
        const uint16_t v = uint16_t(to.turn[a]);
        r.push_back(uint8_t(v)), r.push_back(uint8_t(v >> 8));
      }
    }
    if (r.empty()) continue;
    for (uint32_t gap = f - written; gap;) {
      const uint32_t n = std::min(gap, 0x5Fu);
      out.push_back(uint8_t(n)), gap -= n;
    }
    if (r.size() > 0x9F)
      out.push_back(0x60), out.push_back(uint8_t(r.size())), out.push_back(uint8_t(r.size() >> 8));
    else
      out.push_back(uint8_t(0x60 + r.size()));
    svrfmt::App(out, r);
    written = f + 1;
  }
  for (uint32_t gap = frames - written; gap;) {
    const uint32_t n = std::min(gap, 0x5Fu);
    out.push_back(uint8_t(n)), gap -= n;
  }
  return out;
}

// ---- a bank
struct Motion {
  uint32_t frames = 0, rt = 0;
  Bytes data;
};
using Set = std::map<uint32_t, Motion>;  // id << 8 | y -> its track

bool ReadSet(const Bytes& b, int type, Set& out) {
  if (b.size() < kTable || std::memcmp(b.data(), "YMKs", 4)) return false;
  const uint32_t n = Le32(&b[kHead]);
  if (!n || n > 4096 || kTable + n * kRow > b.size()) return false;
  const size_t base = kTable + n * kRow, size = b.size() - base;
  std::vector<uint32_t> at;
  for (uint32_t i = 0; i < n; ++i) at.push_back(Le32(&b[kTable + i * kRow + 4]));
  std::sort(at.begin(), at.end());
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* r = &b[kTable + i * kRow];
    const uint32_t key = Le32(r), from = Le32(r + 4);
    if (int(key >> 8 & 0xFF) != type) continue;
    if (from >= size) continue;  // (an empty one: the table has a few past the end)
    const auto next = std::upper_bound(at.begin(), at.end(), from);
    const size_t to = next == at.end() ? size : std::min<size_t>(*next, size);
    Motion m;
    m.frames = Le32(r + 8), m.rt = Le32(r + 12);
    if (!m.frames || m.frames > 4096) return false;
    m.data.assign(b.begin() + std::ptrdiff_t(base + from), b.begin() + std::ptrdiff_t(base + to));
    out[(key >> 16) << 8 | (key & 0xFF)] = std::move(m);
  }
  return !out.empty();
}

}  // namespace

bool BuildGripBank(const std::map<int, Bytes>& banks, Bytes& out, std::string* why) {
  auto fail = [&](const std::string& s) {
    if (why) *why = s;
    return false;
  };
  std::map<int, Set> sets;
  for (int type : {kGripChair, kGripExtinguisher, kGripKendo, kGripDumbbell, kGripSmall}) {
    const auto b = banks.find(type);
    if (b == banks.end() || !ReadSet(b->second, type, sets[type])) return fail("no motions of type " + std::to_string(type));
    if (std::memcmp(b->second.data(), banks.begin()->second.data(), kHead)) return fail("banks with different heads");
  }
  std::map<int, Mat> hold;  // the weapon in the right hand (15020)
  for (int type : {kGripExtinguisher, kGripKendo, kGripDumbbell, kGripSmall}) {
    const auto m = sets[type].find(15020 << 8 | 1);
    Track t;
    if (m == sets[type].end() || !ReadTrack(m->second.data, m->second.frames, t))
      return fail("no hold of type " + std::to_string(type));
    hold[type] = Pose(t.root.front().v, t.turn.front().v);
  }

  std::map<uint32_t, Motion> all;  // by key
  auto add = [&](int type, int from, const Mat* c, bool only_weapon, bool only_missing) {
    std::set<uint32_t> have;
    if (only_missing)
      for (const auto& [k, m] : all)
        if (int(k >> 8 & 0xFF) == type) have.insert(k >> 16);
    for (const auto& [k, m] : sets[from]) {
      const uint32_t id = k >> 8, y = k & 0xFF;
      if (have.count(id)) continue;
      // (lying on the mat: the chair's as ever. The game lifts a weapon onto the floor by its place, and refuses the
      // pick-up of one whose place is some 2 off the mat - the dumbbell's would be 6.8 and the tire's 2.2, 1.8 as is)
      if (id == 15010 && (type == kGripDumbbell || type == kGripTire)) continue;
      Track t;
      const bool weapon = y <= 2 && ReadTrack(m.data, m.frames, t);
      if (only_weapon && !weapon) continue;
      if (type != from && y == 10 && id == 15170) continue;  // (the kendo stick's broken-off piece)
      Motion n = m;
      if (weapon && c) n.data = Moved(t, m.frames, *c);
      all[id << 16 | uint32_t(type) << 8 | y] = std::move(n);
    }
  };
  Mat bat;  // the bat's x is the kendo stick's z
  bat.r[0][0] = 0, bat.r[0][2] = -1, bat.r[2][0] = 1, bat.r[2][2] = 0;
  const Mat dumbbell = Inverse(hold[kGripSmall]) * hold[kGripDumbbell];
  const Mat dumbbell44 = Inverse(hold[kGripKendo]) * hold[kGripDumbbell];
  const Mat extinguisher44 = Inverse(hold[kGripKendo]) * hold[kGripExtinguisher];
  Mat tire;
  tire.t[0] = kTireX, tire.t[1] = kTireY, tire.t[2] = kTireZ;
  add(kGripBat, kGripKendo, &bat, false, false);
  add(kGripDumbbell, kGripSmall, &dumbbell, false, false);
  add(kGripDumbbell, kGripKendo, &dumbbell44, false, true);
  add(kGripExtinguisher, kGripExtinguisher, nullptr, false, false);
  add(kGripExtinguisher, kGripKendo, &extinguisher44, false, true);
  add(kGripTire, kGripChair, &tire, true, false);

  // As the game has a bank in memory: the magic, the head's number, the count and the table turned round.
  const Bytes& head = banks.begin()->second;
  out.assign(head.begin(), head.begin() + kHead);
  svrfmt::PutBe32(&out[0], Le32(&head[0])), svrfmt::PutBe32(&out[4], Le32(&head[4]));
  svrfmt::AppBe32(out, uint32_t(all.size()));
  uint32_t at = 0;
  for (const auto& [key, m] : all) {
    svrfmt::AppBe32(out, key), svrfmt::AppBe32(out, at), svrfmt::AppBe32(out, m.frames), svrfmt::AppBe32(out, m.rt);
    at += uint32_t(m.data.size());
  }
  for (const auto& [key, m] : all) svrfmt::App(out, m.data);
  svrfmt::Pad(out, 16);
  return true;
}

}  // namespace svr2011
