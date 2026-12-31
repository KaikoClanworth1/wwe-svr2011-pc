// The launcher's reading of rows= (launcher/mod_rows.h) against the game's (src/backstage_rows.h), on made-up mod folders.
// clang++ -std=c++20 -D_CRT_SECURE_NO_WARNINGS -DNOMINMAX tools/dev/test_mod_rows.cpp -o test_mod_rows.exe && test_mod_rows <empty folder>
#include "../../launcher/mod_rows.h"
#include "../../src/backstage_rows.h"

#include <cstdio>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  struct Case {
    const char *name, *manifest;
    std::vector<const char*> areas;
    int want;
    std::vector<const char*> hctp = {};  // (per area: its manifest's lines; a one-area mod has its own)
    int plays = 0;
  };
  const Case cases[] = {
      {"one", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nid=a\r\nhctp=30\r\n", {""}, 0, {}, 1},
      {"one_old", "type=backstage\r\nid=a\r\nrow=x\r\n", {""}, 0},
      {"one_zero", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=0\r\n", {""}, 0},
      {"one_last_counts", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\nhctp=0\n", {""}, 0},
      {"one_no_pac", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", {}, 1},
      {"one_minus", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=-3\r\n", {""}, 0},
      {"one_text", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=room\r\n", {""}, 0},
      {"old_no_needs", "type=backstage\r\nrow=r\r\nhctp=30\r\n", {""}, 0, {}, 0},
      {"old_216", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=2.1.6\r\n", {""}, 0, {}, 0},
      {"needs_210", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=2.10.0\r\n", {""}, 0, {}, 1},
      {"needs_23", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=2.3\r\n", {""}, 0, {}, 1},
      {"needs_3", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=3.0.0\r\n", {""}, 0, {}, 1},
      {"needs_229", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=2.2.9\r\n", {""}, 0, {}, 0},
      {"needs_word", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=new\r\n", {""}, 0, {}, 0},
      {"needs_no_room", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\n", {""}, 0, {}, 0},
      {"needs_twice", "type=backstage\r\nrow=r\r\nhctp=30\r\nneeds=2.3.0\r\nneeds=2.1.6\r\n", {""}, 0, {}, 0},
      {"no_type", "row=r\r\nhctp=30\r\nneeds=2.3.0\r\n", {""}, 0, {}, 0},
      {"type_arena", "type=arena\r\nrow=r\r\nhctp=30\r\nneeds=2.3.0\r\n", {""}, 0, {}, 0},
      {"rows_needs_on_top", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nrow=r\r\nrows=x\r\n", {"x"}, 0, {"type=backstage\r\nrow=r\r\nhctp=30\r\n"}, 0},
      {"no_row", "type=backstage\r\nhctp=30\r\nneeds=2.3.0\r\n", {""}, 0, {}, 0},
      {"row_blank", "type=backstage\r\nhctp=30\r\nneeds=2.3.0\r\nrow=  \r\n", {""}, 0, {}, 0},
      {"row_then_blank", "type=backstage\r\nhctp=30\r\nneeds=2.3.0\r\nrow=r\r\nrow=\r\n", {""}, 0, {}, 0},
      {"needs_letter", "type=backstage\r\nhctp=30\r\nneeds=2.3.0b\r\nrow=r\r\n", {""}, 0, {}, 1},
      {"type_twice", "type=backstage\r\nhctp=30\r\nneeds=2.3.0\r\nrow=r\r\ntype=arena\r\n", {""}, 0, {}, 0},
      {"hctp_200", "type=backstage\r\nhctp=200\r\nneeds=2.3.0\r\nrow=r\r\n", {""}, 0, {}, 1},
      // (an area named "-x": no arena.pac of its own; world= names the folder that has it)
      {"world_two", "rows=a,b\r\n", {"a", "-b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=a\r\n"}, 2},
      {"world_not_a_row", "rows=b,c\r\n", {"w", "-b", "-c"}, 0, {"", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=w\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=w\r\n"}, 2},
      {"world_missing", "rows=a,b\r\n", {"a", "-b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=gone\r\n"}, 1},
      {"world_none", "rows=a,b\r\n", {"a", "-b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n"}, 1},
      {"world_path", "rows=a,b\r\n", {"a", "-b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=../rows/a\r\n"}, 1},
      {"world_drive", "rows=a,b\r\n", {"a", "-b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=c:a\r\n"}, 1},
      {"world_dot", "rows=a,b\r\n", {"a", "b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=.\r\n"}, 1},
      {"world_spaces", "rows=a,b\r\n", {"a", "-b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=a  \r\n"}, 2},
      {"world_twice", "rows=a,b\r\n", {"a", "-b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=a\r\nworld=gone\r\n"}, 1},
      {"world_blank", "rows=a,b\r\n", {"a", "b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=gone\r\nworld=\r\n"}, 2},
      {"world_chain", "rows=a,b,c\r\n", {"a", "-b", "-c"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=a\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=b\r\n"}, 2},
      {"world_old", "rows=a,b\r\n", {"a", "-b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nhctp=31\r\nworld=a\r\n"}, 1},
      {"world_over_own", "rows=a,b\r\n", {"a", "b"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=gone\r\n"}, 1},
      {"world_one_alone", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=gone_too\r\n", {"-"}, 1, {}, 0},
      {"world_lead", "rows=a,b\r\n", {"a", "-b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=  a\r\n"}, 2},
      {"world_only_spaces", "rows=a,b\r\n", {"a", "b"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nworld=   \r\n"}, 2},
      {"layout_1", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=1\r\n", {""}, 0, {}, 1},
      {"layout_2", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=2\r\n", {""}, 4, {}, 0},
      {"layout_empty", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=\r\n", {""}, 0, {}, 1},
      {"layout_word", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=new\r\n", {""}, 0, {}, 1},
      {"layout_0", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=0\r\n", {""}, 0, {}, 1},
      {"layout_minus", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=-5\r\n", {""}, 0, {}, 1},
      {"layout_up_down", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=2\r\nlayout=1\r\n", {""}, 0, {}, 1},
      {"layout_down_up", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=1\r\nlayout=2\r\n", {""}, 4, {}, 0},
      {"layout_10", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout= 10\r\n", {""}, 4, {}, 0},
      {"layout_zeros", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=001\r\n", {""}, 0, {}, 1},
      {"layout_dot", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=1.9\r\n", {""}, 0, {}, 1},
      {"layout_2b", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=2b\r\n", {""}, 4, {}, 0},
      {"layout_rows", "layout=2\r\nrows=a\r\n", {"a"}, 4, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n"}, 0},
      {"layout_in_a_row", "rows=a\r\n", {"a"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\nlayout=2\r\n"}, 1},
      {"no_manifest", nullptr, {""}, 0},
      {"rows_all", "rows=x,y\r\n", {"x", "y"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=120\r\n"}, 2},
      {"rows_one_old", "rows=x,y\r\n", {"x", "y"}, 0, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n", "row=y\r\n"}, 1},
      {"rows_all_old", "hctp=30\r\nrows=x,y\r\n", {"x", "y"}, 0, {"row=x\r\n", "row=y\r\n"}, 0},
      {"rows_lacks_one", "rows=x,y\r\n", {"x"}, 2, {"type=backstage\r\nrow=r\r\nneeds=2.3.0\r\nhctp=30\r\n"}, 1},
      {"one_empty", "type=backstage\r\nid=a\r\n", {}, 1},
      {"two", "type=backstage\r\nid=a\r\nrows=x,y\r\n", {"x", "y"}, 0},
      {"two_lf", "type=backstage\nid=a\nrows= x , y \n", {"x", "y"}, 0},
      {"no_line_end", "type=backstage\nrows=x,y", {"x", "y"}, 0},
      {"twice", "rows=x,x,,y,\r\n", {"x", "y"}, 0},
      {"lacks_y", "rows=x,y\r\n", {"x"}, 2},
      {"outside", "rows=../x,a/b,c:d,.e\r\n", {"x"}, 3},
      {"outside_and_one", "rows=../x,y\r\n", {"y"}, 0},
      {"nothing", "rows=\r\n", {}, 3},
      {"nothing_but_root", "rows=\r\n", {""}, 3},
      {"first_line_counts", "rows=x\r\nrows=y\r\n", {"x"}, 0},
      {"other_key", "arrows=x\r\nid=a\r\n", {""}, 0},
  };
  int bad = 0;
  for (const Case& c : cases) {
    const fs::path d = fs::path(argv[1]) / c.name;
    fs::create_directories(d);
    if (c.manifest) std::ofstream(d / "manifest.txt", std::ios::binary) << c.manifest;
    for (size_t k = 0; k < c.areas.size(); ++k) {
      const char* a = c.areas[k];
      const bool bare = *a == '-';
      a += bare;
      const fs::path at = *a ? d / "rows" / a : d;
      fs::create_directories(at);
      if (!bare) std::ofstream(at / "arena.pac") << "x";
      if (k < c.hctp.size()) std::ofstream(at / "manifest.txt", std::ios::binary) << c.hctp[k];
    }
    WCHAR missing[128];
    const int got = mod_rows_missing(d.c_str(), missing, 128);
    std::vector<std::string> names;
    int game = 0;
    const auto here = [](const fs::path& p) { return !p.empty() && fs::exists(p / "arena.pac"); };
    if (!svr2011::BackstageRowNames(d, &names)) game = !here(svr2011::BackstageDataDir(d));
    else if (names.empty()) game = 3;
    for (const auto& n : names)
      if (!here(svr2011::BackstageDataDir(d / "rows" / n))) game = 2;
    if (svr2011::BackstageLayout(d) > svr2011::kBackstageLayout) game = 4;
    const int plays = mod_rows_playing(d.c_str()), game_plays = int(svr2011::BackstageRowsOf(d).size());
    const bool ok = got == c.want && game == c.want && plays == c.plays && game_plays == c.plays && (backstage_folder_is_mod(d.c_str()) != 0) == (c.manifest != nullptr);
    bad += !ok;
    std::printf("%-18s launcher %d, game %d, wanted %d; plays %d / %d, wanted %d %ls %s\n", c.name, got, game, c.want, plays, game_plays, c.plays, missing, ok ? "ok" : "WRONG");
  }
  std::printf("%d wrong\n", bad);
  return bad != 0;
}
