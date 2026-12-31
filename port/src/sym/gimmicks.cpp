// SYM's object table, run: one interpreter for every room (H 1.1-1.7). A record is a type, the numbers of the others it switches
// on, a motion, a model that takes its place and the act of the man who hit it.
// (Written, not built.)
#include "sym/sym.h"


namespace svr2011::sym {

namespace {

constexpr int kRest = 60;               // updates an object rests after a hit
constexpr float kWhipReach = 8.0f;  // [G] 2011's walls keep his middle that far off (SYM tests his limbs)
constexpr float kFaceIn = 0.1f;         // lockers, bins: how straight he must run in (rad)
constexpr float kFaceThrow = 0.2f;      // [G] and how straight the thrower's back is to it (2011 turns the pair by steps)

bool Emitter(int t) { return t <= 3 || t == 5 || t == 48 || t == 70; }
bool Hit(int t) { return t == 4 || t == 8 || t == 9 || t == 42 || t == 44 || t == 45 || t == 46 || t == 49; }
bool Once(int t) { return t == 8 || t == 9 || t == 45 || t == 46; }
// (these name one thing they switch on, then the model in its place and the two frames it fades between)
bool Swaps(int t) { return t == 8 || t == 9 || t == 46 || (t >= 53 && t <= 55) || t == 59; }

uint32_t KeyOf(int motion) {
  const auto& keys = Here().keys;
  const auto it = keys.find(motion);
  return it == keys.end() ? 0 : it->second;
}
void Do(PPCContext& ctx, uint8_t* base, Gim& g, int motion) { Motion(ctx, base, g, KeyOf(motion), motion); }

Prop* Drawn(Gim& g) { return g.shown >= 0 ? &Cur().props[size_t(g.shown)] : nullptr; }
Prop* Whole(Gim& g) { return g.prop >= 0 ? &Cur().props[size_t(g.prop)] : nullptr; }

bool ManIn(uint8_t* base, const Area& a, uint32_t f, float up = 6.0f) {
  const float y = RdF(base + f + 292);
  return a.Has(RdF(base + f + 288), RdF(base + f + 296)) && y > a.y0 - up && y < a.y1 + up;
}

// The one hit test (CheckCharaAttack 0x29a3b0): whipped, in the air or striking. The object is its rectangle here, not its triangles.
// By SYM's code a player's own run counts as well (a COM's never, nobody's at a record with h0 = 2). The user, 24 Dec, after playing:
// running into things should not hurt him, "only really for whipping" - so nobody's own run does here, nor at lockers and bins (RunsIn).
bool Touches(uint8_t* base, uint32_t f, const FState& st, const Area& b) {
  if (st.paired && !(kWeaponSwingsHitObjects && st.pose == Pose::WeaponStrike)) return false;
  if (st.pose == Pose::Fall) {
    float c[3];
    return HipsOf(base, f, c) && b.Has(c[0], c[2], 3.0f) && c[1] > b.y0 && c[1] < b.y1;
  }
  if (st.py < b.y0 + 2.0f || st.py - kBodyHeight > b.y1) return false;
  const float yaw = RdF(base + f + 276), fx = FacingX(yaw), fz = FacingZ(yaw);
  if (st.pose == Pose::WhipRun) {
    float dx, dz;
    const float d = b.Distance(st.px, st.pz, &dx, &dz);
    return d <= kWhipReach && (d < 0.5f || (dx * fx + dz * fz) / d > 0.3f);
  }
  return StrikesObjects(base, st) && StrikeReaches(base, st, b);
}

void Links(PPCContext& ctx, uint8_t* base, const Gim& g, const char* why) {
  for (size_t k = 3; k <= (Swaps(g.type) ? 3u : 6u); ++k)
    if (g.P(k) > 0) Switch(ctx, base, g.P(k), true, why);
}

// Its hit motion, and whatever stands in its place from then on.
void Break(PPCContext& ctx, uint8_t* base, Gim& g) {
  g.mark = true, g.cool = kRest, g.gone = false;
  if (Once(g.type))
    if (Prop* p = Whole(g); p && !p->tris.empty() && p->saved_y.empty()) DropCollision(base, *p);
  if (Swaps(g.type)) {
    const int model = g.type >= 53 && g.type <= 55 && g.P(4) <= 0 ? g.model : g.P(4);
    if (model > 0) ShowModelOf(ctx, base, g, model);
  }
  Do(ctx, base, g, g.P(2));
}

void Unbreak(PPCContext& ctx, uint8_t* base, Gim& g) {
  g.mark = false, g.cool = kRest;
  if (g.P(1) != g.P(2)) Do(ctx, base, g, g.P(1));
}

void Start(PPCContext& ctx, uint8_t* base, Gim& g) {  // (a record switched on, its wait over)
  if (Emitter(g.type)) {
    const int run = g.type <= 1 ? 0 : std::max(0, g.P(1));
    if (!FxRow(ctx, base, g.id, g.x, g.z, nullptr, run) && g_log) Say(fmt::format("{}: no effect line", g.name));
    if (g.type >= 5 && g.P(7) > 0) PlaySe(base, g.P(7), 0, g.x, g.y, g.z, false);
    g.mark = run == 0;
    return;
  }
  switch (g.type) {
    case 47:  // its weapon, once
      g.mark = true;
      DropWeapon(ctx, base, g.id, g.x, g.z);
      Say(fmt::format("{} leaves weapon {}", g.name, g.P(0)));
      break;
    case 50:  // the alarm (its red light: sym_effects.cpp); only while the shutter stands open (SetActiveFlag 0x254360)
      if (std::any_of(Here().gims.begin(), Here().gims.end(), [](const Gim& o) { return o.type == 52 && o.state; })) break;
      g.mark = true;
      if (g.se < 0) g.se = PlaySe(base, 195, 0, g.x, g.y, g.z, true);
      Say("the alarm goes");
      break;
    case 56:
      for (size_t k = 1; k < 8; ++k)
        if (g.P(k) > 0) Switch(ctx, base, g.P(k), true, "a relay");
      break;
    case 57: {
      std::vector<int> some;
      for (size_t k = 1; k < 8; ++k)
        if (g.P(k) > 0) some.push_back(g.P(k));
      if (!some.empty()) Switch(ctx, base, some[size_t(RoomRand()) % some.size()], true, "one by chance");
      break;
    }
    case 58:
      for (size_t k = 1; k < 8; ++k)
        if (g.P(k) > 0) Switch(ctx, base, g.P(k), false, "a relay");
      break;
    case 52:  // (H 1.6; it closes only when it stands open)
      if (g.state) break;
      g.state = 1, g.t = 0, g.count = 0, g.move = {0.05f, 0.4f, 100, 0};
      if (Prop* p = Whole(g); p && !p->tris.empty() && p->saved_y.empty()) DropCollision(base, *p);
      Switch(ctx, base, 213, false, "the shutter"), Switch(ctx, base, 214, false, "the shutter");
      PlaySe(base, 99, 0, g.x, g.y, g.z, false);
      if (g.se < 0) g.se = PlaySe(base, 194, 0, g.x, g.y, g.z, true);
      Say("the fire shutter closes");
      break;
    default:
      if (g.mark || (g.prop < 0 && g.later.empty())) break;  // (a mark on the floor: 256, 274)
      Break(ctx, base, g);  // (SetActiveFlag: its motion only, not its own links)
      Say(fmt::format("{} is set off", g.name));
  }
}

void Shutter(PPCContext& ctx, uint8_t* base, Gim& g) {
  if (!g.state) return;
  float low = -0.1f, stop = -23.4f;
  for (const Gim& m : Here().gims) {
    if (m.id == g.P(2)) low = m.y;
    if (m.id == g.P(3)) stop = m.y;
  }
  const float y = g.y + g.at;
  const Area* under = g.Shape(g.P(1));
  const Area* body = g.Shape(g.P(0));
  float to = g.y;
  if (g.state == 1) {
    const bool man = under && y < stop + 0.05f && AnyoneIn(base, {under->cx, under->cz, under->ux, under->uz, under->hx, under->hz, -20.0f, 0.0f});
    to = man ? stop : low;
    if (man && !g.count) g.count = 1, Say("the fire shutter waits: a man is under it");
    if (!man && g.count) g.count = 0, PlaySe(base, 99, 0, g.x, y, g.z, false);
    if (!man && Mover::There(y, low)) {
      g.state = 2, g.t = 0, StopSe(g.se), g.se = -1;
      Say("the fire shutter is shut");
    }
  } else if (g.state == 2) {
    to = low;
    if (++g.t > 301) {
      g.state = 3, g.move.t = 0;
      PlaySe(base, 99, 0, g.x, y, g.z, false);
      Say("the fire shutter opens");
    }
  } else if (Mover::There(y, g.y)) {
    g.state = 0, g.at = 0;
    if (Prop* p = Whole(g)) RestoreCollision(base, *p);
    for (size_t k = 4; k < 8; ++k)
      if (g.P(k) > 0) Switch(ctx, base, g.P(k), false, "the shutter is open");
    Switch(ctx, base, 213, true, "the shutter is open"), Switch(ctx, base, 214, true, "the shutter is open");
    Say("the fire shutter is open again");
    return;
  }
  g.at += g.move.Step(y, to);
  if (Prop* p = Whole(g))
    for (int rec : p->recs) MoveRec(ctx, base, rec, p->x, p->y + g.at, p->z, 0, p->Drawn(), 0);
  if (body) PushOut(base, body->Moved(0, g.at, 0), 0, "the shutter");
}

// Lockers and bins (H 1.5). state 1: his act in, 2: held, 3: his act out.
void LetIn(PPCContext& ctx, uint8_t* base, Gim& g, uint32_t f, bool thrown) {
  g.state = 1, g.t = 0, g.who = f, g.cool = 0;
  g.blow = LastBlow(base, thrown ? Rd32(base + f + 96) : f);
  Do(ctx, base, g, thrown ? g.h[2] : g.P(3));
}

bool RunsIn(PPCContext& ctx, uint8_t* base, Gim& g, uint32_t f, int i, const FState& st) {
  const Area* front = g.Shape(g.P(1));
  const Area* body = g.Shape(g.P(0));
  if (g.state || g.cool > 0 || !front || !body || g.prop < 0) return false;
  const Prop& p = Cur().props[size_t(g.prop)];
  const float in = YawToward(body->cx - front->cx, body->cz - front->cz), yaw = RdF(base + f + 276);
  const auto off = [&](float want) { return std::fabs(std::remainder(yaw - want, 2 * kPi)); };
  Area zone = *front;
  zone.hx += 1.5f, zone.hz += 1.5f;  // [G] 2011 stops him a little further off
  if (!ManIn(base, zone, f)) return false;
  // the hammer throw: the thrower with his back to it, both still in each other's hands (2011's whip 8030 holds them to 56)
  if (g.P(6) > 0 && st.act == 8030 && st.y == 0 && st.paired && st.frame >= 48.0f && st.frame <= 56.0f && off(in + kPi) < kFaceThrow) {
    const uint32_t v = Rd32(base + f + 96);
    if (const Area* way = g.Shape(g.F(1)); !v || Slot(base, v) < 0 || (way && AnyoneIn(base, *way, f, v))) return false;
    const ActOf* a = FindAct(g.P(6));
    if (!a || !StartPair(ctx, base, f, v, {.key = a->key, .coll = Coll::Pass, .limit = 600}, End::Feet, End::Hold, "thrown at a wall")) return false;
    PlaceFighter(base, f, p.x, p.y, p.z, FighterYaw(p.ry)), PlaceFighter(base, v, p.x, p.y, p.z, FighterYaw(p.ry, kPi));
    LetIn(ctx, base, g, v, true);
    Say(fmt::format("fighter {} throws fighter {} at {}: act {}", i, Slot(base, v), g.name, g.P(6)));
    return true;
  }
  if (st.pose != Pose::WhipRun || st.paired || off(in) > kFaceIn) return false;
  if (const Area* aside = g.Shape(g.F(0)); aside && AnyoneIn(base, *aside, f)) return false;
  const ActOf* a = FindAct(g.P(5));
  if (!a || !StartAct(ctx, base, f, {.key = a->key, .end = End::Hold, .coll = Coll::Pass, .limit = 600}, "runs into it")) return false;
  PlaceFighter(base, f, p.x, p.y, p.z, FighterYaw(p.ry));
  LetIn(ctx, base, g, f, false);
  Say(fmt::format("fighter {} runs into {} (whipped): act {}", i, g.name, g.P(5)));
  return true;
}

void Holds(PPCContext& ctx, uint8_t* base, Gim& g) {
  if (!g.state) return;
  const uint32_t f = g.who;
  const int i = Slot(base, f);
  const Prop& p = Cur().props[size_t(g.prop)];
  const auto free = [&](const char* why) {
    Say(fmt::format("{}: fighter {} {}", g.name, i, why));
    g.state = 0, g.who = 0, g.cool = kRest;  // (SYM 0x2963f0: no motion now. p4 has shut the door behind him; p2 played here swung it once more)
  };
  if (i < 0) return free("is gone");
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
  const auto key = [&](int sym) { const ActOf* a = FindAct(sym); return a ? a->key : 0u; };
  ++g.t;
  if (g.state == 1) {
    // (the damage: 1661 at frame 26 on himself, 1658 at 110 on the other; neither has a row in SYM, so it is what that man's
    // last attack does - after a normal grapple nothing. H 4.2)
    if (g.t <= 2) {
      const uint32_t by = act == key(1658) ? Rd32(base + f + 96) : f;
      if (by && Slot(base, by) >= 0) HurtsAs(base, by, g.blow);
    }
    const bool in = act == key(g.P(5)) || act == key(g.P(6));
    if (in && RdF(base + f + 24) < LastTick(Frames(act, 90))) return;
    if (!in && act != key(1660) && act != key(1662)) return free("was taken out of it");
    const uint32_t hold = key(g.h[1] ? g.h[1] : 1660);
    if (Rd32(base + f + 96)) Wr32(base + f + 96, 0);
    if (!StartAct(ctx, base, f, {.key = hold, .end = End::Hold, .coll = Coll::Pass, .limit = 600}, "stays there")) return free("has no act to stay in");
    PlaceFighter(base, f, p.x, p.y, p.z, RdF(base + f + 276));
    g.state = 2, g.t = 0, g.yaw = RdF(base + f + 276);
  } else if (g.state == 2) {
    if (OurAct(base, f) != key(g.h[1] ? g.h[1] : 1660)) return free("was knocked out of it");
    PlaceFighter(base, f, p.x, p.y, p.z, g.yaw);
    if (g.t < g.on) return;
    // (the room's walls left out, as HCTP's locker does: his place is inside the locker's own, which pushed him about all the way out)
    const ActOf* out = FindAct(g.P(7));
    if (!out || !StartAct(ctx, base, f, {.key = out->key, .end = out->end, .coll = Coll::Pass}, "comes out of it")) return free("is let go");
    base[f + 1287] = 0;  // (no longer whipped)
    PlaceFighter(base, f, p.x, p.y, p.z, FighterYaw(p.ry));
    Do(ctx, base, g, g.P(4));
    g.state = 3, g.t = 0;
    Say(fmt::format("fighter {} comes out of {} after {} updates: act {}", i, g.name, g.on, g.P(7)));
  } else if (act != key(g.P(7)) && g.mt >= g.motion) {
    free("is out");
  }
}

void Jet(PPCContext& ctx, uint8_t* base, Gim& g) {  // (H 1.3)
  const int round = std::max(1, g.on + g.off), t = (g.t++ + round - g.P(1) % round) % round;
  if (t == 0) {
    FxRow(ctx, base, g.id, g.x, g.z, nullptr, g.on);
    if (g.P(7) > 0) PlaySe(base, g.P(7), 0, g.x, g.y, g.z, false);
  }
  const Area* a = g.Shape(g.P(0));
  if (t >= g.on || !a) return;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    float c[3];
    if (!f || OurAct(base, f) || Arriving(f) || State(i).paired || !HipsOf(base, f, c) || !a->Has(c[0], c[2], 2.0f) || c[1] < a->y0 - 2.0f || c[1] > a->y1 + 2.0f)
      continue;
    const bool air = State(i).pose == Pose::Fall;
    if (!air && !OnFeet(State(i).pose)) continue;
    const int act = air ? 660 : g.P(2 + size_t(RoomRand()) % 3);
    if (air && (State(i).act >= 660 && State(i).act <= 667)) continue;
    if (Play(ctx, base, f, act, "a jet of steam")) Say(fmt::format("fighter {} in jet {}: act {}", i, g.name, act));
  }
}

// A car that burns takes a blow (42). The first h1: act f0 and a shake; the next one: it blows up; after that its fire again.
// -> the act of the man
int CarBlow(PPCContext& ctx, uint8_t* base, Gim& g) {
  const int left = g.h[1] - g.count++;
  g.cool = kRest;
  if (left > 0) {
    Do(ctx, base, g, g.h[2]);
    return g.F(0);
  }
  if (left == 0) {
    g.mark = true;
    if (g.h[4] > 0) ShowModelOf(ctx, base, g, g.h[4]);
  }
  Do(ctx, base, g, left == 0 ? g.P(2) : g.F(1));
  for (size_t k = 0; k < 3; ++k)
    if (const int id = left == 0 ? g.P(4 + k) : g.F(2 + k); id > 0) Switch(ctx, base, id, true, "the car burns");
  return g.P(7);
}

// Thrown by fire, act 678 in SYM's parts: 0 up and away (13912), 110 down (13913), both from the place he stood at, 57 off in the
// end; 112 the landing (13915), from where his body is. On a car he sets that one off too (CCarGimmick 0x292570, CheckCharaAttack 0x29a3b0).
constexpr uint32_t kBlown = 13912, kBlownDown = 13913, kBlownLands = 13915;
constexpr float kLying = 6.0f;      // (his hips over what he lies on, as he comes down)
constexpr float kLandAhead = 4.0f;  // (part 112 starts that far behind its place)
constexpr int kFellFor = 20;         // [G] (updates after the landing in which he dents the car under him)
struct Flight { uint32_t f = 0; const Gim* from = nullptr; int fell = 0; uint8_t met = 0; };  // (met: the men he has struck)
Flight g_flights[8];

// the first floor or car roof under (x, y, z), at most 'deep' below, or NAN. (The game's own ground at 0 has no triangle: Parking's
// floor is that one [exe_s7, s7_chain: thrown there he came down where he had stood].)
float Under(PPCContext& ctx, uint8_t* base, float x, float y, float z, float deep) {
  for (float d = 0.0f; d <= deep; d += 1.0f)
    if (const float s = FloorUnder(ctx, base, x, y + d, z); !std::isnan(s) && s >= y - 0.5f) return s;
  return y <= 0.5f && y + deep >= 0.0f ? -0.2f : NAN;  // (-0.2: where men stand on it)
}

// how far of the way from (x, z) to (tx, tz) is free of walls, 0 to 1: over the cars' roofs (17), at feet height y
float FreeWay(PPCContext& ctx, uint8_t* base, float x, float y, float z, float tx, float tz) {
  constexpr float kOver = 24.0f, kBody = 3.0f;
  const int n = 1 + int(same::hypot(tx - x, tz - z) / kBody);
  for (int k = 1; k <= n; ++k) {
    const float p = float(k) / float(n);
    float c[3] = {x + (tx - x) * p, y - kOver, z + (tz - z) * p};
    if (StageSphere(ctx, base, c, kBody, 1) > 0) return float(k - 1) / float(n);
  }
  return 1.0f;
}

// The man thrown by fire strikes who he touches on his way (678's own row, live from frame 1: 12 / 9 / 3 / 1 on the part struck), each once.
// [G] the part is told by how high he meets him, and the reaction is the room's plain knock-down
void Strikes(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const float* hips) {
  constexpr float kTouch = 6.0f, kTall = 18.0f;  // (his trunk and the other's; a man's height)
  static constexpr int kTakes[4] = {12, 9, 3, 1};
  static constexpr const char* kPart[4] = {"head", "body", "arms", "legs"};
  for (int k = 0; k < 8; ++k) {
    const uint32_t o = Man(base, k);
    if (!o || o == f || (g_flights[i].met >> k & 1) || OurAct(base, o) || State(k).paired || Lying(State(k).pose)) continue;
    const float up = RdF(base + o + 292) - hips[1];  // (y up is negative: how far his hips are over the other's feet)
    if (up < -2.0f || up > kTall + 3.0f || same::hypot(RdF(base + o + 288) - hips[0], RdF(base + o + 296) - hips[2]) > kTouch) continue;
    g_flights[i].met |= uint8_t(1 << k);
    const int part = up > 14.0f ? 0 : up > 7.0f ? 1 : 3;
    if (const uint32_t stats = Rd32(base + o + 2572); stats >= 0x10000u && stats < 0xF0000000u) {  // (the four parts' health, as fall.cpp)
      uint8_t* at = base + stats + 56 + 2 * part;
      const int left = std::max(int(int16_t(at[0] << 8 | at[1])) - kTakes[part], -100);
      at[0] = uint8_t(uint32_t(left) >> 8), at[1] = uint8_t(left);
    }
    Say(fmt::format("fighter {}, thrown by fire, strikes fighter {} ({}: {})", i, k, kPart[part], kTakes[part]));
    Play(ctx, base, o, 340, "struck by a man thrown by fire", YawToward(hips[0] - RdF(base + o + 288), hips[2] - RdF(base + o + 296)));
  }
}

bool Flies(PPCContext& ctx, uint8_t* base, uint32_t f, int i) {
  Flight& fl = g_flights[i];
  const bool up = Playing(base, f, kBlown), down = Playing(base, f, kBlownDown);
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296), yaw = RdF(base + f + 276), t = RdF(base + f + 24);
  if (!up && !down) {
    if (!Playing(base, f, kBlownLands)) return false;
    // (the landing slides on 24, off a car's roof: then the fall. Lowered by hand he stayed up: the game sets the height anew from
    // where the act began, on every update [exe_s6, s6_chain: 415 updates in the air beside car 102])
    float c[3];
    if (t < 4.0f || y > -3.0f || !HipsOf(base, f, c)) return true;
    if (const float s = Under(ctx, base, c[0], y - 1.0f, c[2], 5.0f); !std::isnan(s) && s < y + 2.0f) return true;
    // (from his hips, but less than 25 over the ground: from higher up the core's landing hurts, and the fire has done that)
    FallOff(ctx, base, f, i, c[0], std::max(c[1], y - 6.0f), c[2], -FacingX(yaw), -FacingZ(yaw), "slides off after the fire");
    return true;
  }
  if (fl.f != f) fl = {f};
  float c[3];
  const bool there = HipsOf(base, f, c);
  if (there && (down || t >= float(Ticks(1)))) Strikes(ctx, base, f, i, c);
  if (there)
    for (Gim& g : Here().gims) {
      const Area* b = g.type == 42 && &g != fl.from && g.cool == 0 ? g.Shape(g.P(0)) : nullptr;
      if (!b || !b->Has(c[0], c[2], 3.0f) || c[1] < b->y0 || c[1] > b->y1) continue;
      CarBlow(ctx, base, g);
      Say(fmt::format("fighter {}, thrown by fire, hits {} (blow {})", i, g.name, g.count));
      // (it has its blow, and he falls from where his body is, whatever the car does: CheckAttack 0x2952d0 gives a man in the air, Kuutyuu
      // 0x16bb40, act 660 and no other. So the landing's damage is not his, the fall has none of its own under 25)
      if (!Play(ctx, base, f, 660, "thrown by fire into a car")) continue;
      constexpr float kFeet = 9.0f;  // [G] (his hips over his feet as he falls)
      PlaceFighter(base, f, c[0], std::min(c[1] + kFeet, y), c[2], yaw);
      SnapRoot(base, f);
      base[f + 457] = 0;  // (he stands on nothing)
      fl = {};
      Say(fmt::format("fighter {}, thrown by fire, falls at {} from ({:.1f} {:.1f} {:.1f}): act 660", i, g.name, c[0], c[1], c[2]));
      return true;
    }
  const bool over = t >= LastTick(Frames(up ? kBlown : kBlownDown, up ? 21 : 10));
  if (up) {
    if (!over) return true;
    if (StartAct(ctx, base, f, {.key = kBlownDown, .end = End::Hold}, "comes down after the fire")) {
      PlaceFighter(base, f, x, y, z, yaw);  // (the same place: this part's way goes on from the last one's)
      return true;
    }
  }
  float s = there && down ? Under(ctx, base, c[0], c[1] - 1.0f, c[2], kLying + 1.0f) : NAN;
  if (std::isnan(s) && !over) return true;
  if (std::isnan(s) && there) s = Under(ctx, base, c[0], c[1] - 1.0f, c[2], 60.0f);
  // (a wall in his way: the act flew him through it; he comes down before it)
  const float way = there ? FreeWay(ctx, base, x, y, z, c[0], c[2]) : 1.0f;
  if (way < 1.0f) {
    c[0] = x + (c[0] - x) * way, c[2] = z + (c[2] - z) * way;
    s = Under(ctx, base, c[0], y - 20.0f, c[2], 60.0f);
  }
  const bool here = !std::isnan(s);  // (nothing under him: he lands where he was thrown from)
  if (!StartAct(ctx, base, f, {.key = kBlownLands, .end = End::FloorDown}, "lands after the fire")) return true;
  if (here) PlaceFighter(base, f, c[0] + FacingX(yaw) * kLandAhead, s, c[2] + FacingZ(yaw) * kLandAhead, yaw);
  else PlaceFighter(base, f, x, y, z, yaw);
  Hurts(base, f, 12, 9, 3, 1);  // (H 4.2)
  // (at once, not eased from the last act's way: that is 43 ahead of its place, and he was drawn that far past the car, its roof missed)
  SnapRoot(base, f);
  fl = {f, nullptr, here ? kFellFor : 0};
  Say(fmt::format("fighter {} thrown by fire from ({:.1f} {:.1f} {:.1f}) lands at ({:.1f} {:.1f} {:.1f}){}{}", i, x, y, z, RdF(base + f + 288),
                  RdF(base + f + 292), RdF(base + f + 296), here ? "" : " - no floor where he came down",
                  way < 1.0f ? " - a wall in his way" : ""));
  return true;
}

