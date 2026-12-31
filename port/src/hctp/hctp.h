// HCTP backstage rooms: what the src/hctp/ files and hctp_room.cpp share (see hctp_room.cpp for the overview).
// Everything is in svr2011::hctp; the game-facing entry points (HctpRoomUpdate ...) are in match_types.h.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <source_location>
#include <sstream>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "arena_mods.h"
#include "hctp/slobber_anywhere.h"
#include "backstage_access.h"
#include "match_hud.h"
#include "match_types.h"
#include "p2p.h"
#include "pad_types.h"

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"
#include "same_math.h"

namespace svr2011 {
struct DownChoice;  // (backstage_normal.h)
}
namespace svr2011::hctp {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;

// -- Test aids --------------------------------------------------------------------------------------------------------
inline const bool g_log = std::getenv("SVR2011_TEST_HCTP_LOG") != nullptr;
// (tests: SVR2011_TEST_HCTP_ROOF=1 the roof breaks at the first knock-down,
// =now 5 seconds into the match)
inline const char* const g_roof_env = std::getenv("SVR2011_TEST_HCTP_ROOF");
inline const bool g_roof_once = g_roof_env != nullptr;
inline const bool g_roof_now = g_roof_env && std::strcmp(g_roof_env, "now") == 0;
// (=crate: fighter 1 is shut in the equipment crate 5 seconds in)
inline const bool g_crate_now = g_roof_env && std::strcmp(g_roof_env, "crate") == 0;
// (=steam: both valves opened 5 seconds in)
inline const bool g_steam_now = g_roof_env && std::strcmp(g_roof_env, "steam") == 0;
// (=puff: a steam puff shown over fighter 0's head, to see one)
inline const bool g_puff_now = g_roof_env && std::strcmp(g_roof_env, "puff") == 0;
// (=props: the railings and the lead pipes knocked over 5 seconds in)
inline const bool g_props_now = g_roof_env && std::strcmp(g_roof_env, "props") == 0;
// (=tour: the world mod's doors in turn, every 6 seconds from 6 seconds in - each room's first door,
// then its next on the next visit)
inline const bool g_tour_now = g_roof_env && std::strcmp(g_roof_env, "tour") == 0;
// (=fork: room 31, fighter 0 - the test's pad - gets on the forklift 5 seconds in; the script drives)
inline const bool g_fork_now = g_roof_env && std::strcmp(g_roof_env, "fork") == 0;
// (=walkin: wrestlers go through a door by walking into it, as the CPU does - not with Y)
inline const bool g_walk_in = g_roof_env && std::strcmp(g_roof_env, "walkin") == 0;
// (=door: the world mod's current room's first door - fighter 0 put on its trigger 5 seconds in, fighter 1
// 15 seconds in (a LAN pair: each side's player presses Y there))
inline const bool g_door_now = g_roof_env && std::strcmp(g_roof_env, "door") == 0;
// (=nograb: no cage-wall grabs or climbs, so strikes reach the fence)
inline const bool g_no_grab = g_roof_env && std::strcmp(g_roof_env, "nograb") == 0;
// (=cart: the button cycle starts 5 seconds in)
inline const bool g_cart_now = g_roof_env && std::strcmp(g_roof_env, "cart") == 0;

// (at most n lines a second per site)
bool Allow(int& budget, std::chrono::steady_clock::time_point& t0, int n = 4);

// -- Game addresses and keys ----------------------------------------------------------------------------------------
constexpr uint32_t kChars = 0x82E3CC50;
constexpr uint32_t kWalkBackstage = 20500;
// (the backstage walk family: 20400 with a weapon in his hands [C build 26 cage26: 12668 updates, weapon 1], 20500 without)
inline bool BackstageWalk(uint32_t act) { return act >= 20400 && act <= 21499; }
constexpr uint32_t kGimmickMgr = 0x82E3DBCC, kGimmickBank = 0x82E3CC40, kStage = 0x82E35530;
constexpr uint32_t kMatchFrames = 0x82E3CD0C;
constexpr int kParkingTrip = 4;  // stage TRIP slot of rule 0x1B (HMD 1004)
// converted HCTP motion keys (hctp2ymks: HCTP act -> ours)
constexpr uint32_t kHitObject = 12515;  // HCTP 12014 hit-object reactions, variants 0-5
constexpr uint32_t kWallGrab = 12507, kWallBreak = 12508, kWallRelease = 12545;
constexpr uint32_t kButtonX = 0x80;  // (input +52: pressed this frame)
constexpr uint32_t kButtonB = 0x20, kButtonY = 0x10, kButtonR1 = 0x800;  // (RB; not the PS2 word's 0x08)
constexpr uint32_t kButtonA = 0x40;  // (input +52)
constexpr uint32_t kButtonRun = 0x400;  // (LB, the run button: input +48 while held [C b6_padword])
// HCTP motion keys of the switch, valves, steam and crate (hctp2ymks)
constexpr uint32_t kPressButton = 12510;                     // HCTP 12035
constexpr uint32_t kValveOpen = 12511, kValveClose = 12512;  // 12036 / 12037 (the valve on track 1)
constexpr uint32_t kSteamBurn = 12509;                       // 12047
constexpr uint32_t kHitByObject = 12516;                     // 340
constexpr uint32_t kCrateIn = 12513, kCrateOut = 12514;      // 12034 (attacker 0, victim 1, crate 2) / 12043
constexpr uint32_t kShutterOpen = 12525, kShutterClose = 12530, kShutterRest = 12555;
constexpr uint32_t kCratesFall = 12529, kCratesIdle = 12531;
constexpr uint32_t kJumpDown = 12505;  // HCTP 12572
constexpr uint32_t kStepIn = 12506;    // HCTP 12092
constexpr uint32_t kWhipRun = 59;      // 2011: the whipped wrestler's run
// Rooms 31-36: HCTP backstage acts 12000 + n are converted as 12600 + n, the room's object
// acts n (its bank 50102) as 12700 + n (build_room.sh).
constexpr uint32_t kRoomAct = 12600;
// The first SmackDown vs. Raw's rooms 25 / 26: wrestler acts 12000 + n are in the bank as 13000 + n.
constexpr uint32_t kSvrAct = 13000;
constexpr float kHalfPi = 1.5707963f, kPi = 3.1415927f;

// -- Time (one place) ---------------------------------------------------------------------------------------------
// A motion's frame (+24 of a wrestler or a room object) counts world updates - 60 Hz ticks - and one data frame of
// the motion lasts kTicksPerFrame of them: 2011 plays motion data at 30 frames a second, as HCTP does (tick >> 1)
// [C: 2011's own 78PK act 12225 (0, 0), 49 data frames, ran 97 updates with +24 up to 96 - r2_hctp30_ai1, 17 Dec;
// 12545, 1 data frame, ran +24 past 4: the clock goes on past a motion's end]. Lengths in hctp.txt ('key <k> <n>')
// and the converter's frame numbers are data frames; a start frame given to an act start is in ticks.
constexpr int kTicksPerFrame = 2;
constexpr int Ticks(int data_frames) { return kTicksPerFrame * data_frames; }
// The +24 at which a motion of n data frames is on its last frame.
constexpr float LastTick(int data_frames) { return float(Ticks(data_frames < 1 ? 0 : data_frames - 1)); }
// Facing [C: r2_calib, scripted pad, 17 Dec]: a wrestler at yaw y faces (-sin y, -cos y) in the world - yaw 0 faces
// -z; facing a direction (dx, dz) is yaw atan2(-dx, -dz). (re_fighter_2011.md and HCTP_BACKSTAGE.md said (sin, cos).)
inline float YawToward(float dx, float dz) { return same::atan2(-dx, -dz); }
inline float FacingX(float yaw) { return -same::sin(yaw); }
inline float FacingZ(float yaw) { return -same::cos(yaw); }
// Two kinds of room-bank act, two facings:
//  - an act whose root starts at his feet and moves along his facing (climbs, jumps, reactions): 2011's own rule,
//    YawToward - [C crate stack 12541 at yaw -0.80: the body went (+0.5, -0.9) per update, into the wall, r3];
//  - an act placed on a gate or a prop whose root is absolute in that object's frame, +z its way out / front
//    (HCTP sets his rot = the object's): the root's +z lands on (sin y, cos y), so its yaw is the way's + pi -
//    PropFrameYaw [C exit act 15902 (12902), root z -12.4 -> +45.5: at gate 204, yaw -0.05, body z -557.6 -> -513.3,
//    he came in from outside; at 202, yaw 0.73, (102.6,-545.2) -> (124.1,-514.0) - r3_door202 / 204].
// 'way' is the direction it must go in 2011's facing (as the converter's door oyaw, the forklift's heading).
constexpr float kPropFrameTurn = 3.14159265f;
inline float PropFrameYaw(float way) { return std::remainder(way + kPropFrameTurn, 6.2831853f); }
// HCTP's gimmick timers (cool-downs, waits, vanish times, re-arms) count updates and are used as they are (one HCTP
// frame = one 60 Hz update); only motion lengths go through Ticks().

// -- Room data (the mod's hctp.txt) ------------------------------------------------------------------------------
// The motorbike's / shopping cart's run time (rides.cpp).
// A turn or a lean taken up only once it has lasted (the wish flips from one update to the next as he steers: every flip
// started the seat's act anew [C the user's game, build 37]).
struct Settle {
  int now = 0, next = 0, t = 0;
  int To(int want, int after = 5) {
    if (want == now) t = 0;
    else if (want != next) next = want, t = 1;
    else if (++t >= after) now = want, t = 0;
    if (want == now) next = now;
    return now;
  }
};
struct Ride {
  uint32_t man = 0, victim = 0;
  int state = 0, t = 0;
  uint32_t put = 0;  // (the pair act the cart's shove goes on into with a man before it)
  bool placed = false;
  float x = 0, y = 0, z = 0, heading = 0, speed = 0;
  float step = 0;    // (the cart walked with: the way he goes, a yaw; it points at his opponent)
  int run = 0;       // (the cart: 1 he runs with it, 2 the run is over and the button still down)
  float run_yaw = 0, run_turn = 0;  // (the run's way, fixed as it begins, and his turn to it, an update)
  uint32_t hit = 0;  // (slots this act has hit)
  uint32_t flying = 0;  // (the man thrown off the bike: his place, turn and way)
  int fly_t = 0;
  float ox = 0, oz = 0, oh = 0, vx = 0, vz = 0;
  float rise = 0, up = 0;                   // (over the road, and his way up)
  float fx = 0, fz = 0, thrown_at = 0;      // (where he was let go, the bike's speed then: the log's note)
  int se = -1;  // (its engine loop)
  float roll = 0;  // (the bike's wheels: updates into their turn)
  float near_hand = 0;  // (the nearest a man came to his reaching hand)
  Settle lean;     // (-1 / 0 / 1: the way man and bike lean)
  bool ridden = false;  // (its painted shadow is there from the first ride on)
  bool braking = false;
  bool gaining = false, exhaust = false, marks = false;  // (faster than an update before; its effect rows 42 / 43 run)
  int exhaust_left = 0, marks_left = 0;                  // (updates until their emitters switch themselves off)
  struct Lamp { float x = 0, y = 0, z = 0, heading = 0; int left = 0; };
  std::vector<Lamp> lamps;  // (the brake light's trail, one place a record)
  size_t lamp_next = 0;
};
struct Prop {
  std::string name, kind;
  int hid = 0;
  uint8_t attr = 0;
  float x = 0, y = 0, z = 0, ry = 0;
  std::vector<int> recs, tris;
  float mry = 0;  // (mry=: the turn its records are drawn with, where not ry - crate, cars 310/318)
  bool has_mry = false;
  float Drawn() const { return has_mry ? mry : ry; }  // (every MoveRec of its records takes this; ry is for the men's turns)
  bool off = false;  // (off=1: starts off - its collision out until something turns it on, e.g. 221/222)
  std::vector<int> still;  // (records no rest key places: set in place by SetUp)
  float box[6] = {};
  bool has_box = false;
  float zone[6] = {};  // switch / valve: where the button press counts
  bool has_zone = false;
  // run time
  int state = 0;  // 0 at rest, 1 falling / broken, 2 done
  int timer = 0;
  int count = 0;  // roof knock-downs
  bool held = false;
  bool see_through = false;  // (UpdateSeeThrough)
  int cooldown = 0;
  std::vector<std::pair<float, float>> saved_y;  // collision y ranges, for RestoreCollision
  // rooms 31-36: the HCTP tag's params (p=), the record models in order (m=), the HMD shapes the
  // params name as 2011 boxes (h<id>=x0,x1,y0,y1,z0,z1)
  std::vector<float> params;
  std::vector<int> models;
  std::vector<std::pair<int, int>> blend;  // (blend=<model>:<mode>,..: records drawn blended, 0 normal / 1 added - BlendProps)
  std::map<int, std::array<float, 6>> shapes;
  int Blend(size_t i) const {  // record i's blend mode, -1 an ordinary one
    if (i < models.size())
      for (const auto& [model, mode] : blend)
        if (models[i] == model) return mode;
    return -1;
  }
  int bits = 0;  // (car: 1 door off, 2 bonnet off, 4 crushed)
  int body = 0;  // (car: the body model shown, 0 whole / 1 dented)
  uint32_t who = 0;  // (the wrestler it holds: locker, toilet, treadmill)
  Ride ride;  // (kinds bike / pushcart)
  int home = -1;          // (a vehicle that went along through a way: the room it is from, -1 its own)
  uint32_t home_act = 0;  // (that room's first object key)
  std::map<int, bool> shown;  // (on the way: which of its records were shown)
  bool moving_coll = false;  // (a moving prop: its baked collision is out, moving.cpp carries its box)
};
// A steam jet (HCTP particle 32 / 34, toggled by a valve): from (x, y, z)
// along (dx, dz) for len, half width hw, half height hh.
struct Steam {
  int pid = 0, valve = 0;
  float x = 0, y = 0, z = 0, dx = 0, dz = 0, len = 0, hw = 0, hh = 0;
  bool on = false, drawn = false;  // (drawn: its own effect runs, no stand-in puffs)
  int t = 0;
};
struct WeaponSpot {
  int hid, model;
  float x, y, z;
  float yaw = 0;
  bool own = false;  // (HCTP's own weapon, named by its mod's folder; a 2011 stand-in - a number - never appears from a throw)
};
// A door of the HCTP backstage as one stage (world hctp.txt): where it is, the
// door it leads to, and where a fighter coming in through it stands (x, z, yaw).
// HCTP's gates (build_world.py's gate lines) also carry the act the one going
// through plays first and the way he faces for it, and a spot for each of the 8
// fighters coming in (HCTP's own); older lines have one entry spot (ex, ez).
struct Door {
  int id = 0, to = 0;
  float x = 0, y = 0, z = 0, ex = 0, ez = 0, eyaw = 0;
  uint32_t act = 0;
  float oyaw = 0;
  std::vector<std::array<float, 2>> spots;
  // (the door scene, re_doors.md 5.1 - newer door lines: the leaf prop's name and its opening key, the fade's start
  // and length and the black, in act data frames; fade_at < 0: not given)
  std::string leaf;
  uint32_t leaf_key = 0;
  int fade_at = -1, fade_frames = 0, black_at = 0;
};
// A door shot (hctp.txt 'doorcam <door id> <from act frame> <ex> <ey> <ez> <tx> <ty> <tz | @0> <fov degrees>'):
// from that frame of the exit act the camera stands at e looking at t (@0 in place of the three target numbers:
// at the one going through, his root 12 up), fov in degrees.
struct DoorCam {
  int door = 0, from = 0;
  float eye[3] = {}, target[3] = {};
  bool follow = false;
  float fov = 0;
  int cam = 0;  // (a 'doorpath' line's last word, may be missing: which of the gate's cameras)
};
// An area whose moves are shown by a fixed camera (hctp.txt 'areacam <x y z> <radius> <eye x y z> <eye x y z> ..': areacam.cpp).
struct AreaCam {
  float at[3] = {}, r = 0;
  std::vector<std::array<float, 3>> eyes;
};
// A placed HCTP emitter with a 2011 effect (hctp.txt 'fx <row> <slot> <id> <x> <y> <z> <yaw> <always>').
struct FxSpot {
  int row = 0, slot = 0, id = 0;
  float x = 0, y = 0, z = 0, yaw = 0;
  bool always = false;
};
// A button's lamp, a stage model (hctp.txt 'lamp <button id> <stage model> <light set at rest> <set while its cycle runs>').
struct Lamp {
  int hid = 0, model = 0, rest = 0, run = 0;
  int now = -1;  // (the set last asked for)
};
// A stage model drawn see-through while a man's body is in its box (hctp.txt 'stagefade <model> <x0> <x1> <z0> <z1>
// <alpha>', the model counted from the room's first): room 35's tower.
struct StageFade {
  int model = 0;
  float x0 = 0, x1 = 0, z0 = 0, z1 = 0, alpha = 1;
  int now = 128, to = 128;  // (HCTP's alpha byte, 128 solid)
};
// A floor triangle that says which way a computer man whips from it (hctp.txt 'whipdir <247..255> <y> <x z> <x z> <x z>': HCTP's own number,
// 247 up and to the left on the picture, 248 left, 249, 250 down, 251, 252 right, 253, 254 up; 255 up or down).
struct WhipFloor {
  int way = 0;
  float y = 0, at[6] = {};
};
// (HCTP's map of a room for its computer men, comareas.cpp: a box, what it costs, where it leads)
struct ComArea {
  int index = 0;
  float cost = 0, lo[3] = {}, hi[3] = {};
  std::vector<int> links;
};
struct RoomGame;
struct Room {
  std::string dir;
  const RoomGame* game = nullptr;  // ('game <name>': another game's room, null: HCTP's)
  std::string name;                // ('name <text>': the door prompt's, empty: RoomName's)
  std::vector<StageFade> stagefades;
  std::vector<Lamp> lamps;
  std::vector<FxSpot> fx;
  std::map<int, std::string> sounds;  // (hctp.txt 'sound <HCTP SE> <wav in the mod>')
  // (world: the HCTP room number, its stage model ids and gimmick object ids
  // (shown only while it is the current room), its object acts' first key and
  // its floor's extent x0, x1, z0, z1)
  int number = 0;
  int model_lo = 0, model_hi = -1, obj_lo = 0, obj_hi = -1;
  uint32_t obj_act = 12700;
  float area[4] = {};
  std::vector<Door> doors;
  std::vector<DoorCam> doorcams;
  // ('doorpath <door id> <act frame> <ex ey ez> <tx ty tz> <fov> [<camera>]': the disc's own moving shot, instead. A gate
  // may have several cameras: one is picked for each scene, as SYM's MakeCam does)
  std::vector<DoorCam> doorpaths;
  std::vector<int> behind;  // ('behind <stage model> ..': what only the scenes' cameras show, drawn in a door scene only)
  std::vector<AreaCam> areacams;
  std::vector<WhipFloor> whip_floors;
  std::vector<ComArea> com_areas;
  std::map<int, bool> still_done;  // (still records placed once: SetUp)
  int still_unbuilt = 0, still_again = 0;  // (of them: not built before / placed again after a room switch)
  std::vector<int> still_turned;  // (element turn or place not the hctp.txt one before the first placing)
  std::map<int, bool> rec_shown;  // (records ShowRec showed / hid: kept while the room is away)
  // (world: its triangles in HMD 1004 and its climb-spot records, first..last; the weapons put down on
  // its first visit - model, x, y, z)
  int tri_lo = 0, tri_hi = -1, spot_lo = 0, spot_hi = -1;
  std::vector<std::array<float, 5>> spawns;
  std::string weapon_slots;  // ('weapon_slots w w p ..': HCTP's place of each start weapon in its list; w the next one, p taken for good, - free)
  std::map<int, std::vector<std::array<float, 4>>> weapon_balls;  // ('weapon_spheres <folder> x y z r ..', by the weapon's number)
  std::map<int, float> weapon_rest;  // ('weapon_rest <folder> y': its model's underside, y down, that lies on the floor at rest: OURS, the user's wish for the locker door)
  std::map<int, std::vector<std::array<float, 4>>> stand_ways;  // ('stand_way <folder> frame x z degrees ..', the same: HandWays)
  std::map<int, std::array<float, 7>> weapon_blobs;  // ('weapon_shadow <folder> <n> x y z x y z', the same: WeaponShadows)
  std::vector<size_t> spawns_few;  // (of them: only with fewer than six men, a 'spawn' line's last word 'h' - SYM's letter)
  bool visited = false;
  std::vector<std::pair<float, float>> coll_saved;  // (its triangles' y while it is away)
  std::vector<std::pair<uint32_t, std::array<float, 3>>> parked;  // (the weapons left behind in it, and where they lay)
  std::vector<Prop> props;
  std::vector<WeaponSpot> weapons;
  std::map<uint32_t, int> frames;
  bool loaded = false;
  uint32_t last_frame = 0;
  int steps = 1;  // (the game's updates since our last one: 2 on a slow frame, 0 while the match stands still)
  int drop = 0;  // frames left of the roof's fall-in nudge
  std::vector<Steam> steam;
  int set_up_frames = 0;  // frames of object setup done (SetUp)
  // the switch cycle: 0 armed, 1 shutter opening, 2 cart rolling, 3 cart hit
  // something / arrived, 4 waiting, 5 shutter closing
  int cycle = 0, cycle_t = 0;
  float cart_z = 0;
  // the equipment crate: 0 ready, 1 victim shut in, 2 climbing out, 3 resting
  int crate = 0, crate_t = 0;
  uint32_t crate_victim = 0;
  uint32_t crate_key = 0, crate_y = 0;  // (the act he is held on inside: the shut-in's victim track, or the run-in's)
  std::vector<std::array<float, 3>> poles;  // (room 33: the climbable poles' tops)
  int heli_t = 0;                            // (room 33: frames into the helicopter's flight)
  std::vector<std::array<float, 5>> heli;    // (room 33: its flight keys - HCTP frame, x, y, z, yaw)
};
// The rooms of the mod's hctp.txt: one, or (the HCTP backstage as one stage,
// 'room' lines) several, of which the fighters' is the current one.
inline std::vector<Room> g_rooms(1);
inline size_t g_cur = 0;
inline Room& Cur() { return g_rooms[g_cur]; }
inline bool World() { return g_rooms.size() > 1; }

// The rooms' own random numbers (hit-reaction variants, knock-downs, traffic timing): one sequence,
// restarted when the room data loads at the match's start, so both sides of inputs-only netplay draw the
// same ones (the C library's rand is shared with other code: its sequence can differ between the games).
inline uint32_t g_room_rng = 1;
int RoomRand();
void StartRoomRand();  // (at the match's start)
bool RoomMatchOnline();  // (as it was at the match's start: a player who drops out doesn't change it)

// Four questions, one answer in the rooms' own matches; in a ring match with backstage access they differ (docs/BACKSTAGE_ACCESS.md, step B):
// MATCH: the match itself is one of a room's. For the match's own rules.
bool HctpRoomMatch();
// LOADED: ... or a ring match that was loaded with a room. For what is set up at the load, or goes by the weapon.
bool HctpRoomLoaded();
// AWAKE: ... or a ring match while everybody is in the room. For the room's update, picture and sound.
bool HctpRoomActive();
// HIS: AWAKE, and this man (or not one of the men: anything with a place) is in the room - not one who waits at the ring, unseen.
bool RoomMan(const uint8_t* base, uint32_t man);
// The man in place i of the match (0 to 7) as the room's code sees him: 0 for one who isn't in the room.
inline uint32_t RoomChar(const uint8_t* base, uint32_t i) {
  const uint32_t f = Rd32(base + 0x82E3CC50u + 4 * i);
  return f && RoomMan(base, f) ? f : 0;
}
// The special referee (his role, +2624): he comes along from a ring match but fights nobody.
inline bool SpecialReferee(const uint8_t* base, uint32_t man) { return Rd32(base + man + 2624) == 1; }
// A stage model's number in the rooms' own world, as the loaded stage has it (a ring arena: another one; -1: none).
int StageModel(int own);
// One of the room's objects by its record, for a ring match: is it this room's, and is it shown now? (awake only)
bool RoomRecord(int rec, bool* shown);
// An object changes the room's light at the moment (light.cpp).
bool RoomLit();
// Whose numbers count: the meter, damage, how long a man lies, reversals, the computer's specials. In the rooms' own matches theirs; in a ring match
// the ring's go on in the room (Main, 27 Dec). This is the one place to turn that round.
bool RoomNumbers();
// The room mod's row: the match's, or the access's (-1: none). g_active_row is never written for a trip.
int RoomRow();
// The backstage arena (78) is the one loaded: after a match the game goes on to other screens (s22_end30b crashed in
// the model code on the post-match wipe, 'rule 00, arena 29' in its box) - the room code then leaves its objects alone, as if unloaded [L: the cause]
inline bool HctpArenaLive(uint8_t* base) { return Rd32(base + 0x82E3DE00 + 64) == 78 || svr2011::BackstageRoomAwake(); }
// The HCTP room number (hctp=30 the Back Entrance) - its cage rules use room 30's places.
int HctpRoom();

struct FighterState {
  uint32_t fighter = 0;
  int wall = -1;  // the wall prop he holds
  int presses = 0;
  int idle = 0;   // frames since his last press
  int away = 0;   // frames the stick has pointed away from the wall he holds
  int burn_cd = 0;  // frames before steam can burn him again
  float from[4] = {};  // (where he stood and faced when he took the wall)
};
inline FighterState g_fs[8];

// Touched attributes that climb besides 0xDF: the standing cage panels (their
// collision carries the panel's own tag, 0xA0 + prop, in place of 0xDF).
inline bool g_climb_attr[256];
// The climbable cage panels of the current room.
void ClimbAttrs();
bool LoadRoom(const std::string& dir, int start);  // (start: the room number the row starts in, a world)
// First frame(s): what waits hidden (the closing shutter, the steam puffs ...) hidden.
void SetUp(PPCContext& ctx, uint8_t* base);
void SetUpLate(PPCContext& ctx, uint8_t* base);  // (a match's first room, its objects not there in time)

// -- Objects (objects.cpp) ----------------------------------------------------------------------------------------
// The T23 element of a GMPD record id (0 if none).
uint32_t Element(PPCContext& ctx, uint8_t* base, int rec);
bool HasKey(PPCContext& ctx, uint8_t* base, uint32_t key, uint32_t x, uint32_t y);
// One record's objects play (key, x, y) from the room bank.
void PlayRec(PPCContext& ctx, uint8_t* base, int rec, uint32_t key, uint32_t x = 0, uint32_t y = 0);
// A prop's objects play (key, x, y) from the room bank.
void PlayProp(PPCContext& ctx, uint8_t* base, const Prop& p, uint32_t key, uint32_t x = 0, uint32_t y = 0);
void StopPoseCopy(PPCContext& ctx, uint8_t* base, uint32_t obj);
void MoveRec(PPCContext& ctx, uint8_t* base, int rec, float x, float y, float z, float rx = 0, float ry = 0,
             float rz = 0);
// A prop's objects freeze on their current pose (the end of a fall).
void HoldProp(PPCContext& ctx, uint8_t* base, const Prop& p);
void FreezeProp(PPCContext& ctx, uint8_t* base, const Prop& p);
void PlayRecFrom(PPCContext& ctx, uint8_t* base, int rec, uint32_t key, uint32_t x, uint32_t y, float start);
void ShowRec(PPCContext& ctx, uint8_t* base, int rec, bool show);
void ShowRecRaw(PPCContext& ctx, uint8_t* base, int rec, bool show);
void ShowProp(PPCContext& ctx, uint8_t* base, const Prop& p, bool show);
// How solid a record is drawn: 1 solid, below that blended (2011's own object fade).
void FadeRec(PPCContext& ctx, uint8_t* base, int rec, float alpha);
// HCTP's objects that are drawn see-through while they stand before a man.
void UpdateSeeThrough(PPCContext& ctx, uint8_t* base);
// The prop's triangles out of the parking room's collision / back.
void DropCollision(uint8_t* base, Prop& p);
void RestoreCollision(uint8_t* base, Prop& p);
// The room TRIP whose triangles this match took out (a prop's or a room's), 0 none: a restart puts them back only
// into that same TRIP (a reloaded stage has its own, whole).
inline uint32_t g_coll_trip = 0;
// Triangles that somebody else lifted out of the way as the stage was loaded (backstage_access.cpp: all rooms but the one a ring match leads to), with
// their x range as it was: record -> +12, +28. RoomCollision keeps those as the whole ones.
inline std::map<uint32_t, std::pair<float, float>> g_lifted;
// Such a stage has just been loaded, before anything is lifted out of it: what was taken out of the last one is not put back into it.
inline void NewRingStage() { g_lifted.clear(), g_coll_trip = 0; }
// A room in a ring match (docs/BACKSTAGE_ACCESS.md, step B). RoomLoad: as the match is loaded with its stage, once: the room mod's files are read, all is
// at its start, and the code sleeps. RoomWake: under black, everybody placed in the room and the trip under way (BackstageAccessAway): the
// first room as new, its weapons laid out, its 30 set-up updates still to come (Cur().set_up_frames). first: the first time in this match. RoomSleep:
// under black, before anybody is placed at the ring, or as the match starts anew while they are away; twice does no harm. None does anything in a room's own match.
bool RoomLoad(PPCContext& ctx, uint8_t* base);
void RoomWake(PPCContext& ctx, uint8_t* base, bool first);
void RoomSleep(PPCContext& ctx, uint8_t* base);
void RoomSceneBegins(PPCContext& ctx, uint8_t* base);
void RoomAsleep(uint8_t* base);  // (each update meanwhile)
inline uint32_t g_ring_stage = 0;  // (the stage RoomLoad was called with; 0: a room's own match)
inline bool g_woken = false;       // (between RoomWake and RoomSleep)
inline bool g_trip_places = false;  // (just woken: the trip's own code sees to the arrival and the black, not UpdateWorld)
// A restart (the room read again): every triangle this match took out put back, the rooms' climb spots on, the
// first room's records shown again - before LoadRoom forgets what was taken out.
void PutBackRooms(PPCContext& ctx, uint8_t* base);
// A weapon lying at (x, y, z).
int SpareWeapon(const uint8_t* base, int model);  // (one made here earlier that a restart put out of use: its slot, -1 none)
bool TakeInHand(PPCContext& ctx, uint8_t* base, uint32_t man, int model);  // (weaponuse.cpp: one that lies by him)
bool SpawnWeapon(PPCContext& ctx, uint8_t* base, int model, float x, float y, float z, float yaw = 0);  // (was it made?)
// How full the weapons' three tables are: the match's 72 objects, the action list (48) and the collision list (64). Every weapon made enters
// all three; the wrestlers are in both lists too. The game never looks whether the lists have room;
// weapons_page.cpp leaves out what doesn't fit, with a log line (docs/MATCH_LIMITS.md).
struct WeaponUse {
  int objects = 0, action = 0, collision = 0;
  static constexpr int kObjects = 72, kAction = 48, kCollision = 64;
  bool Full() const { return objects >= kObjects || action >= kAction || collision >= kCollision; }
  std::string Text() const;  // 'N of 72 weapon objects in use, action list N of 48, collision list N of 64'
};
WeaponUse WeaponsInUse(PPCContext& ctx, uint8_t* base);
// The weapon HCTP makes of object 'hid' at (x, z): its nearest 'weapon' line within 20 (any: one of several at the same
// place, by chance).
void DropWeapon(PPCContext& ctx, uint8_t* base, int hid, float x, float z);
int Frames(uint32_t key, int fallback);
uint32_t ObjAct();  // (12700; the world: each room its own)
float Param(const Prop& p, size_t i, float fallback = 0.0f);
Prop* FindKind(const char* kind, int nth = 0);
bool InZone(const Prop& p, float x, float y, float z);
// Inside a prop's collision extent (x, z) grown by m.
bool InBox(const Prop& p, float x, float z, float m);
// Inside one of a prop's HMD shapes grown by m (y: from m above its top to its foot).
bool InShape(const Prop& p, int id, float x, float y, float z, float m);
int RecOfModel(const Prop& p, int model);
// One of a prop's models plays (key, x, y) / is shown or hidden.
void PlayModel(PPCContext& ctx, uint8_t* base, const Prop& p, int model, uint32_t key, uint32_t x = 0,
               uint32_t y = 0);
void ShowModel(PPCContext& ctx, uint8_t* base, const Prop& p, int model, bool show);
// Later: a model shown / hidden some frames from now (HCTP's vanish frames).
struct LaterShow {
  int frames;
  size_t prop;
  int model;
  bool show;
};
inline std::vector<LaterShow> g_later;
void Later(const Prop& p, int hctp_frames, int model, bool show);
void UpdateLater(PPCContext& ctx, uint8_t* base);
uint32_t RoomKey(float hctp_act);
// HCTP's high-ground acts 12500-12599 are converted as 12800 + (n - 12500).
uint32_t HighKey(int hctp_act);

// -- Fighters (fighter.cpp) ---------------------------------------------------------------------------------------
// A wrestler's yaw facing the way a prop at object yaw a faces (turned by 'turn').
float FighterYaw(float object_yaw, float turn = 0.0f);
void PlaceFighter(uint8_t* base, uint32_t f, float x, float y, float z, float yaw);
// His root (*(f+2596)'s 'CMMD' +176..+184 - what an act start re-bases +288 on): found once an update (NoteRoots),
// written by PlaceFighter (PlaceRoot).
void NoteRoots(PPCContext& ctx, uint8_t* base);
void ForgetRoots();
// His body still where PlaceFighter put it, exactly at his place (his feet): true, and where his hips were from the place
// before that. False once the game has moved the body, or if the core didn't place him.
bool HeldAtPlace(uint8_t* base, uint32_t f, float* off);
void PlaceRoot(uint8_t* base, uint32_t f, float x, float y, float z);
void ShiftMan(uint8_t* base, uint32_t f, float dx, float dy, float dz);  // (all of him by the same way: the winner's scene)
// The winner's scene after a room's own match (victory.cpp): at the bell; once an update, true while it plays; its camera, moved into the room.
void WinnerSceneBell(uint8_t* base);
bool WinnerScene(PPCContext& ctx, uint8_t* base);
void WinnerSceneForget();  // (a room is loaded, a match anew)
bool WinnerSceneSeen();  // (it has begun in this match: another game's own update isn't called again)
bool WinnerView(uint8_t* base, uint32_t eye, uint32_t dir);
// His pose taken at once at the next pose pass, not blended from the act before.
void SnapPose(uint8_t* base, uint32_t f);
std::string LimbLogFields(uint8_t* base, uint32_t f);  // (lfoot= rfoot= lknee= rknee= blend=)
// A wrestler put somewhere for good: placed now and again at the start of the next kHeldFrames world frames.
constexpr int kHeldFrames = 10;
struct Held {
  uint32_t f = 0;
  float x = 0, y = 0, z = 0, yaw = 0;
  int frames = 0;
  bool put = false;  // (placed before this frame's update: counted once the match has gone on - HctpRoomUpdate)
};
inline Held g_held[8];
// What a file remembers from one update of the match to the next goes back to its start with every match: the file registers how, beside
// the thing itself. Run when the rooms are loaded and once more at the bell (hctp_room.cpp), so nothing of an earlier match, or of the
// wait before this one, is left in it: two PCs must begin alike. Not for what the rooms' files or the stage's objects set up.
inline std::vector<void (*)()>& MatchStarts() {
  static std::vector<void (*)()> all;
  return all;
}
struct AtMatchStart {
  explicit AtMatchStart(void (*fresh)()) { MatchStarts().push_back(fresh); }
};
template <typename T, size_t N>
void Fresh(T (&a)[N]) {
  for (T& v : a) v = T{};
}
void PlaceBody(uint8_t* base, uint32_t f, float x, float y, float z, float yaw);
void MoveWalk(uint8_t* base, uint32_t f, float dx, float dy, float dz);  // (the backstage walk's own place: what the game's collision moves too)
void PlaceFighterHeld(uint8_t* base, uint32_t f, float x, float y, float z, float yaw);
// PlaceFighter tells the act player where it put him (his running act's start place and held yaw: act.cpp).
void ActPlaced(uint32_t f, float x, float y, float z, float yaw);
// The wrestler nearest to f (another one), and the squared distance.
uint32_t Nearest(uint8_t* base, uint32_t f, float* d2);

// -- Room 30 (room30.cpp) -----------------------------------------------------------------------------------------
uint32_t FallKey(const Prop& p);
void KnockOver(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f);
float PropFrame(PPCContext& ctx, uint8_t* base, const Prop& p);
void UpdateFall(PPCContext& ctx, uint8_t* base, Prop& p);
// 1 inside the standing cage, 2 round it, 0 elsewhere (side: which of its sides he is by)
int CageCell(uint32_t f, uint8_t* base, int* side);
bool OnRoofHalf(const Prop& p, float x, float y, float z);
void BreakRoof(PPCContext& ctx, uint8_t* base);
void DropIn(uint8_t* base);
int WallPartner(int i);
void BreakWall(PPCContext& ctx, uint8_t* base, int i);
void UpdateWall(PPCContext& ctx, uint8_t* base, Prop& w);
void PressSwitch(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const Prop& sw);
void UpdateCycle(PPCContext& ctx, uint8_t* base);
Steam* SteamOf(const Prop& valve);
void SetSteam(PPCContext& ctx, uint8_t* base, Steam& st, bool on);
void TurnValve(PPCContext& ctx, uint8_t* base, uint32_t f, int i, Prop& v);
void UpdateSteam(PPCContext& ctx, uint8_t* base);
bool ShutIn(PPCContext& ctx, uint8_t* base, Prop& cr, uint32_t att, uint32_t victim);
// HCTP's run-in (CGmShutObject case b): he runs into the crate by himself and is in it until 420. -> started
bool RunIn(PPCContext& ctx, uint8_t* base, Prop& cr, uint32_t f, int i, bool whipped);
constexpr uint32_t kCrateRunIn = 12632;  // HCTP 12032 (him 0, the crate 1)
void UpdateCrate(PPCContext& ctx, uint8_t* base);
// (dry: only whether he could, nothing done)
bool EdgeJump(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z, bool dry = false);

// -- The first SvR's rooms 25 / 26 (room_svr.cpp) ---------------------------------------------------------------
struct FState;
void Room26Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x, float y,
                   float z, bool grapple);
