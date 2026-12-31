// HCTP room 33, Times Square: taxis, poles, shop windows, the ladder and the high ground, the helicopter.
#include "hctp/hctp.h"

namespace svr2011::hctp {

// -- Room 33 (Times Square) -------------------------------------------------

// GmCarMany / GmCarRun: a taxi drives its lane from its placement to its anchor (param 1) and starts again
// after a delay (param 4 at first); it brakes for a wrestler in front of it, runs over one it reaches at
// speed (12014), and blows up when a man comes down on it (re_play_rules.md 11.4 [C]). A man can stand on it, run up onto its
// bonnet or boot, and rides along until it is at its full speed.

// The four kinds (HCTP cfg 540-543), in the taxi's own frame, x the way it drives: its body, up to 10 high, and its roof.
struct TaxiKind {
  float x0, x1, z, roof, roof0, roof1;
  float blast;         // how far it reaches in the end
  int wreck;           // updates its wreck flickers, before 30 more
  float tyre_x, tyre_z;
  int wait, spread;    // until it drives again
  float gain, gain_spread, brake, slow, fast;  // what an update adds and takes, and its cruising speed's range
  float hit0, hit1, hit_z;                     // the box it runs a man over with
  float see0, see1;                            // how far ahead it brakes for one
};
constexpr TaxiKind kTaxis[4] = {{-30.0f, 27.0f, 9.6f, -14.9f, -14.0f, 1.7f, 70.0f, 106, 23.1f, -9.3f, 200, 50,
                                 0.02f, 0.0025f, 0.1f, 0.8f, 1.4f, -28.8f, 9.6f, 11.6f, 14.7f, 102.5f},
                                {-29.0f, 29.0f, 9.7f, -14.6f, -10.4f, 4.3f, 70.0f, 114, 12.8f, -11.0f, 140, 80,
                                 0.01f, 0.003f, 0.1f, 0.6f, 1.6f, -28.8f, 9.6f, 11.6f, 14.7f, 102.5f},
                                {-40.2f, 37.7f, 9.5f, -15.0f, -24.0f, 17.0f, 140.0f, 110, 12.4f, -11.4f, 110, 100,
                                 0.015f, 0.0035f, 0.12f, 0.4f, 1.8f, -42.0f, 24.9f, 12.0f, 21.7f, 114.9f},
                                {-27.8f, 26.6f, 9.7f, -17.4f, -23.0f, 1.6f, 70.0f, 112, 21.5f, -9.6f, 110, 100,
                                 0.015f, 0.0035f, 0.12f, 0.4f, 1.8f, -28.8f, 9.6f, 11.6f, 14.7f, 102.5f}};
// (their bodies, as moving.cpp builds them)
constexpr TaxiShape kShapes[4] = {{-30.0f, -25.8f, -18.8f, -14.0f, 1.4f, 5.7f, 23.8f, 27.0f, 9.6f, 7.7f, -14.7f, -10.0f, true},
                                  {-29.0f, -25.0f, -17.8f, -10.4f, 4.2f, 12.4f, 24.3f, 29.0f, 9.7f, 8.2f, -14.4f, -10.0f, true},
                                  {-40.2f, -36.0f, -28.7f, -24.0f, 16.9f, 21.9f, 33.7f, 37.7f, 9.5f, 8.4f, -14.8f, -10.0f, true},
                                  {-27.8f, -23.3f, -23.3f, -21.0f, 1.6f, 18.5f, 22.7f, 26.6f, 9.7f, 8.8f, -17.4f, -11.2f, false}};
constexpr float kBonnet = -10.0f;
constexpr int kTwoOnIt = 60;  // (updates it stands still for two men on it)
constexpr int kWreckFades = 30, kTyres = 2;
constexpr float kSeeSide = 19.5f, kSeeTaxi = 120.0f;  // (how far to its side it brakes for a man; for the taxi ahead)

float Between(float lo, float hi) { return lo + (hi - lo) * float(RoomRand() % 1024) / 1023.0f; }

int DrawTaxi(const Prop& c) {  // (its lane's kinds: params 2 to 3)
  const int lo = std::clamp(int(Param(c, 2, 540)) - 540, 0, 3), hi = std::clamp(int(Param(c, 3, 543)) - 540, lo, 3);
  return lo + int(RoomRand()) % (hi - lo + 1);
}

// The record drawn for its kind: HCTP's models 1100 red saloon, 1101 white, 1102 limousine, 1103 estate. (A set from before
// mods_b43 has the red one alone, for every kind.)
int TaxiRec(const Prop& c, const Taxi& t) {
  const int rec = RecOfModel(c, 1100 + t.kind);
  return rec >= 0 ? rec : c.recs.front();
}

// A new kind for its next run - its speeds, its wait (first: the lane's own, in the middle of the kind's spread) - and the size it is solid with: the car's that is drawn (moving.cpp takes the box along).
void NextTaxi(Prop& c, Taxi& t, float ux, int first = -1) {
  t.kind = DrawTaxi(c);
  const TaxiKind& own = kTaxis[t.kind];
  t.top = Between(own.slow, own.fast), t.gain = std::max(0.001f, Between(own.gain - own.gain_spread, own.gain + own.gain_spread));
  t.wait = std::max(1, (first >= 0 ? first : own.wait) - own.spread + int(RoomRand()) % (2 * own.spread + 1));
  if (std::fabs(ux) < 0.99f) return;
  const TaxiKind& k = kTaxis[RecOfModel(c, 1100 + t.kind) >= 0 ? t.kind : 0];
  const float x0 = c.x + ux * k.x0, x1 = c.x + ux * k.x1;
  c.box[0] = std::min(x0, x1), c.box[1] = std::max(x0, x1);
  c.box[2] = c.y + kBonnet, c.box[3] = c.y, c.box[4] = c.z - k.z, c.box[5] = c.z + k.z;
  c.has_box = true;
}

// A blast under way: from the road under the taxi, growing for 15 updates, there for 4 more. Whoever set it off is left
// out, and out of those it sets off in turn; everyone else is hit once.
struct Blast {
  int room = 0, t = 0;
  float x = 0, z = 0, reach = 0;
  uint32_t by = 0;
  uint8_t hit = 0;  // (by slot)
};
std::vector<Blast> g_blasts;
int g_tyres = 0;
uint32_t g_off_heli[8] = {};  // (a man who let go of the helicopter, until he is down)

// A sphere on the taxi's body: to set it off 15 round, 10 under his root; to ride along 10 round, at his root.
bool OnTaxi(const TaxiKind& k, float ahead, float y, float side, float r = 15.0f, float under = 10.0f) {
  const auto touches = [&](float x0, float x1, float top) {
    const float dx = ahead - std::clamp(ahead, x0, x1), dy = (y + under) - std::clamp(y + under, top, 0.0f);
    const float dz = side - std::clamp(side, -k.z, k.z);
    return dx * dx + dy * dy + dz * dz < r * r;
  };
  return touches(k.x0, k.x1, kBonnet) || touches(k.roof0, k.roof1, k.roof);
}

// What his four parts have left, and whether that is less than an update ago.
int g_left[8] = {};
bool g_hurt[8] = {};
const AtMatchStart g_fresh_square([] { Fresh(g_left), Fresh(g_hurt), Fresh(g_off_heli), g_blasts.clear(), g_tyres = 0; });
void SeeHurt(uint8_t* base, uint32_t f, int i) {
  const uint32_t stats = Rd32(base + f + 2572);
  int left = 0;
  if (stats >= 0x10000u && stats < 0xF0000000u)
    for (uint32_t k = 56; k < 64; k += 2) left += int16_t(base[stats + k] << 8 | base[stats + k + 1]);
  g_hurt[i] = left < g_left[i], g_left[i] = left;
}

// He sets a taxi off: falling from a pole or the helicopter, or in a dive - in the air, 25 to 5 above the road; or hurt up there,
// falling from a blow (then it is his opponent the blast leaves out: *by) or lying.
bool SetsOff(uint8_t* base, uint32_t f, int i, const FState& st, float* y, uint32_t* by) {
  *by = f;
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF, x = Rd32(base + f + 216);
  const bool pole = act == (HighKey(12510) & 0x7FFF) && (x == 111 || x == 112);
  // (the bank has 12502 as x 110 alone: his whole way down)
  const bool heli = g_off_heli[i] == f;
  const bool dive = act >= 3500 && act <= 3849 && x == 111;
  if (!pole && !heli && !dive) {
    const bool struck = act >= 4970 && act <= 5399;
    *y = RdF(base + f + 292);
    if (!g_hurt[i] || !(struck || Lying(st.pose) || act == 676) || *y <= -25.0f || *y >= -5.0f) return false;
    if (const uint32_t o = Rd32(base + f + 2224); struck && Slot(base, o) >= 0) *by = o;
    return true;
  }
  // (his way this update, so that a fast fall or an act's end that puts him on the road isn't missed)
  const float now = RdF(base + f + 292), was = st.has_prev ? std::min(st.prev_py, now) : now;
  if (now <= -25.0f || was >= -5.0f) return false;
  *y = std::min(now, -5.0f);
  return true;
}

void BlowUp(PPCContext& ctx, uint8_t* base, const Prop& c, Taxi& t, float px, float pz, uint32_t by) {
  t.exploded = true, t.wreck = 0;
  PlaySe(base, 109, 0, px, c.y, pz, false);  // (the explosion, class code only: hctp-audio)
  const float at[3] = {px, c.y - 4.0f, pz};
  FxRow(ctx, base, 13, px, pz, at, 10), FxRow(ctx, base, 21, px, pz, at, 10);  // (fire and smoke, on for 10)
  LightShow(540), ShakeView();  // (the whole square flashes; each blast shakes)
  g_blasts.push_back({HctpRoom(), 0, px, pz, kTaxis[t.kind].blast, by});
  REXLOG_INFO("hctp: {} (kind {}) blows up at ({:.0f}, {:.0f}), set off by fighter {}", c.name, 540 + t.kind, px, pz, Slot(base, by));
  UpdateLogNote(fmt::format("taxi: {} kind {} blows up at ({:.1f}, {:.1f}), by fighter {}", c.name, 540 + t.kind, px, pz, Slot(base, by)));
}

// Where taxi c is on its lane (false: it has no lane).
bool TaxiPlace(const Prop& c, const Taxi& t, float* px, float* pz, float* ux, float* uz, float* len) {
  const Prop* end = nullptr;
  for (const Prop& q : Cur().props)
    if (q.hid == int(Param(c, 1))) end = &q;
  if (!end) return false;
  const float dx = end->x - c.x, dz = end->z - c.z;
  *len = std::max(1.0f, std::sqrt(dx * dx + dz * dz));
  *ux = dx / *len, *uz = dz / *len;
  *px = c.x + *ux * t.along, *pz = c.z + *uz * t.along;
  return true;
}

void UpdateBlasts(PPCContext& ctx, uint8_t* base) {
  std::vector<Blast> now;
  now.swap(g_blasts);
  for (Blast& b : now) {
    if (b.room != HctpRoom() || ++b.t >= 20) continue;
    const float r = b.reach * float(std::min(b.t, 15)) / 16.0f;
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f || f == b.by || (b.hit >> i & 1) || Arriving(f)) continue;
      const FState st = ReadState(base, f);  // (as he is now: another blast may have had him)
      const float dx = b.x - st.px, dz = b.z - st.pz;
      if (st.paired || st.pose == Pose::Entrance || dx * dx + st.py * st.py + dz * dz > r * r) continue;
      b.hit |= uint8_t(1u << i);
      if (st.act == (RoomKey(12015) & 0x7FFF)) continue;
      PlaceBody(base, f, st.px, st.py, st.pz, YawToward(dx, dz));
      const bool up = st.py < -3.0f;
      const bool hit = up ? TestJumpAct(ctx, base, f, 660) : StartAct(ctx, base, f, {.key = RoomKey(12015)}, "a taxi blows up");
      UpdateLogNote(fmt::format("taxi: the blast ({} updates, {:.1f} wide) has fighter {} at ({:.1f}, {:.1f}, {:.1f}): {}{}", b.t, r, i, st.px,
                                st.py, st.pz, up ? "660" : "12015", hit ? "" : " - not started"));
    }
    if (b.t == 15)
      for (size_t k = 0; k < Cur().props.size(); ++k) {
        const Prop& c = Cur().props[k];
        const auto it = g_taxis.find(k);
        float px, pz, ux, uz, len;
        if (c.kind != "traffic" || it == g_taxis.end() || it->second.wait > 0 || it->second.exploded ||
            !TaxiPlace(c, it->second, &px, &pz, &ux, &uz, &len) || same::hypot(px - b.x, pz - b.z) > r)
          continue;
        BlowUp(ctx, base, c, it->second, px, pz, b.by);
      }
    g_blasts.push_back(b);
  }
}

