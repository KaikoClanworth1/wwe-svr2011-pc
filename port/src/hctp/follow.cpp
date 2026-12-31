// HCTP rooms: the CPU follows its opponent (the user's play test of 22 Dec, points 3 and 14: "ai does not know how to
// follow me up ladders", "ai does not follow the player").
//
// 2011's CPU plays through a virtual pad: its AI writes one word (stick and buttons) and sub_8221D480(controller, word)
// hands it to his controller. Its walk toward the opponent is a straight 8-way push: no way round a wall, no idea of
// height. HCTP's CPU walks the room's area graph, cheapest way first, and climbs through the same walls as a player
// (re_play_rules.md 4). Here the ways of a room are learned from the wrestlers themselves: wherever one walks, climbs,
// jumps down or drops, that is a way the CPU can take too (a trail of points kSpace apart). When the CPU is far from
// his opponent or on another level, his stick is steered: straight at him if that way is clear, else along the
// shortest known way; near him, on the same level, the word is the AI's own again - the fighting is all 2011's.
//
// Online (P2P) a CPU is told from the other side's player by his AI, not his port (ComputerMan, lying.cpp).
// SVR2011_TEST_COM_STEER=<distance>: who steers him near a loose weapon (SteerLog).
// SVR2011_TEST_HCTP_NOFOLLOW=1 turns it off; each change of plan is logged ("follow: ...").
#include "hctp/hctp.h"
#include "backstage_normal.h"
#include "hctp/slobber_anywhere.h"

#include <chrono>
#include <queue>
#include <utility>

