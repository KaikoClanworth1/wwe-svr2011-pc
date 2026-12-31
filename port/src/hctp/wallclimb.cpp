// HCTP rooms: climbing from the touched wall, as HCTP does (re_hctp_rules.md 3.1-3.3) - only in a room whose
// hctp.txt says 'climbattr 1' (its collision carries HCTP's attribute bytes and has no T21 / T22 spots); other rooms
// keep the T22 spots (climb.cpp).
//
// Each update, after the game's: a wrestler whose body touched a wall with one of HCTP's climb bytes (+455, the
// touched triangle's normal at +400 / +408) climbs it when
//  - he ran into it head-on (HCTP CaseDash: his facing within 34 degrees of into the wall) - his own run or a
//    whipped run pick the act (table 3.2). Never from walking or standing, for the CPU neither: the steering (follow.cpp)
//    runs it at the wall. (Until build 43 walking into it or holding the stick into it did too: ours, not HCTP's);
//  - 'ClimbOK' where HCTP asks it: facing within 45 degrees of into the wall and on the ground (y > -2.9).
// He faces into the wall (the normal + 180 degrees, HCTP SetClimbRot) and stays where the push-out left him; the act's
// root takes him up. 0xDB (the broken roof's climb-out) is HCTP's CaseFight case: standing or walking, a human
// player, the stick pushed into the wall.
//
// 2011's own wall switch (sub_82306B10, called by its walk / run handler for any touched byte) has its own cases for
// 0xD6-0xD9, 0xDF, 0xE0, 0xEA, 0xEB, 0xF0, 0xF3, 0xF5, 0xF6, 0xFA, 0xFC-0xFE and a default for the rest (a runner
// bounces off): in a climbattr room it is skipped for HCTP's climb bytes (climb.cpp's hook asks WallClimbByte), so
// it neither starts 2011's own acts nor stops the run before this sees it. 0xED (six walls of room 34; the common room wall is 0xFF) stays 2011's.
#include "hctp/hctp.h"