// Its wreck: nothing solid, drawn every second update, then fading; a tyre is left and the next taxi comes.
void UpdateWreck(PPCContext& ctx, uint8_t* base, Prop& c, Taxi& t, float px, float pz, float ux, float uz) {
  const TaxiKind& k = kTaxis[t.kind];
  const int rec = TaxiRec(c, t);
  ++t.wreck;
  if (t.wreck <= k.wreck) return ShowRec(ctx, base, rec, t.wreck % 2 == 0);
  if (t.wreck <= k.wreck + kWreckFades) {
    if (t.wreck == k.wreck + 1) ShowRec(ctx, base, rec, true);
    return FadeRec(ctx, base, rec, 1.0f - float(t.wreck - k.wreck) / float(kWreckFades));
  }
  ShowRec(ctx, base, rec, false);
  FadeRec(ctx, base, rec, 1.0f);
  // (the tyre: hctp.txt's own weapon line of object 540, once it has one)
  for (const WeaponSpot& w : Cur().weapons)
    if (w.hid == 540 && w.own && g_tyres < kTyres) {
      ++g_tyres;
      SpawnWeapon(ctx, base, w.model, px + ux * k.tyre_x - uz * k.tyre_z, w.y, pz + uz * k.tyre_x + ux * k.tyre_z, w.yaw);
      break;
    }
  NextTaxi(c, t, ux), t.wreck = 0;
}

constexpr float kParked = 5000.0f;  // (where the converter leaves what is only drawn at times: far under the room)

void Park(PPCContext& ctx, uint8_t* base, int rec) { if (rec >= 0) MoveRec(ctx, base, rec, 0, kParked, 0); }

// The winner's picture is up (OURS, as the picture itself): a taxi would drive through it, or through him [29 Dec: one filled it for a second]. So they
// stand still and aren't drawn meanwhile, but for one he is on. The black at both its ends covers the change.
bool TaxiAway(uint8_t* base, const Prop& c, const Taxi& t) {
  const uint32_t man = WinnerShotMan();
  float px, pz, ux, uz, len;
  if (!man || !TaxiPlace(c, t, &px, &pz, &ux, &uz, &len)) return false;
  const float wx = RdF(base + man + 288) - px, wy = RdF(base + man + 292), wz = RdF(base + man + 296) - pz;
  return !(wy < -1.0f && OnTaxi(kTaxis[t.kind], wx * ux + wz * uz, wy, std::fabs(-wx * uz + wz * ux), 10.0f, 0.0f));
}