void Struck(PPCContext& ctx, uint8_t* base, Gim& g, uint32_t f, int i, const FState& st) {
  int act = g.P(7);
  std::optional<float> yaw;
  if (g.type == 42) {
    act = CarBlow(ctx, base, g);
    if (act == 678) g_flights[i] = {f, &g};
  } else {
    if (g.type == 44)  // (turned to it: the blow throws him back)
      if (const Area *body = g.Shape(g.P(0)), *front = g.Shape(g.h[1]); body && front) yaw = YawToward(body->cx - front->cx, body->cz - front->cz);
    const bool first = !g.mark || g.type == 49;
    g.cool = kRest;
    if (first) Break(ctx, base, g), Links(ctx, base, g, g.name.c_str());
  }
  const bool air = st.pose == Pose::Fall;
  Say(fmt::format("fighter {} ({}) hits {} (type {}, blow {}): act {}", i, PoseName(st.pose), g.name, g.type, g.type == 42 ? g.count : 1, air ? 660 : act));
  if (air ? st.act < 660 || st.act > 667 : act > 0) Play(ctx, base, f, air ? 660 : act, g.name.c_str(), yaw);
}

// how many of them there are; 'gone': one that is used up
int WeaponsOf(uint8_t* base, int model, uint32_t* gone = nullptr) {
  int n = 0;
  for (uint32_t k = 0; k < 72; ++k) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
    if (!w || int(Rd32(base + w + 80)) != model || !RoomWeapon(base, w)) continue;
    if (RdF(base + w + 292) < kGone / 2) ++n;
    else if (gone && !Rd32(base + w + 96) && RdF(base + w + 292) < 2 * kGone) *gone = w;  // (deeper: another room's, put away)
  }
  return n;
}

