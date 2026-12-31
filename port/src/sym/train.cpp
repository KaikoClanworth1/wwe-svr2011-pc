// The Station's train (W 2.6, M 23; MyAction__13CTrainGimmick 0x2935b0): it rolls in, opens its doors, waits, shuts them, leaves; with
// a player aboard the match goes on in Times Square. Its places in hctp.txt are those at the stop, 'at' is how far it is from there.
// The way back in (gate 140) goes on it too: the men stand in the coming train, with a camera trip of its own.
#include "sym/sym.h"

#include "music.h"

namespace svr2011::sym {

namespace {

constexpr float kFrom = 470.752f, kTo = -690.0f, kAgain = -300.0f, kBrakes = 40.0f, kAheadFrom = 197.5f;  // (its z in SYM; port z is the other way)
constexpr int kWait = 600, kRollSound = 180;
constexpr int kTrainDoor = 900;  // (hctp/world.cpp offers it to nobody)
constexpr int kLeft = 60, kTrip = 15921, kTripDark = 658, kTripDarkFor = 54;  // (CGmMoveStage 0x29af10: its camera trip from update 60, 654 long)
constexpr int kTripIn = 15920, kTripInFor = 654, kShown = 360;  // (the way in: 654 updates too; the men are drawn from 360 on)
constexpr int kSongOver = 360;  // (the song fades over 60 and begins anew in Times Square)
constexpr int kDark = 60, kDarkFor = 32;  // [G] a room without the trip's lines: black at once
constexpr int kSeRoll = 188, kSeBrake = 189, kSeLeave = 191;

struct Train {
  size_t room = size_t(-1);
  int state = -1;  // 0 rolls in, 1 doors open, 3 waits, 4 doors shut, 5 leaves (SYM's numbers); -1 none here
  int t = 0, wait = 0, se = -1, se_no = 0, se_t = 0;  // (se_t: updates since it began)
  float at = kFrom;
  Mover move;
  bool braked = false;
  int rider = -1;     // the player it takes to Times Square
  float put = NAN;    // where its props were put last ('at')
  int clear = 0;         // (seen through: 0 not at all .. kClear)
  int ride_in = -1;   // updates of the way in, -1: nobody comes by it
  uint32_t in[8] = {};  // who is shut in, from the update it leaves until its doors open again
  uint32_t came[8] = {};  // who comes in by it, until they are drawn: only who made the trip, not the referee and who else waits at the ring
  int under[8] = {};    // updates each man has been under the platform
};
Train g_train;
// The weapons that ride along, by their place in the match's list (in a ring match it leaves past the ring's own, which stay). The audio thread may ask.
std::atomic<bool> g_load[72] = {};
void Unload() {
  for (auto& l : g_load) l = false;
}

// Who isn't drawn (SetDispFlag 0x29a070), and what he holds: the show word (+0) and the visible word (+16) of an object's two draw
// instances, +476 and +780 - the four 2011 clears for a weapon that is used up and for a man out of the picture [C asm sub_822228E0,
// sub_825BDFD8]. Written on every update, given back as they were.
constexpr uint32_t kDrawn[4] = {476, 492, 780, 796};
struct Unseen { uint32_t o; uint32_t was[4]; };
std::vector<Unseen> g_unseen;
void UnseeOne(uint8_t* base, uint32_t o) {
  if (std::none_of(g_unseen.begin(), g_unseen.end(), [&](const Unseen& u) { return u.o == o; })) {
    Unseen& u = g_unseen.emplace_back(Unseen{o, {}});
    for (int k = 0; k < 4; ++k) u.was[k] = Rd32(base + o + kDrawn[k]);
  }
  for (const uint32_t at : kDrawn) Wr32(base + o + at, 0);
}
void Unsee(uint8_t* base, uint32_t f) {
  const uint32_t held = Rd32(base + f + 1828), w = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
  for (const uint32_t o : {f, w})
    if (o) UnseeOne(base, o);
}
void SeeAgain(uint8_t* base) {
  if (g_unseen.empty()) return;
  for (const Unseen& u : g_unseen) {
    bool there = false;  // (still one of the match's men or weapons)
    for (uint32_t i = 0; i < 8; ++i) there |= Rd32(base + kChars + 4 * i) == u.o;
    for (uint32_t i = 0; i < 72; ++i) there |= Rd32(base + 0x82DE0220 + 4 * i) == u.o;
    for (int k = 0; k < 4 && there; ++k) Wr32(base + u.o + kDrawn[k], u.was[k]);
  }
  Say(fmt::format("{} men and things aboard are drawn again", g_unseen.size()));
  g_unseen.clear();
}

// (SYM z +470 is port z -470: the port's rooms are turned by 180 degrees)
float Way() { return -g_train.at; }

// OURS, not SYM's: the way of who and what is aboard, for the train at 'at'. In a ring match the track runs on past the room's line, along the
// ringside up to the stage, where a partner may wait: there they stop together with the car's front end kShort before the line, not drawn
// since update 60, and the train goes on alone. It hangs on the train's place only, so a man who comes back with the next one is in his old
// place in it. In a room's own match it is the train's way.
constexpr float kShort = 20.0f;
float RideWay(float at) {
  const auto& b = Here().train_boxes;
  return HctpRoomMatch() || b.size() < 7 ? -at : std::min(-at, svr2011::kAccessRoomLine - kShort - b[6].cz);
}
bool RideStops() { return RideWay(g_train.at) < Way(); }

void Loop(uint8_t* base, int se, const Prop* p) {
  if (g_train.se_no == se || !p) return;
  StopSe(g_train.se);
  g_train.se_no = se, g_train.se_t = 0;
  g_train.se = se ? PlaySe(base, se, 0, p->x, p->y, p->z + Way(), se == kSeRoll) : -1;
}

template <typename Fn>
void Recs(Fn fn) {
  for (const Prop& p : Cur().props)
    if (p.name.rfind("train_", 0) == 0) fn(p);
}

// Seen through while a man is inside and its doors are open (MyAction 0x2938a0, MyDraw 0x294840): its body, 200, is 208 then, and its roof
// 209 and both doors go down to 48 of 128, in 50 updates each way (+0x5e4). It stays as it is while the doors move; solid again as it leaves.
constexpr int kClear = 50;
bool Clear(const Prop& p) { return p.name == "train_208" || p.name == "train_209"; }
void Through(PPCContext& ctx, uint8_t* base, int clear, bool anew = false) {
  const bool on = clear > 0;
  if (on != (g_train.clear > 0) || anew) {
    Recs([&](const Prop& p) {
      if (Clear(p))
        for (int rec : p.recs) MoveRec(ctx, base, rec, p.x, p.y - (on ? kGone : 0.0f), p.z + Way(), 0, p.Drawn(), 0);
      if (!on && (p.name == "train_200" || p.name == "train_201" || p.name == "train_202"))
        for (int rec : p.recs) FadeRec(ctx, base, rec, 1.0f);
    });
    if (!anew) Say(on ? "the train is seen through: somebody is inside" : "the train is solid again");
  }
  g_train.clear = clear;
  if (!on) return;
  Recs([&](const Prop& p) {
    const bool body = p.name == "train_200", thin = p.name == "train_201" || p.name == "train_202" || p.name == "train_209";
    if (body || thin)
      for (int rec : p.recs) FadeRec(ctx, base, rec, body ? 0.0f : 1.0f - float(clear) / float(kClear) * (80.0f / 128.0f));
  });
}

// (only when it has moved: placing a prop stops its motion, so its doors stayed shut while it was put anew on every update)
void PutTrain(PPCContext& ctx, uint8_t* base) {
  if (g_train.put == g_train.at) return;
  g_train.put = g_train.at;
  Recs([&](const Prop& p) {
    // (a model shown later waits kGone under the floor: only a broken pane is brought up)
    bool up = false;
    if (p.kind == "symoff")
      up = g_train.clear > 0 && Clear(p);
    if (p.kind == "symoff" && !up)
      for (const TrainWindow& w : Here().train_windows) up |= w.broken && p.name.rfind(w.prop + "_m", 0) == 0;
    for (int rec : p.recs) MoveRec(ctx, base, rec, p.x, p.y - (up ? kGone : 0.0f), p.z + Way(), 0, p.Drawn(), 0);
  });
}

// Its floor to stand on: a train prop with triangles has them in the room's collision, right only while it stands.
void Floor(uint8_t* base, bool stands) {
  for (Prop& p : Cur().props) {
    if (p.name.rfind("train_", 0) != 0 || p.tris.empty()) continue;
    if (stands && !p.saved_y.empty()) RestoreCollision(base, p);
    if (!stands && p.saved_y.empty()) DropCollision(base, p);
  }
}

// [G] And without them: who stands at the height of its floor (body piece 7) is kept there. (Not who is shut in: HoldAboard has him.)
void Stand(uint8_t* base) {
  if (Here().train_boxes.size() < 8) return;
  const Area a = Here().train_boxes[7].Moved(0, 0, Way());
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || OnTrain(f) || OurAct(base, f) || State(i).pose == Pose::Fall) continue;
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    if (!a.Has(x, z) || y <= a.y0 || y >= a.y0 + 4.0f) continue;
    // (up only: a move or a blow carries his body away from his place, and his next act begins at his root. PlaceBody puts both on his place, so at
    // the act's end he was back where it had begun: over this floor act 7610 left the thrown man 0.0 and 0.2 from there, on the platform 17 and 18
    // [the user's m25 games, 09:22:55, 09:23:06, 12:06:12, 12:08:10; "he was behind the user", 09:22:09])
    const uint32_t body = Rd32(base + f + 304);
    constexpr uint32_t kCopies[] = {0, 704, 768};
    const bool off = body >= 0x10000u && body < 0xF0000000u && same::hypot(RdF(base + body) - x, RdF(base + body + 8) - z) > 0.5f;
    float was[3][3] = {};
    for (int n = 0; off && n < 3; ++n)
      for (uint32_t k = 0; k < 3; ++k) was[n][k] = RdF(base + body + kCopies[n] + 4 * k) + (k == 1 ? a.y0 - y : 0.0f);
    PlaceBody(base, f, x, a.y0, z, RdF(base + f + 276));
    if (!off) continue;
    for (int n = 0; n < 3; ++n)
      for (uint32_t k = 0; k < 3; ++k) WrF(base + body + kCopies[n] + 4 * k, was[n][k]);
    PlaceRoot(base, f, was[0][0], was[0][1], was[0][2]);
  }
}