// GmCarRun::DrawLight: a taxi's headlight cones, added to the picture, while it drives (kind "taxilights", p= its lane's object;
// models 1106 for the limousine, 1104 for the rest: 1105 and 1107 are the same but for a unit).
void UpdateTaxiLights(PPCContext& ctx, uint8_t* base) {
  for (Prop& l : Cur().props) {
    if (l.kind != "taxilights") continue;
    int lit = -1;
    float px = 0, pz = 0, ux, uz, len;
    const Prop* lane = nullptr;
    for (const auto& [k, t] : g_taxis)
      if (k < Cur().props.size() && Cur().props[k].hid == int(Param(l, 0)) && t.wait <= 0 && !t.exploded &&
          !TaxiAway(base, Cur().props[k], t) && TaxiPlace(Cur().props[k], t, &px, &pz, &ux, &uz, &len))
        lane = &Cur().props[k], lit = RecOfModel(l, t.kind == 2 ? 1106 : 1104);
    if (l.state != lit + 2)  // (state: the record that is out, + 2; 1 none; 0 not known yet, all go down)
      for (int rec : l.recs)
        if (rec != lit) Park(ctx, base, rec);
    l.state = lit + 2;
    if (lit >= 0) MoveRec(ctx, base, lit, px, lane->y, pz, 0, lane->Drawn(), 0);
  }
}

void UpdateTraffic(PPCContext& ctx, uint8_t* base) {
  int men = 0, lanes = 0;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (f) ++men, SeeHurt(base, f, i);
    else g_left[i] = 0;
    if (g_off_heli[i] && (g_off_heli[i] != f || RdF(base + f + 292) >= -0.5f) && !(State(i).has_prev && State(i).prev_py < -0.5f && g_off_heli[i] == f))
      g_off_heli[i] = 0;
  }
  const int most = men > 3 ? 9 - men : 6;  // (HCTP: fewer taxis with more men [C]; which ones [G])
  for (size_t k = 0; k < Cur().props.size(); ++k) {
    Prop& c = Cur().props[k];
    if (c.kind != "traffic" || c.recs.empty() || ++lanes > most) continue;
    auto [it, fresh] = g_taxis.try_emplace(k);
    Taxi& t = it->second;
    float px, pz, ux, uz, len;
    if (!TaxiPlace(c, t, &px, &pz, &ux, &uz, &len)) continue;
    if (fresh) NextTaxi(c, t, ux, int(Param(c, 4, 300)));
    if (t.wait > 0) {
      if (--t.wait == 0) {
        t.along = 0, t.speed = 0, t.exploded = false, t.hold = 0;
        MoveRec(ctx, base, TaxiRec(c, t), c.x, c.y, c.z, 0, c.Drawn(), 0);
        ShowRec(ctx, base, TaxiRec(c, t), true);
      }
      continue;
    }
    if (t.exploded) {
      UpdateWreck(ctx, base, c, t, px, pz, ux, uz);
      continue;
    }
    if (TaxiAway(base, c, t)) {
      ShowRec(ctx, base, TaxiRec(c, t), false);
      continue;  // (shown again just below, once the picture is over)
    }
    // (the room's set-up hides them all, one on its way too)
    if (const auto shown = Cur().rec_shown.find(TaxiRec(c, t)); shown != Cur().rec_shown.end() && !shown->second)
      ShowRec(ctx, base, TaxiRec(c, t), true);
    // brake for a wrestler or a taxi ahead in its lane, else speed up (re_play_rules.md 11.4 3b [C]: once an update, as they are)
    const TaxiKind& own = kTaxis[t.kind];
    bool blocked = false;
    for (const auto& [j, o] : g_taxis) {
      float ox, oz, oux, ouz, olen;
      if (j == k || j >= Cur().props.size() || o.wait > 0 || o.exploded || !TaxiPlace(Cur().props[j], o, &ox, &oz, &oux, &ouz, &olen)) continue;
      const float ahead = (ox - px) * ux + (oz - pz) * uz, side = std::fabs(-(ox - px) * uz + (oz - pz) * ux);
      if (side < 10.0f && ahead > 0.0f && ahead < kSeeTaxi) blocked = true;
    }
    // (a weapon lying ahead, or in somebody's hands there: IsWeaponIn)
    for (uint32_t w = 0; w < 72 && !blocked; ++w) {
      const uint32_t o = Rd32(base + 0x82DE0220 + 4 * w);
      if (!o) continue;
      const float wx = RdF(base + o + 288) - px, wy = RdF(base + o + 292), wz = RdF(base + o + 296) - pz;
      const float ahead = wx * ux + wz * uz, side = std::fabs(-wx * uz + wz * ux);
      if (side < kSeeSide && ahead > own.see0 && ahead < own.see1 && wy > -20.0f && wy < 20.0f) blocked = true;
    }
    uint32_t riders = 0;
    int riding = 0;
    for (int i = 0; i < 8 && !t.exploded; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f) continue;
      const float wx = RdF(base + f + 288) - px, wz = RdF(base + f + 296) - pz, wy = RdF(base + f + 292);
      const float ahead = wx * ux + wz * uz, side = std::fabs(-wx * uz + wz * ux);
      uint32_t by = f;
      if (float y; SetsOff(base, f, i, State(i), &y, &by) && OnTaxi(kTaxis[t.kind], ahead, y, side)) {
        BlowUp(ctx, base, c, t, px, pz, by);
        break;
      }
      // (HCTP wants three of his body's parts in the box, lower than 20 up: standing on the bonnet he is above it, lying there not)
      if (side < kSeeSide && ahead > own.see0 && ahead < own.see1 && wy > (Lying(State(i).pose) ? -17.0f : -3.0f)) blocked = true;
      if (wy < -1.0f) {
        if (OnTaxi(own, ahead, wy, side, 10.0f, 0.0f)) riders |= 1u << i, ++riding;
        continue;
      }
      // run over (only at speed)
      const float bx = ahead - std::clamp(ahead, own.hit0, own.hit1), bz = side - std::min(side, own.hit_z);
      if (bx * bx + bz * bz < 25.0f && t.speed > t.top / 3.0f) {  // (his 5 round on its box)
        // (HCTP: walking, running or in a taunt - standing, in stance or lying is never run over)
        const Pose pose = State(i).pose;
        const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
        if (pose == Pose::Walk || pose == Pose::Run || (!Cur().game && act >= 9000 && act < 9900)) {
          // (HCTP ChecKRunColl 0x1a66d0 [C]: 12014's variant 0, no other; SE 110; the taxi's speed isn't touched - it brakes for him)
          if (HitReact(ctx, base, f, {.key = kHitObject}, "run over by a taxi")) PlaySe(base, 110, 0, px, c.y, pz, false);
          REXLOG_INFO("hctp: {} runs fighter {} over", c.name, i);
        }
      }
    }
    if (t.exploded) continue;
    // (GmCarRun::CarRun 0x1a6340: who is on it is asked only while it is neither braking nor at its full speed. One man: a quarter of
    // both; two: it stands still for 60 updates, and again. At full speed it drives away from under them)
    if (blocked || t.speed >= t.top) riders = 0;
    if (blocked) t.speed = std::max(0.0f, t.speed - own.brake);
    else if (t.speed < t.top) {
      if (!riders) t.speed = std::min(t.top, t.speed + t.gain);
      else if (riding == 1) t.speed = std::min(t.top / 4.0f, t.speed + t.gain / 4.0f);
      else t.speed = 0.0f, t.hold = kTwoOnIt;
    }
    if (riders != t.riders) UpdateLogNote(fmt::format("taxi: {} carries {} ({:02X}), speed {:.2f} of {:.2f}", c.name, riders ? riding : 0, riders, t.speed, t.top)), t.riders = riders;
    if (t.hold > 0) --t.hold;
    else {
      t.along += t.speed;
      for (uint32_t i = 0; i < 8; ++i)
        if (riders >> i & 1) MoveWhole(base, RoomChar(base, i), ux * t.speed, uz * t.speed);
    }
    if (t.along >= len) {  // at its anchor: back to the start after a delay
      ShowRec(ctx, base, TaxiRec(c, t), false);
      NextTaxi(c, t, ux);
      continue;
    }
    MoveRec(ctx, base, TaxiRec(c, t), c.x + ux * t.along, c.y, c.z + uz * t.along, 0, c.Drawn(), 0);
    TaxiSolid(base, k, kShapes[RecOfModel(c, 1100 + t.kind) >= 0 ? t.kind : 0], c.x + ux * t.along, c.z + uz * t.along, ux, uz);
  }
  UpdateBlasts(ctx, base);
  UpdateTaxiLights(ctx, base);
}

