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

constexpr int kFormat = 9;  // (part of each built look's stamp: a change of the builder rebuilds them; 2: per-part colours; 3: clothes refused; 4: clothes with the body fit; 5: clothes bend with the skin; 6: pushed out, not in; 7: normals turned vertex by vertex; 8: clothes maps by UVs; 9: 1 cm margin)

using Colour = std::array<uint8_t, 3>;

struct Part {
  uint32_t category = 0, record = 0;  // edit.pac MENU category (edNN.pac) and record index
  std::vector<Colour> colours;        // one per colour band (empty: the look's colour=, else the texture's own)
};

// One line of looks.txt:
//   superstar=101 attire=1 part=10:9[@6e4623,ffffff] [part=...] [colour=110,70,35 ...] [nudge=dx,dy,dz,scale]
// (a part's @colours: one per colour band, RRGGBB - a Created Superstar's own; colour=: for parts without @; nudge: on
// top of the automatic head fit, in model units - 1 = 10 cm, -Y up, -Z front - and a size)
struct Look {
  int line_no = 0;
  std::string line;  // as written (trimmed)
  uint32_t superstar = 0, attire = 1;
  std::vector<Part> parts;
  std::vector<Colour> colours;
  float nudge[4] = {0, 0, 0, 1};
};

// The looks of the file; a line that can't be read is left out with one log line.
std::vector<Look> ReadLooks(const std::filesystem::path& file);

// A look as its line (for SaveLook).
std::string FormatLook(const Look& l);

// The file with the line for (superstar, attire) replaced by `line`, or taken out when it is empty; the other lines
// (comments too) as they were. false: the file couldn't be written.
bool SaveLook(const std::filesystem::path& file, uint32_t superstar, uint32_t attire, const std::string& line);

// The look's own name: "<superstar>_a<attire>_<8 hex of the line>".
std::string LookId(const Look& l);

// The pacs a look is built from (for the stamp): edit.pac, the parts' edNN.pac, ed04.pac (the CAW template head).
std::vector<std::filesystem::path> LookSources(const std::filesystem::path& pac_dir, const Look& l);

// A Create-a-Superstar part can go on a stock model: its record has a model (not a texture layer: face paint,
// moustaches, masks...). false + why (short, for the page).
bool PartUsable(const std::filesystem::path& pac_dir, uint32_t category, uint32_t record, std::string& why);

// The editor's name of a part category ("HAIR", "CHIN BEARD"...; "" for one not known).
const char* CategoryName(uint32_t category);
// A usable part's note for the page ("" when none): clothes go on over the stock superstar's own gear, no sway.
const char* PartNote(uint32_t category);
// The note for one record: PartNote's, or "MOSTLY PAINTED ON - LITTLE OF IT SHOWS" for clothes whose model is
// mostly on clear texels (the rest is painted on the CAW's skin and can't move).
std::string PartNoteFor(const std::filesystem::path& pac_dir, uint32_t category, uint32_t record);

// The attire's EMD entry (unpacked PACH) with the look's parts added to its 0x2710 model (made when the attire has
// none), their textures tinted into the pac's texture bundle (DXT5 / DXT1, at most 512 px). false + why: a part
// or record that isn't there or can't be read - nothing built.
bool BuildLook(const std::filesystem::path& pac_dir, const svrfmt::Bytes& emd, const Look& l, svrfmt::Bytes& out,
               std::string& why);

}  // namespace svr2011::stock_looks