const Gim* SpotAt(uint8_t* base, uint32_t f, const char** no) {
  for (const Gim& g : Here().gims) {
    const Area* a = g.type == 60 ? g.Shape(g.P(1)) : nullptr;
    if (!a || !ManIn(base, *a, f, 14.0f)) continue;
    const WeaponSpot* w = nullptr;
    for (const WeaponSpot& s : Cur().weapons)
      if (s.hid == g.id) w = &s;
    *no = !w ? "its weapon isn't in the mod" : g.h[0] > 0 && WeaponsOf(base, w->model) >= g.h[0] ? "enough of them lie about" : nullptr;
    return &g;
  }
  return nullptr;
}

}  // namespace

void ForgetGims() { std::fill(std::begin(g_flights), std::end(g_flights), Flight{}); }
void SleepGims() {
  for (Gim& g : Here().gims) {
    StopSe(g.se), g.se = -1;
    if (g.type == 43) g.state = 0, g.who = 0;  // (GimHolds: the core lets him stand)
  }
  ForgetGims();
}
bool FellNow(int i) { return g_flights[i].fell > 0 && g_flights[i].fell-- > 0; }

// (held in the update its pose was asked for, a motion of one frame was never copied: a broken car stood there whole)
constexpr int kLeastShown = 4;
int HoldAt(const Gim& g) { return std::max(g.motion, kLeastShown); }

