// The installed DLC packages' catalog.dlc files the port writes (dlc_catalog.h).
#include "dlc_catalog.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <string_view>

namespace svr2011::dlc_catalog {
namespace {

namespace fs = std::filesystem;

constexpr const char* kTemp = ".svrtmp";
constexpr const char* kUnlocks = ".unlocks";
constexpr uint64_t kHeaderSize = 332;  // (the content header the SDK keeps for an installed package)
constexpr uint16_t kUnlockType = 5;

std::string Name(const fs::path& p) { return p.filename().string(); }

std::vector<uint8_t> Read(const fs::path& p) {
  std::error_code ec;
  const uint64_t size = fs::file_size(p, ec);
  if (ec || size > (1u << 20)) return {};
  std::ifstream in(p, std::ios::binary);
  std::vector<uint8_t> d(static_cast<size_t>(size));
  if (!in.read(reinterpret_cast<char*>(d.data()), std::streamsize(d.size()))) return {};
  return d;
}

bool GoodBytes(const std::vector<uint8_t>& d) {
  if (d.size() < 0x18 || std::string_view(reinterpret_cast<const char*>(d.data()), 4) != "DLCC") return false;
  const uint32_t header = uint32_t(d[6] | d[7] << 8), count = uint32_t(d[12] | d[13] << 8);
  return header >= 0x18 && count >= 1 && header + uint64_t(count) * 0x40 <= d.size();
}

fs::path Plus(const fs::path& p, const char* extra) {
  fs::path q = p;
  q += extra;
  return q;
}

struct CatalogItem {
  uint16_t type;
  uint32_t value, variant;
  const char* name;
};
// (the same items as the game's own "Vol01" package: with it the whole roster is unlocked - UNLOCK_EVERYTHING /
// UNLOCK_ATTIRBUTE, the game's spelling - plus Bret Hart and his costumes; Online Axxess is owned anyway)
constexpr CatalogItem kFanItems[] = {
    {6, 5, 0, "ONLINE_AXXESS"},       {8, 0, 0, "FAN_AXXESS"},     {5, 0, 0, "UNLOCK_EVERYTHING"},
    {5, 1, 0, "UNLOCK_ATTIRBUTE"},    {1, 177, 0, "CH_177"},       {2, 103, 1, "COSTUME_103_1"},
    {2, 123, 3, "COSTUME_123_3"},     {1, 50, 0, "CH_50"},         {2, 164, 1, "COSTUME_164_1"},
};

// The port's Fan Axxess catalog and its content header.
std::vector<uint8_t> FanCatalog() {
  constexpr uint32_t n = uint32_t(std::size(kFanItems));
  std::vector<uint8_t> cat(0x18 + 0x40 * n, 0);
  std::memcpy(cat.data(), "DLCC", 4);
  cat[4] = 2;     // version
  cat[6] = 0x18;  // header size
  cat[8] = 1;     // (the package's number: the bit a save keeps for it)
  cat[12] = uint8_t(n);
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* e = cat.data() + 0x18 + 0x40 * i;
    const CatalogItem& it = kFanItems[i];
    e[0] = 0x40, e[2] = uint8_t(i + 1), e[4] = uint8_t(it.type), e[6] = 1, e[8] = uint8_t(i), e[10] = uint8_t(i);
    for (int k = 0; k < 4; ++k) e[16 + k] = uint8_t(it.value >> (8 * k)), e[20 + k] = uint8_t(it.variant >> (8 * k));
    std::memcpy(e + 0x20, it.name, std::strlen(it.name));
  }
  return cat;
}
// (as the SDK keeps an installed package's: device 1, type 2, UTF-16BE display name at 8, file name at 264,
// title id at 320)
std::vector<uint8_t> FanHeader(uint32_t title_id) {
  std::vector<uint8_t> head(kHeaderSize, 0);
  head[3] = 1, head[7] = 2;
  const char* title = "Fan Axxess (PC)";
  for (size_t i = 0; title[i]; ++i) head[8 + 2 * i + 1] = uint8_t(title[i]);
  std::memcpy(head.data() + 264, kFanPackage, sizeof(kFanPackage) - 1);
  for (int i = 0; i < 4; ++i) head[320 + i] = uint8_t(title_id >> (24 - 8 * i));
  head[324] = 0xFE, head[325] = 0x7F, head[328] = 0x3F;
  return head;
}

}  // namespace

bool Good(const fs::path& catalog) { return GoodBytes(Read(catalog)); }

