// The Room Maker's builder: a backstage of the modder's own (one room, or several joined by doors) from sizes and
// pictures or from FBX / OBJ files, as the files of a type=backstage mod with a menu row. Nothing but the player's own
// SvR 2011 files is read: bg78.pac (its stage is the shell the rooms go into) and gm.pac (the wrestlers' common backstage
// motions). The game side is the room core of src/hctp (docs/hctp_modding/10_rooms.md, 40_doors_worlds.md).
//
// Places in a room are metres from the middle of its floor, as the match camera sees it: x to the right, z to the back,
// y up. Turns are degrees: 0 looks to the back, 90 to the right, 180 at the camera, 270 to the left.
#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "bytes.h"
#include "room_fx.h"

namespace svrfmt {

enum class Wall { kBack, kRight, kFront, kLeft };

struct RoomObject {
  std::string file;  // FBX / OBJ, or builtin: / game: (room_model.h). It stands on its lowest point, its middle at x, z
  float x = 0, y = 0, z = 0, turn = 0, scale = 1;
  float stretch[3] = {1, 1, 1};  // wide, high, deep: on top of scale
  int tip = 0;                   // quarter turns, for a model that lies down
  std::string picture;           // in place of its own pictures
  // what men bump into: "auto" the outline of what it has between shin and head, "box" a box round all of it, "exact" its own
  // upright faces (a frame or a tunnel to walk through), "none"
  std::string hit = "auto";
  // what it does when somebody hits it: "" nothing, "break", "tip" (over), "drop" (from where it hangs). It is whole again
  // when one comes back to the room
  std::string does;
  int hits = 1;         // how many it takes
  bool vanish = false;  // fades away a while after
  std::string broken;   // break: what lies there then (as file; "": nothing), as big and turned as it was
  std::string leaves;   // a weapon it leaves (as RoomWeapon's; "": none)
  std::string sound;    // WAV or MP3, once ("": none)
};
struct RoomWeapon {
  std::string weapon;  // a stock weapon's number, or a weapon mod's folder
  float x = 0, z = 0, turn = 0;
};
struct RoomSound {
  std::string file;  // a loop: WAV or MP3
  float level = 1;
};
struct RoomSpec {
  std::string name = "Room";
  float width = 16, depth = 12, height = 4;  // metres
  // the look, for a room without a model: a built-in pattern (RoomPatterns) or a picture file
  std::string floor = "concrete", walls = "bricks";
  std::string model;                         // FBX / OBJ: the room itself ("": the plain room above)
  float model_scale = 1, model_turn = 0;
  float model_lift = 0;  // the own model raised by this much (units of 10 cm): its lowest floor must lie at height 0
  // "box": four walls at width x depth; "model": the model's own walls; else a 3D file placed as the model is, whose upright
  // faces are the walls and which nobody sees (a room of another game brings its own: tools/room_port.py)
  std::string solid = "box";
  float brightness = 1;                      // the room's light
  float tint[3] = {1, 1, 1};
  std::vector<RoomObject> objects;
  std::vector<RoomWeapon> weapons;
  std::vector<RoomSound> sounds;
  std::vector<RoomEffect> effects;
};
struct DoorEnd {
  int room = 0;
  Wall wall = Wall::kBack;
  float along = 0;  // metres from the middle of that wall, to the right as one faces it from inside
};
struct RoomDoor {
  DoorEnd a, b;
  bool draw = true;  // a plain door drawn on the wall
};
struct RoomWorld {
  std::string id, name = "My backstage", author, version = "1.0";
  std::string row;  // the menu text ("": name)
  std::vector<RoomSpec> rooms;
  std::vector<RoomDoor> doors;
  float start[2] = {0, 0};         // where the match starts in the first room (metres, x and z)
  std::vector<std::string> music;  // MP3
  float music_level = 0.9f;
  std::vector<std::string> taken;  // gimmick= codes of the other backstage mods that are installed: not used again
};

constexpr int kMaxThings = 40, kMaxThingModels = 140;    // that react: in a room; whole and broken ones of all rooms
constexpr int kMaxRooms = 10;                            // (bg78's 200 room models, 20 a room)
constexpr float kRoomMin = 8, kRoomMaxWide = 60, kRoomMaxDeep = 32;  // metres (2011 finds walls only within |z| < 600 units)

// An object's place in the world: local (room_model.h, times its size) -> world. Its corners men bump into, as world x, z.
struct ObjectPlace {
  float pos[3], yaw, scale[3];
  std::array<float, 3> At(const float p[3]) const;
};
ObjectPlace PlaceOfObject(const RoomObject& o);
struct RoomModel;
std::vector<std::array<float, 2>> ObjectOutline(const RoomObject& o, const RoomModel& m);  // ("exact" and "none": empty)
// World x, z of a place in a room (metres), and back.
void RoomToWorld(float x, float z, float* wx, float* wz);
void WorldToRoom(float wx, float wz, float* x, float* z);

struct RoomReport {
  std::vector<std::string> errors, warnings, notes;
  // (rooms whose own model reaches below height 0: {room, how far in units} - the page offers to raise the room)
  std::vector<std::pair<int, float>> low_floors;
  size_t arena_bytes = 0, meshes = 0, verts = 0, solids = 0;
};

const std::vector<std::string>& RoomPatterns();

// What is wrong with it before anything is built (errors: it can't be built).
void CheckRooms(const RoomWorld& w, RoomReport& rep);
// The mod's files (path in the mod -> bytes). game_pac: the player's pac folder.
bool BuildRooms(const RoomWorld& w, const std::string& game_pac, std::map<std::string, Bytes>& files, RoomReport& rep);

// The same as text ("rooms.txt": sections [world] [room] [object] [weapon] [sound] [effect] [door], key=value lines) - what a
// project keeps and what 'svrmod room-build' reads. Files are relative to `dir`.
bool RoomsFromText(const std::string& text, const std::string& dir, RoomWorld& w, std::string* error);
std::string RoomsToText(const RoomWorld& w);

// Ready-made starts: "one room", "two rooms", "backstage tour" (four rooms in a ring).
RoomWorld RoomTemplate(int which);
const std::vector<std::string>& RoomTemplates();

// Where a door end stands (units, world) and its way out (the game's yaw, radians). For previews and the build.
struct DoorPlace { float x, z, out; };
DoorPlace PlaceOf(const RoomSpec& r, const DoorEnd& e);

}  // namespace svrfmt
