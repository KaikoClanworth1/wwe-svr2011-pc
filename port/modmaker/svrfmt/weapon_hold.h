#pragma once

#include <string>

#include "bytes.h"

namespace svrfmt {

// How a weapon lies in the hand: its model turned (degrees, Rz Ry Rx) and then moved (cm, the model's own axes) about its
// origin, which the motions put at one place of the right hand. The hit spheres stay: they go with the motions.
struct WeaponHold {
  float turn[3] = {}, move[3] = {};
  bool Any() const { return turn[0] || turn[1] || turn[2] || move[0] || move[1] || move[2]; }
};
// The pack with its model held so. No hold: the same bytes.
bool HoldWeapon(const Bytes& pack, const WeaponHold& h, Bytes& out, std::string* err = nullptr);

}  // namespace svrfmt