void Motion(PPCContext& ctx, uint8_t* base, Gim& g, uint32_t key, int number) {
  g.mt = 0, g.held = false, g.key = key;
  g.motion = key ? int(LastTick(Frames(key, 30))) : 0;
  const Prop* p = Drawn(g);
  if (!key || !p) return;
  for (int rec : p->recs) PlayRec(ctx, base, rec, key);
  if (g_log) Say(fmt::format("{} plays motion {} (key {}, {} updates)", g.name, number, key, g.motion));
}

void ShowModelOf(PPCContext& ctx, uint8_t* base, Gim& g, int model) {
  const auto it = g.later.find(model);
  const int now = it != g.later.end() ? it->second : model == g.model ? g.prop : -1;
  if (now < 0 || now == g.shown) return;
  Prop& p = Cur().props[size_t(now)];
  if (Prop* old = Drawn(g)) {
    ShowProp(ctx, base, *old, false);
    // (SYM swaps the collision with the model, 2102 -> 2112; only where the converter gives the new one its triangles)
    if (!p.tris.empty()) {
      if (!old->tris.empty() && old->saved_y.empty()) DropCollision(base, *old);
      if (!p.saved_y.empty()) RestoreCollision(base, p);
      p.state = 1;  // (off=1: turned on for good, SetUp takes it out no more)
    }
  }
  if (p.kind == "symoff" && p.y > 500.0f) {  // (it waited 1000 under the floor; from now on its place is up here)
    p.y -= 1000.0f;
    for (int rec : p.recs) MoveRec(ctx, base, rec, p.x, p.y, p.z, 0, p.Drawn(), 0);
  }
  ShowProp(ctx, base, p, true);
  g.shown = now;
}

