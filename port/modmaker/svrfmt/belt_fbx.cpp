#include "belt_fbx.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <queue>
#include <set>

#include "belt_copy.h"
#include "char_fbx.h"
#include "jboy.h"
#include "pac.h"
#include "png.h"
#include "texture.h"
#include "ufbx.h"

namespace svrfmt {

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kModelPart = 0, kTexturePart = 0xA;
constexpr size_t kPaletteMost = 20;  // (a mesh descriptor's bone list)

std::string PathStr(const fs::path& p) {
  const auto u = p.u8string();
  return std::string(u.begin(), u.end());
}
std::string Low(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

struct V3 {
  double x = 0, y = 0, z = 0;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double Len(V3 a) { return std::sqrt(Dot(a, a)); }
double Dist(V3 a, V3 b) { return Len(a - b); }
V3 Unit(V3 a) {
  const double l = Len(a);
  return l > 1e-12 ? a * (1 / l) : V3{};
}
struct R3 {
  double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
};
V3 Mul(const R3& r, V3 a) {
  return {r.m[0][0] * a.x + r.m[0][1] * a.y + r.m[0][2] * a.z, r.m[1][0] * a.x + r.m[1][1] * a.y + r.m[1][2] * a.z,
          r.m[2][0] * a.x + r.m[2][1] * a.y + r.m[2][2] * a.z};
}

using Bones = std::vector<std::pair<int, double>>;  // (node, weight), summing to 1
void Tidy(Bones& b, size_t most) {
  std::map<int, double> sum;
  for (const auto& [n, w] : b)
    if (n >= 0 && w > 0) sum[n] += w;
  b.assign(sum.begin(), sum.end());
  std::sort(b.begin(), b.end(), [](const auto& x, const auto& y) { return x.second != y.second ? x.second > y.second : x.first < y.first; });
  if (b.size() > most) b.resize(most);
  while (b.size() > 1 && b.back().second < 0.01) b.pop_back();
  double all = 0;
  for (const auto& [n, w] : b) all += w;
  if (all <= 0) b.clear();
  for (auto& e : b) e.second /= all;
}

struct Point {
  V3 pos, nrm;  // (nrm 0: none)
  double u = 0, v = 0;
  Bones bones;
};
using Tri = std::array<int, 3>;

// A model as one surface; a point's material is its mesh's (+0x74): the same part of the belt in every shape.
struct Surface {
  std::vector<Point> pts;
  std::vector<int> mat;
  std::vector<Tri> tris;
  std::vector<char> used;
  size_t influences = 1;  // the most bones a vertex has
};

V3 Of(const float f[3]) { return std::isfinite(f[0]) && std::isfinite(f[1]) && std::isfinite(f[2]) ? V3{f[0], f[1], f[2]} : V3{}; }

Surface SurfaceOf(const Model& m) {
  Surface s;
  for (const Mesh& q : m.meshes) {
    const int off = int(s.pts.size());
    s.influences = std::max(s.influences, q.weights.size());
    for (size_t k = 0; k < q.verts.size(); ++k) {
      Point p;
      p.pos = Of(q.verts[k].pos), p.nrm = Unit(Of(q.verts[k].normal));
      if (k < q.uvs.size()) p.u = q.uvs[k][0], p.v = q.uvs[k][1];
      for (const auto& blk : q.weights)
        if (k < blk.size() && blk[k].bones[0] != 255 && blk[k].bones[0] < q.palette.size())
          p.bones.push_back({int(q.palette[blk[k].bones[0]]) - 1, blk[k].weight});
      Tidy(p.bones, 8);
      if (p.bones.empty()) p.bones = {{q.palette.empty() ? 0 : std::max(0, int(q.palette[0]) - 1), 1.0}};
      s.pts.push_back(std::move(p));
      s.mat.push_back(int(q.material));
    }
    for (const auto& st : q.strips)
      for (const auto& t : StripToTriangles(st.indices))
        if (t[0] < q.verts.size() && t[1] < q.verts.size() && t[2] < q.verts.size()) s.tris.push_back({off + t[0], off + t[1], off + t[2]});
  }
  s.used.assign(s.pts.size(), 0);
  for (const Tri& t : s.tris)
    for (int c : t) s.used[size_t(c)] = 1;
  return s;
}

// ---- the nearest place on a surface

struct Place {
  int tri = -1;
  double w[3] = {1, 0, 0};
};

void ClosestOnTriangle(V3 p, V3 a, V3 b, V3 c, double w[3]) {  // (Ericson, Real-Time Collision Detection 5.1.5)
  const auto set = [&](double x, double y, double z) { w[0] = x, w[1] = y, w[2] = z; };
  const V3 ab = b - a, ac = c - a, ap = p - a;
  const double d1 = Dot(ab, ap), d2 = Dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return set(1, 0, 0);
  const V3 bp = p - b;
  const double d3 = Dot(ab, bp), d4 = Dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return set(0, 1, 0);
  const double vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) {
    const double t = d1 - d3 > 1e-20 ? d1 / (d1 - d3) : 0;
    return set(1 - t, t, 0);
  }
  const V3 cp = p - c;
  const double d5 = Dot(ab, cp), d6 = Dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return set(0, 0, 1);
  const double vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) {
    const double t = d2 - d6 > 1e-20 ? d2 / (d2 - d6) : 0;
    return set(1 - t, 0, t);
  }
  const double va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
    const double n = (d4 - d3) + (d5 - d6), t = n > 1e-20 ? (d4 - d3) / n : 0;
    return set(0, 1 - t, t);
  }
  const double n = va + vb + vc;
  if (std::fabs(n) < 1e-20) return set(1, 0, 0);
  set(1 - vb / n - vc / n, vb / n, vc / n);
}

// (a belt is thin: its front and back lie on each other - a place facing the other way, or on another part, is taken
// only when it is clearly nearer)
Place Nearest(const Surface& s, const Point& p, int mat) {
  Place best;
  double least = 1e30;
  for (size_t t = 0; t < s.tris.size(); ++t) {
    const Tri& q = s.tris[t];
    const Point &a = s.pts[size_t(q[0])], &b = s.pts[size_t(q[1])], &c = s.pts[size_t(q[2])];
    double w[3];
    ClosestOnTriangle(p.pos, a.pos, b.pos, c.pos, w);
    double d = Dist(p.pos, a.pos * w[0] + b.pos * w[1] + c.pos * w[2]);
    if (d >= least) continue;
    if (s.mat[size_t(q[0])] != mat) d += 0.15;
    const V3 n = Unit(a.nrm * w[0] + b.nrm * w[1] + c.nrm * w[2]);
    if (Dot(n, n) > 0 && Dot(p.nrm, p.nrm) > 0) d += 0.05 * (1 - Dot(n, p.nrm));
    if (d < least) {
      least = d, best.tri = int(t);
      std::copy(w, w + 3, best.w);
    }
  }
  return best;
}

Bones Blend(const Surface& s, const Place& at) {
  Bones out;
  if (at.tri >= 0)
    for (int c = 0; c < 3; ++c)
      for (const auto& [n, w] : s.pts[size_t(s.tris[size_t(at.tri)][size_t(c)])].bones) out.push_back({n, w * at.w[c]});
  return out;
}

// ---- carrying: where each point of shape A is on shape B

struct Spot {
  V3 pos, nrm;
  Bones bones;
  double off = 0;  // how far its picture place is from the one asked for
};
struct Carry {
  std::vector<Spot> at;      // per point of A
  std::vector<char> there;   // found on B (0: B hasn't that place - cut away where it is folded)
  std::vector<R3> turn;      // A's surroundings turned to B's
};

