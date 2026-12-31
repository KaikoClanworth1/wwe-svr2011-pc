// The rooms' weapon places (src/weapon_places.h), without the game: which set a row gets, which place each weapon, and that a settings
// entry written in place is the one the game's own reader (sub_8227F790) makes of the mod's record.
//   clang++ -std=c++20 -Isrc -Imodmaker/svrfmt tools/dev/test_weapon_places.cpp modmaker/svrfmt/pac.cpp -o test_weapon_places
//   test_weapon_places [<pac/bg/bgEtc.pac of a game copy>]   (without it the entries aren't tested)
#include <array>
#include <cstdio>
#include <fstream>
#include <map>

#include "pac.h"
#include "weapon.h"
#include "weapon_places.h"

using namespace svr2011;
static int bad = 0;
#define CHECK(c) ((c) ? void() : (++bad, void(std::printf("FAILED line %d: %s\n", __LINE__, #c))))

struct Settings {
  std::array<uint8_t, 202> index{};
  std::vector<uint8_t> entries;
  uint32_t count = 0;
  std::vector<std::array<uint32_t, 4>> spheres;  // (one of each)
};

// As sub_8227F790 reads the table (each record turned to the game's byte order first)
static Settings Read(const std::vector<svrfmt::Bytes>& records) {
  Settings s;
  s.count = uint32_t(records.size()), s.entries.assign(records.size() * kEntry, 0);
  std::map<int, bool> seen;
  for (size_t i = 0; i < records.size(); ++i) {
    const uint8_t* r = records[i].data();
    const auto u16 = [&](size_t at) { return uint32_t(r[at] | r[at + 1] << 8); };
    const auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    const int model = int(u16(0)), id = model / 10, variant = model % 10;
    if (variant >= 3) continue;
    uint8_t* e = &s.entries[i * kEntry];
    if (seen[id]) {
      e = &s.entries[s.index[size_t(id)] * kEntry];
    } else {
      seen[id] = true, s.index[size_t(id)] = uint8_t(i);
      e[0] = r[1], e[1] = r[0], e[2] = r[2], e[3] = r[4], e[4] = r[6];
      for (int k = 0; k < 4; ++k) e[8 + k] = r[11 - k];
      for (int k = 0; k < 5; ++k) e[12 + 2 * k] = r[0x5D + 2 * k], e[13 + 2 * k] = r[0x5C + 2 * k];
    }
    // (up to five spheres from +0xC, 16 bytes each: x, y, z, radius)
    for (int k = 0; k < 5; ++k)
      if (std::bit_cast<float>(u32(0x18 + 16 * size_t(k))) != 0.0f) ++e[37 + variant];
    for (int k = 0; k < e[37 + variant]; ++k) {
      const std::array<uint32_t, 4> ball{u32(0xC + 16 * size_t(k)), u32(0x10 + 16 * size_t(k)), u32(0x14 + 16 * size_t(k)), u32(0x18 + 16 * size_t(k))};
      size_t n = 0;
      while (n < s.spheres.size() && s.spheres[n] != ball) ++n;
      if (n == s.spheres.size()) s.spheres.push_back(ball);
      e[22 + 5 * variant + k] = uint8_t(n);
    }
  }
  return s;
}

