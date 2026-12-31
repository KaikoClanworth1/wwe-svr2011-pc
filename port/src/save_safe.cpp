// Saves that survive the game being ended while it saves (save_safe.h).
#include "save_safe.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace svr2011::save_safe {
namespace {

namespace fs = std::filesystem;

// SaveData.dat: its checksum (+0x18, big-endian) is the byte sum of 0x1C..0x812DC (sub_827235D8).
constexpr uint64_t kSaveSize = 4240352;
constexpr size_t kSaveSum = 0x18, kSaveFrom = 0x1C, kSaveTo = 0x812DC;
// A Created Superstar: its checksum stored three times (+12, +0x148FC8, +0x148DBC; sub_828CBE28), the last two
// near the end of the file - a file cut short, or written only in part, doesn't have the three alike.
constexpr uint64_t kCasSize = 1347532;
constexpr size_t kCasSums[3] = {12, 0x148FC8, 0x148DBC};
// The Paint Tool: 20 slots, each with its own checksum, and their total at the end (sub_827B3118 / sub_827B35C8).
constexpr uint32_t kPtMagic = 0x02A78E9A;
constexpr size_t kPtSlots = 20, kPtSlot = 0x604CC, kPtSize = 8 + kPtSlots * kPtSlot + 4;
constexpr size_t kPtCanvas = 52, kPtTga = 0x40034, kPtDds = 0x50448, kPtStamp = 0x604C8, kPtSum = 0x604D0;

// The port's own files that belong to the save set.
const char* const kSetFolders[] = {".universe", ".mods", ".logos", ".paint"};
constexpr const char* kTemp = ".svrtmp";
// (a set the game accepts must never fail the record check: if one ever does, set this false - it then logs only)
constexpr bool kRestoreOnDiffer = true;

enum class Kind { kSave, kCas, kPt, kOther };

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool EndsWith(const std::string& s, const std::string& end) {
  return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

Kind KindOf(const std::string& name) {
  const std::string n = Lower(name);
  if (n == "savedata.dat") return Kind::kSave;
  if (EndsWith(n, "createsuperstar.cas")) return Kind::kCas;
  if (EndsWith(n, "painttool.pt")) return Kind::kPt;
  return Kind::kOther;
}

std::string Utf8(const fs::path& p) {
  const auto s = p.generic_u8string();
  return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

fs::path FromUtf8(const std::string& s) {
  return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

bool ReadAll(const fs::path& p, std::vector<uint8_t>& out, uint64_t limit) {
  std::error_code ec;
  const uint64_t size = fs::file_size(p, ec);
  if (ec || size > limit) return false;
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out.resize(size_t(size));
  in.read(reinterpret_cast<char*>(out.data()), std::streamsize(size));
  return bool(in) || size == 0;
}

// The game's slot checksum: every field of the slot, added as the type the game reads it as (signed bytes at
// +20..27) - as the launcher's pt_slot_sum.
uint32_t PtSlotSum(const uint8_t* f, size_t k) {
  const uint8_t *b = f + k * kPtSlot, *t = b + kPtTga, *d = b + kPtDds, *e = b + kPtStamp;
  static const int words[] = {8, 12, 16, 28, 32, 36, 40, 44, 48};
  static const int tb[] = {0, 1, 2, 7, 16, 17}, th[] = {3, 5, 8, 10, 12, 14, 18};
  uint32_t s = 0;
  for (int i = 20; i < 28; ++i) s += uint32_t(int32_t(int8_t(b[i])));
  for (int w : words) s += Be32(b + w);
  for (int i = 0; i < 256 * 256; ++i) s += Be32(b + kPtCanvas + 4 * i);
  for (int i : tb) s += t[i];
  for (int i : th) s += Be16(t + i);
  for (int i = 0; i < 256; ++i) s += Be32(t + 20 + 4 * i);
  for (int i = 0; i < 256 * 256; ++i) s += t[0x414 + i];
  for (int i = 0; i < 32; ++i) s += Be32(d + 4 * i);
  for (int j = 0; j < 2048; ++j) {
    const uint8_t* q = d + 128 + 32 * j;
    s += Be16(q) + Be16(q + 2) + Be32(q + 4) + Be16(q + 8) + Be16(q + 10) + Be32(q + 12) + Be16(q + 16) +
         Be16(q + 18) + Be32(q + 20) + Be16(q + 24) + Be16(q + 26) + Be32(q + 28);
  }
  s += Be16(e);
  for (int i = 2; i < 8; ++i) s += e[i];
  return s;
}

std::string Stamp() {
  const std::time_t now = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &now);
#else
  localtime_r(&now, &tm);
#endif
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H-%M-%S", &tm);
  return buf;
}

// A new folder in <saves>\.aside: "<date time> <what>" (a number added if that's taken).
fs::path AsideFolder(const fs::path& saves, const std::string& what) {
  const fs::path base = saves / ".aside";
  std::error_code ec;
  fs::create_directories(base, ec);
  const std::string name = Stamp() + " " + what;
  fs::path p = base / FromUtf8(name);
  for (int i = 2; fs::exists(p, ec); ++i) p = base / FromUtf8(name + " " + std::to_string(i));
  return p;
}

struct Entry {
  uint64_t size = 0;
  int64_t mtime = 0;
};
using Set = std::map<std::string, Entry>;  // by the path from the Saves folder ('/' separators)

int64_t MTime(const fs::path& p) {
  std::error_code ec;
  const auto t = fs::last_write_time(p, ec);
  return ec ? 0 : int64_t(t.time_since_epoch().count());
}

void Add(Set& set, const fs::path& saves, const fs::path& file) {
  std::error_code ec;
  Entry e;
  e.size = fs::file_size(file, ec);
  if (ec) return;
  e.mtime = MTime(file);
  set[Utf8(file.lexically_relative(saves))] = e;
}

// The save set as it is in `saves` now.
Set ListSet(const fs::path& saves) {
  Set set;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(saves, ec)) {
    const std::string name = Utf8(e.path().filename());
    if (name.empty() || name[0] == '.' || !e.is_regular_file(ec) || KindOf(name) == Kind::kOther) continue;
    Add(set, saves, e.path());
    for (const char* extra : {".header", ".png", ".file"}) {
      const fs::path info = saves / ".info" / FromUtf8(name + extra);
      if (fs::is_regular_file(info, ec)) Add(set, saves, info);
    }
  }
  for (const char* folder : kSetFolders) {
    const fs::path dir = saves / folder;
    if (!fs::is_directory(dir, ec)) continue;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
      if (!it->is_regular_file(ec) || EndsWith(Utf8(it->path().filename()), kTemp)) continue;
      Add(set, saves, it->path());
    }
  }
  return set;
}

bool Same(const Set& set, const std::string& rel, const Entry& e) {
  const auto it = set.find(rel);
  return it != set.end() && it->second.size == e.size && it->second.mtime == e.mtime;
}

constexpr const char* kManifestHead = "svr2011 save set 1";

bool ReadManifest(const fs::path& file, Set& set) {
  std::ifstream in(file, std::ios::binary);
  std::string line;
  if (!in || !std::getline(in, line) || line != kManifestHead) return false;
  while (std::getline(in, line)) {
    if (line == "end") return true;
    std::istringstream s(line);
    Entry e;
    std::string rel;
    if (!(s >> e.size >> e.mtime) || s.get() != '\t' || !std::getline(s, rel) || rel.empty()) return false;
    set[rel] = e;
  }
  return false;  // (cut short)
}

bool WriteManifest(const fs::path& file, const Set& set) {
  const fs::path tmp = file.parent_path() / (Utf8(file.filename()) + kTemp);
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << kManifestHead << '\n';
    for (const auto& [rel, e] : set) out << e.size << ' ' << e.mtime << '\t' << rel << '\n';
    out << "end\n";
    out.flush();
    if (!out) return false;
  }
  std::error_code ec;
  fs::rename(tmp, file, ec);
  return !ec;
}