bool WriteWhole(const fs::path& file, const std::vector<uint8_t>& data) {
  std::error_code ec;
  const fs::path tmp = Plus(file, kTemp);
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    out.flush();
    if (!out) {
      out.close();
      fs::remove(tmp, ec);
      return false;
    }
  }
  fs::rename(tmp, file, ec);  // (replaces the old file in one step)
  if (ec) fs::remove(tmp, ec);
  return !ec;
}

bool HasItemType(const fs::path& catalog, uint16_t type) {
  const std::vector<uint8_t> d = Read(catalog);
  if (!GoodBytes(d)) return false;
  const uint32_t header = uint32_t(d[6] | d[7] << 8), count = uint32_t(d[12] | d[13] << 8);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* e = d.data() + header + i * 0x40;
    if (uint16_t(e[4] | e[5] << 8) == type) return true;
  }
  return false;
}

int Repair(const fs::path& title_root, uint32_t title_id, const Log& log) {
  std::error_code ec;
  int repaired = 0;
  const fs::path installed = title_root / "00000002";
  const fs::path our_header = title_root / "Headers" / "00000002" / (std::string(kFanPackage) + ".header");
  std::vector<fs::path> packages;
  for (auto it = fs::directory_iterator(installed, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    if (it->is_directory(ec)) packages.push_back(it->path());
  for (const auto& pkg : packages) {
    const fs::path info = pkg / "info", cat = info / "catalog.dlc", full = Plus(cat, kUnlocks);
    const bool ours = Name(pkg) == kFanPackage;
    // a write the game was ended in: its temporary file goes (the catalog itself was never touched)
    std::vector<fs::path> temps;
    for (auto it = fs::directory_iterator(info, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
      if (Name(it->path()).size() > std::strlen(kTemp) &&
          Name(it->path()).compare(Name(it->path()).size() - std::strlen(kTemp), std::string::npos, kTemp) == 0)
        temps.push_back(it->path());
    ec.clear();
    for (const auto& t : temps) {
      fs::remove(t, ec);
      log(0, "DLC " + Name(pkg) + ": " + Name(t) + " left by a write that was cut short - removed");
    }
    const bool cat_good = Good(cat), full_there = fs::exists(full, ec), full_good = full_there && Good(full);
    if (cat_good) {
      if (full_there && !full_good) {
        fs::remove(full, ec);
        if (ours && WriteWhole(full, FanCatalog())) {  // (ours is known: its whole catalog made anew)
          ++repaired;
          log(1, "DLC " + Name(pkg) + ": its catalog.dlc.unlocks wasn't whole - made anew");
        } else {
          fs::remove(full, ec);
          log(1, "DLC " + Name(pkg) + ": its catalog.dlc.unlocks isn't whole - removed (the catalog itself is)");
        }
      }
      continue;
    }
    const bool cat_there = fs::exists(cat, ec);
    if (full_good) {
      fs::rename(full, cat, ec);
      if (!ec) {
        ++repaired;
        log(1, "DLC " + Name(pkg) + ": catalog.dlc " + (cat_there ? "wasn't whole" : "was gone") +
                   " - its whole copy (catalog.dlc.unlocks) put back");
        continue;
      }
      log(2, "DLC " + Name(pkg) + ": catalog.dlc isn't whole and its copy couldn't be put back (" + ec.message() + ")");
      continue;
    }
    if (ours) {  // (the unlock option takes the keys out again if it is off)
      fs::remove(full, ec);
      const bool made = WriteWhole(cat, FanCatalog());
      repaired += made;
      log(made ? 1 : 2, std::string("DLC ") + kFanPackage + ": the port's Fan Axxess catalog " +
                            (cat_there ? "wasn't whole" : "was gone") + " and had no whole copy - " +
                            (made ? "made anew" : "couldn't be made anew"));
      continue;
    }
    log(2, "DLC " + Name(pkg) + ": catalog.dlc " + (cat_there ? "isn't whole" : "is gone") +
               " and there is no whole copy - the player's package is left as it is (saves made with it won't load)");
  }
  if (fs::remove(Plus(our_header, kTemp), ec))
    log(0, std::string("DLC ") + kFanPackage + ": a header write that was cut short - its temporary file removed");
  if (fs::is_directory(installed / kFanPackage, ec) &&
      (!fs::exists(our_header, ec) || fs::file_size(our_header, ec) != kHeaderSize)) {
    fs::create_directories(our_header.parent_path(), ec);
    const bool made = WriteWhole(our_header, FanHeader(title_id));
    repaired += made;
    log(made ? 1 : 2, std::string("DLC ") + kFanPackage + ": the port's Fan Axxess header was gone or not whole - " +
                          (made ? "made anew" : "couldn't be made anew"));
  }
  return repaired;
}

void GrantFanAxxess(const fs::path& title_root, uint32_t title_id, const Log& log) {
  std::error_code ec;
  const fs::path installed = title_root / "00000002";
  const fs::path ours = installed / kFanPackage;
  const fs::path header = title_root / "Headers" / "00000002" / (std::string(kFanPackage) + ".header");
  for (auto it = fs::directory_iterator(installed, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (Name(it->path()) == kFanPackage) continue;
    if (HasItemType(it->path() / "info" / "catalog.dlc", 8)) return;  // (the player's own)
  }
  ec.clear();
  if (fs::exists(ours / "info" / "catalog.dlc", ec) && fs::exists(header, ec)) return;

  const std::vector<uint8_t> cat = FanCatalog(), head = FanHeader(title_id);
  fs::create_directories(ours / "info", ec);
  fs::create_directories(header.parent_path(), ec);
  // (the catalog first: a header without its catalog isn't a package, a catalog without its header is made again)
  if (!WriteWhole(ours / "info" / "catalog.dlc", cat) || !WriteWhole(header, head)) {
    log(2, "DLC: Fan Axxess couldn't be written");
    return;
  }
  log(0, "DLC: Fan Axxess granted (everything unlocked, Bret Hart; no installed package had it)");
}

void ApplyUnlockChoice(const fs::path& installed, bool all, const Log& log) {
  std::error_code ec;
  std::vector<fs::path> packages;
  for (auto it = fs::directory_iterator(installed, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    packages.push_back(it->path());
  for (const auto& pkg : packages) {
    const fs::path cat = pkg / "info" / "catalog.dlc", full = Plus(cat, kUnlocks);
    if (all) {
      if (!fs::exists(full, ec) || !Good(full)) continue;
      fs::rename(full, cat, ec);  // (replaces the catalog in one step)
      if (!ec) log(0, "DLC " + Name(pkg) + ": unlock keys back (everything unlocked)");
      continue;
    }
    const std::vector<uint8_t> d = Read(cat);
    if (!GoodBytes(d)) continue;  // (Repair has had its go)
    const uint32_t header = uint32_t(d[6] | d[7] << 8);
    const uint32_t count = uint32_t(d[12] | d[13] << 8), files = uint32_t(d[14] | d[15] << 8);
    auto type = [&](uint32_t i) { const uint8_t* e = d.data() + header + i * 0x40; return uint16_t(e[4] | e[5] << 8); };
    uint32_t keys = 0;
    for (uint32_t i = 0; i < count; ++i) keys += type(i) == kUnlockType;
    if (!keys) continue;  // (taken out before)
    if (files) {  // (only Fan Axxess has the keys, and it has no files)
      log(1, "DLC " + Name(pkg) + ": unlock keys kept (a package with files)");
      continue;
    }
    // the same catalog without those entries, the rest renumbered
    std::vector<uint8_t> out(d.begin(), d.begin() + header);
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; ++i) {
      if (type(i) == kUnlockType) continue;
      const uint8_t* e = d.data() + header + i * 0x40;
      out.insert(out.end(), e, e + 0x40);
      uint8_t* o = out.data() + out.size() - 0x40;
      o[2] = uint8_t(n + 1), o[3] = uint8_t((n + 1) >> 8);
      o[8] = o[10] = uint8_t(n), o[9] = o[11] = uint8_t(n >> 8);
      ++n;
    }
    out.insert(out.end(), d.begin() + header + count * 0x40, d.end());
    out[12] = uint8_t(n), out[13] = uint8_t(n >> 8);
    // the whole catalog kept first (a catalog with keys is the whole one), then the catalog replaced: a run cut
    // between the two leaves the whole catalog in place, and the next start takes the keys out again
    if (!WriteWhole(full, d) || !WriteWhole(cat, out)) {
      log(1, "DLC " + Name(pkg) + ": unlock keys couldn't be taken out (a file couldn't be written)");
      continue;
    }
    log(0, "DLC " + Name(pkg) + ": " + std::to_string(keys) + " unlock keys taken out (unlock_everything off)");
  }
}

}  // namespace svr2011::dlc_catalog