void UpdateRoom26(PPCContext& ctx, uint8_t* base);

// -- Room 31 (room31.cpp) -----------------------------------------------------------------------------------------
void CarHit(PPCContext& ctx, uint8_t* base, Prop& c, uint32_t f, int i, float x, float y, float z, bool reacts,
            int force = 0);
void CarCrush(PPCContext& ctx, uint8_t* base, Prop& c, int i);
void RepeatHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i);
void PowerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i);
bool HammerThrow(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t att, uint32_t victim, float z);
void UpdateMoveCar(PPCContext& ctx, uint8_t* base);
bool Room31Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z);
struct Forklift {
  uint32_t rider = 0;
  int state = 0;  // 0 free, 1 getting on, 2 driving, 3 getting off
  int t = 0;
  float x = 0, z = 0, heading = 0, speed = 0;
  bool moved = false;
  int crate = 0, crate_t = 0;  // 0 on the forks, 1 tipped off them, 2 gone
  bool smoke = false;  // (its exhaust runs)
  float tip_x = 0, tip_z = 0, tip_h = 0;  // (where the lift stood when it tipped off)
  int crate_in = 0;  // (updates a new crate still has to fade in)
  Settle turn;
  float lift = 0, lift_to = 0, lift_s = 0;  // the forks: how far up, where to, and how fast they go
  int se = -1;  // (its engine loop while driven: audio.cpp's handle)
};
inline Forklift g_fork;
bool ForkliftGetOn(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i, float x, float z);
void UpdateForklift(PPCContext& ctx, uint8_t* base);
bool OffTrailer(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st);  // (a grapple move on the trailer's roof: thrown off it)