R3 BestTurn(const std::vector<std::array<V3, 2>>& pairs) {  // (Horn: the unit quaternion, by Jacobi)
  double s[3][3] = {};
  for (const auto& [a, b] : pairs) {
    const double x[3] = {a.x, a.y, a.z}, y[3] = {b.x, b.y, b.z};
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) s[i][j] += x[i] * y[j];
  }
  double n[4][4] = {{s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]},
                    {0, s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2]},
                    {0, 0, -s[0][0] + s[1][1] - s[2][2], s[1][2] + s[2][1]},
                    {0, 0, 0, -s[0][0] - s[1][1] + s[2][2]}};
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < i; ++j) n[i][j] = n[j][i];
  double v[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  for (int sweep = 0; sweep < 24; ++sweep) {
    double off = 0;
    for (int p = 0; p < 4; ++p)
      for (int q = p + 1; q < 4; ++q) off += n[p][q] * n[p][q];
    if (off < 1e-24) break;
    for (int p = 0; p < 4; ++p)
      for (int q = p + 1; q < 4; ++q) {
        if (std::fabs(n[p][q]) < 1e-18) continue;
        const double th = (n[q][q] - n[p][p]) / (2 * n[p][q]);
        const double t = (th >= 0 ? 1 : -1) / (std::fabs(th) + std::sqrt(th * th + 1)), c = 1 / std::sqrt(t * t + 1), k = t * c;
        for (int i = 0; i < 4; ++i) {
          const double a = n[i][p], b = n[i][q];
          n[i][p] = c * a - k * b, n[i][q] = k * a + c * b;
        }
        for (int i = 0; i < 4; ++i) {
          const double a = n[p][i], b = n[q][i];
          n[p][i] = c * a - k * b, n[q][i] = k * a + c * b;
        }
        for (int i = 0; i < 4; ++i) {
          const double a = v[i][p], b = v[i][q];
          v[i][p] = c * a - k * b, v[i][q] = k * a + c * b;
        }
      }
  }
  int top = 0;
  for (int i = 1; i < 4; ++i)
    if (n[i][i] > n[top][top]) top = i;
  const double w = v[0][top], x = v[1][top], y = v[2][top], z = v[3][top];
  return {{{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
           {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
           {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}}};
}

double UvArea(const Surface& s, const Tri& t) {
  const Point &a = s.pts[size_t(t[0])], &b = s.pts[size_t(t[1])], &c = s.pts[size_t(t[2])];
  return (b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u);
}

// Every place of B with A's points' picture places (the same part, not mirrored). A belt's two sides share their part
// of the picture: most points of the strap have two.
std::vector<std::vector<Spot>> Candidates(const Surface& a, const Surface& b) {
  constexpr double kTol = 0.004, kSame = 0.02;
  const size_t n = a.pts.size();
  std::vector<double> hand(n);
  std::vector<char> flat(n);
  for (const Tri& t : a.tris) {
    const double h = UvArea(a, t);
    for (int c : t) hand[size_t(c)] += h, flat[size_t(c)] |= std::fabs(h) < 2e-6;
  }
  struct Box { double u0, u1, v0, v1, h; };
  std::vector<Box> box;
  for (const Tri& t : b.tris) {
    const Point &p = b.pts[size_t(t[0])], &q = b.pts[size_t(t[1])], &r = b.pts[size_t(t[2])];
    box.push_back({std::min({p.u, q.u, r.u}) - kTol, std::max({p.u, q.u, r.u}) + kTol, std::min({p.v, q.v, r.v}) - kTol,
                   std::max({p.v, q.v, r.v}) + kTol, UvArea(b, t)});
  }
  std::vector<std::vector<Spot>> out(n);
  for (size_t i = 0; i < n; ++i) {
    if (!a.used[i]) continue;
    const Point& p = a.pts[i];
    auto& c = out[i];
    const auto add = [&](Spot s) {
      for (Spot& o : c)
        if (Dist(o.pos, s.pos) < kSame && Dot(o.nrm, s.nrm) > -0.5) {
          if (s.off < o.off) o = std::move(s);
          return;
        }
      c.push_back(std::move(s));
    };
    for (size_t t = 0; t < b.tris.size(); ++t) {
      const Box& x = box[t];
      if (p.u < x.u0 || p.u > x.u1 || p.v < x.v0 || p.v > x.v1 || std::fabs(x.h) < 1e-10 || (x.h > 0) != (hand[i] > 0)) continue;
      const Tri& q = b.tris[t];
      if (b.mat[size_t(q[0])] != a.mat[i]) continue;
      const Point &A = b.pts[size_t(q[0])], &B = b.pts[size_t(q[1])], &C = b.pts[size_t(q[2])];
      const double eu = p.u - A.u, ev = p.v - A.v;
      double w[3];
      w[1] = std::max(0.0, (eu * (C.v - A.v) - ev * (C.u - A.u)) / x.h);
      w[2] = std::max(0.0, ((B.u - A.u) * ev - (B.v - A.v) * eu) / x.h);
      w[0] = std::max(0.0, 1 - (eu * (C.v - A.v) - ev * (C.u - A.u)) / x.h - ((B.u - A.u) * ev - (B.v - A.v) * eu) / x.h);
      const double sum = w[0] + w[1] + w[2];
      for (double& k : w) k /= sum;
      Spot s;
      s.off = std::hypot(w[0] * A.u + w[1] * B.u + w[2] * C.u - p.u, w[0] * A.v + w[1] * B.v + w[2] * C.v - p.v);
      if (s.off > kTol) continue;
      s.pos = A.pos * w[0] + B.pos * w[1] + C.pos * w[2];
      s.nrm = Unit(A.nrm * w[0] + B.nrm * w[1] + C.nrm * w[2]);
      Place at;
      at.tri = int(t);
      std::copy(w, w + 3, at.w);
      s.bones = Blend(b, at);
      add(std::move(s));
    }
    if (flat[i] || c.empty())  // (the side of a plate has no picture area of its own: by the corners there)
      for (size_t j = 0; j < b.pts.size(); ++j) {
        const Point& q = b.pts[j];
        if (!b.used[j] || b.mat[j] != a.mat[i] || std::hypot(q.u - p.u, q.v - p.v) > kTol) continue;
        add({q.pos, q.nrm, q.bones, std::hypot(q.u - p.u, q.v - p.v)});
      }
  }
  return out;
}

using Links = std::vector<std::vector<std::pair<int, double>>>;  // point -> (point, distance on A)

struct Net {
  Links edges, all;  // the mesh's own edges; those, the nearest points and a few far ones on the plate
};

Net NetOf(const Surface& a, const std::vector<std::vector<Spot>>& cand) {
  const size_t n = a.pts.size();
  std::vector<std::map<int, double>> near(n);
  const auto link = [&](size_t i, size_t j) {
    if (i == j) return;
    const double d = Dist(a.pts[i].pos, a.pts[j].pos);
    near[i].emplace(int(j), d), near[j].emplace(int(i), d);
  };
  for (const Tri& t : a.tris)
    for (int c = 0; c < 3; ++c) link(size_t(t[size_t(c)]), size_t(t[size_t((c + 1) % 3)]));
  Net net;
  net.edges.resize(n);
  for (size_t i = 0; i < n; ++i) net.edges[i].assign(near[i].begin(), near[i].end());
  std::vector<int> used, sure;
  for (size_t i = 0; i < n; ++i)
    if (a.used[i]) used.push_back(int(i));
  for (int want : {0, -1}) {  // (the plate, material 0, is one of a kind in the picture; else whatever is)
    if (sure.size() >= 8) break;
    sure.clear();
    for (int i : used)
      if (cand[size_t(i)].size() == 1 && (want < 0 || a.mat[size_t(i)] == want)) sure.push_back(i);
  }
  for (int i : used) {
    std::vector<std::pair<double, int>> d;
    for (int j : used)
      if (const double q = Dist(a.pts[size_t(i)].pos, a.pts[size_t(j)].pos); j != i && q < 1.0) d.push_back({q, j});
    const size_t k = std::min<size_t>(8, d.size());
    std::partial_sort(d.begin(), d.begin() + long(k), d.end());
    for (size_t q = 0; q < k; ++q) link(size_t(i), size_t(d[q].second));
  }
  if (!sure.empty()) {  // (spread out: the farthest from those taken, 24 times)
    std::vector<int> far{sure[0]};
    std::vector<double> dm(sure.size());
    for (size_t k = 0; k < sure.size(); ++k) dm[k] = Dist(a.pts[size_t(sure[k])].pos, a.pts[size_t(far[0])].pos);
    while (far.size() < std::min<size_t>(24, sure.size())) {
      const size_t k = size_t(std::max_element(dm.begin(), dm.end()) - dm.begin());
      far.push_back(sure[k]);
      for (size_t q = 0; q < sure.size(); ++q) dm[q] = std::min(dm[q], Dist(a.pts[size_t(sure[q])].pos, a.pts[size_t(sure[k])].pos));
    }
    for (int i : used)
      for (int f : far)
        if (Dist(a.pts[size_t(i)].pos, a.pts[size_t(f)].pos) < 3.0) link(size_t(i), size_t(f));
  }
  net.all.resize(n);
  for (size_t i = 0; i < n; ++i) net.all[i].assign(near[i].begin(), near[i].end());
  return net;
}

// Of each point's candidates the one that keeps its distances to the points already placed; the clearest first.
Carry CarryTo(const Surface& a, const Surface& b) {
  const auto cand = Candidates(a, b);
  const Net net = NetOf(a, cand);
  const size_t n = a.pts.size();
  std::vector<int> pick(n, -1);
  const auto costs = [&](size_t i, std::vector<double>& c) {  // -> how much is placed round it
    c.assign(cand[i].size(), 0);
    double sum = 0;
    for (const auto& [j, d] : net.all[i]) {
      if (pick[size_t(j)] < 0) continue;
      const V3 at = cand[size_t(j)][size_t(pick[size_t(j)])].pos;
      const double w = 1 / (d + 0.05);
      sum += w;
      for (size_t k = 0; k < c.size(); ++k) c[k] += w * std::fabs(Dist(cand[i][k].pos, at) - d);
    }
    if (sum > 0)
      for (double& x : c) x /= sum;
    return sum;
  };
  for (int want : {0, -1}) {
    size_t placed = 0;
    for (size_t i = 0; i < n; ++i)
      if (cand[i].size() == 1 && (want < 0 || a.mat[i] == want)) pick[i] = 0, ++placed;
    if (placed) break;
  }
  struct Next {
    double gap, sum;
    size_t i;
    int k;
    bool operator<(const Next& o) const { return gap != o.gap ? gap < o.gap : i > o.i; }
  };
  std::priority_queue<Next> next;
  std::vector<double> c;
  const auto push = [&](size_t i) {
    if (pick[i] >= 0 || cand[i].empty()) return;
    const double sum = costs(i, c);
    if (sum <= 0) return;
    int k = 0;
    double second = 9;
    for (size_t q = 1; q < c.size(); ++q)
      if (c[q] < c[size_t(k)]) k = int(q);
    for (size_t q = 0; q < c.size(); ++q)
      if (int(q) != k) second = std::min(second, c[q]);
    next.push({c.size() > 1 ? second - c[size_t(k)] : 9, sum, i, k});
  };
  for (size_t i = 0; i < n; ++i) push(i);
  while (!next.empty()) {
    const Next t = next.top();
    next.pop();
    if (pick[t.i] >= 0) continue;
    if (std::fabs(costs(t.i, c) - t.sum) > 1e-9) {  // (more was placed round it since)
      push(t.i);
      continue;
    }
    pick[t.i] = t.k;
    for (const auto& [j, d] : net.all[t.i]) push(size_t(j));
  }
  for (int round = 0; round < 4; ++round) {
    int moved = 0;
    for (size_t i = 0; i < n; ++i) {
      if (pick[i] < 0 || cand[i].size() < 2 || costs(i, c) <= 0) continue;
      const int k = int(std::min_element(c.begin(), c.end()) - c.begin());
      if (c[size_t(k)] + 1e-9 < c[size_t(pick[i])]) pick[i] = k, ++moved;
    }
    if (!moved) break;
  }
  Carry out;
  out.at.resize(n), out.there.assign(n, 0), out.turn.resize(n);
  for (size_t i = 0; i < n; ++i)
    if (pick[i] >= 0) out.at[i] = cand[i][size_t(pick[i])], out.there[i] = 1;
  for (size_t i = 0; i < n; ++i) {
    if (!out.there[i]) continue;
    std::vector<std::array<V3, 2>> pairs;
    double reach = 0;
    for (const Links* l : {&net.edges, &net.all}) {
      for (const auto& [j, d] : (*l)[i]) {
        if (!out.there[size_t(j)] || d < 1e-4 || d > 1.5) continue;
        const V3 to = out.at[size_t(j)].pos - out.at[i].pos;
        if (std::fabs(Len(to) - d) > 0.2 * d + 0.01) continue;  // (across a fold)
        pairs.push_back({a.pts[size_t(j)].pos - a.pts[i].pos, to});
        reach += d;
      }
      if (pairs.size() >= 2) break;
    }
    const double k = pairs.empty() ? 1 : 2 * reach / double(pairs.size());
    if (Dot(a.pts[i].nrm, a.pts[i].nrm) > 0 && Dot(out.at[i].nrm, out.at[i].nrm) > 0) pairs.push_back({a.pts[i].nrm * k, out.at[i].nrm * k});
    if (!pairs.empty()) out.turn[i] = BestTurn(pairs);
  }
  // the places B hasn't: beside the nearest ones it has (only the edge of them is ever used)
  std::vector<int> have;
  for (size_t i = 0; i < n; ++i)
    if (out.there[i]) have.push_back(int(i));
  for (size_t i = 0; i < n && !have.empty(); ++i) {
    if (out.there[i] || !a.used[i]) continue;
    int best = -1;
    double least = 1e30;
    for (int j : have)
      if (const double d = Dist(a.pts[size_t(j)].pos, a.pts[i].pos) + (a.mat[size_t(j)] != a.mat[i] ? 0.3 : 0.0); d < least) least = d, best = j;
    out.turn[i] = out.turn[size_t(best)];
    out.at[i] = out.at[size_t(best)];
    out.at[i].pos = out.at[size_t(best)].pos + Mul(out.turn[i], a.pts[i].pos - a.pts[size_t(best)].pos);
  }
  return out;
}

// ---- a part of the belt as the FBX has it

struct Piece {
  int like = -1;            // the shape's mesh it stands for (its shader, its numbers)
  std::string picture;      // a texture of its own: the PNG's name without its ending ("" = the mesh's own)
  std::string picture_file;
  std::vector<Point> pts;
  std::vector<Tri> tris;
};

// Longest runs by shared edges; each run starts on an even place, so its faces stay the right way round.
std::vector<uint16_t> Strip2(const std::vector<Tri>& tris) {
  std::map<std::pair<int, int>, std::vector<int>> by_edge;  // (directed) -> the triangles with it
  for (size_t t = 0; t < tris.size(); ++t)
    for (size_t c = 0; c < 3; ++c) by_edge[{tris[t][c], tris[t][(c + 1) % 3]}].push_back(int(t));
  std::vector<int> taken(tris.size(), 0);  // 1 used, else a try's number
  int attempt = 1;
  std::vector<uint16_t> out;
  for (size_t first = 0; first < tris.size(); ++first) {
    if (taken[first] == 1) continue;
    std::vector<int> best, best_tris;
    for (size_t r = 0; r < 3; ++r) {
      ++attempt;
      std::vector<int> run{tris[first][r], tris[first][(r + 1) % 3], tris[first][(r + 2) % 3]}, own{int(first)};
      taken[first] = attempt;
      while (true) {
        const size_t k = run.size() - 2;  // (the next triangle's place in the run)
        const std::pair<int, int> e = k % 2 ? std::make_pair(run[k + 1], run[k]) : std::make_pair(run[k], run[k + 1]);
        const auto it = by_edge.find(e);
        int next = -1;
        if (it != by_edge.end())
          for (int t : it->second)
            if (taken[size_t(t)] != 1 && taken[size_t(t)] != attempt) { next = t; break; }
        if (next < 0) break;
        taken[size_t(next)] = attempt;
        own.push_back(next);
        for (int c : tris[size_t(next)])
          if (c != e.first && c != e.second) { run.push_back(c); break; }
      }
      if (run.size() > best.size()) best = run, best_tris = own;
    }
    for (int t : best_tris) taken[size_t(t)] = 1;
    if (!out.empty()) {
      out.push_back(out.back());
      out.push_back(uint16_t(best[0]));
      if (out.size() % 2) out.push_back(uint16_t(best[0]));
    }
    for (int i : best) out.push_back(uint16_t(i));
  }
  return out;
}

// The piece as meshes like `like` (more than one when it hangs on more bones than a mesh can name).
void AddMeshes(const Mesh& like, const Piece& piece, size_t influences, size_t nodes, std::vector<Mesh>& out) {
  std::vector<Bones> bones;
  for (const Point& p : piece.pts) {
    Bones b;
    for (const auto& e : p.bones)
      if (e.first >= 0 && size_t(e.first) < nodes) b.push_back(e);
    Tidy(b, std::max<size_t>(1, influences));
    if (b.empty()) b = {{like.palette.empty() ? 0 : std::max(0, int(like.palette[0]) - 1), 1.0}};
    bones.push_back(std::move(b));
  }
  struct Group {
    std::set<int> bones;
    std::vector<Tri> tris;
    std::set<int> pts;
  };
  std::vector<Group> groups;
  for (const Tri& t : piece.tris) {
    if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) continue;
    std::set<int> need;
    for (int c : t)
      for (const auto& e : bones[size_t(c)]) need.insert(e.first);
    Group* to = nullptr;
    for (Group& g : groups) {
      std::set<int> all = g.bones;
      all.insert(need.begin(), need.end());
      if (all.size() <= kPaletteMost && g.pts.size() + 3 <= 0xFFFF) {
        to = &g;
        g.bones = std::move(all);
        break;
      }
    }
    if (!to) groups.push_back({need, {}, {}}), to = &groups.back();
    to->tris.push_back(t);
    to->pts.insert(t.begin(), t.end());
  }
  for (const Group& g : groups) {
    Mesh m = like;
    m.verts.clear(), m.uvs.clear(), m.palette.clear(), m.strips.clear();
    std::map<int, int> slot, at;
    for (int b : g.bones) slot[b] = int(m.palette.size()), m.palette.push_back(b + 1);
    size_t most = 1;
    for (int p : g.pts) most = std::max(most, bones[size_t(p)].size());
    m.weights.assign(most, {});
    for (int p : g.pts) {
      const Point& q = piece.pts[size_t(p)];
      at[p] = int(m.verts.size());
      m.verts.push_back({{float(q.pos.x), float(q.pos.y), float(q.pos.z)}, {float(q.nrm.x), float(q.nrm.y), float(q.nrm.z)}, 0xFFFFFFFFu});
      m.uvs.push_back({float(q.u), float(q.v)});
      const Bones& b = bones[size_t(p)];
      for (size_t j = 0; j < most; ++j)
        m.weights[j].push_back(j < b.size() ? Weight{{uint8_t(slot[b[j].first]), 0, 0, 0}, float(b[j].second)} : Weight{{255, 0, 0, 0}, 0.f});
    }
    std::vector<Tri> tris;
    for (const Tri& t : g.tris) tris.push_back({at[t[0]], at[t[1]], at[t[2]]});
    m.strips.push_back(Strip{like.strips.empty() ? 6u : like.strips[0].prim, Strip2(tris)});
    Bound(m);
    out.push_back(std::move(m));
  }
}

// ---- an entry's parts

struct Entry {
  std::vector<PachEntry> parts;
  bool bpe = false;
  int model_at = -1, tex_at = -1;
  Model model;
  std::vector<BundleTexture> textures;
};
bool Open(const Bytes& blob, Entry& e) {
  e.bpe = IsBpe(blob);
  if (!PachRead(BeltUnpacked(blob), e.parts)) return false;
  for (size_t i = 0; i < e.parts.size(); ++i) {
    const Bytes raw = BeltUnpacked(e.parts[i].data);
    if (e.parts[i].id == kModelPart && e.model_at < 0) {
      if (!JboyRead(raw, e.model)) return false;
      e.model_at = int(i);
    } else if (e.parts[i].id == kTexturePart && e.tex_at < 0 && IsTextureBundle(raw) && BundleRead(raw, e.textures)) {
      e.tex_at = int(i);
    }
  }
  return e.model_at >= 0 && !e.model.meshes.empty() && !e.model.nodes.empty();
}
size_t UnpackedSize(const Entry& e) {
  size_t n = 0;
  for (const auto& p : e.parts) n += BeltUnpacked(p.data).size();
  return n;
}
Bytes Close(Entry& e, size_t& unpacked) {
  const auto put = [&](int at, Bytes raw) {
    if (at < 0) return;
    if (raw == BeltUnpacked(e.parts[size_t(at)].data)) return;  // (as it was: the game's own packing is smaller)
    const bool bpe = IsBpe(e.parts[size_t(at)].data);
    e.parts[size_t(at)].data = bpe ? BpeEncode(raw) : std::move(raw);
  };
  put(e.model_at, JboyWrite(e.model));
  put(e.tex_at, BundleWrite(e.textures));
  unpacked = UnpackedSize(e);
  Bytes out = PachWrite(e.parts);
  return e.bpe ? BpeEncode(out) : out;
}

bool Fits(uint32_t id, size_t unpacked, size_t stored) { return unpacked <= BeltMaxUnpacked(id) && stored <= BeltMaxStored(id); }

// ---- the FBX read back

std::string Text(const ufbx_string& s) { return {s.data, s.length}; }

const std::string kOpaque = "_opaque";  // (ExportCharacterFbx's copies with no shine in the alpha)
std::string NoOpaque(const std::string& n) {
  return n.size() > kOpaque.size() && Low(n).ends_with(kOpaque) ? n.substr(0, n.size() - kOpaque.size()) : n;
}
std::string PictureOf(const ufbx_material* m, std::string& file) {
  const ufbx_texture* t = !m ? nullptr : m->fbx.diffuse_color.texture ? m->fbx.diffuse_color.texture : m->pbr.base_color.texture;
  if (!t) return {};
  std::string f = Text(t->filename), rel = Text(t->relative_filename);
  file = f.empty() ? rel : f;
  if (rel.empty()) rel = file;
  std::replace(rel.begin(), rel.end(), '\\', '/');
  return PathStr(fs::u8path(rel).stem());
}
// "2003_2", "2003_2.001", "2003_2_mat" -> 2; -1 none
int PartNumber(const std::string& name, const std::string& model) {
  if (Low(name).rfind(Low(model) + "_", 0) != 0) return -1;
  size_t at = model.size() + 1;
  const size_t from = at;
  while (at < name.size() && std::isdigit(uint8_t(name[at]))) ++at;
  if (at == from || at - from > 3 || (at < name.size() && name[at] != '.' && name[at] != '_')) return -1;
  return std::atoi(name.substr(from, at - from).c_str());
}

// Every mesh of the file as pieces of `m`'s belt. false with err.
bool ReadPieces(const std::string& path, const Model& m, std::vector<Piece>& out, std::vector<std::string>& warnings, std::string& err) {
  ufbx_load_opts lo = {};
  lo.target_axes = ufbx_axes_right_handed_y_up;
  lo.target_unit_meters = 0.1f;  // (a game unit is 10 cm)
  lo.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
  lo.ignore_missing_external_files = true;
  ufbx_error ue;
  struct Scene {
    ufbx_scene* s;
    ~Scene() { ufbx_free_scene(s); }
  } sc{ufbx_load_file(path.c_str(), &lo, &ue)};
  if (!sc.s) return err = "it can't be read as an FBX (" + Text(ue.description) + ")", false;
  std::map<std::string, int> node_of;
  for (size_t i = 0; i < m.nodes.size(); ++i) node_of.emplace(Low(m.nodes[i].name), int(i));
  const auto bone = [&](const ufbx_node* n) {  // (a bone the game's belt hasn't: the one it hangs on)
    for (; n; n = n->parent) {
      const std::string name = Low(Text(n->name));
      if (const auto it = node_of.find(name); it != node_of.end()) return it->second;
      if (const size_t dot = name.rfind('.'); dot != std::string::npos)
        if (const auto it = node_of.find(name.substr(0, dot)); it != node_of.end()) return it->second;
    }
    return -1;
  };
  const Surface was = SurfaceOf(m);
  size_t loose = 0, total = 0;
  for (size_t ni = 0; ni < sc.s->nodes.count; ++ni) {
    const ufbx_node* node = sc.s->nodes.data[ni];
    const ufbx_mesh* mesh = node->mesh;
    if (!mesh || !mesh->faces.count) continue;
    const std::string oname = Text(node->name);
    const ufbx_skin_deformer* skin = mesh->skin_deformers.count ? mesh->skin_deformers.data[0] : nullptr;
    const ufbx_matrix nm = ufbx_matrix_for_normals(&node->geometry_to_world);
    const bool mirrored = ufbx_matrix_determinant(&node->geometry_to_world) < 0;
    std::map<uint32_t, std::pair<Piece, std::map<std::array<int, 6>, int>>> by_slot;
    std::vector<uint32_t> tri(mesh->max_face_triangles * 3);
    for (size_t fi = 0; fi < mesh->faces.count; ++fi) {
      const uint32_t slot = mesh->face_material.count ? mesh->face_material.data[fi] : 0;
      auto& [piece, index] = by_slot[slot];
      const uint32_t n = ufbx_triangulate_face(tri.data(), tri.size(), mesh, mesh->faces.data[fi]);
      for (uint32_t t = 0; t < n; ++t) {
        Tri q;
        V3 pos[3];
        for (size_t c = 0; c < 3; ++c) {
          // (the export turned the faces over: here back)
          const uint32_t ix = tri[t * 3 + (mirrored || c == 0 ? c : 3 - c)];
          const ufbx_vec3 p = ufbx_transform_position(&node->geometry_to_world, ufbx_get_vertex_vec3(&mesh->vertex_position, ix));
          Point v;
          v.pos = pos[c] = {p.x, -p.y, -p.z};
          if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return err = oname + " has a point at no number", false;
          if (mesh->vertex_normal.exists) {
            const ufbx_vec3 k = ufbx_transform_direction(&nm, ufbx_get_vertex_vec3(&mesh->vertex_normal, ix));
            v.nrm = Unit({-k.x, k.y, k.z});
          }
          if (mesh->vertex_uv.exists) {
            const ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix);
            v.u = uv.x, v.v = 1 - uv.y;
          }
          const uint32_t vi = mesh->vertex_indices.data[ix];
          const std::array<int, 6> key{int(vi), int(std::lround(v.nrm.x * 200)), int(std::lround(v.nrm.y * 200)), int(std::lround(v.nrm.z * 200)),
                                       int(std::lround(v.u * 16384)), int(std::lround(v.v * 16384))};
          const auto [it, fresh] = index.emplace(key, int(piece.pts.size()));
          if (fresh) {
            if (skin && vi < skin->vertices.count) {
              const ufbx_skin_vertex sv = skin->vertices.data[vi];
              for (uint32_t w = 0; w < sv.num_weights; ++w) {
                const ufbx_skin_weight sw = skin->weights.data[sv.weight_begin + w];
                v.bones.push_back({bone(skin->clusters.data[sw.cluster_index]->bone_node), sw.weight});
              }
              Tidy(v.bones, 8);
            }
            piece.pts.push_back(std::move(v));
          }
          q[c] = it->second;
        }
        if (Dist(pos[0], pos[1]) < 1e-7 || Dist(pos[1], pos[2]) < 1e-7 || Dist(pos[0], pos[2]) < 1e-7) continue;
        piece.tris.push_back(q);
      }
    }
    for (auto& [slot, pi] : by_slot) {
      Piece& piece = pi.first;
      if (piece.tris.empty()) continue;
      const ufbx_material* mat = slot < node->materials.count ? node->materials.data[slot] : nullptr;
      std::string file;
      const std::string pic = NoOpaque(PictureOf(mat, file));
      // which part of the belt: by the material's name (objects joined in Blender keep theirs), else the object's, else
      // one with that picture, else the strap's plates
      int like = mat ? PartNumber(Text(mat->name), m.name) : -1;
      if (like < 0) like = PartNumber(oname, m.name);
      if (like >= int(m.meshes.size())) like = -1;
      const auto shows = [&](int i, const std::string& name) {
        const int d = DiffuseSlot(m.meshes[size_t(i)]);
        return d >= 0 && d < int(m.textures.size()) && Low(m.textures[size_t(d)]) == Low(name);
      };
      if (!pic.empty() && !(like >= 0 && shows(like, pic))) {
        int with = -1;
        for (int i = 0; i < int(m.meshes.size()) && with < 0; ++i)
          if (shows(i, pic)) with = i;
        if (with >= 0) like = with;
        else piece.picture = pic, piece.picture_file = file;
      }
      if (like < 0) like = std::min<int>(2, int(m.meshes.size()) - 1);
      if (!mesh->vertex_uv.exists) warnings.push_back(oname + " has no UV map: its picture can't be placed.");
      for (Point& p : piece.pts) {
        ++total;
        if (Dot(p.nrm, p.nrm) < 0.5) {  // (no normals in the file: the faces')
          V3 sum;
          for (const Tri& t : piece.tris)
            for (int c : t)
              if (&piece.pts[size_t(c)] == &p) {
                const V3 a = piece.pts[size_t(t[1])].pos - piece.pts[size_t(t[0])].pos, b = piece.pts[size_t(t[2])].pos - piece.pts[size_t(t[0])].pos;
                sum = sum + V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
              }
          p.nrm = Unit(sum);
        }
        if (p.bones.empty()) {  // (no weights: those of the game's belt there)
          p.bones = Blend(was, Nearest(was, p, int(m.meshes[size_t(like)].material)));
          Tidy(p.bones, 8);
          ++loose;
        }
      }
      piece.like = like;
      out.push_back(std::move(piece));
    }
  }
  if (out.empty()) return err = "it has no mesh in it", false;
  if (loose) warnings.push_back(std::to_string(loose) + " of " + std::to_string(total) + " points have no bone weights: they move like the game's belt at that place.");
  return true;
}

