// HCTP rooms 35 / 36, Fountain Square: the lions and the fountain throw.
#include "hctp/hctp.h"

namespace svr2011::hctp {

// -- Rooms 35 / 36 (outside arena B) ----------------------------------------
// (HCTP's flood and tower collapse are dead code there - not ported.)

// CGmRion (700 / 701), the lion statues: running straight at one of its three climb areas (params 2 / 4 / 6)
// climbs it (acts params 3 / 5 / 7 = 12006 / 12007 / 12005) onto its top (12008 / 12011 / 12012); there the
// strike button held (X, HCTP's Cross), or 601 HCTP frames, dives off (HCTP 3550 - DiveOff; if it can't, the jump down, 12505).
bool OnLion(PPCContext& ctx, uint8_t* base, uint32_t m) {
  return m == RoomKey(12005) || m == RoomKey(12006) || m == RoomKey(12007) || m == RoomKey(12008) ||
         m == RoomKey(12011) || m == RoomKey(12012);
}

void LionClimb(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i, float x, float y, float z) {
  if (p.who) return;
  const float yaw = RdF(base + f + 276), fx = FacingX(yaw), fz = FacingZ(yaw);
  const float dx = p.x - x, dz = p.z - z, len = std::max(0.01f, std::sqrt(dx * dx + dz * dz));
  if ((dx * fx + dz * fz) / len < 0.8f) return;  // (HCTP: straight at the face, within 6 degrees)
  for (size_t k : {2u, 4u, 6u}) {
    if (!InShape(p, int(Param(p, k)), x, y, z, 3.0f)) continue;
    const float to = YawToward(dx, dz);
    PlaceFighter(base, f, x, y, z, to);
    WrF(base + f + 276, to);
    // (the climb's own data jumps to the top act; with no jump it ends on his feet up there)
    if (!StartAct(ctx, base, f, {.key = RoomKey(Param(p, k + 1)), .coll = Coll::Pass}, "climbs a lion")) return;
    p.who = f, p.timer = 0;
    REXLOG_INFO("hctp: fighter {} climbs {}", i, p.name);
    return;
  }
}

void UpdateLion(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (!p.who) return;
  const uint32_t f = p.who, m = Rd32(base + f + 212);
  if (!OnLion(ctx, base, m)) {  // (he left it some other way)
    p.who = 0;
    return;
  }
  const bool on_top = m == RoomKey(12008) || m == RoomKey(12011) || m == RoomKey(12012);
  if (!on_top) return;
  ++p.timer;
  const uint32_t input = svr2011::FighterInput(f);
  if (((input ? Rd32(base + input + 48) : 0) & kButtonX) || p.timer >= 601) {
    float hips[3];
    if (!HipsOf(base, f, hips) || !DiveOff(ctx, base, f, hips[0], hips[1] + 9.0f, hips[2], "a lion"))
      StartAct(ctx, base, f, {.key = kJumpDown}, "dives off a lion");
    for (int row : {15, 16}) FxRowLater(row, p.x, p.z, 40, 60);  // (sand as he lands [L: when])
    p.who = 0;
    REXLOG_INFO("hctp: he dives off {}", p.name);
  }
}

// GmFountainThrow (710 / 711, room 35): an Irish whip next to a fountain (radius sqrt 600 of its centre) -
// attacker and victim play 12027 together: thrown into the water. (During the whip, by the thrower with
// his back to it - whip.cpp. Both at one spot with one yaw; the act carries him along its local +z, into the water)
bool FountainThrow(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t att, uint32_t victim, float x, float z, float ix, float iz) {
  if (p.cooldown > 0) return false;
  if (!StartPair(ctx, base, att, victim, {.key = RoomKey(12027)}, End::Feet, End::FloorUp, "thrown into the fountain")) return false;
  const float yaw = PropFrameYaw(YawToward(ix, iz));
  for (uint32_t f : {att, victim}) PlaceFighter(base, f, x, RdF(base + f + 292), z, yaw);
  p.cooldown = 140;
  REXLOG_INFO("hctp: fighter {} is thrown into the fountain", Slot(base, victim));
  return true;
}

void Room35Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, float x, float y, float z) {
  // (HCTP CheckDash: running himself - a whipped runner is refused)
  const bool running = st.pose == Pose::Run;
  for (Prop& p : Cur().props) {
    if (p.kind == "lion" && running) LionClimb(ctx, base, p, f, i, x, y, z);
  }
}

