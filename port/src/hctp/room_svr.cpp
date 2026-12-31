// The first SmackDown vs. Raw's rooms 25 / 26 (its backstage and parking lot) played as HCTP-style rooms.
#include "hctp/hctp.h"

namespace svr2011::hctp {

// -- The first SmackDown vs. Raw's parking lot (room 26). From its code (classes GCAA car 156, GCAO part 157, zone 152):
// a car's parts are tags first..first + n - 1, its index in param 5. Wrestler acts 12000 + n are in the bank as 13000 + n.
// Driven into a car (index): 0 / 3 / 8 he reacts (12100), 0 only the first time, with acts 16 / 28; 2 and 4 his opponent
// slams him into it (12112 + the window breaking at frame 30; 12127, acts 40). A grapple on someone in a zone (code):
// 0 (car 0 already dented, victim down) 12115, acts 19; 5 (victim down) 12125, acts 34; 7 12120, acts 25; 13 the limo
// window 12130, acts 47, the glass breaking at frame 70, then 12131, acts 52; 11 the fence, 12101. Those fighters' places
// are the object's, the act's root does the rest. Not here yet: the sparks (particles 153) and the sounds.
const char* const g_svr_spot = std::getenv("SVR2011_TEST_SVR_SPOT");  // (t<car index> / g<zone code>: fired by the test)
uint32_t SvrAct(int id) { return kSvrAct + uint32_t(id - 12000); }
uint32_t g_svr_victim = 0;
const AtMatchStart g_fresh_victim([] { g_svr_victim = 0; });

Prop* SvrTag(int hid) {
  for (Prop& p : Cur().props)
    if (p.hid == hid) return &p;
  return nullptr;
}

Prop* SvrCar(int index) {
  for (Prop& p : Cur().props)
    if (p.kind == "svrcar" && int(Param(p, 5)) == index) return &p;
  return nullptr;
}

void SvrPlay(PPCContext& ctx, uint8_t* base, std::initializer_list<int> tags, int act) {
  for (int hid : tags) {
    if (Prop* q = SvrTag(hid); q && !q->models.empty()) PlayModel(ctx, base, *q, q->models[0], ObjAct() + uint32_t(act));
    ++act;
  }
}

// Under the floor or back (a part hidden with the game's own flag isn't drawn again while no key plays on it).
void SvrShow(PPCContext& ctx, uint8_t* base, int hid, bool show) {
  if (Prop* q = SvrTag(hid); q && !q->recs.empty()) MoveRec(ctx, base, q->recs[0], q->x, show ? q->y : 1000.0f, q->z, 0, q->ry, 0);
}

// A paired act of the first SvR's rooms: the attacker back on his feet at its end, the victim on the floor (the dumpster's
// 12102 is held: UpdateRoom26 goes on with 12103 / 12104 at its frame 51).
bool SvrPair(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t v, int act, Coll coll) {
  const bool held = act == 12102;
  if (!StartPair(ctx, base, att, v, {.key = SvrAct(act), .coll = coll}, held ? End::Hold : End::Feet,
                 held ? End::Hold : End::FloorUp, "an SvR room spot"))
    return false;
  g_svr_victim = v;
  return true;
}

void SvrSync(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t v, int act, const Prop& at, float turn, float ax = 0, float az = 0) {
  if (!SvrPair(ctx, base, att, v, act, Coll::Pass)) return;
  PlaceFighter(base, att, at.x + ax, at.y, at.z + az, FighterYaw(at.ry, turn));
  PlaceFighter(base, v, at.x + ax, at.y, at.z + az, FighterYaw(at.ry, turn));
}


// Wrestler v (the one driven in) into car c. -> it did something
bool SvrTouch(PPCContext& ctx, uint8_t* base, Prop& c, uint32_t v, int i) {
  const int index = int(Param(c, 5));
  float d2 = 0;
  const uint32_t att = Nearest(base, v, &d2);
  const bool partner = att && d2 < 80.0f * 80.0f;
  if (index == 0 && !(c.bits & 1)) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
    SvrPlay(ctx, base, {617, 618, 619}, 16);
    c.bits |= 1;
  } else if (index == 3) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
    SvrPlay(ctx, base, {605, 606, 607}, 28);
  } else if (index == 8) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
  } else if (index == 2 && partner) {
    if (Prop* first = SvrTag(620)) SvrSync(ctx, base, att, v, 12112, *first, -kHalfPi);
    c.state = 1;
  } else if (index == 4 && partner) {
    if (!SvrPair(ctx, base, att, v, 12127, Coll::Normal)) return false;
    const float x = RdF(base + v + 288), y = RdF(base + v + 292), z = RdF(base + v + 296);
    PlaceFighter(base, att, x, y, z, RdF(base + v + 276));
    SvrPlay(ctx, base, {614, 615, 616}, 40);
  } else {
    return false;
  }
  c.cooldown = 2 * 120;
  REXLOG_INFO("hctp: fighter {} is driven into SvR car {} (motion {})", i, index, Rd32(base + v + 212));
  return true;
}

