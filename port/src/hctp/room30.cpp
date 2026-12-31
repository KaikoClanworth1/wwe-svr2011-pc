// HCTP room 30, the Back Entrance: stacks, railings, pipes, drums, the cage roof and walls, the switch / shutter /
// cart cycle, valves and steam, the equipment crate, jumping off the cage top and hits through the cage fence.
#include "hctp/hctp.h"

namespace svr2011::hctp {

// -- The room's gimmicks -------------------------------------------------------
//
// HCTP's Arena Back Entrance gimmicks (HCTP's own code: CGmControl and its
// object classes), from the mod's hctp.txt (written by the converter):
//   prop <name> <hctp id> <kind> <attr> <x> <y> <z> <ry> recs=<GMPD records> tris=<HMD 1004 triangles>
//        box=<x0,x1,y0,y1,z0,z1> (its collision's extent)
//   weapon <hctp id> <model> <x> <y> <z>
//   key <key> <frames>
// Each prop's wall triangles carry the low attribute byte <attr>, so a
// fighter's touched attribute (+455) names the prop he hit.
//  - stack (cardboard boxes, barrels; HCTP gmAttackObjAndWeapon) and throw
//    (railings, lead pipes; CGmThrowObject): a fighter thrown / whipped /
//    running into it (touching it while not in the walk motion) knocks it
//    over: its fall motion, his hit reaction, its collision gone, then its
//    weapon (2011 stand-ins: trash can 63, tire iron 120); railings vanish.
//  - roof (two halves, CGmComeOffObject): a knock-down on the roof (a lying
//    state starting there - state.cpp) shakes it, the second breaks both halves - their
//    collision goes and whoever stands there falls into the cage.
//  - wall (the cage's chain-link walls, CGmWireNetting): the action button (X)
//    at a wall grabs it (12507); about 11 presses tear it and its partner
//    down (12508); they vanish and stop blocking.

// A prop's own fall motion: room 30's converted keys; other rooms: its tag's object act (param 3).
uint32_t FallKey(const Prop& p) {
  switch (p.hid) {
    case 202: return 12533;  // cardboard boxes collapse
    case 218: return 12526;  // barrels fall
    case 209: return 12524;  // lead pipes fall
    case 206: return 12528;  // a railing falls
    default: return Param(p, 3) > 0 ? ObjAct() + uint32_t(Param(p, 3)) : 0;
  }
}

void KnockOver(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f) {
  p.state = 1;
  p.timer = 0;
  if (const uint32_t key = FallKey(p)) PlayProp(ctx, base, p, key);
  DropCollision(base, p);
  // (HCTP: the reaction 12014 variants 1-5; the drums 218 force (12014, 0 or 4) on whoever brought them down, even a striker)
  if (f && p.hid == 218)
    HitReact(ctx, base, f, {.key = kHitObject, .x = uint32_t(RoomRand() & 1) * 4}, "brought the drums down", true);
  else if (f && HitReact(ctx, base, f, {.key = kHitObject, .x = uint32_t(1 + RoomRand() % 5)}, "knocked a prop over"))
    RumbleHit(ctx, base, f);
  REXLOG_INFO("hctp: {} knocked over", p.name);
}

// The frame a prop's first object is on (its motion's +24), -1 if none.
float PropFrame(PPCContext& ctx, uint8_t* base, const Prop& p) {
  for (int rec : p.recs)
    if (const uint32_t e = Element(ctx, base, rec))
      for (uint32_t at : {100u, 104u})
        if (const uint32_t obj = Rd32(base + e + at)) return RdF(base + obj + 24);
  return -1.0f;
}

void UpdateFall(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.state != 1) return;
  ++p.timer;
  const int n = Frames(FallKey(p), 40);
  // (hold the last pose when the object's own frame gets there - its clock runs on past the end)
  // (online by the updates alone: on one PC the object may not have been built when it was knocked over)
  const float at = svr2011::P2POnlineMode() ? float(p.timer) : PropFrame(ctx, base, p);
  if (!p.held && (at >= LastTick(n) || p.timer > Ticks(n) + 30)) {
    HoldProp(ctx, base, p);
    p.held = true;
  }
  // its weapon, when the stack has come down (pipes: HCTP's 60 frames) - only one that is HCTP's own (WeaponSpot::own)
  if (p.timer == std::max(Ticks(n), p.hid == 209 ? 60 : 0))
    for (const WeaponSpot& w : Cur().weapons)
      if (w.hid == p.hid && w.own) SpawnWeapon(ctx, base, w.model, w.x, w.y, w.z, w.yaw);
  // HCTP's SetModelVanish: from frame a it fades out over b, then it is gone (railings 42 + 30, pipes 60 + 30 [C
  // re_hctp_rules.md 2]; the other rooms' throw objects bring theirs as params 4 and 5: the fence 68 + 60, the drums 46 + 30)
  int from = -1, over = 0;
  if (p.hid == 206) from = 42, over = 30;
  else if (p.hid == 209) from = 60, over = 30;
  else if (!p.params.empty() && Param(p, 4, -1) >= 0) from = int(Param(p, 4)), over = int(Param(p, 5));
  if (from >= 0 && p.timer > from && p.timer <= from + over) {
    if (p.timer == from + over) ShowProp(ctx, base, p, false);
    else
      for (int rec : p.recs) FadeRec(ctx, base, rec, 1.0f - float(p.timer - from) / float(over));
  }
  if (p.held && p.timer > std::max({Ticks(n), 72, from + over}) + 10) p.state = 2;
}