// A copy that keeps the source's time; made beside the target, then put in its place (a copy cut short never
// stands as the file).
bool CopyKeep(const fs::path& from, const fs::path& to, const Log& log) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  const fs::path tmp = to.parent_path() / FromUtf8("." + Utf8(to.filename()) + kTemp);
  fs::copy_file(from, tmp, fs::copy_options::overwrite_existing, ec);
  if (!ec) fs::last_write_time(tmp, fs::last_write_time(from, ec), ec);
  if (!ec) fs::rename(tmp, to, ec);
  if (ec) {
    log(1, "[svr2011] saves: couldn't copy " + Utf8(from) + " to " + Utf8(to) + " (" + ec.message() + ")");
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

bool MoveTo(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  fs::rename(from, to, ec);
  return !ec;
}

// The records in SaveData.dat and the Created Superstars they name: the game saves SaveData.dat and each .cas one
// after the other, so a game ended between them leaves two whole files that don't belong together (the record's
// copy of the .cas checksum, +0x65C, is another one) - the game then calls the Created Superstar damaged.
constexpr size_t kRecords = 0x13FB8, kRecordSize = 0x6BC, kRecordSum = 0x65C, kRecordCount = 50;
constexpr size_t kCasSlot = 0x1483C4 + 0x20;  // (u16: the record's slot, in the .cas)

bool ReadAt(const fs::path& p, uint64_t at, uint8_t* out, size_t n) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  in.seekg(std::streamoff(at));
  in.read(reinterpret_cast<char*>(out), std::streamsize(n));
  return bool(in);
}

}  // namespace

