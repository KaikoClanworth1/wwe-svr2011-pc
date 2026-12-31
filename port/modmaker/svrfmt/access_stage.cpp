#include "access_stage.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

#include "jboy.h"
#include "pac.h"

namespace svrfmt {
namespace {

constexpr uint32_t kTextures = 400, kLines = 50001, kArenaHmd = 996, kRoomHmd = 1004, kRoomIndex = 1003;
constexpr uint32_t kCells = 200;
constexpr size_t kFileMax = 20u << 20;  // (arena files up to 21.5 MB have held in play; SYM's nine rooms make about 17.7 with arena 1)
// The model numbers no arena of the game's has (0-19 and 22 counted), those that were tried first in front: the game's code for its arenas
// names models by number, and never one of these.
constexpr uint32_t kFreeEverywhere[][2] = {{330, 398}, {306, 319}, {290, 299}, {183, 199}, {153, 159}, {149, 149}, {140, 144},
                                           {128, 129}, {111, 113}, {108, 108}, {96, 99},   {90, 94},   {68, 79},   {57, 59},
                                           {46, 53},   {44, 44},   {34, 34},   {22, 24},   {13, 14}};

// The stage of an arena file: its group and entry, what is in it.
bool FindStage(const Epac& e, size_t& group, size_t& entry, std::vector<PachEntry>& kids) {
  for (group = 0; group < e.groups.size(); ++group) {
    if (e.groups[group].type != "STG ") continue;
    for (entry = 0; entry < e.groups[group].entries.size(); ++entry) {
      const auto& en = e.groups[group].entries[entry];
      if (en.name.empty() || en.name[0] != '0') continue;
      const Bytes raw = Unpack(en.data);
      if (IsPach(raw) && PachRead(raw, kids)) return true;
    }
  }
  return false;
}

const PachEntry* Find(const std::vector<PachEntry>& v, uint32_t id) {
  for (const auto& e : v)
    if (e.id == id) return &e;
  return nullptr;
}

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

// A texture bundle: u32 count, 12 bytes, then 32 bytes each {name[16], ext[4], size, offset, 4}.
struct Picture {
  std::string name, ext;
  Bytes data;
};
bool ReadBundle(const Bytes& b, std::vector<Picture>& out) {
  if (b.size() < 16) return false;
  const uint32_t n = Le32(b.data());
  if (16 + 32 * uint64_t(n) > b.size()) return false;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* r = b.data() + 16 + 32 * size_t(i);
    const uint64_t size = Le32(r + 20), at = Le32(r + 24);
    if (at + size > b.size()) return false;
    out.push_back({Name16(r), Name16(r + 16, 4), Bytes(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + size))});
  }
  return true;
}
Bytes WriteBundle(const std::vector<Picture>& v) {
  Bytes b;
  AppLe32(b, uint32_t(v.size())), AppLe32(b, 0x100), AppLe32(b, 0), AppLe32(b, 0x10);
  b.resize(16 + 32 * v.size());
  for (size_t i = 0; i < v.size(); ++i) {
    Pad(b, 16);
    uint8_t* r = &b[16 + 32 * i];
    std::memcpy(r, v[i].name.data(), std::min<size_t>(16, v[i].name.size()));
    std::memcpy(r + 16, v[i].ext.data(), std::min<size_t>(4, v[i].ext.size()));
    PutLe32(r + 20, uint32_t(v[i].data.size())), PutLe32(r + 24, uint32_t(b.size()));
    App(b, v[i].data);
  }
  Pad(b, 16);
  return b;
}

// The room's part of its file's collision index: its triangles come first and keep their numbers, so each cell's list only loses the others.
// (No u16 of it may end in 0xFF, or it doesn't compress: a count that would gets its last triangle twice, a start one entry in front.)
bool RoomIndex(const Bytes& in, uint32_t triangles, Bytes& out) {
  if (in.size() < kCells * 4) return false;
  std::vector<uint16_t> pairs, list;
  for (uint32_t c = 0; c < kCells; ++c) {
    const uint32_t at = Le16(&in[4 * c]), n = Le16(&in[4 * c + 2]);
    if (kCells * 4 + 2 * uint64_t(at + n) > in.size()) return false;
    std::vector<uint16_t> cell;
    for (uint32_t k = 0; k < n; ++k)
      if (const uint16_t t = Le16(&in[kCells * 4 + 2 * (at + k)]); t < triangles && (cell.empty() || cell.back() != t)) cell.push_back(t);
    if ((cell.size() & 0xFF) == 0xFF) cell.push_back(cell.back());
    while ((list.size() & 0xFF) == 0xFF) list.push_back(list.back());
    if (list.size() + cell.size() > 0xFFFF) return false;
    pairs.push_back(uint16_t(list.size())), pairs.push_back(uint16_t(cell.size()));
    list.insert(list.end(), cell.begin(), cell.end());
  }
  out.clear();
  for (const auto* v : {&pairs, &list})
    for (const uint16_t x : *v) out.push_back(uint8_t(x)), out.push_back(uint8_t(x >> 8));
  if (out.size() > 2048) out.resize(out.size() + 1024);  // (a tail of nothing: it unpacks in place then)
  return true;
}