// On a roof half: over its panel, on the roof (y < -25).
bool OnRoofHalf(const Prop& p, float x, float y, float z) {
  return y < -25.0f && InBox(p, x, z, 1.5f);
}

void BreakRoof(PPCContext& ctx, uint8_t* base) {
  for (Prop& r : Cur().props)
    if (r.kind == "roof" && r.state == 0) {
      r.state = 1;
      DropCollision(base, r);
      ShowProp(ctx, base, r, false);
    }
  // (HCTP ComeOff activates 221 / 222: the climb-out walls of the hole, solid from now on - 0xDB, 3.3)
  for (Prop& c : Cur().props)
    if (c.off && c.state == 0) c.state = 1, RestoreCollision(base, c);
  Cur().drop = 20;
  REXLOG_INFO("hctp: the cage roof breaks");
}

// Whoever stands over the hole falls into the cage (HCTP CellCheck_BackOpenSpace:
// nudged toward the middle, ~0.4 a frame, and gravity takes him to the floor).
void DropIn(uint8_t* base) {
  if (Cur().drop <= 0) return;
  --Cur().drop;
  for (const Prop& r : Cur().props) {
    if (r.kind != "roof" || !r.has_box) continue;
    const float cx = (r.box[0] + r.box[1]) / 2, cz = (r.box[4] + r.box[5]) / 2;
    uint32_t moved = 0;  // (men who went along with their partner)
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f || (moved >> i & 1)) continue;
      if (const uint32_t act = Rd32(base + f + 212) & 0x7FFF; act >= 660 && act <= 667) continue;  // (fall.cpp's push moves him)
      const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
      if (!OnRoofHalf(r, x, y, z)) continue;
      const float nx = x + std::clamp(cx - x, -0.4f, 0.4f), nz = z + std::clamp(cz - z, -0.4f, 0.4f);
      if (State(i).paired || !OnFeet(State(i).pose)) {
        // (in a blow, a hold or down his body isn't on his place: all of him by the same step, a pair as one, or he jumps as the act ends)
        if (State(i).paired) {
          if (const int o = Slot(base, Rd32(base + f + 96)); o >= 0 && o < 8) moved |= 1u << o;
          PushWhole(base, f, nx - x, nz - z);
        } else {
          MoveWhole(base, f, nx - x, nz - z);
        }
        continue;
      }
      WrF(base + f + 288, nx);
      WrF(base + f + 296, nz);
      PlaceRoot(base, f, nx, y, nz);  // (his root and body too: the fall act starts from them - b6_door204)
      if (const uint32_t body = Rd32(base + f + 304)) WrF(base + body, nx), WrF(base + body + 8, nz);
      if (g_log && Cur().drop % 5 == 0)
        REXLOG_INFO("hctp: fighter {} over the hole at ({:.1f} {:.1f} {:.1f})", i, x, y, z);
    }
  }
}

// The wall's partner: HCTP tears down both panels of a side together
// (walls in placement order: 0, 1 one side; 2, 3 the other).
int WallPartner(int i) {
  std::vector<int> walls;
  for (size_t j = 0; j < Cur().props.size(); ++j)
    if (Cur().props[j].kind == "wall") walls.push_back(int(j));
  for (size_t k = 0; k < walls.size(); ++k)
    if (walls[k] == i && (k ^ 1) < walls.size()) return walls[k ^ 1];
  return -1;
}

