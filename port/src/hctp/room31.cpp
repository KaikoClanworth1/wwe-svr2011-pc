// HCTP room 31, the Parking Lot: cars, the equipment box, the generator, the trailer, the background cars and
// the forklift.
#include "hctp/hctp.h"

namespace svr2011::hctp {

// CGmBrokenCar (310 / 318): models body whole, body dented, tyres, door, bonnet, windows (params 1-6),
// collision 7, door zone 8, bonnet zone 9, acts 10 bonnet hit / 11 door hit / 12 crush / 13 bump.
// Driven into the door zone: the door flies off; into the bonnet zone: the bonnet flies off, the body
// shows dented; then a wrestler going down on its roof crushes it (windows shatter, tyres fly).
void CarHit(PPCContext& ctx, uint8_t* base, Prop& c, uint32_t f, int i, float x, float y, float z, bool reacts,
            int force) {
  if (c.models.size() < 6 || c.cooldown > 0) return;
  const int body0 = c.models[0], body1 = c.models[1], tyres = c.models[2], door = c.models[3],
            bonnet = c.models[4], windows = c.models[5];
  // (force: the test switch - 1 the door zone, 2 the bonnet zone)
  const bool in_door = force ? force == 1 : InShape(c, int(Param(c, 8)), x, y, z, 4.0f);
  const bool in_bonnet = force ? force == 2 : InShape(c, int(Param(c, 9)), x, y, z, 4.0f);
  if (c.bits & 4) {  // crushed: it rocks
    PlayModel(ctx, base, c, body1, ObjAct() + uint32_t(Param(c, 13)));
    PlaySe(base, 33, 5, x, y, z, false);  // (a car hit, where it's hit: hctp-audio)
    if (reacts) HitReaction(ctx, base, f, true);
    c.cooldown = kHitCooldown;
    return;
  }
  if (in_door && !(c.bits & 1)) {
    const uint32_t k = ObjAct() + uint32_t(Param(c, 11));
    PlayModel(ctx, base, c, c.body ? body1 : body0, k);
    PlayModel(ctx, base, c, windows, ObjAct() + 39);
    PlayModel(ctx, base, c, door, k, 1, 0);
    PlayModel(ctx, base, c, tyres, k);
    if (!(c.bits & 2)) PlayModel(ctx, base, c, bonnet, k);
    Later(c, 30, door, false);
    c.bits |= 1;
    FxRow(ctx, base, 58, c.x, c.z, nullptr, 300), FxRow(ctx, base, 59, c.x, c.z, nullptr, 300);  // (hit smoke, 300)
    REXLOG_INFO("hctp: fighter {} knocks {}'s door off", i, c.name);
  } else if (in_bonnet && !(c.bits & 2)) {
    const uint32_t k = ObjAct() + uint32_t(Param(c, 10));
    c.body = 1;
    ShowModel(ctx, base, c, body0, false);
    ShowModel(ctx, base, c, body1, true);
    PlayModel(ctx, base, c, body1, k);
    PlayModel(ctx, base, c, windows, ObjAct() + 38);
    PlayModel(ctx, base, c, bonnet, k, 1, 0);
    PlayModel(ctx, base, c, tyres, k);
    if (!(c.bits & 1)) PlayModel(ctx, base, c, door, k);
    Later(c, 30, bonnet, false);
    c.bits |= 2;
    FxRow(ctx, base, 58, c.x, c.z, nullptr, 300), FxRow(ctx, base, 59, c.x, c.z, nullptr, 300);
    REXLOG_INFO("hctp: fighter {} knocks {}'s bonnet off", i, c.name);
  } else {
    return;
  }
  // (only a hit that did something - one that changes nothing returns above, and came every update during a pair
  // move against the car: b24_fork, 33.5 twice an update for 0.87 s)
  PlaySe(base, 33, 5, x, y, z, false);  // (a car hit, where it's hit: hctp-audio)
  if (reacts) HitReaction(ctx, base, f, true);
  RumbleHit(ctx, base, f);  // (HCTP: each stage of its damage, to the man who did it, a striker too)
  c.cooldown = kHitCooldown;
}

void CarCrush(PPCContext& ctx, uint8_t* base, Prop& c, int i) {
  if (c.models.size() < 6 || (c.bits & 3) != 3 || (c.bits & 4)) return;
  PlaySe(base, 111, 0, c.x, c.y, c.z, false), PlaySe(base, 33, 5, c.x, c.y, c.z, false);  // (the crush: hctp-audio)
  const uint32_t k = ObjAct() + uint32_t(Param(c, 12));
  PlayModel(ctx, base, c, c.models[1], k);
  PlayModel(ctx, base, c, c.models[2], k, 1, 0);
  Later(c, 30, c.models[2], false);
  Later(c, 30, c.models[5], false);  // (the glass shatters)
  c.bits |= 4;
  c.cooldown = kHitCooldown;
  // (HCTP 0x2ec068: from now on its crushed shape is solid, 2098 / 2102, not 2090 / 2099: 13.4 high, not 17.4. The converter's
  // record for it: off until now, the car's own id and place. A set without one keeps the whole car's shape)
  for (Prop& s : Cur().props)
    if (s.off && s.state == 0 && s.hid == c.hid && s.kind == "collision" && std::fabs(s.x - c.x) + std::fabs(s.z - c.z) < 1.0f && !s.tris.empty()) {
      DropCollision(base, c);
      s.state = 1, RestoreCollision(base, s);
      if (s.has_box) std::copy(std::begin(s.box), std::end(s.box), std::begin(c.box));  // (its top now, for OntoTop and HitsProp)
      UpdateLogNote(fmt::format("{}: its crushed shape is solid now, {} triangles for {}", c.name, s.tris.size(), c.tris.size()));
      break;
    }
  if (i >= 0 && i < 8) RumbleHit(ctx, base, RoomChar(base, uint32_t(i)));
  FxRow(ctx, base, 55, c.x, c.z, nullptr, 10), FxRow(ctx, base, 56, c.x, c.z, nullptr, 10);  // (crush smoke, 10)
  REXLOG_INFO("hctp: fighter {} crushes {}", i, c.name);
}

// CGmThrowObjectRepeat (341, the equipment box): driven into it, it jolts (param 3) and he reacts;
// again after its re-arm time (param 13) - its collision always stands.
void RepeatHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i) {
  if (p.cooldown > 0) return;
  PlayProp(ctx, base, p, ObjAct() + uint32_t(Param(p, 3)));
  HitReaction(ctx, base, f);
  p.cooldown = std::max(kHitCooldown, int(Param(p, 13, 60)));  // (HCTP p12: re-armed after 60)
  REXLOG_INFO("hctp: fighter {} is driven into {}", i, p.name);
}