// GmTimesPole: A at the foot of one of the four poles climbs it (12009). On top A jumps (12510; HCTP: Square), and so does he
// by himself after 600 ticks; Y climbs down - ours, the user's wish of 23 Dec, HCTP has no way down but the jump: the
// ladder's climb down (12070), its place let down the rest of the way, as the pole is 14 higher than that ladder.
//
// The jump starts where he sits (re_play_rules.md 11.5 [C]): his place to his hips', less the act's own first offset. Its
// three phases are started here, each just before the act's own change to it (as the forklift's fall): 110 the leap,
// 71 forward in 72 ticks, the act alone moves him (no gravity, 8.7 [C]); 111 falling (CarriedFall); more than 25 down 676, which hurts, else the landing 112.
struct PoleJump {
  uint32_t f = 0;
  int step = 0, t = 0;
  float x = 0, y = 0, z = 0, yaw = 0, from = 0;
  CarriedFall fall;
};
PoleJump g_pole_jumps[4];
const AtMatchStart g_fresh_poles([] { Fresh(g_pole_jumps); });
constexpr float kLeap[3] = {1.0f, -7.0f, -3.6f}, kLeapEnd[3] = {0.9f, -5.4f, -74.2f};  // (12810 x 110's hips, first and last [C])

bool TakesHeli(PPCContext& ctx, uint8_t* base, uint32_t f, const float* hips);

// (an act's own offset, turned his way)
void Turned(float yaw, float lx, float lz, float* x, float* z) {
  *x = lx * same::cos(yaw) + lz * same::sin(yaw), *z = -lx * same::sin(yaw) + lz * same::cos(yaw);
}

bool PoleLeap(PPCContext& ctx, uint8_t* base, uint32_t f) {
  float hips[3], dx, dz;
  const float yaw = RdF(base + f + 276);
  PoleJump* j = nullptr;
  for (PoleJump& q : g_pole_jumps)
    if (!q.f) j = &q;
  if (!j || !HipsOf(base, f, hips) || !HasKey(ctx, base, HighKey(12510), 111, 0)) return false;
  if (!StartAct(ctx, base, f, {.key = HighKey(12510), .x = 110, .end = End::Hold, .coll = Coll::Pass, .limit = 200}, "jumps off a pole"))
    return false;
  Turned(yaw, kLeap[0], kLeap[2], &dx, &dz);
  *j = {f, 0, 0, hips[0] - dx, hips[1] - kLeap[1], hips[2] - dz, yaw, hips[1] - kLeap[1], {}};
  PlaceFighter(base, f, j->x, j->y, j->z, yaw);
  UpdateLogNote(fmt::format("pole: the jump starts at the top, hips ({:.1f} {:.1f} {:.1f}), yaw {:.2f}", hips[0], hips[1], hips[2], yaw));
  return true;
}

void UpdatePoleJumps(PPCContext& ctx, uint8_t* base) {
  for (PoleJump& j : g_pole_jumps) {
    if (!j.f) continue;
    if (Slot(base, j.f) < 0 || !Playing(base, j.f, HighKey(12510))) {  // (something else took him)
      j = {};
      continue;
    }
    ++j.t;
    // (a slow frame runs the game's update twice and this once: the act's own clock is ahead then)
    if (j.step == 0) j.t = std::max(j.t, int(RdF(base + j.f + 24)));
    // (out of the walls and the room's edge, by his hips; not at the pole itself)
    float hips[3];
    if (j.step == 0 && HipsOf(base, j.f, hips)) j.fall.See(hips);
    if (HipsOf(base, j.f, hips) && TakesHeli(ctx, base, j.f, hips)) {
      j = {};
      continue;
    }
    if ((j.step == 1 || j.t > 16) && HipsOf(base, j.f, hips)) {
      float c[3] = {hips[0], hips[1], hips[2]};
      StageSphere(ctx, base, c, 5.0f, 2);
      const float* a = Cur().area;
      if (a[1] - a[0] > 20.0f) c[0] = std::clamp(c[0], a[0] + 6.0f, a[1] - 6.0f), c[2] = std::clamp(c[2], a[2] + 6.0f, a[3] - 6.0f);
      j.x += c[0] - hips[0], j.z += c[2] - hips[2];
    }
    if (j.step == 0 && j.t >= Ticks(36) - 3) {
      float dx, dz;
      Turned(j.yaw, kLeapEnd[0], kLeapEnd[2], &dx, &dz);
      if (!StartAct(ctx, base, j.f, {.key = HighKey(12510), .x = 111, .end = End::Hold, .coll = Coll::Pass, .limit = 200}, "falls from a pole")) {
        j = {};
        continue;
      }
      j.x += dx, j.y += kLeapEnd[1] + 0.5f, j.z += dz, j.step = 1, j.t = 0;  // (111's hips are at its place, 0.5 up)
    }
    // (down, a unit at a time so that no floor is passed; his feet are at his place in the leap, 6 under it falling)
    const float feet = j.step ? 5.9f : 0.0f;
    float floor = NAN;
    float down = 0.0f;
    if (j.step) {
      float dx, dz;
      j.fall.Step(&dx, &down, &dz);
      j.x += dx, j.z += dz;
    }
    for (float left = down; left > 0.0f && std::isnan(floor); left -= 1.0f) {
      j.y += std::min(left, 1.0f);
      if (j.y + feet >= 0.0f) floor = 0.0f;
      else if (j.step) floor = FloorUnder(ctx, base, j.x, j.y + feet, j.z);
    }
    if (!std::isnan(floor)) {
      const float drop = floor - j.from;
      const PoleJump at = j;
      j = {};
      if (drop > 25.0f) {
        PlaceFighter(base, at.f, at.x, floor - feet, at.z, at.yaw);
        if (LandHard(ctx, base, at.f, drop, "jumped off a pole")) continue;
      }
      if (StartAct(ctx, base, at.f, {.key = HighKey(12510), .x = 112, .end = End::FloorUp}, "lands off a pole"))
        PlaceFighter(base, at.f, at.x, floor, at.z, at.yaw);
      continue;
    }
    PlaceFighter(base, j.f, j.x, j.y, j.z, j.yaw);
  }
}

