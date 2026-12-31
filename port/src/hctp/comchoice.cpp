// What a computer man chooses to do in HCTP's rooms, where that isn't 2011's way [C re_play_rules.md 17.27]: a weapon to fetch, to hurl or to put
// down, another opponent, the helicopter, a cover to break up. HCTP draws once, 0-99, each time his last command is over and he can act; what the
// draw leaves over is walking and fighting, and that stays 2011's AI's (docs/CPU_AI.md). His buttons and stick go by the same word as follow.cpp's
// steering. Not in another game's rooms. (written 25 Dec, potential, not run)
// With the option for the normal moves on, all that 2011's computer does itself stays its own - weapons, whips, whom it fights, covers to break up:
// one of the two decides, never both (Main, 25 Dec). Of the below only what 2011 has nothing for is left then: the cardboard boxes in his way, the helicopter.
#include "hctp/hctp.h"

#include "backstage_normal.h"
#include "weapon_mods.h"

REX_EXTERN(__imp__sub_8218E990);
REX_EXTERN(sub_82191A98);  // (the slot of the weapon a man could pick up, -1 none)

namespace svr2011::hctp {

namespace {

constexpr uint32_t kSide = 1800, kGone = 446, kWeapon = 1828, kTarget = 2224, kDifficulty = 0x82E3DE00 + 10342;
// (a walk to his man lasts 150 updates at most; he is there - nearer than 16 and facing him - and stands 15 more: then the next draw. The other
// man's state or distance doesn't end it [C 17.27 point 8])
constexpr int kThink = 150, kThere = 15;
constexpr int kFetchMax = 1000, kPressMax = 90, kBreakMax = 300;                 // [ours] a safe end for each
constexpr int kHeliMax = 1000,  // (HCTP's: the walk and the wait together)
              kLegMax = 400, kRideMax = 2400;
constexpr int kBoxesMax = 300, kBoxesAgain = 600;                               // [ours]
constexpr float kHeliX = 36.5f, kHeliZ = -458.0f;  // (HCTP's 50, 150; the room's place 86.5 - x, -308 - z)

enum class Does : uint8_t { Nothing, Fetch, Boxes, Whip, Heli, HeliMove, HeliRide, HeliDive, HeliOff };
struct Choice {
  uint32_t f = 0;
  Does does = Does::Nothing;
  int t = 0, press = 0, leg = 0, leg_t = 0;
  int wait = 0;        // (after a strike: updates before he may draw)
  int think = 0;       // (updates since the last draw)
  int there = 0;       // (of them: at his man, facing him)
  bool busy = true;    // (he couldn't act at the last update)
  int clear_t = 0;     // (breaking up a cover: the straight way looked at again when 0)
  bool clear = false;
  int break_t = 0;
  uint32_t weapon = 0;
  bool back = false;   // (the boxes: too near for a run, a few steps back first)
  uint32_t boxes_next = 0;
  uint32_t throw_next = 0;  // (test aid HCTP_THROW alone)
  int way = 0;         // (the whip: the stick on the pad, 0..7)
};
Choice g_choice[8];
const AtMatchStart g_fresh_choice([] { Fresh(g_choice); });

void Say(int i, const std::string& s) { UpdateLogNote(fmt::format("com: fighter {} {}", i, s)); }

struct Spot {
  float x, y, z;
};
Spot At(const uint8_t* base, uint32_t o) { return {RdF(base + o + 288), RdF(base + o + 292), RdF(base + o + 296)}; }
float Gap(const Spot& a, const Spot& b) { return same::hypot(a.x - b.x, a.z - b.z); }

uint32_t Man(const uint8_t* base, int k) { return RoomChar(base, uint32_t(k)); }
bool Enemy(const uint8_t* base, uint32_t f, uint32_t o) {
  return o && o != f && !base[o + kGone] && Rd32(base + o + kSide) < 7 && Rd32(base + o + kSide) != Rd32(base + f + kSide);
}

struct Field {
  int men = 0;
  bool teams = false;
};
// (HCTP's Slobber Knocker ANYWHERE: its computer men choose as one on one, whoever waits or is beaten - the lists and waits for three and more belong
// to the rules 0x11 to 0x16 only [C re_play_rules.md 17.27, 17.19])
Field Men(const uint8_t* base) {
  if (AnywhereOwn()) return {2, false};
  Field n;
  int side[7] = {};
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k); m && Rd32(base + m + kSide) < 7 && !SpecialReferee(base, m)) ++n.men, n.teams |= ++side[Rd32(base + m + kSide)] > 1;
  return n;
}

// -- Another opponent (ResetTarget3 to 6, 12.5) --------------------------------------------------------------------
bool Targeted(const uint8_t* base, uint32_t o) {
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k); m && m != o && !base[m + kGone] && Rd32(base + m + kTarget) == o) return true;
  return false;
}

