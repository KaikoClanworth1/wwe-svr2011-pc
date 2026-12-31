// Plaza B's motorbike (weapon 44) and two cars (101, 103): SYM's own driving (H 7; Operate__5CBike 0x37cc20,
// Operate__11CCarOperate 0x37e310). Not the core's bike: here the stick winds a wheel, and the way grows slowly.
// The man stands at the vehicle's own place, both play the same act; COM men don't ride.
// (Written, not built. SYM has no tyre marks: CBikeTire and CCarTire are the wheels, the bike's also its brake light.)
#include "sym/sym.h"

REX_EXTERN(sub_822E1B48);
REX_EXTERN(sub_822E35E8);
REX_EXTERN(sub_827FC298);

namespace svr2011::sym {

namespace {

constexpr int kStop = 0x80, kBack = 0x10, kGo = 0x40, kSpinButton = 0x20;  // (SYM's pad bits; 2011 has these four in the same places)
constexpr int kSettle = 4;   // (updates it stands in its riding act before it is steered, after another act: Roll)
constexpr float kPivot = 14.0f;  // it turns about a point that far behind its middle
// How near his body has to be to its middle. SYM: 15 for each, the search is the weapons' [C GetWeapon 0x2234b0]. The cars' 24 is ours and stays (Main,
// 28 Dec): of 27 times somebody stood beside a car in the played games, 21 would have done nothing at 15; the user, 24 Dec: people struggle to get on.
constexpr float kReachBike = 15.0f, kReachCar = 24.0f;

enum class Ride_ { Free, On, Drive, Spin, Off };
struct Vehicle {
  int id = 0, prop = -1;
  Ride_ state = Ride_::Free;
  uint32_t man = 0;
  float x = 0, y = 0, z = 0, yaw = 0, speed = 0, wheel = 0, rolled = 0;  // (rolled: the way, in turns of its wheels)
  float hx = 5, hz = 12;  // (its half width and length)
  float ox = 0, oz = 0;   // (the middle of its drawn body off its place, on its axes: the bike's lies 2.4 behind)
  int updates = 0, engine = -1;
  uint32_t key = 0;
  uint8_t spun = 0;       // (men this spin has hit)
  uint8_t tried = 0;      // (men whose grapple of now has had its one try at the rider)
  bool sits = false;      // (his body was at sit_x, sit_z from its middle in the last update)
  float sit_x = 0, sit_z = 0;
  int settle = 0;         // (updates until Roll has it: kSettle)
  bool pulled = false, brakes = false;
  struct Past { bool on = false; float x = 0, y = 0, z = 0, yaw = 0; };
  Past past[8] = {};           // (its last updates, the newest first)
  bool lamp = false;      // (a panel of the light is out)
  bool shaded = false;    // (its shadow lies where the next four say)
  float sx = 0, sy = 0, sz = 0, syaw = 0;
  bool told = false;      // (for the log only: TellMoves has written these three)
  float tx = 0, tz = 0, tyaw = 0;
  bool Bike() const { return id == 44; }
};
std::vector<Vehicle> g_cars;
size_t g_cars_room = size_t(-1);
float g_at[8][2] = {};      // (each man's place as his bones were set, at the start of this update)
uint8_t* g_base = nullptr;  // (the guest's memory, for SeatedInVehicle, which isn't handed it)

// (the acts; 1900 + k is the core's bike bank, 1910 + k SYM's cars)
uint32_t KeyFor(const Vehicle& v, int act) { return v.Bike() ? 12940u + uint32_t(act - 1900) : 13940u + uint32_t(act - 1910); }

void Bind() {
  if (g_cars_room == g_cur) return;
  for (Vehicle& v : g_cars) StopSe(v.engine);  // (left running in the room before: SYM's stage set-up stops all sound)
  g_cars_room = g_cur, g_cars.clear();
  for (const int id : {44, 101, 103}) {
    const int k = PropIndex(fmt::format("veh_{}", id));
    if (k < 0) continue;
    const Prop& p = Cur().props[size_t(k)];
    Vehicle v{.id = id, .prop = k, .x = p.x, .y = p.y, .z = p.z, .yaw = FighterYaw(p.ry)};
    if (p.box[1] > p.box[0]) {  // (has_box is off for these: room_data.cpp)
      const float a = (p.box[1] - p.box[0]) / 2, b = (p.box[5] - p.box[4]) / 2;
      v.hx = std::min(a, b), v.hz = std::max(a, b);  // (they all stand along an axis)
      const float dx = (p.box[0] + p.box[1]) / 2 - p.x, dz = (p.box[4] + p.box[5]) / 2 - p.z, c = same::cos(v.yaw), s = same::sin(v.yaw);
      v.ox = dx * c - dz * s, v.oz = dx * s + dz * c;
    }
    g_cars.push_back(v);
  }
  if (g_cars.empty()) return;
  size_t balls = 0;
  for (const auto& [id, list] : Here().vehicle_balls) balls += list.size();
  Say(fmt::format("{} vehicles to drive, {} hit balls", g_cars.size(), balls));
}

// The spin goes round and on: the bike lies over, sweeps about its front wheel and stands up again 10 aside, 12 on and 39 degrees turned. That is in
// the act's own track; here its body's way by the frame, in the bike's frame (aside, on, turn) for 1904 (left). 1905 is its mirror to within 1 and 4 degrees.
// The last two: how far it lies over (up to 57 degrees) and how high its floor point is then; for its balls only.
struct Swing { float frame, aside, on, turn, lean, up; };
constexpr Swing kSwing[] = {{0, 0, 0, 0, 0, 0},
                            {4, -0.1f, 2.4f, 0.14f, -0.26f, 0},
                            {12, -7.5f, 12.0f, -0.21f, 0.40f, 0},
                            {15, -8.0f, 16.7f, -0.73f, 0.69f, 0.4f},
                            {18, -6.8f, 21.2f, -1.33f, 0.82f, 0.8f},
                            {21, -2.9f, 25.7f, -1.91f, 0.78f, 1.3f},
                            {24, 1.2f, 28.2f, -2.41f, 0.90f, 1.5f},
                            {28, 6.7f, 26.6f, -3.06f, 1.00f, 1.4f},
                            {30, 8.6f, 25.1f, -3.35f, 0.99f, 1.3f},
                            {36, 11.7f, 20.7f, -4.10f, 0.75f, 0.9f},
                            {49, 9.7f, 11.6f, -5.39f, 0.16f, 0.2f},
                            {54, 9.9f, 12.5f, -5.60f, 0, 0}};
void SwungTo(Vehicle& v, float frame, float* lean = nullptr) {
  size_t k = 1;
  while (k + 1 < std::size(kSwing) && kSwing[k].frame < frame) ++k;
  const Swing &a = kSwing[k - 1], &b = kSwing[k];
  const float part = std::clamp((frame - a.frame) / (b.frame - a.frame), 0.0f, 1.0f), side = v.key == KeyFor(v, 1905) ? -1.0f : 1.0f;
  const float aside = side * (a.aside + part * (b.aside - a.aside)), on = a.on + part * (b.on - a.on);
  v.x += aside * same::cos(v.yaw) + on * FacingX(v.yaw), v.z += -aside * same::sin(v.yaw) + on * FacingZ(v.yaw);
  v.yaw = std::remainder(v.yaw + side * (a.turn + part * (b.turn - a.turn)), 2 * kPi);
  if (lean) *lean = side * (a.lean + part * (b.lean - a.lean)), v.y -= a.up + part * (b.up - a.up);
}
// It where its body is now: the spin's way, and the 4 degrees the bike is turned while it leans into a curve.
Vehicle Body(const uint8_t* base, const Vehicle& v) {
  Vehicle o = v;
  if (v.state == Ride_::Spin && v.man) SwungTo(o, RdF(base + v.man + 24) / 2);
  else if (v.state == Ride_::Drive && v.Bike() && (v.key == KeyFor(v, 1901) || v.key == KeyFor(v, 1902))) o.yaw += v.key == KeyFor(v, 1901) ? -0.073f : 0.073f;
  return o;
}

Area Shape(const Vehicle& v) {
  const float c = same::cos(v.yaw), s = same::sin(v.yaw);
  return {v.x + v.ox * c + v.oz * s, v.z - v.ox * s + v.oz * c, c, -s, v.hx, v.hz, v.y - (v.Bike() ? 9.0f : 14.0f), v.y};
}

// Placed; that stops its motion, so what it plays is started after it.
void PutIt(PPCContext& ctx, uint8_t* base, const Vehicle& v, uint32_t key = 0, uint32_t track = 1) {
  const bool plays = key && HasKey(ctx, base, key, 0, track);
  for (int rec : Cur().props[size_t(v.prop)].recs) {
    MoveRec(ctx, base, rec, v.x, v.y, v.z, 0, v.yaw, 0);
    if (plays) PlayRec(ctx, base, rec, key, 0, track);
  }
}
// Under way: its ride track at the frame its wheels have rolled to. SYM turns them in code, once in 21.363 on the way (CBikeTire 0x37db00,
// CCarTire 0x37e040: pi x way / 10.6814). The bike's own tracks have one even turn in them, frames 13 to 47 (1908, backwards: 4 to 31); the
// cars' get theirs from the converter, frames 1 to 37 (sym_acts.rolling; a set without it: they stand still).
// 2011 reads a key only in the update that stands on its very frame (sub_82394360), and eases to it from the pose before (sub_823C0CF8). So after
// another act frame 0, where all its bones have their place, must come by first (StandsFirst): asked for frame 13 at once, the bike kept the end of the
// spin, 10 aside, 12 on and half in the road, and came back from it over 50 updates (m11_bike138, update 597).
void Roll(PPCContext& ctx, uint8_t* base, const Vehicle& v) {
  const bool back = v.key == KeyFor(v, 1908) && v.Bike();
  const int from = !v.Bike() ? 1 : back ? 4 : 13, to = !v.Bike() ? 37 : back ? 31 : 47;
  if (!HasKey(ctx, base, v.key, 0, 1)) return PutIt(ctx, base, v);
  const float part = back ? 1.0f - v.rolled : v.rolled;
  for (int rec : Cur().props[size_t(v.prop)].recs) {
    MoveRec(ctx, base, rec, v.x, v.y, v.z, 0, v.yaw, 0);
    PlayRecFrom(ctx, base, rec, v.key, 0, 1, float(Ticks(from)) + part * float(Ticks(to - from)));
  }
}

// The bike's brake light (BreakOn 0x37dac0; CBikeTire's DrawShadow 0x37dd80, CTailLampZan 0x37d770): a red panel at its back in every update
// it brakes, added at half strength, and what is left of it for 7 more, 7/16 to 1/16. Eight models of the converter's, lamp_0 to lamp_7, made in the
// bike's own places: number k stands where the bike braked k updates ago. (A set without them: no light.)
void Lamp(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  if (!v.Bike()) return;
  std::shift_right(std::begin(v.past), std::end(v.past), 1);
  v.past[0] = {v.brakes, v.x, v.y, v.z, v.yaw};
  v.brakes = false;
  const bool any = std::any_of(std::begin(v.past), std::end(v.past), [](const Vehicle::Past& p) { return p.on; });
  if (!any && !v.lamp) return;
  if (any && !v.lamp) Say(fmt::format("vehicle {}: its brake light", v.id));
  v.lamp = any;
  for (int k = 0; k < 8; ++k)
    if (const int n = PropIndex(fmt::format("lamp_{}", k)); n >= 0) {
      const Vehicle::Past& p = v.past[k];
      for (int rec : Cur().props[size_t(n)].recs) MoveRec(ctx, base, rec, p.x, p.y + (p.on ? 0.0f : kGone), p.z, 0, p.yaw, 0);
    }
}

// Its shadow on the floor (CWeapon::DrawShadow 0x175f90; of all weapons only these three have one): the converter's flat dark picture, prop
// shade_<weapon>, 'blend=<weapon>:0' like the core's bike's. It lies where its body is. Looks only. (A set without it: no shadow)
void Shade(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  const int n = PropIndex(fmt::format("shade_{}", v.id));
  if (n < 0) return;
  const Vehicle o = Body(base, v);
  if (v.shaded && o.x == v.sx && o.y == v.sy && o.z == v.sz && o.yaw == v.syaw) return;
  if (!v.shaded) Say(fmt::format("vehicle {}: its shadow", v.id));
  v.shaded = true, v.sx = o.x, v.sy = o.y, v.sz = o.z, v.syaw = o.yaw;
  for (int rec : Cur().props[size_t(n)].recs) MoveRec(ctx, base, rec, o.x, o.y, o.z, 0, o.yaw, 0);
}

// How far his motion has him off his place, on the place's own axes: in 2011 the first bone's +16 / +24, eased from +160 to +64 (the blender,
// sub_82390150), in SYM +0x450 of his motion, from +0x460 to +0x470 (0x157f50). A new key starts from where it is in both (sub_82390990, 0x168074).
uint32_t RootBone(uint8_t* base, uint32_t f) {
  const auto ok = [](uint32_t p) { return p >= 0x10000u && p < 0xF0000000u; };
  const uint32_t motion = Rd32(base + f + 2596);
  if (!ok(motion) || Rd32(base + motion + 36) != f) return 0;
  const uint32_t bone = Rd32(base + motion + 32);
  return ok(bone) ? bone : 0;
}

// Both in the same act, the vehicle on its second track.
bool Both(PPCContext& ctx, uint8_t* base, Vehicle& v, int act, const char* why, End end = End::Hold) {
  const uint32_t key = KeyFor(v, act);
  if (OurAct(base, v.man) == key && RdF(base + v.man + 24) < LastTick(Frames(key, 40))) return true;
  // SYM keeps him drawn where he is as an act begins, and its first key eases him from there. On the vehicle his place stays and the offset with it (a car's
  // seat is 5.7 beside its middle: 5.7 to 5.7, nothing moves). As he gets on his place becomes the vehicle's at once and the offset what he then stands off it
  // (SetCharaPos 0x29aa70, from 0x22e6e8): so he goes over to the door in some 10 updates. 2011 clears the offset at an act's start (sub_82396250): he jumped
  // to the car's middle and slid out again, at every act in the car and as he got in [C m16p_bikeoff 3801, 3895, 4009, 4303].
  // (the bike's other acts take their offset at once, by the core's PlacedByAct; getting on, 12943 and 12946, is left out there for this [54a3492b])
  const uint32_t bone = RootBone(base, v.man);
  float x = 0, z = 0, hips[3];
  bool keep = bone != 0;
  if (keep && v.key && OurAct(base, v.man) == v.key) {
    x = RdF(base + bone + 16), z = RdF(base + bone + 24);
  } else if (keep && (keep = HipsOf(base, v.man, hips))) {
    const float dx = hips[0] - v.x, dz = hips[2] - v.z;
    x = dx * same::cos(v.yaw) - dz * same::sin(v.yaw), z = dx * same::sin(v.yaw) + dz * same::cos(v.yaw);
  }
  if (!StartAct(ctx, base, v.man, {.key = key, .end = end, .coll = Coll::Pass, .off_walls = end == End::Feet}, why)) return false;
  PlaceFighter(base, v.man, v.x, v.y, v.z, v.yaw);
  if (keep && std::isfinite(x + z) && same::hypot(x, z) < 60.0f) {
    for (uint32_t at : {16u, 160u}) WrF(base + bone + at, x), WrF(base + bone + at + 8, z);
    if (act == 1913 || act == 1903 || act == 1906) UpdateLogNote(fmt::format("vehicle {}: he goes over from ({:.1f} {:.1f}) beside it", v.id, x, z));
  }
  v.key = key;
  PutIt(ctx, base, v, key);
  return true;
}

void Sound(uint8_t* base, const Vehicle& v, int se) { PlaySe(base, se, 0, v.x, v.y, v.z, false); }

void Leave(PPCContext& ctx, uint8_t* base, Vehicle& v, const char* why) {
  PutIt(ctx, base, v, v.Bike() ? KeyFor(v, 1909) : 0, 0);  // (1909: the bike on its stand)
  Say(fmt::format("vehicle {}: free at ({:.1f} {:.1f}), {}", v.id, v.x, v.z, why));
  StopSe(v.engine);
  v.engine = -1, v.man = 0, v.speed = v.wheel = 0, v.state = Ride_::Free, v.pulled = v.sits = false;
}

// Its balls are pushed out of the room's walls. [G] A set without 'symballs': two of ours, at its front and its back
bool OutOfWalls(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  bool hit = false;
  const float rad = std::max(3.0f, v.hx), off = std::max(0.0f, v.hz - rad);
  // (with the disc's balls: those, as SYM pushes the vehicle out of the walls by them, ActionLink__14CWeaponReflect 0x177620)
  if (const auto it = Here().vehicle_balls.find(v.id); it != Here().vehicle_balls.end()) {
    for (const SolidBall& b : it->second) {
      const float bx = v.x + b.x * same::cos(v.yaw) + b.z * same::sin(v.yaw), bz = v.z - b.x * same::sin(v.yaw) + b.z * same::cos(v.yaw);
      float c[3] = {bx, v.y - std::max(-b.y, b.r) - 1.0f, bz};  // (clear of the floor: ours)
      if (StageSphere(ctx, base, c, b.r, 4) > 0) v.x += c[0] - bx, v.z += c[2] - bz, hit = true;
    }
    return hit;
  }
  for (const float o : {off, -off}) {
    const float bx = v.x + FacingX(v.yaw) * o, bz = v.z + FacingZ(v.yaw) * o;
    float c[3] = {bx, v.y - rad - 1.0f, bz};
    if (StageSphere(ctx, base, c, rad, 4) > 0) v.x += c[0] - bx, v.z += c[2] - bz, hit = true;
  }
  return hit;
}

// Two vehicles: SYM keeps them apart as any two things with balls (Han__8CReflect 0x2cc2c0, for every pair once an update): each pair of balls that
// overlap, in space, pushes both a tenth of the overlap, from place to place, and the next pair already sees them moved. The three are made by CGameSetup
// 0x13e204 with those balls and none of the bits that hold a thing still; a push at the one who drives takes his vehicle along (SetLocTrn 0x2cc0b8). So a
// parked one is shoved on and stays where it comes to stand; nothing is damaged. OURS: one that is being got on or off, or spins, plays a motion that a new
// place would stop, so it stays and the other goes the whole way. [G] A set without 'symballs': the two balls OutOfWalls has
bool Movable(const Vehicle& v) { return v.state == Ride_::Free || (v.state == Ride_::Drive && v.settle == 0); }

std::vector<SolidBall> BallsOf(const Vehicle& v) {
  if (const auto it = Here().vehicle_balls.find(v.id); it != Here().vehicle_balls.end()) return it->second;
  const float rad = std::max(3.0f, v.hx), off = std::max(0.0f, v.hz - rad);
  return {{0, -rad, off, rad}, {0, -rad, -off, rad}};
}

// Getting off beside a wall: until he is free of it (tick 80, a car 50) man and vehicle are one pair (JumpActDoukiWithWeapon 0x22961c SetSync), and what the
// walls push one of them by moves the other too (SetLocTrn__8CReflect 0x2cbfe0). So it slides away from the wall with him, and he doesn't end in its outline.
void GivesWay(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  if (OurAct(base, v.man) != v.key) return;
  const float dx = RdF(base + v.man + 288) - v.x, dz = RdF(base + v.man + 296) - v.z, by = same::hypot(dx, dz);
  if (!(by > 0.01f && by < 10.0f)) return;  // (further: not a wall's push but a new place)
  v.x += dx, v.z += dz;
  const float x = v.x, z = v.z;
  if (OutOfWalls(ctx, base, v)) MoveWhole(base, v.man, v.x - x, v.z - z);
  if (const float y = FloorUnder(ctx, base, v.x, v.y, v.z); !std::isnan(y) && std::fabs(y - v.y) < 3.0f) v.y = y;
  const bool plays = HasKey(ctx, base, v.key, 0, 1);
  for (int rec : Cur().props[size_t(v.prop)].recs) {  // (a new place stops its motion: on from where his is)
    MoveRec(ctx, base, rec, v.x, v.y, v.z, 0, v.yaw, 0);
    if (plays) PlayRecFrom(ctx, base, rec, v.key, 0, 1, RdF(base + v.man + 24));
  }
  UpdateLogNote(fmt::format("vehicle {} gives way with fighter {}, whom a wall holds off, by ({:.2f} {:.2f})", v.id, Slot(base, v.man), dx, dz));
}

struct Meet { int updates = 0; float most = 0; };
Meet g_meet[3];  // (for the log: 0 and 1, 0 and 2, 1 and 2)

void PartVehicles(PPCContext& ctx, uint8_t* base) {
  if (g_cars.size() > 3) return;
  for (size_t i = 0; i < g_cars.size(); ++i)
    for (size_t k = i + 1; k < g_cars.size(); ++k) {
      Vehicle &a = g_cars[i], &b = g_cars[k];
      if (same::hypot(a.x - b.x, a.z - b.z) > 100.0f) continue;
      const bool goes_a = Movable(a), goes_b = Movable(b);
      const Vehicle at_a = Body(base, a), at_b = Body(base, b);  // (where their balls are: the spin's way)
      const std::vector<SolidBall> of_a = BallsOf(a), of_b = BallsOf(b);
      const float ca = same::cos(at_a.yaw), sa = same::sin(at_a.yaw), cb = same::cos(at_b.yaw), sb = same::sin(at_b.yaw);
      const float ax = a.x, az = a.z, bx = b.x, bz = b.z;
      float most = 0;
      for (const SolidBall& p : of_a)
        for (const SolidBall& q : of_b) {
          const float x = at_b.x + b.x - bx + q.x * cb + q.z * sb - (at_a.x + a.x - ax + p.x * ca + p.z * sa);
          const float z = at_b.z + b.z - bz - q.x * sb + q.z * cb - (at_a.z + a.z - az - p.x * sa + p.z * ca);
          const float over = p.r + q.r - same::hypot(same::hypot(x, z), at_b.y + q.y - (at_a.y + p.y));
          const float wx = b.x - a.x, wz = b.z - a.z, d = same::hypot(wx, wz);
          if (over <= 0.0f || d < 0.01f) continue;
          most = std::max(most, over);
          const float by = over / 10;
          if (goes_a) a.x -= wx / d * (goes_b ? by : 2 * by), a.z -= wz / d * (goes_b ? by : 2 * by);
          if (goes_b) b.x += wx / d * (goes_a ? by : 2 * by), b.z += wz / d * (goes_a ? by : 2 * by);
        }
      Meet& m = g_meet[i + k - 1];
      if (most <= 0.0f) {
        if (m.updates) Say(fmt::format("vehicle {} and vehicle {}: apart after {} updates, {:.1f} deep at most, now at ({:.1f} {:.1f}) and ({:.1f} {:.1f})", a.id, b.id, m.updates, m.most, a.x, a.z, b.x, b.z));
        m = {};
        continue;
      }
      if (!m.updates++) Say(fmt::format("vehicle {} meets vehicle {}, {:.1f} deep, at ({:.1f} {:.1f}) and ({:.1f} {:.1f})", a.id, b.id, most, ax, az, bx, bz));
      m.most = std::max(m.most, most);
      for (Vehicle* v : {&a, &b}) {
        if (!Movable(*v)) continue;
        OutOfWalls(ctx, base, *v);
        if (v->state == Ride_::Free) PutIt(ctx, base, *v, v->Bike() ? KeyFor(*v, 1909) : 0, 0);  // (a driven one is placed by Roll, in this same update)
      }
    }
}

// The spin is over: it stands where its body came to, turned as that (Operate__5CBike 0x37d524 to 0x37d5e4 takes both from the body). The walls
// asked on the way there, 2 at a time, or it could come to stand behind one.
void SpunRound(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  Vehicle to = v;
  SwungTo(to, kSwing[std::size(kSwing) - 1].frame);
  const float dx = (to.x - v.x) / 8, dz = (to.z - v.z) / 8;
  v.yaw = to.yaw;
  bool hit = false;
  for (int k = 0; k < 8; ++k) v.x += dx, v.z += dz, hit |= OutOfWalls(ctx, base, v);
  Say(fmt::format("vehicle {}: the spin ends at ({:.1f} {:.1f}), turned {:.2f}{}", v.id, v.x, v.z, v.yaw, hit ? ", held by a wall" : ""));
}

// The wheel, the speed, then the way: half the speed forward, the turn about its pivot.
void Drive(PPCContext& ctx, uint8_t* base, Vehicle& v, const FState& st) {
  const uint32_t input = svr2011::FighterInput(v.man);
  const uint32_t stick = input ? Rd32(base + input + 56) : 8;  // (as on the screen: 2 left, 6 right)
  const uint32_t held = input ? Rd32(base + input + 52) : 0;  // (+52 stays set while a button is down)
  const int side = stick == 2 ? -1 : stick == 6 ? 1 : 0;
  if (side && v.Bike() && std::fabs(v.speed) < 0.1f && (held & kSpinButton)) {
    v.state = Ride_::Spin, v.updates = 0, v.spun = 0;
    if (Both(ctx, base, v, side < 0 ? 1904 : 1905, "spins the bike round")) {
      Sound(base, v, 107), Sound(base, v, 167);
      Say(fmt::format("vehicle {}: spins {}", v.id, side < 0 ? "left" : "right"));
      return;
    }
    v.state = Ride_::Drive;
  }
  if (side) v.wheel = std::clamp(v.wheel + float(side) * 0.04f * (v.Bike() ? 1.0f : v.speed), -1.0f, 1.0f);
  else v.wheel *= 0.97f;
  const float top = v.Bike() ? 2.0f : 1.0f;
  if (held & kGo) {
    if (!v.pulled && v.speed >= 0.0f && v.speed < 0.01f) Sound(base, v, v.Bike() ? 167 : 107), v.pulled = true;
    if (v.speed < top) v.speed += 0.01f;
  } else if (held & kBack) {
    v.speed = -0.4f, v.pulled = false;
  } else if (held & kStop) {
    if (v.speed > 0.9f && (st.pressed & kStop)) Sound(base, v, 203);
    v.speed *= 0.9f, v.pulled = false, v.brakes = true;
  } else {
    v.speed *= 0.99f;
    if (v.speed < 0.01f) v.pulled = false;
  }
  // (the curve is a sine of a sine: a car turns best at speed 1, the bike at its 2)
  const float bend = same::sin(kPi / 2 * same::sin(kPi / 2 * v.speed * (v.Bike() ? 0.5f : 1.0f)));
  float turn = 0.013f * v.wheel * bend;
  if (std::fabs(turn) < 0.01f) turn = 0.0f;
  const float x = v.x, z = v.z;
  v.x += FacingX(v.yaw) * 0.5f * v.speed - FacingX(v.yaw) * kPivot, v.z += FacingZ(v.yaw) * 0.5f * v.speed - FacingZ(v.yaw) * kPivot;
  v.yaw = std::remainder(v.yaw + turn, 2 * kPi);
  v.x += FacingX(v.yaw) * kPivot, v.z += FacingZ(v.yaw) * kPivot;
  v.rolled += ((v.x - x) * FacingX(v.yaw) + (v.z - z) * FacingZ(v.yaw)) / 21.3628f;
  v.rolled -= std::floor(v.rolled);
  const bool hit = OutOfWalls(ctx, base, v);
  if (hit && same::hypot(v.x - x, v.z - z) < 0.1f) v.speed = 0.0f;
  if (const float y = FloorUnder(ctx, base, v.x, v.y, v.z); !std::isnan(y) && std::fabs(y - v.y) < 3.0f) v.y = y;
  int act = v.Bike() ? 1900 : 1910;
  if (side) act += side < 0 ? 1 : 2;
  else if (v.Bike() && v.speed < -0.2f) act = 1908;
  Both(ctx, base, v, act, "drives");
}

void StandsFirst(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  if (Both(ctx, base, v, v.Bike() ? 1900 : 1910, "drives")) v.settle = kSettle;
}

// What a standing man does when the spin hits him: SYM's own choice for any blow (GetYarareAction 0x162040), by where the rider's hips are from his, against
// the way he faces. In front (45 degrees) 300, one time in 16 or when he is in it already 330; beside him 391 / 390; behind him 370. They are staggers: he
// stays on his feet. By the ball of his that is touched ('part', -1 unknown): 10 to 12 (left knee and shin, right thigh) 410, 13 (right knee) 411 from any side,
// 2 and 3 (hips, left upper arm) 400 from the front; no 410 / 411 for a runner. A runner from the front 350, on balls 10 to 14 420: he goes down; ours are
// 2011's own for a runner (RunnerAct). Harder, 330 and 380, when the rider's last blow of all was a weapon's swing (HeavyBlows).
bool g_heavy[8];  // (was the last blow of his that had a record a weapon's swing?)
const AtMatchStart g_fresh_heavy([] { std::fill(std::begin(g_heavy), std::end(g_heavy), false); });

// SYM's records say of each blow whether it staggers more (byte 2, bit 3 of tblDefAtk 0x388d70): of every weapon's swing, 15110 to 15281, whose numbers are
// 2011's too. (Of dives and some strikes from 3003 to 3772 as well: whether 2011's of these numbers are the same moves isn't known, so not those.)
// 2011 keeps the act of a record in its first half word (+2176), the amounts at +2180.
void HeavyBlows(uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || !(Rd32(base + f + 2180) & ~0xFFFu)) continue;
    const uint32_t act = Rd32(base + f + 2176) >> 16 & 0x7FFF;
    g_heavy[i] = act >= 15110 && act <= 15281;
  }
}