// Is material `mat` of the shape as it was? (points, picture places, weights; loosely the shading)
bool AsItWas(const Surface& was, int mat, const std::vector<const Piece*>& now) {
  size_t tris_was = 0, tris_now = 0, turned = 0, all = 0;
  std::vector<char> shown(was.pts.size());  // (a point only in faces of no size isn't read back)
  for (const Tri& t : was.tris) {
    const V3 a = was.pts[size_t(t[0])].pos, b = was.pts[size_t(t[1])].pos, c = was.pts[size_t(t[2])].pos;
    if (was.mat[size_t(t[0])] != mat || Dist(a, b) < 1e-7 || Dist(b, c) < 1e-7 || Dist(a, c) < 1e-7) continue;
    ++tris_was;
    for (int k : t) shown[size_t(k)] = 1;
  }
  std::vector<int> old;  // (such faces' points are left out of the file's below as well)
  for (size_t i = 0; i < shown.size(); ++i)
    if (shown[i]) old.push_back(int(i));
  std::vector<char> seen(was.pts.size());
  for (const Piece* p : now) {
    if (!p->picture.empty()) return false;
    tris_now += p->tris.size();
    std::set<int> on;
    for (const Tri& t : p->tris) on.insert(t.begin(), t.end());
    for (int at : on) {
      const Point& q = p->pts[size_t(at)];
      bool found = false, right = false;
      ++all;
      for (int i : old) {
        const Point& o = was.pts[size_t(i)];
        if (Dist(o.pos, q.pos) > 0.004 || std::hypot(o.u - q.u, o.v - q.v) > 0.002) continue;
        double off = 0;
        std::map<int, double> w;
        for (const auto& [n, k] : o.bones) w[n] += k;
        for (const auto& [n, k] : q.bones) w[n] -= k;
        for (const auto& [n, k] : w) off = std::max(off, std::fabs(k));
        if (off > 0.03) continue;
        found = true, seen[size_t(i)] = 1;
        right |= Dot(o.nrm, o.nrm) < 0.5 || Dot(o.nrm, q.nrm) > 0.9;
      }
      if (!found) return false;
      turned += !right;
    }
  }
  if (turned * 20 > all) return false;
  size_t lost = 0;
  for (int i : old) lost += !seen[size_t(i)];
  // (Blender leaves out a face that is there twice)
  return !lost && tris_now <= tris_was && tris_now + 8 + tris_was / 50 >= tris_was;
}

