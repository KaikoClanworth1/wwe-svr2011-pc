// The door scene (re_doors.md section 5): the one going through plays HCTP's exit act at the gate, the door leaf
// opens on its own track, the camera takes the door's shot, the screen fades to black, and at black everyone
// switches to the other room; the shot is given back and the picture fades in. Meanwhile the others wait on their
// feet where they stood (never act 0), every pad is stopped and no hit lands on or by anyone - until
// the arrival has held (world.cpp; HCTP padstop is a fixed 30).
//
// Times: counted in world updates U from the trigger; the door line's fade at / fade frames / black at are act data
// frames (Ticks(): 2 updates each). A door line without them: the fade over the act's last kFadeFrames updates and
// the switch at its end, as before. A door with no 'doorcam' line: a shot of the doorway from the recipe of
// re_doors.md 5.1 (behind and beside the one going, looking at the doorway), pulled in front of any wall between it
// and the doorway.
//
// A door with 'doorpath' lines has the disc's own moving shot: straight from place to place, and the disc's fade alone
// (HCTP: re_behind_gates.md; SYM: sym_modding/50_camera.md 12, several cameras a gate). Only the one going is drawn, as in
// both games (the other men have +0x188 bit 0 set for the scene).
#include "hctp/hctp.h"
#include "sym/sym.h"
#include "weapon_mods.h"
#include "weapon_pose.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <sstream>
#include <utility>

