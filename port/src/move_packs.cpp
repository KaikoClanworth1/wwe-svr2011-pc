// Move packs (move_packs.h).
//
// A move is its motions plus a few tables (scratchpad research
// svr10/re_moveport.md):
// - motions: YMKs banks, keyed (id, x = phase/variant, y = track: 0 the
//   attacker, 1 the victim, others props/cameras), in m.pac (MOT/BM.., MOT/RR..
//   and MVMT/.. menu banks) and mpsp.pac MOTP/GAME (the banks a match loads
//   for every superstar). A bank: "YMKs", a 256-byte event-size table at 0x10,
//   u32 count at 0x110, then count x {u8 y, u8 x, u16 id, u32 offset, u32
//   frames, u32 runtime} sorted by key (id<<16 | x<<8 | y) and the motion data
//   in directory order (an entry's size is the next offset minus its own).
// - misc.pac MOVS/WAZE: 160-byte move records (id at +0x90); the first 16
//   bytes are the category bits that make a move selectable in a slot.
// - misc.pac WAZA/DATA children 0 (EXH: 36-byte per-key move data), 1 (per-key
//   sound events: 16-byte records + an event pool) and 2 (MBD: 8-byte records),
//   each a PACH of groups sorted by (u16 id, u8, u8); BATS/INIT and BATH/INIT
//   hold the same three as children 10, 11 and 12.
//
// pack.txt (written by tools/movepack.py), one item a line:
//   motion <m.pac|mpsp.pac> <TYPE/NAME/child/...> <id> <x> <y> <frames> <file> [<20 bytes hex>]
//     (YMBs banks - the ADPCM ones: taunts, submissions, finishers - also take
//     the motion's 20-byte header: type, segments, interval, 0, 4 floats)
//   waze <id> <16 bytes hex>
//   wazename <id> <name>   (the move record's name, e.g. a record 2011 keeps
//     without a motion, given one)
//   wazecopy <id> <from id>   (a new move on a free record: the whole record
//     of another move - category bits, parameters - but its own id; applied
//     before waze / wazename lines)
//   exh <group> <36 bytes hex>
//   evt <group> <16 bytes hex> <events hex>
//   mbd <group> <8 bytes hex>
//   pacentry <pac under pac\, e.g. evt\Nyujyo5.pac> <GROUP> <name> <file>
//     (a whole entry of an EPK8 or EPAC pac, unpacked: e.g. an entrance's script
//     and motions, EVPE/EVTE <number>, or its pyro, prtcls.pac PCE6/LPE6 <0NNN>
//     (4-character names in EPAC); added, or replacing the game's. The pac is
//     copied to the overlay with the entries in - never written in place)
//   propfallback <new prop id> <game prop id>
//     (an entrance prop the pack adds to evt\evtobj.pac SOBJ, e.g. a ported bike:
//     when that copy can't be made, the pack's entrance scripts use the game's
//     prop instead and the other packs still play)
// Keys the game already has are left as they are.
//
// The merged pacs go to <game>/Mods/PacOverlay with copies of pac/plist360.h
// and plist360_4x3.h naming them ("mods\pacoverlay\m.pac"). The game reads
// its pac list from there (arena_mods.cpp: sub_826B9280) and, since the
// pre-built directory plist360.arc only knows the original files, mounts the
// pacs by reading each one's own table (superstar_mods.cpp: sub_825953B0
// instead of sub_82595428). Unchanged entries are streamed from the original
// files; changed ones are re-compressed (real BPE).
#include "title_new.h"
#include "move_packs.h"
#include "weapon_motions.h"
#include "cutscene_mods.h"
#include "arena_mods.h"
#include "backstage_rows.h"
#include "mod_folder.h"
#include "no_mods.h"
#include "superstar_mods.h"
#include "startup_pump.h"
#include "text_guard.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <vector>

#include <rex/filesystem.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/vfs.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/thread.h>
#include <rex/system/xam/content_manager.h>

#include "../modmaker/svrfmt/cache_limits.h"
#include "../modmaker/svrfmt/pac.h"
#include "util.h"

namespace {

namespace fs = std::filesystem;
using svrfmt::Bytes;

constexpr const char* kFormat = "movepacks 17";  // (17: two packs' different moves on one id both play, MovedIds - eef8df; 16: per-wrestler banks kept within the 20 MB file cache, moves left out - reports 74b75f, 07ff7b; 15: a keyframe motion's empty records dropped, DropEmptyRecords; 14: record names cut on a UTF-8 character, bad bytes as '?' - a broken name froze the text draw; 13: pack motions going on to a motion nobody has get the game's own follow-up - every install merged again once; 12: new pacentry names keep the others' places, propfallback; 11: BATS / BATH INIT get the records themselves, not WAZA's tables - a DLC's differ; 2: banks whose sentinel points past the data; 3: WAZE category counts; 4: YMBs banks, record names; 6: WAZA records in id order; 7: of two packs' copies of a motion the first read is used; 8: pacentry lines; 9: YMBs motions appended after the stock ones; 10: pacentry into EPAC pacs (prtcls.pac pyro))
std::string g_folder;  // PacListFolder
constexpr const char* kPropPac = "evt\\evtobj.pac";  // (entrance props: SOBJ <id>)
constexpr const char* kEffectPac = "gm.pac";

struct Motion {
  uint16_t id = 0;
  uint8_t x = 0, y = 0;
  uint32_t frames = 0;
  Bytes data;
  Bytes hdr;  // (YMBs: the 20-byte motion header)
  std::string pack;  // (the pack it came from: its folder, or the superstar mod's)
  bool motp = false;  // (a packed copy for a MOTP bank: its frames' event blocks are laid out differently)
  const std::map<uint16_t, struct MovedLine>* moved = nullptr;  // (its pack's moves that play on another id: MovedIds)
};
struct Record {
  uint32_t group = 0;
  Bytes rec, events;
};
struct Packs {
  // pac -> "TYPE/NAME" -> child path -> motions
  std::map<std::string, std::map<std::string, std::map<std::vector<uint32_t>, std::vector<Motion>>>> motions;
  std::map<uint16_t, Bytes> waze;
  std::map<uint16_t, std::string> names;
  std::map<uint16_t, uint16_t> copies;  // record id -> the id its record is copied from
  std::vector<Record> exh, evt, mbd;
  // EPK8 pac (under pac\, lower case, e.g. "evt\nyujyo5.pac") -> "GROUP/name" -> unpacked data
  // (pacentry lines: whole entries added to / replacing the pac's, e.g. an entrance's EVPE/EVTE)
  std::map<std::string, std::map<std::string, Bytes>> entries;
  // every pacentry line read (also without the data): for the entrances the packs add (ModEntrances)
  struct EntryLine {
    std::string pac, group, name;
    fs::path dir, file;
  };
  std::vector<EntryLine> entry_lines;
  std::map<uint32_t, uint32_t> prop_fallback;  // (propfallback lines: an added evtobj prop -> the game's)
  size_t count = 0;
};

uint32_t Le32(const uint8_t* p) { return svrfmt::Le32(p); }
uint16_t Le16(const uint8_t* p) { return svrfmt::Le16(p); }
void PutLe16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8); }

Bytes Hex(const std::string& s) {
  Bytes out;
  for (size_t i = 0; i + 1 < s.size(); i += 2) out.push_back(uint8_t(std::strtoul(s.substr(i, 2).c_str(), nullptr, 16)));
  return out;
}

bool ReadAll(const fs::path& p, Bytes& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  out.resize(size_t(f.tellg()));
  f.seekg(0);
  return bool(f.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size())));
}

// ---- one id, two packs (suggestion eef8df)
//
// Ported-move packs from different makers use the same move ids, and of two packs' motions for one key only the first
// read went in: the other pack's move played as the first's. Now the first holder keeps the id and the other pack's
// move plays on a free id (FindSharedIds, at a merge), with everything in that pack that names it: its motions, its
// waze / wazecopy / wazename lines, its exh / evt / mbd records, a follow-up (op 49) to it in the pack's own motions,
// and - a superstar mod - its own moves list (superstar_mods.cpp). The mod's files are never written.
// Mods\move_ids.txt keeps who plays where, a line a moved move and a line a held id (tab separated):
//   hold <pack> <id> <hash>          the pack that keeps a shared id (also while it is off, or an earlier pack comes)
//   move <pack> <id> <new id> <hash> a pack's move on another id; by pack and id, so a pack's new version keeps it
// (<pack>: Superstars/<folder> or Moves/<folder>; <hash>: of the motions it was found with.) No shared id with
// different motions: no file, and nothing here changes anything.
constexpr uint16_t kFreeMoveIds[] = {
#include "move_free_ids.inc"
};
struct MovedLine {
  uint16_t to = 0;
  uint64_t hash = 0;
};
using MovedOfPack = std::map<uint16_t, MovedLine>;
struct MovedIds {
  std::map<std::string, MovedOfPack> moved;  // pack -> its id -> where it plays
  struct Hold {
    std::string pack;
    uint64_t hash = 0;
  };
  std::map<uint16_t, Hold> hold;  // a shared id -> the pack that keeps it
};
MovedIds g_moved;
std::mutex g_moved_mutex;  // (the accessors below; a merge changes it before anything else reads)

// "Superstars/<folder>" (a superstar mod's moves\) or "Moves/<folder>"; "": no pack whose moves can be moved.
std::string PackKey(const fs::path& dir) {
  const bool star = dir.filename() == "moves";
  const fs::path mod = star ? dir.parent_path() : dir;
  const std::string kind = mod.parent_path().filename().string();
  if (kind != (star ? "Superstars" : "Moves")) return "";
  return kind + "/" + mod.filename().string();
}

std::string MovedText(const MovedIds& m) {
  std::string s;
  char hex[20];
  for (const auto& [id, h] : m.hold) {
    std::snprintf(hex, sizeof hex, "%016llX", static_cast<unsigned long long>(h.hash));
    s += "hold\t" + h.pack + "\t" + std::to_string(id) + "\t" + hex + "\n";
  }
  for (const auto& [pack, ids] : m.moved)
    for (const auto& [from, l] : ids) {
      std::snprintf(hex, sizeof hex, "%016llX", static_cast<unsigned long long>(l.hash));
      s += "move\t" + pack + "\t" + std::to_string(from) + "\t" + std::to_string(l.to) + "\t" + hex + "\n";
    }
  return s;
}

MovedIds ParseMoved(const std::string& text) {
  MovedIds m;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> f;
    for (size_t a = 0; a <= line.size();) {
      size_t e = line.find('\t', a);
      if (e == std::string::npos) e = line.size();
      f.push_back(line.substr(a, e - a));
      a = e + 1;
    }
    const auto num = [&](size_t i) { return i < f.size() ? std::strtoul(f[i].c_str(), nullptr, 10) : 0ul; };
    const auto hash = [&](size_t i) { return i < f.size() ? uint64_t(std::strtoull(f[i].c_str(), nullptr, 16)) : uint64_t(0); };
    if (f.size() >= 3 && f[0] == "hold" && !f[1].empty() && num(2) > 0 && num(2) < 0x8000)
      m.hold[uint16_t(num(2))] = {f[1], hash(3)};
    else if (f.size() >= 4 && f[0] == "move" && !f[1].empty() && num(2) > 0 && num(2) < 0x8000 && num(3) > 0 && num(3) < 0x8000 &&
             num(2) != num(3))
      m.moved[f[1]][uint16_t(num(2))] = {uint16_t(num(3)), hash(4)};
  }
  return m;
}

// ---- reading the packs

// The motion files read ahead before a merge's read of the packs (ReadPack, data): the stamp's read lists them
// (g_ahead_list), ReadAhead reads them on several threads, ReadMotion takes each from there. One by one, the 5,256
// files of six superstar mods took 9.8 s to open and read, though they were in the file cache (each new file's
// open is slow - scanned); several at once overlap that.
std::mutex g_ahead_mutex;
std::vector<fs::path> g_ahead_list;
std::unordered_map<std::string, Bytes> g_ahead;

void ReadAhead() {
  std::vector<fs::path> list;
  {
    std::lock_guard lock(g_ahead_mutex);
    list.swap(g_ahead_list);
    g_ahead.clear();
  }
  if (list.empty()) return;
  std::atomic<size_t> next{0}, done{0};
  std::vector<std::thread> threads;
  const unsigned n = std::clamp(std::thread::hardware_concurrency(), 2u, 8u);
  for (unsigned i = 0; i < n; ++i)
    threads.emplace_back([&] {
      rex::thread::set_current_thread_name("move pack read");
      for (size_t k; (k = next++) < list.size(); ++done) {
        Bytes b;
        if (!ReadAll(list[k], b)) continue;  // (missing: ReadMotion tries again and warns)
        std::lock_guard lock(g_ahead_mutex);
        g_ahead.emplace(list[k].string(), std::move(b));
      }
    });
  while (done.load() < list.size()) {  // (the window keeps answering meanwhile)
    svr2011::KeepWindowAlive();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  for (auto& t : threads) t.join();
}

// A keyframe motion's stream: b < 0x60 skips b keys, 0x60 + u16 size or 0x60 + size (one byte) is one key's record.
// The game has no size check on a record: an empty one (60 00 00 - a ported move's key whose only events were dropped;
// no stock motion has one) makes it read what follows as that key's record, pose bytes as events. Sabu's Springboard
// DDT 3: at key 111 the bytes 36 BF 5A became a jump to motion 23231, which no bank has - both wrestlers stayed in it
// for the rest of the match (reports 20261104-191220-7017d6). An empty record becomes a one-key skip: the same timing.
// A stream that doesn't parse stays as it is.
void DropEmptyRecords(Bytes& d) {
  std::vector<size_t> empties;
  for (size_t p = 0; p < d.size();) {
    const uint8_t b = d[p];
    if (b < 0x60) {
      ++p;
    } else if (b > 0x60) {
      p += 1 + size_t(b - 0x60);
    } else {
      if (p + 3 > d.size()) return;
      const size_t size = d[p + 1] | size_t(d[p + 2]) << 8;
      if (!size) empties.push_back(p);
      p += 3 + size;
    }
    if (p > d.size()) return;
  }
  if (empties.empty()) return;
  Bytes out;
  out.reserve(d.size());
  size_t from = 0;
  for (const size_t at : empties) {
    out.insert(out.end(), d.begin() + from, d.begin() + at);
    out.push_back(1);
    from = at + 3;
  }
  out.insert(out.end(), d.begin() + from, d.end());
  d = std::move(out);
}

bool ReadMotion(const fs::path& p, Bytes& out) {
  {
    std::lock_guard lock(g_ahead_mutex);
    if (auto it = g_ahead.find(p.string()); it != g_ahead.end()) {
      out = std::move(it->second);
      g_ahead.erase(it);
      return true;
    }
  }
  return ReadAll(p, out);
}

// The motion ids the enabled packs bring as YMBs (streamed) motions - a
// motion line with a 20-byte header (YmbsInsert) - for the game's "streamed
// motion" flag (sub_82154F00, below). Set as the packs are read (each start,
// merged or not), read in matches.
std::atomic<bool> g_ymbs_motion[0x8000] = {};
// The moves whose own body motion (y 0 / 1) a pack lists but doesn't have the
// file of (an install missing files - a player's mod logged 306 "missing
// motions/..."): such a move "plays" as nothing, and a CPU whose move-set
// held them only reversed. They don't count as usable (MoveUsable), so a
// superstar mod's slots naming them keep the base's moves (superstar_mods.cpp).
// Game moves too: a pack lists a body motion for a move because the game has
// none it plays (Sabu's Enzuigiri 3260 has a 2011 record, the motions are
// 2010's) - at worst a slot keeps the base's move.
std::mutex g_motionless_mutex;
std::set<uint16_t> g_motionless;
// The body motions (y 0 / 1) a merge left out of a bank - their id past the bank's last (BankInsert / YmbsInsert).
// Such a move plays as nothing even when its pack's other banks took the motion: the wrestler slid off in it,
// stayed there and took no more input (2.1.9 report a745b2: Sin Cara's 30073 from an older Mod Maker port, out of
// MOT/BM00 only). Unless the game has the id itself, they join g_motionless (not usable: a mod's slots keep the
// base's moves); the overlay's left_out.txt keeps them for the starts that don't merge. (g_motionless_mutex)
std::set<uint16_t> g_left_out;
// Every motion id the game's own banks have - m.pac, mpsp.pac and the DLC packages' m* / mpsp* pacs (DLC Vol. 2's
// Toe Kick 1 3010, Headbutt 2 4532 and Decavitator 1 5887, in stock movesets, are only in mpsp_dlc02.pac) - and the
// ids the packs list motions for. A move record with category bits whose id has neither plays as nothing
// (NoMotionMove): 2011 keeps 637 such records (cut moves), the 30073 Sin Cara's old port used among them, so a save
// still holding it froze the match once the port moved off it. Read in the merge's walk of the banks and kept in
// Mods\PacOverlay\motion_ids.bin with the pacs' stamp; empty: not known (nothing judged). (g_motionless_mutex)
std::vector<bool> g_motion_ids;
std::set<uint16_t> g_pack_motion_ids;

// data false: the lists and the stamp only (no motion files read - enough to
// see that the overlay is up to date: thousands of small files on a hard
// drive with a cold cache took 35 s). A missing motion file counts in both
// ways, so the stamps match.
// moved: the pack's moves that play on another id (MovedIds): every id of them is read as the new one.
void ReadPack(const fs::path& dir, Packs& p, std::string& stamp, bool data = true, const MovedOfPack* moved = nullptr) {
  std::ifstream f(dir / "pack.txt");
  std::string line;
  size_t n = 0;
  const auto mv = [&](uint32_t id) {
    if (moved)
      if (const auto it = moved->find(uint16_t(id)); it != moved->end()) return uint32_t(it->second.to);
    return id;
  };
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream in(line);
    std::string kind;
    in >> kind;
    if (kind == "motion") {
      std::string pac, path, file;
      uint32_t id = 0, x = 0, y = 0, frames = 0;
      std::string hdr;
      in >> pac >> path >> id >> x >> y >> frames >> file >> hdr;
      id = mv(id);
      std::vector<std::string> parts;
      for (size_t a = 0; a <= path.size();) {
        size_t e = path.find('/', a);
        if (e == std::string::npos) e = path.size();
        parts.push_back(path.substr(a, e - a));
        a = e + 1;
      }
      if (parts.size() < 2 || file.empty()) continue;
      std::vector<uint32_t> kids;
      for (size_t k = 2; k < parts.size(); ++k) kids.push_back(uint32_t(std::strtoul(parts[k].c_str(), nullptr, 16)));
      Motion m;
      m.id = uint16_t(id), m.x = uint8_t(x), m.y = uint8_t(y), m.frames = frames;
      m.hdr = Hex(hdr);
      if (m.hdr.size() == 20) g_ymbs_motion[id & 0x7FFF] = true;
      {
        std::lock_guard lock(g_motionless_mutex);
        g_pack_motion_ids.insert(uint16_t(id));
      }
      m.pack = (dir.filename() == "moves" ? dir.parent_path() : dir).filename().string();
      m.moved = moved;
      m.motp = parts[0] == "MOTP";  // (by its bank: the SvR 2008 ports name their packed copies *_p.ymk, not motp_*)
      // (the motion file in the stamp - size and time, no read: a pack whose
      // motion files changed but not its pack.txt was kept merged as it was)
      {
        std::error_code ec;
        const uintmax_t size = fs::file_size(dir / fs::u8path(file), ec);
        if (ec && y <= 1) {
          std::lock_guard lock(g_motionless_mutex);
          g_motionless.insert(uint16_t(id));
        }
        stamp += file + " " + std::to_string(ec ? 0 : size) + " " +
                 std::to_string(static_cast<long long>(fs::last_write_time(dir / fs::u8path(file), ec).time_since_epoch().count())) + "\n";
        if (!data && !ec) {
          std::lock_guard lock(g_ahead_mutex);
          g_ahead_list.push_back(dir / fs::u8path(file));
        }
      }
      if (data) {
        svr2011::KeepWindowAlive();
        if (!ReadMotion(dir / fs::u8path(file), m.data)) {
          REXLOG_WARN("[svr2011] move packs: {}: missing {}", dir.filename().string(), file);
          ++n;
          continue;
        }
        if (m.hdr.empty()) DropEmptyRecords(m.data);  // (a 20-byte header: a YMBs motion, another format)
      }
      std::string key = parts[0];
      key.resize(4, ' ');
      std::string name = parts[1];
      name.resize(4, ' ');
      p.motions[pac][key + "/" + name][kids].push_back(std::move(m));
    } else if (kind == "waze") {
      uint32_t id = 0;
      std::string hex;
      in >> id >> hex;
      id = mv(id);
      if (const Bytes b = Hex(hex); b.size() == 16) p.waze[uint16_t(id)] = b;
    } else if (kind == "wazecopy") {
      uint32_t id = 0, from = 0;
      in >> id >> from;
      id = mv(id), from = mv(from);  // (from: only when it is the pack's own moved move)
      if (id && from && id != from) p.copies[uint16_t(id)] = uint16_t(from);
    } else if (kind == "wazename") {
      uint32_t id = 0;
      std::string name;
      in >> id;
      id = mv(id);
      std::getline(in, name);
      name.erase(0, name.find_first_not_of(' '));
      while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
      if (id && !name.empty()) p.names[uint16_t(id)] = svr2011::CleanUtf8(name, 63);
    } else if (kind == "exh" || kind == "evt" || kind == "mbd") {
      Record r;
      std::string rec, ev;
      in >> r.group >> rec >> ev;
      r.rec = Hex(rec), r.events = Hex(ev);
      if (moved && r.rec.size() >= 2)  // (a record leads with its move's id)
        if (const auto it = moved->find(Le16(r.rec.data())); it != moved->end()) PutLe16(r.rec.data(), it->second.to);
      const size_t want = kind == "exh" ? 36 : kind == "evt" ? 16 : 8;
      if (r.rec.size() != want) continue;
      (kind == "exh" ? p.exh : kind == "evt" ? p.evt : p.mbd).push_back(std::move(r));
    } else if (kind == "pacentry") {
      std::string pac, group, name, file;
      in >> pac >> group >> name >> file;
      if (group.size() == 3) group += ' ';  // ("EMD": the model group "EMD ", attire mods)
      if (group.size() != 4 || name.empty() || name.size() > 8 || file.empty()) continue;
      for (auto& c : pac) c = c == '/' ? '\\' : char(std::tolower(static_cast<unsigned char>(c)));
      if (pac.find("..") != std::string::npos || pac.size() < 5 || pac.compare(pac.size() - 4, 4, ".pac")) continue;
      Bytes bytes;
      std::error_code ec;
      const uintmax_t size = data ? 0 : fs::file_size(dir / fs::u8path(file), ec);
      if (data ? !ReadAll(dir / fs::u8path(file), bytes) : bool(ec)) {
        REXLOG_WARN("[svr2011] move packs: {}: missing {}", dir.filename().string(), file);
        continue;
      }
      // (the file in the stamp: a changed entry rebuilds the overlay)
      stamp += file + " " + std::to_string(data ? uintmax_t(bytes.size()) : size) + " " +
               std::to_string(static_cast<long long>(fs::last_write_time(dir / fs::u8path(file), ec).time_since_epoch().count())) + "\n";
      p.entries[pac].emplace(group + "/" + name, std::move(bytes));  // (the first pack's wins)
      p.entry_lines.push_back({pac, group, name, dir, dir / fs::u8path(file)});
    } else if (kind == "propfallback") {
      uint32_t id = 0, game_id = 0;
      in >> id >> game_id;
      if (!id || !game_id || id == game_id) continue;
      p.prop_fallback.emplace(id, game_id);
    } else {
      continue;
    }
    ++n;
  }
  p.count += n;
  stamp += dir.string() + " " + std::to_string(n) + "\n";
}

// ---- YMKs banks

uint32_t Key(uint16_t id, uint8_t x, uint8_t y) { return uint32_t(id) << 16 | uint32_t(x) << 8 | y; }

// A motion's end chain: its last event op 49 names the motion that follows it (the victim's down motion, the
// attacker's get-up ...; tools/svr10_moves.py end_chain). A 2010 / 2008 move ported as is can name a motion 2011
// doesn't have (869 in 5786 / 5768 / 5697, 170 in Sabu's 5790): the character is left in no motion - lying in a
// fallback pose until a state reset stands him up ("the mod falls to the floor, then teleports standing", 23 Oct).
// The ids the game's banks and the packs have (built before a merge, KnownMotions); empty: not checked.
std::vector<bool> g_known_motions;