// (as the game's own, sub_827FB668; its AI takes +2224 over at the start of its next update, sub_827FB798)
void SetTarget(uint8_t* base, uint32_t f, int i, int to, const char* why) {
  const uint32_t o = Man(base, to);
  if (!o || Rd32(base + f + kTarget) == o) return;
  Wr32(base + f + 2220, uint32_t(to)), Wr32(base + f + kTarget, o), Wr32(base + f + 2228, uint32_t(to)), Wr32(base + f + 2232, 0xFFFFFFFFu);
  Say(i, fmt::format("turns to fighter {} ({})", to, why));
}

void ResetTarget(uint8_t* base, uint32_t f, int i, uint32_t now, int way) {
  const Spot me = At(base, f);
  std::vector<int> free;
  int nearest = -1, grappling = -1, met = -1;
  float best = 1e9f;
  for (int k = 0; k < 8; ++k) {
    const uint32_t o = Man(base, k);
    if (!Enemy(base, f, o) || o == now) continue;
    const float d = Gap(me, At(base, o));
    if (d < best) best = d, nearest = k;
    if (!Targeted(base, o) && (way == 5 || d < 70.0f)) free.push_back(k);
    if (State(k).paired && grappling < 0) grappling = k;
    if (Targeted(base, o) && d < 16.0f && met < 0) met = k;
  }
  int to = nearest;
  if ((way == 4 || way == 5) && !free.empty()) to = way == 5 ? free.front() : free[size_t(RoomRand()) % free.size()];
  if (way == 6) to = grappling >= 0 ? grappling : met >= 0 ? met : nearest;
  if (to >= 0) SetTarget(base, f, i, to, way == 3 ? "the nearest other" : way == 4 ? "one nobody fights, near" : way == 5 ? "one nobody fights" : "one in a fight");
}

// The man who covers somebody now, if it is k (another enemy's cover is broken up, 17.27 point 5).
bool Covers(const uint8_t* base, int k) {
  const uint32_t under = State(k).paired ? State(k).partner : 0;
  return under && Covered(base, under);
}

// -- Weapons (17.11, 17.27 point 3) --------------------------------------------------------------------------------
bool Tyre(const uint8_t* base, uint32_t w) { return svr2011::RoomsWeaponIs(Rd32(base + w + 80), "hctp_hubcap"); }

// (room 32: the locker door isn't fetched while the wall 430 stands, 17.11)
bool WallStands() {
  if (Cur().number == 32)
    for (const Prop& p : Cur().props)
      if (p.hid == 430) return p.state < 2;
  return false;
}

// Room 33: on one of the four poles (HCTP's act 12009, from the first step up). For a man below he counts as one who hangs from the
// helicopter (17.27 point 2); any other height doesn't.
bool OnPole(uint32_t o) {
  if (Cur().number == 33)
    for (const Pole& p : g_poles)
      if (p.who == o && !p.step) return true;
  return false;
}
bool UpHigh33(uint32_t o) { return Cur().number == 33 && (g_heli.rider == o || OnPole(o)); }

// Locked in a grapple: in 2011 only the lock-up. (53, 56, 220 and 234 are not: the one who tries a grapple, alone, just before
// the move itself: 2837 of 2837 in the kept logs [C].)
bool Locked(int k) { return State(k).act >= 21100 && State(k).act < 21300; }

// Staggering: 284, where a pull-up or a move leaves him standing (298 of 298 [C logs]); 511 to 514 as in HCTP, not seen here. Or groggy by HCTP's flag.
bool Groggy(const FState& st) { return !st.paired && (st.act == 284 || (st.act >= 511 && st.act <= 514) || GroggyAct(st.act)); }

// The nearest lying one within `reach` and 15 of his height: not in the cage of room 30.
uint32_t Lies(PPCContext& ctx, uint8_t* base, const Spot& me, float reach, bool tyre) {
  uint32_t found = 0;
  for (uint32_t k = 0; k < 72; ++k) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
    if (!w || HeldWeapon(base, k)) continue;
    const uint32_t act = Rd32(base + w + 212), type = Rd32(base + w + 1156);
    if ((act != 15000 && act != 15010 && act != 15300) || type == 23) continue;
    if (tyre && !Tyre(base, w)) continue;
    if (type == 5 && WallStands()) continue;
    const Spot at = At(base, w);
    if (std::fabs(at.y - me.y) > 15.0f) continue;
    if (int side = 0; Cur().number == 30 && CageCell(w, base, &side) == 1) continue;
    const float d = Gap(at, me) + (act == 15300 && (type == 5 || type == 11) ? 60.0f : 0.0f);
    if (d >= reach) continue;
    const auto saved = ctx;
    ctx.r3.u64 = w;
    __imp__sub_8218E990(ctx, base);  // (the game's own: whether it can be picked up at all)
    const bool can = ctx.r3.u32 != 0;
    ctx = saved;
    if (can) reach = d, found = w;
  }
  return found;
}

