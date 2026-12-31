// WWE SmackDown vs. Raw 2011 - SmackDown! Here Comes the Pain rooms: the fire extinguisher in a man's hands [C re_play_rules.md 16.2: GmSyoukakiControl,
// GmSyoukakiShot; weapons-spec-48 section 1].
// - It strikes nobody. The strike button standing or walking sprays low: 30 updates a press, a shot on each 8th of them, and while the button is
//   held one update in 8 besides. He can walk with it.
// - The strike button with the stick up or down is 15250, the high spray: a shot every 5 updates.
// - A shot is one ball that flies straight on. The first man it comes near reacts, by where it comes from; it takes no health.
// - 300 units in each extinguisher, low 1 and high 2 an update. Empty he throws it at his opponent, and it is full again.
// A computer man sprays where 2011's mind would have him strike with it.
// (written 25 Dec, potential until it is played; only the match's own state and random numbers: the same in both games online)
#include "hctp.h"
#include "match_sum.h"

#include "../backstage_normal.h"


namespace svr2011::hctp {
namespace {

constexpr uint32_t kType = 37, kHigh = 15250, kThrow = 15090;
constexpr int kFull = 300, kLowRow = 40, kHighRow = 41, kSe = 157;

struct Spray {
  uint32_t weapon = 0;
  int low = 0, high = 0;
  int row = 0, spot = -1;  // (what he sprays now, 0 nothing; which of the row's effects is his, only to look at)
  bool asked = false;  // (a computer man's strike)
};
Spray g_spray[8];
uint32_t g_struck[8] = {};  // (by the man hit: the match frame of his last reaction to a shot, + 1; 0 none)
struct Tank {
  uint32_t weapon = 0;
  int units = kFull;
};
Tank g_tank[72];
struct Shot {
  uint32_t by = 0;
  float x = 0, y = 0, z = 0, vx = 0, vz = 0, yaw = 0;
  int left = 0;
};
std::vector<Shot> g_shots;
size_t g_shots_room = ~size_t(0);

const AtMatchStart g_fresh_sprays([] { Fresh(g_spray), Fresh(g_struck), Fresh(g_tank), g_shots.clear(), g_shots_room = ~size_t(0); });

// The spray as one sees and hears it [C 16.2]: sound 157 once as it starts; the first of the row's two effects that isn't running is his until
// it ends - a third man's isn't seen -, started again when it has run out. It comes from 3 before him and 10 up, wherever the weapon is, and
// goes with him. A room whose pack hasn't got the row (the extinguisher was carried there): nothing to see.
void Look(PPCContext& ctx, uint8_t* base, int i, uint32_t man, int row) {
  Spray& s = g_spray[i];
  const float yaw = RdF(base + man + 276), x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  if (s.row != row) {
    s.row = row, s.spot = -1;
    if (row) PlaySe(base, kSe, 0, x, y, z, false);
  }
  if (!row) return;
  const std::vector<FxSpot>& fx = Cur().fx;
  if (s.spot >= int(fx.size()) || (s.spot >= 0 && fx[size_t(s.spot)].row != row)) s.spot = -1;
  for (size_t k = 0; k < fx.size() && s.spot < 0; ++k) {
    bool free = fx[k].row == row && !FxPlaying(ctx, base, fx[k].slot, fx[k].id);
    for (const Spray& o : g_spray) free = free && o.spot != int(k);
    if (free) s.spot = int(k);
  }
  if (s.spot < 0) return;
  const FxSpot& f = fx[size_t(s.spot)];
  const float fx_x = x + 3.0f * FacingX(yaw), fx_y = y - 10.0f, fx_z = z + 3.0f * FacingZ(yaw);
  if (FxPlaying(ctx, base, f.slot, f.id)) FxMove(ctx, base, f.slot, f.id, fx_x, fx_y, fx_z, yaw + 3.14159265f);
  else FxAt(ctx, base, f.slot, f.id, fx_x, fx_y, fx_z, yaw + 3.14159265f);
}

void Fire(const uint8_t* base, uint32_t man, bool high) {
  const float face = RdF(base + man + 276), yaw = face + (float(RoomRand() % 2001) / 1000.0f - 1.0f) * 0.2f, speed = high ? 1.44f : 0.8f;
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  g_shots.push_back({man, x + 8.4f * FacingX(face), y, z + 8.4f * FacingZ(face), speed * FacingX(yaw), speed * FacingZ(yaw), yaw, 28});
}

// Whom a shot passes by [C 16.2]: a man in a pair (but not one who only stands, walks, runs or strikes with his weapon), and one HCTP's acts
// make invincible: a fall. Not asked: whether he lies, climbs or is busy with an object of the room. [OURS: on a vehicle, in an entrance]
bool PassedBy(uint8_t* base, uint32_t man, const FState& st) {
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  if (act >= 15000 && act < 16000) return !((act >= 15020 && act <= 15070) || (act >= 15110 && act <= 15150));
  if (st.pose == Pose::Fall || st.pose == Pose::Entrance || Covered(base, man)) return true;
  float x, y, z;
  if (RiderPlace(man, &x, &y, &z)) return true;
  return Slot(base, Rd32(base + man + 96)) >= 0;
}

// -> the shot is gone (he plays the act already: it flies on)
bool Hits(PPCContext& ctx, uint8_t* base, const Shot& s, uint32_t man, int i) {
  // (the way to where it came from against the way he faces; the sides are the other way round than with a thrown weapon)
  const float rel = std::remainder(RdF(base + man + 276) - (s.yaw + 3.14159265f), 6.2831853f), off = std::fabs(rel);
  const uint32_t act = off <= 0.785398f ? 300 : off >= 2.356194f ? 370 : rel > 0 ? 391 : 390;
  const bool three = act == 300 || act == 370;
  if (ReactsWith(base, man) == act) return false;
  // (a shot in the update after another hit him flies on and may take him in the next: the act start's re-base onto his body hasn't been done
  // yet, and a second start put him back where his last act began, 2.3 in one update [C tm6_spray6 u 2458])
  const uint32_t frame = Rd32(base + kMatchFrames) + 1;
  if (g_struck[i] && frame - g_struck[i] <= 1) return false;
  g_struck[i] = frame;
  const uint32_t variant = three ? uint32_t(RoomRand() % 3) : 0;
  LetGoOfWeapon(ctx, base, man);
  const HitAct plays = React(ctx, base, man, act, variant, variant);
  UpdateLogNote(fmt::format("extinguisher: a shot of fighter {} hits fighter {} (off {:.2f}): act {} kind {} (HCTP's {}){}", Slot(base, s.by), i, rel, plays.act, plays.kind, act,
                            plays.act ? "" : " (no motion)"));
  return true;
}

void Shots(PPCContext& ctx, uint8_t* base) {
  if (g_shots_room != g_cur) g_shots.clear(), g_shots_room = g_cur;
  for (Shot& s : g_shots) {
    s.x += s.vx, s.z += s.vz, --s.left;
    for (int i = 0; i < 8 && s.left > 0; ++i) {
      const uint32_t man = RoomChar(base, uint32_t(i));
      const FState& st = State(i);
      if (!man || man == s.by || st.f != man || PassedBy(base, man, st)) continue;
      const float dx = RdF(base + man + 288) - s.x, dy = RdF(base + man + 292) - s.y, dz = RdF(base + man + 296) - s.z;
      if (dx * dx + dy * dy + dz * dz >= 49.0f) continue;
      if (Hits(ctx, base, s, man, i)) s.left = 0;
    }
  }
  std::erase_if(g_shots, [](const Shot& s) { return s.left <= 0; });
}

}  // namespace

bool Sprayer(uint8_t* base, uint32_t man) {
  const uint32_t weapon = HeldRoomWeapon(base, man);
  // (without HCTP's motions for it, an older set: 2011's extinguisher in everything, never both sprays)
  return weapon && Rd32(base + weapon + 1156) == kType && svr2011::HctpWeaponMotion(base, kHigh, kType) == 2;
}

void SprayAsked(int slot) {
  if (slot >= 0 && slot < 8) g_spray[slot].asked = true;
}

void Sprays(PPCContext& ctx, uint8_t* base) {
  Shots(ctx, base);
  for (int i = 0; i < 8; ++i) {
    Spray& s = g_spray[i];
    const uint32_t man = RoomChar(base, uint32_t(i));
    const uint32_t weapon = man && Sprayer(base, man) ? HeldRoomWeapon(base, man) : 0;
    const bool asked = s.asked;
    s.asked = false;
    if (!weapon || s.weapon != weapon) s = {}, s.weapon = weapon;
    if (!weapon) continue;
    const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
    const int way = ArmedWalkWay(ctx, base, man);
    int used = 0;
    if (act == kHigh) {
      s.low = 0;
      if (++s.high % 5 == 0) Fire(base, man, true);
      used = 2;
    } else if (way >= 0 && way != 100) {
      s.high = 0;
      const bool stopped = DoorSceneActive() || PadHeld(man), com = ComputerMan(base, man);
      if (!stopped && (com ? asked && !s.low : (Pressed(base, man) & kButtonX) != 0)) s.low = 30;
      const bool held = !stopped && !com && (State(i).buttons & kButtonX);
      const bool beat = s.low > 0 && (s.low & 7) == 1, chance = held && RoomRand() % 8 == 0;
      if (beat || chance) Fire(base, man, false);
      used = s.low > 0 || held;
      if (s.low > 0) --s.low;
    } else {
      s.low = s.high = 0;
    }
    Look(ctx, base, i, man, !used ? 0 : act == kHigh ? kHighRow : kLowRow);
    const int n = WeaponSlot(base, weapon);
    if (!used || n < 0 || n >= 72) continue;
    Tank& t = g_tank[n];
    if (t.weapon != weapon) t = {weapon};
    if ((t.units -= used) > 0) continue;
    t.units = kFull, s.low = s.high = 0;
    const uint32_t foe = Rd32(base + man + 2224);
    const float yaw = foe ? same::atan2(-(RdF(base + foe + 288) - RdF(base + man + 288)), -(RdF(base + foe + 296) - RdF(base + man + 296)))
                          : RdF(base + man + 276);
    const bool thrown = ThrowHeldWeapon(ctx, base, i, kThrow, yaw);
    if (!thrown) LetGoOfWeapon(ctx, base, man), Stand(ctx, base, man, true, "his extinguisher is empty");  // (2011 has no throw for it)
    UpdateLogNote(fmt::format("extinguisher: fighter {}'s is empty: {}", i, thrown ? "thrown" : "let go"));
  }
}

uint32_t SpraySum(const uint8_t* base) {
  Sum sum;
  for (int i = 0; i < 8; ++i) sum.All(g_spray[i].low, g_spray[i].high, g_spray[i].asked);
  for (const Tank& t : g_tank) sum.Add(t.weapon ? t.units : 0);
  for (const Shot& s : g_shots) sum.All(Who(base, s.by), s.x, s.y, s.z, s.vx, s.vz, s.left);
  return sum.v;
}

}  // namespace svr2011::hctp
