// HCTP room 32, the Training Room: lockers, toilet, showers, racks, the TV, the breakable wall, the sandbag and
// the treadmills.
#include <algorithm>
#include <array>
#include <numeric>

#include "hctp/hctp.h"

REX_EXTERN(sub_821F5370);  // a man's momentum += f1 (r3 his stats block)

namespace svr2011::hctp {

// -- Room 32 (training room) -------------------------------------------------
// Nearly everything triggers on a wrestler whipped into it (HCTP attack mask 4): the victim in the
// whip run inside the object's hit shape (param named per class, grown by 6).


// A victim held on a gimmick's act (its last pose replayed, at the gimmick's place) - unless the game took him out
// of it: then he is let go and his new act left alone.
// (hold_at: the update of the act he is held at; 0: its end)
void HoldVictim(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t key, float hold_at = 0.0f) {
  const uint32_t v = p.who;
  if (!v) return;
  if (!Playing(base, v, key)) {
    REXLOG_INFO("hctp: {} lets fighter {:08X} go (his act was replaced)", p.name, v);
    p.who = 0;
    return;
  }
  HoldPose(ctx, base, v, key, 0, hold_at > 0.0f ? hold_at : LastTick(Frames(key, 60)) - 4.0f, "held in a room object");
}

// GmLocker (400): whipped in, he is shut inside (door 69 / body 70, him 12071) for 120 HCTP frames, then
// comes out (door 71 / body 72, him 12072) and the door falls off (no 2011 locker-door weapon: it's hidden).
void LockerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i) {
  if (p.state || p.models.size() < 2) return;
  p.state = 1, p.timer = 0, p.who = v;
  PlayModel(ctx, base, p, p.models[1], ObjAct() + uint32_t(Param(p, 4)));
  PlayModel(ctx, base, p, p.models[0], ObjAct() + uint32_t(Param(p, 3)));
  StartAct(ctx, base, v,
           {.key = RoomKey(Param(p, 2)), .end = End::Hold, .coll = Coll::Pass,
            .limit = Ticks(Frames(ObjAct() + uint32_t(Param(p, 4)), 37)) + 120 + 120},
           "shut in a locker");
  PlaceFighter(base, v, p.x, p.y, p.z, FighterYaw(p.ry));
  REXLOG_INFO("hctp: fighter {} is shut in {}", i, p.name);
}

void UpdateLocker(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.state == 0 || p.state == 3) return;
  ++p.timer;
  if (p.state == 1) {
    if (p.timer > 20) HoldVictim(ctx, base, p, RoomKey(Param(p, 2)));
    if (p.timer >= Ticks(Frames(ObjAct() + uint32_t(Param(p, 4)), 37)) + 120) {
      PlayModel(ctx, base, p, p.models[1], ObjAct() + uint32_t(Param(p, 9)));
      PlayModel(ctx, base, p, p.models[0], ObjAct() + uint32_t(Param(p, 8)));
      if (p.who && StartAct(ctx, base, p.who, {.key = RoomKey(Param(p, 7)), .coll = Coll::Pass}, "comes out of a locker"))
        PlaceFighter(base, p.who, p.x, p.y, p.z, FighterYaw(p.ry));
      p.state = 2, p.timer = 0;
      REXLOG_INFO("hctp: {} opens - he comes out", p.name);
    }
  } else if (p.timer >= Ticks(Frames(ObjAct() + uint32_t(Param(p, 9)), 35))) {
    ShowModel(ctx, base, p, p.models[1], false);  // (HCTP: the door falls off as weapon 55)
    DropWeapon(ctx, base, 400, p.x, p.z);
    p.state = 3;
  }
}

