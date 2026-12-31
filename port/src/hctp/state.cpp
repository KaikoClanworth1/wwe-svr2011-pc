// HCTP rooms: the fighter-state reader. The only place that turns 2011's act numbers into "standing", "lying",
// "whipped" ... (re_fighter_2011.md section 1). Everything else asks it: no other code compares a motion number
// to decide whether someone stands, lies or was thrown.
//
// The act ranges are one table (kActs, first match wins). Marks as in the re notes: [C] read in 2011's code,
// [L] likely, [G] guess. The per-update log (log.cpp) prints the pose next to the act, which is how the [L] / [G]
// rows get checked.
#include "hctp/hctp.h"

namespace svr2011::hctp {

namespace {

struct ActRange {
  uint32_t lo, hi;
  Pose pose;
};
// (first match wins; acts of the room bank and paired acts are decided before this table)
constexpr ActRange kActs[] = {
    {0, 0, Pose::LyingUp},              // [C] act 0 = lying face up (its handler is the get-up); HCTP Ao
    {1, 1, Pose::LyingDown},            // [C] act 1 = lying face down; HCTP Utsu
    {2, 19, Pose::Down},                // [C] flag +520 "on the ground" family (all fours, groggy ...)
    {20, 48, Pose::GettingUp},          // [C] sub_821B1DA8
    {50, 51, Pose::Run},                // [C] running (with +1286)
    {59, 59, Pose::WhipRun},            // [L] the run after an Irish whip (the port's kWhipRun)
    {70, 77, Pose::Walk},               // [C] ring walk
    {441, 452, Pose::LyingUp},          // [C] down face up, ends in act 0
    {471, 482, Pose::LyingDown},        // [C] down face down, ends in act 1
    {660, 666, Pose::Fall},             // [C flag +484 / L name] falls (HCTP 660 = MakeDrop's fall)
    {300, 699, Pose::Hit},              // [C] being hit (sub_821B1E78)
    {1700, 1859, Pose::Stance},         // [C] fighting stance
    {3300, 3499, Pose::RunStrike},      // [L] running strike (HCTP DashDageki 3300-3499)
    {11063, 11063, Pose::RunStrike},    // [L] the running attack's start (11063 -> 3379 in baseline.md; b10: against wall 430)
    {3000, 3999, Pose::Strike},         // [C 3000-3499, 3850-3929 / L the rest] strikes
    {15110, 15150, Pose::WeaponStrike}, // [G] weapon strike (HCTP DagekiWeapon 15110-15150; 2011's own not read)
    {256, 256, Pose::Climb},            // [C] 2011's climbs, steps, ladder, cell wall
    {262, 262, Pose::Climb},
    {241, 241, Pose::Climb},
    {15180, 15180, Pose::Climb},        // the climb with a weapon in his hands: its last frame puts him 12 up and 19 on, no wall crossed (CrossBack)
    {2305, 2305, Pose::Climb},
    {31000, 31001, Pose::Climb},
    {20400, 21499, Pose::Idle},         // [C] backstage walk family ('eMad'; 20400 with a weapon); Idle / Walk / Run by movement and +1286
    {16001, 19999, Pose::Entrance},     // [C] entrances / cinematics
    {30000, 30999, Pose::Entrance},
};

// The acts of the room bank (converted HCTP / SvR acts): 12500-12599 room 30, 12600-12699 rooms 31-36, 12700-12799
// object acts, 12800-12899 high ground, 13000-13199 the first SvR's rooms, 13900-13999 other games' own (RoomGame). The act player knows what each is.
bool RoomBankAct(uint32_t a) { return (a >= 12500 && a < 13200) || (Cur().game && a >= 13900 && a < 14000); }

// (moved more than this in x / z since the last update: walking; more than kRunning: running. Backstage the run is
// the walk act faster - +1286 stays 0 [C: r2_calib, 17 Dec: walk 0.28 an update, run 0.78])
constexpr float kMoving = 0.05f;
constexpr float kRunning = 0.55f;

FState g_states[8];
struct Last {
  uint32_t f = 0, act = 0;
  Pose pose = Pose::Unknown;
  float x = 0, y = 0, z = 0;
};
Last g_last[8];
// (the last run: updates since, its way and whether whipped - for a touch right after it)
constexpr int kRunTouch = 5;             // [G] (coordinator 17 Dec: about 5 updates)
constexpr float kRunTouchHeadOn = 0.5f;  // (his run's way into the wall's normal: more than 60 degrees head-on)
struct RunMem {
  uint32_t f = 0;
  int since = 1 << 20;
  float dx = 0, dz = 0;
  bool whip = false;
};
RunMem g_run_mem[8];
// (what each wrestler held at the last update, +1828: a note when it changes - the rooms' weapon spots)
struct WeaponMem {
  uint32_t f = 0, w = 0xFFFFFFFFu;
};
WeaponMem g_weapon_mem[8];
// (input +52 at the last update, per slot and fighter: the edges)
struct Buttons {
  uint32_t f = 0, bits = 0;
};
Buttons g_buttons[8];

}  // namespace

const char* PoseName(Pose p) {
  switch (p) {
    case Pose::Unknown: return "unknown";
    case Pose::Stance: return "stance";
    case Pose::Idle: return "idle";
    case Pose::Walk: return "walk";
    case Pose::Run: return "run";
    case Pose::WhipRun: return "whiprun";
    case Pose::Hit: return "hit";
    case Pose::Strike: return "strike";
    case Pose::RunStrike: return "runstrike";
    case Pose::WeaponStrike: return "weaponstrike";
    case Pose::PairDrive: return "pairdrive";
    case Pose::PairDriven: return "pairdriven";
    case Pose::LyingUp: return "lyingup";
    case Pose::LyingDown: return "lyingdown";
    case Pose::Down: return "down";
    case Pose::GettingUp: return "gettingup";
    case Pose::Fall: return "fall";
    case Pose::Climb: return "climb";
    case Pose::Entrance: return "entrance";
    case Pose::RoomAct: return "roomact";
  }
  return "?";
}

FState ReadState(uint8_t* base, uint32_t f) {
  FState s{};
  s.f = f;
  if (!f) return s;
  s.act = Rd32(base + f + 212) & 0x7FFF, s.x = Rd32(base + f + 216), s.y = Rd32(base + f + 220);
  s.frame = RdF(base + f + 24);
  s.px = RdF(base + f + 288), s.py = RdF(base + f + 292), s.pz = RdF(base + f + 296);
  s.partner = Rd32(base + f + 96);
  s.paired = s.partner && s.partner >= 0x10000u && Rd32(base + s.partner + 96) == f;
  s.weapon = Rd32(base + f + 1828) != 0xFFFFFFFFu;
  const bool running = base[f + 1286] != 0, whipped = base[f + 1287] != 0;
  const uint32_t a = s.act;
  if (RoomBankAct(a)) {
    s.pose = Pose::RoomAct;
  } else if (s.paired) {
    s.pose = s.y == 0 ? Pose::PairDrive : Pose::PairDriven;  // [C] sub_8218F550: track 0 drives, 1 is driven
  } else {
    for (const ActRange& r : kActs)
      if (a >= r.lo && a <= r.hi) {
        s.pose = r.pose;
        break;
      }
    // (the backstage walk act is standing, walking and running alike: +1286 runs [C port], +1287 whipped [L])
    if (s.pose == Pose::Idle && whipped) s.pose = Pose::WhipRun;
    else if (s.pose == Pose::Idle && running) s.pose = Pose::Run;
    if (s.pose == Pose::Unknown && Rd32(base + f + 484)) s.pose = Pose::Fall;  // [C] the falls flag
  }
  return s;
}

namespace {
bool g_menu_up = false;
const AtMatchStart g_fresh_menu([] { g_menu_up = false; });
// (a match of several PCs: never - the menu would be this PC's own, and both must read the same presses)
bool PauseMenu(const uint8_t* base) {
  if (svr2011::P2POnlineMode()) return false;
  const uint32_t pause = Rd32(base + 0x82E3D8E4);
  return pause && Rd32(base + pause + 308) != 0;
}
}  // namespace

// The match stands still (hctp_room.cpp): nothing is read, but in the pause menu what is down is noted, so none of it is a press
// when the match goes on.
void HoldButtons(uint8_t* base) {
  if (PauseMenu(base)) g_menu_up = true;
  if (!g_menu_up) return;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i)), input = f ? svr2011::FighterInput(f) : 0;
    g_buttons[i] = {f, (input ? Rd32(base + input + 52) : 0) | KeptPress(i, f)};
  }
}