// (the game's own answer, as for a player's press: the nearest within 15 and its own reach, on his height)
bool InReach(PPCContext& ctx, uint8_t* base, uint32_t f) {
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_82191A98(ctx, base);
  const uint32_t slot = ctx.r3.u32;
  ctx = saved;
  return slot < 72;
}

bool Fetches(PPCContext& ctx, uint8_t* base, Choice& c, int i, uint32_t f, const FState& st, uint32_t* word) {
  const int slot = WeaponSlot(base, c.weapon);
  const char* over = st.weapon                                    ? "has it"
                     : slot < 0 || HeldWeapon(base, uint32_t(slot)) ? "somebody else has it"
                     : c.t > kFetchMax || c.press > kPressMax      ? "can't get it"
                                                                   : nullptr;
  if (over) {
    Say(i, fmt::format("fetching a weapon: {}", over));
    return false;
  }
  const Spot me = At(base, f), at = At(base, c.weapon);
  const float d = Gap(me, at);
  // (at it: the stick let go, then the button if the game would let him pick it up from there, a step nearer in between. Not by a distance
  // of our own: a lying can keeps him 6 away, and with 3 no computer man ever got one [C m31_start30 u 3650-4060, all kept logs])
  const int turn = d < 15.0f ? ++c.press % 16 : 15;
  if (turn < 8) *word = turn >= 2 && InReach(ctx, base, f) ? kButtonA : 0;
  else *word = d > 1.0f ? ComPush(ctx, base, at.x - me.x, at.z - me.z, d > 60.0f) : 0;
  return true;
}

// -- The cardboard boxes of room 30 (17.11) ------------------------------------------------------------------------
// HCTP: on his way to his man with their wall (byte DA) before him he goes for them at a run and strikes; only a running strike or a man
// whipped into them brings them down. Here: they stand across the straight way to him, within 25.
const Prop* Boxes() {
  if (Cur().number == 30)
    for (const Prop& p : Cur().props)
      if (p.hid == 202) return p.state == 0 && p.has_box && !p.off ? &p : nullptr;
  return nullptr;
}
float Off(const Prop& p, float x, float z) {
  return same::hypot(std::max({p.box[0] - x, 0.0f, x - p.box[1]}), std::max({p.box[4] - z, 0.0f, z - p.box[5]}));
}
bool Across(const Prop& p, const Spot& a, const Spot& b) {
  if (Off(p, a.x, a.z) > 25.0f || std::fabs(a.y - b.y) > 5.0f) return false;
  for (int k = 1; k < 32; ++k)
    if (Off(p, a.x + (b.x - a.x) * float(k) / 32.0f, a.z + (b.z - a.z) * float(k) / 32.0f) <= 2.0f) return true;
  return false;
}
bool BoxesWay(PPCContext& ctx, uint8_t* base, Choice& c, int i, uint32_t f, const FState& st, uint32_t* word) {
  const Prop* p = Boxes();
  if (!p || ++c.t > kBoxesMax) {
    Say(i, p ? "leaves the cardboard boxes" : "has the cardboard boxes down");
    return false;
  }
  const Spot me = At(base, f);
  const float dx = (p->box[0] + p->box[1]) / 2 - me.x, dz = (p->box[4] + p->box[5]) / 2 - me.z, d = Off(*p, me.x, me.z);
  if (d < 6.0f && st.pose != Pose::Run) c.back = true;
  if (d > 16.0f || c.t % 100 == 99) c.back = false;
  *word = c.back ? ComPush(ctx, base, -dx, -dz, false) : ComPush(ctx, base, dx, dz, true) | (d < 9.0f && st.pose == Pose::Run ? kButtonX : 0);
  return true;
}

