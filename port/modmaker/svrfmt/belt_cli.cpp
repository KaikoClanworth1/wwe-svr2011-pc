// svrmod's belt switches (svrfmt/belt_fbx.h; docs/TITLE_MODS.md "A belt of your own shape").
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>

#include "belt_fbx.h"

namespace svrfmt {

namespace {

// belt-export <evtobj.pac> <ids,...> <folder>: a title belt's shapes as FBX with their pictures (svrfmt/belt_fbx.h).
// belt-import <evtobj.pac> <ids,...> <folder or .fbx> <out folder> [each]: back -> <out>/belt/<id>.bin and pack.txt of the
// shapes that changed (each: every shape only from its own file, none made from the stretched one).
// belt-test <evtobj.pac> <ids,...> <scratch folder>: out and back unchanged, and the stretched one carried to every shape.
int BeltShape(int argc, char** argv) {
  const std::string cmd = argv[1];
  Bytes pac;
  std::vector<uint32_t> ids;
  for (std::stringstream ss(argv[3]); ss.good();) {
    std::string v;
    std::getline(ss, v, ',');
    if (!v.empty()) ids.push_back(uint32_t(std::strtoul(v.c_str(), nullptr, 10)));
  }
  BeltEntries belt, made;
  if (!ReadFile(argv[2], pac) || !BeltEntriesOf(pac, ids, belt)) { std::printf("%s: no belt entries\n", argv[2]); return 1; }
  if (cmd == "belt-test") {
    std::vector<std::string> lines;
    const bool ok = BeltSelfTest(belt, argv[4], lines);
    for (const auto& l : lines) std::printf("%s\n", l.c_str());
    return ok ? 0 : 1;
  }
  BeltReport rep;
  const bool ok = cmd == "belt-export" ? BeltExport(belt, argv[4], rep) : BeltImport(belt, argv[4], argc < 7, made, rep);
  for (const auto& l : rep.lines) std::printf("%s\n", l.c_str());
  for (const auto& w : rep.warnings) std::printf("warning: %s\n", w.c_str());
  if (!ok) { std::printf("error: %s\n", rep.error.c_str()); return 1; }
  if (cmd == "belt-export") return 0;
  std::string pack;
  { std::error_code ec; std::filesystem::create_directories(std::string(argv[5]) + "/belt", ec); }
  for (const auto& [id, b] : made) {
    const std::string n = std::to_string(id);
    if (!WriteFile(std::string(argv[5]) + "/belt/" + n + ".bin", b)) return 1;
    pack += "pacentry evt\\evtobj.pac SOBJ " + n + " belt/" + n + ".bin\n";
  }
  BeltEntries whole = belt;
  for (const auto& [id, b] : made) whole[id] = b;
  Bytes pick;
  std::string why;
  if (!BeltPickup(whole, pick, why)) std::printf("the one picked up in a match stays the game's: %s\n", why.c_str());
  else if (!WriteFile(std::string(argv[5]) + "/belt/pickup.bin", pick)) return 1;
  return WriteFile(std::string(argv[5]) + "/pack.txt", Bytes(pack.begin(), pack.end())) ? 0 : 1;
}

}  // namespace

bool BeltCli(int argc, char** argv, int& code) {
  const std::string cmd = argc > 1 ? argv[1] : "";
  if (!(argc == 5 && (cmd == "belt-export" || cmd == "belt-test")) && !((argc == 6 || argc == 7) && cmd == "belt-import")) return false;
  code = BeltShape(argc, argv);
  return true;
}

}  // namespace svrfmt
