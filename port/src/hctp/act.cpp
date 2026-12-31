// HCTP rooms: the act player - the only place that starts or ends a room act on a wrestler (re_fighter_2011.md
// sections 2-4). Each act it starts is watched every update until it is over:
//  - the game replaced it (a hit, a move, the act's own jump at its end): he is let go and his new act is not
//    touched; if it was a paired act, the partner's act is cut short (he gets his end now);
//  - it reached its last frame and stays there (no jump in its data, no 2011 handler: he would hold that pose for
//    good): he gets the act's end - on his feet, or on the floor face up / down - and is moved out of any wall he
//    stands in (the free-place test);
//  - it ran past its time limit (every act has one): the same end. A held act (a gimmick keeps it going: crate,
//    locker, treadmill, forklift, pole, helicopter, cage wall, door) ends only by its gimmick or its limit.
// Pairs start the way the game starts them (sub_8218F550: both linked, one SYNC chain) - never two plain act starts,
// which leave both with no partner (the act 1000 crash).
//
// What rests on a guess is here, each in one place (the per-update log's "act=" fields and the "note" lines show
// whether it holds - see the list at the end of re_fighter_2011.md / the phase-2 report):
//   kStandActs     the act that is "on his feet" backstage (20500) [L], else the stance (1700) [L]
//   kFloorUpAct / kFloorDownAct   443 / 476: down face up / down, then 2011 gets him up by itself (act 0 / 1's
//                  handler, once +1760 has run out) [C mechanism, L that it plays right on a room wrestler]
//   (time: +24 counts updates, a data frame lasts two - Ticks() / LastTick() in hctp.h, settled 17 Dec)
//   kOverAfter     an act whose frame stands on its last one for this many updates is over [L: such an act holds
//                  its last frame - re_fighter 3.1]
//   kPairThroughGame   pairs through sub_8218F550 (SVR2011_TEST_HCTP_PAIR=jump: two plain starts, as before) [C]
//   DefaultEnd()   which reactions leave a wrestler lying [G]
//   kFreeRadius / kFreeWaist / kMaxNudge   the free-place sphere [G]; SVR2011_TEST_HCTP_NOFREE=1 turns it off
#include "hctp/hctp.h"

#include <atomic>
#include <cstring>

#include "guest_mem.h"
#include "match_types.h"

REX_EXTERN(sub_8218FC28);  // (a pair and the weapon in the first one's hands: r5 it, r6 the act, r7 its x)
REX_EXTERN(sub_823B4B48);  // (a man's pad rumbles: him, 1 as at a hit he lands)

