// HCTP rooms: Undertaker's motorbike (room 31) and the shopping cart (rooms 34 / 35), which HCTP carries as weapons 35
// and 10 and 2011 has no grip for: props the core drives, as the forklift. HCTP's rules: re_play_rules.md 10.2 / 10.3; the
// keys: re_effects.md 13. (Potential: written from the rules, not run yet.)
//
// One place and turn for man and object, as in HCTP: heading h faces (-sin h, -cos h), at rest h = -ry (the forklift's
// rule), and both tracks of an act start from there. While it moves the object is placed anew each update in its rest
// pose (so the bike's wheels don't turn yet); in an act done from one place its own track plays from that place.
#include "hctp/hctp.h"

namespace svr2011::hctp {

namespace {

// (Ride::state)
enum { kFree, kGetOn, kDrive, kBrake, kGetOff, kReach, kPull, kDrag, kThrow, kShove, kRam, kLetGo, kPutIn, kHeave, kRideIn };

constexpr uint32_t kBike = 12940, kBikeTurnDown = 12941, kBikeTurnUp = 12942, kBikeOnRight = 12943, kBikeOnLeft = 12946,
                   kBikeOff = 12947, kBikeBack = 12948, kBikeRest = 12949;
constexpr uint32_t kDragPull = 12687, kDragLoop = 12688, kDragThrow = 12689, kDragReach = 12690;
constexpr uint32_t kCartRest = 12950, kCartStand = 12951, kCartWalk = 12952, kCartBack = 12953, kCartLeft = 12954, kCartRight = 12955, kCartRun = 12956,
                   kCartTake = 12957, kCartLetGo = 12958, kCartRam = 12960, kCartShove = 12961, kCartShoveLow = 12962;
// A man put into the cart (re_play_rules.md 11.3 [C]): the shove with the stick up or down goes on, if he stands before it
// facing the pusher, into a pair act of three - pusher, man, cart - and from tick 66 man and cart go on alone.
constexpr uint32_t kCartPut = 12965, kCartHeave = 12966, kCartHeaveUp = 12967, kCartRideIn = 12971;
constexpr int kHeaveOver = 66;
constexpr float kCartAhead = 10.0f;    // (the cart's middle before him while he holds it [C 15020-15080: 9.5-10.3])
constexpr float kCartWalkPace = 0.4f, kCartRunPace = 0.8f;  // (units an update: 2011's walk [G]; HCTP's run [C re_play_rules.md 17.35])
constexpr float kDragTop = 0.65f;

bool IsBike(const Prop& p) { return p.kind == "bike"; }
uint32_t RestKey(const Prop& p) { return IsBike(p) ? kBikeRest : kCartRest; }

float Track(const std::initializer_list<std::pair<float, float>>& keys, float t) {
  float t0 = 0, v0 = keys.begin()->second;
  for (const auto& [t1, v1] : keys) {
    if (t <= t1) return t1 <= t0 ? v1 : v0 + (v1 - v0) * (t - t0) / (t1 - t0);
    t0 = t1, v0 = v1;
  }
  return v0;
}

// How far before its place the shopping cart is, sent off with a man in it.
float CartRun(int t) {
  return Track({{0, 27.1f}, {14, 41.6f}, {26, 43.9f}, {52, 55.5f}, {60, 56.7f}, {96, 66.1f}, {124, 69.6f}, {186, 72.3f}}, float(t));
}

// The object standing at (x, y, z) turned h, in its rest pose. (Placing stops its motion: the rest key again after it - the
// cart's own model pose stands crosswise, re_effects.md 13.)
void PutObject(PPCContext& ctx, uint8_t* base, const Prop& p, float x, float y, float z, float h) {
  for (size_t i = 0; i < p.recs.size(); ++i) {
    if (p.Blend(i) >= 0) continue;  // (its shadow and brake light: PutBikeExtras)
    MoveRec(ctx, base, p.recs[i], x, y, z, 0, h, 0);
    PlayRec(ctx, base, p.recs[i], RestKey(p));
  }
}
// Its own track of an act, from the ride's place (his own place then).
void PlayObject(PPCContext& ctx, uint8_t* base, const Prop& p, uint32_t key, uint32_t track = 1) {
  if (!HasKey(ctx, base, key, 0, track)) return;
  for (size_t i = 0; i < p.recs.size(); ++i) {
    if (p.Blend(i) >= 0) continue;
    const int rec = p.recs[i];
    MoveRec(ctx, base, rec, p.ride.x, p.ride.y, p.ride.z, 0, p.ride.heading, 0);
    PlayRec(ctx, base, rec, key, 0, track);
  }
}
// The ridden bike: HCTP's ride track (straight on, or leaning) at the frame its wheels have rolled to - they turn with the
// distance [C re_play_rules.md 10.2], once in 36 frames of the track [C data]; the track has the stand folded too. A track
// started past its first frame doesn't get its root's offset (act.cpp HoldPose), so the lean's 1.5 to the side goes in here.
constexpr float kWheelRound = 20.7f;  // [G] a wheel of radius 3.3
void PutBike(PPCContext& ctx, uint8_t* base, const Prop& p, uint32_t key) {
  const Ride& r = p.ride;
  if (!HasKey(ctx, base, key, 0, 1)) return PutObject(ctx, base, p, r.x, r.y, r.z, r.heading);
  const float side = key == kBikeTurnDown ? -1.5f : key == kBikeTurnUp ? 1.5f : 0.0f;
  for (size_t i = 0; i < p.recs.size(); ++i) {
    if (p.Blend(i) >= 0) continue;
    const int rec = p.recs[i];
    MoveRec(ctx, base, rec, r.x + side * same::cos(r.heading), r.y, r.z - side * same::sin(r.heading), 0, r.heading, 0);
    PlayRecFrom(ctx, base, rec, key, 0, 1, r.roll);
  }
}
// HCTP's SetBikeParticle [C 0x229c50], ridden only: row 42, the exhaust, is started at the bike's bone03 in every update it got
// faster in and all through the pull and the drag (12087, 12088), not with four men or more in the match; row 43, the wheel's
// marks, at bone06 while it goes over 0.01 or brakes hard, not with six. The two places, in the bike's own frame (it faces
// -z), are the prop's params 5-7 and 8-10; without them, or without the row's fx line, nothing. Both turn with the bike (a mark's
// length lies along its effect's z).
void BikeEffects(PPCContext& ctx, uint8_t* base, Prop& p) {
  Ride& r = p.ride;
  int men = 0;
  for (uint32_t i = 0; i < 8; ++i) men += RoomChar(base, i) != 0;
  const bool ridden = r.man && r.state != kFree && r.state != kGetOn && r.state != kGetOff;
  // (HCTP only starts them; each switches itself off 30 updates after its start [C MyAction 0x248480, the row's f12] and is started
  // anew if the bike still asks for it. Here it is kept on for that: a start anew clears what is in the air)
  constexpr int kEmitter = 30;
  const auto run = [&](int row, size_t first, bool want, bool& on, int& left) {
    if (p.params.size() < first + 3) return;
    const float lx = p.params[first], ly = p.params[first + 1], lz = p.params[first + 2], c = same::cos(r.heading), s = same::sin(r.heading);
    const float at[3] = {r.x + lx * c + lz * s, r.y + ly, r.z - lx * s + lz * c};
    if (!on) {
      if (want && (on = FxRow(ctx, base, row, at[0], at[2], at, 0, r.heading))) left = kEmitter;
      return;
    }
    left -= Cur().steps;
    if (left <= 0 && want) left += kEmitter;
    if (left > 0) FxRowMove(ctx, base, row, at[0], at[2], at, r.heading);
    else FxRowStop(ctx, base, row, at[0], at[2]), on = false;
  };
  run(42, 5, ridden && r.gaining && men < 4, r.exhaust, r.exhaust_left);
  run(43, 8, ridden && std::fabs(r.speed) > 0.01f && men < 6, r.marks, r.marks_left);
}
// The bike's painted shadow (blend mode 0) and brake light (mode 1), HCTP's [C hctp_audit.md N11]: the shadow is made at the
// match's first ride, then lies under the bike at its place and turn, ridden or not. In every update he brakes while rolling
// or rides backwards one light is left where the bike's tail is; it lives 7 updates at 0.12 x the updates left, so a moving
// bike draws a short trail (HCTP has ten; as many here as the prop has records of the model). The light's model has the
// tail's place in it (the bike's own frame). Not wanted: under the floor (hidden and shown again, an object without a key isn't drawn).
void PutBikeExtras(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.blend.empty() || !IsBike(p)) return;
  Ride& r = p.ride;
  std::vector<int> lights;
  for (size_t i = 0; i < p.recs.size(); ++i) {
    if (p.Blend(i) == 0) MoveRec(ctx, base, p.recs[i], r.x, r.ridden ? r.y : 1000.0f, r.z, 0, r.heading, 0);
    if (p.Blend(i) == 1) lights.push_back(p.recs[i]);
  }
  if (lights.empty()) return;
  r.lamps.resize(lights.size());
  if (r.braking) r.lamps[r.lamp_next++ % lights.size()] = {r.x, r.y, r.z, r.heading, 7 + Cur().steps};
  for (size_t k = 0; k < lights.size(); ++k) {
    Ride::Lamp& l = r.lamps[k];
    l.left = std::max(0, l.left - Cur().steps);
    MoveRec(ctx, base, lights[k], l.x, l.left ? l.y : 1000.0f, l.z, 0, l.heading, 0);
    if (l.left) FadeRec(ctx, base, lights[k], 0.12f * float(l.left));
  }
}
// The object's middle: the ride's place, the cart 'ahead' before it.
void Ahead(const Ride& r, float ahead, float* x, float* z) {
  *x = r.x + FacingX(r.heading) * ahead, *z = r.z + FacingZ(r.heading) * ahead;
}

// The bike by HCTP's own four balls, all of radius 5: its middle, 6.5 before it, 8 and 12.5 behind. Its place alone is corrected, not its speed
// [C re_play_rules.md 17.34, point 5]. The rider is put on it.
void BikeOffWalls(PPCContext& ctx, uint8_t* base, Ride& r) {
  const auto ball = [&](float ahead) {
    float x, z;
    Ahead(r, ahead, &x, &z);
    return std::array<float, 4>{x, r.y - 5.1f, z, 5.0f};  // (HCTP's 5, and a hair more: resting on the floor, its pushes could use up the tries)
  };
  float dx, dz;
  if (OutOfWallsBy(ctx, base, {ball(0.0f), ball(6.5f), ball(-8.0f), ball(-12.5f)}, &dx, &dz)) r.x += dx, r.z += dz;
}

// Men in its way are pushed aside (HCTP: never hit by the ride itself).
void PushMen(uint8_t* base, const Ride& r, float ahead, float rad, bool standing = false) {
  float cx, cz;
  Ahead(r, ahead, &cx, &cz);
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    if (!o || o == r.man || o == r.victim || OurAct(base, o)) continue;
    if (standing && (State(i).paired || !OnFeet(State(i).pose))) continue;
    const float y = RdF(base + o + 292), dx = RdF(base + o + 288) - cx, dz = RdF(base + o + 296) - cz, d = same::hypot(dx, dz);
    if (std::fabs(y - r.y) > 8.0f || d >= rad || d < 0.01f) continue;
    // (all of him by the same step, his partner too, as HCTP's push does: put on his place, a man whose blow or hold had carried his body away
    // from it was back there as the act ended [L, found by sym-code])
    const float px = cx + dx / d * rad - (cx + dx), pz = cz + dz / d * rad - (cz + dz);
    if (Arriving(o)) PlaceBody(base, o, cx + dx / d * rad, y, cz + dz / d * rad, RdF(base + o + 276));
    else if (State(i).paired) PushWhole(base, o, px, pz);
    else MoveWhole(base, o, px, pz);
  }
}

