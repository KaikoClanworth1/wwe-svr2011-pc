// HCTP's match camera in its rooms (CCamGame3: InitChar 0x204920, Action 0x204f30 [C asm]; re_camera.md 2): it keeps its heading
// and moves its eye, a step an update, until the men's heads and toes take the right part of the picture.
//
// Not what re_camera.md and builds up to 46 had: it looks 22.5 degrees down (both ways through InitChar set that heading; 11.25
// is only where another kind of match starts from), and it goes by the size in the picture, not by the distance on the floor -
// one behind the other they take little room and the eye stays near. No limit, no floor, no ceiling, no wall test.
// SYM's camera of the same name was read on its own by sym-camera and has the same steps with other numbers.
//
// Places are HCTP's: y down, turned half round from ours about the room's zero point.
#include "hctp/hctp.h"

namespace svr2011::hctp {
namespace {

// HCTP's picture in a match: 512 x 512 lines. GameRender::Init (0x1fed40) sets it and the flicker filter right before the match is made
// (LoopEndAct 0x1fd738); 640 x 256 is the menus'. With it SD4ViewScreenMatrix(1536) has x 1536 * 512 / 640, y 1536 * 0.9 * 1.13 and its
// axis 32 lines under the middle [C]. The limits below are in these dots and lines: with 256 lines the eye stood at 2/3 of the way.
constexpr float kFx = 1536.0f * 0.8f, kFy = 1536.0f * 0.9f * 1.13f, kAxis = 32.0f, kHalfHigh = 256.0f;
constexpr float kPass = 0.64f, kTurn = 0.03f, kNear = 0.12f;
constexpr float kEase[3] = {0.1f, 0.125f, 0.125f};

struct Fit {
  bool have = false;
  int room = -1, count = 0;
  uint32_t clock = 0;
  float at[3] = {}, to[3] = {}, look[3] = {}, mid[3] = {};
  float wide = 0, high = 0;  // (the box in the picture, for the log)
};
Fit g_fit;

struct Point {
  float x, y, z;
};

void Way(float heading, float down, float* d) {
  d[0] = same::sin(heading) * same::cos(down), d[1] = same::sin(down), d[2] = same::cos(heading) * same::cos(down);
}

// right, down and ahead of a way it looks (sceVu0CameraMatrix, y down)
struct Axes {
  float r[3], u[3], w[3];
  explicit Axes(const float* d) {
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), h = std::max(1e-4f, same::hypot(d[0], d[2]));
    for (int k = 0; k < 3; ++k) w[k] = d[k] / n;
    r[0] = d[2] / h, r[1] = 0, r[2] = -d[0] / h;
    u[0] = w[1] * r[2] - w[2] * r[1], u[1] = w[2] * r[0] - w[0] * r[2], u[2] = w[0] * r[1] - w[1] * r[0];
  }
};

void Start(const float* mid, float feet, float down) {
  g_fit.at[0] = mid[0], g_fit.at[1] = feet - 40.0f, g_fit.at[2] = mid[2] - 70.0f;
  for (int k = 0; k < 3; ++k) g_fit.to[k] = g_fit.at[k];
  Way(0, down, g_fit.look);
  g_fit.count = 0;
}

// One update. turn: the heading it wants; one: a man alone
void Step(const std::vector<Point>& pts, float turn, float down, bool one) {
  float want[3];
  Way(turn, down, want);
  for (int k = 0; k < 3; ++k) g_fit.look[k] += (want[k] - g_fit.look[k]) * kTurn;
  const Axes ax(g_fit.look);
  float e[3] = {g_fit.to[0], g_fit.to[1], g_fit.to[2]}, s = kPass;
  bool out = false;
  const int passes = g_fit.count < 2 ? 20 : 8;
  for (int pass = 0; pass < passes; ++pass) {
    s *= s < 0.01f ? 0.8f : 0.5f;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (const Point& p : pts) {
      const float v[3] = {p.x - e[0], p.y - e[1], p.z - e[2]};
      // (nearer than 1: ours; HCTP divides by what is behind it too)
      const float z = std::max(1.0f, v[0] * ax.w[0] + v[1] * ax.w[1] + v[2] * ax.w[2]);
      const float px = kFx * (v[0] * ax.r[0] + v[1] * ax.r[1] + v[2] * ax.r[2]) / z;
      const float py = kAxis + kFy * (v[0] * ax.u[0] + v[1] * ax.u[1] + v[2] * ax.u[2]) / z;
      x0 = std::min(x0, px), x1 = std::max(x1, px), y0 = std::min(y0, py), y1 = std::max(y1, py);
    }
    const float mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    if (one) {  // (three times as wide, 4 / 3 as tall)
      const float hw = (x1 - mx) * 3, hh = (y1 - my) * 4 / 3;
      x0 = mx - hw, x1 = mx + hw, y0 = my - hh, y1 = my + hh;
    }
    const float w = g_fit.wide = x1 - x0, h = g_fit.high = y1 - y0;
    if (mx > 11) e[0] += 3 * s;
    if (mx < 9) e[0] -= 3 * s;
    if (my > 11) e[1] += 2 * s;
    if (my < 9) e[1] -= 2 * s;
    if (w > 440 || h > 270) e[2] -= 3 * s;
    else if (w < 300 && h < 180) e[2] += 2 * s;
    else if (w < 400 && h < 210) e[2] += s;
    if (pass == 0) out = x0 < -270 || x1 > 270 || y0 < -150 || y1 > 150;
  }
  // (it sets off once the place is far enough away, or they are leaving the picture; under way it goes on)
  bool go = out || g_fit.count < 2;
  for (int k = 0; k < 3; ++k) go = go || g_fit.at[k] != g_fit.to[k];
  if (std::fabs(e[0] - g_fit.to[0]) > 1) g_fit.to[0] = e[0];
  const bool still = std::fabs(e[0] - g_fit.to[0]) <= kNear && std::fabs(e[1] - g_fit.to[1]) <= kNear;
  const float back = e[2] - g_fit.to[2];
  go = go || back < -0.01f || (!still && back > 0.5f);
  for (int k = 0; k < 3; ++k) {
    if (go) g_fit.to[k] = e[k];
    g_fit.at[k] += (g_fit.to[k] - g_fit.at[k]) * kEase[k];
    if (std::fabs(g_fit.to[k] - g_fit.at[k]) <= kNear || g_fit.count < 2) g_fit.at[k] = g_fit.to[k];
  }
  g_fit.count = std::min(g_fit.count + 1, 10);
}

bool Off() {
  static const bool off = [] {
    const char* v = std::getenv("SVR2011_TEST_HCTP_CAMFIT");
    return v && *v == '0';
  }();
  return off;
}

}  // namespace