// The frame stream (re_moveport.md): bytes below 0x60 skip frames, 0x60 + u16 size or 0x61.. a record of that size
// minus 0x60. A frame's event block leads its record: BM 0x80 | length, MOTP a byte below 0x40 = length - 1.
// Offset of the last op 49's u16 (0: none); T: the bank's event-size table (0x10..0x110).
size_t EndChainAt(const Bytes& d, const uint8_t* T, bool motp) {
  size_t p = 0, at = 0;
  while (p < d.size()) {
    const uint8_t b = d[p];
    if (b < 0x60) {
      ++p;
      continue;
    }
    size_t sz;
    if (b == 0x60) {
      if (p + 3 > d.size()) return 0;
      sz = size_t(d[p + 1]) | size_t(d[p + 2]) << 8, p += 3;
    } else {
      sz = size_t(b - 0x60), p += 1;
    }
    if (p + sz > d.size()) return 0;  // (not a frame stream as expected: left as it is)
    if (sz) {
      size_t q = 0, end = 0;
      if (!motp && (d[p] & 0x80)) q = p + 1, end = p + 1 + (d[p] & 0x7F);
      else if (motp && d[p] < 0x40) q = p + 1, end = p + 2 + d[p];
      end = std::min(end, d.size());
      while (q && q < end) {
        const uint8_t op = d[q], len = T[op];
        if (!len || q + len > end) break;
        if (op == 49 && len >= 3) at = q + 1;
        q += len;
      }
    }
    p += sz;
  }
  return at;
}

// Every motion id in a pac's YMKs / YMBs banks (all its entries, every level of their trees).
void CollectMotionIds(const Bytes& blob, std::vector<bool>& ids, int depth = 0) {
  const Bytes raw = svrfmt::Unpack(blob);
  if (raw.size() >= 0x114 && (!std::memcmp(raw.data(), "YMKs", 4) || !std::memcmp(raw.data(), "YMBs", 4))) {
    const uint32_t n = Le32(&raw[0x110]);
    for (uint32_t i = 0; i < n && 0x114 + 16 * size_t(i) + 4 <= raw.size(); ++i) ids[Le16(&raw[0x114 + 16 * i + 2])] = true;
    return;
  }
  std::vector<svrfmt::PachEntry> kids;
  if (depth < 6 && svrfmt::PachRead(raw, kids))
    for (const auto& k : kids) CollectMotionIds(k.data, ids, depth + 1);
}

bool YmbsInsert(Bytes& raw, const std::vector<Motion>& add, size_t& added);

// Inserts the motions (keys the bank lacks) and lays the data out in
// directory order. False if the bank can't take them (not YMKs, unsorted).
bool BankInsert(Bytes& raw, const std::vector<Motion>& add, size_t& added) {
  if (raw.size() >= 0x114 && !std::memcmp(raw.data(), "YMBs", 4)) return YmbsInsert(raw, add, added);
  if (raw.size() < 0x114 || std::memcmp(raw.data(), "YMKs", 4)) return false;
  const uint32_t n = Le32(&raw[0x110]);
  const size_t base = 0x114 + size_t(n) * 16;
  if (base > raw.size() || n == 0) return false;
  struct E {
    uint8_t y, x;
    uint16_t id;
    int64_t off;  // -1: new
    uint32_t frames, rt;
    const uint8_t* data;
    size_t size;
  };
  std::vector<E> ents(n);
  std::vector<uint32_t> offs;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* d = &raw[0x114 + 16 * i];
    ents[i] = {d[0], d[1], Le16(d + 2), Le32(d + 4), Le32(d + 8), Le32(d + 12), nullptr, 0};
    offs.push_back(uint32_t(ents[i].off));
  }
  std::sort(offs.begin(), offs.end());
  offs.erase(std::unique(offs.begin(), offs.end()), offs.end());
  for (auto& e : ents) {
    const auto it = std::upper_bound(offs.begin(), offs.end(), uint32_t(e.off));
    // (a bank's closing sentinel, id 32767, can point past the data -
    // MVMT/SPE2: it has none)
    const size_t data = raw.size() - base;
    const size_t end = std::min<size_t>(it == offs.end() ? data : *it, data);
    const size_t off = std::min<size_t>(size_t(e.off), data);
    e.data = raw.data() + base + off;
    e.size = end > off ? end - off : 0;
  }
  for (uint32_t i = 0; i + 1 < n; ++i)
    if (ents[i].off > ents[i + 1].off) return false;
  std::map<uint32_t, int> rts;
  for (const auto& e : ents) ++rts[e.rt];
  const uint32_t rt = std::max_element(rts.begin(), rts.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
  std::vector<uint32_t> keys;
  std::set<uint32_t> present;
  for (const auto& e : ents) keys.push_back(Key(e.id, e.x, e.y)), present.insert(keys.back());
  std::vector<const Motion*> sorted;
  for (const auto& m : add) sorted.push_back(&m);
  std::stable_sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return Key(a->id, a->x, a->y) < Key(b->id, b->x, b->y); });
  added = 0;
  std::vector<std::unique_ptr<Bytes>> fixed;  // (copies whose end chain was cleared: ents point into them)
  for (const Motion* m : sorted) {
    const uint32_t k = Key(m->id, m->x, m->y);
    if (present.count(k)) continue;
    // (above the bank's sentinel: that motion is left out - before, the whole bank was, every pack's motions in it
    // with it: one ported move on record 17013 in MOT/BM00/0, whose sentinel is 16000, took the bank's other
    // packs' moves away too)
    if (m->id >= ents.back().id) {
      REXLOG_WARN("[svr2011] move packs: {}: motion {} x {} y {} - id past this bank's last ({}), left out", m->pack,
                  m->id, m->x, m->y, ents.back().id);
      if (m->y <= 1) {
        std::lock_guard lock(g_motionless_mutex);
        g_left_out.insert(m->id);
      }
      continue;
    }
    size_t pos = 0;
    while (pos < keys.size() && keys[pos] <= k) ++pos;
    if (pos && keys[pos - 1] > k) return false;
    const uint8_t* data = m->data.data();
    // (its follow-up names a move of its own pack that plays on another id: that id - MovedIds; as the tool's renumber,
    // the last op 49 of a track below 50)
    if (m->moved && m->y < 50) {
      if (const size_t at = EndChainAt(m->data, &raw[0x10], m->motp))
        if (const auto it = m->moved->find(Le16(&m->data[at])); it != m->moved->end()) {
          fixed.push_back(std::make_unique<Bytes>(m->data));
          PutLe16(fixed.back()->data() + at, it->second.to);
          data = fixed.back()->data();
        }
    }
    if (!g_known_motions.empty()) {
      if (const size_t at = EndChainAt(m->data, &raw[0x10], m->motp)) {
        const uint16_t next = Le16(data + at);
        if (next && next < 20000 && m->y < 50 && !g_known_motions[next]) {  // (y 50+ / higher ids: not read as this layout)
          fixed.push_back(std::make_unique<Bytes>(m->data));
          PutLe16(fixed.back()->data() + at, 0);
          data = fixed.back()->data();
          REXLOG_WARN("[svr2011] move packs: {}: motion {} x {} y {} goes on to motion {}, which neither the game nor "
                      "a pack has - cleared (the game's own follow-up instead of none)", m->pack, m->id, m->x, m->y, next);
        }
      }
    }
    keys.insert(keys.begin() + long(pos), k);
    ents.insert(ents.begin() + long(pos), E{m->y, m->x, m->id, -1, m->frames, rt, data, m->data.size()});
    present.insert(k);
    ++added;
  }
  if (!added) return true;
  Bytes body, dir;
  int64_t last_old = -2;
  uint32_t last_new = 0;
  for (const auto& e : ents) {
    uint32_t off;
    if (e.off >= 0 && e.off == last_old) {
      off = last_new;  // (neighbours sharing one block keep sharing it)
    } else {
      off = uint32_t(body.size());
      body.insert(body.end(), e.data, e.data + e.size);
    }
    last_old = e.off, last_new = off;
    uint8_t d[16];
    d[0] = e.y, d[1] = e.x;
    PutLe16(d + 2, e.id);
    svrfmt::PutLe32(d + 4, off);
    svrfmt::PutLe32(d + 8, e.frames);
    svrfmt::PutLe32(d + 12, e.rt);
    dir.insert(dir.end(), d, d + 16);
  }
  Bytes out(raw.begin(), raw.begin() + 0x110);
  svrfmt::AppLe32(out, uint32_t(ents.size()));
  svrfmt::App(out, dir);
  svrfmt::App(out, body);
  raw = std::move(out);
  return true;
}

// A YMBs bank (re_charmodel.md): the same directory, then a database - u32,
// a 20-byte header per motion (same order), the data - with the directory
// offsets counted from the database. New motions bring their header.
bool YmbsInsert(Bytes& raw, const std::vector<Motion>& add, size_t& added) {
  const uint32_t n = Le32(&raw[0x110]);
  const size_t db = 0x114 + size_t(n) * 16;
  if (n == 0 || db + 4 + 20 * size_t(n) > raw.size()) return false;
  struct E {
    uint8_t y, x;
    uint16_t id;
    int64_t off;  // (from the database; -1: new)
    uint32_t frames, rt;
    const uint8_t* hdr;
    const uint8_t* data;
    size_t size;
  };
  const size_t data_size = raw.size() - db;
  std::vector<E> ents(n);
  std::vector<uint32_t> offs;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* d = &raw[0x114 + 16 * i];
    ents[i] = {d[0], d[1], Le16(d + 2), Le32(d + 4), Le32(d + 8), Le32(d + 12), &raw[db + 4 + 20 * i], nullptr, 0};
    offs.push_back(uint32_t(ents[i].off));
  }
  std::sort(offs.begin(), offs.end());
  offs.erase(std::unique(offs.begin(), offs.end()), offs.end());
  for (auto& e : ents) {
    const auto it = std::upper_bound(offs.begin(), offs.end(), uint32_t(e.off));
    const size_t end = std::min<size_t>(it == offs.end() ? data_size : *it, data_size);
    const size_t off = std::min<size_t>(size_t(e.off), data_size);
    e.data = raw.data() + db + off;
    e.size = end > off ? end - off : 0;
  }
  std::map<uint32_t, int> rts;
  for (const auto& e : ents) ++rts[e.rt];
  const uint32_t rt = std::max_element(rts.begin(), rts.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
  std::vector<uint32_t> keys;
  std::set<uint32_t> present;
  for (const auto& e : ents) keys.push_back(Key(e.id, e.x, e.y)), present.insert(keys.back());
  for (size_t i = 0; i + 1 < keys.size(); ++i)
    if (keys[i] > keys[i + 1]) return false;
  std::vector<const Motion*> sorted;
  for (const auto& m : add) sorted.push_back(&m);
  std::stable_sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return Key(a->id, a->x, a->y) < Key(b->id, b->x, b->y); });
  added = 0;
  for (const Motion* m : sorted) {
    const uint32_t k = Key(m->id, m->x, m->y);
    if (present.count(k) || m->hdr.size() != 20) continue;
    // (above the bank's sentinel: that motion is left out - before, the whole bank was, every pack's motions in it
    // with it: one ported move on record 17013 in MOT/BM00/0, whose sentinel is 16000, took the bank's other
    // packs' moves away too)
    if (m->id >= ents.back().id) {
      REXLOG_WARN("[svr2011] move packs: {}: motion {} x {} y {} - id past this bank's last ({}), left out", m->pack,
                  m->id, m->x, m->y, ents.back().id);
      if (m->y <= 1) {
        std::lock_guard lock(g_motionless_mutex);
        g_left_out.insert(m->id);
      }
      continue;
    }
    // Appended after the stock entries (before the end mark), never between
    // them: the game keeps YMBs motions by their place in the bank, so one put
    // in front shifted every stock motion after it - any superstar's Camel
    // Clutch 2 (21450) then read another motion's data and crashed once
    // Sabu's ported camel clutch (5962) went in ahead of it.
    size_t pos = keys.size();
    while (pos > 0 && ents[pos - 1].id == ents.back().id) --pos;
    keys.insert(keys.begin() + long(pos), k);
    ents.insert(ents.begin() + long(pos), E{m->y, m->x, m->id, -1, m->frames, rt, m->hdr.data(), m->data.data(), m->data.size()});
    present.insert(k);
    ++added;
  }
  if (!added) return true;
  const size_t start = 4 + 20 * ents.size();  // (the data's offset in the new database)
  Bytes body, dir, hdrs;
  int64_t last_old = -2;
  uint32_t last_new = 0;
  for (const auto& e : ents) {
    uint32_t off;
    if (e.off >= 0 && e.off == last_old) {
      off = last_new;  // (neighbours sharing one block keep sharing it)
    } else {
      off = uint32_t(start + body.size());
      body.insert(body.end(), e.data, e.data + e.size);
    }
    last_old = e.off, last_new = off;
    uint8_t d[16];
    d[0] = e.y, d[1] = e.x;
    PutLe16(d + 2, e.id);
    svrfmt::PutLe32(d + 4, off);
    svrfmt::PutLe32(d + 8, e.frames);
    svrfmt::PutLe32(d + 12, e.rt);
    dir.insert(dir.end(), d, d + 16);
    hdrs.insert(hdrs.end(), e.hdr, e.hdr + 20);
  }
  Bytes out(raw.begin(), raw.begin() + 0x110);
  svrfmt::AppLe32(out, uint32_t(ents.size()));
  svrfmt::App(out, dir);
  // (the database's word: the header size << 16 | the motion count - stock
  // 0x140138 for 312 - the new count, not the old one)
  svrfmt::AppLe32(out, (Le32(&raw[db]) & 0xFFFF0000u) | uint32_t(ents.size() & 0xFFFF));
  svrfmt::App(out, hdrs);
  svrfmt::App(out, body);
  raw = std::move(out);
  return true;
}

// ---- PACH trees

Bytes Repack(const Bytes& raw, bool was_bpe) { return was_bpe ? svrfmt::BpeEncode(raw) : raw; }

// Applies `edit` to the descendant of `blob` at child ids `path` (each level
// re-packed as it was). False if a level is missing.
template <typename F>
bool EditTree(Bytes& blob, const std::vector<uint32_t>& path, size_t depth, F&& edit) {
  const bool bpe = svrfmt::IsBpe(blob);
  Bytes raw = svrfmt::Unpack(blob);
  if (depth == path.size()) {
    if (!edit(raw)) return false;
    blob = Repack(raw, bpe);
    return true;
  }
  std::vector<svrfmt::PachEntry> kids;
  if (!svrfmt::PachRead(raw, kids)) return false;
  bool done = false;
  for (auto& k : kids)
    if (k.id == path[depth]) done = EditTree(k.data, path, depth + 1, edit);
  if (!done) return false;
  blob = Repack(svrfmt::PachWrite(kids), bpe);
  return true;
}

// ---- record tables (misc.pac)

uint32_t RecKey(const uint8_t* r) { return uint32_t(Le16(r)) << 16 | uint32_t(r[2]) << 8 | r[3]; }

// Inserts records (header of `head` bytes, `size`-byte records, count u32 at
// +4) in move id order (after the id's own records; appended only if the
// table isn't in id order); keys (id, x, b3) present stay. The game finds a
// record by a binary search on the u16 id alone (sub_826A4960): its tables
// are sorted by id, not always by the whole key (EXH group 16 has 845/0/1
// before 845/0/0), and records appended there after the last id - ported
// strikes - left them and every later stock id unfound: no hit reaction or
// impact sound (2.0.4 report, the SvR2010 superstars' strikes).
void InsertRecords(Bytes& t, size_t head, size_t size, std::vector<Bytes> add, Bytes* pool = nullptr,
                   std::vector<Bytes>* events = nullptr) {
  const uint32_t n = Le32(&t[4]);
  std::vector<Bytes> recs;
  for (uint32_t i = 0; i < n; ++i) recs.emplace_back(t.begin() + long(head + i * size), t.begin() + long(head + (i + 1) * size));
  Bytes tail(t.begin() + long(head + n * size), t.end());
  bool sorted = true;
  for (size_t i = 0; i + 1 < recs.size(); ++i) sorted &= Le16(recs[i].data()) <= Le16(recs[i + 1].data());
  std::set<uint32_t> have;
  for (const auto& r : recs) have.insert(RecKey(r.data()));
  for (size_t a = 0; a < add.size(); ++a) {
    Bytes r = add[a];
    if (have.count(RecKey(r.data()))) continue;
    if (pool && events) {  // (an event record: its events appended to the pool)
      PutLe16(&r[8], uint16_t(tail.size() / 4));
      r[10] = uint8_t((*events)[a].size() / 4);
      svrfmt::App(tail, (*events)[a]);
    }
    have.insert(RecKey(r.data()));
    if (!sorted) {
      recs.push_back(r);
      continue;
    }
    size_t pos = 0;
    while (pos < recs.size() && Le16(recs[pos].data()) <= Le16(r.data())) ++pos;
    recs.insert(recs.begin() + long(pos), r);
  }
  Bytes out(t.begin(), t.begin() + long(head));
  svrfmt::PutLe32(&out[4], uint32_t(recs.size()));
  for (const auto& r : recs) svrfmt::App(out, r);
  svrfmt::App(out, tail);
  t = std::move(out);
}

// One WAZA/DATA child (a PACH of groups) with the pack's records added.
bool EditGroups(Bytes& child, const std::vector<Record>& recs, int kind) {
  std::map<uint32_t, std::vector<const Record*>> by;
  for (const auto& r : recs) by[r.group].push_back(&r);
  if (by.empty()) return true;
  const bool bpe = svrfmt::IsBpe(child);
  std::vector<svrfmt::PachEntry> groups;
  if (!svrfmt::PachRead(svrfmt::Unpack(child), groups)) return false;
  for (auto& g : groups) {
    auto it = by.find(g.id);
    if (it == by.end()) continue;
    const bool gb = svrfmt::IsBpe(g.data);
    Bytes t = svrfmt::Unpack(g.data);
    std::vector<Bytes> add, events;
    for (const Record* r : it->second) add.push_back(r->rec), events.push_back(r->events);
    if (kind == 0 && t.size() >= 8 && !std::memcmp(t.data(), "EXH", 4)) InsertRecords(t, 8, 36, add);
    else if (kind == 1 && t.size() >= 8 && Le32(t.data()) == 16) InsertRecords(t, 8, 16, add, &t, &events);
    else if (kind == 2 && t.size() >= 8 && !std::memcmp(t.data(), "MBD", 4)) InsertRecords(t, 8, 8, add);
    else continue;
    g.data = Repack(t, gb);
  }
  child = Repack(svrfmt::PachWrite(groups), bpe);
  return true;
}

// ---- EPAC streaming

struct TocEntry {
  std::string type, name;
  uint32_t sector, size256;
};

bool ReadToc(std::ifstream& f, Bytes& head, std::vector<TocEntry>& toc) {
  head.resize(0x4000);
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(head.data()), 0x4000) ||
      (std::memcmp(head.data(), "EPAC", 4) && std::memcmp(head.data(), "EPK8", 4)))
    return false;
  // (EPK8 - a model pac, evt\Nyujyo*.pac: u16 count * 4 and 16-byte entries with 8-character names; BuildEntryPac)
  const bool epk8 = !std::memcmp(head.data(), "EPK8", 4);
  const size_t nl = epk8 ? 8 : 4, el = nl + 8;
  for (size_t p = 0x800; p + 12 <= 0x4000 && Le32(&head[p]);) {
    const std::string type(reinterpret_cast<char*>(&head[p]), 4);
    const uint32_t cnt = epk8 ? Le16(&head[p + 4]) / 4 : Le32(&head[p + 4]) / 3;
    p += 12;
    for (uint32_t i = 0; i < cnt && p + el <= 0x4000; ++i, p += el)
      toc.push_back({type, std::string(reinterpret_cast<char*>(&head[p]), nl), Le32(&head[p + nl]), Le32(&head[p + nl + 4])});
  }
  return true;
}

// <dst>.part, written whole, in place of dst: a game starting meanwhile never reads half a pac, and an
// overlay entry that is a hard link to a game file is replaced, never written through.
fs::path Part(const fs::path& dst) {
  fs::path p = dst;
  p += ".part";
  return p;
}
bool Commit(const fs::path& part, const fs::path& dst) {
  std::error_code ec;
  fs::rename(part, dst, ec);
  if (ec) {
    REXLOG_WARN("[svr2011] move packs: cannot replace {} ({})", dst.string(), ec.message());
    fs::remove(part, ec);
    return false;
  }
  return true;
}

// `data` as `dst` through its .part, only when written whole (a full disk: the old file - or none - stays, never a
// short one).
bool WriteWhole(const fs::path& dst, const Bytes& data) {
  const fs::path part = Part(dst);
  bool ok;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    out.close();
    ok = bool(out);
  }
  if (!ok) {
    std::error_code ec;
    fs::remove(part, ec);
    REXLOG_WARN("[svr2011] move packs: cannot write {}", dst.string());
    return false;
  }
  return Commit(part, dst);
}

// Writes `src` to `dst` with the entries in `changed` ("TYPE/NAME") replaced,
// laid out as svrfmt::EpacWrite does.
bool WritePacTo(const fs::path& src, const fs::path& dst, const std::map<std::string, Bytes>& changed);
bool WritePac(const fs::path& src, const fs::path& dst, const std::map<std::string, Bytes>& changed) {
  const fs::path part = Part(dst);
  if (!WritePacTo(src, part, changed)) {
    std::error_code ec;
    fs::remove(part, ec);
    return false;
  }
  return Commit(part, dst);
}
bool WritePacTo(const fs::path& src, const fs::path& dst, const std::map<std::string, Bytes>& changed) {
  std::ifstream in(src, std::ios::binary);
  Bytes head;
  std::vector<TocEntry> toc;
  if (!in || !ReadToc(in, head, toc)) return false;
  in.seekg(0, std::ios::end);
  const uint64_t src_size = uint64_t(in.tellg());
  uint64_t src_data_end = 0x4000 + uint64_t(Le32(&head[8]));
  std::ofstream out(dst, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  Bytes zeros(0x800, 0);
  out.write(reinterpret_cast<char*>(head.data()), 0x4000);  // (the table is rewritten at the end)
  uint64_t pos = 0;  // within the data
  Bytes newtoc;
  std::string group;
  size_t group_at = 0;
  std::vector<char> buf(1 << 20);
  for (size_t i = 0; i < toc.size(); ++i) {
    const auto& e = toc[i];
    if (e.type != group) {
      group = e.type;
      group_at = newtoc.size();
      svrfmt::AppName(newtoc, e.type, 4);
      svrfmt::AppLe32(newtoc, 0);
      svrfmt::AppLe32(newtoc, 0);
    }
    svrfmt::PutLe32(&newtoc[group_at + 4], Le32(&newtoc[group_at + 4]) + 3);
    if (pos % 0x800) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x800 - pos % 0x800)), pos += 0x800 - pos % 0x800;
    svrfmt::AppName(newtoc, e.name, 4);
    svrfmt::AppLe32(newtoc, uint32_t(pos / 0x800));
    const auto it = changed.find(e.type + "/" + e.name);
    uint64_t size;
    if (it != changed.end()) {
      out.write(reinterpret_cast<const char*>(it->second.data()), std::streamsize(it->second.size()));
      size = it->second.size();
    } else {
      size = uint64_t(e.size256) * 0x100;
      in.seekg(std::streamoff(0x4000 + uint64_t(e.sector) * 0x800));
      for (uint64_t left = size; left;) {
        svr2011::KeepWindowAlive();  // (a big pac or bank takes seconds: the window keeps answering)
        const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
        if (!in.read(buf.data(), std::streamsize(n))) return false;
        out.write(buf.data(), std::streamsize(n));
        left -= n;
      }
    }
    svrfmt::AppLe32(newtoc, uint32_t((size + 0xFF) / 0x100));
    pos += size;
    if (pos % 0x100) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x100 - pos % 0x100)), pos += 0x100 - pos % 0x100;
  }
  if (pos % 0x800) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x800 - pos % 0x800)), pos += 0x800 - pos % 0x800;
  // the packer's footer after the data, as the original has it
  if (src_data_end < src_size) {
    in.seekg(std::streamoff(src_data_end));
    std::vector<char> tail(size_t(src_size - src_data_end));
    if (in.read(tail.data(), std::streamsize(tail.size()))) out.write(tail.data(), std::streamsize(tail.size()));
  } else {
    out.write(reinterpret_cast<char*>(zeros.data()), 0x800);
  }
  newtoc.resize(0x3800, 0);
  std::memcpy(&head[0x800], newtoc.data(), 0x3800);
  svrfmt::PutLe32(&head[8], uint32_t(pos));
  out.seekp(0);
  out.write(reinterpret_cast<char*>(head.data()), 0x4000);
  out.close();
  return bool(out);
}

// ---- EPK8 (evt\Nyujyo*.pac): pacentry entries added
// Table at 0x800-0x4000: groups {4CC, u16 count * 4, u16 1, u32 0} each followed
// by 16-byte entries {char name[8] (space padded), u32 sector (0x800 units from
// 0x4000), u32 size / 0x100}; header +4 = the table's size, +8 = the data's.
// Names are numbers kept in numeric order, "65535" (an end mark) last. The
// added entries are BPE-packed as the game's are.

// A pac list name ("evt\nyujyo5.pac") as a path on this system (Android: '/').
fs::path PacPath(std::string pac) {
  std::replace(pac.begin(), pac.end(), '\\', '/');
  return fs::u8path(pac);
}

uint64_t Epk8Order(const std::string& name) {
  const std::string n = name.substr(0, name.find(' '));
  if (n == "65535") return ~0ull;
  return n.empty() || n.find_first_not_of("0123456789") != std::string::npos ? ~0ull - 1 : std::stoull(n);
}

