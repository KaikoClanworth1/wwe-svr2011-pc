// The belt over the ring in a title ladder match (pac\bg\bgEtc.pac STGL/<title>, 0000-0013: a PACH, part 0 the textures
// with the rope's, part 1 a PACH of two models - 0 the rope, 1 the belt). The hanging belt is the title's stretched belt
// of the entrances (pac\evt\evtobj.pac SOBJ 20xx, whose id is its model's name) turned by a quarter and enlarged:
// (x, y, z) -> (-x, z, y) * 1.118, then a shift - 13 of the 14 titles fit point for point (1.09-1.14; 2514 leans a
// little besides). Up is -y there: the belt hangs as a closed ring, its plate at the bottom (the largest y, 0.66) facing
// down, in a loop of the rope that goes round the plate's middle (to y 0.84, x -1.48..1.19; the rope itself goes up to
// -500). So the plate's front is put where the game's is under the loop, and the loop is made as much wider as the belt
// is than the game's. So a title mod's
// own belt hangs there as well: made here from the mod's SOBJ entry and the player's own bgEtc.pac at the merge
// (move_packs.cpp) - nothing more in the mod, the Mod Maker makes no file for it.
// Kept from the game's file: the rope (but for that), the bones, their names and spheres (what the match can ask of the model). Changed:
// the belt's meshes and textures. The name plate's mesh is left out: its picture is written by the entrances only.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "belt_copy.h"
#include "jboy.h"
#include "pac.h"
#include "texture.h"

