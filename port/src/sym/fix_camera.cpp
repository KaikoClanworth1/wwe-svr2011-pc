// SYM's fixed cameras in its rooms (CFixCamera 0x1729b0, text 50005; port/docs/sym_modding/50_camera.md 18): somebody starts a big move
// in one of the room's areas, and it is shown from one of that area's one to three places until the move is over.
// A big move: a motion with camera tracks (50 to 56). 2011's own moves keep SYM's (tracks of MakeCam 0x17e7e0); backstage neither game
// plays them, SYM only takes them as the sign. The numbers are 'fixcam' lines:
//   fixcam <x> <y> <z> <radius>  <eye x y z> [<eye x y z> [<eye x y z>]]
#include <array>
#include <cmath>

#include "sym/sym.h"
#include "sym/sym_camera.h"

namespace svr2011::sym {
namespace {

constexpr float kAtTick = 4.0f;       // (the act's update at which SYM asks where he is)
constexpr int kTooMany = 6;           // (six men or more: no such shots)

struct Place {
  float at[3] = {}, radius = 0;
  std::vector<std::array<float, 3>> eyes;
  // run time
  int last = -1;                      // (the eye it had last)
  uint32_t f = 0, act = 0;            // (0: not on)
  FixCam cam;
};
std::map<int, std::vector<Place>> g_places;  // by room, in the text's order

struct Watch {
  uint32_t f = 0, act = 0;
  float frame = 0;
  bool asked = false;
};
Watch g_watch[8];
int g_room = -1;
bool g_on = false;
float g_zoom = FixCam::kZoom;
// (a row of its own: the room's play draws from RoomRand, and a shot must not move those numbers)
uint32_t g_draws = 1;
int Draw() {
  g_draws = g_draws * 1103515245u + 12345u;
  return int((g_draws >> 16) & 0x7FFF);
}

void End(const char* why) {
  if (g_on) UpdateLogNote(fmt::format("sym: fixed camera over: {}", why));
  g_on = false;
  for (auto& [room, places] : g_places)
    for (Place& p : places) p.f = 0;
  FixedShotOver();
}

// SYM's MakeRopeAct 0x17ea50 for a backstage match
bool BigMove(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st, int men) {
  if (st.y != 0 || men >= kTooMany || st.pose == Pose::RoomAct) return false;
  // (2011's standing holds: x 30 to 32 of these four have a camera track. SYM has no such acts, its lowest marked one is 1004, a throw)
  if (st.act >= 100 && st.act <= 103) return false;
  bool marked = false;
  for (uint32_t y = 50; y <= 56 && !marked; ++y) marked = HasKey(ctx, base, st.act, st.x, y);
  if (!marked) return false;
  if (HasKey(ctx, base, st.act, st.x, 1) && !st.partner) return false;
  for (uint32_t i = 0; i < 8; ++i)  // (another player who has no part in it wants to see where he is; not by his port: online that is each PC's own)
    if (const uint32_t o = RoomChar(base, i); o && o != f && o != st.partner && Rd32(base + o + 304) && !ComputerMan(base, o))
      return false;
  return true;
}

// His hips and those of everyone in the move with him, himself first
int MenOf(uint8_t* base, uint32_t f, uint32_t act, float (*hips)[3]) {
  int n = 0;
  const auto add = [&](uint32_t m) {
    const uint32_t body = Rd32(base + m + 304);
    if (!body || n >= 4) return;
    for (uint32_t k = 0; k < 3; ++k) hips[n][k] = RdF(base + body + 4 * k);
    ++n;
  };
  add(f);
  const uint32_t partner = Rd32(base + f + 96);
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t o = RoomChar(base, i); o && o != f)
      if (o == partner || ((Rd32(base + o + 212) & 0x7FFF) == act && Rd32(base + o + 220) != 0)) add(o);
  return n;
}

void Begin(uint8_t* base, std::vector<Place>& places, uint32_t f, const FState& st) {
  for (Place& p : places) {
    if (p.f || p.eyes.empty() || same::hypot(st.px - p.at[0], st.py - p.at[1], st.pz - p.at[2]) >= p.radius) continue;
    const int n = int(p.eyes.size());
    int k = Draw() % n;
    if (k == p.last) k = Draw() % n;  // (once: it may be the same again)
    p.last = k, p.f = f, p.act = st.act;
    p.cam.Start(p.eyes[size_t(k)].data(), p.at);
    g_zoom = FixCam::kZoom;
    UpdateLogNote(fmt::format("sym: fixed camera: act {} at ({:.1f}, {:.1f}, {:.1f}) in area {} of room {}, eye {} of {} ({:.1f}, {:.1f}, {:.1f})",
                              st.act, st.px, st.py, st.pz, &p - places.data(), g_room, k, n, p.eyes[size_t(k)][0], p.eyes[size_t(k)][1],
                              p.eyes[size_t(k)][2]));
  }
}

}  // namespace