namespace svr2011::hctp {

namespace {

// The fade starts kOutFade updates (0.3 s) after the one going is out of sight - his body kOutPast past the gate,
// out - when that is before the door line's fade (b3_door204: 1.2 s of an empty shut door before it, coordinator)
constexpr float kOutPast = 20.0f;  // [G]
constexpr int kOutFade = 18;
// A shot's 'fov' is a number, not the true angle: 50 is a picture 0.2156 to each side at a distance of 1, so that 56, HCTP's own shots
// (projection 1024, 256 lines / 1.017 to each side), is 0.2458, 27.6 degrees high. (It was scaled from 2011's lens, taken for 23 degrees
// high; that is 17: the shots stood 1.44 times too near.)
constexpr float kFov50 = 0.2156f;

struct Shot {
  int from = 0;  // act data frame
  float eye[3] = {}, target[3] = {};
  bool follow = false;
  float fov = 0;
};

struct Scene {
  bool active = false;
  const Door* door = nullptr;
  uint32_t leaver = 0;
  int u = 0;
  std::vector<Shot> shots;
  int out_at = -1;   // the update he went out of sight (-1: not yet)
  bool path = false;         // (the shots are places the camera moves through)
  bool held_view = false;    // (another game's room: the match's own view stands still, no shot)
  bool song_over = false;
  bool audio_faded = false;  // (the ambience told the fade to black started: audio.cpp)
};
Scene g_scene;
int g_held_solid = 0, g_held_extra = 0, g_held_weapons = 0;  // (draws of the others left out this scene: DoorSceneSwitched's line)
// The vehicles left out of the scene's picture (HoldVehicles): their records' objects. Only their draw is held.
std::array<std::atomic<uint32_t>, 64> g_held_objects{};
std::atomic<uint32_t> g_held_object_count{0};
std::atomic<int> g_held_object_draws{0};
int g_test_scenes = 0;        // (test aid SVR2011_TEST_SYM_PAUSE, below: scenes started)
bool g_test_pressed = false;

// What the view hook writes (set by the update, read by the view build on the same thread).
struct View {
  bool on = false;
  float eye[3] = {}, dir[3] = {};
  float zoom = 1.0f;
};
View g_view;

// What the one going carries goes with him to the next room, but isn't seen while he plays the exit act: his hands do
// the door's motion, not a hold (the user, 23 Dec). A weapon's model has its alpha at +224 and the weapon the same as
// 0..128 at +1248 - the words of the game's own fade of a broken one (sub_822228E0 [C asm]); given back as they were.
constexpr uint32_t kSceneWeapons = 0x82DE0220;  // (72 weapon objects; a man's +1828 is his one's number)
struct Carried {
  uint32_t weapon = 0, level = 0;
  float alpha = 1.0f;
};
Carried g_carried[8];  // (by wrestler: the waiting men aren't drawn, so neither is what they hold)

void HideCarried(uint8_t* base, int who) {
  Carried& g_carried = hctp::g_carried[who];
  const uint32_t f = RoomChar(base, uint32_t(who)), n = f ? Rd32(base + f + 1828) : 72, w = n < 72 ? Rd32(base + kSceneWeapons + 4 * n) : 0;
  const uint32_t model = w ? Rd32(base + w + 84) : 0;
  if (!g_carried.weapon && model) {
    g_carried = {w, Rd32(base + w + 1248), RdF(base + model + 224)};
    UpdateLogNote(fmt::format("door scene: weapon {} (model {}) not drawn, alpha {:.2f} level {}", n, Rd32(base + w + 80),
                              g_carried.alpha, g_carried.level));
  }
  if (g_carried.weapon && g_carried.weapon == w && model) WrF(base + model + 224, 0.0f), Wr32(base + w + 1248, 0);
}

void HideCarried(uint8_t* base) {
  for (int i = 0; i < 8; ++i) HideCarried(base, i);
}

void ShowCarried(uint8_t* base, int who) {
  const Carried c = std::exchange(g_carried[who], {});
  if (!c.weapon) return;
  for (uint32_t i = 0; i < 72; ++i)
    if (Rd32(base + kSceneWeapons + 4 * i) == c.weapon)
      if (const uint32_t model = Rd32(base + c.weapon + 84)) {
        WrF(base + model + 224, c.alpha), Wr32(base + c.weapon + 1248, c.level);
        return UpdateLogNote(fmt::format("door scene: weapon {} drawn again", i));
      }
  UpdateLogNote("door scene: the weapon not drawn is gone");
}

void ShowCarried(uint8_t* base) {
  for (int i = 0; i < 8; ++i) ShowCarried(base, i);
}

void Note(const std::string& s) {
  REXLOG_INFO("hctp: {}", s);
  UpdateLogNote(s);
}

// Gate-local (x right, y up negative, z out through the door) -> world.
void Local(const Door& d, float lx, float ly, float lz, float* out) {
  const float ox = FacingX(d.oyaw), oz = FacingZ(d.oyaw);  // (out: the way the one going faces)
  const float rx = -oz, rz = ox;                           // (right of out [G: the side])
  out[0] = d.x + rx * lx + ox * lz;
  out[1] = d.y + ly;
  out[2] = d.z + rz * lx + oz * lz;
}

// The default shot of a door, by its exit act (re_doors.md 5.1 recipes).
Shot DefaultShot(const Door& d) {
  Shot s;
  const uint32_t n = d.act >= 12900 ? d.act - 12900 : 0;
  float eye[3] = {-16, -20, -40}, tgt[3] = {0, -12, 0};
  s.fov = 50;
  if (n == 2) eye[0] = 14, s.fov = 55;                                   // (15902: the double doors)
  if (n == 19) eye[0] = 18, eye[1] = -18, eye[2] = -8, s.follow = true, s.fov = 55;  // (15919: open ways)
  if (n == 9) eye[0] = -12, eye[1] = -16, eye[2] = -22, s.follow = true;  // (15909: the run)
  Local(d, eye[0], eye[1], eye[2], s.eye);
  Local(d, tgt[0], tgt[1], tgt[2], s.target);
  return s;
}

// The eye pulled toward the target until nothing stands between them (a small sphere stepped from the target).
void PullInFront(PPCContext& ctx, uint8_t* base, Shot& s) {
  float last[3] = {s.target[0], s.target[1], s.target[2]};
  for (int k = 1; k <= 10; ++k) {
    const float t = float(k) / 10.0f;
    float p[3] = {s.target[0] + (s.eye[0] - s.target[0]) * t, s.target[1] + (s.eye[1] - s.target[1]) * t,
                  s.target[2] + (s.eye[2] - s.target[2]) * t};
    float c[3] = {p[0], p[1], p[2]};
    if (StageSphere(ctx, base, c, 2.0f, 1) > 0) {
      s.eye[0] = last[0], s.eye[1] = last[1], s.eye[2] = last[2];
      return;
    }
    last[0] = p[0], last[1] = p[1], last[2] = p[2];
  }
}

// A 'fov' number as the scale of the view, which has 2011's lens (GameLens).
float ZoomOf(float fov, float lens) {
  fov = std::clamp(fov > 0 ? fov : 50.0f, 10.0f, 120.0f);
  return lens / kFov50 * same::tan(25.0f * kPi / 180.0f) / same::tan(fov * 0.5f * kPi / 180.0f);
}

// The moving shot at this update: between the two places around it, straight; the first and the last hold.
Shot PathAt(const std::vector<Shot>& p, int u) {
  const float t = float(u) / float(kTicksPerFrame);
  size_t k = 0;
  while (k + 1 < p.size() && float(p[k + 1].from) <= t) ++k;
  Shot s = p[k];
  if (k + 1 >= p.size() || t <= float(s.from)) return s;
  const Shot& n = p[k + 1];
  const float w = (t - float(s.from)) / float(n.from - s.from);
  for (int i = 0; i < 3; ++i) s.eye[i] += (n.eye[i] - s.eye[i]) * w, s.target[i] += (n.target[i] - s.target[i]) * w;
  s.fov += (n.fov - s.fov) * w;
  return s;
}

// Which of the gate's cameras: by chance (SYM's MakeCam), with the room's own numbers, which online are the same for both
// sides. Test aid SVR2011_TEST_DOOR_CAMERA=<n>: always the n-th.
int PickCamera(const std::vector<int>& cams) {
  static const int test = [] {
    const char* s = std::getenv("SVR2011_TEST_DOOR_CAMERA");
    return s ? std::atoi(s) : -1;
  }();
  const size_t k = cams.size() > 1 ? size_t(RoomRand()) : 0;
  return cams[(test >= 0 ? size_t(test) : k) % cams.size()];
}

void SetView(uint8_t* base, const Shot& s) {
  float t[3] = {s.target[0], s.target[1], s.target[2]};
  // (following him: his body - +288 stays on the gate through the exit act while the body moves [C b6 door 206: the
  // shot stared at the gate's floor]. 12 up from his feet = the body (his hips, ~9.5 up) 2.5 higher)
  const uint32_t body = s.follow && g_scene.leaver ? Rd32(base + g_scene.leaver + 304) : 0;
  if (body) t[0] = RdF(base + body), t[1] = RdF(base + body + 4) - 2.5f, t[2] = RdF(base + body + 8);
  const float dx = t[0] - s.eye[0], dy = t[1] - s.eye[1], dz = t[2] - s.eye[2];
  const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (!(len > 1e-3f)) return;
  g_view.eye[0] = s.eye[0], g_view.eye[1] = s.eye[1], g_view.eye[2] = s.eye[2];
  g_view.dir[0] = dx / len, g_view.dir[1] = dy / len, g_view.dir[2] = dz / len;
  g_view.zoom = ZoomOf(s.fov, GameLens(base));
  // (a zoom over 1 burns the men out to white: seen in doors 205 (1.63), 202 (1.25) and 206 (1.18), not in 204 (0.81)
  // and 203 (0.61) [L: their light reads the view's scaled columns]. So the eye goes that much closer instead, on its
  // own line: what stands at the target keeps its size in the picture)
  if (g_view.zoom > 1.0f) {
    for (int k = 0; k < 3; ++k) g_view.eye[k] = t[k] - (t[k] - s.eye[k]) / g_view.zoom;
    g_view.zoom = 1.0f;
  }
  g_view.on = true;
}

Prop* LeafOf(Room& r, const Door& d) {
  if (d.leaf.empty()) return nullptr;
  for (Prop& p : r.props)
    if (p.name == d.leaf) return &p;
  return nullptr;
}

// The leaf's rest key: the double doors' (12922 opens them) 12936, the single doors' 12937 (build_room.DOOR_LEAF).
uint32_t RestKey(uint32_t open_key) { return open_key == 12922 ? 12936u : 12937u; }

// HCTP's vehicles in a door scene [C re_doors.md 1.2 step 5], asked once, at the press:
// - the motorbike is weapon 35 there, so it goes by the weapons' rule: hidden wherever it is when it counts as held, and that it does
//   ridden (+0x18 = 0xff) and ever after (getting off writes 0, not -1); before its first ride only less than 30 from the gate, x, y and z;
// - the shopping cart is weapon 10: within the 30 too (whether a pushed one counts as held isn't read: it stays);
// - the forklift draws nothing, its crate neither, while the next room loads, which is the whole scene: hidden wherever it is.
// The bike's painted shadow (blend 0) and its brake light's short afterglow (blend 1) stay, and are meant to: HCTP draws them in
// classes of their own, which ask none of this (CBikeShadow 0x22aaf0, CTailLampZan 0x22a7e0) [C code, not seen].
// The one the leaver rides out on (rideway.cpp, ours) is seen.
void HoldVehicles(PPCContext& ctx, uint8_t* base, const Door& d, uint32_t leaver) {
  g_held_object_count = 0, g_held_object_draws = 0;
  if (Cur().game) return;  // (HCTP's rooms only)
  uint32_t n = 0;
  for (const Prop& p : Cur().props) {
    const bool fork = p.kind == "forklift", bike = p.kind == "bike";
    if (!fork && !IsRide(p)) continue;
    const Ride& r = p.ride;
    const uint32_t man = fork ? g_fork.rider : r.man;
    const float dx = (fork ? g_fork.x : r.x) - d.x, dy = (fork ? p.y : r.y) - d.y, dz = (fork ? g_fork.z : r.z) - d.z;
    const float away = std::sqrt(dx * dx + dy * dy + dz * dz);
    const bool his = man && man == leaver;
    const bool hide = !his && (fork || (bike && r.ridden) || away < 30.0f);
    uint32_t put = 0;
    if (hide)
      for (size_t i = 0; i < p.recs.size(); ++i) {
        if (bike && p.Blend(i) >= 0) continue;  // (its shadow, its brake light)
        const uint32_t e = Element(ctx, base, p.recs[i]);
        for (uint32_t at : {100u, 104u})
          if (const uint32_t obj = e ? Rd32(base + e + at) : 0; obj && n < g_held_objects.size()) g_held_objects[n++] = obj, ++put;
      }
    Note(fmt::format("door scene: {} {} ({:.1f} from the gate, {}), {} objects", p.name, hide ? "not drawn" : "stays in the picture", away,
                     his ? "the leaver's" : man ? "a man on it" : r.ridden ? "used before" : "nobody on it", put));
  }
  g_held_object_count = n;
}

bool g_trip = false;  // (TripShot has the view)
bool g_fixed = false;  // (FixedShot has it)
bool g_winner = false;  // (WinnerShot has it)

}  // namespace

bool DoorSceneActive() { return g_scene.active; }
// (stopped from the trigger until the arrival has held and the fade in starts - not HCTP's fixed padstop 30:
// coordinator 17 Dec)
// (after an arrival: until the fade-in is over and kArrivePause more - the user, 22 Dec: no fighting before it is.
// The CPU's pad is the same input, so he waits too)
bool DoorPadsStopped() { return g_scene.active || g_trip || g_going.door || ArrivalActive() || g_fade_in > 0 || g_arrive_pause > 0; }
bool DoorHitsVetoed() { return g_scene.active || g_going.door; }

// What stands behind the doors: stage models with the stage list's letter w, the move cameras' own, so play never draws them.
// (HCTP: re_behind_gates.md; the user, 23 Dec: "walking into blackness"). During a door scene the letter is off: sub_8252FED8(model, on) sets or clears bit 2 of its flag byte +6 [C asm]; 2011 itself
// only calls it as a stage is set up.
static std::vector<int> g_behind;  // (the models whose letter is off now)
void BehindDoors(PPCContext& ctx, uint8_t* base) {
  const std::vector<int> want = g_scene.active || g_trip || g_fixed || AreaCamOn() ? Cur().behind : std::vector<int>{};  // (a fixed camera's pictures have them too)
  if (want == g_behind) return;
  const bool ring = !HctpRoomMatch();  // (a ring match: these models have other numbers in its stage, backstage_access.cpp shows them)
  if (ring) svr2011::BackstageRoomBehind(!want.empty());
  const auto saved = ctx;
  const auto letter = [&](int model, bool on) {
    ctx.r3.u64 = uint32_t(model), ctx.r4.u64 = on ? 1 : 0;
    sub_8252FED8(ctx, base);
  };
  if (!ring) {
    for (const int m : g_behind) letter(m, true);
    for (const int m : want) letter(m, false);
  }
  ctx = saved;
  Note(want.empty() ? fmt::format("{} stage model(s) of the move cameras hidden again", g_behind.size())
                    : fmt::format("{}: {} stage model(s) of the move cameras shown, the first {}", g_scene.active ? "door scene" : "a fixed or moving camera",
                                  want.size(), want.front()));
  g_behind = want;
}
void ForgetBehind() { g_behind.clear(); }

void DoorSceneStart(PPCContext& ctx, uint8_t* base, const Door& d, uint32_t leaver) {
  g_scene = {};
  g_scene.active = true, g_scene.door = &d, g_scene.leaver = leaver;
  g_held_solid = g_held_extra = g_held_weapons = 0;
  BehindDoors(ctx, base);  // (in the scene's first picture already)
  ++g_test_scenes, g_test_pressed = false;
  // the leaf opens on its own track, from frame 0 with the act
  if (Prop* leaf = LeafOf(Cur(), d); leaf && d.leaf_key) PlayProp(ctx, base, *leaf, d.leaf_key);
  // the shots: the door's 'doorcam' lines (any room's), else the recipe
  std::vector<int> cams;
  for (const Room& r : g_rooms)
    for (const DoorCam& c : r.doorpaths)
      if (c.door == d.id && !g_going.ride && std::find(cams.begin(), cams.end(), c.cam) == cams.end()) cams.push_back(c.cam);  // (a moving shot follows a man on foot)
  g_scene.path = !cams.empty();
  const int cam = g_scene.path ? PickCamera(cams) : 0;
  for (const Room& r : g_rooms)
    for (const DoorCam& c : g_scene.path ? r.doorpaths : r.doorcams)
      if (c.door == d.id && c.cam == cam) {
        Shot s;
        s.from = c.from, s.follow = c.follow, s.fov = c.fov;
        std::copy(std::begin(c.eye), std::end(c.eye), s.eye);
        std::copy(std::begin(c.target), std::end(c.target), s.target);
        g_scene.shots.push_back(s);
      }
  const bool own = !g_scene.shots.empty();
  if (!own) {
    Shot s;
    g_scene.held_view = Cur().game && LastView(s.eye, s.target);
    if (!g_scene.held_view) s = DefaultShot(d), PullInFront(ctx, base, s);
    g_scene.shots.push_back(s);
  }
  std::stable_sort(g_scene.shots.begin(), g_scene.shots.end(), [](const Shot& a, const Shot& b) { return a.from < b.from; });
  SetView(base, g_scene.shots.front());
  HideCarried(base);
  HoldVehicles(ctx, base, d, leaver);
  // (HCTP: what lies within 30 of the gate isn't drawn for the scene. The room left is gone for good after it, so those
  // weapons go now)
  ParkWeapons(base, Cur(), &d);
  Note(fmt::format("door scene: door {} -> {} (act {}), leaf {} key {}, fade at {} over {} black at {}, {} shot(s){}", d.id,
                   d.to, d.act, d.leaf.empty() ? "-" : d.leaf, d.leaf_key, d.fade_at, d.fade_frames, d.black_at,
                   g_scene.shots.size(), g_scene.path ? fmt::format(" (a moving one: camera {} of {})", cam, cams.size()) : own ? "" : g_scene.held_view ? " (the match's view held)" : " (the recipe's - no doorcam line)"));
}

bool DoorSceneUpdate(PPCContext& ctx, uint8_t* base, int u, int act_updates) {
  (void)ctx;
  if (!g_scene.active || !g_scene.door) return false;
  const Door& d = *g_scene.door;
  g_scene.u = u;
  HideCarried(base);
  // the shot of this act frame
  const int frame = u / kTicksPerFrame;
  const Shot* s = &g_scene.shots.front();
  for (const Shot& c : g_scene.shots)
    if (c.from <= frame) s = &c;
  SetView(base, g_scene.path ? PathAt(g_scene.shots, u) : *s);
  // out of sight: his body past the gate, out (a moving shot stays on him: the disc's fade alone)
  if (const uint32_t body = !g_scene.path && g_scene.out_at < 0 && g_scene.leaver ? Rd32(base + g_scene.leaver + 304) : 0) {
    const float past = (RdF(base + body) - d.x) * FacingX(d.oyaw) + (RdF(base + body + 8) - d.z) * FacingZ(d.oyaw);
    if (past > kOutPast) {
      g_scene.out_at = u;
      Note(fmt::format("door scene: out of sight at update {} ({:.1f} past the gate) - the fade from update {} at the latest",
                       u, past, u + kOutFade));
    }
  }
  const int early = g_scene.out_at >= 0 && !g_scene.held_view ? g_scene.out_at + kOutFade : 1 << 30;
  // the fade: the door line's, else over the act's last kFadeFrames updates - either sooner once he is out of sight
  int black;
  if (g_going.ride) {  // (ours: he rolls on some 25 to 40 in this time)
    constexpr int kRideFade = 40, kRideFadeLen = 30;
    g_fade.store(std::clamp(float(u - kRideFade) / float(kRideFadeLen), 0.0f, 1.0f));
    black = kRideFade + kRideFadeLen + 2;
  } else if (d.fade_at >= 0) {
    const int at = std::min(Ticks(d.fade_at), early), len = std::max(1, Ticks(d.fade_frames));
    g_fade.store(std::clamp(float(u - at) / float(len), 0.0f, 1.0f));
    black = at + (Ticks(d.black_at) + 1 - Ticks(d.fade_at));
  } else {
    const int at = std::min(act_updates - kFadeFrames, early);
    g_fade.store(std::clamp(float(u - at) / kFadeFrames, 0.0f, 1.0f));
    black = at + kFadeFrames + 2;
  }
  if (!g_scene.audio_faded && g_fade.load() > 0.0f) g_scene.audio_faded = true, AudioDoor();
  // (SYM, CMoveStage 0x14c040: at update 120 of a passage the song fades over 60; it begins anew in the next room. OURS: a passage that is
  // black sooner tells it as its picture begins to fade - it has to be told before the room changes)
  if (Cur().game && !g_scene.song_over && (u >= 120 || g_fade.load() > 0.0f)) g_scene.song_over = true, AudioRestart();
  return u >= black;
}

void DoorLeafRest(PPCContext& ctx, uint8_t* base, const Door& d) {
  if (Prop* leaf = LeafOf(Cur(), d); leaf && d.leaf_key) PlayProp(ctx, base, *leaf, RestKey(d.leaf_key));
}

void DoorSceneSwitched(uint8_t* base) {
  ShowCarried(base);  // (under black)
  g_held_object_count = 0;
  if (!g_scene.active) return;
  g_view.on = false;
  g_scene.active = false;
  Note(fmt::format("door scene over after {} updates: the shot given back, pads stopped until the arrival holds; "
                   "the others' draws left out: {} solid, {} other, {} weapons, {} of vehicles", g_scene.u, g_held_solid, g_held_extra, g_held_weapons,
                   g_held_object_draws.load()));
}

void DoorSceneBeforeFrame(uint8_t* base) {
  // (and once the match is decided, for everybody, computer men too, until it is left: a rider rolls out, nobody starts anything new
  // [C re_play_rules.md 15.10; SYM the same: re_sym_vs_hctp.md])
  const bool all = DoorPadsStopped() || Rd32(base + 0x82E3DF20) != 0;
  // (HCTP padstop: every wrestler's input cleared before the game's update - held, pressed, the stick [L: that the
  // game reads only these words after this point; the log's moves of the waiting ones show it])
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, i); f && (all || PadHeld(f)))
      if (const uint32_t input = svr2011::FighterInput(f)) {
        Wr32(base + input + 48, 0), Wr32(base + input + 52, 0), Wr32(base + input + 56, 0xFFFFFFFFu);
      }
}

