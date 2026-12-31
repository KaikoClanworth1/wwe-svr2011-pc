// HCTP rooms: the motorbike and the forklift go along through the open ways - parking lot, outside the arena, Times Square.
// OURS, not HCTP's: there both stay in the parking lot (the user, 23 Dec: "also allow the bike and forklift to goto the other
// locations"; rooms 31, 34 and 33 agreed on). (Potential: written offline, not run yet.)
//
// A player who drives one at such a way reads "Y  GO TO ..": Y goes there, elsewhere it gets him off as before. He rolls on
// out through the way, the picture goes black, everybody is in the next room (world.cpp GoThrough) - he on foot until the
// arrival holds, as at any door, then, still under black, back in the seat. The vehicle's prop, with the records and the run-time
// state in it, moves from the one room's list to the other's.
//
// A room is new at every visit (world.cpp FreshRoom), and so is the vehicle: left behind in another room it is back in the
// parking lot when that is entered again; the one he rides in on is the one that stays.
#include "hctp/hctp.h"

namespace svr2011::hctp {

namespace {

constexpr float kWayReach = 24.0f;  // (from the way's mark, headed out; walls let the forklift within 9 of each [vehicle fit, offline])
constexpr float kIn = 6.0f;         // (its place in the new room: past the middle of the spots; a car stands 24 on in Times Square)
constexpr float kMenAside = 18.0f;  // (the others beside it: 7 half its width, 3.5 half a man)

struct Along {
  int phase = 0;  // 1 rolling out, 2 between: he is on foot, the vehicle waits for him
  uint32_t f = 0;
  std::string kind;
};
Along g_along;

int RoomIndex(int number) {
  for (size_t k = 0; k < g_rooms.size(); ++k)
    if (g_rooms[k].number == number) return int(k);
  return -1;
}

// Both ends in one of the three rooms.
bool OpenWay(const Door& d) {
  const auto ok = [](int n) { return n == 31 || n == 33 || n == 34; };
  if (d.act != 12919 && d.act != 12909) return false;  // (HCTP's acts for a way without a door)
  if (!ok(Cur().number)) return false;
  for (const Room& r : g_rooms)
    for (const Door& t : r.doors)
      if (t.id == d.to) return ok(r.number);
  return false;
}

Prop* RiddenBy(uint32_t f) {
  if (!f) return nullptr;
  if (g_fork.rider == f && g_fork.state == 2) return FindKind("forklift");
  for (Prop& p : Cur().props)
    if (p.kind == "bike" && p.ride.man == f) return &p;
  return nullptr;
}

}  // namespace

const Door* RideWay(uint8_t* base, uint32_t f) {
  if (!World() || g_going.door || g_door_cd > 0 || g_along.phase || !f) return nullptr;
  if (ComputerMan(base, f)) return nullptr;  // (players only, as at every door)
  const Prop* p = RiddenBy(f);
  if (!p || !(p->kind == "forklift" ? ForkliftCanLeave() : BikeCanLeave(*p))) return nullptr;
  const float x = p->kind == "forklift" ? g_fork.x : p->ride.x, z = p->kind == "forklift" ? g_fork.z : p->ride.z;
  const float y = p->kind == "forklift" ? p->y : p->ride.y, h = p->kind == "forklift" ? g_fork.heading : p->ride.heading;
  const Door* best = nullptr;
  float near_d = kWayReach;
  for (const Door& d : Cur().doors)
    if (const float gap = same::hypot(x - d.x, z - d.z); gap < near_d && std::fabs(y - d.y) < 10.0f && same::cos(h - d.oyaw) > 0.0f && OpenWay(d)) best = &d, near_d = gap;
  return best;
}

void RideWayStart(uint32_t f) {
  const Prop* p = RiddenBy(f);
  if (!p) return;
  g_along = {1, f, p->kind};
  REXLOG_INFO("hctp: {} goes along through door {}", p->name, g_going.door ? g_going.door->id : 0);
  UpdateLogNote(fmt::format("ride: {} rolls out through a way", p->name));
}

bool RideRolls(uint32_t f, float x, float z, float* yaw) {
  if (g_along.phase != 1 || g_along.f != f || !g_going.door) return false;
  // (toward a place well past the way's middle, so it goes out through that)
  const Door& d = *g_going.door;
  *yaw = YawToward(d.x + 40.0f * FacingX(d.oyaw) - x, d.z + 40.0f * FacingZ(d.oyaw) - z);
  return true;
}

bool RideWaits(const Prop& p) { return g_along.phase == 2 && p.kind == g_along.kind; }

// Under black: he is taken off it (then stood up by the door's own way), the vehicle stands.
void RideWayBlack(PPCContext& ctx, uint8_t* base) {
  if (g_along.phase != 1) return;
  if (Prop* p = RiddenBy(g_along.f)) {
    g_along.phase = 2;
    if (p->kind == "forklift") ForkliftLeft();
    else BikeLeft(ctx, base, *p);
  } else {  // (he fell off it on the way: it stays)
    UpdateLogNote("ride: he isn't on it any more, it stays behind");
    g_along = {};
  }
}

// Before the room changes: what goes along is taken out of the room left; a vehicle from the parking lot that stays behind
// goes back to that room's list, so it is new there with everything else.
std::vector<Prop> RideWayPack(PPCContext& ctx, uint8_t* base, Forklift* fork) {
  std::vector<Prop> out;
  std::vector<Prop>& props = Cur().props;
  for (size_t k = props.size(); k-- > 0;) {
    if (props[k].kind != "forklift" && props[k].kind != "bike") continue;
    const bool goes = RideWaits(props[k]);
    if (!goes && (props[k].home < 0 || size_t(props[k].home) == g_cur)) continue;
    Prop p = std::move(props[k]);
    props.erase(props.begin() + std::ptrdiff_t(k));
    if (p.kind == "forklift") StopSe(g_fork.se), g_fork.se = -1;
    if (goes) {
      if (p.home < 0) p.home = int(g_cur), p.home_act = Cur().obj_act;
      if (p.kind == "forklift") *fork = g_fork, g_fork = {};
      p.shown.clear();
      for (int rec : p.recs)
        if (const auto it = Cur().rec_shown.find(rec); it != Cur().rec_shown.end()) p.shown[rec] = it->second;
      out.push_back(std::move(p));
      continue;
    }
    for (int rec : p.recs) ShowRecRaw(ctx, base, rec, false);
    if (p.kind == "forklift") g_fork = {};
    UpdateLogNote(fmt::format("ride: {} stays behind in room {}: back in its own room next time", p.name, Cur().number));
    g_rooms[size_t(p.home)].props.push_back(std::move(p));  // (with its collision's saved places: FreshRoom puts them back)
  }
  if (out.empty()) g_along = {};
  return out;
}

void RideWayPlace(const Door& t, float* x, float* z) {
  float mx = t.ex, mz = t.ez;
  if (t.spots.size() == 8) mx = t.spots[6][0], mz = t.spots[6][1];  // (HCTP's seventh place is the middle one)
  *x = mx + kIn * FacingX(t.eyaw), *z = mz + kIn * FacingZ(t.eyaw);
}

// Where man i stands beside it: HCTP's own place for him, moved aside; the middle one takes the rider's, the last two apart.
void RideWaySpot(const Door& t, int i, int rider, float* x, float* z) {
  if (t.spots.size() != 8) return;
  const int s = i == 6 ? rider : i;
  const float fx = FacingX(t.eyaw), fz = FacingZ(t.eyaw);
  const float dx = t.spots[size_t(s)][0] - t.spots[6][0], dz = t.spots[size_t(s)][1] - t.spots[6][1];
  const float along = s == 7 ? 18.0f : dx * fx + dz * fz, side = dx * fz - dz * fx;
  const float aside = std::copysign(kMenAside, side);
  *x = t.spots[6][0] + along * fx + aside * fz, *z = t.spots[6][1] + along * fz - aside * fx;
}

// In the new room, whose list may have a new one of the same name (the parking lot): this one takes its place there.
void RideWayUnpack(PPCContext& ctx, uint8_t* base, std::vector<Prop> packed, const Forklift& fork, const Door& t) {
  for (Prop& p : packed) {
    float x, z;
    RideWayPlace(t, &x, &z);
    p.y = t.y;
    if (p.kind == "forklift") {
      g_fork = fork;
      g_fork.x = x, g_fork.z = z, g_fork.heading = t.eyaw;
    } else {
      p.ride.x = x, p.ride.y = t.y, p.ride.z = z, p.ride.heading = t.eyaw;
    }
    std::vector<Prop>& props = Cur().props;
    const auto same = std::find_if(props.begin(), props.end(), [&](const Prop& q) { return q.name == p.name && q.kind == p.kind; });
    Prop& now = same != props.end() ? (*same = std::move(p)) : props.emplace_back(std::move(p));
    for (int rec : now.recs) {
      const auto it = now.shown.find(rec);
      ShowRec(ctx, base, rec, it == now.shown.end() || it->second);
    }
    if (now.kind == "forklift") ForkliftStands(ctx, base, now);
    else BikeStands(ctx, base, now);
    REXLOG_INFO("hctp: {} is in room {} now, at ({:.1f}, {:.1f}, {:.1f}), heading {:.2f}", now.name, Cur().number, x, t.y, z, t.eyaw);
    UpdateLogNote(fmt::format("ride: {} in room {} at ({:.1f}, {:.1f})", now.name, Cur().number, x, z));
  }
}

// The arrival holds, the picture still black: back in the seat.
void RideWayOn(PPCContext& ctx, uint8_t* base) {
  if (g_along.phase != 2 || g_going.door || ArrivalActive()) return;
  const Along a = std::exchange(g_along, {});
  if (Slot(base, a.f) < 0) return;
  bool on = false;
  if (Prop* p = FindKind(a.kind.c_str())) on = p->kind == "forklift" ? ForkliftSeat(ctx, base, *p, a.f) : BikeSeat(ctx, base, *p, a.f);
  if (on) SnapPose(base, a.f);
  UpdateLogNote(on ? "ride: back in the seat" : "ride: he couldn't get back in the seat, he stands beside it");
}

void ForgetRideWay() { g_along = {}; }

// (the forklift's and the bike's sounds and effect rows are the parking lot's: that room answers for them elsewhere)
int RideHome() { return RoomIndex(31); }
bool RideRow(int row) { return row == 42 || row == 43 || row == 57; }
bool RideSe(int se) { return se == 148 || se == 150; }

}  // namespace svr2011::hctp
