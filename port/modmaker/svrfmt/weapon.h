// Weapon mods (Mods\Weapons\<id>, type=weapon): what the game (src/weapon_mods.cpp) and the Mod Maker (mod_check.cpp,
// the Weapons page) both go by - the pack's rules, its size and the limits.
#pragma once

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "jboy.h"
#include "pac.h"
#include "texture.h"

namespace svrfmt {

// The ids weapon mods get: 42. The game's settings index (sub_8227FC68: 202 bytes at +8 of a 220-byte object) holds
// models 0-201; past it sub_8227F790 wrote over the object's own pointers (204 up) and its stack.
constexpr int kWeaponFirstId = 160, kWeaponLastId = 201;
constexpr int kWeaponModsMost = kWeaponLastId - kWeaponFirstId + 1;

// What a match's weapons may take: a weapon counts as its pack unpacked (KB). With more than nine chosen each different
// one counts once, however many of it (weapons_page.cpp's kMaxTotal / kMaxKinds / kMatchKb, the same on every
// platform; a match's own load list may hold fewer).
constexpr int kWeaponsPerMatch = 100, kWeaponKinds = 28, kWeaponMatchKb = 6000;
// One weapon: over the first a match holds few of them (a dozen); over the second it's bigger than nearly all of the
// game's own (its biggest is about 626) and isn't saved.
constexpr int kWeaponWarnKb = 500, kWeaponMaxKb = 620;

// The stock weapons a mod may act like (like=: grip, swings, sounds, weight, damage, hit spheres): those of OPTIONS ->
// WEAPONS. Others are in the game's table, but not all can be picked up (70 froze the player).
struct ActsLike {
  int id;
  const char* name;
};
constexpr ActsLike kActsLike[] = {
    {4, "Steel chair"},   {5, "Table"},          {11, "Ladder"},      {15, "Title belt"},  {21, "Baseball bat"},
    {27, "Dumbbell"},     {60, "Crutch"},        {63, "Trash can"},   {65, "Fire extinguisher"}, {84, "Tire"},
    {87, "Drink cup"},    {88, "Kendo stick"},   {89, "Guitar"},      {90, "Mop"},         {102, "Sledgehammer"}};
inline const char* ActsLikeName(int id) {
  for (const ActsLike& a : kActsLike)
    if (a.id == id) return a.name;
  return nullptr;
}

// What a new model from a 3D file acts like at first: it has its own motions in every weapons match, hit data, and its
// model's origin is the place in the fist.
constexpr int kWeaponFileLike = 88;
// The ones held at their model's origin (their hold, motion 15020's track 1, lies a few cm from the kendo stick's; the
// chair's is 27 cm away, the sledgehammer's 23): a model laid over them is made bigger or smaller about the hand.
constexpr bool HeldAtOrigin(int id) { return id == 88 || id == 89 || id == 87; }

// Why a weapon pack's model (PACH entry 0) can't be used, or null. pack: unpacked. WWE '13 / 2K14 ones (0xB8-byte
// meshes, a material name at +0x7C) crash the game as it makes the weapon.
inline const char* BadWeaponModel(const Bytes& pack) {
  std::vector<PachEntry> kids;
  if (!PachRead(pack, kids)) return "can't be read";
  for (const auto& k : kids) {
    if (k.id != 0) continue;
    const Bytes d = Unpack(k.data);
    if (!IsJboy(d)) return "is missing (no JBOY at entry 0)";
    // (WWE '13's layout: the first mesh, at 8 + the mesh table's offset, names its material at +0x7C)
    const uint32_t meshes = Be32(&d[0x18]);
    const size_t o = 8 + size_t(Be32(&d[0x1C]));
    if (meshes && o + 0xB8 <= d.size() && Be32(&d[o + 0x78]) < 0x10000 && d[o + 0x7C] == 'y')
      return "is in WWE '13's / 2K14's format (not a SvR2011 model)";
    Model model;
    if (!JboyRead(d, model)) return "can't be read";
    return nullptr;
  }
  return "is missing (no entry 0)";
}

// The weapons 2011 throws with B: they have a throw motion of their type (WE00's 15925) and a physics body in pac/misc.pac (entry 120, by the
// weapon's number). The body moves the model's bones of its parts' names (sub_821C4BD8) [C asm + the files]: a model without them would stay
// behind. The others lack one of the two (table 5, ladder 11, extinguisher 65, cup 87: no motion; bat 21, dumbbell 27, tire 84: no body).
struct Thrown {
  int like;
  const char* bones[2];
};
constexpr Thrown kThrown[] = {{4, {"root", "bone03"}}, {15, {"root", nullptr}}, {60, {"root", nullptr}}, {63, {"root", nullptr}},
                              {88, {"root", nullptr}}, {89, {"root", nullptr}}, {90, {"root", "bone01"}}, {102, {"root", nullptr}}};

// Does the game throw a weapon mod like `like` with this pack (unpacked) with B? The game asks this itself (src/weapon_mods.cpp). why, when it
// doesn't: the bone its model lacks, "model" (can't be read), or null: the game doesn't throw that weapon at all.
inline bool CanBeThrown(int like, const Bytes& pack, const char** why) {
  *why = nullptr;
  const Thrown* t = nullptr;
  for (const Thrown& k : kThrown)
    if (k.like == like) t = &k;
  if (!t) return false;
  *why = "model";
  std::vector<PachEntry> kids;
  Model model;
  if (!PachRead(pack, kids)) return false;
  const PachEntry* first = nullptr;
  for (const auto& k : kids)
    if (k.id == 0 && !first) first = &k;
  if (!first || !JboyRead(Unpack(first->data), model)) return false;
  for (const char* bone : t->bones) {
    if (!bone) continue;
    bool there = false;
    for (const Node& n : model.nodes) there = there || n.name == bone;
    if (!there) return *why = bone, false;
  }
  return *why = nullptr, true;
}

// A pack's size as a match counts it (KB). pack: unpacked.
inline int WeaponKb(const Bytes& pack) { return int((pack.size() + 1023) / 1024); }

// ---- making one (weapon.cpp; the Mod Maker and svrmod, not the game)

struct StockWeapon {
  int id;
  std::string name;
  int kb;
  Bytes pack;  // as stored
  int grip = 0;                                // its type in the settings: which motions it is held and swung with
  int axis = 0;                                // its model's longest side: 0 x, 1 y, 2 z
  int hits = 0;                                // hits before it breaks (0 never)
  float damage = 0;
  int weight = 0;                              // 0 light, 1 medium, 2 heavy (what a blow with it costs), 3 not carried
  std::vector<std::array<float, 4>> spheres;   // its hit spheres: x y z radius, on the model
};
// The weapons of kActsLike the player's own pac\bg\bgEtc.pac has, with their packs.
bool StockWeapons(const std::string& bg_etc, std::vector<StockWeapon>& out, std::string* err = nullptr);

// The grips a motion entry of pac\m.pac (a PACH of YMKs banks: MOT/WEAP ...) has a pick-up (15080) for. In a match
// without one the game has no motions for that weapon and src/superstar_mods.cpp plays the steel chair's (sub_823941F8).
std::set<int> MotionGrips(const Bytes& entry);

// The weapon's textures, by name (pack entry 0xA).
std::vector<BundleTexture> WeaponTextures(const Bytes& pack);

// How a 3D file becomes a weapon that acts like a stock one (a game unit is 10 cm).
struct WeaponShape {
  std::string file;          // FBX / OBJ; empty: the pack's own model
  bool fit = true;           // laid over the stock weapon: its longest side along the stock's, the same length and centre
  float size = 1;            // on top
  bool about_origin = false; // (fit) the size about the stock weapon's origin - where the hand is - not its middle
  float turn[3] = {};        // degrees about x, y, z through its middle
  float move[3] = {};        // cm; y up
  float obj_unit_meters = 1; // an OBJ's unit
  std::map<std::string, Image> pictures;  // texture name -> the picture it gets
  int picture_max = 0;       // pictures no bigger than this (0: made smaller only when the weapon is too big)
};
struct WeaponReport {
  size_t verts = 0, triangles = 0, meshes = 0;
  int kb = 0;
  std::vector<std::string> warnings;
  std::vector<std::string> files;   // the pictures the 3D file brought
  std::vector<std::string> shrunk;  // textures made smaller to fit
};
// from: the pack whose model (or place, size, bones and break data, for a file) it takes. plain: a weapon with a plain
// material and one bone (the drink cup), whose material a file's meshes copy. -> the pack, ready for a mod.
bool MakeWeapon(const Bytes& from, const Bytes& plain, const WeaponShape& s, Bytes& pack, WeaponReport& rep, std::string* err = nullptr);

struct Arena;
// A scene for the 3D view (editor::ViewArena): the weapon, the stock one beside it, and hit spheres as rings.
// centre / reach: what a camera should look at.
bool WeaponScene(const Bytes& pack, const Bytes* stock, const std::vector<std::array<float, 4>>& spheres, const Bytes& plain,
                 Arena& scene, float centre[3], float& reach);

struct WeaponInfo {
  std::string id, name, author, version = "1.0";
  int like = 4, break_hits = -1, sounds = 0;  // (-1 / 0: like='s)
  bool extreme = true, backstage = true;
  bool stock = false;  // made from one of the game's own models
};
std::string WeaponManifest(const WeaponInfo& w);
// dir\manifest.txt + weapon.pac; false with why when the game (or the limits above) wouldn't take it.
bool WriteWeaponMod(const std::string& dir, const WeaponInfo& w, const Bytes& pack, std::string* err = nullptr);

}  // namespace svrfmt