Agreement Agree(const fs::path& dir) {
  Agreement a;
  std::vector<uint8_t> sd;
  if (!ReadAll(dir / "SaveData.dat", sd, kSaveSize) || sd.size() != kSaveSize) return a;
  std::map<uint32_t, std::pair<std::string, uint32_t>> cas;  // slot -> file, its checksum
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string name = Utf8(e.path().filename());
    if (name.empty() || name[0] == '.' || KindOf(name) != Kind::kCas || !e.is_regular_file(ec)) continue;
    uint8_t slot[2], sum[4];
    if (!ReadAt(e.path(), kCasSlot, slot, 2) || !ReadAt(e.path(), kCasSums[0], sum, 4)) continue;
    cas[Be16(slot)] = {name, Be32(sum)};
  }
  for (size_t s = 0; s < kRecordCount; ++s) {
    const uint8_t* rec = sd.data() + kRecords + s * kRecordSize;
    if (std::all_of(rec, rec + kRecordSize, [](uint8_t b) { return b == 0; })) continue;
    const uint32_t want = Be32(rec + kRecordSum);
    const auto it = cas.find(uint32_t(s));
    char buf[160];
    if (it == cas.end()) {
      ++a.missing;
      a.missing_slots.push_back(int(s));
      std::snprintf(buf, sizeof(buf), "the Created Superstar of record %zu (checksum %08X) has no .cas", s, want);
      if (a.missing_why.empty()) a.missing_why = buf;
    } else if (it->second.second != want) {
      ++a.differ;
      std::snprintf(buf, sizeof(buf), "%s has checksum %08X, its record in SaveData.dat %08X", it->second.first.c_str(),
                    it->second.second, want);
      if (a.differ_why.empty()) a.differ_why = buf;
    }
  }
  return a;
}

