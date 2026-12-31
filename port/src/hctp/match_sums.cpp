// WWE SmackDown vs. Raw 2011 - what a backstage room's match stands at, in five numbers (backstage_match.h: BackstageSums). For the online
// step check: the two games send each other theirs, and the one that differs says where to look. So only what both games must have the
// same is in here - who is where by his slot, never by an address; nothing that is only drawn or heard (fades, wheels, sound handles).
#include "hctp.h"
#include "match_sum.h"
#include "../backstage_access.h"
#include "../backstage_match.h"
#include "../weapon_mods.h"

namespace svr2011::hctp {
namespace {

constexpr uint32_t kWeaponObjects = 0x82DE0220;  // (72 pointers)

uint32_t Men(const uint8_t* base) {
  Sum s;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * i);
    s.Add(f != 0);
    if (!f) continue;
    s.All(Rd32(base + f + 212), Rd32(base + f + 216), RdF(base + f + 24), Who(base, Rd32(base + f + 96)));
    s.All(RdF(base + f + 276), RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
    const FState& st = State(int(i));
    s.All(st.f == f, int(st.pose), st.prev_act, st.ran_into, st.buttons, g_held[i].frames, g_door_hold[i], g_fs[i].wall, g_fs[i].presses);
    uint32_t key = 0;
    int t = 0;
    ActAt(int(i), f, &key, &t);
    s.All(key, t);
    s.All(RdF(base + f + 1760), Who(base, Rd32(base + f + 2224)));  // (his lying time, his opponent)
  }
  s.Add(MeterSum(base));
  s.Add(ReversalSum(base));
  return s.v;
}

uint32_t RoomAndDoors() {
  Sum s;
  const Room& r = Cur();
  s.All(uint32_t(g_cur), r.number, r.set_up_frames, r.drop, r.cycle, r.cycle_t, r.cart_z, r.crate, r.crate_t, r.heli_t);
  for (const Room& o : g_rooms) s.Add(o.visited);
  for (const Steam& j : r.steam) s.All(j.on, j.t);
  s.All(g_door_cd, g_fade_in, g_arrive_pause, ArrivalUpdates(), DoorSceneActive());
  s.All(g_going.door ? g_going.door->id : 0, g_going.who, g_going.frames, g_going.settle, g_going.ride);
  s.All(ClockStood(), g_stick_way);
  return s.v;
}

uint32_t ObjectsAndVehicles(const uint8_t* base) {
  Sum s;
  for (const Prop& p : Cur().props) {
    s.All(p.x, p.y, p.z, p.ry, p.off, p.state, p.timer, p.count, p.held, p.cooldown, p.bits, p.body, Who(base, p.who), p.moving_coll);
    const Ride& r = p.ride;
    s.All(Who(base, r.man), Who(base, r.victim), r.state, r.t, r.x, r.y, r.z, r.heading, r.speed, r.hit);
    s.All(Who(base, r.flying), r.fly_t, r.ox, r.oz, r.oh, r.vx, r.vz, r.rise, r.up, r.lean.now, r.lean.next, r.lean.t);
  }
  s.All(Who(base, g_fork.rider), g_fork.state, g_fork.t, g_fork.x, g_fork.z, g_fork.heading, g_fork.speed, g_fork.moved, g_fork.crate, g_fork.crate_t);
  s.All(g_fork.crate_in, g_fork.lift, g_fork.lift_to, g_fork.lift_s, g_fork.turn.now, g_fork.turn.next, g_fork.turn.t);
  s.All(Who(base, g_heli.rider), g_heli.free, g_heli.back, g_heli.hold, g_heli.t, g_heli.x, g_heli.y, g_heli.z, g_heli.vx, g_heli.vz);
  s.All(g_heli.px.power, g_heli.px.angle, g_heli.pz.power, g_heli.pz.angle);
  for (const auto& [n, t] : g_taxis) s.All(uint32_t(n), t.speed, t.top, t.gain, t.along, t.wait, t.exploded, t.kind, t.wreck, t.hold, t.riders);
  for (const Pole& p : g_poles) s.All(p.x, p.y, p.z, Who(base, p.who), p.timer, p.step);
  return s.v;
}

// (a room's weapon by its name: a package with one game's rooms gives it another number than one with both)
uint32_t Weapons(const uint8_t* base) {
  Sum s;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + kWeaponObjects + 4 * i);
    s.Add(w != 0);
    if (!w) continue;
    s.All(WeaponSame(Rd32(base + w + 80)), Rd32(base + w + 212), Who(base, Rd32(base + w + 96)));
    s.All(RdF(base + w + 276), RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296));
  }
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i)) s.Add(Rd32(base + f + 1828));
  s.Add(SpraySum(base)), s.Add(ThrowSum(const_cast<uint8_t*>(base)));  // (it only reads)
  return s.v;
}

}  // namespace
}  // namespace svr2011::hctp

namespace svr2011 {

bool BackstageSums(const uint8_t* base, std::array<uint32_t, 5>* sums) {
  using namespace hctp;
  // (a ring match with backstage access: where the trip stands, at the ring too; the room only while they are in it)
  uint32_t trip = 0;
  const bool access = BackstageAccessSum(base, &trip);
  if (access && !(BackstageRoomAwake() && Cur().loaded)) return *sums = {0, trip, 0, 0, 0}, true;
  if (!HctpRoomActive() || !Cur().loaded || (!access && Rd32(base + 0x82E3DE00 + 64) != 78)) return false;
  Sum random;
  random.Add(g_room_rng);  // (ours alone: the online check has the game's own as a sum of its own, so one sees whose draw it was)
  *sums = {Men(base), RoomAndDoors(), ObjectsAndVehicles(base), Weapons(base), random.v};
  if (access) (*sums)[1] ^= trip * 0x01000193u;
  if (Cur().game && Cur().game->sums) Cur().game->sums(base, sums->data());  // (what that game keeps itself, on top)
  return true;
}

}  // namespace svr2011