// Room 36, HCTP's CGmFloodObservation (709) and what asks it [C re_effects.md 16]: a man in the water whose hips move more than
// 0.5 an update leaves spray at them (rows 11 and 12, the first two men's; his hips less than 12 over the floor; none with a man in
// slot 3 or 4) and, over a basin (80 each way about it), waves: here rings that grow, one every 4 updates, each left where it began
// (the copies of row 9: moving one takes the rings it has made along, so each makes one and is used again when that is gone).
// Without those lines in hctp.txt: nothing.
struct Wade {
  uint32_t f = 0;
  float x = 0, z = 0;
  int spray = -1;  // (the effect that runs: slot * 256 + id)
  int next = 0;    // (updates to his next ring)
};
Wade g_wade[8];
constexpr int kRingEvery = 4, kRingLives = 24;  // (as the converter's ring: hctp_fx.py)
std::vector<int> g_rings;                       // (each copy of row 9: updates until it is free)

void WaterEffects(PPCContext& ctx, uint8_t* base) {
  const bool here = HctpRoom() == 36 && !DoorSceneActive();
  if (here && Cur().steps == 0) return;  // (the match stands still)
  const int steps = std::max(1, Cur().steps);
  const bool sprays = !Rd32(base + kChars + 12) && !Rd32(base + kChars + 16);
  std::vector<const FxSpot*> rings;
  const FxSpot* spray[2] = {};
  if (here)
    for (const FxSpot& s : Cur().fx) {
      if (s.row == 9) rings.push_back(&s);
      if (s.row == 11 || s.row == 12) spray[s.row - 11] = &s;
    }
  g_rings.resize(rings.size(), 0);
  for (size_t k = 0; k < rings.size(); ++k) {
    if (g_rings[k] <= 0) continue;
    const int was = g_rings[k];
    g_rings[k] -= steps;
    if (was > kRingLives && g_rings[k] <= kRingLives) FxStop(ctx, base, rings[k]->slot, rings[k]->id, false);  // (its one ring is out)
  }
  for (int i = 0; i < 8; ++i) {
    Wade& w = g_wade[i];
    const uint32_t f = here ? RoomChar(base, uint32_t(i)) : 0, body = f ? Rd32(base + f + 304) : 0;
    const auto dry = [&] {
      if (w.spray >= 0) FxStop(ctx, base, w.spray / 256, w.spray % 256, false);
      w.spray = -1;
    };
    if (!body) {
      dry(), w.f = 0;
      continue;
    }
    const float x = RdF(base + body), z = RdF(base + body + 8), root = RdF(base + f + 292);
    float y = RdF(base + body + 4);
    if (std::fabs(y - root) < 0.05f) y = root - 8.0f;  // (just placed: his feet, as in InWater)
    const float moved = w.f == f ? same::hypot(x - w.x, z - w.z) / float(steps) : 0.0f;
    w.f = f, w.x = x, w.z = z, w.next -= steps;
    const bool wades = moved > 0.5f && InWater(base, f);
    const FxSpot* s = i < 2 ? spray[i] : nullptr;
    if (!s || !wades || !sprays || y <= -12.0f) dry();
    else if (w.spray >= 0) FxMove(ctx, base, s->slot, s->id, x, y + 5.0f, z, s->yaw);
    else if (FxAt(ctx, base, s->slot, s->id, x, y + 5.0f, z, s->yaw)) {
      w.spray = s->slot * 256 + s->id;
      UpdateLogNote(fmt::format("water: fighter {}'s spray ({}/{}) at ({:.1f} {:.1f} {:.1f})", i, s->slot, s->id, x, y + 5.0f, z));
    }
    if (!wades || w.next > 0) continue;
    const bool over = std::any_of(rings.begin(), rings.end(), [&](const FxSpot* r) { return std::fabs(x - r->x) < 80.0f && std::fabs(z - r->z) < 80.0f; });
    const auto free = std::find_if(g_rings.begin(), g_rings.end(), [](int left) { return left <= 0; });
    if (!over || free == g_rings.end()) continue;
    const FxSpot* r = rings[size_t(free - g_rings.begin())];
    if (!FxAt(ctx, base, r->slot, r->id, x, r->y, z, r->yaw)) continue;
    *free = kRingLives + 2, w.next = kRingEvery;
    UpdateLogNote(fmt::format("water: fighter {}'s ring ({}/{}) at ({:.1f} {:.1f} {:.1f})", i, r->slot, r->id, x, r->y, z));
  }
}

void ForgetWater() {
  for (Wade& w : g_wade) w = {};
  g_rings.clear();
}

}  // namespace svr2011::hctp
