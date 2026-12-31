// A weapon's hold baked into its model (weapon_hold.h).
#include "weapon_hold.h"

#include <cmath>

#include "jboy.h"
#include "pac.h"
#include "weapon.h"

namespace svrfmt {

bool HoldWeapon(const Bytes& pack, const WeaponHold& h, Bytes& out, std::string* err) {
  if (!h.Any()) {
    out = pack;
    return true;
  }
  auto fail = [&](const char* why) {
    if (err) *err = why;
    return false;
  };
  std::vector<PachEntry> kids;
  if (!PachRead(Unpack(pack), kids)) return fail("the weapon can't be read");
  const float d = 3.14159265f / 180, cx = std::cos(h.turn[0] * d), sx = std::sin(h.turn[0] * d), cy = std::cos(h.turn[1] * d),
              sy = std::sin(h.turn[1] * d), cz = std::cos(h.turn[2] * d), sz = std::sin(h.turn[2] * d);
  const float r[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx}, {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx}, {-sy, cy * sx, cy * cx}};
  bool any = false;
  for (auto& k : kids) {
    if (k.id != 0) continue;
    Model m;
    if (!JboyRead(Unpack(k.data), m)) return fail("the weapon's model can't be read");
    for (auto& s : m.meshes) {
      for (auto& v : s.verts) {
        float p[3] = {}, n[3] = {};
        for (int i = 0; i < 3; ++i)
          for (int j = 0; j < 3; ++j) p[i] += r[i][j] * v.pos[j], n[i] += r[i][j] * v.normal[j];
        for (int i = 0; i < 3; ++i) v.pos[i] = p[i] + h.move[i] / 10, v.normal[i] = n[i];
      }
      Bound(s);
    }
    k.data = JboyWrite(m), any = true;
  }
  if (!any) return fail("the weapon has no model");
  const Bytes raw = PachWrite(kids);
  if (BadWeaponModel(raw)) return fail("the held model can't be used");
  out = BpeEncode(raw);
  return true;
}

}  // namespace svrfmt