bool FixCameraLine(const std::string& what, std::istringstream& in) {
  if (what != "fixcam") return false;
  Place p;
  if (!(in >> p.at[0] >> p.at[1] >> p.at[2] >> p.radius)) return true;
  std::array<float, 3> e;
  while (p.eyes.size() < 3 && in >> e[0] >> e[1] >> e[2]) p.eyes.push_back(e);
  g_places[Cur().number].push_back(std::move(p));
  return true;
}

void UpdateFixCamera(PPCContext& ctx, uint8_t* base) {
  const int room = Cur().number;
  if (room != g_room) {
    End("another room");
    g_room = room;
    for (Watch& w : g_watch) w = {};
  }
  const auto it = g_places.find(room);
  if (it == g_places.end()) return;
  if (DoorPadsStopped()) return End("a gate");  // (a gate's own camera, an arrival, the train's)
  int men = 0;  // (in a ring match with backstage access: who waits at the ring isn't one of them, nor in the loops above)
  for (uint32_t i = 0; i < 8; ++i) men += RoomChar(base, i) != 0;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i);
    Watch& w = g_watch[i];
    if (!f || !Rd32(base + f + 304)) {
      w = {};
      continue;
    }
    const FState st = ReadState(base, f);
    if (w.f != f || w.act != st.act || st.frame < w.frame) w = {f, st.act, st.frame, false};
    w.frame = st.frame;
    if (w.asked || st.frame < kAtTick) continue;
    w.asked = true;
    if (BigMove(ctx, base, f, st, men)) Begin(base, it->second, f, st);
  }
  // Every one that is on takes its step; the last in the text's order is seen, as the one that sets the picture last
  Place* seen = nullptr;
  for (Place& p : it->second) {
    if (!p.f) continue;
    bool here = false;
    for (const Watch& w : g_watch) here = here || (w.f == p.f && w.act == p.act);
    if (!here) {
      p.f = 0;
      continue;
    }
    float hips[4][3];
    const int n = MenOf(base, p.f, p.act, hips);
    for (int k = 0; k < std::min(Cur().steps, 4); ++k) p.cam.Step(hips, n, &g_zoom);
    seen = &p;
  }
  if (!seen) {
    if (g_on) End("the move is over");
    return;
  }
  float eye[3], dir[3], closer = 1;
  seen->cam.View(g_zoom, eye, dir, &closer, GameLens(base));
  FixedShot(eye, dir, seen->cam.away, closer);
  g_on = true;
  static uint32_t calls = 0;
  if (UpdateLogOn() && ++calls % 20 == 0)
    UpdateLogNote(fmt::format("sym: fixed camera: size {:.0f}, zoom {:.0f} ({:.2f} of the match's), {:.0f} away", seen->cam.size, g_zoom, closer, seen->cam.away));
}

void ForgetFixCamera() {
  End("the room is gone");
  g_places.clear();
  g_room = -1, g_draws = 1;
  for (Watch& w : g_watch) w = {};
}

// A ring match goes back to its ring: the places stay, they came with the set; so does the row of draws, as from room to room
void SleepFixCamera() {
  End("back to the ring");
  g_room = -1;
  for (Watch& w : g_watch) w = {};
}

void SumFixCamera(const uint8_t* base, Sum& room, Sum& random) {
  room.Add(g_on);
  if (const auto it = g_places.find(g_room); it != g_places.end())
    for (const Place& p : it->second) room.All(p.last, Who(base, p.f), p.act);
  random.Add(g_draws);
}

}  // namespace svr2011::sym