void Switch(PPCContext& ctx, uint8_t* base, int id, bool on, const char* why) {
  auto& r = Here();
  int n = 0;
  for (size_t k = 0; k < r.gims.size(); ++k) {
    Gim& g = r.gims[k];
    if (g.id != id) continue;
    ++n;
    if (!on) {
      std::erase_if(r.pending, [&](const Pending& p) { return p.gim == int(k); });
      if (Emitter(g.type)) FxRowStop(ctx, base, g.id, g.x, g.z), g.mark = false;
      else if (g.type == 50) StopSe(g.se), g.se = -1, g.mark = false;
      else if (g.mark && g.type != 47) Unbreak(ctx, base, g);
      continue;
    }
    // (a wait of its own: p0; a weapon's p1; -1 none)
    const bool waits = Emitter(g.type) || (g.type >= 53 && g.type <= 58);
    const int wait = g.type == 47 ? g.P(1) : waits && g.type > 1 ? g.P(0) : 0;
    if (g.type == 47 && g.mark) continue;
    r.pending.push_back({int(k), std::max(0, wait)});
  }
  if (g_log) Say(fmt::format("{} switched {} ({} there, {})", id, on ? "on" : "off", n, why));
}

void UpdateGims(PPCContext& ctx, uint8_t* base) {
  Room_& r = Here();
  // (back in the room: what was over is put on its last pose again)
  if (Cur().set_up_frames < 30) r.settled = false;
  else if (!r.settled) {
    r.settled = true;
    for (Gim& g : r.gims)
      if (const Prop* p = Drawn(g); p && g.held && g.key && !g.gone) {
        for (int rec : p->recs) PlayRecFrom(ctx, base, rec, g.key, 0, 0, float(g.motion));
        g.held = false, g.mt = HoldAt(g) - kLeastShown;
      }
  }
  for (size_t k = 0; k < r.pending.size();) {
    if (r.pending[k].wait-- > 0) {
      ++k;
      continue;
    }
    Gim& g = r.gims[size_t(r.pending[k].gim)];
    r.pending.erase(r.pending.begin() + std::ptrdiff_t(k));
    Start(ctx, base, g);  // (may switch on more: they are added at the end)
  }
  for (Gim& g : r.gims) {
    if (g.cool > 0) --g.cool;
    if (g.type == 2) Jet(ctx, base, g);
    if (g.type == 43) Holds(ctx, base, g);
    if (g.type == 52) Shutter(ctx, base, g);
    if (g.type == 40 || g.type == 52 || g.shown < 0) continue;
    ++g.mt;
    const Prop& p = *Drawn(g);
    if (g.key && g.mt > HoldAt(g) && !g.held) HoldProp(ctx, base, p), g.held = true;
    if (g.mark && g.type == 49 && g.mt > g.motion) Unbreak(ctx, base, g), g.cool = 0;
    // (it fades between frames p5 and p6, then it is gone)
    if (const int from = Ticks(g.P(5)), to = Ticks(g.P(6)); g.mark && Swaps(g.type) && g.P(6) > 0 && !g.gone && g.mt > from) {
      if (g.mt < to) {
        for (int rec : p.recs) FadeRec(ctx, base, rec, 1.0f - float(g.mt - from) / float(to - from));
      } else {
        ShowProp(ctx, base, p, false);
        g.gone = true;
        if (g.type == 54) {  // [G] (what falls from a thing that can be hit again, falls again)
          for (int rec : p.recs) FadeRec(ctx, base, rec, 1.0f);
          g.mark = false, g.shown = -1;
        }
      }
    }
  }
}