// -- The motorbike and the shopping cart (rides.cpp) ----------------------------------------------------------------
bool IsRide(const Prop& p);
// How far from him a blow reaches a man riding the forklift, the motorbike or the cart (the vehicle keeps men off him);
// 0: he isn't riding, or can't be hit there (getting on or off, dragging a man).
float RiderReach(uint8_t* base, uint32_t f, float x, float z);
bool HasRide(uint32_t f);  // he is on a vehicle of the room's or has the cart, from getting on until he is off
bool KnockOffForklift(PPCContext& ctx, uint8_t* base, uint32_t f);
void RideSpot(Prop& p, float* x, float* y, float* z);
// Where the vehicle he rides or is dragged by stands (false: he is on none).
bool RiderPlace(uint32_t f, float* x, float* y, float* z);
// Someone is on a vehicle, or getting on or off one.
bool RideInUse();
// Where the body of a man dragged, thrown off the bike or sent in the cart is (x, z), from his act's own way: each placing
// writes his place over his body's, so for him HipsOf can't read it.
bool CarriedBody(uint32_t f, float* x, float* z);
bool SeatedBody(uint32_t f, float* x, float* z);  // (the same for the one who sits on the bike)
bool ThrownOffBike(uint32_t f, float* vx = nullptr, float* vz = nullptr);  // (from tick 82 of 12089 on HCTP counts him as whipped)
const char* RideOf(uint32_t f);  // (what Y does for the one on it, null: he is on none)
bool RideTake(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i);
void UpdateRides(PPCContext& ctx, uint8_t* base);
void RidesQuiet();

