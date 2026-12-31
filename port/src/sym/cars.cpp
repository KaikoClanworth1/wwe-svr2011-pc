// SYM's cars that nobody drives: the three parked in Parking (H 1.8) and the traffic of Plaza and Times Square (H 1.4).
// (Written, not built.)
#include "sym/sym.h"

namespace svr2011::sym {

namespace {

// -- Parked cars: a man hurt while he lies on one dents it, the next one breaks nothing more, only shakes it.

// (a man's four health words, added up; below what it was at the last update: he was hurt)
int Health(uint8_t* base, uint32_t f) {
  const uint32_t s = Rd32(base + f + 2572);
  if (s < 0x10000u || s >= 0xF0000000u) return 0;
  int sum = 0;
  for (uint32_t k = 56; k < 64; k += 2) sum += int16_t(base[s + k] << 8 | base[s + k + 1]);
  return sum;
}
struct Was { uint32_t f = 0; int health = 0; };
Was g_was[8];

bool HurtNow(uint8_t* base, int i) {
  const uint32_t f = Man(base, i);
  const int now = f ? Health(base, f) : 0;
  const bool hurt = f && g_was[i].f == f && now < g_was[i].health;
  g_was[i] = {f, now};
  return hurt;
}

void Parked(PPCContext& ctx, uint8_t* base, Gim& g, const bool (&hurt)[8], const bool (&fell)[8]) {
  const auto play = [&](int part) {
    const auto& keys = Here().car_keys;
    const auto it = keys.find((g.type - 100) * 10 + part);
    Motion(ctx, base, g, it == keys.end() ? 0 : it->second, part);
  };
  // (its first motion over: the broken model, on its own rest)
  if (g.state == 1 && g.mt > g.motion) {
    ShowModelOf(ctx, base, g, g.type + 1010);
    play(2);
    g.state = 2;
    Say(fmt::format("{} stands there broken", g.name));
  }
  const Area* body = g.Shape(2000 + g.type);
  if (!body || g.cool > 0 || g.state == 1) return;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    float c[3];
    if (!f || (!hurt[i] && !fell[i]) || !HipsOf(base, f, c)) continue;
    const Pose pose = State(i).pose;
    // (SYM: down, or in the hands of a man who throws him - and more than 3.9 above the ground. Down is who a fire threw on it, too)
    if (!fell[i] && !Lying(pose) && pose != Pose::PairDriven && !KnockedDown(State(i))) continue;
    if (c[1] > -3.9f || !body->Has(c[0], c[2], 2.0f) || c[1] < body->y0 - 12.0f) continue;
    const bool first = g.state == 0;
    g.mark = true, g.cool = 60;
    play(first ? 1 : 3);
    if (first) g.state = 1;
    Switch(ctx, base, 160 + g.type, true, "a man on the car");  // (100 -> 260 ... 103 -> 263: glass and smoke)
    Say(fmt::format("fighter {} hurt on {} ({}): {}", i, g.name, fell[i] ? "thrown by fire" : PoseName(pose), first ? "a dent" : "it shakes"));
    return;
  }
}

// -- Traffic: from its place to the marker p2, then again as one of up to three cars. Brakes for a man or a weapon before it.

struct Look { int model, shadow, body, strip; };
Look LookOf(const Gim& g, int k) {
  switch (k) {
    case 1: return {g.P(6), g.F(0), g.h[0], g.h[1]};
    case 2: return {g.P(7), g.F(1), g.h[2], g.h[3]};
    default: return {g.model, g.h[4], g.P(0), g.P(1)};
  }
}

void PutCar(PPCContext& ctx, uint8_t* base, Gim& g, bool show) {
  const Look l = LookOf(g, g.count);
  const auto wanted = [&](int model) { return show && (model == l.model || model == l.shadow); };
  const auto put = [&](int k, bool on, float storey) {
    const Prop& p = Cur().props[size_t(k)];
    for (int rec : p.recs) {
      if (g.motion != (on ? 1 : 0) || g.state == 1) ShowRec(ctx, base, rec, on);
      if (on) MoveRec(ctx, base, rec, g.x + g.px * g.at, g.y - storey, g.z + g.pz * g.at, 0, p.Drawn(), 0);
    }
  };
  for (const auto& [model, k] : g.later) put(k, wanted(model), 0);
  // (a lane's beams, or its bodies, in one object: moved up until the wanted one is on the road, the ones above it stand in the sky)
  for (const Gim::Stack& s : g.stacks) {
    if (s.k < 0) continue;
    const auto it = std::find_if(s.storeys.begin(), s.storeys.end(), [&](const auto& m) { return wanted(m.first); });
    put(s.k, it != s.storeys.end(), it != s.storeys.end() ? it->second : 0);
  }
}

// (scene: the winner's. It brakes for whoever is before it, but pushes nobody and draws no random number: the next car is the next in turn, as fast as the last)
void Traffic(PPCContext& ctx, uint8_t* base, Gim& g, bool scene = false) {
  const Gim* end = nullptr;
  for (const Gim& m : Here().gims)
    if (m.type == 41 && m.id == g.P(2)) end = &m;
  if (!end || (g.later.empty() && g.stacks.empty())) return;
  const float dx = end->x - g.x, dz = end->z - g.z, way = std::max(1.0f, same::hypot(dx, dz));
  if (g.state == 0) {  // (a new one)
    int looks = 1;
    while (looks < 3 && LookOf(g, looks).model > 0) ++looks;
    g.count = (scene ? g.count + 1 : int(RoomRand())) % looks;
    g.px = dx / way, g.pz = dz / way, g.at = 0, g.t = g.P(3);
    g.move = {0.05f, scene ? g.move.top : g.p[4] + (g.p[5] - g.p[4]) * float(RoomRand() % 101) / 100.0f, 15, 0};
    g.state = 1;
    if (g_log) Say(fmt::format("{} sets off: car {}, {:.2f} an update", g.name, LookOf(g, g.count).model, g.move.top));
  }
  if (g.t > 0) {
    --g.t;
    return;
  }
  const Look l = LookOf(g, g.count);
  // (the shapes of the record stand at its place: they go along)
  const Area *body = g.Shape(l.body), *strip = g.Shape(l.strip);
  const float mx = g.px * g.at, mz = g.pz * g.at;
  bool go = true;
  if (strip) {
    const Area s = strip->Moved(mx, 0, mz);
    go = !AnyoneIn(base, s) && !WeaponIn(base, s);
  }
  if (go != (g.mark == false)) {
    g.mark = !go;
    Say(fmt::format("{} {} at {:.0f} of {:.0f}", g.name, go ? "drives on" : "brakes", g.at, way));
  }
  g.at += g.move.Step(g.at, way, go);
  PutCar(ctx, base, g, true);
  g.state = 2, g.motion = 1;
  // (one line a touch, always: in the user's Times Square of 24 Dec nothing tells whether anybody ever touched one)
  const int met = body && !scene ? PushOut(base, body->Moved(g.px * g.at, 0, g.pz * g.at), 0, g.name.c_str()) : 0;
  if (met && !g.held) Say(fmt::format("{} at {:.0f} is touched: {} pushed out of it", g.name, g.at, met));
  g.held = met > 0;
  if (way - g.at < 0.05f) {
    PutCar(ctx, base, g, false);
    g.state = 0, g.motion = 0;
  }
}

}  // namespace

void UpdateCars(PPCContext& ctx, uint8_t* base) {
  bool hurt[8], fell[8];
  for (int i = 0; i < 8; ++i) hurt[i] = HurtNow(base, i), fell[i] = FellNow(i);
  for (Gim& g : Here().gims) {
    if (g.type >= 100 && g.type <= 103) Parked(ctx, base, g, hurt, fell);
    if (g.type == 40) Traffic(ctx, base, g);
  }
}

void SceneTraffic(PPCContext& ctx, uint8_t* base) {
  for (Gim& g : Here().gims)
    if (g.type == 40) Traffic(ctx, base, g, true);
}

void ForgetCars() { std::fill(std::begin(g_was), std::end(g_was), Was{}); }

void SumCars(const uint8_t* base, Sum& men) {
  for (const Was& w : g_was) men.All(Who(base, w.f), w.health);
}

}  // namespace svr2011::sym
