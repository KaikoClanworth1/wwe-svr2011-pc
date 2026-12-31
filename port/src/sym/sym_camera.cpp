// SYM's match cameras: CCamGame20 (0x171b30, turns about a point) and CCamGame3 (0x170540, keeps its heading).
// Neither has a limit on its distance. They go by the size the men have IN THE PICTURE, not by how far apart they stand: one
// behind the other they take little room and the eye stays near, and the turning one swings round until they do.
#include "sym/sym_camera.h"

#include <algorithm>
#include <cmath>

#include "hctp/same_math.h"

namespace svr2011::sym {
namespace {

// SYM's picture is 512 x 256; sceVu0ViewScreenMatrix(1536, 512 / 640, 0.54, 2048, 2080): its axis lies 32 lines under the middle
constexpr float kFx = 1228.8f, kFy = 829.44f, kAxis = 32.0f;
constexpr float kPi = 3.14159265f;

float Length(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

struct Axes {
  float r[3], u[3], w[3];
  // the way it looks -> right, down, ahead (sceVu0CameraMatrix with y down)
  explicit Axes(const float d[3]) {
    const float n = Length(d[0], d[1], d[2]), h = same::hypot(d[0], d[2]);
    for (int k = 0; k < 3; ++k) w[k] = d[k] / n;
    r[0] = d[2] / h, r[1] = 0, r[2] = -d[0] / h;
    u[0] = w[1] * r[2] - w[2] * r[1], u[1] = w[2] * r[0] - w[0] * r[2], u[2] = w[0] * r[1] - w[1] * r[0];
  }
  void See(const float eye[3], const float p[3], float out[3]) const {
    const float v[3] = {p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]};
    out[0] = v[0] * r[0] + v[1] * r[1] + v[2] * r[2];
    out[1] = v[0] * u[0] + v[1] * u[1] + v[2] * u[2];
    out[2] = std::max(1.0f, v[0] * w[0] + v[1] * w[1] + v[2] * w[2]);  // (ours: SYM divides by what is behind it too)
  }
};

void Way(float heading, float pitch, float d[3]) {
  d[0] = same::sin(heading) * same::cos(pitch), d[1] = -same::sin(pitch), d[2] = same::cos(heading) * same::cos(pitch);
}

// Each man a circle of 10 in the picture (heights count double), and the circle round them all. fx, fy: the lens
struct Circle {
  float x = 0, y = 0, r = 0, biggest = 0;
  void Add(const Axes& ax, const float eye[3], const float root[3], float fx, float fy, bool first) {
    float s[3];
    ax.See(eye, root, s);
    const float mx = fx * s[0] / s[2], my = 2 * (kAxis + fy * s[1] / s[2]), mr = 10.0f * fx / s[2];
    biggest = std::max(biggest, mr);
    const float apart = same::hypot(mx - x, my - y);
    if (first || apart + r < mr) x = mx, y = my, r = mr;
    else if (apart + mr >= r) {
      const float all = (r + mr + apart) / 2, t = (all - r) / apart;
      x += (mx - x) * t, y += (my - y) * t, r = all;
    }
  }
};

}  // namespace

void MatchCam::Start(const CamMan* men, int n, bool turns, float point_y, bool slow_start) {
  turning = turns, point_y_ = point_y, slow_ = slow_start, count_ = 0, size = 0;
  if (n < 1) return;
  float m[3] = {};
  for (int i = 0; i < n; ++i)
    for (int k = 0; k < 3; ++k) m[k] += men[i].root[k] / float(n);
  if (turning) {
    // Straight outside them, looking in, 120 farther out than they are
    const float r = Length(m[0], m[1] - point_y_, m[2]);
    heading = std::remainder(same::atan2(-m[2], m[0]) - kPi / 2, 2 * kPi);
    distance = r + 120.0f;
    pitch = same::atan2(m[1] - point_y_ - 0.2f * r, same::hypot(m[0], m[2]));
    far_ = r;
    return;
  }
  // (22.5 degrees down: the hardcore rules' start, the only ones that go backstage with their men alone)
  float feet = 0;
  for (int i = 0; i < n; ++i) feet += std::max(men[i].toe[0][1], men[i].toe[1][1]) / float(n);
  at_[0] = m[0], at_[1] = feet - 40.0f, at_[2] = m[2] - 70.0f;
  for (int k = 0; k < 3; ++k) to_[k] = at_[k];
  Way(0, -0.3926991f, look_);
}

void MatchCam::Step(const CamMan* men, int n) {
  if (n < 1) return;
  if (turning) Turn(men, n);
  else Hold(men, n);
  count_ = std::min(count_ + 1, 10);
}

void MatchCam::Turn(const CamMan* men, int n) {
  const int passes = slow_ ? (count_ < 3 ? 10 : 1) : (count_ < 2 ? 5 : 1);
  for (int pass = 0; pass < passes; ++pass) {
    float d[3];
    Way(heading, pitch, d);
    const Axes ax(d);
    const float eye[3] = {-distance * d[0], point_y_ + 0.2f * far_ - distance * d[1], -distance * d[2]};
    Circle c;
    float far_now = 0;
    for (int i = 0; i < n; ++i) {
      c.Add(ax, eye, men[i].root, kFx, kFy, i == 0);
      far_now = std::max(far_now, Length(men[i].root[0], men[i].root[1] - point_y_, men[i].root[2]));
    }
    const float x = c.x, y = c.y, r = n == 1 ? 2.5f * c.biggest : std::max(c.r, 1.7f * c.biggest);
    far_ = far_now;
    size = r;
    if (r > 240) distance += distance * (0.001f + 0.0006f * (r - 240));
    else if (r < 235) distance -= distance * (0.001f + (count_ < 2 ? 0.0007f : 0.0005f) * (235 - r));
    // Up and down when they are 30 off the middle, round when they are 20 off
    const float near_by = 250.0f / distance;
    float tilt = 0, turn = 0;
    if (y > 30) tilt = 0.01f * (y - 30) / 10 * near_by;
    if (y < -30) tilt = -0.01f * (-y - 30) / 10 * near_by;
    if (std::fabs(x) > 20) turn = -0.012f * x / 20 * near_by;
    pitch += 0.12f * tilt;
    heading = std::remainder(heading + (0.1f + 5 * std::fabs(turn)) * turn, 2 * kPi);
  }
}

void MatchCam::Hold(const CamMan* men, int n) {
  float x = 0;
  for (int i = 0; i < n; ++i) x = i ? (x + men[i].root[0]) / 2 : men[i].root[0];
  float want[3];
  Way(std::clamp(x, -100.0f, 100.0f) * 0.0016f, -0.3926991f, want);
  for (int k = 0; k < 3; ++k) look_[k] += (want[k] - look_[k]) * 0.03f;
  const Axes ax(look_);
  // The box round their heads and toes: 300 to 440 wide, 120 to 180 lines high, its middle 10 under the picture's
  float e[3] = {to_[0], to_[1], to_[2]}, step = 0.64f;
  bool out = false;
  for (int pass = 0; pass < (count_ < 2 ? 20 : 8); ++pass) {
    step *= step < 0.01f ? 0.8f : 0.5f;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; ++i)
      for (const float* p : {men[i].head, men[i].toe[0], men[i].toe[1]}) {
        float s[3];
        ax.See(e, p, s);
        const float px = kFx * s[0] / s[2], py = kAxis + kFy * s[1] / s[2];
        x0 = std::min(x0, px), x1 = std::max(x1, px), y0 = std::min(y0, py), y1 = std::max(y1, py);
      }
    const float mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    if (n == 1) x0 = mx - (x1 - mx) * 3, x1 = 2 * mx - x0, y0 = my - (y1 - my) * 4 / 3, y1 = 2 * my - y0;
    const float w = x1 - x0, h = y1 - y0;
    if (mx > 11) e[0] += 3 * step;
    if (mx < 9) e[0] -= 3 * step;
    if (my > 11) e[1] += 2 * step;
    if (my < 9) e[1] -= 2 * step;
    if (w > 440 || h > 180) e[2] -= 3 * step;
    else if (w < 300 && h < 120) e[2] += 2 * step;
    else if (w < 400 && h < 140) e[2] += step;
    if (pass == 0) out = x0 < -270 || x1 > 270 || y0 < -100 || y1 > 100;
  }
  // It goes there once it is far enough off, or already on its way, or they are leaving the picture
  bool go = out || count_ < 2 || at_[0] != to_[0] || at_[1] != to_[1] || at_[2] != to_[2];
  if (std::fabs(e[0] - to_[0]) > 1) to_[0] = e[0];
  const float back = e[2] - to_[2];
  const bool still = std::fabs(e[0] - to_[0]) <= 0.12f && std::fabs(e[1] - to_[1]) <= 0.12f;
  go = go || back < -0.01f || (!still && back > 0.5f);
  constexpr float kEase[3] = {0.1f, 0.125f, 0.125f};
  for (int k = 0; k < 3; ++k) {
    if (go) to_[k] = e[k];
    at_[k] += (to_[k] - at_[k]) * kEase[k];
    if (std::fabs(to_[k] - at_[k]) <= 0.12f || count_ < 2) at_[k] = to_[k];
  }
}

