#include "universe_logging.h"
#include "svr2011_pch.h"
#include "universe_titles.h"
#include "universe_rosters.h"
#include "universe_tag_alliance_policy.h"
#include <set>
#include <random>
#include <mutex>
#include "universe_team_policy.h"
#include <rex/hook.h>
// Superstar mods in WWE Universe (universe_mods.h; user: "increase the limit - people WILL have DLC and WILL have
// full CAW slots filled", so mods don't borrow created / DLC places).
//
// Universe keeps 150 superstars in the save (P = *(0x82E407B4) + 0x364B4): 24-byte entries at P+16 (0-49 created,
// 50-69 DLC, 70-149 a disc list), a rivalry byte per pair at P+3616 (strict upper triangle: i < j,
// i * (299 - i) / 2 + j - 1), match cards from P+14942 (ids). The accessors are few:
// - sub_825B7660(id) -> place (-1 none); its 11 callers all do *(obj + 4) + 16 + place * 24 inline and test -1 only
//   (nothing stores, bounds or reuses the place);
// - sub_825AD850(id, id) -> rivalry index (-1 none); its 7 callers do base (P + 3616) + index, lbzx / stbx.
// A mod gets a side entry (24 B) and a side row of rivalry bytes: columns 0-149 the places, 150 + j the j-th mod
// (a mod-mod pair lives in the lower mod's row). Its place is a "virtual place" k with P + 16 + 24k (32-bit) = its
// side entry; its pairs return the offset from P + 3616 to the side byte. Every caller works unchanged.
// The table is guest memory (SystemHeapAlloc - the phone's build too) and lives in
// Saves\.universe\mods.bin (a dot folder, as .logos: a file of its own in Saves is taken for a save and gets a
// header), keyed by mod folder: read after a save is loaded, written when the game writes
// SaveData.dat (its time changes), cleared on Universe's reset. A save without the file: cleared.
#include "universe_mods.h"
#include "universe_shows.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>

#include "frame_rate.h"
#include "superstar_mods.h"
#include "big_roster.h"
REX_EXTERN(sub_825AD850);
REX_EXTERN(sub_828B6950);

