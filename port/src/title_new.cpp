// WWE SmackDown vs. Raw 2011 - new titles (title_new.h).

#include "title_new.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <atomic>
#include <map>
#include <mutex>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>

#include "extra_universe.h"
#include "generated/default/svr2011_init.h"
#include "mystery_opponent.h"
#include "no_mods.h"
#include "p2p.h"
#include "superstar_mods.h"
#include "text_guard.h"
#include "title_rows_core.h"
#include "universe_ids.h"
#include "../modmaker/svrfmt/pac.h"
#include "../modmaker/svrfmt/texture.h"
#include "../modmaker/svrfmt/belt_copy.h"

namespace fs = std::filesystem;

REX_EXTERN(__imp__sub_828C22E0);
REX_EXTERN(__imp__sub_828BD488);
REX_EXTERN(__imp__sub_828BD4A8);
REX_EXTERN(__imp__sub_828BD508);
REX_EXTERN(__imp__sub_828BD530);
REX_EXTERN(__imp__sub_828BD548);
REX_EXTERN(__imp__sub_828BD5B8);
REX_EXTERN(__imp__sub_828BD6C8);
REX_EXTERN(__imp__sub_828BDB38);
REX_EXTERN(__imp__sub_8243B0A8);
REX_EXTERN(__imp__sub_82588698);
REX_EXTERN(__imp__sub_8244C9B0);
REX_EXTERN(__imp__sub_82732D68);
REX_EXTERN(__imp__sub_8244CF50);
REX_EXTERN(__imp__sub_82735910);

namespace {

constexpr int kStockTitles = 14;   // the game's table: 0x82EDEB50, 14 rows x 16 B
constexpr int kFirstNew = 32;      // (not 14 up: Universe's lists use 14 for "no title", sub_825C9F98, sub_825AA2C8)
constexpr int kMaxNew = 32;        // (title indices travel as signed bytes elsewhere: well under 127)
constexpr uint32_t kNoHolder = 0x200;
constexpr uint32_t kTable = 0x82EDEB50;
// The render ids of new titles' pictures (title_new.h TitleArtAlias): new title n (0 up) is 10001 + n. The one place
// this range is named.
constexpr uint32_t kTitleRenderFirst = 10001;

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

struct NewTitle {
  std::string folder, name, champion;
  bool tag = false;
  int belt_of = 4;  // the game's title whose belt model it carries (belt=<key>; a tag title: the WWE tag title's)
  // its own belt (title_port --new --belt-from: another game's belt as new evtobj.pac SOBJ entries in band
  // belt_band = 7-9, added by its pack.txt; belt_ids= lists them): the game's entry for belt_of moved to the band -
  // thousand and last two digits kept - when the port has it, else belt_of's own entry
  std::set<uint32_t> own_ids;
  int belt_band = 0;
  int brand = -1;   // Universe: 0 RAW, 1 SmackDown, 7 both (brand=raw / smackdown / both); -1 not in Universe
  int like = 4;     // the game's title whose rank class it counts in (like=<key>)
  uint32_t holder[2] = {kNoHolder, kNoHolder};
  // holder 1, 2, contender as titles.txt had them when that superstar mod is off or deleted this run (title_rows_core.h):
  // written back while the place is still empty; a new champion clears it. in_file: titles.txt has its row.
  std::string away[3];
  bool in_file = false;
  uint32_t guest_name = 0, guest_short = 0, guest_champion = 0;  // (in capitals, as the game's lists write titles)
  // its picture (picture.dds): in titlepics.pac as TTLA/<n>; picture_alias is that name as the game asks it, 0: none
  fs::path picture;
  uint32_t picture_alias = 0;
  std::string first_holder;  // champion_id= (an id, or m:<superstar mod folder>; "a,b" a tag title): its holder while it has none
  float aspect = 1.0f;  // its shape, width / height (picture_aspect=w:h; the 256 x 256 holds it stretched): 1 without
};
std::vector<NewTitle> g_new;
bool HolderAway(const NewTitle& t) { return !t.away[0].empty() || !t.away[1].empty(); }
uint8_t* g_base_for_sites = nullptr;  // (guest memory, for the mid-function sites)
bool g_loaded_seen = false;  // (NewTitlesLoaded has run this session)
bool g_pick_holders = false;  // (after a save load: Universe titles with no holder get one the first time Universe asks)
// the #card rows of Saves\titles.txt as read (card, new title's index): put on again each time Universe is asked, as
// the game may read its save after they were first put on (a plain start: see NewTitlesCatchUp)
// ok: -1 not judged yet (the save not in memory), 0 left off for good (its title's holder or someone on the card is a
// superstar mod away: title_rows_core.h CardRowApplies; or the card isn't the one the row was saved for any more),
// 1 put on - again only while the card is still that card (sig: title_rows_core.h CardSig, taken when judged).
// hash: the card as it went into the save (title_rows_core.h CardHash, kept in titles.txt): the row goes on only when the
// card in memory has it, whenever it is asked; a row from before hashes takes the card's when first judged.
struct FileCard {
  uint32_t card = 0;
  uint8_t title = 0;
  int ok = -1;
  std::string hash;
};
bool g_cards_in = false;  // (the save's cards are in memory: the load hook, or Universe booking from them)
std::vector<FileCard> g_file_cards;
struct CardRow {
  uint32_t card = 0;
  std::string folder, hash;
};
std::vector<CardRow> g_card_rows;  // the saved cards on a new title: card, the mod's folder, the card's hash
std::vector<std::pair<uint32_t, uint8_t>> g_cards_live;     // while the game builds its save: address, title
constexpr uint32_t kCards = 66;  // Universe's cards: save + 0x364B4 + 14942, 88 B each, +1 the title, +2 people, +4 bit 0 a title match
uint32_t CardAddress(const uint8_t* base, uint32_t k) {
  const uint8_t* p = base + 0x82E407B4;
  const uint32_t save = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  return save ? save + 0x364B4 + 14942 + k * 88 : 0;
}
void CardTitle(uint8_t* base, uint32_t k, uint8_t title) {
  const uint32_t a = k < kCards ? CardAddress(base, k) : 0;
  if (a && base[a + 1] == 255 && !(base[a + 4] & 1)) base[a + 1] = title, base[a + 4] |= 1;
}
uint32_t g_contenders = 0;  // guest: each new title's Universe row, 4 B
struct NewTitle;
NewTitle* Row(int64_t index);
bool HolderAway(const NewTitle& t);
// A card (guest address) with a superstar mod away on it, or a stand-in for one (universe_ids.cpp, by the save's own
// ids). A card outside the save's card list: false.
bool CardHasAway(uint8_t* base, uint32_t c, std::vector<uint8_t>* sig = nullptr) {
  const uint32_t save = Be32(base + 0x82E407B4);
  return save && c >= save && svr2011::UniverseCardHasAwayMod(base, c - save, sig);
}
// A #card row put on its card, once it is judged (title_rows_core.h).
void FileCardOn(uint8_t* base, FileCard& f) {
  if (f.ok == 0) return;
  const uint32_t a = f.card < kCards ? CardAddress(base, f.card) : 0;
  if (!a) return;  // (no save in memory yet: again on Universe's next ask)
  std::vector<uint8_t> sig;
  const bool someone = CardHasAway(base, a, &sig);
  const std::string now = svr2011::title_rows::CardHash(sig);
  using svr2011::title_rows::RowStep;
  switch (svr2011::title_rows::CardRowStep(f.ok, !f.hash.empty(), now == f.hash, g_cards_in)) {
    case RowStep::kWait:
      return;  // (not that card yet: the save may still come in)
    case RowStep::kDrop:
      f.ok = 0;
      REXLOG_INFO("[svr2011] new titles: card {}'s row for title {} dropped - {}", f.card, f.title,
                  f.hash != now ? "the card isn't the one it was saved for (played, booked again or another save)" : "");
      return;
    case RowStep::kJudge: {
      if (f.hash.empty()) f.hash = now;  // (a row from before hashes: this card is its card)
      const NewTitle* t = Row(f.title);
      const bool holder_away = t && HolderAway(*t);
      f.ok = svr2011::title_rows::CardRowApplies(holder_away, someone) ? 1 : 0;
      if (!f.ok) {
        REXLOG_INFO("[svr2011] new titles: card {} plays as an ordinary match this run, not for title {} - {}", f.card,
                    f.title, holder_away ? "the title's holder is a superstar mod not here" : "someone on it is a superstar mod not here");
        return;
      }
      break;
    }
    case RowStep::kKeep:
      break;
  }
  CardTitle(base, f.card, f.title);
}
// A new title's brand in Universe: a custom show's belt (Extra Universe's CREATE BELT, extra_titles.txt) goes by the
// show's base brand, 0 RAW / 1 SmackDown; else brand= (0, 1, 7 both, -1 not in Universe).
int UniverseBrand(size_t n) {
  const int show = svr2011::ExtraUniverseNewTitleShowBrand(kFirstNew + int(n));
  return show >= 0 ? show : g_new[n].brand;
}
// Its defences: a show's belt on its show's nights only.
bool DefendsToday(size_t n) {
  return svr2011::ExtraUniverseNewTitleShowBrand(kFirstNew + int(n)) < 0 || svr2011::ExtraUniverseNewTitleOnToday(kFirstNew + int(n));
}
size_t IndexIn(const NewTitle* t) { return size_t(t - g_new.data()); }
rex::memory::Memory* g_memory = nullptr;
struct LendTable {
  std::map<uint32_t, uint32_t> alias;  // lender SOBJ id -> guest name "/SOBJ/<own id>"
  std::map<size_t, int> lender;        // new title index -> its lender (stock title); -1: none (the game's belt)
};
std::atomic<const LendTable*> g_lend{nullptr};  // (null: off - menus, online)
std::mutex g_lend_mutex;                        // (writers)
bool g_lend_pending = false;                    // (a match loads: choose at the first getter call)
std::set<int> g_lend_seen_real;                 // (lenders whose real title a getter was asked for in this match)
// Scenes are counted, not told apart by address (a scene's heap block is used again by the next): g_scene_serial goes
// up each time a scene's loader sub_827713D8 starts its state 0 (a scene at state 0 again only after another state).
// The belt getters of a scene run as it is set up - before its state 0, or from inside it (sub_827712E0) - so a getter
// call is stamped with the serial current then. A lender's real title asked for: when its own title was asked for under
// the same stamp (both in one scene), its aliases go once a scene after that one starts loading; else at once.
uint32_t g_scene_serial = 0, g_last_scene = 0, g_last_scene_state = ~0u;
std::set<uint32_t> g_lend_drop;   // (lender SOBJ ids to drop)
uint32_t g_lend_drop_serial = 0;  // (the stamp when they were marked: dropped at the 2nd state 0 after it)
uint32_t g_asked_serial = ~0u;    // (the stamp of g_asked_own)
std::set<size_t> g_asked_own;
std::map<uint32_t, uint32_t> g_own_names;       // own SOBJ id -> its guest name (made once)
void LendPublish(const LendTable& t) { g_lend.store(new LendTable(t)); }  // (the old ones are left: a few small tables a run)

std::string Value(const std::string& text, const char* key) {
  const std::string k = std::string(key) + "=";
  std::istringstream in(text);
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (l.rfind(k, 0) == 0) return l.substr(k.size());
  }
  return {};
}

NewTitle* Row(int64_t index) {
  const int64_t k = index - kFirstNew;
  return k >= 0 && k < int64_t(g_new.size()) ? &g_new[size_t(k)] : nullptr;
}

fs::path HoldersFile() {
  const fs::path dir = svr2011::SuperstarModsSavesDir();
  return dir.empty() ? fs::path() : dir / "titles.txt";
}

// A holder as the file has it: a superstar mod by its folder (its id can change), else the id (title_rows_core.h).
static_assert(svr2011::title_rows::kNone == kNoHolder);
const svr2011::title_rows::IdOf kIdOf = [](const std::string& f) { return svr2011::SuperstarModIdOf(f); };
const svr2011::title_rows::FolderOf kFolderOf = [](uint32_t id) { return svr2011::SuperstarModFolder(id); };

void TestCheck(PPCContext& ctx, uint8_t* base);

}  // namespace

namespace svr2011 {

int NewTitleCount() { return int(g_new.size()); }

namespace {
std::mutex g_info_mutex;  // (NewTitles / NewTitleSetHolders: one copy whole)
// Universe's rank class of a game title (sub_825B74D0's switch): 0 world, 1 tag, 2 mid-card, 3 women, 4 none.
int StockClass(int title) {
  switch (title) {
    case 0: case 1: return 0;
    case 12: return 1;
    case 4: case 5: case 9: return 2;
    case 7: case 11: return 3;
    default: return 4;
  }
}
}  // namespace
std::vector<NewTitleInfo> NewTitles() {
  std::lock_guard lock(g_info_mutex);
  std::vector<NewTitleInfo> out;
  for (size_t k = 0; k < g_new.size(); ++k) {
    const NewTitle& t = g_new[k];
    NewTitleInfo i;
    i.index = kFirstNew + int(k);
    i.folder = t.folder, i.name = t.name, i.tag = t.tag, i.cls = StockClass(t.like), i.brand = t.brand;
    if (t.guest_name && g_base_for_sites) i.shown = reinterpret_cast<const char*>(g_base_for_sites + t.guest_name);
    i.holder[0] = t.holder[0], i.holder[1] = t.holder[1];
    out.push_back(std::move(i));
  }
  return out;
}
int NewTitleBeltOf(int index) {
  const NewTitle* t = Row(index);
  return t ? t->belt_of : -1;
}
uint32_t NewTitleOwnBelt(int index, uint32_t stock) {
  const NewTitle* t = Row(index);
  const uint32_t own = t && t->belt_band ? svrfmt::BeltIdInBand(stock, t->belt_band) : 0;
  return own && t->own_ids.count(own) ? own : 0;
}

int NewTitleIndexOf(const std::string& folder) {
  std::lock_guard lock(g_info_mutex);
  for (size_t k = 0; k < g_new.size(); ++k)
    if (g_new[k].folder == folder) return kFirstNew + int(k);
  return -1;
}
void NewTitleSetHolders(int index, uint32_t a, uint32_t b) {
  std::lock_guard lock(g_info_mutex);
  const int k = index - kFirstNew;
  if (k < 0 || k >= int(g_new.size())) return;
  NewTitle& t = g_new[size_t(k)];
  t.holder[0] = a, t.holder[1] = t.tag ? b : kNoHolder;
  t.away[0].clear(), t.away[1].clear();
  REXLOG_INFO("[svr2011] new titles: {} holders set to {} {} (Extra Universe)", t.folder, t.holder[0], t.holder[1]);
}

// The new titles' pictures as one overlay pac (Mods\SuperstarOverlay\titlepics.pac, group TTLA, entry <n> for new
// title n), mounted with the superstar overlay; rebuilt when a picture changed. A picture that isn't a 256 x 256 DDS
// is left out (the title then shows no art). Entries are BPE-packed as the game's renders are: the render loader's
// buffer is sized for that.
void BuildTitlePictures(rex::memory::Memory* memory) {
  std::error_code ec;
  const fs::path game = rex::filesystem::GetExecutableFolder(), out = game / "Mods" / "SuperstarOverlay" / "titlepics.pac";
  std::string stamp;
  std::vector<size_t> with;
  for (size_t k = 0; k < g_new.size(); ++k) {
    const NewTitle& t = g_new[k];
    if (t.picture.empty()) continue;
    svrfmt::Bytes d;
    svrfmt::DdsInfo info;
    // (DXT5, as the game's renders, and all of its top level there: a cut-off file is left out, not shown half)
    if (!svrfmt::ReadFile(t.picture.string(), d) || !svrfmt::DdsInfoOf(d, info) || info.w != 256 || info.h != 256 ||
        info.format != svrfmt::DxtFormat::kDxt5 || d.size() < 128 + 256 * 256) {
      REXLOG_WARN("[svr2011] new titles: {}: {} isn't a whole 256 x 256 DXT5 DDS - no picture", t.folder, t.picture.filename().string());
      continue;
    }
    with.push_back(k);
    stamp += std::to_string(k) + "|" + t.folder + "|" + std::to_string((unsigned long long)fs::file_size(t.picture, ec)) + "|" +
             std::to_string((long long)fs::last_write_time(t.picture, ec).time_since_epoch().count()) + "\n";
  }
  if (with.empty()) return;
  std::string old;
  if (FILE* f = std::fopen((out.string() + ".src").c_str(), "rb")) {
    char b[4096];
    for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) old.append(b, n);
    std::fclose(f);
  }
  if (old != stamp || !fs::exists(out, ec)) {
    svrfmt::Epac e;
    {  // (the header of the game's own render pac: its first 0x800 bytes)
      std::ifstream h(game / "pac" / "DLC_HD.pac", std::ios::binary);
      e.header.resize(0x800);
      if (!h.read(reinterpret_cast<char*>(e.header.data()), 0x800)) {
        REXLOG_WARN("[svr2011] new titles: pac\\DLC_HD.pac unreadable - no pictures");
        return;
      }
    }
    svrfmt::EpacGroup g;
    g.type = "TTLA";
    for (size_t k : with) {
      svrfmt::Bytes d;
      svrfmt::ReadFile(g_new[k].picture.string(), d);
      svrfmt::EpacEntry en;
      en.name = fmt::format("{:04}", k);
      en.data = svrfmt::BpeEncode(d);
      g.entries.push_back(std::move(en));
    }
    e.groups.push_back(std::move(g));
    svrfmt::Bytes o = svrfmt::EpacWrite(e);
    const uint32_t toc = 12 + 12 * uint32_t(with.size());  // (header +4: the directory's size)
    o[4] = uint8_t(toc), o[5] = uint8_t(toc >> 8), o[6] = uint8_t(toc >> 16), o[7] = uint8_t(toc >> 24);
    fs::create_directories(out.parent_path(), ec);
    if (!svrfmt::WriteFile(out.string(), o)) {
      REXLOG_WARN("[svr2011] new titles: can't write {} - no pictures", out.string());
      return;
    }
    if (FILE* f = std::fopen((out.string() + ".src").c_str(), "wb")) {
      std::fwrite(stamp.data(), 1, stamp.size(), f);
      std::fclose(f);
    }
  }
  for (size_t k : with) {
    const std::string name = fmt::format("/TTLA/{:04}", k);
    const uint32_t at = memory ? memory->SystemHeapAlloc(uint32_t(name.size() + 1)) : 0;
    if (!at) continue;
    std::memcpy(memory->TranslateVirtual<char*>(at), name.c_str(), name.size() + 1);
    g_new[k].picture_alias = at;
    REXLOG_INFO("[svr2011] new titles: {} picture as render {} ({})", g_new[k].folder, kTitleRenderFirst + k, name);
  }
  AddOverlayMount("titlepics.pac");
}

