// Building arenas from parts: an empty arena (only the ring, the floor and,
// if wanted, the ringside parts) and models copied in from any other arena
// (the prop library). The arena file the game loads still takes the place of
// one shipped arena (its slot: memory room, VS screen style); everything you
// see can come from elsewhere.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "arena.h"

namespace svrfmt {

struct EmptyOptions {
  bool keep_ringside = true;  // barrier, steps, announce table, timekeeper area
  bool keep_floor = true;     // the floor models (ar_ground*, the ring's floor and shadows)
};
struct EmptyReport {
  int models_emptied = 0, textures_shrunk = 0;
  size_t bytes_freed = 0;  // unpacked
};
// Empties every other model (one vertex, no triangles: the game still finds
// it) and shrinks the textures nothing visible uses to 4 x 4.
void MakeEmpty(Arena& a, const EmptyOptions& opt, EmptyReport& rep);

// The crowd (the people in the nested packs 0x4E20 and 0x4E2A, high and low detail) left out: no one in the
// seats. Returns the number of crowd models emptied.
int HideCrowd(Arena& a);
// The far crowd's seating areas. The game seats the far crowd itself when the arena loads, from four-cornered areas
// written as text in the crowd packs (0x4E20, 0x4E2A): children 21201 + 21202 (the second one's lines are also
// mirrored), and 21203 + 21204 for some match set-ups. A pair takes at most kMaxFarAreas lines, both texts together,
// a mirrored line counted once - a seat keeps its line's number in 7 bits (Limit Breaking, read from the code, 28 Dec
// 2026; stock has 8 + 94). Over it the game leaves the rest out from 2.3.0 (branch crowd-areas); older versions can
// crash at the load from 134 lines on. -> the most lines a pair of this arena has.
constexpr int kMaxFarAreas = 128;
int FarCrowdAreas(const Arena& a);

// The crowd's parts (suggestion 3dcea6: an outdoor arena's far stands floated in the sky). The crowd packs' seat
// files (0x4E20 high detail, 0x4E2A low) list the seat rows by stand - "; <stand>" then "A (x, z, step, w); seats"
// lines - and then the people, by model type: "[n] count { C00(b03) ... }" (row C, seat 00, texture b03; a
// person without "(bNN)" wears the one before). A stand's rows run out from the ring.
struct CrowdStand {
  std::string key;                // its comment as written (cp932): the same in every seat file
  std::string name;               // in English ("Far side, right" ...; else "Stand N")
  std::vector<std::string> rows;  // its rows, nearest the ring first
  int people = 0;                 // people seated in it (left-out ones too), in the high-detail seat file
};
std::vector<CrowdStand> CrowdStands(const Arena& a);
// keep[stand index] = rows kept from the ring (0: none; a stand not in it, or more rows than it has: all). People in
// the rows left out are written off as comments ("; off C00(b03)") and each type's count fixed, so a later call with
// more rows brings them back. Every seat file of both crowd packs; returns the people left out (now).
int CropCrowd(Arena& a, const std::map<int, int>& keep);
// The seat file text alone (tests): the same, for one file.
std::string CropSeatText(const std::string& text, const std::vector<std::string>& stand_keys, const std::map<int, int>& keep,
                         int* left_out);

// The crowd's colour is the arena texture "aud_lightmap" (RAW's red, SmackDown's blue; report 5fbf5a). Its DXT1 / DXT5
// colour blocks rewritten in place (same size): each end colour made grey at its own brightness, times `rgb` and
// `bright` - (1,1,1) x 1 is neutral; `rgb` null keeps its own colour, only x `bright`. Returns false when the arena
// has none (or it isn't DXT1 / DXT5).
bool HasAudienceLightmap(const Arena& a);
bool TintAudienceLightmap(Arena& a, const float rgb[3], float bright);
// `from`'s aud_lightmap over `to`'s (same name and size only): a reopened mod's tint undone before it's applied again.
bool CopyAudienceLightmap(Arena& to, const Arena& from);

// The models of an arena worth offering in the library (not empty, not the ring kit).
std::vector<int> LibraryModels(const Arena& src);

// Copies model `src_model` of `src` into `dst`, as new static meshes on
// `host_model` (rigged parts stand in their bind pose). Its textures come
// along (renamed when `dst` has a different texture of the same name).
// Returns the first new mesh index on the host (-1 on failure).
int CopyModelInto(Arena& dst, int host_model, const Arena& src, int src_model, std::string* error = nullptr,
                  int only_mesh = -1);  // (only_mesh: that one part of the model)

// ---- an arena's lights as values (entry 0x7530, a bank of light sets; the format: editor.cpp "stage lights")
// A set's look: two fill lights (channel 0 shines from below, 1 from above: the "ground" and "sky" colours) and up to
// four directional lights (channels 10-13). Sets 10-14 light the wrestlers and the ring in a match, 200-202 the same
// on the stage and ramp (set 10 plus the coloured key light in channel 12), 100 every arena model without l(n).
struct LightLook {
  bool fill_on[2] = {}, dir_on[4] = {};  // the set has the channel
  float fill[2][3] = {};                 // colours (1 = full; the game takes up to about 16)
  float dir[4][3] = {};                  // unit vectors from the centre to the light (game space: y down)
  float col[4][3] = {};
};
// The set's first keys. false: the bank has no such set.
bool ReadLightLook(const Bytes& bank, int set, LightLook& out);
// The look written into EVERY key of the set's channels (a look that changed over time then stands still); a channel
// the set lacks is skipped, the bank's size never changes. A light's distance stays, only its direction turns.
// keep_key: channel 12 is left as it is (the entrance sets' coloured key light). -> channels written.
// done: key streams already written (sets may share one): a stream in it is skipped, the ones written are added.
int WriteLightLook(Bytes& bank, int set, const LightLook& look, bool keep_key = false, std::set<size_t>* done = nullptr);
// Every fill and directional colour of the set times rgb. -> channels written.
int ScaleLightSet(Bytes& bank, int set, const float rgb[3], std::set<size_t>* done = nullptr);
// One channel's colour (channel: 0, 1, 10-13) in every key. -> written.
bool SetLightColor(Bytes& bank, int set, int channel, const float rgb[3]);
std::vector<int> LightSetIds(const Bytes& bank);

}  // namespace svrfmt