// 2011's pause [C asm]: sub_823F0F78 is the update of the manager at *0x82E3D8E4, sub_823F0E10 in it opens the menu at a
// START of the raw pad and sets +308 (0: no menu). The match's frames stop a few updates later, our update does not: the
// scene went on to its black and into the next room under the menu [C the user's log, 24 Dec: 3 passages of 3].
namespace {
constexpr uint32_t kPauseManager = 0x82E3D8E4;
int g_paused_for = 0;  // (updates)
// Test aid SVR2011_TEST_SYM_PAUSE=<u>[,<u>..]: START at update u of the 1st, 2nd .. passage (round again after the last), again
// 150 updates into the pause, and B at 300 if the menu is still there.
std::atomic<int> g_test_left{0};
std::atomic<uint32_t> g_test_button{0};

void PressTest(uint32_t button, const char* when) {
  g_test_button = button, g_test_left = 6;
  Note(fmt::format("test: {} pressed {} (door scene update {}, fade {:.2f})", button == 0x10 ? "START" : "B", when, g_scene.u, g_fade.load()));
}

void PauseTest() {
  static const std::vector<int> at = [] {
    std::vector<int> v;
    if (const char* s = std::getenv("SVR2011_TEST_SYM_PAUSE")) {
      std::istringstream in(s);
      for (std::string one; std::getline(in, one, ',');) v.push_back(std::atoi(one.c_str()));
    }
    return v;
  }();
  if (at.empty()) return;
  if (g_test_left > 0) --g_test_left;
  if (g_match_paused) {
    if (g_paused_for == 150) PressTest(0x10, "to close the menu");
    if (g_paused_for == 300) PressTest(0x2000, "to close the menu");
  } else if (g_scene.active && !g_test_pressed && g_test_scenes > 0 && g_scene.u >= at[size_t(g_test_scenes - 1) % at.size()]) {
    g_test_pressed = true;
    PressTest(0x10, "in the passage");
  }
}
}  // namespace