// gmToilet (405; re_play_rules.md 10.7): whipped in, he plays 12076 to its update 101 and is held there (the act itself
// jumps back to 8 at 160: the user's "the toilet animation loops"), at 254 he comes out (12077). Its door is always
// there: HCTP's code swings it shut behind him and open again - the converter's keys. Repeatable.
constexpr uint32_t kToiletShut = 12932, kToiletOpen = 12933;
constexpr int kToiletHold = 101, kToiletOut = 254;
void ToiletDoor(PPCContext& ctx, uint8_t* base, const Prop& p, uint32_t key) {
  if (!p.models.empty() && HasKey(ctx, base, key, 0, 0)) PlayModel(ctx, base, p, p.models[0], key);  // (an older mod: it stays)
}
// What is solid of the door (HCTP 0x2b4420-0x2b446c, re_play_rules.md 17.28): 2032, 7 square and 20 high, goes with the door's middle
// and is not turned by it. At rest, -168 degrees, it is the prop's own triangles; while the toilet is in use those are out and
// the box is put where the door is (moving.cpp). The angles by the update since he was thrown in / since he comes out (10.7).
struct DoorKey {
  int at;
  float deg;
};
constexpr DoorKey kDoorShuts[] = {{0, -168}, {18, -156}, {26, -162}, {52, -110}, {72, -65}, {82, 0}, {88, -7}, {94, 0}};
constexpr DoorKey kDoorOpens[] = {{0, 0}, {28, -88}, {36, -95}, {50, -78}, {68, -24}, {84, -151}, {102, -154}, {114, -168}};
constexpr int kDoorRests = 114;
template <size_t N>
float DoorAngle(const DoorKey (&keys)[N], int t) {
  for (size_t k = 1; k < N; ++k)
    if (t < keys[k].at)
      return keys[k - 1].deg + (keys[k].deg - keys[k - 1].deg) * float(t - keys[k - 1].at) / float(keys[k].at - keys[k - 1].at);
  return keys[N - 1].deg;
}

// Where that box stands now (its middle); false: the room's own triangles are it. (p.count: the updates since the door began to open)
bool ToiletDoorBox(const Prop& p, float* x, float* z) {
  if (p.state != 1 && p.count == 0 && !p.tris.empty()) return false;
  const float deg = p.state == 1 ? DoorAngle(kDoorShuts, p.timer) : p.count ? DoorAngle(kDoorOpens, p.count) : kDoorShuts[0].deg;
  constexpr float hx = 5.52f, hz = 0.37f;  // (the hinge, in the model)
  const float a = deg * 3.14159265f / 180.0f, c = same::cos(a), s = same::sin(a);
  const float ox = hx - (c * hx + s * hz), oz = hz - (c * hz - s * hx);
  const float cy = same::cos(p.ry), sy = same::sin(p.ry);
  *x = p.x + cy * ox + sy * oz, *z = p.z - sy * ox + cy * oz;
  return true;
}

void ToiletHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i) {
  if (p.state || p.cooldown > 0) return;
  p.state = 1, p.timer = 0, p.who = v, p.count = 0;
  if (!p.tris.empty() && p.saved_y.empty()) DropCollision(base, p);
  ToiletDoor(ctx, base, p, kToiletShut);
  StartAct(ctx, base, v, {.key = RoomKey(Param(p, 5)), .end = End::Hold, .coll = Coll::Pass, .limit = kToiletOut + 120},
           "thrown into the toilet");
  PlaceFighter(base, v, p.x, p.y, p.z, FighterYaw(p.ry));
  REXLOG_INFO("hctp: fighter {} is thrown into {}", i, p.name);
}

void UpdateToilet(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.count && ++p.count >= kDoorRests) p.count = 0, RestoreCollision(base, p);
  if (p.state != 1) return;
  ++p.timer;
  if (p.timer >= kToiletHold && p.timer < kToiletOut) HoldVictim(ctx, base, p, RoomKey(Param(p, 5)), float(kToiletHold));
  if (p.timer == kToiletOut) {
    if (p.who && StartAct(ctx, base, p.who, {.key = RoomKey(Param(p, 7)), .coll = Coll::Pass}, "comes out of the toilet"))
      PlaceFighter(base, p.who, p.x, p.y, p.z, FighterYaw(p.ry));
    ToiletDoor(ctx, base, p, kToiletOpen);
    p.count = 1;
    p.state = 0, p.cooldown = 31 + 60;  // (HCTP: free from his update 31 on, then 60)
  }
}

// gmShower (420): whipped in, door and glass swing (92), he stands under the water (12086). 300 frames.
void ShowerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i) {
  if (p.cooldown > 0) return;
  for (int m : p.models) PlayModel(ctx, base, p, m, ObjAct() + uint32_t(Param(p, 7)));
  if (StartAct(ctx, base, v, {.key = RoomKey(Param(p, 1)), .coll = Coll::Pass}, "thrown into a shower"))
    PlaceFighter(base, v, p.x, p.y, p.z, FighterYaw(p.ry));  // (his act walks him back out into the room)
  p.cooldown = 300;  // (HCTP: 300 frames, used as updates)
  // (its water 35 and steam 36 / 37 - the rows nearest this shower. Each runs its own time, HCTP's: water 180 updates,
  // steam from 10 on for 450 / 240 - in the effects themselves from mods_b38 on)
  for (int row : {35, 36, 37}) FxRow(ctx, base, row, p.x, p.z);
  REXLOG_INFO("hctp: fighter {} is thrown into {}", i, p.name);
}