// Down the pole again: 12070's hips go from 3 over its place, 1 before it, to 53 under it, 7 behind it, in 66 frames of 72.
// Its place starts with those hips on his and ends where they are standing height over the pole's foot.
constexpr float kDownFrom = 3.1f, kDownTo = 52.8f, kStanding = 7.2f;
void PoleDown(PPCContext& ctx, uint8_t* base, Pole& p) {
  const uint32_t f = p.who;
  const float yaw = RdF(base + f + 276), t = float(p.timer) / 2.0f;  // (HCTP frames)
  const float top = p.y - 77.1f + kDownFrom, foot = p.y - kStanding - kDownTo;
  const float down = std::clamp((t - 8.0f) / 54.0f, 0.0f, 1.0f), out = std::clamp(t / 12.0f, 0.0f, 1.0f);
  const float off = std::clamp((t - 62.0f) / 8.0f, 0.0f, 1.0f);
  const float ahead = 4.9f * out - 0.9f * (1.0f - out) - 3.6f * off;  // (1.6 behind the pole, as he climbed it; 6 at its foot)
  if (t < 70.0f) return PlaceFighter(base, f, p.x + FacingX(yaw) * ahead, top + (foot - top) * down, p.z + FacingZ(yaw) * ahead, yaw);
  float hips[3] = {p.x, 0.0f, p.z};
  HipsOf(base, f, hips);
  const float x = p.x - FacingX(yaw) * 6.0f, z = p.z - FacingZ(yaw) * 6.0f;
  Stand(ctx, base, f, true, "down the pole");
  SnapRoot(base, f);  // (else the climb's 53 down is eased out of: through the floor for 10 updates [C build 39 t39_pole u 1373])
  PlaceFighter(base, f, x, p.y, z, yaw);
  PlaceRoot(base, f, x, p.y - kStanding, z);  // (his hips stay up: PlaceBody's rule)
  if (const uint32_t body = Rd32(base + f + 304)) WrF(base + body + 4, p.y - kStanding);
  UpdateLogNote(fmt::format("pole: down at ({:.1f} {:.1f} {:.1f}), hips were ({:.1f} {:.1f} {:.1f})", x, p.y, z, hips[0], hips[1], hips[2]));
  p.who = 0, p.step = 0;
}

bool PoleClimb(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z) {
  for (Pole& p : g_poles) {
    if (p.who) continue;
    const float dx = p.x - x, dz = p.z - z;
    if (std::fabs(y - p.y) > 5.0f || dx * dx + dz * dz > kPoleReach * kPoleReach) continue;
    // (HCTP: put at the pole's base, facing it, then 12009 [C re_hctp_rules 512-520]; on it 600 frames, then 12510)
    const float yaw = YawToward(dx, dz);
    PlaceFighter(base, f, p.x, p.y, p.z, yaw);
    if (!StartAct(ctx, base, f, {.key = RoomKey(12009), .end = End::Hold, .coll = Coll::Pass, .limit = Ticks(600) + 120},
                  "climbs a pole"))
      return false;
    PlaceFighter(base, f, p.x, p.y, p.z, yaw);
    p.who = f, p.timer = 0, p.step = 0;
    REXLOG_INFO("hctp: fighter {} climbs a pole", i);
    return true;
  }
  return false;
}

void UpdatePoles(PPCContext& ctx, uint8_t* base) {
  UpdatePoleJumps(ctx, base);
  for (Pole& p : g_poles) {
    if (!p.who) continue;
    const uint32_t f = p.who;
    if (!Playing(base, f, RoomKey(p.step ? 12070 : 12009))) {  // (off it some other way: let go)
      p.who = 0, p.step = 0;
      continue;
    }
    ++p.timer;
    if (p.step) {
      p.timer = std::max(p.timer, int(RdF(base + f + 24)));
      PoleDown(ctx, base, p);
      continue;
    }
    const bool up = p.timer >= Ticks(76);  // (his climb is over: 152 ticks)
    if (up && (Pressed(base, f) & kButtonY) &&
        StartAct(ctx, base, f, {.key = RoomKey(12070), .end = End::Hold, .coll = Coll::Pass}, "climbs down a pole")) {
      p.step = 1, p.timer = 0;
      PoleDown(ctx, base, p);  // (the act's clock is read from the next update on)
      continue;
    }
    // (HCTP's PoleAction 0x241d20 [C]: right and left held turn him, 3 degrees a tick)
    if (up)
      if (const uint32_t input = svr2011::FighterInput(f)) {
        const uint32_t way = Rd32(base + input + 56);  // (the pad's: 0 up, 2 left, 6 right)
        const int turn = way >= 5 && way <= 7 ? 1 : way >= 1 && way <= 3 ? -1 : 0;
        if (turn) PlaceFighter(base, f, p.x, p.y, p.z, std::remainder(RdF(base + f + 276) + float(turn) * 0.0523599f, 6.2831853f));
      }
    // (and Cross, our X: a dive at his opponent)
    if (float hips[3]; up && (Pressed(base, f) & kButtonX) && HipsOf(base, f, hips) &&
                       DiveOff(ctx, base, f, hips[0], hips[1] + 9.0f, hips[2], "a pole")) {
      p.who = 0;
      REXLOG_INFO("hctp: he dives off the pole");
      continue;
    }
    if (up && ((Pressed(base, f) & kButtonA) || p.timer >= Ticks(76) + 600)) {
      // (no jump act in the bank - b6: 12810 missing: down at the pole's foot on his feet, back the way he faced it - not
        // held on top to the limit)
      if (!PoleLeap(ctx, base, f)) {
        Stand(ctx, base, f, true, "off a pole (no jump act)");
        PlaceFighter(base, f, p.x - 6.0f * FacingX(RdF(base + f + 276)), p.y, p.z - 6.0f * FacingZ(RdF(base + f + 276)),
                     RdF(base + f + 276));
      }
      p.who = 0;
      REXLOG_INFO("hctp: he jumps off the pole");
    }
  }
}

// GmShowWindow (550): whipped into it, the pane breaks (glass02, param 4, shown from then on) and he reacts.
void WindowHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i) {
  if (p.state) return;
  PlaySe(base, 154, 0, p.x, p.y, p.z, false);  // (the shop glass: hctp-audio)
  ShowProp(ctx, base, p, true);
  HitReaction(ctx, base, v);
  p.state = 1;
  DropWeapon(ctx, base, 550, p.x, p.z);  // (what stood in it: a cart or a dummy)
  // (glass and dust at the window's own place: HCTP hands it over as their birth place, their lines are only where it parks
  // them [C EventStart__12GmShowWindow 0x2d7c80]. It takes the first free one of five; here each window has its own)
  int n = 0;
  for (const Prop& o : Cur().props)
    if (&o == &p) break;
    else if (o.kind == "window") ++n;
  const float at[3] = {p.x, p.y, p.z};
  for (const int row : {38, 39}) {
    int k = 0;
    for (const FxSpot& s : Cur().fx)
      if (s.row == row && k++ == n) {
        FxRow(ctx, base, row, s.x, s.z, at, 60);
        break;
      }
  }
  REXLOG_INFO("hctp: fighter {} goes through {}", i, p.name);
}

void Room33Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z) {
  const uint32_t m = st.act;
  // (HCTP mask 4: whipped or falling into the window)
  for (Prop& p : Cur().props)
    if (p.kind == "window" && (HitMask(st) & 4) && InShape(p, int(Param(p, 5)), x, y, z, 6.0f)) WindowHit(ctx, base, p, f, i);
  // the ladder (attribute 0xE0) and the wall up to the top level (0xE6): walking / running into them climbs
  // (a climbattr room climbs from these walls in wallclimb.cpp)
  const bool moving = OnFeet(st.pose) && !g_climb_from_walls;
  if (moving && touched == 0xE0 && m != RoomKey(12069)) {
    bool busy = false;
    for (int j = 0; j < 8; ++j)
      if (const uint32_t o = Rd32(base + kChars + j * 4); o && o != f && Rd32(base + o + 212) == RoomKey(12069)) busy = true;
    if (!busy) {
      StartAct(ctx, base, f, {.key = RoomKey(12069)}, "climbs the ladder");
      REXLOG_INFO("hctp: fighter {} climbs the ladder", i);
    }
  }
  if (moving && touched == 0xE6) {
    StartAct(ctx, base, f, {.key = HighKey(12517)}, "climbs to the top level");
    REXLOG_INFO("hctp: fighter {} climbs up", i);
  }
}

