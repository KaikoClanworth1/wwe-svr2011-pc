// HCTP rooms: HCTP's in-match camera behaviour (re_camera.md, 18 Dec) on 2011's follow camera.
//
// HCTP has no limits to copy: what keeps a room's backsides out of view is its fixed heading - the eye on the camera
// side (our +z), looking toward -z, its yaw following the wrestlers' x by at most 9.2 degrees - a fixed pitch of
// 11.25 degrees, and the 'w' layers it never draws in play (step 1a, settled by a test shot first). Here, step 1b:
// the heading and pitch, put on the view 2011's follow camera has just made; step 2: the distance from HCTP's fit to
// the wrestlers' spacing (the room's 'cam' line, CamParams in hctp.h), eased at
// HCTP's 0.12 a frame and snapped after a room change; the close-eye aim and the arrival's look are this too now.
//
// What it aims at is ours to steady: 2011's body place (+304) is his feet right after the core places him and his hips once
// the game has moved him, up to 10 apart from one frame to the next while a vehicle carries one man and pushes another
// aside - and the aim was taken as it came. So WHILE SOMEONE RIDES, and only then: the vehicle's place for the rider; for the
// others the body, and while it is still where the core put it, his hips as they were before that (HeldAtPlace); and the aim
// eased too. With nobody riding it is build 37's camera to the bit (builds 39 and 40 changed that one as well: a dip, then a
// sideways nudge while walking); what is left of the ride's aim when he gets off fades out over it.
// Getting on and off count as riding, and a few views after: the get-off's first update has him at his feet, the fade took its
// start from that and threw the aim 6 past the next one [C build 41 t41_ffbike u 1859-1861].
// (Potential: the user's flickering screen on the bike, cart and forklift, 23 Dec; the flips are in the logs, not seen.)
//
// Only in an HCTP room's normal play: not during a door shot (or SVR2011_TEST_HCTP_VIEW), and only for views the
// follow camera builds (the backstage camera's frame, or kFollowBuild's call) - 2011's move, finisher, entrance,
// replay and cut-scene cameras build theirs elsewhere and pass untouched [L: the builders are logged, once each,
// until the SVR2011_TEST_CAM_LR run lists them]. The free camera rebuilds the view after this (free_cam.cpp).
#include <atomic>
#include <functional>
#include <thread>

#include "hctp/hctp.h"

#include "backstage_access.h"
#include "backstage_match.h"
#include "frame_rate.h"
#include "free_cam.h"
#include "match_sum.h"
#include "match_types.h"
#include "sym/sym.h"
#include "sym/sym_camera.h"

