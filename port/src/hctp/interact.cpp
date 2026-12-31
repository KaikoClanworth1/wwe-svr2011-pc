// The one button for room objects and doors: A, 2011's action button, for HCTP's (Square: re_play_rules.md 0) - the user,
// 23 Dec: "if it better to have the all interactions be A like in hctp then do that. doors etc." (Y before). What a wrestler
// can use from where he stands is decided in one place, NearObject: the press, the prompt ("A  FORKLIFT") and the log of each
// press all read it. Once on a bike, cart, forklift or treadmill A is the gas (HCTP's Cross), so Y gets him off (ours).
//
// A picks weapons up too, as Square does. HCTP's order [C, hctp-rules 23 Dec]: a gate first; a pick-up needs the stick let go,
// so whatever wants the stick held (switch, valve, cage, a way down) never meets it; at the rest the weapon goes first with the
// stick let go. 2011's pick-up asks nothing of the stick, so a press that is ours is taken from the pad before the game sees it.
//
// The stick is asked for where HCTP asks (30 degrees); the prompt says so while only that is missing. The CPU presses the same
// button the same way, for the switches, the valves and the cage walls only.
#include "backstage_access.h"
#include "hctp/hctp.h"

REX_EXTERN(sub_82191A98);  // (the slot of the weapon a man could pick up, -1 none)

