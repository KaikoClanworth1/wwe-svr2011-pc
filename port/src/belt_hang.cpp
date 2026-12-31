// The belt over the ring in a title ladder match, in a title mod's own shape.
//
// The game hangs bgEtc.pac's STGL/<title> (sub_822B2DA8), another file than the entrances' belt a title mod brings
// (evtobj.pac SOBJ 20xx): the ring showed the game's belt. Here each title whose SOBJ belt isn't the game's any more -
// read from the merged evtobj.pac, so whichever mod won there - gets a hanging one made from it (svrfmt/belt_hang.h),
// and each new title with an own belt too. They go into a small pac of ours, Mods\SuperstarOverlay\hangbelts.pac, group
// STGL, entry 1000 + title, mounted with the superstar mods' files; the hook on the number the game asks
// (weapons_page.cpp, sub_828B9558 at lr 822B30A4) names it. bgEtc.pac isn't copied and nothing is added to the mods:
// older belt mods hang in their own shape without being saved again. Made again only when what it is made from changed.
// Only a picture: the match gets the title's number and rope as ever. Anything not as expected: the game's belt, a line
// in the log. SVR2011_TEST_HANG_BELTS=0: off.
#include "belt_hang.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <rex/filesystem.h>
#include <rex/logging.h>

#include "../modmaker/svrfmt/belt_hang.h"
#include "move_packs.h"
#include "no_mods.h"
#include "superstar_mods.h"
#include "title_new.h"

namespace svr2011 {
namespace {

namespace fs = std::filesystem;
constexpr int kFileBase = 1000, kFirstNewTitle = 32;
constexpr const char* kPacName = "hangbelts.pac";
std::map<int, int> g_files;  // title -> its number in STGL (set at start, then only read)

// The entries of one group of a pac, found by its table.
class PacGroup {
 public:
  PacGroup(const fs::path& pac, const std::string& group) : in_(pac, std::ios::binary) {
    std::error_code ec;
    const uint64_t size = fs::file_size(pac, ec);
    svrfmt::Bytes head(0x4000);
    std::vector<svrfmt::EpacRow> rows;
    if (ec || !in_ || !in_.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size())) ||
        !svrfmt::EpacTable(head, size, rows))
      return;
    header_.assign(head.begin(), head.begin() + 0x800);
    for (const auto& r : rows)
      if (r.group == group) rows_.emplace(r.name, r);
  }
  bool Read(const std::string& name, svrfmt::Bytes& out) {
    const auto r = rows_.find(name);
    if (r == rows_.end()) return false;
    out.resize(r->second.size);
    in_.clear();
    in_.seekg(std::streamoff(r->second.offset));
    return bool(in_.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size())));
  }
  const svrfmt::Bytes& header() const { return header_; }

 private:
  std::ifstream in_;
  std::map<std::string, svrfmt::EpacRow> rows_;
  svrfmt::Bytes header_;
};

std::string FileStamp(const fs::path& p) {
  std::error_code ec;
  const auto size = fs::file_size(p, ec);
  if (ec) return "none";
  return std::to_string((unsigned long long)size) + "|" +
         std::to_string((long long)fs::last_write_time(p, ec).time_since_epoch().count());
}

// The two forms of one belt are the same, whatever the merge packed or padded.
bool SameBelt(const svrfmt::Bytes& a, const svrfmt::Bytes& b) {
  std::vector<svrfmt::PachEntry> x, y;
  if (!svrfmt::PachRead(svrfmt::BeltUnpacked(a), x) || !svrfmt::PachRead(svrfmt::BeltUnpacked(b), y)) return a == b;
  if (x.size() != y.size()) return false;
  for (size_t i = 0; i < x.size(); ++i)
    if (x[i].id != y[i].id || (x[i].data != y[i].data && svrfmt::BeltUnpacked(x[i].data) != svrfmt::BeltUnpacked(y[i].data)))
      return false;
  return true;
}