// ---- a changed shape put into its entry

struct Pictures {  // the pictures of the folder that aren't the game's any more, and the new ones
  std::map<std::string, Image> changed;          // by the game's name, lower case
  std::map<std::string, std::string> added;      // a new one's name, lower case -> its texture name's ending
  std::map<std::string, Image> images;           // ... -> the picture
};

int AtMostPot(int v, int most) {
  int p = 4;
  while (p < v && p < most) p <<= 1;
  return p;
}

// The materials `mats` of the entry's model made anew from `pieces` (those not in it are left as they are).
void Put(Entry& e, uint32_t id, const std::set<int>& mats, const std::vector<Piece>& pieces, const std::map<int, int>& mat_of_like,
         size_t influences, Pictures& pics, int biggest) {
  std::map<int, Mesh> like;
  for (const Mesh& q : e.model.meshes) like.emplace(int(q.material), q);
  std::vector<Mesh> meshes;
  std::set<int> done;
  const auto add = [&](int mat) {
    if (!done.insert(mat).second) return;
    for (const Piece& p : pieces) {
      if (mat_of_like.at(p.like) != mat || p.tris.empty()) continue;
      const auto from = like.find(mat);
      Mesh t = from != like.end() ? from->second : e.model.meshes[0];
      if (!p.picture.empty()) {
        const std::string key = Low(p.picture);
        const auto end = pics.added.find(key);
        if (end != pics.added.end()) {
          // its texture's name: four digits of the id before it, as the game's (a new title's belt renames by them)
          const std::string stem = std::to_string(id).substr(0, 4), name = stem + end->second, flat = stem + "_xf";
          const auto have = [&](const std::string& n) {
            return std::any_of(e.textures.begin(), e.textures.end(), [&](const BundleTexture& x) { return Low(x.name) == Low(n); });
          };
          if (!have(name)) {
            const Image& img = pics.images.at(key);
            bool shine = false;
            for (size_t i = 3; i < img.rgba.size() && !shine; i += 4) shine = img.rgba[i] < 250;
            Image small = Resize(img, AtMostPot(img.w, biggest), AtMostPot(img.h, biggest));
            if (!shine)  // (the alpha is how much it shines: a middling one, as the game's plates have)
              for (size_t i = 3; i < small.rgba.size(); i += 4) small.rgba[i] = 80;
            e.textures.push_back({name, "dds", DdsEncode(small, DxtFormat::kDxt5)});
          }
          if (!have(flat)) {  // (the game's relief lies as the game's picture does: a plain one)
            Image f;
            f.w = f.h = 16;
            for (int i = 0; i < 256; ++i) f.rgba.insert(f.rgba.end(), {128, 128, 255, 255});
            e.textures.push_back({flat, "dds", DdsEncode(f, DxtFormat::kDxt1)});
          }
          SetDiffuseSlot(t, TextureSlot(e.model, name));
          const int slot = TextureSlot(e.model, flat);
          for (auto& q : t.params)
            if (q.type == 0x0f && q.name == "texNormal" && q.value.size() >= 4 && int32_t(Be32(q.value.data())) >= 0) PutBe32(q.value.data(), uint32_t(slot));
        }
      }
      AddMeshes(t, p, influences, e.model.nodes.size(), meshes);
    }
  };
  for (Mesh& q : e.model.meshes) {
    if (!mats.count(int(q.material))) meshes.push_back(std::move(q));
    else add(int(q.material));
  }
  for (int m : mats) add(m);
  if (!meshes.empty()) e.model.meshes = std::move(meshes);
}

bool ReskinEntry(Entry& e, const Pictures& pics) {
  bool any = false;
  for (auto& t : e.textures) {
    const auto it = pics.changed.find(Low(t.name));
    DdsInfo was;
    if (it == pics.changed.end() || !DdsInfoOf(t.data, was)) continue;
    t.data = DdsEncode(Resize(it->second, was.w, was.h), was.format == DxtFormat::kDxt1 ? DxtFormat::kDxt1 : DxtFormat::kDxt5);
    any = true;
  }
  return any;
}

// The pictures of dir\textures that differ from the entries' own; "<name>_opaque.png" is the same picture without its shine.
void ChangedPictures(const BeltEntries& entries, const fs::path& dir, Pictures& pics, BeltReport& rep) {
  // (the shapes' copies of a texture can differ a little: the PNG is one of them)
  std::map<std::string, std::pair<std::string, std::vector<Bytes>>> own;
  for (const auto& [id, blob] : entries) {
    Entry e;
    if (!Open(blob, e)) continue;
    for (const auto& t : e.textures) {
      auto& [name, all] = own[Low(t.name)];
      if (name.empty()) name = t.name;
      if (std::find(all.begin(), all.end(), t.data) == all.end()) all.push_back(t.data);
    }
  }
  // (a PNG saved again isn't byte for byte the same: a picture counts as changed when some of it really is)
  const auto differs = [](const Image& a, const Image& b, int channels) {
    if (a.w != b.w || a.h != b.h) return true;
    size_t off = 0;
    for (size_t i = 0; i < a.rgba.size(); ++i)
      if (int(i % 4) < channels && std::abs(int(a.rgba[i]) - int(b.rgba[i])) > 3) ++off;
    return off > 8;
  };
  for (const auto& [key, t] : own) {
    Image was, now, opaque;
    std::error_code ec;
    std::vector<Image> all;
    for (const Bytes& d : t.second)
      if (Image img; DdsDecode(d, img)) all.push_back(std::move(img));
    if (all.empty()) continue;
    was = all[0];
    const auto new_one = [&](const Image& img, int channels) {
      return std::all_of(all.begin(), all.end(), [&](const Image& o) { return differs(img, o, channels); });
    };
    const fs::path f = dir / "textures" / fs::u8path(t.first + ".png"), o = dir / "textures" / fs::u8path(t.first + kOpaque + ".png");
    const bool a = fs::exists(f, ec) && LoadImageFile(PathStr(f), now) && new_one(now, 4);
    const bool b = fs::exists(o, ec) && LoadImageFile(PathStr(o), opaque) && new_one(opaque, 3);
    if (!a && !b) continue;
    if (b && !a) {  // (painted on the one Blender shows: its colours, the game's shine)
      const Image shine = Resize(was, opaque.w, opaque.h);
      for (size_t i = 3; i < opaque.rgba.size() && i < shine.rgba.size(); i += 4) opaque.rgba[i] = shine.rgba[i];
      now = std::move(opaque);
    }
    pics.changed[key] = std::move(now);
    ++rep.pictures;
  }
}