namespace svr2011::hctp {
CamParams SymParams(int room) {
  const auto it = g_cam_params.find(room);
  return it != g_cam_params.end() ? it->second : CamParams{};
}

namespace {

constexpr float kYawPerX = 0.0016f;                // rad a unit of the men's mean x off the room's centre [C]
constexpr float kYawX = 100.0f;                    // (that x held to +-100 [C])
constexpr float kTargetUp = 3.0f;                  // (aimed 3 above the bodies' centre)
// (HCTP backs off until both men fit, no bound [C re_camera.md 2.2]; the cam lines' 300 / 260 indoors are guesses from
// the rooms' depth and lost a man from 110 apart on: pl9 room 31, the player on the forklift 141 from the CPU, at 300.
// So every room may go this far, as the rooms outdoors do)
constexpr float kFarthest = 450.0f;
constexpr float kAimEase = 0.25f;                  // (ours: HCTP takes its aim at once)
constexpr float kLagKeep = 0.85f;                  // (after a ride: what is left of its aim, a view on)
constexpr float kHips = 8.0f;
constexpr int kAfterRide = 4;                      // (views: what a ride's end places is read at his feet for one or two)
// (as he gets on or off a ride his place jumps to where the next act has him, up to 11 in a view, at times back again in the
// next one [C t42_walk42 u 408-409, 487, 1079]; ridden, thrown or on foot a view's step is 2.9 at most.
// Such a jump is taken out of his point and let back in slowly: one that comes back is never seen)
constexpr float kJumpMan = 4.0f, kFarMan = 30.0f, kSlipKeep = 0.9f;  // [G]
constexpr uint32_t kFollowBuild = 0x82228894;      // (sub_822285F0's call of sub_82227150 - free_cam.cpp)

struct ManPoint {
  uint32_t f = 0;
  float at[3] = {}, pace[3] = {}, slip[3] = {}, last[3] = {};  // (last: his step of the view before)
  int jumps = 0, off = 0;  // (views in a row that counted as jumps; views his point is far from him: the log)
};
struct CamState {
  ManPoint men[8];
  bool have = false;
  int room = -1;
  float eye[3] = {}, target[3] = {}, raw[3] = {};  // (target: as eased; raw: as it came)
  float lag[3] = {};                               // (target less raw, from the last ride)
  bool rode = false;
  int after = 0;  // (views since the last ride still taken steadied)
  uint32_t frame = 0;
  int snap = 0;
};
CamState g_cam;
// (HCTP's shake [C asm CCamaraYurasu 0x1b32c0]: the picture down and up by 0.9 x cos(67.5 deg x i) x (1 - 0.07 i), i = 0 .. 12,
// one an update, wherever the camera stands. The world moved down is the eye moved up; which way it looks stays)
constexpr int kShakes = 13;
std::vector<int> g_shakes;  // (each one's i; below 0: it waits)
float g_shake = 0;          // (this update's, y down)

// A SYM room ('game sym'): SYM's own two match cameras (sym/sym_camera.h). The match's own takes one step in each update of the match
// (UpdateSymCamera), as SYM's does after its men and weapons and also under a fixed camera, and turns the stick of the rooms whose
// camera goes round: online both games have the same one. A picture only shows it, a step further where it has the men a step further.
// They run on SYM's places: the room turned half round about its zero point, or about the point the camera turns round.
struct SymView {
  bool have = false, turns = false;
  int room = -1;
  uint32_t frame = 0;
  sym::MatchCam cam;
  struct {
    uint32_t f = 0;
    float up = 0;             // his hips from his place, as last seen: a man just placed has none
    bool framed = false;      // counted in the last update, and where
    float x = 0, z = 0;
  } hips[8];
};
SymView g_sym;
const AtMatchStart g_fresh_sym([] { g_sym = {}; });

bool IsSym(const Room& r) { return r.game && std::strcmp(r.game->name, "sym") == 0; }

struct SymZeroAt {
  float x, z;
  explicit SymZeroAt(const CamParams& cp) : x(cp.turns ? cp.pivot[0] : cp.zero[0]), z(cp.turns ? cp.pivot[2] : cp.zero[1]) {
    if (!cp.turns && !cp.has_zero) x = (Cur().area[0] + Cur().area[1]) * 0.5f;  // (sets of before 'zero=': a world's room middle)
  }
};

// hips: ours -> the men as SYM's camera takes them, and their middle (ours)
void SymMen(uint8_t* base, const SymZeroAt& o, const uint32_t* who, const float (*hips)[3], int count, sym::CamMan* men, float mid[3]) {
  for (int k = 0; k < 3; ++k) mid[k] = 0;
  for (int i = 0; i < count; ++i) {
    sym::CamMan& m = men[i];
    const auto put = [&](float* to, float x, float y, float z) { to[0] = o.x - x, to[1] = y, to[2] = o.z - z; };
    const float* h = hips[i];
    put(m.root, h[0], h[1], h[2]);
    put(m.head, h[0], h[1] - 9.0f, h[2]);
    put(m.toe[0], h[0], h[1] + kHips, h[2]), put(m.toe[1], h[0], h[1] + kHips, h[2]);
    // (his own head and toes, unless they are not with his hips yet)
    constexpr uint32_t kParts[3] = {4, 16, 20};
    float* const to[3] = {m.head, m.toe[0], m.toe[1]};
    for (int k = 0; k < 3; ++k)
      if (const uint32_t p = Rd32(base + who[i] + 112 + 4 * kParts[k]); p >= 0x10000u && p < 0xF0000000u) {
        const float x = RdF(base + p + 48), y = RdF(base + p + 52), z = RdF(base + p + 56);
        if (same::hypot(x - h[0], y - h[1], z - h[2]) < 25.0f) put(to[k], x, y, z);
      }
    for (int k = 0; k < 3; ++k) mid[k] += h[k] / float(count);
  }
}

// -> the eye and what lies 100 ahead of it, ours; dir: SYM's way through the middle of the picture
void SymSees(const sym::MatchCam& cam, const SymZeroAt& o, float eye[3], float ahead[3], float dir[3]) {
  float e[3];
  cam.View(e, dir);
  eye[0] = o.x - e[0], eye[1] = e[1], eye[2] = o.z - e[2];
  ahead[0] = eye[0] - 100.0f * dir[0], ahead[1] = eye[1] + 100.0f * dir[1], ahead[2] = eye[2] - 100.0f * dir[2];
}

// The picture's. men: hips, ours, as drawn; nothing in here is kept. false: no men
bool SymPicture(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, float eye[3],
                float ahead[3]) {
  if (count < 1) return false;
  const SymZeroAt o(cp);
  sym::CamMan men[8];
  float mid[3], dir[3];
  SymMen(base, o, who, hips, count, men, mid);
  sym::MatchCam cam = g_sym.cam;
  int steps = 1;
  if (!g_sym.have || g_sym.room != room || g_sym.turns != cp.turns) {  // (before the bell, or under an arrival's black)
    cam.Start(men, count, cp.turns, cp.pivot[1], cp.slow);
    steps = 3;  // (settled)
  } else if (!Rd32(base + 0x82E3DF20)) {
    // (decided, the match's frames stand and the men go on; else a match that stands, or a picture made twice, has them where they were)
    const uint32_t frame = Rd32(base + kMatchFrames);
    steps = frame > g_sym.frame ? int(std::min(frame - g_sym.frame, 4u)) : 0;
  }
  for (int i = 0; i < steps; ++i) cam.Step(men, count);
  SymSees(cam, o, eye, ahead, dir);
  return true;
}

// SYM's camera leaves out a man its train has hidden: CTrainMove::SetDispFlag (0x29a070) clears bit 4 of his +0x178, 60 updates after the
// train left, and sets it again at update 360 of the next one's way in; IsReflected (0x170360) counts nobody without it [c]. Ours: train.cpp
// clears his show word (+476) in just that time. OnTrain is false in every room but SYM's Station.
bool RodeOff(uint8_t* base, uint32_t f) { return sym::OnTrain(f) && !Rd32(base + f + 476); }
bool AnyLeft(uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, i); f && Rd32(base + f + 304) && !RodeOff(base, f)) return true;
  return false;
}