int DoorMotion(PPCContext& ctx, uint8_t* base, int part) {  // part of act 20: 1 / 5 shut, 2 / 6 rest, 3 / 7 open -> its updates
  int updates = Ticks(part == 1 ? 49 : 44);
  for (const auto& [model, k] : {std::pair{201, part}, std::pair{202, part + 4}}) {
    const auto it = Here().train_keys.find(k);
    const int p = PropIndex(fmt::format("train_{}", model));
    if (it == Here().train_keys.end() || p < 0) continue;
    for (int rec : Cur().props[size_t(p)].recs) PlayRec(ctx, base, rec, it->second);
    updates = Ticks(Frames(it->second, part == 1 ? 49 : 44));
  }
  return updates;
}

bool InArea(uint8_t* base, const char* what, uint32_t f) {
  for (const TrainArea& t : Here().train_areas) {
    if (t.what != what) continue;
    const Area a = t.a.Moved(0, 0, Way());
    const float y = RdF(base + f + 292);
    if (a.Has(RdF(base + f + 288), RdF(base + f + 296)) && y > a.y0 - 6.0f && y < a.y1 + 6.0f) return true;
  }
  return false;
}
bool Anyone(uint8_t* base, const char* what) {
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i); f && InArea(base, what, f)) return true;
  return false;
}
bool WatchedTaken(uint8_t* base) {
  if (g_train.ride_in >= 0) return false;  // (the men wait where it will stand)
  // (by his body's x and z alone, at any height: the area reaches 2.7 past its side, over the platform, and who stands there holds the train too -
  // CCheckAreaIn::IsAreaIn 0x299870, exe_s10's V19)
  bool taken = false;
  for (const TrainArea& t : Here().train_areas) {
    if (t.what != "watch") continue;
    const Area a = t.a.Moved(0, 0, Way());
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i), body = f ? Rd32(base + f + 304) : 0;
      if (body && !OnTrain(f) && a.Has(RdF(base + body), RdF(base + body + 8))) taken = true;  // (who rides in it isn't in its way)
    }
    // (a weapon there stops it for one update and is gone: 0x299798 puts it at z 1000)
    for (uint32_t k = 0; k < 72; ++k) {
      const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
      if (!w || Rd32(base + w + 96) || !RoomWeapon(base, w) || !a.Has(RdF(base + w + 288), RdF(base + w + 296)) || std::fabs(RdF(base + w + 292) - a.y1) >= 20.0f) continue;
      PutWeapon(base, w, RdF(base + w + 288), RdF(base + w + 292) + 1000.0f, RdF(base + w + 296));
      Say("the train takes a weapon off its way"), taken = true;
    }
  }
  return taken;
}