void BreakWall(PPCContext& ctx, uint8_t* base, int i) {
  for (int j : {i, WallPartner(i)}) {
    if (j < 0) continue;
    Prop& w = Cur().props[size_t(j)];
    if (w.state) continue;
    w.state = 1;
    w.timer = 0;
    g_climb_attr[w.attr] = false;
    PlayProp(ctx, base, w, kWallBreak, 0, 1);
  }
}

void UpdateWall(PPCContext& ctx, uint8_t* base, Prop& w) {
  if (w.state != 1) return;
  if (++w.timer == 100) {  // (HCTP: it fades out from frame 50 - 30 a second)
    ShowProp(ctx, base, w, false);
    DropCollision(base, w);
    w.state = 2;
  }
}

// -- The green buttons, the shutter and the cart (HCTP CGmSwitch 208,
// CGmShutter 201, CGmCrateAndWinch 220): a button opens the garage shutter
// and the crate cart rolls out into the room; whoever it runs into is hit
// (340) and the crates fall off; 240 HCTP frames later the shutter closes
// and everything is set again.
void PressSwitch(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const Prop& sw) {
  // (HCTP puts him at the switch's x and z - the wall behind the panel -, turned to its yaw, his height as it is; the act
  // has no root of its own and no pass-the-walls flag (the valves' has), so the wall pushes him out in front of the panel
  // [C CGmSwitch::MyAction, GetDefStsBit]. Ours goes there at once: 8.5 out, where his finger meets the buttons - the
  // hand reaches 4.8 + the fingers, the buttons stand 2.3 out. His yaw is the panel's front; the act turns him to it.)
  constexpr float kPanelOff = 8.5f;
  if (StartAct(ctx, base, f, {.key = kPressButton, .coll = Coll::Pass}, "presses a switch")) {
    const float yaw = FighterYaw(sw.ry);
    PlaceFighter(base, f, sw.x + FacingX(yaw) * kPanelOff, RdF(base + f + 292), sw.z + FacingZ(yaw) * kPanelOff, yaw);
  }
  REXLOG_INFO("hctp: fighter {} presses {}", i, sw.name);
  if (Cur().cycle != 0) return;
  Cur().cycle = 1;
  Cur().cycle_t = 0;
  if (Prop* sh = FindKind("shutter")) PlayRec(ctx, base, sh->recs[0], kShutterOpen);
}

void UpdateCycle(PPCContext& ctx, uint8_t* base) {
  Prop* sh = FindKind("shutter");
  Prop* cart = FindKind("cart");
  if (!sh || !cart || Cur().cycle == 0) return;
  const int t = ++Cur().cycle_t;
  constexpr float kCartEnd = -429.0f;  // HCTP z -11
  switch (Cur().cycle) {
    case 1:  // the shutter rolls up (26 frames at 30 a second), then it's gone
      if (t == Ticks(26)) {
        ShowRec(ctx, base, sh->recs[0], false);
        DropCollision(base, *cart);
        Cur().cycle = 2, Cur().cycle_t = 0;
        REXLOG_INFO("hctp: the shutter is up - the cart rolls");
      }
      break;
    case 2: {  // the cart rolls out (HCTP CObjMove: 5% of the way a frame at 30)
      const float step = std::clamp((kCartEnd - Cur().cart_z) * 0.025f, 0.3f, 1.6f);
      Cur().cart_z = std::min(Cur().cart_z + step, kCartEnd);
      for (int rec : cart->recs) MoveRec(ctx, base, rec, cart->x, cart->y, Cur().cart_z, 0, cart->Drawn(), 0);
      const float dz = Cur().cart_z - cart->z;
      const bool arrived = Cur().cart_z >= kCartEnd - 0.01f;
      bool hit = false;
      for (int i = 0; i < 8; ++i) {
        const uint32_t f = RoomChar(base, uint32_t(i));
        if (!f) continue;
        // (HCTP: while it rolls only strikers, runners and whipped men are hit - mask 15; once there, any body that
        // isn't lying or in a room act)
        const FState& st = State(i);
        if (arrived ? Lying(st.pose) || OurAct(base, f) : !(HitMask(st) & 15)) continue;
        const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
        if (y < -6.0f || x < cart->box[0] - 1 || x > cart->box[1] + 1 || z < cart->box[4] + dz - 1 ||
            z > cart->box[5] + dz + 1)
          continue;
        hit = true;
        // (HCTP: a man in a pin, on either side of it, gets no act; the pin is broken up instead)
        if (BreakPin(ctx, base, f, "the crate cart")) continue;
        HitReact(ctx, base, f, {.key = kHitByObject}, "the cart runs into him");
        REXLOG_INFO("hctp: the cart runs into fighter {}", i);
      }
      if (hit || arrived) {
        PlayRec(ctx, base, cart->recs[0], kCratesFall);
        Cur().cycle = 3, Cur().cycle_t = 0;
      }
      break;
    }
    case 3:  // the crates fall off; cart, shadow and crates fade (HCTP 60..160)
      if (t == 60) {
        ShowRec(ctx, base, cart->recs[1], false);
        if (cart->recs.size() > 2) ShowRec(ctx, base, cart->recs[2], false);
      }
      if (t == 130) {
        ShowRec(ctx, base, cart->recs[0], false);
        Cur().cycle = 4, Cur().cycle_t = 0;
      }
      break;
    case 4:  // 240 HCTP frames, then the shutter closes (syattar2, act 30)
      if (t == 240) {
        if (sh->recs.size() > 1) {
          ShowRec(ctx, base, sh->recs[1], true);
          PlayRec(ctx, base, sh->recs[1], kShutterClose);
        }
        Cur().cycle = 5, Cur().cycle_t = 0;
      }
      break;
    case 5:  // closed: the shutter and the cart back as they were
      if (t == Ticks(31)) {
        if (sh->recs.size() > 1) ShowRec(ctx, base, sh->recs[1], false);
        ShowRec(ctx, base, sh->recs[0], true);
        PlayRec(ctx, base, sh->recs[0], kShutterRest);
        Cur().cart_z = cart->z;
        for (int rec : cart->recs) {
          ShowRec(ctx, base, rec, true);
          MoveRec(ctx, base, rec, cart->x, cart->y, cart->z, 0, cart->Drawn(), 0);
        }
        PlayRec(ctx, base, cart->recs[0], kCratesIdle);
        RestoreCollision(base, *cart);
        Cur().cycle = 0;
        REXLOG_INFO("hctp: the shutter is down - the button works again");
      }
      break;
  }
}

