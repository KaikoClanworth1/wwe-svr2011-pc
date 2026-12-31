// SmackDown! Shut Your Mouth's own backstage rooms on the HCTP room core: what the files of src/sym/ share.
// They hang on the core's RoomGame hook (hctp/hctp.h), rooms with 'game sym' in hctp.txt only; the core knows nothing of them.
// Rules: port/tools/sym/re/re_sym_vs_hctp.md (H), re_sym_world.md (W), re_sym_rooms.md (M); design: sym_code_design.md there.
// Timers of SYM's updates are used as they are, frames of a motion go through Ticks() (hctp.h, "Time").
#pragma once

#include <optional>

#include "hctp/hctp.h"
#include "hctp/match_sum.h"

namespace svr2011::sym {

using namespace hctp;

// A rectangle on the floor: centre, its x direction (ux, uz), half sizes along that and across it (-uz, ux), heights (up is less).
struct Area {
  float cx = 0, cz = 0, ux = 1, uz = 0, hx = 0, hz = 0, y0 = 0, y1 = 0;
  // how far (x, z) is outside it (0: inside), and the way from there to it
  float Distance(float x, float z, float* dx = nullptr, float* dz = nullptr) const;
  bool Has(float x, float z, float grow = 0.0f) const { return Distance(x, z) <= grow; }
  Area Moved(float mx, float my, float mz) const {
    Area a = *this;
    a.cx += mx, a.cz += mz, a.y0 += my, a.y1 += my;
    return a;
  }
};

// SYM's rule for everything that drives (CObjMove, M 23): a part f of the way left, never more than top x a ramp of n updates.
struct Mover {
  float f = 0.05f, top = 1.0f;
  int n = 15, t = 0;
  // one update from 'at' toward 'to' (go: false = brakes); -> the step
  float Step(float at, float to, bool go = true);
  static bool There(float at, float to) { return std::fabs(to - at) < 0.01f; }
};

// One 'gim' line: a record of SYM's object table (50103) at its place in this room, and how it stands now.
struct Gim {
  std::string name;
  int id = 0, type = 0, model = 0;
  float x = 0, y = 0, z = 0, a = 0;
  int h[5] = {};
  float f[16] = {}, p[8] = {};
  int on = 0, off = 0;            // t=: a jet's two times, a locker's stay
  std::map<int, Area> areas;      // b<2nnn>=
  int P(size_t i) const { return int(p[i]); }
  int F(size_t i) const { return int(f[i]); }
  const Area* Shape(int id_) const {
    const auto it = areas.find(id_);
    return it == areas.end() ? nullptr : &it->second;
  }
  // run time
  int prop = -1, shown = -1;      // (its prop, the prop drawn now - an index into Cur().props; -1 none)
  std::map<int, int> later;       // (model -> its 'symoff' prop)
  // 'gimstack': one prop that holds several of its models, one above the other; storey: how far one lies below the prop's place (y is down)
  struct Stack { std::string prop; int k = -1; std::vector<std::pair<int, float>> storeys; };
  std::vector<Stack> stacks;
  bool mark = false;              // SYM's: it has been hit
  int cool = 0;                   // updates until it can be hit again
  uint32_t key = 0;               // the motion's key, how long it is and its updates so far
  int motion = 0, mt = 0;
  bool held = false, gone = false;
  int state = 0, t = 0, count = 0;
  uint32_t who = 0, blow = 0;     // (the man it holds, what the act that put him there does)
  int se = -1;
  float at = 0, speed = 0;        // (what drives: how far it is from its place)
  float yaw = 0, px = 0, pz = 0;  // (the man it holds)
  Mover move;
};

struct Spot { float x = 0, y = 0, z = 0, yaw = 0; };
struct Post { float x = 0, z = 0, r = 0; };
struct SolidBall { float x = 0, y = 0, z = 0, r = 0; };
bool StaysPut(const FState& st);  // (furniture.cpp: SYM lets nothing move a man in this act)
struct Solid {  // (from its prop's place, in the room's axes)
  std::string name;
  std::vector<SolidBall> balls;
  // run time (furniture.cpp): how far it has slid, updates until its next line in the log, what held it last and how long that isn't told again
  float ox = 0, oz = 0;
  int quiet = 0, why = 0, told = 0;
  bool slid = false;
};
struct FallBox { float x0, x1, z0, z1, y0, y1, cx, cz; };
struct TrainArea { std::string what; Area a; };
struct TrainWindow { int type = 0; std::string prop; Area a; bool broken = false; };
struct Pending { int gim = 0, wait = 0; };

struct Room_ {
  std::vector<Gim> gims;
  std::map<int, uint32_t> keys;        // gkey: a motion of the room's objects -> its key
  std::map<int, uint32_t> car_keys;    // gcar: variant * 10 + part -> its key
  std::map<int, uint32_t> train_keys;  // tkey
  std::map<std::string, Spot> spots;
  std::vector<Post> posts;
  std::vector<Solid> solids;
  std::vector<FallBox> falls;
  std::map<int, std::vector<SolidBall>> vehicle_balls;  // symballs: vehicle -> its hit balls, in the model's own axes
  std::vector<Area> train_boxes;
  std::vector<TrainArea> train_areas;
  std::vector<TrainWindow> train_windows;
  bool bound = false, settled = false;  // (tied to the props; put back as it was after the last entry)
  std::vector<Pending> pending;        // (switched on, not started yet)
};
// What we keep of a room goes by its number, not by its place in g_rooms: the core moves the room a row starts in to the front once
// the file is read (world=, room_data.cpp). A single room has no 'room' line: 0.
inline int RoomNo() { return Cur().number; }
Room_& Here();  // the current room's

// -- shared helpers (sym_rooms.cpp)
void Say(const std::string& s);                       // to the log and the per-update log, with 'sym: ' before it
bool Com(uint8_t* base, uint32_t f);                  // a COM man (online by the AI that runs him, equal on every PC)
uint32_t Man(uint8_t* base, int i);
bool Hands(uint8_t* base, uint32_t f);                // empty hands
// SYM's act numbers in the room bank, with the end 2011 falls back on; (660, 1) is 2011's own fall.
struct ActOf { int act, x; uint32_t key; End end; };
const ActOf* FindAct(int act, int x = 0);
// He plays SYM's act where he is, turned to 'yaw' if given. -> started
bool Play(PPCContext& ctx, uint8_t* base, uint32_t f, int act, const char* why, std::optional<float> yaw = {}, int x = 0);
// What his act takes off him when its damage key comes (his own record, written for its first updates).
void Hurts(uint8_t* base, uint32_t f, uint32_t head, uint32_t body, uint32_t arms, uint32_t legs);
// SYM: an act without a damage row takes what the man's last attack would have done; a grapple try sets that to nothing.
// -> head << 15 | body << 10 | arms << 5 | legs
uint32_t LastBlow(uint8_t* base, uint32_t f);
void HurtsAs(uint8_t* base, uint32_t f, uint32_t blow);
// He is moved level to x, z from where he stands: his place, and the one his walk goes on from.
// (in a move with another man: he is where his hips are, his place stays where the move began; and a push takes both, x and z alike, as
// SetLocTrn__8CReflect 0x2cbfe0 moves everybody linked to the pushed one)
void PushedAt(uint8_t* base, int i, uint32_t f, float* x, float* z);
void PushMan(uint8_t* base, int i, uint32_t f, float dx, float dz);
void MoveMan(uint8_t* base, uint32_t f, float x, float z);
// Every man in it is pushed out through the nearest side; not 'skip', not one in a room act, not one on top of it.
int PushOut(uint8_t* base, const Area& a, uint32_t skip, const char* what);  // -> how many
// How much of the step dx, dz his place and his hips can go before a wall of the room is in the way, 0 to 1.
float UpToWalls(PPCContext& ctx, uint8_t* base, uint32_t f, float dx, float dz);
bool AnyoneIn(uint8_t* base, const Area& a, uint32_t skip1 = 0, uint32_t skip2 = 0, float up = 6.0f);
bool WeaponIn(uint8_t* base, const Area& a);
bool RoomWeapon(const uint8_t* base, uint32_t w);  // (one of the room's: in a ring match the ring's own lie past its line)
int PropIndex(const std::string& name);
// A loose weapon of 2011's put somewhere; one that is used up lies kGone under the room and is taken again for the next.
constexpr float kGone = 1000.0f;
void PutWeapon(uint8_t* base, uint32_t w, float x, float y, float z);

// Does he strike the room's objects and the train's panes? By hand or foot, 3000 to 3999 (Dageki 0x16ace0, asked by CheckCharaAttack 0x29a3b0). A weapon's
// swing, 15110 to 15150, never counts in SYM; true: it does, as in HCTP's rooms (our way until 30 Dec 2026). Men are hit by 2011 itself: not asked here.
constexpr bool kWeaponSwingsHitObjects = false;
// And only while the blow can hit: SYM asks for his live limbs (+0x17c & 0x3f), 2011 has the same word at +596, set and cleared by the motion (HIT_VOLUMES.md).
inline bool StrikesObjects(const uint8_t* base, const FState& st) {
  if (kWeaponSwingsHitObjects && (HitMask(st) & 16)) return true;
  return (HitMask(st) & (1 | 8)) && Rd32(base + st.f + 596) != 0;
}
// Is it in reach of the blow? Not SYM's, which asks where the limb is: up to kStrikeReach in front of him, from his place or from his hips. His place
// alone fell short by a pane he stood against: it is pushed back as he steps into the blow, 1.2 to 3.2 too far by the hit frames, his body is
// not [exe_m40c, m40c_glasspunch u 394-400].
inline bool StrikeReaches(uint8_t* base, const FState& st, const Area& a) {
  const float yaw = RdF(base + st.f + 276), fx = FacingX(yaw), fz = FacingZ(yaw);
  float c[3];
  const bool hips = HipsOf(base, st.f, c);
  for (float d = 0.0f; d <= kStrikeReach; d += 2.0f)
    if (a.Has(st.px + fx * d, st.pz + fz * d, 2.0f) || (hips && a.Has(c[0] + fx * d, c[2] + fz * d, 2.0f))) return true;
  return false;
}

// -- the records (gimmicks.cpp)
void UpdateGims(PPCContext& ctx, uint8_t* base);
void Switch(PPCContext& ctx, uint8_t* base, int id, bool on, const char* why);
void Motion(PPCContext& ctx, uint8_t* base, Gim& g, uint32_t key, int number);
void ShowModelOf(PPCContext& ctx, uint8_t* base, Gim& g, int model);  // (this one drawn in its place, the other not)
bool GimFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st);
bool GimFind(uint8_t* base, uint32_t f, NearUse* n);
bool GimUse(PPCContext& ctx, uint8_t* base, uint32_t f, int i);
bool GimHolds(uint32_t f);
bool FellNow(int i);  // thrown by fire, he came down a moment ago (once an update)
void ForgetGims();
void SleepGims();  // (back to the ring from a room of a ring match: nobody held, no loop on; the next arrival has Fresh)
// -- cars.cpp
void UpdateCars(PPCContext& ctx, uint8_t* base);
void SceneTraffic(PPCContext& ctx, uint8_t* base);  // (SceneRuns)
void ForgetCars();
// -- vehicles.cpp
void UpdateVehicles(PPCContext& ctx, uint8_t* base);
bool VehicleFind(uint8_t* base, uint32_t f, NearUse* n);
bool VehicleUse(PPCContext& ctx, uint8_t* base, uint32_t f, int i);
bool OnVehicle(uint32_t f);
bool SeatedInVehicle(uint32_t f, float* x, float* z);  // (where his body is drawn, while one of its acts has him)
float VehicleReach(uint8_t* base, uint32_t f, float x, float z);
float StrikerReach(uint8_t* base, uint32_t f, float x, float z);  // (the same for a man who strikes from x, z, his place)
void ForgetVehicles();
// -- train.cpp
void UpdateTrain(PPCContext& ctx, uint8_t* base);
bool TrainDoorsOpen();
bool SymZero(float* x, float* z);  // where SYM's own 0, 0 lies in this room (false: the set doesn't say)
bool ComWay(uint8_t* base, uint32_t f, uint32_t o, bool clear, WayTo& way);  // ways.cpp, asked by the core's follow.cpp
void HoldAboard(uint8_t* base);  // after the game's collision pass (hctp/log.cpp): the moving train's floor under who is aboard
bool WeaponAboard(uint32_t k);  // (the match's weapon k rides along, wherever the train is: any thread may ask)
bool OnTrain(uint32_t f);  // shut in on the moving train: its floor is held by code, the room's collision has none there
bool TrainFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st);
void ForgetTrain();
void SleepTrain(uint8_t* base);  // (back to the ring: who and what is aboard drawn again, the pads theirs, its camera and loop off)
void TrainAway(PPCContext& ctx, uint8_t* base);
// -- the winner's scene in one of these rooms (hctp/victory.cpp), while the room's own update stands still
void SceneBegins(PPCContext& ctx, uint8_t* base);  // once, before anybody is placed: nobody held or unseen, no loop on, the train away
void SceneRuns(PPCContext& ctx, uint8_t* base);    // every update of it: the traffic only; touches no man, no camera, draws no random number
// -- fix_camera.cpp: SYM's fixed cameras, seen during a big move
bool FixCameraLine(const std::string& what, std::istringstream& in);
void UpdateFixCamera(PPCContext& ctx, uint8_t* base);
void ForgetFixCamera();
void SleepFixCamera();
// -- snow.cpp
void UpdateSnow(PPCContext& ctx, uint8_t* base);
void UpdateFurniture(PPCContext& ctx, uint8_t* base);
bool SnowHits(uint8_t* base, uint32_t weapon);  // (a snowball: Balls sees to its hits, 2011 leaves them alone)
void ForgetSnow();
// -- boiler.cpp: ladder, drops by place, plain walls
bool WallsFighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st);
// into the fall 660 from (x, y, z), y his hips'; (dx, dz) the way off what he fell from; the landing is the core's
bool FallOff(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z, float dx, float dz, const char* why);
void ForgetWalls();