namespace svr2011::hctp {

namespace {

constexpr uint32_t kStandActs[] = {kWalkBackstage, 1700};
constexpr uint32_t kFloorUpAct = 443, kFloorDownAct = 476;
constexpr int kOverAfter = 6;
// (an act whose length hctp.txt doesn't give: over once its frame has stood still this many updates of a running
// match - a hit stop or a held-back frame is far shorter; a paused match doesn't count at all)
constexpr int kStillUnknown = 90;
constexpr int kLimitMargin = 120;     // updates past the act's own length before the time limit ends it
constexpr int kUnknownFrames = 300;   // an act with no length in hctp.txt: taken as this many frames for its limit
constexpr float kFreeRadius = 5.0f, kFreeWaist = 8.0f, kMaxNudge = 24.0f;
const bool kPairThroughGame = [] {
  const char* v = std::getenv("SVR2011_TEST_HCTP_PAIR");
  return !(v && std::strcmp(v, "jump") == 0);
}();
const bool kFreePlace = std::getenv("SVR2011_TEST_HCTP_NOFREE") == nullptr;
// (our acts keep the yaw we gave them: r3_hctp32_ai u 3388-3396, the treadmill step-off 12659 started at the
// machine's 1.57 and the game turned him 0.155 an update to 0.35 - toward the CPU's other man, as a stick turn - so
// its root, straight back off the machine, ran him 17 toward the front wall instead. HCTP turns nobody in its room
// acts. SVR2011_TEST_HCTP_NOYAWHOLD=1: let the game turn him)
const bool kHoldYaw = std::getenv("SVR2011_TEST_HCTP_NOYAWHOLD") == nullptr;

// Which acts leave him on the floor when they end with no jump of their own [G: damage reactions; the rest stand].
End DefaultEnd(uint32_t key) {
  switch (key) {
    case kHitObject:                        // HCTP 12014, hit by an object
    case kHitByObject:                      // HCTP 340
    case kSteamBurn:                        // HCTP 12047
    case kRoomAct + (12079 - 12000):        // electrocuted (room 31's generator)
    case kRoomAct + (12015 - 12000):        // a taxi blowing up (room 33)
    case kRoomAct + (12091 - 12000):        // knocked off the forklift
    case kSvrAct + (12132 - 12000):         // the first SvR's fireworks
      return End::FloorUp;
    default:
      return End::Feet;
  }
}

const char* EndName(End e) {
  switch (e) {
    case End::Auto: return "auto";
    case End::Feet: return "feet";
    case End::FloorUp: return "floor-up";
    case End::FloorDown: return "floor-down";
    case End::Hold: return "hold";
  }
  return "?";
}

const char* CollName(Coll c) {
  switch (c) {
    case Coll::Normal: return "normal";
    case Coll::Pass: return "pass";
    case Coll::NoStage: return "nostage";
    case Coll::NoPush: return "nopush";
  }
  return "?";
}

// One act the player runs, per wrestler slot.
struct Running {
  uint32_t f = 0, key = 0, x = 0, y = 0;
  End end = End::Feet;   // at its last frame
  End stop = End::Feet;  // at its time limit
  Coll coll = Coll::Normal;
  int t = 0;             // updates since it started (an 'again' start keeps counting)
  int limit = 0;         // updates
  int frames = 0;        // its length (hctp.txt), 0 unknown
  int over = 0;          // updates spent on its last frame
  int still = 0;         // updates its frame hasn't moved
  float last_frame = -1;
  uint32_t partner = 0;  // the other one of a pair
  float sx = 0, sy = 0, sz = 0;  // where it started (or where we last put him in it)
  bool stay_in = false;          // Act::stay_in
  bool off_walls = false;        // Act::off_walls
  bool onto = false;             // Act::onto
  float yaw = 0;                 // his yaw at its start (or as we last put him): held through it
  bool hold_yaw = false;         // (StartAct: ours; not a pair, not the game's own adopted act)
  bool turned = false;           // (noted once)
  std::string why;
};
Running g_run[8];
// (how far each slot's act has sounded its keys: HCTP data frames)
struct Sounded {
  uint32_t f = 0, key = 0;
  float upto = -1.0f;
};
Sounded g_sounded[8];
// The last act he was let go of, and how (the wall grab asks).
struct Released {
  uint32_t f = 0, key = 0, by = 0;
  Release how = Release::None;
  uint32_t at = 0;
};
Released g_released[8];
uint32_t g_update = 0;  // (updates since the room loaded)
uint32_t g_freed[8] = {};  // (the update each slot last had the free-place test, +1: one test an update)
// (our act ends tested again one update later: the game's update after the end moves him on by its own - the
// room act's end re-based onto his body [L] - 4-5 units past where the first test put him [C r2: hctp32_ai u 968,
// t_room30_210 u 135, t_room30_215 u 136]; the place he really ends at is the one to test)
struct Recheck {
  uint32_t f = 0, at = 0;
};
Recheck g_recheck[8];
// (a pair move of the game's: where each of the two stood before it - r3_hctp30_ai2 t 69.5, 5006 left one man 3.5
// past room 30's front wall and the other, still in it, 13 past; the second one's end needn't jump at all)
struct PairFrom {
  uint32_t f = 0, act = 0;
  float x = 0, y = 0, z = 0;
};
PairFrom g_pair_from[8];
// (the game's weapon pick-up, 15080 / 15085, still going)
struct PickUp {
  uint32_t f = 0;
  int t = 0;
};
PickUp g_pickups[8];
constexpr int kPickUpLimit = 120;             // updates (a whole one takes 39-45 [C the logs])
constexpr uint32_t kWeapons = 0x82DE0220;     // the match's weapons, 72 pointers; a man's +1828 is his one's number
// (an act change that moved him more than this in x / z in one update is the act's own placement jump - seen 14-39;
// a run is 0.78, a strike's root motion less [C r2])
constexpr float kJumpPlace = 3.0f;

// The plain act start (sub_82396E80(fighter, key, x, y, f1 start frame)): the act reset unlinks SYNC, clears
// +96 and rebuilds the act flags; nothing is placed.
bool RawJumpAct(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t x, uint32_t y, float start) {
  if (!f || !HasKey(ctx, base, key, x, y)) return false;
  // (the act start re-bases +288 on his root, CMMD, while its +188 is 0 - a root left where he was last placed, not
  // where he walked to: b6_heli33_ride u 420, the pole climb put him 157 off at (309.5, -342.0). Ours start where he is)
  PlaceRoot(base, f, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
  const auto saved = ctx;
  ctx.r3.u64 = f;
  ctx.r4.u64 = key, ctx.r5.u64 = x, ctx.r6.u64 = y;
  ctx.f1.f64 = start;
  sub_82396E80(ctx, base);
  ctx = saved;
  return true;
}

// What an act of HCTP's takes from the man who plays it (its tblDefAtk record, re_play_rules.md 8.5 [C]): the converted
// motions kept the damage key (86) at HCTP's frame, and 2011's handler (sub_823C3BA8 -> sub_82220BC8) deals the record at
// his +2176 - which 2011 clears at the start of an act its own table doesn't have (sub_821FC330 [C asm]), so ours dealt
// nothing. Its +4: four 5-bit fields from the top - head, body, arms, legs. The pair slams (crate, trailer, fountain) and
// every fall have none in HCTP.
struct SelfDamage {
  uint32_t key, head, body, arms, legs, power;  // (power: the finishing value, byte 3 of the record [17.24 C]; 0 = none read)
};
constexpr SelfDamage kSelfDamage[] = {
    {12504, 7, 7, 2, 2, 0},   // 664: whipped or running into the crate's climb face
    {12671, 0, 12, 0, 0, 3},  // 12071: into the locker
    {12686, 0, 12, 0, 0, 3},  // 12086: into the shower
    {12679, 6, 12, 4, 4, 6},  // 12079: the electric box
};
void SetDamage(uint8_t* base, uint32_t f, uint32_t key) {
  for (const SelfDamage& d : kSelfDamage)
    if (d.key == key) {
      Wr32(base + f + 2180, d.head << 27 | d.body << 22 | d.arms << 17 | d.legs << 12 | (Rd32(base + f + 2180) & 0xFFFu));
      if (d.power) base[f + 2179] = uint8_t((base[f + 2179] & 0xC0u) | d.power);
    }
}

// The act's collision, written after its start (the act flags are rebuilt at every act start, so this lasts
// exactly that act - re_fighter 4.6).
void ApplyColl(uint8_t* base, uint32_t f, Coll c) {
  switch (c) {
    case Coll::Normal: break;
    case Coll::Pass: Wr32(base + f + 496, 1); break;     // the stage mesh (walls, stage floors) ignored; world floor kept
    case Coll::NoStage: Wr32(base + f + 556, 1); break;  // no stage collision at all
    case Coll::NoPush: Wr32(base + f + 564, 1); break;   // no wrestler-wrestler push
  }
}

std::string Where(uint8_t* base, uint32_t f) {
  return fmt::format("({:.1f} {:.1f} {:.1f})", RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
}

void Note(const std::string& s) {
  REXLOG_INFO("hctp: {}", s);
  UpdateLogNote(s);
}

// A climb onto a prop that ended short of its top (b13 e13b_hctp31_walk: 12501 onto car 310_0 replaced by the game at
// frame 36 of 48, 3.6 under the roof at -17.4; he then walked over the car at -12.5 and sank through it): put on the
// top of the prop whose box he is over, when he is within 8 under it.
void OntoTop(uint8_t* base, uint32_t f, int slot) {
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  for (const Prop& p : Cur().props) {
    if (!p.has_box || p.state != 0 || p.off || !InBox(p, x, z, 0.0f)) continue;  // (off: not there yet, a crushed car's shape)
    const float top = p.box[2];  // (y up is negative: the box's least y is its top)
    if (!(y > top - 0.5f && y < top + 8.0f)) continue;
    // (and in from its edge along his facing - the climb faces into it - to 4 inside: e13b, the cut-short climb left
    // him 1.1 inside car 310's north edge and his next steps walked off it)
    const float yaw = RdF(base + f + 276);
    float nx = x, nz = z;
    // (only when it was cut short: HCTP's climb onto a taxi ends 0.7 to 1.3 inside the edge, and there he stands [C 17.37])
    for (int k = 0; y > top + 1.0f && k < 16 && !InBox(p, nx, nz, -4.0f); ++k) nx += 0.5f * FacingX(yaw), nz += 0.5f * FacingZ(yaw);
    if (!InBox(p, nx, nz, 0.0f)) nx = x, nz = z;
    PlaceFighter(base, f, nx, top, nz, yaw);
    Note(fmt::format("climb end: fighter {} put on top of {} (y {:.1f} -> {:.1f}, moved in {:.1f})", slot, p.name, y, top,
                     same::hypot(nx - x, nz - z)));
    return;
  }
}


int LimitFor(uint32_t key, float start, int limit, int frames) {
  if (limit > 0) return limit;
  const int n = frames > 0 ? frames : Frames(key, kUnknownFrames);
  return std::max(1, Ticks(n) - int(start)) + kLimitMargin;
}

void Track(uint8_t* base, int slot, uint32_t f, const Act& a, End end, uint32_t partner, const char* why) {
  Running& r = g_run[slot];
  const bool again = a.again && r.f == f && r.key == a.key;
  const int t = again ? r.t : 0;
  const int limit = again ? r.limit : LimitFor(a.key, a.start, a.limit, a.frames);
  r = {};
  r.f = f, r.key = a.key, r.x = a.x, r.y = a.y;
  r.end = end == End::Auto ? DefaultEnd(a.key) : end;
  r.stop = r.end == End::Hold ? (a.stop == End::Auto ? End::Feet : a.stop) : r.end;
  r.coll = a.coll, r.t = t, r.limit = limit, r.frames = a.frames > 0 ? a.frames : Frames(a.key, 0), r.partner = partner, r.why = why;
  r.sx = RdF(base + f + 288), r.sy = RdF(base + f + 292), r.sz = RdF(base + f + 296), r.stay_in = a.stay_in, r.off_walls = a.off_walls, r.onto = a.onto;
  r.yaw = RdF(base + f + 276);
}

void Drop(int slot, Release how, uint32_t by) {
  Running& r = g_run[slot];
  g_released[slot] = {r.f, r.key, by, how, g_update};
  r = {};
}

// Nearest free place for his body (re_fighter 4.7): a waist sphere pushed out of the room's triangles. -> moved
bool FreePlace(PPCContext& ctx, uint8_t* base, uint32_t f, int slot) {
  if (!kFreePlace) return false;
  if (slot >= 0 && slot < 8) g_freed[slot] = g_update + 1;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  float out[3] = {x, y - kFreeWaist, z};
  uint32_t first = 0;
  const int pushes = StageSphere(ctx, base, out, kFreeRadius, 8, &first);
  if (pushes < 0) return false;
  const float dx = out[0] - x, dz = out[2] - z, d = std::sqrt(dx * dx + dz * dz);
  const bool ok = std::isfinite(d) && d > 0.01f && d <= kMaxNudge;
  Note(fmt::format("free place: fighter {} at {} - {} (first attr {:08X}, {} pushes){}", slot, Where(base, f),
                   pushes == 0 ? "free" : fmt::format("in a wall, nearest free ({:.1f} {:.1f}) {:.1f} away", out[0], out[2], d),
                   first, pushes, pushes && !ok ? " - not moved (too far / no answer)" : ""));
  if (!ok) return false;
  // (one CrossBack has just put back is held there: the free place takes over the hold)
  if (std::any_of(std::begin(g_held), std::end(g_held), [&](const Held& h) { return h.f == f && h.frames > 0; }))
    PlaceFighterHeld(base, f, out[0], y, out[2], RdF(base + f + 276));
  else
    PlaceBody(base, f, out[0], y, out[2], RdF(base + f + 276));
  return true;
}

// The end of an act: his next act, then out of the walls.
void Finish(PPCContext& ctx, uint8_t* base, int slot, End end, const char* how) {
  Running r = g_run[slot];
  const uint32_t f = r.f;
  const float frame = RdF(base + f + 24);
  Drop(slot, Release::Ended, 0);
  uint32_t next = 0;
  if (end == End::FloorUp || end == End::FloorDown) {
    const uint32_t k = end == End::FloorUp ? kFloorUpAct : kFloorDownAct;
    if (RawJumpAct(ctx, base, f, k, 0, 0, 0.0f)) next = k;
  }
  if (!next)
    for (uint32_t k : kStandActs)
      if (RawJumpAct(ctx, base, f, k, 0, 0, 0.0f)) {
        next = k;
        break;
      }
  Note(fmt::format("act {} on fighter {} {} after {} updates (frame {:.1f} of {}; {}) -> {} act {} at {}", r.key, slot, how,
                   r.t, frame, r.frames, r.why, EndName(end), next, Where(base, f)));
  if (r.stay_in) CrossBack(ctx, base, slot, f, r.sx, r.sy, r.sz, "its act's end");
  if (r.onto) OntoTop(base, f, slot);
  FreePlace(ctx, base, f, slot);
  g_recheck[slot] = {f, g_update + 1};
}

}  // namespace

// A weapon without a pick-up motion of its own never ends the game's pick-up act (lg9_31 u 651: the motorbike, act 15080
// variant 47, stood 4,681 updates): past the limit the weapon falls as the game lets one fall (sub_821CE318 on it, his
// +1828 = -1, its holder cleared as sub_821D2CF8 does) and he stands - kept, its next act could stick the same way.
static void EndLongPickUp(PPCContext& ctx, uint8_t* base, int slot, uint32_t f, uint32_t act) {
  PickUp& p = g_pickups[slot];
  if (!f || (act != 15080 && act != 15085)) {
    p = {};
    return;
  }
  if (p.f != f) p = {f, 0};
  if (++p.t <= kPickUpLimit) return;
  const uint32_t w = Rd32(base + f + 1828), weapon = w < 72 ? Rd32(base + kWeapons + 4 * w) : 0;
  const uint32_t variant = Rd32(base + f + 216);
  if (weapon) {
    const auto saved = ctx;
    ctx.r3.u64 = weapon;
    sub_821CE318(ctx, base);
    ctx = saved;
    if (Rd32(base + weapon + 96) == f) Wr32(base + weapon + 96, 0), Wr32(base + weapon + 44, 0xFFFFFFFFu);
  }
  Wr32(base + f + 1828, 0xFFFFFFFFu);
  uint32_t next = 0;
  for (uint32_t k : kStandActs)
    if (RawJumpAct(ctx, base, f, k, 0, 0, 0.0f)) {
      next = k;
      break;
    }
  Note(fmt::format("pick-up: fighter {} still in act {} ({}) after {} updates - weapon {} let go -> act {}", slot, act, variant,
                   p.t, int32_t(w), next));
  p = {};
}

// HCTP's acts for him alone take no weapon along: the pair with it is parted and it falls (15160; 2011's table by 15305), hurting nobody [C re_play_rules.md 13.4, 13.5
// (ChkDouki)]. 2011's own reactions let it go in the game's hit code, which our starts don't pass: a computer man ran at a window with a table in
// his hands, 12516 started with it still in them, and it threw him about (user, 28 Dec: SYM room 128, 09:09:02 of that log). So it goes first,
// from where he holds it, while no act of ours has moved him yet.
struct Dropped {
  uint32_t f = 0, w = 0, key = 0;
};
static Dropped g_dropped[8];
static const AtMatchStart g_fresh_dropped([] { Fresh(g_dropped); });

uint32_t DroppedFor(const uint8_t* base, uint32_t f) {
  for (Dropped& d : g_dropped)
    if (f && d.f == f) {
      if ((Rd32(base + f + 212) & 0x7FFF) == d.key) return d.w;
      d = {};
    }
  return 0;
}

static void Drops(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key) {
  const uint32_t held = f ? Rd32(base + f + 1828) : 72, w = held < 72 ? Rd32(base + kWeapons + 4 * held) : 0;
  if (!w || key >= 15000) return;  // (an act with a weapon)
  const uint32_t was = Rd32(base + w + 212);
  LetGoOfWeapon(ctx, base, f);
  if (const int i = Slot(base, f); i >= 0 && i < 8) g_dropped[i] = {f, w, key};
  Note(fmt::format("weapon: fighter {} drops {} (slot {}, act {} -> {}): act {} takes none along", Slot(base, f), Rd32(base + w + 80), held, was,
                   Rd32(base + w + 212), key));
}

// The game's act start without the act player's tracking: RawJumpAct.
bool TestJumpAct(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t x) {
  if (RoomMan(base, f) && HasKey(ctx, base, key, x, 0)) Drops(ctx, base, f, key);
  return RawJumpAct(ctx, base, f, key, x, 0, 0.0f);
}

constexpr uint32_t kOwnKind = 60;
// (HCTP's act, 2011's number of it, how many variants HCTP has)
constexpr uint32_t kReactions[][3] = {{300, 300, 6}, {370, 303, 3}, {390, 306, 2}, {391, 307, 2}, {400, 302, 3},
                                      {410, 308, 1}, {411, 309, 1}, {330, 330, 5}, {360, 360, 4}, {380, 380, 1}};

uint32_t ReactionKinds(uint32_t hctp) {
  for (const auto& r : kReactions)
    if (r[0] == hctp) return r[2];
  return 1;
}

HitAct React(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t hctp, uint32_t variant, uint32_t other) {
  for (const auto& r : kReactions)
    if (r[0] == hctp && RawJumpAct(ctx, base, f, r[1], kOwnKind + variant, 0, 0.0f)) return {r[1], kOwnKind + variant};
  const HitAct plays = HitActOf(hctp, other);
  return RawJumpAct(ctx, base, f, plays.act, plays.kind, 0, 0.0f) ? plays : HitAct{0, 0};
}

uint32_t ReactsWith(const uint8_t* base, uint32_t f) {
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF, kind = Rd32(base + f + 216);
  if (kind >= kOwnKind && kind < kOwnKind + 6) {
    for (const auto& r : kReactions)
      if (r[1] == act) return r[0];
    return 0;
  }
  if (act >= 300 && act < 306) return act < 303 ? 300 : 370;
  return act == 306 ? 390 : act == 307 ? 391 : act == 308 ? 410 : act == 309 ? 411 : act == 330 || act == 360 || act == 380 ? act : 0;
}

// (StageNear: hctp.h) The game's own test (sub_826AB2E8) first marks, triangle by triangle, whether it is near the sphere (sub_826A9CD8, its +92: the
// sphere's x range, how far it is from the plane, -1/2 r to r, and from the triangle's middle), then tests the marked ones in their order. So with
// a sphere of r + 2 s about the same place every triangle that any sphere of r within s could touch is marked [C asm]. Those, in the same order, go into a stage of
// their own on the guest stack: the stage's head with its own list. The normal of the last hit (+192) is written back.
constexpr float kNearR = 2.5f;       // (the largest sphere it serves)
constexpr uint32_t kNearMost = 512, kNearHead = 0x100, kNearRoom = kNearHead + 4 * kNearMost + 0x100;
struct NearSet {
  bool on = false;
  uint32_t trip = 0, at = 0, count = 0;  // (the stage; ours on the stack)
  float c[3] = {}, s = 0;
};
static thread_local NearSet t_near;
static const bool g_near_check = [] { const char* v = std::getenv("SVR2011_TEST_STAGE_NEAR"); return v && *v == '2'; }();  // (every answer against the whole stage's)
static const bool g_near_off = [] { const char* v = std::getenv("SVR2011_TEST_STAGE_NEAR"); return v && *v == '0'; }();

StageNear::StageNear(PPCContext& ctx, uint8_t* base) : ctx_(ctx), base_(base), r1_(ctx.r1.u64) {
  t_near = {};
  if (g_near_off) return;
  t_near.at = (ctx.r1.u32 - kNearRoom + 0x80) & ~15u;
  ctx.r1.u64 = (ctx.r1.u32 - kNearRoom) & ~15u;  // (the callees' frames below it)
}
StageNear::~StageNear() {
  t_near = {};
  ctx_.r1.u64 = r1_;
}
void StageNear::Around(float x, float y, float z, float s) {
  t_near.on = false;
  const uint32_t stage = Rd32(base_ + kStage), trip = stage ? Rd32(base_ + stage + 22516 + 4 * kParkingTrip) : 0;
  const uint32_t list = trip ? Rd32(svr2011::GuestMem(base_, trip) + 180) : 0, all = trip ? Rd32(svr2011::GuestMem(base_, trip) + 176) : 0;
  if (!t_near.at || !list || !all) return;
  float c[3] = {x, y, z};
  if (StageSphere(ctx_, base_, c, kNearR + 2.0f * s, 1) < 0) return;
  const uint32_t ours = t_near.at + kNearHead;
  uint32_t n = 0;
  for (uint32_t k = 0; k < all; ++k) {
    const uint32_t tri = Rd32(svr2011::GuestMem(base_, list) + 4 * k);
    if (!svr2011::GuestMem(base_, tri)[92]) continue;
    if (n == kNearMost) return;  // (too many: the whole stage, as before)
    Wr32(base_ + ours + 4 * n++, tri);
  }
  for (uint32_t o = 0; o < kNearHead; o += 4) Wr32(base_ + t_near.at + o, Rd32(svr2011::GuestMem(base_, trip) + o));
  Wr32(base_ + t_near.at + 176, n), Wr32(base_ + t_near.at + 180, ours);
  t_near.trip = trip, t_near.count = n, t_near.s = s, t_near.c[0] = x, t_near.c[1] = y, t_near.c[2] = z, t_near.on = true;
}

// near: with the triangles of t_near alone where they have all it can touch.
static thread_local uint32_t t_walks = 0;  // (tests of the whole stage: SphereTest)
static int SphereTest(PPCContext& ctx, uint8_t* base, float* c, float r, int tries, uint32_t* first, bool near_only) {
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  if (!trip || !Rd32(base + trip + 176)) return -1;
  const auto saved = ctx;
  const uint32_t sp = (saved.r1.u32 - 0x400) & ~15u, sph = sp + 0x200;  // (the sphere below the callee frames)
  for (uint32_t o = 0; o < 64; o += 4) Wr32(base + sph + o, 0);
  WrF(base + sph + 16, c[0]), WrF(base + sph + 20, c[1]), WrF(base + sph + 24, c[2]), WrF(base + sph + 28, 1.0f);
  WrF(base + sph + 32, r);
  Wr32(base + sph + 36, 0x80);  // (class-2 triangles too; 0x2 clear: ordinary walls and floors)
  int pushes = 0;
  for (; pushes < tries; ++pushes) {
    bool few = false;
    if (near_only && t_near.on && t_near.trip == trip && r <= kNearR) {
      const float dx = RdF(base + sph + 16) - t_near.c[0], dy = RdF(base + sph + 20) - t_near.c[1], dz = RdF(base + sph + 24) - t_near.c[2];
      few = dx * dx + dy * dy + dz * dz <= t_near.s * t_near.s;
    }
    ctx.r1.u64 = sp, ctx.r3.u64 = few ? t_near.at : trip, ctx.r4.u64 = sph, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 255;
    if (few) {
      if (t_near.count) {
        sub_826AB2E8(ctx, base);
        // (the touched wall's normal: written only for an answer of the first kind with a type)
        if (const uint32_t got = ctx.r3.u32, wall = got & 0xFF; !(got >> 24) && wall && wall != 0xFF)
          for (uint32_t o = 192; o < 208; o += 4) Wr32(svr2011::GuestMem(base, trip) + o, Rd32(base + t_near.at + o));
      } else {
        ctx.r3.u64 = 0;
      }
      svr2011::HctpMovingSolids(ctx, base, trip, sph);  // (the taxis: the hook of sub_826AB2E8 has them for the stage itself alone)
    } else {
      ++t_walks;
      sub_826AB2E8(ctx, base);
    }
    if (ctx.r3.u32 == 0) break;
    if (first && !*first) *first = ctx.r3.u32;
  }
  c[0] = RdF(base + sph + 16), c[1] = RdF(base + sph + 20), c[2] = RdF(base + sph + 24);
  ctx = saved;
  return pushes;
}

// SVR2011_TEST_STAGE_ASKS=1 (what needn't be asked left out) | 2 (all asked, as before) | 3 (as 1, and NearFloor): every 600 match updates, who asked the stage how often and how many times all its triangles were gone through.
static const char g_asks = [] { const char* v = std::getenv("SVR2011_TEST_STAGE_ASKS"); return v ? *v : '0'; }();
constexpr bool kAskLess = true;  // (on, 30 Dec: 1 against 2 the same in every step on two PCs - ASK1 Station 5400, ASK2 rooms with drops 5400, ASK3 doors 4500)
bool AskAll() { return g_asks == '2' || (g_asks == '0' && !kAskLess); }
constexpr bool kNearFloor = true;  // (on, 30 Dec: 3 against 2 the same in every step on two PCs - ASK1 Station 5400, ASK2 rooms with drops 5400, there every answer also held against the whole stage: none other)
bool NearFloor() { return g_asks == '3' || (g_asks == '0' && kNearFloor); }
bool StageNearOn() { return t_near.at != 0; }

static void CountAsk(const uint8_t* base, const std::source_location& at, uint32_t walks) {
  static std::mutex mutex;
  static std::map<std::pair<std::string, uint32_t>, std::pair<uint32_t, uint32_t>> sites;
  static uint32_t from = 0;
  const std::lock_guard lock(mutex);
  const std::string_view file = at.file_name();
  auto& s = sites[{std::string(file.substr(file.find_last_of("/\\") + 1)), at.line()}];
  ++s.first, s.second += walks;
  const uint32_t now = Rd32(base + 0x82E3CD0C);
  if (now < from) from = now, sites.clear();
  if (now - from < 600) return;
  std::string text;
  for (const auto& [site, n] : sites)
    text += fmt::format(" {}:{} {:.2f}/{:.2f}", site.first, site.second, float(n.first) / float(now - from), float(n.second) / float(now - from));
  REXLOG_INFO("hctp: stage asks in room {}, updates {} to {} (asks/whole walks an update):{}", HctpRoom(), from, now, text);
  from = now, sites.clear();
}

static int StageSphereAsked(PPCContext& ctx, uint8_t* base, float* c, float r, int tries, uint32_t* first);
int StageSphere(PPCContext& ctx, uint8_t* base, float* c, float r, int tries, uint32_t* first, std::source_location at) {
  if (g_asks == '0') return StageSphereAsked(ctx, base, c, r, tries, first);
  const uint32_t had = t_walks;
  const int n = StageSphereAsked(ctx, base, c, r, tries, first);
  CountAsk(base, at, t_walks - had);
  return n;
}

static int StageSphereAsked(PPCContext& ctx, uint8_t* base, float* c, float r, int tries, uint32_t* first) {
  if (!g_near_check || !t_near.on) return SphereTest(ctx, base, c, r, tries, first, true);
  float whole[3] = {c[0], c[1], c[2]};
  const float from[3] = {c[0], c[1], c[2]};
  const int n = SphereTest(ctx, base, whole, r, tries, nullptr, false), got = SphereTest(ctx, base, c, r, tries, first, true);
  static std::atomic<uint32_t> asked{0}, wrong{0};
  if ((n != got || std::memcmp(whole, c, sizeof whole)) && ++wrong <= 20)
    REXLOG_WARN("hctp: stage near: ({} {} {}) r {}: {} ({} {} {}), the whole stage {} ({} {} {})", from[0], from[1], from[2], r, got, c[0], c[1], c[2], n, whole[0],
                whole[1], whole[2]);
  if (++asked % 20000 == 0) REXLOG_INFO("hctp: stage near: {} asked, {} not as the whole stage", asked.load(), wrong.load());
  return got;
}

// Each ball from the same place; between them the shifts aren't added up: for x and for z on its own the largest of all counts [C 0x1decdc to 0x1dee0c].
bool OutOfWallsBy(PPCContext& ctx, uint8_t* base, std::initializer_list<std::array<float, 4>> balls, float* dx, float* dz) {
  *dx = *dz = 0.0f;
  for (const auto& b : balls) {
    float c[3] = {b[0], b[1], b[2]};
    if (StageSphere(ctx, base, c, b[3], 8) <= 0) continue;  // (one push a call: enough of them for a corner's faces and the floor)
    const float x = c[0] - b[0], z = c[2] - b[2];
    if (!std::isfinite(x + z)) continue;
    if (std::fabs(x) > std::fabs(*dx)) *dx = x;
    if (std::fabs(z) > std::fabs(*dz)) *dz = z;
  }
  return *dx != 0.0f || *dz != 0.0f;
}

struct PoseHold {
  uint32_t f = 0;
  float x = 0, z = 0;
};
static PoseHold g_pose_holds[8];
static const AtMatchStart g_fresh_holds([] { Fresh(g_pose_holds); });

bool StartAct(PPCContext& ctx, uint8_t* base, uint32_t f, const Act& a, const char* why) {
  const int slot = Slot(base, f);
  if (slot < 0) return false;
  if (!a.again) g_pose_holds[slot] = {};
  if (!a.keeps && HasKey(ctx, base, a.key, a.x, a.y)) Drops(ctx, base, f, a.key);
  if (!RawJumpAct(ctx, base, f, a.key, a.x, a.y, a.start)) {
    Note(fmt::format("act {} ({}, {}) not in the room bank - fighter {} not started ({})", a.key, a.x, a.y, slot, why));
    return false;
  }
  // (the same act again - a loop, a held pose - is quiet; 'again' keeps its clock, else the clock starts over)
  const bool same = g_run[slot].f == f && g_run[slot].key == a.key;
  if (g_run[slot].f == f && g_run[slot].key && !same)
    Note(fmt::format("act {} on fighter {} replaced by our act {} ({})", g_run[slot].key, slot, a.key, why));
  Track(base, slot, f, a, a.end, 0, why);
  g_run[slot].hold_yaw = kHoldYaw;
  ApplyColl(base, f, a.coll);
  SetDamage(base, f, a.key);
  if (!same)
    Note(fmt::format("act {} ({}, {}) on fighter {} - {}: end {}, collision {}, limit {} updates, at {}", a.key, a.x, a.y, slot,
                     why, EndName(g_run[slot].end), CollName(a.coll), g_run[slot].limit, Where(base, f)));
  return true;
}

// (the act started again at that tick every update. On its first tick the way the act's root had carried him isn't in his
// place yet, so he is put where his body was, not at the object: held at the object he stood 7.4 nearer the room, his leg
// through the toilet's shut door [C build 32 m32_toilet2 u 3150-3315: body z -425.03 -> -417.64, head -431.9 -> -424.5])
void HoldPose(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t y, float hold, const char* why) {
  const int slot = Slot(base, f);
  const uint32_t body = f ? Rd32(base + f + 304) : 0;
  if (slot < 0 || !body || !Playing(base, f, key) || RdF(base + f + 24) < hold) return;
  PoseHold& h = g_pose_holds[slot];
  if (h.f != f) {
    h = {f, RdF(base + body), RdF(base + body + 8)};
    Note(fmt::format("act {} on fighter {} held at tick {:.0f}, his body at ({:.1f} {:.1f})", key, slot, hold, h.x, h.z));
  }
  const float at_y = RdF(base + f + 292), yaw = RdF(base + f + 276);
  StartAct(ctx, base, f, {.key = key, .y = y, .start = hold, .end = End::Hold, .coll = Coll::Pass, .again = true}, why);
  PlaceFighter(base, f, h.x, at_y, h.z, yaw);
}

bool StartPair(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t vic, const Act& a, End att_end, End vic_end,
               const char* why) {
  const int sa = Slot(base, att), sv = Slot(base, vic);
  for (int s : {sa, sv})
    if (s >= 0) g_pose_holds[s] = {};
  if (sa < 0 || sv < 0 || att == vic) return false;
  if (!HasKey(ctx, base, a.key, a.x, 0) || !HasKey(ctx, base, a.key, a.x, 1)) {
    Note(fmt::format("pair act {} ({}, 0 / 1) not in the room bank - not started ({})", a.key, a.x, why));
    return false;
  }
  for (int s : {sa, sv})
    if (g_run[s].key) Note(fmt::format("act {} on fighter {} replaced by our pair act {} ({})", g_run[s].key, s, a.key, why));
  if (!a.keeps) Drops(ctx, base, att, a.key);
  Drops(ctx, base, vic, a.key);
  // (what he keeps in his hands has a motion of its own in some acts, track 2 - SYM's I QUIT: the microphone. The game starts such a pair with
  // sub_8218FC28: the same pair start, then the weapon's track and its link to him. By sub_8218F550 alone the weapon stays in its last motion)
  const uint32_t held = a.keeps ? Rd32(base + att + 1828) : 72, thing = held < 72 ? Rd32(base + kWeapons + 4 * held) : 0;
  const bool three = thing && Rd32(base + thing + 96) == att && HasKey(ctx, base, a.key, a.x, 2);
  if (kPairThroughGame) {
    const auto saved = ctx;
    ctx.r3.u64 = att, ctx.r4.u64 = vic;
    if (three) {
      ctx.r5.u64 = thing, ctx.r6.u64 = a.key, ctx.r7.u64 = a.x;
      sub_8218FC28(ctx, base);
    } else {
      ctx.r5.u64 = a.key, ctx.r6.u64 = a.x;
      sub_8218F550(ctx, base);
    }
    ctx = saved;
  } else {
    RawJumpAct(ctx, base, att, a.key, a.x, 0, 0.0f);
    RawJumpAct(ctx, base, vic, a.key, a.x, 1, 0.0f);
  }
  Act at = a, av = a;
  at.y = 0, av.y = 1, at.again = av.again = false;
  Track(base, sa, att, at, att_end, vic, why);
  Track(base, sv, vic, av, vic_end, att, why);
  ApplyColl(base, att, a.coll);
  ApplyColl(base, vic, a.coll);
  const bool linked = Rd32(base + att + 96) == vic && Rd32(base + vic + 96) == att;
  if (a.keeps)
    Note(fmt::format("pair act {}: fighter {} keeps slot {}, {}", a.key, sa, int32_t(Rd32(base + att + 1828)),
                     !three ? "no track of its own" : (Rd32(base + thing + 212) & 0x7FFF) == a.key ? "its own track 2 plays" : "its track 2 did NOT start"));
  Note(fmt::format("pair act {} ({}) fighters {} (drives, end {}) and {} (end {}) - {}: {}, collision {}, limit {} updates", a.key,
                   a.x, sa, EndName(g_run[sa].end), sv, EndName(g_run[sv].end), why,
                   kPairThroughGame ? (linked ? "linked" : "NOT linked") : "two plain starts", CollName(a.coll), g_run[sa].limit));
  return true;
}

void Stand(PPCContext& ctx, uint8_t* base, uint32_t f, bool force, const char* why) {
  const int slot = Slot(base, f);
  if (slot < 0) return;
  if (!force && OnFeet(ReadState(base, f).pose) && !g_run[slot].key) return;
  if (g_run[slot].f == f && g_run[slot].key)
    Note(fmt::format("act {} on fighter {} replaced: stood up ({})", g_run[slot].key, slot, why)), Drop(slot, Release::Ours, 0);
  // (with a weapon in his hands the game has its own walk, 20400 (sub_82296FA8), and goes to it itself wherever it puts men
  // on their feet backstage by +1828, sub_825C62A0 / 825C64C0 [C asm]. By way of 1700 he came into the empty
  // hands' 20500 and let the weapon fall [C t42_weapq u 4142-4144: dropped after both doors])
  const uint32_t held = Rd32(base + f + 1828), weapon = held < 72 ? Rd32(base + kWeapons + 4 * held) : 0;
  if (weapon && Rd32(base + weapon + 96) == f) {
    PlaceRoot(base, f, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
    const auto saved = ctx;
    ctx.r3.u64 = f;
    sub_82296FA8(ctx, base);
    ctx = saved;
    Note(fmt::format("fighter {} stands with weapon {}: act {} ({})", slot, held, Rd32(base + f + 212) & 0x7FFF, why));
    if (BackstageWalk(Rd32(base + f + 212) & 0x7FFF)) return;
  }
  for (uint32_t k : kStandActs)
    if (RawJumpAct(ctx, base, f, k, 0, 0, 0.0f)) return;
}

// f is in a pin, on top or under it (+516 is 2 on the man who pins, the port's pin count goes by it too): it is broken up, the
// one on his feet, the other left lying. -> false: he is in none.
bool BreakPin(PPCContext& ctx, uint8_t* base, uint32_t f, const char* by) {
  const uint32_t o = f ? Rd32(base + f + 96) : 0;
  if (Slot(base, f) < 0 || Slot(base, o) < 0) return false;
  const bool mine = Rd32(base + f + 516) == 2, his = Rd32(base + o + 516) == 2 && Rd32(base + o + 96) == f;
  if (!mine && !his) return false;
  const uint32_t on = mine ? f : o, under = mine ? o : f;
  Wr32(base + on + 516, 0);
  if (Rd32(base + under + 96) == on) Wr32(base + under + 96, 0);
  Wr32(base + on + 96, 0);
  const uint32_t acts[2] = {Rd32(base + on + 212) & 0x7FFF, Rd32(base + under + 212) & 0x7FFF};
  TestJumpAct(ctx, base, under, 0);
  Stand(ctx, base, on, true, "his pin is broken up");
  Note(fmt::format("pin: {} breaks up fighter {}'s pin of fighter {} (acts {} and {})", by, Slot(base, on), Slot(base, under), acts[0], acts[1]));
  return true;
}

void Adopt(uint8_t* base, uint32_t f, End end, const char* why) { Adopt(base, f, Act{.end = end}, why); }

void Adopt(uint8_t* base, uint32_t f, Act a, const char* why) {
  const int slot = Slot(base, f);
  if (slot < 0) return;
  const uint32_t key = Rd32(base + f + 212) & 0x7FFF;
  a.key = key, a.x = Rd32(base + f + 216), a.y = Rd32(base + f + 220);
  Track(base, slot, f, a, a.end, 0, why);
  ApplyColl(base, f, a.coll);
  Note(fmt::format("act {} on fighter {} (started by the game) - {}: end {}, limit {} updates, at {}", key, slot, why,
                   EndName(g_run[slot].end), g_run[slot].limit, Where(base, f)));
}

void ActAt(int i, uint32_t f, uint32_t* key, int* t) {
  const Running& r = g_run[i];
  *key = r.f == f ? r.key : 0, *t = r.f == f ? r.t : 0;
}

uint32_t OurAct(uint8_t* base, uint32_t f) {
  const int slot = Slot(base, f);
  if (slot < 0 || g_run[slot].f != f || !g_run[slot].key) return 0;
  return (Rd32(base + f + 212) & 0x7FFF) == g_run[slot].key ? g_run[slot].key : 0;
}

bool Playing(uint8_t* base, uint32_t f, uint32_t key) { return key && OurAct(base, f) == key; }

Release LastRelease(uint8_t* base, uint32_t f, uint32_t key, int within) {
  const int slot = Slot(base, f);
  if (slot < 0) return Release::None;
  const Released& r = g_released[slot];
  if (r.f != f || r.key != key || g_update - r.at > uint32_t(within)) return Release::None;
  return r.how;
}

// The sounds of HCTP's own hit reactions (React): no act of the player's, so their 'actse' lines are asked for here; the lines name act | kind << 16.
static void ReactionSounds(uint8_t* base, int i) {
  const uint32_t f = RoomChar(base, uint32_t(i)), body = f ? Rd32(base + f + 304) : 0;
  const uint32_t kind = f ? Rd32(base + f + 216) : 0;
  if (!body || kind < kOwnKind || kind >= kOwnKind + 6 || !ReactsWith(base, f)) return;
  const uint32_t key = (Rd32(base + f + 212) & 0x7FFF) | kind << 16;
  const float to = RdF(base + f + 24) / float(kTicksPerFrame);
  Sounded& sd = g_sounded[i];
  if (sd.f != f || sd.key != key || to < sd.upto) sd = {f, key, -1.0f};  // (a new start of it)
  if (to <= sd.upto) return;
  ActSounds(base, key, sd.upto, to, RdF(base + body), RdF(base + body + 4), RdF(base + body + 8));
  sd.upto = to;
}

void UpdateActs(PPCContext& ctx, uint8_t* base) {
  // (only updates where the match moved on count: the pause menu, a loading stop or a frozen match end nothing early
  // and use none of an act's time limit)
  static uint32_t last_match = 0;
  static const AtMatchStart fresh([] { last_match = 0; });
  const uint32_t match = Rd32(base + kMatchFrames) + g_after_end;  // (and on under the result: hctp.h)
  if (match == last_match) return;
  last_match = match;
  // (the men frozen under the results: the winner's seat on the forklift ran into its limit there, and he fell off it [C tm14_veh12fr])
  if (g_results_come) return;
  ++g_update;
  PoseUpdate(base);
  for (int i = 0; i < 8; ++i) {
    Running& r = g_run[i];
    if (!r.key) {
      ReactionSounds(base, i);
      continue;
    }
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (f != r.f) {  // (another wrestler in the slot: a new match, a tag)
      r = {};
      continue;
    }
    const uint32_t now = Rd32(base + f + 212) & 0x7FFF;
    const float frame = RdF(base + f + 24);
    if (now != r.key) {
      // the game changed it: his act's own jump at (or near) its end, or a hit / a move - let go, his act stays his
      const bool own_end = r.over > 0 || (r.frames > 0 && r.last_frame >= LastTick(r.frames) - 4.0f);
      const uint32_t partner = r.partner, key = r.key;
      const Running was = r;
      Note(fmt::format("act {} on fighter {} {} {} after {} updates (frame {:.1f} of {}; {}) at {}", key, i,
                       own_end ? "ended by its own jump to" : "replaced by the game: now", now, r.t, r.last_frame, r.frames,
                       r.why, Where(base, f)));
      Drop(i, own_end ? Release::OwnEnd : Release::Replaced, now);
      // (a floor act: the end's re-base onto his body can be past a wall - r3_hctp32_ai u 3436, the treadmill
      // step-off 6 outside room 32 - tested from where it started; then out of the walls)
      if (was.stay_in && !DoorSceneActive()) {
        CrossBack(ctx, base, i, f, was.sx, was.sy, was.sz, "its act's end");
        FreePlace(ctx, base, f, i);
      }
      if (was.onto && !DoorSceneActive()) OntoTop(base, f, i);
      // (a pair: the other one's act is cut short)
      if (partner)
        if (const int ps = Slot(base, partner); ps >= 0 && g_run[ps].f == partner && g_run[ps].key == key &&
                                                (Rd32(base + partner + 212) & 0x7FFF) == key)
          // (held to his own end: the driving side's shorter act over and he on his feet - the crate's 12513, 264 updates
          // for the thrower [C the user's game, build 27, 07:42:05] - leaves the other one held, not let out with him)
          if (g_run[ps].end == End::Hold && (own_end || BackstageWalk(now) || OnFeet(ReadState(base, f).pose))) {
            g_run[ps].partner = 0;
            if (Rd32(base + partner + 96) == f) Wr32(base + partner + 96, 0);
            Note(fmt::format("act {} on fighter {} stays held ({}): his partner's side is over", key, ps, g_run[ps].why));
          } else
            Finish(ctx, base, ps, g_run[ps].stop, "cut short (its partner left the pair)");
      continue;
    }
    if (++r.t <= 2) SetDamage(base, f, r.key);  // (again, in case the game's record is read an update after the start)
    // (its sounds for the frames played since the last update - HCTP data frames, the act's key as the converter's
    // 'actse' lines name it; at the body, which moves with the act's root: audio.cpp). Each key once per play of the
    // act: a held act restarted near its end (.again, every update - the locker, the crate, the toilet) doesn't sound
    // its keys again [C se21_room32_400 / 405: ~265 sounds in 3.6 s]; a fresh start from its first frame does.
    if (const uint32_t body = Rd32(base + f + 304)) {
      Sounded& sd = g_sounded[i];
      const float to = frame / float(kTicksPerFrame);
      // (a new start of it - its first update (an .again restart keeps t) - or a restart from its first frame)
      if (sd.f != f || sd.key != r.key || r.t == 1 || (frame < 1.0f && r.last_frame >= 1.0f)) sd = {f, r.key, -1.0f};
      if (to > sd.upto) {
        ActSounds(base, r.key, sd.upto, to, RdF(base + body), RdF(base + body + 4), RdF(base + body + 8));
        sd.upto = to;
      }
    }
    ApplyColl(base, f, r.coll);  // (motion events can change the act flags mid-act)
    if (r.off_walls && !DoorSceneActive()) HoldOffWalls(ctx, base, f, r.why.c_str());
    if (r.hold_yaw && !r.partner) {
      const float yaw = RdF(base + f + 276), turn = std::remainder(yaw - r.yaw, 6.2831853f);
      if (std::isfinite(turn) && std::fabs(turn) > 0.01f) {
        if (!r.turned)
          Note(fmt::format("act {} on fighter {}: the game turned him {:.2f} -> {:.2f} - held at {:.2f}", r.key, i, r.yaw, yaw,
                           r.yaw));
        r.turned = true;
        WrF(base + f + 276, r.yaw);
      }
    }
    // (its last frame: known length - the frame on its last one; unknown - the frame standing still a long while.
    // A frame held back on purpose - a hit stop, a gimmick holding a pose - isn't its last one, or is a held act)
    r.still = r.last_frame >= 0.0f && frame == r.last_frame ? r.still + 1 : 0;
    // (the clock runs on past a motion's end: past its last data frame it is over)
    const bool last = r.frames > 0 ? frame >= LastTick(r.frames) : r.still >= kStillUnknown;
    r.over = last ? r.over + 1 : 0;
    r.last_frame = frame;
    if (r.end != End::Hold && r.over >= kOverAfter) {
      Finish(ctx, base, i, r.end, "is over (held its last frame)");
      continue;
    }
    if (r.t > r.limit) Finish(ctx, base, i, r.stop, "hit its time limit");
  }
  // Act ends the act player doesn't own: the game's own act changes (a weapon act's end, a reaction's end ...) can
  // jump him into a prop or a wall - r2_hctp30_ai3 u 2299: 15490 -> 20400, 14 units into the intact stack 202_1.
  // The same free-place test as our own ends, for any act change that jumped. Not a pair (the pair places both),
  // not a climb or a cinematic, not one of ours (Finish tested it), not one we hold in place, not in a door scene.
  if (DoorSceneActive()) return;
  for (int i = 0; i < 8; ++i) {
    const FState& s = State(i);
    EndLongPickUp(ctx, base, i, s.f, s.act);
    // A pair move of the game's (not ours: the room's pair acts go over rims and railings on purpose): at its end
    // each of the two is tested along the way from where he stood before it. Its start: linked both ways, or one
    // way with both in the same act (5006: the driven one's +96 was -1); its end for each: his act changes (the
    // other one can stay in it a while longer, still moving)
    {
      const bool mine = s.pose == Pose::RoomAct || (g_run[i].f == s.f && g_run[i].key);
      // (a +96 left over after a move, both standing or walking: no pair)
      const bool afoot = s.pose == Pose::Idle || s.pose == Pose::Walk || s.pose == Pose::Run ||
                         s.pose == Pose::WhipRun || s.pose == Pose::Stance;
      PairFrom& pf = g_pair_from[i];
      if (pf.f && pf.f != s.f) pf = {};
      if (!pf.f && s.f && !mine && !afoot) {
        bool start = s.paired;
        for (int j = 0; !start && j < 8; ++j) {
          const FState& o = State(j);
          start = j != i && o.f && o.act == s.act && (o.partner == s.f || s.partner == o.f);
        }
        if (start)
          pf = s.has_prev ? PairFrom{s.f, s.act, s.prev_px, s.prev_py, s.prev_pz} : PairFrom{s.f, s.act, s.px, s.py, s.pz};
      } else if (pf.f && s.act != pf.act) {
        const PairFrom from = pf;
        pf = {};
        if (s.pose != Pose::RoomAct && s.pose != Pose::Climb && s.pose != Pose::Entrance && !(g_run[i].f == s.f && g_run[i].key)) {
          Note(fmt::format("fighter {}: a pair move ended (act {} -> {}) - tested from where it started ({:.1f} {:.1f})", i,
                           from.act, s.act, from.x, from.z));
          CrossBack(ctx, base, i, s.f, from.x, from.y, from.z, "a pair move's end");
          FreePlace(ctx, base, s.f, i);
          continue;
        }
      }
    }
    // (one of our ends, an update on: tested where the game left him - unless a new act of ours or a pair has him)
    if (Recheck& rc = g_recheck[i]; rc.f && rc.at <= g_update) {
      const bool again = rc.at == g_update && s.f == rc.f && !s.paired && !(g_run[i].f == s.f && g_run[i].key) &&
                         g_freed[i] != g_update + 1;
      rc = {};
      if (again) {
        Note(fmt::format("fighter {}: our act's end, an update on (moved {:.1f}) - free-place test again", i, s.speed));
        FreePlace(ctx, base, s.f, i);
        continue;
      }
    }
    if (!s.f || s.act == s.prev_act || !(s.speed > kJumpPlace) || s.paired) continue;
    if (s.pose == Pose::Climb || s.pose == Pose::Entrance || s.pose == Pose::PairDrive || s.pose == Pose::PairDriven)
      continue;
    if (g_freed[i] == g_update + 1 || (g_run[i].f == s.f && g_run[i].key)) continue;
    if (std::any_of(std::begin(g_held), std::end(g_held), [&](const Held& h) { return h.f == s.f && h.frames > 0; }))
      continue;
    if (Arriving(s.f)) continue;  // (the arrival check places him itself - world.cpp)
    Note(fmt::format("fighter {}: the game's act {} -> {} jumped {:.1f} - free-place test", i, s.prev_act, s.act, s.speed));
    // (past a wall: the jump's way from where the last update left him - r3_hctp30_ai2 t 69.5, the pair 5006's end
    // 3.5 past room 30's front wall. Not after a climb, an entrance or one of our acts: those go over walls on
    // purpose - ours test it themselves when they are floor acts)
    if (s.prev_pose != Pose::RoomAct && s.prev_pose != Pose::Climb && s.prev_pose != Pose::Entrance)
      CrossBack(ctx, base, i, s.f, s.prev_px, s.prev_py, s.prev_pz, "the game's act change");
    FreePlace(ctx, base, s.f, i);
  }
}

void ActPlaced(uint32_t f, float x, float y, float z, float yaw) {
  for (Running& r : g_run)
    if (f && r.f == f && r.key) r.sx = x, r.sy = y, r.sz = z, r.yaw = yaw;
}

void ForgetActs() {
  for (Running& r : g_run) r = {};
  for (Sounded& d : g_sounded) d = {};
  for (Released& r : g_released) r = {};
  for (uint32_t& u : g_freed) u = 0;
  for (Recheck& r : g_recheck) r = {};
  for (PairFrom& p : g_pair_from) p = {};
  for (PickUp& p : g_pickups) p = {};
  g_update = 0;
}

std::string ActLogFields(int slot) {
  const Running& r = g_run[slot];
  if (!r.key) return " ap=-";
  return fmt::format(" ap={} ap_t={}/{} ap_end={} ap_coll={} ap_over={}", r.key, r.t, r.limit, EndName(r.end),
                     CollName(r.coll), r.over);
}

// 2011's damage (sub_82220BC8) reads the man hurt, r4 [C asm]: his +2276 is the number (+1156) of who hurts him - his own:
// his own record at +2176 - and that man's record stands in his +2284.. (8 words of the other's +2172.., as sub_8218F550
// copies them for a pair). Build 36's throw and rider blows only filled the attacker's side, so they took nothing or
// whatever an older hit had left. His fields are put back after.
void DealDamage(PPCContext& ctx, uint8_t* base, uint32_t by, uint32_t to, const Damage* record, const char* why) {
  if (!by || !to || by == to) return;
  uint32_t had[8];
  const uint32_t who = Rd32(base + to + 2276);
  for (uint32_t i = 0; i < 8; ++i) {
    had[i] = Rd32(base + to + 2284 + 4 * i);
    Wr32(base + to + 2284 + 4 * i, record ? 0 : Rd32(base + by + 2172 + 4 * i));
  }
  if (record) Wr32(base + to + 2292, record->head << 27 | record->body << 22 | record->arms << 17 | record->legs << 12);
  Wr32(base + to + 2276, Rd32(base + by + 1156));
  const uint32_t word = Rd32(base + to + 2292);
  const auto saved = ctx;
  ctx.r3.u64 = by, ctx.r4.u64 = to;
  sub_82220BC8(ctx, base);
  ctx = saved;
  Wr32(base + to + 2276, who);
  for (uint32_t i = 0; i < 8; ++i) Wr32(base + to + 2284 + 4 * i, had[i]);
  Note(fmt::format("damage: fighter {} takes {} / {} / {} / {} from fighter {} - {}", Slot(base, to), word >> 27, word >> 22 & 31,
                   word >> 17 & 31, word >> 12 & 31, Slot(base, by), why));
}

bool HitReact(PPCContext& ctx, uint8_t* base, uint32_t f, const Act& a, const char* why, bool force) {
  if (!f) return false;
  const Pose p = ReadState(base, f).pose;
  if (!force && (p == Pose::Strike || p == Pose::RunStrike || p == Pose::Fall)) {
    Note(fmt::format("fighter {} not knocked over by what he hit ({}; {})", Slot(base, f), PoseName(p), why));
    return false;
  }
  // (thrown off the bike his body is up to 26 from his place: the reaction starts under his body [C t42_far42 u 5361, 6799,
  // 7450: he met the car with his body and was back at his place, 16 off, for the act])
  float x = 0, z = 0;
  // (HCTP puts his place under his body as an act changes. Hit on the bike he went 6.4 back in one update, from the seat to
  // his place [C t43_far43 u 8597])
  const bool carried = CarriedBody(f, &x, &z) || SeatedBody(f, &x, &z);
  const float y = RdF(base + f + 292), yaw = RdF(base + f + 276);
  if (!StartAct(ctx, base, f, a, why)) return false;
  if (carried) {
    Note(fmt::format("fighter {}: his reaction starts at his body ({:.1f} {:.1f}), {:.1f} from his place", Slot(base, f), x, z,
                     same::hypot(x - RdF(base + f + 288), z - RdF(base + f + 296))));
    PlaceFighter(base, f, x, y, z, yaw), SnapRoot(base, f, true);
  }
  return true;
}

// The hit-object reaction (HCTP 12014: variants 1-5 at random, 0-5 at the cars) for a wrestler driven into a gimmick.
void RumbleHit(PPCContext& ctx, uint8_t* base, uint32_t f) {
  if (!f) return;
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = 1;  // (the game asks itself: a computer man, the option, the replay [C asm])
  sub_823B4B48(ctx, base);
  ctx = saved;
}

// (the rumble: 12014, 1 to 5, for a man who isn't striking - who strikes isn't started above. A car's goes by its stages: room31.cpp
// [C re_play_rules.md 17.16])
void HitReaction(PPCContext& ctx, uint8_t* base, uint32_t f, bool car) {
  const bool hit = HitReact(ctx, base, f, {.key = kHitObject, .x = uint32_t(car ? RoomRand() % 6 : 1 + RoomRand() % 5)}, "driven into a room object");
  if (hit && !car) RumbleHit(ctx, base, f);
}

}  // namespace svr2011::hctp