void NewPictures(const std::vector<Piece>& pieces, const fs::path& dir, Pictures& pics, BeltReport& rep) {
  for (const Piece& p : pieces) {
    const std::string key = Low(p.picture);
    if (key.empty() || pics.added.count(key) || pics.images.count(key)) continue;
    Image img;
    std::error_code ec;
    std::string file = p.picture_file;
    std::replace(file.begin(), file.end(), '\\', '/');
    const fs::path name = fs::u8path(file).filename();
    bool ok = false;
    for (const fs::path& f : {fs::u8path(file), dir / fs::u8path(file), dir / "textures" / name, dir / name})
      if (!ok && fs::is_regular_file(f, ec)) ok = LoadImageFile(PathStr(f), img);
    if (!ok || img.w <= 0 || img.h <= 0) {
      rep.warnings.push_back("The picture " + (p.picture.empty() ? file : p.picture) + " wasn't found: that part shows the game's picture. Keep it in the textures folder.");
      pics.images[key];  // (asked for once)
      continue;
    }
    pics.added[key] = "_x" + std::to_string(pics.added.size());
    pics.images[key] = std::move(img);
    ++rep.pictures;
  }
}

uint32_t IdIn(const std::string& stem, const BeltEntries& entries) {
  for (size_t i = 0; i + 4 <= stem.size(); ++i) {
    if (i && std::isdigit(uint8_t(stem[i - 1]))) continue;
    size_t n = 0;
    while (i + n < stem.size() && std::isdigit(uint8_t(stem[i + n]))) ++n;
    if (n != 4) continue;
    const uint32_t id = uint32_t(std::atoi(stem.substr(i, 4).c_str()));
    if (entries.count(id)) return id;
  }
  return 0;
}

// One turn and one shift that take A's surroundings of a place to B, the near points counting most. (One point's own turn is
// no measure away from the surface: a plate's relief turns each a little otherwise, an enlarged plate came out in shreds.)
struct Move {
  R3 turn;
  V3 from, to;
  Bones bones;
  double miss = 1e9;  // how badly the surroundings fit it (they bend)
};
bool MoveOf(const Surface& a, const Carry& c, V3 at, int mat, double soft, double reach, Move& out) {
  std::vector<std::pair<size_t, double>> near;
  for (size_t i = 0; i < a.pts.size(); ++i) {
    if (!c.there[i] || !a.used[i]) continue;
    const V3 d = a.pts[i].pos - at;
    const double dd = Dot(d, d);
    if (dd <= reach * reach) near.push_back({i, (mat < 0 || a.mat[i] == mat ? 1.0 : 0.05) / ((dd + soft * soft) * (dd + soft * soft))});
  }
  if (near.size() < 3) return false;
  std::vector<double> w(near.size());
  for (int round = 0; round < 4; ++round) {
    double all = 0, miss = 0;
    for (size_t k = 0; k < near.size(); ++k) {
      const size_t i = near[k].first;
      w[k] = near[k].second;
      if (round) {  // (one that is found at a wrong place, or behind a fold, counts less)
        const double m = Dist(out.to + Mul(out.turn, a.pts[i].pos - out.from), c.at[i].pos) / 0.1;
        w[k] /= 1 + m * m;
      }
      all += w[k];
    }
    V3 f, t;
    for (size_t k = 0; k < near.size(); ++k) f = f + a.pts[near[k].first].pos * (w[k] / all), t = t + c.at[near[k].first].pos * (w[k] / all);
    std::vector<std::array<V3, 2>> pairs;
    for (size_t k = 0; k < near.size(); ++k) {
      const size_t i = near[k].first;
      const double r = std::sqrt(w[k] / all);
      pairs.push_back({(a.pts[i].pos - f) * r, (c.at[i].pos - t) * r});
      pairs.push_back({a.pts[i].nrm * (0.3 * r), c.at[i].nrm * (0.3 * r)});
    }
    out.turn = BestTurn(pairs), out.from = f, out.to = t;
    if (round < 3) continue;
    out.bones.clear();
    double base = 0;
    for (size_t k = 0; k < near.size(); ++k) {
      const size_t i = near[k].first;
      for (const auto& [n, x] : c.at[i].bones) out.bones.push_back({n, x * w[k] / all});
      if (mat >= 0 && a.mat[i] != mat) continue;
      miss += near[k].second * std::min(1.0, Dist(out.to + Mul(out.turn, a.pts[i].pos - f), c.at[i].pos)), base += near[k].second;
    }
    Tidy(out.bones, 8);
    out.miss = base > 0 ? miss / base : 1e9;
  }
  return true;
}

// The piece's parts, by the places its faces share.
std::vector<int> PartsOf(const Piece& p, int& count) {
  std::vector<int> up(p.pts.size());
  for (size_t i = 0; i < up.size(); ++i) up[i] = int(i);
  const auto root = [&](int i) {
    while (up[size_t(i)] != i) i = up[size_t(i)] = up[size_t(up[size_t(i)])];
    return i;
  };
  std::map<std::array<long, 3>, int> at;
  for (size_t i = 0; i < p.pts.size(); ++i) {
    const V3& v = p.pts[i].pos;
    const auto [it, fresh] = at.emplace(std::array<long, 3>{std::lround(v.x * 1000), std::lround(v.y * 1000), std::lround(v.z * 1000)}, int(i));
    if (!fresh) up[size_t(root(int(i)))] = root(it->second);
  }
  for (const Tri& t : p.tris) up[size_t(root(t[1]))] = root(t[0]), up[size_t(root(t[2]))] = root(t[0]);
  std::map<int, int> number;
  std::vector<int> out(p.pts.size());
  for (size_t i = 0; i < out.size(); ++i) out[i] = number.emplace(root(int(i)), int(number.size())).first->second;
  count = int(number.size());
  return out;
}

// The faces without the back sides: of two that are the same turned round one goes. A side is followed from face to face
// and goes or stays as a whole; the front is the one with more points (its sharp edges), else the one that comes first.
// `place`: a number a point, the same for points at one place.
std::vector<Tri> FrontsOnly(const std::vector<int>& place, const std::vector<Tri>& tris) {
  const auto places = [&](const Tri& t) { return Tri{place[size_t(t[0])], place[size_t(t[1])], place[size_t(t[2])]}; };
  const auto first = [](Tri t) {  // (the same face whichever point it starts at)
    std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());
    return t;
  };
  std::map<Tri, int> by_face;
  std::map<std::pair<int, int>, std::vector<int>> by_edge;
  for (size_t i = 0; i < tris.size(); ++i) by_face.emplace(first(places(tris[i])), int(i));
  std::vector<int> mirror(tris.size(), -1), side(tris.size(), -1);
  for (size_t i = 0; i < tris.size(); ++i) {
    const Tri t = places(tris[i]);
    const auto it = by_face.find(first(Tri{t[0], t[2], t[1]}));
    if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2] || it == by_face.end()) continue;
    mirror[i] = it->second;
    for (size_t c = 0; c < 3; ++c) by_edge[{t[c], t[(c + 1) % 3]}].push_back(int(i));
  }
  std::vector<std::vector<int>> sides;
  for (size_t i = 0; i < tris.size(); ++i) {
    if (mirror[i] < 0 || side[i] >= 0) continue;
    sides.push_back({int(i)}), side[i] = int(sides.size()) - 1;
    for (size_t at = 0; at < sides.back().size(); ++at) {
      const int now = sides.back()[at];
      const Tri t = places(tris[size_t(now)]);
      for (size_t c = 0; c < 3; ++c) {
        const auto it = by_edge.find({t[(c + 1) % 3], t[c]});
        int next = -1, n = 0;
        if (it != by_edge.end())
          for (int k : it->second)
            if (k != mirror[size_t(now)] && mirror[size_t(k)] != now) next = k, ++n;
        if (n == 1 && side[size_t(next)] < 0 && side[size_t(mirror[size_t(next)])] != side[i]) side[size_t(next)] = side[i], sides.back().push_back(next);
      }
    }
  }
  std::vector<size_t> points(sides.size());
  for (size_t k = 0; k < sides.size(); ++k) {
    std::set<int> on;
    for (int i : sides[k]) on.insert(tris[size_t(i)].begin(), tris[size_t(i)].end());
    points[k] = on.size();
  }
  std::vector<Tri> out;
  for (size_t i = 0; i < tris.size(); ++i) {
    if (mirror[i] >= 0) {
      const int own = side[i], other = side[size_t(mirror[i])];
      if (own != other && (points[size_t(own)] != points[size_t(other)] ? points[size_t(own)] < points[size_t(other)] : own > other)) continue;
    }
    out.push_back(tris[i]);
  }
  return out;
}

size_t DropBacks(Piece& p) {
  std::map<std::array<long, 3>, int> at;
  std::vector<int> place;
  for (const Point& q : p.pts)
    place.push_back(at.emplace(std::array<long, 3>{std::lround(q.pos.x * 500), std::lround(q.pos.y * 500), std::lround(q.pos.z * 500)}, int(at.size())).first->second);
  std::vector<Tri> left = FrontsOnly(place, p.tris);
  const size_t gone = p.tris.size() - left.size();
  p.tris = std::move(left);
  return gone;
}

// A back side for what has none: the game draws a face from its front only, and its plates are open shells that lie on the
// strap. Enlarged past it, one is seen through from behind but for its rim. So a part with an open edge that reaches
// past the game's belt (`was`), or that had a back there already, gets its faces a second time, turned round and smooth
// (one point a place and picture place: a plate's sharp edges have two or three). -> the faces added.
size_t AddBacks(const Surface& was, std::vector<Piece>& pieces) {
  using Key = std::array<long, 3>;
  std::map<Key, int> at;  // (by place, over all pieces: a seam between two of them is no open edge)
  std::vector<int> up;
  const auto root = [&](int i) {
    while (up[size_t(i)] != i) i = up[size_t(i)] = up[size_t(up[size_t(i)])];
    return i;
  };
  std::vector<std::vector<int>> place(pieces.size());
  std::vector<const Point*> of;
  std::set<std::pair<int, int>> edges;
  for (size_t k = 0; k < pieces.size(); ++k) {
    for (const Point& q : pieces[k].pts) {
      const auto [it, fresh] = at.emplace(Key{std::lround(q.pos.x * 500), std::lround(q.pos.y * 500), std::lround(q.pos.z * 500)}, int(up.size()));
      if (fresh) up.push_back(int(up.size())), of.push_back(&q);
      place[k].push_back(it->second);
    }
    for (const Tri& t : pieces[k].tris) {
      const int v[3] = {place[k][size_t(t[0])], place[k][size_t(t[1])], place[k][size_t(t[2])]};
      if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue;
      for (int c = 0; c < 3; ++c) edges.insert({v[c], v[(c + 1) % 3]}), up[size_t(root(v[c]))] = root(v[0]);
    }
  }
  std::set<int> open;  // (the parts that get a back)
  for (const auto& [x, y] : edges) {
    if (edges.count({y, x}) || open.count(root(x))) continue;
    const Point& q = *of[size_t(x)];
    bool there = false, front = false, back = false;
    for (size_t i = 0; i < was.pts.size(); ++i) {
      if (!was.used[i] || Dist(was.pts[i].pos, q.pos) > 0.05) continue;
      there = true;
      const double d = Dot(was.pts[i].nrm, q.nrm);
      front |= d > 0.95, back |= d < -0.95;
    }
    if (!there || (front && back)) open.insert(root(x));
  }
  size_t added = 0;
  for (size_t k = 0; k < pieces.size(); ++k) {
    Piece& p = pieces[k];
    std::map<std::array<long, 3>, int> turned;
    std::vector<Tri> more;
    for (const Tri& t : p.tris) {
      if (!open.count(root(place[k][size_t(t[0])]))) continue;
      Tri b{t[0], t[2], t[1]};
      for (int& c : b) {
        const Point from = p.pts[size_t(c)];
        const auto [it, fresh] =
            turned.emplace(std::array<long, 3>{place[k][size_t(c)], std::lround(from.u * 2000), std::lround(from.v * 2000)}, int(p.pts.size()));
        if (fresh) p.pts.push_back(from), p.pts.back().nrm = {};
        c = it->second;
        p.pts[size_t(c)].nrm = p.pts[size_t(c)].nrm - from.nrm;
      }
      if (b[0] != b[1] && b[1] != b[2] && b[0] != b[2]) more.push_back(b);
    }
    for (const auto& [key, i] : turned) p.pts[size_t(i)].nrm = Unit(p.pts[size_t(i)].nrm);
    added += more.size();
    p.tris.insert(p.tris.end(), more.begin(), more.end());
  }
  return added;
}

