// EDIT UNIVERSE in the WWE Universe hub (universe_edit.h).
//
// The hub's left menu is five ready-made arrangements in its layout: groups 6-10 ("universemenu01" - "05"), one for
// each top item being open - MATCHES (SELECT MATCH, CUSTOM MATCH), SCHEDULE, RANKINGS (RAW, SMACKDOWN), NEWS, MY WWE
// (SUPERSTARS, TEAMS). Group 1 has a sprite per arrangement; the one whose hidden flag (+196) is 0 is drawn. The
// cursor runs down all the rows in turn and wraps from TEAMS to SELECT MATCH.
//
// A sprite is 256 bytes: +4 x, +8 y (in its group), +20 width, +24 height, +196 hidden; a text sprite has its
// text at +216 (a C string) and its colour at +200 / +204 / +208 (dimmed while the cursor is in the right panel).
// In MY WWE's arrangement (group 10): 0-3 the other items' bars, 4-6 the open item's frame (top, middle, bottom),
// 7 / 8 the two rows' bars, 9 / 10 the selected row's bar, 11-15 the items' texts, 16 / 17 the rows' texts.
//
// A group is drawn through its "set" record (the record a set sprite points at with +192): +76 its sprite count,
// +112 its sprites. The game writes the groups' own sprites every frame (which arrangement shows, a list's texts),
// so ours are never put into them: each frame a set record is pointed at a longer copy of our own - the game's
// sprites, changed where we want, then ours - and pointed back at the start of the next frame's pass, with whatever
// the game wrote into the copy meanwhile carried over. The sprites and the set records are blocks of the layout's;
// none is freed by itself.
//
//  - the left menu, closed: EDIT UNIVERSE's bar and text under the game's menu;
//  - open (DOWN from TEAMS): in the copy MY WWE's rows and frame are hidden and its bar drawn closed; under it the
//    open EDIT UNIVERSE: frame, title, five rows;
//  - the right panel: with the cursor on TEAMS the game shows its team list, drawn by another layout (root + 136,
//    "team management"): group 2 is its frame with the teams' pictures (sprites 3-7), group 3 the title over the list
//    (sprite 1 the belts, 2 the name), group 11 the list - 0 its heading, 1-4 the scroll bar, 6-16 the eleven rows'
//    backgrounds, 17-27 the selected row's bar, 28-38 the rows' numbers, 39-49 their texts. While the cursor is in
//    EDIT UNIVERSE the copies of those show our page: the game's texts and pictures hidden, ours added.
#include "universe_edit.h"

#include "extra_universe.h"
#include "universe_watch.h"
#include "superstar_mods.h"
#include "menu_hooks.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/memory.h>

