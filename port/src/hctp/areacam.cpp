// HCTP's fixed cameras (CFixCamera 0x207d10 - 0x2090b0 [C asm]; re_camera.md 3.2): rooms 30, 31, 32 and 35 have areas, each with two or
// three places for a camera. A move with a camera of its own, begun in an area, is shown from one of them; in the backstage
// HCTP plays no move's own camera, only these.
//
//   areacam <x y z> <radius> <eye x y z> <eye x y z> [<eye x y z>]     (hctp.txt, after the room's line; area_cams.py)
//
// It starts on the 4th tick of the act, for the first wrestler who stands in the sphere, and shows him and whoever is in the act
// with him. It ends with his act. The eye stands still and turns with them; the lens starts wide and closes in slowly until they
// take 230 to 245 of 256, half the picture's width: 512 x 512 dots (fitcam.cpp), but it counts those up and down twice, as if they were 256
// lines (0x2088a8 / 0x208938: x / 16, y / 8), so high men and low ones fill it sooner. Off with 6 men.
// 2011's moves have their cameras on the same tracks as HCTP's (y 50 of their motion): 990 of its 4998 acts [C the disc's banks].
#include "hctp/hctp.h"

REX_EXTERN(sub_823941F8);

namespace svr2011::hctp {
namespace {

constexpr uint32_t kMotionBanks = 0x82E3CC40;
constexpr uint32_t kCamTrack = 50;
constexpr int kStartTick = 4;
constexpr float kLensStart = 665.6f, kLensOut = 0.015f, kLensIn = 0.009f;  // (HCTP's projection; its change an update)
constexpr float kTooBig = 245.0f, kTooSmall = 230.0f, kBody = 10.0f;
// (its picture of a projection p: x 0.8 p, y 0.9 * 1.13 p, 256 lines to each side of a middle that lies 32 lines under the picture's)
constexpr float kAcross = 0.8f, kDown = 0.9f * 1.13f, kHalfHigh = 256.0f, kAxis = 32.0f;

struct Clock {
  uint32_t f = 0, act = 0, x = 0;
  float frame = 0;
  int n = 0;
};
Clock g_clock[8];

struct AreaView {
  bool on = false;
  int lead = -1, eye = -1;
  size_t area = 0;
  uint32_t act = 0;
  uint32_t men[8] = {};
  int count = 0, t = 0;
  float at[3] = {}, dir[3] = {}, lens = kLensStart, mid[3] = {}, size = 0;
};
AreaView g_area;
float g_lens = 0.15f;  // (2011's, this update: GameLens)
// (its own random row, started again with the match: a picture never takes a number from RoomRand, which the play draws from)
constexpr uint32_t kSeed = 1;
uint32_t g_draw = kSeed;
int Draw() {
  g_draw = g_draw * 1103515245u + 12345u;
  return int((g_draw >> 16) & 0x7FFF);
}

std::map<std::pair<size_t, size_t>, int> g_last_eye;  // (room, area -> the eye it took last)

bool AllActs() {  // (test aid SVR2011_TEST_HCTP_AREACAM=1: every act starts one; =0: none)
  static const bool all = [] {
    const char* v = std::getenv("SVR2011_TEST_HCTP_AREACAM");
    return v && *v == '1';
  }();
  return all;
}
bool NoActs() {
  static const bool none = [] {
    const char* v = std::getenv("SVR2011_TEST_HCTP_AREACAM");
    return v && *v == '0';
  }();
  return none;
}

// Whether the act's motion has a camera track in the banks its wrestlers' motions come from.
bool HasCamera(PPCContext& ctx, uint8_t* base, uint32_t act, uint32_t x) {
  const uint32_t banks = Rd32(base + kMotionBanks);
  if (!banks) return false;
  const auto saved = ctx;
  ctx.r3.u64 = banks, ctx.r4.u64 = act, ctx.r5.u64 = x, ctx.r6.u64 = kCamTrack, ctx.r7.u64 = 0;
  sub_823941F8(ctx, base);
  const bool has = ctx.r3.u32 != 0;
  ctx = saved;
  return has;
}

void Over(const char* why) {
  UpdateLogNote(fmt::format("area camera over after {} updates: {}", g_area.t, why));
  g_area.on = false;
}

void Begin(size_t area, int lead) {
  const AreaCam& a = Cur().areacams[area];
  g_area = {};
  g_area.on = true, g_area.area = area, g_area.lead = lead, g_area.act = State(lead).act;
  // (the same eye twice running only if the second draw says so too)
  int& last = g_last_eye.try_emplace({g_cur, area}, -1).first->second;
  const int n = int(a.eyes.size());
  int e = Draw() % n;
  if (e == last) e = Draw() % n;
  last = g_area.eye = e;
  const uint32_t f = State(lead).f;
  g_area.men[g_area.count++] = f;
  for (int i = lead + 1; i < 8; ++i)  // (whoever is in the act with him and has a later number: an earlier one would lead)
    if (const FState& s = State(i); s.f && s.paired && s.partner == f) g_area.men[g_area.count++] = s.f;
  for (int k = 0; k < 3; ++k) g_area.at[k] = a.eyes[size_t(e)][size_t(k)], g_area.dir[k] = a.at[k] - g_area.at[k];
  const float len = std::max(1e-3f, std::sqrt(g_area.dir[0] * g_area.dir[0] + g_area.dir[1] * g_area.dir[1] + g_area.dir[2] * g_area.dir[2]));
  for (float& d : g_area.dir) d /= len;
  const std::string text = fmt::format("area camera: room {} area {} eye {} at ({:.1f}, {:.1f}, {:.1f}), fighter {} act {}.{}, {} in it", HctpRoom(),
                                       area + 1, e + 1, g_area.at[0], g_area.at[1], g_area.at[2], lead, g_area.act, State(lead).x, g_area.count);
  REXLOG_INFO("hctp: {}", text);
  UpdateLogNote(text);
}

// One update of the view: how big they are in the picture, the turn, the lens.
bool Follow(uint8_t* base) {
  float mid[3] = {}, lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
  float bx = 0, by = 0, br = 0, biggest = 0;  // (the circle round them all, in the picture)
  const float* d = g_area.dir;
  const float h = std::max(1e-4f, same::hypot(d[0], d[2]));
  const float r[3] = {d[2] / h, 0, -d[0] / h};
  const float u[3] = {d[1] * r[2] - d[2] * r[1], d[2] * r[0] - d[0] * r[2], d[0] * r[1] - d[1] * r[0]};
  int n = 0;
  for (int i = 0; i < g_area.count; ++i) {
    float c[3];
    if (Slot(base, g_area.men[i]) < 0 || !HipsOf(base, g_area.men[i], c)) continue;
    const float v[3] = {c[0] - g_area.at[0], c[1] - g_area.at[1], c[2] - g_area.at[2]};
    const float z = std::max(1.0f, v[0] * d[0] + v[1] * d[1] + v[2] * d[2]);
    const float x = kAcross * g_area.lens * (v[0] * r[0] + v[2] * r[2]) / z, y = 2 * kDown * g_area.lens * (v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) / z;
    const float s = kAcross * g_area.lens * kBody / z;
    biggest = std::max(biggest, s);
    const float apart = same::hypot(x - bx, y - by);
    if (!n || apart + br <= s) bx = x, by = y, br = s;
    else if (apart + s > br) {
      const float all = (br + s + apart) / 2, t = (all - br) / apart;
      bx += (x - bx) * t, by += (y - by) * t, br = all;
    }
    for (int k = 0; k < 3; ++k) mid[k] += c[k];
    lo[0] = std::min(lo[0], c[0]), hi[0] = std::max(hi[0], c[0]), lo[1] = std::min(lo[1], c[2]), hi[1] = std::max(hi[1], c[2]);
    ++n;
  }
  if (!n) return false;
  float len = 0, to[3];
  for (int k = 0; k < 3; ++k) mid[k] /= float(n), to[k] = g_area.dir[k] + (mid[k] - g_area.at[k]), len += to[k] * to[k];
  len = std::sqrt(len);
  if (len > 1e-3f)
    for (int k = 0; k < 3; ++k) g_area.dir[k] = to[k] / len;
  // (at least this much of the biggest one's: close together 1.3, 15 apart and more 1.7)
  if (br < 1.7f * biggest) {
    const float spread = std::max(hi[0] - lo[0], hi[1] - lo[1]);
    br = biggest * (1.3f + 0.4f * std::clamp((spread - 5.0f) / 10.0f, 0.0f, 1.0f));
  }
  if (br > kTooBig) g_area.lens -= g_area.lens * kLensOut;
  if (br < kTooSmall) g_area.lens += g_area.lens * kLensIn;
  g_area.size = br;
  for (int k = 0; k < 3; ++k) g_area.mid[k] = mid[k];
  return true;
}

}  // namespace

bool AreaCamOn() { return g_area.on; }

void ForgetAreaCam() {
  g_area = {};
  for (Clock& c : g_clock) c = {};
  g_last_eye.clear();
  g_draw = kSeed;
}

// Once an update, after ReadStates (hctp_room.cpp).
void UpdateAreaCam(PPCContext& ctx, uint8_t* base) {
  int men = 0;
  for (int i = 0; i < 8; ++i) {
    const FState& s = State(i);
    Clock& c = g_clock[i];
    if (!s.f) {
      c = {};
      continue;
    }
    ++men;
    // (the same act again: its motion starts over)
    if (c.f != s.f || c.act != s.act || c.x != s.x || s.frame + 1.0f < c.frame) c.n = 0;
    c.f = s.f, c.act = s.act, c.x = s.x, c.frame = s.frame;
    if (c.n < 1000) c.n += Cur().steps;
  }
  if (g_area.on) {
    const FState& s = State(g_area.lead);
    const bool same = s.f == g_area.men[0] && s.act == g_area.act;
    if (DoorSceneActive() || ArrivalActive()) Over("a door");
    else if (!same) Over(fmt::format("fighter {} is in act {} now", g_area.lead, s.act).c_str());
  }
  if (!g_area.on && !NoActs() && men < 6 && !Cur().areacams.empty() && !DoorSceneActive() && !ArrivalActive()) {
    for (size_t a = 0; a < Cur().areacams.size() && !g_area.on; ++a)
      for (int i = 0; i < 8 && !g_area.on; ++i) {
        const FState& s = State(i);
        const Clock& c = g_clock[i];
        if (!s.f || c.n < kStartTick || c.n >= kStartTick + std::max(1, Cur().steps)) continue;
        const AreaCam& q = Cur().areacams[a];
        const float dx = s.px - q.at[0], dy = s.py - q.at[1], dz = s.pz - q.at[2];
        if (!(dx * dx + dy * dy + dz * dz < q.r * q.r)) continue;
        // (a room act of ours has none here: HCTP's own cameras of those acts are not converted)
        if (!AllActs() && !HasCamera(ctx, base, s.act, s.x)) continue;
        Begin(a, i);
      }
  }
  if (!g_area.on) return;
  g_lens = GameLens(base);
  for (int k = 0; k < std::max(0, Cur().steps) && g_area.on; ++k)
    if (!Follow(base)) Over("nobody left in it");
  g_area.t += Cur().steps;
  if (g_area.on && g_area.t % 20 == 0)
    UpdateLogNote(fmt::format("area camera: update {} dir ({:.2f}, {:.2f}, {:.2f}) men at ({:.1f}, {:.1f}, {:.1f}) size {:.0f} lens {:.0f}, 2011's {:.3f}, scaled {:.2f}", g_area.t,
                              g_area.dir[0], g_area.dir[1], g_area.dir[2], g_area.mid[0], g_area.mid[1], g_area.mid[2], g_area.size, g_area.lens,
                              g_lens, g_area.lens * kDown / kHalfHigh * g_lens));
}

// The view it wants -> false: none.
bool AreaCamView(float* eye, float* dir, float* zoom) {
  if (!g_area.on) return false;
  float z = g_area.lens * kDown / kHalfHigh * g_lens;  // (as much of the place top to bottom as HCTP shows)
  // (what it looks at stands 32 lines under the middle in HCTP's: ours looks that much higher)
  const float* d = g_area.dir;
  const float flat = std::max(1e-4f, same::hypot(d[0], d[2])), up = same::atan2(d[1], flat) - same::atan(kAxis / (kDown * g_area.lens));
  for (int k = 0; k < 3; ++k) eye[k] = g_area.at[k];
  dir[0] = d[0] / flat * same::cos(up), dir[1] = same::sin(up), dir[2] = d[2] / flat * same::cos(up);
  // (over 1 a scaled view burns the men white: the eye goes that much nearer instead, as in a door's shot)
  if (z > 1.0f) {
    const float deep = (g_area.mid[0] - eye[0]) * dir[0] + (g_area.mid[1] - eye[1]) * dir[1] + (g_area.mid[2] - eye[2]) * dir[2];
    for (int k = 0; k < 3; ++k) eye[k] += dir[k] * std::max(0.0f, deep) * (1.0f - 1.0f / z);
    z = 1.0f;
  }
  *zoom = z;
  return true;
}

}  // namespace svr2011::hctp