namespace svr2011::hctp {

namespace {

struct Rule {
  uint8_t attr;
  uint32_t own, whipped;  // our keys (0: HCTP's act isn't in the room bank - nothing happens)
  bool climb_ok;          // HCTP ClimbOK: facing into it, on the ground
  Coll coll;
};
// HCTP's acts -> the room bank: 256 -> 12501 (x1 12541, x2 12542), 262 -> 12502 (x1 12543, x2 12544), 263 -> 12503,
// 664 -> 12504 (build_room.py bank_h3); 12000 + n -> 12600 + n, 12500 + n -> 12800 + n (rooms 31-36)
constexpr Rule kRules[] = {
    {0xFE, 12501, 12502, true, Coll::Normal},   // car roofs (31)
    {0xFB, 12541, 12504, true, Coll::Normal},   // crate side (30)
    {0xFD, 12542, 12544, false, Coll::Normal},  // crate top -> walkway (30)
    {0xDD, 12616, 12616, true, Coll::Normal},
    {0xDC, 12823, 12823, false, Coll::Pass},    // the big truck, onto its trailer's roof (31)
    {0xF7, 12542, 0, false, Coll::Normal},
    {0xF4, 12503, 12503, false, Coll::Normal},  // ladder (30)
    {0xE6, 12817, 12817, false, Coll::Normal},  // up to the top level (33)
    {0xE7, 12816, 12816, false, Coll::Normal},
    {0xE8, 12816, 12816, false, Coll::Normal},
    {0xE0, 12669, 12669, false, Coll::Normal},  // Times Square ladders (33)
    {0xE5, 12501, 12502, true, Coll::Normal},
    {0xD9, 12542, 12504, true, Coll::Normal},
    {0xE3, 12621, 12621, false, Coll::Normal},  // fountain basin rim (35)
    {0xE2, 12628, 12628, false, Coll::Normal},  // water (36)
    {0xDF, 12503, 12503, false, Coll::Normal},  // cage panels (30)
    {0xDE, 12638, 12638, false, Coll::Pass},  // (HCTP sets 18A b6 as for 0xDC: through walls)
};
// HCTP's acts with no key in the bank (256 / 262 x3, 265-271, 291, 294, 677, 679, 1671, 12016 in room 30 ...) do
// nothing here, as HCTP's JumpStop.
constexpr uint8_t kRoofOut = 0xDB;
constexpr uint32_t kLadderAct = 12669, kLadderDownAct = 12670;  // (HCTP 12069 / 12070)

constexpr float kHeadOn = 0.83f;   // cos 34 degrees: HCTP CaseDash's 146..214 degree band
constexpr float kClimbOk = 0.707f; // cos 45 degrees: ClimbOK
// The player's own run reads as 20500, idle: 0.6-0.74 an update there, a walk 0.35 [C build 32 m32_ride u 8318-8360]; and
// the update that brings the touch may have stopped him: a run counts for kRanFor updates more.
constexpr float kRunSpeed = 0.55f;
constexpr int kRanFor = 6;
constexpr int kTryAgain = 30;      // updates after a climb (or a refused one) before the next

struct Walker {
  uint32_t f = 0;
  int ran = 0, wait = 0;  // (updates his run still counts; until the next climb)
  // ('game sym': the touch his last climb there began with. 2011 keeps the byte and the normal of the last wall it pushed him out of, however far he has
  // gone since: a computer man on the Boiler Room's gallery climbed thin air by the rail he had touched 18 s before, 10 up a time, from -32.6 to over
  // -209 [the user's log, 28 Dec 09:11:37-09:12:10]. The same touch again counts only with such a wall in front of him)
  uint8_t attr = 0;
  float nx = 0, nz = 0;
};
Walker g_walkers[8];

// The truck's climb: his hands are 2.7 in front of him, and he starts it 3.8 to 7 off the wall, so he hung beside it
// [C build 33 t33_truck u 1815-1849: hands at x 52.3-52.9, the wall at 48.9]. Drawn in to kHands off it over kDrawIn updates.
constexpr float kHands = 2.7f;
constexpr int kDrawIn = 8;
// (256 / 262: a run ends 3.0 to 3.6 off the wall in HCTP, by its balls of 3, and there the act starts [C 17.37]; ours starts it up
// to 7.2 off, so he is drawn in too)
constexpr float kRunStops = 3.3f;
struct DrawIn {
  uint32_t f = 0, key = 0;
  int t = 0;
  float x = 0, z = 0, dx = 0, dz = 0;  // (from where, how far)
};
DrawIn g_draw_in[8];

// (a room with 'game sym', whose two codes HCTP's rooms have no act for: over the rail 679, and 256 / 262 part 3)
constexpr Rule kSymRules[] = {{0xF7, 12542, 13902, false, Coll::Normal}, {0xFC, 13900, 13901, false, Coll::Normal}};

const Rule* RuleOf(uint8_t attr) {
  if (Cur().game)
    for (const Rule& r : kSymRules)
      if (r.attr == attr) return &r;
  for (const Rule& r : kRules)
    if (r.attr == attr) return &r;
  return nullptr;
}

void Note(const std::string& s) {
  REXLOG_INFO("hctp: {}", s);
  UpdateLogNote(s);
}

// 'game sym': the walls and floors left out while he climbs. SYM pushes a man with one sphere, 2011 with several, and those
// push the climber back from the wall: 6.5 in HCTP's 12501 [L t39_grab u 5671-5707], about 14 on SYM's ladder and 6 at its
// rail [the user's log, 24 Dec 03:10:46, 03:11:18] - as far as the act carries him in, so he ended at the edge and fell.
// HCTP: 256 and 262 have the push-out undone and ordinary triangles ignored by their default bits, 664 has not (re_play_rules.md
// 17.37 [C]). With the wall solid it held him 6.3 off it, 4.3 forward left him 2 short of a taxi's edge, and he slid off again
// after 10 of 18 climbs [C m18 tm18_taxiwalk].
bool FreeOfWall(uint32_t key) { return key == kArmedClimb || key == 12501 || key == 12502 || (key >= 12541 && key <= 12544); }
Coll CollOf(const Rule& r, uint32_t key) {
  if (Cur().game) return key != 13902 ? Coll::Pass : r.coll;
  return FreeOfWall(key) ? Coll::Pass : r.coll;
}

// 'game sym': where a climb began, so that its end can be put on the top he climbed (EndsOnTop).
struct Climbing {
  uint32_t f = 0, key = 0;
  float x = 0, y = 0, z = 0, yaw = 0;
};
Climbing g_climbing[8];

void NoteClimb(int i, uint32_t f, uint32_t key, float x, float y, float z, float yaw) {
  if (Cur().game && key != 13902) g_climbing[i] = {f, key, x, y, z, yaw};  // (13902: over the rail, down the other side)
}

// The top of the room's collision at (x, z) within 5 of height y, or NAN.
float TopNear(PPCContext& ctx, uint8_t* base, float x, float y, float z) {
  for (float h : {0.0f, 1.5f, -1.5f, 3.0f, -3.0f, 4.5f, -4.5f})
    if (const float top = FloorUnder(ctx, base, x, y + h, z); !std::isnan(top)) return top;
  return NAN;
}

// A climb is over: he stands on what he climbed, kInside in from its edge along his way or, on a narrow top (the Boiler
// Room's rails are about 6 deep), in its middle. SYM's own motions end 0.3 to 9 in; the act's end stays if it is further
// in than that. HCTP's rooms have their own rule for props (act.cpp OntoTop: the top of the prop's box). Not here (.onto): a
// SYM car's box ends at its roof, 17 up, and he climbs its bonnet, 9 to 12 up. He was put 5 over it, this rule then found no
// top (11 of 14 climbs), and a strike or a move kept him hanging there [the user's log, 24 Dec 07:38:59-07:40:52].
constexpr float kInside = 5.5f;   // (the probe is a sphere of 1.5: it finds the edge up to that much early)
constexpr float kLook = 30.0f, kLookStep = 0.5f, kLeastUp = 3.0f;

void EndsOnTop(PPCContext& ctx, uint8_t* base, int i) {
  const Climbing c = g_climbing[i];
  const uint32_t f = RoomChar(base, uint32_t(i));
  if (!c.f) return;
  if (c.f == f && Playing(base, f, c.key)) return;
  g_climbing[i] = {};
  if (c.f != f || !Cur().game || OurAct(base, f)) return;
  if (LastRelease(base, f, c.key) == Release::Replaced) return;  // (cut short by a hit or a move)
  const FState st = ReadState(base, f);
  const bool armed = (Rd32(base + f + 212) & 0x7FFF) == 15020;  // (the stand 15180 goes on into)
  if (st.paired || !(OnFeet(st.pose) || Lying(st.pose) || armed)) return;  // (hit off it, or already falling)
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  const float dx = FacingX(c.yaw), dz = FacingZ(c.yaw), in = (x - c.x) * dx + (z - c.z) * dz;
  const float bx = x - dx * in, bz = z - dz * in;  // (his way's line is where he is now: the ladder moved him sideways to it)
  float first = -1.0f, last = -1.0f;
  bool ends = false;
  for (float d = 0.0f; d <= kLook; d += kLookStep) {
    const float top = TopNear(ctx, base, bx + dx * d, y, bz + dz * d);
    if (!std::isnan(top) && top < c.y - kLeastUp) {
      if (first < 0) first = d;
      last = d;
    } else if (first >= 0) {
      ends = true;
      break;
    }
  }
  const std::string who = fmt::format("climb end: fighter {} act {} from ({:.1f} {:.1f} {:.1f}) at ({:.1f} {:.1f} {:.1f}), {:.1f} in",
                                      i, c.key, c.x, c.y, c.z, x, y, z, in);
  if (first < 0) {
    g_walkers[i].wait = kTryAgain;  // (counted from here: he drops back first)
    return Note(who + ": no top found - left there");
  }
  float to = std::max(in, first + kInside);
  if (ends) to = last - first < 2 * kInside ? (first + last) / 2 : std::min(to, last - kInside);
  const float nx = bx + dx * to, nz = bz + dz * to, top = TopNear(ctx, base, nx, y, nz);
  if (std::isnan(top)) return Note(who + ": no top at the place meant for him - left there");
  // (his hips stay up, as PlaceBody has it: with his root and body at his feet the next 1700 -> 20500 draws feet and hands 9 too
  // high for 10 updates - 70 of 71 such changes in HCTP's logs, 3 of 2041 with the body at hip height [C])
  float hips = -9.2f;
  if (const uint32_t body = Rd32(base + f + 304))
    if (const float was = RdF(base + body + 4) - y; was < 0.0f && was > -20.0f) hips = was;
  PlaceFighter(base, f, nx, top, nz, RdF(base + f + 276));
  PlaceRoot(base, f, nx, top + hips, nz);
  if (const uint32_t body = Rd32(base + f + 304)) WrF(base + body + 4, top + hips);
  Note(fmt::format("{}: the top runs from {:.1f} to {:.1f}{} -> on it at ({:.1f} {:.1f} {:.1f}), {:.1f} in", who, first, last,
                   ends ? "" : " or more", nx, top, nz, to));
}

bool AnyoneIn(uint8_t* base, uint32_t f, std::initializer_list<uint32_t> acts, float near_xz = 0, float near_y = 0) {
  for (int j = 0; j < 8; ++j) {
    const uint32_t o = RoomChar(base, uint32_t(j));
    if (!o || o == f) continue;
    const uint32_t a = Rd32(base + o + 212) & 0x7FFF;
    if (std::find(acts.begin(), acts.end(), a) == acts.end()) continue;
    if (near_xz <= 0) return true;
    if (std::fabs(RdF(base + o + 288) - RdF(base + f + 288)) < near_xz &&
        std::fabs(RdF(base + o + 296) - RdF(base + f + 296)) < near_xz &&
        std::fabs(RdF(base + o + 292) - RdF(base + f + 292)) < near_y)
      return true;
  }
  return false;
}

// The one front a man goes up with a weapon in his hands (CaseWeaponDash [C asm HCTP 0x1ed6a0, SYM 0x229da0]): 0xFE, a car's side and the box in the
// parking lot, room 31. At any other he just stands there with it.
constexpr uint8_t kArmedFront = 0xFE;

// How far he stands off the climbable wall he touched, or 0: not found.
float OffWall(uint8_t* base, uint8_t attr, float x, float y, float z, float dx, float dz) {
  float best = 0;
  for (const ClimbFace& c : ClimbFaces(base, x, y, z, true)) {
    const float ox = c.x - x, oz = c.z - z, off = ox * c.dx + oz * c.dz + 5.0f;  // (c: 5 in front of the wall)
    if (c.attr != attr || c.dx * dx + c.dz * dz < 0.95f || std::fabs(ox * c.dz - oz * c.dx) > 5.0f || off < 0.5f || off > 10.0f) continue;
    if (best == 0 || off < best) best = off;
  }
  return best;
}

// Running at a wall that can be climbed, which the game reports no touch of. The byte is that of the triangle his body
// met: the truck's climb strip is 5 high with plain wall above it, so it was never DC and a runner bounced off [C build 32
// m32_ride]. So the wall is looked up in the room's collision, and the act starts before he meets it. -> started
bool ClimbAhead(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float dx, float dz, float reach = 2.2f);

// The run button held, the stick into a climbable wall and he is at it, however slow he is. HCTP starts a run from the
// button alone and climbs from any run, neither reads his health (re_play_rules.md 16.1 [C]); 2011 keeps a man with no
// health left at a walk where kHurtMenRun (fighter.cpp) is off (over 0.45 an update on 1 in 100 of his moving updates, 1 in 4 when fresh [C 70 update logs of the
// SYM rooms, sym-code]), so he had the 5 updates after his run's touch or none.
bool SlowRunClimb(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  if (st.paired || !OnFeet(st.pose) || st.speed > kRunSpeed ||
      (ComputerMan(base, f) && !Following(i)))
    return false;  // (a CPU: only one the steering runs at the wall)
  const uint32_t input = svr2011::FighterInput(f);
  if (!input || !(Rd32(base + input + 48) & kButtonRun)) return false;
  const int stick = WorldStick(base, f);
  if (stick < 0) return false;
  const float want = float(stick) * 0.785398f;
  return ClimbAhead(ctx, base, f, i, FacingX(want), FacingZ(want), 0.5f);
}

}  // namespace

bool WallClimbByte(uint8_t attr) {
  // (HCTP's climb / trigger bytes the converter keeps with 'climbattr 1' - hctp_props.CLIMB_ATTRS - less 0xED: six faces
  // of room 34 with an act of their own; the common room wall, which 2011 handles itself, is 0xFF)
  switch (attr) {
    case 0xFE: case 0xFB: case 0xFD: case 0xDD: case 0xDC: case 0xFC: case 0xF6: case 0xF7: case 0xF4: case 0xF2:
    case 0xF3: case 0xF0: case 0xF1: case 0xEE: case 0xF5: case 0xE6: case 0xE7: case 0xE8: case 0xE0: case 0xE5:
    case 0xD9: case 0xE4: case 0xE3: case 0xE2: case 0xDF: case 0xDE: case 0xDB:
      return true;
    default:
      return false;
  }
}

// Test aid, HCTP's rooms and SYM's: SVR2011_TEST_SYM_HURT=<slot> keeps that wrestler's four health values (+2572's +56..) at 0.
// SVR2011_TEST_SYM_HURT=<slot>,<seconds>: only until that time of the match (its updates / 60), in every match anew; then nothing more is
// written and one line says so. What he has lost stays lost. A cover reads the health once, as it begins (cover.cpp Begin), so a count
// without the aid is one whose "cover:" line stands after the "let go" line.
void KeepHurt(uint8_t* base) {
  static const char* const env = std::getenv("SVR2011_TEST_SYM_HURT");
  if (!env || env[0] < '0' || env[0] > '7') return;
  const uint32_t f = Rd32(base + kChars + 4 * uint32_t(env[0] - '0')), stats = f ? Rd32(base + f + 2572) : 0;
  if (stats < 0x10000u || stats >= 0xF0000000u) return;
  static const uint32_t until = env[1] == ',' ? uint32_t(std::strtoul(env + 2, nullptr, 10)) * 60 : 0xFFFFFFFFu;
  static uint32_t said = 0, last = 0;
  static bool held = false;
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame >= until) {
    if (held)
      held = false, Note(fmt::format("test aid: fighter {} let go at update {}, last kept at no health at update {}{}", env[0], frame, last,
                                     Covered(base, f) ? ", UNDER A COVER" : ""));
    return;
  }
  if (said != f || !held) said = f, held = true, Note(fmt::format("test aid: fighter {} kept at no health", env[0]));
  last = frame;
  std::memset(base + stats + 56, 0, 8);
}