bool BuildEntryPacFile(const fs::path& src, const fs::path& dst, const std::string& pac,
                       const std::map<std::string, Bytes>& add);
bool BuildEntryPac(const fs::path& game, const fs::path& overlay, const std::string& pac,
                   const std::map<std::string, Bytes>& add) {
  return BuildEntryPacFile(game / "pac" / PacPath(pac), overlay / PacPath(pac), pac, add);
}
// (src: the game's pac, or a DLC package's - DlcCopy entries; dst: its copy with the entries)
bool BuildEntryPacFile(const fs::path& src, const fs::path& dst, const std::string& pac,
                       const std::map<std::string, Bytes>& add) {
  std::ifstream in(src, std::ios::binary);
  Bytes head(0x4000);
  if (!in || !in.read(reinterpret_cast<char*>(head.data()), 0x4000) ||
      (std::memcmp(head.data(), "EPK8", 4) && std::memcmp(head.data(), "EPAC", 4))) {
    REXLOG_WARN("[svr2011] move packs: {} is not an EPK8 / EPAC pac", pac);
    return false;
  }
  // EPAC (prtcls.pac: an entrance's pyro PCE6/LPE6 <0NNN>): groups {4CC, u32 count * 3, u32 0},
  // 12-byte entries {char name[4], u32 sector, u32 size / 0x100}; added entries are packed only
  // when the group's own are (prtcls.pac's are plain PACH)
  const bool epac = !std::memcmp(head.data(), "EPAC", 4);
  const size_t name_len = epac ? 4 : 8, ent_len = name_len + 8;
  struct E {
    std::string name;
    uint32_t sector = 0, size256 = 0;
    const Bytes* data = nullptr;  // (an added entry, packed)
  };
  struct G {
    std::string type;
    Bytes extra;
    std::vector<E> ents;
  };
  std::vector<G> groups;
  for (size_t q = 0x800; q + 12 <= 0x4000 && Le32(&head[q]);) {
    G g;
    g.type.assign(reinterpret_cast<char*>(&head[q]), 4);
    const uint32_t n = epac ? Le32(&head[q + 4]) / 3 : Le16(&head[q + 4]) / 4;
    g.extra.assign(head.begin() + long(q + (epac ? 8 : 6)), head.begin() + long(q + 12));
    q += 12;
    for (uint32_t i = 0; i < n && q + ent_len <= 0x4000; ++i, q += ent_len)
      g.ents.push_back({std::string(reinterpret_cast<char*>(&head[q]), name_len), Le32(&head[q + name_len]),
                        Le32(&head[q + name_len + 4])});
    groups.push_back(std::move(g));
  }
  std::map<std::string, Bytes> packed;
  for (const auto& [key, raw] : add) {
    const std::string type = key.substr(0, 4), name = (key.substr(5) + "        ").substr(0, name_len);
    auto g = std::find_if(groups.begin(), groups.end(), [&](const G& x) { return x.type == type; });
    if (g == groups.end()) {
      REXLOG_WARN("[svr2011] move packs: {} has no group {}", pac, type);
      continue;
    }
    bool bpe = !epac;
    auto e = std::find_if(g->ents.begin(), g->ents.end(), [&](const E& x) { return x.name == name; });
    // (stored as the group's own entries are: evt's EPK8 entries are BPE-packed, a
    // model pac's EMD entries plain PACHs - BPE-packed, the game couldn't load one. The
    // entry it replaces, else the first numbered one: evtobj.pac's LIST is packed, its
    // props plain PACHs, read in place - a packed prop crashed the entrance)
    auto like = e != g->ents.end() ? e : std::find_if(g->ents.begin(), g->ents.end(), [](const E& x) {
      return Epk8Order(x.name) < ~0ull - 1;
    });
    if (like == g->ents.end()) like = g->ents.begin();
    if (like != g->ents.end()) {
      char magic[4] = {};
      in.seekg(std::streamoff(0x4000 + uint64_t(like->sector) * 0x800));
      bpe = in.read(magic, 4) && !std::memcmp(magic, "BPE ", 4);
      in.clear();
    }
    const Bytes& data = packed[key] = bpe ? svrfmt::BpeEncode(raw) : raw;
    if (e != g->ents.end()) {
      e->data = &data;
      continue;
    }
    // a new name goes in among the numbers, before the first greater one (else after the last): the
    // other entries keep their places (evtobj.pac: LIST first, F000.. after the numbers; EPK8: "65535" last)
    const uint64_t order = Epk8Order(name);
    auto at = g->ents.end();
    for (auto it = g->ents.begin(); it != g->ents.end(); ++it) {
      const uint64_t o = Epk8Order(it->name);
      if (o >= ~0ull - 1 && o != ~0ull) continue;  // (a name that isn't a number)
      if (o > order) {
        at = it;
        break;
      }
      at = std::next(it);
    }
    g->ents.insert(at, {name, 0, 0, &data});
  }
  in.seekg(0, std::ios::end);
  const uint64_t src_size = uint64_t(in.tellg()), src_end = 0x4000 + uint64_t(Le32(&head[8]));
  std::error_code ec;
  fs::create_directories(dst.parent_path(), ec);
  const fs::path part = Part(dst);
  std::ofstream out(part, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(reinterpret_cast<char*>(head.data()), 0x4000);  // (the table is rewritten at the end)
  Bytes table, zeros(0x800, 0);
  std::vector<char> buf(1 << 20);
  uint64_t pos = 0;
  for (const auto& g : groups) {
    svrfmt::AppName(table, g.type, 4);
    if (epac) svrfmt::AppLe32(table, uint32_t(g.ents.size() * 3));
    else table.push_back(uint8_t(g.ents.size() * 4)), table.push_back(uint8_t(g.ents.size() * 4 >> 8));
    table.insert(table.end(), g.extra.begin(), g.extra.end());
    for (const auto& e : g.ents) {
      if (pos % 0x800) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x800 - pos % 0x800)), pos += 0x800 - pos % 0x800;
      table.insert(table.end(), e.name.begin(), e.name.end());
      svrfmt::AppLe32(table, uint32_t(pos / 0x800));
      uint64_t size;
      if (e.data) {
        out.write(reinterpret_cast<const char*>(e.data->data()), std::streamsize(e.data->size()));
        size = e.data->size();
      } else {
        size = uint64_t(e.size256) * 0x100;
        in.seekg(std::streamoff(0x4000 + uint64_t(e.sector) * 0x800));
        for (uint64_t left = size; left;) {
          svr2011::KeepWindowAlive();  // (a big pac or bank takes seconds: the window keeps answering)
          const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
          if (!in.read(buf.data(), std::streamsize(n))) return false;
          out.write(buf.data(), std::streamsize(n));
          left -= n;
        }
      }
      svrfmt::AppLe32(table, uint32_t((size + 0xFF) / 0x100));
      pos += size;
      if (pos % 0x100) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x100 - pos % 0x100)), pos += 0x100 - pos % 0x100;
    }
  }
  if (table.size() > 0x3800) {
    REXLOG_WARN("[svr2011] move packs: {}: too many entries for the table", pac);
    return false;
  }
  if (pos % 0x800) out.write(reinterpret_cast<char*>(zeros.data()), std::streamsize(0x800 - pos % 0x800)), pos += 0x800 - pos % 0x800;
  if (src_end < src_size) {  // (the packer's footer, as the original has it)
    in.seekg(std::streamoff(src_end));
    std::vector<char> tail(size_t(src_size - src_end));
    if (in.read(tail.data(), std::streamsize(tail.size()))) out.write(tail.data(), std::streamsize(tail.size()));
  } else {
    out.write(reinterpret_cast<char*>(zeros.data()), 0x800);
  }
  const uint32_t table_size = uint32_t(table.size());
  table.resize(0x3800, 0);
  std::memcpy(&head[0x800], table.data(), 0x3800);
  svrfmt::PutLe32(&head[4], table_size);
  svrfmt::PutLe32(&head[8], uint32_t(pos));
  out.seekp(0);
  out.write(reinterpret_cast<char*>(head.data()), 0x4000);
  out.close();
  if (!out) {
    fs::remove(part, ec);
    return false;
  }
  if (!Commit(part, dst)) return false;
  REXLOG_INFO("[svr2011] move packs: {}: {} entries added or replaced", pac, add.size());
  return true;
}

// An entrance script (EVP?: "0FOP", big-endian; object count +0x40 low half, table at +0x48 + 8, 32-byte
// objects {u32 idx, u32 model, u32 type x2, ...}): its props (type 00000100 0) on an added evtobj id
// moved to the game's (propfallback). -> how many.
int FallBackProps(Bytes& d, const std::map<uint32_t, uint32_t>& fallback) {
  const auto be32 = [&](size_t o) { return uint32_t(d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]); };
  if (d.size() < 0x4C || std::memcmp(d.data(), "0FOP", 4)) return 0;
  const uint32_t n = be32(0x40) & 0xFFFF;
  const size_t t = size_t(be32(0x48)) + 8;
  int moved = 0;
  for (uint32_t i = 0; i < n && t + 32 * (i + 1) <= d.size(); ++i) {
    const size_t q = t + 32 * i;
    const auto f = fallback.find(be32(q + 4));
    if (f == fallback.end() || be32(q + 8) != 0x100 || be32(q + 12) != 0) continue;
    for (int k = 0; k < 4; ++k) d[q + 4 + k] = uint8_t(f->second >> (24 - 8 * k));
    ++moved;
  }
  return moved;
}

bool ReadEntry(const fs::path& pac, const std::string& type_name, Bytes& out) {
  std::ifstream in(pac, std::ios::binary);
  Bytes head;
  std::vector<TocEntry> toc;
  if (!in || !ReadToc(in, head, toc)) return false;
  for (const auto& e : toc)
    if (e.type + "/" + e.name == type_name) {
      out.resize(size_t(e.size256) * 0x100);
      in.seekg(std::streamoff(0x4000 + uint64_t(e.sector) * 0x800));
      return bool(in.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size())));
    }
  return false;
}

// Two packs with the same motion key: the first read is used (packs are read
// in path order - Mods\Moves\<pack> before Mods\Superstars\<mod>\moves, then
// A-Z), the other is ignored. Copies that are the same (one ported move in
// several superstar mods) are normal; different ones are logged, once per
// pair of packs, with the move ids: an old exported move pack can hide a
// mod's fixed motion that way.
void WarnOverrides(const Packs& p) {
  std::map<std::pair<std::string, std::string>, std::set<uint16_t>> diff;  // (used, ignored) -> move ids
  for (const auto& [pac, entries] : p.motions)
    for (const auto& [type_name, banks] : entries)
      for (const auto& [path, motions] : banks) {
        std::map<uint32_t, const Motion*> first;
        for (const Motion& m : motions) {
          const auto [it, fresh] = first.emplace(Key(m.id, m.x, m.y), &m);
          if (!fresh && it->second->pack != m.pack && it->second->data != m.data)
            diff[{it->second->pack, m.pack}].insert(m.id);
        }
      }
  for (const auto& [packs, ids] : diff) {
    std::string list;
    for (uint16_t id : ids) list += (list.empty() ? "" : " ") + std::to_string(id);
    REXLOG_WARN("[svr2011] move packs: \"{}\" and \"{}\" carry different motions for moves {}: \"{}\"'s are used",
                packs.first, packs.second, list, packs.first);
  }
}

// ---- building

using MotionEntries = std::map<std::string, std::map<std::vector<uint32_t>, std::vector<Motion>>>;

// src with the packs' motions in its banks, to dst. dlc: a DLC's copy of the pac (only some of its entries:
// the others aren't looked for). *changed_entries: the entries it has of those the packs add.
bool BuildMotionFile(const fs::path& src, const fs::path& dst, const std::string& pac, const MotionEntries& entries,
                     bool dlc = false, size_t* changed_entries = nullptr) {
  std::map<std::string, Bytes> changed;
  size_t total = 0;
  for (const auto& [type_name, banks] : entries) {
    Bytes stock;
    if (!ReadEntry(src, type_name, stock)) {
      if (!dlc) REXLOG_WARN("[svr2011] move packs: {} has no {}", pac, type_name);
      continue;
    }
    // A per-wrestler bank (MOT/RR00-03, RB00: read into the 20 MB file cache for every wrestler) is kept within the
    // cache: past it every wrestler's copy took the fallback memory and a Royal Rumble or the RTWM druid battle royal
    // ran out (reports 74b75f, 07ff7b). Moves are left out whole, the last-read pack's new ones first (an id the
    // stock bank has is never one: a pack can't add to it there), until the bank fits; they join g_left_out like a
    // motion past a bank's last id (g_motionless: a mod's slot keeps its base's move). Test aid
    // SVR2011_TEST_BANK_CAP_MB=<n>: the cap in MB instead (the cut seen with a small pack set).
    static const uint64_t cap = [] {
      const char* v = std::getenv("SVR2011_TEST_BANK_CAP_MB");
      return v && std::atoi(v) > 0 ? uint64_t(std::atoi(v)) << 20 : svrfmt::kFileCacheBytes;
    }();
    const bool capped = svrfmt::PerWrestlerBank(type_name);
    std::set<uint16_t> drop;
    Bytes blob;
    size_t type_added = 0;
    for (int pass = 0;; ++pass) {
      blob = stock, type_added = 0;
      for (const auto& [path, motions] : banks) {
        svr2011::KeepWindowAlive();  // (a big pac or bank takes seconds: the window keeps answering)
        std::vector<Motion> kept;
        if (!drop.empty())
          for (const Motion& m : motions)
            if (!drop.count(m.id)) kept.push_back(m);
        const std::vector<Motion>& use = drop.empty() ? motions : kept;
        size_t added = 0;
        if (!EditTree(blob, path, 0, [&](Bytes& raw) { return BankInsert(raw, use, added); })) {
          REXLOG_WARN("[svr2011] move packs: {} {}: bank not changed", pac, type_name);
          continue;
        }
        type_added += added;
      }
      if (!capped || blob.size() <= cap || pass >= 8) break;
      // (more to leave out: the excess and a margin, priced at each motion's data and its directory entry)
      std::vector<bool> in_stock(65536);
      CollectMotionIds(stock, in_stock);
      std::map<uint16_t, std::pair<size_t, uint64_t>> cost;  // id -> (first read at, bytes)
      size_t order = 0;
      for (const auto& [path, motions] : banks)
        for (const Motion& m : motions) {
          if (in_stock[m.id] || drop.count(m.id)) continue;
          auto [it, fresh] = cost.emplace(m.id, std::make_pair(order++, uint64_t(0)));
          it->second.second += m.data.size() + svrfmt::kBankEntryBytes;
        }
      std::vector<std::pair<size_t, uint16_t>> late;
      for (const auto& [id, c] : cost) late.emplace_back(c.first, id);
      std::sort(late.rbegin(), late.rend());
      const uint64_t excess = blob.size() - cap, need = excess + excess / 8 + 0x10000;
      uint64_t freed = 0;
      for (const auto& [at, id] : late) {
        if (freed >= need) break;
        drop.insert(id), freed += cost[id].second;
      }
      if (!freed) break;  // (nothing left to leave out)
    }
    if (!drop.empty()) {
      std::map<std::string, std::vector<uint16_t>> by_pack;
      for (const auto& [path, motions] : banks)
        for (const Motion& m : motions)
          if (drop.count(m.id)) {
            auto& v = by_pack[m.pack];
            if (v.empty() || v.back() != m.id) v.push_back(m.id);
          }
      {
        std::lock_guard lock(g_motionless_mutex);
        g_left_out.insert(drop.begin(), drop.end());
      }
      for (auto& [pack, ids] : by_pack) {
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        std::string list;
        for (uint16_t id : ids) list += (list.empty() ? "" : " ") + std::to_string(id);
        REXLOG_WARN("[svr2011] move packs: {} {} kept within the {} MB file cache - {}'s moves left out: {}", pac,
                    type_name, cap >> 20, pack, list);
        svr2011::StartupFailed(pack, "some of its moves are left out - the game's motion file is full (" + pac + ")");
      }
    }
    total += type_added;
    changed[type_name] = std::move(blob);
  }
  if (changed_entries) *changed_entries = changed.size();
  if (dlc && changed.empty()) return true;  // (none of the packs' banks in this DLC pac)
  // (mpsp.pac MOTP/GAME, 16.4 MB stock, is read whole into the file loader's cache - 20 MB, heap 16 - at the first
  // match: grown past it by packs' motions the match load hung there in 2.1.4.1, 21 Oct report; model_mem.cpp
  // gives it fallback memory now. The size in the log says so.)
  for (const auto& [type_name, blob] : changed)
    if (svrfmt::PerWrestlerBank(type_name) && blob.size() > svrfmt::kFileCacheBytes) {
      // (report 74b75f: read into the 20 MB cache for every wrestler - past it each copy takes the fallback memory
      // and a Royal Rumble ran out; svrfmt/cache_limits.h. Logged with the packs that add the most to it.)
      std::map<std::string, uint64_t> by_pack;
      std::set<uint32_t> seen;
      for (const auto& [path, motions] : entries.at(type_name))
        for (const Motion& m : motions)
          if (seen.insert(Key(m.id, m.x, m.y)).second) by_pack[m.pack] += m.data.size() + svrfmt::kBankEntryBytes;
      std::vector<std::pair<uint64_t, std::string>> top;
      for (const auto& [pack, bytes] : by_pack) top.emplace_back(bytes, pack);
      std::sort(top.rbegin(), top.rend());
      std::string list;
      for (size_t i = 0; i < top.size() && i < 5; ++i)
        list += fmt::format("{}\"{}\" {:.1f} MB", i ? ", " : "", top[i].second, top[i].first / 1048576.0);
      REXLOG_WARN("[svr2011] move packs: {} {} is {:.1f} MB - more than the game's {} MB file cache: every wrestler's "
                  "copy takes the fallback memory and a match with many wrestlers (a Royal Rumble) can run out; {:.1f} MB "
                  "too much. Most added by: {}",
                  pac, type_name, blob.size() / 1048576.0, svrfmt::kFileCacheBytes >> 20,
                  (blob.size() - svrfmt::kFileCacheBytes) / 1048576.0, list);
    } else if (blob.size() >= (16u << 20))
      REXLOG_INFO("[svr2011] move packs: {} {} is {:.1f} MB{}", pac, type_name, blob.size() / 1048576.0,
                  type_name == "MOTP/GAME" && blob.size() >= (19u << 20)
                      ? " - more than the game's 20 MB file cache can take beside the match's other files (it loads "
                        "from the fallback memory)"
                      : "");
  if (!WritePac(src, dst, changed)) return false;
  REXLOG_INFO("[svr2011] move packs: {}: {} motions added", pac, total);
  return true;
}

bool BuildMotionPac(const fs::path& game, const fs::path& overlay, const std::string& pac, const MotionEntries& entries) {
  return BuildMotionFile(game / "pac" / pac, overlay / pac, pac, entries);
}

// The game's own motion pacs: m.pac, mpsp.pac, then each DLC package's m* / mpsp* pacs (as DlcCopies finds them).
std::vector<fs::path> MotionPacs(const fs::path& game, const fs::path& dlc_root) {
  std::vector<fs::path> dlc;
  std::error_code ec;
  if (!dlc_root.empty() && fs::is_directory(dlc_root, ec))
    for (const auto& pkg : fs::directory_iterator(dlc_root, ec)) {
      std::error_code ec2;
      for (const auto& f : fs::directory_iterator(pkg.path() / "pac", ec2)) {
        const std::string n = svr2011::Lower(f.path().filename().string());
        if (f.is_regular_file(ec2) && n.size() > 4 && n.compare(n.size() - 4, 4, ".pac") == 0 &&
            (n == "m.pac" || n == "mpsp.pac" || n.rfind("m_dlc", 0) == 0 || n.rfind("mpsp_dlc", 0) == 0))
          dlc.push_back(f.path());
      }
    }
  std::sort(dlc.begin(), dlc.end());
  std::vector<fs::path> out = {game / "pac" / "m.pac", game / "pac" / "mpsp.pac"};
  out.insert(out.end(), dlc.begin(), dlc.end());
  return out;
}

std::string MotionStamp(const std::vector<fs::path>& pacs) {
  std::string s = "motion ids 1\n";
  for (const auto& p : pacs) {
    std::error_code ec;
    const uintmax_t size = fs::file_size(p, ec);
    if (ec) continue;
    s += p.filename().string() + " " + std::to_string(size) + " " +
         std::to_string(static_cast<long long>(fs::last_write_time(p, ec).time_since_epoch().count())) + "\n";
  }
  return s;
}

// Every motion id in those pacs' banks: each entry read whole - seconds (the merge does it anyway).
std::vector<bool> ReadMotionIds(const std::vector<fs::path>& pacs) {
  std::vector<bool> ids(0x10000, false);
  for (const auto& p : pacs) {
    std::ifstream in(p, std::ios::binary);
    Bytes head, blob;
    std::vector<TocEntry> toc;
    if (!in || !ReadToc(in, head, toc)) continue;
    for (const auto& e : toc) {
      svr2011::KeepWindowAlive();
      blob.resize(size_t(e.size256) * 0x100);
      in.seekg(std::streamoff(0x4000 + uint64_t(e.sector) * 0x800));
      if (in.read(reinterpret_cast<char*>(blob.data()), std::streamsize(blob.size()))) CollectMotionIds(blob, ids);
      else in.clear();
    }
  }
  return ids;
}

// motion_ids.bin: the stamp, then a bit per id (8 KB).
bool LoadMotionIds(const fs::path& file, const std::string& stamp, std::vector<bool>& ids) {
  Bytes b;
  if (!ReadAll(file, b) || b.size() != stamp.size() + 0x2000 || std::memcmp(b.data(), stamp.data(), stamp.size())) return false;
  ids.assign(0x10000, false);
  for (size_t i = 0; i < 0x10000; ++i) ids[i] = (b[stamp.size() + i / 8] >> (i % 8) & 1) != 0;
  return true;
}

void SaveMotionIds(const fs::path& file, const std::string& stamp, const std::vector<bool>& ids) {
  Bytes b(stamp.begin(), stamp.end());
  b.resize(stamp.size() + 0x2000, 0);
  for (size_t i = 0; i < 0x10000 && i < ids.size(); ++i)
    if (ids[i]) b[stamp.size() + i / 8] |= uint8_t(1u << (i % 8));
  WriteWhole(file, b);
}

void SetMotionIds(std::vector<bool> ids) {
  size_t n = 0;
  for (bool b : ids) n += b;
  if (n < 1000) ids.clear();  // (the game's motions not read: nothing judged)
  std::lock_guard lock(g_motionless_mutex);
  g_motion_ids = std::move(ids);
}

// The body motions an overlay merged before left_out.txt (an older build) left out - without merging again, which
// took minutes on a phone with many packs: only a body motion of 16000 and up can be past a bank's last (MOT/BM00's
// is 16000, the others' higher), so only the banks such a motion goes into are read, from the game's own pac as the
// merge reads them, for their last id. Nothing read without such motions.
std::set<uint16_t> LeftOutNow(const fs::path& game, const Packs& packs) {
  std::set<uint16_t> out;
  for (const auto& [pac, entries] : packs.motions)
    for (const auto& [type_name, banks] : entries) {
      Bytes blob;
      bool read = false;
      for (const auto& [path, motions] : banks) {
        if (std::none_of(motions.begin(), motions.end(), [](const Motion& m) { return m.y <= 1 && m.id >= 16000; }))
          continue;
        if (!read) {
          read = true;
          svr2011::KeepWindowAlive();
          if (!ReadEntry(game / "pac" / svr2011::Lower(pac), type_name, blob)) blob.clear();
        }
        if (blob.empty()) break;
        uint32_t last = 0;
        EditTree(blob, path, 0, [&](Bytes& raw) {  // (a look only: false leaves the entry as it is)
          if (raw.size() >= 0x114 && (!std::memcmp(raw.data(), "YMKs", 4) || !std::memcmp(raw.data(), "YMBs", 4))) {
            const uint32_t n = Le32(&raw[0x110]);
            if (n && 0x114 + size_t(n) * 16 <= raw.size()) last = Le16(&raw[0x114 + 16 * size_t(n - 1) + 2]);
          }
          return false;
        });
        if (!last) continue;
        for (const Motion& m : motions)
          if (m.y <= 1 && m.id >= last) out.insert(m.id);
      }
    }
  return out;
}