// SYM's body is faces seen from one side (re_sym_world.md 2.6, PlaceStandard 0x2c9c10): a man is met from 'reach' before one to half of it
// behind, and only ever put out to its front; past its end he goes round that. n: 0 the front (it faces the way it drives), 1 a wall that
// runs ahead of it in line with its platform side and puts men aside before the front comes, 2 the side behind it.
void FacePush(uint8_t* base, const Area& a, size_t n) {
  const bool front = n == 0;
  const float half = front ? a.hx : a.hz;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || OurAct(base, f) || OnTrain(f)) continue;
    const float reach = n == 1 ? 2.5f : State(i).pose == Pose::Walk ? 4.0f : 3.0f;  // (1 is over the floor: his hips and chest meet it)
    const float y = RdF(base + f + 292);
    if (y <= a.y0 + 1.0f || y - 18.0f >= a.y1) continue;
    float x = 0, z = 0;
    PushedAt(base, i, f, &x, &z);
    float out = front ? z - a.cz : x - a.cx, along = front ? x - a.cx : z - a.cz;  // (both face to + in the port: +z, +x, +x)
    if (out < -reach / 2 || out >= reach) continue;
    const float past = std::fabs(along) - half;
    if (past <= 0) {
      out = reach;
    } else {
      const float d = same::hypot(past, out);
      if (d >= reach || d < 0.001f) continue;
      out *= reach / d, along = std::copysign(half + past * (reach / d), along);
    }
    const float nx = a.cx + (front ? along : out), nz = a.cz + (front ? out : along);
    PushMan(base, i, f, nx - x, nz - z);
    if (g_log) REXLOG_INFO("sym: the train pushes fighter {} by {:.2f} {:.2f} (piece {})", i, nx - x, nz - z, n);
  }
}

