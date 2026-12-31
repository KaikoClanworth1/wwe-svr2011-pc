// HCTP rooms: the room's objects (GMPD records / T23 elements), their motions, visibility and collision.
#include "hctp/hctp.h"

REX_EXTERN(sub_8227CEB8);  // a weapon object there already put (back) in play
REX_EXTERN(sub_826E4D18);  // a draw node's number of bones

namespace svr2011::hctp {

uint32_t FindRecord(PPCContext& ctx, uint8_t* base, uint32_t mgr, int rec);

// The T23 element of a GMPD record id (0 if none).
uint32_t Element(PPCContext& ctx, uint8_t* base, int rec) {
  const uint32_t mgr = Rd32(base + kGimmickMgr);
  if (!mgr) return 0;
  const uint32_t e = FindRecord(ctx, base, mgr, rec);
  return e && Rd32(base + e + 68) == 23 ? e : 0;
}

// The element of a record. In a ring match the arena's own package may have the same number, and the game's search ends at the first (its third
// argument: so many are passed over): there only one of the room's package, slot 2.
uint32_t FindRecord(PPCContext& ctx, uint8_t* base, uint32_t mgr, int rec) {
  const auto saved = ctx;
  uint32_t e = 0;
  for (uint32_t pass = 0; pass < 8; ++pass) {
    ctx.r3.u64 = mgr, ctx.r4.u64 = uint32_t(rec), ctx.r5.u64 = pass;
    sub_824B0DC8(ctx, base);
    e = ctx.r3.u32;
    if (!e || HctpRoomMatch() || Rd32(base + e + 76) == 2) break;
    e = 0;
  }
  ctx = saved;
  return e;
}

bool RoomRecord(int rec, bool* shown) {
  const auto it = Cur().rec_shown.find(rec);
  *shown = it == Cur().rec_shown.end() || it->second;
  if (rec >= Cur().spot_lo && rec <= Cur().spot_hi) return true;
  for (const Prop& p : Cur().props)
    if (std::find(p.recs.begin(), p.recs.end(), rec) != p.recs.end()) return true;
  return false;
}

bool HasKey(PPCContext& ctx, uint8_t* base, uint32_t key, uint32_t x, uint32_t y) {
  const auto saved = ctx;
  ctx.r3.u64 = Rd32(base + kGimmickBank);
  ctx.r4.u64 = key, ctx.r5.u64 = x, ctx.r6.u64 = y;
  sub_82394520(ctx, base);
  const bool ok = ctx.r3.u32 != 0;
  ctx = saved;
  return ok;
}

// One record's objects play (key, x, y) from the room bank.
void PlayRec(PPCContext& ctx, uint8_t* base, int rec, uint32_t key, uint32_t x, uint32_t y) {
  const uint32_t e = Element(ctx, base, rec);
  if (!e) return;
  for (uint32_t at : {100u, 104u})  // (a moved object: its motion drives it again)
    if (const uint32_t obj = Rd32(base + e + at)) Wr32(base + obj + 1140, 0);
  const auto saved = ctx;
  ctx.r3.u64 = e;
  ctx.r4.u64 = key, ctx.r5.u64 = x, ctx.r6.u64 = y;
  sub_824B91C0(ctx, base);
  ctx = saved;
}

// The same from a later point of the motion (updates): sub_824B91C0's own steps [C asm] with that start.
void PlayRecFrom(PPCContext& ctx, uint8_t* base, int rec, uint32_t key, uint32_t x, uint32_t y, float start) {
  const uint32_t e = Element(ctx, base, rec);
  if (!e) return;
  for (uint32_t at : {100u, 104u}) {
    const uint32_t obj = Rd32(base + e + at);
    if (!obj) continue;
    Wr32(base + obj + 1140, 0);
    const auto saved = ctx;
    ctx.r3.u64 = obj, ctx.r4.u64 = key, ctx.r5.u64 = x, ctx.r6.u64 = y, ctx.f1.f64 = start;
    sub_82396E80(ctx, base);
    ctx.r3.u64 = obj + 1088, ctx.r4.u64 = 0x53334D57;  // 'S3MW': its pose copied again
    sub_8269DFB0(ctx, base);
    const uint32_t c = ctx.r3.u32;
    ctx = saved;
    if (const uint32_t m = c ? Rd32(base + c + 24) : 0) Wr32(base + m + 12, 1);
  }
}

// A prop's objects play (key, x, y) from the room bank.
void PlayProp(PPCContext& ctx, uint8_t* base, const Prop& p, uint32_t key, uint32_t x, uint32_t y) {
  if (!HasKey(ctx, base, key, x, y)) {
    REXLOG_WARN("hctp: {}: no motion ({}, {}, {}) in the room bank", p.name, key, x, y);
    return;
  }
  for (int rec : p.recs) PlayRec(ctx, base, rec, key, x, y);
}

// One record's element placed at (x, y, z), turned (rx, ry, rz): its
// position and rotation, then sub_824B9C40 copies them to both objects and
// rebuilds their nodes. The objects' pose copy (sub_824B46F8, each frame)
// would put back the matrices their last motion made at the old place, so
// their motion component ('S3MW') is marked not running (+12 = 0; the next
// key sets it again) - 46F8 then only commits the rebuilt node. (Not +1140:
// that skips the commit too and the object isn't drawn where it is.)
void StopPoseCopy(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  const auto saved = ctx;
  ctx.r3.u64 = obj + 1088;
  ctx.r4.u64 = 0x53334D57;  // 'S3MW'
  sub_8269DFB0(ctx, base);
  const uint32_t c = ctx.r3.u32;
  ctx = saved;
  if (const uint32_t m = c ? Rd32(base + c + 24) : 0) Wr32(base + m + 12, 0);
  Wr32(base + obj + 1140, 0);
}

void MoveRec(PPCContext& ctx, uint8_t* base, int rec, float x, float y, float z, float rx, float ry,
             float rz) {
  const uint32_t e = Element(ctx, base, rec);
  if (!e) return;
  WrF(base + e + 32, x), WrF(base + e + 36, y), WrF(base + e + 40, z);
  WrF(base + e + 48, rx), WrF(base + e + 52, ry), WrF(base + e + 56, rz);
  for (uint32_t at : {100u, 104u})
    if (const uint32_t obj = Rd32(base + e + at)) StopPoseCopy(ctx, base, obj);
  const auto saved = ctx;
  ctx.r3.u64 = e;
  sub_824B9C40(ctx, base);
  ctx = saved;
}

Mat3 operator*(const Mat3& a, const Mat3& b) {
  Mat3 m;
  for (int i = 0; i < 3; ++i)
    for (int k = 0; k < 3; ++k) m[3 * i + k] = a[3 * i] * b[k] + a[3 * i + 1] * b[3 + k] + a[3 * i + 2] * b[6 + k];
  return m;
}
Mat3 Turn(float rx, float ry, float rz) {
  const float cx = same::cos(rx), sx = same::sin(rx), cy = same::cos(ry), sy = same::sin(ry), cz = same::cos(rz), sz = same::sin(rz);
  return Mat3{1, 0, 0, 0, cx, sx, 0, -sx, cx} * Mat3{cy, 0, -sy, 0, 1, 0, sy, 0, cy} * Mat3{cz, sz, 0, -sz, cz, 0, 0, 0, 1};
}

// A model's bones: its draw node (element + 92 / + 96) has each one's matrix in its parent at +176, 64 bytes each, rows the axes
// and then the place; sub_826E5450, which MoveRec ends in, builds the rest from them [C asm]. Only the axes are written.
bool BendRec(PPCContext& ctx, uint8_t* base, int rec, const std::vector<Mat3>& rot) {
  const uint32_t e = Element(ctx, base, rec);
  bool bent = false;
  for (uint32_t at : {92u, 96u}) {
    const uint32_t node = e ? Rd32(base + e + at) : 0;
    if (!node || Rd32(base + node) != 0x8205CEA0u || !Rd32(base + node + 192)) continue;
    const auto saved = ctx;
    ctx.r3.u64 = node;
    sub_826E4D18(ctx, base);
    const int n = ctx.r3.s32;
    ctx = saved;
    const uint32_t bones = Rd32(base + node + 176);
    if (n != int(rot.size()) + 1 || !bones) continue;  // (another model, a mod's)
    for (uint32_t b = 1; b < uint32_t(n); ++b)
      for (uint32_t i = 0; i < 3; ++i)
        for (uint32_t k = 0; k < 3; ++k) WrF(base + bones + 64 * b + 16 * i + 4 * k, rot[b - 1][3 * i + k]);
    bent = true;
  }
  return bent;
}

void Pendulum::Update(float input) {
  const auto wrap = [](float p) { return p >= 360.0f ? p - 360.0f : p < 0.0f ? p + 360.0f : p; };
  const float d = input - last, size = std::fabs(d), v = std::fabs(last - before);
  if (d != 0.0f) {
    if (power < 0.05f) power = size, phase = d < 0.0f ? 0.0f : 180.0f;
    else power += size;
    power = std::clamp(power, 0.0f, most);
    const bool up = moving ? d < 0.0f : d > 0.0f;
    if (size - v >= 0.0001f) {  // (a growing step turns a swing that runs against it round)
      if (up && phase >= 90.0f && phase < 180.0f) phase = 180.0f - phase;
      else if (up && phase >= 180.0f && phase < 270.0f) phase = wrap(540.0f - phase);
      else if (!up && phase >= 270.0f) phase = wrap(540.0f - phase);
      else if (!up && phase < 90.0f) phase = 180.0f - phase;
    } else if (size == steady) {  // (as fast as it goes, and no longer faster: over to one side, and held there)
      const bool near_top = phase < 90.0f || phase >= 270.0f;
      if (!up) {
        phase += near_top ? -size : size;
        if (near_top ? phase + 3.0f < 270.0f && phase > 260.0f : phase + 3.0f > 270.0f && phase < 280.0f) phase = 267.0f;
      } else {
        phase += near_top ? size : -size;
        if (near_top ? phase + 3.0f > 90.0f && phase < 100.0f : phase + 3.0f < 90.0f && phase > 80.0f) phase = 87.0f;
      }
    }
  }
  phase = wrap(phase + 3.0f);
  before = last, last = input;
  power *= down;
  angle = -same::asin(std::clamp(same::sin(phase * 3.14159265f / 180.0f) * power / divisor, -1.0f, 1.0f));  // (HCTP: acos(..) - 90 degrees)
}
void Pendulum::Reverse() {
  phase = phase < 180.0f ? 180.0f - phase : 540.0f - phase;
  if (phase >= 360.0f) phase -= 360.0f;
}

// A prop's objects freeze on their current pose (the end of a fall).
void HoldProp(PPCContext& ctx, uint8_t* base, const Prop& p) {
  for (int rec : p.recs)
    if (const uint32_t e = Element(ctx, base, rec))
      for (uint32_t at : {100u, 104u})
        if (const uint32_t obj = Rd32(base + e + at)) Wr32(base + obj + 1140, 1);
}

// The same, still drawn: only the copy of new poses stops (HoldProp's +1140 also skips the object's own commit, sub_824B46F8
// [C asm]; the crate was gone from then on [C build 33 t33_crate2 u 1746-1997]).
void FreezeProp(PPCContext& ctx, uint8_t* base, const Prop& p) {
  for (int rec : p.recs)
    if (const uint32_t e = Element(ctx, base, rec))
      for (uint32_t at : {100u, 104u})
        if (const uint32_t obj = Rd32(base + e + at)) StopPoseCopy(ctx, base, obj);
}

void ShowRecRaw(PPCContext& ctx, uint8_t* base, int rec, bool show);
void ShowRec(PPCContext& ctx, uint8_t* base, int rec, bool show) {
  Cur().rec_shown[rec] = show;
  ShowRecRaw(ctx, base, rec, show);
}
void ShowRecRaw(PPCContext& ctx, uint8_t* base, int rec, bool show) {
  const uint32_t e = Element(ctx, base, rec);
  if (!e) return;
  // (hidden for good: the element inactive too - a playing key shows its
  // objects again otherwise)
  const auto saved_e = ctx;
  ctx.r3.u64 = e, ctx.r4.u64 = show ? 1 : 0, ctx.r5.u64 = show ? 1 : 0;
  sub_824B8FE0(ctx, base);
  ctx = saved_e;
  for (uint32_t at : {100u, 104u})
    if (const uint32_t obj = Rd32(base + e + at)) {
      const auto saved = ctx;
      ctx.r3.u64 = obj, ctx.r4.u64 = show ? 1 : 0;
      sub_824B4198(ctx, base);
      ctx.r3.u64 = obj, ctx.r4.u64 = show ? 1 : 0;
      sub_824B4150(ctx, base);
      ctx = saved;
    }
}

void ShowProp(PPCContext& ctx, uint8_t* base, const Prop& p, bool show) {
  for (int rec : p.recs) ShowRec(ctx, base, rec, show);
  if (g_log) REXLOG_INFO("hctp: {} {}", p.name, show ? "shown" : "hidden");
}

// 2011's element keeps the draw nodes of its two objects at +92 / +96; a node's +224 is how solid it is drawn, 1 or less: its
// object loops (sub_824B3F00 / sub_824B3FB0) leave one below 1 to the blended pass. Its own fading furniture (T34) writes
// the same word (sub_824BA7D8) [C asm]. That pass (sub_824B1160) sets the normal blend itself: mode 0, source x alpha + what
// is behind x (1 - alpha). The object's own +1128 makes its draw (sub_824B4C40) ADD its colour to what is behind instead:
// mode 1 (sub_8270D3A0) [C asm]. So it is 0 here; set, the drums and the fence turned white (build 38's pictures: the same
// amount added over dark, mid and pale). 2011's sub_824B9C40 sets it on an element it moves, hence written each time.
void FadeRec(PPCContext& ctx, uint8_t* base, int rec, float alpha) {
  if (const uint32_t e = Element(ctx, base, rec))
    for (uint32_t at : {92u, 96u}) {
      if (const uint32_t node = Rd32(base + e + at)) WrF(base + node + 224, alpha);
      if (const uint32_t obj = Rd32(base + e + at + 8)) Wr32(base + obj + 1128, 0);
    }
}

// HCTP's rule (re_play_rules.md 10.1 [C]): not how near the camera is - its heading is fixed, so each object has a box on
// its far side (ours: -z), and while any man is in it the object is drawn at 0.3, at once. (The places are HCTP's in the
// room's own: 30 x 180 - x, z -440 - z; 31 x 140.1 - x, z -438 - z. Room 35's tower is a stage model: StageFades.)
// A stage model's alpha is its model's +224, the models at stage + 6028; the stage blends one whose flag byte (stage +
// 1163 + 12 x model) has 0x40 (re_effects.md 13 [C asm]). HCTP's ramp (re_play_rules.md 10.1): 15% of the way an update,
// at least 1; a new goal only once the last one is reached.
void StageFades(uint8_t* base) {
  const uint32_t stage = Rd32(base + kStage);
  if (!stage) return;
  for (StageFade& s : Cur().stagefades) {
    const int id = StageModel(Cur().model_lo + s.model), low = int(s.alpha * 128.0f + 0.5f);
    if (id < 0) continue;
    const uint32_t model = Rd32(base + stage + 6028 + 4 * uint32_t(id));
    if (!model) continue;
    bool behind = false;
    for (uint32_t i = 0; i < 8 && !behind; ++i)
      if (const uint32_t f = RoomChar(base, i))
        if (const uint32_t hips = Rd32(base + f + 112 + 4)) {
          const float x = RdF(base + hips + 48), z = RdF(base + hips + 56);
          behind = x > s.x0 && x < s.x1 && z > s.z0 && z < s.z1;
        }
    const int want = behind ? low : 128;
    if (s.now == s.to && s.to != want) {
      s.to = want;
      UpdateLogNote(fmt::format("see-through: stage model {} to {} (flags {:02X})", id, want, base[stage + 1163 + 12 * uint32_t(id)]));
    }
    if (s.now == s.to) continue;
    const int step = (s.to - s.now) * 15 / 100;
    s.now += step ? step : s.to > s.now ? 1 : -1;
    if (s.to == 128 && s.now >= 0x79) s.now = 128;
    if (s.to == low && s.now < 0x24) s.now = low;
    WrF(base + model + 224, float(s.now) / 128.0f);
  }
}

// The blend= records (shadows, the helicopter's rotor, a brake light): kept just under solid, so 2011's own blended pass
// draws them (FadeRec's note) - after the ordinary objects, no depth written, alpha test > 1/255 [C asm sub_824B1160]. Mode 1
// is the object's +1128: added. After FadeRec and every MoveRec of this update, which both set the two words anew; a fade
// under way keeps its own alpha.
void BlendProps(PPCContext& ctx, uint8_t* base) {
  for (const Prop& p : Cur().props) {
    if (p.blend.empty()) continue;
    for (size_t i = 0; i < p.recs.size(); ++i) {
      const int mode = p.Blend(i);
      const uint32_t e = mode < 0 ? 0 : Element(ctx, base, p.recs[i]);
      if (!e) continue;
      for (uint32_t at : {92u, 96u}) {
        if (const uint32_t node = Rd32(base + e + at)) WrF(base + node + 224, std::min(RdF(base + node + 224), 0.99f));
        if (const uint32_t obj = Rd32(base + e + at + 8)) Wr32(base + obj + 1128, uint32_t(mode));
      }
    }
  }
}

// HCTP's CGmSwitchLight (re_effects.md 15.3): the button's lamp is drawn in light set 3000 (green, up and down), in 3001 (red,
// steady) while the button's cycle runs. 2011 keeps a stage model's light set at stage + 9220 + 4 x model as the set's place in
// the bank: sub_8257E8D0([0x82EC1A84], number), -1 none; the stage file's l(n) is stored the same way [C asm sub_82183390].
void UpdateLamps(PPCContext& ctx, uint8_t* base) {
  const uint32_t stage = Rd32(base + kStage), bank = Rd32(base + 0x82EC1A84u);
  if (!stage || !bank) return;
  for (Lamp& l : Cur().lamps) {
    const int id = StageModel(Cur().model_lo + l.model), want = Cur().cycle ? l.run : l.rest;
    if (id < 0 || id >= 399) continue;  // (the table's size)
    const auto saved = ctx;
    ctx.r3.u64 = bank, ctx.r4.u64 = uint32_t(want);
    sub_8257E8D0(ctx, base);
    const uint32_t place = ctx.r3.u32;
    ctx = saved;
    if (l.now != want) {
      l.now = want;
      UpdateLogNote(fmt::format("lamp: button {} stage model {} light set {}{}", l.hid, id, want, place == 0xFFFFFFFFu ? " - not in the bank, left as it was" : ""));
    }
    if (place != 0xFFFFFFFFu) Wr32(base + stage + 9220 + 4 * uint32_t(id), place);
  }
}

// CYmpCtrlGame2D::DrawTitleMark [C asm 0x2997b0]: over the man who holds the title in the 10 minute match, 11 x his height factor
// over his hips, turning by 0.01 a draw; not while he is in the shower, a locker or the toilet. (His height factor: 1 for all here.)
// 'titlemark <record> <model> <its size>': one object, far under the floor till then (hctp_mark.py).
namespace {
int g_mark_rec = -1, g_mark_on = -1;  // (-1: not known yet, put away first)
float g_mark_turn = 0;
}  // namespace

void ReadTitleMark(std::istringstream& ls) {
  if (int rec = -1; ls >> rec) g_mark_rec = rec;
}

void ForgetTitleMark() { g_mark_rec = -1, g_mark_on = -1; }

void UpdateTitleMark(PPCContext& ctx, uint8_t* base) {
  if (g_mark_rec < 0 || Cur().set_up_frames < 30) return;
  const int who = svr2011::HctpTitleHolder(base);
  float hips[3];
  bool on = false;
  for (uint32_t i = 0; i < 8 && who >= 0 && !on; ++i) {
    const uint32_t f = RoomChar(base, i);
    if (!f || int(Rd32(base + f + 1156)) != who) continue;
    const uint32_t act = Rd32(base + f + 212);
    on = act != RoomKey(12086) && act != RoomKey(12071) && act != RoomKey(12076) && act != RoomKey(12077) && HipsOf(base, f, hips);
  }
  if (on) {
    g_mark_turn = std::remainder(g_mark_turn + 0.01f, 2.0f * kPi);
    MoveRec(ctx, base, g_mark_rec, hips[0], hips[1] - 11.0f, hips[2], 0, g_mark_turn, 0);
  } else if (g_mark_on != 0) {
    MoveRec(ctx, base, g_mark_rec, 0, 5000.0f, 0);
  }
  if (int(on) != g_mark_on) UpdateLogNote(on ? fmt::format("title mark: over person {}", who) : std::string("title mark: away"));
  g_mark_on = on;
}

void UpdateSeeThrough(PPCContext& ctx, uint8_t* base) {
  StageFades(base);
  for (Prop& p : Cur().props) {
    float x0, x1, z0, z1, y0 = -1.0e6f, y1 = 1.0e6f;
    if (p.hid == 202) x0 = 130, x1 = 160, z0 = -460, z1 = -420, y0 = -1, y1 = 1;
    else if (p.hid == 218) x0 = 127, x1 = 145, z0 = -560, z1 = -520, y0 = -31, y1 = -29;
    else if (p.hid == 340) x0 = 114.1f, x1 = 144.1f, z0 = -1.0e6f, z1 = -408;
    else if (p.kind == "sandbag") x0 = p.x - 10, x1 = p.x + 10, z0 = p.z - 40, z1 = p.z;
    else if (p.kind == "lion") x0 = p.x - 20, x1 = p.x + 20, z0 = p.z - 50, z1 = p.z - 10;
    else continue;
    bool behind = false;
    if (p.state == 0 || p.kind == "sandbag" || p.kind == "lion")
      for (uint32_t i = 0; i < 8 && !behind; ++i)
        if (const uint32_t f = RoomChar(base, i)) {
          const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
          behind = x > x0 && x < x1 && z > z0 && z < z1 && y >= y0 && y <= y1;
        }
    if (!behind && !p.see_through) continue;
    if (behind != p.see_through) {
      p.see_through = behind;
      UpdateLogNote(fmt::format("see-through: {} {}", p.name, behind ? "0.3, a man behind it" : "solid again"));
    }
    for (int rec : p.recs) FadeRec(ctx, base, rec, behind ? 0.3f : 1.0f);
  }
  WeaponShadows(ctx, base);
  BlendProps(ctx, base);  // (last: over what the moves and fades above wrote)
  UpdateLamps(ctx, base);
}

// The prop's triangles out of the parking room's collision (their y range
// moved far away: the broad phase never marks them near).
void DropCollision(uint8_t* base, Prop& p) {
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  if (!trip) return;
  const uint32_t n = Rd32(base + trip + 176), recs = Rd32(base + trip + 180);
  int dropped = 0;
  g_coll_trip = trip;
  for (int t : p.tris) {
    if (t < 0 || uint32_t(t) >= n) continue;
    const uint32_t r = Rd32(base + recs + 4 * uint32_t(t));
    if (!r) continue;
    if (RdF(base + r + 12) < 1.0e5f) p.saved_y.push_back({RdF(base + r + 12), RdF(base + r + 28)});
    WrF(base + r + 12, 1.0e6f);
    WrF(base + r + 28, 1.0e6f);
    ++dropped;
  }
  REXLOG_INFO("hctp: {}: {} collision triangles out", p.name, dropped);
}

// The prop's triangles back (what DropCollision took out).
void RestoreCollision(uint8_t* base, Prop& p) {
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  if (!trip || p.saved_y.empty()) return;
  const uint32_t n = Rd32(base + trip + 176), recs = Rd32(base + trip + 180);
  size_t k = 0;
  for (int t : p.tris) {
    if (t < 0 || uint32_t(t) >= n || k >= p.saved_y.size()) continue;
    const uint32_t r = Rd32(base + recs + 4 * uint32_t(t));
    if (!r) continue;
    WrF(base + r + 12, p.saved_y[k].first);
    WrF(base + r + 28, p.saved_y[k].second);
    ++k;
  }
  p.saved_y.clear();
}

// (both lists hang on the match's object **0x82E35468, found by their tag as sub_823ACC90 / sub_821E6918 do when they add one; +72 how many)
WeaponUse WeaponsInUse(PPCContext& ctx, uint8_t* base) {
  WeaponUse u;
  for (uint32_t i = 0; i < 72; ++i) u.objects += Rd32(base + 0x82DE0220 + 4 * i) != 0;
  const uint32_t holder = Rd32(base + 0x82E35468), match = holder ? Rd32(base + holder) : 0;
  if (!match) return u;
  const auto count = [&](uint32_t tag) {
    const auto saved = ctx;
    ctx.r3.u64 = match, ctx.r4.u64 = tag;
    sub_8269DFB0(ctx, base);
    const uint32_t c = ctx.r3.u32;
    ctx = saved;
    const uint32_t list = c ? Rd32(base + c + 24) : 0;
    return list ? int(Rd32(base + list + 72)) : 0;
  };
  u.action = count(0x4143544C), u.collision = count(0x5243544C);  // 'ACTL', 'RCTL'
  return u;
}

std::string WeaponUse::Text() const {
  return fmt::format("{} of {} weapon objects in use, action list {} of {}, collision list {} of {}", objects, kObjects, action, kAction, collision,
                     kCollision);
}

// The weapons made below, by slot. A RESTART deletes none of them: the game puts every weapon it doesn't place itself out of use (sub_8227D130 ->
// sub_821CECB0: whole again, unseen, at 0 0 0, +2596 = 1). They stay in the 72 objects and both lists, so they are used again [C: tm22_f2h_2, four
// more with each restart]. Only our own: the ones for under the ring wait out of use as well.
static std::array<uint32_t, 72> g_made_weapons{};
static uint32_t g_made_stage = 0;
int SpareWeapon(const uint8_t* base, int model) {
  if (g_made_stage != Rd32(base + kStage)) return -1;  // (another match's)
  for (uint32_t i = 0; i < 72; ++i)
    if (const uint32_t w = g_made_weapons[i]; w && Rd32(base + 0x82DE0220 + 4 * i) == w && int(Rd32(base + w + 80)) == model && Rd32(base + w + 1152) == i &&
                                              Rd32(base + w + 2596) != 0 && !Rd32(base + w + 96))
      return int(i);
  return -1;
}

// A weapon lying at (x, y, z): sub_821D2070(any free slot, position,
// rotation, model; stack: motion 15000 lying flat (15010 stands it up: re_effects.md 10), place 1 floor, flag 1).
bool SpawnWeapon(PPCContext& ctx, uint8_t* base, int model, float x, float y, float z, float yaw) {
  if (model == 5 && !svr2011::BackstageAccessTableMotions(ctx, base)) {  // (a ring match: Main, 27 Dec)
    REXLOG_WARN("backstage access: the table is left out of room {}, its motions aren't loaded", HctpRoom());
    return false;
  }
  const int spare = SpareWeapon(base, model);
  if (const WeaponUse u = WeaponsInUse(ctx, base); spare < 0 && u.Full()) {
    REXLOG_WARN("hctp: weapon {} at ({:.0f} {:.0f} {:.0f}): not made, no room - {}", model, x, y, z, u.Text());
    return false;
  }
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  Wr32(base + ctx.r1.u32 + 84, 15000);
  Wr32(base + ctx.r1.u32 + 92, 1);
  Wr32(base + ctx.r1.u32 + 100, 1);
  ctx.r3.u64 = spare < 0 ? 0xFFFFFFFFu : uint32_t(spare);
  ctx.f1.f64 = x, ctx.f2.f64 = y, ctx.f3.f64 = z;
  ctx.f4.f64 = 0, ctx.f5.f64 = yaw, ctx.f6.f64 = 0;  // [L: the middle one the turn about y]
  ctx.r7.u64 = uint32_t(model);
  if (spare < 0) sub_821D2070(ctx, base);
  else sub_8227CEB8(ctx, base);  // (as the game's own at a restart; the same arguments)
  const uint32_t w = ctx.r3.u32;
  ctx = saved;
  if (spare >= 0 && w) {
    const uint32_t weapon = g_made_weapons[uint32_t(spare)];  // (lies here now: no room's left-behind one any more, or KeepParked took it away again)
    for (Room& r : g_rooms) std::erase_if(r.parked, [&](const auto& p) { return p.first == weapon; });
  }
  if (spare < 0 && w) {
    if (const uint32_t stage = Rd32(base + kStage); g_made_stage != stage) g_made_weapons.fill(0), g_made_stage = stage;
    if (const uint32_t slot = Rd32(base + w + 1152); slot < 72) g_made_weapons[slot] = w;
  }
  REXLOG_INFO("hctp: weapon {} at ({:.0f} {:.0f} {:.0f}): {}", model, x, y, z,
              w && spare >= 0 ? fmt::format("in use again, slot {}", spare) : w ? "made" : "not made (no free slot, or the model isn't loaded)");
  return w != 0;
}

void DropWeapon(PPCContext& ctx, uint8_t* base, int hid, float x, float z) {
  std::vector<const WeaponSpot*> at;
  float best = 30.0f;  // (a locker's door lies 24 in front of it)
  for (const WeaponSpot& w : Cur().weapons)
    if (const float d = same::hypot(w.x - x, w.z - z); w.hid == hid && w.own && d < best + 0.5f) {
      if (d < best - 0.5f) at.clear();
      best = std::min(best, d), at.push_back(&w);
    }
  if (at.empty()) return UpdateLogNote(fmt::format("weapon: none of HCTP's for object {} at ({:.1f}, {:.1f})", hid, x, z));
  const WeaponSpot& w = *at[size_t(RoomRand()) % at.size()];
  SpawnWeapon(ctx, base, w.model, w.x, w.y, w.z, w.yaw);
}

int Frames(uint32_t key, int fallback) {
  const auto it = Cur().frames.find(key);
  return it == Cur().frames.end() ? fallback : it->second;
}

uint32_t ObjAct() { return Cur().obj_act; }  // (12700; the world: each room its own)

float Param(const Prop& p, size_t i, float fallback) { return i < p.params.size() ? p.params[i] : fallback; }

// Inside a prop's collision extent (x, z) grown by m.
bool InBox(const Prop& p, float x, float z, float m) {
  return p.has_box && x > p.box[0] - m && x < p.box[1] + m && z > p.box[4] - m && z < p.box[5] + m;
}

Prop* FindKind(const char* kind, int nth) {
  for (Prop& p : Cur().props)
    if (p.kind == kind && nth-- == 0) return &p;
  return nullptr;
}

bool InZone(const Prop& p, float x, float y, float z) {
  return p.has_zone && x > p.zone[0] - 1 && x < p.zone[1] + 1 && z > p.zone[4] - 1 && z < p.zone[5] + 1 &&
         std::fabs(y - p.zone[2]) < 5.0f;
}

// -- Rooms 31-36 (re_rooms31_36.md) ---------------------------------------
// Props carry their HCTP tag params (p=), their record models in order (m=)
// and the HMD shapes the params name (h<id>=); object acts n play as
// ObjAct() + n, HCTP backstage acts 12000 + n as kRoomAct + n.

int RecOfModel(const Prop& p, int model) {
  for (size_t i = 0; i < p.models.size() && i < p.recs.size(); ++i)
    if (p.models[i] == model) return p.recs[i];
  return -1;
}

// One of a prop's models plays (key, x, y) / is shown or hidden.
void PlayModel(PPCContext& ctx, uint8_t* base, const Prop& p, int model, uint32_t key, uint32_t x,
               uint32_t y) {
  const int rec = RecOfModel(p, model);
  if (rec < 0) return;
  if (!HasKey(ctx, base, key, x, y)) {
    REXLOG_WARN("hctp: {}: no motion ({}, {}, {}) for model {}", p.name, key, x, y, model);
    return;
  }
  PlayRec(ctx, base, rec, key, x, y);
}

void ShowModel(PPCContext& ctx, uint8_t* base, const Prop& p, int model, bool show) {
  if (const int rec = RecOfModel(p, model); rec >= 0) ShowRec(ctx, base, rec, show);
}

// Later: a model shown / hidden some frames from now (HCTP's vanish frames).
void Later(const Prop& p, int hctp_frames, int model, bool show) {
  g_later.push_back({hctp_frames, size_t(&p - Cur().props.data()), model, show});
}

void UpdateLater(PPCContext& ctx, uint8_t* base) {
  for (size_t k = 0; k < g_later.size();) {
    if (--g_later[k].frames > 0) {
      ++k;
      continue;
    }
    if (g_later[k].prop < Cur().props.size())
      ShowModel(ctx, base, Cur().props[g_later[k].prop], g_later[k].model, g_later[k].show);
    g_later.erase(g_later.begin() + std::ptrdiff_t(k));
  }
}

// Inside one of a prop's HMD shapes grown by m (y: from m above its top to its foot).
bool InShape(const Prop& p, int id, float x, float y, float z, float m) {
  const auto it = p.shapes.find(id);
  if (it == p.shapes.end()) return false;
  const auto& b = it->second;
  return x > b[0] - m && x < b[1] + m && z > b[4] - m && z < b[5] + m && y > b[2] - m && y < b[3] + m;
}

uint32_t RoomKey(float hctp_act) { return kRoomAct + uint32_t(hctp_act) - 12000; }

// HCTP's high-ground acts 12500-12599 are converted as 12800 + (n - 12500).
uint32_t HighKey(int hctp_act) { return 12800u + uint32_t(hctp_act - 12500); }

// The room's objects' act sounds (hctp-audio's 'actse' keys on object acts: drums, cardboard, shutter, crates,
// lockers, TV, racks, wall, taxis ...). An object plays its key through the same act start as a wrestler
// (sub_824B91C0 -> sub_82396E80 on the element's objects), so its key is at +212 and its clock (updates) at +24. Each
// update every prop record's first object is read and the frames played since are handed to ActSounds at the
// prop's place, each key once per play (a loop going round, or a new key, plays them again).
namespace {
struct ObjSounded {
  uint32_t key = 0;
  float clock = -1.0f, upto = -1.0f;
};
std::map<uint32_t, ObjSounded> g_obj_sounded;  // (by object)
}  // namespace

void PropSounds(PPCContext& ctx, uint8_t* base) {
  for (const Prop& p : Cur().props)
    for (int rec : p.recs) {
      const uint32_t e = Element(ctx, base, rec);
      const uint32_t obj = e ? Rd32(base + e + 100) : 0;
      if (!obj) continue;
      const uint32_t key = Rd32(base + obj + 212) & 0x7FFF;
      const float clock = RdF(base + obj + 24);
      if (!key || !std::isfinite(clock)) continue;
      ObjSounded& o = g_obj_sounded[obj];
      if (o.key != key || clock + 1.0f < o.clock) o = {key, clock, -1.0f};  // (a new key, or round again)
      o.clock = clock;
      const float to = clock / float(kTicksPerFrame);
      if (to > o.upto) {
        ActSounds(base, key, o.upto, to, p.x, p.y, p.z);
        o.upto = to;
      }
    }
}

void ForgetPropSounds() { g_obj_sounded.clear(); }

}  // namespace svr2011::hctp