namespace svr2011 {
namespace {

namespace fs = std::filesystem;

constexpr uint32_t kSavePtr = 0x82E407B4, kUniverse = 0x364B4, kEntries = 16, kRivalry = 3616, kEntrySize = 24;
// (317: the mod slots, superstar_mods.cpp - 137 pool ids + big_roster's 323-502)
constexpr uint32_t kPlaces = 150, kMax = 317, kRow = kPlaces + kMax;

rex::memory::Memory* g_memory = nullptr;
fs::path g_file;            // Saves\.universe\mods.bin
fs::path g_save;            // Saves\SaveData.dat
uint32_t g_entries = 0;     // guest: kMax x 24 B (+ 8: placed so P + 16 and an entry are 8 apart)
uint32_t g_shift = 0;       // the entries' start in that block (0-7)
uint32_t g_rows = 0;        // guest: kMax x kRow rivalry bytes
std::vector<uint32_t> g_ids;  // the mods, in their side order (SuperstarModIds)
fs::file_time_type g_seen{};  // SaveData.dat's time last read or written
bool g_loaded = false;        // a save was loaded this run (or there was none at start: a new one may come)
bool g_fresh = false;         // Fresh() has looked at the mods' entries since the last clear / read

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

uint32_t P(uint8_t* base) {
  const uint32_t save = Rd32(base + kSavePtr);
  return save ? save + kUniverse : 0;
}

int Index(uint32_t id) {
  for (size_t i = 0; i < g_ids.size(); ++i)
    if (g_ids[i] == id) return int(i);
  return -1;
}

// The entries' start: (start - (P + 16)) a multiple of 8, so 24k can reach it (moved if P moves).
uint32_t Entries(uint8_t* base, uint32_t p) {
  const uint32_t want = (p + kEntries - g_entries) & 7;
  if (want != g_shift) {
    uint8_t* b = base + g_entries;
    std::memmove(b + want, b + g_shift, kMax * kEntrySize);
    g_shift = want;
  }
  return g_entries + g_shift;
}

void Clear() {
  g_fresh = false;
  if (!g_memory || !g_entries) return;
  std::memset(g_memory->TranslateVirtual<uint8_t*>(g_entries), 0, kMax * kEntrySize + 8);
  std::memset(g_memory->TranslateVirtual<uint8_t*>(g_rows), 0, kMax * kRow);
}

// A mod's entry the game never set up (all zero: the Universe was made before the mod) gets what a superstar on the
// disc list starts with: its first group of ratings at 500 / 600 / 600 (the values every unused place holds; at 0 the
// cards never book the mod). Where that group sits in the 24 bytes is read off the game's own entries (+0 or +4);
// nothing is written while they aren't set up yet.
void Fresh(uint8_t* base, uint32_t p, uint8_t* ent) {
  if (g_fresh) return;
  int at0 = 0, at4 = 0;
  for (uint32_t k = 70; k < kPlaces; ++k) {
    const uint8_t* e = base + p + kEntries + k * kEntrySize;
    const uint32_t v0 = uint32_t(e[0]) << 8 | e[1], v4 = uint32_t(e[4]) << 8 | e[5];
    at0 += v0 >= 100 && v0 < 2000, at4 += v4 >= 100 && v4 < 2000;
  }
  if (std::max(at0, at4) < 10) return;
  g_fresh = true;
  const uint32_t off = at4 > at0 ? 4 : 0;
  for (size_t i = 0; i < g_ids.size(); ++i) {
    uint8_t* e = ent + i * kEntrySize;
    if (std::any_of(e, e + kEntrySize, [](uint8_t c) { return c != 0; })) continue;
    const uint16_t v[4] = {500, 600, 600, 0};
    for (int j = 0; j < 4; ++j) e[off + 2 * j] = uint8_t(v[j] >> 8), e[off + 2 * j + 1] = uint8_t(v[j]);
    UNIVERSE_LOG_INFO("[svr2011] universe mods: {} starts with the disc list's ratings (500 / 600 / 600 at +{})",
                SuperstarModFolder(g_ids[i]), off);
  }
}

fs::file_time_type SaveTime() {
  std::error_code ec;
  const auto t = fs::last_write_time(g_save, ec);
  return ec ? fs::file_time_type{} : t;
}

// ---- the file: "SVRUNIV1", u32 n, per mod: u8 name length + folder, 24 entry bytes, 150 place bytes, then the
// mod-mod bytes: n x n (row i, column j; i < j used)
void Write(uint8_t* base) {
  if (g_file.empty() || !g_entries) return;
  const uint32_t p = P(base);
  if (!p) return;
  const uint8_t* ent = base + Entries(base, p);
  const uint8_t* rows = base + g_rows;
  std::string out = "SVRUNIV1";
  const uint32_t n = uint32_t(g_ids.size());
  out.append(reinterpret_cast<const char*>(&n), 4);
  for (uint32_t i = 0; i < n; ++i) {
    const std::string f = SuperstarModFolder(g_ids[i]).substr(0, 255);
    out += char(f.size());
    out += f;
    out.append(reinterpret_cast<const char*>(ent + i * kEntrySize), kEntrySize);
    out.append(reinterpret_cast<const char*>(rows + i * kRow), kPlaces);
  }
  for (uint32_t i = 0; i < n; ++i)
    for (uint32_t j = 0; j < n; ++j) out += char(rows[i * kRow + kPlaces + j]);
  const fs::path tmp = g_file.string() + ".tmp";
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    o.write(out.data(), std::streamsize(out.size()));
    if (!o) {
      REXLOG_WARN("[svr2011] universe mods: {} couldn't be written", tmp.string());
      return;
    }
  }
  std::error_code ec;
  fs::rename(tmp, g_file, ec);
  if (ec) REXLOG_WARN("[svr2011] universe mods: {} couldn't be replaced ({})", g_file.string(), ec.message());
  else UNIVERSE_LOG_INFO("[svr2011] universe mods: {} mods' Universe data saved", n);
}

void Read(uint8_t* base) {
  Clear();
  std::ifstream in(g_file, std::ios::binary);
  if (!in) {
    UNIVERSE_LOG_INFO("[svr2011] universe mods: no {} - the mods start fresh in this Universe", g_file.filename().string());
    return;
  }
  std::string t((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  size_t at = 8;
  uint32_t n = 0;
  if (t.size() < 12 || t.compare(0, 8, "SVRUNIV1") != 0) {
    REXLOG_WARN("[svr2011] universe mods: {} isn't one", g_file.string());
    return;
  }
  std::memcpy(&n, t.data() + at, 4);
  at += 4;
  const uint32_t p = P(base);
  uint8_t* ent = base + (p ? Entries(base, p) : g_entries + g_shift);
  uint8_t* rows = base + g_rows;
  std::vector<int> to(n, -1);  // the file's mod i -> its side index now (by folder)
  std::map<std::string, int> by;
  for (size_t i = 0; i < g_ids.size(); ++i) by[SuperstarModFolder(g_ids[i])] = int(i);
  int kept = 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (at >= t.size()) {
    REXLOG_WARN("[svr2011] universe mods: {} is cut short", g_file.string());
    return;
  }
    const size_t len = uint8_t(t[at++]);
    if (at + len + kEntrySize + kPlaces > t.size()) {
    REXLOG_WARN("[svr2011] universe mods: {} is cut short", g_file.string());
    return;
  }
    const std::string f = t.substr(at, len);
    at += len;
    const auto it = by.find(f);
    if (it != by.end()) {
      to[i] = it->second, ++kept;
      std::memcpy(ent + it->second * kEntrySize, t.data() + at, kEntrySize);
      std::memcpy(rows + it->second * kRow, t.data() + at + kEntrySize, kPlaces);
    }
    at += kEntrySize + kPlaces;
  }
  if (at + size_t(n) * n <= t.size())
    for (uint32_t i = 0; i < n; ++i)
      for (uint32_t j = 0; j < n; ++j) {
        const uint8_t v = uint8_t(t[at + i * n + j]);
        if (!v || to[i] < 0 || to[j] < 0 || to[i] == to[j]) continue;
        const int lo = std::min(to[i], to[j]), hi = std::max(to[i], to[j]);
        rows[lo * kRow + kPlaces + hi] = v;
      }
  UNIVERSE_LOG_INFO("[svr2011] universe mods: {} of {} mods' Universe data read ({} mods on now)", kept, n, g_ids.size());
}

}  // namespace

void InstallUniverseMods(rex::memory::Memory* memory, const fs::path& saves) {
  InstallUniverseShows(memory, saves);
  g_memory = memory;
  g_save = saves / "SaveData.dat";
  g_file = saves / ".universe" / "mods.bin";
  {  // (2.1.2 test builds kept it as Saves\SaveData.universe_mods.bin - moved, and the save header the saves layer
     // made for it removed)
    std::error_code ec;
    fs::create_directories(g_file.parent_path(), ec);
    const fs::path old = saves / "SaveData.universe_mods.bin";
    if (fs::is_regular_file(old, ec)) {
      if (!fs::exists(g_file, ec)) fs::rename(old, g_file, ec);
      if (!ec) fs::remove(old, ec);
      for (const char* x : {".header", ".png", ".file"}) fs::remove(saves / ".info" / ("SaveData.universe_mods.bin" + std::string(x)), ec);
      UNIVERSE_LOG_INFO("[svr2011] universe mods: side table moved to {}", g_file.string());
    }
  }
  g_ids = SuperstarModIds(false);  // (not the host's fetched ones)
  if (g_ids.size() > kMax) {
    REXLOG_WARN("[svr2011] universe mods: {} mods - the first {} take part in Universe", g_ids.size(), kMax);
    g_ids.resize(kMax);
  }
  g_entries = memory->SystemHeapAlloc(kMax * kEntrySize + 8);
  g_rows = memory->SystemHeapAlloc(kMax * kRow);
  g_shift = 0;
  Clear();
  g_seen = SaveTime();  // (the save there at start: only a save the game writes later is the side table's cue)
  g_loaded = g_seen == fs::file_time_type{};  // (no save yet: the first one written is a new Universe)
  UNIVERSE_LOG_INFO("[svr2011] universe mods: {} mods have a Universe place (side table {:08X} / {:08X})", g_ids.size(),
              g_entries, g_rows);
}

bool UniverseModIn(uint32_t id) { return g_entries && Index(id) >= 0; }

int64_t UniverseModPlace(uint8_t* base, uint32_t id) {
  const int i = Index(id);
  const uint32_t p = P(base);
  if (i < 0 || !p || !g_entries) return -1;
  Fresh(base, p, base + Entries(base, p));
  const uint32_t d = Entries(base, p) + uint32_t(i) * kEntrySize - (p + kEntries);  // (a multiple of 8)
  const uint32_t k = ((d >> 3) * 0x0AAAAAABu) & 0x1FFFFFFFu;  // (3k = d / 8 mod 2^29: 0x0AAAAAAB = 1/3 mod 2^29)
  if (uint32_t(k * kEntrySize) != d) {
    REXLOG_WARN("[svr2011] universe mods: no place for id {} (d {:08X})", id, d);
    return -1;
  }
  return int64_t(k);
}

int64_t UniverseModPair(uint8_t* base, uint32_t table, uint32_t a, int64_t place_a, uint32_t b, int64_t place_b,
                        bool working_copy) {
  const uint32_t p = P(base);
  if (!p || !g_rows || a == b || (table != p + kRivalry && !working_copy)) return -1;
  if (table != p + kRivalry) {  // (a working copy: its mod pairs are the side bytes themselves - see the header)
    static bool said = false;
    if (!said) {
      said = true;
      UNIVERSE_LOG_INFO("[svr2011] universe mods: rivalry working copy at {:08X} - its mod pairs use the side table", table);
    }
  }
  const int ia = Index(a), ib = Index(b);
  int row = -1;
  uint32_t col = 0;
  if (ia >= 0 && ib >= 0) {
    row = std::min(ia, ib), col = kPlaces + uint32_t(std::max(ia, ib));
  } else if (ia >= 0) {
    if (place_b < 0 || place_b >= kPlaces) return -1;
    row = ia, col = uint32_t(place_b);
  } else if (ib >= 0) {
    if (place_a < 0 || place_a >= kPlaces) return -1;
    row = ib, col = uint32_t(place_a);
  } else {
    return -1;
  }
  const uint32_t off = g_rows + uint32_t(row) * kRow + col - table;
  return off == 0xFFFFFFFFu ? -1 : int64_t(int32_t(off));
}

void UniverseModsReset() {
  UniverseShowsReset();
  Clear();
  UNIVERSE_LOG_INFO("[svr2011] universe mods: Universe reset - the mods' side table cleared");
}

void UniverseModsLoaded(uint8_t* base) {
  UniverseShowsLoaded(base);
  if (!g_memory || !g_entries) return;
  Read(base);
  g_seen = SaveTime();
  g_loaded = true;
}

namespace {
constexpr uint32_t kTeams = 0xF5C8, kTeamSize = 270, kTeamCount = 70, kTeamName = 0x50, kNoMember = 0x200;
std::array<uint8_t,kTeamCount*kTeamSize> default_teams{};
bool default_teams_ready=false;
uint64_t team_reset_revision=0;

struct Team {
  std::vector<uint32_t> members;
  std::string name;
  bool operator==(const Team& o) const { return members == o.members && name == o.name; }
};

Team ReadTeam(const uint8_t* t) {
  Team out;
  const uint32_t n = std::min<uint32_t>(uint32_t(t[0]) << 8 | t[1], 5);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t id = uint32_t(t[2 + 2 * i]) << 8 | t[3 + 2 * i];
    if (id != kNoMember) out.members.push_back(id);
  }
  for (uint32_t i = kTeamName; i < kTeamName + 48 && t[i] >= 0x20 && t[i] < 0x7F; ++i) out.name += char(t[i]);
  return out;
}

std::string Members(const Team& t) {
  std::string out;
  for (const uint32_t id : t.members) {
    const std::string mod = SuperstarModFolder(id);
    out += (out.empty() ? "" : ", ") + std::to_string(id) + (mod.empty() ? "" : " (mod " + mod + ")");
  }
  return out.empty() ? "none" : out;
}
}  // namespace