// The cart hits whoever its sphere touches (HCTP (0, -4, 0) r 4), once an act.
// The cart is long: two circles, or his legs stand in its front and beside its handle [C build 34 t34_cart: 16.4 ahead, and
// 5 ahead 6 aside]. Its middle is 'at' before him.
void PushFromCart(uint8_t* base, const Ride& r, float at, bool standing = false) {
  PushMen(base, r, at + 3.0f, 7.0f, standing), PushMen(base, r, at - 3.0f, 7.0f, standing);
}

// He is still in one of the vehicle's own acts (knocked down is an act of ours too: the vehicle must not take him back
// [C build 33 t33_csit u 1431]).
bool OnIt(uint8_t* base, const Prop& p, uint32_t f) {
  const uint32_t k = OurAct(base, f);
  return IsBike(p) ? (k >= kBike && k <= kBikeRest) || (k >= kDragPull && k <= kDragReach) : (k >= kCartRest && k <= kCartShoveLow) || (k >= kCartPut && k <= kCartHeaveUp);
}

// -> it hit someone now.
bool CartHits(PPCContext& ctx, uint8_t* base, Ride& r, float ahead, const char* why) {
  const uint32_t before = r.hit;
  float cx, cz;
  Ahead(r, ahead + 3.0f, &cx, &cz);
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    if (!o || o == r.man || (r.hit >> i & 1) || !OnFeet(State(i).pose) || OurAct(base, o)) continue;
    if (std::fabs(RdF(base + o + 292) - r.y) > 5.0f) continue;
    if (same::hypot(RdF(base + o + 288) - cx, RdF(base + o + 296) - cz) > 8.0f) continue;  // (from its front circle, that keeps him 7 off; HCTP's: 4 + a body's 3.5 from the middle)
    r.hit |= 1u << i;
    // (15110 / 15120 / 15150's record 4 / 4 / 4 / 4 [C re_play_rules.md 10.3]; the released cart's the same [G])
    constexpr Damage kCart = {4, 4, 4, 4};
    if (HitReact(ctx, base, o, {.key = kHitByObject}, why)) DealDamage(ctx, base, r.man, o, &kCart, why);
    PlaySe(base, CartHitSe(), 0, cx, r.y, cz, false);
  }
  return r.hit != before;
}

// The man the cart takes up: standing at its height, facing the pusher within 67.5 degrees.
uint32_t CartTakes(uint8_t* base, const Ride& r, float ahead) {
  float cx, cz;
  Ahead(r, ahead + 3.0f, &cx, &cz);
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    if (!o || o == r.man || !OnFeet(State(i).pose) || State(i).paired || OurAct(base, o)) continue;
    if (std::fabs(RdF(base + o + 292) - r.y) > 5.0f) continue;
    if (same::hypot(RdF(base + o + 288) - cx, RdF(base + o + 296) - cz) > 8.0f) continue;
    const float off = std::remainder(RdF(base + o + 276) - r.heading - kPi, 2.0f * kPi);
    if (std::fabs(off) <= 67.5f * kPi / 180.0f) return o;
    UpdateLogNote(fmt::format("ride: the cart doesn't take fighter {}: turned {:.2f} from the pusher", i, off));
  }
  return 0;
}

// An act he does until told otherwise: started, and again at its end.
void Keep(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, int frames, const char* why) {
  if (OurAct(base, f) != key || RdF(base + f + 24) >= LastTick(Frames(key, frames)))
    StartAct(ctx, base, f, {.key = key, .end = End::Hold, .coll = Coll::Pass}, why);
}

void SetRide(Ride& r, int state) { r.state = state, r.t = 0, r.hit = 0; }

void StopEngine(Ride& r) { StopSe(r.se), r.se = -1; }

// Nobody on it: it stands where it is and can be taken again after 11 updates. (ahead: the cart is before him)
void Loose(PPCContext& ctx, uint8_t* base, Prop& p, float ahead, const char* why) {
  Ride& r = p.ride;
  Ahead(r, ahead, &r.x, &r.z);
  REXLOG_INFO("hctp: {} stands at ({:.1f}, {:.1f}), heading {:.2f} - {}", p.name, r.x, r.z, r.heading, why);
  UpdateLogNote(fmt::format("ride: {} loose at ({:.1f}, {:.1f}) - {}", p.name, r.x, r.z, why));
  StopEngine(r);
  r.man = r.victim = 0, r.speed = 0, SetRide(r, kFree);
  p.cooldown = 11;
  PutObject(ctx, base, p, r.x, r.y, r.z, r.heading);
}