// gmRackWithObj (440 / 445 / 467): whipped in, the shelf shakes and he reacts; again after 60 frames.
// The items on it (gmAttackObjFade 460, gmAttackObjWeapon 465 / 466 / 468) stand at the same place: the
// same whip knocks them down - one fades out, the others become weapons.
void RackHit(PPCContext& ctx, uint8_t* base, Prop& r, uint32_t v, int i) {
  if (r.cooldown > 0) return;
  PlayProp(ctx, base, r, ObjAct() + uint32_t(Param(r, 1)));
  HitReaction(ctx, base, v);
  r.cooldown = kHitCooldown;
  for (Prop& q : Cur().props)
    if ((q.kind == "fade" || q.kind == "rackweapon") && q.state == 0 && std::fabs(q.x - r.x) < 3.0f &&
        std::fabs(q.z - r.z) < 3.0f) {
      PlayProp(ctx, base, q, ObjAct() + uint32_t(Param(q, 3)));
      q.state = 1, q.timer = 0;
      UpdateLogNote(fmt::format("shelf: {} falls off {}", q.name, r.name));
    }
  REXLOG_INFO("hctp: fighter {} is thrown into {}", i, r.name);
}

void UpdateShelfItem(PPCContext& ctx, uint8_t* base, Prop& q) {
  if (q.state != 1) return;
  ++q.timer;
  const int n = Frames(ObjAct() + uint32_t(Param(q, 3)), 30);
  if (q.kind == "fade" && q.timer == Ticks(n) + int(Param(q, 5, 30))) ShowProp(ctx, base, q, false), q.state = 2;
  if (q.kind == "rackweapon" && q.timer == Ticks(n)) {
    ShowProp(ctx, base, q, false);
    bool made = false;
    for (const WeaponSpot& w : Cur().weapons)
      if (w.hid == q.hid && w.own && std::fabs(w.x - q.x) < 20.0f && std::fabs(w.z - q.z) < 20.0f) {
        SpawnWeapon(ctx, base, w.model, w.x, w.y, w.z, w.yaw);
        UpdateLogNote(fmt::format("shelf: {} becomes weapon {} at ({:.1f}, {:.1f})", q.name, w.model, w.x, w.z));
        made = true;
      }
    if (!made) UpdateLogNote(fmt::format("shelf: {} fell - no HCTP weapon for it ({})", q.name, q.hid));
    q.state = 2;
  }
}

// gmTVClash (435): whipped into the stand, or the wall behind it broken: TV 80 / stand 81 fall, then the
// TV is gone (HCTP: weapon 53, which 2011 lacks) and the stand fades; its collision goes.
void TVFall(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v) {
  if (p.state || p.models.size() < 2) return;
  PlayModel(ctx, base, p, p.models[0], ObjAct() + uint32_t(Param(p, 2)));
  PlayModel(ctx, base, p, p.models[1], ObjAct() + uint32_t(Param(p, 3)));
  if (v) HitReaction(ctx, base, v);
  DropCollision(base, p);
  p.state = 1, p.timer = 0;
  FxRow(ctx, base, 54, p.x, p.z, nullptr, 60);  // (its sparks)
  LightShow(435);  // (the room flickers with it)
  REXLOG_INFO("hctp: {} falls", p.name);
}

void UpdateTV(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.state != 1) return;
  ++p.timer;
  const int n = Frames(ObjAct() + uint32_t(Param(p, 3)), 45);
  if (p.timer == Ticks(n)) ShowModel(ctx, base, p, p.models[0], false), DropWeapon(ctx, base, 435, p.x, p.z);
  if (p.timer == Ticks(n) + 31) ShowModel(ctx, base, p, p.models[1], false), p.state = 2;
}

// gmBrokenWall (430): models whole, broken, falling piece, cracked. The first whip / running hit cracks it,
// the second breaks it open (83 on the broken wall, (83, 1) on the piece) and knocks the TV over; both
// fade and the wall's collision goes - the passage is open.
// HCTP (gmBrokenWall, hctp-effects 17 Dec) [C]: only the current model is drawn - whole, then cracked, then broken
// + piece; the broken wall and piece fade from its act's frame 64 over 80; the wall's collision stays until the
// act's end (IsMotionEnd), not frame 64. A model not drawn yet waits under the floor (SetUp: a hide alone didn't
// hold in run 2 - the broken pieces hung in their bind pose round the sandbag) and comes back to its place when shown.
void BrokenWallShow(PPCContext& ctx, uint8_t* base, const Prop& p, size_t k, bool show) {
  if (k >= p.models.size()) return;
  if (const int rec = RecOfModel(p, p.models[k]); rec >= 0) {
    if (show) MoveRec(ctx, base, rec, p.x, p.y, p.z, 0, p.Drawn(), 0);
    else MoveRec(ctx, base, rec, p.x, 1000.0f, p.z, 0, p.Drawn(), 0);
    ShowRec(ctx, base, rec, show);  // (after the move: its rebuild shows the objects again)
  }
}

void WallHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i) {
  if (p.cooldown > 0 || p.state >= 2 || p.models.size() < 4) return;
  if (v) HitReaction(ctx, base, v);
  p.cooldown = kHitCooldown;
  if (p.state == 0) {
    BrokenWallShow(ctx, base, p, 0, false);
    BrokenWallShow(ctx, base, p, 3, true);
    p.state = 1;
    // (HCTP gmWallDmg 0x2f10f0 [C]: SE 140 here and only here - the break has it in its act's own key -, debris and dust at both)
    PlaySe(base, 140, 0, p.x, p.y, p.z, false);
    FxRow(ctx, base, 60, p.x, p.z, nullptr, 90), FxRow(ctx, base, 61, p.x, p.z, nullptr, 90);
    REXLOG_INFO("hctp: fighter {} cracks {}", i, p.name);
    return;
  }
  BrokenWallShow(ctx, base, p, 3, false);
  BrokenWallShow(ctx, base, p, 1, true);
  BrokenWallShow(ctx, base, p, 2, true);
  const uint32_t k = ObjAct() + uint32_t(Param(p, 6));
  PlayModel(ctx, base, p, p.models[1], k);
  PlayModel(ctx, base, p, p.models[2], k, 1, 0);
  p.state = 2, p.timer = 0;
  for (Prop& t : Cur().props)
    if (t.kind == "tv") TVFall(ctx, base, t, 0);
  FxRow(ctx, base, 60, p.x, p.z, nullptr, 90), FxRow(ctx, base, 61, p.x, p.z, nullptr, 90);  // (debris, dust)
  REXLOG_INFO("hctp: fighter {} breaks {} open", i, p.name);
}

void UpdateBrokenWall(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.state != 2) return;
  ++p.timer;
  // (the passage opens at the break act's end; its length from hctp.txt, else 64 frames as before)
  const int open_at = int(LastTick(Frames(ObjAct() + uint32_t(Param(p, 6)), 64)));
  if (p.timer == open_at) DropCollision(base, p);
  // (the fade's end: frame 64 + 80; not hidden before the passage has opened)
  if (p.timer >= std::max(Ticks(64) + 80, open_at + 1)) {
    BrokenWallShow(ctx, base, p, 1, false);
    BrokenWallShow(ctx, base, p, 2, false);
    p.state = 3;
  }
}

// gmSandBag (415), hanging from the ceiling (re_play_rules.md 17.4). A push is a vector along the attacker's facing: strike 2,
// running strike 2.5, weapon strike 2.75, a whipped man 1.5, others 0.5. It goes, growing for five updates and then x 0.93 an
// update, into two GmPendulums, one an axis; the bag bends by their angles at every bone, each half of the one above.
struct Bag {
  float vx = 0, vz = 0;  // the push
  bool pushing = false;
  Pendulum x{20.0f, 10.0f, 80.0f, 0.998f}, z{20.0f, 10.0f, 80.0f, 0.998f};
  Mat3 m = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  float at[3] = {};  // its last bone (rows: its axes in the room), once drawn
  bool drawn = false, noted = false;
};
Bag g_bag;
constexpr float kBagBone = 3.6f, kBagLast = 15.4f;  // (the model's bones: one at the hook, six 3.6 apart, the last 15.4 on)
constexpr int kBagBones = 8;

void SandbagHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, float push) {
  if (p.cooldown > 0) return;
  PlaySe(base, 138, 0, p.x, p.y, p.z, false);  // (HCTP's sandbag thump, at the bag: audio.cpp)
  const float yaw = RdF(base + f + 276);
  g_bag.vx = push * FacingX(yaw), g_bag.vz = push * FacingZ(yaw), g_bag.pushing = true;
  p.cooldown = 61;  // (60 at this update's swing)
  UpdateLogNote(fmt::format("sandbag: fighter {} pushes it, {:.2f} along ({:.2f} {:.2f})", Slot(base, f), push, FacingX(yaw), FacingZ(yaw)));
}