// CGmPowerSupply (311, the generator - room geometry): driven into its hit plane (param 1) he is
// electrocuted (param 2, HCTP 12079); again after param 13 frames.
void PowerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i) {
  if (p.cooldown > 0) return;
  // (HCTP: mask 13 - a strike of his own, a whip, a running strike - and he faces it within 45 degrees; else nothing at
  // all [C re_play_rules.md 14.4]. It stands at the room's -z end)
  if (FacingZ(RdF(base + f + 276)) > -0.7071f) return;
  if (!HitReact(ctx, base, f, {.key = kRoomAct + uint32_t(Param(p, 2, 12079)) - 12000}, "electrocuted")) return;
  p.cooldown = int(Param(p, 13, 300));
  // (HCTP: sparks 48 at once for 40, 49 at 60 for 40, 50 at 100 for 40, smoke 45-47 with them; the room's lights
  // down to 0.15 for 160)
  FxRow(ctx, base, 48, p.x, p.z, nullptr, 40), FxRow(ctx, base, 45, p.x, p.z, nullptr, 40);
  FxRowLater(49, p.x, p.z, 60, 40), FxRowLater(46, p.x, p.z, 60, 40);
  FxRowLater(50, p.x, p.z, 100, 40), FxRowLater(47, p.x, p.z, 100, 40);
  if (!LightShow(311)) LightsOut(160, 0.15f);  // (no 'show' lines, a mod from before mods_b47: the overlay)
  REXLOG_INFO("hctp: fighter {} is electrocuted by {}", i, p.name);
}

// gmHammerThrowAtk (317): an Irish whip into its box (the trailer side) - attacker and victim play
// the sync act param 7 (HCTP 12078) together.
// (during the whip, by the thrower with his back to it - whip.cpp. HCTP puts both on
// one line at its x 84.02, just before the trailer's side, half a turn apart: the thrower's yaw 90, the other's 270)
bool HammerThrow(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t att, uint32_t victim, float z) {
  if (p.cooldown > 0) return false;
  const uint32_t k = kRoomAct + uint32_t(Param(p, 7, 12078)) - 12000;
  if (!StartPair(ctx, base, att, victim, {.key = k}, End::Feet, End::FloorUp, "thrown into the trailer")) return false;
  const float x = p.zone[1] + 1.0f;
  PlaceFighter(base, att, x, RdF(base + att + 292), z, -kHalfPi);
  PlaceFighter(base, victim, x, RdF(base + victim + 292), z, kHalfPi);
  p.cooldown = 120;
  REXLOG_INFO("hctp: fighter {} is thrown into the trailer ({})", Slot(base, victim), p.name);
  return true;
}

// CGmMoveCar (312): a background car driving the path 312 -> 313 -> 314 -> 315 (param 3-5 ids),
// the two car models (params 1, 2) taking turns, a wait of up to param 6 frames between runs.
void UpdateMoveCar(PPCContext& ctx, uint8_t* base) {
  for (Prop& c : Cur().props) {
    if (c.kind != "movecar" || c.models.size() < 2) continue;
    if (Cur().set_up_frames < 30) continue;  // (SetUp hides its models until then)
    std::vector<std::array<float, 3>> path{{c.x, c.y, c.z}};
    for (size_t k = 3; k < 6; ++k)
      for (const Prop& q : Cur().props)
        if (q.hid == int(Param(c, k))) path.push_back({q.x, q.y, q.z});
    if (path.size() < 2) continue;
    // count: frames into the run (negative: waiting); bits: which model drives
    if (c.count < 0) {
      ++c.count;
      continue;
    }
    const float speed = 1.6f;  // (2011 units a frame)
    float t = float(c.count) * speed;
    size_t seg = 0;
    for (; seg + 1 < path.size(); ++seg) {
      const float dx = path[seg + 1][0] - path[seg][0], dz = path[seg + 1][2] - path[seg][2];
      const float len = std::sqrt(dx * dx + dz * dz);
      if (t <= len) break;
      t -= len;
    }
    const int model = c.models[size_t(c.bits & 1)];
    const int shadow = c.models.size() > 2 ? c.models[2] : -1;  // (1333: under whichever car drives)
    if (seg + 1 >= path.size()) {  // arrived: hide it, wait, the other car next
      ShowModel(ctx, base, c, model, false);
      if (shadow >= 0) ShowModel(ctx, base, c, shadow, false);
      c.bits ^= 1;
      c.count = -(60 + RoomRand() % std::max(1, int(Param(c, 6, 200))));
      continue;
    }
    if (c.count == 0) ShowModel(ctx, base, c, model, true);
    if (c.count == 0 && shadow >= 0) ShowModel(ctx, base, c, shadow, true);
    const auto& a = path[seg];
    const auto& b = path[seg + 1];
    const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    const float len = std::max(0.01f, std::sqrt(dx * dx + dz * dz));
    const float u = t / len;
    // (its front is local -z, as the cars' - their tail is +z -, and at yaw a that points (-sin a, -cos a): objects turn
    // as fighters do, re_effects.md 7.4)
    for (int m : {model, shadow})
      if (m >= 0) MoveRec(ctx, base, RecOfModel(c, m), a[0] + dx * u, a[1] + dy * u, a[2] + dz * u, 0, same::atan2(-dx, -dz), 0);
    ++c.count;
  }
}

