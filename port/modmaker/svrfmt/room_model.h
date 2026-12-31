// The things that can stand in a modder's own room, all as the same plain model: a 3D file (FBX / OBJ), an object made here
// ("builtin:<name>"), one of the player's own game ("game:<package>:<id>[+<id>]", gm.pac's backstage objects), a stock weapon
// ("weapon:<number>") or a weapon mod ("weaponpack:<weapon.pac>"). The builder (room_build.cpp) and the 3D view both use it, so
// what is seen is what is built.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "jboy.h"
#include "texture.h"

namespace svrfmt {

struct RoomModel {
  struct Part {
    std::vector<Vertex> verts;  // units (10 cm), y down; the middle of its footprint at 0, its lowest point at y 0
    std::vector<std::array<float, 2>> uvs;
    std::vector<std::array<uint16_t, 3>> tris;  // (as the game draws them: the cross product points inside)
    int picture = -1;
  };
  std::vector<Part> parts;
  std::vector<BundleTexture> pictures;  // DDS
  std::vector<bool> soft;               // (a picture with holes or soft edges)
  float lo[3] = {}, hi[3] = {};
  float off[3] = {};                    // where that 0 was in the file (units, y down)
  std::vector<std::string> notes;       // for the modder, in plain words
  size_t Triangles() const { size_t n = 0; for (const auto& p : parts) n += p.tris.size(); return n; }
};

// tip: quarter turns about its side axis (0-3), for a model that lies down. picture: a file that takes the place of all its
// pictures ("": none).
bool LoadRoomModel(const std::string& what, const std::string& game_pac, int tip, const std::string& picture, RoomModel& out, std::string* error);

// The same model as a plain OBJ (metres, y up) that LoadRoomModel and the builder read back: shape, colours and pictures only,
// nothing else of the file it came from. Its pictures are to lie beside it as <name>_<n>.png, its materials as <name>.mtl.
// at_origin: placed as in its file (a whole room), else standing on 0.
std::string RoomModelObj(const RoomModel& m, const std::string& name, bool at_origin, std::string& mtl);

// A size (times) that makes sense of a file saved in centimetres, millimetres or tiny units; 1 when it is fine as it is.
float SensibleScale(const RoomModel& m);

// The outline men bump into: the convex hull of what it has between shin and head height, seen from above, in its own units
// (before size and turn), at most 12 corners. Empty: nothing in anybody's way (flat, or over everybody's head). y_off: how far
// it hangs off the floor (units), scale: x, y, z.
std::vector<std::array<float, 2>> Outline(const RoomModel& m, const float scale[3], float y_off);

struct RoomThing {
  std::string what, name, group;
  bool to_wall = false;   // stands with its back to a wall
  float up = 0;           // metres off the floor it starts at
  float turn = 0;         // degrees its front needs to look at the camera
};
const std::vector<RoomThing>& RoomThings();        // builtin: and game:
const RoomThing* RoomThingOf(const std::string& what);  // (nullptr: not one of them)
std::string RoomThingName(const std::string& what);

// room_build.cpp's tileable looks (and "door", its door leaf): the picture and how many metres one covers.
bool RoomPicture(const std::string& pattern, Image& out, float* metres);

}  // namespace svrfmt