namespace {

// An update of .previous that was cut short (the game ended while it was made): finished, or undone.
void Recover(const fs::path& saves, const Log& log) {
  const fs::path p = saves / ".previous", t = saves / ".previous.tmp", o = saves / ".previous.old";
  std::error_code ec;
  if (fs::is_directory(t, ec)) {
    Set made;
    if (ReadManifest(t / "set.txt", made)) {  // made in full: put in place
      if (fs::exists(p, ec)) {
        fs::remove_all(o, ec);
        fs::rename(p, o, ec);
      }
      fs::rename(t, p, ec);
      log(0, "[svr2011] saves: finished the previous copy's update the last start didn't");
    } else {  // part made: the files it took from .previous go back
      Set old;
      int back = 0;
      if (ReadManifest(p / "set.txt", old)) {
        std::vector<fs::path> files;
        for (auto it = fs::recursive_directory_iterator(t, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec))
          if (it->is_regular_file(ec)) files.push_back(it->path());
        for (const auto& f : files) {
          const std::string rel = Utf8(f.lexically_relative(t));
          const auto e = old.find(rel);
          if (e != old.end() && !fs::exists(p / FromUtf8(rel), ec) && fs::file_size(f, ec) == e->second.size &&
              MoveTo(f, p / FromUtf8(rel)))
            ++back;
        }
      }
      fs::remove_all(t, ec);
      log(0, "[svr2011] saves: undid a previous copy's update cut short (" + std::to_string(back) + " files back)");
    }
  }
  if (fs::is_directory(o, ec)) {
    if (fs::exists(p, ec))
      fs::remove_all(o, ec);
    else
      fs::rename(o, p, ec);
  }
}

// The previous set whole: every file there, at its size, the ones with a checksum whole.
bool PreviousWhole(const fs::path& prev, const Set& set, std::string* why) {
  std::error_code ec;
  for (const auto& [rel, e] : set) {
    const fs::path f = prev / FromUtf8(rel);
    if (!fs::is_regular_file(f, ec) || fs::file_size(f, ec) != e.size) {
      *why = rel + " is missing";
      return false;
    }
    if (rel.find('/') == std::string::npos && !Whole(f, rel, why)) return false;
  }
  const Agreement a = Agree(prev);
  if (a.differ) {
    *why = a.differ_why;
    return false;
  }
  return true;
}

// Brings the previous set back: the files of the set now that aren't the previous ones go aside, the previous
// ones are copied in. A marker in .previous makes the next start finish it if the game is ended on the way.
void Restore(const fs::path& saves, const Set& prev_set, const Log& log) {
  const fs::path prev = saves / ".previous", marker = prev / "restoring";
  std::error_code ec;
  if (!fs::exists(marker, ec)) std::ofstream(marker, std::ios::trunc) << Stamp() << '\n';
  const Set now = ListSet(saves);
  fs::path aside;
  int moved = 0, copied = 0;
  for (const auto& [rel, e] : now) {
    if (Same(prev_set, rel, e)) continue;
    if (aside.empty()) aside = AsideFolder(saves, "damaged save");
    if (MoveTo(saves / FromUtf8(rel), aside / FromUtf8(rel))) ++moved;
  }
  bool ok = true;
  for (const auto& [rel, e] : prev_set) {
    const fs::path to = saves / FromUtf8(rel);
    if (fs::is_regular_file(to, ec) && fs::file_size(to, ec) == e.size && MTime(to) == e.mtime) continue;
    if (CopyKeep(prev / FromUtf8(rel), to, log))
      ++copied;
    else
      ok = false;
  }
  if (ok) fs::remove(marker, ec);
  log(ok ? 1 : 2, "[svr2011] saves: brought back the previous save set (" + std::to_string(copied) + " files) - " +
                      std::to_string(moved) + " files of the damaged one are in " +
                      (aside.empty() ? std::string("(none)") : Utf8(aside)) + (ok ? "" : " - NOT FINISHED"));
}

// .previous brought up to date: unchanged files are moved over from the old copy, the others copied.
int Snapshot(const fs::path& saves, const Set& now, const Set& old, bool have_old, const Log& log) {
  const fs::path p = saves / ".previous", t = saves / ".previous.tmp", o = saves / ".previous.old";
  std::error_code ec;
  fs::remove_all(t, ec);
  fs::create_directories(t, ec);
  int copied = 0;
  for (const auto& [rel, e] : now) {
    const fs::path from_old = p / FromUtf8(rel), to = t / FromUtf8(rel);
    if (have_old && Same(old, rel, e) && fs::is_regular_file(from_old, ec) && fs::file_size(from_old, ec) == e.size &&
        MoveTo(from_old, to))
      continue;
    if (!CopyKeep(saves / FromUtf8(rel), to, log)) {
      // (a copy that can't be made: the old previous copy stays as it is)
      Recover(saves, log);
      return -1;
    }
    ++copied;
  }
  if (!WriteManifest(t / "set.txt", now)) {
    Recover(saves, log);
    return -1;
  }
  fs::remove_all(o, ec);
  if (fs::exists(p, ec)) fs::rename(p, o, ec);
  fs::rename(t, p, ec);
  fs::remove_all(o, ec);
  return copied;
}

}  // namespace