// -- Room 32 (room32.cpp) -----------------------------------------------------------------------------------------
void LockerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i);
void ToiletHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i);
void ShowerHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i);
void RackHit(PPCContext& ctx, uint8_t* base, Prop& r, uint32_t v, int i);
void WallHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i);
void SandbagHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, float push);
bool ToiletDoorBox(const Prop& p, float* x, float* z);
void BagSolid(uint8_t* base);  // (a man is put out of the bag, where it hangs now)
void TreadmillOn(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f, int i);
// The breakable wall's model k shown at its place, or hidden and put under the floor (room32.cpp).
void BrokenWallShow(PPCContext& ctx, uint8_t* base, const Prop& p, size_t k, bool show);
bool Room32Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z);
void UpdateRoom32(PPCContext& ctx, uint8_t* base);

// -- Room 33 (room33.cpp) -----------------------------------------------------------------------------------------
struct Taxi {
  float speed = 0, top = 1.0f, gain = 0.02f, along = 0;
  int wait = 0;  // frames before it (re)starts
  bool exploded = false;
  int kind = 0;   // HCTP's four (540-543), drawn at each start
  int wreck = 0;  // updates since it blew up
  int hold = 0;   // updates it stands still for two men or more on it
  uint32_t riders = 0;  // (by slot, the last update)
};
inline std::map<size_t, Taxi> g_taxis;
// A taxi's body as the game's collision sees it, in its own frame (x the way it drives, y up is negative), the same on both sides:
// its tips (in the middle) and corners, where bonnet and boot end, the roof. (moving.cpp)
struct TaxiShape {
  float tail, back, boot, roof0, roof1, bonnet, front, nose;  // along x, from behind
  float half, roof_half, roof, boot_y;                        // (across; up)
  bool boot_climb;                                            // (0xD9 on the boot too)
};
void TaxiSolid(uint8_t* base, size_t prop, const TaxiShape& s, float x, float z, float ux, float uz);
struct Pole {
  float x, y, z;
  uint32_t who = 0;
  int timer = 0;
  int step = 0;  // 0 up it, 1 climbing down
};
inline std::vector<Pole> g_poles;
void SetPoles();
void ForgetBag();
bool PoleClimb(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float y, float z);
bool HeliGrab(PPCContext& ctx, uint8_t* base, uint32_t f, int i, float x, float z);
void WindowHit(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t v, int i);
void Room33Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, uint8_t touched, float x,
                   float y, float z);
// A turn as HCTP and 2011 build one: rows the axes, about x, then y, then z.
using Mat3 = std::array<float, 9>;
Mat3 Turn(float rx, float ry, float rz);
Mat3 operator*(const Mat3& a, const Mat3& b);  // (a first)
// A record's model bent at its bones 1 .. rot.size(): each one's own turn (objects.cpp). false: it has not that many bones.
// Seen from the next MoveRec on.
bool BendRec(PPCContext& ctx, uint8_t* base, int rec, const std::vector<Mat3>& rot);
// HCTP's GmPendulum (0x26b780-0x26c0a0), what the sandbag and the helicopter's ladder swing by: 3 degrees an update.
struct Pendulum {
  float most, steady, divisor, down;  // the greatest power, the step it holds still at, what the power is divided by, x an update
  bool moving = false;  // (HCTP's SetIsMove: what it hangs from moves, and it trails behind; else it goes the way it is pushed)
  float last = 0, before = 0, power = 0, phase = 0, angle = 0;
  void Update(float input);  // (pushed up: the angle goes below 0)
  void Reverse();
};
struct Heli {
  uint32_t rider = 0;
  // (0 on its path; 1 a man hangs on it: it is where he steered it; 2 on its way back to the path)
  int free = 0, back = 0, hold = 0;
  float x = 0, y = 0, z = 0, vx = 0, vz = 0, from[3] = {};
  float rx = 0, rz = 0;  // (its tilt)
  Pendulum px{40.0f, 4.0f, 60.0f, 0.98f, true}, pz{40.0f, 4.0f, 60.0f, 0.98f, true};
  int t = 0;
  int se = -1;  // (its rotor loop: audio.cpp's handle)
  int faint = -1;  // (1 its body faint, 0 solid, -1 not said yet: both put right)
};
inline Heli g_heli;
bool HeliPos(float* x, float* y, float* z, float* yaw);
void UpdateHeli(PPCContext& ctx, uint8_t* base);
void UpdateRoom33(PPCContext& ctx, uint8_t* base);

// -- Rooms 35 / 36 (room35.cpp) -----------------------------------------------------------------------------------
void UpdateLion(PPCContext& ctx, uint8_t* base, Prop& p);
bool FountainThrow(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t att, uint32_t victim, float x, float z, float ix, float iz);
// wallclimb.cpp: the walls that can be climbed (at a run) from the floor at height y: 5 in front of them, and the way into them.
struct ClimbFace {
  float x = 0, z = 0, dx = 0, dz = 0;
  uint8_t attr = 0;
};
std::vector<ClimbFace> ClimbFaces(uint8_t* base, float x, float y, float z, bool moving = false);  // (moving: the taxis' too)
bool MovingTris(uint8_t* base, uint32_t* recs, uint32_t* n);  // (moving.cpp: the taxis' triangles)
// interact.cpp: the nearest top of a ladder that leads down, at height y.
bool LadderTop(float x, float y, float z, float* tx, float* tz);
void Room35Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st, float x, float y, float z);

// -- The HCTP backstage as one stage (world.cpp) ------------------------------------------------------------------
struct Stash {  // (the per-room state kept outside Room while a room is away)
  std::vector<LaterShow> later;
  std::map<size_t, Taxi> taxis;
  std::vector<Pole> poles;
  bool poles_set = false;
  Heli heli;
  Forklift fork;
};
inline std::vector<Stash> g_stash;
// (a room is new each time one comes back to it, as in HCTP - FreshRoom, world.cpp: the rooms as loaded, and where each
// record's element stood, turned, before anything moved it)
inline std::vector<Room> g_fresh;
inline std::map<int, std::array<float, 6>> g_rest;
inline bool g_rest_done = false;
void NoteRest(PPCContext& ctx, uint8_t* base);
void ParkWeapons(uint8_t* base, Room& r, const Door* near_door = nullptr);
bool WeaponStage(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t w, uint32_t ball, uint32_t out);  // (a loose weapon's stage check: weaponuse.cpp)
inline bool g_box_set = false;
inline bool g_world_set = false;  // (the other rooms' collision and climb spots taken out)
inline int g_came_by = 0;        // the door everyone came into this room by (GoThrough; 0: the match's first room)
inline int g_door_cd = 0;         // updates before a door takes anyone again
constexpr int kGateWait = 300;    // (a room's gates in its first updates, at the match's start too [C CGate4::Action 0x22f720, re_doors.md 1.1])
inline int g_door_hold[8] = {};   // frames each fighter has walked into a door
// (a gate's exit act under way: the door, the one going through and the frames since; at most 200)
struct Going {
  const Door* door = nullptr;
  int who = -1, frames = 0;
  std::array<std::array<float, 4>, 8> wait{};  // (where the others stand meanwhile: x, y, z, yaw)
  bool ride = false;  // (on the bike or the forklift: no exit act, he rolls out - rideway.cpp)
  int settle = 0;  // (updates since black, the leaver stood up: the switch waits until his body has come home)
  bool plain = false;  // (a door line with act 0, or an act the bank hasn't: no scene, the screen goes black and the room changes. No HCTP gate)
};
inline Going g_going;
// The motorbike and the forklift along through an open way (rideway.cpp; ours, HCTP has none of it).
// The way a player on one of them stands at and may take now (its button is Y; null: none).
const Door* RideWay(uint8_t* base, uint32_t f);
void RideWayStart(uint32_t f);
bool RideRolls(uint32_t f, float x, float z, float* yaw);  // (he rolls out: toward this turn)
bool RideWaits(const Prop& p);  // (between the rooms: nobody is on it, and it pushes nobody)
void RideWayBlack(PPCContext& ctx, uint8_t* base);
std::vector<Prop> RideWayPack(PPCContext& ctx, uint8_t* base, Forklift* fork);
void RideWayUnpack(PPCContext& ctx, uint8_t* base, std::vector<Prop> packed, const Forklift& fork, const Door& t);
void RideWayPlace(const Door& t, float* x, float* z);
void RideWaySpot(const Door& t, int i, int rider, float* x, float* z);
void RideWayOn(PPCContext& ctx, uint8_t* base);
void ForgetRideWay();
int RideHome();
bool RideRow(int row);
bool RideSe(int se);
// (their own ends of it, rides.cpp and room31.cpp)
bool BikeCanLeave(const Prop& p);
void BikeLeft(PPCContext& ctx, uint8_t* base, Prop& p);
void BikeStands(PPCContext& ctx, uint8_t* base, Prop& p);
bool BikeSeat(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f);
bool ForkliftCanLeave();
void ForkliftLeft();
void ForkliftStands(PPCContext& ctx, uint8_t* base, Prop& p);
bool ForkliftSeat(PPCContext& ctx, uint8_t* base, Prop& p, uint32_t f);
// A wrestler moved between spots (doors, the door test - world.cpp): placed, stood up, placed again, then checked
// each update until he holds there (ArrivalUpdate: true while it runs - the screen held black when ArriveFade(true),
// the camera snapped at its end). Arriving(f): he is one of them.
void ArriveAt(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float y, float z, float yaw, const char* why);
void ArriveFade(bool black);
bool ArrivalUpdate(PPCContext& ctx, uint8_t* base);
bool Arriving(uint32_t f);
// He was put into another room and hasn't been posed there yet, however long ago that was (world.cpp); let go: the walk's taken-over pose is out.
bool PoseFromOldRoom(uint32_t f);
void PoseLetGo(uint32_t f);
void PoseIsOld(uint8_t* base, uint32_t f);  // (mark him: ArriveAt does; a man shown again elsewhere in the same room needs it too)
void PoseUpdate(uint8_t* base);
bool ArrivalActive();
// The test aid SVR2011_TEST_HCTP_PARK1 lets its man go for good at a door switch (b6: it dragged him off the arrival).
inline bool g_park_off = false;
// Test aid SVR2011_TEST_HCTP_IDLE1=1: wrestler 1 stands (hctp_room.cpp), takes no door of his own (world.cpp) and
// lands no hit or grab (room30.cpp's veto) - his CPU still thinks, but nothing comes of it.
// =2: he isn't put back on his place, so that a push shows (a computer man's own walk too, on his feet).
inline const bool g_idle1 = std::getenv("SVR2011_TEST_HCTP_IDLE1") != nullptr;
inline const bool g_idle1_free = g_idle1 && *std::getenv("SVR2011_TEST_HCTP_IDLE1") == '2';
// =3: as 1, for everyone but wrestler 0 (a walk with four or six men: nobody takes hold of the walker).
inline const bool g_idle_all = g_idle1 && *std::getenv("SVR2011_TEST_HCTP_IDLE1") == '3';
inline bool IdleMan(uint32_t i) { return g_idle1 && (i == 1 || (g_idle_all && i > 1)); }
// The spot an arriving wrestler is being held on (false: he isn't arriving).
bool ArrivalSpot(uint32_t f, float* x, float* y, float* z);
// The camera's log at a door (world.cpp): the built view each frame; counting 120 frames on from the fade in.
void CameraLog(uint8_t* base, uint32_t eye, uint32_t dir, float zoom, bool door);
void CameraLogAfterFade();
// Updates since the arrival's placing (-1: none running).
int ArrivalUpdates();
void ForgetArrival();
// The screen's fade at a gate: black over the act's last kFadeFrames, back in over kFadeFrames in the new room.
// Set by the game's frame, drawn by the door prompt overlay.
constexpr int kFadeFrames = 20;
inline std::atomic<float> g_fade{0.0f};
inline int g_fade_in = 0;
// Updates everyone still waits once that fade-in is over.
constexpr int kArrivePause = 30;
inline int g_arrive_pause = 0;
void RoomBox(uint8_t* base, const Room& r);
// The door scene (doorscene.cpp): started by the trigger, run each update (-> the switch is due), ended at the switch.
bool DoorSceneActive();
bool DoorPadsStopped();
void PublishAccessPrompt(int port, const char* text);  // (a ring match's way backstage: world.cpp)
// The men whose pads alone are stopped (0: nobody; a room game sets them once an update - sym/train.cpp). A CPU's pad may be read on another thread
inline std::atomic<uint32_t> g_pad_held[8] = {};
inline bool PadHeld(uint32_t f) {
  for (const auto& h : g_pad_held)
    if (f && h == f) return true;
  return false;
}
bool DoorHitsVetoed();
void DoorSceneStart(PPCContext& ctx, uint8_t* base, const Door& d, uint32_t leaver);
bool DoorSceneUpdate(PPCContext& ctx, uint8_t* base, int u, int act_updates);
// A door's leaf (in the current room) back to its rest pose.
void DoorLeafRest(PPCContext& ctx, uint8_t* base, const Door& d);
void DoorSceneSwitched(uint8_t* base);
void BehindDoors(PPCContext& ctx, uint8_t* base);  // (the room's 'behind' models: drawn during a door scene, else not)
void ForgetBehind();                                // (their stage is gone)
// Before the game's update: every pad stopped while the scene runs and 30 updates after.
void DoorSceneBeforeFrame(uint8_t* base);
void ForgetDoorScene();
// A camera trip of no gate: 'doorpath' lines with an act's number in the gate's place (SYM's train, 15921 and 15920). Sets the view of its
// update u, pads stopped until TripOver. false: the room has no such lines, nothing is changed.
bool TripShot(uint8_t* base, int id, int u);
void TripOver();
// A picture from one place for as long as it is set anew each update (SYM's fixed cameras in play, sym/fix_camera.cpp); pads and HUD go on.
// dir: length 1; away: how far off what it shows is; zoom: how much closer than the match's lens. A gate's scene and a trip go first.
void FixedShot(const float eye[3], const float dir[3], float away, float zoom);
void FixedShotOver();
// The winner's picture: called once an update with u from 0 to of - 1, it shows him from the front, coming nearer, as HCTP's scene for a man
// without his own does. At u = of (or without a man) the view is given back and the answer is false. It stops no pads and hides nobody.
bool WinnerShot(PPCContext& ctx, uint8_t* base, uint32_t man, int u, int of);
void WinnerShotOver();  // (sooner; ForgetDoorScene does it too)
// What wrestler `who` (0 to 7) has in his hands isn't drawn (each update anew) / is drawn again.
void HeldUnseen(uint8_t* base, int who, bool unseen);
bool SymCameraSide(float* dx, float* dz);  // (a SYM room's match camera: the way from what it looks at to it, on the floor; by the match alone)
uint32_t WinnerShotMan();  // (whom WinnerShot shows now; 0: nobody)
// The game's pause menu is open and the match stands still: a door scene waits where it is, and neither its black nor its hidden HUD
// is over the menu.
inline std::atomic<bool> g_match_paused{false};
bool MatchPaused(uint8_t* base);  // (once an update, after Cur().steps is set; true: a room with 'game', nothing of it goes on)