// A ball against the bag's hit box: 7.4 square about its last bone, from 11.6 above it to 5.3 below (HMD 2072), turned with it.
bool BagTouches(float x, float y, float z, float r) {
  if (!g_bag.drawn) return false;
  const float d[3] = {x - g_bag.at[0], y - g_bag.at[1], z - g_bag.at[2]};
  constexpr float lo[3] = {-3.7f, -11.6f, -3.7f}, hi[3] = {3.7f, 5.3f, 3.7f};
  float sum = 0;
  for (int k = 0; k < 3; ++k) {
    const float a = d[0] * g_bag.m[size_t(3 * k)] + d[1] * g_bag.m[size_t(3 * k + 1)] + d[2] * g_bag.m[size_t(3 * k + 2)];
    const float out = a - std::clamp(a, lo[k], hi[k]);
    sum += out * out;
  }
  return sum < r * r;
}

// HCTP adds the same shape to what is solid every update, where the bag hangs now (0x2b49e0 / 0x2b49fc): a man beside it is put
// out of it, straight away from its middle line, his partner in a move with him (PushWhole). On his feet he is as tall as he stands; in any
// other act (thrown, falling, held, lying) only his hips count, a ball of 3. Not a man in a room act.
void BagSolid(uint8_t* base) {
  if (!g_bag.drawn || !FindKind("sandbag")) return;
  constexpr float kRound = 3.72f, kMan = 3.0f, kTall = 18.0f, kMost = 2.0f;  // (its radius; his; feet to head; the most an update)
  const float ux = g_bag.m[3], uy = g_bag.m[4], uz = g_bag.m[5];             // (down along it)
  if (uy < 0.2f) return;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f || OurAct(base, f)) continue;
    const FState& st = State(i);
    const uint32_t body = Rd32(base + f + 304);
    const bool hips = (st.pose == Pose::Fall || !(OnFeet(st.pose) || HitMask(st))) && body >= 0x10000u;
    const uint32_t at = hips ? body : f + 288;
    const float x = RdF(base + at), y = RdF(base + at + 4), z = RdF(base + at + 8);
    // (the part of it between his feet and his head, or beside his hips, and the point of that nearest to him)
    const float t0 = std::max(-11.6f, ((hips ? y - kMan : y - kTall) - g_bag.at[1]) / uy);
    const float t1 = std::min(5.3f, ((hips ? y + kMan : y) - g_bag.at[1]) / uy);
    if (t0 >= t1) continue;
    const float flat = ux * ux + uz * uz, dx0 = x - g_bag.at[0], dz0 = z - g_bag.at[2];
    const float t = std::clamp(flat > 1.0e-4f ? (dx0 * ux + dz0 * uz) / flat : t1, t0, t1);
    const float dx = dx0 - ux * t, dz = dz0 - uz * t, d = same::hypot(dx, dz), over = kRound + kMan - d;
    if (over <= 0.0f || d < 0.01f) continue;
    const float by = std::min(over, kMost) / d;
    PushWhole(base, f, dx * by, dz * by);
    UpdateLogNote(fmt::format("sandbag: fighter {} is kept out of it, {:.2f}{}", i, std::min(over, kMost), st.paired ? ", his partner with him" : ""));
  }
}

// The bag drawn bent.
void DrawBag(PPCContext& ctx, uint8_t* base, const Prop& p) {
  const float yaw = p.Drawn(), cy = same::cos(yaw), sy = same::sin(yaw);
  // (pushed along +x its angle is below 0, and so hangs over to +x; then into its own axes: a turn by yaw takes (1, 0, 0) to
  // (cos, 0, -sin))
  float ax = -g_bag.x.angle * cy + g_bag.z.angle * sy, az = -g_bag.x.angle * sy - g_bag.z.angle * cy;
  Mat3 m = Turn(0, yaw, 0);
  float at[3] = {p.x, p.y, p.z};
  std::vector<Mat3> rot;
  for (int b = 1; b < kBagBones; ++b, ax *= 0.5f, az *= 0.5f) {
    for (int k = 0; k < 3; ++k) at[k] += (b == kBagBones - 1 ? kBagLast : kBagBone) * m[size_t(3 + k)];
    rot.push_back(Turn(az, 0, -ax));  // (down goes to +z by az, to +x by ax)
    m = rot.back() * m;
  }
  g_bag.m = m, std::copy(at, at + 3, g_bag.at);
  g_bag.drawn = true;
  const bool bent = BendRec(ctx, base, p.recs[0], rot);
  if (!g_bag.noted) g_bag.noted = true, UpdateLogNote(bent ? "sandbag: its bones are ours to bend" : "sandbag: no 8 bones to bend, it hangs still");
  MoveRec(ctx, base, p.recs[0], p.x, p.y, p.z, 0, yaw, 0);
  if (p.recs.size() < 2) return;
  // (its shadow, on the floor under it, fainter the higher it swings; none while a man stands just behind it)
  bool man = false;
  for (int i = 0; i < 8 && !man; ++i)
    if (const uint32_t f = RoomChar(base, uint32_t(i))) {
      const float dx = RdF(base + f + 288) - at[0], dz = RdF(base + f + 296) - at[2];
      man = std::fabs(dx) <= 10.0f && dz <= 0.0f && dz >= -40.0f;
    }
  const float low = (20.0f + at[1]) / 7.0f;
  MoveRec(ctx, base, p.recs[1], at[0], -1.0f, at[2], 0, yaw, 0);
  FadeRec(ctx, base, p.recs[1], man ? 0.0f : std::clamp(low + (1.0f - low) * 0.5f, 0.3f, 1.0f));
}