namespace {
struct TeamTenure {uint32_t born=0;bool established=true;uint32_t hostile_since=100000,retired_until=0,review_since=100000,inactive_since=100000;bool manual=false,user_deleted=false;};
std::map<std::string,TeamTenure> tenure;bool tenure_loaded=false;uint32_t team_review_year=0;
std::recursive_mutex team_mutex;
using AlliancePair=std::array<uint32_t,2>;
std::map<AlliancePair,std::array<uint32_t,2>> alliance_history;bool alliance_loaded=false,alliance_dirty=false;
std::array<uint32_t,14> tag_age_masks{};std::array<std::array<uint32_t,3>,14> tag_age_since{};bool tag_age_loaded=false;
uint32_t observed_alliance_week=100000;
uint32_t TeamOverall(uint8_t* b,uint32_t id){const auto index=RosterIndex(b,id);if(index>=512)return 0;const auto r=RosterEntry(0x82E407C0,260,index);uint32_t sum=0;for(unsigned k=0;k<7;++k)sum+=b[r+k];return sum/7;}
uint32_t TeamStyleGap(uint8_t* b,uint32_t a,uint32_t z){const auto ia=RosterIndex(b,a),iz=RosterIndex(b,z);if(ia>=512||iz>=512)return 100;const auto ra=RosterEntry(0x82E407C0,260,ia),rz=RosterEntry(0x82E407C0,260,iz);uint32_t gap=0;for(unsigned k=0;k<7;++k)gap+=uint32_t(std::abs(int(b[ra+k])-int(b[rz+k])));return gap/7;}
std::string TeamKey(const Team& team){auto ids=team.members;std::sort(ids.begin(),ids.end());std::string key;for(auto id:ids)key+=std::to_string(id)+",";return key;}
void LoadTenure(){
 if(tenure_loaded)return;tenure_loaded=true;tenure.clear();team_review_year=0;
 std::ifstream in(g_file.parent_path()/"team_tenure.cfg");std::string magic,key;uint32_t born,established,hostile;
 if(!(in>>magic)||(magic!="SVRTEAM1"&&magic!="SVRTEAM2"&&magic!="SVRTEAM3"&&magic!="SVRTEAM4"&&magic!="SVRTEAM5"&&magic!="SVRTEAM6"))return;
 if(magic=="SVRTEAM3"||magic=="SVRTEAM4"||magic=="SVRTEAM5"||magic=="SVRTEAM6")in>>team_review_year;
 while(in>>std::quoted(key)>>born>>established){hostile=100000;if(magic!="SVRTEAM1"&&!(in>>hostile))break;uint32_t retired=0,review=100000,inactive=100000;
  if((magic=="SVRTEAM4"||magic=="SVRTEAM5"||magic=="SVRTEAM6")&&!(in>>retired))break;
  if((magic=="SVRTEAM5"||magic=="SVRTEAM6")&&!(in>>review>>inactive))break;
  unsigned manual=0,deleted=0;
  if(magic=="SVRTEAM6"&&!(in>>manual>>deleted))break;
  if(born<100000&&established<2&&retired<100084&&review<=100000&&inactive<=100000&&manual<=1&&deleted<=1)tenure[key]={born,established!=0,hostile,retired,review,inactive,manual!=0,deleted!=0};
 }
}
void SaveTenure(){std::error_code ec;std::filesystem::create_directories(g_file.parent_path(),ec);auto file=g_file.parent_path()/"team_tenure.cfg",tmp=file;tmp+=".tmp";std::ofstream out(tmp);out<<"SVRTEAM6\n"<<team_review_year<<'\n';for(const auto& [key,t]:tenure)out<<std::quoted(key)<<' '<<t.born<<' '<<t.established<<' '<<t.hostile_since<<' '<<t.retired_until<<' '<<t.review_since<<' '<<t.inactive_since<<' '<<t.manual<<' '<<t.user_deleted<<'\n';out.close();if(out)std::filesystem::rename(tmp,file,ec);}
bool TeamPairOnCooldown(uint32_t a,uint32_t z,uint32_t day){const auto key=std::to_string(std::min(a,z))+","+std::to_string(std::max(a,z))+",";const auto it=tenure.find(key);return it!=tenure.end()&&(it->second.user_deleted||day<it->second.retired_until);}
uint32_t TeamMonthlyRoll(const std::string& key,uint32_t day){uint32_t hash=2166136261u;for(unsigned char c:key)hash=(hash^c)*16777619u;hash^=(day/28)*2654435761u;hash^=hash>>16;hash*=2246822519u;hash^=hash>>13;return hash%100;}
int TeamRelation(PPCContext& context,uint8_t* b,uint32_t save,uint32_t a,uint32_t z){auto c=context;c.r3.u64=a;c.r4.u64=z;sub_825AD850(c,b);return c.r3.s32==-1?0:int(int8_t(b[save+kUniverse+kRivalry+c.r3.u32]));}
void LoadAllianceHistory(){if(alliance_loaded)return;alliance_loaded=true;alliance_history.clear();std::ifstream in(g_file.parent_path()/"alliance_tenure.cfg");std::string magic;uint32_t a,z,since,last;if(in>>magic&&magic=="SVRALLY1")while(in>>a>>z>>since>>last)if(a<z&&z<512&&since<=last&&last<100000)alliance_history[{a,z}]={since,last};}
uint32_t ObserveAlliance(uint32_t a,uint32_t z,int score,uint32_t day){
 LoadAllianceHistory();const AlliancePair pair{std::min(a,z),std::max(a,z)};
 if(score<64){alliance_dirty|=alliance_history.erase(pair)>0;return 0;}
 auto [it,fresh]=alliance_history.try_emplace(pair,std::array<uint32_t,2>{day,day});
 it->second[0]=UniverseAllianceSince(it->second[0],day,true);alliance_dirty|=fresh||it->second[1]!=day;it->second[1]=day;return day-it->second[0];
}
void SaveAllianceHistory(){if(!alliance_dirty)return;std::error_code ec;std::filesystem::create_directories(g_file.parent_path(),ec);auto file=g_file.parent_path()/"alliance_tenure.cfg",tmp=file;tmp+=".tmp";std::ofstream out(tmp);out<<"SVRALLY1\n";for(const auto& [pair,age]:alliance_history)out<<pair[0]<<' '<<pair[1]<<' '<<age[0]<<' '<<age[1]<<'\n';out.close();if(out){std::filesystem::rename(tmp,file,ec);if(!ec)alliance_dirty=false;}}
void SyncTagBrandTenure(uint32_t day){
 const auto file=g_file.parent_path()/"tag_brand_tenure.cfg";bool legacy=false;
 if(!tag_age_loaded){tag_age_loaded=true;for(auto& row:tag_age_since)row.fill(100000);std::ifstream in(file);std::string magic;uint32_t title,mask,a,z,c;
  if(in>>magic&&magic=="SVRTAGAGE1"){while(in>>title>>mask>>a>>z>>c)if(title<14&&mask<8&&a<=100000&&z<=100000&&c<=100000){tag_age_masks[title]=mask;tag_age_since[title]={a,z,c};}}
  else legacy=true;
 }
 bool dirty=false;
 for(uint32_t title=0;title<14;++title){const auto mask=UniverseTitleTag(title)?UniverseTitleOwningBrands(title):0;
  for(uint32_t home=0;home<3;++home){auto& since=tag_age_since[title][home];const bool owns=mask&(1u<<home);
   if(!owns){if(since!=100000){since=100000;dirty=true;}}
   else if(!(tag_age_masks[title]&(1u<<home))||since>day){since=legacy&&day>=84?day-84:day;dirty=true;}
  }
  dirty|=tag_age_masks[title]!=mask;tag_age_masks[title]=mask;
 }
 if(!dirty)return;std::error_code ec;std::filesystem::create_directories(file.parent_path(),ec);auto tmp=file;tmp+=".tmp";std::ofstream out(tmp);out<<"SVRTAGAGE1\n";
 for(uint32_t t=0;t<14;++t)if(tag_age_masks[t])out<<t<<' '<<tag_age_masks[t]<<' '<<tag_age_since[t][0]<<' '<<tag_age_since[t][1]<<' '<<tag_age_since[t][2]<<'\n';out.close();if(out)std::filesystem::rename(tmp,file,ec);
}
uint32_t TeamHome(PPCContext& context,uint8_t* b,const Team& team){
 uint32_t home=512,men=0;for(auto id:team.members){if(id>=512)continue;auto c=context;c.r3.u64=id;sub_828B6950(c,b);if(c.r3.u32)continue;
  const auto h=UniverseTitleRosterHome(context,b,id);if(h>=3||(home<3&&home!=h))return 512;home=h;++men;}
 return men>=2?home:512;
}
std::array<uint32_t,3> TeamCounts(PPCContext& context,uint8_t* b,uint32_t save,int exclude=-1){std::array<uint32_t,3> counts{};for(unsigned i=0;i<kTeamCount;++i)if(int(i)!=exclude){const auto home=TeamHome(context,b,ReadTeam(b+save+kTeams+i*kTeamSize));if(home<3)++counts[home];}return counts;}
bool SafeTeamBreak(PPCContext& context,uint8_t* b,uint32_t save,unsigned slot,const Team& team){
 const auto home=TeamHome(context,b,team);if(home>=3)return true;const auto counts=TeamCounts(context,b,save,int(slot));
 for(uint32_t title=0;title<14;++title)if(UniverseTitleTag(title)){const auto mask=UniverseTitleOwningBrands(title);if(!(mask&(1u<<home)))continue;uint32_t total=0;for(unsigned h=0;h<3;++h)if(mask&(1u<<h))total+=counts[h];if(mask && !(mask&(mask-1))){const auto people=UniverseRosterPeople(context,b);const auto men=uint32_t(std::count_if(people.begin(),people.end(),[&](const auto& p){return !p.woman && UniverseTitleRosterHome(context,b,p.id)==home;}));if(counts[home]<UniverseTagTeamTarget(mask,men))return false;}else if(total<2)return false;}
 return true;
}
bool TeamChampions(PPCContext& context,uint8_t* b,const Team& team){for(unsigned title=0;title<14;++title)if(UniverseTitleTag(title)){const auto ids=UniverseTitleHolderIds(context,b,title);for(auto id:ids)if(id<512&&std::find(team.members.begin(),team.members.end(),id)!=team.members.end())return true;}return false;}
void RetireTeam(const Team& team,uint32_t day){tenure[TeamKey(team)].review_since=100000;tenure[TeamKey(team)].retired_until=day+84;for(size_t a=0;a<team.members.size();++a)for(size_t z=a+1;z<team.members.size();++z){Team pair;pair.members={team.members[a],team.members[z]};tenure[TeamKey(pair)].retired_until=day+84;}}

}
void CaptureUniverseDefaultTeams(uint8_t* base) {
  if(default_teams_ready)return;
  const auto save=Rd32(base+kSavePtr);
  if(!save)return;
  // The startup team loader completes before the user's SaveData is applied.
  // Require the disc roster's seven teams before retaining a complete table.
  constexpr uint32_t first_members[]={281,104,131,175,135,103,102};
  const auto* table=base+save+kTeams;
  for(uint32_t slot=0;slot<kTeamCount;++slot){
    const auto team=ReadTeam(table+slot*kTeamSize);
    if(slot<std::size(first_members)){
      if(team.members.size()<2 || team.members.front()!=first_members[slot])return;
    }else if(!team.members.empty() || !team.name.empty())return;
  }
  std::memcpy(default_teams.data(),table,default_teams.size());
  default_teams_ready=true;
  UNIVERSE_LOG_INFO("Universe teams: captured seven default teams");
}
bool UniverseDefaultTeamsReady(){return default_teams_ready;}
void UniverseResetDefaultTeams(uint8_t* base) {
  std::lock_guard lock(team_mutex);
  const auto save=Rd32(base+kSavePtr);
  if(!save || !default_teams_ready)return;
  std::memcpy(base+save+kTeams,default_teams.data(),default_teams.size());
  tenure.clear();
  team_review_year=0;
  alliance_history.clear();alliance_loaded=true;alliance_dirty=false;observed_alliance_week=100000;
  tag_age_masks.fill(0);for(auto& row:tag_age_since)row.fill(100000);tag_age_loaded=true;
  tenure_loaded=true;
  ++team_reset_revision;
  UNIVERSE_LOG_INFO("Universe reset: restored seven default teams");
}
namespace {
using TeamTable = std::array<Team,kTeamCount>;

TeamTable ReadTeamTable(uint8_t* base,uint32_t save){
 TeamTable table;
 for(unsigned i=0;i<kTeamCount;++i)table[i]=ReadTeam(base+save+kTeams+i*kTeamSize);
 return table;
}

void RememberManualTeamChange(uint8_t* base,uint32_t save,const TeamTable& before,int saved_slot){
 const auto after=ReadTeamTable(base,save);
 const auto day=Rd32(base+save+kUniverse+23696);
 if(day>=100000)return;
 std::lock_guard lock(team_mutex);
 LoadTenure();
 bool changed=false;
 for(unsigned i=0;i<kTeamCount;++i){
  const auto& old=before[i];
  if(old.members.size()<2 || old.members==after[i].members)continue;
  const auto key=TeamKey(old);
  if(std::any_of(after.begin(),after.end(),[&](const Team& team){return TeamKey(team)==key;}))continue;
  tenure[key].user_deleted=true;
  for(size_t a=0;a<old.members.size();++a)for(size_t z=a+1;z<old.members.size();++z){
   Team pair;pair.members={old.members[a],old.members[z]};
   tenure[TeamKey(pair)].user_deleted=true;
  }
  changed=true;
 }
 if(saved_slot>=0 && unsigned(saved_slot)<kTeamCount){
  const auto& team=after[saved_slot];
  if(team.members.size()>=2){
   for(size_t a=0;a<team.members.size();++a)for(size_t z=a+1;z<team.members.size();++z){
    Team pair;pair.members={team.members[a],team.members[z]};
    auto& choice=tenure[TeamKey(pair)];choice.user_deleted=false;choice.retired_until=0;
   }
   tenure[TeamKey(team)]={day,true,100000,0,100000,100000,true,false};
   UNIVERSE_LOG_INFO("Universe teams: saved manual team {} (slot {}; {})",team.name,saved_slot,Members(team));
   changed=true;
  }
 }
 if(changed)SaveTenure();
}

bool AddsSecondTeam(const TeamTable& before,const TeamTable& after){
 for(unsigned slot=0;slot<kTeamCount;++slot){
  if(after[slot].members.size()<2)continue;
  for(auto id:after[slot].members){
   if(before[slot].members.size()>=2 &&
      std::find(before[slot].members.begin(),before[slot].members.end(),id)!=before[slot].members.end())continue;
   for(unsigned other=0;other<kTeamCount;++other){
    if(other==slot || after[other].members.size()<2)continue;
    const auto& members=after[other].members;
    if(std::find(members.begin(),members.end(),id)!=members.end())return true;
   }
  }
 }
 return false;
}

template <typename Native>
void TrackManualTeamEdit(PPCContext& ctx,uint8_t* base,Native original,uint32_t slot_offset){
 const auto save=Rd32(base+kSavePtr);
 if(!save){original(ctx,base);return;}
 const auto screen=ctx.r3.u32;
 if(!slot_offset && Rd32(base+screen+308)!=1){original(ctx,base);return;}
 const auto before=ReadTeamTable(base,save);
 std::array<uint8_t,kTeamCount*kTeamSize> backup;
 auto* table=base+save+kTeams;
 std::memcpy(backup.data(),table,backup.size());
 original(ctx,base);
 if(save==Rd32(base+kSavePtr)){
  if(AddsSecondTeam(before,ReadTeamTable(base,save))){
   std::memcpy(table,backup.data(),backup.size());
   REXLOG_WARN("Universe teams: edit rejected because a superstar already belongs to another team");
   return;
  }
  // The native Save action writes the resolved team slot to its editor.
  const int slot=slot_offset?int(Rd32(base+screen+slot_offset)):-1;
  RememberManualTeamChange(base,save,before,slot);
 }
}
// A member listed twice in one team (report a6aa1e: a stock partner of a mod joined their team after each match,
// sub_825B7B40's mod answer had skipped the "already in one team" check) - the later copies go, the members after
// them move up (id +2 + 2i, its byte +12 + i) and the count (+0) is the members left.
void DropRepeatedMembers(uint8_t* base, uint32_t save) {
  for (uint32_t k = 0; k < kTeamCount; ++k) {
    uint8_t* t = base + save + kTeams + k * kTeamSize;
    const uint32_t count = uint32_t(t[0]) << 8 | t[1];
    if (count < 2 || count > 5) continue;  // (an empty table - before a save loads it's all 0 - or not a team)
    uint32_t ids[5], n = 0;
    uint8_t bytes[5];
    bool dropped = false;
    std::string gone;
    for (uint32_t i = 0; i < 5; ++i) {
      const uint32_t id = uint32_t(t[2 + 2 * i]) << 8 | t[3 + 2 * i];
      if (id >= kNoMember) continue;
      if (std::find(ids, ids + n, id) != ids + n) {
        dropped = true;
        gone += (gone.empty() ? "" : ", ") + std::to_string(id);
        continue;
      }
      ids[n] = id, bytes[n] = t[12 + i], ++n;
    }
    if (!dropped) continue;
    for (uint32_t i = 0; i < 5; ++i) {
      const uint32_t id = i < n ? ids[i] : kNoMember;
      t[2 + 2 * i] = uint8_t(id >> 8), t[3 + 2 * i] = uint8_t(id);
      t[12 + i] = i < n ? bytes[i] : 0;
    }
    t[0] = 0, t[1] = uint8_t(n);
    REXLOG_INFO("[svr2011] universe teams: team {} listed {} more than once - the copies taken out, {} left", k + 1,
                gone, n);
  }
}
}  // namespace

