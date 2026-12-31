// HCTP rooms: which way an Irish whip goes.
//
// 2011 picks it for a ring: sub_8231C398 (once, early in the whip act 8030) writes the yaw the thrower is to turn to in
// fighter +1280, and sub_8231AEE0 turns the pair there; the victim then runs the opposite way (yaw + pi). In our rooms
// that came out along world z almost every time, whoever threw and whichever way he faced (the per-update logs of builds
// 25 and 26, rooms 30-36), so a man could hardly be thrown at an object unless it stood straight up or down the screen.
// Here it is HCTP's rule (re_play_rules.md 7): the thrower's stick, 8 ways, as it is at frame 20 of the act; with none
// held the man goes behind him, straight along the axis when that is the nearest of the 8 ways. Nothing aims at objects.
// And the objects that take the man out of the thrower's hands: WhipInto.
#include "hctp/hctp.h"

namespace svr2011::hctp {

namespace {

constexpr uint32_t kGrab = 220, kWhip = 8030, kWhipPull = 800;  // (the whip; the pull-back that can follow it at once)

float Norm(float a) {
  while (a > kPi) a -= 2 * kPi;
  while (a <= -kPi) a += 2 * kPi;
  return a;
}

constexpr float kStickUntil = 20.0f;

// 2011's grab is a longer lunge than HCTP's. Both games put his root under his body when the grab becomes the whip, and
// both then swing the two men 5 to each side of the point midway between them [C 2011 the logs of 122 whips, HCTP CaseThrow
// 0x1edce0]. But 2011's 220 (tracks 11, 21, 22) has carried his body 5.5..8 forward by then, HCTP's (0, 0) only 1.5: it takes
// hold at ticks 12 and 13 (0x1c7b18). So here the pair turns further from what he has his back to, by half the difference:
// from 3.5 off, as near as he can stand (3.5 in HCTP too, 0x1df754), he came out 5.7 or more away and no trailer took him.
// The places below are HCTP's, so they are tested where HCTP's grab would have had him.
constexpr float kHctpLunge = 1.5f;
struct Lunge {
  float x = 0, z = 0;  // (from 2011's place to HCTP's)
};
Lunge g_lunge[8];
const AtMatchStart g_fresh_lunges([] { Fresh(g_lunge); });

}  // namespace

void NoteLunge(int i, const FState& st) {
  if (i < 0 || i >= 8 || st.act != kWhip || st.prev_act == kWhip) return;
  g_lunge[i] = {};
  if (st.y != 0 || !st.has_prev || st.prev_act != kGrab) return;
  const float dx = st.px - st.prev_px, dz = st.pz - st.prev_pz, d = same::hypot(dx, dz);
  if (d <= kHctpLunge || d > 12.0f) return;  // (further: something else moved him)
  const float back = (d - kHctpLunge) / 2 / d;
  g_lunge[i] = {-dx * back, -dz * back};
}

// HCTP's zone 2053 of crate 207 [C CGmShutObject 0x2a530c, the zone's own shape]: flat on the floor before its front, from
// 0.6 inside the front to 9.15 out and 7.5 to each side; the root within 5 of it. Not within 5 of the crate itself.
bool AtCrateFront(const Prop& p, float x, float z) {
  const float cz = (p.box[4] + p.box[5]) / 2;  // (its front is the box's -x side)
  const float dx = std::max({p.box[0] - 9.15f - x, 0.0f, x - (p.box[0] + 0.6f)});
  const float dz = std::max({cz - 7.5f - z, 0.0f, z - (cz + 7.5f)});
  return same::hypot(dx, dz) <= 5.0f;
}

void AimWhip(uint8_t* base, uint32_t f) {
  const int i = Slot(base, f);
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
  if (i < 0 || (act != kWhip && act != kWhipPull) || Rd32(base + f + 220) != 0) return;
  const float stock = RdF(base + f + 1280), yaw = RdF(base + f + 276);
  float target;
  const char* by;
  if (act == kWhipPull) {
    // (it swings him back: 2011's own target is half a turn on from the whip's [C, every 8030 -> 800 logged])
    target = Norm(yaw + kPi), by = "pull-back";
  } else {
    const int stick = WorldStick(base, f);
    const bool held = stick >= 0;
    float way = held ? float(stick) * 0.785398f : Norm(yaw + kPi);
    if (!held)
      if (const long d = std::lround(way / 0.785398f); d % 2 == 0) way = float(d) * 0.785398f;
    target = Norm(way + kPi), by = held ? "his stick" : "no stick: behind him";
  }
  WrF(base + f + 1280, target);
  UpdateLogNote(fmt::format("whip aim: fighter {} act {} yaw {:.2f}: the man goes {:.2f} by {} (2011: {:.2f})", i, act, yaw,
                            Norm(target + kPi), by, Norm(stock + kPi)));
}

// (2011 chooses at the act's 4th update, HCTP at frame 20: a stick pushed or moved between the two still counts)
void WhipStick(uint8_t* base, uint32_t f, int i, const FState& st) {
  if (st.act != kWhip || st.y != 0 || !st.paired || st.frame <= 4.0f || st.frame > kStickUntil) return;
  const int stick = WorldStick(base, f);
  if (stick < 0) return;
  const float target = Norm(float(stick) * 0.785398f + kPi);
  if (std::fabs(Norm(target - RdF(base + f + 1280))) < 0.01f) return;
  WrF(base + f + 1280, target);
  UpdateLogNote(fmt::format("whip aim: fighter {} at {:.0f}: his stick now sends the man {:.2f}", i, st.frame, Norm(target + kPi)));
}

// A man running, whipped or not, head-on into a plain wall: HCTP stops him (act 50, 2) on the second update he is held up (CaseDash
// 0x1f081c, +0x24E [C]); 2011's same code (sub_82306F90, +1291 [C asm]) waits for the ninth, and he runs on the spot till then. Its count
// goes on from 8 after the first here. At an angle both push him along the wall.
void StopAtWall(uint8_t* base, uint32_t f, const FState& st) {
  constexpr uint32_t kHeldUp = 1291;
  if (RoomMan(base, f) && (st.act == 50 || st.act == 59) && base[f + kHeldUp] == 1) base[f + kHeldUp] = 8;
}

// How long a whipped man runs before he stops by himself. HCTP sets it as the whip starts (MakeThrow 0x1c56d0 [C]): 60 and 60, 70, 80,
// 90, 95 or 100 by how hurt he is, and takes 1 off an update once he is out of the pair's hands; no button shortens it. 2011 has the
// same six numbers (0x82D9F220) in the same counter (+1760), but adds 130 to them and takes 2 off a computer man's [C logs: 190..230 at
// the start]. So here 70 less, and 1 an update for everyone.
void WhipClock(uint8_t* base, uint32_t f, int i, const FState& st) {
  constexpr uint32_t kWhipRun = 59, kLeft = 1760;
  constexpr float kLess = 70.0f, kShortest = 120.0f, kLongest = 160.0f;
  static struct {
    uint32_t f = 0;
    float left = 0;
  } clock[8];
  static const AtMatchStart fresh([] { Fresh(clock); });
  auto& c = clock[i];
  if (!RoomMan(base, f) || st.act != kWhipRun) {
    c.f = 0;
    return;
  }
  if (c.f != f) {
    const float had = RdF(base + f + kLeft);
    if (had <= 0.0f) return;
    c = {f, std::clamp(had - kLess, kShortest, kLongest)};
    UpdateLogNote(fmt::format("whip: fighter {} runs {:.0f} updates if nothing stops him (2011's count {:.0f})", i, c.left, had));
  } else {
    c.left = std::max(0.0f, c.left - float(std::max(0, Cur().steps)));
  }
  WrF(base + f + kLeft, c.left);
}

// HCTP's own way in (re_play_rules.md 14 [C]): the THROWER stands close with his back to it. Tested on him alone, in the
// whip's updates 50..56 (the fountains: 48..50): then the pair act at once, both still in each other's hands - 2011's whip
// 8030 holds them to 56 too [C t41_truck, t41_grab: every whip]. Nothing asks for a speed, a button or the victim's facing.
// From farther off nothing takes him at once: he runs on and climbs the trailer, runs into the crate, or stops, as in HCTP.
// (Until 23 Dec he stuck to it, stunned, as at 2011's own objects; the user then: "Keep it faithefull to hctp". The two can be past it: 2011's pull-back takes the whip over at 51 - what HCTP's 801 / 803 are, which don't count.)
bool WhipInto(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st) {
  constexpr float kCos30 = 0.8660f, kCos22 = 0.9239f;
  if (st.act != kWhip || st.y != 0 || !st.paired || st.frame < 48.0f || st.frame > 56.0f) return false;
  const uint32_t victim = Rd32(base + f + 96);
  if (!victim || Slot(base, victim) < 0) return false;
  const Lunge& to = g_lunge[Slot(base, f)];
  const float x = RdF(base + f + 288) + to.x, y = RdF(base + f + 292), z = RdF(base + f + 296) + to.z, yaw = RdF(base + f + 276);
  const float fx = FacingX(yaw), fz = FacingZ(yaw);
  for (Prop& p : Cur().props) {
    const bool late = st.frame >= 50.0f;
    bool done = false;
    if (p.kind == "hammer" && late && p.has_zone) {
      // (his place in HCTP's box, y within 1 of the ground; he faces +x, away from its side)
      if (std::fabs(y - p.y) > 1.0f || fx < kCos30) continue;
      if (x < p.zone[0] || x > p.zone[1] || z < p.zone[4] || z > p.zone[5]) continue;
      done = HammerThrow(ctx, base, p, f, victim, RdF(base + victim + 296));
    } else if (p.kind == "crate" && late && p.has_box && Cur().crate == 0) {
      // (he faces -x, away from its front [C 207's own yaw])
      if (std::fabs(y - p.y) > 1.0f || -fx < kCos30) continue;
      if (!AtCrateFront(p, x, z)) continue;
      done = ShutIn(ctx, base, p, f, victim);
    } else if (p.kind == "fountainthrow" && st.frame <= 50.0f && p.has_zone) {
      const float cx = (p.zone[0] + p.zone[1]) / 2, cz = (p.zone[4] + p.zone[5]) / 2;
      const float dx = x - cx, dz = z - cz, d = same::hypot(dx, dz);
      if (std::fabs(y) > 2.0f || d < 0.01f || d > 24.5f || (fx * dx + fz * dz) / d < kCos22) continue;
      // (both 25 out from its centre, on his own line)
      done = FountainThrow(ctx, base, p, f, victim, cx + dx / d * 25.0f, cz + dz / d * 25.0f, -dx / d, -dz / d);
    } else {
      continue;
    }
    UpdateLogNote(fmt::format("whip into: fighter {} at {:.0f} has his back to {} at ({:.1f} {:.1f} {:.1f}) yaw {:.2f} (HCTP's place, {:.1f} {:.1f} from his), fighter {}: {}",
                     Slot(base, f), st.frame, p.name, x, y, z, yaw, to.x, to.z, Slot(base, victim), done ? "its pair act" : "no pair act"));
    if (done) return true;
  }
  return false;
}

}  // namespace svr2011::hctp

// The whip's way, chosen: sub_8231C398(fighter, the act's times). In an HCTP room only; else exactly the game's.
REX_EXTERN(__imp__sub_8231C398);
REX_HOOK_RAW(sub_8231C398) {
  const uint32_t f = ctx.r3.u32;
  __imp__sub_8231C398(ctx, base);
  if (f && svr2011::hctp::RoomMan(base, f)) svr2011::hctp::AimWhip(base, f);
}