// -- The whip into a wall (17.10, 17.27 point 4) -------------------------------------------------------------------
bool Inside(const WhipFloor& w, const Spot& me) {
  bool plus = false, minus = false;
  for (int k = 0; k < 3; ++k) {
    const float *a = &w.at[2 * k], *b = &w.at[2 * ((k + 1) % 3)];
    const float side = (b[0] - a[0]) * (me.z - a[1]) - (b[1] - a[1]) * (me.x - a[0]);
    (side < 0.0f ? minus : plus) = true;
  }
  return !(plus && minus);
}
// The stick on the pad (4 up the picture, 6 right, 0 down, 2 left) that the floor under him gives, -1 none.
int WhipWay(const Spot& me) {
  for (const WhipFloor& w : Cur().whip_floors) {
    if (std::fabs(w.y - me.y) > 5.0f) continue;
    if (!Inside(w, me)) continue;
    if (w.way == 255) return RoomRand() & 1 ? 4 : 0;
    constexpr int kPad[] = {3, 2, 1, 0, 7, 6, 5, 4};  // (247 .. 254)
    return kPad[w.way - 247];
  }
  return -1;
}
// 2011's AI whips by itself too. Where HCTP has its own row for it (he free and empty-handed, his man near and up, a direction under him) only the
// draw decides: the button is taken out of the AI's word (follow.cpp). Without a direction HCTP has a general whip, 5 %: 2011's stays.
bool OnWhipFloor(const Spot& me) {
  for (const WhipFloor& w : Cur().whip_floors)
    if (std::fabs(w.y - me.y) <= 5.0f && Inside(w, me)) return true;
  return false;
}
// Up to him, the whip's button, and the stick held that way until he lets go (AimWhip and WhipStick read it).
bool WhipsHim(PPCContext& ctx, uint8_t* base, Choice& c, int i, uint32_t f, uint32_t o, const FState& st, uint32_t* word) {
  constexpr int kWhipMax = 240, kReachMax = 90;
  const uint32_t stick = (0x80u | uint32_t(c.way) << 4) << 16;
  if (st.pose == Pose::PairDrive) return *word = stick, ++c.t < kWhipMax;
  if (!OnFeet(st.pose) || st.paired || OurAct(base, f) || ++c.t > kReachMax) return false;
  const Spot me = At(base, f), at = At(base, o);
  if (Gap(me, at) > 8.0f) *word = ComPush(ctx, base, at.x - me.x, at.z - me.z, false);
  else *word = ++c.press % 20 < 4 ? stick | kButtonB : 0;
  return true;
}

// -- The helicopter (17.27 point 2) --------------------------------------------------------------------------------
int HeliFrame() {
  if (Cur().heli.empty()) return -1;
  return int(std::fmod(float(Cur().heli_t) / 2.0f, std::max(1.0f, Cur().heli.back()[0])));
}
bool HeliThere() {
  const int t = HeliFrame();
  return Cur().number == 33 && t >= 0 && !g_heli.rider && !g_heli.free && (t < 960 || (t >= 1700 && t < 2780));
}

// (IsAiteMuku 0x2bedb0: within 45 degrees of his own way when nearer than 10, else 22.5)
bool Faces(const uint8_t* base, uint32_t f, const Spot& me, const Spot& at, float d) {
  const float yaw = RdF(base + f + 276);
  return (at.x - me.x) * FacingX(yaw) + (at.z - me.z) * FacingZ(yaw) >= (d < 10.0f ? 0.7071f : 0.9239f) * d;
}

bool HeliWay(PPCContext& ctx, uint8_t* base, Choice& c, int i, uint32_t f, uint32_t o, uint32_t* word) {
  const Spot me = At(base, f);
  if (g_heli.rider == f) {
    if (c.does == Does::Heli || c.does == Does::Nothing || c.does == Does::Fetch) c.does = Does::HeliMove, c.t = c.leg_t = 0, c.there = 0;
    const int oi = Slot(base, o);
    const Spot at = At(base, o);
    const float d = Gap(me, at);
    // (his moves up there are the walk's commands: to him, over 15 updates after he is there, 150 at most; the one past him 75. c.leg_t: this one's length)
    if (c.does == Does::HeliMove && (c.there || (d < 16.0f && Faces(base, f, me, at, d)))) ++c.there;
    if (c.does == Does::HeliMove && (++c.t >= c.leg_t || c.there > kThere)) {
      int r = RoomRand() % 100;
      const auto takes = [&](int w) { return (r -= w) < 0; };
      const bool lying = oi >= 0 && Lying(State(oi).pose);
      c.t = c.there = 0, c.leg_t = RoomRand() % 100 < (d <= 35.0f ? 17 : 33) ? 75 : kThink;
      if (OnPole(o)) {  // (one on a pole: no dive, no ride)
        if (takes(40) && Men(base).men > 2) ResetTarget(base, f, i, o, 4);
      } else if (lying && d <= 35.0f) c.does = Does::HeliDive;
      else if (lying) c.does = Does::HeliRide;
      else if (d <= 35.0f ? takes(20) : false) c.does = Does::HeliDive;
      else if (d > 35.0f && takes(20)) c.does = Does::HeliRide;
      else if (takes(d <= 35.0f ? 20 : 30) && Men(base).men > 2) ResetTarget(base, f, i, o, 4);
      if (c.does == Does::HeliDive) Say(i, "dives from the helicopter");
      if (c.does == Does::HeliRide) c.leg = c.leg_t = 0, Say(i, "flies his four points with the helicopter");
    }
    ++c.press;
    if (c.press > kRideMax && c.does != Does::HeliOff) c.does = Does::HeliOff, Say(i, "has been up long enough");
    switch (c.does) {
      case Does::HeliDive:
        *word = ++c.t % 16 < 4 ? kButtonX : 0;
        if (c.t > 90) c.does = Does::HeliMove, c.t = c.leg_t = c.there = 0;  // (not possible from there)
        break;
      case Does::HeliRide: {
        const float x = c.leg & 1 ? 16.5f : 236.5f, z = -388.0f;  // (HCTP's -150 and 70, 80)
        if (std::fabs(x - me.x) < 15.0f || ++c.leg_t > kLegMax) c.leg_t = 0, ++c.leg;
        if (c.leg >= 4) c.does = Does::HeliOff, c.t = 0;
        *word = ComPush(ctx, base, x - me.x, z - me.z, false);
        break;
      }
      case Does::HeliOff: *word = ++c.t % 16 < 4 ? kButtonY : 0; break;
      default: *word = d > 4.0f ? ComPush(ctx, base, at.x - me.x, at.z - me.z, false) : 0; break;
    }
    return true;
  }
  if (c.does != Does::Heli) return false;
  if (const FState& st = State(i); !OnFeet(st.pose) || st.paired || OurAct(base, f)) return false;  // (something has him: over)
  const float dx = kHeliX - me.x, dz = kHeliZ - me.z, d = same::hypot(dx, dz);
  if (!HeliThere() || ++c.t > kHeliMax) {
    Say(i, "leaves the helicopter be");
    return false;
  }
  if (d > 2.5f) return *word = ComPush(ctx, base, dx, dz, d > 60.0f), true;
  *word = 0;
  if (const int at = HeliFrame(); at >= 220 && at < 960 && HeliGrab(ctx, base, f, i, me.x, me.z)) c.press = 0, Say(i, "is on the helicopter's ladder");
  return true;
}