namespace {
// SVR2011_TEST_TEAM_ENTRANCE=<team>,<tag entrance>[,<trio entrance>] (UniverseTeamsTick, TestTeamOf)
const std::array<int, 3>& TestTeamEntrance() {
  static const std::array<int, 3> v = [] {
    std::array<int, 3> r{-1, 0, 0};
    if (const char* e = std::getenv("SVR2011_TEST_TEAM_ENTRANCE")) std::sscanf(e, "%d,%d,%d", &r[0], &r[1], &r[2]);
    return r;
  }();
  return v;
}

// a test game: the exe in runs\svrtest\ (its UserData is svrtest's private copy)
bool TestGame() {
  static const bool test = [] {
    std::string exe = rex::filesystem::GetExecutableFolder().string();
    std::replace(exe.begin(), exe.end(), '/', '\\');
    std::transform(exe.begin(), exe.end(), exe.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return exe.find("\\runs\\svrtest\\") != std::string::npos;
  }();
  return test;
}
}  // namespace

uint32_t TestTeamRecord(uint8_t* base) {
  const std::array<int, 3>& te = TestTeamEntrance();
  if (te[0] < 0 || te[0] >= int(kTeamCount) || !TestGame()) return 0;
  const uint32_t save = Rd32(base + kSavePtr);
  return save ? save + kTeams + uint32_t(te[0]) * kTeamSize : 0;
}

int TestTeamOf(uint8_t* base, uint32_t id) {
  const std::array<int, 3>& te = TestTeamEntrance();
  if (te[0] < 0 || te[0] >= int(kTeamCount) || !TestGame()) return -1;
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save) return -1;
  const Team team = ReadTeam(base + save + kTeams + uint32_t(te[0]) * kTeamSize);
  if (team.members.size() < 2 || std::find(team.members.begin(), team.members.end(), id) == team.members.end()) return -1;
  return te[0];
}