uint32_t BeltLendAlias(const char* name) {
  const LendTable* lt = g_lend.load();
  if (!lt || lt->alias.empty() || !name) return 0;
  if (*name == '/') ++name;
  if (std::strncmp(name, "SOBJ/", 5) != 0 || strnlen(name, 16) != 9) return 0;
  const uint32_t id = uint32_t(std::strtoul(name + 5, nullptr, 10));
  const auto it = lt->alias.find(id);
  return it == lt->alias.end() ? 0 : it->second;
}

void BeltLendNewMatch() {
  std::lock_guard lock(g_lend_mutex);
  g_lend.store(nullptr);
  g_lend_drop.clear();
  g_asked_own.clear(), g_asked_serial = ~0u;
  g_lend_pending = !P2POnlineMode();  // (own belts on: kOwnBelts - their getters only ever ask with own ids loaded)
}

void BeltLendOff() {
  std::lock_guard lock(g_lend_mutex);
  if (g_lend.load()) REXLOG_INFO("[svr2011] belt lend: the match is over - the lenders' belts are theirs again");
  g_lend.store(nullptr);
  g_lend_pending = false;
}

uint32_t TitleArtAlias(const char* name) {
  if (g_new.empty() || !name) return 0;
  if (*name == '/') ++name;
  if (std::strncmp(name, "SSF", 3) != 0 || name[3] < 'A' || name[3] > 'C' || name[4] != '/' || strnlen(name, 16) != 10) return 0;
  unsigned v = 0;
  if (std::sscanf(name + 5, "%5u", &v) != 1 || v < kTitleRenderFirst || v - kTitleRenderFirst >= g_new.size()) return 0;
  return g_new[v - kTitleRenderFirst].picture_alias;
}

namespace {
// Own belts (a band copy of a belt under new SOBJ ids) are left out in 2.3.0: in entrances and other scenes a copy
// hangs flat - the scenes treat a belt by its id (docs/OWN_BELT_STRAP.md, branch belt-strap). A new title shows the
// game's belt it names (belt=); its belt files and belt_band= / belt_ids= lines are left as they are, so an own belt
// made now can come alive in a later version.
constexpr bool kOwnBelts = true;  // (own belts on a borrowed id: BeltLend below; false leaves them out, as 2.3.0 was first)
std::map<std::string, int> g_belt_bands;  // folder -> band given (0: none)
bool g_belt_bands_done = false;
std::string ReadAll(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), {});
}
}  // namespace

std::set<std::string> PrepareTitleBelts(const fs::path& game) {
  std::set<std::string> moved;
  g_belt_bands_done = true;
  g_belt_bands.clear();
  if (NoMods() || std::getenv("SVR2011_TEST_NEW_TITLES_OFF")) return moved;  // (test aid: new titles off, as InstallNewTitles)
  std::error_code ec;
  const fs::path dir = game / "Mods" / "Titles", cache = game / "Mods" / "SuperstarOverlay" / "titlebelts";
  struct Own {
    std::string folder;
    fs::path path;
    int band = 0;
    std::vector<uint32_t> ids;
  };
  std::vector<Own> owns;
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_directory(ec) && e.path().filename().string()[0] != '.' && !fs::exists(e.path() / "disabled", ec) &&
        fs::exists(e.path() / "manifest.txt", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  for (const fs::path& f : folders) {
    const std::string man = ReadAll(f / "manifest.txt");
    if (Value(man, "type") != "title" || Value(man, "new") != "1") continue;
    Own o;
    o.folder = f.filename().string(), o.path = f, o.band = std::atoi(Value(man, "belt_band").c_str());
    std::istringstream ids(Value(man, "belt_ids"));
    for (std::string v; std::getline(ids, v, ',');) {
      const uint32_t id = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      if (id >= 1000 && id < 10000 && int(id / 100 % 10) == o.band) o.ids.push_back(id);
    }
    if (o.band >= 7 && o.band <= 9 && !o.ids.empty()) owns.push_back(std::move(o));
  }
  if (!kOwnBelts) {  // (their pack.txt left out of the move packs: the copies are never added; the cache emptied)
    for (const Own& o : owns) {
      moved.insert(o.folder);
      REXLOG_INFO("[svr2011] new titles: {}: its own belt isn't used in this version - it shows the game's belt (its files "
                  "are kept)", o.folder);
    }
    fs::remove_all(cache, ec);
    return moved;
  }
  // the bands of the last start, kept while they're free
  std::map<std::string, int> before;
  {
    std::istringstream in(ReadAll(cache / "bands.txt"));
    for (std::string l; std::getline(in, l);) {
      const size_t t = l.find('\t');
      if (t != std::string::npos) before[l.substr(0, t)] = std::atoi(l.c_str() + t + 1);
    }
  }
  bool taken[10] = {};
  for (const Own& o : owns)
    if (const auto b = before.find(o.folder); b != before.end() && b->second >= 7 && b->second <= 9 && !taken[b->second])
      taken[b->second] = true, g_belt_bands[o.folder] = b->second;
  for (const Own& o : owns) {
    if (g_belt_bands.count(o.folder)) continue;
    int band = !taken[o.band] ? o.band : 0;
    for (int k = 7; k <= 9 && !band; ++k)
      if (!taken[k]) band = k;
    if (band) taken[band] = true;
    g_belt_bands[o.folder] = band;
    if (!band)
      REXLOG_WARN("[svr2011] new titles: {}: Three titles with their own belt fit; this one shows the game's belt.", o.folder);
  }
  // the moved ones: a copy in the cache, made again only when the mod's files changed
  for (const Own& o : owns) {
    const int band = g_belt_bands[o.folder];
    if (!band || band == o.band) {
      fs::remove_all(cache / o.folder, ec);
      continue;
    }
    std::map<uint32_t, svrfmt::Bytes> blobs;
    std::string stamp = "band " + std::to_string(band) + "\n";
    {
      std::istringstream in(ReadAll(o.path / "pack.txt"));
      for (std::string l; std::getline(in, l);) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        std::istringstream w(l);
        std::string kw, pac, group, file;
        uint32_t id = 0;
        if (!(w >> kw >> pac >> group >> id >> file) || kw != "pacentry" || group != "SOBJ") continue;
        if (std::find(o.ids.begin(), o.ids.end(), id) == o.ids.end() || file.find("..") != std::string::npos) continue;
        svrfmt::Bytes d;
        if (!svrfmt::ReadFile((o.path / file).string(), d)) continue;
        stamp += file + "|" + std::to_string(d.size()) + "|" +
                 std::to_string((long long)fs::last_write_time(o.path / file, ec).time_since_epoch().count()) + "\n";
        blobs[id] = std::move(d);
      }
    }
    if (blobs.empty()) {
      g_belt_bands[o.folder] = 0;
      continue;
    }
    const fs::path out = cache / o.folder;
    if (ReadAll(out / "stamp.txt") != stamp || !fs::exists(out / "pack.txt", ec)) {
      fs::remove_all(out, ec);
      fs::create_directories(out / "belt", ec);
      const auto rename = svrfmt::BeltRenames(blobs, band);
      std::string pack;
      bool ok = true;
      for (const auto& [id, blob] : blobs) {
        svrfmt::Bytes copy;
        const auto none = [](const svrfmt::Image&, int, int, svrfmt::DxtFormat) { return svrfmt::Bytes(); };
        const uint32_t to = svrfmt::BeltIdInBand(id, band);
        ok = ok && svrfmt::BeltEntryCopy(blob, rename, {}, none, copy) &&
             svrfmt::WriteFile((out / "belt" / (std::to_string(to) + ".bin")).string(), copy);
        pack += "pacentry evt\\evtobj.pac SOBJ " + std::to_string(to) + " belt/" + std::to_string(to) + ".bin\n";
      }
      ok = ok && svrfmt::WriteFile((out / "pack.txt").string(), svrfmt::Bytes(pack.begin(), pack.end())) &&
           svrfmt::WriteFile((out / "stamp.txt").string(), svrfmt::Bytes(stamp.begin(), stamp.end()));
      if (!ok) {
        REXLOG_WARN("[svr2011] new titles: {}: its belt couldn't be moved to band {} - it shows the game's belt", o.folder, band);
        fs::remove_all(out, ec);
        g_belt_bands[o.folder] = 0;
        continue;
      }
      REXLOG_INFO("[svr2011] new titles: {}: its own belt moved from band {} to band {} ({} entries)", o.folder, o.band, band, blobs.size());
    }
    moved.insert(o.folder);
  }
  // (the copies of titles gone or back on their own band: away)
  for (const auto& e : fs::directory_iterator(cache, ec))
    if (e.is_directory(ec) && !moved.count(e.path().filename().string())) fs::remove_all(e.path(), ec);
  std::string index;
  for (const auto& [folder, band] : g_belt_bands)
    if (band) index += folder + "\t" + std::to_string(band) + "\n";
  fs::create_directories(cache, ec);
  svrfmt::WriteFile((cache / "bands.txt").string(), svrfmt::Bytes(index.begin(), index.end()));
  return moved;
}

int TitleBeltBand(const std::string& folder) {
  if (!g_belt_bands_done) PrepareTitleBelts(rex::filesystem::GetExecutableFolder());
  const auto b = g_belt_bands.find(folder);
  return b == g_belt_bands.end() ? 0 : b->second;
}

void InstallNewTitles(rex::memory::Memory* memory) {
  g_memory = memory;
  if (NoMods()) return;
  const fs::path dir = rex::filesystem::GetExecutableFolder() / "Mods" / "Titles";
  std::error_code ec;
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_directory(ec) && e.path().filename().string()[0] != '.' && !fs::exists(e.path() / "disabled", ec) &&
        fs::exists(e.path() / "manifest.txt", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());  // (by folder name: a title's index is only for this run)
  for (const fs::path& f : folders) {
    std::ifstream in(f / "manifest.txt", std::ios::binary);
    const std::string man((std::istreambuf_iterator<char>(in)), {});
    if (Value(man, "type") != "title" || Value(man, "new") != "1") continue;
    if (std::getenv("SVR2011_TEST_NEW_TITLES_OFF")) {  // (test aid: a run as the game was before new titles)
      REXLOG_WARN("[svr2011] new titles: {} left out - SVR2011_TEST_NEW_TITLES_OFF", f.filename().string());
      continue;
    }
    if (int(g_new.size()) >= kMaxNew) {
      REXLOG_WARN("[svr2011] new titles: {} left out ({} is the limit)", f.filename().string(), kMaxNew);
      continue;
    }
    NewTitle t;
    t.folder = f.filename().string();
    t.name = CleanUtf8(Value(man, "name"), 120);
    t.champion = CleanUtf8(Value(man, "champion"), 120);
    t.tag = Value(man, "kind") == "tag";
    t.first_holder = Value(man, "champion_id");
    if (t.tag) t.belt_of = 2;
    {
      static const char* const kKeys[kStockTitles] = {"WWE", "WHC", "WWE_TAG", "WORLD_TAG", "IC", "US", "CRUISER", "WOMENS", "HARDCORE", "ECW", "WCW", "DIVAS", "UNIFIED_TAG", "MILLION"};
      std::string key = Value(man, "belt");
      for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
      for (int k = 0; k < kStockTitles; ++k)
        if (key == kKeys[k]) t.belt_of = k;
      if (t.tag) t.like = 12;
      key = Value(man, "like");
      for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
      for (int k = 0; k < kStockTitles; ++k)
        if (key == kKeys[k]) t.like = k;
      const std::string brand = Value(man, "brand");
      t.brand = brand == "raw" ? 0 : brand == "smackdown" ? 1 : brand == "both" ? 7 : -1;
    }
    // (bands 7-9 only: the game's placeholder ids - sub_82754A18's lists - reach into the 2300s, 2500s and 2600s)
    if (const int own = std::atoi(Value(man, "belt_band").c_str()); kOwnBelts && own >= 7 && own <= 9) {
      const int band = TitleBeltBand(t.folder);  // (the band given at start: PrepareTitleBelts - its own, or one it was moved to)
      if (!band) {
        REXLOG_WARN("[svr2011] new titles: {}: no band free for its own belt - it carries the {} belt", t.folder, t.belt_of);
      } else {
        std::string said;
        std::istringstream ids(Value(man, "belt_ids"));
        for (std::string v; std::getline(ids, v, ',');) {
          const uint32_t id = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
          if (id >= 1000 && id < 10000 && int(id / 100 % 10) == own) {  // (only ids of its band: never another belt's)
            const uint32_t at = svrfmt::BeltIdInBand(id, band);
            t.own_ids.insert(at), said += (said.empty() ? "" : " / ") + std::to_string(at);
          }
        }
        if (!t.own_ids.empty()) t.belt_band = band;
        REXLOG_INFO("[svr2011] new titles: {}: its own belt, SOBJ {}{}", t.folder, said.empty() ? "none" : said,
                    band != own ? fmt::format(" (moved from band {})", own) : std::string());
      }
    }
    if (t.name.empty()) {
      REXLOG_WARN("[svr2011] new titles: {} has no name - left out", t.folder);
      continue;
    }
    REXLOG_INFO("[svr2011] new titles: {} = title {} \"{}\"{}", t.folder, kFirstNew + int(g_new.size()), t.name, t.tag ? " (tag)" : "");
    const auto guest = [&](const std::string& text) {
      std::string u = text;
      for (char& c : u) c = char(std::toupper(static_cast<unsigned char>(c)));
      const uint32_t at = memory ? memory->SystemHeapAlloc(uint32_t(u.size() + 1)) : 0;
      if (at) std::memcpy(memory->TranslateVirtual<char*>(at), u.c_str(), u.size() + 1);
      return at;
    };
    if (t.champion.empty()) {  // (as a replaced title's: the name less its "ship", else the name and "Champion")
      std::string up = t.name;
      for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
      t.champion = up.size() > 4 && up.compare(up.size() - 4, 4, "SHIP") == 0 ? t.name.substr(0, t.name.size() - 4) : t.name + " Champion";
    }
    // (the entrance's banner: the game adds " CHAMPION" to this one: short=, else the holder's form less that word)
    std::string short_name = CleanUtf8(Value(man, "short"), 120);
    if (short_name.empty()) {
      short_name = t.champion;
      std::string up = short_name;
      for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
      const std::string word = "CHAMPION";
      if (up.size() >= word.size() && up.compare(up.size() - word.size(), word.size(), word) == 0)
        short_name.resize(short_name.size() - word.size());
      while (!short_name.empty() && short_name.back() == ' ') short_name.pop_back();
      if (short_name.empty()) short_name = t.name;
    }
    t.guest_name = guest(t.name), t.guest_short = guest(short_name), t.guest_champion = guest(t.champion);
    {
      std::string pic = Value(man, "picture");
      if (pic.empty()) pic = "picture.dds";
      if (pic.find("..") == std::string::npos && fs::exists(f / pic, ec)) t.picture = f / pic;
      float w = 0, h = 0;
      if (std::sscanf(Value(man, "picture_aspect").c_str(), "%f:%f", &w, &h) == 2 && w > 0 && h > 0 && w / h >= 0.1f && w / h <= 10.0f)
        t.aspect = w / h;
    }
    g_new.push_back(std::move(t));
  }
  BuildTitlePictures(memory);
}