// -- Valves and steam (HCTP CGmSwitchOnOffParticle 210 / 215, particles
// 32 / 34): the action button at a valve opens it (12036) and its pipe lets
// out steam, again closes it (12037); at most a toggle every 121 frames,
// off by itself after 250 (HCTP frames). Whoever is in the jet is burnt
// (12047). Valve 210 also brings the barrel stack down.
Steam* SteamOf(const Prop& valve) {
  for (Steam& st : Cur().steam)
    if (st.valve == valve.hid) return &st;
  return nullptr;
}

void SetSteam(PPCContext& ctx, uint8_t* base, Steam& st, bool on) {
  st.on = on;
  st.t = 0;
  if (!on)
    for (Prop& p : Cur().props)
      if (p.kind == "puff" && p.hid == st.pid)
        for (int rec : p.recs) MoveRec(ctx, base, rec, p.x, 1000.0f, p.z);
  if (on) PlaySe(base, 162, 0, st.x, st.y, st.z, false);  // (HCTP's steam hiss, at the jet: audio.cpp)
  if (!on) FxRowStop(ctx, base, st.pid, st.x, st.z);
  REXLOG_INFO("hctp: steam {} {}", st.pid, on ? "on" : "off");
}

void TurnValve(PPCContext& ctx, uint8_t* base, uint32_t f, int i, Prop& v) {
  if (v.cooldown > 0) return;
  v.cooldown = 121;  // (HCTP: a turn at most every 121 frames, used as updates)
  Steam* st = SteamOf(v);
  const bool open = v.state == 0;
  // (HCTP: he is put at the valve's full position and turn; the act's root is in the valve's frame - z -5.5 -> -8.1,
  // hctp-act-roots.md - so played where he stood it went off by 5)
  if (f && StartAct(ctx, base, f, {.key = open ? kValveOpen : kValveClose, .coll = Coll::Pass}, "turns a valve"))
    PlaceFighter(base, f, v.x, v.y, v.z, FighterYaw(v.ry));
  PlayProp(ctx, base, v, open ? kValveOpen : kValveClose, 0, 1);
  REXLOG_INFO("hctp: fighter {} {} {}", i, open ? "opens" : "closes", v.name);
  v.state = open ? 1 : 0;
  if (st) {
    if (open) {
      st->on = false;
      st->t = -20;  // (the steam comes as the valve turns)
    } else if (st->on) {
      SetSteam(ctx, base, *st, false);
    }
  }
  if (open && v.hid == 210)
    for (Prop& p : Cur().props)
      if (p.hid == 218 && p.state == 0) KnockOver(ctx, base, p, 0);
}