// How far the vehicles have pushed a man since his blow began: his place stands that much further off than it would.
struct Held {
  uint32_t act = 0;
  float by = 0;
};
Held g_held[8];
const AtMatchStart g_fresh_held([] { std::fill(std::begin(g_held), std::end(g_held), Held{}); });

// A man and a vehicle: SYM knows no outline and no nearest side. Each of his six balls against each of the vehicle's, once an update; a pair that overlaps, in
// space, moves both by a tenth of the overlap, along the line from place to place, and the next pair finds them moved (Han__8CReflect 0x2cc2c0). So a man who
// walks against a car gets 1 to 2 further in than one who stands (he: 3.4 off its side, 6.6 off its ends), is let out again little by little, and shoves the car on, which stays where it comes to
// stand: nothing holds a parked one (SetCharHan 0x2cc1f0). One who is held or in a move takes the other along (SetLocTrn 0x2cbfe0). Nobody goes through a wall for it.
// (Until 27 Dec he was set 3 off the whole outline at once, through the side nearest to him: his place alone, a foot of his up to 8 in the bonnet
// [C m18_bikeonoff 9020], and at a corner he could go from the front to the side in one update [9023, with the test aid that holds him on his spot].)
bool BoneAt(const uint8_t* base, uint32_t f, uint32_t n, float* c);
// (in a move, a fall or a throw, and lying)
bool ByHips(const FState& st) { return st.paired || Lying(st.pose) || st.pose == Pose::GettingUp || st.pose == Pose::Fall || st.pose == Pose::Hit; }
constexpr float kToe = -0.8f;
int BallsOnMan(uint8_t* base, uint32_t f, const FState& st, SolidBall* o) {  // (ActionLink__8CReflect 0x2cb4b0)
  float hips[3], c[3];
  if (!HipsOf(base, f, hips)) return 0;
  const int i = Slot(base, f);
  const float mx = RdF(base + f + 288) - g_at[i][0], mz = RdF(base + f + 296) - g_at[i][1], floor = RdF(base + f + 292);  // (what moved him since his bones were set)
  const bool walks = st.pose == Pose::Walk, runs = st.pose == Pose::Run || st.pose == Pose::WhipRun;
  const float foot = walks ? 4.0f : 3.0f;
  int n = 0;
  o[n++] = {hips[0], ByHips(st) ? std::min(floor - foot, hips[1]) : floor - foot, hips[2], foot};  // (under his hips, on the floor; at their height when he isn't on his feet)
  o[n++] = {hips[0], hips[1], hips[2], 2.5f};
  const auto on = [&](uint32_t bone, float along, float r) {
    if (!BoneAt(base, f, bone, c)) return;
    const uint32_t m = Rd32(base + f + 112 + 4 * bone);
    const float x = c[0] + along * RdF(base + m) + mx, y = c[1] + along * RdF(base + m + 4), z = c[2] + along * RdF(base + m + 8) + mz;
    if (same::hypot(x - hips[0], z - hips[2]) < 25.0f) o[n++] = {x, y, z, r};
  };
  on(4, 0, 2.5f), on(2, 0, 2.3f);
  if (!walks && !runs) on(16, kToe, 2.0f), on(20, kToe, 2.0f);
  return n;
}