// Room 31's per-wrestler checks (from Fighters): st his state (state.cpp), touched the attribute of the
// collision he touches.
bool Room31Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z) {
  const bool whipped = Whipped(st.pose);
  const bool hits = (HitMask(st) & 13) != 0;  // (HCTP mask 13: strike, whipped, running strike)
  const bool down = KnockedDown(st);
  for (Prop& p : Cur().props) {
    if (p.kind == "car") {
      // driven into it (whipped, or striking / running against its body), or down on its roof
      if (hits && (whipped || HitsProp(base, st, p, touched))) CarHit(ctx, base, p, f, i, x, y, z, true);
      if (down && y < -3.9f && InShape(p, int(Param(p, 7)), x, y, z, 2.0f)) CarCrush(ctx, base, p, i);
    } else if (p.kind == "repeat") {
      if (hits && HitsProp(base, st, p, touched)) RepeatHit(ctx, base, p, f, i);
    } else if (p.kind == "power") {
      if (hits && InShape(p, int(Param(p, 1)), x, y, z, 6.0f)) PowerHit(ctx, base, p, f, i);
    }
  }
  return false;
}

// -- The forklift (room 31, CVehicleForkLift 320 + CForkliftBoxSupply 321) ------------------------
// Y next to either side gets on (12080 / 12081: interact.cpp), seated 12085. Held buttons: A accelerates, R1 brakes,
// X reverses (HCTP: the button Y is here, which gets off); the stick steers (12082 / 12083 while turning). B raises the forks; at the top the crate tips off them
// (86) onto whoever is in front (340). Driving into the reload zone (321) puts a new crate on (85).
// Y gets off (12084); knocked off: 12091. (input +48: buttons held, +52: pressed this frame; +56: the
// stick's 8-way direction, -1 none - logged by the test to check)

// heading h: the way it drives and its forks point, (-sin h, -cos h) - 0 toward -z, as the stick's directions. Its model
// and its driver both turn by h (HCTP: his rot = the lift's; both are modelled facing local -z). At rest h = -ry.
// [C build 26 d26_B, pictures and HCTP's collision: hctp.txt's ry draws the model half round - its crate stood west of the
// lift, HCTP's crate box 2097 is east of it - and the driver, placed right, sat backwards on the crate. The cars and
// room 30's crate have the same correction, mry. So the core places the lift itself: UpdateForklift]
// HCTP puts the driver at the lift's own place and turn (StandVehicle); where he sits on it is his act's root.
// kForkSeatBack moves him toward the lift's back [G 0: his place in r3_fork looked a few units too far forward];
// test aid SVR2011_TEST_HCTP_FORKSEAT=<units> sets it.
const float kForkSeatBack = [] {
  const char* v = std::getenv("SVR2011_TEST_HCTP_FORKSEAT");
  return v ? float(std::atof(v)) : 0.0f;
}();
inline float ForkHeadingAtRest(const Prop& p) { return -p.ry; }

void ForkliftPlace(PPCContext& ctx, uint8_t* base, Prop& p);
// (its crate's keys are its own room's, wherever it has been driven to)
uint32_t ForkObjAct(const Prop& p) { return p.home_act ? p.home_act : ObjAct(); }
constexpr int kForkCrate = 1319, kForkCrateShadow = 1336, kForkForks = 91317;  // (its models: the crate; the forks, a part of 1317 the converter splits off)
constexpr float kForkUp = 18.0f;                       // (how far they go up [C])
constexpr float kForkFoot = 15.0f;                     // (their middle, before the lift's own place)
constexpr float kCrateAhead = 10.8f, kCrateUp = 2.0f;  // (the crate's place on the lift, its node bone01 [C re_play_rules.md 11.6])
constexpr int kNewCrateIn = 65;                           // (updates a new one takes to fade in [C])

// (a crate tipped off or gone isn't placed: MoveRec stops the motion it plays - it never tipped while he drove)
void ForkliftRecs(PPCContext& ctx, uint8_t* base, const Prop& p) {
  const int crate = RecOfModel(p, kForkCrate), forks = RecOfModel(p, kForkForks), shadow = RecOfModel(p, kForkCrateShadow);
  for (int rec : p.recs)
    if (rec == crate && g_fork.crate == 0)
      MoveRec(ctx, base, rec, g_fork.x - same::sin(g_fork.heading) * kCrateAhead, p.y - g_fork.lift - kCrateUp,
              g_fork.z - same::cos(g_fork.heading) * kCrateAhead, 0, g_fork.heading, 0);
    else if (rec == shadow && g_fork.crate == 0)  // (the crate's painted shadow: on the floor under it)
      MoveRec(ctx, base, rec, g_fork.x - same::sin(g_fork.heading) * kCrateAhead, p.y, g_fork.z - same::cos(g_fork.heading) * kCrateAhead, 0,
              g_fork.heading, 0);
    else if (rec != crate && rec != shadow)
      MoveRec(ctx, base, rec, g_fork.x, rec == forks ? p.y - g_fork.lift : p.y, g_fork.z, 0, g_fork.heading, 0);
  // (its model's own pose has the sides 5 out: act 85 on it all the time - re_effects.md 13)
  if (crate >= 0 && g_fork.crate == 0) PlayRec(ctx, base, crate, ForkObjAct(p) + uint32_t(Param(p, 4, 85)));
  // (placing a record draws it whole again: a new crate's fade after it)
  if (g_fork.crate == 0) {
    const float in = g_fork.crate_in > 0 ? 1.0f - float(g_fork.crate_in) / float(kNewCrateIn) : 1.0f;
    if (crate >= 0 && in < 1.0f) FadeRec(ctx, base, crate, in);
    // (its shadow is weaker the higher it hangs, half at the top [C re_effects.md 17])
    const float high = std::clamp((kForkUp - g_fork.lift - kCrateUp) / kForkUp, 0.0f, 1.0f);
    if (shadow >= 0) FadeRec(ctx, base, shadow, in * (0.5f + 0.5f * high));
  }
}

