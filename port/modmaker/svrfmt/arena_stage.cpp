#include "arena_stage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "bytes.h"

namespace svrfmt {

namespace {

// every triangle of the stage collision, its three corners (y down); false without a 996
template <typename Fn>
bool EachStageTriangle(const Epac& e, Fn&& fn) {
  Bytes hmd;
  for (const auto& g : e.groups)
    for (const auto& en : g.entries) {
      if (!hmd.empty() || g.type != "STG ") continue;
      const Bytes stage = Unpack(en.data);
      std::vector<PachEntry> top;
      if (!IsPach(stage) || !PachRead(stage, top)) continue;
      for (const auto& t : top)
        if (t.id == 996) hmd = Unpack(t.data);
    }
  if (hmd.size() < 8 || std::memcmp(hmd.data(), "HMD ", 4)) return false;
  const auto f = [&](size_t at) { return LeF(hmd.data() + at); };
  const uint32_t n = Le32(hmd.data() + 4);
  for (uint32_t k = 0; k < n && 8 + 96 * size_t(k + 1) <= hmd.size(); ++k) {
    const size_t r = 8 + 96 * size_t(k);
    // corners = ((a, 0, b) - t) * inverse(R): R the frame's rows 0-2 (3x3), t its row 3
    float R[3][3], t[3];
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) R[i][j] = f(r + 4 * size_t(i * 4 + j));
      t[i] = f(r + 4 * size_t(12 + i));
    }
    const float det = R[0][0] * (R[1][1] * R[2][2] - R[1][2] * R[2][1]) - R[0][1] * (R[1][0] * R[2][2] - R[1][2] * R[2][0]) +
                      R[0][2] * (R[1][0] * R[2][1] - R[1][1] * R[2][0]);
    if (std::fabs(det) < 1e-9f) continue;
    float I[3][3];
    I[0][0] = (R[1][1] * R[2][2] - R[1][2] * R[2][1]) / det, I[0][1] = (R[0][2] * R[2][1] - R[0][1] * R[2][2]) / det;
    I[0][2] = (R[0][1] * R[1][2] - R[0][2] * R[1][1]) / det, I[1][0] = (R[1][2] * R[2][0] - R[1][0] * R[2][2]) / det;
    I[1][1] = (R[0][0] * R[2][2] - R[0][2] * R[2][0]) / det, I[1][2] = (R[0][2] * R[1][0] - R[0][0] * R[1][2]) / det;
    I[2][0] = (R[1][0] * R[2][1] - R[1][1] * R[2][0]) / det, I[2][1] = (R[0][1] * R[2][0] - R[0][0] * R[2][1]) / det;
    I[2][2] = (R[0][0] * R[1][1] - R[0][1] * R[1][0]) / det;
    float corner[3][3];
    for (int v = 0; v < 3; ++v) {
      const float p[3] = {f(r + 64 + 8 * size_t(v)) - t[0], -t[1], f(r + 68 + 8 * size_t(v)) - t[2]};
      for (int j = 0; j < 3; ++j) corner[v][j] = p[0] * I[0][j] + p[1] * I[1][j] + p[2] * I[2][j];
    }
    fn(corner);
  }
  return true;
}

struct Span {
  float ymin = 1e9f, ymax = -1e9f, zmin = 1e9f, zmax = -1e9f, cx = 0, cz = 0;
  explicit Span(const float (&c)[3][3]) {
    for (const auto& v : c) {
      ymin = std::min(ymin, v[1]), ymax = std::max(ymax, v[1]), cx += v[0] / 3, cz += v[2] / 3;
      zmin = std::min(zmin, v[2]), zmax = std::max(zmax, v[2]);
    }
  }
};

}  // namespace

int StageRaisedFromCollision(const Epac& e, int* floors_out) {
  int floors = 0;
  const bool there = EachStageTriangle(e, [&](const float (&c)[3][3]) {
    const Span s(c);
    if (s.ymax - s.ymin < 2.0f && s.ymax < -10.0f && std::fabs(s.cx) < 40.0f && s.cz > 200.0f && s.cz < 320.0f) ++floors;
  });
  if (floors_out) *floors_out = floors;
  return !there ? -1 : floors > 0 ? 1 : 0;
}

bool StageFloorFromCollision(const Epac& e, StageFloor& out) {
  out = {};
  float from = 1e9f, to = -1e9f;
  EachStageTriangle(e, [&](const float (&c)[3][3]) {
    const Span s(c);
    if (std::fabs(s.cx) >= 40.0f) return;
    if (s.ymax - s.ymin < 0.5f) {
      if (s.cz > 200.0f && s.cz < 320.0f) out.height = std::max(out.height, -s.ymax);
      return;
    }
    // a slope: its normal stands more up than sideways (walls and steps' fronts don't)
    float n[3];
    for (int i = 0; i < 3; ++i) {
      const int j = (i + 1) % 3, k = (i + 2) % 3;
      n[i] = (c[1][j] - c[0][j]) * (c[2][k] - c[0][k]) - (c[1][k] - c[0][k]) * (c[2][j] - c[0][j]);
    }
    if (std::fabs(n[1]) > std::hypot(n[0], n[2]) && s.cz > 65.0f && s.cz < 320.0f)
      from = std::min(from, s.zmin), to = std::max(to, s.zmax);
  });
  if (out.height < 1.0f) return false;
  if (from < to) out.start = from, out.end = to;
  return true;
}

}  // namespace svrfmt