// OUR DEVIATION FROM SYM (Main, 27 Dec: nobody may get through a car or the bike; kOurStop = false: SYM's push alone): SYM has no limit but the soft push (Han adds it up, SetLocTrn 0x2cbfe0 moves, the walls come
// last). That holds its own runner, 0.75 an update, off a car and off a bike that can give way; through a bike held by a wall he gets [worked out]. So here nobody
// comes further in than kDeep past the outline of its drawn body, on the side he came from: his hips, where they were off the vehicle when he was last outside, and where they are.
// He may slide along that side. What a wall keeps him from, the vehicle goes. Who stands in it without having come from outside (knocked off it, landed on it)
// is let out by the push alone; and not while it spins, when it goes over whom it hits.
constexpr bool kOurStop = true;
constexpr float kDeep = 2.5f;  // (Main's number)
constexpr float kPlaced = 30.0f;  // (further than kPlaced in one update: he was put somewhere)
struct Side { bool known = false; float x = 0, z = 0; };
Side g_sides[3][8];
const AtMatchStart g_fresh_sides([] {
  for (auto& of : g_sides) std::fill(std::begin(of), std::end(of), Side{});
});
bool InBox(float x, float z, float hx, float hz) { return std::fabs(x) < hx - 0.001f && std::fabs(z) < hz - 0.001f; }
// From (ax, az), outside, to (x, z), on the vehicle's axes: does he come in? Then he stays at the side he would come in by.
bool StopAt(float ax, float az, float hx, float hz, float* x, float* z) {
  const float dx = *x - ax, dz = *z - az;
  float in = 0.0f, out = 1.0f;
  int by = 0;  // (1: a long side, 2: an end)
  for (int k = 0; k < 2; ++k) {
    const float a = k ? az : ax, d = k ? dz : dx, h = k ? hz : hx;
    if (std::fabs(d) < 1e-6f) {
      if (std::fabs(a) >= h - 0.001f) return false;
      continue;
    }
    const float t0 = ((d > 0 ? -h : h) - a) / d, t1 = ((d > 0 ? h : -h) - a) / d;
    if (std::fabs(a) >= h - 0.001f && t0 >= in - 0.01f) in = std::max(in, t0), by = k + 1;
    out = std::min(out, t1);
  }
  if (!by || in > out - 1e-5f) return false;
  if (by == 1) *x = std::copysign(hx, ax);
  else *z = std::copysign(hz, az);
  return true;
}