// Whoever stands within r of a place 'ahead' before the lift goes down (340), once: not a man lying or in it already.
void ForkliftHits(PPCContext& ctx, uint8_t* base, float ahead, float r, const char* why) {
  const float cx = g_fork.x - same::sin(g_fork.heading) * ahead, cz = g_fork.z - same::cos(g_fork.heading) * ahead;
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    if (!o || o == g_fork.rider || !OnFeet(State(i).pose) || RdF(base + o + 292) < -12.0f || OurAct(base, o)) continue;
    if (same::hypot(RdF(base + o + 288) - cx, RdF(base + o + 296) - cz) < r) StartAct(ctx, base, o, {.key = kHitByObject}, why);
  }
}

// The forks (re_play_rules.md 10.4): eased up 18 with the crate on them; at the top it tips off (86) and they come down
// by themselves. (step = what is left x 0.05 x s, s from 0 to 4 in 20 updates)
void ForkliftForks(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (g_fork.lift == g_fork.lift_to) return;
  g_fork.lift_s = std::min(4.0f, g_fork.lift_s + 0.2f);
  g_fork.lift += (g_fork.lift_to - g_fork.lift) * 0.05f * g_fork.lift_s;
  const bool there = std::fabs(g_fork.lift_to - g_fork.lift) < 0.2f;
  if (there) g_fork.lift = g_fork.lift_to;
  ForkliftPlace(ctx, base, p);
  if (g_fork.lift_to == 0.0f && g_fork.lift < 10.0f) ForkliftHits(ctx, base, kForkFoot, 12.0f, "under the forklift's forks");
  if (!there || g_fork.lift_to == 0.0f) return;
  if (g_fork.crate == 0) {
    g_fork.crate = 1, g_fork.crate_t = 0;
    g_fork.tip_x = g_fork.x, g_fork.tip_z = g_fork.z, g_fork.tip_h = g_fork.heading;
    if (const int rec = RecOfModel(p, kForkCrate); rec >= 0) PlayRec(ctx, base, rec, ForkObjAct(p) + uint32_t(Param(p, 5, 86)));
    UpdateLogNote(fmt::format("forklift: the crate tips off at ({:.1f}, {:.1f}), heading {:.2f}", g_fork.x, g_fork.z, g_fork.heading));
    REXLOG_INFO("hctp: the crate tips off {}", p.name);
  }
  g_fork.lift_to = 0.0f, g_fork.lift_s = 0.0f;
}

// A wall never refuses it a move: once it has moved and turned, its four balls are pushed out and its place goes with them. Speed and turn stay, so it slides
// along, and turns on the spot [C re_play_rules.md 17.34]. The loaded crate's ball isn't among them: the crate goes in by what it reaches past the third.
void ForkliftOffWalls(PPCContext& ctx, uint8_t* base, const Prop& p) {
  static bool was = false;
  static int notes = 0;
  static const AtMatchStart fresh([] { was = false, notes = 0; });
  const float s = same::sin(g_fork.heading), c = same::cos(g_fork.heading);
  const auto ball = [&](float up, float behind, float r) { return std::array<float, 4>{g_fork.x + s * behind, p.y - up, g_fork.z + c * behind, r}; };
  float dx, dz;
  const bool held = OutOfWallsBy(ctx, base, {ball(8, 12, 7), ball(9, -1, 8.5f), ball(8, -14, 7), ball(12, -1, 11.5f)}, &dx, &dz);
  g_fork.x += dx, g_fork.z += dz;
  if (held != was && notes < 200)
    ++notes, UpdateLogNote(fmt::format("forklift: {} a wall at ({:.1f}, {:.1f}), heading {:.2f}, speed {:.2f}, by ({:.2f}, {:.2f})", held ? "held off" : "free of",
                                       g_fork.x, g_fork.z, g_fork.heading, g_fork.speed, dx, dz));
  was = held;
}

void ForkliftPlace(PPCContext& ctx, uint8_t* base, Prop& p) {
  // (its static collision out once it moves: a solid box would stay at its old place)
  if (!g_fork.moved) DropCollision(base, p), g_fork.moved = true;
  ForkliftRecs(ctx, base, p);
}

bool ForkliftGetOn(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i, float x, float z) {
  if (g_fork.rider || g_fork.state) return false;
  if (g_fork.x == 0 && g_fork.z == 0) g_fork.x = p.x, g_fork.z = p.z, g_fork.heading = ForkHeadingAtRest(p);
  for (int side = 0; side < 2; ++side) {
    const float s = side ? -10.0f : 10.0f;
    const float sx = g_fork.x + s * same::cos(g_fork.heading), sz = g_fork.z - s * same::sin(g_fork.heading);
    if ((x - sx) * (x - sx) + (z - sz) * (z - sz) > kForkReach * kForkReach) continue;
    // (HCTP StandVehicle: his place and turn the lift's; 12080's root starts at local x +9.28, 12081's at -9.28
    // (hctp-act-roots.md), so the side is the one his local x lies on - local +x at yaw y taken as (cos y, -sin y) [G])
    const float yaw = g_fork.heading;
    const float lx = (x - g_fork.x) * same::cos(yaw) - (z - g_fork.z) * same::sin(yaw);
    if (!StartAct(ctx, base, f, {.key = RoomKey(lx >= 0.0f ? 12080 : 12081), .end = End::Hold, .coll = Coll::Pass},
                  "gets on the forklift"))
      return false;
    PlaceFighter(base, f, g_fork.x, p.y, g_fork.z, yaw);
    g_fork.rider = f, g_fork.state = 1, g_fork.t = 0;
    REXLOG_INFO("hctp: fighter {} gets on {}", i, p.name);
    return true;
  }
  return false;
}

