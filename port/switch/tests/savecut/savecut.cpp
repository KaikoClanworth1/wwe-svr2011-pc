// PC test of switch/nx_save_cut.h with the real save check (port/src/save_safe.cpp).
//   savecut <a whole Saves folder> <work folder, new>
// Both a "Saves" and a "Saves_cut_test" go through what the console does with SaveData.dat - the copy into .mount, the game's
// delete and new write there, the move over the save - and the first may never be cut or changed by the test.
#include "../../../src/save_safe.h"
#include "../../nx_save_cut.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace svr2011::save_safe;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static Log g_log = [](int l, const std::string& t) { std::printf("    [%d] %s\n", l, t.c_str()); };

static std::vector<char> Bytes(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::vector<char>(std::istreambuf_iterator<char>(in), {});
}
static std::map<std::string, std::vector<char>> Tree(const fs::path& dir) {
  std::map<std::string, std::vector<char>> all;
  for (const auto& e : fs::recursive_directory_iterator(dir))
    if (e.is_regular_file()) all[e.path().lexically_relative(dir).generic_string()] = Bytes(e.path());
  return all;
}
static std::vector<char> Changed(std::vector<char> d) {  // SaveData.dat with a byte changed and its checksum redone
  d[0x60000] ^= 0x5A;
  uint32_t sum = 0;
  for (size_t i = 0x1C; i < 0x812DC; ++i) sum += uint8_t(d[i]);
  for (int i = 0; i < 4; ++i) d[0x18 + i] = char(sum >> (24 - 8 * i));
  return d;
}

struct Ended {};  // (the console's svcExitProcess)

// The console's file functions, as nx_main.cpp wraps them. The test's paths begin at the card's root.
struct Card {
  fs::path root;
  nx_save_cut::SaveCut cut;
  int next_fd = 3;

  fs::path Real(const std::string& p) const { return root / p.substr(1); }
  void Write(const std::string& path, const std::vector<char>& d) {
    std::ofstream out(Real(path), std::ios::binary | std::ios::trunc);
    const int fd = next_fd++;
    cut.Opened(fd, path.c_str(), true);
    if (cut.CutHere(fd, d.size())) {
      out.write(d.data(), std::streamsize(d.size() / 2));
      out.close();
      std::ofstream(root / "SvR2011/Saves_cut_test/cut_done.txt") << "cut\n";
      throw Ended{};
    }
    out.write(d.data(), std::streamsize(d.size()));
    out.close();
    cut.Closed(fd);
  }
  void Rename(const std::string& from, const std::string& to) {
    fs::rename(Real(from), Real(to));
    cut.Renamed(from.c_str());
  }

  static std::string Inner(const std::string& saves) { return saves + "/.mount/SaveData.dat/SaveData.Dat"; }
  void Open(const std::string& saves) {  // (PrepareFlatMount)
    fs::create_directories(Real(saves + "/.mount/SaveData.dat"));
    Write(Inner(saves), Bytes(Real(saves + "/SaveData.dat")));
  }
  void Close(const std::string& saves) {  // (CommitFlatMount)
    Rename(Inner(saves), saves + "/SaveData.dat");
    fs::remove_all(Real(saves + "/.mount/SaveData.dat"));
  }
  void Load(const std::string& saves) { Open(saves), Close(saves); }
  void Save(const std::string& saves, const std::vector<char>& d) {
    Open(saves);
    fs::remove(Real(Inner(saves)));
    Write(Inner(saves), d);
    Close(saves);
  }
  // A start: the leftovers, the runtime's move, the set (saves.cpp UseFlatSaves).
  SetResult Start(const std::string& saves) {
    CheckLeftovers(Real(saves), g_log);
    if (fs::exists(Real(Inner(saves)))) Close(saves);
    std::error_code ec;
    fs::remove_all(Real(saves + "/.mount"), ec);
    return KeepSet(Real(saves), g_log);
  }
};