// A grapple by att on v, who is in zone code.
bool SvrGrapple(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t v, int code, int i) {
  bool done = true;
  if (code == 0) {
    Prop* c = SvrCar(0);
    Prop* at = SvrTag(617);
    if (!c || !at || !(c->bits & 1) || c->cooldown > 0) return false;
    SvrSync(ctx, base, att, v, 12115, *at, -kHalfPi);
    // (the car's acts 19-21 are not played: they turn its root a quarter and the original's update turns the parts back -
    // doing that here, either way round, still left the car sideways. Open.)
    c->cooldown = 2 * 120;
  } else if (code == 5) {
    Prop* c = SvrCar(5);
    Prop* at = SvrTag(611);
    if (!c || !at || c->cooldown > 0) return false;
    SvrSync(ctx, base, att, v, 12125, *at, 0.0f);
    SvrPlay(ctx, base, {611, 612, 613}, 34);
    c->cooldown = 2 * 120;
  } else if (code == 7 || code == 13) {
    Prop* c = SvrCar(7);
    Prop* at = SvrTag(624);
    if (!c || !at || c->cooldown > 0) return false;
    if (code == 7) {
      SvrSync(ctx, base, att, v, 12120, *at, kPi, -28.0f, 21.3f);
      SvrPlay(ctx, base, {624, 625, 626}, 25);
    } else if (c->bits & 1) {  // (the window already gone)
      SvrSync(ctx, base, att, v, 12131, *at, kPi, -28.0f, 21.3f);
      SvrPlay(ctx, base, {624, 625, 626}, 52);
    } else {
      SvrSync(ctx, base, att, v, 12130, *at, kPi, -28.0f, 21.3f);
      SvrPlay(ctx, base, {624, 625, 626, 603, 604}, 47);
      c->state = 2;
    }
    c->cooldown = 2 * 120;
  } else if (code == 11) {
    const float x = 125.0f - 68.0f, z = RdF(base + att + 296), y = RdF(base + att + 292);
    if (!SvrPair(ctx, base, att, v, 12101, Coll::Pass)) return false;
    PlaceFighter(base, att, x, y, z, -kHalfPi);
    PlaceFighter(base, v, x, y, z, kHalfPi);
  } else {
    done = false;
  }
  if (done) REXLOG_INFO("hctp: fighter {} starts SvR spot {}", i, code);
  return done;
}