// Two men in a move inside: its far side and its ends have no thickness here, and past one PushOut would put them out behind it. In SYM those faces
// push from inside only. So who began the move inside is held off them from inside. (The user's m25 game, 09:21:53: a move begun at x 77.6 ended
// at 108.9, out through the side: the move carried his body there while his place, all that was looked at, stayed inside.)
void HoldPairs(uint8_t* base) {
  constexpr float kBody = 3.0f;
  const auto& b = Here().train_boxes;
  if (b.size() <= 13) return;
  const float x0 = b[5].cx, x1 = b[11].cx - b[11].hx, z0 = b[10].cz + Way(), z1 = b[6].cz + Way();
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || !State(i).paired || OurAct(base, f) || OnTrain(f)) continue;
    const float px = RdF(base + f + 288), y = RdF(base + f + 292), pz = RdF(base + f + 296);
    if (px <= x0 || px >= x1 || pz <= z0 || pz >= z1 || y <= b[7].y0 - 18.0f || y >= b[7].y0 + 4.0f) continue;
    float x = 0, z = 0;
    PushedAt(base, i, f, &x, &z);
    const float dx = std::max(x, x0 + kBody) - x, dz = std::clamp(z, z0 + kBody, z1 - kBody) - z;
    if (dx == 0.0f && dz == 0.0f) continue;
    PushMan(base, i, f, dx, dz);
    if (g_log) REXLOG_INFO("sym: the train holds fighter {}'s move in by {:.2f} {:.2f}", i, dx, dz);
  }
}

void Body(uint8_t* base) {
  HoldPairs(base);
  for (size_t n = 0; n < Here().train_boxes.size(); ++n) {
    // (SYM's pieces 10-13 are the shut doors, 3 4 8 9 the open ones; piece 1 counts from 197.5 on)
    // (only while they stand open: shutting doors are solid from their first update)
    if (g_train.state == 3 ? n >= 10 && n <= 13 : n == 3 || n == 4 || n == 8 || n == 9) continue;
    if (n == 1 && g_train.state == 0 && g_train.at > kAheadFrom) continue;
    const Area& a = Here().train_boxes[n];
    if (n < 3) {
      FacePush(base, a.Moved(0, 0, Way()), n);
      continue;
    }
    // (its sides, front and ends have no thickness, 0, 1, 2, 5, 13 ..: they are solid all the same)
    if (a.hx > 0 || a.hz > 0) PushOut(base, a.Moved(0, 0, Way()), 0, "the train");
  }
}

// Its windows whole, its doors shut. A match's first room can come here before the game has built its objects, and all of this went to nothing (as
// the core's SetUpLate): then again when they are there.
bool g_unbuilt = false;
bool Built(PPCContext& ctx, uint8_t* base) {
  // (all of the room's, as SetUpLate waits for: it puts the train at its rest place, and this comes after it)
  for (const Prop& p : Cur().props)
    for (int rec : p.recs)
      if (Element(ctx, base, rec) == 0) return false;
  return true;
}
void Dress(PPCContext& ctx, uint8_t* base) {
  for (const TrainWindow& w : Here().train_windows) {
    if (w.broken) continue;
    const auto it = Here().train_keys.find(w.type == 1000 ? 10 : 8);
    if (const int p = PropIndex(w.prop); p >= 0) {
      ShowProp(ctx, base, Cur().props[size_t(p)], true);
      if (it != Here().train_keys.end())
        for (int rec : Cur().props[size_t(p)].recs) PlayRec(ctx, base, rec, it->second);
    }
  }
  Through(ctx, base, 0, true);
  DoorMotion(ctx, base, 2);
}

void NewRun(PPCContext& ctx, uint8_t* base, bool first) {
  g_train.state = 0, g_train.t = 0, g_train.at = kFrom, g_train.braked = false, g_train.put = NAN;
  g_train.move = first ? Mover{0.03f, 1.0f, 30, 0} : Mover{0.02f, 1.0f, 40, 0};
  for (TrainWindow& w : Here().train_windows) w.broken = false;
  g_unbuilt = !Built(ctx, base);
  Dress(ctx, base);
  Floor(base, false);
  if (std::all_of(std::begin(g_train.in), std::end(g_train.in), [](uint32_t f) { return !f; })) SeeAgain(base);  // (else RoundAgain)
  Say(first ? "the train comes" : "the train comes again");
}

// Is there a room for it to go to? The core leaves out a door 900 whose other side no room of the set has (room_data.cpp). Then it is SYM's
// train of a match with backstage off (rule byte 0x0C, MyAction 0x29395c): its doors open and he can board, but it shuts them only when nobody
// is in a doorway or inside and it is solid again, so it always leaves empty. (OURS: that a missing room counts as that; SYM has all its rooms.)
bool Leads() {
  return std::any_of(Cur().doors.begin(), Cur().doors.end(), [](const Door& d) { return d.id == kTrainDoor; });
}

