// HCTP rooms: falling off a ledge (re_hctp_rules.md 3.4). HCTP lets a lone wrestler fall in whatever act he is in:
// once nothing holds him up, gravity takes him to the floor below (g 0.08 a frame, used as an update) and he lands;
// a landing from speed on his feet plays 285; a lying man lands lying.
//
// Also here: dives that would go through a floor are called off, and room 33's push toward the street (below).
//
// 2011 already drops a wrestler who walks or runs off a ledge in the backstage walk act (the baseline saw it, into
// 285). Who it leaves hanging is everyone else up high: a man knocked down at an edge, one standing in the stance,
// one a room act left up there. So this takes, each update, a wrestler who is
//  - up high (y < -1: above the world floor), not in a room act, not paired, not climbing, not in the backstage walk
//    act (2011's own), not in an entrance;
//  - held still in height by the game for kSettle updates (a move that lifts or lowers him moves y itself: no
//    gravity is added to it);
//  - over nothing: a small sphere just below his feet (StageSphere) is not pushed up by a floor for kSettle updates.
// Then he falls; each update the same sphere at his new height finds the floor he lands on (steps at most kStepMax, so
// no floor is passed through). SVR2011_TEST_HCTP_NOFALL=1 turns it off.
#include "hctp/hctp.h"
#include "sym/sym.h"