void NewTitlesLoaded(uint8_t* base, bool cards_in) {
  g_file_cards.clear();  // (another save in the session: its rows only, before any early return)
  g_cards_in = cards_in;
  g_loaded_seen = true;
  g_pick_holders = true;
  g_base_for_sites = base;
  for (NewTitle& t : g_new) {
    t.holder[0] = t.holder[1] = kNoHolder;
    for (std::string& w : t.away) w.clear();
    t.in_file = false;
  }
  if (g_memory && !g_contenders && !g_new.empty()) g_contenders = g_memory->SystemHeapAlloc(uint32_t(g_new.size()) * 4);
  if (g_memory && g_contenders)
    for (size_t k = 0; k < g_new.size(); ++k) {  // (none yet: 0x200, big-endian)
      uint8_t* p = g_memory->TranslateVirtual<uint8_t*>(g_contenders + uint32_t(k) * 4);
      p[0] = 2, p[1] = 0, p[2] = 2, p[3] = 0;
    }
  const fs::path file = HoldersFile();
  if (g_new.empty() || file.empty()) return;
  std::ifstream in(file, std::ios::binary);
  g_file_cards.clear();
  int n = 0, away = 0;
  for (std::string l; std::getline(in, l);) {
    std::string folder, a, b, c;
    if (!svr2011::title_rows::SplitRow(l, folder, a, b, c)) continue;
    if (folder == "#card") {  // (a card on a new title: the save has it with no title)
      for (size_t k = 0; k < g_new.size(); ++k)
        if (g_new[k].folder == b)
          g_file_cards.push_back({uint32_t(std::strtoul(a.c_str(), nullptr, 10)), uint8_t(kFirstNew + k), -1, c});
      continue;
    }
    for (size_t k = 0; k < g_new.size(); ++k)
      if (g_new[k].folder == folder) {
        NewTitle& t = g_new[k];
        const auto h = svr2011::title_rows::ReadRow(a, b, c, t.tag, kIdOf);
        t.in_file = true, ++n;
        for (int i = 0; i < 3; ++i) t.away[i] = h.p[i].away, away += !h.p[i].away.empty();
        t.holder[0] = h.p[0].id, t.holder[1] = h.p[1].id;
        if (g_memory && g_contenders && !c.empty()) {
          uint8_t* p = g_memory->TranslateVirtual<uint8_t*>(g_contenders + uint32_t(k) * 4);
          p[0] = uint8_t(h.p[2].id >> 8), p[1] = uint8_t(h.p[2].id);
        }
      }
  }
  for (FileCard& f : g_file_cards) FileCardOn(base, f);  // (after every row: the titles' kept holders known)
  REXLOG_INFO("[svr2011] new titles: {} of {} have saved holders{}", n, g_new.size(),
              away ? fmt::format(" ({} kept for superstar mods not here)", away) : std::string());
  // (a title with no row yet: its maker's first champion, champion_id= - a superstar mod not installed here: vacant,
  // its name kept for when it is. A row - even one naming a mod that is away - is never seeded again.)
  for (NewTitle& t : g_new) {
    if (t.in_file || t.first_holder.empty()) continue;
    const auto h = svr2011::title_rows::Seed(t.first_holder, t.tag, kIdOf);
    t.holder[0] = h.p[0].id, t.holder[1] = h.p[1].id, t.away[0] = h.p[0].away, t.away[1] = h.p[1].away;
    REXLOG_INFO("[svr2011] new titles: {} - first champion {}: {}", t.folder, t.first_holder,
                t.holder[0] != kNoHolder ? std::to_string(t.holder[0])
                : !t.away[0].empty() || !t.away[1].empty() ? std::string("not here, vacant (kept for when it is)")
                                                           : std::string("vacant"));
  }
}

void NewTitlesForSave() {
  const fs::path file = HoldersFile();
  if (g_new.empty() || file.empty()) return;
  // (rows of titles not installed now stay: the mod switched off and on again keeps its holders)
  std::string old;
  {
    std::ifstream in(file, std::ios::binary);
    old.assign(std::istreambuf_iterator<char>(in), {});
  }
  const auto keep = svr2011::title_rows::KeptLines(old, [](const std::string& folder) {
    return std::any_of(g_new.begin(), g_new.end(), [&](const NewTitle& t) { return t.folder == folder; });
  });
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  fs::path tmp = file;
  tmp += ".new";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    for (const std::string& l : keep) out << l << '\n';
    for (size_t k = 0; k < g_new.size(); ++k) {
      const NewTitle& t = g_new[k];
      uint32_t id[3] = {t.holder[0], t.tag ? t.holder[1] : kNoHolder, kNoHolder};
      if (g_memory && g_contenders) {
        const uint8_t* p = g_memory->TranslateVirtual<const uint8_t*>(g_contenders + uint32_t(k) * 4);
        id[2] = uint32_t(p[0]) << 8 | p[1];
      }
      // (a place still empty keeps what was read for a mod away; the tag title's pair stays whole)
      std::string away[3] = {t.away[0], t.away[1], t.away[2]};
      if (t.tag && (id[0] != kNoHolder || id[1] != kNoHolder)) away[0].clear(), away[1].clear();
      out << svr2011::title_rows::RowLine(t.folder, id, away, kFolderOf) << '\n';
    }
    for (const CardRow& r : g_card_rows)
      out << "#card\t" << r.card << '\t' << r.folder << (r.hash.empty() ? "" : "\t" + r.hash) << '\n';
  }
  fs::rename(tmp, file, ec);
  if (ec) REXLOG_WARN("[svr2011] new titles: the holders could not be saved ({})", ec.message());
}

// Around the game building its save: a card on a new title goes in with no title (the index is only for this run, and
// the mod may not be there next time); which card and which mod go beside it, in the holders' file.
void NewTitlesBeforeSave(uint8_t* base) {
  if (g_new.empty()) return;
  g_card_rows.clear();
  g_cards_live.clear();
  for (uint32_t k = 0; k < kCards; ++k) {
    const uint32_t a = CardAddress(base, k);
    if (!a) return;
    const NewTitle* t = Row(base[a + 1]);
    if (!t) continue;
    std::vector<uint8_t> sig;
    CardHasAway(base, a, &sig);  // (its bytes as they go into the save: universe_ids' parts as the writer gets them)
    g_card_rows.push_back({k, t->folder, svr2011::title_rows::CardHash(sig)});
    g_cards_live.emplace_back(a, base[a + 1]);
    base[a + 1] = 255, base[a + 4] &= uint8_t(~1);  // (saved as a plain match)
  }
  // (a row not judged yet - its card not seen, the save maybe not in - is kept as read, unless that card is a title
  // match itself now; once the save's cards are in, an unmatched row has gone)
  if (!g_cards_in)
    for (const FileCard& f : g_file_cards) {
      const NewTitle* t = Row(f.title);
      if (f.ok >= 0 || !t || std::any_of(g_card_rows.begin(), g_card_rows.end(), [&](const CardRow& r) { return r.card == f.card; }))
        continue;
      g_card_rows.push_back({f.card, t->folder, f.hash});
    }
}

void NewTitlesAfterSave(uint8_t* base) {
  for (const auto& [a, title] : g_cards_live) base[a + 1] = title, base[a + 4] |= 1;
  g_cards_live.clear();
}

// Test aid SVR2011_TEST_NEW_TITLE_CARD (=1 the first new title, =s<title> a stock one): every two-person card on a title
// match on it; again on each Universe ask (the save may come in after the first), logged when the count changes.
void TestTitleCards(uint8_t* base) {
  const char* v = std::getenv("SVR2011_TEST_NEW_TITLE_CARD");
  if (!v || g_new.empty()) return;
  int n = 0;
  for (uint32_t k = 0; k < kCards; ++k) {
    const uint32_t a = CardAddress(base, k);
    if (a && base[a + 1] != 255 && base[a + 2] == 2) base[a + 1] = v[0] == 's' ? uint8_t(std::atoi(v + 1)) : uint8_t(kFirstNew), base[a + 4] |= 1, ++n;
  }
  static int said = -1;
  if (n != said) {
    REXLOG_INFO("[svr2011] new titles: test - {} cards on the new title", n);
    said = n;
  }
}
void NewTitlesTestCheck(PPCContext& ctx, uint8_t* base) {
  TestTitleCards(base);
  // SVR2011_TEST_NEW_TITLE_HOLDER=<id>[,<title>]: the superstar holds that title (default: the first new one).
  if (const char* h = !g_new.empty() ? std::getenv("SVR2011_TEST_NEW_TITLE_HOLDER") : nullptr) {
    uint32_t id = 0, title = kFirstNew;
    if (std::sscanf(h, "%u,%u", &id, &title) >= 1) {
      const auto saved = ctx;
      ctx.r3.u64 = title, ctx.r4.u64 = id, ctx.r5.u64 = 0;
      sub_828BD5B8(ctx, base);
      ctx = saved;
      REXLOG_INFO("[svr2011] new titles: test - title {} holder {}", title, id);
    }
  }
  if (std::getenv("SVR2011_TEST_NEW_TITLES")) TestCheck(ctx, base);
}

// The save the game loads at start doesn't come through sub_8257A218's hook (superstar_mods.cpp OnlineTempForSave),
// so NewTitlesLoaded - the holders and cards from Saves\titles.txt - and its test aids would wait for a later load
// that may never come. The first title holder asked for (sub_828BD548), Universe's object or Championship Scramble's
// list runs them once if no load has, with the save in memory (its pointer set).
void NewTitlesCatchUp(PPCContext& ctx, uint8_t* base) {
  if (g_loaded_seen || g_new.empty() || !CardAddress(base, 0)) return;
  REXLOG_INFO("[svr2011] new titles: no save load seen since the start - its holders and cards read now");
  NewTitlesLoaded(base, false);  // (the save's cards may not be read in yet: rows wait for their card)
  NewTitlesTestCheck(ctx, base);
}

}  // namespace svr2011

// The title module's functions, each: the game's own for titles 0-13 (and with no new title installed).

// Is the title in play (unlocked ...).
REX_HOOK_RAW(sub_828C22E0) {
  if (Row(ctx.r3.s32)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_828C22E0(ctx, base);
}

// A title's display order (the table's +13).
REX_HOOK_RAW(sub_828BD488) {
  if (Row(ctx.r3.s32)) return;  // (r3: its index is its order, after the game's)
  __imp__sub_828BD488(ctx, base);
}

// The title at a display order.
REX_HOOK_RAW(sub_828BD4A8) {
  if (Row(ctx.r3.s32)) return;
  __imp__sub_828BD4A8(ctx, base);
}

// Is it a tag title (the table's +12 == 2).
REX_HOOK_RAW(sub_828BD508) {
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    ctx.r3.u64 = t->tag ? 1 : 0;
    return;
  }
  __imp__sub_828BD508(ctx, base);
}

// The table's +8.
REX_HOOK_RAW(sub_828BD530) {
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    const int brand = UniverseBrand(IndexIn(t));
    ctx.r3.u64 = uint64_t(brand < 0 ? 7 : brand);
    return;
  }
  __imp__sub_828BD530(ctx, base);
}

// A superstar is removed (sub_8257B268(id): a Created Superstar whose save is gone or changed, sub_82722FD0): the game
// goes over Universe's singles titles and writes to each holder's record without looking whether there is one. A title
// nobody holds (512), or held by a mod superstar's id that isn't installed, has none: it read address 0x11 and the game
// closed (report b38631). Such a title is passed over: the caller gets an empty record whose +17 is 0, its own "nothing
// to do". The title isn't changed, and nothing further down the function reads these titles' holders.
constexpr uint32_t kRemoveHolderLr = 0x8257B3A8, kRemoveRecordLr = 0x8257B3AC;  // (back from its two calls)
int g_remove_title = -1;  // (the title it asks about; the game's thread only)

REX_EXTERN(__imp__sub_828B6948);
REX_HOOK_RAW(sub_828B6948) {
  const uint32_t id = ctx.r3.u32;
  const bool removing = uint32_t(ctx.lr) == kRemoveRecordLr;
  __imp__sub_828B6948(ctx, base);
  if (!removing || ctx.r3.u32) return;
  REXLOG_WARN("[svr2011] titles: a superstar is removed - title {}'s holder {} has no record{}, passed over", g_remove_title, id,
              id == kNoHolder ? " (nobody holds it)" : "");
  // (under the stack: the caller reads +17 at once and calls nothing before that)
  ctx.r3.u64 = ctx.r1.u32 - 64;
  std::memset(base + ctx.r3.u32, 0, 32);
}

// The same function's tag team part: it looks for a team for the tag titles, counts a team's members wherever they are in
// its five places, then reads the records of places 0 and 1 (brand: sub_828B8038(id, 1)). A mod superstar no longer
// installed leaves nobody (512) in its place (per-mod saves' stand-in, superstar_mods.cpp RefStub), so a team of three or
// more can have a gap there. Such a person gets 7, the answer sub_828B8038 itself has for "none": the team isn't taken.
// The same for a story's caption box (sub_82697D20): a speaker whose superstar isn't here any more.
REX_EXTERN(__imp__sub_828B8038);
REX_HOOK_RAW(sub_828B8038) {
  const uint32_t lr = uint32_t(ctx.lr);
  if (lr == 0x82698570) {
    auto look = ctx;
    __imp__sub_828B6948(look, base);
    if (!look.r3.u32) {
      ctx.r3.u64 = 7;
      return;
    }
  }
  if (lr == 0x8257B448 || lr == 0x8257B458 || lr == 0x8257B51C || lr == 0x8257B52C) {
    auto look = ctx;
    __imp__sub_828B6948(look, base);
    if (!look.r3.u32) {
      static uint32_t told = 0;  // (up to 70 teams, twice)
      if (told++ < 20)
        REXLOG_WARN("[svr2011] titles: a superstar is removed - a tag team's member {} has no record, the team passed over",
                    ctx.r3.u32);
      ctx.r3.u64 = 7;
      return;
    }
  }
  __imp__sub_828B8038(ctx, base);
}

// A holder: (title, slot 0/1, check in play).
REX_HOOK_RAW(sub_828BD548) {
  if (!g_loaded_seen && !g_new.empty()) {  // (the first title asked for after the start's save: see NewTitlesCatchUp)
    const auto saved = ctx;
    svr2011::NewTitlesCatchUp(ctx, base);
    ctx = saved;
  }
  if (uint32_t(ctx.lr) == kRemoveHolderLr) g_remove_title = ctx.r3.s32;
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    ctx.r3.u64 = t->holder[ctx.r4.u32 & 1];
    return;
  }
  __imp__sub_828BD548(ctx, base);
}

// A holder set: (title, id, slot).
REX_HOOK_RAW(sub_828BD5B8) {
  ctx.r4.u64 = svr2011::MysteryOpponentHolder(ctx.r4.u32);  // (mystery_opponent.h: report c00163)
  if (NewTitle* t = Row(ctx.r3.s32)) {
    if (svr2011::UniverseIdIsAwayMod(ctx.r4.u32 & 0xFFFF)) {  // (the last line: a mod away never takes a new title)
      REXLOG_WARN("[svr2011] new titles: {} holder {} not set to {} - a superstar mod not here", t->folder, ctx.r5.u32 & 1,
                  ctx.r4.u32 & 0xFFFF);
      return;
    }
    t->holder[ctx.r5.u32 & 1] = ctx.r4.u32 & 0xFFFF;
    t->away[0].clear(), t->away[1].clear();  // (a new champion: the one kept for a mod away is replaced)
    REXLOG_INFO("[svr2011] new titles: {} holder {} is now {}", t->folder, ctx.r5.u32 & 1, ctx.r4.u32 & 0xFFFF);
    return;
  }
  __imp__sub_828BD5B8(ctx, base);
}

// One superstar twice on a side (same_superstar_twice, roster.cpp) wins a tag team title in Universe: he'd be saved as
// both champions, and the show's own cards would book him beside himself from then on - the title stays where it is.
// sub_825B7EB0(card), a simulated match: a card's winners (result 1 or 3) take its title, -> 1 it changed hands.
REX_EXTERN(__imp__sub_825B7EB0);
REX_HOOK_RAW(sub_825B7EB0) {
  if (const uint32_t card = ctx.r3.u32; card && (base[card + 4] & 1)) {
    const uint32_t title = base[card + 1];
    const NewTitle* own = Row(title);
    const uint32_t people = std::min<uint32_t>(base[card + 2], 6);
    auto id = [&](uint32_t s) { return uint32_t(base[card + 16 + s * 12]) << 8 | base[card + 17 + s * 12]; };
    auto won = [&](uint32_t s) { return base[card + 21 + s * 12] == 1 || base[card + 21 + s * 12] == 3; };
    if (title == 2 || title == 3 || title == 12 || (own && own->tag))
      for (uint32_t i = 0; i < people; ++i)
        for (uint32_t j = i + 1; j < people; ++j)
          if (id(i) == id(j) && id(i) != kNoHolder && won(i) && won(j)) {
            REXLOG_INFO("[svr2011] same superstar twice: {} won tag title {} beside himself - its champions stay", id(i), title);
            ctx.r3.u64 = 0;
            return;
          }
  }
  __imp__sub_825B7EB0(ctx, base);
}

// The same after a match that was played: the game's own route for a title (sub_8243D680, title_exhibition.cpp) and the
// one for a title Universe hasn't got, staked in a Universe match (sub_825B1488). Both write the holders themselves.
namespace {
uint32_t HolderRaw(PPCContext& ctx, uint8_t* base, uint32_t title, uint32_t slot) {
  const auto saved = ctx;
  ctx.r3.u64 = title, ctx.r4.u64 = slot, ctx.r5.u64 = 0;
  sub_828BD548(ctx, base);
  const uint32_t id = ctx.r3.u32;
  ctx = saved;
  return id;
}
}  // namespace