void Load(const fs::path& game) {
  std::error_code ec;
  const fs::path stock_props = game / "pac" / "evt" / "evtobj.pac", stock_belts = game / "pac" / "bg" / "bgEtc.pac";
  // (the merged copy only while the game reads the overlay: PacListFolder)
  const fs::path props = game / "Mods" / "PacOverlay" / "evt" / "evtobj.pac";
  if (PacListFolder().empty() || !fs::exists(props, ec)) return;  // (no mod changes a belt)
  struct Want {
    int title, like;
    uint32_t belt;  // its SOBJ id
  };
  std::vector<Want> want;
  for (int t = 0; t < 14; ++t) want.push_back({t, t, svrfmt::kBeltHangModel[t]});
  for (int n = kFirstNewTitle; n < kFirstNewTitle + NewTitleCount(); ++n) {
    const int like = NewTitleBeltOf(n);
    if (like < 0 || like > 13) continue;
    if (const uint32_t own = NewTitleOwnBelt(n, svrfmt::kBeltHangModel[like])) want.push_back({n, like, own});
  }
  const fs::path dir = game / "Mods" / "SuperstarOverlay", out = dir / kPacName, note = dir / "hangbelts.txt";
  std::string stamp = std::to_string(svrfmt::kBeltHangRule) + " " + FileStamp(props) + " " + FileStamp(stock_props) + " " + FileStamp(stock_belts);
  for (const Want& w : want)
    if (w.title >= kFirstNewTitle) stamp += " " + std::to_string(w.title) + ":" + std::to_string(w.like) + ":" + std::to_string(w.belt);
  // (hangbelts.txt: the stamp, then the titles in the pac)
  std::vector<int> made;
  bool fresh = false;
  {
    std::ifstream in(note);
    std::string line;
    if (std::getline(in, line) && line == stamp) {
      for (int t; in >> t;) made.push_back(t);
      fresh = made.empty() || fs::exists(out, ec);
    }
  }
  if (!fresh) {
    made.clear();
    PacGroup now(props, "SOBJ"), was(stock_props, "SOBJ"), hang(stock_belts, "STGL");
    svrfmt::Epac e;
    e.header = hang.header();
    svrfmt::EpacGroup g;
    g.type = "STGL";
    for (const Want& w : want) {
      const std::string id = std::to_string(w.belt);
      svrfmt::Bytes belt, own, stock, made_one;
      if (!now.Read(id, belt)) {
        if (w.title >= kFirstNewTitle) REXLOG_WARN("[svr2011] hanging belts: title {}: no SOBJ {} - it hangs the game's belt", w.title, id);
        continue;
      }
      if (w.title < kFirstNewTitle && was.Read(id, own) && SameBelt(belt, own)) continue;  // (the game's)
      const char* fault = hang.Read(fmt::format("{:04}", w.like), stock) ? svrfmt::BeltHang(stock, belt, made_one)
                                                                         : "the game's file has no such belt";
      if (fault) {
        REXLOG_WARN("[svr2011] hanging belts: title {} (SOBJ {}): {} - it hangs the game's belt", w.title, id, fault);
        continue;
      }
      REXLOG_INFO("[svr2011] hanging belts: title {} hangs its own belt, from SOBJ {} ({} bytes)", w.title, id, made_one.size());
      svrfmt::EpacEntry en;
      en.name = std::to_string(kFileBase + w.title);
      en.data = std::move(made_one);
      g.entries.push_back(std::move(en));
      made.push_back(w.title);
    }
    fs::create_directories(dir, ec);
    fs::remove(note, ec);
    if (!made.empty()) {
      const uint32_t toc = 12 + 12 * uint32_t(g.entries.size());  // (header +4: the directory's size)
      e.groups.push_back(std::move(g));
      svrfmt::Bytes o = svrfmt::EpacWrite(e);
      svrfmt::PutLe32(&o[4], toc);
      if (e.header.size() != 0x800 || !svrfmt::WriteFile(out.string(), o)) {
        REXLOG_WARN("[svr2011] hanging belts: can't write {} - the game's belts hang", out.string());
        return;
      }
    } else {
      fs::remove(out, ec);
    }
    std::ofstream f(note, std::ios::trunc);
    f << stamp << "\n";
    for (int t : made) f << t << " ";
  }
  if (made.empty()) return;
  for (int t : made) g_files[t] = kFileBase + t;
  AddOverlayMount(kPacName);
  REXLOG_INFO("[svr2011] hanging belts: {} title(s) hang a mod's belt{}", made.size(), fresh ? "" : " (made now)");
}

}  // namespace

void InstallHangingBelts() {
  const char* off = std::getenv("SVR2011_TEST_HANG_BELTS");
  if (NoMods() || (off && *off == '0')) return;
  Load(rex::filesystem::GetExecutableFolder());
}

int HangingBeltFile(int title) {
  const auto f = g_files.find(title);
  return f == g_files.end() ? -1 : f->second;
}

}  // namespace svr2011
