// WWE SmackDown vs. Raw 2011 - one value for everything in a backstage room that decides a match, out of the room's own files: two
// players' rooms are offered online when theirs are equal. The recipe is tools/hctp/match_file.py's, byte for byte (its docstring, THE
// RECIPE): a change here is a change there. Std only, so it can be tested without the game. No game parts in here.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace svr2011::match_value {

class Sha256 {
 public:
  void Add(std::string_view d) {
    total_ += d.size();
    while (!d.empty()) {
      const size_t n = std::min(d.size(), sizeof buf_ - have_);
      std::memcpy(buf_ + have_, d.data(), n);
      have_ += n;
      d.remove_prefix(n);
      if (have_ == sizeof buf_) Block(), have_ = 0;
    }
  }
  std::string Half() {  // (the first 16 bytes as hex: what the recipe calls H)
    const uint64_t bits = total_ * 8;
    Add(std::string_view("\x80", 1));
    while (have_ != 56) Add(std::string_view("\0", 1));
    char len[8];
    for (int i = 0; i < 8; ++i) len[i] = char(bits >> (56 - 8 * i));
    Add({len, 8});
    std::string out;
    for (int i = 0; i < 16; ++i) {
      const uint8_t b = uint8_t(h_[i / 4] >> (24 - 8 * (i % 4)));
      out += "0123456789abcdef"[b >> 4], out += "0123456789abcdef"[b & 15];
    }
    return out;
  }