struct Shoves { int updates = 0, apart = 0, pairs = 0; float deep = 0, most = 0, step = 0, x = 0, z = 0; };
Shoves g_shoves[3][8];  // (for the log)

void ManAndVehicle(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  const size_t nth = size_t(&v - g_cars.data());
  const std::vector<SolidBall> balls = BallsOf(v);
  for (Shoves& n : g_shoves[std::min<size_t>(nth, 2)]) n.pairs = 0;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || f == v.man || OurAct(base, f) || OnTrain(f)) continue;
    const uint32_t o = Rd32(base + f + 96);
    const bool pair = Slot(base, o) >= 0 && o != f && Rd32(base + o + 96) == f;
    if (pair && (o == v.man || OurAct(base, o))) continue;
    const FState& st = State(i);
    SolidBall his[6];
    const int count = BallsOnMan(base, f, st, his);
    if (!count) continue;
    float lean = 0;
    Vehicle at = Body(base, v);
    if (v.state == Ride_::Spin) at = v, SwungTo(at, RdF(base + v.man + 24) / 2, &lean);
    const float c = same::cos(at.yaw), s = same::sin(at.yaw), cl = same::cos(lean), sl = same::sin(lean);
    // (the line: from his place. A throw or a fall leaves that behind here, up to 30: from his hips then, as furniture.cpp)
    const bool by_hips = ByHips(st);
    const float px = by_hips ? his[0].x : RdF(base + f + 288), pz = by_hips ? his[0].z : RdF(base + f + 296);
    const bool goes = !StaysPut(st), it_goes = Movable(v);
    float mx = 0, mz = 0, vx = 0, vz = 0, deep = 0;
    int pairs = 0;
    for (int k = 0; k < count; ++k)
      for (const SolidBall& b : balls) {
        const float side = b.x * cl - b.y * sl, x = at.x + side * c + b.z * s + vx, y = at.y + b.x * sl + b.y * cl, z = at.z - side * s + b.z * c + vz;
        const float over = b.r + his[k].r - same::hypot(same::hypot(his[k].x + mx - x, his[k].z + mz - z), his[k].y - y);
        const float wx = px + mx - (v.x + vx), wz = pz + mz - (v.z + vz), d = same::hypot(wx, wz);
        if (!(over > 0.0f) || d < 0.01f) continue;  // (on its very place: no way of his own; who holds him has one)
        deep = std::max(deep, over), ++pairs;
        if (goes) mx += wx / d * over / 10, mz += wz / d * over / 10;
        if (it_goes) vx -= wx / d * over / 10, vz -= wz / d * over / 10;
      }
    Shoves& n = g_shoves[std::min<size_t>(nth, 2)][i];
    if (deep <= 0.0f) {
      if (n.updates && ++n.apart >= 30) {
        Say(fmt::format("vehicle {} and fighter {}: apart after {} updates, {:.1f} deep at most, he went {:.2f} an update at most, it {:.1f} in all", v.id, i, n.updates, n.most, n.step,
                        same::hypot(v.x - n.x, v.z - n.z)));
        n = {};
      }
      continue;
    }
    if (!n.updates++) n.x = v.x, n.z = v.z, Say(fmt::format("vehicle {} meets fighter {}, {:.1f} deep, he at ({:.1f} {:.1f}), it at ({:.1f} {:.1f})", v.id, i, deep, px, pz, v.x, v.z));
    n.apart = 0, n.pairs = pairs, n.deep = deep, n.most = std::max(n.most, deep);
    if (goes) {
      const float t = std::min(UpToWalls(ctx, base, f, mx, mz), pair ? UpToWalls(ctx, base, o, mx, mz) : 1.0f), step = t * same::hypot(mx, mz);
      if (t < 1.0f) UpdateLogNote(fmt::format("a wall stops vehicle {} from pushing fighter {}: {:.2f} of ({:.2f} {:.2f})", v.id, i, t, mx, mz));
      if (step > 0.0f) {
        if (pair) PushWhole(base, f, mx * t, mz * t);
        else MoveMan(base, f, RdF(base + f + 288) + mx * t, RdF(base + f + 296) + mz * t);
        if (st.pose == Pose::Strike || st.pose == Pose::RunStrike || st.pose == Pose::WeaponStrike) g_held[i].by += step;
        n.step = std::max(n.step, step);
      }
    }
    if (vx == 0.0f && vz == 0.0f) continue;
    v.x += vx, v.z += vz;
    OutOfWalls(ctx, base, v);
    if (v.state == Ride_::Free) PutIt(ctx, base, v, v.Bike() ? KeyFor(v, 1909) : 0, 0);  // (a driven one is placed by Roll, in this same update)
  }
}