// -- The draw ------------------------------------------------------------------------------------------------------
enum class Foe : uint8_t { Up, Lying, Busy, Covers, IsCovered, Other };

bool MayHeli(Foe foe, int band, const Spot& me, const Spot& at) {
  return HeliThere() && std::fabs(at.y - me.y) <= 5.0f && same::hypot(me.x - kHeliX, me.z - kHeliZ) <= 120.0f &&
         (band == 3 || (band > 0 && foe != Foe::Lying && foe != Foe::Busy));
}
void ToHeli(Choice& c, int i) {
  c.does = Does::Heli, c.t = c.leg_t = 0;
  Say(i, fmt::format("goes for the helicopter (its frame {})", HeliFrame()));
}

void Draw(PPCContext& ctx, uint8_t* base, Choice& c, int i, uint32_t f, uint32_t o, int oi, Foe foe, float d, int band, bool level, bool behind, const Field& n) {
  const Spot me = At(base, f), at = At(base, o);
  const uint32_t own = HeldRoomWeapon(base, f);
  const bool armed = Rd32(base + f + kWeapon) < 72, others = n.men > 2;
  int r = RoomRand() % 100;
  const auto takes = [&](int w) { return (r -= w) < 0; };
  const auto hurl = [&](const char* why) {
    if (own && ThrowHeldWeapon(ctx, base, i, 15090, YawToward(at.x - me.x, at.z - me.z))) Say(i, fmt::format("hurls his weapon at fighter {}: {}", oi, why));
  };
  const auto fetch = [&](float reach, bool tyre) {
    if (const uint32_t w = Lies(ctx, base, me, reach, tyre)) {
      c.does = Does::Fetch, c.weapon = w, c.t = c.press = 0;
      Say(i, fmt::format("goes for weapon {} at ({:.0f} {:.0f})", Rd32(base + w + 80), At(base, w).x, At(base, w).z));
    }
  };
  const auto sprays = [&] {
    if (takes(70)) SprayAsked(i);
    else if (takes(20)) hurl("the extinguisher");
  };
  if (UpHigh33(o) && !UpHigh33(f)) {
    const bool tyre = own && Tyre(base, own);
    if (!armed) {
      if (takes(50)) return fetch(400.0f, true);
    } else if (takes(tyre ? (std::fabs(at.y - me.y) > 5.0f ? 100 : 30) : 50)) {
      return hurl("he is up high");
    }
    if (others && takes(20)) ResetTarget(base, f, i, o, 4);
    return;
  }
  if (armed && (Cur().number == 30 || Cur().number == 31) && at.y < me.y - 20.0f) return hurl("he is up high");
  if (!level) return;  // (the way to his height comes first: follow.cpp)
  if (armed) {
    if (foe == Foe::Lying && (svr2011::HctpBigDown(base, o) || svr2011::HctpAfterSpecial(base, o, f))) return hurl("he is badly down");
    // (room 34's own list comes before the others: the extinguisher's row is for any man within 35, the tyre's for one far off and not lying)
    if (own && Cur().number == 34 && Sprayer(base, f) && d <= 35.0f) return sprays();
    if (own && Cur().number == 34 && Tyre(base, own) && band == 3) {
      if (foe != Foe::Lying) return takes(50) ? hurl("a tyre from afar") : void();
      if (others && takes(20)) ResetTarget(base, f, i, o, 4);
      return;
    }
    if (others && foe == Foe::Busy && !Locked(oi)) {
      if (takes(20)) return ResetTarget(base, f, i, o, 3);
      if (takes(30)) return ResetTarget(base, f, i, o, 4);
      return;
    }
    if (others && foe == Foe::Busy) {
      if (d <= 25.0f && takes(30)) return LetGoOfWeapon(ctx, base, f), Say(i, "puts his weapon down");
      if (takes(d <= 25.0f ? 30 : 35)) return ResetTarget(base, f, i, o, 3);
      if (takes(d <= 25.0f ? 20 : 15)) return ResetTarget(base, f, i, o, 4);
      return;
    }
    if (others && n.teams && foe == Foe::IsCovered) {
      if (takes(50)) return ResetTarget(base, f, i, o, 3);
      if (takes(20)) return ResetTarget(base, f, i, o, 4);
      if (takes(10)) return ResetTarget(base, f, i, o, 5);
      return;
    }
    if (own && Sprayer(base, f) && d <= 35.0f && foe != Foe::Busy) sprays();
    return;
  }
  if (foe == Foe::Covers) return;
  // (empty-handed. The weights that change the target first, then the weapon, then the helicopter)
  struct Weights {
    int r3, r4, r5, r6;
  };
  Weights w = {};
  if (others) {
    if (foe == Foe::Busy) {
      if (n.teams) w = band == 0 ? Weights{10, 10, 0, 0} : band < 3 ? Weights{35, 0, 0, 0} : Weights{};
      else w = band == 0 ? Weights{20, 35, 10, 0} : band < 3 ? Weights{10, 25, 0, 0} : Weights{};
    } else if (foe == Foe::Lying) {
      if (n.teams) w = band == 0 ? Weights{5, 5, 0, 0} : band < 3 ? Weights{5, 5, 0, 10} : Weights{10, 10, 0, 20};
      else w = band == 0 ? Weights{5, 5, 0, 0} : band < 3 ? Weights{10, 20, 5, 0} : Weights{15, 25, 5, 0};
    } else if (foe == Foe::IsCovered && n.teams) {
      w = band == 0 ? Weights{0, 80, 20, 0} : band == 1 ? Weights{0, 70, 10, 0} : Weights{0, 60, 20, 0};
    }
  }
  if (w.r3 && takes(w.r3)) return ResetTarget(base, f, i, o, 3);
  if (w.r4 && takes(w.r4)) return ResetTarget(base, f, i, o, 4);
  if (w.r5 && takes(w.r5)) return ResetTarget(base, f, i, o, 5);
  if (w.r6 && takes(w.r6)) return ResetTarget(base, f, i, o, 6);
  const bool stock = SpecialsInStock(base, f, nullptr) > 0;
  if (band == 0 && (foe == Foe::Up || Groggy(State(oi))) && Cur().number != 35 && (!stock || (behind && d < 12.0f)))
    if (const int way = WhipWay(me); way >= 0) {
      if (takes(30)) c.does = Does::Whip, c.way = way, c.t = c.press = 0, Say(i, fmt::format("whips fighter {}, the pad's way {}", oi, way));
      return;
    }
  const bool may = band == 3 || (band > 0 && (foe == Foe::Lying || (foe == Foe::Up && !stock) || (foe == Foe::Busy && others)));
  if (may && Cur().number != 35 && takes(10)) return fetch(60.0f, false);
  if (MayHeli(foe, band, me, at) && takes(30)) ToHeli(c, i);
}

}  // namespace

