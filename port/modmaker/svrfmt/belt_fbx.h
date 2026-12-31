// A title belt to Blender and back (docs/TITLE_MODS.md "A belt of your own shape"). A title's belt is 7-9 models - the
// SOBJ entries of pac\evt\evtobj.pac: stretched out, folded, round the waist, held at one end, the entrances' - each a
// PACH with its model (part 0) and a copy of the belt's textures (part 0xA). Export: one FBX a shape, with its bones and
// weights, and the pictures as PNG. Import: every FBX that was changed replaces its shape; a changed stretched one is
// carried over to the shapes whose own FBX wasn't changed - the shapes share their texture layout, so each point of the
// stretched belt is found again on the others. No model comes from here: all from the player's own game files.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "bytes.h"

namespace svrfmt {

using BeltEntries = std::map<uint32_t, Bytes>;  // SOBJ id -> the entry as stored

// How big a shape can get: the game's biggest of its kind (the 5000s are shown in entrances, the others elsewhere), all its
// parts unpacked (2004: 1,194,814; 5004: 1,366,130) and as stored (2005: 681,984; 5005: 837,120), and kBeltOver more: a model
// written here packs a fifth worse than the game's, so its own biggest belts would have no room for any change.
constexpr size_t kBeltOver = 64 * 1024;
constexpr size_t BeltMaxUnpacked(uint32_t id) { return (id / 1000 == 5 ? 1366130 : 1194814) + kBeltOver; }
constexpr size_t BeltMaxStored(uint32_t id) { return (id / 1000 == 5 ? 837120 : 681984) + kBeltOver; }

// The entries `ids` of an evtobj.pac (the ids it hasn't are left out).
bool BeltEntriesOf(const Bytes& evtobj_pac, const std::vector<uint32_t>& ids, BeltEntries& out);

// "stretched", "folded", "round the waist", "in entrances" ... by the entry's id.
std::string BeltShapeName(uint32_t id);
// The stretched one the others can be made from: the first of the 2000s (0: none).
uint32_t BeltMainShape(const BeltEntries& entries);

struct BeltReport {
  int shapes = 0, changed = 0, carried = 0, pictures = 0;
  std::vector<std::string> lines;     // what happened to each shape
  std::vector<std::string> warnings;
  std::string error;                  // why nothing was made
};

// dir\<id> <shape>.fbx, dir\textures\*.png and dir\Read me.txt.
bool BeltExport(const BeltEntries& entries, const std::string& dir, BeltReport& rep);

// `path`: the folder of an export (every "<id> ....fbx" in it), or one FBX (its name's id, else the stretched shape).
// `carry`: a changed stretched belt changes the other shapes too. -> the entries that changed, under their own ids.
// false: rep.error says why.
bool BeltImport(const BeltEntries& entries, const std::string& path, bool carry, BeltEntries& out, BeltReport& rep);

// The belt picked up in a match (the game's: pac\bg\bgEtc.pac STG/WPON pack 14, a small copy of the folded shape, turned
// over and 1.145 times as big) made from the folded one among `entries` (under the game's ids): a weapon pack of a model on one bone,
// its pictures at half size and their mip list. The game takes it from a title mod's belt/pickup.bin. false: why.
constexpr size_t kPickupMaxBytes = 400 * 1024;
bool BeltPickup(const BeltEntries& entries, Bytes& out, std::string& why);

// Test: export and import back (nothing may count as changed), then the stretched belt carried to every shape and
// measured against the game's own model there. -> lines; ok false when a shape is off. `dir`: a scratch folder.
bool BeltSelfTest(const BeltEntries& entries, const std::string& dir, std::vector<std::string>& lines);

// svrmod's belt-export / belt-import / belt-test (belt_cli.cpp). false: argv is none of them.
bool BeltCli(int argc, char** argv, int& code);

}  // namespace svrfmt