void WallClimbs(PPCContext& ctx, uint8_t* base) {
  if (!g_climb_from_walls) return;
  KeepHurt(base);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    Walker& w = g_walkers[i];
    if (w.f != f) w = {f};
    if (g_climbing[i].f) EndsOnTop(ctx, base, i);
    if (!f) continue;
    if (DrawIn& in = g_draw_in[i]; in.f) {
      if (in.f != f || !Playing(base, f, in.key) || ++in.t > kDrawIn) in = {};
      else
        PlaceFighter(base, f, in.x + in.dx * float(in.t) / kDrawIn, RdF(base + f + 292), in.z + in.dz * float(in.t) / kDrawIn,
                     RdF(base + f + 276));
    }
    if (w.wait > 0) --w.wait;
    const FState& st = State(i);
    uint8_t attr = base[f + 455];
    // (a cage panel's triangles carry its prop's own attribute - the hits need it - where HCTP had 0xDF: an intact
    // panel climbs as 0xDF [C run 3 r3_room30_climb_cage_front: DF on the frame, then A5 = panel 203_5 head-on])
    if (attr && !WallClimbByte(attr))
      for (const Prop& p : Cur().props)
        if (p.kind == "wall" && p.state == 0 && p.attr == attr) {
          attr = 0xDF;
          break;
        }
    const float nx = RdF(base + f + 400), nz = RdF(base + f + 408), nl = std::sqrt(nx * nx + nz * nz);
    const bool touch = attr && WallClimbByte(attr) && nl > 0.2f;
    if (OurAct(base, f)) {
      w.ran = 0;
      continue;
    }
    if (SlowRunClimb(ctx, base, f, i, st)) continue;
    const bool on_foot = st.pose == Pose::Idle || st.pose == Pose::Walk || st.pose == Pose::Stance;
    const bool runs = !st.paired && (st.pose == Pose::Run || (on_foot && st.speed > kRunSpeed && st.speed < 3.0f));
    w.ran = runs ? kRanFor : on_foot || st.pose == Pose::Hit ? std::max(0, w.ran - 1) : 0;
    const bool whipped = st.pose == Pose::WhipRun;
    if (!touch) {
      const float a = RdF(base + f + 276);
      if (runs) ClimbAhead(ctx, base, f, i, FacingX(a), FacingZ(a));
      continue;
    }
    const float yaw = RdF(base + f + 276);
    const float into = -(FacingX(yaw) * nx + FacingZ(yaw) * nz) / nl;  // (his facing against the wall's front)
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    const float face = YawToward(-nx, -nz);  // (into the wall, against its normal: HCTP SetClimbRot)
    if (w.wait > 0) continue;
    // the broken roof's climb-out: standing or walking, a human player, the stick pushed into the wall
    if (attr == kRoofOut) {
      const bool human = !ComputerMan(base, f);
      if (human && !st.weapon && OnFeet(st.pose) && st.pose != Pose::Run && StickToward(base, f, x - nx / nl * 10.0f, z - nz / nl * 10.0f, 0.5f)) {
        WrF(base + f + 276, face);
        if (StartAct(ctx, base, f, {.key = kStepIn}, "climbs out of the broken roof")) PlaceFighter(base, f, x, y, z, face);
        w.wait = kTryAgain;
      }
      continue;
    }
    const Rule* r = RuleOf(attr);
    if (!r) continue;
    // (from inside the standing cage the act would take him through its roof and leave him in the air outside: the
    // user's log 01:37:31, from (129.2, -465.5) to (129.2, -30.5, -454.1), and he fell)
    if (int side = 0; attr == 0xDF && HctpRoom() == 30 && CageCell(f, base, &side) == 1) continue;
    // (and only from a panel's outer face: in HCTP's data the inner one carries no attribute - re_play_rules.md 3.2 -,
    // ours carry the prop's on both. Outer: its normal points away from the cage's middle)
    if (attr == 0xDF && HctpRoom() == 30 && nx * (x - 130.0f) + nz * (z + 480.0f) <= 0.0f) continue;
    // (a whipped man can't steer: HCTP's 'forced to climb' takes him at ClimbOK's 45 degrees, not a runner's 34 [ours])
    if (!(whipped ? into >= kClimbOk : w.ran && into >= kHeadOn)) continue;
    if (Cur().game && w.attr == attr && w.nx == nx && w.nz == nz && OffWall(base, attr, x, y, z, -nx / nl, -nz / nl) <= 0) {
      Note(fmt::format("climb: fighter {} at ({:.1f} {:.1f} {:.1f}): attr {:02X} is an old touch, no such wall there", i, x, y, z, attr));
      w.wait = kTryAgain;
      continue;
    }
    const uint32_t key = whipped ? r->whipped : r->own;
    const char* how = whipped ? "whipped into it" : "ran into it";
    w.ran = 0, w.wait = kTryAgain;
    // (a man with a weapon climbs none of them but 0xFE, there with an act of its own. By the empty hands' act the weapon fell at the top [C
    // t43_weapdoorez u 7487]. A CPU following somebody still goes up the others and loses it [ours]: he would stand below for good)
    const bool armed = st.weapon && attr == kArmedFront && !whipped && into >= kClimbOk && y >= -2.9f;
    std::string missing;
    if (armed && ClimbWithWeapon(ctx, base, i, face, CollOf(*r, kArmedClimb), !Cur().game, &missing)) {
      NoteClimb(i, f, kArmedClimb, x, y, z, face);
      if (!Cur().game)
        if (const float off = OffWall(base, attr, x, y, z, -nx / nl, -nz / nl); off > 0)
          g_draw_in[i] = {f, kArmedClimb, 0, x, z, -nx / nl * (off - kRunStops), -nz / nl * (off - kRunStops)};
      Note(fmt::format("climb: fighter {} {} attr {:02X} with a weapon at ({:.1f} {:.1f} {:.1f}) -> act {}, yaw {:.2f} (was {:.2f})", i, how, attr, x, y, z,
                       kArmedClimb, face, yaw));
      continue;
    }
    if (st.weapon && !Following(i)) {
      Note(fmt::format("climb: fighter {} {} attr {:02X}: {}", i, how, attr, missing.empty() ? "not with a weapon in his hands" : missing));
      continue;
    }
    if (!key) {
      Note(fmt::format("climb: fighter {} {} attr {:02X}: HCTP's act for it isn't in the bank", i, how, attr));
      continue;
    }
    if (r->climb_ok && (into < kClimbOk || y < -2.9f)) {
      Note(fmt::format("climb: fighter {} {} attr {:02X}: refused (facing {:.2f} / up at y {:.1f})", i, how, attr, into, y));
      continue;
    }
    if (key == kLadderAct && AnyoneIn(base, f, {kLadderAct, kLadderDownAct})) continue;  // (HCTP: one on the ladder)
    if (attr == 0xF4 && AnyoneIn(base, f, {12503, Cur().game ? 13903u : 12503u}, 10.0f, 3.0f)) continue;
    WrF(base + f + 276, face);  // (his facing first: the act's root turns with it)
    if (!StartAct(ctx, base, f, {.key = key, .coll = CollOf(*r, key), .onto = !Cur().game}, "climbs the wall he touched")) continue;
    PlaceFighter(base, f, x, y, z, face);
    NoteClimb(i, f, key, x, y, z, face);
    if (Cur().game) w.attr = attr, w.nx = nx, w.nz = nz;
    if (!Cur().game && FreeOfWall(key))
      if (const float off = OffWall(base, attr, x, y, z, -nx / nl, -nz / nl); off > 0)
        g_draw_in[i] = {f, key, 0, x, z, -nx / nl * (off - kRunStops), -nz / nl * (off - kRunStops)};
    Note(fmt::format("climb: fighter {} {} attr {:02X} at ({:.1f} {:.1f} {:.1f}), wall normal ({:.2f} {:.2f}) -> act {}, yaw "
                     "{:.2f} (was {:.2f})",
                     i, how, attr, x, y, z, nx, nz, key, face, yaw));
  }
}