// MOVS/WAZE as in the file (little-endian: u32 255, u32 record count, 128
// u16 category counts, then 160-byte records from +272 - the first "* test
// motion *" - each with its category bits, u64s at +0 / +8, and its move id
// at +0x90): the packs' moves get their 16 bytes of bits, and the category
// counts are recounted. Those counts size the game's move lists (sub_8237BA68
// allocates by them, then writes every member): stock counts with new bits
// overran the lists and lost the ported moves at their ends. Returns the
// records set (-1: not that layout); *fixed: the counts changed.
int PatchWaze(uint8_t* w, size_t size, const std::map<uint16_t, Bytes>& waze, int* fixed,
              const std::map<uint16_t, std::string>& names = {}, const std::map<uint16_t, uint16_t>& copies = {}) {
  static const char kMark[] = "* test motion *";
  if (size < 272 + 160 || std::memcmp(w + 272 + 16, kMark, sizeof kMark - 1)) return -1;
  const uint32_t records = Le32(w + 4);
  if (size_t(records) * 160 + 272 > size) return -1;
  int set = 0;
  if (!copies.empty()) {  // (whole records of other moves, the id kept)
    std::map<uint16_t, uint8_t*> by_id;
    for (uint32_t k = 0; k < records; ++k) {
      uint8_t* r = w + 272 + size_t(k) * 160;
      if (!std::all_of(r, r + 160, [](uint8_t b) { return b == 0; })) by_id.emplace(Le16(r + 0x90), r);
    }
    for (const auto& [id, from] : copies) {
      const auto d = by_id.find(id), f = by_id.find(from);
      if (d == by_id.end() || f == by_id.end()) continue;
      uint8_t rec[160];
      std::memcpy(rec, f->second, 160);
      std::memcpy(rec + 0x90, d->second + 0x90, 2);
      if (std::memcmp(d->second, rec, 160)) std::memcpy(d->second, rec, 160), ++set;
    }
  }
  for (uint32_t k = 0; k < records; ++k) {
    uint8_t* r = w + 272 + size_t(k) * 160;
    if (std::all_of(r, r + 160, [](uint8_t b) { return b == 0; })) continue;
    const uint16_t id = Le16(r + 0x90);
    if (const auto nm = names.find(id); nm != names.end()) {  // (the name: 64 bytes at +0x10, "MOD: " first - below)
      uint8_t buf[64] = {};
      // (cut on a character boundary, bad bytes as '?': a broken UTF-8 name froze the game's text draw - text_guard.cpp)
      const std::string want =
          svr2011::CleanUtf8(nm->second.rfind("MOD: ", 0) == 0 ? nm->second : "MOD: " + nm->second, 63);
      std::memcpy(buf, want.data(), want.size());
      if (std::memcmp(r + 0x10, buf, 64)) std::memcpy(r + 0x10, buf, 64), ++set;
    }
    const auto f = waze.find(id);
    if (f != waze.end() && std::memcmp(r, f->second.data(), 16)) std::memcpy(r, f->second.data(), 16), ++set;
    // (a pack's move is named "MOD: <name>" wherever the game lists it - as CREATE AN ENTRANCE's MOD: rows; once:
    // the overlay's records come through here again)
    if (names.count(id) || copies.count(id) || f != waze.end()) {
      static const char kMod[] = "MOD: ";
      char* nm = reinterpret_cast<char*>(r + 0x10);
      if (nm[0] && std::strncmp(nm, kMod, 5)) {
        char buf[64] = {};
        const std::string text = svr2011::CleanUtf8(kMod + std::string(nm, strnlen(nm, 64)), 63);
        std::memcpy(buf, text.data(), text.size());
        std::memcpy(r + 0x10, buf, 64), ++set;
      }
    }
  }
  uint32_t count[128] = {};
  for (uint32_t k = 0; k < records; ++k)
    for (int c = 0; c < 128; ++c)
      if (w[272 + size_t(k) * 160 + (c >> 3)] >> (c & 7) & 1) ++count[c];
  *fixed = 0;
  for (int c = 0; c < 128; ++c) {
    const uint16_t n = uint16_t(std::min<uint32_t>(count[c], 0xFFFF));
    *fixed += Le16(w + 8 + 2 * c) != n;
    PutLe16(w + 8 + 2 * c, n);
  }
  return set;
}

std::map<uint16_t, Bytes> g_waze;  // the packs' moves' category bits (PatchWaze at each MOVS/WAZE load)
// Each pack's moves ((kind "Moves" / "Superstars", the mod's folder) -> ids): online lobbies agree which
// packs every player has; a match's move from another pack plays its category's default (MovePacks).
std::map<std::pair<std::string, std::string>, std::set<uint16_t>> g_pack_ids;
std::mutex g_pack_ids_mutex;
std::map<uint16_t, std::string> g_names;  // and their record names
std::map<uint16_t, uint16_t> g_copies;     // and records copied from other moves

bool BuildMiscFile(const fs::path& src, const fs::path& dst, const Packs& p) {
  std::map<std::string, Bytes> changed;
  if (!p.waze.empty() || !p.names.empty() || !p.copies.empty()) {
    Bytes blob;
    if (!ReadEntry(src, "MOVS/WAZE", blob)) return false;
    const bool bpe = svrfmt::IsBpe(blob);
    Bytes w = svrfmt::Unpack(blob);
    int fixed = 0;
    const int set = PatchWaze(w.data(), w.size(), p.waze, &fixed, p.names, p.copies);
    if (set < 0) return false;
    changed["MOVS/WAZE"] = Repack(w, bpe);
    REXLOG_INFO("[svr2011] move packs: {} move records made selectable, {} category counts updated", set, fixed);
  }
  if (!p.exh.empty() || !p.evt.empty() || !p.mbd.empty()) {
    Bytes waza;
    if (!ReadEntry(src, "WAZA/DATA", waza)) return false;
    Bytes c[3];
    {
      const bool bpe = svrfmt::IsBpe(waza);
      std::vector<svrfmt::PachEntry> kids;
      if (!svrfmt::PachRead(svrfmt::Unpack(waza), kids)) return false;
      for (auto& k : kids)
        if (k.id < 3) {
          if (!EditGroups(k.data, k.id == 0 ? p.exh : k.id == 1 ? p.evt : p.mbd, int(k.id))) return false;
          c[k.id] = k.data;
        }
      changed["WAZA/DATA"] = Repack(svrfmt::PachWrite(kids), bpe);
    }
    // BATS / BATH INIT children 10-12: the same three tables - in the game's misc.pac byte for byte WAZA's,
    // in a DLC's not (its WAZA has the DLC's moves, 51000 / 270488 bytes, its BATS 39284 / 205980): copying
    // WAZA's over them (2.1.3) changed the stock moves' data in matches - wrestlers fell and got up at once
    // (players' reports 2026-10-19). Each gets the packs' records itself; one that can't stays as it is.
    for (const char* nm : {"BATS/INIT", "BATH/INIT"}) {
      Bytes blob;
      if (!ReadEntry(src, nm, blob)) continue;
      const bool bpe = svrfmt::IsBpe(blob);
      std::vector<svrfmt::PachEntry> kids;
      if (!svrfmt::PachRead(svrfmt::Unpack(blob), kids)) continue;
      for (auto& k : kids) {
        if (k.id < 10 || k.id > 12 || c[k.id - 10].empty()) continue;
        Bytes own = k.data;
        if (EditGroups(own, k.id == 10 ? p.exh : k.id == 11 ? p.evt : p.mbd, int(k.id - 10))) k.data = std::move(own);
        else REXLOG_WARN("[svr2011] move packs: {} child {}: the packs' records don't fit - kept as it is", nm, k.id);
      }
      changed[nm] = Repack(svrfmt::PachWrite(kids), bpe);
    }
  }
  return WritePac(src, dst, changed);
}

bool BuildMisc(const fs::path& game, const fs::path& overlay, const Packs& p) {
  return BuildMiscFile(game / "pac" / "misc.pac", overlay / "misc.pac", p);
}

using svr2011::Lower;

// ---- DLC copies of the merged pacs
// An installed DLC package (dlc.cpp: <user data>\0000000000000000\<title>\00000002\<package>\) can bring its
// own copy of a pac the packs change - SvR 2011's Vol. 2 has pac\mpsp_dlc02.pac (the whole MOTP/GAME set with
// its moves) and m_dlc02.pac (some MOT banks), Vol. 1 and 2 misc.pac (the move records, MOVS/WAZE, WAZA) - and
// in a match the game reads those instead of the overlay's: no motion from a pack was found (moves stood still
// or snapped), and a CPU whose moves are the packs' own had no record of them - nothing to attack with, it only
// reversed (player report 2026-10-15). So the packs also go into copies of those,
// Mods\PacOverlay\dlc\<package>\<name>, and the game's open of dlcN:\pac\<name> is linked to the copy. The
// package's files are only ever read (test folders link their user data to the player's: a build writing into
// the package changed the player's DLC). Players without the DLC: nothing.
// A package's own pacs in sub-folders take pacentry lines too: "pacentry dlc\ch\ch52_dlc02.pac EMD 00005202 <file>"
// names <package>\pac\ch\ch52_dlc02.pac (the attire mods replacing a DLC superstar's attire, or a DLC attire of a
// disc superstar: PrepareAttirePacks) - its copy gets the entries (BuildEntryPacFile), the catalogs its places.
constexpr const char* kDlcEntryPrefix = "dlc\\";
bool DlcEntryPac(const std::string& pac) { return pac.rfind(kDlcEntryPrefix, 0) == 0; }

struct DlcCopy {
  fs::path file;     // the package's pac (read only)
  std::string pac;   // the game's pac it stands for ("m.pac", "mpsp.pac", "misc.pac"), or a pacentry target
                     // ("dlc\ch\ch52_dlc02.pac": the package's own file, entries added / replaced)
  fs::path copy;     // the overlay's copy with the packs (Mods\PacOverlay\dlc\<package>\<file name>)
  fs::path package;  // the package's folder (file is in its pac\ or pac\<sub>\)
};

std::vector<DlcCopy> DlcCopies(const fs::path& dlc_root, const fs::path& overlay, const std::set<std::string>& pacs) {
  std::vector<DlcCopy> out;
  std::error_code ec;
  if (dlc_root.empty() || !fs::is_directory(dlc_root, ec)) return out;
  for (const auto& pkg : fs::directory_iterator(dlc_root, ec)) {
    const fs::path dir = pkg.path() / "pac";
    if (!fs::is_directory(dir, ec)) continue;
    for (const auto& p : pacs) {  // (pacentry lines into the package's own files; the first package having it)
      if (!DlcEntryPac(p)) continue;
      const fs::path f = dir / PacPath(p.substr(std::strlen(kDlcEntryPrefix)));
      if (!fs::is_regular_file(f, ec)) continue;
      bool taken = false;
      for (const auto& c : out) taken |= c.pac == p;
      if (!taken) out.push_back({f, p, overlay / "dlc" / pkg.path().filename() / f.filename(), pkg.path()});
    }
    for (const auto& f : fs::directory_iterator(dir, ec)) {
      if (!f.is_regular_file()) continue;
      const std::string name = Lower(f.path().filename().string());
      // (misc.pac too: a copy once crashed the pac loading - read at the package catalog's old places,
      // PatchDlcCatalogs since)
      for (const std::string p : {"m.pac", "mpsp.pac", "misc.pac"}) {
        if (!pacs.count(p)) continue;
        const std::string stem = p.substr(0, p.size() - 4);
        // (the same name, or <stem>_dlcNN.pac)
        if (name == p ||
            (name.rfind(stem + "_dlc", 0) == 0 && name.size() > 4 && name.compare(name.size() - 4, 4, ".pac") == 0))
          out.push_back({f.path(), p, overlay / "dlc" / pkg.path().filename() / f.path().filename(), pkg.path()});
      }
    }
  }
  std::sort(out.begin(), out.end(), [](const DlcCopy& a, const DlcCopy& b) { return a.file < b.file; });
  return out;
}

// Builds before this one merged into the package itself, its own file kept as <name>.orig: that goes back.
void RestoreDlcOrig(const fs::path& dlc_root) {
  std::error_code ec;
  if (dlc_root.empty() || !fs::is_directory(dlc_root, ec)) return;
  for (const auto& pkg : fs::directory_iterator(dlc_root, ec))
    for (const auto& f : fs::directory_iterator(pkg.path() / "pac", ec)) {
      const fs::path p = f.path();
      if (p.extension() != ".orig") continue;
      fs::path to = p;
      to.replace_extension();
      std::error_code e2;
      fs::rename(p, to, e2);  // (replaces the merged one)
      if (!e2) REXLOG_INFO("[svr2011] move packs: DLC {} back as it came (an older build had merged into it)",
                           to.filename().string());
      else REXLOG_WARN("[svr2011] move packs: DLC {}: cannot put {} back ({})", to.string(), p.filename().string(), e2.message());
    }
}

// The copy with the packs; false when it isn't served (none of the packs' banks in it, or it failed: the
// package's own file plays).
bool MergeDlcCopy(const DlcCopy& c, const Packs& p) {
  std::error_code ec;
  fs::remove(c.copy, ec);
  // (test aid: SVR2011_TEST_DLC_SKIP=<text>[,<text>] - DLC files whose name holds one aren't merged)
  if (const char* v = std::getenv("SVR2011_TEST_DLC_SKIP"); v && *v) {
    const std::string name = Lower(c.file.filename().string());
    for (const char* q = v; *q;) {
      const char* e = std::strchr(q, ',');
      const std::string t = Lower(e ? std::string(q, e) : std::string(q));
      if (!t.empty() && name.find(t) != std::string::npos) {
        REXLOG_INFO("[svr2011] move packs: DLC {} not merged (test)", c.file.filename().string());
        return false;
      }
      if (!e) break;
      q = e + 1;
    }
  }
  fs::create_directories(c.copy.parent_path(), ec);
  bool ok = true;
  size_t entries = 0;
  if (c.pac == "misc.pac") {
    ok = BuildMiscFile(c.file, c.copy, p);
    entries = 1;
  } else if (DlcEntryPac(c.pac)) {
    const auto it = p.entries.find(c.pac);
    ok = it != p.entries.end() && BuildEntryPacFile(c.file, c.copy, c.pac, it->second);
    entries = ok ? it->second.size() : 0;
  } else {
    for (const auto& [pac, motions] : p.motions)  // (as pack.txt names it: "m.pac", "mpsp.pac")
      if (Lower(pac) == c.pac) {
        ok = BuildMotionFile(c.file, c.copy, c.file.filename().string(), motions, true, &entries);
        break;
      }
  }
  if (!ok || entries == 0) {
    if (!ok) REXLOG_WARN("[svr2011] move packs: DLC {}: merging failed - the package's own plays", c.file.string());
    if (!ok) svr2011::StartupFailed("Move packs", "could not be merged into the DLC file " + c.file.filename().string() + " - it plays without them");
    fs::remove(c.copy, ec);
    return false;
  }
  REXLOG_INFO("[svr2011] move packs: DLC {} has the packs too ({}, copy in the overlay)", c.file.filename().string(), c.pac);
  return true;
}

// A package's info\catalog_hd.arc / catalog_sd.arc is a pre-built directory of its pacs: each entry's name,
// big-endian sector and size (in 0x100s) as the pac's own table has them - the game reads the pacs by it,
// not by their tables. A merged copy's entries sit elsewhere (every pack moved them further: a plain match
// crashed at load, CREATE A MOVE-SET's diving list with one pack), so copies of the catalogs with the copy's
// places go beside it. An entry is found by its name with its old place (12 bytes, once in the catalog); a
// copy whose entries aren't all found so is dropped (the package's own pac plays).
std::vector<fs::path> DlcCatalogs(const fs::path& package) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (const auto& f : fs::directory_iterator(package / "info", ec)) {
    const std::string name = Lower(f.path().filename().string());
    if (f.is_regular_file() && name.size() > 4 && name.compare(name.size() - 4, 4, ".arc") == 0) out.push_back(f.path());
  }
  return out;
}

bool PatchCatalog(Bytes& arc, const fs::path& orig_pac, const fs::path& copy_pac) {
  std::ifstream a(orig_pac, std::ios::binary), b(copy_pac, std::ios::binary);
  Bytes ha, hb;
  std::vector<TocEntry> ta, tb;
  if (!a || !b || !ReadToc(a, ha, ta) || !ReadToc(b, hb, tb) || ta.size() != tb.size()) return false;
  auto be = [](uint8_t* d, uint32_t v) { d[0] = uint8_t(v >> 24), d[1] = uint8_t(v >> 16), d[2] = uint8_t(v >> 8), d[3] = uint8_t(v); };
  std::vector<std::pair<size_t, const TocEntry*>> at;
  for (size_t i = 0; i < ta.size(); ++i) {
    const size_t nl = ta[i].name.size();  // (4: EPAC; 8: EPK8 - a DLC model pac, attire mods)
    if (ta[i].type != tb[i].type || ta[i].name != tb[i].name || (nl != 4 && nl != 8)) return false;
    uint8_t want[16];
    std::memcpy(want, ta[i].name.data(), nl);
    be(want + nl, ta[i].sector), be(want + nl + 4, ta[i].size256);
    const auto first = std::search(arc.begin(), arc.end(), want, want + nl + 8);
    if (first == arc.end() || std::search(first + 1, arc.end(), want, want + nl + 8) != arc.end()) return false;
    at.push_back({size_t(first - arc.begin()) + nl, &tb[i]});
  }
  for (const auto& [p, e] : at) be(&arc[p], e->sector), be(&arc[p + 4], e->size256);
  return true;
}

// ---- The overlay's own files checked (2.1.7 report 4a90f4: CREATE A MOVE-SET loaded for ever - a read that
// started past a served file's end never completed). The stamp names what the overlay was made from; these say
// whether the files there are still what the game will read: an overlay pac or DLC copy whose table points past
// its end (cut short: a copy, a full disk, a crash), or a DLC catalog copy that doesn't name a package file the game
// reads with it at its place (a copy gone, a package file changed, an older build's leftovers).

// "" when every entry of `pac` (an EPAC) lies within the file, else why not. Not an EPAC: "" (not checked).
std::string TocFits(const fs::path& pac) {
  std::ifstream f(pac, std::ios::binary);
  Bytes head;
  std::vector<TocEntry> toc;
  if (!f || !ReadToc(f, head, toc)) return "";
  std::error_code ec;
  const uint64_t size = fs::file_size(pac, ec);
  for (const auto& e : toc) {
    const uint64_t end = 0x4000 + uint64_t(e.sector) * 0x800 + uint64_t(e.size256) * 0x100;
    if (end > size)
      return fmt::format("{} is {} bytes, its entry {}/{} ends at {}", pac.filename().string(), size, e.type, e.name, end);
  }
  return "";
}

// Whether `arc` (a DLC catalog) names every entry of `pac` at its place ({name, sector, size}, big-endian - as
// PatchCatalog finds them).
bool CatalogNames(const Bytes& arc, const fs::path& pac) {
  std::ifstream f(pac, std::ios::binary);
  Bytes head;
  std::vector<TocEntry> toc;
  if (!f || !ReadToc(f, head, toc) || toc.empty()) return false;
  for (const auto& e : toc) {
    const size_t nl = e.name.size();
    if (nl != 4 && nl != 8) return false;
    uint8_t want[16];
    std::memcpy(want, e.name.data(), nl);
    for (int k = 0; k < 4; ++k)
      want[nl + k] = uint8_t(e.sector >> (24 - 8 * k)), want[nl + 4 + k] = uint8_t(e.size256 >> (24 - 8 * k));
    if (std::search(arc.begin(), arc.end(), want, want + nl + 8) == arc.end()) return false;
  }
  return true;
}

// "" when the served catalogs of `package` (copies in `list`) name, for every package pac its own catalog names, the
// file the game will read in its place (the served copy, else the package's own) - else why not.
std::string PackageMismatch(const fs::path& package, const std::vector<const DlcCopy*>& list) {
  std::error_code ec;
  std::map<fs::path, fs::path> read;  // package pac -> the file the game reads
  for (const auto& f : fs::directory_iterator(package / "pac", ec))
    if (f.is_regular_file(ec) && Lower(f.path().extension().string()) == ".pac") read[f.path()] = f.path();
  for (const DlcCopy* c : list)
    if (fs::exists(c->copy, ec)) read[c->file] = c->copy;
  const fs::path info = list.front()->copy.parent_path() / "info";
  for (const fs::path& cat : DlcCatalogs(package)) {
    Bytes own, served;
    if (!ReadAll(cat, own)) continue;
    if (!ReadAll(info / cat.filename(), served)) return fmt::format("no {} beside its copies", cat.filename().string());
    for (const auto& [file, used] : read) {
      if (!CatalogNames(own, file)) continue;  // (not one this catalog places)
      if (!CatalogNames(served, used))
        return fmt::format("{} doesn't place {} as the game reads it", cat.filename().string(), used.filename().string());
    }
  }
  return "";
}

// The first thing wrong with the overlay's files ("" when none): its pacs, the DLC copies, the served catalogs.
// "" when the overlay's copy of a game pac (an EPAC) still holds every entry of the game's own - a merge only adds or
// replaces entries - else the first it lacks. 2.1.8 report b67115: an overlay misc.pac without BATL/SAVE or MOVS/WAZE
// passed as up to date (its table fit its size): the start-up read of /BATL/SAVE found it in no pac and crashed.
std::string KeepsEntries(const fs::path& own, const fs::path& copy) {
  std::ifstream a(own, std::ios::binary), b(copy, std::ios::binary);
  Bytes ha, hb;
  std::vector<TocEntry> ta, tb;
  if (!a || !ReadToc(a, ha, ta)) return "";  // (the game's own isn't an EPAC: not checked)
  if (!b || !ReadToc(b, hb, tb)) return fmt::format("{} isn't a pac", copy.filename().string());
  std::set<std::pair<std::string, std::string>> has;
  for (const auto& e : tb) has.insert({e.type, e.name});
  for (const auto& e : ta)
    if (!has.count({e.type, e.name})) return fmt::format("{} lacks the game's {}/{}", copy.filename().string(), e.type, e.name);
  return "";
}

std::string OverlayDamage(const fs::path& game, const fs::path& overlay, const std::set<std::string>& pacs,
                          const std::vector<DlcCopy>& dlc) {
  std::error_code ec;
  for (const auto& p : pacs) {
    if (std::string why = TocFits(overlay / PacPath(p)); !why.empty()) return why;
    if (std::string why = KeepsEntries(game / "pac" / PacPath(p), overlay / PacPath(p)); !why.empty()) return why;
  }
  std::map<fs::path, std::vector<const DlcCopy*>> by_package;
  for (const auto& c : dlc) {
    if (!fs::exists(c.copy, ec)) continue;
    if (std::string why = TocFits(c.copy); !why.empty()) return "DLC " + why;
    if (std::string why = KeepsEntries(c.file, c.copy); !why.empty()) return "DLC " + why;
    by_package[c.package].push_back(&c);
  }
  for (const auto& [package, list] : by_package)
    if (std::string why = PackageMismatch(package, list); !why.empty())
      return "DLC " + package.filename().string() + ": " + why;
  return "";
}

// The catalogs of the packages with copies, into the overlay beside them; copies that can't be named in
// every catalog removed.
void PatchDlcCatalogs(std::vector<DlcCopy>& copies) {
  std::error_code ec;
  std::map<fs::path, std::vector<DlcCopy*>> by_package;
  for (auto& c : copies)
    if (fs::exists(c.copy, ec)) by_package[c.package].push_back(&c);
  for (auto& [package, list] : by_package) {
    const fs::path out_dir = list.front()->copy.parent_path() / "info";
    for (const fs::path& cat : DlcCatalogs(package)) {
      Bytes arc;
      if (!ReadAll(cat, arc)) continue;
      for (DlcCopy* c : list) {
        if (!fs::exists(c->copy, ec)) continue;
        Bytes test = arc;
        if (!PatchCatalog(test, c->file, c->copy)) {
          REXLOG_WARN("[svr2011] move packs: DLC {}: its entries aren't all in {} - the package's own plays",
                      c->file.filename().string(), cat.filename().string());
          fs::remove(c->copy, ec);
          continue;
        }
        arc = std::move(test);
      }
      fs::create_directories(out_dir, ec);
      const fs::path dst = out_dir / cat.filename();
      if (WriteWhole(dst, arc)) REXLOG_INFO("[svr2011] move packs: DLC {} with the copies' places", cat.filename().string());
    }
  }
  // (a catalog written before a later one dropped a copy names that copy's places: written again without it)
  for (auto& [package, list] : by_package) {
    bool dropped = false;
    for (DlcCopy* c : list) dropped |= !fs::exists(c->copy, ec);
    if (!dropped) continue;
    const fs::path out_dir = list.front()->copy.parent_path() / "info";
    for (const fs::path& cat : DlcCatalogs(package)) {
      Bytes arc;
      if (!ReadAll(cat, arc)) continue;
      for (DlcCopy* c : list)
        if (fs::exists(c->copy, ec)) PatchCatalog(arc, c->file, c->copy);
      WriteWhole(out_dir / cat.filename(), arc);
    }
  }
}

// The overlay's copies by package folder name (lower case): (path under the package's root, guest target).
// When the game mounts a package (dlc0:, dlc1: ... in the order it finds them) its root gets links to them -
// <root>:\pac\<name>, <root>:\info\<catalog> - and loses them when it unmounts it (SetContentMountHook).
std::mutex g_dlc_mutex;
std::map<std::string, std::vector<std::pair<std::string, std::string>>> g_dlc_links;
rex::filesystem::VirtualFileSystem* g_dlc_vfs = nullptr;