// The floor under it (a raised part of the room), where it is within a step.
void OnFloor(PPCContext& ctx, uint8_t* base, Ride& r) {
  const float y = FloorUnder(ctx, base, r.x, r.y, r.z);
  if (!std::isnan(y) && std::fabs(y - r.y) < 3.0f) r.y = y;
}

// The heading turned toward the stick's way by at most 'step'. -> the turn made
float Steer(Ride& r, int stick, float step, bool back) {
  if (stick < 0 || stick > 7) return 0.0f;
  const float want = float(stick) * 0.785398f + (back ? kPi : 0.0f);
  const float d = std::clamp(std::remainder(want - r.heading, 2.0f * kPi), -step, step);
  r.heading = std::remainder(r.heading + d, 2.0f * kPi);
  return d;
}

// -- The motorbike ------------------------------------------------------------------------------------------------

// The man his hand reaches (HCTP 12090's hit part, updates 6..62; parts 8 / 12 are his hands).
// (HCTP: the hand's sphere against his body's; here from the hand to his middle, so a body's half more [G]. Whoever stands,
// walks, runs or swings at him: the user got nobody in 5 tries, build 37)
constexpr float kGrabReach = 9.0f;
uint32_t Reached(uint8_t* base, const Ride& r, float* nearest) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    const Pose pose = State(i).pose;
    if (!o || o == r.man || !(OnFeet(pose) || pose == Pose::Strike || pose == Pose::RunStrike) || State(i).paired || OurAct(base, o)) continue;
    if (std::fabs(RdF(base + o + 292) - r.y) > 5.0f) continue;
    // (his body, not his place: in a running strike he was 16 past it, and the hand took him from there [C t43_farez43 u 17788])
    float hips[3] = {RdF(base + o + 288), 0.0f, RdF(base + o + 296)};
    HipsOf(base, o, hips);
    for (uint32_t part : {8u, 12u})
      if (const uint32_t m = Rd32(base + r.man + 112 + 4 * part)) {
        if (const float d = same::hypot(RdF(base + m + 48) - hips[0], RdF(base + m + 56) - hips[2]); d < kGrabReach) {
          UpdateLogNote(fmt::format("ride: his hand has fighter {} ({:.1f} from it, at {})", i, d, r.t));
          return o;
        } else {
          *nearest = std::min(*nearest, d);
        }
      }
  }
  return 0;
}

void DragPair(PPCContext& ctx, uint8_t* base, Ride& r, uint32_t key, End vic_end, const char* why) {
  if (!StartPair(ctx, base, r.man, r.victim, {.key = key, .end = End::Hold, .coll = Coll::Pass}, End::Hold, vic_end, why)) r.victim = 0;
}