// Who is inside as it leaves. By his side of the shut doors (piece 13), not by where he is on each update: the door leaves (11, 12)
// pushed a man in the closed doorway out through its side, and it left without him [exe_s6, s6_trainside 10:45:05-07].
void ShutIn(uint8_t* base) {
  const auto& b = Here().train_boxes;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    const float y = f ? RdF(base + f + 292) : 0;
    const bool in = f && b.size() > 13 && RdF(base + f + 288) < b[13].cx && RdF(base + f + 288) > b[5].cx && RdF(base + f + 296) > b[10].cz &&
                    RdF(base + f + 296) < b[6].cz && y > b[7].y0 - 18.0f && y < b[7].y0 + 4.0f;
    g_train.in[i] = in ? f : 0;
    if (in) Say(fmt::format("fighter {} is shut in", i));
  }
}
bool In(uint32_t f) { return f && std::find(std::begin(g_train.in), std::end(g_train.in), f) != std::end(g_train.in); }
// (and there he stays: between its far side and the leaves, its two ends)
void KeepIn(uint8_t* base) {
  constexpr float kBody = 3.0f;
  const auto& b = Here().train_boxes;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!In(f) || OurAct(base, f)) continue;
    float x = 0, z = 0;
    PushedAt(base, i, f, &x, &z);
    const float nx = std::clamp(x, b[5].cx + kBody, b[11].cx - b[11].hx - kBody), nz = std::clamp(z, b[10].cz + RideWay(g_train.at) + kBody, b[6].cz + RideWay(g_train.at) - kBody);
    if (nx != x || nz != z) PushMan(base, i, f, nx - x, nz - z);
  }
}

// (as it leaves; online every man is a player, and both games must decide alike)
void Aboard(uint8_t* base) {
  for (int i = 0; i < 8 && g_train.rider < 0; ++i)
    if (const uint32_t f = Man(base, i); In(f) && !Com(base, f)) g_train.rider = i;
  if (g_train.rider >= 0) Say(fmt::format("fighter {} is aboard: on to Times Square", g_train.rider));
}

// -> the room has changed
bool Trip(PPCContext& ctx, uint8_t* base) {
  if (g_train.rider < 0 || g_train.t < kLeft || DoorSceneActive()) return false;  // (somebody takes a gate just then: that scene has the view)
  if (g_train.t == kSongOver) AudioRestart();
  const bool shown = TripShot(base, kTrip, g_train.t - kLeft);
  const int dark = shown ? kTripDark : kDark, during = shown ? kTripDarkFor : kDarkFor;
  g_fade.store(std::clamp(float(g_train.t - dark) / float(during), 0.0f, 1.0f));
  if (g_train.t < dark + during) return false;
  TripOver();
  SeeAgain(base);
  const int who = g_train.rider;
  g_train.rider = -1;
  for (const Door& d : Cur().doors)
    if (d.id == kTrainDoor) {
      const Door through = d;  // (the room changes under it)
      GoThrough(ctx, base, through, who);
      g_fade.store(1.0f), g_fade_in = 0, ArriveFade(true);  // (black until they stand there, as at a gate)
      return true;
    }
  g_fade.store(0.0f);
  Say("a player is aboard, but the room has no door 900");
  return false;
}

// -- The way in (CTrainCamMot 15920, m_TrainStartPoint 0x3AD970): everyone aboard the train that comes. SYM puts them into it at its start,
// 470 off, not drawn before update 360. Here they wait, not drawn, where they will be once it stands (the arrival's check and the room's
// collision hold there) and go into the moving train as they are shown.
constexpr float kSeats[7][2] = {{3, 527.5f}, {9.5f, 507.5f}, {3, 567.5f}, {9.5f, 552.5f}, {3, 496.5f}, {9.5f, 486.5f}, {3, 570}};
void Seat(int i, float* x, float* z) {
  const float* s = kSeats[std::min(i, 6)];
  if (SymZero(x, z)) *x -= s[0], *z -= s[1] - kFrom;
}
void ComeIn(PPCContext& ctx, uint8_t* base) {
  if (float x, z; !SymZero(&x, &z) || Here().train_boxes.size() < 8) return;
  if (std::none_of(Cur().doorpaths.begin(), Cur().doorpaths.end(), [](const DoorCam& c) { return c.door == kTripIn; })) return;  // (an older set)
  float x0 = 0, z0 = 0;
  Seat(0, &x0, &z0);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f || !Rd32(base + f + 304)) continue;
    float x = 0, z = 0;
    Seat(i, &x, &z);
    // (the first turned by 54 degrees, our rooms are turned half round; the others to him [G])
    ArriveAt(ctx, base, f, x, Here().train_boxes[7].y0, z, i ? YawToward(x0 - x, z0 - z) : std::remainder(0.942478f + kPi, 2 * kPi), "aboard the train");
    Unsee(base, f);
    g_train.came[i] = f;
  }
  g_train.ride_in = 0;
  Say("everyone comes in aboard the train");
}
// -> the train waits (still black)
bool RideIn(uint8_t* base) {
  Train& g = g_train;
  if (g.ride_in < 0) return false;
  const bool black = ArrivalActive();
  if (!black && g.ride_in < kTripInFor) {
    TripShot(base, kTripIn, g.ride_in);
    if (++g.ride_in == kTripInFor) TripOver(), RestartSymCamera(), svr2011::SnapMatchCamera();
  }
  if (g.ride_in >= kShown || g.state != 0) {
    if (g.ride_in >= kTripInFor && g.state != 0) g.ride_in = -1;
    if (g_unseen.empty()) return false;
    if (g.state == 0) {
      // (the fight box: as long as the way that is left)
      const auto& a = Cur().area;
      const float z0 = std::min(a[2], a[2] + Way()), z1 = std::max(a[3], a[3] + Way());
      svr2011::SetFightBox(base, (a[0] + a[1]) / 2, (z0 + z1) / 2, (a[1] - a[0]) / 2, (z1 - z0) / 2);
    }
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = RoomChar(base, uint32_t(i));
      if (!f) continue;
      float x = 0, z = 0;
      Seat(i, &x, &z);
      if (g.state == 0) MoveMan(base, f, x, z + Way()), g.in[i] = f;
    }
    std::fill(std::begin(g.came), std::end(g.came), 0u);
    SeeAgain(base);
    return false;
  }
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f) continue;
    float x = 0, z = 0;
    Seat(i, &x, &z);
    if (!black) MoveMan(base, f, x, z), PlaceBody(base, f, x, Here().train_boxes[7].y0, z, RdF(base + f + 276));
    Unsee(base, f);
  }
  return black;
}
bool Waiting() { return g_train.ride_in >= 0 && !g_unseen.empty(); }