void UpdateSteam(PPCContext& ctx, uint8_t* base) {
  for (Prop& v : Cur().props)
    if (v.kind == "valve" && v.cooldown > 0) --v.cooldown;
  for (Steam& st : Cur().steam) {
    Prop* v = nullptr;
    for (Prop& p : Cur().props)
      if (p.kind == "valve" && p.hid == st.valve) v = &p;
    if (!v || v->state == 0) continue;
    if (!st.on) {
      if (++st.t >= 0) SetSteam(ctx, base, st, true);
      continue;
    }
    if (++st.t > 250) {  // off by itself
      SetSteam(ctx, base, st, false);
      v->state = 0;
      continue;
    }
    // the jet's effect (its fx row = the particle, 32 / 34), once: it runs until SetSteam stops it (mods_b38 on), and a
    // start anew clears its particles
    if (st.t == 1) st.drawn = FxRow(ctx, base, st.pid, st.x, st.z);
    // the puffs, only in a set without that effect: along the jet, each its own way along, turning. HCTP has the particle alone, and an
    // object's soft edge is drawn as dots here
    if (g_log && st.t % 60 == 1)
      for (const Prop& p : Cur().props)
        if (p.kind == "puff" && p.hid == st.pid && !p.recs.empty())
          if (const uint32_t e = Element(ctx, base, p.recs[0])) {
            const uint32_t o = Rd32(base + e + 100);
            REXLOG_INFO("hctp: {} elem at ({:.1f} {:.1f} {:.1f}) obj {:08X} shown {} active {} freeze {} draw {} {}",
                        p.name, RdF(base + e + 32), RdF(base + e + 36), RdF(base + e + 40), o,
                        o ? Rd32(base + o + 1124) : 0, o ? Rd32(base + o + 1120) : 0, o ? Rd32(base + o + 1140) : 0,
                        o ? Rd32(base + o + 476 + 16) : 0, o ? Rd32(base + o + 780 + 16) : 0);
          }
    int k = 0;
    for (Prop& p : Cur().props) {
      if (st.drawn || p.kind != "puff" || p.hid != st.pid) continue;
      const float u = std::fmod(float(st.t) / 40.0f + float(k) / 5.0f, 1.0f);
      const float d = u * st.len;
      for (int rec : p.recs)
        MoveRec(ctx, base, rec, st.x + st.dx * d, st.y - 1.5f * u, st.z + st.dz * d, 0,
                float(st.t) * 0.02f + float(k), float(st.t) * 0.07f + float(k) * 1.3f);
      ++k;
    }
    // burns
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f) continue;
      FighterState& s = g_fs[i];
      // (HCTP: anyone not lying and not in a room act - immune there - whose body touches the jet)
      if (s.burn_cd > 0 || Lying(State(i).pose) || OurAct(base, f)) continue;
      const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
      const float rx = x - st.x, rz = z - st.z;
      const float along = rx * st.dx + rz * st.dz, across = std::fabs(-rx * st.dz + rz * st.dx);
      // (his body: from his feet y up to y - 18)
      if (along < 0 || along > st.len || across > st.hw + 2 || y < st.y - st.hh || y - 18.0f > st.y + st.hh) continue;
      StartAct(ctx, base, f, {.key = kSteamBurn}, "burnt by steam");
      s.burn_cd = 103;
      REXLOG_INFO("hctp: steam {} burns fighter {}", st.pid, i);
    }
  }
  for (FighterState& s : g_fs)
    if (s.burn_cd > 0) --s.burn_cd;
}

// -- The equipment crate (HCTP CGmShutObject 207): Irish-whip a wrestler
// into it and he is shut in (12034: attacker, victim and the crate on one
// spot); he climbs out at HCTP frame 420 (12043); ready again at 901.