// -- I QUIT (sym_iquit.cpp); in every other match nothing happens there
void UpdateIQuit(PPCContext& ctx, uint8_t* base);
bool IQuitFighter(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st);
bool IQuitCom(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t* word);  // (RoomGame::com)
uint32_t IQuitStrike(uint8_t* base, uint32_t f, uint32_t weapon, uint32_t act);  // (RoomGame::strike)
void ForgetIQuit();
void EndOfIQuit(const uint8_t* base);  // (its words)

// -- SYM's words at a match's end (sym_words.cpp): "iquit"; "time", "out"; "draw"; "pin", "fall"; "ko"; "give", "up". It moves and goes by itself, 65
// updates (75 for two). false: the set has no such picture, show your own text
bool ShowSymWord(const char* first, const char* second = nullptr);
bool HasSymWord(const char* first, const char* second = nullptr);  // (would it show? Nothing is shown)
void UpdateWords();
void ForgetWords();

// -- what each file keeps of the match, for the step check online (Sums in sym_rooms.cpp; the men's, the objects' or the weapons' sum)
void SumGims(const uint8_t* base, Sum& men, Sum& objects);
void SumCars(const uint8_t* base, Sum& men);
void SumVehicles(const uint8_t* base, Sum& objects);
void SumTrain(const uint8_t* base, Sum& objects);
void SumFixCamera(const uint8_t* base, Sum& room, Sum& random);
void SumSnow(const uint8_t* base, Sum& weapons);
void SumFurniture(Sum& objects);
void SumWalls(const uint8_t* base, Sum& men);
void SumIQuit(const uint8_t* base, Sum& men);

}  // namespace svr2011::sym