void ReadStates(uint8_t* base) {
  // 2011's pause menu [C asm]: the manager at *0x82E3D8E4, +308 0 with no menu, set by sub_823F0A90 as it opens. The match goes on for a
  // few updates after that, and the pad's words are only read again with its first frame after the menu: no press of theirs is ours
  const bool menu_now = PauseMenu(base);
  const bool menu = menu_now || g_menu_up;
  g_menu_up = menu_now || (g_menu_up && Cur().steps == 0);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    FState s = ReadState(base, f);
    const Last& l = g_last[i];
    if (f && l.f == f) {
      s.prev_act = l.act, s.prev_pose = l.pose;
      s.speed = std::sqrt((s.px - l.x) * (s.px - l.x) + (s.pz - l.z) * (s.pz - l.z));
      s.moving = s.speed > kMoving;
      s.has_prev = true, s.prev_px = l.x, s.prev_py = l.y, s.prev_pz = l.z;
    } else {
      s.prev_act = s.act, s.prev_pose = s.pose;
    }
    // (a jump of more than 3 in one update is a placement at an act change - seen 16-39 - not a run; moving with the
    // run button held and the stick pushed is a run whatever his speed - a slow superstar's run [C b6_padword: LB =
    // 0x400 in the input's +48 while held, +56 the stick's direction, 0xFFFFFFFF when still])
    const uint32_t in_words = f ? svr2011::FighterInput(f) : 0;
    const bool run_held = in_words && (Rd32(base + in_words + 48) & kButtonRun) && Rd32(base + in_words + 56) != 0xFFFFFFFFu;
    if (s.pose == Pose::Idle && s.moving)
      s.pose = s.speed < 3.0f && (s.speed > kRunning || run_held) ? Pose::Run : Pose::Walk;
    // (an Irish whip's run is act 59, then 8 updates of 50 as he comes to a stop - +1287 is never set [C h15_frontwall32
    // u 4164-4250, b24_fork u 325-376]: still the whip, not a run of his own)
    if (s.act == 50 && f && l.f == f && l.pose == Pose::WhipRun) s.pose = Pose::WhipRun;
    // (thrown off the motorbike he counts as whipped: the cars, the fence, the drums answer him [C re_play_rules.md 11.2])
    // (by where his body flies: his place is the bike's, 20 off)
    float vx = 0, vz = 0, hips[3];
    if (ThrownOffBike(f, &vx, &vz)) {
      s.pose = Pose::WhipRun;
      if (HipsOf(base, f, hips))
        s.px = hips[0], s.pz = hips[2], s.has_prev = true, s.prev_px = s.px - vx, s.prev_pz = s.pz - vz, s.speed = same::hypot(vx, vz);
    }
    // (a touch head-on right after a run is still the run: he has slowed against it this update)
    RunMem& m = g_run_mem[i];
    if (m.f != f) m = {f};
    if (s.pose == Pose::Run || s.pose == Pose::WhipRun) {
      m.since = 0, m.whip = s.pose == Pose::WhipRun;
      if (s.has_prev && s.speed > kMoving) m.dx = (s.px - s.prev_px) / s.speed, m.dz = (s.pz - s.prev_pz) / s.speed;
    } else if (m.since < (1 << 20)) {
      ++m.since;
    }
    if (f && m.since >= 1 && m.since <= kRunTouch && base[f + 455] &&
        (s.pose == Pose::Idle || s.pose == Pose::Walk || s.pose == Pose::Stance)) {
      const float nx = RdF(base + f + 400), nz = RdF(base + f + 408), nl = std::sqrt(nx * nx + nz * nz);
      if (nl > 0.1f && (m.dx * nx + m.dz * nz) / nl < -kRunTouchHeadOn)
        s.pose = m.whip ? Pose::WhipRun : Pose::Run, s.ran_into = true;
    }
    // (a press is a button that is down now and wasn't at the last update; a new fighter in the slot starts clean)
    const uint32_t input = f ? svr2011::FighterInput(f) : 0;
    const uint32_t bits = (input ? Rd32(base + input + 52) : 0) | KeptPress(i, f);  // (an A the game was not given: interact.cpp)
    Buttons& b = g_buttons[i];
    s.pressed = f && b.f == f ? bits & ~b.bits : bits;
    if (menu) s.pressed = 0;  // (what is down now counts as held: the A that closes the menu opens no door)
    b = {f, bits};
    s.buttons = bits;
    if (WeaponMem& wm = g_weapon_mem[i]; f) {
      const uint32_t w = Rd32(base + f + 1828);
      if (wm.f == f && w != wm.w)
        UpdateLogNote(w != 0xFFFFFFFFu ? fmt::format("weapon: fighter {} picks up {} at ({:.1f}, {:.1f})", i, w, s.px, s.pz)
                                       : fmt::format("weapon: fighter {} drops {} at ({:.1f}, {:.1f})", i, wm.w, s.px, s.pz));
      wm = {f, w};
    }
    g_states[i] = s;
  }
}

