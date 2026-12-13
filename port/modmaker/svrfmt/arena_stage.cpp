#include "arena_stage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "bytes.h"

namespace svrfmt {

int StageRaisedFromCollision(const Epac& e, int* floors_out) {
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
  if (floors_out) *floors_out = 0;
  if (hmd.size() < 8 || std::memcmp(hmd.data(), "HMD ", 4)) return -1;
  const auto f = [&](size_t at) { return LeF(hmd.data() + at); };
  const uint32_t n = Le32(hmd.data() + 4);
  int floors = 0;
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
    float ymin = 1e9f, ymax = -1e9f, cx = 0, cz = 0;
    for (int v = 0; v < 3; ++v) {
      const float p[3] = {f(r + 64 + 8 * size_t(v)) - t[0], -t[1], f(r + 68 + 8 * size_t(v)) - t[2]};
      float c[3];
      for (int j = 0; j < 3; ++j) c[j] = p[0] * I[0][j] + p[1] * I[1][j] + p[2] * I[2][j];
      ymin = std::min(ymin, c[1]), ymax = std::max(ymax, c[1]), cx += c[0] / 3, cz += c[2] / 3;
    }
    if (ymax - ymin < 2.0f && ymax < -10.0f && std::fabs(cx) < 40.0f && cz > 200.0f && cz < 320.0f) ++floors;
  }
  if (floors_out) *floors_out = floors;
  return floors > 0 ? 1 : 0;
}

}  // namespace svrfmt