void UpdateBike(PPCContext& ctx, uint8_t* base, Prop& p) {
  Ride& r = p.ride;
  const uint32_t f = r.man;
  if (!OnIt(base, p, f)) return Loose(ctx, base, p, 0.0f, r.state == kGetOff ? "he got off" : "he was knocked off it");
  const float top = Param(p, 0, 1.3f), gain = Param(p, 1, 0.02f), drag = Param(p, 2, 0.01f), brake = Param(p, 3, 0.02f),
              turn = Param(p, 4, 4.5f) * kPi / 180.0f;
  ++r.t;
  if (r.state == kGetOn) {
    if (r.t < Ticks(42) - 4) return;
    PutObject(ctx, base, p, r.x, r.y, r.z, r.heading);
    SetRide(r, kDrive);
  }
  if (r.state == kGetOff) {  // (12947 plays out; the act player lets him go on his feet)
    // (HCTP's 1907 begins at 1.0 while it still rolls [C re_play_rules.md 10.2]: from there it stands after 34 updates, long before
    // he leaves it at tick 71. No steering.)
    // (a wall that holds him off [act.cpp off_walls] moves the bike by the same: the two are one pair until tick 80 [C there, SetLocTrn 0x1e0418])
    const float ox = RdF(base + f + 288) - r.x, oz = RdF(base + f + 296) - r.z, by = same::hypot(ox, oz);
    const bool along = by > 0.01f && by < 10.0f && RdF(base + f + 24) < 80.0f;
    if (along) r.x += ox, r.z += oz;
    if (float& v = r.speed; v != 0.0f) {
      v = v > 0.0f ? std::max(0.0f, v - brake - drag) : std::min(0.0f, v + brake + drag);
      r.x += FacingX(r.heading) * v, r.z += FacingZ(r.heading) * v;
      BikeOffWalls(ctx, base, r);
      OnFloor(ctx, base, r);
      PushMen(base, r, 5.0f, 9.0f), PushMen(base, r, -5.0f, 9.0f);
      for (size_t i = 0; i < p.recs.size(); ++i)
        if (p.Blend(i) < 0) MoveRec(ctx, base, p.recs[i], r.x, r.y, r.z, 0, r.heading, 0);
      PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
      if (v == 0.0f) UpdateLogNote(fmt::format("ride: {} stands at ({:.1f}, {:.1f}), {} updates into getting off", p.name, r.x, r.z, r.t));
    } else if (along) {
      OnFloor(ctx, base, r);
      for (size_t i = 0; i < p.recs.size(); ++i)
        if (p.Blend(i) < 0) MoveRec(ctx, base, p.recs[i], r.x, r.y, r.z, 0, r.heading, 0);
    }
    return;
  }
  const uint32_t input = svr2011::FighterInput(f), held = input ? Rd32(base + input + 48) : 0;
  const int stick = WorldStick(base, f);
  if (r.se < 0) r.se = PlaySe(base, 0x94, 0, r.x, r.y, r.z, true);
  else SeMove(base, r.se, r.x, r.y, r.z);
  // (its engine's pitch by its speed [C ActionLink__5CBikeFv 0x228f5c: bend = 8192 x 2 x speed / top, the sample's range two
  // semitones each way]: two down standing, its own at half speed, two up at the top)
  SePitch(r.se, 2.0f * (std::clamp(2.0f * r.speed / top, 0.0f, 2.0f) - 1.0f));
  // (out through an open way: rideway.cpp. No wall holds it, the pads are stopped)
  if (float yaw = 0; RideRolls(f, r.x, r.z, &yaw)) {
    r.speed = std::max(0.3f, std::min(0.65f, r.speed + gain)), r.gaining = true, r.braking = false;
    r.heading += std::clamp(std::remainder(yaw - r.heading, 2.0f * kPi), -0.5f * turn, 0.5f * turn);
    r.x += FacingX(r.heading) * r.speed, r.z += FacingZ(r.heading) * r.speed;
    OnFloor(ctx, base, r);
    r.roll = std::fmod(r.roll + r.speed / kWheelRound * float(Ticks(36)), float(Ticks(36)));
    PutBike(ctx, base, p, kBike);
    Keep(ctx, base, f, kBike, 48, "rides the motorbike");
    PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
    return;
  }
  if (r.victim && r.state != kThrow && Rd32(base + r.victim + 96) != f) {  // (the pair broke: he rides on alone)
    r.victim = 0, SetRide(r, kDrive);
  }
  const bool dragging = r.state == kPull || r.state == kDrag;
  float& v = r.speed;
  const float before = v;
  // (HCTP reads its buttons held, in this order, the first one down only: gas, reverse or brake, the reach, getting off; standing, R1 isn't among them
  // [C re_play_rules.md 10.2, 9776e918])
  const bool busy = (held & (kButtonA | kButtonX)) || (std::fabs(before) >= 0.05f && (held & kButtonR1));
  if (r.state == kBrake) {
    v = v > 0 ? std::max(0.0f, v - brake - drag) : v;
    if (v <= 1.0f) {  // (HCTP's act waits only while it is faster)
      PlayObject(ctx, base, p, kBikeOff);
      StartAct(ctx, base, f, {.key = kBikeOff, .end = End::Feet, .coll = Coll::Pass, .off_walls = true}, "gets off the motorbike");
      PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
      StopEngine(r), SetRide(r, kGetOff);
      return;
    }
  } else if (r.state == kPull) {
    v = std::min(kDragTop, v + 0.005f);
  } else if (r.state == kDrag) {  // (nothing slows it from the reach to the throw's end, the drag neither [C re_play_rules.md 10.2b])
    if ((held & kButtonA) && v < kDragTop) v = std::max(0.2f, std::min(kDragTop, v + gain));
  } else if (r.state == kThrow) {
    // (its speed stays, Cross isn't read)
  } else {
    const bool go = held & kButtonA, slow = held & (kButtonX | kButtonR1), back = held & kButtonX;
    const float slows = r.state == kReach ? 0.0f : drag;
    // (in reverse, 1908, only its own button counts: let go of, the bike stands at once [C re_play_rules.md 10.2])
    if (v < 0.0f) v = back && r.state == kDrive ? -0.2f : 0.0f;
    else if (v > 0.0f) v = std::max(0.0f, v - slows);
    if (v < 0.0f) {
    } else if (go) v = std::max(0.2f, std::min(top, v + gain + slows));
    else if (slow && v > 0.0f) v = std::max(0.0f, v - brake);
    else if (back && r.state == kDrive) v = -0.2f;
    if (r.state == kDrive && r.t > 10 && v >= 0.0f && (held & kButtonY) && !busy && !(held & kButtonB) && !RideWay(base, f)) SetRide(r, kBrake);
  }
  r.gaining = v > before || dragging;
  r.braking = v < 0.0f || (before > 0.0f && (r.state == kBrake || (r.state == kDrive && !(held & kButtonA) && (held & (kButtonX | kButtonR1)))));
  const float turned = v == 0.0f ? 0.0f : Steer(r, stick, v < 0.0f ? 0.3f * turn : v / 2.0f * turn, v < 0.0f);
  r.x += FacingX(r.heading) * v, r.z += FacingZ(r.heading) * v;
  BikeOffWalls(ctx, base, r);
  // (nor the man dragged beside it: he went through the white car [C build 39 t39_grab u 3300-3470])
  if (float hips[3]; dragging && r.victim && HipsOf(base, r.victim, hips)) {
    const float hx = hips[0] + FacingX(r.heading) * v, hz = hips[2] + FacingZ(r.heading) * v;
    float c[3] = {hx, r.y - 6.0f, hz};
    if (StageSphere(ctx, base, c, 4.0f, 2) > 0)
      r.x += std::clamp(c[0] - hx, -2.0f, 2.0f), r.z += std::clamp(c[2] - hz, -2.0f, 2.0f);
  }
  OnFloor(ctx, base, r);
  const float aside = r.state == kReach ? 6.5f : 9.0f;  // (reaching out, he lets a man come nearer)
  PushMen(base, r, 5.0f, aside), PushMen(base, r, -5.0f, aside);
  r.roll = std::fmod(r.roll + v / kWheelRound * float(Ticks(36)) + float(Ticks(36)), float(Ticks(36)));
  const bool alone = r.state == kDrive || r.state == kBrake;
  // (man and bike lean together, and only into a turn that lasts)
  const int lean = r.lean.To(!alone || v <= 0.0f ? 0 : turned < -0.002f ? -1 : turned > 0.002f ? 1 : 0);
  const uint32_t seat = lean < 0 ? kBikeTurnDown : lean > 0 ? kBikeTurnUp : kBike;
  PutBike(ctx, base, p, alone ? seat : kBike);

  switch (r.state) {
    case kDrive:
      if ((held & kButtonB) && !busy && v >= 0.0f) {
        SetRide(r, kReach), r.near_hand = 1e9f;
        StartAct(ctx, base, f, {.key = kDragReach, .end = End::Hold, .coll = Coll::Pass}, "reaches for a man from the motorbike");
        break;
      }
      [[fallthrough]];
    case kBrake:
      Keep(ctx, base, f, v < 0.0f ? kBikeBack : seat,
           v < 0.0f ? 32 : 48, "rides the motorbike");
      break;
    case kReach:
      if (r.t >= 6 && r.t <= 62)
        if (const uint32_t o = Reached(base, r, &r.near_hand)) {
          r.victim = o, SetRide(r, kPull);
          DragPair(ctx, base, r, kDragPull, End::Hold, "pulls him along behind the motorbike");
          if (!r.victim) SetRide(r, kDrive);
          break;
        }
      if (r.t == 62) UpdateLogNote(r.near_hand < 1e8f ? fmt::format("ride: his hand got nobody, the nearest {:.1f} away", r.near_hand)
                                                      : std::string("ride: his hand got nobody, nobody there he could take"));
      if (r.t >= Ticks(33) - 4) SetRide(r, kDrive), Keep(ctx, base, f, kBike, 48, "rides the motorbike");
      break;
    case kPull:
      if (r.t >= Ticks(53) - 4) SetRide(r, kDrag), DragPair(ctx, base, r, kDragLoop, End::Hold, "drags him along");
      break;
    case kDrag:  // (Circle down, from the first update on, so held since the reach it throws at once; or 301 updates [C 9776e918])
      if (r.t >= 301 || (held & kButtonB)) {
        SetRide(r, kThrow);
        DragPair(ctx, base, r, kDragThrow, End::FloorUp, "throws him off the motorbike");
      } else if (r.t % (Ticks(60) - 4) == 0) {
        DragPair(ctx, base, r, kDragLoop, End::Hold, "drags him along");
      }
      break;
    case kThrow:  // (at 45 he flies on by himself, twice the bike's way: UpdateFlying)
      if (r.t == 45 && r.victim) {
        r.vx = 2 * v * FacingX(r.heading), r.vz = 2 * v * FacingZ(r.heading), r.ox = r.fx = r.x, r.oz = r.fz = r.z, r.oh = r.heading;
        r.flying = r.victim, r.fly_t = 0, r.rise = 1.0f, r.up = 0.5f, r.thrown_at = v;
      }
      // (what it takes: 12089's record, head 6 body 14, at its damage key's tick 48 [C re_play_rules.md 10.2; that this
      // record is the one used: G])
      if (r.t == 48 && r.victim) {
        constexpr Damage kThrown = {6, 14, 0, 0};
        DealDamage(ctx, base, f, r.victim, &kThrown, "thrown off the motorbike");
      }
      if (r.t >= Ticks(42) - 4) SetRide(r, kDrive), r.victim = 0;
      break;
    default: break;
  }
  if (r.man) PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
  if (r.victim && !(r.state == kThrow && r.t >= 45)) PlaceFighter(base, r.victim, r.x, r.y, r.z, r.heading);
}

// The man thrown off the bike [C re_play_rules.md 10.2b]: up 0.5 from 1 over the road, 0.09 less each update - down on the
// 12th; his way sideways stays whole in the air and is x 0.8 an update on the road, 32 x the bike's speed in all. His act's
// own way (23 on, 11 aside) comes on top: his body goes from his place by itself, and the act's end stands him under it. A wall
// pushes him out and doesn't stop him: he slides along it.
constexpr int kFlyWhipped = 37;  // (tick 82, the rider's part is over: from here on the cars and drums answer him)
void UpdateFlying(PPCContext& ctx, uint8_t* base, Ride& r) {
  if (!r.flying) return;
  if (OurAct(base, r.flying) != kDragThrow || ++r.fly_t > 160) {
    r.flying = 0;
    return;
  }
  if (r.rise > 0.0f) {
    r.up -= 0.09f, r.rise = std::max(0.0f, r.rise + r.up);
    if (r.rise == 0.0f) UpdateLogNote(fmt::format("ride: the thrown man is on the road, {} updates after he was let go", r.fly_t));
  } else {
    r.vx *= 0.8f, r.vz *= 0.8f;
  }
  const bool moving = r.rise > 0.0f || same::hypot(r.vx, r.vz) > 0.01f;
  if (!moving) r.vx = r.vz = 0.0f;
  float hips[3] = {r.ox, 0.0f, r.oz};
  HipsOf(base, r.flying, hips);  // (his body is some 20 from his place: CarriedBody)
  const float x = hips[0] + r.vx, z = hips[2] + r.vz;
  float c[3] = {x, r.y - 6.0f, z};
  StageSphere(ctx, base, c, 4.0f, 2);
  // (lying still he is placed only out of a wall, and not at the act's end: placing him puts his body on his place too, and
  // the lying act starts at his body. By every push, however small: from 0.3 on only he went into the wall for one update and
  // out again the next, 0.4 to and fro [C build 43 t43_far43 u 10921-10940])
  if (moving || (r.fly_t < 95 && same::hypot(c[0] - x, c[2] - z) > 0.02f)) {
    r.ox += c[0] - hips[0], r.oz += c[2] - hips[2];
    PlaceFighter(base, r.flying, r.ox, r.y - r.rise, r.oz, r.oh);
  }
  if (r.fly_t == kFlyWhipped - 1)
    UpdateLogNote(fmt::format("ride: the thrown man's place went {:.1f} by the throw, the bike's speed was {:.2f}",
                              same::hypot(r.ox - r.fx, r.oz - r.fz), r.thrown_at));
}