// GmHeli (512; 0x23dfb0-0x241510 [C asm]): flies its path (its act-10 root keys, interpolated). A under its ladder grabs it (12000,
// then hanging 12001): it leaves the path, rises to 110 up and goes where the stick steers it, over the whole square. A lets go
// (12503), Y drops (12502), X dives. Its body against a street lamp's top, or steered out over the far edge: sparks, and he falls.
// Then it flies back to its path. (HCTP's room is ours turned half round: x 86.5 - x, z -308 - z.)
constexpr float kHeliUp = -110.0f, kHeliRise = 0.3f, kHeliGain = 0.05f, kHeliLoss = 0.02f, kHeliTop = 4.0f;
constexpr float kHeliX0 = 26.5f, kHeliX1 = 246.5f, kHeliZ0 = -496.0f, kHeliZ1 = -368.0f;
constexpr float kHeliBack[3] = {56.5f, -58.0f, -428.0f};  // (where it meets its path again, at its frame 410, 198 updates on)
constexpr int kHeliBackIn = 198, kHeliBackAt = 410;
constexpr float kHeliFaint = 1390.0f;  // (its path's last part, sub 0x242840: from tick 2780, two a path frame)
constexpr float kLamps[4][3] = {{309.5f, -85.0f, -348.0f}, {91.5f, -85.0f, -348.0f}, {209.5f, -85.0f, -149.0f}, {-20.5f, -85.0f, -149.0f}};
constexpr float kRung[6][3] = {{-1.74f, 12.93f, -8.31f}, {0, 5.78f, -0.11f}, {0, 5.51f, 0}, {0, 5.48f, 0}, {0, 5.48f, 0}, {0, 5.47f, 0}};  // (1114's ladder)

bool HeliPos(float* x, float* y, float* z, float* yaw) {
  const auto& K = Cur().heli;
  if (K.size() < 2) return false;
  if (g_heli.free) {
    *x = g_heli.x, *y = g_heli.y, *z = g_heli.z, *yaw = kPi;
    return true;
  }
  const float len = K.back()[0];
  const float f = std::fmod(float(Cur().heli_t) / 2.0f, std::max(1.0f, len));
  size_t k = 0;
  while (k + 2 < K.size() && K[k + 1][0] <= f) ++k;
  const float span = std::max(1.0f, K[k + 1][0] - K[k][0]), u = std::clamp((f - K[k][0]) / span, 0.0f, 1.0f);
  *x = K[k][1] + (K[k + 1][1] - K[k][1]) * u;
  *y = K[k][2] + (K[k + 1][2] - K[k][2]) * u;
  *z = K[k][3] + (K[k + 1][3] - K[k][3]) * u;
  *yaw = K[k][4] + std::remainder(K[k + 1][4] - K[k][4], 6.2831853f) * u;
  return true;
}

bool HeliGrab(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float z) {
  float hx, hy, hz, hyaw;
  if (g_heli.rider || !HeliPos(&hx, &hy, &hz, &hyaw) || hy <= -65.0f) return false;  // (its ladder too high: on its way back)
  // (=props test: the scripted pad's fighter grabs it from anywhere)
  if ((x - hx) * (x - hx) + (z - hz) * (z - hz) > kHeliReach * kHeliReach && !(g_props_now && i == 0)) return false;
  if (!StartAct(ctx, base, f, {.key = RoomKey(12000), .end = End::Hold, .coll = Coll::Pass}, "grabs the helicopter's ladder"))
    return false;
  g_heli.rider = f, g_heli.t = 0, g_heli.free = 1;
  g_heli.x = hx, g_heli.y = hy, g_heli.z = hz, g_heli.vx = g_heli.vz = 0;
  REXLOG_INFO("hctp: fighter {} grabs the helicopter's ladder", i);
  return true;
}

// He is off it: it flies back (after a drop with Y 20 updates later). His own turns with the ladder end.
void HeliLoses(uint8_t* base, int hold, const char* how) {
  const uint32_t f = g_heli.rider;
  if (f) WrF(base + f + 272, 0.0f), WrF(base + f + 280, 0.0f);
  UpdateLogNote(fmt::format("heli: fighter {} is off it ({}), it is at ({:.1f}, {:.1f}, {:.1f})", Slot(base, f), how, g_heli.x, g_heli.y, g_heli.z));
  g_heli.rider = 0, g_heli.free = 2, g_heli.back = 0, g_heli.hold = hold, g_heli.vx = g_heli.vz = g_heli.rx = g_heli.rz = 0;
  g_heli.from[0] = g_heli.x, g_heli.from[1] = g_heli.y, g_heli.from[2] = g_heli.z;
}

// He lets go, or is made to: 12503 (x 111) or 12502 (x 110) - the bank has no x 0 track of either [C].
void HeliDrop(PPCContext& ctx, uint8_t* base, uint32_t key, uint32_t x, const char* how) {
  const uint32_t f = g_heli.rider;
  if (!f) return;
  // (no let-go act in the bank - b6: 12803 missing: on his feet under the ladder, not left hanging in the air)
  if (!StartAct(ctx, base, f, {.key = HighKey(key), .x = x}, how)) {
    Stand(ctx, base, f, true, "lets go of the helicopter (no let-go act)");
    PlaceFighter(base, f, g_heli.x, 0.0f, g_heli.z + 4.0f, FighterYaw(kPi));
  }
  if (const int slot = Slot(base, f); slot >= 0) g_off_heli[slot] = f;  // (a taxi under him: UpdateTraffic)
  HeliLoses(base, key == 12502 ? 20 : 0, how);
  REXLOG_INFO("hctp: {}", how);
}

// Its ladder's end (bone 6, where the man's hands are) and its body's box, turned with it.
Mat3 HeliTurn(float yaw) { return Turn(g_heli.rx, -yaw, g_heli.rz); }
std::vector<Mat3> LadderTurns() {
  // (HCTP 0x23fec0: a quarter of the swing at the first rung, half at the second, then half of the last each time)
  std::vector<Mat3> rot;
  float share = 0.25f;
  for (int b = 1; b <= 6; ++b) {
    rot.push_back(Turn(-g_heli.pz.angle * share, 0, g_heli.px.angle * share));
    share *= b == 1 ? 2.0f : 0.5f;
  }
  return rot;
}
void LadderEnd(float x, float y, float z, float yaw, float* at) {
  Mat3 m = HeliTurn(yaw);
  at[0] = x, at[1] = y, at[2] = z;
  const auto rot = LadderTurns();
  for (size_t b = 0; b < 6; ++b) {
    for (size_t k = 0; k < 3; ++k) at[k] += kRung[b][0] * m[k] + kRung[b][1] * m[3 + k] + kRung[b][2] * m[6 + k];
    m = rot[b] * m;
  }
}

// GmHeliAtariCheck (0x241180): what it has hit, only while he hangs (12001). at: where the sparks fly.
// (Its other case, off by himself after 1201 updates, never comes up: 0x2411bc takes 360 off the timer first [C asm])
const char* HeliHits(float* at) {
  const Mat3 m = HeliTurn(kPi);
  constexpr float lo[3] = {-34.5f, -20.6f, -25.1f}, hi[3] = {28.9f, 13.9f, 25.1f};  // (HMD 2000)
  for (const auto& l : kLamps) {
    const float d[3] = {l[0] - g_heli.x, l[1] - g_heli.y, l[2] - g_heli.z};
    float sum = 0;
    for (size_t k = 0; k < 3; ++k) {
      const float a = d[0] * m[3 * k] + d[1] * m[3 * k + 1] + d[2] * m[3 * k + 2], out = a - std::clamp(a, lo[k], hi[k]);
      sum += out * out;
    }
    if (sum < 15.0f * 15.0f) {
      std::copy(l, l + 3, at);
      return "a street lamp";
    }
  }
  at[0] = g_heli.x, at[1] = g_heli.y, at[2] = g_heli.z;
  if (g_heli.z < -495.0f) return at[2] = -495.0f, "the houses";
  if (g_heli.z < -468.0f && (g_heli.x >= 306.5f || g_heli.x <= 66.5f)) {
    if (g_heli.z < -478.0f) at[0] = g_heli.x <= 66.5f ? 66.5f : 306.5f;
    else at[2] = -468.0f;
    return "the houses' corner";
  }
  return nullptr;
}

