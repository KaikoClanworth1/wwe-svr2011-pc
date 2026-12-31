// Title belts in a band of their own (docs/TITLE_MODS.md "Its own belt"): a belt's SOBJ entries (pac\evt\evtobj.pac:
// each a PACH, its model at part 0 and a texture bundle at 0xA - every entry carries its own copy of the belt's
// textures, found by NAME once loaded) moved to new ids, with every texture renamed at the same length so a copy's
// textures never stand in for another belt's. Header-only: the game (title_new.cpp, moving a mod's band at start), the
// Mod Maker (the Titles page) and svrmod (belt-copy) share it.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "pac.h"
#include "texture.h"

namespace svrfmt {

// An id moved to a band: the thousand and the last two digits kept, the hundreds the band (7-9: the game's own belts
// and its placeholders use 0-6).
inline uint32_t BeltIdInBand(uint32_t id, int band) { return id / 1000 * 1000 + uint32_t(band) * 100 + id % 100; }

inline Bytes BeltUnpacked(const Bytes& b) {
  Bytes o;
  return IsBpe(b) && BpeDecode(b, o) ? o : b;
}

// The renames for entries `entries` (id -> stored entry) moved to `band`: each bundle texture's name with its first four
// letters replaced, same length - by the moved id of the id they spell when that is one of the entries' ids (3003_01 ->
// 3703_01; a moved copy's 3703_01 -> 3803_01), else by the moved id of the first entry holding it (nameplate_b ->
// 2703plate_b). Names under five letters are left as they are. (Part 0x1E's own one-picture bundle, "nameplate" - the bare
// plate the game writes the champion's name on, found by that name - is no texture bundle of this kind and keeps its
// name: each copy writes its own champion's name on it.)
inline std::map<std::string, std::string> BeltRenames(const std::map<uint32_t, Bytes>& entries, int band) {
  std::map<std::string, std::string> out;
  for (const auto& [id, blob] : entries) {
    std::vector<PachEntry> parts;
    if (!PachRead(BeltUnpacked(blob), parts)) continue;
    for (const auto& p : parts) {
      const Bytes raw = BeltUnpacked(p.data);
      std::vector<BundleTexture> tex;
      if (!IsTextureBundle(raw) || !BundleRead(raw, tex)) continue;
      for (const auto& t : tex) {
        if (out.count(t.name) || t.name.size() < 5) continue;
        uint32_t pre = 0;
        if (std::all_of(t.name.begin(), t.name.begin() + 4, [](char c) { return std::isdigit(uint8_t(c)) != 0; }))
          pre = uint32_t(std::stoul(t.name.substr(0, 4)));
        const std::string to = std::to_string(BeltIdInBand(pre && entries.count(pre) ? pre : id, band));
        out[t.name] = to + t.name.substr(4);
      }
    }
  }
  return out;
}

// The renames in a part that isn't a texture bundle (the model's material list, the 0x64 MipmapData XML, ...): each
// name found WITHOUT regard to case (the model writes 3009_world_hv for the bundle's 3009_world_HV; the game finds
// textures so) where it stands as a whole name - not inside a longer one - gets its first four letters replaced, the
// rest kept as the part has it. (A rename only ever changes the first four letters: BeltRenames.)
inline bool BeltNameChar(uint8_t c) { return std::isalnum(c) || c == '_'; }
inline void BeltRenameIn(Bytes& raw, const std::map<std::string, std::string>& rename) {
  for (const auto& [from, to] : rename) {
    if (from.size() < 5 || to.size() != from.size()) continue;
    const auto eq = [](uint8_t a, uint8_t b) { return std::tolower(a) == std::tolower(b); };
    for (auto it = std::search(raw.begin(), raw.end(), from.begin(), from.end(), eq); it != raw.end();
         it = std::search(it + 1, raw.end(), from.begin(), from.end(), eq)) {
      const size_t at = size_t(it - raw.begin());
      if ((at && BeltNameChar(raw[at - 1])) || (at + from.size() < raw.size() && BeltNameChar(raw[at + from.size()])))
        continue;  // (inside a longer name: 3003_01 in 3003_01B)
      std::copy(to.begin(), to.begin() + 4, it);
    }
  }
}

// One entry with the renames applied (bundles: their names; other parts: BeltRenameIn) and
// pictures (stock names -> RGBA picture, `encode(picture, w, h, format)` -> DDS) put into the bundles at the stock size
// and format. -> false: not a PACH. `pictured`: how many textures got a picture.
template <class Encode>
bool BeltEntryCopy(const Bytes& blob, const std::map<std::string, std::string>& rename,
                   const std::map<std::string, Image>& pictures, Encode encode, Bytes& out, int* pictured = nullptr) {
  const bool outer_bpe = IsBpe(blob);
  std::vector<PachEntry> parts;
  if (!PachRead(BeltUnpacked(blob), parts)) return false;
  for (auto& p : parts) {
    const bool bpe = IsBpe(p.data);
    Bytes raw = BeltUnpacked(p.data);
    std::vector<BundleTexture> tex;
    if (IsTextureBundle(raw) && BundleRead(raw, tex)) {
      for (auto& t : tex) {
        const auto pic = pictures.find(t.name);
        DdsInfo was;
        if (pic != pictures.end() && DdsInfoOf(t.data, was)) {
          t.data = encode(pic->second, was.w, was.h, was.format);
          if (pictured) ++*pictured;
        }
        const auto r = rename.find(t.name);
        if (r != rename.end()) t.name = r->second;
      }
      raw = BundleWrite(tex);
    } else {
      BeltRenameIn(raw, rename);
    }
    p.data = bpe ? BpeEncode(raw) : raw;
  }
  out = PachWrite(parts);
  if (outer_bpe) out = BpeEncode(out);
  return true;
}

}  // namespace svrfmt