// -- The shopping cart --------------------------------------------------------------------------------------------

void UpdateCart(PPCContext& ctx, uint8_t* base, Prop& p) {
  Ride& r = p.ride;
  const uint32_t f = r.man;
  ++r.t;
  // (let go: it runs on by itself, 33.8 in 80 updates, hitting from 26 [C 15090's own track] - his act may be over before)
  if (r.state == kLetGo) {
    const float at = Track({{0, 10.9f}, {6, 7.2f}, {14, 6.3f}, {38, 17.0f}, {44, 24.1f}, {64, 33.4f}, {72, 33.8f}}, float(r.t));
    float x, z;
    Ahead(r, at, &x, &z);
    float c[3] = {x, r.y - 5.0f, z};
    // (it stops at a man it hits too [ours]: it went on through him [C build 33 t33_cart2 u 2280])
    const bool wall = r.t >= 14 && StageSphere(ctx, base, c, 4.0f, 1) > 0;
    const bool man = !wall && r.t >= 26 && CartHits(ctx, base, r, at, "the shopping cart runs into him");
    if (wall || man) {
      // (his act goes 8.4 on, into the cart that stands there: he stops where he is [C build 33 t33_cart u 1516])
      if (const uint32_t body = Rd32(base + f + 304); body && Playing(base, f, kCartLetGo)) {
        const float bx = RdF(base + body), bz = RdF(base + body + 8);
        Stand(ctx, base, f, true, "the cart he sent off has stopped");
        SnapRoot(base, f);
        PlaceFighter(base, f, bx, r.y, bz, r.heading);
      }
      return Loose(ctx, base, p, std::max(6.3f, at - 1.0f), wall ? "it ran into a wall" : "it ran into a man");
    }
    PushFromCart(base, r, at);
    if (r.t >= 80) Loose(ctx, base, p, 33.8f, "it ran out");
    return;
  }
  // (the man in it, both on their own acts from where the pair act had them; the pusher's goes on by itself)
  if (r.state == kRideIn) {
    const float at = CartRun(r.t);
    float x, z;
    Ahead(r, at, &x, &z);
    float c[3] = {x, r.y - 5.0f, z};
    const bool in = r.victim && OurAct(base, r.victim) == kCartRideIn;
    if (StageSphere(ctx, base, c, 4.0f, 1) > 0) {  // (ours: HCTP's run isn't stopped by a wall in what was read)
      if (in) {
        const uint32_t v = r.victim;
        const float yaw = RdF(base + v + 276);
        if (TestJumpAct(ctx, base, v, 443)) PlaceFighter(base, v, c[0], r.y, c[2], yaw), SnapRoot(base, v);
      }
      return Loose(ctx, base, p, std::max(6.3f, at - 2.0f), "it ran into a wall with a man in it");
    }
    if (in) PlaceFighter(base, r.victim, r.ox, r.y, r.oz, r.oh);
    PushFromCart(base, r, at);
    if (r.t >= Ticks(98) - 2) {
      // (his act leaves his place where the ride began and his body beside the cart, 65.3 on and 9.3 to its side [C build 43
      // t43_cartin2 u 8302]: the lying act began at his place, 50 back in one update)
      if (in) {
        const uint32_t v = r.victim;
        const float fx = FacingX(r.heading), fz = FacingZ(r.heading);
        if (TestJumpAct(ctx, base, v, 443)) {
          PlaceFighter(base, v, r.x + fx * 65.3f - fz * 9.3f, r.y, r.z + fz * 65.3f + fx * 9.3f, RdF(base + v + 276));
          SnapRoot(base, v);
          UpdateLogNote(fmt::format("ride: fighter {} out of the cart at ({:.1f}, {:.1f})", Slot(base, v), RdF(base + v + 288), RdF(base + v + 296)));
        }
      }
      Loose(ctx, base, p, 72.3f, "it ran out with a man in it");
    }
    return;
  }
  if (!OnIt(base, p, f)) return Loose(ctx, base, p, kCartAhead, "he lost hold of it");
  if (r.state == kHeave) {
    const uint32_t v = r.victim;
    if (!v || OurAct(base, v) != r.put || Rd32(base + v + 96) != f) return Loose(ctx, base, p, 20.0f, "the man got away from it");
    if (r.t == 4) {
      constexpr Damage kHeaved = {4, 4, 4, 4};
      DealDamage(ctx, base, f, v, &kHeaved, "heaved into the shopping cart");
    }
    if (r.t < kHeaveOver) {
      PlaceFighter(base, f, r.x, r.y, r.z, r.heading), PlaceFighter(base, v, r.x, r.y, r.z, r.oh);
      return;
    }
    // (his place where his part of the pair act ended, 17.5 before the pusher; the cart's stays)
    r.ox = r.x + 0.05f * same::cos(r.oh) + 17.46f * same::sin(r.oh), r.oz = r.z - 0.05f * same::sin(r.oh) + 17.46f * same::cos(r.oh);
    Wr32(base + f + 96, 0), Wr32(base + v + 96, 0);
    if (!StartAct(ctx, base, v, {.key = kCartRideIn, .end = End::FloorUp, .coll = Coll::Pass}, "rides on in the shopping cart"))
      return Loose(ctx, base, p, 24.6f, "its ride isn't in the bank");
    PlaceFighter(base, v, r.ox, r.y, r.oz, r.oh);
    PlayObject(ctx, base, p, kCartRideIn, 1);
    SetRide(r, kRideIn);
    return;
  }
  const uint32_t input = svr2011::FighterInput(f), held = input ? Rd32(base + input + 48) : 0, pressed = Pressed(base, f);
  if (r.state == kShove || r.state == kPutIn) {
    const float at = Track({{0, 9.6f}, {2, 12.1f}, {14, 9.1f}, {28, 13.1f}, {34, 16.2f}, {40, 12.4f}, {50, 9.6f}}, float(r.t));
    if (r.t < 28) PushFromCart(base, r, at);  // (its sphere is part of his push-out body in HCTP: nobody stands in the cart)
    if (r.state == kPutIn && r.t >= 28 && r.t <= 40)
      if (const uint32_t v = CartTakes(base, r, at)) {
        if (StartPair(ctx, base, f, v, {.key = r.put, .end = End::Hold, .coll = Coll::Pass}, End::Feet, End::Hold, "heaves him into the shopping cart")) {
          PlayObject(ctx, base, p, r.put, 2);
          SetRide(r, kHeave), r.victim = v, r.oh = std::remainder(r.heading + kPi, 2.0f * kPi);
          PlaceFighter(base, f, r.x, r.y, r.z, r.heading), PlaceFighter(base, v, r.x, r.y, r.z, r.oh);
          return;
        }
      }
    if (r.t >= 28 && r.t <= 40) CartHits(ctx, base, r, at, "the shopping cart is shoved into him");
    if (r.t < Ticks(30) - 4) return;
    SetRide(r, kDrive);
  } else if (r.state == kRam) {  // (both 23.3 on: his act carries him, and the cart with it)
    const float at = Track({{0, 13.3f}, {2, 16.7f}, {6, 27.0f}, {14, 30.4f}, {20, 32.2f}, {34, 34.2f}}, float(r.t));
    if (r.t < 4) PushFromCart(base, r, at);
    // (its first 4 updates carry it 9 on, before it hits: whoever it passed there is hit too)
    if (r.t == 4)
      for (float past = 13.3f; past < at; past += 3.0f) CartHits(ctx, base, r, past, "the shopping cart is rammed into him");
    if (r.t >= 4 && r.t <= 26) CartHits(ctx, base, r, at, "the shopping cart is rammed into him");
    float x, z;
    Ahead(r, at, &x, &z);
    float c[3] = {x, r.y - 5.0f, z};
    const bool wall = StageSphere(ctx, base, c, 4.0f, 1) > 0;
    if (!wall && r.t < Ticks(23) - 4) return;
    Ahead(r, wall ? std::max(0.0f, at - kCartAhead - 1.0f) : 23.3f, &r.x, &r.z);
    r.speed = 0, SetRide(r, kDrive);
  } else if (r.state == kGetOn) {
    if (r.t < Ticks(15) - 4) return;
    r.run = 2, SetRide(r, kDrive);  // (a run begins with a press of its own)
  }
  const auto act = [&](int state, uint32_t key, const char* why) {
    r.run = 2;
    PlayObject(ctx, base, p, key);
    StartAct(ctx, base, f, {.key = key, .end = state == kLetGo ? End::Feet : End::Hold, .coll = Coll::Pass}, why);
    PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
    SetRide(r, state);
  };
  if (r.t > 10) {
    if (pressed & kButtonY) return Loose(ctx, base, p, kCartAhead, "he let go of it"), Stand(ctx, base, f, true, "lets go of the cart");
    if (pressed & kButtonB) return act(kLetGo, kCartLetGo, "sends the shopping cart off");
    if (pressed & (kButtonA | kButtonX)) {
      if (r.speed > kCartWalkPace + 0.05f) return act(kRam, kCartRam, "rams with the shopping cart");
      bool lying = false;  // (a man on the floor before it: the low shove)
      float x, z;
      Ahead(r, kCartAhead + 4.0f, &x, &z);
      for (int i = 0; i < 8; ++i)
        if (const uint32_t o = RoomChar(base, uint32_t(i)); o && o != f && Lying(State(i).pose))
          lying |= same::hypot(RdF(base + o + 288) - x, RdF(base + o + 296) - z) < 14.0f;
      const int way = WorldStick(base, f);
      if (!lying && (pressed & kButtonA) && (way == 0 || way == 4) && HasKey(ctx, base, kCartRideIn, 0, 1)) {
        r.put = way == 4 ? kCartHeaveUp : kCartHeave;
        return act(kPutIn, kCartPut, "shoves the shopping cart to take him up");
      }
      return act(kShove, lying ? kCartShoveLow : kCartShove, "shoves the shopping cart");
    }
  }
  // Walking he faces his opponent and goes the way of the stick; forward, back, left or right is that way against the way to his opponent, in
  // quarter turns [C HCTP 0x1f4004, re_play_rules.md 13.1, for every weapon]. Running, or with no opponent: he turns toward the stick with
  // it. (9 degrees an update; standing he keeps his way [C 0x1dbad0, re_play_rules.md 13.1])
  const int stick = WorldStick(base, f);
  // HCTP's run with it (CaseWeaponDash 0x1ecf70 [C re_play_rules.md 17.35]): its way is fixed at the press, the stick's, else the way he faces; he turns to
  // it in 8 updates and goes 0.8 an update from the first on. Neither steering nor letting the stick go changes that. It ends with the button [the
  // port's: held, not pressed again], a move, or a wall met nearly head-on.
  // [OURS: a computer man is steered by 2011's own code, which knows nothing of a fixed way: another way of his stick is a new press]
  const float ask = stick >= 0 ? float(stick) * 0.785398f : r.heading;
  if (r.run == 1 && stick >= 0 && std::fabs(std::remainder(ask - r.run_yaw, 2.0f * kPi)) > 0.1f && ComputerMan(base, f)) r.run = 0;
  if (!(held & kButtonRun)) {
    if (r.run == 1) r.speed = 0.0f;
    r.run = 0;
  } else if (r.run == 0) {
    r.run = 1, r.run_yaw = ask, r.run_turn = std::fabs(std::remainder(ask - r.heading, 2.0f * kPi)) / 8.0f + 0.001f;
  }
  const bool run = r.run == 1;
  const float want = stick < 0 ? 0.0f : kCartWalkPace;
  r.speed = run ? kCartRunPace : r.speed < want ? std::min(want, r.speed + 0.04f) : std::max(want, r.speed - 0.06f);
  const uint32_t foe = Rd32(base + f + 2224);
  const bool faces = foe && foe != f && !run && r.speed <= kCartWalkPace + 0.05f;
  uint32_t walk = kCartWalk;
  if (faces) {
    const float to = YawToward(RdF(base + foe + 288) - r.x, RdF(base + foe + 296) - r.z), turn = 9.0f * kPi / 180.0f;
    if (stick >= 0) {
      r.step = float(stick) * 0.785398f;
      r.heading = std::remainder(r.heading + std::clamp(std::remainder(to - r.heading, 2.0f * kPi), -turn, turn), 2.0f * kPi);
    }
    const float side = std::remainder(r.step - to, 2.0f * kPi), off = std::fabs(side);
    walk = off <= 0.785398f ? kCartWalk : off > 2.356194f ? kCartBack : side > 0 ? kCartRight : kCartLeft;
  } else {
    if (run) r.heading = std::remainder(r.heading + std::clamp(std::remainder(r.run_yaw - r.heading, 2.0f * kPi), -r.run_turn, r.run_turn), 2.0f * kPi);
    else Steer(r, stick, 3.0f * kPi / 180.0f, false);
    r.step = r.heading;
  }
  r.x += FacingX(r.step) * r.speed, r.z += FacingZ(r.step) * r.speed;
  // (walls push the two out and leave the speed. Only a run that is pushed straight back, within 34 degrees, by over 0.2 in x or z ends: he stands with it)
  float cart_x, cart_z, dx, dz;
  Ahead(r, kCartAhead, &cart_x, &cart_z);
  if (OutOfWallsBy(ctx, base, {{cart_x, r.y - 5.0f, cart_z, 4.0f}, {r.x, r.y - 5.0f, r.z, 4.0f}}, &dx, &dz)) {
    r.x += dx, r.z += dz;
    if (run && (std::fabs(dx) > 0.2f || std::fabs(dz) > 0.2f) && dx * FacingX(r.heading) + dz * FacingZ(r.heading) < -0.832f * same::hypot(dx, dz)) {
      r.run = 2, r.speed = 0.0f;
      UpdateLogNote(fmt::format("cart: fighter {}'s run ends at a wall, at ({:.1f}, {:.1f}), pushed by ({:.2f}, {:.2f})", Slot(base, f), r.x, r.z, dx, dz));
    }
  }
  OnFloor(ctx, base, r);
  PushFromCart(base, r, kCartAhead);
  PushMen(base, r, 1.0f, 6.5f);  // (nor in the pusher himself, between him and the cart [C build 37, baseline u 1515-1524])
  float x, z;
  Ahead(r, kCartAhead, &x, &z);
  PutObject(ctx, base, p, x, r.y, z, r.heading);
  if (r.speed > kCartWalkPace + 0.05f) Keep(ctx, base, f, kCartRun, 19, "runs with the shopping cart");
  else if (r.speed > 0.05f) Keep(ctx, base, f, walk, 25, walk == kCartWalk ? "pushes the shopping cart" : walk == kCartBack ? "pulls the shopping cart back" : "goes sideways with the shopping cart");
  else Keep(ctx, base, f, kCartStand, 27, "holds the shopping cart");
  PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
}