void UpdateSandbag(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.recs.empty()) return;
  const int t = p.cooldown;
  if (g_bag.pushing && t >= 56) {
    const float n = float(61 - t);
    g_bag.x.Update(g_bag.vx * n), g_bag.z.Update(g_bag.vz * n);
  } else {
    const float n = (g_bag.pushing ? float(61 - t) : 1.0f) * 0.93f;
    g_bag.pushing = false;
    g_bag.vx *= n, g_bag.vz *= n;
    g_bag.x.Update(g_bag.vx), g_bag.z.Update(g_bag.vz);
  }
  DrawBag(ctx, base, p);
  // (HCTP gmWallAct: while the push's 60 updates run, wall 430 is hit by it - a ball of 16, 10 above the wall's place. The bag
  // swings back with three quarters of its power)
  if (t > 0)
    for (Prop& w : Cur().props)
      if (w.kind == "brokenwall" && w.cooldown <= 0 && w.state < 2 && BagTouches(w.x, w.y - 10.0f, w.z, 16.0f)) {
        UpdateLogNote(fmt::format("sandbag: it hits {}, power {:.1f} {:.1f}", w.name, g_bag.x.power, g_bag.z.power));
        g_bag.x.Reverse(), g_bag.z.Reverse();
        g_bag.x.power *= 0.75f, g_bag.z.power *= 0.75f;
        WallHit(ctx, base, w, 0, -1);
      }
  if (g_bag.x.power + g_bag.z.power <= 18.0f || t >= 50) return;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f || !OnFeet(State(i).pose)) continue;  // (HCTP: standing, walking, running, taunting - not lying)
    const uint32_t part = Rd32(base + f + 112 + 4);
    if (part && BagTouches(RdF(base + part + 48), RdF(base + part + 52), RdF(base + part + 56), 6.0f)) {
      // (HCTP picks one of two falls; the room bank can lack the second [C the user's game, build 27, 07:48:36])
      const uint32_t fall = RoomRand() & 1;
      if (StartAct(ctx, base, f, {.key = kHitByObject, .x = HasKey(ctx, base, kHitByObject, fall, 0) ? fall : 0}, "the sandbag knocks him down")) {
        PlaySe(base, 138, 0, p.x, p.y, p.z, false);
        REXLOG_INFO("hctp: the sandbag knocks fighter {} down", i);
      }
    }
  }
}

// gmTrngMch (425; re_play_rules.md 17.5): the button (interact.cpp) next to it puts him on the treadmill (12073, the belt 75);
// the second button (A) mashed raises the speed (levels 0-2: him 12073 / 12074 / 12075, belt 75 / 76 / 77) and his SmackDown
// meter, 2011's momentum. The last ten gaps between presses count, none before there are ten: together under 80 updates one
// level up, under 100 toward level 1, else one down. Five gaps of one update (a turbo pad): counted anew. 121 updates without
// a press: one level down, at level 0 he gets off. Y gets off. Any other act ends it: 12059, he stumbles off (not in a pair).
struct Mash {
  std::string machine;
  std::array<int, 10> gaps = {};
  float gained = 0;
};
std::array<Mash, 4> g_mash;
Mash& MashOf(const Prop& p) {
  for (Mash& m : g_mash)
    if (m.machine == p.name || m.machine.empty()) return m.machine = p.name, m;
  return g_mash[0];
}

