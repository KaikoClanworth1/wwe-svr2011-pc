// An arena mod's own announce table (the user, 26 Dec 2026: "fully custom announce tables"). The game's desk is weapon
// model 6 of pac\bg\bgEtc.pac (bones root + bone01..04: the parts it breaks into; pictures ji_desk, ji_meta, ji_bl), its
// cover with the monitors model 7 (root + bone01..03; ji_mon, ji_top). An arena mod carries its own as
// announce_table.pac / announce_lid.pac beside arena.pac: the game's pack with other pictures (this file), later an own
// model on the game's bones. Damage, the break and the moves go by the game's own desk whatever the model.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "texture.h"

namespace svrfmt {

constexpr int kDeskModel = 6, kDeskLidModel = 7;
constexpr const char* kDeskFile = "announce_table.pac";
constexpr const char* kDeskLidFile = "announce_lid.pac";

struct DeskStock {
  Bytes desk, lid;   // the game's own packs, as stored
  Bytes plain;       // a weapon with a plain material (the drink cup): MakeWeapon's pattern for a file's meshes
  std::vector<std::string> desk_pictures, lid_pictures;  // their texture names
};
// From the player's own pac\bg\bgEtc.pac.
bool ReadDeskStock(const std::string& bg_etc, DeskStock& out, std::string* err = nullptr);
// What a picture of the desk or its cover is, for the page ("" when it has no plain name).
const char* DeskPictureLabel(const std::string& texture);
// The game's pack with these pictures (texture name -> picture) in place of its own; the model, bones and break stay.
bool DeskWithPictures(const Bytes& stock, const Bytes& plain, const std::map<std::string, Image>& pictures, Bytes& pack, std::string* err = nullptr);
// Step b: the player's own 3D model (FBX / OBJ) as the desk or its cover. It is laid over the game's own - its longest
// side along the game's, the same length and middle (svrfmt MakeWeapon) - and, with `stretch`, made as wide, high and
// deep as the game's, because where a man lies on the desk and where it breaks are the game's, not the model's. Every
// vertex goes with the bone of the nearest vertex of the game's model, so the own model comes apart along the same
// seams when the desk breaks. Pictures: the file's own.
struct DeskShape {
  std::string file;
  bool stretch = true;
  float obj_unit_meters = 1;
  bool reduce = true;  // a model with more detail than one and a half times the game's own is cut to that (object_reduce.h)
};
bool DeskFromFile(const Bytes& stock, const Bytes& plain, const DeskShape& s, Bytes& pack, std::vector<std::string>* warnings = nullptr, std::string* err = nullptr);

// Is this a pack the game can take in the game's own one's place (the game's side checks the file's form itself:
// src/weapon_mods SetMatchDesk)? Its model reads and has the game's bones - same names, order and parents, since the
// break moves them by number - and every other entry but the model (0) and the pictures (10) is the game's, byte for
// byte (the desk's entry 11: nobody has read what it holds).
bool DeskPackOk(const Bytes& pack, const Bytes& stock, std::string* why = nullptr);
// The pack's size unpacked, as the game counts it against the weapons' shared memory (the game's own: 212,580 bytes the
// desk, 234,012 the cover; how much more fits is not measured: above the game's own the page warns).
size_t DeskPackSize(const Bytes& pack);

}  // namespace svrfmt