void NoteStates(uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    Last& l = g_last[i];
    if (!f) {
      l = {};
      continue;
    }
    const FState now = ReadState(base, f);
    // (the pose as the next update compares it: an act started this update counts as this update's)
    const Pose p = f == g_states[i].f && now.act == g_states[i].act ? g_states[i].pose : now.pose;
    l = {f, now.act, p, now.px, now.py, now.pz};
  }
}

void ForgetStates() {
  for (Last& l : g_last) l = {};
  for (FState& s : g_states) s = {};
  for (Buttons& b : g_buttons) b = {};
  for (RunMem& m : g_run_mem) m = {};
  for (WeaponMem& w : g_weapon_mem) w = {};
}

const FState& State(int slot) {
  static const FState none{};
  return slot >= 0 && slot < 8 ? g_states[slot] : none;
}

int Slot(uint8_t* base, uint32_t f) {
  if (!f) return -1;
  for (int i = 0; i < 8; ++i)
    if (Rd32(base + kChars + 4 * uint32_t(i)) == f) return i;
  return -1;
}

const FState& StateOf(uint8_t* base, uint32_t f) { return State(Slot(base, f)); }

uint32_t Pressed(uint8_t* base, uint32_t f) { return StateOf(base, f).pressed; }

bool OnFeet(Pose p) { return p == Pose::Stance || p == Pose::Idle || p == Pose::Walk || p == Pose::Run; }

