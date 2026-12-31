// HCTP rooms: a fighter's acts and places.
#include "hctp/hctp.h"
#include "backstage_normal.h"

namespace svr2011::hctp {

// A fighter put at (x, y, z) facing yaw (his position and his physics body's).
// (After his act starts, as the game's own T22 snap does - sub_824B67D0: the
// act's root motion counts from where he is then.)
// A wrestler's yaw facing the way a prop at object yaw a faces (turned by 'turn' as the HCTP code turns
// its own): -a + turn. An object's local +z at yaw a points (-sin a, cos a), a wrestler's yaw y faces
// (sin y, cos y) - the prop's own a put him the mirrored way on props turned 90 (room 35's lions).)
float FighterYaw(float object_yaw, float turn) { return -object_yaw + turn; }

// His root (the motion component *(f+2596)'s 'CMMD' +176 / +180 / +184): what the act start's re-base
// (sub_82396250) puts +288 x / z on while its +188 is 0, else the body [C]. b6_door204 / 202: every re-base read it
// ('from CMMD'), and with it on the spot the arrival held. Found once an update (NoteRoots, with a ctx); written with
// every placing so an act change after it starts where he was put - room acts, climb ends, free-place, cross-back.
// (2011's own T22 snap, sub_824B67D0, writes +288, the body's x / z and +276 only - its acts there re-base on the
// body; the match-start placer sub_822AD738 and sub_8237DA18 write this root.)
namespace {
struct Root {
  uint32_t f = 0, cmmd = 0;
  uint32_t moho = 0;  // (his pose blender, 'MoHo' of f + 1120: SnapPose)
};
uint32_t CompData(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t tag) {
  if (comp < 0x10000u || comp >= 0xF0000000u) return 0;
  const auto saved = ctx;
  ctx.r3.u64 = comp, ctx.r4.u64 = tag;
  sub_8269DFB0(ctx, base);
  const uint32_t c = ctx.r3.u32;
  ctx = saved;
  const uint32_t data = c ? Rd32(base + c + 24) : 0;
  return data >= 0x10000u && data < 0xF0000000u ? data : 0;
}
Root g_roots[8];
}  // namespace

void NoteRoots(PPCContext& ctx, uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * i);
    const uint32_t comp = f ? Rd32(base + f + 2596) : 0;
    g_roots[i] = {f, CompData(ctx, base, comp, 0x434D4D44),              // 'CMMD'
                  f ? CompData(ctx, base, f + 1120, 0x4D6F486F) : 0};  // 'MoHo'
    // (on his feet in the walk family or the stance, the root follows him as sub_8237DA18 copies +288 there: the
    // game's own next act start then starts where he walked to, not where he was last placed - b6_heli33_ride, the
    // jumps of 'the game's act ... jumped' notes)
    const uint32_t act = f ? Rd32(base + f + 212) & 0x7FFF : 0;
    if (g_roots[i].cmmd && (BackstageWalk(act) || act == 1700))
      PlaceRoot(base, f, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
  }
}

void ForgetRoots() {
  for (Root& r : g_roots) r = {};
}

void PlaceRoot(uint8_t* base, uint32_t f, float x, float y, float z) {
  for (const Root& r : g_roots)
    if (r.f == f && r.cmmd) {
      WrF(base + r.cmmd + 176, x), WrF(base + r.cmmd + 180, y), WrF(base + r.cmmd + 184, z);
      return;
    }
}

// Everything of him moved by the same way, his root too, wherever each of them is: in the winner's scene his place and his body are far apart.
void ShiftMan(uint8_t* base, uint32_t f, float dx, float dy, float dz) {
  const float d[3] = {dx, dy, dz};
  const auto add = [&](uint32_t at) {
    for (uint32_t k = 0; k < 3; ++k) WrF(base + at + 4 * k, RdF(base + at + 4 * k) + d[k]);
  };
  add(f + 288);
  if (const uint32_t b = Rd32(base + f + 304))
    for (uint32_t at : {0u, 704u, 768u}) add(b + at);
  for (const Root& r : g_roots)
    if (r.f == f && r.cmmd) return add(r.cmmd + 176);
}

// His pose taken at once, not eased from the act before. 2011's pose blender ('MoHo', sub_82390150) carries every bone
// from the last act's pose to the new one's over a time per bone; its word +36 (the new pose whole) and +40 (the
// blend's time run out) are what 2011's own placing sets (sub_825CAF48), read and cleared by its next pass [C asm].
// (d26_D u 1266: through door 205 from act 12902 his right leg came down for 1.3 s in the new room - potential fix)
void SnapPose(uint8_t* base, uint32_t f) {
  for (const Root& r : g_roots)
    if (r.f == f && r.moho) Wr32(base + r.moho + 36, 1), Wr32(base + r.moho + 40, 1);
}