// -- Its backstage (room 25; object tag param 3 is its code, param 2 the shape it is driven into). Driven in: 0 / 13 the
// fireworks burn him (12132); 1 the light stand: 12100, the lights swing (act 25); 3 the coffee urn (12106); 4 the shutter
// rises (act 18); 6 the power board (12121); 7 the vending machine: 12100, a can drops (act 13); 8 the amp or the TV: 12100,
// its act; 14 the interview set: 12100 and act 21, then 12133 and act 22. A grapple on someone in a zone (code): 0 12078,
// 1 (shutter up) thrown under it (12111, act 19); 2 / 4 / 5 (victim down) onto a food table (12108); 3 (victim down) the
// dumpster (12102, act 14, then 12104 / 12103, acts 16 / 15). Times: the original counts its acts' frames double.
bool Svr25Touch(PPCContext& ctx, uint8_t* base, Prop& q, uint32_t v, int i) {
  const int code = int(Param(q, 3));
  if (code == 0 || code == 13) {
    StartAct(ctx, base, v, {.key = SvrAct(12132)}, "an SvR room object");
  } else if (code == 1) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
    SvrPlay(ctx, base, {532}, 25);
    SvrPlay(ctx, base, {533}, 25);
  } else if (code == 3) {
    StartAct(ctx, base, v, {.key = SvrAct(12106)}, "an SvR room object");
  } else if (code == 4 && !(q.bits & 1)) {
    SvrPlay(ctx, base, {504}, 18);
    q.bits |= 1;
  } else if (code == 6) {
    StartAct(ctx, base, v, {.key = SvrAct(12121)}, "an SvR room object");
  } else if (code == 7) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
    SvrPlay(ctx, base, {503}, 13);
  } else if (code == 8) {
    StartAct(ctx, base, v, {.key = SvrAct(12100)}, "an SvR room object");
    SvrPlay(ctx, base, {q.hid}, int(Param(q, 1)));
  } else if (code == 14) {
    StartAct(ctx, base, v, {.key = SvrAct((q.bits & 1) ? 12133 : 12100)}, "an SvR room object");
    SvrPlay(ctx, base, {529}, (q.bits & 1) ? 22 : 21);
    q.bits |= 1;
  } else {
    return false;
  }
  q.cooldown = 2 * 120;
  REXLOG_INFO("hctp: fighter {} is driven into SvR object {} code {}", i, q.hid, code);
  return true;
}

void Svr25Pair(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t v, int act, float x, float y, float z, float ya, float yv) {
  if (!SvrPair(ctx, base, att, v, act, Coll::Pass)) return;
  PlaceFighter(base, att, x, y, z, ya);
  PlaceFighter(base, v, x, y, z, yv);
}

bool Svr25Grapple(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t v, int code, int i) {
  if (code == 0) {
    Svr25Pair(ctx, base, att, v, 12078, RdF(base + att + 288), 0.0f, -427.0f, -kPi, 0.0f);
  } else if (code == 1) {
    Prop* sh = SvrTag(504);
    if (!sh || !(sh->bits & 1)) return false;
    Svr25Pair(ctx, base, att, v, 12111, sh->x, sh->y, sh->z, 0.0f, 0.0f);
    SvrPlay(ctx, base, {504}, 19);
  } else if (code == 2 || code == 4 || code == 5) {
    Svr25Pair(ctx, base, att, v, 12108, code == 2 ? 229.0f : code == 4 ? 239.0f : 247.0f, 0.0f, -427.0f, 0.0f, 0.0f);
  } else if (code == 3) {
    Prop* d = SvrTag(508);
    if (!d || d->state) return false;
    Svr25Pair(ctx, base, att, v, 12102, d->x, d->y, d->z, FighterYaw(d->ry), FighterYaw(d->ry));
    SvrPlay(ctx, base, {508}, 14);
    d->state = 1;
  } else {
    return false;
  }
  REXLOG_INFO("hctp: fighter {} starts SvR spot {}", i, code);
  return true;
}

void Room26Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x, float y,
                   float z, bool grapple) {
  const bool whipped = Whipped(st.pose);
  for (Prop& q : Cur().props)
    if (HctpRoom() == 25 && whipped && q.kind == "svrobj" && q.cooldown <= 0 && InShape(q, int(Param(q, 2)), x, y, z, 5.0f))
      if (Svr25Touch(ctx, base, q, f, i)) break;
  for (Prop& c : Cur().props) {
    if (c.kind != "svrcar" || c.cooldown > 0) continue;
    const int index = int(Param(c, 5));
    // (whipped: the original also takes a run - a strike that only brushes the car must not count)
    if (whipped && InShape(c, int(Param(c, 2)), x, y, z, 5.0f))
      if (SvrTouch(ctx, base, c, f, i)) break;
  }
  if (!grapple || !OnFeet(st.prev_pose)) return;
  float d2 = 0;
  const uint32_t v = Nearest(base, f, &d2);
  if (!v || d2 > 30.0f * 30.0f) return;
  const bool down = Lying(ReadState(base, v).pose);
  const float vx = RdF(base + v + 288), vy = RdF(base + v + 292), vz = RdF(base + v + 296);
  for (const Prop& q : Cur().props) {
    if (q.kind != "svrzone" || !InShape(q, int(Param(q, 2)), vx, vy, vz, 4.0f)) continue;
    const int code = int(Param(q, 3));
    if (HctpRoom() == 25) {
      if ((code >= 2 && code <= 5) != down) continue;
      if (Svr25Grapple(ctx, base, f, v, code, i)) return;
      continue;
    }
    if ((code == 0 || code == 5) != down) continue;
    if (SvrGrapple(ctx, base, f, v, code, i)) return;
  }
}