bool Whole(const fs::path& file, const std::string& name, std::string* why, bool* checked) {
  const Kind kind = KindOf(name);
  if (checked) *checked = kind != Kind::kOther;
  std::string dummy;
  std::string& w = why ? *why : dummy;
  if (kind == Kind::kOther) return true;
  std::vector<uint8_t> d;
  const uint64_t want = kind == Kind::kSave ? kSaveSize : kind == Kind::kCas ? kCasSize : kPtSize;
  if (!ReadAll(file, d, want)) {
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    w = name + ": " + (ec ? "can't be read" : std::to_string(size) + " bytes, not " + std::to_string(want));
    return false;
  }
  if (d.size() != want) {
    w = name + ": " + std::to_string(d.size()) + " bytes, not " + std::to_string(want);
    return false;
  }
  if (kind == Kind::kSave) {
    // (its head is the same in every save seen - 94 of them: a file of zeros, which sums right, isn't a save)
    static const uint8_t head[0x18] = {0, 3, 0xC1, 0x54, 0, 4, 0x51, 0x50, 0, 0, 0, 0x1C, 0, 0, 0, 0x4B, 0, 0, 0, 0x18, 0, 0, 0, 3};
    if (std::memcmp(d.data(), head, sizeof(head)) != 0) {
      w = name + ": not a save's head";
      return false;
    }
    uint32_t sum = 0;
    for (size_t i = kSaveFrom; i < kSaveTo; ++i) sum += d[i];
    const uint32_t have = Be32(d.data() + kSaveSum);
    // (also whole: the low half right and the high half one off - the port's in-place edit of a flag
    // (universe_welcome.cpp) redoes only the low 16 bits)
    const uint32_t hi = have >> 16, shi = sum >> 16;
    if (have == sum || ((have & 0xFFFF) == (sum & 0xFFFF) && (hi + 1 == shi || shi + 1 == hi))) return true;
    char buf[96];
    std::snprintf(buf, sizeof(buf), ": checksum %08X, the data sums to %08X", have, sum);
    w = name + buf;
    return false;
  }
  if (kind == Kind::kCas) {
    static const uint8_t head[12] = {0, 0, 0, 0x4B, 0, 0, 0, 0x18, 0, 0, 0, 7};  // (in all 304 seen)
    if (std::memcmp(d.data(), head, sizeof(head)) != 0) {
      w = name + ": not a Created Superstar's head";
      return false;
    }
    const uint32_t a = Be32(d.data() + kCasSums[0]), b = Be32(d.data() + kCasSums[1]), c = Be32(d.data() + kCasSums[2]);
    if (a == b && a == c) return true;
    char buf[96];
    std::snprintf(buf, sizeof(buf), ": its three checksums differ (%08X %08X %08X)", a, b, c);
    w = name + buf;
    return false;
  }
  if (Be32(d.data()) != kPtMagic || Be32(d.data() + 4) != 3) {
    w = name + ": not a Paint Tool file";
    return false;
  }
  uint32_t total = Be32(d.data()) + Be32(d.data() + 4);
  for (size_t k = 0; k < kPtSlots; ++k) {
    const uint32_t s = PtSlotSum(d.data(), k);
    if (Be32(d.data() + k * kPtSlot + kPtSum) != s) {
      w = name + ": logo " + std::to_string(k + 1) + "'s checksum is off";
      return false;
    }
    total += s;
  }
  if (Be32(d.data() + kPtSize - 4) != total) {
    w = name + ": the total checksum is off";
    return false;
  }
  return true;
}

int CheckLeftovers(const fs::path& saves, const Log& log) {
  std::error_code ec;
  int aside = 0;
  std::vector<fs::path> dirs;
  for (const auto& e : fs::directory_iterator(saves / ".mount", ec))
    if (e.is_directory(ec)) dirs.push_back(e.path());
  for (const auto& dir : dirs) {
    const std::string name = Utf8(dir.filename());
    std::vector<fs::path> files;
    bool sub = false;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
      if (e.is_directory(ec))
        sub = true;
      else
        files.push_back(e.path());
    }
    if (files.size() != 1 || sub) continue;  // (empty: nothing to move; several: a folder save, as before)
    const fs::path save = saves / dir.filename();
    if (fs::exists(save, ec) && fs::equivalent(files[0], save, ec)) continue;  // (a hard link: the save itself)
    std::string why;
    bool checked = false;
    if (Whole(files[0], name, &why, &checked)) {
      log(0, "[svr2011] saves: " + name + " left in .mount by a game that didn't close" +
                 (checked ? " is whole - it becomes the save" : " (no checksum known) - it becomes the save"));
      continue;
    }
    const fs::path to = AsideFolder(saves, name);
    if (MoveTo(dir, to)) {
      ++aside;
      log(1, "[svr2011] saves: " + name + " left in .mount by a game that didn't close isn't whole (" + why +
                 ") - put aside in " + Utf8(to) + "; the save stays as it was");
    } else {
      log(2, "[svr2011] saves: " + name + " in .mount isn't whole (" + why + ") and couldn't be put aside");
    }
  }
  return aside;
}