svr2011::TagChampions svr2011::TagChampionsBefore(PPCContext& ctx, uint8_t* base) {
  TagChampions out;
  auto add = [&](uint32_t t) { out.held.push_back({t, HolderRaw(ctx, base, t, 0), HolderRaw(ctx, base, t, 1)}); };
  for (const uint32_t t : {2u, 3u, 12u}) add(t);
  for (size_t k = 0; k < g_new.size(); ++k)
    if (g_new[k].tag) add(uint32_t(kFirstNew + k));
  return out;
}

void svr2011::TagChampionsAfter(const TagChampions& before, PPCContext& ctx, uint8_t* base) {
  for (const auto& h : before.held) {
    const uint32_t a = HolderRaw(ctx, base, h.title, 0), b = HolderRaw(ctx, base, h.title, 1);
    if (a != b || a == kNoHolder || (h.a == a && h.b == b)) continue;
    const auto saved = ctx;
    for (uint32_t slot = 0; slot < 2; ++slot) {
      ctx.r3.u64 = h.title, ctx.r4.u64 = slot ? h.b : h.a, ctx.r5.u64 = slot;
      sub_828BD5B8(ctx, base);
    }
    ctx = saved;
    REXLOG_INFO("[svr2011] same superstar twice: {} won tag title {} beside himself - its champions stay ({}, {})", a, h.title,
                h.a, h.b);
  }
}

REX_EXTERN(__imp__sub_825B1488);
REX_HOOK_RAW(sub_825B1488) {
  const auto champions = svr2011::TagChampionsBefore(ctx, base);
  __imp__sub_825B1488(ctx, base);
  svr2011::TagChampionsAfter(champions, ctx, base);
}

// The same for the tag title's two number one contenders: sub_825AD368(this, title, id, slot) stores one (the list at
// P + 20776). Both the same: none, as each month starts - the game picks them itself then.
REX_EXTERN(__imp__sub_825AD368);
REX_HOOK_RAW(sub_825AD368) {
  const auto in = ctx;
  __imp__sub_825AD368(ctx, base);
  if (in.r6.u32 != 1 || in.r5.u32 == kNoHolder) return;
  const uint8_t* at = base + in.r3.u32 + 4;  // (P)
  const uint32_t list = (uint32_t(at[0]) << 24 | uint32_t(at[1]) << 16 | uint32_t(at[2]) << 8 | at[3]) + 20776;
  const auto saved = ctx;
  auto row = [&](uint32_t slot) {
    ctx = saved;
    ctx.r3.u64 = list, ctx.r4 = in.r4, ctx.r5.u64 = slot;
    sub_825B6BE0(ctx, base);
    return ctx.r3.u32;
  };
  const uint32_t a = row(0), b = row(1);
  ctx = saved;
  if (!a || !b || a == b || std::memcmp(base + a, base + b, 2) != 0) return;
  base[a] = base[b] = uint8_t(kNoHolder >> 8), base[a + 1] = base[b + 1] = uint8_t(kNoHolder);
  REXLOG_INFO("[svr2011] same superstar twice: {} would be both contenders for title {} - none set", in.r5.u32, in.r4.u32);
}

// A title's holders back to its defaults.
REX_HOOK_RAW(sub_828BD6C8) {
  if (NewTitle* t = Row(ctx.r3.s32)) {
    t->holder[0] = t->holder[1] = kNoHolder;
    t->away[0].clear(), t->away[1].clear();
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_828BD6C8(ctx, base);
}

// The titles a superstar holds: (id, out u32[], 0 singles / 1 tag / else both, check in play) -> count. The callers'
// lists have room for the game's 14.
thread_local bool g_stock_only = false;  // (sub_828BDEF8 below: the game's own titles only)
REX_HOOK_RAW(sub_828BDB38) {
  // (online: none - a new title is this game's alone, so the other side would see a holder carry a belt and a title it
  // doesn't know of: the lists stay the game's on both sides)
  if (g_new.empty() || g_stock_only || svr2011::P2POnlineMode()) {
    __imp__sub_828BDB38(ctx, base);
    return;
  }
  const uint32_t id = ctx.r3.u32, out = ctx.r4.u32, which = ctx.r5.u32;
  __imp__sub_828BDB38(ctx, base);
  uint32_t n = ctx.r3.u32;
  for (size_t k = 0; k < g_new.size() && n < uint32_t(kStockTitles); ++k) {
    const NewTitle& t = g_new[k];
    if (t.tag ? which == 0 : which == 1) continue;
    if (t.holder[0] != id && !(t.tag && t.holder[1] == id)) continue;
    const uint32_t v = uint32_t(kFirstNew + k);
    uint8_t* p = base + out + n * 4;
    p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
    ++n;
  }
  ctx.r3.u64 = n;
}

// The one title a superstar is announced and walks out with: (id, 0 singles / 1 tag / else both) -> title, 255 none.
// The game's picks the lowest display order from its table of 14 (+13), which a new title's index reads past; so the
// game's own titles first (as before), else his first new title (match slot +37: the entrance's belt, the ring
// announcer's "champion").
REX_EXTERN(__imp__sub_828BDEF8);
REX_HOOK_RAW(sub_828BDEF8) {
  if (g_new.empty()) {
    __imp__sub_828BDEF8(ctx, base);
    return;
  }
  const uint32_t id = ctx.r3.u32, which = ctx.r4.u32;
  g_stock_only = true;
  __imp__sub_828BDEF8(ctx, base);
  g_stock_only = false;
  if ((ctx.r3.u32 & 0xFF) != 255) return;
  for (size_t k = 0; k < g_new.size(); ++k) {
    const NewTitle& t = g_new[k];
    if (t.tag ? which == 0 : which == 1) continue;
    if (t.holder[0] != id && !(t.tag && t.holder[1] == id)) continue;
    ctx.r3.u64 = uint64_t(kFirstNew + k);
    return;
  }
}

// A select-screen slot's titles: (setup, slot). The game's fills the slot's +124 count, the list at +128 and the stake
// at +40 from sub_828BDB38 - but keeps only titles whose byte at the mode's +85 + title is set, a table of 14 that a new
// title's index reads past, so a new title's holder was never asked "TITLE MATCH?" (sub_8245DD48 needs +124 > 0).
// After the game's: the slot's person's new titles go on the list (none for a match that is itself a title, 38).
REX_EXTERN(__imp__sub_82734100);
REX_HOOK_RAW(sub_82734100) {
  const uint32_t setup = ctx.r3.u32, slot = ctx.r4.u32;
  __imp__sub_82734100(ctx, base);
  if (g_new.empty() || svr2011::P2POnlineMode() || !setup) return;
  const uint32_t mode = Be32(base + setup + 13520) * 1352;
  const uint32_t rec = setup + mode + slot * 204 + 120;
  if (!Be32(base + rec + 4) || Be32(base + setup + mode) == 38) return;
  const uint32_t id = Be32(base + rec);
  const auto put = [&](uint32_t a, uint32_t v) {
    uint8_t* p = base + a;
    p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
  };
  uint32_t n = Be32(base + rec + 124);
  for (size_t k = 0; k < g_new.size() && n < uint32_t(kStockTitles); ++k) {
    const NewTitle& t = g_new[k];
    if (t.holder[0] != id && !(t.tag && t.holder[1] == id)) continue;
    const uint32_t v = uint32_t(kFirstNew + k);
    bool have = false;
    for (uint32_t i = 0; i < n; ++i) have = have || Be32(base + rec + 128 + i * 4) == v;
    if (have) continue;
    put(rec + 128 + n * 4, v);
    ++n;
    static const bool belt_log = std::getenv("SVR2011_TEST_BELT_LOG") != nullptr;
    if (belt_log) REXLOG_INFO("[svr2011] new titles: slot {} person {} holds title {}: on its list ({} titles)", slot, id, v, n);
  }
  if (n == Be32(base + rec + 124)) return;
  put(rec + 124, n);
  put(rec + 116, 1);
  if (Be32(base + rec + 40) == 255) put(rec + 40, Be32(base + rec + 128));
}

// A title's name: (title, kind 0 the name / 1 the short name, for " CHAMPION" after it) -> the string.
REX_HOOK_RAW(sub_82588698) {
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    static uint32_t said = 0;
    if (said != uint32_t(ctx.lr)) REXLOG_INFO("[svr2011] new titles: name of {} asked by {:08X}", t->folder, uint32_t(ctx.lr));
    said = uint32_t(ctx.lr);
    ctx.r3.u64 = ctx.r4.u32 == 1 ? t->guest_short : t->guest_name;
    return;
  }
  __imp__sub_82588698(ctx, base);
}

// Championship Scramble's title list: 11 rows on screen (widgets 256 B apart, from *(*(*0x82EDE628 + 56) + 8) + 0x53300:
// name W - 2600, holder's name W + 216), the title of each at +400 of the list, its cursor at -200 and row count at
// -196. With new titles the rows scroll: past the last row (or before the first) the texts and titles move by one and
// the cursor goes back. The game's own 11 rows are the top, as it filled them.
namespace {
struct ListRow {
  uint32_t title = 255, name = 0, holder = 0;
  uint8_t name_on = 0, holder_on = 0;
  uint32_t fade_a = 0, fade_b = 0;  // (the row's floats: a title not in play is dimmed)
};
struct TitleList {
  uint32_t self = 0, widgets = 0;
  std::vector<ListRow> rows;
  int top = 0, last_cursor = 0;
} g_list;
constexpr int kListRows = 11;
// The championship art of each of the game's rows: the widget it shows (sub_82452A48, each frame), the picture is the
// widget's +0x4C, its alpha +0xD4. Scrolled, each row's widget gets the picture of the title now on it; a new title has
// none yet and shows no art.
constexpr uint32_t kArtWidget[kListRows] = {1343, 1342, 1344, 1345, 1347, 1350, 1349, 1346, 1348, 1351, 1352};
uint32_t g_art_picture[kListRows] = {};
uint32_t g_art_object[kListRows] = {};  // (each art widget's own +220, as the layout had it)
uint32_t g_art_box[kListRows][4] = {};  // (and its place and size: +4 x, +8 y, +20 width, +24 height, floats)
void Wr(uint8_t* base, uint32_t a, uint32_t v);
void PutBox(uint8_t* base, uint32_t art, const uint32_t box[4]) {
  Wr(base, art + 4, box[0]), Wr(base, art + 8, box[1]), Wr(base, art + 20, box[2]), Wr(base, art + 24, box[3]);
}
// The cursor's new title's picture: asked into a render manager slot the screen leaves empty, shown on its row's art
// widget through a picture object of our own once the slot has it (ScrambleArtFrame).
struct OwnArt {
  uint32_t manager = 0;
  int slot = -1;
  uint32_t asked = 0;          // the render id asked into the slot (0: none)
  uint32_t object = 0;         // our picture object (320 B, made once a run)
  uint64_t object_handle = 0;  // the handle it was given
  int row = -1;                // the row whose widget shows it
} g_own_art;
bool g_art_known = false;

uint32_t Rd(const uint8_t* base, uint32_t a) { return Be32(base + a); }
void Wr(uint8_t* base, uint32_t a, uint32_t v) {
  uint8_t* p = base + a;
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}

void ShowFrom(uint8_t* base, int top) {
  g_list.top = top;
  for (int i = 0; i < kListRows; ++i) {
    const uint32_t w = g_list.widgets + 0x53300 + uint32_t(i) * 256;
    const ListRow& r = g_list.rows[size_t(top + i)];
    Wr(base, w - 2600, r.name);
    Wr(base, w + 216, r.holder);
    base[w - 2669] = r.name_on;
    base[w + 147] = r.holder_on;
    Wr(base, w - 2604, r.fade_a), Wr(base, w + 212, r.fade_b);
    Wr(base, g_list.self + 400 + uint32_t(i) * 4, r.title);
    const uint32_t art = g_list.widgets + kArtWidget[i] * 256;
    const int stock = top + i;
    // (the picture is an index in this screen's own table, +0x50 its name. A new title's row: hidden here, its own
    // picture shown by ScrambleArtFrame once loaded - never another title's art, never a picture left from before)
    const int picture = stock < kListRows ? stock : -1;
    Wr(base, art + 220, g_art_object[i]);
    PutBox(base, art, g_art_box[i]);
    Wr(base, art + 0xD4, picture >= 0 ? 0x3F800000 : 0);
    if (picture >= 0) Wr(base, art + 0x4C, g_art_picture[picture]);
  }
  REXLOG_INFO("[svr2011] new titles: title list from row {} of {}", top, g_list.rows.size());
}
}  // namespace