void NobodyThrough(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  if (!kOurStop) return;
  const size_t nth = std::min<size_t>(size_t(&v - g_cars.data()), 2);
  const float hx = std::max(1.0f, v.hx - kDeep), hz = std::max(1.0f, v.hz - kDeep), top = v.y - (v.Bike() ? 9.0f : 14.0f);
  for (int i = 0; i < 8; ++i) {
    Side& from = g_sides[nth][i];
    const uint32_t f = Man(base, i), o = f ? Rd32(base + f + 96) : 0;
    float hips[3];
    if (!f || f == v.man || OurAct(base, f) || OnTrain(f) || v.state == Ride_::Spin || Cur().set_up_frames < 5 || !HipsOf(base, f, hips)) {
      from.known = false;
      continue;
    }
    const FState& st = State(i);
    const auto off = [&](float* x, float* z) {
      const float dx = hips[0] - v.x, dz = hips[2] - v.z, c = same::cos(v.yaw), s = same::sin(v.yaw);
      *x = dx * c - dz * s - v.ox, *z = dx * s + dz * c - v.oz;  // (from the middle of its drawn body)
    };
    float x, z;
    off(&x, &z);
    const bool over = (ByHips(st) ? hips[1] + 3.0f : RdF(base + f + 292)) <= top + 1.0f, placed = from.known && same::hypot(x - from.x, z - from.z) > kPlaced;
    if (over || placed) {
      from = {!InBox(x, z, hx, hz), x, z};
      continue;
    }
    if (float tx = x, tz = z; from.known && StopAt(from.x, from.z, hx, hz, &tx, &tz)) {
      const float ex = tx - x, ez = tz - z, c = same::cos(v.yaw), s = same::sin(v.yaw), wx = ex * c + ez * s, wz = -ex * s + ez * c;
      const bool pair = Slot(base, o) >= 0 && o != f && Rd32(base + o + 96) == f;
      const float t = StaysPut(st) || (pair && OurAct(base, o)) ? 0.0f : std::min(UpToWalls(ctx, base, f, wx, wz), pair ? UpToWalls(ctx, base, o, wx, wz) : 1.0f);
      if (t > 0.0f) {
        if (pair) PushWhole(base, f, wx * t, wz * t);
        else MoveMan(base, f, RdF(base + f + 288) + wx * t, RdF(base + f + 296) + wz * t);
      }
      if (t < 1.0f && Movable(v)) {
        v.x -= wx * (1 - t), v.z -= wz * (1 - t);
        OutOfWalls(ctx, base, v);
        if (v.state == Ride_::Free) PutIt(ctx, base, v, v.Bike() ? KeyFor(v, 1909) : 0, 0);
      }
      UpdateLogNote(fmt::format("vehicle {} lets fighter {} no further in: he back by ({:.2f} {:.2f}), it by ({:.2f} {:.2f})", v.id, i, wx * t, wz * t, -wx * (1 - t), -wz * (1 - t)));
      if (HipsOf(base, f, hips)) off(&x, &z);
    }
    if (!InBox(x, z, hx, hz)) from = {true, x, z};
  }
}

// For the log, once both are where this update leaves them: each man it touched, and how far his middle is off its outline (below 0: in it).
void TellTouches(uint8_t* base, const Vehicle& v) {
  const size_t nth = std::min<size_t>(size_t(&v - g_cars.data()), 2);
  for (int i = 0; i < 8; ++i) {
    const Shoves& n = g_shoves[nth][i];
    const uint32_t f = n.pairs ? Man(base, i) : 0;
    float hips[3];
    if (!f || !HipsOf(base, f, hips)) continue;
    const float dx = hips[0] - v.x, dz = hips[2] - v.z, c = same::cos(v.yaw), s = same::sin(v.yaw), x = dx * c - dz * s, z = dx * s + dz * c;
    UpdateLogNote(fmt::format("vehicle {} at ({:.2f} {:.2f}) yaw {:.3f}, fighter {} {:.2f} deep, {} balls, his middle ({:.2f} {:.2f}) on its axes, {:.2f} off its outline", v.id, v.x, v.z, v.yaw, i, n.deep,
                              n.pairs, x, z, std::max(std::fabs(x - v.ox) - v.hx, std::fabs(z - v.oz) - v.hz)));
  }
}

// For the log, at the end of the update: where each vehicle stands that has moved since its last such line, or that touches another one, moved or not.
void TellMoves() {
  if (!UpdateLogOn()) return;
  for (size_t n = 0; n < g_cars.size(); ++n) {
    Vehicle& v = g_cars[n];
    bool meets = false;
    for (size_t k = 0; k < g_cars.size() && g_cars.size() <= 3; ++k) meets |= k != n && g_meet[n + k - 1].updates > 0;
    if (v.told && !meets && v.x == v.tx && v.z == v.tz && v.yaw == v.tyaw) continue;
    if (!v.told) v.tx = v.x, v.tz = v.z;
    UpdateLogNote(fmt::format("vehicle {} at ({:.2f} {:.2f}) yaw {:.3f}, moved ({:.2f} {:.2f}), {}{}", v.id, v.x, v.z, v.yaw, v.x - v.tx, v.z - v.tz, v.state == Ride_::Free ? "free" : "ridden",
                              meets ? ", touches a vehicle" : ""));
    v.told = true, v.tx = v.x, v.tz = v.z, v.tyaw = v.yaw;
  }
}