void MatchCam::View(float eye[3], float dir[3]) const {
  float d[3];
  if (turning) {
    Way(heading, pitch, d);
    eye[0] = -distance * d[0], eye[1] = point_y_ + 0.2f * far_ - distance * d[1], eye[2] = -distance * d[2];
  } else {
    for (int k = 0; k < 3; ++k) eye[k] = at_[k], d[k] = look_[k];
  }
  // (2011's axis goes through the middle of the picture: the same view is that much higher)
  const float up = same::atan(kAxis / kFy);
  Way(same::atan2(d[0], d[2]), same::atan2(-d[1], same::hypot(d[0], d[2])) + up, dir);
}

void FixCam::Start(const float eye[3], const float at[3]) {
  const float n = std::max(0.001f, Length(at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]));
  for (int k = 0; k < 3; ++k) eye_[k] = eye[k], look_[k] = (at[k] - eye[k]) / n;
  size = 0, away = n;
}

void FixCam::Step(const float (*hips)[3], int n, float* zoom) {
  if (n < 1) return;
  const Axes ax(look_);  // (measured as the last update looked)
  Circle c;
  float mid[3] = {}, lo[3], hi[3];
  for (int i = 0; i < n; ++i) {
    c.Add(ax, eye_, hips[i], 0.8f * *zoom, 0.54f * *zoom, i == 0);
    for (int k = 0; k < 3; ++k) {
      mid[k] += hips[i][k] / float(n);
      lo[k] = i ? std::min(lo[k], hips[i][k]) : hips[i][k], hi[k] = i ? std::max(hi[k], hips[i][k]) : hips[i][k];
    }
  }
  // (half its old way of length 1, half the whole way to them: at them at once)
  for (int k = 0; k < 3; ++k) look_[k] = (look_[k] + mid[k] - eye_[k]) * 0.5f;
  const float l = std::max(0.001f, Length(look_[0], look_[1], look_[2]));
  for (float& v : look_) v /= l;
  away = Length(mid[0] - eye_[0], mid[1] - eye_[1], mid[2] - eye_[2]);
  // Close together they are shown a little bigger: 1.3 of one man's circle up to 5 apart, 1.7 from 15 on
  size = c.r;
  if (size < 1.7f * c.biggest) size = (1.3f + 0.04f * std::clamp(std::max(hi[0] - lo[0], hi[2] - lo[2]) - 5.0f, 0.0f, 10.0f)) * c.biggest;
  if (size > 245) *zoom -= 0.015f * *zoom;
  if (size < 230) *zoom += 0.009f * *zoom;
}

void FixCam::View(float zoom, float eye[3], float dir[3], float* closer, float lens) const {
  for (int k = 0; k < 3; ++k) eye[k] = eye_[k];
  const float up = same::atan(kAxis / (0.54f * zoom));
  Way(same::atan2(look_[0], look_[2]), same::atan2(-look_[1], same::hypot(look_[0], look_[2])) + up, dir);
  *closer = lens * 0.54f * zoom / 128.0f;  // (SYM's picture has 256 lines)
}

}  // namespace svr2011::sym