bool HipsOf(uint8_t* base, uint32_t f, float* c) {
  // (his body's place: his hips once the game has moved him. The first bone, f + 116, stands at his feet on most frames
  // [C build 39, the camera's raw aim])
  const uint32_t body = f ? Rd32(base + f + 304) : 0;
  if (body < 0x10000u || body >= 0xF0000000u) return false;
  for (uint32_t k = 0; k < 3; ++k) c[k] = RdF(base + body + 4 * k);
  if (CarriedBody(f, &c[0], &c[2])) return std::isfinite(c[0] + c[1] + c[2]);
  return std::isfinite(c[0] + c[1] + c[2]) && same::hypot(c[0] - RdF(base + f + 288), c[2] - RdF(base + f + 296)) < 60.0f;
}

// The acts whose hips stand off his place by the act's own offset - on a vehicle, dragged behind it, on a pole. The blender
// eases that offset too, from wherever the last act had it: each start of the bike's seat act (a new one every 94 updates,
// and at every turn) drew him 5-6 forward of the seat, sliding back over 8 updates [C t37_bsit2]. The offset is taken at
// once here (bone 0's move: elapsed +36 := its duration +84), the limbs still ease.
bool PlacedByAct(uint32_t key) {
  // (not getting on the bike: HCTP puts him at its middle and eases the 6.45 to its side from 0 over the first key's 8 ticks [C re_play_rules.md 17.36], as
  // 2011's own blender does; in SYM he goes over from where he stood, SetCharaPos 0x29aa70: sym/vehicles.cpp gives the offset)
  if (key == 12943 || key == 12946) return false;
  return (key >= 12680 && key <= 12691) || (key >= 12940 && key <= 12971) || key == 12609 || key == 12670 ||
         key == 12810;
}

struct RootSnap {
  uint32_t f = 0;
  uint32_t from = 0;  // (the match frame it was asked for in)
  bool flat = false;
};
constexpr uint32_t kSnapFrames = 8;
RootSnap g_root_snaps[8];
void SnapRoot(uint8_t* base, uint32_t f, bool flat) {
  if (const int i = Slot(base, f); i >= 0) g_root_snaps[i] = {f, Rd32(base + kMatchFrames), flat};
}

// The blender about to run its pass over the bones of 'moho': the record of bone 0 when its move is to be taken at once.
// (Its duration +84 is 0 for the pass: the target +64 is taken whatever the elapsed +36 says. Writing +36 alone held for the
// room acts only [C t39_ffbike], not for the game's own 1700 -> 20500 [C t39 / t40 / t41_pole]: with a transition running
// (the pose component's +84, its flag +32) each pass sets +36 anew from that one's count [C asm; that this is the case there: G])
// The height has a second blend: the pass multiplies it by the act's own height scale (sub_8238CF60; the pose component's
// +36 the scale now, +40 its start, +44 elapsed, +48 duration, +52 the goal [C asm]), eased by itself. After the pole's slide
// it ran from 1 to 2011's -0.17 over some 11 updates on a height of 52.8: he stood 52 under the floor and rose 5.5 an update,
// the offset already taken [C build 42 t42_pole u 1131-1142]. So the scale is taken at once with the offset: with a duration
// under 1 the game's function gives the goal itself. (Not what held him under the floor at the pole: StartWalkHeight.)
struct RootBlend {
  uint32_t bone = 0, duration = 0;
  uint32_t comp = 0, scale_time = 0;
  float scale = 0;
  bool asked = false;
};
RootBlend BlendRoot(uint8_t* base, uint32_t moho) {
  for (const Root& r : g_roots) {
    if (r.moho != moho || !r.f) continue;
    bool snap = RdF(base + r.f + 24) <= 3.0f && PlacedByAct(OurAct(base, r.f));
    const uint32_t now = Rd32(base + kMatchFrames);
    bool asked = false, flat = false;
    for (const RootSnap& s : g_root_snaps)
      if (s.f == r.f && now >= s.from && now - s.from <= kSnapFrames) asked = true, flat = s.flat;
    snap = snap || asked;
    if (!snap) return {};
    const uint32_t bones = Rd32(base + moho + 48);
    if (bones < 0x10000u || bones >= 0xF0000000u || !Rd32(base + moho + 52)) return {};
    // (thrown flat against a car he stood upright in one update, his head 9.9 up, for the height went with the place [C
    // t43_farez43 u 15041]: only where it eases from is moved, in x and z)
    if (asked && flat) {
      for (uint32_t k : {0u, 8u}) Wr32(base + bones + 160 + k, Rd32(base + bones + 64 + k));
      return {};
    }
    if (asked) {
      const uint32_t comp = Rd32(base + moho + 64);
      const uint32_t tr = comp >= 0x10000u && comp < 0xF0000000u ? Rd32(base + comp + 84) : 0;
      const bool running = tr >= 0x10000u && tr < 0xF0000000u && Rd32(base + tr + 32);
      UpdateLogNote(fmt::format("root blend: taken at once, elapsed {:.1f} of {:.1f}, height {:.1f} -> {:.1f}, transition {}",
                                RdF(base + bones + 36), RdF(base + bones + 84), RdF(base + bones + 164), RdF(base + bones + 68),
                                running ? fmt::format("{} of {:.1f}", int32_t(Rd32(base + tr + 44)), RdF(base + tr + 52)) : std::string("none")));
    }
    RootBlend b{bones, Rd32(base + bones + 84)};
    if (const uint32_t comp = Rd32(base + moho + 64); comp >= 0x10000u && comp < 0xF0000000u) {
      b.comp = comp, b.scale_time = Rd32(base + comp + 48), b.scale = RdF(base + comp + 36), b.asked = asked;
      WrF(base + comp + 48, 0.0f);
    }
    Wr32(base + bones + 36, b.duration), WrF(base + bones + 84, 0.0f);
    return b;
  }
  return {};
}
// The pass is over: its duration again, and from here on it eases from where it is now, not from the last act's place.
void EndBlendRoot(uint8_t* base, const RootBlend& b) {
  if (!b.bone) return;
  Wr32(base + b.bone + 84, b.duration);
  for (uint32_t k = 0; k < 16; k += 4) Wr32(base + b.bone + 160 + k, Rd32(base + b.bone + 64 + k));
  if (!b.comp) return;
  // (its scale's blend is over too: elapsed = duration)
  Wr32(base + b.comp + 48, b.scale_time), Wr32(base + b.comp + 44, b.scale_time);
  if (const float now = RdF(base + b.comp + 36); b.asked && now != b.scale)
    UpdateLogNote(fmt::format("root blend: height scale {:.3f} -> {:.3f} at once", b.scale, now));
}