// -- HCTP's camera behaviour (camera.cpp): the follow camera's view, its heading / pitch / easing --
// A room's camera numbers - hctp.txt 'cam <room> key=value ...' (keys yaw, pitch, dist=min,max, k, pad, solo, ease);
// a room without a line uses these defaults. HCTP [C re_camera 2.2-2.3]: yaw +-9.2 deg, pitch 11.25 deg, eye eased
// 0.12 a frame; the distance follows the spacing s of the wrestlers, d = (s + pad) x k, held to dist. k 2.5: HCTP's
// fit (4.3, the middle of its 300-440 px band at 23.5 deg) over 2011's wider lens, ~40 deg at 16:9 [L; cam_k25_sheet:
// right in 33-36]; dmin 100 keeps a close pair head to toe (k25 sheet: at 75, 32's near man filled the frame from
// the knees up). One wrestler alone counts as s = solo (HCTP: his box 3x as wide)
// With 'fit=1' (the converter's lines from mods_b47 on) HCTP's own way of framing instead: fitcam.cpp, k 2.5 = its size.
struct CamParams {
  float yaw = 9.2f, pitch = 0 /* not given: 11.25, with fit=1 22.5 */, dmin = 100.0f, dmax = 450.0f, k = 2.5f, pad = 12.0f, solo = 20.0f, ease = 0.12f;
  bool from_line = false;
  bool fit = false;    // ('fit=1': HCTP's own framing, fitcam.cpp - then dist, pad, solo and ease do nothing)
  float zero[2] = {};  // ('zero=x,z': where the disc's own 0, 0 of the room lies)
  bool has_zero = false;
  bool turns = false;           // ('pivot=x,y,z', only read in a room with 'game': its camera goes round this point)
  float pivot[3] = {};
  bool slow = false;            // ('slow=1': that camera settles for 3 updates of 10 passes as the room comes up, not 2 of 5)
};
inline std::map<int, CamParams> g_cam_params;  // (by HCTP room number)
CamParams SymParams(int room);  // (any room's, HCTP's too: its 'cam' line, else the usual)
void HctpCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir, bool backstage_frame);
// The way the stick is turned by in a room (camera.cpp): pi, the way every room's camera looks (our -z). A room of another game whose
// camera turns the stick sets it in its update of the match; a room's load puts pi back.
inline float g_stick_way = 3.14159274f;
// from_view: called as a view was built - in a room's own match nothing is written then, only told (true) that the way is the room's.
bool StraightStick(uint8_t* base, bool from_view = false);  // (true: a room is on)
void ForgetCamera();
void UpdateSymCamera(uint8_t* base);  // (a SYM room's match camera, once an update of the match: the stick goes by it)
struct Sum;
void SumSymCamera(Sum& room);
void RestartSymCamera();  // (everyone stands at an arrival: SYM makes its match camera anew there)
// The same camera backstage from a ring match, where no room is loaded: who / hips - the men in the room. A step of it once an update of the
// match (steps: how many the match's clock went on), and its picture. (backstage_access.cpp)
void AccessSymStep(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, int steps);
bool AccessSymPicture(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, float* eye,
                      float* ahead);
bool LastView(float eye[3], float target[3]);  // (the last one it made; false: none yet)
// HCTP's own framing (fitcam.cpp): who / hips - the men and their bodies, ours. -> the eye and what lies 100 ahead of it; false: not in use.
float GameLens(const uint8_t* base);  // (2011's lens at this moment: half the picture's height at a distance of 1)
bool FitCamera(uint8_t* base, const CamParams& cp, int room, const uint32_t* who, const float (*hips)[3], int count, float* eye,
               float* ahead);
void ForgetFit();
// The rooms' fixed cameras (areacam.cpp): once an update after ReadStates; the view it wants (false: none).
void UpdateAreaCam(PPCContext& ctx, uint8_t* base);
bool AreaCamView(float* eye, float* dir, float* zoom);
bool AreaCamOn();
void ForgetAreaCam();
// -- HCTP music and room ambience (audio.cpp, hctp-audio) --
void AudioLoad(const std::string& dir);   // reads hctp.txt's music / amb lines; stops any voices still playing
void UpdateAudio(uint8_t* base);          // beside UpdateFx: starts, next track, room switch, pause, levels
void AudioDoor();                         // the door scene's fade to black starts (once per scene)
void AudioRestart();                      // a stage change (SYM only): the song fades over 1 s, then starts again in the next room
void AudioStop(const char* why);          // room unloaded / before a reload
// The winner's scene after a match, both from the game's thread: as it starts (the match's music and the bed stop, his theme
// and the cheer play on), and as its last fade to black starts, or it is cut short. man: the winner, of a pair the first;
// 0: the game itself plays his theme (its end task, sub_82322DA0) - it is heard and faded all the same, only the cheer is added.
void AudioWinner(uint8_t* base, uint32_t man);
void AudioWinnerOver();
int WipeState(const uint8_t* base);  // the logo wipe between two pictures: 0 at rest, 1 closing, 2 covers the picture or opens
// (stage 2, place sounds - audio.cpp, hctp-audio)
void SoundEar(float x, float y, float z);   // the camera eye in room units, each update
int PlaySe(uint8_t* base, int se, int var, float x, float y, float z, bool loop);   // -> handle, -1 if none / silent
void StopSe(int handle);
void ActSounds(uint8_t* base, uint32_t act, float from, float to, float x, float y, float z);   // HCTP frames (from, to]
void SeMove(uint8_t* base, int handle, float x, float y, float z);   // a playing sound follows what makes it
void SePitch(int handle, float semitones);                           // its pitch, off the file's own
// The room's objects' act sounds, each update (objects.cpp): their key / clock read off the object, as a wrestler's.
void PropSounds(PPCContext& ctx, uint8_t* base);
void ForgetPropSounds();
void GoThrough(PPCContext& ctx, uint8_t* base, const Door& d, int who);
void UpdateWorld(PPCContext& ctx, uint8_t* base);
void ForgetClock();

// -- Room 30's cage fence (room30.cpp) ---------------------------------------------------------------------------
bool FenceBlocks(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t target);