void UniverseTeamsTick(uint8_t* base) {
  static uint32_t frames = 0, save_seen = 0, grace = 0;  // (grace: ticks after a list - a save still coming in)
  static std::vector<Team> seen;
  if (++frames % 30) return;
  CaptureUniverseDefaultTeams(base);
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save) return;
  DropRepeatedMembers(base, save);
  // Test aid: SVR2011_TEST_TEAM_ENTRANCE=<team>,<tag entrance>[,<trio entrance>] - that team's (0-69) entrances in
  // TEAM MANAGER's two blocks, +0x14 tag / +0x1A trio (each followed by its music and movie, left alone; stock e.g.
  // Hart Dynasty 720 / 774): a team entrance a test can play without the menus. Only in a test game - the exe in
  // runs\svrtest\, whose UserData is svrtest's private copy - and only in memory; a save the game writes then goes
  // to that copy, never a player's.
  // The members' match slots are made that team by the test match (TestTeamOf), before the match builds its
  // entrance order: marked here, during the entrances, only the other team's first entrant walked out (9 Nov).
  const std::array<int, 3>& team_entrance = TestTeamEntrance();
  static bool team_entrance_done = false;
  if (!team_entrance_done && team_entrance[0] >= 0 && team_entrance[0] < int(kTeamCount)) {
    if (!TestGame()) {
      team_entrance_done = true;
      REXLOG_WARN("[svr2011] test: SVR2011_TEST_TEAM_ENTRANCE ignored - not a test game (runs\\svrtest\\)");
    } else if (uint8_t* t = base + save + kTeams + uint32_t(team_entrance[0]) * kTeamSize; ReadTeam(t).members.size() >= 2) {
      team_entrance_done = true;
      const auto put = [&](uint32_t off, int n) {
        if (n > 0) t[off] = uint8_t(n >> 8), t[off + 1] = uint8_t(n);
      };
      put(0x14, team_entrance[1]);
      put(0x1A, team_entrance[2]);
      REXLOG_INFO("[svr2011] test: team {} ({}) entrances tag {} trio {}", team_entrance[0], ReadTeam(t).name,
                  uint32_t(t[0x14]) << 8 | t[0x15], uint32_t(t[0x1A]) << 8 | t[0x1B]);
    }
  }
  std::vector<Team> now;
  for (uint32_t k = 0; k < kTeamCount; ++k) now.push_back(ReadTeam(base + save + kTeams + k * kTeamSize));
  const auto in_use = [](const Team& t) { return !t.members.empty() || !t.name.empty(); };
  int changed = 0;
  for (uint32_t k = 0; k < kTeamCount && !seen.empty(); ++k) changed += !(now[k] == seen[k]);
  if (save != save_seen || seen.empty() || changed > 3 || (changed && grace)) {  // (a save came in: the list)
    grace = 60;  // (about 30 s: a save's teams come in over several seconds)
    std::string list;
    int n = 0;
    for (uint32_t k = 0; k < kTeamCount; ++k)
      if (in_use(now[k])) ++n, list += fmt::format("{}{} \"{}\" [{}]", list.empty() ? "" : "; ", k + 1, now[k].name, Members(now[k]));
    UNIVERSE_LOG_INFO("[svr2011] universe teams: {} in this save{}{}", n, n ? ": " : "", list);
  } else {
    if (grace) --grace;
    const char* when = InMatch() ? "during a match" : "outside a match";
    for (uint32_t k = 0; k < kTeamCount; ++k) {
      if (now[k] == seen[k]) continue;
      const Team& a = seen[k];
      const Team& b = now[k];
      if (!in_use(a))
        UNIVERSE_LOG_INFO("[svr2011] universe teams: team {} \"{}\" made - {} ({})", k + 1, b.name, Members(b), when);
      else if (!in_use(b) || b.members.size() < 2)
        UNIVERSE_LOG_INFO("[svr2011] universe teams: team {} \"{}\" dissolved - it had {}, now {} ({})", k + 1, a.name,
                    Members(a), Members(b), when);
      else
        UNIVERSE_LOG_INFO("[svr2011] universe teams: team {} \"{}\" changed - {} -> \"{}\" {} ({})", k + 1, a.name,
                    Members(a), b.name, Members(b), when);
    }
  }
  seen = std::move(now);
  save_seen = save;
}