namespace svr2011::hctp {

namespace {

const bool kFollow = std::getenv("SVR2011_TEST_HCTP_NOFOLLOW") == nullptr;
constexpr uint32_t kCpuPort = 6;      // (+1152: 0-3 a player's pad, 6 the CPU)
constexpr float kSpace = 6.0f;        // the trail's points
constexpr float kFar = 35.0f, kNear = 18.0f, kLevel = 6.0f;  // [G] steering starts / ends; another level
constexpr int kWaitFar = 60, kWaitLevel = 20;  // [G] updates apart before it starts
constexpr int kReplan = 15;           // updates between two looks at the way
constexpr float kSightMax = 150.0f;   // the longest straight way tried
constexpr float kRunFrom = 60.0f;     // he runs while it is at least this far
constexpr int kStuck = 45, kSidestep = 25, kGiveBack = 180;
constexpr uint32_t kNoMap = 1200;  // (20 s with the learned ways where the room's map got him nowhere: OURS)
constexpr int kNoGain = 600;           // steered this long and still about where he was: the AI has him back a while
constexpr int kBadFor = 900;          // a wall that didn't come off isn't tried again for this long
constexpr int kFaceMax = 300;         // updates of trying one wall (a run-up of 20 is some 90 updates there and back)
constexpr int kLinkBadFor = 300;      // a known climb or jump

enum class Way : uint8_t { Walk, Drop, Climb, Edge, Ladder };
const char* WayName(Way w) {
  switch (w) {
    case Way::Walk: return "walk";
    case Way::Drop: return "drop";
    case Way::Climb: return "climb";
    case Way::Edge: return "jump down";
    case Way::Ladder: return "ladder down";
  }
  return "?";
}
struct Link {
  int to = 0;
  Way way = Way::Walk;
  float x = 0, y = 0, z = 0, dx = 0, dz = 0;  // (not Walk: where it starts, and the push)
  bool run = false;
  uint32_t bad_until = 0;
};
struct Point {
  float x = 0, y = 0, z = 0;
  std::vector<Link> links;
};
struct Trails {
  std::vector<Point> pts;
  std::map<std::array<int, 3>, int> at;
};
std::map<int, Trails> g_trails;  // (by the room's place in g_rooms)

struct Trail {  // a wrestler's own way so far
  uint32_t f = 0;
  int last = -1;         // the point he was at last, on his feet
  Way way = Way::Walk;   // how he is getting to the next
  bool lost = true;      // (thrown, in a move, put somewhere: not a way)
  bool run = false;
  uint32_t act = 0;
  float x = 0, y = 0, z = 0, dx = 0, dz = 0;      // his last update on his feet, and how he moved
  float sx = 0, sy = 0, sz = 0, sdx = 0, sdz = 0; // where the climb / drop began
};
Trail g_trail[8];

struct Steer {
  uint32_t f = 0;
  bool on = false;
  int apart = 0, plan_in = 0;
  float gx = 0, gz = 0;     // the point he walks to
  // (points further along the known way, the furthest first: one is tried an update, the first he can go straight to is his goal. All at once
  // took 20 to 40 ms in rooms with much collision [L m35_any, room 35])
  struct Ahead {
    float x, y, z, gx, gz;  // (the point, and where he then goes)
  };
  std::vector<Ahead> ahead;
  bool known = false;       // (his goal is such a point)
  bool special = false;     // he is doing a link that isn't a walk (from, link)
  int from = -1, link = -1, special_t = 0;
  int stuck_t = 0, side = 1, side_t = 0, stuck_n = 0, rest = 0;
  float mx = 0, mz = 0;
  int gain_t = 0;           // (updates since he was last looked at, and where)
  float hx = 0, hz = 0;
  uint32_t blind_until = 0;  // (the straight way failed: not again before this)
  uint32_t no_map = 0;       // (nor the room's map, comareas.cpp)
  int ride = 0, ride_t = 0, leg = 0, leg_t = 0;  // (1 on his way to a vehicle, 2 on it; the point of his route)
  bool ride_fork = false, ride_off = false;
  float ride_x = 0, ride_z = 0;  // (where he last was; no way made for 2 s: he backs out for 75 updates)
  int ride_still = 0, ride_back = 0;
  uint32_t ride_next = 0;
  bool face_on = false;      // he goes to a wall that can be climbed, or pushes into it
  ClimbFace face;
  int face_t = 0;
  int up = 0, up_t = 0;      // (his run-up at a wall: 0 not begun, 1 stepping back for it, 2 running at it)
  float back = 0;            // (how far back)
  std::vector<std::pair<ClimbFace, uint32_t>> tried;  // (walls he has used or that didn't come off: not before)
  int cage_t = 0;
  std::string plan;
  uint32_t word = 0;         // what his controller gets (0: the AI's own)
  bool mute = false;         // (comchoice.cpp has him: 0 is nothing pressed)
  bool no_whip = false;      // (the AI's whip button is taken out: ComOwnWhipOnly)
  int way = -1;              // (the way he was pushed last, 0-7 as the world's, and when: PushWord)
  uint32_t way_at = 0;
};
Steer g_steer[8];
Steer* g_pushed = nullptr;   // (whose word is being made)
// (what the controllers read, maybe on another thread: who, and his word)
std::atomic<uint32_t> g_word_of[8], g_word[8];
std::atomic<bool> g_mute[8], g_no_whip[8];
void Publish() {
  for (size_t i = 0; i < 8; ++i) g_word_of[i] = g_steer[i].f, g_word[i] = g_steer[i].word, g_mute[i] = g_steer[i].mute, g_no_whip[i] = g_steer[i].no_whip;
}
uint32_t g_now = 0;  // updates
// (test aid SVR2011_TEST_COM_STEER=<distance, 10>: SteerLog. The word his AI wrote last and the one he got, kept only for it)
const float g_steer_log = [] {
  const char* v = std::getenv("SVR2011_TEST_COM_STEER");
  return v ? (std::atof(v) > 0.0 ? float(std::atof(v)) : 10.0f) : 0.0f;
}();
std::atomic<uint32_t> g_ai_word[8], g_got_word[8];
std::atomic<bool> g_stopped[8];  // (a door scene, or his pad is held)
// (his opponent is still in the last of a move's landing, and may come to lie in the big down: he draws when that is known. +t: updates of it)
struct Waits {
  uint32_t f = 0;
  int t = 0;
  std::atomic<bool> on = false, still = false;
};
Waits g_waits[8];
constexpr int kLandMax = 150;  // [ours] a safe end

// The one who did the move is on his feet about 46 updates before the other's landing is over [C m2_winezb u 11822-11868], and 2011's AI takes that
// one for a man who is down. HCTP's computer draws for a lying man only once he lies: so its 100 % for a cover (the big down) was lost
// to a draw made before it. Only when the big down can come (ComesToLie in lying.cpp has the same tests).
bool LandsSoon(uint8_t* base, uint32_t f, uint32_t o) {
  const uint32_t act = Rd32(base + o + 212) & 0x7FFF, with = Rd32(base + o + 96), hp = Rd32(base + o + 2572);
  if (act < 2 || !hp || base[o + 446] || !(with == f || (!with && ((act >= 441 && act <= 452) || (act >= 471 && act <= 482))))) return false;
  const LastHit hit = LastHitOn(base, o);
  return hit.by == f && hit.power >= 2 && RdF(base + o + 1760) >= 121.0f && EmptyParts(base, hp) > 0;
}
int g_room_was = -1;

void Note(const std::string& s) {
  REXLOG_INFO("hctp: {}", s);
  UpdateLogNote(s);
}

// The floor he would stand on at (x, z) coming from height y: a step up or down of kStepUp at most. NAN: none.
float StepFloor(PPCContext& ctx, uint8_t* base, float x, float y, float z) {
  for (float d : {0.0f, -2.0f, 2.0f, -4.0f, 4.0f}) {
    const float floor = FloorUnder(ctx, base, x, y + d, z);
    if (!std::isnan(floor)) return floor;
  }
  return y > -2.0f ? 0.0f : NAN;  // (the world floor is not in every room's triangles)
}

// Whether he can walk straight from a to b: a floor all the way, no wall at knee or chest height, and b's height at
// the end.
bool ClearWalk(PPCContext& ctx, uint8_t* base, float ax, float ay, float az, float bx, float by, float bz) {
  const float dx = bx - ax, dz = bz - az, d = std::sqrt(dx * dx + dz * dz);
  constexpr float kStep = 2.0f, kBody = 2.5f;
  const int n = std::max(1, int(std::ceil(d / kStep)));
  float y = ay, near_y = 0;
  StageNear near_him(ctx, base);
  for (int k = 1, near_to = 0; k <= n; ++k) {
    const float x = ax + dx * float(k) / float(n), z = az + dz * float(k) / float(n);
    if (k > near_to || std::fabs(y - near_y) > 1.0f) {  // (for five steps: they reach 3 over and 13 up from his height, 4 to each side)
      const int mid = std::min(k + 2, n);
      near_y = y, near_to = k + 4;
      near_him.Around(ax + dx * float(mid) / float(n), y - 4.0f, az + dz * float(mid) / float(n), 10.0f);
    }
    y = StepFloor(ctx, base, x, y, z);
    if (std::isnan(y)) return false;
    for (float up : {5.0f, 11.0f}) {
      float c[3] = {x, y - up, z};
      if (StageSphere(ctx, base, c, kBody, 1) <= 0) continue;
      const float px = c[0] - x, pz = c[2] - z;
      // (pushed back against his way: a wall in front; beside it he slides along)
      if (d > 0.1f && (px * dx + pz * dz) / d < -0.05f) return false;
    }
  }
  return std::fabs(y - by) < 4.0f;
}

int PointAt(Trails& t, float x, float y, float z, bool* fresh) {
  const std::array<int, 3> key = {int(std::lround(x / kSpace)), int(std::lround(y / kSpace)), int(std::lround(z / kSpace))};
  const auto [it, added] = t.at.try_emplace(key, int(t.pts.size()));
  if (added) t.pts.push_back({x, y, z, {}});
  *fresh = added;
  return it->second;
}

void AddLink(Trails& t, int a, const Link& l) {
  if (a < 0 || a == l.to) return;
  for (Link& o : t.pts[size_t(a)].links)
    if (o.to == l.to && o.way == l.way) return;
  t.pts[size_t(a)].links.push_back(l);
  if (l.way != Way::Walk)
    Note(fmt::format("follow: a way learned - {} from ({:.0f} {:.0f} {:.0f}) to ({:.0f} {:.0f} {:.0f})", WayName(l.way), l.x,
                     l.y, l.z, t.pts[size_t(l.to)].x, t.pts[size_t(l.to)].y, t.pts[size_t(l.to)].z));
}
void Join(Trails& t, int a, int b) { AddLink(t, a, {.to = b}), AddLink(t, b, {.to = a}); }

// Each wrestler's way, an update at a time.
void NoteTrail(PPCContext& ctx, uint8_t* base, Trails& t, int i, uint32_t f) {
  Trail& r = g_trail[i];
  if (r.f != f) r = {f};
  const FState& st = State(i);
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const uint32_t ours = OurAct(base, f);
  const float jump = same::hypot(x - r.x, z - r.z);
  if (st.paired || Arriving(f) || RideLabel(f, i)) {
    r.lost = true, r.act = 0;
    return;
  }
  if (ours) {
    // (a room act: a climb if it ends higher; the jumps down and the ladder by their keys)
    if (r.act != ours && !r.lost && r.last >= 0 && r.act == 0) {
      const float yaw = RdF(base + f + 276);
      r.sx = r.x, r.sy = r.y, r.sz = r.z, r.sdx = FacingX(yaw), r.sdz = FacingZ(yaw);
      if ((ours == kJumpDown || ours == kStepIn) && r.y < -20.0f) r.way = Way::Edge, r.sdx = -r.sdx, r.sdz = -r.sdz;
      else if (ours == RoomKey(12070)) r.way = Way::Ladder;
      else r.way = Way::Climb;
    }
    r.act = ours;
    return;
  }
  r.act = 0;
  const bool landing = st.act == 285;
  if (!landing && !OnFeet(st.pose)) {
    r.lost = true;
    return;
  }
  // (on his last point, not moved since: nothing below would change, and a floor gone from under him moves him first)
  const bool same_place = r.last >= 0 && !r.lost && r.way == Way::Walk && x == r.x && y == r.y && z == r.z;
  if (same_place && !AskAll()) return void(r.run = !landing ? st.pose == Pose::Run : r.run);
  const float floor = y > -1.0f ? 0.0f : FloorUnder(ctx, base, x, y, z);
  if (std::isnan(floor)) {  // (in the air: off an edge if he was walking)
    if (r.way == Way::Walk && !r.lost)
      r.way = Way::Drop, r.sx = r.x, r.sy = r.y, r.sz = r.z, r.sdx = r.dx, r.sdz = r.dz;
    return;
  }
  if (landing) return;
  bool fresh = false;
  const int n = PointAt(t, x, y, z, &fresh);
  if (r.way == Way::Walk && !r.lost && jump > 8.0f) r.lost = true;  // (put somewhere)
  if (r.last >= 0 && r.last != n && r.last < int(t.pts.size())) {
    const Point& p = t.pts[size_t(r.last)];
    const float dy = y - p.y;
    if (r.lost) {
      if (same::hypot(x - p.x, z - p.z) < 60.0f && ClearWalk(ctx, base, p.x, p.y, p.z, x, y, z)) Join(t, r.last, n);
    } else if (r.way == Way::Climb ? dy < -6.0f : r.way == Way::Drop ? dy > 4.0f : r.way != Way::Walk && dy > 6.0f) {
      AddLink(t, r.last, {.to = n, .way = r.way, .x = r.sx, .y = r.sy, .z = r.sz, .dx = r.sdx, .dz = r.sdz, .run = r.run});
    } else if (r.way == Way::Walk && std::fabs(dy) < 5.0f) {
      Join(t, r.last, n);
    }
  }
  if (fresh)  // (the ways across, where two trails pass by each other)
    for (int k = 0; k < int(t.pts.size()); ++k) {
      const Point& q = t.pts[size_t(k)];
      if (k != n && same::hypot(q.x - x, q.z - z) < kSpace * 1.6f && std::fabs(q.y - y) < 4.0f &&
          ClearWalk(ctx, base, x, y, z, q.x, q.y, q.z))
        Join(t, n, k);
    }
  r.last = n, r.way = Way::Walk, r.lost = false, r.run = st.pose == Pose::Run;
  if (const float d = same::hypot(x - r.x, z - r.z); d > 0.05f) r.dx = (x - r.x) / d, r.dz = (z - r.z) / d;
  r.x = x, r.y = y, r.z = z;
}

// The cheapest way from a to b: (point, link taken from it) in order. HCTP's costs in spirit: high ground and drops
// are dearer than the floor.
std::vector<std::pair<int, int>> FindWay(const Trails& t, int a, int b) {
  std::vector<std::pair<int, int>> way;
  if (a < 0 || b < 0 || a == b) return way;
  const size_t n = t.pts.size();
  std::vector<float> cost(n, 1e9f);
  std::vector<std::pair<int, int>> prev(n, {-1, -1});
  using Item = std::pair<float, int>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
  cost[size_t(a)] = 0, open.push({0.0f, a});
  while (!open.empty()) {
    const auto [c, k] = open.top();
    open.pop();
    if (k == b) break;
    if (c > cost[size_t(k)]) continue;
    const Point& p = t.pts[size_t(k)];
    for (int j = 0; j < int(p.links.size()); ++j) {
      const Link& l = p.links[size_t(j)];
      if (l.bad_until > g_now) continue;
      const Point& q = t.pts[size_t(l.to)];
      const float to = c + same::hypot(q.x - p.x, q.z - p.z) + (l.way == Way::Walk ? 0.0f : 30.0f);
      if (to >= cost[size_t(l.to)]) continue;
      cost[size_t(l.to)] = to, prev[size_t(l.to)] = {k, j}, open.push({to, l.to});
    }
  }
  if (cost[size_t(b)] > 1e8f) return way;
  for (int k = b; k != a; k = prev[size_t(k)].first) way.push_back(prev[size_t(k)]);
  std::reverse(way.begin(), way.end());
  return way;
}

// From which points there is a way to b: as FindWay from each of them, in one search from b back.
std::vector<char> ReachesTo(const Trails& t, int b) {
  const size_t n = t.pts.size();
  std::vector<char> yes(n, 0);
  if (b < 0) return yes;
  std::vector<std::vector<int>> from(n);
  for (size_t k = 0; k < n; ++k)
    for (const Link& l : t.pts[k].links)
      if (l.bad_until <= g_now) from[size_t(l.to)].push_back(int(k));
  std::vector<int> open = {b};
  while (!open.empty()) {
    const int k = open.back();
    open.pop_back();
    for (int a : from[size_t(k)])
      if (!std::exchange(yes[size_t(a)], 1)) open.push_back(a);
  }
  return yes;
}

// (for the log only: a part of this that takes a good piece of an update; nothing goes by it)
struct SlowNote {
  const char* what;
  size_t points;
  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  ~SlowNote() {
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (ms > 4.0) Note(fmt::format("follow: slow: {} took {:.1f} ms ({} points known)", what, ms, points));
  }
};

// The controller word for a push toward (dx, dz): the high half's low byte is the stick, 0x80 | way << 4 (all the way
// over). The 8 ways count from the camera: sub_8221CDF0 turns one into the world's, way * 45 degrees the yaw he
// then faces: 0 -z, 2 -x, 4 +z, 6 +x. [C build 26: with the half turn more this had before, he ran straight away from
// the player: follow26 u 2199 wanted +z, went -z; snd1 u 5534 wanted -x, turned to +x])
// He keeps his way until the goal is more than 36 degrees off it. By the nearest of the 8 alone he comes to the line between two of them and
// then turns from one to the other every few updates, each time from a stand: 0.03 an update instead of 0.25 [C m30_start30, his ways to a
// weapon: 22.5 degrees off to within half a degree].
uint32_t PushWord(PPCContext& ctx, uint8_t* base, float dx, float dz, bool run) {
  constexpr float kKeep = 0.8f;  // [ours] (of 45 degrees; the nearest way alone is 0.5)
  const float turn = same::atan2(-dx, -dz) / 0.785398f;
  uint32_t want = uint32_t(std::lround(turn) + 8) & 7;
  if (Steer* s = g_pushed) {
    if (s->way >= 0 && g_now - s->way_at <= 2) {
      float off = std::fabs(turn - float(s->way));
      if (off > 4.0f) off = std::fabs(off - 8.0f);
      if (off <= kKeep) want = uint32_t(s->way);
    }
    s->way = int(want), s->way_at = g_now;
  }
  uint32_t way = want;
  if (Rd32(base + 0x82E3CD4C)) {
    const auto saved = ctx;
    for (uint32_t k = 0; k < 8; ++k) {
      ctx.r3.u64 = 0, ctx.r4.u64 = k;
      sub_8221CDF0(ctx, base);
      if (ctx.r3.u32 == want) {
        way = k;
        break;
      }
    }
    ctx = saved;
  }
  return (0x80u | way << 4) << 16 | (run ? kButtonRun : 0);
}

uint32_t Opponent(uint8_t* base, uint32_t f) {
  const uint32_t set = Rd32(base + f + 2224);
  for (uint32_t k = 0; k < 8; ++k)
    if (const uint32_t o = RoomChar(base, k); o && o == set && o != f) return o;
  float d2 = 0;
  return Nearest(base, f, &d2);
}

// Where he can pick up a known way to b: his own trail may not reach it (thrown off a roof, he landed where nobody had
// walked, and stood under the player 24 s though he had climbed up from there himself [C the user's game, build 27,
// 07:45:28]). The nearest points on his level with a way to b, one he can walk straight to before one he can't.
int WayIn(PPCContext& ctx, uint8_t* base, const Trails& t, float x, float y, float z, int b) {
  constexpr float kReach = 90.0f;
  constexpr size_t kTries = 12;
  std::vector<std::pair<float, int>> close;
  for (int k = 0; k < int(t.pts.size()); ++k) {
    const Point& p = t.pts[size_t(k)];
    if (const float d = same::hypot(p.x - x, p.z - z); std::fabs(p.y - y) < 4.0f && d < kReach) close.push_back({d, k});
  }
  std::sort(close.begin(), close.end());
  const SlowNote slow{"the way in", t.pts.size()};
  const std::vector<char> reaches = ReachesTo(t, b);
  int second = -1;
  size_t tried = 0;
  for (const auto& [d, k] : close) {
    if (k != b && !reaches[size_t(k)]) continue;
    if (ClearWalk(ctx, base, x, y, z, t.pts[size_t(k)].x, t.pts[size_t(k)].y, t.pts[size_t(k)].z)) return k;
    if (second < 0) second = k;
    if (++tried >= kTries) break;
  }
  return second;
}

void Plan(Steer& s, int i, std::string what) {
  if (s.plan == what) return;
  s.plan = std::move(what);
  Note(fmt::format("follow: fighter {} at ({:.0f} {:.0f} {:.0f}): {}", i, g_trail[i].x, g_trail[i].y, g_trail[i].z, s.plan));
}

void Off(Steer& s, int i, const char* why) {
  if (s.on) Plan(s, i, why);
  s.ahead.clear(), s.known = false;
  s.on = false, s.special = false, s.face_on = false, s.word = 0, s.stuck_t = 0, s.stuck_n = 0, s.side_t = 0;
}

bool WaitsForHim(PPCContext& ctx, uint8_t* base, Steer& s, int i, uint32_t f, uint32_t o) {
  Waits& w = g_waits[i];
  if (w.f != f) w.f = f, w.t = 0;
  const FState& st = State(i);
  const bool lands = svr2011::HctpDownRules() && LandsSoon(base, f, o), free = OnFeet(st.pose) && !st.paired && !OurAct(base, f);
  if (!lands) w.t = 0;
  else if (free) ++w.t;
  if (w.t == 1) Note(fmt::format("follow: fighter {} waits until his man lies", i));
  w.on = lands && w.t <= kLandMax, w.still = w.on && free;
  if (!w.still) return false;
  const float dx = RdF(base + o + 288) - RdF(base + f + 288), dz = RdF(base + o + 296) - RdF(base + f + 296);
  Off(s, i, "waits until his man lies");
  s.word = same::hypot(dx, dz) > 10.0f ? PushWord(ctx, base, dx, dz, false) : 0;
  return true;
}

// Room 30, one of the two in the closed cage and the other outside: HCTP's CPU walks to a wire wall, grabs it and shakes it
// down with the button (ST30CageShake, 12 presses), then walks out through the gap; nobody climbs out from inside
// (re_play_rules.md 8). -> he is seen to.
bool CageWay(PPCContext& ctx, uint8_t* base, Steer& s, int i, uint32_t f, uint32_t o) {
  if (HctpRoom() != 30) return false;
  int side = 0;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const bool in = CageCell(f, base, &side) == 1, his = CageCell(o, base, &side) == 1;
  const uint32_t press = g_now / 5 % 2 ? kButtonA : 0;
  if (g_fs[i].wall >= 0) return s.word = press, true;  // (he has it: shake)
  if (in == his || y < -5.0f || OurAct(base, f) || !OnFeet(State(i).pose)) return s.cage_t = 0, false;
  if (++s.cage_t < kWaitFar) return false;
  const Prop* wall = nullptr;
  float best = 1e9f;
  for (const Prop& p : Cur().props)
    if (p.kind == "wall")  // (a gap before any wall that stands)
      if (const float d = same::hypot(p.x - x, p.z - z) + (p.state ? 0.0f : 1000.0f); d < best) best = d, wall = &p;
  if (!wall) return false;
  const bool east = wall->x > 155.0f;
  const float nx = east ? 1.0f : 0.0f, nz = east ? 0.0f : 1.0f, me = in ? -1.0f : 1.0f;  // (out of the cage; his side)
  const float ax = wall->x + nx * me * 6.0f, az = wall->z + nz * me * 6.0f, d = same::hypot(ax - x, az - z);
  const float across = std::fabs((x - wall->x) * nz + (z - wall->z) * nx);  // (off the panel's middle, along it)
  Plan(s, i, fmt::format("{} the cage: {} {}", in ? "out of" : "into", wall->state ? "through the gap at" : "tears down", wall->name));
  s.on = true, s.special = false, s.face_on = false, s.plan_in = 0;
  if (across > 3.0f && d > 3.0f) s.word = PushWord(ctx, base, ax - x, az - z, false);
  else if (wall->state) s.word = PushWord(ctx, base, -nx * me, -nz * me, false);
  else s.word = PushWord(ctx, base, -nx * me, -nz * me, false) | press;
  return true;
}

// At a wall to climb: the way along it to where the climb is (x, z), if he is off to the side of that; else into it. (He
// pushed at x 141-149 where the ladder ends at about 141, touching nothing [C build 29 pl29m u 4150, 6985].)
void Into(float x, float z, float at_x, float at_z, float* dx, float* dz, float slack) {
  const float side = (at_x - x) * -*dz + (at_z - z) * *dx;  // (to his place, along the wall)
  if (std::fabs(side) <= slack) return;
  const float ax = -*dz, az = *dx;
  *dx = side > 0 ? ax : -ax, *dz = side > 0 ? az : -az;
}

bool SameFace(const ClimbFace& a, const ClimbFace& b) {
  return same::hypot(a.x - b.x, a.z - b.z) < 12.0f && a.dx * b.dx + a.dz * b.dz > 0.8f;
}

// Up a wall as HCTP climbs: at a run only. He steps back from (wx, wz), 5 in front of it, as far as there is a clear floor
// for (20 at most), then runs straight at it; wallclimb.cpp starts the act as he gets there. Not up: again from the start.
void RunUp(PPCContext& ctx, uint8_t* base, Steer& s, int i, float x, float y, float z, float wx, float wz, float dx, float dz) {
  constexpr float kBack[] = {20.0f, 16.0f, 12.0f, 8.0f};
  constexpr int kBackMax = 90, kRunMax = 75;
  if (!s.up) {
    s.up = 1, s.up_t = 0, s.back = 0;
    for (float b : kBack)
      if (ClearWalk(ctx, base, wx, y, wz, wx - dx * b, y, wz - dz * b)) {
        s.back = b;
        break;
      }
    Note(fmt::format("follow: fighter {}: a run-up of {:.0f} at the wall at ({:.0f} {:.0f})", i, s.back, wx, wz));
  }
  ++s.up_t;
  if (s.up == 1) {
    const float bx = wx - dx * s.back - x, bz = wz - dz * s.back - z;
    if (same::hypot(bx, bz) > 3.0f && s.up_t < kBackMax) return void(s.word = PushWord(ctx, base, bx, bz, false));
    s.up = 2, s.up_t = 0;
  }
  if (s.up_t > kRunMax) return void(s.up = 0);
  const float to = (wx - x) * dx + (wz - z) * dz;
  if (to > 8.0f) Into(x, z, wx, wz, &dx, &dz, 6.0f);  // (well off to a side: across first)
  s.word = PushWord(ctx, base, dx, dz, true);
}

// No way known up to him: the wall that can be climbed nearest on the way, whether or not anyone has used it.
bool FindFace(uint8_t* base, Steer& s, float x, float y, float z, float ox, float oy, float oz) {
  std::erase_if(s.tried, [](const auto& t) { return t.second <= g_now; });
  float best = 1e9f;
  for (const ClimbFace& c : ClimbFaces(base, x, y, z)) {
    if (c.attr == 0xDC && oy > -30.0f) continue;  // (the truck's roof, -34.5: only if he is up there)
    if (std::any_of(s.tried.begin(), s.tried.end(), [&](const auto& t) { return SameFace(t.first, c); })) continue;
    if (const float d = same::hypot(c.x - x, c.z - z) + same::hypot(c.x - ox, c.z - oz); d < best) best = d, s.face = c;
  }
  return best < 1e8f;
}

// HCTP's CPU drives (re_play_rules.md 10.9 [C]): empty-handed, its opponent 25 or more away, it takes the forklift within
// 60 of it, else the motorbike within 100, 30 times in 100 each; on it two laps of four fixed points (one time in ten it
// gets off at once), then off. It doesn't chase: with the opponent within 15 it taps B (the bike's grab, the forklift's
// forks). How often it thinks of it is ours. -> he is seen to.
constexpr int kRideThink = 180;                    // [G] updates between two tries
constexpr int kLegMax = 500, kRideMax = 3000;      // [ours] a point he can't get to; the whole ride
// Test aid SVR2011_TEST_HCTP_RIDER=<1 forklift, 2 motorbike>: the first computer man sits on it from where he is, stays there without driving and is
// put back ten seconds after he came off: for throws and blows at a rider. (SYM's rooms read the name themselves: sym/vehicles.cpp)
int TestRider(const uint8_t* base, int i) {
  static const char* v = std::getenv("SVR2011_TEST_HCTP_RIDER");
  const int seat = v ? std::atoi(v) : 0;
  if (seat != 1 && seat != 2) return 0;
  for (int k = 0; k < i; ++k)
    if (const uint32_t m = RoomChar(base, uint32_t(k)); m && ComputerMan(base, m)) return 0;
  return seat;
}
bool RideWay(PPCContext& ctx, uint8_t* base, Steer& s, int i, uint32_t f, uint32_t o) {
  const FState& st = State(i);
  Prop* fork = FindKind("forklift");
  Prop* bike = FindKind("bike");
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const float d = same::hypot(RdF(base + o + 288) - x, RdF(base + o + 296) - z);
  if ((fork && g_fork.rider == f) || (bike && bike->ride.man == f)) {
    if (s.ride != 2) s.ride = 2, s.ride_t = 0, s.leg = 0, s.leg_t = 0, s.ride_off = RoomRand() % 10 == 0, s.ride_still = s.ride_back = 0;
    s.on = true, s.special = false, s.face_on = false, s.stuck_t = 0;
    if (s.leg >= 8 || ++s.ride_t > kRideMax) s.ride_off = true;
    if (TestRider(base, i)) {
      Plan(s, i, "test: sits still on his ride");
      s.word = 0, s.mute = true;  // (nothing pressed, his AI's X neither [C tm12_ridb196 u 6650 on])
    } else if (s.ride_off) {
      Plan(s, i, "gets off his ride");
      s.word = g_now % 16 < 3 ? kButtonY : 0, s.mute = true;
    } else if (st.paired) {  // (the bike drags a man: it lets go by itself)
    } else {
      constexpr float kRoute[4][2] = {{-30, 0}, {60, 0}, {60, -60}, {-30, -60}};  // (HCTP's; ours 140.1 - x, -438 - z)
      const float dx = 140.1f - kRoute[s.leg & 3][0] - x, dz = -438.0f - kRoute[s.leg & 3][1] - z, gap = same::hypot(dx, dz);
      Plan(s, i, fmt::format("drives, point {} of 8", s.leg + 1));
      const float yaw = RdF(base + f + 276);
      const bool ahead = (dx * FacingX(yaw) + dz * FacingZ(yaw)) / gap > 0.5f;
      // (their turning circles are 15 and 25 whatever the speed: a point beside him that near is passed, or he circles it)
      if (gap < 10.0f || (!ahead && gap < (g_fork.rider == f ? 20.0f : 30.0f)) || ++s.leg_t > kLegMax) {
        ++s.leg, s.leg_t = 0;
        return true;
      }
      if (same::hypot(x - s.ride_x, z - s.ride_z) > 2.0f) s.ride_x = x, s.ride_z = z, s.ride_still = 0;
      else if (++s.ride_still > 120) s.ride_still = 0, s.ride_back = 75;
      if (s.ride_back > 0) {
        --s.ride_back;
        s.word = kButtonX;
        return true;
      }
      s.word = PushWord(ctx, base, dx, dz, false) | kButtonA;
      // (a man on his feet within 15: a tap at B as he goes by - HCTP's stops for it, and stood reaching for one who lay
      // there [C build 34 t34_rides u 5468])
      if (d < 15.0f && OnFeet(ReadState(base, o).pose) && g_now % 32 < 3)
        s.word = bike && bike->ride.man == f ? (s.word & ~kButtonA) | kButtonB : s.word | kButtonB;  // (on the bike the gas goes before the reach)
    }
    return true;
  }
  const int seat = TestRider(base, i);
  if (s.ride == 2) {
    s.ride = 0, s.ride_next = g_now + (seat ? 600 : kRideThink);
    Off(s, i, "off his ride - his AI's own");
    return false;
  }
  if (!g_com_rides || HctpRoom() != 31 || OurAct(base, f) || !CanInteract(st, nullptr) || y < -2.9f) return s.ride = 0, false;
  // (the nearer of the forklift's two boarding points, 10 to its sides)
  float fx = 0, fz = 0, bx = 0, by = 0, bz = 0;
  if (fork) {
    const float cx = 10.0f * same::cos(g_fork.heading), cz = -10.0f * same::sin(g_fork.heading);
    const float side = (x - g_fork.x) * cx + (z - g_fork.z) * cz >= 0.0f ? 1.0f : -1.0f;
    fx = g_fork.x + side * cx, fz = g_fork.z + side * cz;
  }
  if (bike) RideSpot(*bike, &bx, &by, &bz);
  const bool fork_free = fork && !g_fork.rider && !g_fork.state, bike_free = bike && !bike->ride.man && bike->cooldown <= 0;
  if (seat) {
    if (g_now < std::max<uint32_t>(s.ride_next, 60) || st.weapon) return false;
    s.ride_next = g_now + 60;
    return seat == 1 ? fork_free && ForkliftGetOn(ctx, base, *fork, f, i, fx, fz) : bike_free && RideTake(ctx, base, *bike, f, i);
  }
  if (s.ride == 0) {
    if (d < 25.0f || s.special || s.face_on || g_now < s.ride_next) return false;
    s.ride_next = g_now + kRideThink;
    if (fork_free && same::hypot(fx - x, fz - z) < 60.0f && RoomRand() % 100 < 30) s.ride = 1, s.ride_fork = true;
    else if (bike_free && same::hypot(bx - x, bz - z) < 100.0f && std::fabs(by - y) < 15.0f && RoomRand() % 100 < 30) s.ride = 1, s.ride_fork = false;
    else return false;
    s.ride_t = 0;
    Plan(s, i, s.ride_fork ? "goes for the forklift" : "goes for the motorbike");
  }
  const float dx = (s.ride_fork ? fx : bx) - x, dz = (s.ride_fork ? fz : bz) - z, gap = same::hypot(dx, dz);
  s.on = true;
  bool give_up = !(s.ride_fork ? fork_free : bike_free) || d < 15.0f || ++s.ride_t > 400;
  if (!give_up && gap < 11.0f) {
    if (s.ride_fork ? ForkliftGetOn(ctx, base, *fork, f, i, x, z) : RideTake(ctx, base, *bike, f, i)) return true;
    give_up = true;
  }
  if (give_up) {
    s.ride = 0;
    Off(s, i, "leaves the vehicle - his AI's own");
    return false;
  }
  s.word = PushWord(ctx, base, dx, dz, gap > kRunFrom);
  return true;
}

void SteerCpu(PPCContext& ctx, uint8_t* base, Trails& t, int i, uint32_t f) {
  Steer& s = g_steer[i];
  if (s.f != f) s = {f};
  g_pushed = &s;
  s.word = 0, s.mute = s.no_whip = false;
  const FState& st = State(i);
  const uint32_t o = Opponent(base, f);
  int oi = -1;
  for (int k = 0; k < 8; ++k)
    if (o && RoomChar(base, uint32_t(k)) == o) oi = k;
  s.no_whip = ComOwnWhipOnly(base, i, f, o, oi);
  if (oi < 0) g_waits[i].on = g_waits[i].still = false;
  else if (WaitsForHim(ctx, base, s, i, f, o)) return;
  if (Cur().game && Cur().game->com)
    if (uint32_t word = 0; Cur().game->com(ctx, base, i, f, &word)) {
      Off(s, i, "does what his room's game has him do"), s.apart = 0, s.mute = true, s.word = word;
      return;
    }
  if (oi >= 0 && RideWay(ctx, base, s, i, f, o)) return;
  if (oi >= 0 && ComChooses(ctx, base, i, f, o, oi, s.special || s.face_on, &s.word)) {
    const uint32_t word = s.word;  // (Off clears it: he chose and then stood, 1450 updates of it in m29_start30)
    Off(s, i, "does what he has chosen"), s.apart = 0, s.mute = true;
    s.word = word;
    return;
  }
  s.word = 0;
  if (oi < 0 || st.paired) return Off(s, i, "his AI's own (no opponent, or in a move)");
  if (CageWay(ctx, base, s, i, f, o)) return;
  if (s.rest > 0) {
    --s.rest;
    return;
  }
  if (OurAct(base, f)) {  // (the climb or the jump he was to do has begun, or a gimmick has him)
    if (s.face_on) s.tried.push_back({s.face, g_now + 1200}), s.face_on = false;  // (not round and round)
    s.special = false, s.plan_in = 0, s.stuck_t = 0, s.stuck_n = 0;
    return;
  }
  if (!OnFeet(st.pose)) return;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const float ox = RdF(base + o + 288), oy = RdF(base + o + 292), oz = RdF(base + o + 296);
  const float d = same::hypot(ox - x, oz - z);
  // (a room game's own way; here: one he takes though nothing seems to stand between them - the train's side)
  const auto game_way = [&](bool clear, WayTo& to) { return Cur().game && Cur().game->way && Cur().game->way(base, f, o, clear, to); };
  // (HCTP's own map, comareas.cpp; not for a while where it got him nowhere. Up: only where a wall to climb stands near)
  const auto area_way = [&](WayTo& to) {
    if (Cur().game || s.no_map > g_now || !AreaWay(ctx, base, x, y, z, ox, oy, oz, to)) return false;
    if (!to.climb) return true;
    float best = 45.0f;
    for (const ClimbFace& c : ClimbFaces(base, x, y, z))
      if (const float e = same::hypot(c.x - to.x, c.z - to.z); e < best) best = e, s.face = c, s.face_on = true;
    return s.face_on;
  };
  WayTo to;
  const bool apart = game_way(true, to);
  const bool level = std::fabs(oy - y) <= kLevel && !apart;
  // (his opponent rides: HCTP's CPU attacks him as any standing man - re_play_rules.md 10.9; 2011's stood beside the
  // forklift for 82349 updates [C build 32 m32_fork]. Up to him, then a strike about every second, by the pad)
  if (const float reach = RiderReach(base, o, x, z); reach > 0.0f && level && d < kFar) {
    s.on = true, s.special = false, s.face_on = false, s.plan_in = 0, s.stuck_t = 0, s.gain_t = 0, s.apart = 0;
    Plan(s, i, fmt::format("attacks fighter {}, who is riding", oi));
    const uint32_t beat = g_now % 64;
    if (d > reach - 1.0f) {
      const bool round = g_now / 40 % 3 == 2;  // (held off by the vehicle's corner: a while along it)
      s.word = round ? PushWord(ctx, base, z - oz, ox - x, false) : PushWord(ctx, base, ox - x, oz - z, false);
    } else if (beat < 12) {
      s.word = PushWord(ctx, base, ox - x, oz - z, false) | (beat >= 8 ? kButtonX : 0);
    }
    return;
  }
  if (!s.on) {
    s.apart = d > kFar || !level ? s.apart + 1 : 0;
    if (s.apart < (level ? kWaitFar : kWaitLevel)) return;
    s.on = true, s.plan_in = 0, s.plan.clear(), s.apart = 0, s.gain_t = 0, s.hx = x, s.hz = z;
  } else if (d < kNear && level && !s.special) {
    return Off(s, i, "at his opponent - his AI's own");
  }
  if (s.face_on && (s.up || same::hypot(s.face.x - x, s.face.z - z) < 7.0f)) {  // (at the wall: a run at it until he climbs)
    if (++s.face_t > kFaceMax) {
      Note(fmt::format("follow: fighter {}: the wall at ({:.0f} {:.0f}) can't be climbed - another", i, s.face.x, s.face.z));
      s.tried.push_back({s.face, g_now + kBadFor});
      s.face_on = false, s.up = 0, s.plan_in = 0, s.no_map = g_now + kNoMap;
      return;
    }
    return RunUp(ctx, base, s, i, x, y, z, s.face.x, s.face.z, s.face.dx, s.face.dz);
  }
  // (down to him: the ladder, or the edge he stands at)
  if (oy > y + 8.0f && CanInteract(st, nullptr)) {
    if (float tx = 0, tz = 0; LadderTop(x, y, z, &tx, &tz) && same::hypot(tx - x, tz - z) < 9.0f && LadderDown(ctx, base, f, x, z)) return;
    if (HctpRoom() == 30 && EdgeJump(ctx, base, f, i, x, y, z, true) && EdgeJump(ctx, base, f, i, x, y, z)) return;
  }
  if (++s.gain_t >= kNoGain) {
    if (same::hypot(x - s.hx, z - s.hz) < 25.0f) {
      s.rest = kGiveBack, s.blind_until = g_now + 120, s.no_map = g_now + kNoMap;
      return Off(s, i, "getting nowhere - his AI's own for a while");
    }
    s.gain_t = 0, s.hx = x, s.hz = z;
  }
  bool run = d > kRunFrom;
  if (!s.special && --s.plan_in <= 0) {
    s.plan_in = kReplan;
    const float was_x = s.gx, was_z = s.gz;
    const bool goes = std::exchange(s.known, false) && same::hypot(was_x - x, was_z - z) >= 3.0f;  // (still on his way to the last one)
    s.ahead.clear();
    s.gx = ox, s.gz = oz, s.face_on = false;
    const SlowNote slow{"a plan", t.pts.size()};
    const bool clear = level && d < kSightMax && s.blind_until <= g_now && ClearWalk(ctx, base, x, y, z, ox, oy, oz);
    if (clear) {
      Plan(s, i, fmt::format("straight to fighter {}", oi));
    } else if (area_way(to)) {
      s.gx = to.x, s.gz = to.z;
      if (s.face_on) s.face_t = 0, s.up = 0, s.gx = s.face.x, s.gz = s.face.z;
      Plan(s, i, fmt::format("by the room's map to fighter {}: {}({:.0f} {:.0f})", oi, to.climb ? "up at " : "", to.x, to.z));
    } else if (game_way(false, to)) {
      s.gx = to.x, s.gz = to.z;
      if (same::hypot(to.x - x, to.z - z) < 25.0f) run = false;
      Plan(s, i, fmt::format("the room's own way to fighter {}: {}({:.0f} {:.0f})", oi, to.climb ? "up at " : "", to.x, to.z));
      if (float best = 25.0f; to.climb)
        for (const ClimbFace& c : ClimbFaces(base, x, y, z))
          if (const float e = same::hypot(c.x - to.x, c.z - to.z); e < best) best = e, s.face = c, s.face_on = true;
      if (s.face_on) s.face_t = 0, s.up = 0, s.gx = s.face.x, s.gz = s.face.z;
    } else {
      const auto way = FindWay(t, g_trail[i].last, g_trail[oi].last);
      const int in = way.empty() ? WayIn(ctx, base, t, x, y, z, g_trail[oi].last) : -1;
      if (in >= 0) {
        const Point& p = t.pts[size_t(in)];
        s.gx = p.x, s.gz = p.z;
        Plan(s, i, fmt::format("to the known way to fighter {}, at ({:.0f} {:.0f} {:.0f})", oi, p.x, p.y, p.z));
      } else if (way.empty() && oy < y - 6.0f && FindFace(base, s, x, y, z, ox, oy, oz)) {
        s.face_on = true, s.face_t = 0, s.up = 0, s.gx = s.face.x, s.gz = s.face.z;
        Plan(s, i, fmt::format("no way known up to fighter {}: climbs the wall at ({:.0f} {:.0f})", oi, s.face.x, s.face.z));
      } else if (float tx = 0, tz = 0; way.empty() && oy > y + 8.0f && LadderTop(x, y, z, &tx, &tz)) {
        s.gx = tx, s.gz = tz;
        Plan(s, i, fmt::format("down to fighter {}: the ladder at ({:.0f} {:.0f})", oi, tx, tz));
      } else if (way.empty()) {
        Plan(s, i, fmt::format("no way known to fighter {} at ({:.0f} {:.0f} {:.0f}) - toward him", oi, ox, oy, oz));
      } else {
        size_t k = 0;
        while (k < way.size() && t.pts[size_t(way[k].first)].links[size_t(way[k].second)].way == Way::Walk) ++k;
        const Link* next = k < way.size() ? &t.pts[size_t(way[k].first)].links[size_t(way[k].second)] : nullptr;
        Plan(s, i, next ? fmt::format("the known way to fighter {}: a {} at ({:.0f} {:.0f} {:.0f})", oi, WayName(next->way),
                                      next->x, next->y, next->z)
                        : fmt::format("the known way to fighter {}", oi));
        if (next && same::hypot(next->x - x, next->z - z) < 5.0f && std::fabs(next->y - y) < 5.0f) {
          s.special = true, s.special_t = 0, s.up = 0, s.from = way[k].first, s.link = way[k].second;
        } else {
          // (the furthest point of the walk he can go straight to; at least the next one)
          const auto point = [&](size_t j) { return &t.pts[size_t(t.pts[size_t(way[j].first)].links[size_t(way[j].second)].to)]; };
          if (next && k == 0) s.gx = next->x, s.gz = next->z;
          else s.gx = point(0)->x, s.gz = point(0)->z;
          for (size_t j = std::min<size_t>(k, 12); j-- > 1;) {
            const Point* p = point(j);
            const bool last = next && j + 1 == k;
            s.ahead.push_back({p->x, p->y, p->z, last ? next->x : p->x, last ? next->z : p->z});
          }
          s.known = !s.ahead.empty();
          if (goes && s.known) s.ahead.push_back({s.gx, NAN, s.gz, s.gx, s.gz}), s.gx = was_x, s.gz = was_z;  // (none of them: the next point, untried)
          if (next && same::hypot(next->x - x, next->z - z) < 25.0f) run = false;
        }
      }
    }
  }
  if (s.special || s.face_on) s.ahead.clear();
  if (!s.ahead.empty()) {
    const Steer::Ahead a = s.ahead.front();
    s.ahead.erase(s.ahead.begin());
    if (std::isnan(a.y) || ClearWalk(ctx, base, x, y, z, a.x, a.y, a.z)) s.gx = a.gx, s.gz = a.gz, s.ahead.clear();
  }
  if (s.special) {
    if (s.from >= int(t.pts.size()) || s.link >= int(t.pts[size_t(s.from)].links.size())) return Off(s, i, "lost his way");
    Link& l = t.pts[size_t(s.from)].links[size_t(s.link)];
    const bool done = std::fabs(y - l.y) > 5.0f;
    if (done || ++s.special_t > (l.way == Way::Climb ? kFaceMax : 210)) {
      if (!done) {
        l.bad_until = g_now + kLinkBadFor;
        Note(fmt::format("follow: fighter {}: the {} at ({:.0f} {:.0f} {:.0f}) didn't come off - not again for {} updates", i,
                         WayName(l.way), l.x, l.y, l.z, kLinkBadFor));
      }
      s.special = false, s.plan_in = 0;
      return;
    }
    float dx = l.dx, dz = l.dz;
    if (l.way == Way::Climb) return RunUp(ctx, base, s, i, x, y, z, l.x, l.z, dx, dz);
    s.word = PushWord(ctx, base, dx, dz, l.run);
    if (s.special_t > 10 && l.way == Way::Edge && CanInteract(st, nullptr)) EdgeJump(ctx, base, f, i, x, y, z);
    if (s.special_t > 10 && l.way == Way::Ladder && CanInteract(st, nullptr)) LadderDown(ctx, base, f, x, z);
    return;
  }
  // (no headway: a step to the side, then the other; three times and the AI has him back for a while)
  if (++s.stuck_t >= kStuck) {
    if (same::hypot(x - s.mx, z - s.mz) < 5.0f && s.side_t <= 0) {
      s.side = -s.side, s.side_t = kSidestep, s.blind_until = g_now + 120, ++s.stuck_n;
      if (s.stuck_n > 3) {
        s.rest = kGiveBack, s.no_map = g_now + kNoMap;
        return Off(s, i, "stuck - his AI's own for a while");
      }
    } else if (s.side_t <= 0) {
      s.stuck_n = 0;
    }
    s.stuck_t = 0, s.mx = x, s.mz = z;
  }
  float dx = s.gx - x, dz = s.gz - z;
  if (s.side_t > 0) {
    --s.side_t;
    const float a = dx;
    dx = float(s.side) * -dz, dz = float(s.side) * a, run = false;
  } else if (same::hypot(dx, dz) < 3.0f) {
    if (s.ahead.empty()) s.plan_in = 0;  // (there: the next point at the next update)
    if (same::hypot(dx, dz) < 0.5f) return;
  }
  s.word = PushWord(ctx, base, dx, dz, run);
}

// A computer man with a loose weapon near his way, a line an update in the update log (SVR2011_TEST_HCTP_LOG) and 60 updates on (sym-code, for
// the halts beside a weapon in SYM's Station: is it his AI, or us?). Only reads. The two words are the last his controller was handed: it may
// be the update before.
void SteerLog(uint8_t* base, int i, uint32_t f) {
  struct Seen {
    uint32_t f = 0, until = 0;
    float x = 0, z = 0;
  };
  static Seen seen[8];
  Seen& n = seen[i];
  const Steer& s = g_steer[i];
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const float speed = n.f == f ? same::hypot(x - n.x, z - n.z) : 0.0f;
  if (n.f != f || n.until > g_now + 60) n.until = 0;
  n.f = f, n.x = x, n.z = z;
  const uint32_t o = Opponent(base, f);
  float gx = x, gz = z;
  if (s.on && !s.special) gx = s.gx, gz = s.gz;
  else if (o) gx = RdF(base + o + 288), gz = RdF(base + o + 296);
  const float dx = gx - x, dz = gz - z, len2 = dx * dx + dz * dz;
  int slot = -1;
  float off = 0, from = 0;
  for (int k = 0; k < 72; ++k) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
    if (!w || Rd32(base + w + 96) || std::fabs(RdF(base + w + 292) - y) > 15.0f) continue;
    const float wx = RdF(base + w + 288) - x, wz = RdF(base + w + 296) - z;
    const float t = len2 > 0.0f ? std::clamp((wx * dx + wz * dz) / len2, 0.0f, 1.0f) : 0.0f;
    if (const float d = same::hypot(wx - t * dx, wz - t * dz); slot < 0 || d < off) slot = k, off = d, from = same::hypot(wx, wz);
  }
  if (slot >= 0 && off <= g_steer_log) n.until = g_now + 60;
  if (n.until < g_now || !n.until) return;
  const char* by = g_stopped[i] ? "door scene" : g_waits[i].still ? "waits" : s.ride ? "ride" : s.mute ? "chosen" : s.rest > 0 ? "rest: his AI"
                   : !s.word ? "his AI" : s.special ? "special" : s.face_on ? "climb" : s.side_t > 0 ? "side step" : "follow";
  std::string weapon = "no weapon";
  if (slot >= 0) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * slot);
    weapon = fmt::format("weapon slot {} model {} act {} at ({:.1f} {:.1f}), {:.1f} from him, {:.1f} off his way", slot, Rd32(base + w + 80), Rd32(base + w + 212) & 0x7FFF,
                         RdF(base + w + 288), RdF(base + w + 296), from, off);
  }
  UpdateLogNote(fmt::format("steer: fighter {} at ({:.1f} {:.1f}) yaw {:.2f} speed {:.2f} act {} | goal ({:.1f} {:.1f}) plan \"{}\" | by {} | word {:08X} got {:08X} his AI's {:08X} | {}", i,
                            x, z, RdF(base + f + 276), speed, Rd32(base + f + 212) & 0x7FFF, gx, gz, s.plan, by, s.word, g_got_word[i].load(), g_ai_word[i].load(), weapon));
}