// Hit on it he falls off: HCTP 12091 on his seat, then 683 (ours 12970) x 110 tipped over, 111 in the air - the code moves
// him, CarriedFall -, 112 landing and rolling onto his back, then lying (re_effects.md 13). Each phase is
// started here just before the act's own jump to it, so he is ours throughout. Without 12970 in the bank (mods before b34)
// he is left lying at 12091's end. The lift stays where it is (UpdateForklift lets him go).
constexpr uint32_t kOffFall = 12970;
struct OffFall {
  uint32_t f = 0;
  int step = 0, t = 0;
  float x = 0, y = 0, z = 0, yaw = 0, floor = 0;
  CarriedFall fall;
};
OffFall g_off_fall;

void UpdateOffFall(PPCContext& ctx, uint8_t* base) {
  OffFall& o = g_off_fall;
  if (!o.f) return;
  if (OurAct(base, o.f) != (o.step == 0 ? RoomKey(12091) : kOffFall)) {  // (something else took him)
    o = {};
    return;
  }
  ++o.t;
  if (float hips[3]; o.step < 2 && HipsOf(base, o.f, hips)) o.fall.See(hips);
  if (o.step == 0 && o.t >= 5) {
    if (!StartAct(ctx, base, o.f, {.key = kOffFall, .x = 110, .end = End::Hold, .coll = Coll::Pass, .limit = 120}, "tips off the forklift"))
      return void(o = {});
    o.step = 1, o.t = 0;
  } else if (o.step == 1 && o.t >= 11) {
    // (111's root is 0: from where 110 had him, (-7.6, 21.4 up, 4.4) from the lift)
    o.x += -7.6f * same::cos(o.yaw) + 4.4f * same::sin(o.yaw), o.z += 7.6f * same::sin(o.yaw) + 4.4f * same::cos(o.yaw);
    o.y = o.floor - 21.4f;
    if (!StartAct(ctx, base, o.f, {.key = kOffFall, .x = 111, .end = End::Hold, .coll = Coll::Pass, .limit = 120}, "falls off the forklift"))
      return void(o = {});
    o.step = 2, o.t = 0;
  } else if (o.step == 2) {
    float dx, dy, dz;
    o.fall.Step(&dx, &dy, &dz);
    float c[3] = {o.x + dx, std::min(o.y, o.floor - 6.0f), o.z + dz};
    StageSphere(ctx, base, c, 5.0f, 2);  // (not into a wall)
    o.x = c[0], o.y += dy, o.z = c[2];
    if (o.y >= o.floor - 5.8f) {  // (112 starts 5.8 up)
      o.y = o.floor;
      if (StartAct(ctx, base, o.f, {.key = kOffFall, .x = 112, .end = End::FloorUp}, "lands off the forklift"))
        PlaceFighter(base, o.f, o.x, o.y, o.z, o.yaw);
      return void(o = {});
    }
  }
  PlaceFighter(base, o.f, o.x, o.y, o.z, o.yaw);
}

bool KnockOffForklift(PPCContext& ctx, uint8_t* base, uint32_t f) {
  if (HasKey(ctx, base, kOffFall, 110, 0) && HasKey(ctx, base, kOffFall, 112, 0)) {
    if (!StartAct(ctx, base, f, {.key = RoomKey(12091), .end = End::Hold, .coll = Coll::Pass, .limit = 120}, "knocked off the forklift"))
      return false;
    const Prop* p = FindKind("forklift");
    g_off_fall = {f, 0, 0, g_fork.x, p ? p->y : 0.0f, g_fork.z, g_fork.heading, p ? p->y : 0.0f, {}};
    PlaceFighter(base, f, g_fork.x, g_off_fall.y, g_fork.z, g_fork.heading);
    return true;
  }
  return StartAct(ctx, base, f, {.key = RoomKey(12091), .end = End::FloorUp, .coll = Coll::Pass}, "knocked off the forklift");
}

// Thrown off the trailer's roof (HCTP's NageParking 0x398140 [C re_play_rules.md 10.5]): any grapple move started up there, the man
// it is done to nearer the west edge and the two face to face across it, becomes the pair act 12524 instead. He goes over the
// edge backwards: its phases 110 and 111, then more than 25 down 676, which hurts. The act has no damage of its own in HCTP's table.
// (HCTP's room is ours turned half round: x 140.1 - x.)
struct RoofThrow {
  uint32_t f = 0;
  int step = 0, t = 0;
  float x = 0, y = 0, z = 0, yaw = 0, from = 0;
  CarriedFall fall;
};
RoofThrow g_roof_throw;
const AtMatchStart g_fresh_throws([] { g_off_fall = {}, g_roof_throw = {}; });

bool OffTrailer(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st) {
  // (2011's holds: 220 the lock-up, 53 and 56, 234 from behind; its moves are 1000 on, less the strikes and the whip)
  const auto hold = [](uint32_t a) { return a == 220 || a == 53 || a == 56 || a == 234; };
  if (HctpRoom() != 31 || st.y != 0 || !st.paired || st.act == st.prev_act || !hold(st.prev_act)) return false;
  if (st.act < 1000 || st.act >= 12500 || st.act == 1700 || st.act == 8030 || (st.act >= 3000 && st.act <= 3999)) return false;
  const uint32_t v = st.partner;
  if (Slot(base, v) < 0 || g_roof_throw.f) return false;
  constexpr float kCos45 = 0.7071f, kEdgeX = 44.1f, kApart = 10.0f;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), vx = RdF(base + v + 288);
  if (y > -30.0f || x < 31.1f || vx < 41.1f || vx < x) return false;
  if (FacingX(RdF(base + f + 276)) < kCos45 || FacingX(RdF(base + v + 276)) > -kCos45) return false;
  if (!HasKey(ctx, base, HighKey(12524), 110, 1) || !HasKey(ctx, base, HighKey(12524), 111, 1)) return false;
  // (HCTP leaves the thrower where its hold has him, 10 off; 2011's holds leave the two 6 to 13 apart and up to 5 aside: put so)
  const float z = (RdF(base + f + 296) + RdF(base + v + 296)) / 2;
  const uint32_t move = st.act;
  if (!StartPair(ctx, base, f, v, {.key = HighKey(12524)}, End::Feet, End::Hold, "thrown off the trailer's roof")) return false;
  PlaceFighter(base, f, kEdgeX - kApart, y, z, -kHalfPi);
  PlaceFighter(base, v, kEdgeX, y, z, kHalfPi);
  g_roof_throw = {v, 0, 0, kEdgeX, y, z, kHalfPi, y, {}};
  UpdateLogNote(fmt::format("trailer: fighter {} throws fighter {} off its roof (in place of move {}), from ({:.1f} {:.1f}) and ({:.1f})", Slot(base, f),
                            Slot(base, v), move, x, y, vx));
  return true;
}