// The windows breaking part way through the wrestlers' acts, and the test switch.
void UpdateRoom26(PPCContext& ctx, uint8_t* base) {
  if (HctpRoom() != 26 && HctpRoom() != 25) return;
  Prop* dump = HctpRoom() == 25 ? SvrTag(508) : nullptr;
  Prop* wagon = SvrCar(2);
  Prop* limo = SvrCar(7);
  if (wagon || limo || dump)
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f) continue;
      const uint32_t m = Rd32(base + f + 212);
      const float t = RdF(base + f + 24);
      // (these acts have no jump at their end: back on his feet, or down if it was done to him)
      if (dump && dump->state == 1 && m == SvrAct(12102) && f != g_svr_victim && t >= 51.0f && g_svr_victim) {
        const int next = (dump->bits & 1) ? 12103 : 12104;
        Svr25Pair(ctx, base, f, g_svr_victim, next, dump->x, dump->y, dump->z, FighterYaw(dump->ry), FighterYaw(dump->ry));
        SvrPlay(ctx, base, {508}, next == 12103 ? 15 : 16);
        dump->bits ^= 1, dump->state = 2;
        continue;
      }
      if (dump && dump->state == 2 && (m == SvrAct(12103) || m == SvrAct(12104)) && t >= LastTick(Frames(m, 60))) dump->state = 0;
      // (the acts' ends - on his feet, the victim on the floor - are the act player's)
      if (f == g_svr_victim && !OurAct(base, f)) g_svr_victim = 0;
      if (wagon && wagon->state == 1 && m == SvrAct(12112) && t >= 15.0f) {
        wagon->state = 2;
        SvrShow(ctx, base, 621, false);
        SvrShow(ctx, base, 622, true);
        REXLOG_INFO("hctp: the wagon's window breaks");
      }
      if (limo && limo->state == 2 && m == SvrAct(12130) && t >= 35.0f) {
        limo->state = 0, limo->bits |= 1;
        SvrShow(ctx, base, 603, false);
        SvrShow(ctx, base, 604, true);
        REXLOG_INFO("hctp: the limo's window breaks");
      }
    }
  if (!g_svr_spot || g_svr_spot[0] == '\0') return;
  // (the test: every 900 frames from frame 900, fires it from where the wrestlers stand)
  static int frames = 0;
  const uint32_t a = Rd32(base + kChars), b = Rd32(base + kChars + 4);
  if (!a || !b) return;
  if (frames % 30 == 0) {
    const auto where = [&](uint32_t f) {
      return fmt::format("m {} t {:.0f} at {:.1f} {:.1f} {:.1f} yaw {:.2f}", Rd32(base + f + 212), RdF(base + f + 24), RdF(base + f + 288),
                         RdF(base + f + 292), RdF(base + f + 296), RdF(base + f + 276));
    };
    REXLOG_INFO("hctp: spot test {}: [{}] [{}]", frames, where(a), where(b));
  }
  if (++frames % 900 != 0) return;
  const int n = std::atoi(g_svr_spot + 1);
  if (HctpRoom() == 25) {
    if (g_svr_spot[0] == 'g') {
      if (n == 1)
        if (Prop* sh = SvrTag(504)) sh->bits |= 1;
      Svr25Grapple(ctx, base, a, b, n, 0);
    } else
      for (Prop& q : Cur().props)
        if (q.kind == "svrobj" && int(Param(q, 3)) == n) {
          q.cooldown = 0;
          Svr25Touch(ctx, base, q, b, 1);
          break;
        }
    return;
  }
  if (g_svr_spot[0] == 'g') {
    if (Prop* c = SvrCar(n == 13 ? 7 : n); c && n == 0) c->bits |= 1;
    SvrGrapple(ctx, base, a, b, n, 0);
  } else if (Prop* c = SvrCar(n)) {
    c->cooldown = 0;
    SvrTouch(ctx, base, *c, b, 1);
  }
}

}  // namespace svr2011::hctp
