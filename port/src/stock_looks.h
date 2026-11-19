// WWE SmackDown vs. Raw 2011 - stock looks (suggestion 0df1ea): Create-a-Superstar parts (hair, beards, ...) on a
// stock superstar's attire, from the player's own side file Mods\StockLooks\looks.txt (saves untouched).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "../modmaker/svrfmt/bytes.h"

namespace svr2011::stock_looks {

constexpr int kFormat = 1;  // (part of each built look's stamp: a change of the builder rebuilds them)

struct Part {
  uint32_t category = 0, record = 0;  // edit.pac MENU category (edNN.pac) and record index
};

// One line of looks.txt:
//   superstar=101 attire=1 part=10:9 [part=...] [colour=110,70,35 [colour=...]] [nudge=dx,dy,dz,scale]
// (colour: one per colour band of the parts' records, the last one for the rest; nudge: on top of the automatic head
// fit, in model units - 1 = 10 cm, -Y up, -Z front)
struct Look {
  int line_no = 0;
  std::string line;  // as written (trimmed)
  uint32_t superstar = 0, attire = 1;
  std::vector<Part> parts;
  std::vector<std::array<uint8_t, 3>> colours;
  float nudge[4] = {0, 0, 0, 1};
};

// The looks of the file; a line that can't be read is left out with one log line.
std::vector<Look> ReadLooks(const std::filesystem::path& file);

// The look's own name: "<superstar>_a<attire>_<8 hex of the line>".
std::string LookId(const Look& l);

// The pacs a look is built from (for the stamp): edit.pac, the parts' edNN.pac, ed04.pac (the CAW template head).
std::vector<std::filesystem::path> LookSources(const std::filesystem::path& pac_dir, const Look& l);

// The attire's EMD entry (unpacked PACH) with the look's parts added to its 0x2710 model (made when the attire has
// none), their textures tinted into the pac's texture bundle (DXT5 / DXT1, at most 512 px). false + why: a part
// or record that isn't there or can't be read - nothing built.
bool BuildLook(const std::filesystem::path& pac_dir, const svrfmt::Bytes& emd, const Look& l, svrfmt::Bytes& out,
               std::string& why);

}  // namespace svr2011::stock_looks