uint32_t BlowAct(uint8_t* base, const float* a, const float* b, uint32_t f, int part, bool runs, bool heavy) {  // (from a, at him in b)
  if (!runs && part >= 10 && part <= 13) return part == 13 ? 411 : 410;
  const float rel = std::remainder(YawToward(a[0] - b[0], a[2] - b[2]) - RdF(base + f + 276), 2 * kPi);
  if (std::fabs(rel) <= kPi / 4) {
    if (runs) return part >= 10 ? 420 : 350;
    // (staggering already, 300, he plays 330 only for the second blow of a combo (+0x222), which no rider has: ExAction 0x1563f0 clears it at each act)
    if (heavy || ReactsWith(base, f) == 330) return 330;
    if (part == 2 || part == 3) return 400;
    return (RoomRand() & 15) == 0 ? 330 : 300;
  }
  return std::fabs(rel) >= 2.301f ? (heavy ? 380 : 370) : rel > 0 ? 391 : 390;  // (1500 of 4096)
}
uint32_t SpinAct(uint8_t* base, const Vehicle& v, uint32_t f, int part, bool runs) {
  float a[3] = {v.x, v.y, v.z}, b[3] = {RdF(base + f + 288), 0, RdF(base + f + 296)};
  HipsOf(base, v.man, a), HipsOf(base, f, b);
  const int by = Slot(base, v.man);
  return BlowAct(base, a, b, f, part, runs, by >= 0 && by < 8 && g_heavy[by]);
}

// 2011's act for a runner who is hit from the front, by the ball as 2011 has it (sub_82232A10 from 82233550: 0 the head, 1 and 2 the body, else 1373).
uint32_t RunnerAct(int part) { return part == 0 ? 1370 : part == 1 || part == 2 ? (RoomRand() & 1 ? 1374 : 1372) : 1373; }

// What the spin takes: it has no record of its own, so what the rider's last attack of all took, on the one part that is touched (SetDamage 0x1632e0;
// re_sym_vs_hctp.md 3). A rider who hasn't struck yet takes nothing.
uint32_t SpinTakes(PPCContext& ctx, uint8_t* base, const Vehicle& v, uint32_t f, int part) {
  const uint32_t last = LastAttackOf(base, v.man);
  if (part < 0 || !last) return 0;
  Damage d{};
  uint32_t* const side = part == 0 ? &d.head : part < 3 ? &d.body : part < 9 ? &d.arms : &d.legs;
  *side = last >> (27 - 5 * (part == 0 ? 0 : part < 3 ? 1 : part < 9 ? 2 : 3)) & 31;
  if (*side) DealDamage(ctx, base, v.man, f, &d, "the spinning bike");
  return *side;
}

// The ball of his body that the spinning bike touches first, SYM's order (Collison__13objCubeSphere 0x12e6a0: the bike's balls one after the other, against
// his 15, 0 to 14); -1: none. His are SYM's own (the tables of 0x15f480: which bone, how far along it, how big); the bones have the same numbers in 2011
// (LimbLogFields), but 1 stands at his feet there, so his hips are his body's place, and his chest [G] lies between them and the head.
struct Ball { float x = 0, y = 0, z = 0, r = 0; };
bool BoneAt(const uint8_t* base, uint32_t f, uint32_t n, float* c) {
  const uint32_t m = Rd32(base + f + 112 + 4 * n);
  if (m < 0x10000u || m >= 0xF0000000u) return false;
  for (uint32_t k = 0; k < 3; ++k) c[k] = RdF(base + m + 48 + 4 * k);
  return std::isfinite(c[0] + c[1] + c[2]);
}
// The hips of the one who drives: his body's place stands at the vehicle's, but the car's seat is 5.7 beside it [m15_cargrapple], so between his thighs.
bool SeatedHips(const uint8_t* base, uint32_t f, float* c) {
  float a[3], b[3];
  if (!BoneAt(base, f, 13, a) || !BoneAt(base, f, 17, b)) return false;
  for (int k = 0; k < 3; ++k) c[k] = (a[k] + b[k]) / 2;
  return true;
}
bool BodyBalls(uint8_t* base, uint32_t f, bool seated, Ball* his) {
  const auto bone = [&](uint32_t n, float* c) { return BoneAt(base, f, n, c); };
  float hips[3], head[3];
  if (!(seated ? SeatedHips(base, f, hips) : HipsOf(base, f, hips)) || !bone(4, head)) return false;
  his[0] = {head[0], head[1] - 1.0f, head[2], 1.7f};
  his[1] = {(hips[0] + head[0]) / 2, (hips[1] + head[1]) / 2, (hips[2] + head[2]) / 2, 2.5f};
  his[2] = {hips[0], hips[1], hips[2], 2.5f};
  struct Limb { int slot; uint32_t from, to; float along, r; };
  constexpr Limb kLimbs[] = {{3, 6, 7, 1.0f, 1.2f},    {4, 7, 8, 0, 1.2f},    {5, 7, 8, 2.0f, 1.2f},    {6, 10, 11, 1.0f, 1.2f},  {7, 11, 12, 0, 1.2f},   {8, 11, 12, 2.0f, 1.2f},
                             {9, 13, 14, 1.7f, 1.7f},  {10, 14, 15, 0, 1.7f}, {11, 14, 15, 2.7f, 1.7f}, {12, 17, 18, 1.7f, 1.7f}, {13, 18, 19, 0, 1.7f},  {14, 18, 19, 2.7f, 1.7f}};
  for (const Limb& l : kLimbs) {
    float a[3], b[3];
    if (!bone(l.from, a) || !bone(l.to, b)) continue;
    const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], part = l.along / std::max(0.1f, same::hypot(same::hypot(dx, dz), dy));
    his[l.slot] = {a[0] + dx * part, a[1] + dy * part, a[2] + dz * part, l.r};
  }
  return true;
}
int Touched(uint8_t* base, const Vehicle& v, const std::vector<SolidBall>& balls, uint32_t f) {
  Ball his[15];
  if (!BodyBalls(base, f, false, his)) return -1;
  Vehicle o = v;
  float lean = 0;
  SwungTo(o, RdF(base + v.man + 24) / 2, &lean);
  const float c = same::cos(o.yaw), s = same::sin(o.yaw), cl = same::cos(lean), sl = same::sin(lean);
  for (const SolidBall& b : balls) {
    const float side = b.x * cl - b.y * sl, x = o.x + side * c + b.z * s, y = o.y + b.x * sl + b.y * cl, z = o.z - side * s + b.z * c;
    for (int k = 0; k < 15; ++k)
      if (his[k].r > 0 && same::hypot(same::hypot(his[k].x - x, his[k].z - z), his[k].y - y) < b.r + his[k].r) return k;
  }
  return -1;
}

bool Strikes(const uint8_t* base, const Vehicle& v) {  // (its live frames, on the disc)
  const float t = RdF(base + v.man + 24);
  return t >= float(Ticks(12)) && t <= float(Ticks(48));
}

void SpinHits(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  const float t = RdF(base + v.man + 24);
  if (!Strikes(base, v)) return;
  const auto it = Here().vehicle_balls.find(v.id);
  const bool balls = it != Here().vehicle_balls.end();
  const Area a = Shape(Body(base, v));  // [G] (a set without 'symballs': its body as it lies in this frame, and his foot ball)
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || f == v.man || (v.spun >> i & 1) || OurAct(base, f) || State(i).paired || Lying(State(i).pose)) continue;
    const int part = balls ? Touched(base, v, it->second, f) : -1;
    if (balls ? part < 0 : !a.Has(RdF(base + f + 288), RdF(base + f + 296), 3.0f) || std::fabs(RdF(base + f + 292) - v.y) > 8.0f) continue;
    v.spun |= uint8_t(1 << i);
    const Pose pose = State(i).pose;
    const uint32_t act = SpinAct(base, v, f, part, pose == Pose::Run || pose == Pose::WhipRun);
    const uint32_t took = SpinTakes(ctx, base, v, f, part);
    const bool down = act == 350 || act == 420;
    const HitAct plays = React(ctx, base, f, down ? RunnerAct(part) : act, 0, act == 300 || act == 370 ? 2 : 0);  // (2011's for the body)
    Say(fmt::format("vehicle {}: the spin hits fighter {} at frame {:.0f}{}: act {} (SYM's {}), {} damage", v.id, i, t / 2, balls ? fmt::format(" on ball {}", part) : "", plays.act, act, took));
  }
}

// The ball of the car's driver that a grapple touches, as SYM tests it (ActionLink__10CCharAtari 0x15f7c0, the tables from 0x387fa0); -1: none. The standing try,
// 220, has one ball of its own, 7 ahead of his place and 15 up, 5 big; the running one, 53, those of his elbows and hands, 1.5. So the driver is reached from
// his own side; from the other side only by a man who walks against the car, whom the soft push lets further in (ManAndVehicle); over the bonnet and from
// behind never.
int TryTouches(uint8_t* base, const Vehicle& v, uint32_t f, uint32_t act) {
  Ball his[15], tries[4];
  if (!BodyBalls(base, v.man, true, his)) return -1;
  const float yaw = RdF(base + f + 276), dx = FacingX(yaw), dz = FacingZ(yaw);
  int n = 0;
  if (act == 220) {
    tries[n++] = {RdF(base + f + 288) + dx * 7.0f, RdF(base + f + 292) - 15.0f, RdF(base + f + 296) + dz * 7.0f, 5.0f};
  } else {
    for (const uint32_t b : {7u, 8u, 11u, 12u})
      if (float c[3]; BoneAt(base, f, b, c)) tries[n++] = {c[0], c[1], c[2], 1.5f};
  }
  for (int t = 0; t < n; ++t)
    for (int k = 0; k < 15; ++k)
      if (his[k].r > 0 && same::hypot(same::hypot(his[k].x - tries[t].x, his[k].z - tries[t].z), his[k].y - tries[t].y) < tries[t].r + his[k].r) return k;
  return -1;
}