void TreadmillOn(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i) {
  if (!StartAct(ctx, base, f, {.key = RoomKey(12073), .end = End::Hold, .coll = Coll::Pass}, "gets on a treadmill")) return;
  p.who = f, p.state = 1, p.count = 0, p.timer = 0;
  Mash& m = MashOf(p);
  m.gaps.fill(-1), m.gained = 0;
  PlaceFighter(base, f, p.x, p.y, p.z, FighterYaw(p.ry, -1.5707963f));
  PlayProp(ctx, base, p, ObjAct() + uint32_t(Param(p, 6)));
  REXLOG_INFO("hctp: fighter {} gets on {}", i, p.name);
}

void TreadmillOff(PPCContext& ctx, uint8_t* base, Prop& p, const char* why) {
  UpdateLogNote(fmt::format("{}: fighter {} is off ({}), meter gained {:.2f}", p.name, Slot(base, p.who), why, MashOf(p).gained));
  p.who = 0, p.state = 0, p.cooldown = 30;
}

// HCTP's AddSmackdown (0x1e5c60) with what the machine gives at this level (5 / 7 / 11), at its middle meter speed (5 of 4-7):
// hundredths of one SmackDown. One is 2011's meter from the middle to full.
void TreadmillMeter(PPCContext& ctx, uint8_t* base, Prop& p) {
  const uint32_t stats = Rd32(base + p.who + 2572);
  if (stats < 0x10000u || stats >= 0xF0000000u) return;
  if (OwnMeter(base)) return MeterGive(base, p.who, int(Param(p, size_t(3 + p.count), 5)), p.name.c_str());
  const int add = std::max(1, int(Param(p, size_t(3 + p.count), 5)) * 100 / 240 * 5 / 2);
  const float before = RdF(base + stats + 144);
  const auto saved = ctx;
  ctx.r3.u64 = stats, ctx.f1.f64 = double(float(add) / 100.0f);
  sub_821F5370(ctx, base);
  ctx = saved;
  const float after = RdF(base + stats + 144);
  MashOf(p).gained += after - before;
  UpdateLogNote(fmt::format("{}: level {}, meter {:.2f} -> {:.2f}", p.name, p.count, before, after));
}

void UpdateTreadmill(PPCContext& ctx, uint8_t* base, Prop& p) {
  if (p.state != 1 || !p.who) return;
  const uint32_t f = p.who, m = Rd32(base + f + 212);
  if (!OurAct(base, f) || (m != RoomKey(12073) && m != RoomKey(12074) && m != RoomKey(12075))) {  // knocked off
    const FState st = StateOf(base, f);
    const bool stumble = !st.paired && !Rd32(base + f + 96) && st.pose != Pose::RoomAct && st.pose != Pose::Entrance;
    TreadmillOff(ctx, base, p, "another act");
    if (stumble) StartAct(ctx, base, f, {.key = RoomKey(12059), .coll = Coll::Pass, .stay_in = true}, "stumbles off a treadmill");
    return;
  }
  PlaceFighter(base, f, p.x, p.y, p.z, FighterYaw(p.ry, -1.5707963f));
  const uint32_t pressed = Pressed(base, f);
  if ((pressed & kButtonY) && p.timer > 2) {  // (not the press that put him on)
    TreadmillOff(ctx, base, p, "his button");
    Stand(ctx, base, f, true, "gets off a treadmill");
    return;
  }
  const int was = p.count;
  if (pressed & kButtonA) {
    auto& g = MashOf(p).gaps;
    std::copy_backward(g.begin(), g.end() - 1, g.end());
    g[0] = p.timer, p.timer = 0;
    if (std::count(g.begin(), g.end(), -1)) {
      p.count = 0;
    } else if (std::count(g.begin(), g.end(), 1) >= 5) {
      g[0] = -1;
    } else {
      const int sum = std::accumulate(g.begin(), g.end(), 0);
      p.count = sum < 80 ? std::min(2, was + 1) : sum < 100 ? 1 : std::max(0, was - 1);
      TreadmillMeter(ctx, base, p);
    }
  } else if (++p.timer > 120) {
    if (was == 0) {
      TreadmillOff(ctx, base, p, "no press");
      Stand(ctx, base, f, true, "gets off a treadmill");
      return;
    }
    p.count = was - 1, p.timer = 2;
  }
  const uint32_t want = RoomKey(12073.0f + float(p.count));
  if (p.count != was || RdF(base + f + 24) >= LastTick(Frames(want, 60))) {  // (a new level, or the run's loop again)
    StartAct(ctx, base, f, {.key = want, .end = End::Hold, .coll = Coll::Pass}, "on a treadmill");
    PlayProp(ctx, base, p, ObjAct() + uint32_t(Param(p, size_t(6 + p.count))));
  }
}

