// A person's movement out of an FBX (Blender, Mixamo, Maya ...): the 2011 body bones by rig_map's names, their rest
// pose and 60 poses a second, as the file has them (its own axes and units). tools/k24_weapon_anims.py own turns
// what WriteFbxMotion writes into a 2011 motion.
#pragma once

#include <string>
#include <vector>

namespace svrfmt {

struct FbxTake {
  std::string name;
  double seconds = 0;
};
struct FbxPerson {
  std::string name, rig;       // the armature's name; the rig's family (mm::DetectRig)
  std::vector<FbxTake> takes;  // those that move this person
  int best = 0;                // the take that is most likely his (by its name, else each person the next one)
};

// The people in the file with a whole body and at least one animation. Empty + err: why there are none.
std::vector<FbxPerson> FbxPeople(const std::string& path, std::string& err);
// Person `person`'s take `take` -> `out`: one line of JSON, then little-endian floats (12 a joint: position, rotation
// by rows): the rest pose, then every frame. At most 15 seconds.
bool WriteFbxMotion(const std::string& path, int person, int take, const std::string& out, std::string& err);

}  // namespace svrfmt