SetResult KeepSet(const fs::path& saves, const Log& log) {
  SetResult r;
  std::error_code ec;
  const fs::path prev = saves / ".previous";
  Recover(saves, log);
  Set old;
  const bool have_old = ReadManifest(prev / "set.txt", old);
  if (have_old && fs::exists(prev / "restoring", ec)) {  // (a restore the game was ended in)
    Restore(saves, old, log);
    r.restored = true;
    return r;
  }
  const Set now = ListSet(saves);
  bool has_save = false;
  for (const auto& [rel, e] : now) has_save |= KindOf(rel) == Kind::kSave && rel.find('/') == std::string::npos;
  if (!has_save) {
    // No save (new, or deleted by the player): a previous copy of another one mustn't come back later.
    if (fs::exists(prev, ec)) {
      const fs::path to = AsideFolder(saves, "previous (no SaveData.dat)");
      MoveTo(prev, to);
      log(0, "[svr2011] saves: no SaveData.dat - the previous copy was put aside in " + Utf8(to));
    }
    return r;
  }
  for (const auto& [rel, e] : now) {
    if (rel.find('/') != std::string::npos || (have_old && Same(old, rel, e))) continue;  // (checked when kept)
    std::string why;
    if (!Whole(saves / FromUtf8(rel), rel, &why)) {
      r.why = why;
      break;
    }
  }
  if (!r.why.empty()) {
    std::string prev_why;
    if (have_old && PreviousWhole(prev, old, &prev_why)) {
      log(1, "[svr2011] saves: damaged - " + r.why + " - bringing back the previous save set");
      Restore(saves, old, log);
      r.restored = true;
    } else {
      r.damaged = true;
      log(2, "[svr2011] saves: damaged - " + r.why + " - and there is no whole previous copy (" +
                 (have_old ? prev_why : std::string("none")) + "); left as it is");
    }
    return r;
  }
  bool differs = !have_old || old.size() != now.size();
  for (auto it = now.begin(); !differs && it != now.end(); ++it) differs = !Same(old, it->first, it->second);
  if (differs) {
    // (a set that changed: its records and Created Superstars must agree - checked when it changed only)
    const Agreement a = Agree(saves);
    if (a.differ) {
      std::string prev_why;
      if (have_old && PreviousWhole(prev, old, &prev_why) && kRestoreOnDiffer) {
        log(1, "[svr2011] saves: SaveData.dat and a Created Superstar don't belong together (" + a.differ_why +
                   ") - bringing back the previous save set");
        Restore(saves, old, log);
        r.restored = true;
      } else {
        r.damaged = true;
        log(2, "[svr2011] saves: SaveData.dat and a Created Superstar don't belong together (" + a.differ_why +
                   "); no previous copy that agrees (" + (have_old ? prev_why : std::string("none")) +
                   ") - left as it is, the previous copy kept");
      }
      return r;
    }
    if (a.missing) {
      // (the player may have deleted it: no restore. A previous copy that still has it goes aside once - nothing
      // lost - and the set is taken anew, so the copy never goes stale; when it lacks it too, as usual)
      log(0, "[svr2011] saves: " + a.missing_why + (a.missing > 1 ? " (and " + std::to_string(a.missing - 1) + " more)" : "") +
                 " - left as it is");
      if (have_old) {
        const Agreement p = Agree(prev);
        bool gone_now = false;
        for (int s : a.missing_slots)
          gone_now |= std::find(p.missing_slots.begin(), p.missing_slots.end(), s) == p.missing_slots.end();
        if (gone_now) {
          const fs::path to = AsideFolder(saves, "previous (a Created Superstar's file is gone)");
          if (MoveTo(prev, to)) {
            log(0, "[svr2011] saves: the previous copy still had it - put aside in " + Utf8(to));
            r.copied = Snapshot(saves, now, Set(), false, log);
            r.snapshot = r.copied >= 0;
            return r;
          }
        }
      }
    }
    r.copied = Snapshot(saves, now, old, have_old, log);
    r.snapshot = r.copied >= 0;
  }
  return r;
}

// -- A save the game didn't load -----------------------------------------------------------------------------

namespace {

constexpr const char* kNotLoadedMark = "not_loaded.txt";  // (in each copy: what it is, so only these are counted)
constexpr const char* kNotLoadedHead = "svr2011 not loaded 1";
constexpr const char* kNotLoadedTmp = ".not loaded.tmp";

bool SameBytes(const fs::path& a, const std::vector<uint8_t>& b) {
  std::vector<uint8_t> d;
  return ReadAll(a, d, kSaveSize + 1) && d == b;
}

// The copies of KeepNotLoaded in .aside, oldest first (by the time in their mark: names made in the same second
// don't sort by time).
std::vector<fs::path> NotLoadedCopies(const fs::path& saves) {
  std::vector<std::pair<int64_t, fs::path>> found;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(saves / ".aside", ec)) {
    std::ifstream in(e.path() / kNotLoadedMark);
    std::string head, why, files, made;
    if (!e.is_directory(ec) || !in || !std::getline(in, head) || head != kNotLoadedHead) continue;
    std::getline(in, why), std::getline(in, files), std::getline(in, made);
    int64_t t = 0;
    if (made.rfind("made ", 0) == 0) t = std::strtoll(made.c_str() + 5, nullptr, 10);
    found.emplace_back(t, e.path());
  }
  std::sort(found.begin(), found.end());
  std::vector<fs::path> out;
  for (auto& f : found) out.push_back(f.second);
  return out;
}

}  // namespace

