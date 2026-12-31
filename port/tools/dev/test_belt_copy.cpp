// Test of modmaker/svrfmt/belt_copy.h on the game's own belts: every title belt's whole set of SOBJ entries (from
// title_port titles' "sobj"), copied to band 7 the way the Mod Maker and the game do. For each copy:
// - every texture name its parts refer to (model, MipmapData XML, any part but the bundle) that is one of the
//   original's bundle names - compared without regard to case - must have become the copy's: none of the old names
//   may be left in a part;
// - every name the copy's parts refer to must be in the copy's own bundle (without regard to case);
// - the unpacked parts keep their sizes.
//   clang++ -std=c++20 -O1 -DSVRFMT_INFLATE -I modmaker/svrfmt tools/dev/test_belt_copy.cpp modmaker/svrfmt/pac.cpp
//     modmaker/svrfmt/texture.cpp <unzip.o of launcher/unzip.c> -o <somewhere>/tbc.exe
//   tbc <pac\evt\evtobj.pac> <title=id,id,...> ...
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>

#include "belt_copy.h"

using namespace svrfmt;

namespace {
int bad = 0, checks = 0;
std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}
// whole-name tokens (letters, digits, _), 4 or more long, lower case, with their offsets
std::vector<std::pair<size_t, std::string>> Tokens(const Bytes& b) {
  std::vector<std::pair<size_t, std::string>> out;
  for (size_t i = 0; i < b.size();) {
    if (!BeltNameChar(b[i])) { ++i; continue; }
    size_t j = i;
    while (j < b.size() && BeltNameChar(b[j])) ++j;
    if (j - i >= 4 && j - i <= 40) out.emplace_back(i, Lower(std::string(b.begin() + i, b.begin() + j)));
    i = j;
  }
  return out;
}
std::set<std::string> BundleNames(const std::vector<PachEntry>& parts) {
  std::set<std::string> n;
  for (const auto& p : parts) {
    std::vector<BundleTexture> t;
    const Bytes raw = BeltUnpacked(p.data);
    if (IsTextureBundle(raw) && BundleRead(raw, t))
      for (const auto& x : t) n.insert(Lower(x.name));
  }
  return n;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  std::ifstream f(argv[1], std::ios::binary);
  Epac e;
  if (!EpacRead(Bytes(std::istreambuf_iterator<char>(f), {}), e)) return 3;
  std::map<uint32_t, Bytes> all;
  for (const auto& g : e.groups)
    if (g.type == "SOBJ")
      for (const auto& en : g.entries) all[uint32_t(std::strtoul(en.name.c_str(), nullptr, 10))] = en.data;
  for (int a = 2; a < argc; ++a) {
    const std::string arg = argv[a], title = arg.substr(0, arg.find('='));
    std::map<uint32_t, Bytes> set;
    for (size_t at = arg.find('=') + 1; at < arg.size();) {
      size_t c = arg.find(',', at);
      if (c == std::string::npos) c = arg.size();
      const uint32_t id = uint32_t(std::strtoul(arg.substr(at, c - at).c_str(), nullptr, 10));
      if (all.count(id)) set[id] = all[id];
      at = c + 1;
    }
    const auto rename = BeltRenames(set, 7);
    std::map<std::string, std::string> lower_rename;
    for (const auto& [k, v] : rename) lower_rename[Lower(k)] = Lower(v);
    int entry_bad = 0;
    for (const auto& [id, blob] : set) {
      Bytes copy;
      auto none = [](const Image&, int, int, DxtFormat) { return Bytes(); };
      if (!BeltEntryCopy(blob, rename, {}, none, copy)) { std::printf("FAIL  %s %u: not a PACH\n", title.c_str(), id); ++bad; continue; }
      std::vector<PachEntry> po, pc;
      PachRead(BeltUnpacked(blob), po), PachRead(BeltUnpacked(copy), pc);
      const std::set<std::string> old_names = BundleNames(po), new_names = BundleNames(pc);
      for (size_t k = 0; k < po.size() && k < pc.size(); ++k) {
        const Bytes ro = BeltUnpacked(po[k].data), rc = BeltUnpacked(pc[k].data);
        std::vector<BundleTexture> t;
        if (IsTextureBundle(ro) && BundleRead(ro, t)) continue;
        ++checks;
        if (ro.size() != rc.size()) std::printf("FAIL  %s %u part %u: size %zu -> %zu\n", title.c_str(), id, po[k].id, ro.size(), rc.size()), ++bad, ++entry_bad;
        for (const auto& [off, tok] : Tokens(rc))
          if (old_names.count(tok) && lower_rename.count(tok))  // (an old name left)
            std::printf("FAIL  %s %u part %u @%zu: old name %s left\n", title.c_str(), id, po[k].id, off, tok.c_str()), ++bad, ++entry_bad;
        for (const auto& [off, tok] : Tokens(ro))
          if (old_names.count(tok)) {  // (a reference to the original's bundle: the copy's must be in the copy's bundle)
            const auto r = lower_rename.find(tok);
            const std::string want = r == lower_rename.end() ? tok : r->second;
            if (!new_names.count(want))
              std::printf("FAIL  %s %u part %u @%zu: %s refers to %s, not in its bundle\n", title.c_str(), id, po[k].id, off,
                          tok.c_str(), want.c_str()), ++bad, ++entry_bad;
          }
      }
    }
    std::printf("%s  %s: %zu entries, %zu renames\n", entry_bad ? "FAIL" : "ok  ", title.c_str(), set.size(), rename.size());
  }
  std::printf("%d part checks, %s\n", checks, bad ? "FAILED" : "all passed");
  return bad ? 1 : 0;
}