// GmHeli::DrawPropeller / SetRideModelPosition [C asm]: what it draws beside itself. The tail lamp 1110 goes up and down in 60
// updates. On the ground (kind "helimark"): the dust 1116 under it while it is less than 100 up; the green mark 1111 under the
// man on its ladder while it is higher, on a taxi's bonnet or roof when one is there, 3 degrees round an update; the red mark 1112
// from him to his opponent, 2 an update along each axis, once he hangs (12001).
struct HeliMarks {
  int out = 7;  // (1 dust, 2 green, 4 red; at first all, so that what a last match left goes down)
  float turn = 0, red[3] = {};
};
HeliMarks g_marks;
const AtMatchStart g_fresh_marks([] { g_marks = {}; });

void UpdateHeliMarks(PPCContext& ctx, uint8_t* base, const Prop& h, float x, float y, float z) {
  const int c = Cur().heli_t % 60;
  if (const int lamp = RecOfModel(h, 1110); lamp >= 0) FadeRec(ctx, base, lamp, c < 30 ? float(c) / 30.0f : c < 50 ? 1.0f : float(60 - c) / 10.0f);
  const Prop* q = FindKind("helimark");
  if (!q) return;
  const int green = RecOfModel(*q, 1111), red = RecOfModel(*q, 1112), dust = RecOfModel(*q, 1116);
  const uint32_t f = g_heli.rider;
  int out = 0;
  if (y > -100.0f && dust >= 0) {
    MoveRec(ctx, base, dust, x, 0, z);
    FadeRec(ctx, base, dust, std::clamp((1.0f - (-y - 60.0f) / 40.0f) / 3.0f, 0.0f, 0.99f));
    out |= 1;
  }
  if (f && y <= -100.0f && green >= 0) {
    const float mx = RdF(base + f + 288), mz = RdF(base + f + 296);
    float top = 0;
    for (const auto& [k, t] : g_taxis) {
      float px, pz, ux, uz, len;
      if (k >= Cur().props.size() || t.wait > 0 || t.exploded || !TaxiPlace(Cur().props[k], t, &px, &pz, &ux, &uz, &len)) continue;
      const TaxiKind& own = kTaxis[t.kind];
      const float ahead = (mx - px) * ux + (mz - pz) * uz, side = std::fabs(-(mx - px) * uz + (mz - pz) * ux);
      if (side > own.z || ahead < own.x0 || ahead > own.x1) continue;
      top = ahead > own.roof0 && ahead < own.roof1 ? own.roof : kBonnet;
      break;
    }
    g_marks.turn = std::remainder(g_marks.turn + 3.0f * kPi / 180.0f, 2.0f * kPi);
    MoveRec(ctx, base, green, mx, top, mz, 0, g_marks.turn, 0);
    out |= 2;
  }
  if (f) {
    const uint32_t o = Rd32(base + f + 212) == RoomKey(12001) ? OpponentOf(base, f) : 0;
    const uint32_t body = o ? Rd32(base + o + 304) : 0;
    if (!body)
      for (uint32_t k = 0; k < 3; ++k) g_marks.red[k] = RdF(base + f + 288 + 4 * k);
    else if (red >= 0) {
      for (uint32_t k = 0; k < 3; ++k) g_marks.red[k] += std::clamp(RdF(base + body + 4 * k) - g_marks.red[k], -2.0f, 2.0f);
      MoveRec(ctx, base, red, g_marks.red[0], g_marks.red[1], g_marks.red[2]);
      out |= 4;
    }
  }
  if (g_marks.out & ~out & 1) Park(ctx, base, dust);
  if (g_marks.out & ~out & 2) Park(ctx, base, green);
  if (g_marks.out & ~out & 4) Park(ctx, base, red);
  if (out != g_marks.out)
    UpdateLogNote(fmt::format("heli marks:{}{}{} ({:.0f} up)", out & 1 ? " dust" : "", out & 2 ? " green" : "", out & 4 ? " red" : "", -y));
  g_marks.out = out;
}