bool MatchPaused(uint8_t* base) {
  const uint32_t manager = Rd32(base + kPauseManager);
  const bool now = manager && Rd32(base + manager + 308) != 0 && Cur().steps == 0;
  if (now != g_match_paused) {
    if (g_scene.active || ArrivalActive() || g_fade_in > 0)
      Note(now ? fmt::format("paused: the passage waits (door scene {} update {}, arrival update {}, fade {:.2f})",
                             g_scene.active ? "on" : "over", g_scene.u, ArrivalUpdates(), g_fade.load())
               : fmt::format("pause over after {} updates: the passage goes on (door scene {} update {}, arrival update {}, fade {:.2f})",
                             g_paused_for, g_scene.active ? "on" : "over", g_scene.u, ArrivalUpdates(), g_fade.load()));
    g_match_paused = now, g_paused_for = 0;
  }
  if (now) ++g_paused_for;
  PauseTest();
  return now && Cur().game;  // (HCTP's rooms: hctp_room.cpp's own standing still holds them; here only the menu is let through)
}

bool TripShot(uint8_t* base, int id, int u) {
  std::vector<Shot> shots;
  for (const DoorCam& c : Cur().doorpaths)
    if (c.door == id) {
      Shot s;
      s.from = c.from, s.fov = c.fov;
      std::copy(std::begin(c.eye), std::end(c.eye), s.eye);
      std::copy(std::begin(c.target), std::end(c.target), s.target);
      shots.push_back(s);
    }
  if (shots.empty()) return false;
  if (!g_trip) Note(fmt::format("camera trip {}: {} places", id, shots.size()));
  g_trip = true;
  svr2011::HctpTripShake(base, id, u);  // (test aid)
  SetView(base, PathAt(shots, u));
  return true;
}