void OnContentMount(const std::string& root, const fs::path& package, bool mounted) {
  std::lock_guard lock(g_dlc_mutex);
  if (!g_dlc_vfs) return;
  const auto it = g_dlc_links.find(Lower(package.filename().string()));
  if (it == g_dlc_links.end()) return;
  for (const auto& [rel, target] : it->second) {
    const std::string guest = root + ":\\" + rel;
    if (mounted) g_dlc_vfs->RegisterSymbolicLink(guest, target);
    else g_dlc_vfs->UnregisterSymbolicLink(guest);
  }
  if (mounted)
    REXLOG_INFO("[svr2011] move packs: DLC {} mounted as {}: {} file(s) from the overlay", package.filename().string(), root,
                it->second.size());
}

void LinkDlcCopies(rex::filesystem::VirtualFileSystem* vfs, const fs::path& overlay, const std::vector<DlcCopy>& copies) {
  std::error_code ec;
  std::map<std::string, std::vector<std::pair<std::string, std::string>>> links;
  std::set<fs::path> catalogs;
  auto add = [&](const std::string& pkg, const std::string& rel, const fs::path& copy) {
    std::string r = fs::relative(copy, overlay, ec).string();
    std::replace(r.begin(), r.end(), '/', '\\');
    links[pkg].push_back({rel, "\\Device\\Harddisk0\\Partition1\\Mods\\PacOverlay\\" + r});
  };
  int n = 0;
  for (const auto& c : copies) {
    if (!fs::exists(c.copy, ec)) continue;
    const fs::path package = c.package;
    const std::string pkg = Lower(package.filename().string());
    // (pac\<name>, or pac\ch\<name> for a pacentry target in a sub-folder)
    add(pkg, DlcEntryPac(c.pac) ? "pac\\" + c.pac.substr(std::strlen(kDlcEntryPrefix)) : "pac\\" + c.file.filename().string(),
        c.copy);
    ++n;
    for (const fs::path& cat : DlcCatalogs(package)) {
      const fs::path mine = c.copy.parent_path() / "info" / cat.filename();
      if (fs::exists(mine, ec) && catalogs.insert(mine).second) add(pkg, "info\\" + cat.filename().string(), mine);
    }
  }
  {
    std::lock_guard lock(g_dlc_mutex);
    g_dlc_links = std::move(links);
    g_dlc_vfs = vfs;
  }
  rex::system::xam::SetContentMountHook(&OnContentMount);
  if (n) REXLOG_INFO("[svr2011] move packs: {} DLC pac(s) and {} catalog(s) served from the overlay", n, catalogs.size());
}

// One merge at a time across games sharing the folder (Mods\PacOverlay\merge.lock, a folder: made or not, in
// one step; its owner.txt names the game's process). A lock whose game is gone - closed from Task Manager while
// merging, a crash - is taken over at once: it used to hold every start on a black screen for up to 2 minutes
// (report 2026-10-22 09:42: "another game is merging - waiting", closed, start after start). A lock with no
// owner.txt (a game before this change, or one stopped between the two steps) counts as left after 15 s.
bool ProcessRunning(uint32_t pid);  // (end of the file: the OS headers)
uint32_t OwnPid();

struct MergeLock {
  fs::path dir;
  bool held = false;
  explicit MergeLock(const fs::path& overlay) : dir(overlay / "merge.lock") {
    std::error_code ec;
    fs::create_directories(overlay, ec);
    const auto start = std::chrono::steady_clock::now();
    for (int t = 0; t < 1200; ++t) {  // (up to 2 minutes while its game runs)
      if (fs::create_directory(dir, ec)) {
        held = true;
        std::ofstream(dir / "owner.txt", std::ios::binary) << OwnPid() << "\n";
        if (t)
          REXLOG_INFO("[svr2011] move packs: merge lock free after {} ms",
                      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
        return;
      }
      uint32_t owner = 0;
      {
        std::ifstream in(dir / "owner.txt", std::ios::binary);
        if (!(in >> owner)) owner = 0;
      }
      const auto age = fs::file_time_type::clock::now() - fs::last_write_time(dir, ec);
      const bool old = !ec && age > std::chrono::minutes(10);
      const bool gone = owner ? (owner == OwnPid() || !ProcessRunning(owner)) : (!ec && age > std::chrono::seconds(15));
      if (old || gone) {
        REXLOG_WARN("[svr2011] move packs: merge lock left by {} ({} s old) - taken over",
                    owner ? "game process " + std::to_string(owner) + ", no longer running" : std::string("a game that stopped"),
                    ec ? int64_t(-1) : int64_t(std::chrono::duration_cast<std::chrono::seconds>(age).count()));
        fs::remove_all(dir, ec);
        continue;
      }
      if (t == 0) svr2011::StartupStep("Waiting for another game that is preparing the mods");
      if (t == 0)
        REXLOG_INFO("[svr2011] move packs: another game is merging ({}) - waiting",
                    owner ? "process " + std::to_string(owner) : std::string("no owner yet"));
      svr2011::KeepWindowAlive();
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    REXLOG_WARN("[svr2011] move packs: {} stayed - merging anyway", dir.string());
  }
  ~MergeLock() {
    std::error_code ec;
    if (held) fs::remove_all(dir, ec);
  }
};

// pac/plist360(_4x3).h with the merged pacs named in the overlay. The game reads the text into 6,144 bytes with a 0 after it (sub_826B9010)
// and takes any run of CR and LF as a line's end (sub_8269FE98 [C asm]): written with LF alone, 248 bytes less than its own file.
constexpr size_t kMostList = 6143;
bool WriteList(const fs::path& game, const fs::path& overlay, const std::string& name, const std::set<std::string>& pacs,
               const std::vector<std::string>& extra = {}) {
  std::ifstream in(game / "pac" / name, std::ios::binary);
  if (!in) return true;  // (the 4:3 list may not exist)
  std::ostringstream out;
  std::vector<std::string> lines;
  size_t size = 0;
  for (std::string line; std::getline(in, line); lines.push_back(line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size += line.size() + 1;
  }
  for (const std::string& line : lines) {
    const std::string l = Lower(line);
    std::string to = line;
    for (const auto& p : pacs)
      if (l == "pac\\" + p) to = "mods\\pacoverlay\\" + p;
    if (size + to.size() - line.size() > kMostList) {  // (some 150 of them: the game's own file then)
      REXLOG_ERROR("[svr2011] move packs: {} not used, the game's own instead: the game's list {} is full", to, name);
      svr2011::StartupFailed("Move packs", "too many mods for the game's list of files - turn some off");
      to = line;
    }
    size += to.size() - line.size();
    out << to << '\n';
  }
  for (const auto& e : extra) {
    if (size_t(out.tellp()) + e.size() + 1 > kMostList) {  // (past the buffer the game would write over its heap)
      REXLOG_ERROR("[svr2011] move packs: {} left out of {}: the game's list is full", e, name);
      svr2011::StartupFailed("Backstage areas", "too many mods for the game's list of files - turn some off");
      break;
    }
    out << e << '\n';
  }
  REXLOG_INFO("[svr2011] move packs: {}: {} of {} bytes, {} files more", name, size_t(out.tellp()), kMostList, extra.size());
  std::ofstream o(overlay / name, std::ios::binary | std::ios::trunc);
  o << out.str();
  return bool(o);
}

// The game folder's file device indexed the folder at start-up, before the
// overlay was made: the game opens the pacs through directory handles, which
// only walk that index (no lookup on the disk), so files made now would not
// be found - an endless loading screen - or would keep a size from before.
// Resolving each through the file system adds it to the index; update()
// refreshes a size it already had.
void Register(rex::filesystem::VirtualFileSystem* vfs, const fs::path& overlay) {
  if (!vfs) return;
  std::error_code ec;
  for (const auto& e : fs::recursive_directory_iterator(overlay, ec)) {  // (entry pacs sit in evt\)
    if (!e.is_regular_file()) continue;
    std::string rel = fs::relative(e.path(), overlay, ec).string();
    std::replace(rel.begin(), rel.end(), '/', '\\');
    const std::string path = "\\Device\\Harddisk0\\Partition1\\Mods\\PacOverlay\\" + rel;
    if (auto* entry = vfs->ResolvePath(path)) entry->update();
    else REXLOG_WARN("[svr2011] move packs: the game can't see {}", path);
  }
}

// pack.txt by its content (FNV-1a): a same-size edit keeps its size, and a
// copied pack can keep an old time.
std::string ContentStamp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  uint64_t h = 1469598103934665603ull;
  char c;
  while (in.get(c)) h = (h ^ uint8_t(c)) * 1099511628211ull;
  char hex[17];
  std::snprintf(hex, sizeof(hex), "%016llx", static_cast<unsigned long long>(h));
  return p.filename().string() + " " + hex + "\n";
}

std::string FileStamp(const fs::path& p) {
  std::error_code ec;
  const auto size = fs::file_size(p, ec);
  const auto time = fs::last_write_time(p, ec).time_since_epoch().count();
  return p.filename().string() + " " + std::to_string(static_cast<unsigned long long>(size)) + " " + std::to_string(static_cast<long long>(time)) + "\n";
}

// ---- one id, two packs: finding them (MovedIds; at a merge)

struct ScanLine {
  std::string pac, type_name, file, hdr;
  std::vector<uint32_t> kids;
  uint32_t x = 0, y = 0, frames = 0;
};
struct PackScan {
  std::string key;  // PackKey
  fs::path dir;
  std::map<uint16_t, std::vector<ScanLine>> motions;  // by the id as the pack writes it
  std::set<uint16_t> defined;                         // every id it gives anything for
};

PackScan ScanPack(const fs::path& dir) {
  PackScan p;
  p.key = PackKey(dir), p.dir = dir;
  std::ifstream f(dir / "pack.txt");
  for (std::string line; std::getline(f, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream in(line);
    std::string kind;
    in >> kind;
    uint32_t id = 0;
    if (kind == "motion") {
      ScanLine l;
      std::string path;
      in >> l.pac >> path >> id >> l.x >> l.y >> l.frames >> l.file >> l.hdr;
      std::vector<std::string> parts;
      for (size_t a = 0; a <= path.size();) {
        size_t e = path.find('/', a);
        if (e == std::string::npos) e = path.size();
        parts.push_back(path.substr(a, e - a));
        a = e + 1;
      }
      if (parts.size() < 2 || l.file.empty() || !id || id >= 0x8000) continue;
      for (size_t k = 2; k < parts.size(); ++k) l.kids.push_back(uint32_t(std::strtoul(parts[k].c_str(), nullptr, 16)));
      parts[0].resize(4, ' '), parts[1].resize(4, ' ');
      l.type_name = parts[0] + "/" + parts[1];
      l.pac = svr2011::Lower(l.pac);
      p.motions[uint16_t(id)].push_back(std::move(l));
      p.defined.insert(uint16_t(id));
    } else if (kind == "waze" || kind == "wazecopy" || kind == "wazename") {
      in >> id;
      if (id && id < 0x8000) p.defined.insert(uint16_t(id));
    }
  }
  return p;
}

uint64_t Fnv64(uint64_t h, const void* data, size_t n) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
  return h;
}
constexpr uint64_t kFnv = 0xCBF29CE484222325ull;

// A pack's motions for one id: bank and key -> a hash of the motion (its frames, header and data).
using MoveKeys = std::map<std::string, uint64_t>;
MoveKeys ReadMoveKeys(const PackScan& p, uint16_t id) {
  MoveKeys out;
  const auto it = p.motions.find(id);
  if (it == p.motions.end()) return out;
  for (const ScanLine& l : it->second) {
    std::string key = l.pac + "|" + l.type_name;
    for (uint32_t k : l.kids) key += "/" + std::to_string(k);
    key += "|" + std::to_string(l.x) + "|" + std::to_string(l.y);
    if (out.count(key)) continue;  // (the first of a pack's own two is the one read)
    const std::string head = std::to_string(l.frames) + "|" + l.hdr + "|";
    uint64_t h = Fnv64(kFnv, head.data(), head.size());
    Bytes d;
    if (ReadAll(p.dir / fs::u8path(l.file), d)) h = Fnv64(h, d.data(), d.size());
    else h = Fnv64(h, "missing", 7);
    out[key] = h;
  }
  return out;
}
uint64_t MoveHash(const MoveKeys& k) {
  uint64_t h = kFnv;
  for (const auto& [key, v] : k) h = Fnv64(Fnv64(h, key.data(), key.size()), &v, sizeof v);
  return h ? h : 1;
}
// Two packs' motions for an id are different moves when a key both have holds different data (one pack having more
// banks or tracks of the same move is still that move).
bool Conflict(const MoveKeys& a, const MoveKeys& b) {
  for (const auto& [key, v] : a)
    if (const auto it = b.find(key); it != b.end() && it->second != v) return true;
  return false;
}

// The last id of a stock bank (its directory is sorted; a motion of that id or higher is left out, BankInsert). 0: not found.
uint16_t BankTop(const fs::path& game, const ScanLine& l) {
  static std::map<std::string, uint16_t> tops;
  std::string key = l.pac + "|" + l.type_name;
  for (uint32_t k : l.kids) key += "/" + std::to_string(k);
  if (const auto it = tops.find(key); it != tops.end()) return it->second;
  uint16_t top = 0;
  Bytes blob;
  if (ReadEntry(game / "pac" / l.pac, l.type_name, blob))
    EditTree(blob, l.kids, 0, [&](Bytes& raw) {
      if (raw.size() >= 0x114 && (!std::memcmp(raw.data(), "YMKs", 4) || !std::memcmp(raw.data(), "YMBs", 4))) {
        const uint32_t n = Le32(&raw[0x110]);
        if (n && 0x114 + size_t(n) * 16 <= raw.size()) top = Le16(&raw[0x114 + 16 * size_t(n - 1) + 2]);
      }
      return false;  // (only read)
    });
  return tops[key] = top;
}

// Gives the packs' moves that share an id with another pack's different move an id of their own (g_moved). mods: the
// folder Superstars\ and Moves\ are in. True when g_moved changed.
bool FindSharedIds(const std::vector<fs::path>& dirs, const fs::path& game, const fs::path& dlc_root, const fs::path& overlay,
                   const fs::path& mods) {
  std::vector<PackScan> scans;
  for (const auto& d : dirs) scans.push_back(ScanPack(d));
  {  // (no id that two packs both have motions for, and nothing moved before: nothing to look at)
    std::map<uint16_t, int> count;
    bool shared = false;
    for (const auto& p : scans)
      if (!p.key.empty())
        for (const auto& [id, lines] : p.motions) shared |= ++count[id] > 1;
    if (!shared && g_moved.moved.empty()) return false;
  }
  const std::string was = MovedText(g_moved);
  std::map<std::pair<const PackScan*, uint16_t>, MoveKeys> cache;
  const auto keys = [&](const PackScan* p, uint16_t id) -> const MoveKeys& {
    const auto it = cache.find({p, id});
    return it != cache.end() ? it->second : cache[{p, id}] = ReadMoveKeys(*p, id);
  };
  std::vector<bool> stock;  // (the game's own motion ids, read when the first difference is found)
  bool stock_read = false;
  const auto stock_has = [&](uint16_t id) {
    if (!stock_read) {
      stock_read = true;
      const auto mpacs = MotionPacs(game, dlc_root);
      if (!LoadMotionIds(overlay / "motion_ids.bin", MotionStamp(mpacs), stock)) stock = ReadMotionIds(mpacs);
      size_t n = 0;
      for (bool b : stock) n += b;
      if (n < 1000) stock.clear();
    }
    return stock.empty() || (id < stock.size() && stock[id]);  // (not known: the game's, nothing is moved)
  };
  const auto eff = [&](const PackScan& p, uint16_t id) {
    if (const auto m = g_moved.moved.find(p.key); m != g_moved.moved.end())
      if (const auto l = m->second.find(id); l != m->second.end()) return l->second.to;
    return id;
  };
  // A free id for the move `id` of pack p: Game11.free_ids' rule (tools/moves_port.py) on kFreeMoveIds.
  const auto allocate = [&](const PackScan& p, uint16_t id, uint64_t hash) -> uint16_t {
    const auto& lines = p.motions.at(id);
    bool ymbs = false;
    uint32_t limit = 0x7FFE;
    for (const ScanLine& l : lines) {
      ymbs |= l.hdr.size() == 40;  // (a streamed motion: the 9000s, where the game's are)
      if (const uint16_t top = BankTop(game, l)) limit = std::min<uint32_t>(limit, top - 1u);
    }
    std::set<uint16_t> used;
    for (const auto& q : scans) used.insert(q.defined.begin(), q.defined.end());
    for (const auto& [pack, ids] : g_moved.moved)
      for (const auto& [from, l] : ids) used.insert(l.to);
    for (const auto& [held, h] : g_moved.hold) used.insert(held);
    const auto fits = [&](uint16_t c) {
      if (c > limit || (c < stock.size() && stock[c])) return false;
      if (ymbs || id / 1000 == 9) return c / 1000 == 9;
      if (id >= 16000) return c / 1000 == id / 1000;  // (a move there only starts in its template's thousand: NeverStarts)
      return c < 16000 && c / 1000 != 9;
    };
    std::vector<uint16_t> free;
    for (const uint16_t c : kFreeMoveIds)
      if (!used.count(c) && fits(c)) free.push_back(c);
    if (free.empty()) {  // (none left: the id of a moved move whose pack is gone)
      std::error_code ec;
      for (auto& [pack, ids] : g_moved.moved) {
        if (fs::exists(mods / fs::u8path(pack), ec)) continue;
        for (auto it = ids.begin(); it != ids.end(); ++it) {
          const uint16_t c = it->second.to;
          bool defined = false;
          for (const auto& q : scans) defined |= q.defined.count(c) != 0;
          if (defined || !fits(c)) continue;
          ids.erase(it);
          return c;
        }
      }
      return 0;
    }
    // (the first choice by the pack and the move, not by what else is installed: two games with the same packs come to
    // the same id; a fetched copy's folder is <id>@<crc>)
    std::string seed = p.key.substr(0, p.key.rfind('@')) + "\t" + std::to_string(id) + "\t" + std::to_string(hash);
    return free[size_t(Fnv64(kFnv, seed.data(), seed.size()) % free.size())];
  };
  std::set<std::pair<std::string, uint16_t>> failed;
  for (int pass = 0; pass < 6; ++pass) {
    bool changed = false;
    std::map<uint16_t, std::vector<std::pair<const PackScan*, uint16_t>>> by_id;  // where it plays -> (pack, its id)
    for (const auto& p : scans)
      if (!p.key.empty())
        for (const auto& [id, lines] : p.motions) by_id[eff(p, id)].push_back({&p, id});
    for (auto& [at, g] : by_id) {
      if (g.size() < 2) continue;
      bool any = false;
      for (size_t i = 0; i < g.size() && !any; ++i)
        for (size_t j = i + 1; j < g.size() && !any; ++j) any = Conflict(keys(g[i].first, g[i].second), keys(g[j].first, g[j].second));
      if (!any) continue;  // (copies of one move)
      svr2011::KeepWindowAlive();
      if (stock_has(at)) continue;  // (the game's own move, which the packs add to: the game's keys stay)
      int keeper = -1;
      auto hold = g_moved.hold.find(at);
      if (hold == g_moved.hold.end()) {
        // (the first read, as before - Mods\Moves, then the superstar mods, A-Z; a pack that writes this id itself
        // before one whose move was moved onto it)
        keeper = 0;
        for (size_t i = g.size(); i-- > 0;)
          if (g[i].second == at) keeper = int(i);
        const auto& k = g[size_t(keeper)];
        hold = g_moved.hold.emplace(at, MovedIds::Hold{k.first->key, MoveHash(keys(k.first, k.second))}).first;
      } else {
        for (size_t i = 0; i < g.size(); ++i)
          if (g[i].first->key == hold->second.pack) keeper = int(i);
        if (keeper >= 0) hold->second.hash = MoveHash(keys(g[size_t(keeper)].first, g[size_t(keeper)].second));
      }
      std::vector<size_t> kept;
      if (keeper >= 0) kept.push_back(size_t(keeper));
      for (size_t i = 0; i < g.size(); ++i) {
        if (int(i) == keeper) continue;
        const PackScan& p = *g[i].first;
        const uint16_t id = g[i].second;
        const MoveKeys& mine = keys(&p, id);
        // (the holder is off or gone: its move is known by its hash alone)
        bool clash = keeper < 0 && MoveHash(mine) != hold->second.hash;
        for (const size_t k : kept) clash |= Conflict(keys(g[k].first, g[k].second), mine);
        if (!clash) {
          kept.push_back(i);
          continue;
        }
        if (failed.count({p.key, id})) continue;
        uint16_t to = 0;
        for (const auto& q : scans) {  // (another pack's copy of this same move, moved before: its id)
          if (&q == &p || q.key.empty() || !q.motions.count(id)) continue;
          const uint16_t there = eff(q, id);
          if (there != at && there != id && !Conflict(keys(&q, id), mine)) to = there;
        }
        if (!to) to = allocate(p, id, MoveHash(mine));
        if (!to) {
          failed.insert({p.key, id});
          REXLOG_WARN("[svr2011] move packs: \"{}\" and \"{}\" carry different motions for move {} and no free move id is "
                      "left for it: \"{}\"'s plays", p.key, hold->second.pack, at, hold->second.pack);
          svr2011::StartupFailed((p.dir.filename() == "moves" ? p.dir.parent_path() : p.dir).filename().string(),
                                 "its move " + std::to_string(id) + " is also another mod's (" + hold->second.pack +
                                     ") and no free move id is left - the other mod's plays");
          continue;
        }
        g_moved.moved[p.key][id] = {to, MoveHash(mine)};
        changed = true;
        REXLOG_INFO("[svr2011] move packs: \"{}\" and \"{}\" carry different motions for move {}: \"{}\"'s plays on {} "
                    "(kept in Mods\\move_ids.txt)", hold->second.pack, p.key, at, p.key, to);
      }
    }
    if (!changed) break;
  }
  for (auto it = g_moved.moved.begin(); it != g_moved.moved.end();) it = it->second.empty() ? g_moved.moved.erase(it) : std::next(it);
  return MovedText(g_moved) != was;
}

// ---- weapon mods' own motions (weapon_motions.h)

// What all the weapon mods together may add to one weapon motion entry (m.pac MOT/WEAP 10.8 MB, WEAT 4.2, WEPB 5.3:
// a tenth of the biggest; the dumbbell's whole set is 89 KB, the steel chair's 892). The match's motion buffer holds
// the entry with everything else it loads - what is free there is not measured.
constexpr uint64_t kWeaponMotionBankBytes = 1024 * 1024;

struct WeaponMotionDir {
  fs::path dir;
  int x = 0;  // its private x
};

// The weapon mods with a motions.txt, in folder order: the n-th has the private x 128 + n.
std::vector<WeaponMotionDir> WeaponMotionDirs(const fs::path& game) {
  std::vector<fs::path> found;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(game / "Mods" / "Weapons", ec))
    if (svr2011::IsModOn(e) && fs::exists(e.path() / "weapon.pac", ec) && fs::exists(e.path() / "motions.txt", ec))
      found.push_back(e.path());
  std::sort(found.begin(), found.end());
  std::vector<WeaponMotionDir> out;
  for (const auto& d : found) {
    const int x = svr2011::kWeaponMotionFirstX + int(out.size());
    if (x > svr2011::kWeaponMotionLastX) {
      REXLOG_WARN("[svr2011] weapon motions: {} and the weapon mods after it play their like's motions (more than {} "
                  "with motions of their own)", d.filename().string(),
                  svr2011::kWeaponMotionLastX - svr2011::kWeaponMotionFirstX + 1);
      break;
    }
    out.push_back({d, x});
  }
  return out;
}

// A file a weapon mod's motions.txt names (mods are shared: the text is anyone's): a plain name in the mod's own
// folder - no folder, drive or ".." - or false. *out: its path.
bool WeaponMotionFile(const fs::path& dir, const std::string& name, fs::path* out) {
  if (name.empty() || name.size() > 120 || name[0] == '.' || name.find("..") != std::string::npos) return false;
  for (const char c : name)
    if (c == '/' || c == '\\' || c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
  try {
    const fs::path file = fs::u8path(name);
    if (file.filename() != file) return false;
    *out = dir / file;
    return true;
  } catch (const std::exception&) {  // (not UTF-8)
    return false;
  }
}

// Is `d` a keyframe track the game can read (DropEmptyRecords has the stream's layout): `frames` keys exactly, every
// record inside the file and not empty, each record's event block (0x80 | length first) made of whole events by the
// bank's size table T. The pose bytes after the events are not judged. *why: what is wrong.
bool WeaponTrackOk(const Bytes& d, uint32_t frames, const Bytes& T, std::string* why) {
  constexpr size_t kMaxBytes = 512 * 1024;
  constexpr uint32_t kMaxFrames = 3600;  // (a minute)
  if (d.empty() || d.size() > kMaxBytes) return *why = "its size (" + std::to_string(d.size()) + " bytes)", false;
  if (!frames || frames > kMaxFrames) return *why = "its length (" + std::to_string(frames) + " frames)", false;
  if (T.size() != 256) return *why = "no event table to check it by", false;
  uint64_t keys = 0;
  for (size_t p = 0; p < d.size();) {
    const uint8_t b = d[p];
    if (b < 0x60) {
      keys += b, ++p;
      continue;
    }
    size_t size;
    if (b == 0x60) {
      if (p + 3 > d.size()) return *why = "a record's size is cut off", false;
      size = d[p + 1] | size_t(d[p + 2]) << 8, p += 3;
    } else {
      size = size_t(b - 0x60), p += 1;
    }
    if (!size) return *why = "an empty record", false;
    if (p + size > d.size()) return *why = "a record runs past the file's end", false;
    if (d[p] & 0x80) {
      const size_t end = p + 1 + (d[p] & 0x7F);
      if (end > p + size) return *why = "a key's events run past its record", false;
      for (size_t q = p + 1; q < end;) {
        const uint8_t len = T[d[q]];
        if (!len || q + len > end) return *why = "an event the game doesn't know (" + std::to_string(d[q]) + ")", false;
        q += len;
      }
    }
    ++keys, p += size;
  }
  if (keys != frames)
    return *why = "it has " + std::to_string(keys) + " keys, motions.txt says " + std::to_string(frames), false;
  return true;
}

// What a weapon mod's motions.txt asks for: the like='s own motions and its own tracks, (id << 8 | y) -> frames, file.
struct WeaponMotionList {
  int like = 0;
  bool base = false;
  std::map<uint32_t, std::pair<uint32_t, std::string>> own;
};
WeaponMotionList ReadWeaponMotionList(const fs::path& dir) {
  WeaponMotionList l;
  std::string line;
  for (std::ifstream f(dir / "manifest.txt"); std::getline(f, line);)
    if (line.rfind("like=", 0) == 0) l.like = std::atoi(line.c_str() + 5);
  for (std::ifstream f(dir / "motions.txt"); std::getline(f, line);) {
    if (const size_t c = line.find('#'); c != std::string::npos) line.resize(c);
    std::istringstream in(line);
    std::string kind, file;
    in >> kind;
    if (kind == "base") {
      in >> file;
      l.base |= file == "like";
    } else if (kind == "motion") {
      uint32_t id = 0, y = 0, frames = 0;
      in >> id >> y >> frames >> file;
      if (id && id < 0x10000 && y < 256 && frames && !file.empty()) l.own[id << 8 | y] = {frames, file};
    }
  }
  return l;
}

// Each stock weapon's type (the x its motions go by): the settings table 0x9C41 of pac\bg\bgEtc.pac STG/WPON
// (weapon_mods.cpp has its layout).
std::map<int, int> StockWeaponTypes(const fs::path& game) {
  std::map<int, int> out;
  Bytes wpon;
  std::vector<svrfmt::PachEntry> kids;
  if (!ReadEntry(game / "pac" / "bg" / "bgEtc.pac", "STG /WPON", wpon) || !svrfmt::PachRead(svrfmt::Unpack(wpon), kids))
    return out;
  for (const auto& k : kids) {
    if (k.id != 0x9C41) continue;
    const Bytes t = svrfmt::Unpack(k.data);
    constexpr size_t kAt = 0x40, kSize = 0x68;
    if (t.size() < kAt || std::memcmp(t.data(), "=A2", 3) || Le32(&t[16]) != kSize) break;
    const uint32_t count = Le32(&t[0x1C]);
    for (uint32_t i = 0; i < count && kAt + (i + 1) * kSize <= t.size(); ++i) {
      const uint8_t* r = &t[kAt + i * kSize];
      if (const int model = Le16(r); model && model % 10 == 0) out[model / 10] = Le16(r + 2);
    }
  }
  return out;
}

// One bank of a weapon motion entry (m.pac MOT/WEAP ...: a PACH of banks by weapon type), unpacked.
bool WeaponBank(const Bytes& entry, uint32_t type, Bytes& out) {
  std::vector<svrfmt::PachEntry> kids;
  if (!svrfmt::PachRead(svrfmt::Unpack(entry), kids)) return false;
  for (const auto& k : kids)
    if (k.id == type) {
      out = svrfmt::Unpack(k.data);
      return out.size() >= 0x114 && !std::memcmp(out.data(), "YMKs", 4);
    }
  return false;
}

// A YMKs bank's motions below its closing one (and below 16000), with their data; *table: its 256-byte event-size
// table, *last: its closing id (BankInsert leaves a motion of that id or more out).
bool WeaponBankMotions(const Bytes& raw, const std::string& pack, std::vector<Motion>& out, Bytes* table, uint16_t* last) {
  const uint32_t n = Le32(&raw[0x110]);
  const size_t base = 0x114 + size_t(n) * 16;
  if (!n || base > raw.size()) return false;
  std::vector<uint32_t> offs;
  for (uint32_t i = 0; i < n; ++i) offs.push_back(Le32(&raw[0x114 + 16 * i + 4]));
  std::sort(offs.begin(), offs.end());
  offs.erase(std::unique(offs.begin(), offs.end()), offs.end());
  const size_t data = raw.size() - base;
  for (uint32_t i = 0; i + 1 < n; ++i) {
    const uint8_t* d = &raw[0x114 + 16 * i];
    Motion m;
    m.y = d[0], m.x = d[1], m.id = Le16(d + 2), m.frames = Le32(d + 8);
    if (m.id >= 16000) continue;
    const auto it = std::upper_bound(offs.begin(), offs.end(), Le32(d + 4));
    const size_t off = std::min<size_t>(Le32(d + 4), data), end = std::min<size_t>(it == offs.end() ? data : *it, data);
    if (end <= off) continue;
    m.data.assign(raw.begin() + long(base + off), raw.begin() + long(base + end));
    m.pack = pack;
    out.push_back(std::move(m));
  }
  if (table) table->assign(raw.begin() + 0x10, raw.begin() + 0x110);
  if (last) *last = Le16(&raw[0x114 + 16 * (n - 1) + 2]);
  return true;
}

// The weapon mods' own motions as motions for the merge: each mod's set under its private x, in the steel chair's
// bank (type 3: the one every match loads) of the three entries a match reads its weapon motions from. data false:
// the stamp only (and the pac named, so the overlay's copy is looked for). *sets: what each mod got (the setter's
// rule goes by it).
void ReadWeaponMotions(const fs::path& game, const std::vector<WeaponMotionDir>& dirs, Packs& p, std::string& stamp,
                       bool data, std::vector<svr2011::WeaponMotionSet>* sets) {
  if (dirs.empty()) return;
  static const char* const kEntries[] = {"MOT /WEAP", "MOT /WEAT", "MOT /WEPB"};
  const std::vector<uint32_t> chair = {3};
  stamp += "weapon motions 2\n" + FileStamp(game / "pac" / "bg" / "bgEtc.pac");
  for (const char* e : kEntries) p.motions["m.pac"][e][chair];
  std::vector<WeaponMotionList> lists;
  for (const auto& d : dirs) {
    lists.push_back(ReadWeaponMotionList(d.dir));
    stamp += d.dir.string() + " x " + std::to_string(d.x) + "\n" + ContentStamp(d.dir / "motions.txt") +
             ContentStamp(d.dir / "manifest.txt");
    for (const auto& [key, own] : lists.back().own)
      if (fs::path file; WeaponMotionFile(d.dir, own.second, &file)) stamp += FileStamp(file);
  }
  if (!data) return;
  const fs::path mpac = game / "pac" / "m.pac";
  const std::map<int, int> types = StockWeaponTypes(game);
  if (types.empty()) REXLOG_WARN("[svr2011] weapon motions: pac/bg/bgEtc.pac's weapon settings can't be read");
  Bytes we00;
  if (!ReadEntry(mpac, "MOT /WE00", we00)) REXLOG_WARN("[svr2011] weapon motions: m.pac has no MOT/WE00");
  struct Target {
    std::string entry;
    Bytes table;
    uint16_t last = 0;
    uint64_t added = 0;  // (bytes the weapon mods add to it)
  };
  std::vector<Target> targets;
  for (const char* e : kEntries) {
    Bytes entry, bank;
    std::vector<Motion> none;
    Target t;
    t.entry = e;
    if (ReadEntry(mpac, e, entry) && WeaponBank(entry, 3, bank) && WeaponBankMotions(bank, "", none, &t.table, &t.last))
      targets.push_back(std::move(t));
    else
      REXLOG_WARN("[svr2011] weapon motions: m.pac {} has no steel chair bank - no weapon mod's motions in it", e);
  }
  for (size_t i = 0; i < dirs.size(); ++i) {
    const std::string folder = dirs[i].dir.filename().string();
    const WeaponMotionList& l = lists[i];
    const auto type = types.find(l.like);
    if (type == types.end() || type->second < 2 || type->second > 127) {
      REXLOG_WARN("[svr2011] weapon motions: {} - like={} has no weapon type: it plays its like's motions", folder, l.like);
      continue;
    }
    // the like's own motions (MOT/WE00's bank of its type, the player's own file): the base, what a mod may give,
    // and the event table its own tracks are checked by. Without it nothing of the mod's can be judged.
    Bytes bank, table;
    std::vector<Motion> stock;
    if (we00.empty() || !WeaponBank(we00, uint32_t(type->second), bank) ||
        !WeaponBankMotions(bank, folder, stock, &table, nullptr)) {
      REXLOG_WARN("[svr2011] weapon motions: {} - this game's m.pac has no motions for weapon type {} (MOT/WE00): it "
                  "plays its like's motions", folder, type->second);
      continue;
    }
    std::map<uint16_t, std::set<uint8_t>> stock_tracks;  // id -> the tracks the like's type has
    for (const Motion& m : stock) stock_tracks[m.id].insert(m.y);
    std::map<uint32_t, Motion> set;  // (id << 8 | y)
    if (l.base)
      for (Motion& m : stock) {
        m.x = uint8_t(dirs[i].x);
        set[uint32_t(m.id) << 8 | m.y] = std::move(m);
      }
    size_t own_in = 0;
    for (const auto& [key, own] : l.own) {
      const uint16_t id = uint16_t(key >> 8);
      const auto tracks = stock_tracks.find(id);
      if (tracks == stock_tracks.end() || !tracks->second.count(uint8_t(key))) {
        REXLOG_WARN("[svr2011] weapon motions: {} - motion {} track {} is none the like's type {} has: left out (the "
                    "game never asks for it)", folder, id, key & 0xFF, type->second);
        continue;
      }
      Motion m;
      m.id = id, m.x = uint8_t(dirs[i].x), m.y = uint8_t(key), m.frames = own.first, m.pack = folder;
      fs::path file;
      std::string why;
      if (!WeaponMotionFile(dirs[i].dir, own.second, &file)) {
        why = "not a plain file name in the mod's folder";
      } else if (std::error_code ec; fs::file_size(file, ec) > 512 * 1024 || ec) {
        why = ec ? "missing" : "too big";
      } else if (!ReadAll(file, m.data)) {
        why = "can't be read";
      } else {
        WeaponTrackOk(m.data, m.frames, table, &why);
      }
      if (!why.empty()) {
        REXLOG_WARN("[svr2011] weapon motions: {} - motion {} track {} ({}) left out: {} - {}", folder, id, key & 0xFF,
                    own.second, why, l.base ? "the like's instead" : "see below");
        continue;
      }
      set[key] = std::move(m);
      ++own_in;
    }
    // Without the base a motion counts only whole: every track the like's type has of it (the person's and the
    // weapon's, the victim's too) - else the man would play the like's track beside the mod's weapon track.
    if (!l.base) {
      std::set<uint16_t> part;
      for (const auto& [key, m] : set)
        for (const uint8_t y : stock_tracks[m.id])
          if (!set.count(uint32_t(m.id) << 8 | y)) part.insert(m.id);
      for (const uint16_t id : part) {
        REXLOG_WARN("[svr2011] weapon motions: {} - motion {} left out: not all its tracks are given and the mod has no "
                    "\"base like\" line (the like's motion plays whole)", folder, id);
        for (const uint8_t y : stock_tracks[id]) set.erase(uint32_t(id) << 8 | y);
      }
    }
    if (set.empty()) continue;
    svr2011::WeaponMotionSet s;
    s.folder = folder, s.x = dirs[i].x, s.type = type->second;
    uint64_t bytes = 0;
    for (const auto& [key, m] : set) s.ids.push_back(m.id), bytes += m.data.size() + svrfmt::kBankEntryBytes;
    size_t into = 0;
    for (Target& t : targets) {
      // (the motions' events are read by the bank's own size table: the like's bank and the chair's must agree)
      if (table != t.table) {
        REXLOG_WARN("[svr2011] weapon motions: {} - {}'s steel chair bank reads events another way than the like's: "
                    "not put in (its like's motions in those matches)", folder, t.entry);
        continue;
      }
      // (the bank is loaded in every match of its kind: all the weapon mods together may add kWeaponMotionBankBytes
      // to it - the mods past that, in folder order, play their like's motions there)
      if (t.added + bytes > kWeaponMotionBankBytes) {
        REXLOG_WARN("[svr2011] weapon motions: {} - not put into {} ({} KB more than the {} KB the weapon mods may add "
                    "to a bank): its like's motions in those matches", folder, t.entry,
                    (t.added + bytes - kWeaponMotionBankBytes + 1023) / 1024, kWeaponMotionBankBytes / 1024);
        continue;
      }
      t.added += bytes;
      auto& list = p.motions["m.pac"][t.entry][chair];
      for (const auto& [key, m] : set) list.push_back(m);
      ++into;
    }
    p.count += set.size();
    REXLOG_INFO("[svr2011] weapon motions: {} - {} tracks, {} KB ({} of its own{}) as x {} into {} of {} weapon banks",
                folder, set.size(), (bytes + 1023) / 1024, own_in, l.base ? ", the rest its like's" : "", s.x, into,
                targets.size());
    if (into && sets) sets->push_back(std::move(s));
  }
  for (const Target& t : targets)
    if (t.added)
      REXLOG_INFO("[svr2011] weapon motions: {} grows by {} KB (the weapon mods' motions, in its steel chair bank)",
                  t.entry, (t.added + 1023) / 1024);
}

}  // namespace

namespace svr2011 {

const std::string& PacListFolder() { return g_folder; }

uint32_t CamMotionGrowth() {
  // (read once, at the first CREATE A MOVE-SET: the merge is long done by then; the directories only, 16 KB each)
  static const uint32_t growth = [] {
    if (g_folder != "Mods\\PacOverlay" || svr2011::NoMods()) return 0u;
    const fs::path game = rex::filesystem::GetExecutableFolder();
    const auto sizes = [](const fs::path& pac) {
      std::map<std::string, uint64_t> out;
      std::ifstream in(pac, std::ios::binary);
      Bytes head;
      std::vector<TocEntry> toc;
      if (in && ReadToc(in, head, toc))
        for (const auto& e : toc)
          if (e.type == "MVMT") out[e.name] = uint64_t(e.size256) * 0x100;
      return out;
    };
    const auto stock = sizes(game / "pac" / "m.pac"), merged = sizes(game / "Mods" / "PacOverlay" / "m.pac");
    uint64_t more = 0;
    std::string list;
    for (const auto& [name, size] : merged) {
      const auto it = stock.find(name);
      const uint64_t was = it == stock.end() ? 0 : it->second;
      if (size <= was) continue;
      more += size - was;
      list += fmt::format("{}MVMT/{} +{:.1f} MB", list.empty() ? "" : ", ", name, (size - was) / 1048576.0);
    }
    if (!more) return 0u;
    // (1 MB steps and 1 MB more: the copies round each bank up to 2 KB)
    const uint64_t grow = std::min<uint64_t>(((more + 0xFFFFF) & ~uint64_t(0xFFFFF)) + 0x100000, 256u << 20);
    REXLOG_INFO("[svr2011] move packs: CREATE A MOVE-SET's menu motions grew {:.1f} MB ({}) - its motion block "
                "gets {} MB more", more / 1048576.0, list, grow >> 20);
    return uint32_t(grow);
  }();
  return growth;
}

// The backstage mods with their own row and gimmicks (Mods/Backstage/<id>:
// manifest row= and gimmick=<entry>, gimmick.pac = a small pac holding only
// GMGB/<entry>; arena_mods.cpp) by folder name - the first one of each entry
// (arena_mods.cpp leaves a later mod with the same entry without gimmicks).
// Each is mounted as one more pac (bsgimmick.pac, bsgimmick2.pac ...): its
// line goes at the end of the overlay pac list (pacs mount in list order and a
// lookup takes the first match, so the game's own entries stay as they are).
// (File-level links aren't followed by the game's opens, only folder links: a
// gm.pac served in place of pac\gm.pac never was.)
// (one for each row there can be. The game has room [C]: its list 512 names of 64 bytes, a pac's number 16 bits, read through 6,144 bytes of
// text (WriteList: 4,346 its own, 32 more for each of them, 12 more for each merged pac named in the overlay: 5,872 with 48, so room for 22
// merged), the pacs' tables of contents 180,224 bytes (149,284 with 8 of them, 28 more for each))
constexpr size_t kMaxGimmickPacs = svr2011::kMaxBackstageRows;
std::string GimmickPacName(size_t i) { return i ? "bsgimmick" + std::to_string(i + 1) + ".pac" : "bsgimmick.pac"; }
std::vector<fs::path> BackstageGimmickPacs(const fs::path& game) {
  if (svr2011::NoMods() || svr2011::BackstageModsOff()) return {};  // (Start Without Mods / backstage mods off: no_mods.h)
  std::error_code ec;
  std::vector<fs::path> out;
  std::set<std::string> entries;
  for (const auto& d : svr2011::BackstageRowDirs(game / "Mods")) {
    const fs::path data = svr2011::BackstageDataDir(d);  // (rows of one world: one file, one name)
    if (!fs::exists(data / "gimmick.pac", ec)) continue;
    std::ifstream m(d / "manifest.txt", std::ios::binary);
    std::string line, gimmick;
    bool row = false;
    while (std::getline(m, line)) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      row |= line.rfind("row=", 0) == 0;
      if (line.rfind("gimmick=", 0) == 0) gimmick = line.substr(8);
    }
    if (!row || gimmick.size() != 4 || !entries.insert(gimmick).second) continue;
    if (out.size() < kMaxGimmickPacs) out.push_back(data / "gimmick.pac");
    else REXLOG_WARN("[svr2011] move packs: the gimmicks of {} left out: there are {} already", d.filename().string(), kMaxGimmickPacs);
  }
  return out;
}

void LoadMoveTables(const fs::path& game);  // (below: the move tables for a match's fallback, cam_mod_moves.cpp)

// ---- The entrances the packs add (CREATE AN ENTRANCE's MODS rows, cae_mod_motions.cpp):
// pacentry lines EVP? <n> (n < 10000) are entrances, EVP? <10000 + 1000k + n> their CAE parts.
// The label: the superstar mod's name (manifest name=) for a mod's own moves/, else the script's
// own name (EVP +0x22) and the game it came from (the pack.txt's first line, as the converters
// write it: "# <game> entrance <n> as 2011 <m>").
namespace {
std::mutex g_ent_mutex;
std::vector<ModEntrance> g_mod_entrances;
std::set<int> g_mod_scripts;  // every EVP number the packs add (entrances and parts)

std::string ManifestName(const fs::path& mod) {
  std::ifstream in(mod / "manifest.txt");
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("name=", 0) == 0) return line.substr(5);
  }
  return mod.filename().string();
}