// The men where the match has them after its update: their bodies, or for a man just placed where his hips were from his place.
// left: without who rode off. moved: how far the one went who moved least of those counted in the last update too, in x / z (1e9: none was)
int SymHips(uint8_t* base, bool left, uint32_t who[8], float hips[8][3], float* moved) {
  int n = 0;
  *moved = 1e9f;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i), body = f ? Rd32(base + f + 304) : 0;
    auto& kept = g_sym.hips[i];
    if (!body) {
      kept = {};
      continue;
    }
    if (kept.f != f) kept = {}, kept.f = f, kept.up = -kHips;
    if (left && RodeOff(base, f)) {
      kept.framed = false;
      continue;
    }
    float* const h = hips[n];
    const float py = RdF(base + f + 292);
    float off[3];
    const bool held = HeldAtPlace(base, f, off);
    for (uint32_t k = 0; k < 3; ++k) h[k] = held ? RdF(base + f + 288 + 4 * k) + off[k] : RdF(base + body + 4 * k);
    if (std::fabs(h[1] - py) < 0.05f) h[1] = py + kept.up;
    else if (std::fabs(h[1] - py) < 25.0f) kept.up = h[1] - py;
    if (kept.framed) *moved = std::min(*moved, same::hypot(h[0] - kept.x, h[2] - kept.z));
    kept.framed = true, kept.x = h[0], kept.z = h[2];
    who[n++] = f;
  }
  return n;
}

}  // namespace

void HctpCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir, bool backstage_frame) {
  if (!HctpRoomActive() || !Cur().loaded || !HctpArenaLive(base) || !eye || !dir) return;
  if (WinnerView(base, eye, dir)) return;  // (the winner's scene: victory.cpp)
  if (!backstage_frame && lr != kFollowBuild) {
    static uint32_t seen[16] = {};
    static int n = 0;
    bool found = false;
    for (int i = 0; i < n; ++i) found = found || seen[i] == lr;
    if (!found && n < 16) {
      seen[n++] = lr;
      UpdateLogNote(fmt::format("camera: a view built from {:08X} left as 2011 made it", lr));
    }
    return;
  }
  // (what it frames: every wrestler alike - their bodies' centre - and how far apart they are, in x / z)
  float t[3] = {}, px[8], pz[8], hips[8][3], ylo = 1e9f, yhi = -1e9f;
  uint32_t who[8] = {};
  int count = 0;
  const bool ride = RideInUse();
  if (ride) g_cam.after = kAfterRide;
  else if (g_cam.after > 0) --g_cam.after;
  const bool riders = ride || g_cam.after > 0;
  std::string men;  // (the log: each man's point from his place)
  const bool left = IsSym(Cur()) && AnyLeft(base);
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, i))
      if (Rd32(base + f + 304) && !(left && RodeOff(base, f)) && !AnywhereBeaten(base, f)) {
        float c[3] = {RdF(base + f + 288), RdF(base + f + 292) - kHips, RdF(base + f + 296)};
        // (a man dragged, thrown off or in the cart: where his body is. RiderPlace had him at the bike while dragged and from the
        // throw's first update on behind it: hops of 6 to 10 at each pull and throw [C t42_far42])
        if (riders && CarriedBody(f, &c[0], &c[2])) {
          if (UpdateLogOn()) men += fmt::format(" {}:carried {:.1f},{:.1f}", i, c[0] - RdF(base + f + 288), c[2] - RdF(base + f + 296));
        } else if (riders && RiderPlace(f, &c[0], &c[1], &c[2])) c[1] -= kHips;
        else {
          const uint32_t body = Rd32(base + f + 304);
          float off[3];
          const bool held = riders && HeldAtPlace(base, f, off);
          for (uint32_t k = 0; k < 3; ++k) c[k] = held ? RdF(base + f + 288 + 4 * k) + off[k] : RdF(base + body + 4 * k);
          // (just placed - every act of ours starts so - his hips' height not known: on foot as in the last view, else a standing
          // man's. Without it the aim dipped 4.4 and came back 6 as a climb began [C t43_room31 u 3221])
          // The last view's only if he is where he was then: a door puts him on another floor (31 -> 30, from 0 up to -30: his hips stayed
          // 21 under his feet, and so for as long as he stood [C tm1_photo37 u 851-919]). Hips are over the feet, never under them
          const float py = RdF(base + f + 292), ly = g_cam.men[i].at[1];
          const bool there = g_cam.have && g_cam.room == Cur().number && g_cam.men[i].f == f && ly < py + 1.0f && ly > py - 25.0f &&
                             same::hypot(c[0] - g_cam.men[i].at[0], c[2] - g_cam.men[i].at[2]) < 25.0f;
          if (std::fabs(RdF(base + body + 4) - py) < 0.05f && c[1] > py - 1.0f) c[1] = !riders && there ? ly : py - kHips;
          if (UpdateLogOn())
            men += fmt::format(" {}:{}{:.1f},{:.1f},{:.1f}", i, held ? "held " : "", c[0] - RdF(base + f + 288), c[1] - RdF(base + f + 292),
                               c[2] - RdF(base + f + 296));
        }
        ManPoint& m = g_cam.men[i];
        float off2 = 0, far2 = 0;
        for (int k = 0; k < 3; ++k) {
          const float step = c[k] - m.at[k];
          off2 += (step - m.pace[k]) * (step - m.pace[k]), far2 += step * step;
        }
        if (m.f != f || !g_cam.have || far2 > kFarMan * kFarMan) {
          m = {};
          m.f = f;
        } else {
          bool jumped = riders && off2 > kJumpMan * kJumpMan;
          // (a jump is one step. The next one like it, or a fourth in a row, is his new pace: a man who fell 8.6 in his last update and
          // then lay still "jumped" against that pace in every view until nobody rode any more, and his point went 90 under him - the
          // camera stood five times too far away for the rest of the match [C m5 tm5_bikelane2_camera u 2276])
          float again2 = 0;
          for (int k = 0; k < 3; ++k) again2 += (c[k] - m.at[k] - m.last[k]) * (c[k] - m.at[k] - m.last[k]);
          if (jumped && (m.jumps >= 3 || (m.jumps > 0 && again2 <= kJumpMan * kJumpMan))) jumped = false;
          m.jumps = jumped ? m.jumps + 1 : 0;
          for (int k = 0; k < 3; ++k) {
            const float step = c[k] - m.at[k];
            m.last[k] = step;
            m.slip[k] = riders ? m.slip[k] * kSlipKeep : 0.0f;
            if (jumped) m.slip[k] += m.pace[k] - step;
            else m.pace[k] = step;
          }
          if (jumped && UpdateLogOn()) men += fmt::format(" {}:jump {:.1f}", i, std::sqrt(off2));
          const float slip = std::sqrt(m.slip[0] * m.slip[0] + m.slip[1] * m.slip[1] + m.slip[2] * m.slip[2]);
          m.off = slip > 12.0f ? m.off + 1 : 0;
          if (m.off % 60 == 30 && UpdateLogOn())
            UpdateLogNote(fmt::format("camera: fighter {}'s point is {:.0f} from him, for {} views now", i, slip, m.off));
        }
        for (int k = 0; k < 3; ++k) m.at[k] = c[k], c[k] += m.slip[k];
        for (uint32_t k = 0; k < 3; ++k) t[k] += c[k];
        px[count] = c[0], pz[count] = c[2], who[count] = f;
        for (int k = 0; k < 3; ++k) hips[count][k] = c[k];
        ylo = std::min(ylo, c[1]), yhi = std::max(yhi, c[1]);
        ++count;
      }
  if (!count) return;
  const Room& rm0 = Cur();
  const int number = rm0.number ? rm0.number : HctpRoom();
  const CamParams cp = SymParams(number);
  // (a SYM room: SYM's own camera; else HCTP's own framing, only with 'fit=1'; what follows is ours, by the distance between them.
  // What it keeps of a ride - 'after' - and of the men goes on: only our own easing starts anew after such a room)
  const bool is_sym = IsSym(rm0);
  if (float e[3], a[3]; is_sym ? SymPicture(base, cp, number, who, hips, count, e, a) : FitCamera(base, cp, number, who, hips, count, e, a)) {
    g_cam.have = true, g_cam.room = rm0.number, g_cam.frame = Rd32(base + kMatchFrames), g_cam.rode = false, g_cam.snap = 2;
    for (float& v : g_cam.lag) v = 0;
    for (uint32_t k = 0; k < 3; ++k) {
      g_cam.eye[k] = e[k], g_cam.target[k] = a[k], g_cam.raw[k] = a[k];
      WrF(base + eye + 4 * k, e[k]), WrF(base + dir + 4 * k, (a[k] - e[k]) / 100.0f);
    }
    SoundEar(e[0], e[1], e[2]);
    if (g_shake != 0.0f) WrF(base + eye + 4, e[1] - g_shake);
    return;
  }
  if (is_sym) return;
  float spacing = 0;
  for (int a = 0; a < count; ++a)
    for (int b = a + 1; b < count; ++b) spacing = std::max(spacing, same::hypot(px[a] - px[b], pz[a] - pz[b]));
  if (count < 2) spacing = cp.solo;
  // (and their height difference: the picture is 9 / 16 as tall as wide, so a man up on a crate needs the room of a
  // spacing 16 / 9 his height over the other - cam_f100_sheet, room 30: one on the crates at the top edge)
  if (count >= 2) spacing = std::max(spacing, (yhi - ylo) * 16.0f / 9.0f);
  const float yaw_max = cp.yaw * kPi / 180.0f, pitch = (cp.pitch > 0 ? cp.pitch : 11.25f) * kPi / 180.0f;
  for (float& v : t) v /= float(count);
  t[1] -= kTargetUp;
  // (the heading: +z, turned by the men's mean x off the room's centre; the pitch fixed; the distance 2011's own)
  const Room& rm = rm0;
  const float mx = std::clamp(t[0] - (rm.area[0] + rm.area[1]) * 0.5f, -kYawX, kYawX);
  const float h = std::clamp(-mx * kYawPerX, -yaw_max, yaw_max);
  const float ex = RdF(base + eye), ey = RdF(base + eye + 4), ez = RdF(base + eye + 8);
  const float d2011 = std::sqrt((ex - t[0]) * (ex - t[0]) + (ey - t[1]) * (ey - t[1]) + (ez - t[2]) * (ez - t[2]));
  // (step 2: the distance HCTP's fit gives for their spacing, not 2011's)
  const float d = std::clamp((spacing + cp.pad) * cp.k, cp.dmin, std::max(cp.dmax, kFarthest));
  float want[3] = {t[0] + d * same::sin(h) * same::cos(pitch), t[1] - d * same::sin(pitch),
                   t[2] + d * same::cos(h) * same::cos(pitch)};
  // (eased at 0.12 a frame; snapped a few frames after a room change, a door's arrival or a jump of what it frames)
  const uint32_t frame = Rd32(base + kMatchFrames);
  const float jump = g_cam.have ? same::hypot(t[0] - g_cam.raw[0], t[2] - g_cam.raw[2]) : 1e9f;
  if (!g_cam.have || g_cam.room != rm.number || jump > 30.0f || frame < g_cam.frame || frame - g_cam.frame > 8) g_cam.snap = 2;
  const float hop = g_cam.have ? same::hypot(jump, t[1] - g_cam.raw[1]) : 0.0f;
  float e[3], raw[3] = {t[0], t[1], t[2]};
  const char* how = "eased";
  if (g_cam.snap > 0) {
    --g_cam.snap;
    for (int k = 0; k < 3; ++k) e[k] = want[k];
    how = "snapped";
  } else {
    for (int k = 0; k < 3; ++k) e[k] = g_cam.eye[k] + (want[k] - g_cam.eye[k]) * cp.ease;
  }
  if (how[0] == 's') {
    for (float& v : g_cam.lag) v = 0;
  } else if (riders) {
    for (int k = 0; k < 3; ++k) t[k] = g_cam.target[k] + (raw[k] - g_cam.target[k]) * kAimEase, g_cam.lag[k] = t[k] - raw[k];
  } else {
    for (int k = 0; k < 3; ++k) {
      float& v = g_cam.lag[k];
      if (g_cam.rode) v = g_cam.target[k] - raw[k];
      if (v == 0.0f) continue;
      v *= kLagKeep;
      if (std::fabs(v) < 0.02f) v = 0.0f;
      t[k] = raw[k] + v;
    }
  }
  g_cam.rode = riders;
  g_cam.have = true, g_cam.room = rm.number, g_cam.frame = frame;
  for (int k = 0; k < 3; ++k) g_cam.eye[k] = e[k], g_cam.target[k] = t[k], g_cam.raw[k] = raw[k];
  SoundEar(e[0], e[1], e[2]);  // (the place sounds' listener: audio.cpp)
  const float dx = t[0] - e[0], dy = t[1] - e[1], dz = t[2] - e[2], len = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (!(len > 1e-3f)) return;
  WrF(base + eye, e[0]), WrF(base + eye + 4, e[1]), WrF(base + eye + 8, e[2]);
  if (g_shake != 0.0f) WrF(base + eye + 4, e[1] - g_shake);
  WrF(base + dir, dx / len), WrF(base + dir + 4, dy / len), WrF(base + dir + 8, dz / len);
  // (each view while someone rides, and whenever what it aims at hops: a flicker is between two frames)
  if (UpdateLogOn() && (riders || hop > 3.0f))
    UpdateLogNote(fmt::format("cam view: frame {} eye {:.2f},{:.2f},{:.2f} aim {:.2f},{:.2f},{:.2f} raw {:.2f},{:.2f},{:.2f} hop {:.2f} {} men{}",
                              frame, e[0], e[1], e[2], t[0], t[1], t[2], raw[0], raw[1], raw[2], hop, how, men));
  // (every 20th view it sets - not by the match clock: b21, the notes stopped after the intro's frame 0)
  static uint32_t calls = 0;
  if (++calls % 20 == 0 && UpdateLogOn())
    UpdateLogNote(fmt::format("camera (frame {}): eye ({:.1f}, {:.1f}, {:.1f}) target ({:.1f}, {:.1f}, {:.1f}) - clamped by HCTP heading "
                              "{:.1f} deg, pitch {:.2f}, distance {:.1f} from spacing {:.1f} ({}; 2011's {:.1f}, its eye ({:.1f}, "
                              "{:.1f}, {:.1f})), {}",
                              frame, e[0], e[1], e[2], t[0], t[1], t[2], h * 180.0f / kPi, pitch * 180.0f / kPi, d, spacing,
                              cp.from_line ? "cam line" : "defaults", d2011, ex, ey, ez, how));
}