std::string NotLoadedNotice(int answer, const std::string& names, NotLoaded::What what) {
  if (what == NotLoaded::What::kNoSave) return std::string();
  const bool kept = what == NotLoaded::What::kKept || what == NotLoaded::What::kAlready;
  const std::string copy = kept ? " A copy was kept." : "";
  if (answer == 3)
    return "This save needs DLC that isn't installed: " + names + "." + copy +
           " Put the DLC back before you save, or the old save is overwritten.";
  return "The game couldn't load your save." + copy + " If you save now, the old save is overwritten.";
}

int TidyNotLoaded(const fs::path& saves, const Log& log) {
  std::error_code ec;
  std::vector<fs::path> half;
  for (const auto& e : fs::directory_iterator(saves / ".aside", ec))
    if (Utf8(e.path().filename()).rfind(kNotLoadedTmp, 0) == 0) half.push_back(e.path());
  for (const auto& p : half) {
    fs::remove_all(p, ec);
    log(ec ? 1 : 0, "[svr2011] saves: a copy of a save the game didn't load, cut short when the game was ended, " +
                        std::string(ec ? "couldn't be removed: " : "removed: ") + Utf8(p));
  }
  return int(half.size());
}

NotLoaded KeepNotLoaded(const fs::path& saves, const std::string& why, const Log& log, const NotLoadedTest& test) {
  NotLoaded r;
  std::error_code ec;
  std::vector<uint8_t> save;
  if (!ReadAll(saves / "SaveData.dat", save, kSaveSize + 1)) {
    r.what = NotLoaded::What::kNoSave;
    return r;
  }
  for (const auto& copy : NotLoadedCopies(saves)) {
    if (SameBytes(copy / "SaveData.dat", save)) {
      r.what = NotLoaded::What::kAlready;
      r.folder = copy;
      log(0, "[svr2011] saves: the game didn't load the save (" + why + ") - it is kept already in " + Utf8(copy));
      return r;
    }
  }
  const Set set = ListSet(saves);
  for (const auto& [rel, e] : set) r.bytes += e.size;
  ec.clear();
  const uint64_t free = test.free_bytes >= 0 ? uint64_t(test.free_bytes) : fs::space(saves, ec).available;
  if (ec || free < 3 * r.bytes) {
    r.what = NotLoaded::What::kNoSpace;
    log(2, "[svr2011] saves: the game didn't load the save (" + why + ") - NOT kept: " +
               std::to_string(r.bytes / 1024) + " KB to copy, " + (ec ? "the free space unknown (" + ec.message() + ")"
                                                                       : std::to_string(free / 1024) + " KB free") +
               " (three times the save is needed)");
    return r;
  }
  const std::string stamp = Stamp();
  const fs::path tmp = saves / ".aside" / FromUtf8(std::string(kNotLoadedTmp) + " " + stamp);
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  int n = 0;
  bool ok = !ec;
  for (const auto& [rel, e] : set) {
    if (!ok) break;
    if (test.fail_after >= 0 && n >= test.fail_after) return r;  // (the game ended here: the half copy stays)
    ok = CopyKeep(saves / FromUtf8(rel), tmp / FromUtf8(rel), log);
    ++n;
  }
  if (ok) {
    std::ofstream mark(tmp / kNotLoadedMark, std::ios::trunc);
    mark << kNotLoadedHead << '\n' << why << '\n' << n << " files, " << r.bytes << " bytes\n"
         << "made " << std::chrono::system_clock::now().time_since_epoch().count() << '\n';
    mark.flush();
    ok = bool(mark);
  }
  fs::path to;
  if (ok) {
    std::string what = "not loaded - " + why;
    for (char& c : what)
      if (std::strchr("<>:\"/\\|?*", c) || uint8_t(c) < 32) c = ' ';
    to = AsideFolder(saves, what.substr(0, 80));
    fs::rename(tmp, to, ec);
    ok = !ec;
  }
  if (!ok) {
    fs::remove_all(tmp, ec);
    log(2, "[svr2011] saves: the game didn't load the save (" + why + ") - the copy couldn't be made");
    return r;
  }
  r.what = NotLoaded::What::kKept;
  r.folder = to;
  log(1, "[svr2011] saves: the game didn't load the save (" + why + ") - kept as it was (" + std::to_string(n) +
             " files) in " + Utf8(to) + " before a save writes over it");

  // The newest kKeepNotLoaded kept. An older one goes; the log says when its save is nowhere else.
  const std::vector<fs::path> copies = NotLoadedCopies(saves);
  for (size_t i = 0; i + kKeepNotLoaded < copies.size(); ++i) {
    std::vector<uint8_t> old;
    const bool readable = ReadAll(copies[i] / "SaveData.dat", old, kSaveSize + 1);
    bool elsewhere = false;
    if (readable) {
      elsewhere = SameBytes(saves / "SaveData.dat", old) || SameBytes(saves / ".previous" / "SaveData.dat", old);
      for (const auto& e : fs::directory_iterator(saves / ".aside", ec))
        if (!elsewhere && e.path() != copies[i]) elsewhere = SameBytes(e.path() / "SaveData.dat", old);
    }
    fs::remove_all(copies[i], ec);
    log(elsewhere ? 0 : 1, "[svr2011] saves: an older copy of a save the game didn't load deleted (" +
                               std::to_string(kKeepNotLoaded) + " are kept): " + Utf8(copies[i]) +
                               (elsewhere ? " - its SaveData.dat is also elsewhere"
                                          : " - its SaveData.dat was in no other place: that save is gone"));
  }
  return r;
}