// The pieces of A's changed parts where they are on B.
std::vector<Piece> CarryPieces(const Surface& a, const Carry& c, const std::vector<Piece>& from, const std::vector<std::vector<Place>>& places,
                               const std::map<int, int>& mat_of_like, size_t& left_out) {
  // A part most of which isn't the game's any more goes as one when it is short against the belt: a plate doesn't bend.
  // One the game itself bends there (round the waist) goes point by point, each with its surroundings.
  struct Moved {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    size_t all = 0, moved = 0;
    bool one = false, by_place = false;
    Move move;
    double Long() const { return std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}); }
  };
  std::vector<std::vector<int>> part_of(from.size());
  std::vector<std::vector<Moved>> units_of(from.size());
  for (size_t pi = 0; pi < from.size(); ++pi) {
    const Piece& p = from[pi];
    const int mat = mat_of_like.at(p.like);
    int parts = 0;
    std::vector<int>& part = part_of[pi];
    part = PartsOf(p, parts);
    std::vector<Moved>& units = units_of[pi];
    const auto measure = [&] {
      units.assign(size_t(parts), {});
      std::vector<char> on(p.pts.size());
      for (const Tri& t : p.tris)
        for (int i : t) on[size_t(i)] = 1;
      for (size_t k = 0; k < p.pts.size(); ++k) {
        if (!on[k]) continue;
        Moved& u = units[size_t(part[k])];
        const double v[3] = {p.pts[k].pos.x, p.pts[k].pos.y, p.pts[k].pos.z};
        for (int i = 0; i < 3; ++i) u.lo[i] = std::min(u.lo[i], v[i]), u.hi[i] = std::max(u.hi[i], v[i]);
        ++u.all;
        const Place& at = places[pi][k];
        if (at.tri < 0) continue;
        V3 foot;
        double tu = 0, tv = 0;
        for (int i = 0; i < 3; ++i) {
          const Point& c0 = a.pts[size_t(a.tris[size_t(at.tri)][size_t(i)])];
          foot = foot + c0.pos * at.w[i], tu += c0.u * at.w[i], tv += c0.v * at.w[i];
        }
        u.moved += Dist(foot, p.pts[k].pos) > 0.01 || std::hypot(tu - p.pts[k].u, tv - p.pts[k].v) > 0.01;
      }
    };
    measure();
    double belt = 0;
    {
      double lo = 1e30, hi = -1e30;
      for (const Point& v : a.pts) lo = std::min(lo, v.pos.x), hi = std::max(hi, v.pos.x);
      belt = hi - lo;
      Moved whole;
      for (const Moved& u : units)
        for (int i = 0; i < 3; ++i) whole.lo[i] = std::min(whole.lo[i], u.lo[i]), whole.hi[i] = std::max(whole.hi[i], u.hi[i]);
      if (whole.Long() < 0.45 * belt) std::fill(part.begin(), part.end(), 0), parts = 1, measure();  // (its rivets and letters with it)
    }
    for (Moved& u : units) {
      if (!u.all || u.moved * 2 <= u.all) continue;
      const double size = u.Long();
      const V3 mid{(u.lo[0] + u.hi[0]) / 2, (u.lo[1] + u.hi[1]) / 2, (u.lo[2] + u.hi[2]) / 2};
      const bool added = !p.picture.empty();
      u.one = size < 0.45 * belt && MoveOf(a, c, mid, added ? -1 : mat, 0.4 * size, size + 0.6, u.move) && (added || u.move.miss < 0.06);
      u.by_place = !u.one;
    }
  }
  // (what sits on a bigger one goes with it: a plate's logo and name plate)
  std::vector<Moved*> ones;
  for (auto& us : units_of)
    for (Moved& u : us)
      if (u.one) ones.push_back(&u);
  std::sort(ones.begin(), ones.end(), [](const Moved* x, const Moved* y) { return x->Long() > y->Long(); });
  for (size_t x = 1; x < ones.size(); ++x)
    for (size_t y = 0; y < x; ++y) {
      bool in = true;
      for (int i = 0; i < 3; ++i) {
        const double mid = (ones[x]->lo[i] + ones[x]->hi[i]) / 2;
        in &= mid > ones[y]->lo[i] - 0.15 && mid < ones[y]->hi[i] + 0.15;
      }
      if (!in) continue;
      ones[x]->move = ones[y]->move;
      break;
    }
  std::vector<Piece> out;
  for (size_t pi = 0; pi < from.size(); ++pi) {
    const Piece& p = from[pi];
    Piece q;
    q.like = p.like, q.picture = p.picture, q.picture_file = p.picture_file;
    std::vector<char> gone;
    const int mat = mat_of_like.at(p.like);
    const std::vector<int>& part = part_of[pi];
    const std::vector<Moved>& units = units_of[pi];
    for (size_t k = 0; k < p.pts.size(); ++k) {
      Point v = p.pts[k];
      const Place& at = places[pi][k];
      if (at.tri < 0) {
        gone.push_back(1), q.pts.push_back(v);
        continue;
      }
      const Tri& t = a.tris[size_t(at.tri)];
      V3 to[3];
      int top = 0;
      bool any = false, apart = false;
      for (int i = 0; i < 3; ++i) {
        const size_t j = size_t(t[size_t(i)]);
        to[i] = c.at[j].pos + Mul(c.turn[j], v.pos - a.pts[j].pos);
        if (at.w[i] > at.w[top]) top = i;
        any |= at.w[i] > 1e-3 && c.there[j];
      }
      for (int i = 0; i < 3; ++i) apart |= at.w[i] > 1e-3 && Dist(to[i], to[top]) > 0.3;  // (a fold runs through here)
      v.pos = {}, v.bones.clear();
      V3 n;
      for (int i = 0; i < 3; ++i) {
        const double w = apart ? double(i == top) : at.w[i];
        const size_t j = size_t(t[size_t(i)]);
        v.pos = v.pos + to[i] * w;
        n = n + Mul(c.turn[j], v.nrm) * w;
        for (const auto& [b, k2] : c.at[j].bones) v.bones.push_back({b, k2 * w});
      }
      V3 foot;
      for (int i = 0; i < 3; ++i) foot = foot + a.pts[size_t(t[size_t(i)])].pos * at.w[i];
      const double off = Dist(p.pts[k].pos, foot);
      const Moved& u = units[size_t(part[k])];
      Move own;
      const Move* m = u.one ? &u.move : nullptr;
      if (!m && (u.by_place || (off > 0.01 && any)) && MoveOf(a, c, p.pts[k].pos, mat, 0.5 * std::max(off, 0.6), 4 * off + 1.5, own)) m = &own;
      if (m) {
        const double s = u.one || u.by_place ? 1 : std::min(1.0, (off - 0.01) / 0.05);
        v.pos = v.pos * (1 - s) + (m->to + Mul(m->turn, p.pts[k].pos - m->from)) * s;
        n = Unit(n) * (1 - s) + Mul(m->turn, p.pts[k].nrm) * s;
        for (auto& e : v.bones) e.second *= 1 - s;
        for (const auto& [b, w] : m->bones) v.bones.push_back({b, w * s});
        Tidy(v.bones, 8);
        any |= u.one || u.by_place;
      }
      v.nrm = Unit(n);
      gone.push_back(!any);
      q.pts.push_back(std::move(v));
    }
    for (const Tri& t : p.tris) {
      const size_t i = size_t(t[0]), j = size_t(t[1]), k = size_t(t[2]);
      if (gone[i] && gone[j] && gone[k]) continue;  // (folded away: the game's shape hasn't it either)
      bool torn = false;
      for (const auto& [x, y] : {std::make_pair(i, j), std::make_pair(j, k), std::make_pair(k, i)})
        torn |= Dist(q.pts[x].pos, q.pts[y].pos) > 2 * Dist(p.pts[x].pos, p.pts[y].pos) + 0.4;
      if (torn) ++left_out;
      else q.tris.push_back(t);
    }
    out.push_back(std::move(q));
  }
  return out;
}

std::vector<std::vector<Place>> PlacesOf(const Surface& a, const std::vector<Piece>& pieces, const std::map<int, int>& mat_of_like) {
  std::vector<std::vector<Place>> out;
  for (const Piece& p : pieces) {
    out.emplace_back();
    for (const Point& q : p.pts) out.back().push_back(Nearest(a, q, mat_of_like.at(p.like)));
  }
  return out;
}

std::map<int, int> Materials(const Model& m) {
  std::map<int, int> out;
  for (size_t i = 0; i < m.meshes.size(); ++i) out[int(i)] = int(m.meshes[i].material);
  return out;
}

const char* const kReadMe =
    "This belt, for Blender\r\n"
    "\r\n"
    "Each FBX is one shape of the same belt: the game shows another one when it lies over a shoulder, is worn\r\n"
    "round the waist, is held up or comes in with the champion.\r\n"
    "\r\n"
    "The short way: change only the \"stretched\" one (its name starts with 2) and import this folder. The Mod Maker\r\n"
    "makes the other shapes from it. A shape you changed yourself is taken as you made it.\r\n"
    "\r\n"
    "- Import the FBX in Blender, change it, and export it over the same file (FBX, with the armature and the mesh).\r\n"
    "- Leave the bones as they are, and the belt where it is and as big as it is: the game places it by them.\r\n"
    "- A new part: join it to one of the belt's own objects, or leave it as its own object. Without weights it moves\r\n"
    "  like the belt at that place.\r\n"
    "- Pictures are in the textures folder. Paint over them, or give a new part a picture of its own (PNG, up to\r\n"
    "  256 x 256 is used). The ones ending in _opaque are what Blender shows; paint those or the others, not both.\r\n"
    "- A plate is only a front: made bigger than the strap, it gets a back side when you import it, if there is room.\r\n"
    "- The small plate named last in the list shows the champion's name: the game writes on it.\r\n"
    "\r\n"
    "The belt someone picks up in a match is another model and stays the game's.\r\n";

}  // namespace

bool BeltEntriesOf(const Bytes& pac, const std::vector<uint32_t>& ids, BeltEntries& out) {
  Epac e;
  if (!EpacRead(pac, e)) return false;
  for (const auto& g : e.groups)
    if (g.type == "SOBJ")
      for (const auto& en : g.entries) {
        const uint32_t id = uint32_t(std::strtoul(en.name.c_str(), nullptr, 10));
        if (std::find(ids.begin(), ids.end(), id) != ids.end()) out.emplace(id, en.data);
      }
  return !out.empty();
}

std::string BeltShapeName(uint32_t id) {
  const uint32_t n = id % 1000, k = id / 1000;
  if (k == 5) return "in entrances";
  // (the 2010 four: 305 / 306 / 307, 308 / 309 / 310, 512 / 513 / 514, 050 / 051 / 052)
  int at = -1;
  if (n >= 2 && n <= 30) at = int(n / 10) - (n % 10 == 0 ? 1 : 0);
  else if (n >= 305 && n <= 310) at = int(n - 305) % 3;
  else if (n >= 512 && n <= 514) at = int(n - 512);
  else if (n >= 50 && n <= 52) at = int(n - 50);
  else if (n == 422 || n == 548) at = 2;
  const std::string s = at == 0 ? "stretched" : at == 1 ? "folded" : at == 2 ? "round the waist" : "another shape";
  return k == 3 ? s + " (second)" : k == 4 ? s + " (held at one end)" : s;
}