// The backstage walk doesn't use the blender: as it starts from any other act, sub_823A59F0 copies bone 0's offset (+16, its
// height +20) into a layer of the walk's own that fades out in 10 updates. With the pole's 52.8 still in it he stood 52 under the
// floor and rose 5.4 an update, whatever the blender had been told [C asm; t43_pole u 1144-1155]. The game's own start of the
// walk (sub_8228E350, acts 1390-1397) takes a change of his place off that height; the same here for a man put on his feet at
// another height by SnapRoot: his hips over his place as they are now.
void StartWalkHeight(uint8_t* base, uint32_t f) {
  const int i = Slot(base, f);
  if (i < 0) return;
  const uint32_t now = Rd32(base + kMatchFrames);
  const RootSnap& s = g_root_snaps[i];
  if (s.f != f || s.flat || now < s.from || now - s.from > kSnapFrames) return;
  uint32_t moho = 0;
  for (const Root& r : g_roots)
    if (r.f == f) moho = r.moho;
  const uint32_t bones = moho ? Rd32(base + moho + 48) : 0, body = Rd32(base + f + 304);
  if (bones < 0x10000u || bones >= 0xF0000000u || body < 0x10000u || body >= 0xF0000000u || !Rd32(base + moho + 52)) return;
  const float was = RdF(base + bones + 20), hips = RdF(base + body + 4) - RdF(base + f + 292);
  if (!(std::fabs(hips) <= 15.0f) || std::fabs(was - hips) <= 15.0f) return;  // (y counts down; standing about -7)
  WrF(base + bones + 20, hips);
  UpdateLogNote(fmt::format("walk start: his hips {:.1f} under his place, not {:.1f}", hips, was));
}