void RestPlace(Prop& p) {
  Ride& r = p.ride;
  if (r.placed) return;
  r.placed = true, r.x = p.x, r.y = p.y, r.z = p.z, r.heading = -p.ry;
}

}  // namespace

bool IsRide(const Prop& p) { return p.kind == "bike" || p.kind == "pushcart"; }

bool RiderPlace(uint32_t f, float* x, float* y, float* z) {
  if (!f) return false;
  if (g_fork.rider == f && g_fork.state == 2) {
    const Prop* p = FindKind("forklift");
    *x = g_fork.x, *y = p ? p->y : 0.0f, *z = g_fork.z;
    return true;
  }
  for (const Prop& p : Cur().props)
    if (const Ride& r = p.ride; IsRide(p) && r.state != kFree && r.state != kGetOn && r.state != kGetOff && r.state != kLetGo && r.state != kHeave && r.state != kRideIn &&
                                (r.man == f || (r.victim == f && r.state != kThrow))) {
      *x = r.x, *y = r.y, *z = r.z;
      return true;
    }
  return false;
}

bool RideInUse() {
  if (g_fork.rider && g_fork.state != 0) return true;
  for (const Prop& p : Cur().props)
    if (IsRide(p) && p.ride.state != kFree && (p.ride.man || p.ride.victim)) return true;
  return false;
}