void TripOver() {
  if (std::exchange(g_trip, false)) g_view.on = false;
}

// The winner's picture after a match in the rooms. The way is the first shot of HCTP's scene 6858, the one it plays for a man without a scene of
// his own: straight in front of him, from 72 away to 50 in 113 frames, the lens closing meanwhile (zoom 1 toward 4 by 0.005 of the rest a
// frame, half the picture's width 0.625 / zoom at a distance of 1) [C the disc's track, read from its conversion]. He stands at its 0, 0, and
// we take it that he faces the camera there [L]. OURS: it is stretched over `of` updates; the eye comes no lower than 10.4 (HCTP's goes on
// down to 8.3 with a man who kneels, ours stands); it looks a little above his hips, wherever he moves; and the room decides from where.
// HCTP plays it in an arena: where a wall is nearer in front of him it is seen from the side with the most room, and from nearer with a wider lens, so that he keeps his
// size in the picture.
namespace {
struct WinnerWay {
  float frame, away, up;  // (up: over his feet)
};
constexpr WinnerWay kWinnerWay[] = {{0, 72.0f, 14.4f}, {40, 61.6f, 12.0f}, {76, 57.9f, 12.4f}, {92, 52.7f, 10.4f}, {113, 50.0f, 10.4f}};
constexpr float kWinnerHips = 9.5f, kWinnerLook = 10.4f;  // (over his feet)
constexpr float kWinnerWide = 0.4916f;                    // (half the picture's height at zoom 1: 0.2458 at 2, as the gates' shots)
constexpr float kWinnerEnough = 30.0f;                    // (this much room in front of him, and he is seen from there)
struct Winner {
  uint32_t man = 0;
  float at[3] = {}, look[3] = {};  // (where he stood as it began, his feet; what the camera looks at now)
  float x = 0, z = 1, room = 0;    // (from him to the camera; how far off it may stand)
};
Winner g_won;

// Is there a floor within 6 of that height? FloorUnder sees one only just below the height it is asked at, and the rooms' ground, 0, has no collision of its own:
// asked once from 6 above, no place had one, and the camera went the old way everywhere [exe_m38f, SYM 123 and 122, 29 Dec].
bool FloorNear(PPCContext& ctx, uint8_t* base, float x, float y, float z) {
  if (y > -6.0f) return true;
  for (float h = y; h > y - 6.5f; h -= 0.5f)
    if (std::isfinite(FloorUnder(ctx, base, x, h, z))) return true;
  for (float h = y + 0.5f; h < y + 6.5f; h += 0.5f)
    if (std::isfinite(FloorUnder(ctx, base, x, h, z))) return true;
  return false;
}
// How far a camera can go from him that way. level: only over floor of about his height (SYM's Station: it stood over the rails, and the train came
// through the picture [29 Dec]).
float RoomThatWay(PPCContext& ctx, uint8_t* base, const Winner& w, float dx, float dz, bool level) {
  float free = 4.0f;
  for (float d = 6.0f; d <= kWinnerWay[0].away; d += 2.0f) {
    const float up = kWinnerLook + (kWinnerWay[0].up - kWinnerLook) * d / kWinnerWay[0].away;
    float c[3] = {w.at[0] + dx * d, w.at[1] - up, w.at[2] + dz * d};
    if (StageSphere(ctx, base, c, 2.0f, 1) > 0) break;
    if (level && !FloorNear(ctx, base, c[0], w.at[1], c[2])) break;
    free = d;
  }
  return free;
}
}  // namespace