// SYM stops the pad of every man inside, players and COM, but for state 3, doors open (CTrainMove +0x61, IsAreaIn2 0x299c20): nobody fights
// or walks about in the moving train.
void HoldPads(uint8_t* base) {
  const bool holds = g_train.room == g_cur && g_train.state >= 0 && g_train.state != 3;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = holds ? Man(base, i) : 0;
    const uint32_t now = f && (In(f) || Waiting() || InArea(base, "inside", f)) ? f : 0;
    if (g_pad_held[i].exchange(now) != now) Say(fmt::format("fighter {}: his pad {}", i, now ? "is stopped in the train" : "is his again"));
  }
}

// A COM man who rode away alone comes back with the next train. Shown as it set out again, his place rode along but his body was drawn standing at
// z -549, the tunnel's mouth, for 255 updates until the train had come that far [C m6_trainback u 9859-10150; what holds it there isn't known]. The
// men of the way in, shown with the train 125 away, are drawn where they are: so is he from there on, by a new start of his walk (his bones are still
// where he was last drawn, as theirs are). Potential, not run.
constexpr float kSeenFrom = 125.0f;
void RoundAgain(PPCContext& ctx, uint8_t* base) {
  if (g_train.ride_in >= 0 || g_unseen.empty() || g_train.at > kSeenFrom) return;
  SeeAgain(base);
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i); In(f) && BackstageWalk(Rd32(base + f + 212) & 0x7FFF)) {
      hctp::Stand(ctx, base, f, true, "drawn again on the train");
      PoseIsOld(base, f);  // (his limbs too: nothing taken over from where he was last drawn)
    }
}