namespace svrfmt {

// Each title's SOBJ model that hangs (the model's name in its STGL entry; titles 2 and 12 share one).
inline constexpr uint32_t kBeltHangModel[14] = {2024, 2029, 2027, 2030, 2022, 2023, 2028, 2026, 2025, 2307, 2052, 2310, 2027, 2514};
// The biggest of the game's fourteen, unpacked, is 992,500 bytes: never more than that in its place.
inline constexpr size_t kBeltHangMost = 992'500;

inline std::string BeltHangLower(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

// Raise it whenever BeltHang makes something else than before: the made files are kept while this is the same
// (src/belt_hang.cpp's stamp), or players keep an old one.
inline constexpr int kBeltHangRule = 3;

// `stock`: the title's STGL entry; `belt`: the SOBJ entry (the game's id or a copy in a band). -> what is wrong, or
// nullptr and the new STGL entry in `out`.
inline const char* BeltHang(const Bytes& stock, const Bytes& belt, Bytes& out) {
  std::vector<PachEntry> parts, models, mine;
  if (!PachRead(BeltUnpacked(stock), parts)) return "the game's hanging belt can't be read";
  const auto part = [](std::vector<PachEntry>& v, uint32_t id) -> PachEntry* {
    for (auto& p : v)
      if (p.id == id) return &p;
    return nullptr;
  };
  PachEntry *tex = part(parts, 0), *mod = part(parts, 1);
  std::vector<BundleTexture> old;
  if (!tex || !mod || !BundleRead(BeltUnpacked(tex->data), old) || !PachRead(BeltUnpacked(mod->data), models))
    return "the game's hanging belt isn't as expected";
  PachEntry *rope = part(models, 0), *hang = part(models, 1);
  Model rope_model, was, from;
  if (!rope || !hang || !JboyRead(BeltUnpacked(rope->data), rope_model) || !JboyRead(BeltUnpacked(hang->data), was) || was.meshes.empty())
    return "the game's hanging belt has no rope or no belt";

  if (!PachRead(BeltUnpacked(belt), mine)) return "the belt isn't a pack";
  const PachEntry *body = part(mine, 0), *pictures = part(mine, 0xA);
  std::vector<BundleTexture> textures;
  if (!body || !pictures || !BundleRead(BeltUnpacked(pictures->data), textures) || !JboyRead(BeltUnpacked(body->data), from))
    return "the belt has no model or no pictures";
  std::map<std::string, bool> there;
  for (const auto& t : textures) there[BeltHangLower(t.name)] = true;

  constexpr float kSize = 1.118f, kShift[3] = {0.02f, 0.f, -0.275f};
  // (the belt where the loop goes round it: its front's y, how far it reaches to either side)
  struct Middle {
    float front = -1e9f, left = 0.f, right = 0.f;
  };
  const auto middle = [](const Model& m) {
    Middle a;
    for (const bool all : {false, true}) {  // (no point there: the whole belt's front)
      for (const Mesh& s : m.meshes)
        for (const Vertex& v : s.verts) {
          if (!all && (v.pos[2] < -0.6f || v.pos[2] > 0.75f)) continue;
          a.front = std::max(a.front, v.pos[1]);
          if (!all) a.left = std::max(a.left, -v.pos[0]), a.right = std::max(a.right, v.pos[0]);
        }
      if (a.front > -1e8f) break;
    }
    return a;
  };
  Model now = was;  // (its header, name, bones)
  now.meshes.clear(), now.textures.clear();
  for (Mesh s : from.meshes) {
    const int slot = DiffuseSlot(s);
    if (slot < 0 || slot >= int(from.textures.size()) || !there.count(BeltHangLower(from.textures[size_t(slot)]))) continue;  // (the name plate)
    for (Vertex& v : s.verts)
      for (float* p : {v.pos, v.normal}) {
        const float x = p[0], y = p[1], z = p[2];
        p[0] = -x, p[1] = z, p[2] = y;
        if (p == v.pos)
          for (int k = 0; k < 3; ++k) p[k] = p[k] * kSize + kShift[k];
      }
    // (all of it on the one bone the game's hangs on)
    s.palette = was.meshes[0].palette;
    s.weights.assign(1, std::vector<Weight>(s.verts.size(), Weight{{0, 0, 0, 0}, 1.f}));
    // (its texture slots, into a list of what is left)
    for (Param& p : s.params) {
      if (p.type != 0x0F || p.value.size() < 4) continue;
      const int32_t at = int32_t(Be32(p.value.data()));
      if (at < 0 || at >= int32_t(from.textures.size())) continue;
      now.textures.push_back(from.textures[size_t(at)]);
      PutBe32(p.value.data(), uint32_t(now.textures.size() - 1));
    }
    s.material = uint32_t(now.meshes.size());
    now.meshes.push_back(std::move(s));
  }
  if (now.meshes.empty()) return "the belt has no mesh with a picture";
  const Middle old_at = middle(was), at = middle(now);
  const float down = old_at.front - at.front;
  if (!(std::fabs(down) < 100.f && at.left < 100.f && at.right < 100.f)) return "the belt's size makes no sense";  // (also a point that isn't a number)
  for (Mesh& s : now.meshes) {
    for (Vertex& v : s.verts) v.pos[1] += down;
    Bound(s);
  }
  // the loop wider for a wider belt, each side by itself; the knot and the rope above it (y under -4) as they are
  const auto wider = [](float now_is, float was_is) {
    const float f = was_is > 0.1f ? now_is / was_is : 1.f;
    return f > 1.05f ? std::min(f, 4.f) : 1.f;
  };
  const float left = wider(at.left, old_at.left), right = wider(at.right, old_at.right);
  if (left > 1.f || right > 1.f) {
    for (Mesh& s : rope_model.meshes)
      for (Vertex& v : s.verts) {
        const float part = std::clamp((v.pos[1] + 4.f) / 1.5f, 0.f, 1.f);
        v.pos[0] *= 1.f + ((v.pos[0] < 0 ? left : right) - 1.f) * part;
      }
    const bool packed = IsBpe(rope->data);
    rope->data = JboyWrite(rope_model);
    if (packed) rope->data = BpeEncode(rope->data);
  }
  for (const auto& name : rope_model.textures) {
    const std::string low = BeltHangLower(name);
    if (there.count(low)) continue;
    const auto t = std::find_if(old.begin(), old.end(), [&](const BundleTexture& x) { return BeltHangLower(x.name) == low; });
    if (t == old.end()) return "the rope's picture isn't in the game's file";
    there[low] = true, textures.push_back(*t);
  }
  const auto pack = [](const Bytes& raw, bool bpe) { return bpe ? BpeEncode(raw) : raw; };
  hang->data = pack(JboyWrite(now), IsBpe(hang->data));
  const Bytes all_models = PachWrite(models), all_textures = BundleWrite(textures);
  if (all_models.size() + all_textures.size() > kBeltHangMost) return "it is bigger than the biggest of the game's";
  mod->data = pack(all_models, IsBpe(mod->data));
  tex->data = pack(all_textures, IsBpe(tex->data));
  out = PachWrite(parts);
  return nullptr;
}

}  // namespace svrfmt