std::vector<ClimbFace> ClimbFaces(uint8_t* base, float x, float y, float z, bool moving) {
  std::vector<ClimbFace> out;
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  if (!trip || !g_climb_from_walls) return out;
  uint32_t n = Rd32(base + trip + 176), recs = Rd32(base + trip + 180);
  int lo = std::max(0, Cur().tri_lo), hi = Cur().tri_hi >= Cur().tri_lo ? Cur().tri_hi : int(n) - 1;
  for (int t = lo;; ++t) {
    if (t > hi || uint32_t(t) >= n) {  // (then the taxis', once)
      if (!moving || !MovingTris(base, &recs, &n)) break;
      moving = false, hi = int(n) - 1, t = 0;
    }
    const uint32_t r = Rd32(base + recs + 4 * uint32_t(t));
    const Rule* rule = r ? RuleOf(base[r + 95]) : nullptr;
    if (!rule || !rule->own || (rule->climb_ok && y < -2.9f)) continue;
    if (RdF(base + r + 12) > 1.0e5f) continue;  // (+12 / +28: its x range, not its heights; lifted away: out)
    // (+0 / +16 / +32 / +48: the turn into the triangle's own plane, its front at -y there; +64: its corners x, z)
    float nx = -RdF(base + r + 4), ny = -RdF(base + r + 20), nz = -RdF(base + r + 36);
    const float nl = same::hypot(nx, nz);
    if (nl < 0.8f || std::fabs(ny) > 0.5f) continue;
    nx /= nl, nz /= nl;
    const float ly = -RdF(base + r + 52);
    // (its foot - up is negative -, a point of it, and how far it reaches along the wall)
    float foot = -1.0e9f, wx = 0, wz = 0, a0 = 1.0e9f, a1 = -1.0e9f;
    for (uint32_t k = 0; k < 3; ++k) {
      const float lx = RdF(base + r + 64 + 8 * k) - RdF(base + r + 48), lz = RdF(base + r + 68 + 8 * k) - RdF(base + r + 56);
      const float cx = lx * RdF(base + r) + ly * RdF(base + r + 4) + lz * RdF(base + r + 8);
      const float cy = lx * RdF(base + r + 16) + ly * RdF(base + r + 20) + lz * RdF(base + r + 24);
      const float cz = lx * RdF(base + r + 32) + ly * RdF(base + r + 36) + lz * RdF(base + r + 40);
      const float along = cx * nz - cz * nx;
      if (cy > foot) foot = cy, wx = cx, wz = cz;
      a0 = std::min(a0, along), a1 = std::max(a1, along);
    }
    if (!std::isfinite(wx) || !std::isfinite(wz) || std::fabs(foot - y) > 5.0f) continue;
    // (where he would climb it: straight in front of him, kInset in from its ends)
    const float kInset = Cur().game ? 1.5f : 3.0f;
    const float mid = (a0 + a1) / 2, half = std::max(0.0f, (a1 - a0) / 2 - kInset);
    const float along = std::clamp(x * nz - z * nx, mid - half, mid + half), off = wx * nx + wz * nz;
    const float px = nx * off + nz * along, pz = nz * off - nx * along;
    // (the cage: from outside only)
    if (rule->attr == 0xDF && HctpRoom() == 30 && nx * (px - 130.0f) + nz * (pz + 480.0f) <= 0.0f) continue;
    out.push_back({px + nx * 5.0f, pz + nz * 5.0f, -nx, -nz, rule->attr});
  }
  return out;
}