bool LastView(float eye[3], float target[3]) {
  for (int k = 0; k < 3; ++k) eye[k] = g_cam.eye[k], target[k] = g_cam.target[k];
  return g_cam.have;
}

void ShakeView(int wait) {
  g_shakes.push_back(-wait);
  UpdateLogNote(fmt::format("camera: a shake in {} updates", wait));
}

void UpdateShake() {
  g_shake = 0;
  for (size_t k = 0; k < g_shakes.size();) {
    const int i = g_shakes[k]++;
    if (i >= kShakes) {
      g_shakes.erase(g_shakes.begin() + std::ptrdiff_t(k));
      continue;
    }
    if (i >= 0) g_shake += 0.9f * same::cos(float(i) * 67.5f * kPi / 180.0f) * (1.0f - 0.07f * float(i));
    ++k;
  }
}

float ViewShake() { return g_shake; }

void ForgetCamera() {
  g_cam = {}, g_sym = {}, g_shakes.clear(), g_shake = 0;
  ForgetFit();
}
void RestartSymCamera() { g_sym.have = false; }

bool SymCameraSide(float* dx, float* dz) {
  if (!g_sym.have || !IsSym(Cur())) return false;
  float e[3], d[3];
  g_sym.cam.View(e, d);
  const float l = same::hypot(d[0], d[2]);
  if (l < 0.01f) return false;
  return *dx = d[0] / l, *dz = d[2] / l, true;  // (its look, turned half round as our rooms are, and back again: SymSees)
}