bool WinnerShot(PPCContext& ctx, uint8_t* base, uint32_t man, int u, int of) {
  const uint32_t body = man ? Rd32(base + man + 304) : 0;
  if (!body || u < 0 || u >= of || g_scene.active || g_trip) return WinnerShotOver(), false;
  const float hips[3] = {RdF(base + body), RdF(base + body + 4), RdF(base + body + 8)};
  if (!g_winner || g_won.man != man) {
    g_won = {};
    g_won.man = man;
    g_won.at[0] = hips[0], g_won.at[1] = hips[1] + kWinnerHips, g_won.at[2] = hips[2];
    g_won.look[0] = hips[0], g_won.look[1] = g_won.at[1] - kWinnerLook, g_won.look[2] = hips[2];
    const float yaw = RdF(base + man + 276);
    int turned = 0;
    // (a SYM room is made for its camera's side only: behind a man seen from elsewhere it can be black, as in the Plaza [29 Dec]. So from there, and he
    // is turned to it, still in the black - afoot only. Without room there, as in HCTP's rooms)
    float sx = 0, sz = 0;
    const bool side_known = SymCameraSide(&sx, &sz);
    std::string why;
    if (side_known && !HasRide(man) && !svr2011::sym::OnTrain(man) && !Lying(StateOf(base, man).pose)) {
      const float side = YawToward(sx, sz);
      for (const int deg : {0, 25, -25, 50, -50}) {
        const float a = side + float(deg) * kPi / 180.0f, dx = FacingX(a), dz = FacingZ(a), room = RoomThatWay(ctx, base, g_won, dx, dz, true);
        if (room < kWinnerEnough) {
          why += fmt::format(" {}: {:.0f}", deg, room);
          continue;
        }
        g_won.x = dx, g_won.z = dz, g_won.room = room;
        const bool turn = FacingX(yaw) * dx + FacingZ(yaw) * dz < 0.9f;  // (more than 25 degrees off)
        if (turn)
          PlaceBody(base, man, RdF(base + man + 288), RdF(base + man + 292), RdF(base + man + 296), YawToward(dx, dz));
        Note(fmt::format("the winner's picture: from the room camera's side, {} degrees off it, his way {:.2f}{}", deg, yaw, turn ? ", turned to it" : ""));
        break;
      }
    }
    if (Cur().game && g_won.room < kWinnerEnough)
      Note(fmt::format("the winner's picture: not from the room camera's side ({:.2f} {:.2f}):{}{}{}{}{}", sx, sz, side_known ? "" : " not known", HasRide(man) ? " he rides" : "",
                       svr2011::sym::OnTrain(man) ? " the train has him" : "", Lying(StateOf(base, man).pose) ? " he lies" : "", why.empty() ? "" : " room, by degrees off it:" + why));
    for (const bool level : {true, false}) {  // (no such place - he stands on a roof, a ledge -: wherever there is room)
      if (g_won.room >= kWinnerEnough) break;
      for (const int deg : {0, 25, -25, 50, -50, 80, -80, 120, -120, 180}) {
        const float a = yaw + float(deg) * kPi / 180.0f, dx = FacingX(a), dz = FacingZ(a), room = RoomThatWay(ctx, base, g_won, dx, dz, level);
        if (room > g_won.room) g_won.x = dx, g_won.z = dz, g_won.room = room, turned = deg;
        if (room >= kWinnerEnough) break;
      }
    }
    Note(fmt::format("the winner's picture: he stands at ({:.1f} {:.1f} {:.1f}), seen from {} degrees off his front, room for {:.0f}, over {} updates", g_won.at[0],
                     g_won.at[1], g_won.at[2], turned, g_won.room, of));
  }
  g_winner = true;
  const float t = kWinnerWay[std::size(kWinnerWay) - 1].frame * float(u) / float(std::max(of - 1, 1));
  size_t k = 0;
  while (k + 2 < std::size(kWinnerWay) && kWinnerWay[k + 1].frame <= t) ++k;
  const WinnerWay &a = kWinnerWay[k], &b = kWinnerWay[k + 1];
  const float w = std::clamp((t - a.frame) / (b.frame - a.frame), 0.0f, 1.0f);
  const float away = a.away + (b.away - a.away) * w, up = a.up + (b.up - a.up) * w;
  // (half the picture's height where he stands; from nearer the lens is that much wider, but never wider than HCTP's widest)
  const float zoom = 4.0f - 3.0f * std::exp(-0.0050125f * t), half = kWinnerWide / zoom * away;
  const float d = std::min(away, g_won.room), lens = std::min(half / d, kWinnerWide);
  for (int i = 0; i < 3; ++i) g_won.look[i] += (hips[i] - (i == 1 ? kWinnerLook - kWinnerHips : 0.0f) - g_won.look[i]) * 0.1f;
  Shot s;
  // (on the line from what it looks at to HCTP's place: the nearer it stands the less it looks down from above)
  s.eye[0] = g_won.at[0] + g_won.x * d, s.eye[1] = g_won.at[1] - (kWinnerLook + (up - kWinnerLook) * d / away), s.eye[2] = g_won.at[2] + g_won.z * d;
  std::copy(std::begin(g_won.look), std::end(g_won.look), s.target);
  s.fov = 2.0f * same::atan(lens / kFov50 * same::tan(25.0f * kPi / 180.0f)) * 180.0f / kPi;
  SetView(base, s);
  return true;
}

void HeldUnseen(uint8_t* base, int who, bool unseen) { unseen ? HideCarried(base, who) : ShowCarried(base, who); }

uint32_t WinnerShotMan() { return g_winner ? g_won.man : 0; }

void WinnerShotOver() {
  if (std::exchange(g_winner, false) && !g_scene.active && !g_trip) g_view.on = false;
}