// A grapple at the one who drives. SYM has no test for riding, but it has one for his height. The standing try, 220 (Nage 0x15fdf0): nobody is taken whose lower
// foot is more than 4 off the other's floor (0x1610dc), and the try goes on as a blow (Ateta 0x163b60) with a record of its own that is all 0 (GetDefAtk
// 0x17ef54). On the bike his feet are 3.4 up: he is taken. In the car they are 5.5 up: no hold, from no side; he plays the stagger any blow gives him, without
// damage, the car is free, and who grabbed plays his try to its end. (He doesn't count as in the air, Kuutyuu 0x16bb40: gravity sets his ground bit in each
// update, and the hits are tested before CReflectControl clears it.) The running try, 53 (DashNage 0x161650), asks for his hips instead, no more than 3 off
// the other's (0x16173c), 45 degrees to either side: it does take him out of the car. It never is a blow.
// 2011's own starts of the two, sub_822E35E8 and sub_822E1B48, both ask for the foot, so for the running one his feet stand on the floor for the question.
// The game calls them when the try touches somebody [asm: sub_82231CD0], but a man stands too far from the seat for that. So here, in the try's live
// updates (sub_827FC298), once a try. Not reversed: he who rides can't. -> why the vehicle is free now, null: he drives on
const char* Grappled(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i), bit = 1u << i;
    const uint32_t act = f ? Rd32(base + f + 212) & 0x7FFF : 0;
    if (!f || f == v.man || (act != 220 && act != 53) || OurAct(base, f)) {
      v.tried &= uint8_t(~bit);
      continue;
    }
    if (v.tried & bit || State(i).paired || Rd32(base + f + 96)) continue;
    float at[3] = {RdF(base + f + 288), 0, RdF(base + f + 296)};
    HipsOf(base, f, at);
    const float x = at[0], z = at[2], dx = v.x - x, dz = v.z - z, d = std::max(0.01f, same::hypot(dx, dz)), yaw = RdF(base + f + 276);
    const bool near_it = d <= VehicleReach(base, v.man, x, z) && std::fabs(RdF(base + f + 292) - v.y) <= 6.0f;
    if (v.Bike() ? !near_it || (dx * FacingX(yaw) + dz * FacingZ(yaw)) / d < 0.5f : v.state != Ride_::Drive || d > 60.0f) continue;
    const auto saved = ctx;
    ctx.r3.u64 = 0, ctx.r4.u64 = f;
    sub_827FC298(ctx, base);
    const bool live = ctx.r3.u32 != 0;
    ctx = saved;
    if (!live) continue;
    const int who = Slot(base, v.man);
    if (!v.Bike()) {
      const int part = TryTouches(base, v, f, act);
      float seat[3] = {v.x, v.y, v.z};
      SeatedHips(base, v.man, seat);
      if (act == 220) {
        v.tried |= uint8_t(bit);
        Say(fmt::format("vehicle {}: fighter {} grabs at the driver {} from ({:.1f} {:.1f}): {}", v.id, i, who, RdF(base + f + 288), RdF(base + f + 296),
                        part < 0 ? "too far" : fmt::format("touches ball {}, no hold in a car", part)));
        if (part < 0) continue;
        const uint32_t hit = BlowAct(base, at, seat, v.man, part, false, false);
        const HitAct plays = React(ctx, base, v.man, hit, 0, hit == 300 || hit == 370 ? 2 : 0);
        Say(fmt::format("vehicle {}: a blow without damage, act {} (SYM's {})", v.id, plays.act, hit));
        if (!plays.act) continue;
        PlaceFighter(base, v.man, seat[0], v.y, seat[2], RdF(base + v.man + 276)), SnapRoot(base, v.man, true);  // (his place is under his body from now on)
        return "he was grabbed off it";
      }
      const float sx = seat[0] - at[0], sz = seat[2] - at[2], off = std::max(0.01f, same::hypot(sx, sz));
      if (part < 0 || std::fabs(seat[1] - at[1]) > 3.0f || (sx * FacingX(yaw) + sz * FacingZ(yaw)) / off < 0.7071f) continue;
    }
    v.tried |= uint8_t(bit);
    ctx.r3.u64 = f, ctx.r4.u64 = Rd32(base + v.man + 1156), ctx.r5.u64 = 0, ctx.r6.u64 = 0;
    uint32_t feet[2] = {};
    float was[2] = {};
    for (int n = 0; act == 53 && n < 2; ++n)
      if (const uint32_t m = Rd32(base + v.man + 112 + 4 * (n ? 20 : 16)); m >= 0x10000u && m < 0xF0000000u)
        feet[n] = m, was[n] = RdF(base + m + 52), WrF(base + m + 52, RdF(base + f + 292));
    act == 53 ? sub_822E1B48(ctx, base) : sub_822E35E8(ctx, base);
    ctx = saved;
    for (int n = 0; n < 2; ++n)
      if (feet[n]) WrF(base + feet[n] + 52, was[n]);
    const bool taken = OurAct(base, v.man) != v.key;
    Say(fmt::format("vehicle {}: fighter {} grapples the rider {} by {}, {:.1f} away: {} (acts {} and {})", v.id, i, who, act, d, taken ? "taken" : "2011 starts nothing",
                    Rd32(base + f + 212) & 0x7FFF, Rd32(base + v.man + 212) & 0x7FFF));
    if (taken) return "he was grappled";
  }
  return nullptr;
}

void Update(PPCContext& ctx, uint8_t* base, Vehicle& v) {
  if (v.state == Ride_::Free) return ManAndVehicle(ctx, base, v), NobodyThrough(ctx, base, v), TellTouches(base, v);
  const int i = Slot(base, v.man);
  if (i < 0) return Leave(ctx, base, v, "its rider is gone");
  if (OurAct(base, v.man) != v.key) {
    const char* why = v.state == Ride_::Off ? "he is off" : (Rd32(base + v.man + 212) & 0x7FFF) == 1700 ? "his act ran out" : "he was knocked off it";
    // (a blow's act begins at his place, which is the vehicle's: he went from the seat to there in one update, 6.4 on the bike [m15_bikeseat 3211], 5.7 in the
    // car [m15_bikehurt 13266]. SYM puts his place under his drawn body before the act of a blow begins, whatever he does (Ateta 0x1655f0 to 0x165618, Pos__5CSara
    // 0x15b900). A blow through the core's HitReact finds his seat by SeatedInVehicle; this is for an act 2011 started itself. By now that act has drawn him, at
    // the vehicle's middle [C m18_bikeonoff 9040: read here, his seat was 59.0 where he had sat at 64.4], so his body is where the last update had it)
    float seat[3];
    if (v.state != Ride_::Off && !State(i).paired && !Rd32(base + v.man + 96) && same::hypot(RdF(base + v.man + 288) - v.x, RdF(base + v.man + 296) - v.z) < 1.0f &&
        SeatedHips(base, v.man, seat)) {
      if (v.sits) seat[0] = v.x + v.sit_x, seat[2] = v.z + v.sit_z;
      PlaceFighter(base, v.man, seat[0], RdF(base + v.man + 292), seat[2], RdF(base + v.man + 276)), SnapRoot(base, v.man, true);
      Say(fmt::format("vehicle {}: his reaction starts at his body ({:.1f} {:.1f})", v.id, seat[0], seat[2]));
    }
    return Leave(ctx, base, v, State(i).paired ? "he was grappled" : why);  // (2011's own touch took him before Grappled did: m12_bikegrapple2 1976)
  }
  if (float seat[3]; (v.sits = SeatedHips(base, v.man, seat))) v.sit_x = seat[0] - v.x, v.sit_z = seat[2] - v.z;
  if (const char* why = Grappled(ctx, base, v)) return Leave(ctx, base, v, why);
  const FState& st = State(i);
  const float t = RdF(base + v.man + 24), last = LastTick(Frames(v.key, 40));
  ++v.updates;
  switch (v.state) {
    case Ride_::On:
      if (t < last) break;
      v.state = Ride_::Drive, v.speed = v.wheel = 0;
      if (v.Bike()) v.engine = PlaySe(base, 162, 0, v.x, v.y, v.z, true);
      else Sound(base, v, 106);
      Say(fmt::format("vehicle {}: fighter {} drives", v.id, i));
      StandsFirst(ctx, base, v);
      break;
    case Ride_::Drive:
      if (Com(base, v.man)) {  // (only by the test aid: he sits still; his act anew each time it is played, else its limit takes him off [C m12_bikeseat 2634])
        if (v.settle == 0) Both(ctx, base, v, v.Bike() ? 1900 : 1910, "drives");
        break;
      }
      if (st.pressed & kButtonR1) {  // (SYM's R1, at any speed: 1907 / 1917)
        v.state = Ride_::Off, v.updates = 0;
        if (Both(ctx, base, v, v.Bike() ? 1907 : 1917, "gets off", End::Feet)) return;
        return Leave(ctx, base, v, "no act to get off with");
      }
      if (v.settle == 0) Drive(ctx, base, v, st);
      break;
    case Ride_::Spin:
      SpinHits(ctx, base, v);
      if (t < last) break;
      SpunRound(ctx, base, v);
      v.state = Ride_::Drive;
      StandsFirst(ctx, base, v);
      break;
    case Ride_::Off:
      if (v.updates >= (v.Bike() ? 80 : 50)) return Leave(ctx, base, v, "he got off");
      GivesWay(ctx, base, v);
      break;
    case Ride_::Free: break;
  }
  ManAndVehicle(ctx, base, v);  // (while it spins too, as SYM)
  NobodyThrough(ctx, base, v);
  TellTouches(base, v);
  if (v.state != Ride_::Off) PlaceFighter(base, v.man, v.x, v.y, v.z, v.yaw);
  if (v.state == Ride_::Drive && (v.settle == 0 || --v.settle == 0)) Roll(ctx, base, v);  // (else it plays its part of the act where it stands: Both)
  if (v.engine >= 0) SeMove(base, v.engine, v.x, v.y, v.z);
}