// Once an update of the match, after everything in the room has moved. SYM takes its match camera away at a gate and at the train's trip
// (StopCamGame) and makes a new one where they arrive; its stick keeps the last heading meanwhile (g_cam20_y: only CCamGame20 writes it,
// and only its rooms add it to the stick, IsRotCamera).
void UpdateSymCamera(uint8_t* base) {
  const Room& rm = Cur();
  if (!IsSym(rm)) return;
  const int room = rm.number ? rm.number : HctpRoom();
  const CamParams cp = SymParams(room);
  if (!cp.turns) g_stick_way = kPi;
  if (rm.steps <= 0 || DoorSceneActive() || g_going.door || ArrivalActive()) return;
  const SymZeroAt o(cp);
  uint32_t who[8];
  float hips[8][3], mid[3];
  const bool left = AnyLeft(base);
  if (!left && g_sym.have && g_sym.room == room && g_sym.turns == cp.turns) return;  // (everybody rode off: it stays where it is)
  float moved;
  const int count = SymHips(base, left, who, hips, &moved);
  if (count < 1) return;
  sym::CamMan men[8];
  SymMen(base, o, who, hips, count, men, mid);
  // (anew when all of them were put elsewhere. Not when a man rides off or is back: SYM's goes on from where it is)
  const bool again = !g_sym.have || g_sym.room != room || g_sym.turns != cp.turns || moved > 30.0f;
  if (again) g_sym.cam.Start(men, count, cp.turns, cp.pivot[1], cp.slow);
  for (int i = 0; i < (again ? 1 : rm.steps); ++i) g_sym.cam.Step(men, count);
  g_sym.have = true, g_sym.room = room, g_sym.turns = cp.turns, g_sym.frame = Rd32(base + kMatchFrames);
  // (our rooms are turned half round: up on the stick is up the turning picture)
  if (cp.turns) g_stick_way = g_sym.cam.heading > 0 ? g_sym.cam.heading - kPi : g_sym.cam.heading + kPi;
  static uint32_t calls = 0;
  if (UpdateLogOn() && (again || ++calls % 20 == 0)) {
    float eye[3], ahead[3], d[3], apart = 0;
    SymSees(g_sym.cam, o, eye, ahead, d);
    for (int a = 0; a < count; ++a)
      for (int b = a + 1; b < count; ++b) apart = std::max(apart, std::hypot(hips[a][0] - hips[b][0], hips[a][2] - hips[b][2]));
    UpdateLogNote(fmt::format("sym camera (frame {}): room {} {} eye ({:.1f}, {:.1f}, {:.1f}) men's middle ({:.1f}, {:.1f}, {:.1f}) {} men {:.0f} "
                              "apart, {:.0f} away, heading {:.1f} deg, down {:.1f}, size {:.0f}{}",
                              g_sym.frame, room, cp.turns ? "turns" : "holds", eye[0], eye[1], eye[2], mid[0], mid[1], mid[2], count, apart,
                              std::hypot(eye[0] - mid[0], eye[2] - mid[2]), std::atan2(-d[0], -d[2]) * 180.0f / kPi,
                              std::asin(std::clamp(d[1], -1.0f, 1.0f)) * 180.0f / kPi, g_sym.cam.size, again ? ", started" : ""));
  }
}

void AccessSymStep(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, int steps) {
  if (count < 1 || steps < 1) return;
  const SymZeroAt o(cp);
  sym::CamMan men[8];
  float mid[3];
  SymMen(base, o, who, hips, count, men, mid);
  const bool again = !g_sym.have || g_sym.room != room || g_sym.turns != cp.turns;
  if (again) g_sym.cam.Start(men, count, cp.turns, cp.pivot[1], cp.slow);
  for (int i = 0; i < (again ? 1 : steps); ++i) g_sym.cam.Step(men, count);
  g_sym.have = true, g_sym.room = room, g_sym.turns = cp.turns, g_sym.frame = Rd32(base + kMatchFrames);
  g_stick_way = !cp.turns ? kPi : g_sym.cam.heading > 0 ? g_sym.cam.heading - kPi : g_sym.cam.heading + kPi;
  static uint32_t calls = 0;
  if (!again && ++calls % 300) return;
  float eye[3], ahead[3], d[3];
  SymSees(g_sym.cam, o, eye, ahead, d);
  REXLOG_INFO("backstage access: SYM's camera in room {} at frame {}{} - eye ({:.1f}, {:.1f}, {:.1f}), {} men's middle ({:.1f}, {:.1f}, {:.1f}), "
              "{:.0f} away, down {:.1f}, size {:.0f}", room, g_sym.frame, again ? ", started" : "", eye[0], eye[1], eye[2], count, mid[0], mid[1], mid[2],
              std::hypot(eye[0] - mid[0], eye[2] - mid[2]), std::asin(std::clamp(d[1], -1.0f, 1.0f)) * 180.0f / kPi, g_sym.cam.size);
}
bool AccessSymPicture(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, float* eye,
                      float* ahead) {
  return SymPicture(base, cp, room, who, hips, count, eye, ahead);
}

// (the camera that goes round only: the other one never touches the stick, and the match reads nothing else of a camera)
void SumSymCamera(Sum& room) {
  room.All(g_sym.have, g_sym.turns);
  if (g_sym.have && g_sym.turns) room.All(g_sym.room, g_sym.cam.heading, g_sym.cam.pitch, g_sym.cam.distance);
}

}  // namespace svr2011::hctp