void FixedShot(const float eye[3], const float dir[3], float away, float zoom) {
  if (g_scene.active || g_trip || g_winner) return;
  // (closer than the match's lens: the eye goes nearer instead, as in SetView)
  const float nearer = zoom > 1.0f ? away * (1.0f - 1.0f / zoom) : 0.0f;
  for (int k = 0; k < 3; ++k) g_view.eye[k] = eye[k] + dir[k] * nearer, g_view.dir[k] = dir[k];
  g_view.zoom = std::min(zoom, 1.0f);
  g_view.on = g_fixed = true;
}

void FixedShotOver() {
  if (std::exchange(g_fixed, false) && !g_scene.active && !g_trip && !g_winner) g_view.on = false;
}

void ForgetDoorScene() {
  g_match_paused = false, g_paused_for = 0;
  g_test_left = 0;
  g_trip = g_fixed = g_winner = false;
  g_scene = {};
  g_held_object_count = 0;
  g_view = {};
  for (Carried& c : g_carried) c = {};
}

}  // namespace svr2011::hctp

namespace svr2011 {

bool HctpDoorView(float* eye, float* dir, float* zoom) {
  const auto& v = hctp::g_view;
  // Test aid: SVR2011_TEST_HCTP_VIEW=<ex>,<ey>,<ez>,<tx>,<ty>,<tz>[,<fov>] - in an HCTP room the scene is seen from that place
  // toward that point (world units, -Y up) all the time, outside a door's shot: pictures of steam, water, props.
  // (fov: a number as the door shots', more = wider; without it 2011's own lens. The men's light is off at a scaled view over 1)
  static float t[7];  // (t[6] 0: the game's own lens)
  static const bool test = [] {
    const char* s = std::getenv("SVR2011_TEST_HCTP_VIEW");
    return s && std::sscanf(s, "%f,%f,%f,%f,%f,%f,%f", &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6]) >= 6;
  }();
  if (test && !v.on && hctp::HctpRoomActive()) {
    const float d[3] = {t[3] - t[0], t[4] - t[1], t[5] - t[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len > 1e-3f) {
      for (int k = 0; k < 3; ++k) eye[k] = t[k], dir[k] = d[k] / len;
      *zoom = t[6] > 0 ? hctp::ZoomOf(t[6], 0.1495f) : 1.0f;  // (0.1495: 17 degrees high, the backstage's)
      return true;
    }
  }
  if (!hctp::HctpRoomActive()) return false;
  if (!v.on) {
    if (!hctp::AreaCamView(eye, dir, zoom)) return false;
    hctp::SoundEar(eye[0], eye[1], eye[2]);
    eye[1] -= hctp::ViewShake();
    return true;
  }
  for (int k = 0; k < 3; ++k) eye[k] = v.eye[k], dir[k] = v.dir[k];
  *zoom = v.zoom;
  return true;
}

// (free_cam.cpp UiHidden: no 2D is drawn during a scene. The pause menu is 2D: it stayed unseen until the scene was over)
bool HctpDoorSceneActive() { return hctp::DoorSceneActive() && !hctp::g_match_paused && hctp::HctpRoomActive(); }

void HctpTestPad(uint32_t user, uint8_t* state) {
  if (user != 0 || hctp::g_test_left <= 0) return;
  const uint32_t b = hctp::g_test_button;
  state[4] |= uint8_t(b >> 8), state[5] |= uint8_t(b);
}

}  // namespace svr2011

// -- Only the one going is drawn in a door scene --
//
// The game draws a wrestler's solid body in sub_82196960 (r3 = him + 1104), his layers over it in sub_82195218 (r3 = him); both
// leave out one whose +2704 isn't 0, and where that is 1 sub_822740A0 (its +48 = him) draws him see-through instead: the game's
// own way for a man who stands before the camera, set anew every frame [C asm]. So the draws are held, not that word. Without the
// first one the others stood in the scene in full [C build m5, tm5_sledge31 u 4555].
namespace {
bool HeldBack(uint32_t f) {
  const auto& s = svr2011::hctp::g_scene;
  return s.active && f && f != s.leaver && svr2011::hctp::HctpRoomActive();
}
}  // namespace

bool svr2011::hctp::SceneLeavesOut(uint32_t man) { return HeldBack(man); }

REX_EXTERN(__imp__sub_82196960);
REX_HOOK_RAW(sub_82196960) {
  if (ctx.r3.u32 && HeldBack(ctx.r3.u32 - 1104)) {
    ++svr2011::hctp::g_held_solid;
    return;
  }
  __imp__sub_82196960(ctx, base);
}

// What such a man holds: a weapon's draw (r3 = it + 1104) looks at its holder itself (+96, whose held slot +1828 is its own slot +1152) and
// leaves it out while he isn't shown (+476) [C asm]. The same test, with the scene's.
REX_EXTERN(sub_826D8590);
REX_EXTERN(sub_821510B0);  // (the motion component at r3 = an object's +1120)