namespace svr2011::hctp {

namespace {

bool IsPlayer(uint8_t* base, uint32_t f) { return !ComputerMan(base, f); }

// how far (x, z) is outside a zone's rectangle (0: inside)
float ZoneDistance(const Prop& p, float x, float z) {
  const float dx = std::max({p.zone[0] - x, 0.0f, x - p.zone[1]}), dz = std::max({p.zone[4] - z, 0.0f, z - p.zone[5]});
  return std::sqrt(dx * dx + dz * dz);
}
float BoxDistance(const Prop& p, float x, float z) {
  const float dx = std::max({p.box[0] - x, 0.0f, x - p.box[1]}), dz = std::max({p.box[4] - z, 0.0f, z - p.box[5]});
  return std::sqrt(dx * dx + dz * dz);
}
// (HCTP's points in the room's place: x 86.5 - x, z -308 - z, as its helicopter's record 512 sits)
constexpr float kLadderTops[2][3] = {{136.5f, -60.0f, -483.0f}, {-43.5f, -60.0f, -516.0f}};
float Distance(float ax, float az, float bx, float bz) { return same::hypot(ax - bx, az - bz); }

constexpr float kStickAt = 0.866f;  // cos 30 degrees
constexpr const char* kNoStick = "stick not toward it";
constexpr uint32_t kPickUp = 15080, kPickUpLow = 15085;  // (the game's weapon pick-up)

// SYM looks for a weapon and a parked vehicle in one search, and the nearest wins [C sym-code, GetWeapon 0x223340]. The weapon he could pick up is the game's own
// answer (sub_82191A98: the nearest within its own reach and height, a slot or -1), so the prompt and the press go by the same test. Measured from his place, as the
// vehicle is. At the same distance the vehicle. (It sets the reach, +1244, of a weapon of model 5, 9 or 11 to a fixed one, as at each of the game's own calls: asked
// only beside a vehicle, in the match's update, for every player alike.)
bool WeaponNearer(PPCContext& ctx, uint8_t* base, uint32_t f, float than) {
  if (Rd32(base + f + 1828) != 0xFFFFFFFFu) return false;  // (his hands are full: he picks nothing up)
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_82191A98(ctx, base);
  const uint32_t slot = ctx.r3.u32;
  ctx = saved;
  const uint32_t w = slot < 72 ? Rd32(base + 0x82DE0220 + 4 * slot) : 0, body = Rd32(base + f + 304);  // (from his body, as sub_821916C8 and SYM measure)
  return w && body && Distance(RdF(base + body), RdF(base + body + 8), RdF(base + w + 288), RdF(base + w + 296)) < than;
}
bool WantsStick(Use u) { return u == Use::Switch || u == Use::Valve || u == Use::Wall || u == Use::Edge || u == Use::Ladder; }

struct Kept {
  bool ours = false;      // (a press of A now is a door's or an object's)
  uint32_t f = 0;         // (whose A is held back from the game until he lets it go)
};
Kept g_kept[8];
const AtMatchStart g_fresh_kept([] { Fresh(g_kept); });

}  // namespace

const char* RideLabel(uint32_t f, int i) {
  if (const RoomGame* g = Cur().game; g && g->on)
    if (const char* own = g->on(f, i)) return own;
  if (g_fork.rider == f) return g_fork.state == 2 ? "GET OFF" : nullptr;
  if (g_heli.rider == f) return "LET GO";  // (A; Y drops too)
  if (const char* ride = RideOf(f)) return ride;
  for (const Pole& p : g_poles)
    if (p.who == f) return p.step ? "" : "CLIMB DOWN";  // (Y; A jumps; "": busy, nothing to press)
  for (const Prop& p : Cur().props)
    if (p.who == f && p.kind == "treadmill") return "GET OFF";
    else if (p.who == f && p.kind == "lion") return "DIVE";
  if (i >= 0 && i < 8 && g_fs[i].wall >= 0) return "TEAR THE CAGE DOWN";
  return nullptr;
}

char RideButton(uint32_t f, int i) {
  if (g_heli.rider == f) return 'A';
  for (const Prop& p : Cur().props)
    if (p.who == f && p.kind == "lion") return 'X';  // (HCTP: Cross, its strike)
  return i >= 0 && i < 8 && g_fs[i].wall >= 0 ? 'A' : 'Y';
}

void OwnPress(int i, bool on) { g_kept[i].ours = on; }

// (right after the game read a player's pad, sub_8221D148 [C asm]: +52 what is down, +72 what is newly down, +74 what is down
// again. That read is inside the frame: build 43 cleared +48 / +52 before it, so the game had every press all the same - A at a
// door put the weapon down first [C t43_weapdoorez u 8292]. His A is taken out when it is ours, and until he lets it go.
// Online this pad's word goes to the other PC after this: left alone here, KeepWord does it)
void KeepPresses(uint8_t* base, uint32_t controller) {
  if (svr2011::P2POnlineMode()) return;
  const uint32_t f = Rd32(base + controller + 108);
  for (int i = 0; f && i < 8; ++i) {
    if (Rd32(base + kChars + 4 * uint32_t(i)) != f) continue;
    Kept& k = g_kept[i];
    const uint32_t down = Rd32(base + controller + 52), edges = Rd32(base + controller + 72);  // (+72 and +74: a half each)
    if (!(down & kButtonA)) k.f = 0;
    else if (Rd32(base + f + 1152) < 4 && (k.f == f || (k.ours && !(State(i).buttons & kButtonA)))) {
      // (one that was down before stays the game's)
      k.f = f;
      Wr32(base + controller + 52, down & ~kButtonA), Wr32(base + controller + 72, edges & ~(kButtonA << 16 | kButtonA));
    }
    // (a door scene: HCTP's padstop, for a player's pad too)
    if (DoorPadsStopped()) {
      Wr32(base + controller + 52, 0), Wr32(base + controller + 72, 0);
      Wr32(base + controller + 56, 0xFFFFFFFFu), Wr32(base + controller + 60, 0xFFFFFFFFu);
    }
  }
}

// The same online: the word a player's buttons came in, just before the game uses it, on every PC alike. So by the match alone - never
// this PC's pad, port or menu - and asked once for each update of the match.
uint32_t KeepWord(const uint8_t* base, uint32_t person, uint32_t word) {
  const uint32_t f = person < 8 ? Rd32(base + kChars + 4 * person) : 0;
  if (!f || ComputerMan(base, f)) return word;
  if (DoorPadsStopped()) return 0;  // (nothing down, no stick)
  Kept& k = g_kept[person];
  if (!(word & kButtonA)) k.f = 0;
  else if (k.f == f || (k.ours && !(State(int(person)).buttons & kButtonA))) return k.f = f, word & ~kButtonA;
  return word;
}

uint32_t KeptPress(int i, uint32_t f) { return f && g_kept[i].f == f ? kButtonA : 0; }

NearUse NearObject(PPCContext& ctx, uint8_t* base, uint32_t f, int i) {
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  NearUse best;
  const auto add = [&](Use use, Prop* p, float d, float reach, float dy, float up, const char* label, const char* no) {
    if (d - reach > 30.0f || std::fabs(dy) > up + 10.0f) return;  // (not near: nothing to say about it)
    if (!no && std::fabs(dy) > up) no = "too high or low";
    if (!no && d > reach) no = "out of reach";
    // (a usable one before one that isn't; then the nearest)
    if (best.use != Use::None && (best.no == nullptr ? (no || d >= best.dist) : (no && d >= best.dist))) return;
    best = {use, p, d, reach, label, no};
  };
  for (Prop& p : Cur().props) {
    if (p.kind == "switch" && p.has_zone)  // (HCTP: his feet within 5 of its zone)
      add(Use::Switch, &p, ZoneDistance(p, x, z), 5.0f, y - p.zone[2], 5.0f, "PRESS THE BUTTON", nullptr);
    else if (p.kind == "valve" && p.has_zone)
      add(Use::Valve, &p, ZoneDistance(p, x, z), 5.0f, y - p.zone[2], 5.0f, p.state ? "CLOSE THE VALVE" : "OPEN THE VALVE",
          p.cooldown > 0 ? "just turned" : nullptr);
    else if (p.kind == "wall" && !p.state && !g_no_grab)
      add(Use::Wall, &p, BoxDistance(p, x, z), 8.0f, y, 5.0f, "GRAB THE CAGE",
          nullptr);
    else if (p.kind == "treadmill")
      add(Use::Treadmill, &p, Distance(x, z, p.x, p.z), std::max(14.0f, Param(p, 2, 6.0f) * 2.0f), y - p.y, 5.0f, "TREADMILL",
          p.state ? "in use" : p.cooldown > 0 ? "just used" : nullptr);
    else if (IsRide(p)) {  // (HCTP: within 15, less than 3 up or down)
      float rx, ry, rz;
      RideSpot(p, &rx, &ry, &rz);
      add(Use::Ride, &p, Distance(x, z, rx, rz), 15.0f, y - ry, 3.0f, p.kind == "bike" ? "MOTORBIKE" : "SHOPPING CART",
          p.ride.man ? "in use" : p.cooldown > 0 ? "just used" : nullptr);
    } else if (p.kind == "forklift") {
      // (HCTP: a sphere of 5 on him touching one of 10 at the lift +-10 along its local x)
      const bool fresh = g_fork.x == 0 && g_fork.z == 0;
      const float fx = fresh ? p.x : g_fork.x, fz = fresh ? p.z : g_fork.z;
      const float h = fresh ? -p.ry : g_fork.heading, cx = 10.0f * same::cos(h), cz = -10.0f * same::sin(h);
      add(Use::Forklift, &p, std::min(Distance(x, z, fx + cx, fz + cz), Distance(x, z, fx - cx, fz - cz)), kForkReach, y - p.y,
          5.0f, "FORKLIFT", g_fork.rider || g_fork.state ? "in use" : nullptr);
    }
  }
  float hx, hy, hz, hyaw;
  if (!Cur().heli.empty() && HeliPos(&hx, &hy, &hz, &hyaw))
    add(Use::Heli, nullptr, g_props_now && i == 0 ? 0.0f : Distance(x, z, hx, hz), kHeliReach, y, 25.0f, "HELICOPTER",
        g_heli.rider ? "in use" : nullptr);
  for (const Pole& p : g_poles)
    add(Use::Pole, nullptr, Distance(x, z, p.x, p.z), kPoleReach, y - p.y, 5.0f, "CLIMB", p.who ? "in use" : nullptr);
  // (HCTP LadderDown, room 33: the tops of its two ladders - (-50, -60, 175) and (130, -60, 208) there)
  if (HctpRoom() == 33)
    for (const auto& t : kLadderTops)
      add(Use::Ladder, nullptr, Distance(x, z, t[0], t[2]), 10.0f, y - t[1], 5.0f, "CLIMB DOWN", nullptr);
  // (the cage top's edge he stands at, only when nothing else is in reach)
  if (HctpRoom() == 30 && (best.use == Use::None || best.no) && EdgeJump(ctx, base, f, i, x, y, z, true))
    best = {Use::Edge, nullptr, 0.0f, 0.0f, "JUMP DOWN", nullptr};
  // the stick (HCTP CheckSwitch: straight at the object, against its front; GapIn, LadderDown: over the edge; a vehicle: let go)
  if (best.use != Use::None && !best.no) {
    float dx = 0, dz = 0;
    if (best.use == Use::Switch || best.use == Use::Valve) {
      const float front = FighterYaw(best.p->ry);
      dx = -FacingX(front), dz = -FacingZ(front);
    } else if (best.use == Use::Wall) {  // (a panel is thin one way: at it from his side)
      const float mx = (best.p->box[0] + best.p->box[1]) / 2 - x, mz = (best.p->box[4] + best.p->box[5]) / 2 - z;
      if (best.p->box[1] - best.p->box[0] < best.p->box[5] - best.p->box[4]) dx = mx > 0 ? 1.0f : -1.0f;
      else dz = mz > 0 ? 1.0f : -1.0f;
    } else if (best.use == Use::Edge) {
      // (EdgeJump has asked for the stick's way itself; with none held the hint, by his facing)
      const int stick = WorldStick(base, f);
      const float yaw = stick >= 0 ? float(stick) * 0.785398f : RdF(base + f + 276);
      dx = FacingX(yaw), dz = FacingZ(yaw);
    } else if (best.use == Use::Ladder) {
      dz = 1.0f;
    } else if (best.use == Use::Ride && WorldStick(base, f) >= 0) {
      best.no = "stick not let go", best.hint = " (LET THE STICK GO)";
    }
    if (WantsStick(best.use) && !StickToward(base, f, x + dx * 10.0f, z + dz * 10.0f, best.use == Use::Edge ? 0.7f : kStickAt))
      best.no = kNoStick, best.hint = " (PUSH TOWARD IT)";
  }
  if (const RoomGame* g = Cur().game; g && g->find)
    if (NearUse own; g->find(ctx, base, f, i, &own) && (best.use == Use::None || (best.no && !own.no) || (!best.no == !own.no && own.dist < best.dist)))
      best = own, best.use = Use::Game;
  if (best.vehicle && !best.no && WeaponNearer(ctx, base, f, best.dist)) best.no = "a weapon lies nearer";
  return best;
}

bool CanInteract(const FState& st, const char** why) {
  // (the press may have started an act of 2011's already this update: his pose at the last update counts too)
  const char* no = st.paired                                      ? "in a move with someone"
                   : st.weapon                                    ? "holds a weapon"
                   : !OnFeet(st.pose) && !OnFeet(st.prev_pose)    ? "not on his feet"
                                                                  : nullptr;
  if (why) *why = no;
  return !no;
}

const char* ObjectPrompt(PPCContext& ctx, uint8_t* base, uint32_t f, int i) {
  if (const char* ride = RideLabel(f, i)) return *ride ? ride : nullptr;
  if (!CanInteract(State(i), nullptr)) return nullptr;
  const NearUse n = NearObject(ctx, base, f, i);
  if (n.use == Use::None || (n.no && !n.hint)) return nullptr;
  if (!n.no && (WantsStick(n.use) || n.vehicle || WorldStick(base, f) >= 0)) OwnPress(i, true);  // (else a weapon there goes first)
  static std::string text[8];
  text[i] = std::string(n.label) + (n.no ? n.hint : "");
  return text[i].c_str();
}

bool LadderDown(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float z) {
  for (const auto& t : kLadderTops)
    if (HctpRoom() == 33 && Distance(x, z, t[0], t[2]) <= 10.0f &&
        StartAct(ctx, base, f, {.key = RoomKey(12070), .coll = Coll::Pass}, "climbs down the ladder")) {
      PlaceFighter(base, f, t[0], t[1], t[2], 0.0f);  // (facing the wall, as on the way up: his act's root goes out to +z)
      return true;
    }
  return false;
}

bool LadderTop(float x, float y, float z, float* tx, float* tz) {
  float best = 1e9f;
  if (HctpRoom() == 33)
    for (const auto& t : kLadderTops)
      if (const float d = Distance(x, z, t[0], t[2]); std::fabs(y - t[1]) < 5.0f && d < best) best = d, *tx = t[0], *tz = t[2];
  return best < 1e8f;
}

bool Interact(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  const bool player = IsPlayer(base, f);
  if (!(st.pressed & kButtonA) || RideLabel(f, i)) return false;
  const NearUse n = NearObject(ctx, base, f, i);
  if (n.use == Use::None) return false;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const char* no = nullptr;
  if (CanInteract(st, &no)) no = n.no;
  if (!player && n.use != Use::Switch && n.use != Use::Valve && n.use != Use::Wall) return false;
  if (!no && !WantsStick(n.use) && (st.act == kPickUp || st.act == kPickUpLow)) no = "picks a weapon up";
  bool used = false;
  if (!no) {
    switch (n.use) {
      case Use::Switch: PressSwitch(ctx, base, f, i, *n.p), used = true; break;
      case Use::Valve: TurnValve(ctx, base, f, i, *n.p), used = true; break;
      case Use::Wall: used = GrabWall(ctx, base, f, i, *n.p); break;
      case Use::Forklift: used = ForkliftGetOn(ctx, base, *n.p, f, i, x, z); break;
      case Use::Ride: used = RideTake(ctx, base, *n.p, f, i); break;
      case Use::Treadmill: TreadmillOn(ctx, base, *n.p, f, i), used = n.p->who == f; break;
      case Use::Heli: used = HeliGrab(ctx, base, f, i, x, z); break;
      case Use::Pole: used = PoleClimb(ctx, base, f, i, x, y, z); break;
      case Use::Edge: used = EdgeJump(ctx, base, f, i, x, y, z); break;
      case Use::Ladder:  // (HCTP yaw 180, our 0)
        used = LadderDown(ctx, base, f, x, z);
        break;
      case Use::Game: used = Cur().game && Cur().game->use && Cur().game->use(ctx, base, f, i, n); break;
      case Use::None: break;
    }
    if (!used) no = "its act did not start";
  }
  if (player || g_log)
    REXLOG_INFO("hctp: press: fighter {} at ({:.1f} {:.1f} {:.1f}) facing {:.2f} act {} pose {} (last {}) - {} {:.1f} away (reach {:.0f}): {}",
                i, x, y, z, RdF(base + f + 276), st.act, PoseName(st.pose), PoseName(st.prev_pose), n.label, n.dist, n.reach,
                used ? "taken" : no);
  return used;
}

}  // namespace svr2011::hctp

namespace svr2011 {
void HctpPadRead(uint8_t* base, uint32_t controller) {
  // (a ring match's trip, the room asleep on the way back: as DoorPadsStopped in KeepPresses; online the word goes out first, HctpOnlineWord)
  if (controller && BackstageAccessPadsStopped() && !P2POnlineMode()) {
    hctp::Wr32(base + controller + 52, 0), hctp::Wr32(base + controller + 72, 0);
    hctp::Wr32(base + controller + 56, 0xFFFFFFFFu), hctp::Wr32(base + controller + 60, 0xFFFFFFFFu);
    return;
  }
  if (controller && hctp::HctpRoomActive() && hctp::Cur().loaded) hctp::KeepPresses(base, controller);
}
uint32_t HctpOnlineWord(const uint8_t* base, uint32_t person, uint32_t word) {
  if (BackstageAccessPadsStopped()) return 0;
  return hctp::HctpRoomActive() && hctp::Cur().loaded ? hctp::KeepWord(base, person, word) : word;
}
}  // namespace svr2011