std::string ScriptName(const fs::path& evp) {  // (EVP +0x22: 30 bytes, NUL padded; '_' as space)
  std::ifstream in(evp, std::ios::binary);
  char buf[0x40] = {};
  if (!in.read(buf, sizeof(buf))) return "";
  std::string s(buf + 0x22, strnlen(buf + 0x22, 30));
  std::replace(s.begin(), s.end(), '_', ' ');
  return s;
}

std::string PackGame(const fs::path& dir) {  // ("# WWE '13 entrance 246 as 2011 497" -> "WWE '13")
  std::ifstream in(dir / "pack.txt");
  std::string line;
  if (!std::getline(in, line) || line.rfind("# ", 0) != 0) return "";
  const size_t e = line.find(" entrance ");
  return e == std::string::npos ? "" : line.substr(2, e - 2);
}
}  // namespace

void SetModEntrances(const std::vector<Packs::EntryLine>& lines) {
  std::map<int, ModEntrance> ents;
  std::set<int> scripts;
  std::map<fs::path, int> per_dir;  // (entrances per pack: a mod with several gets the script name too)
  for (const auto& l : lines) {
    if (l.group.rfind("EVP", 0) != 0 || l.name.empty() || l.name.find_first_not_of("0123456789") != std::string::npos)
      continue;
    const int n = std::atoi(l.name.c_str());
    scripts.insert(n);
    if (n < 6000 && !IsStoryScene(n) && !ents.count(n)) per_dir[l.dir]++;
  }
  for (const auto& l : lines) {
    if (l.group.rfind("EVP", 0) != 0 || l.name.empty() || l.name.find_first_not_of("0123456789") != std::string::npos)
      continue;
    const int n = std::atoi(l.name.c_str());
    // (6000-9999: victory scenes, docs/VICTORY_SCENES.md; 10000+ parts; 4000-4999: Story Designer's, cutscene_mods.h)
    if (n >= 6000 || IsStoryScene(n) || ents.count(n)) continue;
    ModEntrance e;
    e.number = n;
    const std::string script = ScriptName(l.file);
    const bool mod_moves = l.dir.filename() == "moves" && l.dir.parent_path().parent_path().filename() == "Superstars";
    std::error_code ec;
    if (mod_moves || fs::exists(l.dir / "manifest.txt", ec)) {  // (a pack with a manifest: its name=, as a mod's - the
      // Mod Maker's Simple entrance porting names it after the superstar)
      e.label = ManifestName(mod_moves ? l.dir.parent_path() : l.dir);
      if (per_dir[l.dir] > 1 && !script.empty()) e.label += " - " + script;
    } else {
      const std::string game = PackGame(l.dir);
      e.label = script.empty() ? l.dir.filename().string() : script;
      if (!game.empty()) e.label += " (" + game + ")";
    }
    if (e.label.size() > 40) e.label.resize(40);
    for (int k = 0; k < 5; ++k)
      if (scripts.count(10000 + 1000 * k + n)) e.parts |= uint8_t(1u << k);
    ents[n] = e;
  }
  std::lock_guard lock(g_ent_mutex);
  g_mod_entrances.clear();
  for (auto& [n, e] : ents) g_mod_entrances.push_back(std::move(e));
  g_mod_scripts = std::move(scripts);
  if (!g_mod_entrances.empty()) REXLOG_INFO("[svr2011] move packs: {} mod entrances", g_mod_entrances.size());
}

std::vector<ModEntrance> ModEntrances() {
  std::lock_guard lock(g_ent_mutex);
  return g_mod_entrances;
}

bool EntranceScriptExists(int n) {
  // the game's own: the EVP groups of pac\evt\*.pac (EPK8 tables: groups {4CC, u16 count * 4, u16, u32},
  // 16-byte entries {name[8], sector, size}), read once
  static const std::set<int> stock = [] {
    std::set<int> s;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(rex::filesystem::GetExecutableFolder() / "pac" / "evt", ec)) {
      std::ifstream in(e.path(), std::ios::binary);
      Bytes head(0x4000);
      if (!in.read(reinterpret_cast<char*>(head.data()), 0x4000) || std::memcmp(head.data(), "EPK8", 4)) continue;
      for (size_t q = 0x800; q + 12 <= 0x4000 && Le32(&head[q]);) {
        const bool evp = !std::memcmp(&head[q], "EVP", 3);
        const uint32_t cnt = Le16(&head[q + 4]) / 4;
        q += 12;
        for (uint32_t i = 0; i < cnt && q + 16 <= 0x4000; ++i, q += 16) {
          const std::string nm(reinterpret_cast<char*>(&head[q]), 8);
          if (evp && std::isdigit(static_cast<unsigned char>(nm[0]))) s.insert(std::atoi(nm.c_str()));
        }
      }
    }
    REXLOG_INFO("[svr2011] move packs: {} stock entrance scripts", s.size());
    return s;
  }();
  if (stock.count(n)) return true;
  std::lock_guard lock(g_ent_mutex);
  return g_mod_scripts.count(n) != 0;
}

// Moves the installed DLC packages bring: ids with a record and category bits in a package's own misc.pac MOVS/WAZE
// (report 723277: a Created Superstar's DLC taunts 7353 / 7430 / 7432 and 4730, chosen in CREATE A MOVE-SET, swapped
// for the category's default in every match by NoMotionMove - their motions sit in the package's m_dlc02 / mpsp_dlc02
// per-wrestler records under other ids, not as motion ids equal to the move's, so the motion-id rule can't see them).
// The game plays them: never judged "no motion".
std::vector<bool> g_dlc_moves;
std::mutex g_dlc_moves_mutex;
std::vector<bool> ReadDlcMoveIds(const fs::path& dlc_root) {
  std::vector<bool> ids;
  std::error_code ec;
  if (dlc_root.empty() || !fs::is_directory(dlc_root, ec)) return ids;
  size_t n = 0;
  for (const auto& pkg : fs::directory_iterator(dlc_root, ec)) {
    Bytes blob;
    if (!ReadEntry(pkg.path() / "pac" / "misc.pac", "MOVS/WAZE", blob)) continue;
    const Bytes w = svrfmt::Unpack(blob);
    if (w.size() < 272) continue;
    if (ids.empty()) ids.assign(65536, false);
    for (uint32_t k = 0, c = Le32(w.data() + 4); k < c && 272 + size_t(k + 1) * 160 <= w.size(); ++k) {
      const uint8_t* r = w.data() + 272 + size_t(k) * 160;
      if (std::any_of(r, r + 16, [](uint8_t b) { return b != 0; }) && !ids[Le16(r + 0x90)]) ids[Le16(r + 0x90)] = true, ++n;
    }
  }
  if (n) REXLOG_INFO("[svr2011] move packs: {} moves with records in the installed DLC packages' misc.pac (never judged "
                     "\"no motion\")", n);
  return ids;
}