void UpdateHeli(PPCContext& ctx, uint8_t* base) {
  Prop* h = FindKind("heli");
  if (!h || Cur().heli.empty() || Cur().set_up_frames < 30) return;
  ++Cur().heli_t;
  Heli& g = g_heli;
  if (g.free == 2 && g.hold > 0) --g.hold;
  else if (g.free == 2) {  // (HCTP: 198 updates from where it is to its path's point; [L] at one speed)
    const float u = float(++g.back) / float(kHeliBackIn);
    g.x = g.from[0] + (kHeliBack[0] - g.from[0]) * u, g.y = g.from[1] + (kHeliBack[1] - g.from[1]) * u;
    g.z = g.from[2] + (kHeliBack[2] - g.from[2]) * u;
    if (g.back >= kHeliBackIn) g.free = 0, Cur().heli_t = 2 * kHeliBackAt;
  }
  if (const uint32_t f = g.rider) {
    ++g.t;
    const auto hangs = [&] {
      const uint32_t m = Rd32(base + f + 212);
      return (m == RoomKey(12000) || m == RoomKey(12001) || m == RoomKey(12020)) && OurAct(base, f);
    };
    // (12000's own end jumps to 12001 - the game's start, not ours: b6_heli33_ride u 805, then he was let go and hung
    // on the street for good. Taken as ours, held)
    if (Rd32(base + f + 212) == RoomKey(12001) && !OurAct(base, f)) Adopt(base, f, End::Hold, "hangs from the helicopter (12000's own end)");
    float at[3];
    const uint32_t pressed = Pressed(base, f);
    if (Slot(base, f) < 0) {
      g.rider = 0, g.free = 2, g.back = 0;
    } else if (!hangs()) {
      // (HCTP: whatever took him, he falls: 12503. A scene of the game's own is left alone)
      if (State(Slot(base, f)).pose == Pose::Entrance) HeliLoses(base, 0, "a scene has him");
      else HeliDrop(ctx, base, 12503, 111, "he is knocked off the helicopter");
    } else {
      const bool ready = Rd32(base + f + 212) == RoomKey(12001);
      // (it climbs 0.3 an update and 0.6 of that again until it is there)
      g.y = g.y > kHeliUp ? std::max(kHeliUp, g.y - kHeliRise * 1.6f) : std::min(kHeliUp, g.y + kHeliRise);
      if (const char* hit = ready ? HeliHits(at) : nullptr) {
        for (const int row : {23, 24}) FxRow(ctx, base, row, at[0], at[2], at, 10);
        UpdateLogNote(fmt::format("heli: it hits {} at ({:.1f}, {:.1f}, {:.1f})", hit, at[0], at[1], at[2]));
        HeliDrop(ctx, base, 12503, 111, "the helicopter hits something, he falls off");
      } else if (ready && (pressed & kButtonY)) {
        HeliDrop(ctx, base, 12502, 110, "he drops off the helicopter");
      } else if (ready && (pressed & kButtonA)) {
        HeliDrop(ctx, base, 12503, 111, "he lets go of the helicopter");
      } else if (float hips[3]; ready && (pressed & kButtonX) && HipsOf(base, f, hips) &&
                                DiveOff(ctx, base, f, hips[0], hips[1] + 9.0f, hips[2], "the helicopter")) {
        if (const int slot = Slot(base, f); slot >= 0) g_off_heli[slot] = f;
        HeliLoses(base, 0, "a dive");
      } else {
        // (GmHeliControll 0x23f7d0: each axis for itself, half as fast up and down the picture)
        const int stick = ready ? WorldStick(base, f) : -1;
        const float a = float(stick) * 0.785398f, sx = stick >= 0 && stick < 8 ? -same::sin(a) : 0.0f, sz = stick >= 0 && stick < 8 ? -same::cos(a) : 0.0f;
        const auto steer = [](float& v, float way, float top) {
          if (std::fabs(way) > 0.3f) v = std::clamp(v + (way > 0.0f ? kHeliGain : -kHeliGain), -top, top);
          else v = v > 0.0f ? std::max(0.0f, v - kHeliLoss) : std::min(0.0f, v + kHeliLoss);
        };
        steer(g.vx, sx, kHeliTop), steer(g.vz, sz, kHeliTop / 2.0f);
        g.x = std::clamp(g.x + g.vx, kHeliX0, kHeliX1), g.z = std::clamp(g.z + g.vz, kHeliZ0, kHeliZ1);
        if (g.x - kHeliX0 < 80.0f) g.vx = std::max(g.vx, -std::max((g.x - kHeliX0) / 20.0f, 0.5f));
        if (kHeliX1 - g.x < 80.0f) g.vx = std::min(g.vx, std::max((kHeliX1 - g.x) / 20.0f, 0.5f));
        if (Rd32(base + f + 212) == RoomKey(12000) ? g.t >= Ticks(Frames(RoomKey(12000), 40)) : ready && RdF(base + f + 24) >= LastTick(Frames(RoomKey(12001), 60)))
          StartAct(ctx, base, f, {.key = RoomKey(12001), .end = End::Hold, .coll = Coll::Pass}, "hangs from the helicopter");
      }
    }
  }
  float x, y, z, yaw;
  if (!HeliPos(&x, &y, &z, &yaw)) return;
  // (GmHeliGlide 0x23fdd0: it leans the way it flies, 3.5 degrees a unit of speed, 0.01 rad an update; the ladder swings by where
  // it is; and with a man on it it goes up and down by 3 in 120 updates)
  constexpr float kLean = 3.5f * kPi / 180.0f;
  g.rx += std::clamp(kLean * g.vz - g.rx, -0.01f, 0.01f), g.rz += std::clamp(kLean * g.vx - g.rz, -0.01f, 0.01f);
  g.px.Update(-x), g.pz.Update(-z);
  if (g.rider) y += 3.0f * same::sin(kPi * float((3 * (g.t + 340)) % 360 - 180) / 180.0f);
  // (in its path's last part HCTP draws its body only once, added to the picture at 0.3 [C 0x23e990, 0x23ed24]; ours: the body among
  // the helimark's models in its place. A set before 2.3.0's last has none: solid as before. Ridden or flying back: solid [G])
  const Prop* const marks = FindKind("helimark");
  const int body = RecOfModel(*h, 1114), faint = marks ? RecOfModel(*marks, 1114) : -1;
  const bool last = faint >= 0 && !g.free && std::fmod(float(Cur().heli_t) / 2.0f, std::max(1.0f, Cur().heli.back()[0])) >= kHeliFaint;
  if (faint >= 0 && g.faint != int(last)) {
    Park(ctx, base, last ? body : faint);
    UpdateLogNote(last ? "heli: its path's last part, faint" : "heli: solid");
    g.faint = last;
  }
  for (int rec : h->recs) {
    if (rec == body) {
      if (last) rec = faint;
      BendRec(ctx, base, rec, LadderTurns());
    }
    MoveRec(ctx, base, rec, x, y, z, g.rx, -yaw, g.rz);  // (drawn at minus its line's yaw, as every prop: re_effects.md 7.4)
    if (last && rec == faint) FadeRec(ctx, base, rec, 0.3f);
  }
  UpdateHeliMarks(ctx, base, *h, x, y, z);
  // (its rotor, a loop where it flies - HCTP's 159 is class code, no act carries it: hctp-audio)
  if (g.se < 0) g.se = PlaySe(base, 159, 0, x, y, z, true);
  else SeMove(base, g.se, x, y, z);
  const uint32_t f = g.rider;
  if (!f) return;
  // (GmCharSync 0x240060: at the ladder's end. Grabbing (12000) he comes to it by 0.1 an update; taking
  // another man's place (12020) by 1 an axis; hanging, 4 behind it and turned with it)
  float at[3];
  LadderEnd(x, y, z, yaw, at);
  const uint32_t m = Rd32(base + f + 212);
  const auto toward = [&](uint32_t o, float to, float by) { const float is = RdF(base + f + o); return is + std::clamp(to - is, -by, by); };
  if (m == RoomKey(12000)) {
    PlaceFighter(base, f, g.t <= 1 ? RdF(base + f + 288) : toward(288, at[0], 0.1f), at[1], g.t <= 1 ? z : toward(296, at[2], 0.1f), FighterYaw(yaw));
  } else if (m == RoomKey(12020)) {
    const float px = toward(288, at[0], 1.0f), py = toward(292, at[1], 1.0f), pz = toward(296, at[2], 1.0f);
    PlaceFighter(base, f, px, py, pz, FighterYaw(yaw));
    if ((px - at[0]) * (px - at[0]) + (py - at[1]) * (py - at[1]) + (pz - at[2]) * (pz - at[2]) < 6.0f)
      StartAct(ctx, base, f, {.key = RoomKey(12001), .end = End::Hold, .coll = Coll::Pass}, "hangs from the helicopter");
  } else {
    PlaceFighter(base, f, at[0], at[1], at[2] - 4.0f, FighterYaw(yaw));
    constexpr float kAll = 1.21875f;  // (what the six rungs turn together)
    WrF(base + f + 272, -g.pz.angle * kAll), WrF(base + f + 280, -g.px.angle * kAll * 1.1f);
  }
  if (g.t % 30 == 0)
    UpdateLogNote(fmt::format("heli: rider at ({:.1f}, {:.1f}, {:.1f}), heli at ({:.1f}, {:.1f}, {:.1f}), speed ({:.2f} {:.2f}), lean ({:.2f} {:.2f}), ladder "
                              "({:.2f} {:.2f}), act {}", RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296), x, y, z, g.vx, g.vz, g.rx, g.rz,
                              g.px.angle, g.pz.angle, m & 0x7FFF));
}

// HCTP's 12020 (GmCharSync 0x2404b0): a man in his jump off a pole, higher than 70 and within 20 of the one who hangs, takes his place.
bool TakesHeli(PPCContext& ctx, uint8_t* base, uint32_t f, const float* hips) {
  const uint32_t o = g_heli.rider;
  float his[3];
  if (!o || o == f || Rd32(base + o + 212) != RoomKey(12001) || hips[1] >= -70.0f || !HipsOf(base, o, his)) return false;
  if (same::hypot(hips[0] - his[0], hips[2] - his[2]) >= 20.0f) return false;
  const bool key = HasKey(ctx, base, RoomKey(12020), 111, 0);
  const float p[3] = {RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296)};
  const Heli was = g_heli;
  HeliDrop(ctx, base, 12503, 111, "another man takes his place on the helicopter");
  if (!StartAct(ctx, base, f, {.key = RoomKey(key ? 12020 : 12001), .x = key ? 111u : 0u, .end = End::Hold, .coll = Coll::Pass}, "takes his place on the helicopter"))
    return false;
  g_heli.free = 1, g_heli.rider = f, g_heli.t = 0, g_heli.hold = 0;
  g_heli.rx = was.rx, g_heli.rz = was.rz;
  PlaceFighter(base, f, p[0], p[1], p[2], FighterYaw(kPi));
  return true;
}

void UpdateRoom33(PPCContext& ctx, uint8_t* base) {
  UpdateTraffic(ctx, base);
  UpdatePoles(ctx, base);
}

void SetPoles() {
  for (PoleJump& j : g_pole_jumps) j = {};
  for (uint32_t& f : g_off_heli) f = 0;
  g_blasts.clear(), g_tyres = 0, g_marks = {};
  g_poles.clear();
  for (const auto& q : Cur().poles) g_poles.push_back({q[0], 0.0f, q[2]});
}

}  // namespace svr2011::hctp