float Reach(const Vehicle& v) { return v.Bike() ? kReachBike : kReachCar; }

Vehicle* Nearest(uint8_t* base, uint32_t f, float* dist) {
  Vehicle* best = nullptr;
  // (on the floor plan from his body, as SYM (+0xF0) and 2011's own search for a weapon (sub_821916C8) measure; the height from his place)
  const uint32_t body = Rd32(base + f + 304);
  if (g_cars_room != g_cur || !body) return nullptr;
  for (Vehicle& v : g_cars) {
    if (v.state != Ride_::Free || std::fabs(RdF(base + f + 292) - v.y) >= 3.0f) continue;
    const float d = same::hypot(RdF(base + body) - v.x, RdF(base + body + 8) - v.z);
    if (d <= Reach(v) && (!best || d < *dist)) best = &v, *dist = d;
  }
  return best;
}

// Test aid SVR2011_TEST_HCTP_RIDER=<vehicle> (44 the bike, 101 and 103 the cars): the first computer man is put on it and sits there, standing still, to be
// hit; off it, he is put on it again once he has stood about for ten seconds. SYM's computer never gets on one by itself, nor does ours.
void SeatComputer(PPCContext& ctx, uint8_t* base) {
  static const char* const want = std::getenv("SVR2011_TEST_HCTP_RIDER");
  if (!want) return;
  static int t = 0;
  if (Cur().set_up_frames < 30) t = 540;  // (just arrived: a second)
  for (Vehicle& v : g_cars) {
    if (v.id != std::atoi(want) || v.state != Ride_::Free) continue;
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i);
      if (!f || !Com(base, f)) continue;
      const Pose p = State(i).pose;
      if (State(i).paired || OurAct(base, f) || (p != Pose::Stance && p != Pose::Idle && p != Pose::Walk) || ++t < 600) return;
      t = 0, v.man = f, v.updates = 0;
      if (Both(ctx, base, v, v.Bike() ? 1903 : 1913, "test aid")) v.state = Ride_::On;
      else v.man = 0;
      return Say(fmt::format("vehicle {}: test aid, the computer's fighter {} {}", v.id, i, v.man ? "is put on it" : "can't be put on it"));
    }
  }
}

}  // namespace

void UpdateVehicles(PPCContext& ctx, uint8_t* base) {
  g_base = base;
  Bind();
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i), act = f ? Rd32(base + f + 212) & 0x7FFF : 0;
    if (f) g_at[i][0] = RdF(base + f + 288), g_at[i][1] = RdF(base + f + 296);
    if (g_held[i].act == act) continue;
    g_held[i] = {act, 0.0f};
  }
  HeavyBlows(base);
  SeatComputer(ctx, base);
  PartVehicles(ctx, base);
  for (Vehicle& v : g_cars) Update(ctx, base, v), Lamp(ctx, base, v), Shade(ctx, base, v);
  TellMoves();
}

bool VehicleFind(uint8_t* base, uint32_t f, NearUse* n) {
  float d = 0;
  const Vehicle* v = Nearest(base, f, &d);
  if (!v) return false;
  const bool stick = WorldStick(base, f) >= 0;  // (SYM: only with the stick at rest)
  *n = {Use::Game, nullptr, d, Reach(*v), v->Bike() ? "RIDE THE BIKE" : "DRIVE THE CAR", stick ? "the stick is held" : nullptr};
  n->vehicle = true;  // (a weapon lying nearer to him goes first: interact.cpp)
  return true;
}

bool VehicleUse(PPCContext& ctx, uint8_t* base, uint32_t f, int i) {
  float d = 0;
  Vehicle* v = Nearest(base, f, &d);
  if (!v || Com(base, f) || WorldStick(base, f) >= 0) return false;
  // (1903 from its right side, 1906 from its left, as the core's bike)
  const float right = (RdF(base + f + 288) - v->x) * same::cos(v->yaw) - (RdF(base + f + 296) - v->z) * same::sin(v->yaw);
  v->man = f, v->updates = 0;
  if (!Both(ctx, base, *v, !v->Bike() ? 1913 : right >= 0 ? 1903 : 1906, "gets on")) {
    v->man = 0;
    return false;
  }
  v->state = Ride_::On;
  Say(fmt::format("vehicle {}: fighter {} gets on", v->id, i));
  return true;
}

// How far from him a blow reaches the one who drives: 3 more than the balls keep a standing man off there (worked out with the disc's balls). SYM has no rule of its own for a rider who is
// hit: he plays the hit, and the vehicle is free. Not while the bike spins (he can't be hit then) nor getting on or off.
float VehicleReach(uint8_t* base, uint32_t f, float x, float z) {
  if (g_cars_room != g_cur) return 0.0f;
  for (const Vehicle& v : g_cars) {
    if (v.man != f || v.state != Ride_::Drive || OurAct(base, f) != v.key) continue;
    const float dx = x - v.x, dz = z - v.z, d = std::max(0.01f, same::hypot(dx, dz));
    const float ahead = (dx * FacingX(v.yaw) + dz * FacingZ(v.yaw)) / d, along = std::fabs(ahead), across = std::sqrt(std::max(0.0f, 1.0f - along * along));
    const float ends = v.hz + (ahead > 0 ? -v.oz : v.oz) + (v.Bike() ? 4.9f : 6.6f), sides = v.hx + (v.Bike() ? 3.9f : 6.4f);
    return std::min(ends / std::max(0.01f, along), sides / std::max(0.01f, across)) + 3.0f;
  }
  return 0.0f;
}

// (a blow is measured from his place, and that is further back by what it was pushed: so much further it reaches)
float StrikerReach(uint8_t* base, uint32_t f, float x, float z) {
  const float reach = VehicleReach(base, f, x, z);
  // Asked from his own place: may a thrown weapon hit him (ThrownHits)? Getting on and off too: SYM's test (0x1692c0, 0x163550) asks only for his +0x178 bit 2,
  // which getting on (0x22e66c) doesn't set. By hand 2011's own test sees to that.
  if (reach <= 0.0f && g_cars_room == g_cur && x == RdF(base + f + 288) && z == RdF(base + f + 296))
    for (const Vehicle& v : g_cars)
      if (v.man == f && (v.state == Ride_::On || v.state == Ride_::Off) && OurAct(base, f) == v.key) return 1.0f;
  if (reach > 0.0f)
    for (int i = 0; i < 8; ++i)
      if (State(i).f && State(i).f != f && State(i).px == x && State(i).pz == z) return reach + g_held[i].by;
  return reach;
}

// Where the body of the man on a vehicle is drawn, for the core's SeatedBody: a reaction starts there. Getting on and off too, SYM asks for no condition; no
// more once another act has him.
bool SeatedInVehicle(uint32_t f, float* x, float* z) {
  if (g_cars_room != g_cur || !g_base || !f) return false;
  for (const Vehicle& v : g_cars) {
    float seat[3];
    if (v.man != f || v.state == Ride_::Free || OurAct(g_base, f) != v.key || !SeatedHips(g_base, f, seat)) continue;
    *x = seat[0], *z = seat[2];
    return true;
  }
  return false;
}

bool OnVehicle(uint32_t f) {
  if (g_cars_room == g_cur)
    for (const Vehicle& v : g_cars)
      if (v.man == f && v.state != Ride_::Free) return true;
  return false;
}

void ForgetVehicles() {
  for (Vehicle& v : g_cars) StopSe(v.engine);
  for (Meet& m : g_meet) m = {};
  for (auto& of : g_shoves)
    for (Shoves& n : of) n = {};
  for (auto& of : g_sides) std::fill(std::begin(of), std::end(of), Side{});
  g_cars.clear(), g_cars_room = size_t(-1);
}

void SumVehicles(const uint8_t* base, Sum& objects) {
  if (g_cars_room != g_cur) return;
  for (int i = 0; i < 8; ++i) objects.All(i, int(g_heavy[i]), g_held[i].act, g_held[i].by);
  for (const auto& of : g_sides)
    for (const Side& s : of) objects.All(s.known, s.x, s.z);
  for (const Vehicle& v : g_cars)
    objects.All(v.id, int(v.state), Who(base, v.man), v.x, v.y, v.z, v.yaw, v.speed, v.updates, v.key, uint32_t(v.spun), uint32_t(v.tried), v.settle, v.pulled, v.brakes);
}

}  // namespace svr2011::sym