void InstallMovePacks(rex::filesystem::VirtualFileSystem* vfs, const fs::path& dlc_root) {
  if (const char* v = std::getenv("SVR2011_TEST_PLIST"); v && *v) {  // (test aid: a folder made by hand)
    g_folder = v;
    return;
  }
  const fs::path game = rex::filesystem::GetExecutableFolder();
  {
    std::vector<bool> dlc_moves = ReadDlcMoveIds(dlc_root);
    std::lock_guard lock(g_dlc_moves_mutex);
    g_dlc_moves = std::move(dlc_moves);
  }
  if (svr2011::NoMods()) {  // (Start Without Mods: the overlay left as it is, the stock tables - no_mods.h)
    REXLOG_INFO("[svr2011] move packs: started without mods - none merged, the overlay kept");
    LoadMoveTables(game);
    return;
  }
  const fs::path overlay = game / "Mods" / "PacOverlay";
  std::error_code ec;
  // the packs: superstar mods' moves/ folders and Mods/Moves/<pack>
  std::vector<fs::path> dirs;
  // (attire mods replacing an attire the game's pac has: generated packs, a pacentry line each)
  PrepareAttirePacks(game, dlc_root);
  // (stock looks - Mods\StockLooks\looks.txt: Create-a-Superstar parts on stock attires, generated packs the same way)
  PrepareStockLooks(game);
  // (title mods: their belt models, pacentry lines into evt\evtobj.pac - title_mods.h; own belts get their band
  // first - title_new.h PrepareTitleBelts: a moved one's copy is read from titlebelts, its own pack.txt left out)
  const std::set<std::string> moved_belts = svr2011::PrepareTitleBelts(game);
  std::vector<fs::path> roots = {game / "Mods" / "Superstars", game / "Mods" / "Moves",
                                 game / "Mods" / "SuperstarOverlay" / "attirepacks",
                                 game / "Mods" / "SuperstarOverlay" / "stocklooks", game / "Mods" / "Titles",
                                 game / "Mods" / "SuperstarOverlay" / "cutscenes",  // (cutscene_mods.h: generated)
                                 game / "Mods" / "SuperstarOverlay" / "titlebelts"};
  // (test aid SVR2011_TEST_PACKS=<folder>: the packs from <folder>/Superstars/*/moves and <folder>/Moves/* only -
  // a big merge timed without the player's mods; the overlay is still Mods/PacOverlay)
  if (const char* v = std::getenv("SVR2011_TEST_PACKS"); v && *v) {
    roots = {fs::u8path(v) / "Superstars", fs::u8path(v) / "Moves"};
    REXLOG_INFO("[svr2011] move packs: test packs from {}", v);
  }
  for (const fs::path& root : roots)
    for (const auto& e : fs::directory_iterator(root, ec)) {
      if (!svr2011::IsModOn(e)) continue;
      if (root.filename() == "Titles" && moved_belts.count(e.path().filename().string())) continue;  // (its copy's instead)
      const fs::path d = root.filename() == "Superstars" ? e.path() / "moves" : e.path();
      if (fs::exists(d / "pack.txt", ec)) dirs.push_back(d);
    }
  std::sort(dirs.begin(), dirs.end());
  RestoreDlcOrig(dlc_root);  // (an older build's merge into the package undone)
  const std::vector<fs::path> gms = BackstageGimmickPacs(game);
  const auto remove_gimmick_pacs = [&] {
    for (size_t i = 0; i < kMaxGimmickPacs; ++i) fs::remove(overlay / GimmickPacName(i), ec);
  };
  // (weapon mods with motions of their own: weapon_motions.h)
  const std::vector<WeaponMotionDir> weapon_dirs = WeaponMotionDirs(game);
  std::vector<svr2011::WeaponMotionSet> weapon_sets;
  if (weapon_dirs.empty()) fs::remove(overlay / "weapon_motions.txt", ec);
  if (dirs.empty() && gms.empty() && weapon_dirs.empty()) {
    for (const char* f : {"m.pac", "misc.pac", "mpsp.pac", "gm.pac", "plist360.h", "plist360_4x3.h", "stamp.txt", "left_out.txt"})
      fs::remove(overlay / f, ec);  // (nothing to serve: free the space)
    remove_gimmick_pacs();
    fs::remove_all(overlay / "evt", ec);
    fs::remove_all(overlay / "dlc", ec);
    {  // (a removed pack's move in a save: judged by the game's motion ids - kept, else read once if packs ever were)
      std::vector<bool> ids;
      const auto mpacs = MotionPacs(game, dlc_root);
      const std::string st = MotionStamp(mpacs);
      std::error_code e2;
      const uintmax_t had = fs::file_size(overlay / "pack_moves.txt", e2);
      if (!LoadMotionIds(overlay / "motion_ids.bin", st, ids) && !e2 && had > 0) {
        const auto t0 = std::chrono::steady_clock::now();
        ids = ReadMotionIds(mpacs);
        SaveMotionIds(overlay / "motion_ids.bin", st, ids);
        REXLOG_INFO("[svr2011] move packs: the game's motion ids read for the removed packs' moves ({} ms)",
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
      }
      SetMotionIds(std::move(ids));
    }
    LoadMoveTables(game);  // (a removed pack's moves in movesets: the match fallback still needs the tables)
    return;
  }
  // (two packs' moves on one id: who plays where - MovedIds. Beside the packs' folders.)
  // (the file is this game's own, also with the test aid's packs from elsewhere: a test writes nothing there)
  const fs::path mods_folder = roots[0].parent_path();
  const fs::path ids_file = game / "Mods" / "move_ids.txt";
  {
    Bytes text;
    std::lock_guard lock(g_moved_mutex);
    g_moved = ReadAll(ids_file, text) ? ParseMoved(std::string(text.begin(), text.end())) : MovedIds{};
  }
  const auto ids_stamp = [&] {  // (in the overlay's stamp: nothing when no move was moved)
    const std::string text = MovedText(g_moved);
    return text.empty() ? text : "move ids\n" + text;
  };
  const auto moved_of = [&](const fs::path& d) -> const MovedOfPack* {
    const auto it = g_moved.moved.find(PackKey(d));
    return it == g_moved.moved.end() ? nullptr : &it->second;
  };
  Packs packs;
  std::string stamp;
  // (data false: the stamp and lists only; the motion files are read when merging)
  auto read_packs = [&](bool data) {
    if (!data) {
      std::lock_guard lock(g_ahead_mutex);
      g_ahead_list.clear();
    }
    packs = Packs{};
    stamp = std::string(kFormat) + "\n";
    std::map<std::pair<std::string, std::string>, std::set<uint16_t>> pack_ids;
    int at = 0;
    if (data) svr2011::StartupStep("Reading move packs", int(dirs.size()));  // (startup_pump.h: the loading bar)
    for (const auto& d : dirs) {
      // (a mod's own moves\ folder: the mod's name; a pack with a manifest: its name=; else the folder's)
      if (data) svr2011::StartupItem(++at, ManifestName(d.filename() == "moves" ? d.parent_path() : d));
      std::set<uint16_t> before;
      for (const auto& [id, b] : packs.waze) before.insert(id);
      for (const auto& [id, n] : packs.names) before.insert(id);
      for (const auto& [id, c] : packs.copies) before.insert(id);
      ReadPack(d, packs, stamp, data, moved_of(d));
      stamp += ContentStamp(d / "pack.txt");
      // (its moves: the ids it adds - a superstar mod's moves/ folder, or Mods/Moves/<pack>)
      const bool star = d.filename() == "moves";
      const std::string kind = star ? "Superstars" : d.parent_path().filename().string();
      if (kind != "Superstars" && kind != "Moves") continue;
      auto& ids = pack_ids[{kind, (star ? d.parent_path() : d).filename().string()}];
      for (const auto& [id, b] : packs.waze) if (!before.count(id)) ids.insert(id);
      for (const auto& [id, n] : packs.names) if (!before.count(id)) ids.insert(id);
      for (const auto& [id, c] : packs.copies) if (!before.count(id)) ids.insert(id);
    }
    {
      std::lock_guard lock(g_pack_ids_mutex);
      g_pack_ids = std::move(pack_ids);
    }
    weapon_sets.clear();
    ReadWeaponMotions(game, weapon_dirs, packs, stamp, data, &weapon_sets);
    // (the game's own files too - in both reads, or the saved stamp never
    // matches the next start's and every start merges again)
    for (const char* f : {"m.pac", "misc.pac", "mpsp.pac", "plist360.h", "plist360_4x3.h"})
      stamp += FileStamp(game / "pac" / f);
    for (const auto& [pac, e] : packs.entries)
      if (!DlcEntryPac(pac)) stamp += FileStamp(game / "pac" / PacPath(pac));  // (a DLC's: dlc_stamp)
    for (const auto& gm : gms) stamp += "gimmick " + gm.string() + " " + FileStamp(gm);
  };
  const auto t_start = std::chrono::steady_clock::now();
  auto ms_since = [](std::chrono::steady_clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count();
  };
  read_packs(false);
  const auto stamp_ms = ms_since(t_start);
  SetModEntrances(packs.entry_lines);
  WarnOverrides(packs);
  std::set<std::string> pacs;
  for (const auto& [pac, e] : packs.motions) pacs.insert(Lower(pac));
  std::set<std::string> dlc_entry_pacs;  // (pacentry lines into a DLC package's own pacs: DlcCopies, not the overlay's)
  for (const auto& [pac, e] : packs.entries)
    (DlcEntryPac(pac) ? dlc_entry_pacs : pacs).insert(pac);  // ("evt\nyujyo5.pac": WriteList maps pac\evt\... to it)
  if (!packs.waze.empty() || !packs.names.empty() || !packs.copies.empty() || !packs.exh.empty() || !packs.evt.empty() ||
      !packs.mbd.empty())
    pacs.insert("misc.pac");
  g_waze = packs.waze;
  g_names = packs.names;
  g_copies = packs.copies;
  // (the DLC packages' pacs the packs go into: copies in the overlay - a package installed again, or another,
  // merges again)
  std::set<std::string> dlc_wanted = pacs;
  dlc_wanted.insert(dlc_entry_pacs.begin(), dlc_entry_pacs.end());
  std::vector<DlcCopy> dlc = DlcCopies(dlc_root, overlay, dlc_wanted);
  auto dlc_stamp = [&] {
    std::string s;
    std::set<fs::path> packages;
    for (const auto& c : dlc) {
      s += "dlc " + c.package.filename().string() + "/" + FileStamp(c.file);
      packages.insert(c.package);
    }
    for (const auto& p : packages)
      for (const fs::path& cat : DlcCatalogs(p)) s += "dlc " + p.filename().string() + "/" + FileStamp(cat);
    return s;
  };
  // (a served copy needs its package's catalogs beside it: the game would read it at the old places)
  auto dlc_complete = [&] {
    for (const auto& c : dlc)
      if (fs::exists(c.copy, ec))
        for (const fs::path& cat : DlcCatalogs(c.package))
          if (!fs::exists(c.copy.parent_path() / "info" / cat.filename(), ec)) return false;
    return true;
  };
  const MergeLock lock(overlay);  // (another game merging the same folder: its result, or ours after it)
  {
    std::ifstream old(overlay / "stamp.txt", std::ios::binary);
    std::string was((std::istreambuf_iterator<char>(old)), std::istreambuf_iterator<char>());
    // (the stamp holds the packs' full paths. On Windows the same folder can arrive spelled another way - the
    // launcher's game folder as launcher.ini has it, a double-click on svr2011.exe as Explorer has it: other
    // letter case or slashes read as "changed" and the packs were merged again, after a Preinstall too (15 Dec
    // 2026). Compared without case and slash direction; what is written stays as it was, so stamps made
    // before this still match. A junction or another drive letter is still another path.)
    const auto same_stamp = [](std::string a, std::string b) {
#if defined(_WIN32)
      for (std::string* t : {&a, &b})
        for (char& c : *t) c = c == '/' ? '\\' : (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
#endif
      return a == b;
    };
    bool have = same_stamp(was, stamp + ids_stamp() + dlc_stamp());
    for (const auto& p : pacs) have &= fs::exists(overlay / PacPath(p), ec);
    for (size_t i = 0; i < gms.size(); ++i) have &= fs::exists(overlay / GimmickPacName(i), ec);
    have &= dlc_complete();
    if (have) {
      if (const std::string why = OverlayDamage(game, overlay, pacs, dlc); !why.empty()) {
        REXLOG_WARN("[svr2011] move packs: the overlay's files don't match ({}) - merging again", why);
        have = false;
      }
    }
    if (have) {
      LinkDlcCopies(vfs, overlay, dlc);
      if (!weapon_dirs.empty()) svr2011::LoadWeaponMotionSets(overlay / "weapon_motions.txt");  // (the last merge's)
      Register(vfs, overlay);
      g_folder = "Mods\\PacOverlay";
      REXLOG_INFO("[svr2011] move packs: {} packs ({} items), overlay up to date (lists read in {} ms, checked in {} ms)",
                  dirs.size(), packs.count, stamp_ms, ms_since(t_start));
      {  // (the moves the merge left the body motion of out: BuildMotionFile; an older build's overlay: found now)
        std::set<uint16_t> ids;
        if (fs::exists(overlay / "left_out.txt", ec)) {
          std::ifstream in(overlay / "left_out.txt");
          for (int id; in >> id;)
            if (id > 0 && id < 65536) ids.insert(uint16_t(id));
        } else {
          const auto t_look = std::chrono::steady_clock::now();
          ids = LeftOutNow(game, packs);
          std::string list;
          for (uint16_t id : ids) list += std::to_string(id) + "\n";
          WriteWhole(overlay / "left_out.txt", Bytes(list.begin(), list.end()));
          REXLOG_INFO("[svr2011] move packs: left_out.txt made without a merge - {} move(s) whose body motion a bank "
                      "left out ({} ms)", ids.size(), ms_since(t_look));
        }
        std::lock_guard lock(g_motionless_mutex);
        g_motionless.insert(ids.begin(), ids.end());
      }
      {  // (the game's motion ids: kept by the last merge - an older build's overlay has none until the next)
        std::vector<bool> ids;
        const auto mpacs = MotionPacs(game, dlc_root);
        if (LoadMotionIds(overlay / "motion_ids.bin", MotionStamp(mpacs), ids)) SetMotionIds(std::move(ids));
        else REXLOG_INFO("[svr2011] move packs: no motion id list yet (the next merge makes it): moves with no motion "
                         "aren't judged");
      }
      LoadMoveTables(game);
      return;
    }
  }
  REXLOG_INFO("[svr2011] move packs: merging {} packs ({} items) into {} (lists read in {} ms) ...", dirs.size(),
              packs.count, overlay.string(), stamp_ms);
  // (the player sees why the picture is still black - Android: a note over it, startup_pump.h; report b7f723)
  // (short: a toast shows 2 lines - the Fold cut the longer text after "after a mod ...")
  svr2011::StartupNote("Preparing your mods (" + std::to_string(dirs.size()) + " move packs) - please wait");
  struct NoteEnd {
    ~NoteEnd() { svr2011::StartupNote(""); }
  } note_end;
  const auto t_merge = std::chrono::steady_clock::now();
  bool ids_changed = false;
  {  // (moves of two packs on one id: the later pack's gets its own - before the packs are read with their ids)
    const auto t_ids = std::chrono::steady_clock::now();
    {
      std::lock_guard lock(g_moved_mutex);
      ids_changed = FindSharedIds(dirs, game, dlc_root, overlay, mods_folder);
    }
    if (ids_changed) {
      const std::string text = MovedText(g_moved);
      if (!WriteWhole(ids_file, Bytes(text.begin(), text.end())))
        REXLOG_WARN("[svr2011] move packs: {} could not be written - the moved moves' ids hold for this start only", ids_file.string());
      // (what the lists' read noted under the ids the packs write: read again below)
      for (auto& f : g_ymbs_motion) f = false;
      std::lock_guard lock(g_motionless_mutex);
      g_pack_motion_ids.clear();
      g_motionless.clear();
    }
    if (ids_changed || !g_moved.moved.empty())
      REXLOG_INFO("[svr2011] move packs: moves on an id of their own (two packs shared it): {} pack(s), looked at in {} ms",
                  g_moved.moved.size(), ms_since(t_ids));
  }
  {
    const std::string checked = stamp;
    ReadAhead();
    read_packs(true);  // (now the motion files too)
    if (ids_changed) g_waze = packs.waze, g_names = packs.names, g_copies = packs.copies;
    {
      std::lock_guard lock(g_ahead_mutex);
      g_ahead.clear();  // (any not taken)
    }
    REXLOG_INFO("[svr2011] move packs: the packs' files read in {} ms", ms_since(t_merge));
    if (stamp != checked) REXLOG_WARN("[svr2011] move packs: a pack changed while it was read");
  }
  fs::create_directories(overlay, ec);
  fs::remove(overlay / "stamp.txt", ec);
  bool ok = true;
  std::vector<bool> stock_motions;  // (the game's own motion ids: a left-out body motion it has still plays)
  {  // (the motions the game and the packs have: a pack motion going on to none of them is cleared, BankInsert)
    const std::vector<fs::path> mpacs = MotionPacs(game, dlc_root);
    g_known_motions = ReadMotionIds(mpacs);
    size_t n = 0;
    for (bool b : g_known_motions) n += b;
    if (n >= 1000) {
      stock_motions = g_known_motions;
      SaveMotionIds(overlay / "motion_ids.bin", MotionStamp(mpacs), stock_motions);
    }
    SetMotionIds(stock_motions);
    for (const auto& [pac, entries] : packs.motions)
      for (const auto& [type_name, banks] : entries)
        for (const auto& [path, motions] : banks)
          for (const auto& m : motions) g_known_motions[m.id] = true;
    if (n < 1000) g_known_motions.clear();  // (the game's motions not read: nothing judged)
    REXLOG_INFO("[svr2011] move packs: {} motion ids in the game's m.pac / mpsp.pac and its DLC's ({} pacs)", n, mpacs.size());
  }
  {
    std::lock_guard lock(g_motionless_mutex);
    g_left_out.clear();
  }
  svr2011::StartupStep("Merging move packs", int(packs.motions.size()));
  int pac_at = 0;
  for (const auto& [pac, entries] : packs.motions) {
    svr2011::KeepWindowAlive();
    svr2011::StartupItem(++pac_at, pac);
    ok = ok && BuildMotionPac(game, overlay, Lower(pac), entries);
  }
  svr2011::StartupStep("Merging move packs");  // (the tables and entrances after the pacs: no count)
  {  // (the moves whose body motion a bank left out: g_motionless, and left_out.txt for the starts that don't merge)
    std::string list;
    std::lock_guard lock(g_motionless_mutex);
    for (uint16_t id : g_left_out) {
      if (id < stock_motions.size() && stock_motions[id]) continue;
      g_motionless.insert(id);
      list += std::to_string(id) + "\n";
    }
    WriteWhole(overlay / "left_out.txt", Bytes(list.begin(), list.end()));
  }
  svr2011::KeepWindowAlive();
  if (ok && pacs.count("misc.pac")) ok = BuildMisc(game, overlay, packs);
  fs::remove_all(overlay / "evt", ec);  // (entry pacs: copies of the game's with the packs' entries)
  // the entrance props first: a copy of evtobj.pac that can't be made (its table full, the disk) leaves the
  // packs' props out, and their entrance scripts use the game's props named by propfallback lines
  if (const auto obj = packs.entries.find(kPropPac); ok && obj != packs.entries.end()) {
    svr2011::KeepWindowAlive();
    // (test aid SVR2011_TEST_NO_PROP_COPY: as if the copy couldn't be made)
    if (std::getenv("SVR2011_TEST_NO_PROP_COPY") || !BuildEntryPac(game, overlay, kPropPac, obj->second)) {
      if (packs.prop_fallback.empty()) {
        ok = false;
      } else {
        int moved = 0;
        for (auto& [pac, entries] : packs.entries)
          for (auto& [key, data] : entries)
            if (!key.compare(0, 3, "EVP")) moved += FallBackProps(data, packs.prop_fallback);
        REXLOG_WARN("[svr2011] move packs: {} could not be copied with the packs' {} prop(s) - {} entrance prop(s) "
                    "use the game's instead (propfallback)", kPropPac, obj->second.size(), moved);
        fs::remove(overlay / PacPath(kPropPac), ec);
        pacs.erase(kPropPac);
        packs.entries.erase(obj);
      }
    }
  }
  for (const auto& [pac, entries] : packs.entries) {
    svr2011::KeepWindowAlive();
    if (pac == kPropPac || pac == kEffectPac || DlcEntryPac(pac)) continue;  // (a DLC package's: its copy, MergeDlcCopy)
    ok = ok && BuildEntryPac(game, overlay, pac, entries);
  }
  // the entrances' fireworks and stage lights (gm.pac's GMEV <entrance>: which effect from which moment on): a copy that can't be
  // made leaves only them out. Without such an entry no copy lies there (an older build served a whole gm.pac)
  if (const auto fx = packs.entries.find(kEffectPac); !ok || fx == packs.entries.end()) {
    fs::remove(overlay / PacPath(kEffectPac), ec);
  } else if (!BuildEntryPac(game, overlay, kEffectPac, fx->second)) {
    REXLOG_WARN("[svr2011] move packs: {} could not be copied - the packs' entrances play without their {} timed effects", kEffectPac, fx->second.size());
    fs::remove(overlay / PacPath(kEffectPac), ec);
    pacs.erase(kEffectPac);
    packs.entries.erase(fx);
  }
  remove_gimmick_pacs();
  std::vector<std::string> extra;
  for (size_t i = 0; ok && i < gms.size(); ++i) {
    const fs::path to = overlay / GimmickPacName(i);
    if (fs::exists(to, ec)) continue;  // (left in place - a running game holds it: not linked over)
    fs::create_hard_link(gms[i], to, ec);  // (a hard link to the mod's file, else a copy)
    if (ec) {
      ec.clear();
      // (never over an entry left in place: an old link would be written through)
      fs::copy_file(gms[i], to, fs::copy_options::none, ec);
    }
    ok = !ec;
    extra.push_back(std::string("mods\\pacoverlay\\") + GimmickPacName(i));
    REXLOG_INFO("[svr2011] move packs: backstage gimmicks from {}", gms[i].string());
  }
  ok = ok && WriteList(game, overlay, "plist360.h", pacs, extra) && WriteList(game, overlay, "plist360_4x3.h", pacs, extra);
  if (!ok) {
    REXLOG_WARN("[svr2011] move packs: merging failed - the game plays without them");
    svr2011::StartupFailed("Move packs", "could not be merged - the game plays without them (the log says which file)");
    LoadMoveTables(game);
    return;
  }
  // the DLC packages' copies (from the packages' files, never written)
  fs::remove_all(overlay / "dlc", ec);
  for (const auto& c : dlc) {
    svr2011::KeepWindowAlive();
    MergeDlcCopy(c, packs);  // (a failure: the package's own plays, logged)
  }
  PatchDlcCatalogs(dlc);
  for (const auto& c : dlc)  // (a catalog that couldn't be written: that copy isn't served)
    if (fs::exists(c.copy, ec))
      for (const fs::path& cat : DlcCatalogs(c.package))
        if (!fs::exists(c.copy.parent_path() / "info" / cat.filename(), ec)) {
          REXLOG_WARN("[svr2011] move packs: DLC {}: no {} beside it - the package's own plays", c.file.filename().string(),
                      cat.filename().string());
          fs::remove(c.copy, ec);
          break;
        }
  // (a merged pac that lost one of the game's entries - never wanted: a merge only adds or replaces - is served as the
  // game's own instead: without its packs, but the game finds every file it reads)
  for (const auto& p : pacs)
    if (const std::string why = KeepsEntries(game / "pac" / PacPath(p), overlay / PacPath(p)); !why.empty()) {
      REXLOG_ERROR("[svr2011] move packs: {} after the merge - the game's own {} is served instead (its packs left out)",
                   why, p);
      fs::remove(overlay / PacPath(p), ec);  // (a link to the game's file is only unlinked, never written through)
      fs::copy_file(game / "pac" / PacPath(p), overlay / PacPath(p), ec);
    }
  {  // (a package whose served files still don't match its catalogs: its own files play)
    std::map<fs::path, std::vector<const DlcCopy*>> by_package;
    for (const auto& c : dlc)
      if (fs::exists(c.copy, ec)) by_package[c.package].push_back(&c);
    for (const auto& [package, list] : by_package) {
      std::string why = PackageMismatch(package, list);
      for (const DlcCopy* c : list)
        if (why.empty()) why = TocFits(c->copy);
      if (why.empty()) continue;
      REXLOG_WARN("[svr2011] move packs: DLC {}: {} - the package's own files play", package.filename().string(), why);
      for (const DlcCopy* c : list) fs::remove(c->copy, ec);
    }
  }
  {
    const std::string all = stamp + ids_stamp() + dlc_stamp();
    WriteWhole(overlay / "stamp.txt", Bytes(all.begin(), all.end()));
  }
  if (!weapon_dirs.empty()) {  // (what each weapon mod got: the starts that don't merge read it back)
    svr2011::SaveWeaponMotionSets(overlay / "weapon_motions.txt", weapon_sets);
    svr2011::SetWeaponMotionSets(std::move(weapon_sets));
  }
  LinkDlcCopies(vfs, overlay, dlc);
  Register(vfs, overlay);
  g_folder = "Mods\\PacOverlay";
  REXLOG_INFO("[svr2011] move packs: merged in {} ms", ms_since(t_merge));
  LoadMoveTables(game);
}

}  // namespace svr2011

// MOVS/WAZE loaded (sub_8237ED68): sub_8237E708(data) swaps its header,
// then its records are swapped and the category lists built. The game can
// load another file's than the overlay's misc.pac (with the DLCs installed,
// one without the packs' moves - Jeff Hardy's ported finisher wasn't in
// CREATE A MOVESET's list): each is patched here, as the file still is.
namespace {
// The moves a moveset can name (MoveUsable): a record with category bits, as
// the last MOVS/WAZE loaded (after the packs' patch).
std::mutex g_usable_mutex;
std::vector<bool> g_usable;  // (empty: not loaded yet)
std::vector<std::vector<uint16_t>> g_defaults;  // category -> its fallback moves in order (CategoryDefaultMove)
std::vector<int32_t> g_default_pick;             // category -> the one CategoryDefaultMove took (-1: not yet)
std::vector<bool> g_record, g_bits;  // a record with the id at all / with category bits (MoveMissing)
std::vector<uint8_t> g_special;      // each record's category bits 0-7 (categories 2 / 3: signature / finisher)
std::vector<bool> g_past_pack;       // ids a pack has given (Mods\PacOverlay\pack_moves.txt, kept across starts)
std::vector<bool> g_stock_ok;        // the stock game plays the id without packs (a record with bits, or EXH data)

// A pack's move copied (wazecopy) onto a record of 16000 and up outside its template's thousand: the game never
// starts a move there (docs/MOVE_PORTING.md 2.4) - the pair stood frozen in its first frame. Bundled Mankind 2.0.3's
// Double Axe Handle 8 on 17093 (template 11003) froze matches (report 20261101-073525-b564c9; 2.0.4 moved it).
bool NeverStarts(uint16_t id, uint16_t from) { return id >= 16000 && id / 1000 != from / 1000; }
// A pack's copy of a submission (template 21000-21499) on a record outside those ids: the game tells a hold by its
// id (sub_821B57F8 and its family test 21000-21499), so the copy plays its first part and the attacker stays in
// it - report a36c2d (Marcus Cor Von's 3903 held him on the spot while his opponent got up, every time; the
// game asked for it as a streamed motion that second), c017e9 (Sabu's SS Camel Clutch on 5962, held at frame 74).
// No record in 21000-21499 is free, so such a copy can't be moved: not usable, movesets keep the base's move.
bool HoldOffRange(uint16_t id, uint16_t from) {
  return from >= 21000 && from < 21500 && (id < 21000 || id >= 21500);
}

// MoveUsable's list and CategoryDefaultMove's table from MOVS/WAZE records as in the file (the packs' patch
// applied): at start-up from misc.pac (a match never loads MOVS/WAZE itself - CREATE A MOVE-SET does) and
// again at each load (sub_8237E708).
void SetMoveTables(const uint8_t* w) {
  std::vector<bool> usable(65536, false), record(65536, false);
  std::vector<uint8_t> special(65536, 0);
  for (uint32_t k = 0, n = Le32(w + 4); k < n; ++k) {
    const uint8_t* r = w + 272 + size_t(k) * 160;
    record[Le16(r + 0x90)] = true;
    special[Le16(r + 0x90)] = r[0];
    if (std::any_of(r, r + 16, [](uint8_t b) { return b != 0; })) usable[Le16(r + 0x90)] = true;
  }
  std::vector<bool> bits = usable;
  // (a move pack's own moves count whatever the records say: Sabu's Arabian
  // Facebuster 6861 has 2011's motions and the pack's bits but no record of
  // its own in the file - it plays)
  for (const auto& [id, b] : g_waze) usable[id] = true;
  for (const auto& [id, from] : g_copies) usable[id] = true;
  for (const auto& [id, n] : g_names) usable[id] = true;
  // (but not a copy on a record the game never starts - NeverStarts: movesets keep the base's move, a saved edit
  // the mod's own)
  for (const auto& [id, from] : g_copies)
    if (NeverStarts(id, from) || HoldOffRange(id, from)) usable[id] = false;
  // per category, the moves a slot falls back to in a match when its own has no record (cam_mod_moves.cpp), in
  // order: the game's moves (not a pack's) of that category the game always shows (unlock 512 or 1-3), then its
  // other game moves - CategoryDefaultMove takes the first one that plays (report 0afa16: category 3's first,
  // 5109, has a record and no motion in any bank - both wrestlers froze in it after a lock-up)
  std::vector<std::vector<uint16_t>> defaults(128), any(128);
  for (uint32_t k = 0, n = Le32(w + 4); k < n; ++k) {
    const uint8_t* r = w + 272 + size_t(k) * 160;
    const uint16_t id = Le16(r + 0x90), unlock = Le16(r + 0x78);
    if (!id || g_waze.count(id) || g_copies.count(id) || g_names.count(id)) continue;
    const bool shown = unlock == 512 || (unlock >= 1 && unlock <= 3);
    for (int c = 0; c < 128; ++c) {
      if (!(r[c >> 3] >> (c & 7) & 1)) continue;
      (shown ? defaults[c] : any[c]).push_back(id);
    }
  }
  for (int c = 0; c < 128; ++c) defaults[c].insert(defaults[c].end(), any[c].begin(), any[c].end());
  std::lock_guard lock(g_usable_mutex);
  g_usable = std::move(usable);
  g_defaults = std::move(defaults);
  g_default_pick.assign(128, -1);
  g_record = std::move(record);
  g_bits = std::move(bits);
  g_special = std::move(special);
}
}  // namespace

namespace svr2011 {
void LoadMoveTables(const fs::path& game) {
  const fs::path overlay = game / "Mods" / "PacOverlay" / "misc.pac";
  std::error_code ec;
  const fs::path src = !svr2011::NoMods() && fs::exists(overlay, ec) ? overlay : game / "pac" / "misc.pac";
  Bytes blob;
  if (!ReadEntry(src, "MOVS/WAZE", blob)) {
    REXLOG_WARN("[svr2011] move packs: no MOVS/WAZE in {} - no match fallback for removed moves", src.string());
    return;
  }
  Bytes w = svrfmt::Unpack(blob);
  if (w.size() < 272 + 160 || std::memcmp(w.data() + 272 + 16, "* test motion *", 15)) return;
  int fixed = 0;
  PatchWaze(w.data(), w.size(), g_waze, &fixed, g_names, g_copies);  // (the overlay's is patched already: no change)
  SetMoveTables(w.data());
  // the ids packs have given so far (this start's added): a removed pack's move keeps a cut record without
  // bits, which stock movesets' moves can have too - only a past pack's id there is "missing"
  std::vector<bool> past(65536, false);
  const fs::path list = game / "Mods" / "PacOverlay" / "pack_moves.txt";
  {
    std::ifstream in(list);
    for (int id; in >> id;)
      if (id > 0 && id < 65536) past[id] = true;
  }
  bool added = false;
  auto mark = [&](uint16_t id) {
    if (!past[id]) past[id] = true, added = true;
  };
  for (const auto& [id, b] : g_waze) mark(id);
  for (const auto& [id, nm] : g_names) mark(id);
  for (const auto& [id, from] : g_copies) mark(id);
  if (added) {
    fs::create_directories(list.parent_path(), ec);
    std::ofstream out(list, std::ios::trunc);
    for (int id = 1; id < 65536; ++id)
      if (past[id]) out << id << '\n';
  }
  // what the stock game can play without packs: its own misc.pac's records with bits and EXH data
  std::vector<bool> stock_ok(65536, false);
  Bytes sw, sd;
  if (ReadEntry(game / "pac" / "misc.pac", "MOVS/WAZE", sw)) {
    const Bytes w0 = svrfmt::Unpack(sw);
    if (w0.size() >= 272)
      for (uint32_t k = 0, n = Le32(w0.data() + 4); k < n && 272 + size_t(k + 1) * 160 <= w0.size(); ++k) {
        const uint8_t* r = w0.data() + 272 + size_t(k) * 160;
        if (std::any_of(r, r + 16, [](uint8_t b) { return b != 0; })) stock_ok[Le16(r + 0x90)] = true;
      }
  }
  if (ReadEntry(game / "pac" / "misc.pac", "WAZA/DATA", sd)) {
    std::vector<svrfmt::PachEntry> kids, groups;
    if (svrfmt::PachRead(svrfmt::Unpack(sd), kids) && !kids.empty() && svrfmt::PachRead(svrfmt::Unpack(kids[0].data), groups))
      for (const auto& g : groups) {
        const Bytes t = svrfmt::Unpack(g.data);
        if (t.size() < 8 || std::memcmp(t.data(), "EXH", 3)) continue;
        for (size_t o = 8; o + 36 <= t.size(); o += 36) stock_ok[Le16(t.data() + o)] = true;
      }
  }
  {
    std::lock_guard lock(g_usable_mutex);
    g_past_pack = std::move(past);
    g_stock_ok = std::move(stock_ok);
  }
  {
    std::string never;
    for (const auto& [id, from] : g_copies)
      if (NeverStarts(id, from)) never += fmt::format(" {} (from {})", id, from);
    if (!never.empty())
      REXLOG_WARN("[svr2011] move packs: moves on records the game never starts (16000 and up outside the template's "
                  "thousand - not usable, movesets keep other moves; port them again):{}", never);
  }
  {
    std::string holds;
    for (const auto& [id, from] : g_copies)
      if (HoldOffRange(id, from)) holds += fmt::format(" {} (from {})", id, from);
    if (!holds.empty())
      REXLOG_WARN("[svr2011] move packs: submissions copied outside 21000-21499 - the game holds the attacker in their "
                  "first part (not usable, movesets keep other moves):{}", holds);
  }
  {
    std::string gone;
    std::set<uint16_t> ids;
    {
      std::lock_guard lock(g_motionless_mutex);  // (a copy: MoveUsable takes the lock too)
      ids = g_motionless;
    }
    for (uint16_t id : ids)
      if (svr2011::MoveUsable(id) == 0) gone += " " + std::to_string(id);
    if (!gone.empty())
      REXLOG_WARN("[svr2011] move packs: moves without their motion files, or with them left out of the game's banks "
                  "(not usable - movesets keep other moves):{}", gone);
  }
  REXLOG_INFO("[svr2011] move packs: move tables from {} ({} records)", src.filename().string(), Le32(w.data() + 4));
}
}  // namespace svr2011

namespace svr2011 {
// (g_waze / g_names / g_copies are set once at start-up, before the game runs)
bool PackMove(uint16_t id) { return g_waze.count(id) || g_names.count(id) || g_copies.count(id); }

std::vector<uint16_t> CategoryDefaultMoves(int category) {
  std::lock_guard lock(g_usable_mutex);
  return category >= 0 && size_t(category) < g_defaults.size() ? g_defaults[category] : std::vector<uint16_t>{};
}

uint16_t CategoryDefaultMove(int category) {
  std::vector<uint16_t> list;
  {
    std::lock_guard lock(g_usable_mutex);
    if (category < 0 || size_t(category) >= g_defaults.size()) return 0;
    if (size_t(category) < g_default_pick.size() && g_default_pick[category] >= 0) return uint16_t(g_default_pick[category]);
    list = g_defaults[category];
  }
  // (the first that plays: a motion the game or a pack has, a record the game starts - not one the match would
  // freeze in, as 0afa16's 5109; none of them: the first, as before)
  uint16_t pick = list.empty() ? 0 : list.front();
  for (const uint16_t id : list)
    if (!NoMotionMove(id) && !MoveMissing(id, true) && StockPlays(id)) {
      pick = id;
      break;
    }
  std::lock_guard lock(g_usable_mutex);
  if (size_t(category) < g_default_pick.size()) g_default_pick[category] = pick;
  return pick;
}

// ---- two packs on one id (MovedIds)

uint16_t MovedMoveId(const std::string& kind, const std::string& folder, uint16_t id) {
  std::lock_guard lock(g_moved_mutex);
  if (const auto m = g_moved.moved.find(kind + "/" + folder); m != g_moved.moved.end())
    if (const auto l = m->second.find(id); l != m->second.end()) return l->second.to;
  return id;
}

std::vector<std::pair<uint16_t, uint16_t>> MovedMoves(const std::string& kind, const std::string& folder) {
  std::vector<std::pair<uint16_t, uint16_t>> out;
  std::lock_guard lock(g_moved_mutex);
  if (const auto m = g_moved.moved.find(kind + "/" + folder); m != g_moved.moved.end())
    for (const auto& [from, l] : m->second) out.push_back({from, l.to});
  return out;
}

uint32_t MovedMovesHash(const std::string& kind, const std::string& folder) {
  uint32_t h = 0;
  for (const auto& [from, to] : MovedMoves(kind, folder)) h = (h ^ (uint32_t(from) << 16 | to)) * 16777619u + 0x9E3779B9u;
  return h;
}

std::string SharedMoveNote(uint16_t id) {
  std::lock_guard lock(g_moved_mutex);
  const auto h = g_moved.hold.find(id);
  if (h == g_moved.hold.end()) return "";
  std::string others;
  for (const auto& [pack, ids] : g_moved.moved)
    if (const auto l = ids.find(id); l != ids.end())
      others += (others.empty() ? "" : ", ") + pack + "'s on " + std::to_string(l->second.to);
  return others.empty() ? "" : h->second.pack + "'s plays on " + std::to_string(id) + ", " + others;
}

std::vector<std::pair<std::string, std::string>> MovePacks() {
  std::lock_guard lock(g_pack_ids_mutex);
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& [pack, ids] : g_pack_ids)
    if (!ids.empty()) out.push_back(pack);
  return out;
}

std::vector<uint16_t> MovePackMoves(const std::string& kind, const std::string& folder) {
  std::lock_guard lock(g_pack_ids_mutex);
  const auto it = g_pack_ids.find({kind, folder});
  return it == g_pack_ids.end() ? std::vector<uint16_t>{} : std::vector<uint16_t>(it->second.begin(), it->second.end());
}

int MoveHasCategory(uint16_t id, int category) {
  if (category < 0 || category > 7) return -1;
  std::lock_guard lock(g_usable_mutex);
  if (g_special.empty()) return -1;
  return g_special[id] >> category & 1;
}

std::string MovePackOf(uint16_t id) {
  std::lock_guard lock(g_pack_ids_mutex);
  for (const auto& [pack, ids] : g_pack_ids)
    if (ids.count(id)) return pack.first + "/" + pack.second;
  return {};
}

bool StockPlays(uint16_t id) {
  std::lock_guard lock(g_usable_mutex);
  return g_stock_ok.empty() || g_stock_ok[id];  // (tables not loaded: nothing to judge by)
}

bool NoMotionMove(uint16_t id) {
  // (not the created finishers' ids, 16001-19999 and 30000-30999 - cam_mod_moves.cpp CreatedFinisher: 213 of the
  // 637 records are theirs, and a player's created finisher has no motion in any pac - the game makes it)
  if (!id || (id >= 16001 && id <= 19999) || (id >= 30000 && id <= 30999)) return false;
  {
    std::lock_guard lock(g_usable_mutex);
    if (g_bits.empty() || !g_bits[id]) return false;  // (no record with category bits: not this rule's)
    std::lock_guard dlc_lock(g_dlc_moves_mutex);
    // (an installed DLC package's move - ReadDlcMoveIds - unless a pack has ever given that id: a pack's own move
    // under a DLC id still needs its motions checked)
    if (!g_dlc_moves.empty() && g_dlc_moves[id] && (g_past_pack.empty() || !g_past_pack[id])) return false;
  }
  std::lock_guard lock(g_motionless_mutex);
  return !g_motion_ids.empty() && !g_motion_ids[id] && !g_pack_motion_ids.count(id);
}

bool MoveMissing(uint16_t id, bool local) {
  // a record with bits and no motion anywhere (a save's removed or renumbered pack move - 30073), a pack's move
  // whose motions are missing or left out of a bank (g_motionless), else only a move a pack gave once, no pack
  // gives now and the stock game can't play: stock movesets name moves without records, bits or EXH data that
  // play fine, so nothing wider can be trusted
  if (!id) return false;
  if (local && NoMotionMove(id)) return true;
  if (PackMove(id)) {
    if (!local) return false;
    std::lock_guard lock(g_motionless_mutex);
    return g_motionless.count(id) > 0;
  }
  std::lock_guard lock(g_usable_mutex);
  if (g_past_pack.empty() || !g_past_pack[id]) return false;
  return g_stock_ok.empty() || !g_stock_ok[id];
}

int MoveUsable(uint16_t id) {
  {
    std::lock_guard lock(g_usable_mutex);
    if (g_usable.empty()) return -1;
    if (!g_usable[id]) return 0;
  }
  if (NoMotionMove(id)) return 0;
  std::lock_guard lock(g_motionless_mutex);
  return g_motionless.count(id) ? 0 : 1;
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_8237E708);
REX_HOOK_RAW(sub_8237E708) {
  const uint32_t data = ctx.r3.u32;
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_WAZE_LOAD"); return v && *v == '0'; }();
  if (data && (!g_waze.empty() || !g_names.empty() || !g_copies.empty()) && !off) {
    uint8_t* w = base + data;
    const size_t size = 272 + size_t(Le32(w + 4)) * 160;
    int fixed = 0;
    const int set = Le32(w + 4) < 20000 ? PatchWaze(w, size, g_waze, &fixed, g_names, g_copies) : -1;
    static int logged = 0;
    if (logged++ < 4)
      REXLOG_INFO("[svr2011] move packs: MOVS/WAZE loaded ({} records): {} moves set, {} category counts updated",
                  Le32(w + 4), set, fixed);
  }
  if (data && Le32(base + data + 4) < 20000 && !std::memcmp(base + data + 272 + 16, "* test motion *", 15))
    SetMoveTables(base + data);  // (records still as in the file: id at +0x90, bits +0..+15)
  __imp__sub_8237E708(ctx, base);
}

// A moveset's move by slot (r3 slot, r4 moveset; sub_8237D4C8 looks it up in
// its category's list): NULL when the move isn't in that list, and these
// callers read the record without a check (+115 / +116: CREATE A MOVESET's
// signature / finisher slots crashed, read of 0x74, on a mod whose profile
// was its slot's placeholder - move 15271, which doesn't exist). They
// get record 0 instead ("* test motion *": its bytes there are 0, as the code
// takes for none, and it is in no category). Other callers check for NULL.
REX_EXTERN(__imp__sub_82379158);
REX_HOOK_RAW(sub_82379158) {
  const uint32_t lr = uint32_t(ctx.lr), slot = ctx.r3.u32, moveset = ctx.r4.u32;
  __imp__sub_82379158(ctx, base);
  if (ctx.r3.u32) return;
  switch (lr) {
    case 0x82B9E1DC: case 0x82BA69E4: case 0x82B9C2E4: case 0x823797FC: case 0x82BA6424: break;
    default: return;
  }
  auto rd = [&](uint32_t a) { const uint8_t* p = base + a; return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; };
  const uint32_t table = rd(0x82E3C214);
  const uint32_t first = table ? rd(table + 60) : 0;
  if (!first) return;
  ctx.r3.u64 = first;
  static int logged = 0;
  if (logged++ < 8) {
    const uint32_t id = moveset ? (uint32_t(base[moveset + (slot + 2) * 2]) << 8 | base[moveset + (slot + 2) * 2 + 1]) : 0;
    REXLOG_WARN("[svr2011] moveset: slot {} move {} not in its list (caller {:08X}) - none shown", slot, id, lr);
  }
}

// "Is this motion streamed (YMBs)": sub_82154F00(id) -> its byte in the game's
// motion flag table (*0x82DDBBE4, bound *0x82DDBBE0, loaded from a data file:
// set for the stock YMBs ids, 9000-9779). The motion code goes by it - 0 sends
// a YMBs motion down the keyframe path (sub_82309798 -> 82394360, sub_823B8F30):
// a pack's new YMBs taunt (3894, even with stock 9602's own data) held one
// pose its whole length. A pack's YMBs motion ids answer 1.
REX_EXTERN(__imp__sub_82154F00);
REX_HOOK_RAW(sub_82154F00) {
  const uint32_t id = ctx.r3.u32 & 0x7FFF;
  __imp__sub_82154F00(ctx, base);
  if ((ctx.r3.u32 & 0xFF) || !g_ymbs_motion[id].load(std::memory_order_relaxed)) return;
  ctx.r3.u64 = 1;
  static std::atomic<bool> told[0x8000] = {};
  if (!told[id].exchange(true)) REXLOG_INFO("[svr2011] move packs: motion {} streamed (YMBs, a pack's)", id);
}

// A motion's face event (op 68: [68, n, frames]; sub_823C3F98 -> sub_823B3130 -> here with r4 = n - 1) looks
// n - 1 up in the game's table at 0x82DA1540 - 18 entries (0-17; what follows is other data) - and reads the
// face's s16 at that entry. A ported motion with n past 18 read far outside it: the match thread faulted and
// both wrestlers stayed in the move (report 001255: The Brian Kendrick and Matt Striker in motion 7430, entry
// 126 = 0x41000000). Such an event is skipped (the face keeps its expression) and logged once a motion.
constexpr uint32_t kFaceEntries = 18;
thread_local uint32_t t_face_char = 0;  // (the character whose op 68 is running: sub_823C3F98's r4, for the log)
REX_EXTERN(__imp__sub_823C3F98);
REX_HOOK_RAW(sub_823C3F98) {
  t_face_char = ctx.r4.u32;
  __imp__sub_823C3F98(ctx, base);
  t_face_char = 0;
}
REX_EXTERN(__imp__sub_823B6EE0);
REX_HOOK_RAW(sub_823B6EE0) {
  // Test aids: SVR2011_TEST_FACE_INDEX=<n> - every face event (op 68) asks for entry n, as a broken ported
  // motion's did; SVR2011_TEST_FACE_GUARD=0 - no guard (the report's fault).
  static const int test_index = std::getenv("SVR2011_TEST_FACE_INDEX") ? std::atoi(std::getenv("SVR2011_TEST_FACE_INDEX")) : -1;
  static const bool guard = [] { const char* v = std::getenv("SVR2011_TEST_FACE_GUARD"); return !v || *v != '0'; }();
  if (test_index >= 0 && t_face_char) ctx.r4.u64 = uint32_t(test_index);
  // (n = 0, r4 -1: the game's own case, left alone)
  if (!guard || ctx.r4.u32 < kFaceEntries || ctx.r4.u32 == 0xFFFFFFFFu) {
    __imp__sub_823B6EE0(ctx, base);
    return;
  }
  const auto rd = [&](uint32_t a) {
    const uint8_t* p = base + a;
    return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
  };
  uint32_t person = 10, motion = 0;
  for (uint32_t i = 0; i < 10 && t_face_char; ++i)
    if (rd(0x82E3CC50 + i * 4) == t_face_char) person = i, motion = rd(t_face_char + 212);
  static std::mutex m;
  static std::set<uint64_t> told;
  std::lock_guard lock(m);
  if (told.size() < 64 && told.insert(uint64_t(motion) << 32 | ctx.r4.u32).second)
    REXLOG_WARN("[svr2011] motion event: face {} past the game's {} (person {}, motion {}) - skipped", ctx.r4.u32,
                kFaceEntries, person, motion);
}

// The merge lock's owner check (MergeLock above).
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif

namespace {

uint32_t OwnPid() {
#if defined(_WIN32)
  return uint32_t(GetCurrentProcessId());
#else
  return uint32_t(getpid());
#endif
}

bool ProcessRunning(uint32_t pid) {
#if defined(_WIN32)
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
  if (!h) return GetLastError() == ERROR_ACCESS_DENIED;  // (there, but not ours to look at: still running)
  DWORD code = 0;
  const bool running = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
  CloseHandle(h);
  return running;
#else
  return kill(pid_t(pid), 0) == 0 || errno == EPERM;
#endif
}

}  // namespace