bool CarriedBody(uint32_t f, float* x, float* z) {
  for (const Prop& p : Cur().props) {
    if (!f || !IsRide(p) || (p.ride.flying != f && p.ride.victim != f)) continue;
    const Ride& r = p.ride;
    if (r.flying != f && r.state == kRideIn) return Ahead(r, CartRun(r.t), x, z), true;
    // (the hips' way in the acts' own files, ahead of his place and to its side; the throw's as played, some 6 updates
    // behind the file [C t42_far42, five throws: within 0.3])
    const float t = float(r.flying == f ? r.fly_t + 44 : r.t);
    float ahead, side;
    if (r.flying == f || r.state == kThrow) {
      ahead = Track({{0, -12.6f}, {12, -12.0f}, {24, -9.6f}, {36, -5.4f}, {44, -1.9f}, {50, -0.4f}, {60, 2.2f}, {70, 6.4f}, {78, 9.0f},
                     {86, 11.1f}, {104, 14.2f}, {126, 18.1f}, {142, 19.4f}}, t);
      side = Track({{0, 5.6f}, {24, 6.0f}, {44, 7.5f}, {60, 9.2f}, {70, 10.6f}, {78, 11.6f}, {86, 14.0f}, {104, 15.5f}, {126, 17.0f},
                    {142, 18.0f}}, t);
    } else if (r.state == kDrag) {
      ahead = -13.8f, side = 6.4f;
    } else if (r.state == kPull) {
      ahead = Track({{0, 6.5f}, {12, 2.7f}, {30, 6.8f}, {54, 5.0f}, {66, 2.4f}, {78, -1.0f}, {90, -4.6f}, {104, -4.8f}}, t);
      side = Track({{0, 0.4f}, {24, 3.6f}, {40, 6.2f}, {60, 8.0f}, {80, 6.0f}, {104, 5.6f}}, t);
    } else {
      return false;
    }
    const float px = r.flying == f ? r.ox : r.x, pz = r.flying == f ? r.oz : r.z, yaw = r.flying == f ? r.oh : r.heading;
    const float fx = FacingX(yaw), fz = FacingZ(yaw);
    *x = px + fx * ahead + fz * side, *z = pz + fz * ahead - fx * side;
    return true;
  }
  return false;
}

// The seat's act has his hips 6.4 behind the place he is put on [C t43_far43 u 8596, 9682, t42_far42 u 11618].
bool SeatedBody(uint32_t f, float* x, float* z) {
  if (Cur().game && Cur().game->seated) return Cur().game->seated(f, x, z);
  for (const Prop& p : Cur().props) {
    const Ride& r = p.ride;
    if (!f || !IsRide(p) || !IsBike(p) || r.man != f || r.state == kFree || r.state == kGetOn || r.state == kGetOff) continue;
    *x = r.x - 6.39f * FacingX(r.heading), *z = r.z - 6.39f * FacingZ(r.heading);
    return true;
  }
  return false;
}

bool ThrownOffBike(uint32_t f, float* vx, float* vz) {
  for (const Prop& p : Cur().props)
    if (f && IsRide(p) && p.ride.flying == f && p.ride.fly_t >= kFlyWhipped) {
      if (vx) *vx = FacingX(p.ride.oh), *vz = FacingZ(p.ride.oh);  // (the way he goes on; he all but lies by then)
      return true;
    }
  return false;
}

void RideSpot(Prop& p, float* x, float* y, float* z) {
  RestPlace(p);
  *x = p.ride.x, *y = p.ride.y, *z = p.ride.z;
}

const char* RideOf(uint32_t f) {
  for (const Prop& p : Cur().props)
    if (IsRide(p) && p.ride.man == f && p.ride.state == kDrive) return IsBike(p) ? "GET OFF" : "LET GO";
  return nullptr;
}

bool RideTake(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i) {
  RestPlace(p);
  Ride& r = p.ride;
  if (r.man || r.state != kFree || p.cooldown > 0) return false;
  const float x = RdF(base + f + 288), z = RdF(base + f + 296);
  if (IsBike(p)) {
    // (the side his local x lies on: 1903 from +x, 1906 from -x - as the forklift's)
    const float lx = (x - r.x) * same::cos(r.heading) - (z - r.z) * same::sin(r.heading);
    const uint32_t key = lx >= 0.0f ? kBikeOnRight : kBikeOnLeft;
    if (!StartAct(ctx, base, f, {.key = key, .end = End::Hold, .coll = Coll::Pass}, "gets on the motorbike")) return false;
    PlayObject(ctx, base, p, key);
  } else {
    // (he takes it from where he stands: it turns in front of him)
    const float h = YawToward(r.x - x, r.z - z);
    if (!StartAct(ctx, base, f, {.key = kCartTake, .end = End::Hold, .coll = Coll::Pass}, "takes the shopping cart")) return false;
    r.heading = h, r.x -= FacingX(h) * kCartAhead, r.z -= FacingZ(h) * kCartAhead;
    float cx, cz;
    Ahead(r, kCartAhead, &cx, &cz);
    PutObject(ctx, base, p, cx, r.y, cz, h);
  }
  PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
  r.man = f, r.victim = 0, r.speed = 0, r.ridden = true, SetRide(r, kGetOn);
  REXLOG_INFO("hctp: fighter {} takes {}", i, p.name);
  return true;
}

bool HasRide(uint32_t f) {
  if (!f) return false;
  if (g_fork.rider == f) return true;
  for (const Prop& p : Cur().props)
    if (IsRide(p) && p.ride.man == f && p.ride.state != kFree) return true;
  return false;
}

float RiderReach(uint8_t* base, uint32_t f, float x, float z) {
  if (!f || !OurAct(base, f)) return 0.0f;
  if (Cur().game && Cur().game->rider) return Cur().game->rider(base, f, x, z);
  if (g_fork.rider == f) {  // (from its outline, 12.6 half long and 7 half wide: behind it he is held 22 off [C build 34 t34_bsit])
    if (g_fork.state != 2) return 0.0f;
    const float dx = x - g_fork.x, dz = z - g_fork.z, d = std::max(0.01f, same::hypot(dx, dz));
    const float along = std::fabs(dx * FacingX(g_fork.heading) + dz * FacingZ(g_fork.heading)) / d;
    const float across = std::sqrt(std::max(0.0f, 1.0f - along * along));
    return std::min(12.6f / std::max(0.01f, along), 7.0f / std::max(0.01f, across)) + 10.5f;
  }
  for (const Prop& p : Cur().props)
    if (IsRide(p) && p.ride.man == f) {
      const int s = p.ride.state;
      return s == kFree || s == kGetOn || s == kGetOff || s == kPull || s == kDrag || s == kThrow || s == kHeave || s == kRideIn ? 0.0f : 13.0f;
    }
  return 0.0f;
}