bool ComChooses(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t o, int oi, bool steered, uint32_t* word) {
  Choice& c = g_choice[i];
  if (Cur().game || !HctpArenaLive(base) || i < 0 || oi < 0) return false;
  const bool moves = svr2011::BackstageNormalActive(base);  // (the option for the normal moves)
  if (c.f != f) c = {f};
  const FState& st = State(i);
  *word = 0;
  // (another enemy covers somebody: looked at every update; the nearest such within 200 is his man now, and what he was doing is over)
  if (const Field all = Men(base); !moves && all.men > 2 && !Covers(base, oi) && OnFeet(st.pose) && !st.paired && !OurAct(base, f) && g_heli.rider != f) {
    int to = -1;
    float best = 200.0f;
    for (int k = 0; k < 8; ++k)
      if (const uint32_t m = Man(base, k); Enemy(base, f, m) && m != o && Covers(base, k))
        if (const float d = Gap(At(base, f), At(base, m)); d < best) best = d, to = k;
    if (to >= 0) return c.does = Does::Nothing, c.busy = true, SetTarget(base, f, i, to, "he covers somebody"), false;
  }
  if (HeliWay(ctx, base, c, i, f, o, word)) return true;
  if (c.does == Does::Whip) {
    if (WhipsHim(ctx, base, c, i, f, o, st, word)) return true;
    c.does = Does::Nothing, c.busy = true, *word = 0;
  }
  if (g_heli.rider != f && c.does != Does::Nothing && c.does != Does::Fetch && c.does != Does::Boxes) c.does = Does::Nothing;
  const bool free = OnFeet(st.pose) && !st.paired && !OurAct(base, f) && !Arriving(f) && !RideLabel(f, i);
  if (!free) {
    // (he picks it up, or something has him: what he was doing is over)
    const uint32_t act = st.act;
    if (c.does == Does::Fetch && (act == 15080 || act == 15085 || st.weapon) && ++c.t < kFetchMax) return true;
    c.does = Does::Nothing, c.break_t = 0;
    if (st.pose == Pose::Strike || st.pose == Pose::RunStrike || st.pose == Pose::WeaponStrike || st.pose == Pose::PairDrive) {
      const int level = base[kDifficulty], men = Men(base).men;
      c.wait = men > 2 ? (level == 0 ? 30 : level == 1 ? 5 : 0) : level == 0 ? 15 : 0;
    }
    c.busy = true;
    return false;
  }
  if (c.does == Does::Fetch) {
    if (Fetches(ctx, base, c, i, f, st, word)) return ++c.t, true;
    c.does = Does::Nothing, c.busy = true;
  }
  if (c.does == Does::Boxes) {
    if (BoxesWay(ctx, base, c, i, f, st, word)) return true;
    c.does = Does::Nothing, c.busy = true;
  }
  const Field n = Men(base);
  const Spot me = At(base, f);
  const Spot at = At(base, o);
  // (test aid SVR2011_TEST_HCTP_FETCH=<fighter>: from match frame 300 on that computer man, while he has none, goes for the nearest
  // weapon within 400 by his own choice above - for a door scene with a weapon in another man's hand)
  static const char* fetch = std::getenv("SVR2011_TEST_HCTP_FETCH");
  if (fetch && std::atoi(fetch) == i && !st.weapon && Rd32(base + kMatchFrames) >= 300)
    if (const uint32_t w = Lies(ctx, base, me, 400.0f, false)) {
      c.does = Does::Fetch, c.weapon = w, c.t = c.press = 0;
      Say(i, "test: goes for a weapon");
      return Fetches(ctx, base, c, i, f, st, word);
    }
  // (test aid SVR2011_TEST_HCTP_THROW=1: a computer man throws the weapon he holds at his man within 30, a rider too - again after 150 updates at the earliest; the
  // same name in SYM's rooms, sym-code)
  static const char* throws = std::getenv("SVR2011_TEST_HCTP_THROW");
  if (throws && *throws == '1' && HeldRoomWeapon(base, f) && Rd32(base + kMatchFrames) >= c.throw_next && Gap(me, at) <= 30.0f) {
    c.throw_next = Rd32(base + kMatchFrames) + 150;
    Spot to = at;
    SeatedBody(o, &to.x, &to.z);
    if (ThrowHeldWeapon(ctx, base, i, 15090, YawToward(to.x - me.x, to.z - me.z))) return Say(i, fmt::format("test: throws his weapon at fighter {}", oi)), false;
  }
  const float d = Gap(me, at);
  const bool level = std::fabs(at.y - me.y) <= 5.0f;
  if (!moves && n.men > 2 && Covers(base, oi) && level && Enemy(base, f, o)) {
    if (--c.clear_t <= 0) c.clear_t = 15, c.clear = d < 150.0f && ComClear(ctx, base, me.x, me.y, me.z, at.x, at.y, at.z);
    if (c.clear && ++c.break_t < kBreakMax) {
      if (c.break_t == 1) Say(i, fmt::format("breaks up fighter {}'s cover, {:.0f} away", oi, d));
      const bool there = d < 10.0f;
      *word = ComPush(ctx, base, at.x - me.x, at.z - me.z, d > 25.0f) | (there && c.break_t % 24 < 4 ? kButtonX : 0);
      return true;
    }
    return false;
  }
  c.break_t = 0, c.clear_t = 0;
  if ((steered && !UpHigh33(o)) || !Enemy(base, f, o)) return false;  // (follow.cpp has him at a climb, or on his way over one)
  if (c.wait > 0) return --c.wait, false;
  if (const Prop* p = Boxes(); p && !st.weapon && Rd32(base + kMatchFrames) >= c.boxes_next && Across(*p, me, at)) {
    c.does = Does::Boxes, c.t = 0, c.back = false, c.boxes_next = Rd32(base + kMatchFrames) + kBoxesAgain;
    Say(i, "goes for the cardboard boxes, they stand in his way");
    return false;
  }
  const FState& his = State(oi);
  const Foe foe = Covered(base, o)       ? Foe::IsCovered
                  : Covers(base, oi)     ? Foe::Covers
                  : his.paired           ? Foe::Busy
                  : Lying(his.pose)      ? Foe::Lying
                  : OnFeet(his.pose)     ? Foe::Up
                                         : Foe::Other;
  const float yaw = RdF(base + o + 276);
  const bool behind = (me.x - at.x) * FacingX(yaw) + (me.z - at.z) * FacingZ(yaw) < 0.0f;
  const float close = foe == Foe::Lying || behind ? 14.0f : 16.0f;  // (GetTargetDistance 0x263650)
  const int band = d < close ? 0 : d <= 25.0f ? 1 : d <= 35.0f ? 2 : 3;
  // (once he has been there the 15 run on by themselves; "near" is the draw's: 14 for a lying one and from behind)
  if (c.there || (d < close && Faces(base, f, me, at, d))) ++c.there;
  if (!c.busy && ++c.think < kThink && c.there <= kThere) return false;
  c.busy = false, c.think = c.there = 0;
  if (moves) {
    if (level && !st.weapon && MayHeli(foe, band, me, at) && RoomRand() % 100 < 30) ToHeli(c, i);
    return c.does == Does::Heli;
  }
  Draw(ctx, base, c, i, f, o, oi, foe, d, band, level, behind, n);
  return c.does == Does::Fetch || c.does == Does::Heli || c.does == Does::Whip;  // (his word from the next update on)
}