uint32_t BeltMainShape(const BeltEntries& entries) {
  for (const auto& [id, b] : entries)
    if (id / 1000 == 2 && BeltShapeName(id) == "stretched") return id;
  return 0;
}

bool BeltExport(const BeltEntries& entries, const std::string& dir, BeltReport& rep) {
  std::error_code ec;
  fs::create_directories(fs::u8path(dir), ec);
  for (const auto& [id, blob] : entries) {
    // (ExportCharacterFbx takes a superstar's pac: attire 1's entry, a PACH with models and texture bundles - as this is)
    Epac e;
    e.header.assign(0x800, 0);
    std::memcpy(e.header.data(), "EPK8", 4);
    e.epk8 = e.wide = true;
    e.groups.push_back({"EMD ", {{"00000002", blob}}});
    CharExportReport r;
    const std::string name = std::to_string(id) + " " + BeltShapeName(id);
    if (!ExportCharacterFbx(EpacWrite(e), 1, dir, name, r, true)) {
      rep.error = name + ": " + (r.warnings.empty() ? std::string("could not be written") : r.warnings.back());
      return false;
    }
    ++rep.shapes;
    rep.lines.push_back(name + ": " + std::to_string(r.vertices) + " vertices, " + std::to_string(r.bones) + " bones");
  }
  if (!rep.shapes) return rep.error = "There is no belt model to export.", false;
  WriteFile(PathStr(fs::u8path(dir) / "Read me.txt"), Bytes(kReadMe, kReadMe + std::strlen(kReadMe)));
  return true;
}

bool BeltImport(const BeltEntries& entries, const std::string& path, bool carry, BeltEntries& out, BeltReport& rep) {
  std::error_code ec;
  const fs::path p = fs::u8path(path);
  const uint32_t main = BeltMainShape(entries);
  const bool folder = fs::is_directory(p, ec);
  const fs::path dir = folder ? p : p.parent_path();
  std::map<uint32_t, fs::path> files;
  if (folder) {
    std::vector<fs::path> all;
    for (const auto& f : fs::directory_iterator(p, ec))
      if (Low(PathStr(f.path().extension())) == ".fbx") all.push_back(f.path());
    std::sort(all.begin(), all.end());
    for (const fs::path& f : all) {
      const uint32_t id = IdIn(PathStr(f.stem()), entries);
      if (!id) rep.warnings.push_back(PathStr(f.filename()) + ": which shape it is isn't in its name (it starts with the export's number): left out.");
      else if (!files.emplace(id, f).second) rep.warnings.push_back(PathStr(f.filename()) + ": a second file for " + std::to_string(id) + ": left out.");
    }
    if (files.empty()) return rep.error = "There is no FBX of this belt in that folder. Choose the folder the belt was exported to.", false;
  } else {
    const uint32_t id = IdIn(PathStr(p.stem()), entries);
    files[id ? id : main ? main : entries.empty() ? 0 : entries.begin()->first] = p;
  }

  struct Shape {
    Entry e;
    Surface was;
    std::vector<Piece> pieces;
    std::set<int> mats;  // the changed parts
  };
  std::map<uint32_t, Shape> shapes;
  for (const auto& [id, blob] : entries) {
    Shape s;
    if (!Open(blob, s.e)) return rep.error = "The belt's model " + std::to_string(id) + " can't be read.", false;
    s.was = SurfaceOf(s.e.model);
    shapes.emplace(id, std::move(s));
    ++rep.shapes;
  }
  Pictures pics;
  ChangedPictures(entries, dir, pics, rep);
  for (const auto& [id, file] : files) {
    Shape& s = shapes.at(id);
    std::string err;
    std::vector<std::string> said;
    const std::string name = std::to_string(id) + " " + BeltShapeName(id);
    if (!ReadPieces(PathStr(file), s.e.model, s.pieces, said, err)) return rep.error = PathStr(file.filename()) + ": " + err + ".", false;
    for (const auto& w : said) rep.warnings.push_back(name + ": " + w);
    const auto mat_of = Materials(s.e.model);
    std::map<int, std::vector<const Piece*>> now;
    for (const Piece& q : s.pieces) now[mat_of.at(q.like)].push_back(&q);
    for (const auto& [mesh, mat] : mat_of)
      if (!s.mats.count(mat) && !AsItWas(s.was, mat, now[mat])) s.mats.insert(mat);
    s.pieces.erase(std::remove_if(s.pieces.begin(), s.pieces.end(), [&](const Piece& q) { return !s.mats.count(mat_of.at(q.like)); }), s.pieces.end());
    // (far from where it was, or far bigger: the game would show it beside the champion)
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, off = 0;
    for (const Point& q : s.was.pts) {
      const double v[3] = {q.pos.x, q.pos.y, q.pos.z};
      for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v[k]), hi[k] = std::max(hi[k], v[k]);
    }
    for (const Piece& q : s.pieces)
      for (const Point& v : q.pts) {
        const double c[3] = {v.pos.x, v.pos.y, v.pos.z};
        for (int k = 0; k < 3; ++k) off = std::max({off, lo[k] - c[k], c[k] - hi[k]});
      }
    if (off > 3)
      rep.warnings.push_back(name + ": it reaches " + std::to_string(int(off * 10)) + " cm past the game's belt. Was it moved, turned or resized?");
    NewPictures(s.pieces, dir, pics, rep);
  }

  std::map<uint32_t, std::set<int>> changed;
  std::map<uint32_t, std::string> how;
  for (auto& [id, s] : shapes)
    if (!s.mats.empty()) changed[id] = s.mats, how[id] = "from its file";
  std::map<uint32_t, std::pair<std::vector<Piece>, std::map<int, int>>> pieces;
  for (const auto& [id, m] : changed) pieces[id] = {shapes.at(id).pieces, Materials(shapes.at(id).e.model)};
  if (carry && main && changed.count(main)) {
    const Shape& a = shapes.at(main);
    const auto mat_of = Materials(a.e.model);
    const auto places = PlacesOf(a.was, a.pieces, mat_of);
    for (auto& [id, s] : shapes) {
      if (changed.count(id)) continue;
      const Carry c = CarryTo(a.was, s.was);
      size_t there = 0, all = 0, torn = 0, tris = 0;
      for (size_t i = 0; i < a.was.pts.size(); ++i)
        if (a.was.used[i]) ++all, there += c.there[i] != 0;
      auto got = CarryPieces(a.was, c, a.pieces, places, mat_of, torn);
      for (const Piece& q : a.pieces) tris += q.tris.size();
      const std::string name = std::to_string(id) + " " + BeltShapeName(id);
      if (there * 2 < all || torn * 8 > tris) {
        rep.warnings.push_back(name + " could not be made from the stretched belt and keeps the game's shape. Change its own file for it.");
        continue;
      }
      if (torn * 10 > tris)
        rep.warnings.push_back(name + ": gaps can show in it, " + std::to_string(torn) + " of the stretched belt's " + std::to_string(tris) +
                               " faces don't fit on it. Changing its own FBX is the better way for this one.");
      std::set<int> mats;
      for (const Mesh& q : s.e.model.meshes)
        if (a.mats.count(int(q.material))) mats.insert(int(q.material));
      for (const Piece& q : got)
        if (!q.tris.empty()) mats.insert(mat_of.at(q.like));
      changed[id] = mats, pieces[id] = {std::move(got), mat_of}, how[id] = "made from the stretched one";
      ++rep.carried;
    }
  }

  for (auto& [id, s] : shapes) {
    const bool shape = changed.count(id) != 0;
    const std::string name = std::to_string(id) + " " + BeltShapeName(id);
    size_t bytes = 0, points = 0;
    Bytes made;
    bool painted = false;
    std::vector<Piece> backed;
    size_t backs = 0;
    if (shape) backed = pieces[id].first, backs = AddBacks(s.was, backed);
    bool less = false;
    while (true) {  // (with the back sides; without them when it is too big so)
      for (int biggest : {256, 128, 64}) {
        Entry e = s.e;
        painted = ReskinEntry(e, pics);
        if (shape) Put(e, id, changed[id], backs ? backed : pieces[id].first, pieces[id].second, s.was.influences, pics, biggest);
        else if (!painted) break;
        points = 0;
        for (const Mesh& q : e.model.meshes) points += q.verts.size();
        made = Close(e, bytes);
        if (Fits(id, bytes, made.size()) || pics.added.empty()) break;
      }
      if (!shape || less || Fits(id, bytes, made.size())) break;
      // (those carried here with the stretched belt as well; a shape from its own file is as its maker made it)
      size_t gone = backs;
      if (how[id] != "from its file")
        for (Piece& q : pieces[id].first) gone += DropBacks(q);
      if (!gone) break;
      backs = 0, less = true;
    }
    if (less)
      rep.warnings.push_back(name + ": a part of it has no back side, and there is no room to add one: from behind it is seen through.");
    if (made.empty()) {
      rep.lines.push_back(name + ": the game's");
      continue;
    }
    if (!Fits(id, bytes, made.size()))
      return rep.error = name + " is too big for the game: " + std::to_string(bytes / 1024) + " KB of " + std::to_string(BeltMaxUnpacked(id) / 1024) +
                         " KB (packed " + std::to_string(made.size() / 1024) + " of " + std::to_string(BeltMaxStored(id) / 1024) + "), with " + std::to_string(points) + " vertices. Use fewer (Blender's Decimate modifier).",
             false;
    Entry back;
    if (!Open(made, back)) return rep.error = name + ": the new model can't be read back.", false;
    out[id] = std::move(made);
    if (shape) ++rep.changed;
    rep.lines.push_back(name + ": " + (shape ? how[id] : std::string("new pictures")) + ", " + std::to_string(points) + " vertices, " +
                        std::to_string(bytes / 1024) + " KB" + (backs ? ", a back side added to what had none" : ""));
  }
  if (out.empty()) return rep.error = "Nothing in it differs from the belt that was exported.", false;
  return true;
}

// A mesh without its back sides.
static void DropBacks(Mesh& q) {
  std::map<std::array<float, 3>, int> places;
  std::vector<int> place, at(q.verts.size(), -1);
  for (const auto& v : q.verts) place.push_back(places.emplace(std::array<float, 3>{v.pos[0], v.pos[1], v.pos[2]}, int(places.size())).first->second);
  std::vector<Tri> all;
  for (const auto& st : q.strips)
    for (const auto& t : StripToTriangles(st.indices))
      if (t[0] < q.verts.size() && t[1] < q.verts.size() && t[2] < q.verts.size()) all.push_back({int(t[0]), int(t[1]), int(t[2])});
  std::vector<Tri> tris = FrontsOnly(place, all);
  if (tris.size() == all.size() || q.strips.empty()) return;
  for (const Tri& t : tris)
    for (int c : t) at[size_t(c)] = 0;
  size_t n = 0;
  for (size_t i = 0; i < at.size(); ++i) {
    if (at[i] < 0) continue;
    q.verts[n] = q.verts[i];
    if (i < q.uvs.size()) q.uvs[n] = q.uvs[i];
    for (auto& w : q.weights)
      if (i < w.size()) w[n] = w[i];
    at[i] = int(n++);
  }
  q.verts.resize(n);
  if (q.uvs.size() > n) q.uvs.resize(n);
  for (auto& w : q.weights)
    if (w.size() > n) w.resize(n);
  for (Tri& t : tris)
    for (int& c : t) c = at[size_t(c)];
  q.strips.assign(1, Strip{q.strips[0].prim, Strip2(tris)});
}