// The lines of 50001 that take one of the game's 400 places (sub_82183390 [asm]): down to the first '/', each with something in it before a ';'. An empty one takes none
// (the arenas have up to 38 of them).
int CountLines(const Bytes& in) {
  int n = 0;
  bool some = false, note = false;
  for (const uint8_t c : in) {
    if (c == '/') break;
    if (c == '\r' || c == '\n') n += some, some = note = false;
    else if (c == ';') note = true;
    else if (!note && c > 32 && c <= 122) some = true;
  }
  return n;
}

// The room's lines of 50001 with the new numbers. A light or a motion is named by its number in the room's own banks, which the arena hasn't.
std::string RoomLines(const Bytes& in, const std::map<uint32_t, uint32_t>& to) {
  std::string out, word;
  const std::string text(in.begin(), in.end());
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    std::vector<std::string> words;
    for (size_t i = at; i <= end; ++i) {
      if (i < end && !std::isspace(uint8_t(text[i])) && text[i]) word += text[i];
      else if (!word.empty()) words.push_back(std::move(word)), word.clear();
    }
    at = end + 1;
    if (words.empty() || !std::isdigit(uint8_t(words[0][0]))) continue;
    const auto it = to.find(uint32_t(std::strtoul(words[0].c_str(), nullptr, 10)));
    if (it == to.end()) continue;
    out += std::to_string(it->second);
    for (size_t i = 1; i < words.size(); ++i)
      if (words[i].rfind("l(", 0) != 0 && words[i].rfind("m(", 0) != 0) out += " " + words[i];
    out += "\r\n";
  }
  return out;
}

}  // namespace