// Only by the thrower with his back to the crate, during the whip (whip.cpp).
bool ShutIn(PPCContext& ctx, uint8_t* base, Prop& cr, uint32_t att, uint32_t victim) {
  if (!att || Cur().crate != 0) return false;
  // (both placed at the crate - HCTP's +0x18A b6: walls let them through; the victim is held by UpdateCrate until he
  // climbs out at 420, the attacker back on his feet at the act's end)
  if (!StartPair(ctx, base, att, victim, {.key = kCrateIn, .coll = Coll::Pass, .limit = 420 + 120}, End::Feet, End::Hold,
                 "shut in the crate"))
    return false;
  PlaceFighter(base, att, cr.x, cr.y, cr.z, FighterYaw(cr.ry));
  // (the two are half a turn apart in HCTP: with the thrower's yaw the victim stood turned round)
  PlaceFighter(base, victim, cr.x, cr.y, cr.z, FighterYaw(cr.ry, kPi));
  PlayProp(ctx, base, cr, kCrateIn, 0, 2);
  Cur().crate = 1, Cur().crate_t = 0, Cur().crate_victim = victim, Cur().crate_key = kCrateIn, Cur().crate_y = 1;
  REXLOG_INFO("hctp: fighter {} is shut in {}", Slot(base, victim), cr.name);
  return true;
}

// (HCTP: own or whipped run, his yaw 150..210 degrees from the crate's - running into its front. Here: running
// toward its middle within 30 degrees, from any side [G: the crate's yaw (-90) is a prop yaw FighterYaw hasn't been
// checked on])
bool RunIn(PPCContext& ctx, uint8_t* base, Prop& cr, uint32_t f, int i, bool whipped) {
  const FState& st = StateOf(base, f);
  const float dx = cr.x - st.px, dz = cr.z - st.pz, d = std::sqrt(dx * dx + dz * dz);
  const float yaw = RdF(base + f + 276);
  if (!whipped && (!(d > 0.01f) || (FacingX(yaw) * dx + FacingZ(yaw) * dz) / d < 0.866f)) return false;
  if (!StartAct(ctx, base, f, {.key = kCrateRunIn, .end = End::Hold, .coll = Coll::Pass, .limit = 420 + 120},
                whipped ? "thrown into the crate" : "runs into the crate"))
    return false;
  PlaceFighter(base, f, cr.x, cr.y, cr.z, FighterYaw(cr.ry));
  PlayProp(ctx, base, cr, kCrateRunIn, 0, 1);
  Cur().crate = 1, Cur().crate_t = 0, Cur().crate_victim = f, Cur().crate_key = kCrateRunIn, Cur().crate_y = 0;
  REXLOG_INFO("hctp: fighter {} {} {}", i, whipped ? "is thrown into" : "runs into", cr.name);
  return true;
}

// (each track's own length in data frames: the 'key' lines give an act's longest track - 90 for the run-in, the crate's,
// where the man's 88 make his act jump on its own at 174, before a hold at the 90's last tick [C m32_crate2 u 18294:
// 12632 -> 443, out of the crate after 174 of 420 updates])
int CrateManFrames(uint32_t key) { return key == kCrateRunIn ? 88 : 170; }
int CrateLidFrames(uint32_t key) { return key == kCrateRunIn ? 90 : key == kCrateOut ? 86 : 171; }

void UpdateCrate(PPCContext& ctx, uint8_t* base) {
  Prop* cr = FindKind("crate");
  if (!cr || Cur().crate == 0) return;
  const int t = ++Cur().crate_t;
  const uint32_t v = Cur().crate_victim;
  // (past its motion's end the crate is gone. With him in it, it stays shut on the climb-out's first frame, played anew each
  // update as the vehicles' rest poses are; else it stops on its last pose)
  if (const uint32_t k = Cur().crate_key ? Cur().crate_key : kCrateIn; k != kCrateOut && Cur().crate == 1) {
    if (float(t) >= LastTick(CrateLidFrames(k)) - 6.0f && t < 420) PlayProp(ctx, base, *cr, kCrateOut, 0, 1);
  } else if ((k == kCrateOut ? t > 440 : t > 20) && PropFrame(ctx, base, *cr) >= LastTick(CrateLidFrames(k)) - 6.0f) {
    FreezeProp(ctx, base, *cr);
  }
  if (Cur().crate == 1) {
    // inside: he stays on the act's last pose until he climbs out - unless the game took him out of it (then he
    // is let go, his new act left alone, and the crate waits to re-arm)
    const uint32_t key = Cur().crate_key ? Cur().crate_key : kCrateIn;
    const float hold = LastTick(CrateManFrames(key)) - 6.0f;
    if (!Playing(base, v, key)) {
      REXLOG_INFO("hctp: the crate lets fighter {:08X} go (his act was replaced)", v);
      Cur().crate = 2;
      return;
    }
    if (t > 20) HoldPose(ctx, base, v, key, Cur().crate_y, hold, "held in the crate");
    if (t >= 420) {
      StartAct(ctx, base, v, {.key = kCrateOut, .coll = Coll::Pass}, "climbs out of the crate");
      PlaceFighter(base, v, cr->x, cr->y, cr->z, FighterYaw(cr->ry));
      PlayProp(ctx, base, *cr, kCrateOut, 0, 1);
      Cur().crate = 2, Cur().crate_key = kCrateOut;
      REXLOG_INFO("hctp: the crate opens - he climbs out");
    }
  } else if (t >= 901) {
    Cur().crate = 0;
  }
}