// The update log's limbs: the places of the foot, shin, forearm, hand and head bones (parts of f + 112, docs/HIT_VOLUMES.md;
// a bone's matrix, its place at +48) and the longest pose blend still running, in the blender's own time.
std::string LimbLogFields(uint8_t* base, uint32_t f) {
  std::string t;
  constexpr struct {
    const char* name;
    uint32_t part;
  } kParts[] = {{"lfoot", 15}, {"rfoot", 19}, {"lknee", 14}, {"rknee", 18},
                {"lelbow", 7}, {"relbow", 11}, {"lhand", 8}, {"rhand", 12}, {"head", 4}};
  for (const auto& p : kParts) {
    const uint32_t m = Rd32(base + f + 112 + 4 * p.part);
    if (m >= 0x10000u && m < 0xF0000000u)
      t += fmt::format(" {}={:.1f},{:.1f},{:.1f}", p.name, RdF(base + m + 48), RdF(base + m + 52), RdF(base + m + 56));
  }
  for (const Root& r : g_roots) {
    if (r.f != f || !r.moho) continue;
    const uint32_t bones = Rd32(base + r.moho + 48), n = Rd32(base + r.moho + 52);
    if (bones < 0x10000u || bones >= 0xF0000000u || n > 128) break;
    float left = 0;
    for (uint32_t i = 0; i < n; ++i) left = std::max(left, RdF(base + bones + 384 * i + 80) - RdF(base + bones + 384 * i + 32));
    t += fmt::format(" blend={:.1f}", left);
    // (the heave into the cart: at the act's 23 both men are drawn with a fixed heading for one update, whatever their yaw, and
    // the keys are clean [C t42 / t43_cartin2]. The first bone's record, his turn and the mover's, to find who sets it)
    if (const uint32_t key = OurAct(base, f); (key == 12966 || key == 12967) && std::fabs(RdF(base + f + 24) - 23.0f) <= 3.5f && n) {
      const auto list = [&](const char* name, uint32_t at, uint32_t count) {
        t += fmt::format(" {}=", name);
        for (uint32_t k = 0; k < count; ++k) t += fmt::format("{}{:.3f}", k ? "," : "", RdF(base + at + 4 * k));
      };
      list("bone0", bones, 48), list("turn", f + 256, 8);
      if (r.cmmd) list("mover", r.cmmd + 128, 24);
      if (const uint32_t m = Rd32(base + f + 112); m >= 0x10000u && m < 0xF0000000u) list("part0", m, 16);
    }
  // (his four body parts' health left: +2572's +56.., 16 bits each - what a hit, a slam or a fall took)
  if (const uint32_t stats = Rd32(base + f + 2572); stats >= 0x10000u && stats < 0xF0000000u) {
    const auto part = [&](uint32_t k) { return int(int16_t(base[stats + 56 + k] << 8 | base[stats + 57 + k])); };
    t += fmt::format(" hp={},{},{},{}", part(0), part(2), part(4), part(6));
  }
  }
  return t;
}

struct Placed {
  uint32_t f = 0, frame = 0;
  float off[3] = {};  // (his body from his place, as the game's update left it)
};
Placed g_placed[8];
const AtMatchStart g_fresh_places([] { Fresh(g_placed), Fresh(g_root_snaps); });
void NotePlaced(uint8_t* base, uint32_t f) {
  const int i = Slot(base, f);
  const uint32_t body = Rd32(base + f + 304), frame = Rd32(base + kMatchFrames);
  if (i < 0 || body < 0x10000u || body >= 0xF0000000u) return;
  Placed& p = g_placed[i];
  // (placed twice with no update of the game's between: the body is at the place by the first one, the offset known stays.
  // Told by the match frame, not by an offset of 0: a man standing still has none, and one the bike pushed on every update
  // kept the 8 he had when he was first pushed - the camera's aim went 4 aside [C build 40 t40_ffbike u 1486-1491])
  if (p.f == f && p.frame == frame) return;
  for (uint32_t k = 0; k < 3; ++k) p.off[k] = RdF(base + body + 4 * k) - RdF(base + f + 288 + 4 * k);
  p.f = f, p.frame = frame;
}
bool HeldAtPlace(uint8_t* base, uint32_t f, float* off) {
  const int i = Slot(base, f);
  const uint32_t body = Rd32(base + f + 304), frame = Rd32(base + kMatchFrames);
  if (i < 0 || body < 0x10000u || body >= 0xF0000000u || g_placed[i].f != f) return false;
  if (frame < g_placed[i].frame || frame - g_placed[i].frame > 2) return false;
  for (uint32_t k = 0; k < 3; ++k)
    if (std::fabs(RdF(base + body + 4 * k) - RdF(base + f + 288 + 4 * k)) > 0.05f) return false;
  for (int k = 0; k < 3; ++k) off[k] = g_placed[i].off[k];
  return true;
}

// The backstage walk (an 'eMad' act) keeps his place itself, in six layers of its component (data at f + 2600, 832 apart, the
// place at + 3680), and writes +288 from it each update. So a placing alone was undone: at the forklift he was pushed out
// from the same spot inside it update after update, standing in it, and past its middle he flipped to its other side
// [C t42_far42 u 15685 / 15766; b4fork: 31 times from -386.9]. The game's own collision moves the layers by its correction
// (sub_821E6998 -> sub_8239F620, only with f + 92 = 0 [C asm]): the same here.
void MoveWalk(uint8_t* base, uint32_t f, float dx, float dy, float dz) {
  const uint32_t walk = Rd32(base + f + 2600);
  if (walk < 0x10000u || walk >= 0xF0000000u || Rd32(base + f + 92) || !BackstageWalk(Rd32(base + f + 212) & 0x7FFF)) return;
  if (!std::isfinite(dx + dy + dz) || (dx == 0.0f && dy == 0.0f && dz == 0.0f)) return;
  for (uint32_t k = 0; k < 6; ++k) {
    const uint32_t at = walk + 3680 + 832 * k;
    WrF(base + at, RdF(base + at) + dx), WrF(base + at + 4, RdF(base + at + 4) + dy), WrF(base + at + 8, RdF(base + at + 8) + dz);
  }
}