int main(int argc, char** argv) {
  namespace fs = std::filesystem;
  const fs::path mods = fs::path("/games/Mods/Backstage");
  const std::vector<fs::path> sets = {mods / "_hctp_weapons", mods / "sym" / "weapons"};
  CHECK(SetOfRow(sets, mods / "hctpworld") == 0);
  CHECK(SetOfRow(sets, mods / "sym" / "rooms" / "sym101") == 1);
  CHECK(SetOfRow(sets, mods / "sym") == 1);
  CHECK(SetOfRow({mods / "sym" / "weapons"}, mods / "hctpworld") == -1);
  CHECK(SetOfRow({}, mods / "hctpworld") == -1 && SetOfRow(sets, "") == -1 && SetOfRow(sets, "/games/Mods") == -1);
  {  // (two mods with a weapon of the same name: each row has its own mod's, by one that is there and on)
    const fs::path at = fs::temp_directory_path() / "svr2011_test_weapon_places";
    std::error_code ec;
    fs::remove_all(at, ec);
    const auto weapon = [&](const char* set, const char* name) {
      fs::create_directories(at / set / name);
      std::ofstream(at / set / name / "weapon.pac") << 'x', std::ofstream(at / set / name / "manifest.txt") << 'x';
    };
    weapon("a/weapons", "chair"), weapon("b/weapons", "chair"), weapon("a/weapons", "tv"), weapon("_hctp_weapons", "chair");
    fs::create_directories(at / "c" / "weapons");
    const std::vector<fs::path> two = {at / "_hctp_weapons", at / "a" / "weapons", at / "b" / "weapons", at / "c" / "weapons"};
    CHECK(RoomWeapon(two, at / "a" / "rows" / "r", "chair") == two[1] / "chair" && RoomWeapon(two, at / "b", "chair") == two[2] / "chair");
    CHECK(RoomWeapon(two, at / "b", "tv").empty() && RoomWeapon(two, at / "loose", "chair") == two[0] / "chair");
    CHECK(RoomWeapon(two, at / "c", "chair") == two[0] / "chair");
    std::ofstream(at / "a" / "weapons" / "chair" / "disabled") << 'x';
    CHECK(RoomWeapon(two, at / "a", "chair").empty() && RoomWeapon(two, at / "a", "tv") == two[1] / "tv");
    fs::remove_all(at, ec);
  }
  CHECK(SetPlace(0, 160, 201) == 201 && SetPlace(13, 160, 201) == 188 && SetPlace(41, 160, 201) == 160 && SetPlace(42, 160, 201) == 0);
  CHECK(SetPack(0, 201) == 1201 && SetPack(29, 160) == 30160 && IsSetPack(1201, 160, 201) && IsSetPack(30160, 160, 201));
  CHECK(!IsSetPack(201, 160, 201) && !IsSetPack(1159, 160, 201) && !IsSetPack(1202, 160, 201) && !IsSetPack(40001, 160, 201) && !IsSetPack(45010, 160, 201) && !IsSetPack(41000, 160, 201));
  if (argc > 1) {
    svrfmt::Bytes d;
    svrfmt::Epac e;
    CHECK(svrfmt::ReadFile(argv[1], d) && svrfmt::EpacRead(d, e));
    int tables = 0, tried = 0;
    for (const auto& g : e.groups)
      for (const auto& en : g.entries) {
        std::vector<svrfmt::PachEntry> kids;
        if ((g.type != "STG " && g.type != "STG3") || (en.name != "WPON" && en.name != "WPBS") || !svrfmt::PachRead(svrfmt::Unpack(en.data), kids)) continue;
        for (const auto& k : kids) {
          if (IsSetPack(k.id, 160, 201) || (k.id >= 160 && k.id <= 201)) CHECK(!"a number of ours in the game's own table");
          if (k.id != 0x9C41) continue;
          ++tables;
          const svrfmt::Bytes t = svrfmt::Unpack(k.data);
          std::vector<svrfmt::Bytes> stock;
          for (size_t at = 0x40; at + 0x68 <= t.size(); at += 0x68)
            if (t[at] | t[at + 1]) stock.emplace_back(t.begin() + std::ptrdiff_t(at), t.begin() + std::ptrdiff_t(at + 0x68));
          const auto of = [&](int id) {
            for (const auto& r : stock)
              if ((r[0] | r[1] << 8) == id * 10) return r;
            return svrfmt::Bytes();
          };
          std::vector<int> likes = {33, 17, 145};
          for (const auto& a : svrfmt::kActsLike) likes.push_back(a.id);
          for (const int like : likes)
            for (const EntryValues v : {EntryValues{201}, EntryValues{188, 45, 0, 2.0f}, EntryValues{160, 0, 7, 0.0f}, EntryValues{170, 0, -1, 1.5f, 2}, EntryValues{171, 0, -1, -1.0f, 0}})
              for (const int sounds : {0, 110, 142}) {
                svrfmt::Bytes r = of(like), spare = of(88);
                if (r.empty()) continue;
                const svrfmt::Bytes from = sounds ? of(sounds) : svrfmt::Bytes();
                r[0] = spare[0] = uint8_t(v.place * 10), r[1] = spare[1] = uint8_t(v.place * 10 >> 8);  // (AddRecords, by hand)
                if (v.grip) r[2] = uint8_t(v.grip), r[3] = 0;
                if (v.break_hits >= 0) r[4] = uint8_t(v.break_hits), r[5] = 0;
                if (v.weight >= 0) r[6] = uint8_t(v.weight), r[7] = 0;
                if (v.damage >= 0) for (int b = 0; b < 4; ++b) r[size_t(8 + b)] = uint8_t(std::bit_cast<uint32_t>(v.damage) >> 8 * b);
                if (!from.empty()) std::copy(from.begin() + 0x5C, from.end(), r.begin() + 0x5C);
                auto with = stock, before = stock;
                with.push_back(r), before.push_back(spare);
                const Settings want = Read(with);
                Settings got = Read(before);
                const auto entry = [&](Settings& s, int id) { return const_cast<uint8_t*>(EntryOf(s.index.data(), s.entries.data(), s.count, id)); };
                uint8_t* to = entry(got, v.place);
                CHECK(to && entry(got, like));
                if (!to) continue;
                MakeEntry(to, entry(got, like), from.empty() ? nullptr : entry(got, sounds), v);
                CHECK(got.entries == want.entries && got.index == want.index && got.spheres == want.spheres);
                ++tried;
              }
        }
      }
    CHECK(tables == 3);
    std::printf("%d entries in %d tables\n", tried, tables);
  }
  std::printf(bad ? "%d FAILED\n" : "all good\n", bad);
  return bad != 0;
}