// -- The fighter-state reader (state.cpp): the only code that reads "standing / lying / thrown" from act numbers --
enum class Pose : uint8_t {
  Unknown,
  Stance,        // fighting stance (1700-1859)
  Idle,          // the backstage walk act (20500), standing still
  Walk,          // walking: the backstage act moving, or the ring walk
  Run,           // running by himself
  WhipRun,       // running after an Irish whip
  Hit,           // being hit (300-699)
  Strike,        // a strike
  RunStrike,     // a running strike
  WeaponStrike,  // a weapon strike
  PairDrive,     // in a paired act, the one who drives it (track 0)
  PairDriven,    // in a paired act, the one it is done to (track 1)
  LyingUp,       // lying face up (act 0, 441-452)
  LyingDown,     // lying face down (act 1, 471-482)
  Down,          // on the ground otherwise (2-19)
  GettingUp,     // 20-48
  Fall,          // falling (660-666, or the falls flag)
  Climb,         // 2011's own climbs
  Entrance,      // entrances / cinematics
  RoomAct,       // an act of the room bank (12500-13199): the act player knows it
};
struct FState {
  uint32_t f = 0;
  uint32_t act = 0, x = 0, y = 0;  // act (+212), its variant and track
  float frame = 0;                 // motion frame (+24)
  float px = 0, py = 0, pz = 0;    // position (+288)
  uint32_t partner = 0;            // +96
  bool paired = false;             // in a paired act (the partner points back)
  bool weapon = false;             // holds a weapon
  Pose pose = Pose::Unknown;
  // since the last update (after its changes): his act and pose then, and whether he moved
  uint32_t prev_act = 0;
  Pose prev_pose = Pose::Unknown;
  bool moving = false;
  float speed = 0;  // x / z distance since the last update
  bool has_prev = false;                    // the same fighter was in the slot at the last update
  float prev_px = 0, prev_py = 0, prev_pz = 0;  // where the last update left him (after its changes)
  // buttons that went down this update (input +52 bits not set at the last update): a held button is one press
  // [C r2: +52 stays set while X is held - one 300 ms X read as a press every update]
  uint32_t pressed = 0;
  uint32_t buttons = 0;  // (all that are down, a kept A too)
  // Run / WhipRun kept for a touch head-on within kRunTouch updates of a run: he slows on the update he hits what he
  // ran into and reads as a walk then (b3 207: 0.9 an update, then 0.3 touching the crate) - every "is he running"
  // test reads pose, so all run-only triggers see it (state.cpp)
  bool ran_into = false;
};
const char* PoseName(Pose p);
// A fresh read (no "since the last update" fields).
FState ReadState(uint8_t* base, uint32_t f);
// Once an update: ReadStates before the room code, NoteStates after it (what "last update" means next time).
void ReadStates(uint8_t* base);
int CartHitSe();  // (audio.cpp: the sound of a man hit by the shopping cart)
void WeaponsLetGo(uint8_t* base);  // (audio.cpp: which weapons left a man's hands; the game is answered by it, so in the match's step)
void HoldButtons(uint8_t* base);  // (while the match stands still: the pause menu's presses)
void NoteStates(uint8_t* base);
void ForgetStates();
// The state read at this update's start: by slot (0-7), or by fighter.
const FState& State(int slot);
const FState& StateOf(uint8_t* base, uint32_t f);
int Slot(uint8_t* base, uint32_t f);
// The buttons he pressed this update (edges, FState::pressed) - every action-button test goes through this.
uint32_t Pressed(uint8_t* base, uint32_t f);
// (lying.cpp) the last hit he took: whose (himself: his own fall), its power (doubled or not), when, and whether it was a finishing one
struct LastHit {
  uint32_t by = 0, frame = 0;
  int power = 0;
  bool finishing = false, free = false;  // (free: he has been in no pair since)
  uint32_t act = 0;                      // (the hitter's act)
};
LastHit LastHitOn(uint8_t* base, uint32_t man);
int EmptyParts(const uint8_t* base, uint32_t hp);
bool Finishes(const uint8_t* base, uint32_t hp, int power, int times);
// (lying.cpp) May `by` beat `man` by their overall ratings? SYM's rule; true in HCTP's rooms.
bool RankAllows(const uint8_t* base, uint32_t by, uint32_t man);
bool ComputerMan(const uint8_t* base, uint32_t f);  // (online by the AI that runs him: a port is local, the other side's player has 4 or more)
bool ComputerPresses(const uint8_t* base, uint32_t frame, bool hold = false);  // (hold: either man of a submission; else a man who lies or is covered presses in this update)
bool HoldsPad(const uint8_t* base, uint32_t man);  // (SYM's press: the stick or one of the four buttons is down now)
bool Covered(const uint8_t* base, uint32_t man);  // (cover.cpp: his lying time is the cover's to count)
// On his feet: stance, standing, walking or running (HCTP WalkFight or Dash).
bool OnFeet(Pose p);
int OwnRating(const uint8_t* base, uint32_t man, uint32_t which);  // his own, 0-19: 0 grapple, 1 submission, 2 speed, 3 technical, 4 durability; -1 not known
bool GroggyAct(uint32_t act);  // HCTP's groggy flag, by the acts whose motions set it
// Lying on the floor (face up, face down, or another on-the-ground act).
bool Lying(Pose p);
// Running after an Irish whip.
bool Whipped(Pose p);
// The way his stick points in the world as 0..7, * 45 degrees his yaw (0 -z, 2 -x, 4 +z, 6 +x), -1 with none held or no
// pad. (input +60; +56 is the raw stick, 4 up the screen: the two differ whenever the camera has turned - counted over
// 1077 presses in the test logs)
int WorldStick(uint8_t* base, uint32_t f);
// (whip.cpp: the thrower's back to the trailer, the crate or a fountain - its pair act, during the whip)
bool WhipInto(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st);
void StopAtWall(uint8_t* base, uint32_t f, const FState& st);  // (whip.cpp: running into a plain wall)
void WhipClock(uint8_t* base, uint32_t f, int i, const FState& st);  // (whip.cpp: how long a whipped man runs)
void NoteLunge(int i, const FState& st);  // (whip.cpp: how far 2011's grab carried him, at a whip's first update)
bool AtCrateFront(const Prop& p, float x, float z);  // (whip.cpp: his root within 5 of HCTP's zone in front of crate 207)
void WhipStick(uint8_t* base, uint32_t f, int i, const FState& st);  // (whip.cpp: the whip's way, while he may still choose)
// HCTP's attack mask (re_hctp_rules.md 1.1): 1 strike, 2 own run, 4 whipped or falling, 8 running strike,
// 16 weapon strike; 0 in a paired act (unless with a weapon), standing, walking, lying ...
int HitMask(const FState& s);
// What he is doing reaches the prop (HCTP CheckAttack's shapes, re_hctp_rules.md 1.1): its walls touched; whipped or
// falling, a sphere of 8 round him; striking, his fist or foot (a sphere of 2, up to kStrikeReach in front of him [G:
// the limb's own place isn't read]). The caller checks the mask the prop wants.
constexpr float kBodyHeight = 17.0f, kStrikeReach = 8.0f;
bool HitsProp(uint8_t* base, const FState& s, const Prop& p, uint8_t touched);
// Knocked down this update (lying or falling now, not at the last update): HCTP's "damaged while falling / down".
bool KnockedDown(const FState& s);
// The stick held toward (ox, oz), within acos(min_cos) (HCTP's action-button objects: pushed toward them).
bool StickToward(uint8_t* base, uint32_t f, float ox, float oz, float min_cos);

// -- The button for room objects, Y (interact.cpp) ----------------------------------------------------------------
constexpr float kForkReach = 15.0f;  // (HCTP: 5 + 10)
constexpr float kHeliReach = 18.0f;  // (HCTP 11: the ladder moves on under a prompt - more room to press)
constexpr float kPoleReach = 14.0f;  // (HCTP 10, wider: 2011's walls keep him further off)
enum class Use { Game /* the room's own: RoomGame */, None, Ride, Switch, Valve, Wall, Forklift, Treadmill, Heli, Pole, Ladder, Edge };
struct NearUse {
  Use use = Use::None;
  Prop* p = nullptr;
  float dist = 0, reach = 0;
  const char* label = "";
  const char* no = nullptr;  // why it can't be used from here (null: it can)
  const char* hint = nullptr;  // (only the stick is wrong: what to do with it)
  bool vehicle = false;        // (another game's: a weapon lying nearer to him goes first, else his press is ours)
};
NearUse NearObject(PPCContext& ctx, uint8_t* base, uint32_t f, int i);

// -- Another game's room on this core --
//
// A room with a line 'game <name>' in hctp.txt also runs the functions registered under that name (static; RegisterRoomGame from
// a file of that game's own). The core stays as it is; every function may be null; none is called in a room without the line.
// No wrestler's functions during a door scene.
struct MenLight;
struct WayTo { float x = 0, z = 0; bool climb = false; };  // (climb: up the wall nearest to that place)
// (comareas.cpp) by HCTP's own map of the room, from (x, y, z) to the opponent at (ox, oy, oz)
bool AreaWay(PPCContext& ctx, uint8_t* base, float x, float y, float z, float ox, float oy, float oz, WayTo& to);
void ComAreaLineRead(std::istringstream& in);
struct RoomGame {
  const char* name;
  // a line of hctp.txt the core doesn't know, of a room with this game (Cur() is the room); true: taken
  bool (*line)(const std::string& what, std::istringstream& rest);
  // each update in the current room, before the wrestlers (Cur().set_up_frames counts 1 to 30 after each entry)
  void (*update)(PPCContext& ctx, uint8_t* base);
  // each wrestler each update, before the core's objects; true: he is taken care of, the core leaves him alone this update
  bool (*fighter)(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st);
  // an object of its own in his reach: fills p (or not), dist, reach, label, no, hint; true if there is one. The nearer one wins
  bool (*find)(PPCContext& ctx, uint8_t* base, uint32_t f, int i, NearUse* n);
  // A pressed at what find gave, he can act; true: used
  bool (*use)(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const NearUse& n);
  // he is on something of its own: what Y does there ("": nothing), null: he isn't. The core's A starts nothing then
  const char* (*on)(uint32_t f, int i);
  // the mod's rooms are gone or read anew: pointers and states forgotten
  void (*forget)();
  // the rooms are read (k -1: its own states kept as they are now), or room k is new again (world.cpp FreshRoom)
  void (*fresh)(PPCContext& ctx, uint8_t* base, int k);
  // the room's 'light' line as it falls on wrestler f where he stands now: m is changed (null: the same everywhere)
  void (*light)(uint8_t* base, uint32_t f, MenLight& m) = nullptr;
  // the CPU f follows o: where he goes next (false: the core's own ways). clear: he can walk straight to him
  bool (*way)(uint8_t* base, uint32_t f, uint32_t o, bool clear, WayTo& to) = nullptr;
  // the sound of f's step in this act (0: none), where HCTP's is se; walks: he walks (null: HCTP's)
  int (*step)(uint8_t* base, uint32_t f, uint32_t act, bool walks, int se) = nullptr;
  // what it keeps of the match itself, added to the core's five sums for the step check online (match_sum.h): the men, the room and its
  // doors, objects and vehicles, weapons, random. Slots, never addresses; nothing that is only drawn or heard
  void (*sums)(const uint8_t* base, uint32_t sum[5]) = nullptr;
  // the computer man f beside foe who is down: its own chances for what he does (backstage_normal.h); false: HCTP's
  bool (*down)(uint8_t* base, uint32_t f, uint32_t foe, svr2011::DownChoice& c) = nullptr;
  // may the computer man f do a special now, by its own rule for when and how often? Asked offline from the AI's own thread: it only reads
  // (null: 2011's own way)
  bool (*special)(uint8_t* base, uint32_t f) = nullptr;
  // does its own code see to whom this loose weapon hits (ThrownWeaponHits)? Then 2011's own touch of it (sub_82283988) is left out (null: no)
  bool (*hits)(uint8_t* base, uint32_t weapon) = nullptr;
  // how far from him a blow reaches a man who rides one of its own vehicles, as RiderReach (null, or 0: he isn't riding or can't be hit)
  float (*rider)(uint8_t* base, uint32_t f, float x, float z) = nullptr;
  // where the body of a man on one of its own vehicles is, as SeatedBody (null, or false: he is on none)
  bool (*seated)(uint32_t f, float* x, float* z) = nullptr;
  // back to the ring from a room of a ring match (RoomSleep), under black, before anybody is placed: whom it holds, carries or hides is let go, its loops
  // and lights are off. Not its data: the next arrival has fresh
  void (*sleep)(PPCContext& ctx, uint8_t* base) = nullptr;
  // the computer man f's word for his controller this update, before the core steers him (false: the core's and the AI's own)
  bool (*com)(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t* word) = nullptr;
  // the floor's material under f where the faces he touches name none, for his act's sounds only (null, or 0: the plain floor)
  int (*floor)(uint8_t* base, uint32_t f) = nullptr;
  // f strikes with this weapon in his hands (any, 2011's own too), 2011 would play act: which one instead, 15120 the plain blow or 15250 the special
  // (0: 2011's; the weapon's type must have it). A 15250 that hits turns into 15251, one reversed into 15490, by 2011 itself
  uint32_t (*strike)(uint8_t* base, uint32_t f, uint32_t weapon, uint32_t act) = nullptr;
};
void RegisterRoomGame(const RoomGame* g);
void ForgetRoomGames();
void RoomGamesFresh(PPCContext& ctx, uint8_t* base);  // (the rooms are read: RoomGame::fresh)
bool CanInteract(const FState& st, const char** why);
// What his button does while he is on something (null: he isn't), and which one it is.
const char* RideLabel(uint32_t f, int i);
char RideButton(uint32_t f, int i);
// A press of A that is a door's or an object's: kept from the game, whose weapon pick-up is on A too (interact.cpp).
void OwnPress(int i, bool on);
void KeepPresses(uint8_t* base, uint32_t controller);
uint32_t KeptPress(int i, uint32_t f);
// What the prompt says Y does for him now (null: nothing).
const char* ObjectPrompt(PPCContext& ctx, uint8_t* base, uint32_t f, int i);
// His press this update used on what is in reach, and logged. -> an act started
bool Interact(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st);
// Room 33's ladder down, from its top. -> started
bool LadderDown(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float z);
// (hctp_room.cpp)
bool GrabWall(PPCContext& ctx, uint8_t* base, uint32_t f, int i, Prop& w);
// Updates a room object waits after it hit someone (HCTP: 60 frames, used as 60 updates).
constexpr int kHitCooldown = 60;
// The state reader's fields for the per-update log.
std::string StateLogFields(uint8_t* base, int slot, uint32_t f);