namespace svr2011 {
namespace {

constexpr uint32_t kRoot = 0x82EDE628;
constexpr uint32_t kRec = 256;
constexpr int kRows = 6;
const char* const kTitle = "EDIT UNIVERSE";
const char* const kRowText[kRows] = {"EDIT SCHEDULE", "EDIT SHOWS", "EDIT CHAMPIONSHIPS", "EDIT CUTSCENES", "EDIT BRANDS", "RESET UNIVERSE"};
// CREATE: a second heading of ours, above EDIT UNIVERSE (EXTRA_UNIVERSE.md 31). One row for now.
constexpr int kCreateRows = 8;
constexpr int kMenuShown = 7;  // (rows in sight in the left menu's open heading: more scroll - an eighth would reach the ticker)
const char* const kCreateTitle = "CREATE";
const char* const kCreateText[kCreateRows] = {"CREATE SHOW", "CREATE TOURNAMENT", "TOURNAMENTS", "CREATE PAY-PER-VIEW", "CREATE BELT", "CREATE RIVALRY", "RIVALRIES", "CREATE DIVISION"};

rex::memory::Memory* g_memory = nullptr;
std::atomic<bool> g_active{false};  // the cursor is in EDIT UNIVERSE
bool g_wait_release = false;
int g_row = 0;
int g_menu = 0;             // (the heading the cursor is in: 0 CREATE, 1 EDIT UNIVERSE)
int g_creating = 0;         // (the keyboard is up for a new thing's name: 1 CREATE SHOW's, 2 CREATE TOURNAMENT's)
// CREATE TOURNAMENT (page 30: NAME, SHOW, TITLE, PRIZE, SIZE, QUALIFYING, START) and TOURNAMENTS (page 31: the
// bracket - its first row the tournament, then this stage's people pair by pair; 32: "cancel it?")
struct NewTour {
  std::string name;
  int show = 0, title = 0, prize = 0, size = 4;
  bool qualifying = false;
};
NewTour g_new_tour;
std::vector<ExtraShow> g_tour_shows;   // (the weekly shows a tournament can be on)
// (CREATE RIVALRY, page 50: a name, a show, two of its superstars, the final's match; RIVALRIES, page 51 / 52)
struct NewRivalry {
  std::string name;
  int show = 0, a = 0, b = 1, rule = 0;
  bool women = false, for_title = false;
};
NewRivalry g_new_riv;
// (CREATE DIVISION: page 62 the divisions and NEW DIVISION, 63 "remove?", 60 a division's rows, 61 its members)
ExtraDivision g_div;
std::string g_div_was;  // (the division's name before: "" a new one)
int g_div_show = 0, g_div_title_at = 0, g_div_row = 0, g_div_person = 0;
std::vector<ExtraShow> g_div_shows;
std::vector<ExtraDivision> g_divs;
std::vector<ExtraRank> g_div_people;
std::string g_div_message;
std::vector<ExtraRank> g_riv_people;
std::vector<ExtraRivalry> g_rivs;
int g_riv_row = 0;
std::string g_riv_message;
struct FinalRule {
  int rule;
  const char* name;
};
// (the game's one-on-one rules a final can be: docs/MATCH_TYPES_RESEARCH.md)
constexpr FinalRule kFinalRules[] = {{0x00, "ONE ON ONE"},   {0x4D, "EXTREME RULES"},    {0x3C, "STEEL CAGE"}, {0x31, "HELL IN A CELL"},
                                     {0x3B, "LAST MAN STANDING"}, {0x37, "LADDER"},      {0x48, "TLC"},        {0x44, "TABLE"},
                                     {0x29, "FIRST BLOOD"},  {0x51, "INFERNO"},          {0x36, "IRON MAN"}};
constexpr int kFinalRuleCount = int(sizeof(kFinalRules) / sizeof(kFinalRules[0]));
std::string DivShowKey() {
  if (g_div_show >= int(g_div_shows.size())) return "raw";
  const ExtraShow& show = g_div_shows[size_t(g_div_show)];
  return show.stock.empty() ? "show:" + show.folder : show.stock;
}
// (a division's titles on its show: the base brand's world, mid-card and women's - both brands' for Superstars - a show's
// own belt in a place it has one; the women's are every third)
std::vector<int> DivTitles() {
  std::vector<int> out;
  const std::array<int, 8> belts = ExtraUniverseTitles();
  const int b = g_div_show < int(g_div_shows.size()) ? g_div_shows[size_t(g_div_show)].base : 1;
  for (int brand = 1; brand <= 2; ++brand)
    if (b == brand || b == 4) out.insert(out.end(), {belts[size_t(brand - 1) * 4], belts[size_t(brand - 1) * 4 + 2], belts[size_t(brand - 1) * 4 + 3]});
  if (g_div_show < int(g_div_shows.size()) && g_div_shows[size_t(g_div_show)].stock.empty() && out.size() == 3) {
    const std::array<int, 4> own = ExtraUniverseShowBelts(g_div_shows[size_t(g_div_show)].folder);
    static const int kPlaceOf[3] = {0, 2, 3};
    for (size_t i = 0; i < 3; ++i)
      if (own[size_t(kPlaceOf[i])] >= 0) out[i] = own[size_t(kPlaceOf[i])];
  }
  return out;
}
std::string RivShowKey() {
  if (g_new_riv.show >= int(g_tour_shows.size())) return "raw";
  const ExtraShow& show = g_tour_shows[size_t(g_new_riv.show)];
  return show.stock.empty() ? "show:" + show.folder : show.stock;
}
std::string g_tour_message;            // (why START did not make it)
// (CREATE BELT, page 40: one of the player's shows on RAW or SmackDown, a place, a title no brand or show uses)
std::vector<ExtraShow> g_belt_shows;
int g_belt_show = 0, g_belt_place = 0, g_belt_title = -1;
std::string g_belt_message;
std::vector<ExtraTournament> g_tours;
int g_tour_at = 0, g_tour_row = 0;
bool g_from_create = false; // (the show's page was opened by CREATE SHOW: B goes back there)
std::vector<ExtraLook> g_looks;  // (a custom show's LOOK row: the looks to pick from, read as its page opens)
int g_show_day = -1, g_show_day_was = -1;  // (a custom show's DAY row: -1 not on the schedule, 0 Monday .. 6 Sunday)
// a page open (the cursor in the right panel): 0 EDIT SCHEDULE, 2 EDIT CHAMPIONSHIPS, 4 RESET UNIVERSE (the
// question); -1 none
std::array<int, 8> g_belts{};  // (EDIT CHAMPIONSHIPS: the brands' belts being edited)
// EDIT SHOWS: page 1 the list of shows (its last row NEW SHOW), page 10 one show's rows (BASE SHOW, ARENA)
std::vector<ExtraShow> g_shows;
ExtraShow g_show;                     // (the one being edited)
std::vector<std::string> g_show_arena_mods;  // (the arena mods it can go back to: the one it came with)
int g_list_row = 0;
// (48 E: EDIT CUTSCENES - page 3: every show and its CUTSCENES switch; the shows as the page opened and as changed)
std::vector<ExtraShow> g_cut_shows, g_cut_was;
int g_cut_row = 0;
// (the PAY-PER-VIEW page's twelve events, in the Universe year's order - it starts in month 3: whose night each is)
std::array<std::string, 12> g_ppv{}, g_ppv_was{}, g_ppv_name{};
std::array<std::string, 12> g_ppv_own{}, g_ppv_own_was{};  // (an event's typed name, "" the game's own)
int PpvMonth(int row) { return (3 + row) % 12; }
std::vector<ExtraPerson> g_people;    // (EDIT CHAMPIONSHIPS -> DIVISIONS, page 20: the roster with each one's division)
int g_person_row = 0;
std::vector<ExtraRank> g_ranks;       // (EDIT CHAMPIONSHIPS -> RANKINGS, page 21: a singles title's ranking)
int g_rank_title = 0;                 // (the title looked at)
int g_rank_row = 0;                   // (0 the SHOW row, 1 the TITLE row, then the ranking's lines)
std::vector<std::string> g_rank_sets; // (the SHOW row: whose order - ExtraUniverseRankSets)
int g_rank_set = 0;
constexpr int kListRows = 9;          // (shows on the screen at a time; then NEW SHOW)
int g_page = -1;
int g_page_row = 0;
int g_champ_place = 0;
// (49, 6b: a custom show's BRAND row - its own brand or the base show's; as the page opened, as changed)
bool g_show_brand = false, g_show_brand_was = false;
bool ShowIsBrand(const std::string& folder) {
  const std::vector<std::string> own = ExtraUniverseBrandShows();
  return !folder.empty() && std::find(own.begin(), own.end(), folder) != own.end();
}
// (48 B: EDIT CHAMPIONSHIPS opened from EDIT SHOW's CHAMPIONSHIPS row - back to the show's page after, its row and
// "changed" as they were: the two pages share g_page_row and g_page_changed)
bool g_champ_from_show = false, g_show_changed_kept = false;  // (48, the drafts: EDIT SHOW's CHAMPIONSHIPS row - the place shown: 0 WORLD, 1 SINGLES, 2 TAG TEAM, 3 WOMEN)
std::array<std::string, 7> g_tokens;  // (EDIT SCHEDULE: the seven days' choices being edited)
std::vector<std::string> g_choices;
bool g_page_changed = false;
std::string g_reset_note;  // (RESET UNIVERSE, page 6: the backup's name, or why nothing was reset)
bool g_reset_done = false;
bool g_saving = false;  // (the hub's own save started - RESET UNIVERSE: the hub is left when it is done)
bool g_save_leaves = false;  // (true: RESET UNIVERSE's - the hub is left after the save; false: EDIT BRANDS' - it stays)
bool g_brands_changed = false;  // (EDIT BRANDS: a move made since the page opened - saved when it is left)
std::chrono::steady_clock::time_point g_save_started_at{};
int g_leave_frames = 0;  // (after a reset: B for the game, so the hub is left - it books the first show when entered again)
// EDIT BRANDS (EXTRA_UNIVERSE.md 46): page 70 a brand's members (row 0 the brand), 71 ADD SUPERSTAR (everyone else,
// marked ones moved by START), 72 "move the partner too?"
std::vector<ExtraBrandPerson> g_brand_people;
int g_brand_tab = 0, g_brand_row = 0, g_pick_row = 0;
std::vector<int> g_pick_marked;
std::string g_brand_msg;
int g_ask_id = -1, g_ask_tab = 0;
std::vector<int> g_ask_partners;
// (the brands' tabs - EXTRA_UNIVERSE.md 49: 0 RAW, 1 SMACKDOWN, 2 ECW - the third brand - then the custom shows that are
// brands of their own (6b), the last FREE AGENTS; +17 0, 1, 2, 2 (and the side file's folder), 6)
std::vector<std::pair<std::string, std::string>> g_custom_brands;  // (folder, name - as the page opened)
int BrandCount() { return 4 + int(g_custom_brands.size()); }
int TabValue(int tab) { return tab <= 1 ? tab : tab == BrandCount() - 1 ? 6 : 2; }
std::string TabFolder(int tab) { return tab >= 3 && tab < BrandCount() - 1 ? g_custom_brands[size_t(tab - 3)].first : std::string(); }
std::string TabName(int tab) {
  if (tab >= 3 && tab < BrandCount() - 1) {
    std::string n = g_custom_brands[size_t(tab - 3)].second;
    for (char& ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    return n;
  }
  return tab == 0 ? "RAW" : tab == 1 ? "SMACKDOWN" : tab == 2 ? "ECW" : "FREE AGENT";
}
bool InTab(const ExtraBrandPerson& p, int tab) { return p.brand == TabValue(tab) && (TabValue(tab) != 2 || p.folder == TabFolder(tab)); }
// (the third brand's show on its card: off / superstars / show:<folder>; as the page opened, as changed)
std::string g_third_show, g_third_show_was;
// (48 C, the drafts: page 73 the brands' cards - RAW, SMACKDOWN, FREE AGENTS, then SAVE CHANGES and BACK - in front of
// page 70; 74 the save question. The moves of this visit, (id, the brand before), to undo them on NO.)
int g_brands_row = 0;
bool g_brand_keep_row = false;
std::vector<std::tuple<int, int, std::string>> g_brand_undo;  // (id, the brand before, its custom brand's folder before)
int g_release_tab = -1;  // (75: "release <brand>'s members?" - the tab asked about)
std::string BrandUpper(std::string t) {
  for (char& ch : t) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  return t;
}
const char* BrandName(int b) { return b == 0 ? "RAW" : b == 1 ? "SMACKDOWN" : b == 2 ? "ECW" : b == 6 ? "FREE AGENT" : "OTHER"; }
std::vector<int> BrandMembers(int tab) {  // (indexes into g_brand_people)
  std::vector<int> out;
  for (size_t i = 0; i < g_brand_people.size(); ++i)
    if (InTab(g_brand_people[i], tab)) out.push_back(int(i));
  return out;
}
std::vector<int> BrandOthers(int tab) {
  std::vector<int> out;
  for (size_t i = 0; i < g_brand_people.size(); ++i)
    if (!InTab(g_brand_people[i], tab)) out.push_back(int(i));
  return out;
}
ExtraBrandPerson* BrandPerson(int id) {
  for (ExtraBrandPerson& p : g_brand_people)
    if (p.id == id) return &p;
  return nullptr;
}
// One move: refused for a champion going to the free agents (his rule); written at once otherwise. -> moved
// (EDIT BRANDS' one way to move a superstar. A new brand rule - who may not go where - goes here: set g_brand_msg and
// return false. MY WWE's own BRAND page has its own check, in UniverseEditTick's BRAND page block.)
bool BrandMove(uint8_t* base, ExtraBrandPerson& who, int tab) {
  const int brand = TabValue(tab);
  const std::string folder = TabFolder(tab);
  if ((brand == 6 || brand == 2) && who.title >= 0) {  // (49: a RAW / SmackDown title's holder stays off ECW and the custom brands too)
    g_brand_msg = BrandUpper(who.name) + " HOLDS THE " + ExtraUniverseTitleName(who.title) + ": VACATE OR MOVE IT FIRST.";
    REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS - {} ({}) holds title {}: not to {}", who.name, who.id, who.title, brand == 6 ? std::string("the free agents") : TabName(tab));
    return false;
  }
  g_brand_undo.push_back({who.id, who.brand, who.folder});
  ExtraUniverseSetBrand(base, who.id, brand);
  if (who.folder != folder) ExtraUniverseSetBrandFolder(who.id, folder);
  who.brand = brand, who.folder = folder;
  g_brands_changed = true;
  g_brand_msg = BrandUpper(who.name) + " NOW " + TabName(tab) + ".";
  if (!folder.empty()) REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS - {} ({}) to the custom brand {}", who.name, who.id, folder);
  return true;
}
uint32_t g_layout = 0;
uint16_t g_pad_was = 0;
std::chrono::steady_clock::time_point g_repeat_at{}, g_step_at{};

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
void WrF(uint8_t* p, float v) {
  uint32_t u;
  std::memcpy(&u, &v, 4);
  Wr32(p, u);
}
float RdF(const uint8_t* p) {
  const uint32_t u = Rd32(p);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// ---- a group drawn from a longer copy of our own
// (The drawing of every page of ours - EXTRA_UNIVERSE_ADDONS.md 2. A frame: Release (the frame before put back), then
// Begin(copy, the game's set record) - the game's sprites copied into our buffer - change them, Add / AddText more
// sprites copied from any of the game's records (another group's too: a record is 256 bytes, kRec), End - the set
// record pointed at our copy. The look stays the game's because every sprite is one of the game's. A new kind of
// drawing: a new entry in the enum and in g_copies, with its room.)
struct Copy {
  uint32_t room = 0;    // (sprites the buffer holds)
  uint32_t buffer = 0;  // (guest memory)
  bool on = false;
  uint32_t set = 0, at = 0, count = 0;  // (the set record; the game's sprites and their number)
  uint32_t used = 0;                    // (sprites in the copy now)
  std::vector<uint8_t> shown;           // (the game's part as we left it: what differs later, the game wrote)
};
enum { kMenu, kFrame, kHead, kList, kBar, kBanner, kPicker, kSSHead, kCopies };
Copy g_copies[kCopies] = {{24 + 26}, {13 + 2}, {3 + 2}, {51 + 64}, {15 + 2}, {2 + 2}, {31 + 16}, {20 + 2}};  // (the list's: 11 labels, 11 values, 2 help, the heading,
                                                                                         // 11 numbers - or a form's parts, 48 D)

// The game's sprites back in the set record; what the game wrote into our copy goes into its own.
void Release(uint8_t* base, Copy& c) {
  if (!c.on) return;
  const uint8_t* ours = base + c.buffer;
  for (uint32_t i = 0; i < c.count * kRec; ++i)
    if (ours[i] != c.shown[i]) base[c.at + i] = ours[i];
  Wr32(base + c.set + 76, c.count);
  Wr32(base + c.set + 112, c.at);
  c.on = false;
}
// The copy started: the game's sprites of the set (to be changed, and added to with Add). False: not as expected.
bool Begin(uint8_t* base, Copy& c, uint32_t set, uint32_t expect_count) {
  if (!c.buffer) c.buffer = g_memory->SystemHeapAlloc(c.room * kRec);
  const uint32_t count = set ? Rd32(base + set + 76) : 0, at = set ? Rd32(base + set + 112) : 0;
  if (!c.buffer || !at || !count || count >= c.room || (expect_count && count != expect_count)) return false;
  c.set = set, c.at = at, c.count = count, c.used = count;
  std::memcpy(base + c.buffer, base + at, size_t(count) * kRec);
  return true;
}
// One more sprite in the copy: a copy of `from`, shown, at height y. -> its address
uint32_t Add(uint8_t* base, Copy& c, uint32_t from, float y) {
  const uint32_t to = c.buffer + (c.used < c.room ? c.used++ : c.room - 1) * kRec;
  std::memcpy(base + to, base + from, kRec);
  WrF(base + to + 8, y);
  Wr32(base + to + 196, 0);
  return to;
}
uint32_t AddText(uint8_t* base, Copy& c, uint32_t from, float y, uint32_t string, float light) {
  const uint32_t to = Add(base, c, from, y);
  Wr32(base + to + 216, string);
  WrF(base + to + 200, light), WrF(base + to + 204, light), WrF(base + to + 208, light);
  return to;
}
void End(uint8_t* base, Copy& c) {
  c.shown.assign(base + c.buffer, base + c.buffer + size_t(c.count) * kRec);
  Wr32(base + c.set + 76, c.used);
  Wr32(base + c.set + 112, c.buffer);
  c.on = true;
}

// ---- texts in guest memory
uint32_t Text(const char* s) {
  const uint32_t at = g_memory->SystemHeapAlloc(uint32_t(std::strlen(s) + 1));
  if (at) std::strcpy(g_memory->TranslateVirtual<char*>(at), s);
  return at;
}
uint32_t g_title_text = 0;
// (48 C: the open page's action phrases for the button bar - "X: ADD SUPERSTAR" - taken from its help; one at a
// time when they don't fit together)
std::vector<std::string> g_bar_hint;
std::array<uint32_t, kRows> g_row_text{};
uint32_t g_create_title_text = 0;
std::array<uint32_t, kCreateRows> g_create_text{};
constexpr uint32_t kPoolText = 96;
std::array<uint32_t, 39> g_pool{};  // (+ 38: a form's title strip, 48 D)  // (the page's title; eleven labels, eleven values, two help lines; the banner's name;
                                   // the list's heading; eleven numbers)
// A text for a sprite (+216): slot i of the pool, rewritten each frame. The slots: 0 the page's title, 1-11 the labels,
// 12-22 the values, 23-24 the help lines, 25 the banner's name, 26 the list's heading, 27-37 the numbers (MY WWE's
// BRAND tiles reuse 28-), 38 a form's title strip. A page drawing more texts: grow g_pool and give them new slots.
uint32_t PoolText(uint8_t* base, int i, const std::string& text) {
  if (!g_pool[size_t(i)]) g_pool[size_t(i)] = g_memory->SystemHeapAlloc(kPoolText);
  if (!g_pool[size_t(i)]) return 0;
  std::strncpy(reinterpret_cast<char*>(base + g_pool[size_t(i)]), text.c_str(), kPoolText - 1);
  base[g_pool[size_t(i)] + kPoolText - 1] = 0;
  return g_pool[size_t(i)];
}

}  // namespace

void InstallUniverseEdit(rex::memory::Memory* memory, rex::input::InputSystem*) { g_memory = memory; }

bool UniverseEditHubUp() { return g_layout != 0; }

bool UniverseEditHoldsInput() { return false; }  // (the pad is taken in the tick, as the game reads it)

std::chrono::steady_clock::time_point g_list_seen_at{};  // (the MATCHES list last seen on screen)
// A frame of the hub (EXTRA_UNIVERSE_ADDONS.md 2): the hub found, our copies released; MY WWE's BRAND page; the pad -
// one `else if (g_page == N)` block a page; the left menu's rows; the right panel's rows (`prow` / `g_page`), then
// its drawing - a list, a form (form_page), a question (question_page) or a draft page (draft_page).
// The pages (g_page): 0 schedule; 1 shows, 10 a show, 11 delete it?, 12 save it?; 2 championships, 13 save them?;
// 20 divisions (titles), 21 rankings; 3 cutscenes; 4-6 reset; 30 create tournament, 31 tournaments, 32 cancel it?;
// 40 create belt; 50 create rivalry, 51 rivalries, 52 end it?; 60 a division, 61 its members, 62 divisions, 63 remove
// it?; 70 a brand's members, 71 add superstar, 72 move the partner?, 73 the brands' cards, 74 save them?, 75 release?
void UniverseEditTick(uint8_t* base, uint8_t* pad_state, void* guest_context) {
  using namespace rex::input;
  if (!ExtraUniverseOption() || !g_memory) return;
  ExtraUniversePageTick(guest_context, base);  // (more than 8 matches: LT / RT's page change, at once)
  if (pad_state) UniverseWatchPad(uint16_t(pad_state[4] << 8 | pad_state[5]));  // (player 1's buttons as the game reads them: WATCH's Y)
  auto rd = [&](uint32_t a) { return Rd32(base + a); };
  const uint32_t root = rd(kRoot), layout = root ? rd(root + 128) : 0, groups = layout ? rd(layout + 12) : 0;
  auto group = [&](uint32_t g, uint32_t* count) {
    *count = groups ? rd(groups + g * 12) : 0;
    return groups ? rd(groups + g * 12 + 4) : 0;
  };
  uint32_t n1 = 0;
  const uint32_t flags = group(1, &n1);
  // (the hub's layout: group 1 has the six "universemenu" sprites)
  const bool hub = flags && n1 == 6 && std::memcmp(base + flags + 80, "universemenu01", 14) == 0;
  if (!hub || layout != g_layout) {  // (gone, or another one: nothing of ours is in it)
    for (Copy& c : g_copies) c.on = false;
    g_page = -1;
    g_layout = hub ? layout : 0;
    if (hub) REXLOG_INFO("[svr2011] universe edit: the hub's menu found (layout {:08X})", layout);
    // Test aid SVR2011_TEST_SET_BRAND=<id>:<brand>,... (48, item 6 step 0): once, when the hub is first found, those
    // superstars' brand byte (+17) set - the third brand's value 2 (MY WWE's ECW logo) - to see what the game books.
    // Test aid SVR2011_TEST_ROSTER_DUMP=<file> (item 6 step 0): the roster records (512 x 260 from 0x82E407C0) written
    // once when the hub is found - to find a woman's mark in them.
    if (static bool dump_done = false; hub && !dump_done)
      if (const char* file = std::getenv("SVR2011_TEST_ROSTER_DUMP")) {
        dump_done = true;
        if (std::FILE* f = std::fopen(file, "wb")) {
          std::fwrite(base + 0x82E407C0u, 1, 512 * 260, f);
          std::fclose(f);
        }
        REXLOG_INFO("[svr2011] universe edit: test - roster records written to {}", file);
      }
    // Test aid SVR2011_TEST_SET_HOLDER=<title>:<id> (49, 6c): once, when the hub is found, that superstar the title's
    // holder in the save's table (save + 0x7CD70, u16 a title) - a champion on a page the route reaches.
    if (static bool holder_done = false; hub && !holder_done)
      if (const char* h = std::getenv("SVR2011_TEST_SET_HOLDER"); h && std::strchr(h, ':')) {
        holder_done = true;
        const int title = std::atoi(h), id = std::atoi(std::strchr(h, ':') + 1);
        if (const uint32_t save = Rd32(base + 0x82E407B4u); save && title >= 0 && title < 14 && id > 0 && id < 0x200) {
          uint8_t* q = base + save + 0x7CD70 + uint32_t(title) * 4;
          q[0] = uint8_t(id >> 8), q[1] = uint8_t(id);
          REXLOG_INFO("[svr2011] universe edit: test - title {} held by {}", title, id);
        }
      }
    if (static bool set_done = false; hub && !set_done)
      if (const char* list = std::getenv("SVR2011_TEST_SET_BRAND")) {
        set_done = true;
        for (const char* at = list; *at;) {
          const int id = std::atoi(at), brand = std::strchr(at, ':') ? std::atoi(std::strchr(at, ':') + 1) : -1;
          if (id > 0 && brand >= 0) {
            ExtraUniverseSetBrand(base, id, brand);
            REXLOG_INFO("[svr2011] universe edit: test - brand of {} set to {}", id, brand);
          }
          const char* next = std::strchr(at, ',');
          at = next ? next + 1 : at + std::strlen(at);
        }
      }
    if (!hub) {
      g_active = false;
      return;
    }
  }
  for (Copy& c : g_copies) Release(base, c);
  ExtraUniverseFillMatches(guest_context, base);  // (more matches a show: once the day's cards are booked)
  ExtraUniverseTestPairs(guest_context, base);

  // Test aid SVR2011_TEST_UNIVERSE_FIND_STRING=<text>: once, the string ids (0-40000) whose text
  // holds it - to find a label's id.
  if (static const char* find = std::getenv("SVR2011_TEST_UNIVERSE_FIND_STRING"); find && guest_context) {
    static bool done = false;
    if (!done) {
      done = true;
      std::string want = find;
      for (char& ch : want) ch = char(std::toupper(static_cast<unsigned char>(ch)));
      for (uint32_t id = 0; id <= 40000; ++id) {
        std::string t = GameString(*static_cast<PPCContext*>(guest_context), base, id);
        std::string u = t;
        for (char& ch : u) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (!t.empty() && u.find(want) != std::string::npos) REXLOG_INFO("[svr2011] universe edit: test - string {} = \"{}\"", id, t);
      }
    }
  }
  // Test aid SVR2011_TEST_UNIVERSE_STRINGS=<from>-<to>[,<from>-<to>...]: once, those strings as text and as bytes
  // (to see what a pay-per-view's name strings are made of: a logo mark and words).
  if (static const char* list = std::getenv("SVR2011_TEST_UNIVERSE_STRINGS"); list && guest_context) {
    static bool done = false;
    if (!done) {
      done = true;
      for (const char* at = list; *at;) {
        char* end = nullptr;
        const uint32_t from = uint32_t(std::strtoul(at, &end, 10));
        const uint32_t to = *end == '-' ? uint32_t(std::strtoul(end + 1, &end, 10)) : from;
        for (uint32_t id = from; id <= to && id < from + 200; ++id) {
          const std::string t = GameString(*static_cast<PPCContext*>(guest_context), base, id);
          std::string hex;
          for (const char ch : t) hex += fmt::format("{:02X} ", static_cast<unsigned char>(ch));
          REXLOG_INFO("[svr2011] universe edit: test - string {} = \"{}\" [{}]", id, t, hex);
        }
        at = *end == ',' ? end + 1 : end;
        if (end == at && *at) break;
      }
    }
  }
  int open = -1;  // the game's open item: 0 MATCHES ... 4 MY WWE
  for (int i = 0; i < 5; ++i)
    if (rd(flags + uint32_t(i) * kRec + 196) == 0) open = open < 0 ? i : 5;
  if (open < 0 || open > 4) return;  // (none, or two: between screens)
  // ---- MY WWE's BRAND page (EXTRA_UNIVERSE.md 49, 6c): the game's six logos (RAW 0, SMACKDOWN 1, ECW 2, LEGENDS 4,
  // WCW 5, WWE 6 in the roster's +17) and, under them, a tile a custom brand - Y moves our mark along them, X joins
  // the marked one (+17 = 2 and extra_brands.txt). The game's cursor and A stay the game's. A champion the game's ECW
  // logo took is put back (the rule of EDIT BRANDS); a superstar the game's logos moved leaves his custom brand.
  // The page: MY WWE's layout (root + 132), its group 2's "SS_brand" shown; its logos are group 24, drawn by that
  // sprite's set; the superstar's name: group 3's "font001_name".
  bool picker_up = false;
  {
    static std::vector<std::pair<std::string, std::string>> customs;  // (folder, name - read as the page opens)
    static int mark = -1, watched_id = -1, watched_brand = -1;
    static std::string message;
    static uint16_t pad_was = 0;
    const uint32_t my = rd(root + 132), mgroups = my && rd(my) == rd(layout) ? rd(my + 12) : 0;
    const uint32_t g2 = mgroups && rd(mgroups + 2 * 12) == 17 ? rd(mgroups + 2 * 12 + 4) : 0;
    uint32_t ss_brand = 0;
    for (uint32_t i = 0; g2 && i < 17 && !ss_brand; ++i)
      if (std::memcmp(base + g2 + i * kRec + 96, "SS_brand", 9) == 0) ss_brand = g2 + i * kRec;
    picker_up = open == 4 && ss_brand && rd(ss_brand + 196) == 0 && rd(mgroups + 24 * 12) == 31;
    // (watched while a superstar's page of MY WWE is up - the game's A may close the logos as it writes)
    const bool superstar_page = open == 4 && mgroups && rd(mgroups + 3 * 12) == 20;
    if (!picker_up) mark = -1;
    if (!superstar_page) {
      customs.clear();
      watched_id = -1, watched_brand = -1, message.clear();
    } else {
      if (customs.empty()) {
        const std::vector<std::string> own = ExtraUniverseBrandShows();
        for (const ExtraShow& sh : ExtraUniverseShows())
          if (sh.stock.empty() && std::find(own.begin(), own.end(), sh.folder) != own.end()) customs.push_back({sh.folder, sh.name});
      }
      // the superstar: his name on the page, his record by it
      std::string name;
      if (rd(mgroups + 3 * 12) == 20) {
        const uint32_t g3 = rd(mgroups + 3 * 12 + 4);
        for (uint32_t i = 0; i < 20; ++i)
          if (std::memcmp(base + g3 + i * kRec + 96, "font001_name", 13) == 0 && rd(g3 + i * kRec + 216)) {
            const uint8_t* t = base + rd(g3 + i * kRec + 216);
            const bool wide = t[0] == 0 && t[1] != 0;
            for (int k = 0; k < 40; ++k) {
              const char ch = char(wide ? t[k * 2 + 1] : t[k]);
              if (!ch || (wide && t[k * 2])) break;
              name += char(std::toupper(static_cast<unsigned char>(ch)));
            }
          }
      }
      static std::vector<ExtraBrandPerson> people;
      static std::string people_for;
      if (people_for != name) people = ExtraUniverseBrandPeople(guest_context, base), people_for = name;
      ExtraBrandPerson* who = nullptr;
      for (ExtraBrandPerson& q : people) {
        std::string u = q.name;
        for (char& ch : u) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (u == name) who = &q;
      }
      if (who) {
        const int now = ExtraUniverseBrandByte(base, who->id);
        if (watched_id != who->id) watched_id = who->id, watched_brand = now, message.clear();
        else if (now != watched_brand) {
          if (now == 2 && who->title >= 0) {  // (the game's ECW logo for a champion: put back)
            ExtraUniverseSetBrand(base, who->id, watched_brand);
            message = BrandUpper(who->name) + " HOLDS THE " + ExtraUniverseTitleName(who->title) + ": VACATE OR MOVE IT FIRST";
            REXLOG_INFO("[svr2011] universe edit: MY WWE's BRAND page - {} ({}) holds title {}: the ECW logo refused, back to {}", who->name, who->id, who->title, watched_brand);
          } else {
            if (!who->folder.empty()) ExtraUniverseSetBrandFolder(who->id, std::string()), who->folder.clear();
            REXLOG_INFO("[svr2011] universe edit: MY WWE's BRAND page - {} ({}) {} -> {} by the game's logos", who->name, who->id, watched_brand, now);
            watched_brand = now, message.clear();
          }
        }
        // Y / X (player 1's pad, as the game reads it)
        const uint16_t pad = pad_state ? uint16_t(pad_state[4] << 8 | pad_state[5]) : 0;
        const uint16_t hit = picker_up ? uint16_t(pad & ~pad_was) : 0;
        pad_was = pad;
        if (!customs.empty() && (hit & X_INPUT_GAMEPAD_Y)) mark = (mark + 1) % int(customs.size()), message.clear();
        if (!customs.empty() && mark >= 0 && (hit & X_INPUT_GAMEPAD_X)) {  // (49, polish: X after Y has marked a tile)
          const int at = mark;
          if (who->title >= 0) {  // (as the game's own rule for its other logos: a champion stays on RAW / SmackDown)
            message = BrandUpper(who->name) + " HOLDS THE " + ExtraUniverseTitleName(who->title) + ": VACATE OR MOVE IT FIRST";
            REXLOG_INFO("[svr2011] universe edit: MY WWE's BRAND page - {} ({}) holds title {}: the custom brand refused", who->name, who->id, who->title);
          } else {
            ExtraUniverseSetBrand(base, who->id, 2);
            ExtraUniverseSetBrandFolder(who->id, customs[size_t(at)].first);
            who->brand = 2, who->folder = customs[size_t(at)].first, watched_brand = 2;
            message = BrandUpper(who->name) + " NOW " + BrandUpper(customs[size_t(at)].second);
            REXLOG_INFO("[svr2011] universe edit: MY WWE's BRAND page - {} ({}) to the custom brand {}", who->name, who->id, customs[size_t(at)].first);
          }
          mark = at;
        }
        // the bar: what Y / X do, or what was done
        if (picker_up) g_bar_hint.clear();
        if (!picker_up) {
        } else if (!message.empty()) g_bar_hint.push_back(message);
        else if (!customs.empty()) g_bar_hint = mark >= 0 ? std::vector<std::string>{"X: JOIN " + BrandUpper(customs[size_t(mark)].second), "Y: NEXT CUSTOM BRAND"}
                                                          : std::vector<std::string>{"Y: CUSTOM BRANDS"};
        if (picker_up && who->brand == 2 && !who->folder.empty() && message.empty())
          for (const auto& c : customs)
            if (c.first == who->folder) g_bar_hint.insert(g_bar_hint.begin(), "MY WWE'S BRAND: " + BrandUpper(c.second));
      }
      // (the superstar's banner - group 3, drawn by one of group 2's sets: a custom brand's member has the ECW logo
      // there, the brand's +17; its name in the logo's place instead)
      if (who && who->brand == 2 && !who->folder.empty() && rd(mgroups + 3 * 12) == 20) {
        const uint32_t g3 = rd(mgroups + 3 * 12 + 4);
        uint32_t head_set = 0, ecw = 0, name_sprite = 0;
        for (uint32_t i = 0; g2 && i < 17 && !head_set; ++i)
          if (const uint32_t set = rd(g2 + i * kRec + 192); set && !(set & 3) && (set >> 24) == (g3 >> 24) && rd(set + 112) == g3) head_set = set;
        for (uint32_t i = 0; i < 20; ++i) {
          if (std::memcmp(base + g3 + i * kRec + 96, "brandlogo_ECW", 14) == 0) ecw = i;
          if (std::memcmp(base + g3 + i * kRec + 96, "font001_name", 13) == 0) name_sprite = i;
        }
        std::string show;
        for (const auto& cb : customs)
          if (cb.first == who->folder) show = cb.second;
        Copy& h = g_copies[kSSHead];
        if (head_set && ecw && name_sprite && !show.empty() && rd(g3 + ecw * kRec + 196) == 0 && Begin(base, h, head_set, 20)) {
          Wr32(base + h.buffer + ecw * kRec + 196, 1);
          for (char& ch : show) ch = char(std::toupper(static_cast<unsigned char>(ch)));
          const uint32_t t = AddText(base, h, h.at + name_sprite * kRec, RdF(base + g3 + ecw * kRec + 8), PoolText(base, 31, show), 1.0f);
          WrF(base + t + 4, RdF(base + g3 + ecw * kRec + 4) - 37.0f), WrF(base + t + 20, 110.0f);
          End(base, h);
        }
      }
      // the page: the game's logos moved up a little, the tiles of the custom brands under them
      Copy& c = g_copies[kPicker];
      if (picker_up && !customs.empty() && Begin(base, c, rd(ss_brand + 192), 31)) {
        auto mv = [&](uint32_t i, float y, float h) {
          WrF(base + c.buffer + i * kRec + 8, y);
          if (h > 0) WrF(base + c.buffer + i * kRec + 24, h);
        };
        for (uint32_t i : {3u, 4u, 5u, 10u, 11u, 12u, 17u, 18u, 19u, 24u, 25u, 26u}) mv(i, 148.0f, i < 17 ? 42.0f : 0.0f);
        for (uint32_t i : {6u, 7u, 8u, 13u, 14u, 15u, 20u, 21u, 22u, 27u, 28u, 29u}) mv(i, 194.0f, i < 17 ? 42.0f : 0.0f);
        for (uint32_t i : {9u, 16u, 23u, 30u}) mv(i, 228.0f, 0.0f);
        const int count = int(customs.size()), first = std::clamp(mark - 2, 0, std::max(0, count - 3));
        for (int k = first; k < count && k < first + 3; ++k) {
          const float x = 63.0f + 102.0f * float(k - first), y = 253.0f;
          // (49, polish: our mark is the TEAMS forms' blue bar - wideuse14_06 of the TEAMS layout's group 15, as the drafts'
          // buttons - behind the tile, only once Y has been pressed: the game's cursor is its red frame)
          if (k == mark) {
            const uint32_t teams = rd(root + 136), tgroups = teams && rd(teams) == rd(layout) ? rd(teams + 12) : 0;
            const uint32_t g15 = tgroups && rd(tgroups + 15 * 12) == 22 ? rd(tgroups + 15 * 12 + 4) : 0;
            if (g15 && std::memcmp(base + g15 + 5 * kRec + 96, "wideuse14_06", 13) == 0) {
              const uint32_t to = c.buffer + (c.used < c.room ? c.used++ : c.room - 1) * kRec;
              std::memcpy(base + to, base + g15 + 5 * kRec, kRec);
              WrF(base + to + 4, x), WrF(base + to + 8, y), WrF(base + to + 20, 100.0f), WrF(base + to + 24, 22.0f);
              Wr32(base + to + 196, 0);
            }
          }
          const uint32_t tile = Add(base, c, c.at + 3 * kRec, y);
          WrF(base + tile + 4, x), WrF(base + tile + 24, 20.0f);
          // (the show's picture, left in the tile: its calendar tile's stand-in texture from the hub's bank, drawn by a
          // copy of the hub's picture sprite - as the drafts' pages; none - the name alone)
          const std::string pic = ExtraUniverseShowPictureName(customs[size_t(k)].first);
          uint32_t pic_obj = 0;
          uint32_t n12 = 0;
          const uint32_t g12 = group(12, &n12);
          const uint32_t model = g12 && n12 > 1 && std::memcmp(base + g12 + kRec + 96, "dummy_BG", 9) == 0 ? g12 + kRec : 0;
          if (!pic.empty() && model && rd(model + 220) && guest_context) {
            static std::map<std::string, uint32_t> objs;
            static uint32_t objs_of = 0;
            if (objs_of != layout) objs_of = layout, objs.clear();
            if (const auto it = objs.find(pic); it != objs.end()) pic_obj = it->second;
            else pic_obj = objs[pic] = ExtraUniverseBankHas(guest_context, base, rd(root + 228), pic.c_str())
                                           ? ExtraUniversePicture(guest_context, base, rd(model + 220), rd(root + 228), pic.c_str()) : 0;
          }
          if (pic_obj) {
            const uint32_t to = c.buffer + (c.used < c.room ? c.used++ : c.room - 1) * kRec;
            std::memcpy(base + to, base + model, kRec);
            WrF(base + to + 4, x - 30.0f), WrF(base + to + 8, y), WrF(base + to + 20, 34.0f), WrF(base + to + 24, 17.0f);
            for (uint32_t q = 0; q < 4; ++q) WrF(base + to + 40 + 4 * q, 1.0f);
            Wr32(base + to + 196, 0), Wr32(base + to + 220, pic_obj);
          }
          std::string n = customs[size_t(k)].second;
          for (char& ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
          const uint32_t t = AddText(base, c, c.at + 23 * kRec, y, PoolText(base, 28 + (k - first), n), 1.0f);
          WrF(base + t + 4, pic_obj ? x + 16.0f : x), WrF(base + t + 20, pic_obj ? 58.0f : 92.0f);
          WrF(base + t + 12, RdF(base + t + 12) * 0.7f), WrF(base + t + 16, RdF(base + t + 16) * 0.7f);
        }
        End(base, c);
      }
    }
  }
  // Pick the winner's hint in the button bar, while MATCHES is open: a text of our own after the game's prompts.
  // The bar is group 84 of the layout at the root's +52; its prompts are drawn by the game through the group's
  // "font000_button" sprite (no string of its own) - ours is a copy of that sprite with a string, further right.
  {  // (the bar's set, found on any of the hub's screens: MATCHES' hint, and our pages' action hint - 48 C)
    const uint32_t bar = rd(root + 52), bgroups = bar && rd(bar) == rd(layout) ? rd(bar + 12) : 0;
    const uint32_t recs = bgroups && rd(bgroups + 84 * 12) == 15 ? rd(bgroups + 84 * 12 + 4) : 0;
    static uint32_t bar_set = 0, bar_set_of = 0;  // (the group's set record: the one whose sprites are the group's)
    if (recs && bar_set_of != recs && std::memcmp(base + recs + 8 * kRec + 96, "font000_button", 15) == 0) {
      bar_set_of = recs, bar_set = 0;
      for (uint32_t g = 0; g < 160 && !bar_set; ++g) {
        const uint32_t count = rd(bgroups + g * 12), at = rd(bgroups + g * 12 + 4);
        if (!at || !count || count > 512 || (at & 3) || (at >> 26) != (bar >> 26)) continue;
        for (uint32_t i = 0; i < count && !bar_set; ++i) {
          const uint32_t set = rd(at + i * kRec + 192);
          if (set && !(set & 3) && (set >> 26) == (bar >> 26) && rd(set + 112) == recs && rd(set + 76) == 15) bar_set = set;
        }
      }
      REXLOG_INFO("[svr2011] universe edit: the button bar's set {}", bar_set ? "found" : "not found - no pick the winner hint");
    }
    Copy& c = g_copies[kBar];
    static const bool bar_log = std::getenv("SVR2011_TEST_UNIVERSE_EDIT_LOG") != nullptr;
    if (bar_log && recs) {  // (test aid: the bar's button pictures' records when they change - what shows / hides X)
      static std::array<uint8_t, 3 * 96> was{};
      static int lines = 0;
      std::array<uint8_t, 3 * 96> now{};
      for (uint32_t i = 0; i < 3; ++i) {
        std::memcpy(now.data() + i * 96, base + recs + i * kRec, 64);
        std::memcpy(now.data() + i * 96 + 64, base + recs + i * kRec + 192, 32);
      }
      if (now != was && lines < 12) {
        ++lines;
        was = now;
        std::string hex;
        for (uint32_t i = 0; i < 3; ++i) {
          hex += fmt::format(" | {}:", i);
          for (uint32_t k = 0; k < 96; k += 4) hex += fmt::format(" {:X}", Rd32(now.data() + i * 96 + k));
        }
        REXLOG_INFO("[svr2011] universe edit: test - bar pictures (a, b, x: +0..+60, +192..+220){}", hex);
      }
    }
    // (only on the match list, where the bar offers X - SIMULATE. MATCHES' own two rows are the hub's group 6: their
    // texts are sprites 16 SELECT MATCH and 17 CUSTOM MATCH. In the list the game dims CUSTOM MATCH's text and
    // keeps SELECT MATCH's at full colour - seen in the log; the rows' bars and the button bar's own records do
    // not differ between the two steps.)
    uint32_t n6 = 0;
    const uint32_t g6 = group(6, &n6);
    const bool on_list = g6 && n6 == 20 && std::memcmp(base + g6 + 16 * kRec + 96, "font000_01", 11) == 0 &&
                         RdF(base + g6 + 16 * kRec + 200) > 0.9f && RdF(base + g6 + 17 * kRec + 200) < 0.9f;
    if (on_list) g_list_seen_at = std::chrono::steady_clock::now();  // (the pad's A on the list: more than 8 matches)
    else if (std::chrono::steady_clock::now() - g_list_seen_at > std::chrono::seconds(1)) ExtraUniversePickClear();
    UniverseWatchListSeen(on_list);  // (the match list on screen again: no Universe match on its way - universe_watch.h)
    if (bar_log && g6 && n6 == 20) {  // (test aid: MATCHES' rows, bars and texts when they change - list or not)
      static std::string was;
      static int lines = 0;
      std::string now;
      for (const uint32_t i : {7u, 8u, 9u, 10u, 16u, 17u})
        now += fmt::format(" | {}: hidden {} rgba {:.2f} {:.2f} {:.2f} {:.2f} text {:.2f}", i, rd(g6 + i * kRec + 196), RdF(base + g6 + i * kRec + 40),
                           RdF(base + g6 + i * kRec + 44), RdF(base + g6 + i * kRec + 48), RdF(base + g6 + i * kRec + 52), RdF(base + g6 + i * kRec + 200));
      if (now != was && lines < 16) {
        ++lines;
        was = now;
        REXLOG_INFO("[svr2011] universe edit: test - MATCHES rows{}", now);
      }
    }
    if ((g_active || picker_up) && !g_bar_hint.empty() && bar_set && bar_set_of == recs && Begin(base, c, bar_set, 15)) {
      // (a page of ours: its action hint after the game's prompts, as the pick's hint; more than fit take turns, 3 s
      // each - each text made once, kept by its words)
      static std::map<std::string, uint32_t> hints;
      const size_t n = g_bar_hint.size();
      const size_t turn = n ? size_t((std::chrono::steady_clock::now().time_since_epoch() / std::chrono::seconds(3)) % int64_t(n)) : 0;
      uint32_t& t = hints[g_bar_hint[turn]];
      if (!t) t = Text(g_bar_hint[turn].c_str());
      const uint32_t from = c.at + 8 * kRec;
      const uint32_t at = AddText(base, c, from, RdF(base + from + 8), t, 1.0f);
      WrF(base + at + 4, 405.0f);
      End(base, c);
    } else if (open == 0 && !g_active && on_list && bar_set && bar_set_of == recs && Begin(base, c, bar_set, 15)) {
      // (the bar's text sprite is right-aligned: its x is where the text ends - test aid SVR2011_TEST_EDIT_HINT_X)
      static const float hint_x = [] {
        const char* e = std::getenv("SVR2011_TEST_EDIT_HINT_X");
        return e ? float(std::atof(e)) : 405.0f;
      }();
      static uint32_t hint = 0;
      if (!hint) hint = Text("LB/RB + X: PICK WINNER");
      // (more than 8 matches: where the page is - "LT/RT: MATCHES 9-16 (PAGE 2/3)" - before the pick's hint;
      // each text made once, kept by its words)
      static std::map<std::string, uint32_t> page_hints;
      const std::string pages = ExtraUniversePageHint(base);
      uint32_t shown = hint;
      // (the bar has room for one of them after the game's prompts: the two take turns, 3 s each)
      const bool pages_turn = (std::chrono::steady_clock::now().time_since_epoch() / std::chrono::seconds(3)) % 2 == 0;
      if (!pages.empty() && pages_turn) {
        uint32_t& t = page_hints[pages];
        if (!t) t = Text(pages.c_str());
        shown = t;
      }
      // (a wrestler chosen with LB / RB - report 31066d: "X: <NAME> WINS", in place of both while chosen - X with or
      // without a shoulder takes the choice. The bar has room for the stock hint's 22 letters between SIMULATE and
      // the logo: a longer one is drawn smaller, down to 0.6, and a name past that is cut short)
      float scale = 1.0f;
      constexpr size_t kFits = 23, kMost = 36;  // (letters at full size; at 0.6 - seen: 37 at 0.65 touched SIMULATE)
      if (std::string name = ExtraUniversePickHint(guest_context, base, kFits - 8, kMost - 8); !name.empty()) {
        for (char& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        const std::string text = "X: " + name + " WINS";
        if (text.size() > kFits) scale = std::max(0.6f, float(kFits) / float(text.size()));
        uint32_t& t = page_hints[text];
        if (!t) t = Text(text.c_str());
        shown = t;
      }
      const uint32_t from = c.at + 8 * kRec;
      const uint32_t t = AddText(base, c, from, RdF(base + from + 8), shown, 1.0f);
      WrF(base + t + 4, hint_x);
      if (scale < 1.0f) WrF(base + t + 12, RdF(base + t + 12) * scale), WrF(base + t + 16, RdF(base + t + 16) * scale);
      End(base, c);
    }
  }
  uint32_t nw = 0;
  const uint32_t wwe = group(10, &nw);
  if (!wwe || nw < 18) return;
  // the cursor on TEAMS with the left menu in charge: its selected bar shown, the menu's texts at full colour
  const bool at_teams = open == 4 && rd(wwe + 10 * kRec + 196) == 0 && RdF(base + wwe + 11 * kRec + 200) > 0.9f;
  if (g_active && open != 4) g_active = false, g_page = -1;  // (the game moved on by itself)
  static const bool log = std::getenv("SVR2011_TEST_UNIVERSE_EDIT_LOG") != nullptr;
  if (log) {
    static int was = -1;
    const int state = open * 1000 + (at_teams ? 100 : 0) + (g_active ? 10 : 0) + (g_page + 1);
    if (state != was) REXLOG_INFO("[svr2011] universe edit: test - open item {}, on TEAMS {}, ours {}, page {}", open, at_teams, g_active.load(), g_page);
    was = state;
  }

  // Test aid (SVR2011_TEST_IMAGE_DATA=<file>): the game image's data - 82000000 up to its code at 82150000, where
  // the classes' function tables are - written to a file once, for reading the hub's classes from. Only pages the
  // runtime says are mapped and readable; the others as zeros. (The hub root's own words were compared between
  // "left menu in charge", "in a page" and "the keyboard up" in a run: nothing but ticker text differs, so the
  // root - a sprite task, table 8205F030 - does not hold who has the pad. EXTRA_UNIVERSE.md 30.8)
  static const char* const image_file = std::getenv("SVR2011_TEST_IMAGE_DATA");
  static bool image_done = false;
  if (image_file && !image_done) {
    image_done = true;
    constexpr uint32_t kFrom = 0x82000000, kTo = 0x82150000, kPage = 0x1000;
    std::vector<uint8_t> data(kTo - kFrom, 0);
    uint32_t pages = 0;
    for (uint32_t at = kFrom; at < kTo; at += kPage) {
      auto* heap = g_memory->LookupHeap(at);
      uint32_t protect = 0;
      if (!heap || !heap->QueryProtect(at, &protect) || !(protect & rex::memory::kMemoryProtectRead)) continue;
      std::memcpy(data.data() + (at - kFrom), base + at, kPage);
      ++pages;
    }
    if (std::FILE* f = std::fopen(image_file, "wb")) {
      std::fwrite(data.data(), 1, data.size(), f);
      std::fclose(f);
    }
    REXLOG_INFO("[svr2011] universe edit: test - image data, {} pages of {} written to {}", pages, (kTo - kFrom) / kPage, image_file);
  }

  // ---- the controller, as the game just read it (XINPUT_STATE, big-endian: buttons at +4, the left stick at +8)
  if (pad_state) {
    uint16_t pad = uint16_t(pad_state[4] << 8 | pad_state[5]);
    const int16_t lx = int16_t(pad_state[8] << 8 | pad_state[9]), ly = int16_t(pad_state[10] << 8 | pad_state[11]);
    if (ly > 16000) pad |= X_INPUT_GAMEPAD_DPAD_UP;
    if (ly < -16000) pad |= X_INPUT_GAMEPAD_DPAD_DOWN;
    if (lx > 16000) pad |= X_INPUT_GAMEPAD_DPAD_RIGHT;
    if (lx < -16000) pad |= X_INPUT_GAMEPAD_DPAD_LEFT;
    // (a name being typed - EDIT SHOWS' Y: the game's keyboard has the pad; ours waits for its text)
    if (ExtraUniverseTyping()) {
      std::string typed;
      if (ExtraUniverseTyped(guest_context, base, &typed)) {
        if (g_creating == 4) {  // (CREATE DIVISION: a name - its page; cancelled - nothing)
          g_creating = 0;
          if (!typed.empty()) {
            g_div = ExtraDivision{};
            g_div.name = typed;
            g_div_was.clear();
            g_div_show = 0, g_div_title_at = 0, g_div_person = 0;
            const std::vector<int> titles = DivTitles();
            g_div.title = titles.empty() ? 0 : titles[0];
            g_div.show = DivShowKey();
            g_div_people = ExtraUniverseRivalryPeople(guest_context, base, g_div.show, false, false);
            g_div_message.clear();
            g_page = 60, g_page_row = 1;
            REXLOG_INFO("[svr2011] universe edit: CREATE DIVISION \"{}\" - its page ({} superstars)", typed, g_div_people.size());
          } else {
            REXLOG_INFO("[svr2011] universe edit: CREATE DIVISION - cancelled, nothing made");
          }
        } else if (g_creating == 3) {  // (CREATE RIVALRY: a name - its page; cancelled - nothing)
          g_creating = 0;
          if (!typed.empty()) {
            g_new_riv = NewRivalry{};
            g_new_riv.name = typed;
            g_tour_shows.clear();
            for (const ExtraShow& show : ExtraUniverseShows())
              if (show.stock != "ppv") g_tour_shows.push_back(show);
            g_riv_people = ExtraUniverseRivalryPeople(guest_context, base, RivShowKey(), false);
            g_riv_message.clear();
            g_page = 50, g_page_row = 1;
            REXLOG_INFO("[svr2011] universe edit: CREATE RIVALRY \"{}\" - its page ({} superstars)", typed, g_riv_people.size());
          } else {
            REXLOG_INFO("[svr2011] universe edit: CREATE RIVALRY - cancelled, nothing made");
          }
        } else if (g_creating == 2) {  // (CREATE TOURNAMENT: a name - its page; cancelled - nothing)
          g_creating = 0;
          if (!typed.empty()) {
            g_new_tour = NewTour{};
            g_new_tour.name = typed;
            g_tour_shows.clear();
            for (const ExtraShow& show : ExtraUniverseShows())
              if (show.stock != "ppv") g_tour_shows.push_back(show);
            g_belts = ExtraUniverseTitles();
            g_new_tour.title = g_belts[0];
            g_tour_message.clear();
            g_page = 30, g_page_row = 1;
            REXLOG_INFO("[svr2011] universe edit: CREATE TOURNAMENT \"{}\" - its page", typed);
          } else {
            REXLOG_INFO("[svr2011] universe edit: CREATE TOURNAMENT - cancelled, nothing made");
          }
        } else if (g_creating) {  // (CREATE SHOW: a name - the show is made and its page opened; cancelled - nothing)
          g_creating = 0;
          if (!typed.empty()) {
            const std::string made = ExtraUniverseNewShow(base, typed);
            g_shows = ExtraUniverseShows();
            for (const ExtraShow& show : g_shows)
              if (!made.empty() && show.folder == made) {
                g_show = show;
                g_show_arena_mods.clear();
                g_show_day = g_show_day_was = -1;
                g_show_brand = g_show_brand_was = false;
                g_looks = ExtraUniverseLooks(g_show.folder);
                g_page = 10, g_page_row = 0, g_page_changed = false, g_from_create = true;
              }
            REXLOG_INFO("[svr2011] universe edit: CREATE SHOW \"{}\" - {}", typed, made.empty() ? "not possible" : made);
          } else {
            REXLOG_INFO("[svr2011] universe edit: CREATE SHOW - cancelled, nothing made");
          }
        } else if (!typed.empty() && g_page == 10 && g_show.stock.empty() && typed != g_show.name) {
          g_show.name = typed, g_page_changed = true;
        } else if (!typed.empty() && g_page == 60) {
          g_div.name = typed;
        } else if (!typed.empty() && g_page == 50) {
          g_new_riv.name = typed;
        } else if (!typed.empty() && g_page == 30) {
          g_new_tour.name = typed;
        } else if (!typed.empty() && g_page == 40 && g_belt_show < int(g_belt_shows.size())) {
          const int has = ExtraUniverseShowBelts(g_belt_shows[size_t(g_belt_show)].folder)[size_t(g_belt_place)];
          if (has >= 0) ExtraUniverseSetBeltName(has, typed), g_belt_message = "NAMED.";  // (an own belt's name)
        } else if (!typed.empty() && g_page == 10 && g_show.stock == "ppv" && g_page_row >= 1) {
          g_ppv_own[size_t(PpvMonth(g_page_row - 1))] = typed;  // (an event's name)
        }
        g_wait_release = true;
        // (the press that closed the keyboard - B, START - is still down: the hub under it must not get it too.
        // Seen: a cancel with B also took the hub back to the main menu.)
        std::memset(pad_state + 4, 0, 12);
      }
      g_pad_was = pad;
      goto pad_done;  // (the page stays drawn behind the keyboard: without it the game's own TEAMS list showed)
    }
    const bool take = g_active || g_wait_release || (at_teams && (pad & X_INPUT_GAMEPAD_DPAD_DOWN));
    const auto now = std::chrono::steady_clock::now();
    constexpr uint16_t kMove = X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN | X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT;
    uint16_t pressed = uint16_t(pad & ~g_pad_was);
    // (a step at most every 150 ms: the pad is read more than once a frame, and not every reading has it)
    if ((pressed & kMove) && now < g_step_at) pressed &= uint16_t(~kMove);
    uint16_t act = pressed;
    if (pad & kMove) {
      if (pressed & kMove) g_repeat_at = now + std::chrono::milliseconds(450);
      else if (now >= g_repeat_at) act |= pad & (X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN), g_repeat_at = now + std::chrono::milliseconds(130);
    }
    if (act & kMove) g_step_at = now + std::chrono::milliseconds(150);
    g_pad_was = pad;
    if (g_wait_release && pad == 0) g_wait_release = false;
    // Pick the winner (MATCHES open, the game's own cursor): LB or RB held as X (SIMULATE) is pressed - the left or
    // the right side of the match wins the simulation. The game sees X alone.
    constexpr uint16_t kShoulders = X_INPUT_GAMEPAD_LEFT_SHOULDER | X_INPUT_GAMEPAD_RIGHT_SHOULDER;
    // More than 8 matches: LT / RT on the MATCHES list move its page (the triggers: pad_state + 6, + 7). The game
    // sees them as not pressed there.
    if (open == 0 && !g_active) {
      static bool lt_was = false, rt_was = false;
      const bool lt = pad_state[6] > 128, rt = pad_state[7] > 128;
      if (lt && !lt_was) ExtraUniversePageStep(-1);
      if (rt && !rt_was) ExtraUniversePageStep(1);
      lt_was = lt, rt_was = rt;
      if (!ExtraUniversePageHint(base).empty()) pad_state[6] = pad_state[7] = 0;
      // (A on the match list - SELECT MATCH's list on screen a moment ago: the game plays the cursor's row of the
      // page; the set-up is told which page it was)
      if ((pressed & X_INPUT_GAMEPAD_A) && std::chrono::steady_clock::now() - g_list_seen_at < std::chrono::milliseconds(300))
      {
        ExtraUniversePagePlay(base);
        UniverseWatchMatchPicked();  // (a Universe match picked: its VS screen offers WATCH - universe_watch.h)
      }
    }
    // (report 31066d: LB / RB on the list step through the cursor's match's sides as drawn - a Triple Threat's three
    // each pickable; the first press the left-most / right-most, so LB / RB + X in one go are as they were)
    if (open == 0 && !g_active && std::chrono::steady_clock::now() - g_list_seen_at < std::chrono::milliseconds(300)) {
      if (pressed & X_INPUT_GAMEPAD_LEFT_SHOULDER) ExtraUniversePickStep(guest_context, base, -1);
      if (pressed & X_INPUT_GAMEPAD_RIGHT_SHOULDER) ExtraUniversePickStep(guest_context, base, 1);
    }
    // (X alone with a wrestler chosen - the hint shows the name: that one wins too; no choice, X alone is the game's)
    if (open == 0 && !g_active && (pressed & X_INPUT_GAMEPAD_X) && !(pad & kShoulders) &&
        std::chrono::steady_clock::now() - g_list_seen_at < std::chrono::milliseconds(300))
      ExtraUniversePickCommit(guest_context, base, 0);
    if (open == 0 && !g_active && (pad & X_INPUT_GAMEPAD_X) && (pad & kShoulders)) {
      if (pressed & X_INPUT_GAMEPAD_X) ExtraUniversePickCommit(guest_context, base, (pad & X_INPUT_GAMEPAD_LEFT_SHOULDER) ? -1 : 1);
      const uint16_t seen = uint16_t(pad & ~kShoulders);
      pad_state[4] = uint8_t(seen >> 8), pad_state[5] = uint8_t(seen & 0xFF);
    }
    if (take) std::memset(pad_state + 4, 0, 12);  // (the game sees an idle controller: buttons, triggers, sticks)
    if (g_saving) {  // (RESET UNIVERSE's save under way: the hub left 6 s after its image is built - "Save Successful"
                     // came 4.6 s after it in the runs - or after 40 s; the player's buttons wait)
      static std::chrono::steady_clock::time_point built_at{};
      const auto now = std::chrono::steady_clock::now();
      const bool built = ExtraUniverseSaveBuilt();
      if (built && built_at == std::chrono::steady_clock::time_point{}) built_at = now;
      if ((built && now - built_at > std::chrono::seconds(6)) || now - g_save_started_at > std::chrono::seconds(40)) {
        g_saving = false, built_at = {};
        if (g_save_leaves) g_leave_frames = 20;
        REXLOG_INFO("[svr2011] universe edit: {} save {} - {}", g_save_leaves ? "RESET UNIVERSE's" : "EDIT BRANDS'", built ? "written" : "NOT seen in 40 s", g_save_leaves ? "leaving the hub" : "the hub stays");
      }
      std::memset(pad_state + 4, 0, 12);
    }
    if (g_leave_frames > 0) {  // (B, pressed for a moment and let go: the hub goes back to the main menu)
      std::memset(pad_state + 4, 0, 12);
      if (--g_leave_frames >= 10) pad_state[4] = uint8_t(X_INPUT_GAMEPAD_B >> 8), pad_state[5] = uint8_t(X_INPUT_GAMEPAD_B & 0xFF);
    }

    // Test aid SVR2011_TEST_EDIT_GOTO=<create | tournament | tournaments | schedule | shows | championships | rankings | reset>: once, when the game's
    // cursor comes onto TEAMS (the row ours hang under), the cursor is put on that row of ours (rankings: the
    // RANKINGS page opened) - a route presses down until the log says so ("pressuntil DOWN universe edit: test -
    // gone to") instead of counting steps: the count to TEAMS is not the same in every state of the hub.
    static const char* const go_to = std::getenv("SVR2011_TEST_EDIT_GOTO");
    static bool went = false;
    if (go_to && !went && !g_active && at_teams && guest_context) {
      went = true;
      const std::string where = go_to;
      g_active = true, g_page = -1;
      g_menu = where == "create" || where == "tournament" || where == "tournaments" || where == "ppv" || where == "belt" || where == "rivalry" || where == "rivalries" || where == "division" ? 0 : 1;
      g_row = where == "reset" ? 5 : where == "brands" ? 4 : where == "division" ? 7 : where == "rivalries" ? 6 : where == "rivalry" ? 5 : where == "belt" ? 4 : where == "ppv" ? 3 : where == "shows" || where == "tournament" ? 1 : where == "championships" || where == "rankings" || where == "tournaments" ? 2 : 0;
      if (where == "rankings") {
        g_belts = ExtraUniverseTitles();
        g_page_changed = false, g_page_row = 9;
        g_rank_title = g_belts[0], g_rank_row = 1;
        g_rank_sets = ExtraUniverseRankSets(), g_rank_set = 0;
        g_ranks = ExtraUniverseRanking(guest_context, base, g_rank_title);
        g_page = 21;
      }
      g_wait_release = true;
      REXLOG_INFO("[svr2011] universe edit: test - gone to \"{}\" (heading {}, row {}, page {})", where, g_menu, g_row, g_page);
    }
    if (!g_active) {
      if (at_teams && (pressed & X_INPUT_GAMEPAD_DPAD_DOWN)) {
        g_active = true;
        g_menu = 0, g_row = 0, g_page = -1;
        REXLOG_INFO("[svr2011] universe edit: opened");
      }
    } else if (g_page < 0) {
      // (the two headings in a row: TEAMS - CREATE's rows - EDIT UNIVERSE's rows)
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) {
        if (g_row + 1 < (g_menu == 0 ? kCreateRows : kRows)) ++g_row;
        else if (g_menu == 0) g_menu = 1, g_row = 0;
      }
      if (act & X_INPUT_GAMEPAD_DPAD_UP) {
        if (g_row > 0) --g_row;
        else if (g_menu == 1) g_menu = 0, g_row = kCreateRows - 1;
        else g_active = false, g_wait_release = true;  // (back up to TEAMS, where the game's cursor still is)
      }
      if (pressed & X_INPUT_GAMEPAD_B) g_active = false, g_wait_release = true;
      if (g_active && g_menu == 0 && g_row == 7 && (pressed & X_INPUT_GAMEPAD_A)) {
        // CREATE DIVISION: the divisions made so far and NEW DIVISION
        g_divs = ExtraUniverseDivisionsList();
        g_div_row = int(g_divs.size());
        g_div_shows.clear();
        for (const ExtraShow& show : ExtraUniverseShows())
          if (show.stock != "ppv") g_div_shows.push_back(show);
        g_div_message.clear();
        g_page = 62;
        g_wait_release = true;
        REXLOG_INFO("[svr2011] universe edit: CREATE DIVISION chosen ({} divisions)", g_divs.size());
      } else if (g_active && g_menu == 0 && g_row == 6 && (pressed & X_INPUT_GAMEPAD_A)) {
        // RIVALRIES: the list
        g_rivs = ExtraUniverseRivalries(base);
        g_riv_row = 0;
        g_page = 51;
        g_wait_release = true;
        REXLOG_INFO("[svr2011] universe edit: RIVALRIES chosen ({})", g_rivs.size());
      } else if (g_active && g_menu == 0 && g_row == 2 && (pressed & X_INPUT_GAMEPAD_A)) {
        // TOURNAMENTS: the brackets
        g_tours = ExtraUniverseTournaments(base);
        g_tour_at = std::max(0, int(g_tours.size()) - 1), g_tour_row = 0;
        g_page = 31;
        g_wait_release = true;
        REXLOG_INFO("[svr2011] universe edit: TOURNAMENTS chosen ({})", g_tours.size());
      } else if (g_active && g_menu == 0 && g_row == 4 && (pressed & X_INPUT_GAMEPAD_A)) {
        // CREATE BELT: its page
        g_belt_shows.clear();
        for (const ExtraShow& show : ExtraUniverseShows())
          if (show.stock.empty() && (show.base == 1 || show.base == 2)) g_belt_shows.push_back(show);
        g_belt_show = 0, g_belt_place = 0;
        g_belt_message.clear();
        const std::vector<int> free_titles = ExtraUniverseFreeTitles(0);
        g_belt_title = free_titles.empty() ? -1 : free_titles[0];
        g_page = 40, g_page_row = 0;
        g_wait_release = true;
        REXLOG_INFO("[svr2011] universe edit: CREATE BELT chosen ({} shows)", g_belt_shows.size());
      } else if (g_active && g_menu == 0 && g_row == 3 && (pressed & X_INPUT_GAMEPAD_A)) {
        // CREATE PAY-PER-VIEW: the pay-per-view's page, the cursor on the first event (Y names it, left / right whose night)
        g_shows = ExtraUniverseShows();
        for (const ExtraShow& show : g_shows)
          if (show.stock == "ppv") {
            g_show = show;
            g_show_arena_mods.clear();
            g_show_day = g_show_day_was = -1;
            g_looks.clear();
            g_ppv = g_ppv_was = ExtraUniversePpvBrands();
            g_ppv_own = g_ppv_own_was = ExtraUniversePpvNames();
            static const int kArena[12] = {9, 10, 11, 12, 16, 15, 14, 4, 6, 18, 7, 8};
            for (int m = 0; m < 12; ++m) {
              std::string t = guest_context ? GameString(*static_cast<PPCContext*>(guest_context), base, uint32_t(0x9C42 + kArena[m])) : std::string();
              for (const char ch : t)
                if (static_cast<unsigned char>(ch) < 0x20 || ch == '*') t.clear();
              if (t.rfind("PPV ", 0) == 0) t.erase(0, 4);
              g_ppv_name[size_t(m)] = t.empty() ? "MONTH " + std::to_string(m + 1) : t;
            }
            g_page = 10, g_page_row = 1, g_page_changed = false, g_from_create = true;
          }
        g_wait_release = true;
        REXLOG_INFO("[svr2011] universe edit: CREATE PAY-PER-VIEW chosen");
      } else if (g_active && g_menu == 0 && (pressed & X_INPUT_GAMEPAD_A)) {
        // CREATE SHOW / CREATE TOURNAMENT: the name first, typed with the game's keyboard; made when it comes back
        if (ExtraUniverseTypeStart(guest_context, base, std::string())) {
          g_creating = g_row == 5 ? 3 : g_row == 1 ? 2 : 1;
          REXLOG_INFO("[svr2011] universe edit: {} chosen", kCreateText[g_row]);
          return;
        }
      } else if (g_active && (pressed & X_INPUT_GAMEPAD_A)) {
        REXLOG_INFO("[svr2011] universe edit: {} chosen", kRowText[g_row]);
        if (g_row == 5) g_page = 4;  // RESET UNIVERSE: asks first
        if (g_row == 4) {  // EDIT BRANDS (EXTRA_UNIVERSE.md 46): RAW's members first
          g_brand_people = ExtraUniverseBrandPeople(guest_context, base);
          g_brand_tab = 0, g_brand_row = 0, g_brand_msg.clear();
          g_brands_changed = false;
          g_brand_undo.clear();
          g_page = 73, g_brands_row = 0, g_brand_keep_row = false;  // (48 C: the brands' cards first)
          g_third_show = g_third_show_was = ExtraUniverseThirdBrandShow();
          g_custom_brands.clear();
          {
            const std::vector<std::string> own = ExtraUniverseBrandShows();
            for (const ExtraShow& sh : ExtraUniverseShows())
              if (sh.stock.empty() && std::find(own.begin(), own.end(), sh.folder) != own.end()) g_custom_brands.push_back({sh.folder, sh.name});
          }
          {
            std::string line;
            for (int t = 0; t < BrandCount(); ++t) line += fmt::format(" {} {}", TabName(t), BrandMembers(t).size());
            for (const int id : {104, 218, 131, 261, 175, 272})
              if (const ExtraBrandPerson* q = BrandPerson(id)) line += fmt::format(", {} {}", id, q->brand);
            REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS opened -{}", line);
          }
          // (test aid SVR2011_TEST_BRAND_AT=<id>: the cursor on that superstar, on his brand)
          if (const char* at = std::getenv("SVR2011_TEST_BRAND_AT"))
            for (int t = 0; t < BrandCount(); ++t) {
              const std::vector<int> m = BrandMembers(t);
              for (size_t i = 0; i < m.size(); ++i)
                if (g_brand_people[size_t(m[i])].id == std::atoi(at)) g_brand_tab = t, g_brand_row = int(i) + 1, g_brands_row = t, g_brand_keep_row = true;
            }
        }
        if (g_row == 1) g_page = 1, g_list_row = 0, g_shows = ExtraUniverseShows();
        if (g_row == 3) g_page = 3, g_cut_row = 0, g_cut_shows = g_cut_was = ExtraUniverseShows();  // (48 E: EDIT CUTSCENES)
        if (g_row == 2) g_page = 2, g_page_row = 0, g_page_changed = false, g_belts = ExtraUniverseTitles(), g_champ_from_show = false;
        if (g_row == 0) {  // EDIT SCHEDULE: the cursor goes into the panel
          g_page = 0, g_page_row = 0, g_page_changed = false;
          g_tokens = ExtraUniversePlanTokens();
          g_choices = ExtraUniverseChoices();
        }
      }
      if (!g_active) REXLOG_INFO("[svr2011] universe edit: closed");
    } else if (g_page == 62) {
      // the divisions: up / down; A on one opens it, on NEW DIVISION types a name; X removes one (asked); B leaves
      const int count = int(g_divs.size());
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_div_row = std::min(g_div_row + 1, count);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_div_row = std::max(g_div_row - 1, 0);
      if (pressed & X_INPUT_GAMEPAD_A) {
        if (g_div_row >= count) {
          if (ExtraUniverseTypeStart(guest_context, base, std::string())) {
            g_creating = 4;
            return;
          }
        } else {
          g_div = g_divs[size_t(g_div_row)];
          g_div_was = g_div.name;
          g_div_show = 0;
          for (int i = 0; i < int(g_div_shows.size()); ++i) {
            const ExtraShow& show = g_div_shows[size_t(i)];
            if ((show.stock.empty() ? "show:" + show.folder : show.stock) == g_div.show) g_div_show = i;
          }
          const std::vector<int> titles = DivTitles();
          g_div_title_at = 0;
          for (int i = 0; i < int(titles.size()); ++i)
            if (titles[size_t(i)] == g_div.title) g_div_title_at = i;
          g_div_people = ExtraUniverseRivalryPeople(guest_context, base, g_div.show, g_div_title_at % 3 == 2, false);
          g_div_message.clear();
          g_page = 60, g_page_row = 0;
        }
        g_wait_release = true;
      } else if (count && g_div_row < count && (pressed & X_INPUT_GAMEPAD_X)) {
        g_page = 63;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 63) {
      // a division's "remove?": A removes it, B back
      if (pressed & X_INPUT_GAMEPAD_A) {
        if (g_div_row < int(g_divs.size())) ExtraUniverseRemoveDivision(g_divs[size_t(g_div_row)].name);
        g_divs = ExtraUniverseDivisionsList();
        g_div_row = std::min(g_div_row, int(g_divs.size()));
        g_page = 62;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 62;
        g_wait_release = true;
      }
    } else if (g_page == 60) {
      // a division: rows 0 NAME (Y types it again), 1 SHOW, 2 TITLE, 3 CLOSED, 4 MATCHES AMONG ITS OWN, 5 MEMBERS (A: the
      // list), 6 SAVE. Left / right a value; B back to the divisions without saving.
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 6);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      auto reload = [&](bool keep_members) {
        const std::vector<int> titles = DivTitles();
        g_div_title_at = std::clamp(g_div_title_at, 0, std::max(0, int(titles.size()) - 1));
        g_div.title = titles.empty() ? 0 : titles[size_t(g_div_title_at)];
        g_div.show = DivShowKey();
        g_div_people = ExtraUniverseRivalryPeople(guest_context, base, g_div.show, g_div_title_at % 3 == 2, false);
        if (!keep_members) g_div.members.clear();
        g_div_person = 0;
      };
      if (step && g_page_row == 1 && !g_div_shows.empty()) {
        g_div_show = (g_div_show + step + int(g_div_shows.size())) % int(g_div_shows.size());
        g_div_title_at = 0;
        reload(false);
      } else if (step && g_page_row == 2) {
        const int n = int(DivTitles().size());
        const bool was_women = g_div_title_at % 3 == 2;
        g_div_title_at = (g_div_title_at + step + std::max(1, n)) % std::max(1, n);
        reload(was_women == (g_div_title_at % 3 == 2));  // (men's to women's: the members go)
      } else if (step && g_page_row == 3) {
        g_div.closed = !g_div.closed;
      } else if (step && g_page_row == 4) {
        g_div.matches = !g_div.matches;
      }
      if (step) g_div_message.clear();
      if (g_page_row == 0 && (pressed & X_INPUT_GAMEPAD_Y) && ExtraUniverseTypeStart(guest_context, base, g_div.name)) return;
      if (g_page_row == 5 && (pressed & X_INPUT_GAMEPAD_A)) {
        g_page = 61, g_div_person = 0;
        g_wait_release = true;
      } else if (g_page_row == 6 && (pressed & X_INPUT_GAMEPAD_A)) {
        g_div_message = ExtraUniverseSaveDivision(g_div, g_div_was);
        REXLOG_INFO("[svr2011] universe edit: CREATE DIVISION - SAVE: {}", g_div_message.empty() ? "written" : g_div_message);
        if (g_div_message.empty()) {
          g_divs = ExtraUniverseDivisionsList();
          g_div_row = 0;
          for (int i = 0; i < int(g_divs.size()); ++i)
            if (g_divs[size_t(i)].name == g_div.name) g_div_row = i;
          g_page = 62;
        }
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 62;
        g_wait_release = true;
      }
    } else if (g_page == 61) {
      // a division's members: up / down the show's superstars, A in or out, B back to the division
      const int count = int(g_div_people.size());
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_div_person = std::min(g_div_person + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_div_person = std::max(g_div_person - 1, 0);
      if (count && (pressed & X_INPUT_GAMEPAD_A)) {
        const int id = g_div_people[size_t(g_div_person)].id;
        const auto it = std::find(g_div.members.begin(), g_div.members.end(), id);
        if (it == g_div.members.end()) g_div.members.push_back(id);
        else g_div.members.erase(it);
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 60;
        g_wait_release = true;
      }
    } else if (g_page == 50) {
      // CREATE RIVALRY: rows 0 NAME (Y types it again), 1 SHOW, 2 DIVISION, 3 SUPERSTAR, 4 AGAINST, 5 FINAL MATCH,
      // 6 FOR THE TITLE, 7 START. Left / right a value; A on START makes it; B leaves without.
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 7);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      const int shows = std::max(1, int(g_tour_shows.size())), people = int(g_riv_people.size());
      auto reload = [&] {
        g_riv_people = ExtraUniverseRivalryPeople(guest_context, base, RivShowKey(), g_new_riv.women);
        g_new_riv.a = 0, g_new_riv.b = 1, g_new_riv.for_title = false;
      };
      auto champion = [&] {  // (the title one of the two holds, -1 none)
        for (const int at : {g_new_riv.a, g_new_riv.b})
          if (at < int(g_riv_people.size()))
            if (const int t = ExtraUniverseTitleOf(base, g_riv_people[size_t(at)].id); t >= 0) return t;
        return -1;
      };
      if (step && g_page_row == 1) {
        g_new_riv.show = (g_new_riv.show + step + shows) % shows;
        reload();
      } else if (step && g_page_row == 2) {
        g_new_riv.women = !g_new_riv.women;
        reload();
      } else if (step && g_page_row == 3 && people > 1) {
        do g_new_riv.a = (g_new_riv.a + step + people) % people;
        while (g_new_riv.a == g_new_riv.b);
        g_new_riv.for_title = false;
      } else if (step && g_page_row == 4 && people > 1) {
        do g_new_riv.b = (g_new_riv.b + step + people) % people;
        while (g_new_riv.b == g_new_riv.a);
        g_new_riv.for_title = false;
      } else if (step && g_page_row == 5) {
        g_new_riv.rule = (g_new_riv.rule + step + kFinalRuleCount) % kFinalRuleCount;
      } else if (step && g_page_row == 6) {
        g_new_riv.for_title = champion() >= 0 && !g_new_riv.for_title;
      }
      if (step) g_riv_message.clear();
      if (g_page_row == 0 && (pressed & X_INPUT_GAMEPAD_Y) && ExtraUniverseTypeStart(guest_context, base, g_new_riv.name)) return;
      if (g_page_row == 7 && (pressed & X_INPUT_GAMEPAD_A)) {
        if (people < 2 || g_new_riv.a >= people || g_new_riv.b >= people) {
          g_riv_message = "THE SHOW HAS NOBODY FREE FOR A RIVALRY.";
        } else {
          g_riv_message = ExtraUniverseNewRivalry(guest_context, base, g_new_riv.name, RivShowKey(), g_riv_people[size_t(g_new_riv.a)].id,
                                                  g_riv_people[size_t(g_new_riv.b)].id, kFinalRules[g_new_riv.rule].rule, g_new_riv.for_title);
        }
        REXLOG_INFO("[svr2011] universe edit: CREATE RIVALRY - START: {}", g_riv_message.empty() ? "made" : g_riv_message);
        if (g_riv_message.empty()) {
          g_rivs = ExtraUniverseRivalries(base);
          g_riv_row = std::max(0, int(g_rivs.size()) - 1);
          g_page = 51;
        }
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 51) {
      // RIVALRIES: up / down a rivalry; X ends it (asked first, page 52); B back
      const int count = int(g_rivs.size());
      g_riv_row = std::clamp(g_riv_row, 0, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_riv_row = std::min(g_riv_row + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_riv_row = std::max(g_riv_row - 1, 0);
      if (count && (pressed & X_INPUT_GAMEPAD_X)) {
        g_page = 52;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 52) {
      // a rivalry's "end it?": A takes it off the list, B back
      if (pressed & X_INPUT_GAMEPAD_A) {
        ExtraUniverseEndRivalry(g_riv_row);
        g_rivs = ExtraUniverseRivalries(base);
        g_riv_row = std::clamp(g_riv_row, 0, std::max(0, int(g_rivs.size()) - 1));
        g_page = 51;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 51;
        g_wait_release = true;
      }
    } else if (g_page == 40) {
      // CREATE BELT: rows 0 SHOW, 1 PLACE, 2 TITLE (left / right), 3 make it the show's belt - or, when the show has
      // one of its own in the place, give the place back. B leaves. Y on a place with an own belt: its name, typed.
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 3);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      const int shows = int(g_belt_shows.size());
      const std::string folder = g_belt_show < shows ? g_belt_shows[size_t(g_belt_show)].folder : std::string();
      auto first_free = [&] {
        const std::vector<int> f = ExtraUniverseFreeTitles(g_belt_place);
        g_belt_title = f.empty() ? -1 : f[0];
      };
      if (step && g_page_row == 0 && shows > 1) {
        g_belt_show = (g_belt_show + step + shows) % shows;
      } else if (step && g_page_row == 1) {
        g_belt_place = (g_belt_place + step + 4) % 4;
        first_free();
      } else if (step && g_page_row == 2) {
        const std::vector<int> f = ExtraUniverseFreeTitles(g_belt_place);
        int at = 0;
        for (int i = 0; i < int(f.size()); ++i)
          if (f[size_t(i)] == g_belt_title) at = i;
        if (!f.empty()) g_belt_title = f[size_t((at + step + int(f.size())) % int(f.size()))];
      }
      if (step) g_belt_message.clear();
      if ((pressed & X_INPUT_GAMEPAD_Y) && !folder.empty()) {
        const int has = ExtraUniverseShowBelts(folder)[size_t(g_belt_place)];
        const std::string named = has >= 0 ? ExtraUniverseBeltName(has) : std::string();
        if (has >= 0 && ExtraUniverseTypeStart(guest_context, base, named.empty() ? std::string(ExtraUniverseTitleName(has)) : named)) return;
      }
      if (g_page_row == 3 && (pressed & X_INPUT_GAMEPAD_A) && !folder.empty()) {
        const bool has = ExtraUniverseShowBelts(folder)[size_t(g_belt_place)] >= 0;
        const bool ok = (has || g_belt_title >= 0) && ExtraUniverseSetShowBelt(base, folder, g_belt_place, has ? -1 : g_belt_title);
        g_belt_message = !ok ? "NOT POSSIBLE." : has ? "GIVEN BACK: THE BASE BRAND'S BELT AGAIN." : "MADE, AND VACANT. Y: NAME IT. A TOURNAMENT CROWNS IT.";
        REXLOG_INFO("[svr2011] universe edit: CREATE BELT - {} place {}: {}", folder, g_belt_place, g_belt_message);
        first_free();
        if (ok && !has) g_page_row = 2;  // (off the row that is now GIVE THE PLACE BACK: a second A must not undo it)
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 30) {
      // CREATE TOURNAMENT: up / down a row, left / right its value, A on START makes it, B leaves without
      // (rows: 0 NAME - Y types it again, 1 SHOW, 2 TITLE, 3 PRIZE, 4 SIZE, 5 QUALIFYING, 6 START)
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 6);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      const int shows = std::max(1, int(g_tour_shows.size()));
      // (the singles titles the show's superstars go after: its base brand's world, mid-card and women's - both
      // brands' for Superstars)
      auto titles_of = [&]() {
        std::vector<int> out;
        const int b = g_new_tour.show < int(g_tour_shows.size()) ? g_tour_shows[size_t(g_new_tour.show)].base : 1;
        if (b != 2) out.insert(out.end(), {g_belts[0], g_belts[2], g_belts[3]});
        if (b != 1) out.insert(out.end(), {g_belts[4], g_belts[6], g_belts[7]});
        // (one of the player's shows: its own belts in the places it has them)
        if (g_new_tour.show < int(g_tour_shows.size()) && g_tour_shows[size_t(g_new_tour.show)].stock.empty() && out.size() == 3) {
          const std::array<int, 4> own = ExtraUniverseShowBelts(g_tour_shows[size_t(g_new_tour.show)].folder);
          static const int kPlaceOf[3] = {0, 2, 3};
          for (size_t i = 0; i < 3; ++i)
            if (own[size_t(kPlaceOf[i])] >= 0) out[i] = own[size_t(kPlaceOf[i])];
        }
        return out;
      };
      if (step && g_page_row == 1) {
        g_new_tour.show = (g_new_tour.show + step + shows) % shows;
        g_new_tour.title = titles_of()[0];
      } else if (step && g_page_row == 2) {
        const std::vector<int> t = titles_of();
        int at = 0;
        for (int i = 0; i < int(t.size()); ++i)
          if (t[size_t(i)] == g_new_tour.title) at = i;
        g_new_tour.title = t[size_t((at + step + int(t.size())) % int(t.size()))];
        g_new_tour.prize = ExtraUniverseTitleHeld(base, g_new_tour.title) ? 0 : 1;  // (a title without a champion: the belt itself)
      } else if (step && g_page_row == 3) {
        g_new_tour.prize ^= 1;
      } else if (step && g_page_row == 4) {
        g_new_tour.size = g_new_tour.size == 4 ? 8 : 4;
      } else if (step && g_page_row == 5) {
        g_new_tour.qualifying = !g_new_tour.qualifying;
      }
      if (step) g_tour_message.clear();
      if (g_page_row == 0 && (pressed & X_INPUT_GAMEPAD_Y) && ExtraUniverseTypeStart(guest_context, base, g_new_tour.name)) return;
      if (g_page_row == 6 && (pressed & X_INPUT_GAMEPAD_A)) {
        const ExtraShow show = g_new_tour.show < int(g_tour_shows.size()) ? g_tour_shows[size_t(g_new_tour.show)] : ExtraShow{};
        const std::string key = show.stock.empty() ? "show:" + show.folder : show.stock;
        g_tour_message = ExtraUniverseNewTournament(guest_context, base, g_new_tour.name, key, g_new_tour.title, g_new_tour.prize, g_new_tour.size,
                                                    g_new_tour.qualifying);
        REXLOG_INFO("[svr2011] universe edit: CREATE TOURNAMENT - START: {}", g_tour_message.empty() ? "made" : g_tour_message);
        if (g_tour_message.empty()) {
          g_tours = ExtraUniverseTournaments(base);
          g_tour_at = std::max(0, int(g_tours.size()) - 1), g_tour_row = 0;
          g_page = 31;
        }
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 31) {
      // TOURNAMENTS: row 0 the tournament (left / right: another), then this stage's people - left / right on one,
      // before the first night: another superstar of the title's ranking in the place. X: cancel it (asked). B back.
      {  // (the brackets move by themselves - a night put on the cards, a round read: looked at again twice a second)
        static std::chrono::steady_clock::time_point again{};
        if (now >= again) g_tours = ExtraUniverseTournaments(base), again = now + std::chrono::milliseconds(500);
      }
      const int count = int(g_tours.size());
      g_tour_at = std::clamp(g_tour_at, 0, std::max(0, count - 1));
      const ExtraTournament* t = g_tour_at < count ? &g_tours[size_t(g_tour_at)] : nullptr;
      const int people = t ? int(t->alive.size()) : 0;
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_tour_row = std::min(g_tour_row + 1, people);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_tour_row = std::max(g_tour_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (step && g_tour_row == 0 && count > 1) {
        g_tour_at = (g_tour_at + step + count) % count;
      } else if (step && t && g_tour_row >= 1 && !t->started && t->winner < 0) {
        if (ExtraUniverseTournamentSwap(guest_context, base, g_tour_at, g_tour_row - 1, step)) g_tours = ExtraUniverseTournaments(base);
      }
      if (t && (pressed & X_INPUT_GAMEPAD_X)) {
        g_page = 32;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 32) {
      // a tournament's "cancel it?": A takes it off the list, B back to the bracket
      if (pressed & X_INPUT_GAMEPAD_A) {
        ExtraUniverseCancelTournament(g_tour_at);
        g_tours = ExtraUniverseTournaments(base);
        g_tour_at = std::clamp(g_tour_at, 0, std::max(0, int(g_tours.size()) - 1)), g_tour_row = 0;
        g_page = 31;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 31;
        g_wait_release = true;
      }
    } else if (g_page == 4 || g_page == 5) {
      // RESET UNIVERSE (EXTRA_UNIVERSE.md 45): page 4 the question, page 5 the last warning - A goes on, B leaves it
      if (pressed & X_INPUT_GAMEPAD_A) {
        if (g_page == 4) {
          g_page = 5;
          REXLOG_INFO("[svr2011] universe edit: RESET UNIVERSE - the last warning");
        } else {
          g_reset_note.clear();
          g_reset_done = ExtraUniverseReset(base, guest_context, &g_reset_note);
          REXLOG_INFO("[svr2011] universe edit: RESET UNIVERSE {} ({})", g_reset_done ? "done" : "not done", g_reset_note);
          g_page = 6;
        }
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        REXLOG_INFO("[svr2011] universe edit: RESET UNIVERSE cancelled");
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 6) {
      // RESET UNIVERSE's result: A (or B) - done: the hub is left (the game books the first show when entered again)
      if (pressed & (X_INPUT_GAMEPAD_A | X_INPUT_GAMEPAD_B)) {
        g_page = -1;
        if (g_reset_done) {
          // the reset saved at once, by the hub's own save (as after a night); the hub is left once it is done
          g_active = false;
          g_save_started_at = std::chrono::steady_clock::now();
          g_saving = ExtraUniverseStartSave(guest_context, base) != 0;
          g_save_leaves = true;
          if (!g_saving) g_leave_frames = 20;
        }
        g_wait_release = !g_reset_done;
        g_reset_done = false;
      }
    } else if (g_page == 3) {
      // EDIT CUTSCENES (48 E): up / down a show, left / right its CUTSCENES - the game's own or OFF (the same switch as
      // the CUTSCENES row of a show's page, EXTRA_UNIVERSE.md 43); B or A back, the changed shows written
      // (first HOW OFTEN - OPTIONS -> GAME -> UNIVERSE SCENES, extra_universe.h; the shows below it)
      const int top = UniverseSceneRateRow() ? 1 : 0;
      const int count = int(g_cut_shows.size()) + top;
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_cut_row = std::min(g_cut_row + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_cut_row = std::max(g_cut_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (step && g_cut_row < top) StepUniverseSceneRate(step);
      else if (step && g_cut_row < count) g_cut_shows[size_t(g_cut_row - top)].no_scenes = !g_cut_shows[size_t(g_cut_row - top)].no_scenes;
      if (pressed & (X_INPUT_GAMEPAD_B | X_INPUT_GAMEPAD_A)) {
        int written = 0;
        for (size_t i = 0; i < g_cut_shows.size() && i < g_cut_was.size(); ++i)
          if (g_cut_shows[i].no_scenes != g_cut_was[i].no_scenes) {
            ExtraUniverseSetShow(base, g_cut_shows[i]);
            ++written;
            REXLOG_INFO("[svr2011] universe edit: EDIT CUTSCENES - {} cutscenes {}", g_cut_shows[i].stock.empty() ? g_cut_shows[i].folder : g_cut_shows[i].stock,
                        g_cut_shows[i].no_scenes ? "off" : "the game's own");
          }
        REXLOG_INFO("[svr2011] universe edit: EDIT CUTSCENES left ({} written)", written);
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 1) {
      // EDIT SHOWS, the list: up / down a show, A its rows, B back (a show is made in CREATE -> CREATE SHOW)
      const int count = int(g_shows.size());
      g_list_row = std::clamp(g_list_row, 0, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_list_row = std::min(g_list_row + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_list_row = std::max(g_list_row - 1, 0);
      if (pressed & X_INPUT_GAMEPAD_A) {
        if (g_list_row < int(g_shows.size())) {
          g_show = g_shows[size_t(g_list_row)];
          g_show_arena_mods.clear();
          if (!g_show.arena_mod.empty()) g_show_arena_mods.push_back(g_show.arena_mod);
          g_show_day = g_show_day_was = g_show.stock.empty() ? ExtraUniverseShowDay(g_show.folder) : -1;
          g_show_brand = g_show_brand_was = ShowIsBrand(g_show.folder);
          g_looks = g_show.stock.empty() ? ExtraUniverseLooks(g_show.folder) : std::vector<ExtraLook>();
          if (g_show.stock == "ppv") {
            g_ppv = g_ppv_was = ExtraUniversePpvBrands();
            g_ppv_own = g_ppv_own_was = ExtraUniversePpvNames();
            // (an event's name: the game writes it as a picture - its show-name strings are a logo mark and "TONIGHT",
            // seen - so the name of the month's arena, the event's own: UNIVERSE.md 4.7, string 0x9C42 + arena)
            static const int kArena[12] = {9, 10, 11, 12, 16, 15, 14, 4, 6, 18, 7, 8};
            for (int m = 0; m < 12; ++m) {
              std::string t = guest_context ? GameString(*static_cast<PPCContext*>(guest_context), base, uint32_t(0x9C42 + kArena[m])) : std::string();
              for (const char ch : t)
                if (static_cast<unsigned char>(ch) < 0x20 || ch == '*') t.clear();
              if (t.rfind("PPV ", 0) == 0) t.erase(0, 4);  // (three arenas' names start so: seen)
              g_ppv_name[size_t(m)] = t.empty() ? "MONTH " + std::to_string(m + 1) : t;
            }
          }
          g_page = 10, g_page_row = 0, g_page_changed = false, g_from_create = false;
        }
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = -1;
        g_wait_release = true;
      }
    } else if (g_page == 10 || g_page == 12) {
      // EDIT SHOWS, a show: up / down its rows (BASE SHOW and ARENA: a custom show's only; TITLE MATCHES,
      // #1 CONTENDER MATCHES), left / right the choice, B or A back to the list (written when it changed)
      // (the rows: a custom show's five, a stock show's three, the pay-per-view's one - MATCHES)
      // (a custom show has one more row on top, DAY - field -1: the week plan's day it is on)
      const bool custom = g_show.stock.empty();
      // (and two more at the end: LOOK - field 5, the pictures it wears; RANKINGS - field 6, the base show's or its own)
      const bool ppv = g_show.stock == "ppv";  // (MATCHES, then its twelve events - fields 5-16)
      // (and REFEREE - field 7 - and RING ANNOUNCER - field 8: the show's own staff, staff mods by role)
      // (and CUTSCENES - field 30, every page's last row: the game's own or OFF - EXTRA_UNIVERSE.md 43)
      const int first_field = custom ? -1 : ppv ? 4 : 2, fields = ppv ? 14 : (custom ? 11 : 6) - first_field;  // (custom: + BRAND, field 9 - 49)
      // (48, the user's drafts: a show's page - not the pay-per-view's - has a CHAMPIONSHIPS row above its fields
      // (row -1: LEFT / RIGHT the place shown) and SAVE CHANGES / CANCEL under them (rows fields, fields + 1). A on SAVE
      // CHANGES writes and leaves, on CANCEL leaves without; B leaves - when something changed it asks first, page 12,
      // as the game's MY WWE asks "Would you like to save these settings?" (A yes: written; B no: left unwritten).
      // The pay-per-view's page as before: A or B leaves, written when it changed.)
      const bool draft = !ppv;
      const bool dirty = g_page_changed || (custom && g_show_day != g_show_day_was) || (custom && g_show_brand != g_show_brand_was) ||
                         (ppv && (g_ppv != g_ppv_was || g_ppv_own != g_ppv_own_was));
      auto leave = [&](bool write) {
        if (write && g_page_changed) ExtraUniverseSetShow(base, g_show);
        if (write && ppv && g_ppv != g_ppv_was) ExtraUniverseSetPpvBrands(g_ppv);
        if (write && ppv && g_ppv_own != g_ppv_own_was) ExtraUniverseSetPpvNames(g_ppv_own);
        if (write && custom && g_show_day != g_show_day_was) ExtraUniverseSetShowDay(base, g_show.folder, g_show_day);
        if (write && custom && g_show_brand != g_show_brand_was) {  // (49: its own brand, or back to the base show's - its members released)
          if (!g_show_brand) ExtraUniverseReleaseBrand(base, g_show.folder);
          ExtraUniverseSetBrandShow(g_show.folder, g_show_brand);
          g_show_brand_was = g_show_brand;
        }
        REXLOG_INFO("[svr2011] universe edit: EDIT SHOWS - {} left ({}{})", g_show.stock.empty() ? g_show.folder : g_show.stock,
                    !dirty ? "no change" : write ? "written" : "NOT written - cancelled",
                    write && custom && g_show_day != g_show_day_was ? fmt::format(", day {} -> {}", g_show_day_was, g_show_day) : std::string());
        g_shows = ExtraUniverseShows();
        g_page = g_from_create ? -1 : 1;
        g_wait_release = true;
      };
      if (g_page == 12) {  // (the question: A writes, B leaves without)
        if (pressed & X_INPUT_GAMEPAD_A) leave(true);
        else if (pressed & X_INPUT_GAMEPAD_B) leave(false);
        goto pad_done;
      }
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, draft ? fields + 1 : fields - 1);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, draft ? -1 : 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      const int field = g_page_row < 0 || g_page_row >= fields ? 100 : g_page_row == fields - 1 ? 30 : first_field + g_page_row;
      if (custom && (pressed & X_INPUT_GAMEPAD_X)) {  // (X: the show deleted - asked first, page 11)
        g_page = 11;
        g_wait_release = true;
        goto pad_done;
      }
      // (Y on a custom show: its name, typed with the game's keyboard - the TEAMS page's own three steps, the hub's
      // input held meanwhile; pad, PC keyboard, 21 characters seen: EXTRA_UNIVERSE.md 28, 30.10-30.16)
      if ((pressed & X_INPUT_GAMEPAD_Y) && g_show.stock.empty() && ExtraUniverseTypeStart(guest_context, base, g_show.name)) return;
      // (an event's row: Y types its name - the one it has, or its own to start from; X: the game's own name again)
      if (ppv && field >= 5 && field <= 16 && (pressed & X_INPUT_GAMEPAD_Y)) {
        const size_t m = size_t(PpvMonth(field - 5));
        if (ExtraUniverseTypeStart(guest_context, base, g_ppv_own[m].empty() ? g_ppv_name[m] : g_ppv_own[m])) return;
      }
      if (ppv && field >= 5 && field <= 16 && (pressed & X_INPUT_GAMEPAD_X)) g_ppv_own[size_t(PpvMonth(field - 5))].clear();
      if (field == 100) {  // (CHAMPIONSHIPS: the place shown; SAVE CHANGES / CANCEL: nothing to change)
        if (step && g_page_row < 0) g_champ_place = (g_champ_place + step + 4) % 4;
        // (A on it: EDIT CHAMPIONSHIPS on the show's brand's place - a RAW or SmackDown show's; back here after)
        if ((pressed & X_INPUT_GAMEPAD_A) && g_page_row < 0 && (g_show.base == 1 || g_show.base == 2)) {
          static const int kPlaceOf[4] = {0, 2, 1, 3};
          g_show_changed_kept = g_page_changed;
          g_belts = ExtraUniverseTitles();
          g_page = 2, g_page_row = (g_show.base == 2 ? 4 : 0) + kPlaceOf[g_champ_place & 3], g_page_changed = false;
          g_champ_from_show = true;
          g_wait_release = true;
          REXLOG_INFO("[svr2011] universe edit: EDIT CHAMPIONSHIPS from the show's page (slot {})", g_page_row);
          goto pad_done;
        }
      } else if (step && field == 30) {
        g_show.no_scenes = !g_show.no_scenes;
        g_page_changed = true;
      } else if (step && ppv && field >= 5) {
        // (whose night: both brands - the game's own - RAW, SmackDown, or a show of the player's on RAW or SmackDown)
        // (49, 6d: ECW's own night too, and a custom show that is its own brand - whatever its base)
        std::vector<std::string> choices = {"", "raw", "smackdown", "ecw"};
        for (const ExtraShow& sh : g_shows)
          if (sh.stock.empty() && (sh.base == 1 || sh.base == 2 || ShowIsBrand(sh.folder))) choices.push_back("show:" + sh.folder);
        std::string& now = g_ppv[size_t(PpvMonth(field - 5))];
        int at = 0;
        for (int i = 0; i < int(choices.size()); ++i)
          if (choices[size_t(i)] == now) at = i;
        now = choices[size_t((at + step + int(choices.size())) % int(choices.size()))];
      } else if (step && field == -1) {
        g_show_day = (g_show_day + 1 + step + 8) % 8 - 1;  // (not on the schedule, Monday .. Sunday)
      } else if (step && (field == 7 || field == 8)) {
        // (the arena's or the game's own, then each installed staff mod of the role)
        const std::vector<std::pair<std::string, std::string>> staff = StaffModsOf(field == 7 ? "referee" : "ring_announcer");
        std::string& now = field == 7 ? g_show.referee : g_show.ring_announcer;
        const int count = int(staff.size()) + 1;
        int at = 0;
        for (int i = 0; i < int(staff.size()); ++i)
          if (staff[size_t(i)].first == now) at = i + 1;
        at = (at + step + count) % count;
        now = at ? staff[size_t(at - 1)].first : std::string();
        g_page_changed = true;
      } else if (step && field == 9) {
        // (49: BRAND - not for ECW's show, which is the third brand's already)
        if (ExtraUniverseThirdBrandShow() != "show:" + g_show.folder) g_show_brand = !g_show_brand;
      } else if (step && field == 6) {
        g_show.own_rankings = !g_show.own_rankings;
        g_page_changed = true;
      } else if (step && field == 5) {
        const int count = int(g_looks.size());
        int at = 0;
        for (int i = 0; i < count; ++i)
          if (g_looks[size_t(i)].token == g_show.look) at = i;
        if (count > 0) g_show.look = g_looks[size_t((at + step + count) % count)].token, g_page_changed = true;
      } else if (step && field == 2) {
        g_show.title_matches = (g_show.title_matches + step + 4) % 4;
        g_page_changed = true;
      } else if (step && field == 3) {
        g_show.contenders = (g_show.contenders + step + 3) % 3;
        g_page_changed = true;
      } else if (step && field == 4) {
        // (the game's own number, then more than it up to 8 - the game's list of a show's matches holds 8 rows:
        // 5-8 a show, 7-8 the pay-per-view)
        // (more than 8 - EXTRA_UNIVERSE.md 32: the hub shows them in pages of 8; 24 at most)
        std::vector<int> choices = {0};
        for (int n = g_show.stock == "ppv" ? 7 : 5; n <= 8; ++n) choices.push_back(n);
        for (const int n : {10, 12, 16, 20, 24}) choices.push_back(n);
        int at = 0;
        for (int i = 0; i < int(choices.size()); ++i)
          if (choices[size_t(i)] == g_show.matches) at = i;
        at = (at + step + int(choices.size())) % int(choices.size());
        g_show.matches = choices[size_t(at)];
        g_page_changed = true;
      } else if (step && field == 0) {
        static const int kBase[3] = {1, 2, 4};
        int at = g_show.base == 2 ? 1 : g_show.base == 4 ? 2 : 0;
        g_show.base = kBase[(at + step + 3) % 3];
        g_page_changed = true;
      } else if (step) {
        // the arenas in a round: the base show's own, the game's 0-18, then the arena mod the show came with
        const int mods = int(g_show_arena_mods.size()), count = 20 + mods;
        int at = !g_show.arena_mod.empty() ? 20 : g_show.arena < 0 || g_show.arena > 18 ? 0 : 1 + g_show.arena;
        at = (at + step + count) % count;
        g_show.arena_mod = at >= 20 ? g_show_arena_mods[size_t(at - 20)] : std::string();
        g_show.arena = at >= 20 || at == 0 ? -1 : at - 1;
        g_page_changed = true;
      }
      if (draft) {
        if ((pressed & X_INPUT_GAMEPAD_A) && g_page_row == fields) leave(true);
        else if ((pressed & X_INPUT_GAMEPAD_A) && g_page_row == fields + 1) leave(false);
        else if (pressed & X_INPUT_GAMEPAD_B) {
          if (dirty) {
            g_page = 12;
            g_wait_release = true;
            REXLOG_INFO("[svr2011] universe edit: EDIT SHOWS - B with changes: asked to save");
          } else {
            leave(false);
          }
        }
      } else if (pressed & (X_INPUT_GAMEPAD_B | X_INPUT_GAMEPAD_A)) {
        leave(true);
      }
    } else if (g_page == 11) {
      // a custom show's "delete?": A does it (the show off the schedule, its folder put aside), B back to its page
      if (pressed & X_INPUT_GAMEPAD_A) {
        const bool done = ExtraUniverseRemoveShow(base, g_show.folder);
        REXLOG_INFO("[svr2011] universe edit: show {} {}", g_show.folder, done ? "deleted" : "not deleted");
        g_shows = ExtraUniverseShows();
        g_list_row = std::clamp(g_list_row, 0, std::max(0, int(g_shows.size()) - 1));
        g_page = done ? (g_from_create ? -1 : 1) : 10;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 10;
        g_wait_release = true;
      }
    } else if (g_page == 21) {
      // RANKINGS: the SHOW row (whose order: the day's show, the base shows', a show with its own), the TITLE row
      // (left / right: the singles titles of the belt table), then the title's ranking - right: the superstar up one
      // place, left: down one (never past the champion; only in the order the save has now). B back to the belts.
      const int count = int(g_ranks.size());
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_rank_row = std::min(g_rank_row + 1, count + 1);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_rank_row = std::max(g_rank_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      const std::string rank_set = g_rank_set < int(g_rank_sets.size()) ? g_rank_sets[size_t(g_rank_set)] : std::string();
      if (step && g_rank_row == 0) {
        const int sets = std::max(1, int(g_rank_sets.size()));
        g_rank_set = (g_rank_set + step + sets) % sets;
        g_ranks = ExtraUniverseRankingOf(guest_context, base, g_rank_title, g_rank_set < int(g_rank_sets.size()) ? g_rank_sets[size_t(g_rank_set)] : std::string());
      } else if (step && g_rank_row == 1) {
        static const int kSingles[6] = {0, 2, 3, 4, 6, 7};  // (the table's world, mid-card and women's slots)
        int at = 0;
        for (int i = 0; i < 6; ++i)
          if (g_belts[size_t(kSingles[i])] == g_rank_title) at = i;
        for (int tries = 0; tries < 6; ++tries) {
          at = (at + step + 6) % 6;
          if (g_belts[size_t(kSingles[at])] != g_rank_title) break;
        }
        g_rank_title = g_belts[size_t(kSingles[at])];
        g_ranks = ExtraUniverseRankingOf(guest_context, base, g_rank_title, rank_set);
      } else if (step && rank_set.empty() && g_rank_row >= 2 && g_rank_row <= count + 1) {
        const int i = g_rank_row - 2, other = step > 0 ? i - 1 : i + 1;  // (right: up the list)
        if (other >= 0 && other < count) {
          const ExtraRank moved = g_ranks[size_t(i)];
          const ExtraRank& upper = g_ranks[size_t(std::min(i, other))];
          const ExtraRank& lower = g_ranks[size_t(std::max(i, other))];
          if (ExtraUniverseRankSwap(guest_context, base, g_rank_title, upper, lower)) {
            g_ranks = ExtraUniverseRanking(guest_context, base, g_rank_title);
            for (int k = 0; k < int(g_ranks.size()); ++k)
              if (g_ranks[size_t(k)].id == moved.id) g_rank_row = k + 2;
          }
        }
      }
      if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 2, g_page_row = 9;
        g_wait_release = true;
      }
    } else if (g_page == 70) {
      // EDIT BRANDS: row 0 the brand (left / right), then its members - A moves one on (RAW, SMACKDOWN, FREE AGENT),
      // a tag team's partner asked about; X: ADD SUPERSTAR; B back
      const std::vector<int> members = BrandMembers(g_brand_tab);
      const int count = int(members.size()) + 1;
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_brand_row = std::min(g_brand_row + 1, count - 1);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_brand_row = std::max(g_brand_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (g_brand_row == 0 && step) g_brand_tab = (g_brand_tab + step + BrandCount()) % BrandCount(), g_brand_msg.clear();
      if (g_brand_row > 0 && (pressed & X_INPUT_GAMEPAD_A)) {
        ExtraBrandPerson& who = g_brand_people[size_t(members[size_t(g_brand_row - 1)])];
        const int to = (g_brand_tab + 1) % BrandCount();
        if (BrandMove(base, who, to)) {
          std::vector<int> partners;
          for (const int p : ExtraUniverseTeamPartners(base, who.id))
            if (const ExtraBrandPerson* q = BrandPerson(p); q && !InTab(*q, to)) partners.push_back(p);
          if (!partners.empty()) g_ask_id = who.id, g_ask_tab = to, g_ask_partners = partners, g_page = 72;
          g_brand_row = std::min(g_brand_row, int(BrandMembers(g_brand_tab).size()));
        }
        g_wait_release = true;
      }
      if (pressed & X_INPUT_GAMEPAD_X) {
        g_pick_row = 0, g_pick_marked.clear(), g_brand_msg.clear();
        g_page = 71;
        g_wait_release = true;
      }
      if (pressed & X_INPUT_GAMEPAD_B) {  // (48 C: back to the brands' cards)
        g_page = 73, g_brands_row = g_brand_tab;
        g_wait_release = true;
      }
    } else if (g_page == 73 || g_page == 74 || g_page == 75) {
      // the brands' cards (48 C, the drafts): up / down a card (RAW, SMACKDOWN, FREE AGENTS) or SAVE CHANGES / BACK; A
      // on a card - its superstars (page 70); SAVE CHANGES: the hub's own save after a move (as RESET UNIVERSE's - Main,
      // 1 December), left; BACK or B: after a move asked first (page 74: A yes - saved; B no - the moves undone), else left
      auto save_leave = [&]() {
        g_page = -1;
        g_wait_release = true;
        if (g_third_show != g_third_show_was) ExtraUniverseSetThirdBrandShow(g_third_show), g_third_show_was = g_third_show;
        if (g_brands_changed) {
          g_brands_changed = false;
          g_brand_undo.clear();
          g_save_started_at = std::chrono::steady_clock::now();
          g_saving = ExtraUniverseStartSave(guest_context, base) != 0;
          g_save_leaves = false;
          REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS left after changes - the hub's save {}", g_saving ? "started" : "NOT started");
        }
      };
      auto undo_leave = [&]() {
        for (auto it = g_brand_undo.rbegin(); it != g_brand_undo.rend(); ++it) {
          const auto& [id, brand, folder] = *it;
          ExtraUniverseSetBrand(base, id, brand);
          ExtraUniverseSetBrandFolder(id, folder);
          if (ExtraBrandPerson* q = BrandPerson(id)) q->brand = brand, q->folder = folder;
        }
        REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS left - {} moves undone, not saved{}", g_brand_undo.size(), g_third_show != g_third_show_was ? "; ECW's show as it was" : "");
        g_third_show = g_third_show_was;
        g_brand_undo.clear();
        g_brands_changed = false;
        g_page = -1;
        g_wait_release = true;
      };
      if (g_page == 74) {
        if (pressed & X_INPUT_GAMEPAD_A) save_leave();
        else if (pressed & X_INPUT_GAMEPAD_B) undo_leave();
        goto pad_done;
      }
      if (g_page == 75) {  // (release the brand's members - A yes: written at once, saved with the moves; B no)
        if ((pressed & X_INPUT_GAMEPAD_A) && g_release_tab >= 2 && g_release_tab < BrandCount() - 1) {
          const int n = ExtraUniverseReleaseBrand(base, TabFolder(g_release_tab));
          g_brand_people = ExtraUniverseBrandPeople(guest_context, base);
          if (n) g_brands_changed = true;
          g_brand_msg = std::to_string(n) + " RELEASED TO RAW / SMACKDOWN.";
        }
        if (pressed & (X_INPUT_GAMEPAD_A | X_INPUT_GAMEPAD_B)) g_page = 73, g_wait_release = true;
        goto pad_done;
      }
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_brands_row = std::min(g_brands_row + 1, BrandCount() + 1);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_brands_row = std::max(g_brands_row - 1, 0);
      // (49: ECW's card - LEFT / RIGHT its show: OFF, SUPERSTARS, a show of the player's)
      if (g_brands_row == 2 && (pressed & (X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT))) {
        std::vector<std::string> shows = {"off", "superstars"};
        for (const ExtraShow& sh : ExtraUniverseShows())  // (not a show that is its own brand)
          if (sh.stock.empty() && std::none_of(g_custom_brands.begin(), g_custom_brands.end(), [&](const auto& b) { return b.first == sh.folder; }))
            shows.push_back("show:" + sh.folder);
        int at = 1;
        for (int i = 0; i < int(shows.size()); ++i)
          if (shows[size_t(i)] == g_third_show) at = i;
        const int n = int(shows.size());
        at = (at + ((pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : -1) + n) % n;
        g_third_show = shows[size_t(at)];
      }
      const bool changed = g_brands_changed || g_third_show != g_third_show_was;
      const bool back = (pressed & X_INPUT_GAMEPAD_B) || (g_brands_row == BrandCount() + 1 && (pressed & X_INPUT_GAMEPAD_A));
      // (49: X on ECW's or a custom brand's card - the way back: its members released to RAW / SmackDown, asked first)
      if ((pressed & X_INPUT_GAMEPAD_X) && g_brands_row >= 2 && g_brands_row < BrandCount() - 1 && !BrandMembers(g_brands_row).empty()) {
        g_release_tab = g_brands_row;
        g_page = 75;
        g_wait_release = true;
        goto pad_done;
      }
      if (g_brands_row < BrandCount() && (pressed & X_INPUT_GAMEPAD_A)) {
        g_brand_tab = g_brands_row;
        if (!g_brand_keep_row) g_brand_row = 0;
        g_brand_keep_row = false;
        g_brand_msg.clear();
        g_page = 70;
        g_wait_release = true;
      } else if (g_brands_row == BrandCount() && (pressed & X_INPUT_GAMEPAD_A)) {
        save_leave();
      } else if (back) {
        if (changed) {
          g_page = 74;
          g_wait_release = true;
          REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS - BACK after moves: asked to save");
        } else {
          g_page = -1;
          g_wait_release = true;
        }
      }
    } else if (g_page == 71) {
      // ADD SUPERSTAR: everyone not on the brand - A marks / unmarks, START moves the marked ones here, B back
      const std::vector<int> others = BrandOthers(g_brand_tab);
      const int count = int(others.size());
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_pick_row = std::min(g_pick_row + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_pick_row = std::max(g_pick_row - 1, 0);
      if (count && (pressed & X_INPUT_GAMEPAD_A)) {
        const int id = g_brand_people[size_t(others[size_t(g_pick_row)])].id;
        const auto at = std::find(g_pick_marked.begin(), g_pick_marked.end(), id);
        if (at == g_pick_marked.end()) g_pick_marked.push_back(id); else g_pick_marked.erase(at);
      }
      if (pressed & X_INPUT_GAMEPAD_START) {
        int moved = 0, refused = 0;
        for (const int id : g_pick_marked)
          if (ExtraBrandPerson* who = BrandPerson(id)) (BrandMove(base, *who, g_brand_tab) ? moved : refused)++;
        REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS - ADD SUPERSTAR to {}: {} moved, {} refused", TabName(g_brand_tab), moved, refused);
        if (!refused) g_brand_msg = std::to_string(moved) + " MOVED TO " + TabName(g_brand_tab) + ".";
        g_pick_marked.clear();
        g_page = 70, g_brand_row = 0;
        g_wait_release = true;
      } else if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 70;
        g_wait_release = true;
      }
    } else if (g_page == 72) {
      // a tag team's member moved: the partner(s) too (A), or only them (B) - the game's own brand page leaves a team
      // as it is either way
      if (pressed & (X_INPUT_GAMEPAD_A | X_INPUT_GAMEPAD_B)) {
        if (pressed & X_INPUT_GAMEPAD_A)
          for (const int p : g_ask_partners)
            if (ExtraBrandPerson* q = BrandPerson(p)) BrandMove(base, *q, g_ask_tab);
        REXLOG_INFO("[svr2011] universe edit: EDIT BRANDS - {}'s team partners {}", g_ask_id, (pressed & X_INPUT_GAMEPAD_A) ? "moved too" : "left");
        g_brand_row = std::min(g_brand_row, int(BrandMembers(g_brand_tab).size()));
        g_page = 70;
        g_wait_release = true;
      }
    } else if (g_page == 20) {
      // DIVISIONS: up / down a superstar, left / right the division (written at once), B back to the belts
      const int count = int(g_people.size());
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_person_row = std::min(g_person_row + 1, std::max(0, count - 1));
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_person_row = std::max(g_person_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (step && g_person_row < count) {
        ExtraPerson& who = g_people[size_t(g_person_row)];
        who.division = (who.division + step + 3) % 3;
        ExtraUniverseSetDivision(who.id, who.division);
        REXLOG_INFO("[svr2011] universe edit: DIVISIONS - {} ({}) {}", who.name, who.id, who.division == 1 ? "world" : who.division == 2 ? "mid-card" : "both");
      }
      if (pressed & X_INPUT_GAMEPAD_B) {
        g_page = 2, g_page_row = 8;
        g_wait_release = true;
      }
    } else if (g_page == 2 || g_page == 13) {
      // EDIT CHAMPIONSHIPS: up / down a belt's row, left / right its title, B or A back (written when it changed).
      // Its last row, DIVISIONS: A opens the second page.
      // (and its eleventh row, TAG TEAMS: left / right - as the game decides, or teams that last; written at once)
      // (48 B, the drafts: rows 11 SAVE CHANGES - written, left - and 12 CANCEL - left unwritten; B with a change asks
      // first, page 13 - A yes, B no; without, B leaves. Left: back to EDIT SHOW when it was opened from there.)
      auto leave = [&](bool write) {
        if (write && g_page_changed) ExtraUniverseSetTitles(g_belts);
        REXLOG_INFO("[svr2011] universe edit: EDIT CHAMPIONSHIPS left ({})", !g_page_changed ? "no change" : write ? "the belts written" : "NOT written - cancelled");
        if (g_champ_from_show) g_page = 10, g_page_row = -1, g_page_changed = g_show_changed_kept, g_champ_from_show = false;
        else g_page = -1;
        g_wait_release = true;
      };
      if (g_page == 13) {
        if (pressed & X_INPUT_GAMEPAD_A) leave(true);
        else if (pressed & X_INPUT_GAMEPAD_B) leave(false);
        goto pad_done;
      }
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 12);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (g_page_row >= 11) {  // (SAVE CHANGES / CANCEL)
        if (pressed & X_INPUT_GAMEPAD_A) {
          leave(g_page_row == 11);
          goto pad_done;
        }
      } else if (g_page_row == 10) {
        if (step) ExtraUniverseSetTeamsLast(!ExtraUniverseTeamsLast());
      } else if (g_page_row == 9) {  // RANKINGS: the third page, on the first singles title of the table
        if (pressed & X_INPUT_GAMEPAD_A) {
          if (g_page_changed) ExtraUniverseSetTitles(g_belts);
          g_page_changed = false;
          g_rank_title = g_belts[0], g_rank_row = 1;
          g_rank_sets = ExtraUniverseRankSets(), g_rank_set = 0;
          g_ranks = ExtraUniverseRanking(guest_context, base, g_rank_title);
          g_page = 21;
          g_wait_release = true;
          pressed = uint16_t(pressed & ~X_INPUT_GAMEPAD_A);
          REXLOG_INFO("[svr2011] universe edit: RANKINGS opened (title {}, {} lines)", g_rank_title, g_ranks.size());
        }
      } else if (g_page_row == 8) {
        if (pressed & X_INPUT_GAMEPAD_A) {
          if (g_page_changed) ExtraUniverseSetTitles(g_belts);
          g_page_changed = false;
          g_people = ExtraUniversePeople(base);
          g_person_row = 0;
          g_page = 20;
          g_wait_release = true;
          pressed = uint16_t(pressed & ~X_INPUT_GAMEPAD_A);
          REXLOG_INFO("[svr2011] universe edit: DIVISIONS opened ({} people)", g_people.size());
        }
      } else if (step) {
        // the titles in a round, 0-13. One that does not fit the row, or that another row has, is passed over (the
        // tag team title alone may be both brands').
        int at = std::clamp(g_belts[size_t(g_page_row)], 0, 13);
        for (int tries = 0; tries < 14; ++tries) {
          at = (at + step + 14) % 14;
          bool ok = ExtraUniverseTitleFits(at, g_page_row) && ExtraUniverseTitleHeld(base, at);
          for (int k = 0; k < 8; ++k)
            if (k != g_page_row && g_belts[size_t(k)] == at && !(k % 4 == 1 && g_page_row % 4 == 1)) ok = false;
          if (ok) break;
        }
        g_belts[size_t(g_page_row)] = at;
        g_page_changed = true;
      }
      if (pressed & X_INPUT_GAMEPAD_B) {
        if (g_page_changed) {
          g_page = 13;
          g_wait_release = true;
          REXLOG_INFO("[svr2011] universe edit: EDIT CHAMPIONSHIPS - B with changes: asked to save");
        } else {
          leave(false);
        }
      }
    } else {
      // EDIT SCHEDULE: up / down a day, left / right its show, B or A back (the plan written when it changed)
      if (act & X_INPUT_GAMEPAD_DPAD_DOWN) g_page_row = std::min(g_page_row + 1, 6);
      if (act & X_INPUT_GAMEPAD_DPAD_UP) g_page_row = std::max(g_page_row - 1, 0);
      const int step = (pressed & X_INPUT_GAMEPAD_DPAD_RIGHT) ? 1 : (pressed & X_INPUT_GAMEPAD_DPAD_LEFT) ? -1 : 0;
      if (step && !g_choices.empty()) {
        std::string& t = g_tokens[size_t(g_page_row)];
        int at = 0;
        for (int i = 0; i < int(g_choices.size()); ++i)
          if (g_choices[size_t(i)] == t) at = i;
        // (a stock show is on one day a week: one that another day has is passed over - free that day first)
        for (int tries = 0; tries < int(g_choices.size()); ++tries) {
          at = (at + step + int(g_choices.size())) % int(g_choices.size());
          const std::string& c = g_choices[size_t(at)];
          bool taken = false;
          if (c == "raw" || c == "smackdown" || c == "superstars")
            for (int d = 0; d < 7; ++d) taken |= d != g_page_row && g_tokens[size_t(d)] == c;
          if (!taken) break;
        }
        t = g_choices[size_t(at)];
        g_page_changed = true;
      }
      if (pressed & (X_INPUT_GAMEPAD_B | X_INPUT_GAMEPAD_A)) {
        if (g_page_changed) ExtraUniverseSetPlan(base, g_tokens);
        REXLOG_INFO("[svr2011] universe edit: EDIT SCHEDULE left ({})", g_page_changed ? "the plan written" : "no change");
        g_page = -1;
        g_wait_release = true;
      }
    }
  }
pad_done:

  if (!g_title_text) {
    g_title_text = Text(kTitle);
    for (int i = 0; i < kRows; ++i) g_row_text[size_t(i)] = Text(kRowText[i]);
    g_create_title_text = Text(kCreateTitle);
    for (int i = 0; i < kCreateRows; ++i) g_create_text[size_t(i)] = Text(kCreateText[i]);
  }

  // ---- the left menu: our sprites after the game's, in a copy of the arrangement on screen
  {
    Copy& c = g_copies[kMenu];
    uint32_t count = 0;
    group(uint32_t(6 + open), &count);
    if (!Begin(base, c, rd(flags + uint32_t(open) * kRec + 192), count)) return;
    if (!g_active) {
      // closed: a bar and its text under the game's menu
      const float y = (open == 1 || open == 3) ? 90.0f : 132.0f;  // (all closed: MY WWE ends at 88; one open: at 130)
      Add(base, c, wwe + 0 * kRec, y);  // (a closed item's bar: CREATE, then EDIT UNIVERSE)
      AddText(base, c, wwe + 11 * kRec, y, g_create_title_text, RdF(base + wwe + 11 * kRec + 200));
      Add(base, c, wwe + 0 * kRec, y + 18.0f);
      AddText(base, c, wwe + 11 * kRec, y + 18.0f, g_title_text, RdF(base + wwe + 11 * kRec + 200));
    } else {
      // open (the arrangement is MY WWE's): its frame, rows and their texts hidden, its bar drawn closed
      const float lit = g_page < 0 ? 1.0f : 0.47f;  // (the cursor in the panel: the menu dimmed, as the game's)
      for (uint32_t i : {4u, 5u, 6u, 7u, 8u, 9u, 10u, 16u, 17u}) Wr32(base + c.buffer + i * kRec + 196, 1);
      Wr32(base + c.buffer + 15 * kRec + 196, 1);  // (MY WWE's text: drawn again below, over its closed bar)
      for (uint32_t i = 11; i <= 14; ++i)
        for (uint32_t o : {200u, 204u, 208u}) WrF(base + c.buffer + i * kRec + o, lit);
      Add(base, c, wwe + 0 * kRec, 72.0f);
      {  // (a closed item's height and colour, as MATCHES' text)
        const uint32_t t = AddText(base, c, wwe + 15 * kRec, 72.0f, rd(wwe + 15 * kRec + 216), lit);
        std::memcpy(base + t + 40, base + wwe + 11 * kRec + 40, 16);
      }
      // (the heading the cursor is in drawn open - a frame with its rows; the other one as a closed bar: CREATE
      // above the frame, EDIT UNIVERSE under it)
      const int all = g_menu == 0 ? kCreateRows : kRows;
      const int n = std::min(all, kMenuShown);                       // (the rows in sight)
      const int shown_from = std::clamp(g_row - (n - 1), 0, all - n);  // (a window that keeps the cursor's row in sight)
      auto closed = [&](float y, uint32_t text) {
        Add(base, c, wwe + 0 * kRec, y);
        const uint32_t t = AddText(base, c, wwe + 15 * kRec, y, text, lit);
        std::memcpy(base + t + 40, base + wwe + 11 * kRec + 40, 16);
      };
      if (g_menu == 1) closed(90.0f, g_create_title_text);
      const float top = g_menu == 1 ? 108.0f : 90.0f;
      Add(base, c, wwe + 4 * kRec, top);                               // the frame: top
      const uint32_t middle = Add(base, c, wwe + 5 * kRec, top + 8);    // middle, stretched to the rows
      WrF(base + middle + 24, 42.0f + 18.0f * float(n - 2));
      Add(base, c, wwe + 6 * kRec, top + 50 + 18.0f * float(n - 2));  // bottom
      AddText(base, c, wwe + 15 * kRec, top + 1, g_menu == 0 ? g_create_title_text : g_title_text, lit);
      for (int i = 0; i < n; ++i) {
        const int row = shown_from + i;
        const float y = top + 17 + 18.0f * float(i);
        Add(base, c, wwe + (row == g_row ? 9u : 7u) * kRec, y);  // (the selected row's bar, or a row's)
        AddText(base, c, wwe + 16 * kRec, y, g_menu == 0 ? g_create_text[size_t(row)] : g_row_text[size_t(row)], lit);
      }
      if (g_menu == 0) closed(top + 42.0f + 18.0f * float(n - 1), g_title_text);
    }
    End(base, c);
  }
  if (!g_active) return;

  // ---- the right panel: our page in copies of the team list's groups
  const uint32_t panel = rd(root + 136), pgroups = panel && rd(panel) == rd(layout) ? rd(panel + 12) : 0;
  if (!pgroups) return;
  const uint32_t base_set = rd(pgroups + 1 * 12 + 4);   // group 1: "team_management" -> group 2
  const uint32_t frame = rd(pgroups + 2 * 12 + 4);      // group 2: its 8 "name_set01" -> group 3
  const uint32_t list_set = rd(pgroups + 10 * 12 + 4);  // group 10: "teamlist_set" -> group 11
  if (!base_set || !frame || !list_set || rd(pgroups + 2 * 12) != 13 || rd(pgroups + 11 * 12) != 51) return;
  // (48 D: the game's own forms on the same layout - group 15 the team's MEMBERS form, 17 its ENTRANCE form - whose
  // parts our forms are drawn from, copied into the list's group: the same panel, both sets at 240, 17)
  const uint32_t members_form = rd(pgroups + 15 * 12) == 22 ? rd(pgroups + 15 * 12 + 4) : 0;
  const uint32_t entrance_form = rd(pgroups + 17 * 12) == 28 ? rd(pgroups + 17 * 12 + 4) : 0;
  const bool forms_found = members_form && entrance_form && std::memcmp(base + members_form + 96, "wideuse02_01", 13) == 0 &&
                           std::memcmp(base + members_form + 5 * kRec + 96, "wideuse14_06", 13) == 0 &&
                           std::memcmp(base + entrance_form + 6 * kRec + 96, "wideuse02_03A", 14) == 0 &&
                           std::memcmp(base + entrance_form + 11 * kRec + 96, "corsor01R_a_type", 17) == 0;
  // (and group 13, the team's menu - TEAM NAME ... SAVE - whose centred texts and blue SAVE bar our questions take)
  const uint32_t menu_form = rd(pgroups + 13 * 12) == 15 ? rd(pgroups + 13 * 12 + 4) : 0;
  const bool menu_found = menu_form && std::memcmp(base + menu_form + 96, "wideuse02_01", 13) == 0 &&
                          std::memcmp(base + menu_form + 4 * kRec + 96, "wideuse14_05", 13) == 0 &&
                          std::memcmp(base + menu_form + 10 * kRec + 96, "font000_01", 11) == 0;
  // Test aid SVR2011_TEST_BANKS (48, the drafts' step 0): once on a page of ours, every texture bank hanging off the hub's
  // root (objects of the hub bank's class: root + 228 is the hub's own) asked for a few pictures the drafts want - belt art,
  // brand logos, show logos - and the answers logged.
  if (static bool banks_done = false; !banks_done && guest_context && std::getenv("SVR2011_TEST_BANKS")) {
    banks_done = true;
    const uint32_t hub_bank = rd(root + 228);
    static const char* const kAsk[] = {"belt_WWE", "belt_ECW", "belt_WorldTag", "BG_wwe", "BG_ECW", "BG_Cruiser", "brandlogo_ECW",
                                       "brandlogo_FA", "brandlogo_RAW", "PPV_raw", "PPV_super", "PPV_BG_raw"};
    // (the root and the layouts it holds - the hub's, MY WWE's, the TEAMS screen's, the bar's)
    std::vector<uint32_t> told;
    for (const uint32_t owner : {root, rd(root + 52), rd(root + 124), rd(root + 128), rd(root + 132), rd(root + 136)})
    for (uint32_t o = 0; owner && hub_bank && o < 2048; o += 4) {
      const uint32_t b = rd(owner + o);
      if (!b || (b & 3) || (b >> 24) != (hub_bank >> 24) || rd(b) != rd(hub_bank)) continue;
      if (std::find(told.begin(), told.end(), b) != told.end()) continue;
      told.push_back(b);
      std::string has;
      for (const char* n : kAsk) has += fmt::format(" {}={}", n, ExtraUniverseBankHas(guest_context, base, b, n) ? 1 : 0);
      REXLOG_INFO("[svr2011] universe edit: test - bank at {:08X} + {} ({:08X}):{}", owner, o, b, has);
    }
  }
  static const char* const kDay[7] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};
  // (the page drawn: EDIT UNIVERSE's row; under CREATE the show's page as EDIT SHOWS', else CREATE's own - 9)
  const int prow = g_page == 2 || g_page == 13 ? 2 : g_menu == 1 ? g_row : (g_page == 10 || g_page == 11 || g_page == 12) ? 1 : g_page == 30 ? 30 : g_page == 40 ? 40 : g_page == 50 ? 50 : (g_page == 51 || g_page == 52) ? 52 : (g_page == 60 || g_page == 61) ? 60 : (g_page == 62 || g_page == 63) ? 62 : (g_page == 31 || g_page == 32) ? 31 : 9;
  const char* const page_title = g_menu == 0 && g_page == 10 && g_show.stock == "ppv" ? kCreateText[3] : prow == 40 ? kCreateText[4] : prow == 50 ? kCreateText[5] : prow == 52 ? kCreateText[6] : prow >= 60 && prow <= 62 ? kCreateText[7] : prow == 31 ? kCreateText[2] : prow == 30 ? kCreateText[1] : prow >= 9 ? kCreateText[std::clamp(g_row, 0, kCreateRows - 1)] : kRowText[prow];
  // The page: rows of a label and a value in two columns (the value in < > on the cursor's row), and up to two
  // lines of help at the bottom of the panel, under the rows. Stripes only behind rows in use.
  struct Row {
    std::string label, value;
  };
  std::vector<Row> rows;
  std::vector<std::string> help;
  int bar_row = g_page == 0 || g_page == 2 ? g_page_row : -1;  // (the selected row's bar)
  // (the list's form, as the game's TEAMS list - EXTRA_UNIVERSE.md 48: its heading word; the numbers of a list of
  // things - number_first + 1 on rows number_row0.. for number_count rows; the scroll bar when a list is longer than
  // the rows shown)
  std::string list_head;
  int number_first = 0, number_row0 = 0, number_count = 0;
  int scroll_total = 0, scroll_first = 0, scroll_shown = 0;
  auto numbered = [&](int first, int count, int shown, int row0 = 0) {
    number_first = first, number_row0 = row0, number_count = std::max(0, std::min(count - first, shown));
    scroll_total = count, scroll_first = first, scroll_shown = shown;
  };
  auto upper = [](std::string t) {
    for (char& ch : t) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    return t;
  };
  auto arena_mod_name = [](const std::string& folder) {  // (read once a folder: this runs every frame)
    static std::string of, name;
    if (of != folder) of = folder, name = ExtraUniverseArenaModName(folder);
    return name;
  };
  static const char* const kStage[5] = {"", "", "THE FINAL", "", "SEMI-FINALS"};
  auto stage_name = [](const ExtraTournament& t) {
    if (t.winner >= 0) return std::string("OVER");
    if (t.qualifying && t.stage == 0) return std::string("QUALIFYING NIGHT");
    return std::string(t.alive.size() == 2 ? "THE FINAL" : t.alive.size() == 4 ? "SEMI-FINALS" : "QUARTER-FINALS");
  };
  (void)kStage;
  if (prow == 62 && g_page == 63) {
    rows.push_back({"REMOVE " + (g_div_row < int(g_divs.size()) ? upper(g_divs[size_t(g_div_row)].name) : std::string()) + "?", ""});
    rows.push_back({"A: REMOVE IT", ""});
    rows.push_back({"B: KEEP IT", ""});
    help = {"ITS TITLE IS OPEN TO EVERYBODY AGAIN."};
  } else if (prow == 62) {
    const int count = int(g_divs.size());
    const int first = std::clamp(g_div_row - (kListRows - 1), 0, std::max(0, count + 1 - kListRows));
    for (int i = first; i < count + 1 && i < first + kListRows; ++i) {
      if (i == count) {
        rows.push_back({"NEW DIVISION", ""});
        continue;
      }
      const ExtraDivision& d = g_divs[size_t(i)];
      rows.push_back({upper(d.name), std::string(ExtraUniverseTitleName(d.title)) + ", " + std::to_string(d.members.size())});
    }
    list_head = "DIVISION";
    numbered(first, count, kListRows);
    scroll_total = count + 1;
    help = g_div_row < count ? std::vector<std::string>{"A: CHANGE IT.   X: REMOVE IT."} : std::vector<std::string>{"A: A NEW ONE - ITS NAME FIRST.", "ONLY A DIVISION'S MEMBERS GO AFTER ITS TITLE."};
    bar_row = g_div_row - first;
  } else if (prow == 60 && g_page == 61) {
    const int count = int(g_div_people.size());
    const int first = std::clamp(g_div_person - (kListRows - 1), 0, std::max(0, count - kListRows));
    for (int i = first; i < count && i < first + kListRows; ++i) {
      const ExtraRank& r = g_div_people[size_t(i)];
      rows.push_back({upper(r.name), std::find(g_div.members.begin(), g_div.members.end(), r.id) != g_div.members.end() ? "IN" : ""});
    }
    list_head = "SUPERSTAR";
    numbered(first, count, kListRows);
    if (!count) rows.push_back({"THE SHOW HAS NOBODY FOR IT", ""});
    help = {"A: IN OR OUT.   B: BACK.", std::to_string(g_div.members.size()) + " MEMBERS."};
    bar_row = g_div_person - first;
  } else if (prow == 60) {
    rows.push_back({"NAME", upper(g_div.name)});
    rows.push_back({"SHOW", g_div_show < int(g_div_shows.size()) ? upper(g_div_shows[size_t(g_div_show)].name) : std::string("RAW")});
    rows.push_back({"TITLE", ExtraUniverseTitleName(g_div.title)});
    rows.push_back({"CLOSED", g_div.closed ? "YES" : "NO"});
    rows.push_back({"MATCHES AMONG ITS OWN", g_div.matches ? "YES" : "NO"});
    rows.push_back({"MEMBERS", std::to_string(g_div.members.size())});
    rows.push_back({"SAVE", ""});
    if (!g_div_message.empty()) help = {g_div_message};
    else switch (g_page_row) {
      case 0: help = {"Y: TYPE THE NAME AGAIN."}; break;
      case 2: help = {"ONLY ITS MEMBERS GO AFTER THIS TITLE."}; break;
      case 3: help = {"CLOSED: ITS MEMBERS GO AFTER NO OTHER SINGLES TITLE.", "ONE CLOSED DIVISION A SUPERSTAR."}; break;
      case 4: help = {"THE SHOW'S EXTRA MATCHES PUT MEMBERS", "AGAINST MEMBERS."}; break;
      case 5: help = {"A: PICK THEM."}; break;
      case 6: help = {"A: WRITE IT.   B: LEAVE WITHOUT."}; break;
      default: help = {"THE SHOW ITS MEMBERS ARE ON."}; break;
    }
    bar_row = g_page_row;
  } else if (prow == 50) {
    const int people = int(g_riv_people.size());
    auto person = [&](int at) { return at < people ? upper(g_riv_people[size_t(at)].name) : std::string("NOBODY"); };
    int title = -1;
    for (const int at : {g_new_riv.a, g_new_riv.b})
      if (at < people && title < 0) title = ExtraUniverseTitleOf(base, g_riv_people[size_t(at)].id);
    rows.push_back({"NAME", upper(g_new_riv.name)});
    rows.push_back({"SHOW", g_new_riv.show < int(g_tour_shows.size()) ? upper(g_tour_shows[size_t(g_new_riv.show)].name) : std::string("RAW")});
    rows.push_back({"DIVISION", g_new_riv.women ? "WOMEN'S" : "MEN'S"});
    rows.push_back({"SUPERSTAR", person(g_new_riv.a)});
    rows.push_back({"AGAINST", person(g_new_riv.b)});
    rows.push_back({"FINAL MATCH", kFinalRules[g_new_riv.rule].name});
    rows.push_back({"FOR THE TITLE", title < 0 ? std::string("NEITHER IS A CHAMPION") : g_new_riv.for_title ? std::string("YES: ") + ExtraUniverseTitleName(title) : std::string("NO")});
    rows.push_back({"START", ""});
    if (!g_riv_message.empty()) help = {g_riv_message};
    else switch (g_page_row) {
      case 0: help = {"Y: TYPE THE NAME AGAIN."}; break;
      case 1: help = {"THE SHOW THEY MEET ON EVERY WEEK."}; break;
      case 5: help = {"THE MATCH THAT ENDS IT, AT THE NEXT PAY-PER-VIEW", "THEIR BRAND IS ON."}; break;
      case 6: help = {"THE FINAL FOR THE TITLE ONE OF THEM HOLDS."}; break;
      case 7: help = {"A: THEY ARE ENEMIES FROM NOW. A MATCH A WEEK,", "THEN THE FINAL. THEY STAY ENEMIES AFTER IT."}; break;
      default: help = {"THE SHOW'S SUPERSTARS BY RANKING,", "WITHOUT THOSE ALREADY IN A RIVALRY."}; break;
    }
    bar_row = g_page_row;
  } else if (prow == 52 && g_page == 52) {
    rows.push_back({"END " + (g_riv_row < int(g_rivs.size()) ? upper(g_rivs[size_t(g_riv_row)].name) : std::string()) + "?", ""});
    rows.push_back({"A: END IT", ""});
    rows.push_back({"B: KEEP IT", ""});
    help = {"IT LEAVES THE LIST. THE TWO STAY ENEMIES."};
  } else if (prow == 52) {
    if (g_rivs.empty()) {
      rows.push_back({"NO RIVALRY YET", ""});
      help = {"CREATE - CREATE RIVALRY MAKES ONE."};
    } else {
      const int count = int(g_rivs.size());
      const int first = std::clamp(g_riv_row - (kListRows - 1), 0, std::max(0, count - kListRows));
      for (int i = first; i < count && i < first + kListRows; ++i) {
        const ExtraRivalry& r = g_rivs[size_t(i)];
        rows.push_back({upper(r.name), r.state == 2 ? (r.winner_name.empty() ? std::string("OVER") : "OVER: " + upper(r.winner_name) + " WON")
                                       : r.state == 1 ? std::string("THE FINAL IS TONIGHT") : "WEEK " + std::to_string(r.weeks + 1) + ", " + std::to_string(r.days_left) + " DAYS LEFT"});
      }
      list_head = "RIVALRY";
      numbered(first, count, kListRows);
      const ExtraRivalry& r = g_rivs[size_t(std::clamp(g_riv_row, 0, count - 1))];
      std::string final = "ONE ON ONE";
      for (const FinalRule& f : kFinalRules)
        if (f.rule == r.rule) final = f.name;
      help = {upper(r.a_name) + " AGAINST " + upper(r.b_name) + ".", "THE FINAL: " + final + (r.for_title ? ", FOR THE TITLE." : ".") + "   X: END IT."};
      bar_row = g_riv_row - first;
    }
  } else if (prow == 40) {
    static const char* const kPlace[4] = {"WORLD", "TAG TEAM", "MID-CARD", "WOMEN'S"};
    if (g_belt_shows.empty()) {
      rows.push_back({"NO SHOW OF YOURS ON RAW OR SMACKDOWN", ""});
      help = {"CREATE - CREATE SHOW MAKES ONE."};
    } else {
      const ExtraShow& show = g_belt_shows[size_t(std::clamp(g_belt_show, 0, int(g_belt_shows.size()) - 1))];
      const int has = ExtraUniverseShowBelts(show.folder)[size_t(g_belt_place)];
      rows.push_back({"SHOW", upper(show.name)});
      rows.push_back({"PLACE", kPlace[g_belt_place & 3]});
      const std::string named = has >= 0 ? ExtraUniverseBeltName(has) : std::string();
      rows.push_back({"TITLE", has >= 0 ? (named.empty() ? std::string(ExtraUniverseTitleName(has)) : upper(named)) + " - ITS OWN" : g_belt_title >= 0 ? std::string(ExtraUniverseTitleName(g_belt_title)) : std::string("NONE FREE")});
      rows.push_back({has >= 0 ? "GIVE THE PLACE BACK" : "MAKE IT THE SHOW'S BELT", ""});
      if (!g_belt_message.empty()) help = {g_belt_message};
      else if (has >= 0) help = {"THE SHOW'S OWN BELT IN THIS PLACE.", "Y: NAME IT."};
      else help = {"A TITLE NO BRAND USES, DEFENDED ON THIS SHOW ONLY.", "IT STARTS VACANT: A TOURNAMENT CROWNS IT."};
      bar_row = g_page_row;
    }
  } else if (prow == 30) {
    static const char* const kNewRow[7] = {"NAME", "SHOW", "TITLE", "PRIZE", "SIZE", "QUALIFYING", "START"};
    const std::string show = g_new_tour.show < int(g_tour_shows.size()) ? upper(g_tour_shows[size_t(g_new_tour.show)].name) : std::string();
    rows.push_back({kNewRow[0], upper(g_new_tour.name)});
    rows.push_back({kNewRow[1], show});
    rows.push_back({kNewRow[2], ExtraUniverseTitleName(g_new_tour.title)});
    rows.push_back({kNewRow[3], g_new_tour.prize ? "THE TITLE (VACANT)" : "#1 CONTENDER"});
    rows.push_back({kNewRow[4], std::to_string(g_new_tour.size)});
    rows.push_back({kNewRow[5], g_new_tour.qualifying ? "A NIGHT BEFORE IT" : "NONE"});
    rows.push_back({kNewRow[6], ""});
    bar_row = g_page_row;
    if (!g_tour_message.empty()) help = {g_tour_message};
    else switch (g_page_row) {
      case 0: help = {"Y: TYPE THE NAME AGAIN."}; break;
      case 1: help = {"THE WEEKLY SHOW IT IS HELD ON, A ROUND A WEEK."}; break;
      case 2: help = {"ITS PEOPLE: THE TOP OF THIS TITLE'S RANKING."}; break;
      case 3: help = {"THE WINNER: #1 CONTENDER, OR CHAMPION OF A", "TITLE THAT HAS NONE."}; break;
      case 4: help = {"4 OR 8 SUPERSTARS IN THE BRACKET."}; break;
      case 5: help = {"A NIGHT OF MATCHES FOR THE BRACKET'S PLACES:", "TWICE AS MANY SUPERSTARS TAKE PART."}; break;
      default: help = {"A: IT STARTS WITH THE SHOW'S NEXT NIGHT", "(NOT TONIGHT'S: ITS PEOPLE CAN STILL BE CHANGED)."}; break;
    }
  } else if (prow == 31 && g_page == 32) {
    const bool over = g_tour_at < int(g_tours.size()) && g_tours[size_t(g_tour_at)].winner >= 0;  // (decided: only its line goes)
    rows.push_back({std::string(over ? "TAKE " : "CANCEL ") + (g_tour_at < int(g_tours.size()) ? upper(g_tours[size_t(g_tour_at)].name) : std::string()) + (over ? " OFF THE LIST?" : "?"), ""});
    rows.push_back({over ? "A: TAKE IT OFF" : "A: CANCEL IT", ""});
    rows.push_back({"B: KEEP IT", ""});
    help = {over ? "ITS WINNER KEEPS THE PRIZE." : "ITS MATCHES ALREADY ON A CARD STAY FOR THE NIGHT."};
  } else if (prow == 31) {
    if (g_tours.empty()) {
      rows.push_back({"NO TOURNAMENT YET", ""});
      help = {"CREATE - CREATE TOURNAMENT MAKES ONE."};
    } else {
      const ExtraTournament& t = g_tours[size_t(std::clamp(g_tour_at, 0, int(g_tours.size()) - 1))];
      rows.push_back({upper(t.name), stage_name(t)});
      if (t.winner >= 0) {
        rows.push_back({"WINNER", upper(t.winner_name)});
        bar_row = 0;
      } else {
        // (the people one a row, a pair's second marked; a window of the list that keeps the cursor's row in sight)
        const int count = int(t.alive.size()), lines = kListRows - 1;
        const int first = std::clamp(g_tour_row - 1 - (lines - 1), 0, std::max(0, count - lines));
        for (int i = first; i < count && i < first + lines; ++i) {
          const bool fought = i / 2 < t.pos;
          bool through = false;
          for (const int id : t.winners) through |= id == t.alive[size_t(i)];
          rows.push_back({std::string(i % 2 ? "   VS " : "") + upper(t.alive_names[size_t(i)]), fought ? (through ? "THROUGH" : "OUT") : std::string()});
        }
        bar_row = g_tour_row == 0 ? 0 : 1 + (g_tour_row - 1 - first);
      }
      help = {g_tour_row == 0 ? std::string(t.prize ? "FOR THE VACANT " : "FOR THE #1 CONTENDER'S PLACE: ") + ExtraUniverseTitleName(t.title) + (t.prize ? " TITLE." : ".")
              : !t.started ? std::string("LEFT / RIGHT: ANOTHER SUPERSTAR IN THIS PLACE.") : std::string("UNDER WAY: THE PLACES ARE SET."),
              t.winner >= 0 ? "X: TAKE IT OFF THE LIST." : "X: CANCEL THE TOURNAMENT."};
    }
  } else if (prow == 9) {
    if (g_row == 1) {
      rows.push_back({"CREATE TOURNAMENT", ""});
      help = {"A BRACKET OF 4 OR 8 ON A WEEKLY SHOW,", "FOR A #1 CONTENDER'S PLACE OR A VACANT TITLE."};
    } else if (g_row == 2) {
      const std::vector<ExtraTournament> all = ExtraUniverseTournaments(base);
      for (size_t i = 0; i < all.size() && i < size_t(kListRows); ++i) rows.push_back({upper(all[i].name), stage_name(all[i])});
      if (all.empty()) rows.push_back({"NO TOURNAMENT YET", ""});
      help = {"THE BRACKETS: WHO IS THROUGH, WHO IS NEXT."};
    } else if (g_row == 7) {
      rows.push_back({"CREATE DIVISION", ""});
      help = {"A NAMED GROUP AROUND ONE TITLE OF A SHOW:", "ONLY ITS MEMBERS GO AFTER IT."};
    } else if (g_row == 5) {
      rows.push_back({"CREATE RIVALRY", ""});
      help = {"TWO SUPERSTARS OF A SHOW MADE ENEMIES: A MATCH A WEEK,", "A FINAL AT THE NEXT PAY-PER-VIEW."};
    } else if (g_row == 6) {
      const std::vector<ExtraRivalry> all = ExtraUniverseRivalries(base);
      for (size_t i = 0; i < all.size() && i < size_t(kListRows); ++i) rows.push_back({upper(all[i].name), all[i].state == 2 ? "OVER" : "RUNNING"});
      if (all.empty()) rows.push_back({"NO RIVALRY YET", ""});
      help = {"THE RIVALRIES: WHO, HOW LONG, HOW THEY ENDED."};
    } else if (g_row == 4) {
      rows.push_back({"CREATE BELT", ""});
      help = {"A BELT OF ITS OWN FOR ONE OF YOUR SHOWS:", "A TITLE NO BRAND USES, VACANT UNTIL A TOURNAMENT."};
    } else if (g_row == 3) {
      rows.push_back({"CREATE PAY-PER-VIEW", ""});
      help = {"A MONTH'S EVENT MADE YOURS: ITS NAME, WHOSE NIGHT IT IS.", "ITS LOGO AND ARENA STAY THE GAME'S."};
    } else {
      rows.push_back({"CREATE SHOW", ""});
      help = {"A NEW SHOW OF YOUR OWN.", "ITS NAME FIRST, THEN ITS DAY AND BASE SHOW."};
    }
  } else if (prow == 1 && g_page == 12) {
    // (48, the drafts: B on a show's page with changes - the game's MY WWE question)
    rows.push_back({"WOULD YOU LIKE TO SAVE THESE SETTINGS?", ""});
    rows.push_back({"A: YES", ""});
    rows.push_back({"B: NO", ""});
    help = {upper(g_show.name) + ": THE CHANGES ARE NOT WRITTEN YET."};
  } else if (prow == 1 && g_page == 11) {
    rows.push_back({"DELETE " + upper(g_show.name) + "?", ""});
    rows.push_back({"A: DELETE", ""});
    rows.push_back({"B: CANCEL", ""});
    help = {"THE SHOW LEAVES THE GAME.", "ITS DAY GOES BACK TO THE GAME'S OWN SHOW."};
  } else if (prow == 0) {
    const std::array<std::string, 7> tokens = g_page == 0 ? g_tokens : ExtraUniversePlanTokens();
    for (int d = 0; d < 7; ++d) rows.push_back({kDay[d], ExtraUniverseChoiceName(tokens[size_t(d)])});
    list_head = "DAY";
    help = {"ONE SHOW A DAY. PAY-PER-VIEW SUNDAYS STAY.", "TODAY'S SHOW CHANGES AFTER THE NEXT EVENT."};
  } else if (prow == 1 && g_page == 10) {
    static const char* const kTitles[4] = {"PPV ONLY", "MONTHLY", "EVERY 2 WEEKS", "EVERY WEEK"};
    static const char* const kContenders[3] = {"GAME'S OWN", "SHOWN", "NONE"};
    rows.push_back({"SHOW", upper(g_show.name)});
    if (g_show.stock.empty()) {
      rows.push_back({"DAY", g_show_day < 0 ? "NOT ON THE SCHEDULE" : kDay[g_show_day]});
      rows.push_back({"BASE SHOW", g_show.base == 2 ? "SMACKDOWN" : g_show.base == 4 ? "SUPERSTARS" : "RAW"});
      rows.push_back({"ARENA", g_show.arena_mod.empty() ? std::string(ExtraUniverseArenaName(g_show.arena)) : upper(arena_mod_name(g_show.arena_mod))});
    }
    if (g_show.stock != "ppv") {
      rows.push_back({"TITLE MATCHES", kTitles[g_show.title_matches & 3]});
      rows.push_back({"#1 CONTENDERS", kContenders[g_show.contenders % 3]});
    }
    const bool ppv_page = g_show.stock == "ppv";
    // (the pay-per-view: MATCHES and the twelve events, eight lines of them at a time with the cursor's in sight)
    const int ppv_first = ppv_page ? std::clamp(g_page_row - 7, 0, 14 - 8) : 0;
    if (!ppv_page || ppv_first == 0) rows.push_back({"MATCHES", g_show.matches ? std::to_string(g_show.matches) : std::string("GAME'S OWN")});
    if (ppv_page)
      for (int f = std::max(1, ppv_first); f < ppv_first + 8 && f < 13; ++f) {  // (the events; CUTSCENES below)
        const int m = PpvMonth(f - 1);
        const std::string& w = g_ppv[size_t(m)];
        std::string value = w.empty() ? "BOTH BRANDS" : w == "raw" ? "RAW" : w == "smackdown" ? "SMACKDOWN" : w == "ecw" ? "ECW" : upper(w.substr(5));
        // (49, 6d: ECW's or a custom brand's night - under 14 members its last cards keep other brands' people)
        if (w == "ecw" || (w.rfind("show:", 0) == 0 && ShowIsBrand(w.substr(5)))) {
          static std::map<std::string, int> counts;  // (members a brand: counted once a second - the page draws every frame)
          static std::chrono::steady_clock::time_point counted{};
          if (std::chrono::steady_clock::now() - counted > std::chrono::seconds(1) && guest_context) {
            counted = std::chrono::steady_clock::now(), counts.clear();
            for (const ExtraBrandPerson& q : ExtraUniverseBrandPeople(guest_context, base))
              if (q.brand == 2) ++counts[q.folder];
          }
          const int n = counts[w == "ecw" ? std::string() : w.substr(5)];
          if (n < 14) value += " - 14 FOR A FULL PAY-PER-VIEW";
        }
        for (const ExtraShow& sh : g_shows)
          if (sh.stock.empty() && "show:" + sh.folder == w) value = upper(sh.name);
        rows.push_back({upper(g_ppv_own[size_t(m)].empty() ? g_ppv_name[size_t(m)] : g_ppv_own[size_t(m)]), value});
      }
    if (g_show.stock.empty()) {
      std::string look = "ITS OWN";  // (a look that is gone reads as its own: so it is drawn too)
      for (const ExtraLook& l : g_looks)
        if (l.token == g_show.look) look = upper(l.name);
      rows.push_back({"LOOK", look});
      rows.push_back({"RANKINGS", g_show.own_rankings ? "ITS OWN" : "BASE SHOW'S"});
      auto staff_name = [&](const char* role, const std::string& folder) {
        if (folder.empty()) return std::string("THE ARENA'S OR THE GAME'S");
        for (const auto& [f, name] : StaffModsOf(role))
          if (f == folder) return upper(name);
        return upper(folder) + " (NOT INSTALLED)";
      };
      rows.push_back({"REFEREE", staff_name("referee", g_show.referee)});
      rows.push_back({"RING ANNOUNCER", staff_name("ring_announcer", g_show.ring_announcer)});
      rows.push_back({"BRAND", ExtraUniverseThirdBrandShow() == "show:" + g_show.folder ? std::string("ECW'S SHOW") : g_show_brand ? std::string("ITS OWN") : std::string("THE BASE SHOW'S")});
    }
    // (CUTSCENES: every page's last row - the pay-per-view's when its window reaches it - EXTRA_UNIVERSE.md 43)
    const int last_row = ppv_page ? 13 : g_show.stock.empty() ? 11 : 3;
    if (!ppv_page || ppv_first + 8 > 13) rows.push_back({"CUTSCENES", g_show.no_scenes ? "OFF" : "GAME'S OWN"});
    if (g_page_row == last_row) help = {"OFF: NO STORY SCENES OR RUN-INS ON ITS NIGHTS.", "A NEW CHAMPION'S MOMENT STAYS."};
    else switch (ppv_page && g_page_row > 0 ? 100 :(g_show.stock.empty() ? -1 : ppv_page ? 4 : 2) + g_page_row) {  // (the help: the cursor's row)
      case 100: help = {"A BRAND'S OWN NIGHT: THE OTHER DEFENDS ON ITS SHOW.", g_ppv_own[size_t(PpvMonth(g_page_row - 1))].empty() ? "Y: NAME THE EVENT." : "Y: NAME THE EVENT.   X: ITS OWN NAME: " + upper(g_ppv_name[size_t(PpvMonth(g_page_row - 1))])}; break;
      case 4: help = {"HOW MANY MATCHES THE SHOW HAS.", "THE EXTRA ONES: NO TITLES, BEFORE THE MAIN EVENT."}; break;
      case -1: help = {"THE DAY THE SHOW IS ON, IN PLACE OF THAT DAY'S."}; break;
      case 5: help = {"ITS PICTURES: ANOTHER SHOW'S OR A PAINT TOOL IMAGE."}; break;
      case 6: help = {"ITS OWN: ITS MATCHES MOVE ONLY ITS OWN ORDER."}; break;
      case 7: case 8: help = {"STAFF MODS (MODS/STAFF), ON THE SHOW'S NIGHTS.", "THE COMMENTATORS STAY THE GAME'S: THE DESK MODELS."}; break;
      case 9: help = {"ITS OWN: ITS OWN ROSTER (EDIT BRANDS), 8 AT LEAST.", "WITHOUT EXTRA UNIVERSE NOBODY BOOKS THEM: EDIT BRANDS' X RELEASES THEM."}; break;
      case 0: help = {"THE BASE SHOW GIVES MATCHES, ROSTER, TITLES."}; break;
      case 1: help = {"WHERE THE SHOW'S MATCHES ARE HELD."}; break;
      case 2: help = {"HOW OFTEN THE SHOW HAS A TITLE MATCH.", "THE CHAMPION FACES THE #1 CONTENDER."}; break;
      default: help = {"SHOWN: THE GAME'S OWN GET THEIR LABEL.", "NONE: THE SHOW MAKES NO #1 CONTENDER."}; break;
    }
    if (g_show.stock != "ppv") {  // (48, the drafts: the CHAMPIONSHIPS row above, SAVE CHANGES / CANCEL under the fields)
      const int fields = g_show.stock.empty() ? 12 : 4;
      if (g_page_row < 0) help = {"LEFT / RIGHT: A PLACE AND ITS CHAMPION."};
      else if (g_page_row == fields) help = {"A: WRITE THE SHOW AND LEAVE."};
      else if (g_page_row == fields + 1) help = {"A: LEAVE WITHOUT WRITING."};
    }
    if (g_show.stock.empty()) {  // (a custom show: Y types its name, X deletes it - asked first)
      if (help.size() > 1) help.pop_back();
      help.push_back("Y: RENAME THE SHOW.   X: DELETE IT.");
    }
    bar_row = 1 + g_page_row - ppv_first;
    {  // (more rows than the panel holds - a custom show's eleven: a window that keeps the cursor's row in sight)
      const int room = 11 - int(help.size());
      if (int(rows.size()) > room && g_show.stock == "ppv") {  // (a show's page as the drafts: the window is its own)
        const int first = std::clamp(bar_row - (room - 1), 0, int(rows.size()) - room);
        rows.erase(rows.begin(), rows.begin() + first);
        rows.resize(size_t(room));
        bar_row -= first;
      }
    }
  } else if (prow == 1) {
    const std::vector<ExtraShow> shows = g_page == 1 ? g_shows : ExtraUniverseShows();
    const int count = int(shows.size());
    // (a window of the list that keeps the cursor's row on the screen)
    const int first = g_page == 1 ? std::clamp(g_list_row - (kListRows - 1), 0, std::max(0, count - kListRows)) : 0;
    for (int i = first; i < count && i < first + kListRows; ++i) {
      const int b = shows[size_t(i)].base;
      rows.push_back({upper(shows[size_t(i)].name), !shows[size_t(i)].stock.empty() ? "" : b == 2 ? "SMACKDOWN" : b == 4 ? "SUPERSTARS" : "RAW"});
    }
    list_head = "SHOW";
    numbered(first, count, kListRows);
    if (g_page == 1) bar_row = g_list_row - first;
    help = {"THE GAME'S SHOWS, THEN YOURS AND THEIR BASE SHOW.", "A NEW ONE: CREATE - CREATE SHOW."};
  } else if (prow == 2 && g_page == 21) {
    const std::string set = g_rank_set < int(g_rank_sets.size()) ? g_rank_sets[size_t(g_rank_set)] : std::string();
    rows.push_back({"SHOW", set.empty() ? std::string("THE DAY'S SHOW") : set == "*base" ? std::string("THE BASE SHOWS") : upper(set)});
    rows.push_back({"TITLE", ExtraUniverseTitleName(g_rank_title)});
    const int count = int(g_ranks.size()), lines = kListRows - 2;
    const int first = std::clamp(g_rank_row - 2 - (lines - 1), 0, std::max(0, count - lines));
    for (int i = first; i < count && i < first + lines; ++i) {
      const ExtraRank& r = g_ranks[size_t(i)];
      rows.push_back({std::to_string(i + 1) + " " + upper(r.name), r.value >= 1000 ? std::string("CHAMPION") : std::to_string(r.value)});  // (the rank value: the points now)
    }
    list_head = "RANKING";
    scroll_total = count, scroll_first = first, scroll_shown = lines;
    bar_row = g_rank_row <= 1 ? g_rank_row : 2 + (g_rank_row - 2 - first);
    help = {g_rank_row == 0 ? "WHOSE ORDER: THE DAY'S SHOW, OR A SHOW WITH ITS OWN."
            : g_rank_row == 1 ? "LEFT / RIGHT: THE TITLE."
            : set.empty() ? "RIGHT: UP ONE PLACE. LEFT: DOWN ONE." : "TO MOVE A SUPERSTAR: ON THE SHOW'S OWN DAY."};
  } else if (prow == 2 && g_page == 20) {
    static const char* const kDivision[3] = {"BOTH", "WORLD", "MID-CARD"};
    const int count = int(g_people.size());
    const int first = std::clamp(g_person_row - (kListRows - 1), 0, std::max(0, count - kListRows));
    for (int i = first; i < count && i < first + kListRows; ++i)
      rows.push_back({upper(g_people[size_t(i)].name), kDivision[g_people[size_t(i)].division % 3]});
    list_head = "SUPERSTAR";
    numbered(first, count, kListRows);
    bar_row = g_person_row - first;
    help = {"THE SINGLES TITLE A SUPERSTAR GOES AFTER.", "BOTH: AS THE GAME DECIDES."};
  } else if (prow == 2 && g_page == 13) {
    rows.push_back({"WOULD YOU LIKE TO SAVE THESE SETTINGS?", ""});
    rows.push_back({"A: YES", ""});
    rows.push_back({"B: NO", ""});
    help = {"THE BELTS' CHANGES ARE NOT WRITTEN YET."};
  } else if (prow == 2) {
    static const char* const kSlot[8] = {"RAW WORLD", "RAW TAG TEAM", "RAW MID-CARD", "RAW WOMEN'S", "SD WORLD", "SD TAG TEAM", "SD MID-CARD", "SD WOMEN'S"};
    const std::array<int, 8> belts = g_page == 2 ? g_belts : ExtraUniverseTitles();
    for (int i = 0; i < 8; ++i) rows.push_back({kSlot[i], ExtraUniverseTitleName(belts[size_t(i)])});
    rows.push_back({"DIVISIONS", ""});
    rows.push_back({"RANKINGS", ""});
    rows.push_back({"TAG TEAMS", ExtraUniverseTeamsLast() ? "LAST" : "AS THE GAME DECIDES"});
    list_head = "BELT";
    // (eleven rows, ten on the screen with one line of help: the first row scrolls off when the cursor is on the last)
    const int row = g_page == 2 ? g_page_row : 0, first = row >= 10 ? 1 : 0;
    rows.erase(rows.begin() + (first ? 0 : 10));
    if (g_page == 2) bar_row = row - first;
    help = {row == 10 ? "LAST: THE GAME BREAKS NO TEAM UP. YOU CAN, ON TEAMS."
            : row >= 8 ? (row == 8 ? "WHO GOES AFTER WHICH SINGLES TITLE." : "A TITLE'S ORDER; A SHOW'S OWN ORDER.")
            : "ONLY TITLES THAT HAVE A CHAMPION CAN BE PICKED."};
    if (row == 11) help = {"A: WRITE THE BELTS AND LEAVE."};
    if (row == 12) help = {"A: LEAVE WITHOUT WRITING."};
  } else if (prow == 4) {
    // EDIT BRANDS (EXTRA_UNIVERSE.md 46)
    if (g_page == 74) {
      rows.push_back({"WOULD YOU LIKE TO SAVE THESE SETTINGS?", ""});
      rows.push_back({"A: YES", ""});
      rows.push_back({"B: NO", ""});
      help = {std::to_string(g_brand_undo.size()) + (g_brand_undo.size() == 1 ? " MOVE. NO: IT IS UNDONE." : " MOVES. NO: THEY ARE UNDONE.")};
      if (g_brand_undo.empty()) help = {"ECW'S SHOW CHANGED. NO: AS IT WAS."};
    } else if (g_page == 75) {
      const int n = g_release_tab >= 0 && g_release_tab < BrandCount() ? int(BrandMembers(g_release_tab).size()) : 0;
      rows.push_back({"RELEASE " + std::to_string(n) + " OF " + TabName(g_release_tab) + " TO RAW / SMACKDOWN?", ""});
      rows.push_back({"A: RELEASE", ""});
      rows.push_back({"B: KEEP THEM", ""});
      help = {"A CUSTOM SHOW'S TO ITS BASE BRAND, ECW'S BY TURNS."};
    } else if (g_page == 73) {
      const int r = g_brands_row, last = BrandCount() - 1;
      help = {r == 0 ? "A: RAW'S SUPERSTARS." : r == 1 ? "A: SMACKDOWN'S SUPERSTARS."
              : r == 2 ? "ITS SHOW BOOKS ITS OWN MEMBERS, 8 AT LEAST. A: ITS SUPERSTARS. LEFT / RIGHT: ITS SHOW. X: RELEASE THEM"
              : r < last ? "ITS SHOW BOOKS ITS OWN MEMBERS, 8 AT LEAST. WITHOUT EXTRA UNIVERSE NONE: X RELEASES THEM. A: ITS SUPERSTARS. X: RELEASE THEM"
              : r == last ? "A: THE FREE AGENTS." : r == last + 1 ? "A: SAVE THE MOVES AND LEAVE." : "A: LEAVE - ASKED FIRST AFTER A MOVE."};
    } else if (g_page == 72) {
      const ExtraBrandPerson* who = BrandPerson(g_ask_id);
      std::string names;
      for (const int p : g_ask_partners)
        if (const ExtraBrandPerson* q = BrandPerson(p)) names += (names.empty() ? "" : " AND ") + upper(q->name);
      rows.push_back({"MOVE " + names + " TOO?", ""});
      rows.push_back({"A: YES", ""});
      rows.push_back({"B: ONLY " + (who ? upper(who->name) : std::string()), ""});
      help = {"THEY ARE A TAG TEAM. THE TEAM STAYS A TEAM", "EITHER WAY."};
    } else if (g_page == 71) {
      const std::vector<int> others = BrandOthers(g_brand_tab);
      const int count = int(others.size());
      const int first = std::clamp(g_pick_row - (kListRows - 1), 0, std::max(0, count - kListRows));
      for (int i = first; i < count && i < first + kListRows; ++i) {
        const ExtraBrandPerson& p = g_brand_people[size_t(others[size_t(i)])];
        const bool marked = std::find(g_pick_marked.begin(), g_pick_marked.end(), p.id) != g_pick_marked.end();
        int tab_of = BrandCount() - 1;
        for (int t = 0; t < BrandCount(); ++t)
          if (InTab(p, t)) tab_of = t;
        rows.push_back({(marked ? "* " : "") + upper(p.name), TabName(tab_of)});
      }
      list_head = "SUPERSTAR";
      numbered(first, count, kListRows);
      if (!count) rows.push_back({"NO ONE ELSE", ""});
      bar_row = g_pick_row - first;
      help = {"ADD TO " + TabName(g_brand_tab) + ": A MARKS, START MOVES THEM.", std::to_string(g_pick_marked.size()) + " MARKED. B: BACK."};
    } else {
      const std::vector<int> members = g_page == 70 ? BrandMembers(g_brand_tab) : std::vector<int>{};
      rows.push_back({"BRAND", g_page == 70 ? (g_brand_tab == BrandCount() - 1 ? std::string("FREE AGENTS") : TabName(g_brand_tab)) : std::string()});
      const int count = int(members.size());
      const int sel = std::max(0, g_brand_row - 1);
      const int first = std::clamp(sel - (kListRows - 2), 0, std::max(0, count - (kListRows - 1)));
      for (int i = first; i < count && i < first + kListRows - 1; ++i) {
        const ExtraBrandPerson& p = g_brand_people[size_t(members[size_t(i)])];
        rows.push_back({upper(p.name), p.title >= 0 ? std::string("CHAMPION") : std::string()});
      }
      list_head = "SUPERSTAR";
      numbered(first, count, kListRows - 1, 1);
      if (g_page == 70) bar_row = g_brand_row == 0 ? 0 : 1 + (g_brand_row - 1 - first);
      help = {!g_brand_msg.empty() ? g_brand_msg
              : g_brand_row == 0 ? "LEFT / RIGHT: THE BRAND. X: ADD SUPERSTAR."
                                 : std::string("A: TO ") + TabName((g_brand_tab + 1) % BrandCount()) + ". X: ADD SUPERSTAR.",
              "IN THE SAVE WITH THE GAME'S SAVE."};
    }
  } else if (prow == 5) {
    if (g_page == 5) {
      rows.push_back({"LAST WARNING", ""});
      rows.push_back({"YEAR 1: EVERY RESULT GOES.", ""});
      rows.push_back({"YOUR SHOWS, WEEK PLAN AND BELTS GO TOO.", ""});
      rows.push_back({"A: RESET", ""}), rows.push_back({"B: CANCEL", ""});
      help = {"A BACKUP OF THE SAVE AND ITS UNIVERSE FILES", "IS MADE FIRST: BACKUPS / UNIVERSERESET."};
    } else if (g_page == 6) {
      rows.push_back({g_reset_done ? "UNIVERSE RESET TO YEAR 1" : "NOT RESET", ""});
      if (g_reset_done) rows.push_back({"SAVE THE GAME TO KEEP IT.", ""});
      rows.push_back({g_reset_note, ""});
      rows.push_back({"A: OK", ""});
      // (the game offers its save on leaving Universe only once a show is played or simulated - seen in the runs)
      help = {g_reset_done ? "THE GAME OFFERS A SAVE AFTER THE NEXT SHOW." : "NOTHING WAS CHANGED.",
              g_reset_done ? "QUIT UNSAVED: YOUR SET-UP COMES BACK." : ""};
    } else {
      rows.push_back({g_page == 4 ? "ARE YOU SURE?" : "RESET UNIVERSE", ""});
      if (g_page == 4) rows.push_back({"A: GO ON", ""}), rows.push_back({"B: CANCEL", ""});
      help = {"YEAR 1 AGAIN: RESULTS, CHAMPIONS, RANKINGS,", "YOUR SHOWS AND SET-UP. A BACKUP COMES FIRST."};
    }
  } else {
    rows.push_back({"NOT AVAILABLE YET", ""});
  }
  if (prow == 3 && rows.size() == 1 && rows[0].label == "NOT AVAILABLE YET") {
    // EDIT CUTSCENES (48 E): every show - the game's, then the player's - and its CUTSCENES
    rows.clear();
    const std::vector<ExtraShow> shows = g_page == 3 ? g_cut_shows : ExtraUniverseShows();
    const int top = UniverseSceneRateRow() ? 1 : 0;  // (HOW OFTEN first: OPTIONS -> GAME -> CUTSCENES)
    const int count = int(shows.size()) + top;
    const int first = g_page == 3 ? std::clamp(g_cut_row - (kListRows - 1), 0, std::max(0, count - kListRows)) : 0;
    for (int i = first; i < count && i < first + kListRows; ++i) {
      if (i < top) {
        rows.push_back({"HOW OFTEN", UniverseSceneRateText()});
        continue;
      }
      const ExtraShow& sh = shows[size_t(i - top)];
      rows.push_back({upper(sh.name), sh.no_scenes ? "OFF" : "GAME'S OWN"});
    }
    list_head = "SHOW";
    numbered(first, count, kListRows);
    if (g_page == 3) bar_row = g_cut_row - first;
    if (g_page == 3 && g_cut_row < top)
      help = {"HOW OFTEN A PLAYED WWE UNIVERSE MATCH GETS A STORY SCENE: 0 NEVER, 100 EVERY MATCH THE PAIR HAS ONE FOR. "
              "A SHOW SET OFF STAYS OFF.", "LEFT / RIGHT: GAME'S OWN, 0 - 100"};
    else
      help = {"OFF: NO STORY SCENES OR RUN-INS ON ITS NIGHTS. A NEW CHAMPION'S MOMENT STAYS.", "LEFT / RIGHT: ON / OFF"};
  }
  {  // (48 C: the help's action phrases - "A: ...", "X: ...", "Y: ...", "START: ..." - to the button bar; the rest,
     // the explanation, one dim line at the list's foot)
    std::vector<std::string> actions, prose;
    for (const std::string& line : help)
      for (size_t at = 0; at < line.size();) {
        size_t end = line.find(". ", at);
        std::string part = line.substr(at, end == std::string::npos ? std::string::npos : end - at + 1);
        at = end == std::string::npos ? line.size() : end + 1;
        while (!part.empty() && part.front() == ' ') part.erase(0, 1);
        while (!part.empty() && (part.back() == ' ' || part.back() == '.' || part.back() == ',')) part.pop_back();  // (a line's comma too: ",." seen)
        if (part.empty()) continue;
        const bool action = part.rfind("A:", 0) == 0 || part.rfind("B:", 0) == 0 || part.rfind("X:", 0) == 0 || part.rfind("Y:", 0) == 0 ||
                            part.rfind("START", 0) == 0 || part.rfind("LEFT / RIGHT", 0) == 0 || part.rfind("RIGHT:", 0) == 0 || part.rfind("LEFT:", 0) == 0;
        // (an action longer than the bar's room after the game's prompts - about 26 characters - goes to the foot line:
        // on the bar it ran over BACK, seen 2 December)
        (action && part.size() <= 26 ? actions : prose).push_back(part);
      }
    // (actions that fit together - about 26 characters after the game's prompts - go as one; else each in turn)
    std::string all;
    for (const std::string& a : actions) all += (all.empty() ? "" : "   ") + a;
    g_bar_hint = all.size() <= 26 ? (all.empty() ? std::vector<std::string>{} : std::vector<std::string>{all}) : actions;
    std::string foot;
    for (const std::string& t : prose) {
      const std::string more = foot.empty() ? t + "." : foot + " " + t + ".";
      if (more.size() > 52 && !foot.empty()) break;
      foot = more;
    }
    help = foot.empty() ? std::vector<std::string>{} : std::vector<std::string>{foot};
  }
  const bool picking = (g_page == 70 && g_brand_row == 0) || g_page == 0 || g_page == 3 || g_page == 2 || g_page == 10 || g_page == 20 || (g_page == 21 && g_rank_row <= 1) ||
                       (g_page == 30 && g_page_row >= 1 && g_page_row <= 5) || (g_page == 40 && g_page_row <= 2 && !g_belt_shows.empty()) || (g_page == 50 && g_page_row >= 1 && g_page_row <= 6) || (g_page == 60 && g_page_row >= 1 && g_page_row <= 4) || (g_page == 31 && g_tour_row == 0 && g_tours.size() > 1);  // (left / right changes the cursor's value)
  // (48, the user's drafts: EDIT SHOW - a show's page, not the pay-per-view's - drawn as the draft when the TEAMS
  // layout's forms are there and the hub's picture sprite (group 12's dummy_BG) is there to copy)
  uint32_t n12 = 0;
  const uint32_t g12 = group(12, &n12);
  const uint32_t picture_sprite = g12 && n12 > 1 && std::memcmp(base + g12 + kRec + 96, "dummy_BG", 9) == 0 && rd(g12 + kRec + 220) ? g12 + kRec : 0;
  const bool draft_show = g_page == 10 && g_show.stock != "ppv" && forms_found && picture_sprite && guest_context;
  const bool draft_belts = g_page == 2 && forms_found && picture_sprite && guest_context;  // (48 B: EDIT CHAMPIONSHIPS as the draft)
  const bool draft_brands = g_page == 73 && forms_found && picture_sprite && guest_context;  // (48 C: the brands' cards)
  const bool draft_page = draft_show || draft_belts || draft_brands;
  {
    static int told = -1;
    if (g_page == 10 && g_show.stock != "ppv" && told != int(draft_show)) {
      told = int(draft_show);
      REXLOG_INFO("[svr2011] universe edit: EDIT SHOW {}", draft_show ? "drawn as the draft" : "NOT as the draft - its parts not found");
    }
  }
  {  // the frame: the teams' pictures off; the hub's banner of today's show in place of the teams' crowd strip
    Copy& c = g_copies[kFrame];
    if (Begin(base, c, rd(base_set + 192), 13)) {
      for (uint32_t i = 3; i <= 7; ++i) Wr32(base + c.buffer + i * kRec + 196, 1);
      // The top picture: the banner of the show under the cursor (EDIT SHOWS) or RAW's, in place of the teams'
      // crowd strip. The hub's group 12, sprite 1 "dummy_BG" is the model: a sprite drawn from a picture object;
      // ours are copies of its object set to the banners by name (made once a layout).
      uint32_t nb = 0;
      const uint32_t hub12 = group(12, &nb), banner = hub12 && nb > 1 ? hub12 + kRec : 0;
      uint8_t* strip = base + c.buffer + 2 * kRec;
      const bool fits = banner && std::memcmp(base + banner + 96, "dummy_BG", 9) == 0 && rd(banner + 220) &&
                        std::memcmp(strip + 96, "stable_BG", 9) == 0;
      int show_base = 1;
      if (g_page == 10) show_base = g_show.base;
      else if (g_page == 1 && g_list_row < int(g_shows.size())) show_base = g_shows[size_t(g_list_row)].base;
      const int which = show_base == 2 ? 1 : show_base == 4 ? 2 : 0;
      static const char* const kBanner[3] = {"PPV_BG_raw", "PPV_BG_SD", "PPV_BG_super"};
      static uint32_t made_for = 0;
      static std::array<uint32_t, 3> objects{};
      if (made_for != layout) made_for = layout, objects = {};
      if (fits && !objects[size_t(which)])
        objects[size_t(which)] = ExtraUniversePicture(guest_context, base, rd(banner + 220), rd(root + 228), kBanner[which]);
      if (fits && objects[size_t(which)]) {
        uint8_t place[8], size[8], colour[16];
        std::memcpy(place, strip + 4, 8), std::memcpy(size, strip + 20, 8), std::memcpy(colour, strip + 40, 16);
        std::memcpy(strip, base + banner, kRec);
        std::memcpy(strip + 4, place, 8), std::memcpy(strip + 20, size, 8), std::memcpy(strip + 40, colour, 16);
        Wr32(strip + 196, 0);
        Wr32(strip + 220, objects[size_t(which)]);
      }
      static bool told = false;
      if (log && !told) {
        told = true;
        REXLOG_INFO("[svr2011] universe edit: test - top picture {} (hub group 12: {} sprites, object {:08X})", fits ? "ours" : "left", nb, banner ? rd(banner + 220) : 0);
      }
      if (draft_page) Wr32(base + c.buffer + 2 * kRec + 196, 1);  // (the draft: no top picture - the page has the panel)
      End(base, c);
    }
  }
  {  // the title over the list: the belts and the team's name off, the page's name in its place
    Copy& c = g_copies[kHead];
    if (Begin(base, c, rd(frame + 8 * kRec + 192), 3)) {
      Wr32(base + c.buffer + 1 * kRec + 196, 1);
      Wr32(base + c.buffer + 2 * kRec + 196, 1);
      if (!draft_page) AddText(base, c, c.at + 2 * kRec, RdF(base + c.at + 2 * kRec + 8), PoolText(base, 0, g_page == 20 ? "DIVISIONS" : g_page == 21 ? "RANKINGS" : page_title), 1.0f);
      End(base, c);
    }
  }
  const std::string banner_title = g_page == 20 ? "DIVISIONS" : g_page == 21 ? "RANKINGS" : page_title;
  {  // the banner's name (the frame's name_set02: 0 its dark bar, 1 the team's name - "THE HART DYNASTY" on every page
     // of ours before, seen 1 December): the team's name off, the page's name in its place, the same text sprite
    Copy& c = g_copies[kBanner];
    if (Begin(base, c, rd(frame + 9 * kRec + 192), 2)) {
      Wr32(base + c.buffer + 1 * kRec + 196, 1);
      const uint32_t from = c.at + 1 * kRec;
      if (draft_page) Wr32(base + c.buffer + 0 * kRec + 196, 1);  // (the draft: no banner bar, no name on it)
      else AddText(base, c, from, RdF(base + from + 8), PoolText(base, 25, banner_title), 1.0f);
      End(base, c);
    }
  }
  // (48 D: a form - a show, CREATE TOURNAMENT / BELT / RIVALRY, a division - drawn as the game's MEMBERS / ENTRANCE
  // form when its parts are there; else as a list, and said once)
  const bool form_page = (g_page == 10 && !draft_show) || g_page == 30 || g_page == 50 || g_page == 60 || (g_page == 40 && !g_belt_shows.empty());
  // (48 D, 2: a question - remove / end / cancel / delete?, the reset's warnings and result, the tag partners - drawn in
  // the team menu's style: centred lines, the A answer the blue bar)
  const bool question_page = g_page == 4 || g_page == 5 || g_page == 6 || g_page == 11 || g_page == 12 || g_page == 13 || g_page == 74 || g_page == 75 || g_page == 32 || g_page == 52 || g_page == 63 || g_page == 72;
  {
    static int told = -1, told_q = -1;
    if (form_page && told != int(forms_found)) {
      told = int(forms_found);
      REXLOG_INFO("[svr2011] universe edit: forms {} (page {})", forms_found ? "drawn as the game's MEMBERS / ENTRANCE form"
                                                                             : "NOT found - the page drawn as a list", g_page);
    }
    if (question_page && told_q != int(menu_found)) {
      told_q = int(menu_found);
      REXLOG_INFO("[svr2011] universe edit: questions {} (page {})", menu_found ? "drawn as the game's team menu"
                                                                                : "NOT found - the page drawn as a list", g_page);
    }
  }
  {  // the list: the game's heading, scroll bar, numbers and names off; our rows; no stripes under them
    Copy& c = g_copies[kList];
    if (draft_page && Begin(base, c, rd(list_set + 192), 51)) {
      // ---- EDIT SHOW as the user's draft (48): every list sprite off; a red title bar, EVENT NAME, the SHOW LOGO and
      // ARENA tiles, the CHAMPIONSHIPS tiles and the place's champion, then a window of the value rows with SAVE CHANGES
      // and CANCEL. Bars and texts are the TEAMS forms' (as D); the pictures are the game's own, by bank and name -
      // root + 228 the hub's (PPV_raw / PPV_sd / PPV_super, the banners PPV_BG_*), root + 152 the belts' (belt_*) -
      // drawn by copies of the hub's picture sprite; a picture not in its bank: its name in the tile instead.
      for (uint32_t i = 0; i < 51; ++i) Wr32(base + c.buffer + i * kRec + 196, 1);
      auto mem = [&](uint32_t i) { return members_form + i * kRec; };
      auto ent = [&](uint32_t i) { return entrance_form + i * kRec; };
      int pool = 1;  // (the pool's texts, in the order drawn)
      auto text = [&](uint32_t from, float x, float y, const std::string& words, float width, float scale, float light = 1.0f) {
        if (pool >= 38) return 0u;
        const uint32_t t = AddText(base, c, from, y, PoolText(base, pool++, words), light);
        WrF(base + t + 4, x), WrF(base + t + 20, width);
        if (scale != 1.0f) WrF(base + t + 12, RdF(base + t + 12) * scale), WrF(base + t + 16, RdF(base + t + 16) * scale);
        return t;
      };
      auto box = [&](uint32_t from, float x, float y, float w, float h) {
        const uint32_t b = Add(base, c, from, y);
        WrF(base + b + 4, x), WrF(base + b + 20, w), WrF(base + b + 24, h);
        return b;
      };
      static std::map<std::string, uint32_t> pictures;  // (bank/name -> its picture object, 0 not in the bank; made once a layout)
      static uint32_t pictures_of = 0;
      if (pictures_of != layout) pictures_of = layout, pictures.clear();
      auto picture = [&](uint32_t bank, const char* name) -> uint32_t {
        const std::string key = fmt::format("{:08X}/{}", bank, name);
        if (const auto it = pictures.find(key); it != pictures.end()) return it->second;
        uint32_t obj = 0;
        if (bank && ExtraUniverseBankHas(guest_context, base, bank, name))
          obj = ExtraUniversePicture(guest_context, base, rd(picture_sprite + 220), bank, name);
        pictures[key] = obj;
        return obj;
      };
      auto draw_picture = [&](uint32_t obj, float x, float y, float w, float h) {
        const uint32_t to = c.buffer + (c.used < c.room ? c.used++ : c.room - 1) * kRec;
        std::memcpy(base + to, base + picture_sprite, kRec);
        WrF(base + to + 4, x), WrF(base + to + 8, y), WrF(base + to + 20, w), WrF(base + to + 24, h);
        for (uint32_t k = 0; k < 4; ++k) WrF(base + to + 40 + 4 * k, 1.0f);
        Wr32(base + to + 196, 0);
        Wr32(base + to + 220, obj);
      };
      static const char* const kBeltPicture[14] = {"belt_WWE", "belt_WorldHeavy", "belt_WWETag", "belt_WorldTag", "belt_Interconti", "belt_US", "belt_Cruiser",
                                                   "belt_Womens", "belt_Hardcore", "belt_ECW", "belt_WCW", "belt_Divas", "belt_UF", "belt_million"};
      const uint32_t hub_bank = rd(root + 228), belt_bank = rd(root + 152);
      if (draft_brands) {
        // ---- EDIT BRANDS' cards as the draft ("BRANDS", 48 C): a card a brand - its logo (MY WWE's bank, root + 232:
        // brandlogo_RAW / SD / FA), its name, MAJOR SHOW, the day its show is on (the week plan) and its superstars;
        // the cursor's card its name on the red bar; then SAVE CHANGES and BACK
        // (49, 6b: a card a brand - RAW, SMACKDOWN, ECW, each custom brand (its name in the logo's tile), FREE AGENTS -
        // four in sight, the window following the cursor)
        static const char* const kDayName[7] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};
        const uint32_t brand_bank = rd(root + 232);
        const std::array<std::string, 7> plan = ExtraUniversePlanTokens();
        box(mem(6), 160.0f, 22.0f, 296.0f, 16.0f);
        text(ent(19), 25.0f, 15.0f, "BRANDS", 200.0f, 1.0f);
        // (49: four cards - ECW's with its show: OFF, SUPERSTARS or a show of the player's)
        std::string ecw_show = "NO SHOW", ecw_token;
        if (g_third_show == "superstars") ecw_show = "SHOW: SUPERSTARS", ecw_token = "superstars";
        else if (g_third_show.rfind("show:", 0) == 0)
          for (const ExtraShow& sh : ExtraUniverseShows())
            if (sh.stock.empty() && "show:" + sh.folder == g_third_show) ecw_show = "SHOW: " + upper(sh.name), ecw_token = g_third_show;
        const int cards = BrandCount(), fa = cards - 1;
        const int first_card = std::clamp(std::min(g_brands_row, fa) - 3, 0, std::max(0, cards - 4));
        for (int b = first_card; b < cards && b < first_card + 4; ++b) {
          const float y = 52.0f + 38.0f * float(b - first_card);
          const bool custom_brand = b >= 3 && b < fa;
          const char* logo = b == 0 ? "brandlogo_RAW" : b == 1 ? "brandlogo_SD" : b == 2 ? "brandlogo_ECW" : b == fa ? "brandlogo_FA" : "";
          const std::string name = b == fa ? std::string("FREE AGENTS") : TabName(b);
          box(mem(0), 160.0f, y, 300.0f, 35.0f);
          box(mem(0), 58.0f, y, 92.0f, 32.0f);
          if (const uint32_t o = *logo ? picture(brand_bank, logo) : 0) draw_picture(o, 58.0f, y, 76.0f, b == fa ? 24.0f : 20.0f);
          else text(mem(19), 58.0f, y, name, 90.0f, 0.6f);
          if (b == g_brands_row) box(mem(6), 210.0f, y - 7.0f, 196.0f, 13.0f);
          text(ent(19), 115.0f, y - 14.0f, name, 120.0f, 0.75f);
          const std::string kind = b < 2 ? "MAJOR SHOW" : b == 2 ? (g_brands_row == 2 ? "< " + ecw_show + " >" : ecw_show) : custom_brand ? "OWN BRAND" : "NO SHOW";
          text(ent(19), b == 2 ? 200.0f : 230.0f, y - 13.0f, kind, b == 2 ? 108.0f : 80.0f, 0.5f);
          std::string day = b < fa ? "NOT ON THE SCHEDULE" : "-";
          const std::string token = b == 2 ? ecw_token : custom_brand ? "show:" + TabFolder(b) : b == 0 ? std::string("raw") : b == 1 ? std::string("smackdown") : std::string();
          if (token.rfind("show:", 0) == 0) {
            const int d = ExtraUniverseShowDay(token.substr(5));
            if (d >= 0) day = kDayName[d];
          } else {
            for (int d = 0; d < 7 && !token.empty(); ++d)
              if (plan[size_t(d)] == token) { day = kDayName[d]; break; }
          }
          if (b == 2 && ecw_token.empty()) day = "-";
          const size_t members = BrandMembers(b).size();
          // (49, 6d: under 8 the show stays the game's; under 14 a pay-per-view of the brand's is not all its own - Main)
          const bool brand_card = (b == 2 && !ecw_token.empty()) || custom_brand || b == 2;
          text(ent(19), 115.0f, y + 2.0f, fmt::format("{}   {} MEMBERS{}", day, members, brand_card && members < 8 ? " (8 NEEDED)" : brand_card && members < 14 ? " - 14 FOR A FULL PAY-PER-VIEW" : ""), 190.0f, 0.5f);
        }
        static const char* const kRow[2] = {"SAVE CHANGES", "BACK"};
        for (int i = 0; i < 2; ++i) {
          const float y = 212.0f + 16.0f * float(i);
          box(mem(0), 160.0f, y, 296.0f, 13.0f);
          if (g_brands_row == BrandCount() + i) box(mem(6), 160.0f, y, 296.0f, 13.0f);
          text(ent(19), 25.0f, y - 6.0f, kRow[i], 150.0f, 0.75f);
        }
      } else if (draft_belts) {
        // ---- EDIT CHAMPIONSHIPS as the draft ("SELECT CHAMPIONSHIP", 48 B): the slot's brand, its belt and champion,
        // "<PLACE> / n OF m", a grid of six of the belts the slot can take (LEFT / RIGHT walks them, as before), the
        // slot's on the red bar; under it a window of three of the page's rows (the slots, DIVISIONS, RANKINGS, TAG
        // TEAMS, SAVE CHANGES, CANCEL). The cursor off the slots: the last slot it was on stays shown.
        static const char* const kSlot[8] = {"RAW WORLD", "RAW TAG TEAM", "RAW MID-CARD", "RAW WOMEN'S", "SD WORLD", "SD TAG TEAM", "SD MID-CARD", "SD WOMEN'S"};
        static const char* const kPlace[4] = {"WORLD", "TAG TEAM", "MID-CARD", "WOMEN'S"};
        static int last_slot = 0;
        if (g_page_row >= 0 && g_page_row < 8) last_slot = g_page_row;
        const int slot = last_slot, title = std::clamp(g_belts[size_t(slot)], 0, 13);
        box(mem(6), 160.0f, 22.0f, 296.0f, 16.0f);
        text(ent(19), 25.0f, 15.0f, "SELECT CHAMPIONSHIP", 220.0f, 1.0f);
        text(ent(19), 25.0f, 33.0f, slot < 4 ? "RAW CHAMPIONSHIPS" : "SMACKDOWN CHAMPIONSHIPS", 220.0f, 0.8f);
        text(ent(19), 25.0f, 50.0f, ExtraUniverseTitleName(title), 260.0f, 0.95f);
        const std::string champion = ExtraUniverseChampionNames(base, title);
        text(ent(19), 25.0f, 66.0f, "CHAMPION: " + (champion.empty() ? std::string("VACANT") : upper(champion)), 280.0f, 0.7f);
        // (the choices: the titles the slot can take - as LEFT / RIGHT's round: fitting, held, no other slot's but the
        // shared tag team title - and its own)
        std::vector<int> choices;
        for (int t = 0; t < 14; ++t) {
          bool ok = t == title || (ExtraUniverseTitleFits(t, slot) && ExtraUniverseTitleHeld(base, t));
          for (int k = 0; k < 8 && t != title; ++k)
            if (k != slot && g_belts[size_t(k)] == t && !(k % 4 == 1 && slot % 4 == 1)) ok = false;
          if (ok) choices.push_back(t);
        }
        const int at = int(std::find(choices.begin(), choices.end(), title) - choices.begin());
        const int pages = std::max(1, (int(choices.size()) + 5) / 6), page = std::min(at / 6, pages - 1);
        text(ent(19), 25.0f, 82.0f, fmt::format("{} / {} OF {}", kPlace[slot % 4], page + 1, pages), 200.0f, 0.7f);
        for (int j = 0; j < 6 && page * 6 + j < int(choices.size()); ++j) {
          const int t = choices[size_t(page * 6 + j)];
          const float x = 58.0f + 102.0f * float(j % 3), y = 116.0f + 50.0f * float(j / 3);
          box(mem(0), x, y, 96.0f, 38.0f);
          if (const uint32_t o = picture(belt_bank, kBeltPicture[t])) draw_picture(o, x, y, 90.0f, 34.0f);
          else text(mem(19), x, y, ExtraUniverseTitleName(t), 92.0f, 0.5f);
          if (t == title) box(mem(6), x, y + 25.0f, 96.0f, 10.0f);  // (the slot's belt: its name on the red bar)
          text(mem(19), x, y + 25.0f, ExtraUniverseTitleName(t), 96.0f, 0.45f);
        }
        std::vector<Row> lines;
        for (int k = 0; k < 8; ++k) lines.push_back({kSlot[k], ExtraUniverseTitleName(g_belts[size_t(k)])});
        lines.push_back({"DIVISIONS", ""});
        lines.push_back({"RANKINGS", ""});
        lines.push_back({"TAG TEAMS", ExtraUniverseTeamsLast() ? "LAST" : "AS THE GAME DECIDES"});
        lines.push_back({"SAVE CHANGES", ""});
        lines.push_back({"CANCEL", ""});
        const int total = int(lines.size()), shown = 3, sel = g_page_row;
        const int first = std::clamp(sel - 1, 0, std::max(0, total - shown));
        for (int i = first; i < total && i < first + shown; ++i) {
          const float y = 216.0f + 15.0f * float(i - first);
          box(mem(0), 160.0f, y, 296.0f, 13.0f);
          if (i == sel) box(mem(6), 160.0f, y, 296.0f, 13.0f);
          const Row& r = lines[size_t(i)];
          text(ent(19), 25.0f, y - 6.0f, r.label, 150.0f, 0.75f);
          if (!r.value.empty()) text(mem(14), 304.0f, y - 6.5f, i == sel && (i < 8 || i == 10) ? "< " + r.value + " >" : r.value, 150.0f, 0.75f);
        }
      } else {
      const bool custom = g_show.stock.empty();
      const int show_base = g_show.base == 2 ? 2 : g_show.base == 4 ? 4 : 1;
      // the title bar and EVENT NAME
      box(mem(6), 160.0f, 22.0f, 296.0f, 16.0f);
      text(ent(19), 25.0f, 15.0f, "EDIT SHOW", 200.0f, 1.0f);
      text(ent(19), 25.0f, 34.0f, "EVENT NAME", 130.0f, 0.85f);
      text(mem(14), 304.0f, 33.0f, upper(g_show.name), 150.0f, 0.85f);
      // SHOW LOGO and ARENA: the base show's logo, its banner; their words under them
      text(ent(19), 25.0f, 50.0f, "SHOW LOGO", 130.0f, 0.75f);
      text(ent(19), 165.0f, 50.0f, "ARENA", 130.0f, 0.75f);
      box(mem(0), 84.0f, 84.0f, 148.0f, 46.0f);
      box(mem(0), 238.0f, 84.0f, 148.0f, 46.0f);
      if (const uint32_t o = picture(hub_bank, show_base == 2 ? "PPV_sd" : show_base == 4 ? "PPV_super" : "PPV_raw")) draw_picture(o, 84.0f, 84.0f, 84.0f, 42.0f);
      if (const uint32_t o = picture(hub_bank, show_base == 2 ? "PPV_BG_SD" : show_base == 4 ? "PPV_BG_super" : "PPV_BG_raw")) draw_picture(o, 238.0f, 84.0f, 144.0f, 42.0f);
      std::string look = "DEFAULT", arena = "DEFAULT";
      if (custom) {
        for (const ExtraLook& l : g_looks)
          if (l.token == g_show.look && !g_show.look.empty()) look = upper(l.name);
        arena = !g_show.arena_mod.empty() ? upper(arena_mod_name(g_show.arena_mod)) : g_show.arena < 0 ? std::string("THE BASE SHOW'S") : std::string(ExtraUniverseArenaName(g_show.arena));
      }
      text(ent(19), 25.0f, 107.0f, look, 140.0f, 0.6f);
      text(ent(19), 165.0f, 107.0f, arena, 140.0f, 0.6f);
      // CHAMPIONSHIPS: the show's four places - its own belt in a place, else its brand's (EDIT CHAMPIONSHIPS' table)
      text(ent(19), 25.0f, 120.0f, "CHAMPIONSHIPS", 130.0f, 0.75f);
      static const int kPlaceOf[4] = {0, 2, 1, 3};  // (shown WORLD, SINGLES, TAG TEAM, WOMEN: the table's places 0, 2, 1, 3)
      static const char* const kPlaceName[4] = {"WORLD", "SINGLES", "TAG TEAM", "WOMEN"};
      const std::array<int, 8> brand_belts = ExtraUniverseTitles();
      const auto own = custom ? ExtraUniverseShowBelts(g_show.folder) : decltype(ExtraUniverseShowBelts(g_show.folder)){};
      int shown_title = -1;
      for (int k = 0; k < 4; ++k) {
        const int place = kPlaceOf[k];
        const int title = custom && own[size_t(place)] >= 0 ? own[size_t(place)] : show_base == 1 ? brand_belts[size_t(place)] : show_base == 2 ? brand_belts[size_t(4 + place)] : -1;
        const float x = 46.0f + 76.0f * float(k), y = 142.0f;
        box(mem(0), x, y, 72.0f, 28.0f);
        const uint32_t o = title >= 0 ? picture(belt_bank, kBeltPicture[title]) : 0;
        if (o) draw_picture(o, x, y, 68.0f, 26.0f);
        else text(mem(19), x, y, title >= 0 ? ExtraUniverseTitleName(title) : "NONE", 70.0f, 0.5f);
        if (k == g_champ_place) {
          shown_title = title;
          // (the cursor on the row: the place's name on the red bar, as the draft's WORLD - the bar has a least height,
          // a thin line under the tile drew as a block over the name, seen 2 December)
          if (g_page_row < 0) box(mem(6), x, y + 21.0f, 72.0f, 10.0f);
        }
        text(mem(19), x, y + 21.0f, kPlaceName[k], 72.0f, 0.55f);
      }
      const std::string champion = shown_title < 0 ? std::string("NONE") : ExtraUniverseChampionNames(base, shown_title);
      text(ent(19), 25.0f, 177.0f, "CHAMPION: " + (champion.empty() ? std::string("VACANT") : upper(champion)), 280.0f, 0.65f);
      // the value rows: a window of four, SAVE CHANGES and CANCEL the last two
      std::vector<Row> lines(rows.begin() + (!rows.empty() && rows[0].label == "SHOW" ? 1 : 0), rows.end());
      lines.push_back({"SAVE CHANGES", ""});
      lines.push_back({"CANCEL", ""});
      const int total = int(lines.size()), shown = 4, sel = g_page_row;
      const int first = std::clamp(sel - (shown - 1), 0, std::max(0, total - shown));
      for (int i = first; i < total && i < first + shown; ++i) {
        const float y = 200.0f + 15.0f * float(i - first);
        box(mem(0), 160.0f, y, 296.0f, 13.0f);
        if (i == sel) box(mem(6), 160.0f, y, 296.0f, 13.0f);
        const Row& r = lines[size_t(i)];
        text(ent(19), 25.0f, y - 6.0f, r.label, 150.0f, 0.75f);
        if (!r.value.empty()) text(mem(14), 304.0f, y - 6.5f, i == sel ? "< " + r.value + " >" : r.value, 150.0f, 0.75f);
      }
      }  // (EDIT SHOW)
      // the help: one dim line at the panel's foot
      if (!help.empty()) {
        const uint32_t from = c.at + (39 + 10) * kRec;
        const uint32_t t = AddText(base, c, from, RdF(base + from + 8), PoolText(base, 37, help[0]), 0.6f);
        WrF(base + t + 12, 0.6f), WrF(base + t + 16, 0.6f), WrF(base + t + 20, 265.0f);
      }
      End(base, c);
    } else if (question_page && menu_found && Begin(base, c, rd(list_set + 192), 51)) {
      // ---- a question (48 D, 2): every list sprite off; its lines centred in the team menu's text (group 13's
      // font000_01), the first on the menu's dark bar; the A answer on the menu's blue bar (SAVE's) under them; the B
      // answer on the button bar when it fits there, else a dim line under the blue bar
      for (uint32_t i = 0; i < 51; ++i) Wr32(base + c.buffer + i * kRec + 196, 1);
      auto menu = [&](uint32_t i) { return menu_form + i * kRec; };
      std::vector<std::string> said;
      std::string a_answer, b_answer;
      for (const Row& r : rows) {
        if (r.label.rfind("A: ", 0) == 0) a_answer = r.label.substr(3);
        else if (r.label.rfind("B: ", 0) == 0) b_answer = r.label.substr(3);
        else if (!r.label.empty()) said.push_back(r.label);
      }
      auto line = [&](uint32_t from, float y, int pool, const std::string& words, float light) {
        const uint32_t t = AddText(base, c, from, y, PoolText(base, pool, words), light);
        WrF(base + t + 20, 280.0f);
        return t;
      };
      float y = 140.0f;
      for (size_t i = 0; i < said.size() && i < 6; ++i, y += 18.0f) {
        if (i == 0) WrF(base + Add(base, c, menu(0), y) + 20, 296.0f);
        line(menu(10), y, int(1 + i), said[i], 1.0f);
      }
      if (!a_answer.empty()) {
        y += 8.0f;
        Add(base, c, menu(4), y);
        line(menu(14), y, 12, a_answer, 1.0f);
        y += 18.0f;
      }
      if (!b_answer.empty()) {
        const std::string b = "B: " + b_answer;
        if (b.size() <= 26) g_bar_hint.insert(g_bar_hint.begin(), b);
        else line(menu(14), y + 2.0f, 13, b, 0.6f);
      }
      if (!help.empty()) {
        const uint32_t from = c.at + (39 + 10) * kRec;
        const uint32_t t = AddText(base, c, from, RdF(base + from + 8), PoolText(base, 23, help[0]), 0.6f);
        WrF(base + t + 12, 0.6f), WrF(base + t + 16, 0.6f), WrF(base + t + 20, 265.0f);
      }
      End(base, c);
    } else if (form_page && forms_found && Begin(base, c, rd(list_set + 192), 51)) {
      // ---- the form (48 D): every list sprite off; the form's parts copied in from the game's MEMBERS form (group
      // 15: the title strip, the rows' dark and red bars, the blue button, labels and values) and ENTRANCE form (group
      // 17: the value box and its arrows on the row LEFT / RIGHT changes)
      for (uint32_t i = 0; i < 51; ++i) Wr32(base + c.buffer + i * kRec + 196, 1);
      auto mem = [&](uint32_t i) { return members_form + i * kRec; };
      auto ent = [&](uint32_t i) { return entrance_form + i * kRec; };
      auto text = [&](uint32_t from, float y, int pool, const std::string& words, float width, float scale) {
        const uint32_t t = AddText(base, c, from, y, PoolText(base, pool, words), 1.0f);
        WrF(base + t + 20, width);
        if (scale < 1.0f) WrF(base + t + 12, RdF(base + t + 12) * scale), WrF(base + t + 16, RdF(base + t + 16) * scale);
        return t;
      };
      std::vector<Row> lines = rows;
      int sel = bar_row;
      // (the title strip: a show's page its name - its first row - else the page's name)
      std::string strip = page_title;
      if (g_page == 10) {
        std::string name = g_show.name;
        for (char& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        strip = name;
        if (!lines.empty() && lines[0].label == "SHOW") lines.erase(lines.begin()), --sel;
      }
      Add(base, c, mem(20), RdF(base + mem(20) + 8));
      text(mem(21), RdF(base + mem(21) + 8), 38, strip, 300.0f, 1.0f);
      // (the action row - START, SAVE, the belt's - the last row without a value: the blue button under the rows)
      const bool button = g_page != 10 && !lines.empty() && lines.back().value.empty();
      // (the rows: the game's 18 apart from under the strip; closer when more must fit above the help line)
      const int n = int(lines.size());
      const float top = 126.0f, bottom = help.empty() ? 258.0f : 244.0f;
      const float step = n > 1 ? std::min(18.0f, (bottom - top) / float(n - 1)) : 18.0f;
      const float height = std::min(16.0f, step - 2.0f), scale = std::min(1.0f, step / 18.0f);
      for (int i = 0; i < n && i < 11; ++i) {
        const float y = top + step * float(i);
        const bool here = i == sel;
        if (button && i == n - 1) {  // (the button: blue, red with the cursor on it; its words centred)
          WrF(base + Add(base, c, mem(here ? 11 : 5), y) + 24, height);
          text(mem(19), y, 1 + i, lines[size_t(i)].label, 160.0f, scale);
          continue;
        }
        WrF(base + Add(base, c, mem(0), y) + 24, height);  // (the row's dark bar)
        if (here) WrF(base + Add(base, c, mem(6), y) + 24, height);  // (the cursor's red bar)
        const Row& r = lines[size_t(i)];
        if (r.value.empty()) {  // (a line without a value: its words centred, as the button's)
          text(mem(19), y, 1 + i, r.label, 280.0f, scale);
          continue;
        }
        // (the label at the left - as the ENTRANCE form's "MOTION": 7 above the bar's middle - and the value at the
        // right as the MEMBERS form's names, 8 above; on the row LEFT / RIGHT changes, in the black box between the arrows)
        text(ent(19), y - 7.0f * scale, 1 + i, r.label, 130.0f, scale);
        if (here && picking) {
          WrF(base + Add(base, c, ent(6), y) + 24, height);
          // (the arrows: the ENTRANCE form's corsor01L / R are animated by that form as it runs - copied, they draw nothing,
          // seen 2 December; "<" and ">" in the value's font at their places)
          WrF(base + text(ent(10), y, 24, "<", 10.0f, scale) + 4, RdF(base + ent(14) + 4));
          WrF(base + text(ent(10), y, 37, ">", 10.0f, scale) + 4, RdF(base + ent(11) + 4));
          text(ent(10), y, 12 + i, r.value, 114.0f, scale);
        } else {
          text(mem(14), y - 8.0f * scale, 12 + i, r.value, 160.0f, scale);
        }
      }
      // the help: one dim line at the panel's foot, as on the lists
      if (!help.empty()) {
        const uint32_t from = c.at + (39 + 10) * kRec;
        const uint32_t t = AddText(base, c, from, RdF(base + from + 8), PoolText(base, 23, help[0]), 0.6f);
        WrF(base + t + 12, 0.6f), WrF(base + t + 16, 0.6f), WrF(base + t + 20, 265.0f);
      }
      End(base, c);
    } else if (Begin(base, c, rd(list_set + 192), 51)) {
      static const float value_x = [] {  // (test aid: the value column's distance from the label's)
        const char* e = std::getenv("SVR2011_TEST_EDIT_VALUE_X");
        return e ? float(std::atof(e)) : 115.0f;
      }();
      // (a text sprite: +12 / +16 its scale, +20 the width its text is squeezed into. One scale for the rows, a
      // smaller one for the help; widths that hold the longest words unsqueezed.)
      auto shape = [&](uint32_t at, float scale, float width) {
        WrF(base + at + 12, scale), WrF(base + at + 16, scale), WrF(base + at + 20, width);
      };
      Wr32(base + c.buffer + 0 * kRec + 196, 1);
      for (uint32_t i = 1; i <= 4; ++i) Wr32(base + c.buffer + i * kRec + 196, 1);
      // (the heading: the game's own text sprite 0, "TEAM NAME" on the TEAMS list, with the page's word)
      if (!list_head.empty())
        shape(AddText(base, c, c.at + 0 * kRec, RdF(base + c.at + 0 * kRec + 8), PoolText(base, 26, list_head), 1.0f), 0.7f, 265.0f);
      // (the scroll bar: the track 4, the thumb 1-3 - its two ends and middle, centred on their y - placed for the
      // window shown: the track's 150 from y 112, the thumb its share of it, 40 at least)
      if (scroll_total > scroll_shown && scroll_shown > 0) {
        const float track = 150.0f, top0 = 110.0f;
        const float len = std::max(40.0f, track * float(scroll_shown) / float(scroll_total));
        const float top = top0 + (track - len) * float(scroll_first) / float(std::max(1, scroll_total - scroll_shown));
        for (uint32_t i = 1; i <= 4; ++i) Wr32(base + c.buffer + i * kRec + 196, 0);
        WrF(base + c.buffer + 1 * kRec + 8, top + 8.0f);
        WrF(base + c.buffer + 2 * kRec + 8, top + len / 2.0f), WrF(base + c.buffer + 2 * kRec + 24, len - 32.0f);
        WrF(base + c.buffer + 3 * kRec + 8, top + len - 8.0f);
      }
      // (the numbers: the game's own sprites 28.., with ours)
      for (int k = 0; k < number_count; ++k) {
        const int row = number_row0 + k;
        if (row < 0 || row >= 11) continue;
        // (a copy of the row's NAME sprite, moved to the numbers' x: the game's number sprites draw their row's own
        // number whatever string they get - seen: the first of a scrolled list numbered 2)
        const uint32_t from = c.at + uint32_t(39 + row) * kRec, number = c.at + uint32_t(28 + row) * kRec;
        const uint32_t t = AddText(base, c, from, RdF(base + from + 8), PoolText(base, 27 + k, std::to_string(number_first + k + 1)), 1.0f);
        WrF(base + t + 4, RdF(base + number + 4));
        shape(t, 0.7f, 24.0f);
      }
      const uint32_t used = uint32_t(std::min<size_t>(rows.size(), 11 - help.size()));
      for (uint32_t i = 0; i < 11; ++i) {
        Wr32(base + c.buffer + (28 + i) * kRec + 196, 1);
        Wr32(base + c.buffer + (39 + i) * kRec + 196, 1);
        Wr32(base + c.buffer + (17 + i) * kRec + 196, int(i) == bar_row ? 0 : 1);
        if (i >= used) Wr32(base + c.buffer + (6 + i) * kRec + 196, 1);  // (no stripe without a row)
      }
      for (uint32_t i = 0; i < used; ++i) {
        const uint32_t from = c.at + (39 + i) * kRec;
        const float y = RdF(base + from + 8);
        shape(AddText(base, c, from, y, PoolText(base, int(1 + i), rows[i].label), 1.0f), 0.7f, rows[i].value.empty() ? 265.0f : 110.0f);
        if (rows[i].value.empty()) continue;
        const bool here = picking && int(i) == bar_row;
        const uint32_t v = AddText(base, c, from, y, PoolText(base, int(12 + i), here ? "< " + rows[i].value + " >" : rows[i].value), 1.0f);
        WrF(base + v + 4, RdF(base + from + 4) + value_x);
        shape(v, 0.7f, 150.0f);
      }
      // the help: the panel's last lines, dim, as the game's description texts
      for (uint32_t i = 0; i < help.size() && i < 2; ++i) {
        const uint32_t from = c.at + (39 + 11 - uint32_t(help.size()) + i) * kRec;
        shape(AddText(base, c, from, RdF(base + from + 8), PoolText(base, int(23 + i), help[i]), 0.6f), 0.6f, 265.0f);
      }
      End(base, c);
    }
  }
}

}  // namespace svr2011