// ---- Test aid SVR2011_TEST_TITLE_ART=<superstar id> (new belts, the picture research; TITLE_MODS.md): never on without
// the variable. It logs the art widgets of the title screens and the render manager (*(*0x82EDE620 + 128): +20 slots,
// +24 the slots, 56 B each, key {id, 2, 10, 0, 0, 0}, +40 the default handle), and on Championship Scramble loads that
// superstar's render into the manager's last slot and gives the first art widget a picture object of its own (+220)
// with it: does a set picture object win over the screen's index (+0x4C), does a render handle show there.
// SVR2011_TEST_TITLE_ART_DUMP=<folder>: every 4 s, the screen's layout as layout_<n>.bin (per group u32 number, u32
// count, count x 256 B; up to 24 files) - to find the title select's belt picture.
REX_EXTERN(__imp__sub_8273A900);
REX_EXTERN(__imp__sub_82739808);
REX_EXTERN(__imp__sub_827023A0);
namespace {
uint32_t RenderManager(const uint8_t* base);
// New titles' pictures share one slot of the render manager (one manager for the menus - seen the same on Scramble
// and the rankings - with 6 slots): one screen shows one at a time. The slot is the last one nobody holds (key id 0x200)
// or ours (an id from kTitleRenderFirst); one the game has taken meanwhile is left for another. -> the handle once the
// slot holds `want`, else 0 (nothing shown meanwhile: never the picture asked before).
uint64_t OwnArtHandle(PPCContext& ctx, uint8_t* base, uint32_t want, const char* screen) {
  OwnArt& a = g_own_art;
  const uint32_t mgr = RenderManager(base);
  if (!mgr || !want) return 0;
  if (mgr != a.manager) a.manager = mgr, a.slot = -1, a.asked = 0;
  const uint32_t n = std::min<uint32_t>(Rd(base, mgr + 20), 64), slots = Rd(base, mgr + 24);
  if (!slots) return 0;
  const auto key_of = [&](int i) { return Rd(base, slots + uint32_t(i) * 56); };
  if (a.slot >= int(n) || (a.slot > 0 && key_of(a.slot) != 0x200 && key_of(a.slot) < kTitleRenderFirst)) a.slot = -1, a.asked = 0;
  if (a.slot < 0) {
    for (int i = int(n) - 1; i > 0; --i)
      if (key_of(i) == 0x200 || key_of(i) >= kTitleRenderFirst) {
        a.slot = i, a.asked = 0;
        break;
      }
    REXLOG_INFO("[svr2011] new titles: {} - pictures through render manager {:08X} slot {}", screen, mgr, a.slot);
    if (a.slot < 0) return 0;
  }
  const auto saved = ctx;
  const uint32_t r1 = ctx.r1.u32, key = r1 - 512, out = r1 - 448;
  ctx.r1.u64 = r1 - 1024;
  if (a.asked != want) {
    std::memset(base + key, 0, 24);
    Wr(base, key, want), Wr(base, key + 4, 2), Wr(base, key + 8, 10);
    ctx.r3.u64 = mgr, ctx.r4.u64 = uint32_t(a.slot), ctx.r5.u64 = key;
    __imp__sub_8273A900(ctx, base);
    a.asked = want;
    REXLOG_INFO("[svr2011] new titles: {} - picture {} asked", screen, want);
  }
  std::memset(base + out, 0, 8);
  ctx.r3.u64 = out, ctx.r4.u64 = mgr, ctx.r5.u64 = uint32_t(a.slot);
  __imp__sub_82739808(ctx, base);
  const uint64_t h = uint64_t(Rd(base, out)) << 32 | Rd(base, out + 4);
  const uint64_t none = uint64_t(Rd(base, mgr + 40)) << 32 | Rd(base, mgr + 44);
  ctx = saved;
  return h && h != none && key_of(a.slot) == want ? h : 0;
}
// A picture object with handle h: `object` made once (320 B, a copy of `model`, the screen's own picture object), given
// h when it changes. -> false: no object.
bool OwnArtObject(PPCContext& ctx, uint8_t* base, uint32_t& object, uint64_t& given, uint32_t model, uint64_t h) {
  if (!object && g_memory && model) object = g_memory->SystemHeapAlloc(320);
  if (!object || !model) return false;
  if (given != h) {
    std::memcpy(base + object, base + model, 320);
    const auto saved = ctx;
    ctx.r1.u64 -= 256;
    ctx.r3.u64 = object, ctx.r4.u64 = h;
    __imp__sub_827023A0(ctx, base);
    ctx = saved;
    given = h;
  }
  return true;
}
// The widget's place and size for a picture of `aspect` (width / height) in its box: the largest such rect in the box's
// right part (all but `clear` of its width, from the left), against its right edge, centred top to bottom - the widget
// draws its picture at its own size, so a picture filling the box would be stretched to it.
void FitInBox(uint8_t* base, uint32_t art, const uint32_t boxw[4], float aspect, float clear) {
  float box[4];
  std::memcpy(box, boxw, sizeof box);
  float w = box[2] * (1 - clear), h = box[3];
  if (w <= 0 || h <= 0 || aspect <= 0) return PutBox(base, art, boxw);
  if (w / h > aspect) w = h * aspect; else h = w / aspect;
  const float f[4] = {box[0] + box[2] - w, box[1] + (box[3] - h) / 2, w, h};
  uint32_t fit[4];
  std::memcpy(fit, f, sizeof fit);
  PutBox(base, art, fit);
}
// The list opened: its slot looked for again (the game may hold it now).
void OwnArtOpen(const uint8_t* base) {
  g_own_art.slot = -1, g_own_art.asked = 0, g_own_art.row = -1;
  (void)base;
}
uint32_t g_scramble_object = 0;
uint64_t g_scramble_given = 0;
// Each frame Scramble's rows are drawn (sub_82452A48's hook): the cursor's row, if a new title with a picture, gets it
// once the slot has it; every other new title's row stays hidden with its own +220 and box. (Scramble's box: its left
// 15% lies under the screen's heading, which the game's own belt art leaves clear too.)
void ScrambleArtFrame(PPCContext& ctx, uint8_t* base, uint32_t owner) {
  const int cursor = int(Rd(base, g_list.self - 200));
  int show = -1;
  uint32_t want = 0;
  const NewTitle* shown = nullptr;
  if (cursor >= 0 && cursor < kListRows) {
    const int32_t title = int32_t(Rd(base, g_list.self + 400 + uint32_t(cursor) * 4));
    if (const NewTitle* t = Row(title); t && t->picture_alias) show = cursor, want = kTitleRenderFirst + uint32_t(IndexIn(t)), shown = t;
  }
  const uint64_t h = want ? OwnArtHandle(ctx, base, want, "Scramble") : 0;
  const bool ready = h && OwnArtObject(ctx, base, g_scramble_object, g_scramble_given, owner + 432, h);
  for (int i = 0; i < kListRows; ++i) {
    if (!Row(int32_t(Rd(base, g_list.self + 400 + uint32_t(i) * 4)))) continue;
    const uint32_t art = g_list.widgets + kArtWidget[i] * 256;
    const bool on = i == show && ready;
    Wr(base, art + 220, on ? g_scramble_object : g_art_object[i]);
    Wr(base, art + 0xD4, on ? 0x3F800000 : 0);
    if (on) FitInBox(base, art, g_art_box[i], shown->aspect, 0.15f);
    else PutBox(base, art, g_art_box[i]);
  }
  if (ready && g_own_art.row != show) REXLOG_INFO("[svr2011] new titles: Scramble - picture {} shown", want);
  g_own_art.row = ready ? show : -1;
}
int TitleArtTestId() {
  static const int v = [] {
    const char* e = std::getenv("SVR2011_TEST_TITLE_ART");
    return e ? std::atoi(e) : -1;
  }();
  return v;
}
void ArtDump(const uint8_t* base, const char* what, uint32_t a, int words = 64) {
  if (!a) return;
  std::string s;
  for (int i = 0; i < words; ++i) s += fmt::format("{:08X}{}", Rd(base, a + uint32_t(i) * 4), i % 8 == 7 ? " | " : " ");
  REXLOG_INFO("[svr2011] title art test: {} at {:08X}: {}", what, a, s);
}
uint32_t RenderManager(const uint8_t* base) {
  const uint32_t root = Rd(base, 0x82EDE620);
  return root ? Rd(base, root + 128) : 0;
}
void RenderManagerDump(const uint8_t* base, const char* when) {
  const uint32_t mgr = RenderManager(base);
  if (!mgr) {
    REXLOG_INFO("[svr2011] title art test: {} - no render manager", when);
    return;
  }
  const uint32_t n = Rd(base, mgr + 20), slots = Rd(base, mgr + 24);
  REXLOG_INFO("[svr2011] title art test: {} - render manager {:08X}, {} slots at {:08X}, default handle {:08X} {:08X}", when, mgr, n,
              slots, Rd(base, mgr + 40), Rd(base, mgr + 44));
  for (uint32_t i = 0; i < n && i < 64 && slots; ++i) ArtDump(base, fmt::format("slot {}", i).c_str(), slots + i * 56, 14);
}
struct ArtTest {
  int slot = -1;
  bool asked = false, shown = false, dumped = false;
  uint32_t frames = 0;
} g_art_test;
// (from sub_82452A48's hook: each frame Scramble's rows are drawn)
void ArtTestFrame(PPCContext& ctx, uint8_t* base, uint32_t owner) {
  ArtTest& t = g_art_test;
  const uint32_t mgr = RenderManager(base);
  if (!mgr || !g_list.widgets) return;
  const uint32_t widget = g_list.widgets + kArtWidget[0] * 256;
  if (!t.dumped) {
    t.dumped = true;
    REXLOG_INFO("[svr2011] title art test: Scramble - row owner {:08X}, list {:08X}, widgets {:08X}", owner, g_list.self, g_list.widgets);
    ArtDump(base, "Scramble owner +432 (the face's picture object)", owner + 432, 80);
    for (int i = 0; i < kListRows; ++i) ArtDump(base, fmt::format("Scramble art widget {}", kArtWidget[i]).c_str(), g_list.widgets + kArtWidget[i] * 256);
    RenderManagerDump(base, "Scramble open");
  }
  const auto saved = ctx;
  const uint32_t r1 = ctx.r1.u32, key = r1 - 512, out = r1 - 448;
  ctx.r1.u64 = r1 - 1024;
  if (!t.asked) {
    t.asked = true;
    t.slot = int(Rd(base, mgr + 20)) > 2 ? 2 : -1;  // (slot 2: Scramble shows one face, in slot 0; own pictures take the last)
    if (t.slot > 0) {
      std::memset(base + key, 0, 24);
      Wr(base, key, uint32_t(TitleArtTestId())), Wr(base, key + 4, 2), Wr(base, key + 8, 10);
      ctx.r3.u64 = mgr, ctx.r4.u64 = uint32_t(t.slot), ctx.r5.u64 = key;
      __imp__sub_8273A900(ctx, base);
      REXLOG_INFO("[svr2011] title art test: render {} asked into slot {}", TitleArtTestId(), t.slot);
      // (SVR2011_TEST_TITLE_ART_ASK2=<id>: a second id asked into the slot before - with SVR2011_TEST_VFS_LOG, the name
      // the render manager asks the files for, and whether an id past the superstars' is taken at all)
      if (const char* e = std::getenv("SVR2011_TEST_TITLE_ART_ASK2"); e && t.slot > 1) {
        std::memset(base + key, 0, 24);
        Wr(base, key, uint32_t(std::strtoul(e, nullptr, 10))), Wr(base, key + 4, 2), Wr(base, key + 8, 10);
        ctx.r3.u64 = mgr, ctx.r4.u64 = uint32_t(t.slot - 1), ctx.r5.u64 = key;
        __imp__sub_8273A900(ctx, base);
        REXLOG_INFO("[svr2011] title art test: render {} asked into slot {}", e, t.slot - 1);
      }
    }
  }
  if (t.slot > 0 && !t.shown) {
    std::memset(base + out, 0, 8);
    ctx.r3.u64 = out, ctx.r4.u64 = mgr, ctx.r5.u64 = uint32_t(t.slot);
    __imp__sub_82739808(ctx, base);
    const uint32_t h0 = Rd(base, out), h1 = Rd(base, out + 4);
    const bool ready = (h0 || h1) && !(h0 == Rd(base, mgr + 40) && h1 == Rd(base, mgr + 44));
    if (++t.frames % 60 == 1) REXLOG_INFO("[svr2011] title art test: slot {} handle {:08X} {:08X} ({}), frame {}", t.slot, h0, h1, ready ? "ready" : "not yet", t.frames);
    if (t.frames % 60 == 1 && t.slot > 1) ArtDump(base, "slot before", Rd(base, mgr + 24) + uint32_t(t.slot - 1) * 56, 14);
    if (ready && g_memory) {
      const uint32_t obj = g_memory->SystemHeapAlloc(320);
      if (obj) {
        std::memcpy(base + obj, base + owner + 432, 320);
        ctx.r3.u64 = obj, ctx.r4.u64 = uint64_t(h0) << 32 | h1;
        __imp__sub_827023A0(ctx, base);
        ArtDump(base, "art widget before", widget);
        Wr(base, widget + 220, obj);
        Wr(base, widget + 0xD4, 0x3F800000);
        ArtDump(base, "art widget after", widget);
        ArtDump(base, "own picture object", obj, 80);
        t.shown = true;
        RenderManagerDump(base, "picture set");
      }
    }
  }
  ctx = saved;
  if (t.shown && ++t.frames % 120 == 0)
    REXLOG_INFO("[svr2011] title art test: art widget +220 {:08X} +0x4C {:08X} +0xD4 {:08X}", Rd(base, widget + 220), Rd(base, widget + 0x4C),
                Rd(base, widget + 0xD4));
}
}  // namespace

REX_EXTERN(__imp__sub_82452A48);
REX_HOOK_RAW(sub_82452A48) {
  const uint32_t owner = ctx.r3.u32;
  __imp__sub_82452A48(ctx, base);
  if (TitleArtTestId() >= 0 && g_list.self) ArtTestFrame(ctx, base, owner);
  else if (g_list.self && !g_list.rows.empty()) ScrambleArtFrame(ctx, base, owner);
}

namespace svr2011 {
// (the layout dump of SVR2011_TEST_TITLE_ART_DUMP, from NewTitlesTick)
void TitleArtLayoutDump(uint8_t* base) {
  static const char* dir = std::getenv("SVR2011_TEST_TITLE_ART_DUMP");
  if (!dir) return;
  // (each screen once: a layout not dumped before, a second after it came - up to 24)
  static int n = 0;
  static uint32_t frames = 0, seen = 0;
  static std::set<uint32_t> done;
  if (n >= 24) return;
  const uint32_t root = Rd(base, 0x82EDE628), layout = root ? Rd(base, root + 128) : 0;
  if (layout != seen) seen = layout, frames = 0;
  if (!layout || done.count(layout) || ++frames != 60) return;
  done.insert(layout);
  const uint32_t groups = layout ? Rd(base, layout + 12) : 0;
  if (!groups || (groups & 3) || groups < 0x10000 || groups >= 0xC0000000u) return;
  if (FILE* f = std::fopen(fmt::format("{}/layout_{}.bin", dir, n).c_str(), "wb")) {
    for (uint32_t g = 0; g < 160; ++g) {
      const uint32_t count = Rd(base, groups + g * 12), recs = Rd(base, groups + g * 12 + 4);
      if (!recs || !count || count > 512 || (recs & 3) || recs < 0x10000 || recs >= 0xC0000000u) continue;
      uint8_t head[8];
      head[0] = uint8_t(g >> 24), head[1] = uint8_t(g >> 16), head[2] = uint8_t(g >> 8), head[3] = uint8_t(g);
      head[4] = uint8_t(count >> 24), head[5] = uint8_t(count >> 16), head[6] = uint8_t(count >> 8), head[7] = uint8_t(count);
      std::fwrite(head, 1, 8, f);
      std::fwrite(base + recs, 1, size_t(count) * 256, f);
    }
    std::fclose(f);
    REXLOG_INFO("[svr2011] title art test: layout {:08X} written as layout_{}.bin", layout, n);
    ++n;
  }
}
}  // namespace svr2011

REX_HOOK_RAW(sub_8244C9B0) {
  svr2011::NewTitlesCatchUp(ctx, base);
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8244C9B0(ctx, base);
  g_list = TitleList();
  // (online, none: a new title's index is this game's alone - its place in this game's folders - so the two sides can't
  // agree on one, and the other side may not have it)
  if (g_new.empty() || svr2011::P2POnlineMode()) return;
  g_list.self = self;
  g_list.widgets = Rd(base, Rd(base, Rd(base, 0x82EDE628) + 56) + 8);
  for (int i = 0; i < kListRows; ++i) {
    const uint32_t w = g_list.widgets + 0x53300 + uint32_t(i) * 256;
    ListRow r;
    r.title = Rd(base, self + 400 + uint32_t(i) * 4);
    r.name = Rd(base, w - 2600), r.holder = Rd(base, w + 216);
    r.name_on = base[w - 2669], r.holder_on = base[w + 147];
    r.fade_a = Rd(base, w - 2604), r.fade_b = Rd(base, w + 212);
    g_list.rows.push_back(r);
  }
  const auto saved = ctx;
  for (size_t k = 0; k < g_new.size(); ++k) {
    const NewTitle& t = g_new[k];
    ListRow r = g_list.rows[0];  // (an in-play row's look: rows 0 and 1 always are)
    r.title = uint32_t(kFirstNew + k);
    r.name = t.guest_name, r.name_on = 5;
    bool shown = t.holder[0] != kNoHolder && t.holder[0] < 322;
    if (shown) {  // (as the game's rows: a holder it can show)
      ctx.r3.u64 = t.holder[0];
      sub_828C1288(ctx, base);
      shown = ctx.r3.u32 == 1;
    }
    if (shown) {
      ctx.r3.u64 = t.holder[0], ctx.r4.u64 = 0;
      sub_825884D8(ctx, base);
      r.holder = ctx.r3.u32, r.holder_on = 5;
    } else {
      ctx.r3.u64 = Rd(base, 0x82E3CD48), ctx.r4.u64 = 281;  // ("NONE")
      sub_82153EF8(ctx, base);
      r.holder = ctx.r3.u32, r.holder_on = 0;
    }
    g_list.rows.push_back(r);
  }
  ctx = saved;
  g_list.last_cursor = 0;
  if (!g_art_known) {  // (the first time: the layout's own; later ones may be as a scrolled list left them)
    g_art_known = true;
    for (int i = 0; i < kListRows; ++i) g_art_picture[i] = Rd(base, g_list.widgets + kArtWidget[i] * 256 + 0x4C);
    for (int i = 0; i < kListRows; ++i) g_art_object[i] = Rd(base, g_list.widgets + kArtWidget[i] * 256 + 220);
    for (int i = 0; i < kListRows; ++i)
      for (int k = 0; k < 4; ++k) g_art_box[i][k] = Rd(base, g_list.widgets + kArtWidget[i] * 256 + (k < 2 ? 4u + k * 4u : 20u + (k - 2) * 4u));
  }
  OwnArtOpen(base);
  ShowFrom(base, 0);
  REXLOG_INFO("[svr2011] new titles: title list has {} rows", g_list.rows.size());
}

namespace svr2011 {
// Each frame: the save file changed: the holders beside it.
void NewTitlesTick(uint8_t* base) {
  TitleArtLayoutDump(base);
  if (!g_new.empty()) {
    static uint32_t frames = 0;
    static fs::file_time_type seen{};
    if (++frames % 30 == 0) {
      std::error_code ec;
      const fs::path dir = SuperstarModsSavesDir();
      const fs::file_time_type now = dir.empty() ? fs::file_time_type{} : fs::last_write_time(dir / "SaveData.dat", ec);
      if (!ec && now != fs::file_time_type{}) {
        if (seen != fs::file_time_type{} && now != seen) {
          NewTitlesForSave();
          REXLOG_INFO("[svr2011] new titles: the save written - the holders beside it");
        }
        seen = now;
      }
    }
  }
}
}  // namespace svr2011

// The list's cursor moved (the game calls it with the new row, then sets the holder's picture from the row's title): past
// an end the rows scroll first.
REX_HOOK_RAW(sub_8244CF50) {
  const uint32_t list = ctx.r3.u32 + 228;
  if (!g_new.empty() && list == g_list.self && !g_list.rows.empty()) {
    const int cursor = int(Rd(base, list - 200)), bottom = kListRows - 1, most = int(g_list.rows.size()) - kListRows;
    const int last = g_list.last_cursor;
    int to = cursor;
    if (last == bottom && cursor == 0) {  // (down past the last row)
      if (g_list.top < most) ShowFrom(base, g_list.top + 1), to = bottom;
      else ShowFrom(base, 0);
    } else if (last == 0 && cursor == bottom) {  // (up past the first)
      if (g_list.top > 0) ShowFrom(base, g_list.top - 1), to = 0;
      else ShowFrom(base, most);
    }
    if (to != cursor) Wr(base, list - 200, uint32_t(to));
    g_list.last_cursor = to;
  }
  __imp__sub_8244CF50(ctx, base);
}