bool BeltPickup(const BeltEntries& entries, Bytes& out, std::string& why) {
  uint32_t id = 0;
  for (const auto& [i, b] : entries)
    if (i / 1000 == 2 && BeltShapeName(i) == "folded") { id = i; break; }
  Entry e;
  if (!id || !Open(entries.at(id), e)) return why = "the belt has no folded shape", false;
  // where the game's lie against its folded ones: fitted over eight belts, every one of them the same but the Million Dollar's
  const bool million = id == 2513;
  const double size = million ? 1.16 : 1.145;
  const R3 turn = million ? R3{{{1, 0, 0}, {0, -1, 0}, {0, 0, -1}}} : R3{{{-0.99875, 0.05, 0}, {-0.05, -0.99875, 0}, {0, 0, 1}}};
  const V3 at = million ? V3{-0.068, -0.148, -0.051} : V3{0.03, 0.02, 0};
  // (its textures' names with a p before them: a texture is found by its name, and the belt itself can be loaded as well)
  std::set<std::string> have;
  for (auto& t : e.textures) {
    Image img;
    DdsInfo was;
    if (!DdsInfoOf(t.data, was) || !DdsDecode(t.data, img)) return why = "its picture " + t.name + " can't be read", false;
    t.data = DdsEncode(Resize(img, std::max(4, was.w / 2), std::max(4, was.h / 2)), was.format == DxtFormat::kDxt1 ? DxtFormat::kDxt1 : DxtFormat::kDxt5);
    have.insert(Low(t.name));
    t.name = ("p" + t.name).substr(0, 15);
  }
  Model& m = e.model;
  std::vector<Mesh> meshes;
  for (Mesh& q : m.meshes) {
    const int d = DiffuseSlot(q);
    // (the plate with the champion's name: only the belt itself has that picture, written by the game)
    if (d < 0 || d >= int(m.textures.size()) || !have.count(Low(m.textures[size_t(d)]))) continue;
    for (auto& v : q.verts) {
      const V3 p = Mul(turn, Of(v.pos)) * size + at, n = Mul(turn, Of(v.normal));
      v.pos[0] = float(p.x), v.pos[1] = float(p.y), v.pos[2] = float(p.z);
      v.normal[0] = float(n.x), v.normal[1] = float(n.y), v.normal[2] = float(n.z);
    }
    q.palette = {1};
    q.weights.assign(1, std::vector<Weight>(q.verts.size(), Weight{{0, 0, 0, 0}, 1.f}));
    Bound(q);
    meshes.push_back(std::move(q));
  }
  if (meshes.empty()) return why = "none of its parts has a picture", false;
  m.meshes = std::move(meshes);
  for (auto& t : m.textures) t = ("p" + t).substr(0, 15);
  auto root = m.nodes[0];
  for (const auto& n : m.nodes)
    if (n.name == "root") root = n;
  root.name = "root", root.parent = -1;
  for (int k = 0; k < 3; ++k) root.t[k] = 0, root.r[k] = 0;
  double far = 0;
  for (const Mesh& q : m.meshes)
    for (const auto& v : q.verts) far = std::max(far, Len(Of(v.pos)));
  root.sphere[0] = root.sphere[1] = root.sphere[2] = 0, root.sphere[3] = float(far);
  m.nodes = {root};
  std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\t<MipmapData NumOfData=\"" + std::to_string(e.textures.size()) + "\">";
  for (const auto& t : e.textures)
    xml += "\t<MipmapDataAttribute>\t<TextureName>" + t.name + "</TextureName>\r\n\t<MipmapLevel>2</MipmapLevel>\r\n</MipmapDataAttribute>\r\n";
  xml += "</MipmapData>\r\n";
  for (const bool backs : {true, false}) {  // (too big: without the back sides)
    if (!backs)
      for (Mesh& q : m.meshes) DropBacks(q);
    out = PachWrite({{kModelPart, JboyWrite(m)}, {kTexturePart, BundleWrite(e.textures)}, {0x64, Bytes(xml.begin(), xml.end())}});
    if (out.size() <= kPickupMaxBytes) break;
  }
  if (out.size() > kPickupMaxBytes)
    return why = "it would be " + std::to_string(out.size() / 1024) + " KB of " + std::to_string(kPickupMaxBytes / 1024) + " KB", false;
  return true;
}

bool BeltSelfTest(const BeltEntries& entries, const std::string& dir, std::vector<std::string>& lines) {
  bool ok = true;
  const auto say = [&](bool good, const std::string& s) { lines.push_back((good ? "ok   " : "FAIL ") + s), ok &= good; };
  BeltReport rep;
  if (!BeltExport(entries, dir, rep)) return say(false, "export: " + rep.error), false;
  BeltEntries back;
  BeltReport r2;
  const bool made = BeltImport(entries, dir, false, back, r2);
  say(!made && r2.error.rfind("Nothing", 0) == 0, "exported and imported unchanged: " + (r2.error.empty() ? std::to_string(back.size()) + " shapes count as changed" : r2.error));
  for (const auto& w : r2.warnings) lines.push_back("     " + w);
  Bytes pick;
  std::string why;
  const bool picked = BeltPickup(entries, pick, why);
  std::vector<PachEntry> parts;
  Model small;
  say(picked && PachRead(pick, parts) && parts.size() == 3 && JboyRead(parts[0].data, small) && small.nodes.size() == 1 && !small.meshes.empty(),
      "the one picked up in a match: " + (picked ? std::to_string(pick.size() / 1024) + " KB" : why));
  const uint32_t main = BeltMainShape(entries);
  Entry a;
  if (!main || !Open(entries.at(main), a)) return say(false, "no stretched shape"), false;
  const Surface as = SurfaceOf(a.model);
  std::vector<Piece> all;
  const auto mat_of = Materials(a.model);
  for (size_t i = 0; i < a.model.meshes.size(); ++i) {  // (the whole belt, as if every part had been changed)
    Model one = a.model;
    one.meshes = {a.model.meshes[i]};
    const Surface s = SurfaceOf(one);
    Piece p;
    p.like = int(i), p.pts = s.pts, p.tris = s.tris;
    all.push_back(std::move(p));
  }
  const auto places = PlacesOf(as, all, mat_of);
  // the middle plate half as big again: carried, each of its edges must stay about as long as it is there
  std::vector<Piece> plate{all.front()};
  {
    V3 mid;
    double n = 0;
    for (const Tri& t : plate[0].tris)
      for (int i : t) mid = mid + plate[0].pts[size_t(i)].pos, ++n;
    mid = mid * (1 / std::max(1.0, n));
    for (Point& q : plate[0].pts) q.pos = {mid.x + 1.5 * (q.pos.x - mid.x), mid.y + 1.5 * (q.pos.y - mid.y), q.pos.z};
  }
  const auto plate_places = PlacesOf(as, plate, mat_of);
  for (const auto& [id, blob] : entries) {
    Entry b;
    if (!Open(blob, b)) {
      say(false, std::to_string(id) + ": can't be read");
      continue;
    }
    const Surface bs = SurfaceOf(b.model);
    const size_t own = UnpackedSize(b);
    const bool own_fits = own <= BeltMaxUnpacked(id) - kBeltOver && blob.size() <= BeltMaxStored(id) - kBeltOver;
    const Carry c = CarryTo(as, bs);
    size_t torn = 0, tris = 0, there = 0, used = 0, n = 0, far = 0, same = 0, wrong = 0;
    for (size_t i = 0; i < as.pts.size(); ++i)
      if (as.used[i]) ++used, there += c.there[i] != 0;
    const auto got = CarryPieces(as, c, all, places, mat_of, torn);
    size_t edges = 0, bent = 0, lost = 0;
    const auto big = CarryPieces(as, c, plate, plate_places, mat_of, lost);
    for (const Tri& t : big[0].tris)
      for (size_t k = 0; k < 3; ++k) {
        const size_t i = size_t(t[k]), j = size_t(t[(k + 1) % 3]);
        const double was = Dist(plate[0].pts[i].pos, plate[0].pts[j].pos);
        ++edges, bent += std::fabs(Dist(big[0].pts[i].pos, big[0].pts[j].pos) - was) > 0.1 * was + 0.03;
      }
    size_t game_bends = 0;  // (the game's own plate there: some bend round the waist)
    for (const Tri& t : got[0].tris)
      for (size_t k = 0; k < 3; ++k) {
        const size_t i = size_t(t[k]), j = size_t(t[(k + 1) % 3]);
        const double was = Dist(all[0].pts[i].pos, all[0].pts[j].pos);
        game_bends += std::fabs(Dist(got[0].pts[i].pos, got[0].pts[j].pos) - was) > 0.1 * was + 0.02;
      }
    double most = 0;
    for (const Piece& p : got) {
      tris += all[size_t(&p - got.data())].tris.size();
      std::set<int> on;
      for (const Tri& t : p.tris) on.insert(t.begin(), t.end());
      for (int i : on) {
        const Place at = Nearest(bs, p.pts[size_t(i)], mat_of.at(p.like));
        V3 q;
        for (int k = 0; k < 3; ++k) q = q + bs.pts[size_t(bs.tris[size_t(at.tri)][size_t(k)])].pos * at.w[k];
        const double d = Dist(q, p.pts[size_t(i)].pos);
        most = std::max(most, d), ++n, far += d > 0.05;
      }
    }
    // (parts with the same points in the same order in both: where each must be is known)
    size_t oa = 0;
    for (size_t i = 0; i < a.model.meshes.size() && i < b.model.meshes.size(); oa += a.model.meshes[i].verts.size(), ++i) {
      const Mesh &x = a.model.meshes[i], &y = b.model.meshes[i];
      if (x.verts.size() != y.verts.size() || x.material != y.material) continue;
      bool uv = true;
      for (size_t k = 0; k < x.uvs.size(); ++k) uv &= std::fabs(x.uvs[k][0] - y.uvs[k][0]) < 1e-3 && std::fabs(x.uvs[k][1] - y.uvs[k][1]) < 1e-3;
      if (!uv) continue;
      for (size_t k = 0; k < x.verts.size(); ++k)
        if (c.there[oa + k]) ++same, wrong += Dist(c.at[oa + k].pos, Of(y.verts[k].pos)) > 0.1;
    }
    // written and read back: the faces the strips give are the pieces'
    Pictures none;
    std::set<int> mats;
    for (const auto& [i, m] : mat_of) mats.insert(m);
    Put(b, id, mats, got, mat_of, bs.influences, none, 256);
    size_t faces = 0, want = 0, bytes = 0;
    for (const Piece& p : got) want += p.tris.size();
    const Bytes file = Close(b, bytes);
    Entry again;
    const bool reads = Open(file, again);
    if (reads) faces = SurfaceOf(again.model).tris.size();
    char s[520];
    std::snprintf(s, sizeof s,
                  "%u %s: %zu of %zu points found, %zu of %zu faces torn, %zu of %zu points off the game's surface (most %.2f), known places wrong %zu of %zu, "
                  "%zu faces of %zu written, %zu KB, packed %zu KB (the game's %zu, packed %zu%s); an enlarged plate: %zu of %zu edges bent (the game's own %zu), %zu faces torn",
                  id, BeltShapeName(id).c_str(), there, used, torn, tris, far, n, most, wrong, same, faces, want, bytes / 1024, file.size() / 1024,
                  own / 1024, blob.size() / 1024, own_fits ? "" : ": OVER THE LIMIT ITSELF", bent, edges, game_bends, lost);
    say(reads && faces == want && !wrong && own_fits && Fits(id, bytes, file.size()) && far * 50 <= n && bent <= edges / 25 + game_bends && lost * 25 <= plate[0].tris.size(), s);
  }
  return ok;
}

}  // namespace svrfmt