// A man's own ratings, a fifth of the menu's, from the match's people (sub_828B5E28 writes them there [C asm]). Not from his record in the match
// (+2588's +296 on): a match can put all of those to 20 (its rules' +260 + person; sub_82193620 [C asm]), and did: CENA and UNDERTAKER had the same.
int OwnRating(const uint8_t* base, uint32_t man, uint32_t which) {
  const uint32_t people = Rd32(base + 0x82EDEA88), first = people >= 0x10000u && people < 0xF0000000u ? Rd32(base + people) : 0;
  const uint32_t person = man ? Rd32(base + man + 1156) : 8;
  return first >= 0x10000u && first < 0xF0000000u && person < 8 && which < 8 ? std::min<int>(base[first + 1952 * person + which], 19) : -1;
}

// HCTP's groggy flag (its +0x18C bit 7) starts anew with each act and is set by the motion [C: hctp-rules searched them all]: 3, the recoils and these hit
// reactions; the other reactions don't have it. OURS: for the whole act, where HCTP's reactions mostly drop it a few frames before their end. The ends of
// moves, where HCTP sets it for the man it was done to, are left out.
bool GroggyAct(uint32_t a) {
  switch (a) {
    case 3:
    case 261: case 269: case 270: case 272: case 273: case 274: case 275: case 278: case 281: case 286: case 287: case 288: case 289:
    case 300: case 319: case 330: case 331: case 340: case 341: case 342: case 360: case 370: case 390: case 391: case 400:
      return true;
    default: return false;
  }
}
bool Lying(Pose p) { return p == Pose::LyingUp || p == Pose::LyingDown || p == Pose::Down; }
bool Whipped(Pose p) { return p == Pose::WhipRun; }