namespace svr2011 {
void HctpCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir, bool backstage_frame) {
  hctp::HctpCamera(base, lr, eye, dir, backstage_frame);
}

// Both match cameras count who is shown first (sub_82226BD0 -> +240, by the words +476 and +492) and build no view when it is nobody [C asm]:
// with everybody hidden aboard SYM's train its trips' shots never got into the picture, the last view stayed (el1_3: gate 140's last place in
// the Station). So while a room's shot has the picture and all its men rode off, they count for the camera's own frame, and only for that:
// by the answer of "does he count" (sub_82225D68) on this thread. Their words stay as they are, drawing and referee read them too (core).
static thread_local uint32_t t_counts[8] = {};
bool HctpShotCounts(uint32_t man) { return man && std::find(std::begin(t_counts), std::end(t_counts), man) != std::end(t_counts); }
HctpShotSeen::HctpShotSeen(uint8_t* base) {
  using hctp::Rd32;
  float eye[3], dir[3], zoom;
  // (not online: the ring match's camera draws from the match's random numbers while the picture shakes, and with this it would draw during the trip.
  // Both games most likely do that alike; nobody has seen it yet. Online the last view stays for the trip, as before)
  // (test value, the same on both sides: SVR2011_TEST_TRAIN_ONLINE=1 - online too)
  static const bool online_too = std::getenv("SVR2011_TEST_TRAIN_ONLINE") != nullptr;
  if (!online_too && hctp::RoomMatchOnline()) return;
  if (!hctp::HctpRoomActive() || hctp::AnyLeft(base) || !HctpDoorView(eye, dir, &zoom)) return;
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = hctp::RoomChar(base, i); f && Rd32(base + f + 304)) t_counts[i] = f;
}
HctpShotSeen::~HctpShotSeen() { std::fill(std::begin(t_counts), std::end(t_counts), 0u); }

// Test aid, the same on both sides: SVR2011_TEST_TRAIN_SHAKE=<count>[,<strength>] - the ring match's camera shakes from a train trip's first
// update on, as 2011 starts a shake (sub_82225B48: strength +1056, count +1060; one down for each view built, with up to six numbers from the
// match's generator each). So a pair can show whether both games draw alike with everybody hidden aboard. Written in the match's own update.
static std::atomic<uint32_t> g_follow_camera{0};
void HctpFollowCamera(uint32_t camera) { g_follow_camera.store(camera, std::memory_order_relaxed); }
void HctpTripShake(uint8_t* base, int id, int u) {
  static const char* const v = std::getenv("SVR2011_TEST_TRAIN_SHAKE");
  static const int count = v ? std::clamp(std::atoi(v), 0, 600) : 0;
  if (count <= 0 || (u != 0 && u != 60)) return;
  const uint32_t cam = g_follow_camera.load(std::memory_order_relaxed), clock = hctp::Rd32(base + hctp::kMatchFrames);
  if (!cam) {
    REXLOG_INFO("test: train trip {} update {}: no follow camera yet, no shake - match update {}", id, u, clock);
    return;
  }
  if (u == 0) {
    const char* const comma = std::strchr(v, ',');
    const float strength = comma ? std::clamp(float(std::atof(comma + 1)), 0.0f, 10.0f) : 1.0f;
    hctp::WrF(base + cam + 1056, strength), hctp::Wr32(base + cam + 1060, uint32_t(count));
    REXLOG_INFO("test: train trip {}: the camera's shake set to {} with strength {:.2f} - match update {}", id, count, strength, clock);
  } else {
    REXLOG_INFO("test: train trip {} update {}: {} of the shake's {} left - match update {}", id, u, int32_t(hctp::Rd32(base + cam + 1060)), count, clock);
  }
}
}  // namespace svr2011

