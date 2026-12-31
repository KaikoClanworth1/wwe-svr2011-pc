// See rope_sim.h.
#include "rope_sim.h"

#include <algorithm>
#include <cmath>

namespace ropes {
namespace {

constexpr float kRopeR = 0.26f;    // the rope's radius (its model's)
constexpr float kMost = 4.5f;      // a point pushed further than this: the rope slips off what pushes it
constexpr float kSteep = 1.2f;     // two neighbouring points are never further apart than this: a rope has no corners
constexpr float kWave = 340.0f;    // units a second along the rope: about three swings a second for the whole length
constexpr float kDamp = 5.0f;      // (1/s) a swing is down to a tenth after about a second
constexpr float kSmooth = 60.0f;   // (units^2/s) the short ripples die first
constexpr int kSub = 8;            // steps in 1/60 s: 340 units/s x 2.1 ms is well under one spacing
constexpr float kDt = 1.0f / 60 / kSub;

// A side's frame: along the rope is x (sides 0, 2) or z; out is away from the ring.
bool AlongX(int side) { return side == 0 || side == 2; }
float Out(int side) { return side == 0 || side == 1 ? -1.0f : 1.0f; }

// a point of the arena in a rope's frame: along it, out from its rest line, down from it
void Local(const float p[3], int side, int height, float q[3]) {
  q[0] = AlongX(side) ? p[0] : p[2];
  q[1] = (AlongX(side) ? p[2] : p[0]) * Out(side) - kHalf;
  q[2] = p[1] - (kLowY - float(height) * kGap);
}

// the nearest points of the segments p0 p1 and q0 q1 -> s, t (0-1 along each), the distance
float Nearest(const float* p0, const float* p1, const float* q0, const float* q1, float& s, float& t) {
  float d1[3], d2[3], r[3], a = 0, e = 0, f = 0, c = 0, b = 0;
  for (int i = 0; i < 3; ++i) {
    d1[i] = p1[i] - p0[i], d2[i] = q1[i] - q0[i], r[i] = p0[i] - q0[i];
    a += d1[i] * d1[i], e += d2[i] * d2[i], f += d2[i] * r[i], c += d1[i] * r[i], b += d1[i] * d2[i];
  }
  constexpr float tiny = 1e-8f;
  if (e <= tiny) {
    t = 0, s = a > tiny ? std::clamp(-c / a, 0.0f, 1.0f) : 0;
  } else if (a <= tiny) {
    s = 0, t = std::clamp(f / e, 0.0f, 1.0f);
  } else {
    const float den = a * e - b * b;
    s = den > tiny ? std::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.5f;
    t = (b * s + f) / e;
    if (t < 0) t = 0, s = std::clamp(-c / a, 0.0f, 1.0f);
    else if (t > 1) t = 1, s = std::clamp((b - c) / a, 0.0f, 1.0f);
  }
  float d = 0;
  for (int i = 0; i < 3; ++i) {
    const float v = p0[i] + d1[i] * s - q0[i] - d2[i] * t;
    d += v * v;
  }
  return std::sqrt(d);
}

}  // namespace

void Sim::Reset() {
  for (auto& side : rope_)
    for (Rope& r : side) r = Rope();
  last_.clear(), touch_.clear();
  std::fill_n(&out_[0][0][0][0], kSides * kHeights * kNodes * 4, 0.0f);
}

bool Sim::Moving() const {
  for (const auto& side : rope_)
    for (const Rope& r : side)
      for (int i = 0; i < kNodes; ++i)
        if (std::fabs(r.at[i].o) + std::fabs(r.at[i].y) > 1e-3f || std::fabs(r.v[i].o) + std::fabs(r.v[i].y) > 1e-2f) return true;
  return false;
}

void Sim::Contact(Rope& r, int side, int height, const Capsule& c, Touch& t) {
  float a[3], b[3];
  Local(c.a, side, height, a), Local(c.b, side, height, b);
  const float reach = c.r + kRopeR;
  // out of the rope's reach, wherever it is: nothing to do, and what let go can touch again
  const float far_ = reach + kMost + 1;
  if (std::min(a[0], b[0]) > kHalf + reach || std::max(a[0], b[0]) < -kHalf - reach || std::min(a[1], b[1]) > far_ ||
      std::max(a[1], b[1]) < -far_ || std::min(a[2], b[2]) > far_ || std::max(a[2], b[2]) < -far_) {
    t = Touch();
    return;
  }
  if (t.let_go) {  // (until the part is clear of the rope at rest and of the rope as it is)
    const float r0[3] = {-kHalf, 0, 0}, r1[3] = {kHalf, 0, 0};
    float s, u;
    if (Nearest(a, b, r0, r1, s, u) < reach + 0.2f) return;
    t = Touch();
  }
  // the rope's piece nearest to the part
  float best = 1e30f, bs = 0, bt = 0;
  int bi = 0;
  const float lo = std::min(a[0], b[0]) - reach - kSpacing, hi = std::max(a[0], b[0]) + reach + kSpacing;
  for (int i = 0; i + 1 < kNodes; ++i) {
    const float x = -kHalf + float(i) * kSpacing;
    if (x > hi || x + kSpacing < lo) continue;
    const float p0[3] = {x, r.at[i].o, r.at[i].y}, p1[3] = {x + kSpacing, r.at[i + 1].o, r.at[i + 1].y};
    float s, u;
    const float d = Nearest(a, b, p0, p1, s, u);
    if (d < best) best = d, bs = s, bt = u, bi = i;
  }
  float n[2] = {0, 0}, dist = best;
  if (best < 1e29f) {
    n[0] = r.at[bi].o + (r.at[bi + 1].o - r.at[bi].o) * bt - (a[1] + (b[1] - a[1]) * bs);
    n[1] = r.at[bi].y + (r.at[bi + 1].y - r.at[bi].y) * bt - (a[2] + (b[2] - a[2]) * bs);
  }
  const float l = std::sqrt(n[0] * n[0] + n[1] * n[1]);
  // the part's middle has gone past the rope since the last step: the rope stays on the side it was pushed to
  const bool past = t.on && l > 1e-5f && n[0] * t.n[0] + n[1] * t.n[1] < 0;
  if (past) dist = -l;
  if (dist >= reach) {
    t.on = false;
    return;
  }
  if (past || l < 1e-5f) {
    if (!t.on) return;  // (met exactly in the middle: the next step tells the side)
    n[0] = t.n[0], n[1] = t.n[1];
  } else {
    n[0] /= l, n[1] /= l;
  }
  t.on = true, t.n[0] = n[0], t.n[1] = n[1];
  // the two points of that piece moved so that it just touches (the rope's ends don't move)
  const float w0 = bi == 0 ? 0.0f : 1 - bt, w1 = bi + 2 == kNodes ? 0.0f : bt, sum = w0 * w0 + w1 * w1;
  if (sum < 0.1f) return;  // (at the turnbuckle)
  const float push = (reach - dist) / sum;
  for (int k = 0; k < 2; ++k) {
    const float w = k ? w1 : w0;
    if (w <= 0) continue;
    P &p = r.at[bi + k], &v = r.v[bi + k];
    p.o += n[0] * push * w, p.y += n[1] * push * w;
    const float in = v.o * n[0] + v.y * n[1];  // (no bounce off the body)
    if (in < 0) v.o -= n[0] * in, v.y -= n[1] * in;
    const float m = std::sqrt(p.o * p.o + p.y * p.y);
    if (m > kMost) p.o *= kMost / m, p.y *= kMost / m, t.on = false, t.let_go = true;
  }
}

void Sim::Step(const std::vector<Capsule>& to, float key) {
  if (last_.size() != to.size()) last_ = to, touch_.assign(to.size() * kSides * kHeights, Touch());
  std::vector<Capsule> now(to.size());
  for (int sub = 1; sub <= kSub; ++sub) {
    const float f = float(sub) / kSub;
    for (size_t i = 0; i < to.size(); ++i) {
      for (int k = 0; k < 3; ++k)
        now[i].a[k] = last_[i].a[k] + (to[i].a[k] - last_[i].a[k]) * f, now[i].b[k] = last_[i].b[k] + (to[i].b[k] - last_[i].b[k]) * f;
      now[i].r = to[i].r;
    }
    for (int s = 0; s < kSides; ++s)
      for (int h = 0; h < kHeights; ++h) {
        Rope& r = rope_[s][h];
        constexpr float pull = kWave * kWave / (kSpacing * kSpacing), smooth = kSmooth / (kSpacing * kSpacing);
        P acc[kNodes];
        for (int i = 1; i + 1 < kNodes; ++i) {
          acc[i].o = pull * (r.at[i - 1].o - 2 * r.at[i].o + r.at[i + 1].o) + smooth * (r.v[i - 1].o - 2 * r.v[i].o + r.v[i + 1].o) - kDamp * r.v[i].o;
          acc[i].y = pull * (r.at[i - 1].y - 2 * r.at[i].y + r.at[i + 1].y) + smooth * (r.v[i - 1].y - 2 * r.v[i].y + r.v[i + 1].y) - kDamp * r.v[i].y;
        }
        for (int i = 1; i + 1 < kNodes; ++i) {
          r.v[i].o += acc[i].o * kDt, r.v[i].y += acc[i].y * kDt;
          r.at[i].o += r.v[i].o * kDt, r.at[i].y += r.v[i].y * kDt;
        }
        for (int pass = 0; pass < 2; ++pass)  // (a rope between two parts: each pushes once more)
          for (size_t c = 0; c < now.size(); ++c) Contact(r, s, h, now[c], touch_[(c * kSides + size_t(s)) * kHeights + size_t(h)]);
        const auto ease = [&](int i) {  // (pinched between two parts it would stand out at one point)
          P &a = r.at[i], &b = r.at[i + 1];
          const float dx = b.o - a.o, dy = b.y - a.y, d = std::sqrt(dx * dx + dy * dy);
          if (d <= kSteep) return;
          const float wa = i == 0 ? 0.0f : 1.0f, wb = i + 2 == kNodes ? 0.0f : 1.0f, f = (d - kSteep) / d / (wa + wb);
          a.o += dx * f * wa, a.y += dy * f * wa, b.o -= dx * f * wb, b.y -= dy * f * wb;
        };
        for (int i = 0; i + 1 < kNodes; ++i) ease(i);
        for (int i = kNodes - 2; i >= 0; --i) ease(i);
      }
  }
  last_ = to;
  for (int s = 0; s < kSides; ++s)
    for (int h = 0; h < kHeights; ++h) {
      Rope& r = rope_[s][h];
      float most = 0;
      for (int i = 0; i < kNodes; ++i) {
        float* o = out_[s][h][i];
        o[0] = AlongX(s) ? 0 : r.at[i].o * Out(s), o[1] = r.at[i].y, o[2] = AlongX(s) ? r.at[i].o * Out(s) : 0;
        most = std::max(most, std::sqrt(r.at[i].o * r.at[i].o + r.at[i].y * r.at[i].y));
      }
      if (most > r.most) r.most = most, r.most_key = key;
      if (r.most > 0 && most < 0.1f) {
        if (r.most >= 0.5f && on_bend) on_bend({s, h, r.most, r.most_key});
        r.most = 0;
      }
    }
}

}  // namespace ropes