namespace {

// A blow at a rider (HCTP: hit like any standing man, re_play_rules.md 10.9). 2011's own hit test may not reach him over
// the vehicle, so a strike near enough and facing him counts here, once. Off the forklift by 12091; off the others the
// object hit [G: HCTP plays the blow's own act].
// A grab too: HCTP lets one take the driver off the forklift, with the same act 12091 [C, 10.9]. 2011's own (220 and 234, it lands about 12 updates in, some
// 7 away) never got to him: the forklift holds a man 14 off [C tm12_ridf196_2, four tries]. In HCTP it is no hold but a blow without damage: he sits too high
// for one, and the one who grabbed plays his try to its end [C 10.9, 26 Dec]. On the bike 2011's grab reaches him by itself.
// Whether it reaches: HCTP's own test, a ball of 5 in front of the one who grabs, 15 up, in updates 12 and 13, against the driver's body. So from the sides
// and from behind, never over the fork.
bool GrabReachesDriver(uint8_t* base, uint32_t f, float x, float y, float z, float yaw, float floor) {
  // (the driver's body balls in the lift's frame - across, up, behind, radius: head, chest, hips, thighs, shins)
  constexpr float kDriver[][4] = {{1.0f, -21.8f, 4.4f, 1.7f}, {0.4f, -19.4f, 5.8f, 2.5f}, {0, -15.6f, 6.3f, 2.5f},     {1.4f, -14, 4.1f, 1.7f},
                                  {-1.6f, -14.2f, 4, 1.7f},   {2.7f, -13.7f, 1.4f, 1.7f}, {-2.8f, -14.2f, 1.3f, 1.7f}, {0, -11.8f, 0, 3.2f}};
  const float tall = std::clamp(RdF(base + f + 428), 0.85f, 1.15f);  // (his height factor [L: what 2011 scales his root motion by])
  const float gx = x + FacingX(yaw) * 9.0f * tall * tall, gz = z + FacingZ(yaw) * 9.0f * tall * tall;
  const float s = same::sin(g_fork.heading), c = same::cos(g_fork.heading);
  float gap = 1e9f;
  for (const auto& b : kDriver) {
    const float bx = g_fork.x + c * b[0] + s * b[2], bz = g_fork.z - s * b[0] + c * b[2];
    gap = std::min(gap, same::hypot(same::hypot(gx - bx, gz - bz), y - 15.0f - (floor + b[1])) - 5.0f - b[3]);
  }
  UpdateLogNote(fmt::format("ride: a grab at the forklift's driver from ({:.1f}, {:.1f}), the lift at ({:.1f}, {:.1f}) heading {:.2f}, height {:.3f}: {:.1f} {}", x, z,
                            g_fork.x, g_fork.z, g_fork.heading, tall, std::fabs(gap), gap < 0.0f ? "in, he comes off" : "short"));
  return gap < 0.0f;
}
struct Swing {
  uint32_t f = 0, act = 0;
  int t = 0;
  bool done = false;
  float x = 0, z = 0;  // (where he began it: the forklift moves him back as his body meets it - moving.cpp)
};
Swing g_swings[8];
const AtMatchStart g_fresh_swings([] { Fresh(g_swings); });

void RiderHits(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    Swing& w = g_swings[i];
    const FState& st = State(i);
    const bool grabs = st.f && g_fork.rider && st.f != g_fork.rider && !OurAct(base, st.f) && (st.act == 220 || st.act == 234);
    if (!st.f || !(grabs || (HitMask(st) & (1 | 8 | 16)))) {
      w = {};
      continue;
    }
    if (w.f != st.f || w.act != st.act) w = {st.f, st.act, 0, false, st.px, st.pz};
    if (++w.t < 10 || w.t > 26 || w.done) continue;
    const float yaw = RdF(base + st.f + 276);
    for (int k = 0; k < 8 && !w.done; ++k) {
      const uint32_t o = RoomChar(base, uint32_t(k));
      if (grabs && o != g_fork.rider) continue;
      // (at the forklift from the nearer of where he began it and where he is: a run brings him in, his body held off takes him back)
      const auto from = [&](float x, float z) { return same::hypot(RdF(base + o + 288) - x, RdF(base + o + 296) - z); };
      const bool began = o && o == g_fork.rider && from(w.x, w.z) < from(st.px, st.pz);
      const float sx = began ? w.x : st.px, sz = began ? w.z : st.pz;
      const float reach = o && o != st.f ? RiderReach(base, o, sx, sz) : 0.0f;
      if (reach <= 0.0f) continue;
      const float dx = RdF(base + o + 288) - sx, dz = RdF(base + o + 296) - sz, d = same::hypot(dx, dz);
      if (grabs) {  // (from where he began it as well: 2011's step carries his body ahead, and the balls push all of him back)
        if (w.t != 12 && w.t != 13) continue;
        if (!GrabReachesDriver(base, st.f, sx, st.py, sz, yaw, RdF(base + o + 292))) continue;
        w.done = true;
        UpdateLogNote(fmt::format("ride: fighter {} grabs the driver {} off the forklift ({:.1f} away, act {})", i, k, d, st.act));
        KnockOffForklift(ctx, base, o);
        break;
      }
      if (d > reach || d < 0.01f || std::fabs(RdF(base + o + 292) - st.py) > 6.0f) continue;
      if ((dx * FacingX(yaw) + dz * FacingZ(yaw)) / d < 0.5f) continue;
      w.done = true;
      UpdateLogNote(fmt::format("ride: fighter {} hits the rider {} ({:.1f} away, act {})", i, k, d, st.act));
      DealDamage(ctx, base, st.f, o, nullptr, "hit while riding");
      if (g_fork.rider == o) KnockOffForklift(ctx, base, o);
      else HitReact(ctx, base, o, {.key = kHitByObject}, "hit while riding");
    }
  }
}

}  // namespace

void UpdateRides(PPCContext& ctx, uint8_t* base) {
  RiderHits(ctx, base);
  for (Prop& p : Cur().props) {
    if (!IsRide(p)) continue;
    RestPlace(p);
    Ride& r = p.ride;
    r.braking = r.gaining = false;  // (UpdateBike's words for this update)
    if (r.man && r.state != kFree) {
      // (once for each of the game's updates: counted by our own, the ride fell 6 behind his act's clock over slow frames,
      // and the throw's act ran out first - the game stood him 115 away [C build 40 t40_grab u 3120-3202])
      for (int n = 0; n < Cur().steps; ++n) {
        if (r.man && r.state != kFree) IsBike(p) ? UpdateBike(ctx, base, p) : UpdateCart(ctx, base, p);
        UpdateFlying(ctx, base, r);
      }
      PutBikeExtras(ctx, base, p);
      if (IsBike(p)) BikeEffects(ctx, base, p);
      continue;
    }
    if (Cur().set_up_frames < 30) PutObject(ctx, base, p, r.x, r.y, r.z, r.heading);  // (the room just loaded or come back to)
    // (nobody stands in one that nobody has [ours: C build 34 t34_bsit, the COM in the middle of the bike])
    else if (RideWaits(p)) PutObject(ctx, base, p, r.x, r.y, r.z, r.heading);
    else if (!r.man && IsBike(p)) PushMen(base, r, 5.0f, 6.5f, true), PushMen(base, r, -5.0f, 6.5f, true);
    else if (!r.man) PushFromCart(base, r, 0.0f, true);
    for (int n = 0; n < Cur().steps; ++n) UpdateFlying(ctx, base, r);
    PutBikeExtras(ctx, base, p);
    if (IsBike(p)) BikeEffects(ctx, base, p);
  }
}

// -- Along through an open way (rideway.cpp) ----------------------------------------------------------------------
bool BikeCanLeave(const Prop& p) { return p.ride.state == kDrive && p.ride.t > 10 && !p.ride.victim && !p.ride.flying; }
void BikeLeft(PPCContext& ctx, uint8_t* base, Prop& p) { Loose(ctx, base, p, 0.0f, "through a way with him"); }
void BikeStands(PPCContext& ctx, uint8_t* base, Prop& p) { PutObject(ctx, base, p, p.ride.x, p.ride.y, p.ride.z, p.ride.heading); }
bool BikeSeat(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f) {
  Ride& r = p.ride;
  if (r.man || !StartAct(ctx, base, f, {.key = kBike, .end = End::Hold, .coll = Coll::Pass}, "rides the motorbike on")) return false;
  r.man = f, r.victim = 0, r.speed = 0, r.ridden = true, SetRide(r, kDrive);
  PutBike(ctx, base, p, kBike);
  PlaceFighter(base, f, r.x, r.y, r.z, r.heading);
  return true;
}

void RidesQuiet() {
  for (Prop& p : Cur().props)
    if (IsRide(p)) StopEngine(p.ride);
}

}  // namespace svr2011::hctp