void PlaceFighter(uint8_t* base, uint32_t f, float x, float y, float z, float yaw) {
  NotePlaced(base, f);
  MoveWalk(base, f, x - RdF(base + f + 288), y - RdF(base + f + 292), z - RdF(base + f + 296));
  PlaceRoot(base, f, x, y, z);
  WrF(base + f + 288, x), WrF(base + f + 292, y), WrF(base + f + 296, z);
  WrF(base + f + 276, yaw);
  if (const uint32_t body = Rd32(base + f + 304)) {
    WrF(base + body, x), WrF(base + body + 4, y), WrF(base + body + 8, z);
  }
  ActPlaced(f, x, y, z, yaw);
}

// A wrestler put somewhere for good (through a door, the door test): placed now and again at the start of
// the next kHeldFrames world frames, before the game's update - with the body's other two position copies
// (+704, +768). Online the game's update puts him back on his physics body and the body then eases toward
// him over several frames (seen with svrtest lan: placed at the door, back at his old place the next frame,
// then 150 -> 121 -> 108 ...); placed this way the body has nothing left to ease.
// Moved sideways only, he keeps his hips' height: his root and body are at the hips, ~8 over +292, and with the floor's y
// there the next act blends up from hips on the floor - l32a u 4289-4305: pushed out of the railing at a pair move's end
// (3283 -> 8030), his feet 6.6 under the floor, back up over 17 updates [C the log].
void PlaceBody(uint8_t* base, uint32_t f, float x, float y, float z, float yaw) {
  const uint32_t b0 = Rd32(base + f + 304);
  const float hips = b0 ? RdF(base + b0 + 4) - RdF(base + f + 292) : 0.0f;
  const bool keep = std::fabs(y - RdF(base + f + 292)) < 0.01f && hips < 0.0f && hips > -20.0f;
  PlaceFighter(base, f, x, y, z, yaw);
  if (keep) PlaceRoot(base, f, x, y + hips, z), WrF(base + b0 + 4, y + hips);
  if (const uint32_t body = Rd32(base + f + 304))
    for (uint32_t at : {704u, 768u}) WrF(base + body + at, x), WrF(base + body + at + 4, y), WrF(base + body + at + 8, z);
}

void PlaceFighterHeld(uint8_t* base, uint32_t f, float x, float y, float z, float yaw) {
  PlaceBody(base, f, x, y, z, yaw);
  Held* slot = nullptr;
  for (Held& h : g_held)
    if (h.f == f || (!slot && !h.frames)) slot = &h;
  if (slot) *slot = {f, x, y, z, yaw, kHeldFrames};
}

// The wrestler nearest to f (another one), and the squared distance.
uint32_t Nearest(uint8_t* base, uint32_t f, float* d2) {
  uint32_t best_f = 0;
  float best = 1e18f;
  for (int i = 0; i < 8; ++i) {
    const uint32_t o = RoomChar(base, uint32_t(i));
    if (!o || o == f) continue;
    const float dx = RdF(base + o + 288) - RdF(base + f + 288), dz = RdF(base + o + 296) - RdF(base + f + 296);
    if (dx * dx + dz * dz < best) best = dx * dx + dz * dz, best_f = o;
  }
  *d2 = best;
  return best_f;
}

}  // namespace svr2011::hctp

// 2011's pose blender, one man a call (BlendRoot above). With no HCTP room active it runs untouched.
REX_EXTERN(__imp__sub_82390150);
REX_HOOK_RAW(sub_82390150) {
  svr2011::hctp::RootBlend root;
  if (svr2011::hctp::HctpRoomActive() && ctx.r3.u32) root = svr2011::hctp::BlendRoot(base, ctx.r3.u32);
  __imp__sub_82390150(ctx, base);
  svr2011::hctp::EndBlendRoot(base, root);
}