// The stick. HCTP adds its camera's heading to it only with the camera that turns (GetTransDir 0x1f0b60, IsRotCamera 0x207880: CCamGame20);
// its backstage has another one (MakeCamGame 0x205c00: CCamGame3), so there up is always the same way into the room, whatever an area's
// camera or a door's shot looks at [C asm]. 2011 takes the heading of the view just drawn (+696 of the camera manager, read by the
// stick's turning and by twenty more, the COM's update among them): it followed the framing's 9 degrees and the area cameras. So it is
// written over here - and with it no picture, frame rate or screen shape has a say in where a man goes, which online needs too.
bool svr2011::hctp::StraightStick(uint8_t* base, bool from_view) {
  if (svr2011::BackstageAccessAway()) {  // (backstage from a ring match: as in the room's own matches)
    const uint32_t c = Rd32(base + 0x82E3CD4C);
    if (c && !(from_view && svr2011::Lockstep())) WrF(base + c + 696, g_stick_way);  // (online: at each step, BackstageStickAtStep)
    return c != 0;
  }
  if (!HctpRoomActive() || !Cur().loaded || !HctpArenaLive(base)) return false;
  const uint32_t cam = Rd32(base + 0x82E3CD4C);
  if (!cam) return false;
  if (!from_view) WrF(base + cam + 696, g_stick_way);
  return true;
}
namespace {
std::atomic<uint32_t> g_view_thread{0}, g_view_clock{0};  // (who last ran the hook below, and when: BackstageStickAtStep's line)
uint32_t ThisThread() { return uint32_t(std::hash<std::thread::id>{}(std::this_thread::get_id())); }
}  // namespace
// Online: the men turn the pad words by +696 next (sub_82892F80, on the world's thread). The world's update began with the right one written
// (HctpBeforeFrame); here, where it counts, it is made sure of and told if somebody wrote another since. The step check has read it before
// this (net_stats.cpp). (29 Dec: a SYM match between two phones was called out of step at clock 13680 for this value alone. It was read on
// the drawing thread then, beside the world's: all 18000 updates of that match were the same on both phones [S: the step logs].)
void svr2011::BackstageStickAtStep(uint8_t* base) {
  using hctp::Rd32;
  const uint32_t cam = Rd32(base + 0x82E3CD4C);
  if (!cam) return;
  const uint32_t was = Rd32(base + cam + 696);
  if (!hctp::StraightStick(base)) return;
  const uint32_t now = Rd32(base + cam + 696), clock = Rd32(base + hctp::kMatchFrames);
  // (once a match: are views built on the match's own thread?)
  static uint32_t last_clock = 0;
  static bool told = false;
  if (clock < last_clock) told = false;
  last_clock = clock;
  if (!told && clock >= 300) {
    told = true;
    REXLOG_INFO("hctp: the last view was built on thread {:08X} at clock {}, the match is on {:08X}{}", g_view_thread.load(), g_view_clock.load(),
                ThisThread(), g_view_thread.load() == ThisThread() ? " - the same" : " - ANOTHER");
  }
  if (was == now) return;
  static uint32_t times = 0;
  if (++times <= 20 || times % 500 == 0)
    REXLOG_INFO("hctp: the stick's turn was {:08X} as a step began, {:08X} is right - clock {}, {} times so far; the last view on thread {:08X} at clock {}, this one {:08X}",
                was, now, clock, times, g_view_thread.load(), g_view_clock.load(), ThisThread());
}
REX_EXTERN(__imp__sub_82398678);  // (sets +696 from the finished view)
REX_HOOK_RAW(sub_82398678) {
  g_view_thread.store(ThisThread(), std::memory_order_relaxed);
  g_view_clock.store(svr2011::hctp::Rd32(base + svr2011::hctp::kMatchFrames), std::memory_order_relaxed);
  if (svr2011::hctp::StraightStick(base, true)) return;  // (the game's own does nothing else: in a room the view's heading never gets there)
  __imp__sub_82398678(ctx, base);
}

// A motion's damage key (86): sub_823C3BA8(fighter). In HCTP it shakes the view too when he is in a pair act with his partner still
// in it (SetAttr 0x1b41b4 -> CamaraYurasu [C]); 2011's has no shake there [C asm]. In an HCTP room only; else exactly the game's.
REX_EXTERN(__imp__sub_823C3BA8);
REX_HOOK_RAW(sub_823C3BA8) {
  using namespace svr2011::hctp;
  const uint32_t f = ctx.r3.u32;
  bool pair = false;
  if (HctpRoomActive() && f && Slot(base, f) >= 0) {
    const uint32_t o = Rd32(base + f + 96);
    pair = o && Slot(base, o) >= 0 && Rd32(base + o + 96) == f && HasKey(ctx, base, Rd32(base + f + 212) & 0x7FFF, Rd32(base + f + 216), 1);
  }
  __imp__sub_823C3BA8(ctx, base);
  if (pair) ShakeView();
}

// Where the camera stands, for the shaders (its +528, g_f4EyePos: shine and edge glow). sub_826DED30 works it out of the view (+240) by the
// short inverse sub_8216A5A0, which is right for an unscaled view alone [C asm]. A door's or an area's shot scales the view's x / y columns to its
// field of view (match_types.cpp), so the place was wrong in it: door 203's about (53, 86, -298) for (67, -36, -372) [hctp-effects]. Here the
// true place, only in an HCTP or SYM room or while the free camera (F6, never online) is zoomed, and only for a scaled view; every other view
// is the game's own to the bit. Its readers draw with it, or hear from it (sub_822BB308, sub_8252FB38); none found in the match's logic [C asm].
// (test aid SVR2011_TEST_HCTP_EYE_OLD=1: as before, for a picture beside it)
REX_EXTERN(__imp__sub_826DED30);
REX_HOOK_RAW(sub_826DED30) {
  using namespace svr2011::hctp;
  const uint32_t cam = ctx.r3.u32;
  __imp__sub_826DED30(ctx, base);
  static const bool old = std::getenv("SVR2011_TEST_HCTP_EYE_OLD") != nullptr;
  if (old || !cam || !(HctpRoomActive() || svr2011::FreeCamZoomed())) return;
  const uint32_t v = cam + 240;
  float size[3];  // (each column's length, squared)
  bool scaled = false;
  for (uint32_t j = 0; j < 3; ++j) {
    const float x = RdF(base + v + 4 * j), y = RdF(base + v + 16 + 4 * j), z = RdF(base + v + 32 + 4 * j);
    size[j] = x * x + y * y + z * z;
    if (!(size[j] > 1.0e-4f && size[j] < 1.0e4f)) return;
    scaled |= std::fabs(size[j] - 1.0f) > 1.0e-3f;
  }
  if (!scaled) return;
  for (uint32_t k = 0; k < 3; ++k) {
    float at = 0.0f;
    for (uint32_t j = 0; j < 3; ++j) at -= RdF(base + v + 48 + 4 * j) * RdF(base + v + 16 * k + 4 * j) / size[j];
    WrF(base + cam + 528 + 4 * k, at);
  }
}