bool AccessMerge(const Bytes& arena, const Bytes& room, const AccessRoom& r, Bytes& out, AccessResult& result, std::string& why) {
  result = {};
  Epac ea, er;
  size_t group = 0, entry = 0, rg = 0, re = 0;
  std::vector<PachEntry> a, b;
  if (!EpacRead(arena, ea) || ea.wide || ea.e20 || ea.epk8 || !FindStage(ea, group, entry, a)) return why = "the arena's file has no stage", false;
  if (!EpacRead(room, er) || !FindStage(er, rg, re, b)) return why = "the room's file has no stage", false;
  if (group + 1 != ea.groups.size() || entry + 1 != ea.groups[group].entries.size())
    return why = "the stage isn't the last thing in the arena's file: it can't grow", false;
  for (const uint32_t id : {kTextures, kLines})
    if (!Find(a, id) || !Find(b, id)) return why = "no entry " + std::to_string(id), false;
  if (!Find(b, kRoomHmd) || !Find(b, kRoomIndex)) return why = "the room has no collision", false;
  if (Find(a, kRoomHmd) || Find(a, kRoomIndex)) return why = "the arena's file has a backstage collision of its own", false;
  std::vector<const PachEntry*> models;
  for (const auto& e : b)
    for (const auto& [from, till] : r.models)
      if (e.id >= from && e.id <= till && IsJboy(Unpack(e.data))) {
        models.push_back(&e);
        break;
      }
  if (models.empty()) return why = "the room has no models", false;

  // Free numbers: those no arena of the game's has, then whatever this one has left (over 398 the game loads no model).
  std::vector<uint32_t> free;
  {
    std::set<uint32_t> taken;
    for (const auto& e : a) taken.insert(e.id);
    const auto add = [&](uint32_t n) {
      if (taken.insert(n).second) free.push_back(n);
    };
    for (const auto& run : kFreeEverywhere)
      for (uint32_t n = run[0]; n <= run[1]; ++n) add(n);
    for (uint32_t n = 398; n > 0; --n) add(n);
    // A number the arena's own table still has a line for, though it has no such model (RAW: 82 and 391-398), comes last: the game adds the
    // letters of every line of a number, and its last light set counts (sub_82183390) - the room's model would get the arena's.
    const Bytes table = Unpack(Find(a, kLines)->data);
    std::set<uint32_t> named;
    bool start = true;
    for (size_t i = 0; i < table.size() && table[i] != '/'; ++i) {
      if (start && std::isdigit(table[i])) {
        uint32_t n = 0;
        for (; i < table.size() && std::isdigit(table[i]); ++i) n = n * 10 + (table[i] - '0');
        named.insert(n), --i, start = false;
      } else if (table[i] == '\r' || table[i] == '\n') {
        start = true;
      } else if (table[i] > ' ') {
        start = false;
      }
    }
    std::stable_partition(free.begin(), free.end(), [&](uint32_t n) { return !named.count(n); });
  }
  if (free.size() < models.size())
    return why = "the arena has " + std::to_string(free.size()) + " free model numbers, " + std::to_string(models.size()) + " are needed", false;

  std::vector<Picture> pictures, own;
  if (!ReadBundle(Unpack(Find(a, kTextures)->data), pictures) || !ReadBundle(Unpack(Find(b, kTextures)->data), own))
    return why = "its textures can't be read", false;
  std::map<std::string, size_t> have, theirs;
  for (size_t i = 0; i < pictures.size(); ++i) have.emplace(Lower(pictures[i].name), i);
  for (size_t i = 0; i < own.size(); ++i) theirs.emplace(Lower(own[i].name), i);

  std::map<uint32_t, uint32_t> to;            // (model number: old -> new)
  std::map<std::string, std::string> as;      // (a texture of the room's, the name it has in the new file)
  std::vector<PachEntry> added;
  for (const PachEntry* one : models) {
    const PachEntry& e = *one;
    const Bytes raw = Unpack(e.data);
    Model m;
    if (!JboyRead(raw, m)) return why = "the room's model " + std::to_string(e.id) + " can't be read", false;
    bool changed = false;
    for (std::string& name : m.textures) {
      const std::string key = Lower(name);
      auto it = as.find(key);
      if (it == as.end()) {
        std::string now = name;
        const auto t = theirs.find(key);
        const auto h = have.find(key);
        if (t == theirs.end()) {
          if (h == have.end()) result.lost.push_back(name);
        } else if (h == have.end() || pictures[h->second].data != own[t->second].data) {
          Picture p = own[t->second];
          if (h != have.end()) {  // (another picture of the arena's has this name)
            for (uint32_t n = 0;; ++n)
              if (now = "bsroom" + std::to_string(n); !have.count(now) && !theirs.count(now)) break;
            p.name = now, ++result.renamed;
          }
          have.emplace(Lower(p.name), pictures.size());
          pictures.push_back(std::move(p)), ++result.textures;
        }
        it = as.emplace(key, now).first;
      }
      if (Lower(it->second) != key) name = it->second, changed = true;
    }
    to[e.id] = free[to.size()];
    result.numbers.push_back({e.id, to[e.id]});
    // (as it is in the room's file: it loads in place there, so it does here)
    added.push_back({to[e.id], changed ? BpeEncode(JboyWrite(m)) : e.data});
  }

  Bytes hmd = Unpack(Find(b, kRoomHmd)->data), index;
  if (hmd.size() < 8 || std::memcmp(hmd.data(), "HMD ", 4)) return why = "the room's collision can't be read", false;
  uint32_t triangles = Le32(&hmd[4]);
  if (hmd.size() < 8 + 96 * uint64_t(triangles)) return why = "the room's collision is cut short", false;
  if (r.triangles >= 0) triangles = std::min(triangles, uint32_t(r.triangles) + 1);
  hmd.resize(8 + 96 * size_t(triangles)), PutLe32(&hmd[4], triangles);
  if (!RoomIndex(Unpack(Find(b, kRoomIndex)->data), triangles, index)) return why = "the room's collision index can't be read", false;

  Bytes lines = Unpack(Find(a, kLines)->data);
  // Before the arena's: the game (sub_82183390) reads this table up to its first '/', and every arena's ends with a comment. Behind that
  // none of the room's letters counted: its light glows were drawn solid (black sheets) and no shadow fell on its floors (m18, 27 Dec).
  // It has room for 400 lines (the arenas' have 178 at most, SYM's nine rooms 158).
  const std::string more = RoomLines(Unpack(Find(b, kLines)->data), to);
  if (CountLines(lines) + CountLines(Bytes(more.begin(), more.end())) > 399)
    return why = "the arena's model table is full", false;
  lines.insert(lines.begin(), more.begin(), more.end());

  for (const auto& [id, raw] : {std::pair<uint32_t, Bytes>{kTextures, WriteBundle(pictures)}, {kLines, lines}, {kRoomHmd, hmd}, {kRoomIndex, index}}) {
    Bytes packed = BpeEncode(raw);
    if (packed.size() + 64 > raw.size()) return why = "entry " + std::to_string(id) + " doesn't compress enough to load in place", false;
    added.push_back({id, std::move(packed)});
  }
  std::set<uint32_t> replaced;
  for (const auto& e : added) replaced.insert(e.id);
  std::vector<PachEntry> all;
  for (auto& e : a)
    if (!replaced.count(e.id)) all.push_back(std::move(e));
  for (auto& e : added) all.push_back(std::move(e));
  std::stable_sort(all.begin(), all.end(), [](const PachEntry& x, const PachEntry& y) { return x.id < y.id; });
  ea.groups[group].entries[entry].data = PachWrite(all);
  out = EpacWrite(ea);
  if (out.size() > kFileMax) return why = "the file would be " + std::to_string(out.size() >> 20) + " MB, too big for the game", false;
  result.models = uint32_t(to.size());
  return true;
}