void UniverseModsTick(uint8_t* base) {
  UniverseShowsTick(base);
  static uint32_t frames = 0;
  if (!g_entries || g_ids.empty() || !g_loaded || ++frames % 60) return;  // (about once a second; never before a load:
  // the file would lose what it holds)
  const auto t = SaveTime();
  if (t == fs::file_time_type{} || t == g_seen) return;
  g_seen = t;
  Write(base);
}

}  // namespace svr2011

// Confirmed Teams editor Save and Delete paths, including the delete prompt.
REX_EXTERN(__imp__sub_824ACDC8);
REX_HOOK_RAW(sub_824ACDC8){svr2011::TrackManualTeamEdit(ctx,base,__imp__sub_824ACDC8,292);}
// The Universe member editor writes its selected slot at parent+284.
REX_EXTERN(__imp__sub_824A7890);
REX_HOOK_RAW(sub_824A7890){svr2011::TrackManualTeamEdit(ctx,base,__imp__sub_824A7890,284);}
REX_EXTERN(__imp__sub_824A2538);
REX_HOOK_RAW(sub_824A2538){svr2011::TrackManualTeamEdit(ctx,base,__imp__sub_824A2538,0);}

REX_EXTERN(__imp__sub_825C3D70);
REX_EXTERN(sub_825AD850);
namespace svr2011 {
static void ProtectUniverseTeams(PPCContext& context,uint8_t* b){
 const auto save=Rd32(b+kSavePtr);if(!save){__imp__sub_825C3D70(context,b);return;}
 const auto day=Rd32(b+save+kUniverse+23696);if(day>=100000){__imp__sub_825C3D70(context,b);return;}
 // Do not let the native lifecycle recreate teams during the reset week.
 if(!UniverseTeamEvolutionReady(day))return;
 std::lock_guard lock(team_mutex);LoadTenure();if(team_review_year>day/336)team_review_year=day/336;SyncTagBrandTenure(day);
 // Observe alliances independently of whether the rankings screen was opened.
 if(observed_alliance_week!=day/7){observed_alliance_week=day/7;const auto people=UniverseRosterPeople(context,b);
  for(size_t a=0;a<people.size();++a)if(!people[a].woman)for(size_t z=a+1;z<people.size();++z)if(!people[z].woman){
   const auto ha=UniverseTitleRosterHome(context,b,people[a].id),hz=UniverseTitleRosterHome(context,b,people[z].id);if(ha>=3||ha!=hz)continue;
   ObserveAlliance(people[a].id,people[z].id,TeamRelation(context,b,save,people[a].id,people[z].id),day);
  }
 }
 std::array<std::array<uint8_t,kTeamSize>,kTeamCount> before{};std::array<Team,kTeamCount> teams;
 for(unsigned i=0;i<kTeamCount;++i){std::memcpy(before[i].data(),b+save+kTeams+i*kTeamSize,kTeamSize);teams[i]=ReadTeam(before[i].data());const auto& team=teams[i];if(team.members.size()<2)continue;
  const auto key=TeamKey(team);if(!tenure.contains(key)||tenure[key].born>day)tenure[key]={day,true};
  auto& t=tenure[key];
  // Earlier releases tracked generated teams as non-established. Preserve
  // the remaining teams unless they match a known native default.
  if(t.established&&!t.manual){
   bool native_default=false;
   if(default_teams_ready)for(unsigned slot=0;slot<7;++slot)
    native_default|=TeamKey(ReadTeam(default_teams.data()+slot*kTeamSize))==key;
   t.manual=!native_default;
  }
  if(t.manual)continue;
  bool hostile=false,inactive=true;
  for(auto id:team.members)inactive&=UniverseRecentAppearances(b,id)==0;
  for(size_t a=0;a<team.members.size();++a)for(size_t z=a+1;z<team.members.size();++z)hostile|=TeamRelation(context,b,save,team.members[a],team.members[z])<=-64;
  if(!hostile)t.hostile_since=100000;else if(t.hostile_since>day)t.hostile_since=day;
  if(!inactive)t.inactive_since=100000;else if(t.inactive_since>day)t.inactive_since=day;
 }
 __imp__sub_825C3D70(context,b);
 for(unsigned i=0;i<kTeamCount;++i){const auto address=save+kTeams+i*kTeamSize;auto after=ReadTeam(b+address);const auto& old=teams[i];
  if(old.members.size()>=2&&old.members!=after.members){const auto t=tenure[TeamKey(old)];const auto hostile=t.hostile_since<=day?day-t.hostile_since:0;
   if(t.manual||!UniverseTeamBreakupAllowed(day-t.born,t.established,TeamChampions(context,b,old),hostile,TeamMonthlyRoll(TeamKey(old),day))||!SafeTeamBreak(context,b,save,i,old)){
    std::memcpy(b+address,before[i].data(),kTeamSize);after=old;
   }else{RetireTeam(old,day);UNIVERSE_LOG_INFO("Universe teams: sustained conflict dissolved {} after {} hostile days; division preserved",old.name,hostile);}
  }
  if(after.members.size()<2)continue;const auto key=TeamKey(after);
  const bool existed=std::any_of(teams.begin(),teams.end(),[&](const auto& team){return team.members.size()>=2&&TeamKey(team)==key;});if(existed)continue;
  const auto home=TeamHome(context,b,after);bool assigned=false;for(unsigned t=0;t<14;++t)assigned|=home<3&&UniverseTitleTag(t)&&(UniverseTitleOwningBrands(t)&(1u<<home));
  bool coherent=home<3&&assigned&&(!tenure.contains(key)||(!tenure[key].user_deleted&&day>=tenure[key].retired_until));
  const auto counts=TeamCounts(context,b,save,int(i));
  for(unsigned other=0;other<kTeamCount;++other)if(other!=i){const auto team=ReadTeam(b+save+kTeams+other*kTeamSize);for(auto id:after.members)if(std::find(team.members.begin(),team.members.end(),id)!=team.members.end())coherent=false;}
  for(size_t a=0;a<after.members.size();++a)for(size_t z=a+1;z<after.members.size();++z){const auto first=after.members[a],second=after.members[z];const auto score=TeamRelation(context,b,save,first,second);const auto age=ObserveAlliance(first,second,score,day);
   const bool allies=score>=64&&UniverseTagAffinity(TeamOverall(b,first),TeamOverall(b,second),score,age);
   const bool neutral=score<64&&home<3&&counts[home]<3&&UniverseNeutralTagScore(TeamOverall(b,first),TeamOverall(b,second),TeamStyleGap(b,first,second),score,false)>=0;
   coherent&=!TeamPairOnCooldown(first,second,day)&&(allies||neutral);
  }
  if(coherent)tenure[key]={day,false};else{std::memcpy(b+address,before[i].data(),kTeamSize);UNIVERSE_LOG_INFO("Universe teams: native formation deferred (affinity, alliance age, home or division): {}",after.name);}
 }
 // A review schedules a possible separation, followed by four weeks in which
 // improved cohesion cancels it. Age alone never causes an immediate breakup.
 int candidate=-1,best=-100000;
 for(unsigned i=0;i<kTeamCount;++i){const auto team=ReadTeam(b+save+kTeams+i*kTeamSize);if(team.members.size()<2)continue;
  auto& t=tenure[TeamKey(team)];if(t.manual||t.born>day)continue;if(t.review_since>day)t.review_since=100000;const auto age=day-t.born,hostile=t.hostile_since<=day?day-t.hostile_since:0,inactive=t.inactive_since<=day?day-t.inactive_since:0;
  int relation=127;uint32_t low=100,high=0;for(auto id:team.members){low=std::min(low,TeamOverall(b,id));high=std::max(high,TeamOverall(b,id));}
  for(size_t a=0;a<team.members.size();++a)for(size_t z=a+1;z<team.members.size();++z)relation=std::min(relation,TeamRelation(context,b,save,team.members[a],team.members[z]));
  const bool weak=hostile>=28 || (!t.established&&relation<64&&(high-low>12||inactive>=56||age>=336));
  const bool champion=TeamChampions(context,b,team),safe=SafeTeamBreak(context,b,save,i,team);
  const bool eligible=weak&&UniverseAnnualTeamEligible(age,t.established,champion,hostile)&&safe;
  if(t.review_since<100000){if(!eligible){t.review_since=100000;UNIVERSE_LOG_INFO("Universe teams: separation review cancelled for {} (recovered, protected or needed by division)",team.name);}
   else if(UniverseTeamReviewReady(t.review_since,day,weak,champion,safe)&&default_teams_ready){std::memcpy(b+save+kTeams+i*kTeamSize,default_teams.data()+7*kTeamSize,kTeamSize);RetireTeam(team,day);UNIVERSE_LOG_INFO("Universe teams: annual separation completed for {} after four-week review; 12-week reunion cooldown",team.name);continue;}
  }
  if(day/336>team_review_year&&eligible){const int score=(t.established?0:1000)+(hostile?500:0)-relation+int(high-low)*4+int(std::min(inactive,336u));if(score>best){best=score;candidate=int(i);}}
 }
 if(day/336>team_review_year){team_review_year=day/336;
  if(candidate>=0){const auto team=ReadTeam(b+save+kTeams+candidate*kTeamSize);tenure[TeamKey(team)].review_since=day;UNIVERSE_LOG_INFO("Universe teams: annual year {} started four-week separation review for {} (weak cohesion/inactivity/conflict)",team_review_year,team.name);}
  else UNIVERSE_LOG_INFO("Universe teams: annual year {} retains teams (cohesion/champions/division protection)",team_review_year);
 }
 SaveAllianceHistory();SaveTenure();
 // Shared-belt shortages are evaluated even if the player never opens rankings.
 const auto people=UniverseRosterPeople(context,b);
 for(unsigned title=0;title<14;++title)if(UniverseTitleTag(title)&&UniverseTitleOwningBrands(title))UniverseEnsureTagTeams(context,b,title,people,false);
}
}
REX_HOOK_RAW(sub_825C3D70){svr2011::ProtectUniverseTeams(ctx,base);}