// The act start's position re-base (sub_82396250(motion component, y); the fighter at component +36): +288 x / z :=
// the component 'CMMD''s +176 / +184 when it has one (its +188 == 0), else the body's +0 / +8; the root-motion
// accumulators (component +32) lose their last delta [C, re_fighter_2011.md 2.2]. b5_door204 / 202: right after our
// placing the pose and those sources still held his old place (fighter 1's 100 off it), so the game's own
// 1700 -> 20500 change put him back there. For a wrestler being placed (held frames, or arriving through a door): the
// re-base runs, then +288, the body (+0 / +704 / +768) and that component's x / z are put on the spot (a net now:
// PlaceFighter writes the root itself). Each such
// re-base is logged ('rebase: fighter i act A from CMMD|body (x, z) - put at the spot (x, z)').
REX_EXTERN(__imp__sub_82396250);
REX_HOOK_RAW(sub_82396250) {
  using namespace svr2011::hctp;
  const uint32_t comp = ctx.r3.u32;
  const uint32_t f = comp && HctpRoomActive() ? Rd32(base + comp + 36) : 0;
  float sx = 0, sy = 0, sz = 0;
  bool placed = f && ArrivalSpot(f, &sx, &sy, &sz);
  if (f && !placed)
    for (const Held& h : g_held)
      if (h.f == f && h.frames > 0) placed = true, sx = h.x, sy = h.y, sz = h.z;
  const auto saved = ctx;
  __imp__sub_82396250(ctx, base);
  if (!placed) return;
  // (the component the re-base read first)
  auto look = saved;
  look.r3.u64 = comp, look.r4.u64 = 0x434D4D44;  // 'CMMD'
  sub_8269DFB0(look, base);
  const uint32_t c = look.r3.u32 ? Rd32(base + look.r3.u32 + 24) : 0;
  const bool from_c = c && Rd32(base + c + 188) == 0;
  const float gx = RdF(base + f + 288), gz = RdF(base + f + 296);
  WrF(base + f + 288, sx), WrF(base + f + 296, sz);
  if (const uint32_t body = Rd32(base + f + 304); body >= 0x10000u && body < 0xF0000000u)
    for (uint32_t at : {0u, 704u, 768u}) WrF(base + body + at, sx), WrF(base + body + at + 8, sz);
  if (c) WrF(base + c + 176, sx), WrF(base + c + 184, sz);
  const std::string t = fmt::format("rebase: fighter {} act {} from {} ({:.1f}, {:.1f}) - put at the spot ({:.1f}, {:.1f})",
                                    Slot(base, f), Rd32(base + f + 212) & 0x7FFF, from_c ? "CMMD" : "body", gx, gz, sx, sz);
  REXLOG_INFO("hctp: {}", t);
  UpdateLogNote(t);
  (void)sy;
}

// 2011's limb physics, off in HCTP rooms. Every wrestler has a physics doll (the 'CHPH' component of f + 1120: a Havok
// ragdoll driven after his pose). Once a round sub_8216F378 decides for each man whether his skeleton takes the doll's
// pose (component +752 / +756): yes when any of the doll's six limb groups touches something (sub_821A3150) and his
// act allows it - f + 668, a word of the act flag block at f + 476; 0 = never [C asm]. Along HCTP's thin walls and
// railings the doll is caught or lands behind the face and drags the man with it: standing or walking in 20500, no act,
// nobody near, his feet and hips went through the floor for seconds (s31_1 u 9334-9361: foot 5.1 under it; d31t
// u 2048-2251: hips under it), and the next act start put him where the caught body was. HCTP has no limb physics. So
// the act's own switch reads "not allowed" for the length of the decision, and is put back. With no HCTP room active
// the game's function runs untouched. SVR2011_TEST_HCTP_LIMBS=1 leaves the physics on (to compare in one build).
REX_EXTERN(__imp__sub_8216F378);
REX_HOOK_RAW(sub_8216F378) {
  using namespace svr2011::hctp;
  static const bool leave_on = std::getenv("SVR2011_TEST_HCTP_LIMBS") != nullptr;
  if (!HctpRoomActive() || leave_on) {
    __imp__sub_8216F378(ctx, base);
    return;
  }
  uint32_t men[8] = {}, allowed[8] = {};
  for (uint32_t i = 0; i < 8; ++i)
    if ((men[i] = Rd32(base + kChars + 4 * i)) && !RoomMan(base, men[i])) men[i] = 0;  // (one who waits at the ring keeps his)
    else if (men[i]) {
      allowed[i] = Rd32(base + men[i] + 668);
      Wr32(base + men[i] + 668, 0);
    }
  __imp__sub_8216F378(ctx, base);
  for (uint32_t i = 0; i < 8; ++i)
    if (men[i]) Wr32(base + men[i] + 668, allowed[i]);
}