std::vector<StageTriangle> StageTriangles(const Bytes& arena) {
  std::vector<StageTriangle> out;
  Epac e;
  size_t group = 0, entry = 0;
  std::vector<PachEntry> kids;
  if (!EpacRead(arena, e) || !FindStage(e, group, entry, kids)) return out;
  const PachEntry* p = Find(kids, kArenaHmd);
  const Bytes hmd = p ? Unpack(p->data) : Bytes();
  if (hmd.size() < 8 || std::memcmp(hmd.data(), "HMD ", 4)) return out;
  const auto f = [&](size_t at) { return LeF(hmd.data() + at); };
  const uint32_t n = Le32(&hmd[4]);
  for (uint32_t k = 0; k < n && 8 + 96 * size_t(k + 1) <= hmd.size(); ++k) {
    const size_t r = 8 + 96 * size_t(k);
    // corners = ((a, 0, b) - t) * inverse(R): R the record's rows 0-2 (3 x 3), t its row 3 (as arena_stage.cpp)
    float R[3][3], t[3], I[3][3];
    for (size_t i = 0; i < 3; ++i) {
      for (size_t j = 0; j < 3; ++j) R[i][j] = f(r + 4 * (i * 4 + j));
      t[i] = f(r + 4 * (12 + i));
    }
    const auto minor = [&](size_t i, size_t j) {
      const size_t a = (i + 1) % 3, b = (i + 2) % 3, c = (j + 1) % 3, d = (j + 2) % 3;
      return R[a][c] * R[b][d] - R[a][d] * R[b][c];
    };
    const float det = R[0][0] * minor(0, 0) + R[0][1] * minor(0, 1) + R[0][2] * minor(0, 2);
    if (std::fabs(det) < 1e-9f) continue;
    for (size_t i = 0; i < 3; ++i)
      for (size_t j = 0; j < 3; ++j) I[i][j] = minor(j, i) / det;
    StageTriangle s{};
    bool far = false;
    for (size_t v = 0; v < 3; ++v) {
      const float q[3] = {f(r + 64 + 8 * v) - t[0], -t[1], f(r + 68 + 8 * v) - t[2]};
      for (size_t j = 0; j < 3; ++j) {
        s.at[v][j] = q[0] * I[0][j] + q[1] * I[1][j] + q[2] * I[2][j];
        far |= std::fabs(s.at[v][j]) > 4000.0f;
      }
    }
    if (!far) out.push_back(s);
  }
  return out;
}

bool FloorAt(const std::vector<StageTriangle>& t, float x, float z, float& y) {
  bool any = false;
  for (const auto& s : t) {
    const auto& c = s.at;
    if (std::max({c[0][1], c[1][1], c[2][1]}) - std::min({c[0][1], c[1][1], c[2][1]}) > 0.5f) continue;
    int plus = 0, minus = 0;
    for (size_t i = 0; i < 3; ++i) {
      const auto &p = c[i], &q = c[(i + 1) % 3];
      const float side = (q[0] - p[0]) * (z - p[2]) - (q[2] - p[2]) * (x - p[0]);
      plus += side > 0.01f, minus += side < -0.01f;
    }
    const float area = (c[1][0] - c[0][0]) * (c[2][2] - c[0][2]) - (c[1][2] - c[0][2]) * (c[2][0] - c[0][0]);
    if (std::fabs(area) < 0.01f || (plus && minus)) continue;
    if (!any || c[0][1] < y) y = c[0][1], any = true;
  }
  return any;
}

}  // namespace svrfmt