namespace {
// HCTP's bending weapons (audit ALL-88; the rule is bend.cpp's). Test aid SVR2011_TEST_HCTP_BEND=<weapon folder>,<bone>,<times 5 degrees about its z>. A weapon's draw
// copies its own matrices, one a bone, into the model it shares with others of its kind: its motion component's +64 to the model's +184 and +68
// to +180 [C asm sub_821CFE58]. So the bone is turned for the length of the draw and set back: the match never sees it.
struct Bent {
  uint8_t* at[2] = {};
  uint8_t was[2][64];
  Bent(PPCContext& ctx, uint8_t* base, uint32_t weapon) {
    using namespace svr2011::hctp;
    static const std::string aid = std::getenv("SVR2011_TEST_HCTP_BEND") ? std::getenv("SVR2011_TEST_HCTP_BEND") : "";
    int kind = 0;
    float by = 0.0f;
    if (!weapon || !HctpRoomActive()) return;
    if (aid.empty() && !BendShown(base, weapon, &kind, &by)) return;
    static const size_t comma = aid.find(',');
    static const std::string folder = aid.substr(0, comma);
    static int aid_bone = 0;
    static float times = 0.0f;
    static const bool good = comma != std::string::npos && std::sscanf(aid.c_str() + comma, ",%d,%f", &aid_bone, &times) == 2 && aid_bone > 0;
    const uint32_t model = Rd32(base + weapon + 84);
    if (!model || (!aid.empty() && (!good || !svr2011::RoomsWeaponIs(Rd32(base + weapon + 80), folder.c_str())))) return;
    const auto saved = ctx;
    ctx.r3.u64 = weapon + 1120;
    sub_821510B0(ctx, base);
    const uint32_t body = ctx.r3.u32;
    ctx.r3.u64 = model;
    ctx.ctr.u64 = Rd32(base + Rd32(base + model) + 8);  // (how many bones, as the draw asks)
    REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
    const int bones = ctx.r3.s32;
    ctx = saved;
    static int told = 0;
    if (++told <= 3) REXLOG_INFO("hctp: bend test: weapon {} has {} bones, component {:08X}", Rd32(base + weapon + 80), bones, body);
    const int bone = aid.empty() ? bones - 1 : aid_bone;
    if (!body || bone < 1 || bone >= bones) return;
    if (!aid.empty()) kind = 3, by = times * 5.0f;
    const float a = by * 3.14159265f / 180.0f, c = std::cos(a), d = std::sin(a);
    // (a turn about an axis: the other two rows; z's as in the test aid, x' = c x + s y, y' = c y - s x)
    const uint32_t one = kind == 1 ? 16u : kind == 2 ? 32u : 0u, two = kind == 1 ? 32u : kind == 2 ? 0u : 16u;
    for (int k = 0; k < 2; ++k) {
      const uint32_t all = Rd32(base + body + 64 + 4 * k);
      if (!all) continue;
      at[k] = base + all + 64 * uint32_t(bone);
      std::memcpy(was[k], at[k], 64);
      for (uint32_t i = 0; i < 3; ++i) {  // (rows the axes, the fourth its place)
        if (kind > 3) {
          WrF(at[k] + 48 + 4 * i, RdF(at[k] + 48 + 4 * i) + by * RdF(at[k] + 16 * uint32_t(kind - 4) + 4 * i));
          continue;
        }
        const float x = RdF(at[k] + one + 4 * i), y = RdF(at[k] + two + 4 * i);
        WrF(at[k] + one + 4 * i, c * x + d * y), WrF(at[k] + two + 4 * i, c * y - d * x);
      }
    }
  }
  ~Bent() {
    for (int k = 0; k < 2; ++k)
      if (at[k]) std::memcpy(at[k], was[k], 64);
  }
};
}  // namespace

REX_EXTERN(__imp__sub_821CFE58);
REX_HOOK_RAW(sub_821CFE58) {
  using svr2011::hctp::Rd32;
  const uint32_t weapon = ctx.r3.u32 - 1104, holder = ctx.r3.u32 ? Rd32(base + weapon + 96) : 0;
  if (HeldBack(holder) && Rd32(base + holder + 1828) == Rd32(base + weapon + 1152)) {
    ++svr2011::hctp::g_held_weapons;
    return;
  }
  if (ctx.r3.u32 && svr2011::BackstageAccessRingWeapon(base, weapon)) return;  // (left at the ring while everybody is in the room)
  // (SYM draws no shadow under a weapon, so its rooms leave out 2011's, for every weapon in them; HCTP's rooms keep it.
  // Test aid SVR2011_TEST_HCTP_BLOB_ONLY=1: 2011's own shadow of the rooms' weapons left out, for a picture with HCTP's round spot alone. Its
  // draw tells the shadow pass by the same question)
  static const bool blob_only = std::getenv("SVR2011_TEST_HCTP_BLOB_ONLY") != nullptr;
  if (ctx.r3.u32 && svr2011::hctp::HctpRoomActive() &&
      (svr2011::hctp::Cur().game || (blob_only && svr2011::RoomsOwnWeapon(Rd32(base + weapon + 80))))) {
    const auto saved = ctx;
    ctx.r3.u64 = Rd32(base + 0x82EDC0A8);
    sub_826D8590(ctx, base);
    const bool shadow = ctx.r3.s32 != 0;
    ctx = saved;
    if (shadow) return;
  }
  const Bent bent(ctx, base, ctx.r3.u32 ? weapon : 0);
  const svr2011::WeaponPosed posed(ctx, base, ctx.r3.u32 ? weapon : 0);  // (after the bend, undone before it: weapon_pose.h)
  __imp__sub_821CFE58(ctx, base);
}

// A room object's draw (r3 = the object: its model +84, drawn by that one's +52), called by sub_824B4C40 for each pass once the
// object's own 'shown' is asked [C asm]. Nothing is written, so it is back with the
// scene's end, however that comes.
REX_EXTERN(__imp__sub_824B4A50);
REX_HOOK_RAW(sub_824B4A50) {
  using namespace svr2011::hctp;
  if (const uint32_t n = g_held_object_count.load(); n && g_scene.active && HctpRoomActive())
    for (uint32_t i = 0; i < n; ++i)
      if (g_held_objects[i] == ctx.r3.u32) {
        ++g_held_object_draws;
        return;
      }
  __imp__sub_824B4A50(ctx, base);
}

REX_EXTERN(__imp__sub_82195218);
REX_HOOK_RAW(sub_82195218) {
  if (HeldBack(ctx.r3.u32)) {
    ++svr2011::hctp::g_held_extra;
    return;
  }
  __imp__sub_82195218(ctx, base);
}

REX_EXTERN(__imp__sub_822740A0);
REX_HOOK_RAW(sub_822740A0) {
  if (HeldBack(svr2011::hctp::Rd32(base + ctx.r3.u32 + 48))) {
    ++svr2011::hctp::g_held_extra;
    return;
  }
  __imp__sub_822740A0(ctx, base);
}

// START during a door scene opened 2011's menu, unseen (no 2D is drawn then), and the scene ran on under it into the next room (the
// user, 24 Dec). HCTP has no pause there: CMoveStage sets 'padstop' and the menu is only asked for while that is 0 [C]. 2011 has
// the same word, 0x82E3CD04, read here where the menu opens [C asm]; other parts of the game count with it, so it is lent for this
// call only.
REX_EXTERN(__imp__sub_823F0E10);
REX_HOOK_RAW(sub_823F0E10) {
  using namespace svr2011::hctp;
  constexpr uint32_t kPadStop = 0x82E3CD04;
  if (!HctpRoomActive() || !Cur().loaded || !DoorPadsStopped() || Rd32(base + kPadStop)) {
    __imp__sub_823F0E10(ctx, base);
    return;
  }
  Wr32(base + kPadStop, 1);
  __imp__sub_823F0E10(ctx, base);
  Wr32(base + kPadStop, 0);
}