 private:
  static uint32_t R(uint32_t x, int n) { return x >> n | x << (32 - n); }
  void Block() {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; ++i) w[i] = uint32_t(buf_[4 * i]) << 24 | uint32_t(buf_[4 * i + 1]) << 16 | uint32_t(buf_[4 * i + 2]) << 8 | buf_[4 * i + 3];
    for (int i = 16; i < 64; ++i)
      w[i] = w[i - 16] + (R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ w[i - 2] >> 10);
    std::copy(h_, h_ + 8, v);
    for (int i = 0; i < 64; ++i) {
      const uint32_t a = v[7] + (R(v[4], 6) ^ R(v[4], 11) ^ R(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
      const uint32_t b = (R(v[0], 2) ^ R(v[0], 13) ^ R(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      for (int j = 7; j > 0; --j) v[j] = v[j - 1];
      v[4] += a, v[0] = a + b;
    }
    for (int i = 0; i < 8; ++i) h_[i] += v[i];
  }
  uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t buf_[64] = {};
  size_t have_ = 0;
  uint64_t total_ = 0;
};

// Anything wrong with a file throws this; Room() catches it. (never past an end, whatever the file says)
struct Bad {
  const char* what;
};

inline uint32_t Le(std::string_view d, size_t at) {
  if (at + 4 > d.size()) throw Bad{"ends in the middle of a table"};
  const auto* p = reinterpret_cast<const uint8_t*>(d.data()) + at;
  return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline std::string_view Cut(std::string_view d, uint64_t at, uint64_t n) {  // (as the converter cuts: short at the end, not refused)
  return at >= d.size() ? std::string_view() : d.substr(size_t(at), size_t(std::min<uint64_t>(n, d.size() - at)));
}
inline std::string Plain(std::string_view s) {
  for (const unsigned char c : s)
    if (c != 9 && (c < 32 || c > 126)) throw Bad{"a name or a line that isn't plain ASCII"};
  return std::string(s);
}

inline std::string Unpack(std::string_view in) {  // ("BPE ")
  const uint64_t end = 16 + uint64_t(Le(in, 8));
  const uint32_t want = Le(in, 12);
  size_t pos = 16;
  std::string out;
  out.reserve(std::min<size_t>(want, 1u << 28));
  const auto next = [&]() -> uint8_t {
    if (pos >= in.size()) throw Bad{"packed data that ends too soon"};
    return uint8_t(in[pos++]);
  };
  while (pos < end) {
    uint8_t left[256], right[256] = {};
    std::string made[256];
    for (int i = 0; i < 256; ++i) left[i] = uint8_t(i);
    int c = 0, count = next();
    for (;;) {
      if (count > 127) c += count - 127, count = 0;
      if (c == 256) break;
      for (int i = 0; i <= count; ++i, ++c) {
        if (c > 255) throw Bad{"packed data with a broken table"};
        left[c] = next();
        if (c != left[c]) right[c] = next();
      }
      if (c == 256) break;
      count = next();
    }
    // (each pair written out once; one that holds itself is broken)
    uint8_t state[256] = {};
    const std::function<const std::string&(int, int)> full = [&](int s, int deep) -> const std::string& {
      if (state[s] == 2) return made[s];
      if (state[s] == 1 || deep > 256) throw Bad{"packed data with a broken table"};
      state[s] = 1;
      if (left[s] == s) {
        made[s].assign(1, char(s));
      } else {
        std::string both = full(left[s], deep + 1);
        both += full(right[s], deep + 1);
        if (both.size() > want) throw Bad{"packed data with a broken table"};
        made[s] = std::move(both);
      }
      state[s] = 2;
      return made[s];
    };
    size_t n = next();
    n |= size_t(next()) << 8;
    for (size_t i = 0; i < n; ++i) {
      out += full(next(), 0);
      if (out.size() > want) throw Bad{"packed data longer than it says"};
    }
  }
  if (out.size() != want) throw Bad{"packed data shorter than it says"};
  return out;
}

using PartOf = std::string (*)(const std::string&);  // ("-": left out; "": an entry nobody knows, 'other')

inline bool Digits(std::string_view s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }
inline bool Word(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }

inline std::string StagePart(const std::string& p) {
  if (p.size() > 9 && !p.compare(0, 5, "STG/0") && Word(p[5]) && Word(p[6]) && Word(p[7]) && p[8] == '/' && Digits(std::string_view(p).substr(9))) {
    const std::string n = p.substr(9);
    return n == "400" || n == "401" || n == "33100" ? "-" : "stage";  // (pictures, lights)
  }
  return p.compare(0, 5, "STG/T") == 0 ? "-" : "";
}
inline std::string GimmickPart(const std::string& p) {
  if (p.compare(0, 5, "GMGB/")) return "";
  size_t at = 5;
  while (at < p.size() && Word(p[at])) ++at;
  if (at == 5) return "";
  std::string m[3];
  for (auto& n : m) {
    size_t e = at + 1;
    if (at >= p.size() || p[at] != '/') break;
    while (e < p.size() && p[e] >= '0' && p[e] <= '9') ++e;
    if (e == at + 1) break;
    n = p.substr(at + 1, e - at - 1), at = e;
  }
  if (m[1].empty()) return "";
  if (m[0] == "1") return m[2] == "0" || m[1] == "16000" ? "effects" : m[2].empty() ? "" : "-";  // (an effect: its numbers, its pictures)
  if (m[1] == "4" && m[2] == "0") return "-";                                                      // (pictures)
  return m[1] == "5" ? "motions" : "props";
}
inline std::string WeaponPart(const std::string& p) { return p == "/10" || p == "/40" || p == "/41" ? "-" : "body"; }

struct Leaf {
  std::string path, data;
};
inline void Leaves(std::string data, PartOf part, const std::string& path, std::vector<Leaf>* out, int deep = 0) {
  if (deep > 16) throw Bad{"packs too deep in each other"};
  if (!data.compare(0, 4, "BPE ")) data = Unpack(data);
  const std::string_view d = data;
  if (d.substr(0, 4) == "EPAC") {
    for (size_t p = 0x800; p < 0x4000;) {
      const std::string_view tag = Cut(d, p, 4);
      if (tag == std::string_view("\0\0\0\0", 4)) break;
      const uint32_t n = (Le(d, p + 4) & 0xFFFF) / 3;
      std::string t = Plain(tag);
      while (!t.empty() && t.back() == ' ') t.pop_back();
      t.erase(0, std::min(t.find_first_not_of(' '), t.size()));
      p += 12;
      for (uint32_t i = 0; i < n; ++i, p += 12) {
        const uint64_t off = 0x4000 + uint64_t(Le(d, p + 4)) * 0x800, size = uint64_t(Le(d, p + 8)) * 0x100;
        const std::string at = t + "/" + Plain(Cut(d, p, 4));
        if (part(at) != "-") Leaves(std::string(Cut(d, off, size)), part, at, out, deep + 1);
      }
    }
  } else if (d.substr(0, 4) == "PACH") {
    const uint64_t n = Le(d, 4), base = 8 + 12 * n;
    if (base > d.size()) throw Bad{"ends in the middle of a table"};
    for (uint64_t i = 0; i < n; ++i) {
      const size_t e = size_t(8 + 12 * i);
      const std::string at = path + "/" + std::to_string(Le(d, e));
      if (part(at) != "-") Leaves(std::string(Cut(d, base + Le(d, e + 4), Le(d, e + 8))), part, at, out, deep + 1);
    }
  } else {
    out->push_back({path, std::move(data)});
  }
}

inline std::string Hashed(std::vector<Leaf> l) {
  std::stable_sort(l.begin(), l.end(), [](const Leaf& a, const Leaf& b) {
    // (std::string's order is by unsigned bytes)
    const int c = a.path.compare(b.path);
    return c ? c < 0 : a.data.compare(b.data) < 0;
  });
  Sha256 h;
  for (const Leaf& x : l) h.Add(x.path), h.Add({"\0", 1}), h.Add(std::to_string(x.data.size())), h.Add({"\0", 1}), h.Add(x.data);
  return h.Half();
}

// {part: hash} of one file of a room's or a weapon's folder; nothing for a file that decides nothing
using Parts = std::map<std::string, std::string>;
inline Parts PacParts(std::string data, PartOf part_of) {
  std::vector<Leaf> all;
  Leaves(std::move(data), part_of, "", &all);
  std::map<std::string, std::vector<Leaf>> by;
  for (Leaf& l : all) {
    std::string part = part_of(l.path);
    if (part == "-") part = "";  // (a file that is no pack at all: 'other', as the converter has it)
    if (part.empty()) part = "other";
    if (part == "stage" && !l.data.compare(0, 4, "JBOY")) part = "models";
    by[part].push_back(std::move(l));
  }
  Parts out;
  for (auto& [part, l] : by) out[part] = Hashed(std::move(l));
  return out;
}
inline std::string TextHash(const std::string& data, const std::set<std::string>& drop) {
  std::string all;
  bool first = true;
  std::string line;
  const auto end = [&] {
    std::string l;
    for (size_t at = 0; at < line.size();) {
      const size_t from = line.find_first_not_of(" \t", at);
      if (from == std::string::npos) break;
      const size_t to = std::min(line.find_first_of(" \t", from), line.size());
      if (!l.empty()) l += ' ';
      l.append(line, from, to - from), at = to;
    }
    line.clear();
    if (l.empty() || l[0] == '#' || drop.count(l.substr(0, l.find_first_of(" =")))) return;
    if (!first) all += '\n';
    all += Plain(l), first = false;
  };
  for (const char c : data)
    if (c == '\n') end();
    else if (c != '\r') line += c;
  end();
  return Hashed({{"", all}});
}
inline Parts FileParts(const std::string& name, std::string data) {
  static const std::set<std::string> kLooks = {"actse", "amb", "doorse", "fx", "lamp", "light", "music", "musicecho", "se", "sound", "stagefade", "symflash", "symlight", "symstep", "titlemark", "weapon_shadow", "wepse"};
  static const std::set<std::string> kNames = {"name", "author", "row", "made_with", "version", "picture", "description", "id", "content", "made_from"};
  if (name == "manifest.txt") return {{"manifest", TextHash(data, kNames)}};
  if (name == "hctp.txt") return {{"text", TextHash(data, kLooks)}};
  if (name == "arena.pac") return PacParts(std::move(data), StagePart);
  if (name == "gimmick.pac") return PacParts(std::move(data), GimmickPart);
  if (name == "weapon.pac") return PacParts(std::move(data), WeaponPart);
  if (name == "armed_walk.ymb") return {{"walk", Hashed({{"", std::move(data)}})}};  // (as it lies there, never unpacked)
  if (name == "stances.ymb") return {{"stance", Hashed({{"", std::move(data)}})}};
  return {};
}

inline std::optional<std::string> Read(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary | std::ios::ate);
  if (!in) return std::nullopt;
  std::string d(size_t(std::max<std::streamoff>(0, in.tellg())), '\0');
  in.seekg(0);
  if (!in.read(d.data(), std::streamsize(d.size()))) throw Bad{"can't be read"};
  return d;
}
inline std::vector<std::string> Lines(const std::string& d) {
  std::vector<std::string> out(1);
  for (size_t i = 0; i < d.size(); ++i)
    if (d[i] == '\n' || d[i] == '\r') {
      if (d[i] == '\r' && i + 1 < d.size() && d[i + 1] == '\n') ++i;
      out.emplace_back();
    } else {
      out.back() += d[i];
    }
  return out;
}
inline std::string Trim(std::string_view s) {
  const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == std::string_view::npos ? "" : std::string(s.substr(a, b - a + 1));
}
inline std::vector<std::string> Split(const std::string& s, char by) {
  std::vector<std::string> out;
  for (size_t at = 0;;) {
    const size_t e = s.find(by, at);
    out.push_back(s.substr(at, e == std::string::npos ? e : e - at));
    if (e == std::string::npos) return out;
    at = e + 1;
  }
}
using Lines2 = std::vector<std::pair<std::string, std::string>>;
inline Lines2 Manifest(const std::string& d) {
  Lines2 out;
  for (const std::string& l : Lines(d))
    if (const size_t e = l.find('='); e != std::string::npos) out.emplace_back(l.substr(0, e), l.substr(e + 1));
  return out;
}
inline std::string Last(const Lines2& m, const std::string& key, const std::string& none) {
  std::string out = none;
  for (const auto& [k, v] : m)
    if (k == key) out = v;
  return out;
}

// The weapon folders a row's own manifest, its world's and the world's hctp.txt name (a stock weapon is a number)
inline std::set<std::string> WeaponNames(const Lines2& manifests, const std::string& text) {
  std::set<std::string> got;
  const auto add = [&](const std::string& n) {
    if (!n.empty() && !Digits(n)) got.insert(n);
  };
  for (const auto& [k, v] : manifests)
    if (k == "load_weapons") {
      for (const auto& x : Split(v, ',')) add(Trim(x));
    } else if (k == "weapons" && v != "none") {
      for (const auto& x : Split(v, ';')) add(Trim(Split(x, ',')[0]));
    }
  for (const std::string& l : Lines(text)) {
    std::vector<std::string> w;
    for (size_t at = 0; (at = l.find_first_not_of(" \t", at)) != std::string::npos;) {
      const size_t e = std::min(l.find_first_of(" \t", at), l.size());
      w.push_back(l.substr(at, e - at)), at = e;
    }
    if (w.size() > 2 && w[0] == "weapon") add(w[2]);
    else if (w.size() > 1 && w[0] == "spawn") add(w[1]);
  }
  return got;
}

struct Value {
  std::string value;             // (32 hex digits; empty: not to be had, `wrong` says why)
  std::string content = "0";     // the converter's content step
  std::string made_from = "- -";  // the disc's stamp, 2011's
  std::string wrong;
  std::map<std::string, std::string> lines;  // ("row stage", "weapon hctp_chair body" .. -> hash: what the value is made of)
};

inline const char* const kFiles[] = {"manifest.txt", "hctp.txt", "arena.pac", "gimmick.pac", "weapon.pac", "armed_walk.ymb", "stances.ymb"};

// row: its folder; world: the folder its rooms are in (itself without a world= line); weapon: where the weapon of that folder name lies, as
// the game picks it (empty: nowhere). done: the files already read, for the rows of one world (may be null).
inline Value Room(const std::filesystem::path& row, const std::filesystem::path& world,
                  const std::function<std::filesystem::path(const std::string&)>& weapon, std::map<std::filesystem::path, Parts>* done = nullptr) {
  Value v;
  std::string at;
  try {
    const auto folder = [&](const std::string& who, const std::filesystem::path& dir) {
      for (const char* n : kFiles) {
        at = who + "/" + n;
        const std::filesystem::path p = dir / n;
        Parts parts;
        if (const auto k = done ? done->find(p) : std::map<std::filesystem::path, Parts>::iterator{}; done && k != done->end()) {
          parts = k->second;
        } else if (auto d = Read(p)) {
          parts = FileParts(n, std::move(*d));
          if (done) (*done)[p] = parts;
        }
        for (const auto& [part, hash] : parts)
          if (part != "models" && part != "effects") v.lines[who + " " + part] = hash;
      }
    };
    at = "manifest.txt";
    const auto own = Read(row / "manifest.txt");
    const auto its = Read(world / "manifest.txt");
    if (!own || !its) throw Bad{"isn't there"};
    Lines2 m = Manifest(*own);
    v.content = Last(m, "content", "0"), v.made_from = Last(m, "made_from", "- -");
    folder("row", row);
    folder("world", world);
    for (const auto& l : Manifest(*its)) m.push_back(l);
    for (const std::string& w : WeaponNames(m, Read(world / "hctp.txt").value_or(""))) {
      at = "weapon " + w;
      const std::filesystem::path dir = weapon(w);
      if (dir.empty()) throw Bad{"isn't there"};
      folder("weapon " + w, dir);
    }
    std::vector<std::string> all;
    for (const auto& [who, hash] : v.lines) all.push_back(who + " " + hash);
    std::sort(all.begin(), all.end());
    Sha256 h;
    for (size_t i = 0; i < all.size(); ++i) h.Add(i ? "\n" : ""), h.Add(all[i]);
    v.value = h.Half();
  } catch (const Bad& b) {
    v.value.clear(), v.wrong = at + ": " + b.what;
  }
  return v;
}

}  // namespace svr2011::match_value