// A computer man's pick-up in HCTP's rooms is his own choice above, never 2011's AI's.
bool ComPicksUp(uint8_t* base, uint32_t man) {
  const int i = Slot(base, man);
  return i >= 0 && i < 8 && g_choice[i].f == man && g_choice[i].does == Does::Fetch;
}

// 2011's AI turns to somebody else (sub_827FB668): not with three men and more while the one he has is still there - his own draw above does it.
bool ComKeepsTarget(uint8_t* base, uint32_t man) {
  if (!HctpRoomActive() || !Cur().loaded || Cur().game || !HctpArenaLive(base) || svr2011::BackstageNormalActive(base)) return false;
  return man && Slot(base, man) >= 0 && ComputerMan(base, man) && (Men(base).men > 2 || AnywhereOwn()) && Enemy(base, man, Rd32(base + man + kTarget));
}

bool ComOwnWhipOnly(uint8_t* base, int i, uint32_t f, uint32_t o, int oi) {
  if (Cur().game || !HctpArenaLive(base) || svr2011::BackstageNormalActive(base) || i < 0 || oi < 0 || Cur().number == 35 || Cur().whip_floors.empty())
    return false;
  const FState &st = State(i), &his = State(oi);
  if (st.paired || st.weapon || his.paired || (!OnFeet(his.pose) && !Groggy(his))) return false;
  const Spot me = At(base, f), at = At(base, o);
  return std::fabs(at.y - me.y) <= 5.0f && Gap(me, at) < 20.0f && OnWhipFloor(me);
}

}  // namespace svr2011::hctp