void Run(PPCContext& ctx, uint8_t* base) {
  Train& g = g_train;
  if (g.room != g_cur || Cur().set_up_frames == 1) {
    SeeAgain(base);
    TripOver();  // (the room changed by a gate in the middle of the trip: the pads would stay stopped)
    StopSe(g.se);
    g = {}, g.room = g_cur;
    Unload();
    const Prop* any = nullptr;
    Recs([&](const Prop& p) { any = &p; });
    if (any) NewRun(ctx, base, true);
    if (any && g_came_by == kTrainDoor) ComeIn(ctx, base);
  }
  if (g.state < 0) return;
  // (the brakes and the start end by themselves, and the handle is then given to the next sound of all: let go, or that one would be moved and stopped as
  // the train's. Asked from a second on: a sound that was only just begun may not count as playing yet)
  if (g.se >= 0 && g.se_no != kSeRoll && ++g.se_t > 60 && !svr2011::HostSoundActive(g.se)) g.se = -1;
  if (g_unbuilt && (g.state != 0 || Built(ctx, base))) {
    if (g.state == 0) Dress(ctx, base), g.put = NAN, Say("the train's objects are there now: windows and doors set again");
    g_unbuilt = false;
  }
  const Prop* body = nullptr;
  Recs([&](const Prop& p) { if (!body) body = &p; });
  if (RideIn(base)) return PutTrain(ctx, base);
  const float was = g.at;
  ++g.t;
  switch (g.state) {
    case 0: {
      const bool taken = WatchedTaken(base);
      if (taken != g.braked) g.braked = taken, Say(taken ? "the train brakes: its way is taken" : "the train rolls on");
      Loop(base, taken || g.at < kBrakes ? kSeBrake : kSeRoll, body);
      g.at += g.move.Step(g.at, 0.0f, !taken);
      if (!Mover::There(g.at, 0.0f)) break;
      g.at = 0, g.state = 1, g.t = 0;
      std::fill(std::begin(g.in), std::end(g.in), 0u);
      Unload();
      if (g.ride_in >= 0) RoomBox(base, Cur());
      PutTrain(ctx, base);  // (first: it would stop the doors)
      Floor(base, true);
      Loop(base, 0, body);
      g.wait = DoorMotion(ctx, base, 3);
      Say("the train stands, its doors open");
      break;
    }
    case 1:
      if (g.t < g.wait) break;
      g.state = 3, g.wait = kWait;
      Say("the train's doors are open");
      break;
    case 3:
      if (--g.wait >= 0 || Anyone(base, "door")) break;
      if (!Leads() && (Anyone(base, "inside") || g.clear > 0)) {
        if (g.wait == -1) Say("the train leads nowhere: it stands with open doors until nobody is inside");
        break;
      }
      g.state = 4, g.t = 0, g.wait = DoorMotion(ctx, base, 1);
      Say("the train shuts its doors");
      break;
    case 4:
      if (Anyone(base, "door")) {
        g.state = 1, g.t = 0, g.wait = DoorMotion(ctx, base, 3);
        Say("a man in the doorway: the doors open again");
        break;
      }
      if (g.t < g.wait) break;
      Floor(base, false);
      g.state = 5, g.t = 0, g.move = {0.02f, 2.0f, 150, 0};
      Loop(base, kSeLeave, body);
      Say("the train leaves");
      ShutIn(base);
      if (Leads()) Aboard(base);
      break;
    case 5:
      if (g.t >= kLeft)
        for (int i = 0; i < 8; ++i)
          if (const uint32_t f = Man(base, i); In(f)) Unsee(base, f);
      if (Trip(ctx, base)) return;
      if (g.t == kRollSound) Loop(base, kSeRoll, body);
      g.at += g.move.Step(g.at, kTo);
      if (g.at < kAgain && g.rider < 0) {  // (with a player aboard it goes to its end and waits there for the trip)
        NewRun(ctx, base, false);
      }
      break;
  }
  // (who is aboard goes along: a COM man alone rides away and comes back with the next one)
  if (const float by = RideWay(g.at) - RideWay(was); by != 0.0f) {
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i);
      if (!In(f)) continue;
      MoveMan(base, f, RdF(base + f + 288), RdF(base + f + 296) + by);
      if (const uint32_t held = Rd32(base + f + 1828); held < 72) g_load[held] = true;  // (he may drop it on the way)
    }
    for (const TrainArea& t : Here().train_areas) {
      if (t.what != "inside") continue;
      const Area a = t.a.Moved(0, 0, RideWay(was));
      for (uint32_t k = 0; k < 72; ++k) {
        const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k);
        if (!w || Rd32(base + w + 96) || !(g_load[k] || RoomWeapon(base, w)) || !a.Has(RdF(base + w + 288), RdF(base + w + 296)) ||
            std::fabs(RdF(base + w + 292) - a.y1) >= 6.0f)
          continue;
        g_load[k] = true;
        PutWeapon(base, w, RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296) + by);
      }
    }
  }
  if (RideStops()) {  // (what lies loose would hang in the tunnel, the train gone on: drawn again with the men, or as the train comes anew)
    if (RideWay(was) >= -was) Say("who and what is aboard stops before the room's line, the train goes on");
    for (uint32_t k = 0; k < 72; ++k)
      if (const uint32_t w = g_load[k] ? Rd32(base + 0x82DE0220 + 4 * k) : 0; w && !Rd32(base + w + 96)) UnseeOne(base, w);
  }
  PutTrain(ctx, base);
  if (g.state == 3 || g.state == 5) Through(ctx, base, std::clamp(g.clear + (g.state == 3 && Anyone(base, "inside") ? 1 : -1), 0, kClear));
  else Through(ctx, base, g.clear);
  Stand(base);
  if (body && g.se >= 0) SeMove(base, g.se, body->x, body->y, body->z + Way());
  if (!Waiting()) Body(base);
  if (g.state == 0 || g.state == 5) KeepIn(base);
  if (g.state == 0 || g.state == 1) RoundAgain(ctx, base);
}

// [G] Nobody stays under the platform. It begins at the train's platform side (body piece 2), at the height of the train's floor; the track is 9.8
// lower, and its wall holds from the track's side only: who got past it at the track's height walked about under the floor with no climb out.
// Whatever brought him there, he is put on it.
constexpr int kUnder = 30;
void OutFromUnder(PPCContext& ctx, uint8_t* base) {
  if (g_train.state < 0 || g_train.room != g_cur || Here().train_boxes.size() < 8) return;
  const float edge = Here().train_boxes[2].cx, floor = Here().train_boxes[7].y0;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    int& n = g_train.under[i];
    const float x = f ? RdF(base + f + 288) : 0, y = f ? RdF(base + f + 292) : 0;
    if (!f || OnTrain(f) || OurAct(base, f) || x <= edge || y <= floor + 4.0f) {
      n = 0;
      continue;
    }
    if (++n < kUnder) continue;
    n = 0;
    float c[3] = {std::max(x, edge + 6.0f), floor - 8.0f, RdF(base + f + 296)};
    StageSphere(ctx, base, c, 4.0f, 8);  // (not into a wall or a pillar)
    Say(fmt::format("fighter {} was {:.1f} under the platform at ({:.1f}, {:.1f}): put on it", i, y - floor, x, RdF(base + f + 296)));
    PlaceFighterHeld(base, f, c[0], floor, c[2], RdF(base + f + 276));
  }
}

}  // namespace