// The numbers are the packs' own (u16 at +8 of their catalog.dlc), read from the packages on this PC (the LAN test
// fixture's set, 25 Dec 2026): the header's name, and what the catalog lists (CH_ = a superstar, COSTUME_ = an attire
// of one, STG_ = an arena) named by the save's roster records of those ids. Nothing else is known for sure: a number
// not here stays "DLC <n>".
//   1  "WWE SmackDown vs. Raw 2011 - Vol01" (81F42D3F...): FAN_AXXESS, UNLOCK_EVERYTHING, CH_177, CH_50, 3 costumes
//      (also the port's own Fan Axxess (PC) package: the same number)
//   2  "... - Vol02" (7EB63AE4...): CH_51-56 Lex Luger, British Bulldog, Justin Gabriel, David Otunga, Wade Barrett,
//      Layla; COSTUME_145_1 Shawn Michaels, COSTUME_178_1 Shad Gaspard; STG_50
//   3  "... - Vol03" (52B7C196...): CH_57 John Cena, CH_58 Undertaker (DLC looks); COSTUME_131_2 CM Punk,
//      COSTUME_279_1 Sheamus; STG_51
std::string KnownDlcName(uint32_t number) {
  switch (number) {
    case 1: return "Fan Axxess (Bret Hart, Chris Masters, everything unlocked)";
    case 2: return "Vol02 (Lex Luger, British Bulldog, Justin Gabriel, David Otunga, Wade Barrett, Layla)";
    case 3: return "Vol03 (John Cena and Undertaker DLC looks, CM Punk and Sheamus attires)";
    default: return std::string();
  }
}

std::vector<std::string> DlcNames(const fs::path& installed, uint32_t mask) {
  std::map<uint32_t, std::string> by_number;
  std::error_code ec;
  const fs::path headers = installed.parent_path() / "Headers" / installed.filename();
  for (const auto& pkg : fs::directory_iterator(installed, ec)) {
    uint8_t cat[10];
    if (!ReadAt(pkg.path() / "info" / "catalog.dlc", 0, cat, sizeof(cat)) || std::memcmp(cat, "DLCC", 4) != 0) continue;
    const uint32_t number = uint32_t(cat[8] | cat[9] << 8);
    if (number >= 32 || !(mask >> number & 1)) continue;
    std::string name;
    uint8_t head[264];
    if (ReadAt(headers / FromUtf8(Utf8(pkg.path().filename()) + ".header"), 0, head, sizeof(head))) {
      for (size_t i = 8; i + 1 < sizeof(head); i += 2) {
        const uint32_t c = uint32_t(head[i]) << 8 | head[i + 1];
        if (!c) break;
        if (c < 0x80)
          name += char(c);
        else
          name += ' ';  // (the packages' en dash, and anything the notice's font may not have)
      }
    }
    // tidy: spaces collapsed, the game's name in front taken off
    std::string t;
    for (char c : name)
      if (c != ' ' || (!t.empty() && t.back() != ' ')) t += c;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    const std::string game = "WWE SmackDown vs. Raw 2011 ";
    if (t.size() > game.size() && t.compare(0, game.size(), game) == 0) t = t.substr(game.size());
    if (t.empty()) t = Utf8(pkg.path().filename()).substr(0, 8);
    by_number.emplace(number, t);  // (the first one found for a number)
  }
  std::vector<std::string> out;
  for (uint32_t n = 0; n < 32; ++n) {
    if (!(mask >> n & 1)) continue;
    const auto it = by_number.find(n);
    const std::string known = KnownDlcName(n);
    out.push_back(it != by_number.end() ? it->second : !known.empty() ? known : "DLC " + std::to_string(n));
  }
  return out;
}

}  // namespace svr2011::save_safe