void UpdateRoofThrow(PPCContext& ctx, uint8_t* base) {
  RoofThrow& o = g_roof_throw;
  if (!o.f) return;
  if (Slot(base, o.f) < 0 || !Playing(base, o.f, HighKey(12524))) return void(o = {});  // (something else took him)
  o.t = std::max(o.t + 1, o.step < 2 ? int(RdF(base + o.f + 24)) : 0);
  if (float hips[3]; o.step < 2 && HipsOf(base, o.f, hips)) o.fall.See(hips);
  const auto next = [&](uint32_t phase, const char* why) {
    ++o.step, o.t = 0;
    return StartAct(ctx, base, o.f, {.key = HighKey(12524), .x = phase, .y = 1, .end = End::Hold, .coll = Coll::Pass, .limit = 200}, why);
  };
  // (each phase just before the act's own jump to it, as the forklift's fall)
  if (o.step == 0) {
    if (o.t < Ticks(73) - 3) return;
    const uint32_t by = Rd32(base + o.f + 96);
    if (!next(110, "goes over the trailer's edge")) return void(o = {});
    if (by && Slot(base, by) >= 0 && Rd32(base + by + 96) == o.f) Wr32(base + by + 96, 0);
    Wr32(base + o.f + 96, 0);
  } else if (o.step == 1 && o.t >= Ticks(5) - 3) {
    // (his place goes to his hips: 14.8 behind it, over the edge)
    constexpr float kHips[3] = {0.55f, 0.32f, 14.86f};
    if (!next(111, "falls off the trailer")) return void(o = {});
    o.x += kHips[0] * same::cos(o.yaw) + kHips[2] * same::sin(o.yaw), o.z += -kHips[0] * same::sin(o.yaw) + kHips[2] * same::cos(o.yaw);
    o.y += kHips[1];
  } else if (o.step == 2) {
    constexpr float kFeet = 5.9f;  // (his place is at his hips in 111)
    float dx, dy, dz, floor = NAN;
    o.fall.Step(&dx, &dy, &dz);
    o.x += dx, o.z += dz;
    for (float left = dy; left > 0.0f && std::isnan(floor); left -= 1.0f) {
      o.y += std::min(left, 1.0f);
      floor = o.y + kFeet >= 0.0f ? 0.0f : FloorUnder(ctx, base, o.x, o.y + kFeet, o.z);
    }
    if (!std::isnan(floor)) {
      const RoofThrow at = o;
      o = {};
      if (floor - at.from > 25.0f) {
        PlaceFighter(base, at.f, at.x, floor - kFeet, at.z, at.yaw);
        if (LandHard(ctx, base, at.f, floor - at.from, "thrown off the trailer")) return;
      }
      if (StartAct(ctx, base, at.f, {.key = HighKey(12524), .x = 112, .y = 1, .end = End::FloorDown}, "lands off the trailer"))
        PlaceFighter(base, at.f, at.x, floor, at.z, at.yaw);
      return;
    }
  }
  PlaceFighter(base, o.f, o.x, o.y, o.z, o.yaw);
}