int HitMask(const FState& s) {
  // (HCTP CheckAttack: nothing while in a paired act, unless swinging a weapon)
  if (s.paired && s.pose != Pose::WeaponStrike) return 0;
  switch (s.pose) {
    case Pose::Strike: return 1;
    case Pose::Run: return 2;
    case Pose::WhipRun: return 4;
    // (HCTP: act 660 alone, the fall off a height. A man let go of by a grapple has 2011's falls flag too, in the grapple's own
    // act [C t41-t43: 809, 1380, 1385, 11077, 15251, 15490, all on the floor]; a slam beside an object is no whip into it)
    case Pose::Fall: return s.act >= 660 && s.act <= 666 ? 4 : 0;
    case Pose::RunStrike: return 8;
    case Pose::WeaponStrike: return 16;
    default: return 0;
  }
}

bool HitsProp(uint8_t* base, const FState& s, const Prop& p, uint8_t touched) {
  if (touched && touched == p.attr) return true;
  if (!p.has_box) return false;
  // (his body, feet to head, beside it - not standing on its top or passing below it; y up is negative)
  if (s.py < p.box[2] + 2.0f || s.py - kBodyHeight > p.box[3]) return false;
  if (HitMask(s) & 4) {
    if (!InBox(p, s.px, s.pz, 8.0f)) return false;
    // (HCTP asks for two touches: his middle's sphere of 8, and a body sphere of 2. A man let go beside a wall and
    // running away from it has the first only - here he broke the wall at his back [C build 29 d32b u 2418]. 2011's
    // walls hold him about 8 off, so the second one is his way: at it, or right up against it)
    const float dx = std::clamp(s.px, p.box[0], p.box[1]) - s.px, dz = std::clamp(s.pz, p.box[4], p.box[5]) - s.pz;
    const float d = std::sqrt(dx * dx + dz * dz), yaw = RdF(base + s.f + 276);
    return s.pose != Pose::WhipRun || d <= 4.5f || (dx * FacingX(yaw) + dz * FacingZ(yaw)) / d > 0.3f;
  }
  if (!(HitMask(s) & (1 | 8 | 16))) return false;
  const float yaw = RdF(base + s.f + 276), fx = FacingX(yaw), fz = FacingZ(yaw);
  for (float d = 0.0f; d <= kStrikeReach; d += 2.0f)
    if (InBox(p, s.px + fx * d, s.pz + fz * d, 2.0f)) return true;
  return false;
}

bool KnockedDown(const FState& s) {
  const auto down = [](Pose p) { return Lying(p) || p == Pose::Fall; };
  return down(s.pose) && !down(s.prev_pose);
}

int WorldStick(uint8_t* base, uint32_t f) {
  const uint32_t input = svr2011::FighterInput(f);
  if (!input || Rd32(base + input + 56) > 7) return -1;
  const uint32_t way = Rd32(base + input + 60);
  return way > 7 ? -1 : int(way);
}

bool StickToward(uint8_t* base, uint32_t f, float ox, float oz, float min_cos) {
  const int stick = WorldStick(base, f);
  if (stick < 0) return false;
  const float a = float(stick) * 0.785398f, sx = -same::sin(a), sz = -same::cos(a);
  const float dx = ox - RdF(base + f + 288), dz = oz - RdF(base + f + 296), len = std::sqrt(dx * dx + dz * dz);
  if (len < 0.5f) return true;  // (on it)
  return (sx * dx + sz * dz) / len >= min_cos;
}

std::string StateLogFields(uint8_t* base, int slot, uint32_t f) {
  const FState& s = State(slot);
  // (pose: as the act is now, after the update; start: as the update began - what the room code saw - with the
  // last update's pose, the movement and HCTP's attack mask)
  return fmt::format(" pose={} start={} prevpose={} moving={} mask={}", PoseName(ReadState(base, f).pose), PoseName(s.pose),
                     PoseName(s.prev_pose), s.moving ? 1 : 0, HitMask(s));
}

}  // namespace svr2011::hctp