// -- The act player (act.cpp): the only code that starts or ends a room act on a wrestler -------------------------
// How an act ends when it holds its last frame (or, for a held act, at its time limit).
enum class End : uint8_t {
  Auto,       // from act.cpp's table (DefaultEnd: damage reactions on the floor, the rest on his feet)
  Feet,       // back on his feet (the backstage stand act)
  FloorUp,    // left lying face up (443); 2011 gets him up by itself
  FloorDown,  // left lying face down (476)
  Hold,       // a gimmick keeps it going and ends it (loops, held poses); only the time limit ends it here
};
// The collision for the act (written after its start: it lasts exactly that act).
enum class Coll : uint8_t {
  Normal,
  Pass,     // walls and stage floors ignored, the world floor kept (+496) - HCTP's "placed by a gimmick" acts
  NoStage,  // no stage collision at all (+556)
  NoPush,   // no wrestler-wrestler push (+564)
};
// How the act player last let go of a wrestler's act.
enum class Release : uint8_t { None, Ended, OwnEnd, Replaced, Ours };
struct Act {
  uint32_t key = 0, x = 0, y = 0;  // the room bank's (key, variant, track)
  float start = 0;                 // first frame
  End end = End::Auto;             // at its last frame
  End stop = End::Auto;            // a held act at its time limit (Auto: on his feet)
  Coll coll = Coll::Normal;
  int limit = 0;                   // updates; 0: twice its frames + 2 seconds
  bool again = false;              // the same act once more (a loop, a held pose): its clock goes on
  bool stay_in = false;            // a floor act: at its end the way from its start is tested for a wall (CrossBack)
  bool off_walls = false;          // walls ignored (Coll::Pass), but his body is held out of them as its motion carries him (HoldOffWalls)
  bool onto = false;               // a climb onto a prop: at its end, put on the top of the prop under him (OntoTop)
  int frames = 0;                  // its length, where hctp.txt has none for the key (a weapon's motion); 0: hctp.txt's
  bool keeps = false;              // what he holds stays in his hands (the way through a door); else it falls before the act starts
};
// One wrestler: (key, x, y) from the room bank, watched until it is over. Place him after it (the act start
// re-bases his position on his body). -> started (the key is in the bank)
bool StartAct(PPCContext& ctx, uint8_t* base, uint32_t f, const Act& a, const char* why);
// `by` hurts `to`: with these four values (head, body, arms, legs, 0..31 each), or with by's own blow (record = null).
struct Damage {
  uint32_t head, body, arms, legs;
};
void DealDamage(PPCContext& ctx, uint8_t* base, uint32_t by, uint32_t to, const Damage* record, const char* why);
// Our act 'key' (track y) held in its pose at tick 'hold' until told otherwise: called every update; before that tick it
// does nothing.
void HoldPose(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t y, float hold, const char* why);
// A paired act as the game starts one (sub_8218F550): att plays track 0, vic track 1, both linked. Place both after.
bool StartPair(PPCContext& ctx, uint8_t* base, uint32_t att, uint32_t vic, const Act& a, End att_end, End vic_end,
               const char* why);
// On his feet now (doors): the stand act, unless he already stands with no room act (force: always).
void Stand(PPCContext& ctx, uint8_t* base, uint32_t f, bool force, const char* why);
// The landing after a fall of more than 25 (fall.cpp): 676, which hurts.
bool LandHard(PPCContext& ctx, uint8_t* base, uint32_t f, float drop, const char* why);
// Any act begun in the next few updates takes its offset from his place at once (fighter.cpp BlendRoot): after an act that carried
// him far from it, before the game's own act.
void SnapRoot(uint8_t* base, uint32_t f, bool flat = false);  // (flat: x and z alone, his height still eases)
bool HipsOf(uint8_t* base, uint32_t f, float* c);  // (his hips: after the game's update, before we place him)
// A test aid's act start: the game's own, not tracked by the act player (act.cpp).
bool TestJumpAct(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t key, uint32_t x = 0);
// 2011's act for one of HCTP's reactions of a standing man to a hit (GetYarareAction 0x1ca9d0), 'variant' 0 to 2 where HCTP has three. Both games
// choose by the same angles and hit spheres, but the numbers aren't the same acts [C asm sub_82232A10]: 2011's 390 / 391 belong to a place of the
// ring and sent him 118 across the street [C tm5_throx u 3111, tm4_fallw 6267]. 2011 plays 300 to 309 with kind 1, the others with 0.
struct HitAct {
  uint32_t act, kind;
};
inline HitAct HitActOf(uint32_t hctp, uint32_t variant = 0) {
  switch (hctp) {
    case 300: return {300 + variant, 1};  // from the front (2011: by the part, head, 1, the rest)
    case 370: return {303 + variant, 1};  // from behind (the same)
    case 390: return {306, 1};            // the sides
    case 391: return {307, 1};
    case 400: return {302, 1};  // from the front on spheres 2 and 3
    case 410: return {308, 1};  // the legs (HCTP 10 to 12 and 13, 2011 9 to 11 and 12 to 14)
    case 411: return {309, 1};
    default: return {hctp, 0};  // (330, 360, 380: 2011's own choice too)
  }
}
// HCTP's own motion of the reaction (act and variant as HCTP has them) if the room's bank has it, else 2011's of HitActOf (older sets, SYM's rooms).
// The bank keeps them under 2011's number of the act, kind 60 + HCTP's variant (2011 uses 0 to 5): so 2011's rules for a man who is being hit go on
// applying. 'other': the variant for 2011's. -> what he plays (act 0: nothing). (act.cpp)
HitAct React(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t hctp, uint32_t variant, uint32_t other = 0);
uint32_t ReactionKinds(uint32_t hctp);  // (how many variants HCTP has of it: a blow or a thrown weapon draws evenly among them, 0x1690a0)
uint32_t ReactsWith(const uint8_t* base, uint32_t f);  // (HCTP's number of the reaction he is in, 300 to 411; 0: none)
// Test aid SVR2011_TEST_HCTP_PICKUP: fighter 0 put by the nearest weapon lying in the room (world.cpp).
void PickupTest(PPCContext& ctx, uint8_t* base);
// An act the game itself started on him (a T22 climb): watched as ours.
void Adopt(uint8_t* base, uint32_t f, End end, const char* why);
void Adopt(uint8_t* base, uint32_t f, Act a, const char* why);  // (the same with its collision, length and onto; key, x and y are read from him)
// The room act he is in, if the act player runs it and the game hasn't replaced it (0 if none).
uint32_t OurAct(uint8_t* base, uint32_t f);
uint32_t DroppedFor(const uint8_t* base, uint32_t f);  // (the weapon he let go of for the act of ours he is in, 0 none)
// (for the step check: the act the player holds slot i's man f in, and its updates so far; 0, 0: none)
void ActAt(int i, uint32_t f, uint32_t* key, int* t);
uint32_t ClockStood();  // (world.cpp: the updates a door took, that the match clock doesn't count)
bool Playing(uint8_t* base, uint32_t f, uint32_t key);
// How his act 'key' was let go of in the last 'within' updates (None: it wasn't).
Release LastRelease(uint8_t* base, uint32_t f, uint32_t key, int within = 4);
// A sphere (centre c, radius r) pushed out of the room's collision triangles (sub_826AB2E8 over every triangle of
// the room's TRIP), at most 'tries' times; c gets where it ends. -> pushes (0: it touched nothing), -1 no collision.
int StageSphere(PPCContext& ctx, uint8_t* base, float* c, float r, int tries, uint32_t* first = nullptr,
                std::source_location at = std::source_location::current());  // (at: for the count SVR2011_TEST_STAGE_ASKS=1)
// (questions of the stage whose answer can't change anything are left out: act.cpp, kAskLess and SVR2011_TEST_STAGE_ASKS)
bool AskAll();
// (a floor asked by itself goes through the whole stage once, not twice: act.cpp, kNearFloor and SVR2011_TEST_STAGE_ASKS=3)
bool NearFloor();
bool StageNearOn();  // (a StageNear lives in this thread: an inner one would clear it)
// Many small spheres close together (a way tried step by step): Around() asks the game once which of the stage's triangles come near a place, and
// StageSphere then asks it for those alone, as long as this lives and the sphere's middle is within `s` of the place. The answers are the same; one
// against the whole stage is some 40 us, and a way of 150 units took 500 of them (act.cpp).
class StageNear {
 public:
  StageNear(PPCContext& ctx, uint8_t* base);
  ~StageNear();
  void Around(float x, float y, float z, float s);
  StageNear(const StageNear&) = delete;
  StageNear& operator=(const StageNear&) = delete;

 private:
  PPCContext& ctx_;
  uint8_t* base_;
  uint64_t r1_;
};
// How far a body of several balls (x, y, z in the world, radius) has to go to be out of the walls, HCTP's way (re_play_rules.md 17.34 [C]). false: it is.
bool OutOfWallsBy(PPCContext& ctx, uint8_t* base, std::initializer_list<std::array<float, 4>> balls, float* dx, float* dz);
// Once an update, after ReadStates: ends, time limits, let-gos.
void UpdateActs(PPCContext& ctx, uint8_t* base);
void ForgetActs();
std::string ActLogFields(int slot);
// A room object's hit reaction on f (HCTP CheckAttack): never on a striker, a running striker or a falling man - what
// he hits doesn't knock him over - unless 'force' (the drums 218 hit even the striker). -> started
bool HitReact(PPCContext& ctx, uint8_t* base, uint32_t f, const Act& a, const char* why, bool force = false);
bool BreakPin(PPCContext& ctx, uint8_t* base, uint32_t f, const char* by);  // (act.cpp: the pin he is in, if any)
// The hit-object reaction (HCTP 12014: variants 0-5) for a wrestler driven into a gimmick (HitReact).
void HitReaction(PPCContext& ctx, uint8_t* base, uint32_t f, bool car = false);
// His pad rumbles as at a hit he lands (HCTP's pattern 34, 2011's own; nothing for a computer man).
void RumbleHit(PPCContext& ctx, uint8_t* base, uint32_t f);
// The mark over the title holder in the 10 minute match (objects.cpp; hctp.txt's 'titlemark' line).
void ReadTitleMark(std::istringstream& ls);
void ForgetTitleMark();
void UpdateTitleMark(PPCContext& ctx, uint8_t* base);

// -- HCTP's light on the wrestlers (light.cpp; hctp.txt's 'light' lines, by HCTP room) -----
struct MenLight {
  std::array<float, 3> ambient{};
  std::array<std::array<float, 3>, 3> dir{}, colour{};  // (dir: the way the light travels, y down)
};
inline std::map<int, MenLight> g_men_lights;
void ReadLight(std::istringstream& ls);
void LightMen(uint8_t* base);
void LightShowOff(uint8_t* base);  // (an object's change of the room's light, broken off)
void ForgetLight();
// (backstage from a ring match, backstage_access.cpp: the room's line read before the match; written while they are there; the arena's again)
void AccessLightRead(const std::string& dir, int room);
void AccessLightMen(uint8_t* base);
void AccessLightBack(const PPCContext& from, uint8_t* base);
// Whom he is after: 2011's own target, else the nearest man (0 none).
uint32_t OpponentOf(uint8_t* base, uint32_t f);
// HCTP's light changes in play (hctp.txt's 'show' lines): the one of room object 'object' starts from its beginning, on the men
// and on the whole room. false: this room has none for it.
void ReadShow(std::istringstream& ls);
bool LightShow(int object);
// HCTP's camera shake (CCamaraYurasu), 'wait' updates from now; several add up. (camera.cpp)
void ShakeView(int wait = 0);
void UpdateShake();  // (once an update)
float ViewShake();   // (how far the picture is down now)

// -- The per-update log (log.cpp; test aid SVR2011_TEST_HCTP_LOG: the file and its lines are described there) -----
bool UpdateLogOn();
void UpdateLogOpen();
void UpdateLogClose();
// An event line ("note <frame> <text>").
void UpdateLogNote(const std::string& text);