// The computer's special referee, come along from a ring match. 2011's own AI has him; it is made for a ring, so should it leave him far from the nearest of the men for a
// second and a half, he is walked after them from then on, as long as they are in this room: up to them, there he stands, a step back from who comes too near, after them
// again when they go. He climbs, rides and jumps nothing; with the men on another level he comes as near as he can walk. While the judge counts his AI has him: his
// slaps are its own.
constexpr float kRefFar = 60.0f, kRefStand = 30.0f, kRefAgain = 45.0f, kRefBack = 14.0f;  // [ours]
constexpr int kRefWait = 90;
void RefereeFollows(PPCContext& ctx, uint8_t* base, Trails& t, int i, uint32_t f) {
  Steer& s = g_steer[i];
  if (s.f != f) s = {f};
  g_pushed = &s;
  s.word = 0, s.mute = s.no_whip = false;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  int oi = -1;
  float d = 1e9f;
  for (int k = 0; k < 8; ++k)
    if (const uint32_t o = RoomChar(base, uint32_t(k)); o && o != f && !SpecialReferee(base, o) && Rd32(base + o + 304))
      if (const float e = same::hypot(RdF(base + o + 288) - x, RdF(base + o + 296) - z); e < d) d = e, oi = k;
  const uint32_t judge = Rd32(base + 0x82E3BC84);
  const FState& st = State(i);
  if (oi < 0 || (judge && Rd32(base + judge + 92)) || st.paired || !OnFeet(st.pose) || OurAct(base, f)) return;
  const uint32_t o = RoomChar(base, uint32_t(oi));
  const float ox = RdF(base + o + 288), oy = RdF(base + o + 292), oz = RdF(base + o + 296);
  if (!s.on) {
    s.apart = d > kRefFar ? s.apart + 1 : 0;
    if (s.apart < kRefWait) return;
    s.on = s.special = true, s.apart = 0, s.plan_in = 0;  // (special: he is on his way to them)
    Plan(s, i, "the referee: his AI leaves him behind, he is walked after the men");
  }
  s.mute = true;
  if (d < kRefStand) s.special = false;
  else if (d > kRefAgain) s.special = true;
  if (!s.special) {
    if (d < kRefBack && ClearWalk(ctx, base, x, y, z, x + (x - ox), y, z + (z - oz))) s.word = PushWord(ctx, base, x - ox, z - oz, false);
    return;
  }
  if (--s.plan_in <= 0) {
    s.plan_in = kReplan, s.gx = ox, s.gz = oz;
    if (!(std::fabs(oy - y) <= kLevel && d < kSightMax && ClearWalk(ctx, base, x, y, z, ox, oy, oz))) {
      WayTo to;
      const auto way = FindWay(t, g_trail[i].last, g_trail[oi].last);
      if (Cur().game && Cur().game->way && Cur().game->way(base, f, o, false, to) && !to.climb) {
        s.gx = to.x, s.gz = to.z;
      } else if (!way.empty()) {  // (their own way, to the furthest point he can walk straight to, and no further than its first climb or jump)
        size_t k = 0;
        while (k < way.size() && t.pts[size_t(way[k].first)].links[size_t(way[k].second)].way == Way::Walk) ++k;
        s.gx = x, s.gz = z;
        for (size_t j = std::min<size_t>(k, 12); j-- > 0;) {
          const Point& p = t.pts[size_t(t.pts[size_t(way[j].first)].links[size_t(way[j].second)].to)];
          if (j && !ClearWalk(ctx, base, x, y, z, p.x, p.y, p.z)) continue;
          s.gx = p.x, s.gz = p.z;
          break;
        }
      }
    }
  }
  const float dx = s.gx - x, dz = s.gz - z, left = same::hypot(dx, dz);
  const bool near_point = left < 3.0f;
  if (near_point) s.plan_in = 0;
  if (left >= 0.5f) s.word = PushWord(ctx, base, dx, dz, d > kRunFrom && !near_point);
}

}  // namespace

}  // namespace svr2011::hctp
bool svr2011::HctpComWaits(int person) { return hctp::HctpRoomActive() && person >= 0 && person < 8 && hctp::g_waits[person].on; }
namespace svr2011::hctp {

uint32_t ComPush(PPCContext& ctx, uint8_t* base, float dx, float dz, bool run) { return PushWord(ctx, base, dx, dz, run); }
bool ComClear(PPCContext& ctx, uint8_t* base, float ax, float ay, float az, float bx, float by, float bz) {
  return ClearWalk(ctx, base, ax, ay, az, bx, by, bz);
}

uint32_t OpponentOf(uint8_t* base, uint32_t f) { return Opponent(base, f); }

void Follow(PPCContext& ctx, uint8_t* base) {
  ++g_now;
  if (!kFollow || DoorSceneActive() || ArrivalActive()) {
    for (Waits& w : g_waits) w.on = w.still = false;
    for (Steer& s : g_steer) s.word = 0, s.mute = s.no_whip = false;
    for (Trail& r : g_trail) r = {};
    Publish();
    return;
  }
  if (g_room_was != int(g_cur)) {
    g_room_was = int(g_cur);
    for (Trail& r : g_trail) r = {};
    for (Steer& s : g_steer) s = {};
  }
  Trails& t = g_trails[int(g_cur)];
  // (SLOBBER KNOCKER: ANYWHERE: who is beaten, waits far off or runs in is left alone; the way he runs in by isn't one to learn from)
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, uint32_t(i)); f && !AnywhereHolds(base, f)) NoteTrail(ctx, base, t, i, f);
    else g_trail[i] = {}, g_steer[i] = {}, g_waits[i].on = g_waits[i].still = false;
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, uint32_t(i));
        f && !AnywhereHolds(base, f) && (svr2011::P2POnlineMode() ? ComputerMan(base, f) : Rd32(base + f + 1152) == kCpuPort) && !IdleMan(uint32_t(i))) {
      SpecialReferee(base, f) ? RefereeFollows(ctx, base, t, i, f) : SteerCpu(ctx, base, t, i, f);
      if (g_steer_log > 0.0f) SteerLog(base, i, f);
    }
  Publish();
}