// A badly hurt man RUNS and WALKS as a fresh one in the rooms of both games (audit ALL-89, ALL-91): no act for either reads his health in HCTP
// (re_play_rules.md 16.1, 17.15, 17.38), nor in SYM (0x22d3e0, 0x2234d0; sym-rules, 29 Dec). The run by the user's word of 28 Dec, the walk by Main's of 29 Dec
// ("HCTP as HCTP"). How he stands is HCTP's worn-out stance or his own (stances). 2011's walk (act 20500, r3 below) picks
// one set of motions an update for stand, walk and run together (sub_8228BBA8, the set at eMad +3846) and the run's speed (sub_8228BA28) [C asm]: both by +428,
// the limp of an empty part (20520 to 20523); 20510 for a while after it (+436); else 20500 to 20503. So while his run mark (+32) is on both see neither, and
// get them back at once: told that no part is empty, 2011 would clear +428 and the limp would not return. The game's own blend between two sets does the
// change; the first update of a run is still the limp's, and he stops as a hurt man does in 2011, without the slide. Walking he is asked the same way with +428 off, and
// +436 only if the limp's own end set it: the 20510 of the match's STAMINA option (sub_82294018 by sub_821F3090) stays, the player's own choice.
// Player or computer, by the match's state only. At the ring untouched. Potential, not played.
// kHurtMenRun and kHurtMenWalk are the switches for both games; SVR2011_TEST_ROOM_HURT_RUN=0 and SVR2011_TEST_ROOM_HURT_WALK=0 (test): as 2011's.
namespace {
constexpr bool kHurtMenRun = true, kHurtMenWalk = true;
bool g_by_limp[8] = {};  // (his +436 counts since a limp's end, not for the STAMINA option)
bool HurtWalkOff() {
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_ROOM_HURT_WALK"); return v && *v == '0'; }();
  return off;
}
bool WalksInRoom(uint8_t* base, uint32_t walk) {
  using namespace svr2011::hctp;
  if (!kHurtMenWalk || HurtWalkOff() || !walk || Rd32(base + walk + 32) == 1) return false;
  const uint32_t man = Rd32(base + walk + 280);
  return man && RoomMan(base, man);
}
bool ByLimp(uint8_t* base, uint32_t walk) {
  const int i = svr2011::hctp::Slot(base, svr2011::hctp::Rd32(base + walk + 280));
  return i >= 0 && i < 8 && g_by_limp[i];
}
bool RunsInRoom(uint8_t* base, uint32_t walk) {
  using namespace svr2011::hctp;
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_ROOM_HURT_RUN"); return v && *v == '0'; }();
  if (!kHurtMenRun || off || !walk || Rd32(base + walk + 32) != 1) return false;
  const uint32_t man = Rd32(base + walk + 280);
  return man && RoomMan(base, man);
}
}  // namespace
REX_EXTERN(__imp__sub_8228BBA8);
REX_HOOK_RAW(sub_8228BBA8) {
  using namespace svr2011::hctp;
  const uint32_t walk = ctx.r3.u32, limp = walk ? Rd32(base + walk + 428) : 0, after = walk ? Rd32(base + walk + 436) : 0;
  const bool runs = RunsInRoom(base, walk);
  if ((!limp && int32_t(after) <= 0) || (!runs && !WalksInRoom(base, walk))) {
    __imp__sub_8228BBA8(ctx, base);
    return;
  }
  // (first as it is: the tired time counts on and the limp is asked for as ever [C asm, sym-code]; then once more for the set alone)
  const auto saved = ctx;
  __imp__sub_8228BBA8(ctx, base);
  const uint32_t limp_now = Rd32(base + walk + 428), after_now = Rd32(base + walk + 436);
  const int who = Slot(base, Rd32(base + walk + 280));
  if (who >= 0 && who < 8) g_by_limp[who] = (limp && !limp_now) || (g_by_limp[who] && int32_t(after_now) > 0);
  if (!runs && !limp && !ByLimp(base, walk)) return;  // (tired by the option alone)
  ctx = saved;
  // (the option's tired time over his walk stays: only the limp is hidden then)
  Wr32(base + walk + 428, 0), Wr32(base + walk + 436, runs || ByLimp(base, walk) ? 0u : after);
  __imp__sub_8228BBA8(ctx, base);
  Wr32(base + walk + 428, limp_now), Wr32(base + walk + 436, after_now);
  static uint32_t said[8] = {};  // (a line every ten seconds at most)
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (const int i = Slot(base, Rd32(base + walk + 280)); i >= 0 && i < 8 && (!said[i] || frame < said[i] || frame - said[i] > 600))
    said[i] = frame, UpdateLogNote(fmt::format("hurt: fighter {} {} as a fresh man (limp {}, tired for {})", i, runs ? "runs" : "walks", limp, int32_t(after)));
}
REX_EXTERN(__imp__sub_8228BA28);
REX_HOOK_RAW(sub_8228BA28) {
  using namespace svr2011::hctp;
  const uint32_t walk = ctx.r3.u32, limp = walk ? Rd32(base + walk + 428) : 0;
  const bool runs = limp && RunsInRoom(base, walk);
  if (runs) Wr32(base + walk + 428, 0);
  __imp__sub_8228BA28(ctx, base);
  if (runs) Wr32(base + walk + 428, limp);
}
// (his walking speed as a run ends: by +428, else by the set, and that is still the run's: while +436 counts it is 20510's, as today)
REX_EXTERN(__imp__sub_8228B860);
REX_HOOK_RAW(sub_8228B860) {
  using namespace svr2011::hctp;
  // (by the limp or what it left: a fresh man's speed, the set is that already)
  if (const uint32_t w = ctx.r3.u32; w && Rd32(base + w + 280) && RoomMan(base, Rd32(base + w + 280)) && kHurtMenWalk && !HurtWalkOff() &&
                                     (Rd32(base + w + 428) || ByLimp(base, w))) {
    const uint32_t limp = Rd32(base + w + 428);
    Wr32(base + w + 428, 0);
    __imp__sub_8228B860(ctx, base);
    Wr32(base + w + 428, limp);
    return;
  }
  const uint32_t walk = ctx.r3.u32, man = walk && int32_t(Rd32(base + walk + 436)) > 0 ? Rd32(base + walk + 280) : 0;
  const uint32_t mad = kHurtMenRun && man && RoomMan(base, man) ? Rd32(base + walk + 188) : 0;
  const uint8_t set[2] = {mad ? base[mad + 3846] : uint8_t(0), mad ? base[mad + 3847] : uint8_t(0)};
  if (mad) base[mad + 3846] = uint8_t(20510 >> 8), base[mad + 3847] = uint8_t(20510 & 0xFF);
  __imp__sub_8228B860(ctx, base);
  if (mad) base[mad + 3846] = set[0], base[mad + 3847] = set[1];
}