int main(int argc, char** argv) {
  if (argc != 3 || fs::exists(argv[2])) return std::printf("savecut <Saves folder> <new work folder>\n"), 2;
  const std::string own = "/SvR2011/Saves", test = "/SvR2011/Saves_cut_test";
  const fs::path root = argv[2];
  fs::create_directories(root / "SvR2011");
  fs::copy(argv[1], root / "SvR2011/Saves", fs::copy_options::recursive);
  fs::copy(argv[1], root / "SvR2011/Saves_cut_test", fs::copy_options::recursive);
  const auto before = Tree(root / "SvR2011/Saves");
  const std::vector<char> good = Bytes(root / "SvR2011/Saves_cut_test/SaveData.dat");
  std::string why;
  Check(good.size() > 0x812DC && Whole(root / "SvR2011/Saves/SaveData.dat", "SaveData.dat", &why), "the save to begin with is whole " + why);

  {
    Card c{root};
    c.cut.Arm(test.c_str());
    Check(c.cut.armed(), "armed for Saves_cut_test");
    c.Start(test);
    bool ended = false;
    try {
      c.Load(test);
    } catch (Ended) {
      ended = true;
    }
    Check(!ended, "loading the save isn't cut");
    try {
      c.Save(test, Changed(good));
    } catch (Ended) {
      ended = true;
    }
    Check(ended, "the game's first write is cut");
    Check(Bytes(c.Real(Card::Inner(test))).size() == good.size() / 2, "half a file is left in .mount");
    Check(Bytes(c.Real(test + "/SaveData.dat")) == good, "the save itself is still the old one");
    Check(!c.cut.armed(), "no second cut in that run");
  }
  {
    Card c{root};  // (cut_done.txt is there: not armed, as NxSaveCutStart does)
    Check(fs::exists(root / "SvR2011/Saves_cut_test/cut_done.txt"), "cut_done.txt is written");
    const SetResult r = c.Start(test);
    Check(Whole(c.Real(test + "/SaveData.dat"), "SaveData.dat", &why) && Bytes(c.Real(test + "/SaveData.dat")) == good, "the next start has the whole save");
    Check(!r.damaged && !r.restored, "nothing reported as damaged");
    bool ended = false;
    try {
      c.Load(test), c.Save(test, Changed(good));
    } catch (Ended) {
      ended = true;
    }
    Check(!ended && Bytes(c.Real(test + "/SaveData.dat")) == Changed(good), "after that it saves as always");
  }
  Check(Tree(root / "SvR2011/Saves") == before, "Saves is byte for byte the same");

  // Armed, but the writes go to the player's own folder or to names like the test's: never cut.
  const std::string others[] = {own, "/SvR2011/Saves_cut_test2", "/SvR2011/Old/Saves_cut_test", "/SvR2011/Saves_cut_test/../Saves"};
  for (const std::string& o : others) {
    Card c{root};
    c.cut.Arm(test.c_str());
    fs::create_directories(c.Real(o));
    fs::copy_file(fs::path(argv[1]) / "SaveData.dat", c.Real(o + "/SaveData.dat"), fs::copy_options::overwrite_existing);
    bool ended = false;
    try {
      c.Load(o), c.Save(o, Changed(good)), c.Save(o, good);
    } catch (Ended) {
      ended = true;
    }
    Check(!ended && Bytes(c.Real(o + "/SaveData.dat")) == good, "never cut: " + o);
  }
  {
    nx_save_cut::SaveCut c;
    c.Arm(own.c_str());
    Check(!c.armed(), "Saves itself can't be armed");
    c.Arm(test.c_str());
    const std::string in = Card::Inner(test);
    c.Renamed(in.c_str()), c.Opened(5, in.c_str(), true), c.Closed(5), c.Opened(5, in.c_str(), true);
    Check(!c.CutHere(6, 500000), "another open file isn't cut");
    c.Opened(5, (own + "/SaveData.dat").c_str(), true);
    Check(!c.CutHere(5, 500000), "the same file number, reused for another file, isn't cut");
  }
  std::printf("%d failed\n", g_fail);
  return g_fail != 0;
}