namespace {

bool ClimbAhead(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float dx, float dz, float reach) {
  if (!g_climb_from_walls || !OnFeet(State(i).pose) || g_walkers[i].wait > 0) return false;
  const bool weapon = State(i).weapon;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  if (int side = 0; HctpRoom() == 30 && CageCell(f, base, &side) == 1) return false;
  for (const ClimbFace& c : ClimbFaces(base, x, y, z, true)) {
    if (c.dx * dx + c.dz * dz < kHeadOn) continue;
    if (weapon && c.attr != kArmedFront && !Following(i)) continue;  // (as at the touched wall above)
    // (up to 7.2 off the wall, before he bounces at 5.6; the truck's act goes 17 in, the roof's edge is at the wall)
    const float ox = c.x - x, oz = c.z - z, to = ox * c.dx + oz * c.dz;  // (to the place 5 in front of it)
    // ('game sym': up to 5 past the strip's end, and he starts at its end. The strip on a car's side stops at x 202.9, a way
    // learned at 202.8 took the CPU to 203-205, over 3 off the place: refused for 210 updates, twice [the log, 07:39:50-57])
    const float side = std::fabs(ox * c.dz - oz * c.dx);
    if (to < -3.0f || to > reach || side > (Cur().game ? 5.0f : 3.0f)) continue;
    const float sx = Cur().game ? x + ox - to * c.dx : x, sz = Cur().game ? z + oz - to * c.dz : z;
    const Rule* r = RuleOf(c.attr);
    if (r->own == kLadderAct && AnyoneIn(base, f, {kLadderAct, kLadderDownAct})) continue;
    if (c.attr == 0xF4 && AnyoneIn(base, f, {12503, Cur().game ? 13903u : 12503u}, 10.0f, 3.0f)) continue;
    const float face = YawToward(c.dx, c.dz);
    g_walkers[i].wait = kTryAgain;
    std::string missing;
    const bool armed = weapon && c.attr == kArmedFront && ClimbWithWeapon(ctx, base, i, face, CollOf(*r, kArmedClimb), !Cur().game, &missing);
    if (!missing.empty()) Note(fmt::format("climb: fighter {} ran at the wall attr {:02X}: {}", i, c.attr, missing));
    if (weapon && !armed && !Following(i)) return false;
    const uint32_t key = armed ? kArmedClimb : r->own;
    WrF(base + f + 276, face);
    if (!armed && !StartAct(ctx, base, f, {.key = key, .coll = CollOf(*r, key), .onto = !Cur().game}, "climbs the wall he runs at")) return false;
    PlaceFighter(base, f, sx, y, sz, face);
    NoteClimb(i, f, key, sx, y, sz, face);
    if (c.attr == 0xDC && to > kHands - 5.0f) {  // (c: 5 in front of the wall)
      const float in = to + 5.0f - kHands;
      g_draw_in[i] = {f, key, 0, x, z, c.dx * in, c.dz * in};
    } else if (!Cur().game && FreeOfWall(key)) {
      const float in = to + 5.0f - kRunStops;
      g_draw_in[i] = {f, key, 0, x, z, c.dx * in, c.dz * in};
    }
    Note(fmt::format("climb: fighter {} ran {}at the wall attr {:02X} at ({:.1f} {:.1f} {:.1f}) -> act {}", i, reach < 1.0f ? "slowly " : "", c.attr, x, y, z, key));
    return true;
  }
  return false;
}

}  // namespace

void ForgetWallClimbs() {
  for (Walker& w : g_walkers) w = {};
  for (DrawIn& in : g_draw_in) in = {};
  for (Climbing& c : g_climbing) c = {};
}

}  // namespace svr2011::hctp