// Is a superstar's title pick allowed on the select screen: (select, person) -> 0 / 1. The game's marks the titles in
// use in a stack list of 14; with a new title in the picks, the same rules here.
REX_HOOK_RAW(sub_82732D68) {
  const uint32_t self = ctx.r3.u32, person = ctx.r4.u32;
  if (g_new.empty()) {
    __imp__sub_82732D68(ctx, base);
    return;
  }
  const uint32_t side = Rd(base, self + 13520) * 1352 + self;
  const uint32_t n = Rd(base, side + 88);
  const auto row = [&](uint32_t p) { return side + p * 204 + 120; };
  bool any_new = false;
  for (uint32_t p = 0; p < n && p < 32; ++p) {
    const uint32_t t = Rd(base, row(p) + 40);
    if (t != 255 && t >= uint32_t(kFirstNew)) any_new = true;
  }
  const uint32_t mine = Rd(base, row(person) + 40), team = Rd(base, row(person) + 12);
  if (!any_new || mine == 255) {
    __imp__sub_82732D68(ctx, base);
    return;
  }
  const auto saved = ctx;
  const auto is_tag = [&](uint32_t t) {
    ctx.r3.u64 = t;
    sub_828BD508(ctx, base);
    return ctx.r3.u32 != 0;
  };
  const auto holder = [&](uint32_t t, uint32_t slot) {
    ctx.r3.u64 = t, ctx.r4.u64 = slot, ctx.r5.u64 = 1;
    sub_828BD548(ctx, base);
    return ctx.r3.u32;
  };
  const bool tag = is_tag(mine);
  std::vector<uint32_t> used = {mine};
  uint32_t ok = 1;
  for (uint32_t p = 0; p < n && p < 32 && ok; ++p) {
    if (p == person) continue;
    const uint32_t r = row(p), id = Rd(base, r);
    if (Rd(base, r + 80)) {
      ctx.r3.u64 = id, ctx.r4.u64 = mine, ctx.r5.u64 = Rd(base, self + 14340);
      sub_828BD9D0(ctx, base);
      if (!ctx.r3.u32) {
        ok = 0;
        break;
      }
      if (tag && Rd(base, r + 4) == 1 && Rd(base, r + 12) == team && Rd(base, r + 40) == 255 && holder(mine, 0) != id && holder(mine, 1) != id) {
        ok = 0;
        break;
      }
    }
    if (!Rd(base, r + 120)) continue;
    const uint32_t t = Rd(base, r + 40);
    if (t == 255) continue;
    if (std::find(used.begin(), used.end(), t) == used.end()) used.push_back(t);
    if (tag ? (t == mine && Rd(base, r + 12) != team) : t == mine) ok = 0;
  }
  ctx = saved;
  ctx.r3.u64 = ok && used.size() <= 2 ? 1 : 0;
}

// The list's row is picked.
REX_EXTERN(__imp__sub_8244D040);
REX_HOOK_RAW(sub_8244D040) {
  if (!g_new.empty()) {
    const uint32_t row = Rd(base, ctx.r3.u32 + 28);
    REXLOG_INFO("[svr2011] new titles: picked row {}, title {}", row, Rd(base, ctx.r3.u32 + 628 + row * 4));
  }
  __imp__sub_8244D040(ctx, base);
}

// A title's belt model, four getters of one shape: (title, pose 0 / 1 / 2) -> the evtobj.pac SOBJ id, 0 none.
// sub_82754A18 picks one by the placeholder id a scene carries (its lists: 82754750 -> 827540D8, 82754530 ->
// 82753F10, 827542A0 -> 82753C78, 827544A8 -> 82753E40 - the 5000s, an entrance's 5009). Each reads a table of the
// game's 14 titles, which a new title's index reads past (0: no belt). A new title asks for belt_of's entry; its
// own belt's entry in its band where the port has one (2010's IC has no 5000s entry: the entrance shows belt_of's).
// ---- Own belts on a borrowed id (docs/OWN_BELT_STRAP.md) --------------------------------------------------------------
// A copy under its own ids hangs flat in the game's scenes: they treat a belt by its id. So during a match an own belt
// BORROWS a game title's ids - a lender nobody in the match holds or fights for: every getter answers the lender's id for
// the own title, and the file "/SOBJ/<lender id>" is read as the own copy's (sub_826B87B0, BeltLendAlias). The scene,
// its cache, its motion and SOBJ/LIST all see one real game id. The lender: the title the copy was made from (belt=),
// else another free one; never the World Heavyweight belt (its 5009 is the entrances' placeholder id) nor WCW (no belt
// of its own). Chosen once per match at the first getter call; the match's end (the menus) or a new match ends it; never
// online. The table is published whole (one pointer swap) - name lookups come from other threads.

void BeltLendChoose(PPCContext& ctx, uint8_t* base) {  // (g_lend_mutex held)
  LendTable t;
  g_lend_pending = false;
  g_lend_seen_real.clear();
  // who is in the match (its setup's six slots: +8 the superstar x 100 + attire, 51200 none) and the titles at stake
  // (+36, 255 none)
  std::set<uint32_t> people;
  std::set<int> busy = {1, 10};  // (never WHC - 5009 is the placeholder - nor WCW)
  const uint32_t match = Be32(base + 0x82EDEB48);
  constexpr uint32_t kSlots = 432, kSlotSize = 2116;
  for (uint32_t i = 0; match && i < 6; ++i) {
    const uint8_t* slot = base + match + kSlots + i * kSlotSize;
    if (Be32(slot + 8) != 51200) people.insert(Be32(slot + 8) / 100);  // (+8: the superstar id x 100 + the attire)
    if (slot[36] < kStockTitles) busy.insert(slot[36]);
  }
  for (int k = 0; k < kStockTitles; ++k)  // (titles held by anyone in the match)
    for (uint32_t s2 = 0; s2 < 2; ++s2) {
      PPCContext c = ctx;
      c.r3.u64 = uint64_t(k), c.r4.u64 = s2;
      sub_828BD548(c, base);
      static const bool lend_held = std::getenv("SVR2011_TEST_BELT_LEND_HELD") != nullptr;  // (test aid: lend a title held in
      // the match - its champion's own scenes then ask for it during the loan)
      if (people.count(c.r3.u32 & 0xFFFF) && !lend_held) busy.insert(k);
    }
  std::string said;
  for (size_t n = 0; n < g_new.size(); ++n) {
    const NewTitle& nt = g_new[n];
    if (nt.own_ids.empty()) continue;
    int pick = -1;
    if (!busy.count(nt.belt_of)) pick = nt.belt_of;
    static const int kOrder[] = {5, 4, 0, 8, 6, 9, 13, 7, 11};  // (singles titles with the whole set of belt entries)
    static const int kTagOrder[] = {2, 3, 12};
    if (pick < 0)
      for (int k : nt.tag ? std::vector<int>(std::begin(kTagOrder), std::end(kTagOrder)) : std::vector<int>(std::begin(kOrder), std::end(kOrder)))
        if (!busy.count(k)) { pick = k; break; }
    t.lender[n] = pick;
    if (pick >= 0) busy.insert(pick);
    said += fmt::format(" {}->{}", nt.folder, pick);
    if (pick < 0) REXLOG_INFO("[svr2011] belt lend: {} - no free title to borrow from in this match: the game's belt", nt.folder);
  }
  {
    std::string ps, bs;
    for (uint32_t p : people) ps += fmt::format(" {}", p);
    for (int k : busy) bs += fmt::format(" {}", k);
    REXLOG_INFO("[svr2011] belt lend: this match's lenders:{} (people{}; busy titles{})", said.empty() ? " none" : said, ps, bs);
  }
  static const bool belt_log = std::getenv("SVR2011_TEST_BELT_LOG") != nullptr;
  if (belt_log) {
    std::string hs;
    for (int k = 0; k < kStockTitles; ++k) {
      PPCContext c = ctx;
      c.r3.u64 = uint64_t(k), c.r4.u64 = 0;
      sub_828BD548(c, base);
      hs += fmt::format(" {}:{}", k, c.r3.u32 & 0xFFFF);
    }
    std::string ss;
    for (uint32_t i = 0; match && i < 6; ++i) {
      const uint8_t* slot = base + match + kSlots + i * kSlotSize;
      ss += fmt::format(" [{}: +0 {} +8 {} +12 {} +36 {}]", i, Be32(slot), Be32(slot + 8), Be32(slot + 12), slot[36]);
    }
    REXLOG_INFO("[svr2011] belt lend: test - holders{}; slots{}", hs, ss);
  }
  LendPublish(t);
}

// own SOBJ id -> its guest name, made once
uint32_t OwnName(uint32_t own) {
  const auto it = g_own_names.find(own);
  if (it != g_own_names.end()) return it->second;
  const std::string n = "/SOBJ/" + std::to_string(own);
  const uint32_t at = g_memory ? g_memory->SystemHeapAlloc(uint32_t(n.size() + 1)) : 0;
  if (at) std::memcpy(g_memory->TranslateVirtual<char*>(at), n.c_str(), n.size() + 1);
  return g_own_names[own] = at;
}

REX_EXTERN(__imp__sub_827540D8);
REX_EXTERN(__imp__sub_82753F10);
REX_EXTERN(__imp__sub_82753C78);
REX_EXTERN(__imp__sub_82753E40);
void BeltGetter(PPCContext& ctx, uint8_t* base, void (*game)(PPCContext&, uint8_t*), char which) {
  const NewTitle* t = Row(ctx.r3.s32);
  const uint32_t title = ctx.r3.u32, pose = ctx.r4.u32;
  const PPCContext in = ctx;
  static const bool off = std::getenv("SVR2011_TEST_BELT_MAP_OFF") != nullptr;  // (A/B: the copy's own id, as before)
  if (t) ctx.r3.u64 = uint64_t(t->belt_of);
  game(ctx, base);
  const uint32_t stock = ctx.r3.u32;
  int lender = -1;
  if (t && t->belt_band && stock) {
    const uint32_t own = stock / 1000 * 1000 + uint32_t(t->belt_band) * 100 + stock % 100;
    if (t->own_ids.count(own)) {
      if (off) {
        ctx.r3.u64 = own;
      } else {
        std::lock_guard lock(g_lend_mutex);
        if (g_lend_pending && !svr2011::P2POnlineMode()) BeltLendChoose(ctx, base);
        const LendTable* lt = g_lend.load();
        if (g_asked_serial != g_scene_serial) g_asked_own.clear(), g_asked_serial = g_scene_serial;
        g_asked_own.insert(IndexIn(t));
        const auto l = lt ? lt->lender.find(IndexIn(t)) : decltype(lt->lender.end()){};
        if (lt && l != lt->lender.end() && l->second >= 0) {
          lender = l->second;
          PPCContext c = in;
          c.r3.u64 = uint64_t(lender);
          game(c, base);
          const uint32_t lid = c.r3.u32;
          if (lid) {
            ctx.r3.u64 = lid;
            if (!lt->alias.count(lid)) {  // (its file: the own copy's - the table again, whole)
              LendTable nt2 = *lt;
              nt2.alias[lid] = OwnName(own);
              LendPublish(nt2);
            }
          }
        }
      }
    }
  } else if (!t && title < uint32_t(kStockTitles)) {  // (a lender's real title asked for during its loan: a run-in, a
    // manager - this scene shows the own belt; from the next scene on the own title gets the game's belt)
    std::lock_guard lock(g_lend_mutex);
    const LendTable* lt = g_lend.load();
    if (lt)
      for (const auto& [n, l] : lt->lender)
        if (l == int(title) && g_lend_seen_real.insert(l).second) {
          REXLOG_WARN("[svr2011] belt lend: title {} (lent to {}) asked for itself during the loan - the own belt goes back "
                      "to the game's from the next scene", title, n < g_new.size() ? g_new[n].folder : std::string("?"));
          LendTable nt2;
          for (const auto& [n2, l2] : lt->lender) nt2.lender[n2] = l2 == l ? -1 : l2;
          nt2.alias = lt->alias;  // (this scene's loads asked already: its aliases go when the next scene loads)
          for (uint32_t w = 0; w < 4; ++w)  // (the lender's ids: every pose of every getter)
            for (uint32_t pose = 0; pose < 3; ++pose) {
              static void (*const kGetters[4])(PPCContext&, uint8_t*) = {__imp__sub_827540D8, __imp__sub_82753F10,
                                                                         __imp__sub_82753C78, __imp__sub_82753E40};
              PPCContext c = in;
              c.r3.u64 = uint64_t(l), c.r4.u64 = pose;
              kGetters[w](c, base);
              if (c.r3.u32) g_lend_drop.insert(c.r3.u32);
            }
          g_lend_drop_serial = g_scene_serial;
          const bool both = g_asked_serial == g_scene_serial && g_asked_own.count(n);
          if (!both) {  // (the own title isn't in this scene: the real champion's belt is his own from this load on)
            for (uint32_t id : g_lend_drop) nt2.alias.erase(id);
            g_lend_drop.clear();
          }
          REXLOG_INFO("[svr2011] belt lend: title {}'s aliases {} (scene stamp {})", title,
                      both ? "kept for this scene (its own title is in it too)" : "dropped at once", g_scene_serial);
          LendPublish(nt2);
          break;
        }
  }
  // test aid SVR2011_TEST_BELT_LOG=1: each (getter, title, pose) asked and the SOBJ id it gives, once
  static const bool belt_log = std::getenv("SVR2011_TEST_BELT_LOG") != nullptr;
  static std::set<uint64_t> said;
  if (belt_log && said.insert(uint64_t(uint8_t(which)) << 48 | uint64_t(title) << 16 | pose).second)
    REXLOG_INFO("[svr2011] belt {}: title {} pose {} -> SOBJ {} (as {}: {}{})", which, int32_t(title), pose, ctx.r3.u32,
                t ? t->belt_of : int32_t(title), stock, lender >= 0 ? fmt::format(", borrowed from title {}", lender) : "");
}
// A scene's loader state machine sub_827713D8(scene): state 0 (scene+20) loads its objects. A new scene starting to load
// ends the aliases of lenders whose real title was asked for while an earlier scene loaded (BeltGetter).
REX_EXTERN(__imp__sub_827713D8);
REX_HOOK_RAW(sub_827713D8) {
  const uint32_t scene = ctx.r3.u32, state = scene ? Be32(base + scene + 20) : ~0u;
  {
    std::lock_guard lock(g_lend_mutex);
    if (state == 0 && !(scene == g_last_scene && g_last_scene_state == 0)) {
      ++g_scene_serial;
      static const bool belt_log = std::getenv("SVR2011_TEST_BELT_LOG") != nullptr;
      if (belt_log && g_lend.load()) REXLOG_INFO("[svr2011] belt lend: scene {} loads (at {:08X})", g_scene_serial, scene);
      // (the marked ids: once a scene after the one they were marked in starts - its getters ran before its state 0,
      // so that one's state 0 is the first after the mark, the next the second)
      if (!g_lend_drop.empty() && g_scene_serial >= g_lend_drop_serial + 2) {
        if (const LendTable* lt = g_lend.load()) {
          LendTable nt2 = *lt;
          for (uint32_t id : g_lend_drop) nt2.alias.erase(id);
          LendPublish(nt2);
          REXLOG_INFO("[svr2011] belt lend: {} loan id(s) given back as scene {} loads", g_lend_drop.size(), g_scene_serial);
        }
        g_lend_drop.clear();
      }
    }
    g_last_scene = scene, g_last_scene_state = state;
  }
  __imp__sub_827713D8(ctx, base);
}
REX_HOOK_RAW(sub_827540D8) { BeltGetter(ctx, base, __imp__sub_827540D8, 'a'); }
REX_HOOK_RAW(sub_82753F10) { BeltGetter(ctx, base, __imp__sub_82753F10, 'b'); }
REX_HOOK_RAW(sub_82753C78) { BeltGetter(ctx, base, __imp__sub_82753C78, 'c'); }
REX_HOOK_RAW(sub_82753E40) { BeltGetter(ctx, base, __imp__sub_82753E40, 'e'); }

// An object's id as a person carries it: (title, object id, r5) -> the object id to load. Tries poses 0-2 through four
// kinds (sub_827542A0 / 827544A8 / 82754530 / 82754750), the last the belt lookup above. Log only (test aid
// SVR2011_TEST_BELT_LOG=1, each (caller, title, id) once): which of its 6 callers an entrance, a match and a win
// reach, and with which title - a new title's belt was never asked for (runs of 327382d7 / a3cdf502).
REX_EXTERN(__imp__sub_82754A18);
REX_HOOK_RAW(sub_82754A18) {
  static const bool belt_log = std::getenv("SVR2011_TEST_BELT_LOG") != nullptr;
  if (!belt_log) {
    __imp__sub_82754A18(ctx, base);
    return;
  }
  const uint32_t title = ctx.r3.u32, id = ctx.r4.u32 & 0xFFFF, r5 = ctx.r5.u32 & 0xFF, lr = uint32_t(ctx.lr);
  __imp__sub_82754A18(ctx, base);
  static std::set<uint64_t> said;
  if (said.insert(uint64_t(lr) << 40 | uint64_t(title & 0xFF) << 24 | uint64_t(id) << 8 | r5).second)
    REXLOG_INFO("[svr2011] belt carry: caller {:08X} title {} id {} r5 {} -> {}", lr, int32_t(title), id, r5,
                ctx.r3.u32 & 0xFFFF);
}

// The match's title is set: (select, title, 1).
REX_HOOK_RAW(sub_82735910) {
  if (!g_new.empty()) REXLOG_INFO("[svr2011] new titles: the match is for title {}", ctx.r4.s32);
  __imp__sub_82735910(ctx, base);
}


// ---- Universe's loops over titles (svr2011_config.toml's [[midasm_hook]] entries, after the compare with 14): past
// the game's titles the new ones, then out. A guard ("title < 14") lets a new title through.
namespace {
void TitleLoop(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& i) {
  if (g_new.empty()) return;
  if (i.u32 == uint32_t(kStockTitles)) i.u64 = uint64_t(kFirstNew);
  if (i.s32 >= kFirstNew) cr.compare<int32_t>(i.s32, kFirstNew + int32_t(g_new.size()), xer);
}
void TitleGuard(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& i) {
  if (Row(i.s32)) cr.compare<int32_t>(i.s32, kFirstNew + int32_t(g_new.size()), xer);
}
}  // namespace
#define NEW_TITLE_LOOP(a) \
  void NewTitleLoop_##a(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& i) { TitleLoop(cr, xer, i); }