void UpdateTrain(PPCContext& ctx, uint8_t* base) {
  Run(ctx, base);
  OutFromUnder(ctx, base);
  HoldPads(base);
}

bool TrainDoorsOpen() { return g_train.room == g_cur && g_train.state == 3; }
bool WeaponAboard(uint32_t k) { return k < 72 && g_load[k]; }
// (by name, never "everybody, while somebody comes in by it": RoomChar asks here, so in a ring match the referee and the announcer were taken
// for men of the room, seated and led on through the doors [exe_m23, tm23_e7city 22:45:47])
bool OnTrain(uint32_t f) {
  return g_train.room == g_cur && f && (In(f) || std::find(std::begin(g_train.came), std::end(g_train.came), f) != std::end(g_train.came));
}

// Its floor for who is aboard, as the room's collision gives one: after the game's collision pass, which has just cleared 'stands on
// something' (+457). Without that word 2011 let him fall on every update (sub_822758A0), 6.6 in half a second against Stand's 4: he went
// through the floor and rode along under the train, out of the room [exe_s8, s8_wall 17:15:21]. Who is above it falls to it.
void HoldAboard(uint8_t* base) {
  if (g_train.state < 0 || g_train.room != g_cur || Here().train_boxes.size() < 8) return;
  const float floor = Here().train_boxes[7].y0;
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    if (!f || !OnTrain(f) || RdF(base + f + 292) < floor - 0.02f) continue;
    if (const float y = RdF(base + f + 292); y > floor + 1.0f) Say(fmt::format("fighter {} was {:.1f} under the train's floor: put on it", i, y - floor));
    // (his walk, 20500, has a height of its own and writes this one from it: that one sank by 0.08 on every update and took him along - 9.8 under
    // the floor as the train stood, so he was put out beside it into the platform [exe_m4, m4_tour2i u 26991-27350])
    MoveWalk(base, f, 0, floor - RdF(base + f + 292), 0);
    WrF(base + f + 292, floor);
    base[f + 457] = 1;
  }
}

// Its panes: whoever strikes one gets act 341, once a run.
bool TrainFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  if (g_train.state < 0 || g_train.room != g_cur || !StrikesObjects(base, st) || OurAct(base, f)) return false;
  for (TrainWindow& w : Here().train_windows) {
    if (w.broken) continue;
    const Area a = w.a.Moved(0, 0, Way());
    if (st.py - kBodyHeight > a.y1 || st.py < a.y0) continue;
    if (!StrikeReaches(base, st, a)) continue;
    w.broken = true;
    const auto it = Here().train_keys.find(w.type == 1000 ? 11 : 9);
    const std::string broken = w.prop + (w.type == 1000 ? "_m205" : "_m204");
    if (const int p = PropIndex(broken); p >= 0 && it != Here().train_keys.end()) {
      if (const int whole = PropIndex(w.prop); whole >= 0) ShowProp(ctx, base, Cur().props[size_t(whole)], false);
      const Prop& pane = Cur().props[size_t(p)];
      for (int rec : pane.recs) {
        MoveRec(ctx, base, rec, pane.x, pane.y - kGone, pane.z + Way(), 0, pane.Drawn(), 0);  // (up from under the floor)
        PlayRec(ctx, base, rec, it->second);
      }
    }
    Say(fmt::format("fighter {} breaks the train's window {}: act 341", i, w.prop));
    return Play(ctx, base, f, 341, "a train window");
  }
  return false;
}

void ForgetTrain() {
  if (g_train.rider >= 0 && g_train.t >= kDark) g_fade.store(0.0f);
  TripOver();
  StopSe(g_train.se);
  g_train = {};
  Unload();
  g_unseen.clear();  // (the men are new)
  for (auto& h : g_pad_held) h = 0;
}

void SleepTrain(uint8_t* base) {
  SeeAgain(base);
  // (what lies aboard on the way goes back to where it lay at the platform)
  for (uint32_t k = 0; k < 72; ++k)
    if (const uint32_t w = g_load[k] ? Rd32(base + 0x82DE0220 + 4 * k) : 0; w && !Rd32(base + w + 96))
      PutWeapon(base, w, RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296) - RideWay(g_train.at));
  g_train.rider = -1;  // (the black is the way back's own: ForgetTrain leaves it)
  ForgetTrain();
}

// (after SleepTrain, which has drawn and freed everybody aboard: the train stands in the tunnel, out of sight, and nothing of it is solid)
void TrainAway(PPCContext& ctx, uint8_t* base) {
  Floor(base, false);
  g_train.at = kFrom, g_train.put = NAN;
  PutTrain(ctx, base);
  g_train = {};
}

void SumTrain(const uint8_t* base, Sum& objects) {
  const Train& r = g_train;
  objects.All(r.state, r.t, r.wait, r.at, r.move.t, r.braked, r.rider, r.ride_in, r.clear);
  for (const uint32_t f : r.in) objects.Add(Who(base, f));
  for (const int n : r.under) objects.Add(n);
  for (const auto& l : g_load) objects.Add(l.load());
}

}  // namespace svr2011::sym