// armwalk.cpp - HCTP's stand, walks and run with a weapon (armed_walk.ymb in the world's folder): read with the room, no more given to
// anybody once it's over; the bank + 272 that has (id, x, y) and its place in there, as the game's own search answers (0: not one of these).
void ArmedWalkLoad(uint8_t* base, const std::string& dir);
void ArmedWalkForget();
void ArmedWalkSleep(PPCContext& ctx, uint8_t* base);  // (the men's hands given back, their stances forgotten; the motions stay)
void HurtParts(PPCContext& ctx, uint8_t* base);  // (hurtpart.cpp, once an update: a badly hurt man holds the hurt part once)
void StancesUpdate(PPCContext& ctx, uint8_t* base);  // (once an update: stances.ymb beside it, how a man stands with empty hands)
uint32_t ArmedWalkFind(uint8_t* base, uint32_t id, uint32_t x, uint32_t y, uint32_t* index);
// (meter.cpp) HCTP's special meter: on in this room; `n` for a man as AddSmackdown gives it (damage dealt, a machine's number); his four
// parts before a hit, and what the hit took of them in HCTP's 120 a part.
struct HitParts {
  int left[4] = {};
};
bool OwnMeter(const uint8_t* base);
void MeterGive(uint8_t* base, uint32_t man, int n, const char* why);
const int* ComReverseLine(int state, int level);  // (room_data.cpp: its 'comreverse' line, four numbers: blow, grapple, armed man, special; null: not all 16 there)
uint32_t BlowLine(uint32_t act);  // (room_data.cpp: the amounts of its 'blow' line, 5 bits a part from bit 31 down as in an attack's record; 0: none)
bool OwnDamage(const uint8_t* base);  // (a hit hurts there as in the games, not 2011's way)
bool SpecialNow(uint8_t* base, uint32_t man);  // (he is in the special he has just paid for)
// His specials in stock, and the match frame he last paid for one (0: never); -1 where the meter is 2011's. Reads only (the AI's thread may ask).
int SpecialsInStock(const uint8_t* base, uint32_t man, uint32_t* spent);
HitParts PartsLeft(const uint8_t* base, uint32_t hp);
// (hold.cpp) HCTP's rooms: a hit in the middle of a hold is kept for its end; a hold that ended by itself; no hit of a third man's on the one who holds.
bool HoldKeeps(uint8_t* base, uint32_t by, uint32_t man, uint32_t hp, const HitParts& before);
void HoldsSettle(uint8_t* base);
void HoldTest(PPCContext& ctx, uint8_t* base);  // (test aid)
bool HoldGuards(const uint8_t* base, uint32_t hitter, uint32_t man);
int DamageDealt(const uint8_t* base, uint32_t hp, uint32_t atk, uint32_t parts, const HitParts& before);
void PlaceObject(uint8_t* base, uint32_t o, float x, float y, float z);  // (world.cpp: a weapon object and its body)
// (weaponuse.cpp: a loose weapon's push balls in the world now, x y z and radius, HCTP's CWeaponReflect 0x20e690; empty: it isn't loose. One that has none
// of HCTP's, a player's mod or a stock one: one ball of 3 where it is [ours])
std::vector<std::array<float, 4>> LooseWeaponBalls(uint8_t* base, uint32_t slot);
std::vector<std::array<float, 4>> HeldWeaponBalls(const uint8_t* base, uint32_t man);
void LooseByStage(PPCContext& ctx, uint8_t* base);  // (weaponuse.cpp: one with a body of 2011's physics falls on a room's floor, not through it)
bool HeldWeapon(uint8_t* base, uint32_t slot);  // (world.cpp: in somebody's hands; its slot of the 72, -1 none)
int WeaponSlot(uint8_t* base, uint32_t w);
int ArmedWalkWay(PPCContext& ctx, uint8_t* base, uint32_t man);
bool SceneLeavesOut(uint32_t man);  // (doorscene.cpp) a door scene goes on and he isn't the one going: not drawn
void WeaponShadows(PPCContext& ctx, uint8_t* base);  // (weaponuse.cpp) once an update: the round shadow under each of the rooms' weapons
// (bend.cpp) Weapons that bend: a held one has hit this man, its holder in this act before the hit; once an update; how it is drawn now.
void BendHit(uint8_t* base, uint32_t weapon, uint32_t man, uint32_t act);
void BendUpdate(const uint8_t* base);
bool BendShown(const uint8_t* base, uint32_t weapon, int* kind, float* by);
void BigDownMotion(PPCContext& ctx, uint8_t* base);  // (lying.cpp) once an update: how a man lies in the big down
void WeaponThrows(PPCContext& ctx, uint8_t* base);  // (weaponuse.cpp) once an update: the button that throws, and the throws under way
uint32_t HeldRoomWeapon(const uint8_t* base, uint32_t man);  // (weaponuse.cpp: the rooms' own weapon in his hands, in one of HCTP's rooms; 0 none)
void LetGoOfWeapon(PPCContext& ctx, uint8_t* base, uint32_t man);  // (whatever he holds falls)
constexpr uint32_t kArmedClimb = 15180;  // (HCTP's and SYM's climb with the weapon in his hands, for a front marked 0xFE alone)
// He goes up with it: the act for him and the weapon, from where he stands, his way 'yaw'. false: not started, 'why' says what is missing.
bool ClimbWithWeapon(PPCContext& ctx, uint8_t* base, int slot, float yaw, Coll coll, bool onto, std::string* why);
bool ThrowHeldWeapon(PPCContext& ctx, uint8_t* base, int slot, uint32_t key, float yaw);  // (15090 or 15100; false: 2011 has no such motion for it)
// A thrown weapon's hit on a man: his weapon let go, the damage of his own last attack on one part, the reaction. The weapon itself isn't touched.
void ThrownWeaponHits(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t weapon);
uint32_t LastAttackOf(uint8_t* base, uint32_t man);  // (weaponuse.cpp: what his last attack of all took, the four amounts as in +2180; 0: none yet)
struct LooseWeapon {
  uint32_t id = 0;  // (0: none)
  float factor = 1.0f;
};
LooseWeapon& LooseHit();  // (lying.cpp: while 2011 works out its hit by a loose weapon: which, and how much of the damage it takes)
bool WeaponNumbers();     // (lying.cpp, test aid SVR2011_TEST_WEAPON_NUMBERS=1: the log says what each hit with a weapon takes and what each blow costs)
// (spray.cpp) The fire extinguisher: once an update; whether he holds it; a computer man's strike with it; the step check's sum.
void Sprays(PPCContext& ctx, uint8_t* base);
bool Sprayer(uint8_t* base, uint32_t man);
void SprayAsked(int slot);
uint32_t SpraySum(const uint8_t* base);
uint32_t ThrowSum(uint8_t* base);        // (weaponuse.cpp, the same)
uint32_t ReversalSum(const uint8_t* base);  // (reversal.cpp, the same)
void ReversalUpdate(uint8_t* base, uint32_t man);
void ReversalHit(const uint8_t* base, uint32_t man);
uint32_t MeterSum(const uint8_t* base);  // (meter.cpp, the same)
// (weaponuse.cpp) the blow landing now is by a rooms' weapon that has no pair act of this number in HCTP
bool PairRefused(uint32_t id);
void ArmedWalkSounds(PPCContext& ctx, uint8_t* base);  // (once an update: what a foam hand's gesture sounds)
void HandWays(PPCContext& ctx, uint8_t* base);  // (once an update: three foam hands' gestures carry the man along)
void ArmedWalkHands(PPCContext& ctx, uint8_t* base);  // (once an update: both hands on the weapon, for a man of any size)
uint32_t HctpGuestBlock(uint32_t bytes);  // (moving.cpp) guest memory, never freed; 0: none
// One line per wrestler, after the update; 'extra' adds fields to a wrestler's line (slot, fighter).
void UpdateLogFighters(uint8_t* base, uint32_t frame, const std::function<std::string(int, uint32_t)>& extra);
// A body sphere the stage collision tests (from the sub_821E5910 hook), once each.
void UpdateLogSphere(uint8_t* base, uint32_t f, uint32_t sphere);
// The collision manager's 'coll' lines again for 40 updates (a door switch: where the arrival goes).
void UpdateLogCollAfterDoor();

// -- Climbing from the touched wall (wallclimb.cpp): rooms whose hctp.txt says 'climbattr 1' -----------------------
inline bool g_climb_from_walls = false;
inline bool g_com_rides = true;  // (hctp.txt 'comrides 0': the CPU never takes the forklift or the motorbike)
// One of HCTP's climb / trigger bytes (2011's own wall switch is skipped for them in such a room).
bool WallClimbByte(uint8_t attr);
// Once an update, after ReadStates / UpdateActs.
void WallClimbs(PPCContext& ctx, uint8_t* base);
void ForgetWallClimbs();

// -- Strikes through walls (sweep.cpp) ------------------------------------------------------------------------------
// Once an update, after ReadStates / UpdateActs: a man in a strike or a hit reaction of the game's whose root motion
// carried him past a room wall or a solid prop's front side this update is put back on its front side.
void Sweeps(PPCContext& ctx, uint8_t* base);
// The way from (fx, fy, fz) to where he is now: through a room wall or a solid prop from its front side, he is put
// back in front of it where his way crossed it. -> moved. (Act ends that jump: act.cpp.)
bool CrossBack(PPCContext& ctx, uint8_t* base, int slot, uint32_t f, float fx, float fy, float fz, const char* why);

// -- Effects and sounds (fx.cpp) -----------------------------------------------------------------------------------
// The generator's lights-out (0 none .. 1 black), drawn with the door fade.
inline std::atomic<float> g_dim{0.0f};
// Effect id of a pack slot at a world place (sub_82152258 / sub_82151950); stop (no new particles) or kill.
bool FxAt(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw = 0.0f);
void FxStop(PPCContext& ctx, uint8_t* base, int slot, int id, bool kill);
bool FxPlaying(PPCContext& ctx, uint8_t* base, int slot, int id);
// The room's fx line of HCTP row 'row' nearest (x, z): started at its place (or at 'at'), stopped after 'run' updates
// (0: it runs out by itself). -> started
bool FxRow(PPCContext& ctx, uint8_t* base, int row, float x, float z, const float* at = nullptr, int run = 0, float turn = 0.0f);
// (turn: added to the line's own)
// A running row moved on to "at", its particles left alone.
void FxRowMove(PPCContext& ctx, uint8_t* base, int row, float x, float z, const float* at, float turn = 0.0f);
void FxRowLater(int row, float x, float z, int wait, int run);
void FxRowStop(PPCContext& ctx, uint8_t* base, int row, float x, float z);
// (one that runs already, only placed)
void FxMove(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw);
// Room 36: rings and spray where a man moves in the water (room35.cpp), once an update; whether he is in it (audio.cpp).
void WaterEffects(PPCContext& ctx, uint8_t* base);
void ForgetWater();
bool InWater(uint8_t* base, uint32_t f);
// The room's lights down to 'level' (0..1) for 'updates' (an overlay).
void LightsOut(int updates, float level);
// One of the mod's own sounds ('sound' lines), by HCTP SE number.
void PlaySound(int se);
void UpdateFx(PPCContext& ctx, uint8_t* base);
// The current room's effects killed (it is left).
void RoomFxOff(PPCContext& ctx, uint8_t* base);
void ForgetFx();

// -- Moving props carry their collision (moving.cpp): once an update, after the props moved ---------------------
void MoveWhole(uint8_t* base, uint32_t f, float dx, float dz);  // (sweep.cpp: a man moved sideways, his body with him)
// An act that ignores walls (Coll::Pass) while its motion carries him off to a side: his body held out of the room's walls, once an update.
void HoldOffWalls(PPCContext& ctx, uint8_t* base, uint32_t f, const char* why);
void PushWhole(uint8_t* base, uint32_t f, float dx, float dz);  // (... by something solid: whoever he is in a move with goes along)
void MovingSolids(PPCContext& ctx, uint8_t* base);

// -- Falling off a ledge (fall.cpp) -------------------------------------------------------------------------------
// Once an update, after the act player: a wrestler up high with nothing under him falls to the floor below.
void Falls(PPCContext& ctx, uint8_t* base);
void ForgetFalls();
// The floor just under feet height y at (x, z): its top's y, or NAN if there is none within a step.
float FloorUnder(PPCContext& ctx, uint8_t* base, float x, float y, float z, std::source_location at = std::source_location::current());
// The strike button up on something of HCTP's (a pole, the ladder under the helicopter, a lion): a dive at whoever he faces,
// from (x, y, z), his feet. The act is his move set's own. -> started; false with the reason in the log: he jumps off instead
bool DiveOff(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float y, float z, const char* from);

// HCTP's falling speed: 0.09 more an update for every man, added before he is moved (re_play_rules.md 8.7 [C]).
constexpr float kFallMore = 0.09f;
// Updates of the world since the match was decided: 2011's match frame stands still from then on while everybody still moves,
// and HCTP's world goes on too (240 updates to the black, re_audio.md 13). The rooms' clock is the match frame plus these.
inline uint32_t g_after_end = 0;
// 2011 goes on to the results (victory.cpp): from here the men stand frozen, and no act of ours runs out any more (act.cpp)
inline bool g_results_come = false;
// Phase 111 of an act that ends in a fall (the leap off a pole, the forklift's rider): on top of that his own movement of two
// updates earlier, across at most 0.6 each way, downward twice over (8.7 point 4 [C the code; L the order]).
struct CarriedFall {
  float v = 0;
  float was[2][3] = {};  // (two updates ago, the last one)
  float at[3] = {};
  bool seen = false;
  // (each update before 111: where his hips are; an act's change of place isn't a movement)
  void See(const float* hips) {
    if (seen && std::fabs(hips[0] - at[0]) < 3.0f && std::fabs(hips[1] - at[1]) < 3.0f && std::fabs(hips[2] - at[2]) < 3.0f)
      Moved(hips[0] - at[0], hips[1] - at[1], hips[2] - at[2]);
    for (int k = 0; k < 3; ++k) at[k] = hips[k];
    seen = true;
  }
  void Moved(float x, float y, float z) {
    for (int k = 0; k < 3; ++k) was[0][k] = was[1][k];
    was[1][0] = x, was[1][1] = y, was[1][2] = z;
  }
  // (one update of 111: how far he goes)
  void Step(float* x, float* y, float* z) {
    v += kFallMore;
    *x = std::clamp(was[0][0], -0.6f, 0.6f), *z = std::clamp(was[0][2], -0.6f, 0.6f);
    *y = v + 2.0f * std::max(0.0f, was[0][1]);
    Moved(*x, *y, *z);
  }
};

// -- The CPU follows its opponent (follow.cpp) --------------------------------------------------------------------
// Once an update, after the act player, the climbs and the falls: the ways the wrestlers take are learned, and a CPU
// far from his opponent or on another level has his stick steered along them.
void Follow(PPCContext& ctx, uint8_t* base);
bool Following(int i);  // (he is being steered now)
uint32_t ComPush(PPCContext& ctx, uint8_t* base, float dx, float dz, bool run);  // (a computer man's word for a push that way)
bool ComClear(PPCContext& ctx, uint8_t* base, float ax, float ay, float az, float bx, float by, float bz);  // (a straight way on foot)
// comchoice.cpp: what a computer man chooses where HCTP's isn't 2011's (once an update, from follow.cpp). True: his controller gets *word.
bool ComChooses(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t o, int oi, bool steered, uint32_t* word);
// (his man near and on his feet, a whip direction under him: 2011's AI doesn't whip there by itself, the draw does)
bool ComOwnWhipOnly(uint8_t* base, int i, uint32_t f, uint32_t o, int oi);
void ForgetFollow();

// -- Climbing (climb.cpp) -----------------------------------------------------------------------------------------
void Climb(PPCContext& ctx, uint8_t* base, uint32_t f);

}  // namespace svr2011::hctp