#define NEW_TITLE_GUARD(a) \
  void NewTitleGuard_##a(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& i) { TitleGuard(cr, xer, i); }
NEW_TITLE_LOOP(824AC0BC)
NEW_TITLE_LOOP(8257B3D0)
NEW_TITLE_LOOP(825A6674)
NEW_TITLE_LOOP(825A66B4)
NEW_TITLE_LOOP(825AA954)
NEW_TITLE_LOOP(825AAAF0)
NEW_TITLE_LOOP(825AC8E4)
NEW_TITLE_LOOP(825ADB00)
NEW_TITLE_LOOP(825B4584)
NEW_TITLE_LOOP(825B53E4)
NEW_TITLE_LOOP(825C1FF0)
NEW_TITLE_LOOP(825CA2B0)
NEW_TITLE_GUARD(825ADBE4)

// Universe is asked (its object is made): a Universe title with no holder gets one, as the game's own start with one: of
// the brand, in the roster, holding nothing yet, the best in the title's rank class (lowest id on a tie); again if the
// holder's mod has gone.
REX_EXTERN(__imp__sub_825AC1E8);
REX_HOOK_RAW(sub_825AC1E8) {
  svr2011::NewTitlesCatchUp(ctx, base);
  for (FileCard& f : g_file_cards) FileCardOn(base, f);  // (again: the save may have come in since)
  svr2011::TestTitleCards(base);
  if (g_pick_holders) {
    g_pick_holders = false;
    const auto saved = ctx;
    ctx.r1.u64 -= 256;
    const uint32_t ranks = ctx.r1.u32 + 80;  // (the object being made here, for its rank lists)
    ctx.r3.u64 = ranks;
    __imp__sub_825AC1E8(ctx, base);
    for (size_t k = 0; k < g_new.size(); ++k) {
      NewTitle& t = g_new[k];
      const int brand = UniverseBrand(k);
      // (one whose holder is a superstar mod away keeps it: not given to someone else)
      if (brand < 0 || t.holder[0] != kNoHolder || !t.away[0].empty() || !t.away[1].empty()) continue;
      const uint32_t title = uint32_t(kFirstNew + k);
      ctx.r3.u64 = title;
      sub_825B74D0(ctx, base);
      const uint32_t rank_class = ctx.r3.u32;
      // (of the brand, in the roster, can hold the title, holding nothing of this kind; its points, -1 if not)
      const auto points_of = [&](uint32_t id) -> int64_t {
        ctx.r3.u64 = id;
        sub_828C1288(ctx, base);
        if (ctx.r3.u32 == 0) return -1;
        ctx.r3.u64 = id;
        sub_828B7E70(ctx, base);
        if (ctx.r3.u32 == 0) return -1;
        ctx.r3.u64 = id, ctx.r4.u64 = 1;
        sub_825B75A8(ctx, base);
        if (ctx.r3.u32 == 0) return -1;
        ctx.r3.u64 = id, ctx.r4.u64 = 1;
        sub_828B8038(ctx, base);
        if (brand != 7 && ctx.r3.s32 != brand) return -1;
        ctx.r3.u64 = id, ctx.r4.u64 = title, ctx.r5.u64 = 1;
        sub_828BD9D0(ctx, base);
        if (ctx.r3.u32 == 0) return -1;
        static const uint32_t list = g_memory ? g_memory->SystemHeapAlloc(64) : 0;  // (the titles it holds)
        if (!list) return -1;
        ctx.r3.u64 = id, ctx.r4.u64 = list, ctx.r5.u64 = t.tag ? 1 : 0, ctx.r6.u64 = 0;
        sub_828BDB38(ctx, base);
        if (ctx.r3.s32 != 0) return -1;
        if (rank_class >= 4) return 0;
        ctx.r3.u64 = ranks, ctx.r4.u64 = id, ctx.r5.u64 = rank_class;
        sub_825ADE20(ctx, base);
        return int64_t(ctx.r3.u32 & 0xFFFF);
      };
      int64_t best_points = -1;
      uint32_t best[2] = {kNoHolder, kNoHolder};
      if (t.tag) {
        for (uint32_t team = 0; team < 70; ++team) {  // (the game's tag teams: 270 B, +2 and +4 the first two people)
          ctx.r3.u64 = team;
          sub_828C02C0(ctx, base);
          const uint32_t r = ctx.r3.u32;
          if (!r || (base[r] == 0 && base[r + 1] == 0)) continue;
          const uint32_t a = uint32_t(base[r + 2]) << 8 | base[r + 3], b = uint32_t(base[r + 4]) << 8 | base[r + 5];
          const uint32_t c = uint32_t(base[r + 6]) << 8 | base[r + 7];
          if (a >= 322 || b >= 322 || c != kNoHolder) continue;  // (two people)
          const int64_t pa = points_of(a), pb = pa < 0 ? -1 : points_of(b);
          if (pb >= 0 && pa + pb > best_points) best_points = pa + pb, best[0] = a, best[1] = b;
        }
      } else {
        for (uint32_t id = 0; id < 322; ++id) {
          const int64_t points = points_of(id);
          if (points > best_points) best_points = points, best[0] = id;
        }
      }
      if (best[0] != kNoHolder) {
        t.holder[0] = best[0], t.holder[1] = best[1];
        REXLOG_INFO("[svr2011] new titles: {} starts with holder {} {} ({} points)", t.folder, best[0], best[1], best_points);
      }
    }
    ctx.r3.u64 = ranks;
    sub_825AC248(ctx, base);
    ctx = saved;
  }
  __imp__sub_825AC1E8(ctx, base);
}

// Universe's match screen (sub_824990E8): a title match's picture, from a stack list of 14 by title (r9 + r8): a new
// title has the picture of the title whose belt it carries.
namespace {
int g_panel_title = -1;  // the card panel's title, when a new one (its index in g_new), from the site below
bool g_panel_ours = false;  // (our change on widget 119 to undo)
uint32_t g_panel_box[4] = {}, g_panel_box_of = 0;
uint64_t g_panel_given = 0;
}
void NewTitleArt_824998F8(PPCRegister& r5, PPCRegister& r8, PPCRegister& r9) {
  {
    const NewTitle* t = Row(int64_t(r8.u32) / 4);
    g_panel_title = t ? int(IndexIn(t)) : -1;
    g_panel_given = 0;  // (the game sets the picture object again just after: ours goes back on next)
  }
  if (TitleArtTestId() >= 0) {  // (test aid: the 14 values of the match screen's list - indices or handles?)
    static int logged = 0;
    if (logged++ < 4) ArtDump(g_base_for_sites, fmt::format("match screen list (title {}, r5 {:08X})", int64_t(r8.u32) / 4, r5.u32).c_str(), r9.u32, 14);
  }
  if (const NewTitle* t = Row(int64_t(r8.u32) / 4)) {
    const uint8_t* p = g_base_for_sites + r9.u32 + uint32_t(t->belt_of) * 4;
    r5.u64 = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  }
}

// The card panel (sub_824990E8, from the hub's screen table): a title match's picture is a picture object at +3424
// shown by widget 119 of its layout (*(+272) + 8), set by name from the belt bank (above: a new title gets its belt=
// title's name, so the object is valid). After it: a new title with a picture gets ours on that object once the shared
// slot has it, its shape kept in the box; one without (or not loaded yet) has the widget hidden - never the stock belt
// it is based on. A game title again: the widget as it was.
REX_EXTERN(__imp__sub_824990E8);
REX_HOOK_RAW(sub_824990E8) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_824990E8(ctx, base);
  if (g_new.empty() || !self) return;
  const uint32_t layout = Rd(base, self + 272), widgets = layout ? Rd(base, layout + 8) : 0;
  if (!widgets) return;
  const uint32_t art = widgets + 119 * 256;
  if (g_panel_box_of != art) {
    g_panel_box_of = art, g_panel_ours = false;
    for (int k = 0; k < 4; ++k) g_panel_box[k] = Rd(base, art + (k < 2 ? 4u + k * 4u : 20u + (k - 2) * 4u));
  }
  if (g_panel_title < 0 || size_t(g_panel_title) >= g_new.size()) {
    if (g_panel_ours) PutBox(base, art, g_panel_box), Wr(base, art + 0xD4, 0x3F800000), g_panel_ours = false;
    return;
  }
  const NewTitle& t = g_new[size_t(g_panel_title)];
  const uint32_t want = t.picture_alias ? kTitleRenderFirst + uint32_t(g_panel_title) : 0;
  const uint64_t h = want ? OwnArtHandle(ctx, base, want, "card panel") : 0;
  if (h && g_panel_given != h) {
    const auto saved = ctx;
    ctx.r1.u64 -= 256;
    ctx.r3.u64 = self + 3424, ctx.r4.u64 = h;
    __imp__sub_827023A0(ctx, base);
    ctx = saved;
    g_panel_given = h;
    REXLOG_INFO("[svr2011] new titles: card panel - picture {} shown", want);
  }
  g_panel_ours = true;
  Wr(base, art + 0xD4, h ? 0x3F800000 : 0);
  if (h) FitInBox(base, art, g_panel_box, t.aspect, 0.0f);
  else PutBox(base, art, g_panel_box);
}

REX_EXTERN(__imp__sub_825B2710);
REX_HOOK_RAW(sub_825B2710) {
  const uint32_t k = ctx.r3.u32;
  __imp__sub_825B2710(ctx, base);
  // A played match on a new title: the winner takes it, by the function the game hands a simulated match's title over
  // with (sub_825B7EB0: reads the card's result; a winner already holding it keeps it).
  if (g_new.empty()) return;
  const auto saved = ctx;
  ctx.r1.u64 -= 256;
  const uint32_t list = ctx.r1.u32 + 80;
  ctx.r3.u64 = list;
  sub_825AC1E8(ctx, base);
  ctx.r3.u64 = list, ctx.r4.u64 = k;
  sub_825AC5D0(ctx, base);
  const uint32_t card = ctx.r3.u32;
  if (card && Row(base[card + 1]) && (base[card + 4] & 1)) {
    ctx.r3.u64 = card;
    sub_825B7EB0(ctx, base);
    std::string who;  // (each person: id, result; 1 or 3 a win)
    for (int i = 0; i < base[card + 2] && i < 6; ++i)
      who += fmt::format(" {}:{}", uint32_t(base[card + 16 + i * 12]) << 8 | base[card + 17 + i * 12], int(int8_t(base[card + 21 + i * 12])));
    REXLOG_INFO("[svr2011] new titles: {} after the match:{} - holder {}", Row(base[card + 1])->folder, who, Row(base[card + 1])->holder[0]);
  }
  ctx.r3.u64 = list;
  sub_825AC248(ctx, base);
  ctx = saved;
}

// A show's cards are built (scripts: sub_825C6BD8, with no list of titles to add to): a plain one on one with a new
// title's holder in it can be a defence, one time in two. sub_825B3738 is asked until its job has copied the cards: its
// job is at *(this + 4), and it returns 0 then.
// A one on one made a title's defence: its holder first (person 0), as the game's own title cards have the champion -
// the card panel draws the belt beside the first person. The two people's 12-byte records swap, each side byte
// (+3) staying in its place.
void HolderFirst(uint8_t* base, uint32_t card, uint32_t holder) {
  uint8_t* p0 = base + card + 16;
  uint8_t* p1 = p0 + 12;
  if ((uint32_t(p0[0]) << 8 | p0[1]) == holder || (uint32_t(p1[0]) << 8 | p1[1]) != holder) return;
  const uint8_t s0 = p0[3], s1 = p1[3];
  std::swap_ranges(p0, p0 + 12, p1);
  p0[3] = s0, p1[3] = s1;
}
REX_EXTERN(__imp__sub_825B3738);
REX_HOOK_RAW(sub_825B3738) {
  g_cards_in = true;  // (Universe books from the save's cards: they are in)
  const uint32_t job = Rd(base, ctx.r3.u32 + 4);
  const bool had_job = job && Rd(base, job) != 0;
  __imp__sub_825B3738(ctx, base);
  if (g_new.empty() || !had_job || ctx.r3.u32 != 0) return;
  const auto saved = ctx;
  ctx.r1.u64 -= 256;
  const uint32_t list = ctx.r1.u32 + 80;
  ctx.r3.u64 = list;
  sub_825AC1E8(ctx, base);
  ctx.r3.u64 = list;
  sub_825AC908(ctx, base);
  const uint32_t cards = ctx.r3.u32;
  const bool always = std::getenv("SVR2011_TEST_NEW_TITLE_BOOK") != nullptr;
  std::vector<bool> booked(g_new.size(), false);
  for (uint32_t k = 0; k < cards && k < kCards; ++k) {
    ctx.r3.u64 = list, ctx.r4.u64 = k;
    sub_825AC5D0(ctx, base);
    const uint32_t c = ctx.r3.u32;
    if (always && c) REXLOG_INFO("[svr2011] new titles: test - card {}: rule {} title {} people {} flags {:02X} ids {} {}", k, base[c], base[c + 1], base[c + 2], base[c + 4], uint32_t(base[c + 16]) << 8 | base[c + 17], uint32_t(base[c + 28]) << 8 | base[c + 29]);
    if (!c || base[c + 3] == 2 || (base[c + 4] & 1)) continue;  // (to play, for no title)
    const uint32_t people = base[c + 2];
    const bool singles = base[c] == 0 && people == 2;
    if (!singles && people != 4) continue;
    const uint32_t a = uint32_t(base[c + 16]) << 8 | base[c + 17], b = uint32_t(base[c + 28]) << 8 | base[c + 29];
    for (size_t n = 0; n < g_new.size(); ++n) {
      const NewTitle& t = g_new[n];
      if (booked[n] || UniverseBrand(n) < 0 || t.holder[0] == kNoHolder || !DefendsToday(n)) continue;
      if (t.tag != !singles) continue;
      if (singles) {
        if (t.holder[0] != a && t.holder[0] != b) continue;
      } else {  // (a tag match: both holders, on one side, two people a side)
        int side[2] = {-1, -1}, count[2] = {0, 0};
        for (uint32_t i = 0; i < 4; ++i) {
          const uint32_t id = uint32_t(base[c + 16 + i * 12]) << 8 | base[c + 17 + i * 12];
          const int sd = int(int8_t(base[c + 19 + i * 12]));
          if (id == t.holder[0]) side[0] = sd;
          if (id == t.holder[1]) side[1] = sd;
          ++count[sd & 1];
        }
        if (side[0] < 0 || side[0] != side[1] || count[0] != 2 || count[1] != 2) continue;
      }
      if (CardHasAway(base, c)) break;  // (a superstar mod away on it, or its stand-in: never a defence - asked last)
      booked[n] = true;
      if (!always && ((c >> 3) + a + b + n) % 2) {
        REXLOG_INFO("[svr2011] new titles: {}: no defence on card {} - the dice said no", t.folder, k);
        continue;
      }
      base[c + 1] = uint8_t(kFirstNew + n), base[c + 4] = uint8_t((base[c + 4] | 1) & ~2);  // (a title match, no longer a #1 contender's)
      if (base[c + 5] == 10) base[c + 5] = 0;
      if (singles) HolderFirst(base, c, t.holder[0]);
      REXLOG_INFO("[svr2011] new titles: {} defended on card {}: {} and {}", t.folder, k, a, b);
      break;
    }
  }
  // A custom show's own new title (Extra Universe's CREATE BELT) on its show's night with its holder on none of the
  // show's cards: the game books that show from the brand's roster and may well leave the holder out, so the belt
  // could go weeks undefended. The holder goes into a plain one on one instead - in place of the person of the same
  // kind (a woman for a woman, by her women's points as IsWoman reads them) - and the card is the defence; one night
  // in two, as above. A tag title: not here (no plain tag card is re-cast), logged.
  for (size_t n = 0; n < g_new.size(); ++n) {
    const NewTitle& t = g_new[n];
    if (booked[n] || t.holder[0] == kNoHolder || svr2011::ExtraUniverseNewTitleShowBrand(kFirstNew + int(n)) < 0 ||
        !svr2011::ExtraUniverseNewTitleOnToday(kFirstNew + int(n)))
      continue;
    if (t.tag) {
      REXLOG_INFO("[svr2011] new titles: {}: no defence - its holders aren't booked tonight (a tag title isn't put in)", t.folder);
      continue;
    }
    bool on_card = false;  // (the holder on any card tonight, of any kind: then the game booked him; nothing to do)
    uint32_t pick = 0, pick_k = 0, pick_at = 0;
    const auto woman = [&](uint32_t id) {
      ctx.r3.u64 = list, ctx.r4.u64 = id, ctx.r5.u64 = 3;
      sub_825ADE20(ctx, base);
      return (ctx.r3.u32 & 0xFFFF) > 0;
    };
    const bool holder_woman = woman(t.holder[0]);
    for (uint32_t k = 0; k < cards && k < kCards; ++k) {
      ctx.r3.u64 = list, ctx.r4.u64 = k;
      sub_825AC5D0(ctx, base);
      const uint32_t c = ctx.r3.u32;
      if (!c) continue;
      for (uint32_t i = 0; i < base[c + 2] && i < 6; ++i)
        on_card |= (uint32_t(base[c + 16 + i * 12]) << 8 | base[c + 17 + i * 12]) == t.holder[0];
      if (pick || base[c + 3] == 2 || (base[c + 4] & 1) || base[c] != 0 || base[c + 2] != 2) continue;
      bool away_checked = false, away = false;
      for (uint32_t i : {1u, 0u}) {  // (the second person first: the first is often the show's own pick)
        const uint32_t at = c + 16 + i * 12, id = uint32_t(base[at]) << 8 | base[at + 1];
        if (id < 0x200 && woman(id) == holder_woman) {
          if (!away_checked) away = CardHasAway(base, c), away_checked = true;  // (asked last: the snapshot's ask)
          if (away) break;
          pick = c, pick_k = k, pick_at = at;
          break;
        }
      }
    }
    if (on_card) continue;
    if (!pick) {
      REXLOG_INFO("[svr2011] new titles: {}: no defence - holder {} not booked tonight and no plain one on one to put him in", t.folder, t.holder[0]);
      continue;
    }
    const uint32_t out = uint32_t(base[pick_at]) << 8 | base[pick_at + 1];
    if (!always && ((pick >> 3) + t.holder[0] + n) % 2) {
      REXLOG_INFO("[svr2011] new titles: {}: no defence - holder {} not booked tonight, the dice said no", t.folder, t.holder[0]);
      continue;
    }
    base[pick_at] = uint8_t(t.holder[0] >> 8), base[pick_at + 1] = uint8_t(t.holder[0]);
    base[pick + 1] = uint8_t(kFirstNew + n), base[pick + 4] = uint8_t((base[pick + 4] | 1) & ~2);  // (a title match, no longer a #1 contender's)
    if (base[pick + 5] == 10) base[pick + 5] = 0;
    HolderFirst(base, pick, t.holder[0]);
    REXLOG_INFO("[svr2011] new titles: {}: defence on card {} - holder {} put in for {}", t.folder, pick_k, t.holder[0], out);
  }
  ctx.r3.u64 = list;
  sub_825AC248(ctx, base);
  ctx = saved;
}