bool GimHolds(uint32_t f) {
  for (const Gim& g : Here().gims)
    if (g.type == 43 && g.state && g.who == f) return true;
  return false;
}

bool GimFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  if (Flies(ctx, base, f, i)) return true;
  if (OurAct(base, f) || Arriving(f)) return false;  // (immune until his act is over)
  for (Gim& g : Here().gims) {
    if (g.type == 43) {
      if (RunsIn(ctx, base, g, f, i, st)) return true;
      if (const Area* b = g.Shape(g.P(0)); g.state == 2 && g.h[3] && g.cool == 0 && b && f != g.who && Touches(base, f, st, *b)) {
        g.cool = kRest;
        Do(ctx, base, g, g.h[3]);
        Say(fmt::format("fighter {} hits {} with a man in it", i, g.name));
      }
      continue;
    }
    if (!Hit(g.type)) continue;
    // a boiler door that is open hurts whoever walks, runs or stands before it
    if (g.type == 44 && g.mark) {
      if (const Area *a = g.Shape(g.h[1]), *b = g.Shape(g.P(0)); a && b && OnFeet(st.pose) && !st.paired && ManIn(base, *a, f))
        if (Play(ctx, base, f, g.P(7), "the open boiler", YawToward(b->cx - a->cx, b->cz - a->cz))) {
          Say(fmt::format("fighter {} before the open {}: act {}", i, g.name, g.P(7)));
          return true;
        }
      continue;
    }
    const Area* b = g.Shape(g.P(0));
    if (!b || g.cool > 0 || (Once(g.type) && g.mark) || !Touches(base, f, st, *b)) continue;
    Struck(ctx, base, g, f, i, st);
    return true;
  }
  return false;
}