bool Room32Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z) {
  const bool whipped = Whipped(st.pose);
  const int mask = HitMask(st);
  const bool thrown = (mask & 4) != 0;  // (HCTP mask 4: whipped, or falling)
  // (a whipped man running away from it is let go beside it, not thrown into it)
  const float fx = FacingX(RdF(base + f + 276)), fz = FacingZ(RdF(base + f + 276));
  const auto at_it = [&](const Prop& p) { return st.pose != Pose::WhipRun || (p.x - x) * fx + (p.z - z) * fz > 0.0f; };
  // (HCTP GmLocker::GmInit sets the hit volume 15 in front of the locker [C]: here z -435.4 .. -428.4, the strip before
  // the doors - men get to z -434 there. The lockers stand 12.5 apart: the nearer one takes him, and only that one)
  const Prop* locker = nullptr;
  for (const Prop& p : Cur().props)
    if (p.kind == "locker" && thrown && at_it(p) && InShape(p, int(Param(p, 6)), x, y, z - 15.0f, 3.0f) &&
        (!locker || std::fabs(p.x - x) < std::fabs(locker->x - x)))
      locker = &p;
  for (Prop& p : Cur().props) {
    // (an object has him since this update began: no second one takes him)
    if (thrown && (Rd32(base + f + 212) & 0x7FFF) != st.act && OurAct(base, f)) break;
    const auto hit = [&](size_t shape_param, float grow) {
      return InShape(p, int(Param(p, shape_param)), x, y, z, grow);
    };
    if (&p == locker) LockerHit(ctx, base, p, f, i);
    if (p.kind == "toilet" && thrown && at_it(p) && hit(1, 8.0f)) ToiletHit(ctx, base, p, f, i);
    if (p.kind == "shower" && thrown && at_it(p) && hit(4, 8.0f)) ShowerHit(ctx, base, p, f, i);
    if (p.kind == "rack" && thrown && at_it(p) && hit(3, 8.0f)) RackHit(ctx, base, p, f, i);
    // (whipped into it - near its stand, not anywhere in the room: b10_room32_*_whip, a whip anywhere knocked the TV
    // over and gave the whipped man 12515 25 off his own prop)
    if (p.kind == "tv" && thrown && HitsProp(base, st, p, touched)) TVFall(ctx, base, p, f);
    // (HCTP mask 12: whipped / falling, or a running strike)
    if (p.kind == "brokenwall" && (mask & 12) && (HitsProp(base, st, p, touched) || (!thrown && hit(2, 6.0f)))) WallHit(ctx, base, p, f, i);
    if (p.kind == "sandbag") {
      // (HCTP mask 0x1F: any strike, run or whip pushes it, wherever it hangs now; then not again for 60 updates. A strike
      // reaches out in front of him, else his body)
      const bool strike = (mask & (1 | 8 | 16)) != 0;
      bool at = false;
      for (float d = 0.0f; mask && !at && d <= (strike ? kStrikeReach : 0.0f); d += 2.0f)
        at = BagTouches(x + fx * d, y - 14.0f, z + fz * d, strike ? 4.0f : 6.0f);
      if (at)
        SandbagHit(ctx, base, p, f, mask == 1 ? Param(p, 3, 2.0f) : mask == 8 ? Param(p, 4, 2.5f) : mask == 16 ? Param(p, 4, 2.5f) * 1.1f
                                    : whipped ? Param(p, 5, 1.5f) : Param(p, 6, 0.5f));
    }
  }
  return false;
}


void UpdateRoom32(PPCContext& ctx, uint8_t* base) {
  for (Prop& p : Cur().props) {
    if (p.kind == "locker") UpdateLocker(ctx, base, p);
    if (p.kind == "toilet") UpdateToilet(ctx, base, p);
    if (p.kind == "fade" || p.kind == "rackweapon") UpdateShelfItem(ctx, base, p);
    if (p.kind == "tv") UpdateTV(ctx, base, p);
    if (p.kind == "brokenwall") UpdateBrokenWall(ctx, base, p);
    if (p.kind == "sandbag") UpdateSandbag(ctx, base, p);
    if (p.kind == "treadmill") UpdateTreadmill(ctx, base, p);
    if (p.kind == "lion") UpdateLion(ctx, base, p);
  }
}

void ForgetBag() { g_bag = {}, g_mash = {}; }  // (FreshRoom)

}  // namespace svr2011::hctp