namespace svr2011 {
namespace {
bool ChampionshipTeamSlot(uint8_t* b,uint32_t root,uint32_t a,uint32_t z,uint32_t& empty){
 empty=kTeamCount;
 if(!root || a>=512 || z>=512 || a==z)return false;
 bool registered=false;
 for(unsigned slot=0;slot<kTeamCount;++slot){
  const auto team=ReadTeam(b+root+kTeams+slot*kTeamSize);
  const bool first=std::find(team.members.begin(),team.members.end(),a)!=team.members.end();
  const bool second=std::find(team.members.begin(),team.members.end(),z)!=team.members.end();
  if(first!=second)return false;
  registered|=first && second;
  if(empty==kTeamCount && team.members.empty() && team.name.empty())empty=slot;
 }
 if(registered)empty=kTeamCount;
 return registered || empty<kTeamCount;
}
}
bool UniverseCanRegisterChampionshipTeam(uint8_t* b,uint32_t a,uint32_t z){
 uint32_t empty;
 return ChampionshipTeamSlot(b,Rd32(b+kSavePtr),a,z,empty);
}
bool UniverseRegisterChampionshipTeam(PPCContext& c,uint8_t* b,uint32_t a,uint32_t z){
 auto name=UniverseTitlePersonName(c,b,a)+" & "+UniverseTitlePersonName(c,b,z);
 for(auto& ch:name)if(static_cast<unsigned char>(ch)<0x20 || static_cast<unsigned char>(ch)>=0x7F)ch=' ';
 if(name.find_first_not_of(" &")==std::string::npos)name="TAG TEAM";
 const auto root=Rd32(b+kSavePtr);
 std::lock_guard lock(team_mutex);
 uint32_t empty;
 if(!ChampionshipTeamSlot(b,root,a,z,empty))return false;
 if(empty==kTeamCount)return true;
 auto* record=b+root+kTeams+empty*kTeamSize;
 UniverseWriteAllianceTeam(record,a,z,name);
 LoadTenure();
 const auto day=Rd32(b+root+kUniverse+23696);
 tenure[TeamKey(ReadTeam(record))]={day,true,100000,0,100000,100000,true,false};
 SaveTenure();
 UNIVERSE_LOG_INFO("Universe teams: registered championship team {} in slot {}",name,empty);
 return true;
}

void UniverseEnsureTagTeams(PPCContext& context,uint8_t* b,uint32_t title,const std::vector<StoryPerson>& people,bool allow_creation){
 std::unique_lock lock(team_mutex,std::try_to_lock);if(!lock.owns_lock())return;
 const auto root=Rd32(b+kSavePtr);if(!root||!UniverseTitleTag(title)||g_file.empty())return;
 const auto day=Rd32(b+root+kUniverse+23696);if(!UniverseTeamEvolutionReady(day))return;
 static std::map<uint32_t,std::pair<uint32_t,int64_t>> checked;
 static bool supplement_loaded=false;
 static std::array<uint32_t,3> supplemented{100000,100000,100000};
 static uint64_t observed_reset=0;
 if(observed_reset!=team_reset_revision){observed_reset=team_reset_revision;checked.clear();supplemented.fill(100000);supplement_loaded=true;}
 const auto stamp=int64_t(SaveTime().time_since_epoch().count());
 // Include current owner mask: assigning a belt is visible without waiting for a save.
 const auto owning=UniverseTitleOwningBrands(title);
 if(!owning)return;
 const auto check_key=title+owning*16;
 if(auto it=checked.find(check_key);it!=checked.end()&&it->second==std::make_pair(day,stamp))return;checked[check_key]={day,stamp};
 LoadTenure();SyncTagBrandTenure(day);
 std::vector<uint32_t> pool;for(const auto& p:people)if(!p.woman&&p.id<512&&UniverseTitleRosterAllows(context,b,p.id,title))pool.push_back(p.id);
 std::sort(pool.begin(),pool.end());pool.erase(std::unique(pool.begin(),pool.end()),pool.end());
 std::vector<UniverseAllianceCandidate> allies;
 for(size_t a=0;a<pool.size();++a)for(size_t z=a+1;z<pool.size();++z){const AlliancePair pair{pool[a],pool[z]};if(UniverseTitleRosterHome(context,b,pair[0])!=UniverseTitleRosterHome(context,b,pair[1]) ||
     !UniverseTitlePairAllows(context,b,pair[0],pair[1],title))continue;
  const int score=TeamRelation(context,b,root,pair[0],pair[1]);const auto age=ObserveAlliance(pair[0],pair[1],score,day);
  if(score>=64&&UniverseTagAffinity(TeamOverall(b,pair[0]),TeamOverall(b,pair[1]),score,age))allies.push_back({pair,day-age,uint32_t(score)});
 }
 SaveAllianceHistory();
 const auto contenders=UniverseRosterTagPairs(context,b,title,people);
 const auto holders=UniverseTitleHolderIds(context,b,title);std::set<uint32_t> unavailable;for(auto id:holders)if(id<512)unavailable.insert(id);
 auto totals=TeamCounts(context,b,root);std::vector<unsigned> free;
 for(unsigned t=0;t<kTeamCount;++t){const auto team=ReadTeam(b+root+kTeams+t*kTeamSize);for(auto id:team.members)unavailable.insert(id);if(team.members.empty() && team.name.empty())free.push_back(t);

 }
 const auto supplement_file=g_file.parent_path()/"team_supplements.cfg";
 if(!supplement_loaded){supplement_loaded=true;std::ifstream in(supplement_file);std::string magic;uint32_t home,month;if(in>>magic && magic=="SVRSUPP1")while(in>>home>>month)if(home<3 && month<4000)supplemented[home]=month;}
 const auto month=day/28;uint32_t sparse_home=3;bool shared_due=false;
 for(unsigned home=0;home<3;++home)if(UniverseSharedTeamDue(owning,home,tag_age_since[title][home],day,totals[home])){sparse_home=home;shared_due=true;break;}
 for(unsigned home=0;home<3 && !shared_due;++home){
  if(supplemented[home]==month || !(owning&(1u<<home)) || totals[home]<1 || totals[home]>2)continue;
  const auto eligible=std::count_if(contenders.begin(),contenders.end(),[&](const auto& pair){
   return UniverseTitleRosterHome(context,b,pair[0])==home;
  });
  if(eligible<2 || UniverseSparseTeamOpportunity(totals[home],true,TeamMonthlyRoll("brand:"+std::to_string(home),day))){
   sparse_home=home;
   break;
  }
 }
 unsigned floor_needed=0;
 if(owning && !(owning&(owning-1))){for(unsigned home=0;home<3;++home)if(owning&(1u<<home)){
  const auto men=uint32_t(std::count_if(pool.begin(),pool.end(),[&](auto id){return UniverseTitleRosterHome(context,b,id)==home;}));
  const auto target=UniverseTagTeamTarget(owning,men);if(totals[home]<target){floor_needed=target-totals[home];sparse_home=home;}
 }}
 const bool floor_shortage=floor_needed>0;
 const bool vacant_shortage=holders[0]>=512 && contenders.size()<2;
 const bool shortage=(allow_creation&&contenders.empty())||vacant_shortage||shared_due||floor_shortage;
 if(!shortage && sparse_home>=3)return;
 LoadTenure();unsigned made=0;const unsigned wanted=floor_shortage?floor_needed:shared_due?1u:vacant_shortage?uint32_t(2-contenders.size()):1u;
 auto candidates=allies;std::erase_if(candidates,[&](const auto& ally){return TeamPairOnCooldown(ally.pair[0],ally.pair[1],day);});if(!shortage||shared_due||floor_shortage)std::erase_if(candidates,[&](const auto& ally){return UniverseTitleRosterHome(context,b,ally.pair[0])!=sparse_home;});
 auto chosen=UniverseSelectTagAlliances(candidates,unavailable,wanted,uint32_t(free.size()),false);
 // Only a sparse brand with a tag belt gets the occasional neutral-pair fallback.
 // The stable monthly draw is not retried into certainty on every menu refresh.
 if(vacant_shortage && sparse_home>=3)for(uint32_t home=0;home<3;++home)if(owning&(1u<<home)){sparse_home=home;break;}
 if(chosen.size()<wanted && sparse_home<3 && !free.empty()){
  for(const auto& pair:chosen)for(auto id:pair.pair)unavailable.insert(id);
  std::vector<uint32_t> available;for(auto id:pool)if(!unavailable.contains(id) && UniverseTitleRosterHome(context,b,id)==sparse_home)available.push_back(id);
  struct Fit {uint32_t a,z;int score;};std::vector<Fit> fits;
  for(size_t a=0;a<available.size();++a)for(size_t z=a+1;z<available.size();++z){const auto first=available[a],second=available[z];if(TeamPairOnCooldown(first,second,day))continue;
   const auto relation=TeamRelation(context,b,root,first,second);if(relation>=64 && !floor_shortage)continue; // mature alliances remain the preferred path
   const int score=UniverseNeutralTagScore(TeamOverall(b,first),TeamOverall(b,second),TeamStyleGap(b,first,second),relation,shared_due||floor_shortage);
   if(score>=0)fits.push_back({first,second,score});
  }
  std::stable_sort(fits.begin(),fits.end(),[](const auto& a,const auto& z){return a.score>z.score;});
  for(const auto& fit:fits){if(chosen.size()>=wanted||chosen.size()>=free.size())break;if(unavailable.contains(fit.a)||unavailable.contains(fit.z))continue;chosen.push_back({{fit.a,fit.z},day,0});unavailable.insert(fit.a);unavailable.insert(fit.z);}

 }

 for(const auto& ally:chosen){const auto a=ally.pair[0],z=ally.pair[1];
  const auto slot=free.front();free.erase(free.begin());auto* record=b+root+kTeams+slot*kTeamSize;
  auto name=UniverseTitlePersonName(context,b,a)+" & "+UniverseTitlePersonName(context,b,z);if(name.size()>47)name.resize(47);UniverseWriteAllianceTeam(record,a,z,name);
  const auto team=ReadTeam(record);tenure[TeamKey(team)]={day,false};unavailable.insert(a);unavailable.insert(z);++made;
  if(sparse_home<3 && UniverseTitleRosterHome(context,b,a)==sparse_home)supplemented[sparse_home]=month;
  UNIVERSE_LOG_INFO("Universe teams: created title contender {} from {} (observed since day {}, strength {})",name,ally.score?"mature alliance":shared_due?"overdue shared-belt brand":"compatible sparse-brand pairing",ally.since,ally.score);
 }
 if(made){SaveTenure();std::error_code ec;auto tmp=supplement_file;tmp+=".tmp";std::ofstream out(tmp);out<<"SVRSUPP1\n";for(unsigned home=0;home<3;++home)if(supplemented[home]<4000)out<<home<<' '<<supplemented[home]<<'\n';out.close();if(out)std::filesystem::rename(tmp,supplement_file,ec);if(shared_due){checked.erase(check_key);UniverseEnsureTagTeams(context,b,title,people,false);}}
}
}


REX_EXTERN(sub_825A66F8);
namespace svr2011 {
std::vector<uint8_t> native_relationship_defaults;
void UniverseRestoreDefaultRelationships(PPCContext& context,uint8_t* b){
 if(native_relationship_defaults.empty() || !g_memory){REXLOG_WARN("Universe reset: default relationship loader has not run");return;}
 const auto input=g_memory->SystemHeapAlloc(uint32_t(native_relationship_defaults.size()));
 if(!input)return;
 std::memcpy(b+input,native_relationship_defaults.data(),native_relationship_defaults.size());
 auto restore=context;restore.r3.u64=input;restore.r4.u64=native_relationship_defaults.size();
 sub_825A66F8(restore,b);
 g_memory->SystemHeapFree(input);
 UNIVERSE_LOG_INFO("Universe reset: reapplied native alliances and enemies");
}
}
REX_EXTERN(__imp__sub_825A66F8);
REX_HOOK_RAW(sub_825A66F8){
 const auto input=ctx.r3.u32,size=ctx.r4.u32;
 if(svr2011::native_relationship_defaults.empty() && input && size && size<=1024*1024)
   svr2011::native_relationship_defaults.assign(base+input,base+input+size);
 __imp__sub_825A66F8(ctx,base);
}