bool GimFind(uint8_t* base, uint32_t f, NearUse* n) {
  const char* no = nullptr;
  const Gim* g = SpotAt(base, f, &no);
  if (!g) return false;
  *n = {Use::Game, nullptr, same::hypot(RdF(base + f + 288) - g->x, RdF(base + f + 296) - g->z), 20.0f, g->P(0) == 95 ? "MAKE A SNOWBALL" : "TAKE IT", no};
  return true;
}

// (SYM puts the weapon into his hand by the act; here it lies before him and 2011's own pick-up takes it with the next press)
bool GimUse(PPCContext& ctx, uint8_t* base, uint32_t f, int i) {
  const char* no = nullptr;
  const Gim* g = SpotAt(base, f, &no);
  if (!g || no || !Hands(base, f)) return false;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296), yaw = YawToward(g->x - x, g->z - z);
  for (const WeaponSpot& w : Cur().weapons)
    if (w.hid == g->id) {
      uint32_t old = 0;
      WeaponsOf(base, w.model, &old);
      const float wx = x + FacingX(yaw) * 5.0f, wz = z + FacingZ(yaw) * 5.0f;
      if (old) PutWeapon(base, old, wx, y - 1.0f, wz);
      else SpawnWeapon(ctx, base, w.model, wx, y - 1.0f, wz, yaw);
      break;
    }
  if (FindAct(g->P(2), g->P(3))) Play(ctx, base, f, g->P(2), "takes it", yaw, g->P(3));
  Say(fmt::format("fighter {} takes weapon {} from {}", i, g->P(0), g->name));
  return true;
}

void SumGims(const uint8_t* base, Sum& men, Sum& objects) {
  for (const Flight& f : g_flights) men.All(Who(base, f.f), f.fell, uint32_t(f.met));
  for (const Gim& g : Here().gims) {
    objects.All(g.prop, g.shown, g.mark, g.cool, g.key, g.motion, g.mt, g.held, g.gone, g.state, g.t, g.count, Who(base, g.who), g.blow);
    objects.All(g.at, g.speed, g.yaw, g.px, g.pz, g.move.t);
  }
  for (const Pending& p : Here().pending) objects.All(p.gim, p.wait);
}

}  // namespace svr2011::sym