// -- Off the walkway and the cage top (HCTP GapIn_BackOpenSpace 0x1d63f0, SetGapPos 0x1d6560 [C]): up there (y <= -28) the button
// with the stick toward the room jumps him down (12572), from wherever he stands: he is put on the edge first. By the stick's way
// alone, not his facing: off the walkway and the crates only down the screen (HCTP's 0, our +z), off the cage top that or, near
// its side, the stick's 2 (our +x). A CPU has no stick for it: near the edge he faces. After the roof broke, X toward the hole steps in (12092) and he
// drops into the cage. 2011's facing: FacingX / FacingZ (hctp.h) - yaw 0 faces -z.
bool EdgeJump(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z, bool dry) {
  if (y > -28.0f || x < 100.0f || x > 230.0f || z < -510.0f || z > -452.0f) return false;
  const float yaw = RdF(base + f + 276), fx = FacingX(yaw), fz = FacingZ(yaw);
  // the roof hole (both halves gone): step in
  for (const Prop& r : Cur().props)
    if (r.kind == "roof" && r.state && InBox(r, x, z, 6.0f) && !InBox(r, x, z, 0.0f)) {
      const float cx = (r.box[0] + r.box[1]) / 2 - x, cz = (r.box[4] + r.box[5]) / 2 - z;
      if ((cx * fx + cz * fz) / std::max(0.01f, std::sqrt(cx * cx + cz * cz)) < 0.5f) continue;
      if (dry) return true;
      // (12092's root runs +z, 1.9 -> 4.3: toward the hole on PropFrameYaw)
      const float in = PropFrameYaw(YawToward(cx, cz));
      WrF(base + f + 276, in);
      if (!StartAct(ctx, base, f, {.key = kStepIn}, "steps into the roof hole")) continue;
      PlaceFighter(base, f, std::clamp(x, r.box[0] + 1, r.box[1] - 1), y, std::clamp(z, r.box[4] + 1, r.box[5] - 1), in);
      Cur().drop = 60;
      REXLOG_INFO("hctp: fighter {} steps into the hole", i);
      return true;
    }
  // the front edge (z -460, jump toward +z) and the east edge (x 160, toward +x)
  // (his facing goes in before the act - its root motion turns with it -
  // his place after it, as the T22 snap does)
  // (HCTP's x is 180 less ours, its z -440 less ours)
  const float hx = 180.0f - x, hz = -440.0f - z;
  const bool walkway = hx < 17.0f, top = hx > 20.0f && hz <= 55.0f;
  const int stick = ComputerMan(base, f) ? -1 : WorldStick(base, f);  // (not by his port: the other PC's player has another one here)
  bool front, side;
  if (stick >= 0) {
    const float a = float(stick) * 0.785398f;
    front = -same::cos(a) > 0.92f && (walkway ? hz < 70.0f : top), side = -same::sin(a) > 0.92f && top && hx < 30.0f;
  } else {
    front = fz > 0.7f && (walkway ? hz < 66.0f : top && z > -466.0f), side = fx > 0.7f && top && x > 154.0f;
  }
  if (dry) return front || side;
  if (front) {
    const float out = PropFrameYaw(YawToward(0.0f, 1.0f));  // (out +z: 12572's root runs +z, -0.6 -> 15.6, off the edge)
    WrF(base + f + 276, out);
    StartAct(ctx, base, f, {.key = kJumpDown}, "jumps off the cage front");
    PlaceFighter(base, f, x, y, hx < 20.0f ? -503.0f : -463.0f, out);
  } else if (side) {
    const float out = PropFrameYaw(YawToward(1.0f, 0.0f));  // (out +x, as the front)
    WrF(base + f + 276, out);
    StartAct(ctx, base, f, {.key = kJumpDown}, "jumps off the cage side");
    PlaceFighter(base, f, 157.0f, y, z, out);
  } else {
    return false;
  }
  REXLOG_INFO("hctp: fighter {} jumps down from ({:.1f} {:.1f} {:.1f}) (yaw before {:.2f}, stick {})", i, x, y, z, yaw, stick);
  return true;
}