namespace svr2011::hctp {

namespace {

const bool kFalls = std::getenv("SVR2011_TEST_HCTP_NOFALL") == nullptr;
constexpr float kStepMax = 1.5f;    // (moved in steps no longer than the probe's radius: no floor passed through)
constexpr float kProbe = 1.5f;      // the probe sphere's radius
constexpr float kProbeBelow = 0.4f; // how far below his feet the probe reaches
constexpr float kLandAct = 0.7f;    // HCTP: landing faster than this on his feet plays 285,
constexpr float kLandGround = 0.6f; // on the room's own floor (y 0) already from this (8.7 [C])
constexpr uint32_t kLanding = 285;  // HCTP / 2011: the landing act
constexpr int kSettle = 3;
constexpr int kPutBack = 5;         // [G] put back up this often: his act holds his height
constexpr float kHeldOver = 3.0f;   // [G] a floor this near under him: he is on it, his act only has him higher

struct Faller {
  uint32_t f = 0;
  float last_y = 0;
  int still = 0, unheld = 0;
  bool falling = false;
  float vy = 0, from = 0;
  int back = 0;  // (updates on end the game put him back up)
  bool told = false;
};
Faller g_fallers[8];

// Over the edge in rooms 30 and 33 (HCTP CellCheck_BackOpenSpace / CellCheck_TimesSquare -> MakeDrop, re_play_rules.md
// 8.6 [C]): one push clear of it, the falling act 660, and whoever he was in a move with is let go; room 31 has one along
// the trailer's edge (11.1). The other rooms have none: a man there falls in the act he is in. 660, its landing 667, 285
// and the down acts have no damage key - but landing more than 25 below where 660 began he goes into 676 instead, and that
// one has a damage key (11.1 [C]; the user: "match the original exactly for falls", "exactly like in hctp").
constexpr uint32_t kFallAct = 660, kDown = 443, kLand = 667, kHardLand = 676;
// (a room with 'game': its own landing from high up, SYM's 676, which hurts by its own key - src/sym/boiler.cpp)
uint32_t HardLand() { return Cur().game ? 13911u : kHardLand; }
constexpr float kHardDrop = 25.0f;
struct Knocked {
  uint32_t f = 0;
  int still = 0;  // (updates in 660 with a floor under him; 0 = not ours)
  float vx = 0, vz = 0;  // HCTP's 'GRAV' speed from the push, a frame (an update here)
  bool fell = false;  // (in a falling act, or the landing after it)
  bool landed = false, hard = false;  // (the landing begun; from more than kHardDrop)
  bool taken = false;                 // (what it costs is off his health)
  float from = 0;  // (the height 660 began at)
  bool pass = false;  // (just off: the edge he left doesn't hold him)
  float pass_to = 0;
  float more = 0, last_y = 0;  // (660: what HCTP's fall has more than 2011's)
};
Knocked g_knocked[8];

void Note(const std::string& s) {
  REXLOG_INFO("hctp: {}", s);
  UpdateLogNote(s);
}


// What a hard landing takes: HCTP's rule (re_play_rules.md 11.7 [C]; the user, 23 Dec: "follow HCTP's rule, match the original
// exactly"). 31 off each of the four parts, by his own strength against his own stamina, a CPU's 4 better: 31 for a player
// with both alike, 20 for a CPU. Taken off the parts' health here: 2011 scales its record differently, 31s written there took
// the whole 120 [C build 39]. The two ratings are OURS, 2011 has no such bytes: his own grapple and durability (OwnRating:
// 0-19, a fifth of the menu's) - the two its own damage function sets against each other for
// a grapple.
int HardLoss(uint8_t* base, uint32_t f, int* diff) {
  static constexpr int kPercent[21] = {0, 10, 20, 30, 35, 40, 45, 49, 53, 57, 61, 64, 67, 70, 73, 75, 77, 79, 81, 83, 85};
  int d = OwnRating(base, f, 0) - OwnRating(base, f, 4);  // (neither known: 0)
  if (ComputerMan(base, f)) d -= 4;
  d = std::clamp(d, -20, 20);
  *diff = d;
  const int loss = 31 * (d >= 0 ? 100 + kPercent[d] : 100 - kPercent[-d]) / 100;
  // (HCTP's Slobber Knockers: half more for everybody but player 1 [C AddHp 0x1f4e84]; SYM's course not [0x230c84])
  return (svr2011::SlobberKnockerMatch() || AnywhereOwn()) && Slot(base, f) != 0 ? loss * 3 / 2 : loss;
}
void TakeHard(uint8_t* base, uint32_t f, int i) {
  const uint32_t stats = Rd32(base + f + 2572);
  if (stats < 0x10000u || stats >= 0xF0000000u) return;
  int d = 0;
  const int loss = HardLoss(base, f, &d);
  for (uint32_t k = 56; k < 64; k += 2) {
    const int left = std::max(int(int16_t(base[stats + k] << 8 | base[stats + k + 1])) - loss, -100);
    base[stats + k] = uint8_t(uint32_t(left) >> 8), base[stats + k + 1] = uint8_t(left);
  }
  ReversalHit(base, f);
  Note(fmt::format("fall: fighter {} loses {} off each part (strength less stamina {}: {} and {} of 19{})", i, loss, d, OwnRating(base, f, 0),
                   OwnRating(base, f, 4), ComputerMan(base, f) ? ", a computer man's 4 off" : ""));
}


// The floor just under feet height y at (x, z): its top's y, or NAN if none within kProbeBelow.
float FloorBelow(PPCContext& ctx, uint8_t* base, float x, float y, float z, std::source_location at = std::source_location::current()) {
  float c[3] = {x, y - kProbe + kProbeBelow, z};
  const float cy = c[1];
  // (a floor that holds him pushes the ball out and the ball is tried again: the second time only what is near is asked)
  std::optional<StageNear> near_here;
  if (NearFloor() && !StageNearOn()) near_here.emplace(ctx, base), near_here->Around(c[0], c[1], c[2], 1.5f);
  if (StageSphere(ctx, base, c, kProbe, 4, nullptr, at) < 0) return NAN;  // (0: a floor with no attribute answers so, and has moved it all the same)
  if (c[1] > cy - 0.02f) return NAN;  // (pushed sideways by a wall only)
  return c[1] + kProbe;               // (pushed up onto a floor: its top is where the sphere's bottom ended)
}

bool FallsHere(const FState& st, uint8_t* base, uint32_t f) {
  if (OurAct(base, f) || st.paired) return false;
  switch (st.pose) {
    case Pose::RoomAct: case Pose::PairDrive: case Pose::PairDriven: case Pose::Climb: case Pose::Entrance:
    case Pose::Idle: case Pose::Walk: case Pose::Run: case Pose::WhipRun:
      return false;
    default:
      return st.act != kLanding;
  }
}

// -- Dives (HCTP DiveDageki, re_play_rules.md 3.4) ---------------------------------------------------------------
// 2011's dive acts (3500-3649: the strike button with a man below) set +496, which leaves the stage mesh out - walls
// and floors: he went down through the cage roof, the walkway, whatever lay between (the user, 22 Dec: "I can jump
// through the floor if the ai is below me"; 3521 from y -30 to the ground in that log). As a dive begins its way is
// tried first: over to the man at his own height, then down onto him. A floor or a wall in it, or nobody HCTP would
// dive at (at least 8 lower, within 35 + 0.6 x the drop), and the dive is called off.
bool DiveAct(uint32_t a) { return a >= 3500 && a < 3650; }

const char* WayDown(PPCContext& ctx, uint8_t* base, float x, float y, float z, float tx, float ty, float tz);
const char* DiveBlocked(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float y, float z, uint32_t* at) {
  float best = 1e9f, tx = 0, ty = 0, tz = 0;
  for (uint32_t k = 0; k < 8; ++k) {
    const uint32_t o = RoomChar(base, k);
    if (!o || o == f) continue;
    const float ox = RdF(base + o + 288), oy = RdF(base + o + 292), oz = RdF(base + o + 296);
    const float d = same::hypot(ox - x, oz - z), drop = oy - y;  // (y up is negative)
    if (drop < 8.0f || d > 35.0f + 0.6f * drop || d >= best) continue;
    best = d, tx = ox, ty = oy, tz = oz, *at = k;
  }
  if (best > 1e8f) return "nobody below in reach";
  return WayDown(ctx, base, x, y, z, tx, ty, tz);
}

// (over to (tx, tz) at his height, then down to ty: what is in it)
const char* WayDown(PPCContext& ctx, uint8_t* base, float x, float y, float z, float tx, float ty, float tz) {
  const float best = std::max(0.01f, same::hypot(tx - x, tz - z));
  constexpr float kStep = 1.5f, kChest = 10.0f;
  for (float d = 0.0f; d < best; d += kStep) {  // (over there, at chest height: rails and low edges don't count)
    float c[3] = {x + (tx - x) * d / best, y - kChest, z + (tz - z) * d / best};
    if (StageSphere(ctx, base, c, kProbe, 1) > 0) return "a wall in the way";
  }
  for (float h = y - 2.0f; h < ty - 4.0f; h += kStep) {
    float c[3] = {tx, h, tz};
    if (StageSphere(ctx, base, c, kProbe, 1) > 0 && c[1] < h - 0.02f) return "a floor in the way";
  }
  return nullptr;
}

uint32_t g_dived[8];  // (a dive DiveOff began: its way is tried already)

void Dives(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, float x, float y, float z) {
  if (!DiveAct(st.act)) return;
  if (g_dived[i] == f) return void(g_dived[i] = DiveAct(st.prev_act) ? 0 : f);
  if (DiveAct(st.prev_act) || y > -8.0f || st.paired) return;
  uint32_t at = 0;
  if (const char* why = DiveBlocked(ctx, base, f, x, y, z, &at)) {
    Note(fmt::format("dive: fighter {} at ({:.1f} {:.1f} {:.1f}), act {}: called off - {}", i, x, y, z, st.act, why));
    Stand(ctx, base, f, true, "a dive called off");
    return;
  }
  Note(fmt::format("dive: fighter {} at ({:.1f} {:.1f} {:.1f}), act {}: the way to fighter {} is clear", i, x, y, z, st.act, at));
}

// His own special as a dive from an edge [C Chk_SmackDown 0x1e437c, re_play_rules.md 17.25 point 3]: the finisher's button (2011's Y) with one in stock, on his
// feet, empty hands, more than 8 above the man he faces: 3500-3549 at one who stands dazed, 10 to 40 away, 3550-3699 at one who lies, 10 to 45. 2011 has
// them only from a turnbuckle; its finishers are slots 17 and 18 of his moves (sub_822DB010), and it is paid for as any (sub_822D02F8, meter.cpp).
// Not in: the computer man does none; HCTP holds the dazed man in his daze until it lands. (On a lying man beside him 2011's own way does it,
// sub_822DC188: nothing here.)
void DiveSpecial(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, float x, float y, float z) {
  if (Cur().game || !OwnMeter(base) || y > -8.0f || st.paired || st.weapon || !OnFeet(st.pose) || st.pose == Pose::Run || ComputerMan(base, f)) return;
  if (!(Pressed(base, f) & kButtonY) || !CanInteract(st, nullptr) || SpecialsInStock(base, f, nullptr) <= 0) return;
  const uint32_t o = Rd32(base + f + 2224);
  const int j = o && o != f ? Slot(base, o) : -1;
  if (j < 0 || State(j).paired) return;
  const float ox = RdF(base + o + 288), oy = RdF(base + o + 292), oz = RdF(base + o + 296), away = same::hypot(ox - x, oz - z);
  const uint32_t act = Rd32(base + o + 212) & 0x7FFF;
  const bool lies = Lying(State(j).pose), dazed = !lies && (act == 3 || Rd32(base + o + 604));
  if (oy - y <= 8.0f || away < 10.0f || away > std::min(lies ? 45.0f : 40.0f, 35.0f + 0.6f * (oy - y)) || (!lies && !dazed)) return;
  uint32_t key = 0;
  for (const uint32_t slot : {17u, 18u}) {
    const auto saved = ctx;
    ctx.r3.u64 = f, ctx.r4.u64 = slot;
    sub_8218E600(ctx, base);
    const uint32_t k = ctx.r3.u32 & 0xFFFF;
    ctx = saved;
    if (!key && (lies ? k >= 3550 && k < 3700 : k >= 3500 && k < 3550)) key = k;
  }
  if (!key) return;
  const float px = x + (ox - x) * 6.0f / away, pz = z + (oz - z) * 6.0f / away;  // (looked at from 6 on, as DiveOff)
  const char* why = WayDown(ctx, base, px, y, pz, ox, oy, oz);
  if (!why && !HasKey(ctx, base, key, 0, 0)) why = "its motion isn't in the bank";
  if (!why) {
    PlaceFighter(base, f, x, y, z, YawToward(ox - x, oz - z));
    if (!TestJumpAct(ctx, base, f, key)) why = "it didn't start";
  }
  Note(fmt::format("dive: fighter {}'s special {} at fighter {}, who {}, {:.0f} away and {:.0f} below: {}", i, key, j, lies ? "lies" : "is dazed", away, oy - y, why ? why : "he dives"));
  if (why) return;
  g_dived[i] = f;
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_822D02F8(ctx, base);
  ctx = saved;
}

// -- The edges of high ground ------------------------------------------------------------------------------------
// In HCTP an edge holds only where a wall stands above it; the rest he walks off (re_play_rules.md 3.2a): the car roofs,
// the box, the trailer, Times Square's levels, and in room 30 the cage top's two free sides (no wall face above
// y -30.3 there; the walkway's edge is held by its railings, props 206) [C data, play/edges.py]. The converted
// collision has the same faces, so nothing is held here. (Until 22 Dec room 30's open edges held: ours, not HCTP's.)
//
// Room 33's test (HCTP CellCheck_TimesSquare [C]): standing, walking, running or taunting, at one of the two heights with
// no floor - off the y -110 roof, off the y -60 ledge: 5 toward the street and 0.5 a frame on. There HCTP's -z; here +z
// (the room is placed z = -308 - z). Ours: only with no floor under him, and not into a wall or past the room's edge.
bool OverDrop33(PPCContext& ctx, uint8_t* base, const FState& st, float x, float y, float z) {
  const bool band = (y > -109.0f && y < -75.0f) || (y > -59.0f && y < -30.0f);
  if (HctpRoom() != 33 || !band || st.paired || !OnFeet(st.pose) || !std::isnan(FloorBelow(ctx, base, x, y, z))) return false;
  float c[3] = {x, y - 9.0f, z + 5.0f};  // (a wall there at body height)
  return z + 5.0f <= Cur().area[3] - 10.0f && StageSphere(ctx, base, c, 4.0f, 1) <= 0;
}

// Room 30's test (HCTP CellCheck_BackOpenSpace [C]): y -20 or higher up, over the room - not the walkway, the crates or
// the cage's top. Its x, z are HCTP's (ours: x = 180 - hx, z = -440 - hz). -> true: (*dx, *dz) ours, clear of the edge.
struct Push {
  float dx = 0, dz = 0, vx = 0, vz = 0;
};
bool OverDrop30(float x, float y, float z, float hips_y, Push* p) {
  const float hx = 180.0f - x, hz = -440.0f - z;
  if (HctpRoom() != 30 || y > -20.0f || hx < -50.0f || hz > 57.0f) return false;
  *p = {};
  if (hx > 15.0f && hx < 18.0f) {
    p->dx = 7.0f, p->vx = 0.1f;
    if (hz > 55.0f) p->dz = 7.0f, p->vz = 0.1f;
  } else if (hx <= 15.0f || hz < 20.0f) {
    p->dz = 7.0f, p->vz = 0.1f;
  } else if (hips_y < -28.0f && hz > 30.0f && hz < 50.0f && hx > 30.0f && hx < 70.0f) {  // (over the cage roof's hole)
    const Prop* roof = FindKind("roof");
    if (!roof || !roof->state) return false;
    const float mx = hx < 50.0f ? 40.0f : 60.0f;
    if (std::fabs(hx - mx) > 5.0f) p->dx = hx > mx ? 7.0f : -7.0f, p->vx = hx > mx ? 0.4f : -0.4f;
    if (std::fabs(hz - 40.0f) > 5.0f) p->dz = hz > 40.0f ? 7.0f : -7.0f, p->vz = hz > 40.0f ? 0.4f : -0.4f;
  }
  return p->dx != 0 || p->dz != 0;
}

// Room 31's (HicDrop's branch 0x1e7680 [C re_play_rules.md 11.1]): on the trailer with his hips past its west edge, whatever
// he does there but a dive that hasn't landed. There is no safe way down from it.
bool OverDrop31(uint8_t* base, uint32_t f, const FState& st, float x, float y) {
  const float hx = 140.1f - x;
  if (HctpRoom() != 31 || y > -30.0f || hx < 70.0f || hx > 92.0f) return false;
  return st.act < 3500 || st.act > 3699 || Rd32(base + f + 216) == 112;
}

// HCTP's climbs up a wall as the room bank has them (256 x3, 262 x3, 263 - build_room.py bank_h3). A man hit in one falls:
// 660, not the hit's own act (GetYarareAction [C]). A hit on a ladder (12069 / 12070) is an ordinary one.
bool WallClimbAct(uint32_t a) { return (a >= 12501 && a <= 12503) || (a >= 12541 && a <= 12544); }

void KnockedOff(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  Knocked& k = g_knocked[i];
  if (k.f != f) k = {f};
  const float y = RdF(base + f + 292);
  // (2011's own landings after a fall, 676 / 677, have a damage key at frame 2 / 0 and a record in its table: 27 off each
  // part [C build 30 d33t u 12616], from any height. HCTP's rule: over 25 down 676 and its damage, else none)
  if (const uint32_t now = Rd32(base + f + 212) & 0x7FFF;
      (now >= 660 && now <= kLand) || ((now == HardLand() || now == 677) && k.fell)) {
    if (!k.fell) k.fell = true, k.landed = k.hard = k.taken = false, k.from = y;
    if (now >= kLand && !k.landed) {
      k.landed = true, k.hard = y - k.from > kHardDrop;
      Note(fmt::format("fall: fighter {} lands in {} after {:.1f} down: {}", i, now, y - k.from, k.hard ? "it hurts" : "no damage"));
      if (k.hard && now == kLand) LandHard(ctx, base, f, y - k.from, "lands from high up");
    }
    Wr32(base + f + 2180, Rd32(base + f + 2180) & 0xFFFu);  // (the act's own record, its four values: f+2180, act.cpp SetDamage)
    if (k.hard && !k.taken && now != kLand && RdF(base + f + 24) >= LastTick(4)) k.taken = true, Cur().game ? void() : TakeHard(base, f, i);  // (its tick 4)
  } else {
    k.fell = false;
  }
  const bool now_falls = st.act >= 660 && st.act <= 666;
  // (2011's 660 falls 0.08 faster each update, HCTP's 0.09 [C build 41 t41_fall30 u 790-816, re_play_rules.md 8.7]: the
  // hundredth more, while he goes down and nothing is near under him)
  const uint32_t own = Rd32(base + f + 304);
  if (now_falls && y > k.last_y + 0.05f && y < -10.5f && own >= 0x10000u && std::fabs(RdF(base + own + 4) - y) < 0.5f) {
    k.more += kFallMore - 0.08f;
    if (std::isnan(FloorBelow(ctx, base, RdF(base + f + 288), y + 1.0f, RdF(base + f + 296))))
      PlaceBody(base, f, RdF(base + f + 288), y + k.more, RdF(base + f + 296), RdF(base + f + 276));
  } else if (!now_falls) {
    k.more = 0;
  }
  k.last_y = RdF(base + f + 292);
  const uint32_t body = Rd32(base + f + 304), o = st.paired ? st.partner : 0;
  // (HCTP skips 660, 667, its climb 263 and jump down 12572 - acts of ours here, as all of those are -, dives, a man lying)
  if (body >= 0x10000u && !OurAct(base, f) && !Arriving(f) && (!Lying(st.pose) || HctpRoom() == 31) && (!DiveAct(st.act) || HctpRoom() == 31) &&
      (st.act < 660 || st.act > 667) && st.pose != Pose::Entrance && (st.paired || st.pose != Pose::Climb)) {
    const float rx = RdF(base + f + 288), rz = RdF(base + f + 296);
    float x = RdF(base + body), z = RdF(base + body + 8);  // (his hips, as HCTP: the root may be back on the edge)
    Push p;
    const bool r33 = OverDrop33(ctx, base, st, rx, y, rz);
    if (r33) p.dz = 5.0f, p.vz = 0.5f;
    bool r30 = !r33 && OverDrop30(x, y, z, RdF(base + body + 4), &p);
    // (walking off beside the ladder his hips came 7 behind his root, still over the walkway until he was below the
    // test's height: he dropped in his walk [C build 30 d30u u 11349-11367]. So on his feet with no floor: his root too)
    const bool r31 = !r33 && !r30 && OverDrop31(base, f, st, x, y);
    if (r31) {  // (HCTP: x and z a hundredth nearer its origin, and on by a two-hundredth a frame - away from the trailer)
      const float hx = 140.1f - x, hz = -438.0f - z;
      // (2011's fall lands on the roof while his middle is still over it, up to x 49 [C build 39 t39_truck]: 3.5 clear of it)
      p = {std::max(hx * 0.01f, 52.5f - x), hz * 0.01f, hx * 0.005f, hz * 0.005f};
    }
    // (his place first, the floor last: that one goes through every triangle of the stage, for each man in each update)
    if (Push q; !r33 && !r30 && !r31 && !st.paired && OnFeet(st.pose) && (OverDrop30(rx, y, rz, RdF(base + body + 4), &q) || AskAll()) &&
                std::isnan(FloorBelow(ctx, base, rx, y, rz)) && OverDrop30(rx, y, rz, RdF(base + body + 4), &q))
      r30 = true, x = rx, z = rz, p = q;
    if (r33 || r30 || r31) {
      if (!TestJumpAct(ctx, base, f, kFallAct)) return Note(fmt::format("over the edge: fighter {}: act 660 isn't in the bank", i));
      // (2011 starts 660 with his root at his hips: the height it gave him stays)
      PlaceFighter(base, f, x + p.dx, RdF(base + f + 292), z + p.dz, RdF(base + f + 276));
      k.still = 1, k.vx = p.vx, k.vz = p.vz, k.pass = r31 || r30;
      // (the stage's mesh left out, the ground kept, for the first 12 down - his hips to his feet: walking off room 30's roof
      // he landed on it an update later too [C build 39 u 1493]. Then it stands again: what lies below catches him)
      k.pass_to = RdF(base + f + 292) + 12.0f;
      // (and not "standing on something" any more, +457: 660 carried that along from the roof and landed at once, 8 of 8 with
      // it, 0 of 2 without [C build 40 t40_truck u 977 / 2077, t40_fall30 u 774 / 1564])
      if (k.pass) Wr32(base + f + 496, 1), base[f + 457] = 0;
      if (o) {
        if (Rd32(base + f + 96) == o) Wr32(base + f + 96, 0);
        if (Rd32(base + o + 96) == f) Wr32(base + o + 96, 0);
        // (HCTP EtcDown: down if his hips are near the floor line, else on his feet)
        const uint32_t ob = Rd32(base + o + 304);
        const bool down = ob >= 0x10000u && RdF(base + ob + 4) > RdF(base + o + 292) - 5.0f;
        if (!down || !TestJumpAct(ctx, base, o, 0)) Stand(ctx, base, o, true, "his man went over the edge");
      }
      return Note(fmt::format("over the edge: fighter {} at ({:.1f} {:.1f} {:.1f}), act {}{}: the falling act, pushed ({:.0f}, {:.0f})", i, x,
                              y, z, st.act, o ? " in a move" : "", p.dx, p.dz));
    }
  }
  if (!st.paired && st.pose == Pose::Hit && WallClimbAct(st.prev_act) && TestJumpAct(ctx, base, f, kFallAct)) {
    k.still = 1, k.vx = k.vz = 0, k.pass = false;
    return Note(fmt::format("over the edge: fighter {} hit (act {}) in climb {} at y {:.1f}: the falling act", i, st.act, st.prev_act, y));
  }
  if (!k.still) return;
  if (k.pass && st.act >= 660 && st.act <= 666) {
    k.pass = y < k.pass_to;
    Wr32(base + f + 496, k.pass ? 1 : 0);
    if (k.pass) base[f + 457] = 0;
  }
  if (st.act < 660 || st.act > 666) k.still = 0;
  // (down: HCTP's 660 goes on into a down act by itself; if 2011's doesn't, it is done here)
  else if (y > -0.5f || !std::isnan(FloorBelow(ctx, base, RdF(base + f + 288), y, RdF(base + f + 296)))) {
    if (++k.still > 40) k.still = 0, TestJumpAct(ctx, base, f, kDown), Note(fmt::format("over the edge: fighter {} laid down", i));
  } else if (k.vx != 0 || k.vz != 0) {  // (in the air: on with the push's speed, not into a wall)
    const float ny = RdF(base + f + 292), nx = RdF(base + f + 288) + k.vx, nz = RdF(base + f + 296) + k.vz;
    float c[3] = {nx, ny, nz};
    // (a wall he is moving away from, the edge he fell off, doesn't stop him)
    if (StageSphere(ctx, base, c, 3.0f, 1) > 0 && (c[0] - nx) * k.vx + (c[2] - nz) * k.vz < 0.0f) k.vx = k.vz = 0;
    else PlaceBody(base, f, nx, ny, nz, RdF(base + f + 276));
  }
}

}  // namespace

bool LandHard(PPCContext& ctx, uint8_t* base, uint32_t f, float drop, const char* why) {
  const int i = Slot(base, f);
  if (i < 0 || !TestJumpAct(ctx, base, f, HardLand())) return false;
  Knocked& k = g_knocked[i];
  if (k.f != f) k = {f};
  k.fell = k.landed = k.hard = true, k.taken = false;
  Note(fmt::format("fall: fighter {} lands hard after {:.1f} down - {}", i, drop, why));
  return true;
}

float FloorUnder(PPCContext& ctx, uint8_t* base, float x, float y, float z, std::source_location at) { return FloorBelow(ctx, base, x, y, z, at); }

// 'game sym': a man inside one of Parking's cars. 2011's run moves (53 -> 56) bring him down to his start's height, through
// the bonnet; from in there no floor holds him, and he walked about in the car, sunk to the chest [the user's log, 24 Dec
// 07:40:53: (208.1 -4.2 -360.7), and picture user_1224c_2]. In SYM its collision holds him from above. So: under its top for
// kSettle updates, and he is put on it; on the ground and close to a side, out of that side.
int g_in_car[8];

void OutOfCar(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  int& n = g_in_car[i];
  if (!Cur().game || st.paired || OurAct(base, f) || Arriving(f)) return void(n = 0);
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  constexpr float kDeep = 3.0f, kSide = 6.0f;
  for (const Prop& p : Cur().props) {
    if (p.hid < 1100 || p.hid > 1109 || !InBox(p, x, z, -kDeep)) continue;  // (SYM's models: 1100, 1102, 1103 he can climb, 1105 to 1107 burn)
    float top = NAN;
    for (float h = p.box[2] - 0.5f; h < y - 1.5f && std::isnan(top); h += 0.5f) top = FloorBelow(ctx, base, x, h, z);
    if (std::isnan(top) || top > y - 1.5f) break;
    if (++n < kSettle) return;
    n = 0;
    const float in[4] = {x - p.box[0], p.box[1] - x, z - p.box[4], p.box[5] - z};
    const int k = int(std::min_element(in, in + 4) - in);
    const bool out = y > -2.0f && in[k] < kSide;
    const float d = in[k] + 4.0f, nx = !out || k > 1 ? x : k == 0 ? x - d : x + d, nz = !out || k < 2 ? z : k == 2 ? z - d : z + d;
    const float ny = out ? y : top;
    // (his hips as high over his feet as they were: at his feet the next walk draws his legs folded, docs/sym_modding/60_anims.md 0b)
    const uint32_t body = Rd32(base + f + 304);
    float hips = body ? RdF(base + body + 4) - y : -9.2f;
    // (only a man on his feet: lying, or in an act whose path has the hips in it, his body may well be at his place)
    if (OnFeet(st.pose) && !(hips < -2.0f && hips > -20.0f)) hips = -9.2f;
    PlaceBody(base, f, nx, ny, nz, RdF(base + f + 276));
    PlaceRoot(base, f, nx, ny + hips, nz);
    if (body)
      for (uint32_t at : {0u, 704u, 768u}) WrF(base + body + at + 4, ny + hips);
    Note(fmt::format("in {}: fighter {} at ({:.1f} {:.1f} {:.1f}) ({}, act {}), its top at {:.1f} -> {} ({:.1f} {:.1f} {:.1f})", p.name, i,
                     x, y, z, PoseName(st.pose), st.act, top, out ? "beside it" : "on it", nx, ny, nz));
    return;
  }
  n = 0;
}

bool DiveOff(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float y, float z, const char* from) {
  // (2011's own choice, sub_8220D4D8 [C asm]: the move set's slot 168 at a man lying down, 170 at one on his feet; HCTP takes
  // his standing or lying dive the same way. Acts 3500-3549 and 3550-3599, as HCTP's)
  constexpr uint32_t kDiveLying = 168, kDiveStanding = 170;
  const int i = Slot(base, f);
  if (i < 0) return false;
  uint32_t o = 0;
  float best = 1e9f;
  for (uint32_t k = 0; k < 8; ++k)
    if (const uint32_t c = RoomChar(base, k); c && c != f)
      if (const float d = same::hypot(RdF(base + c + 288) - x, RdF(base + c + 296) - z); d < best) best = d, o = c;
  if (!o) return false;
  const float ox = RdF(base + o + 288), oz = RdF(base + o + 296);
  uint32_t at = 0;
  // (looked at from 6 on: what he is up on is in the way itself)
  const float on = std::min(6.0f, best) / std::max(best, 0.01f), px = x + (ox - x) * on, pz = z + (oz - z) * on;
  const char* why = DiveBlocked(ctx, base, f, px, y, pz, &at);
  bool miss = false;
  if (why && best > 1.0f && RdF(base + o + 292) - y >= 8.0f) {  // (too far off: HCTP dives all the same, at nothing)
    const float reach = std::min(best, 25.0f) / best;  // [G] about where he comes down
    miss = WayDown(ctx, base, px, y, pz, x + (ox - x) * reach, 0.0f, z + (oz - z) * reach) == nullptr;
  }
  if (why && !miss) {
    Note(fmt::format("dive: fighter {} off {}: not possible - {}", i, from, why));
    return false;
  }
  const bool lying = Lying(State(Slot(base, o)).pose);
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = lying ? kDiveLying : kDiveStanding;
  sub_8218E600(ctx, base);
  uint32_t key = ctx.r3.u32 & 0xFFFF;
  ctx = saved;
  if (key < 3500 || key >= 3600 || !HasKey(ctx, base, key, 0, 0)) key = lying ? 3550 : 3501;
  if (!HasKey(ctx, base, key, 0, 0)) {
    Note(fmt::format("dive: fighter {} off {}: act {} isn't in the bank", i, from, key));
    return false;
  }
  const float moved = std::max(std::fabs(RdF(base + f + 292) - y), same::hypot(RdF(base + f + 288) - x, RdF(base + f + 296) - z));
  PlaceFighter(base, f, x, y, z, YawToward(ox - x, oz - z));
  if (!TestJumpAct(ctx, base, f, key)) return false;
  // (his place comes up from the pole's foot to its top: the blend had his hips still 75 over it, 58 above the pole, and let
  // him down over 8 updates [C t44_pole u 3707-3715])
  if (moved > 1.0f) SnapRoot(base, f);
  g_dived[i] = f;
  Note(fmt::format("dive: fighter {} off {} at ({:.1f} {:.1f} {:.1f}), act {} at fighter {}, {:.0f} away{}", i, from, x, y, z, key,
                   Slot(base, o), best, miss ? " (out of reach: a miss)" : ""));
  return true;
}

// Test aid SVR2011_TEST_HCTP_DROP=<x>,<y>,<z>,<every>: every so many match updates one of the first two men is put there, up in the air or on an
// edge: person 1 as he is knocked down (act 441), the next time person 0 as he stands. By the match clock alone: the same in both games online.
void TestDrop(PPCContext& ctx, uint8_t* base) {
  struct At { float x = 0, y = 0, z = 0; unsigned every = 0; };
  static const At at = [] {
    At a;
    if (const char* v = std::getenv("SVR2011_TEST_HCTP_DROP"); !v || std::sscanf(v, "%f,%f,%f,%u", &a.x, &a.y, &a.z, &a.every) != 4) a.every = 0;
    return a;
  }();
  if (!at.every) return;
  static uint32_t last = 0;
  const uint32_t now = Rd32(base + kMatchFrames);
  if (now == last || !now || now % at.every) return;
  last = now;
  const uint32_t k = now / at.every % 2, f = RoomChar(base, k);
  if (!f || State(int(k)).paired || OurAct(base, f) || Arriving(f)) return Note(fmt::format("hctp test: drop at update {}: fighter {} isn't free", now, k));
  if (k == 1) TestJumpAct(ctx, base, f, 441);
  PlaceFighter(base, f, at.x, at.y, at.z, RdF(base + f + 276));
  Note(fmt::format("hctp test: drop at update {}: fighter {} put at ({:.1f} {:.1f} {:.1f}), act {}", now, k, at.x, at.y, at.z, Rd32(base + f + 212)));
}

void Falls(PPCContext& ctx, uint8_t* base) {
  if (!kFalls) return;
  TestDrop(ctx, base);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    Faller& fl = g_fallers[i];
    if (fl.f != f) fl = {f};
    if (!f) continue;
    const FState& st = State(i);
    DiveSpecial(ctx, base, f, i, st, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
    Dives(ctx, base, f, i, st, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
    KnockedOff(ctx, base, f, i, st);
    OutOfCar(ctx, base, f, i, st);
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    const bool game_moves = std::fabs(y - fl.last_y) > 0.02f && !fl.falling;
    // ('game sym': some acts give him their own height again on every update, so the steps down never add up: 476 lay 5.9 s in
    // the air beside a car, until he got up [C s6_chain 10:25:46-52]. Then he falls in the falling act, whose height comes
    // down by itself; its landing is the core's, as everywhere)
    // (not aboard Station's moving train: its floor is out of the collision, train.cpp holds the men on it)
    const bool aboard = sym::OnTrain(f);
    fl.back = Cur().game && !aboard && fl.falling && y < fl.last_y - 0.05f ? fl.back + 1 : 0;
    if (fl.back >= kPutBack && y <= -1.0f && FallsHere(st, base, f) && st.pose != Pose::Fall) {
      fl.back = 0;
      // (over a car's bonnet the game has him 1 to 1.7 above the metal in 21 and 667: put into 660 there, he landed in 667, was
      // 'over nothing' again and went round so three times [C s7d_climb 13:17:41-46]. There he is left to his act)
      bool over = y > -kHeldOver;
      for (float h = y; h < y + kHeldOver && !over; h += kProbe) over = !std::isnan(FloorBelow(ctx, base, x, h, z));
      if (over) {
        if (!fl.told) Note(fmt::format("fall: fighter {} at ({:.1f} {:.1f} {:.1f}): act {} has him over a floor - left to it", i, x, y, z, st.act));
        fl.told = true;
      } else if (TestJumpAct(ctx, base, f, kFallAct)) {
        PlaceFighter(base, f, x, y, z, RdF(base + f + 276));  // (660 starts with his root at his hips)
        base[f + 457] = 0;                                      // (not 'standing on something': he would land at once)
        fl.falling = false, fl.vy = 0, fl.unheld = 0, fl.still = 0, fl.last_y = y;
        Note(fmt::format("fall: fighter {} at ({:.1f} {:.1f} {:.1f}): act {} holds him up - the falling act", i, x, y, z, st.act));
        continue;
      }
    }
    fl.still = game_moves ? 0 : fl.still + 1;
    fl.last_y = y;
    if (y > -1.0f || !FallsHere(st, base, f) || aboard) {  // (on the ground, or not his to fall)
      if (fl.falling) Note(fmt::format("fall: fighter {} stops falling at y {:.1f} ({})", i, y, PoseName(st.pose)));
      fl.falling = false, fl.vy = 0, fl.unheld = 0, fl.told = false;
      continue;
    }
    if (!fl.falling) {
      if (fl.still < kSettle) continue;
      const float floor = FloorBelow(ctx, base, x, y, z);
      fl.unheld = std::isnan(floor) ? fl.unheld + 1 : 0;
      if (fl.unheld < kSettle) continue;
      fl.falling = true, fl.vy = 0, fl.from = y;
      Note(fmt::format("fall: fighter {} has nothing under him at ({:.1f} {:.1f} {:.1f}) ({}, act {}) - falls", i, x, y, z,
                       PoseName(st.pose), st.act));
    }
    fl.vy += kFallMore;
    float ny = y, floor = NAN;
    for (float left = fl.vy; left > 0.0f && ny < 0.0f && std::isnan(floor); left -= kStepMax) {
      ny = std::min(ny + std::min(left, kStepMax), 0.0f);
      floor = FloorBelow(ctx, base, x, ny, z);
    }
    const bool landed = ny >= 0.0f || !std::isnan(floor);
    if (!std::isnan(floor)) ny = std::min(ny, floor);
    // (his body's places go down with him: they are at his hips, not at his feet - lg9_34 u 894: put at his root they
    // stayed there for the whole fall)
    constexpr uint32_t kPlaces[] = {0u, 704u, 768u};
    float at[3][3] = {};
    const uint32_t body = Rd32(base + f + 304);
    for (int p = 0; body && p < 3; ++p)
      for (uint32_t c = 0; c < 3; ++c) at[p][c] = RdF(base + body + kPlaces[p] + 4 * c);
    PlaceBody(base, f, x, ny, z, RdF(base + f + 276));
    for (int p = 0; body && p < 3; ++p)
      for (uint32_t c = 0; c < 3; ++c) WrF(base + body + kPlaces[p] + 4 * c, at[p][c] + (c == 1 ? ny - y : 0.0f));
    if (body) PlaceRoot(base, f, RdF(base + body), RdF(base + body + 4), RdF(base + body + 8));  // (the next act starts at his body, not a step beside it)
    fl.last_y = ny;
    if (!landed) continue;
    Note(fmt::format("fall: fighter {} lands at ({:.1f} {:.1f} {:.1f}) after {:.1f} down, speed {:.2f} ({})", i, x, ny, z,
                     ny - fl.from, fl.vy, PoseName(st.pose)));
    // (HCTP: on his feet and fast -> 285; a lying man stays lying)
    if (fl.vy > (ny > -0.5f ? kLandGround : kLandAct) && OnFeet(st.pose)) StartAct(ctx, base, f, {.key = kLanding}, "lands from a fall");
    fl.falling = false, fl.vy = 0, fl.unheld = 0, fl.still = 0;
  }
}

void ForgetFalls() {
  for (Faller& fl : g_fallers) fl = {};
  for (Knocked& k : g_knocked) k = {};
  for (int& n : g_in_car) n = 0;
  for (uint32_t& d : g_dived) d = 0;
}

}  // namespace svr2011::hctp