// 2011's lens: half the picture's height at a distance of 1. The view's object has it in degrees at +80; the backstage camera's builder
// (sub_822F2A38) writes 17 there after every view, a move's own camera another. (Up to build 48 it was taken for 23, measured in a
// picture: the men stood 1.36 times too big.)
float GameLens(const uint8_t* base) {
  const uint32_t cam = Rd32(base + 0x82E3CD4C);
  const float high = cam ? RdF(base + cam + 80) : 0.0f;
  return same::tan((high >= 5.0f && high <= 90.0f ? high : 17.0f) * 0.5f * kPi / 180.0f);
}

bool FitCamera(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, float* eye,
               float* ahead) {
  if (!cp.fit || Off() || count < 1) return false;
  const Room& rm = Cur();
  // (a set without 'zero=': the middle of the room's floor, up to 15 off - 1.4 degrees of heading)
  const float x0 = cp.has_zero ? cp.zero[0] : (rm.area[0] + rm.area[1]) * 0.5f, z0 = cp.has_zero ? cp.zero[1] : 0.0f;
  const float down = (cp.pitch > 0 ? cp.pitch : 22.5f) * kPi / 180.0f;
  std::vector<Point> pts;
  pts.reserve(size_t(count) * 3 + 1);
  const auto add = [&](float x, float y, float z) { pts.push_back({x0 - x, y, z0 - z}); };
  float mid[3] = {}, feet = 0, turn = 0;
  for (int i = 0; i < count; ++i) {
    const float* h = hips[i];
    // his head and his toes (bones 4, 16, 20), unless they are not with his hips yet
    float low = -1e9f;
    constexpr uint32_t kParts[3] = {4, 16, 20};
    constexpr float kRise[3] = {-9.0f, 8.0f, 8.0f};
    for (int k = 0; k < 3; ++k) {
      float q[3] = {h[0], h[1] + kRise[k], h[2]};
      if (const uint32_t b = Rd32(base + who[i] + 112 + 4 * kParts[k]); b >= 0x10000u && b < 0xF0000000u) {
        const float x = RdF(base + b + 48), y = RdF(base + b + 52), z = RdF(base + b + 56);
        if (same::hypot(x - h[0], y - h[1], z - h[2]) < 25.0f) q[0] = x, q[1] = y, q[2] = z;
      }
      add(q[0], q[1], q[2]);
      low = std::max(low, q[1]);
    }
    feet += low / float(count);
    for (int k = 0; k < 3; ++k) mid[k] += h[k] / float(count);
    turn = i ? (turn + x0 - h[0]) / 2 : x0 - h[0];  // (halved as it goes: with three or more the later ones weigh more)
  }
  // Room 31: the forklift while it is driven, 3 ahead of its middle, on the floor (GimmickCamera 0x242620)
  if (HctpRoom() == 31 && g_fork.state == 2) add(g_fork.x + 3.0f * FacingX(g_fork.heading), 0.0f, g_fork.z + 3.0f * FacingZ(g_fork.heading));
  turn = std::clamp(std::clamp(turn, -100.0f, 100.0f) * 0.0016f, -cp.yaw * kPi / 180.0f, cp.yaw * kPi / 180.0f);

  // One step an update: the match's clock, and what goes on after its end
  const uint32_t clock = Rd32(base + kMatchFrames) + g_after_end, gone = clock - g_fit.clock;
  const float jump = same::hypot(mid[0] - g_fit.mid[0], mid[2] - g_fit.mid[2]);
  const bool again = !g_fit.have || g_fit.room != room || clock < g_fit.clock || (gone <= 4 && jump > 30.0f);
  int steps = int(std::min(gone, 120u));  // (many: an area's camera was on; HCTP's own runs on under it [L])
  if (again) {
    const float m[3] = {x0 - mid[0], mid[1], z0 - mid[2]};
    Start(m, feet, down);
    steps = 1;
  }
  for (int i = 0; i < steps; ++i) Step(pts, turn, down, count == 1);
  g_fit.have = true, g_fit.room = room, g_fit.clock = clock;
  for (int k = 0; k < 3; ++k) g_fit.mid[k] = mid[k];

  // Into 2011's lens, a little narrower: the eye goes that much farther along the way it looks, so the men keep their size (a scaled view
  // would do too, but over 1 it burns them white: doorscene.cpp). 'k' 2.5 is HCTP's, more or less of it farther or nearer.
  const float* d = g_fit.look;
  const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  const float deep = std::max(1.0f, ((x0 - mid[0] - g_fit.at[0]) * d[0] + (mid[1] - g_fit.at[1]) * d[1] + (z0 - mid[2] - g_fit.at[2]) * d[2]) / n);
  const float ours = GameLens(base);
  const float in = deep * (1.0f - kHalfHigh / kFy / ours * cp.k / 2.5f);
  float e[3], dir[3];
  for (int k = 0; k < 3; ++k) e[k] = g_fit.at[k] + d[k] / n * in;
  // (2011's axis goes through the middle of the picture, HCTP's 16 lines under it: ours looks that much higher)
  Way(same::atan2(d[0], d[2]), same::atan2(d[1], same::hypot(d[0], d[2])) - same::atan(kAxis / kHalfHigh * ours), dir);
  eye[0] = x0 - e[0], eye[1] = e[1], eye[2] = z0 - e[2];
  ahead[0] = eye[0] - 100.0f * dir[0], ahead[1] = eye[1] + 100.0f * dir[1], ahead[2] = eye[2] - 100.0f * dir[2];
  static uint32_t calls = 0;
  if (UpdateLogOn() && (again || ++calls % 20 == 0))
    UpdateLogNote(fmt::format("camera fit (clock {}): room {} eye ({:.1f}, {:.1f}, {:.1f}) men's middle ({:.1f}, {:.1f}, {:.1f}), {} men, {} "
                              "points, box {:.0f} x {:.0f} of 512 x 512, {:.0f} deep ({:.0f} in 2011's lens, {:.1f} deg high), heading {:.1f} deg, down {:.1f}{}",
                              clock, room, eye[0], eye[1], eye[2], mid[0], mid[1], mid[2], count, pts.size(), g_fit.wide, g_fit.high, deep, deep - in,
                              same::atan(ours) * 360.0f / kPi,
                              same::atan2(d[0], d[2]) * 180.0f / kPi, same::atan2(d[1], same::hypot(d[0], d[2])) * 180.0f / kPi,
                              again ? ", started" : ""));
  return true;
}

void ForgetFit() { g_fit = {}; }

}  // namespace svr2011::hctp