// The backstage walk takes over his pose (r3 the walk's component, r4 the man). With no HCTP room active it runs untouched.
REX_EXTERN(__imp__sub_823A59F0);
REX_HOOK_RAW(sub_823A59F0) {
  const uint32_t man = ctx.r4.u32;
  if (man && svr2011::hctp::RoomMan(base, man)) svr2011::hctp::StartWalkHeight(base, man);
  __imp__sub_823A59F0(ctx, base);
}

// The walk mixes its poses (r3 the walk's component): up to six of its own (832 bytes each, weight +3776) and the one taken over (+2272, weight
// +2748, +2780 off it each update). The start above takes his hands' and feet's places from the bones and makes them places from HIM (+2480). At
// a door's other end the bones are still the old room's and he isn't: places 100 away, and for 10 updates legs and arms point there [C
// tm4_arrive31, tm5_arrive31 u 1553-1563: from the hip toward the old room, a leg's length]. Clearing the weight at the start did nothing: the
// walk's own code copies the pose (+1760) back there afterwards, weight 1, 0.1 an update (sub_8228FC60, sub_82290210) [C asm]. So it goes here,
// where it is used, once one of his own poses has a weight to stand in for it: at the first walk pose after he was put into another room, however late (PoseFromOldRoom). Asked by the man, not by
// the room: a trip's way back puts them on the stage after the room has gone to sleep, and there his arm pointed at the room, 500 away (28 Dec, the user on m25). Nobody
// put anywhere by us: untouched. Potential, not run.
REX_EXTERN(__imp__sub_823A70F8);
REX_HOOK_RAW(sub_823A70F8) {
  using namespace svr2011::hctp;
  const uint32_t walk = ctx.r3.u32;
  if (walk && (HctpRoomActive() || svr2011::BackstageAccessOn())) {
    const uint32_t owner = Rd32(base + walk + 1320), man = owner ? Rd32(base + owner + 88) : 0;
    const float taken = RdF(base + walk + 2748);
    if (man && taken > 0.0f && (Arriving(man) || PoseFromOldRoom(man))) {
      float own = 0.0f;
      for (uint32_t i = 0; i < 6; ++i) own = std::max(own, RdF(base + walk + 3776 + 832 * i));
      if (own >= 0.001f) {
        WrF(base + walk + 2748, 0.0f);
        Wr32(base + walk + 2780, Rd32(base + 0x82000000u + 7560));  // (as the game leaves it when the weight has run out)
        PoseLetGo(man);
      }
      UpdateLogNote(fmt::format("walk pose: fighter {} arrives, the pose taken over (weight {:.2f}) {}, his own {:.2f}", Slot(base, man), taken,
                                own >= 0.001f ? "let go" : "KEPT", own));
    }
  }
  __imp__sub_823A70F8(ctx, base);
}