// sub_825C1EA0 lists the show's people and the holders of every title in a heap block of 96 B: room for the new titles' too.
void NewTitleList_825C1EF8(PPCRegister& r3) { r3.u64 += uint64_t(g_new.size()) * 4; }

// sub_824AC5B8, a holder's message: the title's text from a table of 14. A new title goes through as the title whose belt it
// carries, and its own name replaces the text.
namespace {
uint32_t g_say_name = 0;
}
void NewTitleSay_824AC5FC(PPCRegister& r30) {
  g_say_name = 0;
  if (const NewTitle* t = Row(r30.s32)) g_say_name = t->guest_name, r30.u64 = uint64_t(t->belt_of);
}
void NewTitleSay_824AC63C(PPCRegister& r11) {
  if (const NewTitle* t = Row(r11.s32)) g_say_name = t->guest_name, r11.u64 = uint64_t(t->belt_of);
}
void NewTitleSay_824AC680(PPCRegister& r30) {
  if (g_say_name) r30.u64 = g_say_name;
}

// Is the title one of Universe's: (title).
REX_EXTERN(__imp__sub_828BDA98);
REX_HOOK_RAW(sub_828BDA98) {
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    ctx.r3.u64 = UniverseBrand(IndexIn(t)) >= 0 ? 1 : 0;
    return;
  }
  // (EDIT CHAMPIONSHIPS' own brand belts: those are Universe's titles then)
  if (const int own = svr2011::ExtraUniverseBeltClass(ctx.r3.u32); own >= 0) {
    ctx.r3.u64 = own != 4 ? 1 : 0;
    return;
  }
  __imp__sub_828BDA98(ctx, base);
}

// A title's rank class, the field of a superstar's Universe record it counts in: (title) -> 0-4.
REX_EXTERN(__imp__sub_825B74D0);
REX_HOOK_RAW(sub_825B74D0) {
  const NewTitle* t = Row(ctx.r3.s32);
  if (t) ctx.r3.u64 = uint64_t(t->like);
  // (EDIT CHAMPIONSHIPS' own brand belts: the class the table has the title in, "none" for a title in no brand)
  if (const int own = t ? -1 : svr2011::ExtraUniverseBeltClass(ctx.r3.u32); own >= 0) {
    ctx.r3.u64 = uint64_t(own);
    return;
  }
  __imp__sub_825B74D0(ctx, base);
}

// Universe's row of a title: (list, title, slot) -> its place in the list at P + 20776 (the title's number one contender).
// A new title's row is beside the save.
REX_EXTERN(__imp__sub_825B6BE0);
REX_HOOK_RAW(sub_825B6BE0) {
  const int64_t k = int64_t(ctx.r4.s32) - kFirstNew;
  if (k >= 0 && k < int64_t(g_new.size())) {
    ctx.r3.u64 = UniverseBrand(size_t(k)) >= 0 ? g_contenders + uint32_t(k) * 4 + (ctx.r5.u32 & 1) * 2 : 0;
    return;
  }
  // (Extra Universe Mode, a custom show's own belts: its rows beside the save, the brands' by the belt table)
  if (const uint32_t row = svr2011::ExtraUniverseOwnRow(ctx.r3.u32, ctx.r4.s32, ctx.r5.u32)) {
    ctx.r3.u64 = row;
    return;
  }
  __imp__sub_825B6BE0(ctx, base);
}

// Universe's rankings screen (sub_8249B208): 4 rows a brand, in fixed widgets, the third with two faces for the tag
// title. The last row carries the new titles of the brand: past it (or back from it) the row shows the next one, the
// cursor stays. Screen: brand +932, mode +940 (0 the list), cursor +56, holders' ids +2988 (the last row's +3004).
// A row picked (sub_8249D4B0) opens the title at +2944.
namespace {
struct RankRow {
  uint32_t self = 0, widgets = 0;
  int pos = 0, last = 0;  // pos 0: the game's own title on the row
  uint32_t stock_label = 0, stock_holder = 0, stock_id = 0;
  std::vector<int> titles;  // this brand's new titles (indices in g_new)
  uint32_t art = 0, art_object = 0, art_box[4] = {};  // (the art widget, its own +220 and box)
  bool art_ours = false;
} g_rank;
uint32_t g_rank_object = 0;
uint64_t g_rank_given = 0;
// Each frame of the rankings (sub_8249B600's hook): the last row on a new title with a picture shows it in the art
// widget, its shape kept in the box, once the shared slot has it; with none (or not loaded yet) the art is hidden, as
// ShowRank leaves it. Back on the game's own title: the widget's own +220 and box.
void RankArtFrame(PPCContext& ctx, uint8_t* base) {
  if (!g_rank.art) return;
  const NewTitle* t = g_rank.pos > 0 && size_t(g_rank.pos) <= g_rank.titles.size() ? &g_new[size_t(g_rank.titles[size_t(g_rank.pos - 1)])] : nullptr;
  const int brand = int(Rd(base, g_rank.self + 932));
  const uint32_t face = g_rank.widgets + (brand == 0 ? 783u : 750u) * 256 + 220;  // (the holder's face: its picture object, the model)
  const uint32_t want = t && t->picture_alias ? kTitleRenderFirst + uint32_t(IndexIn(t)) : 0;
  const uint64_t h = want ? OwnArtHandle(ctx, base, want, "rankings") : 0;
  const bool on = h && OwnArtObject(ctx, base, g_rank_object, g_rank_given, Rd(base, face), h);
  if (on) {
    Wr(base, g_rank.art + 220, g_rank_object), Wr(base, g_rank.art + 0xD4, 0x3F800000);
    FitInBox(base, g_rank.art, g_rank.art_box, t->aspect, 0.0f);
    if (!g_rank.art_ours) REXLOG_INFO("[svr2011] new titles: rankings - picture {} shown", want);
    g_rank.art_ours = true;
  } else if (g_rank.art_ours || t) {
    Wr(base, g_rank.art + 220, g_rank.art_object), PutBox(base, g_rank.art, g_rank.art_box);
    if (t) Wr(base, g_rank.art + 0xD4, 0);
    g_rank.art_ours = false;
  }
}
uint32_t g_none_text = 0;

// (the widgets of the last row: label, holder's name)
uint32_t RankLabel(int brand) { return (brand == 0 ? 0x315u : 0x2F4u) * 256 + 216; }
uint32_t RankHolder(int brand) { return (brand == 0 ? 0x316u : 0x2F5u) * 256 + 216; }

void ShowRank(PPCContext& ctx, uint8_t* base, int pos) {
  g_rank.pos = pos;
  const int brand = int(Rd(base, g_rank.self + 932));
  const uint32_t label = g_rank.widgets + RankLabel(brand), holder = g_rank.widgets + RankHolder(brand);
  const uint32_t art = g_rank.widgets + (brand == 0 ? 0x30Eu : 0x2EDu) * 256;  // (BG_diva, BG_woman)
  if (pos == 0) {
    Wr(base, label, g_rank.stock_label), Wr(base, holder, g_rank.stock_holder);
    Wr(base, g_rank.self + 3004, g_rank.stock_id);
    Wr(base, art + 0xD4, 0x3F800000);
  } else {
    const NewTitle& t = g_new[size_t(g_rank.titles[size_t(pos - 1)])];
    const auto saved = ctx;
    uint32_t name = g_none_text;
    if (t.holder[0] != kNoHolder && t.holder[0] < 322) {
      ctx.r3.u64 = t.holder[0];
      sub_828B6138(ctx, base);
      name = ctx.r3.u32;
      if (t.tag && t.holder[1] != kNoHolder && t.holder[1] < 322 && g_memory) {  // (a tag title: both names on the line)
        const std::string first(reinterpret_cast<const char*>(base + name));
        ctx.r3.u64 = t.holder[1];
        sub_828B6138(ctx, base);
        const std::string both = first + " & " + reinterpret_cast<const char*>(base + ctx.r3.u32);
        static uint32_t text = g_memory->SystemHeapAlloc(160);
        if (text) {
          std::memcpy(base + text, both.c_str(), std::min<size_t>(both.size() + 1, 159));
          base[text + 159] = 0;
          name = text;
        }
      }
    }
    ctx = saved;
    Wr(base, label, t.guest_champion), Wr(base, holder, name);
    Wr(base, g_rank.self + 3004, t.holder[0]);
    Wr(base, art + 0xD4, 0);  // (no art of its own yet)
    // (no holder: the face widget keeps the last picture; the game only ever turns it on)
    if (t.holder[0] == kNoHolder) Wr(base, g_rank.widgets + (brand == 0 ? 783u : 750u) * 256 + 196, 1);
  }
  REXLOG_INFO("[svr2011] new titles: rankings last row, place {} of {}", pos, g_rank.titles.size());
  if (TitleArtTestId() >= 0) ArtDump(base, "rankings art widget", art), RenderManagerDump(base, "rankings");
}
}  // namespace

REX_EXTERN(__imp__sub_8249B208);
REX_HOOK_RAW(sub_8249B208) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8249B208(ctx, base);
  if (g_new.empty() || Rd(base, self + 940) != 0) return;
  const int brand = int(Rd(base, self + 932));
  if (brand != 0 && brand != 1) return;
  std::vector<int> titles;
  for (size_t k = 0; k < g_new.size(); ++k)
    if (UniverseBrand(k) == brand || UniverseBrand(k) == 7) titles.push_back(int(k));
  if (g_rank.self != self)  // (once an opening: test routes stop on it - "pressuntil DOWN new titles: rankings open")
    REXLOG_INFO("[svr2011] new titles: rankings open ({}, {} new titles on its last row)", brand == 0 ? "RAW" : "SmackDown", titles.size());
  const int was = g_rank.self == self ? g_rank.pos : 0;
  g_rank = RankRow();
  g_rank.self = self;
  g_rank.widgets = Rd(base, Rd(base, self + 276) + 8);
  g_rank.titles = titles;
  g_rank.stock_label = Rd(base, g_rank.widgets + RankLabel(brand));
  g_rank.stock_holder = Rd(base, g_rank.widgets + RankHolder(brand));
  g_rank.stock_id = Rd(base, self + 3004);
  g_rank.last = int(Rd(base, self + 56));
  g_rank.art = g_rank.widgets + (brand == 0 ? 0x30Eu : 0x2EDu) * 256;
  g_rank.art_object = Rd(base, g_rank.art + 220);
  for (int k = 0; k < 4; ++k) g_rank.art_box[k] = Rd(base, g_rank.art + (k < 2 ? 4u + k * 4u : 20u + (k - 2) * 4u));
  if (!g_none_text) {
    const auto saved = ctx;
    ctx.r3.u64 = Rd(base, 0x82E3CD48), ctx.r4.u64 = 281;  // ("NONE")
    sub_82153EF8(ctx, base);
    g_none_text = ctx.r3.u32;
    ctx = saved;
  }
  if (was > 0 && size_t(was) <= titles.size()) ShowRank(ctx, base, was);
}

// Each frame (the holders' faces): the cursor moved past the end.
REX_EXTERN(__imp__sub_8249B600);
REX_HOOK_RAW(sub_8249B600) {
  const uint32_t self = ctx.r3.u32;
  if (self == g_rank.self && !g_rank.titles.empty() && Rd(base, self + 940) == 0) {
    const int cursor = int(Rd(base, self + 56)), last = g_rank.last, most = int(g_rank.titles.size());
    int to = cursor;
    if (last == 3 && cursor == 0) {  // (down past the last row)
      if (g_rank.pos < most) ShowRank(ctx, base, g_rank.pos + 1), to = 3;
      else ShowRank(ctx, base, 0);
    } else if (last == 3 && cursor == 2 && g_rank.pos > 0) {  // (up, on the row)
      ShowRank(ctx, base, g_rank.pos - 1), to = 3;
    } else if (last == 0 && cursor == 3) {  // (up past the first)
      ShowRank(ctx, base, most);
    }
    if (to != cursor) Wr(base, self + 56, uint32_t(to));
    g_rank.last = to;
  }
  ctx.r3.u64 = self;
  __imp__sub_8249B600(ctx, base);
  if (self == g_rank.self && !g_new.empty()) RankArtFrame(ctx, base);
}

// The picked title's page is filled (from +2944).
REX_EXTERN(__imp__sub_8249CAC8);
REX_HOOK_RAW(sub_8249CAC8) {
  const uint32_t self = ctx.r3.u32;
  if (self == g_rank.self && g_rank.pos > 0 && Rd(base, self + 56) == 3)
    Wr(base, self + 2944, uint32_t(kFirstNew + g_rank.titles[size_t(g_rank.pos - 1)]));
  __imp__sub_8249CAC8(ctx, base);
}

// A row picked: on the last row, the new title.
REX_EXTERN(__imp__sub_8249D4B0);
REX_HOOK_RAW(sub_8249D4B0) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8249D4B0(ctx, base);
  if (self == g_rank.self && g_rank.pos > 0 && Rd(base, self + 56) == 3) {
    const int k = g_rank.titles[size_t(g_rank.pos - 1)];
    Wr(base, self + 2944, uint32_t(kFirstNew + k));
    Wr(base, g_rank.widgets + 0x239D8, g_new[size_t(k)].guest_name);  // (the header)
    REXLOG_INFO("[svr2011] new titles: rankings opens {}", g_new[size_t(k)].folder);
  }
}

// A holder, read from the save: (title, slot).
REX_HOOK_RAW(sub_8243B0A8) {
  if (const NewTitle* t = Row(ctx.r3.s32)) {
    ctx.r3.u64 = t->holder[ctx.r4.u32 & 1];
    return;
  }
  __imp__sub_8243B0A8(ctx, base);
}

namespace {


// Test aid SVR2011_TEST_NEW_TITLES: the game's table in the log; =<id>: that superstar given the first new title
// through the game's own accessor, read back through the others.
void TestCheck(PPCContext& ctx, uint8_t* base) {
  const auto saved = ctx;
  const auto call = [&](void (*fn)(PPCContext&, uint8_t*), uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    ctx.r3.u64 = a, ctx.r4.u64 = b, ctx.r5.u64 = c;
    fn(ctx, base);
    return ctx.r3.u32;
  };
  for (int i = 0; i < kStockTitles; ++i) {
    const uint8_t* r = base + kTable + i * 16;
    REXLOG_INFO("[svr2011] new titles test: table {}: a {} b {} c {} kind {} order {} | holders {} {} in play {} universe {} class {}", i, Be32(r), Be32(r + 4), Be32(r + 8),
                r[12], int(int8_t(r[13])), call(sub_828BD548, uint32_t(i), 0, 0), call(sub_828BD548, uint32_t(i), 1, 0), call(sub_828C22E0, uint32_t(i)),
                call(sub_828BDA98, uint32_t(i)), call(sub_825B74D0, uint32_t(i)));
  }
  if (!g_new.empty()) {
    const char* v = std::getenv("SVR2011_TEST_NEW_TITLES");
    const uint32_t id = uint32_t(std::strtoul(v, nullptr, 10));
    if (id) {
      ctx.r3.u64 = kFirstNew, ctx.r4.u64 = id, ctx.r5.u64 = 0;
      sub_828BD5B8(ctx, base);
    }
    const uint32_t h = call(sub_828BD548, kFirstNew, 0, 1);
    const uint32_t h2 = call(sub_8243B0A8, kFirstNew, 0);
    REXLOG_INFO("[svr2011] new titles test: title {} holder {} / {} tag {} in play {}", kFirstNew, h, h2, call(sub_828BD508, kFirstNew),
                call(sub_828C22E0, kFirstNew));
  }
  ctx = saved;
}

}  // namespace
