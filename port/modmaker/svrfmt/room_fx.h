// Effects of a modder's own room (smoke, steam, fire, sparks ...): 2011 particle scripts (PRTC) made from plain choices,
// put into the room package's effect pack beside the game's own. The format: docs/hctp_modding/20_effects.md (tools/hctp/
// hctp_fx.py write_prtc). Pictures are made here or are the modder's own.
#pragma once

#include <string>
#include <vector>

#include "bytes.h"
#include "texture.h"

namespace svrfmt {

struct RoomEffect {
  std::string kind = "smoke";      // EffectKinds()
  std::string picture;             // the modder's own (with transparency); "": the kind's
  float x = 0, y = 0, z = 0;       // metres, as a room's objects
  float size = 1, strength = 1;    // on top of the kind's
  float tint[3] = {1, 1, 1};
};

const std::vector<std::string>& EffectKinds();
// How a kind moves, for a preview (units of 10 cm, updates of 1/60 s; y down as the game's): a new picture every 1 / rate
// updates starts within `around` of the place, goes up by `up` and sideways by at most `side` each way, pulled down by `pull`.
struct EffectMotion {
  float rate, up, side, pull, around, size0, size1;
  int life, fade_in, fade_out;
  bool adds, turns;
};
bool EffectMotionOf(const RoomEffect& e, EffectMotion& m);
bool EffectPicture(const RoomEffect& e, Image& out);  // (its own or the kind's, in its colour)
float EffectHeight(const std::string& kind);  // where one usually starts (metres off the floor)
// The most of its pictures that are in the air at once.
int EffectParticles(const RoomEffect& e);

// `stock`: gm.pac's backstage effect pack (entry 1 of 78PK, unpacked). -> the pack with every effect added; ids[i]: effect
// i's number in it. false + *error: a picture can't be read, or too many.
bool AddEffects(const Bytes& stock, const std::vector<RoomEffect>& effects, Bytes& out, std::vector<int>& ids, std::string* error);

}  // namespace svrfmt