void UpdateForklift(PPCContext& ctx, uint8_t* base) {
  UpdateOffFall(ctx, base);
  UpdateRoofThrow(ctx, base);
  Prop* p = FindKind("forklift");
  if (!p) return;
  if (g_fork.x == 0 && g_fork.z == 0) g_fork.x = p->x, g_fork.z = p->z, g_fork.heading = ForkHeadingAtRest(*p);
  // (its models at its own place and turn, every update as long as nobody has driven it: placed over the room's first 30 only, its crate stood
  // 10.8 too far back, in the mast, until somebody got on - pictures of build 37 and exe_m1; what puts it back there isn't known, so
  // the log says where it was. Driven, it is placed every update too and right)
  if (!g_fork.moved && !g_fork.rider) {
    if (static int said = 0, was = 0; Cur().set_up_frames >= 30) {
      const int rec = RecOfModel(*p, kForkCrate);
      const uint32_t e = rec >= 0 ? Element(ctx, base, rec) : 0, obj = e ? Rd32(base + e + 100) : 0;
      if (++was % 300 == 1 && obj && said++ < 6)
        UpdateLogNote(fmt::format("forklift: at rest ({:.1f}, {:.1f}), its crate's record at ({:.1f}, {:.1f}), its object at ({:.1f}, {:.1f})", g_fork.x, g_fork.z,
                                  RdF(base + e + 32), RdF(base + e + 40), RdF(base + obj + 288), RdF(base + obj + 296)));
    }
    ForkliftRecs(ctx, base, *p);
  }
  // the crate
  if (g_fork.crate == 1) {
    const int t = ++g_fork.crate_t;
    // (its shadow goes with it and fades over 30..70 [C re_play_rules.md 10.4, 11.6]; then under the floor)
    if (const int rec = RecOfModel(*p, kForkCrateShadow); rec >= 0 && t <= 70) {
      const float out = kCrateAhead + 18.0f * std::min(1.0f, float(t) / 38.0f);
      MoveRec(ctx, base, rec, g_fork.tip_x - same::sin(g_fork.tip_h) * out, t < 70 ? p->y : 1000.0f, g_fork.tip_z - same::cos(g_fork.tip_h) * out, 0,
              g_fork.tip_h, 0);
      if (t > 30) FadeRec(ctx, base, rec, float(70 - t) / 40.0f);
    }
    // (on the floor 38 updates on, 18 further out; it fades over 60..140 and hits until it is almost gone)
    if (const int rec = RecOfModel(*p, kForkCrate); rec >= 0 && t > 60) FadeRec(ctx, base, rec, std::max(0.0f, float(140 - t) / 80.0f));
    if (t >= 20 && t <= 130) ForkliftHits(ctx, base, kCrateAhead + 18.0f * std::min(1.0f, float(t) / 38.0f), 14.0f, "the forklift's crate falls on him");
    if (t == 29)
      FxRow(ctx, base, 57, g_fork.x - same::sin(g_fork.heading) * (kCrateAhead + 18.0f),
            g_fork.z - same::cos(g_fork.heading) * (kCrateAhead + 18.0f), nullptr, 10);
    if (t >= 140) {
      if (const int rec = RecOfModel(*p, kForkCrate); rec >= 0) ShowRec(ctx, base, rec, false);
      g_fork.crate = 2;
    }
  } else if (g_fork.crate == 0 && g_fork.crate_in > 0) {
    --g_fork.crate_in;
    ForkliftRecs(ctx, base, *p);
  }
  // (a new one: driven, the forks down again, their crate node over the zone [C re_play_rules.md 11.6] - the old one's
  // fade isn't waited for)
  if (g_fork.rider && g_fork.crate != 0 && g_fork.lift == 0.0f && g_fork.lift_to == 0.0f) {
    const float ax = g_fork.x - same::sin(g_fork.heading) * kCrateAhead, az = g_fork.z - same::cos(g_fork.heading) * kCrateAhead;
    for (const Prop& q : Cur().props)
      if (q.kind == "boxsupply" && InShape(q, int(Param(q, 1)), ax, 0.0f, az, 2.0f)) {
        g_fork.crate = 0, g_fork.crate_in = kNewCrateIn;
        if (const int rec = RecOfModel(*p, kForkCrate); rec >= 0) ShowRec(ctx, base, rec, true);
        ForkliftPlace(ctx, base, *p);
        UpdateLogNote(fmt::format("forklift: a new crate on it at ({:.1f}, {:.1f})", g_fork.x, g_fork.z));
        REXLOG_INFO("hctp: a new crate on {}", p->name);
      }
  }
  ForkliftForks(ctx, base, *p);
  if (g_fork.smoke && (!g_fork.rider || g_fork.state != 2)) g_fork.smoke = false, FxRowStop(ctx, base, 57, g_fork.x, g_fork.z);
  const uint32_t f = g_fork.rider;
  if (!f) return;
  const uint32_t m = Rd32(base + f + 212);
  g_fork.t += Cur().steps;
  const uint32_t input = svr2011::FighterInput(f);
  const uint32_t held = input ? Rd32(base + input + 48) : 0, pressed = Pressed(base, f);
  const int stick = WorldStick(base, f);
  if (g_log && g_fork.t % 60 == 0) REXLOG_INFO("hctp: forklift input held {:08X} pressed {:08X} stick {}", held, pressed, stick);
  const bool riding_act = m == RoomKey(12080) || m == RoomKey(12081) || m == RoomKey(12082) || m == RoomKey(12083) ||
                          m == RoomKey(12085) || m == RoomKey(12084);
  if (!riding_act || !OurAct(base, f)) {  // off: got off (12084 over), or knocked off - his new act is left alone
    REXLOG_INFO("hctp: fighter {:08X} is off {} (motion {})", f, p->name, m);
    StopSe(g_fork.se);  // (its engine stops with him off it)
    // (a hit of the game's own while he drove: HCTP puts 12091 in its place, whatever the blow. Not a pair move)
    const int slot = Slot(base, f);
    // (nor when a door's scene stood him up at the press: HCTP parks it at once then, no act for getting off [C 0x2fb198]. He
    // still has the pose of the update's start here, and was knocked off it by that. g_going is the match's own, updated by
    // its updates on every PC alike)
    if (!g_going.door && g_fork.state == 2 && slot >= 0 && !OurAct(base, f) && !State(slot).paired && !OnFeet(State(slot).pose))
      KnockOffForklift(ctx, base, f);
    g_fork.rider = 0, g_fork.state = 0, g_fork.t = 0, g_fork.speed = 0, g_fork.se = -1;
    return;
  }
  if (g_fork.state == 1) {
    if (g_fork.t >= Ticks(27))
      g_fork.state = 2, StartAct(ctx, base, f, {.key = RoomKey(12085), .end = End::Hold, .coll = Coll::Pass}, "drives the forklift");
    return;
  }
  if (g_fork.state == 3) {
    if (g_fork.t >= Ticks(36)) g_fork.rider = 0, g_fork.state = 0;
    return;
  }
  // driving (its engine a loop where it is - HCTP's 150 is class code: hctp-audio)
  if (g_fork.se < 0) g_fork.se = PlaySe(base, 150, 0, g_fork.x, p->y, g_fork.z, true);
  else SeMove(base, g_fork.se, g_fork.x, p->y, g_fork.z);
  // (out through an open way: rideway.cpp. No wall holds it, the pads are stopped)
  if (float yaw = 0; RideRolls(f, g_fork.x, g_fork.z, &yaw)) {
    g_fork.speed = std::min(1.0f, std::max(0.0f, g_fork.speed) + 0.03f);
    const float step = 0.0245f * std::max(0.4f, g_fork.speed);
    g_fork.heading += std::clamp(std::remainder(yaw - g_fork.heading, 6.2831853f), -step, step);
    g_fork.x -= same::sin(g_fork.heading) * 0.375f * g_fork.speed, g_fork.z -= same::cos(g_fork.heading) * 0.375f * g_fork.speed;
    ForkliftPlace(ctx, base, *p);
    PlaceFighter(base, f, g_fork.x + same::sin(g_fork.heading) * kForkSeatBack, p->y, g_fork.z + same::cos(g_fork.heading) * kForkSeatBack,
                 g_fork.heading);
    if (RdF(base + f + 24) >= LastTick(Frames(m, 24)))
      StartAct(ctx, base, f, {.key = m, .end = End::Hold, .coll = Coll::Pass}, "drives the forklift");
    return;
  }
  if ((pressed & kButtonY) && g_fork.t > 10 && !RideWay(base, f)) {
    StartAct(ctx, base, f, {.key = RoomKey(12084), .coll = Coll::Pass}, "gets off the forklift");
    StopSe(g_fork.se), g_fork.se = -1;
    g_fork.state = 3, g_fork.t = 0, g_fork.speed = 0;
    REXLOG_INFO("hctp: he gets off {}", p->name);
    return;
  }
  if ((pressed & kButtonB) && g_fork.crate != 1 && g_fork.lift == 0.0f && g_fork.lift_to == 0.0f) {
    g_fork.lift_to = kForkUp, g_fork.lift_s = 0.0f;
    REXLOG_INFO("hctp: he raises the forks of {}{}", p->name, g_fork.crate ? " (empty)" : "");
  }
  float& v = g_fork.speed;
  if (held & 0x40) v = std::min(1.0f, v + 0.015f);
  else if (held & kButtonR1) v = std::fabs(v) < 0.1f ? 0.0f : v - std::copysign(0.05f, v);
  else if (held & kButtonX) v = std::max(-1.2f, v - 0.03f);
  else v = v > 0 ? std::max(0.0f, v - 0.0125f) : std::min(0.0f, v + 0.0075f);
  // steering: the stick's way (8 directions, 45 degrees apart: 4 up the screen = -z, 6 right = -x,
  // 0 down) as a world heading (0 = toward -z), turned toward
  bool turning = false;
  if (stick >= 0 && stick < 8 && std::fabs(v) > 0.01f) {
    float want = float(stick) * 0.785398f;
    if (v < 0) want += 3.14159265f;
    float d = std::remainder(want - g_fork.heading, 6.2831853f);
    const float step = 0.0245f * std::fabs(v);
    turning = std::fabs(d) > step;
    g_fork.heading += std::clamp(d, -step, step);
  }
  // (60 Hz: HCTP's per-frame move halved)
  g_fork.x -= same::sin(g_fork.heading) * 0.375f * v, g_fork.z -= same::cos(g_fork.heading) * 0.375f * v;
  if (!g_fork.moved) DropCollision(base, *p), g_fork.moved = true;  // (its own box is no wall)
  ForkliftOffWalls(ctx, base, *p);
  ForkliftPlace(ctx, base, *p);
  PlaceFighter(base, f, g_fork.x + same::sin(g_fork.heading) * kForkSeatBack, p->y,
               g_fork.z + same::cos(g_fork.heading) * kForkSeatBack, g_fork.heading);
  // (its exhaust while it moves: row 57 at its back, 8 up, started once - a start anew clears its smoke - and kept there. A
  // crate's landing takes the row's one emitter for 10 updates)
  const bool landing = g_fork.crate == 1 && g_fork.crate_t >= 28 && g_fork.crate_t <= 41;
  if (std::fabs(v) > 0.01f && !landing) {
    const float at[3] = {g_fork.x + same::sin(g_fork.heading) * 10.0f, p->y - 8.0f, g_fork.z + same::cos(g_fork.heading) * 10.0f};
    if (g_fork.smoke) FxRowMove(ctx, base, 57, g_fork.x, g_fork.z, at);
    else g_fork.smoke = FxRow(ctx, base, 57, g_fork.x, g_fork.z, at);
  } else if (g_fork.smoke) {
    g_fork.smoke = false;
    if (!landing) FxRowStop(ctx, base, 57, g_fork.x, g_fork.z);
  }
  const uint32_t want_act = g_fork.turn.To(turning) ? RoomKey(12082) : RoomKey(12085);
  if (m != want_act && (m == RoomKey(12085) || m == RoomKey(12082) || m == RoomKey(12083)) &&
      (m != want_act || RdF(base + f + 24) >= LastTick(Frames(want_act, 24))))
    StartAct(ctx, base, f, {.key = want_act, .end = End::Hold, .coll = Coll::Pass}, "drives the forklift");
  else if (RdF(base + f + 24) >= LastTick(Frames(m, 24)))
    StartAct(ctx, base, f, {.key = m, .end = End::Hold, .coll = Coll::Pass}, "drives the forklift");  // (the seated loop again)
}

// -- Along through an open way (rideway.cpp) ----------------------------------------------------------------------
bool ForkliftCanLeave() {
  return g_fork.state == 2 && g_fork.t > 10 && g_fork.lift == 0.0f && g_fork.lift_to == 0.0f && g_fork.crate != 1;
}
void ForkliftLeft() {
  StopSe(g_fork.se);
  g_fork.se = -1, g_fork.rider = 0, g_fork.state = 0, g_fork.t = 0, g_fork.speed = 0;
}
void ForkliftStands(PPCContext& ctx, uint8_t* base, Prop& p) { ForkliftPlace(ctx, base, p); }
bool ForkliftSeat(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f) {
  if (g_fork.rider || !StartAct(ctx, base, f, {.key = RoomKey(12085), .end = End::Hold, .coll = Coll::Pass}, "drives the forklift on")) return false;
  g_fork.rider = f, g_fork.state = 2, g_fork.t = 0;
  ForkliftPlace(ctx, base, p);
  PlaceFighter(base, f, g_fork.x + same::sin(g_fork.heading) * kForkSeatBack, p.y, g_fork.z + same::cos(g_fork.heading) * kForkSeatBack, g_fork.heading);
  return true;
}

}  // namespace svr2011::hctp