bool svr2011::HctpComWeapons(uint8_t* base) {
  using namespace svr2011::hctp;
  return HctpRoomActive() && Cur().loaded && !Cur().game && HctpArenaLive(base) && !BackstageNormalActive(base);
}

// (the action button's pick-up: 0 none begun; a weapon already in his hands is another matter)
REX_EXTERN(__imp__sub_8230A160);
REX_HOOK_RAW(sub_8230A160) {
  using namespace svr2011::hctp;
  if (const uint32_t man = ctx.r3.u32; man && svr2011::HctpComWeapons(base) && Slot(base, man) >= 0 && ComputerMan(base, man) && !ComPicksUp(base, man)) {
    const uint32_t k = Rd32(base + man + 1828), w = k < 72 ? Rd32(base + 0x82DE0220 + 4 * k) : 0;
    if (w && Rd32(base + w + 96) != man) {
      ctx.r3.u64 = 0;
      return;
    }
  }
  __imp__sub_8230A160(ctx, base);
}

REX_EXTERN(__imp__sub_827FB668);
REX_HOOK_RAW(sub_827FB668) {
  if (const uint32_t ai = ctx.r3.u32; ai && svr2011::hctp::ComKeepsTarget(base, svr2011::hctp::Rd32(base + ai))) return;
  __imp__sub_827FB668(ctx, base);
}

// The man a player fights with three and more [C re_play_rules.md 17.12]: with the stick held, whoever stands within 45 degrees of its way on
// the same floor, nearer than 16 and nearer than the one he has (9 with that one within 20, 6 within 10); the stick free changes nothing. 2011
// still has HCTP's routine, number for number [C asm sub_8220F1F0, its last part], but only for some of its rules (sub_8220CBC8: 0); the others
// weigh everybody within 22 by a sum. HCTP's rooms take the old one. A computer man's stick doesn't choose: his draw above does.
REX_EXTERN(__imp__sub_8220CBC8);
REX_HOOK_RAW(sub_8220CBC8) {
  if (svr2011::HctpComWeapons(base)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8220CBC8(ctx, base);
}
REX_EXTERN(__imp__sub_8220F1F0);
REX_HOOK_RAW(sub_8220F1F0) {
  if (const uint32_t man = ctx.r4.u32; man && !svr2011::hctp::Rd32(base + man + 96) && svr2011::hctp::ComKeepsTarget(base, man)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_8220F1F0(ctx, base);
}