// -- Hits through the cage fence (HCTP CGmWireNetting::CheckChar +
// GmAtariCheck): a wrestler inside the cage and one outside it can't hit
// or grab each other while the wall between them stands. Room 30's cage:
// x 100..160, z -500..-460; the east (x 160) and front (z -460) sides are
// the two panel pairs; west and back are solid walls. Wrestlers up high
// (y < -20: the roof, the walkway) are not in either cell.
int CageCell(uint32_t f, uint8_t* base, int* side) {
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  if (y < -20.0f) return 0;
  if (x > 100 && x < 160 && z > -500 && z < -460) return 1;
  if (x < 75 || x > 185 || z < -525 || z > -435) return 0;
  *side = x >= 160 ? 0 : z >= -460 ? 1 : 2;  // east panels, front panels, a solid side
  return 2;
}

bool SideOpen(int side) {
  if (side == 2) return false;
  for (const Prop& w : Cur().props)
    if (w.kind == "wall" && w.has_box && (side == 0) == (w.box[0] > 155.0f) && w.state == 0) return false;
  return true;
}

// The fighter a hit collider belongs to (as sub_82238F28 finds it).
uint32_t ColliderFighter(PPCContext& ctx, uint8_t* base, uint32_t collider) {
  const auto saved = ctx;
  ctx.r3.u64 = collider;
  sub_8269DF80(ctx, base);
  ctx.r4.u64 = 0x43484152;  // 'CHAR'
  sub_8269DFB0(ctx, base);
  const uint32_t c = ctx.r3.u32;
  ctx = saved;
  return c ? Rd32(base + c + 24) : 0;
}

bool FenceBlocks(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t target) {
  if (HctpRoom() != 30 || !Cur().loaded || !comp || !target) return false;
  const uint32_t att = Rd32(base + comp + 448), vic = ColliderFighter(ctx, base, target);
  if (!att || !vic || att == vic) return false;
  int sa = 2, sv = 2;
  const int ca = CageCell(att, base, &sa), cv = CageCell(vic, base, &sv);
  if (g_log && ca && cv && ca != cv) REXLOG_INFO("hctp: a hit across the fence (cells {} -> {}, side {})", ca, cv, ca == 2 ? sa : sv);
  if (!ca || !cv || ca == cv) return false;
  if (SideOpen(ca == 2 ? sa : sv)) return false;
  if (g_log) {
    static int b = 0;
    static std::chrono::steady_clock::time_point t;
    if (Allow(b, t)) REXLOG_INFO("hctp: the fence stops a hit ({:08X} -> {:08X})", att, vic);
  }
  return true;
}

}  // namespace svr2011::hctp

using svr2011::hctp::FenceBlocks;
// (and while a door scene runs, no hit lands on or by anyone: doorscene.cpp)
// (test aid IDLE1: no hit or grab by wrestler 1 (=3: by anyone but wrestler 0) lands - his CPU still swings)
static bool Vetoed(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t target) {
  if (svr2011::hctp::g_idle1 && svr2011::hctp::HctpRoomActive() && comp)
    if (const uint32_t by = svr2011::hctp::Rd32(base + comp + 448))
      for (uint32_t i = 1; i < 8; ++i)
        if (svr2011::hctp::IdleMan(i) && svr2011::hctp::Rd32(base + svr2011::hctp::kChars + 4 * i) == by) return true;
  if (comp && target && svr2011::hctp::HctpRoomActive() &&  // (hold.cpp)
      svr2011::hctp::HoldGuards(base, svr2011::hctp::Rd32(base + comp + 448), svr2011::hctp::ColliderFighter(ctx, base, target)))
    return true;
  return (svr2011::hctp::DoorHitsVetoed() && svr2011::hctp::HctpRoomActive()) || FenceBlocks(ctx, base, comp, target);
}

// A fighter's attack collider meets a target (the hit broker sub_823AC758
// calls vt[8] = sub_82238F28, then vt[10] = sub_8222F678); a hit or grab
// through the standing cage fence is dropped here.
REX_EXTERN(__imp__sub_82238F28);
REX_HOOK_RAW(sub_82238F28) {
  if (Vetoed(ctx, base, ctx.r3.u32, ctx.r5.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82238F28(ctx, base);
}

REX_EXTERN(__imp__sub_8222F678);
REX_HOOK_RAW(sub_8222F678) {
  if (Vetoed(ctx, base, ctx.r3.u32, ctx.r4.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8222F678(ctx, base);
}