bool Following(int i) { return i >= 0 && i < 8 && g_steer[i].on; }

void ForgetFollow() {
  g_trails.clear();
  for (Trail& r : g_trail) r = {};
  for (Steer& s : g_steer) s = {};
  g_room_was = -1, g_now = 0;
  Publish();
}

// (the word a CPU's controller is about to get, or what it is steered to instead)
static uint32_t WordFor(uint32_t f, uint32_t word) {
  // (a door scene, or the arrival until the fade in is over: nothing pressed - 0, the game's own word for it here. The
  // clearing before the frame doesn't reach a CPU: his AI writes his word in the update [C build 30 dw u 6938-6969, he
  // walked under the fade])
  if (DoorPadsStopped() || PadHeld(f)) return 0;
  for (size_t i = 0; i < 8; ++i)
    if (f && g_word_of[i] == f) {
      if (g_waits[i].still) return g_word[i];
      if (const uint32_t w = g_word[i]; w || g_mute[i]) return w;
      if (g_no_whip[i]) return word & ~uint32_t(kButtonB);
    }
  return word;
}
uint32_t FollowWord(uint32_t f, uint32_t word) {
  const uint32_t got = WordFor(f, word);
  if (g_steer_log > 0.0f)
    for (size_t i = 0; i < 8; ++i)
      if (f && g_word_of[i] == f) g_ai_word[i] = word, g_got_word[i] = got, g_stopped[i] = DoorPadsStopped() || PadHeld(f);
  return got;
}

}  // namespace svr2011::hctp

using svr2011::hctp::Rd32;

// The CPU's virtual pad handed to his controller: sub_8221D480(controller - +108 the character -, the word). Only in
// an HCTP room, and only for a CPU being steered or while a door has the pads stopped; else exactly the game's.
// (The hook itself is in weapons_page.cpp, with main's button log.)
namespace svr2011 {
uint32_t HctpPadWord(uint8_t* base, uint32_t controller, uint32_t word) {
  return controller && hctp::HctpRoomActive() ? hctp::FollowWord(Rd32(base + controller + 108), word) : word;
}
}  // namespace svr2011
